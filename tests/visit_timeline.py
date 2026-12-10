#!/usr/bin/env python3
"""Checks a visit's timing against docs/VISITS.md section 3, from the simulator's log (PEEKER_VISIT, stderr).

  PEEKER_VISIT=leave@2,return@40 sim 62 30 ... raw 2> log > /dev/null;  tests/visit_timeline.py log 30 name [end]

Prints "<name> ok", or "<name> FAILS: ..." with each time that is off by more than a frame. fps: the run's frame rate
(times in the log are the frame times the changes happened at).

In every run it fails if: a door had to cut the camera to the door spot (it should be there already); an order was
refused; the outside picture was unpacked more than once per door; a friend called home was not released within 3.5 s;
a guest's memory was still held when no visit was on; the trip was over while he was still on a visit walk; two playing
ball, one kicked at a ball lying behind him; the run does not end with him back in his normal day.
His own trip (leave ... return): each phase on time, and he sets off for the glass only after standing at the round
window for a second. Hosting (host ...): his door on time for his friend's, the guest up 0.4 s after its shut, the
release and the door after the see-off as announced, READY within 20 s of OK.
"end": only the checks for every run (for visits called off part way, where the phases above do not all happen)."""
import re, sys

COME, DOWN, DOOR, UP, INWALK, GUEST_LAG, WINDOW_BEAT = 2400, 800, 6820, 600, 2200, 400, 1000

def host(first, near, bad, slack):
    """the host's side (show.h H_...)"""
    t, txt = first(r"^friend out, host door at")
    if t is None: bad.append("the friend's door never went out"); return
    d = int(txt.split()[-1])
    # the walk out starts on a frame, and its two parts each end on a frame: up to three frames late in all
    door, _ = first(r"trip 11 elf 6 view 2", t)
    if door is None or not (d - slack <= door <= d + 3 * slack): bad.append(f"host door opens: {door} ms, wanted {d} (up to 3 frames late)")
    shut, txt = first(r"^host door shut", t); near("host door shut", int(txt.split()[-1]) if txt else None, (door or 0) + DOOR)
    up, _ = first(r"trip 1[37] elf 7 ", t); near("host comes up", up, int(txt.split()[-1]) if txt else 0)
    g, txt2 = first(r"^guest up", t)
    if g is not None: near("guest comes up", int(txt2.split()[-1]), (up or 0) + GUEST_LAG)
    r, txt3 = first(r"^released, door shut at", t)
    if r is not None and int(txt3.split()[-1]) - r > DOOR // 2:          # (a guest who never came up is released without a door)
        at = int(txt3.split()[-1]); d2, _ = first(r"trip 1[69] elf . view 2", r - 1000)
        near("see-off door shut as announced", (d2 or 0) + DOOR, at)
    so, _ = first(r"^see off$")
    if so is not None and first(r"^released", so)[0] is None and first(r"^dropped", so)[0] is None: bad.append("seen off, but never released")

def own(first, near, bad, slack):
    """his own trip (show.h T_...)"""
    go, _ = first(r"^go$")
    if go is None: bad.append("no go"); return
    walk, _ = first(r"trip 2 elf 4 ", go)                     # the go waits until he has stood at the window a moment
    if walk is None: bad.append("never set off"); return
    win, _ = first(r"^at the window")
    if win is None or win > walk: bad.append("set off before he was at the round window")
    elif walk - win < WINDOW_BEAT - slack: bad.append(f"set off {walk - win} ms after reaching the window (wanted {WINDOW_BEAT})")
    go = walk
    # each phase is measured from where the one before it actually ended (a phase ends on the first frame its time is up)
    down, _ = first(r"trip 2 elf 5 ", go); near("down", down, go + COME)
    out, _ = first(r"trip 3 elf 6 view 2", go); near("door opens", out, (down or 0) + DOWN)
    c, txt = first(r"^commit, door shut at", go)
    shut = int(txt.split()[-1]) if txt else None
    if out is not None: near("planned shut", shut, out + DOOR)
    t, txt = first(r"^seen off, door at", go)
    early = t is not None and shut is not None and t < shut       # seen off before his own door had shut: no empty house
    if not early: away, _ = first(r"trip 4 elf 6 view 0", go); near("door shut", away, (out or 0) + DOOR)
    if t is not None:
        at = int(txt.split()[-1])
        if early and at < shut + 1000: at = shut + 1000         # (never sooner than a second after that shut)
        din, _ = first(r"trip 6 elf 6 view 2", t); near("door opens to come in", din, at)
        home, txt = first(r"^home", t); home_at = int(txt.split()[-1]) if txt else None
        near("home (door shut)", home_at, (din or 0) + DOOR)
        walk, _ = first(r"trip 7 elf 8 ", t); near("walks in", walk, (home_at or 0) + UP)
        done, _ = first(r"trip 0 elf 0 ", t); near("in the room", done, (walk or 0) + INWALK)

def main():
    path, fps, name = sys.argv[1], int(sys.argv[2]), sys.argv[3]
    only_end = len(sys.argv) > 4 and sys.argv[4] == "end"
    slack = 1000 // fps + 2
    lines = [l for l in open(path).read().split("\n") if l.startswith("visit:")]
    def first(pat, after=0):
        for l in lines:
            m = re.match(r"visit: (\d+) ms: (.*)", l)
            if m and int(m.group(1)) >= after and re.search(pat, m.group(2)):
                return int(m.group(1)), m.group(2)
        return None, None
    bad = []
    def near(what, got, want):
        if got is None: bad.append(f"{what}: never")
        elif abs(got - want) > slack: bad.append(f"{what}: {got} ms, wanted {want}")
    hosting = first(r"^hosts a friend")[0] is not None
    if not only_end: (host if hosting else own)(first, near, bad, slack)
    # every run
    if first(r"^door cut")[0] is not None: bad.append("a door had to cut the camera to the door spot")
    if first(r"refused")[0] is not None: bad.append("an order was refused")
    _, txt = first(r"^outside picture unpacked")
    if txt and int(txt.split()[3]) > int(txt.split()[6]): bad.append(txt)
    ok, _ = first(r"^hosts a friend"); ready, _ = first(r"^ready")
    if ok is not None and ready is not None and ready - ok > 20000 - 2 * slack: bad.append(f"READY {ready - ok} ms after OK (the host's PARK_MAX is 20 s)")
    if ok is not None and ready is None and not only_end: bad.append("never READY")
    c, _ = first(r"^called home$")                                   # urgent: he is gone within RELEASE_MAX (S4)
    if c is not None:
        rel, _ = first(r"^released", c)
        if rel is None and first(r"^dropped", c)[0] is None: bad.append(f"called home at {c}: never released")
        elif rel is not None and rel - c > 3500: bad.append(f"called home at {c}: released {rel - c} ms later (at most 3500)")
    if first(r"^guest memory kept")[0] is not None: bad.append("the guest's memory was kept after the visit was over")
    t, txt = first(r"^trip 0 elf [4-8] ")
    if t is not None: bad.append(f"the trip was over while he was still on a visit walk or away: {t} ms: {txt}")
    _, txt = first(r"^kicks at a ball behind him")
    if txt and int(txt.split()[6].rstrip(",")) > 0: bad.append(txt)
    last = [l for l in lines if re.match(r"visit: \d+ ms: trip ", l)]
    if not last: bad.append("no trip in the log")
    elif not re.search(r": trip 0 elf [0-3] ", last[-1]) or " guest " in last[-1]: bad.append("the run does not end in his normal day: " + last[-1][7:])
    print(f"{name} " + ("ok" if not bad else "FAILS: " + "; ".join(bad)))

main()
