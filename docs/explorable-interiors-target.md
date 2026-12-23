# Explorable interiors: the target

The first building of the explorable interiors (docs/Neoncity-Explorable-Interiors-Roadmap.md, "Initial milestone";
the steps in ~/.claude/plans/explorable-interiors.md), the budgets each step is measured against, and the harness
that measures them. Written at EI0 (2026-12-23); EI8 refines the budgets.

## The tower

| | |
|---|---|
| Building | `52223965`, section 2 (`city_test --tower` names it `52223965/2`), a skyscraper |
| Where | centre (916.2, 343.3), home city frame; 240 m west of the impostor work's capture spot (1139.3, 262) |
| Plate | rectangular, 20.2 x 18.3 m: four faces, four right-angled corners; plates 18.3 and 20.2 m deep |
| Floors | 5 to 57 of 3.74 m (the section's top 222 m up), the ground floor and podium below |
| Impostor floors | 21 at the default share (0.4), 5 to 56; the three the budgets are measured on: **5** (slab 20.8 m), **21** (80.6 m), **51** (192.7 m) |

Chosen by the user from four candidates (2026-12-23): the deepest plain rectangle with 50 floors or more near the
capture spot. Most towers downtown are slender (plates 14-20 m; 213 of 279 impostor sections within 400 m have four
faces), which matters for where EI2 puts the core: a 20 x 18 m plate holds a central core with a ring of office about
6 m deep.

If the city's plan moves it, `city_test --tower 916.2 343.3 views` fails with "no tower"; pick another with
`city_test --tower [X Z [R]]` and update this table.

## The harness

- `city_test --tower [X Z [R]]`: every office tower section with open-plan floors within R (default 250 m) of X Z:
  its outline, plates, floors, and which floors show impostors as the shader picks them (`impostorModule`'s hash at
  share 0.4, and a module that suits a face's plate: `interior_plate_mask`, shared with the renderer).
- `city_test --tower X Z views [FLOOR...]`: the tower at X Z, `view` lines for each floor (default the impostor
  floors nearest 5, 20 and 50) from inside each corner (`in_`), and the first floor from 30 m off each corner
  (`out_`) and each face (`face_`).
- `NeonCity --interior X Z FLOOR [CORNER]`: stands the camera in fly mode 3 m in from both faces of a corner of that
  floor, looking out along the corner's bisector, and logs the tower, the floor and its `--cam`. No floor is built
  yet, so until EI4 the city shows through all of the tower's own glass: the view out's upper bound.
- `tools/interior_capture.py X Z [FLOOR...]`: takes every view at noon and in night rain into
  `build/interior/<label>/`, with `times.csv` of each shot's GPU passes.
- Code: `src/city/towers.c` (`city_towers`, `city_tower_at`, `city_tower_view`), `tests/city_test_tower.c`.

## Budgets

Target (the user, 2026-12-23): **60 fps, 16.7 ms a frame**, at 1600 x 900 with 4x MSAA on the RTX 4080 SUPER, at the
worst views (a corner window, looking out along two faces).

### The view out's upper bound, measured

`--interior` at each corner of floors 5, 21 and 51, noon (dry) and night (rain 0.8), with no floor built: the city
shows through all of the tower's glass, so this is the most the city can cost from inside. GPU ms, the 64-frame
average of `--shot` (`build/interior/ei0/times.csv`):

| Floor (eye) | Noon: frame, city pass | Night: frame, city pass |
|---|---|---|
| 5 (22.5 m) | 5.7-6.9, city 2.4-3.6 | 5.2-6.4, city 2.4-3.7 |
| 21 (82.3 m) | 7.3-**8.2**, city 4.0-5.0 | 6.5-7.8, city 4.0-5.2 |
| 51 (194.4 m) | 6.9-8.1, city 4.8-5.7 | 6.6-7.8, city 4.8-**5.9** |

The city pass grows with height (more of the city in view, fewer roofs hiding it); the rest of the frame (prepass,
shadow rays, proxies 0.5, sky, clouds, post) stays about 2.3 ms. Worst: 8.2 ms a frame, the city 5.9 ms. On floor
50 of the nearer tower `0af54f79` (14 x 17 m) the same view reached 8.0 ms, the city 6.2.

### The budgets

GPU at the worst view, inside 16.7 ms:

| Part | Budget | Today / note |
|---|---|---|
| The city through the glass | 6.0 ms | 5.9 at most with every pane open; the floor drawn first (depth prepass) and portal culling (EI4b) only lower it |
| The rest of today's frame (prepass, shadows, proxies, sky, clouds, post) | 2.5 ms | about 2.3 |
| The floor: shell, glass, fittings, instanced furniture (EI4a/b) | 3.0 ms | |
| DDGI update (EI7) | 1.5 ms | the doc's 1-1.5 ms; sampling it is in the floor's pass |
| The floor's shadow and glass rays (in the TLAS) | 0.5 ms | |
| **GPU total** | **13.5 ms** | 3.2 ms left for the CPU, presentation and frame-to-frame variance |

The lift ride (EI5b, EI6, EI7c), off the main thread:

| Part | Budget | Today / note |
|---|---|---|
| The ride | at least 4 s, at most the shaft's length at 6 m/s (floor 51: about 32 s) | a stall past the floor's readiness is logged, never a hitch |
| Layout of the whole floor (EI1b) | 100 ms | a module plans in 1.6 ms on average, 124 ms at worst (`interior_lab office 2000`, one thread); the tower's floor is about 12 tiles |
| Everything ready: layout, meshes, upload, BLASes, collision, the cubemap's first fill, GI converged | 3 s | inside the shortest ride, with a second to spare |
| The main thread's share | 1 ms a frame | uploads and builds queued, not waited on |

Memory and collision:

| Part | Budget | Note |
|---|---|---|
| The active floor's meshes and instances (GPU) | 64 MB | the furniture's models are shared (EI3), loaded once |
| Its BLASes | 32 MB | |
| DDGI probes | 24 MB | ~3,000 probes: irradiance 8x8 and depth 16x16 with borders, and the rays' scratch (256 a probe) about 6 KB each |
| The outside cubemap (EI6) | 2 MB | radiance and depth, 128 a face |
| Collision for the walker | 0.1 ms a frame (CPU); built in 50 ms | from the layout, as the lobbies' |

## Before: the impostors today

Floor 21 from 30 m off each corner (`out_f21_c0..3`) and each face (`face_f21_k0..3`), noon and night:
`python tools/interior_capture.py 916.2 343.3 21 --label ei0_before --views out_,face_` (16 shots, about 10
minutes). Seven of the eight views see the tower; `face_f21_k1` stands inside the neighbour to its north and sees
only that building's blinds. Floor 5 is too low for these (at 22 m, 30 m out, the neighbours stand in the way or
round the camera), so the before views are taken at 21.

Today each face of floor 21 draws the same module from its own glass (`impostorModule`: one per floor), so where
two faces meet, each shows its own module's furniture in the corner's patch of floor, and an open-plan floor seen
through to the far glass shows the module again from behind. These shots are what EI1c's board puts beside the tiled
floor: the same desks in the same places from every side.

Outside views cost 6.6-8.4 ms a frame (the city 4.0-5.2): the same as the view out from that floor.
