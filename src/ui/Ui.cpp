#include "Ui.h"
#include <TFT_eSPI.h>
#include "config.h"
#include "Router.h"
#include "net/Network.h"
#include "net/Lldp.h"
#include "net/ArtNet.h"
#include "net/Sacn.h"
#include "dmx/DmxPort.h"
#include "sys/Settings.h"
#include "sys/Updater.h"
#include "sys/Signature.h"
#include "sys/WebUi.h"
#include <WiFi.h>

namespace Ui {
namespace {

TFT_eSPI tft;
TFT_eSprite frame(&tft);   // ganzer Bildschirm im RAM -> kein Flackern

const int W = 320;
const int H = 240;
const int HEADER_H = 24;
const uint16_t GRID_PER_PAGE = 32;

enum class Page : uint8_t {
    Status, Network, Switch, DmxMonitor, ArtMonitor, SacnMonitor, ArtNodes, Send, Bridge, System, Count
};
const char* PAGE_TITLES[] = {
    "Status", "Netzwerk", "Switch (LLDP/CDP)", "DMX Monitor",
    "Art-Net Monitor", "sACN Monitor", "Art-Net Nodes", "Senden", "Bridge", "System"
};

Page page = Page::Status;
bool editing = false;
uint32_t lastDrawMs = 0;

// DMX Monitor
uint16_t dmxFirst = 1;
// Art-Net / sACN Monitor
uint8_t artSel = 0, sacnSel = 0;
uint16_t artFirst = 1, sacnFirst = 1;
// Senden
uint16_t sendChannel = 1;
bool sendAdjustValue = false;
// Bridge
enum BridgeRow : uint8_t { RowMode, RowProtocol, RowUniverse, RowAction, RowCount };
uint8_t bridgeRow = RowMode;
bool bridgeAdjust = false;
Router::Route bridgeMode = Router::Route::NetToDmx;
// System
enum SystemRow : uint8_t { RowCheck, RowInstall, RowWeb, RowSetup, SysRowCount };
uint8_t systemRow = RowCheck;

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
    return r == Router::Route::NetToDmx || r == Router::Route::DmxToNet;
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
    bool netActive = false;
    for (uint8_t i = 0; i < ArtNet::universeCount(); i++) {
        if (netUniverseActive(ArtNet::universe(i))) netActive = true;
    }
    for (uint8_t i = 0; i < Sacn::universeCount(); i++) {
        if (netUniverseActive(Sacn::universe(i))) netActive = true;
    }
    uint16_t dmxColor = Dmx::mode() == Dmx::Mode::Send ? TFT_ORANGE
                      : Dmx::stats().signal            ? TFT_GREEN : TFT_DARKGREY;
    indicator(W - 98, "ETH", n.linkUp ? TFT_GREEN : TFT_RED);
    indicator(W - 54, "NET", netActive ? TFT_GREEN : TFT_DARKGREY);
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
    uint8_t art = 0, sacn = 0;
    for (uint8_t i = 0; i < ArtNet::universeCount(); i++) {
        if (netUniverseActive(ArtNet::universe(i))) art++;
    }
    for (uint8_t i = 0; i < Sacn::universeCount(); i++) {
        if (netUniverseActive(Sacn::universe(i))) sacn++;
    }
    String net = (art || sacn) ? "Art-Net " + String(art) + ", sACN " + sacn + " aktiv"
                               : String("keine Daten");
    row(y, "Netz-DMX", net, (art || sacn) ? TFT_GREEN : TFT_DARKGREY); y += dy;

