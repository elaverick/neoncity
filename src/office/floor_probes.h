#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "probe_shape.h"

/* Where an office floor's light probes stand (explorable interiors EI7a; docs/explorable-interiors-target.md, "The bounced
 * light"): a grid over its plate, in the plate's frame (floor_tiles.h: x along face 0, z in) with y over the slab, never more than
 * PROBE_STEP apart along the floor and PROBE_LAYERS of them up to what is seen overhead (more where that is two storeys up: PROBE_RISE). The grid fits its box, a probe in the
 * middle of each cell: the outermost are half a step in from the glass, the lowest half a step up.
 *
 * It takes nothing for granted about the floor but its outline and what is solid to the slab: whatever walls stand on it, a point is
 * lit by the probes that can see it (shaders/probe/volumes.glsl). */
#define PROBE_STEP    1.5f    /* m */
#define PROBE_LAYERS  3
#define PROBE_RISE    1.25f   /* m: in a room higher than PROBE_LAYERS of this and a half they are about this far apart upwards, if there are enough of them */
#define PROBE_WALL    0.03f   /* m: nearer to the core than this, or in it, one is off */

typedef struct ProbeGrid {
    int   n[3];               /* along x, up, along z; probe (i, j, k) is i + n[0] * (j + n[1] * k) */
    float step[3];            /* m; it stands at ((i + 0.5) step[0], (j + 0.5) step[1], (k + 0.5) step[2]) */
    int   count;
} ProbeGrid;

/* A grid where it stands, in a chunk: its corner (y the world's), and the ways its x and z run there (x and z of each). */
typedef struct ProbeBox {
    ProbeGrid grid;
    float     at[3], ax[4];
    const uint8_t *off;       /* grid.count of them, 1 for a probe that is off; NULL: none is */
} ProbeBox;

struct OfficeFloor;
/* A box's grid, from its corner. most: no farther apart than this along x and z. */
ProbeGrid probe_box(float x, float y, float z, float most, int layers);
/* A floor's. top: what is overhead. off: PROBES_FLOOR of them, or NULL: 1 where one would stand in something solid, or out of the glass.
 * Returns how many are on, 0 if it needs too many. */
int  probe_floor(const struct OfficeFloor *f, float top, ProbeGrid *g, uint8_t *off);
void probe_at(const ProbeGrid *g, int i, float p[3]);
