#!/usr/bin/env python3
"""Turn the pictures in art/hd/ into the art pack packs/pack0.bin and its index include/assets.h (double-size art;
the pictures live in the pack, not in the firmware).

  python3 tools/mkassets.py

packs/pack0.bin holds every picture (layout in include/pack.h). include/assets.h holds only the sizes and names the
firmware is built against, the tables it fills in RAM at start, and bindAssets(), which finds each one in the packs.

House: roomA.png + roomB.png side by side (1584 x 336), a timber post drawn over the join. Stored as colour
numbers, each row cut into 256-pixel pieces and run-length packed (the board unpacks only the pieces in view).
Pixels of things that flicker or twinkle (fire, candles, tree and garland lights, TV screen, window glass) get
their own colour numbers ("zones") so the firmware can change just those colours.

Elf: frames in art/hd/elf/<state>/animations/<name>/<direction>/ (cat: art/hd/cat/). Each frame is cropped to its
drawn part and run-length packed row by row; the anchor is the point between his feet on the floor.
West-facing clips are the east ones mirrored when drawn. Props (ball, toys) are single frames from art/hd/props/.
"""
import colorsys, os, struct, sys, zlib
import numpy as np
from PIL import Image
from scipy import ndimage

HERE = os.path.dirname(os.path.abspath(__file__)); ROOT = os.path.dirname(HERE)
HD = os.path.join(ROOT, "art/hd"); ELF = os.path.join(HD, "elf"); OUT = os.path.join(ROOT, "include/assets.h")
PACK_OUT = os.path.join(ROOT, "packs/pack0.bin")
ROOM_B_DOWN = 10           # room B's wall meets its floor 10 rows higher than room A's: slide it down to match
A_CUT, POST_W, B_CUT = 752, 28, 20   # room A is cut after the tree, then a timber wall end, then room B from just left of its sofa
                           # (both pictures have a side wall in perspective at the join; he looked as if he walked through it)
BX = A_CUT + POST_W - B_CUT  # house x of room B's own x = 0

def hsv(c):
    h, s, v = colorsys.rgb_to_hsv(c[0] / 255, c[1] / 255, c[2] / 255); return h * 360, s, v
def bright(c): return hsv(c)[2] > 0.70
def flame(c): return hsv(c)[2] > 0.85 and hsv(c)[0] < 70
def bulb(c):
    h, s, v = hsv(c); return v > 0.55 and s > 0.25 and not (60 < h < 150)
def dot(c):                # small garland lights: yellow, blue, purple (not the red bows, not the green needles)
    h, s, v = hsv(c); return v > 0.55 and s > 0.25 and (25 < h < 60 or 170 < h < 330)
def sky(c):
    h, s, v = hsv(c); return 200 < h < 250 and s > 0.3 and v < 0.6

