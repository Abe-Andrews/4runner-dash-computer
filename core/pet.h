// Virtual pet: Bailey, a cream American Lab who loves ducks. Chunky retro pixel art.
//   Turn = pick an action (FEED / FETCH / PET / NAP), press = do it.
//   Her stats drift down over time. She always hangs out by her duck pond.
#pragma once
#include <stdint.h>

#include "gfx.h"
#include "vehicle.h"

namespace oc {

static const char* const PET_NAME = "BAILEY";

class Pet {
public:
    enum Action { ACT_FEED, ACT_FETCH, ACT_PET, ACT_NAP, ACT_COUNT };

    float food = 80, fun = 80, energy = 80;  // 0..100, persisted

    void turn(int dir);
    void press(uint32_t now);
    void update(uint32_t now, const VehicleData& d);
    // interactive = shown as the app (action bar) vs. a home face
    void draw(Canvas& c, uint32_t now, bool interactive, int hour);
    const char* mood() const;

private:
    enum Anim { AN_IDLE, AN_FEED, AN_FETCH, AN_PET, AN_NAP };
    void drawScene(Canvas& c, uint32_t now, int hour);
    void drawDog(Canvas& c, int x, int y, uint32_t now, bool happy, bool sad, bool eyesClosed, bool duckInMouth, int s);

    int sel_ = 0;
    Anim anim_ = AN_IDLE;
    uint32_t animT_ = 0, last_ = 0;
    uint32_t nextWoof_ = 9000, woofT_ = 0;
};

}  // namespace oc
