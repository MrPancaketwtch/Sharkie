#pragma once
#include <Arduino.h>
#include <IPAddress.h>

// Dauer-Ping (1 pro Sekunde) mit Statistik, wie "ping -t" am PC
namespace Ping {

struct Stats {
    bool running = false;
    IPAddress target;
    uint32_t sent = 0;
    uint32_t received = 0;
    bool lastOk = false;
    uint32_t lastMs = 0;        // Antwortzeit der letzten Antwort
    uint32_t minMs = 0;
    uint32_t maxMs = 0;
    uint32_t sumMs = 0;
    uint8_t ttl = 0;
};

void start(const IPAddress& target);
void stop();
Stats stats();

}  // namespace Ping
