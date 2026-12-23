#pragma once
#include "home_shell.h"
#include "home_internal.h"
#include "pmodel_house.h"

/* Shared between the shells (home_shell.c) and the character layer that dresses them (home_character.c): the
 * solids a near shell is built from, its roofs, and what the dressing reads off them (where each window, door,
 * porch post, stack and roof edge ended up). Not part of home_shell.h. */

#define GROW(arr, n, cap) do { if ((n) == (cap)) { (cap) = (cap) ? (cap) * 2 : 32; (arr) = realloc((arr), sizeof(*(arr)) * (size_t)(cap)); if (!(arr)) abort(); } } while (0)
#define MAXP    24
#define PV      40
#define NOFACE  255
#define SLAB_T  0.2f      /* a pitched roof's depth at its eaves: the fascia (m) */
/* HM5d1: a Georgian front's parapet, dressed by the kit: a base BAL_BASE over the eaves, the stone balustrade on it to the
 * old parapet's 0.8 m (HK_BALS_H), piers at its ends, BAL_PIER wide at a party wall (each unit's half), BAL_PIER_END at a
 * row's end, their caps BAL_CAP over the balustrade */
#define PARAPET_W    0.25f   /* a parapet's thickness */
#define BAL_BASE     0.12
#define BAL_PIER     0.2
#define BAL_PIER_END 0.32
#define BAL_CAP      0.07

enum { SK_OTHER = 0, SK_BODY, SK_SLAB, SK_BALC, SK_INS };   /* SK_BALC: a balcony's slab, upstand or cap (HM5e2); SK_INS an
                                                               insertion's solids (HM5c2) */
typedef struct SPlane { double n[3], d; } SPlane;
typedef struct SPoly { int n; double p[PV][3]; } SPoly;

typedef struct Solid {
    int      np;
    SPlane   pl[MAXP];
    uint8_t  surf[MAXP];      /* the face on each plane: HF_*, or NOFACE */
    uint8_t  noWin[MAXP];     /* far: a wall face with no windows painted (a party or cut face) */
    uint8_t  neg;             /* an opening: carves the others; its faces turned in */
    uint8_t  kind;            /* SK_*: what a window may stand behind (box_blocked) */
    uint8_t  wallFin, wallCol, roofFin, roofCol, trimCol, stepFin;
    uint8_t  stair;           /* HM8a: a stair pane's stairwell (house_surf.h HOUSE_STAIR_*), its face's finish; 0 none */
    uint8_t  flush;           /* HM10b3a: an opening down to its host's foot (a garage door's): its bottom not shrunk by EPS_S,
                                 so no strip of wall is left under it (the city's footing stretched it into a lip a car would
                                 have to climb) */
    uint8_t  ghost;           /* HM10b4b: an opening's host alone (a body's planes drawn in by EPS_S), never live */
    int8_t   unit, vol;
    int      host;            /* an opening's: the solid its faces lie in */
    uint32_t aux;             /* an opening's size and pattern; a far body's window rhythm */
    double   o[3], t[3];      /* an opening's lower left corner and the way across it */
    double   mn[3], mx[3];
    int      live;            /* it has faces */
} Solid;

/* A volume's footprint: its corners (hvol_outline: a canted bay's trapezoid), each edge's outward normal. */
typedef struct Foot { int n; double p[6][2], m[6][2]; } Foot;

/* Roof roles of a footprint's edges. */
enum { ER_EAVES = 0, ER_VERGE, ER_HIGH, ER_EXT };

typedef struct Roof {
    Foot    F;              /* the roof's footprint (a row's whole main, or one run on into its parent) */
    Foot    W;              /* the walls' (a slice of a row's main: a unit's) */
    uint8_t role[6];        /* the roof's edges (F's; W's edges are in the same order) */
    uint8_t cut[6];         /* W's edges that cut a row's main at a party wall */
    double  cx0, cx1;       /* the slice: the roof's slabs are cut to x0 .. x1 */
    int     cutSurf;        /* ...the cut's face (NOFACE but HM10b4a2's veranda cut at design 6's box: a fascia) */
    int     kze1;           /* HM10b4b: an eaves edge along z kept only from kz0 to kz1 (+1; 0 none): the craftsman's design 3's
                               slope cut at its block, its slab split there (add_slabs), the kit's line along it (eaves_line) */
    double  kz0, kz1;
    int     cone;           /* HM10b4b: the craftsman's design 5's hip corner rounded (cone facets about cc, its fascia's radius cr,
                               at the eaves edges' corner toward co (+1 x1, -1 x0) and the street): add_body, add_slabs, eaves_line */
    double  ccx, ccz, cr, co;
    double  ext[6];         /* how far past the edge: overhang, verge, into the parent */
    double  E, t, ov;       /* the eaves (wall plate) height, tan(pitch), the eaves' overhang */
    int     kind;           /* HR_* */
} Roof;

