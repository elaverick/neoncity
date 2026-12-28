#include "change_floor.h"
#include "floor_plate.h"
#include "hash.h"
#include "lift_shape.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* The change floor's plan: see change_floor.h.
 *
 * What the lifts need comes first and never moves: the core, their shafts, the floor before their doors. Then, in turn, each where it does best of
 * all the places it could go: the stairs and the lavatory, the columns, the desk, the coffee, and somewhere to sit. Nothing is put where it would cut a hall
 * off from the lobby's lifts, or anything already there from the floor. */

const float CHANGE_DIR[4][2] = { { 0, 1 }, { 1, 0 }, { 0, -1 }, { -1, 0 } };
const char *const CHANGE_PIECES[CP_COUNT] = { "desk", "coffee", "lounge", "sofa", "bench", "table", "column" };

#define STEP     0.2f     /* the walked grid's cells */
#define MAIN_WAY 0.6f     /* half of a way from hall to hall */
#define WALKER   0.36f    /* half of any other */
#define STRIP    2.5f     /* the floor before a hall's doors that is left free */
#define WALL     0.12f    /* the lavatory's walls */
#define WC_CEIL  2.7f
#define WC_DOOR  0.95f    /* the doorways */
#define DOOR_TOP 2.12f
#define GLASS    0.30f    /* what stands at the glass stands this far off it */
#define SIDE_WAY 1.3f     /* the least there is to be between the glass and what is built beside the core */
#define COLUMN   0.5f

typedef struct Spot { float x, z; } Spot;
typedef struct Work {
    ChangeFloor *f;
    int        w, d;
    uint8_t   *wide, *narrow, *mark;   /* 1: a body that wide can't stand there */
    int       *queue, *from;
    ChangeRect solid[256]; int nsolid;
    ChangeRect keep[64];   int nkeep;  /* floor to be left free */
    Spot       reach[64];  int nreach; /* what is there already is got at from here */
    Spot       hall[CHANGE_HALLS];
    int        arrive;                 /* the hall you come out of */
} Work;

static float minf_(float a, float b) { return a < b ? a : b; }
static float maxf_(float a, float b) { return a > b ? a : b; }
static bool over(const ChangeRect *a, const ChangeRect *b, float eps) { return a->x0 < b->x1 - eps && b->x0 < a->x1 - eps && a->z0 < b->z1 - eps && b->z0 < a->z1 - eps; }
static ChangeRect grown(const ChangeRect *r, float m) { return (ChangeRect){ r->x0 - m, r->z0 - m, r->x1 + m, r->z1 + m }; }
static ChangeRect span(float ax, float az, float bx, float bz) { return (ChangeRect){ minf_(ax, bx), minf_(az, bz), maxf_(ax, bx), maxf_(az, bz) }; }
static void *need(void *p) {
    if (!p) { fprintf(stderr, "out of memory planning a change floor\n"); abort(); }
    return p;
}

/* A rect before a wall at (x, z) that looks along n: u0 to u1 along (-nz, nx), v0 to v1 out of it. */
static ChangeRect before(float x, float z, float nx, float nz, float u0, float u1, float v0, float v1) {
    return span(x - nz * u0 + nx * v0, z + nx * u0 + nz * v0, x - nz * u1 + nx * v1, z + nx * u1 + nz * v1);
}
static Spot hall_mid(const ChangeHall *h) { return (Spot){ 0.5f * (h->x[0] + h->x[h->lifts - 1]), 0.5f * (h->z[0] + h->z[h->lifts - 1]) }; }
static float hall_half(const ChangeHall *h) { return 0.5f * (hypotf(h->x[h->lifts - 1] - h->x[0], h->z[h->lifts - 1] - h->z[0]) + OFFICE_LIFT); }
static ChangeRect core_of(const ChangeSite *s) { return (ChangeRect){ s->core[0], s->core[1], s->core[2], s->core[3] }; }

/* How far a hall's doors are inside rect r, out of them (0: not at all, or at its face). */
static float depth_in(const ChangeRect *r, const ChangeHall *h) {
    const Spot m = hall_mid(h);
    const float x = m.x + h->nx * 0.05f, z = m.z + h->nz * 0.05f;
    if (x <= r->x0 || x >= r->x1 || z <= r->z0 || z >= r->z1) return 0.0f;
    return h->nx > 0.5f ? r->x1 - m.x : h->nx < -0.5f ? m.x - r->x0 : h->nz > 0.5f ? r->z1 - m.z : m.z - r->z0;
}

/* Is a rect on the plate, m clear of its glass? */
static bool on_plate(const ChangeSite *s, const ChangeRect *r, float m) {
    if (r->x0 < m - 1e-3f || r->z0 < m - 1e-3f || r->x1 > s->a - m + 1e-3f || r->z1 > s->b - m + 1e-3f) return false;
    return s->cut <= 0.0f || minf_(r->x0, s->a - r->x1) + minf_(r->z0, s->b - r->z1) >= s->cut + m * 1.41421356f - 1e-3f;
}

/* ----------------------------------------------------------- walking it --- */

static int cell_of(const Work *w, float x, float z) {
    int i = (int)floorf(x / STEP), j = (int)floorf(z / STEP);
    i = i < 0 ? 0 : i >= w->w ? w->w - 1 : i; j = j < 0 ? 0 : j >= w->d ? w->d - 1 : j;
    return j * w->w + i;
}
static void block_out(const Work *w, uint8_t *m, const ChangeRect *r, float body) {
    const int i0 = (int)maxf_(floorf((r->x0 - body) / STEP), 0.0f), j0 = (int)maxf_(floorf((r->z0 - body) / STEP), 0.0f);
    const int i1 = (int)minf_(floorf((r->x1 + body) / STEP), (float)(w->w - 1)), j1 = (int)minf_(floorf((r->z1 + body) / STEP), (float)(w->d - 1));
    for (int j = j0; j <= j1; ++j)
        for (int i = i0; i <= i1; ++i) {
            const float x = ((float)i + 0.5f) * STEP, z = ((float)j + 0.5f) * STEP;
            const float dx = maxf_(maxf_(r->x0 - x, x - r->x1), 0.0f), dz = maxf_(maxf_(r->z0 - z, z - r->z1), 0.0f);
            if (dx * dx + dz * dz < body * body) m[j * w->w + i] = 1;
        }
}
static void glass_out(const Work *w, uint8_t *m, float body) {
    for (int j = 0; j < w->d; ++j)
        for (int i = 0; i < w->w; ++i) {
            const float x = ((float)i + 0.5f) * STEP, z = ((float)j + 0.5f) * STEP;
            const ChangeRect p = { x, z, x, z };
            m[j * w->w + i] = !on_plate(&w->f->site, &p, body + 0.1f);
        }
}
/* Everywhere that can be got to from a spot, 1 in mark; from: the cell each was come to from. */
static void walk_from(Work *w, const uint8_t *m, Spot at) {
    memset(w->mark, 0, (size_t)(w->w * w->d));
    int head = 0, tail = 0, s = cell_of(w, at.x, at.z);
    if (m[s]) {   /* the nearest free one to it */
        float best = 0.6f;
        for (int j = -3; j <= 3; ++j)
            for (int i = -3; i <= 3; ++i) {
                const int c = cell_of(w, at.x + STEP * (float)i, at.z + STEP * (float)j);
                const float r = STEP * hypotf((float)i, (float)j);
                if (!m[c] && r < best) { best = r; s = c; }
            }
        if (m[s]) return;
    }
    w->mark[s] = 1; w->from[s] = -1; w->queue[tail++] = s;
    while (head < tail) {
        const int c = w->queue[head++], ci = c % w->w, cj = c / w->w;
        static const int DI[4] = { 1, -1, 0, 0 }, DJ[4] = { 0, 0, 1, -1 };
        for (int e = 0; e < 4; ++e) {
            const int i = ci + DI[e], j = cj + DJ[e], k = j * w->w + i;
            if (i < 0 || j < 0 || i >= w->w || j >= w->d || m[k] || w->mark[k]) continue;
            w->mark[k] = 1; w->from[k] = c;
            w->queue[tail++] = k;
        }
    }
}
/* The cell of a spot, or of the nearest within 0.3 m that was reached; -1: none. */
static int got_to(const Work *w, Spot at) {
    int best = -1;
    float least = 0.31f;
    for (int j = -2; j <= 2; ++j)
        for (int i = -2; i <= 2; ++i) {
            const float x = at.x + STEP * (float)i, z = at.z + STEP * (float)j, r = STEP * hypotf((float)i, (float)j);
            if (x < 0.0f || z < 0.0f || x > w->f->site.a || z > w->f->site.b || r >= least) continue;
            const int c = cell_of(w, x, z);
            if (w->mark[c]) { least = r; best = c; }
        }
    return best;
}

