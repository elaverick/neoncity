"""The explorable interiors' gate (roadmap EI8): one tower end to end, against docs/Neoncity-Explorable-Interiors-Roadmap.md's "Initial milestone" and
stage 9, with the budgets of docs/explorable-interiors-target.md.

    trip    in from the street by the lobby's doors, by lift to FLOOR (changing lifts on the way if it is over where they are changed), on to another, to FLOOR again, back and out (NeonCity --lift), in RUNS processes
            of its own each: it gets everywhere, no ride stalls, and the floor is the same to the bit within a run and from one to the next; the rides'
            times, the main thread's share, what a walker costs, and the most memory the game held
    sides   the impostor and the floor itself (NEONCITY_OFFICE_OPEN=1) from before every face and off every corner: whether the upright edges of what is behind
            the glass fall in the same places, and how much worse they do slid sideways (--keep: the pictures there from before)
    costs   the frame at the worst views (--cams adds to them), by night and at noon, RUNS runs of each: the GPU passes grouped as the budgets are

    python tools/interior_gate.py [--at X Z FLOOR] [--parts trip,sides,costs] [--runs N] [--keep] [--cam NAME=x,z,yaw,pitch,y]... [--out DIR]

Run from the repository's root, nothing else on the GPU. Writes every log and picture and report.txt into --out (build/interior/gate); fails if a part does.
The light has its own check (tools/interior_light.py), the bakes and the tiles theirs (ctest interior_match, interior_catalogue, office_parts, office_tiles).
"""
import argparse
import os
import re
import statistics
import subprocess
import sys
import threading
import time

import numpy as np
from PIL import Image

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
BUILD = os.path.join(ROOT, "build")
LIGHTS = {"night": ["--utc", "2026-12-24T02:50", "--rain", "0.8"], "noon": ["--utc", "2026-12-23T20:00", "--rain", "0"]}
CAMS = {  # floor 49 of the target tower: out by a corner; at a window, looking down; from deep in the floor; before the lifts; over the desks
    "corner": "830.28,733.40,124.8,-6,172.02",
    "down": "834.3,734.2,100,-28,171.9",
    "deep": "822.0,733.4,124.8,-6,172.0",
    "lifts": "827.2,724.0,12.3,0,172.0",
    "desks": "830.28,733.40,250,-6,172.02",
}
GROUPS = {  # the target doc's budgets (ms): the passes each counts
    "city": (6.0, ["city"]),
    "floor": (2.5, ["kit", "glass"]),
    "probes": (0.5, ["probes"]),
    "rays": (0.5, ["shadow rays"]),
    "cube": (1.5, ["outside"]),
}
TOTAL = 13.5
out = None
report = []


def say(s=""):
    print(s, flush=True)
    report.append(s)


def game(args, name, env=None, memory=False):
    """Runs the game to its end, its output to NAME.log and its --shot to NAME.png; returns the log (and the most GPU and main memory it held, MB)."""
    log, bmp = os.path.join(out, name + ".log"), os.path.join(out, name + ".bmp")
    held = [0.0, 0.0]
    with open(log, "w") as f:   # never pipe the game's output (it blocks on a full pipe)
        p = subprocess.Popen([os.path.join(BUILD, "NeonCity.exe"), *args, "--shot", bmp], cwd=BUILD, stdout=f, stderr=subprocess.STDOUT,
                             env={**os.environ, **(env or {})})

        def watch():
            q = (f"$g=(Get-Counter '\\GPU Process Memory(pid_{p.pid}_*)\\Dedicated Usage' -ErrorAction SilentlyContinue).CounterSamples | "
                 f"Measure-Object CookedValue -Sum; $m=(Get-Process -Id {p.pid} -ErrorAction SilentlyContinue).PeakWorkingSet64; \"$($g.Sum) $m\"")
            while p.poll() is None:
                r = subprocess.run(["powershell", "-NoProfile", "-Command", q], capture_output=True, text=True).stdout.split()
                for i, v in enumerate(r[:2]):
                    held[i] = max(held[i], float(v) / 1048576.0)
                time.sleep(3)
        w = threading.Thread(target=watch) if memory else None
        if w:
            w.start()
        p.wait()
        if w:
            w.join()
    if os.path.exists(bmp):
        Image.open(bmp).convert("RGB").save(bmp[:-4] + ".png")
        os.remove(bmp)
    text = open(log, errors="replace").read()
    return (text, held) if memory else text


