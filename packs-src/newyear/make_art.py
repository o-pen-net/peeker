#!/usr/bin/env python3
"""Draws the fireworks for the New Year pack as pixel art:   python3 packs-src/newyear/make_art.py
Each burst: a rocket climbs with a little trail, bursts into sparks that slow, fall and fade, then a pause.
64 x 64 frames, drawn at house-pixel size (the window is about 100 x 96 house pixels)."""
import math, os, random
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
W = H = 84; CX, CY = 42, 34; N = 30; R = 30    # canvas, where it bursts, sparks per ring, how far the outer ring flies
STYLES = {                                   # colours from the hot core out to the dying embers
    "gold":  [(255, 255, 235), (255, 236, 150), (255, 200, 70), (236, 140, 40), (150, 80, 30)],
    "red":   [(255, 240, 240), (255, 150, 160), (240, 60, 80), (180, 30, 60), (100, 20, 40)],
    "green": [(240, 255, 240), (170, 255, 170), (70, 220, 110), (30, 150, 90), (20, 80, 60)],
}

def burst(style, seed):
    rnd = random.Random(seed); cols = STYLES[style]; frames = []
    sparks = [(2 * math.pi * k / N + rnd.uniform(-0.1, 0.1), rnd.uniform(0.92, 1.08)) for k in range(N)]               # the outer ring
    sparks += [(2 * math.pi * (k + 0.5) / N + rnd.uniform(-0.1, 0.1), rnd.uniform(0.52, 0.62)) for k in range(N)]     # and an inner one
    for f in range(18):
        im = Image.new("RGBA", (W, H), (0, 0, 0, 0)); px = im.load()
        def dot(x, y, c, big=False):
            for dx, dy in ([(0, 0), (1, 0), (0, 1), (1, 1)] if big else [(0, 0)]):
                xi, yi = int(round(x)) + dx, int(round(y)) + dy
                if 0 <= xi < W and 0 <= yi < H: px[xi, yi] = c + (255,)
        if f < 4:                                                    # the rocket climbing
            y = H - 2 - (H - 2 - CY) * (f + 1) / 4
            dot(CX, y, cols[1], True)
            for t in range(1, 4): dot(CX + rnd.choice((-1, 0, 0, 1)), y + 3 * t, cols[3 if t < 3 else 4])
        elif f < 15:                                                 # the burst: fast, then slowing, falling, fading
            t = (f - 4) / 10; r = R * (1 - (1 - t) ** 2); fall = 11 * t * t
            age = min(4, int(t * 5))
            for a, sp in sparks:
                x, y = CX + math.cos(a) * r * sp, CY + math.sin(a) * r * sp + fall
                if age < 4 or rnd.random() < 0.6:
                    dot(x, y, cols[max(0, age - 1)], big=t < 0.75)        # sparks stay 2 pixels and bright for most of their flight
                    for k, back in ((1, 0.84), (2, 0.68)):              # a trail behind each spark
                        if t < 0.8: dot(CX + math.cos(a) * r * sp * back, CY + math.sin(a) * r * sp * back + fall * back, cols[min(4, age + k)])
            if f == 4:                                               # the flash
                for dx in range(-2, 3):
                    for dy in range(-2, 3):
                        if abs(dx) + abs(dy) <= 2: dot(CX + dx, CY + dy, cols[0])
        if 11 <= f < 16:                                             # glitter as it dies away
            for _ in range(22 - 3 * (f - 11)):
                a, d = rnd.uniform(0, 2 * math.pi), rnd.uniform(0.3, 1.0) * R
                dot(CX + math.cos(a) * d, CY + math.sin(a) * d + 11, rnd.choice((cols[0], cols[1], (255, 255, 255))))
        frames.append(im)                                            # 16, 17: dark sky, a pause before the next one
    return frames

for style, seed in (("gold", 1), ("red", 2), ("green", 3)):
    d = os.path.join(HERE, "art", "burst_" + style); os.makedirs(d, exist_ok=True)
    for i, im in enumerate(burst(style, seed)): im.save(os.path.join(d, f"{i:02d}.png"))
print("drawn")
