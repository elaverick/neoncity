#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

/* ---------------------------------------------------------------------------
 * World layout. The city plan (src/plan/plan.c) is a polycentric network of towns,
 * neighbourhoods and blocks generated as a pure function of position; it is
 * finite, but streamed as an unbounded grid of square chunks (empty beyond the
 * city's edge), each holding the ground inside it and the buildings centred
 * in it. Everything inside a chunk is a
 * pure function of (WORLD_SEED, cx, cz), so an area is identical no matter
 * when, or from which direction, it is visited.
 * ------------------------------------------------------------------------- */
#define WORLD_SEED        0xC1B3A7u
#define CHUNK_SIZE        110.0f
#define LAMP_SPACING      27.0f
#define LAMP_HEIGHT       7.5f
#define SIDEWALK_HEIGHT   0.15f
#define KERB_STONE_WIDTH  0.32f    /* the kerb-stone strip along each sidewalk edge */
#define DROP_KERB_HEIGHT  0.01f    /* a drop kerb's lowered stones, just proud of the road */
#define DROP_RAMP_RUN     1.5f     /* the slope behind them, back up to the sidewalk (about 1:11) */

#include "distances.h"   /* VIEW_DISTANCE, TERRAIN_DISTANCE, NEAR_PLANE, FAR_PLANE */
#define NEAR_RING_DIST    260.0f   /* chunks this close are kept regardless of view direction */
/* Office lobbies are real geometry (src/gen/interior.c), streamed as a second
 * layer of chunks only this close; beyond REAL_GLASS_DIST (shaders/common.glsl)
 * their glass falls back to interior mapping. The gap covers a building's
 * overhang of its chunk (CITY_OVERHANG) and the time to stream a layer in. */
#define INTERIOR_DISTANCE 260.0f
/* Street litter (src/city/litter.c) is a third layer, streamed only this close.
 * Each item shrinks away in the vertex shader before its own fade distance
 * (a few metres for a cigarette butt, nearly this far for a bin bag). */
#define LITTER_DISTANCE   120.0f
/* Street furniture (src/city/props.c) is a fourth, streamed this close: bins,
 * bollards, crossing signals, post boxes, dumpsters and the condensers on the walls. */
#define PROPS_DISTANCE    220.0f
/* The vendors' kit (the modelling kit's modules, src/gen/pmodel.h, drawn instanced: src/render/kit_gpu.c)
 * is a fifth, the near vendor layer, streamed this close: its modules' coarsest level reaches this far. */
#define KIT_DISTANCE      120.0f
/* The houses' near shells (src/city/homes.c, residential roadmap HM3a): the eaves' depth, real openings,
 * steps and posts, a layer of their own streamed this close; the base layer's far shells stand in beyond. */
#define HOME_NEAR_DISTANCE 220.0f

/* GPU geometry pool: chunk meshes live in fixed-size pages of non-indexed
 * triangles so a chunk may occupy any set of free pages (no fragmentation). */
#define PAGE_VERTS        3072          /* multiple of 3: pages hold whole triangles */
#ifndef POOL_PAGES
#define POOL_PAGES        4300          /* 4300 * 3072 * 40B = 504 MB */
#endif
#define MAX_CHUNK_PAGES   128   /* SF2: 64 -> 128 (15.7 MB a layer: inside STAGING_BYTES) for the vendor layer's bodies */
#define MAX_FRAMES        2
#define STAGING_BYTES     (24u * 1024u * 1024u)
#define MAX_DRAW_CHUNKS   4096          /* 12 bits in the prepass G-buffer (PG_CHUNK in shaders/common.glsl) */

/* Per-chunk light tables (street lamps, lit shopfronts) live in their own
 * pool of fixed pages of 16-byte records, uploaded once with the mesh. */
#define LIGHT_PAGE_RECS   2048
#define LIGHT_PAGES       2560          /* 2560 * 32 KB = 80 MB */

