#!/usr/bin/env python3
"""Desktop simulator for the dash computer.

Loads the exact same C++ UI core that runs on the ESP32 (build/libovercore.*),
feeds it fake 3rd-gen 4Runner data, plays its sounds, and shows the 320x240
frame scaled up inside a mock clock bezel. Settings, high scores, records and
the dog's stats are saved to build/save.bin.

    make sim                                  # build core + run
    python3 sim/sim.py --shots build/shots    # headless: save PNGs of every screen
"""
import argparse
import ctypes
import math
import os
import platform
import subprocess
import sys
import time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
LIB = os.path.join(ROOT, "build", "libovercore" + (".dylib" if platform.system() == "Darwin" else ".so"))
SAVE = os.path.join(ROOT, "build", "save.bin")

W, H = 320, 240
SCALE = 3
PANEL_W = 360
KNOB_CW, KNOB_CCW, BUTTON_DOWN, BUTTON_UP = 1, 2, 3, 4
RATE = 22050


class VehicleData(ctypes.Structure):
    # Must match core/vehicle.h field-for-field.
    _fields_ = [
        ("hour", ctypes.c_int32), ("minute", ctypes.c_int32), ("second", ctypes.c_int32),
        ("obd_connected", ctypes.c_int32),
        ("rpm", ctypes.c_float), ("speed_mph", ctypes.c_float), ("coolant_f", ctypes.c_float),
        ("trans_f", ctypes.c_float), ("intake_f", ctypes.c_float), ("throttle_pct", ctypes.c_float),
        ("battery_v", ctypes.c_float),
        ("outside_f", ctypes.c_float), ("baro_inhg", ctypes.c_float), ("altitude_ft", ctypes.c_float),
        ("odometer_mi", ctypes.c_float),
        ("pitch_deg", ctypes.c_float), ("roll_deg", ctypes.c_float),
        ("accel_long_g", ctypes.c_float), ("accel_lat_g", ctypes.c_float),
        ("gps_fix", ctypes.c_int32), ("gps_sats", ctypes.c_int32), ("heading_deg", ctypes.c_float),
        ("tire_psi", ctypes.c_float * 4), ("tire_f", ctypes.c_float * 4),
        ("headlights_on", ctypes.c_int32),
        ("state", ctypes.c_char * 4),
        ("dtc_count", ctypes.c_int32), ("dtc", (ctypes.c_char * 6) * 4),
    ]


def build_and_load():
    subprocess.run(["make", "-s", "-C", ROOT], check=True)
    lib = ctypes.CDLL(LIB)
    lib.oc_init.restype = None
    lib.oc_input.argtypes = [ctypes.c_int, ctypes.c_uint32]
    lib.oc_tick.argtypes = [ctypes.c_uint32, ctypes.POINTER(VehicleData)]
    lib.oc_framebuffer.restype = ctypes.POINTER(ctypes.c_uint16)
    lib.oc_sound_next.argtypes = [ctypes.POINTER(ctypes.c_uint16), ctypes.POINTER(ctypes.c_uint16)]
    lib.oc_persist_get.argtypes = [ctypes.c_void_p]
    lib.oc_persist_set.argtypes = [ctypes.c_void_p, ctypes.c_int]
    size = lib.oc_vehicle_data_size()
    if size != ctypes.sizeof(VehicleData):
        sys.exit(f"VehicleData mismatch: C++ {size} bytes vs Python {ctypes.sizeof(VehicleData)} bytes")
    lib.oc_init()
    return lib


def load_save(lib):
    if os.path.exists(SAVE):
        blob = open(SAVE, "rb").read()
        buf = ctypes.create_string_buffer(blob, len(blob))
        if not lib.oc_persist_set(buf, len(blob)):
            print("save file is from an older version; starting fresh")


def write_save(lib):
    n = lib.oc_persist_size()
    buf = ctypes.create_string_buffer(n)
    lib.oc_persist_get(buf)
    os.makedirs(os.path.dirname(SAVE), exist_ok=True)
    with open(SAVE, "wb") as f:
        f.write(buf.raw)


ROUTE = ["WA", "OR", "ID", "MT", "WY", "UT", "CO", "NM", "AZ", "NV", "CA"]


