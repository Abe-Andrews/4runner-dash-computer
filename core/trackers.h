// Performance timers, lifetime records, states visited, odometer milestones.
#pragma once
#include <stdint.h>

#include "vehicle.h"

namespace oc {

// ---------------------------------------------------------------- perf ----
struct Perf {
    enum Phase { Armed, Running, Idle };
    Phase phase = Idle;
    uint32_t t0 = 0;
    bool done60 = false, doneQ = false;
    float last060 = -1, best060 = -1;
    float qDist = 0, lastQ = -1, bestQ = -1, lastTrap = 0;
    float gLong = 0, gLat = 0, peakG = 0;
    static constexpr int TRAIL = 24;
    float trailX[TRAIL] = {}, trailY[TRAIL] = {};
    int trailPos = 0;
    uint32_t lastTrail = 0, lastT = 0;
    // events for the app (cleared by the app after reading)
    bool ev060 = false, evQ = false;

    void update(uint32_t now, const VehicleData& d);
    float runningSecs(uint32_t now) const { return phase == Running ? (now - t0) / 1000.0f : 0; }
};

// ------------------------------------------------------------- records ----
enum RecordId { R_ALT, R_SPEED, R_DRIVE, R_PITCH, R_ROLL, R_G, R_COUNT };

struct RecordValues {
    float v[R_COUNT];
    uint32_t statesLo, statesHi;  // 51-bit mask (50 states + DC)
};

struct Records {
    RecordValues rec = {};
    RecordValues sessionStart = {};
    bool toasted[R_COUNT] = {};
    float driveMi = 0;
    float lastOdo = -1;
    uint32_t lastT = 0;

    // events for the app
    int evRecord = -1;        // RecordId just beaten this session
    int evState = -1;         // state index just visited for the first time
    int evMilestone = 0;      // odometer milestone just crossed (miles), 0 = none

    void begin();             // call after loading saved values
    void update(uint32_t now, const VehicleData& d, float peakG);
    int statesVisited() const;
    bool visited(int idx) const;
};

constexpr int STATE_COUNT = 51;
const char* stateCode(int idx);
const char* stateName(int idx);
int stateIndex(const char* code);  // -1 if unknown

const char* recordLabel(int id);
void formatRecord(int id, float v, char* buf, int n);

}  // namespace oc
