#include "Updater.h"
#include <WiFi.h>
#include <esp_http_client.h>
#include <esp_ota_ops.h>
#include <esp_netif.h>
#include <esp_netif_net_stack.h>
#include <lwip/netif.h>
#include <lwip/dns.h>
#include <lwip/tcpip.h>
#include "config.h"
#include "Settings.h"
#include "Signature.h"
#include "Power.h"
#include "WebUi.h"
#include "Router.h"
#include "net/Network.h"

// Zertifikatspaket des Frameworks (die gleichnamige Header-Datei von
// WiFiClientSecure verdeckt die Original-Deklaration)
extern "C" esp_err_t esp_crt_bundle_attach(void* conf);

// Arduino-Core: Rollback-Bestätigung selbst übernehmen (siehe markValidIfHealthy)
extern "C" bool verifyRollbackLater() { return true; }

namespace Updater {
namespace {

const char* VERSION_URL = SHARKIE_RELEASE_URL "/version.txt";
const char* FIRMWARE_URL = SHARKIE_RELEASE_URL "/firmware.bin";
const char* SIGNATURE_URL = SHARKIE_RELEASE_URL "/firmware.sig";
const uint32_t FIRST_CHECK_MS = 30UL * 1000;
const uint32_t CHECK_INTERVAL_MS = 12UL * 3600 * 1000;
const uint32_t WIFI_TIMEOUT_MS = 15000;
const uint32_t HEALTHY_AFTER_MS = 20000;

Status st;
portMUX_TYPE lock = portMUX_INITIALIZER_UNLOCKED;
volatile bool running = false;
uint32_t nextCheckMs = FIRST_CHECK_MS;
bool markedValid = false;
bool wifiStartedByUs = false;

void setState(State s, const char* msg = "", int progress = -1) {
    portENTER_CRITICAL(&lock);
    st.state = s;
    strncpy(st.message, msg, sizeof(st.message) - 1);
    st.message[sizeof(st.message) - 1] = 0;
    if (progress >= 0) st.progress = progress;
    portEXIT_CRITICAL(&lock);
}

uint32_t parseVersion(const char* v) { return Signature::versionNumber(v); }

esp_http_client_config_t httpConfig(const char* url) {
    esp_http_client_config_t cfg = {};
    cfg.url = url;
    cfg.timeout_ms = 10000;
    cfg.buffer_size = 4096;        // GitHub schickt lange Header
    cfg.buffer_size_tx = 2048;     // und sehr lange Weiterleitungs-URLs
    cfg.crt_bundle_attach = esp_crt_bundle_attach;
    cfg.user_agent = "Sharkie-Updater";
    cfg.keep_alive_enable = false;
    return cfg;
}

// Kleine Textdatei laden. Liefert HTTP-Status (200, 404 ...) oder -1,
// wenn der Server nicht erreichbar ist.
// Grund, warum die letzte Verbindung nicht zustande kam (für die Anzeige)
char netError[48] = "";
bool routeSwitched = false;   // true, solange die Route aufs WLAN umgestellt ist

// Fehler genauer bestimmen: Name nicht auflösbar, zu wenig Speicher oder Verbindung/TLS
void diagnose(esp_err_t err, int sockErrno) {
    IPAddress ip;
    uint32_t heap = ESP.getFreeHeap();
    bool dnsOk = WiFi.hostByName("github.com", ip) == 1;
    Serial.printf("[UPD] Verbindung fehlgeschlagen: %s, errno %d, DNS %s, freier RAM %u\n",
                  esp_err_to_name(err), sockErrno, dnsOk ? ip.toString().c_str() : "FEHLER", heap);
    const char* via = routeSwitched ? "WLAN: " : "";
    if (!dnsOk) {
        snprintf(netError, sizeof(netError), "%sDNS-Fehler github.com", via);
    } else if (heap < 45000) {
        snprintf(netError, sizeof(netError), "%szu wenig RAM (%u KB)", via, heap / 1024);
    } else if (err == ESP_ERR_HTTP_CONNECT) {
        snprintf(netError, sizeof(netError), "%sGitHub nicht erreichbar (%d)", via, sockErrno);
    } else {
        snprintf(netError, sizeof(netError), "%sFehler %s", via, esp_err_to_name(err));
    }
}

// URL öffnen und Weiterleitungen folgen. Bei Status 200 steht der Client am
// Anfang der Daten, sonst ist er schon geschlossen (Rückgabe nullptr).
// status: HTTP-Status oder -1, wenn der Server nicht erreichbar ist.
esp_http_client_handle_t openUrl(const char* url, int timeoutMs, int& status, int64_t& length) {
    status = -1;
    length = -1;
    esp_http_client_config_t cfg = httpConfig(url);
    cfg.timeout_ms = timeoutMs;
    esp_http_client_handle_t c = esp_http_client_init(&cfg);
    if (!c) { diagnose(ESP_ERR_NO_MEM, 0); return nullptr; }
    for (int hop = 0; hop < 5; hop++) {
        esp_err_t err = esp_http_client_open(c, 0);
        if (err != ESP_OK) {
            diagnose(err, esp_http_client_get_errno(c));
            status = -1;
            break;
        }
        length = esp_http_client_fetch_headers(c);
        status = esp_http_client_get_status_code(c);
        if (status >= 300 && status < 400) {
            esp_http_client_set_redirection(c);
            esp_http_client_close(c);
            continue;
        }
        if (status == 200) return c;
        break;
    }
    esp_http_client_close(c);
    esp_http_client_cleanup(c);
    return nullptr;
}

void closeUrl(esp_http_client_handle_t c) {
    esp_http_client_close(c);
    esp_http_client_cleanup(c);
}

// Kleine Textdatei laden. Liefert HTTP-Status (200, 404 ...) oder -1,
// wenn der Server nicht erreichbar ist.
int fetchText(const char* url, char* out, size_t outSize, bool firstLineOnly) {
    out[0] = 0;
    int status;
    int64_t length;
    esp_http_client_handle_t c = openUrl(url, 10000, status, length);
    if (!c) return status;
    int total = 0, n;
    while (total < (int)outSize - 1 &&
           (n = esp_http_client_read(c, out + total, outSize - 1 - total)) > 0) total += n;
    out[total] = 0;
    if (firstLineOnly) {
        for (char* p = out; *p; p++) if (*p == '\r' || *p == '\n' || *p == ' ') { *p = 0; break; }
    }
    closeUrl(c);
    return status;
}

int fetchVersion(char* out, size_t outSize) { return fetchText(VERSION_URL, out, outSize, true); }

// ---- Weg ins Internet über WLAN erzwingen ----
// Ist das Netzwerkkabel gesteckt, bleibt sonst oft Ethernet die Standardroute
// (und dessen DNS-Server). Dann gehen die WLAN-Versuche ins Kabelnetz statt ins WLAN.
struct netif* savedDefault = nullptr;
ip_addr_t savedDns[3];

void setDefaultCb(void* n) { netif_set_default((struct netif*)n); }

void setDns(uint8_t i, const IPAddress& a) {
    ip_addr_t d;
    IP_ADDR4(&d, a[0], a[1], a[2], a[3]);
    dns_setserver(i, &d);
}

void useWifiRoute() {
    esp_netif_t* sta = esp_netif_get_handle_from_ifkey("WIFI_STA_DEF");
    struct netif* n = sta ? (struct netif*)esp_netif_get_netif_impl(sta) : nullptr;
    if (!n) return;
    if (!routeSwitched) {
        savedDefault = netif_default;
        for (uint8_t i = 0; i < 3; i++) savedDns[i] = *dns_getserver(i);
        routeSwitched = true;
    }
    tcpip_callback(setDefaultCb, n);
    // DNS-Server sind global: der Router im WLAN zuerst, dann der WLAN-DNS
    // (falls er nicht der vom Kabel ist), zuletzt 1.1.1.1 als Reserve
    IPAddress gw = WiFi.gatewayIP();
    IPAddress wdns = WiFi.dnsIP();
    IPAddress ethDns = Network::status().dns;
    setDns(0, gw);
    setDns(1, ((uint32_t)wdns != 0 && wdns != ethDns && wdns != gw) ? wdns : IPAddress(1, 1, 1, 1));
    setDns(2, IPAddress(1, 1, 1, 1));
    delay(50);                  // tcpip-Task hat die Route übernommen
    Serial.printf("[UPD] Route ueber WLAN: IP %s, Gateway %s\n",
                  WiFi.localIP().toString().c_str(), gw.toString().c_str());
}

void restoreRoute() {
    if (!routeSwitched) return;
    if (savedDefault) tcpip_callback(setDefaultCb, savedDefault);
    for (uint8_t i = 0; i < 3; i++) dns_setserver(i, &savedDns[i]);
    routeSwitched = false;
    delay(50);
}

bool connectWifi() {
    if (!Settings::hasWifi()) return false;
    if (WiFi.status() != WL_CONNECTED) {
        WiFi.mode(WebUi::setupActive() ? WIFI_AP_STA : WIFI_STA);
        WiFi.begin(Settings::wifiSsid().c_str(), Settings::wifiPassword().c_str());
        wifiStartedByUs = true;
        uint32_t start = millis();
        while (WiFi.status() != WL_CONNECTED && millis() - start < WIFI_TIMEOUT_MS) delay(200);
        if (WiFi.status() != WL_CONNECTED) {
            snprintf(netError, sizeof(netError), "WLAN: keine Verbindung zu %s",
                     Settings::wifiSsid().substring(0, 20).c_str());
            return false;
        }
    }
    useWifiRoute();
    netError[0] = 0;   // Fehler vom Kabel-Versuch nicht mehr anzeigen
    return true;
}

void disconnectWifi() {
    restoreRoute();
    if (!wifiStartedByUs) return;
    WiFi.disconnect(true);
    WiFi.mode(WebUi::setupActive() ? WIFI_AP : WIFI_OFF);
    wifiStartedByUs = false;
}

void checkTask(void*) {
    setState(State::Checking, "suche ...");
    netError[0] = 0;
    char latest[16] = "";
    bool viaWifi = false;
    int status = Network::status().hasIp ? fetchVersion(latest, sizeof(latest)) : -1;
    if (status < 0 && connectWifi()) {
        viaWifi = true;
        status = fetchVersion(latest, sizeof(latest));
    }
    disconnectWifi();

    portENTER_CRITICAL(&lock);
    st.viaWifi = viaWifi;
    strncpy(st.latest, status == 200 ? latest : "", sizeof(st.latest) - 1);
    portEXIT_CRITICAL(&lock);

    if (status < 0) {
        setState(State::Offline, netError[0] ? netError
                               : Settings::hasWifi() ? "kein Internet (LAN + WLAN)" : "kein Internet");
    } else if (status != 200 || !latest[0]) {
        setState(State::NoRelease, status == 404 ? "kein Release (Repo privat?)" : "Server-Fehler");
    } else if (parseVersion(latest) > parseVersion(SHARKIE_VERSION)) {
        char msg[48];
        snprintf(msg, sizeof(msg), "Version %s verfuegbar", latest);
        setState(State::Available, msg);
    } else {
        setState(State::UpToDate, "aktuell");
    }
    running = false;
    vTaskDelete(nullptr);
}

void failInstall(const char* msg) {
    disconnectWifi();
    setState(State::Failed, msg);
    running = false;
    vTaskDelete(nullptr);
}

void installTask(void*) {
    setState(State::Installing, "lade Signatur ...", 0);
    netError[0] = 0;
    if (!Signature::keyConfigured()) { failInstall("kein Signaturschluessel eingebaut"); return; }

    // 1. Signatur holen – zuerst übers aktuelle Netz, sonst übers WLAN
    static char sigText[512];
    int status = Network::status().hasIp ? fetchText(SIGNATURE_URL, sigText, sizeof(sigText), false) : -1;
    if (status < 0 && connectWifi()) status = fetchText(SIGNATURE_URL, sigText, sizeof(sigText), false);
    if (status < 0) { failInstall(netError[0] ? netError : "kein Internet"); return; }
    Signature::Sig sig;
    if (status != 200 || !Signature::parse(sigText, sig)) { failInstall("Release ohne gueltige Signatur"); return; }
    if (parseVersion(sig.version) <= parseVersion(SHARKIE_VERSION)) {
        failInstall("signierte Version ist nicht neuer");
        return;
    }

    // 2. Firmware laden: gleichzeitig in den freien Platz schreiben und hashen
    setState(State::Installing, "lade Firmware ...", 0);
    const esp_partition_t* part = esp_ota_get_next_update_partition(nullptr);
    int64_t size;
    esp_http_client_handle_t c = openUrl(FIRMWARE_URL, 20000, status, size);
    if (!c) {
        char msg[48];
        if (status < 0) snprintf(msg, sizeof(msg), "%s", netError[0] ? netError : "Download fehlgeschlagen");
        else snprintf(msg, sizeof(msg), "Download: HTTP %d", status);
        failInstall(msg);
        return;
    }
    esp_ota_handle_t ota = 0;
    esp_err_t err = part ? esp_ota_begin(part, OTA_SIZE_UNKNOWN, &ota) : ESP_ERR_NOT_FOUND;
    if (err != ESP_OK) {
        closeUrl(c);
        char msg[48];
        snprintf(msg, sizeof(msg), "Flash: %s", esp_err_to_name(err));
        failInstall(msg);
        return;
    }
    Signature::Hasher hasher;
    hasher.begin();
    static uint8_t buf[4096];
    size_t total = 0;
    int n = 0;
    while ((n = esp_http_client_read(c, (char*)buf, sizeof(buf))) > 0) {
        if (esp_ota_write(ota, buf, n) != ESP_OK) { n = -2; break; }
        hasher.update(buf, n);
        total += n;
        setState(State::Installing, "lade Firmware ...", size > 0 ? (int)(total * 100 / size) : 0);
    }
    closeUrl(c);   // Verbindung zu, bevor geprüft wird: das gibt RAM frei
    if (n < 0 || total == 0 || (size > 0 && (int64_t)total != size)) {
        esp_ota_abort(ota);
        failInstall(n == -2 ? "Flash schreiben fehlgeschlagen" : "Download abgebrochen");
        return;
    }
    Serial.printf("[UPD] %u Bytes geladen, freier RAM %u\n", (unsigned)total, ESP.getFreeHeap());

    // 3. Signatur prüfen, BEVOR auf die neue Firmware umgeschaltet wird:
    //    erst über die geladenen Daten, dann noch einmal über den Flash-Inhalt
    setState(State::Installing, "pruefe Signatur ...", 100);
    String sigError;
    bool ok = hasher.verify(sig, sigError);
    if (ok && !Signature::verifyPartition(part, total, sig, sigError)) {
        ok = false;
        sigError = "Flash-Pruefung: " + sigError;
    }
    if (!ok) {
        esp_ota_abort(ota);
        Serial.printf("[UPD] %s – Update verworfen\n", sigError.c_str());
        failInstall(sigError.c_str());
        return;
    }

    // 4. Image prüfen lassen und umschalten
    err = esp_ota_end(ota);
    if (err == ESP_OK) err = esp_ota_set_boot_partition(part);
    disconnectWifi();
    if (err != ESP_OK) {
        char msg[48];
        snprintf(msg, sizeof(msg), "Fehler: %s", esp_err_to_name(err));
        setState(State::Failed, msg);
        running = false;
        vTaskDelete(nullptr);
        return;
    }
    setState(State::Done, "fertig, Neustart ...", 100);
    delay(2000);
    esp_restart();
}

bool startTask(TaskFunction_t fn, const char* name) {
    if (running) return false;
    running = true;
    // TLS braucht viel Stack; eigener Task, damit DMX und Anzeige weiterlaufen
    if (xTaskCreatePinnedToCore(fn, name, 12288, nullptr, 1, nullptr, 0) != pdPASS) {
        running = false;
        return false;
    }
    return true;
}

// Neue Firmware erst bestätigen, wenn sie eine Weile stabil läuft.
// Stürzt sie vorher ab, startet der Bootloader wieder die alte Version.
void markValidIfHealthy() {
    if (markedValid || millis() < HEALTHY_AFTER_MS) return;
    markedValid = true;
    const esp_partition_t* running = esp_ota_get_running_partition();
    esp_ota_img_states_t state;
    if (esp_ota_get_state_partition(running, &state) == ESP_OK && state == ESP_OTA_IMG_PENDING_VERIFY) {
        esp_ota_mark_app_valid_cancel_rollback();
        Serial.println("[UPD] neue Firmware bestaetigt");
    }
}
}  // namespace

void begin() {}

void update() {
    markValidIfHealthy();
    uint32_t now = millis();
    if (now < nextCheckMs || running) return;
    nextCheckMs = now + CHECK_INTERVAL_MS;
    // automatisch nur, wenn ein Weg ins Netz denkbar ist und nichts gesendet wird
    bool reachable = Network::status().hasIp || Settings::hasWifi();
    if (reachable && Router::route() == Router::Route::Off) check();
}

void check() { startTask(checkTask, "upd-check"); }

bool install() {
    if (status().state != State::Available) return false;
    if (Router::route() != Router::Route::Off) {
        setState(State::Available, "erst Senden/Bridge stoppen");
        return false;
    }
    if (!Power::external() && Power::batteryPresent() && Power::batteryPercent() < 20) {
        setState(State::Available, "Akku zu leer, bitte laden");
        return false;
    }
    return startTask(installTask, "upd-install");
}

bool busy() { return running; }

Status status() {
    portENTER_CRITICAL(&lock);
    Status copy = st;
    portEXIT_CRITICAL(&lock);
    return copy;
}

const char* stateText(State s) {
    switch (s) {
        case State::Checking:   return "suche";
        case State::UpToDate:   return "aktuell";
        case State::Available:  return "Update da";
        case State::NoRelease:  return "kein Release";
        case State::Offline:    return "offline";
        case State::Installing: return "installiere";
        case State::Done:       return "fertig";
        case State::Failed:     return "Fehler";
        default:                return "-";
    }
}

}  // namespace Updater
