// Simulator: die "Welt" um Sharkie herum. Ersetzt Ethernet, DMX, Art-Net,
// sACN, RDM, Ping, Updates, Web-Oberfläche und Akku durch Nachbildungen, die
// sich wie das echte Gerät verhalten. Die Bildschirm-Software (Ui.cpp),
// Touch.cpp und Settings.cpp laufen unverändert.
#include "World.h"
#include <TFT_eSPI.h>
#include <WiFi.h>
#include "config.h"
#include "Router.h"
#include "net/Network.h"
#include "net/Lldp.h"
#include "net/ArtNet.h"
#include "net/Sacn.h"
#include "net/Ping.h"
#include "dmx/DmxPort.h"
#include "dmx/Rdm.h"
#include "sys/Settings.h"
#include "sys/Updater.h"
#include "sys/Signature.h"
#include "sys/Power.h"
#include "sys/WebUi.h"
#include "sys/WifiTool.h"
#include "sys/Ble.h"

SimSerial Serial;
SimWiFi WiFi;
World world;

namespace {
uint32_t nowMs = 0;
}

uint32_t millis() { return nowMs; }
uint32_t micros() { return nowMs * 1000; }
void delay(uint32_t ms) { nowMs += ms; }
void simSetTime(uint32_t ms) { nowMs = ms; }

bool IPAddress::fromString(const char* s) {
    unsigned a, b, c, d;
    char rest;
    if (sscanf(s, "%u.%u.%u.%u%c", &a, &b, &c, &d, &rest) != 4 || a > 255 || b > 255 || c > 255 || d > 255)
        return false;
    *this = IPAddress(a, b, c, d);
    return true;
}
bool IPAddress::fromString(const String& s) { return fromString(s.c_str()); }

String IPAddress::toString() const {
    char b[16];
    snprintf(b, sizeof(b), "%u.%u.%u.%u", (*this)[0], (*this)[1], (*this)[2], (*this)[3]);
    return String(b);
}

wl_status_t SimWiFi::status() const { return WL_DISCONNECTED; }

// ---------- Touch: Maus/Finger ----------
namespace {
bool touchDown = false;
int16_t touchX = 0, touchY = 0;
}
void simTouch(int x, int y, bool down) { touchX = x; touchY = y; touchDown = down; }
// Rohwerte wie ein echter XPT2046 (etwa 200..4000), sonst hält Touch.cpp
// eine neue Kalibrierung für unplausibel. Umrechnung siehe SIM_TOUCH_CAL in Sim.cpp.
uint8_t TFT_eSPI::getTouchRaw(uint16_t* x, uint16_t* y) {
    *x = (uint16_t)(200 + constrain(touchX, 0, 319) * 12);
    *y = (uint16_t)(300 + constrain(touchY, 0, 239) * 14);
    return 1;
}
uint16_t TFT_eSPI::getTouchRawZ() { return touchDown ? 1000 : 0; }

namespace {
// kleines Lauflicht für empfangene Daten: Kanal ch zum Zeitpunkt t
uint8_t chase(uint16_t ch, uint32_t t, uint16_t seed) {
    if (ch > 48) return ((ch * 37 + seed) % 7 == 0) ? 255 : 0;
    float ph = (t / 1000.0f) * 1.3f + ch * 0.45f + seed * 0.7f;
    return (uint8_t)(127.5f + 127.5f * sinf(ph));
}
IPAddress subnetHost(uint8_t host) {
    const NetStatus& n = Network::status();
    uint32_t mask = (uint32_t)n.subnet;
    uint32_t net = (uint32_t)n.ip & mask;
    return IPAddress(net | ((uint32_t)host << 24));
}
}  // namespace

