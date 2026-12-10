// The only interface between the UI core and the outside world.
// Simulator: loaded as a shared library through Python ctypes.
// ESP32: called directly from firmware/src/main.cpp.
#pragma once
#include <stdint.h>
#include "vehicle.h"

#ifdef __cplusplus
extern "C" {
#endif

// Knob events (the whole interface is one rotary encoder with a push switch)
enum {
    OC_KNOB_CW      = 1,
    OC_KNOB_CCW     = 2,
    OC_BUTTON_DOWN  = 3,
    OC_BUTTON_UP    = 4,
};

void      oc_init(void);
void      oc_input(int event, uint32_t now_ms);
// Advances state and redraws the full 320x240 frame.
void      oc_tick(uint32_t now_ms, const oc::VehicleData* data);
// 320*240 RGB565 pixels, row-major, native byte order.
uint16_t* oc_framebuffer(void);
int       oc_width(void);
int       oc_height(void);
int       oc_vehicle_data_size(void);  // sanity check for the ctypes mirror

#ifdef __cplusplus
}
#endif
