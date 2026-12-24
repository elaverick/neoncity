#!/usr/bin/env python3
"""The office floors' furniture at game weight (docs/explorable-interiors-target.md, "The furniture in the game").

The interior baker path traces the high-poly models in assets_src/interiors. This makes the versions the
game draws, from the same files:

  assets/models/office_<name>.glb            three levels of detail (tools/model_pack.c), and the panel that lights up
  assets/textures/office_<name>/*.ktx2       its maps: albedo BC7 (sRGB), normal BC5 (x and y), orm BC7, whole mip chains
  assets/materials/office_<name>.json        the material that names them (written if it isn't there)

and the printed matter as two atlases of equal cells, picked by an instance: office_print (papers, charts,
books) and office_screen (what the screens show), and the rug.

  python tools/office_pack.py [--only chair,desk] [--maps-only] [--build build] [--check]

model_pack must be built. Its PNGs, and a preview of each model (front, side, above, then each level), are
left in <build>/office. --maps-only compresses the PNGs already there again. --check compares each level's
bounds with the high-poly model's and exits 1 if one is out.
"""
import argparse
import io
import json
import struct
import subprocess
import sys
from pathlib import Path

import numpy as np
from PIL import Image

sys.path.insert(0, str(Path(__file__).resolve().parent))
from advert_bake import SRGB_TO_LINEAR, bc7_encode, to_blocks, to_srgb8  # noqa: E402

Image.MAX_IMAGE_PIXELS = None
ROOT = Path(__file__).resolve().parent.parent
SRC = ROOT / "assets_src" / "interiors"

# name: triangles at each level, the albedo's size (the normal and orm take SMALL at most), the materials it comes in,
# (the panel that lights up, the material it wears)
SMALL = 1024
MODELS = {
    "chair":            ((5000, 1400, 350), 2048, 3, None),
    "desk":             ((2500, 800, 320), 2048, 3, None),
    "computer":         ((5000, 1400, 300), 2048, 1, ("screen", "office_screen")),
    "lamp":             ((2500, 700, 160), 1024, 1, ("diffuser", "light_diffuser")),
    "partition":        ((2200, 600, 120), 2048, 1, None),
    "filing_cabinet":   ((1800, 500, 100), 2048, 1, None),
    "blackboard":       ((2200, 700, 150), 2048, 1, None),
    "intray":           ((2000, 600, 150), 1024, 1, None),
    "phone":            ((3000, 900, 320), 1024, 1, None),
    "fountain_pen":     ((700, 200, 40), 512, 1, None),
    "armchair":         ((4000, 900, 250), 2048, 1, None),
    "printer":          ((5000, 1500, 350), 2048, 1, None),
    "side_table":       ((2200, 700, 150), 1024, 1, None),
    "conference_table": ((2500, 800, 200), 2048, 1, None),
    "table_lamp":       ((1300, 500, 220), 512, 1, ("shade", "office_lampshade")),
}
SHEETS = {"desk"}     # built of panels with two sides at one place (model_pack --sheets)
FLAT = {"desk": 6}   # shaded round across its flat panels, whose normals are the panels' instead (model_pack --flat, degrees)
# The share of its exposed surface a level may lose (model_pack measures it), %: the in-tray's papers lie closer than the measure's reach
LOST = (1.0, 6.0, 13.0)
LOST_BY = {"intray": (8.0, 15.0, 18.0)}
WHAT = {
    "chair": "A desk chair", "desk": "A desk", "computer": "A computer with its keyboard", "lamp": "A banker's lamp",
    "partition": "An office partition", "filing_cabinet": "A filing cabinet", "blackboard": "A blackboard on its stand",
    "intray": "An in-tray", "phone": "A telephone", "fountain_pen": "A fountain pen", "armchair": "A lounge armchair",
    "printer": "A dot-matrix printer", "side_table": "A lounge side table", "conference_table": "A meeting room's table", "table_lamp": "A lounge's table lamp",
}

# the atlases' cells, in order (src/gen/pmodel.h OFFICE_PRINT_*), each image pressed into a square cell with a margin of its own edge
CELL, MARGIN = 512, 8
PRINT = [f"paper_{i}.png" for i in range(4)] + [f"chart_{i}.png" for i in range(6)] + [f"book_{i}.jpg" for i in range(7)]
PRINT_GRID = (4, 5)
PRINT_ROUGH = [0.8] * 4 + [0.7] * 6 + [0.42] * 7    # as furniture_load gives them
SCREENS = [f"screen_{i}.png" for i in range(4)]
SCREEN_GRID = (2, 2)


