#pragma once
#include <Arduino.h>

// Akkuspannung (GPIO35, Teiler 1:2) und externe Versorgung (GPIO39).
// Auf dem Olimex-Board müssen dafür ggf. Lötbrücken geschlossen sein (siehe README).
// Abschalten über das Ein/Aus-Modul (PIN_POWER_OFF, siehe pins.h).
namespace Power {

void begin();
void update();

bool batteryPresent();   // plausible Spannung gemessen
float batteryVolts();
uint8_t batteryPercent();
bool batteryLow();       // unter 3,45 V: bald laden
bool external();         // USB/PoE/Netzteil angeschlossen

enum class Off : uint8_t {
    None,
    Pending,          // Puls gesendet, Strom sollte gleich weg sein
    StillPowered,     // läuft weiter: externe Versorgung oder kein Modul
};
bool canPowerOff();      // Modul in pins.h eingetragen
void powerOff(bool lowBattery = false);
Off offState();
bool offWasLowBattery();
void cancelOff();        // Hinweis "läuft weiter" quittieren

}  // namespace Power
