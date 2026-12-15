#include "Updater.h"
#include <WiFi.h>
#include <esp_http_client.h>
#include <esp_https_ota.h>
#include <esp_ota_ops.h>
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

// Fehler genauer bestimmen: Name nicht auflösbar, zu wenig Speicher oder Verbindung/TLS
void diagnose(esp_err_t err, int sockErrno) {
    IPAddress ip;
    uint32_t heap = ESP.getFreeHeap();
    bool dnsOk = WiFi.hostByName("github.com", ip) == 1;
    Serial.printf("[UPD] Verbindung fehlgeschlagen: %s, errno %d, DNS %s, freier RAM %u\n",
                  esp_err_to_name(err), sockErrno, dnsOk ? ip.toString().c_str() : "FEHLER", heap);
    if (!dnsOk) {
        snprintf(netError, sizeof(netError), "DNS-Fehler: github.com unbekannt");
    } else if (heap < 45000) {
        snprintf(netError, sizeof(netError), "zu wenig RAM (%u KB)", heap / 1024);
    } else if (err == ESP_ERR_HTTP_CONNECT) {
        snprintf(netError, sizeof(netError), "GitHub nicht erreichbar (errno %d)", sockErrno);
    } else {
        snprintf(netError, sizeof(netError), "Fehler %s", esp_err_to_name(err));
    }
}

int fetchText(const char* url, char* out, size_t outSize, bool firstLineOnly) {
    out[0] = 0;
    esp_http_client_config_t cfg = httpConfig(url);
    esp_http_client_handle_t c = esp_http_client_init(&cfg);
    if (!c) { diagnose(ESP_ERR_NO_MEM, 0); return -1; }
    int status = -1;
    for (int hop = 0; hop < 5; hop++) {          // Weiterleitungen selbst folgen
        esp_err_t err = esp_http_client_open(c, 0);
        if (err != ESP_OK) {
            diagnose(err, esp_http_client_get_errno(c));
            status = -1;
            break;
        }
        esp_http_client_fetch_headers(c);
        status = esp_http_client_get_status_code(c);
        if (status >= 300 && status < 400) {
            esp_http_client_set_redirection(c);
            esp_http_client_close(c);
            continue;
        }
        if (status == 200) {
            int total = 0, n;
            while (total < (int)outSize - 1 &&
                   (n = esp_http_client_read(c, out + total, outSize - 1 - total)) > 0) total += n;
            out[total] = 0;
            if (firstLineOnly) {
                for (char* p = out; *p; p++) if (*p == '\r' || *p == '\n' || *p == ' ') { *p = 0; break; }
            }
        }
        break;
    }
    esp_http_client_close(c);
    esp_http_client_cleanup(c);
    return status;
}

int fetchVersion(char* out, size_t outSize) { return fetchText(VERSION_URL, out, outSize, true); }

bool connectWifi() {
    if (!Settings::hasWifi()) return false;
    if (WiFi.status() == WL_CONNECTED) return true;
    WiFi.mode(WebUi::setupActive() ? WIFI_AP_STA : WIFI_STA);
    WiFi.begin(Settings::wifiSsid().c_str(), Settings::wifiPassword().c_str());
    wifiStartedByUs = true;
    uint32_t start = millis();
    while (WiFi.status() != WL_CONNECTED && millis() - start < WIFI_TIMEOUT_MS) delay(200);
    return WiFi.status() == WL_CONNECTED;
}

void disconnectWifi() {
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

    // 2. Firmware in den freien Platz schreiben
    setState(State::Installing, "lade Firmware ...", 0);
    esp_http_client_config_t http = httpConfig(FIRMWARE_URL);
    http.timeout_ms = 20000;
    esp_https_ota_config_t ota = {};
    ota.http_config = &http;
    esp_https_ota_handle_t h = nullptr;
    esp_err_t err = esp_https_ota_begin(&ota, &h);
    if (err != ESP_OK) {
        char msg[48];
        snprintf(msg, sizeof(msg), "Download: %s", esp_err_to_name(err));
        failInstall(msg);
        return;
    }
    int size = esp_https_ota_get_image_size(h);
    while ((err = esp_https_ota_perform(h)) == ESP_ERR_HTTPS_OTA_IN_PROGRESS) {
        int read = esp_https_ota_get_image_len_read(h);
        setState(State::Installing, "lade Firmware ...", size > 0 ? read * 100 / size : 0);
    }
    if (err != ESP_OK || !esp_https_ota_is_complete_data_received(h)) {
        esp_https_ota_abort(h);
        failInstall("Download abgebrochen");
        return;
    }

    // 3. Signatur prüfen, BEVOR auf die neue Firmware umgeschaltet wird
    setState(State::Installing, "pruefe Signatur ...", 100);
    String sigError;
    size_t length = esp_https_ota_get_image_len_read(h);
    if (!Signature::verifyPartition(esp_ota_get_next_update_partition(nullptr), length, sig, sigError)) {
        esp_https_ota_abort(h);
        Serial.printf("[UPD] %s – Update verworfen\n", sigError.c_str());
        failInstall(sigError.c_str());
        return;
    }

    // 4. Image prüfen lassen und umschalten
    err = esp_https_ota_finish(h);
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
