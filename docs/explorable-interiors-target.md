# Explorable interiors: the target

The first building of the explorable interiors (docs/Neoncity-Explorable-Interiors-Roadmap.md, "Initial milestone";
the steps in ~/.claude/plans/explorable-interiors.md), the budgets each step is measured against, and the harness
that measures them. Written at EI0 (2026-12-23). The first building passed its gate at EI8 (2026-12-27: "The gate"), which also refined the budgets.

## The tower

| | |
|---|---|
| Building | `b2796419`, section 2 (`city_test --tower` names it `b2796419/2`), a skyscraper |
| Where | centre (826.4, 727.7), home city frame; 560 m south-west of the impostor work's capture spot (1139.3, 262) |
| Plate | 18.4 x 20.3 m, its corners cut 2.4 m; the core in the middle, 6.4 x 8.2 m, a ring of 6 m round it, drawn from tiles |
| Floors | 5 to 98 of 3.47 m (the section's top 355 m up), the lobby and podium below |
| To visit | 34 at the default share (0.4), 5 to 98, by two lifts; the views are taken on **5** (slab 17.6 m), **49** (170.3 m), **96** (333.4 m) |

Chosen by the user at EI2 (2026-12-24). The first target, `52223965/2` at (916.2, 343.3), a plain rectangle of 20.2 x 18.3 m with
floors 5 to 57, turned out to have shops on the ground and no lobby, so no way in. What was measured or shot before EI2 is of
that one, below.

If the city's plan moves it, `city_test --tower 826.4 727.7 visit` fails with "no tower"; pick another with
`city_test --visits [R [X Z [FLOORS]]]` and update this table.

## The harness

- `city_test --tower [X Z [R]]`: every office tower section with open-plan floors within R (default 250 m) of X Z:
  its outline, plates, floors, and which floors show impostors as the shader picks them (`impostorModule`'s hash at
  share 0.4, and a module that suits a face's plate: `interior_plate_mask`, shared with the renderer).
- `city_test --tower X Z views [FLOOR...]`: the tower at X Z, `view` lines for each floor (default the impostor
  floors nearest 5, 20 and 50) from inside each corner (`in_`), and the first floor from 30 m off each corner
  (`out_`) and each face (`face_`).
- `NeonCity --interior X Z FLOOR [CORNER]`: builds that floor and stands on it, to walk round, where its lifts let you
  out or 3 m in from both faces of a corner, looking out along the corner's bisector; logs the tower, the floor, its
  `--cam` and, on a `--shot`, what the floor holds. With `--cam` the floor is built and the camera is put elsewhere
  (the views above).
  - `NEONCITY_OFFICE_PORTALS=0`: the city isn't culled to the floor's windows, to compare (EI4b).
  - `NEONCITY_OFFICE_STATE=0` to `3`: its lights lit, in that state (after hours, late, cleaners, screens), and its
    impostor's with them.
  - `NEONCITY_CHANGE_VIEWS=N`: at most N of the change floors drawn from outside, 0 for none; `NEONCITY_CHANGE_TELL=1`: how many are laid out, on the console (EI9d).
  - `NEONCITY_OFFICE_OPEN=1`: leaves out that floor's band of the tower's facade, to look at the floor from outside
    beside its impostor.
- `NeonCity --lift X Z FLOOR [STAGE]`: walks in from the pavement by the tower's doors, goes by lift to FLOOR, on to another floor, to FLOOR again and down, and walks out
  again, changing lifts on the way if the tower's are changed under FLOOR (EI9c2), by script but by the same keys and steps as anyone (EI5a, EI8), and says whether it got there, whether FLOOR was the same to the bit the second time, and what each ride
  waited for (EI5b); with `--shot`, STAGE 1-14 is where it stops for the picture (`src/app/lifts.h`; 10 on the pavement, 11 in the
  doorway, 12 out on the change floor, 13 before the lifts that go on, 14 their panel). The way in is found on a 0.1 m grid of where the walker can stand (`src/app/walk_route.c`).
  - `NEONCITY_OFFICE_SLOW=S`: holds each floor's laying out up S seconds, to see a ride wait for it.
- `NEONCITY_OUTSIDE=0`: no outside cube, the shaders' stand-in for the city in its place; `=2`: the cube shown in the windows, to hold against the city (EI6).
- `--probedebug [balls]` or F10: the light probes' views ("The bounced light", EI7a). To try them:
  - `NEONCITY_PROBES=0`: the floor and the cars lit by the stand-in there is for them without ray tracing, to compare; `=2`: by the probes, but the city sends them nothing.
  - `NEONCITY_PROBE_CHECK=N`: held against N frames of traced paths, and what came of it printed; `NEONCITY_PROBE_POINTS=FILE` lists every point; `NEONCITY_PROBE_SETTLE=M`: as they are M frames after they begin to gather.
  - `NEONCITY_OFFICE_ROOM=1` or `2`: a closed room on the floor, dark or lit; `NEONCITY_PROBE_SHARE=S`: a settled frame's share.
  - `NEONCITY_DECK_DOWN=M`: every city's cloud deck hung M metres lower (2500 puts all of Los Angeles's towers over it), for the sun and the moon on a floor.
- `interior_lab banks [R [X Z [DIR ID...]]]`: every tower's lifts planned as banks and a change of lifts, checked and counted; DIR: the
  towers named written there as JSON, and floors of each bank as SVGs ("Banks and the change of lifts", EI9a).
- `city_test --legs`: the lifts' legs, and the way over several of them (EI5a).
- `city_test --tower-facades X Z R`: every facade of the towers there says the same of the floors behind it as the city does: plate, core, hall, plant and change (EI1c, EI9c2).
- `interior_bake --parts [--only NAME]`: the floor the game builds against the scenes the baker does (EI4a).
- `interior_bake --match [--only NAME] [--out DIR] [--quick]`: the baked pictures against whole floors ("The bakes against the floor", EI1d).
- `interior_bake --floor SPEC --beauty X,Z,YAW,PITCH,Y --image PNG`: a path-traced still in a whole floor, the reference for its light (EI1d).
- `tools/interior_light.py`: the floor's light in the game against that reference, by kind of surface and view, within the limits (EI7c); `NEONCITY_LENS=0` leaves the lens's bloom, grain and vignette out of a capture.
- `tools/interior_gate.py [--parts trip,sides,costs]`: the gate itself ("The gate", EI8): the trip, the impostor against the floor from every side, and the worst views' costs.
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

That is the first target, before the floors were tiled. The new one (2026-12-24, night rain, 1600 x 900, one run) costs no more:
floor 49, 6.7-7.6 ms a frame, the city 4.9-5.9; floor 96, 5.6-6.7, the city 4.1-5.1.

### The budgets

GPU at the worst view, inside 16.7 ms. Refined at EI8 from what the whole thing measures: the floor from 3.0 ms to 2.5 and the probes from 1.5 to 0.5,
which gives the outside cube 1.5 of its own; the total is the same. The rooms (RM4) have the floor's 2.5 to fit in.

| Part | Budget | Today / note |
|---|---|---|
| The city through the glass | 6.0 ms | 2.3-4.4 looking out; **over at a window looking down from floor 49: 7.4** (EI8; the frame is 11.3 there) |
| The rest of today's frame (prepass, shadows, proxies, sky, clouds, post) | 2.5 ms | about 2.3 |
| The floor: shell, glass, fittings, instanced furniture (EI4a/b), and reading the probes | 2.5 ms | 0.7-1.3 |
| DDGI update (EI7) | 0.5 ms | 0.06 on the target tower, 0.17-0.27 on the biggest floor; about 0.5 more in the floor's and the glass's passes to read them |
| The floor's shadow and glass rays (in the TLAS) | 0.5 ms | 0.1-0.35; up to 0.7 with a desk filling the view. The filter takes 0.6-0.8 more, which is in no row |
| The outside cube (EI6), a face a frame | 1.5 ms | 1.1-1.2, 1.4-1.5 on the biggest floor |
| **GPU total** | **13.5 ms** | 3.2 ms left for the CPU, presentation and frame-to-frame variance |

The lift ride (EI5b, EI6, EI7c), off the main thread:

| Part | Budget | Today / note |
|---|---|---|
| The ride | at least 4 s | 6 to 14 s by the height (EI5a); a stall past that is logged, never a hitch. Measured in "The lifts" (EI5b) |
| Layout of the whole floor (EI1b) | 100 ms | a module plans in 1.6 ms on average, 124 ms at worst (`interior_lab office 2000`, one thread); the tower's floor is about 12 tiles |
| Everything ready: layout, meshes, upload, BLASes, collision, the cubemap's first fill, GI converged | 3 s | inside the shortest ride, with a second to spare |
| The main thread's share | 1 ms a frame | uploads and builds queued, not waited on |

Memory and collision:

| Part | Budget | Note |
|---|---|---|
| The active floor's meshes and instances (GPU) | 64 MB | the furniture's models are shared (EI3), loaded once: 134 MB of textures and about 3 MB of meshes |
| Its BLASes | 32 MB | |
| DDGI probes | 24 MB | 15.8 MB (EI7c): room for 4,224 probes, irradiance 8x8 and depth 16x16 with borders, the rays' scratch (128 a probe) and their TLAS |
| The outside cubemap (EI6) | 2 MB | radiance and depth, 128 a face: 0.8 MB; what a face is drawn in takes about 6 MB more |
| Collision for the walker | 0.1 ms a frame (CPU); built in 50 ms | from the layout, as the lobbies'. EI8: 0.007 ms on a floor, 0.06 in the lobby and on the street (0.3-0.4 at most) |

## The tiled floor

EI1b (2026-12-23), the cores' places EI1c2a (2026-12-24). A tower's impostor floor is assembled from the catalogue's
modules placed as tiles, by rules the CPU and the GPU share. Every point of the floor belongs to one tile, so it is the same floor from any side of the
building. The facades draw it on every plate that has tiles ("Drawn from tiles" below); EI4a gives it to the explorable
floor.

**The plan of a floor.** A ring of office round a core. Behind each face the ring is 4.5, 6 or 8 m deep, which is exactly
the depth its modules are made at; the core takes what is left, so nothing is stretched into the building. Where the core
is in the middle the ring is the same all round, the deepest that leaves the core at least 2.8, 3.6 or 4.6 m. The target tower's plate, 18.4 x 20.3 m, gets the 6 m ring and a core of 6.4 x 8.2 m, the
same on every floor.

| Tile | Where | Seen through |
|---|---|---|
| corner | at each corner the core leaves: a square of the ring, or 8 x 4.5 m where a deep side meets a shallow one; it stays clear of a cut corner | both its faces: one module, from its z = 0 or its x = 0 |
| edge | 1, 2 or 3 bays of 3.1 m (3.6 in the 8 m ring) between the corners, the core's wall behind | its face |
| hall | the edge tile the lifts open on, in the middle of a long face, at the same place on every floor | its face |
| through | round a core in the middle, on plates long enough, six floors in ten open 2 to 4 bays beside the core from glass to glass: one of five existing through modules | both long faces: one module, from its front or its back |

**Where the core stands.** Picked once for a tower, the same on every floor of a section, and carried up and down through the
sections stacked on it. `BSection.core` holds it: a scheme and a face.

| Place | Rings | Downtown (plates tiled) |
|---|---|---|
| in the middle | one depth all round; along a plate long enough for an open stretch the lifts stand towards one end | 46% |
| off the middle | 8 m on one side, 4.5 on the rest; or 8 m on two sides, 4.5 on the other two | 20% |
| against a face | 4.5, 6 or 8 m on the other three; or 8 m across from it and 4.5 beside it; or the other way about | 32% |
| in a corner, against two faces | 4.5, 6 or 8 m on the other two; or 8 on one and 4.5 on the other | 3% |

- **The choice** (`src/gen/building_core.c`). The tallest section of a stack draws a place by the building's seed (46, 17, 26 and
  11 in a hundred), then the scheme and face that leave the core nearest 19% of the plate (5 to 36%, no longer than 3.4
  times its width). A face on a street or over the front door counts against it. If no such place fits, another is taken:
  corners fit few plates, because the rings stop at 8 m, and most of those drawn end up elsewhere. The sections above and
  below then take the place that keeps their core over, or under, that one's. Of 1,398 sections stacked on another
  in the 2 km square round the spawn, 84% have their core wholly over the one below, and 96% of the cores' area is. A place
  that couldn't come down to the ground is the last to be taken (EI2): one that stands past a section below, or in the front door's
  way, or with less than 3.2 m of lobby before its lifts.
