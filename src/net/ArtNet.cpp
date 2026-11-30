#include "ArtNet.h"
#include <WiFiUdp.h>
#include "Network.h"
#include "config.h"

namespace ArtNet {
namespace {

const uint16_t PORT = 6454;
const uint16_t OP_POLL = 0x2000;
const uint16_t OP_POLL_REPLY = 0x2100;
const uint16_t OP_DMX = 0x5000;
const uint8_t PROTOCOL_VERSION = 14;
const char ID[8] = {'A', 'r', 't', '-', 'N', 'e', 't', 0};

WiFiUDP udp;
bool started = false;
uint8_t packet[600];

Universe universes[MAX_UNIVERSES];
Node nodes[MAX_NODES];
uint8_t nNodes = 0;

uint8_t txSequence = 1;
uint32_t txPackets = 0;
uint16_t lastTxAddress = 0;
bool hasSent = false;

void writeHeader(uint8_t* p, uint16_t opcode) {
    memcpy(p, ID, 8);
    p[8] = opcode & 0xFF;         // OpCode ist Little Endian
    p[9] = opcode >> 8;
}

Universe& slotFor(uint16_t address) {
    // vorhandenes Universe oder freien / ältesten Platz nehmen
    Universe* oldest = &universes[0];
    for (auto& u : universes) {
        if (u.used && u.address == address) return u;
    }
    for (auto& u : universes) {
        if (!u.used) { oldest = &u; break; }
        if (u.lastMs < oldest->lastMs) oldest = &u;
    }
    *oldest = Universe{};
    oldest->used = true;
    oldest->address = address;
    oldest->fpsStart = millis();
    return *oldest;
}

void handleDmx(const uint8_t* p, int len, IPAddress from) {
    if (len < 18) return;
    uint16_t address = ((p[15] & 0x7F) << 8) | p[14];
    uint16_t dlen = (p[16] << 8) | p[17];
    if (dlen > 512) dlen = 512;
    if (18 + dlen > len) dlen = len - 18;

    uint32_t now = millis();
    Universe& u = slotFor(address);
    if (u.packets > 0 && u.source != from && now - u.lastMs < 1000) {
        u.conflictMs = now;   // zwei Sender auf einem Universe = Merge-Problem
    }
    u.source = from;
    memcpy(u.data + 1, p + 18, dlen);
    if (dlen < 512) memset(u.data + 1 + dlen, 0, 512 - dlen);
    u.length = dlen;
    u.packets++;
    u.fpsCount++;
    u.lastMs = now;
}

void sendPollReply() {
    const NetStatus& n = Network::status();
    uint8_t r[239] = {0};
    writeHeader(r, OP_POLL_REPLY);
    for (int i = 0; i < 4; i++) r[10 + i] = n.ip[i];
    r[14] = PORT & 0xFF;
    r[15] = PORT >> 8;
    r[16] = 0; r[17] = 1;                     // Firmware-Version
    uint16_t a = hasSent ? lastTxAddress : 0;
    r[18] = (a >> 8) & 0x7F;                  // Net
    r[19] = (a >> 4) & 0x0F;                  // SubNet
    r[20] = 0x00; r[21] = 0xFF;               // OEM: unbekannt
    r[23] = 0xD0;                             // Status1: Indikatoren normal, Adresse per Netz
    r[24] = 0xF0; r[25] = 0x7F;               // ESTA: Prototyp-ID 0x7FF0
    strncpy((char*)r + 26, SHARKIE_NAME, 17);
    snprintf((char*)r + 44, 64, "%s DMX/Netzwerk-Tester v%s", SHARKIE_NAME, SHARKIE_VERSION);
    snprintf((char*)r + 108, 64, "#0001 [%04lu] OK", (unsigned long)(txPackets % 10000));
    r[173] = 1;                               // ein Port
    r[174] = 0xC0;                            // kann Art-Net ausgeben und einspeisen, DMX512
    r[182] = 0x80;                            // Ausgang aktiv
    r[186] = a & 0x0F;                        // SwIn
    r[190] = a & 0x0F;                        // SwOut
    r[200] = 0x00;                            // Style: StNode
    uint8_t mac[6];
    sscanf(n.mac.c_str(), "%hhx:%hhx:%hhx:%hhx:%hhx:%hhx",
           &mac[0], &mac[1], &mac[2], &mac[3], &mac[4], &mac[5]);
    memcpy(r + 201, mac, 6);
    for (int i = 0; i < 4; i++) r[207 + i] = n.ip[i];
    r[211] = 1;                               // BindIndex
    r[212] = 0x0E;                            // Status2: 15-Bit-Adressen, DHCP-fähig, DHCP aktiv
    udp.beginPacket(Network::broadcastAddress(), PORT);
    udp.write(r, sizeof(r));
    udp.endPacket();
}

void handlePollReply(const uint8_t* p, int len) {
    if (len < 207) return;
    IPAddress ip(p[10], p[11], p[12], p[13]);
    if (ip == Network::status().ip) return;   // uns selbst nicht auflisten
    Node* n = nullptr;
    for (uint8_t i = 0; i < nNodes; i++) {
        // gleiche IP + BindIndex = gleicher Node
        if (nodes[i].ip == ip) { n = &nodes[i]; break; }
    }
    if (!n) {
        if (nNodes >= MAX_NODES) return;
        n = &nodes[nNodes++];
    }
    n->ip = ip;
    memcpy(n->shortName, p + 26, 17); n->shortName[17] = 0;
    memcpy(n->longName, p + 44, 63);  n->longName[63] = 0;
    n->ports = p[173];
    n->firstUniverse = ((p[18] & 0x7F) << 8) | ((p[19] & 0x0F) << 4) | (p[190] & 0x0F);
}

void handlePacket(int len) {
    if (len < 12 || memcmp(packet, ID, 8) != 0) return;
    uint16_t op = packet[8] | (packet[9] << 8);
    IPAddress from = udp.remoteIP();
    if (from == Network::status().ip) return;  // eigene Broadcasts ignorieren
    switch (op) {
        case OP_DMX:        handleDmx(packet, len, from); break;
        case OP_POLL:       sendPollReply(); break;
        case OP_POLL_REPLY: handlePollReply(packet, len); break;
        default: break;
    }
}

void updateFps() {
    uint32_t now = millis();
    for (auto& u : universes) {
        if (!u.used) continue;
        if (now - u.fpsStart >= 1000) {
            u.fps = u.fpsCount * 1000.0f / (now - u.fpsStart);
            u.fpsCount = 0;
            u.fpsStart = now;
        }
    }
}
}  // namespace

void begin() {}

void update() {
    bool hasIp = Network::status().hasIp;
    if (hasIp && !started) {
        started = udp.begin(PORT);
        if (started) {
            Serial.println("[ART] lauscht auf UDP 6454");
            poll();
        }
    } else if (!hasIp && started) {
        udp.stop();
        started = false;
    }
    if (!started) return;

    // mehrere Pakete pro Durchlauf abarbeiten, aber nicht ewig blockieren
    for (int i = 0; i < 8; i++) {
        int len = udp.parsePacket();
        if (len <= 0) break;
        int n = udp.read(packet, sizeof(packet));
        if (n > 0) handlePacket(n);
    }
    updateFps();
}

uint8_t universeCount() {
    uint8_t c = 0;
    for (auto& u : universes) if (u.used) c++;
    return c;
}

const Universe& universe(uint8_t index) {
    for (auto& u : universes) {
        if (!u.used) continue;
        if (index == 0) return u;
        index--;
    }
    return universes[0];
}

const Universe* findUniverse(uint16_t address) {
    for (auto& u : universes) {
        if (u.used && u.address == address) return &u;
    }
    return nullptr;
}

bool active(const Universe& u) { return u.used && millis() - u.lastMs < 1000; }
bool conflict(const Universe& u) { return u.conflictMs && millis() - u.conflictMs < 3000; }

void sendDmx(uint16_t address, const uint8_t* data, uint16_t length) {
    if (!started) return;
    if (length > 512) length = 512;
    if (length & 1) length++;               // Art-Net verlangt gerade Länge
    uint8_t* p = packet;
    writeHeader(p, OP_DMX);
    p[10] = 0;
    p[11] = PROTOCOL_VERSION;
    p[12] = txSequence;
    txSequence = txSequence == 255 ? 1 : txSequence + 1;
    p[13] = 0;                               // Physical
    p[14] = address & 0xFF;                  // SubUni
    p[15] = (address >> 8) & 0x7F;           // Net
    p[16] = length >> 8;
    p[17] = length & 0xFF;
    memcpy(p + 18, data + 1, length);
    udp.beginPacket(Network::broadcastAddress(), PORT);
    udp.write(p, 18 + length);
    udp.endPacket();
    txPackets++;
    lastTxAddress = address;
    hasSent = true;
}

uint32_t sentPackets() { return txPackets; }

void poll() {
    if (!started) return;
    nNodes = 0;
    uint8_t p[14] = {0};
    writeHeader(p, OP_POLL);
    p[11] = PROTOCOL_VERSION;
    udp.beginPacket(Network::broadcastAddress(), PORT);
    udp.write(p, sizeof(p));
    udp.endPacket();
}

uint8_t nodeCount() { return nNodes; }
const Node& node(uint8_t index) { return nodes[index < nNodes ? index : 0]; }

String formatAddress(uint16_t a) {
    char buf[24];
    snprintf(buf, sizeof(buf), "%u (%u:%u:%u)", a, (a >> 8) & 0x7F, (a >> 4) & 0x0F, a & 0x0F);
    return String(buf);
}

}  // namespace ArtNet
