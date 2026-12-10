#!/usr/bin/env python3
"""Desktop simulator for the dash computer.

Loads the exact same C++ UI core that runs on the ESP32 (build/libovercore.*),
feeds it fake 3rd-gen 4Runner data, and shows the 320x240 frame scaled up
inside a mock clock bezel.

    make sim                    # build core + run
    python3 sim/sim.py --shots build/shots   # headless: save PNGs of every screen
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

W, H = 320, 240
SCALE = 3
PANEL_W = 340
KNOB_CW, KNOB_CCW, BUTTON_DOWN, BUTTON_UP = 1, 2, 3, 4


class VehicleData(ctypes.Structure):
    # Must match core/vehicle.h field-for-field.
    _fields_ = [
        ("hour", ctypes.c_int32), ("minute", ctypes.c_int32), ("second", ctypes.c_int32),
        ("obd_connected", ctypes.c_int32),
        ("rpm", ctypes.c_float), ("speed_mph", ctypes.c_float), ("coolant_f", ctypes.c_float),
        ("trans_f", ctypes.c_float), ("intake_f", ctypes.c_float), ("throttle_pct", ctypes.c_float),
        ("battery_v", ctypes.c_float),
        ("outside_f", ctypes.c_float), ("baro_inhg", ctypes.c_float), ("altitude_ft", ctypes.c_float),
        ("pitch_deg", ctypes.c_float), ("roll_deg", ctypes.c_float),
        ("gps_fix", ctypes.c_int32), ("gps_sats", ctypes.c_int32), ("heading_deg", ctypes.c_float),
        ("tire_psi", ctypes.c_float * 4), ("tire_f", ctypes.c_float * 4),
        ("headlights_on", ctypes.c_int32),
        ("dtc_count", ctypes.c_int32), ("dtc", (ctypes.c_char * 6) * 4),
    ]


def build_and_load():
    subprocess.run(["make", "-s", "-C", ROOT], check=True)
    lib = ctypes.CDLL(LIB)
    lib.oc_init.restype = None
    lib.oc_input.argtypes = [ctypes.c_int, ctypes.c_uint32]
    lib.oc_tick.argtypes = [ctypes.c_uint32, ctypes.POINTER(VehicleData)]
    lib.oc_framebuffer.restype = ctypes.POINTER(ctypes.c_uint16)
    size = lib.oc_vehicle_data_size()
    if size != ctypes.sizeof(VehicleData):
        sys.exit(f"VehicleData mismatch: C++ {size} bytes vs Python {ctypes.sizeof(VehicleData)} bytes")
    lib.oc_init()
    return lib


class FakeTruck:
    """A '99 4Runner idling, driving around town, warming up. Keys break things."""

    def __init__(self):
        self.t = 0.0
        self.coolant = 70.0
        self.trans = 70.0
        self.overheat = False
        self.towing = False
        self.leak = False
        self.low_batt = False
        self.obd = True
        self.headlights = False
        self.dtcs = []
        self.pitch_off = 0.0
        self.roll_off = 0.0
        self.fl_psi = 32.0
        self.no_trans_temp = False

    def step(self, dt, d: VehicleData, wall=None):
        self.t += dt
        t = self.t
        lt = time.localtime(wall if wall is not None else time.time())
        d.hour, d.minute, d.second = lt.tm_hour, lt.tm_min, lt.tm_sec

        driving = 0.5 + 0.5 * math.sin(t / 9.0)
        d.rpm = 720 + 2300 * driving + 120 * math.sin(t * 1.7)
        d.speed_mph = max(0.0, 62 * driving - 4)
        d.throttle_pct = 8 + 50 * driving

        target_c = 238 if self.overheat else 195
        self.coolant += (target_c - self.coolant) * min(1, dt * (0.35 if self.overheat else 0.08))
        target_t = 236 if self.towing else 165 + 20 * driving
        self.trans += (target_t - self.trans) * min(1, dt * (0.3 if self.towing else 0.05))
        d.coolant_f = self.coolant
        d.trans_f = -999 if self.no_trans_temp else self.trans
        d.intake_f = 70 + 20 * (1 - driving)
        d.obd_connected = 1 if self.obd else 0
        d.battery_v = (11.4 if self.low_batt else 14.1) + 0.05 * math.sin(t * 3)

        d.outside_f = 48 + 2 * math.sin(t / 60)
        d.baro_inhg = 29.92 - 0.02 * math.sin(t / 120)
        d.altitude_ft = 2350 + 40 * math.sin(t / 30)
        d.pitch_deg = self.pitch_off + 0.6 * math.sin(t * 0.9)
        d.roll_deg = self.roll_off + 0.4 * math.sin(t * 1.3)
        d.gps_fix, d.gps_sats = 1, 9
        d.heading_deg = (t * 6) % 360

        target_fl = 14.0 if self.leak else 32.0
        self.fl_psi += (target_fl - self.fl_psi) * min(1, dt * 0.25)
        psis = [self.fl_psi, 32.4, 35.1, 34.8]
        for i in range(4):
            d.tire_psi[i] = psis[i]
            d.tire_f[i] = 58 + 6 * driving + i
        d.headlights_on = 1 if self.headlights else 0

        d.dtc_count = len(self.dtcs)
        for i, code in enumerate(self.dtcs[:4]):
            d.dtc[i].value = code.encode()


