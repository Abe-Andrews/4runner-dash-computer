#include "trackers.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

namespace oc {

// ---------------------------------------------------------------- perf ----
void Perf::update(uint32_t now, const VehicleData& d) {
    float dt = lastT ? (now - lastT) / 1000.0f : 0;
    lastT = now;
    if (dt > 0.2f) dt = 0.2f;

    gLong = d.accel_long_g;
    gLat = d.accel_lat_g;
    float g = sqrtf(gLong * gLong + gLat * gLat);
    if (g > 1.5f) {  // a truck can't do this: sensor glitch or pothole spike, ignore it
        gLong = gLat = 0;
        g = 0;
    }
    if (g > peakG) peakG = g;
    if (now - lastTrail >= 80) {
        lastTrail = now;
        trailX[trailPos] = gLat;
        trailY[trailPos] = gLong;
        trailPos = (trailPos + 1) % TRAIL;
    }

    float v = d.speed_mph;
    if (v < 0.5f) {
        phase = Armed;  // stopped: ready for a launch (also aborts a run)
        done60 = doneQ = false;
        return;
    }
    if (phase == Armed && v >= 1.0f) {
        phase = Running;
        t0 = now;
        qDist = 0;
    }
    if (phase != Running) return;

    qDist += v * dt / 3600.0f;
    float secs = (now - t0) / 1000.0f;
    if (!done60 && v >= 60.0f) {
        done60 = true;
        last060 = secs;
        if (best060 < 0 || secs < best060) best060 = secs;
        ev060 = true;
    }
    if (!doneQ && qDist >= 0.25f) {
        doneQ = true;
        lastQ = secs;
        lastTrap = v;
        if (bestQ < 0 || secs < bestQ) bestQ = secs;
        evQ = true;
    }
    if ((done60 && doneQ) || secs > 60) phase = Idle;
}

// ------------------------------------------------------------- states -----
static const char* CODES[STATE_COUNT] = {
    "AK", "AL", "AR", "AZ", "CA", "CO", "CT", "DC", "DE", "FL", "GA", "HI", "IA", "ID", "IL", "IN", "KS",
    "KY", "LA", "MA", "MD", "ME", "MI", "MN", "MO", "MS", "MT", "NC", "ND", "NE", "NH", "NJ", "NM", "NV",
    "NY", "OH", "OK", "OR", "PA", "RI", "SC", "SD", "TN", "TX", "UT", "VA", "VT", "WA", "WI", "WV", "WY"};
static const char* NAMES[STATE_COUNT] = {
    "ALASKA", "ALABAMA", "ARKANSAS", "ARIZONA", "CALIFORNIA", "COLORADO", "CONNECTICUT", "D.C.", "DELAWARE",
    "FLORIDA", "GEORGIA", "HAWAII", "IOWA", "IDAHO", "ILLINOIS", "INDIANA", "KANSAS", "KENTUCKY", "LOUISIANA",
    "MASSACHUSETTS", "MARYLAND", "MAINE", "MICHIGAN", "MINNESOTA", "MISSOURI", "MISSISSIPPI", "MONTANA",
    "NORTH CAROLINA", "NORTH DAKOTA", "NEBRASKA", "NEW HAMPSHIRE", "NEW JERSEY", "NEW MEXICO", "NEVADA",
    "NEW YORK", "OHIO", "OKLAHOMA", "OREGON", "PENNSYLVANIA", "RHODE ISLAND", "SOUTH CAROLINA", "SOUTH DAKOTA",
    "TENNESSEE", "TEXAS", "UTAH", "VIRGINIA", "VERMONT", "WASHINGTON", "WISCONSIN", "WEST VIRGINIA", "WYOMING"};

const char* stateCode(int i) { return (i >= 0 && i < STATE_COUNT) ? CODES[i] : "--"; }
const char* stateName(int i) { return (i >= 0 && i < STATE_COUNT) ? NAMES[i] : ""; }
int stateIndex(const char* code) {
    if (!code || !code[0]) return -1;
    for (int i = 0; i < STATE_COUNT; ++i)
        if (CODES[i][0] == code[0] && CODES[i][1] == code[1]) return i;
    return -1;
}

// ------------------------------------------------------------- records ----
static const char* LABELS[R_COUNT] = {"HIGHEST", "TOP SPEED", "LONGEST DRIVE", "STEEPEST PITCH", "MOST ROLL", "PEAK G"};
const char* recordLabel(int id) { return (id >= 0 && id < R_COUNT) ? LABELS[id] : ""; }

void formatRecord(int id, float v, char* buf, int n) {
    switch (id) {
    case R_ALT:   snprintf(buf, n, "%d FT", (int)v); break;
    case R_SPEED: snprintf(buf, n, "%d MPH", (int)v); break;
    case R_DRIVE: snprintf(buf, n, "%.1f MI", v); break;
    case R_PITCH:
    case R_ROLL:  snprintf(buf, n, "%d DEG", (int)v); break;
    case R_G:     snprintf(buf, n, "%.2f G", v); break;
    default:      snprintf(buf, n, "%.1f", v); break;
    }
}

bool Records::visited(int i) const {
    if (i < 0 || i >= STATE_COUNT) return false;
    return i < 32 ? (rec.statesLo >> i) & 1 : (rec.statesHi >> (i - 32)) & 1;
}

int Records::statesVisited() const {
    int n = 0;
    for (int i = 0; i < STATE_COUNT; ++i) n += visited(i);
    return n;
}

void Records::begin() {
    sessionStart = rec;
    memset(toasted, 0, sizeof toasted);
    driveMi = 0;
    lastOdo = -1;
}

void Records::update(uint32_t now, const VehicleData& d, float peakG) {
    float dt = lastT ? (now - lastT) / 1000.0f : 0;
    lastT = now;
    if (dt > 0.2f) dt = 0.2f;
    driveMi += d.speed_mph * dt / 3600.0f;

    float cur[R_COUNT] = {
        d.gps_fix ? d.altitude_ft : 0,
        d.gps_fix ? d.speed_mph : 0,
        driveMi,
        fabsf(d.pitch_deg),
        fabsf(d.roll_deg),
        peakG,
    };
    // A minimum margin over the old record before we celebrate, so noise doesn't spam toasts
    static const float MARGIN[R_COUNT] = {50, 1, 1, 1, 1, 0.02f};
    for (int i = 0; i < R_COUNT; ++i) {
        if (cur[i] > rec.v[i]) rec.v[i] = cur[i];
        if (!toasted[i] && sessionStart.v[i] > 0 && cur[i] > sessionStart.v[i] + MARGIN[i]) {
            toasted[i] = true;
            evRecord = i;
        }
    }

    int si = stateIndex(d.state);
    if (si >= 0 && !visited(si)) {
        if (si < 32) rec.statesLo |= 1u << si;
        else rec.statesHi |= 1u << (si - 32);
        evState = si;
    }

    if (d.odometer_mi > 0) {
        // only celebrate miles actually driven: a big jump means the odometer was set
        if (lastOdo > 0 && d.odometer_mi - lastOdo < 5 && (int)(d.odometer_mi / 10000) > (int)(lastOdo / 10000))
            evMilestone = (int)(d.odometer_mi / 10000) * 10000;
        lastOdo = d.odometer_mi;
    }
}

}  // namespace oc
