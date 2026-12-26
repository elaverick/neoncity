#ifndef PROBE_SHAPE_H
#define PROBE_SHAPE_H
/* The shape of the office floors' light probes (explorable interiors EI7), shared by C (src/office/floor_probes.h,
 * src/render/probe_gpu.c) and the shaders (shaders/probe/volumes.glsl): #defines only. */
#define PROBE_VOLUMES 3       /* the floor, then the lifts' two cars */
#define PROBES_FLOOR  4096    /* the most a floor has, those in its core and all (floor_lab's largest: 2376) */
#define PROBES_CAR    64      /* and a car */
#define PROBE_COUNT   (PROBES_FLOOR + 2 * PROBES_CAR)
#define PROBE_COLS    64      /* the atlases': probe i's tile is (i % PROBE_COLS, i / PROBE_COLS) */
#define PROBE_ROWS    (PROBE_COUNT / PROBE_COLS)
#define PROBE_RAYS    128     /* a probe's, a frame */
#define PROBE_IRR     8       /* a tile's texels a side, without the border of one round it: of the light, */
#define PROBE_DEP     16      /* and of the distances */
/* a volume's gather this frame */
#define PROBE_OFF     0x80000000u   /* in the list of probes: one that stands in something solid: only cleared */
/* the check (NEONCITY_PROBE_CHECK) */
#define PROBE_POINTS  4096
#endif
