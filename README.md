# 4Runner dash computer

A custom replacement for the 3rd-gen (1996–2002) 4Runner's factory clock: an ESP32-S3,
a 320×240 screen and one knob. It shows gauges, engine codes, tire pressure, tilt,
GPS, performance timers and records. It also has four arcade games and a virtual pet
white Lab.

The **same C++ UI code** runs in a desktop simulator and on the hardware.

- **Parts to buy:** [SHOPPING.md](SHOPPING.md)
- **Why those parts, and wiring:** [HARDWARE.md](HARDWARE.md)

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
| hold Space for 0.6 s | back |
| P | park / drive |
| 9 | launch (times 0–60 and the quarter mile) |
| 0 | cross into the next state |
| M | roll the odometer up to 300,000 (fireworks) |
| I/K, J/L | pitch, roll |
| 1–8 | break the truck: overheat, tire leak, weak alternator, codes, unplug OBD, headlights, towing, no trans sensor |

Settings, high scores, records and the dog's stats are saved to `build/save.bin`.
`make shots` renders every screen to `build/shots/*.png` without opening a window.

## Navigation

Nothing is more than two clicks away:

```
HOME (clock + your favorite faces)
  turn  = flip between favorites (pick them in Settings > Home faces)
  press = APPS
      APPS: a 3x3 grid
        GAUGES  TIRES   TILT
        PERF    BAILEY  RECORDS
        CODES   GAMES   SETTINGS
      turn = move, press = open, hold = back to HOME
          inside an app: hold = back to APPS
```

Overheat, hot transmission, low tire and low volts take over the screen from anywhere.
Press to snooze for 60 s.

## What's on it

| App | What it does |
|---|---|
| **Gauges** | 4 tiles. Press one for a big view with a 60-second graph; turn to step through all 6 gauges |
| **Tires** | PSI and temperature at each corner (BLE TPMS) |
| **Tilt** | Pitch and roll; press to zero on level ground |
| **Perf** | 0–60 and quarter-mile timers that arm when you stop and time automatically, plus a g-meter with a trail and peak |
| **Bailey** | A chunky retro pixel-art Bailey, the cream Lab: rosy nose, tan ear edges and brows, freckles, black collar with a blue paw tag. Feed her, play fetch with a rubber duck, pet her, put her down for a nap. She hangs out by her pond, where mallards paddle back and forth. |
| **Records** | Highest elevation, top speed, longest drive, steepest pitch, most roll, peak g, odometer. Turn for a map of the states you've visited. |
| **Codes** | Stored engine codes (1996+, via OBD2) |
| **Games** | **Warp Run** (tunnel shooter), **Tilt Lander** (land on the pad; KNOB mode, or TILT mode steered by the truck's roll), **Rock Crawl** (pick speed and 2HI/4LO to get over the trail without breaking an axle), **Trail Snake** (grab fuel cans, dodge rocks) |
| **Settings** | Theme (Classic, VFD teal, CRT green, Night red), sound, 12/24 h, boot animation, home faces, reset records |

Extras: a boot animation (sunrise over a ridge), sound effects, "new record" and
"welcome to Oregon" pop-ups, and fireworks every 10,000 miles.

Her sprite is the `DOG` pixel grid at the top of `core/pet.cpp`; her name is `PET_NAME` in `core/pet.h`.

## Layout

```
core/       portable UI, no hardware code
  app.cpp         navigation, screens, alerts, pop-ups, save format
  pet.cpp         the virtual Lab (pixel sprites, ducks, pond)
  warp_run.cpp, tilt_lander.cpp, rock_crawl.cpp, trail_snake.cpp
  trackers.cpp    perf timers, records, states, milestones
  theme.cpp, sound.cpp, gfx.cpp (RGB565 canvas + 5x7 font), vehicle.h, core_api.h
sim/sim.py  pygame window, sound, fake 4Runner, save file
firmware/   PlatformIO ESP32-S3 project; links core/ unchanged (skeleton, pins TODO)
```

The core never touches hardware. It gets `VehicleData` and knob events, writes a
framebuffer, queues tones and hands back a small save blob. The simulator and the
firmware each supply those in their own way.

## Roadmap

1. ✅ Simulator, UI core, fun features
2. Flash the core to the Waveshare board and wire the knob
3. GPS + RTC time, IMU tilt/g, barometer, voltmeter, odometer
4. BLE OBD2 (ISO 9141-2 PIDs + DTCs), plus a sim mode that replays a recorded drive
5. BLE TPMS
6. SD logging and a Wi-Fi page for trips
7. 12 V power, clock-harness connector, 3D-printed housing for the clock opening
