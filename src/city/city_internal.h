#pragma once
#include "city.h"
#include "building.h"
#include "interior.h"
#include "arcology.h"
#include "plant.h"
#include "models.h"
#include "vendor_sites.h"
#include "hash.h"
#include "mathlib.h"
#include "geom2d.h"

/* Shared between the files that generate a chunk (src/city/). Not part of
 * the public interface in city.h.
 *
 *   city.c           entry points (city_build_mesh, _interiors, _plants), shared rules, spawn
 *   chunk_gen.c      everything near one chunk: plan area, buildings, lamps
 *   lots.c           filling plan blocks with building plots
 *   plots.c          the houses' plots of the suburbs' blocks
 *   drops.c          drop kerbs at the crosswalks
 *   lamps.c          street lamp positions
 *   collision.c      what the player collides with (city_layout)
 *   mesh_emit.c      mesh emission helpers: quads, boxes, frames, faces, sign lights
 *   mesh_building.c  a building graph's facades, roofs, signs and doors
 *   mesh_lobby.c     office lobbies (src/gen/interior.c) realised as geometry
 *   mesh_planting.c  the lobbies' planters and the plants grown in them
 *   mesh_arcology.c  arcology concourse levels (src/gen/arcology.c)
 *   mesh_industry.c  industrial plants and substations (src/gen/building_industry.c)
 *   streets.c        roads, sidewalks, kerbs, drop-kerb slopes, lamp posts
 *   light_tiles.c    each chunk's light table
 *   cables.c         overhead cables
 *   litter.c         the litter layer
 *   props.c          the street furniture layer
 *   vendor_sites.c   where the street vendors stand (vendor_sites.h)
 *   models.c         the models it and the lobbies set down (models.h: assets/models/)
 *   proxy.c          distant proxies: boxes round the buildings' sections */

/* ---------------------------------------------------------------------------
 * Everything near one chunk (chunk_gen.c): the plan round it, the buildings
 * of the blocks near it and the lamps along its roads.
 * ------------------------------------------------------------------------- */

typedef struct ChunkGen {
    int       cx, cz;
    double    ox, oz;       /* chunk origin, world */
    PlanArea *pa;
    Building *bld;
    int      *bblk;         /* block index of each building */
    int       nb, capb;
    Lamp     *lamp;
    int       nl, capl;
    BGraph  **graph;        /* building graphs, generated on demand */
    struct VendorLight *vl; /* the vendors' lights (build_vendors gathers them, build_lights tables them) */
    int       nvl, capvl;
    VendorSpot *stall;      /* SF3: the shop bays' stalls of the blocks round it (chunk_gen_stalls) */
    int       nstall, stallDone;
    struct HomeRow *hrow;   /* HM3a: the houses' rows near it (chunk_gen_homes) */
    HomePlot *hplot;        /* ...and their plots */
    int       nhrow, caphrow, nhplot, caphplot, homesDone;
} ChunkGen;
/* SF3: the stalls taking over shop bays in the blocks reaching within 16 m of g's chunk (planned once). */
const VendorSpot *chunk_gen_stalls(ChunkGen *g, int *n);

/* A vendor's light in the chunk's table (light_tiles.c: type 3 with VENDOR_LIGHT set), chunk-local, how far
 * it reaches, and for the rain's mist its power and facing. */
typedef struct VendorLight { float x, y, z, range; uint32_t w; float power, nx, nz; uint8_t hours; } VendorLight;   /* hours: SF4 */

/* planPad: plan area margin. Buildings are generated for blocks within
 * buildPad of the chunk and lamps within lampPad; lampPad must stay 20 m
 * inside planPad so every road and kerb a lamp is checked against is known. */
void          chunk_gen_init(ChunkGen *g, int cx, int cz, double planPad, double buildPad, double lampPad);
void          chunk_gen_free(ChunkGen *g);
/* Building i's graph, generated when first asked for. */
const BGraph *chunk_gen_graph(ChunkGen *g, int i);
/* Whether (x, z) lies in this chunk, which then owns what stands there. */
int           chunk_gen_owns(const ChunkGen *g, double x, double z);
/* Whether a world rectangle comes within pad of the chunk. */
int           chunk_gen_near(const ChunkGen *g, double x0, double z0, double x1, double z1, double pad);

/* homes.c (residential roadmap HM3a): the rows of the suburbs' plots whose plots come within a couple of
 * metres of the chunk (gathered once), each with its house graph (built when first asked for) and the ground
 * each unit stands on: the row's lowest unit's base (world Y) and every unit's height over it. A row belongs to
 * the chunk holding its middle. */
