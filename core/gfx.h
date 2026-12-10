// Tiny portable RGB565 canvas. No Arduino / OS dependencies: the same code
// draws into a framebuffer on the Mac simulator and on the ESP32-S3.
#pragma once
#include <stdint.h>

namespace oc {

constexpr int W = 320;
constexpr int H = 240;

constexpr uint16_t rgb(uint8_t r, uint8_t g, uint8_t b) {
    return (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
}

namespace col {
constexpr uint16_t black    = rgb(0, 0, 0);
constexpr uint16_t white    = rgb(240, 240, 235);
constexpr uint16_t amber    = rgb(255, 160, 30);
constexpr uint16_t amberDim = rgb(26, 16, 4);
constexpr uint16_t green    = rgb(90, 255, 120);
constexpr uint16_t greenDim = rgb(20, 80, 36);
constexpr uint16_t red      = rgb(255, 50, 40);
constexpr uint16_t redDim   = rgb(80, 10, 10);
constexpr uint16_t yellow   = rgb(255, 225, 50);
constexpr uint16_t cyan     = rgb(70, 210, 255);
constexpr uint16_t grey     = rgb(110, 110, 120);
constexpr uint16_t panel    = rgb(22, 22, 28);
constexpr uint16_t line     = rgb(55, 55, 66);
}  // namespace col

class Canvas {
public:
    uint16_t buf[W * H];

    void clear(uint16_t c);
    inline void px(int x, int y, uint16_t c) {
        if ((unsigned)x < (unsigned)W && (unsigned)y < (unsigned)H) buf[y * W + x] = c;
    }
    void fill(int x, int y, int w, int h, uint16_t c);
    void rect(int x, int y, int w, int h, uint16_t c);
    void line(int x0, int y0, int x1, int y1, uint16_t c);
    void circle(int cx, int cy, int r, uint16_t c);
    void fillCircle(int cx, int cy, int r, uint16_t c);

    // Text: 5x7 font scaled by `s`. Advance is 6*s per char.
    int  textWidth(const char* str, int s) const;
    void text(int x, int y, const char* str, int s, uint16_t c);
    void textCenter(int cx, int y, const char* str, int s, uint16_t c);
    void textRight(int rx, int y, const char* str, int s, uint16_t c);

    // Retro seven-segment digit (0-9, or -1 for blank). Unlit segments drawn in `off`.
    void seg7(int x, int y, int w, int h, int t, int digit, uint16_t on, uint16_t off);

    // Polyline through n points (closed joins last to first).
    void poly(const int* xs, const int* ys, int n, uint16_t c, bool closed = true);

    // Multiply every pixel by level/255 (used for headlight dimming).
    void dim(uint8_t level);
};

// Rotate n points (x right, y UP, in a local frame) by deg counter-clockwise
// and place them at screen position (ox, oy). Output is screen coords (y down).
void rotatePts(const float (*pts)[2], int n, float ox, float oy, float deg, int* xs, int* ys);

}  // namespace oc
