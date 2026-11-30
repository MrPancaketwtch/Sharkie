#include "DmxPort.h"
#include <esp_dmx.h>
#include "pins.h"
#include "config.h"

namespace Dmx {
namespace {
const dmx_port_t PORT = DMX_NUM_1;

Mode currentMode = Mode::Receive;
Stats st;

// buf[0] = Start-Code, buf[1..512] = Kanäle
uint8_t rxBuf[DMX_PACKET_SIZE];
uint8_t txBuf[DMX_PACKET_SIZE];

uint32_t lastPacketMs = 0;
uint32_t fpsWindowStart = 0;
uint32_t fpsWindowCount = 0;
bool sending = false;

void countPacket() {
    st.packets++;
    fpsWindowCount++;
    lastPacketMs = millis();
}

void updateFps() {
    uint32_t now = millis();
    if (now - fpsWindowStart >= 1000) {
        st.fps = fpsWindowCount * 1000.0f / (now - fpsWindowStart);
        fpsWindowCount = 0;
        fpsWindowStart = now;
    }
    st.signal = (now - lastPacketMs) < DMX_SIGNAL_TIMEOUT_MS && st.packets > 0;
}

void updateReceive() {
    dmx_packet_t packet;
    // Timeout 0 = nicht blockieren
    if (dmx_receive(PORT, &packet, 0)) {
        if (packet.err == DMX_OK) {
            dmx_read(PORT, rxBuf, packet.size);
            st.startCode = rxBuf[0];
            st.slots = packet.size > 0 ? packet.size - 1 : 0;
            countPacket();
        } else {
            st.errors++;
        }
    }
}

void updateSend() {
    // Nächstes Paket erst, wenn das vorige raus ist
    if (sending && !dmx_wait_sent(PORT, 0)) return;
    txBuf[0] = 0x00;
    dmx_write(PORT, txBuf, DMX_PACKET_SIZE);
    dmx_send_num(PORT, DMX_PACKET_SIZE);
    sending = true;
    st.slots = DMX_PACKET_SIZE - 1;
    st.startCode = 0;
    countPacket();
}
}  // namespace

void begin() {
    dmx_config_t config = DMX_CONFIG_DEFAULT;
    dmx_personality_t personalities[] = {{1, "Sharkie"}};
    dmx_driver_install(PORT, &config, personalities, 1);
    // DE/RE hängt am RTS-Pin – esp_dmx schaltet die Richtung selbst
    dmx_set_pin(PORT, PIN_DMX_TX, PIN_DMX_RX, PIN_DMX_DE);
    fpsWindowStart = millis();
}

void update() {
    if (currentMode == Mode::Receive) {
        updateReceive();
    } else {
        updateSend();
    }
    updateFps();
}

void setMode(Mode m) {
    if (m == currentMode) return;
    if (sending) dmx_wait_sent(PORT, DMX_TIMEOUT_TICK);
    sending = false;
    currentMode = m;
    st = Stats{};
    lastPacketMs = 0;
    fpsWindowCount = 0;
    fpsWindowStart = millis();
    Serial.printf("[DMX] Modus: %s\n", m == Mode::Receive ? "Empfangen" : "Senden");
}

Mode mode() { return currentMode; }
const Stats& stats() { return st; }

const uint8_t* rxData() { return rxBuf; }
const uint8_t* txData() { return txBuf; }

void setTx(const uint8_t* data) {
    memcpy(txBuf + 1, data + 1, DMX_PACKET_SIZE - 1);
}

void setChannel(uint16_t ch, uint8_t value) {
    if (ch < 1 || ch > 512) return;
    txBuf[ch] = value;
}

void setAll(uint8_t value) {
    memset(txBuf + 1, value, DMX_PACKET_SIZE - 1);
}

}  // namespace Dmx
