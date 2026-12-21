"""Capture North America's retrofit designs from their panels' cameras (residential roadmap HM10b; HM10b0's harness).

For each design (a sheet's panel: 1 the house as built, 2-6 its retrofit designs; src/gen/home_design.c), runs
`city_test --home --design STYLE N` for its view (home_panel: the nearest house that carries it, built the panel's way
round, from the panel's bearing and eye, as far off as the street allows, the field widened to frame it as the panel
does), takes it with NeonCity.exe --shot --fov --home-design at noon, at dusk (rain 0) and in the rainy night, cuts the
panel's frame out of each (the horizon where the panel has it), and lays out a row: the panel | noon | dusk | night | home_lab
--panel's render from the panel's own camera (nothing in the way). The rows land in build/home/<label>/panel_<style>_<n>.png
with each shot and log beside them, and the view lines in views.txt.

    python tools/panel_capture.py [LABEL] [--only noon|dusk|night] [--designs tripledecker:3,colonial:2,...] [--no-game]

LABEL defaults to "panels". Without --designs, all eighteen (three sheets, six panels). --no-game: the lab's renders and
the views only. Run from the repository's root; the game and the tests run from build/ (their assets sit there).
"""
import os
import re
import subprocess
import sys

from PIL import Image

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
BUILD = os.path.join(ROOT, "build")
SHEETS = {"tripledecker": "North American - Triple-Decker.png",
          "colonial": "North American - Colonial.png",
          "craftsman": "North American - Craftsman.png"}
# the sheets' panels (1536 x 1024: two rows of three)
PANEL_X = [(12, 506), (521, 1014), (1031, 1524)]
PANEL_Y = [(12, 504), (518, 1010)]
LIGHTS = {
    # (tools/home_capture.py's lights, so a panel's row reads beside every other board: noon for the forms, the
    # panels' lit windows at dusk, and the rainy night)
    "noon": ["--utc", "2026-12-23T20:00", "--rain", "0"],
    "dusk": ["--utc", "2026-12-24T01:05", "--rain", "0"],
    "night": ["--utc", "2026-12-24T02:50", "--rain", "0.8"],
}
SHADER_TIME = "30"
CELL = 494   # a cell of the row: the panel's own size


def panel(style, n):
    im = Image.open(os.path.join(ROOT, "docs", "reference", "international-residential", SHEETS[style])).convert("RGB")
    r, c = (n - 1) // 3, (n - 1) % 3
    return im.crop((PANEL_X[c][0], PANEL_Y[r][0], PANEL_X[c][1], PANEL_Y[r][1]))


def view(style, n, log):
    out = subprocess.run([os.path.join(BUILD, "city_test.exe"), "--home", "--design", style, str(n)], cwd=BUILD,
                         capture_output=True, text=True)
    with open(log, "w") as f:
        f.write(out.stdout)
    note, cam = "", None
    for line in out.stdout.splitlines():
        if line.startswith("design "):
            note = line
        if line.startswith("view home_panel --cam"):
            m = re.match(r"view home_panel --cam (\S+) (\S+) (\S+) (\S+) (\S+) --fov (\S+) --crop (\S+) (\S+) (\S+) (\S+)\s*(.*)", line)
            cam = dict(cam=list(m.group(1, 2, 3, 4, 5)), fov=m.group(6), crop=[int(float(v)) for v in m.group(7, 8, 9, 10)],
                       note=m.group(11), line=line)
    return cam, note


def shoot(folder, light, style, n, cam):
    bmp = os.path.join(folder, f"{light}_{style}_{n}.bmp")
    log = os.path.join(folder, f"{light}_{style}_{n}.log")
    args = [os.path.join(BUILD, "NeonCity.exe"), "--cam", *cam["cam"], "--fov", cam["fov"], "--time", SHADER_TIME,
            *LIGHTS[light], "--home-design", style, str(n), "--shot", bmp]
    with open(log, "w") as f:   # never pipe the game's output (it blocks on a full pipe)
        subprocess.run(args, cwd=BUILD, stdout=f, stderr=subprocess.STDOUT)
    if not os.path.exists(bmp):
        print(f"  {light} {style} {n}: no shot (see {log})")
        return None
    im = Image.open(bmp).convert("RGB")
    os.remove(bmp)
    im.save(bmp[:-4] + ".png")
    x, y, w, h = cam["crop"]
    cut = im.crop((x, y, x + w, y + h)).resize((CELL, CELL), Image.LANCZOS)
    cut.save(os.path.join(folder, f"{light}_{style}_{n}_cut.png"))
    print(f"  {light} {style} {n}: ok")
    return cut


def lab(folder, style, n):
    png = os.path.join(folder, f"lab_{style}_{n}.png")
    with open(os.path.join(folder, f"lab_{style}_{n}.txt"), "w") as f:
        subprocess.run([os.path.join(BUILD, "home_lab.exe"), "--panel", style, str(n), png], cwd=BUILD, stdout=f, stderr=subprocess.STDOUT)
    return Image.open(png).convert("RGB").resize((CELL, CELL), Image.LANCZOS) if os.path.exists(png) else None


def main():
    args = sys.argv[1:]
    label, only, game, designs = "panels", None, True, None
    while args:
        a = args.pop(0)
        if a == "--only":
            only = args.pop(0)
        elif a == "--designs":
            designs = [(d.split(":")[0], int(d.split(":")[1])) for d in args.pop(0).split(",")]
        elif a == "--no-game":
            game = False
        else:
            label = a
    if not designs:
        designs = [(s, n) for s in SHEETS for n in range(1, 7)]
    folder = os.path.join(BUILD, "home", label)
    os.makedirs(folder, exist_ok=True)
    lines = []
    for style, n in designs:
        cam, note = view(style, n, os.path.join(folder, f"view_{style}_{n}.txt"))
        print(f"{style} {n}: {cam['line'] if cam else 'no view'}")
        lines.append(f"{style} {n}: {note}\n  {cam['line'] if cam else 'no view'}\n")
        cells = [panel(style, n).resize((CELL, CELL), Image.LANCZOS)]
        for light in LIGHTS:
            cut = None
            if game and cam and (not only or only == light):
                cut = shoot(folder, light, style, n, cam)
            elif os.path.exists(os.path.join(folder, f"{light}_{style}_{n}_cut.png")):
                cut = Image.open(os.path.join(folder, f"{light}_{style}_{n}_cut.png")).convert("RGB")
            cells.append(cut or Image.new("RGB", (CELL, CELL), (20, 20, 20)))
        cells.append(lab(folder, style, n) or Image.new("RGB", (CELL, CELL), (20, 20, 20)))
        row = Image.new("RGB", (CELL * len(cells) + 8 * (len(cells) - 1), CELL), (240, 236, 226))
        for i, c in enumerate(cells):
            row.paste(c, (i * (CELL + 8), 0))
        row.save(os.path.join(folder, f"panel_{style}_{n}.png"))
    with open(os.path.join(folder, "views.txt"), "w") as f:
        f.writelines(lines)


if __name__ == "__main__":
    main()