# ---------------------------------------------------------------- block compression

def bc7(img: np.ndarray) -> bytes:
    b = to_blocks(img)
    return b"".join(bc7_encode(b[i:i + 16384])[0] for i in range(0, len(b), 16384))


def bc4(p: np.ndarray) -> np.ndarray:
    """(blocks, 16) bytes -> (blocks,) u64: the block's ends, and eight values between them."""
    hi, lo = p.max(1).astype(np.int32), p.min(1).astype(np.int32)
    pal = np.stack([hi, lo] + [((7 - k) * hi + k * lo + 3) // 7 for k in range(1, 7)], 1)
    idx = np.abs(p.astype(np.int32)[:, :, None] - pal[:, None, :]).argmin(-1).astype(np.uint64)
    idx = np.where((hi == lo)[:, None], np.uint64(0), idx)
    out = hi.astype(np.uint64) | (lo.astype(np.uint64) << np.uint64(8))
    for i in range(16):
        out |= idx[:, i] << np.uint64(16 + 3 * i)
    return out


def bc5(img: np.ndarray) -> bytes:
    b = to_blocks(img)
    return np.stack([bc4(b[:, :, 0]), bc4(b[:, :, 1])], 1).astype("<u8").tobytes()


# ---------------------------------------------------------------- the maps

def halve(a: np.ndarray) -> np.ndarray:
    h, w, c = a.shape
    if h > 1:
        a = a[: h // 2 * 2].reshape(h // 2, 2, w, c).mean(1)
    if w > 1:
        a = a[:, : w // 2 * 2].reshape(a.shape[0], w // 2, 2, c).mean(2)
    return a


def write_ktx2(path: Path, kind: str, top: np.ndarray) -> int:
    """kind: srgb (top linear 0..1), unorm (0..1) or normal (unit vectors); its whole mip chain. Bytes written."""
    fmt, model, transfer = {"srgb": (146, 135, 2), "unorm": (145, 135, 1), "normal": (141, 132, 1)}[kind]
    h, w, _ = top.shape
    levels, a = [], top.astype(np.float32)
    while True:
        if kind == "srgb":
            levels.append(bc7(to_srgb8(a)))
        elif kind == "unorm":
            levels.append(bc7(np.rint(np.clip(a, 0, 1) * 255).astype(np.uint8)))
        else:
            n = a / np.maximum(np.linalg.norm(a, axis=2, keepdims=True), 1e-6)
            levels.append(bc5(np.rint((n * 0.5 + 0.5) * 255).astype(np.uint8)))
        if a.shape[0] == 1 and a.shape[1] == 1:
            break
        a = halve(a)
    samples = [(0, 127, 0, 0xFFFFFFFF)] if kind != "normal" else [(0, 63, 0, 0xFFFFFFFF), (64, 63, 1, 0xFFFFFFFF)]
    block = struct.pack("<IHH", 0, 2, 24 + 16 * len(samples)) + bytes([model, 1, transfer, 0, 3, 3, 0, 0, 16, 0, 0, 0, 0, 0, 0, 0])
    for off, bits, channel, upper in samples:
        block += struct.pack("<HBBIII", off, bits, channel, 0, 0, upper)
    dfd = struct.pack("<I", 4 + len(block)) + block
    kvd = b""
    for key, value in (("KTXorientation", "rd"), ("KTXwriter", "NeonCity tools/office_pack.py")):
        e = key.encode() + b"\0" + value.encode() + b"\0"
        kvd += struct.pack("<I", len(e)) + e + b"\0" * (-len(e) % 4)
    n = len(levels)
    dfd_off = 80 + 24 * n
    kvd_off = dfd_off + len(dfd)
    start = kvd_off + len(kvd)
    body, offsets = b"", [0] * n
    for i in reversed(range(n)):    # the smallest first, each on a 16-byte boundary
        body += b"\0" * (-(start + len(body)) % 16)
        offsets[i] = start + len(body)
        body += levels[i]
    head = b"\xabKTX 20\xbb\r\n\x1a\n" + struct.pack("<9I", fmt, 1, w, h, 0, 0, 1, n, 0)
    head += struct.pack("<4I2Q", dfd_off, len(dfd), kvd_off, len(kvd), 0, 0)
    for i in range(n):
        head += struct.pack("<3Q", offsets[i], len(levels[i]), len(levels[i]))
    path.parent.mkdir(parents=True, exist_ok=True)
    data = head + dfd + kvd + body
    path.write_bytes(data)
    return len(data)


def read(path: Path, kind: str) -> np.ndarray:
    px = np.asarray(Image.open(path).convert("RGB"))
    if kind == "srgb":
        return SRGB_TO_LINEAR[px]
    a = px.astype(np.float32) / 255.0
    return a * 2.0 - 1.0 if kind == "normal" else a


def fit(a: np.ndarray, size: int) -> np.ndarray:
    while max(a.shape[:2]) > size:
        a = halve(a)
    return a


def material(name: str, comment: str, maps: dict) -> None:
    path = ROOT / "assets" / "materials" / f"{name}.json"
    if path.exists():
        return
    rows = ",\n".join(f'    "{k}": "../textures/{v}"' for k, v in maps.items())
    path.write_text(f'// {comment}\n{{\n  "maps": {{\n{rows}\n  }}\n}}\n', encoding="ascii", newline="\r\n")
    print(f"  wrote {path.relative_to(ROOT)}")


# ---------------------------------------------------------------- the models

def bake(name: str, build: Path) -> None:
    tris, tex, variants, panel = MODELS[name]
    exe = next((p for p in (build / "model_pack.exe", build / "model_pack") if p.exists()), None)
    if not exe:
        sys.exit("model_pack isn't built")
    work = build / "office"
    work.mkdir(parents=True, exist_ok=True)
    first = f"office_{name}_0" if variants > 1 else f"office_{name}"
    cmd = [str(exe), str(SRC / f"{name}.glb"), f"office_{name}", "--material", first, "--tris", str(tris[0]),
           "--lods", f"{tris[1]},{tris[2]}", "--tex", str(tex), "--ao", "48", "--floor", "--frame", "--chart", "4",
           "--out", (ROOT / "assets" / "models" / f"office_{name}.glb").as_posix(),
           "--maps", (work / first).as_posix(), "--preview", (work / f"{name}.png").as_posix()]
    for k in range(1, variants):
        cmd += ["--variant", str(k), f"office_{name}_{k}"]
    if name in SHEETS:
        cmd += ["--sheets"]
    if name in FLAT:
        cmd += ["--flat", str(FLAT[name])]
    if panel:
        cmd += ["--panel", panel[0], panel[1]]
    r = subprocess.run(cmd, capture_output=True, text=True)
    (work / f"{name}.log").write_text(r.stdout + r.stderr)
    if r.returncode:
        sys.exit(f"{name}: {r.stderr}")
    lost = [float(line.split()[1].rstrip("%")) for line in r.stdout.splitlines() if line.startswith("  lost ")]
    for k, (share, most) in enumerate(zip(lost, LOST_BY.get(name, LOST))):
        if share > most:
            sys.exit(f"{name}: level {k} has lost {share}% of its surface (at most {most}): a panel is gone, or it needs more triangles")
    for line in r.stdout.splitlines():
        if "error" in line or "atlas:" in line or line.startswith(("  lod", "  lost")):
            print("  " + line.strip())


def compress(name: str, build: Path) -> int:
    tex, variants = MODELS[name][1], MODELS[name][2]
    total = 0
    for k in range(variants):
        mat = f"office_{name}_{k}" if variants > 1 else f"office_{name}"
        src, dst = build / "office" / mat, ROOT / "assets" / "textures" / mat
        for m, kind, size in (("albedo", "srgb", tex), ("normal", "normal", min(tex, SMALL)), ("orm", "unorm", min(tex, SMALL))):
            total += write_ktx2(dst / f"{m}.ktx2", kind, fit(read(src / f"{m}.png", kind), size))
        material(mat, f"{WHAT[name]} on the office floors{f', look {k + 1} of {variants}' if variants > 1 else ''}: a model (assets/models/office_{name}.glb), "
                      "baked with its maps by tools/office_pack.py. orm.b is its metalness, not a height.",
                 {m: f"{mat}/{m}.ktx2" for m in ("albedo", "normal", "orm")})
    return total


def lampshade() -> int:
    """The table lamp's shade goes into the game's file as it is, on the maps it came with."""
    data = (SRC / "table_lamp.glb").read_bytes()
    length = struct.unpack_from("<I", data, 12)[0]
    j = json.loads(data[20:20 + length])
    views, blob, total = j["bufferViews"], data[28 + length:], 0
    for k, (m, kind) in enumerate((("albedo", "srgb"), ("orm", "unorm"), ("normal", "normal"))):   # interior_models.py's order
        v = views[j["images"][k]["bufferView"]]
        at = v.get("byteOffset", 0)
        px = fit(read(io.BytesIO(blob[at:at + v["byteLength"]]), kind), SMALL)
        if m == "orm":
            px = np.stack([np.ones_like(px[..., 0]), px[..., 1], px[..., 2]], 2)   # (it has no occlusion of its own)
        total += write_ktx2(ROOT / "assets" / "textures" / "office_lampshade" / f"{m}.ktx2", kind, px)
    material("office_lampshade", "The shade of a lounge's table lamp, which glows (assets/models/office_table_lamp.glb; tools/office_pack.py).",
             {m: f"office_lampshade/{m}.ktx2" for m in ("albedo", "normal", "orm")})
    return total


# ambientCG's (CC0), chosen by the user: the download's stem, metres an image covers, what it is. A floor has one of them.
CARPETS = [("Carpet016", 1.6, "Flecked wool, beige"), ("Fabric028", 1.2, "Ribbed grey-green weave"), ("Carpet005", 1.4, "Deep pile, white squares on teal")]


def carpets(src: Path) -> int:
    """assets/materials/office_carpet_<n> from the downloads' folder: <src>/<stem>/<stem>_2K-PNG_*.png."""
    total = 0
    for i, (stem, size, what) in enumerate(CARPETS):
        def px(suffix: str, kind: str) -> np.ndarray:
            return fit(read(src / stem / f"{stem}_2K-PNG_{suffix}.png", kind), 1024)
        name, colour, rough = f"office_carpet_{i}", px("Color", "srgb"), px("Roughness", "unorm")[..., 0]
        ao = px("AmbientOcclusion", "unorm")[..., 0] if (src / stem / f"{stem}_2K-PNG_AmbientOcclusion.png").exists() else np.ones_like(rough)
        for m, kind, a in (("albedo", "srgb", colour), ("normal", "normal", px("NormalGL", "normal")), ("orm", "unorm", np.stack([ao, rough, np.zeros_like(rough)], 2))):
            total += write_ktx2(ROOT / "assets" / "textures" / name / f"{m}.ktx2", kind, a)
        mean = ", ".join(f"{v:.3f}" for v in colour.mean((0, 1)))
        path = ROOT / "assets" / "materials" / f"{name}.json"
        if not path.exists():
            rows = ",\n".join(f'    "{m}": "../textures/{name}/{m}.ktx2"' for m in ("albedo", "normal", "orm"))
            path.write_text(f"// {what}: a carpet of the office floors with suspended ceilings, one to a floor (shaders/city/office.glsl, officeCarpet).\n"
                            f"// {stem} (ambientCG, CC0), packed at 1024 by tools/office_pack.py --carpets.\n{{\n  \"maps\": {{\n{rows}\n  }},\n"
                            f'  "tile": {size},                 // metres per image\n  "albedo_mean": [{mean}],\n'
                            f'  "params": [{0.55 if colour.mean() > 0.3 else 0.85}, 1.0]          // how much of its colour years of feet have left; how strongly its normal map bends it\n}}\n', encoding="ascii", newline="\r\n")
            print(f"  wrote {path.relative_to(ROOT)}")
    return total


# ---------------------------------------------------------------- the printed matter

def atlas(files: list, grid: tuple) -> np.ndarray:
    out = np.zeros((grid[1] * CELL, grid[0] * CELL, 3), np.uint8)
    inner = CELL - 2 * MARGIN
    for i, f in enumerate(files):
        px = np.asarray(Image.open(SRC / "textures" / f).convert("RGB").resize((inner, inner), Image.LANCZOS))
        x, y = (i % grid[0]) * CELL, (i // grid[0]) * CELL
        out[y:y + CELL, x:x + CELL] = np.pad(px, ((MARGIN, MARGIN), (MARGIN, MARGIN), (0, 0)), mode="edge")
    return out


def flat(rough: list, grid: tuple) -> np.ndarray:
    a = np.zeros((grid[1] * 16, grid[0] * 16, 3), np.float32)
    a[..., 0] = 1.0
    a[..., 1] = 0.8
    for i, r in enumerate(rough):
        x, y = (i % grid[0]) * 16, (i // grid[0]) * 16
        a[y:y + 16, x:x + 16, 1] = r
    return a


def printed() -> int:
    T = ROOT / "assets" / "textures"
    up = np.zeros((4, 4, 3), np.float32)
    up[..., 2] = 1.0
    n = write_ktx2(T / "office_print" / "flat.ktx2", "normal", up)
    n += write_ktx2(T / "office_print" / "albedo.ktx2", "srgb", SRGB_TO_LINEAR[atlas(PRINT, PRINT_GRID)])
    n += write_ktx2(T / "office_print" / "orm.ktx2", "unorm", flat(PRINT_ROUGH, PRINT_GRID))
    material("office_print", "The office floors' papers, charts and books, a cell each (tools/office_pack.py; src/gen/pmodel.h OFFICE_PRINT_*).",
             {"albedo": "office_print/albedo.ktx2", "normal": "office_print/flat.ktx2", "orm": "office_print/orm.ktx2"})
    n += write_ktx2(T / "office_screen" / "look.ktx2", "srgb", SRGB_TO_LINEAR[atlas(SCREENS, SCREEN_GRID)])
    n += write_ktx2(T / "office_screen" / "glass.ktx2", "srgb", np.full((4, 4, 3), 0.02, np.float32))
    n += write_ktx2(T / "office_screen" / "orm.ktx2", "unorm", np.full((4, 4, 3), (1.0, 0.2, 0.0), np.float32))
    material("office_screen", "A computer's screen: its glass, and what it shows when it is on, a cell each (tools/office_pack.py).",
             {"albedo": "office_screen/glass.ktx2", "normal": "office_print/flat.ktx2", "orm": "office_screen/orm.ktx2", "emissive": "office_screen/look.ktx2"})
    n += write_ktx2(T / "office_rug" / "albedo.ktx2", "srgb", read(SRC / "textures" / "rug_albedo.jpg", "srgb"))
    n += write_ktx2(T / "office_rug" / "normal.ktx2", "normal", read(SRC / "textures" / "rug_normal.jpg", "normal"))
    n += write_ktx2(T / "office_rug" / "orm.ktx2", "unorm", np.full((4, 4, 3), (1.0, 1.0, 0.0), np.float32))
    material("office_rug", "The lounge's rug, whole: 2.8 x 2.2 m (tools/office_pack.py).",
             {m: f"office_rug/{m}.ktx2" for m in ("albedo", "normal", "orm")})
    return n


# ---------------------------------------------------------------- the check

def bounds(path: Path) -> dict:
    data = path.read_bytes()
    length = struct.unpack_from("<I", data, 12)[0]
    j = json.loads(data[20:20 + length])
    out = {}
    for m in j["meshes"]:
        a = j["accessors"][m["primitives"][0]["attributes"]["POSITION"]]
        out[m["name"]] = (np.array(a["min"]), np.array(a["max"]), j["accessors"][m["primitives"][0]["indices"]]["count"] // 3)
    return out


def check() -> int:
    """Each level fills the high-poly model's box: to 3 mm, 1 cm and 3 cm (a pixel at the distance it is drawn from)."""
    bad = 0
    for name in MODELS:
        hi = list(bounds(SRC / f"{name}.glb").values())[0]
        lo = bounds(ROOT / "assets" / "models" / f"office_{name}.glb")
        for k, tol in enumerate((0.003, 0.01, 0.03)):
            mn, mx, tris = lo[f"lod{k}"]
            off = max(np.abs(mn - hi[0]).max(), np.abs(mx - hi[1]).max())
            if off > tol or tris > MODELS[name][0][k] * 1.05:
                print(f"{name} lod{k}: {off * 1000:.1f} mm out (at most {tol * 1000:.0f}), {tris} triangles")
                bad += 1
    print(f"{len(MODELS)} models checked, {bad} levels out")
    return 1 if bad else 0


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--only", help="these models (comma separated; 'print' for the printed matter)")
    ap.add_argument("--maps-only", action="store_true")
    ap.add_argument("--carpets", help="the folder of ambientCG downloads the carpets are made from; nothing else is")
    ap.add_argument("--build", default=str(ROOT / "build"))
    ap.add_argument("--check", action="store_true")
    a = ap.parse_args()
    if a.check:
        return check()
    if a.carpets:
        print(f"{carpets(Path(a.carpets)) / 1e6:.1f} MB of maps")
        return 0
    names = a.only.split(",") if a.only else list(MODELS) + ["print"]
    total = 0
    for name in names:
        print(name, flush=True)
        if name == "print":
            total += printed()
            continue
        if not a.maps_only:
            bake(name, Path(a.build))
        total += compress(name, Path(a.build))
        if name == "table_lamp":
            total += lampshade()
    print(f"{total / 1e6:.1f} MB of maps")
    return check() if not a.only else 0


if __name__ == "__main__":
    sys.exit(main())
