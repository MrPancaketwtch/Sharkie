// Simulator: Sprite mit 8 Bit Farbtiefe wie auf dem Gerät (RRRGGGBB),
// Schriften 1 (GLCD), 2 (Font16) und 4 (Font32 RLE) aus TFT_eSPI.
#include <TFT_eSPI.h>
#include <vector>

// Schriftdaten aus der TFT_eSPI-Bibliothek (Pfad setzt build.sh)
#include "Fonts/glcdfont.c"
#include "Fonts/Font16.h"
#include "Fonts/Font32rle.h"

namespace {
std::vector<uint8_t> pix;          // Sprite-Inhalt, 8 Bit pro Pixel
std::vector<uint8_t> screen;       // angezeigtes Bild, RGBA
int sw = 0, sh = 0;
uint32_t frameCount = 0;

uint8_t to8(uint32_t c) {
    return ((c & 0xE000) >> 8) | ((c & 0x0700) >> 6) | ((c & 0x0018) >> 3);
}

uint16_t to16(uint8_t c) {   // wie TFT_eSPI::color8to16
    static const uint8_t blue[] = {0, 11, 21, 31};
    return (c & 0xE0) << 8 | (c & 0xC0) << 5 | (c & 0x1C) << 6 | (c & 0x1C) << 3 | blue[c & 0x03];
}
}  // namespace

namespace SimDisplay {
const uint8_t* rgba() { return screen.data(); }
int width() { return sw; }
int height() { return sh; }
uint32_t frames() { return frameCount; }
}

void* TFT_eSprite::createSprite(int16_t w, int16_t h, uint8_t) {
    w_ = w; h_ = h;
    sw = w; sh = h;
    pix.assign((size_t)w * h, 0);
    screen.assign((size_t)w * h * 4, 255);
    return pix.data();
}

void TFT_eSprite::fillSprite(uint32_t color) { std::fill(pix.begin(), pix.end(), to8(color)); }

void TFT_eSprite::pushSprite(int32_t, int32_t) {
    for (size_t i = 0; i < pix.size(); i++) {
        uint16_t c = to16(pix[i]);
        uint8_t r = (c >> 11) & 0x1F, g = (c >> 5) & 0x3F, b = c & 0x1F;
        screen[i * 4 + 0] = (r << 3) | (r >> 2);
        screen[i * 4 + 1] = (g << 2) | (g >> 4);
        screen[i * 4 + 2] = (b << 3) | (b >> 2);
        screen[i * 4 + 3] = 255;
    }
    frameCount++;
}

void TFT_eSprite::drawPixel(int32_t x, int32_t y, uint32_t color) {
    if (x < 0 || y < 0 || x >= w_ || y >= h_) return;
    pix[(size_t)y * w_ + x] = to8(color);
}

void TFT_eSprite::fillRect(int32_t x, int32_t y, int32_t w, int32_t h, uint32_t color) {
    if (w < 0) { x += w; w = -w; }
    if (h < 0) { y += h; h = -h; }
    int32_t x0 = std::max<int32_t>(x, 0), y0 = std::max<int32_t>(y, 0);
    int32_t x1 = std::min<int32_t>(x + w, w_), y1 = std::min<int32_t>(y + h, h_);
    uint8_t c = to8(color);
    for (int32_t yy = y0; yy < y1; yy++)
        for (int32_t xx = x0; xx < x1; xx++) pix[(size_t)yy * w_ + xx] = c;
}

void TFT_eSprite::drawFastHLine(int32_t x, int32_t y, int32_t w, uint32_t c) { fillRect(x, y, w, 1, c); }
void TFT_eSprite::drawFastVLine(int32_t x, int32_t y, int32_t h, uint32_t c) { fillRect(x, y, 1, h, c); }

void TFT_eSprite::drawRect(int32_t x, int32_t y, int32_t w, int32_t h, uint32_t c) {
    drawFastHLine(x, y, w, c);
    drawFastHLine(x, y + h - 1, w, c);
    drawFastVLine(x, y, h, c);
    drawFastVLine(x + w - 1, y, h, c);
}