/* Would the floor still work with n more rects on it, and could these m spots be got at? any: one of them is enough. */
static bool works(Work *w, const ChangeRect *r, int n, const Spot *spot, int m, bool any) {
    const size_t size = (size_t)(w->w * w->d);
    uint8_t *t = (uint8_t *)need(malloc(size));
    memcpy(t, w->wide, size);
    for (int k = 0; k < n; ++k) block_out(w, t, &r[k], MAIN_WAY);
    walk_from(w, t, w->hall[w->arrive]);
    bool ok = true;
    for (int k = 0; k < w->f->site.nhall && ok; ++k) ok = got_to(w, w->hall[k]) >= 0;
    if (ok) {
        memcpy(t, w->narrow, size);
        for (int k = 0; k < n; ++k) block_out(w, t, &r[k], WALKER);
        walk_from(w, t, w->hall[w->arrive]);
        for (int k = 0; k < w->nreach && ok; ++k) ok = got_to(w, w->reach[k]) >= 0;
        int got = 0;
        for (int k = 0; k < m; ++k) got += got_to(w, spot[k]) >= 0;
        ok = ok && (any ? got > 0 || !m : got == m);
    }
    free(t);
    return ok;
}
static void add_solid(Work *w, const ChangeRect *r) {
    if (w->nsolid < (int)(sizeof(w->solid) / sizeof(w->solid[0]))) w->solid[w->nsolid++] = *r;
    block_out(w, w->wide, r, MAIN_WAY);
    block_out(w, w->narrow, r, WALKER);
}
static void add_keep(Work *w, ChangeRect r) { if (w->nkeep < 64) w->keep[w->nkeep++] = r; }
static void add_reach(Work *w, Spot s) { if (w->nreach < 64) w->reach[w->nreach++] = s; }

/* ---------------------------------------------------- the core and lifts --- */

static void fill(ChangeFloor *f, ChangeRect r, float top) { if (f->nfill < CHANGE_FILLS) f->fill[f->nfill++] = (ChangeFill){ r, top }; }
static void cut(ChangeFloor *f, int kind, ChangeRect r, float top) { if (f->ncut < CHANGE_CUTS) f->cut[f->ncut++] = (ChangeCut){ r, top, kind }; }

static bool lay_lifts(ChangeFloor *f) {
    const ChangeSite *s = &f->site;
    const ChangeRect core = core_of(s);
    fill(f, core, 0.0f);
    bool any = false;
    for (int k = 0; k < s->nhall; ++k) {
        const ChangeHall *h = &s->hall[k];
        const Spot m = hall_mid(h);
        const float half = hall_half(h), in = depth_in(&core, h);
        const ChangeRect shaft = before(m.x, m.z, h->nx, h->nz, -half, half, -OFFICE_LIFT, 0.0f);
        /* a lift the core doesn't hold has a shaft of its own */
        if (shaft.x0 < core.x0 - 0.12f || shaft.z0 < core.z0 - 0.12f || shaft.x1 > core.x1 + 0.12f || shaft.z1 > core.z1 + 0.12f) fill(f, shaft, 0.0f);
        if (in > 0.0f) cut(f, CV_ALCOVE, before(m.x, m.z, h->nx, h->nz, -half + 0.05f, half - 0.05f, 0.0f, in + 0.02f), CHANGE_ALCOVE);
        for (int i = 0; i < h->lifts; ++i) {
            cut(f, CV_LIFTDOOR, before(h->x[i], h->z[i], h->nx, h->nz, -LIFT_DOOR_HALF - LIFT_CLEAR, LIFT_DOOR_HALF + LIFT_CLEAR, -LIFT_SKIN, 0.01f), LIFT_DOOR_H + LIFT_CLEAR);
            cut(f, CV_SHAFT, before(h->x[i], h->z[i], h->nx, h->nz, -LIFT_SHAFT_HALF, LIFT_SHAFT_HALF, -LIFT_SHAFT_DEEP, -LIFT_SKIN), 0.0f);
        }
        any = any || h->arrives;
    }
    return any;
}

/* ------------------------------------------------- what is solid of it --- */