/* What the dressing reads off the shell (all in the row's frame, heights lifted by the unit's dy). */
typedef struct HsWin {
    int8_t  unit, vol;
    uint8_t storey, bay;
    int8_t  balc;           /* HM5e2: a French window, out onto this balcony (HGraph.balc), else -1 */
    int     host;           /* the body solid it is cut in */
    double  m[2], e[2];     /* its wall's outward normal, and the way along it (e = (-m.z, m.x)) */
    double  at;             /* the wall's face: m.(x, z) = at */
    double  a0, w;          /* along e: the opening's first edge, its width */
    double  s0, s1;         /* the wall's run along e */
    double  y0, y1, depth;  /* sill and head; the glass's depth behind the face */
    double  floorY;         /* its storey's floor */
    double  spring;         /* HM5b2b: a pointed window's springing (its head the point), else 0 */
    /* HM5n2a: its kind (HSW_*); a window wall's glazed gable over it: the rakes' foot E at the gable's sides rL and rR (along
     * e) rising at tan t (rT 0: none) */
    uint8_t kind;
    double  rE, rT, rL, rR;
    /* HM8b2: a block's window (home_shell_block.c): its kind (HBW_*: 0 a house's), its bay along the main (-1 an end's or an
     * arm's) */
    uint8_t bkind;
    int16_t bbay;
} HsWin;
enum { HBW_NONE = 0, HBW_FLAT, HBW_FRENCH, HBW_GALLERY, HBW_END, HBW_ARM };
enum { HSW_WINDOW = 0, HSW_WALL, HSW_CLERESTORY, HSW_RIBBON,    /* a window; the mid-century's window wall and clerestory band;
                                                                    the craftsman's ribbon of lights in its front gable */
       HSW_ROUND };   /* HM5n2b2: the Spanish's round-headed picture window (the kit's frame, PMK_H_WIN_ROUND, scaled whole) */
#define SPAN_RWIN_W 1.40   /* (pmodel_region.h HK_RWIN_W, HK_RWIN_H: checked in home_region.c) */
#define SPAN_RWIN_H 2.30
typedef struct HsDoor {
    int8_t  unit, vol;
    uint8_t porch;          /* the porch's own door, in an enclosed porch's front */
    uint8_t arch;           /* an arched door (HM5e1): its leaves are the shell's (y1 its springing), no kit leaf */
    uint8_t pointed;        /* HM5b2b: ...a pointed one: the kit's studded leaves stand in it, stretched to it */
    uint8_t lights;         /* HM5n2b1: a sidelight each side (HDoor.lights: their openings the shell's, the kit's frames in them) */
    double  x, z, w, y0, y1, recess;   /* centred at x in the wall at z (facing the street) */
} HsDoor;
/* (HM10b2b: cast 0 the kit's post; 1 a concrete pier, 2 a steel post (the triple-decker's designs 2, 3) and 4 a buttressed
 * stack's pier or the kit's post kept (designs 4, 6), their rails the design's (home_region.c td_design); 3 a panelled pier
 * (design 5), the kit's balustrades between) */
typedef struct HsPost { int8_t unit, vol; uint8_t storey, cast; double x, z, y0, y1; } HsPost;   /* (HM5n2c: a stack's deck; HM5n3b2: a
                                                                                                 concrete stack's cast pier, no kit column) */
typedef struct HsStack { int8_t unit, chim; double x, z, w, d, top; } HsStack;
typedef struct HsRoof { int8_t vol, unit; double dy; Roof R; } HsRoof;
/* HM6d2: a condenser's drip (home_retrofit.c ac_at): on the wall m.(x, z) = at, its drain's run along e from a0 (DRIP_W
 * wide: home_shell.c), from y down; the condenser's own run along e c0..c1 and its top (a sill's streak above it stops
 * on it) */
typedef struct HsDrip { int8_t unit; uint8_t kind; double m[2], e[2], at, a0, w, y, c0, c1, top; } HsDrip;
/* HM8b3: its kind: a condenser's drip (w DRIP_W, its weights negative), or a streak from a parapet's coping (w its own; the sills'
 * look, its weights positive; c0..c1 its own run, top its y) */
enum { HSD_AC = 0, HSD_PARAPET };
#define DRIP_W     0.16   /* a drip's run across, and its wedge each side */
#define DRIP_WEDGE 0.14
/* HM6d2: a patch on a roof's slope (home_roof_wear.c): newer tiles, or a slipped tile, faces of their own over the covering,
 * course by course on the covering's own tiles. Its slope's plane n.p = d (the solid's: the row's frame, dy in it), its
 * pieces in the slope's uv (hs_slope_uv: u along the eaves, v up the slope, as emit_piece gives the covering) */
