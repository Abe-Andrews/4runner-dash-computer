// Tone queue. The core pushes square-wave notes; the host plays them
// (pygame in the simulator, the board's I2S speaker on hardware).
#pragma once
#include <stdint.h>

namespace oc {
namespace snd {

void enable(bool on);
bool enabled();
void tone(uint16_t hz, uint16_t ms);  // hz = 0 is a rest
bool next(uint16_t& hz, uint16_t& ms);

// Ready-made effects
void click();    // knob detent
void select();   // press
void back();     // long press
void shoot();
void boom();
void hurt();
void win();
void lose();
void alarm();
void chime();    // boot / new record
void fanfare();  // odometer milestone

}  // namespace snd
}  // namespace oc