#define LINES (2 * (CHANGE_FILLS + CHANGE_CUTS))
static void line_add(float *v, int *n, float a) {
    int k = 0;
    while (k < *n && v[k] < a - 0.002f) ++k;
    if (k < *n && v[k] < a + 0.002f) return;
    memmove(v + k + 1, v + k, sizeof(float) * (size_t)(*n - k));
    v[k] = a; ++*n;
}
/* The rects of what is filled and not cut, as few as come of joining cells along x and then alike ones along z. */
static int solid_rects(const ChangeRect *fr, int nf, const ChangeRect *cr, int nc, ChangeRect *out, int max) {
    float xs[LINES], zs[LINES];
    uint8_t in[LINES][LINES];
    int nx = 0, nz = 0, n = 0;
    for (int k = 0; k < nf + nc; ++k) {
        const ChangeRect *r = k < nf ? &fr[k] : &cr[k - nf];
        line_add(xs, &nx, r->x0); line_add(xs, &nx, r->x1);
        line_add(zs, &nz, r->z0); line_add(zs, &nz, r->z1);
    }
    for (int j = 0; j + 1 < nz; ++j)
        for (int i = 0; i + 1 < nx; ++i) {
            const float x = 0.5f * (xs[i] + xs[i + 1]), z = 0.5f * (zs[j] + zs[j + 1]);
            bool full = false;
            for (int k = 0; k < nf && !full; ++k) full = x > fr[k].x0 && x < fr[k].x1 && z > fr[k].z0 && z < fr[k].z1;
            for (int k = 0; k < nc && full; ++k) full = !(x > cr[k].x0 && x < cr[k].x1 && z > cr[k].z0 && z < cr[k].z1);
            in[j][i] = full;
        }
    for (int j = 0; j + 1 < nz; ++j)
        for (int i = 0; i + 1 < nx; ++i) {
            if (!in[j][i]) continue;
            int i1 = i, j1 = j;
            while (i1 + 2 < nx && in[j][i1 + 1]) ++i1;
            for (bool more = true; more && j1 + 2 < nz;) {
                for (int k = i; k <= i1 && more; ++k) more = in[j1 + 1][k] != 0;
                if (more) ++j1;
            }
            for (int q = j; q <= j1; ++q) for (int k = i; k <= i1; ++k) in[q][k] = 0;
            if (n < max) out[n++] = (ChangeRect){ xs[i], zs[j], xs[i1 + 1], zs[j1 + 1] };
        }
    return n;
}

int change_walls(const ChangeFloor *f, int which, ChangeRect *out, int max) {
    ChangeRect fr[CHANGE_FILLS], cr[CHANGE_CUTS];
    int nf = 0, nc = 0;
    for (int k = 0; k < f->nfill; ++k) if (which == CW_ALL || (which == CW_LOW) == (f->fill[k].top > 0.0f)) fr[nf++] = f->fill[k].r;
    for (int k = 0; k < f->ncut; ++k) if (f->cut[k].kind == CV_ALCOVE || f->cut[k].kind == CV_ROOM || f->cut[k].kind == CV_DOOR) cr[nc++] = f->cut[k].r;
    return solid_rects(fr, nf, cr, nc, out, max);
}

/* Fill k over the ledge: it stands back there, but not where there is glass before it, and where it stands against another that goes on up as well it reaches
 * that one, which has stood back too. */
static ChangeRect over_ledge(const ChangeFloor *f, int k) {
    const ChangeSite *s = &f->site;
    ChangeRect r = f->fill[k].r;
    float *side[4] = { &r.x0, &r.z0, &r.x1, &r.z1 };
    const float at[4] = { r.x0, r.z0, r.x1, r.z1 };
    for (int e = 0; e < 4; ++e) {
        const float out = e < 2 ? -1.0f : 1.0f, len = e & 1 ? s->b : s->a;
        if (e < 2 ? at[e] <= 0.3f : at[e] >= len - 0.3f) continue;
        bool on = false;
        for (int q = 0; q < f->nfill && !on; ++q) {
            if (q == k || f->fill[q].top > 0.0f) continue;
            const ChangeRect *o = &f->fill[q].r;
            const float oat[4] = { o->x0, o->z0, o->x1, o->z1 }, lo = maxf_(at[(e + 1) & 1], oat[(e + 1) & 1]), hi = minf_(at[((e + 1) & 1) + 2], oat[((e + 1) & 1) + 2]);
            const float mine = at[((e + 1) & 1) + 2] - at[(e + 1) & 1], its = oat[((e + 1) & 1) + 2] - oat[(e + 1) & 1];
            on = fabsf(oat[(e + 2) & 3] - at[e]) < 2.0f * CHANGE_LEDGE + 0.01f && hi - lo > 0.05f && mine <= its;
        }
        *side[e] += on ? out * (CHANGE_LEDGE + 0.02f) : -out * CHANGE_LEDGE;
    }
    return r;
}

int change_boxes(const ChangeFloor *f, float top, ChangeBox *out, int max) {
    float y[2 * CHANGE_CUTS];
    int ny = 0, n = 0;
    line_add(y, &ny, -0.1f); line_add(y, &ny, CHANGE_LOW); line_add(y, &ny, top);
    for (int k = 0; k < f->ncut; ++k) if (f->cut[k].top > 0.0f) line_add(y, &ny, f->cut[k].top);
    for (int j = 0; j + 1 < ny; ++j) {
        const float mid = 0.5f * (y[j] + y[j + 1]);
        const bool low = mid < CHANGE_LOW;
        ChangeRect fr[CHANGE_FILLS], cr[CHANGE_CUTS], r[128];
        int nf = 0, nc = 0;
        for (int k = 0; k < f->nfill; ++k) {
            if (f->fill[k].top > 0.0f && mid > f->fill[k].top) continue;
            fr[nf++] = low ? f->fill[k].r : over_ledge(f, k);
        }
        for (int k = 0; k < f->ncut; ++k) if (f->cut[k].top <= 0.0f || mid < f->cut[k].top) cr[nc++] = f->cut[k].r;
        const int m = solid_rects(fr, nf, cr, nc, r, 128);
        for (int k = 0; k < m; ++k) {   /* one that goes on up from the layer under it is one box with it */
            bool on = false;
            for (int q = 0; q < n && !on; ++q) {
                ChangeBox *b = &out[q];
                if (b->low != low || fabsf(b->y1 - y[j]) > 0.003f || fabsf(b->r.x0 - r[k].x0) + fabsf(b->r.x1 - r[k].x1) + fabsf(b->r.z0 - r[k].z0) + fabsf(b->r.z1 - r[k].z1) > 0.004f) continue;
                b->y1 = y[j + 1];
                on = true;
            }
            if (!on && n < max) out[n++] = (ChangeBox){ r[k], y[j], y[j + 1], low };
        }
    }
    return n;
}

/* ------------------------------------------- the stairs and the lavatory --- */

typedef struct Block { ChangeRect r; bool inCore; int side, dir; float dx, dz, score; } Block;   /* side: of the core it is on, or opens through; dir: the way its door, at (dx, dz), faces */
#define MAX_BLOCKS 1400

static float jitter(const Work *w, uint32_t a, uint32_t b) { return hash_float(hash3i(w->f->site.seed ^ 0xC4A6u, (int)a, (int)b, w->f->site.section)); }

static ChangeRect door_way(const Block *b, float half, float out) { return before(b->dx, b->dz, CHANGE_DIR[b->dir][0], CHANGE_DIR[b->dir][1], -half, half, 0.03f, out); }
static Spot door_front(const Block *b) { return (Spot){ b->dx + CHANGE_DIR[b->dir][0] * 0.75f, b->dz + CHANGE_DIR[b->dir][1] * 0.75f }; }

/* Is there floor before a block's doorway for its leaf to open over, clear of the walls and the halls? */
static bool door_ok(const Work *w, const Block *b) {
    const ChangeRect r = door_way(b, 0.65f, 1.35f);
    if (!on_plate(&w->f->site, &r, 0.12f)) return false;
    for (int k = 0; k < w->nsolid; ++k) if (over(&r, &w->solid[k], 1e-3f)) return false;
    for (int k = 0; k < w->nkeep; ++k) if (over(&r, &w->keep[k], 0.3f)) return false;
    return true;
}

