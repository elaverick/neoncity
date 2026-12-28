#pragma once
#include "vkcore.h"
#include "mathlib.h"
#include "floor_probes.h"
#include "facade_band.h"

/* Frustum-filling chunk streamer.
 *
 * Each frame the set of chunks that intersect the view frustum (out to
 * VIEW_DISTANCE), plus a small ring around the player, is computed. Missing
 * chunks are generated nearest-first on worker threads; because generation is
 * a pure function of chunk coordinates, evicted chunks are simply rebuilt
 * identically when they come back into view. Office lobbies are a second,
 * near-only layer of chunks (city_build_interiors), wanted within
 * INTERIOR_DISTANCE. */

typedef struct ChunkSystem ChunkSystem;

typedef struct ChunkStats {
    int resident, queued, ready, drawnChunks, drawCalls, pagesUsed, pagesTotal, uploadsThisFrame;
    int blas, instances, blasMB;   /* ray-traced shadows: bottom-level structures, TLAS instances, arena use */
    int blasBuilds;                /* bottom-level structures built since the start */
    int relights;                  /* HM6a: base tables built again with their houses' lamps, since the start */
    int inViewMissing;             /* chunks in view within 700 m not resident yet: proxies stand in for them */
    int viewWaiting;               /* EI5b: parts of chunks in view within 700 m, whatever the layer, not resident yet though the pool has room for them; */
    int farDrawn;                  /* EI9d: change floors drawn as the city sees them */
    int farInCar;                  /* ...of them with the walker in a lift's shut car, since the start: none may be, it would stand in the car's way */
    bool viewAhead;                /* that view is a rider's to come (ChunksLift.ahead) */
    int castersWaiting;            /* and the chunks within the shadows' range, and the kit's modules, whose structures wait for the frame's build budget */
    float reach;                   /* m: chunks are built only this near, the pool being full (0: everywhere) */
    int pagesHomes, homesResident; /* HM11: the pages the homes layers' parts hold, and how many are resident */
    int pagesBase;                 /* ...and the base layers' (the houses' far shells among them) */
} ChunkStats;

/* The chunks whose lamps light the land round the camera this frame (after
 * chunks_update; shaders/terrain/land_lights.glsl): a LAND_GRID x LAND_GRID
 * grid of chunk cells from cell0 (world chunk coordinates; corner, its
 * camera-relative x, z), each cell's chunk record (-1: none), rows of z, and
 * the camera-relative x0, z0, x1, z1 its table's lights stand in (x0 > x1
 * where there is none). */
typedef struct LandLights {
    int32_t cell0[2];
    float   corner[2];
    int32_t cell[LAND_GRID * LAND_GRID];
    float   rect[LAND_GRID * LAND_GRID][4];
} LandLights;

ChunkSystem *chunks_create(VkCore *vk);
void         chunks_destroy(ChunkSystem *cs);
/* --vendor-debug / F7: the workers print each vendor layer (the noodle bars' near bodies) they build, and its time. */
void         chunks_set_vendor_log(bool on);

/* The frame (TerrainFrame) the chunks are built in: the active one. On a
 * change of lineage every chunk built in the old one is dropped and streamed
 * again. */
struct TerrainFrame;
void         chunks_set_frame(ChunkSystem *cs, const struct TerrainFrame *f);
/* cam: world-space camera position (double precision). viewProj is camera-relative. */
void         chunks_update(ChunkSystem *cs, VkCommandBuffer cmd, int slot, uint64_t frameIndex,
                           const double cam[3], const mat4 *viewProj);
void         chunks_draw(ChunkSystem *cs, VkCommandBuffer cmd, int slot);
/* The lobby plants' layer, drawn with a pipeline that does not cull back faces. */
void         chunks_draw_plants(ChunkSystem *cs, VkCommandBuffer cmd, int slot);
/* The depth prepass (ray-traced shadows): the view's chunks near enough to receive shadows (SHADOW_FAR). */
void         chunks_draw_prepass(ChunkSystem *cs, VkCommandBuffer cmd, int slot);
/* The vendors' kit (kit_gpu.c): this frame's instanced draws, with the kit pipeline (or its prepass one) bound. */
void         chunks_draw_kit(ChunkSystem *cs, VkCommandBuffer cmd, int slot);
void         chunks_draw_kit_glass(ChunkSystem *cs, VkCommandBuffer cmd, int slot);
/* Kit instances of no chunk's making (the car, src/app/vehicles.c), set each frame before chunks_update: their
 * transforms (KitInst.xf) chunk-local to chunk (cx, cz), drawn with that chunk's ground while it is resident. */
