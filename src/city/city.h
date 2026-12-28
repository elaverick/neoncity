#pragma once
#include "common.h"
#include "plan.h"
#include "gates.h"
#include "change_floor.h"

/* Deterministic city generation.
 *
 * The plan (src/plan/plan.c) lays out towns, neighbourhoods, roads and zoned
 * blocks over the whole world. This file fills blocks with buildings that
 * conform to them (oriented to their streets or the neighbourhood grain) and
 * turns everything that touches a chunk into a mesh.
 *
 * Every function here is a pure function of the chunk coordinates (and the
 * compile-time WORLD_SEED). Nothing depends on visit order, timing, thread or
 * any mutable state, so a chunk is rebuilt bit-identically whenever it is
 * streamed back in. Chunks are only streaming tiles: a building belongs to
 * the chunk containing its centre and may overhang its neighbours by up to
 * CITY_OVERHANG metres. */

#define MAX_BUILDINGS   128
#define MAX_LAMPS       96
#define MAX_CURBS       48
#define MAX_GROUND       8
#define MAX_CURB_PV     PLAN_MAX_PV
#define MAX_DROPS       160
#define MAX_BLOCK_DROPS 24
#define MAX_DROP_PV     16
#define MAX_COLL        4096
#define MAX_COLL_VERTS  20480
#define MAX_FLOORS      256
#define MAX_CHANNELS    24
#define MAX_DECKS       24
#define MAX_BARRIERS    256
#define MAX_ROAD_DECKS  32
#define MAX_LOBBY_DOORS 24
#define MAX_LOBBY_LIFTS 64
#define MAX_HOUSE_GATES 384   /* HM7b1c: the gates and doors that open, of the houses (and lanes) in a chunk */
#define CITY_OVERHANG   70.0f

typedef struct Rect { float x0, z0, x1, z1; } Rect;

/* A wall the walker can't pass: a line a b (world x, z) `half` thick. A low
 * one (BARRIER_LOW, a channel's wall) stops feet down in the channel, more
 * than a metre under the city's ground; a deck's (BARRIER_DECK, a road
 * bridge's parapet) feet up on the deck, its surface at y; any other (a
 * parapet) feet up at the street. */
enum { BARRIER_STREET = 0, BARRIER_LOW = 1, BARRIER_DECK = 2 };
typedef struct Barrier { double a[2], b[2]; float half, y; uint8_t low; } Barrier;
/* A piece of a road bridge's deck (src/city/road_bridges.c): its centre line
 * a b (world x, z), its surface from ya to yb (world Y), `half` across to its
 * parapets. */
typedef struct RoadDeckSpan { double a[2], b[2]; float half, ya, yb; } RoadDeckSpan;

enum { BK_BLOCK = 0, BK_TOWER = 1, BK_MEGA = 2 };
enum { SIDE_W = 1, SIDE_E = 2, SIDE_S = 4, SIDE_N = 8 };

/* A building's plot: an axis-aligned site rectangle in its own frame, placed
 * in the world by a rotation (c, s) about its origin: world = o + (c*x - s*z,
 * s*x + c*z). src/gen/building.c generates the building itself inside it. */
typedef struct Building {
    Rect     foot;      /* site rectangle in the local frame */
    double   ox, oz;    /* world position of the local origin (the footprint centre) */
    float    c, s;      /* local +x axis in world space */
    float    height;
    uint32_t seed;
    int      kind;
    int      frontage;  /* SIDE_* bits for faces that look onto a street */
    int      shop;      /* 0..7: share of lit ground-floor shops, in eighths */
    int      zone;
    float    density;   /* plan density of its block */
    float    base;      /* where its frame stands, world Y (building_base) */
} Building;

typedef struct Lamp {
    double x, z;        /* pole, world */
    float  dx, dz;      /* arm direction (towards the carriageway) */
    int    type;        /* 0 sodium, 1 cold LED */
} Lamp;

typedef struct CurbPoly { int n; double v[MAX_CURB_PV][2]; } CurbPoly;

/* A drop kerb: where a crosswalk meets a sidewalk, the kerb is cut down to
 * DROP_KERB_HEIGHT for the width of the crossing, and the paving behind it
 * slopes back up to the sidewalk over DROP_RAMP_RUN, between kerb-stone
 * sides. Its frame: o on the kerb line, t along it, n inward; d = (p - o).n
 * is the distance in from the kerb. The outline is convex (world), its edges
 * labelled DE_*. Tactile paving covers the foot of the slope in whole slabs
 * (DROP_TILE), in rows of slabs from u = tu[r][0] to tu[r][1] along t,
 * measured from tc, the row r being d = KERB_STONE_WIDTH + r * DROP_TILE
 * to the next. */
enum { DE_KERB = 0, DE_BACK, DE_SIDE, DE_OPEN };   /* lowered kerb, top of the slope, kerb-stone side, open to the next drop */
#define DROP_TILE       0.4
#define DROP_ROWS       2
typedef struct DropKerb {
    int     edge;                 /* the block's curb edge it is cut into */
    double  ox, oz, tx, tz, nx, nz;
    int     n;
    double  v[MAX_DROP_PV][2];
    uint8_t lab[MAX_DROP_PV];     /* edge v[i] -> v[i + 1] */
    double  tc, tu[DROP_ROWS][2];
    int     nopen;                /* the corners it shares: keeps p.x * open[i][0] + p.z * open[i][1] <= open[i][2] */
    double  open[4][3];
    uint8_t vehicle;              /* HM7a: a drive's crossover (city_block_crossovers): no tactile paving */
} DropKerb;

/* Solid ground-level outline (world coordinates in BlockLayout.collv), with an optional courtyard. */
/* hours (SF4): -1 always solid; else a street vendor's hours code, solid only while it is open (nb_open_now) */
typedef struct CollPoly { int first, n, holeFirst, holeN, hours; } CollPoly;
/* A floor walked on at a building at street level, a lobby or an arcology's
 * concourse, or a tread of the steps up to it: its outline (in collv, as
 * CollPoly), at world height y. A floor lies at the building's base, above the
 * street's ground by as much as the plot falls. */
typedef struct FloorPoly { CollPoly at; float y; } FloorPoly;

/* An automatic door at a lobby's entrance or its vestibule's inner screen
 * (IAutoDoor, src/gen/interior_doors.c) in world terms, for src/app/doors.c to
 * open, turn and collide with: c the middle of its opening (a revolving
 * door's drum's centre), a along the opening and n across it into the
 * building (world x, z), y its floor (world Y). What stands still of it is
 * in coll; what moves, src/app/doors.c pushes the walker out of. */
typedef struct LobbyDoor {
    uint32_t key;
    uint8_t  type, leaves, outer;   /* IE_SLIDE or IE_REVOLVE; leaves or wings; in the facade (1) or a vestibule's screen */
    double   c[2];
    float    a[2], n[2];
    float    width, height, y, radius;
} LobbyDoor;

/* EI5a: the lifts of a lobby that a tower's floors open on, in world terms, for src/app/lifts.c: the tower (its building's place, its
 * section) and which of its banks they are (building.h: bsec_banks), one entry a bank, opening on the floors [lo, hi) and
 * on floor `to`, where the lifts are changed (EI9c2), if that isn't below 0; the middle of each one's doors on the hall's wall, their leaves' key; the way into the shafts, and the way along the wall the call plates are; y the lobby's floor. */
typedef struct LobbyLift {
    double   ox, oz;
    int      section, bank, lo, hi, to, n;
    double   c[2][2];
    uint32_t key[2];
    float    in[2], along[2], y;
} LobbyLift;

