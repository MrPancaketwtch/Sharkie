// Simulator: Einstieg für die Web-Oberfläche (JavaScript ruft diese Funktionen auf)
#include <Arduino.h>
#include <TFT_eSPI.h>
#include <Preferences.h>
#include "World.h"
#include "config.h"
#include "ui/Ui.h"
#include "ui/Touch.h"
#include "sys/Settings.h"
#include "sys/Power.h"
#include "net/Network.h"

#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#define EXPORT extern "C" EMSCRIPTEN_KEEPALIVE
#else
#define EXPORT extern "C"
#endif

namespace {
std::string prefsText;
bool booted = false;
}

EXPORT void sim_boot(uint32_t nowMs) {
    simSetTime(nowMs);
    Settings::begin();
    int16_t cal[5];
    // Passende Kalibrierung zu den Rohwerten aus World.cpp (Kreuze bei x 20/300, y 20/220).
    // Ältere Simulator-Versionen speicherten {0,20,300,20,220}: ersetzen.
    const int16_t simCal[5] = {0, 200 + 20 * 12, 200 + 300 * 12, 300 + 20 * 14, 300 + 220 * 14};
    if (!Settings::touchCalibration(cal) || (cal[1] == 20 && cal[2] == 300)) {
        Settings::setTouchCalibration(simCal);
    }
    Power::begin();
    Network::begin();
    Ui::begin();
    booted = true;
}

EXPORT void sim_loop(uint32_t nowMs) {
    if (!booted || world.poweredOff) return;
    simSetTime(nowMs);
    worldUpdate();
    Ui::update();
}

EXPORT void sim_input(int e) {
    if (!booted || world.poweredOff) return;
    Ui::handle((Input::Event)e);
}

EXPORT void sim_touch(int x, int y, int down) { simTouch(x, y, down != 0); }

EXPORT const uint8_t* sim_frame() { return SimDisplay::rgba(); }
EXPORT uint32_t sim_frame_count() { return SimDisplay::frames(); }
EXPORT const char* sim_version() { return SHARKIE_VERSION; }
EXPORT int sim_powered_off() { return world.poweredOff ? 1 : 0; }
EXPORT int sim_power_off_pressed() { return 0; }

// Neustart nach Update: 0 = nein, sonst Zeitpunkt in ms
EXPORT uint32_t sim_reboot_at() { return world.rebootRequested; }

// Umgebung ändern: Schlüssel siehe sim/web/index.html
EXPORT void sim_set(int key, int value) {
    switch (key) {
        case 0: world.ethLink = value; break;
        case 1: world.dhcp = value; break;
        case 2: world.internet = value; break;
        case 3: world.lldp = value; break;
        case 4: world.dmxIn = value; break;
        case 5: world.artnet = value; break;
        case 6: world.artConflict = value; break;
        case 7: world.sacn = value; break;
        case 8: world.rdm = value; break;
        case 9: world.updateAvailable = value; break;
        case 10: world.battery = value; world.measureNow = true; break;
        case 11: world.batteryMilliVolts = value; world.measureNow = true; break;
        case 12: world.external = value; break;
    }
}

// Ein/Aus-Taster am Pololu-Modul: schaltet hart aus (Akku getrennt)
EXPORT void sim_power_button() {
    if (world.external) return;     // mit PoE/USB läuft Sharkie weiter
    world.poweredOff = true;
}

// gespeicherte Einstellungen (Preferences) als Text "key=hex;..."
EXPORT const char* sim_prefs_export() {
    prefsText.clear();
    static const char* hex = "0123456789abcdef";
    for (auto& kv : Preferences::store()) {
        prefsText += kv.first + "=";
        for (uint8_t b : kv.second) { prefsText += hex[b >> 4]; prefsText += hex[b & 15]; }
        prefsText += ";";
    }
    return prefsText.c_str();
}

EXPORT void sim_prefs_import(const char* text) {
    auto& st = Preferences::store();
    st.clear();
    std::string s(text ? text : "");
    size_t pos = 0;
    while (pos < s.size()) {
        size_t eq = s.find('=', pos), end = s.find(';', pos);
        if (eq == std::string::npos || end == std::string::npos || eq > end) break;
        std::vector<uint8_t> v;
        for (size_t i = eq + 1; i + 1 < end; i += 2) v.push_back((uint8_t)strtol(s.substr(i, 2).c_str(), nullptr, 16));
        st[s.substr(pos, eq - pos)] = v;
        pos = end + 1;
    }
}