typedef struct HomeRow {
    int           first, n;          /* its plots in ChunkGen.hplot */
    double        mx, mz;            /* its middle (world) */
    double        x0, z0, x1, z1;    /* its plots' bounds (world) */
    struct HGraph *graph;
    float         base, dy[12];      /* HG_MAX_UNITS */
    int           block;             /* HM7a: its block (PlanArea.blocks) */
} HomeRow;
void                 chunk_gen_homes(ChunkGen *g);
const struct HGraph *chunk_gen_home(ChunkGen *g, int ri);
int                  chunk_gen_owns_home(const ChunkGen *g, int ri);
/* HM6c2: chunk_gen_homes, gathering the rows whose plots come within reach (home_lines.c: the street's poles') */
void                 chunk_gen_homes_reach(ChunkGen *g, double reach);
/* The houses owned by g's chunk, their shells at level lod (HSH_NEAR, HSH_FAR: src/gen/home_shell.h) into m;
 * the far level counts them in m->nhome. */
void                 build_homes(Mesh *m, ChunkGen *g, int lod);
/* What of row ri stands on the ground, as world quadrilaterals (bodies, enclosed porches, open porches'
 * posts): returns how many (at most max). */
/* walk: what the walker meets (HM5e1: a five-foot way and pilotis open between their piers and columns), else the
 * footprints the grass keeps off */
int                  city_home_outlines(ChunkGen *g, int ri, double (*v)[4][2], int max, int walk);
/* HM7b1c: row ri's gates and doors that open (world; its leaves' swing kept clear of the row's outlines), as the layout and the
 * mesh both take them; how far a leaf may swing (signed, the way its angle says) clear of outlines v and round posts (x, z, r);
 * a gate's key from its unit's (lane's) seed and its tag */
int                  city_home_gates(ChunkGen *g, int ri, HouseGate *out, int max);
float                city_gate_clearance(const GateLeaf *l, const double (*v)[4][2], int nv, const double (*post)[3], int npost);
uint32_t             city_gate_key(uint32_t seed, uint32_t tag);

/* grass_city.c: the grass the blades grow on (Mesh.grass), from the green
 * lots' triangles among m's vertices first .. end (the streets', draped),
 * less the sites of g's buildings standing on them, cut along the grass's
 * patches. */
void          city_grass_collect(Mesh *m, ChunkGen *g, uint32_t first, uint32_t end);

/* A building's plot frame. */
static inline DVec2 to_world(const Building *b, double lx, double lz) {
    return dv(b->ox + b->c * lx - b->s * lz, b->oz + b->s * lx + b->c * lz);
}
static inline int inside_building(const Building *b, double wx, double wz, double margin) {
    double dx = wx - b->ox, dz = wz - b->oz;
    double lx = b->c * dx + b->s * dz, lz = -b->s * dx + b->c * dz;
    return lx > b->foot.x0 - margin && lx < b->foot.x1 + margin && lz > b->foot.z0 - margin && lz < b->foot.z1 + margin;
}

/* ---------------------------------------------------------------------------
 * Shared types
 * ------------------------------------------------------------------------- */

#define DROP_DEPTH    (KERB_STONE_WIDTH + DROP_RAMP_RUN)

/* A surface's material: the vertex seed, params (material and its parameters) and aux. */
/* w: the normal's fourth component (a facade: the floor plate's depth behind it, facade_mat). */
typedef struct Mat { uint32_t seed; uint8_t p[4]; uint32_t aux; int8_t w, up; } Mat;   /* up: for a facade, what its normal's y carries instead (0) */
/* Emission frames compose: a building's frame inside the chunk, raised to its
 * base, then a face's frame inside the building (x along the face, z out of it). */
typedef struct Xf { int on; float c, s, x, z, y; } Xf;
enum { F_NX = 1, F_PX = 2, F_NZ = 4, F_PZ = 8, F_TOP = 16, F_BOT = 32, F_SIDES = 15, F_NOBOT = 31 };
enum { UV_FACADE = 0, UV_UNIT = 1 };
/* A face in its own frame: origin at its left corner on the ground, x along it, z out of it. */
typedef struct Face { vec3 o, t, n; float width; } Face;

typedef struct EdgeInfo { float ax, az, ex, ez, len; } EdgeInfo;
/* Identity of face k and of the corner it ends on: faces are numbered round
 * the outer loop, then the courtyard; a convex corner's bays are shared with
 * the next face (convex: the outline turns towards the building). */
typedef struct FaceKey { int face, next, startConvex, endConvex, start90, end90; float len, prevLen, nextLen; int extra; } FaceKey;   /* extra: plate_code */
/* What stands behind a ground section's envelope: a planned office lobby (L)
 * or an arcology's concourse level (A), for the facade, its inside and collision. */
