#pragma once
#include <stdbool.h>
#include <stdint.h>

/* The office floor generator (docs/interior-impostors.md, section 10): a module's layout, as a
 * pure function of its inputs. It knows nothing of the GPU, so interior_lab can plan, check and
 * draw layouts by the thousand (interior_lab office); floor_scene.c turns one into a scene.
 *
 * A plan is a column grid, bands of floor running along x between aisles, and in each band one
 * cell per structural bay holding a program: desks, glass rooms, a lounge, filing. A walking lane
 * beside each column line joins the aisles. Each fitting carries a bit per light state, so one
 * layout can be baked in any of them. Then floor_validate checks it without trusting any of that:
 * nothing intersects, a person can walk to everything, and each zone gets light in every state.
 *
 * The frame is the module's: x along the wall, z into the building, the near glass at z = 0,
 * metres. A periodic module's items may stick out past x = 0 or x = W: its copies carry on there.
 *
 * A ring tile (FloorParams.tile) is a module made to stand beside any other: the tiles a whole floor is
 * assembled from (tile_rules.h, floor_tiles.h). Nothing on its floor crosses its ends, where half an aisle
 * is left; a corridor runs along the core's wall at the back; and what crosses overhead does so at the
 * same place in every tile of its depth. */

enum { LIGHTS_AFTER_HOURS = 0, LIGHTS_LATE_SHIFT, LIGHTS_CLEANERS, LIGHTS_SCREENS, LIGHTS_COUNT };

/* The kit's fittings (section 16), in lumens: kit.c emits these, floor_validate estimates by them. */
#define LM_TROFFER 3000.0f
#define LM_PENDANT 3200.0f
#define LM_LAMP     600.0f
#define LM_ORB     1400.0f
#define LM_STRIP    300.0f
#define LM_COVE_M   300.0f   /* a metre */
#define FLOOR_PANEL_H 1.3f   /* a partition's height */
#define FLOOR_TABLE_H 0.5f   /* a lounge's side table's */
#define FLOOR_SHADE_Y 0.778f /* the middle of the lamp's shade on it */
#define FLOOR_PLANT_H 1.55f  /* the plants' models are this tall over their soil; each is scaled to its own height */
#define FLOOR_BAKED_ALBEDO 0.18f   /* grey, matt: a bake's floor, for the engine to lay a floor's own covering over (shaders/city/finish.glsl) */
#define FLOOR_PANEL_PROUD  0.006f   /* a ceiling light's frame under the ceiling line */
#define FLOOR_SOIL    0.42f  /* the soil in a pot, over the floor */

enum { FLOOR_CORE_NONE = 0, FLOOR_CORE_BACK, FLOOR_CORE_CENTRE };
enum { FS_OPEN = 0,   /* rows of desks along the glass, as the reference */
       FS_LANES,      /* runs of desks into the building, long sight lines between them */
       FS_COLLAB,     /* glass rooms and lounges among the desks */
       FS_EXEC,       /* big desks far apart, rugs, plants, art, warm wood */
       FS_DENSE,      /* tight benching and filing, carpeted */
       FS_COUNT };
extern const char *const FLOOR_STYLE_NAMES[FS_COUNT];
extern const char *const FLOOR_CORE_NAMES[3];
enum { FT_NONE = 0,   /* a module that repeats along x (or, corner, IM5's corner of a deep floor) */
       FT_EDGE,       /* a stretch of the ring, the core's wall behind it */
       FT_HALL,       /* the same, with the lifts in that wall and little else */
       FT_CORNER,     /* a corner of the ring: glass along x = 0 and z = 0, a square of floor D - 0.5 a side, or wide by that */
       FT_COUNT };
extern const char *const FLOOR_TILE_NAMES[FT_COUNT];

typedef struct FloorParams {
    int      bays;        /* the module's width in facade bays */
    float    bayW;        /* metres */
    float    D;           /* to the far glass, or to the far side of the core wall */
    float    H;           /* floor to floor; the exposed slab's underside is 0.6 below */
    int      core;        /* FLOOR_CORE_*: BACK ends the floor at a wall, CENTRE stands a block in it */
    int      corner;      /* glass along x = 0 too, and no repeat: the floor runs 3 W to an end wall */
    int      style;       /* FS_* */
    uint32_t seed;
    int      tile;        /* FT_* */
    float    cut;         /* a corner tile's: it keeps clear of a corner cut off this far along each face */
    float    wide;        /* a corner tile's where a deep ring meets a shallow one: its length along z = 0 (0: a square) */
    float    drum;        /* a corner tile's of a round plate: it keeps clear of the glass of one of 12 sides or 16 up to this far from its middle */
} FloorParams;

