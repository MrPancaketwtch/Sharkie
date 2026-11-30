#include "Power.h"
#include "pins.h"

namespace Power {
namespace {
// Selten messen: ein ADC-Zugriff stört kurz GPIO36 (ESP32-Errata 3.11),
// und an GPIO36 hängt der DMX-Empfang.
const uint32_t INTERVAL_MS = 30000;
uint32_t nextMs = 0;
float volts = 0;
bool ext = false;

// LiPo-Entladekurve grob angenähert: Spannung -> Prozent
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

void measure() {
    uint32_t sum = 0;
    for (int i = 0; i < 8; i++) sum += analogReadMilliVolts(PIN_BAT_SENSE);
    volts = sum / 8.0f / 1000.0f * BAT_DIVIDER;
    ext = PIN_EXT_POWER >= 0 && digitalRead(PIN_EXT_POWER) == HIGH;
}
}  // namespace

void begin() {
    analogSetPinAttenuation(PIN_BAT_SENSE, ADC_11db);
    if (PIN_EXT_POWER >= 0) pinMode(PIN_EXT_POWER, INPUT);
    measure();
    nextMs = millis() + INTERVAL_MS;
}

void update() {
    if ((int32_t)(millis() - nextMs) < 0) return;
    nextMs = millis() + INTERVAL_MS;
    measure();
}

bool batteryPresent() { return volts > 2.5f && volts < 4.5f; }
float batteryVolts() { return volts; }
uint8_t batteryPercent() { return batteryPresent() ? toPercent(volts) : 0; }
bool external() { return ext; }

}  // namespace Power
