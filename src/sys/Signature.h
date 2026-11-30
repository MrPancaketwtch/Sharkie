#pragma once
#include <Arduino.h>
#include <esp_partition.h>

// Prüft Firmware-Signaturen (ECDSA P-256 / SHA-256).
//
// Signaturdatei firmware.sig (Text):
//   SHARKIE-SIG1
//   version=0.4.1
//   sig=<Base64 der DER-Signatur>
//
// Signiert ist SHA-256 über: Inhalt von firmware.bin, direkt gefolgt von der Versionsnummer.
// Dadurch lässt sich eine alte, echte Firmware nicht als neue Version ausgeben.
namespace Signature {

struct Sig {
    bool ok = false;
    char version[16] = "";
    uint8_t der[80];
    size_t derLen = 0;
};

bool keyConfigured();
bool parse(const char* text, Sig& out);

// Hash nach und nach füttern (Web-Upload)
class Hasher {
public:
    Hasher();
    ~Hasher();
    void begin();
    void update(const uint8_t* data, size_t len);
    bool verify(const Sig& sig, String& error);   // beendet den Hash
private:
    void* ctx;
};

// Bereits geschriebene Firmware im Flash prüfen (Internet-Update)
bool verifyPartition(const esp_partition_t* part, size_t length, const Sig& sig, String& error);

// "1.2.3" -> vergleichbare Zahl
uint32_t versionNumber(const char* v);

}  // namespace Signature