/* Shelter map: a top-down depth render of the city around the camera
 * (renderer.c: record_shelter), holding the highest surface over each spot,
 * so rain and wetness know what is under a canopy, arcade or overhang. Depth
 * maps camera-relative height SHELTER_LO..SHELTER_HI to 0..1. */
#define SHELTER_SIZE      1024
#define SHELTER_RADIUS    80.0f         /* half-width of the square, metres */
#define SHELTER_LO        (-60.0f)
#define SHELTER_HI        500.0f

/* The rain-cloud layer's vertical extent (scud to deck top, shaders/clouds.comp). */
#define CLOUD_LOW         115.0f
#define CLOUD_HIGH        670.0f

/* Sky lights: neon signs and video screens high enough to light the cloud
 * layer. Each frame the ones within SKY_GRID * SKY_CELL / 2 of the camera are
 * gathered (chunks_sky_lights) into a grid the cloud march looks up. A
 * light's reach grows with its power (emitted radiance x area). */
#define SKY_GRID          32            /* cells per side, centred on the camera */
#define SKY_CELL          100.0f        /* metres */
#define SKY_MAX_LIGHTS    2048
#define SKY_MAX_INDEX     32768
#define SKY_GAIN          4.0f          /* scattered light per unit power at 1 m (artistic: signs bloom in the haze) */
#define SKY_RANGE_MAX     220.0f
#define SKY_KIND_SCREEN   32u           /* kind bits: 0-2 neon colour, 3-4 flicker mode, 5 video screen;
                                         * a screen's 16-23 its width, 24-31 its height (half metres: its params z, w) */

/* Air lights: every lamp, lit shopfront, neon sign and screen, for the rain
 * mist they light (clouds.comp: mistLight). Each frame the AIR_MAX_LIGHTS
 * that matter most to the camera (power / distance^2, within AIR_RANGE) are
 * gathered with the sky lights. kind >> 8 & 255 is the class; signs keep the sky
 * light kind bits below it. power: irradiance at 1 m, as the lamp loops. */
#define AIR_MAX_LIGHTS    256
#define AIR_RANGE         140.0f
#define AIR_SIGN          0u
#define AIR_LAMP_SODIUM   1u
#define AIR_LAMP_LED      2u
#define AIR_SHOP          3u            /* seed: the shop hash (its colour) */
#define AIR_LOBBY         4u
#define AIR_FLAME         5u            /* seed: the flame's timing id (flameGout in shaders/common.glsl) */
#define AIR_VENDOR        6u            /* seed: its light record's word (VENDOR_LIGHT: vendorLightColor) */

/* Ray-traced shadows (src/render/rt.c, shaders/shadow_trace.comp). Every light in a
 * chunk's table (street lamps, shopfronts, lobby spill, arcology lights) is
 * tested for visibility against acceleration structures of the city round the
 * camera, whatever the view frustum holds. Receivers fade to unshadowed from
 * SHADOW_FADE to SHADOW_FAR, deep in the haze. A chunk has a bottom-level
 * structure while within RT_RANGE: anything that could shadow a receiver
 * within SHADOW_FAR is then in one (a light reaches at most SHADOW_REACH, and
 * a building overhangs its chunk by up to 70 m, CITY_OVERHANG). The streamer
 * also keeps chunks within SHADOW_REACH of the frustum resident, so what is
 * just off screen still casts. Must match shaders/common.glsl. */
#define SHADOW_FADE       350.0f
#define SHADOW_FAR        450.0f
#define SHADOW_REACH      34.0f
#define RT_RANGE          (SHADOW_FAR + SHADOW_REACH + 70.0f + 30.0f)
#define RT_HYSTERESIS     60.0f         /* a structure is dropped this far beyond RT_RANGE */