typedef struct Behind { const ILayout *L; const ALayout *A; int si; } Behind;
/* The planned ground floors of one building: office lobbies (the main one and
 * at most one more), or an arcology's concourse level and canyon. */
typedef struct Interiors { int n; ILayout *lay[2]; ALayout *arc; } Interiors;

/* MAT_INTERIOR surfaces (params y; shadeInterior in shaders/city.frag). */
enum { IS_FLOOR = 0, IS_ROOMFLOOR, IS_WALL, IS_CEILING, IS_CORE, IS_METAL, IS_WOOD, IS_FABRIC, IS_GLASS,
       IS_LIGHT, IS_PLANT, IS_LINING, IS_STONE, IS_LIFTDOOR, IS_DOOR, IS_SCREEN, IS_SKYLIGHT, IS_OFFICE, IS_SIGN, IS_EMBLEM,
       IS_BARK, IS_SOIL, IS_MODEL, IS_LEAF, IS_LEAFFRAME, IS_BANK, IS_NIXIE };
/* IS_BANK: what floors a bank of lifts goes to (EI9b1), over its doors: params z the first, aux the last, uv metres from its middle.
 * IS_NIXIE: a floor indicator over a lift that doesn't run (pmodel_nixie.c): params z its piece (from OM_NIXIE), aux its number (LIFT_SAYS_*), from bit 8
 * how many figures it has and from bit 16 the way it faces in the world. */
/* IS_PLANT: leaves; IS_BARK: stems (grow_plants); IS_MODEL: a model's own maps (emit_model), params z its PBR_*;
 * IS_LEAF, IS_LEAFFRAME: an automatic door's moving glass and the rest of what moves (src/city/mesh_doors.c) */
#define POT_HEIGHT 0.55f   /* lobby planters: the pot's rim above the floor */
#define PLANT_BUDGET 188000   /* plant vertices per chunk, inside MAX_CHUNK_PAGES * PAGE_VERTS */

typedef struct PlantSpot {
    float    x, y, z, c, s;   /* chunk-local soil centre; the plant's turn */
    float    clear;           /* open floor round the planter, metres */
    int      group, member, tier;
    uint32_t bseed;           /* the building (the lobby's light and finishes) */
    float    base;            /* ... and its base (Vertex.base) */
    uint8_t  ceil;            /* ceiling height above the floor, half metres */
    PlantParams pp;
} PlantSpot;
typedef struct Planting { PlantSpot *s; int n, cap; } Planting;

/* ---------------------------------------------------------------------------
 * Functions, by the file that defines them
 * ------------------------------------------------------------------------- */

/* city.c */
uint32_t style_hash(uint32_t seed);
uint8_t lobby_accent(uint32_t seed);
/* Where a building's frame stands, world Y (m): its sections' heights (src/gen,
 * from G0) count from there. plot_base works it out when the plot is laid out
 * (lots.c); building_base reads it. */
float plot_base(const Building *b);
static inline float building_base(const Building *b) { return b->base; }
/* The ground's gradient at world (x, z): rise (m) per metre along x and along z. */
void city_ground_slope(double x, double z, float *gx, float *gz);
/* Emits in building b's frame from here on (xf_restore or m->xf = 0 to leave). */
void enter_building(Mesh *m, const ChunkGen *g, const Building *b);

/* drops.c */
int clip_hp(const DVec2 *in, const uint8_t *li, int n, DVec2 nr, double c, uint8_t lab, DVec2 *out, uint8_t *lo);
double area2(const DVec2 *p, int n);
float drop_y(double d);

/* streets.c */
/* The plain asphalt under everything (junctions, the city's edge), above
 * city_ground_y; marked carriageways sit at 0, sidewalks at SIDEWALK_HEIGHT. */
#define BASE_Y (-0.03f)

/* mesh_building.c, collision.c */
/* An entrance whose sill stands more than STEPS_FROM above the sidewalk gets a
 * flight of steps out over it, not one riser: entrance_risers risers of at
 * most STEP_RISE, all alike, with treads STEP_TREAD deep between them. The
 * mesh draws them and the collision layout walks them (BlockLayout.floor). */
#define STEPS_FROM 0.3f
#define STEP_RISE  0.17f
#define STEP_TREAD 0.3f
static inline int entrance_risers(float rise) { return rise > STEPS_FROM ? (int)ceilf(rise / STEP_RISE) : 1; }

/* mesh_emit.c */
/* How far a footing (Mesh.footing) reaches into the ground at (x, z): under
 * the draped sidewalk or lot, which can stand about a centimetre proud of the
 * ground between the drape's cuts, and under a long wall's straight foot,
 * which strays from the ground in proportion to its relief: 5 cm at the
 * megacity's 10 m, never less. */
