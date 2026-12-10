// UI core: navigation, screens, alerts, toasts. Portable C++17, no Arduino.
//
// Navigation (one knob), never more than two clicks from anything:
//   HOME      turn = flip between your 1-3 favorite faces, press = open APPS
//   APPS      3x3 grid. turn = move, press = open, hold = back to HOME
//   an app    turn/press = do things in it, hold = back to APPS
//   a game    hold = back to the games menu
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "core_api.h"
#include "games.h"
#include "pet.h"
#include "gfx.h"
#include "sound.h"
#include "theme.h"
#include "trackers.h"
#include "vehicle.h"
#include "warp_run.h"

namespace oc {

static Canvas g_canvas;
static const char* BOOT_TITLE = "TRAILHEAD";
static const char* BOOT_SUB = "TRAIL COMPUTER";

// ---------------------------------------------------------------- gauges ---
enum GaugeId { G_COOLANT, G_TRANS, G_VOLTS, G_RPM, G_SPEED, G_INTAKE, G_COUNT };

struct GaugeDef {
    const char* name;
    const char* unit;
    float lo, hi, warn, crit, lowWarn, lowCrit;
    int decimals;
};

static const GaugeDef GAUGES[G_COUNT] = {
    {"COOLANT", "F", 100, 260, 220, 230, NAN, NAN, 0},
    {"TRANS", "F", 100, 260, 210, 230, NAN, NAN, 0},
    {"VOLTS", "V", 10, 16, 14.9f, 15.3f, 12.2f, 11.8f, 1},
    {"RPM", "", 0, 5500, 4800, 5200, NAN, NAN, 0},
    {"SPEED", "MPH", 0, 100, 80, 90, NAN, NAN, 0},
    {"INTAKE", "F", 0, 200, 140, 160, NAN, NAN, 0},
};

static float gaugeValue(int g, const VehicleData& d) {
    switch (g) {
    case G_COOLANT: return d.coolant_f;
    case G_TRANS:   return d.trans_f;
    case G_VOLTS:   return d.battery_v;
    case G_RPM:     return d.rpm;
    case G_SPEED:   return d.speed_mph;
    case G_INTAKE:  return d.intake_f;
    default:        return 0;
    }
}

static bool gaugeAvailable(int g, const VehicleData& d) {
    if (g == G_VOLTS) return true;
    if (g == G_TRANS && d.trans_f < -100) return false;
    return d.obd_connected != 0;
}

static uint16_t gaugeColor(int g, float v) {
    const GaugeDef& gd = GAUGES[g];
    const Theme& T = theme();
    if (v >= gd.crit || (!isnan(gd.lowCrit) && v <= gd.lowCrit)) return T.crit;
    if (v >= gd.warn || (!isnan(gd.lowWarn) && v <= gd.lowWarn)) return T.warn;
    return T.ok;
}

static void fmtGauge(char* buf, size_t n, int g, float v) {
    if (GAUGES[g].decimals) snprintf(buf, n, "%.1f", v);
    else snprintf(buf, n, "%d", (int)lroundf(v));
}

// ---------------------------------------------------------- navigation ----
enum AppId { A_GAUGES, A_TIRES, A_TILT, A_PERF, A_PET, A_RECORDS, A_CODES, A_GAMES, A_SETTINGS, A_COUNT };
static const char* APP_NAMES[A_COUNT] = {"GAUGES", "TIRES", "TILT", "PERF", PET_NAME, "RECORDS", "CODES", "GAMES", "SETTINGS"};

enum Face { F_CLOCK, F_GAUGES, F_TIRES, F_TILT, F_PERF, F_PET };
static const int FACE_SET_COUNT = 7;
static const int8_t FACE_SETS[FACE_SET_COUNT][3] = {
    {F_CLOCK, -1, -1}, {F_CLOCK, F_GAUGES, -1}, {F_CLOCK, F_GAUGES, F_TIRES},
    {F_CLOCK, F_TILT, F_PERF}, {F_CLOCK, F_GAUGES, F_TILT}, {F_CLOCK, F_PET, -1}, {F_CLOCK, F_GAUGES, F_PET}};
static const char* FACE_SET_NAMES[FACE_SET_COUNT] = {"CLOCK", "CLK+GAUGE", "CLK+GAU+TIRE", "CLK+TILT+PERF",
                                                     "CLK+GAU+TILT", "CLK+DOG", "CLK+GAU+DOG"};

enum Mode { M_BOOT, M_HOME, M_LAUNCHER, M_APP, M_GAME };
enum Alert { AL_NONE, AL_OVERHEAT, AL_TRANS_HOT, AL_LOW_TIRE, AL_LOW_VOLTS, AL_COUNT };
enum SettingId { SET_THEME, SET_SOUND, SET_CLOCK, SET_BOOT, SET_FACES, SET_RESET, SET_COUNT };

struct PersistBlob {
    uint32_t magic, version;
    uint8_t theme, sound, use24h, boot, faceSet, pad[3];
    int32_t hi[4];
    RecordValues rec;
    float best060, bestQ;
    float petFood, petFun, petEnergy;
};
static const uint32_t PERSIST_MAGIC = 0x4F435331;  // "OCS1"

static const uint32_t BOOT_MS = 2800;
static const uint32_t LONG_MS = 600;

class App {
public:
    void init() {
        memset(&data_, 0, sizeof data_);
        games_[0] = &warp_;
        games_[1] = &lander_;
        games_[2] = &crawl_;
        games_[3] = &snake_;
        records_.begin();
        mode_ = bootAnim_ ? M_BOOT : M_HOME;
        bootStarted_ = false;
    }

    // ---- persistence -----------------------------------------------------
    void persistGet(PersistBlob& b) const {
        memset(&b, 0, sizeof b);
        b.magic = PERSIST_MAGIC;
        b.version = 2;
        b.theme = (uint8_t)themeId();
        b.sound = snd::enabled();
        b.use24h = use24h_;
        b.boot = bootAnim_;
        b.faceSet = (uint8_t)faceSet_;
        for (int i = 0; i < 4; ++i) b.hi[i] = games_[i] ? games_[i]->hiScore() : 0;
        b.rec = records_.rec;
        b.best060 = perf_.best060;
        b.bestQ = perf_.bestQ;
        // round so tiny drift doesn't mark the save dirty every frame
        b.petFood = floorf(pet_.food);
        b.petFun = floorf(pet_.fun);
        b.petEnergy = floorf(pet_.energy);
    }

