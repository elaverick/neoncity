# TODO

## Snagging

Bugs to fix one by one, each committed and pushed before the next. Fixed ones leave the list (the commits record them).

1. **Base layers over the page cap.** Chunks (-31, -46) and (-30, -53) build 494k and 475k vertices in their base
   layer, over MAX_CHUNK_PAGES (393k), and the streamer truncates them ("chunk (cx, cz) layer 0 too large", logged
   every time they upload: 800+ times in a capture from the market arcology's noodle hall, 1-2 km away). Found during
   SF5b; not the halls' (no hall near them). Find what fills them before raising the cap. Also round the estates
   (HM8's and HM9a1's captures alike): (83, 14) 443k, (89, 26) 511k, (93, 19) 408k, (-17, -94) 498k.
   HM9a3 (2026-12-20): with `--home-block brutalist` the truncation shows: round (93, 19) a forced suburb's point and deck
   blocks stand without walls, their balconies and rooms in the air (`--cam 10840.80 2874.90 329.1 10 -31.15`); HEAD alike,
   the same 407,577 vertices, so not HM9a3's. The far shells go in first, so it is the base layer's later geometry cut.
2. **Street-lamp arms z-fighting.** The z-fight scan finds two lamps' arms flush at one spot, 7.6 m up on the street in front
   of HM9a2a's horseshoes (MAT_METAL 4, six pairs: `city_test --zfight 65286.03 8715.76 4` and `63996.48 8677.63`, LA's frame).
   Outside the estates' lots; not the horseshoes'. Find which lamps are placed on top of each other. HM9a2b (2026-12-15):
   it may be every lamp column rather than two lamps: within 110 m of a forced ring (`city_test --zfight 10545.81 2778.42 110
   brutalist ring nokit`) 196 pairs, three at each column's head, the estates' court lamps among them; check the column's model
   first.
3. **A porch stack's dentil cornice flush with its roof.** The triple-decker's panel 1 stack (HM5n3b2: `dentil_run` round the
   stack's front in home_region.c `tripledecker`) has the cornice's top at `p->top`, in the plane of the stack's flat roof
   over it: 7-18 pairs a stack facing up (kit PMK_H_CORNICE_DENTIL on house surfaces 2, 18, 34), seen from any window or
   roof above. Found by HM10b2a's kit scan (`city_test --zfight 8180.5 7467.8 2 inst --design tripledecker 2`: the forced
   style's gabled semis by the slice's design house, which HM10b2a does not touch; the cornice's line is HM5n3b2's). Drop
   the cornice a centimetre under the roof's top, or stop the roof's top at the cornice's back.
4. **The canted bay's kit overlapping at its mitres.** The triple-decker's canted bay as built: its sash windows
   (PMK_H_WIN_SASH), timber sills (PMK_H_SILL_TIMBER) and bay cornices (PMK_H_BAY_CORNICE) each overlap their neighbour's
   downward faces where the bay's faces meet (30, 42 and 69 pairs, facing down: seen from below at the bay's foot or from a
   window under it). A fence board against a gate's brace (PMK_R_FENCE_BOARD, PMK_R_GATE_BRACE, 24 pairs) at the back. Found
   by HM10b2b's kit scan (`city_test --zfight 8200.3 7468.7 6 inst --design tripledecker 1`, and the same groups under every
   design that keeps the bay); not HM10b2b's. Mitre the pieces at the bay's angles, or stop each short of the next's.
5. **The colonial's side-wall fittings flush with each other.** On the builder's colonials' side walls round the slice the
   shutters (PMK_H_SHUTTER_LOUVRE) overlap their window's casing (PMK_H_CASING) by about 7 cm in its plane (155-465 pairs a
   wall), and meet the downpipes' clips (PMK_H_PIPE_CLIP), the eaves' dentil cornice (PMK_H_CORNICE_DENTIL) and the gutter's
   stop end (PMK_H_GUTTER_STOP against PMK_H_GUTTER_OGEE) flush; the downpipe's swan neck and shoe flush with the pipe.
   Found by HM10b3a's kit scan (`city_test --zfight 8080 7538 16 inst --design colonial 1`, and the same kinds under design
   2 on other houses); not HM10b3a's. Set the shutters clear of the casing (or narrow them where the wall is tight), and
   step the clips and the cornice off the shutters' face.
6. **A pipeline that blends its two targets differently without asking for it.** `NeonCity --validation` reports
   VUID-VkPipelineColorBlendStateCreateInfo-pAttachments-00605 at the start of every run: `independentBlend` isn't among the features
   `src/render/vkcore.c` enables. It draws right on the RTX 4080. Seen in EI7a; not its own.

## Daylight quality issues

Night looked a lot better than day (the user, 2026-11-13). The daylight roadmap (DL0-DL6, 2026-11-15/16) cut the
light under the deck to a storm's gloom (DL1), exposed the day like the night (`KEY_GLOOM`), traced the sky each
surface sees (DL2) and a soft sun side (DL3), darkened the air and reflections in the streets and turned the signs
up (DL4), and retuned the materials that failed by day (DL5). What is left:

- [x] Sky-visibility occlusion for the daylight fill (DL2: `traceSky`, two rays a pixel in the shadow pass).
- [ ] The sky's visibility is only traced for city surfaces with an opaque material (`PG_SKY`): the lobbies' glazed
      panes and the curtain walls' glass keep the `cityOpen` estimate, so in the daylight debug view they stand out
      paler than the frames round them. Small in the image (the glass shows its room and reflections); borrow the
      frame's value if it ever shows.
- [ ] The land beside the city and the land's grass under the deck keep `landDaylight`'s open sky; the city's grass
      takes the traced sky of the ground at its root.
- [ ] By day the gloom key (DL1, `KEY_GLOOM`) also darkens places under the deck that take no daylight (an
      arcology's ground floor shows 0.8 stop darker at noon than at night). Weight it by the daylight's share of
      what is metered if that matters.
- [x] Some direction to the light: the deck brighter towards the sun's side (DL3: `daySun`, traced in slot 0 as
      `SUN_ID`). Occasional thin patches in the deck are still open.
- [ ] The sun side is subtle at street level: from 35 degrees up, the towers hide the deck's bright side from most
      streets within `SKY_RANGE`, so it mostly models the upper facades and anything seen from above (raised from 0.35
      to 0.45 with `DECK_DAYLIGHT` 0.001 -> 0.0014 at the user's call, 2026-11-16). If the street wants more, raise
      `DECK_SUN_SHARE` or lower `DECK_SUN_TILT` (a steeper light), not the range.
- [ ] The land and the land's grass under the deck take no sun side (`landDaylight` stays even), so the city's
      ground and the land beside it differ a little by day at the built edge.
- [x] Retune materials and grime against day captures (DL5: duller bollards, darker piers without their untraced
      glow by day, litter in grass muddied, and the bare day sky no longer showing round thin poles and cables).
      Most materials held up by day as tuned at night; recheck vendors, graffiti and grime if a day view shows them.

## Shadows
Every light in the chunks' light tables casts ray-traced shadows (`src/render/rt.c`, `shaders/shadow_trace.comp`,
`shaders/shadow_denoise.comp`; see the README).
- **Dynamic shadows.** Moving things (people, traffic) would go into the top-level structure as instances of their own
  bottom-level structures, rebuilt or refitted as they move. The denoiser's history is reprojected by the camera alone,
  so it would need their motion too, or to drop its history where they are (its fast path assumes shadows don't move).
- **Vertex animation** isn't in the structures: cables cast from where they hang at rest, and the litter whose shape
  changes casts nothing.
- **Lobby doors** (`src/city/mesh_doors.c`): the leaves and wings that `city.vert` slides and turns cast nothing
  (`city_casts_shadow` leaves out `IS_LEAF` and `IS_LEAFFRAME`): their glass wouldn't anyway, but their frames, a
  revolving door's post and wings, and a sliding door's leaves parked or shut cast no shadow. Same remedy as dynamic
  shadows: instances whose transforms follow the door's state (`src/app/lobby_doors.c`). The drums, headers and
  flanking glass stand still and do cast.
- **Smearing on moving surfaces:** the denoiser reprojects its history (`shadow_denoise.comp`, `prevViewProj`) by the
  camera alone, so a surface that moves by itself (a door leaf sliding, a wing turning, a swaying cable) takes last
  frame's shadow from where something else stood there, and may smear or lag while it moves. There is no TAA, so this
  is the only place it shows. Not yet seen in captures: check it walking through a revolving door. The fix is per-pixel
  motion (the vertex shader knows the previous position: the door states, cable sway and litter are all functions of
  time) or dropping history on surfaces flagged as moving.
- **Lobby light** is shadowed as one glowing ceiling (see the README), so furniture and plants cast soft shadows but not
  the separate shadows of each panel; the panels' grid (the floor and ceiling uv, in the building's frame) could go in
  the G-buffer so the rays aim at real panels. The coves and wall slots are still unshadowed. Filtering lobby pixels
  costs about 1 ms when a lobby fills the screen.
- **Mist shadows** (see Wet streets): the rain mist could take the same structures, a ray per air light.
- **Signs and screens** light the clouds and the mist, but not the street, so they cast nothing.
- **Glass** casts no shadow at all; a tint, or the facade's own windows, would be truer.
- **Cost:** settled lights could be traced every other frame, and the filter taps cached in shared memory.

## Code structure
The sources are split by module (`src/core`, `plan`, `gen`, `city`, `render`, `app`), each module's shared internals in
its `*_internal.h`. `city_test --fingerprint` hashes every generated layer, so a refactor can be checked to generate the
same city; screenshots of the same `--cam` with `--rain 0` show the renderer's run-to-run noise to compare against.
- **The big shading functions** (`shadeFacade`, `shadeArcology`, `shadeGround`, `shadeInterior` in `shaders/city/`) are
  still one long chain over their surface types each. Splitting them changes the SPIR-V's control flow, so it can't be
  checked byte for byte like the rest; it wants a capture of each surface type (lobby finishes, stalls, lift doors...)
  before and after.
- **Constants shared by C and GLSL** (`MAT_*`, `LK_*`, `PBR_*`, the shadow ranges) are kept in step by hand ("must
  match shaders/common.glsl"). A `#define`-only header included by both `common.h` and `common.glsl` would end that.
- **The distant proxies' pool** (2026-11-12; enlarged in HM3b, 2026-11-17): it held 6144 pages (24 MB) and turned
  away half the tiles in range at Los Angeles' edge. It now holds 20,480 (80 MB): the edge view's 6,670 tiles take
  16,165 pages with the houses' prisms. A larger city (or two in range) could still overfill it, and then the
  nearest tiles turned away are generated again every `RETRY_FRAMES` (120) for ever: stop retrying until the camera
  moves a tile. Half a page a tile is padding (128 boxes a page, 6,670 tiles); smaller pages would win it back.
- **`plan_world_init` takes about 16 s at every start** (2026-11-12), most of what is left of a `--shot`'s 30 s. Cache
  it on disk like the Earth's bake, or make it lazier.
- **Four polygon clippers** (`poly_clip` in `src/plan/plan.c`, `clip_hp` in `drops.c`, `clip_half` in `mesh_lobby.c`,
  `clip_axis` in `streets.c`) differ in precision and edge labels; merging them would change generated geometry, so it
  needs a deliberate re-baseline of the fingerprint.

## Terrain
The clipmap is drawn out to its coarsest window (about 32 km; `src/render/terrain_gpu.c`, `shaders/terrain/`), the
planet's patches beyond it to the horizon (`src/render/planet_gpu.c`); the milestones are in the terrain roadmap.
- **The Earth** (the Earth roadmap, done: E0-E6, C1-C5, S1, W1-W2; `tools/earth_bake.c`, `src/terrain/terrain_cube.c`,
  `src/terrain/terrain_earth.c`, `data/earth/SOURCE.md`; the design doc's "Earth data" and "The planet and its
  frames"). The real Earth (ETOPO 2022) is baked onto the cube-sphere's faces; the land's lift, its landforms, the
  sea to come, the rivers and lakes, the settlements and the roads follow it, and each city is laid out in a frame
  of its own. Left over:
  - **From the air at night** the terrain haze hides the far ranges, so a 20 km capture shows haze, not the real
    mountains on the horizon; the haze at altitude wants retuning (asked, not decided).
  - **The basins of the American West** read as mountains, hills and plateaus. The cities come from the list now,
    not from the landforms, but a gentler reading of the basins would suit the smaller towns to come.
  - **The strike's point defect** (E5): where the data's and the default strikes cancel, the ridges' frame swings
    round a point.
  - **The bake's bounds.** The LOD error bound (`terrain_earth_lod_error`) is the width of the
    union of the mips' stencil ranges, so at the coarse mips, whose stencils span thousands of kilometres, it
    is many times the real difference (0.05 of it on average, 0.37 at worst); the seam blend is half a sample
    wide either side of an edge, all a 2-sample apron leaves a bicubic, which is 1.2 km at mip 0; a face's apron is resampled from the source while the interior of the coarser mips is box-filtered
    from the finer, so across a seam the two estimates differ (3 m on average at mip 0, 188 m at worst, `--info`
    prints them); `--dump-face` draws each face in its own (u, v), so north isn't up.
- **The planet** (M9: `src/terrain/terrain_world.c`, `terrain_patch.c`; `terrain_test --planet-map`, `--patches`).
  World X/Z is an azimuthal-equidistant chart of an Earth-size sphere, the active frame's (each city its own,
  travel frames between them: C4, see Settlements and roads, "Frames"); the terrain and proxies are drawn bent over
  it, the city's chunks flat. Left over:
  - **Horizon culling** is the patches' alone. Against the lowest ground anywhere (about 2 km below the sphere,
    `terrain_planet_lowest`) the horizon from the street lies about 160 km out, beyond every clipmap tile and proxy,
    so it would cull none of them. A local occluder (the lowest ground within the sight line's reach of the camera)
    would be tighter, but near the city canyons still put it 0.5 km down: the street's real horizon is the ground and
    the towers, which only occlusion culling would use.
  - **From the air:** the city's proxies stop at `TERRAIN_DISTANCE` (20 km), so from high over one edge the far side
    of the city is bare ground; the city's ground takes the city's smoggier haze, which from above reads as a pale dome
    with the belt's edge; the cloud deck is marched only within `CLOUD_REACH` (30 km) across the ground and over
    the cities' cloud, so from high up a far city's clouds thin out with distance rather than reaching the horizon. The planet's patches have no
    city glow under them and no detail in their shading beyond the land's tone.
  - **Patch thresholds** are 2 px to split, 1 px to merge (`TERRAIN_PLANET_REFINE`/`_COARSEN`), weighted by the haze's
    contrast floored at 5%: 84-132 patches from 10 km, a handful from the street. Canyon walls and escarpments are
    unfiltered cliffs at every level, so clear air would draw about three times as many. Tune with the haze.
  - **Face seams** meet bit for bit in position; their normals come from each face's own apron, so lighting may differ
    by a hair across the 12 seams. The chart's origin sits about 250 km from face 0's seam with face 4, in sight from
    altitude, to look at.
- **Haze tuning.** The city's air is `CITY_HAZE` (1100 m at street level, `common.glsl`), the land's beyond it
  `TERRAIN_HAZE` (4000 m, `distances.h`), both thinning with height through a 110 m and a 2 km layer
  (`HAZE_LOW_H`, `HAZE_HIGH_H`). Both are first guesses: the distant ridges barely show yet, the land's
  colour (dark scrub and rock under the lit cloud deck) is untuned, and from outside the city the proxies are hazed
  by the city's air all the way, not just over the city. Judge from about 100 m up, below the cloud deck (inside it,
  at 250-300 m, the cloud hides everything), looking out past the city's edge and across the city from its fringe,
  in drizzle and downpour.
