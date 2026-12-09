#include "house_gates.h"
#include "layouts.h"
#include "gates.h"

/* HM7b1c (~/.claude/plans/residential-buildings.md "HM7b1c"). The gates near the walker are gathered from the 3 x 3
 * chunks' layouts each frame; the ones that have been moved (opening, open, shutting) keep a state of their own by key
 * until they come to rest shut again or the walker leaves their chunks. */

#define NEAR_RANGE  8.0     /* m: gates whose leaves' hinges are this near the walker are gathered */
#define NEAR_MAX    256
#define STATE_MAX   256

typedef struct GateState {
    HouseGate g;
    int       cx, cz;     /* the chunk whose layout holds it */
    float     open;       /* 0 shut .. 1 open, before easing */
    float     target;     /* where it is going: 0 or 1 */
} GateState;

static HouseGate g_near[NEAR_MAX];
static int       g_nnear;
static GateState g_state[STATE_MAX];
static int       g_nstate;
static float     g_rest;

void  house_gates_set_rest(float open) { g_rest = clampf(open, 0.0f, 1.0f); }
float house_gates_rest(void) { return g_rest; }

static GateState *state_of(uint32_t key) {
    for (int i = 0; i < g_nstate; ++i) if (g_state[i].g.key == key) return &g_state[i];
    return NULL;
}
static float open_of(const HouseGate *g) {
    const GateState *s = state_of(g->key);
    return s ? s->open : g_rest;
}

/* A leaf where it stands, open by e (eased): from (ax, az) to (bx, bz) */
static void leaf_at(const GateLeaf *l, float e, double *ax, double *az, double *bx, double *bz) {
    float dx, dz;
    gate_turn(l->angle * e, l->a[0], l->a[1], &dx, &dz);
    *ax = l->h[0] + l->slide[0] * e; *az = l->h[1] + l->slide[1] * e;
    *bx = *ax + dx * l->len; *bz = *az + dz * l->len;
}

/* The point of segment a-b nearest (x, z), and how far */
static double seg_near(double x, double z, double ax, double az, double bx, double bz, double *qx, double *qz) {
    const double ex = bx - ax, ez = bz - az, l2 = ex * ex + ez * ez;
    double t = l2 > 0.0 ? ((x - ax) * ex + (z - az) * ez) / l2 : 0.0;
    t = t < 0.0 ? 0.0 : t > 1.0 ? 1.0 : t;
    *qx = ax + t * ex; *qz = az + t * ez;
    return sqrt((x - *qx) * (x - *qx) + (z - *qz) * (z - *qz));
}

/* How near a gate's leaves come to (x, z) open by e (eased) */
static double gate_dist(const HouseGate *g, float e, double x, double z, double *qx, double *qz) {
    double best = 1e30;
    for (int k = 0; k < g->nleaf; ++k) {
        double ax, az, bx, bz, px, pz;
        leaf_at(&g->leaf[k], e, &ax, &az, &bx, &bz);
        const double d = seg_near(x, z, ax, az, bx, bz, &px, &pz);
        if (d < best) { best = d; if (qx) { *qx = px; *qz = pz; } }
    }
    return best;
}

static int at_height(const HouseGate *g, double feet) { return feet > g->y - 1.0 && feet < g->y + g->height + 0.5; }

