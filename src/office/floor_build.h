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
    uint8_t  film;           /* a window's privacy film: how far up it, of 255 */
    uint8_t  leaf;           /* EI5a: a lift's landing leaf: 1 + the lift << 1 | which side of its opening's middle it slides to (0 -u, 1 +u). EI9c: or
                              * OFFICE_HUNG | the door it is a piece of (OfficeHinge) */
    uint8_t  mark;           /* a sign's (PMK_O_SIGN): what it says, SIGN_* | its arrow << 3; part and film: the floors, from and to. Stone cladding's
                              * (OFFICE_PLAIN_CLAD): where its panels' joints fall along the plate's z, 256ths of a panel, and film: along x */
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

/* A lift's doors on the floor (EI5a; src/core/lift_shape.h): the middle of the opening on the core's face, the way into the
 * shaft and the way its call plate is from it along the wall, on the plate. open: the wall is cut there, so that a car can stand
 * behind it; else (the core is too shallow) its doors are only drawn. */
typedef struct OfficeLift { float x, z, vx, vz, ux, uz; int block; bool open; } OfficeLift;
#define OFFICE_MAX_LIFTS 16
/* A door that opens (EI9c): its leaf hangs at (x, z) on the plate and runs len along (ax, az) when it is shut, which its parts are placed as; open, it has
 * turned by `turn` (radians: gates.h gate_turn, in the plate's frame). */
typedef struct OfficeHinge { float x, z, ax, az, len, turn; } OfficeHinge;
#define OFFICE_HUNG 0x80
#define OFFICE_MAX_DOORS 4
/* The lifts of a laid out floor, in no order of their own: how many. */
int office_lifts(const OfficeFloor *f, OfficeLift out[OFFICE_MAX_LIFTS]);

typedef struct OfficeBuild {
    OfficePart  *part;  int npart, cpart;
    OfficeLight *light; int nlight, clight;
    OfficeSolid *solid; int nsolid, csolid;
    float ceil;              /* the slab's underside over the floor */
    float top;               /* what is seen overhead: that, or a suspended ceiling's tiles */
    OfficeLift lift[OFFICE_MAX_LIFTS]; int nlift;
    float sill, head;        /* the windows' foot and head over the slab (0 and ceil without a shell) */
    float storey, lowHead;   /* EI9c: a floor two storeys high: where the upper one begins, and the lower one's windows' head. 0: it is one */
    OfficeHinge door[OFFICE_MAX_DOORS]; int ndoor;
} OfficeBuild;

/* What the whole of a floor is finished with (src/core/office_finish.h): a suspended ceiling of tiles, or the slab and its services; carpet, or polished concrete. */
typedef struct OfficeFinish { bool tiles, carpet; } OfficeFinish;

/* The facade from inside (EI4b): the windows its tower's faces show at this floor (shaders/city/facade.glsl shadeFacade), so that a
 * bay's glass, its bars, its film and its blind stand where they do from the street. */
typedef struct OfficeShell {
    bool     ribbon;          /* a strip of windows over a spandrel, else a curtain wall from near the floor */
    float    bay;             /* a bay before it is stretched to its face (bgen_bay_width), m */
    float    winW, sill, head;   /* a window's width, of its bay's; its foot and head, of the floor's height */
    int      tint;            /* 0 clear, 1 blue, 2 grey, 3 bronze (office.glsl OFFICE_TINTED) */
    bool     lights;          /* its bays are glazed in several lights (reliefLights) */
    uint32_t seed;            /* the tower's, its section, the floor, and the outline's face that is the plate's first, of n */
    int      section, floorIdx, face0, n;
} OfficeShell;
OfficeShell office_shell(uint32_t seed, int section, bool ribbon, int palette, bool fine, int floorIdx, int face0, int n);
/* A face of the plate from inside: from (x, z), len metres along (ex, ez); its inside is towards (-ez, ex). */
typedef struct OfficeSide { float x, z, ex, ez, len; int outline; } OfficeSide;   /* outline: of the faces from face0 on */
int office_sides(const OfficeFloor *f, OfficeSide side[8]);   /* four, or eight with cut corners */
#define OFFICE_PORTALS 16
struct OfficeBuild;
/* What of a built floor can be seen out of: its stretches of windows between the core's black glass, sill to head, their corners in order
 * round each in the plate's frame; returns how many. */
int office_portals(const OfficeFloor *f, const OfficeShell *shell, const struct OfficeBuild *o, float out[OFFICE_PORTALS][4][3]);
/* PMK_O_PANE's part: a meeting room's glass (1: with a frosted band), or the building's: OPANE_WINDOW | its tint, or a blind before it. */
#define OPANE_BAND   1
#define OPANE_WINDOW 0x80
#define OPANE_BLIND  0x40
/* Builds a floor (office_floor), floorH from slab to slab. leftHanded: whether the plate's frame is so in the world (it is). */
void office_build(const OfficeFloor *f, float floorH, bool leftHanded, OfficeFinish finish, const OfficeShell *shell, const OfficeBounds *b, OfficeBuild *out);   /* shell: NULL for none */
/* One module alone, in its own frame at its own height, its lights in a state: what floor_scene.c makes of it, but for what
 * the floor supplies (the slabs, the core and the building's glass). For the check against it. */
void office_build_module(const FloorPlan *P, int state, const OfficeBounds *b, OfficeBuild *out);
void office_build_free(OfficeBuild *o);
/* EI9c: the floor where lifts are changed (change_floor.h), built the same way from its plan: change_build.c. f is made of it too, with no tiles but the plate,
 * what is solid on it and where the lifts let out. shell: of the lower of its two floors. */
struct ChangeFloor;
void change_build(const struct ChangeFloor *c, const OtPlate *plate, float floorH, bool leftHanded, const OfficeShell *shell, const OfficeBounds *b, OfficeFloor *f, OfficeBuild *out);
/* EI7a: a closed room put into a built floor for its light to be tried in: walls to the slab all round, no window and no door, whatever
 * stood or hung there gone; lit by one ceiling light, or by nothing. room: x0, z0, x1, z1 of its inside on the plate; if x1 <= x0 a
 * place is found for one 4.2 by 3.2 m, clear of the core and the glass, and written there. False if there is none. */
bool office_test_room(const OfficeFloor *f, OfficeBuild *o, bool lit, float room[4]);

/* Pushes a circle at (*x, *z) out of the solids and back inside the glass (r clear of it). */
void office_push(const OfficeFloor *f, const OfficeBuild *o, float r, float *x, float *z);

/* How the plate stands in the frame its lights are given in (the game's: a chunk's): its origin, and the way its x and z run
 * there (x and z of each). */
typedef struct OfficeStand { float x, y, z, xx, xz, zx, zz; } OfficeStand;
/* The floor's light table (floor_light.c, shaders/office_light.glsl): into recs, four words each, at most max of them; how
 * many, or 0 if they don't fit. dim: how far its own lights are on; hash: the floor's, for its screens' colour; tint: its glass's (OfficeShell). */
uint32_t office_light_table(const OfficeFloor *f, const OfficeBuild *o, const OfficeStand *at, float dim, uint32_t hash, int tint, uint32_t *recs, uint32_t max);