class FakeTruck:
    """A '99 4Runner cruising around. Keys break things or move it along."""

    def __init__(self):
        self.t = 0.0
        self.coolant = 70.0
        self.trans = 70.0
        self.overheat = self.towing = self.leak = self.low_batt = False
        self.obd = True
        self.headlights = False
        self.no_trans_temp = False
        self.parked = False
        self.dtcs = []
        self.pitch_off = self.roll_off = 0.0
        self.fl_psi = 32.0
        self.launch_t = None
        self.state_i = 0
        self.odometer = 287450.0
        self.prev_speed = 0.0
        self.prev_heading = 0.0

    def speed_now(self, dt):
        if self.launch_t is not None:  # 0-60 run: sit 1.5 s, then a realistic 3.4 V6 pull
            self.launch_t += dt
            lt = self.launch_t - 1.5
            if lt < 0:
                return 0.0
            if lt > 22:
                self.launch_t = None
                return 0.0
            return 92 * (1 - math.exp(-lt / 10.0)) if lt < 16 else max(0.0, 73 - (lt - 16) * 11)
        if self.parked:
            return 0.0
        driving = 0.5 + 0.5 * math.sin(self.t / 9.0)
        return max(0.0, 62 * driving - 4)

    def step(self, dt, d: VehicleData, wall=None):
        self.t += dt
        t = self.t
        lt = time.localtime(wall if wall is not None else time.time())
        d.hour, d.minute, d.second = lt.tm_hour, lt.tm_min, lt.tm_sec

        target = self.speed_now(dt)
        max_dv = 14 * dt  # no faster than a real truck can change speed
        speed = self.prev_speed + max(-max_dv, min(max_dv, target - self.prev_speed))
        d.speed_mph = speed
        d.rpm = 720 + speed * 38 + 120 * math.sin(t * 1.7) if speed > 0 else 720 + 20 * math.sin(t)
        d.throttle_pct = 8 + speed * 0.8
        if dt > 0:
            d.accel_long_g = (speed - self.prev_speed) / dt * 0.0456
        self.prev_speed = speed
        heading = (self.prev_heading + dt * 25 * math.sin(t / 5.0)) % 360 if speed > 2 else self.prev_heading
        yaw = math.radians(((heading - self.prev_heading + 540) % 360) - 180) / dt if dt > 0 else 0
        d.accel_lat_g = (speed * 0.447) * yaw / 9.81
        self.prev_heading = heading
        d.heading_deg = heading
        self.odometer += speed * dt / 3600
        d.odometer_mi = self.odometer

        target_c = 238 if self.overheat else 195
        self.coolant += (target_c - self.coolant) * min(1, dt * (0.35 if self.overheat else 0.08))
        target_t = 236 if self.towing else 165 + speed * 0.3
        self.trans += (target_t - self.trans) * min(1, dt * (0.3 if self.towing else 0.05))
        d.coolant_f = self.coolant
        d.trans_f = -999 if self.no_trans_temp else self.trans
        d.intake_f = 90 - speed * 0.3
        d.obd_connected = 1 if self.obd else 0
        d.battery_v = (11.4 if self.low_batt else 14.1) + 0.05 * math.sin(t * 3)

        d.outside_f = 48 + 2 * math.sin(t / 60)
        d.baro_inhg = 29.92 - 0.02 * math.sin(t / 120)
        d.altitude_ft = 2350 + 900 * self.state_i + 40 * math.sin(t / 30)
        d.pitch_deg = self.pitch_off + 0.6 * math.sin(t * 0.9)
        d.roll_deg = self.roll_off + 0.4 * math.sin(t * 1.3)
        d.gps_fix, d.gps_sats = 1, 9
        d.state = ROUTE[self.state_i % len(ROUTE)].encode()

        target_fl = 14.0 if self.leak else 32.0
        self.fl_psi += (target_fl - self.fl_psi) * min(1, dt * 0.25)
        psis = [self.fl_psi, 32.4, 35.1, 34.8]
        for i in range(4):
            d.tire_psi[i] = psis[i]
            d.tire_f[i] = 58 + speed * 0.1 + i
        d.headlights_on = 1 if self.headlights else 0
        d.dtc_count = len(self.dtcs)
        for i, code in enumerate(self.dtcs[:4]):
            d.dtc[i].value = code.encode()