static int block_places(const Work *w, const float size[][2], int nsize, uint32_t tag, Block *out) {
    const ChangeFloor *f = w->f;
    const ChangeSite *s = &f->site;
    const ChangeRect core = core_of(s);
    ChangeRect hole[CHANGE_HALLS];   /* each hall's shafts, whole, and its alcove */
    int n = 0;
    for (int k = 0; k < s->nhall; ++k) {
        const Spot m = hall_mid(&s->hall[k]);
        hole[k] = before(m.x, m.z, s->hall[k].nx, s->hall[k].nz, -hall_half(&s->hall[k]), hall_half(&s->hall[k]), -OFFICE_LIFT, depth_in(&core, &s->hall[k]));
    }
    for (int side = 0; side < 4; ++side) {
        const bool alongX = !(side & 1);
        const float sign = side < 2 ? 1.0f : -1.0f, lo = alongX ? core.x0 : core.z0, hi = alongX ? core.x1 : core.z1;
        const float face = side == 0 ? core.z1 : side == 1 ? core.x1 : side == 2 ? core.z0 : core.x0, room = side == 0 ? s->b - face : side == 1 ? s->a - face : face;
        if (room < 1.0f) continue;   /* it stands against the glass there */
        for (int in = 0; in < 2; ++in)
            for (int z = 0; z < nsize; ++z) {
                const float wide = size[z][0], deep = size[z][1];
                if (hi - lo < wide - 0.01f) continue;
                const int steps = (int)ceilf((hi - lo - wide) / 0.25f);
                for (int k = 0; k <= steps; ++k) {
                    const float u = minf_(lo + 0.25f * (float)k, hi - wide), v0 = in ? face - sign * deep : face, v1 = in ? face : face + sign * deep;
                    Block b;
                    memset(&b, 0, sizeof(b));
                    b.r = alongX ? span(u, v0, u + wide, v1) : span(v0, u, v1, u + wide);
                    b.inCore = in; b.side = side;
                    bool ok = in ? b.r.x0 > core.x0 - 0.01f && b.r.z0 > core.z0 - 0.01f && b.r.x1 < core.x1 + 0.01f && b.r.z1 < core.z1 + 0.01f : on_plate(s, &b.r, SIDE_WAY);
                    for (int q = 0; q < s->nhall && ok; ++q) ok = !over(&b.r, &hole[q], 0.11f);
                    for (int q = 0; q < w->nkeep && ok && !in; ++q) ok = !over(&b.r, &w->keep[q], 0.01f);
                    for (int q = 1; q < f->nfill && ok; ++q) ok = !over(&b.r, &f->fill[q].r, 0.01f);
                    if (!ok) continue;
                    for (int d = 0; d < 4; ++d) {
                        if (in ? d != side : d == (side + 2) % 4) continue;
                        const bool ends = !(d & 1);   /* the door's side runs along x */
                        const float a0 = ends ? b.r.x0 : b.r.z0, a1 = ends ? b.r.x1 : b.r.z1, at = d == 0 ? b.r.z1 : d == 1 ? b.r.x1 : d == 2 ? b.r.z0 : b.r.x0;
                        for (int e = 0; e < 3; ++e) {
                            const float m = e == 0 ? a0 + 0.72f : e == 1 ? a1 - 0.72f : 0.5f * (a0 + a1);
                            if (m < a0 + 0.70f || m > a1 - 0.70f) continue;
                            b.dir = d;
                            b.dx = ends ? m : at; b.dz = ends ? at : m;
                            if (!door_ok(w, &b)) continue;
                            const float far_ = hypotf(b.dx - w->hall[w->arrive].x, b.dz - w->hall[w->arrive].z);
                            b.score = (in ? 7.0f : 0.0f) - 0.25f * (float)z + (k == 0 || k == steps ? 0.8f : 0.0f) - 0.06f * fabsf(far_ - 9.0f) - (d == side ? 0.15f : 0.0f)
                                      - (in ? 0.0f : 0.5f * maxf_(3.4f - (room - deep), 0.0f)) + 0.4f * jitter(w, tag + (uint32_t)(side * 64 + d * 8 + e), (uint32_t)k);
                            if (n < MAX_BLOCKS) out[n++] = b;
                        }
                    }
                }
            }
    }
    return n;
}
static int by_score(const void *a, const void *b) {
    const float p = ((const Block *)a)->score, q = ((const Block *)b)->score;
    return p > q ? -1 : p < q;
}

static void lay_wc(Work *w, const Block *b) {
    ChangeFloor *f = w->f;
    f->wc = b->r; f->wcInCore = b->inCore;
    if (!b->inCore) { fill(f, b->r, CHANGE_LOW); add_solid(w, &b->r); }
    const float nx = CHANGE_DIR[b->dir][0], nz = CHANGE_DIR[b->dir][1];
    cut(f, CV_ROOM, grown(&b->r, -WALL), WC_CEIL);
    cut(f, CV_DOOR, before(b->dx, b->dz, nx, nz, -0.5f * WC_DOOR, 0.5f * WC_DOOR, -WALL - 0.01f, 0.01f), DOOR_TOP);
    /* hung on the side nearer its wall's end, so that it opens back against that */
    const float u = nx != 0.0f ? b->dz : b->dx, u0 = nx != 0.0f ? b->r.z0 : b->r.x0, u1 = nx != 0.0f ? b->r.z1 : b->r.x1, way = nx != 0.0f ? nx : -nz;   /* (-nz, nx), along that axis */
    f->door[f->ndoor++] = (ChangeDoor){ CD_WC, true, b->dx, b->dz, nx, nz, WC_DOOR, (u - u0 < u1 - u ? -1.0f : 1.0f) * way };
    add_reach(w, door_front(b));
    add_keep(w, before(b->dx, b->dz, nx, nz, -1.15f, 1.15f, 0.0f, 1.5f));
}
static void lay_stairs(Work *w, const Block *b) {
    ChangeFloor *f = w->f;
    f->stairs = b->r; f->stairsInCore = b->inCore;
    if (!b->inCore) { fill(f, b->r, 0.0f); add_solid(w, &b->r); }
    const float nx = CHANGE_DIR[b->dir][0], nz = CHANGE_DIR[b->dir][1];
    f->door[f->ndoor++] = (ChangeDoor){ CD_STAIRS, false, b->dx, b->dz, nx, nz, WC_DOOR, 1.0f };
    add_reach(w, door_front(b));
    add_keep(w, before(b->dx, b->dz, nx, nz, -0.7f, 0.7f, 0.0f, 1.4f));
}