float city_footing_sink(double x, double z);
/* Draped surfaces (Mesh.drape) are cut into squares this wide (chunk-local, so
 * the cuts line up across chunks) to follow the ground's curve. A straight
 * span strays from the ground by its curvature, which grows with the relief,
 * times the span squared: at the megacity's 10 m a 55 m span strays at most
 * 13 mm (27.5 m: 3 mm). The cell at (x, z) is the widest CHUNK_SIZE / 2^k that
 * strays no further over its settlement's relief (27.5 m at 40 m); finer cuts
 * cost every chunk's street mesh vertices. */
float city_drape_cell(double x, double z);
/* Empties m for chunk (cx, cz)'s layer: no vertices, lights or transform, bounds
 * reset; its drape cell and footing sink for the chunk's ground. */
void mesh_begin(Mesh *m, int cx, int cz);
/* The ground under point (x, z) of the current emission frame, as a height in that frame. */
float mesh_ground_local(const Mesh *m, float x, float z);
/* One vertex, through the emission transform (and onto the ground, if draping);
 * the mesh's bounds grow to hold it. */
void mesh_push(Mesh *m, vec3 p, vec3 n, float u, float v, uint32_t seed, const uint8_t prm[4], uint32_t aux);
/* As mesh_push, with w in the normal's fourth component (litter: ambient occlusion). */
void mesh_push_w(Mesh *m, vec3 p, vec3 n, int8_t w, float u, float v, uint32_t seed, const uint8_t prm[4], uint32_t aux);
Mat mat(uint8_t id, uint32_t seed, uint8_t a, uint8_t b, uint8_t c);
void emit_quad(Mesh *m, vec3 a, vec3 b, vec3 c, vec3 d, vec3 n, const float uv[4][2], Mat mt);
void emit_tri(Mesh *m, vec3 a, vec3 b, vec3 c, vec3 n, const float uv[3][2], Mat mt);
void emit_flat(Mesh *m, const DVec2 *p, int n, float y, const float (*uv)[2], Mat mt);
/* Clip a convex polygon (chunk-local) to the chunk square (src/city/streets.c). */
int  city_clip_chunk(const DVec2 *in, int n, DVec2 *out);
/* HM7a (src/city/yards.c): the houses' yards, paths, drives, beds and drains, draped, each chunk its own part of every row
 * over it (the beds' edging the row's owner's); a row's whole plot (chunk-local), cut out of its block's lot (emit_lot) */
void build_yards(Mesh *m, ChunkGen *g);
void build_estates(Mesh *m, ChunkGen *g);   /* HM8c (estate.c) */
void build_estate_walls(Mesh *m, ChunkGen *g);
/* HM8c: Sub-Saharan Africa's wall round an estate (estate.c): its piers and panels the chunk owns (world: the line a to b
 * along its middle, half its thickness, in towards the lot), each from y0 (its footing) to y1 (a panel's top under its
 * coping; a pier's cap) */
typedef struct EstWallPiece { double ax, az, bx, bz; float half, ix, iz, y0, y1; uint8_t pier, col; uint32_t seed; } EstWallPiece;
int  city_estate_walls(ChunkGen *g, int bi, EstWallPiece *out, int max);
int  city_yard_cut(const ChunkGen *g, int block, DVec2 (*q)[4], int max);
int  city_lane_gate_recs(ChunkGen *g, HouseGate *out, int max);   /* HM7b1a/c: the gated entries the chunk owns (world), to open */
/* ...and the ends of its rows' drives on the lot's edge (world), the crossovers' (city_block_crossovers) */
int  city_drive_mouths(ChunkGen *g, int block, DVec2 (*out)[2], uint8_t *court, int max);   /* court: 1 a lock-up court's (HM7b3) */
/* a block's drop kerbs with its houses' crossovers (out: MAX_FRAME_DROPS): what the street mesh cuts, collision, props and litter keep to */
int  city_chunk_block_drops(ChunkGen *g, int bi, DropKerb *out, int max);
Xf xf_save(const Mesh *m);
void xf_restore(Mesh *m, Xf t);
void xf_enter(Mesh *m, float ox, float oz, float c, float s);
void emit_box(Mesh *m, vec3 mn, vec3 mx, int faces, Mat mt, int uvmode);
Face face_local(float width);
void push_light(SkyLight **arr, uint32_t *n, uint32_t *cap, const SkyLight *L);
void sign_lights(Mesh *m, vec3 c, vec3 n, float area, Mat mt);
void push_flame(Mesh *m, vec3 c, float reach, float radius, uint32_t id);
void push_plume(Mesh *m, vec3 c, float radius, float rise, uint32_t seed, uint32_t kind);
/* A flare's fire: how high its gouts climb and how wide, from the flare's height (both the mesh's and the light table's). */
static inline float flare_reach(float h) { return h * 0.7f < 12.0f ? 12.0f : h * 0.7f > 90.0f ? 90.0f : h * 0.7f; }
void emit_face_panel(Mesh *m, const Face *f, float u0, float u1, float y0, float y1, float out, Mat mt);
uint8_t q_half(float metres);
void emit_emissive_box(Mesh *m, vec3 c, float half, uint8_t color, uint8_t mode, uint8_t phase);
void emit_beam(Mesh *m, vec3 a, vec3 b, float size, Mat mt);