    Router::Route r = Router::route();
    String rs = Router::routeName(r);
    if (r == Router::Route::Manual) rs += " > " + Router::targetName(Router::target());
    if (r != Router::Route::Off) rs += "  U" + String(Router::universe());
    row(y, "Route", rs, r == Router::Route::Off ? TFT_WHITE : TFT_ORANGE); y += dy;
    Updater::Status us = Updater::status();
    if (us.state == Updater::State::Available) row(y, "Update", us.message, TFT_YELLOW);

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

void drawNetMonitor(bool sacn) {
    uint8_t count = sacn ? Sacn::universeCount() : ArtNet::universeCount();
    uint8_t& sel = sacn ? sacnSel : artSel;
    if (count == 0) {
        int y = HEADER_H + 30;
        text(8, y, sacn ? "Keine sACN-Daten empfangen." : "Keine Art-Net-Daten empfangen.", TFT_LIGHTGREY);
        y += 24;
        if (!Network::status().hasIp) {
            text(8, y, "Erst wird eine IP gebraucht.", TFT_DARKGREY);
        } else if (sacn) {
            text(8, y, "Lausche auf Universe 1-4 und alle", TFT_DARKGREY); y += 18;
            text(8, y, "per Discovery gemeldeten.", TFT_DARKGREY); y += 18;
            text(8, y, "Andere: auf 'Bridge' einstellen.", TFT_DARKGREY);
        } else {
            text(8, y, "Lausche auf UDP-Port 6454.", TFT_DARKGREY);
        }
        return;
    }
    if (sel >= count) sel = 0;
    const NetUniverse& u = sacn ? Sacn::universe(sel) : ArtNet::universe(sel);
    bool act = netUniverseActive(u);
    String title = "U " + (sacn ? String(u.address) : ArtNet::formatAddress(u.address));
    if (sacn) title += "  Prio " + String(u.priority);
    text(6, HEADER_H + 2, title + "   [" + (sel + 1) + "/" + count + "]", TFT_YELLOW);
    String line;
    uint16_t color;
    if (netUniverseConflict(u)) {
        line = sacn ? "Mehrere Quellen! Prio " + String(u.priority) + "/" + u.otherPriority
                    : "2 QUELLEN! zuletzt " + u.source.toString();
        color = TFT_ORANGE;
    } else {
        String who = sacn && u.sourceName[0] ? clip(u.sourceName, 14) : u.source.toString();
        line = who + "  " + (act ? String(u.fps, 1) + " fps" : String("weg")) + "  " + u.length + " Kan.";
        color = act ? TFT_GREEN : TFT_DARKGREY;
    }
    text(6, HEADER_H + 20, line, color);
    drawChannelGrid(u.data, sacn ? sacnFirst : artFirst, -1, HEADER_H + 40);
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
            row(y, "Universe", Router::formatUniverse(Router::universe())); y += 22;
        }
        y += 8;
        text(8, y, "Druecken       = Senden starten", TFT_DARKGREY); y += 18;
        text(8, y, "Lang druecken  = Ziel wechseln", TFT_DARKGREY); y += 18;
        text(8, y, "Protokoll + Universe: Seite 'Bridge'", TFT_DARKGREY);
        return;
    }
    char info[64];
    snprintf(info, sizeof(info), "SENDET > %s  K%u = %u [%s]", Router::targetName(t).c_str(), sendChannel,
             Dmx::txData()[sendChannel], sendAdjustValue ? "Wert" : "Kanal");
    text(6, HEADER_H + 4, info, TFT_ORANGE);
    uint16_t first = ((sendChannel - 1) / GRID_PER_PAGE) * GRID_PER_PAGE + 1;
    drawChannelGrid(Dmx::txData(), first, sendChannel, HEADER_H + 22);
}

void drawBridge() {
    Router::Route running = Router::route();
    bool on = isBridge(running);
    int y = HEADER_H + 10;
    const char* labels[RowCount] = {"Modus", "Protokoll", "Universe", "Aktion"};
    String values[RowCount] = {
        Router::routeName(on ? running : bridgeMode),
        Router::protocolName(Router::protocol()),
        Router::formatUniverse(Router::universe()),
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
        y += 24;
    }
    y += 4;
    if (on) {
        text(8, y, "LAEUFT", TFT_ORANGE, 4); y += 28;
        String pn = Router::protocolName(Router::protocol());
        if (running == Router::Route::NetToDmx) {
            bool in = Router::bridgeHasInput();
            text(8, y, in ? pn + " kommt an, DMX wird gesendet"
                          : "Kein " + pn + ", letzter Stand bleibt",
                 in ? TFT_GREEN : TFT_ORANGE);
        } else {
            bool in = Dmx::stats().signal;
            text(8, y, in ? "DMX kommt an, " + pn + " wird gesendet" : String("Kein DMX am Eingang"),
                 in ? TFT_GREEN : TFT_ORANGE);
        }
    } else {
        text(8, y, editing ? "Drehen = Zeile, Druecken = aendern" : "Druecken = einstellen",
             TFT_DARKGREY);
    }
}

void drawSystem() {
    Updater::Status us = Updater::status();
    int y = HEADER_H + 6;
    const int dy = 21;
    if (WebUi::setupActive()) {
        frame.drawRect(4, y - 2, W - 8, 92, TFT_YELLOW);
        text(10, y, "WLAN-Einrichtung: mit dem Handy", TFT_YELLOW); y += 20;
        row(y, "WLAN", WebUi::setupSsid(), TFT_WHITE); y += dy;
        row(y, "Passwort", WebUi::setupPassword(), TFT_WHITE); y += dy;
        row(y, "Seite", "http://" + WiFi.softAPIP().toString(), TFT_WHITE); y += dy + 6;
    } else {
        if (Signature::keyConfigured()) row(y, "Version", SHARKIE_VERSION);
        else row(y, "Version", String(SHARKIE_VERSION) + "  (kein Schluessel!)", TFT_ORANGE);
        y += dy;
        uint16_t uc = us.state == Updater::State::Available ? TFT_YELLOW
                    : us.state == Updater::State::Failed    ? TFT_ORANGE : TFT_WHITE;
        String um = us.message[0] ? String(us.message) : String(Updater::stateText(us.state));
        if (us.viaWifi && us.state != Updater::State::Idle) um += " (WLAN)";
        row(y, "Update", um, uc); y += dy;
        String wifi = Settings::hasWifi() ? Settings::wifiSsid() : String("nicht eingerichtet");
        if (WiFi.status() == WL_CONNECTED) wifi += " (verbunden)";
        row(y, "WLAN", wifi); y += dy;
        String web = WebUi::unlocked() ? "frei, noch " + String(WebUi::unlockRemainingS() / 60 + 1) + " min"
                                       : String("gesperrt");
        row(y, "Web", web, WebUi::unlocked() ? TFT_ORANGE : TFT_WHITE); y += dy + 6;
    }

    const char* labels[SysRowCount] = {
        "Nach Update suchen",
        us.state == Updater::State::Available ? "Update installieren" : "(kein Update zum Installieren)",
        WebUi::unlocked() && !WebUi::setupActive() ? "Web-Freigabe beenden" : "Web-Freigabe (10 min)",
        WebUi::setupActive() ? "WLAN-Einrichtung beenden" : "WLAN einrichten (Hotspot)",
    };
    for (uint8_t r = 0; r < SysRowCount; r++) {
        bool sel = editing && systemRow == r;
        if (sel) frame.fillRect(2, y - 2, W - 4, 21, TFT_DARKGREY);
        bool dim = r == RowInstall && us.state != Updater::State::Available;
        text(10, y, labels[r], dim ? TFT_DARKGREY : TFT_WHITE);
        y += 22;
    }
    if (!editing) text(10, H - 18, "Druecken = Menue", TFT_DARKGREY);
}

