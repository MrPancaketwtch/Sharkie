#include "Signature.h"
#include <mbedtls/sha256.h>
#include <mbedtls/pk.h>
#include <mbedtls/base64.h>
#include <mbedtls/ecp.h>
#include "signing_key.h"

namespace Signature {

bool keyConfigured() { return strlen(SHARKIE_SIGNING_PUBLIC_KEY) > 0; }

uint32_t versionNumber(const char* v) {
    while (*v && (*v < '0' || *v > '9')) v++;
    unsigned a = 0, b = 0, c = 0;
    sscanf(v, "%u.%u.%u", &a, &b, &c);
    return (a << 16) | (b << 8) | c;
}

bool parse(const char* text, Sig& out) {
    out = Sig{};
    if (strncmp(text, "SHARKIE-SIG1", 12) != 0) return false;
    const char* v = strstr(text, "\nversion=");
    const char* s = strstr(text, "\nsig=");
    if (!v || !s) return false;
    v += 9;
    size_t vl = strcspn(v, "\r\n");
    if (vl == 0 || vl >= sizeof(out.version)) return false;
    memcpy(out.version, v, vl);
    out.version[vl] = 0;
    s += 5;
    size_t sl = strcspn(s, "\r\n");
    if (mbedtls_base64_decode(out.der, sizeof(out.der), &out.derLen, (const uint8_t*)s, sl) != 0) return false;
    out.ok = out.derLen > 0;
    return out.ok;
}

namespace {
bool checkHash(const uint8_t hash[32], const Sig& sig, String& error) {
    if (!keyConfigured()) { error = "kein Schluessel eingebaut"; return false; }
    mbedtls_pk_context pk;
    mbedtls_pk_init(&pk);
    const char* pem = SHARKIE_SIGNING_PUBLIC_KEY;
    int r = mbedtls_pk_parse_public_key(&pk, (const uint8_t*)pem, strlen(pem) + 1);
    if (r != 0) {
        mbedtls_pk_free(&pk);
        char msg[48];
        snprintf(msg, sizeof(msg), "Schluessel nicht lesbar (-0x%04X)", (unsigned)-r);
        error = msg;
        return false;
    }
    r = mbedtls_pk_verify(&pk, MBEDTLS_MD_SHA256, hash, 32, sig.der, sig.derLen);
    mbedtls_pk_free(&pk);
    if (r == 0) return true;
    Serial.printf("[SIG] Pruefung fehlgeschlagen: -0x%04X, freier RAM %u\n", (unsigned)-r, ESP.getFreeHeap());
    char msg[48];
    // -0x4E00: Signatur passt nicht zum Hash. Alles andere: Prüfung selbst ging schief.
    if (r == MBEDTLS_ERR_ECP_VERIFY_FAILED) snprintf(msg, sizeof(msg), "Signatur ungueltig");
    else snprintf(msg, sizeof(msg), "Pruefung fehlgeschlagen (-0x%04X)", (unsigned)-r);
    error = msg;
    return false;
}
}  // namespace

Hasher::Hasher() : ctx(new mbedtls_sha256_context) {}
Hasher::~Hasher() { delete (mbedtls_sha256_context*)ctx; }

void Hasher::begin() {
    auto* c = (mbedtls_sha256_context*)ctx;
    mbedtls_sha256_init(c);
    mbedtls_sha256_starts_ret(c, 0);
}

void Hasher::update(const uint8_t* data, size_t len) {
    mbedtls_sha256_update_ret((mbedtls_sha256_context*)ctx, data, len);
}

bool Hasher::verify(const Sig& sig, String& error) {
    auto* c = (mbedtls_sha256_context*)ctx;
    if (!sig.ok) { error = "keine Signatur"; mbedtls_sha256_free(c); return false; }
    mbedtls_sha256_update_ret(c, (const uint8_t*)sig.version, strlen(sig.version));
    uint8_t hash[32];
    mbedtls_sha256_finish_ret(c, hash);
    mbedtls_sha256_free(c);
    return checkHash(hash, sig, error);
}

bool verifyPartition(const esp_partition_t* part, size_t length, const Sig& sig, String& error) {
    if (!part || length == 0 || length > part->size) { error = "Image-Laenge falsch"; return false; }
    Hasher h;
    h.begin();
    static uint8_t buf[4096];
    for (size_t off = 0; off < length; off += sizeof(buf)) {
        size_t n = min(sizeof(buf), length - off);
        if (esp_partition_read(part, off, buf, n) != ESP_OK) { error = "Flash lesen fehlgeschlagen"; return false; }
        h.update(buf, n);
    }
    return h.verify(sig, error);
}

}  // namespace Signature
