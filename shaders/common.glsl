#ifndef COMMON_GLSL
#define COMMON_GLSL

// VIEW_DISTANCE, TERRAIN_DISTANCE, NEAR_PLANE, FAR_PLANE: shared with C
#include "distances.h"
// PLANET_RADIUS: shared with C
#include "terrain_planet.h"
// CLOUD_CITIES, CLOUD_BORDER, CLOUD_FADE, CLOUD_RAGGED, CLOUD_REACH: shared with C
#include "clouds.h"
// LIGHT_LUX, LIGHT_NIT, EV100_REF, NIGHT_LIFT: the light's units, shared with C
#include "light_units.h"
// The clear air: the Earth's, its tables' shapes and its phase functions (src/core/atmosphere.h)
#include "atmosphere.glsl"
// Authored PBR materials: PBR_<NAME> (one per assets/materials/<name>.json), the maps
// (PBR_ALBEDO..., PBR_MAPS_PER_MATERIAL), PBR_TEXTURE_COUNT and the flags: shared with C
#include "pbr.h"
// Authored adverts: ADVERT_COUNT, ADVERT_TABLE_SIZE, the screens' slots: shared with C
#include "advert_slots.h"
// DOOR_SLOTS, DOOR_REVOLVE_RATE: shared with C
#include "doors.h"
// The houses' shells (src/core/house_surf.h): HF_*, HW_*, HRM_*, HOUSE_AUX_*
#include "house_surf.h"
// GRASS_SPECIES and the grass's rules' constants: shared with C
#include "grass_rules.h"
// TERRAIN_CLIP_LEVELS and the clipmap's shape: shared with C
#include "terrain_clip.h"

/* Must match src/core/common.h */
const float CHUNK_SIZE      = 110.0;
const float LAMP_HEIGHT     = 7.5;
const float SIDEWALK_HEIGHT = 0.15;
const float KERB_STONE_WIDTH = 0.32;
const float DROP_RAMP_RUN = 1.5;
const float SHELTER_SIZE    = 1024.0;   // shelter map (src/core/common.h)
const float SHELTER_LO      = -60.0;
const float SHELTER_HI      = 500.0;
const float CLOUD_LOW       = 115.0;    // the rain-cloud layer: scud...
const float CLOUD_HIGH      = 670.0;    // ...to deck top

// Sky lights (src/core/common.h)
const int   SKY_GRID        = 32;
const int   SKY_MAX_LIGHTS  = 2048;
const int   SKY_MAX_INDEX   = 32768;
const float SKY_GAIN        = 4.0;
const float SKY_RANGE_MAX   = 220.0;
const uint  SKY_KIND_SCREEN = 32u;
// Air lights (src/core/common.h): what lights the rain mist
const int   AIR_MAX_LIGHTS  = 256;
const float AIR_RANGE       = 140.0;
const uint  AIR_SIGN = 0u, AIR_LAMP_SODIUM = 1u, AIR_LAMP_LED = 2u, AIR_SHOP = 3u, AIR_LOBBY = 4u, AIR_FLAME = 5u, AIR_VENDOR = 6u;
float skyLightRange(float power) { return min(sqrt(power * SKY_GAIN / 0.04), SKY_RANGE_MAX); }
const uint  WORLD_SEED      = 0xC1B3A7u;

const uint MAT_ROAD = 0u, MAT_SIDEWALK = 1u, MAT_CURB = 2u, MAT_LOT = 3u,
           MAT_FACADE = 4u, MAT_ROOF = 5u, MAT_NEON = 6u, MAT_METAL = 7u,
           MAT_EMISSIVE = 8u, MAT_SCREEN = 9u, MAT_LEDSTRIP = 10u, MAT_DOOR = 11u,
           MAT_INTERIOR = 12u, MAT_LITTER = 13u, MAT_ARCOLOGY = 14u, MAT_INDUSTRY = 15u,
           MAT_PROP = 16u, MAT_TRIM = 17u, MAT_VENDOR = 18u /* retired (SF6) */, MAT_KIT = 19u, MAT_HOUSE = 20u;
const uint KIT_AUX_FAR = 0x10000u;   // a noodle bar's far shell (src/core/common.h): dropped where its near body is drawn
const uint TRIM_PIER = 0u, TRIM_BEAM = 1u, TRIM_COPING = 2u, TRIM_MULLION = 3u;   // MAT_TRIM params z's low bits (src/city/mesh_relief.c)
const float TRIM_FADE_NEAR = 90.0, TRIM_FADE_FAR = 170.0;   // a mullion shrinks away over these distances (m): city.vert, where the facade's painted line takes over
// Litter kinds (src/core/common.h)
const uint LK_SHADOW = 0u, LK_NEWS = 1u, LK_FLYER = 2u, LK_SCRAP = 3u, LK_CARDBOARD = 4u, LK_WAD = 5u, LK_CAN = 6u,
           LK_BOTTLE = 7u, LK_BUTT = 8u, LK_CUP = 9u, LK_BOX = 10u, LK_BAG = 11u, LK_BINBAG = 12u;
// Closer than this, a lobby's glass shows its real interior (src/core/common.h INTERIOR_DISTANCE).
const float REAL_GLASS_DIST = 150.0;

// A grass species' profile (src/grass/grass_species.h GrassSpeciesGPU, from assets/grass/<name>.json).
struct GrassSpecies {
    vec4  a;      // density (effective blades / m^2), tuft radius (m), height least, most (m)
    vec4  b;      // width (a share of the height), lean (rad), bend (a share of the height), a clump's chance of being bare
    vec4  c;      // clumps' vary, clumps' edge, taper exponent, curl
    ivec4 n;      // root grid, tuft fewest, most, clump cells
    ivec4 seg;    // segments full, mid, clump; present (1: its file was read)
    vec4  root;   // rgb the root's colour, w stiffness
    vec4  tip;    // rgb the tip's colour, w interaction
    vec4  dry;    // rgb the driest clump's colour, w how far towards it
    vec4  misc;   // x fullness, y z the cover one blade gives the field, upright and lying (grass.h grass_field)
    vec4  field;  // rgb the field's albedo from afar, seen through little of it
    vec4  fieldTop;   // rgb seen through much of it, w the scale of its optical depth it goes over in (grass/field.glsl)
    vec4  light;  // x root shade, y transmission, z dry roughness (grass/blade.frag)
};

// A clipmap level as the terrain draws it this frame: terrain.vert's Level (TerrainPush), in vec4s.
struct TerrainLevel {
    vec4  a;   // xy anchor (the coarsest window's corner, camera-relative), zw morph (the same, relative to the update's camera)
    vec4  b;   // xy offset (this window's corner less the anchor), z spacing (m), w fade (the least morph)
    ivec4 c;   // xy the window's corner's storage slot, zw the parent's slot of the parent sample there
    ivec4 d;   // x level, y top (no parent)
};

layout(set = 0, binding = 0) uniform Frame {
    mat4 viewProj;
    mat4 rayBasis;   // col0 right*tanX, col1 up*tanY, col2 forward
    vec4 camPos;     // xyz world (approx), w = time
    vec4 camFwd;     // xyz forward, w = view distance
    vec4 screen;
    vec4 weather;    // x rain intensity (0 dry, RAIN_DRIZZLE drizzle .. 1 downpour), y street wetness (src/app/main.c: weather_update), z haze datum (hazeAmount), w the chunks' edge (edgeFog)
    vec4 shelter;    // shelter map: camera-relative centre x, z; half-width
    vec4 shadow;     // ray-traced shadows: x frame number, y SHADOWS_ON | SHADOWS_DEBUG, zw where sample 0 lies in a pixel
    mat4 prevViewProj;   // the previous frame's viewProj, taking this frame's camera-relative positions
    vec4 sky;        // x the city's light in the air round the camera (0 countryside .. 1 city), y how many cities[], z cloud cover over the camera (src/app/weather.c)
    vec4 cities[CLOUD_CITIES];   // the settlements whose clouds are drawn: camera-relative centre x, z; footprint radius; w the ground its deck hangs over (world Y; clouds.h)
    vec4 moon;       // xyz towards the moon, in the camera's local frame (src/app/main.c: sky_ubo); w its light against a full moon's (phase, and 0 once it has set)
    vec4 sun;        // xyz towards the sun, in the camera's local frame; w its altitude's sine
    mat4 starsTurn;  // the stars' frame (equatorial, of date) from the camera's local one (sky.frag)
    uvec4 doorInfo;  // x how many doors near the camera (src/app/lobby_doors.c)
    uvec4 doorKey[DOOR_SLOTS / 4];   // their keys, four to a vector
    vec4 doorState[DOOR_SLOTS];      // x how far open (0..1, eased), y a revolving door's angle (rad)
    vec4 ground;     // xy the camera's x, z wrapped to 64 chunks, from doubles (src/render/renderer.c): the land's texture coordinates (terrain/ground.glsl)
    vec4 grass;      // xy the camera's place in its grass patch (m, 0 .. GRASS_PATCH_M), z the --grass-debug view (grass/debug.glsl), w 1 where the blades are drawn (else the ground stands for them: grass/field.glsl)
    ivec4 grassPatch;   // xy the camera's grass patch (src/grass/grass_rules.h: world x, z over GRASS_PATCH_M, rounded down)
    GrassSpecies grassSpecies[GRASS_SPECIES];   // the species' profiles (grass/rules.glsl reads them)
    vec4 wake[GRASS_WAKE_POINTS];      // the player's wake, newest first: camera-relative xyz, w age (s) (grass/wake.glsl; src/grass/grass_wake.h)
    vec4 wakeW[GRASS_WAKE_POINTS / 4]; // each point's weight, four to a vector
    vec4 wakeBox;    // camera-relative min x, min z, max x, max z the wake reaches
    vec4 wakeInfo;   // x how many points
    vec4 landGrid;   // xy camera-relative x, z of the land's lamps' grid's corner (terrain/land_lights.glsl; src/render/chunks.c: build_land_records)
    ivec4 landCells[LAND_GRID * LAND_GRID / 4];   // each cell's chunk record (-1: none), rows of z, four to a vector
    vec4 landRects[LAND_GRID * LAND_GRID];        // camera-relative x0, z0, x1, z1 the cell's chunk's lights reach
    vec4 dirLight;      // xyz towards the directional light (the sun by day, the moon by night: dirMix), w DIR_SHADOW_* (terrain/dir_shadow.glsl)
    vec4 terrainInfo;   // x the finest clipmap level drawn (TERRAIN_CLIP_LEVELS: none), y the highest ground in it (world Y), z the coarsest level in the TLAS (-1: none)
    TerrainLevel terrainLevel[TERRAIN_CLIP_LEVELS];   // from the finest drawn on (src/render/terrain_gpu.c: terrain_gpu_frame_levels)
    vec4 terrainBlocks[TERRAIN_CLIP_LEVELS * TERRAIN_CLIP_NB * TERRAIN_CLIP_NB / 4];   // each level's storage blocks' highest ground, with the eight round each (world Y), rows of z, four to a vector
    vec4 exposure;   // x the pre-exposure (EXPOSE), y its inverse, z the exposure, w its EV100 (src/app/main.c: exposure_ubo)
    vec4 air[8];     // the air's light at the eye (AIR_SUN, AIR_MOON, AIR_SKY, skyIrradiance; shaders/atmo_eye.comp), a couple of frames late
    vec4 dirMix;     // x the sun's share of the land's light (1 while it is dirLight), y the moon's, z dirLight's disc's radius (rad) (src/render/renderer.c)
    vec4 clock;      // x the local mean solar time at the camera (hours), y the day of the week (0 Monday .. 6 Sunday) (src/app/main.c: frame_ubo; cityHours)
    uvec4 vendorOpen; // SF4: the vendors' hours codes shown open (bit c of word c >> 5: code c; vendorOpen)
    vec4 smog;       // the smog's top over the cities' cloud (hazeAmount), in the haze's heights: x over the eye, y the deck's cover over the eye (whatever its height), z the lowest over any city drawn (1e9: none) (src/app/weather.c)
} frame;

