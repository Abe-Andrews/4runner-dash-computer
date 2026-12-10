// WARP RUN: an original vector-style tunnel shooter for the knob.
// Turn = slide along the tunnel floor, press = fire, long press = quit.
#pragma once
#include <stdint.h>
#include "gfx.h"

namespace oc {

class WarpRun {
public:
    void begin(uint32_t now);
    void turn(int dir);
    void press(uint32_t now);
    void update(uint32_t now);
    void draw(Canvas& c, uint32_t now);
    int  hiScore() const { return hi_; }

private:
    enum State { Title, Playing, Clear, Over };
    static constexpr int LANES = 8;
    static constexpr int MAX_EN = 8;
    static constexpr int MAX_SHOTS = 4;

    struct Thing { bool on; int lane; float d; };  // d: 0 = near, 1 = far

    void startLevel(uint32_t now);
    uint32_t rand32();
    void lanePoint(int lane, float d, int& x, int& y) const;
    void rectAt(float d, int& x0, int& y0, int& x1, int& y1) const;

    State st_ = Title;
    int lane_ = 3, score_ = 0, hi_ = 0, lives_ = 3, level_ = 1;
    int toSpawn_ = 0, popupScore_ = 0;
    Thing en_[MAX_EN] = {};
    Thing shots_[MAX_SHOTS] = {};
    float ring_ = 0;
    uint32_t last_ = 0, stateT_ = 0, nextSpawn_ = 0, hitFlash_ = 0;
    uint32_t seed_ = 0x1234567;
};

}  // namespace oc
