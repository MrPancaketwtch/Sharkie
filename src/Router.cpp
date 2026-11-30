#include "Router.h"
#include "dmx/DmxPort.h"
#include "net/ArtNet.h"
#include "net/Sacn.h"

namespace Router {
namespace {
Route current = Route::Off;
Target tgt = Target::Xlr;
Protocol proto = Protocol::ArtNet;
uint16_t uni = 0;

uint32_t lastNetTxMs = 0;
uint32_t lastDmxPackets = 0;
uint32_t lastNetPackets = 0;

const uint32_t NET_MIN_INTERVAL_MS = 23;   // max. ~44 Pakete/s
const uint32_t NET_KEEPALIVE_MS = 1000;    // auch ohne Änderung regelmäßig senden
const uint32_t MANUAL_INTERVAL_MS = 33;    // ~30 Pakete/s

bool sendsOnXlr() {
    switch (current) {
        case Route::Manual:   return tgt != Target::Net;
        case Route::NetToDmx: return true;
        default:              return false;
    }
}

bool sendsOnNet() {
    return (current == Route::Manual && tgt != Target::Xlr) || current == Route::DmxToNet;
}

void applyDmxMode() {
    Dmx::setMode(sendsOnXlr() ? Dmx::Mode::Send : Dmx::Mode::Receive);
}

void sendNet(const uint8_t* data, uint16_t length) {
    if (proto == Protocol::ArtNet) ArtNet::sendDmx(uni, data, length);
    else Sacn::sendDmx(uni, data, length);
}

const NetUniverse* netInput() {
    return proto == Protocol::ArtNet ? ArtNet::findUniverse(uni) : Sacn::findUniverse(uni);
}

// sACN-Empfängern sauber mitteilen, dass dieser Stream endet
void endNetStream() {
    if (sendsOnNet() && proto == Protocol::Sacn) Sacn::terminate(uni);
}
}  // namespace

void update() {
    uint32_t now = millis();
    switch (current) {
        case Route::Manual:
            if (tgt != Target::Xlr && now - lastNetTxMs >= MANUAL_INTERVAL_MS) {
                sendNet(Dmx::txData(), 512);
                lastNetTxMs = now;
            }
            break;

        case Route::NetToDmx: {
            // bei Signalverlust letzten Stand halten ("hold last look")
            const NetUniverse* u = netInput();
            if (u && u->packets != lastNetPackets) {
                Dmx::setTx(u->data);
                lastNetPackets = u->packets;
            }
            break;
        }

        case Route::DmxToNet: {
            const Dmx::Stats& st = Dmx::stats();
            bool fresh = st.packets != lastDmxPackets && st.startCode == 0x00;
            uint32_t since = now - lastNetTxMs;
            if (st.signal && ((fresh && since >= NET_MIN_INTERVAL_MS) || since >= NET_KEEPALIVE_MS)) {
                sendNet(Dmx::rxData(), st.slots ? st.slots : 512);
                lastNetTxMs = now;
                lastDmxPackets = st.packets;
            }
            break;
        }

        default:
            break;
    }
}

void start(Route r) {
    endNetStream();
    current = r;
    lastNetTxMs = 0;
    lastDmxPackets = 0;
    lastNetPackets = 0;
    if (r == Route::NetToDmx && proto == Protocol::Sacn) Sacn::listen(uni);
    applyDmxMode();
    Serial.printf("[ROUTE] %s, Universe %u\n", routeName(r).c_str(), uni);
}

void stop() { start(Route::Off); }
Route route() { return current; }

void setTarget(Target t) {
    endNetStream();
    tgt = t;
    applyDmxMode();
}
Target target() { return tgt; }

void setProtocol(Protocol p) {
    if (p == proto) return;
    endNetStream();
    proto = p;
    setUniverse(uni);   // Grenzen des neuen Protokolls anwenden
}
Protocol protocol() { return proto; }

void setUniverse(int32_t u) {
    int32_t lo = proto == Protocol::Sacn ? 1 : 0;
    int32_t hi = proto == Protocol::Sacn ? 63999 : 32767;
    u = constrain(u, lo, hi);
    if (u == uni) return;
    endNetStream();
    uni = u;
    lastNetPackets = 0;
    if (current == Route::NetToDmx && proto == Protocol::Sacn) Sacn::listen(uni);
}
uint16_t universe() { return uni; }

bool bridgeHasInput() {
    const NetUniverse* u = netInput();
    return u && netUniverseActive(*u);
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
