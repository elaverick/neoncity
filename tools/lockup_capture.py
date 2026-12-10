"""Capture the lock-ups (roadmap HM7b3: rows of garages on the suburbs' leftover ground).

Runs `city_test --home lockups RAYS VIEWS` for its views (each region's first rows: square on from 8 m out, and from one
side, `s`), then takes each with NeonCity.exe --shot, the region forced (--home-region). The shots land in
build/home/<label>/<light>_<view>.png, each shot's log beside it.

    python tools/lockup_capture.py [LABEL] [--only noon|night] [--views V1,V2] [--rays N] [--per N]

Run from the repository's root; NeonCity.exe runs from build/ (its assets sit there).
"""
import os
import subprocess
import sys

from PIL import Image

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
BUILD = os.path.join(ROOT, "build")
LIGHTS = {
    "noon": ["--utc", "2026-12-23T20:00", "--rain", "0"],
    "night": ["--utc", "2026-12-24T02:50", "--rain", "0.8"],
}


def views(rays, per):
    args = [os.path.join(BUILD, "city_test.exe"), "--home", "lockups", str(rays), str(per)]
    out = subprocess.run(args, cwd=BUILD, capture_output=True, text=True)
    found = {}
    for line in out.stdout.splitlines():
        if line.startswith("view lockup_") and "--cam" in line:
            name, cam = line[5:].split(" --cam ")
            found[name.strip()] = cam.split()[:5]
    return found


def shoot(label, light, name, cam):
    folder = os.path.join(BUILD, "home", label)
    os.makedirs(folder, exist_ok=True)
    stem = os.path.join(folder, f"{light}_{name}")
    region = name.split("_")[1]
    args = [os.path.join(BUILD, "NeonCity.exe"), "--cam", *cam, "--time", "30", *LIGHTS[light], "--home-region", region,
            "--shot", stem + ".bmp"]
    with open(stem + ".log", "w") as f:   # never pipe the game's output (it blocks on a full pipe)
        subprocess.run(args, cwd=BUILD, stdout=f, stderr=subprocess.STDOUT)
    if os.path.exists(stem + ".bmp"):
        Image.open(stem + ".bmp").convert("RGB").save(stem + ".png")
        os.remove(stem + ".bmp")
        print(f"  {light} {name}: ok", flush=True)
    else:
        print(f"  {light} {name}: no shot (see {stem}.log)", flush=True)


def main():
    args = sys.argv[1:]
    label, only, pick, rays, per = "lockups", None, None, 12, 2
    while args:
        a = args.pop(0)
        if a == "--only":
            only = args.pop(0)
        elif a == "--views":
            pick = args.pop(0).split(",")
        elif a == "--rays":
            rays = int(args.pop(0))
        elif a == "--per":
            per = int(args.pop(0))
        else:
            label = a
    v = views(rays, per)
    if pick:
        v = {k: c for k, c in v.items() if k in pick}
    print(f"{len(v)} views: {', '.join(v)}", flush=True)
    for light in LIGHTS:
        if only and light != only:
            continue
        for name, cam in v.items():
            shoot(label, light, name, cam)


if __name__ == "__main__":
    main()