/* Pre-exposure (Frostbite's: Lagarde and de Rousiers 2014). The lighting
 * works in the engine's units (src/core/light_units.h: one unit of
 * irradiance is LIGHT_LUX lux), but every pass that writes colour into the
 * scene's targets multiplies it by the frame's pre-exposure as it writes:
 * the 16-bit floats then hold numbers near 1 by noon and by night alike,
 * never a sun's 1e9 cd/m2 or the starlight's 1e-4. A pass that reads those
 * targets back and compares with a fixed level (ssr.comp, bloom_down.comp,
 * composite.frag) divides it out first. The exposure (EXPOSURE) is the eye's
 * (src/render/exposure_gpu.c) as the CPU last read it back, a couple of
 * frames late, and the pre-exposure follows it; a level meant for the image
 * as seen, a highlight's knee, is one of the exposed image's: the engine's
 * units times EXPOSURE. A scene shader's main ends in
 * EXPOSE_OUT: its shading is the function shadePixel, which may return
 * early; main calls it and exposes what it wrote. */
#define PRE_EXPOSURE (frame.exposure.x)
#define EXPOSURE (frame.exposure.z)
#define EXPOSE(c) ((c) * frame.exposure.x)
#define UNEXPOSE(c) ((c) * frame.exposure.y)
#define EXPOSE_OUT void main() { shadePixel(); outColor.rgb *= frame.exposure.x; }

/* The scene set's buffers (src/render/renderer_pipelines.c: create_layouts) are set 0, but for the
 * terrain, whose own set is 0: it binds the scene set as set 1 (SCENE_SET) for the land's lamps. */
#ifndef SCENE_SET
#define SCENE_SET 0
#endif

struct ChunkGPU {
    vec4  origin;    // chunk origin relative to camera
    ivec4 info;      // cx, cz, first light record (-1: none), graffiti at its corners (a byte each: graffitiLevel)
    uvec4 bodies;    // SF2: the base layer's vendors whose near bodies are resident (bit i: vendor i; src/core/common.h)
};
layout(std430, set = SCENE_SET, binding = 1) readonly buffer Chunks { ChunkGPU chunks[]; };

// Per-chunk light tables (see build_lights in src/city/light_tiles.c): a header record,
// 16 tile words (first << 16 | count), then lights (xyz, w = type | data).
layout(std430, set = SCENE_SET, binding = 2) readonly buffer Lights { uvec4 lightRec[]; };

/* ---------------- hashing: bit-identical to src/core/hash.h ---------------- */
uint hash_u32(uint x) {
    x ^= x >> 16; x *= 0x7feb352du;
    x ^= x >> 15; x *= 0x846ca68bu;
    x ^= x >> 16;
    return x;
}
uint hash_combine(uint h, uint v) { return hash_u32(h ^ (v + 0x9e3779b9u + (h << 6) + (h >> 2))); }
uint hash2i(uint seed, int a, int b) { return hash_combine(hash_combine(seed, uint(a)), uint(b)); }
uint hash3i(uint seed, int a, int b, int c) { return hash_combine(hash2i(seed, a, b), uint(c)); }
float hfloat(uint h) { return float(h >> 8) * (1.0 / 16777216.0); }

/* Value noise on an integer lattice (stable far from the origin when fed wrapped coordinates). */
float vnoise(vec2 p, uint salt) {
    vec2 i = floor(p), f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    ivec2 ii = ivec2(i);
    float a = hfloat(hash2i(salt, ii.x, ii.y)),     b = hfloat(hash2i(salt, ii.x + 1, ii.y));
    float c = hfloat(hash2i(salt, ii.x, ii.y + 1)), d = hfloat(hash2i(salt, ii.x + 1, ii.y + 1));
    return mix(mix(a, b, f.x), mix(c, d, f.x), f.y);
}
float fbm(vec2 p, uint salt) {
    return 0.5 * vnoise(p, salt) + 0.3 * vnoise(p * 2.03, salt + 17u) + 0.2 * vnoise(p * 4.11, salt + 31u);
}

/* Gusts: a slow noise field blowing across the city with the cloud deck's
 * wind, occasional and shared by things near each other, which stir together:
 * 0 still air .. 1 a full gust, at world xz w. Cables swing and litter stirs in
 * them (shaders/city.vert); the stacks' plumes bend over and roil (smoke.frag). */
const vec2 GUST_WIND = vec2(0.94, 0.34);   // clouds.comp WIND, normalised
float gustAt(vec2 w, float t) {
    return smoothstep(0.45, 0.75, vnoise(w / 70.0 - GUST_WIND * t * 0.09, 0x6057u));   // gusts drift at ~6 m/s
}

/* Facade rhythm: must match city_floor_height / city_ground_height in src/city/city.c */
uint  styleHash(uint seed)      { return hash_u32(seed ^ 0x5f3759dfu); }
float facadeFloorH(uint seed)  { return 3.3 + 0.9 * hfloat(hash_combine(styleHash(seed), 1u)); }
float facadeGroundH(uint seed) { return 4.6 + 1.4 * hfloat(hash_combine(styleHash(seed), 2u)); }

vec3 neonColor(uint i) {
    i &= 7u;
    if (i == 0u) return vec3(1.00, 0.08, 0.50);  // hot pink
    if (i == 1u) return vec3(0.05, 0.85, 1.00);  // cyan
    if (i == 2u) return vec3(1.00, 0.10, 0.04);  // red
    if (i == 3u) return vec3(1.00, 0.50, 0.06);  // amber
    if (i == 4u) return vec3(0.55, 0.12, 1.00);  // violet
    if (i == 5u) return vec3(0.15, 1.00, 0.40);  // acid green
    if (i == 6u) return vec3(0.65, 0.85, 1.00);  // ice white
    return vec3(1.00, 0.85, 0.15);               // yellow
}

// A lit storefront's light (its shop hash picks the colour; src/city/city.c: city_shop_hash).
vec3 shopColor(uint h) { return mix(neonColor(h >> 4), vec3(1.0, 0.82, 0.62), 0.45); }

// Light from the lobbies thrown onto the street and into the rain (about 2900 K,
// between the lobbies' 2700 K and 3000 K panels: city.frag lobbyLight).
const vec3 LOBBY_SPILL = vec3(1.0, 0.66, 0.37);

/* ---------------- ray-traced shadows ----------------
 * src/render/rt.c builds the acceleration structures; shadow_trace.comp traces one
 * ray per light at each pixel's most important lights, shadow_denoise.comp
 * filters them into soft shadows, and city.frag looks each light up
 * (shadowVis), tracing a hard shadow itself wherever the pixel's surface
 * isn't the one the prepass saw. */
const float SHADOW_FADE = 350.0, SHADOW_FAR = 450.0;    // src/core/common.h
const uint  SHADOWS_ON = 1u, SHADOWS_DEBUG = 2u;         // frame.shadow.y (renderer.c)
const uint  VENDOR_DEBUG = 4u;                           // frame.shadow.y: --vendor-debug / F7, far shells drawn magenta
const uint  VENDORS_OPEN = 8u, VENDORS_SHUT = 16u;       // frame.shadow.y: NeonCity --hours open|shut (SF4)
const uint  DAYLIGHT_DEBUG = 32u;                        // frame.shadow.y: --daylightdebug / F10 twice (cityDaylightDebug)
const uint  RELIEF_OFF = 64u, RELIEF_DEBUG = 128u;       // frame.shadow.y: NeonCity --relief off|debug (PD0: pbrGrainRelief)
const uint  KIT_SHUT = 256u;                             // MAT_KIT's material word (vParams.y): its vendor shut (SF4)
bool shadowsOn() { return (uint(frame.shadow.y) & SHADOWS_ON) != 0u; }
const int   SHADOW_SLOTS = 8;                            // lights a pixel keeps soft shadows for
const uint  RT_MASK_LITTER = 0x04u;                      // src/render/rt.h
const uint  RT_MASK_TERRAIN = 0x08u;                     // src/render/rt.h: the clipmap's near levels
const uint  RT_MASK_CAVE = 0x10u;                        // src/render/rt.h: the caves' bricks (only the moon's rays in the caves)
const uint  RT_MASK_LAMPS = 0xFFu & ~RT_MASK_CAVE;       // what the city's lamps' rays trace (no cave lies near a city)
const uint  RT_INST_TERRAIN = 1u, RT_INST_CAVE = 2u;     // src/render/rt.h: an instance's custom index's low two bits
const float LIGHT_NEGLIGIBLE = 0.002;                    // a light this faint shows no shadow worth tracing
// Prepass G-buffer (prepass.frag): x the normal (octEncode), y the draw chunk (PG_CHUNK; MAX_DRAW_CHUNKS
// in src/core/common.h) | these flags; for a lobby surface (PG_LOBBY), bits 12..19 hold its ceiling's
// height above the floor (half metres) and bits 20..27 its own (eighths of a metre). PG_SKY: a surface
// that takes the city's daylight (ambientLight), whose sky the shadow passes trace by day (DL2).
const uint  PG_LIT = 1u << 30, PG_LITTER = 1u << 29, PG_LOBBY = 1u << 28, PG_CHUNK = 0xFFFu, PG_SKY = 1u << 31;
// Higher than this above their ground no street lamp or shopfront reaches (cityLights).
const float CITY_LIGHTS_TOP = 32.0;
/* Whether any light in the chunk's table (at record base; -1: none) can reach a
 * surface at height y, `above` its ground: street lamps and shopfronts no
 * higher than CITY_LIGHTS_TOP, a flare's fire as high as its table says
 * (record 5: build_lights in src/city/light_tiles.c). The rest of the skyline
 * skips the light walk, and the shadow passes leave it out. */
bool lightsReach(int base, float y, float above) {
    return base >= 0 && (above <= CITY_LIGHTS_TOP || y <= uintBitsToFloat(lightRec[base + 5].x));
}
/* A lobby is lit by the panels in its ceiling (city.frag: shadeInterior), not
 * by the light table, so its pixels' slots hold the ceiling instead: CEIL_SLOTS
 * rays, one into each quarter of the sky above the surface, under ids no light
 * has (shadow_trace.comp: traceCeiling). */
