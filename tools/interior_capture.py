"""Capture an office tower's floors for the explorable interiors (roadmap EI0 in ~/.claude/plans/explorable-interiors.md).

Runs `city_test --tower X Z views [FLOOR...]` for its views (in_: from inside each convex corner of each floor, the worst
view out; out_ and face_: the first floor from 30 m off each corner and each face, the "before" of EI1c), then takes each
with NeonCity.exe --shot, at noon and in night rain. The shots land in build/interior/<label>/<light>_<view>.png with
each shot's log beside it, and times.csv sums each shot's GPU passes (the log's 64-frame average).

    python tools/interior_capture.py X Z [FLOOR...] [--label L] [--only noon|night] [--views PREFIX,..] [--impostors S]

Run from the repository's root; NeonCity.exe runs from build/ (its assets sit there).
"""
import csv
import os
import re
import subprocess
import sys

from PIL import Image

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
BUILD = os.path.join(ROOT, "build")
LIGHTS = {
    "noon": ["--utc", "2026-12-23T20:00", "--rain", "0"],
    "night": ["--utc", "2026-12-24T02:50", "--rain", "0.8"],
}


def views(x, z, floors):
    args = [os.path.join(BUILD, "city_test.exe"), "--tower", x, z, "views", *floors]
    out = subprocess.run(args, cwd=BUILD, capture_output=True, text=True)
    found = {}
    for line in out.stdout.splitlines():
        if line.startswith("tower ") or line.startswith("floor ") or line.startswith("FAIL"):
            print(line)
        if line.startswith("view ") and "--cam" in line:
            name, cam = line[5:].split(" --cam ")
            found[name] = cam.split()[:5]
    return found


def gpu(log):
    """The log's GPU passes (ms) and their sum."""
    passes = {}
    with open(log, errors="replace") as f:
        for line in f:
            if line.startswith("GPU (last 64 frames)"):
                body = line.split(")", 1)[1]
                total = body.rsplit("=", 1)
                for name, ms in re.findall(r"\s*([a-z ]+?) (\d+\.\d+)", total[0]):
                    passes[name.strip()] = float(ms)
                passes["total"] = float(total[1].split()[0])
    return passes


def shoot(folder, light, name, cam, extra):
    stem = os.path.join(folder, f"{light}_{name}")
    args = [os.path.join(BUILD, "NeonCity.exe"), "--cam", *cam, "--time", "30", *LIGHTS[light], *extra, "--shot", stem + ".bmp"]
    with open(stem + ".log", "w") as f:   # never pipe the game's output (it blocks on a full pipe)
        subprocess.run(args, cwd=BUILD, stdout=f, stderr=subprocess.STDOUT)
    if os.path.exists(stem + ".bmp"):
        Image.open(stem + ".bmp").convert("RGB").save(stem + ".png")
        os.remove(stem + ".bmp")
    p = gpu(stem + ".log")
    print(f"  {light} {name}: {'ok' if os.path.exists(stem + '.png') else 'no shot'}, GPU {p.get('total', 0):.2f} ms "
          f"(city {p.get('city', 0):.2f}, proxies {p.get('proxies', 0):.2f})", flush=True)
    return p


def main():
    argv = sys.argv[1:]
    if len(argv) < 2:
        print(__doc__)
        return 2
    x, z, rest = argv[0], argv[1], argv[2:]
    label, only, want, extra, floors = "ei0", None, None, [], []
    i = 0
    while i < len(rest):
        a = rest[i]
        if a == "--label":
            label = rest[i + 1]; i += 2
        elif a == "--only":
            only = rest[i + 1]; i += 2
        elif a == "--views":
            want = rest[i + 1].split(","); i += 2
        elif a == "--impostors":
            extra += ["--impostors", rest[i + 1]]; i += 2
        else:
            floors.append(a); i += 1
    found = views(x, z, floors)
    print(f"{len(found)} views", flush=True)
    folder = os.path.join(BUILD, "interior", label)
    os.makedirs(folder, exist_ok=True)
    rows = []
    for light in LIGHTS:
        if only and light != only:
            continue
        for name, cam in found.items():
            if want and not any(name.startswith(w) for w in want):
                continue
            p = shoot(folder, light, name, cam, extra)
            rows.append({"light": light, "view": name, **p})
    keys = ["light", "view", "total"] + sorted({k for r in rows for k in r} - {"light", "view", "total"})
    with open(os.path.join(folder, "times.csv"), "w", newline="") as f:
        w = csv.DictWriter(f, fieldnames=keys)
        w.writeheader()
        w.writerows(rows)


if __name__ == "__main__":
    sys.exit(main())