/* mesh_building.c */
EdgeInfo edge_of(const BLoop *l, int k);
float enter_face(Mesh *m, const BLoop *l, int k);
FaceKey face_key(const BLoop *l, int k, int base);
int face_openings(const BGraph *g, const Behind *bh, int li, int k, float (*op)[3], int max);
int envelope_spans(const BGraph *g, const Behind *bh, const BLoop *l, int li, int k, float (*span)[2], uint8_t *lined, int max);
void emit_cap(Mesh *m, const BFoot *f, float y, int down, Mat mt);
/* stalls: the shop bays' stalls round it (chunk_gen_stalls): each of its own cuts its bay's opening (SF3) */
void emit_building(Mesh *m, const Building *b, const BGraph *g, const Interiors *in, const VendorSpot *stalls, int nstalls);
/* Are section s's upper floors open plan behind full-height glass (interior impostors)? */
int open_plan_section(const BGraph *g, const BSection *s);
/* What face k of such a section carries of the floor plate behind it: its depth in half metres, or, negative, a plate
 * whose floors are tiled, its size in the widths fk then holds (mesh_building.c). */
int plate_code(const BSection *s, const BLoop *l, int k, FaceKey *fk);
/* The stretches of a section's height whose floors are alike for its facades (EI9): their lifts' hall in one place, its banks' (hall:
 * OFFICE_HALL_CODE, 0 the plate's own), the core in one, and what they are (kind: facade_band.h). Each from y up to the next's, in the
 * building's frame; how many, 1 at least. */
#define FLOOR_BANDS 10
typedef struct FloorBand { float y; int hall, core; uint32_t kind; } FloorBand;
int floor_bands(const BGraph *g, int si, FloorBand out[FLOOR_BANDS]);
/* A plate code (plate_code) with the core in another place: a band's. */
static inline int plate_with_core(int plate, int core) { return plate < 0 ? -1 - (((-1 - plate) & 64) | core) : plate; }
/* Is (x, z) on the open roof of section si (not under anything standing on it)? */
int roof_free(const BGraph *g, int si, float x, float z, float clear);

/* mesh_relief.c */
/* MAT_TRIM params z's low bits (shadeTrim in shaders/city/facade.glsl). */
enum { TRIM_PIER = 0, TRIM_BEAM, TRIM_COPING, TRIM_MULLION };
/* Does section s stand behind relief (piers, beams, mullions and a coping)? */
int relief_on(const BGraph *g, const BSection *s);
/* How far in front of the glass a thing must stand to clear a building's relief (m; 0 for none). */
float relief_out(const BGraph *g);
/* Section si's relief, standing out from its faces in the current frame. */
void emit_relief(Mesh *m, const BGraph *g, int si);
/* The spans (u0, u1 along outer face k of section si) of the piers that reach the street, and how far they stand out. */
int relief_ground_piers(const BGraph *g, int si, int k, float (*span)[2], float *depth, int max);

/* mesh_lobby.c */
void interiors_plan(const Building *b, const BGraph *g, Interiors *in);
void interiors_free(Interiors *in);
const ILayout *interior_of(const Interiors *in, int si);
int behind_of(const Interiors *in, int si, Behind *bh);
Mat iframe(const Mesh *m, Mat mt);
int region_rects(const ILayout *L, int r, int wholeOnly, int16_t (*out)[4], int max);
int clip_half(const float (*in)[2], int n, float a, float b, float c, float (*out)[2]);
void emit_cap_minus(Mesh *m, const ILayout *L, const BLoop *outer, float vx0, float vz0, float vx1, float vz1, float y, int down, Mat mt);
void run_strip(const IWall *r, float t, float *x0, float *z0, float *x1, float *z1);
void emit_interior(Mesh *m, const BGraph *g, const ILayout *L);
void emit_interior_doors(Mesh *m, const BGraph *g, const ILayout *L);

/* mesh_doors.c */
void emit_auto_doors(Mesh *m, const BGraph *g, const ILayout *L);
/* EI5a: a lift of the lobby's that a tower's floors open on: door d's, if it is one (else false). In the building's frame: the middle of its
 * doors on the hall's wall, the way along the wall its call plate is, the way into its shaft; its hall (ILayout.core), the section whose floors it
 * opens on, which of that one's banks it is of and its place in that, and its leaves' key. */