const int   CEIL_SLOTS = 4;
const uint  CEIL_ID = 0xFFF0u;
// Shadow slots (shadow_trace.comp, shadow_denoise.comp): flags in raw.x and vis.w.
const uint  SH_VALID = 1u << 30, SH_OVERFLOW = 1u << 31;
/* The sky's visibility by day (DL2), in the same targets' spare bits, under
 * SH_SKY. raw.x (shadow_trace.comp: traceSky): bits 16..17 how many of the
 * pixel's SKY_RAYS went up, 18..19 how many of those reached the sky, 20..21
 * how many of them all met nothing within SKY_NEAR. vis.w (shadow_denoise.comp):
 * bits 16..23 the sky's share (0..255), 24..28 the near occlusion's (0..31).
 * The chunk in bits 0..11 stays alone in the low 16 bits, as the readers want. */
const uint  SH_SKY = 1u << 29;
const int   SKY_RAYS = 2;
const float SKY_RANGE = 90.0, SKY_NEAR = 1.5;              // m: a ray this long counts as sky; a blocker this near shuts out the bounce
float skyVisOf(uint w) { return float((w >> 16) & 255u) / 255.0; }
float skyAoOf(uint w)  { return float((w >> 24) & 31u) / 31.0; }
/* The daylight's directional share by day (DL3: daySun), traced as a light of
 * its own: slot 0 of a pixel that takes the daylight holds SUN_ID, its ray
 * aimed at a point in the light's cone (shadow_trace.comp traceSun), so
 * shadow_denoise.comp softens it as any light's. The deck's bright side lies
 * past SKY_RANGE, as the sky does for traceSky (beyond it the towers would
 * shade nearly every street); a clear sun's blockers count to SUN_RANGE. */
const uint  SUN_ID = 0xFFF8u;
const float SUN_RANGE = 200.0;

// Street lamp falloff (city.frag: addLamp), l = light - p: the beam below the
// head, and a spill all round it that carries up the columns and facades.
float lampFalloff(vec3 l) {
    float d2 = dot(l, l), d = sqrt(d2);
    float spot = mix(0.12, 1.0, smoothstep(0.05, 0.55, l.y / max(d, 1e-4)));
    return 90.0 / (d2 + 1.0) * smoothstep(34.0, 14.0, d) * spot;
}
// A lit shopfront's or lobby's spill, d metres from its light (city.frag: addShop).
float shopFalloff(float d) { return d > 12.0 ? 0.0 : 0.45 * exp(-d * 0.38) * smoothstep(12.0, 7.0, d); }

/* Of a lamp's light reaching p, the share that comes straight from the head:
 * lampFalloff's beam, rather than its spill all round, which stands for the
 * light the wet street throws back up from the pool under the lamp. */
float lampBeamShare(vec3 lp, vec3 p) {
    vec3 l = lp - p;
    float t = smoothstep(0.05, 0.55, l.y / max(length(l), 1e-4));
    return 0.88 * t / (0.12 + 0.88 * t);
}
const float POOL_RADIUS = 4.0, POOL_HEIGHT = 0.5;   // the lit pool a lamp's spill comes from, just above the street
/* Flares' fire (src/city/mesh_industry.c; shaders/flame.frag marches it). Most
 * flares burn in gouts, as in the opening of Blade Runner: a jet shoots up out
 * of the nozzle, the valve shuts, and the column it fed climbs on and burns
 * away from the bottom up, leaving only a pilot flame until the next. About one
 * in four burns steadily instead. id (0..63) picks the timing. head and tail
 * are the burning column's top and bottom as shares of the gout's reach; power
 * how much light it throws, 0..1. The march, the light tables (cityLights) and
 * the rain mist and clouds (clouds.comp) all call it, so they flare together. */
struct Gout { float head, tail, power; bool steady; };
Gout flameGout(uint id, float t) {
    uint h = hash_combine(id, 0xF1A3E5u);
    Gout g;
    g.steady = hfloat(h) < 0.25;
    float flick = vnoise(vec2(t * 6.0, float(id) * 3.7), 0xF1A4u);
    if (g.steady) { g.head = 0.55 + 0.08 * flick; g.tail = 0.0; g.power = 0.55 + 0.25 * flick; return g; }
    float period = 7.0 + 9.0 * hfloat(hash_combine(h, 1u));
    float s = fract(t / period + hfloat(hash_combine(h, 2u))) * period;   // seconds into this cycle
    const float SHOOT = 0.6, CUT = 1.5, BURN = 2.4;                         // it shoots up, the valve shuts, it burns away
    if (s < SHOOT) {
        float k = s / SHOOT;
        g.head = 0.1 + 0.9 * (1.0 - (1.0 - k) * (1.0 - k)); g.tail = 0.0; g.power = 0.3 + 0.7 * k;
    } else if (s < CUT) {
        g.head = 1.0 + 0.1 * (s - SHOOT) / (CUT - SHOOT); g.tail = 0.0; g.power = 1.0;
    } else if (s < CUT + BURN) {
        float k = (s - CUT) / BURN;
        g.head = 1.1 + 0.35 * k;            // still climbing
        g.tail = g.head * pow(k, 1.5);      // burning away from the bottom up
        g.power = (1.0 - k) * (1.0 - k);    // dark as the last of it burns out (the pilot's glimmer is the pilot phase's)
    } else {
        g.head = 0.1; g.tail = 0.0; g.power = 0.06;   // the pilot
    }
    g.power *= 0.85 + 0.3 * flick;
    return g;
}

// Fire's colour by its temperature: 0 a dull red (about 900 K) .. 1 yellow-white (about 1900 K).
vec3 fireColor(float T) {
    T = clamp(T, 0.0, 1.0);
    vec3 c = mix(vec3(0.45, 0.03, 0.0), vec3(1.0, 0.28, 0.02), smoothstep(0.0, 0.35, T));
    c = mix(c, vec3(1.0, 0.62, 0.14), smoothstep(0.3, 0.7, T));
    return mix(c, vec3(1.0, 0.92, 0.72), smoothstep(0.7, 1.0, T));
}

// A flare's light (LE_FLAME in src/city/light_tiles.c: lamp class, bits 2..7 its
// timing id, 8..23 its gout's reach in 1/16 m): how far it reaches, and its falloff.
const float FLAME_REACH = 80.0;
bool isFlame(uint w) { return (w & 3u) < 2u && ((w >> 26) & 3u) == 3u; }
float flameFalloff(vec3 l) {
    float d2 = dot(l, l);
    return 260.0 / (d2 + 30.0) * smoothstep(FLAME_REACH, FLAME_REACH * 0.45, sqrt(d2));
}
// Its light now: from the middle of the burning column, as bright as the gout.
vec3 flameLightPos(vec3 lp, uint w, float t) {
    Gout g = flameGout((w >> 2) & 63u, t);
    return lp + vec3(0.0, 0.4 * (g.head + g.tail) * float((w >> 8) & 0xFFFFu) / 16.0, 0.0);
}
vec3 flameLightColor(uint w, float t) {
    Gout g = flameGout((w >> 2) & 63u, t);
    return fireColor(0.5 + 0.25 * g.power) * g.power;
}

// The ground under light record w's lamp at lp: a street lamp's light hangs LAMP_HEIGHT - 0.4
// above it (build_lights in src/city/light_tiles.c), an arcology's light holds its own height.
float lampGround(vec3 lp, uint w) {
    return ((w >> 26) & 3u) == 0u ? lp.y - (LAMP_HEIGHT - 0.4) : lp.y - float((w >> 8) & 0xFFFFu) / 16.0;
}

/* ---------------- a street vendor's lights (NB6) ----------------
 * Type 3 records with bit 31 set (src/city/light_tiles.c vendor_lights, from
 * src/gen/noodle_bar.h nb_lights): a noodle bar's tubes under its fascia
 * (cold line lights), the kitchen's lamp and the batten under its shelf
 * (warm), its burners' flames (blue, flickering, small), its neon icons
 * (coloured squares facing the street, flickering as their tubes do). */
const uint VL_TUBE = 0u, VL_LAMP = 1u, VL_FLAME = 2u, VL_NEON = 3u;
bool  isVendorLight(uint w) { return (w & 0x80000003u) == 0x80000003u; }

/* A vendor's hours (SF4): whether its 7-bit code (src/gen/noodle_bar.c nb_hours) shows it open. The CPU keeps
 * which codes show open (frame.vendorOpen, nb_hours_shown: each takes the city clock's rule, nb_hours_open, only
 * while none of its vendors is in view, so nobody sees a stall open or shut); --hours open|shut forces it. */
bool vendorOpen(uint code) {
    uint force = uint(frame.shadow.y);
    if ((force & VENDORS_OPEN) != 0u) return true;
    if ((force & VENDORS_SHUT) != 0u) return false;
    return ((frame.vendorOpen[(code >> 5) & 3u] >> (code & 31u)) & 1u) != 0u;
}
/* HM6a: a house's light (src/city/light_tiles.c city_home_light): a vendor's record in a house's colour (HOME_WARM,
 * HOME_RED), its unit's lamp byte where a vendor's seed is; on as its unit's lit kit is (house.glsl houseLightOn) */
const uint HOME_WARM = 6u, HOME_RED = 7u;
bool  isHomeLight(uint w) { return isVendorLight(w) && ((w >> 5) & 7u) == 3u; }   // colour 6 or 7
float houseLampOn(uint lampByte);   // below, with the city's clock
// a light record (lightRec) a shut vendor's: its hours in its height's low 7 bits (src/city/light_tiles.c); a house's
// out by its unit's share of the evening
bool vendorLightOff(uvec4 r) {
    if (!isVendorLight(r.w)) return false;
    if (isHomeLight(r.w)) return houseLampOn((r.w >> 8) & 255u) <= 0.0;
    return !vendorOpen(r.y & 127u);
}
uint  vendorKind(uint w) { return (w >> 2) & 3u; }
float vendorLen(uint w) { return float((w >> 24) & 31u) * 0.125; }
vec3  vendorWay(uint w) { float a = float((w >> 16) & 255u) * (6.2831853 / 256.0); return vec3(cos(a), 0.0, sin(a)); }
// how far each kind reaches (light_tiles.c VL_REACH)
// (a tube with its flicker bits 1: a food hall's batten (SF5b), hung low, its light kept short among its many neighbours)
float vendorReach(uint w) { uint k = vendorKind(w); return k == VL_TUBE ? (((w >> 29) & 3u) == 1u ? 5.0 : 9.0) : k == VL_LAMP ? 5.0 : k == VL_FLAME ? 1.6 : 6.0; }
// the whites by temperature (src/gen/noodle_bar.h NB_WHITE_*): 6500, 5000, 3000, 2700 K; then the burners' blue,
// and coals' and a spit's radiants' orange (NB_EMBER, SF1)
vec3 vendorWhite(uint i) {
    return i == 0u ? vec3(0.90, 0.96, 1.00) : i == 1u ? vec3(1.00, 0.95, 0.87) : i == 2u ? vec3(1.00, 0.73, 0.47)
         : i == 3u ? vec3(1.00, 0.66, 0.37) : i == 5u ? vec3(1.00, 0.42, 0.12)
         : i == HOME_WARM ? vec3(1.00, 0.70, 0.43) : i == HOME_RED ? vec3(1.00, 0.24, 0.09) : vec3(0.16, 0.36, 1.00);
}
// its colour before flicker; neon (8 and over) is the signs' own
vec3 vendorTint(uint w) { uint c = (w >> 4) & 15u; return c >= 8u ? neonColor(c - 8u) : vendorWhite(c); }
// its strength: a tube's by its length (cold tubes under the fascia; a warm batten under a shelf far less), a
// lamp's, a flame's, a neon square's. Set by eye against the street lamps at night (NB6 captures).
float vendorPower(uint w) {
    uint k = vendorKind(w);
    float warm = ((w >> 4) & 15u) >= 2u ? 0.3 : 1.0;
    float ember = ((w >> 4) & 15u) == 5u ? 3.3 : 1.0;   // coals glow harder than a burner's flame (SF1)
    // HM6a: a house's porch lamp or lantern (a 40-60 W bulb: about a twenty-fifth of a street lamp's lampFalloff), its
    // strips a little under a vendor's warm batten
    if (isHomeLight(w)) return k == VL_TUBE ? 1.0 * max(vendorLen(w), 0.3) : 3.0;
    return k == VL_TUBE ? 2.2 * warm * max(vendorLen(w), 0.3) : k == VL_LAMP ? 0.8 : k == VL_FLAME ? 0.12 * ember : 1.2;
}
// The point it lights p from: the nearest on a tube's axis, else its place.
vec3 vendorPoint(vec3 lp, uint w, vec3 p) {
    if (vendorKind(w) != VL_TUBE) return lp;
    vec3 U = vendorWay(w);
    float h = 0.5 * vendorLen(w);
    return lp + U * clamp(dot(p - lp, U), -h, h);
}
// Its falloff at distance d (from vendorPoint), cut to nothing by its reach.
float vendorFalloff(uint w, float d) {
    uint k = vendorKind(w);
    float soft = k == VL_TUBE ? 0.25 : k == VL_LAMP ? 0.05 : k == VL_FLAME ? 0.01 : 0.1;   // a tube's nearest: no hot spots
    if (isHomeLight(w) && k == VL_LAMP) soft = 0.25;   // a lantern's glass a hand's width off its wall: no hot spot on it
    float R = vendorReach(w);
    return vendorPower(w) / (d * d + soft) * smoothstep(R, 0.45 * R, d);
}

