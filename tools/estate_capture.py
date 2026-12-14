"""Capture the estates' ground (roadmap HM8c: parking courts, gap courts, spines, desire lines, the walls and cables).

Runs `city_test --home blocks RAYS 0 [--kit KIT]` for its est_ views (the first of each: a court with bays both sides, one
side, lock-ups; a court in a gap from the street; a green court's spine; a desire line; each from the ground and `_a` from
35 m up), then takes each with NeonCity.exe --shot (the kit forced with --home-kit where one is given). The shots land in
build/home/<label>/<light>_<view>.png, each shot's log beside it.

    python tools/estate_capture.py [LABEL] [--only noon|night] [--views V1,V2] [--rays N] [--kit KIT]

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


def views(rays, kit):
    args = [os.path.join(BUILD, "city_test.exe"), "--home", "blocks", str(rays), "0"] + (["--kit", kit] if kit else [])
    out = subprocess.run(args, cwd=BUILD, capture_output=True, text=True)
    found = {}
    for line in out.stdout.splitlines():
        if line.startswith("view est_") and "--cam" in line:
            name, cam = line[5:].split(" --cam ")
            found[name] = cam.split()[:5]
    return found


def shoot(label, light, name, cam, kit):
    folder = os.path.join(BUILD, "home", label)
    os.makedirs(folder, exist_ok=True)
    stem = os.path.join(folder, f"{light}_{name}")
    args = [os.path.join(BUILD, "NeonCity.exe"), "--cam", *cam, "--time", "30", *LIGHTS[light]]
    if kit:
        args += ["--home-kit", kit]
    args += ["--shot", stem + ".bmp"]
    with open(stem + ".log", "w") as f:   # never pipe the game's output (it blocks on a full pipe)
        subprocess.run(args, cwd=BUILD, stdout=f, stderr=subprocess.STDOUT)
    if os.path.exists(stem + ".bmp"):
        Image.open(stem + ".bmp").convert("RGB").save(stem + ".png")
        os.remove(stem + ".bmp")
        print(f"  {light} {name}: ok", flush=True)
    else:
        print(f"  {light} {name}: no shot (see {stem}.log)", flush=True)


def main():
    argv = sys.argv[1:]
    label, only, want, rays, kit = "hm8c", None, None, 8, None
    i = 0
    while i < len(argv):
        a = argv[i]
        if a == "--only":
            only = argv[i + 1]; i += 2
        elif a == "--views":
            want = set(argv[i + 1].split(",")); i += 2
        elif a == "--rays":
            rays = int(argv[i + 1]); i += 2
        elif a == "--kit":
            kit = argv[i + 1]; i += 2
        else:
            label = a; i += 1
    found = views(rays, kit)
    print(f"{len(found)} views", flush=True)
    for light in LIGHTS:
        if only and light != only:
            continue
        for name, cam in found.items():
            if want and name not in want:
                continue
            shoot(label, light, name, cam, kit)


if __name__ == "__main__":
    main()