HELP = [
    ("KNOB", ""),
    ("Left / Right, wheel", "turn"),
    ("Space / Enter, click", "press"),
    ("hold Space 0.6s", "long press = back"),
    ("", ""),
    ("BREAK THE TRUCK", ""),
    ("1", "overheat (coolant)"),
    ("2", "slow leak front left"),
    ("3", "weak alternator"),
    ("4", "add / clear codes"),
    ("5", "unplug OBD dongle"),
    ("6", "headlights (dim)"),
    ("7", "towing (trans temp)"),
    ("8", "no trans temp source"),
    ("I / K", "pitch up / down"),
    ("J / L", "roll left / right"),
    ("Esc", "quit"),
]


def frame_to_surface(pygame, np, fb):
    arr = np.ctypeslib.as_array(fb, shape=(H, W))
    r = ((arr >> 11) & 0x1F).astype(np.uint8) << 3
    g = ((arr >> 5) & 0x3F).astype(np.uint8) << 2
    b = (arr & 0x1F).astype(np.uint8) << 3
    rgb = np.dstack((r, g, b)).transpose(1, 0, 2).copy()
    return pygame.surfarray.make_surface(rgb)


def handle_key(truck, key, pygame):
    if key == pygame.K_1: truck.overheat = not truck.overheat
    elif key == pygame.K_2: truck.leak = not truck.leak
    elif key == pygame.K_3: truck.low_batt = not truck.low_batt
    elif key == pygame.K_4: truck.dtcs = [] if truck.dtcs else ["P0171", "P0420"]
    elif key == pygame.K_5: truck.obd = not truck.obd
    elif key == pygame.K_6: truck.headlights = not truck.headlights
    elif key == pygame.K_7: truck.towing = not truck.towing
    elif key == pygame.K_8: truck.no_trans_temp = not truck.no_trans_temp
    elif key == pygame.K_i: truck.pitch_off += 2
    elif key == pygame.K_k: truck.pitch_off -= 2
    elif key == pygame.K_j: truck.roll_off -= 2
    elif key == pygame.K_l: truck.roll_off += 2


