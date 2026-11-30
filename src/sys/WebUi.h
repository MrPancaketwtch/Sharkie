#pragma once
#include <Arduino.h>

// Kleine Weboberfläche (Port 80) über Ethernet und im Einrichtungs-WLAN:
//  - Status anzeigen
//  - Firmware-Datei hochladen (ohne Internet, per Laptop am Kabel)
//  - WLAN-Zugangsdaten (Handy-Hotspot) speichern
//  - Upload direkt aus PlatformIO (ArduinoOTA)
// Ändern geht nur, solange am Gerät die Web-Freigabe aktiv ist.
namespace WebUi {

void begin();
void update();

void unlock();                  // Freigabe für 10 Minuten
void lock();
bool unlocked();
uint32_t unlockRemainingS();

void startSetup();              // eigenes WLAN "Sharkie-XXXX" zum Einrichten
void stopSetup();
bool setupActive();
String setupSsid();
String setupPassword();

bool uploading();               // gerade läuft ein Upload per Web/PlatformIO
uint8_t uploadProgress();

}  // namespace WebUi