/* A point on light record w's emitter (lp chunk-local) as seen from p, from
 * xi in [0,1)^3, and the emitter's size (for penumbra estimates). A street
 * lamp's beam glows through the diffuser under the head, a disc just below it,
 * and its spill rises from the pool of light beneath it: xi.z picks one, by
 * the share each has at p. Arcology lights are broader (LE_* in src/city/light_tiles.c).
 * A shop or lobby light stands 1 m out from its pane, which glows over the
 * bay's width from knee height to over the door. */
vec3 emitterPoint(vec3 lp, uint w, vec3 xi, vec3 p, out float size) {
    if (isVendorLight(w)) {   // a tube along its axis, a neon over its square, a lamp's glass, a flame's ring
        uint k = vendorKind(w);
        vec3 U = vendorWay(w);
        float len = vendorLen(w);
        if (k == VL_TUBE) { size = max(len, 0.05); return lp + U * ((xi.x - 0.5) * len); }
        if (k == VL_NEON) {
            vec3 T = vec3(-U.z, 0.0, U.x);
            size = len;
            return lp - U * 0.08 + T * ((xi.x - 0.5) * 0.8 * len) + vec3(0.0, (xi.y - 0.5) * 0.8 * len, 0.0);
        }
        float r = k == VL_LAMP ? 0.035 : 0.05, a = 6.2831853 * xi.y;
        size = 2.0 * r;
        return lp + vec3(cos(a), k == VL_LAMP ? xi.z - 0.5 : 0.0, sin(a)) * (r * sqrt(xi.x));
    }
    if (isFlame(w)) {   // a ball of fire a third of the way up a gout
        size = 3.0;
        return lp + vec3(0.0, 0.35 * float((w >> 8) & 0xFFFFu) / 16.0, 0.0) + (xi - 0.5) * 3.0;
    }
    if ((w & 3u) < 2u) {
        uint cls = (w >> 26) & 3u;
        float R = cls == 0u ? 0.25 : cls == 1u ? 0.4 : 1.5;
        vec3 c = lp;
        if (xi.z >= lampBeamShare(lp, p)) { R = POOL_RADIUS; c.y = lampGround(lp, w) + POOL_HEIGHT; }
        float r = R * sqrt(xi.x), a = 6.2831853 * xi.y;
        size = 2.0 * R;
        return c + vec3(r * cos(a), 0.0, r * sin(a));
    }
    float ang = float((w >> 16) & 255u) * (6.2831853 / 256.0);
    vec3 N = vec3(cos(ang), 0.0, sin(ang)), T = vec3(-N.z, 0.0, N.x);
    float hw = max(float((w >> 24) & 63u) * 0.125 - 0.3, 0.3), hh = 1.25;
    size = 2.0 * max(hw, hh);
    return lp - N * 0.8 + T * ((xi.x * 2.0 - 1.0) * hw) + vec3(0.0, 0.35 + (xi.y * 2.0 - 1.0) * hh, 0.0);   // 20 cm proud of the glass
}

// Whether light record w casts shadows. An arcology's crown lights (LE_ARC_CROWN
// in src/city/light_tiles.c) stand for the cold light falling down the canyon from its
// glazed crown, a fill from far above rather than a light at the point they
// mark, so they light the galleries unshadowed.
// A vendor's neon icon (VL_NEON) neither: its light is a soft coloured spill from over the counter, where a
// shadow hardly shows, and a bar's own lights (nine of them) overran a pixel's shadow slots (NB6).
bool castsShadow(uint w) {
    if (isVendorLight(w)) return vendorKind(w) != VL_NEON;
    return (w & 3u) >= 2u || ((w >> 26) & 3u) != 2u;
}

// The middle of the emitter, as seen from p: where city.frag aims a hard shadow ray.
vec3 emitterCentre(vec3 lp, uint w, vec3 p) {
    if (isVendorLight(w)) return vendorKind(w) == VL_NEON ? lp - vendorWay(w) * 0.08 : vendorPoint(lp, w, p);
    if (isFlame(w)) return lp + vec3(0.0, 0.35 * float((w >> 8) & 0xFFFFu) / 16.0, 0.0);
    if ((w & 3u) < 2u) return lampBeamShare(lp, p) >= 0.5 ? lp : vec3(lp.x, lampGround(lp, w) + POOL_HEIGHT, lp.z);
    float ang = float((w >> 16) & 255u) * (6.2831853 / 256.0);
    return lp - vec3(cos(ang), 0.0, sin(ang)) * 0.8 + vec3(0.0, 0.35, 0.0);
}

// A light's identity in a pixel's shadow slots: the quarter-metre cell it
// stands in, counted in whole cells from its chunk, so the same lamp listed in
// two chunks' tables (and in successive frames) has the same id. 0 = empty.
uint lightId(ivec2 chunk, vec3 lp, uint w) {
    uvec3 q = uvec3(ivec3(floor(lp * 4.0)) + ivec3(chunk.x * 440, 0, chunk.y * 440));   // 440 = CHUNK_SIZE * 4
    uint h = q.x * 73856093u ^ q.y * 19349663u ^ q.z * 83492791u ^ (w & 3u) * 2654435761u;
    return clamp((h ^ (h >> 16)) & 0xFFFFu, 1u, CEIL_ID - 1u);
}

uint octEncode(vec3 n) {
    vec2 p = n.xy / (abs(n.x) + abs(n.y) + abs(n.z));
    if (n.z < 0.0) p = (1.0 - abs(p.yx)) * vec2(p.x >= 0.0 ? 1.0 : -1.0, p.y >= 0.0 ? 1.0 : -1.0);
    return packSnorm2x16(p);
}
vec3 octDecode(uint u) {
    vec2 p = unpackSnorm2x16(u);
    vec3 n = vec3(p, 1.0 - abs(p.x) - abs(p.y));
    float t = max(-n.z, 0.0);
    n.xy += vec2(n.x >= 0.0 ? -t : t, n.y >= 0.0 ? -t : t);
    return normalize(n);
}

// Interleaved gradient noise (Jimenez): neighbouring pixels well spread over [0,1).
float ign(vec2 px) { return fract(52.9829189 * fract(dot(px, vec2(0.06711056, 0.00583715)))); }

vec3 lampColor(int type) {
    return type == 0 ? vec3(1.0, 0.42, 0.10) * 1.0   // sodium: deep amber
                     : vec3(0.55, 0.80, 1.0) * 0.9;  // cold LED
}

/* The daylight a street lamp's photocell sees here (lampDaylight, set by each
 * shader that lights with the lamps: 0 by night and under the cities' deck,
 * where the lamps burn all day). */
float gLampDay = 0.0;
vec3 lampFault(uint fault, float t);
vec3 lampState(uint fault, float t) {
    // its photocell (DN7): each switches at its own level, 10-40 lux (0.2-0.8 units), so they go out one by one at dawn
    float cell = mix(0.2, 0.8, hfloat(hash_combine(fault >> 2, 0x9407u)));
    float on = 1.0 - smoothstep(cell * 0.85, cell * 1.15, gLampDay);
    return on > 0.0 ? lampFault(fault, t) * on : vec3(0.0);
}
/* Failing street lamps (lamp_fault in src/city/streets.c): fault & 3 is the state,
 * fault >> 2 a seed. 0 works; 1 is dead; 2 cycles, as a worn sodium lamp does:
 * it runs, sputters, goes out, then restrikes with a red glow that warms back
 * to orange; 3 is dim and reddened. Multiplies the lamp's colour. */
vec3 lampFault(uint fault, float t) {
    uint state = fault & 3u, s = fault >> 2;
    if (state == 0u) return vec3(1.0);
    if (state == 1u) return vec3(0.0);
    if (state == 3u) return vec3(0.30, 0.17, 0.11);
    float period = 9.0 + 8.0 * hfloat(hash_combine(s, 1u));
    float ph = fract(t / period + hfloat(s));
    if (ph < 0.5) return vec3(1.0);
    if (ph < 0.66) return vec3(step(0.45, hfloat(hash_combine(s, uint(t * 14.0)))) * 0.9 + 0.1);   // sputtering
    if (ph < 0.82) return vec3(0.0);                                                                // out
    float w = smoothstep(0.82, 1.0, ph);                                                            // restrike
    return mix(vec3(0.25, 0.04, 0.03), vec3(1.0), w) * mix(0.3, 1.0, w);
}

float luma(vec3 c) { return dot(c, vec3(0.2126, 0.7152, 0.0722)); }

/* How much light record w (at lp) throws on a surface at p, facing n and seen
 * along V, before shadowing: its falloff, its lit side (shop light wraps round,
 * as addShop's does) and a rough mirror lobe, so a lamp glinting in a wet
 * street counts even when it barely lights it. Picks which lights get soft
 * shadows, and which are too faint to shadow at all. */
