"""Hold the light of an explorable office floor against its path-traced reference (explorable interiors EI7c; the limits are in
docs/explorable-interiors-target.md, "The bakes against the floor").

Takes each view with NeonCity.exe --interior (night, in the rain, without the lens's bloom, grain and vignette) and with interior_bake --floor,
undoes the game's tone curve, grade and exposure, and compares the two by what each pixel shows: floor, ceiling, core wall, desks, and the
whole picture. Left out are the glass and what is seen through it, what is brighter than the screen can say, and for a kind of surface the pixels
by another's edge. The reference has the game's carpet's colour, so nothing else
needs taking out of either; and the city sends the game's probes nothing (NEONCITY_PROBES=2), as the reference is closed to it.

    python tools/interior_light.py [--at X Z FLOOR] [--cam NAME=x,z,yaw,pitch,y]... [--exe NAME] [--spp N] [--out DIR] [--keep-refs] [--env K=V]...

Run from the repository's root. Writes <out>/<view>.png (game over reference) and prints each view's ratios; fails if one is out of its limit.
"""
import argparse
import os
import re
import subprocess
import sys

import numpy as np
from PIL import Image

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
BUILD = os.path.join(ROOT, "build")
VIEWS = {  # floor 49 of the target tower: along each side of the core, and at a desk
    "A": "832.28,724.18,190,-6,172.02",
    "B": "830.28,733.40,250,-6,172.02",
    "C": "821.73,722.5,220,-6,172.02",
    "D": "827.2,724.0,12.3,0,172.0",
}
EV_REF = 3.7293      # src/core/light_units.h: the exposure at which a scene value of 1 is white paper
BAKE_SCALE = 0.375   # shaders/interior: the bakes' unit in the engine's
SCREENS = np.array([0.20, 0.32, 0.50])   # tools/interior_bake/beauty.c LOOK
LIMIT, WHOLE = 1.5, 1.25
LUMA = np.array([0.2126, 0.7152, 0.0722])


def pfm(path):
    with open(path, "rb") as f:
        f.readline()
        w, h = map(int, f.readline().split())
        f.readline()
        return np.frombuffer(f.read(), "<f4").reshape(h, w, 3)[::-1].astype(float)


def srgb_in(v):
    return np.where(v <= 0.04045, v / 12.92, ((v + 0.055) / 1.055) ** 2.4)


def srgb_out(v):
    v = np.clip(v, 0, 1)
    return np.where(v <= 0.0031308, v * 12.92, 1.055 * v ** (1 / 2.4) - 0.055)


def aces(x):
    return np.clip(x * (2.51 * x + 0.03) / (x * (2.43 * x + 0.59) + 0.14), 0, 1)


def unaces(y):
    y = np.clip(y, 0, 0.98)
    a, b, c = 2.51 - 2.43 * y, 0.03 - 0.59 * y, -0.14 * y
    return (-b + np.sqrt(b * b - 4 * a * c)) / (2 * a)


SHADE, SHINE = np.array([0.80, 1.02, 1.12]), np.array([1.10, 0.97, 0.84])   # composite.frag's grade


def grade_of(c):
    t = np.clip((c @ LUMA - 0.015) / (0.45 - 0.015), 0, 1)
    return SHADE + (SHINE - SHADE) * (t * t * (3 - 2 * t))[..., None]


def ungrade(g):
    c = g.copy()
    for _ in range(12):
        c = g / grade_of(c)
    return c


def inner(m, by=4):
    """m less what is within `by` pixels of its edge."""
    for _ in range(by):
        e = np.pad(m, 1, mode="edge")
        m = m & e[:-2, 1:-1] & e[2:, 1:-1] & e[1:-1, :-2] & e[1:-1, 2:]
    return m