/* Materials (vertex params.x). Must match shaders/common.glsl. */
enum {
    MAT_ROAD = 0, MAT_SIDEWALK, MAT_CURB, MAT_LOT,
    MAT_FACADE, MAT_ROOF, MAT_NEON, MAT_METAL,
    MAT_EMISSIVE, MAT_SCREEN, MAT_LEDSTRIP, MAT_DOOR,
    MAT_INTERIOR, MAT_LITTER, MAT_ARCOLOGY, MAT_INDUSTRY,
    MAT_PROP, MAT_TRIM, MAT_VENDOR, MAT_KIT,
    MAT_HOUSE   /* the houses' shells (src/core/house_surf.h) */
};

/* MAT_VENDOR: retired in SF6 (the street vendors' SV2 shells and SV3 painted rooms); the id stays so the
 * others keep theirs. */

/* The noodle bars' bodies, merged (MAT_KIT in a mesh; src/city/vendor_kit.c, src/gen/noodle_bar.c), as
 * the kit's instanced modules are drawn (shaders/kit.vert), but each vertex carries its own: params y
 * its material (PMAT_*), z its baked occlusion, w its baked wear; aux its piece (bits 0-7), its flags'
 * low byte (8-15: the vendor's wear, KIT_FLAG_HEAT, its coat), KIT_AUX_FAR (16), its flags' high byte
 * (17-24: its hood's metal); the seed the vendor's. A far shell's vertices
 * (KIT_AUX_FAR, in the base layer) carry their vendor's index in the chunk (bits 25-31, KIT_AUX_BODY_SHIFT)
 * and are dropped by city.vert while that vendor's near body is resident (ChunkGPU.bodies; SF2: bodies are
 * streamed per vendor within VENDOR_BODY_DISTANCE), and cast no ray-traced shadows; their normal's w holds
 * the vendor's hours code (SF4: src/gen/noodle_bar.h nb_hours). Every other body vertex carries the hours in
 * bits 25-31 (KIT_AUX_HOURS_SHIFT; 0 always open) and the cooking's grime in its normal's w. Must match
 * shaders/city.vert. */
#define KIT_AUX_FAR (1u << 16)
#define KIT_AUX_BODY_SHIFT 25
#define KIT_AUX_HOURS_SHIFT 25
#define VENDOR_BODIES_MAX  127        /* a chunk's vendors with bodies of their own (ChunkGPU.bodies' bits; the last
                                       * is CHUNK_HOMES_NEAR_BIT, the houses': house_surf.h) */
#define VENDOR_SEEN_FAR   400.0f      /* SF4: a vendor this near and in the frustum keeps its hours' look (no change in view) */
#define VENDOR_BODY_DISTANCE 28.0f    /* SF2: a vendor's near body is streamed within this of the camera */

/* Industrial plants' surfaces (MAT_INDUSTRY params.y; src/city/mesh_industry.c):
 * paint, open grating, steam, glazing lit from within, wire mesh. Must match
 * shaders/city/industry.glsl. */
enum { IND_PAINT = 0, IND_GRATING, IND_STEAM, IND_GLOW, IND_MESH };

/* Litter kinds (MAT_LITTER params.y; src/city/litter.c). LK_SHADOW is the contact
 * shadow under an item. Must match shaders/common.glsl. */
enum {
    LK_SHADOW = 0, LK_NEWS, LK_FLYER, LK_SCRAP, LK_CARDBOARD, LK_WAD, LK_CAN,
    LK_BOTTLE, LK_BUTT, LK_CUP, LK_BOX, LK_BAG, LK_BINBAG, LK_COUNT
};

/* Authored PBR materials (PBR_<NAME>, one per assets/materials/<name>.json):
 * shared with the shaders. Surfaces opt in per material in the shader; the
 * rest stay procedural. */
#include "pbr.h"
#include "house_surf.h"
/* The glazed tile sets' materials (assets/materials/house_tile_*.json) take ids in HWT_* order: houseTile
 * (shaders/city/house.glsl) indexes them from the first. */
