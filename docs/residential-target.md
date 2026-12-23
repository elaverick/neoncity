# Residential buildings: target sheet

The target for the houses of the residential roadmap (HM0-HM12, complete 2026-12-23; the blocks in HM8-HM9), from
`docs/procedural-building-generation.md` §13 ("§13" below). Every later step is judged against this sheet, the
signed-off references and the office interior impostors (the quality bar), not against §13's browser-prototype
cell. Where the code departs from §13, the departure and its reason are written here.

**References**: `docs/reference/residential/` (54 photographs from Wikimedia Commons, credits in `CREDITS.md`),
the mood board the user signed off on 2026-11-16. Mood, proportion and construction are taken from them; no single
real house or street is reproduced.

## Departures from §13 (HM12's summary)

Each is written in full in its milestone's section; in short:
- **Plots and yards** (HM2b): between Tokyo's and British terraced lots, Europe larger; small paved yards, no lawns in a
  city; the region's yard figures stand in for §13.5's garden ones ("Plots").
- **The rules** (HM2): a gabled porch faces the street; bays and porches keep 0.4-0.5 m from the boundary; the gap
  between detached houses is between the houses; mains planned to the plot's depth, not repaired; mid-century low
  houses pitch from 18° ("The graph and rules").
- **The kit** (HM4-HM5): reliefs instanced rather than merged, fanlights on the wall's face, dormers on the slope
  with no opening cut ("The character layer").
- **Styles** (2026-11-20): only styles with a concept sheet are worked on; North America's came back with its sheets
  (HM5n), Britain's modern still has none. The sheets, not §13's prototype, set each style.
- **Blocks** (HM8): one shell style worldwide by seed, never by region; only the kits are regional.
- **Brutalist blocks** (HM9): a heavier variant of HM8's block, not a type of their own; §13.9's estate mix on every
  estate, `fill_estate`'s slabs made brutalist (its points stay).
- **Budgets** (HM11): the frame's +0.5 ms street and +1.0 ms air budgets and the pool's 90% missed, accepted as measured
  and left to the user's optimisation pass ("Budgets"; TODO "Residential buildings").

## Regions

Each city's houses take the palette of the region its centre lies in. Styles change the treatment (walls, roofs,
openings, the character layer) and the archetype weights; the grammar's rules are the same everywhere. North
America and Britain are built to final quality first (HM3-HM5); the other regions follow as kit and grammar breadth
(HM5b, sized at HM5's sign-off). `city_test --home regions` lists every city's region.

| Code | Region | Where (the city's centre) | Cities | Styles | Archetypes |
|---|---|---|---|---|---|
| na | North America | west of 30° W, north of 24° N | 17 (Los Angeles, home) | craftsman, spanish, midcentury (mid-century low house, formerly ranch), buildercolonial (builder's colonial, formerly tract); rowhouse and tripledecker in the north-east | detached most, rowhouse terraces in the north-east; duplexes one house in eight (HM5n2a) |
| uk | Britain and NW Europe | 45° N and north, 30° W to 60° E; Australia and New Zealand | 42 | victorian, georgian, interwar, postwar, modern; tenement (HM5d2: terraces of closes) | §13.9's weights: terraces, semis, detached |
| seu | Southern Europe | 36° to 45° N | 15 | villa, townhouse | terraced townhouses, detached villas |
| eas | East Asia | east of 92° E, 22° N and north | 33 | japan, china, korea | detached (japan), low-rise rows and courtyards (china), walk-up villas (korea) |
| sea | South-East Asia | east of 92° E, south of 22° N | 14 | shophouse, linkhouse | terraces most |
| sas | South Asia | 60° to 92° E, 5° to 37° N | 26 | rcc, bungalow | attached self-built rows, detached bungalows |
| mena | Middle East and North Africa | 12° to 36° N, west of 60° E | 8 | villa, courtyard | walled detached, courtyard rows |
| ssa | Sub-Saharan Africa | south of 12° N, west of 60° E | 14 | block, walled | walled detached |
| lat | Latin America | west of 30° W, south of 24° N | 8 | selfbuilt, colonial | attached self-built rows, single-storey colonial rows |

Gaps on the board (no usable photographs): Korea, Sub-Saharan Africa; the Middle East has one. They are filled
before HM5b builds them.

## Upkeep

The user's verdict on the board: **houses don't have to be run down, and none are derelict.** Upkeep is a spread
over a street, pulled by `plan_affluence`:

| Upkeep | Share (middling affluence) | What it shows |
|---|---|---|
| Kept | ~60% (more where wealthy) | sound paint and render, clean roofs, tended gardens |
| Tired | ~30% | faded paint, a stained render, an overgrown hedge, a mismatched replacement window or door |
| Run-down | ~10% (more where poor) | dishes, security grilles, a patched roof, render patches, junk in the garden, at most a boarded window |
| Derelict | none | no abandoned or roofless houses |

Graffiti follows the city's existing rule (by affluence, on walls, shutters and boarded openings).

## The slice site

| | |
|---|---|
| Where | the residential block holding (8220.6, 7473.5), home city frame (`HOME_SLICE_X/Z`, `tests/city_test_home.c`); HM1's block at (8196.7, 7477.6), cut in two by a lane at HM2b |
| Lot | 131 x 47 m (6,098 m²), a local street along its longest side |
| Zone | suburb (HM1): 1.9 km inside the built edge by the edge measure, in a ring 2.5 km deep there |
| Fringe | 0.31 |
| Affluence | 0.45 (middling); density 0.36 |
| Region | na (Los Angeles) |
| Check | `city_test --home [ARCHETYPE] [--style STYLE]`: the block is residential with a street frontage, and the five views have lines of sight |

Since HM1 the block is a suburb's; since HM2b (HM1's block cut in two by a lane) `--home` lists its 37 plots: 12
detached (9-12 m frontages, 23 m deep, eight parking in their front yards) and two terraces of ten 4.6-4.7 m units
17 m deep. Since HM2 it lists each row's house and the first one's decisions; `--home ARCHETYPE --style STYLE` forces both on every suburb
street (`city_home_force`; a style of another region is noted, and HM3 draws them). If a change to the
zoning moves the block out of the suburbs, the check fails: pick another with `city_test --home find` and update the
constants and this table.

## Where the suburbs go (HM1)

The user's answers (2026-11-16): most people live at high density; the houses are the outer ring and a few pockets.

| What | Where | Measured (`city_test`, `city_test --home ring`) |
|---|---|---|
| The ring | `ZONE_SUBURB` from the open land at the edge in to `plan_suburb_depth`: 2.0-3.2 km of the edge measure (2.6-4.6 until HM2b), a slow field round the edge. The towns are built whole, so the last blocks stand ~1 km of the measure in: 1-2.5 km of houses on the ground. Where the edge leaves a whole town empty the last blocks stand deeper, so a block's depth is the nearer of the measure and its distance to a town not built plus 1 km (`Block.depth`, `PLAN_LAST_BLOCKS`; 2026-12-16) | houses reach 2.1 km in on average (0-7 over 24 rays; 1.4 before the cities stood at the real ones', 3.1 before HM2b); 38% of the land 0.5-2 km in (42% before; the bar 35%) |
| Estates before towers | no core within `PLAN_RING_ESTATES` (1 km of the measure) inside the ring (HM2b), so the skyline still steps down through the estates | tallest per 600 m in from the edge: 61, 135, 140, 174, 241 m (56, 125, 131, 147, 183 before HM2b) |
| Open land | the outermost `plan_open_depth` (1.0-1.6 km of the measure): two thirds fields, the rest parks and houses thinning out | |
| Through the ring | industrial estates and parks in patches (slow fields), green buffers on the boulevards; the ring's inner 400 m mixes houses and estates | ~10% each |
| Centres in the ring | town centres keep their high street (170 m), ringed by estates to 350 m, not a core; a third of the neighbourhood centres keep a parade | |
| Inner pockets | three neighbourhoods in ten hold a disc of houses 110-170 m in radius, set off the site, if the density there is 0.34 or less | 51 pockets within 5 km of LA's centre, the largest 20 of HM2b's thin blocks (0.10 km2), 3.1% of the inner residential land |
| The estates | everything else residential inside the ring, as before (`fill_estate`) | |

The blocks (HM2b): the plan cuts a suburb's leaf across its shorter side into blocks about two plots deep
(`split_suburb`, `SUBURB_LOT` by region: 32 m of lot in East Asia to 50 m in Britain), split by lanes narrower than the
towns' local streets (a 7-8 m carriageway, 2-2.5 m pavements: `PLAN_LANE_*`), so the houses meet back to back rather
than round a wide backland. The plots (`src/city/plots.c`, `city_block_plots`): each street side of a suburb block is
a strip one plot deep (back to back with the far side's where the block is shallow), laid with one archetype by the
region's weights:

| Region | Detached / semi / terrace (a street side's chance) |
|---|---|
| na | 0.90 / 0 / 0.10; the north-east's old cities (east of 82° W, north of 37° N) 0.45 / 0 / 0.55 |
| uk | 0.31 / 0.31 / 0.38 (§13.9's suburb weights over its houses) |
| seu | 0.40 / 0 / 0.60 |
| eas, mena | 0.60 / 0 / 0.40 |
| sea | 0.25 / 0.05 / 0.70 |
| sas | 0.35 / 0 / 0.65 |
| ssa | 0.90 / 0 / 0.10 |
| lat | 0.15 / 0 / 0.85 |

Local streets are laid before busier ones, the longest first; a later strip keeps clear of the earlier ones' plots, so
a corner plot fronts one street and the side street's first plot starts behind its rear garden. What a row leaves at
the end of a strip takes a detached house if it fits. A row's units share its style, storeys and front garden; three rows
in four take the street's style and storeys (a street was mostly built at once). Since HM2 the storeys follow the
style (`home_style_storeys`: a mid-century low house one, a triple-decker three, a Victorian terrace two or three). The plot's planned height (`city_home_height`)
stands in the skyline check until HM3 builds the houses; until then their plots are open ground.

## Plots (§13.5, loosened for a megacity: HM2b)

The user's verdict on HM2's plots (2026-11-16): LA's 450-800 m² lots with 10-25 m back gardens read as very affluent
for a megacity, where the rich live in the towers' condos. Since HM2b the plots are **somewhere between Tokyo-tight and
British terraced, Europe on the larger side**; the yards are small and mostly paved, with **no lawns anywhere in a
city**. §13.5's order is kept; its garden and clearance figures are the region's (`home_yard`, `HomeYard` in
`src/gen/home.h`), and the rules check each row against its own region's. Towns outside the megacities might take
larger gardens; there are none yet (TODO "Residential buildings").

| Rule | §13.5 | Now (the region's) | Notes |
|---|---|---|---|
| Order from the street | boundary, front garden, house, rear garden | kept | doors face the street |
| Front yard | 3 m at least | 1.0 m (seu, eas, sas, lat) or 1.5 m (na, uk, sea, mena, ssa) at least; planned 1-4 m, or a car pad of 5.2-6.0 m | bays and porches stand in it, 0.4-0.5 m short of the boundary (a canopy's 0.6 m always fits) |
| Rear yard | 8 m at least | eas, sas 2 m; sea, lat 2.5; mena, ssa 3; na 4; seu 4.5; uk 6 | Tokyo's two metres to a British terraced street's yards |
| Detached sides | 2.0 m each side, 4 m between two houses | eas 0.5 m; sea, sas, lat 0.75; the rest 1.0 (twice that between two houses) | Japan's civil code half metre |
| Semi open side | 1.2 m | as the detached sides | **na has no semis** (the region's archetypes) |
| Garage wing | 1 m from the boundary, set back, lean-to or flat | the side clearance, a metre at most | rare: a row that parks in its front yard has none (HM5n2b1: but a builder's colonial's stands back from its pad, the drive its pad; its double side-gabled, its single a lean-to) |
| Terrace unit | 4.2 m wide at least (4.2-6 m), a row at most 48 m | kept; 4.5-6.5 m in seu, sea, mena, ssa | |
| Frontage | detached 10-18 m, semi halves 7-10 m | detached 7-10 m (eas, sas, lat), 8-11 (sea), 9-12.5 (na), 9-13 (uk, seu, mena, ssa); semi halves 5.5-8.5 | HM5n2b1: a builder's colonial's lot 11.5-15 m (five bays and a garage wing: its sheet's panel 1; `home_style_frontage`) |
| Plot depth | 25-45 m (§13's 60 m cell) | 13-18 m (eas) to 19-28 m (uk) by archetype | from the street frame's frontage |

| Region | Pads (detached / semi / terrace: a row's chance of parking in its front yard) | Yards: paved / gravel / planted / soil |
|---|---|---|
| na | 0.75 / 0.5 / 0 (driveway aprons) | 45 / 20 / 35 / 0 |
| uk | 0.55 / 0.45 / 0.1 (paved-over front gardens) | 50 / 15 / 35 / 0 |
| seu | 0.5 / 0.4 / 0.1 | 55 / 15 / 30 / 0 |
| eas | 0.5 / 0.3 / 0.15 | 45 / 25 / 30 / 0 |
| sea | 0.6 / 0.6 / 0.55 (link houses' car porches) | 65 / 5 / 25 / 5 |
| sas | 0.3 / 0.2 / 0.1 | 55 / 5 / 15 / 25 |
| mena | 0.5 / 0.4 / 0.1 | 60 / 15 / 15 / 10 |
| ssa | 0.45 / 0.3 / 0.05 | 40 / 10 / 10 / 40 (swept earth) |
| lat | 0.4 / 0.3 / 0.3 (cocheras) | 60 / 5 / 15 / 20 |

A yard's surface (`HSite.surface`, `HY_*`) is drawn per unit, front and back (the back as the front seven times in
ten); soil is likelier where poor, planting (beds and pots on paving) where better off. A car pad is a drive beside
the path, clear of porches and bays, with a car on it seven times in ten and a gap in the front boundary. HM7 draws
the surfaces.

Measured (2026-11-17, LA): **41 houses a hectare of the suburb blocks' lots, plots 200 m² on average** (HM1-HM2: ~13
a hectare, 600-800 m²); the slice block 61 a hectare (134 m²). Seven rows in ten park in front (LA is na: aprons);
yards 48% paved, 21% gravel, 32% planted. The ring is half the land it was and the houses ~3 times as dense, so it
holds about 1.5 times the houses: still a few per cent of the city's people.

## The graph and rules (HM2)

`src/gen/home.h` (`HGraph`), `src/gen/building_residential.c` (the styles, the grammar, the garden, the driver),
`src/gen/building_residential_rules.c` (the repairs and rules). A graph is one row of plots: a detached house, a semi
pair or a terrace. §13.2's relationships are fields: `shares_party_wall_with` the `HParty` list, `attached_to`
`HVol.parent`, `supported_by` the ground (`y0 = 0`; a canopy hangs on its wall), `opens_on` `HDoor.path`. A row's
choices (roof, pitch, eaves, depth, porch kind, bays, outriggers, garage, front boundary) come from its style's
weights (`HStyleDef`, 26 styles); owners vary a unit's porch and boundary one time in seven, and add rear extensions
unit by unit. Semis are mirrored about their party wall; handed terraces (Victorian, Georgian, rowhouse) pair their
doors and outriggers on alternate party walls.

| §13.5 / §13.4 / §13.8 | Checked as | Tag |
|---|---|---|
| Pitched roof: span at most 12 m, the shorter side, 25° at least | every gable and hip; the style's least pitch | `span`, `span side`, `pitch` |
| Terrace row at most 48 m; units 4.2 m wide | the row's main; each unit | `row`, `unit width` |
| Detached: 2 m each side (the region's since HM2b) | every volume and stack but a garage wing | `side clearance` |
| Semi: 1.2 m on the open side (the region's) | the same | `open side` |
| Front garden 3 m; rear garden 8 m (the region's yards) | the main's front; each unit's rearmost volume | `front garden`, `rear garden` |
| Garage wing 1 m from the boundary (the side clearance, a metre at most), set back, lean-to or flat | | `garage`, `garage clearance` |
| Front door 1 m wide, on the street side, a path crossing no building | the volumes' outlines (a canted bay's trapezoid), not a bounding box (§13.8) | `door width`, `door side`, `door wall`, `path`, `path crosses` |
| A porch or canopy over every door (§13.8); a gate where its path meets a boundary | | `porch`, `gate` |
| Site fit: nothing leaves the plot, nothing overlaps unless attached | every volume, stack and garden element | `site`, `overlap`, `attached` |
| A rear extension lower than its main; a lean-to rising to its parent's wall (§13.4) | and every attached part under its main's top; a lean-to or flat part under its eaves | `extension`, `lean`, `height` |
| A flat roof has a parapet (§13.4) | habitable volumes (a main's 0.7 m, an extension's 0.3 m upstand) | `parapet` |
| Chimneys on the ridge, a gable end or a party wall, never mid-slope (§13.4) | a hip's ridge runs between its hips; a gable stack within 0.8 m of the wall | `chimney mid-slope`, `chimney height` |
| One shared roof over a pair or row, its party walls through it | | `shared roof`, `party wall` |
| Boundaries cross no building; sheds and trees clear of buildings, paths and drives; cars on drives (§13.8) | | `boundary`, `garden clear`, `car` |

Repairs, each logged with its tag: §13.10's span over 12 m made flat (`simplify`, its stacks removed) and a row
too long cut (`row`); and the grammar's own: a rear garden won back by shortening, then removing, the unit's
extension or outrigger, then a shallower main, then the house nearer the street (`rear garden`); a porch or bay
shallower, a porch made a canopy, a bay removed (`projection`); a lean-to's pitch or eaves lowered under its main's
eaves, else made flat (`lean`, `height`); a gabled porch or outrigger whose ridge would clear the main's made flat
(`ridge`); no room for a garage or a bay (`garage`, `bay`); a stack moved inside its gable or removed when its roof
turned (`chimney`). Level 1 drops the garage, outriggers and extensions; level 2 is the plain form (a gable or flat
main, a canopy, a path); then the simplest valid house at the least clearances; a plot even that cannot take is left
a garden (`HGraph.empty`; never, on HM1's plots).

Departures, written here as the code has them:
- **A gabled porch faces the street** whatever its proportions: it is exempt from "spans the shorter side".
- **Bays and porches keep 0.4-0.5 m from the street boundary** (`HomeYard.proj`; a metre until HM2b): §13.5 gives the
  garden but no figure for what stands in it; the margin leaves the boundary, its gate and the path's start. A porch
  the front yard has no room for is a canopy over the door from the start (not a repair), and a canopy always fits.
- **The gap between two detached houses (4 m, the region's twice-the-side since HM2b) is between the houses.** A
  garage wing keeps its own clearance to the boundary (§13.5's access rule). Checked across rows by `city_test`.
- **Since HM2b the main is no deeper than its plot leaves** between the front yard and the least rear yard, and an
  extension or outrigger no deeper than the rear yard spares (none under 2 m), so tight plots are planned, not
  repaired.
- **A mid-century low house's roof pitches from 18°** (the target's departure above); every other style keeps §13.5's 25°.

Measured at HM2 (2026-11-16, HM1's large plots): `home_lab` builds 10,000 rows an archetype over every style: all accepted at level 0 (no
rejects), none empty, invalid or different twice; levels 1, 2 and the simplest built on their own on every fourth
seed, all valid; each of 12 rules broken on purpose is caught by its tag every time. 0.012 ms a detached house,
0.012 a semi half, 0.018 a terrace unit (40 houses a chunk: under 1 ms of the 30 ms budget). Repairs a house:
detached 0.51, semi 0.46, terrace 0.57, mostly lean-tos under one-storey eaves and rear gardens won back.
`city_test` builds 8,060 houses on the home city's suburb plots (the ring and the pockets): all valid, none
overlapping across rows, no two detached houses under 4 m apart.

Measured at HM2b (2026-11-17, the regions' tight plots): `home_lab` still accepts every row at level 0 with no
rejects, none empty, invalid or different twice, every fallback valid, every rule broken on purpose caught. 0.008 ms
a detached house, 0.007 a semi half, 0.011 a terrace unit. Repairs a house fell (detached 0.31, semi 0.23, terrace
0.29): mains, extensions and porches are sized to the plot before they are proposed. `city_test` builds 12,904 houses
on the home city's suburb plots (the ring's along 8 rays and the pockets'), all valid, none overlapping across rows,
no two detached houses under the region's gap.

```
build/home_lab 10000 out    # stats, the rules broken on purpose, out/home_detached.png, home_semi.png, home_terrace.png
build/home_lab 30 "" 12     # seed 12's decision log for each archetype
```

The plan sheets draw a row of each style top-down, the street along the bottom: plots in green, roofs by kind with
their ridges and hips (a lean-to's high side, a parapet's line), bays blue, porches yellow, party walls black, stacks
dark red, doors red, paths and drives, walls, hedges and fences, sheds, cars and the trees' places as rings.

## The shells (HM3a)

HM3 was split before it started (the roadmap's rule for a milestone past its size): **HM3a** the shells, **HM3b**
the materials (ambientCG sets per covering, "Materials" below) and the proxies' roof prisms ("Budgets"). `src/gen/home_shell.c` builds a graph's shell, `src/city/homes.c` sets it down, and
`shaders/city/house.glsl` shades it (`src/core/house_surf.h`: what a vertex carries).

| Part | How |
|---|---|
| Solids | each volume's **body** (its walls up to its roof's planes, from the ground; an open porch's from its eaves: a pediment and a ceiling), a **slab** for each roof plane (0.2 m deep at the eaves: covering, soffit, fascia, the verges' boards), **parapets** round a flat roof's deck and along a Georgian front, **party walls** through a row's roof, **stacks** and their caps, porch floors, posts, stoops and steps; all convex, as half-spaces |
| Joining | every face clipped against every solid it meets (CSG): a gabled outrigger's or porch's roof runs on into the main's to its ridge and meets it in valleys; a lean-to stops 0.15 m inside its parent's wall; a stack comes up through the tiles; faces looking into another solid go, and of two coplanar faces looking the same way the earlier solid's stays (a face-less plane never wins) |
| Rows | a pair's or row's main is cut into a slice a unit, each from the whole main's roof (a hipped row's hips at its ends); units stand on their own ground (the highest under what they cover), neighbours within 0.25 m at one height, so a row steps where the ground does; party walls rise 0.25 m through the roof where it steps or the style shows them (Victorian, Georgian, rowhouse, townhouse, shophouse, China), as dividing parapets on flat rows |
| Openings | carved out of a body: windows (glass set back 0.10 m, 0.14 m on Victorian, Georgian and rowhouse fronts; reveals the wall's finish), front doors (0.12 m back, panelled by the unit), garage doors, recessed porches (tiled floor, a ceiling); an opening's faces stay inside its host |
| Windows | each wall facing out, each storey: a window in each bay of about 2.7 m (section 13.7), the style's size (a Georgian sash 0.95 x 1.6 m, an inter-war casement 1.5 x 1.2, a mid-century low house's picture window 1.5 x 1.1), sill 0.75-0.85 m over the floor, head at most 2.15 m and 0.25 m under the eaves; none where a porch, bay, wing, stack or post stands within 0.35 m of it or a door is; side walls (square to the street) wider bays and four in ten left blank |
| Finishes | `home_finish`: the row's walls and roof by its style (brick, render, siding, stone, block; clay, slate, concrete tile, shingle, metal, barrel, glazed), owners repainting render and siding (three in ten), a brick front painted over (one in twelve), the trim their own (one in five), the door always; stacks brick in Britain and North America |
| Near / far | the near shell (a layer of its own within 220 m, `HOME_NEAR_DISTANCE`), the far shell in the base layer (bodies with their roof planes, stacks; windows painted in the walls' rhythm), dropped while the near layer is drawn; the far walls cast no ray-traced shadows (they stand over the near shell's set-back windows), the far roofs and stacks do |
| Shading | each finish's palette colour under an authored grain (brick, plaster, stone, concrete; roof tiles; gravel and concrete decks; the kit's paint on trim); slate, shingles, siding's boards and corrugated sheet drawn here until HM3b; past 170 m the palette colour and the lights alone; glass reflects the sky, and by the homes' hours (`houseWindowShare`) a share is lit: what hangs behind the glass by region, lit from a room behind it (HM6b: "Windows at night") |
| Collision | bodies, enclosed porches, porches' posts; steps and stoops not yet (TODO) |

Measured (2026-11-17): `home_lab` builds both shells of 2,600 rows an archetype: **near 479 triangles a detached
house (most 1,003), 397 a semi half, 340 a terrace unit; far 26, 25, 24 (most 96)**; 16, 12 and 8 windows a unit;
0.16, 0.13, 0.12 ms a unit for both levels (60 houses a chunk: about 8 ms); none with a bad face, none different
twice, no coplanar faces sharing over 20 cm2 (a few soffit corners do, under that). In the game, the slice's
views, two runs each with `--homes off`, `far` and `near` (noon):

| View | No houses | Far shells | Near too | Pool (off / near) |
|---|---|---|---|---|
| From the air (150 m out, 90 m up) | 6.6 ms | 7.1-7.5 ms | 7.5 ms (**+0.9**, budget +1.0) | 22% / 29% |
| Down the street, 30 m | 5.6 ms | 2.9 ms | 3.2 ms (**-2.4**: the houses hide the city behind) | 21% / 29% |

With a flat shader the far shells cost nothing and the near layer 0.3 ms: the rest is shading (lighting about
half), which is why the far path drops the grain past 170 m (the air view was +1.5 ms before it).

**HM3b** (2026-11-17, noon, `--homes off` against `near`, four runs from the air, two elsewhere): the authored sets
cost no more than the drawn courses did. From the air 6.6 ms to 7.33 ms (**+0.75**, budget +1.0; one run of five
read 8.27); down the street at 30 m 6.13 to 3.61 (-2.5); along the ring 82 m up, the houses filling the view to
the horizon, 8.6-9.0 to 9.4-10.1 (about +0.9). The proxies' prisms (`city_home_prisms`, one a row's main) add
0.02 ms to the proxies' pass (17,550 drawn along the ring) and 108,000 records to the pool: the 20 km round Los
Angeles' edge holds 1.75M boxes and prisms in 16,165 pages, so the pool grew to 20,480 (80 MB; it had turned half
the range away at 6,144 even before the houses). Filling the range takes 12.5 s instead of 10.8 (the rows' graphs
are built for their prisms). The prisms match the far shells' place, height, roof form and colours (checked by
drawing them in the shells' place at the slice); they leave out wings, porches and bays.

## The character kit (HM4)

The shells give the massing; the kit gives a house the depth the user asked for (the roadmap's "too flat"): 70
modules of the procedural modelling kit (`src/gen/pmodel_house.c`, `PMK_H_*`), each at three levels, drawn
instanced (NB2's way) and placed by the assemblies in `src/gen/pmodel_house.h` (HM5 sets them down on the
shells). Every part is the vocabulary of "The character layer" in the roadmap:

| Group | Modules |
|---|---|
| Roof edges | rafter tail (craftsman, notched end), knee brace, eaves bracket (Victorian console with scrolls and a drop), bargeboards (scalloped, gothic cusps), finial (turned, with a pendant), half-round and ogee gutters, stop end, swan necks (0.3 and 0.6 m reach), downpipe, clip, shoe, hopper head, ridge tiles (rolls on their bedding; crested) |
| Walls | string course, plinth, quoins (two courses, long and short), soldier course, timber (half-timbering), hung tiles |
| Openings | sills (stone with a drip, timber, concrete), lintels (stone, concrete), keystone, segmental brick arch, hood mould with its stops, craftsman casing; frames: sash (two over two, horned), Georgian six over six, inter-war casement (bars in the top lights and across the leaves), craftsman grid (four over one), mid-century low house picture, plastic replacement |
| Dressings | louvred and panelled shutters, security grille (no window boxes: the blob plants went 2026-12-20) |
| Doors | four-panel, six-panel, craftsman (three lights over a dentil shelf), half-glazed, plastic; knob, letterbox, knocker at L0; sunburst fanlight; doorcases (pilasters, frieze, cornice; pedimented), each with its fanlight |
| Porches | turned post, craftsman column (tapered on a brick pier with a stone cap), square post, spandrel, balustrade, flat canopy (lead top) and gabled canopy on brackets |
| Bays | corner post (stretched to the storey), cornice with dentils, apron panel |
| Roofscape | gabled, hipped and flat dormers (casement, glass, cheeks in the roof's covering), chimney pots (plain, cannon, crown, cowl), corbelled stack cap with flaunching, vent pipe, rooflight |

**Frames.** A wall piece has the wall's face at z 0, out along +z; only what sits in a reveal (sills, frames,
doors) goes behind it, to the glass's plane or hidden by it. Runs are a metre along x and stretched by their
instance along their length, which leaves their sections exact (gutters, courses, sills, lintels, cornices,
ridges, bargeboards, balustrades); runs of repeated parts are laid as whole metres. Frames and doors are built at a
usual size (a sash 0.95 x 1.6, a casement 1.5 x 1.2, a door 0.9 x 2.05...) and stretched to their opening, within
about a quarter so bars stay bars. Dormers are built for a 30-degree roof and bury their backs in a steeper one.
No instance is mirrored (a negative scale turns a module inside out under the city's culling): handed parts are
placed the other way round instead (the left bargeboards climb from the eaves, the right fall from the apex).

**Materials.** The kit has its own (`PMAT_HTRIM` on in `pmodel.h`), shaded by the houses' code, not the vendors'
(`shadeHouseKit`, `shaders/city/house.glsl`): trim, a dormer's or canopy's roof and hung tiles go through
`shadeHouse` itself (the shells' trim paint, roof sets and clay); stone, brick and cement take the shells' palettes
and sets mapped in the world, so a stretched course keeps its grain; terracotta, rainwater goods (black iron, white,
grey or brown plastic), lead, black ironmongery, stained timber, white plastic, plants and the shells' glass are
painted there. The colours are the unit's, in the instance (`house_surf.h` `HOUSE_KIT_*`: trim, door, brick and old
stock, stone, rainwater goods in the flags; the roof's covering and colour in the part byte), so one module serves
every house. The kit lights as the shells do: neither takes the ray-traced lamp shadows or the sky trace yet (TODO).

**Measured** (`pmodel_lab --only house`, 2026-11-17): 44,890 triangles over the kit's three levels (the whole
library 381,476, 21.3 MB, built in 191 ms at start-up); the library's budget raised from 340,000 to 400,000. No
support loops (their L0 was three times heavier for nothing a street view shows). Each module's budget is its
measure plus a tenth. The vignettes (a style's street side dressed over stand-in walls and roofs):

| Vignette | Instances | L0 | L1 | L2 |
|---|---|---|---|---|
| Victorian terrace (two-storey canted bay, sashes, hood mould, hopper, crested ridge, stack with four pots) | 61 | 16,600 | 7,500 | 3,600 |
| Georgian (three storeys of six over six, keystones, quoins, string course, pedimented doorcase, cornice) | 77 | 16,800 | 10,300 | 3,900 |
| Craftsman bungalow (knee braces, rafter tails, tapered columns on piers, grid windows in casings) | 27 | 4,000 | 2,100 | 1,200 |
| Inter-war semi (square bay, half-timbered gable, scalloped bargeboards, hung tiles, gabled canopy) | 66 | 18,700 | 8,200 | 2,700 |
| Roofscape (three dormers, rooflight, vent, gothic bargeboards and finial, four pots, ogee gutter) | 35 | 11,000 | 6,300 | 2,400 |
| Post-war (plastic windows and door, concrete sills and lintels, flat canopy, a grille) | 31 | 7,400 | 5,300 | 1,500 |
| Southern (panelled and louvred shutters, a grille, a fanlight) | 23 | 8,500 | 3,000 | 1,200 |

All within the 150 instances a house. L0 is drawn within 8 m only, L1 to 30 m; a house's L1 dressing is
2,000-10,000 triangles.

## The character layer (HM5)

The kit set down on the houses (`src/gen/home_character.c`): a second grammar over the shells, run on the near
shell's own solids before its faces are emitted (`home_shell_kit`), its instances riding in the near layer.

**The sets.** Style and affluence choose a row's set (`home_char_set`: the street's windows' frame, sill and head
and the rest's, door and surround, gutter and its colour, hopper or swan neck, eaves, the street's gables, ridge,
the front's reliefs, shutters, boxes, grilles, porch posts, spandrels, balustrade, door canopy, dormers). A row or a
pair is built as one and shares it; each unit then draws its upkeep and its owner's changes:

| Upkeep | Share (affluence a) | What it moves |
|---|---|---|
| kept | 0.45 + 0.35a | the row's set as built |
| tired | 72% of the rest | replacements 1.4 times as likely; shutters taken down |
| run-down | the rest (about 10% at middling affluence) | replacements 1.8 times as likely; grilles on the ground floor (two in five) |

| Owners' changes | How often |
|---|---|
| replacement windows (plastic in Britain, vinyl in North America; the mid-century low house's picture window kept) | Victorian 15%, Georgian 6%, inter-war 25%, post-war 20%, rowhouse and triple-decker 18%, builder's colonial and mid-century low house 15%, craftsman 10%, southern Europe 12%, elsewhere 10%; times the upkeep's factor; otherwise the back alone 12% |
| a door of their own (plastic in Britain, a steel six-panel in North America) | 18%, times the upkeep's factor |
| plastic gutters where the row's were iron, or a colour of their own | 30% (times upkeep), 12% |
| a canopy of their own (flat for gabled, gabled for flat) | 12% |
| a loft conversion's flat dormer at the back (Britain); a gabled one (craftsman, builder's colonial) | 20-35% by affluence; 10% |
| a dormer on the street's slope (Victorian gabled, inter-war hipped; a craftsman row's flat ones as built; HM5n2b1: the builder's colonial's three are its row's, not an owner's) | 20%, 20% |
| porch posts their own (turned for plain or the other way; spandrels with turned posts, half the time) | 15% |
| rooflights on the back slope; a soil vent | modern 40%, Britain and southern Europe 20%, else 5%; Britain and North America 50% |

**What goes where.** Every window the shell cut gets its frame (several lights side by side where the opening is
over a third wider than the frame's usual size), sill and head (brick heads only on brick walls; a Georgian top
floor's plain lintels); the street's windows shutters where the wall has their width free each side, boxes on the
upper floors; ground floor grilles by the row's custom or the owner's upkeep. Bays get a frame, sill and apron in
each light, a cornice round each storey's head and posts on their corners. Doors get their leaf (an enclosed
porch's own door half glazed) and the surround the row's set gives where the wall has room (a doorcase only on a
bare front, a fanlight also at the back of a recess); a porch `HP_CANOPY` gets the kit's canopy unless a doorcase
stands there (Georgian). Open, lean-to and veranda porches get the set's posts, spandrels on turned posts, a
balustrade off the steps. Every eaves of a pitched roof gets a gutter where nothing stands in its way (stop ends
but at a party wall); a main's, wing's, outrigger's or extension's longest run a downpipe at a corner or a party
wall; brackets under a front's eaves (scaled to the overhang), rafter tails along the walls (not round a hip).
Street gables get bargeboards and a finial, half-timbering; every craftsman gable knee braces (the shell's
craftsman verges now reach as far as the eaves, to 0.75 m). Ridges and hips get their tiles (none on shingle or
sheet); stacks their corbelled cap and a pot a flue; fronts their plinth (to the floor's height), string course
at the first floor, cornice under a parapet, hung tiles between the storeys, quoins on free corners.

**The rules, as checks with logged repairs** (`repair char-<rule>:`; `home_lab`'s counts a unit, 2,600 rows an
archetype): downpipes (none where both ends of the run are blocked: 0.013-0.036), dormers (none where the slope has
no clear place: 0.005-0.007), shutters (0.02-0.03), doorcases and fanlights (a plainer surround: 0.05-0.06), quoins
(0.001-0.003), canopies (a smaller one, or none: under 0.001), a front door left with no porch, canopy or doorcase
(0.001), bargeboards (the verge meets another roof), the budget (2 detached houses in 2,600 over 150 even dressed
lean, the most 156; none of the semis or terraces). Nothing is placed through a roof plane or another solid: every
run is sampled along its line against the shell's solids.

**Trim.** The frames, bays' posts and cornices, doorcases and porch posts take the unit's trim colour, so a row
whose trim drew black or dark green read as black holes or green bays from end to end. Victorian, Georgian and
rowhouse rows' trim is now white, cream or grey (`FIN` in `home_shell.c`); owners still paint their own (one
in five).

**Coverage** (the user, before sign-off: "the modules prepared had a lot more options than you've used"). The first
pass built the whole kit but placed little of it: bargeboards, finials and half-timbering only on gables facing the
street (Victorian and inter-war mains face the street with their eaves, so almost none), a fanlight never fit a
Victorian recess (its head 0.15 m too low) and was hidden under a canopy, the surround test counted a recess as
blocked (the body still holds its space), and plastic replacements were set high for the setting (the most placed
module of all, eight a house). Now: the gables seen from the street (their own and the sides', never the back's)
take bargeboards, finials and half-timbering; a fanlight shrinks to the room under a recess's head or a porch's
ceiling (0.3 m at least) and a canopy lifts over it; replacement rates are halved; owners swap
porch posts. `home_lab` checks it: each North American and British style's signature pieces on at least a set share
of its units (43 pieces: a Victorian's sashes, hood moulds, bays, gothic bargeboards, finials, fanlights, hoppers,
brackets, string courses and crested ridges; a Georgian's six over six, keystones and doorcases; an inter-war's
casements, scalloped bargeboards, half-timbering, hung tiles, bays and soldier courses; a craftsman's rafter
tails, knee braces, columns, grids, casings and door...), and `home_lab N --coverage` prints every style's share of
every module. Before and after, a Victorian unit: gothic bargeboards 10% to 44%, finials 10% to 44%, fanlights 19%
to 73%, original sashes 65% to 83%; an inter-war's scalloped bargeboards 13% to 25%, half-timbering 4% to 13%,
original casements 47% to 73%. Still rare by the houses' own make-up: spandrels and turned posts (6%: Victorian
porches are mostly recessed or canopies in tight yards), gabled and hipped dormers (most slopes too short or steep).

**Departures.** Wall reliefs are instanced, not merged: a course is one stretched instance a wall, so merging saves
nothing. Lights split rather than stretch. Doorcases' fanlights stand on the wall's face over the door, not in the
opening (their glass is opaque, set back in the doorcase's frame). Dormers stand on the slope with no opening cut
(their backs are buried in the tiles; only roofs of 30-52 degrees take them).

**Measured** (2026-11-17). `home_lab`, 2,600 rows an archetype, both mirrors: 76 instances a detached house (the
most 156), 59 a semi half (150), 44 a terrace unit (149); the dressed near shell 0.12-0.14 ms a unit (the bare one
0.12-0.16 for both levels); no instance mirrored, none different twice, no bad face or z-fight in a dressed shell.
Most placed a house: plastic frames 8, ridge rolls 8, pipe clips 6, sills 6-9, gutter stop ends 4. In the game
(noon, the slice's views, two runs each, `--homes bare` against the default):

| View | Bare | Dressed | Kit drawn |
|---|---|---|---|
| From the air (150 m out, 90 m up) | 7.94 ms | 7.94-7.96 (+0.0) | 649 instances at L2 (past 120 m the kit is gone) |
| Down the street, 30 m | 3.39-3.69 | 3.56-3.58 (+0.0 to +0.2) | 1,768 |
| At the front, 10 m | 3.22 | 3.38-3.46 (+0.16 to +0.24) | 1,801 (115 at L1) |
| Over the roofs (40 m out, 22 m up) | 5.13-5.14 | 5.30 (+0.17) | 1,940; 458 in the TLAS |

Within the budgets (+0.5 ms on the ground, +1.0 from the air). The pool fell a point (the shell lost its stack
caps and posts to the kit).

## The shared retrofit kit (HM5c1)

The user's concept sheets (`docs/reference/international-residential`, 2026-11-20: one sheet a style, panel 1 the
house as built, panels 2-6 its Neon City retrofits) put the same things on every house of every region, panel 1
included: black tanks and steel ones on the roof or on tall stands, solar panels on the slopes and on canopies with
downlights under them, copper and steel pipes up the walls, meter boxes, a lantern or a bulkhead by the door,
aerials, railings round flat roofs, breeze-block screens, pots, vines and plants trailing over parapets, gates
over doors and razor wire. HM5c1 is that kit, on **every house of a style with a sheet, retrofitted or not** (the
user); the six North American and British styles without one (craftsman, Spanish, mid-century low house, builder's colonial, triple-decker,
modern) keep HM5's look. The insertions of panels 2-6 (box bays, cantilevers, struts, stair towers) are HM5c2's.

**The modules** (`src/gen/pmodel_retrofit.c`, `PMK_R_*`, 33 at three levels, frames in `pmodel_retrofit.h`; houses'
modules, so shaded by `shadeHouseKit`):

| Group | Modules | Sheets' panels |
|---|---|---|
| Roof | solar panel and a row of three (framed cells on clamps), canopy post (80 mm SHS on a base plate) and beam (140 x 60 RHS), downlight, LED strip; a black 1000 litre tank (ribbed, its lid, outlet and overflow; scaled for 500-2000 litres), a steel tank on legs, a braced stand bay (1.5 m, stacked) and its platform; a Yagi aerial and the old cross aerial on a mast | every panel 1-6's roofs; Victorian 1 (panels on the slope, a steel tank), inter-war 1-6 (canopies over the roof, black tanks, cross aerials), Africa block 1, 3-5 (tanks on tall stands) |
| Services | copper and steel pipes, their elbows (collared sockets), a gate valve, saddle clips, a meter cabinet with a conduit | RCC 1-6, shophouse 2-6, self-built 1-6, Georgian 1-6 (pipes and meters up the fronts) |
| Screens | breeze-block panels (diamonds, rings: three blocks of 0.4 m by three), a roof railing, a security gate (bars and a lattice, padlocked), a sheet gate, razor wire | Africa block 1-6, MENA villa 2-6, RCC 2-3, inter-war 3, 5 (boundaries, HM7's); RCC, self-built and shophouse roofs (railings) |
| Lights | a coach lantern on its bracket, a bulkhead | Georgian 1-6, Victorian 1, MENA 1-6 (lanterns), Africa and Japan (bulkheads) |
| Plants | a trough (the pots with a shrub or a palm were taken out 2026-12-06: they looked bad and floated), a climbing plant's card (HMv, below), trailing plants | every sheet: bougainvillea (MENA, Southern Europe, South Asia), vines up the fronts (inter-war 2, Georgian 2, 4, 5), plants over the parapets (shophouse 2, 4, 6) |

New materials (`PMAT_HGALV` on): galvanised or grey-painted steel with rust weeping from it, copper going brown
with some verdigris, tank plastic (black; a few blue, green or cream), solar cells under glass (a grid of 0.16 m cells,
the city's grime on the glass), breeze concrete (bare or limewashed), flowers (magenta, orange, red, white), and two
that glow: an LED's diffuser and a lantern's glass. A house's lights share their unit's seed (`homes.c`), so they
go on together, by the lamps' photocells (on all day under the cities' deck) and a share of houses by the hour
(`houseLightOn`). They are emissive only: lighting the walls round them (the light table, ray-traced shadows) is
HM6's. Downlights and LED strips cast no shadow. 23,018 triangles over the three levels (the library 404,400; its
budget raised to 430,000); every module watertight; budgets their measure plus a tenth.

**The grammar** (`src/gen/home_retrofit.c`, after the character layer on the same near shell). Each unit's owner
chooses (no row-wide set: neighbours differ), from its style's region's profile (the chances below), the row's
affluence (solar, canopies, LEDs, lanterns, steel tanks and plants rise with it; gates, razor wire, tanks on stands and
the old aerials with poverty) and its upkeep (tired and run-down thin the plants and lights, add gates and wire):

| Region (sheets) | Tanks | Solar | On a flat roof | Walls and door |
|---|---|---|---|---|
| Britain (Victorian, Georgian, inter-war, council) | 0.55: a cradle by the ridge, a flat extension's roof | 0.6: panels on a slope, a frame over the ridge (0.3) | railings 0.4 | copper risers, a meter, a lantern (Georgian pairs), cross aerials on the stacks, vines |
| North America (brownstone) | 0.6, steel | 0.55, canopies | railings 0.6 | lanterns at the stoop, pots up it |
| Southern Europe | 0.6 | 0.6 | railings 0.5, plants over the parapet | bougainvillea, pots, palms |
| East Asia | Japan 0.1, China and Korea 0.7 | 0.45 | railings 0.6 | meters (a bank in Japan), bulkheads |
| South-East Asia | 0.8 | 0.6, canopies | railings 0.7, trailing plants 0.6, breeze 0.4 | copper risers, plants, gates 0.35 |
| South Asia | 0.95, black; stands 0.35 | 0.5 | railings 0.8, breeze 0.5 | banks of meters, steel risers, gates 0.55 |
| Middle East | 0.9, low stands | 0.6, canopies | breeze 0.6 | lanterns (pairs), bougainvillea, palms |
| Sub-Saharan Africa | 0.9, on tall stands (2.5-4.5 m) in the yard | 0.4 | razor wire 0.4 | bulkheads, gates 0.6 |
| Latin America | 0.95, black | 0.6, canopies | railings 0.8, breeze 0.5 | meters, gates 0.5 |

Where things go: a flat roof's deck takes its tanks along the back, then a canopy over its front (2.3-2.6 m, the
lights along its street side), then its edges railings, a breeze screen on the street's parapet or razor wire on the
others, plants trailing over the street's parapet (stopping short of the windows under it) and an aerial. A
pitched roof takes its tank on a stand in the yard (where that is the custom), on a flat extension's roof or on a
cradle by the ridge (its legs down to the tiles), panels on a slope (the back mostly, the street's one in three)
or a level frame over the ridge, and an aerial lashed to a stack or on the ridge. On the walls: a light by the door
(a bulkhead over it where nothing stands there), a meter or a bank of them with a conduit up to the eaves, a
security gate over the door, risers (one to three, the street's wall mostly) up to the eaves and into the wall or
over a parapet and down onto the deck, a vine where a wall is clear to a window or the eaves (a trough at its foot),
an LED strip under the street's eaves, a breeze-block wall along a veranda.

**The rules**, as HM5's: every piece keeps out of the shell's solids (sampled), out of the windows and doors with a
margin, off a recess's opening, on its own wall, roof slab or deck, and out of what the character layer set down
there (downpipes, dormers, rooflights, vents, shutters, window boxes, porch posts: the occupancy, `hc_occupy`) and of
its own earlier pieces. A piece that finds no place is a logged repair (`repair char-solar`, `-tank`, `-riser`,
`-wall`, `-terrace`); `home_lab` counts them by reason.

**The budget.** HM5's 150 instances a house is raised to **230** (`UNIT_BUDGET`) for the kit the sheets put on every
house: about 20 more instances a unit on average (the six styles without a sheet included at none), a flat roof's
canopy and terrace 40-60 at most. A unit over it is dressed lean (HM5's), which also drops the retrofit's second vine,
LED strips, trailing plants and screens.

### The vines (HMv)

The kit's first vines (tiles of leaf clumps on stems) read as green blobs. A climbing plant is now one card
(`m_r_vine`: two triangles at every level) standing 0.10 m off its wall (`HR_VINE_DEPTH`), stretched over the plant,
and the leaves are the card's steep parallax down to the wall (`shadeVine` in `shaders/city/house.glsl`).

- **The art** is the user's: one sheet of six plants side by side, generated with their image tool
  (`assets_src/vines/vines_six.png`, clean alpha). `tools/vine_pack.py` cuts each plant into a 256 px cell of one atlas
  (`assets/textures/vine`, `assets/materials/vine.json`), joins its top to its foot along the cheapest seam so the column
  repeats up a wall, fills the colour under alpha 0 from the nearest leaf, and derives the height (0 where nothing
  grows; the column's bulge, the photograph's lit leaves over the dark gaps, flowers over leaves), a normal from the
  softened height, occlusion and roughness (glossy leaves, matt petals). In order: clematis, ivy, wisteria,
  passionflower, bougainvillea, black-eyed Susan (`HR_VINE_*`).
- **The plant by region** (`vine_species`, the profile's bloom share choosing a flowering one): Britain and North
  America ivy or clematis; East Asia ivy or wisteria; Southern Europe and MENA bougainvillea, else passionflower or ivy;
  Latin America passionflower or bougainvillea; South and South-East Asia and Africa black-eyed Susan or bougainvillea.
  One plant a house (its owner's seed). It spreads as wide as the wall lets it, 1.1-2.6 m narrowing by 0.45 m to
  0.9 m, as tall as it can climb (to the eaves or under the first window).
- **The shader** grows the card as columns of the plant's cell, 0.72 m across and a 2.5 m tile, half a column apart
  (a card under 0.94 m takes one column stretched): each mirrored or not and started at its own height in the tile,
  the outer two stopping 0.3-1.6 m short, every top thinning to its highest leaves. The eye's ray steps down through
  the highest column's height (4-16 steps by how many pixels the depth spans; none far off or square on); where it
  reaches the wall with nothing met the pixel is cut. The atlas's alpha sets how many of the pixel's four samples it
  covers (dithered), so far off the leaves thin by their coverage rather than vanish. What the ray met shadows itself
  from the sun and each lamp (`reliefShadow`). The photograph's colour is taken a fifth darker and a little greyer,
  grimier near the ground, darker and glossier in rain.
- **Drawing.** A cut pixel still writes its depth (the kit's shader keeps its early depth tests), so the cards
  (`pm_module_cut`) are drawn after the rest of the kit and left out of the depth prepass: the wall behind takes the
  prepass, and its ray-traced shadows are the vine's. They cast none (a card would cast its whole rectangle). The
  kit's culling sphere now takes an instance's largest stretch (a card is far taller than it is wide).
- **Captures:** `city_test --home [--style S]` also prints up to three `home_vineN` views (each vine's plant and size),
  which `tools/home_capture.py --views home_vine0,home_vine1,home_vine2` takes.
- **Trailing plants** (over parapets, balcony rails, box tops, frame shelves and hexagons' sills) were still the old
  leaf blobs, which close to read as rows of bells (the user's snag, 2026-11-23). `hr_trail` now hangs the same card
  upside down in front of the edge's face (its thinning top become the strands' tips; `shadeVine` takes the card's up
  from its uv, so a hung card's parallax runs the right way) and stands a 0.32 m card of the same plant on the edge
  behind it, both cut edges at the edge's line: 4 triangles a run against ~1,100. The plant by region as the climbers'
  (`home_trail_species`) but never the wisteria, whose flowers would stand up. A short card thins over its top third
  (not 0.7 m), else only its petals were left.

## Each style's body to its sheet (HM5e1)

HM5c1's board put the sheets beside the game, and the user's verdict (2026-11-22) was that the bodies under the kit
missed their sheets: Britain's two-storey pitched terrace, with its porches, surrounds and stoops, stood in for every
other region. HM5e1 builds each style's **body** to its sheet's panel 1 (the checklist in the plan's "HM5e" section);
balconies (HM5e2) and the front walls and gates (HM5e3) follow, then the insertions (HM5c2). The user's calls: three
steps, a board each; the styles to their sheets' 3-4 storeys; shop fronts on rcc 0.3, self-built 0.4, shophouse 1.0.

| Style (sheet) | Body now | How |
|---|---|---|
| rowhouse (Brownstone) | 3-4 storeys, flat behind its cornice, a 1.1-1.5 m stoop; canted bays the main's full height on six rows in ten, masonry (no timber posts or aprons), dark trim | `bayFull`; the bay a flat-topped volume under the cornice |
| georgian | 3-4 storeys (the attic storey's short windows on the top one) | storeys |
| postwar (Council Estate) | no bays; flat door canopies | bay 0, canopy 0.7 |
| villa (Southern Europe) | mostly hipped | unchanged massing (its balconies: HM5e2) |
| townhouse | 3-4 storeys on the street line, half flat with a roof terrace, half a low pitch; doors in a reveal, two in five arched | `street`, `arched` |
| china | one-storey hutong rows under grey tile (a quarter of rows), else 3-4-storey flat concrete blocks; red double doors | the row's roof by its storeys; plank leaves (door pattern 4) |
| korea (walk-up villa) | 3-4 storeys over **pilotis** on four rows in five: the ground storey open on columns (a middle one past 6 m) for parking, the door and stair in a core at the back; flat or hipped (the mansard's stand-in) | `HP_PILOTIS` |
| shophouse | 2-3 storeys, tile pitch behind a parapet front, on the street line over a **five-foot way** (1.6-2.1 m deep behind 0.44 m piers), a shop beside every door at its back | `HP_ARCADE`, shop 1.0 |
| rcc | 2-4 storeys, flat, a **chajja** (a 0.5 m concrete sunshade slab) over every window, units built up unevenly (a storey or two short of the row's tallest on a quarter), shop fronts on three units in ten | chajjas in the shell; `HUnit.storeys`; shop 0.3 |
| bungalow | hipped tile, a deep veranda on most | weights |
| villa (Middle East) | 2-3 cubic storeys, flat, **crenellated** parapets on the street's front and returns, a big arched door (1.2-1.5 m) in an arched reveal, tall rooms (3.0-3.3 m) | merlons on the coping; arched openings |
| courtyard | 1-2 storeys on the street line, crenellated, blank walls but for a few small windows set high, one big arched door (1.4-1.8 m), tall rooms (3.2-3.6 m) | `street`, `arched` |
| block (Africa) | one storey mostly, hipped corrugated sheet at 22-28 degrees, a front veranda on columns | weights, sheet roofs 0.85 |
| walled | two storeys mostly, hipped | weights (the upper veranda: HM5e2; the compound wall: HM5e3) |
| selfbuilt | 1-4 storeys on the street line, flat, built up unevenly (two units in five a storey or two short), shop fronts on two in five | `street`, `HUnit.storeys`, shop 0.4 |
| colonial | one storey on the street line under a deep tile eave (0.6-0.9 m), tall rooms (3.3-3.8 m), an arched door on seven rows in ten | `street`, `arched` |

**Bays** stand only where a sheet shows them: Victorian, inter-war and the brownstone. Every other style's are gone
(home_lab fails a style with any).

**The ground floors.** A five-foot way and pilotis are porches (`HP_ARCADE`, `HP_PILOTIS`) of the recessed family
(`home_porch_recessed`): carved out of the main as a recessed porch is (its ceiling the floor above's soffit, its floor
paved or tiled), the door at their back, no stoop or steps. Pilotis carve the free sides too, leaving columns at the
corners. The walker walks into both (`city_home_outlines` with `walk`: piers, columns and the core); the grass keeps off
their footprints. **A shop front** (`HUnit.shopX0-1`) is an opening 1.8 m wide at least beside the door, in the front
wall or at the back of a five-foot way: `HF_GARAGE` with pattern 1, which `house.glsl` (`houseShop`) draws as a roller
shutter out of hours, else rolled up into its box over the shop lit by its own strip light (shelves of packs, a counter);
most shops keep 7-22, a few all night, a few never open. The ground storey's windows keep off all three.

**A street-line front** (`street`: townhouse, shophouse, courtyard, colonial, self-built) has no front yard (the plots'
front 0, no car pad, no front boundary): its door stands in a reveal 0.3-0.7 m deep carved from the pavement's level, with
no stoop out over the pavement. The rules ask for no front garden of these styles.

**Arched doors** (`arched`: the courtyard house, the Middle East's villa, colonial, two in five townhouses): the door
springs at 1.95-2.2 m, a half circle over it where the storey has room, else a segment (a fifth of its span at least,
else square), its reveal's arch over it; both are convex openings whose heads are tangent planes round the arc. Their
leaves, and China's red gates, are the shell's: a pair of plank leaves, iron-studded, ring handles (door pattern 4); the
kit sets no leaf, surround or canopy at them (its doors are square: HM5b1's carved surrounds).

**Unevenly built rows** (`HStyleDef.uneven`, flat rows only): a unit's own storeys (`HUnit.storeys`, never over the row's
main, which keeps the tallest); `home_unit_vol` gives a slice as it stands, and the shell, its far shell, the dressing and
the retrofit's walls and decks all build from it. Where a unit stands over a lower neighbour its party wall shows blank
above the neighbour's roof and its deck takes a parapet on that side; the dividing parapet stands to the lower one's top.

**Also:** door widths and storey heights by style (`doorW0-1`, `storeyH0-1`); steps' finishes to the sheets (stone and
concrete for the orange tile on most); a part against a party wall (an outrigger back to back with its neighbour's)
stops its verge or eaves at the wall; styles that build no chimneys build none on their terraces' party walls either.

`home_lab` surveys each style's body (storeys, the share 3+, flat roofs, bays, on the street line, five-foot ways,
pilotis, shop fronts, arched doors, built up unevenly) and fails a style short of its sheet; its new rules (`recess`:
carved out of the front of its main, under its first floor, a five-foot way's piers left standing; `shop`: in its unit,
clear of its door) are broken on purpose and caught.

## Balconies (HM5e2)

The second step of HM5e: the balconies each sheet's panel 1 shows (the plan's checklist), as a family in the graph
(`HBalcony`, `src/gen/home_balcony.c`), placed after the repairs (the volumes are final) from a stream of their own, so
every style without balconies keeps its houses exactly.

| Style (sheet) | Kind | Where | Units with any (home_lab) |
|---|---|---|---|
| georgian | **balconette**: an ornate iron rail (a band of rosettes under the handrail) on a 0.26-0.32 m stone ledge | every first-floor window, the row as one (an owner leaves it off one time in ten) | 0.73 |
| townhouse | **slab**, small (0.45-0.7 m), plain iron rail, stone consoles on four in five | every upper window its own (four in five) | 0.86 |
| villa (Southern Europe) | **slab** 0.8-1.2 m, iron rail, consoles on three in five | over the first floor's middle bay or two | 0.62 |
| china | **slab** with a steel rail, a third **glazed** | the flat blocks only, stacked, a bay or two | 0.53 |
| korea | **glazed** (a solid upstand, sliding glass to the slab over it) or **slab** with a steel rail, half each | over the pilotis on every storey, broad (two bays to wall to wall) | 0.86 |
| linkhouse | **slab** 0.9-1.2 m, steel rail | one first-floor bay | 0.49 |
| rcc | **slab** 0.9-1.3 m, steel rail | a bay or two, stacked on most storeys; chajjas shade the other windows (none under a balcony) | 0.74 |
| selfbuilt | **slab** 0.6-0.8 m, out over the pavement, one in seven never railed | a bay to wall to wall, stacked on some | 0.51 |
| villa (Middle East) | **loggia** carved 1.2-1.6 m in, under an arch on seven in ten, iron rail across its mouth | over the door, a bay or two | 0.80 |
| walled | **veranda**: the upper storey's front carved 1.8-2.4 m deep between 0.3 m piers (openings at most 3.2 m), a balustrade in each | the first floor's whole front | 0.41 (two-storey houses only) |

Victorian, inter-war, post-war, brownstone, Japan, shophouse (its louvred French windows are HM5b's), bungalow,
courtyard, block and colonial have none, and home_lab fails any that grows one. The chajja (an RCC window's sunshade
slab) was HM5e1's.

**The geometry.** A balcony stands on its unit's slice of the main's front, across whole bays of the window rhythm
(`home_front_bays`: a window a bay of about 2.7 m, as the shell lays them), so the window behind it becomes a **French
window** (`home_french_width`: 0.9-1.5 m, its sill a 3 cm threshold over the floor, its head 2.2 m up; the kit's
`h_win_french`, two glazed leaves on kick panels under a top light, no sill or window box). Its slab is a shell solid at
both levels (`SK_BALC`, 0.18 m deep, its top 4 cm under the floor: a step down out of the window), so it joins the wall
by the CSG and casts the shell's shadows (the walker's collision is the plan's outlines: every balcony is overhead);
a balconette's ledge is 0.12 m of stone; a glazed one adds a 0.12 m upstand (the unit's wall)
and the slab over it (the next storey's balcony where one covers it). A loggia is an opening carved into the body (its
ceiling, its tiled floor, an arched head as the doors' are), a veranda one carve an opening plus the space behind each
pier; their French windows stand at the back, one in each opening.

**The rules** (`home_check_balconies`, called by `home_validate`; `home_lab` breaks one on purpose, `balcony`): an upper
storey its unit has (an unevenly built unit's short top has none); within its unit's slice, 0.3 m off a party wall or a
corner, 0.9 m wide at least; a projecting one over its own plot, 0.3 m inside the boundary, or at most **0.8 m over the
pavement** from a street-line front (the townhouse's and self-built's, as such balconies are); a carved one leaves 3 m
of body behind it; nothing rising under it in front of the wall (a porch, a bay, a canopy) within reach of its slab; its
French window under the eaves; two on one storey of a unit 0.2 m apart at least. Where the chosen bays fail, the nearest
that fit are taken. Two repairs make room instead: **a balcony over a door canopy** (0.6 m deep at least, the door's
whole width under it) takes the canopy's place, its slab sheltering the door (the door rule accepts a porch, a canopy
or such a balcony); and **a veranda or loggia over a ground-floor porch** has the porch roofed flat under its floor (a
double veranda).

**The dressing** (`hs_balconies`, before the retrofit layer, which keeps out of the balconies' boxes): rails along the
front and back to the wall at both ends (plain or ornate iron with an end post, the retrofit kit's steel tube rail, or
HM4's turned balustrade on a veranda), the glazing along an enclosed one's front and ends, stone consoles under the
Southern European slabs; and the owners': plants trailing over the
rail, an LED strip under the slab's edge (most in East Asia). Kit `h_win_french`, `h_rail_iron`, `h_rail_ornate`,
`h_rail_post`, `h_glazing`, `h_console` (`pmodel_lab`).

## Boundaries and gates (HM5e3)

The third step of HM5e: the front walls, railings, fences and gates each sheet's panel 1 shows (the plan's boundary
column). HM2's garden always planned them (`HBound` lines along the street, between the front yards and round the back,
`HGate` gaps for the path and the drive) but nothing drew them. `src/gen/home_bound.c` gives them their style's heights,
tops and gates from a stream of its own (`home_bounds`, after the garden is laid), so the rest of every house is as it
was; the shell builds the solid parts, the kit what stands on them.

| Style (sheet) | Front | Gates | Also |
|---|---|---|---|
| rowhouse (Brownstone) | spear-topped area railings 0.9-1.1 m on a stone kerb | iron, on iron posts | iron rails up both sides of the stoop |
| victorian | a dwarf brick wall 0.45-0.7 m under spear railings (six rows in ten), or railings on a kerb | iron | |
| georgian | spear-topped area railings 1.0-1.2 m on a stone kerb | iron | stoop rails |
| interwar | a low brick wall 0.6-0.9 m, piers every 2.4 m, short iron railings on half | iron | |
| postwar (Council Estate) | a low brick wall 0.5-0.8 m, piers at its ends and gates, railings on half | iron | |
| villa (Southern Europe) | a rendered wall 0.7-1.0 m under iron railings, piers every 2.6 m | iron; a pair across a drive | lanterns on the gate piers (seven in ten) |
| japan | galvanised welded mesh over a block plinth (eight in ten), or a block wall | mesh | |
| china | the courtyard wall, grey brick 2.0-2.5 m under a tile cap | the gatehouse: deep piers, a lintel wall and a tile roof over red plank doors | |
| korea | a low wall 0.9-1.2 m; the pilotis' parking open to the street | steel bars | |
| linkhouse | painted steel railings over a rendered plinth, piers at ends and gates | steel; sliding across the car porch | lanterns (four in ten) |
| rcc | a rendered wall 1.0-1.4 m, a breeze band on a quarter | steel bars; sheet steel across a drive | |
| bungalow | a rendered wall 0.55-0.75 m under pierced ring blocks, piers every 2.5 m | iron | lanterns (eight in ten) |
| villa (Middle East) | a rendered wall 1.9-2.6 m, capped piers every 3 m | pierced steel, a pair across the drive | lanterns (nine in ten) |
| block | breeze blocks 0.9-1.2 m on a solid plinth (no wall on 15%) | sheet steel | |
| walled | a rendered wall 2.0-2.3 m, a breeze band under the coping on half, piers every 3 m | sheet steel, a pair across the drive | razor wire on the copings, the gate kiosk (beside a gate, its front in the wall's line), lanterns |

The street-line styles (townhouse, shophouse, courtyard, self-built, colonial) have none; North America's styles without a
sheet keep theirs planned and undrawn (`HBoundSet.drawn`). Hedges, and the timber fences behind the houses, are HM7's;
so are a compound's side and rear walls' detail (they are built plain).

**The geometry.** A drawn boundary (`home_bound_drawn`: walls, railings, and fences with a top) stands inside its plot:
the street's line from z 0 back by its thickness (`BOUND_T` 0.22 m, a railing's kerb 0.3), an outer side line in from the
plot's edge, a party line straddling it (`home_bound_rect`). The wall, kerb or plinth is a shell solid (`add_bounds`) with
a coping (a slab 4 cm proud each side, or China's tile cap: a ridge of the house's covering); a breeze band's coping
sits over the band. **Piers** (`home_piers`) stand at a front's ends (a party line's straddling it, a row end's set in),
at every gate (set back into the wall so the opening keeps its width), and along the wall every `pier` metres; a stub of
wall between two gaps is one pier. A party line's pier stands on the lower unit's ground and reaches the higher one's
top. Piers take a cap 4 cm proud. Far off (past 220 m) only walls 1.5 m and taller are built (their solid part, no
copings or piers): the compounds' and China's.

**The kit** (`hs_bounds`, after the balconies): the tops run between the piers (iron and spear railings, painted steel,
mesh in 1.8 m panels with a post at the end, breeze-block or ring panels stretched to whole blocks); gates' leaves
between the piers (one leaf, a pair, or a sliding one with its track; the retrofit kit's bar and sheet leaves, and the
new iron, pierced, mesh and steel ones); a railing's gate hangs on iron posts; lanterns on the gate piers' street faces;
razor wire along a compound's front copings; a stoop's rails (a newel, the sloped handrail, balusters on each tread, the
level rail to the door). The retrofit layer keeps off the walls' tops and the gates' swing. New modules: `h_rail_spear`,
`h_gate_iron`, `h_bar_iron`, `r_fence_steel`, `r_fence_mesh`, `r_gate_pierced` (`pmodel_lab`).

**China's gatehouse** and **the kiosk** are shell solids: the gatehouse's piers (0.5 m, deeper than the wall), its lintel
wall, a gabled tile roof along the wall and the plank leaves (door pattern 4, the house's red) both faces; the kiosk
(1.8-2.2 m square, `HE_KIOSK`, six compound rows in ten where the yard has room) a rendered room with a window to the
street and a door to the yard under a hipped roof of the house's covering. The wall is cut where the kiosk stands.

**The rules** (`home_check_bounds`, called by `home_validate`; `home_lab` breaks two on purpose, `gate` and `kiosk`): a
gate stands in a gap of its unit's front (no boundary across it); a pair's leaves 0.45 m at least; a sliding leaf has a
wall at least its width beside it to run behind (else it is a pair); gates and walls at most 3 m; a kiosk on its plot,
its front in the street's line, 0.3 m clear of the house, on no path, drive or car, the wall cut there. Owners in poorer
rows of South Asia, Africa and Latin America swap an iron gate for a steel security gate. `home_lab` surveys each style's
fronts (built, kinds, tops, mean height, gates, gatehouses, kiosks, razor wire, lamps, stoop rails) and fails a style short
of its sheet, or one without a sheet or on the street line that builds any.

**The walker** collides with the walls, piers, shut gates, gatehouse piers and kiosks (`city_home_outlines`, now up to
256 outlines a row), and the grass keeps off them.

## Retrofit insertions (HM5c2)

Panels 2-6 of every sheet are the same house since its owners rebuilt bits of it: boxes cantilevered off the front, bays
rebuilt rounded, angled frames, hexagons, fins, screens, stairs, towers, unfinished storeys, rooms on the roof. HM5c2 builds
them in three steps (the user's split, 2026-11-23): **HM5c2a** boxes and rounded bays and how an insertion joins its house;
HM5c2b frames, hexagons, fins and grids, tall screen strips; HM5c2c stairs, stair towers, unfinished storeys, roof rooms. The
plan's "HM5c2" section holds the survey of each sheet's panels and the table below comes from it.

**The draw** (`src/gen/home_insert.c`, `home_inserts`, after the boundaries: everything else of the house is final). Three
units in five are retrofitted (the user, 2026-11-20), each owner drawing one kind (seven in ten) or two from the style's
table, among the kinds the unit's body can take at all (a box needs an upper storey or a bay to replace, an unfinished storey
or a roof room a flat roof, a stair tower a front yard). Every draw is kept in `HGraph.insPlan`, built or not: the user chose
the final table from the start, so a unit whose kind is a later step's stays plain until then, and each board shows its
kinds at their final density. The draws are hashes of each unit's own seed, so no other part of a house moved, and HM5c2b/c
add builders without moving HM5c2a's boxes. The styles without a sheet have none.

| Style | Kinds drawn (weights) | Boxes' makes |
|---|---|---|
| victorian | box 0.45, round 0.25, screen 0.25, fins 0.05 | glass 0.6, concrete 0.25, screen 0.15 |
| georgian | box 0.25, fins 0.2, hex, tower, roof room 0.15, screen 0.1 | glass 0.85 |
| interwar | round 0.4, box 0.25, screen 0.2, frame 0.15 | glass 0.7 |
| postwar | box 0.5, frame 0.35, screen 0.15 | concrete 0.6 |
| rowhouse | box 0.35, round 0.2, frame 0.2, tower 0.15, screen 0.1 | glass 0.75 |
| villa (SEU) | box 0.3, round 0.25, roof room 0.2, frame 0.15, stairs 0.1 | screen 0.5, concrete 0.4 |
| townhouse | box 0.6, round 0.15, fins 0.15, screen 0.1 | concrete, screen 0.45 each |
| japan | box 0.45, fins 0.35, hex 0.2 | concrete 0.5, container 0.4 |
| china | box 0.7, screen 0.2, frame 0.1 | concrete 0.4, glass (caged) 0.3, screen 0.3 |
| korea | box 0.35, round 0.25, stairs 0.2, roof room, screen 0.1 | concrete 0.5, screen 0.4 |
| shophouse | box 0.45, round, screen 0.2, stairs 0.15 | screen 0.4, concrete, glass (caged) 0.3 |
| linkhouse | box 0.55, frame 0.25, round 0.2 | screen 0.6, glass (caged) 0.25 |
| rcc | box 0.4, stairs 0.2, round, unfinished 0.15, screen 0.1 | screen 0.45, glass (caged) 0.35 |
| bungalow | frame 0.3, screen, roof room 0.25, fins 0.2 | (one storey: no boxes) |
| villa (MENA) | box 0.45, frame 0.25, round, screen 0.15 | screen 0.7 |
| courtyard | box 0.6, frame 0.25, roof room 0.15 | screen 0.8 |
| block | unfinished 0.8, screen 0.2 | |
| walled | box 0.35, round 0.25, frame 0.2, fins, screen 0.1 | screen 0.6 |
| selfbuilt | box 0.3, frame 0.25, stairs 0.2, round, roof room 0.1, unfinished 0.05 | concrete 0.4, screen 0.35, container 0.25 |
| colonial | box, frame 0.25, screen 0.2, stairs, roof room 0.15 | concrete, screen 0.5 |

**Where a box or a rounded bay goes** (HM5c2a). On its unit's slice of the main's street front, across one or two whole bays of
the front's window rhythm (`home_front_bays`, as the balconies), so the windows beside it keep their places. Where the unit
has a bay (Victorian, inter-war, brownstone), a rounded bay most times (a glass or concrete box often) is built **in the bay's
place**, on the ground: the bay is gone, the new front up to 0.7 m wider each side (never over the door) and 0.2-0.5 m deeper,
within the front yard's margin, rising a storey over the old bay a time in three. Otherwise it hangs from the first floor (the
second, a time in four, on a taller house), one storey or two (a glass box three), 0.8-1.6 m out; a container one storey. Bays
without a balcony are tried first, the nearest to the drawn ones, then fewer storeys; a balcony is taken in only where no free
bay will do.

**The rules** (`home_check_inserts`, in `home_validate`; `home_lab` breaks one on purpose, `insert`): on its unit's slice,
0.3 m off a party wall or a corner (`INS_PARTY`); out over its plot to 0.3 m of the boundary, or at most 0.8 m over a
street-line front's pavement (`INS_STREET`, the balconies' figure); hung from a storey its unit has, its top under the eaves'
overhang, slab and gutter on a pitched roof, at the deck of a flat one, under a balcony over it (and that balcony's consoles);
its top storey with room for a window; nothing rising under it in front of the wall (a porch, a bay, a canopy) but a flat porch
roof it rests on (the walled compound's double veranda); on the ground only in its yard's projection margin and off the door,
the path, the drive, cars and the boundaries; no balcony of its unit on its storeys, no glazed balcony's cap under it; the unit's
door still sheltered; a unit's two insertions apart. **What it displaces**, each logged (`repair insert:`): the bay it replaces;
a door canopy under a box at the first floor that covers the door (its soffit is the door's shelter: the door rule accepts a box
as it accepts a balcony, `home_door_insert`); the balconies on its storeys (taken in: `HInsert.took`); a tree's place under a
grounded one.

**How it joins the house** (`src/gen/home_shell_ins.c`). Every insertion is convex solids (`SK_INS`) added to the shell before
its windows are cut, so `add_windows`' "something stands in front" test sees them and **no window is cut behind one**; its back
runs 0.05 m into the wall, and the CSG removes the wall behind it, as a balcony's slab joins. Its own windows are openings carved
into it, their reveals its finish, their frames modern dark paint. A hung one's floor slab is 0.22 m under its storey's floor
(`INS_SLAB`: over every recess's ceiling, which sits 0.25-0.35 m under it; at 0.3 a box's underside lay in a recessed porch's
ceiling's plane, home_lab's z-fight check found it).

| Make | Near | Far |
|---|---|---|
| concrete box | one solid of cast concrete (`HW_CONCRETE`: the PBR concrete set under panel joints every 1.2 x 0.6 m; pale cream, greys, buff, and the faded pink, mint and ochre the South Asian and Latin American sheets paint them), a window a storey across its front, on a deep one a narrow window in its sides | one solid, the house's windows painted on it at its storeys |
| screen box | the same, with a recess a storey across its front, glass at its back; the kit's breeze blocks (diamonds or rings) stand in its mouth, so a lit room glows through the lattice at night | as the concrete box |
| steel-and-glass box | painted steel bands at its foot, its floors and its top, posts at its corners, glass between them 0.05 m in (glass on a solid's faces, each face a pane: `emit_all` gives it its uv and size), mullions painted about a metre apart (`HG_CURTAIN`); black, grey or bronze steel; in South and South-East Asia and China mostly a cage, the kit's grilles over every pane | one solid of glass |
| container | one solid of corrugated sheet (the roofs' metal set on its walls, ribs upright; grey, rust, red, green, blue), a window or two | the same |
| rounded bay | bands of one convex plan whose front corners are rounded (3-6 chords a quarter by its radius): a plinth or spandrel, ribbon glass 0.08 m in, the head, a cornice slab 0.1 m out over its top; concrete, or the house's own render repainted | its plan at two chords a quarter, plain |

Every pane of one insertion's storey shares its key (`HOUSE_AUX_SHARED`, house.glsl), so a ribbon window is lit, and its blind
drawn, as one room. **The dressing** (`hs_inserts`, after the boundaries, before the retrofit layer, which keeps clear of it):
an LED strip along a hung box's soffit or downlights under it (most in Asia, the Middle East and Latin America; by affluence and
upkeep), a screen box's breeze blocks, a cage's grilles, plants trailing over a box's top. **The walker and the grass** keep off
one standing on the ground (`city_home_outlines`).

**Measured** (`home_lab`, 10,000 rows an archetype): every row accepted at level 0, none invalid or different twice, the rule
broken on purpose caught every time; shells (2,600 rows) with no bad face, none different twice, no z-fight. Retrofitted 0.59-0.62
of units in every style with a sheet, none in the rest; of the units drawing a box or rounded bay, 0.74-1.00 found a place (the
Victorian's and inter-war's tightest, 0.77 and 0.74: bays, porches and stoops fill their fronts). Built a unit: boxes 0.13-0.41,
rounded bays 0.06-0.22; on the ground in a bay's place 0.43 (brownstone) to 0.76 (inter-war) of those styles' insertions.
Against the same code with insertions off: the near shell +13 to +15 triangles a unit (805 a detached house, budget 1,000; 649
a semi half and 562 a terrace unit, budget 700), the far shell +3 (57, 55, 51; budget 60), the kit's instances a little fewer
(covered windows lose their frames). In the game (noon, Korea forced over Los Angeles' slice: its boxes and rounded fronts
are the densest; three runs each, the same build with insertions off): at an insertion from 10 m 3.99 ms against 4.09 (the kit
0.20 against 0.25), down the street at 30 m 4.22 against 4.30, over the roofs 5.19 against 5.20, from the air 8.63 against 8.60:
**no cost** past the runs' spread (the windows and their frames the insertions cover pay for them). Board
`build/home/hm5c2a/board_noon_a.jpg`, `board_noon_b.jpg`, `board_night_a.jpg`, `board_night_b.jpg` (17 styles: bungalow, block
and colonial have no box or rounded bay to show until HM5c2b/c).

### Frames, hexagons, fins and screen strips (HM5c2b)

The second step's four kinds are all **members**: convex prisms of the insertion's cast concrete, either a polygon in the
front's elevation pushed out from the wall (a frame's legs and beams, a hexagon's sides, a shelf, a strip's posts) or a
polygon in plan pushed up (a fin). `home_insert_members` derives them from the `HInsert` (its kind, a form `HIS_*`, the
members' width `w` and thickness `t`, a `lean`), and the rules, the shell, the dressing and the walker all read that one list.

**The windows stay.** A member touching the wall stands only on the piers between windows or on the floor lines between a
head and the next sill (`home_front_windows` lays the front's windows out as the shell cuts them, French windows where
balconies are, with the shell's 0.12 m margin). A member crossing windows stands at least 0.4 m off the wall (`INS_OFF`, past
the shell's 0.35 m "something stands in front" test), so the window behind is still cut, lit and seen through the gap; a
porch's or bay's windows the same, from its face. Only the hexagons replace the windows they cover: their glass is the new
window.

| Kind | Forms (the sheets' panels) | Built |
|---|---|---|
| frame | **portal** (two legs, a head), **chamfer** (its top corners cut: the council estate's 5), **lean** (one leg raked, a trapezoid: link house 3, Middle East villa 6, Southern European villa 5), **zigzag** (a diagonal a storey, turn about: the brownstone's 3), **apex** (two raked legs meeting over the middle: the compound's 5) | its plane 0.85-1.2 m out, members 0.32-0.45 wide and 0.3-0.38 thick; tied back by shelves at its floor lines (ledges, planters trailing over them) and a slab at its head where they clear the windows; on the ground in the front yard, in front of a porch, veranda or bay in its way (the bungalow's car porch frame), or hung from the first floor on a shelf; a breeze screen in one storey's cell a time in three, downlights under its head |
| fins | **blade** (raked in plan, a sawtooth: Georgian 3, townhouse 5): square on its pier out to 0.37 m, then raked 0.45-0.85 m in front of the windows to a tip 0.75-1.05 m out; with no pier (a narrow front) panels standing off the wall in front of the windows; **brise-soleil** (bungalow 6, Japan, the compound): thin upright fins a 0.4 m pitch standing off the wall between two cheeks; **grid** (Japan 2): blades and a shelf at each floor line, an egg-crate; **louvre** (Japan 5): slats over the top storey between two cheeks | over the whole front, half of it or a bay; blades may come within 0.05 m of a party wall (`FIN_PARTY`: thin, they pair up where both neighbours have them) |
| hexagons | **honeycomb** (Georgian 6): one, two, three or five flat-topped hexagons over two or three storeys, each a ring of six members round a hexagonal pane (a side two share is one member), plants over some sills; **hex-clad** box (Japan 4): a concrete box whose panels' joints are hexagons (`HW_CONCRETE`'s colour bit 0x10 in `house.glsl`), placed as a box | hung from the first floor (the second on a tall house), 0.5-0.7 m deep |
| screen strip | **strip**: a lattice one bay wide or 1.0-1.5 m, two to four storeys, between two posts and a head 0.62-0.75 m out, brackets back to the wall at the floor lines; the kit's breeze blocks, or the new **star lattice** (`PMK_R_BREEZE_STAR`: two squares a block, interlocking; the Georgian, Victorian, Middle Eastern and compound sheets' mashrabiya) | on the ground in the yard (in front of what is in its way) or hung from the first floor; the windows behind glow through it at night |

A one-storey house with no yard to stand in (a street-line front, or a South Asian bungalow's veranda filling its front)
takes its frame, brise-soleil or strip **raised**: on corbels 0.4 m over its floor (`HInsert.raised`), as a hung one. A hung
one's foot clears a canopy or porch roof just under it (it is lifted 0.18 m over it).

**The rules** (`member_fault`, in `home_check_inserts`): every member within the slice (0.3 m off a party wall, fins 0.05 m)
and its reach (0.8 m over a street-line front's pavement); under the eaves; one on the ground in the front yard's margin, off
the door's approach, the garden's paths, cars and tree places, and the boundaries; nothing in front of the wall under one (a
porch, a bay, a canopy) and none within 0.4 m in front of a porch's or bay's face; no balcony in its way (those it meets are
given up first: its shelves are the ledges now); none touching the wall in front of a window (but the hexagons); a hung
frame, strip or fins tied back to the wall; 0.05 m from the unit's other insertion (the sheets set strips hard by boxes:
Georgian 2, brownstone 5). The rule broken on purpose (`insert`) runs a box, a frame or a strip up to its party wall.

**The shell** (`home_shell_ins.c`, `add_members`): a solid a member (`SK_INS`), its faces in the wall none, its upper faces
copings; a hexagon's glass a pane on its front only (the rings bury its sides), lit as one room with its insertion. Past
220 m only the honeycomb's glass: frames, fins and strips are under a pixel there. The walker keeps off members' feet.

**Measured** (`home_lab`, 10,000 rows; 2026-11-23): 0 invalid, 0 not deterministic, 0 z-fighting in every archetype; the
rule broken on purpose caught every time. Of the units drawing one of this step's kinds, the share that found a place:
frames 0.57 (inter-war: bays, porches and stoops fill its fronts) to 1.00, hexagons 0.68 (Japan) and 0.76 (Georgian), fins
0.54 (Victorian: its bays leave few piers) to 1.00 (townhouse), screen strips 0.50 (the South Asian bungalow, its veranda
across the front) to 1.00; 4-12 members an insertion (the Georgian honeycomb most). Every form the table names was built.
Against HM5c2a: the near shell +29 to +33 triangles (838 a detached house, budget 1,000; 680 a semi half and 591 a terrace
unit, budget 700), the far shell unchanged (57, 54, 50; budget 60). In the game (Georgian, whose hexagons, fins and strips
carry the most members; night, three runs each, the same build with members off): at an insertion 4.89 ms against 4.92,
down the street at 30 m 4.23 against 4.17, over the roofs 5.15 against 5.06, from the air 8.48 against 8.46: **under
0.1 ms** everywhere (budget +0.5 on the ground, +1.0 from the air). Boards `build/home/hm5c2b/board_noon_a.jpg`,
`board_noon_b.jpg`, `board_night_a.jpg`, `board_night_b.jpg` (all 20 styles with a sheet; the villa (Southern Europe) and
RCC found two views, not three).

### Stairs and stair towers (HM5c2c1)

HM5c2c was split in two before starting (2026-11-23): the circulation on the front here, the roof's additions (unfinished
storeys, roof rooms) in HM5c2c2. The sheets: Korea 2 (a concrete dog-leg with solid upstands) and 6 (a straight flight), RCC
3 (a dog-leg across the front, steel rails), the self-built sheets' 1 and 3 (a straight flight, a dog-leg) and 5 (an open
steel stair), shophouse 6 (a flight from the first floor to the second), the Southern European villa's 3; Georgian 5 (a
glass stair tower past the parapet) and the brownstone's 6 (a glass service tower where the bay was).

**A stair** (`HI_STAIRS`, a member kind) rises from the ground along a wall of its unit to a **landing at an upper door** on
each floor it reaches: the owners split the house, the upper floor with its own way in from outside. **Which wall** (the user,
2026-11-23, after the first board: stairs must reach the ground, and stand "on the side of the property rather than the
front", mid-terrace ones at the back, where they are seen from the lanes HM2b cut between the plots): against the **front**
of a house with a front yard, or a **free side** (the side gap of a detached house, a semi's open side, a terrace's end unit);
where neither takes it, against the **back**, into the rear yard. **Never on a pavement**: a street-line house's stair is on
its side or its back. (The first build hung street-line ones from a first-floor door up to the next: dropped.) Each stair keeps
its wall (`HInsert.wall`, `HIW_*`; `home_ins_point` maps along it and out of it to the row's frame, and the rules, the shell,
the dressing, the walker and the views all read it). The door (0.9 by 2.05 m, the unit's door colour, panelled or glazed over)
is cut in the main's body where a window was (`add_stair_doors`; `add_windows` and `home_wall_windows` leave that window
out: `home_insert_door_at`). `home_stair_parts` lays it out from its door (`HInsert.door`), the way it rises (`lean`), its
flights' width (`w`) and tread (`t`):

| Form | Built |
|---|---|
| **straight** (`HIS_STAIR`) | one flight a storey against the wall from the ground to a landing 1.05 m long round the door (longer over the front door, below); on a side, rising away from the street (its foot by the pavement or the front yard) |
| **dog-leg** (`HIS_DOGLEG`) | two flights a storey: the first in the outer lane away from the landing, a half landing over both lanes, the second in the lane against the wall back to the landing; a second storey's climb stacked over the first (the same risers a flight, so its half landing stands over the first's); columns under the half landings' far corner and the landing's free corner; two lanes need 1.6-2.0 m (a rear yard mostly) |

Concrete: an inclined slab a flight (0.2 m plumb, its foot cut level on the ground) with a triangle a step on it, treads and
landings as steps (`HF_STEP`, tiled on some Southern European and colonial ones), and either **solid upstands** along the open
sides with a spine between a dog-leg's lanes (Korea 2: `screen`) or a kerb and the **kit's steel rails** (posts a metre or so
apart on the treads, a top and a middle rail along the slope, the roof railing round the landings). **Steel** (`cage`; Self
Built 5): two stringers a flight, plate treads, plate landings, posts under a grounded one's landings, all painted steel
(`HF_TRIM`). Risers at most 0.2 m (0.22 hung), treads 0.21-0.25 m, flights 0.72-1.1 m wide (narrowed to a shallow yard). A
bulkhead over each upper door.

**Where:** the front and the free sides first, the back only where none of them takes it. On each wall (`stair_wall`: its run,
the slice at the front and back, the main's depth on a side; its reach, to the front yard's margin, the rear boundary less
0.3 m, the side boundary less 0.1 m) the placing tries every door (the wall's window places on the first floor, then every
quarter metre) both ways, in the drawn form first, and keeps the one that **costs the fewest windows** (those its doors take
and those its flights stand in front of: the shell leaves them uncut, a blank wall behind the flight; `home_wall_windows` lays
a back's or a side's out as the shell does), a window's place, the drawn way, the front over a side and the side its owner would rather (so a street's side stairs are not all one way) on a tie. On the front it
tries the landing **over the unit's front door** first (Korea 6): the landing is then the door's shelter and the canopy there
goes, as under HM5c2a's boxes (`home_door_insert`). A unit with no wall a storey's flight fits against at its steepest, or none
with room out of it for a flight, draws its next kind instead (`stair_room` in `feasible`: the plan's "a kind a unit's body
can't take is skipped"). That changed the draw of those units only; their other kinds are HM5c2a's and HM5c2b's placing.

**The rules** (`stair_fault`, in the row's frame): its wall one a stair may stand against; every member and door within the
wall's run (0.2 m off a party wall or a corner), its reach, within its own plot; nothing standing in its way (a porch, a bay,
a wing, an outrigger, an extension, a neighbour's too, a stack); on the front, balconies in its way given up and its doors
never onto a carved one; apart from the unit's other insertion, which is checked again with the stair in (its door moves the
windows other members are laid out by). Not the members' window rule (flights may stand in front of windows) nor the tie.
What is **under 2.2 m** of it keeps off the paths, drives, cars, sheds and boundaries (a flight rises over a path);
**nothing under the door's head and 0.15 m** stands in the front door's way, and a door set back in a recess (a pilotis'
core, a five-foot way's shop) keeps a way in 1.2 m wide through the recess's mouth; nor under 2.6 m in front of a shop front.
The rule broken on purpose (`insert`) pushes a stair off the end of its wall's run.

**A stair tower** (`HI_TOWER`, a glass box on the ground): a bay wide (1.9-2.5 m; over the whole of a bay it takes the place
of, the brownstone's 6: 3.0-3.2 m), 1.7-2.4 m deep in the yard, from the ground the house's full height. Over a flat roof or a
parapet it rises **2.6 m past the wall plate by a head** that runs back over the roof (`home_tower_back`: 1.0 m over a flat
roof's deck with a steel door out onto it at its back, 0.3 m over a Georgian parapet's coping); else under the gutter. Painted
steel posts at its corners and bands at its foot, its floors, the head's floor and its top, a cap proud all round; glass between
the bands with a **stairwell painted behind it** (`HG_STAIR`, `house.glsl` `houseStairwell`): a dog-leg's flights with their
rails seen with parallax (the near flight 0.6 m in, the far one 1.3 m, the back wall 1.9 m), dark against a lit wall at night
(a stairwell's lights, on most of the night whatever the homes' hours), dim by day; the ground storey's front its glazed door
(`HG_STAIR_DOOR`). A steel riser up one side half the time (the brownstone's), plants trailing over its cap. Far: its glass,
head and cap. The windows behind it are inside it (not cut).

**Measured** (`home_lab`, 10,000 rows; 2026-11-23, with stairs on the sides and backs): 0 invalid, 0 not deterministic, 0
bad faces, 0 z-fighting in every archetype; the rule broken on purpose caught every time. Of the units drawing a stair, the
share that found a place: Korea's 0.99, RCC's 0.95, the Southern European villa's 0.94, colonial's 0.89, the self-built's 0.76,
the shophouse's 0.67 (against the front alone they had been 0.24-0.60); home_lab's floor for stairs is 0.5, as the other kinds'.
Their walls: the street-line styles' on a side a sixth to two fifths of the time (the self-built's 0.36, the shophouse's 0.40,
colonial's 0.73), the rest at the back; the yard styles' at the front a quarter to a third of the time, on a side (RCC 0.28, the
villa's 0.19; Korea's 0.5 m side gaps take none) or the back for the rest (0.58-0.66). Dog-legs: two fifths to a half (most
at the back, where the yards are deep); steel: a third of the self-built's; solid upstands: over half of Korea's. 20-25
members a stair; 0.5 to 1.6 windows a stair costs on its wall (4 at most). Forced into Los Angeles for the captures, a style
takes LA's yards and side gaps (Korea's side stairs on the board are LA's). Towers: the brownstone's 0.60 (in the bay's place), Georgian's 0.52 (its doors and area
steps take the rest), every one with a head. Against HM5c2b: the near shell +6 to +8 triangles (846 a detached house, 686 a
semi half, 597 a terrace unit), the far +1 (58, 55, 51; budget 60). In the game (night, three runs each, the same build with
stairs and towers off): at a Korean stair 4.69 ms against 4.74, down the street at 30 m 3.81 against 3.81, at a Georgian
tower 4.66 against 4.67, from the air over a Georgian suburb 8.60 against 8.49: nothing on the ground, **+0.11 ms from the
air** (budget +0.5 on the ground, +1.0 from the air). Boards `build/home/hm5c2c1/board_noon_a.jpg`, `board_noon_b.jpg`,
`board_night_a.jpg`, `board_night_b.jpg` (Korea, RCC, self-built, shophouse; the Southern European villa, Georgian, the
brownstone). The near shell's triangles with the stairs on sides and backs: 850 a detached house, 693 a semi half, 602 a
terrace unit; the far 58, 57, 53 (budget 60). The frame again with them (self-built, night, three runs each, with and without
stairs and towers): down the street at 30 m 3.30 ms against 3.29, from the air 8.17 against 8.16. Board
`build/home/hm5c2c1/board_closeups.jpg` shows stairs close to (home_lab's renders) on each wall: a side's in a narrow gap is
seen only glancingly from the street, as a passer-by would.

### Unfinished storeys and roof rooms (HM5c2c2)

The roof's additions (`src/gen/home_insert_roof.c`; shells in `home_shell_ins.c`). The sheets: block 2 (an unfinished upper
storey on starter bars over a one-storey house), RCC 1 and the self-built sheets' 1 (column stubs with their bars on the roof
as built), RCC's and the self-built's storeys going up; Korea 4, courtyard 5 and self-built 5 (rooms on a flat roof, a
container among them); Georgian 3, 4 and 6 (glass pavilions behind the parapet, 4's a drum), the Southern European villa's 4
and 6, bungalow 4 (a container through the hipped roof), colonial 4 (a screen room on the roof). The user's calls
(2026-11-24): (1) on a pitched roof a room is a **box dormer** through the front slope; (2) **block's deck**: the owner takes
the pitched roof off a one-storey house and casts a flat deck to build up on; (3) the **stubs** stand on most RCC and
self-built roofs as part of the house as built. Each kind's use and the way up to it:

| Kind | What it is for | How it is reached |
|---|---|---|
| **unfinished storey** (`HI_UNFINISHED`) | the next storey, built as money comes: walls each to its own height, holes where its windows will go, columns cast to the next floor with their bars out, no roof | the house's own stair carries on up; a one-storey house has a builder's ladder against it |
| **stubs** (not an insertion: `home_stubs`) | the columns cast for a storey not built yet, their bars out | none: they stand on the roof terrace's parapets |
| **roof room on a flat roof** (`HI_ROOFROOM`) | a room on the terrace: glass, a container, a screen room, a concrete room; a door onto the terrace and a window | the house's stair to the roof |
| **roof room as a box dormer** (`raised`) | a loft room rising through the front slope from the top storey's ceiling, behind the gutter or the parapet, its top under the ridge | from inside (a loft conversion) |

**An unfinished storey** stands on its unit's whole slice of a flat main's deck (under `HOME_STOREYS_MAX`), its storey the
unit's next (`s0 = s1`). Its **walls** stand on the deck's edge, on the parapets (`UNF_WALL`, the parapet's thickness, so the
house's finish runs up the parapet's 0.7 m and the new work above it), each to its own height (`cells`: not yet, to the sills
0.93 m, to the windows' heads 2.21 m, or full, the storey less 0.45 m under a ring beam to come): block's all round most times
(its panel 2), the rest a wall at a time with the front first (RCC's every wall full one time in fifty). Bare grey block
(block's; dark grey a time in five), hollow clay brick (the self-built's panel 1) or either (RCC's). **Holes** through them where
the storey's windows will go (`home_unf_holes`: the front's and back's at the window rhythm's bays, a free side's in some of its
spans; none in a wall only to the sills, none on a party line, where the neighbour may build up against it), a notch to the
wall's top where it stops near their heads. **Columns** (`UNF_COL`, cast concrete) at its corners, on the bay lines front and
back and every 3.6 m along its free sides, to the next floor's slab, starter bars (`PMK_R_REBAR`) out of each. A side on a
party line where the neighbour already has the storey is the neighbour's wall (no wall, no columns there). A one-storey house's
storey has a builder's timber ladder (`PMK_R_LADDER`) leaning against a free side, else the front, clear of its windows.
Far: its walls, no holes or columns.

**Block's deck** (`cage`): a block house drawing an unfinished storey that stands on its own (detached), one storey under a
pitched roof, has its roof taken off and a flat deck cast (`cast_deck`: the main made flat, no parapet, its slab's edge 0.12 m
proud), logged as a repair; the deck is kept only if the whole house still keeps every rule with it (`home_validate` on a
copy), and the rules let that deck go without a parapet (`home_vol_cast`). Block's semis and terraces share one pitched roof
and draw a screen instead.

**The stubs** (`home_stubs`): seven RCC and self-built flat roofs in ten (none under an unfinished storey), a stub on each bay
line front and back (the corners among them), `STUB_W` square and 1.0-1.6 m over the deck (0.3-0.9 m past the parapet), bars
out of each. They stand **on the parapets' copings**, a millimetre over them, so neither cuts the other's faces (embedded,
they cut the parapets into fragments: 7 triangles a unit on the archetypes' average). A party corner: one stub on the line
where the neighbour has as many storeys (the west unit's, or the east one's where the west has none), none where the
neighbour stands taller, in on its own parapet over a lower one. None where a room or a stair tower's head (and the way out of
its door) stands.

**A roof room** on a **flat deck** stands at its back (0.4 m off the back wall, its front 1 m or more behind the front wall),
at an end of the slice or its middle, 0.3 m off a party wall, 2.4-4.4 m wide, 2.4-3.6 m deep, its top 2.5-2.8 m over the deck;
as a **box dormer** on a gable with its ridge along the street or a hip (the ridge 2.2 m over the wall plate at least), its front
0.5 m behind the wall's face (behind the gutter) or 0.6 m (behind a Georgian parapet), its top 0.3 m under the ridge (on a hip
lowered until a 2 m room fits inside the hips at its top), its back where its top meets the slope. Its box runs down 0.3 m
under the wall plate, so the roof's slab and the body hide its foot and the CSG joins them; its front's window stands over the
roof's covering there (`home_room_sill`). **The makes** by style (`ROOM_FACE`): Georgian's glass (a rounded front, the drum, a
time in three), the Southern European villa's glass, concrete or screen, Korea's concrete, glass or a container, the bungalow's
container or concrete, the courtyard house's concrete or screen, the self-built's container or concrete, colonial's screen or
concrete. A **concrete** room: its body and a roof slab proud all round, 0.6 m out over the door on a flat deck (a hood, a
downlight under it), a door (the unit's door colour) and a window or two, a narrow side window a time in two. A **screen** room:
its front a recess 0.4 m deep, glass at its back, breeze blocks in its mouth beside the door. A **container**: corrugated steel
all round (2.44 m by 2.59 m, 2.99 or 6.06 m long along the street), a door and windows cut, its windows barred half the time,
a bulkhead over the door; a container set through a slope (bungalow 4) may stand over the hips and its top up to 0.3 m past
the ridge (a box set on the roof, as the sheet's), else the room is built of concrete. **Glass**:
a foot band (a dormer's up to just over the covering), a roof band, glass between (`HG_CURTAIN`), painted steel posts at the
square corners, a glazed pair for its door on a flat deck. Pots by the door, plants trailing over a flat room's roof edge.
Far: one solid of its make.

**The rules** (`home_roof_fault`): an unfinished storey on its unit's whole slice of a flat roof with parapets (or the deck
cast for it); a room within its slice 0.3 m off a party wall, on a flat roof within its deck's rectangle, as a dormer behind
the gutter or the parapet, under the ridge, inside the hips at its top (a container: over them, 0.3 m past the ridge at
most), clear of any roof run up into the front slope (a bay's, a porch's); clear of the stacks; apart from the unit's other insertions (their boxes may touch, never cross; a stair tower's
head with a metre behind it, its door's way out onto the roof). The roof room's draw (`home_roof_feasible`) now admits a
pitched roof's slope, so the Georgian, Southern European villa, bungalow, colonial and Korean units' draws changed (which
units get which kind; the kinds' table is the plan's). The rule broken on purpose (`insert`) runs an unfinished storey past its
slice or a room up to its party wall.

**Measured** (`home_lab`, 10,000 rows, 2026-11-24): 0 invalid, 0 not deterministic, 0 bad faces, 0 z-fighting; the rule broken
on purpose caught every time. Of the units drawing an unfinished storey, those that built one: RCC 1.00, the self-built's 1.00,
block's 0.92 (its deck kept; 0.04 of block's units in the lab's even mix of archetypes, its detached one-storey houses); a
roof room: 0.82 (bungalow) to 1.00. Rooms as dormers: Georgian's, the villa's and colonial's all, the bungalow's two in three,
Korea's one in five; Georgian's glass 0.87 (a third rounded), the bungalow's containers 0.66, the self-built's 0.59. Stubs on
0.70 of RCC's flat roofs and 0.69 of the self-built's, about five a roof. The near shell: 861 triangles a detached house, 699
a semi half (budget 700), 607 a terrace unit, against 849, 691 and 600 with the roof's kinds off; the far 60, 57, 54 (budget
60). In the game (night, three runs each, the same build with the roof's kinds and stubs off): an RCC street 3.60 ms against
3.59, from the air over it 8.28 against 8.31, from the air over a Georgian suburb 7.31 against 7.28: **+0.03 ms at most**.
Boards `build/home/hm5c2c2/board_noon_a.jpg`, `board_night_a.jpg` (RCC, block, self-built, Georgian, bungalow),
`board_noon_b.jpg`, `board_night_b.jpg` (colonial, the Southern European villa, Korea, the courtyard house): the sheet, then
two views from across the street (a roof room's from a neighbour's upper window, its eye 2.5 m over the deck) and one from the
air (`city_test --home` with `NC_INS_KINDS=0x300`: `home_ins0..1`, `home_air0`); `board_closeups.jpg` (home_lab's renders).

## The other regions' kit (HM5b1)

What the sheets of the regions beyond Britain and North America show that HM4's and HM5c1's kits lack, built as modules
(`src/gen/pmodel_region.c`, frames in `pmodel_region.h`) at three levels; placing them by style is HM5b2's. The style
paragraphs they answer are in the plan's section "HM5b1: the other regions' kit, style by style" (signed off
2026-11-24, with the split by region and the wall finishes and pointed openings left to HM5b2).

**HM5b1a, East and South-East Asia** (29 modules, `PMK_H_WIN_SLIDING` to `PMK_H_WIN_HOOD`):

| Style (sheet, panels) | Modules |
|---|---|
| Japan (1, 4, 5) | aluminium sliding window, clear and frosted; storm-shutter (amado) box and its rail; door hood (hisashi); slat screen |
| China (1, 2) | ridge end; eave-end tiles; ring knocker; drum stone; couplet; fu diamond; paper lantern; lattice window; projecting window cage |
| Korea (1-5) | hazard sleeve; mailbox bank; Korea's ridge end and fine-grid lattice (the eave tiles shared) |
| Shophouse (1, 5) | pilaster; round column; louvred French window; vent panel; parapet crest; swing half doors (pintu pagar); canvas awning |
| Link house (1, 5) | curved car-porch canopy; gable vent; window hood |

Six materials (`PMAT_HALU` to `PMAT_HFROST`, shaded in `shaders/city/house.glsl` shadeHouseKit): anodised aluminium
(silver, bronze or black, picked by the unit's trim colour so a house's metal matches), red paper with brushed
characters (four strokes a character, gold or black by the unit; a couplet's every 0.2 m, the fu one big one, a
tassel plain), the paper lantern (red, lit by the unit's lights like HM5c1's lanterns), hazard stripes (0.4 m diagonals
in the world's metres, scuffed low down), striped canvas (five pairs by the unit, 0.15 m stripes along the wall), and
frosted sheet (milky polycarbonate; a window's pane or a lattice's paper, piece 1, glows warm when the unit's lights
are on). The lantern, the frosted window and the lattices share the unit's light seed (`home_kit_light`).

**Measured** (`pmodel_lab --only house`, 2026-11-24): every module closed, deterministic, no bad normals; L0 12-1,728
triangles (the Chinese lattice the most, then the louvred French window's 1,500), L1 12-1,248, L2 12-212; about 21,000
over the three levels together. The library's budget rose from 430,000 to 480,000 for HM5b1's three kits (it stood at
410,710; 431,498 with HM5b1a). Vignettes on stand-ins of each sheet's panel 1 (japan, china, korea, shophouse, linkhouse): 25-44 instances,
within a house's 150. Boards `build/home/hm5b1a/board_vignettes.jpg` (sheet beside vignette) and `board_modules.jpg`
(the new modules at their levels). Not yet seen in the game: nothing places them until HM5b2.

**HM5b1b, South Asia, the Middle East and Africa** (16 modules, `PMK_H_GRILLE_ORN` to `PMK_H_CCTV`):

| Style (sheet, panels) | Modules |
|---|---|
| RCC (1, 3, 4, 5) | ornamental window grille (lozenges, rings, a sunburst); precast pierced balustrade; corrugated tin awning |
| Bungalow (1, 2, 5) | fretwork frieze (scalloped arches, drops, rings); the deco parapet's pediment and roundel (the round column and the pierced balustrade shared) |
| Middle Eastern villa (1, 4, 5) | pointed arch surround (jambs, moulding, carved spandrels, alfiz); girih screen; mashrabiya oriel; wind tower |
| Courtyard (1, 2, 4) | studded door, square and arched; small timber lattice grille; waterspout (the surround and the mashrabiya shared) |
| Block (1, 4) | glass louvre (jalousie) window; barred security door |
| Walled compound (3) | CCTV camera on its bracket (the round column and balustrade shared) |

The pointed arch is two-centred (`HK_ARCH_*`: 1.6 m between the jambs, springing at 2.1 m, apex 3.16 m) and shared through
`hk_arch_y`/`hk_arch_apex`, so HM5b2's openings, the surround and the arched door agree. Until the shell cuts pointed
openings (HM5b2), the surround fills the corners of a square opening up to the apex back 0.35 m into the wall, so a square
opening reads as arched. The mashrabiya carries frosted paper behind its lattice (piece 1, lit by night with the unit's
lights: `home_kit_light`). One material more, `PMAT_HTIN` (79): corrugated tin, bare zinc or faded red, green or blue paint
by the unit, rusting in blotches and in runs down the fall (the vendors' `kit_rust_sheet` grain).

**Measured** (`pmodel_lab --only house`, 2026-11-24): every module closed, deterministic, no bad normals; L0 36-2,112
triangles (the mashrabiya the most, then the girih's 1,920), L1 36-1,068, L2 28-324; about 24,400 over the three levels
together; the library at 455,918 of its 480,000 (HM5b1c's kit has the rest). Vignettes on stand-ins of each sheet's panel 1 (rcc, bungalow, villa_mena, courtyard, block, walled): 12-39
instances, within a house's 150. Boards `build/home/hm5b1b/board_vignettes.jpg` and `board_modules.jpg`. Not yet seen in
the game: nothing places them until HM5b2.

**HM5b1c, Southern Europe and Latin America** (15 modules, `PMK_H_ARCHITRAVE` to `PMK_H_BRACKET_TIMBER`; no new materials):

| Style (sheet, panels) | Modules |
|---|---|
| Southern European villa (1, 2, 4, 5) | eared stone architrave; cornice head; round-arched stone surround (plinths, imposts, voussoirs, keystone); timber pergola and its post (the urn taken out with the blob plants, 2026-12-20) |
| Townhouse (1, 2, 3) | double door under a transom light with an iron fan; roller blind's box and the blind let down from it (the architrave and cornice head shared) |
| Self-built (1-6) | exposed concrete frame member, proud of the hollow brick, two shuttering boards out of line, leaked grout (the canvas awning shared) |
| Colonial (1, 2, 4, 5, 6) | carved eave corbel; iron reja with its scrolled crest and finial; stucco window crest (ogees, cartouche, volutes); timber balcony rail with turned balusters; carved balcony bracket (the arched surround, transom door, studded door and lattice grille shared) |

The architrave is built round a 1.0 x 1.6 m window and stretched to the opening; its cornice head is a separate run
stretched along the head alone, so a tall door's architrave does not thicken the cornice. The round arch (`HK_RARCH_*`:
1.5 m, springing 2.1 m) matches the shell's arched door reveals (HM5e1: a half circle over the reveal), stretched to
them. The blind's slats are one folded section, so letting it down further stretches it rather than adding slats. The
baluster rail carries one post at each metre's start: a run ends on one post more.

**Measured** (`pmodel_lab --only house`, 2026-11-24): every module closed, deterministic, no bad normals; L0 40-1,128
triangles (the transom door the most, then the reja's 1,008 and the baluster rail's 968), L1 28-600, L2 12-180; about
10,800 over the three levels together; the library at about 466,700 of its 480,000. Vignettes on stand-ins of each
sheet's panel 1 (villa_seu, townhouse, selfbuilt, colonial) and the Colonial sheet's panels 2 and 5 (colonial2): 39-93
instances (the villa's 93, its rafter tails and quoins the most), within a house's 150. Boards
`build/home/hm5b1c/board_vignettes.jpg` and `board_modules.jpg`. Not yet seen in the game: nothing places them until HM5b2.

## The other regions' grammar (HM5b2)

HM5b1's kit placed on the real houses by style, affluence, upkeep and owner, the British pieces of HM5's first drafts taken
off, and the shell given what the kit needs. Planned style by style against the sheets in the plan's section "HM5b2" and
split in four (the user, 2026-11-24): **a** East and South-East Asia with the shared machinery, **b** South Asia, the Middle
East and Africa with pointed openings, **c** Southern Europe and Latin America, **d** the wall finishes (the painted tiles
from the user's own albedos, charred timber and clay block from ambientCG). Ornament goes by affluence: the richer rows take
a sheet's panel 1 whole, poorer ones a plainer set, never none. Three bodies the sheets show are added: Korea's hanok rows
(a), the bungalow's flat Art Deco variant (b), the colonial's second storey with timber balconies (c).

**The machinery (HM5b2a).** The regional windows are frames of `hk_window` (`HK_FRAME_SLIDING`, `_SLIDING_FROST`,
`_LOUVRE`, `_LATTICE`, `_LATTICE_KR`, `_JALOUSIE`), so sills, heads and grilles still compose round them; heads gain Japan's
hisashi, the link house's aluminium hood and the shophouse's vent panel (`HK_HEAD_HISASHI`, `_HOOD_AL`, `_VENT`); shutters
the amado (`HK_SHUT_AMADO`, its box on whichever side has room); grilles a kind of their own (`HK_GRILLE_*`: bars, China's
cage, ornamental, lattice, reja); doors the transom double door (`HK_DOOR_TRANSOM`); posts the round column
(`HK_POST_ROUND`); door canopies the two hoods (`HCC_HISASHI`, `HCC_HOOD`). The rest (a gatehouse's ornament, couplets and
lanterns, the five-foot way's columns and pilasters, a car porch, a gable's roundel, a slat screen, hazard sleeves and
mailboxes) is `src/gen/home_region.c` (`hs_region`), run after the porch posts and before the balconies, boundaries,
insertions and retrofit layer, which keep clear of what it takes. Its own test for open space counts the openings carved
out of a body (a recess, the five-foot way, the pilotis: `hs_inside` counts a body whole). Owners replace a region's
windows in kind (no plastic casements in Japan) and keep its hoods and posts; Britain's and North America's swaps stay
theirs. `home_lab` fails a style that places a piece its sheet never shows (the leftovers' table: gabled canopies,
fanlights, doorcases, hood moulds, Gothic bargeboards, sashes, six-panel doors, turned posts and spandrels on all five
of a's styles, and each style's own besides) and checks every style's signature pieces (the coverage table).

| Style | What it places (share of units, `home_lab --coverage`, 10,000 rows) | Shell and body |
|---|---|---|
| japan | sliding windows (1.00), frosted at the back and in small openings (0.92); amado boxes and rails beside the street's windows (0.43); hisashi over the door and some ground windows (0.56); a slat screen beside the door (0.10) | |
| china | hutong rows: lattice windows, ridge ends, eave tiles, no gutters; blocks: cages out from the upper windows (0.81); the gatehouse's ridge and ends, eave tiles front and back, knockers (1.00), drum stones (0.54), couplets on its piers and lintel (0.70), lanterns under its eaves; a door's knockers, couplets, fu and lanterns from its recess or canopy (lanterns 0.55) | |
| korea | the walk-up villa: hazard sleeves on the pilotis' columns and round the party walls' fins (0.39), the mailbox bank by the stair door (0.51); the hanok: Korea's lattices, ridge ends and eave tiles, plank leaves with knockers, its gate's roof with Korea's ends (0.09) | **hanok rows**, one Korean row in eight: one storey, hipped or gabled at 28-34 degrees, deep eaves, grey glazed tile, white walls, timber leaves, no pilotis; a chest-high white wall under a tile cap with a plank gate under its own small tiled roof |
| shophouse | the five-foot way's round columns at its party lines (0.68), pilasters up the upper storeys and on a row end's piers (1.00), the transom door (1.00), swing half doors (0.33), lanterns from the walk's ceiling (0.47); the richer rows (0.25 + 0.6 affluence) louvred French windows under vent panels (0.55) and the parapet's crest (0.47), the plainer casements with louvred shutters | the walk carried on through its party lines (each pier cut back to a 0.2 m core inside the column: `home_arcade_core`, the walker's outline too); three windows in a 5 m front (`home_bay_count`), the richer rows' upper ones near the floor (`home_tall_front`); a 2.6 m door, 1.2-1.45 m wide; trim in whites and creams |
| linkhouse | the curved car porch from the front wall over the pad, on two posts (0.46), the gable's roundel (0.21: the gables a street or a side sees), aluminium hoods over the windows (0.82), gridded steel windows, scalloped fascia | its door under a hood (the car porch covers it where there is one), no open or lean-to porches; South-East Asia parks in its front yards more (pads 0.85/0.85/0.8) |

**Harness.** `city_test --home ... --storeys N` and the game's `--home-storeys N` force every row's storeys (a rarer body,
Korea's hanok, for the captures). A style forced into another region's city (the captures' slice is Los Angeles) now lays
its plots as its own region does and its rows are that region's (`plots.c`: frontages, depths, yards and car pads; the rows'
owners, flat roofs and yard rules), as home_lab always built them; a real city is unchanged (its styles are its region's).
Before, a forced row took the host city's owners, yards and rules (a Japanese row North America's, its door swaps among
them).

**Measured** (`home_lab 10000`, 2026-11-24): every row clean; near shells 860 triangles a detached house, 699 a semi's
unit (budget 700), 608 a terrace's; far 60, 57, 54 (budget 60); kit instances 112 a detached house, 89 a semi's unit,
67 a terrace's (the most on one unit 266, dressed leaner); 0 of 83 signature pieces short; no leftovers. The frame, HM5b2a's
pieces on and off at the densest 10 m views (noon, two runs each, the same): the kit pass 0.09 -> 0.17 ms for China (its
eave tiles, a run of 1 m pieces, and the gatehouses), 0.05 -> 0.12 ms for the hanok rows, 0.22 -> 0.31 ms for the
shophouse; the whole frame +0.09-0.11 ms. ctest 25/25. Boards `build/home/hm5b2a/board_noon.jpg`, `board_night.jpg`,
`board_closeups.jpg` (each style beside its sheet; the hanok beside Korea's, whose panel 4 it answers).

**HM5b2b, South Asia, the Middle East and Africa.** HM5b1b's sixteen modules on the real houses, and two bodies the sheets
show: the Middle East's pointed arches in the shell and the bungalow's flat Art Deco variant.

*Pointed arches* (`home_pointed`: the courtyard house and the Middle Eastern villa). The shell cuts the kit's two-centred
arch (`HK_ARCH_*`) stretched to each opening: its tangents at three or four points up each side as planes of the opening's
convex solid (`pointed_tangent`; an affine stretch of a convex shape stays convex), so the kit's studded leaves and carved
surround, stretched the same way, fit what the shell cut. Its rise is `POINT_RISE` (0.504) of the springing's height over
the opening's foot (the kit's 1.058 m over 2.1 m), so the door springs where its point clears the storey's head
(1.7-2.2 m; a reveal on a street front measured from the pavement), and the reveal's arch has the same shape a little
wider. Where: the door and its reveal (every unit), the villa's loggia (centred over its door, one bay wide, so a pointed
arch over it fits the storey: its point 2.6 m over its floor, its French window up into the point), and the villa's
ground-floor street windows on one unit in two (the point at the usual head, the kit's proportion; the frame stood in the
opening whole, its corners hidden in the wall, its grille to the springing, no lintel). Their doors stand in the middle of
the front (the sheets' panel 1), the ground floor's windows kept 1.2 m off the door rather than 0.3 m (its surround), and
an upper window that would meet the centred loggia gives way (`add_windows`, `home_front_windows` the same). A box
insertion never takes the pointed loggia in (it looks for another place).

*The bungalow's Art Deco variant* (its sheet's panel 5; the user's call, 2026-11-24): one bungalow row in four is flat
behind its parapet (roof weights 0.75 hip, 0.25 flat); its veranda is flat under its own slab below the main's parapet,
and the kit's deco pediment with its roundel stands on the main's front parapet over the veranda's middle
(`home_deco`). A bungalow's veranda now keeps to 1.1 m deep (others 1.5) in South Asia's shallow yards (1-2.5 m).

*Copings and pier caps* (a fix found on this step's captures): the boundaries' slab copings and the piers' caps overhang by
4 cm but were built with no underside, so from below the sky showed through them (hollow rings round the piers, gaps along
the walls' tops). Each now draws its underside in place of the wall's or pier's top it covers, and China's gatehouse lintel
its underside over the gateway (near only). It costs about 26 triangles a semi's unit (copings 14, caps 12), so the near
budget for a semi half or terrace unit rises from 700 to 725.

*Door hoods.* The RCC's, the bungalow's and the walled compound's door canopy is a cast slab 0.12 m thick (the shell's,
`home_canopy_cast`: the chajjas' kind), the block's a tin awning on two struts either side of the door (`HCC_TIN`); none
of them takes the kit's British canopies any more.

| Style | What it places (share of units, `home_lab --coverage`, 10,000 rows) | Owners, affluence, upkeep |
|---|---|---|
| rcc | steel casements (0.88); ornamental grilles on every ground floor, every storey on half the rows (0.64; plain bars the rest); precast pierced balustrades on half the owners' balcony slabs (0.31) and, on two in five, along the street's parapet instead of a steel rail; a tin awning over the shop (0.21: three shops in four, not over a five-foot way) | a few aluminium replacements (0.12); awnings rusted by upkeep (the tin's own) |
| bungalow | round columns on every porch and veranda (0.68: verandas on most), the precast balustrade between them but for the steps (0.46), the fretwork frieze under the beam between columns (0.41), ornamental grilles (0.66), the deco pediment on the flat variant (0.25) | frieze by affluence (0.45 + 0.5 x), fallen on half the run-down |
| villa (Middle East) | the kit's studded leaves in the pointed door (1.00); the carved surround round the loggia's arch, else the door's reveal (0.63); a girih screen, two by two over an upper window or a panel by two on bare wall (0.33); a mashrabiya over an upper window (0.12); a wind tower on the deck (0.15); waterspouts through the parapet (0.53); ornamental grilles (0.63) | surround, girih, mashrabiya and wind tower by affluence; some aluminium replacements |
| courtyard | the studded leaves (1.00); timber lattice over every window of every storey (0.91); the surround round the door's reveal (0.49: narrow terrace units have no room for its alfiz); two waterspouts a front (0.80); a mashrabiya on an upper storey (0.15) | surround and mashrabiya by affluence |
| block | glass louvres in seven windows in ten, steel casements in the rest (0.98), barred; a barred security door over the front door (0.56); square veranda posts kept | a quarter of owners gave up louvres for casements; security doors their own |
| walled | round columns on the porches and engaged on the upper veranda's piers (0.86), its balustrade precast (0.49); glass louvres in three windows in ten (0.65); a security door (0.50); CCTV on the gate's piers beside the lantern, turned to the gate (0.51) | cameras on the richer compounds (0.2 + 0.6 x) |

The leftovers' table gains the six styles (British canopies, the turned balustrade, square posts where the sheets show
columns, panelled shutters and doors the sheets never show, plastic windows on the block, walled and courtyard houses);
the coverage table 26 pieces more. The bungalow's insertions: a veranda now fills most fronts, so of the units drawing a
frame, fins or a strip 0.49-0.53 find a place (home_lab's floor for it 0.45, the rest 0.5).

**Measured** (`home_lab 10000`, 2026-11-29): every row clean; near shells 894 triangles a detached house, 723 a semi's
unit (budget 725 since the copings' undersides; 697 before them, the pointed heads taking three or four tangents a side), 628 a
terrace's; far 60, 57, 54; kit
instances 113 a detached house, 90 a semi's unit, 67 a terrace's; 0 of 111 signature pieces short; no leftovers; the
other twenty styles' coverage unchanged. The frame, HEAD against this step (a worktree build, each style's 10 m view at
noon, two runs each): the kit pass +0.00 ms for the RCC and the block, +0.01-0.02 for the bungalow, the villa and the
walled compound, +0.04 for the courtyard houses (their studded doors and a lattice on every window); the whole frame
within +0.07 ms. `city_test --zfight` (it now takes an archetype and a style) finds no group the six styles' kit or
arches add: the house groups at the slice are HM5e3's boundary seams at plot edges, the same before (one more on the
villa where its gate moved with the centred door). ctest 25/25. Boards `build/home/hm5b2b/board_noon_a.jpg`,
`board_noon_b.jpg`, `board_night.jpg`, `board_closeups.jpg` (captures `build/home/hm5b2b_<style>`).

**HM5b2c, Southern Europe and Latin America.** HM5b1c's fifteen modules on the real houses, one more module, and the body
the Colonial sheet shows that the houses lacked: a second storey with its timber balcony.

*Round arches to the kit* (`home_round_kit`, `home_arch_kind`: the Southern European villa and the colonial). As the
pointed arches are, the shell cuts the kit's own shape: its half circle (`HK_RARCH_*`, 1.5 m springing at 2.1 m) stretched to
each opening, an ellipse's tangents three a side (`add_opening_arch`'s kind 2), its rise `ROUND_RISE` (0.357) of the
springing's height over the opening's foot. The stone surround (`PMK_H_ARCH_STONE`) and the new round-headed studded leaves
(`PMK_H_DOOR_STUDDED_ROUND`, the pointed leaves' builder under a half circle; 1,184 / 648 / 176 triangles, closed), each
stretched alike, fit what the shell cut. Their reveals hug the door as the pointed ones do, and the windows keep 0.7 m off an
arched door (its surround) rather than 0.3. The townhouse's arches stay the circle's; its transom door stands in them to the
springing, the shell's boards over it.

*The villa* now has arched doors on about half its units (the sheet's panel 1: `arched` 0.85 of rows, recessed doorways
0.55 of porches; gabled canopies and open porches fewer) and the tall rooms its sheet shows (3.0-3.3 m storeys).

*The colonial's second storey* (its sheet's panels 2, 5; the user's call of 2026-11-24): about four rows in ten have two
storeys, nine in ten of them a timber balcony right across the upper front (`HBL_TIMBER`: the turned balusters, a post at
each run's end) on carved brackets about every 1.4 m between what the ground floor set on its wall. Its slab is left out of
the far shell (thin, in the deep eaves' shade). The colonial's square doors are 2.5 m high under a doorway just over them, so
a stucco crest fits on the wall above.

*Window heads.* Two new heads (`HK_HEAD_ARCHITRAVE`: the eared architrave stretched to the opening, the cornice head on it;
`HK_HEAD_CREST`: a stucco crest over a stone lintel) and a roller blind in a window's reveal (`HkWindow.blind`: its box in
the reveal's head, the blind let down that share). A head that has no room (beside the window, to the eaves, under a
balcony's slab, before something standing on the wall) falls back to a lintel; a reja takes a crest's place (its own crest
over the head); shutters stand beyond an architrave's band.

| Style | What it places (share of units, `home_lab --coverage`, 10,000 rows) | Owners, affluence, upkeep |
|---|---|---|
| villa (Southern Europe) | eared architraves and cornice heads round the street's windows (0.67: rows 0.55 + 0.3 affluence); the arched door's studded leaves (0.46) and stone surround (0.28), a transom door in a square one (0.54); rafter tails under the street's and the sides' eaves (0.99); green louvred shutters (0.55); a pergola on the front's longest stretch clear of the door and the balcony, just under the first floor (0.13) | shutters taken down |
| townhouse | architraves and cornice heads (0.86); the transom double door (1.00); roller blinds let down to their own heights (0.74 of units: four windows in ten on most owners'); louvred shutters (0.48) | blinds their own |
| self-built | the concrete frame bare on the front (0.72): beams along each floor and the roof's edge, columns at the front's ends and between its bays, storey by storey, clear of the openings, the balconies' slabs and what stands on the wall; on every clay front, on some rendered ones; a striped canvas awning over the shop (0.22); a plain door behind a barred gate (0.57) | the frame bare on rendered fronts by owner; awnings and gates their own |
| colonial | carved corbels under the eaves, street and sides, about 0.9 m apart, following the soffit's fall (1.00); rejas on the street's ground-floor windows (0.72); stucco crests over the windows without them (0.41) and over a square door's reveal; the arched door's studded leaves (0.69) under its stone surround (0.54), transom doors in square ones (0.31); the timber balcony and its brackets (0.22, 0.21: the two-storey rows) | rejas and crests by affluence |

The leftovers' table gains the four styles (panelled and half-glazed doors, panel shutters, the villa's string course, the
self-built's canopy, the colonial's rafter tails); the coverage table 24 pieces more; the balconies' table the colonial's
slab. Owners in Southern Europe and Latin America keep their region's doors (a plain door when they change one), canopies
and posts, as the other regions' do.

**Measured** (`home_lab 10000`, 2026-11-29): every row clean; near shells 897 triangles a detached house, 724 a semi's
unit, 629 a terrace's; far 60.0, 56.7, 53.8: the detached far budget raised from 60 to 61 (the colonial's two-storey rows
and the villa's recessed doorways took the average from 59.9 to 60.0; `home_lab --coverage` now prints each style's near and
far triangles); kit instances 115 a detached house, 92 a semi's unit, 69 a terrace's (16 detached rows in 2,600 with a unit
dressed leaner, under the 1%); 0 of 135 signature pieces short; no leftovers. The rule test that narrows a porch skips a door
a balcony shelters and narrows to 0.32 m (0.3 rounded under "shape"'s 0.3 on some rows). The frame, HEAD against this step (a
worktree build, each style's 10 m view at noon, two runs each, the same): the kit pass +0.06 ms for the villa and the
townhouse, +0.03 for the self-built, +0.08 for the colonial (its corbels); the whole frame +0.04-0.08 ms. `city_test
--zfight` finds no group the four styles add (the villa's house groups the same seams moved with its taller storeys, 77
before and after; the colonial's unchanged). ctest 25/25. Boards `build/home/hm5b2c/board_noon.jpg`, `board_closeups.jpg`,
`board_night.jpg` (captures `build/home/hm5b2c_<style>`; `hm5b2c_colonial2` the colonial forced to two storeys).

### Finishes (HM5b2d)

The wall finishes the sheets show that no set had: glazed tiles, charred timber, bare clay, painted plinth bands and
spalled render. Three new finishes (`house_surf.h`): **`HW_TILE`** (its colour the set, `HWT_*`, and beside it the render
the tiles are set in), **`HW_CLAY`** (bare clay brick, the self-built infill: [Bricks090](https://ambientcg.com/view?id=Bricks090),
`house_clay_block`) and **`HW_TIMBER`** (charred boards, upright: [Planks023A](https://ambientcg.com/view?id=Planks023A),
`house_charred`, the set turned a quarter so its boards run up the wall, tinted to char). Their palettes
(`house_palette.glsl` `H_TILE`, `H_CLAYB`, `H_TIMBER`) give the far shells and the proxies their colours (the proxies'
wall finish gains a fourth bit, `PXH_WALL_HI_SHIFT`).

Over the row's walls, each owner's (`home_shell.c` `finish_zones`, after `home_finish`'s picks):

- **A lower zone** (`HFinish.zone*`): a second finish below a height on the unit's own walls and reveals, on its street face
  alone where it is tile. A painted plinth band (render in a contrasting colour, its top wandering where the render
  spalls), a tile dado (its top a plain bullnose row in the set's dark colour) or the rendered ground storey under
  charred timber upper storeys (a dark flashing line between). It travels in the near walls' aux
  (`HOUSE_AUX_ZONE`, `_ZCOL`, `_ZTOP` in 2 cm over the garden), which near walls never used; far off it is dropped.
- **A street face of its own** (`HFinish.front*`): a townhouse's whole front in azulejo (panel 2), 0.3 m of render left at
  each end of each unit's front (the face's length in `HOUSE_AUX_FLEN`). The far shells keep the tiles' mean colour.
- **Spalled render** (`HOUSE_AUX_SPALL`, 0-7 by `home_upkeep`): the paint flaked to the pale lime coat, deeper patches
  through to the masonry (old brick, or clay where `HOUSE_AUX_UNDER`), most in the splash zone, a shadowed lip at the
  break. A band's top wanders and drops where it spalls (the colonial's panels 1 and 5).

| Style | Finish | Share of units (`home_lab 10000`) | Sheet |
|---|---|---|---|
| townhouse | azulejo, the whole front / a dado 0.9-1.3 m | 0.25 / 0.21 | panels 2, 4, 6 |
| shophouse | Peranakan majolica dado 1.0-1.3 m on the front, more on richer rows | 0.63 | panel 1 |
| villa (Middle East), courtyard | zellige dado 1.0-1.4 m on the front | 0.30, 0.31 | (the arch's spandrels: HM5b2b) |
| Japan | charred timber: the whole house, or the upper storeys over a rendered ground storey | 0.30 (0.18 over render) | panels 1, 4 |
| self-built | bare clay walls (a row's, three owners in ten rendering theirs); render over clay, spalled 2-7; a plinth on some rendered ones | 0.35; 0.48, mean 3.5; 0.16 | panel 1 |
| colonial | a painted plinth 0.7-1.1 m (terracotta, ochre, yellow, green); every unit spalled, by upkeep | 0.80; 1.00, mean 2.5 | panels 1, 5 |
| block | a painted plinth 0.5-0.9 m | 0.49 | |
| RCC | a painted plinth 0.5-0.9 m | 0.40 | |

`home_lab` checks each share against its range and that no other style wears tiles, timber or clay.

**The tiles are the user's** (2026-11-24 call: 2 azulejo, 2 Peranakan, 1-2 zellige, from their image tool as the
vines were; all six arrived 2026-11-25, in `assets_src/tiles/`). As drawn they do not quite tile: each grid runs a few pixels
past the image's edge (zellige_a most of a row and a column) and its lines wander. `tools/tile_pack.py` finds the grid
(the lattice the grey grout fits best, each line moved to its band's centre), lifts each whole face out, and lays them
again on an exact grid with fresh grout in the art's own grey, half a joint at each edge, so the image repeats
seamlessly: four by four 15 cm tiles for azulejo and Peranakan (0.6 m an image; azulejo_a's rosettes span two tiles, so
its count stays even), five by five 10 cm for zellige_a (its sixth row and column cut off), six by six for zellige_b.
Height (the normal's alpha): the joints at 0, each face up over a 1.5 mm rounded arris and a little out of plane, the
Peranakan's moulded flowers and border raised by how strongly they are painted, zellige uneven, azulejo flat glaze. It
is parallax occlusion mapped at true depths (2.5 mm azulejo, 3.5 Peranakan, 4 zellige: only within a few metres) and
shadows its own lights. Each set is its own material, `house_tile_<set>`, so they repeat by the sampler with clean mips;
their ids run in `HWT_*` order (a `_Static_assert` in `src/core/common.h`), which `houseTile` indexes from. The art's
clean white glaze is brought to the city's palette (params z, 0.82); the far shells and proxies take each set's mean
(`H_TILE`). The dado's bullnose cap stays drawn, in each set's dark colour.

## Britain to its sheets (HM5d)

Re-scoped by the user on 2026-11-29: the brownstone went to North America's step (HM5n) and the Glasgow tenements came
here, a British style of their own (HM5d2). Area railings, stoop rails and the Victorian front walls were HM5e3's.
Baselines `build/home/hm5d0_<style>`.

### Inter-war gables and the Georgian balustrade (HM5d1)

| Style | Its sheet's panel 1 | What HM5d1 built |
|---|---|---|
| interwar | a front gable over each two-storey canted bay, half-timbered, square over the bay's corners; leaded lights in the top lights | the gabled bay; its timbers; leaded lights (below) |
| georgian | a stone balustrade on the cornice along the front | the balustrade between piers (below) |
| victorian, postwar | (close already: canted bays, low walls with piers and railings; the council terraces' flat canopies) | nothing; re-checked on the board |

**The inter-war gabled bay.** A row draws `bayGable` (0.85 of inter-war rows, from the HM5e1 stream so no other style's
houses change). Its two-storey bays then take a gable (`HR_GABLE`, the ridge along z) whose wall plate is the main's, its
pitch the main's; `roof_of` runs its ridge on into the main's roof as a gabled porch's does, so a hipped or gabled main
gets its valleys from the solids' union. The shell (`add_gabled_bay`) draws the canted bay's walls up to the gable's
foot, 0.35 m under the wall plate (`BAYG_DROP`), and the gable as a body of its own on the bay's square, its underside a
soffit where it oversails the canted corners, its faces rendered white or cream (the row's) whatever the walls are, as
the sheet's brick house has them; the top storey's window heads come down to clear it. The rules let a bay's gable span
its longer side (its ridge runs back into the main: the `span side` rule's exception, as a porch's). The kit's mock-Tudor
half-timbering (`hk_tudor_gable`) goes in the street's gables of 0.75 of rows (0.6 before), the bays' close-studded at 0.3 m;
bargeboards and finials as before; ridge rolls along the bay's ridge. **Leaded lights** (`HCharSet.leaded`, 0.8 of rows):
the street's and the bays' casements (not plastic replacements) take glazing `HG_LEADED`, whose diamond cames
(0.11 x 0.16 m) the shader paints over the top lights, above the kit frame's transom, near and far (`houseCames`).

**The Georgian balustrade.** Where the kit dresses a Georgian row (`hs_balustraded`), its front parapet is a base 0.12 m
over the eaves with piers at the slice's ends (0.2 m each side of a party wall, 0.32 at a row's end, capped 0.07 m over
the balustrade), and the kit's new `PMK_H_BALUSTRADE_STONE` stands between them: a plinth rail, four turned stone
balusters a metre, a moulded coping, 0.68 m (the parapet's old 0.8 m in all). The far shell keeps the parapet solid. Kit
instances are drawn to 120 m but the near shell to 220 m, so this module, standing in for part of the shell, is drawn as
far as the near shell and never shrinks out (`kit_stands_in`, `kit_gpu.c`).

**Checks.** home_lab 10,000 rows of each archetype: no failures, no z-fighting, 136 signature pieces covered (Georgian's
balustrade wanted on 0.8 of its units). The semis' near shell went from 720.9 to 725.2 triangles a unit (budget 735, was
725).

### The Glasgow tenement (HM5d2)

A new British style, `HS_TENEMENT`, appended to the enum (index 26) so no other style's index moves; its sheet is
`docs/reference/international-residential/Britain and NW Europe - Glasgow Tenements.png`. Panel 1: four storeys of red or
blond sandstone ashlar in rows behind the street's area railings; full-height canted bays in pairs under pyramid caps; a
close door (the common stair) in the middle of each close's front; basement windows in the area; tall stacks on the party
walls; slate and dormers.

| Part | What HM5d2 built |
|---|---|
| Where | Terraces alone (its detached and semi weights 0): 0.3 among Britain's terrace styles, about a quarter of the region's terrace streets (the region's coarse pick puts it in central Europe and Russia too, where blocks like it are the rule) |
| Plots | A unit is a close (the common stair, two flats a floor either side): 10.5-13.5 m of frontage (`home_style_frontage`), two to four a row within the 48 m (`home_style_min_units`). `plots.c` picks a row's style before its width (`row_style`), so every other style's rows are drawn as before |
| Body | 4 storeys (3 on 15%), 3.1-3.4 m floor to floor, the ground floor 0.8-1.2 m over the basement; the main 10.5-12 m deep, gabled (0.65) or hipped at 35-42 degrees, eaves 0.15-0.25 m; the close door in the middle (1.1-1.3 m, 2.3 m tall) at the back of a reveal 0.9-1.5 m deep, under a round arch on three rows in ten; no rear extensions or outriggers (the back court is the closes') |
| Bays | The front's five columns (`home_bay_count`): two full-height bays a close (`pair_bays`), either side of the door's column, or (0.4 of rows) at the party walls beside the next close's; each takes what its column leaves between the windows beside it (the shell's margin round them), the door's reveal and 0.35 m off a party wall; canted (0.85) from a 1.1-1.5 m front light, else square |
| Caps | 0.85 of rows (`home_bay_capped`): the bay's walls carried 0.5-0.9 m past the main's wall plate (the cap stands over the eaves, as the sheet's), stone cheeks where its run back meets the main's slope, then a hipped cap at 50-58 degrees over the bay's outline run back into the main (`home_bay_cap_back`: a foot about square), its back buried in the main's front slope (`add_capped_bay`: the walls' body, a filler body under the cap's planes, the cap's slabs all round); a finial at the apex on 0.6 of rows. The rest flat under the cornice, the brownstone's way (`full_bay_top`) |
| Windows | Tall sashes: the head 2.15 m plus 0.85 of the storey's height over 2.85 (`home_win_head`; the shell, the insertions' windows and the walls' lists read it), 0.14 m reveals; a basement light under each of the ground floor's street windows and each bay's front light (sash bars painted, no kit frame) |
| Stacks | A long mutual stack on every party wall at the ridge, 6-8 pots (0.3 m and 0.32 m a pot long), and one on most gable ends (3-4 pots), 1.4-2.0 m over the ridge, in the walls' ashlar |
| Finishes | Sandstone ashlar (the facade stone set): red on three rows in five (`H_STONE[3]`, the unused granite until now), blond on the rest; the kit's stone dressings in the same stone (`home_kit_flags`); slate (0.9) |
| Character | Sashes on stone sills; eared architraves round the street's windows on the richer rows (0.35 + 0.4 x affluence), stone lintels on the top floor under the cornice and round the back; a panelled close door under a fanlight (0.55) or a pediment or flat doorcase; cast-iron ogee gutters, hoppers, downpipes; a stone cornice at the wall head under the soffit (the sill course's section, 0.24 m deep, 0.1 m proud), a sill course over the ground floor, a plinth over the basement; the bays banded in stone at each storey's head (no timber posts or aprons); gabled or hipped dormers on the street's slope on 0.65 of rows; plastic replacements on a quarter of the closes, more where tired |
| Boundaries | Spear-topped area railings on a kerb of the house's own stone, an iron gate to each close's steps as wide as them, rails up them; the steps run from a landing over the area at the door down to the railings' line (`home_stoop`: 0.3 m treads, the landing the rest, 0.3 m at least), as the sheet's rise from the pavement |
| Retrofits | Britain's profile, a lamp at the close's mouth (0.7). Insertions from panels 2-6: boxes 0.35 (glass 0.7, screen 0.2, concrete 0.1), rounded bays 0.2, frames 0.15 (square or chamfered), hexagons 0.12, fins 0.05, screen strips 0.15 (star lattice on most), glass roof rooms 0.12. A close's bays are wider than their columns, so every hung insertion and member is narrowed to keep clear of them (`home_ins_clear_bays`); a roof room needs 2 m of slope between the caps (inner pairs leave none: it is left off and logged). A grounded box or rounded bay takes the place of one of the close's two bays, its owner's (`unit_bay`) |

**The dormers' cheeks (a kit fix, every style).** The user found the tenement's dormers flickering at their sides: since HM4 each
dormer's cheeks ended in the plane of its front's boards, so a 10 cm strip each side of every dormer's front was two faces in
one plane (the covering against the white boards). The cheeks now end 2 cm behind the front's face and stand 5 mm proud of
the boards' sides (`dormer_cheeks`).

**The lab.** Tenements on detached plots or pairs never occur in the city; the lab still builds and checks them (city_test
may force them) but leaves them out of its style tables and the archetypes' budgets (`city_row`). The 26 styles before the
tenement keep the rows they always had (`lab_row`: a row of each newer style follows each round of them, on indices of its
own), so their tables, coverage and budgets compare with every earlier run: at 10,000 rows they are identical to HEAD's.
A close's budget is its own: near 1,700 triangles, far 115 (1,513 and 105 on average, a terraced house's 120 a metre of
frontage near), and its kit instances its frontage's share of a house's 230 (`home_kit_budget`). Coverage: sashes, stone
sills, the sill course, plinth, architraves, fanlights, finials, hoppers, gabled dormers, spear railings, gates, stoop
rails, lanterns; the leftovers' table bars quoins, bargeboards, half-timbering, hung tiles, gabled canopies, bay posts and
aprons and shutters from it.

**HM5n1, North America** (23 modules, `PMK_H_LANTERN_IRON` to `PMK_H_DOOR_ARCH2`, and two assemblies; no new materials):

| Style (sheet, panels) | Modules |
|---|---|
| Shared | iron lantern on a scrolled bracket, six-sided glass lit by night (Spanish 1, 2, 4; the colonial's carriage lanterns); squared timber member; box cornice with dentils (eleven a metre); bracketed cornice over a panelled frieze (a scroll bracket a metre) |
| Craftsman (1-6) | tapered square column on its pier's cap stone; purlin's end under a verge; `hk_gable_truss` (collar, king post, struts of timber members); the porch braces are HM4's knee brace turned onto the columns |
| Mid-century (1, 3, 4) | window wall's mullion bay (a run stretched in x and y: tall lights, a clerestory's short ones, the mullions on up into a glazed gable); transom bar (head, sill, transom); flush door with four staggered lights |
| Builder's colonial (1) | sidelight; sectional garage door, single and double (raised panels, lights in the top section); `hk_pediment` (the level dentil cornice with returns, cornice heads raking up to the apex) |
| Spanish colonial (1, 2, 6) | bell on its yoke (hollow, its clapper, bronze); pier's moulded cap, turned half over as its base; round-headed window frame (grid, a fan round a half wheel); chimney top with arched vents under a hipped tiled roof; barrel tiles' ends along an eave (pans and covers, mortar in the covers' mouths) |
| Triple-decker (1, 5) | boxed porch column (raised frames round its panels); newel post; the bracketed cornice shared |
| Brownstone (1) | pedimented and flat window hoods on consoles; the entrance's hood on long consoles with a modillioned cornice; a pair of arched doors under a fanlight, round-topped panels |

The raking cornices (`hk_pediment`, the pedimented hood) run along the slope in a frame whose y stays plumb (`pm_frame`
with ex along the slope, ey up), so the two sides meet in a plumb joint at the apex and stand plumb over the level
cornice's ends: no overlap there to z-fight, at any pitch. The pier's cap stretches in x and z to its pier; turned half
a turn about z it is the base. The bell gable's outline, arcades, towers, porch stacks, window walls' openings, carports
and garage wings are the shell's (HM5n2); the stucco, rubble, shingle and brown sandstone finishes too.

**Measured** (`pmodel_lab --only house`, 2026-11-30): every module closed, deterministic, no bad normals; L0 24-1,872
triangles (the double garage door the most, then the single and the bell), L1 24-588, L2 12-188; 18,654 over the three
levels together, the library at 488,916, its cap raised from 480,000 to 500,000. Vignettes on stand-ins of each sheet's
panel 1 (craftsman_na, midcentury, buildercolonial, spanish, tripledecker, brownstone): 31-118 instances (the
triple-decker's 118, its three porches' balustrades and the bay the most), within a house's 150. Boards
`build/home/hm5n1/board_vignettes.jpg` (each sheet's panel 1 beside its vignette) and `board_modules.jpg`. Not yet seen in
the game: nothing places them until HM5n2.

### The craftsman and the mid-century (HM5n2a)

HM5n2 builds North America's bodies to their sheets' panel 1 and places HM5n1's kit on them, in three steps (the user's,
2026-11-30): the craftsman and the mid-century with the shared machinery (HM5n2a), the builder's colonial and the Spanish
(HM5n2b), the triple-decker and the brownstone (HM5n2c). Every new draw comes from a stream of its own (`r6`), so the 21
styles outside North America keep their houses: home_lab's tables for them are identical to HEAD's at 10,000 rows.

| Part | The craftsman (its sheet's panel 1) | The mid-century (panels 1, 3, 4) |
|---|---|---|
| Body | a storey and a half on 0.7 (one storey and a knee wall of 0.6-0.9 m: rooms in the roof), two storeys on 0.3; front-gabled at 30-34 degrees (`frontGable`: a detached main no wider than it is deep, its ridge running back), eaves 0.6-0.9 m; a raised basement of 0.8-1.2 m; no bays | one storey, 9-16 m long; a low front gable at 12-18 degrees (0.45: the user's departure from section 13.5's 25), flat with an open deep overhang of 0.9-1.5 m and no parapet (0.45, `home_open_flat`), a low hip at 18-25 (0.1); the door in a recess (0.7) or under a flat hood |
| Porch | a veranda across the whole front on 0.85 (else 0.6-0.8 of it), 2.0-2.5 m deep, under a lean-to at 15-20 degrees or (0.35) a low gable of its own at 18-24 before the main's (its eaves 2.6-2.75 m so they clear the windows behind); its deck rubble to the floor; battered rubble piers (0.72 m at the foot, 0.58 under the cap stone) at its corners and about every 3.3 m, each carrying the kit's tapered column, braces to a deep beam; a solid rubble parapet between them with its coping, returning along the sides to 0.45 m off the wall; broad steps (2.0-2.5 m) between rubble cheek walls, as far out as the risers need (the yard a stoop's run deeper: `plots.c`, +1.5 m where the row has no pad) | none: the deep eaves cover the door |
| Front | a ribbon of three gridded lights in the street gable over the porch's roof (two where the gable is narrow; `HSW_RIBBON`), a stick truss over it (0.75, `hk_gable_truss`), purlins' ends between knee braces under the verges, rafter tails along the eaves | the window wall (`HSW_WALL`): floor to eaves across the longest stretch the door and a chimney mass leave, under a front gable the whole stretch and on up into the triangle under the rakes, else 3.5-5 m of it; mullion bays (`PMK_H_WIN_WALL`), transom bars at its foot, head and a door's height; a clerestory band (`HSW_CLERESTORY`) high in the free bays on half the flat-roofed rows; picture windows beside it, aluminium sliders round the back |
| Stacks | a rubble stack on a side wall where the side yard has room (`HC_MASS`, 0.6; on the ground against the wall, 0.6 m over the roof within 3 m, the usual rule), else on the ridge | a chimney mass at the front (0.6): 1.6-2.2 m wide, 1.0-1.3 deep, 0.6 m proud of the wall at the end away from the door, rubble or brick, 0.2-0.6 m over the least height the rule allows |
| Other | a dormer on a side slope where the roof is tall enough (0.45 of those), away from the side stack | a carport on half the garages (`HWING_CARPORT`: a thin flat roof on posts, under the main's eaves, the drive under it); beams out under the open eaves about every 1.15 m (`mc_beams`); a breeze-block screen in the yard beside the door (0.4, `mc_screen`); the flush door with its staggered lights (`HK_DOOR_FLUSH`) |
| Finishes | cedar shingles (`HW_SHINGLE`, house_cedar from ambientCG WoodSiding013: 0.6) or lap siding; the basement in rubble (`HW_RUBBLE`, house_rubble from Bricks089, the lower zone: to the floor on 0.65, to the sills on the rest), the porch and stacks in the same stone | Roman brick in tans and browns (0.4), render, boards; masses rubble (0.5) or brick |
| Off (home_lab's leftovers) | HM5's slim posts on brick piers, square posts, turned balustrades, bays, quoins, panel shutters; British pieces | panelled and half-glazed doors, shutters, timber sills, bays; British pieces |

**Duplexes** (the user's, 2026-11-30: one house in eight of the craftsman, the Spanish and the mid-century): North America's
street sides are pairs at 0.162 of the weight (0.081 in the north-east): city_test counts 907 pairs to 6,024 detached houses
in the home city's suburbs, 0.131 (it checks 0.08-0.18); the four detached styles take the same share of pairs as of detached
houses. A
craftsman pair is side-gabled under one roof, a storey and a half, a gabled dormer over each half's veranda; a mid-century pair
is long and low, a window wall each. Both stay one storey (the other styles' pairs are two).

**Measured** (home_lab, 10,000 rows): no failures; the craftsman on a rubble basement on every unit, cedar on 0.62; coverage
(a unit with one at least) tapered columns 0.82, purlins' ends 0.59, timber members (trusses, beams) 0.83, gabled dormers 0.63
(the pairs'), the mid-century's window walls 0.78, transom bars 0.78, flush doors 1.00, sliders 1.00, beams 0.42, breeze
screens 0.26. Budgets met: near 904.7 a detached house (1,000), 727.9 a semi's unit (735), far 60.0 (61); the craftsman
detached 852 near on average (a duplex's unit 655), the mid-century 293 (245). ctest 25/25. Boards `build/home/hm5n2a/board_noon.jpg`, `board_before_after.jpg`,
`board_night.jpg`, `board_materials.jpg`. The frame against HEAD (RTX 4080 SUPER, the best of two runs, the same
cameras): a craftsman street at 9 m +0.05 ms, 16 m +0.11, over its roofs +0.06; a mid-century street at 16 m -0.19, over its
roofs -0.09 (the kit pass 0.02-0.05 ms cheaper: fewer, larger pieces than HM5's drafts; the shells' city pass -0.07 to +0.06).

### The builder's colonial (HM5n2b1)

HM5n2b was split in two before starting (each style an L of its own): the builder's colonial here, the Spanish in HM5n2b2.
The colonial is built to its sheet's panel 1, its dormers from panels 2, 4 and 6; every new draw from HM5n2a's `r6`, so the
other 26 styles keep their houses (home_lab's rows for them identical to HEAD's at 10,000).

| Part | The builder's colonial |
|---|---|
| Body | two storeys on 0.9, tall rooms (2.95-3.1 m: the portico's pediment under the middle upper window); side-gabled 0.75 at 30-36 degrees, else hipped; eaves 0.3-0.45 m; no bays; a detached main no deeper than it is wide (its ridge along the street); the lot 11.5-15 m (`home_style_frontage`) |
| Front | the door always in the middle; an odd window rhythm (`home_bay_count`: the odd count nearest the front over 2.4 m, five on most, three on narrow ones; a row's narrow units as before), so the windows stand mirrored about it; 6/6 sashes a metre wide on stone sills (timber on siding), flat stone lintels on brick, casings on siding, louvred shutters on 0.85 of rows |
| Front gable | on 0.6 of side-gabled detached rows (`HUnit.xgA..xgB`, `home_xgable`): three bays wide on a five-bay front, two (window to window) on a three-bay one, one where that won't keep its apex `PED_CLEAR` (0.45 m) under the ridge at 20 degrees; flush with the front, its tympanum in siding (the trim's white or cream over a brick front: panel 1), its rakes' foot on the eaves cornice's top plus the raking cornices' height, its roof run back into the main's slope and buried in it; no verge past the tympanum: the kit's raking cornices are its edge (`hk_pediment`, the level dentil cornice across its foot), the link house's roundel as its vent. Shell-only: no volume in the graph (the rules check it keeps to the front) |
| Portico | on 0.7 of fronts (`HP_OPEN`), 1.2-1.8 m deep, as wide as the windows either side leave it: single round columns at its corners (the doorway plus `PORTICO_ONE`), paired ones where it holds them (`PORTICO_PAIR`); its entablature (the dentil cornice and returns back to the wall, at `PORTICO_S`) over the door, its transom and the ground windows' lintels, so the returns pass over them and their shutters; a pediment at 20-23 degrees on it (a departure from section 13.5's 25), flattened so its apex keeps 0.15 m under the middle upper window's sill; its tympanum closing the frieze (`add_body` from the entablature's top); else a flat hood on brackets |
| Doorway | the six-panel door; under a portico, a sidelight each side and a transom light over all three on 0.6 (`HDoor.lights`: the shell's openings, the kit's `PMK_H_SIDELIGHT` in each, the transom's bars the shader's) where the portico still fits; iron lanterns either side on 0.6, set in the wall between the doorway and the nearest window's shutter (both or none) |
| Eaves | the dentil cornice (`PMK_H_CORNICE_DENTIL`) under the front eaves on 0.8 of rows, under the soffit at its full reach, cut where the front gable's own level cornice stands, returned at free corners; the double garage's along its front |
| Roof | three gabled dormers over the window columns nearest the middle on 0.4 of rows with no front gable (all three, else the middle one); stacks at the gable ends |
| Garage | on 0.8 of detached rows, also where the row parks in its front yard (its drive is the pad: panel 1); a double (5 m and over) side-gabled, its ridge along the street, its eaves at 3.1 m so its cornice clears the door (a departure from the garage rule's lean-to or flat), a single a lean-to; an iron lantern beside it on 0.5. **Every style's garage doors** are now the user's art (2026-11-30, `assets_src/garage`: raised panels, ribbed steel, stained boards; `tools/garage_pack.py` lays their height, normal and ORM; materials `house_garage_<kind>`, ids in `HGD_*` order): `houseGarageDoor` fits the image to the opening a whole number of times each way (each image a whole single door, 2.4 x 2.1 m: HM5n3a, after the raised panels had tiled 2 x 2 on a door), its relief parallax mapped and self-shadowed, the painted ones in the row's garage colour, with a lift handle the art lacks. The colonial's mostly panels, the craftsman's boards, the rest mostly ribs (`add_garage_door`). The kit's sectional doors (HM5n1) are no longer placed. **Doors reach the drive** (HM10b3a, 2026-12-22): the colonial's double door (5.0 m) on any garage 5.4 m wide or more, its single (2.6 m) on 3.0 m, piers 0.2 m at least (`home_garage_door`); a garage door's opening is flush at its host's foot (`Solid.flush`: no EPS_S strip left under it, which the city's footing had stretched into a lip); in the city every garage's floor (its `y0`) is the lowest ground along its door, as a lock-up's, the door standing on it (`row_bases`) |
| Finishes | red brick 0.45 (panel 1), lap siding 0.55 in greys, tans and creams (2-6); white or cream trim; shingle roofs |
| Off (home_lab's leftovers) | gabled canopies, bay posts, panel shutters, turned or square posts, spandrels, bargeboards, quoins, casements |

North America's terraces outside the north-east are all colonial (its only terrace style there), so about half the
colonial's units in a city are narrow row houses: they keep the sashes, shutters, flat hoods, dentil cornice and dormers,
but have no room for a portico, garage or front gable. home_lab checks those three on the detached houses alone
(`WANTD`).

**Measured** (home_lab, 10,000 rows): no failures; the detached colonials' coverage (a house with one at least): round
columns 0.59, raking cornices 0.74, front-gable vents 0.37, sidelights 0.19, iron lanterns 0.49, dentil cornices 0.95,
sectional garage doors 0.43, louvred shutters 0.61, gabled dormers 0.12; over all its units 6/6 sashes 0.84, dentil
cornices 0.82, flat hoods 0.94, dormers 0.28. Shells: the colonial's detached house 573 triangles near (435 before), 31 far
(27); the detached average 910.0 near (1,000) and 60.2 far (61); a pair's unit 352, a row's 296. ctest 25/25; city_test
passes (North America's duplexes 907 pairs to 5,790 detached houses, 0.135: the wider lots hold fewer houses). The frame
against HEAD (RTX 4080 SUPER, the best of two runs, the same cameras over the forced colonial slice): at 9 m +0.10 ms, at
16 m +0.19 (the kit pass +0.09-0.13: 9% more kit triangles and five more draws for the cornices, pediments, columns and
lights; the rest run-to-run noise in the clouds and terrain upload), over the roofs -0.12 (the wider lots, fewer houses). Boards
`build/home/hm5n2b1/board_noon.jpg`, `board_before_after.jpg`, `board_closeups.jpg`, `board_night.jpg`, `board_rows.jpg`
(captures `build/home/hm5n2b_buildercolonial`, `_semi`, `_terrace`).

### The Spanish (HM5n2b2)

The Spanish colonial to its sheet's panel 1, its towers from panels 2 and 5 (the user's call: the original house's); every
new draw from `r6`, so the other 26 styles keep their houses (home_lab's rows for them identical to HEAD's at 10,000).

| Part | The Spanish |
|---|---|
| Body | one storey on 0.55, two on 0.45, of rough stucco (white, cream, sand, ochre, pale pink; spalled lightly by upkeep, the stacks the walls' stucco); tall rooms 3.0-3.3 m (the arches); a one-storey main's walls 0.3-0.6 m over its ceiling (`knee`: room for an arcade's lean-to under its eaves); plinth 0.35-0.6 m; barrel tile at 20-26 degrees on rafter tails, eaves 0.3-0.5 m; gable 0.5 (a detached main front-gabled: `frontGable`), hip 0.25, flat behind a parapet 0.25; the style's least pitch 14 (its arcades' lean-tos: barrel tile laid at 3 in 12, a departure from section 13.5's 25, as the craftsman's 15); no bays, no gutters |
| Bell gable | on 0.7 of one-storey front-gabled detached mains without a tower, 0.25 of two-storey ones (a two-storey street gable carried up reads Dutch) (`HVol.gtop`, `home_bell_gable`): the street gable carried up flush as a parapet 0.32-0.44 m over the rakes (no verge before it), shoulders (quarter ellipses on 0.75, two steps on the rest) up the sides of a central tier 1.5-1.9 m wide whose round cap (or flat coping) stands about 2 m over the apex; a round-headed niche 0.95 m wide through the tier, the kit's bell on its yoke in it. Convex pieces unioned by the CSG; far, the tier alone |
| Arcade | 0.6 of fronts (`home_arcade`): two or three round arches (one under 3.9 m) 1.3 m wide at least on piers 0.45-0.55 m, a half circle where the head has room, else a segment from 1.8 m; the kit's moulded caps under the springing and the same turned over as bases, azulejo panels (the row's set, `HW_TILE`) on the piers' fronts between them. **Projecting** (`HP_VERANDA`, 0.55-0.85 of the front on the door's side, 1.8-2.4 m deep): a tiled deck, a stucco front wall 0.45 m thick up into its own barrel-tile lean-to at 14-18 degrees (its top under the main's eaves), side walls back to the main each with an arch where the depth holds one. **Loggia** (`HP_RECESSED` 3.4 m wide or more): carved behind the main's front wall between its end piers, the arches through the wall into it, a window beside the door in its back wall. A projecting arcade the front yard can't hold becomes a loggia (or, on a narrow front, the arched reveal) |
| Door | arched, always (the kit's studded leaves in the round arch stretched to it: `home_round_kit`): behind the arch nearest the unit's middle under an arcade, else in its own deep reveal; tiled steps as wide as its arch, their risers azulejo; iron lanterns on the arcade's end piers under their caps, else either side of the reveal (0.8) |
| Towers | detached only, never both, never with a bell gable, in a front corner away from the door and the garage (the door and arcade take the front beside it): a **bell tower** (0.12, `HWING_TOWER`) 2.6-3.2 m square, 0.3-0.6 m before the front, its storeys the main's and a belfry over the main's roof where it stands (`home_belfry`: a chamber carved in its top, a round arch through each face, the bell in the front one) under a hipped barrel-tile cap on rafter tails, an azulejo panel in its front under the belfry; a **round tower** (0.08, `HWING_DRUM`) of 12 facets (8 far), radius 1.4-1.8 m, its middle on the front's line (a quarter of it into the side yard where that has room), 1.2-1.8 m over the main's eaves and 0.2 m over its ridge at least, under a cone of barrel tile, narrow casements in its three street facets a storey and in its top stage, an azulejo band round it near the main's eaves. Both stand in the main's corner (attached), exempt from "reaches its main's top" alone; the rules check they keep to the front's corner and rise over the main |
| Windows | casements without sills, 0.2 m deep in the stucco; rejas on the street's ground windows on 0.7 of rows; the round-headed picture window on 0.65 of units, the ground floor's street bay farthest from the door (1.5 m off it at least), the kit's frame scaled whole to the bay and the storey (`HSW_ROUND`) |
| Roof | the barrel tiles' ends along the street's and the sides' eaves, porches' too (`tileEnds`); rafter tails; the Spanish chimney top on every stack (a front-gabled main's at its back gable, clear of the bell gable); a flat roof's front parapet laid with barrel tiles along its coping, canales through it on 0.6 |
| Off (home_lab's leftovers) | panelled, half-glazed and British doors, sills, square posts, panel shutters, gutters, flat canopies, bays |

**Measured** (home_lab, 10,000 rows): no failures; the other styles' tables and coverage identical to HEAD's. Coverage (a unit
with one at least, the lab's units mostly duplexes' halves): studded arched doors 1.00, tile ends 1.00, rafter tails 0.83,
casements 0.83, iron lanterns 0.74, pier caps 0.57, Spanish chimney tops 0.40, round windows 0.28, rejas 0.19, canales 0.14;
on detached houses bells 0.30, pier caps 0.62, rejas 0.37. Shells: the Spanish detached house 640 triangles near (377
before), 38 far (23); a duplex's unit 464 (336); the detached average 920.1 near (1,000) and 60.8 far (61), a pair's unit
732.5 (735). ctest 25/25. The frame against HEAD (RTX 4080 SUPER, the best of two runs, the same cameras over the forced
Spanish slice): at 3 m and 10 m +0.07 ms (the city pass +0.21-0.22: the stucco's arcades, gables and azulejo, 88 more draws;
the kit +0.03-0.04), over the roofs -0.14. Boards `build/home/hm5n2b2/board_noon.jpg`, `board_before_after.jpg`,
`board_night.jpg`, `board_towers.jpg` (the towers and gables as home_lab renders: the forced slice has none of the towers;
captures `build/home/hm5n2b_spanish`, `_spanish_semi`).

### The triple-decker and the brownstone (HM5n2c)

The last of HM5n2: the triple-decker to its sheet's panels 1 and 5, the brownstone (`rowhouse`) to its panel 1. Both live in
the north-east alone (the triple-decker detached, the brownstone in rows). Every new draw from `r6`, so the other 25 styles keep
their houses (home_lab's rows for them identical to HEAD's at 10,000).

| Part | The triple-decker (panels 1, 5) | The brownstone (panel 1) |
|---|---|---|
| Body | three storeys of 2.85-3.0 m, a flat a floor, over a raised basement of 0.9-1.3 m; the lot 9-11 m (`home_style_frontage`), the main 11.5-14 m deep; front-gabled at 32-40 degrees on 0.6, its walls carried 0.65-0.85 m over the top floor's ceiling (a knee, so the pediment's level cornice clears the top windows), else flat behind its parapet; the yard 2.2 m deeper where it has no pad (`plots.c`), for the stack and its stair | four storeys on 0.75 (0.6 before), tall rooms of 3.15-3.35 m, the windows' heads rising with them (`home_win_head`, the tenement's rule); the stoop, area railings and bays as HM5e1-HM5e3 built them; flat behind the cornice |
| Porch | **the stack** (`home_porch_stack`): a veranda of the main's storeys, 2.6-3.8 m wide and 1.8-2.2 m deep, from the front's corner on the door's side, the door in its middle; a timber deck on the basement's height, a slab at each upper floor (`STACK_SLAB`, its underside the ceiling below), the flat roof the volume's own, its top the pediment's level cornice's top (gabled) or the bracketed cornice's foot (flat); the kit's boxed columns at its front corners on every deck (a third between past 3.4 m, clear of the stair), balustrades along every deck's front and free side, the ground deck's open at the stair; timber steps down to the yard with the kit's newels at foot and head each side, a timber handrail over square balusters | the entrance's hood on long consoles (`PMK_H_DOOR_HOOD`, 0.8 of rows) in the flat canopy's place, over a pair of arched doors under a fanlight (`PMK_H_DOOR_ARCH2`, 0.6 of units, 1.15-1.3 m wide: the shell's half-circle opening, its springing `DOOR_ARCH2` of its width) or the panelled door under its fanlight; a recessed doorway as before on 0.3 |
| Doors | the half-glazed door at the ground and one to each upper flat on its deck, at the ground door's place (`home_stack_door`; the window there gives way, as a stair insertion's does) | |
| Bay | full height on every unit with room, on the other side of the door (canted 0.7), its top under the cornice (`full_bay_top`), the bay cornices at each storey | as before, its top lowered under the bracketed cornice's foot so the cornice runs over it unbroken |
| Top | **gabled**: the street gable closed as a pediment (`home_td_pediment`): its covering stopped at the wall, the kit's level dentil cornice across its foot (returned under the sides' eaves, cut where the stack's roof stands), the raking cornices up its rakes from its top to a plumb joint at the apex; a pair of sashes in the triangle (one where it is low); the stack's roof carries the dentil cornice round its front. **Flat**: the kit's bracketed cornice along the front and both sides, its top the parapet's (`BCORNICE_*`) | the kit's bracketed cornice along every unit's front at the wall head, its foot 0.15 m under the wall plate, its top the parapet's, in place of HM5's slim cornice and small brackets; carved in the walls' stone, as the bays' cornices (`PMK_H_CORNICE_BRACKET_STONE`, `PMK_H_BAY_CORNICE_STONE`: the user's call, 2026-12-01, the sheet's; the painted ones looked black under the brownstone's dark trim) |
| Windows | sashes in casings on timber sills; basement lights under the ground windows (the tenement's), none behind the stack | tall sashes on stone sills under hoods on consoles: pediments over the parlour floor's street windows on 0.7 of rows, flat cornice hoods over the rest and the floors above (`PMK_H_HOOD_PEDIMENT`, `_FLAT`, scaled across), where the wall over each is free; none in a bay; lintels and arches only round the back |
| Finishes | cedar shingles (silvered, grey, brown) 0.6 or clapboard in whites, creams, greys and slate blue; the basement rubble on 0.6, else parged concrete; white or cream trim | brown sandstone ashlar on 0.75 of rows (`H_STONE[2]`, "brownstone", warmed to the sheet from the dark chocolate only the rowhouse wore), red-brown brick on the rest; the hoods, consoles and cornices in the walls' stone; frames and doors' trim dark brown mostly |
| Off (home_lab's leftovers) | gabled canopies, turned posts, spandrels, quoins, shutters, eaves brackets | HM5's eaves brackets, quoins, gabled canopies, hood moulds |

**The lab's rows.** A brownstone pair or house and a triple-decker pair or row never occur in the city: the lab still builds and
checks them but leaves them out of their styles' tables and the archetypes' budgets (`city_row`, as the tenement's). On that
basis HEAD's detached far average was 61.95 (the lab's cheap brownstone houses had held it at 60.8): the detached far budget is
62.5 (was 61).

**Measured** (home_lab, 10,000 rows): no failures; the other styles' rows identical to HEAD's. Coverage (a unit with one at
least): the triple-decker's boxed columns, newels and balustrades 0.84 (the rest, on the shallowest strips a block leaves, keep a
canopy over the stoop: their yard can't hold a deck and its stair), half-glazed doors 0.97, dentil cornices and raking cornice heads
0.54, bracketed cornices 0.46; the brownstone's bracketed cornice 1.00, flat hoods 0.97, pedimented hoods 0.28, arched pairs 0.58,
entrance hoods 0.47. Shells: the triple-decker 874 triangles near (776 before), 37 far (32); a brownstone unit 828 near (803), 29
far; the detached average 920.5 near, 62.1 far; a pair's unit 734.3. ctest 25/25. The frame against HEAD (RTX 4080 SUPER, the best
of two runs, the same cameras over the forced slice): a triple-decker street at 3 m +0.32 ms, 10 m +0.24 (the kit pass +0.17-0.20:
94k kit instances offered to 57k, the stacks' columns, balustrades and the stairs' balusters), over the roofs +0.08; a brownstone
street at 3 m +0.03, 10 m +0.14, over the roofs -0.10. Boards `build/home/hm5n2c/board_noon.jpg`, `board_night.jpg`,
`board_before_after.jpg`, `board_closeups.jpg` (captures `build/home/hm5n2c_tripledecker`, `_rowhouse`).

**Snags fixed with it (the user's, 2026-12-01; every style).** A craftsman's open gabled porch (an owner's, one in seven) was drawn
as a plain porch, 1.8-2.7 m, and its steps came out 0.3 m wide between solid rubble: it is `CRAFT_PORCH_W` (3.4 m) wide at least,
and a narrower one's steps run between its piers without cheek walls. The first step up to a house stood two to four risers tall
in two ways: where a yard couldn't hold a stoop's landing and its treads the bottom steps were cut off at the street (a
brownstone in six in the lab, craftsmen, triple-deckers, Georgians, a third of the bungalows), and where the ground falls from
a house's footing (the highest under it) to its steps' foot, the walls' footing stretched the bottom step down to it. Now a
stoop's landing gives way (0.6 m, then 0.3) before its treads go under 0.16 m, the treads go to `STEP_TREAD_MIN` (0.12 m) before
a step is lost, a porch deck's steps are notched back into its front where the yard can't hold them (and slid along to keep
within it: `home_deck_steps`), and every stair adds risers down to the ground at its foot (`HUnit.fall`, set where the game seats
a row: `src/city/homes.c`; `home_step_risers`); the stoops' iron rails, the triple-decker's stair rails and the Spanish risers
follow. In 3,000 lab rows no stair loses a step (1,542 did).

## North America's retrofits, balconies and boundaries (HM5n3a)

The shared parts switched on for the five North American styles with new sheets (the craftsman, Spanish, mid-century, builder's
colonial and triple-decker; the brownstone had them since HM5c1): `home_retrofit_style` now leaves out Britain's modern alone.
Their insertions (panels 2-6) are HM5n3b's, so `draw_plans` still passes them by. Every new draw is the unit's or the row's own
hash, and every new rule is keyed to these styles: home_lab's tables for the other 21 styles stay identical to HEAD's.

**The retrofit kit** (`profile`, each style's panels 1-6): steel tanks and risers on nearly every house, as the sheets draw them;
solar on a slope or a frame, terraces under canopies on the flat roofs (the mid-century's, the triple-decker's), banks of meters on
the triple-decker (a flat a floor), weather vanes and bougainvillea on the Spanish. Two rules changed for them alone: a front-gabled
roof's side slopes stand in for the street's and the back's slopes (its eaves run along its sides: `slope_side`), so its tanks and
panels have somewhere to go; and a veranda before the door no longer counts as the door's surround, so the light goes on the wall
beside the door under it (the craftsman's panel 1). Where HM5n2 hung iron lanterns either side of a colonial's or a Spanish door,
those are its light.

**The Spanish balcony**: an iron balcony on carved timber brackets at one upper window (`BSTYLES`: 0.35 of two-storey units, one
bay; its sheet's panels 2, 3).

**Boundaries** (`BDEFS`; the graph's weights in `STYLES`):

| Style | Front (built on) | Its parts |
|---|---|---|
| craftsman | a rubble retaining wall 0.6-0.9 m (0.85) | slab cap stones, square rubble piers (0.55 m) either side of the path, an iron gate on 0.3 (panels 5, 6), a raised bed behind |
| spanish | a stucco wall 0.75-1.0 m in the house's render with a band of square slots under its coping (0.7 of rows), on 0.8 | stepped piers beside the path, an azulejo panel on their street face (0.6 of rows), iron lanterns on them (0.5); on a quarter of rows the wall is 2.2-2.5 m high with a **great arched gateway** on the path (panel 4: `add_gateway`, a block of the render 0.5 m past a 1.8-2.2 m round arch, a segmental top, iron leaves under the springing, an iron lantern either side), the drive's gap a pair of iron leaves |
| midcentury | a low concrete plinth under a breeze-block screen (0.55 of rows), else a concrete planter wall with its bed; on 0.5 | none: the path open |
| buildercolonial | a planter wall 0.45-0.65 m in rubble or ashlar (0.4 of rows) with its bed, on 0.45 | piers either side of the path; the path open |
| tripledecker | none (its sheet's fronts are open) | |

Their walls turn back along the side lines to the house's front, as every style's do (the user, 2026-12-01: no stubs at the
corners; a first cut along the street alone was undone; the side and rear lines past the house are HM7b's, in the front's
material where the front is a wall). Their piers stand beside the path's gap alone (`pathOnly`: `pathPiers`); far off only the
street line's walls are drawn (`farStreet`), and a gateway is its gap.

**Raised beds** (the user's call, 2026-12-01: the sheets' walls hold soil; planting is the greenery's). Behind a plain front wall
(no top) of a unit whose owner keeps one (the craftsman's 0.85, the colonial's and mid-century's planters all), `lay_beds` scans the
wall in 0.25 m columns for how deep a bed may go (0.9-1.5 m on the craftsman's): 0.6 m off the house and its porches (a strip to
walk), 0.8 m either side of the path (the steps beside it), off drives, cars, sheds, a chimney mass; a run of columns 0.6 m deep
and 0.8 m long at least is a bed (`HE_BED`, a site). A tree's place under one is given up (HM7 decides which hold a tree). The shell
walls its back and its ends at a gap (`BED_WALL`, 0.15 m) to the front wall's height; an end at a drawn side wall stands against
it. Its soil is a kit module (`PMK_H_BED_SOIL`: a mounded grid, `PMAT_HSOIL`, the terrain's `land_soil` grain under dark damp loam
and a little bark), 7 cm under the walls' tops. It collides as a whole.

**Measured** (home_lab, 10,000 rows): no failures; the other 21 styles' tables, coverage and triangles identical to HEAD's. A
detached house's (a unit's with one at least): tanks 0.73-0.95, solar 0.5-0.67, meters 0.87-0.99, door lights 0.86 on the craftsman
(0.21 before the veranda rule); front walls built on 0.85 of craftsman units, 0.82 Spanish, 0.47 mid-century, 0.46 colonial;
beds on 0.78 of craftsman houses. Shells, near / far (HEAD's in brackets): craftsman 1,147 / 41 (858 / 41), Spanish 953 / 46
(640 / 38), mid-century 365 / 28 (293 / 28), colonial 742 / 31 (573 / 31); the detached average 953.9 / 62.4, a pair's unit 765.5
near (733.7): **the semi's near budget is 770** (was 735; the pairs' walls and returns, path piers, beds and slots, which every
front of their sheets draws). ctest 25/25. The frame against HEAD (RTX 4080 SUPER, the best of two runs, the same cameras over the forced
slice): a craftsman street at 3 m -0.07 ms, 10 m -0.02, over the roofs +0.04 (the kit pass +0.01-0.05); a Spanish street at 3 m
-0.36 (its high walls hide the yards behind them), 10 m -0.02, over the roofs +0.06. Boards `build/home/hm5n3a/board_noon.jpg`,
`board_night.jpg`, `board_before_after.jpg` (captures `build/home/hm5n3a_<style>`).

## North America's insertions (HM5n3b1)

HM5n3b was split in two before starting: three of the sheets' forms are new geometry (box dormers through a front-gabled
roof's side slope, solid towers rising past a pitched roof, the triple-decker's concrete porch stack), HM5n3b2's. This step
switches the five styles' draws on with their final tables (`IST`, from panels 2-6) and builds every kind the HM5c2 machinery
does; a unit whose drawn kind takes one of HM5n3b2's forms stays plain until then (`home_insert_later`), as HM5c2's steps did.
Every new rule and draw is keyed to the five styles (`na5`) or drawn from a hash of its own: home_lab's rows for the other 21
styles are identical to HEAD's at 10,000.

| Style | Kinds (a retrofitted unit's draw) | Forms |
|---|---|---|
| craftsman | box 0.35, frame 0.25, round 0.2, roof room 0.15, screen 0.1, fins 0.1 | its upper box hung over the veranda's lean-to (6), the roof resting in under it; where its upper rooms are in its roof (one-storey houses, the pairs) the box's weight goes to a roof room, a box dormer (call 3: through a pair's street slope now, a detached house's side slope at HM5n3b2); frames angled, breeze blocks in a cell on 0.6 (3); cedar slat screens, stained brown or silvered (4); its rounded bay in its basement's rubble on half (5) |
| mid-century | frame 0.4, screen 0.3, roof room 0.2, fins 0.15, round 0.15 | angled frames with breeze blocks on 0.7 (2, 6); a breeze screen strip (3); a concrete room on the flat roof (4); cedar slats (4); the rounded bay in rubble, on the ground in a front bay's place, the window wall moving to the longest stretch it leaves (5) |
| builder's colonial | tower 0.35, box 0.3, frame 0.25, screen 0.1 | a glass box across the first floor (4), the door's hood kept under it; an **arch** round the door (5) where the doorway has no portico to clear, else a portal with its corners cut **centred over the portico** (6); towers on detached houses only: glass (0.2) now, screen and rubble HM5n3b2's |
| Spanish | frame 0.35, box 0.3, roof room 0.25, screen 0.1 | angled frames (3); an **arch** round the door (6); glass and pierced screen boxes (5, 6), on a one-storey house on the ground in a front bay's place; glass rooms on the flat roofs and hips (4; on a front gable through its side slope, HM5n3b2's) |
| triple-decker | round 0.3, frame 0.25, tower 0.2, screen 0.15, fins 0.1 | the bay rebuilt as a drum the full height (3); a frame with its corners cut **round the porch stack**, in front of it (4); slats (3); its screen tower (6) HM5n3b2's |

**The rules added** (`member_fault`, `ins_fault`, feasibility): a grounded insertion keeps off a North American door's way (the
steps' width, a craftsman's broad 2.6 m, out past the porch in front of the door by 1.8 m: `door_approach`), a loggia's mouth
(the Spanish arcade carved behind the front) and a chimney mass standing before the wall (the mid-century's); members keep off
the chimney mass at any height; a one-storey house's frames, fins and strips stand on the ground beside the door's way, never
on corbels (those only over a pavement); a hung box or drum may rest on a lean-to porch roof whose covering runs up to 0.7 m
into its underside (craftsman 6); a tower stands on a detached house beside the door's way and porch. **Arched frames**
(`HIS_ARCH`): two legs, a head, a round arch under it (its spandrels eight upright convex strips over its chords), a half circle
where the springing clears 2.4 m and 0.3 m over what stands under it, else a segment no flatter than 0.6 of one, else refused;
it projects as the sheets' do, its legs 1.25 m clear of the wall at least. The front's window list the insertions keep clear of
(`home_front_windows`) now has the Spanish round window at its real size, and on the five a tie back to the wall keeps clear of
the windows' margins outright (the shell's "something in front" test has no tolerance: a head slab a centimetre into the round
window's margin had left it uncut).

**Measured** (home_lab, 10,000 rows): no failures; the other 21 styles' rows identical to HEAD's. Retrofitted 0.58-0.60 of each
style's units. Found (of the units drawing each kind; HM5n3b2's forms apart): craftsman box 0.84, round 0.54, frame 0.61, fins
0.67, screen 0.74, roof room 0.94; Spanish box 0.92, frame 0.83, screen 0.70, room 1.00; mid-century round 0.86, frame 0.79,
fins 0.73, screen 0.64, room 1.00; colonial box 0.96, frame 0.77, screen 0.79, glass tower 0.58; triple-decker round 0.87,
frame 0.95, fins 0.87, screen 0.85. Arches 0.13 of the Spanish's frames, a quarter of the colonial's on detached houses (its rows'
narrow fronts hold none); frames centred on the porch stack 0.30 of the triple-decker's. Left plain for HM5n3b2 in the lab:
84 craftsman roof rooms (side slopes), 52 colonial and 63 triple-decker towers. Shells near / far (HEAD's in brackets), detached:
craftsman 1,184 / 42 (1,147 / 41), Spanish 1,037 / 50 (953 / 46), mid-century 426 / 30 (365 / 28), colonial 803 / 35 (742 / 31),
triple-decker 942 / 36 (874 / 37); a pair's unit 775.9 near (765.5) and the detached far average 62.8 (62.4): **the semi's near
budget is 780 and the detached far budget 63** (were 770 and 62.5: the five retrofitted as every other sheet's are). The Spanish
round window's coverage floor is 0.18 (0.22: a one-storey house's grounded box takes its bay on some). ctest 25/25. The
frame against HEAD (RTX 4080 SUPER, the best of two runs, the same cameras over each style's forced slice at noon): every
street view within 0.03 ms but the colonial's at 16 m, +0.07 in the city pass (+0.15 in all, its runs 0.18 apart); over the
roofs the Spanish's +0.07, the triple-decker's city pass +0.08 (-0.03 in all), the rest within 0.02; the kit pass unchanged or
cheaper (the triple-decker's -0.02 to -0.07: a drum or tower in a bay's place carries fewer pieces). Boards
`build/home/hm5n3b1/board_noon.jpg`, `board_night.jpg` (each style's sheet beside three of its insertions near the slice and the
slice at 10 m), `board_before_after.jpg` (HM5n3a's slice beside this one's), `board_lab.jpg` (the new forms in home_lab's view);
captures `build/home/hm5n3b1_<style>`.

## North America's dormers through a side slope, solid towers and the concrete stack (HM5n3b2)

HM5n3b1 left three of the sheets' forms plain; this step builds them, and the triple-decker's concrete porch stack. The draw
is HM5n3b1's: every new choice is a hash of its own, so nothing that step placed moves, and home_lab's rows for the other 21
styles are identical to HEAD's at 10,000 (`home_insert_later` is gone: nothing is left plain).

| Form | Sheets | What is built |
|---|---|---|
| Box dormer through a side slope | craftsman 2, 6; Spanish 4, 6 | A roof room on a front-gabled main with no street slope rises through a side slope at `home_side_dormer_site`'s place (`wall` HIW_WEST or HIW_EAST, its plan along the slope): 2.4-4.4 m long, at the slope's street end first, else its middle or back end; glass (bands, glass, posts) or concrete (a body, its slab proud and run back into the roof, a window or two in its face, a narrow one in its street end a time in two). A loft room raised to full height, reached by the stair inside. The Spanish's 20-26 degree gables are too low for one (the lab finds none): its roof rooms stay on its flat roofs and hips. |
| Screen tower | colonial 2 (0.5 of its towers); triple-decker 6 (all) | The stair tower in cast concrete (cream, buff, warm or cool grey), 2.0-2.8 m wide, 1.8-2.6 m deep: a door at its foot, a recess up its front from over the door and the first floor to under its head with the kit's breeze blocks in its mouth and the stairwell's glass behind (the colonial's a panel its width less 0.25 m each side, the triple-decker's a strip 0.8-1.05 m), a slit window a storey in each side and one in a tall head. |
| Rubble tower with a glass room | colonial 3, 6 (0.3) | The basement's rubble (its colour) to the wall plate, a door at its foot, slits; over the wall plate a glass room to the deck on a concrete slab, 0.3 m proud of the rubble's front, a concrete band over it, black steel posts. |
| Rising past a pitched roof | colonial; front-gabled triple-decker | To a deck 0.25 m over the ridge (2.6 m over the wall plate at least, 5 at most), its head running back 1.2 m over a side-gabled or hipped main's street slope; against a front gable, and over the colonial's cross gable, it stands clear in front of it, its back face shown over the rakes. On the deck a cap and a hatch up from the stair, and the unit's tank (the retrofit layer puts it there before any cradle on the slope). Over a flat roof (the triple-decker's other 0.4) the glass tower's stair head, 2.6 m, its door out onto the deck. |
| Concrete porch stack | triple-decker 2 (call 4) | About one stack in five (its own hash) rebuilt in cast concrete: the decks' slabs and the roof's edges and soffit concrete (no dentil entablature round its roof), square piers 0.3 m in place of the boxed columns, the kit's precast pierced balustrade (`PMK_H_BALUSTRADE_PC`) along every deck and its free sides; its stair and doors as they were. |

**Use and access** (the user's rule: every retrofit works for the people living there): a tower is a stair from the door at its foot to every floor (the colonial's
upper floors let as a flat, the triple-decker's flats), to its glass room and, by the hatch, to the deck and its tank; a side
dormer is a loft room reached from inside; a concrete stack is the same porches and stair.

**The rules added** (solid towers only; the glass towers keep HM5c2c1's): the head clear of the stacks (0.3 m), and of any roof
run up into the street slope there (a bay's, a porch's); the colonial's cross gable is no longer a refusal: a tower beside it
is tried first, in a strip its front leaves at an end of the main (1.7 m wide at least), and over its span the tower stands
clear in front of it. A side dormer: its side's site (the same side, within its run, its face and inner end the site's), its
top 0.3 m under the ridge, clear of the stacks, apart from the unit's other insertions by their boxes along their walls
(`home_ins_rect`). The eaves' gutters and cornices already stop at solids; the kit's dormers and the retrofit layer keep off
their occupancy.

**Measured** (home_lab, 10,000 rows): no failures; the other 21 styles' rows identical to HEAD's. Found (of the units drawing
each): craftsman roof rooms 0.95 (0.08 of them through a side slope, 0.75 of those glass); colonial towers 0.63, of them screen
0.53, rubble 0.26, glass 0.21, 0.79 with a deck; triple-decker towers 0.67, all screen, half with a deck (the other half over a flat
roof); 0.18 of 331 porch stacks concrete. **The user (2026-12-06, at the board): the new forms were too rare** (a solid tower on
7.5% of detached colonials, 8% of triple-deckers, a side dormer on 14% of craftsman houses), so the draw's weights were raised to
about one in five: craftsman roof rooms 0.5 (0.15), colonial towers 1.5 (0.35), triple-decker towers 1.0 (0.2); now 13.5%,
22.5% and 19% of detached houses (the colonial's capped by room beside its door's way and the cross gable). Shells near / far:
a detached house 967.9 / 63.6 (966.4 / 62.8): **the detached far budget is 64** (63: the towers rise past the roofs and are seen far);
the pairs' and terraces' units unchanged. No new z-fighting (city_test --zfight at five of the new forms: the same pairs as
HEAD's). ctest 25/25. The frame against HEAD (RTX 4080 SUPER, the best of two runs, the same cameras over each style's
forced slice at noon): every view within 0.04 ms (the craftsman's over the roofs +0.04, its city pass +0.06); the colonial's over
the roofs 0.16 ms cheaper (its towers hide roof and yard behind them); the kit pass unchanged or cheaper. Boards `build/home/hm5n3b2/board_noon.jpg`,
`board_night.jpg` (each style's sheet beside its new forms near the slice and the slice at 10 m), `board_before_after.jpg`
(HM5n3b1's slice beside this one's), `board_lab.jpg` (the forms in home_lab's view); captures `build/home/hm5n3b2_<style>`.
home_lab's repair tallies no longer start a fresh tag from the count the last archetype left in its slot (at HEAD the semis'
"insert" and "lean" were 906 and 3,114 too high, the terraces' likewise).

## Lamps and shadows (HM6a)

The first of HM6's four steps (lived-in and lit: the plan's section "HM6"). Every sheet's night panels light each door
(lanterns, bulkheads, a porch soffit's downlights) and the light falls on the wall, the steps and the yard round it. Until
now the houses' lights were emissive only, and the houses themselves were left out of the ray-traced lit set.

**The houses in the ray-traced lit set.** `prepass.frag` now marks `MAT_HOUSE` and the houses' kit `PG_LIT` and `PG_SKY`:
lamps' shadows from slots (soft, denoised) instead of a hard ray traced in `city.frag` for each light, and the sky trace by
day (under eaves, porches and balconies the sky's light falls off). What kept them out (found at HM4): a base chunk's far
shells, in the TLAS to 584 m, lay over the near shells' decks within 220 m, so flat roofs went black. A base chunk's far-shell
casters (its roofs and stacks: `city_home_far`) are now a second BLAS (`blasFar` in src/render/chunks.c), left out of the TLAS
while the chunk's near shells are drawn (the CPU twin of `CHUNK_HOMES_NEAR_BIT`).

**The lamps.** What of a unit's kit glows (`lamp_of` in src/city/homes.c) becomes a light: a lantern (the retrofit's, the iron
one, a red paper one) or a bulkhead as a lamp at its glass's middle, a downlight 5 cm under its lens, an LED strip as a tube
along it. A unit's lamps within 1.2 m of each other are one (a canopy's row of downlights), and a unit keeps three: by the door
first, then downlights, then strips. Each is a vendor's light record (src/city/light_tiles.c `city_home_light`) in a house's
colour (6 warm, 7 a paper lantern's red), its unit's lamp byte in the seed's place; `houseLampOn` (common.glsl) turns both the
glass and the light on together, by the lamps' photocells and the homes' hours. A lamp reaches 5 m, a strip 5 m past its ends;
a lamp is 3.0 strong with a soft core (a lantern's glass a hand's width off its wall), about a twenty-fifth of a street lamp.
The lanterns and bulkheads no longer cast (their glass held their own light in).

**Where the lamps are tabled.** They are where the near layer's kit is, which the base chunk's generation never builds (it
would dress every row out to the view's 1.9 km). So a homes layer carries its lamps, and when one arrives or goes the streamer
tables the base chunks round it again with them (`relight_bases`: their own lights kept since `build_lights`, the lamps of the
homes layers in the 3 x 3 chunks round each, a fresh light page, the old one freed once the frames drawing with it retire).
Past 220 m (no near layer) a lamp's glass glows but lights nothing; there it is a few pixels.

**A lamp by every door.** About a fifth of the doors found no room for the lamp drawn (a lantern beside a window wall, a
doorcase's pilasters): now a bulkhead beside or over the door is tried, then a downlight in the ceiling of a porch carved out of
the house (a recessed porch's, a five-foot way's, pilotis'). home_lab's "no room for a light by its door" fell from 0.22 a house
to 0.07; its `--coverage` prints each style's share of units with a lamp by the door and with any light.

**Costs** (GPU ms a frame, best of two 30 s runs at `city_test --home`'s views, HEAD 8ced620 against HM6a):

| View | HEAD | HM6a | Of which |
|---|---|---|---|
| night 010m | 3.90 | 4.50 | shadow rays +0.21, filter +0.17, city +0.13 |
| night 030m | 3.79 | 4.61 | shadow rays +0.30, filter +0.25, city +0.21 |
| night aerial | 9.09 | 9.48 | city +0.19, rays +0.09, filter +0.11 |
| noon aerial | 8.88 | 9.35 | city +0.24, rays +0.13, filter +0.09 |
| noon roofs | 6.09 | 6.96 | rays +0.40, filter +0.28 |
| noon 003m | 3.55 | 4.52 | rays +0.46, filter +0.41 |

Most of it is the houses in the lit set (their pixels' shadow slots and the filter, by day the sky trace), not the lamps:
without the lamps' shadows the night views were 0.1-0.2 ms cheaper. The light loops (city.frag `cityLights`, `shadow_trace`)
test a light's reach before `vendorLightOff`, as a house's reads the clock: that took 0.5 ms off the night aerial.

## Windows at night (HM6b)

The second of HM6's steps. Every sheet's night panels show nearly every window lit, a room behind the glass. Until now a lit
house window was a flat warm glow behind a blind, a share of 0.38 of the homes' hours.

**What it is not.** A box behind each pane with furniture drawn in it (the facades' interior mapping) reads cartoony beside the
office impostors, so the rooms here have nothing in them, and a window reads by what hangs behind its glass (the user, before
starting). Rooms you can see into, baked as the office floors are, wait for the interior-mapping rework (TODO "Interior mapping
rework").

**How many.** `houseWindowShare` (common.glsl): 0.6 of the homes' hours (`cityHours`), so the sheets' evening (0.6 from 18:00 to
21:00) falling to about a tenth by 03:00 (the user's call), a quarter more under the deck; by day few, past the deck's edge none.
The far shells' painted windows draw the same, and the proxies' (past 1.9 km) light the same share at about a near window's mean.

**What hangs behind the glass** (`houseDressing`, house.glsl), by the house's region (params z of the glass: house_surf.h `HWD_*`,
`home_window_dress`), each window drawing from its region's table by its key:

| Region | Dressings (share of windows) |
|---|---|
| North America | roller blinds 0.38 (a quarter blackout, light round their edges), Venetian blinds 0.32 (aluminium or timber, tilted open or shut, their ladders' cords), curtains 0.2, a sheer and drapes 0.04 |
| Britain | nets 0.56 (lace, full or a cafe net to the meeting rail on its rod, with drapes drawn back or parted), curtains 0.2, roller and Venetian blinds 0.09 each |
| Southern Europe; China, Korea; the Middle East | a sheer and drapes 0.44-0.57, curtains 0.22-0.3, blinds the rest |
| South-East Asia | louvred shutters 0.47 (two leaves, both shut or one, light through their louvres' slits), curtains 0.3 |
| South Asia, Sub-Saharan Africa, Latin America | curtains 0.46-0.61 in brighter colours, half of them printed (stripes, a large pattern), a sheer and drapes 0.2 |
| Japan | shoji 0.36 (paper on a kumiko lattice, one screen slid over the other in a third: two papers where they overlap), a sheer and drapes 0.36, frosted wired glass 0.12, roller blinds 0.1 |

Everywhere 0.06 bare. Curtains are shut, parted or drawn back; their weight (a thin cotton, a curtain, a lined one) sets how much
light comes through, their folds (tighter the further back they're drawn) how it varies, and where two shut curtains meet a thin
line of the room shows. Patterns fade to their mean where a pixel spans them.

**The room behind** (`houseRoom`): a box 2.6-4.2 m deep, 0.5-1.8 m wider than the pane each side, its floor 0.75-0.95 m under the
sill (a French window's at its foot), its ceiling 0.22-0.5 m over the head; painted walls (the bright regions' more colour) over a
dark skirting, a pale ceiling, a timber or carpet floor, its corners shaded. Its lamp is a pendant under the ceiling or a shaded
lamp low by a side wall (its light thrown up and down), warm bulbs mostly, cool white tubes and LEDs in nearly half of South and
East Asia's; it lights the box and the backs of the curtains, blinds and paper with a soft fall-off, so a curtain is brightest
nearest the lamp. In about one lit room in six of an evening a television's light flickers on them, changing with its cuts.

**By day** the dressing is faintly there in the light through the glass (`DRESS_DAY`, 0.22 of the wall's), the room dark behind
it; under the deck some lamps are on all day. A bay's lights are one room (house.glsl's shared key, as an insertion's ribbon
window), so they are lit and dressed together. A door's lights, fanlights and sidelights show the hall's light (`houseHall`). The kit's frosted panes and lattice paper
(HM5b1a's) are lit by the windows' share now, not the outside lights' rule, and dimmer, the lamp falling off across them.

**The shops** (HM5e1's shop fronts under the shophouses, the RCC houses and the rest): their hours are now their unit's
(`home_shop_hours`: a day's trading 0.34, the long day 0.28, mornings, evenings, late, a few never shut, one in ten empty with its
shutter never up), as a vendor's hours code in the opening's aux (`HOUSE_AUX_HOURS`), so the shader's shutter and the light the
streamer tables agree (`vendorOpen`). Each open shop's light is a tube under its head 0.3 m out (`city_shop_light`), 5000 or
3000 K as its shelves are lit, lighting the five-foot way, its columns and the pavement. The vendors' clock holds a code's state
while one of its vendors is in view; shops are not counted as in view, so a shop can open or shut in front of the camera.

**Costs** (GPU ms a frame, `--shot`'s 64-frame average, HEAD feda37b against HM6b):

| View | HEAD | HM6b | Of which |
|---|---|---|---|
| night 010m | 4.20 | 4.21 | city +0.02 |
| night 030m | 4.27 | 4.31 | city +0.03 |
| night aerial | 8.92 | 9.09 | city +0.17 |
| noon 003m | 4.18 | 4.20 | city +0.02 |
| noon roofs | 6.38 | 6.50 | city +0.14 |
| noon aerial | 8.76 | 8.93 | city +0.16 |
| night 010m, shophouse | 4.33 | 4.73 | city +0.18, shadow rays +0.15, kit +0.07 (the shops' lights) |
| night 010m, Victorian | 4.14 | 4.16 | city +0.03 |

The rooms cost little where houses fill the view; from the air (every far wall's painted windows through the same shading)
+0.17 ms. The shops' lights cost the most, on a shophouse street: +0.4 ms, about one vendor's batten each. (Measured before
the last shading tweaks to roller blinds and frosted panes, which add no work.)

## The houses' own (HM6c1)

The third of HM6's steps, the first half of the lived-in kit (HM6c2 has the street's: bins, poles and overhead lines). The
sheets hang split air-con condensers on the shophouse's every panel, the RCC's and the self-built's, a Victorian side wall;
dishes on walls and chimneys; roller shutters over the ground storeys of the RCC, the self-built and the shophouse; and every
door in a street has its number.

**Condensers** (`aircons`, home_retrofit.c). The street's `aircon.glb` (0.80 x 0.53 x 0.24 m), not a second model: the kit
places `PMK_R_AIRCON`, which is the GLB itself where the models are loaded (`m_r_aircon`: the game's kit library and
city_test; instanced like the rest of the kit, shaded as the props layer's, `PMAT_HAIRCON`; baked into every chunk's
triangles before, it overflowed the estates' chunks: snag 2026-12-15), else a plain box of its size with a grille (the
labs and the tools), on the kit's brackets (`PMK_R_AC_BRACKET`) or a
concrete pad (`PMK_R_AC_PAD`). Each one has its line set from its end into the wall: ivory trunking (`PMK_R_DUCT`) or bare
lagged copper (`PMK_R_LINESET`). By region, a house's count at middling affluence (more with affluence, 0.6 of it run-down, at
most four):

| Region | A house | Street front first | On | Trunking |
|---|---|---|---|---|
| North America | 0.6 | never | a pad by a side or rear wall | none |
| Britain | 0.06 | never | brackets, side or back | 0.3 |
| Southern Europe | 0.6 | 0.5 | brackets | 0.6 |
| East Asia | 1.5 | 0.4 | brackets (Japan: a pad on the ground 0.4) | 0.9 |
| South-East Asia | 2.5 | 0.6 | brackets | 0.2 |
| South Asia | 1.5 | 0.5 | brackets | 0.1 |
| Middle East and North Africa | 2.5 | 0.5 | brackets | 0.2 |
| Sub-Saharan Africa | 0.3 | 0.2 | brackets | 0.1 |
| Latin America | 0.4 | 0.4 | brackets | 0.1 |

Each hangs on an upper storey (none on the ground at the street), low under a window, then higher beside it, then over the
window heads (0.22 to 2.45 m over its floor); a house that hangs them on its street front puts its first two there and the rest
round the back and sides. The shophouse gets about one in five on its front, the RCC one in three.

**Dishes** (`dishes`). An offset dish (0.45, 0.6 or 0.8 m; Japan's 0.45 BS dishes) with its LNB arm, on a stand on a flat roof,
lashed to a stack, or on a bracket high under the eaves. **Every dish in a city points one way**: at a geostationary satellite
within 30 degrees of the city's longitude (its seed's choice), azimuth and elevation from the city's latitude and longitude
(`HGraph.lat`, `.lon`, set by `city_home_row`); a wall faces within about 100 degrees of it or the dish goes elsewhere (none
where the satellite is under 5 degrees up). Shares a house: Middle East 0.7, South Asia 0.4, Britain 0.35 (more where poorer),
Latin America and Africa 0.35, Southern Europe 0.3, East and South-East Asia 0.15, North America 0.12.

**Numbers** (`house_number`; `home_unit_number`, `home_number_kind`, home_shell.c). Every door has its plate, beside it at about
eye height (the side away from its lamp first) or over its head and fanlight. The number is real: along the street (`HGraph.road`
seeds where it starts), every 3.5 m a step, odd on one side and even on the other. The plate is a kit module (`PMK_R_NUMBER`)
whose instance seed carries the number and its kind (house_surf.h `HOUSE_NUM_*`); the shader draws it (`houseNumber`,
house.glsl): digits as strokes, no font. Kinds by region: Britain glazed ceramic (white or black, a border) or a brass-on-wood
plaque; North America the plaque or ceramic; Southern Europe a painted tile (white, blue numerals, double border) or blue enamel;
China and Korea enamel; South-East Asia painted (green, red or black, flaking to rust) or enamel; the Middle East painted or tile;
Latin America tile or painted; Japan a timber name board, the family's name brushed down it. Numbers are on 0.8-1.0 of the units
of most styles; the mid-century's window walls leave room on about half.

Hanging things under a five-foot way or a loggia: the arcade is carved out of the body (a negative solid), and the wall test
counted its air as the body's, so nothing hung on an arcade's back wall. A carve of a room's size (`solid_at`: 1.8 m high and
0.8 m each way at least; a window's or a door's is the wall's depth) is air now, and the shophouse's meters and numbers are under
its five-foot way. A door's own test now stops at its head (`near_by_height`), so a plate can go over a door; before, a front
door blocked its whole wall's height, so the over-door spot never worked in any style.

**Roller shutters.** Garages in South and South-East Asia, Latin America, the Middle East and Africa are shop shutters, always
down (`add_garage_door`). The RCC's and the self-built's ground fronts carry more shuttered openings (shop share 0.3 to 0.55
and 0.4 to 0.5), a third of them lock-ups (`HOUSE_SHOP_VACANT`: the shutter down at all hours, no light).

**Not here.** Drip stains under the condensers wait for HM6d's wear (it owns the stains' runs). The condenser GLB overlaps a few
of its own faces (city_test `--zfight` finds 42 pairs on one); the props layer's condensers have the same.

**Costs** (GPU ms a frame, `--shot`'s 64-frame average, HEAD 24daf95 against HM6c1):

| View | HEAD | HM6c1 | Of which |
|---|---|---|---|
| noon 003m | 4.21 | 4.24 |  |
| noon 010m | 4.55 | 4.58 | prepass +0.03 |
| noon 030m | 4.63 | 4.67 | prepass +0.03 |
| noon roofs | 6.52 | 6.61 | city +0.05, prepass +0.03 |
| noon aerial | 8.98 | 9.02 | city +0.04, prepass +0.03, terrain +0.02 |
| noon 010m, shophouse | 4.77 | 5.09 | city +0.15, prepass +0.14 |
| noon roofs, shophouse | 6.53 | 7.03 | city +0.34, prepass +0.15, shadow rays +0.02 |
| noon 010m, rcc | 4.74 | 4.93 | city +0.09, prepass +0.09 |
| noon roofs, rcc | 7.11 | 7.45 | city +0.23, prepass +0.09 |
| noon 010m, courtyard | 3.89 | 4.14 | city +0.12, prepass +0.12 |
| noon roofs, courtyard | 6.43 | 7.07 | city +0.45, prepass +0.13, proxies +0.03 |

Where few houses hang condensers (Los Angeles: pads on 0.6 of them, out of sight at the back) the step costs 0.03-0.09 ms. On
the streets that hang two or three a house it is +0.25 to +0.64 ms, nearly all the condensers' triangles: the GLB's 722 go into
the near layer at full detail at any distance (the kit's modules have levels and fade; the props layer's few condensers never
needed them). The other pieces are kit and cost little. A cheaper far condenser is filed in TODO (the houses' leftovers).

## The street's (HM6c2)

The second half of HM6c's lived-in kit: what stands in the street. The sheets show concrete poles at the kerb with crossarms,
cans and a fan of drops to the houses (RCC panels 1 and 6; Japan's every panel, the poles round, a hazard sleeve at the foot)
and Britain's lines roof to roof (Victorian sheet 2). No sheet shows a bin; those come from the regions' streets.

**Bins** (`bins`, home_retrofit.c, after the number). Four kit modules: `PMK_R_WHEELIE` (a 240 litre two-wheeled bin, scaled up
for North America's 96 gallon carts and down for Malaysia's 120 litre), `PMK_R_DUSTBIN` (a ribbed round bin and its lid; at 1.12
by 1.2 Africa's steel drum), `PMK_R_SACK` (a tied sack, lumpy, any way round) and `PMK_R_BASKET` (Brazil's lixeira, a steel mesh
basket on its post). One new material, `PMAT_HBIN` (house.glsl): fifteen colours, the body's in the instance part's low four
bits and the lid's in the high four, plastic grained and dirty low down, galvanised and painted drums rusting, sacks' film
creased and glossy. A unit's household puts out, by region:

| Region | Units with any (lab) | What |
|---|---|---|
| Britain | 0.87-0.90 | a general bin (black or grey), recycling (a blue lid), garden waste (brown or green) with affluence, now and then a fourth (maroon or purple lid); sacks at run-down houses. Tenements none (the back court's) |
| North America | 0.81-0.87 | two or three carts (trash; recycling's blue lid; green waste 0.2) |
| South-East Asia | link house 0.56, shophouse 0.46 | the green 120 litre bin outside the gate; the shophouse's by a pier at its unit's end |
| South Asia | 0.44 dustbin, 0.29 sacks | a plastic dustbin inside the gate (blue, green, grey, orange); sacks |
| Middle East | 0.3 dustbin, 0.47 sacks | sacks by the gate outside for the night's collection; a dustbin |
| Africa | 0.53 drum, 0.3 sacks | a steel drum, painted or galvanised, rusting; sacks |
| Latin America | 0.54 basket, 0.29 sacks | the basket on its post on the pavement by the gate; sacks |
| East Asia | Japan 0, China 0.3, Korea 0.13 | Japan takes its rubbish to the street's collection points; a dustbin |
| Southern Europe | 0.15-0.17 | a small dustbin (the communal containers are the street's) |

They line up beside the gate, inside the front boundary with their backs to it (Britain, South Asia, the yards that keep them),
or outside it on the pavement (the regions that put them out), then against the house's front either side of the door, then
down a side gap. Each stands only where nothing is: the house's solids, the boundary and its piers, the kit already set down,
the path, the drive, a gate's swing. homes.c `push_kit` sets each on the ground where it stands (the yard's or the pavement's,
not its unit's footing). The few with no room are counted as repairs (0.00-0.03 a house). The UK's modern style has no bins, as
it has no retrofit dressing at all.

**Poles** (`src/city/home_lines.c`, new). Where the user's call 2 put them: North America on creosoted timber
(`PMK_R_POLE_TIMBER`), Latin America on tapered concrete double tees (`PMK_R_POLE_SQUARE`), East, South-East and South Asia on
spun concrete (`PMK_R_POLE_ROUND`, Japan's with its hazard sleeve, `PMK_R_POLE_SLEEVE`). Southern Europe, the Middle East and
Africa have none (an open call); Britain has none but its eaves lines. Each suburban street (a `Road` with houses fronting it)
carries one line of poles down one side, the road's hash's, else the side with houses near. Stations every 40 m in North
America, 30 in East Asia and 34 elsewhere, jittered by 3, from a stream of the road alone. Each stands at the kerb, its axis
0.35 m in, and slides up to 6 m along it to keep off gates, paths and drives (the fronting rows' graphs), drop kerbs and side
streets (`city_lamp_site_ok`, the lamps' own test) and 2 m off a lamp. A station with no clear spot is dropped, and one with
no house fronting the road within 30 m stands nowhere. A pole is 10-11 m (North America 10.6-11.6). It carries:
- an arm at its top (`PMK_R_ARM_TIMBER` in North America, else `PMK_R_ARM_STEEL`), three pin insulators across the street,
- two secondary racks at 7.9 m (`PMK_R_RACK`, three spools each), one facing the houses on its side, one the road,
- a transformer about one pole in four (`PMK_R_TRANSFORMER`, its leads up to the primaries) in North America, Japan and Latin
  America, one in five elsewhere,
- the telecom cables' clamps on its road face from 6.0 m, 0.13 m apart.

One new material, `PMAT_HUTIL` (house.glsl): the timber dark with creosote at the foot weathering grey-brown up it, split in
checks; porcelain brown-glazed or grey; the transformer's grey-green paint weeping rust. The poles are kit in the houses' near
layer (levels, ray-traced shadows), drawn to the layer's edge (`kit_stands_in`). Past it, the base layer has a stand-in: a
tapered square shaft and its arm as a far house wall (concrete, or charred timber for the creosote), which gives way with the
far shells (`HOUSE_AUX_FAR`). The far layer counts its poles in `m->nhome`, so the near layer streams where they stand. Poles
collide (collision.c, as a lamp's column does). Bins do not.

**Lines.** Pole to pole, to the next live station within 60 m: three primaries on the arm (sag 1.3% of the span), the secondary
from the road rack's top spool (1.6%), then the telecom: one or two in North America and Japan, three to six in South and
South-East Asia, Latin America, China and Korea, slacker (2.2-5%), some fat. They are city cables (`emit_cable`, now public:
they sway in the wind). Every span keeps 4.8 m over the pavement, 5 m over a carriageway, and clear of the lamps: not through
a column, nor within 0.55 m of an arm's height over its reach. Any line that can't is eased (its sag halved, up to four times)
or left out. The secondary and the telecom hang on the pole's road face because the lamps stand 0.35 m behind the poles' axis:
a line on the back face ran 0.15 m from every column on its side, and the lamp test, rightly, took them all out.

**Drops.** Each unit fronting the street is served by the nearest live pole along it, within 0.6 of the spacing (no house is
served twice: the owner of a pole works out its neighbours too). The drop runs from the rack on the house's side of the street
to a hook on its main's front wall (`PMK_R_HOOK`). The hook goes at the corner nearer the pole first, then the other, then a
third and two thirds along the front: under the first eaves a drop reaches, at most 6.4 m, else under the roof's slab or eaves,
above the balconies and sunshades. Each line is checked against the lamps, the roads' clearance and every house near it: bodies,
bays, porches and wings (their overhang under the roof), insertions and balconies (its last 0.5 m to the wall excepted). Where
the cables tangle, half the houses get a second drop, the telephone's, from a telecom clamp. Served: Los Angeles about every
house, RCC about 0.94, the self-built about 0.63 (their insertions and balconies fill their fronts).

**Britain**: no poles. Telephone lines run eaves to eaves along a terrace in runs of two to four houses, hooked under the eaves
at each house's corner, a run breaking where a bay or porch stands in the way. From a run's first house, one in five crosses the
street to the row facing it, as the Victorian sheet's do. Tenements have none.

**Costs.** Generating the lines, the 3 x 3 chunks round the slice (`city_test --home`, which prints it): Los Angeles 1.8 ms a
chunk for the base layer's stand-ins and 4.3 ms for the near layer's lines, poles and drops, against that layer's 28.6 ms; RCC
4.4 and 11.4 against 120.6; Victorian 0.8 and 2.6 against 59.7. Each level plans its own area 130 m round the chunk and builds
the graphs of the rows within 100 m that a pole or a line comes near.

GPU (ms a frame, `--shot`'s 64-frame average, HEAD 9844b5c against HM6c2):

| View | HEAD | HM6c2 | Of which |
|---|---|---|---|
| noon 010m | 4.57 | 4.86 | shadow filter +0.13, shadow rays +0.06, city +0.05, prepass +0.02 |
| noon 030m | 4.66 | 4.88 | shadow rays +0.11, shadow filter +0.05, city +0.03, kit +0.02 |
| noon roofs | 6.61 | 6.89 | city +0.15, shadow rays +0.05, shadow filter +0.04, kit +0.03 |
| noon aerial | 9.03 | 9.16 | city +0.06, shadow rays +0.03 |
| noon pole | 4.78 | 5.10 | city +0.19, shadow rays +0.05, shadow filter +0.04, kit +0.03, clouds -0.02 |
| noon 010m, rcc | 4.93 | 5.20 | city +0.10, shadow rays +0.08, shadow filter +0.06, prepass +0.02, kit +0.02 |
| noon roofs, rcc | 7.44 | 7.74 | city +0.16, shadow rays +0.04, kit +0.04, prepass +0.02, shadow filter +0.02 |
| noon 010m, japan | 4.52 | 4.80 | shadow rays +0.10, shadow filter +0.09, city +0.06, kit +0.03 |
| noon roofs, japan | 6.98 | 7.23 | city +0.15, shadow rays +0.04, kit +0.03, shadow filter +0.02 |
| noon 010m, victorian | 4.49 | 4.58 | kit +0.04, shadow filter +0.03, shadow rays +0.02 |
| noon roofs, victorian | 6.56 | 6.63 | kit +0.03 |

The step costs 0.1 ms in Britain (bins and eaves lines) and 0.13-0.32 ms where poles stand: the cables are triangles in the
near layer (city), and the poles cast ray-traced shadows (shadow rays and their filter), most where a pole's lines cross the
view close by. Each figure is the better of two runs.

**Not here.** Japan's street lamps on the poles (its sheets show the lamp's arm on the pole): the lamps are the city's, placed
before the poles; moving them onto the poles is a lamps change. Bins have no collision. A house served from a pole across a
junction gets nothing (spans stop at the road's ends).

## The walls' and the paint's wear (HM6d1)

The first half of HM6d (HM6d2 has the roofs, the mismatched replacements and the condensers' drips). Until now a wall's grime
was a spread drawn from its unit's seed; now it follows the unit's upkeep (`home_upkeep`: kept, tired, run-down, the spread
in "Upkeep" above), and houses gain what reads at 3-30 m on the sheets and in the setting's rain and soot: dirt washed down
from every sill, a splash band at the foot, paint gone chalky and flaking, tags within a passer-by's reach.

**The bits.** A house vertex's params y is its surface in the low four bits and, over them, its unit's upkeep, whether it looks
at the street, and whether it is a stain face (house_surf.h `HOUSE_SURF_*`). Everything that read the surface masks it
(house.glsl, mesh_lobby.c's casting test). The kit carries its unit's upkeep + 1 in its instance's grime byte (homes.c
`push_kit`; kit.vert passes it on), so the kit's trim, doors and shutters wear as their walls do.

**Grime by upkeep** (house.glsl `shadeHouse`), kept / tired / run-down:

| | Kept | Tired | Run-down |
|---|---|---|---|
| The rain's runs down the wall | 0.45-0.7 | 0.75-1.0 | 1.05-1.3 |
| Splash band at the foot | 0.35 m | 0.6 m | 0.9 m, green-black where it stays wet |
| Blotches (stained render) | light | more | most |
| Paint faded chalky (render, siding, trim, doors) | none | 0.12 | 0.25 |
| Sill streaks | 0.6 m, light | 1.1 m | 1.7 m, dark |
| Flaking paint | none | a few flakes, low first | clusters, never the whole face |

Kept houses stay weathered (the setting's rain and soot over the references' clean photos): they lose the dirtiest
draws of the old spread, not the dirt.

**Sill streaks** (`sill_stains`, home_shell.c). The streaks come from each window's sill, which the wall's shader can't see. So the near
shell emits them as faces: under each window (its record, `HsWin`) a stain of three linear pieces, the sill's width and a
0.25 m wedge each side, its weight 1 at the sill falling to 0 at its foot and the wedges' tips. Each piece is clipped to every
wall piece in the window's plane, so a stain lies on wall alone (never over the opening below it, past a corner or onto a bay's
side), pushed 8 mm out, and shaded as the wall it lies on (same seed, uv, finish, colour and aux, so it matches at its edges)
with the streaks over it: a wash fading down and columns of runs, each stopping at its own length. The weight rides in the
normal's w (per vertex, exact, since it is linear in each piece). Stain faces are left out of the ray-traced set (8 mm off
their wall, they would shadow it). Tags keep clear of them. About five faces a
window (a Victorian terrace of 63 windows: 352).

**Flaking paint** (`housePaintFlake`): trim, fascias, soffits, porch posts and pediments, doors and garage doors (the shell's),
the kit's trim (through the shell's shading) and its doors and shutters. Small flakes clustered where the paint has given up,
more on the bottom rails and sills, breaking first to an older, paler coat and deeper to grey weathered timber, the paint's
lip shading the break.

**Graffiti** (`wall_tags`, home_shell.c; the city's pieces). Nobody sprays a tag a pier's corner cuts off (the user, at the
board), so tags are placed whole by the shell, which knows the walls, not by the shader, which doesn't. Along each
street-facing wall (its whole face before it is cut), a spot every 2.6 m, tried at sizes from its hash's (0.9-1.9 m) down
to 0.6 m and moved within its spot until one fits: inside the face, 0.25-2.6 m over the unit's garden, over no opening, behind
nothing (a pier, a bay, a porch, a step: a point just in front of it in no other solid), clear of the sills' streaks. A spot
that fits is a face of its own, the wall's shading 12 mm proud as a stain face's, marked STAIN | STREET; its square's corner
rides in the vertex's base (city.vert hands it on and finds the base again from uv) and its size in the normal's w. The
shader paints one piece inside the square, turned a little and sized to stay in it, mirrored rows read the right way round,
by the district's level (`graffitiLevel`) times 0.2 kept, 0.6 tired, 1 run-down, and never on a kept house where the district's
level is under 0.35 (the same draw the shell kept the spot by, so a spot the upkeep could never paint has no face). Shops'
roller shutters take one piece a shutter, inside it.

**Costs** (GPU ms a frame, `--shot`'s 64-frame average, the better of two runs; HEAD's figures are HM6c2's own runs of
the same views, the code at HEAD):

| View | HEAD | HM6d1 | Of which |
|---|---|---|---|
| noon 010m | 4.86 | 5.29 | city +0.18, shadow rays +0.07, clouds +0.04, proxies +0.04, shadow filter +0.04, prepass +0.03 |
| noon 030m | 4.88 | 5.09 | city +0.13, shadow rays +0.03, shadow filter +0.03 |
| noon roofs | 6.89 | 7.23 | city +0.24, clouds +0.03 |
| noon aerial | 9.16 | 9.79 | city +0.34, shadow filter +0.13, shadow rays +0.12 |
| noon pole | 5.10 | 5.34 | city +0.14, clouds +0.03, prepass +0.03 |
| noon 010m, victorian | 4.58 | 4.70 | city +0.09, prepass +0.02 |
| noon roofs, victorian | 6.63 | 6.80 | city +0.15 |
| noon 010m, rcc | 5.20 | 5.41 | city +0.10, shadow rays +0.03 |
| noon roofs, rcc | 7.74 | 8.11 | city +0.26, shadow rays +0.04, prepass +0.03, clouds +0.03 |
| noon 010m, japan | 4.80 | 4.88 | city +0.07 |
| noon roofs, japan | 7.23 | 7.93 | city +0.37, shadow rays +0.14, shadow filter +0.09, proxies +0.04, prepass +0.02, clouds +0.02 |

The step costs 0.07-0.37 ms, nearly all in the city pass: the house shader's extra noise (splash, flakes) and graffiti
bands over every street wall pixel, and the stain faces drawn over their walls (about five a window). The shadow passes'
moves (aerial, Japan's roofs) are between sessions, not this step's: stain faces are out of the ray-traced set.

**Not here** (HM6d2): patched roofs, tarps, rusted-through sheet roofs; mismatched replacements window by window; drips under
the condensers (they can use the stain faces). The far shell (past 220 m) has the near grime's mean only, no streaks.

## Roofs and replacements (HM6d2)

The second half of HM6d: the roofs' wear, single windows replaced, the condensers' drips. The rule from HM6d1's board holds:
nothing is cut by an edge it would not be cut by in life. A patch is whole tiles on the covering's own grid, a tarp lies
whole on one slope, a drip lies on wall alone and stops where the water would.

**The tiles' grid** (tools/roof_courses.py). A patch has to end on the tiles' joints, which only the covering's image knows.
The tool measures each tiled set's height map (the normal map's alpha): its courses down the image from the period of the
drops where a course laps the one below, their phase, and each course's joints from the peaks of the height's slope across
it (a shingle's slot or a pantile's roll, two edges close together, counted as one joint). It writes them into the
material's file as `"courses": { "rows", "top", "joints" }` (the renderer passes over the key; `--check DIR` draws them over
the albedo for a look). The houses' generator reads them at start-up (`home_roof_grids_load`, src/gen/home_roof_wear.c):

| Covering (its set) | Courses an image | Joints a course |
|---|---|---|
| Clay pantiles (house_clay) | 11 | 19 |
| Slate (house_slate) | 16 | 8-9 |
| Concrete tiles (house_concrete_tile) | 8 | 16 |
| Shingles (house_shingle) | 13 | 11 |
| Barrel and glazed (roof_tiles; glazed at its 0.85 scale) | 13 | 13 |

A covering whose grid is missing goes unpatched.

**Patches** (`hs_roof_wear`, after the retrofit, last in the dresser). On each pitched slope of a unit's house bodies, in
the slope's own (u, v), the shader's: a run of 3-8 courses, each course's ends snapped to its joints and ragged as a repair
is, tested at every corner: under the covering in this unit's own slab, nothing over it (a dormer, a stack, the ridge, a
hip or a valley), clear of the kit's occupancy. The shell emits a patch as faces of its own, 6 mm proud and marked STAIN,
uv the covering's, so the tiles line up with the ones round them. The shader shades newer tiles from the covering's own
colour as it came from the yard: none of the set's lichen and grime (its relief's occlusion kept), unfaded. A repair is
matched or from another batch, the palette's next colour (kept 0.4, tired 0.65, run-down 0.8 of units' repairs): what
shows from the street is mostly the mismatch, since the sky's reflection runs on across a matched patch. Old concrete,
shingles and glaze fade paler, so new ones are darker; old clay darkens with lichen, so new clay is brighter; new slate is
darker, bluer and glossier. A slipped tile is one tile's face, weight 0.5: the felt and the roof space's dark through the
gap. home_lab counts them (0.13-0.18 patches and 0.14-0.16 slipped tiles a unit over every style and upkeep) and fails if
one finds no slope to lie on.

| | Kept | Tired | Run-down |
|---|---|---|---|
| Patches of newer tiles | 0.08 | 0.4 + 0.15 | 0.85 + 0.5 + 0.2 |
| Slipped tiles | none | a quarter of units, one | 0.8 of units, 1-4 |
| Tarp (times the region's and 0.7 + 0.6 poverty) | none | 0.04 | 0.35 |
| Sheet roof weighed down (South Asia, Africa, Latin America, South-East Asia) | 0.05 | 0.25 | 0.6 |

**Tarps** (kit `r_tarp`, PMAT_HTARP; pmodel_retrofit.c). A sheet 1.8-3.6 m across and 1.5-3.2 m down the slope, smaller on
later tries, its top edge 0.3 m under the ridge (lower now and then: a leak's own patch), thrown over rather than laid
square (turned up to 5 degrees in the slope), whole on one slope (the patches' tests over its turned box), pressed into
its weights with folds, a belly and a hem. Its four corners are always held, its two middle weights now and then: tyres
(South Asia, Africa, Latin America), Japan's sandbags, blocks elsewhere. Regions: South Asia 1.3; Japan, South-East Asia,
Latin America, Africa 1.0; the Middle East, East Asia 0.6; southern Europe 0.4; North America 0.3; Britain and the rest
0.25. Its colour from the instance's seed: blue mostly, navy, green, silver, orange-brown, black; bleached by the sun the
longer it has been up (by the unit's upkeep), its weave fine and fading out with distance. The sheet casts no ray-traced
shadow (its BLAS, the coarser level, would shadow the drawn sheet's folds); its weights do. A unit over its kit budget (the
lean pass) keeps its patches and drops the tarp and the weights.

**Sheet roofs** (house.glsl, `HRM_METAL`). Sheet by sheet: a metre across on the set's own repeat, a lap every 2.4 m up the
slope, each sheet its own age (its rust and grime shifted along its ribs so the ribs stay in line). Kept: painted, a newer
sheet among them. Tired: rust bleeding from the laps and the oldest sheets. Run-down: on CorrugatedSteel007B's set
(`house_sheet_rust`), its paint the roof's colour where it holds, most sheets rusty, a few holes rusted through on the
oldest, a newer galvanised sheet now and then. Where the rust is comes from the set's own albedo (its red over its blue)
moved by a slow field, so it spreads in zones, not pixel by pixel; its colour is a rust palette lit by the set (the set's
darkest rust would read as holes). Far off, the shell's mean is rustier the worse the upkeep.

**Flat roofs** (house.glsl, `HF_FLAT`). Patched in cells of 2.6 m (kept 0.06 of cells, now and then; tired 0.22; run-down
0.45): a felt roof's newer black felt with its lapped seam, a slab's bitumen paint or a pale screed. Ponding where the deck
sags (tired, run-down): a silt ring at its shore, darker and greener inside, standing water in the rain.

**Windows replaced one at a time** (`home_char_frame_at`, home_character.c). A unit not replaced whole has single windows
replaced, the back first (front 0.7, back 1.3 times the style's rate, by upkeep 1, 1.4, 1.8, at most 0.45): a white uPVC
frame among timber sashes, Georgian bars or casements, never where the region's own frames rule or in Japan's grids. Each
window's draw is keyed by its place (`home_window_key`; a bay's by its storey, `home_bay_key`), so the shell's glazing and
the kit's frame agree. Doors were already the owner's, one each.

**Drips** (`sill_stains`, home_shell.c). Each bracketed condenser records its drain (`HsDrip`, home_retrofit.c `ac_at`),
at the end away from its lines. The wall under it takes a stain face 0.16 m wide with a 0.14 m wedge each side, its weight
negative: 1.0 m kept, 1.8 tired, 2.8 run-down (times 0.75-1.25), to just over the ground; the shader paints a dark wet
wash and fine runs, green where it stays wet, rust at its head (`houseDrip`), a little glossy. Water stops where it would:
a sill's streak ends on a condenser under it (the unit catches it), a drip on the head of a window or a condenser below.
Where one would still overlap a streak or another drip (two stain faces on one plane) the drip goes. Tags keep clear.

**Costs** (GPU ms a frame, `--shot`'s 64-frame average, the better of two runs; HEAD's figures are HM6d1's own runs of
the same views):

| View | HEAD | HM6d2 | Of which |
|---|---|---|---|
| noon 010m | 5.17 | 5.30 | city +0.04, clouds +0.02, grass +0.02 |
| noon 030m | 4.95 | 5.36 | city +0.15, shadow rays +0.09, clouds +0.06, proxies +0.03 |
| noon roofs | 7.03 | 7.58 | city +0.36, shadow rays +0.08, shadow filter +0.05, clouds +0.03, proxies +0.02 |
| noon aerial | 9.27 | 9.91 | city +0.38, shadow filter +0.13, shadow rays +0.08, proxies +0.02 |
| noon pole | 5.17 | 5.58 | city +0.18, clouds +0.07, proxies +0.06, shadow rays +0.06 |
| noon 010m, victorian | 4.68 | 5.04 | city +0.09, shadow filter +0.06, clouds +0.06, shadow rays +0.05, proxies +0.04 |
| noon roofs, victorian | 6.78 | 7.32 | city +0.23, shadow rays +0.14, shadow filter +0.11, proxies +0.02, clouds +0.02 |
| noon 010m, rcc | 5.55 | 5.70 | clouds +0.03, kit +0.03, shadow filter +0.02, prepass +0.02 |
| noon roofs, rcc | 8.09 | 8.49 | city +0.20, shadow rays +0.13, shadow filter +0.06 |
| noon 010m, japan | 4.95 | 5.29 | city +0.10, shadow filter +0.05, clouds +0.05, proxies +0.04, shadow rays +0.04, prepass +0.02, sky +0.02 |
| noon roofs, japan | 7.56 | 8.00 | city +0.25, shadow rays +0.11, shadow filter +0.05 |

The step costs 0.13-0.64 ms, most in the city pass (+0.04 to +0.38: the roof branch's patch, rust and flat-roof work over every roof pixel, the stain faces drawn over their walls and slopes); the shadow passes' +0.05 to +0.14 are the tarps' weights in the ray-traced set and the drift between sessions HM6d1 saw.

**Not here**: the deck's own sheds and the yards' (HM7b); moss in the gutters. The far shell has the roof's mean only (no
patches, tarps beyond the kit's distance).

## Yards, paths and drives (HM7a)

The ground of every plot, laid to the concept sheets' fronts and, for what they leave out (backs, side passages, swept
earth), a short board of Wikimedia Commons photographs (docs/reference/residential/yard_*.jpg, credited in its
CREDITS.md). Until now the plots were the block's green lot.

**The finishes** (`home_yards`, src/gen/home_yard.c; `HSite.fin`). After the houses, the bounds and the insertions, from
the row's own stream (seed and "yard"), so no house changes. Each unit's front and back yard take a finish from their HM2b
surface: `HY_GRAVEL` gravel, `HY_SOIL` swept earth, `HY_PAVED` and `HY_PLANTED` the region's paving; the path the yard's
paving where the region lays them alike, else its own; the drive its own; a passage beside the house (front yard to back,
`HE_PASSAGE`) the side's paving or the back's earth or gravel. By region:

| Region | Fronts | Paths | Drives | Backs and passages |
|---|---|---|---|---|
| North America | concrete, flagstones; lawn (below) | concrete, flagstones, brick pavers | concrete | concrete patios, flagstones, gravel, brick |
| Britain | concrete flags, grey block | flags | grey block, red brick pavers, concrete | flags, concrete; tarmac passages |
| Southern Europe | terracotta, flagstones, concrete | as the front | block, concrete | terracotta, concrete |
| East Asia | concrete (China: grey block and flags) | as the front | concrete | concrete |
| South-East Asia | concrete, terracotta tiles | as the front | concrete (the car porch) | concrete |
| South Asia | concrete, terracotta tiles | as the front | concrete | concrete, swept earth the poorer the street |
| The Middle East | flagstones, terracotta, concrete | as the front | concrete | concrete, terracotta |
| Africa, Latin America | concrete | concrete | concrete | concrete, swept earth (Africa's more), the poorer the more |

**Lawns** only in front of the builder's colonial and the mid-century, where the street is well off (affluence 0.65 and a
front 2 m deep: 0.97 of such units), as their sheets show; nowhere else (the no-lawn rule). A lawn is the parks' grass,
mown, its blades grown as the parks' are. **Beds** (`HE_BORDER`, soil, or mulch in North America above affluence 0.45):
along a planted front inside its boundary (not where HM5e3's raised bed stands), at the house's foundation off the wall by
a drip strip (every lawn, half the planted fronts), along a planted back's fence; each run 0.8 m at least, kept 0.15 m
off the paths, drives, porches, bays, stairs and inserts; a concrete edging stands 6 cm proud round each. Their plants
come with the greenery. **Drains** (`HE_DRAIN`) across a drive's mouth inside its gate: every South-East Asian car porch
(the link house's sheet), half of Britain's and East Asia's drives, a quarter of North America's, a third elsewhere.

home_lab surveys each style's finishes, lawns among the well-off, beds and drains a unit, and fails where a bed or drain
lies under the house, a style without the lawn rule gets one, a lawn style's well-off units mostly lack one, or the link
houses' drives mostly lack their drains.

**Drawing** (src/city/yards.c). Each row's plots are cut out of the block's lot (`city_yard_cut`, emit_lot's
`shards_minus`, as the vendors' spaces are), so nothing is laid twice on one draped grid. Each unit's plot is divided on
its sites' and grounded volumes' lines, each piece taking the first of a drain, a bed, a path, a drive, the house over it,
the front, the back or the passage; pieces of one site in a row join. A piece is `MAT_LOT` of the yards' kind (params y
2, or 3 where the row runs against its grain), its finish and marks in params w, its wear in z, its uv metres from its
site's corner, the site's size in aux: so the joints and edges fall where the site's are.

**Shading** (`shadeYard`, shaders/city/ground.glsl). Eight ambientCG sets packed at 1K with their height in the normal's
alpha (relief_pack), parallax-mapped and self-shadowed (assets/materials/yard_*.json): Concrete014 (poured concrete, with
the shader's saw-cut joints every ~3 m in whole bays), PavingStones112 (flags), 109 (grey block), 114 (brick), 149
(flagstones), 137 (terracotta), Gravel022, Ground067 (swept earth, with brush marks); tarmac, soil and mulch from the
city's own sets. Over them: grit and moss in the joints and along the margins by wear, soot, and the site's marks, oil
blots, tyre tracks and a fall to the drain on a drive, a worn middle on a path; the drain a slotted steel grate, sunk.
The wet coat runs over every one (puddles in the joints and at the fall).

**Crossovers** (`city_block_crossovers`, src/city/drops.c). Each drive's mouth on the lot's edge lowers its kerb: a
drop kerb flagged `vehicle`, the drive's width and 0.4 m each side, the footway sloping down to it over the crossings'
run, between kerb-stone sides, with no tactile paving. Drives side by side share one; one is kept off the crossings'
drops and the other kerbs, and stops 0.45 m short of a street lamp in its way (the plan's lamps know nothing of the
houses). `city_chunk_block_drops` gives a block's drops with its crossovers to the street mesh, collision, the props and
the litter alike; the homes are gathered 12 m round a chunk (was 2 m) so a chunk sees the drives across its footway.

**Costs** (GPU ms a frame, `--shot`'s 64-frame average, the better of two runs; HEAD is HM6d2's build on the same views):

| View | HEAD | HM7a | Of which |
|---|---|---|---|
| noon 010m | 5.03 | 5.03 | city +0.10, grass -0.05, grass prepare -0.08 |
| noon 030m | 5.06 | 5.12 | city +0.11, grass prepare -0.06 |
| noon roofs | 7.23 | 7.61 | city +0.38 |
| noon 010m, midcentury | 4.10 | 4.11 | city +0.07, grass prepare -0.06 |
| noon 030m, midcentury | 4.59 | 4.59 | city +0.09, grass prepare -0.07 |
| noon roofs, midcentury | 7.57 | 8.02 | city +0.45 |
| noon 010m, victorian | 4.78 | 4.85 | city +0.07 |
| noon 030m, victorian | 5.35 | 5.41 | city +0.12 |
| noon roofs, victorian | 6.97 | 7.39 | city +0.39, shadow rays +0.04 |
| noon 010m, linkhouse | 5.11 | 5.23 | city +0.11, shadow rays +0.04 |
| noon 030m, linkhouse | 5.95 | 5.95 | city +0.08, shadow rays -0.04, grass prepare -0.07 |
| noon roofs, linkhouse | 7.95 | 8.60 | city +0.57 |

From the street the yards cost 0.07-0.12 ms in the city pass (less grass to grow, the lawns aside); over the roofs, where
they fill the frame, 0.38-0.57 ms, of which the relief is about 0.15 (`--relief off`): the rest is the yards' own
shading (joints, margins, moss, soot, marks) and their pieces, over ground that was the lot's cheaper asphalt and grass.

**Not here** (HM7b and after): the backland of deep blocks and the gaps between rows (still the lot's green), fences
and rear gates, sheds; the beds' and the lawns' plants (the greenery); a brick edging course along paths. A street lamp
standing in a drive's mouth keeps it (the drive gets no crossover where too little is left beside the lamp): the lamps
come from the plan alone, before the houses.

## Back lanes (HM7b1a)

HM2b's lanes are narrow streets the houses front; behind its rows a block's plots met back to back, 0.1 m apart, so a
rear gate had nowhere to open. The user's call at HM7b1's start (2026-12-08): back lanes between the backs where the
region has them, the plots keeping their depth.

**Where** (src/plan/plan.c `split_suburb`). A suburb leaf's blocks take a lane on its region's share, drawn once for the
leaf so its cuts are alike; the cut's spacing grows by the lane's width, and a lane's leaf is cut into more blocks the
sooner (its count rounded at half past a whole, not 0.65) so fewer stand too deep. About a fifth of a lane leaf's blocks
still stand too deep or too shallow (below), so the leaves' shares are set above the blocks' the user asked for: 0.65, 0.8, 1.0 and 0.38 give the
blocks' half, 0.6, 0.8 and a third (`city_test --home lanes`). `Block.back` is its width, `bax, baz` the axis across it
(the cut's: the block's depth). The harness's forced region (a style of another region, `plan_force_back_region`) sets
the cut's depth as well as the lanes, so a forced style's suburb is laid as in a city of its own.

| Region | Blocks with a lane | Width | Surface | Also |
|---|---|---|---|---|
| North America | 0.51 | 4-6 m | poured concrete with a centre channel (the inverted crown) 0.7, tarmac | |
| Britain | 0.62 | 2.5-3.5 m | granite setts 0.6 (PavingStones119, new: `yard_setts`), tarmac; a dished centre channel with gully grates | the lane's rows pre-war terraces (Victorian, Georgian, tenement); gated entries on a third |
| Southern Europe | 0.32 | 2.5-4 m | block pavers, concrete, tarmac | |
| East Asia | 0.31 | 2.5-4 m | tarmac, concrete | a grated drain along a side on half |
| South-East Asia | 0.78 | 3-5 m | concrete | a grated drain along a side (the shophouses' and link houses' back lanes) |
| South Asia | 0.34 | 2.5-4 m | concrete with a side drain; swept earth where poor | |
| The Middle East | 0.32 | 2.5-4 m | concrete, tarmac | |
| Africa | 0.32 | 3-4 m | swept earth; concrete where well off | |
| Latin America | 0.33 | 2.5-4 m | concrete; swept earth where poor | |

**The lane** (src/city/plots.c `city_block_lane`): a band of its width down the middle of the block's lot, square to the
axis, from lot edge to lot edge; dropped (the block back to back as before) where its sides would be shallower than the
region's least plot or deeper than its deepest (HM2b's tight plots; a deeper block keeps its backland for HM7b3's
lock-ups). Its outline is the lot within the band. A mouth is open where the
lot edge it meets is a street (not a river's bank or the city's edge). `city_block_plots` lays the band as used before
any strip: the long strips' plots run back to it (their depth the distance to it, less 5 cm) and the end strips leave its
mouths open between their plots. In Britain the long strips are terraces of the pre-war styles (`home_style_pick_in`).

**Drawing.** The lot is cut round it (`emit_lot`) and `build_yards` lays it as a yard piece in its own frame (uv along it
and across it, its length and width in aux), so `shadeYard` lays its set, moss and grit in the joints and margins by the
street's wear, and its channel (`YK_CHANNEL`): a shallow dish down the middle, darker and wet first, a concrete lane's cast
as a strip of its own, and cast-iron gully grates every 18 m. A side drain is a `YF_GRATE` strip 0.45 m wide. Each open
mouth lowers its kerb as a drive's crossover (`city_block_crossovers`), and the streets' lamps keep out of it
(`lamp_site_ok`). **Lamps**: the streets' own, down the lane every 30 m or so on alternate sides, 0.3 m in from its
side with the arm across it, none within 6 m of an end (`city_lane_lamps`, added to the chunk's lamps so they draw, light,
collide and keep the props off as the streets' do).

**Gated entries** (Britain, a third of its lanes, both mouths: the Salford photo, back_uk_2.jpg): 0.15 m in from the lot's
edge, two 100 mm steel posts with caps at the lane's sides and a pair of leaves between, each a frame of three flat rails
and stiles with 18 mm bars every 12 cm or so, spikes over the top rail, about 2 m, dark painted steel; shut, and a strip of
collision across the mouth (`city_lane_gates`). HM7b1c opens them.

`city_test --home lanes [RAYS]` forces each region over the home city's ring in turn and reports the share of suburb blocks
planned a lane and given one, widths, open mouths and gated ones, surfaces and drains; it fails a plot standing in a lane, a
plot across an open mouth, a gated lane outside Britain, or Britain's lane rows short of 0.9 pre-war terraces.
`city_test --home` prints the nearest lane's views (`home_lane_mouth`, `home_lane_down`, `home_lane_air`, `home_lane_gate`).

**Costs** (GPU ms a frame, `--shot`'s 64-frame average, the better of two runs; HEAD is HM7a's build on the same cameras):

| View | HEAD | HM7b1a | Of which |
|---|---|---|---|
| noon down, LA | 4.85 | 5.19 | city +0.14, clouds +0.11, shadow rays +0.07, shadow filter +0.04, grass -0.04 |
| noon air, LA | 7.60 | 8.04 | city +0.23, shadow filter +0.09, shadow rays +0.05 |
| noon mouth, victorian | 5.56 | 5.94 | city +0.16, shadow rays +0.09, shadow filter +0.09 |
| noon down, victorian | 5.14 | 5.44 | city +0.30, shadow rays +0.07, shadow filter -0.07, grass -0.07, clouds +0.06 |
| noon air, victorian | 9.74 | 10.25 | city +0.28, shadow rays +0.07, shadow filter +0.06, clouds +0.05, kit +0.05 |
| noon down, shophouse | 4.75 | 5.11 | city +0.25, clouds +0.14, grass -0.12, shadow rays +0.11, prepass +0.07, grass prepare -0.05, shadow filter -0.04 |
| noon air, shophouse | 9.95 | 10.86 | city +0.57, shadow rays +0.11, clouds +0.10, shadow filter +0.06, kit +0.05 |

The city pass pays 0.14-0.30 ms from the street and 0.23-0.57 over a lane from the air, where it and its yards fill the
frame (the channel, drains and gullies' shading, and the yards' pieces over what was the lot's grass). HEAD's cameras see
no lane, and for a forced style a different street too (the forced region now sets the cut's depth), so the forced views'
differences are the street's as much as the lane's; shadow and cloud moves of under 0.15 ms are between runs.

## Boundaries behind (HM7b1b)

HM5e3 walled the fronts; behind the house the yards stood open to the lanes HM7b1a laid and to each other. HM7b1b closes
them: every line behind the front (the side and party lines from the house back, the rear line) takes its style's
boundary, with a door or gate to the lane, a gate across the side passage, the steel plate spikes on the walls that face a
lane or a street, the compounds' fronts carried round, and China's gatehouse piers on a plinth. The user's calls
(2026-12-08): one milestone; spikes in every walled region, fewer in Britain and East Asia.

**The graph** (src/gen/home_back.c `home_back_lines`, the end of `home_bounds`; `home_back_gates` after the insertions;
`home_check_backs` in the rules). A table by style (`back_def`):

| Styles | Behind | Height | Door to the lane | Passage gate |
|---|---|---|---|---|
| Victorian, Georgian, tenement | brick yard walls, brick-on-edge or slab coping (0.6) | 1.7-2.0 m | ledged and braced, 0.95 | |
| Inter-war, post-war, modern | lap panels 0.55, close-board on concrete posts 0.3, on timber 0.15; gravel boards | 1.65-1.85 m | close-board, 0.8 | close-board, 0.7 |
| Craftsman, mid-century, builder's colonial, triple-decker | board fences; chain-link where poor (0.75 at affluence 0) | 1.75-1.85 m | board, 0.85 | board, 0.6 |
| Spanish | its stucco wall round the yard on half, else board | 1.7-2.0 m | ledged or board | board, 0.5 |
| Brownstone | brick yard walls on 0.4, else board | 1.7-2.0 m | ledged or board | |
| Southern Europe's villa, townhouse | the front's render (the villa) or the house's, higher behind | 1.8-2.4 m | steel sheet | |
| Japan | concrete block, pierced blocks or mesh on some | 1.2-1.6 m | mesh | |
| China, the hanok | the courtyard's grey brick under its tile cap, the front's height all round | the front's | plank leaves (the shell's) | |
| Korea's others, shophouse, link house, courtyard, colonial | rendered or brick walls, slab coping | 1.6-2.8 m | steel sheet or bars | |
| RCC, bungalow | the front's render carried round, the RCC's band on its share | 1.6-2.0 m | steel sheet | |
| The Middle East's villa | the front's high wall and its piers all round | the front's | pierced steel | |
| Block | bare grey block, razor wire on half | 1.8-2.2 m | steel sheet | |
| The compound (walled) | its front all round: height, band, piers, razor wire | the front's | steel sheet | |
| Self-built | block bare with starter bars (0.6 of the bare) or rendered; corrugated sheet on the poorest | 1.8-2.4 m | steel sheet | |

**The spikes**: the user's walltop_spikes.jpg. Steel kite plates 19-26 cm long (their feet in the bed), 14-19 cm wide and
widest about halfway up, 6 mm thick with ground bevels. They stand in two loose staggered rows, leaning and turned, in a
lumpy brown mortar mound 8-11 cm high. They keep one pitch however short the span (the user, 2026-12-08: a short span gets
two or three plates, not a run squeezed in): 2/13 m a row (`HR_SPIKE_PITCH`). A span between piers (`home_bound_runs`) takes
the nearest whole number of plates a row, as many 13-plate runs (2 m, `PMK_R_SPIKES`, 1,150 / 380 / 60 triangles) as fit,
then the rest in runs of 8, 4, 2 and 1 (`PMK_R_SPIKES_8` to `_1`, 700 to 100 triangles near), all stretched alike to the
span, by half a pitch at most. Runs alternate end for end; the rows' lattice is the same either way round, so they meet at
the pitch. They go on walls 1.5 m or more with no crown, no tile coping and no
top but a band, on the front and on rear lines whose back is a lane or open ground. A row's chance is its region's (South
Asia, Africa, Latin America 0.6; South-East Asia 0.5; the Middle East 0.4; Southern Europe 0.35; Britain, East Asia 0.12;
North America 0.1) times 1.2 less its affluence, and none on a row above level 1. The plates are bare grey steel with rust
in spots (the user, 2026-12-08: ambientCG's Metal024, not rusted through; `kit_spike_steel`, 2 m a tile so a plate shows a
tenth of it), their sheen from its roughness: the steel bright, the rust dull (`PMAT_HSPIKE`, piece 0). Near, each face
has the photo's flat frame 8 mm wide round its edge, a 5 mm bevel 1.5 mm down from it, and a recess with fine grooves
running up it about 4.5 mm apart (the user, 2026-12-08). These are faked, with no texture: the face is a fan of four
triangles from the kite's incentre (its corners' bisectors), each carrying in its uv the distance in from its own edge,
which is the nearest (piece 2). The shader bumps the normal by that height's slope, with the world directions from the
screen derivatives. The grooves fade out where they would go under a pixel. There is occlusion at the bevel's foot and in
the troughs, and the frame is worn brighter. That adds 4 triangles a plate near (the 2 m run 1,104 of 1,150). The mortar (piece 1) is brown and gritty, and when wet it darkens with a
broad sheen, not a mirror.

**One line, one boundary**. Of two rows back to back, the one plots.c marks draws the line between them (`HomePlot.back`:
`HPB_LANE`, `HPB_SHARED`, `HPB_OTHER`, `HPB_OPEN`). An `HPB_OTHER` plot whose back is not covered by a shared plot's
(sampled every 0.5 m, within 0.6 m) becomes `HPB_OPEN` and draws its own. A row hard against the one before it on its street
(`nb`, both rows retrofit styles) leaves the side line they share to that row, which draws it from its own house back to the
other's front (`nbFront`). The copings of back-to-back side walls lose their overhang on that side. A side or party wall
running into a rear wall stops at its inner face. A pier at a line's end that runs on into another wall straddles the joint.

**Doors and gates** (`HBGate`). The lane yards' doors split the rear line round them, a lintel and cap over the door where the
wall stands 0.15 m over it. The passage gates go across the gap between the house and the side line, at the house's front.
All are shut, with collision across them (`city/homes.c`). HM7b1c opens them. Britain's ledged and braced doors are fence
timber painted on two in three, in the lanes' muted colours (dark green, oxblood, black, slate blue, chocolate, grey, faded
teal, cream), fading and flaking by upkeep, else the row's stain. A door in a wall closes against its stops: its edges
1 cm into the wall's ends and the lintel on its top, so no light shows round it.

**The fences** (`hs_backs`, the dressing). Posts are shared at the corners. Bays run between them, with gravel boards under
the panels. By upkeep a bay leans, a panel is newer, one has a gap or a sheet patch. Timber is stained from an eight-stain
palette by the row's region, silvering with age, with algae at its foot. Chain-link is a cut material (discarded in the
prepass, drawn last). The back boundaries' instances are counted apart from the house's 230-instance budget
(`HDressStats.backs`, 15 a house in home_lab).

**The shell** (`add_bounds`). The walls behind are in their own finish and coping. Far off, the walls behind are drawn only
where the front's wall (1.8 m or more) hides the garden too (the compounds', China's, the Middle East's villa's), and
fences never are. China's gatehouse piers stand on stone plinths 0.45 m high and 5 cm wider, the darker brick above.

**Checks**. home_lab's back survey fails a row with fewer lines behind than units, lane doors on under half of its lane
units, or spikes in a region with none. `city_test --home backs [RAYS]` forces each region over the home city's ring and
reports the plots' backs, touching rows and the OTHER coverage (at least 0.9). It builds the touching pairs and fails holes
between them behind the nearer front on more than one pair in fifty. `city_test --home at X Z [ARCH] [--style S]` prints
the row at a world point: its plots, its boundaries and back gates in the row's frame. `city_test --zfight` with `ZF_TRIS`
set prints each new group's first pair of triangles. Views: `home_spikes`, `home_backdoor` (a ledged door or a braced
gate from the lane), `home_fence` (a post behind, from over the yard).

**Z-fighting** (`--zfight 8230 7460 90`, groups, against HM7b1a). Victorian 106 (the same), self-built 107, shophouse 102 and
link house 129 are unchanged. Inter-war is 113 (151), Spanish 112 (149), Japan 109 (111), RCC 157 (224), the villa 138 (256),
China 193 (256) and the compound 161 (198). Three fixes gave those: side walls stop at a rear wall's inner face, a pier at a
height step straddles the joint, and back-to-back side walls of touching rows lose the coping overhang on the shared side.
The last also removed many of HM7b1a's own. A few new groups of one to three pairs remain where two touching compounds'
rear corners meet (TODO).

**Costs** (GPU ms a frame, `--shot`'s 64-frame average, the better of two runs; HEAD is HM7b1a's build on the same cameras):

| View | HEAD | HM7b1b | Of which |
|---|---|---|---|
| noon lane down, victorian | 5.46 | 4.62 | city -0.80, shadow filter +0.13, clouds -0.09 |
| noon lane air, victorian | 10.26 | 10.28 | no pass moved by 0.04 ms or more |
| noon lane down, interwar | 5.13 | 4.77 | city -0.72, kit +0.24, shadow filter +0.13, clouds -0.07 |
| noon lane air, walled | 11.44 | 11.43 | no pass moved by 0.04 ms or more |
| noon spikes, rcc | 6.63 | 6.71 | kit +0.13, city -0.10 |

In the lanes the walls and fences hide the yards behind them, so the city pass is 0.7-0.8 ms cheaper there; the fences'
kit instances cost 0.24 ms in the inter-war lane. From the air, and for the compound (whose walls stood before), nothing
moves. Shadow and cloud moves of under 0.15 ms are between runs. In the spikes view, which is mostly plates at 1.6 m, the
plates' kit pass costs 0.13 ms with their framed faces.

## Sheds, stores and the yards' things (HM7b2)

HM7b1 closed the yards; HM7b2 fills them with what each region's owners keep there, against the references
docs/reference/residential/back_*.jpg (the apex shed back_uk_7, the brick store and bottles back_uk_8, the gambrel
back_na_3, the T-post line back_na_4, the rotary dryer back_aus_0, Japan's monooki and strapped bottles back_eas_4 and
back_eas_5, the lean-to back_sea_1, Africa's drums and cans back_af_0, the tank back_af_1). The user's calls (2026-12-09):
one milestone; lines and dryers bare (laundry later); no bicycles; doors shut and padlocked.

**The graph** (src/gen/home_things.c, `home_things` after the boundaries): site kinds `HE_SHED`, `HE_STORE`,
`HE_LEANTO`, `HE_LINE`, `HE_DRYER` and `HE_THING` (with `HSite.thing`, `turn`, `n`, `var`). A yard's obstacles are the
house, its boundaries and gates' sweeps, the ground insertions' footprints and what is already placed; a store or shed
goes in a corner with its door clear (0.9 m kept), lean-tos along the back wall where the run is at least 2 m and backed
by the house, lines the yard's long way (2.5 m at least), dryers in the open middle, small things against a wall. The
rule `home_check_things`: nothing in a gate's sweep, in a boundary, or on another thing (`home_thing_solids`, up to
`HOME_THING_SOLIDS` rectangles a thing: a lean-to's posts, a line's posts, a dryer's pole), which collision reads too.

| Region | What its yards get |
|---|---|
| Britain | timber apex sheds (on bearers, shiplap, felt, barge boards), brick and block outhouses, post and wall lines, rotary dryers folded and open, a tall bottle, water butts |
| North America | apex and gambrel sheds (siding painted, double doors up a ramp), a few steel sheds, T-post and post lines, steel drums, water butts |
| Japan (style) | steel monooki, tall bottles strapped to the back wall and piped in, post lines |
| China | grey brick stores, squat bottles, plastic drums, jerrycans |
| Southern Europe | rendered and block stores, post and wall lines, squat bottles, drums, tanks |
| South-East Asia | tin and polycarbonate lean-tos over beaten earth, squat bottles, plastic drums, tanks |
| South Asia | block and rendered stores, tin lean-tos, squat bottles, plastic and steel drums, jerrycans, tanks |
| Middle East | rendered stores, post lines, squat bottles, tanks |
| Africa | block and rendered stores, tin lean-tos, drums and jerrycans (in front yards too, at 0.4 of the back's), tanks |
| Latin America | block and rendered stores, tin lean-tos, tall bottles, drums, jerrycans, tanks |

**The stores** are the shell's (`add_store` in home_shell.c): walls of the unit's own boundary finish, else the
house's, a lean slab roof (2.05 m at the front, up to 0.45 m higher behind) with its overhang and fascias, and a door
opening (`home_store_door`); at far a plain box with its roof's covering. The door leaf is the kit's.

**The kit** (src/gen/pmodel_yard.c, 30 modules, `PMAT_HYARD` 88: pieces 0 paint, 1 felt, 2 plastic, 3 black, 4 line,
5 pegs; colours `HYARD_*` and `HYP_*` in pmodel_retrofit.h). Sheds are set down from parts by the dressing
(`hs_things`): their walls stand in from the plot by the roof's reach, so a roof never crosses the fence beside it. Lean-tos rise
over the ground floor's window heads and grilles (`leanto_back`: 2.55 m at least, the plinth and tall rooms higher);
their corrugated sheets lap one wave. Small things keep to their slots (a nudge under the slot's margin; jerrycans
edge on, in rows). The library is 524,940 triangles, its cap raised from 520,000 to 530,000.

**Checks.** `city_test --home things 8` (each region forced; `--style japan` for Japan): 0 failures, every module
placed, the levels unchanged. `city_test --zfight X Z R inst --region R` now expands the kit's instances (each
module's finest level, labelled MAT_KIT / material / 200 + module's high byte / its low byte): two neighbourhoods in all
nine regions, no pair on any yard module. home_lab within every budget (far shells: detached 62.3, semi 58.9, tenement
close 109.9); its 14 near units over budget were over before HM7b2 (HM10).

**Cost.** In the board's views (build/home/hm7b2, `tools/things_capture.py`) the kit pass costs 0.2-0.4 ms and the frame
5-6 ms on the GPU; the gates board's worst kit pass was 0.5 ms.

## Lock-ups on the leftover ground (HM7b3)

HM2b's blocks are two plots deep, so the plan's "deep block middles" are not there: what the lots leave outside plots
and lanes (12-18% of their area, `city_test --home backland`) is triangles at angled block ends, wedges and gaps between
rows. The user's calls (2026-12-10): leftovers only (no block cut deeper, no house moves); build from the five British
courts (docs/reference/residential/back_lockup_0-4.jpg), the sheets and the regions' finishes, no new board; doors shut
and locked (up-and-over in Britain and North America, roller shutters in the hot regions); one milestone.

**Where** (src/city/plots.c `lay_lockups`, after the strips, so the houses' plots are as they were): a row backs onto a
strip's end or rear line, 0.1 m off it, its doors facing away over a court to the lot's street edge or the back lane.
Each line is walked in 0.5 m columns; a column is good where its garages stand in the lot clear of the strips, the lane
and rows already laid, and its court runs at least 1.2 m and at most 25 m to a street (not a bank) or the lane. A row
takes the longest run of good columns whose courts all end the same way (on a street, or on the lane at one reach) and
whose whole court is clear, 3-10 bays, centred; two rows a block at most, on the region's chance (Britain 0.85, North
America 0.7, elsewhere 0.65), the most bays first. Each bay is a plot of its own (`HOME_LOCKUP`, city.h): x along the
row, z from the court's far end to the back wall, `front` the court's length, road 0.

| Region | Bays (wide x deep) | Walls | Roofs | Doors |
|---|---|---|---|---|
| Britain | 2.6-2.8 x 5.2-5.6 | brick, render, block, siding | felt, sheet | ribbed up-and-over 0.8, panel, timber |
| North America | 2.9-3.1 | block, siding, brick | felt, sheet | ribbed, panel |
| Southern Europe | | render, brick | slab, clay | ribbed, shutter |
| East Asia | | block, grey brick, concrete | sheet, slab | shutter |
| South and South-East Asia, Middle East, Africa, Latin America | | render, block, clay block (poor) | slab, sheet | shutter |

**The graph and shell** (src/gen/home_lockup.c, home_shell.c `shell_lockup`): its units the bays, one volume (a garage
wing) for the walker, the grass and the lines; `HGraph.lk` the row's make; a court's doors one colour, the odd ones out
1 in 20 to 1 in 4 by affluence (back_lockup_1-3); upkeep worse than the houses' (kept 0.25 + 0.35 x affluence). Each bay
stands at the lowest ground along its door (homes.c `row_bases`), so the door meets the court; bays within 5 cm share a
level and the row steps between levels, a solid (walls, then the roof slab falling to the back) a run. Doors in each bay
between 0.22 m piers, the user's up-and-over art or a shutter; their shader (house.glsl, `HOUSE_AUX_LOCKUP`) fades them,
rusts them from the foot and the edges, streaks them and tags them by upkeep. Every wall is a street wall (graffiti).
Far, each run's box under its slope.

**Dressing and ground:** a padlocked hasp at each up-and-over door's foot on 3 in 4 (`PMK_R_LOCKUP_LOCK`); a bulkhead
on a middle pier on some (lit). The court is a yard piece clipped to the lot (tarmac in Britain and North America,
concrete, block in Southern Europe, earth where poor). Its mouths on the street get a crossover; a court's is cut round
a crossing's drop or a lamp post (drops.c `cross_split`) rather than left out, so every court on a street has one.

**Checks.** `city_test --home lockups [RAYS] [VIEWS]`: by region, the blocks with a row (0.25-0.5), rows, bays (4.4-5.7
a row), courts (9-11 m); nothing in a plot, the lane or another row; every court's foot in the lot; every shell built
near and far; a crossover in front of every court on a street (1,811 of 1,811). `ZF_PROBE=1 city_test --zfight X Z R`
prints each garage door's foot against the court in front (5-9 cm under it), and a LIP line for any wall standing in front
of a door's middle (HM10b3a). Captures: `tools/lockup_capture.py`; frames
4.1-6.2 ms on the GPU, the kit pass 0.06-0.20 ms. Board signed off 2026-12-10 with its calls as built (half of
Britain's, North America's and Africa's suburb blocks get a row; no padlocks on shutters; no downpipes or dents; one door
make a row).

## Blocks of flats (HM8a)

The council estate sheet's panels 3 (S1: a brick walk-up with a precast stair tower on its front) and 4 (S2: pebble-dash
flats under a cast canopy) and the 27 photos the user picked (docs/reference/residential/blocks_*.jpg, CREDITS.md),
blended into **one shell style worldwide**, chosen per block by its seed and never by region (the user, 2026-12-13);
only HM8b's kits will be regional. HM8a built no balconies; HM8b1's (below) took the windows' places as French windows.

**Two archetypes** after `HOME_LOCKUP` (city.h): `HOME_APARTMENT` (3-6 storeys) and `HOME_FLATS` (6-14; 10 at most in
the suburbs). A block is a home graph built by src/gen/home_block.c and shelled by src/gen/home_shell_block.c; every
house step (retrofits, insertions, character, lines, boundaries) passes it by (`home_block(g)`). Its units are **core
sections**: a stair core in the middle (a lift at 5 storeys, a scissor stair over 6 where nothing links the cores), flats
either side, 4-9 bays of 2.8-3.3 m; one main 10-15 m deep (the bays across: 4 at 5 storeys and over, else 3), a
rectangle, an L or a U. `HGraph.bk` (`HBlock`) holds the rest.

| Choice | Kinds (10,000 blocks each in home_lab: apartments / flats) |
|---|---|
| Access | walk-up (internal cores, the lobby under the entrance; 57% / 57%), stair tower (S1's precast tower on the front over each core, a breeze screen up its face, glazed sides; 19% / 4%), landings (B3: a dog-leg up the end wall in bays the main gives up, steel rails; 2% / 2%), diagonal (B4: flights across the front beside each core between landings, a door from each; 3% / 6%), galleries (A35: along the **front** every storey; 19% / 19%), decks (B9: every third storey on the **front**, closed stair towers at the ends; flats only, 13%) |
| Ground | flats; shops under (A6, D7: the street front only, shutters by the vendors' hours; 16%); a void deck (B12: the ground open on columns, the cores' lobbies standing in it; flats of 8 storeys and over, 26%) |
| Finish | precast panels (30%), render between floor bands (25%), brick between bands and piers (25%), pebble-dash panels (20%); an accent by bay or by band (45%); hoods and fins (25%) or sunshades (20%) round the windows; a cast canopy or a porch on square columns over the lobby door |
| Roof | a parapet all round, a lift overrun over each core at 5 storeys and over, a louvred plant enclosure on flats |

Landings and diagonals fall short of the plan's 8% and 7%: they need the storeys (to 8 and 10) and the room at an end
or beside a core (2 bays clear of the core and the escape stair's whole bays); the rest go to walk-ups.

**Rules** (home_block_validate, section 13.5's block rows): depth at most 15 m; cores at most 24 m apart (apartments) or
30 m (flats), an end at most half that from its core; a core at least 5.6 m wide; the bays across the narrowest arm; a
lobby door a core on the street side; everything in its plot (front at least 3 m, back at least 4 m); B4's flights within
their section and a metre off the street line. Repairs in order: fit to the plot's room, then deepen to the bays across
or lower to 4 storeys; a deck that cannot fit becomes a gallery. 10,000 of each: all accepted at level 0, none empty,
invalid or nondeterministic.

**Where** (src/city/plots.c `lay_estate`, `lay_blocks`; HM8a's siting):

- **Estates:** half the `ZONE_RESIDENTIAL` blocks (`city_estate_blocks`, by the block's seed) are laid with blocks and
  build no `fill_estate` slabs or points (lots.c); the rest keep them. Rows along the estate's longest street, the first
  facing it, each later one facing the court before it (its front 9-16 m), ends 4 m in; a row apartments (0.375) or flats
  (0.625), its storeys, bay and depth the row's.
- **Suburbs:** a street side's draw takes a line of blocks (apartments 0.055, flats 0.03: a third of section 13.9's, the
  user at the game test, so the suburbs keep their houses), never on a strip backing onto a
  back lane; flats only a kilometre and more in from the open land and at most 10 storeys, so the ring still steps down to
  two storeys at its edge; the strip as deep as the blocks want, or houses where the lot is too shallow.
- Blocks in a run 9-15 m apart, the run centred in its stretch; a plot a core section (`HomePlot.bays`, `court`,
  `scheme`: a street's or estate's blocks share their choices four times in five).
- **Ground:** green round them (streets.c, litter.c: `city_block_homes`, as the suburbs'); a court's forecourt grass, a
  street's grass or flags (paved under shops), grass behind; flag or concrete paths from each lobby door.

**Shell** (home_shell_block.c): near, a body solid a storey a unit slice (and split at an accent bay), so no face carries
more than a storey's windows under the cut's 256 pieces; floor bands and piers proud of it; a window a bay a storey; the
cores' stair windows half a storey up; the lobby glazing; galleries and decks as slabs with solid upstands; B3's and
B4's landings and flights as solids (a box a step on each flight's waist), stopping at the top floor; S1's towers closed,
their panes stair panes (below); parapets, overruns, plant. The kit: a lamp at each lobby (a
downlight under a canopy, a bulkhead elsewhere), S1's breeze screens, B3's rails. Far: a box a
unit slice with its windows painted (house.glsl: `HOUSE_AUX_BLOCK`, bays of 3.05 m, storeys to 16 over two fields of the
aux, the plinth in 2 cm). A block stands at one height, its highest (homes.c `row_bases`); the proxies take its main,
arms and towers; collision its volumes, a void deck's cores and columns, S1's towers whole, B3's stair, B4's first flights. No poles and drops to blocks (their supply is underground).

**Stairwells** (after the board; the user's concept, docs/reference/international-residential/Blocks - Stairwell.png): a
stair pane (`HG_STAIR`, `HG_STAIR_DOOR`) shows a dog-leg traced behind the glass per pixel (house.glsl `houseStairwell`),
so it stands in its own perspective from wherever the eye is and repeats storey over storey, which the concept's picture
(its perspective baked in) could not: grey concrete flights (steps on an inclined waist, stringers bare) and landings,
black balustrades on the open edges (balusters 0.11 m apart, a handrail 0.9 m over the nosing line meeting its landing's rail at
a newel), a flat's door off each floor landing, a round bulkhead on the ceiling over each landing (on most of the night, a
few by day; a lobby's always), walls in one of six paints with a gloss dado in four of ten, sooted low. What stands behind
a pane is in its face's finish (house_surf.h `HOUSE_STAIR_*`: across, into, lobby, lift) and its storey's height in its
aux: a landing window the half landing at the glass, the flights running back from it; a lobby's door pane the stair set
back behind a tiled hall with letter boxes; the lift bay's pane a lift lobby, two lift doors and their indicators (a hall alone,
`HOUSE_STAIR_HALL`, where S1's tower holds the stair or a core lost its lift); B9's slits, S1's sides and the houses' glass
stair towers (HM5c2c1) the flights across the glass, as the concept; S1's front mouth, behind its breeze-block screen, the
half landings at the glass, and its ground storey a glazed door each side (the user, at the game test: the tower closed
rather than a stair built in it). The glass is frosted: a cone of rays from it (8 near, 4 in the street, 1 far, 0.075 rad
on a disc turned by the pixel) blurs a thing the more the further back it stands, under a veil of the light inside; a
ground storey's rails stop at its floor. A lobby's door pane (`HG_STAIR_DOOR`) is an entrance screen
(house.glsl `houseBars`): a pair of framed doors where it is 2.3 m wide and more, one under, stiles, top and kick rails,
pull handles, a transom across the screen, the sidelights' mullions. Each lobby door has a landing and steps down to the
ground before it (`lobby_steps`: risers of 0.175 m at most to `HUnit.fall` under the footing, as the houses' steps), S1's
tower doors out of its sides; a void deck's lobbies stand on its floor. Their sides run 0.9 m into the ground, and a step's
face is footed to the ground by its lowest corners alone (src/city/homes.c `emit_face`; walls keep every corner at
street level footed), so a lower step's top is never pulled down to a falling path. A house tower's faces
each show their own stair (TODO: one stair seen through all three). No glass pyramid roofs on slab or point blocks or
anything on an estate (building.c): an office's, to be reworked there. The trace costs +0.01-0.07 ms against a plain pane with a lobby or a
glass tower close (night, two runs each).

**Checks.** `home_lab --blocks N [OUT]` (shares, repairs, shells near and far, z-fighting, kit) and `--blockview ARCH
SEED OUT YAW [PITCH]` (a lab raster). `city_test --home blocks [RAYS] [VIEWS] [apartment|flats]`: 12 rays from the
ring's edge 6 km in found 788 estates (386 laid with blocks), 396 suburb blocks (27 with a line of blocks), 1,406
blocks; every section's plot in its lot and clear of every other plot, every graph built, no suburb block over 10
storeys, no suburb flats in the ring's outer kilometre; views (`blocks_<place>_<arch>_<k>`, `blocks_acc_<kind>`) and
the views' chunks' near layers timed. `city_test --home at X Z` names a point's block, zone and block of flats. The
game's `--home-block apartment|flats|off` forces every estate row and suburb line (or none, the A/B).

## Balconies on blocks (HM8b1)

The council estate sheet's S1 (stacks set a bay into the brick beside the stair tower, black bars, a French window at the
back) and S2 (two-bay stacks out on solid precast fronts, a trough under a trailing plant on some (bare soil since 2026-12-20)), and the picks C6 (a strip
along each storey), C8 (deep slabs turning the corner, ironwork) and C10 (deep loggias across the flats, piers between,
solid painted fronts). One kind a block from the blend, by its seed and its scheme's, never by region (the regions'
changes to them are HM8b2's).

**A rule, not a list** (`HBlock.balc`, `balcAt`, `balcFace`, `balcSpan`, `balcD`, `balcRail`; home_block.c
`home_block_balconies`): a stack is the same at every storey from the first to the top, so a 14-storey block's hundreds
of balconies are a few stacks a face, and the shell, the dressing, the rules and the lab all read them from one function.

| Choice | Kinds (10,000 blocks each in home_lab: apartments / flats) |
|---|---|
| Kind | none (26% / 25%), inset (S1: a bay set in 1.2-1.6 m, black bars; 19% / 18%), front (S2: two bays out 1.2-1.6 m on a 1.05 m solid front, troughs on it; 19% / 19%), strip (C6: each side's flats, 0.9-1.3 m out, a 0.45 m upstand and a tube rail over; 14% / 15%), round (C8: the end flats' two bays turning onto the end wall a bay deep, singles beside the cores, 1.3-1.9 m out; ironwork on apartment blocks only, else a tube rail; 10% / 12%), loggia (C10: each side's flats set in 1.6-2.2 m, a bay each with a pier between, a solid front in the accent's render; 12% / 11%) |
| Where along a section | beside the core, each side's outer bays, every other run, or every bay (strip, loggia) |
| Face | the front (27% / 21%), the back (34% / 42%), both (14% / 12%); the back only where galleries, decks or B4's flights take the front |
| Stacks | 4.8 / 3.8 a block |

Never on a core's bays; a projecting one keeps 0.5 m clear of an entrance canopy and 0.3 m of S1's tower; none against an
arm on the back; round's corner not where B3's stair climbs the end wall. **Rules** (`home_block_validate`, section
13.5): projecting at most 1.8 m from an apartment block and 2.4 m from flats, a metre short of the plot's front and back
(else shallower, else that face without: `balc-plot`); set in at most 2.2 m, 6 m of body left (`balc-deep`); clear of
the cores and the towers (`balc-core`). 10,000 of each: all accepted at level 0, none invalid; 3 repairs in 10,000.

**Shell** (home_shell_block.c `add_balconies`): slabs out of the wall `BALC_DROP` under the floor (frame concrete, a
stepped top, a soffit under), round's turn a second slab along the end wall; S2's and C6's upstands; inset and loggia
carved out of each bay's storey body (`hs_carve`, home_shell.c's `add_carve`), the loggia's front the wall itself (the carve
stops 0.18 m behind the face up to a metre, then runs out through it; a 12 mm skin of the accent's render over it). Behind each, the bay's window is a **French window** (glass from a threshold over the floor band to the
head), on the wall or at the carve's back; no hood or sunshade there. The far shell is unchanged (its painted rhythm), and
nothing over the ground storey collides.

**Kit** (`hs_blocks`): S1's bars across each mouth behind the band; C6's tube rail over its upstand and back up each end;
C8's rail round the slab and its turn; S2's troughs along the top of the front (most; fewer on tired and run-down blocks),
a trailing plant over half of them. Tube rails go in 2 m lengths on blocks. A block's kit budget is 8 instances a bay a
storey of a section (`home_kit_budget`).

## The regions' kits on blocks (HM8b2)

The shell stays one blended style worldwide (HM8a); what the owners did to it is regional. The picks: A4 (glazed-in
patchwork), A5 (the gas main), A6 (boxed in), A14 (condenser rows, poles out of the windows), A22 (black tanks along the
parapets), A23 (grilles, box cages under tin hoods, cables), C8 (awnings), C10 (a sign on the first floor), D8
(condensers and their stains), E2 (water towers), E3 (fibre-cement tanks), G2 (condenser clusters), G3 (cages on every
face, risers, cables), and the council estate sheet's S1 and S2 roofs. The user's answers (2026-12-14): laundry stays to
come (poles and lines built bare); signs are the city's neon boards; G3's runs across the gaps between blocks and A35's
wall round the block are HM8c's (they need its paths); one milestone.

**Kits** (`BKIT_*`, home_block_kit.c `home_block_kit`: from the block's region and longitude): `nw` (Britain's coarse
region west of 15 E, Australia, New Zealand), `cee` (east of 15 E, north of the equator), `seu`, `mena`, `eas`, `sea`,
`sas`, `ssa`, `lat`, `na`. Forced by the game's `--home-kit CODE`, `city_test --home blocks ... --kit CODE` and `--zfight
... --kit CODE`; home_lab cycles every kit.

**Owners.** A flat is two bays of a face of a section counted out from its core, at a storey (`home_block_flat`); its
owner draws from their own hash, so neighbours differ and a stack is no one owner's. Each kit's profile gives the chances
at middling affluence, scaled by the row's (grilles and cages up the poorer, awnings and units up the richer):

| Kit | Balconies an owner changed (apartments / flats) | The flats' windows | Condensers a flat | Roofs and faces | Instances a block |
|---|---|---|---|---|---|
| nw | glazed 5% / 4% | - | 0.09 / 0.12 | black tanks, 2.5 a section; a solar canopy on 43% / 50% of blocks | 127 / 253 |
| cee | glazed 58% / 56% (A4); bare lines on 68% / 75% of blocks | - | 0.24 / 0.29 | aerials; the gas main on 34% / 27% of blocks (A5) | 154 / 355 |
| seu | awning 45% / 46% (C8), glazed 14% | - | 0.67 / 0.81 | fibre-cement tanks on frames (E3) | 182 / 458 |
| mena | boxed 44% / 43% (A6), glazed 10% / 9% | grilles 22% / 21% | 0.87 / 1.04 | fibre-cement and black tanks, half a flat; dishes 0.56 / 0.28 a flat | 240 / 585 |
| eas | caged 44% / 42% (G3), glazed 19% / 18% | cages 17% / 16%, flush grilles 19% / 20% | 0.96 / 1.16 (clustered 0.38 / 1.01: G2) | steel tanks on stands; risers on 68% / 70% of blocks, cables 83% / 85% | 262 / 633 |
| sea | caged 29% / 28% | cages 10% / 9%, grilles 11% | 1.25 / 1.51 (A14) | black tanks; poles on 79% / 88% of blocks | 219 / 560 |
| sas | grilled 63% / 61% | grilles 37% / 36%, ornamental 37% / 36%, box cages 10% / 9% (A23) | 0.58 / 0.70 | tanks in rows, one a flat (A22); dishes 0.39 / 0.17 a flat | 339 / 794 |
| ssa | grilled 49% / 47% | bars 71% / 64% | 0.29 / 0.35 | black tanks on stands | 211 / 471 |
| lat | grilled 44% / 42% | grilles 56% / 53% | 0.58 / 0.70 (D8) | black tanks, a third of a flat | 214 / 520 |
| na | - | window units 31% / 29% | 0.03 / 0.04 | water towers (E2) on 97% / 94% of blocks where they stand | 117 / 267 |

(home_lab, 1,250 blocks of each archetype with each kit forced. Balconies: every balcony at every storey. A hood or a
sunshade over a window turns its cage into a flush grille, so East and South-East Asia's cages read under their 35% and
20%. 2 blocks in 25,000 over the kit budget.)

**Balconies** (HM8b1's kinds, `home_block_balc_change`): glazed in (a sheet, siding or board panel to about a metre, framed
lights over it to the slab above, white uPVC, brown, aluminium or painted timber; round an inset's or loggia's mouth, or a
projecting slab's front and sides; a strip's by flat, a lean-to over the top storey's); boxed in (sheet and boards to the
slab with one small window); caged and grilled (bar panels; a sheet over the top storey's cage); an awning (canvas from
under a loggia's head, or the wall over the top storey; on a projecting balcony hung from the slab's edge above and
falling steeply, its arms down on the rail; the rail kept). An enclosed, caged or grilled balcony loses HM8b1's rail and
troughs there; a strip's rail runs a flat at a time. The enclosures' glass is dark, the sky in it, a room lit behind some
(fewer and dimmer than a window's; each owner's own, the frame's top three bits).

**Windows** (the flats' own, recorded by the shell as `HsWin` with their bay and kind): projecting cages (none under a
hood or sunshade: a flush grille there), straight and South Asia's ornamental grilles, box cages under tin hoods, North
America's window units on the sill (since 2026-12-14 a condenser under the sill: see below). Galleries' and decks' faces get flush
grilles only.

**Condensers**: the street's aircon.glb (the kit's `r_aircon` is the model, as on the houses) on `r_ac_bracket`s, in rows under or beside
windows, or East Asia's clusters of two or three columns, two rows a storey, up the lift bay's blank walls (G2); line sets
up from each (in the gaps of a cluster, one set a gap); each one's drip a stain face down the wall (HM6d2's `HsDrip`),
stopping on the window head under it. The brackets' wall plates are 16 mm (they were 8, the drip's stain plane: houses'
too). (HM8b1's steel rails' end posts now stand 5 mm past the rails' ends, which were in their faces: the z-fight scan.)
At HM8c's sign-off (2026-12-14) the user rejected the kit's own condenser `r_ac_block` and North America's window unit
`r_window_ac` ("they look awful"; the set has no window unit): the blocks hang the street's model, and the window units'
owners a condenser under the sill (or none where the wall below is too short). Its cost, night in the rain, the kit
forced: a South-East Asian block face 5.82 ms against 5.68, the pool 4,091 of 4,300 pages against 3,704; the densest
estate 6.08-6.32 ms against 5.63-5.68 (South-East Asia), 6.15-6.21 against 5.70-5.72 (East Asia); Los Angeles' own 5.50-5.58
(5.30-5.50 before). A cheaper far level for the model is in TODO.

**Roofs** (each section's deck inside its parapet, clear of the overruns and the plant): black plastic, steel tanks on
stands, fibre-cement on frames (`r_tank_fibre`), South Asia's rows along the parapets; North-west Europe's solar canopy;
Central Europe's aerials; MENA's and South Asia's dish groups; North America's water towers (`r_wt_tank` on `r_wt_frame`:
staves and hoops painted on a lathe, a cone roof, a steel frame on legs; north of 37 N and east of 100 W, or forced).

**Faces**: Central Europe's gas main (`r_gas_main`, `r_gas_bend`: yellow steel along the front over the ground floor's
windows, looped over each entrance (entrances side by side under one loop; a loop rising at least 0.5 m, two bends and
10 cm), down into the ground; under a gallery diving into the ground at each entrance; none over shops or a void deck); East and South Asia's and Latin
America's risers (a soil stack and a steel supply up a pier between two flats, to over the roof); cable bundles
(`r_cables`) sagging along the bands and one down a pier; poles out of the windows (`r_poles`, bare).

**Neon boards** (`HF_SIGN`: a face the shell emits, src/city/homes.c draws as `MAT_NEON` with its lights): over each lit
shop under a block, between its head and the first floor's band; in East Asia across the first floor over two shop bays in
five (C10), its window not cut.

**New kit** (src/gen/pmodel_block.c, material `PMAT_HOWN`: frames, sheet and boards, gas yellow, fibre-cement, staves, a
condenser's casing and fan): twelve modules, three levels each; the library's cap raised to 535,000 triangles (529,000).

**Budget** (`home_kit_budget`): a block's kit is (8 + its kit's rate) instances a bay a storey of a section, the rate
about what each kit adds (2 north-west Europe to 12 East Asia). The near shell is unchanged but for the neon boards.


## Lived-in blocks (HM8b3)

The blocks as people live in them, at the estates' scale. Serves the council estate sheet's panels 3 and 4 (S1's lit
landings, S2's downlights under the balconies and its letter-box bank beside the entrance), B12 (the void deck lit at
night), D7 (render streaked from the sills and the parapet), G3 and A23 (the ground storey tagged), F3 and the sheets'
bins. The user's answers (2026-12-14): one milestone; bin stores as enclosures by region (HM6c2's bin table the guide);
the bollards are HM8c's, with its paths and courts; no owners' plants and no pots (HM8b1's planted troughs stay).

**Lamps** (src/gen/home_block_lived.c `hs_block_lamps`, from `hs_blocks`; the lobbies' as HM8a left them): a bulkhead
on the flats' wall every second bay of each storey a gallery or deck serves, under the slab over it (the ground storey's
under the first gallery), clear of the cores; a void deck's a bulkhead high on the inner face of each column, front row and
back, lighting the columns and the ceiling (ceiling downlights, tried first, left the floor dark 3.5 m below); a downlight in the soffit over about a third of the balconies as built (open, unchanged by
HM8b2's owners; one owner two bays), on and off with its flat (`HOUSE_KIT_OWNLAMP`: the instance's own seed, no light
record). B3's and B4's landings stay unlit (HM8a). Light records (src/city/homes.c `row_lamps`): a block's shared lamps
always on when dark, ranked lowest first, at most `LAMPS_A_BLOCK` (4) a section, `LAMPS_A_VOID` (10) a void deck's
(B12: lit through); the rest glow only.

**Streaks** (home_shell.c `stain_len`, `drip_l0`): the blocks' windows' sills streak as the houses' do (French windows and
the galleries' not); the parapets streak from under the coping down every face of the main and its arms (`HsDrip` kind
`HSD_PARAPET`: the sills' look, positive weight), one at each corner and every 1.5-5 m between by upkeep (kept 0.3, tired
0.55, run-down 0.8 of the places), 0.12-0.57 m wide, kept ~1 m long, tired ~2.5, run-down ~5, stopping on a window head.
About 24 a block.

**Graffiti**: `wall_tags` on every face of a block's ground storey (front, back, ends; the houses' street fronts only),
the same share by upkeep and district.

**Letter-box banks** (the kit's `h_mailbox`, six boxes a module): for the flats a core serves, by kit (north-west Europe
every core, North America and East Asia half, Southern Europe and Latin America a third, South-East Asia two in five,
the rest a few; Central Europe's inside; South-East Asia's every void deck), on the lobby's wall beside its door at the
first place the wall holds them (clear of the door, windows and piers); at most two modules high and four across (48
flats), a bigger block's inside its lobby (not built); void decks' along the cores' walls, up to three high. A walk-up's
one-bay core leaves no wall beside its door, so most walk-ups have none outside (kept at the board, the user 2026-12-14: the rule makes sense).

**Bin stores** (`HE_BINS`, a site of the block's graph: home_block.c `place_bins`; collision `home_thing_solids`; the
shell's walls `add_binstores`, the dressing `hs_block_bins`): one a block, two at three sections or more, one at each end:
in the forecourt where it is deep enough (the store, then 1.5 m to whatever stands out from the block's front: steps,
canopies, towers, galleries, flights), 0.5 m clear of the paths and 1.5 m of the block; else behind at that end, against
the plot's back (HM8c's paths reach it). The estates' forecourts are shallow, so most stand behind. By kit:

| Kit | Store | Bins |
|---|---|---|
| nw | brick (the block's, or stock), a slab roof, louvred steel doors shut | 1100 l, grey, steel, black, green; a blue lid for recycling |
| cee | a three-sided concrete pen | galvanised 1100 l bins with domed lids |
| seu | a rendered screen, three sides | street containers: green, yellow, blue, brown |
| mena | a rendered pen | a skip, sacks |
| eas | a steel shelter: posts, mesh back and sides, a sheet roof | four sorting bins: grey, blue, red, green |
| sea | the bin centre: a rendered room, slab roof, roller shutter shut | a green 660 l bin beside it |
| sas | a rendered pen | dustbins, sacks |
| ssa | a bare block pen | drums or a skip, sacks |
| lat | the lixeira: a raised bar cage on four legs (front only) | sacks in it |
| na | a block corral, two sheet gates shut | a dumpster |

The stores' bins and sacks stand on their pads (a block's are not dropped to the ground as the houses' are). Sacks by upkeep (none kept, a few tired, more run-down). Measured (home_lab, 600 blocks of each archetype a kit): 1.59
stores an apartment block and 1.33 a block of flats (South-East Asia's room 1.40 / 1.21, Latin America's cage, front
only, 0.92 / 0.73).

**The outside stairs** (HM8a's, the user's note at this board): each stair's own first flight runs on down to the ground (the
lowest under its section: the unit's fall), B3's at the stair's pitch with its foot further towards the front (`b3_foot`), B4's
from the same place, a little steeper. B3's balustrade (`stair_rail`): the kit's rail module sheared, not turned, fixed to the
sides of the flights and landings, posts and balusters upright, rails along the pitch, a 1.0 m handrail, round every open edge
(the well's two sides, the outer edge, the landings' open ends, the top landing's edge), one post at each corner. The kit's
vertex shader turns normals by the instance's cofactors (sheared and unevenly scaled modules shade true).

**New kit** (pmodel_block.c, PMAT_HBIN): `r_eurobin` and `r_eurobin_dome` (the 1100 l bin: a lathed body on castors,
side pins, a comb bar; flat or domed lid), `r_container` (Southern Europe's side-loader), `r_dumpster` (front-load, the
skips too), and `r_louvre_door` (PMAT_HYARD painted); the shader's bin colours gain yellow (15). The library's cap raised
to 545,000 triangles (535,000).


## The estates' ground (HM8c)

What lies between an estate's blocks. Serves F3 (courts of bays between the blocks, islands), the council estate sheet's
panels 3 and 4 (S1's and S2's paths, aprons and bollards), A35 (Sub-Saharan Africa's wall and railing round the estate) and
G3 (East Asia's cables across the gaps). The user's answers (2026-12-14): empty bays, no cars; the new blocks only (the old
slabs and points keep their ground); lock-up rows in some courts, every region; one milestone.

**The ground** (src/city/plots.c `lay_estate`, `city_estate_ground`; `EstateGround` in city.h): the estate laid again with a
sink, as rectangles in its frame (u along its first street, v in from it), drawn by src/city/estate.c (`build_estates`):
`MAT_LOT` yard pieces (YARD_P) for aisles, bays, footways, paths and worn lines, kerbs (`MAT_CURB`, 0.15 by 0.12 m, set
0.04 into the ground, drawn by the chunk owning their middle), grass islands raised behind their kerbs. streets.c's
`emit_lot` cuts the pieces and the courts' regions out of the lot's lawn and lays each region's lawn round them; the courts'
mouths drop the kerb (`city_chunk_block_drops`); the lamps join the chunk's (chunk_gen.c), the bollards the props layer.

**Parking courts**: in a band between two rows with streets at both ends and 30 m or more inside, 0.6 of bands (0.51 an
estate in Los Angeles: many have no such band): a 6 m aisle with its channel (`YK_CHANNEL`), open to the street at each end
or ending in a turning head; bays 2.5 by 4.8 m (`YK_BAYS`: white lines, worn by the aisle's end) on one or both sides by the
kit's ratio (bays a flat: North America 1.0; north-west Europe, Southern Europe, MENA 0.5; Central Europe, Latin America 0.4;
East Asia, South-East Asia, Sub-Saharan Africa 0.3; South Asia 0.2); an island every six to eight bays carrying a lamp
column (the streets' kind of lamp, its arm across the aisle; alternate sides); a 1.5 m footway along each row's front
(both, a court of two sides), a kerb between it and the bays, bollards where it meets the street; kerbs along the aisle's
open edges. A quarter of courts give one side to lock-ups (HM7b3's rows, at most two a court, their doors onto the aisle).

**Gap courts**: between two blocks of the first row 12.6 m apart or more, 0.35 take a court in from the street (bays along
one side, a lamp at its head); the rest a 1.8 m path from the street with a bollard, and a link across behind the fronts.
14 of 309 gaps in Los Angeles.

**Green courts**: a band without a court stays lawn, crossed by a 1.8 m spine with bollards at the street ends and links to
each lobby; behind the last row, where a street lies within 30 m, a worn line across the lawn (`YF_EARTH`, worn through).

**Aprons and entrances** (home_block.c `lay`): a 1.5 m paved apron the length of a walk-up block's front (`BLK_APRON`, the
lobby path's finish; none where the forecourt is paved or the block stands on the street line). Two schemes in three put
bollards across the lobby's path (props.c `entrance_bollards`): one at each edge, more between where they would stand over
1.8 m apart. A walk-up's lobby door (and its path) stands in the middle of its core's stair bay, where the shell draws the
doors and steps (it was the core's middle, half a bay over, since HM8a). Shops under a block standing above the pavement
take the lobbies' steps across their fronts.

**Sub-Saharan Africa's wall** (estate.c `city_estate_walls`, A35): on every street edge of the lot, 0.15 m in: rendered block
1.4 m high on a footing (the houses' `HW_RENDER`, one colour an estate, some panels tired), piers 0.36 m every 3 m at most
with caps, a coping, HM5e3's painted steel fence panel 1.0 m over it in 1.2 m lengths. Open at every path, footway, aisle
and lobby path reaching the edge and along a front with shops under; each panel at its own ground. It collides
(collision.c).

**East Asia's cables** (home_lines.c `gap_lines`, G3): across every gap between two blocks, five to eleven cables in two or
three sagging bundles, each from a storey to the same or the next, hooked into both end walls; a grey conduit across one
gap in two. The chunk owning the gap's middle draws them.

**Checks** (`city_test --home blocks`): pieces inside the lot, clear of every plot and of each other; lamps and bollards in
the lot off the plots, none doubled; every lobby's path meets the street or the estate's ground (1,568). Views `est_*`
(tools/estate_capture.py). Los Angeles: 270 estates, 137 courts, 9,698 bays, 609 lock-ups in courts, 723 lamps, 842
bollards. The z-fight scan over a court, a gap court and the wall: clean but for the bollard model's own base plate. Each
metre of a kerb is drawn by the chunk its middle lies in (HM9a1: on the old slab estates a court's kerb runs past 140 m, more
than a chunk's mesh may reach outside it).

## Brutalist blocks: massing and siting (HM9a1)

HM8's block made heavier (`HOME_BRUTALIST`, `HBlock.brut`): the same graph, shell, windows, balconies, kits, lived-in pass and
ground, with one of four forms (`HBlock.form`, `BRF_*`) on the section 13.6 rules. Serves the user's picks
(docs/reference/residential/brutalist_*.jpg, CREDITS.md; board 2026-12-14) and the council estate sheet's point block
(panel 6). The user's answers (2026-12-14): a heavier variant, not a new type; `fill_estate`'s slabs become these blocks
(its points stay); section 13.9's estate mix everywhere (apartments 0.225, flats 0.375, brutalist 0.40); the suburbs' 0.05
in the inner ring (cut to a third, as HM8's flats). Walls are still HM8's panels and brick: faceted plans are HM9a2's, the concretes and the kit HM9a3's.

**The forms** (home_block.c `home_block_brut_line`, one a line by its seed; weights 0.35, 0.25, 0.15, 0.14):
- **Deck slab** (A3, B2, B4): deck access with a deck every second storey (HM8's flats every third), 8-20 storeys,
  11-13.5 m deep, at most 60 m long (`BLK_DECK_RUN`; longer, or a fallback level's, walk-up instead).
- **Slab on pilotis** (A8, A37, C5): 13.5-15 m deep on octagonal piers (`add_void`), evenly spaced at most 9 m apart
  (`home_block_piers`, `BLK_PIER_SPAN`) with the ends cantilevered at most 4.5 m (`BLK_CANTILEVER`); the lobbies closed boxes
  among them; pier lamps (lived-in). Never on a podium.
- **Terraced** (E1, E2, A32): 7-9 storeys, the back set in from the second or third storey a storey at a time, at least 6.5 m
  of depth at the top (`BLK_TERRACE_TOP`); each set-back a terrace behind a parapet (`frame_brut`); a set-back under 0.6 m
  makes it a deck slab (repair). Cables and the back's risers stop at the set-back.
- **Point** (S6, A33): one section plus a bay for its service shaft (`HWING_SHAFT`, `add_shaft`: slits for S6's pierced
  screen, which waits for HM9a3, a door, its top a storey over the roof or under the crown), 10-20 storeys, the core centred
  on the main. Weighted down from 0.25 at the board: a point is one section where a slab is two or three, so at 0.25 they
  were 38% of the city's rows (26% now, the user's "about a quarter").

**Stepped wings** (a deck slab or pilotis of three sections or more at level 0, one in two): a ziggurat or a fall, a step at
most `BLK_STEP_MAX` (3) storeys; `HBlock.secS[u]` each section's storeys. Shell, far boxes, decks (end upstands at steps),
parapets, balconies, kit, lamps and cables read a bay's own top.

**The podium** (one line in three, never pilotis; `HWING_PODIUM`): the ground storey 5.0-5.8 m, 2-3.5 m out at the front and
2-3 m at the back, raw concrete, its street face vacant lock-up shops (`podShops`) with the lobbies at the cores, its roof
behind a parapet. Since HM9a2a it runs 2-3 m past each end (below).

**The crown** (levels 0-1): a plant room joining the cores' overruns under a slab cantilevered `crownOut` all round, over a
point's shaft too (`home_block_crown`, `BLK_CROWN_H`).

**Rules** (validate, tagged): height at most 6 times the depth (`BLK_HEIGHT_DEPTH`, repair: lower); steps; the deck run on
deck access; piers and cantilevers; the terrace's top; the podium in the plot. Levels: 1 drops stepping, the podium and the
terraced form, 2 plain, 3 HM8's simplest (a point stays a point). Storeys to 20 (`BLK_MAX_STOREYS`): the far rhythm's storeys
take a fifth bit (`HOUSE_AUX_STOREYS_TOP`), blocks' lengths count 2 dm and plinths 4 cm (house_surf.h, house.glsl).

**Siting** (plots.c): `city_estate_blocks` takes `fill_estate`'s slab estates (0.82 of estates laid with blocks in the
12-city survey); a row by 13.9's mix; storeys by the estate's density. Suburbs: 13.9's 0.05 cut to a third (0.017 of street sides, as HM8's
flats), in the ring's inner part, 10 storeys at most (one in the survey's 12 cities; kept, the user).

**Checks**: `home_lab --blocks 400`: 99.8% at level 0, nothing invalid, z-fighting or over budget; 10,180 near triangles a
brutalist block (33,490 at most) against HM8 flats' 14,113. `city_test --home blocks 12 2`: 798 estate blocks, 1,372
sections, 11.4 storeys on average, 20 at most; forms deck 37%, pilotis 25%, terraced 12%, point 26%, podium 20%, stepped
5%; every block chunk's homes layer within the chunk cap. Frame: the city pass 0.1-0.9 ms over HEAD in the same views.

## Brutalist blocks: mitred facets and the horseshoe (HM9a2a)

A faceted block is a chain of **facets**, each a brutalist block of one section in a row and frame of its own, so every
layer already handles it; neighbours meet on the bisector of their angle. Serves A27 (Pearl Bank: flats facing out,
corridors facing the court, lift towers over the roof) and the HM9a1 board's podium round the ends. The user's answers
(2026-12-15): HM9a2 split by form (this the horseshoe, HM9a2b the ring with knuckle towers, below); access in the court; rare,
about one brutalist estate in twenty. Board signed off as built (2026-12-15): seven broad facets rather than a round drum,
always seven, the far shell's 196 triangles a facet, the mouth's facets end-on to the street.

**The chain** (`HomePlot`: `facet` 1.., `nfacet`, `chain`, `mit[2]`, `mitBack`, `body`, the centre `ccx, ccz` and annulus
`cr0..cr1` over `ca0 + cspan`; `HBlock`: the same and `look`). `mit[e]` is the tan of end e's half-angle (0: a free square end;
`home_block_joined`); `mitBack`: the long face is the back. Every facet makes the chain's choices (the builder's random numbers
the chain's) and `HBlock.look`, the chain's seed, sets patterns, end windows, finish and upkeep, so floors, galleries and
finishes meet; owners' kit stays each facet's own. `home_block_run(g, z, &x0, &x1)` is the main's run at depth z (the short
face loses `D tan` at each joined end); `home_block_in_run` keeps a placement on it.

**The horseshoe** (home_block.c `home_block_horseshoe`, form `BRF_HORSESHOE`): 6-8 facets tried, the first that passes wins,
and on the rules that is always seven: at most 60 degrees at a joint, the gallery's depth inside the mitre (tan x (body +
1.9) within two bays less 0.3 m), the short face three bays at least, the court 14 m across and the mouth 12 m at least, the
whole within the lot's reach. A facet is a two-bay core with two bays of flats either side (17-20 m on the outer face),
10-11.5 m deep (four bays at least), 12-20 storeys by the chain's seed (none where a cap is under 12), wrapping 250-280
degrees round the court. Galleries every storey
face the court with a lobby at each core; the outer face the flats' (loggias three in five, or steel-railed strips), with
sunshades; no crown; service towers (`BLK_HS_TOWER`, 4.6 m over the roof with a parapet round) on the second, fourth and
sixth facets. Levels 1-2 drop the towers and balconies; level 3 keeps the galleries at the chain's depth. Validate: each
mitre at most 30 degrees, every core within the run at the short face and the gallery's edge (0.3 m clear), the short face
a core and a bay at least.

**Through the layers.** Shell, near and far: one pass at the end (`mitre_solids`) swaps an end plane at a joined end for the
mitre plane and clips solids crossing it with a faceless plane, so bodies, bands, galleries, decks, parapets and roofs turn
the corner. Nothing on a joined end (end windows, C8's corners, end bands, parapets across it, galleries' end upstands);
windows, stair windows, doors and hoods kept to the run; balconies clipped to it (0.15 m clear, dropped under 1 m). Kit and
lived-in: the decks, the gas run, downpipes, cables and drops, streaks and gallery lamps kept to the run. Ground: the chain
stands at one height, the highest ground over its annulus (homes.c `row_bases`, 37 angles by 3 radii). Walker: a facet's
main its trapezoid. Proxies: the house prism tapered by its mitres (proxy.vert `prismCorner`: rise -1 tapers both ends, -2
the -x end, -3 the +x end; inset the taper, positive where it narrows the prism's -z side).

**Siting** (plots.c `lay_horseshoe`): an estate's first brutalist row tries it by the scheme's draw (`EST_HORSE` 0.20; under
half fit, so one estate in twenty: 57 of 1,128 in the survey), centred along the row, its mouth to the row's front, where the
band and the lot (seven slices, 4 m margins) hold it; one that fails is laid as an ordinary line. Each facet is its own row;
rows after it continue behind. Its ground: the court paved, an `EP_COURT` piece (its outline `EstateGround.cv`, convex and
anticlockwise in u, v; `city_estate_piece_poly` gives either outline), closed across the mouth; a 3.6 m path from the mouth
to the row's front (`EST_MOUTHW`), bollards across it on a first row; no forecourts or lobby paths of the facets' own; yards
(grass) behind each facet only, bin stores behind.

**The podium round the ends**: a line's podium runs `podE` 2-3 m past each end of its slab (plots.c `BLine.podE`), its end
pieces and parapet round (home_shell_block.c), the line's gaps and the estate's blocks (`EBlk`) widened by it so the aprons
run along its ends; the yards' extents with it.

**Checks**: `home_lab --horseshoe [SEEDS] [OUT]` (choices alike across a chain, validate, the joints closed at three depths,
z-fighting within facets and across joints, determinism, triangles) and `--horseshoeview SEED OUT YAW [PITCH [kit|far]]`;
200 chains: all seven facets at level 0, towers on 43% of facets, loggias on 61% of chains, 151 near triangles a flat (163
at most; a point's 179), 1,375 far a chain. `home_lab --blocks 400` unchanged (by form near a flat: point 179, deck slab 204,
pilotis 214, terraced 136). `city_test --home blocks` (24 rays): 0 failures; each horseshoe one court piece, every joint
closed, every lobby opening into the court, every facet's proxy corners (a C copy of `prismCorner`) on its trapezoid within
5 cm. `--horseshoe` forces every estate's first brutalist row (as the game's `--home-horseshoe`): 443 horseshoes, all
passing. `city_test --home at X Z` lists the estate pieces and regions over a point; the z-fight scan skips slivers under a
millimetre wide. Frame (RTX 4080 SUPER, 1600x900): 2.7-5.4 ms in the street and the court, 7.7-9.0 ms from 60 m up.

## Brutalist blocks: the ring with knuckle towers (HM9a2b)

Serves A13 (Rozzol Melara: a quadrilateral of deck-access slabs round a large court, stair and service towers proud of the
outer faces and over the roof, tall openings through its foot). The user's answers (2026-12-15, at HM9a2's start): knuckle
towers at the ring's angles, doubling as A13's service towers; the ring shares the horseshoe's draw (about one brutalist
estate in twenty between them). At the board (2026-12-15): one height all round, as built; A13's service shafts up the outer
faces; the gates as built; more in the court: a car park in its middle with grass round it, a road in through the street gate.

**The ring** (home_block.c `home_block_ring`, form `BRF_RING`): four sides round a rectangular court, square to the estate's
row, each its own graph and frame as a horseshoe's facet (x along it anticlockwise, z out from the court; `facet` 1-4,
`nfacet` 4, the chain's seed for every choice). The long sides (the street's and the back) two sections, the short one or
two; sections of six or eight bays (the chain's); 8-13 storeys; 11-13 m deep. The court side is each side's front: decks
every second storey (section 13.6's deck slab), a lobby at each core; the outer face the flats' (deep loggias, sunshades); no
crown. Rules: the court (between the decks' edges) at least 24 m across both ways and 0.8 of the height; a side's deck run
at most 60 m (so the long sides are two sections). Levels 1-2 drop the loggias.

**Knuckle towers**: a side's last plot carries its tower past its main (`HomePlot.knuckle`, `HBlock.knK`): an `HWING_STAIR`
volume from the court's corner at the decks' edge to `knOut` (1.2-2.0 m) proud of both slabs' outer faces, so K = decks +
depth + knOut square (15-17 m), `BLK_KN_OVER` (4.2 m) over the parapet. Closed raw concrete (home_shell_block.c
`add_knuckle`): a door from each deck on the two faces the decks end on and onto the court at the foot; a slit a storey up
each outer face between two fins from the first floor to the coping; a coping round the roof. The sides' ends **butt** on
the towers (`HBlock.butt`; `home_block_joined` counts a butt as joined): no end wall, windows, bands or parapet across them,
and `mitre_solids` leaves them be. Its openings stand past the main's run (`Ctx.offRun`). Far: the tower whole, as B9's.

**Service shafts** (the board's): an `HWING_SHAFT` volume up the outer face at each core (home_block.c, after the knuckle),
2.6-3.4 m wide (the core's width at most, so no balcony meets it), as proud as the knuckles (`knOut`), `BLK_RS_OVER` (2.4 m)
over the parapet. Blank concrete (home_shell_block.c `add_ring_shafts`): open into the main below the parapet (its box 2 cm
into the main, the volume flush), closed over it, a steel door at the foot, a coping round the top. Far: the generic wing box.

**Gates**: each long side opens a gate between its two sections (`gateX0..gateX1`, two bays, `gateK` two storeys): the
bodies' ground and first storeys left out over it (near and far), a soffit under the second floor, the passage walled either
side; balconies kept off its bays; the walker's outline split round it. The back gate a flagged path (`HE_PATH`, a site a
section) from the outer face out through the yard to the plot's back; the street gate a road's (`HomePlot.gate` 2,
`HBlock.gateRoad`): no path of its own, its span behind the side left bare by the yards (yards.c), the estate's aisle there.

**Siting** (plots.c `lay_ring`): when an estate's first brutalist row draws a faceted block (`EST_HORSE`), a ring or a
horseshoe half and half, the other tried where the first does not fit; a ring only where that row is the estate's first, on
the street (its road comes in through the street gate), a horseshoe otherwise. The ring is centred along the row, its street
side's plot 1.4 m in from the row's front, 4 m clear of the lot's sides; each side its own row, rows after it continue
behind. Its ground: an apron (`EP_PATH`) along each court face (the decks' band and 1.5 m past), the street side's either
side of the road; the road an `EP_AISLE` the gate's width from over the lot's edge (its mouth a crossover, `city_estate_mouths`)
through the yard and the gate into the court; a car park on it in the court's middle, 4 m of grass at either end and 2.5 m
at least either side: bays (`EP_BAYS`) both sides of the aisle, an island a bay long every 7-9 with a lamp in every other
(the sides by turns; a short one a lamp a side on the grass), kerbed at their backs and ends and along the aisle's grass
edges, a 1.5 m turning head; a worn path on from the aisle's end to the far gate, its passage paved. The rest of the court the
estate's lawn; the sides lay no forecourts of their own, their yards behind.

**Checks**: `home_lab --ring [SEEDS] [OUT]` (sides alike, validate, each corner closed at the decks' edge and the outer face,
the towers knOut proud, gates on the long sides only, z-fighting within sides and across corners, determinism, triangles)
and `--ringview SEED OUT YAW [PITCH [kit|far]]`: 200 rings, all sides at level 0, 2x2 sections 185, 2x1 15; 132 near triangles
a flat (141 at most), 670 far a ring. `city_test --home blocks` (12 rays): 0 failures; 12 rings and 31 horseshoes in 788
estates (one in 18); `--ring` forces every estate's first row a ring where it fits (the game's `--home-ring`, with
`--home-block brutalist`): 178 rings, every corner closed, every lobby on an apron, every gate open (the street gate's aisle
out over the lot's edge, the back gate's path), a shaft at every core (1,400), 19.3 bays a ring. `city_test --zfight X Z R
brutalist ring` and `--home at X Z brutalist ring` force them too; the scan over two rings found only the litter on the lots
and the lamp columns' own coplanar caps, both older than the ring. Frame (RTX 4080 SUPER, 1600x900): 3.9-6.6 ms at the gates,
in the courts and the car park, round the corners; 5.6 ms from the first board's aerial, as before the shafts.

## Brutalist blocks: the concrete and the kit (HM9a3)

Serves F12 (smooth fair-faced concrete, tie holes in a grid), F13/F14 (bush-hammered, the aggregate out), F1 (Golden Lane's
red and orange spandrels), F3 (the Barbican's planted gallery fronts), C4/C5 (round piers and their heads), B2/B4 (heavy deck
fronts), S6 (the point block's stair behind its pierced screen), G1 (Tbilisi's owners' rooms on steel frames), G3
(Aylesbury's painted slogans) and G8 (Sakaide's tanks). The user's answers (2026-12-20, at the start): one milestone; the
concretes by part (F12's cast on the walls and slab faces, F13's bush-hammered on the piers, columns, podium and towers); F1's
spandrels on about one block in six, whole estates matching; S6's screen as drawn, lit from behind at night.

**The concretes**: two ambientCG sets, `house_concrete_cast` (Concrete036, dark and mottled) and `house_concrete_bush`
(Concrete037, struck to its aggregate), chosen by flags on `HW_CONCRETE`'s colour (house_surf.h `HWC_CAST`, `HWC_BUSH`,
`HWC_ENAMEL`; `HWC_HEX` stays Japan's hexagons). Cast: the shader draws the formwork over it (1.8 x 0.9 m panels, a fine
joint, six tie holes a panel as dark dimples with their normals into the hole, each pour its own tone). Bush-hammered: no
joints. A brutalist block's frame and concrete bodies are cast; its pilotis' piers, void-deck columns, podium and its stair,
deck, knuckle and service towers and shafts bush-hammered. The brick quarter keeps its brick between a cast frame. Far shells
and proxies keep the palette colour. F14's smooth arrises were left out (a sharp edge reads the same from the street).

**Spandrels (F1)**: one scheme in six (the estate's hash, so an estate matches), levels 0-1 only: an enamelled panel under
every flat's window on both long faces (not the decks' or galleries' small windows), from just over the floor to the sill,
the window's width and 0.1 m each side, 3 cm proud, vermilion or orange a scheme (`H_SPANDREL`), glossy, sooted as every
painted colour.

**Heavy kit** (home_shell_block.c): the pilotis' octagonal piers flare to 1.6 times their width over their top 0.45 m under a
square cap 0.25 m deep (the plan's 0.7 m flare looked top-heavy on the 3 m storey); the void decks' columns 0.6 m square;
brutalist deck and gallery fronts 0.22 m thick (`BLK_BRUT_FRONT`) with a downstand beam 0.35 m under the slab's edge and a
drip coping 4 cm proud (`BLK_BRUT_DRIP`); deep fins (0.2 x 0.7 m) on every second bay line of a deck slab's or terrace's back
where it has no loggias, the first floor to the parapet. **S6's screen**: the point's shaft opens a tall mouth on its outer
face from the first floor to 0.9 m under its top, 0.4 m of concrete each side, the kit's star breeze blocks in it
(`hr_breeze` kind 2) and the glazed stair behind, lit at night (`home_block_shaft_mouth`).

**Owners' rooms on steel frames (G1)** (home_block_kit.c `frames_plan`, `frames`): the CEE, MENA, LAT, SAS and SSA kits,
on a share of brutalist blocks that grows as upkeep falls (0.65 times 0.6, 1.2 or 1.8 by kept, tired or run-down: a block in
four there), never at the lean level, on setbacks or terraces. One to three stacks, each a bay pair on the back between the
fins (clear of cores and back balconies) or a blank free end (no end windows, not joined, butted or under a tower, no stair
there). A stack: two steel columns 0.14 m from the ground (from the podium's roof where it stands over one), beams 0.2 m at
each floor, 2.0-2.4 m out, two to six storeys from the first or second. Each storey an owner's room (the kit's boxed
enclosure: sheet sides, a window across the front, a lean-to sheet roof on the top room) or an open deck with a rail and the
owner's door through the wall. Windows, condensers and risers keep off the stacks; the stack's footprint is taken in the
dressing's occupancy list.

**Slogans (G3)** (home_block_lived.c `hs_block_slogan`, home_shell.c `slogan_face`, house.glsl `houseSlogan`): a brutalist
block in five whose ground storey is not a void deck: on an end wall (the podium's when there is one) clear of every opening
and of anything standing before it, one or two centred ragged lines up to 7.5 m wide, letters 0.4 m tall, in the city's
pseudo-Latin capitals (twenty stroke glyphs in words of two to seven, each letter jittered and turned; no real text, as
every sign in the city), roller-painted in cream or white emulsion, faded by age, a bulkhead 0.3 m over it (lit at night).
The dressing records it; the shell lays a tag face over it on the wall (12 mm proud, as the graffiti's, `HOUSE_SLOGAN_TAG`
in the tag over its corner, its width and lines in the weight) and the shader paints it over the concrete. A plate in the
kit was tried first: the kit's depth prepass ignores `discard`, so its cut-out showed black.

**Planted fronts (F3)**: a scheme in three plants its decks' fronts: on each two-bay length of a deck's coping, by upkeep
(0.45, 0.35, 0.2 of them), a trough with a trailing plant over the front (the snag's rule: the trailing cards only).
**Tanks (G8)**: every region's brutalist roofs carry their tanks already (HM8b2), checked. G8's planted landings have no
place: brutalist access is decks, galleries or walk-up cores, so there are no outside landings.

**Checks**: `home_lab --blocks` prints a brutalist line per kit (frames, slogans and those with no room, troughs, spandrels,
planted schemes) and repeats it with every extra forced; `--blockview ... EXTRAS` forces them (`BLX_*` mask), as the game's
`--home-extras N`, `city_test --zfight ... extras[N]` and `--home at ... extras`. Over 160 blocks a kit, 0 failures, no
section over its budget: frames on 24% of blocks in the G1 kits (0.42 stacks a block), none elsewhere; slogans 0.12-0.14 a
block; 1.5 troughs a block; spandrels on 16% of blocks, planting on 31% of schemes. Every recorded slogan reached its wall.
The z-fight scan over three brutalist sites with every extra forced finds no group the same scan at HEAD does not (the
frames' rooms first stacked their sheets in each other's cappings: lifted 5 mm, the side sheets held 3 cm inside the beams).
Frame (RTX 4080 SUPER, 1600x900, CEE kit, every extra forced): 3.7-7.1 ms over the views, by day, dusk and night.

## Brutalist blocks: the slab with a detached service tower (HM9b1)

Serves A1, D1, D2 (Trellick: the slab, its service tower standing clear of the slab's end, bridges every third storey, the
boiler house's glazed crown cantilevered off the tower, staggered stair slits) and B10 (under the bridges: deep closed concrete
beams, a window in each side). The user's answers (2026-12-20, at HM9b's start): a new form with internal corridors every
third storey; 18-26 storeys for this form only; Trellick's crown and Genex's (D6's round ribbed shaft and drum crown, HM9b2);
about one estate in ten, on its first row facing the street.

**The form** (home_block.c, `BRF_SERVICE`; never a line's own draw): two or three sections (section 13.6's 60 m at most),
13.5-15 m deep, raw cast concrete, no podium, no crown on the slab. `BLK_MAX_STOREYS` is 26 (the arrays' size and this form's
cap), `BLK_BRUT_STOREYS` 20 every other brutalist form's. **Corridors** run inside the front at storeys 2, 5, 8 ...
(`home_block_corridors`): each serves the storeys either side (Trellick's split levels), so a slab whose top two storeys would
stand over the last corridor is lowered one (repair and rule `corridor`). The cores stay every block's (stair, lift, a lobby
at each foot), so section 13.5's escape and lift rules hold unchanged. On the front a corridor storey is a ribbon of high
windows across every flat's bay (sill 1.3 m, traced as a lift lobby: doors along its back, lit at night); the flats' storeys
carry loggias (C10's, 1.4-1.8 m) on both faces, none on the front at a corridor storey. Levels 1-2 drop the loggias; level 3
keeps the form.

**The tower** (`HWING_SERVICE`, a wing of its own past the main's end `svcEnd`): `home_block_svc` makes it from the row's
seed (`HomePlot.chain`): a gap of 3.6-5.0 m, 6.5-8.0 m along the slab, 7.0-8.5 m across, flush with the front (the corridors'
side), the crown 2.4-3.2 m out; the end section's plot carries that room (`HomePlot.svc`, `HBlock.svcK`), the main gives it
back. Its top `BLK_SVC_TOP` (8.3 m) over the slab's roof deck. Bush-hammered (home_shell_block.c `add_service`): two columns
of stair slits (0.32 x 1.15 m) on its front and back, staggered half a storey (D2's), one up its outer face under the crown,
the stair traced behind and lit at night; its foot the block's main entrance (the lift lobby glazed on the front, a canopy,
steps, a flagged path from the street: an `HE_PATH` site); three aerials on its roof (the kit's yagi and cross, half again
the houses' size). **Bridges** at every corridor storey: closed boxes from the main's end wall to the tower's inner face,
`BLK_SVC_BRIDGE_W` (2.6 m) wide centred `BLK_SVC_CORR` (1.6 m) in from the front, from 0.45 m under the floor to 0.1 m over
the next, a window band on each side (lit as a hall), a soffit under; shell solids only, so the walker passes under them.
The end wall facing the tower is blank (`home_block_svc_end`: no end windows, owners' frames or slogans). **The crown** (the
boiler house): off the outer face, the tower's width and 0.3 m either side, its underside `BLK_SVC_CROWN_Y` (1.0 m) over the
roof deck: a closed base 1.4 m, a room glazed 3.0 m on its three outer faces between concrete mullions (lit as a hall), a slab
0.5 m over, proud 0.15 m. Far: the tower a blank box, each bridge and the crown a box; the proxy a prism for the tower.

**Siting** (plots.c `lay_service`): `EST_SERVICE` (0.10) of estates laid with blocks draw it for their first row (the
scheme's draw), which becomes brutalist: the service slab at the row's end its tower faces (the tower outward), the rest of the
row a brutalist line capped at 12 storeys (Trellick's low wing) in the slab's forecourt and depth where 16 m or more remain,
9-15 m between; alone and centred where they do not. Storeys 18-26 (the estate's density weighting a quarter). Where the slab
does not fit, the row is laid as a brutalist line in the same depth and forecourt, without a podium. The horseshoe and ring
draws skip that estate.

**Checks**: rules `svc` (the tower present, at least 3 m clear of the end wall, the bridges on its face, the crown inside the
plot, the tower over the parapet, 17-26 storeys) and `corridor`. `city_test --home blocks` (12 rays): 0 failures; 61 service
slabs in 581 estates (one in 9.5), 21.0 storeys mean, 6.8 bridges a slab. `--service` forces every estate's first row
(`city_test --zfight ... service`, `--home at X Z service`, the game's `--home-service`): 538 slabs, every one with its tower,
every storey within one of a corridor, 0 failures; gap 4.3 m mean, the tower 7.3 m over the parapet. The z-fight scan over a
tower, its bridges and crown found none on them (only the older ground layers' litter). The survey prints `svc_*` views.

## Brutalist blocks: Genex's tower (HM9b2)

Serves D6 (Genex: the round shaft cast in lifts, the column of portholes up it, the drum over the bridge). The user's answers
(2026-12-20, at HM9b2's start): a variant of HM9b1's tower, not a form of its own (the same `BRF_SERVICE` slab, corridors and
bridges); half the service slabs by seed, everywhere; round portholes; the drum glazed and lit.

**The make** (home_block.c `home_block_svc`): `HSvc.genex` from the row's seed (0.5; `home_block_svc_force` for the harness),
kept as `HBlock.svcGenex`. The shaft is square in plan, its diameter the make's 6.5-8.0 m, flush with the front; the drum
reaches `svcOut` round it, at most the gap less 1 m (so it never comes within 1 m of the slab's end wall) and at most the
forecourt less 0.3 m (`home_block_svc_porch` gives the porch: 1.6 m proud, less on a shallow forecourt, none under 0.8 m).

**The shell** (home_shell_block.c `add_genex`): the shaft a stack of 20-sided bands, the ground storey one band and two a
storey above (D6's lifts, about 1.4 m), each 0.06 m wider at its foot than its head (the lifts' ledges, read as ribs), on up
to the tower's top 2.4 m over the drum, bush-hammered as Trellick's tower. **Portholes** (0.62 m: `hs_opening_round`, the
opening code's sixteen-sided round, pointed kind 3) in the front facet at each storey's lower half and the back facet at its
upper half (D2's stagger, D6's single column), one in the outer facet at each lower half under the drum, the stair traced
behind and lit at night; none behind the drum. **The porch** at the foot: 3.2 m wide (`BLK_SVC_PORCH_W`), flat-fronted, the
lift lobby glazed across it, a canopy, steps; the street's path ends at its front. **Bridges** as HM9b1's (`svc_bridges`,
shared), run into the shaft to the circle's chord at their nearer edge; each side's window band stops 0.4 m short of the
circle on its own face. **The drum** at the boiler house's levels: a closed frustum flaring from the shaft to the drum over
1.4 m (bush-hammered), a 20-sided glazed band 3.0 m tall, a pane a facet between 0.4 m concrete mullions (lit as a hall), a
slab 0.5 m over, 0.15 m proud and coped; the shaft's stub over it capped, its three aerials inside the cap.
**Far:** the shaft and the drum eight-sided prisms, the bridges as HM9b1's. The proxy keeps the wing's square prism.
**Collision:** the shaft an octagon (three quads: homes.c `block_outlines`), the porch its box.

**Checks**: rule `svc` adds the drum clear of the end wall by 1 m, inside the street line, the shaft square. `city_test
--home blocks`: 29 Genex towers of 61 service slabs, 0 failures; `--service` 269 of 538; `--service --genex` (also
`--trellick`; `genex` and `trellick` for `--zfight` and `--home at`; the game's `--home-genex`, `--home-trellick`) 538, 0
failures, the shaft 7.3 m across, the drum 2.8 m out, the porch 1.6 m. The z-fight scan round a forced Genex tower finds the
same 2,375 pairs as round Trellick's in the same place (the ground's and props'; none on the tower). Triangles (the survey's,
past the slab's end wall: tower, bridges and crown): Genex near 9,505 (most 11,167), far 233; Trellick near 1,950, far 115.
The survey's `svc_up` (from the foot, D6's view) and `svc_crown` (level with the crown) join HM9b1's `svc_*` views.

## North America's retrofits to their sheets (HM10)

**Not signed off:** the user judged HM10's board (2026-12-20) short of the sheets. It is committed as built, the base for
HM10b, which replaces these generic retrofits on the three styles with one design per panel (the plan's section "HM10b").

Serves the North American sheets' retrofits as the user's critique of HM5n3b2 put them (2026-12-06): colonial 2 (the screen
tower), 3 (the rubble tower), 6; triple-decker 2 (the concrete stack), 6 (the stair-and-screen tower); craftsman 2 and 6 (the
framed box, the pergola). The user's answers (2026-12-20): one milestone; a heavier breeze block on the towers only; the
pergola on the craftsman's framed box, "a deck, posts, slats, lights, a rail", no planter, and no plantings the user has not
approved (the tower's trough and vine and the stack's troughs, from the user's own HM10 list, put to the board).

**The solid towers** (`place_tower`, home_shell_ins.c `add_tower_solid`): 2.6-3.4 m wide (`TOWER_W0`, `TOWER_W1`; were
2.0-2.8). Where a wide one won't fit, each bay is tried narrower in 0.3 m steps to 2.4 m (`TOWER_W_LEAST`) and slid up to
0.7 m either way, which keeps the found shares at HEAD's (colonial 0.61, triple-decker 0.69). Their concrete is **precast
panels** (`HWC_PRECAST`, house.glsl): 1.5 m by 1.2 m, a dark 25 mm V-joint bevelled in the normal, each panel its own tone,
and streaks run down from the joints by upkeep. The screen is **the heavier block** (`PMK_R_BREEZE_TOWER`): a 1 m panel of
four 0.5 m blocks, 0.2 m deep, 70 mm webs, a pierced cross in each, 15 mm set back. The kit's 0.4 m blocks stay everywhere
else. **A cast canopy** over the door (`home_tower_canopy`): 0.16 m thick, the door's width and 0.3 m each side, out up to
1 m as the yard allows (0.6 m at least), with a downlight under it; on 0.81 of the colonial's solid towers and 0.92 of the
triple-decker's. **A trough and a vine** at the foot (the kit's `r_trough`, a clematis or ivy card up the face) on about half,
none on a lean dressing. **Against a gable** a tower that doesn't rise past the roof stops a storey over the eaves
(`home_insert_span`), not at the apex.

**The rubble tower as colonial panel 3** (`home_tower_rubble`): the rubble shaft rises to the top floor's floor. There a glass
room stands on a cast slab, 1.0-1.2 m proud of the shaft (`home_tower_lip`), its roof slab at the eaves, with black steel
posts. The stone runs on up beside the room as a stack 1.1-1.4 m wide (its side by seed) to the tower's top, capped. There
is no deck. A one-storey house's rubble tower becomes a screen tower (panel 3's needs a floor to stand the room on).

**The craftsman's framed box** (`home_box_framed`: a glass box at least 1.6 m wide, 1.6-2.2 m deep): a cast frame 0.3 m
thick round its front, sides, top and foot (`add_framed`), the glass set 0.15 m in, the frame's colour one of four concretes
(`home_box_frame_col`). A louvred panel (`r_louvre_door`, stretched) closes 0.34-0.5 of the opening at one end. **The
pergola** (`home_box_pergola`) stands on the box's top where the box is the top storey's under a pitched roof and its top
reaches 1 m or more clear of the eaves' line. It is free-standing over the deck's front, not run into the slope: the kit's
`h_pergola` beams and slats on four posts, 2.4 m high, downlights under it and a rail on its three open sides. There is no
planter. 77 framed boxes in the survey, 0.34 with a pergola.

**The concrete porch stack** (one triple-decker stack in five, as built): slab edges 0.3 m (`STACK_SLAB_C`; the timber
stacks' stay 0.22) on the decks and the roof. Its concrete is the dark grey cast in forms (`STACK_CONC` 0x2C: `HWC_CAST` with
`HWC_PRECAST`, a pair no block uses), sooted, with runs down from each deck by upkeep. A cast trough stands behind the
precast balustrade on about three upper decks in five (three in ten run-down, none lean), its trailing cards over the coping.

**The glass stair tower's one stair:** each of its three faces is a pane of its own. The finish byte carries
`HOUSE_STAIR_TOWER`, the face (front, left, right) and the tower's other measure (bits 2-5). house.glsl `houseStairwell`
traces the one stair in the tower's frame from whichever face, with the flights sized to the tower's depth. homes.c swaps
left and right in a mirrored row.

**The budget:** a unit still over 230 after the lean dressing is dressed leaner again (lean 2): no sills on its back and sides,
no shutters from its fourth storey up. The 14 rows of big detached houses over it (rowhouse, Georgian, townhouse, villa) are
now within it.

**Checks:** home_lab 10,000: ok, 0 rows over budget (14 at HEAD), 0 z-fighting; detached near 1,082.8 triangles a house,
far 62.3 (budget 64). `city_test --zfight` round a triple-decker tower, a colonial tower and a craftsman box (styles
forced) finds the ground's, litter's and props' pairs alone, none on a precast or framed surface. pmodel rules: the
tower's block 300 triangles at every level (its budget). home_lab `--find detached tripledecker stackconc N` lists rows with
a concrete stack.

## North America's retrofit panels: the contract and the harness (HM10b0)

HM10b replaces the generic retrofits on the triple-decker, the colonial and the craftsman with one design per panel of their
sheets (the plan's section "HM10b"). HM10b0 builds what every later step is checked with.

**The contract:** `docs/residential-panels-na.md`, every visible feature of each of the fifteen retrofit panels (and the
three hosts) as a numbered list with its proportions (planting out of this pass, unlisted), the shared kit marked, the panels'
cameras and the pipework counts by style. Each design's board ticks its list item by item. The user confirmed the lists
on 2026-12-21 with corrections (the inventory's head lists them).

**The designs' table** (`src/gen/home_design.c`, `HDesign`): one entry a panel, 1-6 of each sheet: its name, the stand-in
that carries it until HM10b2-b4 build it (the generic kinds, makes, frame shapes and flags HM5n3b1 and HM10 mapped each
panel to), the side its signature stands on as the panel draws it (`hand`), and the panel's camera: the eye's height, its
bearing off the front and the side it stands to, the horizontal field, the horizon's place down the frame, and where the
house sits in the frame (its middle, the share of the width it fills, the roof line's place). The cameras were measured off
the panels by the vanishing points of their horizontal lines (good to about 15%: the sheets are drawings).

**The harness:**
- `home_design_force(D)` puts design D on every house of its style that can take it: `draw_plans` gives each unit the
  design's kinds where they fit and nothing else; `place`/`place_m`/`tower_face` take its face, frame shape, centring,
  screen and rubble; `home_stack_concrete` its stack. With none forced nothing changes (the draws are made in the same order).
- `city_test --home --design STYLE N` forces it on the slice, counts the houses that carry it (some or all of its kinds)
  and prints a `home_panel` view: the house nearest the slice carrying all its kinds, standing alone as the panels' do and
  the panel's way round, seen from the panel's bearing and eye as far off as the street allows (the eye on the street, in
  no lot, 1.6 m clear of everything, its sight lines to the front clear of the collision, the lamp columns and the street's
  thin posts), the field widened to frame the house as the panel does: `--cam X Z YAW 0 EYE --fov FOVY --crop X Y W H`.
  `city_home_fronts` gives it each house's front, box, height, unit count, design and hand.
- The game: `--home-design STYLE N` forces it (the city and the harness pick the same houses), `--fov DEG` sets the vertical
  field.
- `home_lab --panel STYLE N OUT.png [SEED]` renders the first detached row carrying the design the panel's way round from
  the panel's own camera (`home_design_box`, `home_design_distance`, `home_design_camera`: the whole house in frame at the
  panel's field, the roof line no higher than the panel's), with nothing in the way.
- `python tools/panel_capture.py LABEL` runs all eighteen: each row the panel | noon | dusk | rainy night (the frame cut
  out at the panel's horizon) | the lab's render, in `build/home/LABEL/panel_STYLE_N.png`.

The panels' cameras stand 25-40 m off with 22-30° fields; the game's streets give 12-28 m, so the game's views widen the
field (35-60°) and the lab's render is the like-for-like one.

## North America's service runs (HM10b1)

North America's houses no longer get the thin risers (`risers`; every other region keeps them). Instead a **service run**
(`service_run`, home_retrofit.c) takes a bundle of steel pipes from the ground up a wall, over the eaves or parapet and onto
the roof, as the sheets draw them.

**Shares** (a unit's, the panels' counts in docs/residential-panels-na.md): triple-decker 1, colonial 5/6, Spanish 4/6,
brownstone 4/6, craftsman 3/6, mid-century 1/6. Measured over the lab's 10,000 rows (detached): triple-decker 1.00, colonial
0.69, brownstone 0.67, Spanish 0.51, craftsman 0.51, mid-century 0.18. Terraces fall short where a unit has no free wall.

**The bundle** (`bundle_of`): 3-4 pipes on a triple-decker, 2-3 on a craftsman or mid-century, otherwise 2-4, one fewer on a
lean dressing. The largest is 200-300 mm across on a triple-decker or brownstone (150-220 mm on the others) and stands
outermost at the corner. The rest are 90-160 mm. They stand side by side 50 mm apart, each off the wall at its clip's
reach.

**Where it goes** (`service_run`):
- Where a tank stands on the unit's deck (not on a stand), the run first tries a side or the back abreast of the tank.
  There the largest pipe lines up with the tank or comes within a metre of it, and the place is kept only if that pipe
  reaches the tank.
- Otherwise it follows the sheets. A brownstone's run (and 2 in 5 triple-deckers') takes the front's corner third. Every
  other run takes the side wall on the viewer's right (3 in 4, else the left), from the front corner back every 0.2 m,
  between the windows. Then the other walls, the back last.
- Where that side wall stands within 2.5 m of its plot's edge, the street never sees into the slot beside it, so the
  front's corner third on that side comes first.
- A place must be clear of windows, doors and kit from the ground to 0.6 m under the wall's top. The cornice and eaves are
  left to the route.

**The route** (`run_route`):
- Up the wall. Where a soffit, verge or cornice overhangs, the bundle jogs out under it, each pipe far enough out for its
  two bends.
- Then in over the top:
  - into a pitched roof's slope;
  - onto a flat roof's deck, dropping just inside the parapet;
  - or, where neither is clear, into the wall under the soffit.
- On a deck the largest pipe goes on into the tank's side, between its legs and its lid. It may go straight in, in and
  then along, along the parapet's inner line, or along and then in (`tank`, recorded by `deck_tanks`).
- Every leg is checked clear of the shell's solids and the kit's occupancy, and each leg's box is taken.

**The modules** (pmodel_retrofit.c), each scaled with its pipe from the 40 mm steel pipe (`hr_pipe_big`, `hr_pipe_piece`):
- `r_elbow_sr`, a short-radius bend with collars. A straight stops 8 mm short of a bend, under its collar.
- `r_flange`, two plates and eight bolts: at the foot and then every 2.9 m, staggered pipe by pipe.
- Clips every 1.8 m (2.5 m lean), kept off the flanges.
- A valve on the largest pipe at 1.25 m.
- `r_cabinet`, a pump or meter cabinet: 0.56 x 0.78 x 0.30 m with a hood, louvres, a gauge window and a handle, beside the
  bundle at 0.45 m. A 70 mm branch runs into it from the nearest pipe.
- `r_jbox`, a junction box over the cabinet (not on a lean dressing).

**Cost**: 38 kit instances a run on a detached house, 44-46 in rows. No unit goes over its budget of 230 in the lab's
10,000 rows. The detached far budget is unchanged (62.3 of 64): the far shell carries no kit.

**Tanks**: runs reach a tank on 103 of 356 detached houses (10,000 rows), 200 of 724 semi-detached and 473 of
1,718 terraced units. That is most runs ending on a deck where an unstood tank stands.

**Checks**:
- `home_lab N` prints the runs, their ends, each style's share and the instances a run.
- `home_lab --panel` logs each run's wall and place. A forced design (`--design`, `--home-design`) gives every house of
  its style a run where its panel draws one and none where it doesn't, on the viewer's right (`run_forced`).
- `city_test --home --style S --runs` prints views of the nearest runs of each North American style from the street
  (`city_home_runs` gives each run's valve and its wall's way out). Back walls are left out.
- The z-fight scans round a colonial's and a triple-decker's runs find no pairs on the run's modules.

## The triple-decker's concrete front and drum (HM10b2a)

Panels 2 and 3 of the triple-decker sheet are built designs (`home_unit_design`; the lists in docs/residential-panels-na.md
are the contract). A detached triple-decker at levels 0-1 is retrofitted three in five, one of the sheet's designs 2-6 each,
evenly. Designs 2 and 3 build themselves. Designs 4 and 6 stand in as their tables' generic kinds until HM10b2b, and design 5
is the house as built. Measured over the lab's 10,000 rows: designs 2 0.122, 3 0.091, 4 0.096, 5 0.169, 6 0.104, none 0.418.

**The flat-roof conversion** (both, and HM10b2b's): the main's roof flat at the old wall plate, the top floor unchanged.

**Design 2, the concrete stack and front** (panel 2):
- The walls red-brown brick, the street faces (the main's front and the bay's three faces) in precast panels 1.2 x 0.9 m,
  window reveals and all. The bay rises as a block to the parapet's coping. Its windows are framed in the panels (0.5 m
  less than the face) and set 0.16 m deep. The panel's red brick spandrels up the bay's side were built and then dropped at
  the board (the user: they did not read right).
- The porch stack cast: slabs 0.35 m, square piers 0.4 m, a downlight under each slab between each pair of piers.
- Each upper deck's half nearer the bay is the kit's ring breeze blocks in a cast frame (0.95 m high, a 0.1 m cap; at least
  0.6 m of them). The upper flats' doors move to the other half, behind steel rails, as the panel has them. Every concrete
  stack has its blocks (38 of 38 in the lab).
- A steel rail round the stack's roof, one run with a post at each turn (`td_rail_path`; `hr_rail_open` draws a run without
  its end post where the next run's first post stands).
- A precast plant box (1.2 x 1.5 m) at the bay's front corner of the roof, set 1.4 m back so the run can come over the parapet
  in front of it.
- The service run at the front's corner on the bay's side, up the side wall's first metre (`home_td_run_side`). The side
  wall's windows keep 1.3 m off that corner (`TD2_RUN_CLEAR`), and the house's meter keeps off that wall (the bundle's cabinet
  is the meter). A side passage's gate on that side stands 1.7 m back.

**Design 3, the drum** (panel 3):
- The bay replaced by a drum (`HWING_DRUM`, `hs_td_drum_windows`): 0.45 of the front's width across, its middle on the front's
  line, 0.15 m past the side wall so the main's corner is inside it. It has 16 facets and a rubble base to the ground storey's
  sill, with a basement light. Each storey's ribbon glass is 0.1 m in under a nosing ring, with precast spandrel rings (0.35 of
  a storey). A clerestory band and a cap stand 1.1 m over the deck, with aerials on the cap.
- Walls in precast panels 1.5 x 1.2 m all round.
- The stack in steel: cast slabs 0.25 m, slim steel posts, steel rails, the roof slab cantilevered 0.5 m past the front and the
  free side, downlights under every slab.
- The main's roof upstand stays square under a steel rail, one run curved round the stack's corner, starting behind the crown
  pipe.
- The crown pipe (0.13 m in radius) comes round the drum's crown and down the angle between the drum and the side wall to the
  ground, flanged at each storey. A side passage's gate on that side stands 1.5 m back.
- A drum that does not fit falls back to design 2.
- The game's collision takes the drum as two crossed boxes (homes.c).

**Every house's canted bays**: each window's clear-space box stops at the bay's back line. A cant's box, square to the axes, had
reached into the main wall wherever the bay stands in from the main's corner, and that cant got no windows. With all three
faces glazed, the leanest dressing (lean 2) drops the cant lights' sills. An opening's reveals now take the finish of the wall
it is cut into, not the house's main one.

**Cost**: detached near 1,085.1 triangles a house (budget 1,090), far 62.3 (64); no unit over its kit budget of 230.

**Checks**: `home_lab N` prints the designs' shares, the drums built, the stacks with blocks, and the runs at the corner (10 of
10) and crown pipes (11 of 11). `home_lab --panel tripledecker 2|3` measures the proportions and fails out of range. TD2: deck
0.72, roof line 0.70, slabs 0.35, piers 0.40, blocks' share 0.35. TD3: drum 0.45, cap 1.10, spandrels 0.35, past the side 0.15,
slab 0.25, posts 0.13, cantilever 0.50. `city_test --zfight X Z R inst --design tripledecker N` scans a forced design. Neither
design's houses carry any pairs.

## The triple-decker's buttresses, cornice slab and tower (HM10b2b)

Panels 4, 5 and 6 are built designs too, so the sheet's five designs all build themselves. The house as built (panel 1) is
always gabled: HM5n2c's four-in-ten flat roof under a bracketed cornice is retired (the user, 2026-12-21), and the flat roof
with its bracketed cornice is design 5's alone. Measured over the lab's 10,000 rows: designs 2 0.125, 3 0.093, 4 0.088, 5
0.172, 6 0.095, none 0.427. Design 4 falls back to design 2 where its ground deck can't hold the stair. Rows the rules reject
are retried with fresh draws, and design 5 (the lightest) always passes, so it gains what 4 and 6 lose. Forced on the slice,
design 4 builds on 425 of the 435 detached triple-deckers, 5 on all of them, and 6 on 423.

**The buttresses** (`HTdButt`, `home_td_butts`): piers in precast, plumb across the front (x0 to x1 all the way up) and raked
towards the pavement alone. Each one's front is zf at the ground and zt at its top, `home_butt_front` between; its back is
2 cm into the main. This is the user's reading of the panels (2026-12-21): a buttress stands out from its wall and leans
nowhere else; the first build also leaned them along the front. The walk outlines, the yard's clutter and the bins keep off
their feet (homes.c, home_things.c).

**Design 4, the buttresses** (panel 4):
- The bay moves to the far corner: 0.30 of the front (1.9-2.4 m), 0.1 m in from the corner. It rises as a precast block to the
  parapet's coping with cast bands at each floor, and its windows are framed as design 2's are.
- Two buttresses flank the stack, both to the main's top, each one's front 1.2 m past the stack's slabs at its foot
  (`TD_BUTT_FOOT`, less where the front yard is short, 0.6 m clear of the street's line) and 0.15 m at its top. The inner one
  is 0.6 m across and stands against the bay, 2 cm into its side. The outer one stands at the stack's free corner, 0.3 m in
  from the stack's side, and runs out past the side wall as far as the side yard spares, up to 0.5 m across in all
  (`HVol.butt`).
- The inner buttress's cutouts (`HTdCut`, `home_td_cuts`), the panel's (the user marked them up, 2026-12-21): an opening
  through it at each storey, 0.3 m in from its raked front and from the main's front, from 0.1 m over each upper deck to
  0.1 m under the slab over it, so the slabs' ends stay whole and frame them. Their front edges rake with the buttress, and
  their reveals take its precast. The upper ones are filled with the kit's ring breeze blocks in its middle plane (the
  blocks run on into the concrete behind the raked edge). The ground's is the gap, open over the ground deck, with a
  black-painted iron rail (`hk_rail`) across it in the same plane and the front door seen through it. There is no wedge
  between the buttress and the bay: the first build had one, with its own breeze panels, porch and door.
- The stack cast (slabs 0.35 m). The decks span from buttress to buttress with one line of piers at the upper decks' middle,
  and the ground deck's stair stands between the buttresses with the front door behind it. The kit's timber balustrades sit
  between the cuts, a downlight under each slab between each pair of stops. The upper flats' doors are in the outer half.
- A steel rail along the stack's roof between the buttresses' tops, and round the main's deck from the inner buttress to the
  far corner and back.
- The solar canopy (`hr_solar_canopy`) is 2.4 m clear over the stack's roof. It runs from the stack's middle over the inner
  buttress's top and 0.6 m on over the bay's top (`TD4_CANOPY_BAY`): 0.47 of the front, the panel's about half. Its posts
  stand on the stack's roof and the buttress's top, with its back pair on the deck, and its corner over the bay is carried out
  with no post. Eight downlights are under its glass. They glow but light nothing: a unit's three lamps (homes.c
  `LAMPS_A_UNIT`) go to its door and its decks.
- A precast plant box and a steel tank on the roof. The run goes 2.2 m back down the far side (`TD_RUN_BACK`), clear of the
  side passage's gate.

**Design 5, the cornice slab** (panel 5), the lightest:
- The body, its shingle and the bay are kept. The main is flat under the kit's bracketed cornice at 1.3 times its size
  (`TD5_CORN_S`): 1.11 m tall, reaching 0.87 m, its top the parapet's, along the front and down the free sides. The bay's top
  and the stack's roof sit under its foot, the stack's 0.30 m under.
- The stack's posts are square panelled concrete piers, 0.42 m (`hs_td5_pier`: recessed panels between corner fillets, a base
  and a capital). The ground deck's piers stand on stone pedestals, with the kit's balustrades between the piers.
- A steel tank on the roof. The run goes 2.2 m back down the right side. Its pipes rise through the cornice slab, as the
  panel's pipes rise into its underside, and their clips and flanges stay under its foot. The risers run into the wall under
  the cornice's foot instead of over the parapet.

**Design 6, the tower** (panel 6):
- The tower is a wing (`HWING_TDTOWER`, `hs_td_tower`) in the bay's place. It is 0.36 of the front (2.2-2.8 m) and 0.15 m past
  the side wall where the side yard holds it. Its front is flush with the stack's, and it runs 1.2 m into the main. It rises
  2.6 m over the deck to a cap, as the stair to the roof, with a door onto the roof at its back. It is in precast panels, and
  the main's front behind the stack takes them too.
- The front door is in the tower's foot, set 0.9 m back in a reveal under a flat canopy with a downlight. The stoop, the path
  and the meter follow it. The stack's ground deck is railed across, with the ground flat's own door onto it.
- A breeze strip in the kit's star blocks runs up the tower's front from the first floor: 0.12 of the front, 0.25 m deep.
  Slits run up its front from the first floor and down its side.
- One buttress on the tower's side, from the ground to the stack's roof slab (the panel's; the list's "to the second floor"
  was amended): 0.5 m across, its front 1.2 m past the stack's front at its foot, its top 0.05 m behind the slab's edge.
  The tower's door canopy stops behind its raked front, and the door's reveal and the strip's recess take the tower's
  precast (`tt_host_fin`).
- The stack in the kit's boxed columns: its free corner's, and one at the ground deck's middle. Its balustrades stop at the
  columns' plinths, and it has doors on every deck. Its roof is a slab cantilevered 0.5 m with downlights.
- The aircon on a pad on the tower's cap (aircon.glb). The run goes 2.2 m back down the far side.

**Cost**: detached near 1,087.9 triangles a house (budget 1,090), far 62.8 (64); no unit over its kit budget of 230.

**Checks**: `home_lab --panel tripledecker 4|5|6` measures the proportions and fails out of range:
- TD4: deck 0.72, roof line 0.30, the inner buttress 0.60 across and 0.02 into the bay's side, the outer 0.50, their feet
  1.20 m past the stack's front and their tops 0.15; the cutouts one a storey, breeze in all but the ground's, 1.62 m deep
  and 2.36 m tall at the least; the bay 0.30 of the front, the canopy 0.47 of it.
- TD5: roof line 0.70, cornice 1.11 tall reaching 0.87, the stack's roof 0.30 under its foot, piers 0.42.
- TD6: tower 0.36 of the front, its cap 2.60 over the deck, the strip 0.12, the buttress 0.50 across, its foot 1.20 past the
  stack's front and its top 0.05 behind the slab's edge, the slab's cantilever 0.50.

The kit's scan round each forced design (`city_test --zfight 8200.3 7468.7 6 inst --design tripledecker N`) finds none of the
designs' own pieces against each other, but for the iron rail's end post (its top and the handrail's, both at the rail's
height inside the post's cap: every `hk_rail` with an end post has them). The panel view's search (`home_panel_view`) now
aims each sight line just in front of what of the house stands out of its front there, and lets the house's own buttresses
hide the front beside them from the panel's corner (`panel_sees`). With `ZF_TRIS` set it now prints each kit triangle's instance's origin and axes.
What it does find is in the house as built too: the canted bay's sash windows, timber sills and bay cornices, whose undersides
overlap at the bay's mitres, and a fence board against a gate's brace. These are filed as a snag.

## The colonial's breeze tower and stone mass (HM10b3a)

The builder's colonial's owners draw designs as the triple-decker's do (`home_design_draw`: three in five retrofitted, one
of the sheet's designs 2-6 each). This applies to its detached houses at levels 0-1 alone: its terraced and semi-detached
rows are not the sheet's house and keep the generic draw. Designs 2 and 3 build themselves (the lists in
docs/residential-panels-na.md are the contract). Design 4 builds itself since HM10b3b1 (below); 5 and 6 stood in as their
tables' kinds until HM10b3b2 and HM10b3b3 built them (below).

**Where they go.** Both are a solid tower carried as the design's own (`HI_TOWER` with `HInsert.design` 2 or 3, `place_col`).
It stands at the main's end on the garage wing's side, its outer face flush with the end wall or past it by the eaves' reach
(at most 0.55 m, short of the garage door's opening). It tries the other end where the porch or the door's approach is in
its way there. They go on the sheet's two-storey house at levels 0-1 alone. They also need the tower to fit beside the
portico and keep the panel's proportion (`col_fits`, in the plan's draw: at most 0.31 and 0.40 of the front). Where they
don't (a one-storey house, or a narrow three-bay main of 6-8 m beside the 3.1 m portico), the owner draws again among 4-6,
so three in five stay retrofitted. Both keep the portico where the house as built has room for it. Measured over the lab's
10,000 rows (a detached colonial unit): designs 2 0.042, 3 0.065, 4 0.171, 5 0.174, 6 0.148, none 0.400. Design 2 needs a
main of about 9 m; design 3 its own lot (below). Forced round the slice, 2 builds on 0.22 of the colonials and 3 on 0.21.

**Design 2, the breeze tower** (panel 2):
- 0.27 of the front across (2.6-3.6 m), 1.2 m proud, its cap's top 0.3 m under the ridge (the board's round 2: the panel
  has it about the peak's height; it stands forward of the ridge, so from the street it reads level with it), its head back
  over the slope (1.8 m behind the front). Precast panels in one of four concrete tints.
- The breeze grid across its front, from the first floor's sills to 0.3 m under the cap (round 2: not from a new storey over
  the eaves): the kit's ornamented tower block (`PMK_R_BREEZE_TWRING`, 2 by 2 blocks to a 1 m module, 0.2 m deep, the
  panel's rosette in each: a heavy ring, two thin spokes across its diagonals, a small four-lobed flower on their crossing
  and fillets across the corners, every part held to the frame, the light through four wide openings; far, an octagon,
  the spokes and a small square, since the game draws that level from about 11 m), 4 blocks across, 6-12 up (whole pairs)
  of 0.40-0.60 m. The module 1,932, 908 and 444 triangles (budgets 2,100, 1,060 and 460).
- No door: a window at the ground floor. One tall window 0.45 m wide up its free side over the grid's height.
- A steel tank at its deck's front corner, where the street sees it over the cap ([K]; round 2: it stood at the back),
  with the panel's pipes beside it (`tower_tank_pipes`): a feed up beside it and over into its lid with a valve, a taller
  vent with its gooseneck turned outwards, a draw-off from behind into its side; no solar, no canopy.
- The main re-clad in clapboard (a brick house keeps its brick stack), side-gabled at 40 degrees at least, with no front
  gable. Two gabled dormers sit on the street slope over the window columns either side of the middle where they fit, else
  at the quarters of the slope clear of the tower.

**Design 3, the stone mass and glass room** (panel 3, `home_col_stone`): rebuilt to the lab's mock-up (`pmodel_lab --vig
colonial3`), drawn against the user's front, side and top views of the panel and approved at the board.
- **Its lot.** The city draws a plot's design before its width (`home_design_seed`, the draw `home_design_draw` makes) and
  gives a design-3 house a lot of 17.5-20 m (`home_plot_frontage`; the style's 11.5-15 m otherwise). A plot the row's end
  cuts short builds the house as built. Its main is at most 0.75 of its width deep (the mock-up's 7.5 m on 10).
- **The front.** The ground floor is built out 1.0 m across the whole front under a 25 degree lean-to (`HWING_JUT`). The
  front gable's section (0.68 W, its end at the stone's end) is built out 0.3 m over the door (`HUnit.xgOut`: the shell's
  walls in `add_xgable`, its windows in `col3_bays`), its pediment and roundel on it, the portico's roof run back into it.
  The main is hipped at its far end (`HVol.hipEnd`: a gable at the stone's end, the ridge and two hips dressed at the other).
- **The breast.** Crazy paving (`house_crazy.json`, 2.14 by 4.28 m an image: stones about 20-40 cm) 1.4 m outside the end wall, its front with the section's, from the ground to 0.25 m over the
  eaves; its shoulders weathered back 1.35 m to the stack, 2.0 m deep on the ridge's line and 1.4 m over the ridge, capped.
  The section's eaves stop at the end wall, against it.
- **The slab and rooms.** A 0.3 m slab at the first floor, its front 1.3 m behind the breast's, 3.1 m past the end wall over
  the garage (set back 0.2 m behind the stack, eaves 2.55 m). The garage's roof slopes front and back alone (the board's
  round 3: a hip's ends left the room hovering), its pitch (10 degrees at least) set so its ridge runs 0.15 m up into the
  slab, a gable at its outer end, its verge against the house stopped at its wall. On it the glass room, 1.5 m past the
  breast: its front glass to 0.25 m under the eaves, a flat line across and a bridging slope down to it, a level roof
  behind, dark steel posts and rails. Behind it, 1.2 m back, the box room with one window, its roof under the main's eaves.
- **The plant** ([K], `col3_dress`): a header tank on the cap; a steel tank on a stand on the back slope and a horizontal
  vessel by it on its frame, piped to the header with a valve; pipes from the header down the stack's back to the ground
  (a valve, the meter), into the slab and out of the gable; a stub onto the glass room's roof; solar tubes on the rear
  wing's outer slope; two downlights under the slab, three under the garage's eaves, a lantern on the breast; the air
  conditioner on its pad at the garage's outer wall. Its unit's kit budget is 230 + 40 (`COL3_KIT`; the plant about 60).

**Cost**: detached near 1,085.1 triangles a house (budget 1,090), far 62.3 (64); no unit over its kit budget of 230.

**Checks**: `home_lab N` prints the designs' shares, the drums built, the stacks with blocks, and the runs at the corner (10 of
10) and crown pipes (11 of 11). `home_lab --panel tripledecker 2|3` measures the proportions and fails out of range. TD2: deck
0.72, roof line 0.70, slabs 0.35, piers 0.40, blocks' share 0.35. TD3: drum 0.45, cap 1.10, spandrels 0.35, past the side 0.15,
slab 0.25, posts 0.13, cantilever 0.50. `city_test --zfight X Z R inst --design tripledecker N` scans a forced design. Neither
design's houses carry any pairs.

## The colonial's sunroom (HM10b3b1)

Design 4 (panel 4, `home_col_sun`) is built to the lab's mock-up (`pmodel_lab --vig colonial4`, signed off 2026-12-22 on
board 9etoG1gys7hwqfRzSVkvqb) over the city's mains. Like design 3 it changes its whole house, so it draws its house as well
as its room.

**Its house.** Two storeys, with the portico and the front gable whatever the draw gave (the panel has both). The main is
hipped at the room's end and gabled at the other (`HVol.hipEnd`). The garage is at the far end, so the room stands away from
it (`home_col_sun_side`: the side opposite the car wing). Where a double garage would leave the main under 8 m, the garage
is a single one of 3.0-3.6 m. It gets design 3's lot, 17.5-20 m (`home_plot_frontage`), since the style's 11.5-15 m held no
main wide enough for the room with the garage beside it. Where the room still does not fit (`col_fits`: one storey, no
1.85 m side yard past the end wall, a room under 3 m across), the owner draws again between 5 and 6.

**The room** (`HI_TOWER` with `HInsert.design` 4, `place_col`, `add_col4`):
- It sits at the first floor across the main's end, from 1.6 m past the end wall to 1.85 m short of the door's middle
  (0.05 m clear of the portico): 0.40-0.56 of the front. It stands 1.7 m proud of the front and runs back 3.5 m behind it.
  It is precast in one of four concrete tints.
- A cast slab 0.45 m deep under its floor, its foot at least 0.15 m over the ground floor's window heads, with an upstand
  of 0.25 m round the glass, which stands 0.15 m in from the slab's edge. The glass runs to 0.1 m under the eaves. It is
  lit as the house's windows near, and as the curtain wall's far.
- The steel: dark posts, 6 bays across the front and 4 down the side, and a rail at three quarters of the glass's height.
  The slab's upstand and the band frame its foot and head, so there are no rails there (the near shell's budget).
- Over it, a cast band 0.75 m deep, running 0.25 m past the room's outer end, with a box 1.1 x 0.6 m on its inner end. Behind
  the band is a low hipped roof (30 degrees), and over it the stack box (1.8 x 1.3 m, 1.6 m over the band, 0.3 m in from
  the room's back).
- Under it, the corner is clad in precast, 1.25 m along the front and down the end wall, from the ground to the slab. The
  bay's window behind the cladding goes; the next one keeps its shutters, as on the panel. (The mock-up clad the two bays
  and the end wall's ground floor. The game's pier is nearer the panel's.)
- Four downlights under the slab's front and two under its side. The old chimneys within 1.2 m of the end wall, or over
  the room, go.

**The roof** ([K], `col4_dress`): a steel tank on a frame on the ridge, where the ridge runs 1.6 m either side clear of
the chimneys, with two Yagi aerials beside it. Two pipes run from the tank out along the ridge and down the street slope,
stopping on the roof. There is no other retrofit kit: no solar, canopy or vines. Its unit's kit budget is 230 + 30
(`COL4_KIT`).

**Shares**: over the lab's 10,000 rows (a detached colonial unit), designs 2 0.042, 3 0.065, 4 0.083, 5 0.226, 6 0.184,
none 0.400. Forced round the slice, 4 builds on 0.32 of the colonials.

**Cost**: detached near 1,093.4 triangles a house, far 63.6 (64). The room, its hip and the portico on every one took
HM10b3a's 1,089.8 over the old budget of 1,090, so it is now 1,100. That is with the members cut to the posts and one rail,
each a hair off the glass, the slab and the band, with its faces towards them left off.

**Checks**: `home_lab N` fails a design 4 house without its room. `home_lab --panel buildercolonial 4` measures 20 of the
panel's proportions and fails any out of range: the room 0.48 W, 1.60 m past the end wall, 1.70 m proud, 3.50 m back,
its inner end 1.85 m short of the door's middle, 0.76 m clear of the portico; the slab 0.45, its foot 0.46 over the window
heads, the upstand 0.25; the glass 2.71 m high, 0.10 under the eaves, 0.15 in; the band 0.75; the box 1.10; the stack box
1.60 over the band and 0.30 in; the cladding 1.25; the main hipped at the room's end, its front gable kept, the garage on
the far side. `city_test --zfight 8202.4 7474.3 30 --design colonial 4` finds no pairs that the same scan without the
design does not: the house adds none.

## The colonial's arch (HM10b3b2)

Design 5 (panel 5, `home_col_arch`) is built to the lab's mock-up (`pmodel_lab --vig colonial5`, signed off 2026-12-22 on
board 9etoG1gys7hwqfRzSVkvqb). Like designs 3 and 4 it changes its whole house, and it converts the garage as well.

**Its house** (`build_detached`, `choose_row_na`): two storeys, hipped, with no front gable, no portico and no chimneys. A
one-storey house draws again (6). The main is as deep as the frame's cross roof needs to meet the street slope short of
the ridge (`home_col5_depth`), about 0.74 of its width. That is the mock-up's 12 m by 9, and it leaves a ridge of about
3 m for the plant box. The garage is always drawn (a single, 3.0-3.6 m), and `col5_wing` builds it as the converted wing
instead. It gets designs 3 and 4's lot, 17.5-20 m (`home_plot_frontage`), since a main of 9 m or more with the wing beside
it needs one. Where the front yard is shallower than the frame and its low walls need (3.2 m) and the plot's depth
allows, the house is set back to that; a plot too shallow for that draws 6. Where the frame still won't stand on the house
(`col_fits`), the owner draws 6.

**The frame** (`HI_TOWER` with `HInsert.design` 5, `place_col`, `add_col5`):
- Dressed stone in courses (`house_ashlar`, [Bricks107A](https://ambientcg.com/view?id=Bricks107A); `HWS_ASHLAR`), the
  user's pick at the board: pillowed blocks about 0.53 m long in 0.4 m courses, each its own stone (buff, tan, grey,
  banded sandstone) in the image's own colours. The rakes' copings are smooth cast stone.
  It is 0.42 of the front (3.8-5.6 m), centred on the door, 1.5 m proud. Two piers stand either side of a round-headed
  opening 0.6 of the frame wide, its crown 0.6 m over the eaves. The arch is 11 voussoir wedges (5 at far), each cut to
  the arch's circle.
- The gable: 50 degrees from 0.2 m over the roof at its eaves' edge (the mock-up's eaves; the game's main measures its
  eaves at the wall plate), lowered where its apex would pass under the ridge (40 at least). A coping runs on each rake
  (near only), and a cross roof behind them runs back into the main's street slope inside the hips.
- A slit near the apex and one up the pier away from the wing.
- The entrance: glass 0.2 m out past the eaves, behind a reveal of about 1 m. A double door with a transom (`dress_door`,
  `HK_DOOR_TRANSOM`) runs up to a cast box across the opening (0.3 m under the first floor to 0.6 m over it), with a
  downlight under it. Over the box is an arched window in black steel: three mullions, two transoms and a bar round the
  arch.
- A landing rises into the reveal, with steps down to the path. Low cast walls stand either side 1 m past the frame; the
  one on the wing's side stops short of the drive and has a breeze band in it.

**The wing** (`col5_wing`; `add_col5`): 2 m wide at the main's end, 0.8 m back from the front, flat-roofed, in smooth
precast panels the stone's buff. It is one storey of rooms to the first floor. Across its front is a breeze screen over
glass, and a tall window runs down its outer side. A cast band runs round its roof, and a balcony sits on it behind a
breeze rail (a cast kerb, the blocks, a cast coping) along the front and back down the outer side. The upper storey is
set 1.4 m behind the wing's front, rising 0.6 m over the eaves under a cast slab; its front is a breeze screen over
glass and its outer side is breeze. A glazed door from the main's first floor opens onto the balcony behind the rail.
The main's end wall over the wing has no windows of the house's. The car stands on the drive in front of the wing, with
a drop kerb (the drive's).

**The kit** ([K], `col5_dress`): lanterns on the piers and the downlight under the box, the unit's three real lamps.
Breeze blocks fill the wing's recesses, its rail and the low wall's band. On the ridge, the plant box
(`PMK_R_PLANT_BOX`, new: galvanised, louvred, a lid and a vent) stands just off the middle away from the wing, with a
Yagi aerial beyond it on the ridge (left off where the ridge is too short for both). Two solar panels tilt 15 degrees on
the upper storey's slab. Three pipes run from the box along the ridge, down the hip on the wing's side, over the eaves
and down the end wall into the balcony's floor. There is no other retrofit kit: no tanks, solar, canopy, aerials,
planting, or the service run (the design's pipes are its own). Its unit's kit budget is 230 + 40 (`COL5_KIT`).

**Shares**: over the lab's 10,000 rows (a detached colonial unit), designs 2 0.042, 3 0.065, 4 0.084, 5 0.115, 6 0.292,
none 0.402. Before the main took the mock-up's depth, a 9 m main with a 1.5 m-deep frame held the arch on 0.4% of
colonials; the lot, the set-back and the depth took it to 11.5%. Forced round the slice, 5 builds on 0.33 of the
colonials.

**Cost**: detached near 1,100.4 triangles a house, far 65.3. The arch costs about 1,980 near and 257 far a house, like
designs 3 (2,209 / 202) and 4 (1,563 / 262), but now stands on one colonial in nine. The far shell drops the copings, the
band and the parapet (the upper storey runs to the slab's top), and five voussoirs stand in for eleven. The draws it
refuses fall to design 6's stand-in tower, which is seen far. The budgets go from 1,100 to 1,110 near and from 64 to 66
far (signed off at the board).

**Checks**: `home_lab N` fails a design-5 unit without its arch. `home_lab --panel buildercolonial 5` measures 31 of the
mock-up's proportions and fails any out of range: the frame 0.42 W, 1.50 m proud, its reveal 0.94; the glass 0.20 past
the eaves; the arch 0.60 of the frame, its crown 0.60 over the eaves, its springing 1.45 over the box; the gable at 50,
its apex 0.23 under the ridge, the coping's top 0.02 over it; the cross roof meeting the slope 0.15 short of the ridge's
line; the main 0.74 W deep, its ridge 3.35 m; the door at the frame's middle, its head at the box's foot; the box 0.30
under the first floor, 0.64 out; the main hipped, with no front gable and two storeys; the wing 2.00 wide, 0.80 back, its
slab at the first floor, its upper storey 1.40 behind and 0.60 over the eaves, 6.21 deep; the balcony door 0.20 behind
the rail; no porch, the car on the drive, no chimneys, the low wall 3.25 m. `city_test --zfight 8183.9 7442.1 30 nokit
detached --design colonial 5` finds 20 groups, every one of a kind the same scan with design 4 finds: litter lying on the
road, pavement and lots (`MAT_LITTER` against `MAT_ROAD`, `_SIDEWALK`, `_LOT`), and one pair of street metal 7 m up. None
are the house's shell or kit.

## The colonial's pylons and service tower (HM10b3b3)

Design 6 (panel 6, `home_col_pylon`) is built to the lab's mock-up (`pmodel_lab --vig colonial6`, signed off 2026-12-22 on
board 9etoG1gys7hwqfRzSVkvqb), changed at its own board (V7bXdXt5CEiF2AB8Cvsr9U) in two rounds. Round 2 took the mock-up's
glass gable off the door: the lean-to runs the front's whole length, the door under it, and the steps come up in front of
the tower. Round 3 took the mock-up's hip and one-piece tower: the main is side-gabled and the tower is three parts. The
mock-up still has the gable, the hip and the one big tower. Like designs 3-5 it changes its whole house. With it, all five
of the colonial's designs are built.

**Its house** (`build_detached`, `choose_row_na`): two storeys, side-gabled (its roof sloping front to back only, the gable
ends at the ends), with no front gable, no portico, no chimney mass and no chimneys. A one-storey house's owner keeps the
house as built. The main needs five bays (`COL6_MAIN_MIN`, 10.4 m), so the lean-to's stretch before the door holds the door
and its lanterns. The garage is always drawn at the tower's end: a double (5.4-6.0 m) where the main still has 11 m beside
it, else a single (3.0-3.6 m), at least 1.3 m behind the front. It gets designs 3-5's lot, 17.5-20 m
(`home_plot_frontage`). The porch needs 3.65 m of front yard past the yard's own projection, so where the plot's depth
allows the house is set back to that; a plot too shallow for it, or a main under five bays, leaves the house as built.
The door is at 0.71 of the front, in the middle of the lean-to's stretch between the door's beam and the tower
(`home_col6_door`), with a fanlight and two iron lanterns. Four windows run upstairs and three down, the tower hiding the
fifth bay. Two gabled dormers sit on the street slope clear of the tower.

Owners sent on to 6 are drawn again for it. Where design 3's or 5's pieces are refused while the house is being built, the
owner goes to 6 after the body is laid out, so `col_late6` draws the level again at once, built for 6 (`redrawNow`). An
owner sent to 6 in the insertions' draw on a house not built for it does the same. Only a refusal on the house built for 6
leaves it as built.

**The pylons and the lean-to** (`HI_TOWER` with `HInsert.design` 6, `place_col`, `add_col6`):
- Two tapered cast pylons, 1.3 × 1.2 m at the foot and 0.84 × 0.8 m at the head, their heads 0.4 m under the first floor
  (3.06 m on the lab's house). Their middles stand 2.6 m out: one 0.45 m in from the far end, one on the bays' boundary
  three of five from it, between the first floor's windows (0.60 of the front).
- On each, its own cast beam, square ended 0.3 m past the pylon's head and rising back to the wall, its top under the first
  floor's sills: the far one 0.5 m square (0.15 m under the sills at the wall), the door's 0.6 m (0.10 m under them after
  rising 0.55 m).
- A frosted glass lean-to the front's whole length, from the far beam's inner face to the tower's, on a steel front beam,
  a wall plate and rafters, the beams standing up through it. The stretch past the door's pylon (2.23 m) rests on a steel
  edge rafter along the tower's face, with one rafter over the door's middle. Three downlights hang under the front beam on
  the far stretch and one under the rafter over the door.
- A raised terrace at the plinth's height, 2.9 m out, from the far end to the tower. A low wall 0.5 m over it runs along
  its front between the pylons' feet and on to the tower. Its open end is at the tower, and the steps come up onto it from
  the drive's side in front of the tower (`home_col6_steps`: 0.3 m treads, a riser for each 0.17 m of the plinth), 1.35 m
  across. The door's path runs from the street to their foot, and the gate moves with it (`lay_site`; the rules accept a
  path to the steps' foot).
- The pylons, the low wall and the tower's parts are solid to walk into (homes.c); the terrace and the steps are walked on
  like a stoop.

**The tower** (round 3): at the main's end on the garage's side, its inner face 0.2 of the front in from the end (the
fifth bay behind it), its outer face past the end wall by the verge's reach (`col_ext`, 0.31 m on the lab's house, at most
0.55 m). The gable's verge there stops inside it (`roof_of`). Its three parts:
- The front part: the tower's inner 0.55 (`COL6_FR_F`, 1.56 m), 1.2 m proud, from the ground. Its front's top is 0.2 m over
  the eaves (`COL6_FR_UP`), and its top climbs back from there at the roof's pitch, just over the roof. Two lit slits run up
  its side towards the garage, before the wall (the ground floor's and the first floor's).
- The shaft: the outer part, 1.27 m across and 1.8 m deep (`COL6_SH_D`). It stands set back where the front part's top
  reaches the ridge's height (0.23 m under it on the lab's house, its front 3.12 m behind the house's front, its back at
  most on the ridge's line), and rises from the ground to 1 m over the ridge under a cast cap 0.18 m thick, 0.08 m out
  round it. (The question at the board put the shaft's front at the house's front wall. The user's answer that the front
  part's top climbs at the roof's pitch to the shaft at the ridge governs, and the clean panel agrees.)
- The secondary tower: behind the shaft (0.6 m behind its front, `COL6_ST_IN`) and 1.0 m past its outer face over the
  garage (`COL6_ST_W`), 1.8 m deep, rising out of the garage's roof. Its top is level with the gabled dormers' tops (0.8 m
  up the slope, 1.75 m tall; 2.32 m over the eaves on the lab's house), and 0.5 m under the ridge where the dormers have
  no room.

**Materials**: everything cast (the tower's parts, the cap, the pylons, the beams, the low wall and the terrace) is precast
cast stone, each house cream, cool grey or buff, the precast panels of design 5's wing. The lean-to's steel is dark trim,
and its glass is frosted (`PMK_R_PANE`). The house keeps the cladding it drew.

**The kit** ([K], `col6_dress`): the two lanterns and one downlight are the unit's three real lamps; the other downlights
glow without lighting. A steel tank (`hr_tank`) stands at the middle of the shaft's cap. Its four pipes (0.09 and 0.06 m in
radius) run out over the cap's outer edge and down the shaft's outer face, between it and the secondary tower, into the
garage's roof. Where no garage roof is under them, they run to the ground and into a cabinet at the shaft's foot. The
house's kit keeps off the tower's parts (`col3_box`). There is no other retrofit kit and no generic service run (the
design's pipes are its own). Its unit's kit budget is 230 + 40 (`COL6_KIT`).

**Shares**: over the lab's 10,000 rows (a detached colonial unit), designs 2 0.042, 3 0.065, 4 0.083, 5 0.114, 6 0.125,
none 0.571. Until now design 6's stand-in took every owner another design refused, so the colonial was three in five
retrofitted. Built to the mock-up, 6 refuses shallow plots, mains under five bays and one-storey houses, and those stay
as built: the colonial is now 0.43 retrofitted (signed off as built at the board). The lab's floor for the colonial's
retrofitted share went from 0.5 to 0.38. Forced round the slice, 6 stands on 175 of the 527 colonials (0.33).

**Cost**: detached near 1,101.4 triangles a house, far 65.9, inside the budgets (1,110 and 66). Design 6's house costs
1,198 near and 202 far (the stand-in's was 1,307 and 192), and it stands on fewer houses than the stand-in did, so the
budgets stay.

**Checks**: `home_lab N` fails a design-6 unit without its tower and porch. `home_lab --panel buildercolonial 6` measures 44
proportions, from the mock-up and the board's rounds 2 and 3, and fails any out of range: the tower 0.20 W in from the
end and 0.31 past the end wall; the front part 0.55 of the tower (1.56 m), 1.20 proud, its front's top 0.20 over the
eaves, its top meeting the shaft 0.23 under the ridge; the shaft 1.27 by 1.80, its front 3.12 behind the front, its back
on the ridge's line, its top 1.00 over the ridge; the secondary tower 1.00 past the shaft, 0.60 behind its front, its top
2.32 over the eaves; the pylons' heads 3.06, 2.60 out, the far one 0.45 in, the door's at 0.60 W; the beams 0.30 past the
heads, the far beam's top 0.15 under the sills, the door's rising 0.55 to 0.10 under them; the lean-to from the far beam to
the tower, 2.23 before the door, its front 0.25 behind the beams' ends; the terrace 2.90 out and the low wall both to the
tower; the steps 1.35 across, their foot 0.11 of the tower's width along its front; the door at 0.71 W, in the middle of
its stretch; the path from the steps' foot to the tower's front; the main side-gabled, with no front gable, two storeys
and five bays; no porch, the garage beside the tower, no chimneys, four windows up and three down. `city_test --zfight
8206.6 7532.3 30 nokit detached --design colonial 6` finds 30 groups, pair for pair the ones the same scan with design 5
forced finds: litter on the road, pavement and lots, a street prop's own faces, and street metal. None are the house's
shell or kit. The capture harness's box for a house (`home_design_box`) runs to the porch's front, so its search for a
clear view counts the pylons as the house's.

## The craftsman's added storey (HM10b4a1)

The craftsman's owners now draw designs as the triple-decker's and the colonial's do (`home_design_draw`: three in five
retrofitted, one of the sheet's designs 2-6 each), at its detached houses at levels 0-1 alone. Design 2 (panel 2,
`home_cr_add`) builds itself to the lab's mock-up (`pmodel_lab --vig craftsman2`, accepted on board 2JTLhkRbJypXNUEsm3cTjx
on 2026-12-23 with every question as mocked; the hatch and the solar awning are the user's answers about the deck). Designs
3-6 stand in as their tables' kinds until HM10b4a2 and HM10b4b build them. Like the colonial's 3-6, design 2 changes its
whole house.

**Its house** (`choose_row_na`, `build_detached`, `cr2_block`): the sheet's storey and a half, front-gabled, its knee
drawn as the style's. A two-storey plot's house is built as a storey and a half for it, its block two storeys (as the
user's design 6 makes its house two full storeys). The gable keeps 0.64 of the front (`CR2_GABLE_F`) at one end, the
main narrowed to it. The rest is the block against the gable's end wall: under the box `HWING_CRFRONT`, a storey to the
box's soffit with its parapet inside the box; behind the box `HWING_CRBLOCK`, two storeys under a 15-degree roof
(`CR2_HIP_P`), gabled against the box's back (its verge stopping there) and hipped at the house's back. The gable's eaves
on the block's side stop just inside the block's wall (`roof_of`). The block's walls are precast panels in the box's colour
(cream, buff, warm or cool grey: `home_cr2_precast`), its rubble basement kept. No garage (the panel has none: the block
stands on that side), no chimney and no chimney mass, the least side clearance (the house fills its lot), and an
extension only behind the gable. The veranda runs across the whole front, 2.0-2.5 m deep, under its lean-to. The door is
in the gable's front, 0.35 m in from its end by the block (`CR2_DOOR_IN`). The block's end is drawn by the seed. Its lot
is 10.5-13 m (`home_plot_frontage`), and the house is set back for the veranda and its steps where the yard is shallower
and the plot's depth allows. A front under 8 m (`CR2_W_MIN`), a yard under 2 m past the steps or a house too shallow for
the block behind the box sends the owner to another design (3-6); the rules accept the block only on a design-2 house,
against the gable's end, the parts at their storeys (`check_volumes`).

**The box** (`HI_BOX` with `HInsert.design` 2, `place_cr2`, `add_cr2`): 0.43 of the front (`CR2_BOX_F`) at the block's end,
its inner face over the gable's roof (0.56-0.75 m on the lab's houses), from 1.3 m proud of the front (out over the
veranda's roof) back to 3.5 m behind it (`CR2_OUT`, `CR2_BACK`). Its soffit is 0.25 m over the veranda's roof at the
wall and 0.2 m over the gable's eaves at least (`home_cr2_soffit`). Over it a 0.7 m precast band, the glass 2.0 m tall
set 0.1 m in, a 0.3 m head band and a 0.35 m roof slab out 0.35 m (0.2 m at the back). Its front from the inner side: the
frame's wall (0.25 m), the glass behind a stained timber louvre panel (up to 1.4 m, a third of the box at most), a 0.3 m
mullion, then the corner window round the outer corner and 2.2 m back down the side, the side wall behind it. Dark steel
bars: three lights on the front, two down the side, a corner post, a transom 0.45 m under the head. Far, the band, the glass
and the head with its slab are three solids. The rules check the box on its house: its block's end, within the plot, its
front past the street's line and the veranda's, its soffit over the veranda's roof.

**The deck** (`add_cr2`, `cr2_dress`): on the gable's roof beside the box, a base clad in the house's own boards (its
siding or shingles) from the eaves to its timber floor 0.25 m over the apex (`CR2_DECK_UP`), from 0.3 m in from the
gable's outer wall to the box, 0.7-3.3 m behind the front. A sliding glass hatch in its floor 1.0 m from the box
(`PMK_R_HATCH`: a galvanised kerb, the glass lid in an aluminium frame on rails, its lid sliding towards the gable's far
end) over a stair up from the attic. A steel rail on its front, back and outer side; the box's wall, 1.3-1.6 m over the
floor, is its inner side. Over it the solar awning (`hr_solar_awning`): four posts, the panels level 2.45 m over the
floor in a fascia, downlights under them. From above its cells read as solar panels; the floor's boards show under it.

**The kit** ([K], `cr2_dress`): the louvre panel; three downlights under the box's soffit; the hatch, the rails and the
awning; two steel tanks and a Yagi aerial on the box's roof; a big pipe (0.1 m) out of the outer tank's top, back to
behind the side glass, out past the box's outer face and down it through the slab's edge to under the box, forward
along the block's side and down to the ground in front of its window (clear of the block's windows), a flange on each
leg, a meter beside its foot. There is no other retrofit kit (tanks, aerials, solar, planting) and no generic service
run. Its unit's kit budget is 230 + 60 (`CR2_KIT`; 221-264 instances on seven of its houses in the lab).

**Shares**: over the lab's 10,000 rows (a detached craftsman unit), designs 2 0.081, 3 0.153, 4 0.104, 5 0.109, 6 0.119,
none 0.434. Design 2's owners who meet a narrow front go to 3-6 (design 3's stand-in takes more than its share of those
and of the other stand-ins' refusals until b4b). Forced round the slice, 2 stands on 325 of the 664 craftsman houses (0.49).

**Cost**: detached near 1,102.6 triangles a house, far 66.0, inside the budgets (1,110 and 66; the far is at its limit).
Design 2's house costs 1,915 near and 160 far on the lab's 10.7 m house.

**Checks**: `home_lab N` fails a design-2 unit without its box. `home_lab --panel craftsman 2` measures 34 proportions
from the mock-up and fails any out of range: the front at least 8 m; the gable 0.64 W, a storey and a half, 30-34
degrees; the box 0.43 W, over the gable's roof, 1.30 proud, 3.50 back, its soffit over the veranda's roof and 0.20 over
the gable's eaves, the band 0.70, the glass 2.00, the slab over the apex, the louvre panel, the return 2.20; the block a
storey under the box, two behind, 15 degrees, hipped at the back, under the box's slab; the veranda the front's width,
2.0-2.5 deep; the deck 0.25 over the apex, 0.30 in, across to the box, 2.60 deep, the box's wall over its floor, the
hatch's slide clear of the outer rail; the awning 2.45; the door 0.35 in from the gable's end; no chimneys. It also
prints the unit's kit against its budget. `city_test --zfight 8085 7518 30 nokit detached --design craftsman 2` finds 24
groups against design 1's 22 at the same place: litter on the road, pavement and lots, a street prop's own faces, and
the craftsman's rubble basements and piers (the same seams with design 1, the houses moved). With the kit (`inst nokit`)
27 groups against 28: three are the side passages' fences, their ends a few millimetres into the precast and shingle
walls on the front wall's line, the seam the same scan finds with design 1 against its rubble and siding walls. None is
the box, the deck or their kit.

## The craftsman's cantilever and service column (HM10b4a2)

Design 6 (panel 6, `home_cr6`) builds itself to the lab's mock-up (`pmodel_lab --vig craftsman6`, accepted on board
2JTLhkRbJypXNUEsm3cTjx on 2026-12-23 with every question as mocked; the stair head's door, the solar awning and the wooden
deck are the user's answers). Designs 3-5 stand in as their tables' kinds until HM10b4b builds them.

**Its house** (`choose_row_na`, `build_detached`, `roof_main`, `cr6_annexe`): two full storeys whatever its plot's (the
user's answer), 9-11 m across (`CR6_W_MIN`, `CR6_W_MAX`) on a 17.5-20 m lot (`home_plot_frontage`), at least 7 m deep. Its
roof is flat with no parapet, an eave slab out 0.9 m (`CR6_EAVE`) whose soffit drops 0.1 m under the eaves; the slab is
precast in the box's colour (cream, buff, warm or cool grey: `home_cr6_precast`) and flush with the box's end. The upper
storey is brick (`cr6_brick`: solids made before the body so the tie rule gives the body's faces way, their openings'
reveals brick; colour `home_cr6_brick`), the ground storey the house's own boards over its rubble basement. No chimney. The
veranda runs across the whole front, 2.4-2.9 m deep (`CR6_VER0`-`CR6_VER1`), under a lean-to at the style's least pitch
(15 degrees, the mock-up's being lower) whose beam is 2.45 m up; the lean-to stops at the box's inner face with a fascia
(`Roof.cutSurf`), its gutters with it. The door is under the box, 0.6 m in from its inner face (`CR6_DOOR_IN`). The house
is set back for the veranda and its steps where the plot allows. The box's end and the annexe's side are drawn by the
seed. A front under 9 m, a yard under 2.4 m, a house under 7 m deep or no room beside or behind for the annexe sends the
owner to 3-5, the house drawn again for it (as design 2's refusals now go to 3-5 too). The rules accept the open flat
roof, the annexe's gable, its 1.1 m gap and its top on a design-6 house alone (`home_cr6_part`).

**The box** (`HI_BOX` with `HInsert.design` 6, `place_cr6`, `add_cr6`): 0.46 of the front (`CR6_BOX_F`) at one end, 0.05 m
proud of the end wall (so the end wall's windows behind it give way), from 0.1 m short of the veranda's front to 3.0 m
behind the house's (`CR6_BACK`). Its soffit is 0.15 m over the veranda's eaves and 0.1 m at least under the first floor;
over it a solid precast parapet to a sill 1.3 m over the first floor, the glass to 0.2 m over the house's eaves, a 0.3 m
head band and a 0.35 m slab out 0.4 m (0.2 m at the back). Its front: a 1.1 m solid at the inner end, then the glass to
the outer corner and 2.2 m back down the side, the side wall behind it; dark steel bars (three lights on the front, one
down the side, a corner post, a transom 0.45 m under the head). Far, the box is three solids.

**The deck and the stair head** (`add_cr6`, `cr6_dress`): a timber deck on the flat roof, 0.8 m in from the far end to 0.2 m
short of the box, 1.1-5.2 m behind the front, with a strip behind the box to the stair head; a steel rail on its front and
far side, the box's wall (0.4-0.6 m over the floor) its inner side. Over it the solar awning (`hr_solar_awning`, as design
2's): posts, the panels level 2.45 m over the floor, a fascia and downlights. The stair head stands behind the box, 0.2 m
behind its back, 2.6 m across and 2.6 m over the deck (`CR6_HEAD_*`), its door out onto the deck's strip with a bulkhead
over it, a precast cap with two steel tanks on it. Far, the deck and the cap are left out.

**The service column** ([K], `cr6_dress`): a tall steel vessel (`PMK_R_VESSEL_V`, its top 0.6 m over the box's slab) on two
brackets down the end wall behind the box, clear of the annexe; three big pipes (0.12, 0.08, 0.08 m) out of the tanks, over
the cap's edge and down the end wall to the ground, flanges on them, a cabinet at their foot and a meter on the wall
(either left out where a window is near). The end wall's windows in the column's zone are left out. It replaces the
generic service run.

**The annexe** (`cr6_annexe`, `add_cr6`): an `HWING_GARAGE` wing 1.1 m off the end wall (`CR6_ANX_GAP`), 3.6 m across, set
back 4.4 m, 5.5 m deep at least: two storeys, front-gabled at 25 degrees, its upper floor 0.5 m under the house's, its ridge
under the eave slab's top, its eave on the house's side cut short to clear the vessel. The garage door under a black
canopy (0.8 m out), over it a glass door onto a balcony with a rail on its slab, a downlight under the canopy. Its drive
is the garage's own, the door's foot at its lowest ground.

**The kit** ([K]): knee braces under the eave slab along the front (from 0.75 m in, clear of a service line's hook) and
down the far end, kept 0.2 m and 1.0 m clear of the upper windows and their casings; timber strips up the brick between
the upper front's windows and at its ends, standing on a band along the first floor; three downlights under the box; the
deck's rails, the awning, the bulkhead, the tanks, the column; the annexe's braces, rails and lamp. There is no other
retrofit kit and no generic service run. Its unit's kit budget is 230 + 90 (`CR6_KIT`; 247-280 instances on six of its
houses in the lab).

**Shares**: over the lab's 10,000 rows (a detached craftsman unit), designs 2 0.081, 3 0.158, 4 0.109, 5 0.109, 6 0.109,
none 0.434. Forced round the slice, 6 stands on 177 of the 535 craftsman houses (0.33): the rest are too narrow for its
9 m front or the annexe.

**Cost**: detached near 1,106.3 triangles a house (budget 1,110), far 66.3: the detached far budget is raised from 66 to 67
for it. Design 6's house costs 1,848-2,038 near and 98-112 far on six lab houses.

**Checks**: `home_lab N` fails a design-6 unit without its box. `home_lab --panel craftsman 6` measures 44 proportions from
the mock-up and fails any out of range (the main, the box, the veranda, the deck, the stair head, the vessel, the annexe,
the door, no chimneys); all pass on six houses (seeds 0-2000). `city_test --zfight 8030 7480 22 inst --design craftsman 6`
round the panel's house finds 17 groups, none of the box, the deck, the stair head, the column or the annexe: litter and
road paint, the gutters' stop ends and the downpipes' shoes (every house's), rubble seams, and the awning's posts and the
rails resting on the deck (their undersides on its floor, as design 2's). Two the build fixed: knee braces through an upper
window's head casing, and the timber strips through their band. `ZF_PROBE=1` finds no lip in front of the annexes' doors.

## The craftsman's cantilevered section, attic room and half-round bay (HM10b4b)

Designs 3, 4 and 5 (panels 3-5; `home_cr3`, `home_cr4`, `home_cr5`) build themselves to the lab's mock-ups
(`pmodel_lab --vig craftsman3`, `craftsman4`, `craftsman5`), worked over boards S5r6XV24WqT2kcoA9nabXq and
DEQuaEc6ERQ94JjyBEapA6 and accepted on 2026-12-23 with every default as mocked. Each is an `HI_BOX` with `HInsert.design` 3-5
and its own `place_cr*`, `add_cr*` (home_shell_ins.c) and `cr*_dress` (home_insert.c); the panels' measures are in
residential-panels-na.md (CR3-CR5). All three are one storey (a storey and a half for 3 and 4) on a 12.5-15 m lot
(`home_plot_frontage`), 9-11.5 m across, set back for their verandas and steps where the plot allows; none has a chimney or
the generic service run, and none takes the retrofit profile. A front, yard or depth too small for one sends the owner to the
others (`cr_refuse`), the house drawn again.

**Design 3, the cantilevered section**: the house as built kept beyond the block, the main's end a third of the front
rebuilt as a flat-roofed precast box rising through the slope 0.4 m under the apex, its slab on three braces. A host that
is never live (`Solid.ghost`) keeps the block's faces from fighting the main's, the block's eaves are lifted clear of the
slope, and the gable's truss is kept short of the block. A loggia in
its front behind the breeze-X lattice (`hr_breeze_x`, a new X block in pmodel_retrofit.c, its webs and arms), the raked wall
leaning in from a rubble plinth past the end wall; over the veranda the precast section on the first piers and the raked
strut, downlights in its soffit; the door between precast cheeks. [K] two tanks, tilted solar and a Yagi on the block.

**Design 4, the attic room and the glazed gable**: the front gable's band of glass in steel bars under its truss (the
gable's ribbon goes); the attic room astride the ridge, its bands of lights stepping over the roofs (two convex openings a
band, split at the peak, their sills sloped), its slab on small brackets; the wall dormer at one end, its ridge level with
the room's roof's top; the precast beam over the veranda round the corner pier and back as a canopy, three solar panels
tilted on it; the louvre room in the veranda's corner with its own door; the stack with two tanks and their pipes; a Yagi.
The veranda's roof is flat under the beam; its piers are the end ones alone.

**Design 5, the half-round bay**: a hipped one-storey house whose front slope comes down over the veranda (`roof_of` moves
the main roof's front edge out to 0.2 m past the deck). The bay (r 2.4 m, 0.2 m past the end wall, its centre 0.4 m in
front of the wall) is a prism of ten facets: rubble, a precast sill band, casements in timber frames, a head band to the
soffit (far: five facets, the glass a prism). Over it the hip's corner is a cone round the bay's centre (`Roof.cone`): its
planes bound the body and the eaves block (`cone_eaves`), wedges of covering between the facets near, the slabs and gutters
cut at its radials. The breeze X blocks stand in front of the four facets by the end wall, five downlights in the cone's
soffit. The veranda runs from the far end to the bay on two piers under a timber beam; a shed dormer with a ribbon of lights
(`hs_ribbon`, the gable ribbon's way: one opening, the kit's frames side by side); a plant base behind the ridge with two
tanks, their pipes over the end wall's eave, forward and down to a meter (the end wall's windows by them left out); a steel
gate in the garden wall at the bay's end, drawn in over the bay where the wall left to the plot's edge would be too short
for its own pier.

**Shares**: over the lab's 10,000 rows (a detached craftsman unit), designs 2 0.081, 3 0.138, 4 0.088, 5 0.091, 6 0.109,
none 0.494. Forced round the slice, 3 stands on 261 of the 612 craftsman houses (0.43), 4 on 244 (0.40), 5 on 262 (0.43).

**Cost**: detached near 1,109.7 triangles a house (budget 1,110), far 67.7: the detached far budget is raised from 67 to 68
for the three (signed off at the board, AVudeu6NqpMczb29vPUm4G, 2026-12-23, with every call as built). On six lab houses each: design 3 1,069-1,533 near and 169-181 far, kit 139-169
(budget 230 + 60, `CR3_KIT`); design 4 2,355-2,884 near and 169-189 far, kit 157-168 (230 + 70, `CR4_KIT`); design 5
1,617-2,161 near and 197-217 far, kit 98-112 (within a unit's own 230).

**Checks**: `home_lab N` fails a design-3, -4 or -5 unit without its insert. `home_lab --panel craftsman 3`, `4` and `5`
measure 22, 25 and 24 proportions from the mock-ups (design 5's include that no two of the garden wall's piers overlap); all
pass on six houses each (seeds 0-2000). `city_test --zfight ... inst --design craftsman 4` and `5` round the panels' houses
(`ZF_TRIS` now names each kit instance's module) found and fixed: two neighbours' design-5 gates sharing a pier, the
dormer's five sashes' sills in each other's jambs (now the ribbon), the solar rack's short legs' foot plates on the canopy's
deck, and a rafter tail at a run's end that the search cut, its side in the thing's face (tails now kept a step back from
such ends, every house's). Left, as every house's: litter and road paint, gutters' stop ends, rubble seams where a veranda
meets the end wall, a stack's cap on its coping, and a rafter tail whose spacing lands its side on a gable wall's corner (TODO).

## Massing and parts

| Part | Size | Notes |
|---|---|---|
| Storey | 2.7-3.0 m floor to floor (old houses' tall rooms more: courtyard 3.2-3.6, colonial 3.3-3.8, shophouse 3.1-3.5, Middle East villa 3.0-3.3); 1-4 storeys (HM5e1) | ground floor 0.15-0.45 m above the garden (a step or a stoop; rowhouse stoops to 1.5 m; on the street line 0.05-0.15) |
| Storeys | 1 (mid-century low house, bungalows) to 3 (rowhouses, Georgian); 2 most | |
| Main volume | a rectangle, depth 7-10 m (terraces 8-11, mid-century low house 9-12) | |
| Roof | gable, hip or lean-to spanning the short side; pitch 25-50° (§13.5's 25° floor); span at most 12 m | mid-century low house 18-25°, a departure: real mid-century low houses are shallower than §13's floor; they are hips over short spans so they drain; HM5n2a: its front gable 12-18° (the user's), its flat roof open under deep eaves; the craftsman's porch roofs 15-24°; HM5n2b1: the builder's colonial's portico pediments 20-23° (real porticos are low), its front gable as low as 20 to keep under the ridge |
| Intersecting roofs | a wing's, outrigger's or rear extension's roof meets the main one: valleys, a lower ridge running in, a lean-to against a wall | HM3's hard geometry |
| Eaves | overhang 0.2-0.6 m (craftsman 0.6-0.9, georgian 0 behind a parapet) | soffit, fascia; rafter tails or brackets by style |
| Chimneys | stack 0.6-1.2 m wide, 0.45-0.6 m deep, 0.9-1.5 m over the ridge; a pot a flue | on a ridge, a gable end or a party wall, never mid-slope (§13.4) |
| Porch | depth 1.2-2.0 m; craftsman verandas to 2.5 m | over every front door |
| Bay window | projection 0.6-0.9 m (0.45 at least); square 1.8-2.7 m wide; canted set out from its front light, 1.1-1.5 m (1.0 at least, else square), its sides at 45 degrees, so 2.3-3.3 m overall; one or two storeys | inside the front yard, short of the boundary (no bay where the yard leaves under 0.45 m) |
| Window bay | 2.7 m (§13.7) | near: real reveals, glass set back 0.08-0.15 m, sills, frames, glazing bars |
| Door | 0.9-1.0 m wide (§13.5's 1 m clear with its frame), 2.0-2.1 m high | |
| Dormers | 1.2-2.4 m wide, gabled, hipped or flat | |
| Boundaries | walls 0.45-1.4 m, compounds' and China's 1.9-2.6 m, railings 0.9-1.2 m on a kerb, hedges 0.8-1.8 m, fences 1.2-1.8 m, gates 0.9-2.6 m (each sheet's: "Boundaries and gates") | na: mostly no front boundary (open, paved or gravelled fronts and driveway aprons; no lawns in a city since HM2b) |

## Materials

Fetched in HM3b (walls, roofs; the kit's in HM4), NB3's way: ambientCG sets (CC0) packed at 1024 by
`tools/pbr_pack.c` into `assets/materials/*.json`, every one a grain under the palette's colour (the shells'
colours stay the style's).

**The setting over the references** (the user, 2026-11-17: "consider our setting when selecting materials, the
setting should carry more weight than the mood board"). The mood board's houses are photographs of real, mostly
tidy suburbs; these stand in a rain-soaked megacity under a deck of cloud and its soot. So each set is the most
weathered that still reads as kept (the upkeep spread above: no derelict, few run-down): stained, sooted, mossed or
lichened, scuffed, never broken. Over the sets, painted colours are dulled a little (`houseSoot`: 18% towards
grey, 8% darker), and every wall carries the rain's runs and splashback by an amount each unit draws (a stand-in
for upkeep, which HM6 sets). The setting also moved the roofs a little towards the cheap: a quarter of Victorian
and a fifth of Georgian and builder's colonial roofs re-laid in concrete tiles, mid-century low houses partly tiles and sheet, a tenth of
craftsman roofs sheet.

| Surface | Set | Chosen for | Where |
|---|---|---|---|
| Old stock brick, stretcher bond | `house_brick` ([Bricks097](https://ambientcg.com/view?id=Bricks097)) | sooted, spalled, mortar smeared | the pre-war styles (Victorian, Georgian, rowhouse, inter-war, China, self-built: `HOUSE_COL_OLD`) |
| Wire-cut brick | `facade_brick` (Bricks085, the city's) | cleaner, later | post-war, modern, North American and the rest |
| Render and stucco | `house_render` ([Plaster007](https://ambientcg.com/view?id=Plaster007)) | rain-stained, blotched | everywhere |
| Pebbledash, roughcast, concrete block | `house_roughcast` ([Concrete035](https://ambientcg.com/view?id=Concrete035)) | mottled, dark | render colour f, every block wall |
| Cast concrete (F12) | `house_concrete_cast` ([Concrete036](https://ambientcg.com/view?id=Concrete036)) | dark, mottled, the formwork and tie holes drawn over | brutalist blocks' frames and bodies (`HWC_CAST`); the spandrels' enamel is the kit's paint (`HWC_ENAMEL`) |
| Bush-hammered concrete (F13) | `house_concrete_bush` ([Concrete037](https://ambientcg.com/view?id=Concrete037)) | struck to the aggregate | brutalist piers, columns, podiums, towers and shafts (`HWC_BUSH`) |
| Painted lap siding | `house_siding` ([WoodSiding009](https://ambientcg.com/view?id=WoodSiding009)) | paint dulled, boards' edges grimed | na craftsman, builder's colonial, mid-century low house, tripledecker; uk modern; Japan |
| Stone (ashlar, brownstone) | `facade_stone` (Tiles143, the city's) | stained limestone | rowhouse, seu, mena |
| Dressed stone | `house_ashlar` ([Bricks107A](https://ambientcg.com/view?id=Bricks107A)) | its own colours, block by block | the colonial arch's frame and low walls (`HWS_ASHLAR`) |
| Slate | `house_slate` ([RoofingTiles003](https://ambientcg.com/view?id=RoofingTiles003)) | streaked dark grey | uk, rowhouse, Japan |
| Concrete tiles | `house_concrete_tile` ([RoofingTiles009](https://ambientcg.com/view?id=RoofingTiles009)) | blackened, moss down the joints | uk post-war and modern, re-roofed Victorian and Georgian, na tract and ranch, sea, sas, ssa |
| Shingles | `house_shingle` ([RoofingTiles015C](https://ambientcg.com/view?id=RoofingTiles015C)) | dirty, lichen-spotted | na; ambientCG has no asphalt shingle, these square tabs read as one from the street |
| Plain clay tiles | `house_clay` ([RoofingTiles014B](https://ambientcg.com/view?id=RoofingTiles014B)) | old, dirty, lichen | uk inter-war, seu, mena, lat, sas, sea shophouses, China and Korea in part |
| Barrel and glazed tiles | `roof_tiles` (RoofingTiles012A, the city's) | the rolled form | na spanish; China, Korea and Japan's kawara |
| Corrugated sheet | `house_sheet` ([CorrugatedSteel003](https://ambientcg.com/view?id=CorrugatedSteel003)) | paint scuffed, dirt down its fall | sas, ssa, lat, Japan, Korea; some na |
| Bare clay brick (HM5b2d) | `house_clay_block` ([Bricks090](https://ambientcg.com/view?id=Bricks090)) | orange, mortar smeared over the faces, half rendered | lat self-built's walls and what their render falls to |
| Rubble stone (HM5n2a) | `house_rubble` ([Bricks089](https://ambientcg.com/view?id=Bricks089)) | squared rubble, its mortar pale and proud, lichen | na craftsman's basements, piers, parapets, cheek walls and stacks; the mid-century's chimney masses |
| Cedar shingles (HM5n2a) | `house_cedar` ([WoodSiding013](https://ambientcg.com/view?id=WoodSiding013)) | weathered, moss along the courses' butts | na craftsman's walls (0.6); the triple-decker's (HM5n2c) |
| Charred timber (HM5b2d) | `house_charred` ([Planks023A](https://ambientcg.com/view?id=Planks023A)) | rough boards, turned upright and tinted to char | Japan |
| Glazed tiles (HM5b2d) | `house_tile_*` (the user's art, `tools/tile_pack.py`) | grime, rain and spalling from the shader | seu townhouse, sea shophouse, mena villa and courtyard |
| Flat roofs | `roof_gravel`, `concrete` (the city's) | | everywhere |
| Timber (porch posts, fences), painted metal (railings, grilles), glass | the kit's existing materials (HM4) | | everywhere |

Not found on ambientCG: Flemish bond (stretcher bond stands in), an asphalt shingle (square tabs stand in), a
true pebbledash (a mottled roughcast). Rust-through sheet (CorrugatedSteel007B) was looked at and left for HM6's
run-down houses, not every sheet roof.

No one set over 40% of a house's visible surface (NB3's rule): a wall set and a roof set at most share most of it.

## Lights

| Light | Kind | Notes |
|---|---|---|
| Porch and entrance lamps | warm (2700-3000 K) bulkhead or lantern by the door, one a house | in the light table with ray-traced shadows; most on at night |
| Windows | lit at night by §13.7's share (~30-45% at 19:00, ~10% at 03:00) | a cheap room behind the glass: a curtain or blind and a lit back wall, not the office impostors |
| Street | the streets' existing lamps | |
| By day | the windows dark interiors, the porch lamps off | |

## Budgets

A suburb is vast and repetitive: a 110 m chunk holds 35-60 houses since HM2b's tight plots (41 a hectare of lot, 61
on the slice's block) and tens of thousands are in view from a rise.
That decides the shape of the budgets: the character is **instanced**, the merged shells are small, and the far
view is proxies.

| What | Budget | Why |
|---|---|---|
| Near shell (walls, roofs, reveals, merged; a near layer within ~150 m) | **1,100 triangles a detached house, 880 a semi half, 780 a terrace unit** (shared walls, narrower fronts); 1,090 before HM10b3b1's sunroom (the colonial's design 4: 1,089.8 to 1,093.4); 1,000 and 780 before HM7b1b's walls behind (home_lab: detached 967.7 to 1,071, semis 775.7 to 859, terraces 687.2 to 752); 770 before HM5n3b1's North American insertions; 735 before HM5n3a's North American boundaries; 1,200 before HM2b; 700 before HM5b2b drew the boundary copings' and pier caps' undersides; 725 before HM5d1's inter-war bay gables and Georgian balustrade piers (the semis' average 720.9 to 725.2) | 60 houses a chunk at ~850 = 51k triangles, 6.1 MB; ~12 chunks near = ~75 MB of the 504 MB pool |
| A tenement close (HM5d2) | **1,700 triangles near, 115 far, a close** (10.5-13.5 m of frontage, four storeys, two capped bays); its kit instances 230 x its frontage over 5 m | a close is two or three houses' frontage at the terraces' 120 triangles a metre near |
| Blocks of flats (HM8a) | **near 5,600 triangles a block of apartments, 12,100 of flats (about 220 and 195 a flat; the biggest 31,104 and 54,714); far 36 and 51; kit 16 and 6 instances; an estate chunk's near layer 25-36k triangles built in 15-20 ms** | home_lab 10,000 each and `city_test --home blocks`' timed chunks: under the suburbs' 30 ms a chunk |
| Balconies on blocks (HM8b1) | **near +747 triangles an apartment block with balconies, +1,537 flats (6,053 and 13,688 against 5,306 and 12,151 without); far unchanged; kit 84 and 183 instances a block, a section's most 341 and 937 (11 blocks in 20,000 over the kit budget: round balconies on both faces of a one-section tower)** | home_lab 10,000 each |
| The regions' kits on blocks (HM8b2) | **kit 117-339 instances an apartment block and 253-795 a block of flats by kit (North America's fewest, South Asia's most; 187 and 432 over the lab's mix of regions); a section's budget (8 + the kit's rate) instances a bay a storey, 2 blocks in 25,000 over it; near shells 5,908 and 13,336 triangles a block with the neon boards; estate chunks built in 19-26 ms (19-22 with Los Angeles' own), the worst suburb chunk 53 ms (39); the kit pass 0.05-0.22 ms in the board's views, whole frames within 0.26 ms of North America's (the barest kit)** | home_lab 10,000 each and 1,250 a kit; `city_test --home blocks 12 2 --kit K` |
| Lived-in blocks (HM8b3) | **kit 209 instances an apartment block and 404 a block of flats (the lab's mix, 600 a kind); near shells 6,273 and 14,328 triangles a block with the bin stores; at most 4 lamps a section lit (10 a void deck's), the rest glow; the library 545,000 triangles; frames +0.16 ms at a gallery block (3.61 ms), +0.20 at a void deck (4.97), -0.15 among the stores (6.25) against HM8b2's** | home_lab --blocks 600; `city_test --home blocks`; the board's night views, two runs each |
| The estates' ground (HM8c) | **the densest estate (129 pieces, 16 lamps, 11 bollards) +0.1 to 0.3 ms at night in the rain (5.30 and 5.50 ms against 5.20 and 5.17 with the ground off); the courts' surfaces in the streets' layer, the wall's piers and panels in the base layer, its railing kit instances** | `city_test --home blocks`; the densest estate's view, two runs each |
| Character kit (eaves parts, porches, bays, chimney pots, gutters, frames: instances of shared modules) | **150 instances a house** within 60 m; the module library under 20 MB over its levels, indexed | NB2's instancing; detail without the pool |
| Far shell (base layer, to the 1.9 km view distance) | **60 triangles a house** (walls, a roof prism, chimney boxes); home_lab holds a detached house's average to 63 (62.5 before HM5n3b1's North American insertions) | ~900 chunks in view: 60 x 60 x 3 x 40 B = 0.43 MB a chunk |
| A street of 40 houses | 34k merged triangles, 6,000 instances | the slice's street, HM5 |
| The pool at the worst suburban view | the residential layers under 150 MB; the whole pool under 90% | HM11: the homes layers 27-71 MB (met); the whole pool 4,100-4,293 of 4,300 pages at the inner pockets' air views (failed, left to a later optimisation pass) |
| Proxies (beyond the view distance) | **one prism a row, pair or detached house's block, not a box a house** | the proxies' pool holds 768k boxes and is already too small (TODO "Code structure"); a ring of suburbs 1.4 km deep on average round a 100 km city holds ~0.6M houses (HM2b: half the land, three times as dense) |
| Frame cost | **+0.5 ms on the ground, +1.0 ms from the air** at the worst suburban views (the 2.5 ms budget's share) | the vendors' gate settled at ~1 ms for a street of bars; houses are the whole view, so the per-house cost must be lower. HM11 measured +1.64 ms on the densest street (the kit about 1.4 of it) and +1.7 to +3.1 from the air and a rise (the far shells' geometry, the estates with them): accepted as measured at the sign-off, left to a later optimisation pass |
| Generation | **30 ms a chunk of 60 houses** | no per-house occlusion bake: the kit's modules carry theirs (baked once); a house's shell gets cheap per-vertex occlusion. HM11: a homes layer 16.7 ms mean, 33 p90, 62 the most (`city_test --home gate`, 359 chunks; 29.2, 63 and 137 before its fixes) |
| Collision | walls, porches' posts and steps, boundaries with their gates open | boxes from the plan |

## Captures and the comparison board

`city_test --home` prints the views (`view NAME --cam X Z YAW PITCH EYE_Y`): the slice's frontage from the street at
3 and 10 m (looking in at a house front 6 m back, turned off the front if a line of sight needs it), 30 and 100 m down
the street (at the pavement in front of the slice: since HM3a the houses across the street stand where those views
were), one from the air (150 m out, 90 m up) and one over the roofs (40 m out, 22 m up: HM3b). `--home ARCHETYPE --style STYLE` forces them in the game too (`--home-arch`, `--home-style`), so another region's style can be shot in Los Angeles.

```
python tools/home_capture.py LABEL [--only noon|dusk|night] [--home ARCHETYPE --style STYLE]
python tools/home_board.py LABEL [--region na|uk|...]
```

take every view in three lights (noon, dusk at 17:05, night in rain at 18:50; the city keeps Los Angeles' time) into
`build/home/LABEL/`, then lay one board per light: the five views along the top and the region's references below.
Each HM step captures under its own label (`hm0` is the block as `fill_estate` builds it today, the baseline).

## The judgement

At each sign-off (HM4, HM5, HM6, the HM11 gate) the user judges the board against the references and the office
impostors. What fails the slice:
- a house that reads as a box with a texture (no eaves shadow, no reveals, no roofscape), within 30 m;
- a street of identical houses (a row is built as one, but owners change doors, porches and windows);
- anything through a roof plane or another part; a chimney mid-slope; a door with no path or porch;
- a suburb that reads as a postcard: no dishes, cables, bins or wear at all;
- or derelict: run-down is the minority, never abandoned.
