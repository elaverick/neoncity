"""The suburb gate (roadmap HM11, docs/residential-target.md "Budgets"): costs at the worst suburban views.

Runs `city_test --home gate` for the views (the densest street, a rise, the air; the inner pockets from the street,
a tower's height and the air), then takes each with NeonCity.exe --shot with the houses on (`--homes near`, the
game's default) and off (`--homes off`), at noon and at night in the rain, each RUNS times (two runs of one build
never match: the gate compares means), and reads the logs: the GPU's time by pass (64-frame average), the chunk
pool and its homes layers' share, the TLAS, the kit, the proxies' pool, the worst hitch.

    python tools/suburb_gate.py [LABEL] [--runs N] [--views V1,V2] [--lights noon,night] [--report]

The shots and logs land in build/home/LABEL/ (default hm11): MODE_LIGHT_VIEW_RUN.log, and a .png of the first run
with the houses on; gate.md is the table (near, off, the difference). --report only reads the logs already there.
Run from the repository's root; NeonCity.exe runs from build/ (its assets sit there).
"""
import json
import os
import re
import statistics
import subprocess
import sys

from PIL import Image

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
BUILD = os.path.join(ROOT, "build")
LIGHTS = {
    "noon": ["--utc", "2026-12-23T20:00", "--rain", "0"],
    "night": ["--utc", "2026-12-24T02:50", "--rain", "0.8"],
}
MODES = {"near": [], "off": ["--homes", "off"]}
SHADER_TIME = "30"
# The pocket views are for the look (the user's review): their costs at noon only, one run, and their shots at night too.
POCKET_LIGHTS = ("noon", "night")


def views():
    out = subprocess.run([os.path.join(BUILD, "city_test.exe"), "--home", "gate"], cwd=BUILD, capture_output=True, text=True)
    found, notes = {}, {}
    for line in out.stdout.splitlines():
        if line.startswith("view ") and "--cam" in line:
            name, cam = line[5:].split(" --cam ")
            found[name] = cam.split()[:5]
            notes[name] = cam.split("(", 1)[1].rstrip(")") if "(" in cam else ""
    return found, notes, out.stdout


def shoot(folder, mode, light, name, cam, run, keep):
    stem = f"{mode}_{light}_{name}_{run}"
    bmp, log = os.path.join(folder, stem + ".bmp"), os.path.join(folder, stem + ".log")
    args = [os.path.join(BUILD, "NeonCity.exe"), "--cam", *cam, "--time", SHADER_TIME, *LIGHTS[light], *MODES[mode], "--shot", bmp]
    with open(log, "w") as f:   # never pipe the game's output (it blocks on a full pipe)
        subprocess.run(args, cwd=BUILD, stdout=f, stderr=subprocess.STDOUT)
    if os.path.exists(bmp):
        if keep:
            Image.open(bmp).convert("RGB").save(os.path.join(folder, f"{mode}_{light}_{name}.png"))
        os.remove(bmp)
        print(f"  {stem}: ok", flush=True)
    else:
        print(f"  {stem}: no shot (see {log})", flush=True)


NUM = r"([-\d.]+)"


def parse(log):
    try:
        t = open(log, errors="replace").read()
    except OSError:
        return None
    r = {}
    m = re.search(r"^GPU \(last 64 frames\) (.*) = " + NUM + " ms", t, re.M)
    if not m:
        return None
    r["gpu"] = float(m.group(2))
    for part in m.group(1).split(", "):
        k, v = part.rsplit(" ", 1)
        r["pass " + k] = float(v)
    m = re.search(r"frame time " + NUM + r" ms \(avg\), drawn chunks (\d+), draws (\d+), resident (\d+), pool (\d+)/(\d+) pages", t)
    if m:
        r["frame"] = float(m.group(1)); r["drawn"] = int(m.group(2)); r["draws"] = int(m.group(3))
        r["resident"] = int(m.group(4)); r["pages"] = int(m.group(5)); r["pagesTotal"] = int(m.group(6))
    m = re.search(r"pool by layer: base (\d+) pages \(" + NUM + r" MB\), homes (\d+) pages \(" + NUM + r" MB\) in (\d+) parts", t)
    if m:
        r["baseMB"] = float(m.group(2)); r["homesMB"] = float(m.group(4)); r["homesParts"] = int(m.group(5))
    m = re.search(r"shadows: (\d+) bottom-level structures \((\d+) MB, \d+ built so far\), (\d+) TLAS instances", t)
    if m:
        r["blas"] = int(m.group(1)); r["blasMB"] = int(m.group(2)); r["tlas"] = int(m.group(3))
    m = re.search(r"kit: library .*?; (\d+) instances offered, drawn L0 (\d+) L1 (\d+) L2 (\d+) \((\d+) triangles, (\d+) draws\); (\d+) TLAS instances", t)
    if m:
        r["kitOffered"] = int(m.group(1)); r["kitDrawn"] = int(m.group(2)) + int(m.group(3)) + int(m.group(4))
        r["kitTris"] = int(m.group(5)); r["kitTlas"] = int(m.group(7))
    m = re.search(r"proxies: (\d+) of (\d+) tiles in range .*?\((\d+) boxes and prisms, (\d+) of (\d+) pages(?:, (\d+) tiles turned away by a full pool so far, (\d+) of those in range now)?\), (\d+) tiles, (\d+) boxes and (\d+) house prisms drawn", t)
    if m:
        r["pxReady"] = int(m.group(1)); r["pxInRange"] = int(m.group(2)); r["pxBoxes"] = int(m.group(3))
        r["pxPages"] = int(m.group(4)); r["pxPagesTotal"] = int(m.group(5))
        r["pxTurned"] = int(m.group(6) or 0); r["pxTurnedNow"] = int(m.group(7) or 0)
        r["pxPrisms"] = int(m.group(10))
    hitches = [float(h) for h in re.findall(r"^hitch " + NUM + " ms", t, re.M)]
    r["hitch"] = max(hitches) if hitches else 0.0
    m = re.search(r"camera \(" + NUM + ", " + NUM + ", " + NUM + r"\)", t)
    if m:
        r["camera"] = [float(m.group(i)) for i in (1, 2, 3)]
    return r


