#pragma once
#include <Arduino.h>
#include <IPAddress.h>

// Ethernet-Status: Link, Geschwindigkeit, DHCP-Daten.
// Spätere Erweiterungen: Ping, LLDP/CDP, ARP-Scan, Art-Net/sACN.
struct NetStatus {
    bool linkUp = false;
    bool hasIp = false;
    uint8_t speedMbps = 0;
    bool fullDuplex = false;
    String mac;
    IPAddress ip;
    IPAddress subnet;
    IPAddress gateway;
    IPAddress dns;
    uint32_t linkChanges = 0;   // wie oft der Link geflattert hat
};

namespace Network {
    void begin();
    const NetStatus& status();
    IPAddress broadcastAddress();   // gerichteter Broadcast des eigenen Subnetzes
}
