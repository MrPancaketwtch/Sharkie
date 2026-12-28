#pragma once
// Simulator: kleiner Ersatz für die Arduino-Umgebung, gerade so viel, wie die
// Bildschirm-Software (src/ui/Ui.cpp) und die Header der Module brauchen.
#include <cstdint>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cmath>
#include <string>
#include <algorithm>

#define PROGMEM
#define IRAM_ATTR

uint32_t millis();
uint32_t micros();
void delay(uint32_t ms);

template <typename T, typename L, typename H>
inline T constrain(T v, L lo, H hi) { return v < (T)lo ? (T)lo : (v > (T)hi ? (T)hi : v); }

class String {
public:
    String() {}
    String(const char* s) : s_(s ? s : "") {}
    String(const std::string& s) : s_(s) {}
    explicit String(char c) : s_(1, c) {}
    explicit String(unsigned char v) : s_(std::to_string((unsigned)v)) {}
    explicit String(int v) : s_(std::to_string(v)) {}
    explicit String(unsigned int v) : s_(std::to_string(v)) {}
    explicit String(long v) : s_(std::to_string(v)) {}
    explicit String(unsigned long v) : s_(std::to_string(v)) {}
    explicit String(short v) : s_(std::to_string(v)) {}
    explicit String(unsigned short v) : s_(std::to_string(v)) {}
    explicit String(float v, unsigned char decimals = 2) { fmt(v, decimals); }
    explicit String(double v, unsigned char decimals = 2) { fmt(v, decimals); }

    unsigned int length() const { return (unsigned)s_.size(); }
    const char* c_str() const { return s_.c_str(); }
    String substring(unsigned int from) const { return from >= s_.size() ? String() : String(s_.substr(from)); }
    String substring(unsigned int from, unsigned int to) const {
        if (from > to) std::swap(from, to);
        if (from >= s_.size()) return String();
        return String(s_.substr(from, std::min<size_t>(to, s_.size()) - from));
    }
    int indexOf(char c) const { size_t p = s_.find(c); return p == std::string::npos ? -1 : (int)p; }
    char operator[](unsigned int i) const { return i < s_.size() ? s_[i] : 0; }
    bool operator==(const String& o) const { return s_ == o.s_; }
    bool operator!=(const String& o) const { return s_ != o.s_; }
    bool operator==(const char* o) const { return s_ == (o ? o : ""); }
    void remove(unsigned int index) { if (index < s_.size()) s_.erase(index); }
    void remove(unsigned int index, unsigned int count) { if (index < s_.size()) s_.erase(index, count); }
    void trim() {
        size_t a = s_.find_first_not_of(" \t\r\n");
        if (a == std::string::npos) { s_.clear(); return; }
        s_ = s_.substr(a, s_.find_last_not_of(" \t\r\n") - a + 1);
    }

    String& operator+=(const String& o) { s_ += o.s_; return *this; }
    String& operator+=(const char* o) { s_ += o ? o : ""; return *this; }
    String& operator+=(char c) { s_ += c; return *this; }
    String& operator+=(int v) { s_ += std::to_string(v); return *this; }
    String& operator+=(unsigned v) { s_ += std::to_string(v); return *this; }
    String& operator+=(long v) { s_ += std::to_string(v); return *this; }
    String& operator+=(unsigned long v) { s_ += std::to_string(v); return *this; }
    String& operator+=(unsigned char v) { s_ += std::to_string((unsigned)v); return *this; }
    String& operator+=(unsigned short v) { s_ += std::to_string((unsigned)v); return *this; }
    String& operator+=(float v) { s_ += String(v).s_; return *this; }
    String& operator+=(double v) { s_ += String(v).s_; return *this; }

    const std::string& std() const { return s_; }

private:
    void fmt(double v, unsigned char d) {
        char b[48];
        snprintf(b, sizeof(b), "%.*f", (int)d, v);
        s_ = b;
    }
    std::string s_;
};

template <typename T>
inline String operator+(String a, const T& b) { a += b; return a; }
inline String operator+(const char* a, const String& b) { String r(a); r += b; return r; }

inline long random(long max) { return max > 0 ? rand() % max : 0; }
inline long random(long lo, long hi) { return hi > lo ? lo + rand() % (hi - lo) : lo; }

struct SimSerial {
    void begin(unsigned long) {}
    template <typename T> void print(const T&) {}
    template <typename T> void println(const T&) {}
    void println() {}
    void printf(const char*, ...) {}
    void flush() {}
};
extern SimSerial Serial;

#include "IPAddress.h"
