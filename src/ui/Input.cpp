#include "Input.h"
#include "pins.h"

namespace Input {
namespace {

volatile int16_t encSteps = 0;   // fertige Rastungen (+ rechts, - links)
volatile int8_t encAcc = 0;      // Flanken seit der letzten Raststellung
volatile uint8_t encState = 0;

// Gültige Übergänge der Quadratur (alt<<2 | neu) -> -1 / 0 / +1
const int8_t QUAD_TABLE[16] = {0, -1, 1, 0, 1, 0, 0, -1, -1, 0, 0, 1, 0, 1, -1, 0};

// Eine Rastung zählt, sobald der Encoder wieder in seiner Ruhestellung ist
// (KY-040: beide Kontakte offen = A und B HIGH) und unterwegs mindestens zwei
// gültige Flanken in eine Richtung kamen. Prellen oder verschluckte Flanken
// verschieben so nie die Zählung für die nächste Rastung.
void IRAM_ATTR onEncoder() {
    uint8_t ab = (digitalRead(PIN_ENC_A) << 1) | digitalRead(PIN_ENC_B);
    if (ab == (encState & 0x03)) return;   // keine Änderung (Prellen)
    encState = ((encState << 2) | ab) & 0x0F;
    encAcc += QUAD_TABLE[encState];
    bool rest = ab == 0x03;
#if ENC_HALF_STEP
    rest = rest || ab == 0x00;             // Encoder mit 2 Flanken pro Rastung
#endif
    if (rest) {
        if (encAcc >= 2) encSteps++;
        else if (encAcc <= -2) encSteps--;
        encAcc = 0;
    }
}

struct Button {
    uint8_t pin;
    bool pressed = false;
    bool longFired = false;
    uint32_t changedMs = 0;
    explicit Button(uint8_t p) : pin(p) {}
};

Button encBtn(PIN_ENC_SW);
Button backBtn(PIN_BTN_BACK);

const uint32_t DEBOUNCE_MS = 25;
const uint32_t LONG_MS = 700;

// Rückgabe: 1 = kurzer Druck, 2 = langer Druck, 0 = nichts
uint8_t pollButton(Button& b) {
    bool down = digitalRead(b.pin) == LOW;
    uint32_t now = millis();
    if (down != b.pressed && now - b.changedMs > DEBOUNCE_MS) {
        b.pressed = down;
        b.changedMs = now;
        if (!down) {
            bool wasLong = b.longFired;
            b.longFired = false;
            return wasLong ? 0 : 1;
        }
    }
    if (b.pressed && !b.longFired && now - b.changedMs > LONG_MS) {
        b.longFired = true;
        return 2;
    }
    return 0;
}
}  // namespace

void begin() {
    pinMode(PIN_ENC_A, INPUT_PULLUP);
    pinMode(PIN_ENC_B, INPUT_PULLUP);
    pinMode(PIN_ENC_SW, INPUT_PULLUP);
    pinMode(PIN_BTN_BACK, INPUT);   // GPIO34: kein interner Pull-up möglich
    encState = (digitalRead(PIN_ENC_A) << 1) | digitalRead(PIN_ENC_B);
    attachInterrupt(digitalPinToInterrupt(PIN_ENC_A), onEncoder, CHANGE);
    attachInterrupt(digitalPinToInterrupt(PIN_ENC_B), onEncoder, CHANGE);
}

Event poll() {
    // pro Aufruf eine Rastung abholen, der Rest bleibt für die nächsten Aufrufe
    Event turn = Event::None;
    noInterrupts();
    if (encSteps > 0) { encSteps--; turn = Event::Right; }
    else if (encSteps < 0) { encSteps++; turn = Event::Left; }
    interrupts();
    if (turn != Event::None) return turn;

    uint8_t e = pollButton(encBtn);
    if (e == 1) return Event::Click;
    if (e == 2) return Event::LongPress;

    e = pollButton(backBtn);
    if (e == 1) return Event::Back;
    if (e == 2) return Event::BackLong;
    return Event::None;
}

}  // namespace Input
