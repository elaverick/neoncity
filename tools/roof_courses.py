#!/usr/bin/env python3
"""roof_courses: finds a roof covering's courses and its tiles' joints in its height map (residential roadmap HM6d2).

    python tools/roof_courses.py MATERIAL [MATERIAL ...] [--check DIR]

MATERIAL names assets/materials/MATERIAL.json, a tiled roof's set whose relief is in its normal map's alpha
(tools/relief_pack.py). The houses' patched roofs (src/gen/home_roof_wear.c) lay newer tiles over a run of whole
tiles and leave whole tiles out, so they need to know where the image's tiles are: each course's band down the
image and the joints along it. Written into the material's file as

    "courses": { "rows": N, "top": T, "joints": [[x, ...], ...] }

- rows: courses down one image (the image's v runs down the slope: shaders/city/house.glsl's q = (u, -v));
- top: where course 0's band starts, as a fraction of the image down from its top: a course's lower edge (its butt,
  lapping the course below) is where the height drops; the band runs from one drop to the next;
- joints: for each course, the joints along it, as fractions of the image across, ascending (a joint at 0.97 and the
  next course's at 0.03: the image wraps).

The courses are found from the image's period down it (the height's spectrum) and the phase where the drops line up;
each course's joints from the peaks of the height's slope across, over its band's middle half. --check DIR draws them
over each albedo for a look. The file's other members, its comments and their order are kept; an older "courses"
is replaced.
"""
import argparse
import json
import os
import re
import sys

import numpy as np
from PIL import Image, ImageDraw

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))


def load_height(mat):
    path = os.path.join(ROOT, "assets", "materials", mat + ".json")
    text = open(path, encoding="utf-8").read()
    m = re.search(r'"normal"\s*:\s*"([^"]+)"', text)
    if not m:
        sys.exit(f"{mat}: no normal map")
    img = Image.open(os.path.normpath(os.path.join(os.path.dirname(path), m.group(1))))
    if img.mode != "RGBA":
        sys.exit(f"{mat}: its normal map has no relief in its alpha (tools/relief_pack.py)")
    return path, text, np.asarray(img)[:, :, 3].astype(np.float64) / 255.0


def period(profile, lo, hi):
    """the profile's strongest period (pixels), over lo..hi repeats an image"""
    x = profile - profile.mean()
    p = np.abs(np.fft.rfft(x)) ** 2
    k = int(np.argmax(p[lo:hi + 1])) + lo
    return len(profile) / k, k


def courses(h):
    H, W = h.shape
    # the drops down the image: the height falls where a course's butt meets the course below
    dy = np.roll(h, -1, axis=0) - h                       # (wraps)
    drop = np.clip(-dy, 0.0, None).mean(axis=1)
    _, rows = period(drop, 3, 40)
    pitch = H / rows
    # the phase where the drops line up (folded over the period)
    best, top = -1.0, 0.0
    for o in np.arange(0.0, pitch, 0.25):
        idx = (o + pitch * np.arange(rows)).round().astype(int) % H
        s = drop[idx].sum()
        if s > best:
            best, top = s, o
    # each course's drop, refined to the row of its largest drop within a quarter pitch
    tops = []
    for k in range(rows):
        c = top + k * pitch
        win = np.arange(int(round(c - pitch * 0.25)), int(round(c + pitch * 0.25)) + 1)
        r = win[np.argmax(drop[win % H])]
        tops.append((r + 1) % H)                          # the band starts on the row after the drop
    return rows, tops


