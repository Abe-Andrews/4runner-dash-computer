#include <math.h>
#include <stdio.h>

#include "games.h"
#include "sound.h"

namespace oc {

static const float G = 20.0f;       // px/s^2 down
static const float THRUST = 46.0f;  // px/s^2 at full power
static const float SAFE_VY = 24.0f, SAFE_VX = 14.0f, SAFE_ANGLE = 15.0f;

void TiltLander::begin(uint32_t now, const VehicleData& d) {
    st_ = Title;
    stateT_ = last_ = now;
    seed_ ^= now * 2654435761u;
    rollZero_ = d.roll_deg;
}

void TiltLander::newRound(const VehicleData& d) {
    // jagged terrain with one flat pad
    padMult_ = 1 + (int)(rand32() % 3);  // x1..x3: narrower pads pay more
    int padLen = padMult_ == 3 ? 2 : padMult_ == 2 ? 3 : 4;
    pad_ = 2 + (int)(rand32() % (NPTS - padLen - 4));
    int h = 190;
    for (int i = 0; i < NPTS; ++i) {
        h += (int)(rand32() % 41) - 20;
        if (h < 120) h = 120;
        if (h > 228) h = 228;
        ty_[i] = h;
    }
    for (int i = pad_ + 1; i <= pad_ + padLen; ++i) ty_[i] = ty_[pad_];
    x_ = 30.0f + randf() * 260.0f;
    y_ = 40;
    vx_ = (randf() - 0.5f) * 20.0f;
    vy_ = 0;
    angle_ = 0;
    fuel_ = 100;
    engine_ = false;
    throttle_ = 0;
    rollZero_ = d.roll_deg;
    st_ = Fly;
}

float TiltLander::groundAt(float x) const {
    if (x <= 0) return (float)ty_[0];
    if (x >= (NPTS - 1) * 10) return (float)ty_[NPTS - 1];
    int i = (int)(x / 10);
    float t = (x - i * 10) / 10.0f;
    return ty_[i] + (ty_[i + 1] - ty_[i]) * t;
}

void TiltLander::turn(int dir) {
    if (st_ == Title) { tiltMode_ = !tiltMode_; snd::click(); return; }
    if (st_ != Fly) return;
    if (tiltMode_) {
        throttle_ += dir;
        if (throttle_ < 0) throttle_ = 0;
        if (throttle_ > 10) throttle_ = 10;
    } else {
        angle_ += dir * 15.0f;
        if (angle_ > 90) angle_ = 90;
        if (angle_ < -90) angle_ = -90;
    }
}

void TiltLander::press(uint32_t now) {
    switch (st_) {
    case Title:
        score_ = 0;
        round_ = 1;
        { VehicleData d{}; d.roll_deg = roll_; newRound(d); }
        rollZero_ = roll_;
        snd::select();
        break;
    case Fly:
        if (!tiltMode_) engine_ = !engine_;
        break;
    case Landed:
        if (now - stateT_ > 800) {
            ++round_;
            VehicleData d{}; d.roll_deg = roll_;
            newRound(d);
            rollZero_ = roll_;
        }
        break;
    case Crashed:
        if (now - stateT_ > 1000) { st_ = Title; stateT_ = now; }
        break;
    }
}

void TiltLander::update(uint32_t now, const VehicleData& d) {
    float dt = (now - last_) / 1000.0f;
    last_ = now;
    if (dt > 0.05f) dt = 0.05f;
    roll_ = d.roll_deg;
    if (st_ != Fly) return;

    float power;
    if (tiltMode_) {
        // amplify the truck's roll: 1 degree of truck = 3 degrees of ship
        angle_ = (roll_ - rollZero_) * 3.0f;
        if (angle_ > 60) angle_ = 60;
        if (angle_ < -60) angle_ = -60;
        power = throttle_ / 10.0f;
    } else {
        power = engine_ ? 1.0f : 0.0f;
    }
    if (fuel_ <= 0) { power = 0; fuel_ = 0; }
    fuel_ -= power * dt * 14.0f;

    float a = angle_ * 3.14159265f / 180.0f;
    vx_ += sinf(a) * THRUST * power * dt;
    vy_ += (G - cosf(a) * THRUST * power) * dt;
    x_ += vx_ * dt;
    y_ += vy_ * dt;
    if (x_ < 0) x_ += W;
    if (x_ >= W) x_ -= W;
    if (y_ < 10) { y_ = 10; vy_ = 0; }

    float feet = y_ + 8;
    float gl = groundAt(x_ - 7), gr = groundAt(x_ + 7);
    if (feet >= gl || feet >= gr) {
        int padLen = padMult_ == 3 ? 2 : padMult_ == 2 ? 3 : 4;
        float px0 = pad_ * 10.0f, px1 = (pad_ + padLen) * 10.0f;
        bool onPad = x_ - 7 >= px0 && x_ + 7 <= px1;
        bool gentle = fabsf(vy_) <= SAFE_VY && fabsf(vx_) <= SAFE_VX && fabsf(angle_) <= SAFE_ANGLE;
        stateT_ = now;
        if (onPad && gentle) {
            lastPoints_ = (50 + (int)fuel_) * padMult_;
            score_ += lastPoints_;
            if (score_ > hi_) hi_ = score_;
            y_ = ty_[pad_] - 8.0f;
            st_ = Landed;
            snd::win();
        } else {
            if (score_ > hi_) hi_ = score_;
            st_ = Crashed;
            snd::boom();
            snd::lose();
        }
    }
}

static void drawShip(Canvas& c, float x, float y, float angle, float flame, uint16_t col_, uint32_t now) {
    static const float body[6][2] = {{-6, -2}, {-6, 4}, {-3, 8}, {3, 8}, {6, 4}, {6, -2}};
    static const float legs[4][2] = {{-6, -2}, {-9, -8}, {6, -2}, {9, -8}};
    int xs[6], ys[6];
    rotatePts(body, 6, x, y, -angle, xs, ys);
    c.poly(xs, ys, 6, col_);
    int lx[4], ly[4];
    rotatePts(legs, 4, x, y, -angle, lx, ly);
    c.line(lx[0], ly[0], lx[1], ly[1], col_);
    c.line(lx[2], ly[2], lx[3], ly[3], col_);
    if (flame > 0) {
        float len = 4 + flame * (10 + (now / 40) % 5);
        const float f[3][2] = {{-3, -3}, {0, -3 - len}, {3, -3}};
        int fx[3], fy[3];
        rotatePts(f, 3, x, y, -angle, fx, fy);
        c.poly(fx, fy, 3, col::amber, false);
    }
}

void TiltLander::draw(Canvas& c, uint32_t now) {
    c.clear(col::black);
    for (int i = 0; i < 40; ++i) {  // stars
        uint32_t h = i * 2654435761u;
        c.px((int)(h % W), 26 + (int)((h >> 9) % 100), (i % 3) ? col::grey : col::white);
    }
    int padLen = padMult_ == 3 ? 2 : padMult_ == 2 ? 3 : 4;
    for (int i = 0; i + 1 < NPTS; ++i) {
        bool pad = i >= pad_ && i < pad_ + padLen;
        c.line(i * 10, ty_[i], (i + 1) * 10, ty_[i + 1], pad ? col::yellow : col::white);
        if (pad) c.line(i * 10, ty_[i] + 1, (i + 1) * 10, ty_[i + 1] + 1, col::yellow);
    }
    char buf[32];
    if (st_ != Title) {
        snprintf(buf, sizeof buf, "X%d", padMult_);
        c.textCenter(pad_ * 10 + padLen * 5, ty_[pad_] + 5, buf, 1, col::yellow);
    }

    // HUD
    snprintf(buf, sizeof buf, "%05d", score_);
    c.text(6, 4, buf, 2, col::white);
    snprintf(buf, sizeof buf, "HI %d", hi_);
    c.text(6, 22, buf, 1, col::grey);
    c.text(100, 4, "FUEL", 1, col::grey);
    c.rect(100, 13, 60, 8, col::grey);
    c.fill(102, 15, (int)(56 * fuel_ / 100), 4, fuel_ < 20 ? col::red : col::amber);
    bool vyOk = fabsf(vy_) <= SAFE_VY, vxOk = fabsf(vx_) <= SAFE_VX;
    snprintf(buf, sizeof buf, "VS %d", (int)(-vy_));
    c.text(172, 4, buf, 1, vyOk ? col::green : col::red);
    snprintf(buf, sizeof buf, "HS %d", (int)vx_);
    c.text(172, 14, buf, 1, vxOk ? col::green : col::red);
    c.textRight(314, 4, tiltMode_ ? "TILT" : "KNOB", 1, col::cyan);
    if (tiltMode_) {
        c.rect(264, 14, 50, 7, col::grey);
        c.fill(266, 16, throttle_ * 46 / 10, 3, col::amber);
    }

    float flame = 0;
    if (st_ == Fly && fuel_ > 0) flame = tiltMode_ ? throttle_ / 10.0f : (engine_ ? 1.0f : 0.0f);
    if (st_ != Title && st_ != Crashed) drawShip(c, x_, y_, angle_, flame, col::white, now);

    bool blink = (now / 400) % 2;
    switch (st_) {
    case Title:
        c.textCenter(160, 50, "TILT LANDER", 3, col::white);
        c.textCenter(160, 84, tiltMode_ ? "< TILT MODE >" : "< KNOB MODE >", 2, col::cyan);
        c.textCenter(160, 106, tiltMode_ ? "TRUCK ROLL STEERS, KNOB = THROTTLE"
                                         : "KNOB ROTATES, PRESS = ENGINE", 1, col::grey);
        if (blink) c.textCenter(160, 124, "PRESS TO START", 2, col::amber);
        break;
    case Landed:
        c.textCenter(160, 60, "THE EAGLE HAS PARKED", 2, col::green);
        snprintf(buf, sizeof buf, "+%d", lastPoints_);
        c.textCenter(160, 84, buf, 3, col::yellow);
        if (blink) c.textCenter(160, 112, "PRESS FOR NEXT", 1, col::amber);
        break;
    case Crashed: {
        // debris
        for (int i = 0; i < 10; ++i) {
            float a = i * 0.628f + (now - stateT_) * 0.0005f;
            float r = (now - stateT_) * 0.03f;
            if (r > 30) r = 30;
            c.px((int)(x_ + cosf(a) * r), (int)(y_ - fabsf(sinf(a)) * r), col::amber);
        }
        c.textCenter(160, 60, "CRASHED", 4, col::red);
        if (blink) c.textCenter(160, 100, "PRESS", 1, col::amber);
        break;
    }
    default:
        break;
    }
}

void TiltLander::drawIcon(Canvas& c, int cx, int cy) const {
    c.line(cx - 30, cy + 20, cx - 12, cy + 12, col::white);
    c.line(cx - 12, cy + 12, cx + 12, cy + 12, col::yellow);
    c.line(cx + 12, cy + 12, cx + 30, cy + 22, col::white);
    drawShip(c, (float)cx, (float)cy - 8, 0, 0.6f, col::white, 0);
}

}  // namespace oc