float lightImportance(vec3 p, vec3 n, vec3 V, vec3 lp, uint w) {
    vec3 l = lp - p;
    float d = length(l);
    vec3 L = l / max(d, 1e-4);
    float ndl = dot(n, L);
    float glint = ndl > 0.0 ? 4.0 * pow(max(dot(reflect(-V, n), L), 0.0), 24.0) : 0.0;
    uint type = w & 3u;
    if (isVendorLight(w)) {
        vec3 lv = vendorPoint(lp, w, p) - p;
        float dv = length(lv);
        float nv = dot(n, lv / max(dv, 1e-4));
        float gv = nv > 0.0 ? 4.0 * pow(max(dot(reflect(-V, n), lv / max(dv, 1e-4)), 0.0), 24.0) : 0.0;
        return vendorFalloff(w, dv) * luma(vendorTint(w)) * (max(nv, 0.0) + 0.05 + gv);
    }
    if (isFlame(w)) return flameFalloff(l) * luma(fireColor(0.6)) * (max(ndl, 0.0) + 0.05 + glint);
    if (type < 2u) return lampFalloff(l) * luma(lampColor(int(type))) * (max(ndl, 0.0) + 0.05 + glint);
    return shopFalloff(d) * 0.6 * (0.35 + 0.65 * max(ndl, 0.0) + glint);
}

/* Neon flicker modes (the sign material's flicker bits): 0 steady,
 * 1 occasional dropout, 2 failing tube that buzzes and dims. */
float neonFlicker(uint seed, uint mode, float t) {
    if (mode == 0u) return 1.0;
    if (mode == 1u) {
        float burst = step(0.93, hfloat(hash_combine(seed, uint(floor(t * 0.5)))));
        return 1.0 - burst * step(0.5, hfloat(hash_combine(seed, uint(floor(t * 14.0)))));
    }
    float ph = fract(t * 0.23 + hfloat(seed));
    float buzz = step(0.85, ph) * step(0.4, hfloat(hash_combine(seed, uint(t * 20.0))));
    return mix(1.0, 0.15, buzz) * (0.85 + 0.15 * sin(t * 120.0));
}

/* A vendor light's colour now: its tint and strength's share by its flicker (a
 * neon's as its tubes', neonFlicker; a flame's dancing a little). */
vec3 vendorLightColor(uint w, float t) {
    vec3 c = vendorTint(w);
    uint k = vendorKind(w), seed = (w >> 8) & 255u;
    if (k == VL_NEON) c *= neonFlicker(seed, (w >> 29) & 3u, t);
    if (k == VL_FLAME) c *= 0.8 + 0.4 * vnoise(vec2(t * 9.0, float(seed) * 1.7), 0xF1A5u);
    if (isHomeLight(w)) c *= houseLampOn(seed);   // its photocell's fade
    return c;
}

// Video screens change advert every slot (ADVERT_SLOT_SECONDS), each screen on its own
// clock; the slot's hash picks an authored advert or a procedural scene (adverts.glsl)
// and the scene's colours. advertPhase: how far through its slot a screen is, 0..1.
float advertClock(uint seed, float t) { return (t + hfloat(seed) * 30.0) / ADVERT_SLOT_SECONDS; }
uint screenAdvert(uint seed, float t) { return hash_combine(seed, uint(floor(advertClock(seed, t)))); }
float advertPhase(uint seed, float t) { return fract(advertClock(seed, t)); }

/* ---------------- the planet ----------------
 * The world is a sphere of PLANET_RADIUS and world X/Z a chart of it (see
 * src/terrain/terrain.h, "The planet"). The terrain, the distant proxies and
 * the planet's patches are drawn curving away from the camera; the city's
 * chunks are not (within VIEW_DISTANCE the ground falls 0.28 m at most, a
 * tenth of a pixel there), so their shadows and reflections stay exact. */

// A point at camera-relative chart offset d (m) and world height h, in the
// camera's local frame. terrain_bend (src/terrain/terrain_world.c) is its C
// mirror and explains the arithmetic.
vec3 planetBend(vec2 d, float h) {
    const float R = PLANET_RADIUS;
    float s = length(d), th = s / R;
    float sinc = th > 1e-3 ? sin(th) / th : 1.0 - th * th / 6.0;
    float k = (1.0 + h / R) * sinc, hs = sin(0.5 * th);
    return vec3(d.x * k, (h - frame.camPos.y) - (R + h) * 2.0 * hs * hs, d.y * k);
}

// A direction at d turned as planetBend turns the ground there: up tips away
// from the camera by the angle d subtends at the planet's centre.
vec3 planetTilt(vec2 d, vec3 n) {
    float s = length(d);
    if (s < 1.0) return n;
    vec2 r = d / s;
    float th = s / PLANET_RADIUS, c = cos(th), sn = sin(th);
    float nr = dot(n.xz, r);
    vec2 nt = n.xz - nr * r;
    float nr2 = nr * c + n.y * sn;
    return vec3(nt.x + nr2 * r.x, n.y * c - nr * sn, nt.y + nr2 * r.y);
}

// How far the ground at camera-relative horizontal offset d has fallen below
// the camera's level (m): what to add back to a camera-frame height for the
// height above the ground beneath.
float planetDrop(vec2 d) { return dot(d, d) * (0.5 / PLANET_RADIUS); }

/* ---------------- the weather ----------------
 * The rain clouds gather over the cities (src/core/clouds.h), and under them
 * the city lights the night: the deck's underside and the smog glow
 * sodium-orange. Out in the countryside the sky is clear. The moon lights
 * the land there, faintly, and the stars are out (sky.frag). */

// How far camera-relative ground point rel lies beyond the footprint of the
// nearest city drawn (m; < 0 inside it).
float cityEdge(vec2 rel) {
    float e = 1e9;
    for (int i = 0; i < int(frame.sky.y); ++i) e = min(e, length(rel - frame.cities[i].xy) - frame.cities[i].z);
    return e;
}
// ...and the ground the deck hangs over there (world Y): each city's own over
// it, running from one's to the next's between them (DECK_BLEND, clouds.h;
// the C mirror, at the eye, is in src/app/weather.c). The deck's heights
// (CLOUD_LOW, CLOUD_HIGH, DECK_OVER, clouds.comp's) count from it.
float cityEdge(vec2 rel, out float datum) {
    float e = 1e9, d = 0.0, wsum = 0.0;
    for (int i = 0; i < int(frame.sky.y); ++i) {
        float ei = length(rel - frame.cities[i].xy) - frame.cities[i].z;
        float w = DECK_BLEND / (max(ei, 0.0) + DECK_BLEND);
        w *= w; w *= w;
        d += w * frame.cities[i].w;
        wsum += w;
        e = min(e, ei);
    }
    datum = wsum > 0.0 ? d / wsum : 0.0;
    return e;
}

// The cities' cloud over rel, edge = cityEdge(rel) there: 1 over a city and
// its border, falling to 0 over the countryside along a ragged line. The C
// mirror, at the camera, is in src/app/weather.c.
float cloudCover(vec2 rel, float edge) {
    if (edge < CLOUD_BORDER - CLOUD_RAGGED) return 1.0;
    if (edge > CLOUD_BORDER + CLOUD_FADE + CLOUD_RAGGED) return 0.0;
    vec2 w = frame.camPos.xz + rel;
    float e = edge + CLOUD_RAGGED * (2.0 * fbm(w / 5000.0, 0xC1A0u) - 1.0);
    return 1.0 - smoothstep(CLOUD_BORDER, CLOUD_BORDER + CLOUD_FADE, e);
}

// How much of a city's light reaches the air and the cloud over ground
// `edge` beyond the city (cityEdge): all of it over the city, none past the
// border's outer line.
float cityLight(float edge) { return 1.0 - smoothstep(0.0, CLOUD_BORDER, edge); }

// The moon, so far off that its light falls the same way everywhere. Where
// it stands, and how much of it is lit, is the world clock's (src/app/
// sky_clock.c: the real moon over the camera's place on the planet), and so
// are the stars; it rises and sets, and some nights it is new. The sun
// (SUN_DIR) lights the air (DN3) and the land (DN4: SUN_LAND).
#define MOON_DIR (frame.moon.xyz)   // unit: towards the moon
#define SUN_DIR  (frame.sun.xyz)    // unit: towards the sun
// In LIGHT_LUX units (light_units.h), the moon and the stars are NIGHT_LIFT times the real ones: a full moon's
// 0.35 is 17 lux (the real one's 0.25), the starlight's 0.002 is 0.1 lux (the real one's, with airglow, 0.0015).
const vec3  MOON_FULL = vec3(0.50, 0.58, 0.80) * 0.60;   // the light a full moon high up throws on ground square to it
#define MOON_LIGHT (MOON_FULL * frame.moon.w)            // the moon's tonight: its phase, and none once it has set
const vec3  STARLIGHT = vec3(0.0016, 0.0020, 0.0032);    // the clear night sky's own glow, from above

/* ---------------- the air ----------------
 * Two layers (README, "Sky"). The clear air (atmosphere.glsl; Hillaire 2020)
 * up to 100 km: the sky (sky.frag, from the sky-view table made each frame:
 * shaders/atmo_skyview.comp), and along every sight line its blue haze
 * (airLight), lit by the sun and the moon as they stand. Under it the smog
 * near the ground (hazeAmount), much thicker: by day it scatters the sun's
 * light and the sky's (smogLight), by night it glows with the city's light
 * from below and the sky's own faint light (nightGlow). Fog takes the smog's
 * colour (hazeColor), which is the sky's at the horizon, so the finite view
 * distance dissolves seamlessly into it. */

// The eye's height above the planet's sphere, in the air's kilometres (atmosphere.glsl), kept inside the air.
float airEyeH() { return clamp(frame.camPos.y * 1e-3, 0.002, ATMO_HEIGHT - 0.01); }
// The moon's light into the air (the sky's table, atmo_skyview.comp): MOON_AIR of what it throws on the land.
#define AIR_MOON_LIGHT (MOON_LIGHT * MOON_AIR)
/* The air's light at the eye (shaders/atmo_eye.comp, a couple of frames late):
 * the sun's through the air (white above it, reddened as it sinks), none once
 * it has set; the moon's (AIR_MOON_LIGHT) likewise; and the mean radiance all
 * round, the sky above and the lit ground below, which stands for the light
 * the haze scatters on. Engine units. */
#define AIR_SUN  (frame.air[0].rgb)
#define AIR_MOON (frame.air[1].rgb)
#define AIR_SKY  (frame.air[2].rgb)

/* The light on the land (DN4): the sun's on ground square to it, through the
 * air, while it is the directional light (frame.dirMix.x: src/render/
 * renderer.c), and the moon's, which fades in as the sun sinks through
 * twilight and so is the whole of MOON_LIGHT by night. */
#define SUN_LAND  (AIR_SUN * frame.dirMix.x)
#define MOON_LAND (MOON_LIGHT * frame.dirMix.y)

/* How much of SUN_LAND reaches a point at rel (camera-relative, as drawn:
 * bent down over the planet): AIR_SUN is the sun as the eye sees it, so a
 * point lower than the eye, or far round the planet's curve, may have seen
 * it set already. The share of its disc over that point's horizon (its height
 * over the planet's sphere, its own up) over the share the eye sees
 * (frame.air[0].w), at most 1: land higher than the eye can't keep the sun
 * once it has set at the eye (the air's light is the eye's). */
float sunOverAt(vec3 rel) {
    float eye = frame.air[0].w;
    if (eye <= 0.0) return 0.0;
    float h = max(frame.camPos.y + rel.y + planetDrop(rel.xz), 0.0), r = PLANET_RADIUS + h;
    vec3 up = normalize(vec3(rel.x, PLANET_RADIUS, rel.z));
    float muH = -sqrt(h * (r + PLANET_RADIUS)) / r;
    return min(clamp((dot(SUN_DIR, up) - muH) / (2.0 * SUN_RADIUS) + 0.5, 0.0, 1.0) / eye, 1.0);
}

