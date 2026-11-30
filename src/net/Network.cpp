#include "Network.h"
#include <ETH.h>
#include <WiFi.h>
#include "pins.h"
#include "config.h"

namespace {
NetStatus s;

void refreshIp() {
    s.ip = ETH.localIP();
    s.subnet = ETH.subnetMask();
    s.gateway = ETH.gatewayIP();
    s.dns = ETH.dnsIP();
}

void onEvent(arduino_event_id_t event) {
    switch (event) {
        case ARDUINO_EVENT_ETH_START:
            ETH.setHostname(SHARKIE_HOSTNAME);
            s.mac = ETH.macAddress();
            break;
        case ARDUINO_EVENT_ETH_CONNECTED:
            s.linkUp = true;
            s.speedMbps = ETH.linkSpeed();
            s.fullDuplex = ETH.fullDuplex();
            s.linkChanges++;
            Serial.printf("[NET] Link up: %u Mbit/s, %s\n", s.speedMbps,
                          s.fullDuplex ? "Full Duplex" : "Half Duplex");
            break;
        case ARDUINO_EVENT_ETH_GOT_IP:
            s.hasIp = true;
            refreshIp();
            Serial.printf("[NET] DHCP: IP %s  GW %s  DNS %s\n",
                          s.ip.toString().c_str(), s.gateway.toString().c_str(),
                          s.dns.toString().c_str());
            break;
        case ARDUINO_EVENT_ETH_DISCONNECTED:
            s.linkUp = false;
            s.hasIp = false;
            s.speedMbps = 0;
            s.linkChanges++;
            Serial.println("[NET] Link down");
            break;
        case ARDUINO_EVENT_ETH_STOP:
            s.linkUp = false;
            s.hasIp = false;
            break;
        default:
            break;
    }
}
}  // namespace

namespace Network {

void begin() {
    WiFi.onEvent(onEvent);
    // ESP32-POE-ISO: LAN8720, Takt wird vom ESP32 auf GPIO17 erzeugt
    ETH.begin(ETH_PHY_ADDRESS, PIN_ETH_POWER, PIN_ETH_MDC, PIN_ETH_MDIO,
              ETH_PHY_LAN8720, ETH_CLOCK_GPIO17_OUT);
}

const NetStatus& status() { return s; }

}  // namespace Network
