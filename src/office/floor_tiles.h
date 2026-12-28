#pragma once
#include "floor_gen.h"
#define OT_TYPES_ONLY
#include "tile_rules.h"
#undef OT_TYPES_ONLY

/* Whole office floors, assembled from the catalogue's modules as tiles (docs/explorable-interiors-target.md,
 * "The tiled floor"). tile_rules.h says which tile lies where, for the CPU and the GPU alike; this plans the
 * modules, builds the rules' table of pieces from them, and lays a floor's tiles out in the plate's frame, for
 * the explorable floor and the tests.
 *
 * The plate's frame: vertex 0 at the origin, face 0 along +x, z into the building, metres. A module's points
 * go to it by scaling and turning about its tile, so its rects stay rects. */

/* Reads the catalogue and plans every module a tile can show, once. False, with the reason on stderr, if a
 * module doesn't plan or a ring's class lacks a kind of tile. */
bool floor_tiles_load(const char *assets);
const FloorPlan *floor_tiles_plan(int module);   /* NULL: no tile shows it */
/* The rules' table, as the GPU is given it: the pieces, and each slot's first and count (OT_SLOTS pairs). */
const OtPiece *floor_tiles_pieces(int *count);
const int     *floor_tiles_slots(void);

/* tile_rules.h, compiled for the CPU. uq: 1/256 m along the face. */
OtPlate office_plan(uint32_t seed, int section, int a16, int b16, int cut16, int core);
OtPlate office_plan_hall(OtPlate p, int hall);   /* with its lifts' hall there (OFFICE_HALL_CODE) */
bool    office_open(const OtPlate *p, int floorIdx);
int     office_state(const OtPlate *p, int floorIdx, uint32_t c0, uint32_t c1, uint32_t c2);
int     office_tile_state(const OtPlate *p, int floorIdx, const OtTile *t, int state);
OtTile  office_tile_at(const OtPlate *p, int floorIdx, int face, int uq);
int     office_ring16(int cls);
OtTile  office_tile_onward(const OtPlate *p, int floorIdx, int face, float at, float v);   /* the one a ray goes into (otOnward) */
OtRun   office_run(const OtPlate *p, int face);
bool    office_party_at(const OtPlate *p, int face, float u);   /* is the building's next part behind a wall there (u: m along the face)? */
int     office_class(const OtPlate *p, int face);   /* the ring behind a face */
/* How far a corner tile's bake must reach along x and z: the tile, dx by dz, and the widest aisles its runs leave beside it (m). */
void    office_corner_box(float dx, float dz, float box[2]);
/* A module that repeats is cut into tiles where nothing stands: down the middle of the lane beside its column line i. */
float   floor_lane(const FloorPlan *P, int i);

/* A section's outline (the building generator's winding: each face's inside on the side its next one runs to),
 * as a plate: a rectangle, its corners square or cut alike. vertex0: where the plate's frame has its origin and
 * axes in the outline's. core: where the section's core stands (BSection.core). reject OT_R_SHAPE, cls -1, if it is neither. */
/* What a facade of a plate carries (floor_plate.h), read back): for the tests, which hold the shader's reading against office_plate's. */
/* A facade of any shape (otSite: code as OfficeSite's, uq 1/256 m along it), and its part's plate, planned. */
OtFace office_site_face(int code, int extra, int own, int next, int prev, bool square, int k, int uq);
OtPlate office_site_plan(uint32_t seed, int section, const OtFace *f);
OtFace  office_face(int own, int next, int prev, bool square, bool diag, int k);
typedef struct OfficePlace { float ox, oz, ex, ez, nx, nz; int face0; } OfficePlace;   /* face0: the outline's face that is the plate's 0 */
OtPlate office_plate(uint32_t seed, int section, const float *x, const float *z, int n, int core, int hall, OfficePlace *place);   /* hall: OFFICE_HALL_CODE of these floors' lifts, 0 the plate's own */

