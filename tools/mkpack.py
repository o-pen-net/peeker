#!/usr/bin/env python3
"""Build a pack (seasonal art and activities) from a folder:   python3 tools/mkpack.py packs-src/<name>

The folder holds pack.json and the pictures it names. The result is packs/<name>.bin (layout in include/pack.h),
which the door loads after pack 0 (the house). Try it in the simulator before it goes anywhere:

    PEEKER_PACKS=packs/<name>.bin:packs/pack0.bin ./elfsim 120 10 7 <days to Christmas> 1000 - <minute> ...

pack.json:
{
  "name": "newyear",                          letters, digits and _ (at most 15)
  "clips": {                                  its own animations: a folder of PNG frames (or one PNG), in order
    "BURST_GOLD": { "frames": "art/burst_gold", "fps": 10, "colours": "own", "loop": 0 }
  },                                          colours "own": the pack's own colour table (things: Santa, fireworks);
                                              "elf": matched to the elf's colours, drawn on his canvas (new elf moves)
                                              "cat": matched to the cat's colours, on its canvas (for CATDO)
  "dates": ["12-01", "12-26"],                optional: the pack's season (its faces show only then; any day without)
  "faces": ["art/face_santa.png"],            optional: porthole faces (160 x 160) that join his usual ones in season
  "replace": { "ROOM_PAL": "file.bin" },      optional: entries of pack 0 to replace, by name (rarely needed)
  "activities": [
    { "name": "Fireworks at the window",      shown on the door's page (at most 23 characters)
      "dates": ["12-31", "01-01"],            month-day, both included; may run over New Year. Leave out: any day
      "hours": [17, 20],                      from hour, to hour (not included). Leave out: any time he is up
      "weight": 3,                            how often it is picked at random among the others (0: only when due)
      "once_a_day": true,                     do it once a day as soon as its time comes (like meals)
      "replaces": "ACT_TREE",                 optional: in its dates, it is played instead of that activity
      "script": [ ["GO", 1280, 292], ["FACE", "NORTH"], ["WAIT", 1.5], ["END"] ] }
  ]
}

Script steps are the ones in include/house.h (GO, RUN, FACE, PUT, CLIP, ONCE, WAIT, SHOT, CUT, PAN, SET, FRONT, ...,
THING, THINGCLIP, MOVE, GONE). Written here with names and seconds:
  clips   by name: the elf's (READ_S, CHEER_S, ...) or the pack's own
  faces   SOUTH EAST NORTH WEST;  zooms  WIDE MID NEAR TIGHT (or a number for the 160-pixel screen)
  flags   TV NIGHT COOK ZZZ INBED HOP COUNT READ BALL
  times   in seconds (CLIP, ONCE: how long; WAIT; SLIDE, LIFT, MOVE: over how long)
  THING slot, clip, x, y, layer ("behind" him, "front", "window": outside, seen through the glass) [, "west"]
  THINGCLIP slot, clip [, "west"] [, "once"];  MOVE slot, x, y, seconds;  GONE slot (or -1: all)
  SIGN slot, "Happy New Year!", x, y [, "banner" | "plain"]   words on the wall (top middle at x, y; 40 letters at most)
  UNSIGN slot (or -1: both);   CATDO clip, seconds [, x]   the cat plays one of the pack's cat animations
"""
import json, os, re, struct, sys, zlib
import numpy as np
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__)); ROOT = os.path.dirname(HERE)
sys.path.insert(0, HERE)
import mkassets as MA                                                    # the same packing as the house's art

def enum(path, name):
    """The numbers of a C enum, read from the source (so the pack can never disagree with the firmware)."""
    src = open(os.path.join(ROOT, path)).read()
    m = re.search(r"enum\s+" + name + r"\s*:\s*\w+\s*\{(.*?)\};", src, re.S)
    if not m: sys.exit(f"enum {name} not found in {path}")
    out = {}; k = 0
    for item in m.group(1).replace("\n", " ").split(","):
        item = item.strip()
        if not item: continue
        if "=" in item:
            n, v = [x.strip() for x in item.split("=")]; k = out[v] if v in out else int(v, 0); out[n] = k
        else: out[item] = k
        k += 1
    return out