typedef struct LobbyLiftAt { float c[2], a[2], n[2]; int core, sec, bank, k; uint32_t key; } LobbyLiftAt;
int  lobby_lift(const ILayout *L, int d, LobbyLiftAt *o);
void emit_lift_leaves(Mesh *m, const BGraph *g, const ILayout *L, const LobbyLiftAt *o);

/* mesh_planting.c */
void grow_plants(Mesh *m, Planting *pl);
void collect_plants(Mesh *m, const BGraph *g, const ILayout *L, Planting *pl);

/* mesh_arcology.c */
int arc_rects(const ALayout *A, uint32_t useMask, int blk, ARect *out, int max);
void emit_cap_holes(Mesh *m, const ALayout *A, const BLoop *outer, const ARect *holes, int nh, float y, int down, Mat mt);
void emit_arcology(Mesh *m, const BGraph *g, const ALayout *A);
void emit_arc_portals(Mesh *m, const BGraph *g, const ALayout *A);
void emit_arc_frontage(Mesh *m, const BGraph *g, const ALayout *A);
void emit_arc_terraces(Mesh *m, const BGraph *g, const ALayout *A);

/* mesh_industry.c */
/* A plant's lamps, in the building's frame: sodium lamps on its decks, frames
 * and racks, floodlights on masts and gantries, and its flares' fire. The
 * mesh draws them and the light tables (light_tiles.c) light with them. */
enum { ILAMP_SODIUM = 0, ILAMP_FLOOD, ILAMP_MAST, ILAMP_FLARE };
typedef struct ILamp { float x, y, z; int kind; float reach; uint32_t id; } ILamp;   /* reach, id: a flare's (ILAMP_FLARE) */
#define INDUSTRY_MAX_LAMPS 40
int industry_lamps(const BGraph *g, ILamp *out, int max);
/* A plant's fence, in the building's frame, as straight runs along the yard's
 * sides: stopped where a building stands on its line, the gate a run of its
 * own. u is the distance round the fence to (x0, z0), so the mesh carries on
 * round the corners. The mesh draws them and collision stops the walker at them. */
typedef struct FenceRun { float x0, z0, x1, z1, u; int gate; } FenceRun;
#define INDUSTRY_MAX_FENCE 32
int industry_fence(const BGraph *g, FenceRun *out, int max);
/* Everything of a plant or substation but its buildings' facades. */
void emit_industry(Mesh *m, const Building *b, const BGraph *g);

/* streets.c */
uint32_t lamp_fault(const Lamp *L);
void build_lamp(Mesh *m, const ChunkGen *g, const Lamp *L, uint32_t idx);
void build_roads(Mesh *m, const ChunkGen *g);
void build_blocks(Mesh *m, ChunkGen *g);
void build_vents(Mesh *m, const ChunkGen *g);

/* channels.c: the rivers' channels through the city (plan.h, PlanChannel,
 * PlanBridge). Heights over the city's ground. */
#define CHANNEL_PARAPET_W  0.3f   /* a parapet's thickness (m)... */
#define CHANNEL_PARAPET_H  1.0f   /* ...and its height over the sidewalk */
#define CHANNEL_DECK_DEPTH 1.2f   /* a deck from its sidewalks' top to its soffit (m) */
#define DECK_PV            16
/* A channel's wall, a b (world), `in` its normal into the channel (unit); a
 * bank's carries a parapet. */
typedef struct ChannelWall { DVec2 a, b, in; int bank; } ChannelWall;
/* A parapet along a b (world), standing out from the line by `out` (unit,
 * CHANNEL_PARAPET_W), from `base` up. */
typedef struct Parapet { DVec2 a, b, out; float base; } Parapet;
/* A piece of a bridge's deck: bridge k's span over one piece of channel (world, convex). */
typedef struct DeckPiece { int bridge, n; DVec2 v[DECK_PV]; } DeckPiece;
/* Where segment p0 p1 lies in convex v[n] grown by g (m): t in [*t0, *t1]
 * along it; 0 if nowhere. */
int  city_seg_in(DVec2 p0, DVec2 p1, const DVec2 *v, int n, double g, double *t0, double *t1);
int  city_channel_walls(const PlanArea *pa, ChannelWall *out, int max);
int  city_channel_parapets(const PlanArea *pa, const ChannelWall *w, int nw, Parapet *out, int max);
int  city_bridge_decks(const PlanArea *pa, DeckPiece *out, int max);
/* The walls, floors, parapets and decks, draped (the streets' mesh). */
void build_channels(Mesh *m, const ChunkGen *g);

