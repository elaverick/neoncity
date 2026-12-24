#pragma once
#include "common.h"
#include "floor_gen.h"

/* The office floors' shared generator (docs/Neoncity-Explorable-Interiors-Roadmap.md, stage 1): the
 * floor planner (floor_gen.c), the kit of parts it is built from (kit.c, furniture.c) and the scene
 * a plan becomes (floor_scene.c). The interior baker (tools/interior_bake) and the game link the same
 * code, built without /fp:fast so both plan every module to the bit; the game never runs the baker.
 *
 * A scene is what the kit emits: meshes, materials, instances and lights in a module's frame
 * (shaders/city/impostor.glsl): x along the wall, y up, z into the building, the near glass at z = 0.
 * The baker path traces it; the game will build its explorable floors from the same plans. */

/* Instance flags (shaders/interior/bake_scene.glsl). BF_OPEN: every surface a thin shell. BF_LEAKY: a
 * mesh that is nearly closed, counted as a solid by capture.comp, but what it leaves open ends at
 * its bounds, not at the far side of the building. */
enum { BF_GLASS = 1, BF_OPEN = 2, BF_EMITTER = 4, BF_LEAKY = 8 };
enum { MOD_THROUGH = 0, MOD_CORE, MOD_CORNER };
/* The sides a tile of a whole floor is looked into by (docs/explorable-interiors-target.md, "Drawn from tiles"): its glass
 * (z = 0); its left end (x = 0) and its right (x = W), by which a ray comes in from the tile beside it; and its back. A
 * corner's left is its other glass, and its right and back are the ends by which a ray comes in from the ring. A through
 * module's back is its far glass; an edge tile's is the core's wall, so it has none. */
enum { SIDE_FRONT = 0, SIDE_LEFT, SIDE_RIGHT, SIDE_BACK, SIDE_COUNT };

typedef struct BakeMesh { uint32_t firstIndex, indexCount, baseVertex, vertexCount; float mn[3], mx[3]; uint32_t attrs; } BakeMesh;   /* attrs: it has normals and UVs */
/* albedo[3]: roughness; emission[3]: metallic; surface: a dielectric's F0 (0: no specular lobe), clearcoat, its roughness, GROUP_*;
 * tex: its texture layers (-1: none): colour and how an emitter looks in the colour array, metal-roughness and normal in the
 * data array: { colour, orm, normal, look }; tile[0]: metres a tile of box mapping (0: the mesh's UVs) */
typedef struct BakeMat { float albedo[4], emission[4], surface[4]; int32_t tex[4]; float tile[4]; } BakeMat;
/* A texture of the scene's, its encoded file held until the GPU loads it. */
typedef struct BakeImage { uint8_t *bytes; size_t size; bool colour; char name[64]; } BakeImage;
typedef struct BakeInst { uint32_t mesh, mat, flags; float xf[12]; } BakeInst;   /* xf: 3x4, row-major */
typedef struct BakeLight { float pos[4], power[4]; } BakeLight;                /* points emitting downwards */

/* Which emitters a material belongs to: surface[3] */
enum { GROUP_INTERIOR = 0, GROUP_SCREEN = 1 };

/* A module's light state (docs/interior-impostors.md, section 3): the suffix a scene's name takes. */
extern const char *const LIGHT_STATE_SUFFIX[LIGHTS_COUNT];

typedef struct Scene {
    char  name[32];
    int   type;              /* MOD_* */
    int   state;             /* LIGHTS_* */
    float W, H, D;           /* module width, floor to floor, depth (to the far glass, or through the core wall) */
    float ceilY;             /* the exposed slab's underside */
    float sill, head;        /* the glass opening */
    float period;            /* W for a module that repeats along x, 0 for a corner */
    float xmin, xmax;        /* the building's extent across: a corner's side glass */
    float outside[3];        /* radiance seen out of the far glass */
    float ambient;
    int   sealed;            /* a test box: paths never leave by glass planes */
    int   bays;              /* the module's width in facade bays */
    float bayW;              /* metres */
    float view[3];           /* a generated floor's place for a still: x, z, yaw (degrees) */
    int   tile;              /* FT_* (floor_gen.h): a tile of a ring, captured side by side with its neighbours left out */
    float box[2];            /* a corner tile's extent along x and z, the widest aisles beyond it included */
    bool  rings;             /* whole floors are tiled with it (FloorEntry.rings), and if it is no tile itself: */
    float lane;              /* where along x it is cut into tiles (floor_lane), */
    int   mullion;           /* and the near glass's mullions' material, until they are up (else -1) */
    int   side;              /* SIDE_*: which way a capture of it looks (scene_side), and what it looks into: */
    float sideW, sideD;      /* the width of that side, and the depth behind it */
    float sideAt;            /* where its plane is: along x (left, right) or z */
    char  floorInfo[160];    /* a generated floor's inputs, for its sidecar */
    uint64_t inputHash;      /* for its sidecar (scene_input_hash; 0: none) */

    float    *verts;  uint32_t nverts, capVerts;   /* xyz */
    float    *attrs;  uint32_t capAttrs;           /* a normal and a UV per vertex (zero: the triangle's own normal) */
    BakeImage *images; int nimages, capImages;
    int ncolour, ndata;      /* layers in each texture array */
    uint32_t *idx;    uint32_t nidx, capIdx;
    BakeMesh  *meshes; int nmeshes, capMeshes;
    BakeMat   *mats;   int nmats, capMats;
    BakeInst  *insts;  int ninsts, capInsts;
    BakeLight *lights; int nlights, capLights;
    int cube;                /* the unit cube every box instances */
} Scene;

void scene_free(Scene *s);
/* Turns the captures of a module of whole floors' to a side. False if it isn't looked into that way. */
bool scene_side(Scene *s, int side);
/* Is it captured as a tile is, alone, through any of its sides? A module drawn whole too is captured from its front as that. */
static inline bool scene_tiled(const Scene *s) { return s->tile != FT_NONE || s->side != SIDE_FRONT; }
/* Is this side looked through as glass, or an end a ray comes in by from the next tile? */
bool scene_glass(const Scene *s, int side);
/* A hash of the geometry and materials a bake sees. */
uint64_t scene_hash(const Scene *s);
/* Scenes built by hand (test.c): an empty scene with the unit cube, a material, and a box of it. */
void scene_begin(Scene *s, const char *name);
int  scene_material(Scene *s, const float albedo[3], const float emission[3], float rough, float metal, float f0,
                    float coat, float coatRough);
void scene_box(Scene *s, int mat, uint32_t flags, float x0, float y0, float z0, float x1, float y1, float z1);
