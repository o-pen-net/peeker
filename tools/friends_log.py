#!/usr/bin/env python3
"""Measure the radio link between two elf doors from a computer on the same Wi-Fi (README, "Friends nearby").

Every few seconds it reads /friends and /info on each door (plain GETs) and appends one JSON line per door to
<out>/log.jsonl. With --phases it also switches the doors' radio settings between phases through /cmd (the update
password from secrets/ota_token) and /friends?on=, and writes <out>/summary.txt at the end: reception per direction
(hellos received / sent, from the sequence numbers), signal, temperature and memory per phase.

  tools/friends_log.py --doors 192.168.1.50 192.168.1.51 [--iface wlan0] --out radio-log \\
      --phases "nwin=20,burst=auto:600" "nwin=10:600" "nwin=20,burst=1:600" "off:1800" "nwin=20,burst=auto:1800" "nwin=255:1800"
A phase is "settings:seconds"; settings are nwin=N, burst=auto|0|1, or off (radio switched off on both doors).
Without --phases it only logs, until stopped. --iface sends through that network interface (only needed if the doors
are reachable through one interface only).
"""
import argparse, json, os, subprocess, sys, time

def get(host, path, iface, timeout=8):
    cmd = ["curl", "-s", "--max-time", str(timeout)] + (["--interface", iface] if iface else []) + [f"http://{host}{path}"]
    try:
        out = subprocess.run(cmd, capture_output=True, text=True, timeout=timeout + 2).stdout
        return json.loads(out) if out.strip().startswith("{") else None
    except Exception:
        return None

def apply(hosts, iface, token, settings):
    for h in hosts:
        if settings == "off":
            get(h, "/friends?on=0", iface); continue
        get(h, "/friends?on=1", iface)
        q = "&".join(s for s in settings.split(",") if s)
        if q:
            cmd = ["curl", "-s", "--max-time", "8"] + (["--interface", iface] if iface else []) + [f"http://{h}/cmd?token={token}&{q}"]
            subprocess.run(cmd, capture_output=True, timeout=10)

def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--doors", nargs="+", required=True); ap.add_argument("--iface", default="")
    ap.add_argument("--out", required=True); ap.add_argument("--every", type=float, default=15)
    ap.add_argument("--phases", nargs="*", default=[])
    a = ap.parse_args()
    os.makedirs(a.out, exist_ok=True)
    root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    token = open(os.path.join(root, "secrets", "ota_token")).read().strip() if a.phases else ""
    log = open(os.path.join(a.out, "log.jsonl"), "a")
    phases = [(p.rsplit(":", 1)[0], float(p.rsplit(":", 1)[1])) for p in a.phases] or [("", 1e12)]
    for name, secs in phases:
        if name: apply(a.doors, a.iface, token, name); time.sleep(3)
        t_end = time.time() + secs
        while time.time() < t_end:
            t0 = time.time()
            for h in a.doors:
                fr, info = get(h, "/friends", a.iface), get(h, "/info", a.iface)
                if isinstance(fr, dict): fr.pop("ap", None)      # the access point's address is left out on purpose (it can be looked up)
                log.write(json.dumps({"t": round(t0, 1), "phase": name, "door": h, "friends": fr,
                                      "info": {k: info.get(k) for k in ("version", "temp_c", "heap", "min_heap", "heap_big", "fps", "rssi", "ch", "act", "view")} if info else None}) + "\n")
            log.flush()
            time.sleep(max(0, a.every - (time.time() - t0)))
    if a.phases:
        summarize(os.path.join(a.out, "log.jsonl"), os.path.join(a.out, "summary.txt"))