void TFT_eSprite::drawLine(int32_t x0, int32_t y0, int32_t x1, int32_t y1, uint32_t c) {
    int32_t dx = abs(x1 - x0), sx = x0 < x1 ? 1 : -1;
    int32_t dy = -abs(y1 - y0), sy = y0 < y1 ? 1 : -1;
    int32_t err = dx + dy;
    for (;;) {
        drawPixel(x0, y0, c);
        if (x0 == x1 && y0 == y1) break;
        int32_t e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}

void TFT_eSprite::fillCircle(int32_t x0, int32_t y0, int32_t r, uint32_t color) {
    int32_t x = 0, dx = 1, dy = r + r, p = -(r >> 1);
    drawFastHLine(x0 - r, y0, dy + 1, color);
    while (x < r) {
        if (p >= 0) {
            drawFastHLine(x0 - x, y0 + r, dx, color);
            drawFastHLine(x0 - x, y0 - r, dx, color);
            dy -= 2;
            p -= dy;
            r--;
        }
        dx += 2;
        p += dx;
        x++;
        drawFastHLine(x0 - r, y0 + x, dy + 1, color);
        drawFastHLine(x0 - r, y0 - x, dy + 1, color);
    }
}

void TFT_eSprite::drawCircle(int32_t x0, int32_t y0, int32_t r, uint32_t color) {
    if (r <= 0) return;
    int32_t f = 1 - r, ddx = 1, ddy = -2 * r, x = 0, y = r;
    drawPixel(x0, y0 + r, color); drawPixel(x0, y0 - r, color);
    drawPixel(x0 + r, y0, color); drawPixel(x0 - r, y0, color);
    while (x < y) {
        if (f >= 0) { y--; ddy += 2; f += ddy; }
        x++; ddx += 2; f += ddx;
        drawPixel(x0 + x, y0 + y, color); drawPixel(x0 - x, y0 + y, color);
        drawPixel(x0 + x, y0 - y, color); drawPixel(x0 - x, y0 - y, color);
        drawPixel(x0 + y, y0 + x, color); drawPixel(x0 - y, y0 + x, color);
        drawPixel(x0 + y, y0 - x, color); drawPixel(x0 - y, y0 - x, color);
    }
}

// ---------- Schrift ----------

int16_t TFT_eSprite::fontHeight(int16_t font) {
    if (font == 2) return chr_hgt_f16 * textsize;
    if (font == 4) return chr_hgt_f32 * textsize;
    return 8 * textsize;
}

static uint8_t baselineOf(uint8_t font) {
    return font == 2 ? baseline_f16 : font == 4 ? baseline_f32 : 7;
}

int16_t TFT_eSprite::textWidth(const char* s, uint8_t font) {
    int32_t w = 0;
    if (font == 2 || font == 4) {
        const unsigned char* tbl = font == 2 ? widtbl_f16 : widtbl_f32;
        for (const unsigned char* p = (const unsigned char*)s; *p; p++) {
            uint8_t c = *p;
            w += (c > 31 && c < 128) ? tbl[c - 32] : tbl[0];   // wie TFT_eSPI: Breite des Leerzeichens
        }
    } else {
        w = (int32_t)strlen(s) * 6;
    }
    return w * textsize;
}

void TFT_eSprite::drawGlcdChar(int32_t x, int32_t y, uint16_t c, uint32_t color, uint32_t bg) {
    if (c < 32 || c > 255) return;
    bool fillbg = bg != color;
    for (int8_t i = 0; i < 6; i++) {
        uint8_t line = i == 5 ? 0 : font[c * 5 + i];
        for (int8_t j = 0; j < 8; j++) {
            if (line & 1) drawPixel(x + i, y + j, color);
            else if (fillbg) drawPixel(x + i, y + j, bg);
            line >>= 1;
        }
    }
}

int16_t TFT_eSprite::drawChar(uint16_t c, int32_t x, int32_t y, uint8_t fnt) {
    if (!c) return 0;
    if (fnt == 1) {
        drawGlcdChar(x, y, c, textcolor, textbgcolor);
        return 6 * textsize;
    }
    if (c < 32 || c > 127) return 0;
    c -= 32;
    if (fnt == 2) {
        const unsigned char* data = chrtbl_f16[c];
        int32_t width = widtbl_f16[c], height = chr_hgt_f16;
        int32_t w = (width + 6) / 8;
        int32_t pY = y;
        for (int32_t i = 0; i < height; i++) {
            if (textcolor != textbgcolor) fillRect(x, pY, width, 1, textbgcolor);
            for (int32_t k = 0; k < w; k++) {
                uint8_t line = data[w * i + k];
                for (int b = 0; b < 8; b++)
                    if (line & (0x80 >> b)) drawPixel(x + k * 8 + b, pY, textcolor);
            }
            pY++;
        }
        return width;
    }
    if (fnt == 4) {
        const unsigned char* data = chrtbl_f32[c];
        int32_t width = widtbl_f32[c], height = chr_hgt_f32;
        int32_t total = width * height, pc = 0;
        while (pc < total) {
            uint8_t line = *data++;
            bool fg = line & 0x80;
            int32_t n = (line & 0x7F) + 1;
            for (int32_t i = 0; i < n && pc < total; i++, pc++) {
                int32_t px = x + pc % width, py = y + pc / width;
                if (fg) drawPixel(px, py, textcolor);
                else if (textcolor != textbgcolor) drawPixel(px, py, textbgcolor);
            }
        }
        return width;
    }
    return 0;
}

int16_t TFT_eSprite::drawString(const char* s, int32_t poX, int32_t poY, uint8_t fnt) {
    int16_t cwidth = textWidth(s, fnt);
    int16_t cheight = fontHeight(fnt);
    int16_t baseline = baselineOf(fnt) * textsize;
    switch (textdatum) {
        case TC_DATUM: poX -= cwidth / 2; break;
        case TR_DATUM: poX -= cwidth; break;
        case ML_DATUM: poY -= cheight / 2; break;
        case MC_DATUM: poX -= cwidth / 2; poY -= cheight / 2; break;
        case MR_DATUM: poX -= cwidth; poY -= cheight / 2; break;
        case BL_DATUM: poY -= cheight; break;
        case BC_DATUM: poX -= cwidth / 2; poY -= cheight; break;
        case BR_DATUM: poX -= cwidth; poY -= cheight; break;
        case L_BASELINE: poY -= baseline; break;
        case C_BASELINE: poX -= cwidth / 2; poY -= baseline; break;
        case R_BASELINE: poX -= cwidth; poY -= baseline; break;
        default: break;
    }
    int16_t sumX = 0;
    // UTF-8 wie TFT_eSPI dekodieren: Zeichen > 127 haben in den Schriften 2/4 keine Glyphe
    const unsigned char* p = (const unsigned char*)s;
    while (*p) {
        uint16_t c = *p++;
        if (c >= 0xC0) {
            int extra = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : 1;
            c = 0xFFFF;
            while (extra-- && (*p & 0xC0) == 0x80) p++;
        }
        sumX += drawChar(c, poX + sumX, poY, fnt);
    }
    return sumX;
}