    bool persistSet(const PersistBlob& b) {
        if (b.magic != PERSIST_MAGIC || b.version != 2) return false;
        setTheme(b.theme);
        snd::enable(b.sound);
        use24h_ = b.use24h;
        bootAnim_ = b.boot;
        faceSet_ = b.faceSet % FACE_SET_COUNT;
        for (int i = 0; i < 4; ++i) games_[i]->setHiScore(b.hi[i]);
        records_.rec = b.rec;
        records_.begin();
        perf_.best060 = b.best060;
        perf_.bestQ = b.bestQ;
        pet_.food = b.petFood;
        pet_.fun = b.petFun;
        pet_.energy = b.petEnergy;
        if (!bootAnim_ && mode_ == M_BOOT) mode_ = M_HOME;
        lastSaved_ = b;
        return true;
    }

    bool persistDirty() const {
        PersistBlob b;
        persistGet(b);
        return memcmp(&b, &lastSaved_, sizeof b) != 0;
    }
    void markSaved(const PersistBlob& b) { lastSaved_ = b; }

    // ---- input -----------------------------------------------------------
    void input(int ev, uint32_t now) {
        switch (ev) {
        case OC_KNOB_CW:  onTurn(+1); break;
        case OC_KNOB_CCW: onTurn(-1); break;
        case OC_BUTTON_DOWN:
            btnDown_ = true; btnT_ = now; longFired_ = false;
            if (mode_ == M_GAME && !overlay()) games_[gameSel_]->press(now);  // fire on press: no lag
            break;
        case OC_BUTTON_UP:
            if (btnDown_ && !longFired_) onClick(now);
            btnDown_ = false;
            break;
        }
    }

    void tick(uint32_t now, const VehicleData* d) {
        if (d) data_ = *d;
        now_ = now;
        if (mode_ == M_BOOT && !bootStarted_) { bootStarted_ = true; bootT_ = now; snd::chime(); }
        if (mode_ == M_BOOT && now - bootT_ > BOOT_MS) mode_ = M_HOME;
        if (btnDown_ && !longFired_ && now - btnT_ >= LONG_MS) { longFired_ = true; onLongPress(); }
        sampleHistory(now);
        perf_.update(now, data_);
        records_.update(now, data_, perf_.peakG);
        pet_.update(now, data_);
        handleEvents(now);
        updateAlerts(now);
        if (mode_ == M_GAME) games_[gameSel_]->update(now, data_);
        render();
    }

    uint16_t* fb() { return g_canvas.buf; }

private:
    // ---- input handlers ----------------------------------------------------
    bool overlay() const { return alert_ != AL_NONE || celebrating(); }
    bool celebrating() const { return celebrateMiles_ && now_ - celebrateT_ < 8000; }

    int faceCount() const {
        int n = 0;
        for (int i = 0; i < 3; ++i) n += FACE_SETS[faceSet_][i] >= 0;
        return n;
    }

    void onTurn(int dir) {
        if (overlay() || mode_ == M_BOOT) return;
        switch (mode_) {
        case M_HOME:
            faceIdx_ = (faceIdx_ + dir + faceCount()) % faceCount();
            if (faceCount() > 1) snd::click();
            break;
        case M_LAUNCHER:
            cursor_ = (cursor_ + dir + A_COUNT) % A_COUNT;
            snd::click();
            break;
        case M_APP:
            switch (app_) {
            case A_GAUGES:
                if (bigGauge_) bigIdx_ = (bigIdx_ + dir + G_COUNT) % G_COUNT;
                else tileSel_ = (tileSel_ + dir + 4) % 4;
                break;
            case A_RECORDS: recPage_ ^= 1; break;
            case A_GAMES: gameSel_ = (gameSel_ + dir + 4) % 4; break;
            case A_SETTINGS: setCursor_ = (setCursor_ + dir + SET_COUNT) % SET_COUNT; break;
            case A_PET: pet_.turn(dir); return;
            default: return;
            }
            snd::click();
            break;
        case M_GAME:
            games_[gameSel_]->turn(dir);
            break;
        default: break;
        }
    }

    void onClick(uint32_t now) {
        if (alert_ != AL_NONE) { snoozeUntil_[alert_] = now + 60000; alert_ = AL_NONE; return; }
        if (celebrating()) { celebrateMiles_ = 0; return; }
        switch (mode_) {
        case M_BOOT: mode_ = M_HOME; break;
        case M_HOME: mode_ = M_LAUNCHER; snd::select(); break;
        case M_LAUNCHER:
            snd::select();
            app_ = (AppId)cursor_;
            mode_ = M_APP;
            bigGauge_ = false;
            recPage_ = 0;
            break;
        case M_APP:
            switch (app_) {
            case A_GAUGES: bigGauge_ = !bigGauge_; if (bigGauge_) bigIdx_ = tileSel_; snd::select(); break;
            case A_TILT: pitchZero_ = data_.pitch_deg; rollZero_ = data_.roll_deg; snd::select(); toast("TILT ZEROED", theme().ok); break;
            case A_PERF: perf_.peakG = 0; snd::select(); toast("PEAK G RESET", theme().ok); break;
            case A_RECORDS: recPage_ ^= 1; snd::select(); break;
            case A_GAMES:
                snd::select();
                games_[gameSel_]->begin(now, data_);
                mode_ = M_GAME;
                break;
            case A_SETTINGS: changeSetting(now); break;
            case A_PET: pet_.press(now); break;
            default: break;
            }
            break;
        default: break;  // M_GAME: handled on press-down
        }
    }

    void onLongPress() {
        if (alert_ != AL_NONE) { snoozeUntil_[alert_] = now_ + 60000; alert_ = AL_NONE; return; }
        if (celebrating()) { celebrateMiles_ = 0; return; }
        snd::back();
        switch (mode_) {
        case M_GAME: mode_ = M_APP; app_ = A_GAMES; break;
        case M_APP:
            if (app_ == A_GAUGES && bigGauge_) bigGauge_ = false;
            else mode_ = M_LAUNCHER;
            break;
        case M_LAUNCHER: mode_ = M_HOME; break;
        default: break;
        }
    }

    void changeSetting(uint32_t now) {
        snd::select();
        switch (setCursor_) {
        case SET_THEME: setTheme(themeId() + 1); break;
        case SET_SOUND: snd::enable(!snd::enabled()); snd::select(); break;
        case SET_CLOCK: use24h_ = !use24h_; break;
        case SET_BOOT: bootAnim_ = !bootAnim_; break;
        case SET_FACES: faceSet_ = (faceSet_ + 1) % FACE_SET_COUNT; faceIdx_ = 0; break;
        case SET_RESET:
            if (now < resetArmedUntil_) {
                memset(&records_.rec, 0, sizeof records_.rec);
                records_.begin();
                perf_.best060 = perf_.bestQ = -1;
                resetArmedUntil_ = 0;
                toast("RECORDS CLEARED", theme().warn);
            } else {
                resetArmedUntil_ = now + 3000;
            }
            break;
        }
    }

