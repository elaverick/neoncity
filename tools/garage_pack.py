#!/usr/bin/env python3
"""garage_pack: turns the user's three garage door images into the houses' garage door materials (residential HM5n2b1).

    py -3.14 -P -E tools/garage_pack.py [--src assets_src/garage] [--preview out.png]

The images (assets_src/garage, 1254 px square, the user's, 2026-11-30) are door faces seen square on, no handle (the shader
sets one on): panel.png, white raised panels, three across by two down; ribbed.png, white steel ribbed across; timber.png,
stained boards laid across. Each becomes house_garage_<name> (ids in name order: panel, ribbed, timber, the order of
house_surf.h HGD_*), its image fitted to a door's opening a whole number of times each way (shaders/city/house.glsl
houseGarageDoor: "tile" the metres an image would like to span).

- The albedo is the art at 1024 px.
- The height (the normal's alpha, for pbrGrainRelief, and orm.b) is laid from what each door is, not from its shading:
  the panels' grooves, mouldings, bevels and raised fields from the cells' measured edges (the same on every side of a
  cell, each cell's joint a hairline down to the back); the ribs' and boards' joints from each row's darkness (they run
  dead level across the art), and the boards' grain a little from the art's own fine detail.
- The normal comes from that height at the door's true depth (metres, its file's "depth"); roughness (orm.g) the paint's or
  the stain's, joints rough; occlusion (orm.r) a little down in the joints.

Writes assets/textures/house_garage/<name>/{albedo,normal,orm}.png and assets/materials/house_garage_<name>.json.
"""
import argparse
import os

import numpy as np
from PIL import Image
from scipy import ndimage

OUT = 1024
SRC = 1254.0

# name, tile (metres an image spans across and up), depth (m), face roughness, description
SETS = [
    ("panel", (1.30, 1.10), 0.020, 0.45, "Garage door, white raised panels three across by two down (HGD_PANEL)"),
    ("ribbed", (2.20, 2.20), 0.008, 0.40, "Garage door, white steel ribbed across (HGD_RIBBED)"),
    ("timber", (2.20, 2.20), 0.006, 0.70, "Garage door, stained boards laid across (HGD_TIMBER)"),
]


def srgb_to_lin(c):
    return np.where(c <= 0.04045, c / 12.92, ((c + 0.055) / 1.055) ** 2.4)


def smooth(x, e0, e1):
    t = np.clip((x - e0) / (e1 - e0), 0.0, 1.0)
    return t * t * (3.0 - 2.0 * t)


def panel_height():
    """Three cells across, two down: from each cell's edge a hairline joint, the stile, a groove, a moulding, the bevel up to
    the raised field (the art's measured edges, in its 1254 px: groove 30, moulding 34-44, bevel 44-80)."""
    k = OUT / SRC
    y, x = np.mgrid[0:OUT, 0:OUT].astype(float) + 0.5
    cw, chh = OUT / 3.0, OUT / 2.0
    dx = np.minimum(x % cw, cw - x % cw)
    dy = np.minimum(y % chh, chh - y % chh)
    d = np.minimum(dx, dy) / k                     # px of the art in from the cell's nearest edge

    def profile(d):
        h = np.full_like(d, 0.55)                  # the stile
        h = np.where(d < 2.5, 0.15, h)             # the joint between cells
        g = np.exp(-((d - 30.0) / 3.5) ** 2)       # the groove round the moulding
        h = h - 0.28 * g
        h = np.where((d > 34.0) & (d <= 44.0), 0.48, h)
        bev = np.clip((d - 44.0) / 36.0, 0.0, 1.0)
        h = np.where(d > 44.0, 0.48 + 0.52 * np.sin(bev * np.pi / 2.0), h)
        return h

    # the field's corners square, its bevels mitred: each side's profile, the least of them
    hx = profile(dx / k)
    hy = profile(dy / k)
    h = np.minimum(hx, hy)
    return ndimage.gaussian_filter(h, 0.7, mode="wrap")


def joints_height(lum, depth_px, ridge):
    """Rows: a joint where a row runs much darker than the face around it, sunk to the back; a ridge (the ribs' light
    line) just under each joint where `ridge`."""
    row = lum.mean(axis=1)
    base = ndimage.median_filter(row, size=31, mode="wrap")
    dark = np.clip((base - row) / 0.25, 0.0, 1.0)
    dark = ndimage.gaussian_filter1d(dark, depth_px * 0.6, mode="wrap")
    dark /= max(dark.max(), 1e-6)
    hrow = 1.0 - dark
    if ridge:
        lift = np.roll(dark, int(round(depth_px * 1.6)))
        hrow = np.clip(hrow + 0.12 * lift, 0.0, 1.0)
    return np.repeat(hrow[:, None], lum.shape[1], axis=1)


