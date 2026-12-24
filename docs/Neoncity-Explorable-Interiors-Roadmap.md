# Neoncity: Explorable Building Interiors Roadmap

## Vision

Extend Neoncity so that selected procedurally generated buildings can be
entered and explored as fully realised interior spaces.

The feature should build on the **existing interior bake tool and its
generation code** (`tools/interior_bake/`, docs/interior-impostors.md). It
is not intended to introduce a separate interior-generation system. The
existing tool remains the source of truth for procedural interior layouts,
content and the associated exported representations.

The initial focus is the office towers whose upper floors are currently
drawn with depth impostors.

Terms used below:

- **Baked interior**: the layered-depth impostor modules the bake tool
  produces today (the "exportable" representation).
- **Explorable interior**: real geometry the player walks through,
  generated from the same layout.
- **Active floor**: the one floor (plus the lift) that is instantiated as
  explorable geometry at a time.

## Guiding principles

-   **Reuse the existing interior bake tool.** Its generation code
    (`floor_gen.c`, the kit, the validation) becomes shared code that both
    the baker and the game link, rather than a second system for
    explorable interiors. The game must not depend on running the tool.
-   **Maintain consistency between representations.** Baked interiors,
    explorable interiors and the building's exterior must derive from the
    same generated layout, with a test that proves it (the bake's
    `input_hash` and the layout hash agree). The layout is the same from
    every side of the building: nothing moves as the player walks round it.
-   **Preserve the existing city experience.** Interior functionality
    should extend the current building and city-generation systems
    without requiring every building to have a fully realised interior.
-   **Keep exterior and interior representations appropriately
    separate.** They can share generated data and building identity
    while using representations suited to their different rendering and
    interaction requirements.
-   **Retain deterministic generation.** Reuse the existing seeding
    approach so that generated interiors remain reproducible.
-   **Make transitions feel continuous.** Lifts provide a natural
    in-world transition between the city, building lobbies and interior
    floors, and the ride hides the work of instantiating the floor.
-   **The city outside is the real city.** Views out of the windows are
    the live city render, not a captured image (see stage 5).
-   **Prioritise believable spaces over unnecessary complexity.**
    Interiors should be convincing and explorable without requiring
    every object to be interactive or every surface to have high
    geometric detail.
-   **Design for future expansion.** The foundations should support
    different building uses and larger interior environments over time.

## What exists today, and what it means for this roadmap

