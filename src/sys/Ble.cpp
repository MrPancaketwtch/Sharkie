// Bluetooth-LE-Schnittstelle (NimBLE). Protokoll siehe docs/ble.md.
//
// Sicherheit: Alle Merkmale verlangen eine verschlüsselte, authentifizierte Verbindung
// (Kopplung mit Passkey, den Sharkie anzeigt). Ohne Kopplung kann ein Handy nur sehen,
// dass es Sharkie gibt. Kopplungen speichert NimBLE (höchstens 3, die älteste fliegt raus).
//
// Threads: NimBLE ruft die Callbacks in seiner eigenen Task auf. Dort wird nur
// zwischengespeichert; ausgewertet wird in update() aus loop(), wie alle anderen Module.

#include "Ble.h"
#include <NimBLEDevice.h>
#include <ArduinoJson.h>
#include <esp_random.h>
#include "config.h"
#include "Router.h"
#include "Settings.h"
#include "Updater.h"
#include "Power.h"
#include "net/Network.h"
#include "net/Lldp.h"
#include "net/ArtNet.h"
#include "net/Sacn.h"
#include "net/Ping.h"
#include "dmx/DmxPort.h"
#include "dmx/Rdm.h"

namespace Ble {
namespace {

// 128-Bit-UUIDs: 5348xxxx-... ("SH" = Sharkie)
const char* SERVICE_UUID = "53480001-b1e0-4c8e-9a6b-2f3d0c1e7a10";
const char* INFO_UUID    = "53480002-b1e0-4c8e-9a6b-2f3d0c1e7a10";   // lesen: Gerät, Version
const char* STATUS_UUID  = "53480003-b1e0-4c8e-9a6b-2f3d0c1e7a10";   // lesen + notify: Zustand
const char* DMX_UUID     = "53480004-b1e0-4c8e-9a6b-2f3d0c1e7a10";   // notify: 512 DMX-Werte
const char* CMD_UUID     = "53480005-b1e0-4c8e-9a6b-2f3d0c1e7a10";   // schreiben: Befehle
const char* REPLY_UUID   = "53480006-b1e0-4c8e-9a6b-2f3d0c1e7a10";   // notify: Antworten

const uint32_t STATUS_MS = 1000;
const uint32_t DMX_MS = 200;
const size_t INBOX_MAX = 4096;

bool on = false;
NimBLEServer* server = nullptr;
NimBLECharacteristic* chInfo = nullptr;
NimBLECharacteristic* chStatus = nullptr;
NimBLECharacteristic* chDmx = nullptr;
NimBLECharacteristic* chReply = nullptr;

// von der NimBLE-Task geschrieben
volatile uint32_t passkey = 0;
volatile bool authed = false;
volatile uint16_t connHandle = 0xFFFF;
volatile uint16_t mtu = 23;
portMUX_TYPE inboxMux = portMUX_INITIALIZER_UNLOCKED;
std::string inbox;

uint32_t lastStatusMs = 0, lastDmxMs = 0;
std::string lineBuf;

// ---------- JSON-Inhalte ----------

const char* routeKey(Router::Route r) {
    switch (r) {
        case Router::Route::Manual:   return "send";
        case Router::Route::NetToDmx: return "net2dmx";
        case Router::Route::DmxToNet: return "dmx2net";
        default:                      return "off";
    }
}
const char* targetKey(Router::Target t) {
    return t == Router::Target::Xlr ? "xlr" : t == Router::Target::Net ? "net" : "both";
}
const char* modeKey(AddrMode m) {
    return m == AddrMode::Static ? "static" : m == AddrMode::Apipa ? "apipa" : "dhcp";
}

String infoJson() {
    JsonDocument d;
    d["name"] = SHARKIE_NAME;
    d["version"] = SHARKIE_VERSION;
    d["mac"] = Network::status().mac;
    d["proto"] = 1;                 // Protokollversion, siehe docs/ble.md
    String s;
    serializeJson(d, s);
    return s;
}

String statusJson() {
    JsonDocument d;
    const NetStatus& n = Network::status();
    JsonObject net = d["net"].to<JsonObject>();
    net["link"] = n.linkUp;
    if (n.linkUp) net["speed"] = n.speedMbps;
    if (n.hasIp) {
        net["ip"] = n.ip.toString();
        net["mask"] = n.subnet.toString();
        net["gw"] = n.gateway.toString();
        net["mode"] = modeKey(n.mode);
    }
    Neighbor nb = Lldp::neighbor();
    if (nb.valid) {
        JsonObject sw = d["switch"].to<JsonObject>();
        sw["name"] = nb.systemName;
        sw["port"] = nb.portId;
        if (nb.vlan) sw["vlan"] = nb.vlan;
        if (nb.poeInfo) sw["poeW"] = nb.poeAllocatedDeciW / 10.0f;
    }
    const Dmx::Stats& ds = Dmx::stats();
    JsonObject dmx = d["dmx"].to<JsonObject>();
    dmx["mode"] = Dmx::mode() == Dmx::Mode::Send ? "tx" : "rx";
    dmx["signal"] = ds.signal;
    dmx["fps"] = (int)(ds.fps + 0.5f);
    dmx["slots"] = ds.slots;
    JsonObject rt = d["route"].to<JsonObject>();
    rt["mode"] = routeKey(Router::route());
    rt["target"] = targetKey(Router::target());
    rt["proto"] = Router::protocol() == Router::Protocol::Sacn ? "sacn" : "artnet";
    rt["universe"] = Router::universe();
    uint8_t art = 0, sacn = 0;
    for (uint8_t i = 0; i < ArtNet::universeCount(); i++) if (ArtNet::active(ArtNet::universe(i))) art++;
    for (uint8_t i = 0; i < Sacn::universeCount(); i++) if (netUniverseActive(Sacn::universe(i))) sacn++;
    d["artnet"] = art;
    d["sacn"] = sacn;
    JsonObject pw = d["power"].to<JsonObject>();
    if (Power::batteryPresent()) {
        pw["pct"] = Power::batteryPercent();
        pw["volts"] = serialized(String(Power::batteryVolts(), 2));
    }
    pw["ext"] = Power::external();
    Ping::Stats ps = Ping::stats();
    if (ps.running || ps.sent) {
        JsonObject p = d["ping"].to<JsonObject>();
        p["run"] = ps.running;
        p["ip"] = ps.target.toString();
        p["sent"] = ps.sent;
        p["recv"] = ps.received;
        if (ps.lastOk) p["ms"] = ps.lastMs;
    }
    Updater::Status us = Updater::status();
    JsonObject up = d["update"].to<JsonObject>();
    up["state"] = Updater::stateText(us.state);
    if (us.latest[0]) up["latest"] = us.latest;
    if (us.state == Updater::State::Installing) up["progress"] = us.progress;
    JsonObject rdm = d["rdm"].to<JsonObject>();
    rdm["busy"] = Rdm::busy();
    rdm["count"] = Rdm::count();
    String s;
    serializeJson(d, s);
    return s;
}

// Nachricht als eine Zeile JSON + "\n", aufgeteilt auf so viele Notifications wie nötig
void sendLine(NimBLECharacteristic* ch, const String& json) {
    if (!ch || !authed || connHandle == 0xFFFF) return;
    String line = json + "\n";
    size_t chunk = mtu > 23 ? mtu - 3 : 20;
    for (size_t i = 0; i < line.length(); i += chunk) {
        size_t n = line.length() - i < chunk ? line.length() - i : chunk;
        ch->notify((const uint8_t*)line.c_str() + i, n, true);
    }
}

void reply(JsonDocument& in, bool ok, const char* err = nullptr) {
    JsonDocument r;
    if (!in["id"].isNull()) r["id"] = in["id"];
    r["ok"] = ok;
    if (err) r["err"] = err;
    String s;
    serializeJson(r, s);
    sendLine(chReply, s);
}

void replyDoc(JsonDocument& in, JsonDocument& r) {
    if (!in["id"].isNull()) r["id"] = in["id"];
    r["ok"] = true;
    String s;
    serializeJson(r, s);
    sendLine(chReply, s);
}

bool parseIp(const char* s, IPAddress& ip) { return s && ip.fromString(s); }

// ---------- Befehle ----------

void handleCommand(const std::string& line) {
    JsonDocument in;
    if (deserializeJson(in, line)) {
        JsonDocument none;
        reply(none, false, "kein gueltiges JSON");
        return;
    }
    String cmd = in["cmd"] | "";

    if (cmd == "info") {
        JsonDocument r;
        deserializeJson(r, infoJson());
        replyDoc(in, r);
    } else if (cmd == "status") {
        JsonDocument r;
        deserializeJson(r, statusJson());
        replyDoc(in, r);

    } else if (cmd == "dmx.set") {
        int ch = in["ch"] | 0;
        if (ch < 1 || ch > 512) return reply(in, false, "ch 1..512");
        if (in["vals"].is<JsonArray>()) {
            for (JsonVariant v : in["vals"].as<JsonArray>()) {
                if (ch > 512) break;
                Dmx::setChannel(ch++, (uint8_t)constrain(v.as<int>(), 0, 255));
            }
        } else {
            Dmx::setChannel(ch, (uint8_t)constrain(in["val"] | 0, 0, 255));
        }
        reply(in, true);
    } else if (cmd == "dmx.all") {
        Dmx::setAll((uint8_t)constrain(in["val"] | 0, 0, 255));
        reply(in, true);

    } else if (cmd == "send.start") {
        String t = in["target"] | "xlr";
        Router::setTarget(t == "net" ? Router::Target::Net : t == "both" ? Router::Target::Both : Router::Target::Xlr);
        if (!in["proto"].isNull()) Router::setProtocol(String(in["proto"] | "") == "sacn" ? Router::Protocol::Sacn : Router::Protocol::ArtNet);
        if (!in["universe"].isNull()) Router::setUniverse(in["universe"] | 0);
        Router::start(Router::Route::Manual);
        reply(in, true);
    } else if (cmd == "bridge.start") {
        String dir = in["dir"] | "";
        if (dir != "net2dmx" && dir != "dmx2net") return reply(in, false, "dir net2dmx/dmx2net");
        Router::setProtocol(String(in["proto"] | "artnet") == "sacn" ? Router::Protocol::Sacn : Router::Protocol::ArtNet);
        if (!in["universe"].isNull()) Router::setUniverse(in["universe"] | 0);
        Router::start(dir == "net2dmx" ? Router::Route::NetToDmx : Router::Route::DmxToNet);
        reply(in, true);
    } else if (cmd == "stop") {
        Router::stop();
        reply(in, true);

    } else if (cmd == "rdm.discover") {
        Rdm::discover();
        reply(in, true);
    } else if (cmd == "rdm.list") {
        JsonDocument r;
        r["busy"] = Rdm::busy();
        JsonArray a = r["devices"].to<JsonArray>();
        for (uint8_t i = 0; i < Rdm::count(); i++) {
            Rdm::Device dv = Rdm::device(i);
            JsonObject o = a.add<JsonObject>();
            o["i"] = i;
            o["uid"] = Rdm::uidText(dv);
            if (dv.address && dv.address != 0xFFFF) o["addr"] = dv.address;
            if (dv.infoOk) o["footprint"] = dv.footprint;
            if (dv.label[0]) o["label"] = dv.label;
            if (dv.model[0]) o["model"] = dv.model;
            if (dv.manufacturer[0]) o["manufacturer"] = dv.manufacturer;
            o["identify"] = dv.identify;
        }
        replyDoc(in, r);
    } else if (cmd == "rdm.identify") {
        int i = in["i"] | -1;
        if (i < 0 || i >= Rdm::count()) return reply(in, false, "i ungueltig");
        Rdm::identify(i, in["on"] | true);
        reply(in, true);
    } else if (cmd == "rdm.address") {
        int i = in["i"] | -1, a = in["addr"] | 0;
        if (i < 0 || i >= Rdm::count()) return reply(in, false, "i ungueltig");
        if (a < 1 || a > 512) return reply(in, false, "addr 1..512");
        Rdm::setAddress(i, a);
        reply(in, true);

    } else if (cmd == "ping.start") {
        IPAddress ip;
        const NetStatus& n = Network::status();
        String to = in["to"] | "";
        Neighbor nb = Lldp::neighbor();
        if (to == "gw") ip = n.gateway;
        else if (to == "dns") ip = n.dns;
        else if (to == "switch" && nb.hasMgmtIp) ip = nb.mgmtIp;
        else if (to == "internet") ip = IPAddress(1, 1, 1, 1);
        else if (!parseIp(in["ip"] | (const char*)nullptr, ip)) return reply(in, false, "ip oder to fehlt");
        if (!(uint32_t)ip) return reply(in, false, "Ziel unbekannt");
        Ping::start(ip);
        reply(in, true);
    } else if (cmd == "ping.stop") {
        Ping::stop();
        reply(in, true);

    } else if (cmd == "update.check") {
        Updater::check();
        reply(in, true);
    } else if (cmd == "update.install") {
        reply(in, Updater::install(), nullptr);

    } else if (cmd == "wifi.set") {
        String ssid = in["ssid"] | "", pass = in["pass"] | "";
        ssid.trim();
        if (!ssid.length()) return reply(in, false, "ssid fehlt");
        if (pass.length() && pass.length() < 8) return reply(in, false, "Passwort mind. 8 Zeichen");
        Settings::setWifi(ssid, pass);
        reply(in, true);

    } else {
        reply(in, false, "unbekannter Befehl");
    }
}

// ---------- NimBLE-Callbacks (laufen in der NimBLE-Task) ----------

class ServerCb : public NimBLEServerCallbacks {
    void onConnect(NimBLEServer* s, ble_gap_conn_desc* desc) override {
        connHandle = desc->conn_handle;
        authed = false;
        mtu = 23;
        NimBLEDevice::startSecurity(desc->conn_handle);   // Kopplung sofort anfordern
    }
    void onDisconnect(NimBLEServer* s, ble_gap_conn_desc* desc) override {
        connHandle = 0xFFFF;
        authed = false;
        passkey = 0;
    }
    void onMTUChange(uint16_t m, ble_gap_conn_desc* desc) override { mtu = m; }
    uint32_t onPassKeyRequest() override {
        // neuer Zufallscode für jede Kopplung, Sharkie zeigt ihn an
        uint32_t k = 100000 + esp_random() % 900000;
        passkey = k;
        return k;
    }
    void onAuthenticationComplete(ble_gap_conn_desc* desc) override {
        passkey = 0;
        if (desc->sec_state.encrypted && desc->sec_state.authenticated) {
            authed = true;
        } else {
            NimBLEDevice::getServer()->disconnect(desc->conn_handle);   // ohne Code kein Zugriff
        }
    }
};

class CmdCb : public NimBLECharacteristicCallbacks {
    void onWrite(NimBLECharacteristic* c, ble_gap_conn_desc* desc) override {
        if (!authed) return;
        std::string v = c->getValue();
        portENTER_CRITICAL(&inboxMux);
        if (inbox.size() + v.size() < INBOX_MAX) inbox += v;
        portEXIT_CRITICAL(&inboxMux);
    }
};

ServerCb serverCb;
CmdCb cmdCb;

void startBle() {
    NimBLEDevice::init(deviceName().c_str());
    NimBLEDevice::setPower(ESP_PWR_LVL_P3);
    NimBLEDevice::setSecurityAuth(true, true, true);           // Bonding, MITM-Schutz, Secure Connections
    NimBLEDevice::setSecurityIOCap(BLE_HS_IO_DISPLAY_ONLY);    // Sharkie zeigt den Code
    server = NimBLEDevice::createServer();
    server->setCallbacks(&serverCb, false);
    NimBLEService* svc = server->createService(SERVICE_UUID);
    const uint32_t R = NIMBLE_PROPERTY::READ | NIMBLE_PROPERTY::READ_ENC | NIMBLE_PROPERTY::READ_AUTHEN;
    const uint32_t W = NIMBLE_PROPERTY::WRITE | NIMBLE_PROPERTY::WRITE_ENC | NIMBLE_PROPERTY::WRITE_AUTHEN;
    chInfo = svc->createCharacteristic(INFO_UUID, R);
    chStatus = svc->createCharacteristic(STATUS_UUID, R | NIMBLE_PROPERTY::NOTIFY);
    chDmx = svc->createCharacteristic(DMX_UUID, NIMBLE_PROPERTY::NOTIFY);
    NimBLECharacteristic* cmd = svc->createCharacteristic(CMD_UUID, W);
    cmd->setCallbacks(&cmdCb);
    chReply = svc->createCharacteristic(REPLY_UUID, NIMBLE_PROPERTY::NOTIFY);
    chInfo->setValue(infoJson());
    chStatus->setValue(statusJson());
    svc->start();
    NimBLEAdvertising* adv = NimBLEDevice::getAdvertising();
    adv->addServiceUUID(SERVICE_UUID);
    adv->setScanResponse(true);
    adv->start();
}

void stopBle() {
    NimBLEDevice::deinit(true);     // gibt den Speicher wieder frei
    server = nullptr;
    chInfo = chStatus = chDmx = chReply = nullptr;
    connHandle = 0xFFFF;
    authed = false;
    passkey = 0;
    portENTER_CRITICAL(&inboxMux);
    inbox.clear();
    portEXIT_CRITICAL(&inboxMux);
    lineBuf.clear();
}

// DMX-Werte (Eingang, beim Senden die gesendeten) in Stücken: [Startkanal hi, lo] + Werte
void sendDmx() {
    const uint8_t* data = Dmx::mode() == Dmx::Mode::Send ? Dmx::txData() : Dmx::rxData();
    size_t chunk = (mtu > 23 ? mtu - 3 : 20) - 2;
    if (chunk > 240) chunk = 240;
    uint8_t buf[242];
    for (uint16_t ch = 1; ch <= 512; ch += chunk) {
        uint16_t n = 512 - ch + 1 < chunk ? 512 - ch + 1 : chunk;
        buf[0] = ch >> 8;
        buf[1] = ch & 0xFF;
        memcpy(buf + 2, data + ch, n);
        chDmx->notify(buf, n + 2, true);
    }
}

}  // namespace

void setEnabled(bool want) {
    if (want == on) return;
    on = want;
    if (on) startBle(); else stopBle();
}

bool enabled() { return on; }

// Name wie der WLAN-Hotspot: Sharkie-7E31 (Ende der MAC-Adresse)
String deviceName() {
    String mac = Network::status().mac;
    return String(SHARKIE_NAME "-") + mac.substring(12, 14) + mac.substring(15, 17);
}
bool connected() { return on && authed && connHandle != 0xFFFF; }
uint32_t pairingCode() { return on ? passkey : 0; }

void update() {
    if (!on) return;
    // Während eines Updates braucht der Download den Speicher: Bluetooth aus
    if (Updater::status().state == Updater::State::Installing) { setEnabled(false); return; }

    // eingegangene Befehle: eine Zeile JSON pro Befehl (Zeilenende optional)
    std::string add;
    portENTER_CRITICAL(&inboxMux);
    add.swap(inbox);
    portEXIT_CRITICAL(&inboxMux);
    if (!add.empty()) {
        lineBuf += add;
        size_t nl;
        while ((nl = lineBuf.find('\n')) != std::string::npos) {
            std::string line = lineBuf.substr(0, nl);
            lineBuf.erase(0, nl + 1);
            if (line.find_first_not_of(" \r\t") != std::string::npos) handleCommand(line);
        }
        if (!lineBuf.empty()) {          // ohne Zeilenende: vollständiges JSON?
            JsonDocument probe;
            if (!deserializeJson(probe, lineBuf)) { handleCommand(lineBuf); lineBuf.clear(); }
            else if (lineBuf.size() > INBOX_MAX) lineBuf.clear();
        }
    }

    uint32_t now = millis();
    if (now - lastStatusMs >= STATUS_MS) {
        lastStatusMs = now;
        String s = statusJson();
        chStatus->setValue(s);
        if (connected() && chStatus->getSubscribedCount()) sendLine(chStatus, s);
    }
    if (now - lastDmxMs >= DMX_MS) {
        lastDmxMs = now;
        if (connected() && chDmx->getSubscribedCount()) sendDmx();
    }
}

}  // namespace Ble
