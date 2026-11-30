#include "Sacn.h"
#include <lwip/sockets.h>
#include <lwip/inet.h>
#include "Network.h"
#include "config.h"

namespace Sacn {
namespace {

const uint16_t PORT = 5568;
const uint16_t DISCOVERY_UNIVERSE = 64214;
const uint32_t VECTOR_ROOT_DATA = 0x00000004;
const uint32_t VECTOR_ROOT_EXTENDED = 0x00000008;
const uint32_t VECTOR_FRAMING_DATA = 0x00000002;
const uint32_t VECTOR_FRAMING_DISCOVERY = 0x00000002;
const uint8_t ACN_ID[12] = {'A', 'S', 'C', '-', 'E', '1', '.', '1', '7', 0, 0, 0};
const uint32_t SOURCE_TIMEOUT_MS = 2500;   // E1.31: Quelle gilt nach 2,5 s als weg
const uint8_t MAX_GROUPS = 6;              // lwIP: max. 8 IGMP-Gruppen, eine braucht das System
const uint16_t MAX_DISCOVERED = 32;

int sock = -1;
uint8_t packet[640];
NetUniverse universes[MAX_UNIVERSES];

uint16_t groups[MAX_GROUPS];
uint8_t nGroups = 0;

uint16_t discoveredList[MAX_DISCOVERED];
uint16_t nDiscovered = 0;

uint8_t cid[16];
uint8_t txSequence[MAX_GROUPS] = {0};
uint16_t txUniverse[MAX_GROUPS] = {0};
uint32_t txPackets = 0;

uint32_t be32(const uint8_t* p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | (p[2] << 8) | p[3];
}
uint16_t be16(const uint8_t* p) { return (p[0] << 8) | p[1]; }
void put16(uint8_t* p, uint16_t v) { p[0] = v >> 8; p[1] = v & 0xFF; }
void put32(uint8_t* p, uint32_t v) { p[0] = v >> 24; p[1] = v >> 16; p[2] = v >> 8; p[3] = v; }

// Multicast immer über Ethernet, auch wenn WLAN (für Updates) verbunden ist
in_addr ethInterface() {
    in_addr a;
    a.s_addr = (uint32_t)Network::status().ip;
    return a;
}

in_addr multicastAddr(uint16_t universe) {
    in_addr a;
    a.s_addr = htonl((239UL << 24) | (255UL << 16) | universe);
    return a;
}

bool join(uint16_t universe) {
    if (sock < 0 || universe == 0) return false;
    for (uint8_t i = 0; i < nGroups; i++) if (groups[i] == universe) return true;
    if (nGroups >= MAX_GROUPS) return false;
    ip_mreq mreq;
    mreq.imr_multiaddr = multicastAddr(universe);
    mreq.imr_interface = ethInterface();
    if (setsockopt(sock, IPPROTO_IP, IP_ADD_MEMBERSHIP, &mreq, sizeof(mreq)) != 0) {
        Serial.printf("[SACN] Beitritt Universe %u fehlgeschlagen\n", universe);
        return false;
    }
    groups[nGroups++] = universe;
    return true;
}

void openSocket() {
    sock = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (sock < 0) return;
    int yes = 1;
    setsockopt(sock, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof(yes));
    sockaddr_in addr = {};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(PORT);
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    if (bind(sock, (sockaddr*)&addr, sizeof(addr)) != 0) {
        close(sock);
        sock = -1;
        return;
    }
    uint8_t ttl = 8;
    setsockopt(sock, IPPROTO_IP, IP_MULTICAST_TTL, &ttl, sizeof(ttl));
    in_addr iface = ethInterface();
    setsockopt(sock, IPPROTO_IP, IP_MULTICAST_IF, &iface, sizeof(iface));
    nGroups = 0;
    join(DISCOVERY_UNIVERSE);
    for (uint16_t u = 1; u <= 4; u++) join(u);
    Serial.println("[SACN] lauscht auf UDP 5568");
}

void closeSocket() {
    if (sock >= 0) close(sock);
    sock = -1;
    nGroups = 0;
}

NetUniverse& slotFor(uint16_t universe) {
    NetUniverse* oldest = &universes[0];
    for (auto& u : universes) if (u.used && u.address == universe) return u;
    for (auto& u : universes) {
        if (!u.used) { oldest = &u; break; }
        if (u.lastMs < oldest->lastMs) oldest = &u;
    }
    *oldest = NetUniverse{};
    oldest->used = true;
    oldest->address = universe;
    oldest->fpsStart = millis();
    return *oldest;
}

void handleData(const uint8_t* p, int len, IPAddress from) {
    if (len < 126 || be32(p + 40) != VECTOR_FRAMING_DATA) return;
    if (p[117] != 0x02 || p[118] != 0xA1) return;          // DMP-Layer prüfen
    uint8_t options = p[112];
    if (options & 0x80) return;                             // Preview-Daten nicht ausgeben
    uint16_t universe = be16(p + 113);
    uint16_t count = be16(p + 123);                         // Start-Code + Kanäle
    if (count == 0 || p[125] != 0x00) return;               // nur normale Dimmerdaten
    uint16_t slots = count - 1;
    if (slots > 512) slots = 512;
    if (126 + slots > len) slots = len - 126;

    const uint8_t* srcCid = p + 22;
    uint8_t priority = p[108];
    uint8_t sequence = p[111];
    uint32_t now = millis();
    NetUniverse& u = slotFor(universe);

    bool sameSource = memcmp(u.cid, srcCid, 16) == 0;
    bool winnerGone = u.packets == 0 || now - u.lastMs > SOURCE_TIMEOUT_MS;

    if (sameSource) {
        int8_t diff = (int8_t)(sequence - u.lastSequence);
        if (diff <= 0 && diff > -20) { u.outOfOrder++; return; }
    } else if (!winnerGone) {
        // zweite Quelle: höhere Priorität gewinnt, sonst nur als Konflikt merken
        u.conflictMs = now;
        if (priority <= u.priority) {
            u.otherPriority = priority;
            return;
        }
        u.otherPriority = u.priority;
    }

    if (options & 0x40) {                                   // Stream Terminated
        u.lastMs = 0;
        return;
    }
    memcpy(u.cid, srcCid, 16);
    u.lastSequence = sequence;
    u.priority = priority;
    u.source = from;
    memcpy(u.sourceName, p + 44, 63);
    u.sourceName[63] = 0;
    memcpy(u.data + 1, p + 126, slots);
    if (slots < 512) memset(u.data + 1 + slots, 0, 512 - slots);
    u.length = slots;
    u.packets++;
    u.fpsCount++;
    u.lastMs = now;
}

void handleDiscovery(const uint8_t* p, int len) {
    if (len < 120 || be32(p + 40) != VECTOR_FRAMING_DISCOVERY) return;
    if (be32(p + 114) != 0x00000001) return;
    for (int i = 120; i + 1 < len; i += 2) {
        uint16_t uni = be16(p + i);
        bool known = false;
        for (uint16_t k = 0; k < nDiscovered; k++) if (discoveredList[k] == uni) known = true;
        if (!known && nDiscovered < MAX_DISCOVERED) discoveredList[nDiscovered++] = uni;
        join(uni);   // automatisch mithören, solange Gruppen frei sind
    }
}

void handlePacket(int len, IPAddress from) {
    if (len < 44 || be16(packet) != 0x0010 || memcmp(packet + 4, ACN_ID, 12) != 0) return;
    if (from == Network::status().ip) return;
    uint32_t vector = be32(packet + 18);
    if (vector == VECTOR_ROOT_DATA) handleData(packet, len, from);
    else if (vector == VECTOR_ROOT_EXTENDED) handleDiscovery(packet, len);
}

int txSlot(uint16_t universe) {
    for (uint8_t i = 0; i < MAX_GROUPS; i++) if (txUniverse[i] == universe) return i;
    for (uint8_t i = 0; i < MAX_GROUPS; i++) {
        if (txUniverse[i] == 0) { txUniverse[i] = universe; return i; }
    }
    txUniverse[0] = universe;
    return 0;
}

void buildAndSend(uint16_t universe, const uint8_t* data, uint16_t slots, uint8_t options) {
    if (sock < 0 || universe == 0 || universe > 63999) return;
    if (slots > 512) slots = 512;
    uint8_t* p = packet;
    memset(p, 0, 126);
    // Root Layer
    put16(p, 0x0010);
    memcpy(p + 4, ACN_ID, 12);
    put16(p + 16, 0x7000 | (110 + slots));
    put32(p + 18, VECTOR_ROOT_DATA);
    memcpy(p + 22, cid, 16);
    // Framing Layer
    put16(p + 38, 0x7000 | (88 + slots));
    put32(p + 40, VECTOR_FRAMING_DATA);
    strncpy((char*)p + 44, SHARKIE_NAME, 63);
    p[108] = 100;                                  // Priorität
    p[111] = txSequence[txSlot(universe)]++;
    p[112] = options;
    put16(p + 113, universe);
    // DMP Layer
    put16(p + 115, 0x7000 | (11 + slots));
    p[117] = 0x02;
    p[118] = 0xA1;
    put16(p + 121, 0x0001);
    put16(p + 123, slots + 1);
    p[125] = 0x00;                                 // Start-Code
    memcpy(p + 126, data + 1, slots);

    sockaddr_in to = {};
    to.sin_family = AF_INET;
    to.sin_port = htons(PORT);
    to.sin_addr = multicastAddr(universe);
    sendto(sock, p, 126 + slots, 0, (sockaddr*)&to, sizeof(to));
    txPackets++;
}
}  // namespace

void begin() {
    // CID (eindeutige Quellen-ID) aus der MAC-Adresse ableiten
    uint64_t mac = ESP.getEfuseMac();
    memset(cid, 0, sizeof(cid));
    memcpy(cid, "SHARKIE", 7);
    memcpy(cid + 10, &mac, 6);
}

void update() {
    bool hasIp = Network::status().hasIp;
    if (hasIp && sock < 0) openSocket();
    else if (!hasIp && sock >= 0) closeSocket();
    if (sock < 0) return;

    for (int i = 0; i < 8; i++) {
        sockaddr_in from;
        socklen_t fromLen = sizeof(from);
        int len = recvfrom(sock, packet, sizeof(packet), MSG_DONTWAIT, (sockaddr*)&from, &fromLen);
        if (len <= 0) break;
        handlePacket(len, IPAddress(from.sin_addr.s_addr));
    }
    uint32_t now = millis();
    for (auto& u : universes) netUniverseUpdateFps(u, now);
}

void listen(uint16_t universe) {
    if (join(universe) || sock < 0 || nGroups < 2) return;
    // Gruppen voll: das älteste normale Universe verlassen (Platz 0 = Discovery bleibt)
    ip_mreq mreq;
    mreq.imr_multiaddr = multicastAddr(groups[1]);
    mreq.imr_interface = ethInterface();
    setsockopt(sock, IPPROTO_IP, IP_DROP_MEMBERSHIP, &mreq, sizeof(mreq));
    memmove(groups + 1, groups + 2, (nGroups - 2) * sizeof(groups[0]));
    nGroups--;
    join(universe);
}

uint8_t universeCount() {
    uint8_t c = 0;
    for (auto& u : universes) if (u.used) c++;
    return c;
}

const NetUniverse& universe(uint8_t index) {
    for (auto& u : universes) {
        if (!u.used) continue;
        if (index == 0) return u;
        index--;
    }
    return universes[0];
}

const NetUniverse* findUniverse(uint16_t universe) {
    for (auto& u : universes) if (u.used && u.address == universe) return &u;
    return nullptr;
}

void sendDmx(uint16_t universe, const uint8_t* data, uint16_t length) {
    buildAndSend(universe, data, length, 0x00);
}

void terminate(uint16_t universe) {
    static const uint8_t zeros[513] = {0};
    for (int i = 0; i < 3; i++) buildAndSend(universe, zeros, 512, 0x40);
}

uint32_t sentPackets() { return txPackets; }
uint16_t discoveredCount() { return nDiscovered; }
uint16_t discovered(uint16_t index) { return index < nDiscovered ? discoveredList[index] : 0; }

}  // namespace Sacn