def gpu(text):
    """The log's GPU passes (ms), their sum as "total"."""
    p = {}
    for line in text.splitlines():
        if line.startswith("GPU (last 64 frames)"):
            body, total = line.split(")", 1)[1].rsplit("=", 1)
            p = {n.strip(): float(ms) for n, ms in re.findall(r"\s*([a-z ]+?) (\d+\.\d+)", body)}
            p["total"] = float(total.split()[0])
    return p


def trip(at, runs):
    ok, hashes = True, []
    for i in range(runs):
        text, held = game(["--time", "30", *LIGHTS["night"], "--lift", *at], f"trip{i}", memory=True)
        lines = [s for s in text.splitlines() if s.startswith(("lift", "walker"))]
        whole = "lift: all right" in text and "lift script: in from the street" in text and "lift script: out on the pavement again" in text
        h = re.findall(r"again: ([0-9a-f]{8}), the same", text)
        hashes += h or ["none"]
        changes = text.count("out where lifts are changed")   # a ride more each time, there and back
        rides = [tuple(map(float, r)) for r in re.findall(r"in ([\d.]+) s: ready, .*?the longest frame ([\d.]+) ms, at most ([\d.]+) ms of one", text)]
        ready = [float(x) for s in re.findall(r"s: ready, (.*?); the longest", text) for x in re.findall(r"after ([\d.]+) s", s)]
        ok = ok and whole and bool(h) and "STALLED" not in text and "NOT" not in text and len(rides) == 4 + changes
        say(f"trip {i}: {'there and back' if whole else 'FAILED'}, floor {at[2]} is {h[0] if h else '?'}; the most memory held: {held[0]:.0f} MB on the GPU, {held[1]:.0f} MB of main")
        if rides:
            if changes:
                say(f"  {len(rides)} rides, the lifts changed {changes} times")
            say(f"  rides {min(r[0] for r in rides):.1f}-{max(r[0] for r in rides):.1f} s (at least 4), all ready within {max(ready):.2f} s (3), the main thread's share "
                f"at most {max(r[2] for r in rides):.2f} ms a frame (1), the longest frame {max(r[1] for r in rides):.1f} ms")
            ok = ok and min(r[0] for r in rides) >= 4 and max(ready) <= 3 and max(r[2] for r in rides) <= 1
        for s in lines:
            say("  " + s)
    same = len(set(hashes)) == 1 and hashes[0] != "none"
    say(f"trip: the floor is {'the same' if same else 'NOT the same'} in {runs} processes")
    return ok and same


def edges(path):
    """How strongly each pixel is an upright edge (a level one looks the same slid sideways), each picture's own brightness out of it."""
    v = np.asarray(Image.open(path).convert("L"), float)
    v = np.log(v + 8.0)
    e = np.zeros_like(v)
    e[:, 1:-1] = np.abs(v[:, 2:] - v[:, :-2])
    for ax in (0, 1):   # a texel of the bakes is 3-4 pixels here
        e = sum(np.roll(e, k, ax) for k in range(-2, 3)) / 5.0
    return e


def seen_in(a, b):
    """The pixels of what is behind the glass: where the two pictures differ, clear of the facade round it, which is the same in both."""
    p, q = (np.asarray(Image.open(x).convert("RGB"), int) for x in (a, b))
    m = np.abs(p - q).max(axis=2) > 2
    for ax in (0, 1):   # a pane is mostly that; a stray pixel of the facade isn't
        m = sum(np.roll(m.astype(float), k, ax) for k in range(-6, 7)) / 13.0 > 0.8
    return m


def alike(a, b, m, box, slide=0):
    x0, y0, x1, y1 = box
    k = (m & np.roll(m, slide, 1))[y0:y1, x0:x1]
    p, q = a[y0:y1, x0:x1][k], np.roll(b, slide, 1)[y0:y1, x0:x1][k]
    if p.size < 5000:
        return 0.0
    p, q = p - p.mean(), q - q.mean()
    return float((p * q).sum() / max(np.sqrt((p * p).sum() * (q * q).sum()), 1e-9))


