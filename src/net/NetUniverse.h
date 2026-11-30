#pragma once
#include <Arduino.h>
#include <IPAddress.h>

// Ein über das Netz empfangenes DMX-Universe (Art-Net oder sACN)
struct NetUniverse {
    bool used = false;
    uint16_t address = 0;          // Art-Net: Port-Address 0..32767, sACN: 1..63999
    IPAddress source;
    char sourceName[64] = "";      // nur sACN
    uint8_t priority = 0;          // nur sACN (0..200, Standard 100)
    uint8_t otherPriority = 0;     // Priorität der zweiten Quelle bei Konflikt
    uint8_t data[513] = {0};       // data[1..512] = Kanäle (Index 0 ungenutzt)
    uint16_t length = 0;
    float fps = 0;
    uint32_t packets = 0;
    uint32_t outOfOrder = 0;       // nur sACN: verworfene Pakete (Reihenfolge)
    uint32_t lastMs = 0;
    uint32_t conflictMs = 0;       // zuletzt zweite Quelle auf demselben Universe gesehen
    // intern
    uint8_t cid[16] = {0};         // nur sACN: ID der Quelle
    uint8_t lastSequence = 0;
    uint32_t fpsStart = 0;
    uint32_t fpsCount = 0;
};

inline void netUniverseUpdateFps(NetUniverse& u, uint32_t now) {
    if (!u.used || now - u.fpsStart < 1000) return;
    u.fps = u.fpsCount * 1000.0f / (now - u.fpsStart);
    u.fpsCount = 0;
    u.fpsStart = now;
}

inline bool netUniverseActive(const NetUniverse& u) {
    return u.used && u.lastMs && millis() - u.lastMs < 1000;
}

inline bool netUniverseConflict(const NetUniverse& u) {
    return u.conflictMs && millis() - u.conflictMs < 3000;
}