def summarize(path, out):
    rows = [json.loads(l) for l in open(path)]
    lines = []
    runs = []                                                     # phases in order (a name can come back later)
    for r in rows:
        if not runs or runs[-1][0] != r["phase"]: runs.append((r["phase"], []))
        runs[-1][1].append(r)
    for ph, rs in runs:
        lines.append(f"== {ph}  ({len(rs)} samples)")
        for door in dict.fromkeys(r["door"] for r in rs):
            d = [r for r in rs if r["door"] == door and r["friends"]]
            if len(d) < 2: continue
            a, b = d[1], d[-1]          # the first after the switch-over, the last
            temps = [r["info"]["temp_c"] for r in d if r["info"]]; heaps = [r["info"]["min_heap"] for r in d if r["info"]]
            s = lambda r, k: r["friends"]["stats"][k]
            wake_rate = (s(b, "wake") - s(a, "wake")) / max(1e-3, (b["friends"]["up_ms"] - a["friends"]["up_ms"]) / 1000)
            line = f"  {door}: temp {min(temps):.1f}-{max(temps):.1f} (last {temps[-1]:.1f}) C, min_heap {min(heaps)}, wake {wake_rate:.1f}/s, tx {s(b,'tx')-s(a,'tx')}, tx_err {s(b,'tx_err')-s(a,'tx_err')}, drop {s(b,'drop')-s(a,'drop')}"
            key = "heard" if "heard" in b["friends"] else "friends"       # older firmware said "heard", current says "friends"
            for p in b["friends"].get(key, []):
                q = next((x for x in a["friends"].get(key, []) if x["id"] == p["id"]), None)
                if not q: continue
                got, lost = p["got"] - q["got"], p["lost"] - q["lost"]
                pct = 100 * got / max(1, got + lost)
                sig = f"rssi med {p['rssi_med']} ({p['rssi_min']}..{p['rssi_max']})" if "rssi_med" in p else f"gain med {p['med']} p75 {p['p75']} pair {p['pair']} state {p['state']}"
                line += f"\n     hears {p['name'] or p['id']}: {got}/{got + lost} = {pct:.1f}%  {sig}  same_ap {p['same_ap']}"
            lines.append(line)
    open(out, "w").write("\n".join(lines) + "\n"); print("\n".join(lines))

def calibrate(hosts, iface, out, every=3.0):
    """Calibration: every radio sample both doors hear, as trace lines 't_ms from to rssi txq flags' (doors A, B in id order),
    for 'radiotest replay'. Marks ('# at 50') are added with --mark while it runs."""
    since = {h: 0 for h in hosts}; letter = {}; t0 = time.time()
    tr = open(out, "a")
    while True:
        for h in hosts:
            t_ask = time.time(); fr = get(h, f"/friends?raw=1&since={since[h]}", iface)
            if not fr or "raw" not in fr: continue
            if fr["id"] not in letter: letter[fr["id"]] = None
            since[h] = fr["raw"]["next"]
            for t, pid, rssi, txq, seq, flags, ch in fr["raw"]["s"]:
                ids = sorted(set(letter) | {pid}); L = {i: "AB"[k] if k < 2 else "?" for k, i in enumerate(ids)}
                at = int((t_ask - t0) * 1000) - (fr["up_ms"] - t)          # the receiver's clock, put on ours
                tr.write(f"{at} {L[pid]} {L[fr['id']]} {rssi} {txq} {flags} {seq}\n")
            tr.flush()
        time.sleep(every)

if __name__ == "__main__":
    if len(sys.argv) >= 4 and sys.argv[1] == "--mark":                  # --mark <trace> <words>: a segment starts
        open(sys.argv[2], "a").write("# " + " ".join(sys.argv[3:]) + "\n"); sys.exit(0)
    if len(sys.argv) >= 3 and sys.argv[1] == "--cal":                    # --cal <trace> <iface> <door> <door>
        calibrate(sys.argv[4:], sys.argv[3], sys.argv[2]); sys.exit(0)
    if len(sys.argv) == 3 and sys.argv[1] == "--summary": summarize(sys.argv[2], sys.argv[2].replace("log.jsonl", "summary.txt"))
    else: main()
