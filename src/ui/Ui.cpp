#include "Ui.h"
#include "Touch.h"
#include "Keyboard.h"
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
#include "sys/Power.h"
#include "net/Ping.h"
#include "dmx/Rdm.h"
#include "sys/WebUi.h"
#include "sys/WifiTool.h"
#include "sys/Ble.h"
#include <WiFi.h>

namespace Ui {
namespace {

TFT_eSPI tft;
TFT_eSprite frame(&tft);   // ganzer Bildschirm im RAM -> kein Flackern

const int W = 320;
const int H = 240;
const int TITLE_H = 24;            // blaue Kopfzeile
const int HEADER_H = TITLE_H;
const int MENU_ROW_H = 24;         // Zeilenhöhe im Hauptmenü
const uint16_t GRID_PER_PAGE = 32;

enum class Page : uint8_t {
    Status, Network, PingPage, Switch, DmxMonitor, DmxTiming, ArtMonitor, SacnMonitor, ArtNodes,
    RdmPage, Send, Bridge, System, Count
};
const char* PAGE_TITLES[] = {
    "Status", "Netzwerk", "Ping", "Switch (LLDP/CDP)", "DMX Monitor", "DMX Timing",
    "Art-Net Monitor", "sACN Monitor", "Art-Net Nodes", "RDM", "Senden", "Bridge", "System"
};

Page page = Page::Status;
bool editing = false;
bool inMenu = true;      // Hauptmenü: Seiten untereinander, Öffnen per Klick
uint8_t menuSel = 0;     // markierter Menüpunkt
uint8_t menuTop = 0;     // erster sichtbarer Menüpunkt (Scrollen)
bool menuFollow = true;  // false: per Touch gescrollt, Auswahl muss nicht sichtbar sein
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
// Ping
enum PingTarget : uint8_t { PingGateway, PingDns, PingSwitch, PingInternet, PingCustom, PingCount };
uint8_t pingRow = PingGateway;
uint8_t customIp[4] = {192, 168, 1, 1};
int8_t ipOctet = -1;               // >= 0: Oktett der eigenen IP wird bearbeitet
// RDM
uint8_t rdmSel = 0;
uint8_t rdmTop = 0;      // erstes sichtbares RDM-Gerät
bool rdmFollow = true;
const uint8_t RDM_VISIBLE = 9;
bool rdmDetail = false;
enum RdmRow : uint8_t { RdmIdentify, RdmAddress, RdmRowCount };
uint8_t rdmRow = RdmIdentify;
bool rdmAdjust = false;
uint16_t rdmNewAddress = 1;
// System
enum SystemRow : uint8_t { RowCheck, RowInstall, RowWeb, RowSetup, RowNet, RowTouch, RowBle, RowOff, SysRowCount };
uint8_t systemRow = RowCheck;
uint32_t calOkMs = 0;              // "Touch kalibriert" kurz anzeigen
uint32_t offConfirmMs = 0;         // Ausschalten: zweiter Klick innerhalb von 4 s
// System > Netzwerk-Adresse (DHCP/APIPA oder feste IP)
enum NetCfgRow : uint8_t { NetMode, NetIp, NetMask, NetGw, NetDns, NetSave, NetCfgCount };
bool netCfg = false;               // Editor offen
bool fromTouch = false;            // aktuelles Ereignis kommt vom Touch (nicht vom Drehknopf)

// Bildschirmtastatur: wofür sie gerade offen ist
enum class KbFor : uint8_t { None, NetAddr, WifiSsid, WifiPass };
KbFor kbFor = KbFor::None;
uint8_t kbNetRow = 0;

// WLAN einrichten (System -> WLAN einrichten)
bool wifiCfg = false;
uint8_t wifiRow = 0, wifiTop = 0;
bool wifiFollow = true;
String wifiNewSsid;
const uint8_t WIFI_VISIBLE = 8;
const int WIFI_ROW_H = 20;
enum class WifiItem : uint8_t { Net, Other, Hotspot, Forget, Rescan };
uint8_t netRow = NetMode;
int8_t netOctet = -1;              // >= 0: Oktett wird bearbeitet
bool netStatic = false;
uint8_t netAddr[4][4];             // Entwurf: IP, Maske, Gateway, DNS

// Touch: antippbare Zeilen, werden beim Zeichnen eingetragen
struct Hit {
    int16_t y0, y1;
    uint8_t* sel;
    uint8_t index;
};
const uint8_t MAX_HITS = 12;
Hit hits[MAX_HITS];
uint8_t hitCount = 0;

void hitRow(int y, int h, uint8_t& sel, uint8_t index) {
    if (hitCount < MAX_HITS) hits[hitCount++] = {(int16_t)y, (int16_t)(y + h), &sel, index};
}

const Hit* findHit(int y) {
    for (uint8_t i = 0; i < hitCount; i++) {
        if (y >= hits[i].y0 && y < hits[i].y1) return &hits[i];
    }
    return nullptr;
}

// ---------- Hilfsfunktionen ----------

String clip(const String& s, unsigned maxLen) {
    if (s.length() <= maxLen) return s;
    return s.substring(0, maxLen - 1) + "~";
}

void row(int y, const char* label, const String& value, uint16_t color = TFT_WHITE) {
    frame.setTextDatum(TL_DATUM);
    frame.setTextColor(TFT_LIGHTGREY);
    frame.drawString(label, 8, y, 2);
    frame.setTextColor(color);
    frame.drawString(clip(value, 28), 100, y, 2);
}

void text(int x, int y, const String& s, uint16_t color = TFT_WHITE, uint8_t font = 2) {
    frame.setTextDatum(TL_DATUM);
    frame.setTextColor(color);
    frame.drawString(s, x, y, font);
}

String ipOrDash(const IPAddress& ip, bool valid) {
    return valid ? ip.toString() : String("-");
}

bool isBridge(Router::Route r) {
    return r == Router::Route::NetToDmx || r == Router::Route::DmxToNet;
}

void indicator(int x, const char* label, uint16_t color) {
    frame.fillCircle(x, TITLE_H / 2, 5, color);
    frame.setTextDatum(MR_DATUM);
    frame.setTextColor(TFT_WHITE, TFT_NAVY);
    frame.drawString(label, x - 8, TITLE_H / 2, 1);
}

void drawHeader() {
    frame.fillRect(0, 0, W, TITLE_H, TFT_NAVY);
    frame.setTextColor(TFT_WHITE, TFT_NAVY);
    frame.setTextDatum(ML_DATUM);
    frame.drawString(inMenu ? String(SHARKIE_NAME) : String("< ") + PAGE_TITLES[(int)page], 6, TITLE_H / 2, 2);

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
    // Akku / externe Versorgung
    frame.setTextDatum(MR_DATUM);
    if (Power::external()) {
        frame.setTextColor(TFT_GREEN, TFT_NAVY);
        frame.drawString(Power::batteryPresent() ? String("+") + Power::batteryPercent() + "%" : String("ext"),
                         W - 132, TITLE_H / 2, 1);
    } else if (Power::batteryPresent()) {
        uint8_t pct = Power::batteryPercent();
        frame.setTextColor(pct < 15 ? TFT_RED : pct < 30 ? TFT_ORANGE : TFT_WHITE, TFT_NAVY);
        frame.drawString(String(pct) + "%", W - 132, TITLE_H / 2, 1);
    }
    indicator(W - 98, "ETH", n.linkUp ? TFT_GREEN : TFT_RED);
    indicator(W - 54, "NET", netActive ? TFT_GREEN : TFT_DARKGREY);
    indicator(W - 10, "DMX", dmxColor);
}

// Hauptmenü: alle Seiten untereinander, System ganz unten
void drawMenu() {
    const int n = (int)Page::Count;
    const int visible = (H - HEADER_H) / MENU_ROW_H;
    if (menuFollow) {
        if (menuSel < menuTop) menuTop = menuSel;
        if (menuSel >= menuTop + visible) menuTop = menuSel - visible + 1;
    }
    if (menuTop > n - visible) menuTop = n > visible ? n - visible : 0;
    for (int i = 0; i < visible && menuTop + i < n; i++) {
        uint8_t idx = menuTop + i;
        int y = HEADER_H + i * MENU_ROW_H;
        bool sel = idx == menuSel;
        if (sel) frame.fillRect(0, y, W - 8, MENU_ROW_H, TFT_DARKGREY);
        else if (i > 0) frame.drawFastHLine(8, y, W - 24, 0x2104);
        frame.setTextDatum(ML_DATUM);
        frame.setTextColor(TFT_WHITE);
        frame.drawString(PAGE_TITLES[idx], 12, y + MENU_ROW_H / 2, 2);
        frame.setTextDatum(MR_DATUM);
        frame.setTextColor(sel ? TFT_WHITE : TFT_DARKGREY);
        frame.drawString(">", W - 16, y + MENU_ROW_H / 2, 2);
        hitRow(y, MENU_ROW_H, menuSel, idx);
    }
    // Bildlaufleiste rechts
    int trackH = H - HEADER_H;
    int barH = trackH * visible / n;
    int barY = HEADER_H + (trackH - barH) * menuTop / (n - visible > 0 ? n - visible : 1);
    frame.fillRect(W - 4, HEADER_H, 3, trackH, 0x2104);
    frame.fillRect(W - 4, barY, 3, barH, TFT_LIGHTGREY);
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
    if (n.hasIp) {
        row(y, "IP", n.ip.toString() + "  (" + Network::modeText(n.mode) + ")",
            n.mode == AddrMode::Apipa ? TFT_ORANGE : TFT_WHITE);
    } else {
        row(y, "IP", n.linkUp ? "warte auf DHCP" : "-", n.linkUp ? TFT_ORANGE : TFT_WHITE);
    }
    y += dy;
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
    frame.setTextColor(TFT_DARKGREY);
    frame.drawString(String(SHARKIE_NAME " v" SHARKIE_VERSION), W / 2, H - 2, 1);
}

void drawNetwork() {
    const NetStatus& n = Network::status();
    int y = HEADER_H + 8;
    const int dy = 22;
    row(y, "Link", n.linkUp ? "verbunden" : "kein Link", n.linkUp ? TFT_GREEN : TFT_RED); y += dy;
    row(y, "Speed", n.linkUp ? String(n.speedMbps) + " Mbit/s " + (n.fullDuplex ? "FD" : "HD") : "-"); y += dy;
    row(y, "MAC", n.mac.length() ? n.mac : "-"); y += dy;
    String ipText = ipOrDash(n.ip, n.hasIp);
    if (n.hasIp) ipText += "  (" + String(Network::modeText(n.mode)) + ")";
    else if (n.linkUp) ipText = "warte auf DHCP";
    row(y, "IP", ipText, n.hasIp && n.mode == AddrMode::Apipa ? TFT_ORANGE : TFT_WHITE); y += dy;
    row(y, "Maske", ipOrDash(n.subnet, n.hasIp)); y += dy;
    row(y, "Gateway", ipOrDash(n.gateway, n.hasIp && (uint32_t)n.gateway)); y += dy;
    row(y, "DNS", ipOrDash(n.dns, n.hasIp && (uint32_t)n.dns)); y += dy;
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
        text(8, y, "Drehen         = Ziel wechseln", TFT_DARKGREY); y += 18;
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
        if (!bridgeAdjust) hitRow(y - 2, 24, bridgeRow, r);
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

IPAddress pingTargetIp(uint8_t t, bool& valid) {
    const NetStatus& n = Network::status();
    valid = n.hasIp;
    switch (t) {
        case PingGateway: return n.gateway;
        case PingDns:     return n.dns;
        case PingSwitch: {
            Neighbor nb = Lldp::neighbor();
            valid = valid && nb.valid && nb.hasMgmtIp;
            return nb.mgmtIp;
        }
        case PingInternet: return IPAddress(1, 1, 1, 1);
        default: return IPAddress(customIp[0], customIp[1], customIp[2], customIp[3]);
    }
}

void drawPing() {
    const char* names[PingCount] = {"Gateway", "DNS lokal", "Switch", "DNS 1.1.1.1", "Eigene IP"};
    int y = HEADER_H + 4;
    Ping::Stats ps = Ping::stats();
    for (uint8_t t = 0; t < PingCount; t++) {
        bool valid;
        IPAddress ip = pingTargetIp(t, valid);
        bool sel = editing && pingRow == t;
        if (sel) frame.fillRect(2, y - 1, W - 4, 19, TFT_DARKGREY);
        if (ipOctet < 0) hitRow(y - 1, 19, pingRow, t);
        bool active = ps.running && ps.target == ip && valid;
        text(8, y, names[t], active ? TFT_GREEN : TFT_LIGHTGREY);
        if (t == PingCustom && ipOctet >= 0) {
            int x = 100;
            for (int o = 0; o < 4; o++) {
                String part = String(customIp[o]);
                uint16_t c = o == ipOctet ? TFT_YELLOW : TFT_WHITE;
                text(x, y, part, c);
                x += frame.textWidth(part, 2);
                if (o < 3) { text(x, y, ".", TFT_WHITE); x += frame.textWidth(".", 2); }
            }
        } else {
            text(100, y, valid ? ip.toString() : String("-"), valid ? TFT_WHITE : TFT_DARKGREY);
        }
        y += 19;
    }
    y += 4;
    frame.drawFastHLine(0, y, W, TFT_DARKGREY);
    y += 6;
    if (!ps.running) {
        text(8, y, editing ? "Druecken = Ping starten/stoppen" : "Druecken = Ziel waehlen", TFT_DARKGREY);
        return;
    }
    uint32_t lost = ps.sent - ps.received;
    uint32_t lossPct = ps.sent ? lost * 100 / ps.sent : 0;
    text(8, y, "Ping " + ps.target.toString(), TFT_YELLOW); y += 20;
    if (ps.sent == 0) {
        text(8, y, "warte ...", TFT_LIGHTGREY);
        return;
    }
    text(8, y, ps.lastOk ? "Antwort " + String(ps.lastMs) + " ms  TTL " + ps.ttl : String("Zeitueberschreitung"),
         ps.lastOk ? TFT_GREEN : TFT_RED, 4); y += 28;
    text(8, y, String(ps.received) + "/" + ps.sent + " Antworten, " + lossPct + "% Verlust",
         lossPct == 0 ? TFT_WHITE : TFT_ORANGE); y += 18;
    if (ps.received) {
        text(8, y, "min " + String(ps.minMs) + "  avg " + String(ps.sumMs / ps.received) + "  max " +
             String(ps.maxMs) + " ms", TFT_LIGHTGREY);
    }
}

void timingRow(int y, const char* label, uint32_t last, uint32_t mn, uint32_t mx, uint32_t limit) {
    text(8, y, label, TFT_LIGHTGREY);
    if (last == 0) { text(70, y, "-", TFT_DARKGREY); return; }
    text(70, y, String(last) + " us", mn < limit ? TFT_RED : TFT_GREEN, 4);
    text(190, y + 6, "min " + String(mn), mn < limit ? TFT_RED : TFT_WHITE);
    text(255, y + 6, "max " + String(mx), TFT_WHITE);
}

void drawDmxTiming() {
    const Dmx::Stats& d = Dmx::stats();
    int y = HEADER_H + 6;
    if (Dmx::mode() == Dmx::Mode::Send) {
        text(8, y, "Sharkie sendet gerade selbst.", TFT_ORANGE);
        return;
    }
    if (!d.signal) {
        text(8, y, "Kein DMX am Eingang.", TFT_DARKGREY);
        return;
    }
    timingRow(y, "Break", d.breakUs, d.breakMin, d.breakMax, Dmx::BREAK_MIN_US); y += 34;
    timingRow(y, "MAB", d.mabUs, d.mabMin, d.mabMax, Dmx::MAB_MIN_US); y += 34;
    char info[64];
    snprintf(info, sizeof(info), "%.1f fps   %u Kanaele   SC 0x%02X", d.fps, d.slots, d.startCode);
    text(8, y, info, TFT_WHITE); y += 20;
    snprintf(info, sizeof(info), "%lu Pakete   %lu Fehler", (unsigned long)d.packets, (unsigned long)d.errors);
    text(8, y, info, d.errors ? TFT_ORANGE : TFT_WHITE); y += 24;
    text(8, y, "Norm: Break >= 88 us, MAB >= 8 us", TFT_DARKGREY); y += 18;
    text(8, y, "Druecken = Min/Max zuruecksetzen", TFT_DARKGREY);
}

void drawRdm() {
    bool busy = Rdm::busy();
    uint8_t count = Rdm::count();
    int y = HEADER_H + 4;
    String m = Rdm::message();
    if (!rdmDetail) {
        text(6, y, m.length() ? m : String("Druecken = Geraete suchen"),
             Rdm::state() == Rdm::State::Error ? TFT_ORANGE : busy ? TFT_YELLOW : TFT_LIGHTGREY);
        y += 20;
        if (count == 0) {
            text(8, y + 10, "Sharkie muss der einzige Sender", TFT_DARKGREY);
            text(8, y + 28, "auf der Linie sein: Pult abziehen!", TFT_DARKGREY);
            text(8, y + 52, "Lang druecken = neu suchen", TFT_DARKGREY);
            return;
        }
        if (rdmSel >= count) rdmSel = 0;
        if (rdmFollow) {
            if (rdmSel < rdmTop) rdmTop = rdmSel;
            if (rdmSel >= rdmTop + RDM_VISIBLE) rdmTop = rdmSel - RDM_VISIBLE + 1;
        }
        if (rdmTop + RDM_VISIBLE > count) rdmTop = count > RDM_VISIBLE ? count - RDM_VISIBLE : 0;
        for (uint8_t i = rdmTop; i < count && y < H - 18; i++) {
            Rdm::Device d = Rdm::device(i);
            if (editing && i == rdmSel) frame.fillRect(2, y - 1, W - 4, 19, TFT_DARKGREY);
            if (!busy) hitRow(y - 1, 19, rdmSel, i);
            String name = d.label[0] ? d.label : d.model[0] ? d.model : Rdm::uidText(d);
            text(6, y, d.address && d.address != 0xFFFF ? String(d.address) : String("-"), TFT_YELLOW);
            text(46, y, clip(name, 24), d.identify ? TFT_ORANGE : TFT_WHITE);
            y += 19;
        }
        text(6, H - 16, "Druecken = Details, lang = zurueck (Seite neu oeffnen = neu suchen)",
             TFT_DARKGREY, 1);
        return;
    }
    Rdm::Device d = Rdm::device(rdmSel);
    row(y, "UID", Rdm::uidText(d)); y += 19;
    row(y, "Hersteller", d.manufacturer[0] ? d.manufacturer : "-"); y += 19;
    row(y, "Modell", d.model[0] ? d.model : (d.infoOk ? String("ID ") + d.modelId : String("-"))); y += 19;
    row(y, "Name", d.label[0] ? d.label : "-"); y += 19;
    row(y, "Kanaele", d.infoOk ? String(d.footprint) : String("-")); y += 19;
    row(y, "Modus", d.infoOk && d.personalities ? String(d.personality) + " von " + d.personalities : String("-"));
    y += 24;
    const char* labels[RdmRowCount] = {"Identify", "Startadresse"};
    String values[RdmRowCount] = {
        d.identify ? "AN" : "aus",
        rdmAdjust ? String(rdmNewAddress) + "  (Druecken = setzen)" : String(d.address),
    };
    for (uint8_t r = 0; r < RdmRowCount; r++) {
        if (rdmRow == r) frame.fillRect(2, y - 1, W - 4, 20, rdmAdjust ? TFT_OLIVE : TFT_DARKGREY);
        if (!rdmAdjust && !busy) hitRow(y - 1, 21, rdmRow, r);
        text(8, y, labels[r], TFT_LIGHTGREY);
        text(110, y, values[r], r == 0 && d.identify ? TFT_ORANGE : TFT_WHITE);
        y += 21;
    }
    text(6, H - 16, busy ? m : String("BUT1 = zurueck zur Liste"), busy ? TFT_YELLOW : TFT_DARKGREY, 1);
}

const char* const* netNames() {
    static const char* n[NetCfgCount] = {"Adresse", "IP", "Maske", "Gateway", "DNS", ""};
    return n;
}

void drawNetConfig() {
    const char* const* names = netNames();
    int y = HEADER_H + 6;
    for (uint8_t r = 0; r < NetCfgCount; r++) {
        bool sel = netRow == r;
        if (sel) frame.fillRect(2, y - 2, W - 4, 22, TFT_DARKGREY);
        if (netOctet < 0) hitRow(y - 2, 22, netRow, r);
        bool dim = !netStatic && r >= NetIp && r <= NetDns;
        uint16_t c = dim ? TFT_DARKGREY : TFT_WHITE;
        if (r == NetMode) {
            text(8, y, names[r], TFT_LIGHTGREY);
            text(100, y, netStatic ? "fest (statisch)" : "automatisch (DHCP/APIPA)", TFT_WHITE);
        } else if (r == NetSave) {
            text(8, y, "Speichern und anwenden", TFT_GREEN);
        } else {
            text(8, y, names[r], dim ? TFT_DARKGREY : TFT_LIGHTGREY);
            const uint8_t* a = netAddr[r - NetIp];
            int x = 100;
            for (int o = 0; o < 4; o++) {
                String part = String(a[o]);
                text(x, y, part, sel && netOctet == o ? TFT_YELLOW : c);
                x += frame.textWidth(part, 2);
                if (o < 3) { text(x, y, ".", c); x += frame.textWidth(".", 2); }
            }
        }
        y += 22;
    }
    y += 6;
    frame.drawFastHLine(0, y, W, TFT_DARKGREY);
    y += 6;
    const char* hint = netOctet >= 0 ? "Drehen = Wert, Druecken = naechste Zahl"
                     : netStatic     ? "Antippen = Ziffernblock, Knopf = Zahl fuer Zahl"
                                     : "Ohne DHCP nach 10 s: 169.254.x.y";
    text(8, y, hint, TFT_DARKGREY);
}

void openNetConfig() {
    StaticIpConfig c = Settings::staticIp();
    const NetStatus& n = Network::status();
    netStatic = c.enabled;
    IPAddress v[4] = {c.ip, c.mask, c.gateway, c.dns};
    if (!(uint32_t)c.ip) {               // noch nie eingestellt: aktuelle Adresse vorschlagen
        if (n.hasIp && n.mode == AddrMode::Dhcp) {
            v[0] = n.ip; v[1] = n.subnet; v[2] = n.gateway; v[3] = n.dns;
        } else {
            v[0] = IPAddress(192, 168, 1, 50); v[1] = IPAddress(255, 255, 255, 0);
            v[2] = IPAddress(0, 0, 0, 0); v[3] = IPAddress(0, 0, 0, 0);
        }
    }
    for (int i = 0; i < 4; i++)
        for (int o = 0; o < 4; o++) netAddr[i][o] = v[i][o];
    netRow = NetMode;
    netOctet = -1;
    netCfg = true;
}

void saveNetConfig() {
    StaticIpConfig c;
    c.enabled = netStatic;
    IPAddress* dst[4] = {&c.ip, &c.mask, &c.gateway, &c.dns};
    for (int i = 0; i < 4; i++)
        *dst[i] = IPAddress(netAddr[i][0], netAddr[i][1], netAddr[i][2], netAddr[i][3]);
    if (c.enabled && (!(uint32_t)c.ip || !(uint32_t)c.mask)) return;   // unvollständig
    Settings::setStaticIp(c);
    Network::applyConfig();
    netCfg = false;
}

void handleNetConfig(Input::Event e, int dir) {
    if (netOctet >= 0) {
        uint8_t* a = netAddr[netRow - NetIp];
        if (dir) a[netOctet] = (uint8_t)(a[netOctet] + dir);
        if (e == Input::Event::Click && ++netOctet > 3) netOctet = -1;
        if (e == Input::Event::Back) netOctet = -1;
        return;
    }
    if (dir) {
        do {
            netRow = (netRow + NetCfgCount + dir) % NetCfgCount;
        } while (!netStatic && netRow >= NetIp && netRow <= NetDns);
    }
    if (e == Input::Event::Back) netCfg = false;          // abbrechen, nichts speichern
    if (e != Input::Event::Click) return;
    if (netRow == NetMode) netStatic = !netStatic;
    else if (netRow == NetSave) saveNetConfig();
    else if (netStatic && fromTouch) {          // Touch: Ziffernblock
        kbFor = KbFor::NetAddr;
        kbNetRow = netRow;
        const uint8_t* a = netAddr[netRow - NetIp];
        Keyboard::open(Keyboard::Layout::Numeric, String(netNames()[netRow]) + " eingeben",
                       IPAddress(a[0], a[1], a[2], a[3]).toString(), 15);
    }
    else if (netStatic) netOctet = 0;           // Drehknopf: Zahl für Zahl
}

// ---------- WLAN einrichten ----------

// Zeilen der WLAN-Seite: gefundene Netze, dann die Aktionen
uint8_t wifiItems(WifiItem* items, uint8_t* netIdx) {
    uint8_t n = 0;
    for (uint8_t i = 0; i < WifiTool::count(); i++) { items[n] = WifiItem::Net; netIdx[n++] = i; }
    items[n++] = WifiItem::Rescan;
    items[n++] = WifiItem::Other;
    items[n++] = WifiItem::Hotspot;
    if (Settings::hasWifi()) items[n++] = WifiItem::Forget;
    return n;
}

void openWifiCfg() {
    wifiCfg = true;
    wifiRow = wifiTop = 0;
    wifiFollow = true;
    WifiTool::resetTest();
    WifiTool::startScan();
}

String signalBars(int8_t rssi) {
    return rssi > -55 ? "||||" : rssi > -67 ? "|||" : rssi > -78 ? "||" : "|";
}

void drawWifiCfg() {
    int y = HEADER_H + 4;
    WifiTool::Test t = WifiTool::testState();
    String ssid = Settings::wifiSsid();
    if (t == WifiTool::Test::Connecting) {
        text(6, y, "Teste " + clip(ssid, 22) + " ...", TFT_YELLOW);
    } else if (t == WifiTool::Test::Ok) {
        text(6, y, "Verbunden: " + WifiTool::testIp().toString(), TFT_GREEN);
    } else if (t == WifiTool::Test::Failed) {
        text(6, y, "Keine Verbindung - Passwort falsch?", TFT_ORANGE);
    } else if (Settings::hasWifi()) {
        text(6, y, "Gespeichert: " + clip(ssid, 26), TFT_LIGHTGREY);
    } else {
        text(6, y, "Noch kein WLAN gespeichert", TFT_LIGHTGREY);
    }
    y += 18;
    text(6, y, WifiTool::scanning() ? String("Suche Netze ...")
             : String(WifiTool::count()) + " Netz(e) gefunden, antippen:",
         WifiTool::scanning() ? TFT_YELLOW : TFT_DARKGREY);
    y += 20;

    WifiItem items[20];
    uint8_t netIdx[20];
    uint8_t n = wifiItems(items, netIdx);
    if (wifiRow >= n) wifiRow = n - 1;
    uint8_t visible = (H - y) / WIFI_ROW_H;
    if (wifiFollow) {
        if (wifiRow < wifiTop) wifiTop = wifiRow;
        if (wifiRow >= wifiTop + visible) wifiTop = wifiRow - visible + 1;
    }
    if (wifiTop + visible > n) wifiTop = n > visible ? n - visible : 0;
    for (uint8_t i = wifiTop; i < n && i < wifiTop + visible; i++) {
        bool sel = editing && i == wifiRow;
        if (sel) frame.fillRect(2, y - 2, W - 10, WIFI_ROW_H, TFT_DARKGREY);
        hitRow(y - 2, WIFI_ROW_H, wifiRow, i);
        switch (items[i]) {
            case WifiItem::Net: {
                const WifiTool::Net& w = WifiTool::net(netIdx[i]);
                bool saved = Settings::hasWifi() && ssid == w.ssid;
                text(8, y, clip(w.ssid, 24), saved ? TFT_GREEN : TFT_WHITE);
                text(232, y, w.open ? "offen" : "", TFT_ORANGE, 1);
                text(270, y, signalBars(w.rssi), TFT_GREEN);
                break;
            }
            case WifiItem::Rescan:  text(8, y, "Neu suchen", TFT_LIGHTGREY); break;
            case WifiItem::Other:   text(8, y, "Anderes Netz: Name eingeben", TFT_LIGHTGREY); break;
            case WifiItem::Hotspot: text(8, y, "Mit dem Handy einrichten (Hotspot)", TFT_LIGHTGREY); break;
            case WifiItem::Forget:  text(8, y, "Gespeichertes WLAN loeschen", TFT_ORANGE); break;
        }
        y += WIFI_ROW_H;
    }
    if (n > visible) {     // Bildlaufleiste
        int top = HEADER_H + 42, trackH = H - top;
        int barH = trackH * visible / n;
        frame.fillRect(W - 4, top, 3, trackH, 0x2104);
        frame.fillRect(W - 4, top + (trackH - barH) * wifiTop / (n - visible), 3, barH, TFT_LIGHTGREY);
    }
}

void handleWifiCfg(Input::Event e, int dir) {
    WifiItem items[20];
    uint8_t netIdx[20];
    uint8_t n = wifiItems(items, netIdx);
    if (dir) {
        if (!wifiFollow && (wifiRow < wifiTop || wifiRow >= wifiTop + WIFI_VISIBLE)) wifiRow = wifiTop;
        else wifiRow = (wifiRow + n + dir) % n;
        wifiFollow = true;
    }
    if (e == Input::Event::Back) { wifiCfg = false; return; }
    if (e != Input::Event::Click || wifiRow >= n) return;
    switch (items[wifiRow]) {
        case WifiItem::Net: {
            const WifiTool::Net& w = WifiTool::net(netIdx[wifiRow]);
            wifiNewSsid = w.ssid;
            if (w.open) {
                Settings::setWifi(wifiNewSsid, "");
                WifiTool::startTest();
            } else {
                kbFor = KbFor::WifiPass;
                Keyboard::open(Keyboard::Layout::Text, "Passwort fuer " + clip(wifiNewSsid, 20), "", 63);
            }
            break;
        }
        case WifiItem::Rescan:
            WifiTool::startScan();
            break;
        case WifiItem::Other:
            kbFor = KbFor::WifiSsid;
            Keyboard::open(Keyboard::Layout::Text, "WLAN-Name (SSID)", "", 32);
            break;
        case WifiItem::Hotspot:
            wifiCfg = false;
            WebUi::startSetup();
            break;
        case WifiItem::Forget:
            Settings::clearWifi();
            WifiTool::resetTest();
            wifiRow = 0;
            break;
    }
}

// Tastatur fertig (OK) oder abgebrochen
void keyboardResult(Keyboard::Result r) {
    if (r == Keyboard::Result::None) return;
    String v = Keyboard::value();
    if (r == Keyboard::Result::Cancel) {
        Keyboard::close();
        kbFor = KbFor::None;
        return;
    }
    switch (kbFor) {
        case KbFor::NetAddr: {
            IPAddress ip;
            int dots = 0;
            for (unsigned i = 0; i < v.length(); i++) if (v[i] == '.') dots++;
            if (dots != 3 || !ip.fromString(v)) {
                Keyboard::setError("Ungueltig, Beispiel: 192.168.1.50");
                return;
            }
            for (int o = 0; o < 4; o++) netAddr[kbNetRow - NetIp][o] = ip[o];
            break;
        }
        case KbFor::WifiSsid:
            v.trim();
            if (!v.length()) { Keyboard::setError("Bitte einen Namen eingeben"); return; }
            wifiNewSsid = v;
            kbFor = KbFor::WifiPass;
            Keyboard::open(Keyboard::Layout::Text, "Passwort (leer = offenes Netz)", "", 63);
            return;
        case KbFor::WifiPass:
            if (v.length() && v.length() < 8) {
                Keyboard::setError("WLAN-Passwoerter haben mind. 8 Zeichen");
                return;
            }
            Settings::setWifi(wifiNewSsid, v);
            WifiTool::startTest();
            break;
        default:
            break;
    }
    Keyboard::close();
    kbFor = KbFor::None;
}

void drawSystem() {
    if (netCfg) { drawNetConfig(); return; }
    if (wifiCfg) { drawWifiCfg(); return; }
    Updater::Status us = Updater::status();
    int y = HEADER_H + 6;
    const int dy = 17;   // eng, damit alle System-Zeilen passen
    int rowH = 19;
    if (WebUi::setupActive()) {
        int boxTop = y - 2;
        text(10, y, "WLAN-Einrichtung: mit dem Handy", TFT_YELLOW); y += 19;
        row(y, "WLAN", WebUi::setupSsid(), TFT_WHITE); y += dy;
        row(y, "Passwort", WebUi::setupPassword(), TFT_WHITE); y += dy;
        row(y, "Seite", "http://" + WiFi.softAPIP().toString(), TFT_WHITE); y += dy;
        frame.drawRect(4, boxTop, W - 8, y - boxTop, TFT_YELLOW);
        y += 4;
        rowH = 17;   // sonst passen die Zeilen nicht mehr
    } else {
        if (Signature::keyConfigured()) row(y, "Version", SHARKIE_VERSION);
        else row(y, "Version", String(SHARKIE_VERSION) + "  (kein Schluessel!)", TFT_ORANGE);
        y += dy;
        uint16_t uc = us.state == Updater::State::Available ? TFT_YELLOW
                    : us.state == Updater::State::Failed    ? TFT_ORANGE : TFT_WHITE;
        String um = us.message[0] ? String(us.message) : String(Updater::stateText(us.state));
        if (us.viaWifi && us.state != Updater::State::Idle) um += " (WLAN)";
        row(y, "Update", um, uc); y += dy;
        String bat = Power::batteryPresent() ? String(Power::batteryVolts(), 2) + " V, " +
                                               Power::batteryPercent() + "%" : String("nicht erkannt");
        if (Power::external()) bat += " (laedt / extern)";
        row(y, "Akku", bat); y += dy + 4;
    }

    bool confirmOff = offConfirmMs && millis() - offConfirmMs < 4000;
    String webLabel = WebUi::unlocked() && !WebUi::setupActive()
        ? "Web-Freigabe beenden (noch " + String(WebUi::unlockRemainingS() / 60 + 1) + " min)"
        : String("Web-Freigabe (10 min)");
    String labels[SysRowCount] = {
        "Nach Update suchen",
        us.state == Updater::State::Available ? "Update installieren" : "(kein Update zum Installieren)",
        webLabel,
        WebUi::setupActive() ? "WLAN-Einrichtung beenden" : "WLAN einrichten",
        Settings::staticIp().enabled ? "Netzwerk-Adresse: fest" : "Netzwerk-Adresse: DHCP",
        Touch::calibrated() ? "Touch neu kalibrieren" : "Touch kalibrieren",
        !Ble::enabled()  ? String("Bluetooth (App): aus")
        : Ble::connected() ? String("Bluetooth: Handy verbunden")
                           : "Bluetooth an: " + Ble::deviceName(),
        confirmOff ? "Nochmal druecken = AUS" : "Ausschalten",
    };
    for (uint8_t r = 0; r < SysRowCount; r++) {
        bool sel = editing && systemRow == r;
        if (sel) frame.fillRect(2, y - 2, W - 4, rowH, TFT_DARKGREY);
        hitRow(y - 2, rowH, systemRow, r);
        bool dim = r == RowInstall && us.state != Updater::State::Available;
        uint16_t c = dim ? TFT_DARKGREY : r == RowOff && confirmOff ? TFT_ORANGE
                   : r == RowBle && Ble::connected() ? TFT_GREEN : TFT_WHITE;
        text(10, y, labels[r], c);
        y += rowH;
    }
}

void drawCalibration() {
    frame.fillSprite(TFT_BLACK);
    uint8_t step = Touch::calibrationStep();
    for (uint8_t i = 0; i < 4; i++) {
        int16_t x, y;
        Touch::calibrationTarget(i, x, y);
        uint16_t c = i == step ? TFT_YELLOW : i < step ? TFT_DARKGREEN : TFT_DARKGREY;
        frame.drawFastHLine(x - 12, y, 25, c);
        frame.drawFastVLine(x, y - 12, 25, c);
        if (i == step) frame.drawCircle(x, y, 8, c);
    }
    frame.setTextDatum(TC_DATUM);
    frame.setTextColor(TFT_WHITE);
    frame.drawString("Touch kalibrieren", W / 2, 70, 4);
    frame.drawString("Mit dem Stift genau auf die Mitte", W / 2, 110, 2);
    frame.drawString("des gelben Kreuzes tippen (" + String(step + 1) + "/4)", W / 2, 128, 2);
    frame.setTextColor(TFT_DARKGREY);
    frame.drawString("BUT1 = abbrechen", W / 2, 160, 2);
    if (Touch::calibrationResult() == Touch::CalResult::Failed) {
        frame.setTextColor(TFT_ORANGE);
        frame.drawString("Nicht plausibel, bitte nochmal", W / 2, 186, 2);
        frame.drawString("(jede Ecke genau einmal)", W / 2, 204, 2);
    }
    frame.pushSprite(0, 0);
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

// Bluetooth-Kopplung: Code über jeder Seite anzeigen, bis das Handy ihn bestätigt hat
void drawBlePairing() {
    uint32_t code = Ble::pairingCode();
    if (!code) return;
    frame.fillRect(20, 60, W - 40, 120, TFT_NAVY);
    frame.drawRect(20, 60, W - 40, 120, TFT_WHITE);
    frame.setTextDatum(TC_DATUM);
    frame.setTextColor(TFT_WHITE);
    frame.drawString("Bluetooth-Kopplung", W / 2, 68, 4);
    frame.drawString("Diesen Code am Handy eingeben:", W / 2, 98, 2);
    char buf[8];
    snprintf(buf, sizeof(buf), "%06lu", (unsigned long)code);
    frame.setTextColor(TFT_YELLOW);
    frame.drawString(buf, W / 2, 120, 4);
    frame.setTextColor(TFT_LIGHTGREY);
    frame.drawString("Nicht dein Handy? Bluetooth ausschalten.", W / 2, 154, 2);
}

void drawPowerOff() {
    Power::Off o = Power::offState();
    frame.setTextDatum(MC_DATUM);
    int y = H / 2 - 30;
    if (o == Power::Off::Pending) {
        frame.setTextColor(TFT_ORANGE);
        frame.drawString(Power::offWasLowBattery() ? "Akku leer" : "Ausschalten ...", W / 2, y, 4);
        return;
    }
    const char* l1;
    const char* l2;
    if (Power::offWasLowBattery()) {
        l1 = "Akku fast leer!";
        l2 = "Bitte laden (PoE oder USB)";
    } else if (Power::canPowerOff()) {
        l1 = "Akku ist getrennt";
        l2 = "Sharkie laeuft ueber PoE/USB weiter";
    } else {
        l1 = "Kein Ein/Aus-Modul";
        l2 = "PIN_POWER_OFF in pins.h ist -1";
    }
    frame.setTextColor(TFT_ORANGE);
    frame.drawString(l1, W / 2, y, 4);
    frame.setTextColor(TFT_WHITE);
    frame.drawString(l2, W / 2, y + 36, 2);
    frame.setTextColor(TFT_DARKGREY);
    frame.drawString("Druecken = weiter", W / 2, y + 66, 2);
}

void draw() {
    hitCount = 0;
    if (Touch::calibrating()) {
        drawCalibration();
        return;
    }
    frame.fillSprite(TFT_BLACK);
    drawHeader();
    if (Power::offState() != Power::Off::None) {
        drawPowerOff();
        frame.pushSprite(0, 0);
        return;
    }
    if (Keyboard::active()) {
        Keyboard::draw(frame, HEADER_H);
        drawBlePairing();
        frame.pushSprite(0, 0);
        return;
    }
    if (inMenu) {
        drawMenu();
        drawUpdateOverlay();
        drawBlePairing();
        frame.pushSprite(0, 0);
        return;
    }
    switch (page) {
        case Page::Status:     drawStatus(); break;
        case Page::Network:    drawNetwork(); break;
        case Page::PingPage:   drawPing(); break;
        case Page::DmxTiming:  drawDmxTiming(); break;
        case Page::RdmPage:    drawRdm(); break;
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
    if (calOkMs && millis() - calOkMs < 2500) {
        frame.fillRect(50, 96, W - 100, 44, TFT_DARKGREEN);
        frame.drawRect(50, 96, W - 100, 44, TFT_GREEN);
        frame.setTextDatum(MC_DATUM);
        frame.setTextColor(TFT_WHITE);
        frame.drawString("Touch kalibriert", W / 2, 118, 4);
    } else {
        calOkMs = 0;
    }
    drawUpdateOverlay();
    drawBlePairing();
    frame.pushSprite(0, 0);
}

// ---------- Bedienung ----------

void moveMenu(int dir) {
    int n = (int)Page::Count;
    if (!menuFollow) {               // nach Touch-Scrollen: am sichtbaren Bereich weitermachen
        const int visible = (H - HEADER_H) / MENU_ROW_H;
        menuFollow = true;
        if (menuSel < menuTop || menuSel >= menuTop + visible) {
            menuSel = dir > 0 ? menuTop : menuTop + visible - 1;
            return;
        }
    }
    int next = (int)menuSel + dir;
    if (next >= 0 && next < n) menuSel = next;
}

void openMenu() {
    inMenu = true;
    menuFollow = true;
    editing = false;
    menuSel = (uint8_t)page;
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
            if (e == Input::Event::Back) editing = false;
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
            if (e == Input::Event::BackLong) Dmx::setAll(0);   // BUT1 lang = alles 0
            if (e == Input::Event::Back) stopManualSend();
            break;
        case Page::Bridge:
            handleBridgeEdit(e, dir);
            break;
        case Page::PingPage:
            if (ipOctet >= 0) {
                if (dir) customIp[ipOctet] = (uint8_t)(customIp[ipOctet] + dir);
                if (e == Input::Event::Click) {
                    if (++ipOctet > 3) {
                        ipOctet = -1;
                        Ping::start(IPAddress(customIp[0], customIp[1], customIp[2], customIp[3]));
                    }
                }
                if (e == Input::Event::Back) ipOctet = -1;
                break;
            }
            if (dir) pingRow = (pingRow + PingCount + dir) % PingCount;
            if (e == Input::Event::Back) editing = false;
            if (e == Input::Event::Click) {
                bool valid;
                IPAddress ip = pingTargetIp(pingRow, valid);
                Ping::Stats ps = Ping::stats();
                if (pingRow == PingCustom && !(ps.running && ps.target == ip)) {
                    ipOctet = 0;                       // erst IP eingeben
                } else if (ps.running && ps.target == ip) {
                    Ping::stop();
                } else if (valid) {
                    Ping::start(ip);
                }
            }
            break;
        case Page::DmxTiming:
            Dmx::resetTiming();
            editing = false;
            break;
        case Page::RdmPage:
            if (Rdm::busy()) break;                    // während RDM-Vorgang nichts ändern
            if (!rdmDetail) {
                if (dir && Rdm::count()) {
                    if (!rdmFollow && (rdmSel < rdmTop || rdmSel >= rdmTop + RDM_VISIBLE)) {
                        rdmSel = dir > 0 ? rdmTop : rdmTop + RDM_VISIBLE - 1;
                        if (rdmSel >= Rdm::count()) rdmSel = Rdm::count() - 1;
                    } else {
                        rdmSel = (rdmSel + Rdm::count() + dir) % Rdm::count();
                    }
                    rdmFollow = true;
                }
                if (e == Input::Event::Click && Rdm::count()) {
                    rdmDetail = true;
                    rdmRow = RdmIdentify;
                    rdmAdjust = false;
                }
                if (e == Input::Event::Back) editing = false;
                break;
            }
            if (rdmAdjust) {
                if (dir) rdmNewAddress = constrain((int)rdmNewAddress + dir, 1, 512);
                if (e == Input::Event::Click) {
                    Rdm::setAddress(rdmSel, rdmNewAddress);
                    rdmAdjust = false;
                }
                if (e == Input::Event::Back) rdmAdjust = false;
                break;
            }
            if (dir) rdmRow = (rdmRow + RdmRowCount + dir) % RdmRowCount;
            if (e == Input::Event::Click) {
                Rdm::Device d = Rdm::device(rdmSel);
                if (rdmRow == RdmIdentify) {
                    Rdm::identify(rdmSel, !d.identify);
                } else {
                    rdmNewAddress = d.address >= 1 && d.address <= 512 ? d.address : 1;
                    rdmAdjust = true;
                }
            }
            if (e == Input::Event::Back) rdmDetail = false;
            break;
        case Page::System:
            if (netCfg) { handleNetConfig(e, dir); break; }
            if (wifiCfg) { handleWifiCfg(e, dir); break; }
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
                        if (WebUi::setupActive()) WebUi::stopSetup(); else openWifiCfg();
                        break;
                    case RowNet:
                        openNetConfig();
                        break;
                    case RowTouch:
                        Touch::startCalibration();
                        break;
                    case RowBle:
                        Ble::setEnabled(!Ble::enabled());
                        break;
                    case RowOff:
                        if (offConfirmMs && millis() - offConfirmMs < 4000) {
                            offConfirmMs = 0;
                            Power::powerOff();
                        } else {
                            offConfirmMs = millis();
                        }
                        break;
                }
            }
            break;
        default:
            editing = false;
            break;
    }
}

// Seiten, die beim Öffnen aus dem Menü direkt bedienbar sind (kein zweiter Klick).
// Senden bleibt bewusst bei "Klick = Senden starten", damit das Öffnen keine Show stört.
bool opensEditing(Page p) {
    switch (p) {
        case Page::DmxMonitor: case Page::ArtMonitor: case Page::SacnMonitor:
        case Page::Bridge: case Page::System: case Page::PingPage: case Page::RdmPage:
            return true;
        default:
            return false;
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
            netCfg = wifiCfg = false;
            systemRow = RowCheck;
            break;
        case Page::PingPage:
            editing = true;
            break;
        case Page::DmxTiming:
            Dmx::resetTiming();
            break;
        case Page::RdmPage:
            editing = true;
            rdmDetail = false;
            rdmSel = rdmTop = 0;
            rdmFollow = true;
            if (!Rdm::busy()) Rdm::discover();      // Seite öffnen = Linie neu absuchen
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
    Touch::begin(tft, W, H);
}

void handle(Input::Event e) {
    if (e == Input::Event::None) return;
    // Encoder lang drücken = zurück (außer auf Seiten, die nichts zum Verlassen haben)
    if (e == Input::Event::LongPress && (editing || Touch::calibrating())) e = Input::Event::Back;
    // BUT1 lang = zurück, nur beim Senden zusätzlich "alles 0"
    if (e == Input::Event::BackLong && !(editing && page == Page::Send)) e = Input::Event::Back;
    if (Touch::calibrating()) {
        if (e == Input::Event::Back) Touch::cancelCalibration();
        lastDrawMs = 0;
        return;
    }
    if (Power::offState() != Power::Off::None) {     // Ausschalt-Hinweis
        if (Power::offState() == Power::Off::StillPowered) Power::cancelOff();
        lastDrawMs = 0;
        return;
    }
    if (Keyboard::active()) {
        keyboardResult(Keyboard::input(e));
        lastDrawMs = 0;
        return;
    }
    if (inMenu) {
        if (e == Input::Event::Left || e == Input::Event::Right) moveMenu(dirOf(e));
        else if (e == Input::Event::Click) {
            page = (Page)menuSel;
            inMenu = false;
            if (opensEditing(page)) handleClickOnPage();
        }
    } else if (editing) {
        handleEdit(e);
        // Zurück aus der Bedienung führt auf diesen Seiten direkt ins Menü
        if (!editing && e == Input::Event::Back && opensEditing(page)) openMenu();
    } else if (e == Input::Event::Back) {
        openMenu();
    } else if ((e == Input::Event::Left || e == Input::Event::Right) && page == Page::Send) {
        // vor dem Start: Drehen = Ziel XLR / Netz / beides
        const Router::Target order[] = {Router::Target::Xlr, Router::Target::Net, Router::Target::Both};
        int i = 0;
        while (i < 3 && order[i] != Router::target()) i++;
        Router::setTarget(order[(i + 3 + dirOf(e)) % 3]);
    } else if (e == Input::Event::Click) {
        handleClickOnPage();
    } else if (e == Input::Event::LongPress) {
        openMenu();                    // lang drücken = immer zurück ins Menü
    }
    lastDrawMs = 0;   // sofort neu zeichnen
}

// Senkrechtes Ziehen: die Liste wandert mit dem Finger, ohne die Einträge auszuwählen.
// dir = +1: Finger nach oben = weiter unten liegende Einträge kommen ins Bild.
void touchScroll(int dir) {
    if (inMenu) {
        const int n = (int)Page::Count, visible = (H - HEADER_H) / MENU_ROW_H;
        int top = (int)menuTop + dir;
        if (top < 0 || top > n - visible) return;
        menuTop = top;
        menuFollow = false;
    } else if (page == Page::RdmPage && !rdmDetail) {
        int count = Rdm::count();
        int top = (int)rdmTop + dir;
        if (top < 0 || top + RDM_VISIBLE > count) return;
        rdmTop = top;
        rdmFollow = false;
    } else if (editing && page == Page::System && wifiCfg) {
        WifiItem items[20];
        uint8_t netIdx[20];
        int n = wifiItems(items, netIdx);
        int top = (int)wifiTop + dir;
        if (top < 0 || top + WIFI_VISIBLE > n) return;
        wifiTop = top;
        wifiFollow = false;
    } else if (editing && (page == Page::DmxMonitor || page == Page::ArtMonitor || page == Page::SacnMonitor)) {
        handle(dir > 0 ? Input::Event::Right : Input::Event::Left);   // Kanalraster seitenweise
        return;
    } else {
        return;   // alles passt auf den Bildschirm: nichts zu scrollen
    }
    lastDrawMs = 0;
}

// Touch-Gesten auf die Encoder-Ereignisse abbilden
void handleTouch() {
    using Input::Event;
    bool wasCalibrating = Touch::calibrating();
    Touch::Event t = Touch::poll(editing || inMenu || page == Page::Send);
    if (wasCalibrating) {
        if (!Touch::calibrating() && Touch::calibrationResult() == Touch::CalResult::Ok) {
            Touch::clearCalibrationResult();
            calOkMs = millis() ? millis() : 1;   // zurück auf System, kurze Bestätigung
        }
        lastDrawMs = 0;   // Fortschritt sofort zeigen
        return;
    }
    if (Keyboard::active()) {
        if (t.gesture == Touch::Gesture::Tap) {
            keyboardResult(Keyboard::tap(t.x, t.y));
            lastDrawMs = 0;
        }
        return;
    }
    fromTouch = true;
    switch (t.gesture) {
        case Touch::Gesture::Tap: {
            if (t.y < TITLE_H) {           // Kopfzeile = Zurück
                handle(Event::Back);
                break;
            }
            const Hit* h = findHit(t.y);
            if (inMenu) {                  // Menüpunkt antippen = öffnen
                if (h) {
                    *h->sel = h->index;
                    handle(Event::Click);
                }
            } else if (!h) {
                handle(Event::Click);
            } else if (!editing) {         // erst Bearbeiten öffnen, dann Zeile wählen
                uint8_t* sel = h->sel;
                uint8_t index = h->index;
                handle(Event::Click);
                *sel = index;
            } else {                       // Zeile wählen und ausführen
                *h->sel = h->index;
                handle(Event::Click);
            }
            break;
        }
        case Touch::Gesture::Hold:
            handle(Event::LongPress);
            break;
        case Touch::Gesture::Step:
            handle(t.dir > 0 ? Event::Right : Event::Left);
            break;
        case Touch::Gesture::Scroll:      // senkrecht ziehen = Liste verschieben, Auswahl bleibt
            touchScroll(t.dir);
            break;
        case Touch::Gesture::Swipe:
            if (editing || inMenu || page == Page::Send) handle(t.dir > 0 ? Event::Right : Event::Left);
            break;
        default:
            break;
    }
    fromTouch = false;
}

void update() {
    WifiTool::update();
    handleTouch();
    uint32_t now = millis();
    if (lastDrawMs && now - lastDrawMs < UI_REFRESH_MS) return;
    lastDrawMs = now ? now : 1;
    draw();
}

}  // namespace Ui