    // ---- data and events ---------------------------------------------------
    void sampleHistory(uint32_t now) {
        if (now - lastSample_ < 500) return;
        lastSample_ = now;
        for (int g = 0; g < G_COUNT; ++g) hist_[g][histPos_] = gaugeValue(g, data_);
        histPos_ = (histPos_ + 1) % HIST;
        if (histCount_ < HIST) ++histCount_;
    }

    void toast(const char* text, uint16_t c) {
        if (toastN_ >= 4) return;
        int idx = (toastHead_ + toastN_) % 4;
        snprintf(toasts_[idx].text, sizeof toasts_[idx].text, "%s", text);
        toasts_[idx].color = c;
        if (toastN_ == 0) toastT_ = now_;
        ++toastN_;
    }

    void handleEvents(uint32_t now) {
        char buf[48];
        const Theme& T = theme();
        if (perf_.ev060) {
            perf_.ev060 = false;
            snprintf(buf, sizeof buf, "0-60 IN %.1f S", perf_.last060);
            toast(buf, T.ok);
            snd::chime();
        }
        if (perf_.evQ) {
            perf_.evQ = false;
            snprintf(buf, sizeof buf, "1/4 MI %.1f S @ %d", perf_.lastQ, (int)perf_.lastTrap);
            toast(buf, T.ok);
        }
        if (records_.evRecord >= 0) {
            char v[20];
            formatRecord(records_.evRecord, records_.rec.v[records_.evRecord], v, sizeof v);
            snprintf(buf, sizeof buf, "NEW RECORD: %s", v);
            toast(buf, col::yellow);
            snd::chime();
            records_.evRecord = -1;
        }
        if (records_.evState >= 0) {
            snprintf(buf, sizeof buf, "WELCOME TO %s", stateName(records_.evState));
            toast(buf, T.info);
            snd::chime();
            records_.evState = -1;
        }
        if (records_.evMilestone) {
            celebrateMiles_ = records_.evMilestone;
            celebrateT_ = now;
            records_.evMilestone = 0;
            snd::fanfare();
        }
        if (toastN_ && now - toastT_ > 2800) {
            toastHead_ = (toastHead_ + 1) % 4;
            --toastN_;
            toastT_ = now;
        }
    }

    void updateAlerts(uint32_t now) {
        Alert want = AL_NONE;
        if (data_.obd_connected && data_.coolant_f >= GAUGES[G_COOLANT].crit) want = AL_OVERHEAT;
        else if (data_.obd_connected && data_.trans_f >= GAUGES[G_TRANS].crit) want = AL_TRANS_HOT;
        else {
            for (int i = 0; i < 4; ++i)
                if (data_.tire_psi[i] >= 0 && data_.tire_psi[i] < 20) { want = AL_LOW_TIRE; lowTire_ = i; }
            if (want == AL_NONE && data_.battery_v > 1 && data_.battery_v < GAUGES[G_VOLTS].lowCrit) want = AL_LOW_VOLTS;
        }
        if (want != AL_NONE && now < snoozeUntil_[want]) want = AL_NONE;
        if (want != AL_NONE && want != alert_) snd::alarm();
        alert_ = want;
    }

    // ---- drawing helpers ---------------------------------------------------
    void timeStr(char* buf, size_t n) const {
        int h = data_.hour;
        if (!use24h_) { h %= 12; if (h == 0) h = 12; }
        snprintf(buf, n, "%d:%02d", h, data_.minute);
    }

    // title on the left; on the right either the clock (apps) or page dots (home faces)
    void header(const char* title, int dots = 0, int dotSel = 0) {
        Canvas& c = g_canvas;
        const Theme& T = theme();
        c.text(10, 8, title, 2, T.title);
        if (dots > 1) {
            for (int i = 0; i < dots; ++i) {
                int x = 310 - (dots - 1 - i) * 11;
                if (i == dotSel) c.fillCircle(x, 15, 3, T.title);
                else c.circle(x, 15, 3, T.text);
            }
        } else if (dots == 0) {
            char t[8];
            timeStr(t, sizeof t);
            c.textRight(310, 10, t, 1, T.text);
        }
        c.fill(10, 28, 300, 1, T.line);
    }

    void footer(const char* hint) { g_canvas.textCenter(160, 229, hint, 1, theme().text); }

    void bar(int x, int y, int w, int h, float v, float lo, float hi, uint16_t c) {
        Canvas& cv = g_canvas;
        cv.rect(x, y, w, h, theme().line);
        float t = (v - lo) / (hi - lo);
        if (t < 0) t = 0;
        if (t > 1) t = 1;
        cv.fill(x + 2, y + 2, (int)((w - 4) * t), h - 4, c);
    }