def sides(at, keep):
    r = subprocess.run([os.path.join(BUILD, "city_test.exe"), "--tower", at[0], at[1], "views", at[2]], cwd=BUILD, capture_output=True, text=True)
    found = [re.match(r"view ((?:out|face)_\S+) --cam (.*)", s) for s in r.stdout.splitlines()]
    say("side: how alike the impostor's edges and the floor's are in place, and slid 60 pixels (about 1 m) either way; the best slide")
    ok, n = True, 0
    for m in filter(None, found):
        name, cam = m.group(1), m.group(2).split()[:5]
        args = ["--time", "30", *LIGHTS["night"][:2], "--rain", "0", "--fov", "26", "--cam", *cam]
        env = {"NEONCITY_OFFICE_STATE": "0", "NEONCITY_LENS": "0"}
        have = [os.path.exists(os.path.join(out, name + s + ".png")) for s in ("_impostor", "_floor")]
        if not (keep and have[0]):
            game(args, name + "_impostor", env)
        if not (keep and have[1]):
            game([*args, "--interior", *at], name + "_floor", {**env, "NEONCITY_OFFICE_OPEN": "1"})
        text = open(os.path.join(out, name + "_floor.log"), errors="replace").read()
        if f" floor {at[2]}, " not in text:
            say(f"  {name}: the floor wasn't built")
            ok = False
            continue
        a, b = (edges(os.path.join(out, name + s + ".png")) for s in ("_impostor", "_floor"))
        m_ = seen_in(*(os.path.join(out, name + s + ".png") for s in ("_impostor", "_floor")))
        h, w = a.shape
        # the floor's band: the eye is 1.7 m over its slab, the floor about 3 m high, 30 m off
        px = h / 2 / np.tan(np.radians(13)) / 31.0
        box = (int(w * 0.5 - 7 * px), int(h * 0.5 - 1.0 * px), int(w * 0.5 + 7 * px), int(h * 0.5 + 1.5 * px))
        box = (max(box[0], 80), max(box[1], 0), min(box[2], w - 80), min(box[3], h))
        here = alike(a, b, m_, box)
        off = max(alike(a, b, m_, box, 60), alike(a, b, m_, box, -60))
        best = max(range(-60, 61, 2), key=lambda k: alike(a, b, m_, box, k))
        good = here > off and abs(best) <= 8
        ok, n = ok and good, n + 1
        say(f"  {name}: {here:.2f}, slid {off:.2f}, best at {best} px{'' if good else '  <-- look'}")
    return ok and n > 0


def costs(at, cams, runs):
    ok = True
    say(f"GPU ms, medians of {runs}: " + ", ".join(f"{k} {v[0] or '-'}" for k, v in GROUPS.items()) + f", the frame {TOTAL}")
    for light, when in LIGHTS.items():
        for name, cam in cams.items():
            rows = []
            for i in range(runs):
                text = game(["--time", "30", *when, "--interior", *at, "--cam", *cam.split(",")], f"cost_{light}_{name}{i}")
                p = gpu(text)
                if p:
                    rows.append({**{k: sum(p.get(x, 0.0) for x in v[1]) for k, v in GROUPS.items()}, "total": p["total"]})
                    rows[-1]["reach"] = (re.findall(r"reach (\d+) m", text) or ["?"])[-1]
            if not rows:
                say(f"  {light} {name}: no times")
                ok = False
                continue
            med = {k: statistics.median(r[k] for r in rows) for k in (*GROUPS, "total")}
            over = [k for k, v in GROUPS.items() if v[0] and med[k] > v[0]] + (["the frame"] if med["total"] > TOTAL else [])
            ok = ok and med["total"] <= TOTAL
            say(f"  {light} {name}: " + ", ".join(f"{k} {med[k]:.2f}" for k in GROUPS) + f", the frame {med['total']:.2f} "
                f"({min(r['total'] for r in rows):.2f}-{max(r['total'] for r in rows):.2f}; reach {'/'.join(r['reach'] for r in rows)} m)"
                + (f"  OVER: {', '.join(over)}" if over else ""))
    return ok


def main():
    global out
    a = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    a.add_argument("--at", nargs=3, default=["826.4", "727.7", "49"], metavar=("X", "Z", "FLOOR"))
    a.add_argument("--parts", default="trip,sides,costs")
    a.add_argument("--runs", type=int, default=2)
    a.add_argument("--cam", action="append", default=[], metavar="NAME=x,z,yaw,pitch,y")
    a.add_argument("--keep", action="store_true", help="sides: from the pictures already in --out")
    a.add_argument("--out", default=os.path.join(BUILD, "interior", "gate"))
    o = a.parse_args()
    out = os.path.abspath(o.out)
    os.makedirs(out, exist_ok=True)
    cams = dict(c.split("=", 1) for c in o.cam) or CAMS
    done = {}
    for part in o.parts.split(","):
        done[part] = {"trip": lambda: trip(o.at, o.runs), "sides": lambda: sides(o.at, o.keep), "costs": lambda: costs(o.at, cams, o.runs)}[part]()
    say("gate: " + ", ".join(f"{k} {'ok' if v else 'FAILED'}" for k, v in done.items()))
    with open(os.path.join(out, "report.txt"), "a", encoding="utf-8") as f:
        f.write("\n".join(report) + "\n\n")
    return 0 if all(done.values()) else 1


if __name__ == "__main__":
    sys.exit(main())
