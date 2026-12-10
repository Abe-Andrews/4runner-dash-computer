// ESP32-S3 entry point. Skeleton: display + knob + core loop are wired up;
// sensor tasks are stubs that we'll fill in one at a time.
//
// !!! Pin numbers below are PLACEHOLDERS. Fill them in from the wiki of the
// exact board you buy (Waveshare ESP32-S3-LCD-2.8 lists its LCD pins there)
// and from how you wire the encoder. Not compiled or flashed yet.
#include <Arduino.h>
#define LGFX_USE_V1
#include <LovyanGFX.hpp>
#include <Preferences.h>

#include "core_api.h"

// ---------------------------------------------------------------- pins -----
static constexpr int PIN_LCD_SCLK = -1;  // TODO
static constexpr int PIN_LCD_MOSI = -1;  // TODO
static constexpr int PIN_LCD_DC   = -1;  // TODO
static constexpr int PIN_LCD_CS   = -1;  // TODO
static constexpr int PIN_LCD_RST  = -1;  // TODO
static constexpr int PIN_LCD_BL   = -1;  // TODO (PWM backlight)
static constexpr int PIN_ENC_A    = -1;  // TODO rotary encoder A
static constexpr int PIN_ENC_B    = -1;  // TODO rotary encoder B
static constexpr int PIN_ENC_SW   = -1;  // TODO encoder push switch (to GND)
static constexpr int PIN_VBAT_ADC = -1;  // TODO +B through divider (e.g. 100k/22k) + TVS
static constexpr int PIN_ILLUM    = -1;  // TODO clock-harness illumination wire via optocoupler
static constexpr int PIN_SPEAKER  = -1;  // TODO speaker/amp input (or I2S, see playTones)

// --------------------------------------------------------------- display ---
class LGFX : public lgfx::LGFX_Device {
    lgfx::Panel_ST7789 panel_;
    lgfx::Bus_SPI bus_;
    lgfx::Light_PWM light_;

public:
    LGFX() {
        auto b = bus_.config();
        b.spi_host = SPI2_HOST;
        b.freq_write = 80000000;
        b.pin_sclk = PIN_LCD_SCLK;
        b.pin_mosi = PIN_LCD_MOSI;
        b.pin_miso = -1;
        b.pin_dc = PIN_LCD_DC;
        bus_.config(b);
        panel_.setBus(&bus_);

        auto p = panel_.config();
        p.pin_cs = PIN_LCD_CS;
        p.pin_rst = PIN_LCD_RST;
        p.panel_width = 240;
        p.panel_height = 320;
        p.invert = true;  // most IPS ST7789 panels need this
        panel_.config(p);

        auto l = light_.config();
        l.pin_bl = PIN_LCD_BL;
        l.pwm_channel = 7;
        light_.config(l);
        panel_.setLight(&light_);
        setPanel(&panel_);
    }
};

static LGFX lcd;
static oc::VehicleData data;
static Preferences prefs;

// --------------------------------------------------------------- saving ----
// Settings, high scores, records and the dog's stats live in NVS flash.
static void loadSave() {
    prefs.begin("dash", false);
    int n = oc_persist_size();
    uint8_t buf[256];
    if (n <= (int)sizeof buf && prefs.getBytesLength("blob") == (size_t)n) {
        prefs.getBytes("blob", buf, n);
        oc_persist_set(buf, n);
    }
}

static void saveIfDirty(uint32_t now) {
    static uint32_t last = 0;
    if (now - last < 30000 || !oc_persist_dirty()) return;  // at most every 30 s: spare the flash
    last = now;
    uint8_t buf[256];
    oc_persist_get(buf);
    prefs.putBytes("blob", buf, oc_persist_size());
}

// ---------------------------------------------------------------- sound ----
// Simple non-blocking square-wave player using LEDC tone(). Swap for I2S if
// the board's speaker sits behind an I2S amp.
static void playTones(uint32_t now) {
    static uint32_t busyUntil = 0;
    if (PIN_SPEAKER < 0 || now < busyUntil) return;
    uint16_t hz, ms;
    if (!oc_sound_next(&hz, &ms)) { noTone(PIN_SPEAKER); return; }
    if (hz) tone(PIN_SPEAKER, hz, ms);
    else noTone(PIN_SPEAKER);
    busyUntil = now + ms;
}

// ------------------------------------------------------------- encoder -----
static volatile int encSteps = 0;
static void IRAM_ATTR onEncoder() {
    static uint8_t prev = 0;
    static const int8_t T[16] = {0, -1, 1, 0, 1, 0, 0, -1, -1, 0, 0, 1, 0, 1, -1, 0};
    prev = (uint8_t)((prev << 2) | (digitalRead(PIN_ENC_A) << 1) | digitalRead(PIN_ENC_B)) & 0x0F;
    encSteps += T[prev];
}

static void pollKnob(uint32_t now) {
    static int acc = 0;
    static bool lastSw = false;
    noInterrupts();
    acc += encSteps;
    encSteps = 0;
    interrupts();
    while (acc >= 4) { oc_input(OC_KNOB_CW, now); acc -= 4; }   // 4 transitions per detent
    while (acc <= -4) { oc_input(OC_KNOB_CCW, now); acc += 4; }
    bool sw = digitalRead(PIN_ENC_SW) == LOW;
    if (sw != lastSw) { oc_input(sw ? OC_BUTTON_DOWN : OC_BUTTON_UP, now); lastSw = sw; }
}

// ------------------------------------------------------------- sensors -----
// Each of these becomes its own module/task as we build out the hardware:
//   obd.cpp   - BLE central -> ELM327 dongle, ISO 9141-2 PIDs 0x05 0x0C 0x0D 0x0F 0x11, Mode 03 DTCs
//   gps.cpp   - u-blox M10 over UART (TinyGPSPlus), time + position + heading
//   imu.cpp   - LSM6DSOX pitch/roll; baro.cpp - BMP390
//   tpms.cpp  - passive BLE scan for tire sensor advertisements
//   log.cpp   - 1 Hz CSV to microSD
//   odo.cpp   - own odometer from GPS distance (also needs accel_* from the IMU)
static void readSensors() {
    int raw = analogReadMilliVolts(PIN_VBAT_ADC);
    data.battery_v = raw / 1000.0f * (122.0f / 22.0f);  // matches a 100k/22k divider
    data.headlights_on = digitalRead(PIN_ILLUM) == LOW;
    data.obd_connected = 0;  // until obd.cpp exists
    data.trans_f = -999;
    for (int i = 0; i < 4; ++i) data.tire_psi[i] = -1;
}

void setup() {
    Serial.begin(115200);
    pinMode(PIN_ENC_A, INPUT_PULLUP);
    pinMode(PIN_ENC_B, INPUT_PULLUP);
    pinMode(PIN_ENC_SW, INPUT_PULLUP);
    pinMode(PIN_ILLUM, INPUT_PULLUP);
    attachInterrupt(PIN_ENC_A, onEncoder, CHANGE);
    attachInterrupt(PIN_ENC_B, onEncoder, CHANGE);

    lcd.init();
    lcd.setRotation(1);  // landscape 320x240
    lcd.setSwapBytes(true);
    lcd.setBrightness(255);
    oc_init();
    loadSave();
}

void loop() {
    uint32_t now = millis();
    pollKnob(now);
    readSensors();
    oc_tick(now, &data);
    playTones(now);
    saveIfDirty(now);
    lcd.pushImage(0, 0, oc_width(), oc_height(), oc_framebuffer());
    delay(1);  // ~30-40 fps at 80 MHz SPI
}