    // ---- faces / apps ------------------------------------------------------
    void drawClock() {
        Canvas& c = g_canvas;
        const Theme& T = theme();
        char buf[48];
        snprintf(buf, sizeof buf, "%s %d", data_.gps_fix ? "GPS" : "NO GPS", data_.gps_sats);
        c.text(10, 8, buf, 1, data_.gps_fix ? T.ok : T.text);
        static const char* DIRS[8] = {"N", "NE", "E", "SE", "S", "SW", "W", "NW"};
        int di = ((int)lroundf(data_.heading_deg / 45.0f) % 8 + 8) % 8;
        c.textCenter(160, 6, data_.gps_fix ? DIRS[di] : "-", 2, T.title);
        snprintf(buf, sizeof buf, "%.0fFT", data_.altitude_ft);
        c.textRight(310, 8, buf, 1, T.text);

        int h = data_.hour, m = data_.minute;
        bool pm = h >= 12;
        if (!use24h_) { h %= 12; if (h == 0) h = 12; }
        int dw = 54, dh = 104, t = 10, gap = 12, colonW = 22;
        int total = 4 * dw + 3 * gap + colonW - gap;
        int x = (W - total) / 2, y = 44;
        c.seg7(x, y, dw, dh, t, (!use24h_ && h < 10) ? -1 : h / 10, T.title, T.ghost);
        x += dw + gap;
        c.seg7(x, y, dw, dh, t, h % 10, T.title, T.ghost);
        x += dw + gap / 2;
        uint16_t colon = (data_.second % 2) ? T.title : T.ghost;
        c.fill(x + 6, y + 28, 9, 9, colon);
        c.fill(x + 6, y + dh - 38, 9, 9, colon);
        x += colonW;
        c.seg7(x, y, dw, dh, t, m / 10, T.title, T.ghost);
        x += dw + gap;
        c.seg7(x, y, dw, dh, t, m % 10, T.title, T.ghost);
        if (!use24h_) c.text(282, 154, pm ? "PM" : "AM", 1, T.title);

        int sy = 176;
        c.fill(10, sy - 8, 300, 1, T.line);
        snprintf(buf, sizeof buf, "%.1fV", data_.battery_v);
        c.textCenter(56, sy, buf, 2, gaugeColor(G_VOLTS, data_.battery_v));
        c.textCenter(56, sy + 20, "BATT", 1, T.text);
        if (data_.obd_connected) {
            snprintf(buf, sizeof buf, "%dF", (int)data_.coolant_f);
            c.textCenter(160, sy, buf, 2, gaugeColor(G_COOLANT, data_.coolant_f));
        } else {
            c.textCenter(160, sy, "--", 2, T.text);
        }
        c.textCenter(160, sy + 20, "COOLANT", 1, T.text);
        snprintf(buf, sizeof buf, "%dF", (int)data_.outside_f);
        c.textCenter(264, sy, buf, 2, T.info);
        c.textCenter(264, sy + 20, "OUTSIDE", 1, T.text);
        if (faceCount() > 1) {
            for (int i = 0; i < faceCount(); ++i) {
                int dx = 160 - (faceCount() - 1) * 6 + i * 12;
                if (i == faceIdx_) c.fillCircle(dx, 222, 2, T.title);
                else c.circle(dx, 222, 2, T.text);
            }
        }
        c.textCenter(160, 230, "PRESS FOR APPS", 1, T.line);
    }

    void drawGaugeTile(int x, int y, int w, int h, int g, bool sel) {
        Canvas& c = g_canvas;
        const Theme& T = theme();
        c.fill(x, y, w, h, T.panel);
        if (sel) { c.rect(x, y, w, h, T.title); c.rect(x + 1, y + 1, w - 2, h - 2, T.title); }
        c.text(x + 8, y + 8, GAUGES[g].name, 1, sel ? T.title : T.text);
        char buf[16];
        if (!gaugeAvailable(g, data_)) { c.text(x + 8, y + 26, "--", 3, T.text); return; }
        float v = gaugeValue(g, data_);
        uint16_t cc = gaugeColor(g, v);
        fmtGauge(buf, sizeof buf, g, v);
        c.text(x + 8, y + 24, buf, 3, cc);
        c.text(x + 10 + c.textWidth(buf, 3), y + 38, GAUGES[g].unit, 1, cc);
        bar(x + 8, y + h - 20, w - 16, 12, v, GAUGES[g].lo, GAUGES[g].hi, cc);
    }

    void drawGaugeTiles(bool selectable) {
        static const int ORDER[4] = {G_COOLANT, G_TRANS, G_VOLTS, G_RPM};
        for (int i = 0; i < 4; ++i)
            drawGaugeTile(10 + (i % 2) * 154, 36 + (i / 2) * 96, 146, 90, ORDER[i], selectable && i == tileSel_);
        if (!data_.obd_connected) g_canvas.textCenter(160, 229, "OBD DONGLE NOT CONNECTED", 1, theme().crit);
        else if (selectable) footer("PRESS: BIG VIEW   HOLD: BACK");
    }

    void drawBigGauge() {
        Canvas& c = g_canvas;
        const Theme& T = theme();
        static const int ORDER[G_COUNT] = {G_COOLANT, G_TRANS, G_VOLTS, G_RPM, G_SPEED, G_INTAKE};
        int g = ORDER[bigIdx_];
        c.text(10, 8, GAUGES[g].name, 2, T.title);
        c.textRight(310, 8, GAUGES[g].unit, 2, T.text);
        c.fill(10, 28, 300, 1, T.line);
        char buf[16];
        if (!gaugeAvailable(g, data_)) { c.textCenter(160, 80, "NO DATA", 4, T.text); return; }
        float v = gaugeValue(g, data_);
        uint16_t cc = gaugeColor(g, v);
        fmtGauge(buf, sizeof buf, g, v);
        c.textCenter(160, 42, buf, 8, cc);
        bar(10, 108, 300, 18, v, GAUGES[g].lo, GAUGES[g].hi, cc);
        int gx = 10, gy = 136, gw = 300, gh = 78;
        c.rect(gx, gy, gw, gh, T.line);
        c.text(gx + 4, gy + 4, "LAST 60S", 1, T.text);
        float lo = GAUGES[g].lo, hi = GAUGES[g].hi;
        int px = -1, py = -1;
        for (int i = 0; i < histCount_; ++i) {
            int idx = (histPos_ - histCount_ + i + HIST) % HIST;
            float t = (hist_[g][idx] - lo) / (hi - lo);
            if (t < 0) t = 0;
            if (t > 1) t = 1;
            int x = gx + 2 + (gw - 4) * (HIST - histCount_ + i) / (HIST - 1);
            int y = gy + gh - 3 - (int)((gh - 6) * t);
            if (px >= 0) c.line(px, py, x, y, cc);
            px = x; py = y;
        }
        footer("TURN: NEXT GAUGE   HOLD: BACK");
    }

    void drawTires() {
        Canvas& c = g_canvas;
        const Theme& T = theme();
        int bx = 130, by = 44, bw = 60, bh = 170;
        c.rect(bx, by, bw, bh, T.text);
        c.rect(bx + 8, by + 40, bw - 16, 30, T.line);
        c.rect(bx + 8, by + 150, bw - 16, 12, T.line);
        static const char* LBL[4] = {"FL", "FR", "RL", "RR"};
        for (int i = 0; i < 4; ++i) {
            bool left = (i % 2) == 0, front = i < 2;
            int wx = left ? bx - 10 : bx + bw;
            int wy = front ? by + 18 : by + 120;
            float psi = data_.tire_psi[i];
            uint16_t cc = psi < 0 ? T.text : psi < 20 ? T.crit : psi < 26 ? T.warn : T.ok;
            c.fill(wx, wy, 10, 34, cc);
            int tx = left ? 12 : 212, ty = front ? 46 : 148;
            char buf[16];
            c.text(tx, ty, LBL[i], 1, T.text);
            if (psi < 0) { c.text(tx, ty + 12, "--", 4, T.text); continue; }
            snprintf(buf, sizeof buf, "%d", (int)lroundf(psi));
            c.text(tx, ty + 12, buf, 4, cc);
            c.text(tx + c.textWidth(buf, 4) + 4, ty + 26, "PSI", 1, cc);
            snprintf(buf, sizeof buf, "%dF", (int)data_.tire_f[i]);
            c.text(tx, ty + 46, buf, 2, T.text);
        }
    }