// =====================================================================
namespace Network {
namespace {
NetStatus s;
uint32_t linkUpMs = 0;
bool lastLink = false;
}
void begin() { s.mac = "8C:4B:14:2A:7E:31"; }
void applyConfig() { linkUpMs = millis(); s.hasIp = false; }
const NetStatus& status() { return s; }
IPAddress broadcastAddress() {
    if (!s.hasIp) return IPAddress(255, 255, 255, 255);
    uint32_t ip = (uint32_t)s.ip, mask = (uint32_t)s.subnet;
    return IPAddress((ip & mask) | ~mask);
}
const char* modeText(AddrMode m) {
    switch (m) {
        case AddrMode::Apipa:  return "APIPA";
        case AddrMode::Static: return "fest";
        default:               return "DHCP";
    }
}
void update() {
    uint32_t now = millis();
    if (world.ethLink != lastLink) {
        lastLink = world.ethLink;
        s.linkChanges++;
        s.linkUp = world.ethLink;
        s.speedMbps = world.ethLink ? 100 : 0;
        s.fullDuplex = true;
        s.hasIp = false;
        linkUpMs = now;
    }
    if (!s.linkUp) { s.hasIp = false; return; }
    StaticIpConfig c = Settings::staticIp();
    if (c.enabled) {
        s.mode = AddrMode::Static;
        s.hasIp = true;
        s.ip = c.ip; s.subnet = c.mask; s.gateway = c.gateway;
        s.dns = (uint32_t)c.dns ? c.dns : c.gateway;
        return;
    }
    if (world.dhcp) {
        if (s.hasIp && s.mode == AddrMode::Apipa) {   // Server taucht auf: DHCP-Suche alle 30 s
            if ((now - linkUpMs) % 30000 < 50) s.hasIp = false;
            else return;
        }
        if (!s.hasIp && now - linkUpMs > 1500) {
            s.mode = AddrMode::Dhcp;
            s.hasIp = true;
            s.ip = IPAddress(192, 168, 1, 57);
            s.subnet = IPAddress(255, 255, 255, 0);
            s.gateway = IPAddress(192, 168, 1, 1);
            s.dns = IPAddress(192, 168, 1, 1);
        }
    } else {
        if (s.hasIp && s.mode == AddrMode::Dhcp) { s.hasIp = false; linkUpMs = now; }
        if (!s.hasIp && now - linkUpMs > 10000) {
            s.mode = AddrMode::Apipa;
            s.hasIp = true;
            s.ip = IPAddress(169, 254, 126, 49);
            s.subnet = IPAddress(255, 255, 0, 0);
            s.gateway = IPAddress(0, 0, 0, 0);
            s.dns = IPAddress(0, 0, 0, 0);
        }
    }
}
}  // namespace Network

// =====================================================================
namespace Lldp {
void attach(void*) {}
void clear() {}
Neighbor neighbor() {
    Neighbor n;
    const NetStatus& s = Network::status();
    if (!world.lldp || !s.linkUp) return n;
    n.valid = true;
    strcpy(n.systemName, "SW-Buehne-01");
    strcpy(n.portId, "Gi1/0/12");
    strcpy(n.portDesc, "FOH Rack Licht");
    strcpy(n.model, "PoE-Switch 24 Port, Firmware 3.1");
    strcpy(n.vlanName, "Licht");
    n.vlan = 20;
    n.mgmtIp = s.hasIp && s.mode != AddrMode::Apipa ? subnetHost(2) : IPAddress(192, 168, 1, 2);
    n.hasMgmtIp = true;
    n.poeInfo = true;
    n.poeAllocatedDeciW = 76;
    n.poeClass = 3;
    n.ttl = 120;
    n.lastSeenMs = millis();
    n.frames = millis() / 30000 + 1;
    return n;
}
}  // namespace Lldp

// =====================================================================
namespace Router {
namespace {
Route current = Route::Off;
Target tgt = Target::Xlr;
Protocol proto = Protocol::ArtNet;
uint16_t uni = 0;
}
void update() {}
void start(Route r) { current = r; }
void stop() { current = Route::Off; }
Route route() { return current; }
void setTarget(Target t) { tgt = t; }
Target target() { return tgt; }
void setProtocol(Protocol p) {
    proto = p;
    if (p == Protocol::Sacn && uni == 0) uni = 1;
}
Protocol protocol() { return proto; }
void setUniverse(int32_t u) {
    int32_t lo = proto == Protocol::Sacn ? 1 : 0;
    int32_t hi = proto == Protocol::Sacn ? 63999 : 32767;
    uni = constrain(u, lo, hi);
}
uint16_t universe() { return uni; }
bool bridgeHasInput() {
    if (current == Route::DmxToNet) return world.dmxIn;
    if (current != Route::NetToDmx || !Network::status().hasIp) return false;
    if (proto == Protocol::ArtNet) return world.artnet && ArtNet::findUniverse(uni);
    return world.sacn && Sacn::findUniverse(uni);
}
const char* protocolName(Protocol p) { return p == Protocol::Sacn ? "sACN" : "Art-Net"; }
String routeName(Route r) {
    String n = protocolName(proto);
    switch (r) {
        case Route::Manual:   return "Manuell";
        case Route::NetToDmx: return n + " > DMX";
        case Route::DmxToNet: return "DMX > " + n;
        default:              return "Aus";
    }
}
String targetName(Target t) {
    switch (t) {
        case Target::Net:  return protocolName(proto);
        case Target::Both: return String("XLR + ") + protocolName(proto);
        default:           return "XLR";
    }
}
String formatUniverse(uint16_t u) {
    return proto == Protocol::Sacn ? String(u) : ArtNet::formatAddress(u);
}
}  // namespace Router

