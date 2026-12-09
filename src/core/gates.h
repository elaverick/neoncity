#ifndef GATES_SHARED_H
#define GATES_SHARED_H

#include <math.h>

/* HM7b1c: the houses' gates and doors that the walker opens by hand (E), and
 * Britain's lanes' gated entries. One definition of how a leaf moves, shared
 * by the collision (src/app/house_gates.c) and the drawing (src/render/kit_gpu.c,
 * which turns a leaf's kit instances about its hinge).
 *
 * A leaf, shut, runs from its hinge along a (unit, horizontal) for len metres.
 * Open by e (0 shut .. 1 open, eased), it is turned about the vertical through
 * its hinge by angle * e radians, signed (gate_turn), or, sliding, moved by
 * slide * e along its slide's way. */

#define GATE_MAX_LEAVES 2
#define GATE_OPEN_TIME  1.1f    /* seconds to open or shut */
#define GATE_REACH      2.0f    /* m: the E key reaches a gate's leaves this far from the eye's foot */
#define GATE_LEAF_HALF  0.03f   /* a leaf's half thickness to the walker */

/* (x, z) turned by angle: x' = x cos - z sin, z' = x sin + z cos (with angle +pi/2, a turns to (-a.z, a.x)) */
static inline void gate_turn(float angle, float x, float z, float *ox, float *oz) {
    const float c = cosf(angle), s = sinf(angle);
    *ox = x * c - z * s;
    *oz = x * s + z * c;
}

/* The sign of the angle that turns a towards o (square to it). */
static inline float gate_sign(float ax, float az, float ox, float oz) { return ax * oz - az * ox >= 0.0f ? 1.0f : -1.0f; }

static inline float gate_eased(float t) { return t * t * (3.0f - 2.0f * t); }

#endif
