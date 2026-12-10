// Everything the UI knows about the truck. On hardware this is filled by the
// OBD2 (BLE ELM327), GPS, IMU, baro, TPMS and analog-input tasks; in the
// simulator it is filled by sim/sim.py. Every field is 4 bytes (or a char
// array at the end) so the Python ctypes mirror stays trivially in sync.
//
// Target: 1996-2002 Toyota 4Runner (3rd gen). OBD2 data is only available
// for 1996+, and Toyota of this era talks ISO 9141-2 / KWP2000, which is
// slow (~5-10 PIDs/sec total), so the firmware polls a small set of PIDs.
#pragma once
#include <stdint.h>

namespace oc {

enum Tire { FL = 0, FR = 1, RL = 2, RR = 3 };

struct VehicleData {
    // Wall clock (GPS time on hardware, system time in the sim)
    int32_t hour, minute, second;

    // Engine via OBD2. obd_connected = 0 means the dongle isn't talking.
    int32_t obd_connected;
    float rpm;
    float speed_mph;
    float coolant_f;
    float trans_f;        // < -100 means "no trans temp source"
    float intake_f;
    float throttle_pct;
    float battery_v;      // measured at the clock connector's +B pin

    // Environment
    float outside_f;
    float baro_inhg;
    float altitude_ft;
    float odometer_mi;    // firmware keeps its own odometer (GPS distance), user-settable

    // IMU (degrees, + pitch = nose up, + roll = passenger side down)
    float pitch_deg;
    float roll_deg;
    float accel_long_g;   // + = accelerating
    float accel_lat_g;    // + = turning right (pushed left)

    // GPS
    int32_t gps_fix;
    int32_t gps_sats;
    float heading_deg;

    // TPMS: FL, FR, RL, RR. psi < 0 means "no sensor".
    float tire_psi[4];
    float tire_f[4];

    // Factory clock harness
    int32_t headlights_on;  // illumination (TAIL) wire is hot -> dim the screen

    // Two-letter US state from GPS, e.g. "WA" (empty if unknown)
    char state[4];

    // Stored trouble codes, e.g. "P0171"
    int32_t dtc_count;
    char dtc[4][6];
};

}  // namespace oc
