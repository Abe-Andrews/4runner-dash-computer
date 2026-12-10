#include "gfx.h"
#include "font5x7.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

namespace oc {

void Canvas::clear(uint16_t c) {
    for (int i = 0; i < W * H; ++i) buf[i] = c;
}

void Canvas::fill(int x, int y, int w, int h, uint16_t c) {
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > W) w = W - x;
    if (y + h > H) h = H - y;
    if (w <= 0 || h <= 0) return;
    for (int j = 0; j < h; ++j) {
        uint16_t* p = &buf[(y + j) * W + x];
        for (int i = 0; i < w; ++i) p[i] = c;
    }
}

void Canvas::rect(int x, int y, int w, int h, uint16_t c) {
    fill(x, y, w, 1, c);
    fill(x, y + h - 1, w, 1, c);
    fill(x, y, 1, h, c);
    fill(x + w - 1, y, 1, h, c);
}

void Canvas::line(int x0, int y0, int x1, int y1, uint16_t c) {
    int dx = abs(x1 - x0), sx = x0 < x1 ? 1 : -1;
    int dy = -abs(y1 - y0), sy = y0 < y1 ? 1 : -1;
    int err = dx + dy;
    for (int guard = 0; guard < 4096; ++guard) {
        px(x0, y0, c);
        if (x0 == x1 && y0 == y1) break;
        int e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}

void Canvas::circle(int cx, int cy, int r, uint16_t c) {
    int x = r, y = 0, err = 1 - r;
    while (x >= y) {
        px(cx + x, cy + y, c); px(cx + y, cy + x, c);
        px(cx - y, cy + x, c); px(cx - x, cy + y, c);
        px(cx - x, cy - y, c); px(cx - y, cy - x, c);
        px(cx + y, cy - x, c); px(cx + x, cy - y, c);
        ++y;
        if (err < 0) err += 2 * y + 1;
        else { --x; err += 2 * (y - x) + 1; }
    }
}

void Canvas::fillCircle(int cx, int cy, int r, uint16_t c) {
    for (int y = -r; y <= r; ++y)
        for (int x = -r; x <= r; ++x)
            if (x * x + y * y <= r * r) px(cx + x, cy + y, c);
}

int Canvas::textWidth(const char* s, int sc) const {
    int n = (int)strlen(s);
    return n ? n * 6 * sc - sc : 0;
}

void Canvas::text(int x, int y, const char* s, int sc, uint16_t c) {
    for (; *s; ++s, x += 6 * sc) {
        unsigned ch = (unsigned char)*s;
        if (ch < 0x20 || ch > 0x7E) ch = '?';
        const uint8_t* g = FONT5x7[ch - 0x20];
        for (int col = 0; col < 5; ++col)
            for (int row = 0; row < 7; ++row)
                if (g[col] & (1 << row)) fill(x + col * sc, y + row * sc, sc, sc, c);
    }
}

void Canvas::textCenter(int cx, int y, const char* s, int sc, uint16_t c) {
    text(cx - textWidth(s, sc) / 2, y, s, sc, c);
}

void Canvas::textRight(int rx, int y, const char* s, int sc, uint16_t c) {
    text(rx - textWidth(s, sc), y, s, sc, c);
}

void Canvas::seg7(int x, int y, int w, int h, int t, int d, uint16_t on, uint16_t off) {
    static const uint8_t MAP[10] = {0x3F, 0x06, 0x5B, 0x4F, 0x66, 0x6D, 0x7D, 0x07, 0x7F, 0x6F};
    uint8_t m = (d >= 0 && d <= 9) ? MAP[d] : 0;
    int h2 = h / 2;
    struct R { int x, y, w, h; } seg[7] = {
        {x + t, y, w - 2 * t, t},                    // a
        {x + w - t, y + t, t, h2 - t},               // b
        {x + w - t, y + h2, t, h2 - t},              // c
        {x + t, y + h - t, w - 2 * t, t},            // d
        {x, y + h2, t, h2 - t},                      // e
        {x, y + t, t, h2 - t},                       // f
        {x + t, y + h2 - t / 2, w - 2 * t, t},       // g
    };
    for (int i = 0; i < 7; ++i)
        fill(seg[i].x, seg[i].y, seg[i].w, seg[i].h, (m >> i) & 1 ? on : off);
}

void Canvas::poly(const int* xs, const int* ys, int n, uint16_t c, bool closed) {
    for (int i = 0; i + 1 < n; ++i) line(xs[i], ys[i], xs[i + 1], ys[i + 1], c);
    if (closed && n > 2) line(xs[n - 1], ys[n - 1], xs[0], ys[0], c);
}

void rotatePts(const float (*p)[2], int n, float ox, float oy, float deg, int* xs, int* ys) {
    float a = deg * 3.14159265f / 180.0f, ca = cosf(a), sa = sinf(a);
    for (int i = 0; i < n; ++i) {
        float x = p[i][0] * ca - p[i][1] * sa;
        float y = p[i][0] * sa + p[i][1] * ca;
        xs[i] = (int)lroundf(ox + x);
        ys[i] = (int)lroundf(oy - y);
    }
}

void Canvas::dim(uint8_t level) {
    if (level >= 255) return;
    for (int i = 0; i < W * H; ++i) {
        uint16_t p = buf[i];
        uint16_t r = ((p >> 11) & 0x1F) * level / 255;
        uint16_t g = ((p >> 5) & 0x3F) * level / 255;
        uint16_t b = (p & 0x1F) * level / 255;
        buf[i] = (uint16_t)((r << 11) | (g << 5) | b);
    }
}

}  // namespace oc