enum { HRP_NEW = 0, HRP_SLIP };
#define HP_MAXQ 10
typedef struct HsPatch {
    int8_t  unit, vol;
    uint8_t kind, done;
    double  n[3], d, dy;
    int     nq;
    float   q[HP_MAXQ][4];   /* u0, u1, v0, v1 */
} HsPatch;

typedef struct Ctx {
    const HGraph *g;
    int     lod;
    int     kit;              /* a near shell the character kit dresses (home_shell_kit) */
    int     offRun;           /* HM9a2b: openings past a facet's main allowed (a ring's knuckle tower) */
    const float *dy;
    Solid  *s;
    int     ns, cap;
    HFinish fin[HG_MAX_UNITS];
    HCharSet cs[HG_MAX_UNITS];
    int     body[HG_MAX_VOL][HG_MAX_UNITS];   /* each volume's body solid (a row's main's per unit slice), -1 */
    int     xsec[HG_MAX_UNITS];               /* HM10b3a: a unit's front gable's section's walls (add_xgable; its windows), -1 */
    int     firstSlab[HG_MAX_VOL], lastSlab[HG_MAX_VOL];
    SPoly   *pool, *piece, *next;
    int     maxPieces;
    HShellFn fn;
    void   *ctx;
    HShellStats st;
    /* the dressing's records (kit only) */
    HsWin  *win;   int nwin, capwin;
    HsDoor *door;  int ndoor, capdoor;
    HsPost *post;  int npost, cappost;
    HsStack *stack; int nstack, capstack;
    HsRoof *roof;  int nroof, caproof;
    HsDrip *drip;  int ndrip, capdrip;     /* HM6d2 */
    /* HM9a3 (G3): a brutalist block's slogan (home_block_lived.c hs_block_slogan): on the wall m.(x, z) = at, along e = (-m.z, m.x)
     * from a0 to a1, y0 to y1 (dy in); its width in 0.25 m and its lines - 1 (house_surf.h HOUSE_SLOGAN_*); on 1 to place, 2 placed */
    struct { int on; double m[2], at, a0, a1, y0, y1; uint8_t code; } slogan;
    HsPatch *patch; int npatch, cappatch;
    /* (HM11) the live solids (not openings) by a grid over the row's plan, for hs_inside while the kit dresses it: cell c's
     * solids are gidx[gcell[c]] up to gidx[gcell[c + 1]], in order; built over gns solids (used only while ns is that) */
    int    *gcell, *gidx;
    int     gnx, gnz, gns;
    double  g0[2], gsz;
    /* (HM11) sill_stains' windows and drips near the last wall plane asked (n.x, n.z, its distance): a face's pieces come in
     * turn, so each scans these few, not the row's every window; a drip's index after the windows' (nwin + its own) */
    int    *sw, nsw, capsw, swOn;
    double  swKey[3];
} Ctx;

/* home_shell.c */
/* HM6d2: a sloped face's uv frame, as emit_piece gives its faces: h along it level, b up it (n's own; both unit, square to n),
 * the uv (p - (0, dy, 0)).h, .b; and a point of a slope n.p = d at (u, v), out off it */
void hs_slope_frame(const double n[3], double h[3], double b[3]);
void hs_slope_point(const double n[3], double d, double dy, double u, double v, double out, double p[3]);
/* The first live solid (not an opening) other than `skip` that holds p at least `in` deep, or -1. */
int  hs_inside(const Ctx *C, const double p[3], int skip, double in);
/* Whether p lies inside solid s at least `in` deep (all its planes). */
int  hs_in_solid(const Solid *s, const double p[3], double in);
/* The roof plane over eaves edge e, raised off: y <= E + off + t * (distance in from the edge), as (n, d). */
void hs_eaves_plane(const Roof *R, int e, double off, double out[4]);

/* The solids' makings, for the files that add their own (home_shell_ins.c): a new solid (an opening if neg) of a unit's
 * finishes; a half-space n.p <= n.q with its face's surface; a solid lifted by its unit's dy; an opening carved into host
 * (home_shell.c's add_opening) and an opening's size and pattern. */
int      hs_balustraded(const Ctx *C, const HVol *v);   /* HM5d1: a front parapet the kit's balustrade stands on */
Solid   *hs_solid_new(Ctx *C, int unit, int vol, int neg);
void     hs_plane(Solid *s, double nx, double ny, double nz, double qx, double qy, double qz, int surf);
void     hs_lift(Solid *s, double dy);
/* HM10b2b: an axis-aligned box's solid (its sides `side`, top, bottom; unlifted) */
Solid   *hs_box(Ctx *C, int unit, int vol, double x0, double y0, double z0, double x1, double y1, double z1, int side, int top, int bot);
int      hs_opening(Ctx *C, int host, int unit, const double m[2], const double e[2], double ax, double az, double w,
                    double y0, double y1, double depth, int back, uint32_t aux);
