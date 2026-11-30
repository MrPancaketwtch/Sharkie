#include "Input.h"
#include "pins.h"

namespace Input {
namespace {

volatile int16_t encSteps = 0;
volatile uint8_t encState = 0;
int16_t encAccum = 0;

// Gültige Übergänge der Quadratur (alt<<2 | neu) -> -1 / 0 / +1
const int8_t QUAD_TABLE[16] = {0, -1, 1, 0, 1, 0, 0, -1, -1, 0, 0, 1, 0, 1, -1, 0};

void IRAM_ATTR onEncoder() {
    uint8_t ab = (digitalRead(PIN_ENC_A) << 1) | digitalRead(PIN_ENC_B);
    encState = ((encState << 2) | ab) & 0x0F;
    encSteps += QUAD_TABLE[encState];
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
    attachInterrupt(digitalPinToInterrupt(PIN_ENC_A), onEncoder, CHANGE);
    attachInterrupt(digitalPinToInterrupt(PIN_ENC_B), onEncoder, CHANGE);
}

Event poll() {
    noInterrupts();
    int16_t steps = encSteps;
    encSteps = 0;
    interrupts();
    encAccum += steps;
    // KY-040: 4 Flanken pro Rastung
    if (encAccum >= 4) { encAccum -= 4; return Event::Right; }
    if (encAccum <= -4) { encAccum += 4; return Event::Left; }

    uint8_t e = pollButton(encBtn);
    if (e == 1) return Event::Click;
    if (e == 2) return Event::LongPress;

    if (pollButton(backBtn) == 1) return Event::Back;
    return Event::None;
}

}  // namespace Input