- **Beside a core on a face** stand two corner tiles, whose one inner side is then the core's flank. They are turned so
  the core shuts off their z end, where every corner tile's seats can still be reached (`floor_tiles.c` checks it). A floor
  with a core on a face has fewer tiles, so all its corners but one have desks (in a corner: all).
- **Its glass is black** (the user's call): blank back-painted panels, on every floor of the section, with no room, window or light
  behind. Only the bays over the core's own stretch, not the whole side (the user, 2026-12-24, from both in the game: it
  reads as a lift shaft, where a whole black side all but disappears at night). Later, glass there to see the lift cars through.
- **The deep modules** (`core12_open`, `core12_collab`, `core16_lanes`) are left out. A front 12 or 16 m deep would fit about
  a third of the plates, but it has no corner tiles: both its ends would be glass, each cut of each module baked from both
  ends as a window, and the core would take the whole length of the side. The 8 m rings serve those plates.

**What a face's length leaves over.** Whole bays first; up to 2.5 m more (3 in the 8 m ring) goes into the aisles beside
the two corner tiles; the little left stretches the edge tiles along the wall, by -10% to +8%.

**Joins.** A tile keeps half an aisle clear at each end and a corridor 1.25 m wide along the core, so any two stand side by
side; the main duct, the tray and the pipes overhead run at the same place in every tile of a depth. The older modules
that repeat (through, and `core8_exec` in the 8 m ring) are cut down the middle of the lane beside a column line, where
nothing stands. How far each can be stretched and still be walked round is measured when the table is built.

**Variety.** Each place round the ring takes the next of its modules on the next floor, from a start of its own, with its own
mirror; no two running are alike, and every other tile is one with desks. Each floor has one light state, by the hour
(`officeStates`), and every tile is baked in all of them. On a late shift the hall and 45 tiles in a hundred are at work, and the
others are dark but for their screens (`otTileState`).

**Which plates.** Nearly all (EI1c3, "The other shapes" below): rectangles with square or cut corners, L, T, U, cross and
courtyard plates, and round ones of 12 and 16 sides.

- `src/office/tile_rules.h`: which tile lies where, one source compiled as C and as GLSL. All its choices are in whole
  sixteenths of a metre. `interior_bake --test` (ctest `bake_test`) runs both over 10,000 floors, two in three with the core
  off the middle: 40,000 places, none chosen otherwise by the GPU, each within 0.01 mm.
- `src/gen/building_core.c`: where each section's core stands. `building_lab` prints the mix and how the stacks line up; `interior_lab cores` checks the lobbies.
- `src/office/floor_tiles.c`: plans the modules (0.3 s, once), builds the rules' table, reads an outline as a plate, lays a
  floor out (a few microseconds, against the 100 ms budgeted) and checks it (`office_validate`): each point one tile's and
  the same place in it from every face that sees it; no two tiles' things overlapping; 0.8 m aisles all round; every seat,
  door and room reached from the lifts; a desk for each 60 m2 at least.
- `assets/interiors/catalogue.json`: 44 ring tiles beside the 12 modules drawn today, planned by the same generator
  (`FloorParams.tile`), three of them the uneven corners (`"wide"`), and six of the 12 are tiles too (`"in_rings"`: `core8_exec` as an edge of the 8 m
  ring, five through modules for the open stretches; `through8_lounge`, `through24_core` and `through32_open` fitted next to no floor
  and aren't). They replace the two corner modules of IM5, which had
  the core's wall running out to the side glass.
- `interior_lab floors [plates] [floors each] [out_dir] [svgs]` (ctest `office_tiles`): made-up plates.
  `city_test --floors [towers] [out_dir] [svgs]`: the city's own. `city_test --tower X Z plan DIR FLOOR...`: one tower's
  floors, their tiles listed face by face and drawn.

**Measured** on the 1,000 office towers nearest the capture spot (675 m round it), 7,087 impostor floors:

| | |
|---|---|
| Floors tiled | 6,235 (88%; 81% before cores could stand against a face), all sound but two of one tower's, which have 4 and 5 desks for their 312 m2 (since EI4a's layouts) |
| Left without tiles | 420 (6%) too thin, 432 (6%) not a rectangle |
| A floor | 8 tiles, 17 desks, 17 m2 of ring a desk; the core 19% of the plate; 620 floors open from glass to glass |
| Rings (a plate may have two) | 4.5 m on 552 plates, 6 m on 163, 8 m on 407 |
| The same picture again on the same face of a tower | half the tiles have none within 20 m; a quarter have one within 8 m, two floors up or down |

### The other shapes

EI1c3 (2026-12-25). `city_test --plates FILE.csv` lists every tower section with impostor floors in 24 cities and round the
capture spot: 198,534 floors, of which 30,588 (15%) had no tiles. Now 29,249 of those are tiled whole, 146 in part and 1,193 (0.6%) not.

| Plate | How it is laid out |
|---|---|
| thin (under 9 m, or under 11.8 m both ways) | a fourth ring, 3.5 m deep, with tiles of its own (`ring3_*`); a long one is two compartments, a wall between them |
| corners cut deep | the same tiles, fewer of them where the cut takes a corner's place |
| L, T, U, cross, courtyard | cut into rectangles, each a compartment with a core of its own and a blank fire wall (a party wall) where two meet |
| 12 and 16 sides | the rectangle's four sides and rings, and corner tiles with the plate's facets for their glass (`drum4_*`, `drum6_*`, `drum8_*`) |

- `otSite` (`tile_rules.h`) turns a facade's code and its three widths into the plate's shape, `otPartyAt` says where a compartment's blank walls
  are, and `office_site` (`floor_plate.c`) makes the code from an outline. Codes past 52 say the shape; what more the corners need rides
  in the normal's y, which a wall doesn't use.
- These plates' cores are placed by the rules alone (`OT_AUTO`), not by `building_core.c`, so their lobbies have no core and they can't be entered yet.
- Where a plate has no whole bay for the lifts there is no hall tile; the lift doors then open on an edge tile, or aren't seen.
- Left with one module a face: stretched round plates, compartments under 7 m with no wall to share, U plates with arms over 14.9 m or a base over
  15.9 m, and thin plates with corners cut over 2.25 m. Beside another compartment such a picture ends at the wall between them
  (`partyWall`, `shaders/city/impostors.glsl`), which is drawn as the tiled side draws it.
- `interior_lab floors` lays out 100 plates of each shape; `city_test --tower-facades X Z R` reads every facade of a real city's towers back as the shader does.

**What the other shapes cost** (2026-12-26; night rain, 1600 x 900, means of three runs a side by turns). The city pass in GPU ms:

| View | Before | Now |
|---|---|---|
| The worst view out, floor 51, corner 1 | 5.40 | 6.50 |
| IM's street view (about 200 chunks in, against 160) | 4.18 | 5.69 |
| A T tower, `--cam 1371 533 -162.1 0 22` | 4.40 | 5.52 |
| A 12-sided tower, `--cam 1022 -194.6 -113.5 -4 51.8` | 4.50 | 5.99 |

With the new shader and only the old tiles the last reads 5.90 and the street 4.67, so a good part is the shader's own, on every floor. The bases
take 2.17 GB on the GPU (236 modules; 1.71 before). The 86 tiers took 1 h 23 min to bake and are 1.1 GB of LFS.

## The lobby's core

EI2 (2026-12-24). A tower whose floors are laid out round a core has the same core in its lobby. The lifts its floors open on
are the lobby's own, door over door, so EI5a's cars run straight up. EI9b1 (2026-12-27) brought all of its banks down, a hall before each wall they open in; EI9b2 (2026-12-27) those of its podium,
setbacks and crown too.

**The lifts.** `office_hall` (`src/office/floor_plate.c`) says where a plate's hall tile has its one or two lifts, without the
catalogue; `bsec_core` (`src/gen/building_core.c`) puts them, and the core's corners, in the building's frame; `bsec_banks` gives each bank's place and floors.

**The lobby** (`src/gen/interior_core.c`). In place of the step that looks for a good spot for a core:
- The planning grid moves back up to half a metre, so that the wall the lifts open in and the middle of the pair fall on its lines. The
  doors are drawn where the floors have them, not in the middle of their cells.
- The banks' lifts go first, then one or two stairs in what is left of the core, and risers fill the rest. There are no other lifts: every door in the lobby opens.
- Each wall that lifts open in has a hall of its own. Banks that open the same way within 2.5 m of each other share one.
- **The banks of what stands on the tower and under it** (EI9b2) stand where their own floors have them, not in the core's wall. Those that come down inside the core
  have their doors back in it, in an alcove of the hall; a podium's stand in the core, part out of it, or in a block beside it. Slits up to 1.5 m wide between such a
  block and the core are walled up (`fill_slits`). One that has no place is left out and the rest laid out again (13 sections, 21 impostor floors, in 1 km). If no layout can be made
  with every bank, the lobby keeps the tower's own, then its lowest alone, and the floors of the rest can't be visited.