uint32_t hs_opening_aux(double w, double h, int pattern);
/* HM9b2: a round opening (a porthole) d across, its foot at y0, from ax along e (the rest as hs_opening) */
int      hs_opening_round(Ctx *C, int host, int unit, const double m[2], const double e[2], double ax, double az, double d,
                          double y0, double depth, int back, uint32_t aux);
/* HM8b1: a box carved out of host (its walls HF_WALL, its head HF_CEILING, its floor HF_STEP in step finish fin); lifted */
int      hs_carve(Ctx *C, int host, int unit, double x0, double z0, double x1, double z1, double y0, double y1, int fin);
/* HM10b4b: a design's own window in a wall of its own (home_shell.c): its kit frame and HsWin, lit as the house's */
int      hs_window(Ctx *C, int host, int unit, int vi, int storey, const double m[2], const double e[2], double at, double a0, double w,
                   double sill, double head, double floorY);
int      hs_ribbon(Ctx *C, int host, int unit, int vi, int storey, const double m[2], const double e[2], double at, double a0, double w,
                   double sill, double head, double floorY);   /* (HM10b4b: lights side by side in one opening, the gable's way) */
/* HM9a2a: a solid's bounds and liveness (mn, mx, live), as the shell finds them before it emits */
void     hs_solid_bounds(Solid *s);
/* HM10b2a: a far body's walls' window rhythm (home_shell.c window_rhythm); the triple-decker's drum (home_shell_td.c): its
 * rings (both levels, from add_volume, unlifted) and its basement light (near, from add_windows) */
uint32_t hs_window_rhythm(const HGraph *g, const HVol *v);
void     hs_td_drum(Ctx *C, const HVol *v, int vi, int u);
void     hs_td_drum_windows(Ctx *C, int vi, int u, int host);
/* HM10b2b: design 5's panelled pier at a stack's column (x, z) from y0 to y1 (a deck to the slab over it; ground: on its stone
 * pedestal from the ground), lifted by its unit's dy */
void     hs_td5_pier(Ctx *C, int u, int pi, double x, double z, double y0, double y1, int ground);
/* HM10b2b: designs 4's and 6's raked buttresses (both levels, lifted, before the windows); design 6's tower (from add_volume,
 * unlifted: its body, cap and door canopy) and its openings (from add_windows, near: the door's reveal, the strip, the slits,
 * the roof door) */
void     hs_td_butts(Ctx *C, int u);
void     hs_td_tower(Ctx *C, const HVol *v, int vi, int u);
void     hs_td_tower_windows(Ctx *C, int vi, int u, int host);

/* HM5n2a: the craftsman's porch on rubble piers (home_shell.c craft_porch): whether a porch is one; its steps' span along x */
int  home_craft_porch(const HGraph *g, const HVol *p);
void home_craft_steps(const HGraph *g, int u, double *x0, double *x1);
double home_deck_steps(const HGraph *g, int u, const HVol *p, double *x0, double *x1);   /* (snag 2026-12-01) */

/* home_shell_ins.c (HM5c2): the insertions' solids (both levels, before the windows are cut, so none is cut behind one) and
 * their own openings (near) */
void hs_add_inserts(Ctx *C);

/* home_character.c: sets the kit down on a near shell's solids and records (before its faces are emitted) */
void hs_dress(Ctx *C, HDress *D);
/* HM7b3: a lock-up row's dressing (home_things.c): a padlock at each up-and-over door's foot, a bulkhead over some rows */
struct DC;
void hs_lockups(struct DC *d);
/* HM8a: a block of flats' shell and its dressing (home_shell_block.c) */
void hs_shell_block(Ctx *C);
void hs_blocks(struct DC *d);
/* HM8b3: a bin store's walled part along x (x0 to *x1: South-East Asia's room, its bin beside it; the rest the whole site) */
void hs_bin_room(const HSite *k, double *x1);
/* The frame (HK_FRAME_*) a unit's window takes: the street's or the rest's, a mid-century low house's picture window only in a
 * wide light on the street's ground floor. */
int  home_char_frame(const HCharSet *cs, int front, int storey, double w);
/* HM6d2: ...or a replacement of its own, window by window: by its key (home_window_key: its first edge, storey and facing;
 * home_bay_key: a bay's storey, its lights replaced together). The shell's glazing and the kit's frame both ask. */
uint32_t home_window_key(double a0, int storey, double mx, double mz);
uint32_t home_bay_key(int vol, int storey);
int  home_char_frame_at(const HGraph *g, int unit, const HCharSet *cs, int front, int storey, double w, uint32_t key);