_Static_assert(PBR_HOUSE_TILE_AZULEJO_B == PBR_HOUSE_TILE_AZULEJO_A + HWT_AZULEJO_B &&
               PBR_HOUSE_TILE_PERANAKAN_A == PBR_HOUSE_TILE_AZULEJO_A + HWT_PERANAKAN_A &&
               PBR_HOUSE_TILE_PERANAKAN_B == PBR_HOUSE_TILE_AZULEJO_A + HWT_PERANAKAN_B &&
               PBR_HOUSE_TILE_ZELLIGE_A == PBR_HOUSE_TILE_AZULEJO_A + HWT_ZELLIGE_A &&
               PBR_HOUSE_TILE_ZELLIGE_B == PBR_HOUSE_TILE_AZULEJO_A + HWT_ZELLIGE_B && HWT_AZULEJO_A == 0,
               "the tile sets' materials must run in HWT_* order");
/* HM5n2b1: the garage doors' (assets/materials/house_garage_*.json) in HGD_* order: houseGarageDoor indexes them */
_Static_assert(PBR_HOUSE_GARAGE_RIBBED == PBR_HOUSE_GARAGE_PANEL + HGD_RIBBED && PBR_HOUSE_GARAGE_TIMBER == PBR_HOUSE_GARAGE_PANEL + HGD_TIMBER &&
               HGD_PANEL == 0, "the garage doors' materials must run in HGD_* order");

typedef struct Vertex {
    float    pos[3];     /* chunk-local position, metres */
    int8_t   nrm[4];     /* snorm normal */
    float    uv[2];      /* material-specific (facade: metres along wall / height) */
    uint32_t seed;       /* building / sign seed for shader-side variation */
    uint8_t  params[4];  /* x = material, y,z,w = material parameters */
    uint32_t aux;        /* facades: face identity, neighbour widths, corners (see emit_facade) */
    float    base;       /* the ground its heights count from, world Y (m): its building's or lamp's
                          * base, else the ground under it (city_ground_y; mesh_push) */
} Vertex;

/* Per-chunk data visible to shaders (std430). */
typedef struct ChunkGPU {
    float   origin[4];   /* chunk origin relative to the camera */
    int32_t info[4];     /* cx, cz, first light record (-1 if none), graffiti at its corners (city_graffiti_corners; 0 but in the view's draws) */
    uint32_t bodies[4];  /* SF2: a base layer's vendors whose near bodies are resident (bit i: its vendor i): city.vert drops their far shells */
} ChunkGPU;

/* std430, mirrored in shaders/clouds.comp. pos is chunk-local in a Mesh and
 * camera-relative on the GPU; seed and kind let the shader reproduce the
 * sign's flicker and a screen's current advert colours. */
typedef struct SkyLight {
    float    pos[3];
    float    power;       /* emitted radiance x area */
    float    nx, nz;      /* the way the sign faces */
    uint32_t seed;
    uint32_t kind;
} SkyLight;

typedef struct SkyGrid {
    float    origin[2];   /* camera-relative corner of cell (0, 0) */
    float    cell;
    uint32_t count;
    uint32_t cells[SKY_GRID * SKY_GRID];   /* first index << 8 | count */
    uint32_t index[SKY_MAX_INDEX];
    SkyLight lights[SKY_MAX_LIGHTS];
    uint32_t airCount, airPad[3];
    SkyLight air[AIR_MAX_LIGHTS];         /* camera-relative */
} SkyGrid;

/* Flares' fire (src/city/mesh_industry.c), a volume ray-marched by its own pass
 * (shaders/flame.frag). Each frame the FLAME_MAX flames nearest the camera,
 * within FLAME_RANGE, are gathered camera-relative (chunks_flames). std430:
 * must match shaders/flame.glsl. The same flames light the chunks' light
 * tables, the rain mist and the cloud base, with the same timing. */
