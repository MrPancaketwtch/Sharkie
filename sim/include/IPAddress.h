#pragma once
#include <cstdint>
#include <cstdio>
class String;

// Wie Arduino-ESP32: intern als uint32_t, erstes Oktett im niedrigsten Byte
class IPAddress {
public:
    IPAddress() : v_(0) {}
    IPAddress(uint8_t a, uint8_t b, uint8_t c, uint8_t d)
        : v_((uint32_t)a | ((uint32_t)b << 8) | ((uint32_t)c << 16) | ((uint32_t)d << 24)) {}
    IPAddress(uint32_t v) : v_(v) {}
    operator uint32_t() const { return v_; }
    uint8_t operator[](int i) const { return (v_ >> (8 * i)) & 0xFF; }
    bool operator==(const IPAddress& o) const { return v_ == o.v_; }
    bool operator!=(const IPAddress& o) const { return v_ != o.v_; }
    String toString() const;
    bool fromString(const char* s);
    bool fromString(const String& s);

private:
    uint32_t v_;
};