def pack(name, tile, depth, rough_face, desc, src, out_dir="assets"):
    img = Image.open(src).convert("RGB").resize((OUT, OUT), Image.LANCZOS)
    srgb = np.asarray(img, dtype=float) / 255.0
    alb = srgb_to_lin(srgb)
    lum = (0.2126 * alb[..., 0] + 0.7152 * alb[..., 1] + 0.0722 * alb[..., 2])
    if name == "panel":
        h = panel_height()
    elif name == "ribbed":
        h = joints_height(lum, 3.0, True)
    else:
        h = joints_height(lum, 2.5, False)
        fine = lum - ndimage.gaussian_filter(lum, 3.0, mode="wrap")
        h = np.clip(h + 0.6 * fine / max(np.abs(fine).max(), 1e-6) * 0.08 * (h > 0.6), 0.0, 1.0)
    h = (h - h.min()) / max(h.max() - h.min(), 1e-6)

    # the normal (OpenGL: +y up the image) from the height at the true depth
    mppx, mppy = tile[0] / OUT, tile[1] / OUT
    dxh = (np.roll(h, -1, 1) - np.roll(h, 1, 1)) * 0.5 * depth / mppx
    dyh = (np.roll(h, -1, 0) - np.roll(h, 1, 0)) * 0.5 * depth / mppy
    nrm = np.stack([-dxh, dyh, np.ones_like(h)], axis=2)
    nrm /= np.linalg.norm(nrm, axis=2, keepdims=True)
    low = np.clip(1.0 - h, 0.0, 1.0)
    rough = rough_face + (0.9 - rough_face) * smooth(low, 0.5, 0.9)
    ao = 1.0 - 0.3 * smooth(low, 0.4, 1.0)

    dest = os.path.join(out_dir, "textures", "house_garage", name)
    os.makedirs(dest, exist_ok=True)
    to8 = lambda x: (np.clip(x, 0.0, 1.0) * 255.0 + 0.5).astype(np.uint8)
    img.save(os.path.join(dest, "albedo.png"))
    Image.fromarray(to8(np.concatenate([nrm * 0.5 + 0.5, h[..., None]], axis=2)), "RGBA").save(os.path.join(dest, "normal.png"))
    Image.fromarray(to8(np.stack([ao, rough, h], axis=2))).save(os.path.join(dest, "orm.png"))
    mean = alb.reshape(-1, 3).mean(0)
    with open(os.path.join(out_dir, "materials", f"house_garage_{name}.json"), "w", newline="\n") as f:
        f.write(f"// {desc}\n")
        f.write(f"// The user's art (assets_src/garage/{name}.png), its relief laid by tools/garage_pack.py.\n")
        f.write("// Drawn by houseGarageDoor (shaders/city/house.glsl), fitted to the opening a whole number of times each way;\n")
        f.write("// the three sets' ids run in HGD_* order (house_surf.h).\n")
        f.write("{\n")
        f.write('  "maps": {\n')
        f.write(f'    "albedo": "../textures/house_garage/{name}/albedo.png",\n')
        f.write(f'    "normal": "../textures/house_garage/{name}/normal.png",\n')
        f.write(f'    "orm":    "../textures/house_garage/{name}/orm.png"\n')
        f.write("  },\n")
        f.write(f'  "tile": [{tile[0]:.2f}, {tile[1]:.2f}],          // metres an image would like to span (fitted to the opening)\n')
        f.write(f'  "albedo_mean": [{mean[0]:.3f}, {mean[1]:.3f}, {mean[2]:.3f}],   // per channel: the tint divides by it\n')
        f.write("  // the albedo's variation shown (1 all); the normal map's strength (1 as made); the art's albedo as it is\n")
        f.write('  "params": [1.0, 1.0, 1.0],\n')
        f.write("  // metres from the faces' tops down into the joints: parallax occlusion mapped (pbrGrainRelief)\n")
        f.write(f'  "depth": {depth}\n')
        f.write("}\n")
    print(f"{name}: mean linear [{mean[0]:.3f}, {mean[1]:.3f}, {mean[2]:.3f}], height median {np.median(h):.2f}")
    return srgb, h, nrm


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--src", default=os.path.join("assets_src", "garage"))
    ap.add_argument("--preview", default=None, help="also write each door's albedo, height and normal side by side")
    args = ap.parse_args()
    rows = []
    for s in SETS:
        srgb, h, nrm = pack(*s, os.path.join(args.src, s[0] + ".png"))
        if args.preview:
            third = lambda a: np.asarray(Image.fromarray((np.clip(a, 0, 1) * 255).astype(np.uint8)).resize((384, 384), Image.LANCZOS)) / 255.0
            rows.append(np.concatenate([third(srgb), third(np.repeat(h[..., None], 3, axis=2)), third(nrm * 0.5 + 0.5)], axis=1))
    if args.preview:
        Image.fromarray((np.concatenate(rows, axis=0) * 255).astype(np.uint8)).save(args.preview)
        print("wrote", args.preview)


if __name__ == "__main__":
    main()
