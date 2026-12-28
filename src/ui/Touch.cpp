#include "Touch.h"
#include <TFT_eSPI.h>
#include "sys/Settings.h"

namespace Touch {
namespace {

TFT_eSPI* tft = nullptr;
int16_t W = 320, H = 240;

const uint32_t POLL_MS = 15;
const uint16_t Z_PRESS = 350;       // Druckschwelle (wie TFT_eSPI)
const uint16_t RAW_JITTER = 40;     // erlaubte Abweichung zweier Messungen
const uint8_t RELEASE_MISSES = 3;   // so oft "nicht gedrückt", bis losgelassen gilt
const int16_t MOVE_PX = 12;         // ab hier ist es kein Antippen mehr
const int16_t STEP_PX = 20;         // Ziehweg pro Schritt (waagerecht)
const int16_t STEP_PX_V = 24;       // Ziehweg pro Schritt beim Scrollen (etwa eine Zeile)
const int16_t SWIPE_PX = 50;        // Mindestweg für einen Seitenwechsel
const uint32_t HOLD_MS = 700;

// Kalibrierung: Kreuze mit diesem Abstand zum Rand
const int16_t MARGIN = 20;
// cal[0] = Achsen vertauscht, cal[1..2] = Rohwert bei x = MARGIN / W-MARGIN,
// cal[3..4] = Rohwert bei y = MARGIN / H-MARGIN
int16_t cal[5];
bool haveCal = false;

uint32_t nextPollMs = 0;

// Zustand der aktuellen Berührung
bool down = false;
uint8_t misses = 0;
uint32_t downMs = 0;
int16_t startX = 0, startY = 0, curX = 0, curY = 0, stepX = 0, stepY = 0;
bool moved = false, holdFired = false;
uint8_t axis = 0;                   // beim Ziehen: 0 = noch offen, 1 = waagerecht, 2 = senkrecht

// Kalibrierung
bool calActive = false;
uint8_t calStep = 0;
int32_t calSumX = 0, calSumY = 0;
uint16_t calSamples = 0;
int16_t calRaw[4][2];
CalResult lastResult = CalResult::None;

bool readRaw(uint16_t& x, uint16_t& y) {
    if (tft->getTouchRawZ() < Z_PRESS) return false;
    uint16_t x1, y1, x2, y2;
    tft->getTouchRaw(&x1, &y1);
    tft->getTouchRaw(&x2, &y2);
    if (abs((int)x1 - (int)x2) > RAW_JITTER || abs((int)y1 - (int)y2) > RAW_JITTER) return false;
    if (tft->getTouchRawZ() < Z_PRESS) return false;   // beim Messen losgelassen?
    x = (x1 + x2) / 2;
    y = (y1 + y2) / 2;
    return true;
}

int16_t mapAxis(int32_t raw, int16_t r0, int16_t r1, int16_t size) {
    if (r1 == r0) return 0;
    int32_t v = MARGIN + (raw - r0) * (size - 2 * MARGIN) / (r1 - r0);
    return (int16_t)constrain(v, 0, size - 1);
}

void toScreen(uint16_t rx, uint16_t ry, int16_t& x, int16_t& y) {
    uint16_t a = cal[0] ? ry : rx;   // Rohachse, die zur Bildschirm-X-Richtung gehört
    uint16_t b = cal[0] ? rx : ry;
    x = mapAxis(a, cal[1], cal[2], W);
    y = mapAxis(b, cal[3], cal[4], H);
}

void finishCalibration() {
    // Ziele: 0 = oben links, 1 = oben rechts, 2 = unten links, 3 = unten rechts.
    // Von links nach rechts ändert sich die Rohachse, die zu X gehört, am stärksten.
    int dxRaw = abs((calRaw[1][0] + calRaw[3][0]) - (calRaw[0][0] + calRaw[2][0]));
    int dyRaw = abs((calRaw[1][1] + calRaw[3][1]) - (calRaw[0][1] + calRaw[2][1]));
    bool swap = dyRaw > dxRaw;
    int ax = swap ? 1 : 0, by = swap ? 0 : 1;
    int16_t c[5];
    c[0] = swap;
    c[1] = (calRaw[0][ax] + calRaw[2][ax]) / 2;   // links
    c[2] = (calRaw[1][ax] + calRaw[3][ax]) / 2;   // rechts
    c[3] = (calRaw[0][by] + calRaw[1][by]) / 2;   // oben
    c[4] = (calRaw[2][by] + calRaw[3][by]) / 2;   // unten
    // Unplausibel (z. B. zweimal dieselbe Ecke getippt) -> nochmal von vorn
    if (abs(c[2] - c[1]) < 500 || abs(c[4] - c[3]) < 500) {
        calStep = 0;
        lastResult = CalResult::Failed;
        return;
    }
    lastResult = CalResult::Ok;
    memcpy(cal, c, sizeof(cal));
    haveCal = true;
    Settings::setTouchCalibration(cal);
    calActive = false;
}

// Während der Kalibrierung: Rohwerte sammeln, beim Loslassen übernehmen
void pollCalibration(bool isDown, uint16_t rx, uint16_t ry, uint32_t now) {
    if (isDown) {
        if (!down) {
            down = true;
            downMs = now;
            calSumX = calSumY = 0;
            calSamples = 0;
        }
        misses = 0;
        if (now - downMs > 120) {   // erst messen, wenn der Druck stabil ist
            calSumX += rx;
            calSumY += ry;
            calSamples++;
        }
        return;
    }
    if (!down || ++misses < RELEASE_MISSES) return;
    down = false;
    if (calSamples < 4) return;
    if (calStep == 0) lastResult = CalResult::None;   // neuer Versuch: alte Meldung weg
    calRaw[calStep][0] = calSumX / calSamples;
    calRaw[calStep][1] = calSumY / calSamples;
    if (++calStep >= 4) finishCalibration();
}
}  // namespace

void begin(TFT_eSPI& t, int16_t width, int16_t height) {
    tft = &t;
    W = width;
    H = height;
    haveCal = Settings::touchCalibration(cal);
}

bool calibrated() { return haveCal; }
bool pressed() { return down; }

void startCalibration() {
    calActive = true;
    calStep = 0;
    lastResult = CalResult::None;
    down = false;
    misses = 0;
}

void cancelCalibration() { calActive = false; down = false; }
bool calibrating() { return calActive; }
uint8_t calibrationStep() { return calStep; }
CalResult calibrationResult() { return lastResult; }
void clearCalibrationResult() { lastResult = CalResult::None; }

void calibrationTarget(uint8_t i, int16_t& x, int16_t& y) {
    x = (i & 1) ? W - MARGIN : MARGIN;
    y = (i & 2) ? H - MARGIN : MARGIN;
}

Event poll(bool dragSteps) {
    Event ev;
    if (!tft) return ev;
    uint32_t now = millis();
    if ((int32_t)(now - nextPollMs) < 0) return ev;
    nextPollMs = now + POLL_MS;

    // Ohne Kalibrierung keine Gesten: ein nicht angeschlossener Touch
    // würde sonst Zufallswerte liefern.
    if (!calActive && !haveCal) return ev;

    uint16_t rx = 0, ry = 0;
    bool isDown = readRaw(rx, ry);

    if (calActive) {
        pollCalibration(isDown, rx, ry, now);
        return ev;
    }

    if (isDown) {
        int16_t x, y;
        toScreen(rx, ry, x, y);
        misses = 0;
        if (!down) {
            down = true;
            downMs = now;
            startX = curX = stepX = x;
            startY = curY = stepY = y;
            moved = holdFired = false;
            axis = 0;
            return ev;
        }
        // leicht glätten, resistive Panels zittern etwas
        curX = (curX + x) / 2;
        curY = (curY + y) / 2;
        if (abs(curX - startX) > MOVE_PX || abs(curY - startY) > MOVE_PX) {
            moved = true;
            // Richtung einmal festlegen: senkrecht = Liste scrollen, waagerecht = Wert ändern
            if (!axis) axis = abs(curY - startY) > abs(curX - startX) ? 2 : 1;
        }

        if (!moved && !holdFired && now - downMs > HOLD_MS) {
            holdFired = true;
            ev.gesture = Gesture::Hold;
            ev.x = startX;
            ev.y = startY;
            return ev;
        }
        if (dragSteps && moved && !holdFired && axis == 1) {
            int16_t d = curX - stepX;
            if (d >= STEP_PX || d <= -STEP_PX) {
                ev.gesture = Gesture::Step;
                ev.dir = d > 0 ? 1 : -1;
                stepX += ev.dir * STEP_PX;
            }
        } else if (moved && !holdFired && axis == 2) {
            // Finger nach oben = Liste rutscht nach oben = nächster Eintrag (wie am Handy)
            int16_t d = stepY - curY;
            if (d >= STEP_PX_V || d <= -STEP_PX_V) {
                ev.gesture = Gesture::Scroll;
                ev.dir = d > 0 ? 1 : -1;
                stepY -= ev.dir * STEP_PX_V;
            }
        }
        return ev;
    }

    // nicht gedrückt
    if (!down || ++misses < RELEASE_MISSES) return ev;
    down = false;
    if (holdFired) return ev;
    if (!moved) {
        ev.gesture = Gesture::Tap;
        ev.x = startX;
        ev.y = startY;
        return ev;
    }
    int16_t dx = curX - startX, dy = curY - startY;
    if (!dragSteps && axis == 1 && abs(dx) >= SWIPE_PX && abs(dx) > abs(dy)) {
        ev.gesture = Gesture::Swipe;
        ev.dir = dx < 0 ? 1 : -1;   // nach links wischen = nächste Seite (wie am Handy)
    }
    return ev;
}

}  // namespace Touch
