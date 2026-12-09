"""Capture the gates that open (roadmap HM7b1c).

Runs `city_test --home gates 4` for its views (a front gate, a pair, a slider, a rear door, a passage gate and a lane's
entry, by region, each from 4.5 m out on the side its leaves swing away from), then takes each with NeonCity.exe --shot,
the region forced (--home-region), its gates open and shut (--gates open|shut). The shots land in
build/home/<label>/<light>_<view>_<open|shut>.png.

    python tools/gate_capture.py [LABEL] [--only noon|night] [--views V1,V2] [--states open,shut] [--use]

--use takes each from 1.5 m with the game pressing E once the view has settled (--use): the gate the walker faces swings
(from its --gates state) before the shot, the whole path the key takes; the log says which gate it turned.

Run from the repository's root; NeonCity.exe runs from build/ (its assets sit there). Each shot's log is kept beside it.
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


def views():
    out = subprocess.run([os.path.join(BUILD, "city_test.exe"), "--home", "gates", "4"], cwd=BUILD, capture_output=True, text=True)
    found = {}
    for line in out.stdout.splitlines():
        if line.startswith("view gate_") and "--cam" in line:
            name, cam = line[5:].split(" --cam ")
            found[name] = cam.split()[:5]
    return found


def shoot(label, light, name, cam, state, use=False):
    folder = os.path.join(BUILD, "home", label)
    os.makedirs(folder, exist_ok=True)
    stem = os.path.join(folder, f"{light}_{name}_{state}{'_use' if use else ''}")
    region = name.split("_")[1]
    args = [os.path.join(BUILD, "NeonCity.exe"), "--cam", *cam, "--time", "30", *LIGHTS[light], "--home-region", region,
            "--gates", state, "--shot", stem + ".bmp"]
    if use:   # E pressed once settled, from 1.5 m (the view's 4.5 m less 3, along its heading)
        x, z, yaw = float(cam[0]), float(cam[1]), math.radians(float(cam[2]))
        step = 1.0 if "_rear" in name else 3.0   # (a rear door's view is from 2.5 m)
        args[2:4] = [f"{x + step * math.sin(yaw):.2f}", f"{z - step * math.cos(yaw):.2f}"]
        args.insert(-2, "--use")
    with open(stem + ".log", "w") as f:   # never pipe the game's output (it blocks on a full pipe)
        subprocess.run(args, cwd=BUILD, stdout=f, stderr=subprocess.STDOUT)
    if os.path.exists(stem + ".bmp"):
        Image.open(stem + ".bmp").convert("RGB").save(stem + ".png")
        os.remove(stem + ".bmp")
        print(f"  {light} {name} {state}: ok")
    else:
        print(f"  {light} {name} {state}: no shot (see {stem}.log)")


def main():
    args = sys.argv[1:]
    label, only, pick, states, use = "gates", None, None, ["open", "shut"], False
    while args:
        a = args.pop(0)
        if a == "--only":
            only = args.pop(0)
        elif a == "--views":
            pick = args.pop(0).split(",")
        elif a == "--use":
            use = True
        elif a == "--states":
            states = args.pop(0).split(",")
        else:
            label = a
    v = views()
    if pick:
        v = {k: c for k, c in v.items() if k in pick}
    print(f"{len(v)} views: {', '.join(v)}")
    for light in LIGHTS:
        if only and light != only:
            continue
        for name, cam in v.items():
            for state in states:
                shoot(label, light, name, cam, state, use)


if __name__ == "__main__":
    main()