// =====================================================================
namespace Dmx {
namespace {
Stats st;
uint8_t rx[513], tx[513];
uint32_t lastPacketMs = 0;
bool sending() {
    Router::Route r = Router::route();
    if (r == Router::Route::NetToDmx) return true;
    return r == Router::Route::Manual && Router::target() != Router::Target::Net;
}
}
void begin() {}
void setMode(Mode) {}
Mode mode() { return sending() ? Mode::Send : Mode::Receive; }
const Stats& stats() { return st; }
const uint8_t* rxData() { return rx; }
const uint8_t* txData() { return tx; }
void setChannel(uint16_t ch, uint8_t v) { if (ch >= 1 && ch <= 512) tx[ch] = v; }
void setAll(uint8_t v) { memset(tx + 1, v, 512); }
void setTx(const uint8_t* d) { memcpy(tx + 1, d + 1, 512); }
void resetTiming() {
    st.breakMin = st.breakMax = st.breakUs;
    st.mabMin = st.mabMax = st.mabUs;
    st.timingSamples = 0;
}
void pause(bool) {}
bool paused() { return false; }
int port() { return 1; }
void update() {
    uint32_t now = millis();
    if (Router::route() == Router::Route::NetToDmx) {
        const NetUniverse* u = Router::protocol() == Router::Protocol::ArtNet
            ? ArtNet::findUniverse(Router::universe()) : Sacn::findUniverse(Router::universe());
        if (u && Router::bridgeHasInput()) memcpy(tx + 1, u->data + 1, 512);
    }
    if (!world.dmxIn || sending()) {
        if (now - lastPacketMs > DMX_SIGNAL_TIMEOUT_MS) { st.signal = false; st.fps = 0; }
        return;
    }
    if (now - lastPacketMs < 23) return;          // ~44 Pakete pro Sekunde
    lastPacketMs = now;
    st.signal = true;
    st.slots = 512;
    st.startCode = 0;
    st.fps = 44.0f;
    st.packets++;
    rx[0] = 0;
    for (int c = 1; c <= 512; c++) rx[c] = chase(c, now, 0);
    st.breakUs = 172 + (st.packets * 7) % 11;
    st.mabUs = 11 + (st.packets * 3) % 3;
    if (!st.timingSamples || st.breakUs < st.breakMin) st.breakMin = st.breakUs;
    if (st.breakUs > st.breakMax) st.breakMax = st.breakUs;
    if (!st.timingSamples || st.mabUs < st.mabMin) st.mabMin = st.mabUs;
    if (st.mabUs > st.mabMax) st.mabMax = st.mabUs;
    st.timingSamples++;
}
}  // namespace Dmx

// =====================================================================
namespace {
void fillUniverse(NetUniverse& u, uint16_t address, IPAddress src, uint16_t seed, float fps) {
    uint32_t now = millis();
    u.used = true;
    u.address = address;
    u.source = src;
    u.length = 512;
    u.fps = fps;
    u.packets = now / 25;
    u.lastMs = now;
    for (int c = 1; c <= 512; c++) u.data[c] = chase(c, now, seed);
}
}  // namespace

