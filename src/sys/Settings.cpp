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
}  // namespace Settings
