# 4Runner dash computer

A custom replacement for the 3rd-gen 4Runner's factory clock: an ESP32-S3 with a
320×240 screen and one knob. It shows gauges, engine codes, tire pressure, tilt and
GPS, and it has an arcade game.

The **same C++ UI code** runs in a desktop simulator and on the hardware.

## Run the simulator

You need Python 3, `pygame` and `numpy` (`pip install pygame numpy`). Xcode command line
tools provide `clang++`.

```bash
make sim
```

| Input | Action |
|---|---|
| ← / → or mouse wheel | turn the knob |
| Space / Enter, or click the knob | press |
| hold Space for 0.6 s | long press = back |
| 1–8, I/J/K/L | break the fake truck: overheat, tire leak, weak alternator, codes, unplug OBD, headlights, towing, no trans sensor, tilt |

`make shots` renders every screen to `build/shots/*.png` without opening a window.

## Layout

```
core/       portable UI: app.cpp (screens, alerts, knob), warp_run.cpp (game),
            gfx.* (RGB565 canvas + 5x7 font), vehicle.h (all truck data), core_api.h
sim/        sim.py: pygame window + fake 4Runner, loads core as a shared library
firmware/   PlatformIO ESP32-S3 project; links core/ unchanged (skeleton, pins TODO)
HARDWARE.md parts list and wiring for the 3rd-gen 4Runner
```

The core never touches hardware. It gets `VehicleData` and knob events and writes into a
framebuffer. The simulator and the firmware each supply those in their own way.

## Screens

Clock → Gauges → Tires → Tilt → Codes → Games (turn to move between them).
Press on Gauges = one big gauge with a 60 s graph. Press on Tilt = zero it. Press on Clock = 12/24 h.
Overheat, hot transmission, low tire and low volts take over the screen. Press to snooze for 60 s.

## Roadmap

1. ✅ Simulator + UI core
2. Flash the core to the Waveshare board, wire up the knob
3. GPS + RTC time, IMU tilt, barometer, voltmeter
4. BLE OBD2 (ISO 9141-2 PIDs + DTCs) and a sim mode that replays a recorded drive
5. BLE TPMS
6. SD logging + a Wi-Fi page for trips
7. 12 V power, clock-harness pigtail, 3D-printed housing for the clock opening
