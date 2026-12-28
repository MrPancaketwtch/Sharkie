#pragma once
#include <Arduino.h>
#include <IPAddress.h>

// WLAN am Gerät einrichten: Netze suchen und die gespeicherten Zugangsdaten testen.
// Beides läuft im Hintergrund (update() regelmäßig aufrufen) und schaltet das
// WLAN danach wieder aus, wenn es vorher aus war.
namespace WifiTool {

struct Net {
    char ssid[33];
    int8_t rssi;     // dBm
    bool open;       // ohne Passwort
};

enum class Test : uint8_t { Idle, Connecting, Ok, Failed };

void update();

void startScan();
bool scanning();
uint8_t count();
const Net& net(uint8_t i);

void startTest();             // mit Settings::wifiSsid()/wifiPassword()
Test testState();
IPAddress testIp();
void resetTest();

}  // namespace WifiTool
