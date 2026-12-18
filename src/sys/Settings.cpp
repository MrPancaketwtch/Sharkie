#include "Settings.h"
#include <Preferences.h>

namespace Settings {
namespace {
Preferences prefs;
}

void begin() { prefs.begin("sharkie", false); }
bool hasWifi() { return prefs.getString("wifi_ssid", "").length() > 0; }
String wifiSsid() { return prefs.getString("wifi_ssid", ""); }
String wifiPassword() { return prefs.getString("wifi_pass", ""); }

void setWifi(const String& ssid, const String& password) {
    prefs.putString("wifi_ssid", ssid);
    prefs.putString("wifi_pass", password);
}

void clearWifi() {
    prefs.remove("wifi_ssid");
    prefs.remove("wifi_pass");
}

bool touchCalibration(int16_t* values) {
    return prefs.getBytes("touch_cal", values, 5 * sizeof(int16_t)) == 5 * sizeof(int16_t);
}

void setTouchCalibration(const int16_t* values) {
    prefs.putBytes("touch_cal", values, 5 * sizeof(int16_t));
}

StaticIpConfig staticIp() {
    StaticIpConfig c;
    c.enabled = prefs.getBool("ip_static", false);
    c.ip = IPAddress(prefs.getUInt("ip_addr", 0));
    c.mask = IPAddress(prefs.getUInt("ip_mask", 0));
    c.gateway = IPAddress(prefs.getUInt("ip_gw", 0));
    c.dns = IPAddress(prefs.getUInt("ip_dns", 0));
    if ((uint32_t)c.ip == 0 || (uint32_t)c.mask == 0) c.enabled = false;
    return c;
}

void setStaticIp(const StaticIpConfig& c) {
    prefs.putBool("ip_static", c.enabled);
    prefs.putUInt("ip_addr", (uint32_t)c.ip);
    prefs.putUInt("ip_mask", (uint32_t)c.mask);
    prefs.putUInt("ip_gw", (uint32_t)c.gateway);
    prefs.putUInt("ip_dns", (uint32_t)c.dns);
}
}  // namespace Settings
