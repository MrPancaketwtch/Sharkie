#pragma once
#include <Arduino.h>
#include "NetUniverse.h"

// sACN / E1.31 über UDP-Port 5568.
// Empfang per Multicast 239.255.x.y: Sharkie tritt den Gruppen der Universes 1..4,
// dem eingestellten Bridge-Universe und allen per Universe-Discovery gemeldeten bei.
namespace Sacn {

const uint8_t MAX_UNIVERSES = 8;

void begin();
void update();

// Universe zusätzlich abonnieren (Multicast-Gruppe beitreten)
void listen(uint16_t universe);

uint8_t universeCount();
const NetUniverse& universe(uint8_t index);
const NetUniverse* findUniverse(uint16_t universe);

// Senden (data[1..512]) mit Priorität 100
void sendDmx(uint16_t universe, const uint8_t* data, uint16_t length = 512);
// Empfängern mitteilen, dass Sharkie aufhört zu senden
void terminate(uint16_t universe);
uint32_t sentPackets();

// per Universe-Discovery gemeldete Universes (Anzahl)
uint16_t discoveredCount();
uint16_t discovered(uint16_t index);

}  // namespace Sacn
