#pragma once
#include "floor_tiles.h"
#include "models.h"

/* An office floor as things to draw, light and walk round (explorable interiors EI4a;
 * docs/explorable-interiors-target.md, "The floor in the game"): what floor_scene.c makes of one module for a bake,
 * made of a whole floor's tiles (floor_tiles.h) for the game, from the same plans and by the same numbers.
 * interior_bake --parts holds the two against each other, module by module.
 *
 * It knows nothing of the city or the GPU. Its frame is the plate's (floor_tiles.h: x along face 0, z in) with y in
 * metres over the slab; src/app/office_floor.c stands it in its tower. Everything is a module of the instanced kit
 * (src/gen/pmodel.h PMK_O_*).
 *
 * Heights: what hangs from the ceiling is fitted to the building's, as the impostor's is; what stands on the floor, and
 * the doors, keep their own. A tile is stretched along its wall to fill its place (-10% to +8%) and so is what was
 * stretched to its plan (desks, partitions, cabinets, tables, glass); a chair, a lamp or a sofa only moves.
 *
 * Hands: the plate's frame is left-handed in the world (seen from outside, x runs right, y up and z away), so a tile
 * laid down unmirrored shows its pieces the wrong way round. What has no text is left so, a mirrored instance that
 * matches the impostor exactly; what has text, or a plain left and right (OK_PRINT), is turned the right way round where it
 * stands (the user, 2026-12-24). */

/* How a part was laid: with its tile's stretch, without it, or without it and never mirrored in the world. */
enum { OK_FIT = 0, OK_RIGID, OK_PRINT };
/* What may come of it (the doc's stage 7): part of the room, or a thing someone could use, move or work. Nothing is
 * done with it yet. */
enum { OU_STATIC = 0, OU_USE };

typedef struct OfficePart {
    float    xf[12];         /* the module's frame to the floor's, rows */
    uint16_t module;         /* PMK_O_* */
    uint8_t  part;           /* its look, print, finish or temperature (pmodel.h OFFICE_*) */
    uint8_t  lit, laid, use; /* 1 a light that is on; OK_*; OU_* */
    uint32_t id;             /* the tile's key, the item and the piece of it: the same whenever the floor is built */
} OfficePart;

/* A light: a strip of metres `len` along `along`, or a small one (len 0). lumens: all it gives, by its faces. */
enum { OL_PENDANT = 0,       /* down, and 0.4 as much again up */
       OL_PANEL,             /* a hung panel, 1.2 m square, down */
       OL_LAMP,              /* a desk lamp's little panel, down */
       OL_ORB,               /* all round */
       OL_COVE_UP,           /* along the top of a partition or a feature wall, up */
       OL_COVE,              /* along a wall, out of it (`out`), up and down */
       OL_STRIP,             /* under a desk's top, down */
       OL_SCREEN,            /* a computer's, out along `out` */
       OL_COUNT };
typedef struct OfficeLight {
    int   kind, kelvin;      /* kelvin: 0 2700 K, 1 3000, 2 4000, 3 6500 (pmodel.h) */
    float p[3], along[2], out[2], len, lumens;
    uint32_t id;             /* the part it shines from */
} OfficeLight;

/* What the walker can't pass: a rectangle about (x, z), hx along (c, s) and hz across it. */
typedef struct OfficeSolid { float x, z, hx, hz, c, s; uint32_t id; } OfficeSolid;

/* The models' boxes in their own frames (models.h OP_*), the sofa's, and the middles of what lights up in a computer and a
 * lamp. */
typedef struct OfficeBounds { float mn[OP_COUNT][3], mx[OP_COUNT][3], sofa[2][3], screen[3], glow[3]; } OfficeBounds;
/* Reads them from the loaded models (model_get). False if one is missing. */
bool office_bounds_read(OfficeBounds *b, const Model *(*get)(int pm));

typedef struct OfficeBuild {
    OfficePart  *part;  int npart, cpart;
    OfficeLight *light; int nlight, clight;
    OfficeSolid *solid; int nsolid, csolid;
    float ceil;              /* the slab's underside over the floor */
    float top;               /* what is seen overhead: that, or a suspended ceiling's tiles */
} OfficeBuild;

/* What the whole of a floor is finished with (src/core/office_finish.h): a suspended ceiling of tiles, or the slab and its services; carpet, or polished concrete. */
typedef struct OfficeFinish { bool tiles, carpet; } OfficeFinish;
/* Builds a floor (office_floor), floorH from slab to slab. leftHanded: whether the plate's frame is so in the world (it is). */
void office_build(const OfficeFloor *f, float floorH, bool leftHanded, OfficeFinish finish, const OfficeBounds *b, OfficeBuild *out);
/* One module alone, in its own frame at its own height, its lights in a state: what floor_scene.c makes of it, but for what
 * the floor supplies (the slabs, the core and the building's glass). For the check against it. */
void office_build_module(const FloorPlan *P, int state, const OfficeBounds *b, OfficeBuild *out);
void office_build_free(OfficeBuild *o);

/* Pushes a circle at (*x, *z) out of the solids and back inside the glass (r clear of it). */
void office_push(const OfficeFloor *f, const OfficeBuild *o, float r, float *x, float *z);

/* How the plate stands in the frame its lights are given in (the game's: a chunk's): its origin, and the way its x and z run
 * there (x and z of each). */
typedef struct OfficeStand { float x, y, z, xx, xz, zx, zz; } OfficeStand;
/* The floor's light table (floor_light.c, shaders/office_light.glsl): into recs, four words each, at most max of them; how
 * many, or 0 if they don't fit. dim: how far its own lights are on; hash: the floor's, for its screens' colour. */
uint32_t office_light_table(const OfficeFloor *f, const OfficeBuild *o, const OfficeStand *at, float dim, uint32_t hash, uint32_t *recs, uint32_t max);