- Over each bank a lit sign has the floors it goes to (`emit_bank_signs`).
- A core too small for a stair has it standing against its side, in the lobby only (one in four), or, if there is no room there either, against the outer wall nearest.
- The hall lies before the lifts, 2.5 to 4 m deep. Gates, desk, rooms and furniture are planned round it as before.
- Drums that would turn into the core give way to sliding doors, and the ceiling's lights take the grid that
  hangs the most of them in the ring round the core.
- **The gates**: speed gates before every hall or before none, so in a lobby that has them no lift is reached without passing them (the user, 2026-12-27). They stand up to 3 m out
  from the hall, or on its own edge where there is no room, two lanes and a wide gate or more, one at the least. `interior_lab cores` checks it by walking the lobby with the gates shut.
  Of 9,570 lobbies with working lifts 82% have them (85% before the podiums' lifts came down, 27% before EI9b1): all sizes are tried now, not only the larger, and a lobby that is to have them is planned again until they fit
  (`GATE_ATTEMPTS`), then without. People can get about before them: every line of gates is reached from the entrance by a way 1.5 m wide that passes no others (`gates_leave_room`).
- **Their cabinets** all stand within the opening of the barrier, the outer two flush with its ends (`gate_line`), and one beside a lift stops short of its casing. The barrier's rails tile their corners,
  stop where a cabinet begins, and share one post where runs meet (`rail_end`), so none lies in another's faces. `ZF_ALL=1 city_test --zfight X Z R` lists every pair of faces that do.
- If no layout can be made round it, the lobby places a core of its own as it always did, and the tower can't be visited.

**Which section.** Each stack's tallest section brings its lifts down (`bgen_ground_cores`; a twin's two towers both do). The banks of
the podium under it and the setbacks and crown on it come with it (`bsec_lifts`): `ICore.sec` has the section each lift goes to, `ICore.bank` which of that section's banks it is.

**Which towers can be visited** (`city_visit`, `src/city/towers.c`; `city_visits` for every section of a building at once): those with a lobby that has their lifts. A `CityVisit` has
everything a visit is made from: an identity (its seed, section and place, the same whenever it is met), the outline, section and core
its floors are generated from, the lifts, and the floors they stop at: that section's impostor floors, less any a podium atrium
opens through. `city_test --tower X Z visit [DIR]` prints it and draws the lobby and a floor in one frame; `city_test --visits`
counts them:

| Sections with impostor floors, 1 km round the capture spot | Sections | Impostor floors |
|---|---|---|
| can be visited | 755 | 5,324 (4,886 before EI9b2) |
| no lobby: shops on the ground | 555 | 3,835 |
| no core: a round, L, T, U or thin plate | 147 | 836 |
| no lift could be brought to it: 20 setbacks and crowns, 36 podiums and what else lies under the tallest section, 4 others | 60 | 105 |
| the lobby could not be laid out round the core | 33 | 211 |
| the lobby has no room for its lifts | 13 | 21 |
| a podium atrium takes its impostor floors | 2 | 2 |

**Checked** over 10,043 towers (`interior_lab cores`; ctest `lobby_cores` runs 3,000): 9,603 lobbies have their tower's core
(96%; 9,479 before EI9b2), and in every one the lifts of the hall's tile, placed on the plate as the shader
places them, are the lobby's to the millimetre for the first bank, and the core's other sides to a quarter of a metre (half a cell). The other banks, and a twin's second tower, can be up to
0.25 m off, as the grid fits only one: the car makes it up on arrival. 95% of the shafts run down inside the core of every section between;
the rest pass through the ring of a podium's floor. Since EI9b2 that is one shaft in sixteen.

