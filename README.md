# NeonCity

A vast, deterministic, Blade Runner-style night city you can walk through, written in C11 with Vulkan 1.3.

## Building

You need CMake 3.21+, a C compiler, Git, and a GPU/driver with Vulkan 1.3.

```
build.bat                      # Windows: finds Visual Studio, configures with Ninja, builds Release
```

or, on any platform:

```
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build         # determinism, layout and building-rule tests
build/city_map map.bmp         # top-down map of the plan (6 km around the spawn)
build/building_lab 3000 5      # building archetypes, retries and rejections; 5 decision logs
build/home_lab 10000 out        # houses (residential HM2, HM3a): every style, levels, repairs and rejects by tag, the rules broken on purpose; plan sheets; shells (triangles, z-fights) and contact sheets
build/home_lab --blocks 2000    # blocks of flats and brutalist blocks (HM8-HM9): every form, budgets, the same twice
build/city_test --home gate     # the suburb gate (HM11): the worst suburban views, chunk build times; tools/suburb_gate.py runs it in the game
build/home_lab --view terrace victorian 6 out.png 200 35   # one row's near shell drawn large (yaw, pitch; a 9th argument 1: the far shell)
build/interior_lab 3000 12 out # office lobbies: pass rate, attempts, rejections; 12 plan renders and cameras
build/interior_lab arcology 12000 6 out  # arcologies: plan and section renders, cameras
build/interior_lab office 400 out        # baked office floors: the generator's catalogue and a sweep; plans
build/interior_lab floors 1000 0 out 5   # whole office floors tiled from its modules, on made-up plates; sheets, SVGs
build/city_test --floors 1000 out        # the same on the city's own towers
build/interior_lab cores 10000           # the lobbies' cores against the office floors' above them: lifts, shafts, sides
build/city_test --visits 1000            # the towers that can be visited, and why not the others; --tower X Z visit [DIR] for one
python tools/interior_models.py check    # the bake-only furniture (assets_src/interiors): stance and leaks
build/interior_bake --check              # the baked office floors against assets/interiors/catalogue.json
build/interior_bake --parts              # the office floors the game builds to walk on against the scenes that were baked
build/interior_bake --match              # the baked pictures against whole floors, ray by ray, from every side (GPU, 90 s; --quick: 20 s)
build/plant_lab 12 out         # lobby plants: validity, determinism, budgets, timings; contact sheets
build/vendor_lab 60 out        # street vendors: validity, determinism, budgets, neighbours, the mix by affluence; contact sheets
build/city_test --legs             # the lifts' legs: routes by banks and sky lobbies (EI5a)
build/city_test --props        # --cam views of the street furniture near the spawn
build/city_test --vendor-sites # the vendors' sites round the spawn and the nearest lane, pocket market, plaza, apron: checks, --cam views
build/city_test --slice        # the noodle bar slice (docs/noodle-bar-target.md): its site, plan, checks, views (also: lane, bars, find); tools/slice_capture.py, tools/slice_board.py
build/city_test --home         # the residential slice (docs/residential-target.md): its block, region, views (also: find, regions); tools/home_capture.py, tools/home_board.py
build/city_test --slice lane   # a view down the nearest market lane: the vendors' worst view (NeonCity --kit all for the kit's cost)
build/city_test --slice bars 332.6 1182.58 all   # every site a bar fits made one (NeonCity --bars all; its trades chosen as any bar's): the densest 30 m row, its views, its chunks' build times
build/pmodel_lab out           # the procedural modelling kit: determinism, closure, normals, budgets per level; lit contact sheets
build/pmodel_lab out --only house   # the houses' character kit alone (HM4): its modules' sheets and the vignettes, their instances
build/model_pack in.glb name --height 1 --preview p.png  # a .glb into a model (see Models)
build/world_test --map world.ppm         # the settlements and roads over the planet (--chart out.ppm: the world chart within 5400 km; --local out.ppm km [x z]: round a point, with the bake's rivers and lakes and the roads' bridges; --earth <bake> first: on the Earth)
cmake --build build --target earth       # stages data/earth and bakes build/earth.bake, the planet's real ground (data/earth/SOURCE.md)
build/terrain_test --earth-map earth.ppm # the bake as the engine reads it (--earth <bake> for another; the tests use tests/data/earth_test.bake)
build/terrain_test --earth build/earth.bake --cover-map cover.ppm 300  # the ground cover 300 km round the megacity ([km [x z]])
build/grass_test --earth build/earth.bake --density-map grass.ppm    # the grass's effective density past the eastern gate ([km [x z]]; --gpu: the shader's rules against C's)
```

CMake fetches its dependencies at configure time: Vulkan-Headers, volk, GLFW and stb.
The Vulkan SDK is optional. If `glslc` or `glslangValidator` is on the PATH (or in
`$VULKAN_SDK`), CMake uses it. If not, CMake builds glslang from source. Shaders are
compiled at build time and embedded in the executable. Authored materials and their textures
are not: the build copies `assets/` next to `NeonCity.exe`, and the game reads them at startup.
Without that folder the game still runs; any surface whose material is missing keeps its
procedural look.

## Controls

| Input | Action |
|---|---|
| Mouse | Look |
| W A S D | Walk |
| Shift | Sprint |
| Space | Jump |
| E | Open or shut the house gate or yard door you face within 2 m (front gates, rear doors, passage gates, back lanes' entries) |
| F | Toggle fly mode (debug; Space/Ctrl to rise/descend, Shift for speed) |
| F7 | Vendor debug view: noodle bars' far shells magenta (their near bodies still baking, or beyond 120 m), and each vendor layer's build time logged (`--vendor-debug`) |
| F8 | Toggle the baked interior impostors on office floors (`--impostors`) |
| F9 | Toggle ray-traced shadows |
| F10 | Shadow debug view: only the light the city's lamps, shopfronts and lobbies throw on each surface (on the land also the moon's, the light its shadows take in red) |
| F10 again | Daylight debug view: only the city's daylight, on white, its terms in false colour: the sky's even light pale, the sun's share yellow, the bounce blue, and in red what the sky's occlusion takes (on the land its daylight, plain) |
| F10 a third and a fourth time | The light probes' view, on an office floor or in a lift's car: what they give each surface, on white; then the probes themselves as well. F10 once more turns it off |
| F11 | Fullscreen |
| F12 | Screenshot (`neoncity_NNN.bmp`) |
| Esc | Release the mouse (click to recapture); Esc again quits |

Command line: `--city NAME` starts in that city (the first whose name begins so, or its number) at its core, in its frame; `--cam X Z YAW PITCH [HEIGHT]` sets the start position, in metres in the city's frame (a height starts in fly mode), `--shot file.bmp` saves a screenshot once streaming has settled and then exits, `--walk SECONDS` walks forward before a `--shot` (`--turn DEG_PER_S` turning as it goes; the shot then reports how many chunks in view within 700 m weren't drawn yet; `--walk-shot` takes it as the walk ends, before the grass's wake recovers), `--rain 0..1` pins the rain intensity (0 dry, 0.1 drizzle, 1 downpour; otherwise it drifts between drizzle and downpour), `--time SECONDS` holds the shaders' clock (to catch a flare's gout in a capture), `--utc YYYY-MM-DDTHH:MM` sets the world's clock, and so the sun, the moon and the stars (see Moon and stars), `--ev EV100` holds the exposure there (otherwise the eye adapts; see Light and exposure), `--hdr [PAPER_NITS [PEAK_NITS]]` shows the frame on an HDR display (see Light and exposure, "The display"), `--preexpose STOPS` writes the scene that many stops off and takes them back out, which must leave the frame unchanged (see Light and exposure, "Pre-exposure"),
`--noshadows` runs without ray-traced shadows (and without the
ray-query device features they need), `--shadowdebug` starts in the shadow debug view, `--daylightdebug` in the daylight debug view, `--probedebug [balls]` in the light probes', `--grass-debug suit|density|species|clump|lod|cull|wind|wake|albedo` paints the grass's rules on the land (or its levels of detail, culling, wind, the player's wake, or the blades' and ground's albedo unlit), `--nograss` draws no grass blades, `--nowake` leaves the grass unparted where the player walks, `--grass-cap N` gives each of the grass's levels of detail room for N blades, `--impostors [SHARE]` draws that
share (default 0.4; 0 turns them off) of the office towers' curtain-wall and ribbon-window floors as baked interior impostors, `--interior X Z FLOOR [CORNER]` builds that floor of the office tower at X Z and stands you on it, by its lifts or at a corner's window (see The office floor you can walk on), `--gates open|shut` starts every house gate open (or shut), `--home-region CODE` lays every plot as that region's houses (`na`, `uk`, `seu`, `eas`, `sea`, `sas`, `mena`, `ssa`, `lat`: the gates' captures, `tools/gate_capture.py`), and `--validation` enables the
Khronos validation layer if it is installed. A `--shot` also prints how long the GPU spends on each pass.

Start-up and exit: the pipelines are kept in `pipeline.cache` beside the executable. The driver's own cache leaves out
the city's and the kit's ray-traced fragment shaders, which take about 27 s each to compile, so the first run after
either changes is that much slower. Deleting the file only costs one slow start, and the file is started afresh once it
passes 512 MB. On quitting, the game ends the process without destroying its Vulkan device: the driver takes 12-15 s
over `vkDestroyDevice`. With `--validation` it tears everything down so the layer can report what was left. A `--shot`
of the default view takes about 30 s: about 16 s laying out the world's plan, then 900 frames. The chunk pool is always
full by then, so the shot waits out its 900-frame limit, and it doesn't wait on distant proxy tiles their full pool
turned away.

## How it works

### The plan (`src/plan/plan.c`)
The city is laid out as a polycentric, cellular plan in the spirit of Singapore's new towns,
generated as a pure function of world position:

- **Towns** are the Voronoi cells of a jittered 1.5 km lattice. Each town centre adds a peak
  to the density field, so the city has many centres rather than one downtown. About one
  town in seven is a regional centre with a high, wide peak and a dense tower core. The
  player starts in one. Town boundaries are boulevards.
- **Neighbourhoods** are the Voronoi cells of a jittered ~430 m lattice, computed among the
  sites inside each town and clipped to it. Their edges are arterials, which meet the
  boulevards in T-junctions, so towns join at staggered junctions rather than crossroads.
- **Blocks.** Each neighbourhood has its own grain. It is usually square to its longest
  boundary road. The neighbourhood is split recursively along that grain by local streets
  until blocks are 100-230 m across, smaller where density is higher. The result is
  T-junctions and streets that end at buildings instead of a through grid. Each leaf is inset
  by the carriageway and sidewalk widths of its own edges and zoned from density and distance
  to the centres:
  - core: towers and perimeter blocks
  - centre: shophouse rows around each neighbourhood and town centre
  - estate: HDB-style slab or point blocks, set back behind a verge
  - industrial: process plants and substations, sheds on the smallest plots
  - park: more likely along the boulevards, as green buffers between towns
  - rural: open land with the odd farmstead, towards the city's edge
  - suburb: houses (detached, semi-detached, terraced) on plots cut along the streets
    (`src/city/plots.c`): the ring round the city's edge, and the odd pocket inside it. The houses
    stand on them since the residential roadmap's HM3a ("Houses" below), in small, mostly paved
    yards (no lawns in a city); blocks of flats stand among them and on the estates
- **The city's edge.** The city is finite. Its footprint is a warped disc (`plan_city_edge`),
  cut at the coast and the mountains (below), whose outer 1.5 km belt gives way to the land.
  Los Angeles's disc is 155 km across, its edge 20 km from its core at the nearest (the Pacific)
  and the San Gabriels a hole in it. It is built of whole towns, each only where its ground provably
  lies inside that belt (`plan_town_built`), so the city's ground and the terrain's agree
  wherever they meet. Over the last 3 km the city thins (`plan_fringe`): density falls and the skyline
  steps down (`city_height_cap` falls from 800 m to 60 m). It ends in suburbs: a ring of houses
  2-4 km deep in from its last blocks (`plan_suburb_depth`, varied round the edge so it isn't a
  band, and round the holes the mountains cut too), with industrial estates and parks in patches
  through it, giving way to open land at the very edge. Town centres in the ring keep their high
  streets, ringed by estates rather than a core; a third of the neighbourhood centres keep a parade
  of shops. Inside the ring are the estates, with inner suburbs only as pockets of a few streets
  where the density is lowest between the centres (a few per cent of the land: `city_test --home
  ring` and the city tests measure both). Each city's houses take the styles of its world region
  (`plan_settlement_region`). The outermost boulevards are
  its perimeter road; the asphalt reaches a shoulder beyond them, and a grass verge slopes
  from it down to the land (asphalt where a road leaves for another city: see below).

Junction geometry is resolved from the plan itself. Each carriageway is trimmed back to clear
every road meeting it, which leaves room for the crossings, so a road comes out identical
whichever area it is requested through.

### Settlements and roads (`src/plan/plan_world.c`, `src/plan/plan_roads.c`)
The megacity is one of the world's largest metropolitan areas, all placed over the planet once at
startup (`plan_world_init`, on every core, about two seconds), a pure function of the world's seed and
the list of cities, `data/earth/settlements.csv` (rank, name, latitude, longitude, and the real urban area
from the GHSL; read at run time), fitted from the real list, `data/earth/largest_metropolitan_areas_227.csv`,
by `world_test --fit-list` (see `data/earth/SOURCE.md`):

- **The cities.** Every one is a megacity of the future, far bigger than the city it was. Los Angeles is
  the megacity the player starts in, settlement 0, its core at the world chart's origin; the rest follow
  by rank. Each is sized from its real urban area (the GHSL's urban centre; `earth.py cities`): 150 km
  across for the largest in the list (Dhaka), 60 km for the smallest (Ufa, and Perm, which the GHSL lacks),
  the size falling with the log of the area between (Los Angeles 141 km, Tokyo 144, Delhi 125, Oslo 75).
  Cities whose footprints would come near each other are one conurbation, chained (Shanghai with Suzhou and
  Hangzhou; the Pearl River Delta; Beijing with Tianjin; Osaka with Kyoto and Kobe), with the best rank's
  name and the summed area of their urban centres, at most 150 km. Each stands where the real city is:
  the sea and the lakes push a footprint inland, but the mountains push none (the city grows over the
  gentler ground beside them, and within the real city's own area ground up to 12% is built on). Where
  that leaves two too near, the fit moved one of them a little in the list; the fitted list has the
  merges made, so the game makes none at load.
  Each is a warped disc in its own chart, about its centre with north up, the warp scaled with it, built
  of whole towns of the same lattice, its core a regional centre; its ground rises and falls by its own
  relief on the Earth's highlands. 191 stand on the Earth's bake; `world_test --map` draws them over the
  whole planet, `world_test --list` lists them, `world_test --local out.ppm` draws the footprints round
  Los Angeles.
- **The coasts, the lakes and the mountains.** A footprint stops 1 km short of the shore, 200 m short of a
  lake's (HydroLAKES, exactly near it, so no narrow arm slips between the grid's nodes) and reaches 2 km into
  ground steeper than 8% (the Earth read at about 2.4 km, where that is a real mountainside of 15-20%; its
  patches closed over gaps of 6 km so a range is one), both on a 1 km grid in the city's chart. One the cut
  leaves short is pushed away from what was cut off, to where it keeps its area, and grown by up to twice
  its radius if it must (Lima, between the Pacific and the Andes, keeps 71%). A city whose place is all
  below the sea goes 40 km inland at most, or is left out. Los Angeles is cut and grown too, but its core
  stays where the player starts: its disc alone moves, 60 km north-north-east, over the Inland Empire and
  the high desert beyond the San Gabriels, which are a hole in it. No two footprints meet.
- **Where the sea will be.** There is no water yet, but the planet's basins below a sea level to come
  are reserved for it (`terrain_sea_margin`, the Earth at 20 km less 20 m; `terrain_shore` finely). The
  cities keep off it as above; the roads keep 20 m above it on a 20 km grid, or 5 m above the finer shore
  on the coastal plains the grid takes for sea (any land within 20 km of a city). The land is told apart
  into continents on that grid.
- **The rivers, lakes and streams** (HydroSHEDS's, and the small streams derived from the land:
  `data/earth/SOURCE.md`, "Runoff and the streams") have beds: each river's and stream's fitted along its
  drainage tree, never rising downstream, and each lake its level. Within 1 km of the real rivers and lakes
  the procedural hills, mountains and canyons fade out, so they lie on the Earth's own valley floors; outside
  the cities the ground is carved down to the water's floor (banks at 1 in 2, lake beds to 10 m under the
  level, at most 30 m deep). The water itself isn't drawn yet. Under the cities the streams are buried and the
  rivers run in concrete channels, 5 m deep, under bridges at every arterial and boulevard
  (`src/plan/plan_water.c`, `src/city/channels.c`).
- **The roads.** Every continent's cities, on the sphere (C3b): each link is routed and shaped in a chart
  of its own about its midpoint, true to within a percent over its length, and each road is then published
  into the frame of every city it comes near, where the city and the terrain are drawn. On each continent: candidate
  links between the sphere's Delaunay neighbours, each costed by a route over a 4 km grid of the
  landforms (worked out once over the whole sphere); where the routed candidates still leave a continent
  in pieces, the nearest pairs across the gap are tried; their minimum spanning tree; then links a gravity model
  (traffic as the cities' sizes' product over the square of their distance) finds the network makes go
  round, preferring cities that already have links and are big (every colossal city keeps three); then
  Steiner junctions where two links leave a city or junction close together. Each link is routed by A*
  over a 1 km grid in a corridor round its coarse route, round mountains, plateau escarpments and
  canyons (tested against their centre lines), other cities and the sea, and pulled straight wherever a
  straight line costs no more; the lakes block the routes as the sea does, and every river crossed costs
  as much as a kilometre of road and twenty metres more for each metre of bridge, so the roads cross
  few, and where they are narrow. Roads that run beside a longer one join it at junctions; crossings
  become junctions. The gravity model's traffic on the cheapest routes picks the freeways (about half
  the length); the rest are trunk roads. On the Earth about 1,700 roads, 1,000 junctions and 160,000 km on
  15 continents and islands (a strait narrower than the 20 km grid still parts two). A route that finds
  no way at any corridor width tries once more across the water on a bridge (a wide river, a lake's long
  arm). Junctions keep 50 m off the water, and bridges 40 m off a junction. Without the bake only the
  cities within 5,000 km of the megacity have roads: the stand-in's continents are noise.
- **Into the ground.** A road ends at each city where it leaves the built towns, on the perimeter
  boulevard (a gate: the verge there is asphalt). Its height runs every 50 m along it: the ground
  smoothed, held to 6% (freeways) or 9% (trunk roads), meeting the city's ground at a gate and one height
  at a junction. The terrain takes it (`plan_road_ground`): level across its width and shoulders, then a
  batter twice as wide as the cut or fill. Where the land is too rough for the grade the cutting or
  embankment can be deep (1% of the length is over 30 m); tunnels are to come.
- **Bridges** (`PlanRoadBridge`, `src/city/road_bridges.c`). Where a road crosses a river of the bake or a
  lake, out in the land, it crosses on a bridge: over the water and its banks carved into the ground,
  raised to clear the water by 4 m and more over a wider river (8 m over a lake), its approaches climbing on
  embankments at the road's grade, their spill slopes coming down under each end. The ground under it is the
  water's. The city's chunks draw the deck (asphalt marked as the road, parapets, fascias, soffit, wall
  piers every 40 m at most) out to 1.9 km; beyond, the road's paint stands in for it on the ground below.
  Streams pass under the roads in culverts (the embankment fills their beds). On the Earth 340 bridges,
  57 km of span, the longest 1.7 km.
- **Drawn** by the terrain shader (`shaders/terrain/roads.glsl`, `src/render/road_gpu.c`), from the
  segments within 16 km of the camera. Both kinds are laid in the city's own asphalt (`road`, mapped in
  the world as the city's, so it runs on unbroken from a bridge's deck), with its patches, worn wheel
  paths and resurfaced lengths, and procedural lane lines. A freeway has a concrete median barrier
  (`concrete`) and hard shoulders; a trunk road has gravel shoulders (`roof_gravel`). Beyond the paved
  edge a strip of the gravel on the level verge gives way to the land's cover by the two's height maps.
  The freeways' sodium lamps every 60 m light the carriageways and the land beside them, and glint in
  them when they are wet; water stands in the asphalt's hollows and the wheel paths. Past 1.9 km a
  bridge's paint is paved to its edge, as the deck, with nothing beyond.

`world_test` checks them; `world_test --threads 1 --fingerprint` hashes what was placed and built, the
same on any number of threads, and prints `--cam` views out along the megacity's roads. Without a bake
the same list stands on the procedural stand-in, where about half the cities find their place at sea
and are left out.

### Plots (`src/city/lots.c`)
Blocks are divided into plots that conform to the plan:
- **Core, centre and industrial blocks** are split into lots along the grain. Each lot gets
  the largest rectangle that fronts its longest street edge. Downtown plots are larger, so
  towers have room for podiums, twins and gateways.
- **Estates** are filled with rows of slab plots or a grid of point-block plots.
- **Rare whole-block arcologies** appear in the densest regional cores.
- **Industrial plots** have a limit of 45-70 m for a plant's stacks and flares, or, on about a
  third of them inside the city, 150-240 m for the colossal tier. The industrial estates in the
  suburbs round the city's edge keep to the lower limit, so the skyline still steps down there.

Each plot is an oriented site rectangle with a seed, a height limit and the faces that look onto
the street. The building on it is generated inside that rectangle and never leaves it.

### Buildings (`src/gen/building.c`)
Buildings follow the rule-based method in `docs/procedural-building-generation.md`.

**The graph.** A building is a typed graph of three kinds of node:
- **Sections:** vertical extrusions of a polygon footprint, each recording what it rests on.
- **Supports:** columns, raked struts and transfer girders.
- **Doors:** semantic entrances on particular faces.

**Grammar.** The building grammar picks an archetype using the district's biases: office block,
skyscraper, podium with a projection, twin towers with a sky bridge, gateway, arcology,
shophouse row, housing slab, point block, shed, industrial plant or electrical substation.
Downtown favours glass towers and twins, the midrise favours stone and bronze, the centres
shophouses, the estates slabs and point blocks, and industrial land plants (see below). Every
district has the odd substation where a plot has room for its pad. The footprint grammar builds every footprint from parameters, using a small family of
shapes: rectangle, chamfered, L, T, U, cross, faceted drum and courtyard. Because footprints
are always regenerated from parameters, setbacks, crowns and the slices of tapered, waisted,
flared and twisted towers are always valid polygons. Separate random streams for archetype,
footprint, height, surfaces, roof and doors keep each decision independent.

**Validation.** Every section is checked against what holds it up:
- A plain stack must not overhang.
- An arcade (the ground floor set back behind columns, as in a shophouse five-foot way) needs
  columns, and every point of its outline must be within reach of one. Void decks (housing
  lifted on lift cores and columns) are checked the same way.
- A projection is bounded by its support: columns, struts or the core alone, with a stricter
  limit at corners.
- Each slice of a profiled tower may step out only a little.
- Gateway spans and sky bridges must bear on both supports, within a clear span, and a gateway
  needs a transfer girder.
- Nothing above the ground floor may be narrower than four bays across its narrowest calliper
  width (`bloop_width`): 10-14 m, from the building's bay width held to 2.5-3.6 m. A plot too
  narrow for that only needs its upper floors as wide as it leaves room for (its narrow side
  less 2.5 m); sky bridges are exempt. The grammar widens a tower that would be too thin when
  its podium has room, and falls back to a straight profile, fewer setbacks or no crown when a
  taper, waist, flare or setback would breach it.

On top of that, sections side by side must not collide and nothing may leave the plot. Doors
must fit their faces, sit between arcade columns and include a primary entrance. A failed
proposal is retried with fresh choices, then simplified to a plain block; `building_lab`
reports how often each happens and why.

**Surfaces and roofs.** These are attributes of each section:
- **Facades:** window style (punched, curtain wall, ribbon or slit), palette, spandrel bands,
  fins on the bay lines, louvred plant floors up tall towers, and LED and accent bands.
- **Ground floors:** shops, a lobby, a double-height lobby or a void deck.
- **Roofs:** plant, water tanks, solar arrays, a roof garden, a lit helipad, a hip roof or a
  glass pyramid. Each is placed only on open roof, with a flat roof as the fallback, and
  spires go on crowns.

**Rendering and collision.** Every wall is a facade face that carries its own width, its
neighbours' widths and its corner type, so the interior-mapping shader stretches bays to fit
any polygon edge. Rooms and shops that wrap a convex corner are shared by both faces. Signs,
fins, parapets and doors are emitted in each face's own frame. Collision uses what stands at
street level (ground floors, piers, lift cores and columns), so you can walk under arcades,
through void decks and through gateways.

**Curtain wall relief.** Office towers' curtain walls have real depth (`src/city/mesh_relief.c`, after
`Bishopsgate.png`): stepped piers on the bay lines, mitred round the corners, a raked beam over each
spandrel, a deep fascia over the ground floor
and a coping along an open roof edge. A lobby's piers land on the pavement (and are solid), clear of its
doors. One tower in six also divides each bay into two or three lights with slim mullions; the rest
show each bay as one pane between its piers. The glass stays on the footprint's line and the relief is built out from it by up to half a metre,
so what stands behind the glass (rooms, baked interiors, real windows) is untouched, and signs and LED
bands are moved out to clear it. A pier or mullion is one extrusion whatever the floors, and a beam one
whatever the bays, to keep the vertices down.

The shader adds what geometry would waste vertices on (`shadeFacade`, `shadeTrim`): on the towers with
mullions, a rail near each pane's foot, shifted for parallax; the piers' stone courses, and less sky reflected at the glass's edges.
Each mullion shrinks away between 90 and 170 m (`city.vert`), leaving a painted line that stays stable far off. At night
the depth reads by what lights it: the lamps, with their ray-traced shadows, and each room, whose mean
light falls on the sides of the reveal beside its window, so a lit window has a lit frame. Piers are pale
stone or anodised metal by the building's palette, beams and copings dark bronze.

Against the commit before it, with the pool enlarged to hold the chunks' reach (`--shot`, 1600 x 900, 4x
MSAA, RTX 4080 SUPER): the frame goes from 4.72 to 5.24 ms facing a relief tower (`--cam 1139.3 262 1.7 0 20`),
and from 5.31 to 5.82 ms along the street (`--cam 1100 262 38 18`).

Neon signs (`shadeNeon`) are glass tubes bent into pseudo-kanji, with a border tube on boards
and banners, standing a few centimetres off a dark painted board. The view ray meets the tubes'
layer before the board (its tangent frame comes from screen derivatives), so seen at an angle
the tubes slide across the board, apart from the tight pool of light each throws on it.

A building is a pure function of its plot, so revisiting an area regenerates exactly the same
building. The tests regenerate every building in a 2 km area twice and compare the results
byte for byte.

### Industrial plants and substations (`src/gen/building_industry.c`, `src/city/mesh_industry.c`)
Section 11 of the design. A plant uses the same graph: its vessels, stacks, flares, gasholders,
steel frames and pipe racks are sections of type `SEC_UNIT`, standing on the ground as polygons
with a height, and an elevated deck is a `SEC_DECK`. Its control building, halls, warehouses and
office block are ordinary sections with facades. Pipes, ladders and stairs, and the holes
vessels pass through decks by, are lists of their own.

- **Layout.** A fenced yard. The control building stands on the fence line at one end of the
  street side, its door to the street, with the gate beside it and the gate's lane kept clear.
  Then, rarely, a gasholder in the largest free circle (into a corner if it can be), then the
  core: a pipe rack down the middle with a row of units along each side, or an elevated deck
  carried by legs and by the vessels that pass through it, with smaller vessels underneath.
  Then works buildings (two to four on a heavy site, none or one on a light one), a stack,
  perhaps flares, more units round the core, a ladder or stair up to every elevated level, and
  pipes from every process unit to the rack or its nearest neighbour.
- **Rules.** Each unit is proposed, checked and adjusted before it is dropped: a column too
  slender (over 7.5 times its diameter) is tied to a steel frame (up to 14) or shortened; a
  stack is widened, then shortened (13); a tank is no taller than 1.3 times across; a flare's
  base is a tenth of its height and it keeps clear of everything else; a gasholder's posts are
  no more than 9 m apart. A deck must have every point within 10 m of a leg or vessel collar,
  overhang the hull of its supports by at most 3 m and keep its weight inside it. Pipes route
  orthogonally, clear of every unit, with a post (on the ground or a deck) at least every 9 m
  unless a rack or frame carries them. Halls span at most 22 m; an office block is at least
  three bays across (four over 40 m) and no taller than 4.5 times its narrow side.
