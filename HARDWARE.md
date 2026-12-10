# Hardware: 3rd-gen 4Runner (1996–2002) dash computer

> **Ready to buy?** [SHOPPING.md](SHOPPING.md) has every part with a link.

The goal is a custom computer that drops into the factory clock opening, plugs into the
factory clock connector, and uses one knob for input. Prices are rough (as of Dec 2026),
so check them before you buy.

## Before buying anything: measure your truck

1. Pull the factory clock (it pops out of the center bezel) and measure the **opening's
   width × height × depth** in mm. That decides the screen size.
2. Photograph the **clock connector** and probe it with a multimeter, key off and key in
   ACC. Find **+B (constant 12 V)**, **ACC (switched 12 V)**, **illumination (hot
   when the headlights are on)** and **ground**. Forum posts say some trucks have a second
   "dummy" plug behind the clock, so confirm which plug is live. Ideally, check against the
   factory service manual wiring diagram for your year.
3. Note your model year: **1996+ has OBD2**, which gives live engine data and codes.

## Phase 1: bench prototype (everything on your desk, USB powered)

| Part | Pick | Why | ~Price |
|---|---|---|---|
| Brain + screen | **Waveshare ESP32-S3-LCD-2.8** (non-touch). ESP32-S3R8, 16 MB flash, 8 MB PSRAM, 2.8" 240×320 IPS ST7789, SPI, microSD | Screen, MCU, Wi-Fi and BLE on one board, at the same 320×240 resolution as the simulator. Get the touch version only if you want it; we use a knob. | $20–26 |
| Knob | **EC11 rotary encoder with push switch** (e.g. Bourns PEC11R) + aluminum knob + 4 ft of 5-wire cable | The whole interface: turn, press, hold | $5–10 |
| GPS | **u-blox M10** module with an active patch antenna (e.g. SparkFun MAX-M10S breakout, or a Beitian M10 module) | Time, speed, heading, altitude, trip logging | $15–45 |
| Tilt | **LSM6DSOX** 6-axis IMU breakout (Adafruit, STEMMA QT) | Pitch and roll for the tilt screen and camp leveling | $12 |
| Weather | **BMP390** barometer breakout (Adafruit, STEMMA QT) | Altitude and storm trend | $10 |
| Clock | **DS3231** RTC + coin cell | Shows the right time the moment you turn the key, before GPS locks | $5 |
| Temps | **DS18B20** waterproof probes (5-pack) | Outside air, cab, fridge, and so on (one data wire for all of them) | $10 |
| OBD2 | **OBDLink CX** (BLE) | Its spec sheet lists **ISO 9141-2**, the protocol 3rd-gen 4Runners use, and it has low parked drain. Cheaper BLE ELM327 clones are often missing ISO 9141, so if you go cheap, confirm it works on your truck first. | $80 |
| Tires (optional) | **External BLE TPMS valve-cap sensors** (the ZEEPIN/TP630 style used by DIY ESP32 projects) | Broadcast PSI and temperature over BLE with no pairing; the ESP32 just listens | $30–50 |
| Misc | microSD (8–32 GB), STEMMA QT cables, breadboard, jumpers | | $15 |

**Phase 1 total: about $130 without TPMS, $180 with it.**

## Phase 2: in the truck

| Part | Pick | Notes |
|---|---|---|
| 12 V → 5 V | **Pololu D36V28F5** (5 V, 3.2 A, wide input) | Car power is noisy; this handles it |
| Protection | 2 A inline blade fuse, **SMBJ24A TVS diode**, reverse-polarity P-FET or Schottky | Survives load dump and jump starts |
| Power control | Run from **ACC**; read **+B** through a 100k/22k divider for the voltmeter | No parked drain; the RTC keeps time |
| Headlight dimming | **PC817 optocoupler** on the illumination wire | Screen dims with the dash lights |
| Factory plug | A **clock connector pigtail** cut from a junkyard 3rd-gen 4Runner | No cutting your harness, and you can put the factory clock back |
| Enclosure | 3D-printed housing shaped to your measured clock opening | We'll model it once you have measurements |
| Trans temp (if needed) | 2-wire GM-style or VDO 250 °F sender on an ADC input | Only if your truck/ECU doesn't report trans temp over OBD |

### If the 2.8" screen doesn't fit the clock opening

Use a **smaller 320×240 ST7789 SPI module** (2.0"–2.4", e.g. Waveshare's 2inch LCD
module) with a bare **ESP32-S3 DevKitC-1 N16R8**. Because the resolution doesn't change,
the UI code doesn't change either. Only the pin numbers in `firmware/src/main.cpp` do.

## How it all connects

```
            ACC ──fuse──TVS──[Pololu 5V]──┐
            +B ──divider──────────────────┤ADC
     ILLUM ──PC817────────────────────────┤GPIO
                                          │
   EC11 knob (A,B,SW) ────────────────────┤GPIO        ESP32-S3
   u-blox M10 GPS ───────── UART ─────────┤            + 2.8" ST7789 (SPI)
   LSM6DSOX + BMP390 + DS3231 ── I2C ─────┤            + microSD
   DS18B20 probes ───────── 1-Wire ───────┤
                                          │
   OBDLink CX (in OBD port) ~~~~ BLE ~~~~~┤
   TPMS caps ~~~~~~~~~~~~~~~~~~~ BLE ~~~~~┘
```

## Things that are specific to this truck

- **OBD2 on 1996–2002 4Runners is slow** (ISO 9141-2 / KWP2000, a handful of PIDs per
  second in total). The firmware will poll a short list, with coolant/RPM/speed fast and the
  rest slow, rather than everything at once.
- **Trans temp** may not be among the standard PIDs. We'll test what your ECU reports and add
  the sender if it doesn't report it.
- **Pre-1996 trucks** get no engine data. GPS, tilt, temps, volts, TPMS and games still work.