namespace ArtNet {
namespace {
Universe unis[2];
uint8_t nUnis = 0;
Node nodes[3];
uint8_t nNodes = 0;
uint32_t pollMs = 0;
}
void begin() {}
void update() {
    const NetStatus& n = Network::status();
    nUnis = 0;
    if (world.artnet && n.hasIp) {
        fillUniverse(unis[0], 0, subnetHost(20), 1, 40.0f);
        unis[0].conflictMs = world.artConflict ? millis() : 0;
        fillUniverse(unis[1], 1, subnetHost(20), 2, 40.0f);
        nUnis = 2;
    }
    if (pollMs && millis() - pollMs > 800) {
        pollMs = 0;
        nNodes = 0;
        if (n.hasIp) {
            const char* sn[] = {"LED-Node A", "Dimmer 1-24", "Pixel Bar"};
            const char* ln[] = {"LED-Node A, 2 Ausgaenge", "Dimmerrack Buehne links", "Pixel Bar Buehnenkante"};
            uint16_t first[] = {0, 2, 16};
            uint8_t ports[] = {2, 1, 4};
            for (int i = 0; i < 3; i++) {
                nodes[i].ip = subnetHost(30 + i);
                strcpy(nodes[i].shortName, sn[i]);
                strcpy(nodes[i].longName, ln[i]);
                nodes[i].firstUniverse = first[i];
                nodes[i].ports = ports[i];
            }
            nNodes = 3;
        }
    }
}
uint8_t universeCount() { return nUnis; }
const Universe& universe(uint8_t i) { return unis[i < nUnis ? i : 0]; }
const Universe* findUniverse(uint16_t a) {
    for (uint8_t i = 0; i < nUnis; i++) if (unis[i].address == a) return &unis[i];
    return nullptr;
}
bool active(const Universe& u) { return netUniverseActive(u); }
bool conflict(const Universe& u) { return netUniverseConflict(u); }
void sendDmx(uint16_t, const uint8_t*, uint16_t) {}
uint32_t sentPackets() { return 0; }
void poll() { pollMs = millis() ? millis() : 1; }
uint8_t nodeCount() { return nNodes; }
const Node& node(uint8_t i) { return nodes[i < nNodes ? i : 0]; }
String formatAddress(uint16_t a) {
    char buf[24];
    snprintf(buf, sizeof(buf), "%u (%u:%u:%u)", a, (a >> 8) & 0x7F, (a >> 4) & 0x0F, a & 0x0F);
    return String(buf);
}
}  // namespace ArtNet

namespace Sacn {
namespace {
NetUniverse unis[1];
uint8_t nUnis = 0;
}
void begin() {}
void update() {
    nUnis = 0;
    if (world.sacn && Network::status().hasIp) {
        fillUniverse(unis[0], 1, subnetHost(10), 3, 44.0f);
        strcpy(unis[0].sourceName, "Lichtpult FOH");
        unis[0].priority = 100;
        nUnis = 1;
    }
}
void listen(uint16_t) {}
uint8_t universeCount() { return nUnis; }
const NetUniverse& universe(uint8_t i) { return unis[i < nUnis ? i : 0]; }
const NetUniverse* findUniverse(uint16_t a) {
    for (uint8_t i = 0; i < nUnis; i++) if (unis[i].address == a) return &unis[i];
    return nullptr;
}
void sendDmx(uint16_t, const uint8_t*, uint16_t) {}
void terminate(uint16_t) {}
uint32_t sentPackets() { return 0; }
uint16_t discoveredCount() { return nUnis; }
uint16_t discovered(uint16_t) { return 1; }
}  // namespace Sacn

// =====================================================================
namespace Ping {
namespace {
Stats st;
uint32_t nextMs = 0;
int replyMs(const IPAddress& t) {
    const NetStatus& n = Network::status();
    if (!n.hasIp) return -1;
    uint32_t ip = (uint32_t)t;
    if (t == IPAddress(1, 1, 1, 1)) return world.internet && n.mode == AddrMode::Dhcp ? 14 + random(6) : -1;
    if (t == n.ip) return 0;
    if (((uint32_t)n.ip & (uint32_t)n.subnet) != (ip & (uint32_t)n.subnet)) return -1;
    uint8_t host = t[3];
    if (n.mode == AddrMode::Dhcp && (host == 1 || host == 2 || host == 10 || host == 20 || (host >= 30 && host <= 32)))
        return 1 + random(2);
    return -1;
}
}
void start(const IPAddress& t) {
    st = Stats();
    st.running = true;
    st.target = t;
    nextMs = millis();
}
void stop() { st.running = false; }
Stats stats() {
    while (st.running && (int32_t)(millis() - nextMs) >= 0) {
        nextMs += 1000;
        st.sent++;
        int r = replyMs(st.target);
        st.lastOk = r >= 0;
        if (r >= 0) {
            st.received++;
            st.lastMs = r;
            st.minMs = st.received == 1 ? r : std::min<uint32_t>(st.minMs, r);
            st.maxMs = std::max<uint32_t>(st.maxMs, r);
            st.sumMs += r;
            st.ttl = st.target == IPAddress(1, 1, 1, 1) ? 57 : 64;
        }
    }
    return st;
}
}  // namespace Ping