def run_interactive(lib):
    import numpy as np
    import pygame

    pygame.init()
    win_w, win_h = W * SCALE + 80 + PANEL_W, H * SCALE + 80
    win = pygame.display.set_mode((win_w, win_h))
    pygame.display.set_caption("4Runner dash computer - simulator")
    font = pygame.font.SysFont("menlo", 15)
    bold = pygame.font.SysFont("menlo", 15, bold=True)
    clock = pygame.time.Clock()
    data = VehicleData()
    truck = FakeTruck()
    t0 = time.monotonic()
    ms = lambda: int((time.monotonic() - t0) * 1000) & 0xFFFFFFFF
    knob_rect = pygame.Rect(W * SCALE + 80 + 110, win_h - 150, 120, 120)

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

        win.fill((18, 18, 20))
        # dash bezel around the screen
        bezel = pygame.Rect(20, 20, W * SCALE + 40, H * SCALE + 40)
        pygame.draw.rect(win, (38, 38, 42), bezel, border_radius=26)
        pygame.draw.rect(win, (8, 8, 9), bezel.inflate(-16, -16), border_radius=18)
        surf = frame_to_surface(pygame, np, lib.oc_framebuffer())
        win.blit(pygame.transform.scale(surf, (W * SCALE, H * SCALE)), (40, 40))

        # side panel
        x = W * SCALE + 90
        y = 30
        for k, v in HELP:
            if not v and k:
                win.blit(bold.render(k, True, (255, 160, 30)), (x, y))
            elif k:
                win.blit(font.render(f"{k:<22}{v}", True, (200, 200, 205)), (x, y))
            y += 22
        flags = [("overheat", truck.overheat), ("leak", truck.leak), ("weak alt", truck.low_batt),
                 ("codes", bool(truck.dtcs)), ("OBD", truck.obd), ("lights", truck.headlights),
                 ("towing", truck.towing)]
        y += 10
        win.blit(font.render("  ".join(f"{n}:{'ON' if on else '-'}" for n, on in flags[:4]), True, (120, 200, 255)), (x, y))
        win.blit(font.render("  ".join(f"{n}:{'ON' if on else '-'}" for n, on in flags[4:]), True, (120, 200, 255)), (x, y + 20))

        # clickable knob
        pressed = pygame.mouse.get_pressed()[0] and knob_rect.collidepoint(pygame.mouse.get_pos())
        pygame.draw.circle(win, (60, 60, 66) if not pressed else (90, 90, 96), knob_rect.center, 56)
        pygame.draw.circle(win, (25, 25, 28), knob_rect.center, 46)
        ang = (time.monotonic() * 0) or 0
        pygame.draw.line(win, (255, 160, 30), knob_rect.center, (knob_rect.centerx, knob_rect.centery - 40), 4)
        win.blit(font.render("click = press, wheel = turn", True, (140, 140, 150)), (x, win_h - 26))
        pygame.display.flip()
    pygame.quit()


def run_shots(lib, out_dir):
    """Headless: drive the UI through every screen and save PNGs (used for testing)."""
    os.environ.setdefault("SDL_VIDEODRIVER", "dummy")
    import numpy as np
    import pygame

    pygame.init()
    os.makedirs(out_dir, exist_ok=True)
    data = VehicleData()
    truck = FakeTruck()
    now = [0]
    wall = time.mktime((2026, 12, 9, 19, 42, 7, 0, 0, -1))

    def advance(ms_total, step=16):
        for _ in range(ms_total // step):
            now[0] += step
            truck.step(step / 1000.0, data, wall + now[0] / 1000.0)
            lib.oc_tick(now[0], ctypes.byref(data))

    def press(hold=60):
        lib.oc_input(BUTTON_DOWN, now[0]); advance(hold); lib.oc_input(BUTTON_UP, now[0]); advance(50)

    def turn(n=1):
        for _ in range(abs(n)):
            lib.oc_input(KNOB_CW if n > 0 else KNOB_CCW, now[0]); advance(32)

    def snap(name):
        surf = frame_to_surface(pygame, np, lib.oc_framebuffer())
        pygame.image.save(pygame.transform.scale(surf, (W * 2, H * 2)), os.path.join(out_dir, name + ".png"))

    truck.coolant, truck.trans = 192, 170
    advance(30000)  # 30 s of driving so history graphs have data
    snap("01_clock")
    turn(); snap("02_gauges")
    press(); snap("03_big_coolant"); press()
    turn(); truck.leak = True; advance(1500); snap("04_tires")
    truck.leak = False; truck.fl_psi = 32; advance(100)
    turn(); truck.roll_off, truck.pitch_off = 8, -12; advance(200); snap("05_tilt")
    turn(); truck.dtcs = ["P0171", "P0420"]; advance(100); snap("06_codes")
    turn(); snap("07_games")
    press(); advance(300); snap("08_game_title")
    press(); advance(5000); turn(-2); press(); advance(150); snap("09_game_play")
    press(800); advance(100)  # long press quits game
    truck.overheat = True; advance(15000); snap("10_overheat_alert")
    print("saved", len(os.listdir(out_dir)), "screens to", out_dir)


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
