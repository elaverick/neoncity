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
#define PROBE_OUT     1000.0  /* a ray's length that went out: past this, and by how much, how far off the glass is */
/* a volume's frames before it gathers (EI7c): its probes move clear of what stands about them, then are judged where they stand */
#define PROBE_MOVES   16
#define PROBE_JUDGED  8
#define PROBE_BEFORE  (PROBE_MOVES + PROBE_JUDGED)
/* what a probe is then (probe/volumes.glsl: probeState) */
#define PROBE_AWAKE   0
#define PROBE_ASLEEP  1       /* nothing near enough to be lit by it: it gathers one frame in PROBE_TURNS */
#define PROBE_INSIDE  2       /* it couldn't get out of something solid, and lights nothing */
#define PROBE_TURNS   8
/* in the list of probes: one that stands in the core or out of the glass: only cleared */
#define PROBE_OFF     0x80000000u
/* the check (NEONCITY_PROBE_CHECK) */
#define PROBE_POINTS  4096
#endif