- **Scale.** On the colossal tier every tall unit's rise is multiplied by 2.6-3.9, up to 235 m,
  with the same rules, so a taller unit is a wider one: columns are widened first there.
- **Styles.** A gas plant (pale vessels, mint stacks with red and white marker bands, yellow
  pipework, galvanised steel), a gothic refinery (domed vessels banded orange, cream and red,
  cowled chimneys, cream decks on black legs, a hoist and claw beneath) and a night refinery
  (soot-black steel, lamps on every level, several flares, smoke off its stacks). Halls get
  gable or saw-tooth roofs, the teeth glazed and lit amber (green in the gothic refinery).
- **Substations** (section 11.8) are a fenced pad on the street: a switch house and a kiosk
  either side of the gate, one to three transformers in their oil bunds (5 m apart at least,
  with a firewall between any closer than 10 m) and a busbar gantry of 12 m bays behind them,
  each transformer wired to it in three phases.
- **Rendering.** `MAT_INDUSTRY` (`shaders/city/industry.glsl`): sixteen paints with weathering,
  hoops and cladding ribs, open gratings, glazing lit from within, and chain-link railings as
  veils over one MSAA sample. A plant's lamps go into the chunk's light table and
  light the rain mist. Distant proxies draw its units as plain painted boxes. You walk under
  racks, frames and gantries (their legs collide) and around the rest.
- **Fence.** `industry_fence` (`src/city/mesh_industry.c`) lays the fence out as straight runs
  along the yard's sides. A run stops at a building standing on the fence line (the side is
  tested in 5 cm steps), and the gate is a run of its own. The mesh draws each run with
  posts at most 3 m apart and at both ends, a rail along the top, and the gate as a framed
  sliding panel between heavier posts. Collision gives each run, gate included, a 16 cm strip.
  Each plot wears one of two authored wire meshes all the way round (see Textures).
- **Fire.** A flare's flame is a volume, ray-marched in a pass of its own (`shaders/flame.frag`)
  after the clouds and before the bloom: one box per flame, the 64 nearest within 1.5 km
  (`chunks_flames`), marched against the scene depth with fewer steps far off. Inside, a column
  tapering to the nozzle and widening as it climbs, its edges and ends torn into tongues by two
  fetches of the clouds' tiling noise volume scrolling up with the gas; each sample's
  temperature (hottest in the dense core and low down) picks its colour from a blackbody-like
  ramp, deep red through orange to yellow-white (`fireColor`). Most flares burn in gouts, as in
  the opening of Blade Runner: a jet shoots up, the valve shuts, and the column climbs on,
  swelling and breaking up as it burns away from the bottom, leaving a pilot flame until the
  next, every 7 to 16 s. About one in four burns steadily. `flameGout` (`shaders/common.glsl`)
  times them all, and the same timing drives each flare's light in the chunks' light tables
  (`LE_FLAME`: it rises with the burning column), the rain mist and the cloud base, so the
  street and the sky flare with the fire. `--time SECONDS` holds the clock to catch a gout in a
  capture.
- **Smoke and steam.** A plume rises off each of the night refinery's stacks (dark smoke) and
  some of the gas plant's (white steam, which rises less far before it evaporates). Each is a
  volume ray-marched in the same pass, before the fire (`shaders/smoke.frag`), and blended over
  the scene by its transmittance, the 48 nearest farthest first (`chunks_plumes`). Its density
  is noise carried through a velocity field. The gas leaves the mouth fast and slows as its
  buoyancy is spent, while the wind carries it off: the wind's history at the stack over the
  gas's life, taken from the same gusts that swing the cables (`gustAt`), says how far each
  height has drifted, so a gust bends the plume over and the kink climbs away with the gas
  that felt it. About that bent line, billows scaled to the plume's width and finer eddies
  carried by the local flow (rise, wind and a swirl) shape it. Both are flow maps, two phases
  of advection cross-faded so the noise never smears, and a passing gust speeds and roughens
  them. It spreads, thins, and is eaten from the edges as it climbs. The overcast and the moon
  light it from above (one tap towards them for its own shadow), the city glows on it from
  below, nearby flares light it as they gout, and the flue's fire glows in a refinery
  stack's throat.
- **Manhole steam.** About one manhole cover in three that lies out in a carriageway seeps a
  wisp of steam, a few metres tall, through the same pass (`PLUME_VENT`). `build_vents`
  (`src/city/streets.c`) finds the ground shader's covers by the same hash. The steam seeps out
  slowly, the street keeps most of the wind off it, and it tears into thin wisps with finer
  eddies. The 32 nearest within 250 m are drawn, counted apart from the stacks' 48 so the
  street's many vents never crowd out a refinery.

`building_lab industry [size]` surveys the industrial fringe: styles, tiers, units, pipes and
rejections, with a camera for a few of each kind, and measures the mesh and litter of the chunks
holding the largest plants against the page budget.

### Houses (`src/gen/building_residential.c`)
The houses of the suburbs (section 13 of `docs/procedural-building-generation.md`; the residential roadmap,
target `docs/residential-target.md`) are a graph of their own (`src/gen/home.h`, `HGraph`), built over one row
of the plots `src/city/plots.c` cuts: a detached house, a semi-detached pair or a terrace of 3-12 units. It
holds section 13.2's volumes (a main, or a pair's or row's main under one roof, and the wings, extensions, bays,
outriggers and porches attached to it), each a rectangle with storeys and a gable, hip, lean-to or flat roof;
the units with their doors and party walls; the chimney stacks; and the garden: front and rear gardens,
boundaries with gates, paths, drives, sheds, parked cars and the places a tree may stand. Each row takes a
style from its city's region (26, `HS_*`: craftsman to colonial) that weights every choice; the rules are the
same everywhere. Section 13.10's driver proposes at three levels (full, without the optional parts, plain),
repairs what it can (`repair <tag>` in the log: a lean-to lowered under the eaves, a rear garden won back, a
porch made a canopy), validates every rule of section 13.5 on the volumes' own outlines (`rejected <tag>`), and
falls back to the simplest valid house. `home_lab` builds 10,000 rows an archetype over every style (none
empty, invalid or different twice; every fallback level valid on its own), breaks each rule on purpose to
see it caught, and draws a plan sheet per archetype; `city_test` builds the houses on every suburb plot it
checks and measures across rows (no overlaps, detached houses 4 m apart).

**Their shells** (`src/gen/home_shell.c`, HM3a). A graph's volumes become convex solids, each a set of
half-spaces with a face on each plane: a volume's body (its walls up to its roof's planes), a slab for each plane
of its roof (the covering on top, the soffit under, the fascia and the verges' boards round the overhang),
parapets, party walls standing up through a row's roof, chimney stacks with their caps, porches' floors and
posts, stoops and steps; and openings carved out of a body: windows with their glass set back 0.10-0.14 m in
reveals (a 2.7 m rhythm a storey, none where something stands in front or a door is), front doors, garage doors,
a recessed porch. Every face is clipped against every other solid it meets (constructive solid geometry: the
faces of the union, less the openings), so an outrigger's or a porch's gable runs into the main roof in valleys,
a lean-to meets its wall, a stack comes up through the tiles and nothing shows inside anything else; coplanar
faces are settled by their normals (a face looking into another solid is inside it; of two looking the same
way, the earlier solid's stays). A row's main is cut a unit at a time from the whole main's roof, so its units
step with the ground (`src/city/homes.c`: units whose ground differs by under 0.25 m stand at one height) and
party walls rise through the roof where they step or the style shows them. The near shell (about 340-480
triangles a unit) is a layer of its own (`city_build_homes`, within `HOME_NEAR_DISTANCE`, 220 m); the base layer
holds the far shell (about 25: walls and roof planes, stacks; the windows painted by the shader), which gives
way while its chunk's near layer is drawn (`CHUNK_HOMES_NEAR_BIT`, `city.vert`). A chunk's near layer comes in
parts when its rows pass a chunk layer's pages (`city_build_homes_part`, `HOMES_PART_VERTS`: an estate's blocks):
rows in order, part 0 saying how many there are, the rest streamed as layers 7 on (`LAYER_HOMEX`); the far
shells give way only while every part is drawn. Both draw with `MAT_HOUSE`
(`shaders/city/house.glsl`; what a vertex carries: `src/core/house_surf.h`), each surface its finish's colour
from the style's palette (`home_finish`, `shaders/city/house_palette.glsl`) under an authored grain; past 170 m
without it.

**Their materials** (HM3b). Each covering has its own ambientCG set (`assets/materials/house_*.json`, table
under "Materials"), chosen for the setting over the mood board's photographs: a megacity's air and rain, so
weathered rather than clean. The styles built before the war lay old stock brick, sooted and spalled
(`house_brick`, flagged `HOUSE_COL_OLD` in the colour); later ones keep the facades' wire-cut. Render is stained
by the rain, pebbledash and concrete block roughcast, siding painted and grimed along its boards; roofs are
slate, sooted concrete tiles, lichened shingles and old clay, corrugated sheet scuffed down its fall. Painted
colours are a little dulled (`houseSoot`), every wall carries the rain's runs and splashback, by an amount each
unit draws (upkeep sets it from HM6). The setting also moved some roofs: a quarter of Victorian and a fifth of
Georgian and builder's colonial houses re-roofed in concrete tiles, mid-century low houses partly in tiles and sheet. Slate, shingles,
siding's boards and corrugated ribs come from the sets now; the shader's drawn courses stay only for a set
that fails to load.

**Their proxies** (HM3b). Beyond the view distance each row's main volume (a terrace's, a pair's, a detached
house's; wings and porches left out) stands as a prism: walls to its eaves under a gabled or hipped roof
(`city_home_prisms`, `PX_HOUSE` in `src/city/city.h`), in its walls' and roof's palette colours with its windows
blurred in, lit by the homes' hours. A prism takes a box's slot in the proxies' pool, after its tile's boxes,
and is drawn by its own list and pipeline (`shaders/proxy/proxy.vert` built with `HOUSE_PRISM`: 42 vertices). The far shell's walls
cast no ray-traced shadows (they would stand over the near shell's set-back windows). Collision takes the
houses' bodies, enclosed porches and porches' posts; the grass keeps clear of them. `NeonCity --homes
off|far|near|bare` leaves them out, or the near layer, or the kit, to measure them. `home_lab` builds both shells of 2,600 rows an
archetype: none with a bad face (not finite, off its plots, wound wrong), none different twice, no two faces
z-fighting over 20 cm2, within the budgets (docs/residential-target.md, "Budgets").

**Their character kit** (`src/gen/pmodel_house.c`, HM4; placed on the houses from HM5). The shells carry the
massing; the depth a real house has comes from 70 modules of the procedural modelling kit (below), each at three
levels and drawn instanced as the vendors' are: exposed rafter tails, craftsman knee braces, Victorian eaves
brackets, scalloped and gothic bargeboards, finials; half-round and ogee gutters with their stop ends, swan necks
(two reaches), downpipes, clips, shoes and hopper heads; plain and crested ridge tiles on their bedding; stone
string courses, plinths, quoins, soldier courses, mock-Tudor timbers, hung tiles; stone, timber and concrete sills,
stone and concrete lintels, keystones, segmental brick arches, hood moulds and craftsman casings; sash (two over
two, horned), Georgian six over six, inter-war casement, craftsman grid, mid-century low house picture and plastic replacement
frames; louvred and panelled shutters, security grilles; four-panel, six-panel, craftsman,
half-glazed and plastic doors with their furniture, sunburst fanlights, doorcases flat or pedimented; turned,
craftsman (tapered on a brick pier) and square porch posts, spandrels, balustrades; flat and gabled door canopies
on brackets; bays' corner posts, cornices and aprons; gabled, hipped and flat dormers; four kinds of chimney pot, a
corbelled stack cap with its flaunching, vent pipes and rooflights. Runs (gutters, courses, sills, ridges) are a
metre long and stretched along their length by their instance, which keeps their sections true; frames and doors
are built at a usual size and stretched to their opening; dormers are built for the shallowest roof (30 degrees)
and bury their backs in a steeper one. The assemblies in `pmodel_house.h` (`hk_window`, `hk_door`, `hk_gutter`,
`hk_downpipe`, `hk_bargeboards`, `hk_bay`, `hk_dormer`, `hk_chimney_top`...) set them down from a few figures.
The kit has its own materials (`PMAT_HTRIM` on), shaded by the shells' code (`shadeHouseKit` in
`shaders/city/house.glsl`): trim, roof coverings and hung tiles go through `shadeHouse` itself, stone, brick and
cement take the shells' palettes and sets mapped in the world (a stretched run keeps its grain), and the colours are
the unit's, carried in the instance (`HOUSE_KIT_*` in `house_surf.h`), so one module serves every house.
`pmodel_lab out --only house` draws the modules' sheets and seven vignettes (a style's street side dressed over
stand-in walls and roofs), counting their instances against the target's 150 a house.