HELP = [
    ("KNOB", ""),
    ("Left / Right, wheel", "turn"),
    ("Space / Enter, click", "press"),
    ("hold Space 0.6s", "back"),
    ("", ""),
    ("DRIVE", ""),
    ("P", "park / drive"),
    ("9", "launch (0-60 + 1/4 mi)"),
    ("0", "cross into next state"),
    ("M", "roll odometer to 300k"),
    ("I / K   J / L", "pitch   roll"),
    ("", ""),
    ("BREAK THE TRUCK", ""),
    ("1", "overheat"),
    ("2", "slow leak front left"),
    ("3", "weak alternator"),
    ("4", "add / clear codes"),
    ("5", "unplug OBD dongle"),
    ("6", "headlights (dim)"),
    ("7", "towing (trans temp)"),
    ("8", "no trans temp source"),
    ("Esc", "quit (saves)"),
]


def frame_to_surface(pygame, np, fb):
    arr = np.ctypeslib.as_array(fb, shape=(H, W))
    r = ((arr >> 11) & 0x1F).astype(np.uint8) << 3
    g = ((arr >> 5) & 0x3F).astype(np.uint8) << 2
    b = (arr & 0x1F).astype(np.uint8) << 3
    rgb = np.dstack((r, g, b)).transpose(1, 0, 2).copy()
    return pygame.surfarray.make_surface(rgb)


def drain_sound(lib, pygame, np, enabled=True):
    hz, ms = ctypes.c_uint16(), ctypes.c_uint16()
    chunks = []
    while lib.oc_sound_next(ctypes.byref(hz), ctypes.byref(ms)):
        n = int(RATE * ms.value / 1000)
        if hz.value == 0:
            chunks.append(np.zeros(n, dtype=np.int16))
        else:
            tt = np.arange(n) / RATE
            wave = np.where(np.sin(2 * np.pi * hz.value * tt) >= 0, 1, -1) * 2600
            fade = np.minimum(1, np.minimum(np.arange(n), n - np.arange(n)) / 60.0)
            chunks.append((wave * fade).astype(np.int16))
    if chunks and enabled:
        pygame.sndarray.make_sound(np.concatenate(chunks)).play()


def handle_key(truck, key, pygame):
    k = pygame
    if key == k.K_1: truck.overheat = not truck.overheat
    elif key == k.K_2: truck.leak = not truck.leak
    elif key == k.K_3: truck.low_batt = not truck.low_batt
    elif key == k.K_4: truck.dtcs = [] if truck.dtcs else ["P0171", "P0420"]
    elif key == k.K_5: truck.obd = not truck.obd
    elif key == k.K_6: truck.headlights = not truck.headlights
    elif key == k.K_7: truck.towing = not truck.towing
    elif key == k.K_8: truck.no_trans_temp = not truck.no_trans_temp
    elif key == k.K_9: truck.launch_t = 0.0
    elif key == k.K_0: truck.state_i += 1
    elif key == k.K_m: truck.odometer = 299999.4
    elif key == k.K_p: truck.parked = not truck.parked
    elif key == k.K_i: truck.pitch_off += 2
    elif key == k.K_k: truck.pitch_off -= 2
    elif key == k.K_j: truck.roll_off -= 2
    elif key == k.K_l: truck.roll_off += 2