/* The clear sky's light on a surface facing n (shaders/atmo_eye.comp: its
 * radiance over the directions above the horizon as L1 harmonics, so the
 * blue overhead and the bright sky round the sun), none from below it.
 * Engine units. skyRadiance is that sky as seen along dir, as smooth. */
vec3 skyIrradiance(vec3 n) {
    return max(frame.air[4].rgb + n.x * frame.air[5].rgb + n.y * frame.air[6].rgb + n.z * frame.air[7].rgb, vec3(0.0));
}
vec3 skyRadiance(vec3 dir) {
    return max(frame.air[4].rgb + 1.5 * (dir.x * frame.air[5].rgb + dir.y * frame.air[6].rgb + dir.z * frame.air[7].rgb), vec3(0.0)) * (1.0 / AIR_PI);
}

/* How much of the daylight gets through the cities' cloud where its cover
 * is `cover`: DECK_DAYLIGHT (clouds.h) under the whole deck, thinning with
 * it towards the countryside (its optical depth goes as the cover), all of it
 * under a clear sky. daylightThrough: round the camera (frame.sky.z); the
 * moon's and the sky's light likewise. */
float deckThrough(float cover) { return pow(DECK_DAYLIGHT, cover); }
float daylightThrough() { return deckThrough(frame.sky.z); }
/* What sky.frag dims the sky by before the clouds go over it: about what the
 * deck over the eye lets through along dir (all of it towards the horizon,
 * where the deck thins out to the country). clouds.comp divides it back out
 * of its transmittance over the sky, so a pixel of sky comes out the same;
 * but a pixel the MSAA resolve shares between the sky and a thin near thing
 * (a lamp post, a cable), which the clouds take as the near thing's and pass
 * through, then holds the deck's dim sky, not the bare day's white (DL5). */
float skyUnderDeck(vec3 dir) { return deckThrough(frame.sky.z * smoothstep(0.02, 0.25, dir.y)); }
/* The colour the sooty deck gives the daylight through it: a cool,
 * slightly green grey, so the lamps' sodium and the neon read warm against
 * it (DL1). Luminance-neutral (luma 1), all of it under the whole deck. And
 * deckLight, the daylight's share through the deck in that colour. */
const vec3 DECK_TINT = vec3(0.88, 1.0, 1.0) / 0.97449;
vec3 deckTint(float cover) { return mix(vec3(1.0), DECK_TINT, cover); }
vec3 deckLight(float cover) { return deckThrough(cover) * deckTint(cover); }

/* ---------------- the city by day (DN6) ----------------
 * The cities' cloud over a point at rel (camera-relative, as drawn) whose
 * cityEdge is edge, the deck there over ground datum: its cover there
 * (cloudCover), less where the point stands up through the deck (DECK_OVER,
 * clouds.h), as the land takes it (landSky). */
float skyCoverAt(vec3 rel, float edge, float datum) {
    float h = frame.camPos.y + rel.y + planetDrop(rel.xz) - datum;   // its height over the planet's sphere, over the deck's ground
    return cloudCover(rel.xz, edge) * (1.0 - smoothstep(DECK_OVER, CLOUD_HIGH, h));
}
float skyCover(vec3 rel) {
    float datum, edge = cityEdge(rel.xz, datum);
    return skyCoverAt(rel, edge, datum);
}

// The daylight on level ground under a clear sky, unshadowed: the sun's (SUN_LAND) and the sky's.
vec3 dayLevel() { return SUN_LAND * max(SUN_DIR.y, 0.0) + skyIrradiance(vec3(0.0, 1.0, 0.0)); }

/* The deck's sun side (DL3). Seen from under it, a sooty deck isn't evenly
 * grey: it glows brighter on the sun's side, so the light through it has a
 * direction. DECK_SUN_SHARE of what gets through comes from there, from
 * DECK_SUN_TILT of the way from straight up towards the sun (never lower than
 * DECK_SUN_LOW, so a low sun doesn't send it along the street), out of a cone
 * DECK_SUN_CONE wide, so its shadows are soft; none of it once the sun has
 * set. The rest stays the even overcast. */
const float DECK_SUN_SHARE = 0.45, DECK_SUN_TILT = 0.6;
const float DECK_SUN_LOW = 0.5736;    // sin 35 degrees
const float DECK_SUN_CONE = 0.35;     // half-angle, rad (20 degrees)
float deckSunShare() { return DECK_SUN_SHARE * smoothstep(-0.02, 0.2, SUN_DIR.y); }
vec3 deckSunDir() {
    vec3 d = normalize(mix(vec3(0.0, 1.0, 0.0), SUN_DIR, DECK_SUN_TILT));
    if (d.y < DECK_SUN_LOW) {
        vec2 h = d.xz / max(length(d.xz), 1e-5) * sqrt(1.0 - DECK_SUN_LOW * DECK_SUN_LOW);
        d = vec3(h.x, DECK_SUN_LOW, h.y);
    }
    return d;
}
/* How bright the deck's underside is seen along dir (dir.y > 0) against its
 * mean: dimmer than the even grey away from the sun, brighter towards it, a
 * broad lobe (cos^2 about deckSunDir, about the light's own share over the
 * sky above). 1 looking down, and at night. */
float deckSunGlow(vec3 dir) {
    float s = deckSunShare(), c = max(dot(dir, deckSunDir()), 0.0);
    return mix(1.0, (1.0 - s) + s * 2.0 * c * c, smoothstep(-0.1, 0.05, dir.y));
}
/* The daylight's one directional light on the city under cover `cover`: the
 * deck's sun side (all of it under the whole deck) and a clear sky's sun
 * (where a tower stands up through the deck, and out past its edge), as one
 * light from between them, weighted by how bright each is. light: what it
 * throws on a surface square on to dir, through the deck; cone: its
 * half-angle (the sun's own disc, or the deck's bright side). */
struct DaySun { vec3 dir, light; float cone; };
DaySun daySun(float cover) {
    vec3 dd = deckSunDir();
    vec3 deck = dayLevel() * (deckSunShare() * cover / dd.y);   // square on: dayLevel's share on level ground
    vec3 sun = SUN_LAND * (1.0 - cover);
    float wd = luma(deck), ws = luma(sun);
    DaySun s;
    s.dir = normalize(dd * wd + SUN_DIR * ws + vec3(0.0, 1e-6, 0.0));
    s.light = (deck + sun) * deckLight(cover);
    s.cone = (wd * DECK_SUN_CONE + ws * SUN_RADIUS) / max(wd + ws, 1e-9);
    return s;
}

/* What the city's surfaces take of the daylight, facing n, under the cities'
 * cloud where its cover is `cover`, seeing `open` of the sky (cityOpen). Under
 * the deck deckThrough of it gets through, spread over its underside as an
 * even overcast (the land's landDaylight) brighter on the sun's side (daySun).
 * Where its shadow is traced the city's lights add that side as a light
 * (city/lighting.glsl addDaySun); elsewhere it is only thinned by how much of
 * the sky the surface sees, as the sky's light is. What the sky doesn't show
 * comes back off the streets and the facades round about, CITY_BOUNCE of the
 * light on them. */
const float CITY_BOUNCE = 0.15;
/* Its terms, each through the deck: the even light from the sky above (the
 * deck's grey less its sun side, or a clear sky's own light), the light with
 * a direction (daySun), both before `open` takes its share of them; and the
 * bounce, which grows as `open` falls. cityDaylight = (even + sun * sunK) *
 * open + bounce (sunK 0: the caller adds the sun itself, shadowed). Where the
 * sky is traced (DL2), `ao` scales the bounce (city/lighting.glsl cityOpenHere:
 * by how lit what is round about is, and how near it shuts the surface in). */
struct CityDay { vec3 even, sun, bounce; };
CityDay cityDaylightParts(vec3 n, float cover, float open, float ao) {
    vec3 level = dayLevel();
    vec3 grey = level * ((0.5 + 0.5 * n.y) * (1.0 - deckSunShare()));
    vec3 through = deckLight(cover);
    DaySun s = daySun(cover);
    CityDay d;
    d.even = mix(skyIrradiance(n), grey, cover) * through;
    d.sun = s.light * max(dot(n, s.dir), 0.0);
    d.bounce = level * (CITY_BOUNCE * (0.5 - 0.5 * n.y + (1.0 - open)) * ao * through);
    return d;
}
CityDay cityDaylightParts(vec3 n, float cover, float open) { return cityDaylightParts(n, cover, open, 1.0); }
vec3 cityDaylight(vec3 n, float cover, float open, float ao, float sunK) {
    CityDay d = cityDaylightParts(n, cover, open, ao);
    return (d.even + d.sun * sunK) * open + d.bounce;
}
vec3 cityDaylight(vec3 n, float cover, float open) { return cityDaylight(n, cover, open, 1.0, 1.0); }

/* Whether the shadow passes trace the city's sky (DL2): while the daylight
 * under the whole deck is more than about the night's fill (0.007, cityAmbient),
 * from deep in the twilight; skyTraceWeight brings the traced sky in over
 * cityOpen as the daylight grows, so its starting never shows. */
float skyTraceLevel() { return luma(dayLevel()) * DECK_DAYLIGHT; }
bool  skyTraceOn() { return skyTraceLevel() > 0.003; }
float skyTraceWeight() { return smoothstep(0.003, 0.015, skyTraceLevel()); }

/* The daylight debug view (DAYLIGHT_DEBUG: --daylightdebug, F10 twice): the
 * city's daylight on white, each term in a false colour at its own
 * luminance: the even light from the sky grey-white, the sun's side yellow
 * (seen by sunVis of it: its traced shadow, or open), the bounce blue, and in
 * red what the sky's occlusion and the sun's shadow take from the first two,
 * so a surface lit fully is pale and a closed-in one red-and-blue. At the
 * same scale as the lights' view (SHADOWS_DEBUG). */
vec3 cityDaylightDebug(vec3 n, float cover, float open, float ao, float sunVis) {
    CityDay d = cityDaylightParts(n, cover, open, ao);
    float even = luma(d.even), sun = luma(d.sun), bounce = luma(d.bounce);
    vec3 c = vec3(0.92, 0.95, 1.0) * (even * open) + vec3(1.0, 0.8, 0.25) * (sun * sunVis) +
             vec3(0.2, 0.4, 1.0) * bounce + vec3(1.0, 0.05, 0.03) * (even * (1.0 - open) + sun * (1.0 - sunVis));
    return c * 0.3 + vec3(0.004);
}
vec3 cityDaylightDebug(vec3 n, float cover, float open) { return cityDaylightDebug(n, cover, open, 1.0, open); }

/* How much of the sky a city surface facing n sees, h metres above the ground
 * its building stands on: down among the towers less than half of it (a
 * wall's own half the more so), all of it from the rooftops. The estimate
 * where the sky isn't traced (DL2: beyond SHADOW_FAR, the proxies, impostors). */
float cityOpen(vec3 n, float h) { return mix(0.4 + 0.15 * max(n.y, 0.0), 1.0, smoothstep(0.0, 90.0, h)); }

