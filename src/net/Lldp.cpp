#include "Lldp.h"
#include <esp_eth.h>
#include <esp_netif.h>
#include <freertos/FreeRTOS.h>
#include "config.h"

namespace Lldp {
namespace {

Neighbor current;
portMUX_TYPE lock = portMUX_INITIALIZER_UNLOCKED;
esp_netif_t* netif = nullptr;
bool attached = false;

const uint8_t LLDP_MAC[6] = {0x01, 0x80, 0xC2, 0x00, 0x00, 0x0E};
const uint8_t CDP_MAC[6]  = {0x01, 0x00, 0x0C, 0xCC, 0xCC, 0xCC};

// Bytes als druckbaren Text in ein festes Feld kopieren
void copyText(char* dst, size_t dstSize, const uint8_t* src, size_t len) {
    size_t n = len < dstSize - 1 ? len : dstSize - 1;
    for (size_t i = 0; i < n; i++) {
        char c = (char)src[i];
        dst[i] = (c >= 0x20 && c < 0x7F) ? c : ' ';
    }
    dst[n] = 0;
}

void copyMac(char* dst, size_t dstSize, const uint8_t* m) {
    snprintf(dst, dstSize, "%02X:%02X:%02X:%02X:%02X:%02X", m[0], m[1], m[2], m[3], m[4], m[5]);
}

uint16_t be16(const uint8_t* p) { return (p[0] << 8) | p[1]; }

// ---------- LLDP (IEEE 802.1AB) ----------
void parseLldp(const uint8_t* p, size_t len, Neighbor& n) {
    n.isCdp = false;
    size_t i = 0;
    while (i + 2 <= len) {
        uint8_t type = p[i] >> 1;
        uint16_t tlen = ((p[i] & 1) << 8) | p[i + 1];
        const uint8_t* v = p + i + 2;
        i += 2;
        if (i + tlen > len) break;
        i += tlen;
        switch (type) {
            case 0:  // End of LLDPDU
                return;
            case 1:  // Chassis ID – nur verwenden, wenn kein System Name kommt
                if (tlen > 1 && n.systemName[0] == 0) {
                    if (v[0] == 4 && tlen == 7) copyMac(n.systemName, sizeof(n.systemName), v + 1);
                    else copyText(n.systemName, sizeof(n.systemName), v + 1, tlen - 1);
                }
                break;
            case 2:  // Port ID
                if (tlen > 1) {
                    if (v[0] == 3 && tlen == 7) copyMac(n.portId, sizeof(n.portId), v + 1);
                    else copyText(n.portId, sizeof(n.portId), v + 1, tlen - 1);
                }
                break;
            case 3:  // TTL
                if (tlen >= 2) n.ttl = be16(v);
                break;
            case 4:  // Port Description
                copyText(n.portDesc, sizeof(n.portDesc), v, tlen);
                break;
            case 5:  // System Name
                copyText(n.systemName, sizeof(n.systemName), v, tlen);
                break;
            case 6:  // System Description
                copyText(n.model, sizeof(n.model), v, tlen);
                break;
            case 8:  // Management Address: Länge, Subtyp, Adresse
                if (tlen >= 6 && v[0] == 5 && v[1] == 1 && !n.hasMgmtIp) {
                    n.mgmtIp = IPAddress(v[2], v[3], v[4], v[5]);
                    n.hasMgmtIp = true;
                }
                break;
            case 127:  // herstellerspezifisch: OUI (3) + Subtyp (1)
                if (tlen < 4) break;
                if (v[0] == 0x00 && v[1] == 0x80 && v[2] == 0xC2) {        // IEEE 802.1
                    if (v[3] == 1 && tlen >= 6) n.vlan = be16(v + 4);       // Port VLAN ID
                    if (v[3] == 3 && tlen >= 7 && n.vlanName[0] == 0) {     // VLAN Name
                        uint8_t nl = v[6];
                        if (7 + nl <= tlen) copyText(n.vlanName, sizeof(n.vlanName), v + 7, nl);
                    }
                } else if (v[0] == 0x00 && v[1] == 0x12 && v[2] == 0x0F) { // IEEE 802.3
                    if (v[3] == 2 && tlen >= 7) {                           // Power via MDI
                        n.poeInfo = true;
                        n.poeClass = v[6];
                        if (tlen >= 12) n.poeAllocatedDeciW = be16(v + 10);
                    }
                }
                break;
            default:
                break;
        }
    }
}

// ---------- CDP (Cisco) ----------
void parseCdpAddresses(const uint8_t* v, size_t len, Neighbor& n) {
    if (len < 4 || n.hasMgmtIp) return;
    uint32_t count = ((uint32_t)v[0] << 24) | (v[1] << 16) | (v[2] << 8) | v[3];
    size_t i = 4;
    for (uint32_t a = 0; a < count && i + 2 < len; a++) {
        uint8_t protoLen = v[i + 1];
        size_t pos = i + 2;
        if (pos + protoLen + 2 > len) return;
        bool isIp = protoLen == 1 && v[pos] == 0xCC;
        pos += protoLen;
        uint16_t addrLen = be16(v + pos);
        pos += 2;
        if (pos + addrLen > len) return;
        if (isIp && addrLen == 4) {
            n.mgmtIp = IPAddress(v[pos], v[pos + 1], v[pos + 2], v[pos + 3]);
            n.hasMgmtIp = true;
            return;
        }
        i = pos + addrLen;
    }
}

void parseCdp(const uint8_t* p, size_t len, Neighbor& n) {
    n.isCdp = true;
    if (len < 4) return;
    n.ttl = p[1];
    size_t i = 4;  // Version, TTL, Prüfsumme
    while (i + 4 <= len) {
        uint16_t type = be16(p + i);
        uint16_t tlen = be16(p + i + 2);
        if (tlen < 4 || i + tlen > len) break;
        const uint8_t* v = p + i + 4;
        size_t vlen = tlen - 4;
        switch (type) {
            case 0x0001: copyText(n.systemName, sizeof(n.systemName), v, vlen); break;
            case 0x0002: parseCdpAddresses(v, vlen, n); break;
            case 0x0003: copyText(n.portId, sizeof(n.portId), v, vlen); break;
            case 0x0006: copyText(n.model, sizeof(n.model), v, vlen); break;
            case 0x000A: if (vlen >= 2) n.vlan = be16(v); break;
            case 0x0016: parseCdpAddresses(v, vlen, n); break;
            default: break;
        }
        i += tlen;
    }
}

void store(Neighbor& n) {
    n.valid = true;
    n.lastSeenMs = millis();
    portENTER_CRITICAL(&lock);
    n.frames = current.frames + 1;
    current = n;
    portEXIT_CRITICAL(&lock);
}

// Läuft im Empfangs-Task des Ethernet-Treibers: nur kurz hineinschauen,
// dann jedes Paket unverändert an den IP-Stack weitergeben.
esp_err_t onFrame(esp_eth_handle_t, uint8_t* buf, uint32_t len, void*) {
    if (len > 14) {
        if (memcmp(buf, LLDP_MAC, 6) == 0 && buf[12] == 0x88 && buf[13] == 0xCC) {
            Neighbor n;
            parseLldp(buf + 14, len - 14, n);
            store(n);
        } else if (memcmp(buf, CDP_MAC, 6) == 0 && len > 22 &&
                   buf[14] == 0xAA && buf[15] == 0xAA && buf[16] == 0x03 &&
                   buf[17] == 0x00 && buf[18] == 0x00 && buf[19] == 0x0C &&
                   buf[20] == 0x20 && buf[21] == 0x00) {
            Neighbor n;
            parseCdp(buf + 22, len - 22, n);
            store(n);
        }
    }
    return esp_netif_receive(netif, buf, len, nullptr);
}
}  // namespace

void attach(void* ethHandle) {
    if (attached || !ethHandle) return;
    netif = esp_netif_get_handle_from_ifkey("ETH_DEF");
    if (!netif) {
        Serial.println("[LLDP] Ethernet-Netif nicht gefunden");
        return;
    }
    esp_eth_handle_t h = (esp_eth_handle_t)ethHandle;
    if (esp_eth_update_input_path(h, onFrame, nullptr) == ESP_OK) {
        attached = true;
        Serial.println("[LLDP] lauscht auf LLDP/CDP");
    }
#if LLDP_PROMISCUOUS
    bool on = true;
    esp_eth_ioctl(h, ETH_CMD_S_PROMISCUOUS, &on);
#endif
}

Neighbor neighbor() {
    portENTER_CRITICAL(&lock);
    Neighbor copy = current;
    portEXIT_CRITICAL(&lock);
    return copy;
}

void clear() {
    portENTER_CRITICAL(&lock);
    current = Neighbor{};
    portEXIT_CRITICAL(&lock);
}

}  // namespace Lldp
