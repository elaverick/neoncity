# North America's retrofit panels: the inventory (residential roadmap HM10b0)

The contract for HM10b (`~/.claude/plans/residential-buildings.md`, section "HM10b"): every visible feature of the
triple-decker's, colonial's and craftsman's sheets' panels 2-6, numbered, with its proportions, read off the panels in
`docs/reference/international-residential`. Each later milestone's board ticks its designs' lists item by item; nothing
on a list is dropped without the user's word, and nothing is added that no panel shows. The user confirmed the lists on
2026-12-21 with corrections (taken in: the drum's roundness and its corner, TD6's buttress, the colonial's portico, front
gable and dormers, colonial 3's stone round and over the room, colonial 4's grand sunroom, craftsman 3's cantilevered
section, craftsman 4's dormer, added storey and boxed porch, craftsman 5's two-storey bay).

**How the lists read.** Proportions are fractions of the house's main front as the panel shows it: **W** its width (the
main block's, the triple-decker's whole front), **H** its height from the ground to the eaves or the parapet's top.
Storeys are counted as the panel draws them. "Left" and "right" are the viewer's, facing the panel. The panels' planting
(plants, planters, planted roofs) is left out of this pass (the user, 2026-12-21) and not listed. **[K]** marks the
shared kit (HM5c1: tanks, solar, aerials, lanterns, meter boxes), already placed by the retrofit grammar; a design keeps it
where its panel draws it. The panels are AI drawings: their perspective and sizes are inconsistent by about 15%, so a
proportion here is a target with that tolerance, not a measurement to the centimetre.

**The cameras** (`src/gen/home_design.c`, measured by vanishing points off each panel): the eye's height, its bearing off
the front's normal (the side it stands to), the horizontal field, the horizon's place down the frame.

| Sheet | Panels | Eye | Off the front | Field | Horizon |
|---|---|---|---|---|---|
| Triple-decker | 1-6 (one camera) | 1.6 m | 23°, its right side in view | 24° | 0.84 |
| Colonial | 1-3, 6 | 1.2 m | 14°, its right side in view | 22° | 0.82 |
| Colonial | 5 | 1.2 m | 10°, its right side in view | 22° | 0.82 |
| Colonial | 4 | 1.2 m | 30°, its left side in view | 26° | 0.82 |
| Craftsman | 1-6 | 0.8 m | 32°, its right side in view | 30° | 0.85 |

The panels' cameras stand 30-40 m off (long lenses); home_lab `--panel` uses them as they are, and the game's `home_panel`
view (`city_test --home --design STYLE N`) stands as far back on the street as the line of sight allows and widens the
field to frame the house the panel's way. Captures: `python tools/panel_capture.py LABEL` (the panel | noon | dusk | night
| the lab's render, `build/home/LABEL/panel_STYLE_N.png`).

## The hosts (panel 1, the house as built)

### TD1: the house as built
1. 3 storeys over a raised basement on a stone plinth; W about 0.55 of H (tall and narrow).
2. A gable to the street with a lunette window.
3. The porch stack on the left (0.45 W): three decks with turned posts and rails.
4. The canted bay on the right, full height.
5. Shingle.
6. The stoop's stair to the first deck.
7. [K] a tank and aerials on the roof.
8. A pipe run down the right corner to a meter box.

### COL1: the house as built
1. 2 storeys, a brick front, shutters, 5 bays.
2. A front gable over the main block's middle bays, its face in the roof's front slope.
3. A pedimented portico on 4 columns in the middle, under its own pitched roof.
4. A hipped roof.
5. The garage wing to the right (0.55 W wide, 1 storey, a double door).
6. [K] a tank and solar panels on the roof.
7. Pipes from the tank over the eaves on the right.