    void drawRotatedBox(int cx, int cy, int w, int h, float deg, uint16_t col_) {
        const float pts[4][2] = {{-w / 2.f, -h / 2.f}, {w / 2.f, -h / 2.f}, {w / 2.f, h / 2.f}, {-w / 2.f, h / 2.f}};
        int xs[4], ys[4];
        rotatePts(pts, 4, (float)cx, (float)cy, -deg, xs, ys);
        g_canvas.poly(xs, ys, 4, col_);
    }

    void drawTilt(bool inApp) {
        Canvas& c = g_canvas;
        const Theme& T = theme();
        float pitch = data_.pitch_deg - pitchZero_, roll = data_.roll_deg - rollZero_;
        auto tiltCol = [&](float v) { v = fabsf(v); return v > 30 ? T.crit : v > 20 ? T.warn : T.ok; };
        char buf[16];
        c.textCenter(82, 40, "ROLL", 1, T.text);
        c.line(22, 140, 142, 140, T.line);
        drawRotatedBox(82, 112, 80, 44, roll, tiltCol(roll));
        drawRotatedBox(82, 112, 50, 16, roll, tiltCol(roll));
        snprintf(buf, sizeof buf, "%d", (int)lroundf(roll));
        c.textCenter(82, 160, buf, 4, tiltCol(roll));
        c.textCenter(238, 40, "PITCH", 1, T.text);
        c.line(178, 140, 298, 140, T.line);
        drawRotatedBox(238, 112, 100, 40, -pitch, tiltCol(pitch));
        snprintf(buf, sizeof buf, "%d", (int)lroundf(pitch));
        c.textCenter(238, 160, buf, 4, tiltCol(pitch));
        if (inApp) footer("PRESS: ZERO ON LEVEL GROUND");
    }

    void drawPerf(bool inApp) {
        Canvas& c = g_canvas;
        const Theme& T = theme();
        char buf[32];
        // g-meter
        int cx = 80, cy = 128, R = 70;
        const float FULL = 0.8f;  // g at the outer ring
        for (int k = 1; k <= 3; ++k) c.circle(cx, cy, R * k / 3, T.line);
        c.line(cx - R, cy, cx + R, cy, T.line);
        c.line(cx, cy - R, cx, cy + R, T.line);
        for (int i = 0; i < Perf::TRAIL; ++i) {
            int x = cx + (int)(perf_.trailX[i] / FULL * R), y = cy - (int)(perf_.trailY[i] / FULL * R);
            c.px(x, y, T.text);
        }
        float gx = perf_.gLat, gy = perf_.gLong;
        float mag = sqrtf(gx * gx + gy * gy);
        if (mag > FULL) { gx *= FULL / mag; gy *= FULL / mag; }
        c.fillCircle(cx + (int)(gx / FULL * R), cy - (int)(gy / FULL * R), 5, T.title);
        snprintf(buf, sizeof buf, "%.2fG", sqrtf(perf_.gLat * perf_.gLat + perf_.gLong * perf_.gLong));
        c.textCenter(cx, 204, buf, 2, T.ok);
        snprintf(buf, sizeof buf, "PEAK %.2f", perf_.peakG);
        c.textCenter(cx, 222, buf, 1, T.text);

        // timers
        int x = 168;
        c.text(x, 36, "0-60 MPH", 1, T.text);
        if (perf_.phase == Perf::Running && !perf_.done60) {
            snprintf(buf, sizeof buf, "%.1f", perf_.runningSecs(now_));
            c.text(x, 48, buf, 4, T.warn);
        } else {
            if (perf_.last060 > 0) snprintf(buf, sizeof buf, "%.1f", perf_.last060);
            else snprintf(buf, sizeof buf, "--.-");
            c.text(x, 48, buf, 4, T.ok);
        }
        if (perf_.best060 > 0) { snprintf(buf, sizeof buf, "BEST %.1f S", perf_.best060); c.text(x, 80, buf, 1, T.text); }

        c.text(x, 100, "1/4 MILE", 1, T.text);
        if (perf_.lastQ > 0) snprintf(buf, sizeof buf, "%.1f", perf_.lastQ);
        else snprintf(buf, sizeof buf, "--.-");
        c.text(x, 112, buf, 4, T.ok);
        if (perf_.lastQ > 0) { snprintf(buf, sizeof buf, "@ %d MPH", (int)perf_.lastTrap); c.text(x, 144, buf, 1, T.text); }
        if (perf_.bestQ > 0) { snprintf(buf, sizeof buf, "BEST %.1f S", perf_.bestQ); c.text(x, 156, buf, 1, T.text); }

        const char* status = perf_.phase == Perf::Armed ? "READY - LAUNCH!" : perf_.phase == Perf::Running ? "TIMING..." : "STOP TO RE-ARM";
        uint16_t sc = perf_.phase == Perf::Armed ? T.ok : perf_.phase == Perf::Running ? T.warn : T.text;
        c.fill(x - 4, 176, 146, 20, T.panel);
        c.textCenter(x + 69, 182, status, 1, sc);
        if (inApp) c.text(x, 214, "PRESS: RESET PEAK G", 1, T.line);
    }

    void drawRecords() {
        Canvas& c = g_canvas;
        const Theme& T = theme();
        char buf[32];
        if (recPage_ == 0) {
            for (int i = 0; i < R_COUNT; ++i) {
                int y = 36 + i * 22;
                c.text(14, y + 4, recordLabel(i), 1, T.text);
                formatRecord(i, records_.rec.v[i], buf, sizeof buf);
                c.textRight(306, y, buf, 2, T.ok);
            }
            int y = 36 + R_COUNT * 22;
            c.text(14, y + 4, "STATES", 1, T.text);
            snprintf(buf, sizeof buf, "%d / 51", records_.statesVisited());
            c.textRight(306, y, buf, 2, T.info);
            y += 22;
            c.text(14, y + 4, "ODOMETER", 1, T.text);
            snprintf(buf, sizeof buf, "%d", (int)data_.odometer_mi);
            c.textRight(306, y, buf, 2, T.title);
            footer("TURN: STATES MAP   HOLD: BACK");
        } else {
            for (int i = 0; i < STATE_COUNT; ++i) {
                int col_ = i % 9, row = i / 9;
                int x = 12 + col_ * 33, y = 36 + row * 30;
                bool v = records_.visited(i);
                if (v) c.fill(x, y, 30, 26, T.ok);
                else c.rect(x, y, 30, 26, T.line);
                c.textCenter(x + 15, y + 6, stateCode(i), 2, v ? col::black : T.text);
            }
            snprintf(buf, sizeof buf, "%d OF 51 VISITED", records_.statesVisited());
            footer(buf);
        }
    }