/* The best pair of places for the two, else one for the lavatory alone. */
static bool lay_services(Work *w) {
    static const float WC[7][2] = { { 3.25f, 2.46f }, { 2.46f, 3.25f }, { 3.6f, 2.2f }, { 3.0f, 2.2f }, { 2.2f, 3.0f }, { 2.8f, 2.0f }, { 2.0f, 2.8f } };
    static const float UP[2][2] = { { 4.9f, 2.4f }, { 2.4f, 4.9f } };
    enum { KEEP = 160 };
    struct { float s; int i, j; } best[KEEP];
    Block *a = (Block *)need(malloc(sizeof(Block) * MAX_BLOCKS * 2)), *b = a + MAX_BLOCKS;
    const int na = block_places(w, WC, 7, 1000u, a), nb = block_places(w, UP, 2, 3000u, b);
    int n = 0;
    bool done = false;
    qsort(a, (size_t)na, sizeof(Block), by_score);
    qsort(b, (size_t)nb, sizeof(Block), by_score);
    for (int i = 0; i < na; ++i)
        for (int j = -1; j < nb; ++j) {
            float t = a[i].score + (j < 0 ? -30.0f : b[j].score);
            if (n == KEEP && t + 2.5f <= best[KEEP - 1].s) { if (j < 0) continue; break; }
            if (j >= 0) {
                const bool out = !a[i].inCore && !b[j].inCore;
                const ChangeRect touch = grown(&a[i].r, 0.02f), near_ = grown(&a[i].r, 1.3f), da = door_way(&a[i], 0.6f, 1.3f), db = door_way(&b[j], 0.6f, 1.3f);
                if (over(&a[i].r, &b[j].r, 0.01f) || over(&da, &b[j].r, 0.0f) || over(&db, &a[i].r, 0.0f) || over(&da, &db, 0.0f)) continue;
                if (out && over(&touch, &b[j].r, 0.0f)) t += 2.5f;            /* one block of the two, */
                else if (out && over(&near_, &b[j].r, 0.0f)) continue;        /* or a way between them */
            }
            if (n == KEEP && t <= best[KEEP - 1].s) continue;
            int k = n < KEEP ? n++ : KEEP - 1;
            for (; k > 0 && best[k - 1].s < t; --k) best[k] = best[k - 1];
            best[k].s = t; best[k].i = i; best[k].j = j;
        }
    for (int k = 0; k < n && !done; ++k) {
        const Block *p = &a[best[k].i], *q = best[k].j < 0 ? NULL : &b[best[k].j];
        ChangeRect r[2];
        Spot at[2];
        int nr = 0;
        if (!p->inCore) r[nr++] = p->r;
        if (q && !q->inCore) r[nr++] = q->r;
        at[0] = door_front(p);
        if (q) at[1] = door_front(q);
        if (!works(w, r, nr, at, q ? 2 : 1, false)) continue;
        lay_wc(w, p);
        if (q) lay_stairs(w, q);
        done = true;
    }
    free(a);
    return done;
}

/* ------------------------------------------------------- what stands on it --- */

/* Does the line from a to b miss everything that is built? */
static bool in_sight(const Work *w, Spot a, Spot b) {
    const int n = (int)(hypotf(b.x - a.x, b.z - a.z) / 0.15f) + 1;
    for (int i = 0; i <= n; ++i) {
        const float t = (float)i / (float)n, x = a.x + (b.x - a.x) * t, z = a.z + (b.z - a.z) * t;
        for (int k = 0; k < w->f->nfill; ++k) { const ChangeRect *r = &w->f->fill[k].r; if (x > r->x0 && x < r->x1 && z > r->z0 && z < r->z1) return false; }
    }
    return true;
}

static void add_piece(Work *w, int kind, int dir, int backed, ChangeRect r) {
    ChangeFloor *f = w->f;
    if (f->npiece >= CHANGE_PIECES_MAX) return;
    f->piece[f->npiece] = (ChangePiece){ kind, dir, backed, r, hash3i(f->site.seed ^ 0xC4A7u, f->npiece, kind, f->site.section) };
    f->npiece++;
    add_solid(w, &r);
}

/* Structure, at the glass between two of its windows, as far apart as a floor's spans are. */
static void lay_columns(Work *w, float bay) {
    const ChangeSite *s = &w->f->site;
    for (int face = 0; face < 4; ++face) {
        const float len = (face & 1 ? s->b : s->a) - 2.0f * s->cut, h = 0.5f * COLUMN, d0 = 0.135f, d1 = d0 + COLUMN;
        const int bays = (int)maxf_(1.0f, floorf(len / bay + 0.5f)), spans = (int)maxf_(1.0f, roundf(len / 7.0f));
        for (int k = 1; k < spans; ++k) {
            const float u = s->cut + len / (float)bays * roundf((float)(bays * k) / (float)spans);
            const ChangeRect r = face == 0 ? (ChangeRect){ u - h, d0, u + h, d1 } : face == 1 ? (ChangeRect){ s->a - d1, u - h, s->a - d0, u + h }
                               : face == 2 ? (ChangeRect){ u - h, s->b - d1, u + h, s->b - d0 } : (ChangeRect){ d0, u - h, d1, u + h };
            bool ok = true;
            const ChangeRect g = grown(&r, 0.05f);
            for (int q = 0; q < w->nsolid && ok; ++q) ok = !over(&g, &w->solid[q], 1e-3f);
            for (int q = 0; q < w->nkeep && ok; ++q) ok = !over(&r, &w->keep[q], 1e-3f);
            if (ok && works(w, &r, 1, NULL, 0, false)) add_piece(w, CP_COLUMN, 0, 0, r);
        }
    }
}

/* A kind of piece to find a place for: wide along its front, and deep. front: the floor to be left free before it; gap: and beside it. Where its
 * back may be: at the glass, at a wall, or loose on the floor. */
typedef struct Seek { int kind; float wide, deep, front, gap; bool glass, wall, loose; } Seek;
typedef struct Found { ChangeRect r; int dir, backed; float score; } Found;

static Spot rect_mid(const ChangeRect *r) { return (Spot){ 0.5f * (r->x0 + r->x1), 0.5f * (r->z0 + r->z1) }; }
static float rect_gap(const ChangeRect *a, const ChangeRect *b) {
    return hypotf(maxf_(maxf_(a->x0 - b->x1, b->x0 - a->x1), 0.0f), maxf_(maxf_(a->z0 - b->z1, b->z0 - a->z1), 0.0f));
}
/* How much nearer than `least` the nearest of a kind is. */
static float crowds(const ChangeFloor *f, const ChangeRect *r, int kind, float least) {
    float g = least;
    for (int k = 0; k < f->npiece; ++k) if (f->piece[k].kind == kind) g = minf_(g, rect_gap(r, &f->piece[k].r));
    return least - g;
}