/* road_bridges.c: the bridges of the roads between the settlements (plan.h,
 * PlanRoadBridge), out over the rivers and lakes. Heights are world Y. */
#define ROAD_DECK_STEP   40.0    /* a deck is drawn in pieces at most this long (m) */
#define ROAD_PIER_SPAN   40.0    /* the most a span runs between piers (m) */
#define ROAD_PARAPET_W   0.45f   /* a parapet's thickness (m)... */
#define ROAD_PARAPET_H   1.05f   /* ...and its height over the deck */
#define ROAD_DECK_MARK   8       /* a deck's asphalt: params.w is this plus the road's class (shaders/city/ground.glsl) */
/* A piece of a deck: its centre line a b (world), the normals (unit, to the
 * left) its edges stand out along at each end, by edge times wa / wb (mitred
 * at a point of the road); along the road from sa to sb, its surface ya to yb. */
typedef struct RoadDeck {
    DVec2   a, b, na, nb;
    double  sa, sb;
    float   ya, yb, wa, wb;
    float   half, edge;        /* the paved half-width; to the parapets' inner faces */
    int     road, bridge, cls;
    uint8_t first, last;       /* the deck's ends */
} RoadDeck;
/* The pieces any of which reaches into the rectangle (world), up to max; returns how many. */
int  city_road_decks(double x0, double z0, double x1, double z1, RoadDeck *out, int max);
/* The heights the decks over the rectangle and their piers reach (world Y); 0 if none is there. */
int  city_road_deck_range(double x0, double z0, double x1, double z1, float *lo, float *hi);
/* Each chunk draws the pieces whose middle lies in it, and the piers standing in it. */
void build_road_bridges(Mesh *m, const ChunkGen *g);

/* light_tiles.c */
void build_lights(Mesh *m, ChunkGen *g);
/* HM6a: a house's light into m's list (m->lsrc): NB_LIGHT_LAMP or NB_LIGHT_TUBE (along (ux, uz), len long), colour 6 warm or
 * 7 a red paper lantern (shaders/common.glsl isHomeLight), on by its unit's lamp byte (houseLampOn). */
void city_home_light(Mesh *m, int kind, float x, float y, float z, float ux, float uz, float len, int colour, uint8_t lampByte);
/* HM6b: an open shop front's light (a tube of white NB_WHITE_*, its hours code: house_surf.h HOUSE_AUX_HOURS) */
void city_shop_light(Mesh *m, float x, float y, float z, float ux, float uz, float len, int white, uint8_t hours, uint8_t seedByte);

/* cables.c */
void build_cables(Mesh *m, ChunkGen *g);
/* A city cable (chunk-local ends, its sag at its middle, its thickness), as thin beams that sway in the wind (cables.c) */
typedef struct Cable { vec3 a, b; float sag, thick; } Cable;
void emit_cable(Mesh *m, const Cable *c, Mat mt);
/* Whether a lamp could stand at q by road ri: on its pavement, off side streets and drop kerbs (lamps.c) */
int  city_lamp_site_ok(const PlanArea *pa, int ri, DVec2 q);
/* HM6c2 (home_lines.c): the suburbs' poles, lines and drops owned by chunk (cx, cz): near, the kit and the lines into the
 * houses' near layer; far, the poles' stand-ins into the base layer (counted in m->nhome) */
void city_home_lines(Mesh *m, int cx, int cz, int near);
/* ...and the poles standing in the chunk: their feet (world x, z) and radius */
int  city_home_poles(int cx, int cz, double (*xz)[3], int max);

/* props.c */
/* The models (models.h), standing on y = 0, centred, their fronts to +z; a
 * missing model's box is empty, and emitting it emits nothing. */
void    model_box(int pm, float mn[3], float mx[3]);
uint8_t model_material(int pm, int livery);   /* the PBR_* it wears as livery (models.h; its own if it has no such) */
/* Model pm in the current emission frame, its foot at `at`, its front turned to (fx, fz). */
void    emit_model(Mesh *m, int pm, vec3 at, float fx, float fz, Mat mt);
/* The pieces standing in [x0, x1) x [z0, z1), of what stands on the ground (PROPS_GROUND)
 * and on the walls (PROPS_WALLS). g must reach PROPS_*_PAD round the rectangle's chunk;
 * the rectangle may reach PROPS_REACH beyond it. */
#define PROPS_GROUND    1
#define PROPS_WALLS     2
#define PROPS_PLAN_PAD  30.0
#define PROPS_BUILD_PAD 4.0
#define PROPS_LAMP_PAD  4.0
#define PROPS_REACH     1.0
int     city_props(ChunkGen *g, double x0, double z0, double x1, double z1, int mask, Prop *out, int max);