/* HM7b1c: a gate or door the walker opens by hand (E): a house's front gate, its rear door to a lane, its passage gate, or
 * the gated entry across a lane's mouth (city_home_gates, city_lane_gate_recs; src/app/house_gates.c opens, turns and
 * collides with them; the drawing turns their kit leaves alike, KitLeaf). key: the same in the layout and the mesh. A leaf,
 * shut, runs from its hinge h along a for len metres; open, it is turned by angle (signed, src/core/gates.h gate_turn) or
 * moved by slide. y its foot (world Y), height its top above that. */
enum { HGW_FRONT = 0, HGW_REAR, HGW_PASSAGE, HGW_LANE, HGW_COUNT };
typedef struct GateLeaf {
    double h[2];
    float  a[2];
    float  len, angle;
    float  slide[2];
} GateLeaf;
typedef struct HouseGate {
    uint32_t key;
    uint8_t  kind, nleaf, region, style;   /* HGW_*; its leaves; its row's region and style (city_test) */
    float    y, height;
    GateLeaf leaf[GATE_MAX_LEAVES];
} HouseGate;

/* Everything the player collides with in one chunk (world coordinates). */
typedef struct BlockLayout {
    int      cx, cz;
    float    density;               /* plan density at the chunk centre */
    int      nbuild;
    Building build[MAX_BUILDINGS];  /* buildings whose centre is in this chunk */
    int      nlamps;
    Lamp     lamp[MAX_LAMPS];       /* lamp poles standing in this chunk */
    int      ncurbs;
    CurbPoly curb[MAX_CURBS];       /* raised kerb outlines touching this chunk */
    int      bounded, nground;      /* the city ends near here (PlanArea.bounded): its ground is */
    CurbPoly ground[MAX_GROUND];    /* these outlines, and beyond them the land's (terrain_surface) */
    int      ndrops;
    DropKerb drop[MAX_DROPS];       /* drop kerbs cut into them, touching this chunk */
    int      ncoll, ncollv;         /* what stands at street level: walls, piers, cores, columns */
    int      vcoll0;                /* coll[vcoll0..ncoll): the street vendors' (the last; city_test leaves them out) */
    CollPoly coll[MAX_COLL];
    int      nfloor;                /* floors inside them, of the buildings in this chunk */
    FloorPoly floor[MAX_FLOORS];
    int      nchan, ndeck, nbarrier;
    CurbPoly chan[MAX_CHANNELS];    /* the rivers' channels touching this chunk (PlanChannel): their floors, */
    uint8_t  chanbuilt[MAX_CHANNELS]; /* (each across a built town, or out in the belt: there, only over the city's ground) */
    CurbPoly deck[MAX_DECKS];       /* the bridges' decks over them, */
    Barrier  barrier[MAX_BARRIERS]; /* and their walls and parapets; and the roads' bridges' parapets */
    int      nrdeck;
    RoadDeckSpan rdeck[MAX_ROAD_DECKS]; /* the roads' bridges' decks touching this chunk */
    int      ndoor;
    LobbyDoor door[MAX_LOBBY_DOORS]; /* the automatic doors of the lobbies of the buildings in this chunk */
    int      nlift;
    LobbyLift lift[MAX_LOBBY_LIFTS]; /* EI5a: the lifts in those lobbies that go up to floors */
    int      ngate;
    HouseGate gate[MAX_HOUSE_GATES]; /* HM7b1c: the gates that open, of the houses whose rows the chunk owns and the lanes' */
    double   collv[MAX_COLL_VERTS][2];
} BlockLayout;

/* A piece of the city's grass the blades grow on (src/city/grass_city.c; GR6
 * of the grass, src/grass/grass_rules.h): a triangle of a park's, a field's
 * or the edge verge's ground, as the chunk's mesh draws it, less what stands
 * on it, within one grass patch (world x, z over GRASS_PATCH_M, rounded
 * down). Its corners: x and z metres from the patch's corner, y world Y. */
typedef struct CityGrassTri {
    int32_t px, pz;
    float   v[3][3];
    float   maintained;   /* 1 mown (lawn) .. 0 neglected (rough) */
} CityGrassTri;
/* A green lot's vertices (MAT_LOT, params y 1) carry in params w whether
 * blades grow there and how well it is kept: 0 none (a roof garden), else
 * 1 + 254 x maintained. shaders/city/ground.glsl reads it too, for the field
 * the blades leave at range (grass/field.glsl). */
#define CITY_GRASS_NONE 0
static inline uint8_t city_grass_param(float maintained) {
    float m = maintained < 0.0f ? 0.0f : maintained > 1.0f ? 1.0f : maintained;
    return (uint8_t)(1.0f + 254.0f * m + 0.5f);
}
static inline float city_grass_maintained(uint8_t w) { return w ? (float)(w - 1) / 254.0f : 0.0f; }

/* A module of the vendors' modelling kit (src/gen/pmodel.h, PMK_*) set down in a chunk, drawn instanced
 * (src/render/kit_gpu.c): a row-major 3x4 transform from the module's frame to chunk-local (x' = M x + t,
 * the translation in [3], [7], [11]; rotation and uniform scale only), its module, its piece's variation
 * (the vendor's per-part tint), its flags (the vendor's wear 0..15 in bits 0-3, KIT_FLAG_HEAT: it stands at
 * the range, so it gathers grease and soot; the vendor's paint, a coat of NB_COATS, in bits 5-7; its hood's
 * metal, NB_HOOD_*, in bits 8-9: src/gen/noodle_bar.h nb_finish; KIT_FLAG_BARE_WOOD: an A-frame left bare
 * timber, set on the A-frame alone; its glow (NB6) in bits 11-15: what glows shows it (kit.glsl): a lit tube's
 * white (NB_WHITE_*: the vendor's) in 11-13, or a neon icon's colour (neonColor) in 11-13 and its flicker in
 * 14-15; shaders/city/kit.glsl), the ground its heights count from (world Y) and a seed (a neon icon's: its
 * light's, nb_icon_seed, so the tubes and the light they throw flicker together). */
#define KIT_FLAG_WEAR 15u
#define KIT_FLAG_HEAT 16u
#define KIT_FLAG_COAT_SHIFT 5
#define KIT_FLAG_HOOD_SHIFT 8
#define KIT_FLAG_BARE_WOOD 1024u   /* NB_FINISH_BARE_WOOD */
#define KIT_FLAG_GLOW_SHIFT 11      /* NB6: 3 bits of colour or white, then 2 of flicker */
/* SF2: a vendor of the base layer's with a near body of its own: its middle (chunk-local, its floor's height)
 * and the radius it reaches (the streamer wants its body within VENDOR_BODY_DISTANCE of the camera). */
typedef struct VendorBodySpot { float x, y, z, r; uint32_t hours; } VendorBodySpot;   /* hours: its code (SF4: what is in view) */
/* grime: nb_grime's * 127 (NB7); hours, show (SF4): the vendor's hours code and when the instance is seen
 * (src/gen/noodle_bar.h nb_hours, NB_SHOW_*: the streamer draws it, and casts its shadow, only then) */
/* A light before it is tabled (src/city/light_tiles.c): chunk-local, how far it reaches, its record's word. */
typedef struct CityLight { float x, y, z, range; uint32_t w; } CityLight;

typedef struct KitInst { float xf[12]; uint16_t module, flags; uint8_t part; int8_t grime; uint8_t hours, show; float base; uint32_t seed; } KitInst;
/* HM7b1c: a gate's leaf among a kit list (first, n): its instances turned about its hinge h (chunk-local x, z) by angle * e,
 * or moved by slide * e, e how far its gate (key) stands open this frame (chunks_set_gates) */
typedef struct KitLeaf { uint32_t key, first, n; float h[2], angle, slide[2]; } KitLeaf;

