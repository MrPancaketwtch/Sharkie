#include "Ui.h"
#include <TFT_eSPI.h>
#include "config.h"
#include "Router.h"
#include "net/Network.h"
#include "net/Lldp.h"
#include "net/ArtNet.h"
#include "dmx/DmxPort.h"

namespace Ui {
namespace {

TFT_eSPI tft;
TFT_eSprite frame(&tft);   // ganzer Bildschirm im RAM -> kein Flackern

const int W = 320;
const int H = 240;
const int HEADER_H = 24;
const uint16_t GRID_PER_PAGE = 32;

enum class Page : uint8_t {
    Status, Network, Switch, DmxMonitor, ArtMonitor, ArtNodes, Send, Bridge, Count
};
const char* PAGE_TITLES[] = {
    "Status", "Netzwerk", "Switch (LLDP/CDP)", "DMX Monitor",
    "Art-Net Monitor", "Art-Net Nodes", "Senden", "Bridge"
};

Page page = Page::Status;
bool editing = false;
uint32_t lastDrawMs = 0;

// DMX Monitor
uint16_t dmxFirst = 1;
// Art-Net Monitor
uint8_t artSel = 0;
uint16_t artFirst = 1;
// Senden
uint16_t sendChannel = 1;
bool sendAdjustValue = false;
// Bridge
enum BridgeRow : uint8_t { RowMode, RowUniverse, RowAction, RowCount };
uint8_t bridgeRow = RowMode;
bool bridgeAdjust = false;
Router::Route bridgeMode = Router::Route::ArtnetToDmx;

// ---------- Hilfsfunktionen ----------

String clip(const String& s, unsigned maxLen) {
    if (s.length() <= maxLen) return s;
    return s.substring(0, maxLen - 1) + "~";
}

void row(int y, const char* label, const String& value, uint16_t color = TFT_WHITE) {
    frame.setTextDatum(TL_DATUM);
    frame.setTextColor(TFT_LIGHTGREY, TFT_BLACK);
    frame.drawString(label, 8, y, 2);
    frame.setTextColor(color, TFT_BLACK);
    frame.drawString(clip(value, 28), 100, y, 2);
}

void text(int x, int y, const String& s, uint16_t color = TFT_WHITE, uint8_t font = 2) {
    frame.setTextDatum(TL_DATUM);
    frame.setTextColor(color, TFT_BLACK);
    frame.drawString(s, x, y, font);
}

String ipOrDash(const IPAddress& ip, bool valid) {
    return valid ? ip.toString() : String("-");
}

bool isBridge(Router::Route r) {
    return r == Router::Route::ArtnetToDmx || r == Router::Route::DmxToArtnet;
}

void indicator(int x, const char* label, uint16_t color) {
    frame.fillCircle(x, HEADER_H / 2, 5, color);
    frame.setTextDatum(MR_DATUM);
    frame.setTextColor(TFT_WHITE, TFT_NAVY);
    frame.drawString(label, x - 8, HEADER_H / 2, 1);
}

void drawHeader() {
    frame.fillRect(0, 0, W, HEADER_H, TFT_NAVY);
    frame.setTextColor(TFT_WHITE, TFT_NAVY);
    frame.setTextDatum(ML_DATUM);
    frame.drawString(PAGE_TITLES[(int)page], 6, HEADER_H / 2, 2);

    const NetStatus& n = Network::status();
    bool artActive = false;
    for (uint8_t i = 0; i < ArtNet::universeCount(); i++) {
        if (ArtNet::active(ArtNet::universe(i))) artActive = true;
    }
    uint16_t dmxColor = Dmx::mode() == Dmx::Mode::Send ? TFT_ORANGE
                      : Dmx::stats().signal            ? TFT_GREEN : TFT_DARKGREY;
    indicator(W - 98, "ETH", n.linkUp ? TFT_GREEN : TFT_RED);
    indicator(W - 54, "ART", artActive ? TFT_GREEN : TFT_DARKGREY);
    indicator(W - 10, "DMX", dmxColor);
}

// 8 x 4 Raster mit Kanalnummer, Wert und Balken. data[1..512]
void drawChannelGrid(const uint8_t* data, uint16_t first, int highlight, int top) {
    const int cols = 8, rows = 4;
    const int cw = W / cols;
    const int ch = (H - top) / rows;
    for (int i = 0; i < cols * rows; i++) {
        uint16_t c = first + i;
        if (c > 512) break;
        int x = (i % cols) * cw;
        int y = top + (i / cols) * ch;
        uint8_t v = data[c];
        bool hl = (c == highlight);
        frame.drawRect(x + 1, y + 1, cw - 2, ch - 2, hl ? TFT_YELLOW : TFT_DARKGREY);
        int barH = (ch - 6) * v / 255;
        frame.fillRect(x + 3, y + ch - 3 - barH, cw - 6, barH, hl ? TFT_OLIVE : TFT_DARKCYAN);
        frame.setTextDatum(TC_DATUM);
        frame.setTextColor(TFT_LIGHTGREY);
        frame.drawString(String(c), x + cw / 2, y + 3, 1);
        frame.setTextColor(TFT_WHITE);
        frame.drawString(String(v), x + cw / 2, y + 14, 2);
    }
}

// ---------- Seiten ----------

void drawStatus() {
    const NetStatus& n = Network::status();
    const Dmx::Stats& d = Dmx::stats();
    Neighbor nb = Lldp::neighbor();
    int y = HEADER_H + 8;
    const int dy = 22;

    row(y, "Ethernet", n.linkUp ? String(n.speedMbps) + " Mbit/s" : "kein Link",
        n.linkUp ? TFT_GREEN : TFT_RED); y += dy;
    row(y, "IP", n.hasIp ? n.ip.toString() : (n.linkUp ? "warte auf DHCP" : "-"),
        n.hasIp ? TFT_WHITE : TFT_ORANGE); y += dy;
    row(y, "Switch", nb.valid ? String(nb.systemName) + " / " + nb.portId : "-"); y += dy;
    row(y, "VLAN", nb.valid && nb.vlan ? String(nb.vlan) : "-"); y += dy;

    if (Dmx::mode() == Dmx::Mode::Send) {
        row(y, "DMX", "SENDET", TFT_ORANGE);
    } else {
        row(y, "DMX", d.signal ? String(d.fps, 1) + " fps, " + d.slots + " Kan." : "kein Signal",
            d.signal ? TFT_GREEN : TFT_DARKGREY);
    }
    y += dy;
    uint8_t active = 0;
    for (uint8_t i = 0; i < ArtNet::universeCount(); i++) {
        if (ArtNet::active(ArtNet::universe(i))) active++;
    }
    row(y, "Art-Net", active ? String(active) + " Universe(s) aktiv" : "keine Daten",
        active ? TFT_GREEN : TFT_DARKGREY); y += dy;

    Router::Route r = Router::route();
    String rs = Router::routeName(r);
    if (r == Router::Route::Manual) rs += String(" > ") + Router::targetName(Router::target());
    if (r != Router::Route::Off) rs += "  U" + String(Router::universe());
    row(y, "Route", rs, r == Router::Route::Off ? TFT_WHITE : TFT_ORANGE);

    frame.setTextDatum(BC_DATUM);
    frame.setTextColor(TFT_DARKGREY, TFT_BLACK);
    frame.drawString(String(SHARKIE_NAME " v" SHARKIE_VERSION), W / 2, H - 2, 1);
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
    row(y, "Link-Wechsel", String(n.linkChanges), n.linkChanges > 2 ? TFT_ORANGE : TFT_WHITE);
}

void drawSwitch() {
    Neighbor nb = Lldp::neighbor();
    if (!nb.valid) {
        int y = HEADER_H + 30;
        text(8, y, "Noch kein LLDP/CDP empfangen.", TFT_LIGHTGREY); y += 24;
        text(8, y, "Managed Switches senden etwa", TFT_DARKGREY); y += 18;
        text(8, y, "alle 30 s. Unmanaged Switches", TFT_DARKGREY); y += 18;
        text(8, y, "senden gar nichts.", TFT_DARKGREY);
        return;
    }
    int y = HEADER_H + 6;
    const int dy = 21;
    uint32_t age = (millis() - nb.lastSeenMs) / 1000;
    bool stale = nb.ttl && age > nb.ttl;
    row(y, "Protokoll", String(nb.isCdp ? "CDP" : "LLDP") + "  vor " + age + " s",
        stale ? TFT_ORANGE : TFT_GREEN); y += dy;
    row(y, "Switch", nb.systemName); y += dy;
    row(y, "Port", nb.portId, TFT_YELLOW); y += dy;
    row(y, "Port-Info", nb.portDesc[0] ? nb.portDesc : "-"); y += dy;
    String vlan = nb.vlan ? String(nb.vlan) : String("-");
    if (nb.vlanName[0]) vlan += String(" ") + nb.vlanName;
    row(y, "VLAN", vlan, TFT_YELLOW); y += dy;
    row(y, "Mgmt-IP", ipOrDash(nb.mgmtIp, nb.hasMgmtIp)); y += dy;
    String poe = "-";
    if (nb.poeInfo) {
        poe = "ja";
        if (nb.poeAllocatedDeciW) poe += ", " + String(nb.poeAllocatedDeciW / 10.0f, 1) + " W";
    }
    row(y, "PoE", poe); y += dy;
    row(y, "Modell", nb.model[0] ? nb.model : "-", TFT_LIGHTGREY);
    if (stale) {
        text(8, H - 18, "Info veraltet (TTL abgelaufen)", TFT_ORANGE);
    }
}

void drawDmxMonitor() {
    const Dmx::Stats& d = Dmx::stats();
    char info[64];
    if (Dmx::mode() == Dmx::Mode::Send) {
        text(6, HEADER_H + 4, "Sharkie sendet gerade selbst", TFT_ORANGE);
    } else if (d.signal) {
        snprintf(info, sizeof(info), "%.1f fps  %u Kan.  SC 0x%02X  Fehler %lu",
                 d.fps, d.slots, d.startCode, (unsigned long)d.errors);
        text(6, HEADER_H + 4, info, TFT_GREEN);
    } else {
        snprintf(info, sizeof(info), "kein Signal   Fehler %lu", (unsigned long)d.errors);
        text(6, HEADER_H + 4, info, TFT_DARKGREY);
    }
    drawChannelGrid(Dmx::rxData(), dmxFirst, -1, HEADER_H + 22);
}

void drawArtMonitor() {
    uint8_t count = ArtNet::universeCount();
    if (count == 0) {
        int y = HEADER_H + 30;
        text(8, y, "Keine Art-Net-Daten empfangen.", TFT_LIGHTGREY); y += 24;
        text(8, y, Network::status().hasIp ? "Lausche auf UDP-Port 6454."
                                           : "Erst wird eine IP gebraucht.", TFT_DARKGREY);
        return;
    }
    if (artSel >= count) artSel = 0;
    const ArtNet::Universe& u = ArtNet::universe(artSel);
    bool act = ArtNet::active(u);
    text(6, HEADER_H + 2, "U " + ArtNet::formatAddress(u.address) + "   [" + (artSel + 1) + "/" + count + "]",
         TFT_YELLOW);
    if (ArtNet::conflict(u)) {
        text(6, HEADER_H + 20, "2 QUELLEN! zuletzt " + u.source.toString(), TFT_ORANGE);
    } else {
        text(6, HEADER_H + 20, u.source.toString() + "  " + (act ? String(u.fps, 1) + " fps" : String("weg")) +
             "  " + u.length + " Kan.", act ? TFT_GREEN : TFT_DARKGREY);
    }
    drawChannelGrid(u.data, artFirst, -1, HEADER_H + 40);
}

void drawArtNodes() {
    uint8_t count = ArtNet::nodeCount();
    text(6, HEADER_H + 4, String(count) + " Node(s) gefunden.  Druecken = neu suchen", TFT_LIGHTGREY);
    int y = HEADER_H + 26;
    for (uint8_t i = 0; i < count && y < H - 16; i++) {
        const ArtNet::Node& n = ArtNet::node(i);
        text(6, y, n.ip.toString(), TFT_YELLOW);
        text(118, y, clip(n.shortName, 14));
        text(240, y, "U" + String(n.firstUniverse), TFT_LIGHTGREY);
        y += 18;
    }
}

void drawSend() {
    Router::Target t = Router::target();
    bool active = Router::route() == Router::Route::Manual;
    if (!active) {
        int y = HEADER_H + 10;
        text(8, y, "Senden ist AUS", TFT_LIGHTGREY, 4); y += 34;
        row(y, "Ziel", Router::targetName(t), TFT_YELLOW); y += 22;
        if (t != Router::Target::Xlr) {
            row(y, "Universe", ArtNet::formatAddress(Router::universe())); y += 22;
        }
        y += 8;
        text(8, y, "Druecken       = Senden starten", TFT_DARKGREY); y += 18;
        text(8, y, "Lang druecken  = Ziel wechseln", TFT_DARKGREY); y += 18;
        text(8, y, "Universe stellst du auf 'Bridge' ein", TFT_DARKGREY);
        return;
    }
    char info[64];
    snprintf(info, sizeof(info), "SENDET > %s   K%u = %u  [%s]", Router::targetName(t), sendChannel,
             Dmx::txData()[sendChannel], sendAdjustValue ? "Wert" : "Kanal");
    text(6, HEADER_H + 4, info, TFT_ORANGE);
    uint16_t first = ((sendChannel - 1) / GRID_PER_PAGE) * GRID_PER_PAGE + 1;
    drawChannelGrid(Dmx::txData(), first, sendChannel, HEADER_H + 22);
}

void drawBridge() {
    Router::Route running = Router::route();
    bool on = isBridge(running);
    int y = HEADER_H + 10;
    const char* labels[RowCount] = {"Modus", "Universe", "Aktion"};
    String values[RowCount] = {
        Router::routeName(on ? running : bridgeMode),
        ArtNet::formatAddress(Router::universe()),
        on ? "Stoppen" : "Starten",
    };
    for (uint8_t r = 0; r < RowCount; r++) {
        bool sel = editing && bridgeRow == r;
        if (sel) frame.fillRect(2, y - 2, W - 4, 22, bridgeAdjust ? TFT_OLIVE : TFT_DARKGREY);
        frame.setTextDatum(TL_DATUM);
        frame.setTextColor(TFT_LIGHTGREY);
        frame.drawString(labels[r], 8, y, 2);
        frame.setTextColor(r == RowAction ? (on ? TFT_ORANGE : TFT_GREEN) : TFT_WHITE);
        frame.drawString(values[r], 100, y, 2);
        y += 26;
    }
    y += 6;
    if (on) {
        text(8, y, "LAEUFT", TFT_ORANGE, 4); y += 30;
        if (running == Router::Route::ArtnetToDmx) {
            bool in = Router::bridgeHasInput();
            text(8, y, in ? "Art-Net kommt an, DMX wird gesendet"
                          : "Kein Art-Net, letzter Stand wird gehalten",
                 in ? TFT_GREEN : TFT_ORANGE);
        } else {
            bool in = Dmx::stats().signal;
            text(8, y, in ? "DMX kommt an, Art-Net wird gesendet" : "Kein DMX am Eingang",
                 in ? TFT_GREEN : TFT_ORANGE);
        }
    } else {
        text(8, y, editing ? "Drehen = Zeile, Druecken = aendern" : "Druecken = einstellen",
             TFT_DARKGREY);
    }
}

void draw() {
    frame.fillSprite(TFT_BLACK);
    drawHeader();
    switch (page) {
        case Page::Status:     drawStatus(); break;
        case Page::Network:    drawNetwork(); break;
        case Page::Switch:     drawSwitch(); break;
        case Page::DmxMonitor: drawDmxMonitor(); break;
        case Page::ArtMonitor: drawArtMonitor(); break;
        case Page::ArtNodes:   drawArtNodes(); break;
        case Page::Send:       drawSend(); break;
        case Page::Bridge:     drawBridge(); break;
        default: break;
    }
    frame.pushSprite(0, 0);
}

// ---------- Bedienung ----------

void changePage(int dir) {
    int n = (int)Page::Count;
    page = (Page)(((int)page + dir + n) % n);
}

void scrollGrid(uint16_t& first, int dir) {
    int next = (int)first + dir * GRID_PER_PAGE;
    if (next >= 1 && next <= 512) first = next;
}

int dirOf(Input::Event e) {
    return e == Input::Event::Right ? 1 : e == Input::Event::Left ? -1 : 0;
}

void stopManualSend() {
    editing = false;
    sendAdjustValue = false;
    if (Router::route() == Router::Route::Manual) Router::stop();
}

void handleBridgeEdit(Input::Event e, int dir) {
    if (bridgeAdjust) {
        if (dir) Router::setUniverse(constrain((int)Router::universe() + dir, 0, 32767));
        if (e == Input::Event::Click || e == Input::Event::Back) bridgeAdjust = false;
        return;
    }
    if (dir) bridgeRow = (bridgeRow + RowCount + dir) % RowCount;
    if (e == Input::Event::Back) editing = false;   // Bridge läuft im Hintergrund weiter
    if (e != Input::Event::Click) return;
    bool on = isBridge(Router::route());
    switch (bridgeRow) {
        case RowMode:
            bridgeMode = bridgeMode == Router::Route::ArtnetToDmx ? Router::Route::DmxToArtnet
                                                                 : Router::Route::ArtnetToDmx;
            if (on) Router::start(bridgeMode);   // laufende Bridge direkt umschalten
            break;
        case RowUniverse:
            bridgeAdjust = true;
            break;
        case RowAction:
            if (on) Router::stop(); else Router::start(bridgeMode);
            break;
    }
}

void handleEdit(Input::Event e) {
    int dir = dirOf(e);
    switch (page) {
        case Page::DmxMonitor:
            if (dir) scrollGrid(dmxFirst, dir);
            if (e == Input::Event::Back || e == Input::Event::Click) editing = false;
            break;
        case Page::ArtMonitor:
            if (dir) scrollGrid(artFirst, dir);
            if (e == Input::Event::Click && ArtNet::universeCount()) {
                artSel = (artSel + 1) % ArtNet::universeCount();
            }
            if (e == Input::Event::Back) editing = false;
            break;
        case Page::Send:
            if (dir && !sendAdjustValue) {
                sendChannel = constrain((int)sendChannel + dir, 1, 512);
            } else if (dir) {
                // je Rastung 5 Schritte, damit man nicht ewig kurbelt
                int v = constrain((int)Dmx::txData()[sendChannel] + dir * 5, 0, 255);
                Dmx::setChannel(sendChannel, v);
            }
            if (e == Input::Event::Click) sendAdjustValue = !sendAdjustValue;
            if (e == Input::Event::LongPress) Dmx::setAll(0);
            if (e == Input::Event::Back) stopManualSend();
            break;
        case Page::Bridge:
            handleBridgeEdit(e, dir);
            break;
        default:
            editing = false;
            break;
    }
}

void handleClickOnPage() {
    switch (page) {
        case Page::DmxMonitor:
        case Page::ArtMonitor:
            editing = true;
            break;
        case Page::ArtNodes:
            ArtNet::poll();
            break;
        case Page::Send:
            Router::start(Router::Route::Manual);
            editing = true;
            break;
        case Page::Bridge:
            editing = true;
            bridgeRow = RowMode;
            break;
        default:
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
        changePage(dirOf(e));
    } else if (e == Input::Event::Click) {
        handleClickOnPage();
    } else if (e == Input::Event::LongPress && page == Page::Send) {
        Router::Target t = Router::target();
        Router::setTarget(t == Router::Target::Xlr ? Router::Target::Artnet
                        : t == Router::Target::Artnet ? Router::Target::Both
                                                      : Router::Target::Xlr);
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
