#pragma once
#include <Arduino.h>

// Dauerhaft gespeicherte Einstellungen (NVS-Flash)
namespace Settings {
    void begin();
    bool hasWifi();
    String wifiSsid();
    String wifiPassword();
    void setWifi(const String& ssid, const String& password);
    void clearWifi();
}