typedef struct Mesh {
    Vertex  *v;
    uint32_t count, cap;
    float    mn[3], mx[3];
    uint32_t *lights;    /* light tile records (4 words each), see city_build_mesh */
    uint32_t  nlights;
    SkyLight *sky;       /* signs high enough to light the clouds (chunk-local) */
    uint32_t  nsky, capsky;
    SkyLight *air;       /* lamps, shopfronts and signs in this chunk, for the rain mist (chunk-local) */
    uint32_t  nair, capair;
    Flame    *flame;     /* flares' fire in this chunk (chunk-local) */
    uint32_t  nflame, capflame;
    Plume    *plume;     /* stacks' smoke and steam in this chunk (chunk-local) */
    uint32_t  nplume, capplume;
    CityGrassTri *grass; /* the grass the blades grow on, by patch (pz, then px; city_build_mesh) */
    uint32_t  ngrass;
    KitInst  *kit;       /* the vendors' kit modules set down in the chunk (city_build_vendor_kit) */
    uint32_t  nkit, capkit;
    KitLeaf  *leaf;      /* HM7b1c: the gates' leaves among them */
    uint32_t  nleaf, capleaf;
    VendorBodySpot *vbody; /* SF2: the base layer's vendors with near bodies, in order (their far shells' index) */
    uint32_t  nvbody, capvbody;
    uint32_t  nhome;     /* HM3a: the houses whose far shells the base layer holds (the streamer wants their near layer) */
    uint8_t   homeParts; /* (snag 2026-12-14) a homes layer's part 0: how many parts its chunk's near shells take (city_build_homes_part) */
    /* HM6a: a base layer's lights before tabling (build_lights: the streamer tables them again with its houses' near
     * lights, city_table_lights), and how high its fire reaches (record 5); a homes layer's: its houses' lamps */
    CityLight *lsrc;
    uint32_t  nlsrc, caplsrc;
    float     ltop;
    int       xf;        /* emission transform: local frame -> chunk-local */
    float     xc, xs, xx, xz;
    float     xy;        /* ...raised this far: a building's or a lamp's base on the ground (city_ground_y),
                          * which its vertices' heights count from (Vertex.base) */
    int       drape;     /* each vertex is raised by the ground under it: the streets' surfaces
                          * (outside a frame, a vertex's base is the ground under it anyway) */
    int       footing;   /* in a building's frame, walls standing at street level reach down to the
                          * ground under them, which may lie below the building's base (mesh_push) */
    int       grounded;  /* outside a frame: every vertex counts from `ground` (one piece of litter's,
                          * one plant's), not from the ground looked up under it */
    float     ground;
    double    ox, oz;    /* the chunk's origin in the world, for the ground under a vertex */
    float     cell;      /* the drape's cuts (city_drape_cell) and how far a footing reaches */
    float     sink;      /* into the ground (city_footing_sink), for the chunk's ground */
} Mesh;

float    city_height_cap(int cx, int cz);       /* conservative upper bound of anything in the chunk, above its ground */
/* Conservative bounds on the ground under anything of the chunk (overhangs too), world Y (m). */
void     city_ground_range(int cx, int cz, float *lo, float *hi);
void     city_layout(int cx, int cz, BlockLayout *out);
void     city_build_mesh(int cx, int cz, Mesh *m);
/* The near-only layer: real office lobbies of the buildings centred in the chunk. */
void     city_build_interiors(int cx, int cz, Mesh *m);
/* The plants in those lobbies' planters (src/gen/plant.c), a layer of their own:
 * a leaf is a single surface, drawn without back-face culling. */
void     city_build_plants(int cx, int cz, Mesh *m);
/* The litter layer (src/city/litter.c): rubbish lying in the streets, alleys and
 * doorways of the chunk. It has no light table of its own; the shader uses the chunk's. */
void     city_build_litter(int cx, int cz, Mesh *m);
/* How squalid the streets are at (x, z) in a block of `zone` (-1: on a road), 0..1:
 * how much rubbish lies about (src/city/litter.c) and how much fine debris the ground shader draws. */
float    city_squalor(int zone, double x, double z);
/* How much graffiti the walls at (x, z) carry, 0 (the wealthiest districts: almost none) .. 1 (the
 * poorest, and the city's squalid border): plan_affluence, as city_squalor reads it, but without the
 * zone (src/city/litter.c). The renderer packs it at each chunk's corners (city_graffiti_corners). */
float    city_graffiti(double x, double z);
/* city_graffiti at chunk (cx, cz)'s four corners, a byte each: x0z0 | x1z0 << 8 | x0z1 << 16 | x1z1 << 24
 * (ChunkGPU.info[3]: graffitiLevel in shaders/city/surface.glsl interpolates them across the chunk). */
uint32_t city_graffiti_corners(int cx, int cz);
/* The street furniture layer (src/city/props.c): bins, bollards, post boxes and
 * crossing signals along the sidewalks, dumpsters in the back alleys, condensers
 * on the walls. Like the litter it is lit by the chunk's light table. */
void     city_build_props(int cx, int cz, Mesh *m);
/* The near vendor layer (src/city/vendor_kit.c; the noodle bar slice's NB2, NB4), within KIT_DISTANCE:
 * the canopy noodle bars' bodies (merged MAT_KIT triangles) and the kit's modules they and the cooking
 * line set down (Mesh.kit). Its bounds are the triangles' and the modules' places, grown by KIT_PAD.
 * Which vendors get them: city_set_kit (KIT_SLICE, the default: every bar, its body and its cooking line (NB5);
 * KIT_ALL: every vendor a line; KIT_OFF: no layer). */
void     city_build_vendor_kit(int cx, int cz, Mesh *m);
/* SF2: one vendor's near body and its kit (the base layer's vendor `body` of chunk (cx, cz): Mesh.vbody's order),
 * which the streamer wants within VENDOR_BODY_DISTANCE of the camera. */
void     city_build_vendor_body(int cx, int cz, int body, Mesh *m);
enum { KIT_OFF = 0, KIT_SLICE, KIT_ALL };   /* none; the bars (named for the slice); every vendor (the cost spike) */
void     city_set_kit(int mode);
int      city_kit_mode(void);
/* SF2: the detail the city builds the vendors' bodies at (PM_LOD0 or PM_LOD1, the default: with every site a body
 * a dense apron's chunk held 740k triangles at LOD0); the slice's own bar is always LOD0 (NeonCity --kit-lod). */
void     city_set_kit_lod(int lod);
int      city_kit_lod(void);
/* NB8's gate (NeonCity --bars all, city_test --slice ... all): every site a canopy noodle bar fits becomes one,
 * so the worst views (a row of six, a lane of bars) exist to be measured. Off by default; before any chunk. */
void     city_force_bars(int on);
int      city_forced_bars(void);
#define KIT_PAD 1.5f   /* m: the largest module's reach from its origin, and some */
/* A piece of street furniture. (x, z) is where it stands: its footprint's
 * centre, a crossing's signal pole, a condenser's back on its wall; y the
 * world Y of its foot (a condenser's underside), ground what its heights
 * count from (Vertex.base); (fx, fz) the way its front faces. */
enum { PROP_BOLLARD = 0, PROP_BIN, PROP_MAILBOX, PROP_DUMPSTER, PROP_CROSSING, PROP_AIRCON, PROP_KINDS };
/* a condenser hung on brackets; a crossing's button facing back along the kerb, its signal on a lamp post */
enum { PF_BRACKETS = 1, PF_BUTTON_BACK = 2, PF_ON_LAMP = 4 };
typedef struct Prop {
    uint8_t  kind, model, livery, flags;   /* PROP_*, its model (PM_* in models.h) and which of its liveries, PF_* */
    double   x, z;
    float    y, ground, fx, fz;
    uint32_t seed;
} Prop;
#define MAX_PROPS 512   /* in one chunk */
/* Everything standing in chunk (cx, cz), as its mesh and collision place it. */
int      city_chunk_props(int cx, int cz, Prop *out, int max);
/* The outline a piece's collision keeps the walker out of (world), or 0 for one out of reach (a condenser). */
int      prop_outline(const Prop *p, double (*v)[2]);
void     mesh_free(Mesh *m);
/* HM6a: a chunk's light table (4 words a record, *nrec of them; free it) for its lights src[0..n) and those of the
 * houses' near layers round it (more[0..nmore), chunk-local to this chunk), over the chunk's bounds mn..mx: a
 * base layer's table again once its houses' lamps are there (src/render/chunks.c). top: how high a fire's light
 * reaches (record 5). */