- **Distant proxies** (`src/city/proxy.c`, `src/render/proxy_gpu.c`, `shaders/proxy/`; see the README). Next:
  - **The handover pops**, behind the band of haze at the chunks' edge (`edgeFog`). A dithered cross-fade was tried
    (93507df) and reverted: discarding in the proxy shader cost the early depth test, about 280 ms a frame behind a
    dense view. Another fade would have to keep the proxies' early depth test (no discard, or no depth writes).
    Nearer pops, of chunks still streaming in, aren't hidden by it.
  - **The pool's reach** (`relax_reach` in `chunks.c`): a pool too small for the view stops building chunks beyond
    the nearest wanted one it had to evict, so they stay as boxes rather than being rebuilt and evicted over and over.
    A larger pool, or chunks weighed by what they show, would let the city build farther.
  - **Rooms** are lit with the facade's odds, floor by floor, but not the very rooms its faces light (a box's faces
    aren't the section's faces), so the lit pattern changes at the handover.
  - **What a box leaves out:** masts, spires and aircraft warning lights (the skyline's red blink), signs and
    screens, the roofs' plant and gardens, the shopfronts' real lit share (`Building.shop`), arcologies' own look
    (drawn as plain facades), and courtyards (the box fills them).
  - **Distant streets** are the terrain under the city with a flat sodium glow (`terrain.frag`); no street grid,
    lamps or traffic. Seen from high up the blocks read, but the streets between them don't.
  - **Clouds** are marched to 9 km (`CLOUD_REACH`, `clouds.comp`), past `VIEW_DISTANCE` in 80 m steps without
    the eroded detail, so the deck covers the distant towers. They are hazed by the city's air even over the land.
  - **Level of detail:** each chunk's boxes come largest first, and a tile draws only those at least a pixel across
    at its distance (`PROXY_LOD_PX`, `ProxyTile.lod`). From the edge that leaves 418k of 550k boxes, but a chunk
    drawn in part is a draw of its own: 15.8k draws there. A per-tile run order (whole chunks first) or a GPU cull
    would bring the draws down if they ever cost.
  - **Startup:** one worker fills the city's tiles in about two seconds, nearest first, so the far skyline fills in;
    tiles beyond the city are known empty without a job (`city_proxy_tile_empty`); `--shot` waits for it.
- **Screen-space error** (`terrain_clip_select`, `terrain_gpu.c`'s `plan_draws`; M7). The finest level drawn is the
  coarsest whose dropped levels would move the ground by under a pixel, with hysteresis. The tiles of each level are
  culled against the frustum. At the spawn this draws levels 6-8, 54 of 129 tiles; out on the land, levels 1-8.
  The GPU barely notices (the terrain was a few hundredths of a millisecond of the scene pass), but its triangle
  count no longer grows with what is hidden. Left over:
  - **Thresholds** (refine over 1 px, coarsen under 0.5 px, `TERRAIN_SSE_*`) are first guesses. Tune them by eye,
    with the drizzle and haze on.
  - **Level switches** blend over `TERRAIN_FADE_TIME` (0.3 s a level, faster when several behind; `TerrainFade`), a
    level at a time. Normals blend with the morph, but the lighting's other inputs don't change with the level.
  - **Hidden ground still counts.** Within the view distance the city's own ground covers the terrain, but its
    error is still counted. A level whose window lies wholly under built towns could be dropped outright.
  - **Undrawn levels wait.** The update keeps the levels down to one finer than the error asks for; finer ones
    keep their old window until it asks for them, then catch up a level at a time (a few updates each), so coming
    down fast from high up refines over a fraction of a second. The budget counts heights evaluated
    (`TERRAIN_CLIP_BUDGET`). Since the landforms (M8) a height costs 250-500 ns over them (90 ns under the city),
    so a full update takes up to about 9 ms; it runs on a worker (`terrain_gpu.c`), and the frame's part is 0.1-0.3
    ms. The windows can trail the camera by a frame or more while a big update runs; the coarser levels cover
    meanwhile, and nothing has shown it yet. A second worker, or splitting an update by level, would shorten a jump's
    fill if it ever shows.
  - **City and building detail.** The design doc wants the same perceptual rule applied to the city's levels of
    detail, independently of the terrain's: see "Level of detail" under the distant proxies.
- **The graded city** stands on `city_ground_y`, its settlement's relief (`PlanSettlement.relief_m`: the megacity's
  10 m, grades up to about 1.1%; smaller settlements up to 40 m). The streets are draped onto it in squares sized for
  the relief (`city_drape_cell`: 55 m here, 27.5 m at 40 m), and each building stands on the highest ground under its
  plot, its walls reaching down to the street (`Mesh.footing`, drawn as a plinth, as deep as `city_footing_sink`).
  Its lobby floors are in the collision layout. An entrance gets a riser, or steps out over the sidewalk once its
  sill stands more than 0.3 m up (`entrance_risers`; none in the megacity's sampled chunks, 364 treads round the
  spawn when its relief is set to 40 m for a test). Left over:
  - Steps, not ramps; an arcology's wide portals get one flight across, whose uphill end dips into the sidewalk
    where the street slopes along it (the player stands on whichever is higher).
  - A proxy box reaches 1 m into the ground (`src/city/proxy.c`); in a hilly town a plot can fall further.
  - The haze thins with height above one datum, the ground at the centre of the city whose frame is active
    (`haze_datum`, `src/app/main.c`), kept out in the land. It steps at a change of frame, 40 km out; a blend
    between the cities near the camera would hide that.
- **The city's edge** (`plan_town_built`, `plan_fringe`, `PlanArea.ground`/`edges`; see the README). The city is
  the towns whose ground provably lies where `plan_urban` is 1: 142 towns, about 20 km across, in a footprint 25 km
  across (`CITY_RADIUS` 12.5 km). The proxies hold about 590k boxes in their 768k pool when the whole city is in range.
  So:
  - Between the perimeter road and the belt lies up to 2 km of flat land at the city's height before the hills
    begin.
  - The skyline steps down through the fringe (the city test's profile, tallest per 600 m from the edge inwards:
    105, 193, 215, 250 ... 291 m). The fringe is measured from the footprint's noise contour, not from where the
    towns actually stop, so where the outline lies deep inside the contour the step is short. A measure of the
    distance to the built outline (from the unbuilt neighbouring towns' bisectors) would fix that, if it can be made
    cheap enough for `city_height_cap`.
  - Roads leave the city at gates on the perimeter boulevards (see Settlements and roads); the boulevard has no
    junction markings there, and the gate is plain asphalt down the verge.
  - Beyond the 1.5 m asphalt shoulder a 4 m grass verge slopes down to the land (`city_verge_height`; strips along
    the outline, cones at its corners, a skirt underneath), and the player walks down it. There is no barrier on the
    shoulder: one would want a collision outline too. Since GR6 rough grass blades grow on it, which stand out as a
    ragged edge against the lit land beyond; under no lamp they are as dark as the ground.
  - Fields (`ZONE_RURAL`) reuse the parks' grass, rough blades and all; neither has trees. The middles of large parks
    stay dark: the lamps stand along the roads round them, and their light hardly reaches the grass.
- **Landforms** (`src/terrain/terrain_land.c`, M8; see the README and `terrain_test --map`). Plains, hills, mountain
  belts and plateaus blend by region; canyons are explicit paths. Left over:
  - **Seen from the city** the mountains mostly vanish: the cloud deck's underside is at about 200 m
    (`CLOUD_BASE`, `shaders/clouds.comp`), so from street level anything above it beyond a few kilometres is behind
    cloud. From above the deck the ridgelines stand out against the sky. A higher or broken deck over the land would
    show them; that is a look to decide.
  - **Night shading** makes the land's relief hard to read: the cloud deck's glow is its only light, so slopes and
    escarpments differ only slightly in tone.
  - **Canyon floors** follow the land they cut, so they rise and fall with it; the erosion (M10a) gave them no fall,
    since it is a filter with no flow. Canyons don't yet join into systems.
- **Erosion** (`src/terrain/terrain_erosion.c`, M10a; `terrain_test --erosion-map`). Left over:
  - **No network.** The gullies follow the slope and turn into one another, but nothing routes flow: they don't
    drain into the canyons or the real rivers, and they don't join into one valley per basin. Drainage would need the
    streams (`tools/earth_streams.c`) to carve, or flow on a cached lattice.
  - **Canyon walls are bare.** The erosion stays off them, rising over 400 m beyond the rim, because the 400 m
    lattice can't follow a wall a few hundred metres across. Gullies cut into the walls need the canyon's own
    across-slope.
  - **The wild land's shape.** The gullies run down the land as it would be with no settlement near, scaled by the
    land's rise towards a city. Within 7 km of an edge, where the landforms are faded, they follow slopes the
    faded land doesn't quite have.
  - **The fill** spreads over every gentle hollow at the lattice's scale (up to 25 m), not only valley floors with
    a stream. It reads as soft basins on the erosion map.
  - **The lattice's direction** has no smooth turn within a cell, so the gullies' stripes bend slightly at the
    cells' faces (400 m). It hasn't been seen on the maps.
  - **The look in the game** has been seen only in debug-lit, level-stretched captures at night (moonlight and
    the haze hide most relief, the E4 haze-at-altitude question). The gullies are 2-6 m deep at their finest
    octave (about 100 m apart); a sixth, finer octave would show more from the ground.
  - **Roads.** The roads' ground beside them is steeper across where they cut through gullies (at most 3.3 m/m,
    was 1.7), and 0.5% more of their length is over 10 m of cut or fill.
  - **Value noise's lattice** still shows faintly in the mountains' finer octaves as rounded bumps; a gradient noise
    would be smoother, at the cost of re-baselining the city (the plan shares `noise.h`) unless kept separate.
- **Terrain in ray tracing** (M11; plan `~/.claude/plans/m11-terrain-ray-tracing.md`). M11a is done: the clipmap's
  levels near the camera (`src/render/terrain_rt.c`, `shaders/terrain/terrain_rt.comp`) are in the shadows' TLAS
  under `RT_MASK_TERRAIN`, refit in place as the windows move; `--shot` prints their check against the CPU's drawn
  surface; `NEONCITY_TERRAIN_RT=0` leaves them out for an A/B. M11b is done: the land beside the city takes the
  lamps, with their traced shadows (`shaders/terrain/land_lights.glsl`, `terrain_pre.frag`; the chunks' grid in the
  frame's uniforms, `src/render/chunks.c: build_land_records`), and the land past the built edge is drawn as land
  (`plan_city_ground`, the cover's last byte). M11c is done: the moon's shadows on the land, its roads and its grass
  (`shaders/terrain/dir_shadow.glsl`: a ray through the TLAS near the camera, then a march through the clipmap's
  heights that skips the blocks it clears; `frame.dirLight`, so a sun is another direction through it);
  `NEONCITY_MOON_SHADOWS=0` leaves them out for an A/B. M11d is done: the caves' drawn bricks are in the TLAS
  (`RT_MASK_CAVE`, a BLAS a brick built once from the caves' pool, `src/render/cave_gpu.c`), the terrain's levels
  holding a cut mouth and the bricks at a mouth aren't opaque, and the moon is traced in the caves (`cave_rt.frag`,
  `dirShadowOr` with `DIR_SHADOW_CAVES`); `NEONCITY_CAVE_RT=0` leaves the caves out for an A/B. M11e is done: the
  README's Shadows section has the land, the moon and the caves, and the costs at the worst views are below. M11 is
  complete.
  - **The sun** lights the land through the moon's path since DN4 (`frame.dirLight` is the sun by day: README, "Sky",
    "Sunlight on the land"). What it still lacks:
    - **Casters beyond `RT_RANGE`** (584 m): a low sun throws buildings' shadows hundreds of metres. The far city
      needs the proxies in it (a shadow map over the proxy boxes, or bottom-level structures of them) and the
      chunks' structures out to their draw distance, not just the TLAS's range.
    - **City receivers**: since DL3 the city's surfaces trace the daylight's directional light in slot 0 (`SUN_ID`,
      `traceSun`), the sun's own where the sky is clear. The lobbies and the interiors behind the windows would need
      the sun through their glass.
    - **Past the clipmap**: the planet's patches cast and receive nothing; a horizon map per patch or a coarse march
      over them.
    - **A soft edge from the disc** (0.5 degrees) over long casters near the camera: jittered rays and the
      denoiser's history, not one hard ray (the march already has a penumbra).
    - **Everything the day changes**: the sky and the haze follow the sun since DN3, the land since DN4 (README,
      "Sky"), the clouds since DN5 (README, "Clouds"), the city since DN6 (README, "Streets and light", "By day"):
      under the deck as an even overcast, so it needs no shadow; where the deck isn't over it (towers above it, a
      raised settlement until DN10) its sun is unshadowed, thinned only by how much sky a surface sees.
  - **Costs** (M11e, RTX 4080 SUPER, 1600 x 900, MSAA x4, all three on against all three off; see the README):
    two rounds each, which agreed to 0.01-0.02 ms.
    - Just inside a cave's mouth looking out (adit 14928f41), the worst: 0.95 to 1.39 ms (caves 0.09 to 0.29, the
      land's grass outside 0.20 to 0.35, the TLAS's build 0.01 to 0.09).
    - Flying 1.2 km over the mountains (`--cam -60000 -95000 0 -14 1225`): 1.20 to 1.51 ms (terrain 0.59 to 0.79,
      grass prepare 0.16 to 0.25). On foot there: 1.30 to 1.53.
    - Over the canyons (moon shadows' test spots): +0.0-0.2 ms, mostly the TLAS's build.
    - In the city at the spawn: the lamps' shadow rays were 0.59 to 0.75 ms, all of it from the terrain's levels in
      the TLAS: the land lies 0.5 m under every street (`terrain_urban_sink`), so every lamp's ray walked it too.
      Fixed: `terrain_rt.comp` now sinks it 50 m where the city's own ground (`plan_city_ground`, the cover's last
      byte) is 1 at a vertex and the eight round it, and the rays are back to 0.58 ms; F10 at the spawn and the edge
      differ by same-build noise. On another settlement (never built in its neighbour's frame) the byte is its
      urban weight, so its core is sunk too and casts no moon shadow from within the TLAS's reach: gentle ground.
    - At the north edge on foot: within noise.
  Left over from M11d:
  - **Cost** (RTX 4080 SUPER, 1600 x 900): from just inside adit 14928f41's mouth, the cave filling the screen, the
    caves' pass 0.09 to 0.28 ms; deep in a passage 0.09 to 0.17 ms. The TLAS's build +0.05 ms with its 200-330
    bricks. Most of the pass's part is the hole's field worked out for the rays leaving by the mouth.
  - **A hard edge**: one ray, so the moon's disc gives the shadow no penumbra (the land's march has one; the ray
    near the camera never did).
  - **Arriving**: 48 bricks' structures are built a frame, so a system's few hundred take 5-10 frames; until then
    the rock they hold lets the moon through.
  - **Fallbacks**: without ray tracing, with `NEONCITY_CAVE_RT=0`, or past the TLAS's coarsest level (about 1 km,
    as far as the caves are drawn), the moon in the caves falls off with the sky they see, as in b5.
  - **The coarser levels are sunk 50 m** under a finer window: a ray from deeper than that, going up a passage and
    out of its mouth, would stop on them (the hole's box doesn't reach so deep). Moonlight down 50 m of straight
    passage; not seen.
  - **Only the caves' own rays** see the caves and the holes: the lamps' rays leave the caves out (`RT_MASK_LAMPS`),
    and the land's take the terrain as opaque, so no moonlight comes out through a passage onto the land beyond.
  Left over from M11c:
  - **Rarely seen.** The moon stands 25 degrees up (`MOON_ENU`, src/app/main.c), and little of the land is steeper
    than that, so its shadows fall in canyons, below cliffs and in ravines; on rolling land only the slopes facing
    away are dark, as they were. A lower moon (about 6-10 degrees) would throw long shadows behind every ridge: a
    look call, as it lengthens the sky's and the clouds' moonlight too.
  - **Cost** (RTX 4080 SUPER, 1600 x 900): in the countryside the terrain pass +0.12-0.17 ms and the grass's
    prepare +0.09 ms (one march per root); nothing under the cities' cloud, where the moon casts none.
  - **The march** reads each level's own heights, not blended into the parent near its window's edge (a quarter
    sample's height let off covers it), and nothing beyond the clipmap casts: its shadow fades out from 70% to 90%
    of the coarsest window's half-width. The grass marches from its root (no TLAS ray in the compute pass): near
    the camera its shadow's edge can differ from the ground's by a sample or so.
  Left over from M11b:
  - **Faint at the megacity's edges.** The lamps nearest the land stand on the perimeter boulevard's far sidewalk;
    its shoulder and the grass verge (the city's) lie between them and the land, so the land is 15-30 m from them,
    where a lamp's spill is a few per cent of its pool: the F10 view shows it, the scene barely. It shows where land
    meets lights: a flare by the edge (80 m), a hilly town, a gate's road (whose lamps are the freeway's own).
  - **The land's chunk** is its own cell's or one of the three beside it on its side: a flare two cells off reaches
    no land. One chunk a point, so where two chunks' lamps overlap the land takes only the first's table (a table
    already holds its neighbours' lamps within 34 m).
  - **The haze** still follows the urban weight, so the land past the edge is hazed as the city for up to a town's
    width; the planet's patches still draw the stand-in by the urban weight (far off, in the haze).
  - **The prepass** takes every land tile near a lit chunk within `SHADOW_FAR`, the sunk ground under the streets
    too (37 tiles at the spawn, the prepass 0.52 ms before and after: their fragments fail the city's depth).
  - **Validation:** one more benign interface note (`terrain_pre.frag` reads only the normal and the position).
  Left over from M11a:
  - **Seen nowhere yet in the megacity.** The built ground stops at least `CITY_BELT` inside the edge's contour, and
    the land there is gentle, so at the edges tried the lamps' shadows are the same with and without the terrain
    (the A/B differs by 0.06% of pixels, under two runs' noise). It shows where land stands over a lamp's ray: a
    hilly town's edge, a cutting, a road's embankment. A lift test (the terrain raised 3 m) put every pool out.
  - **Coarse near the city.** Walking in the city the error asks for levels 5-6 (the ground under the streets is
    hidden), so the land beside the edge casts as 32-64 m triangles, as it is drawn.
  - **Flat**, as the chunks: no planet bend, so 3 cm off the drawn surface at `RT_RANGE`.
  - **The cost:** refits +0.02 ms a frame on foot in the mountains, +0.07 ms flying low at 30 m/s (about four
    levels refit a frame, built afresh every 64); +0.02 ms of shadow rays at the edge.
- **Caves** (`src/terrain/terrain_cave.c`, M10b; plan `~/.claude/plans/m10-erosion-and-caves.md`;
  `terrain_test --caves [km]`, `--cave-map out.ppm [km [x z]]`, `--cave-mesh [km [n]]`, `--cave-walk [km [n [dt [x z]]]]`).
  b1 (placement, passages, field, CPU only), b2 (meshing and drawing: `terrain_cave_mesh.c`, `src/render/cave_gpu.c`,
  `shaders/terrain/cave.*`; `--cave-debug normals|lit|lod`), b3 (the mouths: `terrain_cave_hole`,
  `shaders/terrain/cave_hole.glsl`, `cave_clip.glsl`), b4 (walking: `terrain_cave_walk.c`, `player.c`) and b5 (light
  and air: `terrain_cave_light.c`, `shaders/terrain/cave_shelter.*`) and b6 (dressing: flowstone and stalactites in
  the field; README "Under the land are caves") are done: M10b is complete.
  Not built, by the user's decisions (2026-11-05), for later:
  - **A carried light.** There is no player light; the caves are lit only through their mouths, so past about 40 m
    they are black, and the dressing is seen only in the twilight near a mouth or with `--cave-debug lit`.
  - **People's lights**: squatters' neon strings, cables, a sodium lamp at a mouth. Needs art from the user (assets,
    not code) and lights the caves would cast (M11's ray-traced shadows for them).
  - **Underground water**: rivers and pools on the floors, wet walls (nothing wets the rock now).
  Left over from b6:
  - **Stalactites only.** No stalagmites, columns, rimstone or boulders on the floors: the floor is kept level for
    walking (the tests hold it to the passages' floors), so anything there would need the walker's say too.
  - **They are seen only near a mouth**, where the light reaches (see the carried light above), and only on ceilings
    over 2.6 m (`TERRAIN_CAVE_DRIP_HEAD_M`): about 2% of the columns over the passages' axes have one over them; in
    a big passage or chamber a ceiling holds a few in a patch, many bare.
  - **At 0.5 m cells** the thinnest tips are lost (a cone under about 0.25 m across meshes as a blunt point), and the
    1 m and 2 m levels mostly drop them; the flowstone's ribs (1.6 m across, 0.3 m deep at most) read faintly.
  - **The rock over a stalactite near a mouth** is reckoned from the plane of the mouth's slope
    (`TerrainCaveMouth.grad`): they thin out under 6 m of it and are gone under 3 m. A ground that bends away from
    the plane by more than 3 m within a mouth's reach could still leave a stalactite standing in the open air over
    the hole (an island of uncut ground). The test (`--caves`, the dressing's line) finds none in 64 systems a world.
  - **The hole's GLSL field** now carries both: three noise octaves (the third bounded with the second) and one
    stalactite cell a sample. Not timed apart from the rest of the cut (the caves' pass 0.08-0.2 ms as before); the
    meshing costs about 15% more a brick (1.6-2.4 ms).
  - **The field's Lipschitz bound (4)** holds in the air and the metre of rock round it (the test measures 1.3); deeper
    in the rock the near pieces' rule leaves steps (50 seen), which only matter to a march started in the rock.
  - **terrain_rules' moving clipmap check is marginal**: drawing a few more random numbers before it (the first
    dressing test did) made 1 of 3414 updates on the full budget leave a level not ready. The dressing test now has
    its own generator; the clipmap check would fail on some other camera paths.
  Left over from b5:
  - **The light is one number a vertex**, the sky's share by the path from the nearest mouth (by e every 3 radii of
    the mouth's passage, `TERRAIN_CAVE_SKY_RADII`): it falls to 0.1 some 16-23 m in and 0.01 by 31-46 m, then black.
    It has no direction: a wall facing away from the mouth gets as much as one facing it. The moon's own light is
    traced since M11d (with ray tracing); without it, it is scaled with the sky's, so it seems to reach in round
    corners near a mouth.
  - **A wall takes its own passage's light**, not a neighbour's through the rock: each piece's path is charged twice
    how much farther its wall is than the nearest's (`TERRAIN_CAVE_SKY_ACROSS`), among those within
    `TERRAIN_CAVE_NEAR_M`. A piece crossing that line can step the light a little; not seen in the captures.
  - **The eye adapts only a stop in a cave** (DN2: the floor `EXPOSURE_MIN` is a stop over the night's), so the dark
    reads black, not grey as the plan wanted. Lowering the floor would let the eye open further, and would grey the
    passages near a mouth.
  - **The cave's air** is used only while the camera is in a cave's air under the ground (`cave_gpu.c`: camIn,
    camSky): a thin fog (150 m) lit by the camera's and the fragment's sky. From outside, the land's haze as before,
    and the terrain seen out of a mouth from inside keeps the land's haze too.
  - **Rain**: the caves' bricks over the shelter map's square (in view or not) go into it, cut where they stand over
    the ground at a mouth by their vertices' heights (coarser than cave.frag's cut), so a drop under the lip of a
    mouth may still fall. Away from a city it doesn't rain at all (the cloud is the cities'), so only caves within the
    cloud's border (3 km, 2.5 km being the caves' least) see it. Nothing wets the cave's rock.
  Left over from b4:
  - **The walker's lookup runs on the main thread**: 4-5 ms once on arriving near a new cell's system (on foot, or
    flying within 300 m of the ground), from its own per-thread cache. The renderer's workers have the same systems;
    handing them on would take it off the frame.
  - **No crouching, no climbing.** The narrowest passages stay walkable because each piece's wall noise is its
    radius less 1 m (0.5 m at least, `TERRAIN_CAVE_ROUGH_CLEAR_M`): 1.83 m of room at the least radius. A roof
    lower than 1.8 m stops the walker going further under it (none found in 192 systems walked).
  - **The walk test steers along the passages' axes** in plan (and sideways when held up), so it proves a way
    through, not every place a player might stand; the narrows survey checks every half metre of every axis across
    its width. The test's step copies `move_walk`'s, cut down to the caves: keep the two alike.
  - **The walls push in plan only** (as the city's do); the floor and the roof are found up and down the column.
  - **A step's ride down the ground's grade is a fall past 1 m** (`RIDE_DROP`), everywhere: off a cliff below about
    15 frames a second, and off a road deck's side (which used to snap the feet down to the ground).
  - **Fly mode keeps 1 m over a cave's floor** as over the ground, and goes under the ground only into a cave's air.
  Left over from b3:
  - **No dark mouths far off.** The plan's dark cover for the coarse levels wasn't built: the holes are cut at every
    level wherever the cave is drawn (to 1 km), so it would only matter past that, where a mouth is a few pixels.
    With b5's dark, a mouth past 1 km should go dark too (the cover's free top byte, or the hole's field in
    terrain.frag for the systems known).
  - **The rim is a clean cut**: no lip, scree or overhang where the ground opens (b6 dressed the inside only; a rim would need the ground and the field together, as the walker has).
  - **A mouth opens only once the bricks round it are meshed**: about half a second on arrival; until then the
    ground is whole and the passage under it cut off at it.
  - **The holes' boxes come from samples** (every metre over each passage near a mouth, and the mouth's own air), not
    a bound; the tests find every point of the ground in the air inside one. A mouth with more than
    `TERRAIN_CAVE_HOLE_SEGS` (32) passages near would get no hole (18 seen in the procedural world, 8 on the Earth's).
  - **The GPU's field is checked against the CPU's only by eye** (the captures): no `--gpu` test as the grass has.
  - **The cut's cost**: +0.05 ms on the terrain at 7 m from a mouth, +0.01 at 22 m. The tiles near a mouth draw with
    the cut (`terrain_cut.frag`) and lose the early depth test; the caves now draw before the terrain, so the parts
    of a cave hidden by the hill are shaded too (+0.03 ms on the caves' pass at 7 m) but from inside a cave the
    terrain costs nothing (0.39 to 0.03 ms).
  - **Level 2 folds the narrowest passages**: at 2 m cells a 3 m passage gets 0.2-1.2% of its triangles turned
    against the field's normal. Drawn only past 400 m.
  - **Surface nets' ambiguous cells**: up to 0.5% of the edges are shared by four faces. No crack, a pinch.
  - **Empty bricks**: about half the level 0 bricks the lists give turn out empty (all air in the chambers and wide
    passages, or rock), each costing a full sampling (about 1.6 ms). A test that a box is all air would skip some.
  - **The rings overlap by one cell of the coarser level**, where both are drawn; no z-fighting seen in the captures.
  - **A finer level waits** (the coarser stands for it) until every brick in its box is meshed: about half a second
    on reaching a system with three workers; at 30 m/s through one the rings kept up.
  - **`--cave-debug` flies anywhere**, under the ground too. Fly speed grows with world height, not height above
    the ground, so a cave under high ground is crossed fast.
  Left over from b1:
  - **Shafts are rare on the real Earth near the megacity.** They need plateau tops; within 300 km of Los Angeles
    1 system in 289 is a shaft (the Colorado Plateau has more). Without a bake about half are.
  - **The roof is proved by sampling**, every 3 m over each passage's footprint with half the neighbours' difference
    as a margin, not by a bound. The tests find at least 11 m of rock where 8 m is the rule.
  - **The floor at a junction** is a blend of the passages' floors, up to about 1 m/m where two of different grade
    meet (the passages themselves keep to 0.7). The walker rides it (b4) with no stick or fall.
  - **The cache is per thread**: a thread builds each system it needs (5 ms a cell on average, 50 ms at most); see
    b4's main-thread lookup above.
  - **The field loops over every piece** of a system (about 37 passages and 2 chambers) at each point, but for a
    brick of the meshes (b2: `terrain_cave_near_box`, the passages near it).
  - **Chambers** stand only where the passages through them keep to their level floor, so they cluster on level
    passages; about 1.2 a system, of the two allowed.
  - **No water**: floors are dry, as decided. Underground rivers and pools come later.
- **Ground cover and its materials** (the terrain textures roadmap, TX0-TX6, done: `src/terrain/terrain_cover.c`,
  `shaders/terrain/ground.glsl`, `assets/materials/land_*.json`; see the README). Left over:
  - **Grass blades** are done (the grass roadmap, GR0-GR9, README "Grass"). They read the cover's grass weight and
    wetness for density and height, and stand on `land_grass` (chosen as ground under blades, not a lawn). Since GR4
    the land's grass at range is drawn in the blades' field colour, darker than `land_grass`. Left over:
    - Not built (out of the roadmap's scope): weeds in cracks and derelict lots, flowers, ferns and shrubs (more
      profiles in `assets/grass/` until they need geometry of their own), grass on roof gardens, grass in ray tracing
      (M11: a hit on grassy ground should take the field colour), blades casting shadows, traffic in the wake (more
      trails, or a spatial index), the player's legs (the wake is the path's centre line), ridge exposure in the wind.
    - The draw is the larger cost and is bound by its vertices, not its shading (GR9: the meadow draws in the same
      0.72 ms with the debug views' flat colour). Each of a blade's 2s + 1 vertices redoes its blade's setup (the
      wind's noises, the wake, the curve's length); a mesh-shader or compute-expanded path would do it once a blade.
      Not needed within the 1.5 ms budget.
    - The candidate queue (GR9) costs a city park at walking height 0.02 ms, where almost every candidate passes
      the cheap tests; it saves 0.04-0.12 ms everywhere else.
    - `--grass-debug albedo` still has the cloud deck's haze over it (the composite draws it after the land).
    - At walking height the drawn blades were 2-16% brighter than the field model says, in the last 30-80 m. Since
      GR7's root shade (in the blades and the field alike) they are 2% darker to 5% brighter there, and from 40 m up
      0-3.5%, with no step. The model still leaves out what is seen between blades at grazing angles. Unlit
      (`--grass-debug albedo`, GR9) the meadow at 1.7 m is 1.00-1.06 of its bare ground to the hand-off and 1.09-1.23
      in the last rows at the horizon, where blades stand against the sky; from 40 m 1.03-1.04 throughout.
    - GR7: a blade's own light (its face to a light, the light through it, its sheen) shifts the near field's mean
      with the light's direction (a moonlit bank backlit is 4% under its bare ground). It fades out by 4 px, before
      the ground takes over. A land patch takes the freeway nearest its middle, so at a bridge's end the blades' lamp
      light can step at an 8 m patch side where the ground's changes per pixel.
    - Blades are hazed with urban 0, but the ground in the last 40 m before the city takes the city's haze. There are
      no instance bits left to carry urban.
    - Lawn's clump blades lose 8% of their width to the 0.8 x height cap; the mown park's bands (GR6) show no step
      from it.
  - **The picks are mine:** the seven ambientCG sets, each class's `albedo_scale` (chosen to keep the flat colours the
    land had, not the photos' relative albedos), the grass's park-lawn hue, and the wet and snow numbers in each file.
  - **Snow is cover, not weather:** static, on high or cold ground (TX1's rule). No snowfall, and rain over snow
    doesn't change it. The cover's snow is computed on the CPU; the patches don't morph their cover.
  - **The land's wet sheen has no screen-space reflections:** its sky (`landReflection`) isn't the city's
    (`envReflection`), which `ssr_apply.frag` swaps them in for, so it writes none and its puddles don't mirror the
    city's lights. A flag in the reflection G-buffer for the land's sky would let them.
  - **Freeway lamps glint without heads:** their highlights are kept broad (alpha at least 0.08) so a puddle doesn't
    mirror a lamp that isn't drawn. With lamp heads modelled, that floor can go.
  - **Wetness is the camera's weather** (`frame.sky.w`) under the cloud anywhere; drying and rain moving across the
    land aren't modelled.
  - **Textures upload uncompressed** (RGBA8, about 17 MB a material at 1024); BC7 would quarter it.
  - **The terrain pass** near the ground costs 0.25-0.8 ms in rain (TX6 added about 0.1 ms on dry ground and 0.25 ms
    on wet ground with puddles), over TX0's 0.6 ms target in the riverbank view (0.77 ms). Looking the classes' wet
    and snow numbers up once a pixel rather than once a hex copy saved at most 0.04 ms, so it wasn't kept.
  - **Later inputs:** erosion (M10) gives sediment and flow (scree under cliffs, alluvium in valleys; the cover's
    spare byte now says where the city's own ground lies, M11b, so it needs room of its own), and terrain in ray tracing (M11) shades hits with the same cover and material functions.

## Settlements and roads
The world's largest metropolitan areas over the planet, megacities of the future 60-150 km across (191 of a
list of 227, sized from their real GHSL areas, merged where they would meet, cut at their coasts and mountains;
the list the game reads is fitted and merged already, `data/earth/settlements.csv`, `world_test --fit-list`)
and the freeways and trunk roads between those on each continent, on the sphere (`src/plan/plan_world.c`,
`src/plan/plan_roads.c`, `src/render/road_gpu.c`, `shaders/terrain/roads.glsl`; see the README, `world_test --map`).
Left over:
- **The sea still pushes cities off their real places** (fitting the list, 2026-12-16): the mountains push
  none now (the city grows past them), but the sea and the lakes do, so 103 of 190 cores stand over 10 km from
  the real city, the farthest on coasts (Guangzhou 78 km, Tokyo 69, Miami 68, Bangkok 67, Chicago 58). Growing
  on the landward side instead of pushing, as for the mountains, would keep them at their real places; the
  user's call. Amsterdam's polders read as sea.
- **Normal cities and towns** (the user's next step): smaller settlements fit the same machinery (a footprint, a
  relief, gates); the network would want local roads under the trunk roads, and placement round the megacities.
- **Viaducts and tunnels.** Where the land is too rough for the grade, a road's cutting or embankment is
  deep: over 30 m on 1% of the length, up to about 490 m, in mountain belts and up plateau escarpments
  (`world_test` reports it). There the batter stops at 80 m wide, so the walls are steep. Viaducts and tunnels
  would take the deepest; canyons are already avoided (crossed only where shallow). The rivers' and lakes'
  bridges (W2c) are the only structures so far.
- **Only the near ground is graded.** The roads are in the terrain at spacings up to 64 m (`PLAN_ROAD_LOD_SPACING`),
  so beyond about 4 km the paint lies on the bare ground's coarse levels, and the planet's patches don't draw roads
  at all. Lamp heads, poles, signs and traffic aren't modelled, and the median barrier is painted on the ground
  (concrete, its faces shaded by a bent normal): the freeways' light is pools on the asphalt and the land beside
  it. Freeway junctions are level, without slip roads or interchanges. The land roads' asphalt isn't anti-tiled
  (its 4 m tile is low-contrast).
- **Roads on the sphere.** Each link is built in a chart of its own and published in every frame it comes
  near (C4: each settlement's frame holds the roads within its reach, a travel frame those within 90 km of
  it, the world's all of them), so the paint and the decks are drawn true to width near any city. Miami has
  no roads: its plain stands under the 5 m the roads keep above the finer shore.
- **Straits.** Continents are told apart on a 20 km grid whose neighbours join only where the land between
  is dry every 2.5 km; roads never cross the sea, so Britain, Japan, Copenhagen's Zealand and Indonesia's
  islands have networks of their own, or none (no sea bridges or tunnels yet). The gaps the routed
  candidates leave in a continent are filled by trying the nearest pairs across them (`GAP_TRIES`,
  `GAP_BATCH`), which on the stand-in's noise continents cost tens of seconds: without a bake only the
  cities within 5000 km of the megacity have roads (`PLAN_STANDIN_ROADS`).
- **Wide water on the routes.** A route that finds no way at any corridor width tries once more with the
  rivers' water and the lakes open, a metre of bridge for each (the Congo, Lake Nasser's arms); bridges walk
  out at most 1.5 km either side of a crossing, so a river much wider than that would leave road on the
  water (none on the Earth). Junctions keep `JUNCTION_DRY` off the water and bridges `JUNCTION_CLEAR` off a
  junction: where two roads leave one side by side over a river, one's deck may be under the other's
  surface (one point on the Earth, counted in world_test as beside another road).
- **Corners at a city's edge.** Gates are found before the corners are rounded, so a corner near the
  edge can clip a built town (1 point in 25 m on the Earth, 3 on the test bake; world_test fails at 50).
- **Frames** (C4: `TerrainFrame`, `src/app/frames.c`). Each city is laid out in its own frame and the engine
  works in one at a time. Left over:
  - *Entering a city's frame* no longer stalls: a second clipmap is filled in the frame ahead
    (`Frames.ahead`, from 20 km before the change; `terrain_gpu_ahead`) and swapped in (0.1-3 ms for the whole
    change, was about 40 ms). If it isn't ready (the game started inside the change zone, or the camera came
    faster than the fill, 40-50 ms on a quarter of the cores) the old refill at once still runs. While
    the camera is within the zone the ahead clipmap is kept moving with it: a second worker's updates, small.
  - *Neighbours are drawn as their proxies*, each city's made in its own frame and turned into the active
    one at the camera (`src/render/proxy_gpu.c`, up to `PROXY_LAYERS` 4 cities at once; a fifth within 20 km
    would go undrawn). On the Earth no neighbour's towns come within 32 km of a camera in another's frame
    (`world_test --neighbours`), so it shows only on the test bake and the stand-in (Seoul and Daejeon, Milan
    and Turin, 10-15 km). A neighbour's chunks are never drawn; world_test checks none come within their
    reach. The proxy pool holds Los Angeles's edge view since HM3b (16,165 of 20,480 pages with the houses'
    prisms), with about a fifth to spare for a neighbour's tiles.
  - *The bend far out in a city's frame.* A city's frame is kept to 45 km beyond the disc its footprint lies
    in; out there the chart's distortion moves the clipmap's edge (32 km off) up to about 4 m from where the
    planet's patches put it (world_test's flight measures it), a tenth of a pixel. Within a travel frame it
    is 0.0 m.
  - *Within a lineage things stand.* A travel frame is made continuous with the last (the same place and axes
    at the camera), so chunks, collision and the clipmap's samples made in the one before are kept (the proxies
    are kept across every change);
    they are off by under a metre at the clipmap's edge, and are replaced as the camera moves on.
  - *Clouds* are noise in the frame's (x, z): entering a city's frame moves their pattern, but only where
    they are out of reach then (CLOUD_REACH, PLAN_FRAME_NEAR). The moon is fixed against the compass now
    (east, up, south), not the frame, so it no longer turns with it.
- **Cities the cut leaves short.** About 50 cities lose 3% or more of a disc of their size to the coast and the
  mountains; 75 are grown, up to twice their radius. Lima keeps 71% (a strip between the Pacific and the
  Andes), Tokyo 90%. The cut reads the bake's 2.4 km samples, so narrow water (New York's Narrows) dips only
  centimetres below the sea, and a road may cross it on the ground (the bridges are only over the bake's rivers
  and lakes). The steep cut's values (8% at mip 0,
  patches closed over 6 km, 2 km into it) were set on Los Angeles's map, not tuned city by city.
