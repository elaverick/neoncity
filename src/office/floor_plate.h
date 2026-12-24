#pragma once
#include <stdbool.h>
#include <stdint.h>

/* A tower section's outline read as an office floor's plate (docs/explorable-interiors-target.md, "The tiled floor"),
 * apart from floor_tiles.c because the city's mesher needs it and nothing else of the floors: what each facade
 * carries, for the shader to plan the same tiles behind every one of them (tile_rules.h: otFace, otPlan). */

/* A rectangle, its corners square or cut alike: f0 its first full face, own[] the full faces' widths (f0's, and the next
 * one's) and diag the cut corners' own faces' (0: square), in 1/16 m; how far a cut reaches along a full face (m),
 * and the direction f0 runs in. */
typedef struct OfficeRect { int f0, own[2], diag; float cut, ex, ez; } OfficeRect;

/* False if the outline (the building generator's winding: each face's inside on the side its next one runs to) is
 * neither. */
bool office_rect_outline(const float *x, const float *z, int n, OfficeRect *r);
/* What face k of such an outline carries for otFace: its own, the next and the previous width in 1/16 m, the same for
 * faces that are alike, and whether it is a cut corner's. */
bool office_facade(const float *x, const float *z, int n, int k, uint32_t w[3], bool *diag);
/* Where a plate's core stands (core: tile_rules.h's OT_CORE_* scheme * 4 + face), its rect in the plate's frame (x0, z0,
 * x1, z1, 1/16 m; x along face 0 from its start, its corner's cut away, z in). False if the plate can't hold it there.
 * wall (may be NULL): the faces it stands against, a bit each. */
bool office_core_rect(int a16, int b16, int cut16, int core, int r[4], int *wall);
int  office_cut16(int diag16);   /* how far a cut corner's face reaches along each full one (OfficeRect.diag) */
#define OFFICE_CORE_SCHEMES 13   /* = OT_CORE_SCHEMES */
/* Where a plate's lifts let you out, the same on every floor of the section (tile_rules.h: the hall's tile): the face the hall
 * looks out of, the doors (one or two), how far their middle is along that face (m, as r above: the plate's frame) and how far
 * apart they stand. False if the plate has no tiles. */
typedef struct OfficeHall { int face, lifts; float u, pitch; } OfficeHall;
bool office_hall(uint32_t seed, int section, int a16, int b16, int cut16, int core, OfficeHall *h);
#define OFFICE_LIFT 2.5f     /* a lift's shaft, square (m): the halls' modules have their doors as far apart (floor_gen.c) */