uint32_t *city_table_lights(const CityLight *src, int n, const CityLight *more, int nmore, const float mn[3], const float mx[3],
                            float top, uint32_t *nrec);
/* Whether a triangle with this vertex casts ray-traced shadows (src/render/rt.c).
 * Glass, veils of light, puddles and contact shadows don't; nor does flat or
 * wind-stirred litter, whose shape the vertex shader changes. */
int      city_casts_shadow(const Vertex *v);
/* HM6a: whether a casting vertex is a house's far shell (its roofs and stacks): src/render/chunks.c keeps those in a
 * structure of their own, out of the TLAS while the chunk's near shells are drawn. */
int      city_home_far(const Vertex *v);

/* Buildings filling one plan block (all of them, wherever their centres are). */
int      city_block_buildings(const Block *bk, Building *out, int max);

/* Explorable interiors (EI0, ~/.claude/plans/explorable-interiors.md; src/city/towers.c): an office tower's section
 * whose upper floors are open plan behind full-height glass, the floors the interior impostors are drawn on. In its
 * building's frame (x along c, s from (ox, oz); y up from the street, as the generators build). Floor k's slab lies at
 * G0 + groundH + k * floorH over the frame's base, as the facade shader counts floors (facadeFloorH, facadeGroundH). */
#define CITY_TOWER_PV 40   /* = BG_MAX_PV */
#define CITY_TOWER_BANKS 8
typedef struct CityTower {
    uint32_t seed;            /* the building's: with the section, which floors show impostors (impostorModule) */
    int      archetype, section, plant;   /* ARCH_*, its section in the graph, the section's plant code (no impostor on a plant floor) */
    int      core, upper;     /* where its core stands (BSection.core), and does from floor `change` on: */
    int      change;          /* EI9c2: the lower of the two floors its lifts are changed on, over a floor of plant; 0: they aren't */
    int      nbank;           /* EI9b1: its lifts' banks: floors from bankLo[k] up to the next one's have their hall at hall[k] (OFFICE_HALL_CODE); 0: */
    int16_t  bankLo[CITY_TOWER_BANKS];   /* none are planned (no lobby under it, or not its lifts that come down to it) */
    uint8_t  hall[CITY_TOWER_BANKS];
    int      win, palette, fine;   /* its facades' windows (building.h WIN_*), cladding and bays, as the shader has them (EI4b) */
    double   ox, oz;          /* the frame */
    float    c, s, base;      /* (base: world Y of the frame's 0) */
    float    floorH, groundH; /* groundH doubled for a double-height ground floor, as the shader's */
    float    y0, y1;          /* the section's bottom and top in the frame */
    int      floor0, floor1;  /* its whole floors, [floor0, floor1) */
    int      n;               /* its outer outline (the frame's, the generator's winding) and the plate's depth behind each face */
    float    x[CITY_TOWER_PV], z[CITY_TOWER_PV], plate[CITY_TOWER_PV];
    int      nhole;           /* a courtyard's outline: 0 for none */
    float    hx[CITY_TOWER_PV], hz[CITY_TOWER_PV];
    ChangeSite site;          /* what the floor they are changed on is planned from (src/office/change_floor.h), */
    float    bay;             /* with the width of its facades' bays */
} CityTower;
/* The towers whose buildings' centres lie within r of (x, z), up to max (more are counted, not written). */
int      city_towers(double x, double z, double r, CityTower *out, int max);
/* EI9d: those of chunk (cx, cz)'s own buildings with a floor where their lifts are changed. */
int      city_change_towers(int cx, int cz, CityTower *out, int max);
/* The tower whose outline holds (x, z) and whose floors hold floor (else one holding (x, z)); 0 for none. */
int      city_tower_at(double x, double z, int floor, CityTower *out);
/* World Y of floor k's slab; whether floor k shows impostors with this share of eligible floors (the shader's own
 * test, impostorModule, short of whether a module suits the plate: interior_plate_mask): no plant floor does, nor where its lifts are changed. */
float    city_tower_floor_y(const CityTower *t, int k);
int      city_tower_impostor_floor(const CityTower *t, int k, float share);
int      city_tower_hall(const CityTower *t, int k);   /* where floor k's lifts open, and its core stands (office_plate's hall and core) */
int      city_tower_core(const CityTower *t, int k);
int      city_tower_changes_at(const CityTower *t, int k);   /* is it one of the two its lifts are changed on? */
/* Views of floor k (--cam X Z YAW PITCH HEIGHT, HEIGHT the eye's, in fly mode) at its convex corner number corner
 * (city_tower_view 0 for none such). out 0: from inside, 3 m in from both glass faces looking out along the
 * corner's bisector (the worst view out). out > 0: from outside, out metres off the corner looking back at it, or
 * off the middle of face number face (face >= 0: then corner is ignored). */
int      city_tower_corners(const CityTower *t);
int      city_tower_view(const CityTower *t, int k, int corner, int face, float out, double cam[5]);

/* A tower that can be visited (EI2; docs/explorable-interiors-target.md, "The lobby's core"): it has a lobby whose core is
 * its own, and its lifts stop there and at its impostor floors. Everything here comes from the plan, the same each time. */
#define CITY_VISIT_FLOORS 160
enum { CV_OK = 0,
       CV_NO_LOBBY,           /* shops, or nothing you can enter, on the ground */
       CV_NO_CORE,            /* its floors have no tiles, so no core (tile_rules.h: OT_R_*) */
       CV_NO_LIFT,            /* a podium or a setback no lift could be brought to */
       CV_LOBBY_CORE,         /* the lobby could not be laid out round the tower's core */
       CV_NO_ROOM,            /* it could, but with no room for this section's lifts */
       CV_NO_FLOOR,           /* none of its floors shows an impostor */
       CV_COUNT };
extern const char *const CITY_VISIT_NAMES[CV_COUNT];
typedef struct CityVisit {
    int       why;            /* CV_*; what follows t only if it is CV_OK */
    CityTower t;              /* what its floors are generated from: the seed, the section, its outline and its core */
    uint64_t  id;             /* the tower's own, wherever and whenever it is met: its seed, section and place */
    int       lobby;          /* the ground section */
    float     lobbyY;         /* its floor, in the frame */
    float     inX, inZ;       /* where you come in: the open floor inside its doors (the frame) */
    int       nbank;          /* the lifts to its floors, by bank (EI9b1): those the lobby has, then those that start where they are changed */
    struct CityBank {
        int   bank, lo, hi;   /* which of the section's (building.h: bsec_banks); its floors, [lo, hi): none if it only goes to the change */
        int   from, to;       /* BL_LOBBY or the change; the change if it goes on there, else BL_NOWHERE */
        int   lifts;          /* the middles of their doors on the floors' halls, and the way out of them (the frame) */
        float lx[2], lz[2], nx, nz;
    } bank[CITY_TOWER_BANKS];
    int       change;         /* EI9c2: the floor its lifts are changed on, if some of its floors are reached by it or it is there; else 0 */
    CityTower via;            /* the tower that floor is of (its own, or that it stands on), */
    struct CityBank up;       /* and that one's bank from the lobby to it */
    bool      gated;          /* speed gates before every hall */
    int       shut;           /* impostor floors of its banks that the lobby has no room for, or for the one that goes to the change */
    int       nfloor;         /* the floors the lifts stop at, lowest first (floor k as CityTower counts them) */
    int16_t   floor[CITY_VISIT_FLOORS];
} CityVisit;
/* The tower whose outline holds (x, z), with this share of eligible floors shown as impostors: the section that has `floor`, else (none has, or
 * floor < 0) its tallest; 0 for none (else see why). */
