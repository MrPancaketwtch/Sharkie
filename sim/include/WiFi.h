#pragma once
#include <Arduino.h>

enum wl_status_t { WL_IDLE_STATUS = 0, WL_CONNECTED = 3, WL_DISCONNECTED = 6 };

struct SimWiFi {
    IPAddress softAPIP() const { return IPAddress(192, 168, 4, 1); }
    wl_status_t status() const;
};
extern SimWiFi WiFi;
