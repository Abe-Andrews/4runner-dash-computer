#include "sound.h"

namespace oc {
namespace snd {

static const int N = 64;
static uint16_t qHz[N], qMs[N];
static int head = 0, tail = 0;
static bool on = true;

void enable(bool e) { on = e; if (!e) head = tail = 0; }
bool enabled() { return on; }

void tone(uint16_t hz, uint16_t ms) {
    if (!on) return;
    int nt = (tail + 1) % N;
    if (nt == head) return;  // full: drop
    qHz[tail] = hz;
    qMs[tail] = ms;
    tail = nt;
}

bool next(uint16_t& hz, uint16_t& ms) {
    if (head == tail) return false;
    hz = qHz[head];
    ms = qMs[head];
    head = (head + 1) % N;
    return true;
}

void click()   { tone(2200, 4); }
void select()  { tone(1320, 25); }
void back()    { tone(660, 30); tone(440, 40); }
void shoot()   { tone(1760, 18); tone(1320, 18); }
void boom()    { tone(180, 30); tone(120, 50); tone(80, 60); }
void hurt()    { tone(330, 80); tone(220, 80); tone(150, 140); }
void win()     { tone(784, 70); tone(988, 70); tone(1175, 70); tone(1568, 160); }
void lose()    { tone(392, 150); tone(330, 150); tone(262, 150); tone(196, 300); }
void alarm()   { tone(1800, 120); tone(0, 60); tone(1800, 120); tone(0, 60); tone(1800, 120); }
void chime()   { tone(659, 90); tone(988, 90); tone(1319, 220); }
void fanfare() {
    tone(523, 110); tone(659, 110); tone(784, 110); tone(1047, 220);
    tone(0, 60); tone(784, 110); tone(1047, 400);
}

}  // namespace snd
}  // namespace oc