OPS = enum("include/script.h", "Op"); FLAGS = enum("include/script.h", "Flag"); FACES = enum("include/script.h", "Face")
ACTS = enum("include/script.h", "ActId"); CLIPS = enum("include/assets.h", "ClipId")
ZOOMS = {"WIDE": 128, "MID": 170, "NEAR": 256, "TIGHT": 512}
LAYERS = {"behind": 0, "front": 1, "window": 2}
TENTHS = {"CLIP": [1], "ONCE": [1], "WAIT": [0], "SLIDE": [1], "LIFT": [1], "MOVE": [3], "CATDO": [1]}     # argument positions given in seconds
# what is left for packs on the small door: its 1 MB packs partition less the house (packs/pack0.bin, in 4 kB blocks)
try: LIMIT_SMALL = 1048576 - (os.path.getsize(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "packs", "pack0.bin")) + 4095) // 4096 * 4096
except OSError: LIMIT_SMALL = 240 * 1024

def fail(msg): sys.exit("mkpack: " + msg)

def elf_numbering():
    """The elf's colour numbers exactly as tools/mkassets.py makes them (from his version 1.1 art, his eyes with
    colours of their own), so new elf moves use the very same numbers as his own and change colour with his outfit."""
    return MA.elf_numbering()

def cat_palette():
    """The cat's colours exactly as tools/mkassets.py makes them."""
    clips, _ = MA.load_clips(MA.CAT, MA.CAT_CLIPS, "CAT_")
    return MA.palette_for(np.concatenate([f[f[..., 3] > 127][:, :3] for _, fs, _ in clips for f in fs]))

def frames_of(folder, spec, elf):
    """elf: drawn character art, where specks of a few stray pixels are removed (as for the house's own art). Things
    keep every pixel: a spark of fireworks is one pixel on purpose."""
    p = os.path.join(folder, spec)
    files = [p] if os.path.isfile(p) else sorted(os.path.join(p, f) for f in os.listdir(p) if f.endswith(".png")) if os.path.isdir(p) else []
    if not files: fail(f"no pictures at {p}")
    return [(MA.clean if elf else (lambda a: a))(np.array(Image.open(f).convert("RGBA"))) for f in files]