#define CHUNKS_LOOSE_GROUPS 8
struct KitInst;
void         chunks_clear_loose_kit(ChunkSystem *cs);
void         chunks_add_loose_kit(ChunkSystem *cs, int cx, int cz, const struct KitInst *inst, uint32_t n);
struct KitGpu *chunks_kit(ChunkSystem *cs);
/* The office floor being explored (src/app/office_floor.c; explorable interiors EI4a), set each frame before chunks_update,
 * or NULL for none: its kit, chunk-local to chunk (cx, cz) and drawn whether that chunk is or not, within mn..mx; and its own
 * light table (shaders/office_light.glsl), four words a record, copied to the GPU whenever version changes. A chunk record of
 * its own points at it (origin.w 1). Its instances stand in the TLAS under RT_MASK_OFFICE. The arrays are the caller's, and
 * stand until the next call. */
#define OFFICE_LIGHT_RECS 32768   /* a table at most */
typedef struct ChunksOffice {
    int                   cx, cz;
    const struct KitInst *inst;
    uint32_t              ninst;
    const uint32_t       *recs;
    uint32_t              nrecs, version;
    float                 mn[3], mx[3];
    bool                  inside;   /* EI4b: the eye is on it: the city is seen by its portals only, their corners in order round each */
    bool                  coming;   /* EI5b: a lift is on its way to it: its table goes to the GPU, and nothing of it is drawn or casts yet */
    int                   nportal;
    float                 portal[16][4][3];
    uint32_t              tower;    /* EI6: its building's seed */
    const struct ProbeBox *probes;  /* EI7a: where its light probes stand (src/office/floor_probes.h); NULL: it has none */
    uint32_t              pose;     /* another number once any of its parts stands elsewhere: a lift's doors */
    uint32_t              hash;     /* the floor's: its finishes (src/core/office_finish.h) */
    float                 room[4];  /* the closed room put on it to be tried (office_test_room), on its plate; all 0: none */
} ChunksOffice;
void         chunks_set_office(ChunkSystem *cs, const ChunksOffice *o);
/* EI9d: the floors where tall towers' lifts are changed, as the city sees them by their windows (src/app/office_floor.c), set each frame like
 * the floor: drawn if in view, by a record of their own each (origin.w 2: no shadow rays, no probes, seen through the building's glass),
 * and in no ray's way. Each has a table's place in the light buffer (slot), written when its version changes: whoever gives a slot to another
 * floor must have left it unused for CHUNKS_FAR_REST frames. */
#define CHANGE_LIGHT_RECS 2048
#define CHUNKS_FAR_REST 4
typedef struct ChunksFar {
    int                   cx, cz, slot;
    const struct KitInst *inst;
    uint32_t              ninst;
    const uint32_t       *recs;
    uint32_t              nrecs, version;   /* (never 0) */
    float                 mn[3], mx[3];
} ChunksFar;
void         chunks_set_far(ChunkSystem *cs, const ChunksFar *v, int n);
/* EI5a: the lifts' cars (src/app/lifts.c), set each frame like the floor, or NULL: a record and a light table of their own, the
 * same shading and the same rays, all of it `rise` metres over where inst has it. So a car on its way moves by that alone, and
 * neither its lights nor its grain are worked out again. shut: the eye is in one with its doors shut, and none of the city's
 * chunks is seen. ahead (EI5b): it is on its way, and while it is shut the city is streamed for the eye as it will be when the
 * doors open: at `eye`, looking along dir (x and z), on an office floor (high) or in the street's lobby. */