int      city_visit_at(double x, double z, int floor, float share, CityVisit *out);
/* The same for a tower from city_towers. 0 if it isn't there. */
int      city_visit(const CityTower *t, float share, CityVisit *out);
/* Those of the building at (ox, oz) that lifts were planned for, the tallest first, whether they can be visited or not: how many (at most max). */
int      city_visits(double ox, double oz, float share, CityVisit *out, int max);
/* Where to stand (--cam X Z YAW PITCH HEIGHT, in fly mode: speed gates may be in the way) in the lobby looking at a bank's lifts: `back` metres out from them, or (0) where you come in. */
void     city_visit_lifts_view(const CityVisit *v, const struct CityBank *k, float back, double cam[5]);
const struct CityBank *city_visit_bank(const CityVisit *v, int floor);   /* the bank that opens on a floor, NULL for none */
const struct CityBank *city_visit_first(const CityVisit *v, int floor);  /* and the one to take in the lobby for it (or for the change itself): the same or `up` */

/* The houses' plots of a suburb block (residential roadmap HM1, src/city/plots.c;
 * docs/residential-target.md, "Plots"): rectangles along its streets, each in
 * its street's frame: u along the street (o + u t), v in from the plot's
 * boundary on it (o + v n), u0 to u1 by 0 to depth. Each belongs to a row
 * (a terrace, a semi-detached pair, or a detached house on its own) whose
 * units share the row's storeys and front garden. The houses are generated on
 * them from HM2 on; until HM3 builds them nothing stands there. */
enum { HOME_DETACHED = 0, HOME_SEMI, HOME_TERRACE, HOME_ARCH_COUNT };
/* HM7b3: a row of lock-up garages on the block's leftover ground (plots.c lay_lockups), a plot a bay, after the houses' rows:
 * frame x along the row, z from the court's far end (on the street) to the back wall; front the court's length (the doors'
 * line), depth the court and a bay; road 0. Never an index into the archetypes' tables. */
#define HOME_LOCKUP    HOME_ARCH_COUNT
/* HM8a: blocks of flats (src/gen/home_block.c): an apartment block (3-6 storeys) and a block of flats (6-14), a plot a core
 * section (its stair core in the middle, its flats either side), the row a block; front its forecourt, depth to its back
 * line. Never an index into the archetypes' tables either. */
#define HOME_APARTMENT (HOME_ARCH_COUNT + 1)
#define HOME_FLATS     (HOME_ARCH_COUNT + 2)
/* HM9a1: a brutalist block (7-20 storeys, section 13.6): HM8's block, heavier (src/gen/home_block.c HBlock.form) */
#define HOME_BRUTALIST (HOME_ARCH_COUNT + 3)
static inline int home_arch_block(int arch) { return arch == HOME_APARTMENT || arch == HOME_FLATS || arch == HOME_BRUTALIST; }
#define HOME_MAX_PLOTS 256
typedef struct HomePlot {
    double   ox, oz;       /* the frame's origin, on the lot's street edge */
    float    tx, tz;       /* along the street (unit) */
    float    nx, nz;       /* in from it (unit) */
    float    u0, u1;       /* the frontage */
    float    depth;        /* from the boundary on the street to the back fence */
    float    front;        /* the front garden's depth (planned) */
    uint32_t seed;
    uint32_t road;         /* the street's id */
    uint16_t row;          /* its row in the block */
    uint8_t  arch;         /* HOME_* */
    uint8_t  unit, units;  /* its place in its row, and how many the row has */
    uint8_t  storeys;      /* planned */
    uint8_t  region;       /* PLAN_REGION_* of the city */
    uint8_t  style;        /* HS_* (src/gen/home.h): the row's, from its region's palette */
    uint8_t  pad;          /* the row parks in its front yard (front is a car's depth): HM2b */
    uint8_t  back;         /* HM7b1b: what its rear line faces (HPB_*, src/gen/home.h), and so who draws it */
    uint8_t  nb;           /* HM7b1b: bit 0 its row's first plot touches the row before it on the strip, bit 1 its last the next */
    float    nbFront;      /* HM7b1b: (bit 0) the row before's front (where its house, and so its line behind, begins) */
    /* HM8a: a block's section: its bays along the front; the block faces an estate's court, not a street (no shops under);
     * its scheme (an estate's or a street's blocks, built at once, share most of their choices) */
    uint8_t  bays, court;
    uint32_t scheme;
    /* HM9a1: a brutalist block's form (BRF_*, src/gen/home.h) and whether it stands on the plinth (its line's); HM9a2a: the
     * plinth's reach before the slab and past each end (the line's, so the estate's aprons run round it) */
    uint8_t  form, podium;
    float    podF, podE;
    /* HM9a2a: a facet of a faceted block (src/gen/home.h HBlock.mit): its place in the chain (1.., 0 none) of nfacet, each
     * end's mitre (tan of its half-angle, 0 free), whether the mitres pivot on the back; the chain's seed (its choices), its
     * centre (world) and the annulus r0..r1 over the arc a0 .. a0 + span (radians) its ground is sampled over (one height) */
    uint8_t  facet, nfacet, mitBack;
    float    mit[2];
    float    body;         /* ...the main's depth (the chain's: its long faces meet only at one depth) */
    uint32_t chain;
    double   ccx, ccz;
    float    cr0, cr1, ca0, cspan;
    /* HM9a2b: a ring's facet: its ends butted (bit 0 x0's, bit 1 x1's) on the knuckle towers, the tower its last section
     * carries past its main (knuckle along x, its reach knOut proud of the outer faces), a gate through its middle (1; 2: a
     * road's, into the court's car park) */
    uint8_t  butt, gate;
    float    knuckle, knOut;
    /* HM9b1: a service slab's (BRF_SERVICE): the room its end section's plot carries past the main for the tower (home_block_svc,
     * from the row's seed `chain`), 0 on any other plot */
    float    svc;
} HomePlot;
int      city_block_plots(const Block *bk, HomePlot *out, int max);
/* HM8a: an estate (ZONE_RESIDENTIAL) laid with blocks of flats on plots (half of them, by the block's seed), not lots.c's slabs
 * and points; a block whose homes are plots (a suburb's, or such an estate's) */
int      city_estate_blocks(const Block *bk);
int      city_block_homes(const Block *bk);
void     city_home_force_horseshoe(int on);   /* HM9a2a: the harness's: every estate's first brutalist row a horseshoe where it fits */
void     city_home_force_ring(int on);        /* HM9a2b: ...a ring where it fits */
void     city_home_force_service(int on);     /* HM9b1: ...every estate's first row a service slab where it fits */
void     city_home_force_extras(int mask);   /* HM9a3: the harness's: a brutalist block's extras on every one (home.h BLX_*: 1 spandrels, 2 planted fronts, 4 frames, 8 slogans) */
void     city_home_force_block(int arch);   /* HM8a: the harness's: every suburb street side and estate row of HOME_APARTMENT, HOME_FLATS or HOME_BRUTALIST (-1 off; -2 no blocks anywhere) */
int      city_home_force_kit(const char *code);   /* HM8b2: every block's kit (nw cee seu mena eas sea sas ssa lat na; "off" or NULL by place); 0 if unknown */
/* HM7b1a: a suburb block's back lane (Block.back): a band down the block's middle between its rows' backs, square to the
 * plan's axis, from lot edge to lot edge; the long strips' plots run back to it, the end strips leave its mouths open. Its
 * surface by region and affluence; Britain's gated entries (a third of lanes) at its open mouths. 0 where the block has
 * none, or where its sides would be shallower than the region's least plot or deeper than its deepest. */
