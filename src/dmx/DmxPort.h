#pragma once
#include <Arduino.h>

// Ein DMX-Port (XLR In/Out parallel) – entweder Empfangen oder Senden.
// Spätere Erweiterungen: Break-/MAB-Timing messen, RDM.
namespace Dmx {

enum class Mode { Receive, Send };

struct Stats {
    bool signal = false;        // in den letzten DMX_SIGNAL_TIMEOUT_MS Pakete gesehen
    uint16_t slots = 0;         // Kanäle im letzten Paket (ohne Start-Code)
    uint8_t startCode = 0;      // 0x00 = normale Dimmerdaten, 0xCC = RDM
    float fps = 0;              // Pakete pro Sekunde
    uint32_t packets = 0;
    uint32_t errors = 0;
    // Timing des empfangenen Signals in µs (0 = noch nicht gemessen)
    uint32_t breakUs = 0, breakMin = 0, breakMax = 0;
    uint32_t mabUs = 0, mabMin = 0, mabMax = 0;
    uint32_t timingSamples = 0;
};

// Grenzwerte DMX512-A für Empfänger
const uint32_t BREAK_MIN_US = 88;
const uint32_t MAB_MIN_US = 8;

void begin();
void update();                  // so oft wie möglich aus loop() aufrufen

void setMode(Mode m);
Mode mode();

const Stats& stats();
// Puffer: Index 0 = Start-Code, 1..512 = Kanäle
const uint8_t* rxData();   // zuletzt empfangen
const uint8_t* txData();   // wird gesendet
void setChannel(uint16_t ch, uint8_t value);   // Kanal 1..512
void setAll(uint8_t value);
void setTx(const uint8_t* data);               // data[1..512] übernehmen
void resetTiming();                            // Min/Max der Timing-Messung zurücksetzen

// Port für RDM freigeben: update() tut dann nichts, Timing-Messung pausiert
void pause(bool on);
bool paused();
int port();

}  // namespace Dmx