**Their character layer** (`src/gen/home_character.c`, HM5). A second grammar sets the kit down on each near shell.
A row's set (`home_char_set`, `HCharSet` in `home_shell.h`) comes from its style and affluence: frames, sills and
heads for the street's windows and the rest, the door and its surround, the gutters and their colour, hoppers or
swan necks, the eaves (brackets, rafter tails, knee braces), the street's gables (bargeboards, finials,
half-timbering), ridge tiles plain or crested, the front's reliefs (plinth, string course, cornice, quoins, a band of
hung tiles), shutters, grilles, porch posts, spandrels, balustrades, door canopies. A row was built as
one, so its units share that set; then each unit's upkeep (mostly kept, some tired, a few run-down) and its owner
vary it: plastic or vinyl replacement windows (front and back, or the back first), a door of their own, plastic
gutters where the row's were iron, shutters taken down, a loft conversion's dormer at the back, rooflights, a soil
vent. The shell is built for it (`home_shell_kit`): it records where every window, door, porch post, stack and
roof edge ended up; its bay lights reach the bay's corner posts; its stacks leave their caps to the kit's
corbelled ones; its posts and door canopies are the kit's; its glass paints the glazing bars (those of the frame
chosen) only past the kit's reach (`HOUSE_AUX_FRAMED`). The dressing (`hs_dress`) then reads the shell's own
solids: a gutter, a ridge, a course or rafter tails run only where nothing stands in their way (sampled along
them: a party wall's upstand, a stack, a wing's roof running in, a bay); downpipes go at a corner or a party wall
clear of windows, doors, bays and porches; dormers only where their whole footprint lies on their own slope under
the ridge with nothing over it; doorcases and fanlights only where the wall has room; shutters only with their
width free on each side; quoins only on free corners. Each such call is logged as a repair (`repair char-<rule>:`).
A unit over the budget (150 instances) is dressed again leaner. The instances ride in the houses' near layer
(`Mesh.kit`, drawn by `kit_gpu.c` with the vendors'), placed in the mesh's frame so a mirrored row never mirrors a
module. `NeonCity --homes bare` draws the near shells without the kit (HM3's look); `home_lab` dresses 2,600 rows
an archetype (instances, repairs, every instance a proper rotation, the same twice, the dressed shell's faces, and each North American and British style's signature pieces on a set share of its units: `--coverage` prints every style's share of every module) and
writes `dressed_<archetype>.png`; `home_lab --view ARCH STYLE SEED out.png YAW PITCH kit` draws one row dressed.

Gates open (`src/app/house_gates.c`). One list of a row's leaves (`home_gate_leaves`: hinge, length, the way it
opens, a tag) feeds the dressing, which tags each leaf's kit instances and keeps its swing clear of bins, meters and
the retrofit kit, and the city (`city_home_gates`, `city_lane_gate_recs`), which gives each gate a key and tests how
far each leaf can swing (every 5 degrees, inward, out over the pavement if boxed in under 60, against the row's
outlines and the lamps). The chunk's layout carries the gates (`BlockLayout.gate`: collision and the E key), its mesh
the leaves' instance runs (`KitLeaf`); each frame the kit turns the open ones about their hinges before culling, for
the view and the ray-traced shadows alike. E opens or shuts the gate faced within 2 m, 1.1 s eased; a leaf stops
rather than sweep through the walker. `--gates open` starts every gate open; `city_test --home gates [N]` checks
layout against mesh and how far they open by region; `tools/gate_capture.py` takes them shut, open and (`--use`)
opened with E.

**Blocks of flats** (`src/gen/home_block.c`, shelled by `home_shell_block.c`; HM8-HM9). Apartment blocks (3-6
storeys), blocks of flats (6-14) and brutalist blocks (`HOME_BRUTALIST`: deck slabs, slabs on pilotis, terraced
sections, point blocks, the horseshoe, the ring and the service slab with its detached tower, Trellick's or
Genex's, to 26 storeys) are home graphs of stair-core sections; the house steps pass them by. One shell style
worldwide, chosen by seed; only their kits are regional (`home_block_kit.c`: balconies glazed, caged or boxed by
their owners, cages, condensers, tanks, dishes), then lived in (`home_block_lived.c`: lamps, streaks, tags,
letter boxes, bin stores) on their own ground (parking courts, paths, aprons). Section 13.9's estate mix is
used on every estate; a twentieth of suburb rows near the centre are blocks. `home_lab --blocks` checks them.

**Where the code departs from section 13**, and what the houses and blocks cost at the worst views (HM11's gate:
the frame budgets missed and left to a later optimisation pass): `docs/residential-target.md`, "Departures from
§13" and "Budgets".

### Office lobbies (`src/gen/interior.c`)
The ground floors of office buildings with a lobby are real interiors, planned by the method in
`docs/procedural-office-atrium-generation.md`. The planner produces a semantic layout, not a mesh:
- **Frame and grid.** The building's frame is turned in quarter turns so the primary entrance
  faces "front", and the footprint is covered with half-metre cells (usable, outside or
  courtyard). Prefix sums answer rectangle queries, chamfer distance fields give clearances and
  flood fills test connectivity.
- **Anchors, in order.** A column grid on large floors; one core per tower above the base (a
  default rule positions it when there is no tower), built from templates (lifts in one bank or
  two facing banks, stairs, risers and a lift hall), scored over every position and orientation
  and accepted only if a 1.5 m corridor reaches its hall. Then a glazed vestibule, an atrium void
  (a gallery on double-height floors, or a void through the podium floors above to a glazed
  roof), the main route to each hall with a 2.5 m reserve, and gated access control: a secure
  side, a low glass barrier and speed gates where the route crosses it.
- **Back of house.** Rooms (toilets split into A, B and an accessible WC, stores, security, mail,
  facilities, plant, meeting rooms, showers, cycles, bin stores and loading bays round their
  service doors, an escape stair) are cut from bands along the rear and side facades, never in
  the frontage, never stranding part of the lobby. Pockets and slivers join their neighbours;
  the lobby is whatever remains.
- **Doors, fixtures, validation.** Each room gets a door on its longest open boundary; then a
  reception desk facing the entrance, a waiting area, a cafe, planters, a feature piece in the
  void, a feature stair to the gallery, and rough furniture in the rooms. Each group declares
  use zones (both sides of the desk, the edge of a bay, the foot of a stair) that are kept
  clear, and a placement stands only if every zone so far and every lobby door is still reached
  from the route through floor at least 1 m wide (one flood fill per test, best few candidates
  in score order); otherwise the next candidate is tried or the group dropped. Validation measures
  reachability, overlaps, clear lift approaches, route width and the void. A failure is retried
  down a fixed ladder of six simplifications, then left as an open floor plate. Named random
  streams keep each decision family independent.

Other ground sections (the second pier of a gateway) get a service grammar: one lift, one stair
and a plant room, entered by a service door or one the planner adds. `city.c` realises the layout
from a boundary table: floors on the true footprint with room finishes, a ceiling of light panels,
walls, glazed partitions and barriers with door openings, solid cores with lift and stair doors,
the inside of the envelope (mullions on the facade's 1.5 m module, and a lining where a closed
room or core stands against it; the facade is split there and drawn as opaque back-painted glass,
and cores and partitions stop short of it), atrium slabs and balustrades, and box furniture. The entrance is a real
opening and collision follows the plan, so you can walk in.

**Automatic doors** (`src/gen/interior_doors.c`, `src/city/mesh_doors.c`, `src/app/lobby_doors.c`). An
office lobby's entrance slides open, or about one time in six (where the opening is 2.2-3.6 m and
no taller than a single storey) revolves; a vestibule's inner screen always slides. Sliding leaves
run on tracks just inside the facade (clear of its mullions), or on the vestibule's side of its
screen, under an operator's header, and part to park behind the glass beside the opening:
bi-parting where the opening is narrow and the face has room, telescopic (two leaves a side on
two tracks, parking in half the room) where it is wide or tight. A revolving drum (three wings
over 2.8 m, else four) stands just inside the facade, glass flanking the way in to its middle,
its curved walls as wide as a compartment so a wing always seals them, with a canopy and a ring
of light over it. Where the face has no room for either, the entrance stays an open doorway
(about 1 in 80). The planner keeps where leaves park and drums stand clear (the entrance's
keep-clear grows to cover them, and to a vestibule's width so cores keep out of its way); a
vestibule is made wide enough for its doors' parked leaves and deeper for a drum, and if that
will not fit it tries telescopic leaves, narrower inner doors, and sliding for a drum before it
is given up. Validation sweeps every moving part against partitions, cores, columns, furniture
and the envelope, so nothing moves through anything that stands.

What moves is drawn shut, or at rest, and moved by `shaders/city.vert`: its vertices carry the
door's key (aux), how far they slide or their offset from the drum's axis (uv), and whether they
turn. `src/app/lobby_doors.c` keeps the doors in the 3 x 3 chunks round the walker: a sliding
door opens (0.9 s) when the walker comes within 3 m of it and 1.2 m past its edges, from
either side, and shuts (1.6 s) 1.5 s after they leave; a revolving door turns at 4 rpm. The
frame carries the 16 nearest doors' states (`FrameUBO.doorKey`, `doorState`); a door not among
them is drawn shut, or turning at its own pace from its key. Leaves and wings collide where they
stand at the time (a wing pushes the walker round with it); the drum's walls, flanking glass and
post are static collision. Moving parts cast no ray-traced shadow. Doors can be locked
(`lobby_doors_lock`, `lobby_doors_lock_all`; `--lockdoors` locks every one): a locked sliding door
shuts and stays shut, a locked revolving door stops where it stands. Nothing locks one yet.

Lobbies are a second layer of chunk meshes, streamed only within `INTERIOR_DISTANCE` (260 m).
Within `REAL_GLASS_DIST` (150 m) the lobby glass covers only part of each pixel's MSAA samples
(`paneCoverage` writes `gl_SampleMask`), so the geometry shows through a reflective pane; farther
off it falls back to interior mapping. Under an office tower the lobby's core is the tower's own, its lifts in the
shafts its floors open on (`src/gen/interior_core.c`; `docs/explorable-interiors-target.md`, "The lobby's core"). `interior_lab` reports pass rates and rejection reasons
and writes top-down plan renders.

**Finishes and light** (`shadeInterior`). Each lobby picks a dark, warm palette from its
building's hash: polished stone underfoot (a black and white chequer, granite, veined marble or
limestone) that mirrors the room through screen-space reflections, walls of dark marble, smoked
bronze, walnut or charcoal plaster, and cores clad in dark stone. The marbles (book-matched on
walls and cores, each floor slab its own piece of stone), limestone and wood veneers are authored
textures (`assets/textures/marble_*`, `tiles_139`, `wood_*`, packed with `pbr_pack`); without them
the procedural finishes stand in. Warm 2700-3000 K light fittings in a dark ceiling, set out per room
clear of the walls, light it low (each a textured troffer behind a diffuser; see Textures), and
the rest of the light is built in: a slot at the ceiling washes down the walls, coves glow at
their feet, slots run up the cores' joints and the reception desk floats on a lit toe-kick. The core face the entrance looks at carries the building's emblem on a stone
panel (`emit_emblem`), drawn by a small grammar of marks (`emblemDist`: bars, chevrons, rings,
diamonds, monograms or deltas, framed or not) in halo-lit brass or backlit acrylic over a
wordmark. Outside, light lines in the building's accent colour (mostly cyan) run up some of the
mullions and under the canopy, and amber uplights are set into the sidewalk along the glass.

### Lobby plants (`src/gen/plant.c`)
Every lobby planter holds a plant grown by the hybrid L-system and space-colonisation method in
`docs/Lobby Plant L-System Specification.md` (LPLS-1.19). There are six archetypes: kentia palm,
dracaena marginata, fiddle-leaf fig, weeping fig, dwarf umbrella tree and ZZ plant.
- **Grammar.** Each species is a bounded, parametric L-system of typed modules (a symbol, a few
  parameters and a stable node path), rewritten in parallel by guarded productions. Every random
  choice is a hash of the seed, the species, the node path and a named channel, so changing one
  branch does not reshuffle the rest. A 3D turtle interprets the result into tapered stem
  segments and organ descriptors. The weeping fig's trunk is a macro: braided strands whose
  orbits close onto the axis at both ends round a central core, or a single spiral leader, with
  the crown starting exactly at its top.
- **Crowns.** The two figs and the umbrella tree grow extra twigs by space colonisation inside an
  ellipsoid crown envelope (180/300/460 attraction points and at most 44/82/132 new nodes at
  low/medium/high detail). A candidate outside the envelope is rejected, never projected back
  onto it. Woody centre-lines get three octaves of coherent noise that fade to nothing at their
  junctions, and a gravity sag that accumulates along each branch, so long limbs droop and
  upright trunks stay upright.
- **Organs.** Leaves, pinnate fronds, palmate umbrellas, terminal clusters and aerial roots share
  one library of leaf outlines (kentia, linear, fiddle, elliptic, umbrella and ZZ), with camber,
  ripple, twist, petiole sag and blade sag. The cost is estimated before any mesh is built. Over
  budget, the colonised twigs go first, then leaflets, then blade and stem detail. A coarse grid
  of leaf area gives each vertex its openness to the light.
- **Planting.** Planters set out together hold one kind of plant: the row along the frontage,
  the pair either side of a lift hall, the one by the waiting area. Groups whose planters stand
  within 4.5 m of each other are merged, so planters that read as a pair always match. A row
  repeats three specimens, each turned its own way. The ceiling (or a gallery's soffit) caps a
  plant's height and the open floor round its planters caps its spread. A species too wide for
  the spot gives way to a narrow one.
- **Rendering.** Plants are a fourth layer of chunk meshes (`city_build_plants`), streamed with
  the lobbies. They are drawn by a pipeline that doesn't cull back faces, because a leaf is a
  single surface. A chunk's plants share a 188,000-vertex budget. They get medium detail if it
  fits; if not, the frontage rows drop to low, then every plant does, then each is held to an
  equal share of triangles. `shadePlant` lights them like the rest of the lobby. Every blade
  wears the authored leaf texture (see Textures), tinted to its species' green, with each
  species' gloss, red dracaena margins, browned tips, and light through the blades seen from
  below. The pots are topped with polished black pebbles or bark.

`plant_lab` builds every species over a set of seeds, the three detail tiers and gravity 0,
0.85 and 1.5. It checks that each plant validates, is deterministic and keeps to its budget,
reports generation times and counts, and writes contact sheets.

### Arcologies (`src/gen/arcology.c`)
An arcology's ground floor is planned as a district, not a lobby, by the grammar in section 11 of
`docs/procedural-office-atrium-generation.md`, with a Blade Runner / Syd Mead look written as rules.
The plan is again a semantic layout on a half-metre grid in a frame turned so the main portal
faces front, and every space carries its **stratum height** (0 at the ground, 1 at the top tier),
which sets density, signage, clutter and finish: the street stratum is wet, crowded and
neon-lit; habitat, commerce and the corporate top tier get sparser, cooler, then warmer and
quieter.
- **Anchors, in order.** A megastructure column grid (12 to 16 m), with every upper tier's outline
  brought down as a ring of piers, so the stepped exterior repeats inside as nested colonnades
  (transfer beams where a ring crosses a street). The spine core of express lifts on the vertical
  axis. The canyon, a void rising through as many tiers as it fits, inset by its galleries: round
  the spine, two naves either side of it, or a well in front; capped by a glazed light crown.
  Concourses run between column lines from facade to facade (a cross, a grid, or a boulevard with
  a central colonnade and narrow ribs), with a portal wherever one meets the facade. Local cores
  are spread by farthest-point sampling, each rising until the next tier no longer contains it.
  The express hall faces the main portal, gated by stratum.
- **Subdivision.** Market blocks are what is left, each with one use (night market, noodle hall,
  arcade, clinic, capsule hotel, repair shops, bathhouse, exchange, housing entrance where a core
  lands, a service yard on the rear portal, kiosk strips where too narrow). Escape stairs are
  claimed until every walk to a stair or portal is within 45 m; then every street-facing block edge
  is cut into stall units. A gallery rings the canyon on every floor, with bridges staggered
  between levels, and each upper tier has a sky lobby and a terrace.
- **Dressing.** Stall fascias, blade signs off column faces over the streets, banners hanging
  from the gallery fascias and giant screens on the spine; ducts, cable trays and pipes; sodium
  lamps every 12 m, cold light shafts from the crown, searchlights swinging along the canyon,
  steam from vents, puddles where the crown drips. All of it fades with altitude, and none of it
  comes below the streets' clear height. Validation checks portal-to-portal connectivity, stall
  frontage, every tier reached, cores and the void inside every tier they pass, bridge spans,
  travel distance, clear heights and an eight-light budget; failures go down a retry ladder.

`city.c` builds the concourse level and the canyon into the near-only interior layer: floors
(street floors carry their lamp row, so the shader lays sodium pools under the lamp heads),
coffered ceilings with stepped beams, ziggurat-capitalled columns, block masses with stall rows,
the galleries' slabs, fascias, balustrades and unit fronts, bridges, the crown, and the signs.
The base layer holds the portals (stepped surrounds and a light frame), signs along the street
front, poster lightboxes in the opaque glass over the blocks, the sky lobbies as lit glazed bands
round each tier and dressed terraces on the setbacks, and the canyon cut out of the slabs between
tiers. `shadeArcology` shades it low-key: a dark base, neon washing the street stratum, the
arcology's real lights (cold from the crown, sodium in the portals) from the chunk's light table,
wet floors reflecting the screen, and a haze that is thick and warm low down and thin and cool up
the canyon. Light shafts, searchlight beams and steam are translucent veils that cover one MSAA
sample each; the searchlights swing in the vertex shader. `interior_lab arcology` reports pass
rates over a wide area and writes plan renders and the architectural section view through the
canyon.

### Chunks
The world is streamed as an unbounded grid of 110 m square chunks (empty beyond the city). These are only tiles: a
chunk holds the ground, roads, kerbs and lamps inside it, plus the buildings whose centres
fall in it. Those buildings may overhang the chunk by up to 70 m.

### Determinism
Every decision is a pure function of `(WORLD_SEED, cx, cz)` through integer hashing
(`src/core/hash.h`), and the plan is a pure function of world position computed in doubles. There is no shared RNG state, and nothing depends on visit order, time or
thread. `shaders/common.glsl` contains a bit-identical copy of the hash, so details that
are shaded on the GPU are also fixed per location: which rooms are lit, which shops are open,
blinds, glyphs. `tests/city_test.c` builds 400 chunks in forward order, in reverse order
and on 8 threads at once, and checks that every mesh is byte-identical. The test chunks
include coordinates out to ±1,000,000.

### Frustum filling (`src/render/chunks.c`)
Each frame the streamer collects every chunk within the view distance (1.9 km) whose
conservative bounds intersect the view frustum. Before a chunk is generated, those bounds come
from the plan's density field plus the building overhang. It adds a 260 m ring around the player so
that turning round never shows a gap. Missing chunks are queued nearest-first, and worker
threads generate them. The job queue is re-prioritised every frame, so a stale request
never blocks a chunk that just came into view. Meshes are uploaded into a fixed GPU pool of
3072-vertex pages, so a chunk can use any free pages without fragmentation. The whole city
is then drawn with one `vkCmdDrawIndirect` call, with one command per page. Each chunk's light
table goes into a second pool of 32 KB pages, uploaded once with its mesh.

Office lobbies and arcology interiors are a second layer, keyed by the same coordinates: the
streamer wants it only for chunks within `INTERIOR_DISTANCE`, just behind the chunks themselves,
and leaves it out of the shelter map. Litter is a third, within `LITTER_DISTANCE`. The lobbies'
plants are a fourth, wanted with the lobbies and drawn last by a pipeline that doesn't cull back
faces. Street furniture is a fifth, within `PROPS_DISTANCE`. All four are drawn with their chunk's
light table.

The streamer remembers the true bounds of every chunk it has generated, so a chunk that was evicted is tested
against them next time rather than the conservative ones (which could want a chunk, generate it, find it out of view,
evict it and want it again, over and over).

When the pool runs low, chunks you haven't seen for the longest time are evicted first.
If a nearer chunk is still waiting for space, the farthest visible chunks go next; those are
far off, where their proxies stand in for them. An evicted chunk is simply regenerated when it
comes back into view, and it comes back identical.

Chunks are drawn in full out to the view distance (1.9 km). Beyond it the city goes on as distant
proxies (`src/city/proxy.c`, `src/render/proxy_gpu.c`, `shaders/proxy/`), out to the terrain's 20 km:
every building as a box round each section of its graph, the same buildings the chunks build, with
the facade's far shading from the same seeds (wall and glass, floor and bay rhythm, the share and
colour of lit rooms, LED crowns). They come in tiles of 4 x 4 chunks, generated round the camera on
a worker thread of their own into an 80 MB pool (the 20 km round Los Angeles' edge, about 1.75M boxes and
house prisms, take 16,165 of its 20,480 pages and about 12.5 s to fill), and drawn by indirect draw lists that
leave out every chunk the streamer draws in full that frame. The suburbs' houses stand as a prism a row
(see "Houses"). So a chunk still streaming in, or one turned towards, shows as its proxies rather than a gap,
and the haze is only the city's air (a 1.1 km mean free path at street level, thinning with height),
not a wall hiding where the chunks end. A chunk replacing its proxies pops from boxes to the full
mesh, behind a band of haze at the chunks' edge (`edgeFog`: 70% more of what is left, rising over the
last 500 m before the view distance, or before the chunk pool's reach while that is nearer, and held
beyond; by distance alone, so it hides the handover from the air too). A dithered cross-fade was tried
and dropped: a proxy shader that discards loses the early depth test, and shading every box behind the
city cost about 280 ms a frame. Rendering is camera-relative, with reverse-Z and
per-chunk origins computed in doubles, so precision holds up thousands of kilometres from the origin.

The ground under and beyond the city is a terrain clipmap (`src/terrain/`, `src/render/terrain_gpu.c`,
`shaders/terrain/`): ten nested grids of 127 x 127 samples round the camera, 1 m to 512 m apart, each
blending into the next towards its edge. Which levels are drawn is set by their screen-space error. A
level is dropped while dropping it, and every finer level, would move the ground by under half a pixel on
screen, and it comes back once that passes a pixel. So the city's nearly flat ground and high cameras
draw only the coarse levels, and rough land nearby keeps them all. Each level is drawn in tiles, and
only the tiles whose height bounds touch the view frustum are drawn.

Beyond the city the land is the region's (`src/terrain/terrain_land.c`), a pure function of position like
the rest: plains, rolling hills, mountain belts and plateaus, blended where one region gives way to the
next. The belts run as long ranges along one strike, their main ridges along it and the spurs off them
every way; plateaus stand on sharp escarpments; canyons, explicit meandering paths up to about 300 m deep,
cut through whatever they cross. The city's surroundings stay gentle: the landforms rise from 1 km beyond
its edge over the next 6 km, and the canyons keep 2.5 km away. `terrain_test --map out.ppm` draws them as
a relief map.

The land is eroded (`src/terrain/terrain_erosion.c`, M10a): gullies cut down its slopes and branch into one
another, deeper on the ridges, from 1.6 km apart to about 100 m, and the sediment raises and flattens the
floors of its hollows. It is an analytic filter, not a simulation, so the land stays a pure function of
position. The gullies run down the slope of the wild land's shape, read on a 400 m lattice that is cached
per thread, and each octave turns into the coarser octaves' gullies. Crests show rock, gully floors scree
and the fill soil and grass. The erosion fades in with the landforms beyond a city's edge and stays off a
canyon's walls, rising over 400 m beyond its rim. Past a 400 m sample spacing it is left out, so the
streams, derived on a 500 m grid, and the planet's far patches are as they were. `terrain_test
--erosion-map out.ppm [km [x z]]` draws the ground without it, with it, and its parts.

Under the land are caves (`src/terrain/terrain_cave*.c`, M10b), one system or none in each 20 km cell of a
lattice on the cube's faces, none within 2.5 km of a city. A system is entered by a horizontal mouth in a
canyon wall or a mountain flank (an adit) or by a sinkhole in a plateau's top (a shaft). Each system is
300 m to 2 km of passages 3-12 m across, with a chamber or two up to 40 m and sometimes a second mouth. It
is grown from its cell's hash, under at least 8 m of rock everywhere but at its mouths, so it is a pure
function of position like the land. The ground stays a heightfield. A cave is a second shape, a signed
distance field in the system's own chart:
- the passages are tapered tubes and the chambers ellipsoids, in a smooth union;
- the floors are flattened to sediment, level enough to walk;
- the walls are rough with noise, and an upright octave of it hangs them in flowstone ribs;
- stalactites hang from the ceilings, cones in a 2.2 m lattice, thick on some ceilings and absent from
  others. They never come within 2.6 m of the floor, so they never get in the way, and they thin out near
  a mouth wherever the rock over them grows thin.

Near the camera the field is meshed by surface nets in bricks of 16 cells, at 0.5, 1 and 2 m cells out to
150 m, 400 m and 1 km (`src/render/cave_gpu.c`, `shaders/terrain/cave.*`). The terrain is cut away where
its ground lies in a cave's air, using the same field evaluated in GLSL (`shaders/terrain/cave_hole.glsl`).
The player walks in on foot (`terrain_cave_walk.c`): the ground under the feet is the cave's floor, and
the walls and roofs push out along the field's gradient. No lamp lights a cave. Each vertex carries the
sky it sees, by its path along the passages from the nearest mouth, so the light falls to a tenth some
20 m in and is black by 40 m. The moon's own light is traced (with ray tracing): the drawn bricks are in
the shadows' TLAS, and a ray from the rock to the moon passes the ground only where a mouth's hole cuts it,
so moonlight falls through a mouth as far in as the moon can be seen, and never round a corner. While the camera is in a cave, a thin cave air replaces the land's haze. No
rain falls in a cave, and the eye's exposure has a floor (`EXPOSURE_MIN`, a stop over the night's), so the dark stays dark. Carried lights, people's lights
and underground water are still to come (TODO.md). `terrain_test --caves`, `--cave-map out.ppm`,
`--cave-mesh` and `--cave-walk` survey, draw, mesh and walk them; `NeonCity --cave-debug normals|lit|lod`
shows their shape lit from the eye.

The world is an Earth-size planet (`src/terrain/terrain_world.c`). World X/Z is a chart of it, the
azimuthal-equidistant projection about a point, so the city and its plan stay flat while the terrain and
the distant proxies are drawn curving away over the sphere (31 m down at 20 km). Which chart is the active
frame's (`src/app/frames.c`): each city is laid out in a frame of its own, about its centre with north up,
which is active while the camera is within 40 km of it; out in the land a travel frame about the camera takes
over, made anew every 20 km so the chart stays true round it. The camera neither moves nor turns as the frame
changes. A second clipmap is filled in a city's frame on a thread of its own from 20 km before the camera enters it,
and swapped in as it does (under a millisecond; a stall of about 40 ms only when it isn't ready). Each city's proxies
are made in its own frame and kept whichever is active, so a neighbouring city within their 20 km is drawn too,
turned into the active frame. Los Angeles's frame is the world's, its chart's origin at central Los Angeles. Its
surface is addressed as
a cube-sphere (`src/terrain/terrain_cube.c`, which also turns latitude and longitude into directions). The
real Earth's ground (ETOPO 2022, `data/earth/SOURCE.md`) is baked onto those faces by `tools/earth_bake.c`, and
`src/terrain/terrain_earth.c` reads the bake (`build/earth.bake`, found beside the executable or under `build/`;
without it the procedural field below stands in): the height at any direction, smoothed to the spacing asked for
and continuous across the faces' seams, with bounds for culling and levels of detail (`terrain_test --earth-map
out.ppm` draws it). The land, and every city's ground, rises and falls
with the real Earth, and the landforms follow the data: mountains where it has the relief, plains where
it is low and level, ridges along its ranges (`terrain_test --landform-map out.ppm`). The settlements stand at the
world's largest cities and the roads go round its mountains (`world_test --earth build/earth.bake --map out.ppm`). Without a bake,
broad procedural highlands and basins up to 1.5 km high and low stand in (`terrain_test --planet-map out.ppm` draws all
six faces). The design is in `docs/neoncity-terrain-and-bounded-city-world-design.md`, "Earth data" and "The planet and its frames". Beyond the clipmap's window the ground is the cube-sphere's patches (`src/terrain/terrain_patch.c`,
`src/render/planet_gpu.c`): 33 x 33 grids refined as a quadtree by their screen-space error through the haze,
filled on a worker, each blending onto its parent's surface towards the distance it would merge at. They carry
the ground out to the horizon, which from fly mode's ceiling of 20 km is 500 km off.

What the land is covered with comes from its own shape and place (`src/terrain/terrain_cover.c`; there is no
land-cover or climate dataset). Steep ground is rock, and so is all but level ground above the treeline. The
highlands' steeper slopes are scree. Sand lies by wide rivers and lakes, in their beds and at the coast to
come; mud by streams and small rivers, in their beds. The sea's floor to come is sand and rock: rock on its
slopes (from about 8 degrees) and in outcrops where a slow noise says, sand on the rest, and no mud. The
rest is grass, thinner on slopes and thicker by water, in patches, with soil between. Snow lies above a snow
line set by latitude (about 4.8 km at the equator, 2.8 km at 46 degrees, the sea by 80), and the ground is
wet near water. Every rule is smooth, so the classes blend without edges. Whatever depends on distance is
blurred over the spacing it is sampled at, so a coarse level shows about what its ground holds. Each clipmap
sample and each patch vertex carries the cover in two packed words, and `shaders/terrain/ground.glsl` draws
the land by it. `terrain_test --cover-map out.ppm [km [x z]]` draws it.

Each class is an authored material, `assets/materials/land_<class>.json` (ambientCG, CC0, packed at 1024 from the
2K downloads), mapped in world x and z, wrapped every 64 chunks as the city's are (`FrameUBO.ground`, from the
camera's doubles, so the textures neither jitter nor slip against the city's):

| Class | Material | ambientCG | Tile |
|---|---|---|---|
| rock | `land_rock` | [Rock028](https://ambientcg.com/view?id=Rock028) | 4 m; from all three axes (triplanar) where the ground is steeper than ny 0.92 |
| scree | `land_scree` | [Ground110](https://ambientcg.com/view?id=Ground110) | 2.2 m |
| soil | `land_soil` | [Ground106](https://ambientcg.com/view?id=Ground106) | 2.5 m |
| grass | `land_grass` | [Ground037](https://ambientcg.com/view?id=Ground037) | 2.2 m; moss and short grass with soil showing, the ground grass blades will stand on |
| sand | `land_sand` | [Ground054](https://ambientcg.com/view?id=Ground054) | 3.52 m |
| mud | `land_mud` | [Ground051](https://ambientcg.com/view?id=Ground051) | 2 m |
| snow | `land_snow` | [Snow014](https://ambientcg.com/view?id=Snow014) | 3.2 m |

A class's colour is its albedo's mean times its `albedo_scale` (chosen to keep the land as bright as its flat
colours were), or its `params` rgb where given: the grass takes the park lawns' hue, so the land's grass meets
the city's. Near the camera each class's albedo and normal map are drawn about that colour, so the texture's
mean is the colour (a class under 1/64 of a pixel is its colour, unsampled). Where classes meet, each shows
where its own height map stands higher: rock through the soil in its cracks, sand filling the rock's hollows,
snow lying in soft ground's hollows and on rock's tops. A pixel takes class k by w_k exp(r_k / 0.24), sharpened by a power of 4, r_k its
height in its map's spreads (the file's `relief`, measured as the height map's median and 5th to 95th
percentile). That is the soft form of picking the largest of log w plus a random height, which picks each class
as often as its weight, so each class still covers about its weight of the ground (within 0.05 with these maps)
and the near ground's mean colour is the flat cover's. The heights are read first, then the albedo and normal
maps of only the classes that show in the pixel (1/64 of it or more), so a pixel of one class reads one
class's maps. As a pixel comes to span 0.2 to 0.32 m (about 190 to 300 m away at 1080 lines), the textures fade
into the flat colours, which is all the planet's patches and the far clipmap draw. The dry ground is lit
diffusely; the wet ground takes a sheen (below).

The textures don't repeat in a grid (hex tiling, after Mikkelsen 2022). The ground is laid on a triangular grid
of points 2.2 m apart, about a tile, and each point takes every class's textures turned by any angle, mirrored or
not and shifted, by its hash, mapped about the point itself. A pixel blends the copies of its triangle's three
points by their barycentric weights to the power 8, plus, near the camera, a noise of each copy's own, so that
where copies meet one or the other shows along a ragged line rather than both faintly; most pixels show one copy,
and about 1.4 on average are drawn. The copies are not met by their height maps as the classes are: picking
each copy's higher texels picks its lighter ones (it brightened the scree by 17% and the soil by 6%), where the
weights and the noise keep every material's mean. The grid repeats with the wrap (3200 columns, 3696 rows to
7040 m), and as each copy is mapped about its own point, the ground doesn't change when the wrap moves. From
about 110 m to 250 m away the classes' shares go from their heights' to their weights' own, so that where the
textures fade the near ground already has the flat cover's mix (met by their heights once the mips have averaged
them out, the larger class took more than its weight). Beyond the textures, on the clipmap and the patches
alike, the cover is varied by a 7 m noise (±8%, gone by about 900 m off), groundLit's 37 m and 211 m patches,
and a drier or lusher hue over 1.6 km (±7%, not on the snow).
At ground level the textures add about 0.05-0.15 ms to the terrain pass.

It rains only from the cities' cloud, so only the ground under it is wet (`FrameUBO.sky.w`, the rain's wetness,
times the cloud's cover at the point; `src/app/weather.c`); the land under a clear sky beyond is dry. Each
material's file says how it takes the rain and the snow (`"wet": [darken, stand, sheen]`, `"snow": [soon, tops]`,
read only by the land's shaders):

| Class | Darker in the rain | Water stands | Film's sheen | Snow lies | Snow first |
|---|---|---|---|---|---|
| rock | 20% | no | 0.8 | late (0.6) | on its tops |
| scree | 30% | a little (0.1) | 0.5 | late (0.8) | on its tops |
| grass | 30% | a little (0.25) | 0.15 | soon (1.4) | in its hollows |
| sand | 40% | no (it drains) | 0.3 | soon (1.2) | in its hollows |
| mud | 45% | most (1) | 0.9 | soon (1.2) | in its hollows |
| soil | 45% | 0.7 | 0.4 | soon (1.4) | in its hollows |
| road asphalt | 35% | 0.5 | 1 | | |

A class darkens by its share of the wetness. A wet film over the ground shines by the classes' sheen
(GGX, roughness 0.45, 0.35 on asphalt, water's F0 0.02), reflecting the sky it faces: the cloud lit by the
city overhead, the haze and the moon's aureole about the horizon (`landReflection`), and the moon's own glint
through the cloud. Its strength is the moon disc's drawn radiance times its solid angle, far less than the
light the moon throws for the diffuse. Water stands where the ground's height lies below a level that rises
with the wetness and the classes' `stand`: their height maps plus a 3.2 m and an 11 m noise, on ground under
about 7 degrees, from a wetness of 0.3. Mud in a downpour is about 14% puddles, soil 6%; on the roads the wheel
paths' ruts take the water first. The puddles are smooth (roughness 0.04), a little darker beneath, and near
the camera the drops ring them (`ripples`, shared with the city's puddles). From about 0.5 m a pixel the
puddles fade into their share of the ground. Beside a freeway the five nearest lamps glint in the wet ground
as small spheres, their highlights kept broad (alpha at least 0.08), since their heads aren't drawn. The land
writes nothing for the screen-space reflections: it reflects its own sky, not the city's (`envReflection`),
which they replace.

A pixel shows one wet layer: the film giving way to the puddle by the puddle's share, which is nearly always 0 or 1,
so the highlight, the glints and the ripples are each worked out once. In a downpour the wet adds about 0.1 ms to
the terrain pass on dry ground near the camera and 0.25 ms on wet ground with puddles.

Snow lies on each class as `1 - (1 - s)^soon`, s the cover's snow weight, so soft ground whitens before rock;
against the ground's height, in soft ground's hollows first and on rock's and scree's tops.

### Grass (`src/grass`, `shaders/grass`)
Grass blades, built to `docs/procedural_grass_rendering_implementation.md` (the spec; the grass roadmap GR0-GR9). The
land's grass and the city's parks, fields and edge verge are drawn as curved, tapered blades in tufts, made on the GPU
every frame from world-fixed hashes. They blow in a shared wind, take the light and the rain as the ground under them
does, part where the player walks, and thin with distance into the ground's own colour with no front. The rules
say where grass grows, how thick, of which species, in which clumps and tufts. They are
written twice, as pure C (`src/grass/grass.c`) and as GLSL (`shaders/grass/rules.glsl`). The two copies take the same
float steps. Their shared constants are one header (`src/grass/grass_rules.h`), and each species' numbers are its
profile, an asset file (below).
- **Identity.** The world is cut into 8 m patches in the terrain's frame, never the camera's. Each species cuts a patch
  into a grid of root cells and puts one candidate root anywhere in each cell (stratified, so the grid leaves no
  peak in the roots' spectrum). A root is named by its cell's world index, so the same root always gives the same
  tuft.
- **Suitability.** It comes from the land's cover: the grass, and the mud at 0.7. It thins on slopes from 35 degrees
  to none by 46, under snow, and into the last 40 m before the city's ground. There is none on a road or its gravel.
- **Species.** Each root makes a weighted choice of species, never an interpolated id. Reeds grow in mud and right by
  the water, and meadow grows on the rest of the land. In the city, lawn grows where the grass is kept and rough
  where it isn't: a park (or a suburb's gardens) is mown unless it lies in squalor (kept from 1 at squalor 0.45 to 0 at 0.8, so a park in the
  poor fringe goes rough and one in between is a mix), and the fields and the edge verge are rough.
- **Clumps.** Clumps are Voronoi cells, 2-4 m across by species. Each gives its roots a height, a density, a lean, a
  stiffness and a tint. Some clumps are bare spots, and roots thin towards a clump's border. The clump lookup is
  warped by a smooth noise, so the clumps' lattice leaves no trace either.
- **Tufts.** A tuft has 4-10 blades by species. Each blade's offset, height, width, facing, lean, bend, phase and tint
  come from the root's id and the blade's index.

Density is set as effective blades per m² where every rule says yes: meadow 150, reeds 40, lawn 250, rough 120. A
species' density scale is worked out from its root grid, its mean tuft and its clumps' mean, so that blades/m² =
target × suitability × the species' share holds on average.

**Species profiles** (`assets/grass/<name>.json`, `src/grass/grass_species.h`, which documents every key). They are read at
run time; the GPU gets them in the frame's uniforms (`FrameUBO.grassSpecies`). A species whose file is missing or wrong
is left out (no root of it is kept), and the log says so once. `material_test` reads every file and refuses a missing
key or an out-of-range value. All keys are required.

| Species | Blades/m² | Roots a patch side | Tuft | Height (m) | Width | Lean, bend | Curl, taper | Segments full/mid/clump | Clumps (m) | Used |
|---|---|---|---|---|---|---|---|---|---|---|
| `meadow` | 150 | 48 | 5-9 | 0.35-0.65 | 0.020 | 0.25, 0.35 | 0.55, 0.8 | 5/3/2 | 2.7 | the land |
| `reeds` | 40 | 28 | 6-10 | 0.80-1.50 | 0.012 | 0.10, 0.20 | 0.8, 0.5 | 5/3/2 | 2 | mud, by water |
| `lawn` | 250 | 64 | 4-6 | 0.08-0.14 | 0.040 | 0.15, 0.25 | 0.3, 0.6 | 3/2/1 | 4 | the city's parks (GR6) |
| `rough` | 120 | 48 | 5-7 | 0.25-0.45 | 0.025 | 0.35, 0.45 | 0.5, 0.8 | 5/3/2 | 2.7 | fields, the verge (GR6) |

Width is a share of the height. Lean is in radians, and bend is a share of the height. Each file also gives its clumps'
bare chance, variation and edge thinning, a stiffness (GR5), an interaction response (GR8), the colours (root, tip, and
the driest clump's, with how far towards dry a clump can go), a fullness, and how it takes the light (GR7: how much
darker it is into the tuft, how much light passes through it, and its roughness dry). Blade colour is procedural;
there is no blade texture.

| Species | Root shade | Transmission | Roughness dry |
|---|---|---|---|
| `meadow` | 0.35 | 0.35 | 0.55 |
| `reeds` | 0.30 | 0.30 | 0.45 |
| `lawn` | 0.30 | 0.25 | 0.60 |
| `rough` | 0.35 | 0.35 | 0.55 |

`grass_test` checks the rules (ctest `grass_rules`):
- the density over wide areas matches that formula (within 0.6% for every species);
- nothing grows where the rules say nothing may, on made-up ground and on the real land round the eastern gate,
  roads included;
- the same roots and blades come back whatever order they are asked in, and clumps run on across patch sides;
- there is no peak in the roots' spectrum at the root grid's, the patches' or the clumps' frequencies (a 0.8
  jitter would give one about 100 times its level);
- clumps' heights differ (a lawn's less than a meadow's);
- the levels of detail keep the cover (to 1e-7) at every size on screen, with no width jumping and the ribbon fully
  morphed where it changes bucket; the end comes to 0 smoothly by the radius; each species' field gives cover, its
  albedo lies between its colours, the shaders' fit of it is within 3% (the test allows 6%), and the cap takes under 5% of its clump
  blades' width (lawn's 8%, for GR6).

`grass_test --gpu` (ctest `grass_rules_gpu`) runs the GLSL copy on the GPU over 65,536 random cases and compares
every answer with C's. `grass_test --density-map out.ppm [km [x z]]` draws the effective density over the land.
`--grass-debug suit|density|species|clump` paints the rules on the land in the game, unlit: suitability; density
with the kept roots as dots; species; clumps.

**The GPU path** (`src/render/grass_gpu.c`, `shaders/grass/prepare.comp`, `finish.comp`). Every frame the GPU
chooses, makes and draws the land's blades; the CPU does no per-blade work and never sees a count.
- **Prepare** runs one workgroup per 8 m patch in a 52 x 52 square round the camera. A patch is dropped if it is beyond
  200 m, if every species there would already have given way to the ground (below), if it is out of view (its heights bounded from
  its 9 x 9 metre points), or if nothing may grow anywhere in it. Each candidate root is first tested cheaply: whether
  even its species' tallest would be big enough on screen, and whether its species' and keeping's draws could win
  against the most the patch's bounds allow. Those that pass wait in a queue in shared memory, and the workgroup takes
  128 at a time for the dear part, with every thread busy (GR9: before, a far patch, where three roots in four are too
  small, ran each subgroup's dear part for its quarter; the mixed park's prepare fell from 0.30 to 0.18 ms, the bank's
  from 0.26 to 0.18). The roots kept are the same; only the order their blades are written in changes. Then each
  queued root is evaluated on the ground
  the terrain draws there: the clipmap's samples are read as `terrain.vert` reads them, with the morph into the parent
  level, and interpolated across the same triangle (`shaders/grass/surface.glsl`). The road near it comes from the
  road buffer (`terrain/road_lookup.glsl`).
- **Levels of detail** (`shaders/grass/lod.glsl`, C's `grass_lod`; spec 7). A kept root's level comes from its height's
  size on screen at its distance (distance, not depth, so turning doesn't change it; f_y from the frame, so any
  resolution). Each subgroup reserves room in each bucket with one atomic.

  | Root on screen | Bucket | Blades of a tuft of n |
  |---|---|---|
  | 18 px or more | full (5 segments) | all |
  | 12-18 px | full, morphing to mid's shape | n easing to ceil(n/2) |
  | 6-12 px | mid (3) | ceil(n/2), each n / ceil(n/2) wider |
  | 4-6 px | mid, morphing to clump's shape | down to 1; roots outside one cell in four narrow away |
  | under 4 px | clump (2) | 1 for one root in four, as wide as their 4 n blades (at most 0.8 of its height) |

  Every hand-off keeps the cover: a blade being dropped narrows to nothing by its stable index while those kept widen,
  so the widths over a root and its three neighbours add up to their 4 n blades' at every size. That is a fade with no
  dither: at every hand-off a blade is far under a pixel wide, so the MSAA samples it covers go with its width, and
  nothing writes `gl_SampleMask` or discards (early depth stays on). The segment count changes by a geomorph: across
  the band above each switch, every vertex moves to the same row of the next bucket's ribbon (its fewer segments,
  lerped), so at the switch nothing moves. The morph rides in the instance (4 bits).
- **The ground takes over** (`shaders/grass/field.glsl`). All of a species' blades narrow away as its typical root (its
  middle height, as short as the ground makes it) goes from 2.5 px to 1.5 px on screen, and from 170 m to the 200 m
  radius. The ground's pixel then shows the field. Each species' blades/m² times the cover one blade gives (`grass_field`,
  worked out in C from the blades as `blade.vert` shapes them: an area seen upright, by cot of the view's angle over the
  ground, and an area lying) is an optical depth tau. The blades hide 1 - exp(-tau) of the pixel, in their albedo seen
  through that much of the field: more and more their tops' colour as it thickens (the field in 12 layers by height,
  fit in the shaders as the mean albedo easing to the top's over a scale of tau). The ground under the blades still
  drawn takes 1 - exp(-tau of those gone), so through the hand-off the mean is the field's, and near the camera, where
  every blade is drawn, the ground is its own. Beyond the blades, and on the planet's patches, the land shows the
  field: the land's grass at range is now the blades' colour (darker than `land_grass`). The blades also take the
  land's large-scale variation at their root and its darkening in the rain (`terrain/macro.glsl`), as the ground does,
  so the two agree. With `--nograss` the ground stands for the blades everywhere.
- **Room.** Each bucket has its own room (full 192k, mid 512k, clump 256k blades: 30 MB a frame slot), so a far bucket
  never takes a near one's. `finish.comp` writes the three indirect draws and counts the blades each bucket wanted by
  2 m of distance. If they overflow the room, the next frame keeps only those nearer than the distance that fits 90%
  of it, so the far blades give way and a still view keeps the same ones. `--grass-cap N` shrinks the room to test this.
- **Draw.** One indexed indirect draw per bucket after the terrain, in the scene pass. All the ribbon topologies
  (1-7 segments: two triangles a segment, one at the tip) sit in one small index buffer. A bucket draws the most
  segments any species asks of it, and a species asking fewer folds its spare rows into its tip.
- **Blades** (`blade.vert`, spec 5.2-5.5). Each blade is a cubic Bézier ribbon from the root. It rises along the
  ground's normal, leaned towards its lean's direction, and its tip falls further over that way by its bend. The curl
  says whether the bend runs evenly up the blade or gathers near the tip. The control points are scaled about the root
  so the curve's length is the blade's height, so bending never stretches a blade. The width lies across the bend's
  plane (a blade folds over its face), twisted by up to 0.5 rad from its facing. It tapers as w0/2 (1 - t)^p to a point.
  The normal is the face's, turned to the camera's side for the whole blade and bent outward across the width by the
  fullness (shading only). The colour runs from root to tip and towards the dry colour by the blade's tint, which is
  mostly its clump's. It is lit in `blade.frag` (below: light and wet).
- **Wind** (`shaders/grass/wind.glsl`, spec 8). The wind is a steady breeze along the clouds' wind, plus `gustAt`'s
  gusts (the same 70 m field, drifting at about 6 m/s, that swings the cables and bends the plumes), plus a finer
  flutter (4 m and 2 m value noise running at 7-9 m/s) whose ripples cross a field as waves. Its direction veers by up
  to 0.35 rad. The fine layers sit on the grass patches' integer frame, so they hold anywhere on the planet. The wind
  at the root pushes the control points along the ground's plane, with the root held: P1 8%, P2 45% and the tip all of
  it. In a full wind the tip moves 0.55 of the height, over the species' stiffness and its clump's (packed in the
  instance), and never more than 0.9 of it. The length is kept to the height as before, so blades blow over and
  don't stretch. Each blade sways on top at its own phase and rate (faster when short and stiff); the sway fades
  out between 12 and 4 px tall, so the far field moves only with the wind's waves. Every bucket blows alike, so the
  geomorph's targets move with it. `--grass-debug wind` colours the blades and the land by the wind's strength. In
  the city the wind drops by up to 80% under cover and in a building's lee (spec 8.4): from the shelter map, what
  stands over the root, and anything upwind (2, 5 and 12 m) rising more than about a third of its distance. The land
  is open.
- **The city's grass** (GR6: `src/city/grass_city.c`, `shaders/grass/prepare_city.comp`). Chunk generation keeps the
  grass the blades grow on (`Mesh.grass`): the triangles of the parks', fields' and edge verge's ground, as the chunk
  draws them (draped on the ground), less the sites of the buildings standing on a farmstead's field (with 0.3 m
  round them), cut along the 8 m patches. A green lot's params carry whether blades grow there and how well it is
  kept (`city_grass_param`: a roof garden grows none). Each frame the renderer hands the GPU the patches within 200 m
  of the chunks it draws (`chunks_city_grass`: a record a patch of a chunk, at most 32 triangles, their heights
  camera-relative). `prepare_city.comp`, a workgroup a record, grows lawn and rough on them from the patch's own
  world-fixed root cells, so there is no seam where triangles meet and nothing crawls: each candidate root stands on
  the triangle it falls in (none, no root) at its height and normal, the rules are the city's, and the levels of
  detail, the end and the room are the land's (the same buckets). A city blade's chunk record rides beside its
  instance (`instChunk`). The blades are drawn with the scene's descriptor set beside their own, so a city blade is lit
  as the ground at its root is: the city's lamps, shopfronts and lobbies from its chunk's light table
  (`city/lighting.glsl`), the ambient, the signs' bounce and the city's haze. The blades aren't in the depth prepass;
  a blade takes the soft shadows the ray-traced shadows left for the ground at its root's pixel (if that pixel shows
  its chunk's ground at the root's distance), and traces no rays: a light the slots don't hold is unshadowed. The
  park's ground takes the field the blades leave where they give way (`grass/field_city.glsl`), as the land's does.
- **Light and wet** (GR7, spec 10; `blade.frag`). A blade has no light of its own. It takes the light the ground at its
  root takes: on the land the deck's glow, the moon and stars, and beside a freeway its lamps' pools; in the city the
  lamps, shopfronts, lobbies and flares of its chunk's light table, the ambient and the signs' bounce. Then, for each
  light with a direction (the moon, the freeway's lamps, the city's lights, through `city/lighting.glsl`'s
  `grassThinLight` hook, so the light loop runs once), it adds three things of its own:
  - its face: lit by its own normal's part across the ground added to the ground's normal, so a blade turned to a low
    lamp takes more of it and one turned away less, about the ground's mean over every way a blade faces;
  - the light through it, where the face seen is turned from the light (its species' transmission, more towards the
    thin tip, strongest looking towards the light): blades against a lamp;
  - a restrained GGX sheen on its own normal, widened where the normal turns across the pixel.
  All three fade out as the blade's root goes from 12 px to 4 px tall, so the field far off is the ground's and nothing
  fine sparkles there. A blade is darker into its tuft (1 - root shade (1 - t)^2), and the field's colour in C
  (`grass_field`) takes the same shade, so the hand-off to the ground still matches. The land's prepare pass gives each
  patch the freeway nearest its middle (`grass/patch_light.glsl`: where the middle lies on it, which way it runs), and a
  blade lights itself by that freeway's lamps as the ground beside it is lit (`terrain/freeway_light.glsl`, shared with
  `roads.glsl`); before GR7 the blades on a lit verge hid the lamps' pools.
  In the rain a blade darkens as the land's grass does (its `wet`), smooths (roughness x 0.45) and shines more (its
  sheen x 3, and the sky's reflection: the land's `wetHighlight`, the city's `envReflection`), wetter towards the tip.
  On the land it is as wet as the ground under the cloud; in the city as the streets, but dry where something stands
  over it (the shelter map). The park's ground darkens with the rain too. Colour varies by clump (its tint) and by the
  land's 1.6 km dry or lush hue and patches at the root, as the ground does.
- **The player's wake** (GR8, spec 9; `src/grass/grass_wake.c`, `shaders/grass/wake.glsl`). The grass parts where the
  player walks and closes up behind. The CPU keeps the path the feet took: the feet themselves (while on foot, not
  flying) and a point laid every 0.8 m walked, 31 in a ring, each with the real time it was laid (the shaders' clock
  may be held; the trail's isn't). Each frame the path goes to the GPU in the frame's uniforms, camera-relative, with
  each point's age and weight and the box it reaches. A blade whose root is within 0.6 m of the path bends away from
  its nearest point by (1 - r²)², up to 0.85 of its height times the species' `interaction` (meadow and rough 1,
  reeds 0.6, lawn 0.4), added to the wind's push through the same control points (the two held to 0.95 of the height,
  and the length kept, so a trodden blade lies over rather than stretching). It recovers from the moment the feet
  passed as a damped spring, e^(-0.9 a) (cos ω a + 0.9/ω sin ω a), ω 2 rad/s tuned ±15% by the blade's phase so a
  strip doesn't spring back in step: it swings about a quarter back past upright at 1.6 s and is within 1% by 5 s.
  The segments' pushes are summed and held to the largest's size, so a bend or crossing in the path doesn't push a
  blade twice. Only roots inside the path's box evaluate it; the legs reach roots up to 1.2 m below the feet and a
  bank up to 1.8 m above them. Nothing pops: a point is laid where the feet are, a point fades out over its last ranks
  in the ring (counted on smoothly from the feet) and its last 1.5 s of life before it is dropped, and feet more than
  5 m from the newest point (a teleport, landing from flight) start a new trail. `--grass-debug wake` colours the
  blades and the land by the push (blue none, orange to white pushed flat).
- The counters come back a frame slot late and the `--shot` log prints them: patches in range, in view and with
  grass; roots evaluated and kept; blades drawn per bucket, and those refused; triangles; and each land species'
  effective blades/m² over the ground it was evaluated on. `--grass-debug lod` colours the blades by
  bucket (full red, mid yellow, clump blue) and the land by the bucket a typical meadow root would take, greying as
  the ground takes over. `--grass-debug
  cull` colours the blades by patch and the land by its patch's state. `--grass-debug albedo` shows the blades, the
  land and the city's ground by their albedo alone (x 6, unlit, unhazed, darkened by the rain as they are), so the
  hand-off to the ground's field can be judged without the light.

**Cost** (GR9; RTX 4080 SUPER, 1600 x 900, MSAA x4; each pass the best of four interleaved 64-frame averages, `--rain 0
--time 0`). The budget is 1.5 ms of grass in the worst view, 0.25 ms of it prepare. The worst view is the meadow at walking
height, at 0.91 ms.

| View | Blades full / mid / clump | Triangles | Prepare ms | Draw ms | Grass ms |
|---|---|---|---|---|---|
| meadow (land, 1.7 m) | 127k / 272k / 130k | 2.90M | 0.19 | 0.72 | 0.91 |
| meadow40 (40 m up) | 0 / 235k / 140k | 1.60M | 0.16 | 0.40 | 0.56 |
| slope (15 degrees) | 110k / 266k / 118k | 2.68M | 0.18 | 0.63 | 0.81 |
| bank (meadow and reeds) | 75k / 135k / 47k | 1.50M | 0.18 | 0.38 | 0.56 |
| freeway (its lit verge) | 0 / 75k / 66k | 0.58M | 0.14 | 0.14 | 0.28 |
| over (150 m up) | 0 / 0 / 58k | 0.18M | 0.06 | 0.04 | 0.10 |
| overfw (150 m up) | 0 / 0 / 1k | 0.00M | 0.07 | 0.00 | 0.07 |
| park (rough, 1.7 m) | 63k / 169k / 34k | 1.52M | 0.18 | 0.49 | 0.67 |
| park40 | 0 / 82k / 47k | 0.55M | 0.15 | 0.20 | 0.35 |
| field | 63k / 143k / 20k | 1.35M | 0.17 | 0.37 | 0.54 |
| lawn (a mown park) | 13k / 50k / 25k | 0.45M | 0.21 | 0.10 | 0.31 |
| mixed (lawn and rough) | 42k / 115k / 25k | 1.03M | 0.18 | 0.31 | 0.49 |
| edge (a park's edge by the lamps) | 37k / 1k / 0 | 0.34M | 0.15 | 0.17 | 0.32 |
| verge | 12k / 2k / 0 | 0.13M | 0.09 | 0.05 | 0.14 |

The blades cast no shadows and aren't in the depth prepass, so there is no grass shadow pass. The prepass, the shadow
rays and the shadow filter take the same time with `--nograss`, to within ±0.06 ms with no consistent sign. The draw is
bound by its vertices and rasterising, not by its shading: the meadow draws in 0.73 ms with `--grass-debug lod`'s flat
colour. In the city the light loop adds about 0.06 ms. A mesh shader would set each blade up once rather than once a
vertex, but the vertex path fits the budget, so there is none. The 32-byte instances (17 MB a frame in the meadow) cost
about 0.05 ms of memory traffic, so they are left as they are. The log gives the meadow as 118 blades/m², its 150 times the
cover's suitability. `grass_test --gpu` also runs prepare and finish headless on a made-up clipmap. With every
root evaluated and every blade written, its blade counts equal C's `grass_keep` exactly over 4,096 m² for meadow, reeds
and mud, a slope and thin snow, with none on the city's ground or steep ground. The blades stand on the ground and inside
their patches. With too little room, the second frame keeps exactly the blades nearer than the distance set, within 90% of
the room, and sets the same distance again. `city_test` checks the city's grass round the park, field and verge: every
piece in its patch, on the green ground drawn there to 2 mm, none in a building's site, and all the green ground
covered where no building can stand; the grass is in its determinism checks and fingerprint (`grass`).

### Shadows (`src/render/rt.c`, `shaders/shadow_trace.comp`, `shaders/shadow_denoise.comp`)
Every light in a chunk's light table casts ray-traced shadows: street lamps, lit shopfronts, the lobbies' spill and the
arcologies' sodium lamps; so do the lobbies' ceilings, indoors. (An arcology's crown lights stand for the cold light falling down the canyon from its glazed
crown, a fill from far above rather than a light where they are placed, so they stay unshadowed: from their marked
points the galleries and bridges would black out the canyon.) They need a GPU with Vulkan ray queries (`VK_KHR_ray_query`); without one, or with
`--noshadows`, the city is lit as before.

- **Acceleration structures.** Each chunk layer that casts (the city, its lobbies and arcology interiors, its litter) gets a
  bottom-level structure built on the GPU straight from its pages in the geometry pool, through an index list of the
  triangles that cast (`city_casts_shadow`): glass, veils of light, puddles, contact shadows and the litter whose shape
  the vertex shader changes (soaked paper, stirred bags) are left out. It is built with compaction allowed and copied
  into a compacted one once its size is known; the lot live in one arena (about 30 MB round the spawn). A chunk has
  one while within `RT_RANGE` (580 m) of the camera, built in the frame it is uploaded so it never appears without its
  shadows, rebuilt from the kept index list if it comes back into range. Every frame a top-level structure is built over
  them at their camera-relative origins.
- **Nothing pops.** The top-level structure holds everything in range, wherever the camera looks, so a building behind
  you or beside the view still shadows what you see. The streamer also keeps resident every chunk within a light's reach
  (`SHADOW_REACH`, 34 m) of the frustum, so an occluder just off screen is there before the light it blocks comes into
  view.
- **Depth prepass.** The opaque city is drawn first into the scene's depth, with each pixel's normal and draw chunk
  (`prepass.frag`). What `city.frag` draws over only part of a pixel (the panes of glass over real lobbies, veils,
  puddles, litter's contact shadows) is left out. The scene pass loads the depth, so it shades each pixel about once,
  which pays for the shadows' lookups.
- **Rays** (`shadow_trace.comp`). For each pixel within `SHADOW_FAR` (450 m) the trace walks its chunk's light tile as
  `cityLights` does, ranks the lights by how much they light it (`lightImportance`: falloff, the lit side, and a rough
  mirror lobe so a lamp glinting in a wet street counts), keeps the eight most important, and traces one ray to each.
  Lights giving under 1% of the light there are too faint to show a shadow. Each ray goes to a point on the light's
  emitter, different at each pixel and in each frame: the diffuser under a lamp's head; for the lamp's spill all
  round, the pool of light on the street beneath it, which is what that light stands for (a facade above a lamp is lit
  by the street, not shadowed by the lamp's head); the whole pane of a shopfront or lobby.
- **Soft shadows** (`shadow_denoise.comp`). Where the previous frame (reprojected, matched by depth and by light) was
  fully lit or fully shadowed and this frame's ray agrees, that stands, which is most of the screen. Near a shadow's
  edge the pixel's neighbours on the same surface are searched for blocked rays, the blockers' distances give the
  penumbra's width, the visibility is averaged over a disc that size and blended into the history, so the shadow
  settles on the true soft one: sharp at a pole's foot, softening with distance from it, very soft from a shopfront.
- **Lobbies.** A lobby is lit by the panels in its ceiling (`shadeInterior`), not the light table, so its pixels
  (`PG_LOBBY` in the prepass, with their ceiling's height) trace the ceiling instead: four rays, one into each quarter
  of a cosine-weighted sky above the surface, which get through if they reach the ceiling or something high up (a
  gallery's underside, the top of a wall) and are blocked by furniture, planters, plants and the foot of a wall. They
  are filtered like any light's, under ids of their own (`CEIL_ID`), and their mean scales the panels' light, down to
  a fifth (`PANEL_FILL`) in full shadow, as what the lit room throws back.
- **An office floor being explored** (`PG_OFFICE`, `traceOffice`) has its own lights and its own glass for a sky: a ray to
  each of the six fittings that matter most at the pixel and two for how much of the glass it sees, all through the
  floor's own instances alone (`RT_MASK_OFFICE`).
- **The sky by day** (DL2 of the daylight roadmap). While the daylight under the deck is more than the night's fill,
  every pixel whose material takes the city's daylight (`PG_SKY` in the prepass, at any height, lights or none) also
  traces two rays cosine-weighted about its surface (`traceSky`). Of those going up, the share that meet nothing within
  `SKY_RANGE` (90 m) is the sky it sees; any meeting something within `SKY_NEAR` (1.5 m) count against its bounce.
  The counts ride in `raw.x`'s spare bits, so no target is added. The filter (`skyFilter`) averages them with eight
  neighbours on the same surface over a disc 1.2 m across (four once the pixel has a history) and blends them into the
  history at 0.12, rounding to the bits with a dither so the slow blend never sticks; the result rides in `vis.w`'s
  spare bits (`SH_SKY`). `ambientLight` reads it (`skyFromVis`, a neighbour's at an edge sample 0 missed) and fades it
  to `cityOpen` from `SHADOW_FADE` to `SHADOW_FAR` and through the twilight. About 0.3 ms by day at the capture views
  (RTX 4080 SUPER, 1600 x 900, MSAA x4), none at night.
- **The sun's side by day** (DL3). The same pixels give slot 0 to the daylight's directional light (`SUN_ID`;
  `traceSun`) and the lamps the other seven: one ray a pixel to a point in its cone, from the side of the surface it
  lights. The deck's bright side counts as reached past `SKY_RANGE`, as the sky does (at 35 degrees and up, the
  towers within a couple of hundred metres would shade nearly every street); a clear sun's blockers count to
  `SUN_RANGE` (200 m). The penumbra is the cone's spread over the blocker's distance, so the filter softens it like
  any light's: wide, soft edges under the deck, a sun's sharp ones over it. `daySunVis` reads the slot (a
  neighbour's at an edge, else the sky's share it sees, which is all it gets past `SHADOW_FAR`). About 0.2-0.3 ms by
  day on top of the sky's, mostly in the filter; none at night.
- **Lookup.** `cityLights` takes each light's visibility from those eight slots when they were made for this
  fragment's surface (same draw chunk, same depth). Anything else bright enough to matter, on a surface the prepass
  didn't see (an edge that misses sample 0) or beyond the eight, gets a hard shadow ray traced in the fragment shader.
  Shadows fade out from `SHADOW_FADE` (350 m) to `SHADOW_FAR`, deep in the haze.
- **The land.** The terrain's clipmap levels near the camera are in the top-level structure too
  (`src/render/terrain_rt.c`, refit in place as the windows move), so hills, cuttings and embankments shadow the lamps.
  Under the city's own streets (and under a finer level's window) their copy is sunk 50 m, out of the rays' way.
  And the land beside the city takes their light (`shaders/terrain/land_lights.glsl`): each frame a grid of chunk cells
  round the camera, in the frame's uniforms, gives each cell's chunk record and the box its table's lights reach; a
  point of land takes the table of the first chunk whose lights reach it (its own cell's, then the three beside it).
  The land's tiles within `SHADOW_FAR` that such lights reach are drawn into the prepass after the city
  (`terrain_pre.frag`) with that chunk, so the trace and the filter serve them as any of the city's surfaces;
  `terrain.frag` walks the table with `cityLights`, and the land's grass takes the same light at its root. Chunks out
  of view get a record of their own, so the lamps behind the camera light the land before it. The land past the built
  edge is drawn as land, not as the city's stand-in (the urban weight stays 1 for up to a town's width there): the
  cover's last byte says where the city's own ground lies (`plan_city_ground`).
- **The moon** (`shaders/terrain/dir_shadow.glsl`). The moon is a directional light (`frame.dirLight`), and its
  shadows come from one function, `dirShadow`, so a sun would be a second direction through it. Near the camera a
  hard ray goes through the top-level structure (the terrain's levels, `RT_MASK_TERRAIN`) out to the coarsest level
  in it, about 1 km; from there it marches through the clipmap's heights, a coarser level as it goes, with the
  planet's drop under the ray, and stops above the highest ground. Each level's 16 x 16 sample blocks carry their
  highest ground (`frame.terrainBlocks`), so the march jumps over a block it clears. Its visibility is the least
  clearance against the moon's disc, which gives the shadow a penumbra and hides the steps. It fades out towards the
  clipmap's edge; the planet's patches beyond cast nothing. The land and its roads take it (`terrain.frag`), the
  land's grass once per blade at its root (`prepare.comp`, the march alone). Under the cities' cloud the moonlight
  is scattered and casts no shadow, so nothing is traced there.
- **The caves.** Every drawn cave brick has its own bottom-level structure (`src/render/cave_gpu.c`), built once from
  the caves' pool, under `RT_MASK_CAVE`. The terrain's levels that hold a mouth's hole and the bricks at a mouth are
  not opaque: the caves' moon rays (`cave.frag`, `dirShadowOr` with `DIR_SHADOW_CAVES`) pass the ground where the
  hole cuts it and the rock outside the drawn surface, so moonlight falls through a mouth as far as the moon is
  seen, and never round a corner. The lamps' rays (`RT_MASK_LAMPS`) and the land's leave the caves out and take
  everything as opaque.
- **A/B.** `NEONCITY_TERRAIN_RT=0`, `NEONCITY_MOON_SHADOWS=0` and `NEONCITY_CAVE_RT=0` leave out the terrain's
  structures, the moon's shadows and the caves' structures; F10 shows the moon's light on the land and in the caves
  with its shadowed share in red.

On an RTX 4080 SUPER at 1600x900 with 4x MSAA, at the spawn point, shadows cost about 1.5 ms: the prepass 0.35, the
rays 0.6, the filter 0.5 and the structures' upkeep 0.1; the scene pass is no slower, since the prepass saves it as
much as the lookups cost. (Measured again on 2026-11-09: the prepass 0.45, the rays 0.6, the filter 0.7.) Out in the land the terrain's ray tracing
costs about 0.3 ms flying over the mountains (the moon's march in the terrain and the grass), and 0.45 ms at worst
just inside a cave's mouth looking out.

### Interior mapping (`shaders/city.frag`)
Facades are single quads. For each window cell the fragment shader traces the view ray
through a virtual room box behind the glass and shades whichever surface it hits first:
back wall, side walls, floor or ceiling. Each room has its own ceiling light panel and
lighting falloff, at an ordinary colour temperature (`kelvin`, 2700-6500 K). Homes lean warm
and offices lean neutral to cool. Some dark rooms have the television on instead: the only
light is the screen on the back wall and the flickering glow it throws into the room, which
cuts to a new scene every few seconds. Extra depth layers add furniture silhouettes and
occasional people walking across the room, plus blinds and curtains. Ground-floor shops use
the same trace with shelving and stock on their walls. Glass tints what passes through it
(faintly green clear glass, or the building's blue, grey or bronze), and mixes the interior
with a Fresnel reflection. Window bays are
stretched so each face ends on a whole bay. The bay wrapping a corner is keyed as the first
bay of the next face, so both windows of a corner room, or both fronts of a corner shop, show
the same space. Corner rooms and corner shops get their own trace. Each is the same box from
either face: this face's corner bay wide and the neighbouring face's corner bay deep. Its side
wall carries the neighbouring window, and a ray reaching that glass passes out of the building.
The real scene beyond isn't available to the shader, so the view through is modelled from the
window's height: a lamp-lit street below, a facade across it with lit shopfronts and windows,
and haze over the distance. Blinds and curtains cover both windows, and the furniture is a traced
desk in the inner corner, so the room reads consistently from both sides.
To avoid shimmer at a distance, the shader drops to a box-filtered window glow per room and
then to an analytic average over the whole facade.

A share of the office towers' floors behind curtain walls and ribbon windows (`--impostors [SHARE]`,
default 0.4; F8 toggles them) shows a deep open-plan floor instead: a module baked offline by
`tools/interior_bake` (`assets/interiors/`, `src/render/interiors.c`), seen through every
window of the floor at once. Each module stores 50 views of the floor, each with three depth
layers, and the facade shader marches the three views nearest the eye's direction and blends
them (`shaders/city/impostors.glsl`, `impostor.glsl`). On nearly every plate the floor is laid out from
modules as tiles round the tower's core, the same from every side (baking, below); L, T, U, cross and courtyard
plates are cut into rectangles with a wall between. On the few left (stretched round ones, the narrowest wings) the facade's vertices carry the depth of the floor plate behind them, and each floor takes one
module that suits it: a through module stretched so its far glass is the far face, or a core module where the
plate has room for a core. Spans of bays restart and flip the tile, and a ray that reaches the building's side or far glass shows the view
out. Blinds, film, frames and the glass's reflection are drawn over it as on any window, and from mid
distance the floor glows with each bay's baked mean, settling to the tower's average further off.
Within about 30 m of the eye a finer bake takes over (`<module>.near.*`, 32 texels a metre): a pass
every 16 frames counts which modules are on show nearby, and the ten most wanted stream in on a
thread and over a few frames, so nothing hitches. The modules are twelve floors and 61 tiles from a generator
(`src/office/floor_gen.c`, checked by the `office_rules` test): a column grid, bands of
desks, glass rooms, lounges and filing, in five styles, eight to 32 m deep, through to far glass or
up to a core. They are path traced with full global illumination from their own lamps, pendants and
screens (`shaders/interior/pathtrace.glsl`, checked by `bake_test`), and from what lies outside, each
in a colour of the place they land. See `docs/interior-impostors.md`.

#### The office floor you can walk on (`src/office/floor_build.c`, `src/app/office_floor.c`)
`--interior X Z FLOOR` builds one whole floor of a tower from the tiles its impostor is drawn from, in the same places,
as modules of the instanced kit: the furniture of `assets/models/office_*.glb` and boxes, panes and wedges for the rest.
It takes 0.1 to 1.4 ms for up to 2,800 parts. `interior_bake --parts` holds it against the baked scenes piece by piece, and
`interior_lab floors` checks whole floors, walking one in ten from the lifts to every seat. Pieces with no text are
mirrored where the impostor shows them mirrored (the kit turns their front face); print is always the right way round.

Each floor has one ceiling and one floor covering throughout (`src/core/office_finish.h`): a suspended ceiling with the lights
set in its tiles, or the slab with its services and the lights on trunking the planner routes; carpet, one of three, or polished
concrete. The bakes have a plain grey floor and all their services over the line a ceiling would hang at, so one bake
does for every finish: the engine lays them (`shaders/city/finish.glsl`), on the impostor and underfoot alike.

Its lit fittings are in a table of their own in the light buffer (`src/office/floor_light.c`, `shaders/office_light.glsl`):
2.5 m cells, each with the lights that reach it, in lumens on the bakes' scale. `shaders/city/office.glsl` lights the floor
with them and wears its finishes. All the rest of its light, what its surfaces send on and what the city sends in by the glass, is from
probes that gather it by tracing rays round the floor and the lifts' cars (`src/render/probe_gpu.c`, `shaders/probe/`); without ray tracing it is one value a cell.
See `docs/explorable-interiors-target.md`, "The floor in the game" and "The bounced light".

Lifts take you there from the lobby (`src/app/lifts.c`): E at the doors calls the car, E in it presses the floor's button you are looking at.
The car moves up its shaft with you in it, and the ride is the loading: the floor is laid out by a worker and the city streamed for where you will stand
while the doors are shut, and they open when it is all there. `--lift X Z FLOOR` makes that trip, on to another floor, to the first again and back, by script,
and says what each ride waited for. See the same document, "The lifts".

Its windows are the facade's from inside, bay for bay, with their film and blinds, and the city through them is the live one.
While a floor is drawn, the kit's glass has a pass of its own after the clouds (`src/render/office_gpu.c`,
`shaders/city/office_glass.glsl`): it tints the finished scene, bends it through rain, and mirrors the room from a cube drawn round the
eye a face a frame. The city is culled to the windows. See the same document, "The glass and the city outside".

#### Interior impostors: baking (`tools/interior_bake`)
The floors' generator is shared with the game (`src/office`, since EI1a of the explorable interiors): the
planner (`floor_gen.c`), the kit (`kit.c`, `furniture.c`) and the scene a plan becomes (`floor_scene.c`,
`office_scene.h`). It is built once without `/fp:fast` (`neoncity_office`) and both the baker and the game link
those objects, so the game plans every module to the bit as it was baked; `interior_bake --check` checks it. The
game never runs the baker.

Whole floors are assembled from those modules placed as tiles (`src/office/floor_tiles.c`), by rules the CPU and
the shaders share (`src/office/tile_rules.h`): a ring of office round a core, the same from every side of the
building. The core stands in the middle, off it, against a face or in a corner, the same on every floor of a tower
(`src/gen/building_core.c`); the glass it stands against is black. The facades draw every rectangular floor so, its corners square or cut: each tile is baked from every side it is seen by (`<tile>`,
`<tile>.left`, `<tile>.right`, `<tile>.back`) and in each light state, and a ray goes on from tile to tile to the far glass (`tilesTrace`,
`shaders/city/impostors.glsl`). `NEONCITY_TILES=0` draws them the old way, to compare. See
`docs/explorable-interiors-target.md`, "The tiled floor", "Where the core stands" and "Drawn from tiles".

`assets/interiors/catalogue.json` is the list of modules and what each is made from: bays, bay width,
depth, floor height, core, style, light state and seed. It is the only hand-written file in that folder.
One command makes the rest:

```
build/interior_bake --catalogue             # bake both tiers of whatever changed
build/interior_bake --catalogue --dry-run   # say what that would be
build/interior_bake --check                 # validate the files against the catalogue (no GPU)
```

Each sidecar records a hash of the bake's inputs: the scene as generated (so the floor code, the models
and the textures), the module's inputs and the settings. A module bakes again when that hash changes.
The code that traces and encodes isn't in the hash: change `BAKER_VERSION` in `bake.h` when it changes a
bake's result. A bake that stops carries on from where it stopped when run again. The same inputs on the
same GPU and driver give the same bytes.

**How long.** About 9 h 30 min on an RTX 4080 SUPER for all 252 tiers (56 modules, their sides, in every
light state), so run it overnight, and 4.1 GB, all in Git LFS. Every version of those files counts against
the LFS quota, so look the bakes over in the game first, and commit re-bakes at the end of a piece of work,
not as you go. `--only <name>` takes one module, and
`--spp 64 --ext-spp 64 --out <dir>` makes a quick draft elsewhere. `--scene <name> --out <dir> --preview p.png`
bakes a single floor and writes pictures of it.

**Models.** The furniture in `assets_src/interiors` is used by the bake alone, and never loaded by the game:
glTF 2.0 binary, metres, y up, front +z, standing on y = 0, with full PBR textures embedded and no polygon
limit. `tools/interior_models.py pack` makes them from the originals, and its `check` reports stance and
leaks. Changing one re-bakes every module that uses it. Needs: the Vulkan SDK, a GPU with ray queries, and
`git lfs pull` for the sources.

### Streets and light
Each carriageway is one quad, trimmed at its junctions and clipped to the chunk, over a plain
asphalt base that fills the junctions. Its UVs run across and along the road. From those,
the shader draws lane markings, crosswalks and stop lines at each end. Sidewalks and lots
are the block's own polygons, raised on kerbs with a kerb-stone edge, and the paving runs
with the block's grain.

Where each crosswalk meets a sidewalk there is a drop kerb (`city_block_drops`, `emit_drop`).
Across the width of the crossing the kerb is lowered to 1 cm above the road. Behind it the
paving slopes back up to the sidewalk over 1.5 m (about 1:11), between vertical kerb-stone
sides topped with kerb stones. Two rows of tactile slabs are laid at the foot of the slope.
They are concrete, 0.4 m square, each set with 7 x 7 raised steel studs (`tactileStuds`,
shaded with parallax like the road paint), and only whole slabs are laid. A drop kerb is a
rectangle along its kerb, cut back so it keeps clear of any other kerb. Where two come
together at a corner they lower the whole corner between them: each takes the side nearer
its own kerb, and their slopes meet in a valley with no wall between. Water collects in the
gutter in front of each drop kerb and creeps up the foot of its slope, further in heavier
rain. Street lamps stay out of the way, and walking and litter follow the slope.

Street lamps are real geometry, spaced evenly along each
carriageway and skipping side-street mouths. About one in 80 is failing (`lamp_fault`,
`lampState`). It is either dead, dim and reddened, or cycling as a worn sodium lamp does:
running, sputtering, going out, then restriking with a red glow that warms back to orange.
Its head, the light it casts, its reflections and its halo in the rain all follow the
fault together.

Overhead cables hang across the streets, more of them in denser districts. Crossings run from
facade to facade, singly or in loose bundles of two or three, mostly at 6–15 m and now and
then high between towers. Lamps are linked to the next lamp along the sidewalk, and some
have a feeder line climbing to the wall behind them. The alleys and courtyards between
buildings are thicker with them: from stations along every low wall, cables are cast at
a skew to whatever wall faces across the gap, so they criss-cross overhead. They count
only where the gap lies inside the block's lot, never over a street.

Each cable is a parabolic sag of thin beams. Its ends are found by casting horizontally
into the building graphs, so every cable ends on a wall, and never on glass. Each end slides
along the wall it hit to the nearest spot the facade shader draws solid, following the
shader's own window rhythm. That can be the band between two rows of windows, the pier
between two bays (a curtain wall's spandrels and mullions count), or on the ground floor the
pier between two shopfronts or a lobby mullion. Ends keep clear of door canopies and of the
neon in the lower windows. Glass cladding with windows punched in it takes no cables above
the ground floor. Alleys are stricter, because there a cable runs close along the walls near
its ends. Both ends need 0.3 m of solid wall either side and 0.15 m above and below, since a
skewed cable drifts sideways but leaves the wall near level. That rules out lobby and
curtain-wall mullions, but a curtain wall's spandrels still count. Wherever the cable passes
within 0.35 m of a wall, sag included, it must be in front of solid facade. Crossings hang
from 5.5 m but never sag below 5 m, and never pass a lamp below its head; alley cables never
sag below 3.4 m. Stations are spaced by streams seeded from the road or wall alone, so a
cable comes out the same from whichever chunk builds it.

Cables sway when a gust passes (`cableSway` in `city.vert`; `gustAt` in `common.glsl`, which the stacks' plumes feel too). Each one swings about the line
between its ends, so a taut cable barely stirs, and like a pendulum it swings slower the
slacker it hangs. Gusts are a slow noise field blowing across the city with the cloud deck's
wind. They come only occasionally, cables near each other feel the same gust together, and
cables running across the wind take it most.

Lights are not evaluated one by one. Every lamp and lit shopfront near a chunk goes into a
small light table, cut into 4x4 tiles over the chunk's bounds, and each fragment walks only
its own tile. The table is built from the same plan as the geometry. Light pools therefore
sit exactly under the lamp heads, and the coloured spill from each lit shopfront matches the
storefront itself: the shader and the generator use the same hash for which 6 m shop bay is
open.

**By day** (DN6 of the day/night roadmap) the city takes the daylight its cloud lets through. Every surface's
light all round (`ambientLight`, `cityAmbient` in `common.glsl`, which the proxies share) is the night's faint
fill and the daylight (`cityDaylight`). The daylight is the land's (`landDaylight`): the sun and the sky on level
ground, under the deck only `deckThrough` of it (0.14% where the cover is whole: a storm's gloom, DL1, eased in DL3), spread over the
deck's underside, in the sooty deck's cool green-grey (`deckTint`,
`deckLight`: luminance-neutral, so the sodium and the neon read warm against it). The cover is the fragment's own (`skyCover`: the cities' cloud
over it, none where it stands up out of the deck), so a tower over the deck is in the sun. The deck glows brighter
on the sun's side (DL3: `daySun` in `common.glsl`): 45% of what gets through (`DECK_SUN_SHARE`, none once the sun
has set) comes from a 20-degree cone 0.6 of the way from straight up towards the sun, never lower than 35 degrees,
and the rest is the even overcast. Blended with a clear sky's own sun by how bright each is, that is one light,
which `cityLights` adds (`addDaySun`: Lambert, a GGX lobe widened by the cone, the relief's own shadows) with its
traced shadow (see Shadows); the lights' debug view leaves it out, and indoors (an arcology's floor, a lobby's room)
and the land go without it. The deck's underside seen from below (`clouds.comp`, `deckSunGlow`) and the
reflections' day sky are brighter towards it to match. A surface sees only
part of the sky, and what it doesn't see comes back off the streets and facades round it (`CITY_BOUNCE`, 15% of
the light on them). Within `SHADOW_FAR` that part is ray-traced (DL2: `traceSky` in `shadow_trace.comp`, two
cosine-weighted rays a pixel, a ray that goes up and meets nothing within 90 m reaching the sky, filtered and
accumulated in `shadow_denoise.comp`; see Shadows), so a street's floor among the towers sees a fifth to a half of
the sky, the walls down there under a fifth, rooftops and open ground most of it, and the underside of an awning,
a vault or a colonnade none. The bounce falls with it, as
the square root of the traced share against the street's old estimate, and further where something shuts the
surface in within 1.5 m (`cityOpenHere` in `city/lighting.glsl`). Beyond that, on the proxies and impostors, and
before the twilight's daylight is worth tracing, an estimate stands in (`cityOpen`: 0.4-0.55 at street level, a
wall less than a pavement, all of it from 90 m up).
The reflections' fallback (`envReflection`) has the day's sky round the camera (`daySky`: the clear sky's L1
radiance, the deck's even grey under it), the facades across under it and the street. The light through a window
into a dark room or an impostor's office, a lobby's skylight and an arcology's glazed crown take the overcast's
mean radiance (`dayOvercast`); the lobbies take the day through their glass as they took the night's fill; the
plumes are lit from above by it. Down among the towers the air takes less of the day (DL4: `eyeClear`,
`eyeAirDaylight` in `common.glsl`, 0.45 of it in a city's streets, all of it from 90 m up or outside the city): the
haze, the smog's sun-and-sky part and the day's rain mist darken with the street instead of standing as a grey
wash, and the reflections show the day's sky only where they look up steeply (or the eye is clear), the facades
below that. LED signage turns up by day (`signDayGain`, `SIGN_DAY_GAIN` 2.3 once the sun is up: neon, screens,
LED strips and the mist's sign glow) so it blooms as at night; the lamps, shopfronts, lobbies, lit rooms and
vendors' lights keep their levels. The sky behind thin poles and cables is drawn dimmed under the deck
(`skyUnderDeck` in `sky.frag`, undone over pure sky in `clouds.comp`) so their antialiased edges don't speckle (DL5).
Hours are the city's clock (below). At noon under the deck the street meters 3.6-4.5 and is shown at 4.8-5.1
(`KEY_GLOOM`, Light and exposure): a storm-lit day shown about a stop under its meter, as the night is, so the
lamps' pools, the neon and the lit windows carry it. With the sun at 4 degrees it is a dusk under the lamps; in
civil twilight the night. The night is unchanged by the daylight work (DL0-DL5: the same EVs, frames within
run-to-run noise).

**The city's clock** (DN7). The windows keep the local mean solar time at the camera's longitude and the day of
the week there (`frame.clock`, from the world's UTC clock; a settlement spans a few minutes of it). A building's
share of lit rooms (`litFrac`) is scaled by the hour (`cityHours`, `cityLitFrac` in `common.glsl`): offices
(`tintSel` 0.5 and over) fill from 07:00, are nearly all lit through the working day, and empty through the
evening to the night's few left on; homes light up from 17:00, a little at breakfast, and are dimmest at 03:00;
weekends keep offices mostly dark and homes up later. The same factor drives the far term, the proxies, the
impostors' own floor lights and the arcologies' homes and offices, and as the hour moves each room or floor
switches on its own hash, one at a time. The open-plan floors' baked light states move with it
(`officeStates`): after hours by night, the cleaners' (every panel on, standing for the working day) through
the day, the late shift and the cleaners in the evening. Every table is 1 (the old split) at a weekday's
18:00-19:00, so the captures' evening (`SKY_CAPTURE_UTC`, 18:57 on a Wednesday in Los Angeles) is the night it
was. The street lamps have photocells (`lampState`, `gLampDay = lampDaylight(cover)`): under the cities' deck
(cover over half) they burn all day; past it each goes off at its own level, 10-40 lux of daylight, so they go
out one by one at dawn and come on through dusk; a freeway's lamps switch together on one circuit
(`freewayLampsOn`, 20-25 lux). Signs, adverts, shopfronts and lobbies keep the night's hours.

### Litter (`src/city/litter.c`)
Rubbish lies still, so it isn't a particle system. Each item is ordinary geometry in a third,
near-only layer of chunk meshes, streamed within `LITTER_DISTANCE` (120 m) and generated, like
everything else, as a pure function of the plan. The CPU does nothing per frame.

- **Kinds:** newspapers, flyers, till receipts and wrappers, flattened cardboard, balls of paper,
  drinks cans (standing, lying or crushed), bottles, takeaway cups, noodle and pizza boxes,
  polystyrene clamshells, cigarette packets, cigarette butts, carrier bags and bin bags. Sheets
  are crumpled grids with a curling corner; cans, bottles, cups and butts are lathed; bags are
  lumpy ellipsoids, a bin bag with its neck tied. Print, labels and brands are shaded from the
  item's seed. Volumetric items stand in a contact shadow that covers part of each pixel's
  samples, as the lobby glass does (`litterShadow`, like `paneCoverage`).
- **Where it lies:** along the gutters, in the run-off; at the kerb line and the building line,
  drifted into heaps against the walls in squalid streets; round lamp posts; butts where office
  workers smoke beside the entrance; bin bags piled by service doors and loading bays and, in
  poorer streets, out on the kerb; scattered over alleys and courtyards (most at the foot of the
  walls), parks, and the carriageway, run flat. Every kerb edge, door, lamp and 2.5 m cell of
  ground has its own random stream, and an item belongs to the chunk it lies in.
- **How much:** each block has a squalor (`city_squalor`) from its zone (industrial land and the
  estates start dirtier than the cores and parks, and industrial land counts as poorer than the
  district round it) and the district's affluence
  (`plan_affluence`: highest near the regional cores, with whole districts and neighbourhoods
  better or worse off). Rubbish grows with the square of squalor, so every street has a little
  and the poorest have several times as much.
- **Fine debris:** what is too small and too plentiful to be geometry the ground shader draws
  (`debris`): flecks of paper and wrappers, dead leaves, grit and cigarette ends, thickest in
  the gutter, flattened chewing gum on the sidewalks, and grimy stains, all from the squalor the
  paving and carriageways carry. One cell lookup per pixel; flecks fade out before they shrink
  below a pixel.
- **Rain:** the vertex shader (`litter` in `city.vert`) reads the shelter map at each item.
  Whatever lies in the open is soaked, and whatever lies in the gutter's run-off is soaked
  whatever the weather. Soaked paper, card and carrier bags slump flat to the ground, and
  paper soaks from its edges in patches, turning darker, duller and glossy, its creases
  catching the lamps. Plastic, glass and metal turn glossier and bead with drops. Under
  arcades, canopies and void decks things stay dry, and dry paper and bags stir in the
  cables' gusts: sheets flap at their edges and creep downwind, and bags billow.
- **Cost:** each item shrinks into its anchor before its own fade distance, from 16 m for a
  butt to 116 m for a bin bag, so nothing small is drawn far off and nothing pops. The layer
  averages about 34,000 vertices per chunk (some 11,000 in the well-off centre round the
  spawn, up to a 180,000 cap in the worst slums). Measured on an RTX 4080 SUPER at 1600x900,
  neither the layer nor the debris shading showed a cost above run-to-run noise (about 0.1 ms).

### Graffiti (`graffitiBand` in `shaders/city/surface.glsl`)
Tags, throw-ups and stencilled faces sprayed over the walls. There's no geometry: the shaders
paint them into a surface's albedo, so whatever relief the surface has (brick's or tile's joints, a
shutter's slats) lights the paint too.

- **The pieces:** 96, in one atlas (`assets/materials/graffiti.json`, 12 x 8 square cells), its
  alpha the paint's coverage. `tools/graffiti_pack.py` makes it from a contact sheet of two 8 x 6
  grids: it clears what a neighbouring piece or a grid line left in each cell, remaps the alpha of
  the grid cut from a pale ground, crops and centres each piece in its cell, and fills the colour
  under the clear parts from the nearest paint so mips don't bleed.
- **What's painted:** brick, tile and stone walls (palettes 1, 3 and 5) from the street up to the
  2nd floor; shut shutters (shopfronts, loading bays, arcology stalls) and blacked-out lobby glass (a
  room or core behind it) at street level, whatever the wall. Never floors, clear glass, metal fences,
  or concrete, metal, glass or bronze walls.
- **Where:** in bands of 3 m spots along each face, each spot painted or not by its own hash. At
  street level, between 0.2 and 2.7 m, two rows of spots, the second offset half a spot and
  sprayed over the first. Then the 1st floor's spandrel (from above the shopfronts' windows to the
  1st floor's sills) at three tenths of that, and the 2nd's at a tenth. Each piece is as big as fits
  its band and spot (0.7-2.1 m), turned up to 12 degrees either way, and the older ones faded.
- **How much:** from the district's affluence, as the litter's (`city_graffiti` in
  `src/city/litter.c`: none to speak of in the wealthiest districts, 80% of street-level spots in
  the poorest, and the squalid border as poor as the worst). Each chunk carries it at its corners
  (`ChunkGPU.info[3]`), and the shader interpolates it across the chunk.
- `city_test --graffiti` counts the chunks round the spawn by how much they carry and prints
  `--cam` views from open street of brick, tile and stone walls in the poorest and the wealthiest,
  of loading bays, and of blacked-out glass.

### Street furniture (`src/city/props.c`)
Bins, bollards, post boxes, crossing signals, dumpsters and air-conditioning condensers are
models (`assets/models/`; see Models below), set down whole in a fifth near-only layer of chunk meshes, streamed
within `PROPS_DISTANCE` (220 m) and lit, like the litter, by their chunk's light table. Where
each stands is a pure function of the plan:

- **Along the kerbs:** litter bins (every 45-50 m or so in the cores and centres, sparser in the
  estates and on industrial land), now and then a post box on its post, and in the cores and
  centres rows of three to six bollards. Each keeps 3 m off the corners, clear of the crossings'
  dropped kerbs and the lamp posts, and leaves 1.5 m of sidewalk clear behind it.
- **At the crossings:** every crossing of an arterial or a boulevard, and half the local ones,
  has a signal pole just beyond its dropped kerb, on the side away from the corner: the
  push-button unit at waist height facing the crossing, and at its head the red hand and green
  man facing across the road to the far kerb. Both kerbs of a crossing share its seed, so their
  signals change together (`signalLamps` in `shaders/city/props.glsl`). In the cores and centres
  a bollard stands at each side of the dropped kerb.
- **In the back alleys and yards:** dumpsters with their backs to a wall, beside the service
  doors and along the walls that face into the lot, at least 2.5 m in from the sidewalk. None
  stands in a door's way, and each leaves 2.6 m clear in front of it, so two facing each other
  across an alley still leave 1.5 m between them.
- **On the walls:** condensers at the windows the facade shader draws (the same bays, floors,
  sills and plant floors, from the building's seed), on the walk-ups, shophouses and estate
  blocks: hung on a pair of steel brackets under a sill, or sat on the sill in front of the
  lower part of the window. Mostly on the walls facing the lot; on the estates' street fronts
  too. Never on curtain walls or slit windows, nor where another section or a neighbour stands.

Each source (a kerb edge, a crossing, a building) keeps its own pieces apart, and sources can't
meet, so a piece comes out the same whichever chunk asks; it belongs to the chunk it stands in.
What stands on the ground collides (`city_layout`), and the litter lies clear of it.
`city_test` checks that no two pieces overlap, that every signal faces the road and that
nothing closes the way past a dumpster; `city_test --props` prints `--cam` views of a few of
each kind near the spawn. The layer averages about 49,000 vertices a chunk (130,000 at most).

### Street vendors (`src/gen/vendor.c`, `src/gen/noodle_bar.c`)
Street food, after `docs/street-vendor-generation.md` and the vendor roadmap (`~/.claude/plans/street-vendors.md`:
SV0-SV3, then the rework, NB0-NB8 and SF1-SF6). Every vendor is a food bar built in detail on the procedural
modelling kit (below): twelve trades, four forms, in the streets, built into buildings and in the arcologies, open
by the clock. No people yet, anywhere (the user's call).

- **Room for them** (`src/city/lots.c`, `city_block_spaces`): in the centres' poorer and middling districts
  about one block in six has a market lane (an alley across it widened to 7-10 m), one in six or seven a hawker
  frontage (its row set back 4-7 m behind a paved apron) and one in ten a pocket market (a plot left unbuilt);
  in the wealthy cores one block in five has a lunch plaza (an office tower set back 8-16 m behind its
  forecourt). These are paved as the sidewalks are. The choices are hashes of the block, so a block with none
  keeps its buildings. About two in three market lanes whose sides are mostly building are roofed by a riveted
  steel **vault** sprung from the buildings' first floors (`src/gen/vault.c`).
- **Sites** (`src/city/vendor_sites.c`, `vendor_sites.h`): rows along each space (down both sides of a lane, across
  a pocket market's aisles, at a forecourt's sides, a few on an apron), round a court (the largest open yard behind a
  block's buildings that a 1.5 m way joins to the street) and a few kiosks by the kerb. Besides these, stalls
  **built into buildings**: a lit shop bay taken over by a recessed stall (its hood under the bay's head, the
  shop's board on its header panel) or, in half of them, a deep shop unit (a room behind the bay's own glazed
  shopfront, the counter at the back, tables and a ledge); a lit corner shop taken over by an inset corner bar
  (counters and stools along both faces). In the **arcologies**, the food stall units of the night markets and
  noodle halls become recessed bars, and some of those blocks open up as walk-in food halls (bars round the
  walls, tables in rows, fans and battens under the roof). Every site stands clear of walls, columns, relief
  piers and door ways, with its own way out to the street; street furniture, litter and alley cables keep off
  them. A block's sites are planned whole, whichever chunk asks; those of one space are a group, generated in
  order. `city_test --vendor-sites` checks them (the same from every chunk, clear, reachable), `city_test
  --vendors` and `--arc-vendors` check the vendors on them, and `city_map` draws them.
- **The grammar** (`src/gen/vendor*.c`): from the site and the district's affluence it picks the trade (by
  affinity, affluence and lunch sites) and the form that fits (`VA_CANOPY`: the wall stall or corner bar,
  `VA_HATCH`: the glazed kiosk, `VA_ARCADE`: the counter under a ceiling, `VA_TIERED`: the kiosk with an upper
  tier), plans the bar (`nb_plan_site`, held in `Vendor.nb`) and mirrors its plan as parts and a graph, which the
  validator (`vendor_validate.c`) reads every bounded rule of section 4 back from. The dressing stage (palette,
  motif, signature) still runs for section 8's fingerprints, rerolled while a vendor shares too much with a
  neighbour in its group. `vendor_lab [seeds] [out_dir]` checks every form, tier and affluence over many seeds
  (valid, deterministic, rows not too alike, the mix by affluence); its contact sheets draw the mirrored parts, not
  the bar (`pmodel_lab` draws the bars).
- **Retired** (SF6): the doc's lean-to, container shop, container pair, market stall and hand barrow (never
  chosen since SF2), the shells drawn as `MAT_VENDOR` (SV2; the id stays, so the others keep theirs) and the
  rooms painted behind their openings (SV3, `vendor_room.glsl`), with the eight materials only they read (flake
  board, pine, grey planks, corrugated sheet, grime streaks) and the unused `kit_plate`. The bars' own plans, far
  shells, bodies and lights replaced all three.

### The procedural modelling kit (`src/gen/pmodel*.c`)
The street vendors' rework (the noodle bar slice, `docs/noodle-bar-target.md`) builds them in far more
detail, still entirely in code. The kit is the means: indexed meshes in metres with smooth or hard normals,
metre UVs, a material per part (`PMAT_*`) and two terms baked per vertex from the mesh's own geometry.
NB2 draws its modules in the game, instanced (below); NB4 builds the bar's body from it, NB5 its cooking line.

- **Primitives** (`pmodel.c`): a transform stack; boxes and bevelled or chamfered boxes; the lathe (a profile
  turned round a circle or a rounded rectangle, so hotel pans and boxes are lathes too; `pm_prof_shell` gives a
  profile a wall and a rolled rim); the sweep (a section along a path, mitred at sharp points, transported
  frames, capped by ear clipping); extrusions, tori, cylinders; paths with filleted bends, catenaries and arcs.
  Creases come from hard points or a turn of more than 40 degrees.
- **Levels:** LOD0 (to 8 m), LOD1 (to 30 m), LOD2 (to 120 m). Segment counts fall with the level, profiles are
  simplified (Douglas-Peucker, 0.5 mm at LOD1, 2 mm at LOD2; hard points kept), and rivets and bolt washers
  are LOD0 only.
- **Support loops:** at LOD0 and LOD1 a ring of vertices 4 mm (8 mm) beside every crease, and lathe profiles
  split to 0.12 m (0.3 m), so the baked terms stay where they belong instead of smearing across whole faces.
- **Occlusion** (`pmodel_bake.c`): 24 cosine-weighted rays a vertex through a BVH of the mesh (split by a binned
  surface-area heuristic, walked nearer child first), within a reach of a quarter of its diagonal (2 cm to 0.6 m). **Wear:** a crease wears fully (convex up, concave down) where a
  support loop or bevel keeps it narrow, a smooth surface by its curvature (full at a 4 mm radius), so rims,
  bevels and rib edges wear and broad faces stay clean.
- **Parts** (`pmodel_parts.c`): lapped sheet walls with rivet rows, corrugated sheet with its real profile,
  the ribbed barrel hood (`PmHood`: panels between ribs, vertex columns beside each rib, the rolled lip, the
  fascia with its rivets, end plates; straight or wrapping a corner with a mitred hip rib), pipes with filleted
  bends and bolted flanges, sagging cables and tied bundles, burner grates, round and bar grilles.
- **The library** (`pmodel_kit.c`, `PMK_*`): 41 modules after the target sheet: rivets and rivet rows, bolts,
  nuts, knobs, toggle switches, a pressure gauge, gate and ball valves, brackets, saddle clips, insulators, the
  counter bell; pedestal stools; stock pots (copper and steel, broth inside), a lid, a stack of bowls, jars of
  chilli oil and ginger, a sauce bottle; burners, a grate, a wok burner, a bamboo steamer, GN 1/3 hotel pans
  (lidded, and open on curry), a rice cooker; a ladle, a spider, a slotted spatula, a cleaver, S hooks and the
  utensil rail; 13 and 47 kg gas bottles, the extractor fan, the power panel, shelf brackets and the menu
  A-frame. Each has a triangle budget per level. `pm_place` puts one down: into an instance list
  (`PmInstances`, for NB2) or built in place. The street food (SF1) and the houses' character kit (HM4,
  `pmodel_house.c`: 70 modules, 45,000 triangles over their levels, no support loops) joined it since.
- `pmodel_lab [out_dir] [--only NAME]` builds every module at every level, and every part, and checks them:
  the same mesh twice, closed modules watertight and the right way out, every vertex normal agreeing with its
  faces, each level within its budget, the library within 300,000 triangles over its levels (139,000 now).
  It prints a table and a plausible slice's kit (62 instances: 137,000 triangles at LOD0, 57,000 at LOD1,
  15,000 at LOD2). With a directory it renders contact sheets lit with ray-traced shadows over the baked
  occlusion: each module a row, LOD0-2, then LOD0's occlusion and wear alone, a 10 cm checker on the UVs.

### The vendors' kit in the game (`src/render/kit_gpu.c`, `src/city/vendor_kit.c`)
The chunk pool holds non-indexed triangles, and a detailed vendor merged into its chunk would cost megabytes of
it, so the kit's modules are drawn instanced instead (NB2).

- **The library:** every module at its three levels, built and baked at start-up on the worker threads (about
  150 ms), as the city's vertices (`MAT_KIT`) with 16-bit indices in two device-local buffers: 138,000
  triangles, 6.9 MB. A module's level is one indexed draw.
- **The near vendor layer** (layer 5 of the chunk streamer, within `KIT_DISTANCE`, 120 m): each canopy noodle
  bar's body as merged triangles (below), and the modules the bars and their cooking line set down (`KitInst`: a
  transform, its module, a part and a seed; `city_build_vendor_kit`). Until NB5 builds the line, the slice sets
  down a stand-in after the target sheet (the range, pots, hotel pans, the shelves' bowls, jars and bottles, the
  utensil rail, the fan, the power panel, the gas) on its plan's bench, lining and counter. `--kit off|slice|all`
  picks which vendors get the line (the slice by default; all for the cost); off drops the layer, so every bar
  is its far shell.
- **Each frame** (`kit_add`): every instance of the drawn chunks is culled against the view, given the finest
  level its distance allows (L0 to 8 m, L1 to 30 m, L2 beyond), made coarser while that level would put more
  than 0.15 triangles on each pixel of the module's bounding disc, and shrunk into its centre over the last
  quarter of its fade distance (200 times its radius, 6 to 120 m: a jar goes by 16 m, a pot by 50, a stool by
  80); a level a module leaves empty (rivets past L0, bolts past L1) isn't drawn. The survivors are written
  grouped by module and level, one indirect indexed draw a group. `kit.vert` reads the instance as a second,
  per-instance vertex binding and hands `city.frag` (built as `kit.frag` with early depth tests: the kit's
  depth is always in the prepass) and `prepass.frag` what `city.vert` does, so the kit is lit by its chunk's
  light table and receives the traced shadows; `shaders/city/kit.glsl` shades it (below).
- **Materials** (NB3, `shadeKit`): each `PMAT_*` is drawn with an authored set (`PM_MAT_SET` in
  `pmodel_kit.c`, mirrored by the shader's `kitSet`; ambientCG, CC0, packed at 1024): rust right through on the
  hood (Rust006), rusting grey steel on the walls (Metal025), green paint flaking off the counter's plate
  (PaintedMetal006), cream enamel paint chipped to rust on posts, stools and the extractor (PaintedMetal010; red
  over it for gas bottles and valve wheels), brushed stainless (Metal055A), dark used copper and a third of the
  pots bright with verdigris (Metal047B, Metal058B), brass (Metal008), small white tiles (Tiles036), chequer
  plate (DiamondPlate008C); grains under the material's own colour for cast iron, bare steel, galvanised
  sheet, rubber and plastic, bamboo (Metal053B, Metal056A, Metal043B, Rubber004, Bamboo001A); the vendors'
  planks and the litter's paper. Glass, glazes, printed faces and food are painted. The metal sets keep
  their metalness map (`pbr_pack` now writes it into `orm.png`'s alpha), so rust on steel is not metal. Each
  instance and piece is shifted in its image. Over that, the wear, scaled by the vendor's (its flags, from
  `vendor_kit.c`): paint chipped to bare steel on the bevelled edges in ragged chips (rusting as it wears),
  bright metal rubbed bright, grime packed into corners, runs down upright faces (dirt, and rust bled from
  steel), rust creeping up from the ground to knee height (Rust001, a decal), grease spattered on what faces up
  and soot round the flames for what stands at the range (`KIT_FLAG_HEAT`), the smoke's film above 1.7 m,
  dirty grout; wet in the rain where the shelter map leaves it open. `pmodel_lab` checks that every set's file
  exists and that none covers over 40% of a noodle bar (the kit and the body's main surfaces: the hood's rusted
  sheet is the most, 37%). The lane at night with every vendor kitted: the kit's pass 0.30 -> 0.33 ms.
  NB4b replaced the bar's outside paint and rusting walls with one intact coat per vendor and a stainless kitchen
  (the body's "Finish", below); since then the brushed lining is the largest set, 24%, then the paint, 21%.
- **Shadows it casts:** a BLAS over each module's L1, built once; a TLAS instance for every kit instance within
  35 m whose module reaches 10 cm (stools, pots, pans, gas, the fan), whatever the view.
- **Not in the shelter map:** small modules shelter nothing worth the rain's map; the bars' far shells (base
  layer) shelter it under their hoods.
- **Cost** (`--shot` prints a `kit:` line: instances offered and drawn at each level, triangles, draws, TLAS
  instances): at the slice, 60 instances, 0.05 ms. Down the market lane at (634, 925) at night in rain
  (`city_test --slice lane` prints the view) with all 32 vendors in view carrying a full noodle bar's kit
  (`--kit all`), 2,584 instances offered, 774 drawn, 277,000 triangles: +0.35 to 0.41 ms over the same view
  without (the kit's pass 0.30, the shadow rays 0.12, the TLAS 0.06, the prepass 0.03), slightly over the
  target sheet's +0.3 ms in a view harsher than its gate. It is the kit's pixels' shading, not its triangles:
  drawing only the kit within 20 m cost as much as all of it.

### The noodle bar's body (`src/gen/noodle_bar.c`)
NB4 builds the canopy noodle bar from one plan per site (`NbPlan`: `nb_plan`, a pure function of the site, held
in `Vendor.nb`), so its near body, far shell, collision and cooking line always agree (`docs/noodle-bar-target.md`).

- **Two forms.** Straight, against its host wall: the hood's spine on the back lining, riveted side walls to the
  counter's back, posts at the lip, one counter run with the cook's gate. Corner (about a third of the sites wide
  enough; `NeonCity --nbform straight|corner` forces either): the bar turns round one end, the counter in an L
  round a riveted column, the hood wrapping round a mitred hip, a deck of lapped sheet over the kitchen behind
  its spine, customers on two sides.
- **The near body** (`nb_body`, the vendor layer): the ribbed barrel hood with its rolled lip, riveted fascia, icon
  housings (NB6 lights them) and end plates; tube channels behind the fascia; lapped sheet walls on angle
  framing; posts on bolted plates; counter runs (worn stainless tops, the green plate's carcass behind a riveted
  flat-bar panel frame, kick plates, foot rails on brackets, a lift-up flap over a half door); a chequer floor;
  the back bench; a tiled splashback; shelves on brackets; the extractor canopy with baffle filters and its
  flanged, banded, flashed and capped duct up through the roof; the stools, bell and A-frame. About 12,000
  merged triangles (1.3-1.5 MB of the pool) with occlusion and wear baked per vertex (8 rays within 0.4 m), and
  about 300 instances (rivets, bolts, stools). The merged vertices are `MAT_KIT` with their own material,
  occlusion and wear (`src/core/common.h`); `city.vert` hands them to `shadeKit` as `kit.vert` does its instances.
- **The far shell** (`nb_shell`, the base layer): under 500 triangles of the same plan (the hood's legs, the
  fascia, walls, posts, column, deck, counter, bench, extractor, duct, the icons' faces, stools), flagged
  `KIT_AUX_FAR`: it shelters the rain, casts no traced shadows (the near body does), and `city.vert` drops it
  where its chunk's vendor layer is resident (the base chunk record's `origin[3]`, set by `build_draw_list`).
- **The grammar** (`build_canopy`) makes the plan and mirrors it in coarse parts that are never drawn, so the
  rules, bounds and dressing still read the bar (vendor_lab: all valid).
- **Collision** from the plan (`nb_solids`): the kitchen behind its counter, posts, column, stools, A-frame.
- **Finish** (NB4b, after the references: solid paint outside, a clean stainless kitchen, rust only on hoods
  and services). `nb_finish` gives each bar one coat of paint, a body colour (`PMAT_PLATE`: counter fronts,
  walls' outer sheets, the column) and a trim colour (`PMAT_PAINTED`: posts, the fascia, stools' bases, and
  about half the A-frames' frames; the rest are bare timber), from eight pairs (bottle green, oxide red, cream, navy, near-black, teal, mid green, maroon:
  `KIT_COAT` in `shaders/city/kit.glsl`), drawn over the fine grain of an intact powder coat (Metal027); and
  its hood's bare metal by the district's affluence: rusted sheet (Rust006) for the poorer third, otherwise
  galvanised (Metal043B, as the duct) or plain steel sheet (the kit's Metal056A) about evenly; no copper,
  which tarnishes too readily for a hood. They ride in the kit's flags (coat bits 5-7, hood 8-9, the
  A-frame's bare timber bit 10, set on the A-frame alone; `KitInst.flags` is 16 bits, the merged vertices carry the high byte in aux
  bits 17-24). The kitchen is stainless: the back lining and the side walls' inner faces brushed sheet
  (`PMAT_LINING`, Metal009), framing, bench, shelves and brackets, the extractor and its baffles, the fan and
  the power panel's box. The wear is cut back to match: chips to steel only inside a few low-frequency patches
  of the paint (more for the poor, never most of a surface, never rusted through), streaks down the hood from
  its seams, faint dirt low on the paint, rust creeping a little up bare steel only, a trace of grime in the
  kitchen, grease and soot at the range, the smoke's film over the extractor and under the hood.
  `city_test --slice` prints the slice's finish; `--slice bars` every bar's, with a view of each.
- **Cost:** at the slice at night in rain, the vendor layer on against off (off still draws the far shells; on, about 4 bars' bodies within 120 m and the slice's stand-in line, 1,204 instances offered), two rounds each: from 3 m, the bar filling the frame, +0.59 ms (city pass +0.18, kit +0.13, shadow rays +0.13, shadow filter +0.10), over the target's +0.3; from 8 m +0.25 ms. Down the market lane (no bars) `--kit all` +0.25 to 0.35 ms. Generation: ~60 ms a straight bar's bake, ~75 a corner's, on a worker (the slice's chunk's vendor layer ~105 ms with the group's grammar); NB8 re-gates both.
- **Checks:** `pmodel_lab --only body` builds four bars (straight at the slice and wide, corner either way) and
  checks determinism, normals, budgets (the structure 16,000, the far shell 500) and the site, and renders them
  near, far and their occlusion (`pmodel_body.png`); `city_test --slice` prints the slice's plan, far shell and
  vendor layer; `city_test --slice bars [X Z]` lists the canopy bars round a point and the densest 60 m.
- **The gate (NB8):** `NeonCity --bars all` (and `city_test --slice bars|lane X Z all`) makes every site a canopy
  bar fits into one, so the worst views exist: a row of 7 within 30 m round (326.6, 1229.2). Night in rain, the
  vendor layer on against off: the slice from 3 m +1.34 ms, from 8 m +0.58; the row +0.98 to 1.13; the lane with
  `--kit all` +0.20 to 0.38. The user took ~1 ms for a street of bars as the budget (the target sheet's +0.3 is
  retired). A bar's vendor layer takes ~190 ms on a worker, 93% of it the occlusion bake; the row's chunks
  0.6-1.5 s; the far shell stands in meanwhile. `--vendor-debug` (F7) draws the far shells magenta and logs each
  vendor layer's build, so the wait can be seen; the user accepted it (the pop-in shows only at fly speed).
- **Street-food trades (SF1):** twelve trades (`src/gen/street_food.h`: noodles, soup, dumplings, skewers, kebab,
  burgers, fried, curry, tacos, crepes, roast, drinks) on the bar's body. Each lays out its own line
  (`nb_line`: the range two burner wells or a flat top with the trade's station on it, a charcoal grill, the
  spit, a griddle, the fryer, crepe plates, the urn and espresso machine; its bench, pans and condiments), its
  heat spots' flames or embers, steam and grease, its neon icons and the A-frame's chalk menu (`kit.glsl`
  `kitChalk`: its drawing only, the writing waits for a text run). Affluence moves the clutter (spares, how packed
  the shelves are) besides the coat and hood. A third of straight bars stand the range along the bench (a short
  bench by the side wall); about two in three put an A-frame out, placed and turned by hash; crepes and drinks
  have no gas; the spit's radiants are tiled infrared ceramic (`PMAT_RADIANT`).
  `NeonCity --trade NAME` (and `city_test --slice ... --trade NAME`) makes every vendor one trade;
  `pmodel_lab out` sweeps the line over every trade and draws `pmodel_trades.png`.
- **Forms (SF2):** one plan for every form (`plan_bar`, `plan_hatch`, `plan_arcade`, `plan_tiered`, then the shared
  kitchen, signs, front and lights): the wall stall down to 2.2 x 2.4 m (a standing counter where stools don't fit),
  freestanding (the back clad, a cap over the spine), the corner bar; the glazed hatch kiosk (1.8-3.2 m: panes in
  the trim coat's frame, one slid behind its neighbour, a sill on gussets, `PMAT_GLAZING` glass the bake and shadows
  let through); the arcade counter under a ceiling (a soffit deck hung on rods, a riveted box header); the tiered
  kiosk (a U spine, counters on three runs, an upper tier that is a ventilation lantern, a plant box or both, by
  seed). Kerbs take kiosks only. The **lane vaults** (`src/gen/vault.c`, `CityVault`): box-section ribs 1.9-2.4 m
  apart on a segmental arc, sheet over them in the hoods' metal, a glazed crown strip in 45%, tie rods, pendant
  lamps, riveted I-beam posts in the gaps between stalls; base layer, bay by bay. **Bodies are streamed per
  vendor**: the base layer lists its vendors (`Mesh.vbody`) and tags each far shell with its index (aux bits 25-31);
  the streamer builds `LAYER_VBODY + i` for each vendor within `VENDOR_BODY_DISTANCE` (28 m) and the chunk record's
  `bodies` mask drops exactly those far shells (`city.vert`). A chunk layer holds `MAX_CHUNK_PAGES` (128) pages.
- **Built into buildings (SF3):** `shop_stalls` and `corner_units` in vendor_sites.c, planned first in a block. A
  recessed stall opens a lit shop bay (`emit_walls` leaves the opening, the bay's shop light goes; `plan_recessed`
  keeps 0.56 m of header panel at the building line for the shop's board). Deep shop units (`NB_SITE_DEEP`,
  `plan_deep`): a room 4.9-5.6 m deep behind the bay's own shopfront (glass, a glazed door with fanlight), walls
  tiled to 1.2 m, the arcade counter at the back, a ledge with stools along the glass, cafe tables, an awning or an
  A-frame where the sidewalk allows. Inset corner units (`NbPlan.inset`, `plan_inset`) in a building's lit corner
  shop (both faces at least 6.5 m): the corner form inside both building lines, counters and stools along both, the
  building's pier left standing at the corner and the rest of the side bay shown as plain wall (`prm.w & 64`). A
  way out is checked for each (`lot_open`, `prune_shut_in`). Kerb pitches and aprons were thinned to a fraction of
  their rate; lanes and vaults kept.
- **Hours (SF4):** a 7-bit code a vendor (`nb_hours`: always, lunch, day, two sittings, evening, late, morning, all
  day, by trade or, at 70% of lunch sites, lunch; opening and closing jittered by up to half an hour; weekends
  shift). Shut: roller shutters down over each counter run, the kiosk's glazing and the deep unit's whole front
  (`nb_shutters`, the curtain in `shutter.json` with graffiti by the district), side panels where a kitchen's end is
  open, stools upside down on the counter, the A-frame, bell and condiments taken in (collision too), lights, neon,
  flames and steam off. A code changes only while none of its vendors is in view (`nb_hours_update`,
  `frame.vendorOpen`), so nothing switches before the eye. `--hours open|shut|clock` forces it.
- **Arcologies (SF5):** a night market's or noodle hall's food stall units at least 3 m across with the colonnade
  clear in front become recessed bars (`place_food` in `arcology_subdivide.c`, `AStall.vendor`; the unit's head
  raised to up to 4 m, the arcology's fascia sign on the bar's header panel, `NB_SITE_ARC`). Food halls
  (`place_halls`, `AHall`): such a block with a long enough row of units on one line opens them as its mouth (steel
  piers and a header with the hall's sign) into a roofed hall: wall stalls round it facing in (a noodle hall's
  noodles, soup and dumplings in turn, a night market's dealt from every trade), hawker or long tables in rows on
  a grid square to the mouth, a ceiling fan over each, twin-tube battens hung low on drop rods between the rows.
  The hall's furniture is streamed as a vendor body of its own per chunk (`kit_hall`). Each batten is one 2.88 m
  tube light of short reach (5 m); every other one keeps the hours of the bar nearest it, so a hall dims round shut
  bars and to half when all are shut. `city_test --arc-vendors [X Z]` checks the units, halls and bodies.
- **Costs at the worst views (SF6):** night in rain, the bodies on against `--kit off` (which still draws the
  far shells and the lights), best of two (`build/perf_sf6/`). The slice +2.36 ms from 3 m, +1.28 from 8 m; the row
  of 27 shop bays with `--bars all` +2.29 / +3.49 from its ends; the vaulted market lane +4.23 / +2.00 from its ends,
  +4.10 at its arcade counters; a shop bay +1.73; an inset corner unit +1.58; the noodle hall from its mouth +1.73.
  The city pass (the bodies' pixels under the bars' lights) is most of it (up to +3.0 ms in the lane), then the
  shadow rays and filter; the kit pass +0.05-0.67. Every view is over the ~1 ms a street NB8 set; NB8's +1.34 at
  the slice is +2.36 now, with SF3's stalls and deep units in the same view.

### Textures (`src/render/materials.c`, `assets/materials/`, `assets/textures/`)
Most surfaces are shaded procedurally. Individual surfaces can opt in to authored PBR
materials instead. A material is defined once, in its own file,
`assets/materials/<name>.json`. The file names the material's maps and gives the properties
its surfaces are shaded with. The images themselves live in folders under `assets/textures/`:

```jsonc
// The carriageways (shadeGround): Road012A (ambientCG, CC0)
{
  "maps": {                                  // relative to the material file
    "albedo": "../textures/road_012a/albedo.png",
    "normal": "../textures/road_012a/normal.png",
    "orm":    "../textures/road_012a/orm.png"
  },
  "tile": 4.0,             // metres per repeat
  "albedo_scale": 1.0,     // what the albedo is multiplied by in the city's palette
  "relief": [0.80, 0.13]   // the height map's median and spread: where water stands
}
```

| Map | Contents | Format |
|---|---|---|
| `albedo` | base colour; alpha the coverage where the surface is cut out | sRGB |
| `normal` | tangent-space normal, OpenGL convention (+Y green) | linear |
| `orm` | R = ambient occlusion, G = roughness, B = height | linear |
| `emissive` | optional: emitted colour (black where absent) | sRGB |

The files are JSON with `//` and `/* */` comments (`src/core/json.c`). Their format is set out in
`src/render/material_def.h`. Besides the maps, a file can give:
- `tile`: metres per repeat.
- `albedo_scale`: what the albedo is multiplied by in the city's palette.
- `albedo_mean`: the albedo map's linear mean, which tinted surfaces divide by.
- `relief`: the height map's median and spread, so water levels mean the same on every material.
- `params`: up to four numbers of the material's own, read by its shader. For example, the
  light fixture's tray depth.

Each key has a default. A material shares an image with another by naming the same file, and
the image is loaded once. So a second material made from the same stone, at another scale or
tint, costs no texture memory.

- **Ids:** each material's id, `PBR_<NAME>`, is its file's place in name order. CMake writes
  the ids into a generated header, `pbr_materials.h`, when it configures. C and the shaders
  share that header through `src/core/pbr.h`, so they can't disagree. Adding or removing a file
  reconfigures the build.
- **Loading:** the renderer (`materials.c`) reads each file at startup. It uploads the maps
  with full mip chains, sampled with anisotropic filtering and bound at
  `material * PBR_MAPS_PER_MATERIAL + map`. It puts the properties in a uniform table
  (`MaterialGPU`, scene binding 8), which `shaders/city/surface.glsl` reads through
  `pbrTile`, `pbrAlbedoScale`, `pbrAlbedoMean`, `pbrRelief` and `pbrParams`.
- **Missing materials:** a material whose file or required maps can't be read is reported on
  stderr. It is bound as placeholders and flagged unloaded (`PBR_LOADED`), and `pbrLoaded()`
  then keeps its surfaces procedural.
- **Scene objects:** an object can name its material in its vertices. A plant's fence carries
  `1 + PBR_FENCE_NET` or `1 + PBR_FENCE_WELD` in its params.
- **Tests:** `material_test` (ctest `material_rules`) reads every file, decodes every map it
  names and checks the properties.

Textured surfaces are lit with GGX:
- **Model:** Trowbridge-Reitz distribution, height-correlated Smith visibility, Schlick
  Fresnel, `alpha = roughness^2`, dielectric F0 = 0.04.
- **Lights:** street lamps use the lobe directly. Shopfront spill widens it by the
  storefront's size, as a cheap area light.
- **Sky and haze:** reflected through Karis's analytic split-sum BRDF.
- **Ambient occlusion:** darkens only the ambient, neon-bounce and sky terms.
- **Rain:** it always rains on the megacities (the rest of the world is to get a weather
  system of its own). The weather (`weather_update` in `src/app/weather.c`, passed to the
  shaders as `frame.weather`) drifts between drizzle and downpour over minutes. Its
  intensity runs from 0, dry, through `RAIN_DRIZZLE` (0.1, `src/core/clouds.h`), a drizzle, to
  1, a downpour; below a drizzle the drops, ripples and wetness fade out. Street
  wetness follows it, wetting quickly and drying slowly. Rain thickens the haze, and fills the air with a mist
  (`mistLight` in `clouds.comp`) lit by every nearby lamp, shopfront and sign: halos round
  the lamps, glowing cones beneath them and coloured haze before the neon and the
  shopfronts. A shopfront's light is spread over a soft 2.5 m radius with no bright core,
  because a pane metres wide glowing from a single point read as a ball floating in front of
  the glass. Each light's
  in-scattering along the view ray has a closed form, so the mist costs one `atan` pair per
  light. Lights are gathered per frame as air lights (the 256 that matter most, by power
  over distance squared).

  Falling rain is drawn in `composite.frag`: drops on five layers around the camera, hidden
  by the scene depth. Each is a motion-blurred streak as a camera sees it: tapered, with
  glints along it and its own brightness. Near drops are out of focus. Drops are lit by
  that same mist, so rain shows where light falls through it, as it does at night.

  Shelter comes from a top-down depth render of the city around the camera
  (`record_shelter`), which holds the highest surface over each spot. Drops beneath a
  canopy, arcade or overhang are skipped, and puddles there are still (water runs in, so
  the ground stays wet, but nothing falls into it). Drops ring the puddles with
  ripples (`ripples()`), which also distort the reflections. Authored surfaces carry a film
  of rain (`WETNESS`): darker and glossy. Water stands only where it collects (gutters, joints, faint ruts and
  sparse isolated hollows), as smooth films that mirror the lamps and the overcast.
- **Reflections:** wet surfaces also write a reflection G-buffer (normal, roughness and
  the weight of their sky reflection) from the scene pass. `ssr.comp` traces their mirror
  rays through the depth buffer, and `ssr_apply.frag` averages the hits vertically over a
  length that grows with roughness. Lamp heads, neon and shopfronts therefore stretch into
  tall streaks down the road, while puddles stay sharp. It then swaps them in for the sky
  reflection by confidence. The lamps' GGX lobe is stretched the same way (anisotropic
  along the view direction). Specular anti-aliasing widens the lobe where the normal
  varies within a pixel, so the film doesn't sparkle.