/* The city's light all round (city/lighting.glsl ambientLight, the proxies'):
 * by night the overcast's faint fill from above and the streets' warm bounce
 * from below, twice as much near the ground (0.007-0.009, about 0.4 lux,
 * LIGHT_LUX); by day the daylight (cityDaylight), seeing `open` of the sky
 * with `ao` of the bounce (traced, or cityOpen's estimate and 1). */
vec3 cityAmbient(vec3 n, float h, float cover, float open, float ao, float sunK) {
    vec3 sky = vec3(0.006, 0.007, 0.013);
    vec3 bounce = vec3(0.013, 0.008, 0.006);
    float up = n.y * 0.5 + 0.5;
    return mix(bounce, sky, up) * (0.8 + 0.8 * exp(-h / 30.0)) + cityDaylight(n, cover, open, ao, sunK);
}
vec3 cityAmbient(vec3 n, float h, float cover) { return cityAmbient(n, h, cover, cityOpen(n, h), 1.0, 1.0); }

/* How much of the sky the eye sees from among a city's towers (DL4): 0 at
 * street level, 1 from 90 m up (cityOpen's rise) or out of the city. */
float eyeClear() {
    float h = max(frame.camPos.y - frame.weather.z, 0.0);
    return mix(1.0, smoothstep(0.0, 90.0, h), frame.sky.x);
}
/* The share of the day's light the air round the eye gets (DL4): down in the
 * streets the haze and the rain's mist see the sky as the walls do, about
 * EYE_AIR_STREET of it (cityOpen's 0.4-0.55), so they darken with the street
 * instead of hanging as a bright grey wash in front of the lamps and signs.
 * 1 by night, so the night's haze is as it was. */
const float EYE_AIR_STREET = 0.45;
float eyeAirDaylight() { return mix(1.0, mix(EYE_AIR_STREET, 1.0, eyeClear()), smoothstep(-0.02, 0.2, SUN_DIR.y)); }

/* The signs, screens and LED strips turn up by day, as LED signage does (it
 * dims at night): SIGN_DAY_GAIN once the sun is up, about the stop the day
 * under the deck is exposed over the night (DL1's key), so they read and
 * bloom by day as they do at night (DL4). Lamps and lit rooms keep theirs. */
const float SIGN_DAY_GAIN = 2.3;
float signDayGain() { return mix(1.0, SIGN_DAY_GAIN, smoothstep(-0.02, 0.2, SUN_DIR.y)); }

/* The sky by day seen along R from under cover: the clear sky (skyRadiance),
 * the deck's even grey under it; and its mean radiance (dayOvercast), what a
 * window or skylight sees of it. None by night. */
vec3 daySky(vec3 R, float cover) {
    return mix(skyRadiance(R), dayLevel() * (deckSunGlow(R) / AIR_PI), cover) * deckLight(cover);
}
vec3 dayOvercast(float cover) {
    return mix(skyIrradiance(vec3(0.0, 1.0, 0.0)), dayLevel(), cover) * (deckLight(cover) / AIR_PI);
}

/* ---------------- the city's own clock (DN7) ----------------
 * gLampDay for a lamp under the cities' cloud where its cover is `cover`:
 * the daylight on open ground (units: 1 is LIGHT_LUX), none once the cover
 * is more than half, so the lamps stay on all day under the deck and switch
 * by the light out past its edge. */
float lampDaylight(float cover) {
    return luma(dayLevel()) * deckThrough(cover) * (1.0 - smoothstep(0.3, 0.5, cover));
}

/* How many of the rooms lit at the captures' hour (SKY_CAPTURE_UTC: a
 * weekday, 18:57 local) are lit at this hour (frame.clock), per hour of the
 * local solar day, weekdays and weekends. Offices fill by day (more than at
 * 19:00: litChance clamps), empty through the evening to the night's few
 * left on; homes light up in the evening, a little at breakfast, dim at 3am. */
const float OFFICE_WEEK[24] = float[](0.35, 0.32, 0.30, 0.30, 0.30, 0.35, 0.50, 0.90, 1.50, 1.80, 1.80, 1.80,
                                      1.75, 1.80, 1.80, 1.80, 1.75, 1.40, 1.00, 1.00, 0.80, 0.65, 0.50, 0.42);
const float OFFICE_END[24]  = float[](0.30, 0.30, 0.30, 0.30, 0.30, 0.30, 0.30, 0.30, 0.40, 0.50, 0.55, 0.55,
                                      0.55, 0.55, 0.55, 0.55, 0.55, 0.50, 0.45, 0.40, 0.38, 0.35, 0.33, 0.30);
const float HOME_WEEK[24]   = float[](0.55, 0.35, 0.25, 0.20, 0.20, 0.28, 0.60, 0.75, 0.50, 0.35, 0.30, 0.30,
                                      0.32, 0.30, 0.30, 0.35, 0.50, 0.75, 1.00, 1.00, 1.00, 0.95, 0.85, 0.70);
const float HOME_END[24]    = float[](0.70, 0.50, 0.35, 0.25, 0.20, 0.20, 0.25, 0.35, 0.50, 0.55, 0.50, 0.45,
                                      0.45, 0.45, 0.45, 0.50, 0.65, 0.85, 1.00, 1.00, 1.00, 1.00, 0.90, 0.80);
bool cityWeekend() { return frame.clock.y >= 4.5; }
float cityHours(bool home) {
    float h = mod(frame.clock.x, 24.0), f = fract(h);
    int a = int(h) % 24, b = (a + 1) % 24;
    bool we = cityWeekend();
    float va = home ? (we ? HOME_END[a] : HOME_WEEK[a]) : (we ? OFFICE_END[a] : OFFICE_WEEK[a]);
    float vb = home ? (we ? HOME_END[b] : HOME_WEEK[b]) : (we ? OFFICE_END[b] : OFFICE_WEEK[b]);
    return mix(va, vb, f);
}
/* HM6a: a house's outside lights (its lamp byte: src/city/homes.c home_lamp_byte, from its unit's seed): by the lamps'
 * photocells (DN7: on under the cities' deck all day, out in daylight past its edge) and by the hour: most houses keep
 * a light on through the evening, fewer in the small hours. Its kit's lit glass (house.glsl houseLightOn) and its light
 * records (vendorLightOff) both read this. */
float houseLampOn(uint lampByte) {
    float day = 1.0 - smoothstep(0.25, 0.6, gLampDay);
    float share = clamp(0.35 + 0.5 * cityHours(true), 0.0, 0.9);
    return (float(lampByte) + 0.5) * (1.0 / 256.0) < share ? day : 0.0;
}

/* HM6b: the share of a house's windows lit (house.glsl houseGlass, proxy.frag): the concept sheets' evening (about 0.6 from
 * 18:00 to 21:00) falling to about a tenth by 03:00 (the user's call, 2026-12-06), a quarter more under the deck (its cover);
 * by day few, past the deck's edge none (the lamps' photocells, lampDay). */
float houseWindowShare(float lampDay, float cover) {
    return min(0.6 * cityHours(true) * mix(1.0, 1.25, cover), 0.9) * (1.0 - smoothstep(0.1, 0.6, lampDay));
}

/* A building's share of lit rooms (litFrac, the facades' and proxies') at
 * this hour: homes where tintSel < 0.5 (makeRoom), offices otherwise. */
float cityLitFrac(float litFrac, float tintSel) { return min(litFrac * cityHours(tintSel < 0.5), 0.9); }

/* The baked open-plan floors' light states by hour (impostor_pick.glsl): where
 * a floor's own hash falls among the cuts picks after hours (< x), the late
 * shift (< y), the cleaners' (< z: every panel on, which stands in for the
 * working day) or dark with screens. At 18-19 on a weekday they are the split
 * the captures had (55/20/12/13 %). */
const vec3 OFFICE_STATES_WEEK[24] = vec3[](
    vec3(0.78, 0.83, 0.88), vec3(0.78, 0.83, 0.88), vec3(0.78, 0.83, 0.88), vec3(0.78, 0.83, 0.88),
    vec3(0.78, 0.83, 0.88), vec3(0.72, 0.77, 0.88), vec3(0.60, 0.66, 0.88), vec3(0.35, 0.45, 0.86),
    vec3(0.05, 0.15, 0.90), vec3(0.05, 0.15, 0.90), vec3(0.05, 0.15, 0.90), vec3(0.05, 0.15, 0.90),
    vec3(0.05, 0.15, 0.90), vec3(0.05, 0.15, 0.90), vec3(0.05, 0.15, 0.90), vec3(0.05, 0.15, 0.90),
    vec3(0.05, 0.15, 0.90), vec3(0.25, 0.50, 0.88), vec3(0.55, 0.75, 0.87), vec3(0.55, 0.75, 0.87),
    vec3(0.50, 0.62, 0.86), vec3(0.50, 0.60, 0.86), vec3(0.62, 0.70, 0.87), vec3(0.72, 0.78, 0.88));
const vec3 OFFICE_STATES_END[24] = vec3[](
    vec3(0.80, 0.85, 0.90), vec3(0.80, 0.85, 0.90), vec3(0.80, 0.85, 0.90), vec3(0.80, 0.85, 0.90),
    vec3(0.80, 0.85, 0.90), vec3(0.80, 0.85, 0.90), vec3(0.80, 0.85, 0.90), vec3(0.78, 0.84, 0.90),
    vec3(0.70, 0.82, 0.90), vec3(0.60, 0.80, 0.90), vec3(0.60, 0.80, 0.90), vec3(0.60, 0.80, 0.90),
    vec3(0.60, 0.80, 0.90), vec3(0.60, 0.80, 0.90), vec3(0.60, 0.80, 0.90), vec3(0.60, 0.80, 0.90),
    vec3(0.60, 0.80, 0.90), vec3(0.65, 0.81, 0.90), vec3(0.70, 0.82, 0.90), vec3(0.70, 0.82, 0.90),
    vec3(0.72, 0.83, 0.90), vec3(0.74, 0.84, 0.90), vec3(0.76, 0.84, 0.90), vec3(0.78, 0.85, 0.90));
vec3 officeStates() {
    float h = mod(frame.clock.x, 24.0), f = fract(h);
    int a = int(h) % 24, b = (a + 1) % 24;
    return cityWeekend() ? mix(OFFICE_STATES_END[a], OFFICE_STATES_END[b], f) : mix(OFFICE_STATES_WEEK[a], OFFICE_STATES_WEEK[b], f);
}

/* The night's own glow in the haze, light no sun or moon gives it: near a
 * city (frame.sky.x towards 1) warm sodium-lit smog at the horizon and a dim
 * glow overhead (the city's low haze 0.059, 0.9 cd/m2); out in the
 * countryside the airglow and the far cities' light, cold and faint. */
vec3 nightGlow(vec3 dir) {
    float y = dir.y, g = frame.sky.x;
    vec3 low  = mix(vec3(0.011, 0.013, 0.020), vec3(0.095, 0.050, 0.036), g);     // the land's .. sodium-lit smog
    vec3 mid  = mix(vec3(0.0055, 0.0066, 0.012), vec3(0.034, 0.026, 0.040), g);
    vec3 high = mix(vec3(0.0018, 0.0023, 0.005), vec3(0.005, 0.007, 0.014), g);
    vec3 c = mix(low, mid, smoothstep(-0.02, 0.22, y));
    return mix(c, high, smoothstep(0.18, 0.75, y));
}

