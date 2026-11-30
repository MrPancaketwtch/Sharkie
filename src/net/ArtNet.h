#pragma once
#include <Arduino.h>
#include <IPAddress.h>

// Art-Net 4 über UDP-Port 6454: ArtDmx senden/empfangen, Nodes finden (ArtPoll),
// und auf ArtPoll antworten, damit Pulte Sharkie als Node sehen.
namespace ArtNet {

const uint8_t MAX_UNIVERSES = 8;
const uint8_t MAX_NODES = 12;

struct Universe {
    bool used = false;
    uint16_t address = 0;      // 15-Bit Port-Address (Net:SubNet:Universe)
    IPAddress source;
    uint8_t data[513] = {0};   // data[1..512] = Kanäle (Index 0 ungenutzt)
    uint16_t length = 0;
    float fps = 0;
    uint32_t packets = 0;
    uint32_t lastMs = 0;
    uint32_t conflictMs = 0;   // zuletzt zweite Quelle auf demselben Universe gesehen
    // intern
    uint32_t fpsStart = 0;
    uint32_t fpsCount = 0;
};

struct Node {
    IPAddress ip;
    char shortName[18];
    char longName[64];
    uint16_t firstUniverse;    // Port-Address des ersten Ausgangs
    uint8_t ports;
};

void begin();
void update();

// Empfang
uint8_t universeCount();
const Universe& universe(uint8_t index);       // 0..universeCount()-1
const Universe* findUniverse(uint16_t address);
bool active(const Universe& u);                 // Daten in der letzten Sekunde
bool conflict(const Universe& u);               // zwei Quellen gleichzeitig

// Senden (data[1..512])
void sendDmx(uint16_t address, const uint8_t* data, uint16_t length = 512);
uint32_t sentPackets();

// Node-Suche
void poll();
uint8_t nodeCount();
const Node& node(uint8_t index);

// Formatierung "1 (0:0:1)"
String formatAddress(uint16_t address);

}  // namespace ArtNet
