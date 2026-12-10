#!/usr/bin/env python3
"""The front door's geometry, in one place (docs/VISITS.md section 4). The porthole is the window of the house's front
door; for a visit the door opens outward on hinges at its left (seen from outside) and the glass turns with it.

Units: the door's width is 1. Seen from above: the house front is the plane z = 0 (outside z > 0), the doorway runs
from x = 0 (hinges) to x = 1, the white frame round it stands FRAME wide on the front, TRIM proud of it, and the doorway
goes REVEAL deep into the wall. The glass is in the middle of the door, at the height of the porthole.
Measured from the printed doors (their CAD, elfdoor-xl/door/model.py and elfdoor/model.py, kept outside this
repository: knob on the right, so hinges on the left;
door 82.5 mm wide on the XL, frame band 11.25 mm, glass centre 1.22 door widths above the threshold).

  python3 tools/doorview.py header      writes include/doorgeom.h (the constants sweep.h uses, and how far a visit's camera may be)
  python3 tools/doorview.py classes     writes tests/doorgeom.txt: what each screen column sees, every 5 degrees, at 160 and 240
  python3 tools/doorview.py check FILE  compares the simulator's "sim doorgeom" output with tests/doorgeom.txt (1 pixel slack)
  python3 tools/doorview.py outside     writes art/hd/outside/door110.png from art/hd/outside/pano.png: the yard as the glass sees
                                it with the door open at REST degrees (the code draws the house wall over its left edge)
"""
import math, os, sys

FRAME, TRIM, REVEAL = 0.136, 0.07, 0.30          # the white frame's width and depth, the doorway's depth
GLASS_Y = 1.22                                    # glass centre above the threshold
LINTEL = 0.43                                     # top of the doorway above the glass
SNOW = GLASS_Y + 0.08                             # the snow below the glass (the threshold stands 0.08 above it)
EAVE = 1.0                                        # the eave above the glass
GLASS_Z = 0.03                                    # the glass sits a little out from the door's hinge line
ROOM = 2.0                                        # the room's picture behind the doorway
FOV = 60.0                                        # degrees, across the screen
REST = 110.0                                      # the door open, at rest
LOG = 0.16                                        # one log course on the house front

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

def room_w():
    """the house picture's width, from include/assets.h"""
    import re
    m = re.search(r"const int ROOM_W = (\d+)", open(os.path.join(ROOT, "include", "assets.h")).read())
    if not m: sys.exit("doorview.py: no ROOM_W in include/assets.h")
    return int(m.group(1))
ROOM_W = room_w()

def classify(S, deg, c):
    """What screen column c sees with the door open by deg degrees: (kind, depth); kind R V T W O (room, the doorway's
    side, the frame, the wall, outside). Written apart from sweep.h on purpose: the test compares the two."""
    th = math.radians(deg); px, pz = 0.5 * math.cos(th), 0.5 * math.sin(th) + GLASS_Z
    F = (S / 2) / math.tan(math.radians(FOV / 2)); a = (c + 0.5 - S / 2) / F
    dx, dz = math.sin(th) + a * math.cos(th), -math.cos(th) + a * math.sin(th)
    best = ("O", 1e9)
    planes = [("x", 0, -REVEAL, TRIM, "V"), ("x", 1, -REVEAL, TRIM, "V"), ("z", TRIM, -FRAME, 0, "T"), ("z", TRIM, 1, 1 + FRAME, "T"),
              ("x", -FRAME, 0, TRIM, "T"), ("x", 1 + FRAME, 0, TRIM, "T"), ("z", 0, -1e6, -FRAME, "W"), ("z", 0, 1 + FRAME, 1e6, "W")]
    for axis, v, lo, hi, k in planes:
        d, p0, q0, dq = (dx, px, pz, dz) if axis == "x" else (dz, pz, px, dx)
        if abs(d) < 1e-6: continue
        t = (v - p0) / d
        if t <= 1e-4 or t >= best[1]: continue
        if lo <= q0 + dq * t <= hi: best = (k, t)
    if best[0] == "O" and dz < 0:
        t = (-REVEAL - pz) / dz
        if 0 <= px + dx * t <= 1: best = ("R", t)
    return best

def shift(S, deg, c):
    """How far the room moved left on the screen (pixels), for the room seen at column c."""
    th = math.radians(deg); px, pz = 0.5 * math.cos(th), 0.5 * math.sin(th) + GLASS_Z
    F = (S / 2) / math.tan(math.radians(FOV / 2)); a = (c + 0.5 - S / 2) / F
    dx, dz = math.sin(th) + a * math.cos(th), -math.cos(th) + a * math.sin(th)
    if dz > -1e-4: return 0
    zr = -(REVEAL + ROOM); t = (zr - pz) / dz; xr = px + dx * t
    return int(math.floor((xr - 0.5) / (GLASS_Z - zr) * F + S / 2 - 0.5 - c + 0.5))