/* Any section's outline as the plates its floors are laid out on: one, or one for each part of a building that is no rectangle, a wall between
 * them (tile_rules.h: otSite). hx, hz: its courtyard's (nh 0: none). f: the plate as the first facade that sees it has it. Returns how many, 0 if the shape
 * won't do, -1 if two facades disagree on one; *apart: how far (m) any two put one's frame from each other. A plate may still have no tiles (p.cls < 0). */
typedef struct OfficeSection { OtFace f; OtPlate p; OfficePlace place; } OfficeSection;
#define OFFICE_MAX_PARTS 12
int office_parts(uint32_t seed, int section, const float *x, const float *z, int n, const float *hx, const float *hz, int nh, int core, OfficeSection *out, int max, float *apart);

/* A tile laid on its floor: module to plate by x = px + ax * mx + bx * mz, z = pz + az * mx + bz * mz. */
typedef struct OfficeTile {
    OtTile t;                 /* as its own face sees it (a corner's the face that starts there; a through tile's longf) */
    int    face, state;
    float  px, pz, ax, az, bx, bz;
} OfficeTile;

#define OFFICE_MAX_TILES  64
#define OFFICE_MAX_BLOCKS 24   /* (a tiled floor has 3 at most; one where lifts are changed all its walls: change_build.c) */
typedef struct OfficeBlock { float x0, z0, x1, z1; bool core; float top, ledge; } OfficeBlock;   /* solid, to the slab or (EI9c) up to `top`; core: the lifts'; ledge: its walls stand this far in from there higher up */
typedef struct OfficeFloor {
    OtPlate p;
    int     floorIdx, state;
    bool    open;
    float   a, b, cut;         /* the plate and the corners' cut, metres */
    float   d[4];              /* the ring's depth in from each face (its corner tiles', where the core stands against it) */
    OfficeTile  tile[OFFICE_MAX_TILES];   int ntile;
    OfficeBlock block[OFFICE_MAX_BLOCKS]; int nblock;
    float   hallX, hallZ;      /* where the lifts let you out */
} OfficeFloor;

/* Lays out a floor of a planned plate (p->cls >= 0), its lights in a state (LIGHTS_*). */
void office_floor(const OtPlate *p, int floorIdx, int state, OfficeFloor *out);
void office_to_plate(const OfficeTile *t, float mx, float mz, float *x, float *z);
/* A module's rect on the plate, x0 < x1 and z0 < z1. */
FloorRect office_rect(const OfficeTile *t, float x0, float z0, float x1, float z1);
/* Does module item it stand on this tile, rather than past its ends or on the walls the floor's blocks are? Its
 * place in the module moves by whole widths (*shift, metres) into the tile's stretch. */
bool office_item_on(const OfficeTile *t, const FloorItem *it, float *shift);
/* Does the tile own this point of the plate? */
bool office_owns(const OfficeFloor *f, const OfficeTile *t, float x, float z);

/* Everything a floor must be, whatever its tiles: each point of it one tile's, from every face that sees it; no two
 * tiles' things in each other's way; aisles 0.8 m wide all round, and every seat, door and room reached from the
 * lifts. The reason goes to why, its kind to *tag (OV_*). mask (may be NULL): 5 cm cells, x first, floor(20 a) by
 * floor(20 b): 0 free but not reached, 1 taken, 2 reached. */
enum { OV_OK = 0, OV_OWNER, OV_FACES, OV_OVERLAP, OV_CUT, OV_AISLE, OV_REACH, OV_DESKS, OV_COUNT };
extern const char *const OFFICE_VALID_NAMES[OV_COUNT];
bool office_validate(const OfficeFloor *f, int *tag, char *why, int whySize, uint8_t *mask);
int  office_desks(const OfficeFloor *f);
float office_drum_clear(const OfficeFloor *f, float x, float z);
float office_ring_area(const OfficeFloor *f);   /* the floor round the blocks, m2 */