# name, boxes (x0, y0, x1, y1) in house pixels, which pixels, how they are grouped, at most how many colours
# (the zone's rarer colours are replaced by its nearest common one, to stay inside 256 colour numbers)
D = ROOM_B_DOWN
ZONES = [
    ("FIRE", [(470, 190, 526, 245)], bright, lambda x, y: ((x // 5) + (y // 5) * 3) % 4, 8),
    ("CANDLE", [(402, 98, 422, 128), (565, 98, 585, 128), (568, 178, 584, 200), (BX + 238, 100 + D, BX + 262, 130 + D), (BX + 572, 180 + D, BX + 592, 204 + D)], flame, lambda x, y: 1 if x > BX + 500 else 0, 4),      # group 1 = the candle by the bed (stays lit at night)
    ("TREE", [(655, 78, 754, 266)], bulb, lambda x, y: ((x // 7) * 7 + (y // 7) * 3) % 4, 10),
    ("GARLAND", [(0, 50, 1600, 100)], dot, lambda x, y: ((x // 6) + (y // 6)) % 2, 6),
    ("TV", [(393, 181, 429, 219)], "dominant", lambda x, y: ((y - 181) // 6) * 8 + (x - 393) // 6, 1),
    ("GLASS", [(BX + 470, 100 + D, BX + 572, 206 + D)], sky, lambda x, y: 0, 3),
]

# clip name, state folder, where its frames are, frames per second
CLIPS = [
    ("STAND_S", "Idle", "rotations/south.png", 1), ("STAND_E", "Idle", "rotations/east.png", 1), ("STAND_N", "Idle", "rotations/north.png", 1),
    ("IDLE_S", "Idle", "animations/idle/south", 5), ("IDLE_E", "Idle", "animations/idle/east", 5), ("IDLE_N", "Idle", "animations/idle/north", 5),
    ("WALK_E", "Idle", "animations/walk/east", 10), ("WALK_S", "Idle", "animations/walk/south", 10), ("WALK_N", "Idle", "animations/walk/north", 10),
    ("RUN_E", "Idle", "animations/run/east", 12),
    
    ("KICK_E", "Idle", "animations/kick2/east", 10),
    ("WAVE_S", "Idle", "animations/wave/south", 8), ("CHEER_S", "Idle", "animations/cheer/south", 9), ("JUMP_S", "Idle", "animations/jump/south", 10),
    ("DANCE_S", "Idle", "animations/dance/south", 8), ("STRETCH_S", "Idle", "animations/stretch/south", 6),
    ("DRINK_S", "Mug", "animations/drink/south", 6), ("MUG_S", "Mug", "rotations/south.png", 1),
    ("COOK_E", "Spoon", "animations/cook2/east", 7), ("SPOON_E", "Spoon", "rotations/east.png", 1), ("SITEAT_E", "Idle", "animations/siteat/east", 6),
    ("PUSH_E", "Idle", "animations/push/east", 7), ("SITFLOOR_N", "Idle", "animations/sitfloor/north", 6),
    ("CROUCH_S", "Idle", "animations/crouch/south", 9), ("COUNT_N", "Idle", "animations/count/north", 5),
    ("READ_S", "Book", "animations/readfloor/south", 5), ("DRAW_E", "Idle", "animations/draw/east", 6),
    ("WAVE_E", "Idle", "animations/wave_e/east", 8), ("HAMMER_E", "Idle", "animations/hammer/east", 8),
]
# Clips added after houses were out (visits: the wave seen from the side). They come last in the table and are bound
# only if the house has them (older firmware binds the first HOUSE_MIN clips by number and ignores the rest; newer
# firmware with an older house leaves them empty and does without). They take no part in working out his colour
# numbers, so every earlier frame keeps exactly its numbers (and the self-test its value).
LATE_CLIPS = {"WAVE_E", "HAMMER_E"}
# single pictures added later (the toys two elves build together): optional in the house, and with a small colour
# table of their own (TOY_PAL): matched to his fixed colours, their light wood turned skin pink and cream turned peach
LATE_PROPS = {"TOY_PARTS", "TOY_TRAIN", "TOY_TEDDY", "TOY_HORSE", "TOY_SOLDIER", "TOY_DRUM"}
# the cat: its own colour table; its rotation east is the size and floor reference
CAT = os.path.join(HD, "cat")
CAT_CLIPS = [
    ("STAND_E", "Idle", "rotations/east.png", 1), ("SIT_S", "Idle", "rotations/south.png", 1),
    ("WALK_E", "Idle", "animations/walk/east", 10), ("RUN_E", "Idle", "animations/run/east", 12),
    ("SLEEP_E", "Idle", "animations/sleep/east", 3), ("POUNCE_E", "Idle", "animations/pounce/east", 10),
]
# a clip that is not drawn yet uses this one instead
FALLBACK = {"IDLE_S": "STAND_S", "IDLE_E": "STAND_E", "IDLE_N": "STAND_N", "WALK_S": "STAND_S", "WALK_N": "STAND_N", "RUN_E": "WALK_E", "MUG_S": "STAND_S", "DRINK_S": "STAND_S",
            "COOK_E": "STAND_E", "SPOON_E": "STAND_E", "SITEAT_E": "STAND_E", "PUSH_E": "STAND_E", "SITFLOOR_N": "STAND_N",
            "KICK_E": "STAND_E", "WAVE_S": "STAND_S", "CHEER_S": "STAND_S", "JUMP_S": "STAND_S",
            "DANCE_S": "STAND_S", "STRETCH_S": "STAND_S", "CROUCH_S": "STAND_S", "COUNT_N": "STAND_N", "READ_S": "STAND_S", "DRAW_E": "STAND_E", "WAVE_E": "STAND_E", "HAMMER_E": "STAND_E",
            "CAT_SIT_S": "CAT_STAND_E", "CAT_WALK_E": "CAT_STAND_E", "CAT_RUN_E": "CAT_WALK_E", "CAT_SLEEP_E": "CAT_STAND_E", "CAT_POUNCE_E": "CAT_STAND_E"}
LOOP_FROM = {"READ_S": 5, "CAT_SLEEP_E": 5}   # clip -> frame it repeats from, for clips that start with a part played once
# frames that still count for the colour palette (it is pinned to what the first version had) but are not played:
# the eating clip's first picture is the end of sitting down, with the chair still half see-through; played in the
# loop it flashed a ghostly chair and a 5 px hop every 1.3 s
PALETTE_ONLY_FIRST = {"SITEAT_E": 1}
SKIP_FIRST = {"SITEAT_E": 4, "DRAW_E": 4}      # (of lying down only the last picture is used: the view cuts to him already in bed)            # leave out these first frames (sitting down, where a ghostly chair fades in)
PROPS = ["ball", "stool", "car", "sleephead", "drawing_santa", "drawing_tree", "drawing_cat", "toy_parts", "toy_train", "toy_teddy", "toy_horse", "toy_soldier", "toy_drum"]
# The elf's colour table is made from the art he had in version 1.1 only (same frames, same order, same method as
# then), so every old frame keeps exactly its old colours; newer art is matched to that table.
LEGACY_CLIPS = {"STAND_S", "STAND_E", "STAND_N", "IDLE_S", "IDLE_E", "IDLE_N", "WALK_E", "WALK_S", "WALK_N", "RUN_E", "KICK_E", "WAVE_S", "CHEER_S", "JUMP_S",
                "DANCE_S", "STRETCH_S", "DRINK_S", "MUG_S", "COOK_E", "SPOON_E", "SITEAT_E", "PUSH_E", "SITFLOOR_N"}
LEGACY_PROPS = {"BALL", "STOOL", "CAR", "SLEEPHEAD"}
FACES = "faces"                        # art/hd/faces/*.png: 160 x 160 pictures of his face at the porthole     # art/hd/props/<name>.png, optional

def c565(c): return ((int(c[0]) >> 3) << 11) | ((int(c[1]) >> 2) << 5) | (int(c[2]) >> 3)
def carr(name, vals, typ="uint8_t", per=40):
    vals = list(vals); s = f"static const {typ} {name}[] = {{\n"
    for i in range(0, len(vals), per): s += ",".join(str(int(v)) for v in vals[i:i + per]) + ",\n"
    return s + "};\n"
class Pack:
    """An art pack (layout in include/pack.h), plus the lines assets.h needs to find its entries at start."""
    TYPES = {"uint8_t": ("B", 1), "uint16_t": ("H", 2), "uint32_t": ("I", 4)}
    def __init__(self): self.ents = []; self.decl = []; self.bind = []
    def add(self, name, kind, esz, data):
        assert name.isascii() and len(name) < 22 and name not in (e[0] for e in self.ents), name
        self.ents.append((name, kind, esz, bytes(data))); return len(self.ents) - 1
    def array(self, name, vals, typ="uint8_t", expose=True, optional=False, anysize=False):
        """optional: the firmware also runs with a house pack that lacks it (the pointer is then null)
        anysize: any length is fine (data read through its own table of offsets from the same pack, so a house with
        repainted art still starts with older or newer firmware)"""
        f, n = self.TYPES[typ]; vals = [int(v) for v in vals]
        i = self.add(name, 1, n, struct.pack(f"<{len(vals)}{f}", *vals))
        if expose: self.decl.append(f"static const {typ} *{name};\n"); self.bind.append(f'  {name} = b.array<{typ}>("{name}", {0 if anysize else len(vals)}{", true" if optional else ""});\n')
        return i
    def frames(self, name, recs, single=False, optional=False, late=False):   # recs: (w, h, ax, ay, data entry, zlen, dict, ox, oy, tw, th)
        self.add(name, 2, 20, b"".join(struct.pack("<HHhhHHBBBBB3x", *r) for r in recs))
        if late:                           # a single picture added later: bound if the house has it, else left empty (z null)
            self.decl.append(f"static Frame {name};\n"); self.bind.append(f'  if (b.has("{name}")) b.frames("{name}", &{name}, 1); else {name} = Frame{{}};\n')
        elif optional: self.decl.append(f"static Frame {name}[{len(recs)}];\n")       # (bound with its clip, if the house has it)
        elif single: self.decl.append(f"static Frame {name};\n"); self.bind.append(f'  b.frames("{name}", &{name}, 1);\n')
        else: self.decl.append(f"static Frame {name}[{len(recs)}];\n"); self.bind.append(f'  b.frames("{name}", {name}, {len(recs)});\n')
    def clips(self, name, recs, ftabs, pal, cap=None, optional=()):   # recs: (frames entry, n, fps, loop); ftabs: their frame tables' names
        self.add(name, 3, 8, b"".join(struct.pack("<HBBBB2x", *r, pal) for r in recs))
        self.decl.append(f"static Clip {name}[{cap or len(recs)}];\n")
        for i, (r, ft) in enumerate(zip(recs, ftabs)):
            if ft in optional: self.bind.append(f'  if (b.fits("{ft}", {r[1]}, "{name}", {i})) {{ b.frames("{ft}", {ft}, {r[1]}); b.clip("{name}", {i}, {name}[{i}], {ft}, {r[1]}); }} else {name}[{i}] = Clip{{}};\n')
            else: self.bind.append(f'  b.clip("{name}", {i}, {name}[{i}], {ft}, {r[1]});\n')
    def faces(self, name, recs, need=None):              # recs: (data entry, zlen, palette entry); need: fewest a house may have
        self.add(name, 4, 8, b"".join(struct.pack("<HHHH", *(r + (0,))[:4]) for r in recs))       # data, zlen, palette, tags (0: none)
        self.decl.append(f"static FacePic {name}[{max(1, len(recs))}];\n"); self.bind.append(f'  b.faces("{name}", {name}, {len(recs)}{", " + str(need) if need is not None and need != len(recs) else ""});\n')
    def write(self, path, title):
        n = len(self.ents); off = 32 + 32 * n; dirs = b""; blob = b""
        for name, kind, esz, data in self.ents:
            pad = (-(off + len(blob))) % 4; blob += b"\0" * pad
            dirs += struct.pack("<22sBBII", name.encode(), kind, esz, off + len(blob), len(data)); blob += data
        body = dirs + blob; size = 32 + len(body)
        head = struct.pack("<4sHHII16s", b"PEEK", 1, n, size, zlib.crc32(body) & 0xFFFFFFFF, title.encode()[:16])
        os.makedirs(os.path.dirname(path), exist_ok=True); open(path, "wb").write(head + body); return size
P = Pack()

def packbits(r):
    out = bytearray(); i = 0; n = len(r)
    while i < n:
        j = i
        while j + 1 < n and r[j + 1] == r[i] and j - i < 128: j += 1
        if j - i + 1 >= 3: out += bytes([126 + (j - i + 1), r[i]]); i = j + 1
        else:
            k = i
            while k < n and k - i < 128:
                if k + 2 < n and r[k] == r[k + 1] == r[k + 2]: break
                k += 1
            out += bytes([k - i - 1]) + bytes(r[i:k]); i = k
    return out

def house_picture():
    A = np.array(Image.open(os.path.join(HD, "roomA.png")).convert("RGB")); B = np.array(Image.open(os.path.join(HD, "roomB.png")).convert("RGB"))
    d = ROOM_B_DOWN; H = A.shape[0]
    B = np.concatenate([B[:d], B[:H - d - 6], B[H - 6:]], axis=0)          # slide down, keep the dark strip at the very bottom
    post = np.zeros((H, POST_W, 3), np.uint8)
    dark, mid, lite, edge = (0x34, 0x13, 0x0f), (0x5c, 0x2b, 0x1a), (0x74, 0x30, 0x16), (0x03, 0x01, 0x01)
    for k in range(POST_W):                       # a wall end seen edge-on: he passes behind it, like going through a doorway
        post[:, k] = edge if k in (0, POST_W - 1) else lite if k in (3, 4, 5) else mid if k < 12 else dark if k < POST_W - 5 else mid
    for y in range(18, H - 6, 46): post[y:y + 2, 1:POST_W - 1] = dark; post[y + 2, 1:POST_W - 1] = lite      # plank joints
    post[H - 6:] = A[H - 6:, :POST_W]
    a = np.concatenate([A[:, :A_CUT], post, B[:, B_CUT:]], axis=1)
    # the floor goes on to the bottom edge (art/hd/floor_bottom.png, painted over the dark strip the rooms ended in): we
    # look in through the window of his door, where no edge of the floor could be seen
    fb = os.path.join(HD, "floor_bottom.png")
    if os.path.isfile(fb):
        f = np.array(Image.open(fb).convert("RGB")); assert f.shape[1] == a.shape[1], "floor_bottom.png: the house's width"
        a[a.shape[0] - f.shape[0]:] = f
    return a

def room(out, stats):
    a = house_picture(); H, W = a.shape[:2]; Image.fromarray(a).save(os.path.join(HD, "house_joined.png"))
    cols = sorted({tuple(int(v) for v in p) for p in a.reshape(-1, 3)}); index = {c: i for i, c in enumerate(cols)}; pal = [c565(c) for c in cols]
    px = np.zeros((H, W), np.uint8)
    for c, i in index.items(): px[(a == np.array(c, np.uint8)).all(axis=2)] = i
    out.append(f"const int ROOM_W = {W}, ROOM_H = {H}, ROOM_NSEG = {(W + 255) // 256}, ROOM_BX = {BX}, ROOM_POST_X0 = {A_CUT}, ROOM_POST_X1 = {A_CUT + POST_W};\n")
    for name, boxes, pick, group, kmax in ZONES:
        if pick == "dominant":                      # the commonest colour in the box and the light ones (reflections)
            x0, y0, x1, y1 = boxes[0]; r = [tuple(int(v) for v in p) for p in a[y0 + 4:y1 - 4, x0 + 4:x1 - 4].reshape(-1, 3)]
            top = max(set(r), key=r.count); pick = (lambda top: lambda c: c == top or hsv(c)[2] > 0.72)(top)
        start = len(pal); slot = {}; base = []; grp = []; n = 0
        cnt = {}
        for (x0, y0, x1, y1) in boxes:
            for p in a[max(0, y0):min(H, y1), max(0, x0):min(W, x1)].reshape(-1, 3):
                c = tuple(int(v) for v in p)
                if pick(c): cnt[c] = cnt.get(c, 0) + 1
        keep = sorted(cnt, key=cnt.get, reverse=True)[:kmax]
        near = {c: min(keep, key=lambda k: sum((k[i] - c[i]) ** 2 for i in range(3))) for c in cnt}
        for (x0, y0, x1, y1) in boxes:
            for y in range(max(0, y0), min(H, y1)):
                for x in range(max(0, x0), min(W, x1)):
                    c = tuple(int(v) for v in a[y, x])
                    if not pick(c): continue
                    c = near[c]; k = (c, int(group(x, y)))
                    if k not in slot: slot[k] = len(pal); pal.append(c565(c)); base.append(c565(c)); grp.append(k[1])
                    px[y, x] = slot[k]; n += 1
        out.append(f"const int ZONE_{name}_START = {start}, ZONE_{name}_N = {len(base)};\n")
        P.array(f"ZONE_{name}_BASE", base or [0], "uint16_t"); P.array(f"ZONE_{name}_GROUP", grp or [0])
        stats.append(f"{name} {n} px/{len(base)} colours")
    assert len(pal) <= 256, f"too many room colours: {len(pal)}"
    data = bytearray(); offs = []
    for y in range(H):
        for s in range(0, W, 256): offs.append(len(data)); data += packbits(px[y, s:s + 256].tolist())
    out.append(f"const int ROOM_PAL_N = {len(pal)};\n"); P.array("ROOM_PAL", pal, "uint16_t")
    P.array("ROOM_OFF", offs, "uint32_t"); P.array("ROOM_DATA", data, anysize=True)
    stats.append(f"house {W}x{H}, {len(pal)} colours, {len(data) + 4 * len(offs)} bytes packed (raw {W * H})")
    return len(data) + 4 * len(offs)

def clean(f):
    lab, n = ndimage.label(f[..., 3] > 127, structure=np.ones((3, 3)))
    if n > 1:
        sizes = ndimage.sum(np.ones_like(lab), lab, range(1, n + 1))
        for i, sz in enumerate(sizes, 1):
            if sz < 12: f[lab == i] = 0
    return f

def deflate(data, zdict=None):
    c = zlib.compressobj(9, zlib.DEFLATED, -15, 9, zlib.Z_DEFAULT_STRATEGY, **({"zdict": zdict} if zdict else {}))
    return c.compress(data) + c.flush()

def palette_for(pixels, n=255):
    cols = np.unique(pixels, axis=0)
    if len(cols) <= n: return cols.astype(np.int32)
    strip = Image.fromarray(pixels[None, ::max(1, len(pixels) // 400000)].astype(np.uint8), "RGB")
    q = strip.quantize(n, method=Image.Quantize.MEDIANCUT, dither=Image.Dither.NONE)
    return np.array(q.getpalette()[:n * 3], np.int32).reshape(-1, 3)

# ---------------------------------------------------------------- telling his clothes from his eyes (outfit colours)
# His tunic, hat and shoes are green, and so are his eyes. The door recolours his clothes by palette entry, so the eyes
# get entries of their own: copies of the same colours (nothing changes on the screen), kept out of the recolouring.
# Tags per palette entry: 0 leave alone, 1 outfit (recoloured), 3 eye. The cat: 1 fur.
def is_green(c):                           # his clothes' greens, from yellowish to the teal of their shadows
    h, s, v = hsv(c); return 65 < h < 185 and s > 0.18 and v > 0.06
def is_fur(c):
    h, s, v = hsv(c); return 0.02 * 360 < h < 0.13 * 360 and s > 0.30
EYE_ROWS = 58         # his eyes sit 44-50 rows below the top of his hat in every pose; green bits of his clothes, 66 or more
def eye_mask(I, green):
    """His eyes in one frame of colour numbers: small green clusters in his head (within EYE_ROWS of the top of the
    figure: measured from his hat, not as a share of the figure, which is shorter when he crouches, reads or crawls),
    not touching a big green area."""
    op = I > 0; ys = np.where(op.any(axis=1))[0]
    if not len(ys): return np.zeros(I.shape, bool)
    head = ys.min() + EYE_ROWS
    G = green[I]; lab, n = ndimage.label(G, structure=np.ones((3, 3)))
    if not n: return np.zeros(I.shape, bool)
    sizes = ndimage.sum(np.ones_like(lab), lab, range(1, n + 1))
    EYE = 30                                                        # an eye is at most this many pixels (bigger in front views)
    bigd = ndimage.binary_dilation(np.isin(lab, [k + 1 for k, sz in enumerate(sizes) if sz > EYE]), iterations=2)
    out = np.zeros(I.shape, bool)
    for k, sz in enumerate(sizes, 1):
        if sz > EYE: continue
        m = lab == k
        if np.where(m)[0].mean() < head and not (m & bigd).any(): out |= m
    return out
def check_eyes(IX, tags, palrgb):
    """Every frame of his, after the eye colours have their own numbers: anything that looks like an eye (a small green
    patch with a dark pupil or rim right next to it, near the top of him) must have its own eye colours (tag 3), or it
    turns red, blue ... in another outfit. Stops the build if an eye has none at all (the eye finder missed it; this
    happened with his crouching, reading, drawing and crawling frames). A few eye shades without room for a copy of
    their own (the palette is full) are counted by elf_palette_tags instead."""
    dark = np.zeros(256, bool); green = np.zeros(256, bool)
    for i, c in enumerate(palrgb, 1): dark[i] = hsv(c)[2] < 0.22; green[i] = is_green(c)
    bad = []
    for name, frames in IX.items():
        for k, I in enumerate(frames):
            ys = np.where((I > 0).any(axis=1))[0]
            if not len(ys): continue
            lab, n = ndimage.label(green[I], structure=np.ones((3, 3)))
            for j in range(1, n + 1):
                m = lab == j; sz = int(m.sum())
                if not (6 <= sz <= 30) or np.where(m)[0].mean() > ys.min() + 60: continue
                if (ndimage.binary_dilation(m, iterations=2) & ~m & dark[I]).sum() < 3: continue
                if not any(tags[v] == 3 for v in np.unique(I[m])): bad.append(f"{name} {k}")
    assert not bad, "eyes the eye finder missed (they would change colour with his outfit) in: " + ", ".join(sorted(set(bad)))
def face_eye_mask(rgb, low=0.68):
    """His eyes in a 160 x 160 face picture: green areas well inside the picture, much smaller than the hat or tunic,
    no lower than low (as a share of the height: his eyes sit near the bottom only when he peeks over the edge)."""
    a = rgb.astype(np.float32) / 255; import colorsys as _c
    hsv_ = np.array([_c.rgb_to_hsv(*p) for p in a.reshape(-1, 3)]).reshape(a.shape)
    G = (hsv_[..., 0] > 65 / 360) & (hsv_[..., 0] < 185 / 360) & (hsv_[..., 1] > 0.18) & (hsv_[..., 2] > 0.06)
    dark = hsv_[..., 2] < 0.22                                      # pupils and the lines round the eyes
    lab, n = ndimage.label(G, structure=np.ones((3, 3))); out = np.zeros(G.shape, bool)
    for k in range(1, n + 1):
        m = lab == k; ys, xs = np.where(m)
        if not (6 <= m.sum() < 800 and ys.min() > 6 and ys.max() < 154 and xs.min() > 6 and xs.max() < 154 and 0.25 * 160 < ys.mean() < low * 160): continue
        near = ndimage.binary_dilation(m, iterations=2) & ~m        # an eye has its pupil (or its dark rim) right there
        if (near & dark).sum() >= 3 or (dark[ys.min():ys.max() + 1, xs.min():xs.max() + 1]).sum() >= 3: out |= m
    return out
def elf_palette_tags(palrgb, frames, extra=()):
    """His palette with eye copies, and how to renumber his frames. Entries that show the same screen colour as an
    earlier entry are merged into it (no change on the screen); the slots this frees hold copies of his eye colours.
    frames: his animation frames (searched for eyes); extra: his props (they use colours too, but have no eyes)."""
    c = [c565(x) for x in palrgb]; first = {}; canon = [first.setdefault(v, i) for i, v in enumerate(c)]
    free = [i for i in range(len(palrgb)) if canon[i] != i]
    lut = np.arange(256); lut[1:len(palrgb) + 1] = np.array(canon) + 1
    green = np.zeros(256, bool); green[1:len(palrgb) + 1] = [is_green(x) for x in palrgb]
    # which colours his eyes use, and which of those his clothes use as well: only those need a copy for the eyes
    eyecols, other, eyen = set(), set(), {}
    for I in frames:
        J = lut[I]; m = eye_mask(J, green); other |= set(np.unique(J[~m]).tolist())
        for v, k in zip(*np.unique(J[m], return_counts=True)): eyen[int(v)] = eyen.get(int(v), 0) + int(k)
    for I in extra: other |= set(np.unique(lut[I]).tolist())
    eyecols = set(eyen); eyecols.discard(0); shared = sorted(eyecols & other, key=lambda v: -eyen[v]); only = eyecols - other
    used = set(); [used.update(np.unique(lut[I]).tolist()) for I in list(frames) + list(extra)]
    free = free + [i for i in range(len(palrgb)) if canon[i] == i and i + 1 not in used]      # entries nothing uses are free too
    pal2 = palrgb.copy(); eyelut = np.arange(256); copies = set()
    for v, slot in zip(shared, free): pal2[slot] = palrgb[v - 1]; eyelut[v] = slot + 1; copies.add(slot)
    if len(shared) > len(free):                                     # more eye shades than room: the rarest stay as they are (his own colours
        left = sum(eyen[v] for v in shared[len(free):])             # are untouched; in another outfit colour those few pixels take it too)
        print(f"his eyes: {len(shared) - len(free)} of {len(shared)} shades have no room of their own: {left} eye pixels in all his frames follow the outfit colour")
    copies |= {v - 1 for v in only}                                 # used by his eyes alone: marked as eye where they are
    tags = [0] + [3 if i in copies else (1 if canon[i] == i and is_green(pal2[i]) else 0) for i in range(len(pal2))]
    return pal2, lut, eyelut, green, tags
def face_record(P, name, im, peek=False):
    """One 160 x 160 face into the pack: 128 colours, then copies of the colours his eyes use (same on the screen, so
    his eyes keep their colour in another outfit), and a tag per colour (1 outfit, 3 eye). Returns the record for the
    faces table and the bytes it takes. peek: he peeks over the bottom edge, so his eyes are low in the picture."""
    q = im.quantize(128, method=Image.Quantize.MEDIANCUT, dither=Image.Dither.NONE); pl = (q.getpalette() + [0] * 384)[:128 * 3]
    pal = [c565(pl[k * 3:k * 3 + 3]) for k in range(128)]; qa = np.array(q.getdata(), np.uint8).reshape(160, 160)
    eyes = face_eye_mask(np.array(im), 0.92 if peek else 0.68); copy = {}
    for v in sorted(set(np.unique(qa[eyes]).tolist())): copy[v] = len(pal); pal.append(pal[v])
    for v, c in copy.items(): qa[eyes & (qa == v)] = c
    ftags = [3 if k >= 128 else (1 if is_green(tuple(pl[k * 3:k * 3 + 3])) else 0) for k in range(len(pal))]
    data = zlib.compress(qa.tobytes(), 9)
    zi = P.array(f"{name}_Z", data, expose=False); pi = P.array(f"{name}_P", pal, "uint16_t", expose=False)
    ti = P.array(f"{name}_T", ftags, expose=False); return (zi, len(data), pi, ti), len(data) + 3 * len(pal)
def elf_numbering():
    """His colour numbering exactly as group() makes it: (palette to match colours against, lut, eyelut, green).
    Frames matched with elf_indexer() then renumber(..., lut, eyelut, green) use the house's own numbers."""
    clips, _ = load_clips(ELF, CLIPS)
    props = [(q.upper(), np.array(Image.open(os.path.join(HD, "props", q + ".png")).convert("RGBA"))) for q in PROPS if os.path.isfile(os.path.join(HD, "props", q + ".png"))]
    pc = [c for c in clips if c[0] in LEGACY_CLIPS]; pp = [q for q in props if q[0] in LEGACY_PROPS]
    palrgb = palette_for(np.concatenate([f[f[..., 3] > 127][:, :3] for _, fs, _ in pc for f in fs] + [f[f[..., 3] > 127][:, :3] for _, f in pp]))
    index = Indexer(palrgb)
    frames = [index(f) for n, fs, _ in clips if n not in LATE_CLIPS for f in fs[PALETTE_ONLY_FIRST.get(n, 0):]]
    _, lut, eyelut, green, _ = elf_palette_tags(palrgb, frames, [index(f) for n, f in props if n not in LATE_PROPS])
    return palrgb, lut, eyelut, green
def elf_indexer():
    """Matches new elf-coloured art (a pack's clips) to his colours as the house numbers them: never to an entry that
    now holds a copy of an eye colour (those show the eye's colour and do not follow his outfit)."""
    palrgb, lut, eyelut, green = elf_numbering()
    return Indexer(palrgb, {int(eyelut[v]) - 1 for v in range(256) if eyelut[v] != v})
def renumber(I, lut, eyelut, green):
    J = lut[I]; m = eye_mask(J, green); return np.where(m, eyelut[J], J).astype(np.uint8)

class Indexer:
    def __init__(self, palrgb, banned=()):                           # banned: entries (0-based) never matched to
        self.pal = np.array(palrgb, np.int64).copy(); self.lut = {}
        for i in banned: self.pal[i] = (-10000, -10000, -10000)
    def __call__(self, f):                 # RGBA frame -> colour numbers, 0 = see-through
        out = np.zeros(f.shape[:2], np.uint8); op = f[..., 3] > 127
        cols = f[op][:, :3].astype(np.int32); keys = cols[:, 0] * 65536 + cols[:, 1] * 256 + cols[:, 2]
        u, inv = np.unique(keys, return_inverse=True)
        m = np.array([self.lut.setdefault(int(k), int(((self.pal - np.array([k >> 16, (k >> 8) & 255, k & 255])) ** 2).sum(1).argmin()) + 1) for k in u], np.uint8)
        out[op] = m[inv]; return out

def load_clips(root, spec, prefix=""):
    def frames(state, src):
        p = os.path.join(root, state, src)
        if os.path.isfile(p): return [p]
        if os.path.isdir(p): return [os.path.join(p, f) for f in sorted(os.listdir(p)) if f.endswith(".png")]
        return []
    clips = []; missing = []
    for name, state, src, fps in spec:
        key = prefix + name; fs = frames(state, src); k = SKIP_FIRST.get(key, 0)
        fs = fs[k:] if len(fs) > k else fs
        if fs: clips.append((key, [clean(np.array(Image.open(f).convert("RGBA"))) for f in fs], fps))
        else: missing.append(key)
    return clips, missing

def group(out, stats, tag, clips, missing, props, palname, legacy=None):
    """Frames of one character. Each clip is cut to one box that holds all its frames; the first frame (and the frame
    the clip repeats from) is packed on its own, every other frame is packed using the frame before it as a dictionary
    (the board unpacks it right after that frame, which is how clips play). About a quarter smaller than packing each
    frame alone; plain differences were measured and are larger, because every frame is redrawn slightly shifted."""
    pc = [c for c in clips if legacy is None or c[0] in legacy[0]]; pp = [p for p in props if legacy is None or p[0] in legacy[1]]
    allpx = np.concatenate([f[f[..., 3] > 127][:, :3] for _, fs, _ in pc for f in fs] + [f[f[..., 3] > 127][:, :3] for _, f in pp])
    palrgb = palette_for(allpx); index = Indexer(palrgb)
    clips = [(n, fs[PALETTE_ONLY_FIRST.get(n, 0):], fps) for n, fs, fps in clips]
    late = LATE_CLIPS if tag == "" else set()
    lateP = LATE_PROPS if tag == "" else set()
    IX = {n: [index(f) for f in fs] for n, fs, _ in clips if n not in late}; PX = {p: index(f) for p, f in props if p not in lateP}
    if tag == "":                                                   # the elf: his eyes get colours of their own (outfit colours)
        base = palrgb
        palrgb, lut, eyelut, green, tags = elf_palette_tags(palrgb, [x for v in IX.values() for x in v], list(PX.values()))
        IX = {n: [renumber(x, lut, eyelut, green) for x in v] for n, v in IX.items()}; PX = {p: lut[x].astype(np.uint8) for p, x in PX.items()}
        # late clips: matched to his colours as they are, never to an entry that now holds a copy of an eye colour
        slots = {int(eyelut[v]) - 1 for v in range(256) if eyelut[v] != v}; lix = Indexer(base, slots)
        for n, fs, _ in clips:
            if n in late: IX[n] = [renumber(lix(f), lut, eyelut, green) for f in fs]
        lp = [(p, f) for p, f in props if p in lateP]
        if lp:                                                      # the later pictures: their own colours, at most 127
            px = np.concatenate([f[f[..., 3] > 127][:, :3] for _, f in lp]); u = np.unique(px, axis=0)
            if len(u) > 127:
                q = Image.fromarray(px.reshape(1, -1, 3)).quantize(127, method=Image.Quantize.MEDIANCUT, dither=Image.Dither.NONE)
                u = np.array((q.getpalette() + [0] * 381)[:127 * 3], np.uint8).reshape(-1, 3)[:len(set(q.getdata()))]
            tix = Indexer(u)
            for p, f in lp: PX[p] = tix(f)
            # (its length is read from the house at run time: a house with repainted toys runs with older or newer firmware)
            P.array("TOY_PAL", [0] + [c565(c) for c in u], "uint16_t", expose=False)
            P.decl.append("static const uint16_t *TOY_PAL;\nstatic uint32_t TOY_PAL_N;      // (how many colours this house's toys have; 0: none)\n")
            P.bind.append('  TOY_PAL = b.arrayLen<uint16_t>("TOY_PAL", TOY_PAL_N);\n')
            stats.append(f"toys: {len(lp)} pictures, {len(u)} colours of their own")
        check_eyes(IX, tags, palrgb)
        P.array("ELF_TAG", tags, optional=True); stats.append(f"elf tags: {tags.count(1)} outfit colours, {tags.count(3)} eye colours")
    else:
        tags = [0] + [1 if is_fur(c) else 0 for c in palrgb]; P.array(f"{tag}TAG", tags, optional=True); stats.append(f"{tag}tags: {tags.count(1)} fur colours")
    stand = clips[0][1][0]; foot = int(np.where((stand[..., 3] > 127).any(axis=1))[0].max()) + 1; base_w, base_h = stand.shape[1], stand.shape[0]
    out.append(f"const int {palname}_N = {len(palrgb) + 1};\n"); P.array(palname, [0] + [c565(c) for c in palrgb], "uint16_t")
    total = 0; heights = []; maxf = 0; ftab = {}
    for name, fs, fps in clips:
        I = IX[name]; U = np.zeros(I[0].shape, bool)
        for x in I: U |= x > 0
        ys, xs = np.where(U); y0, y1, x0, x1 = ys.min(), ys.max() + 1, xs.min(), xs.max() + 1
        crops = [x[y0:y1, x0:x1].tobytes() for x in I]; assert len(crops[0]) <= 160 * 160 // 2, name
        if name in late: assert len(crops[0]) <= maxf, f"{name}: its box ({len(crops[0])} B) is bigger than his largest earlier frame ({maxf} B): every unpack buffer would grow"
        maxf = max(maxf, len(crops[0]))
        ox, oy = (fs[0].shape[1] - base_w) // 2, (fs[0].shape[0] - base_h) // 2
        ax, ay = base_w // 2 + ox - x0, foot + oy - y0; loop = LOOP_FROM.get(name, 0); loop = loop if loop < len(fs) else 0
        recs = []
        for i, c in enumerate(crops):
            key = i == 0 or i == loop; data = deflate(c, None if key else crops[i - 1]); total += len(data)
            # the frame's own drawn box inside the clip's box: drawing uses only that, exactly as when each frame had its own box
            sub = I[i][y0:y1, x0:x1] > 0; sy_, sx_ = np.where(sub.any(axis=1))[0], np.where(sub.any(axis=0))[0]
            fx, fy, fw, fh = int(sx_.min()), int(sy_.min()), int(sx_.max() - sx_.min() + 1), int(sy_.max() - sy_.min() + 1); assert fw < 256 and fh < 256
            di = P.array(f"S_{name}_{i}", data, expose=False); recs.append((x1 - x0, y1 - y0, ax, ay, di, len(data), 0 if key else 1, fx, fy, fw, fh))
        P.frames(f"F_{name}", recs, optional=name in late); ftab[name] = len(P.ents) - 1
        hs = [int(np.ptp(np.where((f[..., 3] > 127).any(axis=1))[0])) + 1 for f in fs]; heights.append(f"{name}:{len(fs)}f h{min(hs)}-{max(hs)}")
    names = [n for n, _, _ in clips]
    def resolve(n):
        while n not in names: n = FALLBACK[n]
        return n
    out.append(f"enum {tag}ClipId : uint8_t {{ " + ", ".join(f"CLIP_{n}" for n in names) + "".join(f", CLIP_{n} = CLIP_{resolve(n)}" for n in missing) + f", CLIP_{tag}COUNT_ }};\n")
    out.append(f"const int {tag or 'ELF_'}MAXF = {maxf};    // the largest frame, in bytes (its unpack buffer holds two)\n")
    P.clips(f"{tag}CLIPS", [(ftab[n], len(fs), fps, LOOP_FROM.get(n, 0) if LOOP_FROM.get(n, 0) < len(fs) else 0) for n, fs, fps in clips], [f"F_{n}" for n, _, _ in clips],
            1 if tag == "CAT_" else 0, None if tag == "CAT_" else "MAX_CLIPS", {f"F_{n}" for n in late})       # the elf's table has room for the clips packs add
    if tag == "": out.append(f"const int CLIP_HOUSE_MIN = {sum(1 for n in names if n not in late)};     // every house has the clips before this one; later ones may be missing (n 0)\n")
    for p, f in props:                     # single pictures, not packed (they are small and drawn often)
        I = PX[p]; ys, xs = np.where(I > 0); c = I[ys.min():ys.max() + 1, xs.min():xs.max() + 1]
        di = P.array(f"S_{p}", c.tobytes(), expose=False); total += c.size
        out.append(f"#define HAVE_PROP_{p} 1\n")
        P.frames(f"PROP_{p}", [(c.shape[1], c.shape[0], c.shape[1] // 2, c.shape[0], di, 0, 0, 0, 0, c.shape[1], c.shape[0])], single=True, late=p in lateP)
    stats.append(f"{tag or 'ELF_'}: {len(palrgb)} colours, {sum(len(fs) for _, fs, _ in clips)} frames + {len(props)} pictures, {total} bytes packed")
    stats.append("   " + " ".join(heights)); stats.append(f"   not drawn yet: {missing or 'none'}")
    return total

def sprites(out, stats):
    clips, missing = load_clips(ELF, CLIPS)
    props = [(p.upper(), np.array(Image.open(os.path.join(HD, "props", p + ".png")).convert("RGBA"))) for p in PROPS if os.path.isfile(os.path.join(HD, "props", p + ".png"))]
    total = group(out, stats, "", clips, missing, props, "ELF_PAL", (LEGACY_CLIPS, LEGACY_PROPS))
    cclips, cmissing = load_clips(CAT, CAT_CLIPS, "CAT_")
    total += group(out, stats, "CAT_", cclips, cmissing, [], "CAT_PAL") if cclips else 0
    # faces: whole-screen pictures, each with its own colours. File names: 0... peeking over the edge (a visit starts
    # with one), 1... the faces he pulls, 2... sleepy (the good-night visit), 3... greetings (hello and goodbye to a friend's
    # door; never drawn at random, so the other visits stay as they were)
    fdir = os.path.join(HD, FACES); fnames = sorted(f for f in os.listdir(fdir) if f.endswith(".png")) if os.path.isdir(fdir) else []
    ftotal = 0; ents = []
    for i, fn in enumerate(fnames):
        im = Image.open(os.path.join(fdir, fn)).convert("RGB"); assert im.size == (160, 160), fn
        r, n = face_record(P, f"FACE_{i}", im, fn.startswith("0")); ents.append(r); ftotal += n
    for g, nm in (("0", "PEEK"), ("1", "MAIN"), ("2", "SLEEPY"), ("3", "GREET")):
        idx = [i for i, f in enumerate(fnames) if f.startswith(g)]
        out.append(f"const int FACE_{nm}_START = {idx[0] if idx else 0}, FACE_{nm}_N = {len(idx)};\n")
    out.append(f"#define FACE_GREET_PICS {sum(1 for f in fnames if f.startswith('3'))}\n")     # for #if (show.h)
    out.append("enum FaceName : uint8_t { " + ", ".join(f"FACE_{os.path.splitext(f)[0][1:].upper()} = {i}" for i, f in enumerate(fnames)) + " };\n")
    out.append(f"const int FACE_N = {len(fnames)};\n")
    P.faces("FACES", ents, sum(1 for f in fnames if not f.startswith("3")))       # a house from before the greetings still binds
    # the yard seen through the glass with the front door open (visits, include/sweep.h): one picture of its own, no
    # outfit colours; optional, so firmware from before it binds this house and firmware with it binds older houses
    od = os.path.join(HD, "outside", "door110.png")
    if os.path.isfile(od):
        im = Image.open(od).convert("RGB"); assert im.size == (160, 160), od
        q = im.quantize(255, method=Image.Quantize.MEDIANCUT, dither=Image.Dither.NONE); pl = (q.getpalette() + [0] * 765)[:255 * 3]
        pal = [c565(pl[k * 3:k * 3 + 3]) for k in range(255)]; data = zlib.compress(bytes(q.getdata()), 9)
        zi = P.array("OUTSIDE_Z", data, expose=False); pi = P.array("OUTSIDE_P", pal, "uint16_t", expose=False)
        P.add("OUTSIDE", 4, 8, struct.pack("<HHHH", zi, len(data), pi, 0))
        stats.append(f"outside picture: {len(data) + 2 * len(pal)} bytes"); total += len(data) + 2 * len(pal)
    P.decl.append("static FacePic OUTSIDE_PIC;          // the yard with the door open (null z: this house has none)\n")
    P.bind.append('  if (b.has("OUTSIDE")) b.faces("OUTSIDE", &OUTSIDE_PIC, 1); else OUTSIDE_PIC = FacePic{};\n')
    stats.append(f"faces: {len(fnames)} pictures, {ftotal} bytes"); total += ftotal
    return total

def fronts(out, stats):
    """art/hd/fronts/<name>.png: house-sized pictures, white where the room is in front of him when he hides there
    (the furniture itself, and for the chest and armchair the floor just in front, which hides his legs when he ducks).
    Only these pixels are drawn over him, so the wall around the furniture never covers him. Emitted as 1 bit per
    pixel over the white part's box: MASK_<NAME> with MASK_<NAME>_X0, _Y0, _X1, _Y1 (house pixels, end exclusive)."""
    fdir = os.path.join(HD, "fronts"); total = 0
    names = sorted(f[:-4] for f in os.listdir(fdir) if f.endswith(".png")) if os.path.isdir(fdir) else []
    for need in ("armchair", "chest", "table", "tree"):                # include/house.h uses these three (FRONTS)
        if need not in names: sys.exit(f"art/hd/fronts/{need}.png is missing: include/house.h needs it")
    for n in names:
        if not n.replace("_", "").isalnum() or not n.isascii(): sys.exit(f"art/hd/fronts/{n}.png: use letters, digits and _ only (it becomes MASK_{n.upper()})")
    W, H = Image.open(os.path.join(HD, "house_joined.png")).size
    for n in names:
        m = np.array(Image.open(os.path.join(fdir, n + ".png")).convert("L")) > 127
        if m.shape != (H, W): sys.exit(f"art/hd/fronts/{n}.png must be {W} x {H}, the size of the house picture")
        ys, xs = np.nonzero(m)
        if not len(xs): sys.exit(f"art/hd/fronts/{n}.png is empty")
        x0, x1, y0, y1 = int(xs.min()), int(xs.max()) + 1, int(ys.min()), int(ys.max()) + 1
        bits = np.packbits(m[y0:y1, x0:x1], axis=1)          # each row padded to whole bytes, first pixel in the top bit
        N = n.upper(); P.array(f"MASK_{N}", bits.tobytes())
        out.append(f"const int MASK_{N}_X0 = {x0}, MASK_{N}_Y0 = {y0}, MASK_{N}_X1 = {x1}, MASK_{N}_Y1 = {y1};\n#define HAVE_MASK_{N} 1\n")
        total += bits.size; stats.append(f"front mask {n}: x {x0}..{x1} y {y0}..{y1}, {bits.size} bytes")
    return total

def main():
    out = ["// Made by tools/mkassets.py from art/hd/. Do not edit.\n#pragma once\n#include <stdint.h>\n",
           "struct Frame { uint16_t w, h; int16_t ax, ay; const uint8_t *z; uint16_t zlen; uint8_t dict, ox, oy, tw, th; };   // w x h colour numbers, raw-deflate packed (zlen 0: not packed; dict 1: packed against the frame before); ax, ay: box corner to the point between his feet; ox, oy, tw, th: the part actually drawn\n",
           "struct Clip { const Frame *f; uint8_t n, fps, loop, pal; };       // loop: the frame it repeats from; pal: 0 the elf's colours, 1 the cat's, 2 + k pack k's\n",
           "const int MAX_CLIPS = 128;             // the elf's clips, then the clips added by packs (numbered from CLIP_COUNT_)\n",
           "struct FacePic { const uint8_t *z; uint16_t zlen; const uint16_t *pal; const uint8_t *tag; uint16_t npal; };   // 160 x 160, zlib-packed, own colours; tag: which colours are his outfit (see ELF_TAG)\n",
           '#include "pack.h"\n']
    stats = []; a = room(out, stats); b = sprites(out, stats); b += fronts(out, stats)
    out.append("\n// Filled from the packs at start by bindAssets()\n"); out += P.decl
    out.append("\n// Finds every table above in the packs (newest first, pack 0 last). nullptr if all are there, else what is missing.\n"
               "inline const char *bindAssets(const pk::View *packs, int n) {\n  pk::Binder b(packs, n);\n")
    out += P.bind; out.append("  return b.err;\n}\n")
    size = P.write(PACK_OUT, "pack0 house")
    open(OUT, "w").write("".join(out)); print("\n".join(stats)); print(f"art total {a + b} bytes ({(a + b) / 1024:.0f} kB); packs/pack0.bin {size} bytes, {len(P.ents)} entries")

if __name__ == "__main__": main()
