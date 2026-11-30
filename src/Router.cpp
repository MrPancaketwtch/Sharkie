#include "Router.h"
#include "dmx/DmxPort.h"
#include "net/ArtNet.h"

namespace Router {
namespace {
Route current = Route::Off;
Target tgt = Target::Xlr;
uint16_t uni = 0;

uint32_t lastArtTxMs = 0;
uint32_t lastDmxPackets = 0;
uint32_t lastArtPackets = 0;

const uint32_t ART_MIN_INTERVAL_MS = 23;   // max. ~44 Pakete/s
const uint32_t ART_KEEPALIVE_MS = 1000;    // auch ohne Änderung regelmäßig senden
const uint32_t MANUAL_INTERVAL_MS = 33;    // ~30 Pakete/s

bool sendsOnXlr() {
    switch (current) {
        case Route::Manual:      return tgt != Target::Artnet;
        case Route::ArtnetToDmx: return true;
        default:                 return false;
    }
}

void applyDmxMode() {
    Dmx::setMode(sendsOnXlr() ? Dmx::Mode::Send : Dmx::Mode::Receive);
}
}  // namespace

void update() {
    uint32_t now = millis();
    switch (current) {
        case Route::Manual:
            if (tgt != Target::Xlr && now - lastArtTxMs >= MANUAL_INTERVAL_MS) {
                ArtNet::sendDmx(uni, Dmx::txData());
                lastArtTxMs = now;
            }
            break;

        case Route::ArtnetToDmx: {
            // bei Signalverlust letzten Stand halten ("hold last look")
            const ArtNet::Universe* u = ArtNet::findUniverse(uni);
            if (u && u->packets != lastArtPackets) {
                Dmx::setTx(u->data);
                lastArtPackets = u->packets;
            }
            break;
        }

        case Route::DmxToArtnet: {
            const Dmx::Stats& st = Dmx::stats();
            bool fresh = st.packets != lastDmxPackets && st.startCode == 0x00;
            uint32_t since = now - lastArtTxMs;
            if (st.signal && ((fresh && since >= ART_MIN_INTERVAL_MS) || since >= ART_KEEPALIVE_MS)) {
                ArtNet::sendDmx(uni, Dmx::rxData(), st.slots ? st.slots : 512);
                lastArtTxMs = now;
                lastDmxPackets = st.packets;
            }
            break;
        }

        default:
            break;
    }
}

void start(Route r) {
    current = r;
    lastArtTxMs = 0;
    lastDmxPackets = 0;
    lastArtPackets = 0;
    applyDmxMode();
    Serial.printf("[ROUTE] %s, Universe %u\n", routeName(r), uni);
}

void stop() { start(Route::Off); }
Route route() { return current; }

void setTarget(Target t) {
    tgt = t;
    applyDmxMode();
}
Target target() { return tgt; }

void setUniverse(uint16_t address) { uni = address & 0x7FFF; }
uint16_t universe() { return uni; }

bool bridgeHasInput() {
    const ArtNet::Universe* u = ArtNet::findUniverse(uni);
    return u && ArtNet::active(*u);
}

const char* routeName(Route r) {
    switch (r) {
        case Route::Manual:      return "Manuell";
        case Route::ArtnetToDmx: return "Art-Net > DMX";
        case Route::DmxToArtnet: return "DMX > Art-Net";
        default:                 return "Aus";
    }
}

const char* targetName(Target t) {
    switch (t) {
        case Target::Artnet: return "Art-Net";
        case Target::Both:   return "XLR + Art-Net";
        default:             return "XLR";
    }
}

}  // namespace Router
