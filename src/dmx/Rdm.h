#pragma once
#include <Arduino.h>

// RDM-Controller: Geräte an der DMX-Linie finden, Infos lesen,
// Identify ein/aus und Startadresse setzen.
// Sharkie muss dafür der einzige Sender auf der Linie sein (Pult abziehen!).
namespace Rdm {

const uint8_t MAX_DEVICES = 32;

struct Device {
    uint16_t manId = 0;
    uint32_t devId = 0;
    bool infoOk = false;
    uint16_t modelId = 0;
    uint16_t footprint = 0;
    uint16_t address = 0;          // DMX-Startadresse (0xFFFF = keine)
    uint8_t personality = 0;
    uint8_t personalities = 0;
    bool identify = false;
    char label[33] = "";           // vom Benutzer vergebener Name
    char manufacturer[33] = "";
    char model[33] = "";
};

enum class State : uint8_t { Idle, Busy, Done, Error };

void discover();                                   // neue Suche
void identify(uint8_t index, bool on);
void setAddress(uint8_t index, uint16_t address);

bool busy();
State state();
String message();
uint8_t count();
Device device(uint8_t index);
String uidText(const Device& d);

}  // namespace Rdm
