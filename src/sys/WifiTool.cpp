#include "WifiTool.h"
#include <WiFi.h>
#include "Settings.h"
#include "Updater.h"
#include "WebUi.h"

namespace WifiTool {
namespace {

const uint8_t MAX_NETS = 12;
const uint32_t TEST_TIMEOUT_MS = 12000;

Net nets[MAX_NETS];
uint8_t netCount = 0;
bool scanOn = false;
bool weStarted = false;      // WLAN nur für Suche/Test eingeschaltet
Test test = Test::Idle;
uint32_t testStartMs = 0;
IPAddress ip;

bool updaterBusy() {
    Updater::State s = Updater::status().state;
    return s == Updater::State::Checking || s == Updater::State::Installing;
}

void staOn() {
    if (WiFi.getMode() & WIFI_STA) return;
    WiFi.mode(WebUi::setupActive() ? WIFI_AP_STA : WIFI_STA);
    weStarted = true;
}

void release() {
    if (!weStarted || scanOn || test == Test::Connecting) return;
    WiFi.disconnect(true);
    WiFi.mode(WebUi::setupActive() ? WIFI_AP : WIFI_OFF);
    weStarted = false;
}

void collect(int found) {
    netCount = 0;
    for (int i = 0; i < found; i++) {
        String s = WiFi.SSID(i);
        if (!s.length()) continue;                        // verstecktes Netz
        int8_t rssi = WiFi.RSSI(i);
        bool open = WiFi.encryptionType(i) == WIFI_AUTH_OPEN;
        int same = -1;
        for (int k = 0; k < netCount; k++) if (s == nets[k].ssid) same = k;
        if (same >= 0) {                                  // gleiches Netz, mehrere Sender
            if (rssi > nets[same].rssi) nets[same].rssi = rssi;
            continue;
        }
        // nach Signalstärke einsortieren, nur die stärksten behalten
        int pos = netCount;
        while (pos > 0 && nets[pos - 1].rssi < rssi) pos--;
        if (pos >= MAX_NETS) continue;
        int last = netCount < MAX_NETS ? netCount : MAX_NETS - 1;
        for (int k = last; k > pos; k--) nets[k] = nets[k - 1];
        strncpy(nets[pos].ssid, s.c_str(), sizeof(nets[pos].ssid) - 1);
        nets[pos].ssid[sizeof(nets[pos].ssid) - 1] = 0;
        nets[pos].rssi = rssi;
        nets[pos].open = open;
        if (netCount < MAX_NETS) netCount++;
    }
}

}  // namespace

void update() {
    if (scanOn) {
        int r = WiFi.scanComplete();
        if (r == WIFI_SCAN_RUNNING) return;
        if (r >= 0) collect(r);
        WiFi.scanDelete();
        scanOn = false;
        release();
    }
    if (test == Test::Connecting) {
        if (WiFi.status() == WL_CONNECTED) {
            ip = WiFi.localIP();
            test = Test::Ok;
        } else if (millis() - testStartMs > TEST_TIMEOUT_MS) {
            test = Test::Failed;
        } else {
            return;
        }
        release();
    }
}

void startScan() {
    if (scanOn || test == Test::Connecting || updaterBusy()) return;
    staOn();
    WiFi.scanDelete();
    if (WiFi.scanNetworks(true) == WIFI_SCAN_FAILED) { release(); return; }
    scanOn = true;
}

bool scanning() { return scanOn; }
uint8_t count() { return netCount; }
const Net& net(uint8_t i) { return nets[i < netCount ? i : 0]; }

void startTest() {
    if (!Settings::hasWifi() || scanOn || updaterBusy()) { test = Test::Failed; return; }
    staOn();
    WiFi.disconnect();
    WiFi.begin(Settings::wifiSsid().c_str(), Settings::wifiPassword().c_str());
    test = Test::Connecting;
    testStartMs = millis();
}

Test testState() { return test; }
IPAddress testIp() { return ip; }
void resetTest() { if (test != Test::Connecting) test = Test::Idle; }

}  // namespace WifiTool
