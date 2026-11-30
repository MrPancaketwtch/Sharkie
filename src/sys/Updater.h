#pragma once
#include <Arduino.h>

// Firmware-Updates aus den GitHub-Releases des Repos.
// Prüft automatisch (30 s nach dem Start, dann alle 12 h), installiert aber nur
// nach Bestätigung am Gerät. Weg ins Internet: zuerst das aktuelle Netz
// (Ethernet), sonst das gespeicherte WLAN (z. B. Handy-Hotspot).
namespace Updater {

enum class State : uint8_t {
    Idle, Checking, UpToDate, Available, NoRelease, Offline, Installing, Done, Failed
};

struct Status {
    State state = State::Idle;
    char latest[16] = "";       // neueste Version im Repo
    char message[48] = "";
    uint8_t progress = 0;       // 0..100 beim Installieren
    bool viaWifi = false;       // letzter Zugriff lief über WLAN
};

void begin();
void update();

void check();                   // im Hintergrund nach neuer Version suchen
bool install();                 // gefundenes Update installieren (false = nicht möglich)
bool busy();
Status status();
const char* stateText(State s);

}  // namespace Updater
