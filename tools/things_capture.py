"""Capture the yards' things (roadmap HM7b2: sheds, stores, lean-tos, lines, dryers, bottles, drums).

Runs `city_test --home things RAYS [--style STYLE]` for its views (the first of each make in each region: 3.5 m in front
of it, a line or dryer from just outside the back wall, a lean-to from the yard; kept inside the plot, the eye 1.6 m
over the ground), then takes each with NeonCity.exe --shot, the region forced (--home-region;
--home-style too where one is given): close (the view as printed) and over the fence (`_high`: 6 m further back and 2.6 m
higher, looking down on the yard). The shots land in build/home/<label>/<light>_<view>[_high].png.

    python tools/things_capture.py [LABEL] [--only noon|night] [--views V1,V2] [--rays N] [--style STYLE] [--close|--high]

View names are the survey's with spaces as hyphens (things_uk_apex-shed). Run from the repository's root; NeonCity.exe runs
from build/ (its assets sit there). Each shot's log is kept beside it.
"""
import math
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


def views(rays, style):
    args = [os.path.join(BUILD, "city_test.exe"), "--home", "things", str(rays)] + (["--style", style] if style else [])
    out = subprocess.run(args, cwd=BUILD, capture_output=True, text=True)
    found = {}
    for line in out.stdout.splitlines():
        if line.startswith("view things_") and "--cam" in line:
            name, cam = line[5:].split(" --cam ")
            found[name.replace(" ", "-")] = cam.split()[:5]
    return found


def shoot(label, light, name, cam, style, high):
    folder = os.path.join(BUILD, "home", label)
    os.makedirs(folder, exist_ok=True)
    stem = os.path.join(folder, f"{light}_{name}{'_high' if high else ''}")
    region = name.split("_")[1]
    cam = list(cam)
    if high:   # 6 m further back along the heading, 2.6 m higher, looking down
        x, z, yaw = float(cam[0]), float(cam[1]), math.radians(float(cam[2]))
        cam[0], cam[1] = f"{x - 6.0 * math.sin(yaw):.2f}", f"{z + 6.0 * math.cos(yaw):.2f}"
        cam[3] = "-24"
        cam[4] = f"{float(cam[4]) + 2.6:.2f}"
    args = [os.path.join(BUILD, "NeonCity.exe"), "--cam", *cam, "--time", "30", *LIGHTS[light], "--home-region", region]
    if style:
        args += ["--home-style", style]
    args += ["--shot", stem + ".bmp"]
    with open(stem + ".log", "w") as f:   # never pipe the game's output (it blocks on a full pipe)
        subprocess.run(args, cwd=BUILD, stdout=f, stderr=subprocess.STDOUT)
    if os.path.exists(stem + ".bmp"):
        Image.open(stem + ".bmp").convert("RGB").save(stem + ".png")
        os.remove(stem + ".bmp")
        print(f"  {light} {name}{' high' if high else ''}: ok", flush=True)
    else:
        print(f"  {light} {name}: no shot (see {stem}.log)", flush=True)


def main():
    args = sys.argv[1:]
    label, only, pick, rays, style, kinds = "things", None, None, 8, None, [False, True]
    while args:
        a = args.pop(0)
        if a == "--only":
            only = args.pop(0)
        elif a == "--views":
            pick = args.pop(0).split(",")
        elif a == "--rays":
            rays = int(args.pop(0))
        elif a == "--style":
            style = args.pop(0)
        elif a == "--close":
            kinds = [False]
        elif a == "--high":
            kinds = [True]
        else:
            label = a
    v = views(rays, style)
    if pick:
        v = {k: c for k, c in v.items() if k in pick}
    print(f"{len(v)} views: {', '.join(v)}", flush=True)
    for light in LIGHTS:
        if only and light != only:
            continue
        for name, cam in v.items():
            for high in kinds:
                shoot(label, light, name, cam, style, high)


if __name__ == "__main__":
    main()