// =====================================================================
namespace Rdm {
namespace {
Device devs[3];
uint8_t nDevs = 0;
State state_ = State::Idle;
String msg_;
uint32_t busyUntil = 0;
enum class Job { None, Discover, Identify, Address } job = Job::None;
uint8_t jobIndex = 0;
uint16_t jobValue = 0;

void finish() {
    uint32_t now = millis();
    if (job == Job::None || (int32_t)(now - busyUntil) < 0) {
        if (job == Job::Discover && state_ == State::Busy) {
            uint32_t left = busyUntil - now;
            msg_ = left > 1500 ? "suche Geraete ..." : "lese Geraet " + String(3 - (int)(left / 500)) + "/3 ...";
        }
        return;
    }
    switch (job) {
        case Job::Discover: {
            nDevs = 0;
            if (world.rdm) {
                struct { uint16_t man; uint32_t id; const char* label; const char* model; uint16_t addr, fp; uint8_t pers, persN; } d[3] = {
                    {0x7FF1, 0x00012A07, "Spot links", "Spot 250", 1, 16, 2, 4},
                    {0x7FF1, 0x00012B3C, "Wash rechts", "Wash 7x15", 17, 13, 1, 3},
                    {0x7FF2, 0x0400019E, "", "Dimmer 4 Kanal", 41, 4, 1, 1},
                };
                for (int i = 0; i < 3; i++) {
                    devs[i] = Device();
                    devs[i].manId = d[i].man;
                    devs[i].devId = d[i].id;
                    devs[i].infoOk = true;
                    devs[i].address = d[i].addr;
                    devs[i].footprint = d[i].fp;
                    devs[i].personality = d[i].pers;
                    devs[i].personalities = d[i].persN;
                    strcpy(devs[i].label, d[i].label);
                    strcpy(devs[i].manufacturer, "Beispiel Licht");
                    strcpy(devs[i].model, d[i].model);
                }
                nDevs = 3;
            }
            msg_ = nDevs ? String(nDevs) + " Geraet(e) gefunden" : String("keine RDM-Geraete gefunden");
            break;
        }
        case Job::Identify:
            devs[jobIndex].identify = jobValue;
            msg_ = jobValue ? "Identify an" : "Identify aus";
            break;
        case Job::Address:
            devs[jobIndex].address = jobValue;
            msg_ = "Adresse jetzt " + String(jobValue);
            break;
        default: break;
    }
    job = Job::None;
    state_ = State::Done;
}
void startJob(Job j, uint32_t ms, const char* text) {
    job = j;
    busyUntil = millis() + ms;
    state_ = State::Busy;
    msg_ = text;
}
}  // namespace
void discover() { if (!busy()) startJob(Job::Discover, 2500, "suche Geraete ..."); }
void identify(uint8_t i, bool on) {
    if (busy() || i >= nDevs) return;
    jobIndex = i; jobValue = on;
    startJob(Job::Identify, 250, "sende ...");
}
void setAddress(uint8_t i, uint16_t a) {
    if (busy() || i >= nDevs) return;
    jobIndex = i; jobValue = a;
    startJob(Job::Address, 400, "sende ...");
}
bool busy() { finish(); return state_ == State::Busy; }
State state() { finish(); return state_; }
String message() { finish(); return msg_; }
uint8_t count() { finish(); return nDevs; }
Device device(uint8_t i) { return devs[i < nDevs ? i : 0]; }
String uidText(const Device& d) {
    char buf[16];
    snprintf(buf, sizeof(buf), "%04X:%08lX", d.manId, (unsigned long)d.devId);
    return String(buf);
}
}  // namespace Rdm

