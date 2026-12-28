#pragma once
#include <Arduino.h>

// Einstellbare Umgebung des Simulators (Schalter in der Web-Oberfläche)
struct World {
    bool ethLink = true;          // Netzwerkkabel steckt
    bool dhcp = true;             // DHCP-Server im Netz (sonst APIPA)
    bool internet = true;         // Weg ins Internet (Updates, Ping 1.1.1.1)
    bool lldp = true;             // Switch sendet LLDP
    bool dmxIn = true;            // DMX-Signal am XLR-Eingang
    bool artnet = true;           // Art-Net-Daten im Netz
    bool artConflict = false;     // zweite Art-Net-Quelle auf Universe 0
    bool sacn = true;             // sACN-Daten im Netz
    bool rdm = true;              // RDM-Geräte an der Linie
    bool updateAvailable = true;  // neueres Release vorhanden
    bool battery = true;          // Akku angeschlossen
    int batteryMilliVolts = 3900;
    bool external = false;        // PoE/USB angeschlossen
    bool measureNow = false;      // Akku sofort neu messen (statt alle 30 s)
    // vom Simulator gesetzt
    bool poweredOff = false;      // Ein/Aus-Modul hat abgeschaltet
    uint32_t rebootRequested = 0; // Neustart nach "Update installiert"
};
extern World world;

void simSetTime(uint32_t ms);
void simTouch(int x, int y, bool down);
void worldUpdate();