/* The light the smog sends along -dir, seen thick (atmosphere.h, SMOG_*): the
 * sun's and the moon's scattered forward round them (the aureole), and the
 * light from all round (AIR_SKY), the more for the light the smog passes on
 * through itself. Dimmed under the cities' cloud. */
vec3 smogLight(vec3 dir) {
    vec3 day = (AIR_SUN * hgPhase(dot(dir, SUN_DIR), SMOG_G) + AIR_SKY * SMOG_MS) * eyeAirDaylight();
    return (day + AIR_MOON * hgPhase(dot(dir, MOON_DIR), SMOG_G)) * (SMOG_ALBEDO * daylightThrough());
}

// The haze's colour along dir: what fog mixes towards.
vec3 hazeColor(vec3 dir) { return nightGlow(dir) + smogLight(dir); }

// The mean of exp(-h / H) along a straight sight line from height h0 to h1.
float hazeMean(float h0, float h1, float H) {
    float dh = h1 - h0;
    return abs(dh) > 1.0 ? H * (exp(-h0 / H) - exp(-h1 / H)) / dh : exp(-h0 / H);
}

// hazeMean less `cover` of the part of the line above height cap (the smog
// capped there: hazeAmount): the line's heights clipped to over the cap.
float hazeMeanCapped(float h0, float h1, float H, float cap, float cover) {
    float m = hazeMean(h0, h1, H);
    if (cover <= 0.0 || max(h0, h1) <= cap) return m;
    float a = max(h0, cap), b = max(h1, cap), dh = h1 - h0;
    float above = abs(dh) > 1.0 ? H * (exp(-a / H) - exp(-b / H)) / dh : (h0 > cap ? exp(-h0 / H) : 0.0);
    return max(m - cover * above, 0.0);
}

// How much of the light from rel (camera-relative, dist away) the haze takes,
// for air of the given density (per metre) at street level, thinning with
// height: three quarters of it within HAZE_LOW_H or so of the ground, the
// rest within HAZE_HIGH_H, clear air above (distances.h). Heights count from
// the haze datum (frame.weather.z): the ground of the settlement, not y = 0,
// so a town on raised ground lies in its own street-level haze. They are
// heights above the planet's sphere, so ground bent down out of sight stays
// in the street's haze. Over the cities' cloud the smog stops at the deck's
// top, an inversion capping it (frame.smog): the cap and the cover are taken
// at the line's higher end, where the part of it over the cap lies (the eye
// looking down; the far end looking up). The C mirror for the planet's
// patches is planet_haze (src/render/planet_gpu.c).
float hazeAmount(vec3 rel, float dist, float density) {
    float h0 = max(frame.camPos.y - frame.weather.z, 0.0);
    float h1 = max(frame.camPos.y + rel.y + planetDrop(rel.xz) - frame.weather.z, 0.0);
    float cap = 1e9, cover = 0.0;
    if (max(h0, h1) > frame.smog.z) {   // over the lowest deck's top drawn
        float s = smoothstep(-30.0, 30.0, h0 - h1);
        cap = frame.smog.x; cover = frame.smog.y;
        if (s < 1.0) {
            float datum, edge = cityEdge(rel.xz, datum);
            cap = mix(CLOUD_HIGH + datum - frame.weather.z, cap, s);
            cover = mix(cloudCover(rel.xz, edge), cover, s);
        }
    }
    float low = hazeMeanCapped(h0, h1, HAZE_LOW_H, cap, cover), high = hazeMeanCapped(h0, h1, HAZE_HIGH_H, cap, cover);
    return 1.0 - exp(-dist * density * (0.25 * high + 0.75 * low));
}

// The chunks' edge (frame.weather.w: VIEW_DISTANCE, or nearer while the
// chunk pool is full; src/app/main.c), where a chunk replaces its distant
// proxies with a pop: a band of haze that takes EDGE_FOG of what is left
// there, rising over EDGE_FOG_WIDTH before it and held beyond, so the pop
// happens behind it. By distance alone, not thinned with height as
// hazeAmount is, so it hides the handover from the air too.
const float EDGE_FOG = 0.7, EDGE_FOG_WIDTH = 500.0;
float edgeFog(float haze, float dist) {
    float band = EDGE_FOG * smoothstep(frame.weather.w - EDGE_FOG_WIDTH, frame.weather.w, dist);
    return 1.0 - (1.0 - haze) * (1.0 - band);
}

// The city's haze: a street-level mean free path of CITY_HAZE metres, which
// rain shortens, and the band at the chunks' edge. Past it the city goes on
// as its distant proxies (src/render/proxy_gpu.c).
const float CITY_HAZE = 1100.0;
float cityHaze(vec3 rel, float dist) {
    float density = (1.0 + 1.2 * frame.weather.x) / CITY_HAZE;
    return hazeAmount(rel, dist, density);
}
float fogAmount(vec3 rel, float dist) { return edgeFog(cityHaze(rel, dist), dist); }

// The haze's density at street level (per metre) in the air round the camera:
// the city's (CITY_HAZE) near a city, the land's clearer air (TERRAIN_HAZE)
// out in the countryside.
float airDensity() { return (1.0 + 1.2 * frame.weather.x) / mix(TERRAIN_HAZE, CITY_HAZE, frame.sky.x); }

// The rain-cloud deck (clouds.comp) as reflections see it: an overcast lit
// sodium-orange from below, filling the upper sky.
// Its luminance 0.061 is 1 cd/m2 (LIGHT_NIT): five times the brightest real city-lit overcast.
const vec3 CLOUD_DECK = vec3(0.10, 0.052, 0.034);

/* What a reflection sees where the screen can't show it (the fallback that
 * screen-space reflections replace by confidence): the overcast lit
 * sodium-orange from below; around the horizon a blurred band of the lit
 * facades across the way, blocks of windows and the odd sign, varying with
 * direction; and below, the dark wet street under its lamps. By day the sky
 * (daySky) as it is round the camera, and the facades and street under it
 * (DAY_FACADES, DAY_STREET of the daylight on open ground, less light than
 * they take: radiance off a dark wall in a canyon). Down among the towers
 * (eyeClear) a reflection only reaches the day's sky steeply up; lower it
 * meets the facades across, so a puddle shows the dark street and its lamps
 * and signs, not a grey sky (DL4). */
const float DAY_FACADES = 0.03, DAY_STREET = 0.02;
vec3 envReflection(vec3 R) {
    float cover = frame.sky.z;
    vec3 day = dayLevel() * deckLight(cover);   // on open ground round the camera
    float clear = mix(smoothstep(0.35, 0.95, R.y), 1.0, eyeClear());
    vec3 up = CLOUD_DECK + daySky(R, cover) * clear + day * (DAY_FACADES * (1.0 - clear));
    vec3 c = mix(hazeColor(R) * 1.5, up, smoothstep(0.03, 0.3, R.y) * 0.85);
    float az = atan(R.z, R.x);
    float band = smoothstep(-0.3, -0.03, R.y) * (1.0 - smoothstep(0.08, 0.45, R.y));
    float rows = 0.45 + 0.55 * vnoise(vec2(az * 7.0, 0.0), 0xFAC1u);          // blocks of lit windows
    uint sh = hash2i(0xFAC3u, int(floor(az * 5.0)), 0);
    float sign_ = smoothstep(0.6, 0.85, vnoise(vec2(az * 13.0, 3.1), 0xFAC2u)) * (1.0 - smoothstep(-0.04, 0.1, R.y));
    vec3 facades = vec3(0.09, 0.068, 0.05) * rows + neonColor(sh) * sign_ * 0.12 + day * (DAY_FACADES * (1.4 - 0.6 * rows));
    c = mix(c, facades, band * 0.85);
    vec3 street = vec3(0.016, 0.014, 0.014) + lampColor(0) * 0.012 + day * DAY_STREET;
    return mix(c, street, smoothstep(-0.12, -0.4, R.y));
}

// Fresnel reflectance of window glass (n.V = cos of the view angle). Real
// panes never quite reach a perfect mirror at grazing angles: rain film,
// grime and the slight bow of large panes keep it to about 70%.
float glassFresnel(vec3 n, vec3 V) { return 0.04 + 0.66 * pow(1.0 - max(dot(n, V), 0.0), 5.0); }

// Forward (view-axis) distance from a reverse-Z depth value; 0 (the sky) is infinitely far.
float forwardDist(float z) { return z > 0.0 ? NEAR_PLANE * FAR_PLANE / (z * (FAR_PLANE - NEAR_PLANE) + NEAR_PLANE) : 1e9; }

// A texel of the reflection G-buffer (city.frag: outRefl), with the normal and
// roughness divided back out of the weight; a = 0 where nothing reflects.
vec4 reflSample(sampler2D t, ivec2 px) {
    vec4 g = texelFetch(t, px, 0);
    return g.a > 1e-3 ? vec4(g.xyz / g.a, g.a) : vec4(0.0);
}

/* The clear air along the sight line to rel (dist away): what it lets
 * through (T) and the light it scatters in (returned), as the sun, the moon
 * and the light all round (AIR_*) light it at the eye. Rayleigh and Mie
 * thinning with height (heights above the planet's sphere: world Y 0) as
 * hazeAmount's layers do, integrated exactly along the line; its light taken
 * as constant along it, which over the tens of kilometres the land is drawn
 * is near enough (the sky's own table does it properly, out to space). */
vec3 airLight(vec3 rel, float dist, out vec3 T) {
    float h0 = max(frame.camPos.y, 0.0), h1 = max(frame.camPos.y + rel.y + planetDrop(rel.xz), 0.0);
    float km = dist * 1e-3;
    float dR = hazeMean(h0, h1, ATMO_RAYLEIGH_H * 1000.0) * km, dM = hazeMean(h0, h1, ATMO_MIE_H * 1000.0) * km;
    vec3 tR = AIR_RAYLEIGH * dR;
    float tMs = ATMO_MIE_SCAT * dM;
    vec3 tau = tR + (ATMO_MIE_SCAT + ATMO_MIE_ABS) * dM;
    T = exp(-tau);
    vec3 f = mix((1.0 - T) / max(tau, vec3(1e-6)), 1.0 - 0.5 * tau, lessThan(tau, vec3(1e-3)));   // (1 - T) / tau
    vec3 dir = rel / max(dist, 1e-4);
    float cs = dot(dir, SUN_DIR), cm = dot(dir, MOON_DIR);
    vec3 sR = AIR_SUN * rayleighPhase(cs) + AIR_MOON * rayleighPhase(cm) + AIR_SKY;
    vec3 sM = AIR_SUN * miePhase(cs) + AIR_MOON * miePhase(cm) + AIR_SKY;
    return f * (tR * sR + tMs * sM) * daylightThrough();
}

/* Colour col of a surface at rel, dist away, as the eye sees it: through the
 * clear air, then mixed by fog (fogAmount, or a shader's own) into the haze. */
vec3 airFog(vec3 col, vec3 rel, float dist, float fog) {
    vec3 T, L = airLight(rel, dist, T);
    return mix(col * T + L, hazeColor(rel / max(dist, 1e-4)), fog);
}

vec3 applyFog(vec3 col, vec3 rel) {
    float d = length(rel);
    return airFog(col, rel, d, fogAmount(rel, d));
}

#endif