def classes(S, deg):
    kinds = [classify(S, deg, c)[0] for c in range(S)]
    runs = [(k, c) for c, k in enumerate(kinds) if c == 0 or kinds[c - 1] != k]
    room = [c for c, k in enumerate(kinds) if k == "R"]
    return runs, (shift(S, deg, sum(room) // len(room)) if room else 0), (max(room) + 1 if room else 0)

def visit_x_max():
    """The largest camera x (house pixels, wide view) from which the door can open with the room still inside the house
    picture. While the door turns, the room slides left on the screen by the room's shift; the house draws it only in
    the columns that see it (0 .. xr), and the last of those shows house x = camera x + (shift + xr - 1 - C + 0.5)
    screen pixels, at 320 / S house pixels each in the wide view (zoom 128 / 160 of the screen), plus a quarter pixel
    for the wide view's 2 x 2 averaging."""
    worst = 0
    for S in (160, 240):
        C = S // 2
        for d10 in range(0, int(REST) * 10 + 1):
            runs, sh, xr = classes(S, d10 / 10)
            if xr:
                worst = max(worst, (sh + xr - 1 - C + 0.75) * 320 / S)
    return int(ROOM_W - 1 - math.ceil(worst)) - 2      # 2: the camera's own easing never quite stops

def write_classes():
    out = []
    for S in (160, 240):
        for deg in range(0, int(REST) + 1, 5):
            runs, sh, _ = classes(S, deg)
            out.append(f"{S} {deg}: " + " ".join(f"{k}@{c}" for k, c in runs) + f" shift {sh}")
    p = os.path.join(ROOT, "tests", "doorgeom.txt"); open(p, "w").write("\n".join(out) + "\n"); print("wrote", p)

def parse(line):
    head, rest = line.split(":", 1); S, deg = head.split(); toks = rest.split()
    sh = int(toks[toks.index("shift") + 1]); runs = [(t[0], int(t[2:])) for t in toks[:toks.index("shift")]]
    return (int(S), int(deg)), runs, sh

def check(path):
    want = {k: (r, s) for k, r, s in map(parse, open(os.path.join(ROOT, "tests", "doorgeom.txt")).read().split("\n")[:-1])}
    got = {k: (r, s) for k, r, s in map(parse, [l for l in open(path).read().split("\n") if l.strip()])}
    for S in (160, 240):
        bad = []
        for (s_, deg), (r, sh) in want.items():
            if s_ != S: continue
            g = got.get((S, deg))
            if not g or [k for k, _ in g[0]] != [k for k, _ in r] or any(abs(a[1] - b[1]) > 1 for a, b in zip(g[0], r)) or abs(g[1] - sh) > 1:
                bad.append(deg)
        print(f"doorgeom_{S} " + ("ok" if not bad else "FAILS at " + ",".join(map(str, bad))))

def header():
    lines = [
        "// The front door's geometry for the door swing (generated by tools/doorview.py; change it there).",
        "// Door units: the door is 1 wide; z > 0 is outside, z < 0 inside; hinges at x = 0, seen from outside on the left.",
        "#pragma once",
        "namespace doorgeom {",
        f"const float FRAME = {FRAME}f, TRIM = {TRIM}f, REVEAL = {REVEAL}f, GLASS_Y = {GLASS_Y}f, LINTEL = {LINTEL}f, SNOW = {SNOW}f;",
        f"const float EAVE = {EAVE}f, GLASS_Z = {GLASS_Z}f, ROOM = {ROOM}f, LOG = {LOG}f;",
        f"const float TAN_HALF = {math.tan(math.radians(FOV / 2)):.6f}f;      // tan of half the view ({FOV:g} degrees)",
        f"const int REST_DEG = {int(REST)};",
        f"const int VISIT_X_MAX = {visit_x_max()};     // the camera's x (house pixels, wide view) is at most this when the door opens",
        f"const int FOR_ROOM_W = {ROOM_W};      // (worked out for a house picture this wide: sweep.h checks it still is)",
        "}",
    ]
    p = os.path.join(ROOT, "include", "doorgeom.h"); open(p, "w").write("\n".join(lines) + "\n"); print("wrote", p)

def outside():
    """The yard at rest, from the panorama: column c looks at yaw REST + az(c) (yaw 0 = into the house, 90 = along the
    house front past the doorway); the panorama spans yaw 75..152 over its width, horizon at 42 % of its height."""
    from PIL import Image
    import numpy as np
    pano = np.asarray(Image.open(os.path.join(ROOT, "art/hd/outside/pano.png")).convert("RGB"))
    H, W = pano.shape[:2]; N = 160; F = (N / 2) / math.tan(math.radians(FOV / 2))
    out = np.zeros((N, N, 3), np.uint8)
    # above the panorama's top: its night sky, with a few stars (repeating its first row would draw the stars as lines)
    top = pano[:4].reshape(-1, 3); sky = np.median(top, axis=0).astype(np.uint8)
    lum = top.astype(int).sum(1); stars = top[lum > lum.mean() + 120]
    rng = np.random.default_rng(7)
    for c in range(N):
        az = math.atan((c + 0.5 - N / 2) / F); yaw = REST + math.degrees(az)
        u = int(round((yaw - 75) / 77 * (W - 1))); u = min(max(u, 0), W - 1)
        for r in range(N):
            tp = (r + 0.5 - N / 2) / F * math.cos(az)            # tan of the angle below the horizon, on this column
            v = int(round(H * 0.42 + tp * H * 0.9))
            if v < 0: out[r, c] = stars[rng.integers(len(stars))] if len(stars) and rng.random() < 0.012 and r > 1 else sky   # (row 0 repeats upward while the door turns: no stars there)
            else: out[r, c] = pano[min(v, H - 1), u]
    p = os.path.join(ROOT, "art/hd/outside/door110.png"); Image.fromarray(out).save(p); print("wrote", p)

if __name__ == "__main__":
    what = sys.argv[1] if len(sys.argv) > 1 else "header"
    if what == "header": header()
    elif what == "outside": outside()
    elif what == "classes": write_classes()
    elif what == "check": check(sys.argv[2])
    else: print(__doc__)