- **Glass reflections:** windows, shopfronts, lobbies, glass curtain walls, door glass and
  glass pyramid roofs write the same G-buffer, marked with a negative roughness
  (`GLASS_ROUGH`); they are mirrors. Where glass sees wet ground, `ssr.comp` rolls off the
  ground's lamp highlights: they streak toward the camera, not toward its mirror image, so
  in the glass they would smear diagonally across the pane. Their weight is the share of
  the sky reflection that reaches the final pixel, after frames, mullions and the
  distance blends, so the swap leaves no double image. Glass therefore mirrors the
  street, lamps, neon and neighbouring towers at grazing angles. Glass reflectance
  (`glassFresnel`) rises toward grazing but tops out around 70%, for rain film, grime and
  bowed panes. A reflection's colour is hazed over the whole path the light took via the
  glass, not just the camera's distance to what's reflected, so a long glass frontage gets
  more mirror-like but hazier into the distance. Where the screen holds nothing to reflect,
  the fallback (`envReflection`) is street-shaped rather than flat sky: the lit overcast
  above, a blurred band of lit facades and signs around the horizon, and the dark street
  below.
- **Pane sheen** (`paneSheen`): where SSR can't reach (glass seen near head-on reflects
  the street behind the camera, which is off screen), glass gets a soft blurred
  reflection. It combines a view-dependent gradient (dark street, a glowing band of
  facades across the way, the lit overcast) with soft blooms where the street lamps
  nearby would reflect. Each window pane is tilted very slightly, so
  neighbouring panes catch different reflections. The sheen fades out exactly where SSR
  takes over. It shows on dark windows and is drowned out by lit rooms.
