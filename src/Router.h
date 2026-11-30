#pragma once
#include <Arduino.h>

// Wer sendet wohin? Es ist immer höchstens eine Route aktiv.
namespace Router {

enum class Route : uint8_t {
    Off,        // nur empfangen
    Manual,     // Werte von Hand -> Ziel (XLR und/oder Netz)
    NetToDmx,   // Art-Net/sACN-Universe -> XLR-Ausgang
    DmxToNet,   // XLR-Eingang -> Art-Net/sACN-Universe
};

enum class Target : uint8_t { Xlr, Net, Both };      // Ziel beim manuellen Senden
enum class Protocol : uint8_t { ArtNet, Sacn };      // Netzwerkprotokoll

void update();

void start(Route r);
void stop();
Route route();

void setTarget(Target t);
Target target();
void setProtocol(Protocol p);
Protocol protocol();
// Art-Net: Port-Address 0..32767, sACN: Universe 1..63999
void setUniverse(int32_t universe);
uint16_t universe();

bool bridgeHasInput();   // kommen für die Bridge gerade Netzdaten an?

String routeName(Route r);
String targetName(Target t);
const char* protocolName(Protocol p);
String formatUniverse(uint16_t universe);   // passend zum Protokoll

}  // namespace Router