#define FLAME_MAX         64
#define FLAME_RANGE       1500.0f
typedef struct Flame {
    float    pos[3];   /* the nozzle (chunk-local in a Mesh, camera-relative on the GPU) */
    float    reach;    /* how high a gout climbs (m) */
    float    radius;   /* the column's widest (m) */
    uint32_t id;       /* its timing: 0..63 */
    float    pad[2];
} Flame;
typedef struct FlameSet { uint32_t count, pad[3]; Flame flames[FLAME_MAX]; } FlameSet;

/* Stacks' smoke and steam (src/city/mesh_industry.c) and the steam off manhole
 * covers (build_vents in src/city/streets.c), volumes ray-marched by the flame
 * pass before the fire (shaders/smoke.frag). Each frame the PLUME_STACKS
 * stacks' plumes nearest the camera within PLUME_RANGE, the PLUME_VENTS
 * covers' within VENT_RANGE and the PLUME_STALLS noodle bars' (NB7:
 * src/city/mesh_vendor.c vendor_plumes) within STALL_RANGE are gathered
 * camera-relative, farthest first so they blend back to front
 * (chunks_plumes). std430: must match shaders/smoke.glsl. */
#define PLUME_STACKS      48
#define PLUME_VENTS       32
#define PLUME_STALLS      24   /* the noodle bars' steam and smoke (NB7), within STALL_RANGE */
#define PLUME_MAX         (PLUME_STACKS + PLUME_VENTS + PLUME_STALLS)
#define PLUME_RANGE       1500.0f
#define VENT_RANGE        250.0f
#define STALL_RANGE       160.0f
#define PLUME_KNOTS       8    /* src/gen/noodle_bar.h NB_KNOTS_MAX */
#define STEAM_PUFFS       64   /* puffs a stall's plume (shaders/steam.vert: must match) */
/* PLUME_STALL: steam off a stall's pot or out of its duct; PLUME_WOK: a wok's smoke, in bursts. Both follow
 * their knots (a path under the bar's extractor and hood, then up free past the last) and carry the bar's light. */
enum { PLUME_SMOKE = 0, PLUME_STEAM = 1, PLUME_VENT = 2, PLUME_STALL = 3, PLUME_WOK = 4 };
typedef struct Plume {
    float    pos[3];   /* the stack's mouth (chunk-local in a Mesh, camera-relative on the GPU) */
    float    radius;   /* the mouth's (m) */
    float    rise;     /* how high it climbs before it has thinned away (m); a stall's: past its last knot */
    uint32_t seed;
    uint32_t kind;     /* PLUME_* */
    float    strength; /* a stall's: how thick, 0..1 */
    float    dir[2];   /* a stall's: the way its knots run out (world xz, unit) */
    uint32_t nknot;    /* a stall's: how many knots (0 for the rest; 1: a free wisp) */
    uint32_t hours;    /* a stall's: its vendor's hours code (SF4: src/gen/noodle_bar.h nb_hours; no steam while shut) */
    float    knot[PLUME_KNOTS][4];   /* a stall's path: out along dir, up, from the mouth; the ceiling over it (0: none) */
    float    light[3][4];            /* a stall's light (linear rgb): over the mouth, under the hood, past the fascia */
} Plume;
typedef struct PlumeSet { uint32_t count, pad[3]; Plume plumes[PLUME_MAX]; } PlumeSet;

/* Distance beyond which a sky light adds too little to see. */
static inline float sky_light_range(float power) {
    float r = sqrtf(power * SKY_GAIN / 0.04f);
    return r < SKY_RANGE_MAX ? r : SKY_RANGE_MAX;
}

#define ARRAY_LEN(a) (sizeof(a) / sizeof((a)[0]))

static inline void fatal(const char *msg) {
    fprintf(stderr, "FATAL: %s\n", msg);
    fflush(stderr);
    exit(1);
}