uint32_t house_gates_update(const Player *p, bool use, float dt) {
    uint32_t used = 0;
    const int ccx = (int)floor(p->feet[0] / CHUNK_SIZE), ccz = (int)floor(p->feet[2] / CHUNK_SIZE);
    /* forget the gates whose chunks the walker has left */
    for (int i = 0; i < g_nstate;)
        if (abs(g_state[i].cx - ccx) > 1 || abs(g_state[i].cz - ccz) > 1) g_state[i] = g_state[--g_nstate];
        else ++i;
    /* the gates near */
    g_nnear = 0;
    for (int dz = -1; dz <= 1; ++dz)
        for (int dx = -1; dx <= 1; ++dx) {
            const BlockLayout *L = layouts_get(ccx + dx, ccz + dz);   /* valid until the next: copied at once */
            for (int i = 0; i < L->ngate && g_nnear < NEAR_MAX; ++i) {
                const HouseGate *g = &L->gate[i];
                const double hx = g->leaf[0].h[0] - p->feet[0], hz = g->leaf[0].h[1] - p->feet[2];
                if (hx * hx + hz * hz > NEAR_RANGE * NEAR_RANGE) continue;
                g_near[g_nnear++] = *g;
                GateState *s = state_of(g->key);
                if (s) { s->g = *g; s->cx = ccx + dx; s->cz = ccz + dz; }
            }
        }
    /* the action key: the gate the walker faces within reach (its leaves where they stand now), the nearest in front */
    if (use) {
        const double ex = p->feet[0], ez = p->feet[2];
        float fx = p->fwd.x, fz = p->fwd.z;
        const float fl = sqrtf(fx * fx + fz * fz);
        if (fl > 1e-4f) { fx /= fl; fz /= fl; }
        int best = -1;
        double bestScore = 1e30;
        for (int i = 0; i < g_nnear; ++i) {
            const HouseGate *g = &g_near[i];
            if (!at_height(g, p->feet[1])) continue;
            double qx, qz;
            const double d = gate_dist(g, gate_eased(open_of(g)), ex, ez, &qx, &qz);
            if (d > GATE_REACH) continue;
            const double facing = d > 1e-6 ? (fx * (qx - ex) + fz * (qz - ez)) / d : 1.0;
            if (facing < 0.3 && d > 0.7) continue;
            const double score = d * (2.0 - facing);
            if (score < bestScore) { bestScore = score; best = i; }
        }
        if (best >= 0) {
            GateState *s = state_of(g_near[best].key);
            if (!s && g_nstate < STATE_MAX) {
                s = &g_state[g_nstate++];
                s->g = g_near[best];
                s->cx = (int)floor(s->g.leaf[0].h[0] / CHUNK_SIZE); s->cz = (int)floor(s->g.leaf[0].h[1] / CHUNK_SIZE);
                s->open = s->target = g_rest;
            }
            if (s) { s->target = s->target > 0.5f ? 0.0f : 1.0f; used = s->g.key; }
        }
    }
    /* moving: towards its target, unless a leaf would strike the walker where it did not before */
    for (int i = 0; i < g_nstate;) {
        GateState *s = &g_state[i];
        if (s->open != s->target) {
            const float next = s->open + clampf(s->target - s->open, -dt / GATE_OPEN_TIME, dt / GATE_OPEN_TIME);
            const float r = 0.3f + GATE_LEAF_HALF;   /* (the walker's radius, and the leaf's) */
            const int touch = at_height(&s->g, p->feet[1]) &&
                              gate_dist(&s->g, gate_eased(next), p->feet[0], p->feet[2], NULL, NULL) < r &&
                              gate_dist(&s->g, gate_eased(next), p->feet[0], p->feet[2], NULL, NULL) <
                              gate_dist(&s->g, gate_eased(s->open), p->feet[0], p->feet[2], NULL, NULL);
            if (!touch) s->open = next;
        }
        /* at rest where every gate rests: no state of its own */
        if (s->open == s->target && s->open == g_rest) g_state[i] = g_state[--g_nstate];
        else ++i;
    }
    return used;
}

/* Push a circle out of the segment a-b, `half` thick. */
static void push_out_segment(double *x, double *z, double ax, double az, double bx, double bz, float half) {
    double qx, qz;
    const double d = seg_near(*x, *z, ax, az, bx, bz, &qx, &qz);
    if (d >= half || d < 1e-9) return;
    *x = qx + (*x - qx) * half / d;
    *z = qz + (*z - qz) * half / d;
}

void house_gates_collide(double *x, double *z, double feet, float r) {
    for (int i = 0; i < g_nnear; ++i) {
        const HouseGate *g = &g_near[i];
        if (!at_height(g, feet)) continue;
        const float e = gate_eased(open_of(g));
        for (int k = 0; k < g->nleaf; ++k) {
            double ax, az, bx, bz;
            leaf_at(&g->leaf[k], e, &ax, &az, &bx, &bz);
            push_out_segment(x, z, ax, az, bx, bz, r + GATE_LEAF_HALF);
        }
    }
}

int house_gates_frame(uint32_t *keys, float *open, int max) {
    int n = 0;
    for (int i = 0; i < g_nstate && n < max; ++i) { keys[n] = g_state[i].g.key; open[n++] = gate_eased(g_state[i].open); }
    return n;
}
