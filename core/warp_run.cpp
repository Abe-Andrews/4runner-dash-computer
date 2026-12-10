#include "warp_run.h"

#include <math.h>
#include <stdio.h>

#include "sound.h"

namespace oc {

// Tunnel geometry: near frame fills the screen under the HUD, far frame is a
// small window in the middle. d=0 is the near frame, d=1 the far one.
static const int NX0 = 8, NY0 = 44, NX1 = 312, NY1 = 236;
static const int FX0 = 142, FY0 = 128, FX1 = 178, FY1 = 152;

static float persp(float d) { return (1.0f - d) / (1.0f + 4.0f * d); }

void WarpRun::rectAt(float d, int& x0, int& y0, int& x1, int& y1) const {
    float f = persp(d);
    x0 = (int)(FX0 + (NX0 - FX0) * f);
    y0 = (int)(FY0 + (NY0 - FY0) * f);
    x1 = (int)(FX1 + (NX1 - FX1) * f);
    y1 = (int)(FY1 + (NY1 - FY1) * f);
}

void WarpRun::lanePoint(int lane, float d, int& x, int& y) const {
    int x0, y0, x1, y1;
    rectAt(d, x0, y0, x1, y1);
    x = x0 + (int)((lane + 0.5f) * (x1 - x0) / LANES);
    y = y1;
}

void WarpRun::begin(uint32_t now, const VehicleData&) {
    st_ = Title;
    stateT_ = last_ = now;
    seed_ ^= now * 2654435761u;
}

void WarpRun::startLevel(uint32_t now) {
    for (auto& e : en_) e.on = false;
    for (auto& s : shots_) s.on = false;
    toSpawn_ = 8 + level_ * 2;
    nextSpawn_ = now + 1200;
    st_ = Playing;
    stateT_ = now;
}

void WarpRun::turn(int dir) {
    if (st_ != Playing && st_ != Clear) return;
    lane_ += dir;
    if (lane_ < 0) lane_ = 0;
    if (lane_ >= LANES) lane_ = LANES - 1;
}

void WarpRun::press(uint32_t now) {
    switch (st_) {
    case Title:
        score_ = 0; lives_ = 3; level_ = 1; lane_ = 3;
        startLevel(now);
        break;
    case Playing:
        for (auto& s : shots_)
            if (!s.on) { s = {true, lane_, 0.0f}; snd::shoot(); break; }
        break;
    case Over:
        if (now - stateT_ > 1000) { st_ = Title; stateT_ = now; }
        break;
    default:
        break;
    }
}

void WarpRun::update(uint32_t now, const VehicleData&) {
    float dt = (now - last_) / 1000.0f;
    last_ = now;
    if (dt > 0.05f) dt = 0.05f;
    ring_ += dt * (0.35f + 0.05f * level_);
    if (ring_ >= 1.0f) ring_ -= 1.0f;

    if (st_ == Clear && now - stateT_ > 2000) { ++level_; startLevel(now); }
    if (st_ != Playing) return;

    float speed = 0.16f + 0.035f * level_;

    for (auto& s : shots_) {
        if (!s.on) continue;
        s.d += 1.8f * dt;
        if (s.d > 1.0f) s.on = false;
    }

    for (auto& e : en_) {
        if (!e.on) continue;
        e.d -= speed * dt;
        // From level 2 on, enemies sometimes hop a lane on the way in.
        if (level_ >= 2 && (rand32() % 1000) < (uint32_t)(dt * 600)) {
            e.lane += (rand32() & 1) ? 1 : -1;
            if (e.lane < 0) e.lane = 0;
            if (e.lane >= LANES) e.lane = LANES - 1;
        }
        for (auto& s : shots_) {
            if (s.on && s.lane == e.lane && s.d >= e.d - 0.04f) {
                s.on = e.on = false;
                score_ += 100;
                snd::boom();
                break;
            }
        }
        if (e.on && e.d <= 0.0f) {
            e.on = false;
            if (e.lane == lane_) {
                hitFlash_ = now;
                snd::hurt();
                if (--lives_ <= 0) {
                    snd::lose();
                    st_ = Over;
                    stateT_ = now;
                    if (score_ > hi_) hi_ = score_;
                    return;
                }
            }
        }
    }

    if (toSpawn_ > 0 && now >= nextSpawn_) {
        for (auto& e : en_) {
            if (!e.on) {
                e = {true, (int)(rand32() % LANES), 1.0f};
                --toSpawn_;
                int gap = 1400 - 110 * level_;
                if (gap < 380) gap = 380;
                nextSpawn_ = now + gap + rand32() % 600;
                break;
            }
        }
    }

    bool any = false;
    for (auto& e : en_) any |= e.on;
    if (toSpawn_ == 0 && !any) {
        popupScore_ = 250 * level_;
        score_ += popupScore_;
        if (score_ > hi_) hi_ = score_;
        snd::win();
        st_ = Clear;
        stateT_ = now;
    }
}

void WarpRun::draw(Canvas& c, uint32_t now) {
    c.clear(col::black);

    // --- tunnel ---
    int x0, y0, x1, y1;
    for (int i = 0; i < 6; ++i) {
        float d = fmodf(i / 6.0f + 1.0f - ring_, 1.0f);
        rectAt(d, x0, y0, x1, y1);
        c.rect(x0, y0, x1 - x0 + 1, y1 - y0 + 1, col::greenDim);
    }
    int fx0, fy0, fx1, fy1, nx0, ny0, nx1, ny1;
    rectAt(1.0f, fx0, fy0, fx1, fy1);
    rectAt(0.0f, nx0, ny0, nx1, ny1);
    for (int l = 0; l <= LANES; ++l) {  // floor + ceiling lane lines
        int fx = fx0 + l * (fx1 - fx0) / LANES;
        int nx = nx0 + l * (nx1 - nx0) / LANES;
        c.line(fx, fy1, nx, ny1, col::greenDim);
        c.line(fx, fy0, nx, ny0, col::greenDim);
    }
    for (int k = 1; k < 4; ++k) {  // wall lines
        int fy = fy0 + k * (fy1 - fy0) / 4;
        int ny = ny0 + k * (ny1 - ny0) / 4;
        c.line(fx0, fy, nx0, ny, col::greenDim);
        c.line(fx1, fy, nx1, ny, col::greenDim);
    }
    c.rect(fx0, fy0, fx1 - fx0 + 1, fy1 - fy0 + 1, col::green);
    c.rect(nx0, ny0, nx1 - nx0 + 1, ny1 - ny0 + 1, col::green);
    // stars in the far window
    for (int i = 0; i < 6; ++i) {
        uint32_t h = (i * 2654435761u) ^ (now / 250);
        c.px(fx0 + 3 + (int)(h % (fx1 - fx0 - 6)), fy0 + 3 + (int)((h >> 8) % (fy1 - fy0 - 6)), col::white);
    }

    // --- enemies ---
    for (auto& e : en_) {
        if (!e.on) continue;
        int x, y;
        lanePoint(e.lane, e.d, x, y);
        int r = 2 + (int)(14 * persp(e.d));
        y -= r;
        c.line(x, y - r, x + r, y, col::red);
        c.line(x + r, y, x, y + r, col::red);
        c.line(x, y + r, x - r, y, col::red);
        c.line(x - r, y, x, y - r, col::red);
        c.line(x - r / 2, y, x + r / 2, y, col::amber);
    }
    // --- shots ---
    for (auto& s : shots_) {
        if (!s.on) continue;
        int ax, ay, bx, by;
        lanePoint(s.lane, s.d, ax, ay);
        lanePoint(s.lane, s.d + 0.06f, bx, by);
        c.line(ax, ay - 4, bx, by - 4, col::yellow);
        c.line(ax + 1, ay - 4, bx + 1, by - 4, col::yellow);
    }
    // --- player ---
    if (st_ == Playing || st_ == Clear) {
        int px, py;
        lanePoint(lane_, 0.0f, px, py);
        for (int t = 0; t < 2; ++t) {
            c.line(px, py - 20 + t, px - 13 + t, py - 1, col::yellow);
            c.line(px, py - 20 + t, px + 13 - t, py - 1, col::yellow);
        }
        c.line(px - 13, py - 1, px + 13, py - 1, col::yellow);
    }

    // --- HUD ---
    char buf[32];
    snprintf(buf, sizeof buf, "%05d", score_);
    c.text(8, 6, buf, 2, col::green);
    snprintf(buf, sizeof buf, "LEVEL %d", level_);
    c.text(8, 24, buf, 1, col::green);
    snprintf(buf, sizeof buf, "HI %d", hi_);
    c.textCenter(160, 6, buf, 2, col::green);
    for (int i = 0; i < lives_ && i < 5; ++i) {  // lives as little ships
        int x = 300 - i * 16, y = 20;
        c.line(x, y - 9, x - 6, y, col::yellow);
        c.line(x, y - 9, x + 6, y, col::yellow);
        c.line(x - 6, y, x + 6, y, col::yellow);
    }

    if (now - hitFlash_ < 300 && hitFlash_) {
        for (int t = 0; t < 4; ++t) c.rect(t, t, W - 2 * t, H - 2 * t, col::red);
    }

    bool blink = (now / 400) % 2;
    switch (st_) {
    case Title:
        c.fill(40, 88, 240, 74, col::black);
        c.rect(40, 88, 240, 74, col::green);
        c.textCenter(160, 98, "WARP RUN", 4, col::green);
        if (blink) c.textCenter(160, 138, "PRESS TO START", 2, col::amber);
        break;
    case Playing:
        if (now - stateT_ < 1500) c.textCenter(160, 110, level_ == 1 ? "GO!" : "LEVEL UP", 3, col::green);
        break;
    case Clear:
        c.textCenter(160, 100, "TUNNEL CLEAR", 3, col::white);
        snprintf(buf, sizeof buf, "+%d", popupScore_);
        c.textCenter(160, 130, buf, 2, col::yellow);
        break;
    case Over:
        c.fill(60, 92, 200, 60, col::black);
        c.rect(60, 92, 200, 60, col::red);
        c.textCenter(160, 102, "GAME OVER", 3, col::red);
        if (blink) c.textCenter(160, 132, "PRESS", 1, col::amber);
        break;
    }
}

void WarpRun::drawIcon(Canvas& c, int cx, int cy) const {
    for (int i = 0; i < 4; ++i) {
        int w = 8 + i * 9, h = 6 + i * 6;
        c.rect(cx - w, cy - h, 2 * w, 2 * h, i == 3 ? col::green : col::greenDim);
    }
    c.line(cx - 35, cy + 24, cx - 8, cy + 6, col::greenDim);
    c.line(cx + 35, cy + 24, cx + 8, cy + 6, col::greenDim);
    c.line(cx, cy + 10, cx - 6, cy + 20, col::yellow);
    c.line(cx, cy + 10, cx + 6, cy + 20, col::yellow);
    c.line(cx - 6, cy + 20, cx + 6, cy + 20, col::yellow);
}

}  // namespace oc