    void drawCodes() {
        Canvas& c = g_canvas;
        const Theme& T = theme();
        if (!data_.obd_connected) {
            c.textCenter(160, 90, "NO OBD LINK", 3, T.text);
            c.textCenter(160, 130, "PLUG IN THE BLE DONGLE", 1, T.text);
            c.textCenter(160, 145, "(1996+ ONLY)", 1, T.text);
            return;
        }
        if (data_.dtc_count == 0) {
            c.textCenter(160, 90, "NO CODES", 4, T.ok);
            c.textCenter(160, 140, "CHECK ENGINE LIGHT OFF", 1, T.text);
            return;
        }
        for (int i = 0; i < data_.dtc_count && i < 4; ++i) {
            char code[7];
            memcpy(code, data_.dtc[i], 6);
            code[6] = 0;
            c.fill(10, 38 + i * 46, 300, 40, T.panel);
            c.text(20, 50 + i * 46, code, 3, T.warn);
        }
    }

    void drawGamesMenu() {
        Canvas& c = g_canvas;
        const Theme& T = theme();
        char buf[24];
        for (int i = 0; i < 4; ++i) {
            int x = 8 + (i % 2) * 156, y = 34 + (i / 2) * 96;
            bool sel = i == gameSel_;
            c.fill(x, y, 148, 90, col::black);
            c.rect(x, y, 148, 90, sel ? T.title : T.line);
            if (sel) c.rect(x + 1, y + 1, 146, 88, T.title);
            games_[i]->drawIcon(c, x + 74, y + 32);
            c.textCenter(x + 74, y + 62, games_[i]->name(), 1, sel ? T.title : col::white);
            snprintf(buf, sizeof buf, "HI %d", games_[i]->hiScore());
            c.textCenter(x + 74, y + 76, buf, 1, T.text);
        }
    }

    void settingValue(int id, char* buf, size_t n) const {
        switch (id) {
        case SET_THEME: snprintf(buf, n, "%s", theme().name); break;
        case SET_SOUND: snprintf(buf, n, "%s", snd::enabled() ? "ON" : "OFF"); break;
        case SET_CLOCK: snprintf(buf, n, "%s", use24h_ ? "24 HR" : "12 HR"); break;
        case SET_BOOT: snprintf(buf, n, "%s", bootAnim_ ? "ON" : "OFF"); break;
        case SET_FACES: snprintf(buf, n, "%s", FACE_SET_NAMES[faceSet_]); break;
        case SET_RESET: snprintf(buf, n, "%s", now_ < resetArmedUntil_ ? "PRESS AGAIN" : ""); break;
        default: buf[0] = 0;
        }
    }

    void drawSettings() {
        Canvas& c = g_canvas;
        const Theme& T = theme();
        static const char* LABELS[SET_COUNT] = {"THEME", "SOUND", "CLOCK", "BOOT ANIMATION", "HOME FACES", "RESET RECORDS"};
        char buf[24];
        for (int i = 0; i < SET_COUNT; ++i) {
            int y = 36 + i * 30;
            bool sel = i == setCursor_;
            c.fill(10, y, 300, 26, sel ? T.panel : col::black);
            if (sel) c.rect(10, y, 300, 26, T.title);
            c.text(20, y + 9, LABELS[i], 1, sel ? T.title : T.text);
            settingValue(i, buf, sizeof buf);
            c.textRight(300, y + 6, buf, 2, i == SET_RESET ? T.crit : T.ok);
        }
        footer("TURN: CHOOSE   PRESS: CHANGE   HOLD: BACK");
    }

    // ---- launcher ----------------------------------------------------------
    void drawAppIcon(int app, int cx, int cy, uint16_t c_) {
        Canvas& c = g_canvas;
        switch (app) {
        case A_GAUGES:
            for (int a = 180; a < 360; a += 15) {
                float r0 = a * 3.14159f / 180, r1 = (a + 15) * 3.14159f / 180;
                c.line(cx + (int)(cosf(r0) * 16), cy + 6 + (int)(sinf(r0) * 16),
                       cx + (int)(cosf(r1) * 16), cy + 6 + (int)(sinf(r1) * 16), c_);
            }
            c.line(cx, cy + 6, cx + 9, cy - 5, c_);
            c.fillCircle(cx, cy + 6, 2, c_);
            break;
        case A_TIRES:
            c.circle(cx, cy, 14, c_); c.circle(cx, cy, 13, c_); c.circle(cx, cy, 6, c_);
            for (int i = 0; i < 6; ++i) { float a = i * 1.047f; c.px(cx + (int)(cosf(a) * 10), cy + (int)(sinf(a) * 10), c_); }
            break;
        case A_TILT:
            drawRotatedBox(cx, cy - 2, 30, 14, 18, c_);
            c.line(cx - 18, cy + 12, cx + 18, cy + 12, c_);
            break;
        case A_PERF:
            c.circle(cx, cy + 2, 13, c_);
            c.fill(cx - 3, cy - 15, 6, 4, c_);
            c.line(cx, cy + 2, cx + 7, cy - 5, c_);
            break;
        case A_RECORDS:
            c.line(cx - 12, cy - 12, cx + 12, cy - 12, c_);
            c.line(cx - 12, cy - 12, cx - 8, cy + 2, c_);
            c.line(cx + 12, cy - 12, cx + 8, cy + 2, c_);
            c.line(cx - 8, cy + 2, cx + 8, cy + 2, c_);
            c.line(cx, cy + 2, cx, cy + 9, c_);
            c.fill(cx - 8, cy + 10, 17, 3, c_);
            c.circle(cx - 14, cy - 6, 4, c_); c.circle(cx + 14, cy - 6, 4, c_);
            break;
        case A_CODES:
            c.rect(cx - 14, cy - 8, 28, 18, c_);
            c.fill(cx - 8, cy - 13, 10, 5, c_);
            c.rect(cx - 19, cy - 3, 5, 8, c_); c.rect(cx + 14, cy - 3, 5, 8, c_);
            c.fill(cx - 1, cy - 4, 3, 7, c_); c.fill(cx - 1, cy + 5, 3, 2, c_);
            break;
        case A_GAMES:
            c.rect(cx - 17, cy - 8, 34, 18, c_);
            c.fill(cx - 12, cy, 9, 3, c_); c.fill(cx - 9, cy - 3, 3, 9, c_);
            c.fillCircle(cx + 8, cy - 1, 2, c_); c.fillCircle(cx + 12, cy + 3, 2, c_);
            break;
        case A_SETTINGS:
            c.circle(cx, cy, 9, c_); c.circle(cx, cy, 4, c_);
            for (int i = 0; i < 8; ++i) { float a = i * 0.785f; c.fill(cx + (int)(cosf(a) * 12) - 2, cy + (int)(sinf(a) * 12) - 2, 4, 4, c_); }
            break;
        case A_PET:  // dog head with floppy ears
            c.rect(cx - 9, cy - 11, 18, 20, c_);
            c.fill(cx - 15, cy - 8, 6, 13, c_);
            c.fill(cx + 9, cy - 8, 6, 13, c_);
            c.fill(cx - 5, cy - 4, 3, 3, c_); c.fill(cx + 3, cy - 4, 3, 3, c_);
            c.fill(cx - 2, cy + 2, 5, 3, c_);
            break;
        }
    }

