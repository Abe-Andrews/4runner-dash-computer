// The other arcade games. All original designs.
#pragma once
#include "game.h"

namespace oc {

// TILT LANDER: set a lander down on the pad.
//   KNOB mode: turn = rotate ship, press = engine on/off.
//   TILT mode: the truck's roll steers the ship, turn = throttle.
//   (TILT is a party trick when parked; KNOB is the practical mode.)
class TiltLander : public Game {
public:
    const char* name() const override { return "TILT LANDER"; }
    void begin(uint32_t now, const VehicleData& d) override;
    void turn(int dir) override;
    void press(uint32_t now) override;
    void update(uint32_t now, const VehicleData& d) override;
    void draw(Canvas& c, uint32_t now) override;
    void drawIcon(Canvas& c, int cx, int cy) const override;

private:
    enum State { Title, Fly, Landed, Crashed };
    static constexpr int NPTS = 33;  // terrain points every 10 px
    void newRound(const VehicleData& d);
    float groundAt(float x) const;

    State st_ = Title;
    bool tiltMode_ = false, engine_ = false;
    int throttle_ = 0;  // 0..10, TILT mode
    float x_ = 160, y_ = 50, vx_ = 0, vy_ = 0, angle_ = 0, fuel_ = 100;
    float rollZero_ = 0, roll_ = 0;
    int ty_[NPTS] = {};
    int pad_ = 10, padMult_ = 2, score_ = 0, round_ = 1, lastPoints_ = 0;
    uint32_t last_ = 0, stateT_ = 0;
};

// ROCK CRAWL: get the truck over the trail without breaking it.
//   Turn = speed (R, N, 1-4). Press = shift 2HI <-> 4LO.
//   4LO climbs steep ledges but is slow; speed over rocks = damage.
class RockCrawl : public Game {
public:
    const char* name() const override { return "ROCK CRAWL"; }
    void begin(uint32_t now, const VehicleData& d) override;
    void turn(int dir) override;
    void press(uint32_t now) override;
    void update(uint32_t now, const VehicleData& d) override;
    void draw(Canvas& c, uint32_t now) override;
    void drawIcon(Canvas& c, int cx, int cy) const override;

private:
    enum State { Title, Drive, Finished, Broken };
    static constexpr int NCOL = 300, COLW = 8, WB = 34;
    void generate();
    float heightAt(float x) const;
    bool rockyAt(float x) const;
    float slopeDeg() const;

    State st_ = Title;
    float h_[NCOL] = {};
    uint8_t rocky_[NCOL] = {};
    float x_ = 40, v_ = 0, damage_ = 0, camH_ = 0, wheelRot_ = 0;
    int gear_ = 0;  // -1 R, 0 N, 1..4
    bool low_ = false, spinning_ = false;
    const char* reason_ = "";
    int score_ = 0;
    uint32_t last_ = 0, startT_ = 0, endT_ = 0;
};

// TRAIL SNAKE: grab fuel cans, don't hit rocks, walls or your own trail.
//   Turn = steer left/right. Press = pause.
class TrailSnake : public Game {
public:
    const char* name() const override { return "TRAIL SNAKE"; }
    void begin(uint32_t now, const VehicleData& d) override;
    void turn(int dir) override;
    void press(uint32_t now) override;
    void update(uint32_t now, const VehicleData& d) override;
    void draw(Canvas& c, uint32_t now) override;
    void drawIcon(Canvas& c, int cx, int cy) const override;

private:
    enum State { Title, Playing, Paused, Over };
    static constexpr int COLS = 20, ROWS = 13, CELL = 16, OY = 30, MAXLEN = COLS * ROWS, MAXROCK = 24;
    void reset(uint32_t now);
    bool occupied(int x, int y, bool includeTail) const;
    void placeFood();

    State st_ = Title;
    int8_t sx_[MAXLEN], sy_[MAXLEN];
    int len_ = 0, head_ = 0;  // ring buffer: head_ is newest
    int dir_ = 0, pendingTurn_[2] = {0, 0}, pending_ = 0;
    int fx_ = 0, fy_ = 0, eaten_ = 0, score_ = 0;
    int rx_[MAXROCK], ry_[MAXROCK], rocks_ = 0;
    uint32_t nextStep_ = 0, stateT_ = 0;
};

}  // namespace oc