/* How good a place it is; below 0: none. */
static float rate(const Work *w, const Seek *q, const Found *c) {
    const ChangeFloor *f = w->f;
    const ChangeSite *s = &f->site;
    const ChangeHall *h = &s->hall[w->arrive];
    const Spot m = rect_mid(&c->r), a = w->hall[w->arrive];
    const float dx = CHANGE_DIR[c->dir][0], dz = CHANGE_DIR[c->dir][1], fx = m.x + dx * 0.5f * q->deep, fz = m.z + dz * 0.5f * q->deep;
    const float ax = a.x - fx, az = a.z - fz, far_ = hypotf(ax, az), faces = (ax * dx + az * dz) / maxf_(far_, 0.1f);
    const float ahead = dx > 0.5f ? s->a - c->r.x1 : dx < -0.5f ? c->r.x0 : dz > 0.5f ? s->b - c->r.z1 : c->r.z0;   /* from it to the glass it faces */
    const Spot o = { fx + dx * 0.05f, fz + dz * 0.05f }, e = { fx + dx * ahead * 0.9f, fz + dz * ahead * 0.9f };
    const float view = in_sight(w, o, e) ? 1.0f : 0.0f, wall = c->backed == 1 ? 1.0f : 0.0f;
    const float t = 10.0f + 0.35f * jitter(w, (uint32_t)(m.x * 8.0f) + 4096u * (uint32_t)q->kind, (uint32_t)(m.z * 8.0f) + 4096u * (uint32_t)c->dir);
    switch (q->kind) {
    case CP_DESK:   /* facing who comes out of the lifts, a few steps off, beside their way and not in it */
        if (faces < 0.15f || !in_sight(w, a, o)) return -1.0f;
        return t - 0.7f * fabsf(far_ - 4.5f) + 2.0f * faces + (c->backed >= 0 ? 1.2f : 0.0f) + ((fx - a.x) * h->nx + (fz - a.z) * h->nz > 0.0f ? 0.6f : 0.0f);
    case CP_COFFEE:
        return t + 3.0f * wall + (c->backed < 0 ? 0.8f : 0.0f) - 0.12f * fabsf(far_ - 8.0f) - 0.5f * crowds(f, &c->r, CP_DESK, 5.0f) + 0.8f * view + 0.15f * minf_(ahead, 6.0f);
    case CP_LOUNGE:   /* its sofa looking out */
        return t + 2.0f * view + 0.6f * wall - 0.3f * fabsf(ahead - 2.0f) - 0.5f * crowds(f, &c->r, CP_LOUNGE, 7.0f) - 0.5f * crowds(f, &c->r, CP_DESK, 2.0f) - 0.05f * far_;
    case CP_SOFA:
        return t + 1.4f * wall + 0.8f * wall * view - 0.4f * crowds(f, &c->r, CP_SOFA, 6.0f) - 0.4f * crowds(f, &c->r, CP_LOUNGE, 4.0f) - 0.05f * far_;
    case CP_BENCH:
        return t - 0.5f * crowds(f, &c->r, CP_BENCH, 3.2f) - 0.4f * crowds(f, &c->r, CP_LOUNGE, 2.5f) - 0.4f * crowds(f, &c->r, CP_SOFA, 3.0f) - 0.03f * far_;
    default: {   /* a table: near the coffee */
        const float cup = 9.0f - crowds(f, &c->r, CP_COFFEE, 9.0f);
        return cup > 8.9f ? -1.0f : t - 0.5f * fabsf(cup - 2.2f) - 0.6f * crowds(f, &c->r, CP_TABLE, 1.4f);
    }
    }
}
static int by_found(const void *a, const void *b) {
    const float p = ((const Found *)a)->score, q = ((const Found *)b)->score;
    return p > q ? -1 : p < q;
}

/* Every place for one of q's: how many. */
static int places(const Work *w, const Seek *q, Found *c, int max) {
    enum { LINES_ = CHANGE_FILLS + 1 + 128 };
    const ChangeSite *s = &w->f->site;
    int n = 0;
    for (int dir = 0; dir < 4; ++dir) {
        const bool alongX = !(dir & 1);
        const float len = alongX ? s->a : s->b, deep = alongX ? s->b : s->a, sign = dir < 2 ? 1.0f : -1.0f;
        struct { float at; int kind; const ChangeRect *wall; } back[LINES_];   /* where its back could be, across the floor */
        int nb = 0;
        if (q->glass) { back[nb].at = sign > 0.0f ? GLASS : deep - GLASS; back[nb].kind = 0; back[nb++].wall = NULL; }
        for (int k = 0; k < w->f->nfill && q->wall; ++k) {
            const ChangeRect *r = &w->f->fill[k].r;
            back[nb].at = (alongX ? (sign > 0.0f ? r->z1 : r->z0) : sign > 0.0f ? r->x1 : r->x0) + sign * 0.04f;
            back[nb].kind = 1; back[nb++].wall = r;
        }
        for (float v = 1.5f; v < deep - 1.5f && nb < LINES_ && q->loose; v += 0.5f) { back[nb].at = v; back[nb].kind = -1; back[nb++].wall = NULL; }
        for (int i = 0; i < nb; ++i) {
            const ChangeRect *r = back[i].wall;
            const float v0 = back[i].at, v1 = v0 + sign * q->deep, lo = r ? (alongX ? r->x0 : r->z0) : GLASS, hi = r ? (alongX ? r->x1 : r->z1) : len - GLASS;
            const int steps = (int)floorf((hi - lo - q->wide) / 0.25f + 0.01f);
            for (int k = 0; k <= steps; ++k) {
                const float u = lo + 0.25f * (float)k;
                Found t;
                t.r = alongX ? span(u, v0, u + q->wide, v1) : span(v0, u, v1, u + q->wide);
                t.dir = dir; t.backed = back[i].kind;
                if (!on_plate(s, &t.r, back[i].kind ? 0.6f : GLASS)) continue;
                ChangeRect g = t.r;   /* and what is to be free at its sides and before it */
                if (alongX) { g.x0 -= q->gap; g.x1 += q->gap; if (sign > 0.0f) g.z1 += q->front; else g.z0 -= q->front; }
                else { g.z0 -= q->gap; g.z1 += q->gap; if (sign > 0.0f) g.x1 += q->front; else g.x0 -= q->front; }
                bool ok = true;
                for (int m = 0; m < w->nsolid && ok; ++m) ok = !over(&g, &w->solid[m], 1e-3f);
                for (int m = 0; m < w->nkeep && ok; ++m) ok = !over(&t.r, &w->keep[m], 1e-3f);
                if (!ok) continue;
                t.score = rate(w, q, &t);
                if (t.score > 0.0f && n < max) c[n++] = t;
            }
        }
    }
    return n;
}