#define LIFT_LIGHT_RECS 256
typedef struct ChunksLift {
    int                   cx, cz;
    const struct KitInst *inst;
    uint32_t              ninst;
    const uint32_t       *recs;
    uint32_t              nrecs, version;
    float                 rise;
    bool                  shut;
    bool                  ahead, high;
    double                eye[3];
    float                 dir[2], fovY;
    int                   ncar;     /* EI7a: the cars among inst: which lift's each is, and where its light probes stand, as inst has it */
    uint32_t              car[2];
    ProbeBox              probes[2];
} ChunksLift;
void         chunks_set_lift(ChunkSystem *cs, const ChunksLift *l);
/* This frame's, once chunks_update has it in view (else NULL), and its chunk record. */
const ChunksOffice *chunks_office(const ChunkSystem *cs, int *rec);
const ChunksLift   *chunks_lift_set(const ChunkSystem *cs);
/* The floor set, in view or not, a lift still on its way to it or not (NULL: none). */
const ChunksOffice *chunks_office_set(const ChunkSystem *cs);
/* EI7b: where the light tables of the floor set and of the lifts' cars are this frame in the light buffer, in records, after chunks_update;
 * -1: there is none. */
int          chunks_office_table(const ChunkSystem *cs);
int          chunks_lift_table(const ChunkSystem *cs);
/* The resident chunks' city layers within `reach` metres of another eye than the frame's and in its view, for the outside cube
 * (outside_gpu.c), after chunks_update: their records (relative to that eye) in a buffer of their own, chunks_outside_buffer, and
 * their draws, the city pipeline's. Returns how many. chunks_outside_drew: whether chunk (cx, cz) is among them. */
int          chunks_outside(ChunkSystem *cs, int slot, const double eye[3], const mat4 *viewProj, float reach);
bool         chunks_outside_drew(ChunkSystem *cs, int cx, int cz);
void         chunks_draw_outside(ChunkSystem *cs, VkCommandBuffer cmd, int slot);
VkBuffer     chunks_outside_buffer(ChunkSystem *cs, int slot, VkDeviceSize *size);
/* Draws resident chunks overlapping the shelter map square (SHELTER_RADIUS around the camera). */
void         chunks_draw_shelter(ChunkSystem *cs, VkCommandBuffer cmd, int slot);
VkBuffer     chunks_gpu_buffer(ChunkSystem *cs, int slot);
VkDeviceSize chunks_gpu_buffer_size(void);
VkBuffer     chunks_light_buffer(ChunkSystem *cs);   /* light tables of resident chunks (device local) */
VkDeviceSize chunks_light_buffer_size(void);
ChunkStats   chunks_stats(ChunkSystem *cs);
const LandLights *chunks_land_lights(const ChunkSystem *cs);
/* Whether this frame's view draws chunk (cx, cz)'s city layer (after
 * chunks_update): the distant proxies leave out the buildings of such a chunk. True
 * of one too that nothing could be seen of: behind a room's walls, or from a lift with its doors shut. */
bool         chunks_drawn(ChunkSystem *cs, int cx, int cz);
/* Acceleration structures for ray-traced shadows (src/render/rt.c); NULL without ray queries. */
struct Rt   *chunks_rt(ChunkSystem *cs);
/* Sky lights (src/core/common.h) of resident chunks around the camera, camera-relative and gridded. */
void         chunks_sky_lights(ChunkSystem *cs, const double cam[3], SkyGrid *out);
/* Flares' fire (src/core/common.h) of resident chunks, the FLAME_MAX nearest within FLAME_RANGE,
 * camera-relative; returns how many. */
uint32_t     chunks_flames(ChunkSystem *cs, const double cam[3], FlameSet *out);
/* Plumes (src/core/common.h) of resident chunks: the PLUME_STACKS stacks' nearest within PLUME_RANGE
 * and the PLUME_VENTS manholes' within VENT_RANGE, camera-relative and farthest first; returns how many. */
uint32_t     chunks_plumes(ChunkSystem *cs, const double cam[3], PlumeSet *out);
/* The city's grass round the camera for the blades (src/render/grass_gpu.c), after chunks_update: of the
 * chunks this frame draws, their grass patches within radius, as GrassCityPatchGPU records (at most
 * maxPat) of GrassCityTriGPU triangles (at most maxTri; *ntri of them); returns the records. */
struct GrassCityPatchGPU;
struct GrassCityTriGPU;
uint32_t     chunks_city_grass(ChunkSystem *cs, const double cam[3], double radius, struct GrassCityPatchGPU *pat, uint32_t maxPat,
                              struct GrassCityTriGPU *tri, uint32_t maxTri, uint32_t *ntri);
