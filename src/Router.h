#pragma once
#include <Arduino.h>

// Wer sendet wohin? Es ist immer höchstens eine Route aktiv.
namespace Router {

enum class Route : uint8_t {
    Off,            // nur empfangen
    Manual,         // Werte von Hand -> Ziel (XLR und/oder Art-Net)
    ArtnetToDmx,    // Art-Net-Universe -> XLR-Ausgang
    DmxToArtnet,    // XLR-Eingang -> Art-Net-Universe
};

enum class Target : uint8_t { Xlr, Artnet, Both };

void update();

void start(Route r);
void stop();
Route route();

void setTarget(Target t);
Target target();
void setUniverse(uint16_t address);   // Art-Net Port-Address 0..32767
uint16_t universe();

// Bridge Art-Net -> DMX: kommen gerade Daten an?
bool bridgeHasInput();

const char* routeName(Route r);
const char* targetName(Target t);

}  // namespace Router
