#pragma once
#include <Arduino.h>
#include <IPAddress.h>

// Woher die Ethernet-Adresse stammt
enum class AddrMode : uint8_t {
    Dhcp,     // vom DHCP-Server (oder noch auf der Suche danach)
    Apipa,    // kein DHCP gefunden: selbst gewählte 169.254.x.y
    Static,   // fest eingestellt (System > Netzwerk)
};

// Ethernet-Status: Link, Geschwindigkeit, Adressdaten.
struct NetStatus {
    bool linkUp = false;
    bool hasIp = false;
    AddrMode mode = AddrMode::Dhcp;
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
    void update();                  // aus loop(): APIPA-Rückfall, DHCP-Suche
    void applyConfig();             // nach Änderung der festen IP in den Settings
    const NetStatus& status();
    IPAddress broadcastAddress();   // gerichteter Broadcast des eigenen Subnetzes
    const char* modeText(AddrMode m);
}
