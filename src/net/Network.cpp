#include "Network.h"
#include <ETH.h>
#include <WiFi.h>
#include <WiFiUdp.h>
#include <esp_netif.h>
#include <esp_netif_net_stack.h>
#include <esp_random.h>
#include <lwip/etharp.h>
#include <lwip/tcpip.h>
#include "pins.h"
#include "config.h"
#include "Lldp.h"
#include "sys/Settings.h"

// Adressvergabe:
//  - feste IP aus den Settings, falls eingeschaltet
//  - sonst DHCP; kommt nach APIPA_DELAY_MS kein Lease, nimmt Sharkie wie
//    Windows/macOS selbst eine 169.254.x.y (APIPA, RFC 3927) und prüft per
//    ARP, dass sie frei ist. Im Hintergrund wird alle DISCOVER_EVERY_MS ein
//    DHCP-DISCOVER gesendet; antwortet ein Server, wechselt Sharkie zurück auf
//    DHCP. lwIP hat kein eingebautes AutoIP, darum wird das hier gemacht.

namespace {
const uint32_t APIPA_DELAY_MS = 10000;
const uint32_t ARP_WAIT_MS = 700;
const uint8_t  APIPA_TRIES = 8;
const uint32_t DISCOVER_EVERY_MS = 30000;
const uint32_t OFFER_WAIT_MS = 4000;

NetStatus s;
StaticIpConfig cfg;
uint32_t linkUpMs = 0;
volatile bool restartDhcp = false;
bool apipaActive = false;

// ARP-Prüfung der APIPA-Kandidaten
enum class Arp : uint8_t { Idle, Probing, Checking };
Arp arp = Arp::Idle;
uint8_t apipaTry = 0;
uint32_t arpMs = 0;
IPAddress candidate;
ip4_addr_t probeAddr;
volatile bool checkDone = false;
volatile bool conflict = false;

// DHCP-Suche während APIPA
WiFiUDP dhcpUdp;
bool dhcpOpen = false;
uint32_t discoverMs = 0;
uint32_t xid = 0;

void refreshIp() {
    s.ip = ETH.localIP();
    s.subnet = ETH.subnetMask();
    s.gateway = ETH.gatewayIP();
    s.dns = ETH.dnsIP();
}

struct netif* ethNetif() {
    esp_netif_t* e = esp_netif_get_handle_from_ifkey("ETH_DEF");
    return e ? (struct netif*)esp_netif_get_netif_impl(e) : nullptr;
}

// läuft im lwIP-Thread: ARP-Anfrage "wer hat diese Adresse?"
void probeCb(void*) {
    struct netif* n = ethNetif();
    if (n) etharp_query(n, &probeAddr, nullptr);
}

void checkCb(void*) {
    struct eth_addr* mac;
    const ip4_addr_t* ip;
    struct netif* n = ethNetif();
    conflict = n && etharp_find_addr(n, &probeAddr, &mac, &ip) >= 0;
    checkDone = true;
}

IPAddress pickApipa(uint8_t attempt) {
    uint8_t mac[6];
    ETH.macAddress(mac);
    // erster Versuch aus der MAC: Sharkie bekommt meist wieder dieselbe Adresse
    uint16_t h = attempt == 0 ? (uint16_t)((mac[4] << 8) | mac[5]) : (uint16_t)esp_random();
    uint8_t third = 1 + (h >> 8) % 254;          // 169.254.1.0 - 169.254.254.255
    uint8_t fourth = h & 0xFF;
    if (fourth == 0) fourth = 1;
    if (fourth == 255) fourth = 254;
    return IPAddress(169, 254, third, fourth);
}

void closeDhcpProbe() {
    if (dhcpOpen) dhcpUdp.stop();
    dhcpOpen = false;
}

void sendDiscover() {
    // Port 68 nur kurz belegen; läuft das WLAN, braucht dessen DHCP den Port
    if (WiFi.getMode() & WIFI_MODE_STA) return;
    if (!dhcpUdp.begin(68)) return;
    dhcpOpen = true;
    uint8_t p[244] = {0};
    xid = esp_random();
    p[0] = 1; p[1] = 1; p[2] = 6;                 // BOOTREQUEST, Ethernet, MAC-Länge
    p[4] = xid >> 24; p[5] = xid >> 16; p[6] = xid >> 8; p[7] = xid;
    p[10] = 0x80;                                 // Broadcast-Flag: Antwort an alle
    ETH.macAddress(&p[28]);
    p[236] = 99; p[237] = 130; p[238] = 83; p[239] = 99;   // Magic Cookie
    uint8_t opts[] = {53, 1, 1, 255};             // DHCPDISCOVER
    dhcpUdp.beginPacket(IPAddress(255, 255, 255, 255), 67);
    dhcpUdp.write(p, 240);
    dhcpUdp.write(opts, sizeof(opts));
    dhcpUdp.endPacket();
}

bool offerReceived() {
    int len = dhcpUdp.parsePacket();
    if (len < 240) {
        if (len > 0) dhcpUdp.flush();
        return false;
    }
    uint8_t h[8];
    dhcpUdp.read(h, sizeof(h));
    dhcpUdp.flush();
    uint32_t rx = ((uint32_t)h[4] << 24) | ((uint32_t)h[5] << 16) | ((uint32_t)h[6] << 8) | h[7];
    return h[0] == 2 && rx == xid;               // BOOTREPLY auf unsere Anfrage
}

void startDhcp() {
    closeDhcpProbe();
    apipaActive = false;
    arp = Arp::Idle;
    s.hasIp = false;
    s.mode = AddrMode::Dhcp;
    linkUpMs = millis();
    ETH.config(IPAddress(0, 0, 0, 0), IPAddress(0, 0, 0, 0), IPAddress(0, 0, 0, 0));
    Serial.println("[NET] DHCP gestartet");
}

void startApipa(const IPAddress& ip) {
    apipaActive = true;
    ETH.config(ip, IPAddress(0, 0, 0, 0), IPAddress(255, 255, 0, 0));
    s.mode = AddrMode::Apipa;
    s.hasIp = true;
    refreshIp();
    discoverMs = millis() - DISCOVER_EVERY_MS + 5000;   // erste DHCP-Suche nach 5 s
    Serial.printf("[NET] Kein DHCP, APIPA: %s\n", ip.toString().c_str());
}

void runApipa(uint32_t now) {
    switch (arp) {
        case Arp::Idle:
            candidate = pickApipa(apipaTry);
            probeAddr.addr = (uint32_t)candidate;
            checkDone = false;
            tcpip_callback(probeCb, nullptr);
            arpMs = now;
            arp = Arp::Probing;
            break;
        case Arp::Probing:
            if (now - arpMs < ARP_WAIT_MS) break;
            tcpip_callback(checkCb, nullptr);
            arp = Arp::Checking;
            break;
        case Arp::Checking:
            if (!checkDone) break;
            arp = Arp::Idle;
            if (conflict && ++apipaTry < APIPA_TRIES) {
                Serial.printf("[NET] APIPA %s belegt\n", candidate.toString().c_str());
                break;
            }
            apipaTry = 0;
            startApipa(candidate);
            break;
    }
}

void onEvent(arduino_event_id_t event, arduino_event_info_t info) {
    switch (event) {
        case ARDUINO_EVENT_ETH_START:
            ETH.setHostname(SHARKIE_HOSTNAME);
            s.mac = ETH.macAddress();
            break;
        case ARDUINO_EVENT_ETH_CONNECTED:
            s.linkUp = true;
            s.speedMbps = ETH.linkSpeed();
            s.fullDuplex = ETH.fullDuplex();
            s.linkChanges++;
            linkUpMs = millis();
            if (apipaActive) restartDhcp = true;   // neues Netz: erst wieder DHCP versuchen
            Lldp::attach(info.eth_connected);
            Serial.printf("[NET] Link up: %u Mbit/s, %s\n", s.speedMbps,
                          s.fullDuplex ? "Full Duplex" : "Half Duplex");
            break;
        case ARDUINO_EVENT_ETH_GOT_IP:
            if (cfg.enabled || apipaActive) break;   // eigene Adresse, kein DHCP-Lease
            s.hasIp = true;
            s.mode = AddrMode::Dhcp;
            refreshIp();
            Serial.printf("[NET] DHCP: IP %s  GW %s  DNS %s\n",
                          s.ip.toString().c_str(), s.gateway.toString().c_str(),
                          s.dns.toString().c_str());
            break;
        case ARDUINO_EVENT_ETH_DISCONNECTED:
            s.linkUp = false;
            s.hasIp = false;
            s.speedMbps = 0;
            s.linkChanges++;
            Lldp::clear();
            Serial.println("[NET] Link down");
            break;
        case ARDUINO_EVENT_ETH_STOP:
            s.linkUp = false;
            s.hasIp = false;
            break;
        default:
            break;
    }
}

void applyStatic() {
    closeDhcpProbe();
    apipaActive = false;
    arp = Arp::Idle;
    IPAddress dns = (uint32_t)cfg.dns ? cfg.dns : cfg.gateway;
    ETH.config(cfg.ip, cfg.gateway, cfg.mask, dns);
    s.mode = AddrMode::Static;
    s.hasIp = s.linkUp;
    refreshIp();
    Serial.printf("[NET] Feste IP %s / %s\n", cfg.ip.toString().c_str(), cfg.mask.toString().c_str());
}
}  // namespace

