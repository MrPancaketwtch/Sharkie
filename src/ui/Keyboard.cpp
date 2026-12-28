#include "Keyboard.h"
#include <TFT_eSPI.h>

namespace Keyboard {
namespace {

const int W = 320, H = 240;
const uint16_t KEY_BG = 0x4A4B;      // dunkelgrau (bleibt im 8-Bit-Puffer grau)
const uint16_t KEY_EDGE = 0x6B6B;

// Sondertasten (alles unter 32 ist kein Zeichen)
enum : uint8_t { KDel = 1, KClear, KOk, KCancel, KShift, KSym };

struct Key {
    const char* label;
    uint8_t code;          // Zeichen oder Sondertaste
    uint8_t col, row, span;
};

const int MAX_KEYS = 48;
Key keys[MAX_KEYS];
uint8_t keyCount = 0;
char letters[MAX_KEYS][2];   // Beschriftung einzelner Zeichen

bool isOpen = false;
Layout layout = Layout::Text;
String title, val, error;
uint8_t maxLen = 32;
uint8_t shift = 0;           // 0 = klein, 1 = einmal groß, 2 = Feststelltaste
bool sym = false;
int cursor = -1;             // per Drehknopf gewählte Taste, -1 = keine (Touch)

int cols() { return layout == Layout::Numeric ? 4 : 10; }
int rows() { return layout == Layout::Numeric ? 4 : 5; }
int fieldH() { return layout == Layout::Numeric ? 30 : 26; }

void add(const char* label, uint8_t code, uint8_t col, uint8_t row, uint8_t span = 1) {
    if (keyCount < MAX_KEYS) keys[keyCount++] = {label, code, col, row, span};
}

void addChars(const char* chars, uint8_t row, uint8_t col0 = 0) {
    for (uint8_t i = 0; chars[i]; i++) {
        uint8_t k = keyCount;
        char c = chars[i];
        if (!sym && shift && c >= 'a' && c <= 'z') c -= 32;
        letters[k][0] = c;
        letters[k][1] = 0;
        add(letters[k], (uint8_t)c, col0 + i, row);
    }
}

void build() {
    keyCount = 0;
    if (layout == Layout::Numeric) {
        addChars("123", 0); add("<-", KDel, 3, 0);
        addChars("456", 1); add("C", KClear, 3, 1);
        addChars("789", 2); addChars(".", 2, 3);
        add("Abbr.", KCancel, 0, 3); addChars("0", 3, 1); add("OK", KOk, 2, 3, 2);
        return;
    }
    addChars("1234567890", 0);
    if (!sym) {
        addChars("qwertzuiop", 1);
        addChars("asdfghjkl", 2);
        add("<-", KDel, 9, 2);
        add("Aa", KShift, 0, 3);
        addChars("yxcvbnm.-", 3, 1);
    } else {
        addChars("!@#$%&*()=", 1);
        addChars("+/\\:;'\"?~", 2);
        add("<-", KDel, 9, 2);
        addChars("_,<>[]{}|^", 3);
    }
    add(sym ? "abc" : "#+=", KSym, 0, 4, 2);
    add("Leer", ' ', 2, 4, 4);
    add("Abbr.", KCancel, 6, 4, 2);
    add("OK", KOk, 8, 4, 2);
}

int keysTop(int top) { return top + 20 + fieldH() + 4; }

void keyRect(const Key& k, int top, int& x, int& y, int& w, int& h) {
    int kw = W / cols();
    int kh = (H - keysTop(top)) / rows();
    x = k.col * kw;
    y = keysTop(top) + k.row * kh;
    w = kw * k.span;
    h = kh;
}

int lastTop = 24;

Result press(const Key& k) {
    error = "";
    switch (k.code) {
        case KOk:     return Result::Done;
        case KCancel: return Result::Cancel;
        case KDel:    if (val.length()) val.remove(val.length() - 1); break;
        case KClear:  val = ""; break;
        case KShift:  shift = shift == 0 ? 1 : shift == 1 ? 2 : 0; build(); break;
        case KSym:    sym = !sym; build(); break;
        default:
            if (val.length() < maxLen) val += (char)k.code;
            if (shift == 1 && !sym) { shift = 0; build(); }
            break;
    }
    return Result::None;
}

}  // namespace

void open(Layout l, const String& t, const String& v, uint8_t max) {
    layout = l;
    title = t;
    val = v;
    error = "";
    maxLen = max;
    shift = 0;
    sym = false;
    cursor = -1;
    isOpen = true;
    build();
}

void close() { isOpen = false; }
bool active() { return isOpen; }
const String& value() { return val; }
void setError(const String& msg) { error = msg; }

void draw(TFT_eSprite& f, int top) {
    lastTop = top;
    f.setTextDatum(TL_DATUM);
    if (error.length()) {
        f.setTextColor(TFT_ORANGE);
        f.drawString(error, 6, top + 2, 2);
    } else {
        f.setTextColor(TFT_LIGHTGREY);
        f.drawString(title, 6, top + 2, 2);
    }

    // Eingabefeld: zeigt das Ende, wenn der Text zu lang ist
    int fy = top + 20, fh = fieldH();
    uint8_t font = layout == Layout::Numeric ? 4 : 2;
    f.drawRect(2, fy, W - 4, fh, TFT_WHITE);
    String shown = val + "_";
    while (shown.length() > 1 && f.textWidth(shown, font) > W - 16) shown.remove(0, 1);
    f.setTextColor(TFT_WHITE);
    f.setTextDatum(ML_DATUM);
    f.drawString(shown, 8, fy + fh / 2, font);

    for (uint8_t i = 0; i < keyCount; i++) {
        const Key& k = keys[i];
        int x, y, w, h;
        keyRect(k, top, x, y, w, h);
        uint16_t bg = k.code == KOk ? TFT_DARKGREEN : k.code == KCancel ? 0x6000 : KEY_BG;
        if (k.code == KShift && shift) bg = shift == 2 ? TFT_ORANGE : TFT_OLIVE;
        f.fillRect(x + 1, y + 1, w - 2, h - 2, bg);
        f.drawRect(x + 1, y + 1, w - 2, h - 2, i == cursor ? TFT_YELLOW : KEY_EDGE);
        if (i == cursor) f.drawRect(x + 2, y + 2, w - 4, h - 4, TFT_YELLOW);
        f.setTextDatum(MC_DATUM);
        f.setTextColor(k.code == KDel ? TFT_ORANGE : TFT_WHITE);
        uint8_t kf = layout == Layout::Numeric && k.code >= 32 ? 4 : 2;
        f.drawString(k.label, x + w / 2, y + h / 2 + 1, kf);
    }
    f.setTextDatum(TL_DATUM);
}

Result tap(int16_t x, int16_t y) {
    if (!isOpen) return Result::None;
    cursor = -1;   // Touch: keine Markierung
    for (uint8_t i = 0; i < keyCount; i++) {
        int kx, ky, kw, kh;
        keyRect(keys[i], lastTop, kx, ky, kw, kh);
        if (x >= kx && x < kx + kw && y >= ky && y < ky + kh) return press(keys[i]);
    }
    return Result::None;
}

Result input(Input::Event e) {
    if (!isOpen) return Result::None;
    using Input::Event;
    if (e == Event::Back || e == Event::BackLong || e == Event::LongPress) return Result::Cancel;
    if (e == Event::Left || e == Event::Right) {
        if (cursor < 0) cursor = 0;
        else cursor = (cursor + keyCount + (e == Event::Right ? 1 : -1)) % keyCount;
        return Result::None;
    }
    if (e == Event::Click) {
        if (cursor < 0) { cursor = 0; return Result::None; }
        uint8_t code = keys[cursor].code;
        Result r = press(keys[cursor]);
        // nach Umschalten der Ebene dieselbe Taste wieder markieren
        for (uint8_t i = 0; i < keyCount; i++) if (keys[i].code == code && (code == KShift || code == KSym)) cursor = i;
        if (cursor >= keyCount) cursor = keyCount - 1;
        return r;
    }
    return Result::None;
}

}  // namespace Keyboard
