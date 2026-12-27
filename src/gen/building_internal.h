#pragma once
#include "building.h"
#include "gen_common.h"
#include "hash.h"
#include "mathlib.h"
#include <stdarg.h>

/* Shared between the building generator's files (src/gen/building*.c). Not
 * part of the public interface in building.h.
 *
 *   building.c             names, districts, roofs and doors, validation, the driver (bgen_build)
 *   building_poly.c        simple polygons: area, containment, distance, triangulation
 *   building_archetypes.c  the footprint grammar and the building grammar's archetypes
 *   building_core.c        where the office towers' cores stand
 *   building_lifts.c       which lifts go where in them: banks by height, a change of lifts part way up
 *   building_industry.c    industrial plants and electrical substations: their grammar and rules */

/* ---------------------------------------------------------------------------
 * Shared definitions
 * ------------------------------------------------------------------------- */

enum { FAM_RECT = 0, FAM_CHAMFER, FAM_L, FAM_T, FAM_U, FAM_CROSS, FAM_DRUM, FAM_COURT, FAM_COUNT };
/* p1/p2 are proportions of w/d, so scaling a spec keeps its shape. quarter
 * turns the feature (notch, bar, opening) towards another side; w and d are
 * the extents after that turn. */
typedef struct FootSpec { int fam, quarter; float w, d, p1, p2, ang, cx, cz; } FootSpec;
typedef struct Ctx {
    const Building *b;
    BGraph *g;
    BLog   *log;
    float   W, D;          /* site extents */
    float   H;             /* target height above the sidewalk */
    float   minW;          /* no section above the ground floor narrower (bgen_min_width) */
    int     N;             /* floors above the ground floor */
    int     frontage;
    Rng     ra, rf, rh, rs, rr, rd;   /* archetype, footprint, heights, surfaces, roofs, doors */
    uint8_t defWin, defPal, defBands, defFins, defLed;
} Ctx;

/* ---------------------------------------------------------------------------
 * Functions, by the file that defines them
 * ------------------------------------------------------------------------- */

/* building_poly.c */
void loop_add(BLoop *l, float x, float z);
void loop_orient(BLoop *l, int outer);
float loop_dist2(const BLoop *l, float x, float z, float *qx, float *qz, float best);
int loop_simple(const BLoop *l);
float loop_min_edge(const BLoop *l);
float loop_perimeter(const BLoop *l);
void loop_bounds(const BLoop *l, float *x0, float *z0, float *x1, float *z1);
int loops_intersect(const BLoop *a, const BLoop *b);
int loop_convex(const BLoop *l);

/* building_archetypes.c */
void make_foot(const FootSpec *s, BFoot *f);
float lvl(const Ctx *c, int k);
int pick(Rng *r, const float *w, int n);
int add_sec(Ctx *c, int type, float y0, float y1, const BFoot *f, int b0, int b1);
FootSpec site_spec(Ctx *c, int fam, float margin);
int arch_office(Ctx *c);
int arch_skyscraper(Ctx *c);
int arch_projection(Ctx *c);
int arch_twin(Ctx *c);
int arch_gateway(Ctx *c);
int arch_arcology(Ctx *c);
int arch_shophouse(Ctx *c);
int arch_housing(Ctx *c, int point);
int arch_shed(Ctx *c);
int add_support(Ctx *c, int type, int sec, float x0, float y0, float z0, float x1, float y1, float z1, float size);

/* building_core.c. For building_lifts.c: a section's core were it to stand where `core` says (BSection.core), and everywhere its floors
 * could have a hall, their own first; how ill such a place suits the plate, whatever it stands on (below 0: it won't do); does
 * section i stand, by way of others, on section j? */
int   core_halls(const BGraph *g, int i, int core, BCore *c, BHall *out, int max);
float core_suits(const BGraph *g, const Building *b, int i, int core);
int   core_stacked(const BGraph *g, int i, int j);

/* building_industry.c */
int arch_plant(Ctx *c, int simplify);
int arch_substation(Ctx *c, int simplify);
/* A plant's or substation's own rules (section 11), after the general ones. */
int industry_validate(const BGraph *g, const Building *b, BLog *log);
/* Sections that may touch: a vessel and the frame bracing it, a deck and a vessel through it. */
int industry_tied(const BGraph *g, int i, int j);
