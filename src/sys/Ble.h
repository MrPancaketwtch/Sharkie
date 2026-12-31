#pragma once
#include <Arduino.h>

// Bluetooth-Low-Energy-Schnittstelle für eine Handy-App (Protokoll: docs/ble.md).
// Aus beim Start, einschalten unter System -> Bluetooth. Zugriff nur nach Kopplung
// mit dem 6-stelligen Code, den Sharkie dabei auf dem Display zeigt.
namespace Ble {

void update();                 // aus loop()

void setEnabled(bool on);
bool enabled();
bool connected();              // ein gekoppeltes Handy ist verbunden
uint32_t pairingCode();        // Code, solange eine Kopplung läuft, sonst 0
String deviceName();           // so erscheint Sharkie am Handy, z. B. "Sharkie-7E31"

}  // namespace Ble