### CR1: the house as built
1. 1.5 storeys (a bungalow: the eaves at 0.35 of the ridge's height).
2. A deep front gable with brackets and a wide ribbon window in it.
3. The porch across the front on 3 tapered posts over stone piers.
4. Stone porch walls and garden walls.
5. The stair to the porch.
6. [K] a tank and solar panels on the back roof.
7. A thin pipe down the right.

## Triple-decker

### TD2: the concrete stack and front
1. Flat roof with a parapet in place of the gable (the roof line at the old eaves +0.6 m).
2. The porch stack rebuilt in concrete: thick slabs (about 0.35 m) at each deck, square piers (0.4 m) for the posts.
3. Pierced breeze-block panels across the right half of each upper deck's front; rails on the rest.
4. Downlights under each deck's slab.
5. The front clad in large concrete panels (about 1.2 x 0.9 m), the bay too. (The panel's band of red brick spandrels up
   the bay's side dropped at HM10b2a's board, 2026-12-21: it did not read right.)
6. The canted bay kept, its windows framed in the panels.
7. A railed roof deck over the stack.
8. A bundle of 3-4 pipes full height at the front's right corner (one about 0.3 m across, the rest 0.1-0.15 m), from the
   roof's tank over the parapet to a meter cabinet at the foot, clipped up the wall.
9. [K] a big tank and a plant box on the roof.
10. The stone plinth and the stoop's steps with steel rails.

### TD3: the drum
1. A concrete drum in the bay's place at the front's right (0.45 W across), the full height and about 1 m over the roof slab,
   its top a clerestory band of glass.
2. The drum truly round: its plan a full half-circle or more, one continuous curve (not the canted or rounded bay's shallow
   front).
3. The drum runs to the front's right corner: its glass wraps on round the corner into the side wall, with no hard corner of
   the main wall standing past it.
4. Ribbon glass round the drum at each storey (about 8 mullions in view), deep concrete spandrel bands between (0.35 of a
   storey) with horizontal louvre grooves.
5. A stone base course under the drum (to the first floor's sill).
6. The stack rebuilt in steel: slim posts and rails under a flat cantilevered roof slab with downlights.
7. A curved rail round the roof's edge.
8. A tall panel of horizontal louvres down the right side, beside the drum.
9. Pipes from the roof curving round the drum's crown and down the right side to a cabinet.
10. Flat roof; the gable gone.
11. [K] aerials on the drum's top.

### TD4: the buttresses
1. Two parallel raked concrete buttresses flanking the stack, panelled: plumb across the front, each raked towards the
   pavement alone, its front about 1.2 m past the stack's slabs at the foot and 0.15 m at the top (amended at HM10b2b,
   2026-12-21, at the user's word: the list's "leaning to the right, about 1.4 m deep at the foot and 0.6 m at the top"
   was built as a lean along the front; a buttress stands out from its wall and leans nowhere else).
2. Breeze block in cutouts through the right (inner) buttress, which stands against the bay: an opening through it a
   storey, framed in its concrete, breeze-filled on the upper two; at the ground the opening left open (the gap), a
   black-painted steel rail across it in the buttress's plane (amended at HM10b2b, 2026-12-21, at the user's word, from the
   panel marked up: the list's "in the wedge between the right buttress and the bay" was built as a wedge of its own; there
   is none).
3. The decks spanning between the buttresses, with rails.
4. A solar glass pergola over the roof deck, lit beneath (about 8 downlights).
5. The bay framed in concrete bands at each floor.
6. Flat roof.
7. [K] a tank and a plant box on the roof.
8. Pipes down the far (right) corner with boxes at the foot.
9. The stone plinth kept.

### TD5: the cornice slab
1. The lightest design: the body, its shingle and the bay kept.
2. The gable replaced by a flat roof under a deep cornice slab (0.6 m deep, 0.8 m out) on about 10 brackets.
3. The stack's own roof lower than the main cornice.
4. The stack's posts rebuilt as square panelled concrete piers.
5. [K] a tank on the roof.
6. Pipes and a box down the right side.

### TD6: the tower
1. A solid concrete tower on the right (0.36 W), a storey over the roof, in precast panels.
2. A raked buttress on the tower's left, from the ground up to the stack's roof slab (amended at HM10b2b, 2026-12-21: the
   panel draws it to the slab; the list had "to the second floor"): TD4's buttress, less pronounced (slimmer and less raked);
   one kit piece with TD4's at other parameters, plumb across the front and raked towards the pavement alone as TD4's.
3. A breeze strip up the tower's front (an X pattern, 0.12 W wide, from the first floor to the top).
4. Slit windows up the tower's side.
5. The entrance in the tower's foot with a flat canopy and a downlight.
6. A flat roof slab cantilevered over the stack with downlights; a roof rail.
7. The stack kept to its decks and rails.
8. [K] an AC box on the tower's top.
9. Pipes on the far right with cabinets.
10. (Not on the confirmed list, added at HM10b2b and marked on its board for the user's word: the main's front clad in the
    tower's precast panels behind the stack, as the panel draws it. The entrance moved into the tower's foot, the tower the
    common stair, at the user's word at HM10b2b's start: the stack's ground deck railed across, the ground flat's own door
    onto it.)

