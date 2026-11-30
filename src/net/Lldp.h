#pragma once
#include <Arduino.h>
#include <IPAddress.h>

// Liest LLDP- und CDP-Pakete des Switches mit: Name, Port, VLAN, PoE.
// Managed Switches senden etwa alle 30 s, unmanaged Switches gar nicht.
struct Neighbor {
    bool valid = false;
    bool isCdp = false;
    char systemName[48] = "";     // LLDP System Name / CDP Device ID
    char portId[32] = "";         // LLDP Port ID / CDP Port ID
    char portDesc[48] = "";       // LLDP Port Description
    char model[64] = "";          // LLDP System Description / CDP Platform
    char vlanName[32] = "";
    uint16_t vlan = 0;            // Port VLAN ID (LLDP) / Native VLAN (CDP), 0 = unbekannt
    IPAddress mgmtIp;
    bool hasMgmtIp = false;
    bool poeInfo = false;         // Switch meldet PoE-Daten
    uint16_t poeAllocatedDeciW = 0; // zugeteilte Leistung in 0,1 W
    uint8_t poeClass = 0;
    uint16_t ttl = 0;             // Sekunden, wie lange die Info gültig ist
    uint32_t lastSeenMs = 0;
    uint32_t frames = 0;
};

namespace Lldp {
    // Wird von Network bei "Link up" aufgerufen
    void attach(void* ethHandle);
    // Kopie des zuletzt gesehenen Nachbarn (thread-sicher)
    Neighbor neighbor();
    void clear();
}