#define LANE_MAX_V (PLAN_MAX_PV + 4)
typedef struct CityLane {
    DVec2    o, d, a;        /* a point on its centreline (world); along it, across it (units) */
    double   u0, u1;         /* its centreline's extent along d from o, lot edge to lot edge */
    float    w;              /* its width */
    int      n;              /* its outline: the lot within the band (world, convex) */
    DVec2    v[LANE_MAX_V];
    uint8_t  open[2];        /* a mouth on a street at each end (u0, u1) */
    DVec2    m[2][2];        /* each end's corners on the lot's edge (its sides, -a then +a) */
    uint8_t  gated;          /* Britain's gated entries, at its open mouths */
    uint8_t  fin, marks;     /* YF_*, YK_* (src/gen/home.h): its surface, its channel */
    uint8_t  drain;          /* a grated drain along a side: 0 none, 1 the -a side, 2 the +a side */
    uint8_t  region;         /* PLAN_REGION_* */
    float    affluence;
    uint32_t seed;
} CityLane;
#define LANE_DRAIN_W 0.45f   /* the grated drain's width */
int      city_block_lane(const Block *bk, CityLane *L);
void     city_home_force_region(int region);
int      city_lane_lamps(const Block *bk, const CityLane *L, Lamp *out, int max);   /* the harness's: every plot and lane laid as a region's (-1: the city's) */
/* HM8c: an estate's ground between its blocks (src/city/estate.c draws it; plots.c's lay_estate lays it with the rows, as a
 * parking court needs its width between them): pieces in the estate's frame (o on its first street's edge, t along it, n in
 * from it: u, v metres), each the rectangle u0..u1 x v0..v1 (a piece marked `clip` runs out over the lot's edge and is cut to
 * it: an aisle's mouth, a footway's or a path's end on the pavement); the courts' lamp columns and the bollards (u, v); the gaps
 * between neighbouring blocks (East Asia's cables). */
enum { EP_AISLE = 0,   /* a court's aisle (tarmac or concrete), its channel and gullies down it */
       EP_BAYS,        /* a run of parking bays, white lines across it every EST_BAY_W from its start */
       EP_ISLAND,      /* a kerbed grass island in a run of bays, raised to its kerb */
       EP_FOOT,        /* a court's footway */
       EP_PATH,        /* a path, an apron, a spine across a green court */
       EP_WORN,        /* a desire line: trodden earth across the grass */
       EP_KERB,        /* a kerb standing EST_KERB_H over the court (its long way the piece's long side) */
       EP_COURT,       /* HM9a2a: a horseshoe's court, paved: its outline EstateGround.cv (convex), u0..v1 its bounds */
       EP_COUNT };
typedef struct EstPiece {
    float    u0, v0, u1, v1;
    uint8_t  kind, fin, marks;   /* EP_*; YF_*, YK_* (src/gen/home.h) */
    uint8_t  axis;               /* its length along u (0) or v (1): an aisle's channel, a run of bays (the lines across it) */
    uint8_t  side;               /* bays: the aisle on its low (0) or high (1) side across the axis */
    uint8_t  clip;
    int8_t   reg;                /* the region it was laid in (its lawn the region's less its pieces), or -1: cut from the lot */
} EstPiece;
typedef struct EstRegion { float u0, v0, u1, v1; uint8_t clip; } EstRegion;   /* a court's band, a gap */
typedef struct EstGap { float u0, u1, v0, v1; uint8_t storeys[2]; } EstGap;   /* between two blocks of a row: its blocks' storeys */
#define EST_MAX_PIECES 320
#define EST_MAX_LAMPS  48
#define EST_MAX_BOLL   160
#define EST_MAX_GAPS   48
#define EST_MAX_REGS   64
#define EST_BAY_W      2.5f
#define EST_KERB_W     0.15f
#define EST_KERB_H     0.12f
typedef struct EstateGround {
    DVec2    o, t, n;
    int      np, nlamp, nboll, ngap, nreg, cur, courts, gapCourts, lockups;
    EstPiece p[EST_MAX_PIECES];
    EstRegion reg[EST_MAX_REGS];
    float    lamp[EST_MAX_LAMPS][3];   /* u, v, the arm's way along n (+1 or -1) */
    float    boll[EST_MAX_BOLL][2];
    EstGap   gap[EST_MAX_GAPS];
    int      ncv;              /* HM9a2a: the horseshoe's court (EP_COURT, one an estate at most): its outline (u, v), convex, */
    float    cv[12][2];        /* anticlockwise in (u, v) */
    uint8_t  kit, region;
    float    affluence;
    uint32_t seed;
} EstateGround;
int      city_estate_ground(const Block *bk, EstateGround *out);   /* 0 where the block is no estate laid with blocks */
void     city_estate_to_world(const EstateGround *E, double u, double v, double *x, double *z);
int      city_estate_lamps(const Block *bk, const EstateGround *E, Lamp *out, int max);
/* a piece's or region's outline (world; cut to the lot where it runs out over it): its corners' count, 0 if none */
int      city_estate_poly(const Block *bk, const EstateGround *E, float u0, float v0, float u1, float v1, int clip, DVec2 *out);
/* HM9a2a: a piece's outline (world): its rectangle's (city_estate_poly, cut to the lot where clip), a court's own outline */
int      city_estate_piece_poly(const Block *bk, const EstateGround *E, const EstPiece *p, int clip, DVec2 *out);
/* the courts' mouths on the streets (their aisles' ends on the lot's street edges, world) */
int      city_estate_mouths(const Block *bk, const EstateGround *E, DVec2 (*out)[2], int max);
/* A plot's house's planned height to its ridge (m): a rough figure (the houses' own: home_top). */
float    city_home_height(const HomePlot *p);
/* A row's house graph (src/gen/home.h): home_build over its n plots, at the affluence of the row's middle. The
 * one way the game and the tests build a row. */
struct HGraph;
void     city_home_row(const HomePlot *row, int n, struct HGraph *g);
/* The houses' near layer (residential roadmap HM3a, src/city/homes.c): the near shells of the houses whose rows'
 * middles lie in the chunk, streamed within HOME_NEAR_DISTANCE; their far shells, in the base layer, give way
 * while it is drawn (CHUNK_HOMES_NEAR_BIT, src/core/house_surf.h). */
void     city_build_homes(int cx, int cz, Mesh *m);
/* (snag 2026-12-14: an estate's chunk ran to 3 times the chunk system's MAX_CHUNK_PAGES and was cut off, its blocks' walls
 * gone) The near layer in parts: the rows in order, packed into parts of at most HOMES_PART_VERTS; part 0 also takes the
 * street's lines and says how many parts there are (Mesh.homeParts). city_build_homes is them all in one mesh (the tests'). */
#define HOMES_PARTS_MAX  8
#define HOMES_PART_VERTS ((uint32_t)(MAX_CHUNK_PAGES * PAGE_VERTS) / 100u * 88u)
void     city_build_homes_part(int cx, int cz, int part, Mesh *m);
/* HM5c2: the retrofit insertions of the houses whose rows lie in the chunk (city_test's capture views): each one's front's
 * middle (world), the way it faces, its kind, make, size and style. Returns how many (at most max). */
typedef struct HomeInsertView { double x, y, z, nx, nz, fnx, fnz; float w, h, yard, street; uint8_t kind, face, style, ground, wall; } HomeInsertView;   /* yard: its
                                                   outer face to its plot's boundary; wall: HIW_* (a stair's may be the back or a side); fn: the row's front's
                                                   normal, street: how far its outer face stands in from the street line */