def joints(h, tops, k, rows):
    H, W = h.shape
    a = tops[k]
    b = tops[(k + 1) % rows] if k + 1 < rows else tops[0] + H
    if b <= a:
        b += H
    band = np.arange(a + (b - a) // 4, b - (b - a) // 4) % H
    dx = np.abs(np.roll(h, -1, axis=1) - h)[band].mean(axis=0)
    _, n = period(dx, 3, 60)
    w = W / n
    # peaks: the strongest within a window of half a tile's width, and over the profile's mean and a half its spread
    thr = dx.mean() + 0.5 * dx.std()
    out = []
    half = max(2, int(w * 0.35))
    for x in range(W):
        win = [(x + d) % W for d in range(-half, half + 1)]
        if dx[x] >= thr and dx[x] == dx[win].max():
            if not out or x - out[-1] > half:
                out.append(x)
    if len(out) > 1 and out[0] + W - out[-1] <= half:
        out.pop()                                         # the same joint either side of the wrap
    # a joint that is a slot (a shingle's) or a roll (a pantile's, a barrel's) shows as two edges close together: where the
    # gaps fall into two sizes, each pair across a short gap is one joint, at its middle
    if len(out) >= 4:
        gaps = np.diff(out + [out[0] + W])
        lo, hi = np.percentile(gaps, 25), np.percentile(gaps, 75)
        if hi > 1.8 * lo:
            cut = 0.5 * (lo + hi)
            merged, i, n = [], 0, len(out)
            skip = set()
            for i in range(n):
                if i in skip:
                    continue
                if gaps[i] < cut:
                    merged.append((out[i] + 0.5 * gaps[i]) % W)
                    skip.add((i + 1) % n)
                else:
                    merged.append(out[i])
            if 0 in skip and merged:
                merged.pop(0)                             # (the last pair ran over the wrap onto the first)
            out = sorted(merged)
    return [round((x + 1.0) / W, 4) % 1.0 for x in out], w


def write(path, text, rows, tops, js, H):
    data = {"rows": rows, "top": round(tops[0] / H, 4), "joints": js}
    body = json.dumps(data, separators=(", ", ": "))
    block = ('  // HM6d2 (tools/roof_courses.py): its courses down the image and the joints along each, fractions of the\n'
             '  // image, for the patched roofs (src/gen/home_roof_wear.c)\n'
             '  "courses": ' + body + "\n")
    text = re.sub(r'\n  // HM6d2 \(tools/roof_courses.py\)[^\n]*\n  //[^\n]*\n  "courses": [^\n]*\n', "\n", text)
    i = text.rstrip().rfind("}")
    head = text[:i].rstrip()
    if not head.endswith(","):
        head += ","
    eol = "\r\n" if b"\r\n" in open(path, "rb").read() else "\n"   # (the file's own line ends)
    open(path, "w", encoding="utf-8", newline=eol).write(head + "\n" + block + "}\n")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("materials", nargs="+")
    ap.add_argument("--check")
    a = ap.parse_args()
    for mat in a.materials:
        path, text, h = load_height(mat)
        H, W = h.shape
        rows, tops = courses(h)
        pitches = np.diff(tops + [tops[0] + H])
        js, widths = [], []
        for k in range(rows):
            j, w = joints(h, tops, k, rows)
            js.append(j)
            widths.append(len(j))
        print(f"{mat}: {rows} courses, top {tops[0] / H:.4f}, pitch {pitches.min()}-{pitches.max()} px; "
              f"joints a course {min(widths)}-{max(widths)}")
        write(path, text, rows, tops, js, H)
        if a.check:
            m = re.search(r'"albedo"\s*:\s*"([^"]+)"', text)
            img = Image.open(os.path.normpath(os.path.join(os.path.dirname(path), m.group(1)))).convert("RGB")
            d = ImageDraw.Draw(img)
            for k in range(rows):
                y0 = tops[k]
                y1 = tops[(k + 1) % rows] if k + 1 < rows else tops[0] + H
                d.line([(0, y0), (W, y0)], fill=(0, 255, 0), width=2)
                for x in js[k]:
                    X = x * W
                    d.line([(X, y0), (X, y1)], fill=(255, 0, 255), width=2)
            os.makedirs(a.check, exist_ok=True)
            img.resize((768, 768)).save(os.path.join(a.check, mat + "_courses.png"))


if __name__ == "__main__":
    main()
