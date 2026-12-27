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
/* What a facade carries of the plate behind it, whatever its building's shape: faces are the outline's, then those of its courtyard (hole,
 * nh 0: none), from nh's first on. w as above; code (0 to 126) goes in the core's place, with 64 for a cut corner's face, and extra
 * (under OT_EXTRAS) holds what of the shape the widths don't tell (tile_rules.h: otSite). core: the section's (BSection.core). False if
 * its floors can't be tiled for their shape; one that can may still be too small or too thin (office_site_plate). */
typedef struct OfficeSite { uint32_t w[3]; int code, extra; } OfficeSite;
#define OFFICE_CODE_RECT 52   /* = OT_AUTO: codes up to it are a rectangle's, which its three widths tell all of */
bool office_site(const float *x, const float *z, int n, const float *hx, const float *hz, int nh, int k, int core, OfficeSite *s);
/* Where a plate's core stands (core: tile_rules.h's OT_CORE_* scheme * 4 + face), its rect in the plate's frame (x0, z0,
 * x1, z1, 1/16 m; x along face 0 from its start, its corner's cut away, z in). False if the plate can't hold it there.
 * wall (may be NULL): the faces it stands against, a bit each. */
bool office_core_rect(int a16, int b16, int cut16, int core, int r[4], int *wall);
/* The faces the core stands against, a bit each, where the plate can't hold its tower's and the rules choose (OT_AUTO). 0 for one laid out in two halves,
 * whose cores each have their own. */
int  office_auto_walls(uint32_t seed, int section, int a16, int b16, int cut16);
int  office_cut16(int diag16);   /* how far a cut corner's face reaches along each full one (OfficeRect.diag) */
#define OFFICE_CORE_SCHEMES 13   /* = OT_CORE_SCHEMES */
/* Where a plate's lifts let you out, the same on every floor of the section (tile_rules.h: the hall's tile): the face the hall
 * looks out of, the doors (one or two), how far their middle is along that face (m, as r above: the plate's frame) and how far
 * apart they stand. False if the plate has no tiles. */
typedef struct OfficeHall { int face, at, lifts; float u, pitch; } OfficeHall;   /* at: the first bay of the face's run it takes */
bool office_hall(uint32_t seed, int section, int a16, int b16, int cut16, int core, OfficeHall *h);
/* Everywhere else on the plate a hall's tile could stand instead, one bay or two of any face the core leaves free and clear of the
 * stretch some floors open: where the lifts of another stretch of floors could let out (src/gen/building_lifts.c). The hall's own
 * place first. How many. */
int  office_halls(uint32_t seed, int section, int a16, int b16, int cut16, int core, OfficeHall *out, int max);
/* One of those places as a facade and a tower's floors carry it (tile_rules.h: otHallAt; under 255). 0: the plate's own. */
#define OFFICE_HALL_CODE(FACE, LIFTS, AT) (1 + (FACE) + 4 * ((LIFTS) - 1) + 8 * (AT))
#define OFFICE_LIFT 2.5f     /* a lift's shaft, square (m): the halls' modules have their doors as far apart (floor_gen.c) */