def main():
    if len(sys.argv) != 2: fail("usage: python3 tools/mkpack.py packs-src/<name>")
    src = sys.argv[1].rstrip("/"); cfg = json.load(open(os.path.join(src, "pack.json")))
    outdir = os.environ.get("PACK_OUT", os.path.join(ROOT, "packs"))
    name = cfg["name"]
    if not re.fullmatch(r"[A-Za-z0-9_]{1,15}", name): fail("name: letters, digits and _ only, at most 15")
    P = MA.Pack(); clipnames = list(cfg.get("clips", {})); stats = []
    if len(clipnames) > 100: fail("too many clips")

    # ---- the pack's own clips
    loaded = {cn: (c, frames_of(src, c["frames"], c.get("colours", "own") in ("elf", "cat"))) for cn, c in cfg.get("clips", {}).items()}
    own = [f for c, fs in loaded.values() if c.get("colours", "own") == "own" for f in fs]
    if own:
        pal = MA.palette_for(np.concatenate([f[f[..., 3] > 127][:, :3] for f in own]))
        P.array("XPAL", [0] + [MA.c565(c) for c in pal], "uint16_t", expose=False); own_ix = MA.Indexer(pal)
    if any(c.get("colours", "own") == "cat" for c, _ in loaded.values()):
        cat_ix = MA.Indexer(cat_palette())
        cstand = np.array(Image.open(os.path.join(MA.CAT, "Idle/rotations/east.png")).convert("RGBA"))
        cfoot = int(np.where((cstand[..., 3] > 127).any(axis=1))[0].max()) + 1; cbase_w, cbase_h = cstand.shape[1], cstand.shape[0]
    if any(c.get("colours", "own") == "elf" for c, _ in loaded.values()):
        epal, elut, eeye, egreen = elf_numbering(); _eix = MA.elf_indexer()
        elf_ix = lambda f: MA.renumber(_eix(f), elut, eeye, egreen)
        stand = np.array(Image.open(os.path.join(ROOT, "art/hd/elf/Idle/rotations/south.png")).convert("RGBA"))
        foot = int(np.where((stand[..., 3] > 127).any(axis=1))[0].max()) + 1; base_w, base_h = stand.shape[1], stand.shape[0]
    recs = []
    for cn in clipnames:
        c, fs = loaded[cn]; kind = c.get("colours", "own")
        if kind not in ("own", "elf", "cat"): fail(f"clip {cn}: colours must be own, elf or cat")
        if not re.fullmatch(r"[A-Z0-9_]{1,14}", cn): fail(f"clip {cn}: capitals, digits and _ only, at most 14")
        if cn in CLIPS: fail(f"clip {cn}: the house already has a clip of that name")
        I = [(own_ix if kind == "own" else elf_ix if kind == "elf" else cat_ix)(f) for f in fs]; U = np.zeros(I[0].shape, bool)
        for x in I:
            if x.shape != I[0].shape: fail(f"clip {cn}: all its pictures must be the same size")
            U |= x > 0
        ys, xs = np.where(U); y0, y1, x0, x1 = ys.min(), ys.max() + 1, xs.min(), xs.max() + 1
        if (x1 - x0) * (y1 - y0) > 160 * 160 // 2: fail(f"clip {cn}: pictures too big after cropping ({x1 - x0} x {y1 - y0})")
        if kind == "elf":                                               # on the elf's canvas: his feet are the anchor
            ox, oy = (fs[0].shape[1] - base_w) // 2, (fs[0].shape[0] - base_h) // 2; ax, ay = base_w // 2 + ox - x0, foot + oy - y0
        elif kind == "cat":                                             # on the cat's canvas: its feet
            ox, oy = (fs[0].shape[1] - cbase_w) // 2, (fs[0].shape[0] - cbase_h) // 2; ax, ay = cbase_w // 2 + ox - x0, cfoot + oy - y0
        else: ax, ay = (x1 - x0) // 2, y1 - y0                           # things: bottom middle
        crops = [x[y0:y1, x0:x1].tobytes() for x in I]; loop = int(c.get("loop", 0)); loop = loop if loop < len(fs) else 0; fr = []; size = 0
        for i, cr in enumerate(crops):
            key = i == 0 or i == loop; data = MA.deflate(cr, None if key else crops[i - 1]); size += len(data)
            sub = I[i][y0:y1, x0:x1] > 0
            if not sub.any(): sub[0, 0] = True                           # an empty picture: keep a 1-pixel box
            sy_, sx_ = np.where(sub.any(axis=1))[0], np.where(sub.any(axis=0))[0]
            di = P.array(f"S_{cn}_{i}", data, expose=False)
            fr.append((x1 - x0, y1 - y0, ax, ay, di, len(data), 0 if key else 1, int(sx_.min()), int(sy_.min()), int(sx_.max() - sx_.min() + 1), int(sy_.max() - sy_.min() + 1)))
        P.add(f"F_{cn}", 2, 20, b"".join(struct.pack("<HHhhHHBBBBB3x", *r) for r in fr))
        recs.append((len(P.ents) - 1, len(fs), int(c.get("fps", 8)), loop, {"own": 2, "elf": 0, "cat": 1}[kind]))
        stats.append(f"  clip {cn}: {len(fs)} pictures, {x1 - x0} x {y1 - y0}, {size} bytes")
    if recs: P.add("XCLIPS", 3, 8, b"".join(struct.pack("<HBBBB2x", *r) for r in recs))

    # ---- the season, and porthole faces
    if "dates" in cfg:
        (m0, d0), (m1, d1) = ((int(x) for x in d.split("-")) for d in cfg["dates"]); P.add("XDATES", 1, 1, bytes([m0, d0, m1, d1]))
    frecs = []
    for i, f in enumerate(cfg.get("faces", [])):
        im = Image.open(os.path.join(src, f)).convert("RGB")
        if im.size != (160, 160): fail(f"face {f}: must be 160 x 160")
        r, n = MA.face_record(P, f"XFACE_{i}", im); frecs.append(struct.pack("<HHHH", *r)); stats.append(f"  face {f}: {n} bytes")
    if frecs: P.add("XFACES", 4, 8, b"".join(frecs))

    # ---- replaced entries of pack 0
    for en, f in cfg.get("replace", {}).items():
        data = open(os.path.join(src, f), "rb").read(); P.add(en, 1, 2 if en.endswith("PAL") or en.endswith("BASE") else 1, data)

    # ---- activities and their scripts
    def clip_no(v, where):
        if v in clipnames: return 128 + clipnames.index(v)
        if v in CLIPS: return CLIPS[v]
        if ("CLIP_" + str(v)) in CLIPS: return CLIPS["CLIP_" + v]
        fail(f"{where}: unknown clip {v}")
    acts = []
    for k, a in enumerate(cfg.get("activities", [])):
        where = f"activity {a.get('name', k)}"; steps = []
        for st in a["script"]:
            op = st[0]
            if op not in OPS or op == "OP_N": fail(f"{where}: unknown step {op}")
            args = list(st[1:])
            for i in TENTHS.get(op, []):
                if i < len(args): args[i] = round(float(args[i]) * 10)
            if op in ("CLIP", "ONCE"): args[0] = clip_no(args[0], where)
            elif op == "FACE": args[0] = FACES["F_" + args[0]] if isinstance(args[0], str) else args[0]
            elif op in ("SHOT", "CUT", "PAN", "PINSHOT"): args[0] = ZOOMS.get(args[0], args[0]) if isinstance(args[0], str) else args[0]
            elif op == "SET": args[0] = FLAGS["FL_" + args[0]] if isinstance(args[0], str) else args[0]; args[1] = int(bool(args[1]))
            elif op == "THING":
                slot, clip, x, y = args[:4]; layer = args[4] if len(args) > 4 else "behind"; west = "west" in args[5:]
                if layer not in LAYERS: fail(f"{where}: THING layer must be behind, front or window")
                args = [slot + 16 * LAYERS[layer] + (128 if west else 0), clip_no(clip, where), x, y]
            elif op == "THINGCLIP": args = [args[0], clip_no(args[1], where), int("west" in args[2:]), int("once" in args[2:])]
            elif op == "SIGN":
                slot, text, x, y = args[:4]; style = args[4] if len(args) > 4 else "banner"
                if style not in ("banner", "plain"): fail(f"{where}: SIGN style must be banner or plain")
                if not (0 < len(text) <= 40) or any(not (32 <= ord(ch) <= 126) for ch in text): fail(f"{where}: SIGN words: 1 to 40 plain letters")
                ti = P.add(f"TX_{k}_{len(steps)}", 1, 1, text.encode()); args = [slot + (16 if style == "plain" else 0), x, y, ti]
            elif op == "CATDO": args = [clip_no(args[0], where), args[1], args[2] if len(args) > 2 else -1]
            if any(not isinstance(v, int) for v in args): fail(f"{where}: step {st}: arguments must be numbers or known names")
            args = (args + [0, 0, 0, 0])[:4]
            if any(v < -32768 or v > 32767 for v in args): fail(f"{where}: step {st}: number out of range")
            steps.append(struct.pack("<Bxhhhh", OPS[op], *args))
        if not a["script"] or a["script"][-1][0] != "END": steps.append(struct.pack("<Bxhhhh", OPS["END"], 0, 0, 0, 0))
        P.add(f"SC_{k}", 6, 10, b"".join(steps)); si = len(P.ents) - 1
        d = a.get("dates"); h = a.get("hours", [0, 24]); rp = a.get("replaces")
        m0, d0 = (int(x) for x in d[0].split("-")) if d else (0, 0); m1, d1 = (int(x) for x in d[1].split("-")) if d else (0, 0)
        nm = a["name"].encode()
        if len(nm) > 23: fail(f"{where}: name too long (23 at most)")
        if rp is not None and rp not in ACTS: fail(f"{where}: replaces unknown activity {rp}")
        acts.append(struct.pack("<HBBBBBBBBBx24s", si, int(a.get("weight", 0)), ACTS[rp] if rp else 255, m0, d0, m1, d1, int(h[0]), int(h[1]),
                                1 if a.get("once_a_day") else 0, nm))
        stats.append(f"  activity {a['name']}: {len(steps)} steps, dates {d or 'any'}, hours {h}")
    if acts: P.add("XACTS", 5, 36, b"".join(acts))

    out = os.path.join(outdir, name + ".bin"); size = P.write(out, name)
    print(f"{out}: {size} bytes ({size / 1024:.0f} kB), {len(P.ents)} entries"); print("\n".join(stats))
    if size > LIMIT_SMALL: print(f"WARNING: bigger than the {LIMIT_SMALL // 1024} kB the small door has room for")

if __name__ == "__main__": main()