    void drawLauncher() {
        Canvas& c = g_canvas;
        const Theme& T = theme();
        header("APPS");
        g_canvas.textCenter(160, 10, "HOLD: HOME", 1, T.line);
        for (int i = 0; i < A_COUNT; ++i) {
            int x = 8 + (i % 3) * 104, y = 34 + (i / 3) * 68;
            bool sel = i == cursor_;
            c.fill(x, y, 96, 62, sel ? T.panel : col::black);
            c.rect(x, y, 96, 62, sel ? T.title : T.line);
            if (sel) c.rect(x + 1, y + 1, 94, 60, T.title);
            drawAppIcon(i, x + 48, y + 24, sel ? T.title : T.info);
            c.textCenter(x + 48, y + 48, APP_NAMES[i], 1, sel ? T.title : T.text);
        }
    }

    // ---- overlays ----------------------------------------------------------
    void drawBoot() {
        Canvas& c = g_canvas;
        const Theme& T = theme();
        uint32_t t = now_ - bootT_;
        c.clear(col::black);
        // sun rising behind the ridge
        int sunY = 150 - (int)(40.0f * (t > 1600 ? 1 : t / 1600.0f));
        c.fillCircle(214, sunY, 20, T.warn);
        // ridge line, revealed left to right
        static const int RX[9] = {0, 40, 78, 110, 150, 196, 236, 278, 320};
        static const int RY[9] = {150, 118, 136, 92, 128, 84, 120, 104, 140};
        float reveal = t / 1200.0f * W;
        for (int x = 0; x < W; ++x) {
            int s = 0;
            while (s < 7 && RX[s + 1] < x) ++s;
            float u = (float)(x - RX[s]) / (RX[s + 1] - RX[s]);
            int y = RY[s] + (int)((RY[s + 1] - RY[s]) * u);
            c.fill(x, y + 1, 1, 170 - y, col::black);  // hide the sun below the ridge
            if (x < reveal) c.px(x, y, T.title), c.px(x, y + 1, T.title);
        }
        for (int k = 0; k < 6; ++k)  // trail switchbacks
            if (t > (uint32_t)(600 + k * 100)) c.line(110 + k * 16, 165 - k * 8, 126 + k * 16, 160 - k * 8, T.text);
        if (t > 1200) {
            int n = (int)((t - 1200) / 70);
            char buf[16];
            int len = (int)strlen(BOOT_TITLE);
            if (n > len) n = len;
            memcpy(buf, BOOT_TITLE, n);
            buf[n] = 0;
            c.textCenter(160, 176, buf, 4, T.title);
        }
        if (t > 2000) c.textCenter(160, 212, BOOT_SUB, 1, T.text);
        c.fill(60, 232, (int)(200 * (t > BOOT_MS ? 1 : t / (float)BOOT_MS)), 2, T.title);
    }

    void drawCelebration() {
        Canvas& c = g_canvas;
        uint32_t t = now_ - celebrateT_;
        c.clear(col::black);
        static const uint16_t COLS[5] = {col::yellow, col::red, col::cyan, col::green, col::amber};
        for (int b = 0; b < 6; ++b) {
            uint32_t start = b * 450;
            if (t < start) continue;
            uint32_t age = (t - start) % 2700;
            float r = age * 0.05f;
            int bx = 40 + (b * 97) % 240, by = 40 + (b * 53) % 90;
            uint16_t col_ = COLS[(b + (t - start) / 2700) % 5];
            if (age > 1800) continue;
            for (int p = 0; p < 16; ++p) {
                float a = p * 0.3927f;
                int x = bx + (int)(cosf(a) * r), y = by + (int)(sinf(a) * r + age * age * 0.00001f);
                c.fill(x, y, 2, 2, col_);
            }
        }
        char buf[32];
        int m = celebrateMiles_;
        if (m >= 1000) snprintf(buf, sizeof buf, "%d,%03d", m / 1000, m % 1000);
        else snprintf(buf, sizeof buf, "%d", m);
        c.textCenter(160, 150, buf, 5, col::yellow);
        c.textCenter(160, 192, "MILES!", 3, col::white);
        c.textCenter(160, 224, "AND STILL GOING. PRESS TO CONTINUE", 1, col::grey);
    }

    void drawAlert() {
        Canvas& c = g_canvas;
        const Theme& T = theme();
        bool flash = (now_ / 350) % 2;
        c.clear(flash ? T.alertBg : col::black);
        uint16_t fg = flash ? col::white : T.alertBg;
        char buf[32];
        switch (alert_) {
        case AL_OVERHEAT:
            c.textCenter(160, 30, "OVERHEAT", 5, fg);
            snprintf(buf, sizeof buf, "%dF", (int)data_.coolant_f);
            c.textCenter(160, 90, buf, 7, fg);
            c.textCenter(160, 160, "PULL OVER - HEAT ON FULL", 2, fg);
            break;
        case AL_TRANS_HOT:
            c.textCenter(160, 30, "TRANS HOT", 5, fg);
            snprintf(buf, sizeof buf, "%dF", (int)data_.trans_f);
            c.textCenter(160, 90, buf, 7, fg);
            c.textCenter(160, 160, "O/D OFF, EASE UP", 2, fg);
            break;
        case AL_LOW_TIRE: {
            static const char* N[4] = {"FRONT LEFT", "FRONT RIGHT", "REAR LEFT", "REAR RIGHT"};
            c.textCenter(160, 30, "LOW TIRE", 5, fg);
            snprintf(buf, sizeof buf, "%d PSI", (int)lroundf(data_.tire_psi[lowTire_]));
            c.textCenter(160, 90, buf, 6, fg);
            c.textCenter(160, 160, N[lowTire_], 2, fg);
            break;
        }
        case AL_LOW_VOLTS:
            c.textCenter(160, 30, "LOW VOLTS", 5, fg);
            snprintf(buf, sizeof buf, "%.1fV", data_.battery_v);
            c.textCenter(160, 90, buf, 7, fg);
            c.textCenter(160, 160, "CHECK ALTERNATOR", 2, fg);
            break;
        default: break;
        }
        c.textCenter(160, 214, "PRESS TO SNOOZE 60S", 1, fg);
    }