def run(args, log, env=None):
    with open(log, "w") as f:
        r = subprocess.run(args, cwd=BUILD, stdout=f, stderr=subprocess.STDOUT, env={**os.environ, **(env or {})})
    text = open(log, errors="replace").read()
    if r.returncode:
        sys.exit("%s failed: see %s" % (args[0], log))
    return text


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--at", nargs=3, default=["826.4", "727.7", "49"])
    ap.add_argument("--cam", action="append", default=[])
    ap.add_argument("--exe", default="NeonCity.exe")
    ap.add_argument("--spp", default="1024")
    ap.add_argument("--keep-shots", action="store_true", help="and so are the game's: only compare them again")
    ap.add_argument("--out", default=os.path.join("build", "interior", "light"))
    ap.add_argument("--keep-refs", action="store_true", help="the references already there are up to date")
    ap.add_argument("--env", action="append", default=[])
    a = ap.parse_args()
    out = os.path.join(ROOT, a.out)
    os.makedirs(out, exist_ok=True)
    views = dict(c.split("=", 1) for c in a.cam) or VIEWS
    env = {"NEONCITY_OFFICE_STATE": "0", "NEONCITY_LENS": "0", "NEONCITY_PROBES": "2", **dict(e.split("=", 1) for e in a.env)}
    bad, sums = 0, {}
    for name, cam in views.items():
        stem = os.path.join(out, name)
        log = open(stem + ".log", errors="replace").read() if a.keep_shots else run([os.path.join(BUILD, a.exe), "--time", "30", "--utc", "2026-12-24T02:50", "--rain", "0.8", "--interior", *a.at,
                   "--cam", *cam.split(","), "--shot", stem + ".bmp"], stem + ".log", env)
        ev = float(re.search(r"exposure: EV100 ([-\d.]+)", log).group(1))
        spec = re.search(r"interior_bake --floor (\S+)", log).group(1)
        ref_stem = os.path.join(out, "ref_" + name)
        if not (a.keep_refs and os.path.exists(ref_stem + ".what.pfm")):
            run([os.path.join(BUILD, "interior_bake.exe"), "--floor", spec, "--beauty", cam, "--image", ref_stem + ".png", "--size", "1600x900",
                 "--fov", "72", "--spp", a.spp], ref_stem + ".log")
        kinds = {}
        for k, m in re.findall(r" (\w+)=(\d+)", re.search(r"^what:(.*)$", open(ref_stem + ".log").read(), re.M).group(1)):
            kinds.setdefault(k, set()).add(int(m))

        image = np.asarray(Image.open(stem + ".png").convert("RGB"))[:900] if a.keep_shots else np.asarray(Image.open(stem + ".bmp").convert("RGB"))
        shot = srgb_in(image.astype(float) / 255.0)
        k = 2.0 ** (EV_REF - ev)
        game = ungrade(unaces(shot)) / k
        ref = pfm(ref_stem + ".interior.pfm") * BAKE_SCALE + pfm(ref_stem + ".screens.pfm") * SCREENS
        what = pfm(ref_stem + ".what.pfm")[..., 0].round().astype(int)
        seen = (what > 0) & (ref @ LUMA * k < 1.5) & (shot.max(-1) < 0.95)   # not the glass, nor what is burnt out on the screen
        line, picks = [], [(n, np.isin(what, list(kinds.get(n, ())))) for n in ("floor", "ceiling", "core", "desk")] + [("whole", np.ones_like(seen))]
        for n, m in picks:
            m = seen if n == "whole" else inner(m & seen)
            if m.sum() < 5000:
                continue
            g, r = (game @ LUMA)[m].mean(), (ref @ LUMA)[m].mean()
            most = WHOLE if n == "whole" else LIMIT
            out_of = not 1 / most <= g / r <= most
            bad += out_of
            sums.setdefault(n, []).append(g / r)
            line.append("%s x%.2f (%.0f%%)%s" % (n, g / r, 100.0 * m.mean(), " OUT" if out_of else ""))
        print("%s: %s" % (name, ", ".join(line)), flush=True)
        reference = srgb_out(aces(ref * k * grade_of(ref * k)))
        both = np.concatenate([image, (reference * 255 + 0.5).astype("u1")], 0)
        Image.fromarray(both).save(stem + ".png")
        if not a.keep_shots:
            os.remove(stem + ".bmp")
    print("on the whole: " + ", ".join("%s x%.2f" % (n, float(np.exp(np.mean(np.log(v))))) for n, v in sums.items()))
    print("%d out of their limits (x%.2f a kind of surface, x%.2f the whole picture)" % (bad, LIMIT, WHOLE))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
