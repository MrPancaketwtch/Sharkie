#include "Ui.h"
#include <TFT_eSPI.h>
#include "config.h"
#include "net/Network.h"
#include "dmx/DmxPort.h"

namespace Ui {
namespace {

TFT_eSPI tft;
TFT_eSprite frame(&tft);   // ganzer Bildschirm im RAM -> kein Flackern

const int W = 320;
const int H = 240;
const int HEADER_H = 24;

enum class Page : uint8_t { Status, Network, DmxMonitor, DmxSend, Count };
const char* PAGE_TITLES[] = {"Status", "Netzwerk", "DMX Monitor", "DMX Senden"};

Page page = Page::Status;
bool editing = false;
uint32_t lastDrawMs = 0;

// DMX Monitor
uint16_t monitorFirst = 1;          // erster angezeigter Kanal
const uint16_t MONITOR_PER_PAGE = 32;

// DMX Senden
uint16_t sendChannel = 1;
bool sendAdjustValue = false;       // false = Kanal wählen, true = Wert ändern

// ---------- Zeichnen ----------

void drawHeader() {
    frame.fillRect(0, 0, W, HEADER_H, TFT_NAVY);
    frame.setTextColor(TFT_WHITE, TFT_NAVY);
    frame.setTextDatum(ML_DATUM);
    frame.drawString(PAGE_TITLES[(int)page], 6, HEADER_H / 2, 2);

    // Mini-Statusanzeigen rechts: Link und DMX
    const NetStatus& n = Network::status();
    const Dmx::Stats& d = Dmx::stats();
    frame.fillCircle(W - 50, HEADER_H / 2, 5, n.linkUp ? TFT_GREEN : TFT_RED);
    frame.setTextDatum(MR_DATUM);
    frame.drawString("ETH", W - 58, HEADER_H / 2, 1);
    frame.fillCircle(W - 10, HEADER_H / 2, 5, d.signal ? TFT_GREEN : TFT_DARKGREY);
    frame.drawString("DMX", W - 18, HEADER_H / 2, 1);
}

void row(int y, const char* label, const String& value, uint16_t color = TFT_WHITE) {
    frame.setTextDatum(TL_DATUM);
    frame.setTextColor(TFT_LIGHTGREY, TFT_BLACK);
    frame.drawString(label, 8, y, 2);
    frame.setTextColor(color, TFT_BLACK);
    frame.drawString(value, 110, y, 2);
}

String ipOrDash(const IPAddress& ip, bool valid) {
    return valid ? ip.toString() : String("-");
}

void drawStatus() {
    const NetStatus& n = Network::status();
    const Dmx::Stats& d = Dmx::stats();
    int y = HEADER_H + 12;
    row(y, "Ethernet", n.linkUp ? String(n.speedMbps) + " Mbit/s" : "kein Link",
        n.linkUp ? TFT_GREEN : TFT_RED);
    y += 24;
    row(y, "IP", n.hasIp ? n.ip.toString() : (n.linkUp ? "warte auf DHCP" : "-"),
        n.hasIp ? TFT_WHITE : TFT_ORANGE);
    y += 36;
    row(y, "DMX-Modus", Dmx::mode() == Dmx::Mode::Receive ? "Empfangen" : "SENDEN",
        Dmx::mode() == Dmx::Mode::Receive ? TFT_WHITE : TFT_ORANGE);
    y += 24;
    row(y, "DMX-Signal", d.signal ? String(d.fps, 1) + " fps" : "kein Signal",
        d.signal ? TFT_GREEN : TFT_DARKGREY);
    y += 24;
    row(y, "Kanaele", d.signal ? String(d.slots) : "-");

    frame.setTextDatum(BC_DATUM);
    frame.setTextColor(TFT_DARKGREY, TFT_BLACK);
    frame.drawString(String(SHARKIE_NAME " v" SHARKIE_VERSION), W / 2, H - 4, 1);
}

void drawNetwork() {
    const NetStatus& n = Network::status();
    int y = HEADER_H + 8;
    const int dy = 22;
    row(y, "Link", n.linkUp ? "verbunden" : "kein Link", n.linkUp ? TFT_GREEN : TFT_RED); y += dy;
    row(y, "Speed", n.linkUp ? String(n.speedMbps) + " Mbit/s " + (n.fullDuplex ? "FD" : "HD") : "-"); y += dy;
    row(y, "MAC", n.mac.length() ? n.mac : "-"); y += dy;
    row(y, "IP", ipOrDash(n.ip, n.hasIp)); y += dy;
    row(y, "Maske", ipOrDash(n.subnet, n.hasIp)); y += dy;
    row(y, "Gateway", ipOrDash(n.gateway, n.hasIp)); y += dy;
    row(y, "DNS", ipOrDash(n.dns, n.hasIp)); y += dy;
    row(y, "Link-Wechsel", String(n.linkChanges),
        n.linkChanges > 2 ? TFT_ORANGE : TFT_WHITE);
}

// 8 x 4 Raster mit Kanalnummer, Wert und Balken
void drawChannelGrid(uint16_t first, int highlight) {
    const int cols = 8, rows = 4;
    const int top = HEADER_H + 22;
    const int cw = W / cols;
    const int ch = (H - top) / rows;
    for (int i = 0; i < cols * rows; i++) {
        uint16_t c = first + i;
        if (c > 512) break;
        int x = (i % cols) * cw;
        int y = top + (i / cols) * ch;
        uint8_t v = Dmx::channel(c);
        bool hl = (c == highlight);
        frame.drawRect(x + 1, y + 1, cw - 2, ch - 2, hl ? TFT_YELLOW : TFT_DARKGREY);
        int barH = (ch - 6) * v / 255;
        frame.fillRect(x + 3, y + ch - 3 - barH, cw - 6, barH, hl ? TFT_OLIVE : TFT_DARKCYAN);
        frame.setTextDatum(TC_DATUM);
        frame.setTextColor(TFT_LIGHTGREY);
        frame.drawString(String(c), x + cw / 2, y + 4, 1);
        frame.setTextColor(TFT_WHITE);
        frame.drawString(String(v), x + cw / 2, y + 18, 2);
    }
}

void drawDmxMonitor() {
    const Dmx::Stats& d = Dmx::stats();
    frame.setTextDatum(TL_DATUM);
    frame.setTextColor(d.signal ? TFT_GREEN : TFT_DARKGREY, TFT_BLACK);
    char info[64];
    if (d.signal) {
        snprintf(info, sizeof(info), "%.1f fps  %u Kan.  SC 0x%02X  Fehler %lu",
                 d.fps, d.slots, d.startCode, (unsigned long)d.errors);
    } else {
        snprintf(info, sizeof(info), "kein Signal   Fehler %lu", (unsigned long)d.errors);
    }
    frame.drawString(info, 6, HEADER_H + 4, 2);
    drawChannelGrid(monitorFirst, -1);
}

void drawDmxSend() {
    frame.setTextDatum(TL_DATUM);
    if (!editing) {
        frame.setTextColor(TFT_LIGHTGREY, TFT_BLACK);
        frame.drawString("Senden ist AUS.", 8, HEADER_H + 20, 4);
        frame.drawString("Druecken = Senden starten", 8, HEADER_H + 60, 2);
        frame.drawString("Zurueck  = Senden stoppen", 8, HEADER_H + 82, 2);
        frame.drawString("Lang druecken = alle Kanaele 0", 8, HEADER_H + 104, 2);
        return;
    }
    frame.setTextColor(TFT_ORANGE, TFT_BLACK);
    char info[64];
    snprintf(info, sizeof(info), "SENDET  Kanal %u = %u  [%s]", sendChannel,
             Dmx::channel(sendChannel), sendAdjustValue ? "Wert" : "Kanal");
    frame.drawString(info, 6, HEADER_H + 4, 2);
    uint16_t first = ((sendChannel - 1) / MONITOR_PER_PAGE) * MONITOR_PER_PAGE + 1;
    drawChannelGrid(first, sendChannel);
}

void draw() {
    frame.fillSprite(TFT_BLACK);
    drawHeader();
    switch (page) {
        case Page::Status:     drawStatus(); break;
        case Page::Network:    drawNetwork(); break;
        case Page::DmxMonitor: drawDmxMonitor(); break;
        case Page::DmxSend:    drawDmxSend(); break;
        default: break;
    }
    frame.pushSprite(0, 0);
}

// ---------- Bedienung ----------

void stopSending() {
    editing = false;
    sendAdjustValue = false;
    Dmx::setMode(Dmx::Mode::Receive);
}

void changePage(int dir) {
    int n = (int)Page::Count;
    page = (Page)(((int)page + dir + n) % n);
}

void handleEdit(Input::Event e) {
    int dir = (e == Input::Event::Right) ? 1 : (e == Input::Event::Left) ? -1 : 0;
    switch (page) {
        case Page::DmxMonitor:
            if (dir) {
                int next = (int)monitorFirst + dir * MONITOR_PER_PAGE;
                if (next >= 1 && next <= 512) monitorFirst = next;
            }
            if (e == Input::Event::Back || e == Input::Event::Click) editing = false;
            break;
        case Page::DmxSend:
            if (dir && !sendAdjustValue) {
                sendChannel = constrain((int)sendChannel + dir, 1, 512);
            } else if (dir && sendAdjustValue) {
                // je Rastung 5 Schritte, damit man nicht ewig kurbelt
                int v = constrain((int)Dmx::channel(sendChannel) + dir * 5, 0, 255);
                Dmx::setChannel(sendChannel, v);
            }
            if (e == Input::Event::Click) sendAdjustValue = !sendAdjustValue;
            if (e == Input::Event::LongPress) Dmx::setAll(0);
            if (e == Input::Event::Back) stopSending();
            break;
        default:
            editing = false;
            break;
    }
}
}  // namespace

void begin() {
    tft.init();
    tft.setRotation(1);   // quer
    tft.fillScreen(TFT_BLACK);
    frame.setColorDepth(8);   // 8 Bit: ~77 KB RAM statt 150 KB
    if (!frame.createSprite(W, H)) {
        Serial.println("[UI] Zu wenig RAM fuer Framebuffer");
    }
}

void handle(Input::Event e) {
    if (e == Input::Event::None) return;
    if (editing) {
        handleEdit(e);
    } else if (e == Input::Event::Left || e == Input::Event::Right) {
        changePage(e == Input::Event::Right ? 1 : -1);
    } else if (e == Input::Event::Click) {
        if (page == Page::DmxMonitor) {
            editing = true;
        } else if (page == Page::DmxSend) {
            Dmx::setMode(Dmx::Mode::Send);
            editing = true;
        }
    }
    lastDrawMs = 0;   // sofort neu zeichnen
}

void update() {
    uint32_t now = millis();
    if (lastDrawMs && now - lastDrawMs < UI_REFRESH_MS) return;
    lastDrawMs = now ? now : 1;
    draw();
}

}  // namespace Ui
