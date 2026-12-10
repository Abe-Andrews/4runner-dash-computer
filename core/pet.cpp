#include "pet.h"

#include <math.h>
#include <stdio.h>

#include "sound.h"
#include "theme.h"

namespace oc {

// ------------------------------------------------------------- sprites ----
// Bailey, a cream Lab. O outline, W fur, C cream shade, T tan (ear edges, brows),
// K eyes, N rosy nose, plus the famous nub on top of her head, F freckles, L black collar, B light-blue paw tag, . clear
static const int DOG_W = 24, DOG_H = 24;
static const char* const DOG[DOG_H] = {
    "..........OWWO..........",  // her nub (the bump on top of her head)
    ".......OOOOWWOOOO.......",
    "......OWWWWWWWWWWO......",
    "....OOWWWWWWWWWWWWOO....",
    "...OTCOWTTWWWWTTWOCTO...",
    "...OTCOWWKWWWWKWWOCTO...",
    "...OTCOWWKWWWWKWWOCTO...",
    "...OTCOWWWWWWWWWWOCTO...",
    "...OTCOWWWWNNWWWWOCTO...",
    "....OTOWFWWNNWWFWOTO....",
    ".....OOWWWOWWOWWWOO.....",
    ".......OWWWWWWWWO.......",
    ".......OLLLLLLLLO.......",
    "......OWWWWBBWWWWO......",
    ".....OWWWWWWWWWWWWO.....",
    ".....OWWWWWWWWWWWWO.....",
    "....OWWWWWWWWWWWWWWO....",
    "....OWWWWWWWWWWWWWWO....",
    "....OWWCWWWWWWWWCWWO....",
    "....OWWCWWWWWWWWCWWO....",
    "....OWWCWWWWWWWWCWWO....",
    "...OWWWOWWWWWWWWOWWWO...",
    "...OWWWOOWWWWWWOOWWWO...",
    "...OOOOO.OOOOOO.OOOOO...",
};

// Duck facing left. G head, Y beak, N neck ring, R chest, D body.
static const int DUCK_W = 12, DUCK_H = 10;
static const char* const DUCK[DUCK_H] = {
    "..OOO.......",
    ".OGGGO......",
    "YOGKGO......",
    "YYGGGO......",
    ".ONNO..OOO..",
    ".ORRDDDDDDO.",
    "ORRRDDDDDDDO",
    "ORRDDDDDDDO.",
    ".ODDDDDDDO..",
    "..OOOOOOO...",
};

static const uint16_t FUR = rgb(246, 242, 232), CREAM = rgb(222, 206, 172), OUTL = rgb(120, 104, 84);
static const uint16_t PINK = rgb(255, 120, 150), TAN = rgb(214, 170, 112), NOSE = rgb(184, 104, 92);
static const uint16_t FRECKLE = rgb(206, 176, 146), COLLAR = rgb(30, 30, 36), TAG = rgb(86, 186, 248);

static uint16_t dogColor(char ch) {
    switch (ch) {
    case 'O': return OUTL;
    case 'W': return FUR;
    case 'C': return CREAM;
    case 'K': return col::black;
    case 'P': return PINK;
    case 'T': return TAN;
    case 'N': return NOSE;
    case 'F': return FRECKLE;
    case 'L': return COLLAR;
    case 'B': return TAG;
    default:  return 1;  // 1 = transparent marker
    }
}

static uint16_t duckColor(char ch, bool rubber) {
    if (rubber) {
        switch (ch) {
        case 'O': return rgb(150, 110, 0);
        case 'Y': return rgb(255, 120, 20);
        case 'K': return col::black;
        case '.': return 1;
        default:  return rgb(255, 215, 40);
        }
    }
    switch (ch) {
    case 'O': return rgb(40, 40, 40);
    case 'G': return rgb(20, 140, 60);
    case 'Y': return rgb(255, 170, 30);
    case 'K': return col::black;
    case 'N': return col::white;
    case 'R': return rgb(120, 60, 30);
    case 'D': return rgb(150, 150, 140);
    default:  return 1;
    }
}

template <typename F>
static void blit(Canvas& c, const char* const* rows, int w, int h, int x, int y, int s, bool flip, F colorOf,
                 int maxRow = 1 << 20) {
    for (int r = 0; r < h && r < maxRow; ++r)
        for (int q = 0; q < w; ++q) {
            uint16_t col_ = colorOf(rows[r][flip ? w - 1 - q : q]);
            if (col_ != 1) c.fill(x + q * s, y + r * s, s, s, col_);
        }
}

static void drawDuck(Canvas& c, int x, int y, int s, bool flip, bool rubber) {
    blit(c, DUCK, DUCK_W, DUCK_H, x, y, s, flip, [rubber](char ch) { return duckColor(ch, rubber); });
}

static void heart(Canvas& c, int x, int y, uint16_t col_) {
    c.fill(x + 1, y, 3, 2, col_); c.fill(x + 6, y, 3, 2, col_);
    c.fill(x, y + 2, 10, 3, col_);
    c.fill(x + 1, y + 5, 8, 2, col_);
    c.fill(x + 3, y + 7, 4, 2, col_);
    c.fill(x + 4, y + 9, 2, 1, col_);
}

// ------------------------------------------------------------- logic ------
const char* Pet::mood() const {
    if (anim_ == AN_NAP) return "SLEEPING";
    float m = food < fun ? (food < energy ? food : energy) : (fun < energy ? fun : energy);
    if (m < 20) return food <= fun && food <= energy ? "HUNGRY" : fun <= energy ? "BORED" : "SLEEPY";
    if (m > 70) return "HAPPY";
    return "CONTENT";
}

void Pet::turn(int dir) {
    sel_ = (sel_ + dir + ACT_COUNT) % ACT_COUNT;
    snd::click();
}

void Pet::press(uint32_t now) {
    if (anim_ == AN_NAP) { anim_ = AN_IDLE; snd::tone(880, 40); return; }  // wake up
    if (anim_ != AN_IDLE) return;
    animT_ = now;
    switch (sel_) {
    case ACT_FEED:
        anim_ = AN_FEED;
        food += 35; if (food > 100) food = 100;
        snd::tone(660, 40); snd::tone(0, 30); snd::tone(660, 40);
        break;
    case ACT_FETCH:
        if (energy < 10) { anim_ = AN_IDLE; snd::tone(220, 120); return; }  // too tired
        anim_ = AN_FETCH;
        snd::tone(900, 30); snd::tone(1200, 30);
        break;
    case ACT_PET:
        anim_ = AN_PET;
        fun += 8; if (fun > 100) fun = 100;
        break;
    case ACT_NAP:
        anim_ = AN_NAP;
        break;
    }
}

void Pet::update(uint32_t now, const VehicleData& d) {
    float dt = last_ ? (now - last_) / 1000.0f : 0;
    last_ = now;
    if (dt > 1.0f) dt = 1.0f;

    (void)d;
    // drift: ~1 point every few minutes
    food -= dt / 240.0f;
    if (anim_ == AN_NAP) energy += dt / 6.0f;
    else energy -= dt / 300.0f;
    fun -= dt / 180.0f;

    uint32_t t = now - animT_;
    if (anim_ == AN_FEED && t > 2500) anim_ = AN_IDLE;
    if (anim_ == AN_PET && t > 2000) anim_ = AN_IDLE;
    if (anim_ == AN_FETCH) {
        if (t > 3600) {
            anim_ = AN_IDLE;
            fun += 25;
            energy -= 8;
        }
    }
    if (anim_ == AN_NAP && energy >= 100) anim_ = AN_IDLE;

    if (food < 0) food = 0;
    if (fun < 0) fun = 0;
    if (energy < 0) energy = 0;
    if (food > 100) food = 100;
    if (fun > 100) fun = 100;
    if (energy > 100) energy = 100;

    if (now > nextWoof_) {
        nextWoof_ = now + 9000 + (now % 7000);
        if (anim_ == AN_IDLE) woofT_ = now;
    }
}

// ------------------------------------------------------------- drawing ----
void Pet::drawDog(Canvas& c, int x, int y, uint32_t now, bool happy, bool sad, bool eyesClosed, bool duckInMouth, int s) {
    blit(c, DOG, DOG_W, DOG_H, x, y, s, false, dogColor);
    c.fill(x + 11 * s, y, 2 * s, s / 2, OUTL);        // top edge of her nub (half a pixel down)
    c.fill(x + 11 * s, y + s / 2, s, s / 2, CREAM);   // a little shading so it reads as a bump
    // tail
    bool wagFast = happy || anim_ == AN_PET;
    int phase = sad ? 0 : (int)((now / (wagFast ? 110 : 260)) % 2);
    int tx = x + 20 * s, ty = y + 19 * s;
    if (sad) { c.fill(tx, ty + 2 * s, 3 * s, s, OUTL); c.fill(tx, ty + 2 * s, 2 * s, s, FUR); }
    else if (phase) { c.fill(tx, ty - s, s, 2 * s, FUR); c.fill(tx + s, ty - 2 * s, s, 2 * s, FUR); c.fill(tx + 2 * s, ty - 3 * s, s, 2 * s, CREAM); }
    else { c.fill(tx, ty, 2 * s, s, FUR); c.fill(tx + 2 * s, ty - s, s, s, FUR); c.fill(tx + 3 * s, ty - s, s, s, CREAM); }
    // eyes
    if (eyesClosed) {
        c.fill(x + 9 * s, y + 5 * s, s, 2 * s, FUR); c.fill(x + 14 * s, y + 5 * s, s, 2 * s, FUR);
        c.fill(x + 8 * s, y + 6 * s, 3 * s, s / 2 + 1, col::black);
        c.fill(x + 13 * s, y + 6 * s, 3 * s, s / 2 + 1, col::black);
    } else {
        c.fill(x + 9 * s, y + 5 * s, s / 2, s / 2, col::white);  // eye shine
        c.fill(x + 14 * s, y + 5 * s, s / 2, s / 2, col::white);
    }
    if (sad) {  // worried brows
        c.fill(x + 8 * s, y + 4 * s, 2 * s, s, FUR);  // tilt the tan brows up in the middle
        c.fill(x + 14 * s, y + 4 * s, 2 * s, s, FUR);
        c.fill(x + 8 * s, y + 4 * s + s / 2, s, s / 2, TAN); c.fill(x + 9 * s, y + 4 * s, s, s / 2, TAN);
        c.fill(x + 15 * s, y + 4 * s + s / 2, s, s / 2, TAN); c.fill(x + 14 * s, y + 4 * s, s, s / 2, TAN);
    }
    // tongue when happy (pant)
    if (happy && !duckInMouth) {
        int pant = (now / 300) % 2;
        c.fill(x + 11 * s, y + 11 * s, 2 * s, (2 + pant) * s, PINK);
        c.fill(x + 11 * s + s / 2, y + 11 * s, s / 3 + 1, (1 + pant) * s, rgb(220, 80, 110));
    }
    if (duckInMouth) drawDuck(c, x + 7 * s, y + 9 * s, s / 2 > 0 ? s / 2 + 1 : 1, false, true);
}

void Pet::drawScene(Canvas& c, uint32_t now, int hour) {
    bool day = hour >= 7 && hour < 19;
    // sky
    if (day) c.fill(0, 30, W, 166, rgb(8, 22, 44));
    for (int i = 0; i < 18 && !day; ++i) {
        uint32_t h = i * 2654435761u;
        c.px((int)(h % W), 34 + (int)((h >> 9) % 80), col::grey);
    }
    if (day) c.fillCircle(176, 58, 12, rgb(255, 210, 80));
    else { c.fillCircle(176, 58, 11, rgb(230, 230, 210)); c.fillCircle(170, 54, 10, col::black); }
    // ground + pond
    c.fill(0, 196, W, 44, rgb(18, 52, 22));
    for (int x = 4; x < W; x += 13) c.line(x, 196, x + 2, 191, rgb(40, 110, 46));
    int pcx = 262, pcy = 212, rx = 54, ry = 13;
    for (int yy = -ry; yy <= ry; ++yy) {
        int half = (int)(rx * sqrtf(1.0f - (float)(yy * yy) / (ry * ry)));
        c.fill(pcx - half, pcy + yy, 2 * half, 1, rgb(24, 70, 130));
    }
    for (int k = 0; k < 3; ++k) {  // ripples
        int rxp = pcx - 30 + k * 26 + (int)(4 * sinf(now / 700.0f + k));
        c.fill(rxp, pcy + 4 - k * 3, 8, 1, rgb(80, 140, 200));
    }
    // two mallards paddling back and forth
    for (int k = 0; k < 2; ++k) {
        float ph = now / (2600.0f + k * 900) + k * 2.0f;
        int dx = (int)(30 * sinf(ph));
        bool facingRight = cosf(ph) > 0;
        int bob = (int)((now / 400 + k) % 2);
        drawDuck(c, pcx - 12 + dx + k * 18 - 20, pcy - 22 + k * 6 + bob, 2, facingRight, false);
    }
}

void Pet::draw(Canvas& c, uint32_t now, bool interactive, int hour) {
    const Theme& T = theme();
    bool happy = food > 60 && fun > 60 && energy > 30;
    bool sad = food < 20 || fun < 20;
    char buf[24];

    {
        drawScene(c, now, hour);
        int dx = 40, dy = 100;
        uint32_t t = now - animT_;
        bool closed = anim_ == AN_NAP || (now % 4200) < 140;
        bool duckInMouth = false;
        int bounce = 0;

        if (anim_ == AN_FETCH) {
            int duckX = -100, duckY = 0;
            if (t < 600) {  // throw
                float u = t / 600.0f;
                duckX = 100 + (int)(140 * u);
                duckY = 130 - (int)(90 * sinf(u * 3.14159f)) + (int)(50 * u);
            } else if (t < 1600) {  // run to it
                duckX = 240; duckY = 180;
                dx = 40 + (int)(150 * (t - 600) / 1000.0f);
                bounce = ((t / 120) % 2) * 4;
            } else if (t < 2000) {
                dx = 190;
                duckInMouth = true;
            } else if (t < 3200) {  // trot back
                dx = 190 - (int)(150 * (t - 2000) / 1200.0f);
                bounce = ((t / 120) % 2) * 4;
                duckInMouth = true;
            } else {
                duckX = 132; duckY = 182;
            }
            if (duckX > -100) drawDuck(c, duckX, duckY, 1, false, true);
        }
        if (anim_ == AN_FEED) bounce = ((t / 250) % 2) * 3;
        drawDog(c, dx, dy - bounce, now, happy || anim_ == AN_PET || anim_ == AN_FETCH, sad && anim_ == AN_IDLE, closed, duckInMouth, 4);
        if (anim_ == AN_FEED) {  // her bowl, in front of her paws
            c.fill(62, 182, 76, 14, rgb(200, 60, 60));
            c.fill(58, 178, 84, 5, rgb(150, 100, 50));
            c.textCenter(100, 186, "BAILEY", 1, col::white);
        }

        if (anim_ == AN_PET) {
            for (int i = 0; i < 3; ++i) {
                int hy = 100 - (int)((t + i * 300) % 1200) / 24;
                heart(c, 70 + i * 22, hy, col::red);
            }
        }
        if (anim_ == AN_NAP) {
            for (int i = 0; i < 3; ++i) {
                int zy = 96 - (int)((now / 30 + i * 20) % 60);
                c.text(140 + i * 12, zy, "Z", 1 + i % 2, col::cyan);
            }
        } else if (anim_ == AN_IDLE) {
            // speech bubble: what does she want?
            const char* want = nullptr;
            if (food < 25) want = "FOOD?";
            else if (fun < 25) want = "DUCK?";
            else if (energy < 20) want = "NAP?";
            else if (now - woofT_ < 1200) want = "WOOF!";
            if (want) {
                int bw = c.textWidth(want, 2) + 14;
                c.fill(140, 74, bw, 24, col::white);
                c.fill(136, 92, 8, 6, col::white);
                c.text(147, 79, want, 2, col::black);
            }
        }
    }

    // stats
    const char* names[3] = {"FOOD", "FUN", "NRG"};
    float vals[3] = {food, fun, energy};
    for (int i = 0; i < 3; ++i) {
        int y = 34 + i * 11;
        c.text(206, y, names[i], 1, col::white);
        c.rect(234, y, 76, 8, T.line);
        uint16_t bc = vals[i] < 20 ? T.crit : vals[i] < 45 ? T.warn : T.ok;
        c.fill(236, y + 2, (int)(72 * vals[i] / 100), 4, bc);
    }
    snprintf(buf, sizeof buf, "%s", mood());
    c.text(10, 36, buf, 2, sad ? T.warn : T.ok);

    if (interactive) {
        static const char* ACT[ACT_COUNT] = {"FEED", "FETCH", "PET", "NAP"};
        c.fill(0, 222, W, 18, col::black);
        for (int i = 0; i < ACT_COUNT; ++i) {
            int x = 10 + i * 76;
            bool s = i == sel_;
            if (s) c.fill(x, 223, 72, 15, T.title);
            c.textCenter(x + 36, 227, ACT[i], 1, s ? col::black : T.text);
        }
    }
}

}  // namespace oc
