#pragma once
#include "home_shell_internal.h"

/* Shared between the character layer (home_character.c, HM5) and the retrofit layer that follows it on the same
 * shell (home_retrofit.c, HM5c1): the dressing's context and the placing helpers. Not part of home_shell.h. */

/* A box (the row's frame) something the kit set down holds that is not one of the shell's solids: a downpipe, a
 * dormer, a rooflight, a pair of shutters, a meter, a riser. Later pieces keep out of them. */
typedef struct HcBox { double lo[3], hi[3]; } HcBox;
#define HC_MAX_OCC 256

typedef struct DC {
    Ctx     *C;
    HDress  *D;
    const HGraph *g;
    Pm      *pm;
    double   sx;
    int      unit;
    uint16_t leaf;      /* HM7b1c: the gate leaf the instances being placed make (HLeaf.tag), 0 none: done tags them */
    uint32_t tagged;
    uint8_t  part[HG_MAX_UNITS];
    int      count[HG_MAX_UNITS];
    /* per unit: its door's surround and canopy as placed (the reliefs keep clear of them) */
    double   doorX[HG_MAX_UNITS], doorHalf[HG_MAX_UNITS], doorTop[HG_MAX_UNITS];
    HcBox    occ[HC_MAX_OCC];
    int      nocc;
} DC;

typedef struct Ival { double a, b; } Ival;

/* home_retrofit.c: the plant trailing over a ledge, rail or parapet (HR_VINE_*, for hr_trail), by region */
int    home_trail_species(int style, uint32_t h);

/* home_character.c */
void   hc_repair(DC *d, int rule, const char *fmt, int unit, double a);
/* the unit the next instances are tagged with; done tags them */
void   hc_begin(DC *d, int u);
void   hc_done(DC *d);
/* frames (pushed; hc_pop): on a wall at p facing (mx, mz); with x along dir; from a frame's y and z in the row's
 * frame (x made right-handed in the mesh's frame, so nothing is ever mirrored) */
void   hc_push_wall(DC *d, const double p[3], double mx, double mz);
void   hc_push_yz(DC *d, const double p[3], const double ey[3], const double ez[3]);
/* (HM10b3b3: ...its x the unit normal: a thin module keeps its thickness on any frame) */
void   hc_push_yzn(DC *d, const double p[3], const double ey[3], const double ez[3]);
void   hc_push_along(DC *d, const double p[3], const double dir[3]);   /* x along dir, y as near up as that allows */
void   hc_pop(DC *d);
/* a run on a wall (its face m.(x, z) = at, along e from sa to sb, at height y, `out` proud): the frame at the end the kit's x
 * runs from; returns the run's length */
double hc_push_run_wall(DC *d, const double m[2], const double e[2], double at, double sa, double sb, double y, double out);
/* the stretches of [a, b] along p0 + dir t where the point (offset by off) is clear of every solid */
int    hc_clear_runs(const Ctx *C, const double p0[3], const double dir[3], const double off[3], double a, double b,
                     double step, double minLen, Ival *out, int max);
/* whether a window (margin about it) or a front door's surround stands at s along a wall of normal m, face at, y0..y1 */
int    hc_window_near(const DC *d, const double m[2], double at, double s, double y0, double y1, double margin);
/* eaves edge e's fascia line: t0..t1 along d from R->F.p[e] */
void   hc_eaves_line(const Roof *R, int e, double d[2], double *len, double *t0, double *t1);
int    hc_is_house_body(int role);
/* the occupancy: a box taken, and whether a box is free of every taken one */
void   hc_occupy(DC *d, const double lo[3], const double hi[3]);
int    hc_free(const DC *d, const double lo[3], const double hi[3]);

/* home_region.c (HM5b2): the other regions' pieces that are not a window, a door, a post or a roof's edge (a gatehouse's
 * ornament, couplets and lanterns, the five-foot way's columns and pilasters, a car porch, a gable's roundel, a slat screen,
 * hazard sleeves and mailboxes), after the posts and before the balconies */
void   hs_region(DC *d);

/* home_roof_wear.c (HM6d2): a roof's wear by its unit's upkeep (after the retrofit layer, keeping clear of it): tarps and
 * their weights, weights on sheet roofs (kit), patches of newer tiles and slipped tiles (Ctx.patch: the shell's faces) */
void   hs_roof_wear(DC *d);

/* home_retrofit.c: the shared retrofit kit set down on a unit's house (after the character layer) */
void   hs_retrofit(DC *d);
/* home_retrofit.c: the dishes' aim at the city's satellite (the row's frame; 0 where it is too low) and a dish set down at p
 * (its clamp) aimed there (HM8b2: the blocks' kit's too) */
int    hc_dish_aim(const HGraph *g, double aim[2], double *elev);
void   hc_dish_place(DC *d, int u, const double p[3], const double aim[2], double el, float size);
/* home_block_kit.c (HM8b2): the regions' kits on a block of flats (after its balconies' rails, home_shell_block.c hs_blocks) */
void   hs_block_kit(DC *d);
/* home_block_lived.c (HM8b3): a block lived in: the parapets' streaks (after the kit's drips), the galleries', void decks' and
 * balconies' lamps, letter-box banks */
void   hs_block_streaks(DC *d);
void   hs_block_lamps(DC *d);
void   hs_block_letters(DC *d);
void   hs_block_slogan(DC *d);    /* HM9a3 (G3) */
void   hs_block_planted(DC *d);   /* HM9a3 (F3) */
void   hs_block_bins(DC *d);

/* home_balcony.c (HM5e2): the balconies' rails, glazing, consoles and what owners put on them (before the retrofit layer,
 * which keeps out of them) */
void   hs_balconies(DC *d);
/* home_bound.c (HM5e3): the boundaries' tops, the gates' leaves, gate lanterns, razor wire, stoop rails (after the
 * balconies, before the retrofit layer, which keeps off them) */
void   hs_bounds(DC *d);
/* home_bound.c: a drawn boundary's stretches between its piers (its centreline from s0 to s1 along (dx, dz) from (ox, oz)) */
typedef struct HBRun { double s0, s1; } HBRun;
int    home_bound_runs(const HGraph *g, const HBound *b, const HPier *P, int np, double *ox, double *oz, double *dx, double *dz, HBRun *out, int max);
/* home_back.c (HM7b1b): the fences, the spikes, starter bars, the doors and gates behind the front (called by hs_bounds) */
void   hs_backs(DC *d);
void   hs_things(DC *d);   /* HM7b2: sheds, lean-tos, lines, dryers, bottles, drums (home_things.c) */
/* home_insert.c (HM5c2): the insertions' lights, screens, cages and plants (after the boundaries, before the retrofit layer,
 * which keeps clear of them) */
void   hs_inserts(DC *d);
/* home_insert_roof.c (HM5c2c2): an unfinished storey's starter bars and ladder, a roof room's lights and plants (called by
 * hs_inserts for insertion idx); the stubs' bars on every unit's roof */
void   hs_roof_insert(DC *d, const HInsert *in, int idx);
void   hs_stubs(DC *d);
/* home_insert.c: what a region's owners hang under and put on top of their insertions (lights, trailing plants' chances) */
void   hc_region_dress(int region, float *light, float *trail);