/* Puts one more of q's on the floor, in the best place there is that leaves it working; false if there is none. */
static bool seek(Work *w, const Seek *q) {
    enum { MOST = 8000, TRY = 60 };
    Found *c = (Found *)need(malloc(sizeof(Found) * MOST));
    const int n = places(w, q, c, MOST);
    bool done = false;
    qsort(c, (size_t)n, sizeof(Found), by_found);
    for (int k = 0; k < n && k < TRY && !done; ++k) {
        const Found *t = &c[k];
        const Spot m = rect_mid(&t->r);
        const float dx = CHANGE_DIR[t->dir][0], dz = CHANGE_DIR[t->dir][1], hw = 0.5f * q->wide, hd = 0.5f * q->deep;
        const Spot front = { m.x + dx * (hd + 0.5f), m.z + dz * (hd + 0.5f) };
        if (!works(w, &t->r, 1, &front, 1, false)) continue;
        Spot in = { 0, 0 };
        const bool kept = q->kind == CP_DESK || q->kind == CP_COFFEE;
        if (kept) {   /* and its keeper can get in behind it, round one end */
            const float v = q->kind == CP_DESK ? -0.4f : 0.0f;
            const Spot end[2] = { { m.x + dz * (hw + 0.45f) + dx * v, m.z - dx * (hw + 0.45f) + dz * v }, { m.x - dz * (hw + 0.45f) + dx * v, m.z + dx * (hw + 0.45f) + dz * v } };
            if (!works(w, &t->r, 1, end, 2, true)) continue;
            in = got_to(w, end[0]) >= 0 ? end[0] : end[1];   /* (as walked by that) */
        }
        add_piece(w, q->kind, t->dir, t->backed, t->r);
        add_reach(w, front);
        add_keep(w, before(m.x + dx * hd, m.z + dz * hd, dx, dz, -hw, hw, 0.0f, q->front));
        if (kept) { add_reach(w, in); add_keep(w, (ChangeRect){ in.x - 0.4f, in.z - 0.4f, in.x + 0.4f, in.z + 0.4f }); }
        done = true;
    }
    free(c);
    return done;
}

/* What it has to have, in the largest size there is room for. */
static bool seek_one(Work *w, const Seek *q, int n) {
    for (int k = 0; k < n; ++k) if (seek(w, &q[k])) return true;
    return false;
}

static const char *lay_pieces(Work *w, float bay) {
    static const Seek DESK[3] = { { CP_DESK, 2.8f, 2.1f, 1.2f, 0.3f, true, true, true }, { CP_DESK, 2.4f, 1.9f, 1.0f, 0.0f, true, true, true }, { CP_DESK, 2.0f, 1.8f, 0.9f, 0.0f, true, true, true } };
    static const Seek CUPS[3] = { { CP_COFFEE, 3.2f, 2.35f, 1.3f, 0.2f, true, true, false }, { CP_COFFEE, 2.6f, 2.35f, 1.1f, 0.0f, true, true, true }, { CP_COFFEE, 2.2f, 2.2f, 0.9f, 0.0f, true, true, true } };
    static const Seek TABLE = { CP_TABLE, 1.8f, 1.8f, 0.5f, 0.5f, false, false, true }, LOUNGE = { CP_LOUNGE, 4.1f, 2.75f, 0.9f, 0.6f, true, true, true };
    static const Seek SOFA = { CP_SOFA, 2.75f, 1.0f, 1.0f, 0.4f, true, true, false }, BENCH = { CP_BENCH, 2.8f, 0.55f, 0.8f, 0.4f, true, false, false };
    static const int SEATS[CP_COUNT] = { 0, 0, 4, 2, 4, 3, 0 };
    ChangeFloor *f = w->f;
    const ChangeSite *s = &f->site;
    const ChangeHall *a = &s->hall[w->arrive];
    const Spot m = hall_mid(a);
    lay_columns(w, bay);
    const int ahead = w->nkeep;   /* the way out of the lobby's lifts */
    add_keep(w, before(m.x, m.z, a->nx, a->nz, -1.1f, 1.1f, 0.0f, 6.0f));
    bool ok = seek_one(w, DESK, 3);
    w->keep[ahead] = before(m.x, m.z, a->nx, a->nz, -1.1f, 1.1f, 0.0f, 3.5f);
    if (!ok && !seek_one(w, DESK, 3)) return "no place for the desk";
    if (!seek_one(w, CUPS, 3)) return "no place for the coffee counter";
    float area = s->a * s->b - 2.0f * s->cut * s->cut;
    for (int k = 0; k < f->nfill; ++k) area -= (f->fill[k].r.x1 - f->fill[k].r.x0) * (f->fill[k].r.z1 - f->fill[k].r.z0);
    const Seek *what[4] = { &LOUNGE, &TABLE, &SOFA, &BENCH };
    const int count[4] = { (int)minf_(area / 150.0f, 5.0f), 1 + (int)minf_(area / 130.0f, 4.0f), (int)minf_(area / 130.0f, 4.0f), (int)minf_(area / 48.0f, 12.0f) };
    for (int k = 0; k < 4; ++k) for (int i = 0; i < count[k] && seek(w, what[k]); ++i) ;
    for (int k = 0; k < f->npiece; ++k) f->seats += SEATS[f->piece[k].kind];
    return f->seats < 6 ? "nowhere to sit" : NULL;
}

/* ------------------------------------------------------------ the signs --- */

static void add_sign(ChangeFloor *f, ChangeSign s) { if (f->nsign < CHANGE_SIGNS) f->sign[f->nsign++] = s; }

static void lay_signs(Work *w) {
    ChangeFloor *f = w->f;
    const ChangeSite *s = &f->site;
    const ChangeRect core = core_of(s);
    for (int k = 0; k < s->nhall; ++k) {   /* over each hall, on the ledge */
        const ChangeHall *h = &s->hall[k];
        const Spot m = hall_mid(h);
        const float in = depth_in(&core, h) - CHANGE_LEDGE;
        add_sign(f, (ChangeSign){ h->arrives ? CS_LOBBY : CS_FLOORS, h->lo, h->hi, CA_NONE, false, m.x + h->nx * in, CHANGE_LOW + 0.60f, m.z + h->nz * in, h->nx, h->nz, 1.7f, 0.42f });
    }
    /* before whoever comes out of the lobby's lifts: which way to each of the others */
    const ChangeHall *a = &s->hall[w->arrive];
    const Spot at = w->hall[w->arrive], door = hall_mid(a);
    const float out = 2.3f + depth_in(&core, a);
    int rows = 0;
    /* (over them, to whoever comes back from the glass: they hide the one on the wall from there) */
    add_sign(f, (ChangeSign){ CS_LOBBY, 0, 0, CA_NONE, true, door.x + a->nx * out, 3.72f, door.z + a->nz * out, a->nx, a->nz, 1.7f, 0.34f });
    walk_from(w, w->narrow, at);
    for (int k = 0; k < s->nhall; ++k) {
        const ChangeHall *h = &s->hall[k];
        if (h->arrives) continue;
        float side = (w->hall[k].x - at.x) * a->nz - (w->hall[k].z - at.z) * a->nx;   /* to the right of who comes out (the plate's frame is left-handed) */
        for (int c = got_to(w, w->hall[k]); c >= 0; c = w->from[c]) {   /* back along the way there, to where it is still beside them */
            const float dx = ((float)(c % w->w) + 0.5f) * STEP - at.x, dz = ((float)(c / w->w) + 0.5f) * STEP - at.z, right = dx * a->nz - dz * a->nx;
            if (hypotf(dx, dz) < 3.0f && fabsf(right) > 0.9f) { side = right; break; }
        }
        add_sign(f, (ChangeSign){ CS_FLOORS, h->lo, h->hi, side > 0.0f ? CA_RIGHT : CA_LEFT, true, door.x + a->nx * out, 3.36f - 0.36f * (float)rows++, door.z + a->nz * out, -a->nx, -a->nz, 1.7f, 0.34f });
    }
    for (int k = 0; k < f->ndoor; ++k) {
        const ChangeDoor *d = &f->door[k];
        add_sign(f, (ChangeSign){ d->kind == CD_WC ? CS_WC : CS_STAIRS, 0, 0, CA_NONE, false, d->x, 2.42f, d->z, d->nx, d->nz, 0.42f, 0.22f });
    }
}