// =====================================================================
namespace Updater {
namespace {
Status st;
uint32_t phaseMs = 0;
bool autoChecked = false;
void set(State s, const char* m, int progress = -1) {
    st.state = s;
    strncpy(st.message, m, sizeof(st.message) - 1);
    if (progress >= 0) st.progress = progress;
    phaseMs = millis();
}
String nextVersion() {
    int a = 0, b = 0, c = 0;
    sscanf(SHARKIE_VERSION, "%d.%d.%d", &a, &b, &c);
    char v[16];
    snprintf(v, sizeof(v), "%d.%d.%d", a, b, c + 1);
    return String(v);
}
}
void begin() {}
void update() {
    uint32_t now = millis();
    if (!autoChecked && now > 30000) { autoChecked = true; check(); }
    uint32_t dt = now - phaseMs;
    if (st.state == State::Checking && dt > 1800) {
        const NetStatus& n = Network::status();
        if (!n.hasIp || n.mode != AddrMode::Dhcp || !world.internet) {
            set(State::Offline, "kein Internet");
        } else if (world.updateAvailable) {
            String v = nextVersion();
            strncpy(st.latest, v.c_str(), sizeof(st.latest) - 1);
            set(State::Available, ("Version " + v + " verfuegbar").c_str());
        } else {
            set(State::UpToDate, "aktuell");
        }
    } else if (st.state == State::Installing) {
        if (dt < 600) set(State::Installing, "lade Signatur ...", 0), phaseMs = now - dt;
        else if (dt < 6000) set(State::Installing, "lade Firmware ...", (int)((dt - 600) * 100 / 5400)), phaseMs = now - dt;
        else if (dt < 7000) set(State::Installing, "pruefe Signatur ...", 100), phaseMs = now - dt;
        else { set(State::Done, "fertig, Neustart ...", 100); world.rebootRequested = now + 2000; }
    }
}
void check() {
    if (st.state == State::Checking || st.state == State::Installing) return;
    set(State::Checking, "suche ...");
}
bool install() {
    if (st.state != State::Available) return false;
    if (Router::route() != Router::Route::Off) { set(State::Available, "erst Senden/Bridge stoppen"); return false; }
    if (Power::batteryPresent() && !Power::external() && Power::batteryPercent() < 20) {
        set(State::Available, "Akku zu leer, bitte laden");
        return false;
    }
    set(State::Installing, "lade Signatur ...", 0);
    return true;
}
bool busy() { return st.state == State::Checking || st.state == State::Installing; }
Status status() { return st; }
const char* stateText(State s) {
    switch (s) {
        case State::Checking:   return "suche";
        case State::UpToDate:   return "aktuell";
        case State::Available:  return "Update da";
        case State::NoRelease:  return "kein Release";
        case State::Offline:    return "offline";
        case State::Installing: return "installiere";
        case State::Done:       return "fertig";
        case State::Failed:     return "Fehler";
        default:                return "-";
    }
}
}  // namespace Updater

namespace Signature {
bool keyConfigured() { return true; }
}

// =====================================================================
namespace WebUi {
namespace {
uint32_t unlockedUntil = 0;
bool setup = false;
}
void begin() {}
void update() {}
void unlock() { unlockedUntil = millis() + 600000; }
void lock() { unlockedUntil = 0; setup = false; }
bool unlocked() { return setup || (unlockedUntil && (int32_t)(unlockedUntil - millis()) > 0); }
uint32_t unlockRemainingS() { return unlocked() && !setup ? (unlockedUntil - millis()) / 1000 : 0; }
void startSetup() { setup = true; }
void stopSetup() { setup = false; }
bool setupActive() { return setup; }
String setupSsid() { return "Sharkie-7E31"; }
String setupPassword() { return "40517283"; }
bool uploading() { return false; }
uint8_t uploadProgress() { return 0; }
}  // namespace WebUi

