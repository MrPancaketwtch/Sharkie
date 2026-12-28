#pragma once
// Simulator: NVS-Speicher im Arbeitsspeicher (bleibt bis zum Neuladen der Seite)
#include <Arduino.h>
#include <map>
#include <vector>

class Preferences {
public:
    bool begin(const char*, bool = false) { return true; }
    void end() {}
    bool remove(const char* k) { return store().erase(k) > 0; }
    bool clear() { store().clear(); return true; }
    bool isKey(const char* k) { return store().count(k) > 0; }

    size_t putString(const char* k, const String& v) { set(k, v.c_str(), v.length()); return v.length(); }
    String getString(const char* k, const String& def = String()) {
        auto it = store().find(k);
        return it == store().end() ? def : String(std::string(it->second.begin(), it->second.end()));
    }
    size_t putBytes(const char* k, const void* v, size_t n) { set(k, v, n); return n; }
    size_t getBytes(const char* k, void* out, size_t n) {
        auto it = store().find(k);
        if (it == store().end() || it->second.size() > n) return 0;
        memcpy(out, it->second.data(), it->second.size());
        return it->second.size();
    }
    size_t putBool(const char* k, bool v) { return putBytes(k, &v, sizeof(v)); }
    bool getBool(const char* k, bool def = false) { bool v = def; return getBytes(k, &v, sizeof(v)) ? v : def; }
    size_t putUInt(const char* k, uint32_t v) { return putBytes(k, &v, sizeof(v)); }
    uint32_t getUInt(const char* k, uint32_t def = 0) { uint32_t v = def; return getBytes(k, &v, sizeof(v)) ? v : def; }
    size_t putUChar(const char* k, uint8_t v) { return putBytes(k, &v, sizeof(v)); }
    uint8_t getUChar(const char* k, uint8_t def = 0) { uint8_t v = def; return getBytes(k, &v, sizeof(v)) ? v : def; }

    // für den Simulator: Inhalt sichern/wiederherstellen
    static std::map<std::string, std::vector<uint8_t>>& store() {
        static std::map<std::string, std::vector<uint8_t>> s;
        return s;
    }

private:
    void set(const char* k, const void* v, size_t n) {
        const uint8_t* p = (const uint8_t*)v;
        store()[k] = std::vector<uint8_t>(p, p + n);
    }
};