- **Holes and islands.** The cut makes holes in a footprint where a range stands inside it (the San Gabriels in
  Los Angeles, the Santa Monica Mountains), and pieces beyond a range or a bay may join it only round the far
  side. The city's edge, belt and perimeter boulevards follow every one; whether a hole should be a park, the
  mountains as they are, or filled is a look to decide.
- **Megacity scale** (S1). The fringe over which a city thins is still 3 km deep (`CITY_FRINGE`) on a 60-150 km
  city, and the urban relief falls with size to about 4 m on the largest; the Earth's lift under it (up to about
  4%) now gives the large-scale shape. The proxies reach 20 km, so most of a city's skyline beyond is the
  planet's patches only, and from the air at night the haze hides it (see the Earth, above). Merging pushes
  some neighbours into one (14 pairs on the Earth since the lakes cut too, Qingdao taking Yantai: the list's 227
  rows make 177 cities); Perm has no GHSL
  centre and is built at the smallest size.
- **Steep cities.** Under a footprint the Earth at 20 km tilts up to about 4% (Almaty; 0.6% on average); the
  procedural mountains and canyons fade out under the city's ground, and a building on a grade stands at its
  plot's highest ground with steps up to its entrances.
- The sea itself isn't in the terrain yet: the basins it will fill are only low ground.
- **Roads out of a city bundle.** Every colossal city keeps three links in the design, but links leaving it in one
  direction share a road (Steiner junctions, roads beside each other joined), so it may have fewer gates; the
  megacity has three on the Earth (two freeways and a trunk road, their gates 65-125 km out at the built
  towns' edge). Small changes to the routing's costs reshuffle which.
- **Clouds sit on the hills.** The deck's underside is at a fixed height (about 200 m), so within a city's cloud
  border a road climbing into the hills runs into it (see Landforms, Seen from the city, and Weather).
- **Start-up.** Building the world on the Earth takes about 10.3 s on 32 threads (6 s before the roads went
  global): placing the 177 cities 4.3 s, the rivers through them 0.8 s, the roads 5 s (the coarse grid over
  the sphere 0.9 s, candidates 0.7, fine routes 1.8, merging 0.7, profiles 0.4, the index 0.4); every test
  and the game pay it. Profiles and fine routes could be made lazily for the roads near the
  camera, or the world cached on disk by a hash of its inputs.
- **Determinism across compilers.** It did tip: with `/fp:fast` the game placed about six of the 177 cities
  differently from the tests (up to 23 km; found by the streams' plan probes, W2a). The game now builds the plan
  and the ground without it (`neoncity_world` in CMakeLists.txt), and its probes match the tests' exactly. Another
  compiler or platform could still differ; the streams' file would refuse to load and say where.
- **Routing:** costs are first guesses (mountains 4, plateaus 1.5 and hills 0.6 times a metre on the coarse grid;
  grades over 3% and steeply over 8% on the fine one). Roads beside each other within 1.5 km are joined, further
  apart they stay two (some parallel freeways 20-50 km apart are real alternatives).

## Water
The major rivers and lakes (HydroSHEDS) and the small streams derived from the land (`build/earth.streams`), with
their beds fitted along each drainage tree and each lake's level (`tools/earth_streams.c`); the procedural land
fades out within 1 km of the real water, the ground is carved to the water's floor outside the cities, and lakes cut
the footprints 200 m back (W2a; see `data/earth/SOURCE.md`, "Runoff and the streams"). Left over:
- **The water itself** isn't drawn: the channels and basins are empty.
- **The roads between the cities' bridges** (W2c, `plan_roads.c` "Bridges", `src/city/road_bridges.c`): the routes
  cost each river crossed (a kilometre of road and 20 m more for each metre of bridge) and keep out of the
  lakes and the rivers' water; every crossing of a river or lake out in the land is a bridge, its profile raised
  to clear the water, the ground under it left as the water's (340 on the Earth, 57 km of span). Left over:
  - **Lakes block the routes**, so roads go round them: road 36 (a junction south of Lake Erie to one near
    Toronto) runs 580 km for 342 straight, round the lake's east end. Big lakes the real roads cross on long
    bridges or causeways (Lake Pontchartrain) would want a cost instead of a wall.
  - **On a city's ground there are no bridges.** Inside a footprint and its belt (urban weight over 0) the
    ground is the city's, which the roads don't move and the water carves no bed in, so a road crosses a river
    there on the ground; a river crossing the belt in one of W2b's channels is filled where the road crosses it.
  - **From afar.** Past VIEW_DISTANCE (1.9 km) the chunks don't draw the decks, and the road's paint lies on
    the water's bed under where the deck is. The decks aren't in the proxies.
  - **Plain decks.** A slab with parapets, wall piers evenly every 40 m at most whatever the ground under them
    (up to 500 m tall where a road crosses a deep valley at its grade), no bearings, expansion joints,
    abutment walls or lamp posts (the freeway's pools light the deck as they do the road). The deck's
    asphalt is the city's, marked as the road; the walker stands on it and its parapets stop the walker.
  - **Culverts.** Streams pass under the roads in the embankment's fill: there is no opening for them, and
    with water drawn they would pond against it upstream.
  - **Cost.** The routes read the water near their corridors and the bridges walk each crossing out: the
    world builds about 0.7 s slower on 32 threads (5.5 to 6.1 s; 11.6 s on 8).
- **Rivers through the cities** (W2b, `src/plan/plan_water.c`, `src/city/channels.c`): concrete channels straight
  across each neighbourhood, bridges at every arterial and boulevard. Left over:
  - **Storm-drain banks** (the user's request, 2026-10-28). The channels should read more like storm drains, with
    banked (sloping) sides rather than sheer walls: the walls, the floor's width, the ground's cut
    (`channel_cut`), the parapets and the walker's barriers all follow from the cross-section.
  - **Dead ends at the banks** (the user's request, 2026-10-28). Only arterials and boulevards bridge a channel, so
    many local streets end at its wall, and a lot of them look unnatural. Review how roads cross the rivers in the
    cities (more bridges, or streets turned to run along the bank), and have the blocks cap a street's end with a
    building, so there is a reason there is no bridge there.
  - **Confluences.** Where a tributary meets another river inside a neighbourhood, its channel ends at a wall under
    the last bridge before it (a culvert, in effect), not in a junction with the other's.
  - **Shallow crossings.** A river crossing a road at a shallow angle makes a long deck (90 m at one near the LA spawn);
    one running along a road within its width would put the road over the channel with no deck under it.
  - **Along the city's edge.** A river running just outside a perimeter boulevard, within its shoulder, cuts into the
    boulevard's outer half; the verge's corner cones aren't cut round a channel.
  - **Straightened.** The channels run straight between the roads, so they leave the real river by up to a
    neighbourhood's half width (~200 m); out in the belt the ground's bed follows the river again.
  - **The view from afar.** Past the chunks the ground's cut is all that shows of a channel, and across the towns it
    is 48 m wider than the channel each side, its banks easing up over 40 more (`TERRAIN_CHANNEL_CITY_PAD`,
    `TERRAIN_CHANNEL_BANK_M`: wide enough for the 32 m level the chunks are drawn over at VIEW_DISTANCE, and the
    same at every level to 64 m so the clipmap's levels agree; none coarser cuts it). From the air a channel reads
    as a broad trough among the proxies.
  - **Dark at night.** Nothing lights a channel's floor but the street lamps above the walls; the floor reads as a dark
    strip from the air.
  - **Cost.** The channels are laid out at start-up (0.8 s on 32 threads, 1.5 s on 8, for 234,000 pieces across the
    towns, 78,000 km, and 237,000 bridges on the Earth) and held in memory (about 105 MB, 73 of it the pieces'
    outlines at up to 12 corners each; a packed store would take a third).
- **Notches.** A stream's path runs over 500 m cells and is corner-cut, so on a hillside it strays off the valley
  floor: at a tenth of its length the ground stands 59 m or more over its bed, and the carve, capped at 30 m
  (`TERRAIN_WATER_CARVE_M`), leaves a notch there rather than a valley. Paths snapped to the full detail's valley
  floors, or a wider and gentler cut, would read better.
- **Fills.** About a quarter of the streams' points, and of the rivers', lie more than 2 m under their fitted level
  (pits the fit fills rather than cuts: 7.7 m on average for the streams, 5.4 m for the rivers); with water there
  they would be ponds. The fit weighs cut and fill alike (the user's choice); weighting the fill more would cut
  deeper notches instead.
- **The banks** rise at 1 in 2 out of every channel and lake (`TERRAIN_WATER_BANK`), whatever the river's size and the
  ground; the lakes' basins fall 1 in 20 to 10 m. Values set by reasoning, not yet judged by eye (night captures
  from the air show nothing; `terrain_test --map out.ppm km x z` draws the ground with the water in cyan).
- **Cost.** The water is read at every land sample: the planet's patches fill about 20% slower (0.98 to 1.18 ms),
  the clipmap round the city 11% (428 to 477 ns a sample); a query near the water is about 2.2 us.
- **Face seams.** 246 of 623 streams reaching a cube face's edge find no start on the next face, and 189 that do
  start higher there.

## Weather
The start of a weather system (`src/core/clouds.h`, `src/app/weather.c`, `shaders/sky.frag`, `cloudCover` in
`shaders/common.glsl`; see the README). The rain clouds gather over the cities and a border round them. The
countryside has a clear sky with the real sun, moon and stars over it, which light the land (the day/night roadmap,
DN0-DN9; README "Day and night"). Left over:
- **The deck over each settlement's ground** (DN10, done): one height per settlement, its core's; a settlement's
  relief (up to `PLAN_RELIEF_MAX_M` 40 m) moves its streets under a level deck. Between two settlements the deck
  slopes over the gap (`DECK_BLEND`); the march's span over the cities' grounds is one, so a ray over two cities
  hundreds of metres apart in height takes its steps over the taller span.
- **The field is static.** The clouds drift through it, but it doesn't move: no fronts, no clouds forming and
  clearing, no rain out in the country. Rain intensity still drifts on one global clock, scaled by the cover over
  the camera. The megacities' constant rain is meant to stay; the rest of the world is to get a full weather system
  (fronts, dry spells, snowfall), for which `--rain 0` (dry) and the fade below `RAIN_DRIZZLE` are the start.
- **The moon and stars are the real ones** (DN0, `src/app/sky_clock.c`): they wheel with the UTC clock, by where
  on the planet the camera is, and the moon has its phase and sets. The sun lights the sky and the haze (DN3), the
  land (DN4), the clouds (DN5) and the city (DN6), on the city's own clock (DN7), shown on an HDR display if there is
  one (DN8); the docs and costs are DN9's, and what is left of the day/night roadmap
  (~/.claude/plans/day-night-cycle.md) is DN10's mop-up. The star cube is not a real catalogue: the pole star and the constellations aren't where they are.
- **The night isn't physical against its anchor** (DN1, README "Light and exposure"): the moon and the starlight are
  about 70 times the real ones (`NIGHT_LIFT`), the deck's underside five times the brightest real city-lit overcast,
  and the lobbies and the impostors' offices about 1/17 of real ones (the kit's `bake_scale`). Kept as the look. The
  auto exposure (DN2) opens the eye only 0.8 of a stop on the moonlit land against the city, so lowering the moon to
  the truth would darken the land by six stops. The sky (DN3) lights the air with a quarter of the lifted moon
  (`MOON_AIR`), not the real one's 1/70, which would leave no moonlit sky to see.
- **The auto exposure's key was tuned on the night** (DN2, `light_units.h`); by day the slope above `KEY_DUSK_EV`
  (a stop a stop) was only checked, on the sunlit land (DN4, half a stop under the meter, below) and the street
  under the deck (DN6, 4.6-4.7 for a meter of 5.1), not tuned. The ACES fit is kept (nothing clips at noon), with AgX
  the candidate if hues skew. The meter weighs the
  sky like anything else; by day it may want the sky above the deck left out (the plan's idea). There is no lens
  dirt or flare. The pre-exposure has no frame
  history to rescale yet (no pass reprojects colour); one that does must take this frame's over last frame's.
- **No light dome from afar.** From the countryside a city shows as its clouds, lit sodium-orange underneath near
  it, and its proxies; the haze itself doesn't glow over it, because the haze's colour is one per frame
  (`frame.sky.x`, the air round the camera). A glow in `hazeColor` towards each nearby city would add the dome.
- **Seen from the countryside** the proxies still take the band at the chunks' edge (`edgeFog`), as the city does;
  the clouds leave it off out there (`cloudFog`), and since DN4 so does the land beyond a kilometre of a settlement
  (`terrainFog`), where by day it stood as a white wall 1.9 km off all round. The moonlit haze, `MOON_LIGHT` and
  the star brightness are first guesses, tuned by eye from a few `--cam` views.
- **Star field:** a uniform scatter; no Milky Way band or constellations.
- **The sky (DN3) left over** (README, "Sky"):
  - **Twilight is violet**, as Hillaire's RGB model makes it (its ozone absorbs green most); real civil twilight is
    bluer overhead. A spectral sky or a nudged ozone would bring it back, if it reads wrong once the land is lit.
  - **The fog's clear air is lit at the eye** (`airLight`: the sun's light, reddened, constant along the sight line),
    so a far mountain still in the sun after it has set at the eye goes unlit, and the Earth's shadow rising in the
    east at dusk isn't in the fog (it is in the sky). The froxel volume of the plan would carry it; it wasn't needed
    for land within 20-40 km.
  - **The air's light comes back two frames late** (`frame.air`, read back as the exposure is): a jump of the clock
    (a new `--utc`, a frame change) lights the haze with the old sky for two frames.
  - **The smog stays as thick by day** (`TERRAIN_HAZE` 4 km): the countryside's haze, dark at night, is a white
    haze by day, and from high up over unlit land it is all one sees until the land is lit (DN4). Whether the land's
    haze should thin by day is a look call for then, with the user's rule in mind: fog is to be reduced, not
    leaned on.
  - **The city's reflections** (`envReflection`) see the sky round the camera since DN6 (`daySky`: the clear sky's
    L1 radiance, the deck's even grey under it) over the night's; low down they still take the haze's colour times
    1.5, a night's hand value. The land's (`landReflection`) take the sky's L1 radiance since DN4, so a puddle shows
    a smooth blue sky with no sun's aureole in it (the glint is the sun's own).
  - **The sun's disc is clamped** to what the 16-bit target holds (30000 pre-exposed), so `--preexpose` changes it
    where it clips; the bloom spreads it either way.
- **The land by day (DN4) left over** (README, "Sky", "Sunlight on the land"):
  - **The grass colours** were made at night. The land's
    (`meadow`, `reeds`) were raised after DN4, when daylight showed their blades at 0.7-0.8 of the ground they stand
    in (roots most, x1.8; tips x1.3; dry x1.2), so they now match it: 0.9-1.1 unlit, 0.8-0.97 lit, looking down and
    at grazing (the blades' pixels against a `--nograss` frame of the same view, back through the tone curve). The
    far field follows them (`grass_field`). The city's lawn and rough (`assets/grass/lawn.json`, `rough.json`) were
    checked against the parks' ground under the deck by day (DN6) and already matched it, so they are unchanged.
  - **The light on the land is the eye's air**: `AIR_SUN` is the sun through the air as the eye sees it, so far land
    lower down isn't redder than the near (only its horizon is its own: `sunOverAt`); land higher than the eye loses
    the sun when the eye does. The fog's light likewise (DN3), so from 10 km up at sunset the haze over land the sun
    has left still glows gold.
  - **The unlit debug views** (`--grass-debug albedo` and the rest, F10's lights-only view) are drawn under the
    eye's exposure, so by day they are black or white; they were set for the night's.
  - **The sky's light is L1** (four numbers a channel): no sun-side brightening finer than a hemisphere's gradient,
    and the puddles' sky (`skyRadiance`) is as smooth.
  - **The exposure's day key** (`KEY_DUSK_EV` and up, a stop a stop) leaves noon land shown half a stop under what it
    meters (13.2-13.75 against 13.7-14.2): bright, as a game's day. Not tuned further; the deck by day (DN5) may move
    it.
- **The deck by day (DN5) left over** (README, "Clouds", "By day"):
  - **The smog's cap (DN10) is taken at the line's higher end**: a sight line from over the countryside to a city,
    or the other way, takes the cap of one end only, so the part of it over the other's ground is capped or not as
    that end is. The countryside's smog is its own call (DN3, above).
  - **The day's deck is not the night's** (two transmittances): by night a column is about 1 deep and broken, by day
    the billows are twice as thick with a sheet 4 deep between them. Seen from below the day's underside is softer,
    the sheet having filled the breaks; a column's light still follows its billows, but the mammatus-like texture of
    the night's deck is gone by day. Retuning the night on the day's deck would make them one.
  - **The far deck is flat** (`farDeck`): past 18-30 km a flat sheet at the cover's opacity, lit as a whole top or
    base; from high up a far city's cloud has no relief.
  - **The band of bright sky under the deck's edge** at dawn and dusk (the plan) comes from the low sun's light
    followed into the deck towards it (`depthSun`, 3 km) and the far deck; not checked from inside the border at a
    low sun, where it would show.
  - **`deckLight(rel)`** (the plan's field with a C mirror) has no user: the lamps' photocell (DN7) reads the
    fragment's cover on the GPU (`lampDaylight`), as the land (`deckThrough`) and the city (`skyCover`) do.
- **The city's clock (DN7) left over** (README, "Streets and light", "The city's clock"):
  - **Shops, lobbies, signs and adverts keep the night's hours**: no shutters coming down at night, no lobbies
    dimmed after hours. A neon city that never shuts was the call; opening hours by district would be next.
  - **The hour is the camera's**, not each settlement's: a far city drawn as proxies shows the camera's hour (a
    few minutes off at most within a megacity; hours off only for another continent, which isn't drawn).
  - **The impostors' cleaners' state stands for the working day**: every panel on, nobody at the desks. A
    "working" state with people waits for IM9b's people.
  - **Television rooms** (`makeRoom`'s 14% of dark rooms) don't follow the hour; nor do the rooms' people.
  - **The shadow passes' light ranking** (`lightImportance`) still counts a lamp its photocell has switched off,
    so by day past the deck rays go to dark lamps. Harmless (the daylight swamps their light) but wasted.
  - **The day of the week has no holidays**, and solar time isn't civil time (no zones, no daylight saving): an
    office in Los Angeles empties at 17:00 solar, about 17:00-18:00 by the clock on the wall.
- **The HDR display (DN8) left over** (README, "Light and exposure", "The display"):
  - **White paper and the peak are flags** (`--hdr PAPER PEAK`, 203 and 1000 nits), not read from the system:
    Windows knows the display's peak (DXGI's `IDXGIOutput6::GetDesc1`) and the user's SDR content brightness, and
    neither is asked. No in-game key turns HDR on or off, nor sets either level.
  - **Judged on numbers, not on the display**: the frames were decoded and compared with SDR's, and the first look
    on the user's monitor is still to come. The shoulder (`KNEE` 0.8 of white paper) and 203 nits are where the
    look calls would be.
  - **The shoulder is per channel**, as the ACES fit is: a saturated neon tube rises in its own channels and keeps
    its hue, where SDR's clip whitens it. A hue-preserving curve (on the maximum channel, or on luminance) would be
    the alternative if the neon looks too saturated.
  - **The bloom and the grain are SDR's**: the same bloom strength above paper white, and the grain's amplitude
    capped at white paper's.
  - **An HDR `--shot`'s BMP** is the HDR frame clipped at white paper, not the SDR tone curve's frame; the capture
    scripts run SDR.
- **The city by day (DN6) left over** (README, "Streets and light", "By day"):
  - **How much sky a surface sees is a guess by height** (`cityOpen`: 0.4-0.55 at street level, all of it from 90 m
    up), not the street's real canyon: a low-rise street under the deck is as dim as one among towers. A per-chunk
    sky-view factor (from the plan's heights, or traced once per chunk) would tell them apart.
  - **The sun's shadow in the city** (DL3: `daySun`'s slot) reaches 200 m (`SUN_RANGE`) from a receiver within
    `SHADOW_FAR`, with the TLAS's casters only (see "The sun", above: casters beyond `RT_RANGE`); past `SHADOW_FAR`
    the sun is only thinned by the sky a surface sees.
  - **The arcologies' halls** keep the night's light inside; only their glazed crowns show the day's sky.
  - **Falling rain** is lit by the day through the rain mist (DN5), as the street's lights light it; the drops' own
    floor (`composite.frag`, a constant) is the night's.
  - **The sky is drawn in its own radiance**, the surfaces in the lighting's units, where Lambert's 1/pi is left out
    (light_units.h): the sky (`sky.frag`, the sun's disc too), the clouds' daylight and the air's in-scattering all
    hold radiance per steradian of the irradiance units, so against a lit wall they look pi times (1.65 stops)
    darker than they would by the anchor, if the derivation holds (not yet measured on a frame). The night was
    tuned by eye and would hide it. The city's day takes the sky as it is drawn (`daySky`,
    `dayOvercast`: the light over pi), so reflections match the sky above them. Needs checking against the anchor,
    and if so the sky's writers times pi, with the night's sky constants (`MOON_AIR`, `nightGlow`) retuned.

- [ ] Lima's deck: the deck hangs over a city's highest ground (city_settlement_deck, snag 4 of 2026-11-13), and
      Lima's footprint climbs 4290 m into the Andes, so its deck is ~4.4 km over the coast. If that looks wrong,
      a deck that follows the terrain (a constant height over the ground under it) is the fix.

## Curtain wall relief
Piers, beams, mullions and a coping on office towers' curtain walls (`src/city/mesh_relief.c`, `shadeTrim`), after
`Bishopsgate.png`; see "Surfaces and roofs" in the README. Calls made that could go the other way:
- **Which buildings:** every office-tower curtain wall (`relief_on`). Ribbon, punched and slit windows stay flat, as do
  curtain walls on shophouses and the like. A ribbon-window version (beams only) would be the natural next one.
- **Mullions on one tower in six** (`relief_style`'s glazed and `reliefLights`, salt 76 on the style hash), with the
  pane rail; the rest keep whole-bay panes. Where narrow bays put a pier on every second line, the line between keeps
  its heavier mullion on every tower, since it sits on the bay's frame.
- **Memory:** `POOL_PAGES` went from 3640 to 4300 (427 to 504 MB) to hold the chunks' reach, and the bottom-level
  structures from about 45 to 55 MB. The relief has no level of detail of its own beyond the mullions: a far chunk
  keeps every beam. Beams are the bulk of it; a chunk could leave them out past 300 m or so if memory matters.
- **Proxies** don't show the piers, so a relief tower's near mesh is a little paler than its proxy where they meet
  (`shaders/proxy/proxy.frag`).
- **Cables and blade signs** still run back to the glass's line, through a beam or pier they happen to meet; cheap to
  leave, and hard to see.
- **Seen through a real window**, a far facade shows its piers (they have backs) but only the sill and soffit of its beams.
- **No shop piers:** a shopfront ground floor stops its piers above the fascia, because its 6 m bays and boards don't
  line up with the tower's; a lobby's land on the pavement, and stop short of its doors.

## Interior impostors (next)
Deep open-plan office floors, baked offline with global illumination and drawn behind the glass from layered,
multi-view depth impostors in place of interior mapping. The design is `docs/interior-impostors.md`, and the look
target is `docs/reference/office_night.png`.
- **Done:** the design (IM0); the baker's skeleton and the representation spike (IM1); first light in the engine
  (IM2: `--impostors`, F8); the path tracer (IM3: full GI, `bake_test`), with three of IM1's test floors re-baked.
  Light (IM4: photometric kit, exterior bases, exposure, BC6H and BC7). The floor generator (IM5: twelve generated
  modules in the engine, `interior_lab office`, `office_rules`).
  The city (IM7, doc section 20: modules chosen by the plate behind each face, the building's side, on by default, a streamed near tier).
  The last furniture and real windows (IM10, doc section 21: glass that can see out shows the city behind it).
  The catalogue and one command (IM8, doc section 22: `interior_bake --catalogue`, `--check`).
  Screens, rain and dark floors (IM9a, doc section 23).
- **Next:** people and new kits (IM9b), which need art first. Unchecked from IM10: the fade at 112-150 m on a walk, L-shaped plates. Impostors now cost +1.8 ms on the city pass at level, against a 0.5 ms target.
- **Screens hardly show from outside** (IM9a): small, often facing away, and their light is faint. Brighter ones would change the approved look.
- **No drops or running water on any building's glass,** impostor or not.
- **No time of night:** window light is fixed per building, so floors can't go dark as the night goes on.
- **The sky behind a real window has no clouds** (seen 2026-12-24, floor 33 of `e3afbe60` at noon): bright blue under an
  overcast, black by night. The clouds are composited by `depthResolve`, which takes the pane's sample 0, so they stop at
  the pane, as smoke and flames probably do (next).
- **Check smoke and flames behind real windows.** They depend on `depthResolve`, which takes the pane's sample 0, so they probably stop at the pane.
- **Reflections on side windows get masked out** where you can see through the window to the other side (real windows, IM10).
- **Leftovers:** no mips; the city pass is about +1 ms at a share of 0.4, twice the 0.5 ms target; off the tiled floors ("Explorable interiors" below) corners aren't drawn as such, so a desk can be cut by the side glass; a long L-shaped face has one plate depth; the base tier keeps the old BC6H fit until it is next baked; the floor's
  neon streaks are fainter than the reference's; up close, thin lights under a texel still break up.
- **`BAKER_VERSION` is changed by hand** (`tools/interior_bake/bake.h`): a change to the tracer or the encoders that forgets it leaves old bakes reported as up to date.
- **The furniture is in** (IM6 and IM10, doc sections 19 and 21). Only the lounge's low table is still a box, and books are textured cuboids by choice.

## Explorable interiors (in progress)
Office floors you can visit by lift, tiled from the impostors' modules so they are the same from every side. Design:
`docs/Neoncity-Explorable-Interiors-Roadmap.md`; the first tower, the budgets and the tiled floor:
`docs/explorable-interiors-target.md`.
- **Cores off the middle** are in (EI1c2a): off it, against a face or in a corner, with black glass there. Left:
  - One stacked section in six has part of its core past the one below (`building_lab`), so one shaft in twenty passes
    through the ring of a podium's floor.
  - Corner cores are rare (3% of tiled plates), because the rings stop at 8 m and a corner core then takes 25% of a plate or more.
- **The lobbies have their towers' cores** (EI2). Left:
  - 73 podiums, setbacks and crowns in 1 km have no lift, or no room for it in the lobby (126 impostor floors): nearly half are on five stepped towers of many short sections, whose cores are full. EI10's stairs reach them.
  - 33 sections in 1 km have a lobby that can't be laid out round the tower's core (211 impostor floors): the core is turned against the lobby, stands in the entrance's way or past the lobby.
  - **Lift banks and sky lobbies** (the user asked, 2026-12-24): a real tower's lifts are in banks, each with doors only on its own
    stretch of floors, blind past the rest, and the tallest change lifts at a sky lobby, where the shafts can stand elsewhere above.
    Both are in (EI9b, EI9c; "Banks and the change of lifts" in the target doc), and the change floor is seen from outside as it is (EI9d; "The change floor"). Left: the outside cube shows only its glow.
  - Towers with shops on the ground have no lobby, so can't be entered: half of those with impostor floors. EI9e: an office door between two shops, a small
    lift lobby behind it (the user, 2026-12-27), made so that homes can use it later.
  - **Plant floors** (the user, 2026-12-28): to be walked into from the stairs, never by lift, with the lifts' machinery over their shafts. After the rooms (RM1-RM4) and the stairs (EI10): EI10b.
  - **Lavatories** behind doors that open: on the change floors (in, EI9c1, empty), and in the lobbies (the user, 2026-12-27): the toilet models come from the user before RM1.
  - A big core's leftover is all risers, up to 9 x 15 m of blank stone in the lobby; its toilets and stores could go in there.
  - A core too small for a stair has it beside it in the lobby, and the office floors show none.
- **The lifts work** (EI5a: `src/app/lifts.c`; "The lifts" in the target doc). Left:
  - **The banks' signs** ("36-66" over the doors: `emit_bank_signs` in `src/city/mesh_lobby.c`, `bankText` in `shaders/city/lobby.glsl`) are to be reworked
    (the user, 2026-12-27, at EI9b1's sign-off), but later (the user, 2026-12-28, at EI9c1's: signage gets a pass of its own, all fine for now). The floor indicators are Nixie tubes and the change floors' signs brushed steel with amber letters; these are still white figures on black.
  - **The lobbies' security gates** are before every lift or none (EI9b1: `place_all_gates`; 82% of the lobbies with working lifts, EI9b2's lifts beside the core
    included). Later, perhaps: glass panels in the lanes that open as you walk up (now they stand open).
  - The car's light goes out of its doors, and the floor's in, by the probes alone: no patch of it lies on the carpet before them.
  - They make no sound (the game has none yet).
- **A core wall beside its lit strip is too bright**: `tools/interior_light.py` view C, x1.72 of the traced one where the limit is 1.5, all of it at a shallow angle along the strip. Seen from EI9b1 to
  EI9c1, while the banks had floor 49's hall on another side (build 3a0a56a to see it). EI9c2 moved the hall again, so that view looks at a meeting room and passes, as at EI8: nothing was mended. The check
  wants a view along a bare strip, on a floor picked for it.
- **The change floor's shadow rays** take 0.41-0.76 ms of GPU time against the budget's 0.5 (EI9c1; an office floor's take 0.11-0.30): it has up to 52 lights, 41 on the target tower's. The whole frame is 6.2-7.5 ms of 13.5.
- **The ride is the loading** (EI5b; "The lifts" in the target doc). Left:
  - Once in most runs, 20-30 s after the start, one frame takes 150-230 ms, with or without a lift: the wait is in `vkWaitForFences` while our own
    passes on the GPU take 4.6 ms, so it looks like the driver's. When it falls in a ride, the ride's longest frame is that one.
- **The outside cube is in** (EI6: `src/render/outside_gpu.c`). Left:
  - It takes 1.1-1.5 ms of GPU time every frame on a floor, inside the 1.5 EI8 gave it. To try: a face every second or third frame, no 4x MSAA under its 2x
    supersampling, fewer proxies.
  - Its update takes the main thread up to 1.0 ms, the whole of a ride's share.
- **The floor and the lifts' cars are lit by light probes** (EI7a-EI7c: `src/render/probe_gpu.c`; "The bounced light" in the target doc). Left:
  - In the half metre under the windows' sills the floor has too much in the sun (x1.22 of traced for all that faces up): the probes over it see out and it doesn't. Moving
    them (EI7c) doesn't mend it; a closer lowest layer, or the windows' light worked out apart from the probes', would.
  - High up the core's walls, by the bars of light, the probes have about a third of the bounce there is within 40 cm of the ceiling: 1.5 m apart they can't hold it.
  - 58 of the largest floor's 1,800 probes can't get out of what they are in within half a cell. No point is darker for it that the check finds.
- **The first building is through its gate** (EI8: `tools/interior_gate.py`; "The gate" in the target doc). Left, small differences between a floor and its impostor:
  - The impostor's window film doesn't blur the lamps behind it, as the floor's own does.
  - What stands behind the impostor's glass is a little lighter than on the floor.
  - From outside, the floor's blinds are dark where the impostor's are pale: its glass lights a blind's near side by the room, whichever side that is.
    Not to be seen in play yet: every plate that can be entered is convex. It will be once an L, T, U, cross or courtyard plate can be, looking from one wing to another.
- **Glass lifts** (the user, 2026-12-23: definitely wanted; 2026-12-27: after phase 2 of the roadmap): glass panels in place of that black
  glass, so you can see the lift cars moving behind them.
- **Every ring is baked and drawn from tiles** (EI1c2b, 2026-12-25). Left, for the next time the bakes are made anyway:
  - The baker no longer leaves solids open to the tile's end (EI1c-s, "ei1cs-solids-1"), so all 252 tiers count as out of date. The bakes in
    use are older and are mended as they are read (`interior_depth_mend`). Baking all again: 9 h 30 min and 4.1 GB more of LFS, which would
    take the account past its free 10 GB.
  - Close to, a plant's or a chair's outline is in blocks of 4 texels, where a block's 8 depths (BC5) have to do for the leaf, the wall
    behind it and nothing at all.
  - The impostor squashes a whole floor to the building's floor height (partitions stand about a tenth low), and the floor you walk on doesn't, so
    the two part a little there.
- **The bakes are held against whole floors** (EI1d: `interior_bake --match`, `--check`; "The bakes against the floor" in the target doc). Left:
  - On a late shift a dark corner room is 2 to 4 times as bright in its bake as on the floor, being lit by copies of itself with their one lamp on
    (`ring6_corner_room`, `ring8_corner_room`): nearly black either way, and only new bakes could mend it.
  - `--floor`, the path-traced reference, does rectangular floors only: no drums, nor floors in two compartments.
- **The furniture is at game weight** (EI3: `tools/office_pack.py`, `NeonCity --furniture`). Left:
  - Its 134 MB of maps load at the start. A ride could fetch them, now that it is the loading (EI5b), but it takes nothing off the start until
    the materials can be loaded one by one.
  - The desks and the conference table have 380-400 texels a metre, half the smaller pieces', so their tops are a little soft at arm's
    length; 4096 maps would add about 17 MB for each of the four.
  - The in-tray loses about 6% of its surface, among its loose papers (`--sheets`, which would keep them, hangs on it).
  - **Half the impostors' tiles show their pieces mirrored**, print included (the module frame is left-handed). The floor you walk on mirrors
    the pieces with no text to match, and keeps what has text the right way round (the user, 2026-12-24); the bakes stay as they are.
- **The floor can be walked on** (EI4a: `--interior`). Left:
  - Its shadow rays reach 0.69 ms with a desk filling the view and about 0.6 before the lifts, over the 0.5 budgeted (EI0); the filter
    takes up to 0.8 more, which no budget has. Six lights a pixel and two rays for the glass: fewer of either is the first thing to try.
  - Its lights stay in the state they had when the floor was first drawn; they don't follow the clock while you are on it.
  - Its doors are shut and solid but for the lifts' (stage 7).
  - Concrete seen from the street mirrors lamps and city only in the first tile a ray enters, and as plain images rather than streaks.
- **The bakes' ceiling panels have no diffuser** (the floor you walk on has, as the lobbies do): add it to `src/office/furniture.c` when the floors are next baked
  for another reason; not worth a bake of its own (the user, 2026-12-25).
- **The floor's glass and the city through it** (EI4b). Left:
  - **At a window looking down from floor 49 the city takes 7.4 ms** (EI8), over its 6.0 (the frame 11.3 of 13.5). Culling to the windows doesn't help
    there: it is the towers' own shading.
  - By day a stepped white band shows along the horizon, over the distant proxies and under the cloud (orange at dusk). It was there before EI4b.
  - Reflections smear where the eye can't see what the glass mirrors (behind beams, partitions, hanging lights).
  - Blinds shade the sun and the moon, but not what a floor's own fittings throw on the glass behind them.
  - A floor the street sees as interior-mapped rooms (no impostor) shows curtains in some bays; the floor you walk on has only blinds and film there.
- **Tiled floors' memory:** 1.7 GB on the GPU with every ring, side and light state (410 MB with the 6 m ring alone).
- **Tiled floors' cost:** every ring against the 6 m one alone is +0.0 to 0.2 ms on the city pass, and +0.65 on the street
  (`--cam 1139.3 262 1.7 0 20`: 3.62 to 4.27). The worst view out read 6.39 ms against its 6.0 (6.26 before, the same days).
- **The cleaners' state is dimmer than after hours** (two to three times, in the bakes' means), and by day most office floors are in it.
- **Every shape of plate has tiles** (EI1c3). Left:
  - **They cost 1.1 to 1.5 ms on the city pass** and take the worst view out to 6.5 ms, over its 6.0. Much of it is the shader's own, on old floors
    too (a 12-sided tower: 4.5 to 5.9 before a new tile is drawn). To look at first: `plateFace` and `otPlanAt` run for every facade pixel.
  - Under 1% of impostor floors still draw one module a face: stretched round plates (the most), narrow arms of crosses, U plates with thick arms or bases, and
    thin plates with deep cut corners.
  - The new shapes (L, T, U, cross, courtyard, round, 3.5 m rings) can't be entered: `bsec_core` gives them no core, so their lobbies have none.
  - A compartment's side away from the street isn't snapped to the facade's bays, so black glass there can end part way along one.
  - Far proxies show no black glass for plates in two compartments.
  - **Compartments under 7 m deep keep the old pictures** (146 floors have one beside a tiled one, as the L tower at 952.4 98.3; more have only such
    ones). They stop at the wall they share with the next compartment (`partyWall`), but their furniture still differs from face to face.
    Tiles of their own, and a short bake, would mend it.
  - **The wall between two compartments has a door on one side and not the other** (the user, 2026-12-26). Each side is drawn as a stretch of the
    ring's core wall, doors and pictures with it, so the two don't agree. To settle before those floors can be walked on: no doors, or one in the same place on both sides. Waits for the roadmap's RM1, which may change those floors entirely (the user, 2026-12-27).

## Interior mapping rework (later)
The interior-mapped rooms read cartoony beside the baked office impostors (the user, 2026-12-06): flat furniture cards in
a shader box. To be revisited as one task, offices first, the houses with them.
- **Offices:** the facades' interior-mapped rooms (`makeRoom`, shaders/city/facade.glsl) where the impostors don't reach.
- **Houses' rooms behind the glass** (split out of HM6b, 2026-12-06): HM6b lights the houses' windows through their
  curtains, blinds, nets and shutters, and keeps bare panes rare with nothing in the room. Rooms you can see into want
  baking as the office impostors are (living rooms, bedrooms, kitchens, a small set by region, chosen a window), which
  needs residential furniture models first; once they exist, the bare panes' share can rise.

## Office lobbies (next)
Real lobbies stand behind office ground floors (`src/gen/interior.c`, `emit_interior` in `src/city/mesh_lobby.c`).
- **Furniture** is rough boxes but for the sofas (a model: see Street furniture below); reception,
  cafe and cubicles want real assets. Planters hold real plants now (see Lobby plants below).
- **Vertical circulation:** the gallery, feature stair and escape stairs can't be climbed (collision
  is 2D); lifts run only where a tower's floors can be visited (Explorable interiors).
- **Glazed courtyard atria** (the design's fifth atrium mode) and a mezzanine planned as its own level.
- **Automatic doors** (see the README): moving parts cast no shadow, and a moving surface may smear its shadow (both
  under Shadows above). A wing pushing the walker round its drum works (walked by the `--lift` script,
  EI9b1: about 8 s through; by the half that comes towards you, or with `--time` stopping the wings, you stick). 10 entrances in 818 have no room for doors and stay open doorways; vestibules came to 467 against 472 before
  doors (the rest stand where a lift core is right beside the entrance). Locking is in (`lobby_doors_lock`,
  `--lockdoors`), but nothing locks a door yet.
- **Light:** interiors are lit analytically by their ceiling panels; street lamps don't reach in,
  and the lobby doesn't throw its real layout's light onto the street.
- **Glass** over real interiors needs MSAA (`paneCoverage`); without it the panes vanish.
- **Look:** the lobby palette, built-in light and the outside accent lines are done (see the
  README). Still to do: the mullion lines and uplights don't light the street or the glass (only
  SSR and bloom carry them); polished floors seen through the lobby glass get only the analytic
  panel reflection (the pane covers MSAA sample 0, so SSR never sees the floor); and the vertical
  neon lines up the facade above the lobby in the reference image.

## Emblems and brands (next)
`emblemDist` in `shaders/city.frag` is a first, shader-only grammar of corporate marks (motif,
frame, a wordmark of pseudo-glyphs), drawn on one panel per lobby. A fuller version:
- **A shared grammar** (C and GLSL, or C baking a small SDF atlas) so the same brand can be
  placed on the lobby wall, the canopy fascia, the rooftop billboard and the blade signs, and
  tested for legibility and variety in a lab tool.
- **More grammar:** composition rules (stacking, radial and grid repetition, negative-space
  cuts, an interlocking monogram of two glyphs), weights and proportions, and a brand palette
  (primary, accent, material: brass, steel, acrylic, neon) chosen together.
- **Wordmarks** that read as words: a pseudo-Latin alphabet alongside the pseudo-kanji, and
  layout (tracking, a tagline, a mark beside or above the name).
- **Corporate tiers:** megacorp marks repeated across a district (towers of one company sharing
  a brand), against one-off small-firm marks.
- The wordmark reads mirrored on some panels (the panel's uv runs the way the frame's x does).

## Neon signs
Tubes now stand off a dark board (`shadeNeon`). Next: tube supports and the black-painted
jumper runs between strokes, electrode caps at stroke ends, a tube's shadow on the board from
street light, and signs built as real tube geometry up close.

## Arcologies (next)
Arcology interiors are planned and built (`src/gen/arcology.c`, `emit_arcology` in `src/city/mesh_arcology.c`).
- **Above the concourse:** sky lobbies and the floors round the canyon are planned but only seen
  as the galleries' unit fronts and the lit band outside; nothing above the ground can be reached
  (collision is 2D, lifts don't run).
- **Block interiors** are solid masses behind their stall rows, but for the noodle halls and night
  markets, which open into food halls you walk into (SF5b: `place_halls`). The halls' fans don't
  turn; their tables carry nothing (no bowls, condiments or trays); a hall dims by its bars'
  nearest hours, batten by batten, not as one.
- **Signage** reuses the street's glyph and screen shaders; the arcology's own brands, kanji-style
  vertical boards and animated holographic adverts would set it apart.
- **Crowds, steam and rain:** no people; steam is a simple veil; rain doesn't fall through the
  light crown into the canyon (the drips are only ripples in the puddles).
- **Small footprints** (50 to 60 m) often fit fewer local cores than the grammar asks for, and
  escape stairs are rarely needed; larger mega plots would exercise more of the grammar.

## Lobby plants
Lobby planters hold plants grown by `src/gen/plant.c` (LPLS-1.19; see the README).
- **Instancing.** A frontage row repeats three specimens, but each copy is still its own geometry.
  Busy chunks (one has 43 planters) fall back to low detail or an equal triangle share. Drawing
  repeated plants as instances would keep them at medium detail.
- **Planters** are plain stone boxes, always 0.55 m tall; long troughs, round pots and pot
  materials picked with the lobby's palette would vary them.
- **Elsewhere:** the roof gardens are still boxes, and parks have no trees. The same generator could
  fill them (the sky-lobby terraces' box planters were taken out 2026-12-20; `AX_PLANT` is rooftop plant, machinery).
- **Light:** plants are lit by the lobby's panels only. The coves and wall slots don't reach them,
  and they cast no shadow on the floor.
- **Motion:** no sway (spec section 12). An HVAC draught on the outer fronds and leaves would do.

## Litter
Rubbish in the streets is static geometry in a near-only layer (`src/city/litter.c`), plus fine
debris drawn by the ground shader (`debris`). See the README.
- **Wind-blown paper:** loose dry paper only flaps where it lies. A small GPU particle pool
  (a few dozen sheets and bags round the camera, simulated in a compute pass against the
  shelter map's heights) could send the odd sheet tumbling down the street under cover or on
  the driest nights. It is the one part of litter that a particle system suits.
- **Floating litter:** rubbish in standing water doesn't drift or bob with the ripples.
- **Round the bins and dumpsters** (src/city/props.c) the litter only keeps clear: no heap where a
  bin overflowed, no bin bags piled against a dumpster.
- **Light:** void decks and alleys are lit only by the ambient, so rubbish there is hard to see.

## Cars
The urban pod, one test car parked by the spawn (`src/app/vehicles.c`, `tools/car_pack.py`; README, Models). Left over:
- **No wheels:** the generated model has none (hubs, discs and calipers only), so it sits on its arches.
- **Scale:** 1.55 m tall makes it 3.57 m long; its seats and wheel look small for it.
- **Where it parks:** 5 m ahead of the spawn at the kerb, which can put it by a crossing or beside bollards; an
  open kerb-side door passes through them.
- **The canopy's edges:** a small dark tooth of the source's trim shows at each B-pillar's top.
- **Glass:** the windows reflect the sky and the lights but get no screen-space reflections, and they cast no
  shadow (the cabin is lit through them).
- **Doors** can be opened, not entered: the body is solid to the walker.

## Street furniture
Bins, bollards, post boxes, crossing signals, dumpsters and condensers (`src/city/props.c`, models
baked by `tools/model_pack.c`). See the README. Left over:
- **One model of each:** a second post box, bollard and condenser would break up the repetition; the
  bins and dumpsters share one mesh each between two liveries (the B scans baked onto the A meshes,
  so B's dented, bent-open panel is only painted on), picked by the seed, and nothing else varies (no tint).
- **Signals:** the poles are plain boxes; the walking man doesn't count down, and the crossing's
  carriageway has no vehicle signals (there are no vehicles). Crossings with a lamp post in the way on
  both sides go without.
- **Condensers** don't drip, hum or run their fans; there are no pipes or cables from them into the wall.
- **Pop-in:** the layer ends at `PROPS_DISTANCE` (220 m) without a fade; condensers high on a facade
  can be seen arriving.
- **Dumpsters** stand only against the walls of a building's own grounded sections; none in the
  industrial plants' yards or the parks, and none against a boundary wall or fence.
- **Collision** is a box round each piece (a post box's round its box, not its post).

## Street vendors
The street vendor roadmap is complete (`~/.claude/plans/street-vendors.md`: SV0-SV3, the noodle bar slice NB0-NB8,
street food SF1-SF6, 2026-11-15): twelve trades on four forms on the kit, in the streets, built into buildings and in
the arcologies' units and halls, open by the clock. The doc's old archetypes, the MAT_VENDOR shells and the painted
rooms were retired in SF6. Other shop types (the doc's non-food trades) wait for a roadmap of their own. Left over:
- [ ] **Review the vendors' frame cost (later; the user, 2026-11-15: accepted for now).** Every worst view is over
  the ~1 ms a street NB8 set: the vaulted lane +4.2 ms (+4.1 at its arcade counters), the row of shop bays +3.5, the
  slice from 3 m +2.4, a shop bay, a corner unit and the noodle hall's mouth +1.6-1.7 (README, the noodle bar
  section; `build/perf_sf6/`). Mostly the city pass shading the bodies' pixels under the bars' lights, then shadow
  rays and filter. Levers: the city pass's late-Z (below), fewer casting lights a bar, bodies at LOD1 sooner.
- **`--kit all`** gives every vendor a bar's line whatever its trade or size (the cost spike), without the
  line's merged parts (the range's carcass, the bain-marie, the gas and cables are the bar's body).
- **The bar's bake (NB8 measured):** a bar's vendor layer takes ~190 ms on a worker, 93% of it the body's
  occlusion bake (`pm_bake_with`: 8 rays a vertex, scalar BVH, single-threaded); a chunk of 4-6 bars 0.6-1.5 s,
  every time it is built; the far shell stands in meanwhile. The target sheet's +3 ms a chunk is ~300 times
  exceeded. Options: bake fewer points (welded positions, a coarser proxy), a cache of baked bodies by site, or
  the GPU (ray queries). `--vendor-debug` (F7) shows the wait (far shells magenta) and logs each build. The user
  looked (2026-11-12): the pop-in shows only at fly speed, a debug feature, so it stays as it is. Revisit if
  street food's density makes it show at walking or sprinting pace.
- **The bar's frame cost (NB8):** night in rain, the vendor layer on against off: the slice +1.34 ms from 3 m,
  +0.58 from 8 m; a row of 7 bars +0.98 to 1.13. The user took ~1 ms for a street of bars as the budget (the
  target's +0.3 retired). The city pass and shadow filter lead (a bar's eight casting lights), the kit pass
  +0.2-0.3. The kit's level rule (0.15 triangles a pixel) draws small round
  modules at their far level from a metre, so each module's L1/L2 must stay presentable (NB5 regraded the
  bowl stack and jars).
- **Steam judders** where it escapes under the hood's lip (the user, NB8): the puffs' motion along the knots
  steps there. A mop-up.
- **Bar bodies vary only in paint, hood and icons** (seen down a row with `--bars all`); the user deferred the
  call until the bars are built into buildings (SF3), which varied the forms and sites but not one bar's body. Open.
- **The far shell swaps** for the near body the frame the vendor layer is resident (no cross-fade).
- **The grammar's parts** mirror each plan for the rules only; `vendor_lab`'s contact sheets show those boxes,
  not the bar (`pmodel_lab --only body` draws the bar). The grammar's dressing (palette, motif, signature, stock)
  now only feeds the fingerprints; the bars' look comes from their plans. Folding the fingerprints into the plan
  would let the dressing stage go.
- **Cost down the lane:** +0.20 to 0.38 ms with all 32 vendors given stand-in lines (`--kit all`, NB8); lane
  sites are too small for a bar, so SF1's trades will set the real number.
- **The city pass may shade what is hidden:** `city.frag` writes `gl_SampleMask` (and some materials discard),
  which can make the driver test depth after shading. The kit's pass, built with `early_fragment_tests`, fell
  from 0.54 to 0.33 ms at the lane. The city's opaque materials are all in the depth prepass when shadows are
  on, so a variant of the city's pipeline for them (or depth-equal testing) might save much of the 3 ms city
  pass. Not tried.
- **Popping:** levels switch and modules shrink away with no dithered cross-fade.
- **Rivets** draw only within 6 m (rows within 8 m): beyond, a riveted panel shows none. NB3 left it so: the
  materials have no rivets of their own. NB4 left it: at 8-30 m the ribs, laps and frames carry the
  panelling; painted rivet rows there are still possible.
- **Kit materials (NB3), left:** `KIT_FLAG_HEAT` is the stand-in kit's range rectangle (NB5's line should say where its
  heat is); dial faces, labels and the chalk board are flat colour (NB5); metre UVs on lathes still swirl on
  domed lids (no triplanar: the kit's cost is its pixels); rust runs are noise, not sourced from the
  rivets and seams (NB4 has their positions).
- **The bar's lights (NB6)** are in their own chunk's light table only: where a bar stands within a few metres
  of a chunk's edge, the ground across it is unlit by the bar (lamps and shopfronts are listed in every chunk
  they reach; vendors are generated only for their own chunk's mesh). Their strengths are set by eye
  (`vendorPower`); tubes and neon don't bloom in glass (`paneSheen` skips type 3 lights).
- **/fp:fast:** the game builds the kit with fast floating point, so its meshes differ in the last bits from
  `pmodel_lab`'s.

Left over from the first vendors (SV0-SV3):
- **People:** none anywhere, no cooks behind the counters and no patrons on the stools, until people are a project
  of their own (the user's call).
- **Small sites** (a kiosk on a narrow kerb) can run out of places for a signature piece no neighbour has; such a
  vendor goes without one rather than repeating a neighbour's (logged).
- **Forced changes:** in rows of identical sites with one trade, about one vendor in twenty needs its dressing forced
  (palette, then feature wall, motif, finish, a sideline stock) to stay distinct; the city's mixed rows will need
  it far less.

- [ ] Check in game that a shut bar's shutters show from beyond ~30 m (the far shell's curtains,
      nb_shell_shutters, 03ae9df): no capture found a clear sightline.
- [ ] Optional: skip drawing the near body behind a shut shutter (the kitchen it hides; a saving only within 28 m).

## Industrial plants and substations
Section 11 of `docs/procedural-building-generation.md` (`src/gen/building_industry.c`,
`src/city/mesh_industry.c`, `building_lab industry`). Left over:
- **Small industrial plots** (under about 24 by 21 m) still take a shed, a plant's works on its
  own, rather than a plant: about half the industrial plots. Merging neighbouring lots into
  one yard would give more of them plants.
- **Railings** on decks and tank roofs are still the procedural chain-link veil, not the
  plot's fence texture.
- **The gate is always shut,** so a yard can't be walked into.
- **Smoke and steam** (`shaders/smoke.frag`; see the README) are ray-marched plumes on night
  refineries' stacks and some gas plants'. Left over:
  - **Lit by the flares and a flat city glow,** not the plant's own lamps (the light table).
  - **Grain:** one jittered march a frame with no temporal accumulation, so the edges sparkle.
  - **Cost:** about 1.2 ms more with one plume filling much of the screen. A half-resolution
    march with a depth-aware upsample (as the clouds') would cap it, as for the fire.
  - **In front of the clouds,** as the fire is; a plume never reaches the deck or mixes into it.
  - **Bent by the wind at the stack only:** the gust history is sampled at the mouth, not along
    the path the gas has taken, and a strong gust shears the top of a tall plume into a sheet.
  - **Not reflected** in the wet streets, as the fire isn't, and casts no shadow.
  - **Manhole steam** comes only from covers out in a road's carriageway (not in junctions),
    found by repeating the ground shader's hash; the covers themselves look no different, and
    nothing makes the steam heavier in the rain or the cold.
- **Fire** (`shaders/flame.frag`, `flameGout` in `shaders/common.glsl`; see the README) is a
  ray-marched volume on each flare, in gouts or steady. Left over:
  - **Only flares burn.** Venting fire on the night and gothic refineries' stack tops and
    relief vents (a flame with a `push_flame` of its own), now and then a flare-up, and heat
    shimmer above them.
  - **No wind:** the column rises straight; the weather's gusts could bend it and the
    fireball as it burns away.
  - **No smoke** after a gout burns away, and nothing dark in the fire: it is all emission.
  - **Not reflected:** the wet streets' screen-space reflections are taken before the flame
    pass, so the fire is missing from them (its light on the ground is there).
  - **In front of the clouds:** the pass comes after the cloud and mist composite, so a
    colossal flare inside the cloud deck isn't veiled by it.
  - **Cost** grows with the screen the fire covers (0.07-0.25 ms for a flare or two in
    view); with the camera right inside a gout it could reach a few milliseconds. A
    half-resolution march with a depth-aware upsample (as the clouds') would cap it.
  - **The timing's period** comes from a hash of the flare; the gouts of neighbouring
    flares don't answer each other.
- **The gothic refinery's green-lit windows** are only in its saw-tooth glazing; its buildings'
  facades use the ordinary window shading (palette and window type only).
- **Pipes** don't avoid ladders and stairs, and their posts may stand in a door's apron or the
  gate's lane (only legs are checked there).
- **Distant proxies** draw a flare's lattice and a rack as solid boxes.
- **Roads** past industrial land take the road's squalor, not the zone's; only the sidewalks
  and yards are dirtier.
- **The colossal tier** is kept out of the industrial belt round the city's edge (where the
  skyline steps down, `check_skyline` in `tests/city_test.c`), so it appears only on
  industrial blocks inside the city.

## Corner rooms and corner shops (parked)
Interior mapping for rooms and shops that wrap a building corner is still not right.

- **Status:** corner rooms share one identity (light, blinds, furniture) across both faces,
  and 90° corners get a dedicated trace (`cornerInterior` in `shaders/city.frag`). That trace
  makes the room one box from both faces, with the neighbouring window cut into its side wall.
  Ground-floor corner shops use the same trace.
- **Known problems:**
  - At least one instance where the far window renders as the room's back wall instead of
    glass. The cause may be the depth/aperture mapping between the two faces, or a corner
    whose neighbour widths differ from what the shader assumes.
  - The view through is synthesised (`throughView`), so it never matches the real street
    behind the building.
  - Ground floors probably need a different approach altogether. Options: a real modelled
    corner shop (geometry and glass), or limiting see-through to upper floors and treating
    corner shops as solid-backed displays.
- **Repro:** walk the sidewalk along a corner shop near the spawn and look obliquely through it.
  `findcorner` (a scratch tool, not in the repo) printed street-level cameras with `--cam`.

## Wet streets
**Done:** the wet coat. `WETNESS` in `shaders/city.frag` (the weather's street wetness) controls it. Every authored
surface (road, paving, kerb) carries a film of rain: darker and glossy. Water stands only
where it collects:
- **Gutters, the kerb joint and slab joints.**
- **Faint wheel-path ruts**, in patches.
- **Isolated shallow hollows** (`hollow()`): sparse soft ellipses, 0.4-1.4 m across, whose
  edges the surface relief breaks up. Puddle shapes deliberately don't follow the
  texture's relief directly; at street scale that read as an undulating surface.
- **Standing water** is a smooth film (roughness 0.03, flat normal, F0 0.02).

The sky reflection (`envReflection`) now includes the lit cloud deck.

**Done:** reflections of the city and streaked lights.
- **Screen-space reflections** (`ssr.comp`, `ssr_apply.frag`) mirror lamp heads, neon,
  shopfronts and windows in the wet surfaces, falling back to `envReflection` off-screen.
- **Streaks:** the hits are averaged vertically over a length that grows with roughness,
  and the wet GGX lamp lobe is anisotropic, stretched along the view direction.
- **Anti-aliasing:** specular AA keeps the normal-mapped film from sparkling.

**Next:**
- **SSR limits.** Reflections of anything off-screen fall back to the sky, so they vanish
  at the screen edges as you turn. Glass reflects too, but only what's on screen. Head-on
  glass falls back to a blurred pane sheen (`paneSheen`) rather than a true reflection.
- **Rain on glass** (optional): rivulets and beads running down windows and shopfronts.
  A temporal pass would let the trace run at half resolution and stay smooth in motion.
**Done:** rain.
- **Weather** (`weather_update` in `src/app/weather.c`): rain intensity drifts between drizzle and
  downpour over minutes without stopping. Street wetness follows it, quickly up and slowly
  down, so puddles grow and shrink. `--rain X` pins the intensity: 0 dry, 0.1 drizzle, 1 downpour.
- **Ripples** (`ripples()`): rings from drops landing at random, strong in standing water
  and faint on the film, at a rate set by the rain. They also distort the reflections.
- **Rain mist** (`mistLight` in `clouds.comp`): lamps, shopfronts and signs light the
  rain-filled air (halos, cones under the lamps, coloured haze before the neon), and rain
  thickens the haze.
- **Falling rain** (`composite.frag`): tapered, glinting, defocused-when-near streaks on
  five layers around the camera, occluded by scene depth and lit by the mist, so rain shows
  where light falls through it.

- **Shelter map** (`record_shelter` in `renderer.c`, `shelter.vert`): each frame a 1024²
  top-down depth render of the city 160 m around the camera keeps the highest surface over
  each spot. No rain falls under canopies, arcades and overhangs, and their puddles don't
  ripple. The ground there stays wet, since water runs in.

**Next (rain):**
- **Splashes** where drops hit the ground, and drips running down glass and facades.
- **Mist shadows.** The mist has no shadowing, so a lamp just round a corner glows faintly
  through the building. The acceleration structures the surfaces' shadows use (see Shadows) are
  what it needs: a ray per air light from each march step, or from a few points along the view ray.
- **Lens drops** (optional, cinematic): the occasional drop on the lens, refracting the
  scene.
- **Keep:** procedural materials on their current Blinn-Phong model until each is moved over.

## Corrugated relief
**Done:** parallax occlusion mapping and self-shadowing on the corrugated sheets (`pbrGrainRelief`,
`reliefShadow` in `shaders/pbr.glsl`; see the README). The relief depth is `params` z in
`assets/materials/facade_metal.json` (6 cm) and `shutter.json` (3 cm).

**Next:**
- **Moonlight on the city.** The moon lights no city surface, so the relief has nothing of it to
  shadow. Where the cities' cloud thins, a direct moon term would give the ribs moon shadows too.
- **Lamps on walls are faint.** A wall's light is mostly the overcast fill and bounce, which have no
  direction, so the lamps' rib and slat shadows change little at night.

## Residential buildings

The roadmap is HM0-HM12 in `~/.claude/plans/residential-buildings.md`, the target `docs/residential-target.md`.

- **Done: HM0-HM12** (HM12 docs 2026-12-23: README's houses and blocks, the target's departures). History: **HM5b2** (the other regions' grammar: placing HM5b1's three kits by style, finishes from asset files, pointed
  openings), split in four (the plan's section "HM5b2"): **HM5b2a** East and South-East Asia (signed off and pushed, 9786f38,
  2026-11-24), **HM5b2b** South Asia, the Middle East and Africa with pointed openings and the bungalow's Art Deco
  variant (signed off and pushed 2026-11-29, 9c85c15), **HM5b2c** Southern Europe and Latin America with the
  colonial's second storey (signed off and pushed 2026-11-29, 6ac006f). **HM5d** re-scoped 2026-11-29 (the brownstone to HM5n, the
  Glasgow tenement in): **HM5d1** inter-war gabled bays, leaded lights, the Georgian balustrade (signed off and pushed
  2026-11-29, d54e017); **HM5d2** the Glasgow tenement, a new style, with the steps to the railings and the dormers' cheeks fix (signed off and pushed 2026-11-29, 42162c0). **HM5n1** North America's kit, 23 modules and two assemblies (signed off and pushed 2026-11-30, d3666d7). **HM5n2** split in three (2026-11-30): **HM5n2a** the craftsman and the mid-century, rubble and cedar finishes, duplexes (signed off and pushed 2026-11-30, e341ed9); **HM5n2b** split in two: **HM5n2b1** the builder's colonial (front gable as a pediment, portico, sidelights, dentil cornice, dormers, garage wings; wider lots) and the user's garage doors for every style (signed off and pushed 2026-11-30, ef86f4d); **HM5n2b2** the Spanish (bell gables, arcades projecting and carved as loggias, bell and round towers, azulejo, round-headed windows; signed off and pushed 2026-11-30, 3326847); **HM5n2c** the triple-decker (porch stack, full bay, pediment or bracketed cornice) and the brownstone (stone cornices, hoods, arched doors), with the user's snags on craftsman porches and first steps (every style), signed off and pushed 2026-12-01 (d047e7b): HM5n2 done. **HM5n3** split in two (2026-12-01): **HM5n3a** North America's retrofit kit, the Spanish balcony, boundaries (rubble retaining walls, slotted stucco walls and the arched gateway, breeze screens, planters) and raised beds, with the garage doors' panel art fitted to a whole door (signed off and pushed 2026-12-01, 7bd26cf); **HM5n3b** split in two (2026-12-01): **HM5n3b1** the five's insertion tables on, every kind HM5c2's machinery builds, arched frames round the door, portals over the colonial's portico and round the triple-decker's porch stack, one-storey houses' boxes and drums on the ground (signed off and pushed 2026-12-01, 448452f); **HM5n3b2** box dormers through a front gable's side slope (the craftsman's), solid towers (the colonial's breeze-block screen and rubble-with-a-glass-room towers, the triple-decker's screen tower) rising past a pitched roof to a deck for the tank, the triple-decker's concrete porch stack about one in five (signed off and pushed 2026-12-06, 9eeb63d; the draw raised to about one detached house in five at the board, the reworks to HM10). **HM6** split in four (2026-12-06): **HM6a** the houses' lamps (lanterns, bulkheads, downlights, strips as light records, a lamp by every door) and the houses in the ray-traced lit set (signed off and pushed 2026-12-06, ce48eae); **HM6b** the windows at night (the sheets' evening share falling to a tenth by 03:00; curtains, nets, blinds, shutters, shoji by region lit from a room behind, no furniture; shops' hours by unit and their light on the five-foot ways; signed off and pushed 2026-12-07, d88a270); **HM6c** split in two (2026-12-07): **HM6c1** the houses' own (condensers by region on brackets and pads with their lines, dishes aimed at one satellite a city, real house numbers in six regional plates, shutters on the hot regions' garages and lock-ups; signed off and pushed 2026-12-07, 8144312); then **HM6c2** the street's (bins by region, poles and overhead lines with drops to the houses, Britain's eaves lines; signed off and pushed 2026-12-07, e921909). **HM6d** split in two (2026-12-07): **HM6d1** the walls' and the paint's wear by upkeep (grime, fading, flaking, streaks under the sills as faces of their own) and graffiti placed whole on street walls (signed off and pushed 2026-12-07, 399e48c); then **HM6d2** the roofs and replacements (patches of newer tiles on the coverings' own joints, slipped tiles, tarps weighted by region, sheet roofs rusting through by upkeep, flat roofs patched and ponding, windows replaced one at a time, condenser drips; signed off and pushed 2026-12-07, 28cd045): HM6 done. **HM7a** yards, paths and drives (signed off and pushed 2026-12-08, eeeb6e6). **HM7b** split in three at its board (2026-12-08: HM7b1 bounds and gates, HM7b2 sheds and clutter, HM7b3 lock-ups in the backland); **HM7b1** split in three (2026-12-08, the user: back lanes by region): **HM7b1a** back lanes (Britain's setts lanes behind the pre-war terraces with gated entries on a third, North America's alleys, South-East Asia's shophouse lanes with their drains, a third of blocks elsewhere; signed off and pushed 2026-12-08, e23392b). **HM7b1b** boundaries round the backs onto the lanes, the steel plate spikes (steel with rust spots at one pitch, framed and grooved faces), the compounds' sides and backs, China's piers on a plinth, shut rear gates (signed off and pushed 2026-12-08, 67e95b6). **HM7b1c** gates that open with E (front gates, rear doors, passage gates, the lanes' entries; China's and Korea's plank leaves and the lanes' leaves made kit; signed off and pushed 2026-12-09, 0bcf966): HM7b1 done. **HM7b2** sheds, stores and the yards' things (apex, gambrel and steel sheds, brick, block and rendered stores, tin and polycarbonate lean-tos, lines, rotary dryers, gas bottles, drums, jerrycans, water butts and tanks by region; doors shut and padlocked, lines bare, no bicycles; signed off and pushed 2026-12-10, 219e559). **HM7b3** lock-ups on the leftover ground (rows of garages on the corners and wedges the plots leave, courts to the street or the lane, each bay at its court's lowest point and the row stepping on a slope, crossovers cut round the crossings; signed off and pushed 2026-12-10, f47681c): HM7 done. Reordered and renumbered by the user (2026-12-10; before: HM9, HM10, HM12, HM8, HM11): **HM8** flats, **HM9** brutalist blocks, **HM10** cleanup, then **HM11** the suburb gate (once all that adds to the suburbs is in), **HM12** docs last. **HM8** split in two (2026-12-13): **HM8a** blocks of flats on the estates and the suburbs' streets (one shell style blended from the estate sheet and the 27 picks, six access kinds, shops under and void decks, the stair panes' traced stairwell after the user's concept, frosted, grey with black rails; S1's towers closed and glazed; no glass pyramids on blocks; the suburbs' street sides of blocks cut to a third at the game test; signed off and pushed 2026-12-13, c450638). **HM8b** split in three (2026-12-13): **HM8b1** balconies as built (S1's insets with black bars, S2's solid precast fronts with planted troughs, C6's strips, C8's round the corner, C10's loggias with the wall as their front; one kind a block by its seed, three blocks in four, behind galleries and decks on the back only; French windows behind; ironwork on apartment blocks only; signed off and pushed 2026-12-13, 45bbd8b). **HM8b2** the regions' kits (ten kits by region on the one blended block: balconies glazed, boxed, caged, grilled or under awnings by their owners, window cages, grilles, bars and units, condensers in rows or East Asia's clusters, tanks, water towers, the solar canopy, aerials and dishes on the roofs, Central Europe's gas main, risers and cables, poles and lines bare, a neon board over every lit shop; signed off and pushed 2026-12-14, 6c2e5a8). **HM8b3** lived-in at scale (bulkheads along galleries and decks, the void decks' columns lit, soffit lamps over a third of balconies with their flats, streaks from the sills and parapets, tags round the ground storey, letter-box banks beside the lobbies' doors (48 flats at most outside, kept at the board), bin stores by region; at the board the outside stairs' first flights run on down to the ground and B3's balustrade rebuilt upright on the pitch round every open edge; signed off and pushed 2026-12-14, ead33d9): HM8b done. **HM8c** the blocks' ground (parking courts between the rows with aisles, bays, islands, lamps and footways, a quarter with lock-ups; gap courts and paths; green courts' spines and worn lines; aprons and bollards at the lobbies, the lobby path in the stair bay; Sub-Saharan Africa's wall and railing round the estate; East Asia's cables across the gaps; signed off and pushed 2026-12-14, 09b027a; at the sign-off the blocks' condensers became the street's aircon.glb and North America's window units condensers under the sill): HM8 done. **HM9** brutalist blocks, re-scoped 2026-12-14 as variants of HM8's block: **HM9a** split in three at its picks (2026-12-14): **HM9a1** the massing and siting (deck slabs, slabs on pilotis, terraced sections and point blocks with S6's shaft, stepped wings, the podium, the crown, up to 20 storeys; `fill_estate`'s slabs become these blocks, 13.9's mix on every estate; points weighted to about a quarter of rows at the board; signed off and pushed 2026-12-15, a63f00e; before it the snag 24933e4: the blocks' condensers instanced and the homes layer in parts); **HM9a2** faceted plans split in two by form (2026-12-15): **HM9a2a** mitred facets through every layer and the horseshoe (A27: seven facets round a paved court, its galleries and lobbies facing the court, flats and loggias out, service towers on alternate facets, one brutalist estate in twenty), with the podium round the slab's ends (signed off as built and pushed 2026-12-15, 94ab303); **HM9a2b** the ring (A13): four deck-access sides round a court butted on knuckle towers at its angles, two-storey gates through the long sides; at the board service shafts up the outer faces at the cores, a car park in the court with grass round it and a road in through the street gate (rings on an estate's first row only), one height and the gates as built (signed off and pushed 2026-12-15, 8a8de9b); **HM9a3** the concrete and the kit as one milestone (F12's cast concrete with formwork and tie holes, F13's bush-hammered on the piers, columns, podiums and towers, F1's enamelled spandrels on one estate in six, flared pier heads, heavy deck fronts, deep back fins, S6's pierced screen lit at night, G1's owners' rooms on steel frames in five kits, G3's painted slogans under a bulkhead, F3's planted deck fronts; signed off and pushed 2026-12-20, bf3979d); **HM9b** split in two (2026-12-20; the user: a new form, 18-26 storeys, Trellick and Genex, about one estate in ten): **HM9b1** Trellick's slab (internal corridors every third storey, loggias on both faces, the detached service tower with staggered slits, the main entrance at its foot and aerials on its roof, closed bridges at every corridor storey, the boiler house's glazed crown; signed off as built and pushed 2026-12-20); **HM9b2** Genex's tower on half the service slabs by seed (D6: a round shaft banded by its lifts, porthole columns front, back and outer, the bridges run into it, a glazed drum lit at night with the shaft's stub and aerials over it, a porch at the foot; signed off as built 2026-12-20): HM9 done. Next **HM10** cleanup (high). **HM5b2d** the wall
  finishes signed off and pushed 2026-11-24 (465ceb7); the user's tiles pushed 2026-11-25 (21d14b3, tools/tile_pack.py). HM5b1 is done: HM5b1a (East and South-East Asia) pushed 2026-11-24 (0f306ff), HM5b1b (South Asia, the
  Middle East, Africa) (e78a847), HM5b1c (Southern Europe, Latin America) (7b1d519). HM5c2 is done:
  HM5c2a (6e73b64), HM5c2b (8bfedeb) pushed 2026-11-23, HM5c2c1 (stairs, stair towers) 2026-11-23, HM5c2c2 (unfinished
  storeys, stubs, roof rooms) 2026-11-24. Then HM5n (North America with the brownstone), HM6 (the rest of the lived-in layer and the lights). Every step checked against its sheets' panels.
- **HM5n2a's leftovers** (`docs/residential-target.md` "The craftsman and the mid-century (HM5n2a)"):
  - Panel 1's mid-century is a low gabled living-room wing between flat-roofed wings; the game's is one low front gable
    over the whole house (or flat, or hipped), the wings not built.
  - A craftsman's cedar is the whole wall's: no shingled gables over sided storeys (one lower zone a unit, the rubble's).
  - A craftsman duplex is side-gabled with dormers: no front gable over each half (HM5n2b's cross gable could give one).
  - The breeze-block screen stands on the ground without its plinth; a carport has no far shell.
  - A side dormer is offered only where the roof is tall enough; narrow bungalows have none.
- **HM5n3a's leftovers** (`docs/residential-target.md` "North America's retrofits, balconies and boundaries (HM5n3a)"):
  - The mid-century's door lights land on 0.23 of houses (its recessed door beside the window wall): soffit downlights would suit it.
  - Walls stop at the house's front line, as every style's do: HM7b carries them on round the sides and back in the front's material.
  - The semi near budget is 770 (735): North America's pairs' walls, returns, path piers, beds and slots (780 since HM5n3b1).
  - Beds are bare soil (the user's call): their planting comes with the greenery.
- **HM5n3b2's leftovers** (`docs/residential-target.md` "North America's dormers through a side slope, solid towers and the
  concrete stack (HM5n3b2)"):
  - The Spanish's gables (20-26 degrees) are too low for a dormer through a side slope: its roof rooms are on its flat roofs and hips.
  - A tower over the colonial's cross gable stands clear in front of it (no head back over the roof); beside it, in the strips the
    gable leaves at the main's ends, towers are 1.7-2.0 m wide.
  - The rubble tower's glass room runs from the wall plate to the deck over the ridge (3-4 m of glass): one room, no floor in it.
  - The detached far budget is 64 (63): the towers rise past the roofs and are seen far, on about one detached house in five
    (the user, 2026-12-06: the draw's weights raised: craftsman roof rooms 0.5, colonial towers 1.5, triple-decker towers 1.0).
  - **Offices' glass pyramid** (the user, 2026-12-13, at the HM8a board): taken off slab and point blocks and estates (building.c
    `choose_roofs`); to be reworked for the offices that keep it.
  - **HM10b** (the user, 2026-12-20, after HM10's board did not reach the sheets): HM10 (committed as built) made the
    generic retrofits wider and better finished, but the panels rebuild the house round one signature piece. HM10b: one design
    per panel (triple-decker, colonial, craftsman, panels 2-6), each free to change its host, verified from its panel's own
    viewpoint; the pipework retrofit (bundles down the walls) on every North American style. The plan's section "HM10b".
    HM10b0 (the contract and harness) signed off 2026-12-21: the lists in docs/residential-panels-na.md;
    HM10b1 (pipework) signed off 2026-12-21: runs stay where the walls allow (mostly side walls), each later design places
    its panel's run at its own corner; HM10b2a (the triple-decker's panels 2 and 3) signed off 2026-12-21: the
    bay's red brick spandrels dropped at the board, every canted bay's third face glazed; HM10b2b (panels 4, 5 and 6)
    signed off 2026-12-21 with the board's calls as built: the house as built always gabled, TD6's door in its tower and its buttress to the slab (the user's
    answers); the buttresses plumb piers raked towards the pavement alone, and TD4's breeze in cutouts through its inner
    buttress against the bay, the ground's an open gap with a black iron rail (the user's corrections in the lab); HM10b3a
    (the colonial's panels 2 and 3) built 2026-12-22: design 2 after its board's round 2, design 3 rebuilt to the lab's
    mock-up from the user's views on its own wider lot (17.5-20 m), signed off 2026-12-22 after round 5 (every garage's
    double door from 5.4 m and its door down to the drive) with its units' kit budget 230 + 40 as built; HM10b3b (panels
    4-6) mocked up in the lab and signed off 2026-12-22, then split by design: HM10b3b1 (design 4, the sunroom) signed
    off 2026-12-22 as built, on design 3's wider lot with its garage forced to the far side, its corner pier nearer the panel than the
    mock-up's clad bays, the detached near budget 1,090 -> 1,100; HM10b3b2 (design 5, the arch) signed off 2026-12-22 as
    built to the mock-up, the garage converted to its wing, on the wider lot and the mock-up's 12 x 9 proportion (the main as deep as the
    frame's cross roof needs), the detached budgets 1,100 -> 1,110 near and 64 -> 66 far; at the board the frame's
    brutalist cast concrete became dressed stone (house_ashlar, Bricks107A, the user's pick after a limestone try) and
    the wing smooth cast stone (board DHi8sJJmMzqjvBxFj69zdF); HM10b3b3 (design 6, the pylons and service tower) signed
    off 2026-12-22 with every call as built (the colonial 0.43 retrofitted, the tower 0.31 m past the end wall, precast,
    the garage always built, three real lamps), after two rounds at its board (V7bXdXt5CEiF2AB8Cvsr9U): round 2 the
    lean-to the front's whole length with the door under it and the steps up in front of the tower (no gable over the
    door); round 3 the main side-gabled and the tower in three (the front part's top climbing the roof to a slim shaft
    at the ridge, a secondary tower behind it at the dormers' height); all five colonial designs built; next HM10b4a
    (the craftsman's panels 2 and 6): mocked up in the lab (board 2JTLhkRbJypXNUEsm3cTjx, every question as mocked
    2026-12-23; the deck reached by a sliding glass hatch on 2, a stair-head door on 6; the awning solar panels, the deck
    timber), split by design: HM10b4a1 (design 2, the added storey) built 2026-12-23 to the mock-up, signed off as built (board
    RigpKFc8X3ETyfrFC7WjwH):
    the gable narrowed to 0.64 W, the rest a precast two-storey block, the box 0.43 W out over the veranda's roof, the
    deck on the gable's ridge with its hatch, rail and solar awning, tanks, aerial and the big pipe to a meter; calls made
    in the build: a two-storey plot's house built as the storey and a half for it, no garage, the least side clearance,
    one precast colour a house; the detached far shells at their budget (66.0 of 66), so b4a2 raises it or trims;
    HM10b4a2 (design 6, the cantilever and the service column) built 2026-12-23 to the mock-up, signed off as
    built (board V335jgqq1JMrg7LTc6PLQu): two full storeys, the upper in brick under a precast eave slab on knee braces, the box 0.46
    W out over the veranda with its glazed corner, a timber deck under the solar awning, the stair head with its door
    and tanks, the vessel and three pipes down the end wall, the two-storey garage annexe with its balcony; calls: the far
    shell trimmed and the detached far budget 66 -> 67, the lean-to at 15 degrees, kit 230 + 90; HM10b4b (panels 3-5,
    no split, the user's) mocked up over boards S5r6XV24WqT2kcoA9nabXq and DEQuaEc6ERQ94JjyBEapA6 (every default accepted
    2026-12-23: design 4's room lowered, its side gable raised to meet the room's roof, brackets a pane's size; design 5's
    bay meeting the end wall as it curves back, its stand-ins casements) and built 2026-12-23 to the mock-ups: 3 the
    precast block, loggia, raked wall and section on its strut; 4 the glazed gable, the attic room, the wall dormer, the
    beam and canopy with its solar rack, the louvre room; 5 the hipped house over its veranda, the half-round bay under a
    coned corner, the breeze blocks, the shed dormer's ribbon, the plant base's tanks and pipes, the side gate; signed off
    2026-12-23 with every call as built (board AVudeu6NqpMczb29vPUm4G): the detached far budget 67 -> 68, design 5's dormer
    a ribbon (one opening) not five sashes, its side gate drawn in where the wall left would share a pier. HM10b is done.
  - **HM11** the suburb gate (signed off 2026-12-23, board 4jgFXXVdZvFaDwrkD4HwuF): `city_test --home gate` and
    `tools/suburb_gate.py`; exact generation fixes (a homes layer 29 -> 17 ms mean), the proxies' pool 24,576 pages; the
    houses and the inner pockets signed off as they are. **HM12** docs and profiling done 2026-12-23: the roadmap is complete.
  - **HM11's leftovers, for the user's optimisation pass later** (no split now, the user 2026-12-23): the frame at the
    densest street +1.64 ms against +0.5 (the kit about 1.4: its pass 0.45, its triangles in the prepass and shadow rays;
    out of the TLAS only 0.3 saved) and from the air +1.7 to +3.1 against +1.0 (the far shells' geometry: `--homes far`
    1.0 under near, flat shading 0.4-0.8 only; the estates count too). The chunk pool 4,293 of 4,300 pages at the inner
    pockets' air views at night (the houses ~660 pages of it): raise it (~600 MB) or let the homes layers make room. The
    houses' prisms hold the proxies' first fill 3-5 s (a row's graph built for its prism). The slowest chunks are the
    towers' base layers (p99 99 ms, the most 332), not the houses. Numbers in build/home/hm11/gate.md and hm11diag.
  - **A rafter tail on a gable's corner** (found at HM10b4b's z-fight scan, 2026-12-23; every house's): the tails are spaced
    evenly from the verge's end along an eave, and now and then one lands with its side in the gable wall's plane at the
    corner, its 5 cm in the wall z-fighting the face (`city_test --zfight 8196 7528 26 inst --design craftsman 4`, at 8218.9
    7524.1). Keep the tails a step clear of the walls' corners (`hk_rafter_tails`' run, home_character.c's eaves).
- **Revisit the sky-visibility denoising** (after HM8a's game test, 2026-12-13): the traced sky's dither hatch under
  galleries, eaves and porches is now averaged out over each pixel's 3x3 on its surface (lighting.glsl `shadowsBegin`),
  which took the high-pass noise on a shaded wall from 11.2% to 7.7%. Some grain is left. More taps and a slower blend in
  shadow_denoise.comp `skyFilter` (12 taps, alpha 0.06) only reached 8.3% for +0.37 ms. Options: more bits for sky/AO in
  vis.w, blue-noise or per-frame rotated rays, history validated by normal as well as depth, or a proper SVGF-style
  variance-guided filter.
- **Blocks on slopes** (HM8a's game test, 2026-12-13): a block stands level at its highest ground; its lobby doors and shops
  under now have steps down to the ground before them (`lobby_steps`; the shops' at HM8c), but the exposed plinth is the
  wall's finish carried down.
- **Forced brutalist suburbs build nothing** (found at HM9a2a, 2026-12-15; predates it): `city_test --home blocks brutalist`
  fails about 480 suburb rows ("a suburb brutalist row ... built nothing"), with or without `--horseshoe`. Forced onto the
  suburbs' shallow street strips, repair lowers a brutalist block to 4 storeys and the 5-storey wing rule then rejects it.
  Unforced the suburbs' few brutalist lines are fine (0 failures). The harness's forcing, or the strip's minimum, wants a look.
- **Suburb blocks in Sub-Saharan Africa** (HM8c): the estates' wall and railing (A35, estate.c `city_estate_walls`) runs round
  the estates only; a suburb's block of the SSA kit should take HM7b1b's walled boundary round its plot the same way.
- **Stairwells as depth impostors** (the user, 2026-12-13, at HM8a's sign-off): the traced stairwell shader (house.glsl
  `houseStairwell`, frosted by a cone of rays) may be replaced by baked layered-depth impostors, as the offices' interiors
  (docs/interior-impostors.md), above all for the stair towers glazed on more than one side (S1's towers on two sides and
  their front, the houses' glass towers on three), so one stair is seen through every face.
- **HM5n3b1's leftovers** (`docs/residential-target.md` "North America's insertions (HM5n3b1)"):
  - The colonial's rows (half its units in a city) take no tower, arch or centred frame: their narrow fronts hold none beside the
    path, pad and steps.
  - A one-storey craftsman's veranda leaves it few insertions on its front (rounds found 0.54): its retrofits are up in the roof.
  - The semi near budget is 780 (770) and the detached far 63 (62.5): the five retrofitted as every other sheet's.
  - The window rhythm that insertions keep clear of (`home_front_windows`) is the regular one but for the Spanish round window: the
    mid-century's window wall and other special fronts are the shell's alone (a grounded insertion moves the window wall).
- **HM5n2c's leftovers** (`docs/residential-target.md` "The triple-decker and the brownstone (HM5n2c)"):
  - On the shallowest strips a block leaves (about one triple-decker in six in the lab) no deck and stair fit: a canopy stands.
  - A triple-decker street costs +0.24-0.32 ms at 3-10 m (the kit pass +0.2: the stack's columns, balustrades, stair balusters).
  - The stack's porches have no ceiling lights (the sheet's); its timber decks' fronts are bare boards (the sheet's lattice).
  - The detached far budget is 62.5 (61): on the city's own rows HEAD's average was already 61.95.
  - Steps on a steep fall add risers (to 1.2 m) and shorten treads to 0.12 m: a stair turning along the front would suit the steepest.
- **HM5n2b2's leftovers** (`docs/residential-target.md` "The Spanish (HM5n2b2)"):
  - About a quarter of the towers drawn are dropped on fronts under the tower's width plus 4 m (front-gabled mains no wider
    than deep); a wider Spanish lot, as the colonial's, would keep them.
  - Rejas land on about a third of detached houses: the arcades, loggias and round window take most ground-floor street bays.
  - The round window needs a bay 1.5 m off the door: 0.28 of units for the 0.65 drawn.
  - The city pass costs +0.21 ms on a Spanish street at 3-10 m (88 more draws: azulejo, arcades, the new kit pieces).
  - A front-gabled main's back-gable chimney shows over a bell gable's tier seen square on.
  - The low stucco wall with its arched gate, balconies and retrofits are HM5n3's.
- **HM5n2b1's leftovers** (`docs/residential-target.md` "The builder's colonial (HM5n2b1)"):
  - The front gable is near only (no far shell); a colonial pair or row has none, nor a portico, garage or lanterns by its garage.
  - Paired portico columns need the doorway plus 2.24 m: most porticos with sidelights stand on single columns.
  - The kit pass costs +0.09-0.13 ms on a colonial street at 3-16 m (dentil cornices at 11 dentils a metre, pediments, columns).
  - The kit's sectional garage doors (HM5n1's h_garage, h_garage2) are built but placed nowhere since the user's door art.
- **HM5d2's leftovers** (`docs/residential-target.md` "The Glasgow tenement (HM5d2)"):
  - The back is the front's ashlar with five windows a close: Glasgow's common stairs rising in towers into the back court
    (half-landing windows) and the common-brick backs are not built.
  - A tenement row's gable end takes windows as any side wall; real ones are blank but for their stacks.
  - The close is its door at the back of a reveal 0.9-1.5 m deep: no tiled close passage through to the back court.
  - A roof room needs 2 m of slope between the bays' caps: rows with their bays about the doors leave none (left off,
    logged); a hung insertion is narrowed to clear the bays (`home_ins_clear_bays`), so it is often a column wide.
  - `city_home_height` (the skyline check's rough figure) takes 2.85 m storeys over a 0.3 m plinth: a tenement stands
    about 4 m taller (the check's city is Los Angeles, which builds none).
  - No check sees the kit's instances: `city_test --zfight` gathers the layers' meshes (the shells) and home_lab checks the
    shells' faces, so the dormers' cheeks fought their fronts from HM4 to HM5d2 unseen (the user found them in game). A
    coplanar check over each module (pmodel_lab) and over a dressed row's instances against its shell is wanted.
  - A latent China fault the lab's reshuffled seeds showed while HM5d2 was built (before `lab_row` kept the older styles on
    their rows): two wall faces 2 mm apart on unit 4 of the terrace dressing check's index 176 under `s % 27` (style china,
    x 21.32, y 11.5-11.9, z 0.48-0.80: a hung insertion's side, likely). Not found yet; `lab_row` hides it again.
- **HM5b2d's leftovers** (`docs/residential-target.md` "Finishes (HM5b2d)"):
  - Tiles wrap no reveals (a door through a tiled dado shows render at its sides); a dado runs the whole front, not panels
    either side of the door (townhouse panel 4).
  - RCC's plinths mostly stand behind its 1.3 m front walls (left as they are, the user 2026-11-24).
  - The zellige stays a dado: the pointed arches (HM5b2b) carry the kit's carved stone spandrels, not tiles.
- **HM5b2c's leftovers** (`docs/residential-target.md` "HM5b2c, Southern Europe and Latin America"):
  - The self-built's frame strips are the kit's mid-grey concrete (0.34): at 10 m they read as pale bands, weaker than the
    sheet's bold frame; never painted by owners.
  - The colonial's balcony stands on two-storey rows only where HM5c2's boxes leave the upper front free (0.44 of their
    units); its slab is the shell's concrete-topped one, not boards. Panel 3's arcade of round arches is not built.
  - The townhouse's arches stay circles: its transom door stands to the springing under the shell's boards (panel 1's glazed
    fan over the leaves is not built).
  - The villa's pergola stands on the ground floor's front only (0.10; panel 4's over an upper terrace is not built).
  - Architraves and crests give way to lintels round narrow windows (0.9 m) with neighbours close: the commonest of the
    region repairs in home_lab (0.04-0.11 a house, by archetype).
  - Corbels follow the eaves only (none under a gable's verge).
- **HM5b2b's leftovers** (`docs/residential-target.md` "HM5b2b, South Asia, the Middle East and Africa"):
  - The villa's great arch frames its loggia alone; panel 5's arch running up two storeys over a glazed recess is not built.
  - A pointed window's frame is the kit's rectangle stood in the opening whole (its corners hidden in the wall), not an
    arched frame; its grille stops at the springing.
  - The Art Deco bungalow's veranda is flat on columns; panel 5's round arches between them are not built.
  - The tin awning's struts over a shop meet the wall in the shop's opening (the whole run is opening): they read as
    brackets.
  - Mashrabiyas on 0.12 of the villa's units (the centred loggia takes the upper windows of narrow fronts); the courtyard's
    surround on 0.49 (its alfiz needs ~3-4 m of wall: narrow terrace units have none).
  - CCTV turns towards the gate by the kit's own axis; not checked on mirrored rows from every side.
- **HM5b2a's leftovers** (`docs/residential-target.md` "The other regions' grammar"):
  - The link house's front gable (the sheet's) is not a body the roofs make: its roundel goes in the gables a street or a
    side sees (0.21 of units). A cross gable over each unit's front if the board asks for it.
  - No canvas awnings on shophouses: the sheet's hang over the walk's mouth on the neighbours, where no wall takes their arms.
    The self-built's shops (HM5b2c) use them.
  - The five-foot way closes at a row's ends (its end piers stay walls, a pilaster on their fronts); the walk's arches
    (panels 2, 5) are not built: it is flat-headed between the columns.
  - The richer shophouses' louvred French windows have no low rail inside them.
  - The hanok's walls are plain white (panel 4's timber posts and beams on them are not drawn) and its eaves straight (no
    upswept corners); its gate roof is China's gatehouse at a hanok's size.
  - Japan's storm shutters are always open (the box alone); hisashi over ground windows only where nothing hangs over them.
  - China's lanterns hang from a door's recess or canopy (every Chinese unit has one); none under a hutong's own eaves.
  - Korea's hazard bands stand round the pilotis' columns and the party walls' fins; a fin with a yard wall run up to it
    takes its band through the wall's end.
- **HM5c2c2's leftovers** (`docs/residential-target.md` "Unfinished storeys and roof rooms"):
  - Block's cast deck and unfinished storey (its detached one-storey houses, 0.04 of block's units) barely show in the
    board's street and air views: find seeds where it reads, or let it draw more often.
  - Georgian's glass drums read in home_lab's close-ups but hardly in the game's noon views.
  - The stubs stand on the parapets' copings, not in them (embedded, they blew the semi's 700-triangle budget).
  - A container through a hipped roof (bungalow 4) may cross the hips and stand 0.3 m past the ridge, on purpose.
- **HM5c2c1's leftovers** (`docs/residential-target.md` "Stairs and stair towers"):
  - Stairs stand against the front (a yard style's), a free side or the back; a back stair lands in the rear yard with no
    gate drawn to the lane behind (rear boundaries and their gates are HM7's: give a back stair's yard its gate then). A stair
    up to the roof (RCC 3, self-built 3) is not built; nor a flight square to its wall or a quarter turn.
  - Korea's side gaps (0.5 m, East Asia's) take no side stair: two thirds of its stairs are at the back, seen only from the
    lanes (the board's Korean side stairs are Los Angeles' wider gaps, the style forced there).
  - The windows behind a flight are not cut (a blank wall), where the sheets show some through the rails.
  - A stair tower's stairwell is painted on its glass (no stair inside); its head's door onto a flat roof leads to a deck
    the retrofit layer may have filled (it keeps off the head, not off the way out).
  - Stair members are left in the far shell (flights, landings, upstands, columns; not the steps).
  - `city_test --home`'s insertion views look past a grounded stair's or tower's front boundary (the line of sight is a
    plan's): a tall wall in front of it may still hide it in the shot.
- **HM5c2b's leftovers** (`docs/residential-target.md` "Frames, hexagons, fins and screen strips"):
  - A bungalow's veranda or an inter-war semi's two-storey bay fills most of its front, and a South Asian yard (1-2.5 m) is
    too shallow to stand a frame or strip in front of either: about half the units drawing them get one (home_lab's floor
    for this step's kinds is 0.5, HM5c2a's 0.6). The bungalow sheet's car porch frame stands over the side drive, beside the
    house: frames only stand on the front.
  - A frame's raked legs are cut level at their ends, so they are a little thinner square to their run than its upright ones.
  - The louvred crown's slats are flat planks, not tilted louvres.
  - Frames, fins and strips are left off past 220 m (the honeycomb keeps its glass).
  - The rules can't be broken on purpose for the window rule: the generator lays members on piers and floor lines, so no
    `HInsert` edit puts one in front of a window; it is checked on every row built instead.
- **The insertions' leftovers** (HM5c2a, `docs/residential-target.md` "Retrofit insertions"):
  - The Middle East's and the courtyard's screens are breeze blocks: their sheets' are timber mashrabiya (HM5b1's ornament,
    then swap the screen box's kit), and the courtyard's oriel sits on carved brackets.
  - A box's windows have painted frames, not the kit's (no sills, grilles or boxes on them); South Asia's boxes often wear
    grilles.
  - Rounded bays are plain in the far shell (no ribbon glass past 220 m); a round tower's conical roof (the Southern European
    villa's, panel 6) is not built: rounded bays stop under the eaves.
  - A balcony's LED strip over a box (its top fitted under the slab) may meet the box's top where the box is deeper.
  - `home_balcony.c`'s `drop_vol` shifts the volumes without fixing what refers to them (a canopy dropped before a chimney's
    volume would leave the chimney's index stale); `home_drop_vol` (home_insert.c) fixes them: switch the balconies to it and
    check the fingerprint.
  - `city_test --home`'s insertion views pick the first insertions near the slice with a line of sight; one may repeat.
- **The boundaries' leftovers** (HM5e3, `docs/residential-target.md` "Boundaries and gates"):
  - (HM7b) China's gatehouse piers are the wall's own grey brick: they barely read as piers. The sheet's has a plinth (its
    couplets, lanterns, drum stones and ridge ends are HM5b2a's).
  - Hedges (the council estate's and inter-war sheets show them behind the low walls) are HM7's; bins by the gates too.
  - (HM7b) A compound's side and rear walls are built plain (no piers, breeze band or razor wire): the street never sees them.
  - (HM7b) Gates are shut and the walker can't pass them: front yards behind a gate are out of reach.
  - Railings' spearheads squash on a dwarf wall's shorter railing (the module is stretched in height).
  - Bottle glass on a wall's coping (the plan offered it beside razor wire) is not built: the user chose steel plate spikes set in mortar instead (HM7b1, docs/reference/residential/walltop_spikes.jpg).
  - The far shell (past 220 m) keeps only walls 1.5 m and taller, without copings or piers.
- **The balconies' leftovers** (HM5e2, `docs/residential-target.md` "Balconies"):
  - China's balconies stand only on its flat blocks; the capture's slice street is one-storey courtyard rows, so few show.
    HM5e3's courtyard wall and gatehouse put the blocks behind the rows, as the sheet has them.
  - The walled compound's veranda piers are square (the body left between carves); the sheet's columns are round. Kit
    columns over the piers if the board asks for them.
  - Georgian balconettes are one a window; many real ones run continuous across the first floor.
  - The ornate rail's rosettes are dark iron on dark iron: they barely read past 10 m.
  - The far shell (past 220 m) carves nothing: loggias and verandas are flat walls with painted windows there (the slabs do
    show).
  - Laundry on balconies (taken out of HM6c, 2026-12-06: it needs too much to get right now; garments with weight and
    sag, faded, few a line), and trees under them (HM7's trees must keep clear of the slabs over a front yard). The
    blocks' too (HM8b2, the user 2026-12-14: houses and blocks at once): South-East and East Asia's poles out of the
    windows and Central Europe's and Africa's lines on open balconies are built bare.
  - The upper veranda flattens the ground porch's roof under it; a double veranda sharing its columns would be truer.
- **The windows' leftovers** (HM6b, `docs/residential-target.md` "Windows at night"):
  - The rooms are empty boxes: furnished rooms seen through bare panes and parted curtains wait for the interior-mapping
    rework (its own section); then the bare share (0.06) can rise.
  - A far wall's painted windows draw from a world mix, not their region's (their aux has no room for it): past 220 m Britain's
    nets and Japan's shoji are curtains and blinds. A few pixels a window there.
  - Shops can open or shut in view: the vendors' clock holds a code while a vendor of it is in view, and shops aren't counted.
  - Dressings hide their edges under the frame (the shader's painted 5.5 cm or the kit's): a roller blind's roll and edge
    leaks are set inside it.
- **The houses' own leftovers** (HM6c1, `docs/residential-target.md` "The houses' own"):
  - The condensers are the street's GLB at full detail (722 triangles) at any distance in the near layer: +0.25 to +0.64 ms
    on streets hanging two or three a house. A far condenser (the kit's box past ~40 m, or the GLB as a kit module with
    levels) would take most of it back.
    The blocks hang it too since HM8c's sign-off (2026-12-14): +0.15 to +0.6 ms and ~390 pool pages at a South-East Asian
    block face; the more pressing case. Not the old `r_ac_block` back (the user rejected its look).
  - Drip stains under the condensers: HM6d's wear.
  - The mid-century's window walls leave room for a number by the door on about half its units; a number on the garage or a
    post by the drive would do the rest.
  - aircon.glb overlaps a few of its own faces (city_test --zfight: 42 pairs a condenser), here and in the props layer.
- **The street's leftovers** (HM6c2, `docs/residential-target.md` "The street's"):
  - Japan's street lamps hang from its poles on the sheets; ours are the city's own columns beside them. Lamps on the poles
    wants the lamps placed after the poles (a lamps change, and the lines' lamp test with it).
  - Southern Europe, the Middle East and Africa have no poles (the open call at HM6c2's board).
  - Bins don't collide (the walker passes through them); poles do.
  - Spans stop at a road's ends, so a house round a corner from its street's last pole gets no drop; corner poles carrying a
    line on round the junction would close it.
  - The self-built's fronts take a drop on about 0.63 of their houses (insertions and balconies fill them); a drop to a
    balcony's rail or an insertion's face would do the rest.
  - The UK's modern style has no retrofit dressing at all, so no bins (nor numbers, condensers, dishes).
- **The vines' leftovers** (HMv: the cards with steep parallax, `docs/residential-target.md` "The vines"):
  - The blob plants are gone (2026-12-20, the user: "pots with weird blobby bushes that look like cartoons"): the troughs'
    shrubs, window boxes, urns, vendors' planters and the arcology terraces' planters. A trough is bare soil, kept only
    under a vine or a trailing plant. Any planting to come is the vines' cards or plant.c's, never clumps.
  - A tall vine (8-12 m up a three- or four-storey front) shows its 2.5 m tile repeating: each column starts at its own
    height, but one plant's flowers come round again. A second sheet per plant, or a tile twice as tall, would answer it.
  - The wall seen through a vine's gaps takes no shadow from its leaves (the cards cast none, and the wall is shaded
    before them). A dark band round the leaves' edge, from the height field, would stand in for it.
  - The far shell (past 220 m) has no vines, and the near kit's shrink-away at 90-120 m takes them out whole.
- **The bodies' leftovers** (HM5e1):
  - The far shell (past 220 m) carves nothing: a five-foot way's, pilotis' and a shop's ground storey are walls with
    painted windows there. A dark band in the far wall's rhythm would do if a rise shows it.
  - Arched doors have no kit: the shell's plank leaves, no surround, fanlight or carved frame. HM5b1's carved surrounds
    (the courtyard house's, the villa's) and the colonial's rejas.
  - Korea's mansard is a hip (the sheet's dormered mansard roof is a shape the roofs don't make). A mansard roof kind if
    the board asks for it.
  - Five-foot ways are flat-headed (HM5b2a put round columns and pilasters on them; the arches are not built).
  - Units built up unevenly are flat rows only (self-built, RCC): a pitched row's units share one roof line.
  - China's one-storey rows are its hutong houses facing the street; their courtyard wall and gatehouse are HM5e3's.
- **The retrofit kit's leftovers** (HM5c1):
  - Terrace fronts are crowded (door, bay, downpipe, porch): their units mostly get a meter, a light and now and
    then a riser. Denser fronts want the bodies of HM5e first.
  - The bungalow's 3 m noon capture once died mid-load (the log stops after the sky line, no message); three reruns
    were clean. Watch for it in later captures.
- **The character layer's leftovers** (HM5):
  - Doorcases' fanlights stand on the wall's face over the door (opaque glass in the doorcase's frame), not in the
    opening. Cut the opening to the fanlight's head if a close view shows it.
  - Ridge tiles are terracotta whatever the roof (`PMAT_HCLAY`): on concrete tiles and slate real ones are often
    concrete or matching. The shader can't tell a ridge from a pot (both `PMAT_HCLAY`, the part byte holds the roof):
    give ridges a material of their own if the board shows it.
  - Past 120 m (`KIT_DISTANCE`) the kit is gone and the glass paints the chosen frame's bars again; the near shell
    reaches 220 m. Fine from the street; a rise may show sills and gutters fading.
  - The kit draws mostly at L2 even at 10 m (`KIT_TRI_PX` coarsens it: a house's frames are many small modules).
    Raise the share for the houses if close views look coarse.
  - Two detached houses in 2,600 stay over the 150 instances even dressed lean (the most 156: three-storey Georgian,
    craftsman with rafter tails all round, shuttered villas). Within reason; drop more if HM11's gate needs it.
  - Spandrels and turned posts stay rare (6% of Victorian units): Victorian porches are mostly recessed or canopies
    in HM2b's tight yards. A gabled bay (the inter-war and Victorian street gable) would also give bargeboards and
    half-timbering a gable on the front; it is a grammar change (HM2's bay roofs are lean-tos).
  - Dormers are rare (0.025-0.06 a house): most slopes are too short or steep for a dormer under the ridge. Fine for
    now (loft conversions are the owners'); a shallow-pitch variant would let mid-century low house and builder's colonial roofs take one.
  - The other regions' sets are first drafts (South-East Asia, South Asia, MENA, Sub-Saharan Africa, Latin America:
    plain frames, grilles, flat canopies); HM5b (the other regions' kit and grammar breadth) refines them.
- **The kit's L0 has no support loops** (HM4, `quiet` in `pmodel_house.c`): baked occlusion and wear smear across a
  part's faces. Fine for parts seen from the street (the house shader barely uses wear); add loops to the few
  that look flat close up.
- **Dormers are built for 30-degree roofs** and bury their backs in steeper ones; a mid-century low house's 18-25 degree roof
  would show the back. The character layer only sets them on 30-52 degree slopes (HM5).
- **Sets ambientCG lacks** (HM3b): Flemish bond (stretcher bond stands in), an asphalt shingle (square tabs,
  RoofingTiles015C), a true pebbledash (Concrete035's mottled roughcast). Find or make them if the slice's board
  shows the stand-ins.
- **The prisms leave out wings, porches and bays** (HM3b), and are lit as the boxes are (the city's glow and the
  sky, no sun or lamps). Past 1.9 km a house is a few pixels; revisit if a rise shows the step at the handover.
- **The skyline check counts the houses' rough heights** (`city_home_height`: 2.85 m storeys and a 3.2 m roof).
  The shells' own (`home_top`) differ by a metre or so; switch the check to them if it matters.
- **Steps, stoops and porch floors are not in the collision** (HM3a): the walker passes through them (they are
  0.2-1.5 m high). They want floors (`BlockLayout.floor`, as a lobby's entrance steps), at most `MAX_FLOORS` a chunk.
- **Yards drawn (HM7a, 2026-12-08).** Leftovers, kept as built at the board:
  - A street lamp standing in a drive's mouth blocks its crossover: lamps are placed from the plan before the
    houses exist (`lamps.c` uses `city_block_drops`). Moving lamps off drive mouths needs the houses' mouths in the
    lamp pass.
  - Lawns (well-off colonial and mid-century fronts only) read dark from above: short-mown blades over a dark lot.
    Brighten if a greenery pass wants them greener.
  - Gaps between rows and the middles of deep blocks stay green till HM7b (boundaries, backland). HM7b1a's back
    lanes take the middles of blocks two plots and a lane deep; HM7b1b walled the backs onto them.
- **Back lanes (HM7b1a, 2026-12-08).** Leftovers, kept as built at the board:
  - About a fifth of a lane leaf's blocks get none: too deep (their middles stay the lot's green, HM7b3's backland)
    or too shallow for two plots and the lane. The leaves' shares are set above the blocks' to make up for it.
  - A lane lamp is the street's lamp on a pole, 0.3 m in from the lane's side: Britain's lanes often light from
    brackets on the walls instead. The walls stand now (HM7b1b) but the brackets weren't done there: a lamp pass.
  - The z-fight scan round the NA slice's lane finds one new pair of house-kit faces (20/64 against 20/69, 2
    triangles, at 8296, 7380): a house on a plot whose depth the lane changed. Look at it with the houses' next pass.
- **Boundaries behind (HM7b1b, 2026-12-08).** Leftovers, kept as built at the board:
  - Where two touching compounds' rear corners meet, the z-fight scan finds about 15 tiny groups (1-3 triangle pairs
    each); a few more in the Southern European villa and China. Overall every style is at or under HM7b1a's.
  - The modern style draws no boundaries at all, front or back (it has no concept sheet): its rows leave a gap
    beside others' walls.
  - The self-built wall's spike mortar reads grey rather than brown in shade.
  - The capture's back-door view only finds ledged doors and braced gates; the craftsman fence close-up is blocked
    by its stone front wall (the lane views show both).
  - The spikes' rust is Metal024's own, about 1% of a plate in spots: more if it reads too clean.
- **Gates that open (HM7b1c, 2026-12-09).** Leftovers, kept as built at the board:
  - A leaf boxed in under 60 degrees (a bay, steps, a bed) opens out over the pavement where that lets it swing
    further (a British pair beside a passage on the board). Always-inward would leave them short.
  - Some front leaves stop at 65 degrees against a neighbour's pier or a bed (East, South and South-East Asia).
  - Gates forget: one left open shuts once the walker is more than a chunk away; nothing shuts one on its own.
  - The gates survey's "short" counts leaves at 85 degrees (17 steps of 5 in float); passages all stop at 85.
- **Yard things (HM7b2, 2026-12-10).** All five board calls kept as built (library cap 530,000; stores a plain box at
  far; lean-tos over the ground floor's window heads; Africa's front-yard drums and cans; the 14 old over-budget near
  units left for HM10, within the budget since HM10's leaner second pass). Leftovers:
  - Lines and dryers are bare: laundry on them (and on balconies' rails) is still to come.
  - No bicycles, and shed and store doors never open (no interiors, no E key).
  - The yards have no lights of their own: at night a yard is lit only by the house's windows and lamps.
  - Thin lines (a wall line, a post line) barely read from a few metres off; thicker wire or pegs if they should show.
  - The capture's over-the-fence views (`tools/things_capture.py --high`) step 6 m back along the view and often leave
    the plot; aim them from inside the yard.
- **Lock-ups (HM7b3, 2026-12-10).** The board's calls kept as built. Leftovers:
  - Half the suburb blocks in Britain, North America and Africa get a row (a quarter to a third in Asia and Latin
    America); thin with `home_lockup_chance` if they crowd the corners.
  - Roller shutters have no padlocked hasp; no downpipes; doors not dented; one door make a row.
  - Shot views (`tools/lockup_capture.py`) look at each region's first row only, and several regions' first rows are the
    same block (the survey forces the region).
- **Far walls cast no ray-traced shadows** (HM3a): they stand flush over the near shell's set-back windows, which
  they would keep dark. Past the near layer (220 m) a house's walls cast nothing (its roof and stacks do). Fine for
  lamps' and the sky's shadows that far; revisit if a street 250-450 m off looks too open.
- **Soffit corners can share up to 20 cm2 in one plane** (HM3a): where two slabs of the same pitch meet at a corner,
  their soffits' slivers overlap; `home_lab` lets those pass. Under the eaves, rarely seen.
- **The edge's tallest is the industry's, not two storeys.** The ring's industrial estates keep the plants' 45-70 m
  limit (stacks and flares), so the outermost 600 m band's tallest is ~70 m (`check_skyline`). Lower the units there
  (not the stacks) if the edge should read as houses only.
- **The ring is set in edge-measure metres, calibrated by hand.** `PLAN_SUBURB_MIN/MAX` (2.6-4.6 km of the measure)
  give 2-4 km of houses because the last blocks stand ~1 km of the measure in and it runs ~0.85 m a metre
  (`city_test --home ring` prints both). A change to `CITY_BELT`, the warp or `plan_town_built` moves the ring:
  re-run it.
- **Backland.** A suburb block deeper than two plots keeps its middle unused (green): HM7b1a's back lanes take the
  blocks two plots and a lane deep, not deeper ones (the plan's cut rounds most leaves to that). Lock-ups, garages
  or allotments in the rest (HM7b3).
- **Houses' rules interpreted (HM2).** A gabled porch faces the street whatever its shape (exempt from "spans the
  shorter side"); the 4 m between detached houses is between the houses, a garage wing keeping its own metre to
  the boundary; front projections keep 1 m to the street boundary (§13.5 gives no figure). In
  docs/residential-target.md, "The graph and rules"; revisit if the look says otherwise.
- **Repairs are common on one-storey houses (HM2).** A mid-century low house's or bungalow's porch, extension and garage lean-tos
  rarely fit under its low eaves and are made flat (`home_lab`: ~0.2 "lean" repairs a house). HM3's intersecting
  roofs could tuck them into the main roof instead.
- **Semis' garages rarely fit (HM2).** 7-10 m halves leave no room for a garage beside a 5 m house: ~0.2 "garage"
  repairs a house. Fine for Britain (few semis have them); widen the semis' plots where a region wants them.
- **No tree is planted yet.** The graph keeps the places a tree may stand (`HE_TREE`); whether trees come in HM7 or
  a roadmap of their own is the user's call.
- **Plots are tight in cities (HM2b, done 2026-11-17); towns outside cities are an open question.** City houses
  have small, mostly paved yards, between Tokyo-tight and British terraced (Europe a little larger), and no lawns
  anywhere in a city (`home_yard`); the ring of suburbs is shallower to match. Whether towns *outside* the megacities may
  have larger gardens is to be revisited when there are any: today every settlement is a megacity (`plan.h`), its
  "towns" are its own districts, and beyond the edge there is only open land with the odd farmstead. The suburb
  patches in the open-land band (`zone_for`, `plan_open_depth`) are inside the city and take the tight plots. Small
  towns and villages between the cities, with their own zoning, would be the place for larger plots.
- **The ring holds ~1.5 times HM1's houses on half its land** (HM2b): plots three times as dense, houses reaching
  1.4 km in from the edge on average (3.1 before). Still a few per cent of the people; if that reads as too many, a
  shallower `PLAN_SUBURB_MIN/MAX` (2.0-3.2 km of the measure) is the lever. The estates took the land the houses
  gave up, so the skyline 1.8-3 km in is taller than HM1's (174 and 241 m against 147 and 183, tallest per 600 m);
  `PLAN_RING_ESTATES` keeps the cores a kilometre further in.
- **The suburbs' lanes are narrower than any street before** (`PLAN_LANE_*`: a 7-8 m carriageway, 2-2.5 m
  pavements). Nothing in the tests assumes a width, but look at the street furniture, parked cars, kerbs and lamps on
  them in HM3's captures.
- **The inner pockets' look**: signed off as they are at HM11 (2026-12-23; 52 within 5 km of LA's centre, the largest 19
  blocks, 1.3 km across).