// =====================================================================
namespace Power {
namespace {
const uint32_t INTERVAL_MS = 30000;
uint32_t nextMs = 0;
float volts = 3.9f;
uint8_t emptyCount = 0;
bool autoOffDone = false;
Off off = Off::None;
bool offLow = false;
uint32_t offMs = 0;
uint8_t toPercent(float v) {
    const float table[][2] = {
        {4.20f, 100}, {4.10f, 90}, {4.00f, 80}, {3.90f, 65}, {3.80f, 50},
        {3.75f, 40}, {3.70f, 30}, {3.65f, 20}, {3.55f, 10}, {3.40f, 3}, {3.30f, 0},
    };
    if (v >= table[0][0]) return 100;
    for (unsigned i = 1; i < sizeof(table) / sizeof(table[0]); i++) {
        if (v >= table[i][0]) {
            float f = (v - table[i][0]) / (table[i - 1][0] - table[i][0]);
            return (uint8_t)(table[i][1] + f * (table[i - 1][1] - table[i][1]));
        }
    }
    return 0;
}
void measure() { volts = world.batteryMilliVolts / 1000.0f; }
}  // namespace
void begin() { measure(); nextMs = millis() + INTERVAL_MS; }
void update() {
    if (off == Off::Pending && millis() - offMs > 1500) {
        if (world.external || !world.battery) off = Off::StillPowered;
        else world.poweredOff = true;
    }
    if (world.measureNow) { world.measureNow = false; nextMs = millis(); }
    if ((int32_t)(millis() - nextMs) < 0) return;
    nextMs = millis() + INTERVAL_MS;
    measure();
    if (!batteryPresent() || volts > 3.50f) { emptyCount = 0; autoOffDone = false; return; }
    if (volts < 3.30f && ++emptyCount >= 2 && !autoOffDone) {
        autoOffDone = true;
        powerOff(true);
    }
}
bool batteryPresent() { return world.battery && volts > 2.5f && volts < 4.5f; }
float batteryVolts() { return volts; }
uint8_t batteryPercent() { return batteryPresent() ? toPercent(volts) : 0; }
bool batteryLow() { return batteryPresent() && volts < 3.45f; }
bool external() { return world.external; }
bool canPowerOff() { return true; }
void powerOff(bool lowBattery) { off = Off::Pending; offLow = lowBattery; offMs = millis(); }
Off offState() { return off; }
bool offWasLowBattery() { return offLow; }
void cancelOff() { off = Off::None; }
}  // namespace Power

// =====================================================================
void worldUpdate() {
    Network::update();
    Dmx::update();
    ArtNet::update();
    Sacn::update();
    Updater::update();
    Power::update();
}

// =====================================================================
// WLAN suchen und testen: Beispielnetze, Test klappt mit 8+ Zeichen Passwort
namespace WifiTool {
namespace {
const Net sampleNets[] = {
    {"Buehne-Technik", -48, false}, {"FOH-Netz", -59, false}, {"Halle-Gast", -66, true},
    {"Catering-WLAN", -71, false}, {"DIRECT-7A-Drucker", -77, false}, {"Licht-Funk-2G", -80, false},
    {"Nachbar-Box-8812", -84, false}, {"Buero-OG", -88, false}, {"Kasse", -90, false},
};
const uint8_t SAMPLE_COUNT = sizeof(sampleNets) / sizeof(sampleNets[0]);
uint8_t found = 0;
uint32_t scanUntil = 0, testUntil = 0;
Test test = Test::Idle;
}
void update() {
    if (scanUntil && (int32_t)(millis() - scanUntil) >= 0) { scanUntil = 0; found = SAMPLE_COUNT; }
    if (test == Test::Connecting && (int32_t)(millis() - testUntil) >= 0) {
        String p = Settings::wifiPassword();
        bool open = false;
        for (uint8_t i = 0; i < SAMPLE_COUNT; i++)
            if (Settings::wifiSsid() == sampleNets[i].ssid) open = sampleNets[i].open;
        test = (open || p.length() >= 8) ? Test::Ok : Test::Failed;
    }
}
void startScan() { if (!scanUntil) { scanUntil = millis() + 2200; } }
bool scanning() { return scanUntil != 0; }
uint8_t count() { return found; }
const Net& net(uint8_t i) { return sampleNets[i < found ? i : 0]; }
void startTest() {
    if (!Settings::hasWifi()) { test = Test::Failed; return; }
    test = Test::Connecting;
    testUntil = millis() + 2500;
}
Test testState() { return test; }
IPAddress testIp() { return IPAddress(192, 168, 178, 34); }
void resetTest() { if (test != Test::Connecting) test = Test::Idle; }
}  // namespace WifiTool

// =====================================================================
// Bluetooth: im Simulator koppelt 3 s nach dem Einschalten ein Beispiel-Handy
namespace Ble {
namespace {
bool bleOn = false;
uint32_t bleOnMs = 0;
}
void update() {}
void setEnabled(bool on) { bleOn = on; bleOnMs = millis(); }
bool enabled() { return bleOn; }
bool connected() { return bleOn && millis() - bleOnMs > 9000; }
uint32_t pairingCode() {
    uint32_t t = millis() - bleOnMs;
    return bleOn && t > 3000 && t <= 9000 ? 482913 : 0;
}
String deviceName() { return "Sharkie-7E31"; }
}  // namespace Ble