def mean_of(rs, key):
    v = [x[key] for x in rs if x and key in x]
    return statistics.mean(v) if v else None


def report(folder, names, notes, runs):
    rows, data = [], {}
    keys = ["gpu", "pass city", "pass kit", "pass proxies", "pass prepass", "pass shadow rays", "pass shadow filter"]
    for name in names:
        for light in LIGHTS:
            per = {}
            for mode in MODES:
                rs = [parse(os.path.join(folder, f"{mode}_{light}_{name}_{k}.log")) for k in range(runs)]
                rs = [x for x in rs if x]
                if rs:
                    per[mode] = rs
            if "near" not in per:
                continue
            data[f"{light}_{name}"] = per
            near, off = per["near"], per.get("off", [])
            def cell(key, fmt="%.2f"):
                a, b = mean_of(near, key), mean_of(off, key) if off else None
                if a is None:
                    return "-"
                if b is None:
                    return fmt % a
                return (fmt % a) + " (" + ("%+.2f" % (a - b) if "f" in fmt else "%+d" % round(a - b)) + ")"
            spread = ""
            g = [x["gpu"] for x in near]
            if len(g) > 1:
                spread = " ±%.2f" % ((max(g) - min(g)) / 2)
            rows.append([f"{light} {name}", cell("gpu") + spread, cell("pass city"), cell("pass kit"), cell("pass proxies"),
                         cell("pass prepass"), cell("pass shadow rays"), cell("pages", "%d"), cell("homesMB", "%.0f"),
                         cell("baseMB", "%.0f"), cell("tlas", "%d"), cell("kitTlas", "%d"), cell("pxPages", "%d"),
                         cell("pxTurned", "%d"), cell("pxPrisms", "%d"), cell("hitch", "%.0f")])
    head = ["view", "GPU ms", "city", "kit", "proxies", "prepass", "shadow rays", "pool pages", "homes MB", "base MB",
            "TLAS", "kit TLAS", "proxy pages", "proxy tiles turned away", "house prisms", "worst hitch ms"]
    md = ["# The suburb gate (HM11)", "", "Means over the runs with the houses on; in brackets the difference from `--homes off`. "
          "The pool holds 4300 pages (504 MB); the proxies' pool 24576 pages (20480 before HM11).", ""]
    md.append("| " + " | ".join(head) + " |")
    md.append("|" + "---|" * len(head))
    for r in rows:
        md.append("| " + " | ".join(r) + " |")
    md += ["", "## The views", ""] + [f"- **{n}**: {notes.get(n, '')}" for n in names]
    open(os.path.join(folder, "gate.md"), "w").write("\n".join(md) + "\n")
    json.dump(data, open(os.path.join(folder, "gate.json"), "w"), indent=1)
    print("\n".join(md))


def main():
    args = sys.argv[1:]
    label, runs, pick, lights, only_report = "hm11", 2, None, list(LIGHTS), False
    while args:
        a = args.pop(0)
        if a == "--runs":
            runs = int(args.pop(0))
        elif a == "--views":
            pick = args.pop(0).split(",")
        elif a == "--lights":
            lights = args.pop(0).split(",")
        elif a == "--report":
            only_report = True
        else:
            label = a
    folder = os.path.join(BUILD, "home", label)
    os.makedirs(folder, exist_ok=True)
    v, notes, survey = views()
    open(os.path.join(folder, "gate_survey.txt"), "w").write(survey)
    if pick:
        v = {k: c for k, c in v.items() if k in pick}
    if not only_report:
        print(f"{len(v)} views: {', '.join(v)}", flush=True)
        for name, cam in v.items():
            pocket = "pocket" in name
            for light in lights:
                for mode in MODES:
                    if pocket and (mode == "off" and light != "noon"):
                        continue
                    n = 1 if pocket else runs
                    for k in range(n):
                        shoot(folder, mode, light, name, cam, k, keep=(k == 0 and (mode == "near" or not pocket)))
    report(folder, list(v), notes, runs)


if __name__ == "__main__":
    main()
