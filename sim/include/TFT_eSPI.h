#pragma once
// Simulator: Nachbau der von Sharkie genutzten Teile von TFT_eSPI.
// Die Zeichenroutinen für Schrift und Kreise folgen dem Original
// (Bodmer, TFT_eSPI 2.5.x, FreeBSD/MIT), damit das Bild pixelgleich ist.
// Die Schriftdaten selbst kommen beim Bauen aus der Bibliothek (.pio/libdeps).
#include <Arduino.h>

#define TFT_BLACK       0x0000
#define TFT_NAVY        0x000F
#define TFT_DARKGREEN   0x03E0
#define TFT_DARKCYAN    0x03EF
#define TFT_MAROON      0x7800
#define TFT_PURPLE      0x780F
#define TFT_OLIVE       0x7BE0
#define TFT_LIGHTGREY   0xD69A
#define TFT_DARKGREY    0x7BEF
#define TFT_BLUE        0x001F
#define TFT_GREEN       0x07E0
#define TFT_CYAN        0x07FF
#define TFT_RED         0xF800
#define TFT_MAGENTA     0xF81F
#define TFT_YELLOW      0xFFE0
#define TFT_WHITE       0xFFFF
#define TFT_ORANGE      0xFDA0
#define TFT_GREENYELLOW 0xB7E0
#define TFT_PINK        0xFE19
#define TFT_BROWN       0x9A60
#define TFT_GOLD        0xFEA0
#define TFT_SILVER      0xC618
#define TFT_SKYBLUE     0x867D
#define TFT_VIOLET      0x915C

#define TL_DATUM 0
#define TC_DATUM 1
#define TR_DATUM 2
#define ML_DATUM 3
#define CL_DATUM 3
#define MC_DATUM 4
#define CC_DATUM 4
#define MR_DATUM 5
#define CR_DATUM 5
#define BL_DATUM 6
#define BC_DATUM 7
#define BR_DATUM 8
#define L_BASELINE 9
#define C_BASELINE 10
#define R_BASELINE 11

class TFT_eSPI {
public:
    TFT_eSPI(int16_t w = 240, int16_t h = 320) { (void)w; (void)h; }
    void init() {}
    void begin() {}
    void setRotation(uint8_t) {}
    void fillScreen(uint32_t) {}
    // Touch: Maus/Finger aus dem Browser, Rohwerte = Bildschirmpixel
    uint8_t getTouchRaw(uint16_t* x, uint16_t* y);
    uint16_t getTouchRawZ();
};

class TFT_eSprite : public TFT_eSPI {
public:
    explicit TFT_eSprite(TFT_eSPI*) {}
    void setColorDepth(int8_t) {}
    void* createSprite(int16_t w, int16_t h, uint8_t frames = 1);
    void deleteSprite() {}
    void fillSprite(uint32_t color);
    void pushSprite(int32_t x, int32_t y);

    void drawPixel(int32_t x, int32_t y, uint32_t color);
    void fillRect(int32_t x, int32_t y, int32_t w, int32_t h, uint32_t color);
    void drawRect(int32_t x, int32_t y, int32_t w, int32_t h, uint32_t color);
    void drawFastHLine(int32_t x, int32_t y, int32_t w, uint32_t color);
    void drawFastVLine(int32_t x, int32_t y, int32_t h, uint32_t color);
    void drawLine(int32_t x0, int32_t y0, int32_t x1, int32_t y1, uint32_t color);
    void fillCircle(int32_t x0, int32_t y0, int32_t r, uint32_t color);
    void drawCircle(int32_t x0, int32_t y0, int32_t r, uint32_t color);

    void setTextColor(uint16_t c) { textcolor = textbgcolor = c; }
    void setTextColor(uint16_t c, uint16_t bg, bool = false) { textcolor = c; textbgcolor = bg; }
    void setTextDatum(uint8_t d) { textdatum = d; }
    void setTextSize(uint8_t s) { textsize = s ? s : 1; }
    void setTextFont(uint8_t f) { textfont = f; }
    int16_t textWidth(const char* s, uint8_t font);
    int16_t textWidth(const String& s, uint8_t font) { return textWidth(s.c_str(), font); }
    int16_t fontHeight(int16_t font);
    int16_t drawString(const char* s, int32_t x, int32_t y, uint8_t font);
    int16_t drawString(const String& s, int32_t x, int32_t y, uint8_t font) { return drawString(s.c_str(), x, y, font); }
    int16_t drawCentreString(const String& s, int32_t x, int32_t y, uint8_t font) {
        uint8_t d = textdatum; textdatum = TC_DATUM; int16_t r = drawString(s, x, y, font); textdatum = d; return r;
    }

    int16_t width() const { return w_; }
    int16_t height() const { return h_; }

private:
    int16_t drawChar(uint16_t c, int32_t x, int32_t y, uint8_t font);
    void drawGlcdChar(int32_t x, int32_t y, uint16_t c, uint32_t color, uint32_t bg);

    int16_t w_ = 0, h_ = 0;
    uint16_t textcolor = 0xFFFF, textbgcolor = 0xFFFF;
    uint8_t textdatum = TL_DATUM, textsize = 1, textfont = 1;
};

// Bildpuffer für die Anzeige (RGBA, 320 x 240), wird bei pushSprite gefüllt
namespace SimDisplay {
const uint8_t* rgba();
int width();
int height();
uint32_t frames();
}
