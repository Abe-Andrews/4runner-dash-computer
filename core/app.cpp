// UI core: screens, knob navigation, alerts. Portable C++17, no Arduino.
//
// Navigation (one knob):
//   turn        -> next / previous screen (or move inside a screen)
//   short press -> action on the current screen
//   long press  -> back
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "core_api.h"
#include "gfx.h"
#include "vehicle.h"
#include "warp_run.h"

namespace oc {

static Canvas g_canvas;

// ---------------------------------------------------------------- gauges ---
enum GaugeId { G_COOLANT, G_TRANS, G_VOLTS, G_RPM, G_SPEED, G_INTAKE, G_COUNT };

struct GaugeDef {
    const char* name;
    const char* unit;
    float lo, hi;          // bar range
    float warn, crit;      // high-side thresholds
    float lowWarn, lowCrit;  // low-side thresholds (NAN = none)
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

static float gaugeValue(GaugeId g, const VehicleData& d) {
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

static bool gaugeAvailable(GaugeId g, const VehicleData& d) {
    if (g == G_VOLTS) return true;  // measured locally, no OBD needed
    if (g == G_TRANS && d.trans_f < -100) return false;
    return d.obd_connected != 0;
}

static uint16_t gaugeColor(GaugeId g, float v) {
    const GaugeDef& gd = GAUGES[g];
    if (v >= gd.crit || (!isnan(gd.lowCrit) && v <= gd.lowCrit)) return col::red;
    if (v >= gd.warn || (!isnan(gd.lowWarn) && v <= gd.lowWarn)) return col::yellow;
    return col::green;
}

static void fmtGauge(char* buf, size_t n, GaugeId g, float v) {
    if (GAUGES[g].decimals) snprintf(buf, n, "%.1f", v);
    else snprintf(buf, n, "%d", (int)lroundf(v));
}

// ---------------------------------------------------------------- app -----
enum Screen { S_CLOCK, S_GAUGES, S_TIRES, S_TILT, S_CODES, S_GAMES, S_COUNT };

enum Alert { A_NONE, A_OVERHEAT, A_TRANS_HOT, A_LOW_TIRE, A_LOW_VOLTS, A_COUNT };

class App {
public:
    void init() {
        screen_ = S_CLOCK;
        memset(&data_, 0, sizeof data_);
    }

    void input(int ev, uint32_t now) {
        switch (ev) {
        case OC_KNOB_CW:  onTurn(+1); break;
        case OC_KNOB_CCW: onTurn(-1); break;
        case OC_BUTTON_DOWN:
            btnDown_ = true; btnT_ = now; longFired_ = false;
            if (inGame_ && !alertShowing()) game_.press(now);  // fire on press: no latency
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
        if (btnDown_ && !longFired_ && now - btnT_ >= 600) { longFired_ = true; onLongPress(); }
        sampleHistory(now);
        updateAlerts(now);
        if (inGame_) game_.update(now);
        render();
    }

    uint16_t* fb() { return g_canvas.buf; }

private:
    // ---- input -----------------------------------------------------------
    bool alertShowing() const { return alert_ != A_NONE; }

    void onTurn(int dir) {
        if (alertShowing()) return;
        if (inGame_) { game_.turn(dir); return; }
        if (bigGauge_) { bigIdx_ = (bigIdx_ + dir + G_COUNT) % G_COUNT; return; }
        screen_ = (Screen)((screen_ + dir + S_COUNT) % S_COUNT);
    }

    void onClick(uint32_t now) {
        if (alertShowing()) { snoozeUntil_[alert_] = now + 60000; alert_ = A_NONE; return; }
        if (inGame_) return;  // handled on press
        switch (screen_) {
        case S_CLOCK:  use24h_ = !use24h_; break;
        case S_GAUGES: bigGauge_ = !bigGauge_; break;
        case S_TILT:   pitchZero_ = data_.pitch_deg; rollZero_ = data_.roll_deg; break;
        case S_GAMES:  inGame_ = true; game_.begin(now); break;
        default: break;
        }
    }

    void onLongPress() {
        if (alertShowing()) { snoozeUntil_[alert_] = now_ + 60000; alert_ = A_NONE; return; }
        if (inGame_) { inGame_ = false; return; }
        if (bigGauge_) { bigGauge_ = false; return; }
        screen_ = S_CLOCK;
    }

    // ---- data ------------------------------------------------------------
    void sampleHistory(uint32_t now) {
        if (now - lastSample_ < 500) return;
        lastSample_ = now;
        for (int g = 0; g < G_COUNT; ++g) hist_[g][histPos_] = gaugeValue((GaugeId)g, data_);
        histPos_ = (histPos_ + 1) % HIST;
        if (histCount_ < HIST) ++histCount_;
    }

    void updateAlerts(uint32_t now) {
        Alert want = A_NONE;
        if (data_.obd_connected && data_.coolant_f >= GAUGES[G_COOLANT].crit) want = A_OVERHEAT;
        else if (data_.obd_connected && data_.trans_f >= GAUGES[G_TRANS].crit) want = A_TRANS_HOT;
        else {
            for (int i = 0; i < 4; ++i)
                if (data_.tire_psi[i] >= 0 && data_.tire_psi[i] < 20) { want = A_LOW_TIRE; lowTire_ = i; }
            if (want == A_NONE && data_.battery_v > 1 && data_.battery_v < GAUGES[G_VOLTS].lowCrit) want = A_LOW_VOLTS;
        }
        if (want != A_NONE && now < snoozeUntil_[want]) want = A_NONE;
        alert_ = want;
    }

    // ---- drawing helpers ---------------------------------------------------
    void header(const char* title) {
        Canvas& c = g_canvas;
        c.text(10, 8, title, 2, col::amber);
        // page dots
        for (int i = 0; i < S_COUNT; ++i) {
            int x = 310 - (S_COUNT - 1 - i) * 10;
            if (i == screen_) c.fillCircle(x, 15, 3, col::amber);
            else c.circle(x, 15, 3, col::grey);
        }
        c.fill(10, 28, 300, 1, col::line);
    }

    void footer(const char* hint) {
        g_canvas.textCenter(160, 228, hint, 1, col::grey);
    }

    void bar(int x, int y, int w, int h, float v, float lo, float hi, uint16_t c) {
        Canvas& cv = g_canvas;
        cv.rect(x, y, w, h, col::line);
        float t = (v - lo) / (hi - lo);
        if (t < 0) t = 0;
        if (t > 1) t = 1;
        cv.fill(x + 2, y + 2, (int)((w - 4) * t), h - 4, c);
    }

    // ---- screens -----------------------------------------------------------
    void drawClock() {
        Canvas& c = g_canvas;
        // status row
        char buf[48];
        snprintf(buf, sizeof buf, "%s %d SAT", data_.gps_fix ? "GPS" : "NO GPS", data_.gps_sats);
        c.text(10, 8, buf, 1, data_.gps_fix ? col::green : col::grey);
        static const char* DIRS[8] = {"N", "NE", "E", "SE", "S", "SW", "W", "NW"};
        int di = ((int)lroundf(data_.heading_deg / 45.0f) % 8 + 8) % 8;
        c.textCenter(160, 6, data_.gps_fix ? DIRS[di] : "-", 2, col::amber);
        snprintf(buf, sizeof buf, "%.0fFT", data_.altitude_ft);
        c.textRight(310, 8, buf, 1, col::grey);

        int h = data_.hour, m = data_.minute;
        bool pm = h >= 12;
        if (!use24h_) { h %= 12; if (h == 0) h = 12; }
        int dw = 54, dh = 104, t = 10, gap = 12, colonW = 22;
        int total = 4 * dw + 3 * gap + colonW - gap;
        int x = (W - total) / 2, y = 48;
        c.seg7(x, y, dw, dh, t, (!use24h_ && h < 10) ? -1 : h / 10, col::amber, col::amberDim);
        x += dw + gap;
        c.seg7(x, y, dw, dh, t, h % 10, col::amber, col::amberDim);
        x += dw + gap / 2;
        uint16_t colon = (data_.second % 2) ? col::amber : col::amberDim;
        c.fill(x + 6, y + 28, 9, 9, colon);
        c.fill(x + 6, y + dh - 38, 9, 9, colon);
        x += colonW;
        c.seg7(x, y, dw, dh, t, m / 10, col::amber, col::amberDim);
        x += dw + gap;
        c.seg7(x, y, dw, dh, t, m % 10, col::amber, col::amberDim);
        if (!use24h_) c.text(282, 158, pm ? "PM" : "AM", 1, col::amber);

        // bottom strip: three always-on readings
        int sy = 182;
        c.fill(10, sy - 8, 300, 1, col::line);
        snprintf(buf, sizeof buf, "%.1fV", data_.battery_v);
        c.textCenter(56, sy, buf, 2, gaugeColor(G_VOLTS, data_.battery_v));
        c.textCenter(56, sy + 20, "BATT", 1, col::grey);
        if (data_.obd_connected) {
            snprintf(buf, sizeof buf, "%dF", (int)data_.coolant_f);
            c.textCenter(160, sy, buf, 2, gaugeColor(G_COOLANT, data_.coolant_f));
        } else {
            c.textCenter(160, sy, "--", 2, col::grey);
        }
        c.textCenter(160, sy + 20, "COOLANT", 1, col::grey);
        snprintf(buf, sizeof buf, "%dF", (int)data_.outside_f);
        c.textCenter(264, sy, buf, 2, col::cyan);
        c.textCenter(264, sy + 20, "OUTSIDE", 1, col::grey);
    }

    void drawGaugeTile(int x, int y, int w, int h, GaugeId g) {
        Canvas& c = g_canvas;
        c.fill(x, y, w, h, col::panel);
        c.text(x + 8, y + 8, GAUGES[g].name, 1, col::grey);
        char buf[16];
        if (!gaugeAvailable(g, data_)) {
            c.text(x + 8, y + 26, "--", 3, col::grey);
            return;
        }
        float v = gaugeValue(g, data_);
        uint16_t cc = gaugeColor(g, v);
        fmtGauge(buf, sizeof buf, g, v);
        c.text(x + 8, y + 24, buf, 3, cc);
        c.text(x + 10 + c.textWidth(buf, 3), y + 38, GAUGES[g].unit, 1, cc);
        bar(x + 8, y + h - 20, w - 16, 12, v, GAUGES[g].lo, GAUGES[g].hi, cc);
    }

    void drawGauges() {
        if (bigGauge_) { drawBigGauge(); return; }
        header("GAUGES");
        drawGaugeTile(10, 36, 146, 90, G_COOLANT);
        drawGaugeTile(164, 36, 146, 90, G_TRANS);
        drawGaugeTile(10, 132, 146, 90, G_VOLTS);
        drawGaugeTile(164, 132, 146, 90, G_RPM);
        if (!data_.obd_connected) g_canvas.textCenter(160, 229, "OBD DONGLE NOT CONNECTED", 1, col::red);
    }

    void drawBigGauge() {
        Canvas& c = g_canvas;
        GaugeId g = (GaugeId)bigIdx_;
        c.text(10, 8, GAUGES[g].name, 2, col::amber);
        c.textRight(310, 8, GAUGES[g].unit, 2, col::grey);
        c.fill(10, 28, 300, 1, col::line);
        char buf[16];
        if (!gaugeAvailable(g, data_)) {
            c.textCenter(160, 80, "NO DATA", 4, col::grey);
            return;
        }
        float v = gaugeValue(g, data_);
        uint16_t cc = gaugeColor(g, v);
        fmtGauge(buf, sizeof buf, g, v);
        c.textCenter(160, 42, buf, 8, cc);
        bar(10, 108, 300, 18, v, GAUGES[g].lo, GAUGES[g].hi, cc);

        // last 60 seconds
        int gx = 10, gy = 138, gw = 300, gh = 76;
        c.rect(gx, gy, gw, gh, col::line);
        c.text(gx + 4, gy + 4, "LAST 60S", 1, col::grey);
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
        header("TIRES");
        // top-down 4Runner outline
        int bx = 130, by = 44, bw = 60, bh = 170;
        c.rect(bx, by, bw, bh, col::grey);
        c.rect(bx + 8, by + 40, bw - 16, 30, col::line);   // windshield
        c.rect(bx + 8, by + 150, bw - 16, 12, col::line);  // rear glass
        static const char* LBL[4] = {"FL", "FR", "RL", "RR"};
        for (int i = 0; i < 4; ++i) {
            bool left = (i % 2) == 0, front = i < 2;
            int wx = left ? bx - 10 : bx + bw;
            int wy = front ? by + 18 : by + 120;
            float psi = data_.tire_psi[i];
            uint16_t cc = psi < 0 ? col::grey : psi < 20 ? col::red : psi < 26 ? col::yellow : col::green;
            c.fill(wx, wy, 10, 34, cc);
            int tx = left ? 12 : 212, ty = front ? 46 : 148;
            char buf[16];
            c.text(tx, ty, LBL[i], 1, col::grey);
            if (psi < 0) c.text(tx, ty + 12, "--", 4, col::grey);
            else {
                snprintf(buf, sizeof buf, "%d", (int)lroundf(psi));
                c.text(tx, ty + 12, buf, 4, cc);
                c.text(tx + c.textWidth(buf, 4) + 4, ty + 26, "PSI", 1, cc);
                snprintf(buf, sizeof buf, "%dF", (int)data_.tire_f[i]);
                c.text(tx, ty + 46, buf, 2, col::grey);
            }
        }
    }

    void drawRotatedBox(int cx, int cy, int w, int h, float deg, uint16_t c) {
        float a = deg * 3.14159265f / 180.0f, ca = cosf(a), sa = sinf(a);
        float pts[4][2] = {{-w / 2.f, -h / 2.f}, {w / 2.f, -h / 2.f}, {w / 2.f, h / 2.f}, {-w / 2.f, h / 2.f}};
        int x[4], y[4];
        for (int i = 0; i < 4; ++i) {
            x[i] = cx + (int)(pts[i][0] * ca - pts[i][1] * sa);
            y[i] = cy + (int)(pts[i][0] * sa + pts[i][1] * ca);
        }
        for (int i = 0; i < 4; ++i) g_canvas.line(x[i], y[i], x[(i + 1) % 4], y[(i + 1) % 4], c);
    }

    void drawTilt() {
        Canvas& c = g_canvas;
        header("TILT");
        float pitch = data_.pitch_deg - pitchZero_, roll = data_.roll_deg - rollZero_;
        auto tiltCol = [](float v) { v = fabsf(v); return v > 30 ? col::red : v > 20 ? col::yellow : col::green; };
        char buf[16];
        // roll: rear view
        c.textCenter(82, 40, "ROLL", 1, col::grey);
        c.line(22, 140, 142, 140, col::line);
        drawRotatedBox(82, 112, 80, 44, roll, tiltCol(roll));
        drawRotatedBox(82, 112, 50, 16, roll, tiltCol(roll));
        snprintf(buf, sizeof buf, "%d", (int)lroundf(roll));
        c.textCenter(82, 160, buf, 4, tiltCol(roll));
        // pitch: side view
        c.textCenter(238, 40, "PITCH", 1, col::grey);
        c.line(178, 140, 298, 140, col::line);
        drawRotatedBox(238, 112, 100, 40, -pitch, tiltCol(pitch));
        snprintf(buf, sizeof buf, "%d", (int)lroundf(pitch));
        c.textCenter(238, 160, buf, 4, tiltCol(pitch));
        footer("PRESS: ZERO ON LEVEL GROUND");
    }

    void drawCodes() {
        Canvas& c = g_canvas;
        header("CODES");
        if (!data_.obd_connected) {
            c.textCenter(160, 90, "NO OBD LINK", 3, col::grey);
            c.textCenter(160, 130, "PLUG IN THE BLE DONGLE", 1, col::grey);
            c.textCenter(160, 145, "(1996+ 4RUNNERS ONLY)", 1, col::grey);
            return;
        }
        if (data_.dtc_count == 0) {
            c.textCenter(160, 90, "NO CODES", 4, col::green);
            c.textCenter(160, 140, "CHECK ENGINE LIGHT OFF", 1, col::grey);
            return;
        }
        for (int i = 0; i < data_.dtc_count && i < 4; ++i) {
            char code[7];
            memcpy(code, data_.dtc[i], 6);
            code[6] = 0;
            c.fill(10, 38 + i * 46, 300, 40, col::panel);
            c.text(20, 50 + i * 46, code, 3, col::yellow);
        }
    }

    void drawGames() {
        Canvas& c = g_canvas;
        header("GAMES");
        // little tunnel icon
        int cx = 160, cy = 110;
        for (int i = 0; i < 4; ++i) {
            int s = 10 + i * 16;
            c.rect(cx - s, cy - s * 3 / 4, s * 2, s * 3 / 2, i == 3 ? col::green : col::greenDim);
        }
        c.line(cx - 58, cy + 43, cx - 10, cy + 7, col::greenDim);
        c.line(cx + 58, cy + 43, cx + 10, cy + 7, col::greenDim);
        c.textCenter(160, 172, "WARP RUN", 3, col::green);
        char buf[24];
        snprintf(buf, sizeof buf, "HI %d", game_.hiScore());
        c.textCenter(160, 200, buf, 1, col::grey);
        footer("PRESS: PLAY   HOLD IN GAME: QUIT");
    }

    void drawAlert() {
        Canvas& c = g_canvas;
        bool flash = (now_ / 350) % 2;
        uint16_t bg = flash ? col::red : col::redDim;
        c.clear(bg);
        char buf[32];
        switch (alert_) {
        case A_OVERHEAT:
            c.textCenter(160, 30, "OVERHEAT", 5, col::white);
            snprintf(buf, sizeof buf, "%dF", (int)data_.coolant_f);
            c.textCenter(160, 90, buf, 7, col::white);
            c.textCenter(160, 160, "PULL OVER - HEAT ON FULL", 2, col::white);
            break;
        case A_TRANS_HOT:
            c.textCenter(160, 30, "TRANS HOT", 5, col::white);
            snprintf(buf, sizeof buf, "%dF", (int)data_.trans_f);
            c.textCenter(160, 90, buf, 7, col::white);
            c.textCenter(160, 160, "O/D OFF, EASE UP", 2, col::white);
            break;
        case A_LOW_TIRE: {
            static const char* N[4] = {"FRONT LEFT", "FRONT RIGHT", "REAR LEFT", "REAR RIGHT"};
            c.textCenter(160, 30, "LOW TIRE", 5, col::white);
            snprintf(buf, sizeof buf, "%d PSI", (int)lroundf(data_.tire_psi[lowTire_]));
            c.textCenter(160, 90, buf, 6, col::white);
            c.textCenter(160, 160, N[lowTire_], 2, col::white);
            break;
        }
        case A_LOW_VOLTS:
            c.textCenter(160, 30, "LOW VOLTS", 5, col::white);
            snprintf(buf, sizeof buf, "%.1fV", data_.battery_v);
            c.textCenter(160, 90, buf, 7, col::white);
            c.textCenter(160, 160, "CHECK ALTERNATOR", 2, col::white);
            break;
        default: break;
        }
        c.textCenter(160, 214, "PRESS TO SNOOZE 60S", 1, col::white);
    }

    void render() {
        Canvas& c = g_canvas;
        c.clear(col::black);
        if (alertShowing()) drawAlert();
        else if (inGame_) game_.draw(c, now_);
        else {
            switch (screen_) {
            case S_CLOCK:  drawClock(); break;
            case S_GAUGES: drawGauges(); break;
            case S_TIRES:  drawTires(); break;
            case S_TILT:   drawTilt(); break;
            case S_CODES:  drawCodes(); break;
            case S_GAMES:  drawGames(); break;
            default: break;
            }
        }
        if (data_.headlights_on) c.dim(120);
    }

    static constexpr int HIST = 120;

    VehicleData data_;
    Screen screen_ = S_CLOCK;
    uint32_t now_ = 0;
    bool btnDown_ = false, longFired_ = false;
    uint32_t btnT_ = 0;
    bool use24h_ = false, bigGauge_ = false, inGame_ = false;
    int bigIdx_ = 0;
    float pitchZero_ = 0, rollZero_ = 0;
    Alert alert_ = A_NONE;
    int lowTire_ = 0;
    uint32_t snoozeUntil_[A_COUNT] = {};
    float hist_[G_COUNT][HIST] = {};
    int histPos_ = 0, histCount_ = 0;
    uint32_t lastSample_ = 0;
    WarpRun game_;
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
}