- **Procedural materials:** keep their normalised Blinn-Phong lobes. The height
channel is packed but unused for now: it is reserved for puddles in the joints and for
parallax. These are the surfaces that use materials (named by their `assets/textures/`
folders); those from ambientCG are CC0:
- **Main sidewalk area:** `paving_stones_111`
  ([PavingStones111](https://ambientcg.com/view?id=PavingStones111)), laid with the block
  grain.
- **Roads:** `road_012a` ([Road012A](https://ambientcg.com/view?id=Road012A)), mapped in
  world space so carriageways and junction fill meet without seams.
- **Kerb stones:** `ground_032` ([Ground032](https://ambientcg.com/view?id=Ground032)).
  It covers both the top edge strip and the vertical face. The strip is laid along the
  kerb: its uv runs along the edge and inward in metres. The shader uses that to cut a
  dirt-filled joint, about 1.5 cm wide, where the strip meets the paving, and to round the
  stone's arris down into it. On the face, u runs along `cross(up, n)` so the shader can
  rebuild its tangent from the normal. The tactile slabs at drop kerbs are cast in it too.
- **Tactile studs:** `tactile_stud`, a single stud. `tools/stud_pack.c` crops it out of a
  colour, normal and ORM set shot on a plain background:
  `build/stud_pack <colour.png> <normal.png> <orm.png> assets/textures/tactile_stud 512`.
  The albedo's alpha is the stud's coverage. The shader repeats the stud on its own grid
  and cuts it out with an analytic circle, so the image's background never shows.
- **Window blinds:** `blind` and `blind_rail`, cut from a picture of one venetian blind by
  `python tools/blind_pack.py <source dir>`: seven slats that repeat up and across, and the
  foot with its rail and cord clip. The mask becomes the albedo's alpha, so the room shows
  between the slats, and the source's magenta key is replaced so mips can't bleed it. Each
  whole repeat that fits across a window has one cord (`blindAt`, `shaders/city/rooms.glsl`).
  Above the flat foot, each slat is a tilted strip met by the view's ray, so gaps close from
  below and open from above. Tilt varies by room; pitch and width are in `blind.json`.
- **Leaves:** `leaf`, a close-up of a glossy blade with its midrib running up the image. It
  tiles along the midrib but not across it. Each blade carries its position across it (a
  fraction of its widest half-width) and its length-to-width ratio (`PlantVertex` in
  `src/gen/plant.h`). `shadePlant` lays the midrib down the blade's middle, at most the image's
  width across it (narrow blades take a strip either side of the midrib), and repeats it only
  along the blade, at the same scale both ways. The tangent frame comes from screen
  derivatives. The albedo is divided by the image's mean and multiplied by each species' own
  green.
- **Ceiling lights:** `light_fixture` and `light_diffuser`, one image per 1.2 m lobby light
  fitting (`ceilingFixture` in `shaders/city/lobby.glsl`). The fittings are placed by
  `interior_lights` (`src/gen/interior_lights.c`) and drawn as a quad each just under the
  ceiling, or under a gallery's slab:
  - **Grids:** fittings sit on grids with a 3.6 m pitch (a 2.4 m gap between them). The open
    floor (lobby, vestibule, halls) shares one grid, centred on the lobby. Each enclosed room
    has its own grid, centred in it.
  - **Fit rule:** a fitting is kept only if its whole tile, and a tile's width of border
    all round, lies over usable floor. No wall, glass, core or envelope, and (under a gallery or
    a podium's open ceiling) no atrium void, may lie between them. The open edges and
    barriers between the lobby and its halls don't count. No column may stand under the tile.
  - **Small rooms:** a room whose grid keeps no fitting gets one, as near its middle as fits,
    with a 0.6 m border. The border is measured to the nearest half-metre planning cell, so it
    can fall short by a quarter metre. In practice every enclosed room gets at least one.
  - **Lobbies:** a layout whose open floor keeps no fitting is rejected (`validate`), and the
    planner moves on to its next, simpler attempt. If all six fail, it falls back to the open
    floor plate as before; every plate in the test area has fittings. Over a 3 km square this
    moved 45 layouts off their first attempt and added 2 open plates (22 of 1453).
  - **Floor reflections:** polished floors mirror the open floor's grid. Its offset is
    carried in the floors' `aux` (bits 16-31), so the mirror lines up with the fittings.
    It also mirrors the grid's places that were left out, near walls.
  - **Tests:** `interior_lab` checks that no two fittings on one grid are closer than the gap,
    reports the rooms left without one, and draws the fittings on its plan renders.

  The fixture is a recessed troffer of
  three tubes, with an emissive map for the tubes. Its tray is steep-parallax mapped from
  the ORM's height (16 cm from black up to the frame's face): the view ray steps down
  through the recess in 16 to 64 layers (more at shallow angles) and is interpolated
  between the last two. The tubes and tray therefore shift behind the frame as you move.
  The frame's face (height 0.8, not 1) is taken as the ceiling's plane. Otherwise rays
  that meet the frame slide over its inner edge, and the tubes show through it. The prismatic
  diffuser lies flat in the frame's opening (where the fixture's height is below the
  frame's), unshifted, at 70% opacity. It glows with the tubes' light, taken from the
  emissive map's broad mips, and its prisms brighten as they turn toward the eye. Both sets
  were resampled to 1024² and had their normals' green flipped from DirectX to OpenGL.
  Without them, the procedural panels stand in.
- **Fences:** `fence_003` (a wavy wire net, 1 m to the image) and `fence_008a` (a welded square
  mesh, 1.5 m), packed at 1024 with the opacity map in the albedo's alpha. A plot's seed picks
  one for its whole fence and gate (`fence_kind`; MAT_INDUSTRY params w). `shadeFence`
  (`shaders/city/industry.glsl`) covers as many of a pixel's samples as the wire's coverage
  there, with an ordered dither, and never sample 0. Near, the wire is crisp; far off, where
  the mips have blurred it to grey, it thins to a haze. It is lit as bare metal (as litter's
  cans), the albedo tinting the specular. The metalness map is not used. Without the
  textures, the procedural chain-link stands in.

The lobby stone and wood finishes are covered under Office lobbies.

**Grain under procedural colour.** Most of the city's other surfaces keep their procedural
colour (a building's palette and grime, a plant's paint, a lobby's tone) and take an authored
material's grain under it: `pbrGrain` (`shaders/city/surface.glsl`) returns the albedo divided
by its per-channel mean (`albedo_mean`, which `pbr_pack` prints), so the photograph's own hue
drops out and only its variation is left to multiply the surface's colour by, with the normal,
occlusion and roughness maps as they are. The surfaces stay on their Blinn-Phong lobes; the
roughness map scales the highlight (`grainSpec`). Each such file's `params` are how much of the
albedo's variation shows (1 all) and how strongly the normal map bends the surface (1 as
authored); a third, where given, is the relief's depth in metres (the corrugated sheets: `facade_metal`
6 cm, `shutter` 3 cm), and the surfaces that take those (`pbrGrainRelief`) parallax occlusion map
it: the view ray steps down through the height map (orm.b, height 1 in the surface's plane) until it
passes under it, so the ribs hide the troughs behind them at a slant. The layers follow how many
pixels the deepest shift spans: none under one pixel (far off or square on, where it costs one
branch), the depth fading in over the next two so nothing pops, up to 32 close by at a slant; the
light in the relief falls with its depth (0.6 at the bottom of a trough). The relief shadows its own
lights too (`reliefShadow`, with `LIGHTING_RELIEF` in `city.frag`): while such a surface is lit
(`reliefLightsOn`/`reliefLightsOff` round its lighting), each lamp, flare and shop light in
`cityLights`, and the sun's direct share of the daylight, marches eight steps from where the eye's
ray met the relief towards the light, and the rise of the height map over that ray darkens it, soft
at a sixth of the depth. A lamp just along a wall throws its ribs' shadows up to ten depths long.
They show while a pixel spans less than twice the depth, at any angle. The moon throws none: it
lights no city surface (only the land, the grass and the air).
Flat surfaces with no texture coordinates of their own are mapped by `planarFrame`:
level ones in world x and z, so those tiles divide 64 chunks (`material_test` checks), others
along their level line and up their slope. Where a file doesn't load, the surface keeps its
procedural noise. All are ambientCG (CC0), packed at 1024 from the 2K downloads:

| Material | ambientCG | Surfaces |
|---|---|---|
| `facade_concrete` | [Concrete008](https://ambientcg.com/view?id=Concrete008) | concrete facades (palette 0) |
| `facade_brick` | [Bricks085](https://ambientcg.com/view?id=Bricks085) | brick facades (palette 1) |
| `facade_metal` | [CorrugatedSteel005](https://ambientcg.com/view?id=CorrugatedSteel005) | metal-panelled facades (palette 2), plants' profiled cladding, arcology market blocks and stall canopies |
| `facade_tile` | [Tiles133A](https://ambientcg.com/view?id=Tiles133A) | tiled facades (palette 3) |
| `facade_stone` | [Tiles143](https://ambientcg.com/view?id=Tiles143) | warm-stone facades (palette 5) |
| `brushed_metal` | [Metal038](https://ambientcg.com/view?id=Metal038) | bronze facades (palette 6), metal piers, steel doors, street and roof metalwork, lobby bronze panels, frames, lift doors and door frames; arcology rails, fascias, lift doors, linings, ducts, counters and kiosks |
| `granite` | [Granite003A](https://ambientcg.com/view?id=Granite003A) | buildings' base course, stone piers, lobby granite floors and planters, arcology black stone, polished floors and stone decks |
| `shutter` | [CorrugatedSteel009](https://ambientcg.com/view?id=CorrugatedSteel009) | shut shopfronts, loading bays, arcology stalls |
| `roof_gravel` | [Gravel043](https://ambientcg.com/view?id=Gravel043) | flat roofs |
| `roof_tiles` | [RoofingTiles012A](https://ambientcg.com/view?id=RoofingTiles012A) | hip roofs, houses' barrel and glazed tiles |
| `lot_asphalt` | [Asphalt033](https://ambientcg.com/view?id=Asphalt033) | lots, yards, verges, bridge soffits |
| `grass` | [Grass001](https://ambientcg.com/view?id=Grass001) | parks and lawns, arcology terrace planting |
| `painted_steel` | [Metal016](https://ambientcg.com/view?id=Metal016) | plants' tanks, frames and gratings, rooftop plant and vents, lobby shelving, bins, lockers, steel doors and linings; arcology ducts, pipes, kiosks, crates and AC units |
| `plaster` | [Plaster001](https://ambientcg.com/view?id=Plaster001) | lobby charcoal plaster and ceilings, arcology pale fascias, the walls and ceilings of rooms seen through windows |
| `concrete_board` | [Concrete028](https://ambientcg.com/view?id=Concrete028) | arcology columns, beams, cores, ceilings |
| `concrete` | [Concrete034](https://ambientcg.com/view?id=Concrete034) | concrete pads and plinths, roof soffits, arcology blocks, streets, floors, decks, soffits, fascias, stairs and planters; lobby service floors and slab edges |
| `carpet` | [Carpet012](https://ambientcg.com/view?id=Carpet012) | lobby meeting, security, facilities and mail rooms; half the floors of rooms seen through windows |
| `terrazzo` | [Terrazzo005](https://ambientcg.com/view?id=Terrazzo005) | arcology terrazzo floors, lobby pale stone fittings |
| `floor_tile` | [Tiles107](https://ambientcg.com/view?id=Tiles107) | lobby toilets and showers, arcology small-tiled floors (its joints replace the procedural ones, on the same 0.3 m grid) |
| `rubber_mat` | [Rubber001](https://ambientcg.com/view?id=Rubber001) | lobby vestibule floors, revolving doors' sweeps |
| `fabric` | [Fabric031](https://ambientcg.com/view?id=Fabric031) | lobby upholstery, arcology awnings, curtains seen through windows |
| `bark` | [Bark002](https://ambientcg.com/view?id=Bark002) | lobby plants' woody stems and trunks |
| `pebbles` | [Rocks022](https://ambientcg.com/view?id=Rocks022) | lobby pots' black pebble dressing |
| `mulch` | [WoodChips003](https://ambientcg.com/view?id=WoodChips003) | lobby pots' bark-mulch dressing |
| `paper` | [Paper003](https://ambientcg.com/view?id=Paper003) | litter's newspapers, flyers, receipts, wads, cups and noodle boxes |
| `cardboard` | [Cardboard002](https://ambientcg.com/view?id=Cardboard002) | litter's flattened boxes and pizza boxes |
| `vendor_planks` | [Planks012](https://ambientcg.com/view?id=Planks012) | the kit's timber (`PMAT_TIMBER`: A-frames, ledges, boards) |
| `house_brick` | [Bricks097](https://ambientcg.com/view?id=Bricks097) | houses' old stock brick (the pre-war styles); later houses take `facade_brick` |
| `house_render` | [Plaster007](https://ambientcg.com/view?id=Plaster007) | houses' painted render and stucco, stained |
| `house_roughcast` | [Concrete035](https://ambientcg.com/view?id=Concrete035) | houses' pebbledash and roughcast, concrete block |
| `house_concrete_cast` | [Concrete036](https://ambientcg.com/view?id=Concrete036) | brutalist blocks' cast concrete (formwork and tie holes drawn over) |
| `house_concrete_bush` | [Concrete037](https://ambientcg.com/view?id=Concrete037) | brutalist blocks' bush-hammered piers, columns, podiums and towers |
| `house_siding` | [WoodSiding009](https://ambientcg.com/view?id=WoodSiding009) | houses' painted lap siding |
| `house_slate` | [RoofingTiles003](https://ambientcg.com/view?id=RoofingTiles003) | houses' slate roofs |
| `house_concrete_tile` | [RoofingTiles009](https://ambientcg.com/view?id=RoofingTiles009) | houses' concrete-tile roofs, sooted |
| `house_shingle` | [RoofingTiles015C](https://ambientcg.com/view?id=RoofingTiles015C) | houses' shingle roofs (ambientCG has no asphalt shingle) |
| `house_clay` | [RoofingTiles014B](https://ambientcg.com/view?id=RoofingTiles014B) | houses' plain clay roofs; barrel and glazed tiles take `roof_tiles` |
| `house_sheet` | [CorrugatedSteel003](https://ambientcg.com/view?id=CorrugatedSteel003) | houses' corrugated sheet roofs |

The lobby woods and white marble (`wood_mid`, `wood_dark`, `wood_light`, `marble_white`) also
carry an `albedo_mean` and grain `params`, so they serve as grain too: arcology timber soffits,
decks, counters and crates, lobby timber doors and vanities, and the floors and desks of rooms
seen through windows. Those rooms are found per pixel along the view ray, where no screen
derivatives can be taken, so they sample by a footprint instead (`pbrTintLod`, `roomGrain`): the
glass's metres per pixel, grown with how deep into the room the ray went. A lobby's finishes
take the tint alone (`pbrTint`), as their lighting has no normal map; so do the vents' louvres,
plants' gratings and a wing's sweep, whose relief is their own.

Glass, neon, signs, screens, an arcology's spine and unit fronts, and shop shelving stay
procedural, as do the roads out in the land (drawn by the terrain's shader). The land's own
ground cover takes the `land_*` materials (see the terrain, above).

Road markings and manhole covers stay procedural masks. `layer()` paints them over the base
surface, whether textured or procedural. Within the mask it blends in the coat's colour and
roughness, and returns the normal and AO to the geometric ones, because paint fills the
asphalt's relief. Any future decal (kerb paint, stains, puddles) can follow the same pattern.

To add a material from an ambientCG download (any resolution):
1. Pack it: `build/pbr_pack <download>/<Name>_4K-PNG assets/textures/<folder> 2048`. This
   reads `_Color`, `_NormalGL`, `_Roughness`, and `_AmbientOcclusion` / `_Displacement` /
   `_Opacity` when present (the opacity goes into the albedo's alpha). It box-filters them
   down to the given width and writes the three maps, and prints the albedo's mean (luminance
   and per channel) and roughness. The maps are uploaded uncompressed (RGBA8, about 5 MB a map
   at 1024 with mips, 21 MB at 2048), so 1024 is enough for anything repeating every few metres.
   The `.blend`, `.mtlx`, `.tres`, `.usdc`, `_NormalDX` and preview files are not needed.
2. Write `assets/materials/<name>.json`, naming the maps and giving the properties
   (`paving_stones.json` is an example). Build: CMake picks the file up and defines
   `PBR_<NAME>`. `material_test` checks the file.
3. In the shader (the helpers are in `shaders/pbr.glsl`, shared by the city and the terrain), guard the surface with `pbrLoaded(PBR_X)` and call
   `samplePBR(PBR_X, st / pbrTile(PBR_X), T, B, n)`. `T` and `B` are the world directions of
   image right and image up. The paving branch in `shadeGround` is the example.

To change a material's look (its scale, its brightness, what stands in its puddles), edit
its file; every surface that uses it follows.

#### Models (`assets/models/`, `src/city/models.c`, `tools/model_pack.c`)
Authored content is an asset file read at run time, never data compiled into the code: only
what the engine generates procedurally lives in the source (see "Assets" in
`docs/code-structure-and-terrain-guidelines.md`). A model is `assets/models/<name>.glb`, a
glTF 2.0 binary holding the mesh alone: one indexed triangle primitive with positions, normals
and texture coordinates, in metres, standing on y = 0, centred, its front to +z. Its
materials are only names, the authored materials that shade it (`assets/materials/*.json`),
so its textures go through the material pipeline like every other surface's. The primitive's
own material is the first; a model may list more as the file's variants
(`KHR_materials_variants`), its liveries, all baked to the one mesh's texture coordinates, and
each piece set down wears one, picked by its seed (the bins and dumpsters have two each). The
models are read once at startup (`models_load`), before any chunk is generated; a missing one
leaves out what would have used it (the lobby sofa falls back to its boxes), and
`material_test` checks every model reads, stands where it should and has its materials.

The street furniture and the lobbies' sofa were made from textured `.glb` files. The
files these came from are scans, or made like them: up to a million triangles in hundreds of
texture islands, each tessellated on its own, so nothing can simplify them and keep their
texture coordinates. `model_pack` starts again: it simplifies the shape alone (meshoptimizer),
unwraps the result into a new atlas (xatlas), and bakes every texel of it from the original,
casting a ray from the new surface into the old: the base colour, roughness and metalness,
the normal (the original's normal map included) in the frame the shader rebuilds from the
surface's derivatives (`modelFrame`), and ambient occlusion. A model of a few hundred
triangles comes out looking like the original, in one material however many it had:

```
build/model_pack "<Downloads>/3d assets/mailbox.glb" mailbox --width 0.56 --stretch 0.15 0.56 --tris 700 --tex 1024 --floor
```

It writes `assets/models/<name>.glb` (`--yaw` turns the model so its front is +z) and
`assets/textures/<material>/{albedo,normal,orm}.png`, the orm's blue the metalness rather than
a height; the material is `<name>` unless `--material` names it. `--livery IN.glb NAME` adds
a livery: another file of the same shape near enough (the same bin in other paint), placed
as the first and baked onto the same mesh as material `NAME`, so one mesh serves both and
what the second has that the mesh hasn't (a dent, a bent panel) shows in its maps alone. `--height`, `--width` or `--depth` scale it to
size; `--stretch Y DY` lengthens whatever passes through height Y, as the post box's post was
(`--stretch 0.15 0.56`) to bring its slot to 1.15 m; `--floor` lets the ground occlude it;
`--glow` bakes an emissive map of the pale figures on its front (the signal head's hand and
walking man); `--preview` draws it from four sides. The models' commands:

| Model | Options |
|---|---|
| `bollard` | `--height 0.95 --tris 300 --tex 512 --floor` |
| `litter_bin` | `"litter bin a.glb" --material litter_bin_a --livery "litter bin b.glb" litter_bin_b --height 0.95 --tris 600 --tex 1024 --floor` |
| `mailbox` | `--width 0.56 --stretch 0.15 0.56 --tris 700 --tex 1024 --floor` |
| `dumpster` | `"dumpster a.glb" --material dumpster_a --livery "dumpster b.glb" dumpster_b --width 1.6 --tris 800 --tex 1024 --floor` |
| `aircon` | `--width 0.8 --tris 722 --tex 1024` (already low-poly: kept whole) |
| `crossing_sign` | `--width 0.56 --tris 250 --tex 512 --glow` |
| `crossing_button` | `--height 0.3 --tris 200 --tex 512` |
| `sofa` | `--width 2.2 --tris 1600 --tex 1024 --floor` |

`--lods N1,N2` makes coarser levels as well, each simplified and baked from the original rather than from the level before,
all into one atlas (the coarser at a lower density); the file then holds named meshes, `lod0` to `lod2`, which `MODEL_NAMES`
names as `<name>:lod0`. `--variant K NAME` bakes the file's own material K as a livery, `--panel M NAME` passes what wears
material M through as a mesh of its own, `--frame` keeps the file's frame, `--sheets` is for a file built of panels with two
faces at one place, which otherwise fold away whole, and `--flat DEG` takes a flat panel's own normal where the file
shades it round. Each level prints how much of the exposed surface it has lost.

**The office floors' furniture** (`assets/models/office_*.glb`: 15 models at three levels, from the interior baker's high-poly
ones in `assets_src/interiors`) is packed by one script, which also makes the papers, charts, books, screens, the rug and the carpets:

```
python tools/office_pack.py [--only chair,desk] [--check]       # model_pack built; about 10 minutes for all of it
python tools/office_pack.py --carpets DIR                       # the carpets, from a folder of ambientCG downloads
build/interior_bake --compare <dir> --maps build/office         # each beside its high-poly model, path traced
build/NeonCity --furniture [ROOMS]                              # all of it set out in a test room
```

Its maps are KTX2 files, already block compressed with their mips (BC7, and BC5 for the normals), a quarter of a PNG's memory
on the GPU; a material may name either kind (`src/render/material_def.h`). They are in Git LFS. See
`docs/explorable-interiors-target.md`, "The furniture in the game".

**The urban pod** (`assets/models/urban_pod.glb`), the one test car, is a set: one file holding named meshes
(`body`, `glass`, `door_left`, `door_left_glass`, `door_right`, `door_right_glass`), named in `MODEL_NAMES` as
`urban_pod:body` and so on; a door's mesh node carries its hinge in its extras (`{ "hinge": [x, y, z], "axis":
[x, y, z], "open": 68 }`, `Model.hinged`). It is made from a generated `.glb` (one mesh, one base colour, no doors
of its own, only the holes for them) by `tools/car_pack.py` (numpy, scipy, Pillow):

```
python tools/car_pack.py "<Downloads>/3d assets/urban pod.glb" [--height 1.55] [--open 68] [--preview DIR]
```

It finds the canopy (the black roof: dark, high, seen from outside, then grown over its edges) and makes it the
glass mesh, takes away the dark inner layer under it, fills the open rear window, smooths the body's faceted
normals, and builds each door to fit its hole: its outline the hole's shut line from a side view, its outside the
body's surface continued across the hole, closing flush, its inside held clear of the frame behind it, its window
above the belt line, hinged at the front of the hole by the wing. The doors are painted into their own atlas
(`urban_pod_door`: the body's paint with a flush handle outside, a door card inside). The car is drawn as kit
modules (`PMK_V_POD_*`; the body's triangles twice, its cabin seen through the glass) by `src/app/vehicles.c`,
parked at the kerb beside the spawn (`city_spawn_kerb`); the glass goes in a blended pass after the sky
(`kit_draw_glass`, `shadeCar` in `shaders/city/house.glsl`). E opens or shuts the door the walker faces; the body
and open doors stop the walker; `--car-doors open` opens both for captures.

Then add an `assets/materials/<material>.json` for each of its materials, and its name to
`MODEL_NAMES` in `src/city/models.c` (and a `PM_` id in `models.h`); its materials are found
by name from the file.

#### Adverts (`assets/adverts/`, `src/render/adverts.c`, `tools/advert_bake.py`)
The video screens (the rooftop billboards, the giant screens on tall faces and the arcologies'
screens) show authored adverts alongside the procedural scenes. An advert is a manifest,
`assets/adverts/<name>.json`, beside its frames, `<name>.ktx2`:

```jsonc
{
  "frames": "drink.ktx2",      // KTX2: one layer a frame, block compressed, mipmapped
  "fps": 30,
  "weight": 4,                 // its share of screen time on the screens it fits; each procedural scene has 1
  "brightness": 2.0,           // its colours' gain on the panel
  "glow": 0.4                  // the share of each LED's light in its soft glow
}
```

The format is set out in `src/render/advert_def.h`. To add one, bake it from a video:

```
python tools/advert_bake.py "Drink Ad.mp4" drink [--rows 180] [--fps 30] [--format bc7|bc1] [--crop auto|none|W:H:X:Y]
```

The tool reads the video with ffmpeg and numpy. It works on the picture as it is meant to be
seen:
- **Borders:** black bars round the picture are cropped (`cropdetect` over the whole video;
  a bar thinner than 2% of the frame is taken for dark picture and kept).
- **Shape:** the video's sample aspect ratio is applied. `Drink Ad.mp4` is stored 1080x1080
  with a sample aspect of 270:467, so it is a 0.578:1 portrait picture and bakes to 104x180
  LEDs.
- **Resolution:** each frame is reduced to one pixel per LED, `--rows` LEDs high (180 is the
  6-pixel pitch of a 1080-line video), averaged in linear light, as is each mip level below.
- **Compression:** the levels are block compressed, BC7 by default (`--format bc1` halves the
  size again, at some cost in quality), into a KTX2 2D array texture. The frames' mean
  colour goes under the key `NeonCity.mean`.

On the first bake the tool writes a manifest to fill in. The video must be the plain picture:
the screens draw the LEDs themselves. Adding a file reconfigures the build, as for materials:
CMake writes the count into `adverts_list.h` and the names into `advert_names.inc`.

- **Loading:** at startup `adverts.c` uploads each advert's KTX2 as it lies in the file, every
  level and layer, into a block-compressed 2D array texture of its own at its own size. The
  textures are bound as an array (scene binding 10) that each screen indexes with
  `nonuniformEXT`. Playing an advert is choosing a layer from the clock: nothing is decoded,
  uploaded or mipmapped while the city runs, and the cost to a screen's pixel is one texture
  read. The drink advert's 240 frames are a 6.1 MB file and take 10.3 MB of video memory
  (the driver pads the small levels). They load in about 10 ms. This needs BC textures and
  non-uniform indexing (`VkCore.adverts`); without them the screens show only the procedural
  scenes. The properties go into a uniform table (`AdvertTable`, binding 9 of the scene and
  cloud sets).
- **Not video decoding:** hardware decoding (Vulkan Video) would keep only a few frames in
  memory, but the engine would have to parse the stream itself, and screens each run on their
  own clock, so each would need its own decoder. Every decoded frame would also need
  converting and mipmapping each frame. At LED resolution a whole compressed advert is a few
  megabytes, so the frames are kept instead.
- **Screens of its shape:** a screen shows only the adverts whose frames' aspect ratio is
  within 5% of its own (`ADVERT_ASPECT_FIT`, `advertFits` in `shaders/adverts.glsl`); the
  picture fills it edge to edge, never padded, cropped or framed. A screen no advert fits
  shows only the procedural scenes. The giant screens on tall faces are made 16:9 or 9:16,
  the shapes adverts are made in (a tall one is narrowed, not cut short, where its section is
  short); the rooftop billboards and the arcologies' screens are of other shapes. Of the 236
  screens within 6 chunks of the spawn, the portrait drink advert fits the 88 tall ones.
- **Slots:** a screen changes what it shows every 9 s (`ADVERT_SLOT_SECONDS`,
  `src/core/advert_slots.h`), through a burst of static, each screen on its own clock. The
  slot's hash places it on a line of screen time (`advertPick`): the four procedural scenes'
  share first (`ADVERT_PLACEHOLDER_WEIGHT`), then, by its weight, each advert that fits the
  screen. An advert plays once from the end of the static and holds its last frame, so it
  may last up to 8.775 s.
- **The panel** (`shadeAdvert`, `shaders/city/signs.glsl`): one LED per pixel of the frames,
  across the whole screen. Each LED has red, green and blue emitters with soft glows, laid
  out as in the reference LED effect the advert was first made with
  (`rgb_led_billboard_v3.py`, kept outside the repository).
- **Distance:** while a cell spans 3 pixels or more the emitters show; from about 3 to 2 pixels
  only the grid of LEDs does; beyond that the cells merge into the picture, which the baked
  mip chain averages, down to a single colour far away. Each stage gives off the same light
  on average, so the screen doesn't brighten or dim as it recedes. Nothing finer than the pixels is drawn, so the LEDs don't
  shimmer.
- **Clouds:** a screen high enough to light the clouds lights them with its advert's mean
  colour.
- **Missing adverts:** an advert that can't be read is reported on stderr and given no screen
  time. `material_test` checks every advert: its manifest reads, its KTX2 is a BC7 or BC1 array
  with its whole mip chain, levels of the right sizes and a mean colour, and it fits a slot. `city_test --screens` counts the screens round the spawn each advert fits and
  prints `--cam` views of the nearest, close to, at 25 m and at 90 m, each with a `--time`
  that shows an advert.

### Walking (`src/app/player.c`)
Collision runs against the same deterministic block layouts, using circle-vs-footprint tests
against the oriented footprints and sliding along walls. A planned lobby is open: its envelope
(with a gap at the entrance), partitions, cores and furniture collide instead of its footprint. On an office floor being
explored only that floor's own boxes and glass count (`office_push`). Curbs are stepped up and down automatically. A critically damped
spring on the eye height absorbs the 15 cm step and jump landings. The head bob is driven by
distance travelled rather than by time, with one footfall every 0.78 m walking and 1.35 m
sprinting:
- Vertical motion uses an `|sin|` profile: a firm dip at heel strike and a rounded top at mid-stance.
- Lateral sway and a slight roll toward the supporting foot run at half the step rate.
- A small pitch nod follows each footfall.
- The bob fades in and out with speed.
- Idle breathing keeps the view alive when you stand still.
- The view leans slightly into strafes, and the FOV widens a little when sprinting.

`Player.footsteps` counts footfalls, ready for footstep audio.

### Weather (`src/core/clouds.h`, `src/app/weather.c`)
The cities draw the weather to them as mountains do. Over each settlement's footprint and a
3 km border round it (`CLOUD_BORDER`), the rain-cloud deck is whole. Beyond that it breaks up
over 2.5 km (`CLOUD_FADE`) along a ragged line into the clear sky over the countryside.
- **The field:** each frame `weather_frame` passes the `CLOUD_CITIES` (8) settlements
  nearest the camera to the shaders (`FrameUBO.cities`). `cloudCover` and `cityLight` in
  `common.glsl` read them. The city's light reaches the deck only over the city and dies away
  across the border, so the border is the darkest ground of all.
- **The air round the camera:** `FrameUBO.sky` says how much city light the air holds. It
  blends the haze from sodium-lit smog to thin moonlit mist and the haze's density from the
  city's to the land's. It also gives the cloud cover over the camera. Rain and wet streets
  only come from that cover, so it is dry out in the countryside.
- **The deck's ground:** the deck hangs over each settlement's own ground, its core's (`city_settlement_ground`,
  `FrameUBO.cities[i].w`): its heights (115-670 m, `DECK_OVER`, `clouds.comp`'s underside and sheet) count from
  there, so a city on raised ground has its deck as high over its streets as Los Angeles has. Between two
  settlements it runs from one's ground to the other's, each weighed by `(DECK_BLEND / (DECK_BLEND + how far beyond
  its footprint))^4` (`DECK_BLEND` 2 km; `cityEdge(rel, datum)` in `common.glsl`, `weather_frame` at the eye). The
  signs' and flares' lights kept for the cloud (`in_deck`, `mesh_emit.c`) count from their settlement's ground too.
- **Over the deck:** ground, or an eye, from `DECK_OVER` (330 m) over the deck's ground up through the deck's top
  (670 m) stands out of it (`landSky` in `terrain/ground.glsl`, `weather_frame`): a hill over the cities' cloud is
  sunlit and dry, and moonlit at night rather than lit from the cloud below it.
- **Moon and stars** (`sky.frag`): the real moon over the camera's place on the planet
  (`MOON_DIR`), with an aureole in clear air. It is a directional light infinitely far off, and
  it faintly lights the land and roads beyond the clouds (`groundLight` in
  `terrain/ground.glsl`). Out of the clouds it casts shadows on the land, its roads and its grass, and into
  the caves (see Shadows, "The moon"). It also silvers the clouds from above. Behind it is a procedural star
  field: a jittered grid over a cube, with power-law brightness, colours from blue-white to
  orange, and twinkling near the horizon. Both are dimmed by the clear air and the haze they shine through (see
  Sky).
- **The world clock** (`src/app/sky_clock.c`): UTC, as a Julian date. It is the system's UTC, running at 1x;
  `--utc YYYY-MM-DDTHH:MM` starts it at that instant instead. A `--shot` holds it, at `--utc` or else at
  `SKY_CAPTURE_UTC` (Christmas Eve 2026 in Los Angeles, the full moon 24 degrees up in the east-north-east, near
  where the moon used to stand fixed), so captures stay comparable. From the clock the sun (NOAA/Meeus low precision),
  the moon (Meeus's truncated series, with its parallax from the camera's place) and the sidereal angle are worked
  out in the planet's Earth-fixed frame, so every place has its own hour: night in New York is not night in Moscow.
  They are turned into the frame's axes at the eye (`sky_ubo` in `main.c`): `frame.moon` (its light against a full
  moon's, from its phase by Allen's law and fading as it sets), `frame.sun` (it lights the sky and the air (see
  Sky), the land, the clouds and the city (see Day and night), and the moon's disc, so its phase and the tilt of its
  terminator are tonight's) and `frame.starsTurn` (the star cube
  is fixed in the equatorial frame and wheels about the pole). `MOON_LIGHT` is `MOON_FULL` times the moon's light;
  a set or new moon throws neither light nor shadows. Each run prints one `sky:` line: the instant, the place, its
  local solar time, the sun's and moon's altitude and azimuth, the moon's phase. `sky_test` (ctest
  `sky_ephemerides`) checks the clock and the ephemerides against Meeus's worked examples, a full and a new moon,
  the eclipse of 2024 April 8, sunrise in New York and in Moscow on one day and the solstice's noon at Greenwich;
  `sky_test --at UTC LAT LON` prints the sky anywhere, `--find` searches for a capture instant. It is DN0 of the
  day/night roadmap.

### Sky (`src/core/atmosphere.h`, `src/render/atmosphere_gpu.c`)
The sky follows the sun and the moon: blue by day, gold and red as the sun sinks, the twilight's purple and blue after
it has set, and by night the moonlit air's faint blue over the stars (DN3 of the day/night roadmap). Two layers:
- **The clear air:** the Earth's (Hillaire, "A Scalable and Production Ready Sky and Atmosphere Rendering Technique",
  2020): Rayleigh scattering thinning over 8 km, aerosols (Mie) over 1.2 km, ozone absorbing round 25 km, 100 km deep
  over the planet's sphere. Its look-up tables are compute passes (`shaders/atmo_*.comp`, all four in the frame's
  first 0.02-0.03 ms, "air"): the transmittance to the top of the air (256 x 64) and the light scattered many times
  (32 x 32, Hillaire's psi_ms) are made on the first frame; each frame the sky round the eye (192 x 108, its rows
  packed towards the horizon) is marched in 32 steps, lit by the sun (`SUN_ILLUMINANCE` 2560 units, 128 000 lux,
  above the air) and by the moon at `MOON_AIR` (a quarter) of its lifted light, once and many times, with the
  planet's shadow. `sky.frag` reads it, and adds the sun's disc (its real 0.27 degrees, limb-darkened, as bright
  as the 16-bit target holds), the moon and the stars, all seen through the air's transmittance, so they redden and
  dim towards the horizon.
- **The air at the eye:** one compute group then works out the sun's and the moon's light at the eye through the
  air (reddened as they sink, gone once their discs have set) and the mean radiance all round (the sky above, the
  lit ground below). It is copied back to the CPU like the exposure and reaches every shader a couple of frames
  late as `frame.air` (`AIR_SUN`, `AIR_MOON`, `AIR_SKY`). The shot's log prints it on an `air:` line. The fog of
  every surface that reaches far (`airFog`: the land and the planet's patches, the proxies, the city, the grass)
  takes the clear air between it and the eye: its transmittance and its in-scattered light, Rayleigh and Mie thinning
  with height and integrated exactly along the sight line, lit by those three, so distant land turns blue by day.
- **The smog:** the haze of the cities and the land (`hazeAmount`, `CITY_HAZE`, `TERRAIN_HAZE`) stays, much thicker
  than the clear air's aerosols, and is what fog mixes into (`hazeColor`). It holds the night's own glow
  (`nightGlow`: the sodium-lit smog near a city, the airglow out in the countryside), and the light of the sun, the
  moon and the sky scattered in it (`smogLight`: Henyey-Greenstein, g 0.6, albedo 0.9), so it is a white haze by
  day with the sun's aureole round it, gold at sunset, and the moon's glow by night. Under the cities' cloud only
  `DECK_DAYLIGHT` (0.14%) of the daylight reaches it (`daylightThrough`, from the cover over the camera, none once
  the camera is up out of the deck: see Weather). Over the cities' cloud the smog stops at the deck's top, an
  inversion capping it (`hazeMeanCapped`, `FrameUBO.smog`): the line of sight's heights clipped to under the top,
  the top and the cover taken at the line's higher end (the eye looking down, the far end looking up), so from the
  hills or the air the deck and the city under it are no longer whited out by sunlit smog; out in the countryside
  the land's smog is as it was. The planet's patches' haze distance (`planet_haze`) takes the cap over the eye. The sky low down is the smog's: the sky mixes into it as `hazeAmount` along the line of sight reaches
  out (`skyClear`), so the horizon is the haze's colour and the land beyond the view distance dissolves into it.
- **Sunlight on the land** (DN4): the directional light that cast the moon's shadows (`frame.dirLight`,
  `shaders/terrain/dir_shadow.glsl`) is the sun while it stands above -4 degrees and the moon below. The moon's light
  on the land fades in as the sun sinks on to -8 degrees (`frame.dirMix`, `src/render/renderer.c`), so its shadows
  never pop in while it is much of the light. The penumbra is the light's own disc. The sun's light on the land is
  `AIR_SUN`, through the air as the eye sees it, so it reddens and dims as it sinks, and a point checks its own
  horizon from its own height (`sunOverAt`): low land loses the sun before the eye does. The sky's light is the
  sky-view table's radiance above the horizon as L1 spherical harmonics, summed by the same compute group
  (`frame.air[4..7]`, `skyIrradiance`): blue from overhead, brighter towards the sun, and nothing from below. On top
  of it the land round gives back 15% of the light on level ground on to faces turned down (`LAND_BOUNCE`). Under
  the cities' cloud the daylight is `deckThrough` = `DECK_DAYLIGHT` to the power of the cover, spread over the
  deck's underside as an overcast with no sun and no shadow (`landDaylight`). This reaches the land, the roads, the
  planet's patches, the land's grass (the sun's light through the blades and their sheen) and the caves (the sun
  traced into a mouth as the moon is; untraced, it falls off as the sky they see to the fourth power, and a face of
  the rock turned from the sun takes none of it, whatever its bumps). The wet ground reflects that sky
  (`skyRadiance`, smooth) and takes the sun's glint. The far city's stand-in ground (`groundUrban`) is a grey asphalt
  under the deck by day. The night is unchanged: the moon and the stars light the land as before (the night views
  against DN3 differ by what two runs of one build do; the moonlit countryside is 0.1-0.2 levels lighter for the
  moonlit sky's own light). The band at the chunks' edge (`edgeFog`) is now on the land only over the settlements
  and a kilometre round them (`terrainFog`): out in the countryside it stood by day as a white wall 1.9 km off all
  round, and nothing is handed over there.
- **Captures** over the mountains NW of the megacity (the shot's `--utc`), before the land was lit (DN3):
  noon, a white hazy horizon under a blue sky, EV 14.5; the afternoon sun at 20 degrees, its disc with a
  white aureole, the sun's light at the eye (2195, 1781, 1301); at 4 degrees, gold (1440, 676, 191), EV 12.6; as
  it sets, an orange band and a violet sky, EV 9.3; civil twilight at -5.5 degrees, violet with the first stars,
  EV 4.7; nautical twilight, a dark blue sky and a red line on the horizon, at the night's exposure. The night views
  against the build before (the spawn, the street, the built edge) differ by less than two runs of one build do; the
  moonlit countryside's sky is a little bluer, its stars fading towards the horizon. `--preexpose` +/-8 leaves a day
  view unchanged (mean difference 0.02).

### Clouds (`shaders/clouds.comp`)
Rain clouds hang over the cities: a nimbostratus deck whose underside sits around 200 m, with
torn scud drifting beneath it. The deck swallows the tops of the tallest towers.
- **Noise:** a tileable 128³ Perlin-Worley/Worley noise volume, built once on the GPU at
  startup (`cloud_noise.comp`). It shapes the deck's billows and erodes their edges.
- **Shape:** cover comes from a slow 2D field, so the deck is mostly overcast with thinner
  patches and breaks. The underside undulates and sags lower where the cloud is heaviest.
  The scud runs faster than the deck.
- **Lighting:** at night the clouds are lit from below. Each march step looks down through
  the cloud toward the street, and adds multiple-scattering octaves and a falloff with
  height, so low bulges and scud glow sodium-orange (tinted by neon in places) while the
  body stays dark.
- **By day** (DN5 of the day/night roadmap): the deck is a thick, sooty storm cloud. The daylight on its top (the
  sun's on level cloud and the clear sky's, `gDayTop`) diffuses down through it and dies away with the optical depth
  above as exp(-`DECK_K` od), `DECK_K` set so a whole column (about 3 deep, `DECK_COLUMN`) lets through
  `DECK_DAYLIGHT`: its top sends back about a third of the light on it, and its base shows `DECK_DAYLIGHT` (0.14%)
  of it in the deck's colour (`deckTint`): the same overcast the street is lit by (`deckLight`). The sun scattered
  once (`DECK_ALBEDO` 0.5, a forward and a backward Henyey-Greenstein lobe) lights its tops and the flanks turned to
  it, and silvers a thin edge with the sun behind it; towards the sun its light is followed 3 km (`SUN_RUN`), the
  cover along the way running to the cities' cloud's at the end, so a low sun gets in at the ragged border. The
  night's look was made on a thinner, broken deck (a column about 1 deep, 0.2-1.5, measured), so the march carries
  two transmittances: the city's glow, the moon and the signs are seen through the cloud as before, and the daylight,
  and what lies behind the deck by day, through the day's deck: the billows twice as thick (`DECK_DENSE`), and
  between them, from the underside up to `SHEET_TOP` (430 m), a sheet 4 deep (`SHEET_OD`) where the cover is whole,
  thinning with it, so the day's deck lets through `DECK_DAYLIGHT` to the power of the cover, as the land assumes.
  `gDayMix` crossfades the two through twilight; a night frame is what it was. A step that goes opaque is lit a
  mean free path past its start, not at its jittered sample, or the sheet's top dithered from afar. Past
  `CLOUD_REACH`, by day, a flat sheet stands for the deck (`farDeck`: at `SHEET_TOP` seen from above, at the
  underside from below, as opaque as the cover makes it), so the land under a far city's cloud doesn't show through
  dark. The clear air between the eye and the cloud (`airLight`, at the mean distance the cloud's light came from)
  blues and dims a far deck as it does the land. The rain mist also scatters the grey light under the deck by day.
  Captures (`--cam` views over Los Angeles, `--utc` from noon to sunset): in the street a dull grey-mauve storm sky
  between the towers where the clear sky shone white through the deck before; looking up at the built edge a heavy
  overcast, lighter where it thins towards the border; at sunset the twilight no longer shows through, the city's
  glow holds the sky. From the hills and the air the deck's top is white in the sun, gold at 4 degrees. The night
  against the build before (spawn, street, built edge, looking up, the belt, a hill) is within two runs of one
  build, but for land standing above the deck (see Weather). The cloud pass costs the same: looking up from the edge
  1.8 ms by day and by night, the street 0.74-0.78 ms at night against 0.76.
- **Signs:** neon signs and video screens high enough to reach the clouds also light them
  in their own colour. They flicker with the sign and change with each screen's advert (an
  authored advert's mean colour, `adverts.glsl`).
  `city.c` records each one as a sky light (position, facing, power = radiance x area) while
  building the chunk. Each frame `chunks_sky_lights` gathers those near the camera into a
  grid of 100 m cells, so each march step only tests the few signs around it.
- **Haze:** each step is fogged by its own distance, so the deck dissolves into the haze at
  range. Out in the countryside the band at the chunks' edge is left off the clouds, so a
  city's clouds stand on the skyline.
- **Extent:** each ray is marched only over the cities' cloud (`cloudSpan`), out to
  `CLOUD_REACH` (30 km) across the ground. Past 9 km it takes 40 coarse steps, and only while
  the haze leaves something to see.
- **Rendering:** the march runs at half resolution against the scene depth (a sample-zero
  resolve of the MSAA depth). A depth-aware upsample (`cloud_composite.frag`) then blends it
  over the HDR scene, so cloud never smears across a tower's silhouette.

### Light and exposure (`src/core/light_units.h`)
The lighting works in the engine's own units, now pinned to physical ones so that daylight can join the night.
- **The anchor:** one unit of irradiance (what the lighting sums: a light's colour times its falloff) is
  `LIGHT_LUX` = 50 lux. It is measured on the street lamps, the light the city is built round: under a sodium head
  the street gets 0.91 (`lampFalloff` 1.75 at 7.1 m, times `lampColor`'s luminance 0.52), which is about 45 lux, as
  under a lamp on a lit main road. Lambert's 1/pi is left out of the lighting (diffuse is albedo times irradiance),
  so one unit of radiance, what the scene target holds, is `LIGHT_NIT` = 50/pi = 15.9 cd/m2.
- **The night against it:**

  | | engine | physical | real |
  |---|---|---|---|
  | under a sodium lamp (LED: 1.2) | 0.91 | 45 lux | 20-50 lux |
  | a full moon high up (`MOON_FULL`'s luminance) | 0.35 | 17 lux | 0.25 lux |
  | the clear night sky (`STARLIGHT`) | 0.002 | 0.1 lux | 0.0015 lux |
  | the city's fill (`ambientLight`) | 0.007-0.009 | 0.4 lux, twice that near the ground | |
  | the deck's underside (`CLOUD_DECK`) | 0.061 | 1 cd/m2 | 0.2 cd/m2 at the brightest |
  | the city's low haze (`nightGlow`) | 0.059 | 0.9 cd/m2 | |
  | the sun above the air (`SUN_ILLUMINANCE`); at the ground, 32 degrees up | 2560; 2350 | 128 000; 117 000 lux | 128 000; ~100 000 lux |
  | the noon sky all round (`AIR_SKY`, 32 degrees) | 105 | 1700 cd/m2 | |
  | noon under the whole deck, open level ground (`DECK_DAYLIGHT` of sun and sky, 32 degrees; DL1) | 1.75 | 85 lux | a storm sky's 100-1000 lux, a dark one's less |
  | the light on a lobby's floor | 0.55 | 27 lux | 200-500 lux |

  So the moon and the stars are about 70 times the real ones (`NIGHT_LIFT`): a game's night, which the eye's
  adaptation to the dark would give and a tone curve can't. The lobbies and offices go the other way. The impostor
  kit's fittings are photometric (lumens; docs/interior-impostors.md section 16), and a bake's radiance is 0.01 of a
  cd/m2. The modules' `bake_scale` of 0.375 makes one bake unit 0.375 of an engine unit, so a kit's light lands at
  about 1/17 of its real brightness against the lamps. That matches the lobbies, whose panels it was calibrated
  against. What the eye sees of a fitting is capped at 4 (`BAKE_VISIBLE_CAP`, 64 cd/m2). The sun on the land at
  32 degrees (DN4) is about 2070 units (100 000 lux), and the clear sky's light on level ground
  about 165 (8000 lux, blue: 92, 170, 329; the shot's `air:` line prints it).
- **Exposure:** the photographic convention (Lagarde and de Rousiers, "Moving Frostbite to PBR"). At EV100, a
  luminance of 1.2 x 2^EV100 cd/m2 is taken to 1 before the tone curve, so the multiplier on the engine's radiance
  is 2^(`EV100_REF` - EV100). `EV100_REF` = log2(15.9 / 1.2) = 3.73 is the exposure the night was tuned at, which
  takes one unit to 1. `--ev EV100` holds it there; higher is darker.
- **Auto exposure** (`src/render/exposure_gpu.c`, `shaders/exposure_meter.comp`, `exposure_adapt.comp`; DN2): the
  eye adapts to the scene. Once the clouds are in the scene target, the meter puts every other pixel's luminance
  (each way, back in the engine's units) into a 128-bin log2 histogram, weighted 4:1 to the middle of the screen.
  One workgroup averages it between the 50% and 95% marks of the weight, so the dark half of a night view (sky,
  unlit walls) doesn't drag the exposure up, nor a few lamp heads down. That is the metered EV100,
  log2(L x 100 / 12.5) with L in cd/m2. The **key** turns it into the exposure the eye settles on. Through the night
  it follows the scene by a third of a stop a stop (`KEY_NIGHT_SLOPE`) from `EV100_REF` at 2.75, which is what the
  streets meter. Above `KEY_DUSK_EV` (5) it follows a stop a stop, as a camera would by day. Under the cities'
  cloud by day it settles `KEY_GLOOM` (0.8) of a stop darker, as the deck's cover over the eye and the sun's height
  say (the push constant `gloom`, `exposure_gpu.c`; DL1): a storm day shown as the night is, about a stop under its
  meter, so the lamps, signs and windows lead. None by night or out in the countryside. The result is held
  between `EXPOSURE_MIN` 2.7 and `EXPOSURE_MAX` 16. The eye moves to it exponentially, 3 a second to a brighter
  scene and 1 to a darker one. The state stays on the GPU, and the composite reads it the same frame. Each frame
  slot copies it back to the CPU, which pre-exposes the next frames with it a couple of frames late. The
  composite multiplies by the eye's exposure over that pre-exposure, which is near 1 while the eye is still.
  At night (the captures' clock, `SKY_CAPTURE_UTC`):

  | view | meters | shown at |
  |---|---|---|
  | the spawn in rain | 3.36 | 3.94 |
  | the street under the towers (`--cam 1139.3 268 1.7 32`) | 2.75 | 3.73 |
  | a facade at level (`--cam 1139.3 262 1.7 0 20`) | 1.73 | 3.37 |
  | the built edge (`--cam -3400 -13300 0 -8`) | 2.78 | 3.74 |
  | the mountains, flying and on foot | 0.41-0.65 | 2.91-3.00 |
  | looking out of a cave's mouth | 0.51 | 2.94 |
  | looking into a cave; deep in one | -3.70; -11.0 | 2.70 (the floor) |

  So the night is where it was tuned, give or take half a stop, and the moonlit land shows about 0.8 of a stop
  brighter. A cave gets one stop more than the night's tuning and no more, so its dark stays black. The threshold
  and Karis weights of the bloom, and the knee and clamp of the reflections, are levels of the exposed image,
  so they look the same at any exposure. So is the grade, which works on the exposed colour. A `--shot` takes the
  eye's exposure for its view at once. A `--walk` capture adapts as it walks. `--ev` meters and prints the view but
  holds the exposure. The shot prints the EV100 shown, the eye's target and the metered EV. The window title shows
  the EV100. The tone curve is still the ACES fit: at noon and with the sun 20 degrees up over the lit land (DN4) nothing clips (frames average 93-108 of 255), so it stays.
- **Pre-exposure** (Frostbite's): every pass that writes colour multiplies it by the frame's pre-exposure
  (`frame.exposure.x`) as it writes, so the 16-bit targets hold numbers near 1 by night and by noon alike, never a
  sun's 1e9 cd/m2 or the starlight's 1e-4. The lighting itself stays in the engine's units. A scene shader's
  shading is `shadePixel`, and `EXPOSE_OUT` (`common.glsl`) is its `main`: it calls it and exposes what it wrote, so
  an early return can't skip it. The clouds and the rain mist (`clouds.comp`) and the screen-space reflections
  (`ssr.comp`, `ssr_apply.frag`) expose what they store. The passes that compare the targets with a fixed level
  take the pre-exposure out first: the reflections' knee and clamp, the bloom's threshold, Karis weights and clamp,
  and the rain's own glint in the composite. The composite multiplies by the exposure over the pre-exposure, which
  is 1. `--preexpose STOPS` is the check: it writes the scene that many stops off and has the composite take them
  back out, so the frame must not change. A pass that missed the pre-exposure shows up 2^STOPS too bright or too
  dark. At +8 and -8 stops, captures of the street in rain, the towers, a steam vent, the refinery's flares, the
  mountains and a cave stay within the noise between two runs at 0 (DN1).
- **The display** (`vk_create_swapchain` in `src/render/vkcore.c`, `composite.frag`; DN8): SDR unless `--hdr` is
  given and the window's display offers HDR, which on Windows needs its HDR switch on. HDR10 is taken first
  (`A2B10G10R10` with `VK_COLOR_SPACE_HDR10_ST2084_EXT`: BT.2020 primaries, PQ to 10 000 nits), else scRGB (fp16,
  linear BT.709, 1.0 = 80 nits, which Windows converts); the startup line `Display:` says which, or lists the formats
  offered when neither is. `--hdr PAPER PEAK` sets white paper's brightness (default 203 nits, BT.2408's reference
  white) and the display's peak (default 1000 nits); the peak goes to the display as HDR metadata
  (`VK_EXT_hdr_metadata`) where the driver has it. Nothing is read from Windows' own settings. The tone curve is the
  SDR one (the ACES fit) up to 0.8 of white paper, and above it an exponential shoulder that leaves the knee at the
  ACES fit's slope and runs on towards the peak (`hdrTone`). So everything SDR shows below 0.8 (the night's
  streets, walls by day, the sky) is shown the same, at white paper's nits; only what SDR squeezes into its top
  fifth opens up: lamp heads, lit offices and signs at night (up to 3.3 white papers, 660 nits, at the spawn), the
  sun's disc by day (4.4). Checked on both formats against an SDR shot of the same view: below the knee the mean
  luminance matches within the run-to-run noise. The grade, vignette and grain work on the tone curve's output
  either way. Windows' HDR switch flipped while the game runs gets a new swapchain in the new format (the
  composite's pipeline is rebuilt). A `--shot` of an HDR swapchain decodes it back to linear BT.709 in white
  papers and saves it as `FILE.hdr` (Radiance), beside the BMP, which is that clipped at white paper: an HDR
  frame's highlights as SDR would clip them, not the SDR tone curve's frame. Captures run SDR.

### Day and night
The world runs on the real clock (`--utc` to set it), and everything lit follows the sun, the moon and the cities'
cloud (the day/night roadmap, DN0-DN9; ~/.claude/plans/day-night-cycle.md has each step as built). Where each part is:
- **The clock and the bodies:** Weather, "The world clock" (DN0).
- **The units, the exposure, the display:** Light and exposure (DN1 the anchor and pre-exposure, DN2 the eye,
  DN8 HDR).
- **The sky, the air and the smog; the sun on the land:** Sky (DN3, DN4).
- **The deck by day:** Clouds, "By day" (DN5). Under the cities' cloud the daylight is `DECK_DAYLIGHT` (0.14%, DL1/DL3) of the
  open sky's, the same number for the land, the deck's base, the city and the haze.
- **The city by day and on its own clock:** Streets and light, "By day" (DN6) and "The city's clock" (DN7).

**What it costs** (RTX 4080 SUPER, 1600x900, MSAA x4; the best of two runs of a `--shot`'s 64-frame mean, ms; the
night is the captures' clock, the day over Los Angeles on 24 December 2026: dawn with the sun just up, noon at 32
degrees, 4 degrees low, and the sun setting):

| view | night | dawn | noon | 4 degrees | sunset | what moves |
|---|---|---|---|---|---|---|
| the spawn in rain | 7.26 | 7.62 | 7.29 | 7.40 | 7.29 | the city pass's noise (3.9-4.3) |
| the street under the towers | 7.08 | 7.08 | 6.88 | 6.95 | 6.96 | |
| the built edge (`--cam -3400 -13432 180 -8`) | 7.99 | 8.21 | 8.30 | 8.27 | 8.81 | clouds 1.75-1.99, city 4.3-4.9 (0.3-0.45 between runs) |
| looking up at the edge | 2.64 | 2.74 | 2.83 | 2.86 | 2.74 | clouds 1.91-2.13 |
| over the border, 1.5 km up | 1.23 | 1.27 | 1.33 | 1.51 | 1.74 | terrain 0.35 -> 0.73 as the sun sinks |
| the mountains on foot | 1.69 | 1.72 | 1.65 | 1.83 | 1.66 | |
| flying over the mountains | 1.70 | 1.79 | 1.65 | 2.14 | 1.64 | terrain 0.93 -> 1.19 at 4 degrees |
| just inside a cave's mouth looking out | 1.49 | 1.42 | 1.37 | 1.22 | 1.18 | caves 0.30 by the moon, 0.12-0.17 by the sun |

So the day costs what the night does, but for the land under a low sun: the shadow march in the clipmap's heights
(`dirMarch`) climbs above the highest ground later on a shallow ray, so it takes more steps: a quarter of a
millisecond at most. The air's tables are 0.02-0.03 ms a
frame. Against M11e's night (before the roadmap) the land is about 0.15 ms dearer (flying 1.51 -> 1.70, on foot 1.53
-> 1.69: the clear air's fog and the sky's light) and the city the same within its noise. The worst frame of all is
still the built edge, at 8.0-8.8 ms, the city and its clouds as before.

### Frame
1. The air: the sky round the eye and the air's light at the eye (compute; the transmittance and multiple-scattering tables on the first frame).
2. Streaming: uploads, bottom-level structures for new chunks, compaction, the frame's top-level structure.
3. Shelter map: the city round the camera rendered from above, depth only.
4. With shadows: the depth prepass, then the shadow rays and their filter (compute).
5. MSAA x4 HDR scene and reflection G-buffer, resolved (colour averaged, depth sample zero).
6. Sky, drawn into the empty depth: the clear air's light, the sun, the moon and the stars through it, the haze low down.
7. Screen-space reflections on the wet streets: a compute trace, then a streaked additive blend.
8. Clouds and rain mist: half-resolution compute ray march over the cities' cloud, blended into the HDR target with a depth-aware upsample.
9. Auto exposure: the scene's luminance histogram, then the eye's adaptation (compute).
10. Compute bloom: a 13-tap Karis-averaged downsample chain, then a tent upsample.
11. Composite: falling rain, the eye's exposure, a teal/orange grade, ACES tonemapping (with an HDR shoulder on an HDR display, then encoded for it), vignette, slight chromatic aberration and film grain.

## Extending
- **Environment** (rain, wet streets, fog volumes, weather): the clear air is `src/core/atmosphere.h` and
  `shaders/atmosphere.glsl` (see Sky); the haze lives in `hazeColor` / `fogAmount` / `airFog` in `shaders/common.glsl`. The cloud deck's height, cover,
  wind and glow are the constants at the top of `shaders/clouds.comp`. Where the clouds
  gather is `src/core/clouds.h`. The moon (`MOON_DIR`, `MOON_LIGHT`) is in `common.glsl`. The
  clock and the sun's and moon's places are `src/app/sky_clock.c`; the sun's strength (`SUN_ILLUMINANCE`) is in
  `atmosphere.h`, the share of daylight under the cities' cloud (`DECK_DAYLIGHT`) in `clouds.h`, and the units, the
  night's lift and the exposure's key in `src/core/light_units.h` (see Day and night). The procedural road's slickness is
  the `specK` term in `shadeGround`. The textured road's sheen follows its roughness map under
  GGX; wet streets are the next step (`TODO.md`).
- **Pool size and view distance**: `POOL_PAGES` and `VIEW_DISTANCE` in `src/core/common.h`.
  The default pool is 504 MB. What a chunk's meshes cost sets how far its chunks reach before
  proxies stand in (`relax_reach`), so more geometry on every building wants a larger pool.
- **Assets**: authored content (textures, materials, models) is a file in `assets/`, read at run
  time through its shared pipeline; never compile it into the code. See "Assets" in
  `docs/code-structure-and-terrain-guidelines.md`.
- **A different city**: change `WORLD_SEED`. For a different layout, change `TOWN_SIZE` and
  `NBHD_SIZE` in `src/plan/plan.h`, the block sizes in `process_piece`, and the zoning rules in
  `zone_for` (`src/plan/plan.c`). `build/city_map` renders the result from above.