/* vendor_sites.c */
/* The vendors' sites of the blocks that reach [x0, x1) x [z0, z1): those whose
 * middles lie in it (VSPOTS_OWNED), whose rectangles or ways reach into it
 * (VSPOTS_TOUCH), or all of them (VSPOTS_BLOCKS: what a source that keeps off
 * them must see, wherever the chunk asking is). g must hold the buildings of
 * every block that reaches the rectangle. */
enum { VSPOTS_OWNED = 0, VSPOTS_TOUCH, VSPOTS_BLOCKS };
int     city_vendor_spots(ChunkGen *g, double x0, double z0, double x1, double z1, int touch, VendorSpot *out, int max);
/* SF2: the lane vaults of the blocks reaching x0..x1, z0..z1 (whole; vendor_sites.h CityVault). */
int     city_vendor_vaults(ChunkGen *g, double x0, double z0, double x1, double z1, struct CityVault *out, int max);

/* SF5b: the arcologies' food halls (src/gen/arcology.h AHall) among g's buildings within reach (m) of its chunk: fn for
 * each, with its building, plan and floor (world Y). */
typedef void (*HallVisit)(void *ctx, const Building *b, const ALayout *A, float floorY, int hall);
void    city_halls(ChunkGen *g, double reach, HallVisit fn, void *ctx);
/* SF5b: hall h's bar k as its site (its seed and group as the site list gives them), and the hours its bar keeps
 * (its trade's, nb_hours: the hall's battens over it dim with them). */
void    city_hall_bar(const Building *b, const ALayout *A, int hall, int k, VendorSpot *out);
uint8_t city_hall_bar_hours(const VendorSpot *s);
/* SF5b: hall h's furniture (tables, fans, battens) standing in the chunk whose corner is (ox, oz): how many pieces,
 * their middle and how far they reach from it (world). A hall's furniture streams as a vendor body of its own in each
 * chunk holding some (after the chunk's bars, the halls ordered by their building's seed, then their number: the base
 * layer's list, mesh_vendor.c, and the body's build, vendor_kit.c, agree whatever buildings their ChunkGens hold). */
int     city_hall_in_chunk(const Building *b, const ALayout *A, int hall, double ox, double oz, double *mx, double *mz, float *r);
#define HALL_BODY_REACH 30.0f   /* a hall's body is wanted this much further out than a bar's (from its furniture's reach) */
static inline uint64_t city_hall_key(const Building *b, int hall) { return (uint64_t)b->seed << 8 | (uint64_t)(hall & 255); }
/* SF5b: the hours of hall h's batten k's second tube: the nearest bar's (none: always lit). */
uint8_t city_hall_batten_hours(const Building *b, const ALayout *A, int hall, int k);
/* A point and a direction of an arcology's frame, world. */
void    city_arc_world(const Building *b, const ALayout *A, float fx, float fz, double *wx, double *wz);
void    city_arc_dir(const Building *b, const ALayout *A, float dx, float dz, float *wx, float *wz);

/* mesh_vendor.c */
/* city_chunk_vendors for g's chunk; g must hold the buildings of every block that reaches it. */
int     city_vendors(ChunkGen *g, VendorVisit fn, void *ctx);
/* The vendors' shells (vendor_mesh's VL_SHELL; a canopy noodle bar's far shell, nb_shell) in the chunk's base layer. */
void    build_vendors(Mesh *m, ChunkGen *g);
/* vendor_kit.c: a noodle bar's body or far shell (far: KIT_AUX_FAR), baked, in the vendor's frame, into m as
 * MAT_KIT triangles (src/core/common.h). */
/* far: 0 the near body; 1 its far shell, dropped while body idx of the chunk is resident (SF2); 2 a far shell
 * always drawn (a vendor past VENDOR_BODIES_MAX) */
void    vendor_emit_body(Mesh *m, const VendorSpot *s, const Vendor *v, const PmMesh *pm, int far, int refine, int idx);
uint32_t vendor_kit_flags(const Vendor *v);
uint8_t  vendor_hours(const Vendor *v);   /* SF4: its hours code (nb_hours) */
/* light_tiles.c: a noodle bar's lights (nb_lights, NB6) into g's list for build_lights, chunk-local in m. */
void    vendor_lights(ChunkGen *g, const Mesh *m, const VendorSpot *s, const Vendor *v);
void    vendor_light_list(ChunkGen *g, const Mesh *m, const VendorSpot *s, const NbLight *L, int n, uint8_t hours);
/* SF2: kit geometry of no vendor's (a lane vault's) into the base layer, in s's frame: flags as a vendor's
 * (wear, finish) */
void    vendor_emit_kit(Mesh *m, const VendorSpot *s, const PmMesh *pm, uint32_t flags, uint32_t seed);