def run_interactive(lib):
    import numpy as np
    import pygame

    pygame.mixer.pre_init(RATE, -16, 1, 256)
    pygame.init()
    load_save(lib)
    win_w, win_h = W * SCALE + 80 + PANEL_W, H * SCALE + 80
    win = pygame.display.set_mode((win_w, win_h))
    pygame.display.set_caption("4Runner dash computer - simulator")
    font = pygame.font.SysFont("menlo", 14)
    bold = pygame.font.SysFont("menlo", 14, bold=True)
    clock = pygame.time.Clock()
    data = VehicleData()
    truck = FakeTruck()
    t0 = time.monotonic()
    ms = lambda: int((time.monotonic() - t0) * 1000) & 0xFFFFFFFF
    knob_rect = pygame.Rect(W * SCALE + 80 + 120, win_h - 140, 110, 110)
    last_save = time.monotonic()

    running = True
    while running:
        for ev in pygame.event.get():
            if ev.type == pygame.QUIT:
                running = False
            elif ev.type == pygame.KEYDOWN:
                if ev.key == pygame.K_ESCAPE: running = False
                elif ev.key == pygame.K_RIGHT: lib.oc_input(KNOB_CW, ms())
                elif ev.key == pygame.K_LEFT: lib.oc_input(KNOB_CCW, ms())
                elif ev.key in (pygame.K_SPACE, pygame.K_RETURN): lib.oc_input(BUTTON_DOWN, ms())
                else: handle_key(truck, ev.key, pygame)
            elif ev.type == pygame.KEYUP and ev.key in (pygame.K_SPACE, pygame.K_RETURN):
                lib.oc_input(BUTTON_UP, ms())
            elif ev.type == pygame.MOUSEWHEEL:
                for _ in range(abs(ev.y)):
                    lib.oc_input(KNOB_CW if ev.y < 0 else KNOB_CCW, ms())
            elif ev.type == pygame.MOUSEBUTTONDOWN and ev.button == 1 and knob_rect.collidepoint(ev.pos):
                lib.oc_input(BUTTON_DOWN, ms())
            elif ev.type == pygame.MOUSEBUTTONUP and ev.button == 1 and knob_rect.collidepoint(ev.pos):
                lib.oc_input(BUTTON_UP, ms())

        dt = clock.tick(60) / 1000.0
        truck.step(dt, data)
        lib.oc_tick(ms(), ctypes.byref(data))
        drain_sound(lib, pygame, np)
        if time.monotonic() - last_save > 2 and lib.oc_persist_dirty():
            write_save(lib)
            last_save = time.monotonic()

        win.fill((18, 18, 20))
        bezel = pygame.Rect(20, 20, W * SCALE + 40, H * SCALE + 40)
        pygame.draw.rect(win, (38, 38, 42), bezel, border_radius=26)
        pygame.draw.rect(win, (8, 8, 9), bezel.inflate(-16, -16), border_radius=18)
        surf = frame_to_surface(pygame, np, lib.oc_framebuffer())
        win.blit(pygame.transform.scale(surf, (W * SCALE, H * SCALE)), (40, 40))

        x, y = W * SCALE + 90, 26
        for k, v in HELP:
            if not v and k:
                win.blit(bold.render(k, True, (255, 160, 30)), (x, y))
            elif k:
                win.blit(font.render(f"{k:<22}{v}", True, (200, 200, 205)), (x, y))
            y += 20
        status = (f"{data.speed_mph:4.0f} MPH  {'PARKED' if truck.parked else 'DRIVING'}  "
                  f"{ROUTE[truck.state_i % len(ROUTE)]}  ODO {truck.odometer:,.1f}")
        win.blit(font.render(status, True, (120, 200, 255)), (x, y + 6))

        pressed = pygame.mouse.get_pressed()[0] and knob_rect.collidepoint(pygame.mouse.get_pos())
        pygame.draw.circle(win, (90, 90, 96) if pressed else (60, 60, 66), knob_rect.center, 52)
        pygame.draw.circle(win, (25, 25, 28), knob_rect.center, 42)
        pygame.draw.line(win, (255, 160, 30), knob_rect.center, (knob_rect.centerx, knob_rect.centery - 36), 4)
        win.blit(font.render("click = press, wheel = turn", True, (140, 140, 150)), (x, win_h - 24))
        pygame.display.flip()
    write_save(lib)
    pygame.quit()