// Während eines Updates über jede Seite legen
bool drawUpdateOverlay() {
    Updater::Status us = Updater::status();
    bool ota = us.state == Updater::State::Installing || us.state == Updater::State::Done;
    if (!ota && !WebUi::uploading()) return false;
    uint8_t pct = ota ? us.progress : WebUi::uploadProgress();
    frame.fillRect(20, 70, W - 40, 100, TFT_NAVY);
    frame.drawRect(20, 70, W - 40, 100, TFT_WHITE);
    frame.setTextDatum(TC_DATUM);
    frame.setTextColor(TFT_WHITE);
    frame.drawString("Firmware-Update", W / 2, 80, 4);
    frame.drawString(ota ? us.message : "Upload ...", W / 2, 110, 2);
    frame.drawRect(40, 138, W - 80, 16, TFT_WHITE);
    frame.fillRect(42, 140, (W - 84) * pct / 100, 12, TFT_GREEN);
    return true;
}

void draw() {
    frame.fillSprite(TFT_BLACK);
    drawHeader();
    switch (page) {
        case Page::Status:     drawStatus(); break;
        case Page::Network:    drawNetwork(); break;
        case Page::Switch:     drawSwitch(); break;
        case Page::DmxMonitor: drawDmxMonitor(); break;
        case Page::ArtMonitor:  drawNetMonitor(false); break;
        case Page::SacnMonitor: drawNetMonitor(true); break;
        case Page::ArtNodes:   drawArtNodes(); break;
        case Page::Send:       drawSend(); break;
        case Page::Bridge:     drawBridge(); break;
        case Page::System:     drawSystem(); break;
        default: break;
    }
    drawUpdateOverlay();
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
        if (dir) Router::setUniverse((int32_t)Router::universe() + dir);
        if (e == Input::Event::Click || e == Input::Event::Back) bridgeAdjust = false;
        return;
    }
    if (dir) bridgeRow = (bridgeRow + RowCount + dir) % RowCount;
    if (e == Input::Event::Back) editing = false;   // Bridge läuft im Hintergrund weiter
    if (e != Input::Event::Click) return;
    bool on = isBridge(Router::route());
    switch (bridgeRow) {
        case RowMode:
            bridgeMode = bridgeMode == Router::Route::NetToDmx ? Router::Route::DmxToNet
                                                              : Router::Route::NetToDmx;
            if (on) Router::start(bridgeMode);   // laufende Bridge direkt umschalten
            break;
        case RowProtocol:
            Router::setProtocol(Router::protocol() == Router::Protocol::ArtNet ? Router::Protocol::Sacn
                                                                               : Router::Protocol::ArtNet);
            if (on) Router::start(Router::route());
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
        case Page::SacnMonitor:
            if (dir) scrollGrid(sacnFirst, dir);
            if (e == Input::Event::Click && Sacn::universeCount()) {
                sacnSel = (sacnSel + 1) % Sacn::universeCount();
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
        case Page::System:
            if (dir) systemRow = (systemRow + SysRowCount + dir) % SysRowCount;
            if (e == Input::Event::Back) editing = false;
            if (e == Input::Event::Click) {
                switch (systemRow) {
                    case RowCheck:   Updater::check(); break;
                    case RowInstall: Updater::install(); break;
                    case RowWeb:
                        if (WebUi::unlocked() && !WebUi::setupActive()) WebUi::lock(); else WebUi::unlock();
                        break;
                    case RowSetup:
                        if (WebUi::setupActive()) WebUi::stopSetup(); else WebUi::startSetup();
                        break;
                }
            }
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
        case Page::SacnMonitor:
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
        case Page::System:
            editing = true;
            systemRow = RowCheck;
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
        Router::setTarget(t == Router::Target::Xlr ? Router::Target::Net
                        : t == Router::Target::Net ? Router::Target::Both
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