/* ------------------------------------------------------------- the plan --- */

static bool work_open(Work *w, ChangeFloor *f) {
    memset(w, 0, sizeof(*w));
    w->f = f;
    w->w = (int)ceilf(f->site.a / STEP); w->d = (int)ceilf(f->site.b / STEP);
    const size_t n = (size_t)(w->w * w->d);
    w->wide = (uint8_t *)need(malloc(n * 3)); w->narrow = w->wide + n; w->mark = w->narrow + n;
    w->queue = (int *)need(malloc(n * 2 * sizeof(int))); w->from = w->queue + n;
    glass_out(w, w->wide, MAIN_WAY);
    glass_out(w, w->narrow, WALKER);
    const ChangeRect core = core_of(&f->site);
    bool found = false;
    for (int k = 0; k < f->site.nhall; ++k) {
        const ChangeHall *h = &f->site.hall[k];
        const Spot m = hall_mid(h);
        const float in = depth_in(&core, h), out = maxf_(in + 0.9f, 1.3f);
        w->hall[k] = (Spot){ m.x + h->nx * out, m.z + h->nz * out };
        if (h->arrives && !found) { w->arrive = k; found = true; }
        add_keep(w, before(m.x, m.z, h->nx, h->nz, -hall_half(h), hall_half(h), 0.0f, STRIP + in));
    }
    ChangeRect r[128];
    const int nr = change_walls(f, CW_ALL, r, 128);
    for (int k = 0; k < nr; ++k) add_solid(w, &r[k]);
    return found;
}
static void work_close(Work *w) { free(w->wide); free(w->queue); }

bool change_floor_plan(const ChangeSite *s, float bay, ChangeFloor *f, char *why, int whySize) {
    memset(f, 0, sizeof(*f));
    f->site = *s;
    const char *no = NULL;
    if (!lay_lifts(f)) no = "no lift comes to it from the lobby";
    else {
        Work w;
        work_open(&w, f);
        f->outX = w.hall[w.arrive].x; f->outZ = w.hall[w.arrive].z;
        if (!works(&w, NULL, 0, NULL, 0, false)) no = "its halls aren't joined by a way 1.2 m wide";
        else if (!lay_services(&w)) no = "no place for a lavatory";
        else no = lay_pieces(&w, bay);
        if (!no) lay_signs(&w);
        work_close(&w);
    }
    if (no && whySize > 0) snprintf(why, (size_t)whySize, "%s", no);
    return !no;
}

bool change_floor_check(const ChangeFloor *f, char *why, int whySize) {
    const ChangeSite *s = &f->site;
    const ChangeRect core = core_of(s);
    ChangeRect wall[128];
    const int nw = change_walls(f, CW_ALL, wall, 128);
    Work w;
    bool ok = work_open(&w, (ChangeFloor *)f);   /* (it only reads it) */
#define FAIL(...) do { if (ok) snprintf(why, (size_t)whySize, __VA_ARGS__); ok = false; } while (0)
#define NAME CHANGE_PIECES[p->kind], p->r.x0, p->r.z0
    if (!ok) snprintf(why, (size_t)whySize, "no lift comes to it from the lobby");
    for (int k = 0; k < f->npiece && ok; ++k) {
        const ChangePiece *p = &f->piece[k];
        if (!on_plate(s, &p->r, 0.13f)) FAIL("a %s at %.1f %.1f is in the glass", NAME);
        for (int i = 0; i < nw; ++i) if (over(&p->r, &wall[i], 1e-3f)) FAIL("a %s at %.1f %.1f is in a wall", NAME);
        for (int i = 0; i < k; ++i) if (over(&p->r, &f->piece[i].r, 1e-3f)) FAIL("a %s at %.1f %.1f is in a %s", NAME, CHANGE_PIECES[f->piece[i].kind]);
        for (int i = 0; i < s->nhall; ++i) {
            const Spot m = hall_mid(&s->hall[i]);
            const ChangeRect h = before(m.x, m.z, s->hall[i].nx, s->hall[i].nz, -hall_half(&s->hall[i]), hall_half(&s->hall[i]), 0.0f, depth_in(&core, &s->hall[i]) + 2.0f);
            if (over(&p->r, &h, 0.02f)) FAIL("a %s at %.1f %.1f is before a lift", NAME);
        }
        for (int i = 0; i < f->ndoor; ++i) {
            const ChangeRect h = before(f->door[i].x, f->door[i].z, f->door[i].nx, f->door[i].nz, -0.6f, 0.6f, 0.0f, 1.2f);
            if (over(&p->r, &h, 0.02f)) FAIL("a %s at %.1f %.1f is before a door", NAME);
        }
    }
    for (int k = 0; k < f->npiece; ++k) add_solid(&w, &f->piece[k].r);
    if (ok) {
        walk_from(&w, w.wide, w.hall[w.arrive]);
        for (int k = 0; k < s->nhall && ok; ++k) if (got_to(&w, w.hall[k]) < 0) FAIL("no way 1.2 m wide to the lifts at %.1f %.1f", w.hall[k].x, w.hall[k].z);
        walk_from(&w, w.narrow, w.hall[w.arrive]);
        for (int k = 0; k < f->ndoor && ok; ++k) {
            const ChangeDoor *d = &f->door[k];
            const Spot in = { d->x - d->nx * 0.8f, d->z - d->nz * 0.8f }, out = { d->x + d->nx * 0.75f, d->z + d->nz * 0.75f };
            if (got_to(&w, out) < 0) FAIL("the door at %.1f %.1f can't be got to", d->x, d->z);
            else if (d->opens && got_to(&w, in) < 0) FAIL("nobody can go through the door at %.1f %.1f", d->x, d->z);
        }
        for (int k = 0; k < f->npiece && ok; ++k) {
            const ChangePiece *p = &f->piece[k];
            if (p->kind == CP_COLUMN) continue;
            const Spot m = rect_mid(&p->r);
            const float dx = CHANGE_DIR[p->dir][0], dz = CHANGE_DIR[p->dir][1], hd = 0.5f * (dx != 0.0f ? p->r.x1 - p->r.x0 : p->r.z1 - p->r.z0);
            const Spot front = { m.x + dx * (hd + 0.5f), m.z + dz * (hd + 0.5f) };
            if (got_to(&w, front) < 0) FAIL("a %s at %.1f %.1f can't be got to", NAME);
        }
    }
#undef NAME
#undef FAIL
    work_close(&w);
    return ok;
}