enum { FI_COLUMN = 0, FI_CORE, FI_DOOR, FI_DESK, FI_PANEL, FI_PENDANT, FI_TROFFER, FI_ROOM, FI_LOUNGE, FI_WALL, FI_ART, FI_FILING, FI_PRINTER, FI_PLANT, FI_LIFT, FI_SOFA, FI_COUNT };
enum { FZ_WORK = 0, FZ_ROOM, FZ_LOUNGE, FZ_STORE, FZ_COUNT };

/* An item's frame: dir says which way its local +z runs: 0 +z, 1 +x, 2 -z, 3 -x.
 *   FI_COLUMN   the rect
 *   FI_CORE     the rect, solid to the slab; bit[0] its cove, along z0; variant 1: and along x0
 *   FI_DOOR     a door set in a wall, at (ox, oz) facing dir, a its width
 *   FI_DESK     (ox, oz) the centre of its back edge, its user towards dir; a its width;
 *               variant 1 a computer in the middle of it, 0 an empty desk; b the lamp's side (-1, 0: none, 1);
 *               bit[0] its screen, bit[2] its lamp, bit[3] the strip under it
 *   FI_PANEL    a thin screen, the rect; bit[0] the cove along its top
 *   FI_PENDANT  a linear pendant at (ox, oz) along x (dir 0) or z (dir 1); bit[0]
 *   FI_TROFFER  a panel at (ox, oz), its face at the ceiling line (floor_line): under trunking along x (dir 0) or z (dir 1), or set in the tiles; bit[0]
 *   FI_ROOM     a glass room, the rect; a the door's centre x, on the near side (dir 0) or far (dir 2);
 *               bit[0] the cove along its head; variant: 1 the building's glass is its near wall, 2 its
 *               near and its x0 walls (a corner)
 *   FI_LOUNGE   (ox, oz) its centre, the sofa's front towards dir (0 or 2); variant 1: two armchairs too;
 *               bit[0] its table lamp
 *   FI_WALL     a free-standing feature wall, the rect, to the height of b; bit[0] its cove
 *   FI_ART      a framed canvas on a wall, at (ox, oz) facing dir, a wide, b tall
 *   FI_FILING   cabinets, the rect, fronts towards dir (0 or 2); variant 1: tall; b 1: back to back
 *   FI_PRINTER  the rect
 *   FI_PLANT    a pot at (ox, oz); variant its species, a its height
 *   FI_LIFT     a lift's doors in the core's wall, at (ox, oz) facing dir, a wide
 *   FI_SOFA     a sofa at (ox, oz) facing dir (0 or 2); b the side its table and lamp stand (-1, 0: none, 1);
 *               bit[0] the lamp */
typedef struct FloorItem {
    int      kind, zone, dir, variant;
    float    x0, z0, x1, z1;    /* its footprint */
    float    ox, oz, a, b;
    uint32_t seed;
    uint8_t  bit[4];            /* 1 << LIGHTS_*: the states each of its lights is on in */
} FloorItem;

typedef struct FloorZone { int kind; float x0, z0, x1, z1; } FloorZone;
typedef struct FloorRect { float x0, z0, x1, z1; int item; } FloorRect;
typedef struct FloorLight { float x, y, z, lumens; uint8_t bits; int item; } FloorLight;
typedef struct FloorPoint { float x, z; } FloorPoint;
/* A length of lighting trunking, along x or along z. They meet to make one network, fed from the cable tray. */
typedef struct FloorRun { float x0, z0, x1, z1; } FloorRun;
/* The grid a suspended ceiling's tiles would be laid to, so that its panels cover whole ones: a line at px and at pz, sx and sz from line to line. */
typedef struct FloorGrid { float px, sx, pz, sz; } FloorGrid;

#define FLOOR_MAX_ITEMS  4096
#define FLOOR_MAX_ZONES  96
#define FLOOR_MAX_RECTS  4096
#define FLOOR_MAX_LIGHTS 4096
#define FLOOR_MAX_POINTS 2048
#define FLOOR_MAX_LINES  32
#define FLOOR_MAX_RUNS   192

