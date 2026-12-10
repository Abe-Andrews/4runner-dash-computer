// Common interface for the arcade games.
// Knob: turn -> turn(), press -> press(). Long press is handled by the app (quit).
#pragma once
#include <stdint.h>

#include "gfx.h"
#include "vehicle.h"

namespace oc {

class Game {
public:
    virtual ~Game() {}
    virtual const char* name() const = 0;
    virtual void begin(uint32_t now, const VehicleData& d) = 0;
    virtual void turn(int dir) = 0;
    virtual void press(uint32_t now) = 0;
    virtual void update(uint32_t now, const VehicleData& d) = 0;
    virtual void draw(Canvas& c, uint32_t now) = 0;
    // 64x48 menu icon centered on (cx, cy)
    virtual void drawIcon(Canvas& c, int cx, int cy) const = 0;
    int hiScore() const { return hi_; }
    void setHiScore(int v) { hi_ = v; }

protected:
    int hi_ = 0;
    uint32_t seed_ = 0x9E3779B9u;
    uint32_t rand32() {
        seed_ ^= seed_ << 13; seed_ ^= seed_ >> 17; seed_ ^= seed_ << 5;
        return seed_;
    }
    float randf() { return (rand32() & 0xFFFFFF) / (float)0x1000000; }
};

}  // namespace oc