-   **Impostor floors are a library, not per-building.** The bake makes a
    catalogue of generic modules (a box of floor behind a stretch of
    facade), chosen per face by the floor plate's depth, mirrored and
    relit. Only about 40% of a tower's floors get them; the rest use the
    cheaper interior mapping (`rooms.glsl`), which has no layout behind
    it. Today a floor shows one module on every face, each face drawing it
    from its own glass, so the corners (where two faces' modules overlap)
    and open-plan floors seen through to the far glass disagree with each
    other. So "the interior matches the building" means **assembling a
    whole floor from modules placed as tiles**, one tile for each patch of
    floor, including the corners. (Two corner modules, `corner12_collab`
    and `corner16_open`, were made but never committed because a corner
    does not tile. Corner tiles made for the rings replaced them:
    docs/explorable-interiors-target.md, "The tiled floor".)
-   **Which floors can be visited:** the lift stops only at impostor
    floors (and the lobby) in the first version, so every floor the player
    reaches has a layout the outside already shows. Interior-mapped floors
    stay out of reach until they get layouts of their own.
-   **There are already two interior generators.** The baker's
    `floor_gen.c` makes office floors; `src/gen/interior*.c` makes the
    walkable lobbies (docs/procedural-office-atrium-generation.md), with
    lift halls and solid lift cores. Explorable floors use the first; the
    lobby stays the second. The join between them is the **core**: the
    lobby's core template (lift bank, stairs, risers, hall) must be the
    same core the office floor is generated around, so the shafts line up
    from the lobby to the roof.
-   **The bake's models are high-poly and never shipped.** The bake reads
    `assets_src/interiors/` (base colour at 4096). Explorable floors need
    game-weight versions of each model (LODs through the model_pack bake,
    instanced as NB2 does), checked against the bake's look.
-   **The walker, collision and doors exist.** The lobby is walked into
    today, with sliding and revolving doors (`src/app/lobby_doors.c`) and
    collision from the plan. Lifts are solid blocks with doors drawn on
    their faces.
-   **Ray tracing exists for shadows and sky visibility** (a TLAS over the
    city's chunks, the kit and the terrain; `shadow_trace.comp`), and the
    bake has a full path tracer (`shaders/interior/pathtrace.glsl`) with
    the floors' photometric lights. There are no probes, no cubemaps and
    no GI in the game yet.

## Roadmap

### 1. Share the interior bake pipeline

**Objective:** Make the existing interior bake tool's generator the shared
foundation for both baked and explorable interiors.

Scope:

-   Move `floor_gen`, the kit and the layout validation out of
    `tools/interior_bake/` into shared code linked by the baker and the
    game, unchanged in output (the four test floors' and every catalogued
    module's layout hashes identical before and after).
-   Generate a **whole floor** for a tower as one layout **assembled from
    the baked modules as tiles**: each face's long runs split into tiles a
    few bays wide, each a module picked by one deterministic function of
    the tower, floor, face and tile; a corner module at each corner; the
    core where that tower's stands (in the middle, off it, against a face
    or in a corner), every tile's back edge meeting its corridor. The
    same function drives the impostor shader and the explorable floor, so
    both show the same tiles.
-   **Consistent from every side.** Each point of the floor belongs to one
    tile, and that tile is what every view of it shows: from any face, at
    the corners (one corner module seen through both of its faces), and
    across open-plan floors that are seen through to the far glass. A desk
    never moves as the player walks round the building, outside or in.
-   Repetition kept down by several modules per plate depth and type,
    variety chosen per tile rather than per floor, and mirroring; a rule
    for faces whose length is not a whole number of tiles.
-   Keep the lights' states (which fittings are on) part of the layout,
    per tile, so the explorable floor is lit as its impostor shows and
    every face shows the same lights.
-   A test that renders a baked module and the same stretch of the
    explorable floor from the same viewpoint and compares them, and one
    that views the same floor from all four sides and its corners and
    finds the same tiles in the same places.

**Outcome:** One shared interior-generation pipeline supports the
baked output and the new explorable representation, keeping their
layouts and visual content consistent.

### 2. Interior-capable buildings

**Objective:** Establish which generated buildings can be entered and
define the relationship between their exterior and interior
representations.

Scope:

-   Initially target office towers with curtain-wall or ribbon glazing
    whose floors carry impostors.
-   Retain existing exterior representations when interiors are not
    active.
-   Associate each eligible building with a stable identity and its
    deterministic generation data (the seed and inputs that already pick
    its modules).
-   The lift's floor list: the lobby and the building's impostor floors.
-   Ensure the generated interior corresponds to the building represented
    in the exterior city (plate depth, core position, facade bays).

**Outcome:** Selected city buildings can be identified as explorable and
connected to interiors produced by the shared pipeline.

### 3. Building access and lift transitions

**Objective:** Make entering and navigating buildings part of the world
rather than a separate menu-driven activity.

Scope:

-   Working lifts in the lobby's existing lift halls: call button, doors,
    a lift car the player stands in.
-   The ride is the transition and the loading time: generate and upload
    the active floor, build its BLAS, stream the city chunks at the new
    height, and warm the floor's GI (stage 5b) while the car travels. The
    doors open when the floor is ready, with a minimum and a maximum ride
    time.
-   Stairs as a secondary route between adjacent floors (later).
-   Consistent arrival points: the floor's lift hall.

**Outcome:** Players can enter an eligible building, use its lifts and
reach the floors available to explore.

### 4. Explorable interior representation

**Objective:** Make interiors produced by the shared pipeline suitable for
direct player exploration.

Scope:

-   Navigable interior geometry and collision from the layout (the
    validation already guarantees 0.8 m aisles and reachable floor).
-   Game-weight models of the bake's furniture and fittings, instanced.
-   The active floor's own facade: from inside, its glass is drawn as
    glass with mullions and reflections, and its impostor is switched off
    for that floor only. The floors above and below stay as they are.
-   Doors, windows, corridors and other architectural features.
-   Distinguish static environmental detail from objects that may support
    interaction.
-   Maintain Neoncity's wider visual aesthetic.

**Outcome:** Players can move naturally through interiors derived from
the shared pipeline and experience them as spaces rather than set
dressing.

### 5. Views out and lighting

#### 5a. Views of the city from interior windows

**Decision: render the live city through the windows.** The city is
already drawn every frame when the player is outside, and it already
renders correctly from any height (the aerial views). Inside, the active
floor is drawn first and fills most of the screen, so with the depth
prepass the city's cost falls to the glass's pixels.

Why not captured cubemaps or depth impostors baked from the viewpoint
(for example during the lift ride):

-   **Parallax.** A floor plate is 30-50 m across and its neighbours stand
    20-60 m away. One capture point is wrong by metres as the player
    walks to the far glass; a depth cubemap reprojects but smears what
    was hidden from the capture point.
-   **It is static.** The day/night clock, rain on the city, the video
    adverts, the traffic, the flare stacks, lit windows changing, clouds:
    all would freeze at the capture.
-   **It is a second representation to keep consistent.** The live city
    is consistent by construction.

What the lift ride *is* good for: capturing a **low-resolution radiance
and depth cubemap at the floor's centre** as the outside environment for
the floor's GI rays that leave through the windows (5b), as a fallback for
glass reflections where screen-space reflections miss, and to cover the
first frames before the city's near chunks at the new height are ready.
Refreshed slowly (one face a frame) so it follows the clock and the
weather.

Cost to watch: the city pass plus the interior pass, at the worst view
(standing at a corner window, looking out along two faces).

#### 5b. Real-time global illumination (DDGI)

The office floors are lit with **real-time global illumination using
DDGI** (dynamic diffuse global illumination: a grid of probes that trace
rays each frame and store irradiance and depth in octahedral maps, with
Chebyshev visibility to stop leaks).

-   **Probe volume:** over the active floor (and the lift car), about 1-1.5
    m apart horizontally, two or three layers in the storey height; a
    40 x 40 m floor is around 1,500-3,000 probes. Probes relocated out of
    furniture and walls, and classified off where they can't see anything
    useful.
-   **Rays:** ray queries against a TLAS of the active floor (its BLASes
    built during the lift ride) plus the building's own shell. Rays that
    leave through the glass take the outside cubemap (5a), or the city's
    existing TLAS where it is close enough to matter.
-   **Hit shading:** albedo, emissive and the direct light at the hit,
    reusing the bake's material and light model (lumens, colour
    temperature, the fittings' states) so the GI and the bake agree.
-   **Direct light:** the ceiling fittings, desk lamps, monitors and the
    sun or moon through the windows, with the existing ray-traced shadows;
    DDGI adds the bounce and the sky's light through the glass.
-   **Validation:** the bake's path tracer renders the same view of the
    same layout as the reference; the DDGI render must come within a set
    tolerance of it.
-   **Budget:** a target in the order of 1-1.5 ms for the probes' update
    at the worst view, set and measured in stage 9. The lift ride lets the
    probes converge before the doors open.
-   **Later:** the same probes could light the lobbies.

**Outcome:** Looking outside from an interior shows the living city, and
the floor is lit with bounce light that agrees with its baked impostor.

### 6. Multiple floors and interior streaming

**Objective:** Support larger buildings while controlling the cost of
generating and keeping interior environments available.

Scope:

-   One active floor at a time (plus the lobby when on the ground);
    generated on arrival, released on departure. Determinism means
    nothing needs storing to come back.
-   Preserve deterministic generation across floors and rooms.
-   Lift travel between floors, including lobby and exchange floors
    (sky lobbies on the tallest towers).
-   Foundations for larger interiors and other building types (the
    residential and hotel kits planned as IM9b, the arcologies).

**Outcome:** Players can explore multi-storey buildings without
requiring every floor of every building to remain fully instantiated.

### 7. Interactive environments (later phase)

**Objective:** Move beyond exploration and allow selected parts of
interiors to respond to the player.

Scope:

-   Introduce interaction for selected environmental objects: doors,
    computers, furniture and building facilities.
-   A distinction between static props and interactive objects.
-   A foundation for future building-specific activities.

The engine has no game-state systems for this yet; this stage starts with
designing them.

**Outcome:** Interiors become functional spaces with meaningful
interactions, rather than purely navigable environments.

### 8. Interior persistence (later phase)

**Objective:** Allow generated interiors to retain relevant changes
between visits.

Scope:

-   Separate the generated interior definition from its runtime state
    (the definition is regenerated from the seed; only changes are kept).
-   Identify which environmental changes should persist.
-   Preserve player-driven changes when interior geometry is regenerated
    or streamed.

**Outcome:** Interiors can eventually behave as persistent places within
the city, rather than being recreated as entirely untouched spaces on
every visit.

### 9. Performance and quality

**Objective:** Ensure explorable interiors remain practical as the
number, size and complexity of accessible buildings increases.

Scope:

-   Frame budget at the worst interior views: interior pass, city through
    the glass, DDGI update, shadows.
-   Generation time of a floor against the lift ride's length; memory of
    the active floor, its BLASes and the probes.
-   Efficient representations for repeated furniture (instancing).
-   Collision and interaction costs.
-   Refine quality and performance targets as the feature set develops.

**Outcome:** Interior exploration scales in a way that is consistent
with Neoncity's performance and visual-quality goals, while retaining
the shared bake pipeline as its generation foundation.

## Initial milestone

The first meaningful end-to-end milestone should be a single eligible
building that:

-   Is represented in the city using its existing exterior
    representation.
-   Can be entered from the city through its lobby.
-   Uses a lift to travel to one of its impostor floors, the ride covering
    the floor's generation.
-   Has an explorable floor generated by the shared pipeline, matching the
    impostor seen from outside, desk for desk, from every side.
-   Uses game-weight models and collision.
-   Shows the live city through its windows.
-   Is lit by DDGI that agrees with the bake's reference within the set
    tolerance.
-   Can be regenerated deterministically using the existing generation
    and seeding approach.

This milestone should validate the shared pipeline, building access,
explorable interiors, the views out and the GI before expanding to larger
buildings and more complex interactions.

## Longer-term direction

Once the foundations are established, the same pipeline should be capable
of supporting a broader range of explorable building types, including
offices, residential buildings, shops, hotels and other multi-storey
environments.

The aim is not to create a second interior-generation system or simply
add rooms behind building facades. It is to extend the existing baked
interior capability into a fully explorable part of Neoncity, preserving
consistency between baked interiors, the city outside and the spaces
experienced by the player.