typedef struct FloorPlan {
    FloorParams p;
    bool  ok;
    int   attempts;
    char  why[200];              /* the last attempt's complaint */
    float W, ceil;               /* the module's width; the slab's underside */
    float xMax, zMax;            /* the walkable floor: x to W (or the end wall, a corner), z to the far glass or core wall */
    float lane;                  /* lane side: +1 the lane lies on a column's +x side, -1 on its -x */
    float colX[FLOOR_MAX_LINES], colZ[FLOOR_MAX_LINES]; int ncolX, ncolZ;
    float ductX[FLOOR_MAX_LINES], trayZ[FLOOR_MAX_LINES]; int nduct, ntray;
    FloorItem  item[FLOOR_MAX_ITEMS];    int nitem;
    FloorZone  zone[FLOOR_MAX_ZONES];    int nzone;
    FloorRect  solid[FLOOR_MAX_RECTS];   int nsolid;   /* what a person can't walk through */
    FloorLight light[FLOOR_MAX_LIGHTS];  int nlight;
    FloorPoint reach[FLOOR_MAX_POINTS];  int nreach;   /* where a person must be able to stand */
    FloorPoint walk[FLOOR_MAX_POINTS];   int nwalk;    /* on the aisles and lanes, which take a wider person */
    FloorPoint view;             /* a place near the glass for a still, looking in */
    float      viewYaw;          /* degrees */
    float      trunk;            /* a ring tile's main duct runs along the corridor, its middle this far in (0: none) */
    float      trunkX;           /* a corner's other corridor's, along z */
    float      tray, trayX;      /* and the cable tray beside it, that feeds the trunking */
    float      pipeZ[8]; int npipe;   /* sprinkler pipes along x, between the rows of panels (a corner's turn down its other arm) */
    FloorRun   run[FLOOR_MAX_RUNS];      int nrun;     /* the lights' trunking */
    FloorGrid  grid;             /* the ceiling's tiles */
} FloorPlan;

/* rings: whole floors are tiled with it (floor_tiles.c), so it is baked from all its sides and in every light state: every tile,
 * and the other modules that say so. */
typedef struct FloorEntry { char name[24]; FloorParams p; int state; bool drawn, rings; } FloorEntry;
/* The modules the baker knows: their inputs are assets/interiors/catalogue.json, which
 * floor_catalogue_load reads into this table. Those not drawn (the corners: the engine doesn't draw
 * them, doc section 20) are planned and checked, and baked only by name. */
#define FLOOR_CATALOGUE_MAX 80
extern FloorEntry FLOOR_CATALOGUE[FLOOR_CATALOGUE_MAX];
extern int FLOOR_CATALOGUE_COUNT;
/* Reads <assets>/interiors/catalogue.json, once. False, with the reason on stderr, if it won't do. */
bool floor_catalogue_load(const char *assets);
extern const char *const LIGHT_STATE_NAMES[LIGHTS_COUNT];

/* Plans a floor. plan is large: don't put one on the stack. False if eight attempts all fail
 * validation (plan->why says how; the last attempt is left in plan). */
bool floor_plan(const FloorParams *p, FloorPlan *plan);
/* Checks a layout; writes a complaint to why on failure. reached (may be NULL): plan's walkable
 * mask on a 0.1 m grid of floor(xMax/0.1) by floor(zMax/0.1), for drawing it. */
bool floor_validate(const FloorPlan *plan, char *why, int whySize, uint8_t *reached);
/* The horizontal illuminance on the floor at (x, z) from the fittings on in a state, in lux, by
 * inverse square with no shadows: an upper bound, for the validation and the drawings. */
float floor_lux(const FloorPlan *plan, int state, float x, float z);
/* A hash of the layout. */
uint64_t floor_hash(const FloorPlan *plan);
const char *floor_zone_name(int kind);

/* Overhead. Everything but the lights and their wires is over one line, FINISH_HEIGHT of the way up to the slab (src/core/office_finish.h): a
 * suspended ceiling's tiles hang there and hide it, or it shows; and the lights are in the same places either way. So a floor may
 * have either ceiling and its modules needn't know which. The heights are over that line, for a slab at ceil. */
float floor_line(float ceil);
float floor_trunk_y(float ceil);        /* the trunking's underside, which the panels are boxed to and the pendants hang from */
#define FLOOR_TRAY_Y  0.02f
#define FLOOR_PIPE_Y  0.02f
#define FLOOR_DUCT_Y  0.185f
#define FLOOR_COVE_Y  (-0.08f)          /* the cove along the core's wall, under it */
float floor_duct_top(float ceil);
float floor_room_top(const FloorPlan *plan);   /* a glass room's glass, its bulkhead above */
/* The trunking and what holds it, as boxes of the module's frame. Returns how many, at most max. (src/office/services.c) */
enum { FX_TRUNK = 0, FX_COUPLER, FX_ROD };
typedef struct FloorFix { int kind; float x0, y0, z0, x1, y1, z1; } FloorFix;
#define FLOOR_MAX_FIXES 2048
int floor_fixings(const FloorPlan *plan, float ceil, FloorFix *out, int max);
/* Is all the trunking one network that reaches the tray, and does every light have some over it? (floor_validate) */
bool floor_runs_ok(const FloorPlan *plan, char *why, int whySize);

/* How far a plant's leaves reach from its stem, y over its soil, of a plant `height` tall: at least what its model does
 * (tests/floor_lab.c holds the table to the models). */
float floor_plant_reach(int species, float height, float y);
float floor_plant_top(int species, float height);

/* The parts of a room and a lounge, as the plan placed them and the scene builds them. */
typedef struct FloorTable { float x0, z0, x1, z1; } FloorTable;
FloorTable floor_room_table(const FloorItem *room);