int      city_home_inserts(int cx, int cz, HomeInsertView *out, int max);
/* HM10b0: the houses' fronts in chunk (cx, cz), a unit each (the harness's panel views, city_test --home --design): its main's
 * street front's two corners (x0 at its row's x0 end), the ground under it (world Y), the way out of it into the street, its
 * main's depth and height over that ground (to the ridge or the parapet), how far the front stands in from the street line,
 * its style, and whether it carries the design the harness forced (home_design_has; 0 with none forced) */
typedef struct HomeFrontView { double x0, z0, x1, z1, y, nx, nz; float depth, h, street; uint8_t style, design, storeys, units; int8_t hand; } HomeFrontView;   /* (HM10b0:
                                                   the corners and depth are the whole house's, home_design_box's; design 2 all its kinds, 1 some) */   /* hand:
                                                   home_design_hand's, the side its signature stands on; units: its row's (1 detached) */
int      city_home_fronts(int cx, int cz, HomeFrontView *out, int max);
/* HM10b1: North America's service runs in a chunk's rows: each run's valve (world), the way out of its wall, its style and
 * its row's units. For city_test's views of them. */
typedef struct HomeRunView { double x, z, y, nx, nz, fx, fz; uint8_t style, units; } HomeRunView;   /* (f: its row's front, out) */
int      city_home_runs(int cx, int cz, HomeRunView *out, int max);
/* The houses drawn (NeonCity --homes): none, their far shells alone, near shells too dressed in the character
 * kit (the default; HM5: the kit's instances ride in the near layer's Mesh.kit), or near shells bare (HM3's look,
 * for comparing). For measuring their cost; before any chunk. */
enum { HOMES_OFF = 0, HOMES_FAR, HOMES_NEAR, HOMES_BARE };
void     city_set_homes(int mode);
int      city_homes_mode(void);
/* The far proxies of a suburb block's house rows (residential roadmap HM3b; src/city/proxy.c): a prism for each
 * row's main volume (a terrace's, a pair's, a detached house's; wings, porches and bays left out), as the
 * chunks build it: centre (world), the ridge's way, half its length along the ridge and half its span, the
 * ground under it less half a metre, its eaves (world Y), the roof's rise over them and how far the ridge stops
 * short of each end (a hip's), its walls' and roof's finishes (house_surf.h), its storeys; and its row's middle,
 * whose chunk owns it. Rows whose middles lie outside [x0, x1) x [z0, z1) are skipped unbuilt. g: working
 * space. Returns how many (at most max). */
typedef struct HomePrism {
    double  x, z, mx, mz;
    float   ax, az, hx, hz, y0, eaves, rise, inset;
    uint8_t wall, wallCol, roof, roofCol, storeys;
} HomePrism;
int      city_home_prisms(const Block *bk, double x0, double z0, double x1, double z1, struct HGraph *g, HomePrism *out, int max);
/* Forces every suburb street's archetype (HOME_*) and every row's style (HS_*), -1 for neither: the
 * residential slice's harness (`city_test --home ARCHETYPE --style STYLE`). Not for the game's own use. */
void     city_home_force(int arch, int style);
void     city_home_force_storeys(int n);   /* HM5b2: the harness's storeys for every row (0: the styles' own) */
/* The open spaces the lot filler (src/city/lots.c) leaves in a block for the
 * street vendors (src/city/vendor_sites.c, docs/street-vendor-generation.md):
 *   SPACE_APRON  a shophouse row set back 4-7 m behind a paved hawker frontage;
 *   SPACE_LANE   an alley across the block widened to 7-10 m, a paved market lane;
 *   SPACE_POCKET a plot left unbuilt for a paved market;
 *   SPACE_PLAZA  an office tower's paved forecourt, 8-16 m deep (lunch stalls);
 *   SPACE_COURT  a yard behind the buildings reached from the street (found by
 *                vendor_sites.c among what the buildings leave, not made here).
 * A space is a rectangle u0..u1 x v0..v1 in its frame: origin o, unit axes u
 * and v (world x, z). An apron's, a plaza's and a pocket's v runs in from the
 * street (v0 on the lot's street edge); a lane's runs across it. The same
 * filler places the buildings, so the spaces and the buildings agree. */
enum { SPACE_APRON = 0, SPACE_LANE, SPACE_POCKET, SPACE_PLAZA, SPACE_COURT, SPACE_KINDS };
typedef struct CitySpace {
    uint8_t  kind;
    double   ox, oz;
    float    ux, uz, vx, vz;
    float    u0, v0, u1, v1;
    uint32_t seed;
} CitySpace;
#define MAX_BLOCK_SPACES 16
/* The spaces of a block (all of them), as city_block_buildings leaves them; returns how many. */
int      city_block_spaces(const Block *bk, CitySpace *out, int max);
/* Whether a space's ground is paved (all but a court, which is the yard's asphalt). */
static inline int city_space_paved(int kind) { return kind != SPACE_COURT; }
/* Whether world (x, z) lies in space s, grown by margin (m). */
static inline int city_space_contains(const CitySpace *s, double x, double z, double margin) {
    double dx = x - s->ox, dz = z - s->oz, u = dx * s->ux + dz * s->uz, v = dx * s->vx + dz * s->vz;
    return u > s->u0 - margin && u < s->u1 + margin && v > s->v0 - margin && v < s->v1 + margin;
}
/* Drop kerbs cut into a block's sidewalks (all of them), one at each side of
 * every crosswalk. Uses the roads of the plan area along the block's edges. */
int      city_block_drops(const PlanArea *pa, const Block *bk, DropKerb *out, int max);
/* HM7a: the crossovers at the houses' drives (mouths: their ends on the lot's edge, world), clear of the crossings' drops;
 * HM7b3: a mouth flagged in trim (NULL: none) is a lock-up court's, its crossover cut back off a crossing's drop, not left out */
int      city_block_crossovers(const Block *bk, const DVec2 (*mouth)[2], const uint8_t *trim, int nm, const DropKerb *have, int nhave,
                               const DVec2 *post, int npost, DropKerb *out, int max);
#define  MAX_FRAME_DROPS 72   /* a block's drops with its crossovers (a chunk's part of a suburb block) */
/* Whether (x, z) lies in a drop kerb's outline (grown by margin), and the
 * height of its ground there, above city_ground_y. */
int      city_drop_contains(const DropKerb *d, double x, double z, double margin);
float    city_drop_height(const DropKerb *d, double x, double z);
/* Lamp poles along road `ri` of a plan area, limited to a rectangle. */
int      city_road_lamps(const PlanArea *pa, int ri, double x0, double z0, double x1, double z1, Lamp *out, int max);
/* A spot on a sidewalk in the central regional centre, facing along the street. */
void     city_spawn(double *x, double *z, float *yaw);
/* A car's kerbside spot by the spawn (the test car, src/app/vehicles.c): its centre on the carriageway SPAWN_KERB_IN in
 * from the kerb beside the spawn's sidewalk, SPAWN_KERB_AHEAD along the street the walker looks; heading the way the
 * walker looks along it, (sin heading, cos heading) in x, z. */
#define SPAWN_KERB_IN    1.15
#define SPAWN_KERB_AHEAD 5.0
void     city_spawn_kerb(double *x, double *z, float *heading);
/* The ground the city stands on at world (x, z), world Y (m): the height the
 * city's own heights count from. Marked carriageways lie on it, sidewalks
 * SIDEWALK_HEIGHT above it, and a building's frame (src/gen, from G0) is
 * raised by it at the building's base. It is the terrain's urban ground
 * (terrain_urban_height in src/terrain). */