    void drawToast() {
        if (!toastN_ || mode_ == M_BOOT) return;
        Canvas& c = g_canvas;
        const Toast& t = toasts_[toastHead_];
        int w = c.textWidth(t.text, 1) + 24;
        if (w > 310) w = 310;
        int x = 160 - w / 2, y = mode_ == M_GAME ? 214 : 3;
        c.fill(x, y, w, 22, col::black);
        c.rect(x, y, w, 22, t.color);
        c.rect(x + 1, y + 1, w - 2, 20, t.color);
        c.textCenter(160, y + 8, t.text, 1, t.color);
    }

    void drawFace(int face) {
        int n = faceCount();
        switch (face) {
        case F_CLOCK:  drawClock(); break;
        case F_GAUGES: header("GAUGES", n, faceIdx_); drawGaugeTiles(false); break;
        case F_TIRES:  header("TIRES", n, faceIdx_); drawTires(); break;
        case F_TILT:   header("TILT", n, faceIdx_); drawTilt(false); break;
        case F_PERF:   header("PERF", n, faceIdx_); drawPerf(false); break;
        case F_PET:    header(PET_NAME, n, faceIdx_); pet_.draw(g_canvas, now_, false, data_.hour); break;
        }
    }

    void render() {
        Canvas& c = g_canvas;
        c.clear(col::black);
        if (alert_ != AL_NONE) drawAlert();
        else if (celebrating()) drawCelebration();
        else {
            switch (mode_) {
            case M_BOOT: drawBoot(); break;
            case M_HOME: {
                int f = FACE_SETS[faceSet_][faceIdx_ % faceCount()];
                drawFace(f < 0 ? F_CLOCK : f);
                break;
            }
            case M_LAUNCHER: drawLauncher(); break;
            case M_GAME: games_[gameSel_]->draw(c, now_); break;
            case M_APP:
                if (app_ == A_GAUGES && bigGauge_) { drawBigGauge(); break; }
                header(app_ == A_RECORDS && recPage_ ? "STATES" : APP_NAMES[app_]);
                switch (app_) {
                case A_GAUGES:   drawGaugeTiles(true); break;
                case A_TIRES:    drawTires(); break;
                case A_TILT:     drawTilt(true); break;
                case A_PERF:     drawPerf(true); break;
                case A_RECORDS:  drawRecords(); break;
                case A_CODES:    drawCodes(); break;
                case A_GAMES:    drawGamesMenu(); break;
                case A_SETTINGS: drawSettings(); break;
                case A_PET:      pet_.draw(c, now_, true, data_.hour); break;
                default: break;
                }
                break;
            }
            drawToast();
        }
        if (data_.headlights_on) c.dim(120);
    }

    // ---- state ---------------------------------------------------------------
    static constexpr int HIST = 120;
    struct Toast { char text[44]; uint16_t color; };

    VehicleData data_;
    Mode mode_ = M_BOOT;
    AppId app_ = A_GAUGES;
    uint32_t now_ = 0, bootT_ = 0;
    bool bootStarted_ = false, bootAnim_ = true;
    bool btnDown_ = false, longFired_ = false;
    uint32_t btnT_ = 0;
    bool use24h_ = false;
    int faceSet_ = 2, faceIdx_ = 0, cursor_ = 0;
    bool bigGauge_ = false;
    int bigIdx_ = 0, tileSel_ = 0, recPage_ = 0, gameSel_ = 0, setCursor_ = 0;
    uint32_t resetArmedUntil_ = 0;
    float pitchZero_ = 0, rollZero_ = 0;
    Alert alert_ = AL_NONE;
    int lowTire_ = 0;
    uint32_t snoozeUntil_[AL_COUNT] = {};
    float hist_[G_COUNT][HIST] = {};
    int histPos_ = 0, histCount_ = 0;
    uint32_t lastSample_ = 0;
    Toast toasts_[4] = {};
    int toastHead_ = 0, toastN_ = 0;
    uint32_t toastT_ = 0;
    int celebrateMiles_ = 0;
    uint32_t celebrateT_ = 0;
    Perf perf_;
    Records records_;
    Pet pet_;
    PersistBlob lastSaved_ = {};

    WarpRun warp_;
    TiltLander lander_;
    RockCrawl crawl_;
    TrailSnake snake_;
    Game* games_[4] = {};
};

static App g_app;

}  // namespace oc

// ------------------------------------------------------------- C API -------
extern "C" {
void oc_init(void) { oc::g_app.init(); }
void oc_input(int ev, uint32_t now) { oc::g_app.input(ev, now); }
void oc_tick(uint32_t now, const oc::VehicleData* d) { oc::g_app.tick(now, d); }
uint16_t* oc_framebuffer(void) { return oc::g_app.fb(); }
int oc_width(void) { return oc::W; }
int oc_height(void) { return oc::H; }
int oc_vehicle_data_size(void) { return (int)sizeof(oc::VehicleData); }

int oc_sound_next(uint16_t* hz, uint16_t* ms) {
    uint16_t h, m;
    if (!oc::snd::next(h, m)) return 0;
    *hz = h;
    *ms = m;
    return 1;
}

int oc_persist_size(void) { return (int)sizeof(oc::PersistBlob); }
void oc_persist_get(void* out) {
    oc::PersistBlob b;
    oc::g_app.persistGet(b);
    memcpy(out, &b, sizeof b);
    oc::g_app.markSaved(b);
}
int oc_persist_set(const void* in, int size) {
    if (size != (int)sizeof(oc::PersistBlob)) return 0;
    oc::PersistBlob b;
    memcpy(&b, in, sizeof b);
    return oc::g_app.persistSet(b) ? 1 : 0;
}
int oc_persist_dirty(void) { return oc::g_app.persistDirty() ? 1 : 0; }
}