namespace Network {

void begin() {
    cfg = Settings::staticIp();
    WiFi.onEvent(onEvent);
    // ESP32-POE-ISO: LAN8720, Takt wird vom ESP32 auf GPIO17 erzeugt
    ETH.begin(ETH_PHY_ADDRESS, PIN_ETH_POWER, PIN_ETH_MDC, PIN_ETH_MDIO,
              ETH_PHY_LAN8720, ETH_CLOCK_GPIO17_OUT);
    if (cfg.enabled) applyStatic();
}

void applyConfig() {
    cfg = Settings::staticIp();
    if (cfg.enabled) applyStatic();
    else startDhcp();
}

void update() {
    uint32_t now = millis();
    if (cfg.enabled) {                       // feste IP: gültig, sobald Link da ist
        if (s.hasIp != s.linkUp) {
            s.hasIp = s.linkUp;
            if (s.hasIp) refreshIp();
        }
        return;
    }
    if (restartDhcp) {
        restartDhcp = false;
        startDhcp();
    }
    if (!s.linkUp) {
        arp = Arp::Idle;
        closeDhcpProbe();
        return;
    }
    if (!apipaActive) {
        if (s.hasIp) { arp = Arp::Idle; return; }
        if (now - linkUpMs >= APIPA_DELAY_MS) runApipa(now);
        return;
    }
    // APIPA aktiv: im Hintergrund nach einem DHCP-Server fragen
    if (dhcpOpen) {
        if (offerReceived()) {
            Serial.println("[NET] DHCP-Server gefunden");
            startDhcp();
        } else if (now - discoverMs > OFFER_WAIT_MS) {
            closeDhcpProbe();
        }
    } else if (now - discoverMs >= DISCOVER_EVERY_MS) {
        discoverMs = now;
        sendDiscover();
    }
}

const NetStatus& status() { return s; }

IPAddress broadcastAddress() {
    if (!s.hasIp) return IPAddress(255, 255, 255, 255);
    uint32_t ip = (uint32_t)s.ip;
    uint32_t mask = (uint32_t)s.subnet;
    return IPAddress((ip & mask) | ~mask);
}

const char* modeText(AddrMode m) {
    switch (m) {
        case AddrMode::Apipa:  return "APIPA";
        case AddrMode::Static: return "fest";
        default:               return "DHCP";
    }
}

}  // namespace Network
