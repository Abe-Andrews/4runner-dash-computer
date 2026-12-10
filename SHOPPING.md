# Shopping list

Prices are what each store listed when I looked (Dec 2026); check stock before ordering.
Links marked **(search)** go to a search page because any brand works for that part.
See [HARDWARE.md](HARDWARE.md) for why each part was picked and how it all connects.

## Before you buy: measure the clock opening

Pull the factory clock and measure the opening (width × height × depth). The 2.8" board
below is the first choice; if it's too big, see the smaller option at the bottom.

## Phase 1: bench prototype (desk, USB power)

| ✓ | Part | Get it | Qty | ~Price |
|---|---|---|---|---|
| ☐ | **Waveshare ESP32-S3 2.8" 240×320 board.** Non-touch "ESP32-S3-LCD-2.8" is all we need; the touch version also works. Don't buy the "2.8B" or "2.8C", which are different screens. | [The Pi Hut (non-touch)](https://thepihut.com/products/esp32-s3-development-board-with-2-8-ips-lcd-display-240-x-320) · [Waveshare (touch)](https://www.waveshare.com/esp32-s3-touch-lcd-2.8.htm) | 1 | $20–26 |
| ☐ | **Rotary encoder with push switch**, Bourns PEC11R-4220K-S0024 (24 detents, 6 mm shaft) | [DigiKey](https://www.digikey.com/en/products/detail/bourns-inc/PEC11R-4220K-S0024/6164059) | 2 (one spare) | $2.20 ea |
| ☐ | **Knob** for a 6 mm shaft, aluminum, ~20 mm | [Amazon (search)](https://www.amazon.com/s?k=6mm+shaft+aluminum+knob) | 1 | $8 |
| ☐ | **5-conductor cable**, 22–24 AWG, ~5 ft, for the knob | [Amazon (search)](https://www.amazon.com/s?k=22+awg+5+conductor+cable) | 1 | $10 |
| ☐ | **GPS**: SparkFun MAX-M10S breakout (u-blox M10). It was on backorder when I checked. | [SparkFun](https://www.sparkfun.com/sparkfun-gnss-receiver-breakout-max-m10s-qwiic.html) | 1 | $46 |
| ☐ | **GPS antenna**, magnetic, active, 3 m, SMA | [SparkFun GPS-14986](https://www.sparkfun.com/gps-gnss-magnetic-mount-antenna-3m-sma.html) | 1 | $15 |
| ☐ | **SMA-to-u.FL adapter cable** (connects the antenna to the GPS board) | [SparkFun (search)](https://www.sparkfun.com/search/results?term=u.fl+sma) | 1 | $5 |
| ☐ | **IMU (tilt + g-meter)**: Adafruit LSM6DSOX, STEMMA QT | [Adafruit 4438](https://www.adafruit.com/products/4438) | 1 | $12 |
| ☐ | **Barometer**: Adafruit BMP390, STEMMA QT | [Adafruit 4816](https://www.adafruit.com/product/4816) | 1 | $11 |
| ☐ | **Real-time clock**: Adafruit DS3231, STEMMA QT | [Adafruit 5188](https://www.adafruit.com/products/5188) | 1 | $14 |
| ☐ | **CR1220 coin cell** for the clock (not included with it) | [Amazon (search)](https://www.amazon.com/s?k=CR1220+battery) | 1 | $5 |
| ☐ | **STEMMA QT / Qwiic cables**: 100 mm sensor-to-sensor, plus one with male header pins for the ESP32 board | [Adafruit (search)](https://www.adafruit.com/search?q=stemma+qt+cable) | 4 + 1 | $1–1.50 ea |
| ☐ | **Temperature probes**: DS18B20 waterproof (outside air, cab, fridge…) | [Adafruit 381](https://www.adafruit.com/products/381) (single, includes resistor) · [5-pack (search)](https://www.amazon.com/s?k=DS18B20+waterproof+5+pack) | 2–5 | $10 |
| ☐ | **OBD2 dongle**: OBDLink CX (BLE, documented ISO 9141-2 support, which your 4Runner uses) | [OBDLink / ScanTool](https://scantool.net/obdlink-cx/) | 1 | $80 |
| ☐ | **microSD**, 16–32 GB, "high endurance" (survives dash heat) | [Amazon (search)](https://www.amazon.com/s?k=high+endurance+microsd+32gb) | 1 | $10 |
| ☐ | **Breadboard + jumper wires** kit | [Amazon (search)](https://www.amazon.com/s?k=breadboard+jumper+wire+kit) | 1 | $10 |

**Phase 1 total: about $270**, or about $190 if you skip the OBDLink and test engine data later.

### Hold off for now

| Part | Why wait |
|---|---|
| **BLE TPMS valve-cap sensors** | Brands don't publish their Bluetooth formats, and DIY projects have decoded only some models. Once the board is running, we'll scan for a specific model and confirm it decodes before you spend $30–50. The [ESP32 BLE TPMS project](https://instructables.com/BLE-Direct-Tire-Pressure-Monitoring-System-TPMS-Di) lists models known to work. |

## Phase 2: in the truck

| ✓ | Part | Get it | Qty | ~Price |
|---|---|---|---|---|
| ☐ | **12 V → 5 V regulator**: Pololu D36V28F5 (5.3–50 V in, reverse-voltage protected) | [Pololu 3782](https://www.pololu.com/product/3782) | 1 | $22 |
| ☐ | **Inline blade-fuse holder + 2 A fuses** | [Amazon (search)](https://www.amazon.com/s?k=inline+atc+fuse+holder+waterproof) | 1 | $8 |
| ☐ | **TVS diode SMBJ24A** (load-dump / jump-start spikes) | [DigiKey (search)](https://www.digikey.com/en/products/result?keywords=SMBJ24A) | 2 | $0.50 ea |
| ☐ | **PC817 optocoupler** (headlight-dimming input) | [DigiKey (search)](https://www.digikey.com/en/products/result?keywords=PC817) | 2 | $0.50 ea |
| ☐ | **Resistor kit** (100k + 22k for the voltmeter, assorted) | [Amazon (search)](https://www.amazon.com/s?k=resistor+kit+1%2F4w) | 1 | $8 |
| ☐ | **A used factory clock** from a 1996–2002 4Runner. A dead one is fine: we take its connector so the dash plugs in with no cutting. | [eBay (search)](https://www.ebay.com/sch/i.html?_nkw=1996-2002+4runner+dash+clock) | 1 | $15–30 |
| ☐ | **ASA or PETG filament** (or a print service) for the housing. PLA warps in a hot dash. | [Amazon (search)](https://www.amazon.com/s?k=ASA+filament+1.75+black) | 1 | $25 |

**Phase 2 total: about $80.**

## Smaller-screen option (only if 2.8" won't fit)

| Part | Get it | ~Price |
|---|---|---|
| Waveshare 2" 240×320 ST7789 SPI LCD module | [Waveshare (search)](https://www.waveshare.com/catalogsearch/result/?q=2inch+lcd+module) | $12 |
| ESP32-S3-DevKitC-1 **N16R8** (16 MB flash, 8 MB PSRAM) | [DigiKey (search)](https://www.digikey.com/en/products/result?keywords=ESP32-S3-DevKitC-1-N16R8) | $15 |

The UI code doesn't change, because the resolution is the same. Only the pin numbers in
`firmware/src/main.cpp` change.
