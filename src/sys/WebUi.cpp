#include "WebUi.h"
#include <WiFi.h>
#include <WebServer.h>
#include <DNSServer.h>
#include <ArduinoOTA.h>
#include <Update.h>
#include "config.h"
#include "Settings.h"
#include "Signature.h"
#include "Updater.h"
#include "Router.h"
#include "net/Network.h"

namespace WebUi {
namespace {

const uint32_t UNLOCK_MS = 10UL * 60 * 1000;
const uint32_t SETUP_MS = 10UL * 60 * 1000;

WebServer server(80);
DNSServer dns;
bool otaRunning = false;
uint32_t unlockUntil = 0;
uint32_t setupUntil = 0;
bool setupOn = false;
String apSsid, apPass;
bool isUploading = false;
uint8_t progress = 0;
bool uploadOk = false;
String uploadError;
String sigText;                 // Inhalt der hochgeladenen firmware.sig
Signature::Sig uploadSig;
Signature::Hasher uploadHash;
bool uploadSigned = false;

#if SHARKIE_ALLOW_UNSIGNED_LOCAL
const bool ALLOW_UNSIGNED = true;    // Entwickler-Build: lokale Uploads ohne Signatur erlaubt
#else
const bool ALLOW_UNSIGNED = false;
#endif

String esc(const String& s) {
    String o;
    for (char c : s) {
        if (c == '<') o += "&lt;";
        else if (c == '>') o += "&gt;";
        else if (c == '&') o += "&amp;";
        else if (c == '"') o += "&quot;";
        else o += c;
    }
    return o;
}

String page(const String& body) {
    return String(F("<!doctype html><html lang=de><head><meta charset=utf-8>"
             "<meta name=viewport content='width=device-width,initial-scale=1'>"
             "<title>Sharkie</title><style>"
             "body{font-family:system-ui,sans-serif;max-width:520px;margin:0 auto;padding:16px;"
             "background:#111;color:#eee}h1{font-size:1.4em}section{background:#1c1c1c;"
             "border-radius:8px;padding:12px 16px;margin:12px 0}td{padding:2px 12px 2px 0}"
             "input,button{font-size:1em;padding:8px;margin:4px 0;width:100%;box-sizing:border-box}"
             "button{background:#0a6;color:#fff;border:0;border-radius:6px}.warn{color:#fa0}"
             "</style></head><body><h1>Sharkie</h1>")) + body + F("</body></html>");
}

void handleRoot() {
    const NetStatus& n = Network::status();
    Updater::Status u = Updater::status();
    String b = "<section><table>";
    b += "<tr><td>Version</td><td>" SHARKIE_VERSION "</td></tr>";
    b += "<tr><td>IP (LAN)</td><td>" + (n.hasIp ? n.ip.toString() : String("-")) + "</td></tr>";
    b += "<tr><td>Update</td><td>" + esc(u.message[0] ? u.message : Updater::stateText(u.state)) + "</td></tr>";
    b += "<tr><td>WLAN</td><td>" + (Settings::hasWifi() ? esc(Settings::wifiSsid()) : String("nicht eingerichtet")) + "</td></tr>";
    b += "</table></section>";

    if (!unlocked()) {
        b += "<section class=warn>Gesperrt. Am Geraet auf der Seite <b>System</b> "
             "die <b>Web-Freigabe</b> einschalten, dann diese Seite neu laden.</section>";
        server.send(200, "text/html", page(b));
        return;
    }
    b += "<section><b>Update aus dem Internet</b><form method=post action=/check>"
         "<button>Nach Update suchen</button></form>";
    if (u.state == Updater::State::Available) {
        b += "<form method=post action=/install><button>Version " + esc(u.latest) +
             " installieren</button></form>";
    }
    b += "</section>";
    // Signatur-Feld steht zuerst, damit der Browser sie vor der Firmware schickt
    b += "<section><b>Firmware-Datei hochladen</b>"
         "<form method=post action=/upload enctype=multipart/form-data>"
         "Signatur (firmware.sig)<input type=file name=sig accept=.sig>"
         "Firmware (firmware.bin)<input type=file name=fw accept=.bin>"
         "<button>Hochladen und installieren</button></form>";
    if (ALLOW_UNSIGNED) b += "<p class=warn>Entwickler-Build: Upload ohne Signatur erlaubt.</p>";
    b += "</section>";
    b += "<section><b>WLAN fuer Updates</b> (z. B. Handy-Hotspot)"
         "<form method=post action=/wifi>"
         "<input name=ssid placeholder='WLAN-Name' value='" + esc(Settings::wifiSsid()) + "'>"
         "<input name=pass type=password placeholder='Passwort'>"
         "<button>Speichern</button></form>"
         "<form method=post action=/wifi><input type=hidden name=clear value=1>"
         "<button style='background:#733'>WLAN-Daten loeschen</button></form></section>";
    b += "<p>Freigabe noch " + String(unlockRemainingS() / 60) + " min.</p>";
    server.send(200, "text/html", page(b));
}

void redirectHome(const String& note = "") {
    if (note.length()) {
        server.send(200, "text/html", page("<section>" + esc(note) +
                    "</section><p><a href=/ style=color:#6cf>zurueck</a></p>"));
    } else {
        server.sendHeader("Location", "/");
        server.send(303);
    }
}

bool requireUnlock() {
    if (unlocked()) return true;
    server.send(403, "text/html", page("<section class=warn>Gesperrt. Web-Freigabe am Geraet einschalten.</section>"));
    return false;
}

void handleWifi() {
    if (!requireUnlock()) return;
    if (server.hasArg("clear")) {
        Settings::clearWifi();
        redirectHome("WLAN-Daten geloescht.");
        return;
    }
    String ssid = server.arg("ssid");
    ssid.trim();
    if (!ssid.length()) { redirectHome("Bitte einen WLAN-Namen eingeben."); return; }
    Settings::setWifi(ssid, server.arg("pass"));
    if (setupOn) setupUntil = millis() + 5000;   // Einrichtung kurz danach beenden
    redirectHome("Gespeichert. Sharkie nutzt dieses WLAN, wenn per Kabel kein Internet da ist.");
}

void handleCheck() {
    if (!requireUnlock()) return;
    Updater::check();
    redirectHome("Suche laeuft. Seite in ein paar Sekunden neu laden.");
}

void handleInstall() {
    if (!requireUnlock()) return;
    bool ok = Updater::install();
    redirectHome(ok ? "Update wird installiert. Sharkie startet danach neu."
                    : "Nicht moeglich: " + String(Updater::status().message));
}

// Signaturdatei sammeln (klein, kommt vor der Firmware)
void handleSigData(HTTPUpload& up) {
    if (up.status == UPLOAD_FILE_START) sigText = "";
    else if (up.status == UPLOAD_FILE_WRITE && sigText.length() < 1024) sigText.concat((const char*)up.buf, up.currentSize);
}

void handleUploadData() {
    HTTPUpload& up = server.upload();
    if (up.name == "sig") { handleSigData(up); return; }
    if (up.status == UPLOAD_FILE_START) {
        uploadOk = false;
        uploadError = "";
        if (!unlocked()) { uploadError = "gesperrt"; return; }
        if (Router::route() != Router::Route::Off) { uploadError = "erst Senden/Bridge stoppen"; return; }
        uploadSigned = sigText.length() && Signature::parse(sigText.c_str(), uploadSig);
        if (!uploadSigned && !ALLOW_UNSIGNED) {
            uploadError = sigText.length() ? "Signaturdatei ungueltig" : "Signaturdatei fehlt";
            return;
        }
        uploadHash.begin();
        isUploading = true;
        progress = 0;
        if (!Update.begin(UPDATE_SIZE_UNKNOWN)) uploadError = Update.errorString();
    } else if (up.status == UPLOAD_FILE_WRITE) {
        if (uploadError.length() || !isUploading) return;
        uploadHash.update(up.buf, up.currentSize);
        if (Update.write(up.buf, up.currentSize) != up.currentSize) uploadError = Update.errorString();
        progress = (Update.progress() * 100) / 0x1E0000;   // grob, Größe ist unbekannt
    } else if (up.status == UPLOAD_FILE_END) {
        if (!isUploading) return;
        String sigError;
        if (!uploadError.length() && uploadSigned && !uploadHash.verify(uploadSig, sigError)) {
            uploadError = sigError;           // Signatur passt nicht: nicht umschalten
        }
        if (uploadError.length()) {
            Update.abort();
        } else if (Update.end(true)) {        // prüft das Image und schaltet um
            uploadOk = true;
        } else {
            uploadError = Update.errorString();
        }
        isUploading = false;
        sigText = "";
    } else if (up.status == UPLOAD_FILE_ABORTED) {
        Update.abort();
        uploadError = "abgebrochen";
        isUploading = false;
    }
}

void handleUploadDone() {
    if (uploadOk) {
        server.send(200, "text/html", page("<section>Firmware installiert. Sharkie startet neu ...</section>"));
        delay(1500);
        ESP.restart();
    }
    server.send(400, "text/html", page("<section class=warn>Upload fehlgeschlagen: " +
                esc(uploadError.length() ? uploadError : String("unbekannt")) +
                "</section><p><a href=/ style=color:#6cf>zurueck</a></p>"));
}

void handleNotFound() {
    // Captive Portal: Handys im Einrichtungs-WLAN auf die Startseite lenken
    if (setupOn) {
        server.sendHeader("Location", "http://" + WiFi.softAPIP().toString() + "/");
        server.send(302);
        return;
    }
    server.send(404, "text/plain", "nicht gefunden");
}

void startOta() {
    if (otaRunning) return;
    ArduinoOTA.setHostname(SHARKIE_HOSTNAME);
    ArduinoOTA.setMdnsEnabled(true);
    ArduinoOTA.onStart([] {
        Router::stop();
        isUploading = true;
        progress = 0;
    });
    ArduinoOTA.onProgress([](unsigned done, unsigned total) {
        progress = total ? done * 100 / total : 0;
    });
    ArduinoOTA.onEnd([] { isUploading = false; });
    ArduinoOTA.onError([](ota_error_t) { isUploading = false; });
    ArduinoOTA.begin();
    otaRunning = true;
}

void stopOta() {
    if (!otaRunning) return;
    ArduinoOTA.end();
    otaRunning = false;
}
}  // namespace

void begin() {
    server.on("/", HTTP_GET, handleRoot);
    server.on("/wifi", HTTP_POST, handleWifi);
    server.on("/check", HTTP_POST, handleCheck);
    server.on("/install", HTTP_POST, handleInstall);
    server.on("/upload", HTTP_POST, handleUploadDone, handleUploadData);
    server.onNotFound(handleNotFound);
    server.begin();

    uint64_t mac = ESP.getEfuseMac();
    char ssid[20];
    snprintf(ssid, sizeof(ssid), "Sharkie-%04X", (unsigned)((mac >> 32) & 0xFFFF));
    apSsid = ssid;
}

void update() {
    server.handleClient();
    uint32_t now = millis();
    if (setupOn) {
        dns.processNextRequest();
        if ((int32_t)(now - setupUntil) > 0) stopSetup();
    }
    if (unlockUntil && (int32_t)(now - unlockUntil) > 0) lock();
    // PlatformIO-Upload kann keine Signatur mitschicken -> nur in Entwickler-Builds
    if (ALLOW_UNSIGNED && unlocked() && Network::status().hasIp) startOta();
    if (otaRunning) ArduinoOTA.handle();
}

void unlock() { unlockUntil = millis() + UNLOCK_MS; }
void lock() {
    unlockUntil = 0;
    stopOta();
}
bool unlocked() { return unlockUntil != 0 || setupOn; }
uint32_t unlockRemainingS() {
    if (!unlocked()) return 0;
    uint32_t until = setupOn ? setupUntil : unlockUntil;
    int32_t left = (int32_t)(until - millis());
    return left > 0 ? left / 1000 : 0;
}

void startSetup() {
    if (setupOn) return;
    // zufälliges Passwort, wird auf dem Display angezeigt
    char pass[9];
    snprintf(pass, sizeof(pass), "%08lu", (unsigned long)(esp_random() % 100000000UL));
    apPass = pass;
    WiFi.mode(WiFi.getMode() & WIFI_STA ? WIFI_AP_STA : WIFI_AP);
    WiFi.softAP(apSsid.c_str(), apPass.c_str());
    dns.start(53, "*", WiFi.softAPIP());
    setupOn = true;
    setupUntil = millis() + SETUP_MS;
}

void stopSetup() {
    if (!setupOn) return;
    dns.stop();
    WiFi.softAPdisconnect(true);
    if (!(WiFi.getMode() & WIFI_STA)) WiFi.mode(WIFI_OFF);
    setupOn = false;
}

bool setupActive() { return setupOn; }
String setupSsid() { return apSsid; }
String setupPassword() { return apPass; }
bool uploading() { return isUploading; }
uint8_t uploadProgress() { return progress; }

}  // namespace WebUi
