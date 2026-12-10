// WARP RUN: an original vector-style tunnel shooter for the knob.
// Turn = slide along the tunnel floor, press = fire, long press = quit.
#pragma once
#include <stdint.h>
#include "game.h"

namespace oc {

class WarpRun : public Game {
public:
    const char* name() const override { return "WARP RUN"; }
    void begin(uint32_t now, const VehicleData& d) override;
    void turn(int dir) override;
    void press(uint32_t now) override;
    void update(uint32_t now, const VehicleData& d) override;
    void draw(Canvas& c, uint32_t now) override;
    void drawIcon(Canvas& c, int cx, int cy) const override;

private:
    enum State { Title, Playing, Clear, Over };
    static constexpr int LANES = 8;
    static constexpr int MAX_EN = 8;
    static constexpr int MAX_SHOTS = 4;

    struct Thing { bool on; int lane; float d; };  // d: 0 = near, 1 = far

    void startLevel(uint32_t now);
    void lanePoint(int lane, float d, int& x, int& y) const;
    void rectAt(float d, int& x0, int& y0, int& x1, int& y1) const;

    State st_ = Title;
    int lane_ = 3, score_ = 0, lives_ = 3, level_ = 1;
    int toSpawn_ = 0, popupScore_ = 0;
    Thing en_[MAX_EN] = {};
    Thing shots_[MAX_SHOTS] = {};
    float ring_ = 0;
    uint32_t last_ = 0, stateT_ = 0, nextSpawn_ = 0, hitFlash_ = 0;
};

}  // namespace oc
