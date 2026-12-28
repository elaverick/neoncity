#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "facade_band.h"         /* CHANGE_STOREYS: how many floors high it is */

/* The floor where a tall tower's lifts are changed (explorable interiors EI9c; docs/explorable-interiors-target.md, "The change floor"):
 * two storeys high, glass all round, nothing on it but the lifts' halls and a place to wait. What stands where on it, from the
 * tower's plate, its core and the lifts that stop there. It knows nothing of the city, the kit or the GPU: change_build.c makes
 * the plan into parts, lights and solids, tests/change_lab.c checks it over the city's own.
 *
 * Its frame is the plate's (floor_tiles.h): x along face 0, z in, metres; y over the slab.
 *
 * What is solid (the core, a lift that comes up beside it, the lavatory and the stairs) is planned as rects to be filled and rects to
 * be cut out of them, so that a hall may be an alcove, a shaft stand half in the core, and still no two walls share a face. */

#define CHANGE_HALLS   8
#define CHANGE_LOW     3.2f      /* m: as high as the panelled part of the walls, and the lavatory: a ledge with lights on it runs round over that */
#define CHANGE_LEDGE   0.08f     /* how far the wall above stands back */
#define CHANGE_ALCOVE  2.9f      /* the ceiling of a hall inside the core */

/* A bank's hall there: its lifts by the middle of their doors in the wall, the way out of them; the floors it goes to, [lo, hi) as the code
 * counts them. arrives: it comes from the lobby (lo is hi if it goes nowhere else). bank: which of BLifts' it is. */
typedef struct ChangeHall { int bank, lifts, lo, hi; bool arrives; float x[2], z[2], nx, nz; } ChangeHall;
typedef struct ChangeSite {
    uint32_t seed;
    int      section, floor;     /* the tower's, and the lower of its two floors */
    float    a, b, cut;          /* the plate, and how far its corners are cut */
    float    core[4];            /* x0, z0, x1, z1 of the core that goes on up from here */
    int      wall;               /* the faces it stands against, a bit each */
    int      nhall;
    ChangeHall hall[CHANGE_HALLS];
} ChangeSite;

typedef struct ChangeRect { float x0, z0, x1, z1; } ChangeRect;
/* What is filled: up to top (0: to the slab over it). What is cut out of that, from the floor up to `top` (0: all the way). */
enum { CV_SHAFT = 0, CV_LIFTDOOR, CV_ALCOVE, CV_ROOM, CV_DOOR };
typedef struct ChangeFill { ChangeRect r; float top; } ChangeFill;
typedef struct ChangeCut { ChangeRect r; float top; int kind; } ChangeCut;

/* Which way something faces, or a wall looks: 0 +z, 1 +x, 2 -z, 3 -x. */
extern const float CHANGE_DIR[4][2];

enum { CP_DESK = 0,   /* where you are met: the desk, its keeper's side behind it */
       CP_COFFEE,     /* the counter, its aisle and the counter behind that */
       CP_LOUNGE,     /* a sofa and two armchairs round a low table on a rug */
       CP_SOFA,       /* a sofa and a side table with a lamp */
       CP_BENCH, CP_TABLE /* a small round of stools at one */, CP_COLUMN, CP_COUNT };
extern const char *const CHANGE_PIECES[CP_COUNT];
/* Its whole rect, its back to -dir. backed: 0 to the glass, 1 to a wall, -1 to nothing. */
typedef struct ChangePiece { int kind, dir, backed; ChangeRect r; uint32_t seed; } ChangePiece;

/* A door in a wall: the middle of its opening on the wall's outer face, the way that faces, its width. opens: a leaf that you open, outwards (the
 * lavatory's); else it is shut (the stairs', until there are any to climb: EI10). hinge: which side of its middle it hangs on, along
 * (-nz, nx). */
enum { CD_WC = 0, CD_STAIRS };
typedef struct ChangeDoor { int kind; bool opens; float x, z, nx, nz, w, hinge; } ChangeDoor;

/* A sign: its middle, the way it faces, its size; hangs: from the slab over it. text CS_FLOORS: the floors [lo, hi), with an arrow or none. */
enum { CS_FLOORS = 0, CS_LOBBY, CS_WC, CS_STAIRS, CS_COFFEE };
enum { CA_NONE = 0, CA_LEFT, CA_RIGHT };
typedef struct ChangeSign { int text, lo, hi, arrow; bool hangs; float x, y, z, nx, nz, w, h; } ChangeSign;

#define CHANGE_FILLS   8
#define CHANGE_CUTS    40
#define CHANGE_PIECES_MAX 48
#define CHANGE_SIGNS   24
typedef struct ChangeFloor {   /* (a forward declaration of it: floor_build.h) */
    ChangeSite  site;
    int         nfill, ncut, npiece, ndoor, nsign;
    ChangeFill  fill[CHANGE_FILLS];
    ChangeCut   cut[CHANGE_CUTS];
    ChangePiece piece[CHANGE_PIECES_MAX];
    ChangeDoor  door[4];
    ChangeSign  sign[CHANGE_SIGNS];
    ChangeRect  wc, stairs;      /* the lavatory's and the stairs' blocks, wherever they stand (stairs x1 <= x0: no room for any) */
    bool        wcInCore, stairsInCore;
    float       outX, outZ;      /* where the lifts from the lobby let you out */
    int         seats;           /* how many can sit */
} ChangeFloor;

/* Plans the floor. bay: a bay of its facade's windows, for the columns to stand between two (m). False, with the reason in why, if something it must
 * have finds no place: the lavatory, the desk, the counter, somewhere to sit, or a way from the lobby's lifts to all of it. */
bool change_floor_plan(const ChangeSite *s, float bay, ChangeFloor *f, char *why, int whySize);

/* What of it is solid at walking height, the shafts whole and the lavatory's doorway open: rects that don't overlap, at most max; how many. */
int change_walls(const ChangeFloor *f, int which, ChangeRect *out, int max);
enum { CW_ALL = 0, CW_TALL, CW_LOW };   /* which: of those that go up to the slab, or of those that only go to CHANGE_LOW */
/* The masses as boxes, y0 to y1, `low` for the panelled part: none overlaps another. top: the slab over it. At most max; how many. */
typedef struct ChangeBox { ChangeRect r; float y0, y1; bool low; } ChangeBox;
int change_boxes(const ChangeFloor *f, float top, ChangeBox *out, int max);

/* Everything it must be, whatever its tower: the pieces clear of each other, of the walls and the glass; nothing before a lift's doors or in
 * a door's swing; and all of it reached on foot from the lobby's lifts, the halls by a way 1.2 m wide. */
bool change_floor_check(const ChangeFloor *f, char *why, int whySize);
