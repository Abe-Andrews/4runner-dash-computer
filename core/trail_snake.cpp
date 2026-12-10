#include <stdio.h>

#include "games.h"
#include "sound.h"

namespace oc {

static const int DX[4] = {1, 0, -1, 0}, DY[4] = {0, 1, 0, -1};  // R D L U

void TrailSnake::begin(uint32_t now, const VehicleData&) {
    st_ = Title;
    stateT_ = now;
    seed_ ^= now * 2654435761u;
}

bool TrailSnake::occupied(int x, int y, bool includeTail) const {
    int n = includeTail ? len_ : len_ - 1;
    for (int i = 0; i < n; ++i) {
        int k = (head_ - i + MAXLEN) % MAXLEN;
        if (sx_[k] == x && sy_[k] == y) return true;
    }
    for (int r = 0; r < rocks_; ++r)
        if (rx_[r] == x && ry_[r] == y) return true;
    return false;
}

void TrailSnake::placeFood() {
    for (int tries = 0; tries < 500; ++tries) {
        int x = rand32() % COLS, y = rand32() % ROWS;
        if (!occupied(x, y, true)) { fx_ = x; fy_ = y; return; }
    }
}

void TrailSnake::reset(uint32_t now) {
    len_ = 4;
    head_ = 3;
    for (int i = 0; i < 4; ++i) { sx_[i] = (int8_t)(3 + i); sy_[i] = ROWS / 2; }
    dir_ = 0;
    pending_ = 0;
    eaten_ = score_ = rocks_ = 0;
    placeFood();
    nextStep_ = now + 400;
    st_ = Playing;
}

void TrailSnake::turn(int dir) {
    if (st_ != Playing || pending_ >= 2) return;
    pendingTurn_[pending_++] = dir;
}

void TrailSnake::press(uint32_t now) {
    switch (st_) {
    case Title: reset(now); snd::select(); break;
    case Playing: st_ = Paused; break;
    case Paused: st_ = Playing; nextStep_ = now + 300; break;
    case Over: if (now - stateT_ > 800) st_ = Title; break;
    }
}

void TrailSnake::update(uint32_t now, const VehicleData&) {
    if (st_ != Playing || now < nextStep_) return;
    int interval = 170 - len_ * 2;
    if (interval < 80) interval = 80;
    nextStep_ = now + interval;

    if (pending_) {
        dir_ = (dir_ + pendingTurn_[0] + 4) % 4;
        pendingTurn_[0] = pendingTurn_[1];
        --pending_;
    }
    int hx = sx_[head_] + DX[dir_], hy = sy_[head_] + DY[dir_];
    bool eat = hx == fx_ && hy == fy_;
    if (hx < 0 || hy < 0 || hx >= COLS || hy >= ROWS || occupied(hx, hy, eat)) {
        st_ = Over;
        stateT_ = now;
        if (score_ > hi_) hi_ = score_;
        snd::boom();
        snd::lose();
        return;
    }
    head_ = (head_ + 1) % MAXLEN;
    sx_[head_] = (int8_t)hx;
    sy_[head_] = (int8_t)hy;
    if (eat) {
        ++len_;
        ++eaten_;
        score_ += 10 + len_ / 4;
        snd::tone(1047, 30);
        snd::tone(1568, 40);
        if (eaten_ % 3 == 0 && rocks_ < MAXROCK) {  // a rock falls onto the trail
            for (int tries = 0; tries < 200; ++tries) {
                int x = rand32() % COLS, y = rand32() % ROWS;
                int ddx = x - hx, ddy = y - hy;
                if (ddx * ddx + ddy * ddy > 9 && !occupied(x, y, true) && !(x == fx_ && y == fy_)) {
                    rx_[rocks_] = x; ry_[rocks_] = y; ++rocks_;
                    break;
                }
            }
        }
        placeFood();
    }
}

static void drawCan(Canvas& c, int x, int y) {
    c.fill(x + 3, y + 4, 10, 11, col::red);
    c.fill(x + 5, y + 1, 6, 3, col::red);
    c.fill(x + 6, y + 2, 4, 1, col::black);
    c.line(x + 4, y + 6, x + 11, y + 13, col::black);
}

static void drawRock(Canvas& c, int x, int y) {
    const int xs[6] = {x + 2, x + 6, x + 12, x + 14, x + 10, x + 3};
    const int ys[6] = {y + 12, y + 4, y + 3, y + 11, y + 14, y + 14};
    c.poly(xs, ys, 6, col::grey);
    c.line(x + 6, y + 6, x + 9, y + 10, col::grey);
}

void TrailSnake::draw(Canvas& c, uint32_t now) {
    c.clear(col::black);
    const uint16_t trail = rgb(200, 130, 60), trailDim = rgb(110, 70, 30);
    char buf[32];
    snprintf(buf, sizeof buf, "%04d", score_);
    c.text(6, 6, buf, 2, col::white);
    snprintf(buf, sizeof buf, "HI %d", hi_);
    c.textRight(314, 10, buf, 1, col::grey);
    c.textCenter(160, 10, "TRAIL SNAKE", 1, trail);
    c.rect(0, OY - 2, W, ROWS * CELL + 4, col::line);

    if (st_ != Title) {
        for (int r = 0; r < rocks_; ++r) drawRock(c, rx_[r] * CELL, OY + ry_[r] * CELL);
        drawCan(c, fx_ * CELL, OY + fy_ * CELL);
        for (int i = len_ - 1; i >= 0; --i) {
            int k = (head_ - i + MAXLEN) % MAXLEN;
            uint16_t col_ = i == 0 ? col::yellow : (i % 2 ? trail : trailDim);
            c.fill(sx_[k] * CELL + 1, OY + sy_[k] * CELL + 1, CELL - 2, CELL - 2, col_);
        }
        int hk = head_;  // headlights
        int hx = sx_[hk] * CELL + CELL / 2, hy = OY + sy_[hk] * CELL + CELL / 2;
        c.fill(hx + DX[dir_] * 5 - 1 + DY[dir_] * 3, hy + DY[dir_] * 5 - 1 + DX[dir_] * 3, 3, 3, col::white);
        c.fill(hx + DX[dir_] * 5 - 1 - DY[dir_] * 3, hy + DY[dir_] * 5 - 1 - DX[dir_] * 3, 3, 3, col::white);
    }
    bool blink = (now / 400) % 2;
    switch (st_) {
    case Title:
        c.textCenter(160, 70, "TRAIL SNAKE", 4, trail);
        c.textCenter(160, 110, "TURN = STEER LEFT / RIGHT", 1, col::white);
        c.textCenter(160, 124, "GRAB FUEL. DODGE ROCKS.", 1, col::grey);
        drawCan(c, 120, 150); drawRock(c, 184, 150);
        if (blink) c.textCenter(160, 186, "PRESS TO START", 2, col::amber);
        break;
    case Paused:
        c.textCenter(160, 120, "PAUSED", 3, col::white);
        break;
    case Over:
        c.textCenter(160, 100, "END OF THE TRAIL", 2, col::red);
        if (blink) c.textCenter(160, 126, "PRESS", 1, col::amber);
        break;
    default: break;
    }
}

void TrailSnake::drawIcon(Canvas& c, int cx, int cy) const {
    const uint16_t trail = rgb(200, 130, 60);
    c.fill(cx - 28, cy + 8, 30, 8, trail);
    c.fill(cx - 6, cy - 12, 8, 24, trail);
    c.fill(cx - 6, cy - 12, 22, 8, trail);
    c.fill(cx + 10, cy - 12, 8, 8, col::yellow);
    drawCan(c, cx + 18, cy + 4);
}

}  // namespace oc