## Colonial

### COL2: the breeze tower
1. A concrete tower between the main block and the garage wing (0.27 W), its top about the ridge's height (the user at
   HM10b3a's board: not over it).
2. A grid of ornamented breeze blocks (a rosette in each) across its front, 4 across, from the first floor's sills up to
   its top (the user at HM10b3a's board: not from a new storey over the eaves).
3. A tall window up its side over the grid's height.
4. [K] a tank and pipes on its top.
5. The main block re-clad in clapboard.
6. Two dormers on the main roof.
7. The pedimented portico on its columns kept, under its pitched roof.

### COL3: the stone mass and glass room
Rebuilt from the lab's mock-up (`pmodel_lab --vig colonial3`), which the user drew against their front, side and top
views of the panel and approved at HM10b3a's board ("Amazing, love it. Make it so."). The mock-up's proportions are the
contract; `home_lab --panel colonial 3` measures each.
1. The front: the ground floor built out 1.0 m across the main's whole front under a 25 degree lean-to; the front gable's
   section (0.68 W, its end at the stone's end) built out 0.3 m over the door, its pediment and roundel on it, the door
   and portico at its middle, the portico's roof running back into the section's wall.
2. The main hipped at its far end (a half-hip: a gable at the stone's end, a hip at the other), its rear wing at the
   stone's end, hipped at its back.
3. The chimney breast in crazy paving (ambientCG, the user at HM10b3a's board; its stones 3/4 of the first size at round
   3), 1.4 m outside the end wall, its front with
   the section's, from the ground to 0.25 m over the eaves; its shoulders weathered back 1.35 m to the stack, 2.0 m deep on
   the ridge's line, 1.4 m over the ridge, capped.
4. A thin concrete slab (0.3 m) at the first floor, its front 1.3 m behind the breast's, 3.1 m past the end wall, over
   the garage (set back 0.2 m behind the stack, eaves 2.55 m); two downlights under it. The garage's roof slopes front
   and back alone, its ridge along it run up 0.15 m into the slab, so the slab and rooms sit on it (the user at the board's
   round 3: a hip's ends left the glass room hovering); a gable at its outer end.
5. The glass room on the slab against the breast, 1.5 m past it: its front glass to 0.25 m under the eaves, a flat line
   across and a slope down to it (the bridging slope from the main's pitch), a level roof behind, dark steel mullions.
6. The box room behind it on the slab, 1.2 m back, one window to the side, its roof under the main's eaves.
7. [K] a header tank on the stack's cap; a steel tank on a stand on the back slope and a horizontal vessel by it, piped
   to the header; pipes from under the slab to the ground, into the slab and out of the gable; a meter on the end wall;
   solar tubes on the rear wing's outer slope; an air conditioner on its pad by the garage; a lantern on the breast.
8. Its lot: 17.5-20 m (the city draws the plot's design first and gives design 3 alone the wider lot); a narrower plot
   (a row's end cut short) builds the house as built.

### COL4: the sunroom
1. Seen from the left: a glazed sunroom across the left wing at the upper floor, wider than the wing (about 1.3 x).
2. A grand room, not a box: generous height, a heavy frame, fine glazing; it reads as the house's best room.
3. Thick concrete slabs above and below it (0.4 m), a heavy frame.
4. Full-height glass, about 8 mullions in view.
5. A rail across the glass at three-quarter height.
6. A sloped roof over it.
7. A concrete parapet box over it.
8. The wall under it clad in concrete.
9. [K] a tank; pipes.
10. The portico and the garage kept.

### COL5: the arch
Rebuilt from the lab's mock-up (`pmodel_lab --vig colonial5`, signed off on board 9etoG1gys7hwqfRzSVkvqb). The mock-up's
proportions are the contract; `home_lab --panel colonial 5` measures each.
1. The main: two storeys, hipped, with no front gable, no portico and no chimneys. It is 12 m by 9 in the mock-up; the game
   makes it as deep as the cross roof needs to meet the street slope short of the ridge (about 0.74 of its width), which
   leaves a ridge of about 3 m.
2. The frame: the main's middle rebuilt in dressed stone, 0.42 of the front, centred on the door, 1.5 m proud. Two piers
   stand either side of a round-headed opening 0.6 of the frame wide, its crown 0.6 m over the eaves. Over it is a gable
   at 50 degrees from 0.2 m over the roof's eaves edge, its coping meeting the ridge, and a cross roof behind it running
   back into the street slope. There is a slit near the apex and one up the pier away from the wing, and a lantern on
   each pier.
3. The entrance in the opening: glass 0.2 m out past the eaves, the reveal about 1 m deep. A double door with a transom runs
   up to a cast box across the opening (0.3 m under the first floor to 0.6 m over it), with a downlight under the box. Over
   the box is an arched window in black steel: three mullions, two transoms and a bar round the arch. A landing rises
   into the reveal, with steps down to the path.
4. Low cast walls stand in the front yard either side, 1 m past the frame. The one on the wing's side runs short of the
   drive and has a breeze band in it.
5. The garage converted (the user's call): a wing 2 m wide at the main's end, 0.8 m back from the front, one storey of
   rooms up to the first floor. A breeze screen sits over glass across its front and a tall window runs down its outer
   side. A cast band runs round its roof, and a balcony sits on it behind a short breeze rail. The upper storey is set
   1.4 m behind the wing's front and rises 0.6 m over the eaves under a cast slab; its front is a breeze screen over
   glass and its outer side is breeze. A glazed door leads from the main's first floor onto the balcony. The car stands
   on the drive.
6. [K] a plant box on the ridge, a Yagi aerial beyond it (away from the wing), two solar panels tilted on the upper
   storey's slab, and three pipes from the box along the ridge, down the hip on the wing's side, over the eaves and down
   into the balcony's floor.
7. Its lot: 17.5-20 m (designs 3 and 4's), and it is set back to 3.2 m where the yard is shallower and the plot's depth
   allows. A plot too shallow to set it back draws design 6.

### COL6: the pylons and the service tower
Rebuilt from the lab's mock-up (`pmodel_lab --vig colonial6`, signed off on board 9etoG1gys7hwqfRzSVkvqb) and changed at
its own board (V7bXdXt5CEiF2AB8Cvsr9U). Round 2 took the mock-up's glass gable off the door, and round 3 its hip and
one-piece tower; the mock-up still has all three. The mock-up's proportions, as the board changed them, are the
contract; `home_lab --panel buildercolonial 6` measures each.
1. The main: two storeys, side-gabled (its roof sloping front to back only), with no front gable, no portico and no
   chimneys, at least five bays (10.4 m). The door is at about 0.71 of the front, beside the tower, with a fanlight and an
   iron lantern either side. Four windows run upstairs and three down, the tower hiding the fifth bay. Two gabled
   dormers.
2. Two tapered cast pylons, 1.3 × 1.2 m at the foot and 0.84 × 0.8 m at the head, their heads 0.4 m under the first
   floor, their middles 2.6 m out: one 0.45 m in from the far end, one on the bays' boundary three of five from it. On
   each, its own cast beam, square ended 0.3 m past its head and rising back to the wall, its top under the first floor's
   sills (the far one 0.5 m square, the door's 0.6 m).
3. A frosted glass lean-to on steel the front's whole length, from the far beam to the tower, the beams standing up
   through it and the door under it (round 2: no gable over the door). Past the door's pylon it rests on an edge rafter
   along the tower's face. Downlights under it.
4. A raised terrace at the plinth's height, 2.9 m out, from the far end to the tower, behind a low wall 0.5 m high along
   its front. Its open end is at the tower, and the steps come up onto it in front of the tower from the drive's side
   (round 2). The door's path runs to their foot.
5. The tower at the garage's end, its inner face 0.2 W in from the end, past the end wall by the verge's reach, in three
   parts (round 3):
   - the front part, its inner 0.55, 1.2 m proud, its front's top just over the eaves, its top climbing back at the
     roof's pitch, with lit slits up its side towards the garage;
   - the slim shaft, about 1.3 × 1.8 m, set back where the front part's top reaches the ridge's height, rising 1 m over
     the ridge under a cast cap;
   - the secondary tower behind the shaft and 1 m past it over the garage, rising out of the garage's roof, its top
     level with the dormers' tops.
6. Everything cast in precast cast stone (cream, cool grey or buff); the steel dark; the glass frosted.
7. [K] a steel tank on the shaft's cap; four pipes from it out over the cap's edge and down between the shaft and the
   secondary tower into the garage's roof (to a cabinet at the shaft's foot where there is no garage roof).
8. The body kept; the garage always built at the tower's end (a double where the main still has 11 m beside it, else a
   single), at least 1.3 m behind the front.
9. Its lot: 17.5-20 m (designs 3-5's), and it is set back for the porch where the yard is shallower than it needs and the
   plot's depth allows. A plot too shallow for that, a main under five bays or a one-storey house stays as built.

## Craftsman

### CR2: the added storey
Rebuilt from the lab's mock-up (`pmodel_lab --vig craftsman2`, accepted on board 2JTLhkRbJypXNUEsm3cTjx on 2026-12-23,
every question as mocked; the hatch and the solar awning the user's answers). The mock-up's proportions are the contract;
`home_lab --panel craftsman 2` measures each.
1. The house: a storey and a half, front-gabled (pitch 30-34 degrees), its gable kept on 0.64 of the front (W, at least
   8 m) at one end. The rest is rebuilt as a block in precast panels (cream, buff, warm or cool grey) against the gable's
   end wall: under the box it is a storey to the box's soffit; behind it it is two storeys under a low roof (15 degrees),
   gabled against the box's back and hipped at the house's. No chimney.
2. The veranda across the whole front, the gable's and the block's, 2.0-2.5 m deep, under its lean-to. The door is in
   the gable's front, 0.35 m in from its end by the block. The house is set back for the veranda and its steps where the
   yard is shallower than they need and the plot's depth allows; its lot is 10.5-13 m.
3. The box: 0.43 W at the block's end, its inner face over the gable's roof, from 1.3 m proud of the front (out over the
   veranda's roof) back to 3.5 m behind it. Its soffit is 0.25 m over the veranda's roof at the wall and 0.2 m over the
   gable's eaves at least, downlights under it. Then a 0.7 m precast band, the glass 2.0 m tall set 0.1 m in, a 0.3 m
   head band, and a 0.35 m roof slab out 0.35 m (0.2 m at the back).
4. Its front: the frame's inner wall (0.25 m), a timber louvre panel over the glass up to 1.4 m across, a 0.3 m mullion,
   then the corner window round the outer corner and 2.2 m back down the side, the side wall behind it. Dark steel bars:
   three lights on the front, two down the side, a transom 0.45 m under the head.
5. The deck on the gable's roof beside the box: a base clad in the house's boards, from the eaves up to its timber floor
   0.25 m over the apex, 0.3 m in from the gable's outer wall to the box, 0.7-3.3 m behind the front. A sliding glass
   hatch in its floor 1.0 m from the box, over a stair up from the attic, its lid sliding towards the gable's far end. A
   steel rail round its open sides.
6. The solar awning over the deck: four posts, the panels level 2.45 m over the floor, a fascia, downlights.
7. [K] two steel tanks and a Yagi aerial on the box's roof. A big pipe from the outer tank back to behind the side glass,
   out past the box's outer face, down it to under the box, forward along the block and down to the ground in front of
   its window; a flange on each leg, a meter beside its foot. It replaces the generic service run.

### CR3: the cantilevered section
Rebuilt from the lab's mock-up (`pmodel_lab --vig craftsman3`, accepted on boards S5r6XV24WqT2kcoA9nabXq and
DEQuaEc6ERQ94JjyBEapA6 on 2026-12-23, as built). The mock-up's proportions are the contract; `home_lab --panel craftsman 3`
measures each.
1. The house as built kept whole beyond the block: its front gable, a storey and a half, the ribbon in the gable; 9-11.5 m
   across on a 12.5-15 m lot, 8.5 m deep at least, 1.5 m clear on the block's side for the raked wall's foot. No chimney.
2. The block: the main's end, a third of the front (never closer than 1.65 m to the gable's middle, so its ribbon stays),
   rebuilt 5.5 m back from the front as a flat-roofed precast box rising through the roof's slope, its top 0.4 m under the
   apex. Its roof slab 0.3 m thick, out 0.7 m over its side and back on three braces, 0.1 m past its inner face over the
   main's slope.
3. Its front a loggia 0.6 m deep (its corner pier, sill and head band 0.15 m proud of the front), two windows in its back,
   three in the block's side; the breeze-X lattice across it to the raked wall.
4. The raked wall: a precast slab in the front's plane, its foot on a rubble plinth from 0.3 m in from the end wall to
   1.0 m past it, leaning in to the block's corner (1.3 m in at its top), 0.2-0.35 m about the front's plane.
5. The veranda from the far end to the strut's plinth (0.7 m past the block's inner face), 2.8-3.2 m deep, its first
   piers kept (none at the strut's end). The section over it: a precast slab from 0.4 m past the far wall to the pier, its
   fascia 0.8 m deep round its front and far end, its underside 2.4 m over the deck, downlights in its soffit; carried at
   its end by the strut, a precast fin the veranda's depth leaning in 0.85 m from its foot.
6. The door 1.3 m short of the block, its steps between precast cheeks 0.4 m over the deck; nothing stands across them.
7. [K] two tanks, tilted solar panels and a Yagi aerial on the block's roof.

### CR4: the attic room and the glazed gable
Rebuilt from the lab's mock-up (`pmodel_lab --vig craftsman4`, reworked over four rounds on boards S5r6XV24WqT2kcoA9nabXq
and DEQuaEc6ERQ94JjyBEapA6 and accepted on 2026-12-23: the room lower, the side gable raised to meet its roof at the peak,
the stack's pipework read as tanks, the brackets the size of a pane). The mock-up's proportions are the contract;
`home_lab --panel craftsman 4` measures each.
1. The house: a storey and a half, front-gabled at 30 degrees, 9-11.5 m across on a 12.5-15 m lot, 9.8 m deep at least,
   1.5 m clear on the louvre room's side. No chimney.
2. The front gable glazed: a band from 0.25 m over the eaves to 2.05 m, 0.3 m in from the verges, in steel bars, under
   the gable's truss.
3. The attic room: a flat-roofed room of the house's boards astride the ridge behind the gable, 0.56 of the front from the
   far end, 1.4-6.6 m behind the front; its floor at the attic's, its top 2.37 m over it (0.63 m over the gable's apex); a
   0.15 m roof slab out 0.9 m on small brackets the size of a pane. Bands of lights round it in stepped steel frames, their
   sills 0.85 m over the roofs they rise from, heads 0.22 m under the slab, stepping over the slopes.
4. The wall dormer at the room's end: 0.8-5.2 m behind the front, its eaves 1.5 m out, its ridge level with the room's
   roof's top; a 0.45 m overhang and 0.6 m barges, a truss and two braces on its face; its roof runs into the room.
5. A precast beam over the veranda from 0.3 m past the far end round the corner pier (0.45 m out) and back along the side
   as a canopy 3.6 m long (0.55-0.95 m past the end wall), its face 0.6 m deep, its top 0.2 m over the eaves. A rack of
   three solar panels tilted 15 degrees on the canopy; downlights under both.
6. The veranda across the front, 3.0-3.4 m deep, end piers only. The door 0.6 of the front from the far end.
7. The louvre room: a boxed room of timber louvres in the veranda's corner at the dormer's end, 2.45 m deep from 0.69 of
   the front, its own door; it hides the front door from the panel's view, as on the sheet.
8. The stack behind the room (0.67-0.81 of the front, 7.7-9.0 m back), its top 0.6 m over the room's walls. [K] two tanks
   on it, three pipes and two flanges; a Yagi on the slab's far front corner.

### CR5: the half-round bay
Rebuilt from the lab's mock-up (`pmodel_lab --vig craftsman5`, accepted on boards S5r6XV24WqT2kcoA9nabXq and
DEQuaEc6ERQ94JjyBEapA6 on 2026-12-23: the bay meets the end wall as it starts to curve back, its orange stand-ins
casements). The mock-up's proportions are the contract; `home_lab --panel craftsman 5` measures each.
1. The house: one storey, hipped at 30 degrees, 9-11.5 m across on a 12.5-15 m lot, 9 m deep at least, 1.3 m clear on the
   bay's side. Its soffit 2.95 m over the plinth, the eaves out 0.8 m. No chimney.
2. The front slope carried down over the veranda: its fascia 0.2 m past the deck, the soffit level with the house's.
3. The bay round the front's corner at one end: a half-round of radius 2.4 m, its centre 0.4 m in front of the
   wall and 0.2 m out past the end wall, so it meets the end wall 0.56 m behind the corner as it starts to curve back (about
   0.4 of the front). Rubble to a sill 0.75 m over the plinth, a precast sill band, ten casements in timber frames set
   0.12 m in, a head band 0.45 m to the soffit.
4. The breeze X blocks in front of the glass on the four facets nearest the end wall.
5. The hip's corner over the bay rounded into a cone round the bay's centre, its eave 0.6 m out from the bay; five
   downlights in its soffit.
6. The veranda from the far end to the bay, 3.2 m deep, on two piers under a 0.4 m timber beam. The door 0.23 of the
   front from the far end.
7. A shed dormer in the front slope, 0.16-0.59 of the front, five lights, its face 0.6 m in front of the wall.
8. A plant base behind the ridge (0.64-0.9 of the front, 4.4-6.6 m back), its top 0.7 m under the ridge. [K] two tanks on
   it, their pipes over the end wall's eave, forward 1.3 m and down the wall to the ground, flanged; a meter where they
   come down. The end wall's windows are left out by the pipes.
9. A steel gate at the bay's end of the garden wall, 1 m wide, its opening from the end wall's line out into the side yard.

### CR6: the cantilever and the service column
Rebuilt from the lab's mock-up (`pmodel_lab --vig craftsman6`, accepted on board 2JTLhkRbJypXNUEsm3cTjx on 2026-12-23,
every question as mocked; the stair head's door, the solar awning and the wooden deck the user's answers). The mock-up's
proportions are the contract; `home_lab --panel craftsman 6` measures each.
1. The house: two full storeys, 9-11 m across on a 17.5-20 m lot, 7 m deep at least. Its upper storey in brick (the
   house's boards below), under a flat precast eave slab 0.35 m thick out 0.9 m on knee braces along the front and down
   the far end, no parapet; timber strips up the brick between the upper windows and a band along the first floor. No
   chimney.
2. The veranda across the whole front, 2.4-2.9 m deep, under a lean-to at the style's least pitch (15 degrees) stopped
   at the box's inner face with a fascia. The door is under the box, 0.6 m in from its inner face. The house is set back
   for the veranda and its steps where the plot allows.
3. The box: 0.46 W at one end, 0.05 m proud of the end wall, from 0.1 m short of the veranda's front back to 3.0 m
   behind the house's front. Its soffit 0.15 m over the veranda's eaves (and 0.1 m at least under the first floor),
   downlights under it; a solid precast parapet to a sill 1.3 m over the first floor, then the glass to 0.2 m over the
   house's eaves, a 0.3 m head band and a 0.35 m slab out 0.4 m (0.2 m at the back). Its front: a 1.1 m solid at the inner
   end, the glass to the outer corner and 2.2 m back down the side; dark steel bars, a transom 0.45 m under the head.
4. The deck on the house's flat roof: timber, 0.8 m in from the far end to 0.2 m short of the box, 1.1-5.2 m behind the
   front, with a strip behind the box to the stair head. A steel rail round its front and far side.
5. The solar awning over the deck: posts, the panels level 2.45 m over the floor, a fascia, downlights.
6. The stair head behind the box (0.2 m behind its back), 2.6 m across and 2.6 m over the deck, 3.2-5.8 m behind the
   front: its door out onto the deck, a bulkhead over it, a precast cap. [K] two steel tanks on the cap.
7. The service column down the end wall: a tall steel vessel (its top 0.6 m over the box's slab) on brackets, three big
   pipes from the tanks over the cap's edge and down the wall to the ground, flanges on them, a cabinet at their foot and
   a meter. It replaces the generic service run.
8. The annexe 1.1 m off the end wall, 3.6 m across, set back 4.4 m, 5.5 m deep at least: two storeys, front-gabled
   (25 degrees), its upper floor 0.5 m under the house's, its ridge under the eave slab's top. A garage door under a
   black canopy, a glass door over it onto a balcony with a rail.
9. The porch's piers and steps kept.

## The pipework counts

The panels (1-6) of each North American sheet with a run of pipes down a wall (HM10b1's shares):

| Style | Panels with a run | Count |
|---|---|---|
| Triple-decker | 1, 2, 3, 4, 5, 6 | 6 of 6 |
| Colonial | 1, 2, 3, 5, 6 (4's pipes stop at its roof) | 5 |
| Spanish colonial | 3, 4, 5, 6 | 4 |
| Brownstone | 2, 4, 5, 6 | 4 |
| Craftsman | 2, 5, 6 | 3 |
| Mid-century | (pipes only round the roof's tanks on all six; none clearly down a wall) | 1 (the plan's; 0 by the panels) |
