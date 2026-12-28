#pragma once
#include <Arduino.h>

class TFT_eSPI;

// Resistiver Touch (XPT2046) -> Gesten.
// Wird erst aktiv, wenn einmal kalibriert wurde (System -> Touch kalibrieren).
namespace Touch {

enum class Gesture : uint8_t {
    None,
    Tap,     // kurz antippen (x, y = Position)
    Hold,    // gedrückt halten (x, y = Position)
    Step,    // beim Ziehen: ein Schritt wie eine Encoder-Rastung (dir = +1 / -1)
    Swipe,   // Wischen über den Bildschirm (dir = +1: nach links gewischt)
    Scroll,  // senkrecht ziehen: ein Listenschritt (dir = +1: Finger nach oben = nächster Eintrag)
};

enum class CalResult : uint8_t { None, Ok, Failed };

struct Event {
    Gesture gesture = Gesture::None;
    int16_t x = 0, y = 0;
    int8_t dir = 0;
};

void begin(TFT_eSPI& tft, int16_t width, int16_t height);

// dragSteps = true: Ziehen nach rechts/links erzeugt laufend Steps (Werte einstellen).
// dragSteps = false: Ziehen ergibt beim Loslassen ein Swipe (Seite wechseln).
Event poll(bool dragSteps);

bool calibrated();
bool pressed();

// Kalibrierung: nacheinander vier Kreuze antippen
void startCalibration();
void cancelCalibration();
bool calibrating();
uint8_t calibrationStep();                          // 0..3
CalResult calibrationResult();   // Ergebnis der letzten Kalibrierung (für die Meldung)
void clearCalibrationResult();
void calibrationTarget(uint8_t i, int16_t& x, int16_t& y);

}  // namespace Touch