def run_shots(lib, out_dir):
    """Headless: drive the UI through every screen and save PNGs (used for testing)."""
    os.environ.setdefault("SDL_VIDEODRIVER", "dummy")
    import numpy as np
    import pygame

    pygame.init()
    os.makedirs(out_dir, exist_ok=True)
    for f in os.listdir(out_dir):
        if f.endswith(".png"):
            os.remove(os.path.join(out_dir, f))
    data = VehicleData()
    truck = FakeTruck()
    now = [0]
    wall = time.mktime((2026, 12, 9, 15, 42, 7, 0, 0, -1))
    n = [0]

    def advance(ms_total, step=16):
        for _ in range(max(1, ms_total // step)):
            now[0] += step
            truck.step(step / 1000.0, data, wall + now[0] / 1000.0)
            lib.oc_tick(now[0], ctypes.byref(data))
            hz, msv = ctypes.c_uint16(), ctypes.c_uint16()
            while lib.oc_sound_next(ctypes.byref(hz), ctypes.byref(msv)):
                pass

    def press(hold=60):
        lib.oc_input(BUTTON_DOWN, now[0]); advance(hold); lib.oc_input(BUTTON_UP, now[0]); advance(50)

    def back():
        press(700)

    def turn(k=1):
        for _ in range(abs(k)):
            lib.oc_input(KNOB_CW if k > 0 else KNOB_CCW, now[0]); advance(32)

    def snap(name):
        n[0] += 1
        surf = frame_to_surface(pygame, np, lib.oc_framebuffer())
        pygame.image.save(pygame.transform.scale(surf, (W * 2, H * 2)),
                          os.path.join(out_dir, f"{n[0]:02d}_{name}.png"))

    truck.coolant, truck.trans = 192, 170
    advance(1500); snap("boot")
    advance(30000); snap("home_clock")
    turn(); snap("home_gauges_face")
    turn(-1)
    press(); snap("apps_launcher")
    press(); snap("gauges"); press(); snap("gauges_big"); back(); back()           # GAUGES
    turn(); press(); truck.leak = True; advance(1500); snap("tires"); back()       # TIRES
    truck.leak = False; truck.fl_psi = 32; advance(100)
    turn(); press(); truck.roll_off, truck.pitch_off = 8, -12; advance(200); snap("tilt"); back()  # TILT
    truck.roll_off = truck.pitch_off = 0
    turn(); press(); truck.parked = True; advance(6000); truck.launch_t = 0.0; advance(26000)  # PERF
    snap("perf_after_launch"); back(); truck.parked = False
    truck.launch_t = None
    turn(); press(); truck.parked = True; advance(2000); snap("dog_idle")         # DOG
    press(); advance(1200); snap("dog_feed"); advance(2000)
    turn(); press(); advance(1800); snap("dog_fetch"); advance(2500)
    turn(); press(); advance(900); snap("dog_pet"); advance(1500)
    truck.parked = False; advance(1500); snap("dog_while_driving"); truck.parked = True; advance(200)
    back()
    turn(); press(); truck.state_i += 1; advance(400); snap("records_new_state_toast")  # RECORDS
    turn(); snap("states_map"); back()
    turn(); truck.dtcs = ["P0171", "P0420"]; press(); snap("codes"); back()       # CODES
    turn(); press(); snap("games_menu")                                            # GAMES
    names = ["warp_run", "tilt_lander", "rock_crawl", "trail_snake"]
    for gi, name in enumerate(names):
        press(); advance(200); snap(name + "_title")
        press(); advance(200)
        if name == "rock_crawl":
            turn(2); advance(5000)
        elif name == "tilt_lander":
            advance(1200); press(); advance(500)
        elif name == "trail_snake":
            advance(1200); turn(-1); advance(800)
        else:
            advance(4000); press(); advance(100)
        snap(name + "_play")
        back(); turn()
    back()
    turn(); press(); snap("settings")                                              # SETTINGS
    for th in ["vfd", "crt", "night"]:
        press(); back(); back(); advance(100); snap("theme_" + th + "_home"); press(); press()
    press(); back(); back()                                                        # back to CLASSIC
    truck.odometer = 299999.7; truck.parked = False; advance(200)
    truck.odometer = 300000.1; advance(3000); snap("milestone_300k")
    press(); advance(100)
    truck.overheat = True; advance(15000); snap("overheat_alert")
    print("saved", len([f for f in os.listdir(out_dir) if f.endswith('.png')]), "screens to", out_dir)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--shots", metavar="DIR", help="headless: save PNG of each screen to DIR")
    args = ap.parse_args()
    lib = build_and_load()
    if args.shots:
        run_shots(lib, args.shots)
    else:
        run_interactive(lib)


if __name__ == "__main__":
    main()