**What of the plate matches the building** (the doc's stage 2): its depth, length and cut corners exactly, and the core. The
tiles' bays don't: a tile is baked 3.1 m a bay, and a facade's bays are 2.4 to 5 m, the building's own. A room's wall can meet the
glass between two mullions, as it does from the street now; EI4b's shell closes it to the glass.

## Banks and the change of lifts

EI9a (2026-12-27, signed off) is the plan: `bgen_lifts` (`src/gen/building_lifts.c`). EI9b built the banks from the lobby and EI9c the change, "As built" below.

**A bank** is one or two lifts with a hall of their own on the plate, wherever a hall's tile can stand (`office_halls`), and a stretch of floors. A
floor shows the doors of its own bank and no other. Moving the hall needs no new bakes. Banks are chosen together: as many as are wanted, pairs over
singles, room for a stair left in the core, and the lowest bank where the lifts are today if it can be. No two banks share a shaft, and
nothing stands within 2.5 m of a bank's doors.

| A tower's top office floor | Banks |
|---|---|
| under 25 floors | one |
| 25 to 59 | two or three, about 22 floors each |
| 60 or higher | up to two to the change, a lift to the change, then up to three from there |

**The change of lifts** is one floor two storeys high, near half way up, over a floor of plant (a tower with none there is given one). The plant takes the
machine rooms of the lifts below and the pits of those above, the stairs cross over on it, and no lift opens there. Only the lifts from the lobby and those that go on
stand on the change floor. Above it the core stays in line with the one below, as real towers' do (the user, 2026-12-27); only where both sets of doors
don't fit on the floor that way, with a walk between them, does it stand elsewhere on the plate. One change a tower, so no trip is more than two rides. Where there is no room for a lift that
goes only to the change, the bank below it goes on up to it. On the floor: a sign over each hall with the floors it serves, a desk, seats at the glass, a coffee
counter, and lavatories behind doors that open (their models are to come from the user before RM1; the lobbies get them then too). No people, no planting.

**What stands on the tower** (setbacks, crowns) has a bank straight up through its core, from the lobby or the change. **What it stands on** (podiums) has one from the
lobby, where the podium's own hall is: in the tower's core if it fits, else in a block beside it, clear of the street door. If something is
missed, the tower's own halls are tried elsewhere to make room. Interchange floors at setbacks, as the doc has them, aren't needed: 84 of the 90 setbacks
within 1.5 km are on towers of under 20 floors.

Measured by `interior_lab banks` (ctest `lift_banks` runs 500 m) over the 621 towers with their lobby within 1.5 km of the capture spot:

| | |
|---|---|
| Towers of 25 to 59 floors with two banks | 49 of 76 (the rest have no room for a second) |
| Towers of 60 or more that change lifts | 70 of 76: the core stays in line in 63 and moves in 7. Moving it wherever that gave more room made it 68, for 133 banks above the change in place of 123 |
| Impostor floors the lifts come to | 5,501; 75 more made way for the change |
| Podiums reached | 263 of 279, 125 by a lift beside the core (247 until EI9b2 let a podium's core move, as a setback's can) |
| Setbacks and crowns reached | 54 of 90: most of the rest are on stepped towers of many short sections, or cores with no room left |
| Those floors laid out with the hall at its bank's place | all of them, one a desk short of the lab's least; it stays |
| A tower's plan | 0.25 ms, 28 at worst: work out once a tower, not once a frame |

**As built** (EI9b, and EI9c2 for the change). `bgen_place_lifts` works the plan out once, with the building, and keeps it in its graph. A tower's lobby has up to three banks of its own, one of them the lift to
the change if it has one. Within 1 km 5,256 impostor floors can be visited, 970 of them past a change of lifts.
- **A floor's hall** stands at its own bank's place, in the game, the facade and the bakes' floor alike: each facade carries it for its floors as one number
  (`OFFICE_HALL_CODE`, in the vertex's `extra`), so a wall is cut where one bank's floors end and the next one's begin.
- **The game works one bank at a time**, the nearest to you; another's button shuts the first one's doors and calls its own. The car's panel has the lobby and its own bank's floors.
- **EI9b2: podiums, setbacks and crowns.** Every bank in the lobby works alike, whichever section it goes to. What each section's lifts stop at is worked out for the whole building
  at once, off the main thread, with one lobby plan. The target tower's crown (100 and 101 on its sign) has a lift of its own.
- **What floors are called** (EI9b2): the first over the ground floor is 1. In the code, the logs and the command lines floors are still counted from 0, so `--lift X Z 49` goes to the floor the
  panel calls 50 (`floor_number`, `src/gen/pmodel.h`). Until then that floor was shown as 49, and the first floor of a podium as 00.
- **What a stretch of facade has behind it** (EI9c2) is in its vertices' `aux`: its section's plant floors by their interval, or that these are plant whatever that says, or the change
  (`src/core/facade_band.h`, shared by C and the shaders). So the walls are cut there as they are at a bank's floors, and the glass, the relief's light, the demand for bakes and the game agree on which floors are
  offices. Where the core stands elsewhere from the change up, the facade carries that place from there. `city_test --tower-facades X Z R` holds every stretch against the city's own answer, floor by floor.

**Still out of reach** once EI9b is built, of about 10,300 impostor floors within 1 km:

| | Impostor floors | |
|---|---|---|
| Towers with shops on the ground | 3,835 | EI9e: an office door between two shops, a small lift lobby behind it; made to suit homes later too |
| Plates with no core: round, L, T, U, thin | 836 | EI11 |
| Lobbies that can't be laid out round their tower's core | 211 | mostly cores turned against the lobby, or in the entrance's way |
| Podiums, setbacks and crowns no lift could be brought to, or with no room in the lobby | 126 | stairs from the next floor (EI10) |

The change floors and their plant take the place of 62 more. The three floors in five that aren't impostors have no layout to visit until EI11.

## The change floor

EI9c1 (signed off 2026-12-28): the floor where a tall tower's lifts are changed, planned, built, lit and walked on. `NeonCity --interior 826.4 727.7 45` opens the target tower's, which its panel calls 46.

**The lifts stop there** (EI9c2). You change by hand: out of one lift, across the floor, call another and pick a floor from its own panel. Nothing carries you across.
- A bank from the lobby that goes on up has the change on its panel, over its own floors if it has any. One that starts there has the change at the foot of its panel and its own floors over it, and
  no other way down: from a high floor you ride to the change and walk back to the lobby's lift.
- Every hall on the change floor works as every hall in the lobby does: the nearest is the one worked, the others' indicators show where their cars stand and their buttons call them. What stands on the tower
  and starts from its change (the target tower's crown) is called there too.
- Two halls can meet at a corner, both in reach from one spot (tower 8a0206c3 at 1619.0, 164.0). E then calls the lift you look at, not the one a few centimetres nearer (`call_meant`).
- `NeonCity --lift X Z FLOOR` with a floor over the change makes the trip that way, six rides in place of four, finding its own way from one hall to the next (`walk_route_to`).
- A tower whose lobby has no room for the lift to the change has nothing over it to visit, as a bank with no room in the lobby has none.

- **The site** is the tower's own (`bsec_change_site`): the plate, the core that goes on up, and each bank that stops there by where its lifts' doors are. `CityTower` carries it to the game.
- **The plan** (`src/office/change_floor.c`, pure C): what is solid is rects filled and rects cut out of them, so a hall can be an alcove in the core and no two walls share a face. The stairs and the lavatory
  go in the core where there is room, else in a block against it. Then the desk in view of the lobby's lifts, the coffee counter with stools by it, a lounge, sofas, benches along the
  glass and columns, each with its floor clear before it. The same tower always gets the same floor; nothing is kept.
- **The build** (`src/office/change_build.c`) is of the office floors' kit (`build_kit.h` has what the two share). Two storeys of the tower's own windows, 6.4 m to the bare slab. Up to 3.2 m the walls are
  clad in the stone of the tower's lobby, and the floor is its lobby's too (`OFFICE_PLAIN_STONE`, `_CLAD`: the lobby's own shader); over a ledge they are bare concrete.
- **Light**: lamps hung in a ring at 4.35 m from trunking under the slab, and a rail of light off the walls at the ledge that washes the concrete and the stone. They are always on.
- **Signs** (`PMK_O_SIGN`): brushed steel with the letters cut out and lit from behind in the lifts' amber. One over each hall with the floors it goes to, a row hung before the lobby's lifts with arrows to the
  others, and one over each door. The hung ones say the same on their backs, arrows turned round, and over them is one that says LOBBY to whoever comes back from the glass, as they hide the one on
  the wall from there. The panes mirror them without their letters (`SIGN_HANGS`): a pane looks what it mirrors up as the eye sees it, so it would show the front where the back should be.
- **The lavatory** is tiled, lit and empty, behind a door that opens with E, stops against you and can't be walked through (`OfficeHinge`, `office_floor_doors`). RM1-RM4's doors can use the same.
  The stairs' door stays shut until EI10.
- **For a floor two storeys high**: the light table has a seventh record at its head (where the upper storey begins and the lower one's windows end), for the rays that ask
  whether they leave by a window; the probes stand in up to six layers.

`interior_lab change` (ctest `change_floors`) plans and builds every one within 1.5 km, 71 of them: all sound, nothing in a lift's way, every place reached from the lobby's lifts, no parts that would flicker,
each rail lighting its wall. They have 12 to 66 seats, 32 on average; 659 parts on average, 996 at most; at most 52 lights and 1,750 probes. Planning takes 2.6 ms (11 at worst), building 0.3.

**From outside** (EI9d, 2026-12-28) it is the floor itself that is drawn, behind the tower's own windows, with all its furniture: the user would not have it lose any. Every one within 600 m is, up to
`CHANGE_VIEWS` (64; downtown has 47 at most).
- **Laid out** by the side worker (`change_views_frame`, `src/app/office_floor.c`): it looks through the chunks near by for towers with a change (`city_change_towers`), nearest first, then plans and builds
  each floor with the code that opens one to walk on. Its parts and lights are kept, less its glass and blinds. The floor that is open is left out: it is drawn as ever.
- **Drawn** by the kit (`chunks_set_far`): a chunk record each with `origin.w` 2 and 32 KB of the light buffer. It casts nothing, no ray meets it, and it has no probes or traced shadows: its light is its table's
  and the stand-in bounce. So it is a little brighter and less glossy than it is to walk on. What the tower's glass lets by tints it (`officeSeenBy`).
- **Seen as the city is** (`office_portals_seen`): by the open floor's windows, and not at all from a lift's shut car. A car rides up through its own tower's: until the user saw it, its slab, shaft
  walls and shut doors came through the car's. `--lift` counts any drawn then and fails (`ChunkStats.farInCar`), so the gate does too; `NEONCITY_OFFICE_PORTALS=0` shows it.
- **The windows**: in a strip that says `BAND_CHANGE` each is a real one (`impostorSeesOut`, `changeDrawn`), at whatever angle, with no blinds or film, and never the black glass before the core.
- **Far off**: it goes over to a glow of its mean colour (`CHANGE_GLOW`) from 510 m to 600. Until then nothing over 0.2 m in radius is dropped however few pixels it covers (`KIT_SEEN_RADIUS`); paper cups go
  at about 120 m and mugs at 80 to 100, at 900 lines. The outside cube has the glow only.
- **Cost** (RTX 4080 SUPER, 1600 x 900): with the most in the camera's view that were found, 26, 92 fps against 94 without (`--cam 1200 -250 232 -30 420`), and 102 against 105 to 110 level with the towers
  (`--cam 1150 -325 216 0 200`); 0.26 ms of it is the main thread's.
- **Not taken**: the furniture baked in pieces. The coffee counter with its wall, three sides in both sizes, came to 31 MB and 2.6 minutes; the set would have been some 0.4 to 0.7 GB, and changed to models as you arrived.

## Drawn from tiles

EI1c1 (2026-12-23) for the 6 m ring, EI1c2b for the rest. On a rectangular plate, its corners square or cut alike, every facade
draws the same floor: the same desks in the same places from any side, seen on through the corner and down the next side of
the ring, or across an open stretch, to the far glass, with the live city beyond it. The other shapes do the same since EI1c3,
each compartment to its own walls. Every ring's bakes are in `assets/interiors` since 2026-12-25. A ring any of whose tiles lacks a side isn't tiled: its plates
fall back to one module a face.

**The plate, from any facade.** Its vertices already carried their own width, the next face's and the previous one's.
`office_facade` (`src/office/floor_plate.c`) makes those three the plate's own, in whole sixteenths of a metre and the
same on every face, and a negative `nrm.w` says so. Its other bits say which faces are cut corners' and where the core stands. The shader gets the plate back with `otFace` and plans the floor with `otPlan`, both in
`tile_rules.h`. The relief on a curtain wall carries the same, so the light on its piers is from the same floor. The test:
`city_test` builds the city round the first tower and reads every such vertex back as the shader does; 144 tower sections
(30 with cut corners) agree with their outlines from every face.

**A tile's sides.** A ray may come into a tile from the one beside it, at any depth, so each is baked on its own:

| Bake | Looks in by | Views | Tiers |
|---|---|---|---|
| `<tile>` | its glass | 5 x 10, 60 degrees either side | base and near |
| `<corner>.left` | a corner's other glass | the same | base and near |
| `<through>.back` | a through module's far glass | the same | base and near |
| `<tile>.left`, `<tile>.right` | an edge or a through tile's two ends, as from a corner down the ring | 3 x 5, 35 degrees either side and 30 up and down | base |
| `<corner>.right`, `<corner>.back` | a corner's two inner ends, as from the ring on the way out | the same | base |

Each bake holds the light in its module's own state (`lint`) and the others that have lights on (`lint_after`, `lint_late`,
`lint_cleaners`; the screens' state needs none, being `ext` alone). Another state is a scene and a capture of its own, whose light goes to the
first's layers by depth (`state_lint`, `tools/interior_bake/catalogue.c`), so everything but the light is shared.
An uneven corner's box differs along x and z (`office_corner_box`): 9.25 x 6 m.

A capture's grid is as wide as the side and wraps: where a view's ray leaves the tile's width it comes in again at the
other edge, as deep as it was (`captureTile`, `shaders/interior/capture.comp`). So one texel holds, one after another in
depth, every line a ray crossing the tile could look up there, whichever way it came in, for no more texels. A 25 cm open
band lies between two edges that aren't each other's neighbour, or a lookup half a texel past the glass would find the
core's wall. A solid the ray starts in is an interval too, coloured as the face it leaves by.

**The trace** (`tilesTrace`, `shaders/city/impostors.glsl`) goes from tile to tile, at most 8, until the ray is stopped or is
out by another face:
- `otTileAt` gives the tile, and its place and mirror. The ray's march starts where it enters (`impMarchSpan`).
- Each tile is read by a side the ray goes in from, of those the most nearly square on to it, if the ray's line crosses that
  side at a height the bake has: so things show the face the ray meets. An edge tile has no back (the core's wall), and a steep
  ray leaving by a corner is past what its inner ends saw; those read the glass's bake backwards.
- Across an open stretch a ray may leave by the far glass, or past the middle into the far side's ring. Between the two rings the
  core, or the wall that shuts the stretch off, stops it; no tile has their faces, so they are coloured as the black glass's back is.
- The modules drawn whole too have floor heights of their own: a tile's height is fitted to its ceiling.
- Where the core stands against a face, no tile has its flank beside the corner tiles, nor what backs the black glass. A ray that
  gets that far sees the wall of a stretch of the same ring (`coreWallAt`), doors, pictures and all.
- The core's walls and lifts are in the tiles. The floor, the ceiling and the core are known planes, so nothing leaks past
  them, whichever views miss. Where all of them miss (more furniture stands in front of the spot, as they look, than a
  texel's three layers hold), its colour comes from a view of the tile's front that looks over it (`tileColourAt`).
- The glass is a real window if the ray misses the core and leaves before it meets a slab, by glass that isn't black
  (`plateSeesOut`), the same test in the prepass and the scene.
- The black glass itself (`coreGlassAt`, `coreGlassShade`) is the facades' on every floor, tiled or not, and the far proxies' too.
- The floor's lights and screens go by the floor alone, not the face, so no side finds it dark that another finds lit.

`NEONCITY_TILES=0` draws every floor the old way, to compare. `NEONCITY_OFFICE_STATE=0` to `3` lights every tiled floor, in that
state, to look at them. `NEONCITY_INTERIORS=<dir>` reads the bakes from `<dir>/interiors`, for trying drafts
(`interior_bake --catalogue --draft --spp 1024 --ext-spp 512 --state-spp 512 --out <dir>/interiors`: about 25 minutes). Copy the catalogue there; never link
the committed bakes into it, or the draft is written through the links.

**Solids that never end.** A capture ray that clips an object's edge was out of it again within the step to its next hit, so the way out went
unseen: about one texel in two thousand says it is solid to the tile's end. The capture ends every solid at its own bounds since the
baker's "ei1cs-solids-1" (EI1c-s): three modules baked both ways had 151 such bright texels over the desks, and none. The bakes of 2026-12-25 are
older, so they are mended as they are read. The partitions' top edge is the brightest thing on a
floor in the level view, so such a texel drew a bright line in the air over the desks. `interior_depth_mend` (`src/render/interior_def.c`)
ends them 0.3 m in as the bakes are read, 0.1 s in all; the slabs, the core, columns, what stands on the floor and what hangs overhead are left as they
are. `interior_bake --check` counts what it finds. The same test in the march cost 2 ms. `material_rules` runs it over every bake.

**The cost of every ring** (EI1c2b, 2026-12-25; night rain, 1600 x 900). The city pass in GPU ms against the build before it, which drew only the
6 m ring from tiles. The two were taken by turns; means of the runs that had streamed in the same chunks, 3 to 10 a side:

| View | Before | Every ring |
|---|---|---|
| The worst view out, floor 51, corner 1 | 6.26 | 6.39 |
| The target tower's view out, floor 49, corner 1 | 5.77 | 5.79 |
| The target tower (6 m ring) from 30 m | 6.17 | 6.21 |
| A 4.5 m ring from 30 m, floor 51 | 7.02 | 7.16 |
| An 8 m ring from 30 m, floor 19 | 3.85 | 4.02 |
| IM's street view | 3.62 | 4.27 |

The worst view out was 5.64-6.00 at EI1c1 and reads 0.3 higher on these days with either build, so it is about its whole budget still. The
street pays most: its floors with 4.5 and 8 m rings were one module a face. A tile more than 55 m off marches one view, not three.

The bases take 1.7 GB on the GPU (176 modules), read in 0.9 s at the start; near tiers are 26 to 100 MB each, at most ten at once. All
252 tiers took 9 h 30 min to bake on the RTX 4080 SUPER, and are 4.1 GB of LFS.

**What the 6 m ring alone cost** (EI1c1). The city pass in GPU ms, tiled floors against the old way (`NEONCITY_TILES=0`), 64-frame averages:

| View | Old | Tiled |
|---|---|---|
| Floor 21 from 30 m, 4 corners and 4 faces, noon and night (`tools/interior_capture.py`, one run each) | 3.67-5.22 | 4.00-5.51; +0.28 on average, +0.46 at most |
| Floor 21 from 12 m off its corners, night (mean of two) | 3.10, 3.44, 3.52, 3.84 | 3.23, 3.62, 3.79, 3.95 |
| Floor 21 from below, 30 degrees up (mean of two) | 3.57 | 3.60 |
| IM's street view, `--cam 1139.3 262 1.7 0 20` (mean of two) | 3.43 | 3.47 |
| The worst view out, floor 51, corner 1, night rain (mean of two) | 5.64 | 6.00 |

The last is the whole of the budget above for the city through the glass, with one ring of three drawn; the frame there is
7.9 ms. The modules take 410 MB on the GPU (185 before), in 0.43 s at the start, and near tiers 34-38 MB each while they are
resident. The 6 m ring's 56 bakes (14 tiles, their sides, two tiers) took 3 h 49 min on the RTX 4080 SUPER and 561 MB of
LFS.

**The cores' places cost nothing measurable** (EI1c2a, 2026-12-24): four of these views taken by turns with the build before,
three times each, came to 0.04 ms less on average, while the same build varied by up to 0.5 ms from run to run. Both builds
read about 0.3 ms higher that day than the table (the worst view out 6.3 ms, against its 6.0), so compare builds side by side,
never with these figures.

## The bakes against the floor

What keeps a tower's impostors, and the floors to be walked on, one and the same (EI1d; the roadmap's "Maintain consistency"). Three tests, all in ctest:

**The hashes agree** (`interior_bake --check`, ctest `interior_catalogue`; no GPU). For each of the 326 baked tiers that are tiles of floors, the
layout's hash in its sidecar must be that of the plan `floor_tiles.c` assembles floors from, and its input hash what the inputs give today, worked out
with the name of the baker that made it: 240 of them are an older baker's, whose bakes are kept on purpose. Every tile a floor can have must be among them.

**The same from every side** (`interior_lab floors`, `city_test --floors`; ctest `office_tiles`). For places all over a floor, rays come in at them
through all four sides and the four corners, by the shader's own rules for finding the tile (`tile_rules.h`). Every ray must come to the same tile, and
the same place in it to 15 cm. Of 640,000 rays on 3,200 floors, the 469,000 that get there past cores and walls all do, 127 mm apart at most: a sixteenth of a metre is the tiles' own rounding.
It found one fault in the game: a ray crossing from one tile to the next rightwards, over an edge that isn't on a whole 1/256 m, looked the same tile
up again and used up all its eight steps there. The step on (`otOnward`) is now one rule for the shader and the test.

**The pictures agree** (`interior_bake --match`, 90 s on the GPU; ctest `interior_match` does one module in nine). For each of the 67 modules a floor
can have, a whole floor with a tile of it is laid out and built as the game builds it (`office_floor`, `office_build`), dressed in the
bakes' models, and captured by the bakes' own capture from the bakes' own views, side by side with the file as the engine reads it. Each
ray is followed through that tile alone, since past it a bake has copies of itself and the floor its neighbours.

| Tolerance, a side of a tile | Allowed | Measured over 230 sides, 9.8 million rays |
|---|---|---|
| Rays that come to something else: over 12 cm + 1.2% of the side's depth apart | 11% | 2.7%; 9.3% at worst (`through24_lanes`) |
| Half the rays within | 3 cm + 0.16% of the depth | 7.3 cm at worst, 32 m deep |
| Colour, on average | 0.05 | 0.013; 0.030 at worst |
| Light, the side as a whole | 1.6 times either way | 0.72 to 1.47 |
| Light on a late shift | 5 times | 4.3 at worst |

- What differs is at the outlines of things, chairs' most: pieces keep their size where their tile is stretched, and a texel is 4 to 6 cm wide.
- A bake is lit by copies of itself. On a late shift a dark room's neighbours may be dark on the floor and never are in its bake: three
  corner rooms' sides are 2 to 4 times as bright as they should be, all of them nearly black.
- How much it notices: with every floor moved sideways by 25 cm, 179 of the 230 sides and 60 of the 67 modules fail; by 10 cm, 76 and 33. What is
  finer than that is for `--parts`, which has every piece's place to 0.01 mm.
- Left out: rays past a bake's layers (0.2%), and 25 cm behind the glass, where only the bakes have glazing bars.

**The reference for the floor's light** (stage 5b). `--floor` traces a whole floor from a camera in it, with the game's layout, finishes, ceiling,
heights and lights, closed to the outside: no city, sun or sky. Finishes are their plain colours, a carpet that of the game's on the whole (EI7c), without the
game's grain, and blinds are solid. Its `.what.pfm` says what each pixel shows. The game logs the `SPEC` when it builds a floor (`--interior`), and the camera is given as its `--cam`.
**The tolerance for the game's own light (EI7c):** after the same exposure, the mean brightness of each of floor, ceiling, core wall and desks
within 1.5 times of the reference, and of the whole picture within 1.25; no light through a wall that the reference has dark. Met: "The bounced light".

## The furniture in the game

EI3 (2026-12-24). The bakes' 14 high-poly models (`assets_src/interiors`, up to 1.3 million triangles) at a weight the game can draw,
with the printed matter and the plain fittings that go with them, as modules of the instanced kit.

**The models** (`tools/office_pack.py`, about 10 minutes for all of it; `tools/model_pack.c`). Each is `assets/models/office_<name>.glb`
at three levels, about 2,000-5,000, 500-1,500 and 40-350 triangles. Each level is simplified from the original, not from the level
before, and baked from it into its own part of one atlas (the coarser at half and a quarter of the density), so no level leans on
another's texture coordinates. They keep the originals' frame, so what `floor_scene.c` stretches and stands by an original's bounds
fits these too. What lights up (the computer's screen, the lamp's panel) is a mesh of its own.
- **Checks.** The script fails if a level is out of the original's bounds by more than 3, 10 or 30 mm, or has lost more of the exposed
  surface than its limit (`lost_surface`). The second was needed: the desk's kneehole panels are two faces at one place, welded they
  have no edge, and the simplifier folded one away whole while reporting an error under a millimetre. `--sheets` keeps the two sides
  apart; only the desk needs it, and scans simplify far worse with it.
- **On a floor nothing shrinks away** (EI8). The kit fades a small thing out by its size, so from 30-40 m, through the glass, lit lamps were gone. An office's things now last as far as
  the kit draws at all. Its plants keep the middle level until they are 12 pixels in radius: by the rule below they had the coarse one, with hardly a leaf, from 4 m.
- **The middle level's size** is set by the kit's rule of 0.15 triangles a pixel at 10 m, where a chair may have 1,430: a little over
  that and the coarsest is drawn instead, without its castors.

**Their maps** are KTX2 files, block compressed with their mips: BC7, and BC5 for the normals, whose z the shader works out
(`PBR_NORMAL_XY`). Albedo 2048 and the rest 1024 for the large pieces, 1024 for the small: 134 MB for 21 materials, where PNGs would
take four times that on the GPU. All are loaded at the start for now.

**In the kit** (`src/gen/pmodel_office.c`, `PMK_O_*`): the models, a card, a book lying and standing, the rug, the mug, the ceiling's panel,
the hung light, the orb and a plain box. All are one kit material whose vertices say what they are (`OM_*`); an instance's part picks
a chair's or a desk's look, a page or a screen's picture out of an atlas (`office_print`, `office_screen`), a colour or a light's
temperature, and its flags' first bit is whether it is lit. They are culled, given a level, drawn and put in the TLAS as the rest of
the kit is. `shaders/city/office.glsl` shades them; **its light is a stand-in** (the bakes' calibration room, without shadows) until EI4a.

**Judged** by `interior_bake --compare`: each model beside its original, path traced alike from 1, 3 and 10 m at the game's own pixels, at
the level the game would draw. In the game, `NeonCity --furniture [ROOMS]` sets it all out (`src/app/office_set.c`).

**The cost** (medians of three, 1600 x 900, 4x MSAA): the kit's pass takes 0.14 ms for one room of 97 pieces and 0.16 ms for 16 (1,552
pieces, 163,000 triangles, 55 draws). The city is as it was: 9.06 against 8.99 ms at the spawn at night, 9.66 against 9.67 at noon.

**For EI4a.** A module's frame is left-handed in the world (x to the right seen from outside, y up, z inwards: `facade.glsl`'s T), so a
tile that isn't mirrored shows its pieces the wrong way round, print and all, and a mirrored one the right way. **Settled (the user, 2026-12-24): put right in
the explorable floor, not in the bakes**, where flipping a piece would only move the reversed half, since each baked tile is shown both
ways. On a tile whose impostor is reversed, the pieces with no text (chairs, desks, lamps, sofas, tables, cabinets, partitions) are
mirrored instances, so they match it exactly: a negative determinant, the winding turned with it. What has text or a plain left and
right (papers, charts, books, computers, phones, the printer) is always the right way round, in the same place and facing the same
way. What is left is a computer's lit screen about 18 cm to the other side of its middle.

## The floor in the game

EI4a (2026-12-24). `--interior` builds the whole floor from its tiles, where it stands in the tower: the same plans and
the same places as the impostor's, so it is the floor the street sees. It can be walked round. Its glass, and the city
through it, are in "The glass and the city outside" below (EI4b).

**From tiles to parts** (`src/office/floor_build.c`; `src/app/office_floor.c` stands it in its tower). Every item of every
tile's plan becomes modules of the instanced kit: EI3's furniture, and boxes, panes and wedges for the rest: both
slabs and the core's walls; lift and room doors with their frames and ironmongery; the meeting rooms' glass; partitions,
ducts, pipes, trunking, suspended ceilings, panels and pendants. It is `floor_scene.c` over again, item by item, for the game.
- **Heights.** What hangs from the ceiling is fitted to the building's own height, as the impostor's is. Furniture and doors
  keep their size, and ducts never come below 2.25 m.
- **Checked against the bakes**: `interior_bake --parts` (the ctest `office_parts`) builds every module both ways. 8,647 pieces
  stand where the baker has them, to under 0.01 mm. What only one side has is listed in `tools/interior_bake/parts.c`, and anything
  else fails: a bake's own slabs, core and glazing bars, the game's ironmongery, pots with four sides for the bakes' one block.
- **Checked as floors**: `interior_lab floors` and `city_test --floors` build every floor they lay out. Each part has a tag and an id
  no other part has, and lies inside the glass and between the slabs; print is the right way round; the lights fit their
  table; and one floor in ten is walked, from the lifts to every seat and door, past what stands there, and every leaf of its plants
  held against everything on it. 1,000 towers' 6,235 floors pass.

**Which way round** (the user's choice, above). Confirmed from outside: with the facade's band left out, desks, pictures,
blackboard and lamps stand where the impostor has them and face the same way. Some two parts in five
are mirrored instances (a negative determinant; the kit draws those with the front face turned), and what has print is kept the
right way round.

**Static or to use.** Each part carries `OU_STATIC` or `OU_USE` (seats, what lies on the desks, lamps, cabinets, the blackboard, the
printer, doors) and an id made of its tile, its item and its piece, which is the same whenever the floor is built. Nothing reads them yet.

**One ceiling and one floor covering to a floor** (the user, 2026-12-24: never two kinds on one floor, the corridor included; no light may
float). `src/core/office_finish.h` picks them by the floor's hash, one source for C and the shaders. Half the floors have a suspended ceiling, half
the bare slab; carpet goes with the first and polished concrete with the second, but for one in seven of either.
- **One bake does for all of them.** Everything overhead but the lights' faces and their wires is over one line, 0.8636 of the way up to the slab
  (`src/office/services.c` has the heights): panels, tray and pipes, then trunking, then flat ducts. A suspended ceiling hangs at that line and hides
  the rest, and the lights are in the same places either way. The bakes' floor is a plain matt grey.
- **The impostor** is finished as it is drawn (`tilesTrace`, `shaders/city/finish.glsl`): a ray is stopped at the line and shown the tiles, lit as the
  slab over them is and laid to the module's own grid (`FloorPlan.grid`); the floor's covering is laid over the grey, a carpet in the plate's metres, square
  for square as underfoot; and concrete mirrors the lamps, and the city by the glass its mirrored ray gets to. A bake from before says so by lacking
  `"overhead"`, and is left as it was made.
- **Exposed.** The lights are on electrical trunking, which `floor_gen.c` routes: a run over each row of panels, the same in every tile of a depth, so it
  carries on from tile to tile; turning with a corner, clear of its cut; each pendant under a length of its own joined to the nearest run; and all of
  it fed from the cable tray beside the main duct. `floor_runs_ok` refuses a layout where a light hangs from nothing or a length joins nothing.
- **Suspended.** Tiles of about 0.6 m in a metal grid, in the lobbies' dark plaster, with the lobbies' fitting set in whole ones and pendants hung from
  them; a plasterboard edge behind the glass.
- **Carpet** is one of three of ambientCG's (`tools/office_pack.py --carpets`).

**One computer to a desk**, in the middle of it or a hand's breadth off. **The lounges' lamp** is the user's (`assets_src/interiors/table_lamp.glb`):
its shade, the dome without its rim, is a mesh of its own and all that glows.

**Plants** are one of each species, the same in the bakes and the game, scaled and turned. Their leaves reach up to 0.67 of their height from the
stem, where only the pot used to be checked, so they went through walls, glass and lights. `floor_plant_reach` has how far at each height,
and the planner finds a place, a height and, if it must, another species that clears all of it.

**Walking.** 73 oriented boxes on that floor, from the layout: furniture by its bounds, walls, glass, pots. Doors are shut. The walker stands
on the slab, is pushed out of the boxes and stays 32 cm inside the glass (`office_push`).

**Light** (`src/office/floor_light.c`, `shaders/office_light.glsl`, `shaders/city/office.glsl`). The fittings that are lit in the floor's state
shine, by their own lumens and on the bakes' scale. They go into a table of cells 2.5 m across, each with the lights that reach it;
strips are integrated along their length. State and dimming are the impostor's at that hour, taken when the floor is first drawn.
- **Shadows.** `traceOffice` (`shaders/shadow_trace.comp`) traces the six lights that matter most at a pixel, to points on the fittings,
  through the floor's own instances only (`RT_MASK_OFFICE`), and two rays more for how much of the glass the surface sees and how
  hemmed in it is. The shadow filter is the city's.
- **The bounce** is the light probes' (EI7b, "The bounced light"). Without ray tracing it is a stand-in: each cell has one value for what
  comes back off its surfaces, with a share of the light from outside. Against the path tracer at the desks of `ring6_desks2`, what a
  lamp or a pendant lights directly comes to 0.90-0.96 of it, but with the stand-in the core's walls to 0.3-0.5 and the ceiling to about twice.
- **By day** the floor is dim and the city bright: most floors are then in the cleaners' state, and the eye adapts to the windows.

**Weathered but kept** (the finishes in `office.glsl`): polished concrete cut in 3 m bays, its polish dull where people walk, old spills
soaked in; plaster with scuffs low down and water marks from above; doors dark at the foot, steel fingered at a hand's height. The
city's glow lies on the polished floor.

**The ceiling panels** are the lobbies' fitting whole (`ceilingFixture`, `shaders/city/lobby.glsl`): the tubes back in their tray, 8 cm deep, and
the prismatic diffuser over them (the user, 2026-12-25). The bakes have only the tray's picture, flat and with no diffuser, and are left so.

**The desk's maps were wrong** and are repacked. Its panels are flat but the original shades them round, so the baked
normals bent light over them; and the two faces it has at each place hid each other, which left black squares on its ends and in
its kneeholes. `model_pack --flat DEG` takes a flat panel's own normal, and with `--sheets` only a surface facing back blocks light.

**The cost** (floor 49, after hours, night rain, 1600 x 900, 4x MSAA; medians of two runs, before the finishes were made one to a floor). The
furniture and walls hide more of the city than they cost, so the frame is cheaper than with no floor at all; the glass (EI4b, below)
was not there yet. Views that look out, GPU ms:

| View | Frame, no floor | Frame | City, no floor | City | The kit | Shadow rays | Shadow filter |
|---|---|---|---|---|---|---|---|
| Corner 0 | 7.26 | 5.37 | 5.60 | 2.68 | 0.50 | 0.33 | 0.38 |
| Corner 1 | 6.96 | 6.38 | 5.23 | 3.40 | 0.48 | 0.46 | 0.59 |
| Corner 3 | 6.66 | 6.08 | 4.96 | 3.23 | 0.49 | 0.34 | 0.42 |
| Over the desks | 7.39 | 5.21 | 5.64 | 1.76 | 0.90 | 0.46 | 0.47 |
| The meeting room | 6.88 | 6.46 | 5.10 | 2.16 | 0.66 | 0.46 | 0.56 |

The kit (all the floor's shading) reaches 1.1 ms with a desk filling the view, of the floor's 3.0. The shadow rays reach 0.69 ms there
and about 0.6 before the lifts, over their 0.5 (they are 0.1 with no floor), and their filter 0.8; both are in TODO. Building a floor takes 0.1-0.2 ms on
these towers and 1.4 ms on the largest shot (2,796 parts, 238 lights).

## The glass and the city outside

EI4b (2026-12-25). From inside, the floor is closed by its own windows, and the city through them is the live one.

**The shell** (`build_facade`, `build_casings` in `src/office/floor_build.c`). The facade's bays, sill and head (`office_shell`, from the
tower's own style and seed) as seen from inside: a pane to a bay, posts, sill and head, a wall under a raised sill, and the
rooms' walls and columns carried out to the glass. The film and the blinds are the ones the facade shows in that bay from the street. Black glass, where the
core stands, has neither. The parts are kit instances, so the shell is in the shadow TLAS with the furniture; panes and blinds are not in it.
The impostor and the facade's band are left out for that floor alone.

**A pass of its own** (`src/render/office_gpu.c`, `shaders/city/office_glass.glsl`). While a floor is drawn, the kit's glass is drawn after
the clouds, one sample a pixel, over the finished scene, so it dims and colours the city with its haze and weather. Dual-source blending
gives each pixel a coloured transmittance. A copy of the scene at half size, with mips, is what drops bend and film blurs.
The copy is made with the bloom's filter, which weighs a pixel less the brighter it is: averaged plainly, one lone bright pixel became a glowing
block that flashed with the camera's sway (the user, 2026-12-25). The worst of those pixels were faults of the towers' trim (`shadeTrim`: a depth
under zero, off the edge of an edge-on sliver, in an `exp`), some of them infinite, which made black blocks; that is mended too.
- **Tint** by the facade's palette, dirt along the foot, in the corners and in streaks from the head, and film up some panes.
- **Rain** follows `frame.weather`: beads that stand and shrink, runs that stick and slip down and leave a wet track. Further
  off, where a drop is under a pixel or so, the view is softened instead.
- **Blinds** are the facade's own (`blindAt`), lit by the room. They cast no shadows.

**What the glass mirrors.** The room behind the viewer is on no screen, so instead of SSR with a cubemap behind it, the floor is drawn
into a 512-pixel cube round the eye, a face a frame (all six on arrival). A ray through the floor's TLAS finds what the pane mirrors, and
that point is looked up in the cube. Without ray tracing the plate's box stands in for the ray. What the eye itself cannot see, behind a
beam or a partition, smears. A table lamp's shade casts nothing, so the ray went through it and the mirrored lamp had no head; the shades are now in the TLAS under a mask only
this ray asks for (`RT_MASK_SHADE`, EI8). Head on, a window mirrors 0.10 of it, less what the tint takes of the outer pane's (`windowMirror`): 0.07-0.09.
It was 0.13 at first, too strong for the user (EI6).

**The city's cost.** The floor is drawn first. Chunks outside every window in view are skipped. Litter, street furniture and
houses are streamed by their distance in 3D while the eye is on a floor.

Portal culling on and off, after hours, night rain, floor 49, 1600 x 900, 4x MSAA. The chunk pool is full here and settles at one of two
reaches from run to run, so only runs with the same reach and about the same chunks resident are compared (GPU ms, means; five runs of each,
of which these are the matched ones):

| View (reach) | Runs on / off | Chunks drawn, on / off | Prepass, on / off | City, on / off | Frame, on / off |
|---|---|---|---|---|---|
| Corner 0 (883 m) | 4 / 4 | 86 / 107 | 0.18 / 0.33 | 2.53 / 2.58 | 5.63 / 5.85 |
| Deep in the floor (1047 m) | 3 / 3 | 126 / 154 | 0.20 / 0.35 | 2.98 / 2.93 | 6.66 / 6.82 |
| At a window, looking down (828 m) | 2 / 3 | 131 / 140 | 0.45 / 0.45 | 6.24 / 6.47 | 8.89 / 9.09 |
| The same (1039 m) | 1 / 1 | 174 / 181 | 0.40 / 0.54 | 7.58 / 7.44 | 10.10 / 10.31 |

Culling saves about 0.2 ms, nearly all in the prepass. It does nothing measurable for the city pass, whose hidden pixels the floor's depth had
already saved. The glass pass, cube and copy included, takes 0.4-0.5 ms.

**The worst view is over the city's budget**: 7.6 ms of 6.0, at a window looking down. The whole frame is 10.1 of 13.5, but the probes (EI7) have
yet to be added.

## The outside cube

EI6 (2026-12-26). `src/render/outside_gpu.c`, `shaders/outside.glsl`. What a ray that leaves by the floor's glass meets, wherever you look: a cube of
128 texels a face, seen from the middle of the floor at 1.6 m, with the light from each way (its haze and clouds in it) and one over its distance.

**A face is the scene's own passes** from there: the chunks within 250 m, the proxies for the rest, the land, the sky, then the clouds, at twice the
size and averaged. One is drawn each frame, so the cube is never more than six frames behind the clock, the signs and the weather. Nothing nearer
than the plate's edge is drawn, nor the tower's own piers and sills. It has no ray-traced shadows, lamps on the land, street furniture or litter.

**It is filled on the ride.** It starts when the floor ahead is laid out, and was whole 0.02-0.03 s later on each of the three floors of a `--lift` run.

**Looked up with its distance** (`outsideLook`): the ray is followed from where it leaves to what the cube shows there, three times over, so near walls
move against far ones. What the middle of the floor can't see smears; hence the live city in the windows, and this only behind them.

**What uses it.** The room mirrored in a pane has the city in its windows, where there was a flat stand-in, and so has a polished floor where
screen-space reflections miss. The rays of the floor's light will (EI7b). The first frames on a floor have no need of it: the ride waits for the
city's near chunks (EI5b), and the proxies stand for any still to come.

**The cost** (floor 49, corner 0, night rain, 1600 x 900, 4x MSAA; on and off by turns, four runs each, matched by reach): the frame's GPU time is
6.08 ms against 5.00 at a reach of 883 m, and 7.04-7.12 against 5.99 at 1042 m, so **+1.1 ms**, all of it the cube's pass. The main thread spends
0.2-0.4 ms a frame on it, 1.0 at most.

## The lifts

EI5a (2026-12-26). In a lobby whose core is its tower's, every lift works. The action key (E) at the doors, or at the
call plate beside them, calls the car. In it, the button in the middle of the view lights up and E presses it: G for the lobby and one for each floor
the lifts stop at. The doors shut, the car goes up its shaft with you in it, the displays count the floors, and the doors open on that floor's lift hall.
The same lifts bring you back. The room beyond the doors is always the real one, whichever end it is.

**One shape.** `src/core/lift_shape.h` has the opening, casing, leaves, shaft and car. The lobby's wall (`emit_lift`), the floor's core
(`core_open`) and the car are all built from it, so the car fits every opening it stops at. `interior_lab floors` and `city_test --floors` check that
nothing of a floor stands where the car does or in its doorway: every lift opens, on every shape of plate the lab has and on the city's towers.

**The indicators** (2026-12-27; the user's reference is `docs/reference/lifts/nixie_indicator.jpg`). What floor a car is at is told by Nixie tubes behind a brushed steel
masking plate: over the doors of every landing, over the doors in the car, and small over its buttons. One tube is the arrow's, lit while the car moves or is called; one to three are
the figures', as many as the floors that lift itself goes to need (`nixie_figures`): three only if it goes past floor 99, or below -9, however high the tower (the user, 2026-12-28). Floors have noughts before them (02, 002), so that a dark figure is a broken one. The ground floor is G, GF or GND by the figures
there are, a basement B, BF or BMT, and a lift that isn't working shows dashes. A tube shows only characters drawn for it in `nxFigure`: 0-9, B, D, F, G, M, N, T, the dash and the arrows. A lobby's lifts that don't run have the
same plate, standing at a floor (`emit_indicator`). The plate, its rounded lips and bores and its screws are geometry (`src/gen/pmodel_nixie.c`, PMK_O_NIXIE). What is in a tube is
`shaders/city/nixie.glsl`, layer behind layer along the ray, so it has depth from any side: the anode's honeycomb, ten cathodes of thin wire of which one glows, the back mesh and the can. The
glow is a sheath round the lit wire; the wires near it catch its light, less the farther they are from it in all three directions. Neon's light is orange red with hardly any green (the constants
at the top of the file), and it is held near one brightness on the screen, because the tone curve bleaches it to yellow when the eye opens up in a dark room.

**The rider.** The car is moved for real, and the walker with it. `renderer_carry` tells the shadows' history, so they don't smear. As it sets off the eye sinks 3.5 cm, and as it stops
1.8 cm, whichever way it goes, and eases back without passing where it was (`jolt`; the view never turns): with the displays, all that says it moves. Rides take 5 to 14 s by
the square root of the height. The city isn't drawn while the doors are shut,
nor are the plain boxes that stand in for what isn't (`chunks_drawn`): until EI9b1 they were, the tower's own among them, and the flat roof of each of its sections passed down through the car.
In the car and its doorway only its own walls and leaves stop you (`lifts_collide`). The doors wait for anyone standing in them.

**Legs.** What a lift stops at is a leg (`src/city/lift_legs.h`): its floors with doors, and those between that it passes blind. The car's panel offers only its own bank's. A tall tower's lifts
are changed half way up, on foot ("The change floor").

**Its light.** The car has a light table of its own, like a floor's, with a fixed value for the light its walls send back (`CAR_BOUNCE`), brighter than a
floor's estimate because it is a small room of steel. Its light doesn't reach the landing, nor the landing's the car: EI7's probes.

**The ride is the loading** (EI5b, 2026-12-26). As the doors shut, the floor you leave is let go, whole, and the one ahead is asked for (`office_floor_ask`).
What the ride makes ready by the time it is over (`RIDE_*` in `lifts.c`):

- **The floor**: parts, solids, lights and their table, laid out by a worker (`src/app/side_work.c`). Its table goes to the GPU on the way (`ChunksOffice.coming`).
- **The city**: while the doors are shut nothing of it is in sight, so it is streamed for where your eye will be and for the view out of the
  doors, not for the car's height and whichever wall you face (`ChunksLift.ahead`). The view is no wider than your own: a wider one filled the
  chunk pool, and the city's reach fell from about 800 m to 630.
- **Its shadows**: the structures of the chunks round the tower. A floor has none of its own: it is instances of the kit's models, whose structures
  are built once, at the start, and must be there too.
- **The floor's light** (EI7c): its probes begin as soon as it is laid out, and have 60 frames of light by the time the doors may open, all of the city's cube among them:
  0.3 s after the doors shut at 250 frames a second, 1.4 s at 60.

The doors stay shut until all of it is there. A ride takes its time by the height, 6 to 14 s in the towers tried; past that the car stands at its landing for the city for
6 s at most, for its floor as long as it takes, and the console says what it waited for. If a floor can't be laid out the car turns back to the one it
left, or goes down to the lobby. Nothing of a floor is kept: coming back lays out the same one, to the bit (`office_floor_hash`).

Measured at 22:00 in the rain, RTX 4080 SUPER, on 12 towers (four rides each: to a floor, to one far from it, back to the first, down):

| Part | Budget | Measured |
|---|---|---|
| The ride | at least 4 s | 6.1-14.0 s |
| The floor laid out, by the worker | 100 ms | 0.1-0.4 ms (343 to 1,317 parts) |
| Everything ready | 3 s | 0.01-0.25 s; about 0.45 s when none of the district had been loaded (made to be, by looking for it 2.5 km away) |
| The main thread's share, a frame | 1 ms | 0.03-0.21 ms |
| The longest frame of a ride | no hitch | 3-12 ms, but for one of 150-230 ms once in most runs, which comes without a lift too (TODO) |
| The floor's memory | 64 MB | up to 0.8 MB, 2 to 19 KB of it on the GPU: its models are the kit's |
| Its structures (BLASes) | 32 MB | none of its own |
| Of the city in the view out, still to come in the 2 s after the doors began to open | none | 0; 1 or 2 parts after 7 rides of 48 |

`NEONCITY_OFFICE_SLOW=12` has the car wait 5.7 s for its floor at the end of a 6.2 s ride, its doors shut and no frame longer for it.

One worker thread does it all, and never ends. A thread for each ride had the main one wait 0.17 s to join it, with its work long done:
Windows tells every library in the process, the graphics driver's among them, that a thread is going.

**Not there yet:** only the walker's building's lifts run. Towers with shops on the ground have no lobby, so no lifts (EI9e).

## The bounced light

EI7a, EI7b, EI7c (2026-12-26, 27). `src/render/probe_gpu.c`, `shaders/probe/`, `src/office/floor_probes.c`. Dynamic diffuse global illumination (Majercik et al.
2019): a grid of probes, each with a small picture of the light round it and one of how far off things are. They light the floor and the lifts' cars with
all that doesn't come straight from a fitting, the sun or the moon. Those have shadow rays of their own (`shaders/shadow_trace.comp`, `shaders/city/office.glsl`).

**Where they are.** Over the floor's plate, at most 1.5 m apart and in three layers, those in the core off: 396 a floor on average and 2,376 at most
(1,000 towers round the target; `city_test --floors`). A lift's car has 27 of its own, which go with it.

**Where they come to stand** (EI7c, `shaders/probe/settle.comp`). Before a floor's probes gather any light they have 16 frames to move: out of what they are in, or 25 cm clear of
what they are too near, by less than half a cell, and back again as far as there is room. Their rays are drawn alike each time, so a floor's probes come to stand where they
did. Then for 8 frames they are judged. One still in something lights nothing. One that sees nothing any point it lights could be on is asleep, and gathers one frame in eight, so that whatever does get there isn't black.
On floor 49, 127 of 444 move (73 cm at most), 4 stay in something and none sleeps; on the largest floor 380, 58 and 8 of 1,800. Nearly every probe of an office has a desk, a wall, the floor or the
ceiling by it, so sleeping saves next to nothing here. What moving them mends is the light by the desks: those inside one had laid its red wood's light on the carpet and the wall beside it.

**What they see.** 128 rays each a frame, through a TLAS of their own: the floor's furniture and the facade's inside, by the kit's BLASes, and the cars.
The TLAS is built again only when something in it moves (a floor, a lift's doors). A surface a ray meets has its own colour, texture and all, and on it
(`shaders/probe/light.glsl`):

- the light of the fittings, lamps and screens, from the same table and by the same sums as the shading has it (lumens, colour temperature, each tile's
  light state): one of those that reach it, drawn by lot, with one shadow ray;
- the sun's or the moon's, in by a window, with a ray through the room and one through the city;
- the probes' own light as it was the frame before, so the light goes on from wall to wall.

A fitting's lit face gives a ray that meets it nothing, for its light is on everything it falls on already. A ray that meets nothing has gone out by a
window and brings what the outside cube has there (EI6), dimmed and coloured by the glass and its film; a blind stops as many as its slats would, by lot.
The cube is seen from the floor's middle and drawn from the real city, so no ray goes on into the city's own TLAS but the sun's. Its sun and moon are looked past (`besideSun`):
their light is worked out apart.

**What they give.** Light 8 x 8 texels a probe, distances 16 x 16. A point takes the eight probes round it, each as likely as its distances say it can
be seen from there, so a wall parts the light on its two sides. No part of this knows of rooms, or takes the floor for one space.
In a texel's distance the nearer of what its cone met counts for more, by the cube of how far it is (EI7c): a wall then ends no sooner than it does. By the solid angle alone a probe
beyond a wall's corner took itself to be seen from just inside it.

**How steady they are.** A settled frame counts 1.5% (3% until EI7c): the light at half the points shakes by 0.7%, at all but a twentieth by 2.0% (1.3 and 3.9). When a door moves the share goes
back up to 6% for the second or so it takes. They have the light on the whole right within 2% from the tenth frame on; what more frames mend is the shaking.

**The sun and the moon** come in only where the cities' cloud over the floor is thin. In Los Angeles none was seen even on floor 135, at 450 m among
the tallest towers round the spawn, for the deck hangs from the city's highest ground; `NEONCITY_DECK_DOWN` shows them. What does come through the deck, its brighter side with it, is in the outside cube.

**To look at them.** F10 three times or `--probedebug`: their light on white; once more or `--probedebug balls`: the probes too. `NEONCITY_OFFICE_ROOM=1`
builds a closed room with no window on the floor (3.2 x 4.2 m, 12 cm walls), 2 the same with a lit fitting; `:x0,z0,x1,z1` puts it elsewhere.

**Held against paths** (`NEONCITY_PROBE_CHECK=256`): the light at 4,096 points of the surfaces the probes see, traced over the same scene in up to 12
bounces, and as the probes have it:

| Light | Where | Probes / traced, on the whole | Half the points under | Nine in ten of them |
|---|---|---|---|---|
| Night | the open floor (49) | 0.97 | 1.01 | 0.55-1.85 |
| Night | the largest floor | 1.03 | 1.00 | 0.76-1.81 |
| Night | the closed room, unlit | 0.06% of the open floor's light (0.95% before EI7c, a hairline up its corners); 0.01-0.04% in two others tried | | |
| Night | the closed room, lit | 1.09 | 1.05 | 0.96-1.42 |
| Night | a lift's car, its doors open on the floor | 0.98 | 1.02 | 0.75-1.50 |
| Noon, over the deck (floor 135 of `60b9b98d/2`) | the open floor | 1.12 | 1.03 | 0.73-2.48 |

With the fittings' light in the probes too, as EI7a had it, the lit room came to 1.51: probes 1.5 m apart can't hold it. In the sun the floor has too much (1.22) in the half
metre under the windows' sills, where the probes over it see out and it doesn't; moving the probes doesn't change that. The check leaves out the near occlusion that the picture darkens just there with (`officeRound`).

**Held against the path tracer** (`python tools/interior_light.py`, four views of floor 49 by night, the city's light left out of the probes as it is of the reference), game / reference:

| View | Floor | Ceiling | Core wall | Desks | The picture |
|---|---|---|---|---|---|
| A, along the core | 1.11 | 1.05 | 1.37 | 0.78 | 1.02 |
| B, by the desks | 1.05 | 1.27 | 1.35 | 0.81 | 0.91 |
| C, the meeting room | 1.17 | 1.25 | 1.07 | | 0.81 |
| D, from the lift | 1.03 | 1.04 | | | 0.94 |
| The limit | 1.5 | 1.5 | 1.5 | 1.5 | 1.25 |

All are within it. The core's wall was not at first (1.59): the bar of light along its head lit the wall beside it twice as strongly as it should, by its own light and not the
bounce's. Its top and underside had been put at its front edge, 2.3 cm off the wall, where they are 1 cm off on the whole, and how much of it a wall that near gets goes by that. Mended in `olIrradiance`.
View C is the nearest to its limit: half of it is behind the room's glass and left out, and in the rest the reference's blinds are solid and pale where the game's are slats.

**The cost** (the floor with the most probes, `de49bd32/1` floor 2, 48.6 x 34.7 m: 1,800 on; each step's build and the last one's by turns, three runs each): **0.27 ms** of GPU
time for the probes (EI7b: 0.22), 0.35 more in the floor's pass, which reads them (0.29), and 0.16 in the glass's (0.12); the shadow rays the same. 15.8 MB: 8.4 of pictures, 4.1 of rays, 3.2 of TLAS, 0.1 of where they stand.
Their GPU side is made at the start.
The main thread's part is 0.01 ms a frame and 0.2-0.4 in one that builds the TLAS again: each frame the doors move, none on the way. A `--lift` run took as
long as without them, its longest frames within the same spread.

## The gate

EI8 (2026-12-27). The roadmap's "Initial milestone" walked on the target tower, `b2796419/2`, floor 49, and its stage 9 measured (`tools/interior_gate.py`, three runs of each).

| The milestone asks | How it was checked | Came out |
|---|---|---|
| In the city as it was | the impostor stands until you ride there; the floor's own is left out for that floor alone | yes |
| Entered through its lobby | `--lift` from the pavement, 31 m by the doors to the lifts, and out again | in 17 s, out 18 s, in each run; six more towers the same |
| A lift to an impostor floor, the ride covering its making | the same run: floors 49, 98, 49 and the lobby | rides 10.8-11.1 s, all ready within 0.35 s |
| The floor matches the impostor, desk for desk, from every side | the two pictures from 4 corners and 8 places before the faces, their upright edges matched and then slid 1 m sideways as a control | all 12 best within 2 pixels (3 cm), at 0.30-0.59 against 0.23 at most slid |
| Game-weight models and collision | EI3's models; the walker's way in, over the floors and out | yes |
| The live city through its windows | nothing of the city missing as the doors open | 0 parts, 12 arrivals |
| Light that agrees with the path tracer | `tools/interior_light.py`, four views | none out of its limits; the whole picture x0.81-1.02 |
| The same every time | the floor's hash, twice in a run and in three processes | `1fbc0807` each time |

The two pictures aren't the same to the pixel, which is why edges are compared. The impostor's window film doesn't blur the lamps behind it, and what stands behind its glass is a little lighter.
The blinds hang in the same bays, down to the same height, but are pale on the impostor and dark on the floor: the floor's glass is made to be looked through from inside, and lights a
blind's near side by the room, whichever side that is. In play a floor is only ever seen from inside: every plate that can be entered is convex, so none looks across at its own windows.

**The cost**, GPU ms, medians of three:

| Floor 49 | Night rain: city, floor, rays, cube, frame | Noon: city, floor, rays, cube, frame |
|---|---|---|
| Out by a corner | 2.9, 1.0, 0.1, 1.1, 6.6 | 2.9, 1.0, 0.2, 1.2, 6.9 |
| At a window, looking down | **7.4**, 0.8, 0.1, 1.1, 11.0 | **7.4**, 0.7, 0.3, 1.2, 11.3 |
| From deep in the floor | 3.1, 1.3, 0.2, 1.2, 7.3 | 3.2, 1.3, 0.2, 1.2, 7.4 |
| Before the lifts | 3.5, 1.0, 0.1, 1.1, 7.2 | 3.6, 1.0, 0.2, 1.2, 7.6 |
| Over the desks | 2.3, 1.1, 0.2, 1.1, 6.1 | 2.3, 1.1, 0.2, 1.2, 6.3 |

The probes are 0.06 ms in all of them. On the biggest floor (`de49bd32/1`, floor 2) the worst of four views is 10.0 ms, with 0.17 for the probes. **Only the city looking down is over its
own budget, and no frame is over the 13.5.** The whole game held 7.6 GB on the GPU and 6.9 of main memory at most, of which a floor is under 1 MB. The longest frame in a ride was 24 ms, once in
12 rides, and 11 otherwise.

**What the gate mended:** things that shrank out of sight and leafless plants ("The furniture in the game"), the mirrored lamp without its shade ("The glass and the city outside"), and
`NEONCITY_OFFICE_OPEN`, which since EI5a had shown the impostor in place of the floor, because the lifts let go of any floor the walker wasn't on.

## Before: the impostors today

Floor 21 from 30 m off each corner (`out_f21_c0..3`) and each face (`face_f21_k0..3`), noon and night:
`python tools/interior_capture.py 916.2 343.3 21 --label ei0_before --views out_,face_` (16 shots, about 10
minutes). Seven of the eight views see the tower; `face_f21_k1` stands inside the neighbour to its north and sees
only that building's blinds. Floor 5 is too low for these (at 22 m, 30 m out, the neighbours stand in the way or
round the camera), so the before views are taken at 21.

(This is the first target tower, `52223965`.) At EI0 each face of floor 21 drew the same module from its own glass (`impostorModule`: one per floor), so where
two faces meet, each shows its own module's furniture in the corner's patch of floor, and an open-plan floor seen
through to the far glass shows the module again from behind. These shots are what EI1c1's board puts beside the tiled
floor: the same desks in the same places from every side.

Outside views cost 6.6-8.4 ms a frame (the city 4.0-5.2): the same as the view out from that floor.
