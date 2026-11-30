#pragma once
#include <Arduino.h>

// Akkuspannung (GPIO35, Teiler 1:2) und externe Versorgung (GPIO39).
// Auf dem Olimex-Board müssen dafür ggf. Lötbrücken geschlossen sein (siehe README).
namespace Power {

void begin();
void update();

bool batteryPresent();   // plausible Spannung gemessen
float batteryVolts();
uint8_t batteryPercent();
bool external();         // USB/PoE/Netzteil angeschlossen

}  // namespace Power