float    city_ground_y(double x, double z);
/* Settlement k's ground at its core: city_ground_y at its centre, read in its
 * own frame (world Y: its height over the planet's sphere, the same in every
 * frame). Its cloud's deck hangs at the deck's heights over it (CLOUD_LOW
 * and the rest count from it: src/core/clouds.h). All of them are read at
 * the first call, which main makes before any worker starts. */
float    city_settlement_ground(int k);
/* The ground settlement k's cloud deck hangs over (world Y): the highest of
 * its ground sampled across its footprint, so a city whose districts climb
 * above its core keeps the deck as high over its highest streets as over the
 * core of a flat one (CLOUD_LOW and the rest count from it). Read for all at
 * the first call, which main makes before any worker starts. */
float    city_settlement_deck(int k);
/* Round the city's outline (where it ends, PlanArea.bounded) a grass verge
 * slopes from the asphalt down to the land over CITY_VERGE_W, to
 * CITY_VERGE_DROP under the city's ground: a little under the land there,
 * which the terrain sinks 0.5 m under it (src/terrain). city_verge_height is
 * its height over city_ground_y at `dist` metres beyond the outline (src/city
 * streets.c draws it; the player walks on it). */
#define CITY_VERGE_W    4.0f
#define CITY_VERGE_DROP 0.55f
float    city_verge_height(float dist);

/* Distant proxies (src/city/proxy.c). Beyond the chunks' VIEW_DISTANCE the
 * city is drawn as boxes: one for each section of every building (src/gen
 * building.c's graph), the box round its footprint in the building's frame,
 * from its bottom to its top. They are the same buildings the chunks build,
 * where the chunks build them, so a building handed from its proxy to its
 * full mesh keeps its place, orientation, height and identity.
 *
 * Proxies are generated in tiles of PROXY_TILE_CHUNKS x PROXY_TILE_CHUNKS
 * chunks. A building belongs to the chunk holding its centre (as in
 * city_layout), and its boxes to that chunk's run of the tile, so a renderer
 * can leave out a chunk it draws in full. Like the chunks, a tile is a pure
 * function of its coordinates. */
#define PROXY_TILE_CHUNKS 4
#define PROXY_TILE        (PROXY_TILE_CHUNKS * (double)CHUNK_SIZE)
#define PROXY_TILE_CELLS  (PROXY_TILE_CHUNKS * PROXY_TILE_CHUNKS)

/* One box, std430 (shaders/proxy/: must match). half and axis hold two halves
 * each (packHalf2x16). */
typedef struct ProxyBox {
    float    x, z;     /* centre, relative to the tile's origin */
    float    y0, y1;   /* bottom and top, world Y */
    uint32_t half;     /* half extents along the box's own x and z */
    uint32_t axis;     /* its own +x axis in the world (the building's) */
    uint32_t seed;     /* the building's */
    uint32_t info;     /* PX_* fields */
} ProxyBox;

/* ProxyBox.info: which chunk of the tile owns it (x + PROXY_TILE_CHUNKS * z);
 * its section's window type, wall palette and fine bays (as the facade's
 * vertex params: shaders/city/facade.glsl); whether its top is lit (ledTop);
 * its section's index; the section's bottom above the building's base, in half
 * metres; and which of its sides an office tower's core blacks out (PX_BLANK). */
#define PX_CHUNK_SHIFT    0    /* 4 bits */
#define PX_WIN_SHIFT      4    /* 2 */
#define PX_PALETTE_SHIFT  6    /* 3 */
#define PX_FINE           (1u << 10)
#define PX_LEDTOP         (1u << 11)
#define PX_SECTION_SHIFT  13   /* 5 */
#define PX_FLOOR_SHIFT    18   /* 11 */
/* A number in bits 9, 12, 29 and 30: 0 none, 1 to 4 the side (-x, +x, -z, +z), 5 to 8 two, 5 + (its +x side) + 2 (its +z
 * side), or PX_PLAIN: a plant's unit or deck, painted steel without windows. */
#define PX_BLANK(v)       (((v) & 1u) << 9 | ((v) >> 1 & 1u) << 12 | ((v) >> 2 & 3u) << 29)
#define PX_PLAIN          15u

/* A house row's prism (residential roadmap HM3b): the main volume of a row, a pair or a detached house as
 * walls to its eaves under a gabled or hipped roof, drawn by its own pass (shaders/proxy/proxy.vert built
 * with HOUSE_PRISM). It takes a ProxyBox's slot: x, z its centre; y0 the ground under it less a metre, y1
 * its eaves; half its half length along the ridge and half span across it; axis the ridge's way; seed the
 * roof's rise over the eaves and how far the ridge stops short of each end (a hip's: packHalf2x16); info
 * its chunk, PX_HOUSE and its finishes (house_surf.h): */
#define PX_HOUSE          (1u << 31)
#define PXH_WALL_SHIFT    4    /* 3 bits: HW_* */
#define PXH_WALLCOL_SHIFT 7    /* 5: its palette entry and HOUSE_COL_OLD */
#define PXH_ROOF_SHIFT    12   /* 4: HRM_* */
#define PXH_ROOFCOL_SHIFT 16   /* 3 */
#define PXH_STOREYS_SHIFT 19   /* 2 */
#define PXH_WALL_HI_SHIFT 21   /* 1: HW_*'s fourth bit (HM5b2d: HW_TIMBER; HM5n2a: HW_RUBBLE, HW_SHINGLE) */

/* Level of detail: within each chunk's run the boxes come largest first (by
 * their largest side), and lod[k][b] counts chunk k's boxes at least
 * PROXY_LOD_SIZE(b) metres, so a renderer drawing a far tile can draw each
 * chunk's first few, leaving out those too small to see. */
#define PROXY_LOD_BINS    8
#define PROXY_LOD_SIZE(b) ((float)(1 << (b)))   /* 1, 2, 4 ... 128 m */

typedef struct ProxyTile {
    int       tx, tz;                      /* the tile; its origin is (tx, tz) * PROXY_TILE */
    int       n, cap;                      /* n: boxes and prisms */
    ProxyBox *box;                         /* chunk k's boxes are box[first[k]] .. box[first[k + 1] - 1] */
    int       first[PROXY_TILE_CELLS + 1];
    uint16_t  lod[PROXY_TILE_CELLS][PROXY_LOD_BINS];
    /* then the house rows' prisms (PX_HOUSE): chunk k's are box[hfirst[k]] .. box[hfirst[k + 1] - 1], after all
     * the boxes, their levels of detail as the boxes' */
    int       hfirst[PROXY_TILE_CELLS + 1];
    uint16_t  hlod[PROXY_TILE_CELLS][PROXY_LOD_BINS];
    int       nrow;                        /* house rows */
    int       nbuild;
    float     mn[3], mx[3];                /* bounds (n > 0): x and z relative to the origin, world Y */
} ProxyTile;
/* A box's size for its level of detail: its largest side (m). */
float    proxy_box_size(const ProxyBox *b);

/* Fills t with tile (tx, tz)'s proxies, reusing its storage. */
void     city_proxy_tile(int tx, int tz, ProxyTile *t);
/* Whether tile (tx, tz) provably holds no proxies (it lies beyond the city):
 * cheap, conservative. */
int      city_proxy_tile_empty(int tx, int tz);
void     proxy_tile_free(ProxyTile *t);

/* Facade rhythm shared with the shader (shaders/common.glsl: facadeFloorH/facadeGroundH). */
float    city_floor_height(uint32_t seed);
float    city_ground_height(uint32_t seed);
/* Lit storefronts, shared with the shader (shopHash in shaders/city.frag). A
 * bay wrapping a convex corner (endShare) is keyed as the next face's first. */
uint32_t city_shop_hash(uint32_t seed, int section, int face, int seg, float faceWidth, int nextFace, int endShare);
int      city_shop_lit(uint32_t h, int level);
