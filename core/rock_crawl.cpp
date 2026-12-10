#include <math.h>
#include <stdio.h>

#include "games.h"
#include "sound.h"

namespace oc {

static const float DEG = 3.14159265f / 180.0f;
static const uint16_t DIRT = rgb(40, 27, 16);
static const uint16_t DIRT_TOP = rgb(200, 130, 60);

void RockCrawl::generate() {
    float h = 40;
    int i = 0;
    auto put = [&](float hv, bool rock) {
        if (i >= NCOL) return;
        if (hv < 10) hv = 10;
        if (hv > 140) hv = 140;
        h = hv;
        h_[i] = hv;
        rocky_[i] = rock;
        ++i;
    };
    for (int k = 0; k < 14; ++k) put(h, false);
    while (i < NCOL - 14) {
        float diff = (float)i / NCOL;  // 0..1, the trail gets harder
        int len;
        switch (rand32() % 4) {
        case 0:  // flat
            len = 5 + rand32() % 8;
            for (int k = 0; k < len; ++k) put(h, false);
            break;
        case 1: {  // hill
            len = 8 + rand32() % 12;
            float deg = 10 + randf() * (18 + 22 * diff);
            float dh = tanf(deg * DEG) * COLW * ((rand32() & 1) ? 1 : -1);
            if (h + dh * len > 130 || h + dh * len < 15) dh = -dh;
            for (int k = 0; k < len; ++k) put(h + dh, false);
            break;
        }
        case 2:  // rock garden
            len = 5 + rand32() % 8;
            for (int k = 0; k < len; ++k) put(h + (float)((int)(rand32() % 15) - 7), true);
            break;
        default: {  // ledge
            float step = (12 + randf() * (8 + 10 * diff)) * ((rand32() & 1) ? 1 : -1);
            if (h + step > 130 || h + step < 15) step = -step;
            put(h, true);
            put(h + step, true);
            for (int k = 0; k < 4; ++k) put(h, false);
            break;
        }
        }
    }
    while (i < NCOL) put(h, false);
}

float RockCrawl::heightAt(float x) const {
    if (x <= 0) return h_[0];
    int c = (int)(x / COLW);
    if (c >= NCOL - 1) return h_[NCOL - 1];
    float t = (x - c * COLW) / COLW;
    return h_[c] + (h_[c + 1] - h_[c]) * t;
}

bool RockCrawl::rockyAt(float x) const {
    int c = (int)(x / COLW);
    return c >= 0 && c < NCOL && rocky_[c];
}

float RockCrawl::slopeDeg() const {
    return atan2f(heightAt(x_ + WB) - heightAt(x_), (float)WB) / DEG;
}

void RockCrawl::begin(uint32_t now, const VehicleData&) {
    st_ = Title;
    last_ = now;
    seed_ ^= now * 2654435761u;
}

void RockCrawl::turn(int dir) {
    if (st_ != Drive) return;
    gear_ += dir;
    if (gear_ < -1) gear_ = -1;
    if (gear_ > 4) gear_ = 4;
}

void RockCrawl::press(uint32_t now) {
    switch (st_) {
    case Title:
        generate();
        x_ = 40; v_ = 0; damage_ = 0; gear_ = 0; low_ = false;
        camH_ = heightAt(x_);
        startT_ = now;
        st_ = Drive;
        snd::select();
        break;
    case Drive:
        low_ = !low_;
        snd::tone(low_ ? 300 : 500, 40);
        snd::tone(low_ ? 200 : 700, 40);
        break;
    default:
        if (now - endT_ > 1000) st_ = Title;
        break;
    }
}

void RockCrawl::update(uint32_t now, const VehicleData&) {
    float dt = (now - last_) / 1000.0f;
    last_ = now;
    if (dt > 0.05f) dt = 0.05f;
    if (st_ != Drive) return;

    float speedPer = low_ ? 11.0f : 28.0f;
    float maxClimb = low_ ? 50.0f : 24.0f;
    float target = gear_ * speedPer;
    float slope = slopeDeg();
    spinning_ = false;
    if (target > 0 && slope > maxClimb) { spinning_ = true; target = -6; }
    if (target < 0 && slope < -maxClimb) { spinning_ = true; target = 6; }
    float grav = 0;
    if (slope < -18) grav = -sinf(slope * DEG) * 70.0f * (low_ ? 0.25f : 1.0f);  // 4LO engine-brakes
    if (slope > 18 && gear_ == 0) grav = -sinf(slope * DEG) * 50.0f;
    float dv = target - v_, maxDv = 60.0f * dt;
    if (dv > maxDv) dv = maxDv;
    if (dv < -maxDv) dv = -maxDv;
    v_ += dv + grav * dt;
    x_ += v_ * dt;
    if (x_ < 0) { x_ = 0; v_ = 0; }
    wheelRot_ += v_ * dt / 7.0f;

    if ((rockyAt(x_) || rockyAt(x_ + WB)) && fabsf(v_) > 16) {
        damage_ += (fabsf(v_) - 16) * dt * 4.0f;
        if ((now / 120) % 3 == 0) snd::tone(90 + (now % 40), 15);
    }
    camH_ += (heightAt(x_) - camH_) * (dt * 4 > 1 ? 1 : dt * 4);

    if (fabsf(slope) > 58) { reason_ = "ROLLED IT"; st_ = Broken; }
    if (damage_ >= 100) { damage_ = 100; reason_ = "BROKE AN AXLE"; st_ = Broken; }
    if (st_ == Broken) { endT_ = now; snd::boom(); snd::lose(); return; }
    if (x_ + WB >= (NCOL - 8) * COLW) {
        int secs = (int)((now - startT_) / 1000);
        score_ = 6000 - secs * 40 - (int)damage_ * 20;
        if (score_ < 100) score_ = 100;
        if (score_ > hi_) hi_ = score_;
        endT_ = now;
        st_ = Finished;
        snd::win();
    }
}

void RockCrawl::draw(Canvas& c, uint32_t now) {
    c.clear(col::black);
    for (int i = 0; i < 25; ++i) {
        uint32_t h = i * 2654435761u;
        c.px((int)(h % W), 36 + (int)((h >> 9) % 70), col::grey);
    }
    char buf[32];
    if (st_ == Title) {
        // scenic backdrop
        for (int x = 0; x < W; ++x) {
            int y = 170 + (int)(18 * sinf(x * 0.03f) + 8 * sinf(x * 0.11f));
            c.fill(x, y, 1, H - y, DIRT);
            c.px(x, y, DIRT_TOP);
        }
        c.textCenter(160, 40, "ROCK CRAWL", 4, DIRT_TOP);
        c.textCenter(160, 82, "TURN = SPEED  R N 1 2 3 4", 1, col::white);
        c.textCenter(160, 96, "PRESS = SHIFT 2HI / 4LO", 1, col::white);
        c.textCenter(160, 110, "GO SLOW OVER ROCKS. DON'T ROLL IT.", 1, col::grey);
        if ((now / 400) % 2) c.textCenter(160, 134, "PRESS TO START", 2, col::amber);
        snprintf(buf, sizeof buf, "BEST %d", hi_);
        c.textCenter(160, 152, buf, 1, col::grey);
        return;
    }

    float camX = x_ - 80;
    auto sy = [&](float h) { return (int)(172 - (h - camH_)); };
    for (int sx = 0; sx < W; ++sx) {
        float wx = camX + sx;
        if (wx < 0) continue;
        float h = heightAt(wx);
        int y = sy(h);
        c.fill(sx, y, 1, H - y, DIRT);
        c.px(sx, y, rockyAt(wx) ? col::white : DIRT_TOP);
        c.px(sx, y + 1, rockyAt(wx) ? col::grey : DIRT_TOP);
    }
    // finish flag
    int fx = (int)((NCOL - 8) * COLW - camX);
    if (fx > -20 && fx < W + 20) {
        int fy = sy(h_[NCOL - 8]);
        c.line(fx, fy, fx, fy - 40, col::white);
        for (int r = 0; r < 3; ++r)
            for (int q = 0; q < 4; ++q)
                c.fill(fx + 1 + q * 5, fy - 40 + r * 5, 5, 5, ((r + q) & 1) ? col::white : col::black);
    }

    // truck
    float slope = slopeDeg();
    float rx = 80, ry = (float)sy(heightAt(x_)) - 7;
    float fxw = 80 + WB, fyw = (float)sy(heightAt(x_ + WB)) - 7;
    static const float body[7][2] = {{-10, 1}, {45, 1}, {45, 9}, {39, 11}, {32, 22}, {-8, 22}, {-10, 11}};
    static const float glass[4][2] = {{-5, 12}, {-5, 19}, {30, 19}, {35, 12}};
    int xs[7], ys[7];
    rotatePts(body, 7, rx, ry, slope, xs, ys);
    c.poly(xs, ys, 7, col::amber);
    rotatePts(glass, 4, rx, ry, slope, xs, ys);
    c.poly(xs, ys, 4, col::cyan, false);
    for (int w = 0; w < 2; ++w) {
        int wx = (int)(w ? fxw : rx), wy = (int)(w ? fyw : ry);
        c.circle(wx, wy, 7, col::white);
        c.circle(wx, wy, 6, col::white);
        for (int s = 0; s < 3; ++s) {
            float a = wheelRot_ + s * 2.094f;
            c.line(wx, wy, wx + (int)(cosf(a) * 5), wy + (int)(sinf(a) * 5), col::grey);
        }
    }

    // HUD
    int secs = (int)(((st_ == Drive ? now : endT_) - startT_) / 1000);
    snprintf(buf, sizeof buf, "%d:%02d", secs / 60, secs % 60);
    c.text(6, 4, buf, 2, col::white);
    c.text(80, 4, "DAMAGE", 1, col::grey);
    c.rect(80, 13, 70, 8, col::grey);
    c.fill(82, 15, (int)(66 * damage_ / 100), 4, damage_ > 70 ? col::red : col::yellow);
    static const char* GEARS[6] = {"R", "N", "1", "2", "3", "4"};
    for (int g = 0; g < 6; ++g) {
        bool sel = g - 1 == gear_;
        c.text(164 + g * 12, 8, GEARS[g], 1, sel ? col::amber : col::grey);
        if (sel) c.rect(162 + g * 12, 5, 9, 13, col::amber);
    }
    c.fill(246, 3, 32, 18, low_ ? col::amber : col::panel);
    c.textCenter(262, 8, low_ ? "4LO" : "2HI", 1, low_ ? col::black : col::white);
    snprintf(buf, sizeof buf, "%d%c", (int)lroundf(slope), 0x27);
    uint16_t sc = fabsf(slope) > 45 ? col::red : fabsf(slope) > 30 ? col::yellow : col::green;
    c.textRight(316, 8, buf, 1, sc);
    float prog = (x_ + WB) / ((NCOL - 8) * COLW);
    c.fill(6, 26, 308, 2, col::line);
    c.fill(6, 26, (int)(308 * (prog > 1 ? 1 : prog)), 2, col::amber);

    bool blink = (now / 300) % 2;
    if (st_ == Drive && spinning_ && blink) c.textCenter(160, 44, low_ ? "WHEELSPIN!" : "WHEELSPIN - TRY 4LO", 2, col::yellow);
    if (st_ == Finished) {
        c.textCenter(160, 50, "MADE IT!", 4, col::green);
        snprintf(buf, sizeof buf, "SCORE %d", score_);
        c.textCenter(160, 88, buf, 2, col::white);
    }
    if (st_ == Broken) {
        c.textCenter(160, 50, reason_, 3, col::red);
        c.textCenter(160, 84, "CALL A BUDDY WITH A WINCH", 1, col::white);
    }
}

void RockCrawl::drawIcon(Canvas& c, int cx, int cy) const {
    static const float body[7][2] = {{-10, 1}, {45, 1}, {45, 9}, {39, 11}, {32, 22}, {-8, 22}, {-10, 11}};
    int xs[7], ys[7];
    rotatePts(body, 7, cx - 16.0f, cy + 6.0f, 20, xs, ys);
    c.poly(xs, ys, 7, col::amber);
    c.circle(cx - 16, cy + 6, 6, col::white);
    c.circle(cx + 15, cy - 5, 6, col::white);
    c.line(cx - 34, cy + 13, cx - 8, cy + 13, DIRT_TOP);
    c.line(cx - 8, cy + 13, cx + 20, cy + 2, DIRT_TOP);
    c.line(cx + 20, cy + 2, cx + 34, cy + 2, DIRT_TOP);
}

}  // namespace oc
