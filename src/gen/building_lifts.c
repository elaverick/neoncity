#include "building_internal.h"
#include "floor_plate.h"
#include "interior.h"

/* Which lifts an office tower has, and the floors each opens on (explorable interiors EI9a; docs/explorable-interiors-target.md,
 * "Banks and the change of lifts"). Its lifts stand in banks of one or two, each with a hall of its own on a plate the rings leave
 * free (office_halls) and its own stretch of floors: a floor shows the doors of its own bank and no other, the rest passing blind.
 *
 *   a tower's floors     one bank to 24 of them, two or three past that, as the core has room
 *   the change           from CHANGE_FROM floors on, half way up: two storeys with nothing on them but the lifts' halls and a place
 *                        to wait, over a floor of plant. Those from the lobby stop there; the floors above have lifts that start there, in the same
 *                        core if both sets of doors have room on that floor, else in one elsewhere on the plate
 *   what stands on it    setbacks and crowns: a bank of their own, up through the tower's core
 *   what it stands on    podiums: a bank of their own from the lobby, inside the tower's core if it will go, else beside it. The core of either
 *                        moves if only that gives its lifts a place
 *
 * bgen_place_lifts puts them into the graph, for the facades', the floors' and the lobby's halls (EI9b), the floor they are changed on (EI9c:
 * src/office/change_floor.h) and the lifts themselves (src/app/lifts.c). */

#define BANK_FLOORS  22      /* about what a bank serves */
#define ONE_BANK     25      /* fewer floors than this have one */
#define CHANGE_FROM  60      /* a tower whose top office floor is this one or higher changes lifts part way up */
#define SHAFT        2.5f    /* = OFFICE_LIFT: a shaft, square */
#define SNUG         0.1f    /* two shafts may share this much: the walls between them */
#define STRIP        2.5f    /* the least floor before a bank's doors */
#define WALK         0.45f   /* a walker's half width and a little */
#define ENTRY_CLEAR  3.6f    /* = DOOR_CLEAR (building_core.c) */
#define MAX_PLACE    192
#define MAX_WANT     4
#define IN_TOWERS    BL_TOWERS

typedef struct Quad { float x[4], z[4]; } Quad;
typedef struct Place { BHall h; Quad shaft, strip; int own; } Place;   /* where its shafts stand, and the floor before its doors; own: the plate's own hall */

/* The rect before (v < 0) or behind the doors of a hall, `side` more to either side. */
static Quad hall_quad(const BHall *h, float v0, float v1, float side) {
    const int n = h->lifts;
    const float cx = 0.5f * (h->x[0] + h->x[n - 1]), cz = 0.5f * (h->z[0] + h->z[n - 1]), half = 0.5f * (SHAFT + hypotf(h->x[n - 1] - h->x[0], h->z[n - 1] - h->z[0])) + side;
    const float tx = -h->nz, tz = h->nx;
    Quad q;
    for (int k = 0; k < 4; ++k) {
        const float s = k == 1 || k == 2 ? half : -half, v = k >= 2 ? v1 : v0;
        q.x[k] = cx + tx * s - h->nx * v;
        q.z[k] = cz + tz * s - h->nz * v;
    }
    return q;
}

static Place place_of(const BHall *h) {
    Place p;
    p.h = *h;
    p.own = 0;
    p.shaft = hall_quad(h, 0.0f, SHAFT, 0.0f);
    p.strip = hall_quad(h, -STRIP, 0.0f, 0.0f);
    return p;
}

/* Do two rects share more than eps? */
static int meet(const Quad *a, const Quad *b, float eps) {
    const Quad *q[2] = { a, b };
    for (int i = 0; i < 2; ++i)
        for (int e = 0; e < 2; ++e) {
            const int j = e ? 3 : 1;
            float dx = q[i]->x[j] - q[i]->x[0], dz = q[i]->z[j] - q[i]->z[0], l = hypotf(dx, dz), lo[2] = { 1e9f, 1e9f }, hi[2] = { -1e9f, -1e9f };
            if (l < 1e-4f) return 0;
            for (int s = 0; s < 2; ++s)
                for (int k = 0; k < 4; ++k) {
                    const float p = (q[s]->x[k] * dx + q[s]->z[k] * dz) / l;
                    lo[s] = minf(lo[s], p); hi[s] = maxf(hi[s], p);
                }
            if (hi[0] < lo[1] + eps || hi[1] < lo[0] + eps) return 0;
        }
    return 1;
}

/* Where (x, z) lies in a rect's own frame, metres from its first corner along its two sides. */
static void in_frame(const Quad *q, float x, float z, float *u, float *v, float *lu, float *lv) {
    const float ux = q->x[1] - q->x[0], uz = q->z[1] - q->z[0], vx = q->x[3] - q->x[0], vz = q->z[3] - q->z[0], px = x - q->x[0], pz = z - q->z[0];
    *lu = hypotf(ux, uz); *lv = hypotf(vx, vz);
    *u = (px * ux + pz * uz) / *lu; *v = (px * vx + pz * vz) / *lv;
}
static int holds(const Quad *core, const Quad *q, float eps) {
    for (int k = 0; k < 4; ++k) {
        float u, v, lu, lv;
        in_frame(core, q->x[k], q->z[k], &u, &v, &lu, &lv);
        if (u < -eps || v < -eps || u > lu + eps || v > lv + eps) return 0;
    }
    return 1;
}
/* Section s's core as the plan has it: a bank may have moved it (bank_above). */
static int planned_core(const BGraph *g, const BLifts *L, int s, BCore *c) {
    BHall h[1];
    int core = g->sec[s].core;
    for (int k = 0; k < L->nbank; ++k) if (s != L->main && L->bank[k].sec == s) core = L->bank[k].core;
    return core_halls(g, s, core, c, h, 1);
}
static Quad core_quad(const BCore *c) { Quad q; memcpy(q.x, c->x, sizeof(q.x)); memcpy(q.z, c->z, sizeof(q.z)); return q; }

static int foot_holds(const BFoot *f, const Quad *q) {
    for (int k = 0; k < 4; ++k)
        if (!bfoot_contains(f, 0.98f * q->x[k] + 0.02f * q->x[(k + 2) & 3], 0.98f * q->z[k] + 0.02f * q->z[(k + 2) & 3])) return 0;
    return 1;
}

/* Does q stand in the way of someone coming in by the front door? */
static int in_entrance(const BGraph *g, const Quad *q) {
    for (int d = 0; d < g->ndoor; ++d) {
        const BDoor *dr = &g->door[d];
        if (dr->type != DOOR_PRIMARY) continue;
        const BLoop *l = &g->sec[dr->section].foot.outer;
        const int j = (dr->face + 1) % l->n;
        float ex = l->x[j] - l->x[dr->face], ez = l->z[j] - l->z[dr->face];
        const float len = hypotf(ex, ez), half = 0.5f * dr->width + 1.5f;
        ex /= len; ez /= len;
        Quad e;
        for (int k = 0; k < 4; ++k) {
            const float a = dr->u + (k == 1 || k == 2 ? half : -half), in = k >= 2 ? ENTRY_CLEAR : 0.0f;
            e.x[k] = l->x[dr->face] + ex * a + ez * in;
            e.z[k] = l->z[dr->face] + ez * a - ex * in;
        }
        if (meet(&e, q, 0.0f)) return 1;
    }
    return 0;
}

/* ------------------------------------------------------------- the floors --- */

int bgen_lobby_top(const BGraph *g) {
    int top = -1;
    for (int t = 0; t < g->nlifts; ++t)
        for (int k = 0, lowest, highest; k < g->lifts[t].nbank; ++k) {
            if (g->lifts[t].bank[k].from != BL_LOBBY) continue;
            bbank_floors(&g->lifts[t].bank[k], &lowest, &highest);
            if (highest > top) top = highest;
        }
    if (top >= 0) return top;
    for (int i = 0, lo, hi; i < g->nsec; ++i)   /* no plan of its lifts: all its floors, but for a crown */
        if (bsec_facade(&g->sec[i]) && g->sec[i].type != SEC_CROWN && bsec_floors(g, i, &lo, &hi) > 0 && hi - 1 > top) top = hi - 1;
    return top > 0 ? top : 0;
}
int bsec_floors(const BGraph *g, int i, int *lo, int *hi) {
    const float first = G0 + g->groundH;
    *lo = (int)ceilf((g->sec[i].y0 - 0.5f - first) / g->floorH);
    if (*lo < 0) *lo = 0;
    *hi = (int)floorf((g->sec[i].y1 + 0.5f - first) / g->floorH);
    if (*hi < *lo) *hi = *lo;
    return *hi - *lo;
}

int bsec_plant_coded(const BSection *s, int k) {
    const int every = 6 + 3 * (s->plant & 15);
    return (s->plant & 15) > 0 && k > 0 && k % every == every - 1;
}
int bsec_plant_floor(const BSection *s, int k) { return bsec_plant_coded(s, k) || (s->change && k == s->change - 1); }

/* The floor the lifts are changed on, near the middle: over a floor of plant if there is one near, for the machine rooms of the lifts
 * below and the pits of those above go in there, and the stairs cross from core to core; a tower without one is given it. No lift opens on it. */
static int change_floor(const BGraph *g, int i, int lo, int hi) {
    const int mid = (lo + hi) / 2;
    for (int d = 0; d <= 9; ++d)
        for (int e = -1; e <= 1; e += 2)
            if (bsec_plant_coded(&g->sec[i], mid + e * d - 1) && !bsec_plant_coded(&g->sec[i], mid + e * d + 1)) return mid + e * d;
    return mid;
}

static int banks_wanted(int floors) {
    const int n = (floors + BANK_FLOORS / 2) / BANK_FLOORS;
    return floors < ONE_BANK ? 1 : n < 2 ? 2 : n > 3 ? 3 : n;
}

/* ------------------------------------------------------- halls for a part --- */

/* What a part's banks must keep clear of on the floor they start from: shafts there already, and the floor before their doors. */
typedef struct Taken { int n; Place at[BL_MAX_BANK]; } Taken;

static int fits(const Place *p, const Taken *t) {
    for (int k = 0; k < t->n; ++k)
        if (meet(&p->shaft, &t->at[k].shaft, SNUG) || meet(&p->strip, &t->at[k].shaft, SNUG) || meet(&p->shaft, &t->at[k].strip, SNUG)) return 0;
    return 1;
}

/* Is there room in the core for a stair, 2.5 by 5 m, clear of these shafts? */
static int stair_room(const Quad *core, const Place *const *p, int n) {
    float u, v, lu, lv;
    in_frame(core, core->x[0], core->z[0], &u, &v, &lu, &lv);
    const float ux = (core->x[1] - core->x[0]) / lu, uz = (core->z[1] - core->z[0]) / lu, vx = (core->x[3] - core->x[0]) / lv, vz = (core->z[3] - core->z[0]) / lv;
    for (int turn = 0; turn < 2; ++turn) {
        const float w = turn ? 2.4f : 4.9f, d = turn ? 4.9f : 2.4f;
        for (float a = 0.0f; a + w <= lu + 0.05f; a += 0.25f)
            for (float b = 0.0f; b + d <= lv + 0.05f; b += 0.25f) {
                Quad q;
                for (int k = 0; k < 4; ++k) {
                    const float s = a + (k == 1 || k == 2 ? w : 0.0f), t = b + (k >= 2 ? d : 0.0f);
                    q.x[k] = core->x[0] + ux * s + vx * t; q.z[k] = core->z[0] + uz * s + vz * t;
                }
                int clash = 0;
                for (int k = 0; k < n && !clash; ++k) clash = meet(&q, &p[k]->shaft, SNUG);
                if (!clash) return 1;
            }
    }
    return 0;
}

typedef struct Search {
    const Quad *core;
    const Place *p;
    int np, want;
    int pick[MAX_WANT], best[MAX_WANT], nbest;
    float score;
} Search;

static float place_score(const Search *S, int k) { return 10.0f + 2.0f * (float)S->p[k].h.lifts + (S->p[k].own ? 1.5f : 0.0f); }

static void search(Search *S, int n, int from, float s) {
    if (n && s + 3.0f > S->score) {
        const Place *q[MAX_WANT];
        for (int k = 0; k < n; ++k) q[k] = &S->p[S->pick[k]];
        const float t = s + (stair_room(S->core, q, n) ? 3.0f : 0.0f);
        if (t > S->score + 1e-3f) { S->score = t; S->nbest = n; memcpy(S->best, S->pick, sizeof(S->best)); }
    }
    if (n == S->want) return;
    for (int k = from; k < S->np; ++k) {
        float t = place_score(S, k);
        int ok = 1;
        for (int j = 0; j < n && ok; ++j) {
            const Place *a = &S->p[S->pick[j]], *b = &S->p[k];
            ok = !meet(&a->shaft, &b->shaft, SNUG) && !meet(&a->strip, &b->shaft, SNUG) && !meet(&a->shaft, &b->strip, SNUG);
            t += a->h.face == b->h.face ? 1.0f : 0.0f;   /* one hall for both in the lobby */
        }
        if (!ok || s + t + (float)(S->want - n - 1) * 17.0f + 3.0f <= S->score) continue;
        S->pick[n] = k;
        search(S, n + 1, k + 1, s + t);
    }
}

/* The best halls for up to `want` banks round a section's core: how many. The plate's own hall first if it is one of them. shun: walls
 * to keep off, a bit each, and pairs (16), so that what stands on the tower or under it has room for its own. */
static int choose_halls(const BGraph *g, int sec, int core, int want, const Taken *taken, int lobby, int shun, Place *out) {
    BHall h[MAX_PLACE];
    Place *p = (Place *)malloc(sizeof(Place) * MAX_PLACE);
    BCore c;
    const int n = core_halls(g, sec, core, &c, h, MAX_PLACE);
    int np = 0;
    if (!p) fatal("out of memory planning lifts");
    for (int k = 0; k < n; ++k) {
        p[np] = place_of(&h[k]);
        p[np].own = k == 0;
        if (taken && !fits(&p[np], taken)) continue;
        if ((shun >> h[k].face & 1) || ((shun & 16) && h[k].lifts > 1)) continue;
        if (lobby >= 0 && k && (!foot_holds(&g->sec[lobby].foot, &p[np].strip) || in_entrance(g, &p[np].shaft))) continue;
        np++;
    }
    const Quad core_ = core_quad(&c);
    Search S = { &core_, p, np, want > MAX_WANT ? MAX_WANT : want, { 0 }, { 0 }, 0, 0.0f };
    search(&S, 0, 0, 0.0f);
    for (int k = 0; k < S.nbest; ++k) out[k] = p[S.best[k]];
    free(p);
    return S.nbest;
}

/* ------------------------------------------------------------ the change --- */

/* On the floor where the lifts are changed: can you walk from the arriving lifts' hall to each of those that leave? */
static int can_change(const BFoot *f, const Place *arr, int na, const Place *dep, int nd) {
    enum { G = 160 };
    static const float STEP = 0.25f;
    float x0 = 1e9f, z0 = 1e9f, x1 = -1e9f, z1 = -1e9f;
    for (int k = 0; k < f->outer.n; ++k) { x0 = minf(x0, f->outer.x[k]); x1 = maxf(x1, f->outer.x[k]); z0 = minf(z0, f->outer.z[k]); z1 = maxf(z1, f->outer.z[k]); }
    const int w = (int)((x1 - x0) / STEP) + 1, d = (int)((z1 - z0) / STEP) + 1;
    if (w > G * 2 || d > G * 2) return 1;
    uint8_t *m = (uint8_t *)calloc((size_t)(w * d), 1);
    int *q = (int *)malloc(sizeof(int) * (size_t)(w * d)), head = 0, tail = 0, ok = 1;
    if (!m || !q) fatal("out of memory planning lifts");
    Quad solid[2 * BL_MAX_BANK];
    int ns = 0;
    for (int k = 0; k < na; ++k) solid[ns++] = hall_quad(&arr[k].h, WALK * -1.0f + 0.05f, SHAFT + WALK, WALK);
    for (int k = 0; k < nd; ++k) solid[ns++] = hall_quad(&dep[k].h, WALK * -1.0f + 0.05f, SHAFT + WALK, WALK);
    for (int j = 0; j < d; ++j)
        for (int i = 0; i < w; ++i) {
            const float x = x0 + (float)i * STEP, z = z0 + (float)j * STEP;
            float qx, qz;
            int no = !bfoot_contains(f, x, z) || bfoot_boundary_dist(f, x, z, &qx, &qz) < WALK;
            for (int k = 0; k < ns && !no; ++k) {
                float u, v, lu, lv;
                in_frame(&solid[k], x, z, &u, &v, &lu, &lv);
                no = u > 0.0f && v > 0.0f && u < lu && v < lv;
            }
            m[j * w + i] = (uint8_t)(no ? 1 : 0);
        }
#define CELL_AT(P) ((int)((0.5f * ((P)->strip.z[0] + (P)->strip.z[2]) - z0) / STEP + 0.5f) * w + (int)((0.5f * ((P)->strip.x[0] + (P)->strip.x[2]) - x0) / STEP + 0.5f))
    const int s = CELL_AT(&arr[0]);
    if (m[s]) ok = 0;
    else { m[s] = 2; q[tail++] = s; }
    while (head < tail) {
        const int c = q[head++], ci = c % w, cj = c / w;
        static const int DI[4] = { 1, -1, 0, 0 }, DJ[4] = { 0, 0, 1, -1 };
        for (int e = 0; e < 4; ++e) {
            const int i = ci + DI[e], j = cj + DJ[e];
            if (i < 0 || j < 0 || i >= w || j >= d || m[j * w + i]) continue;
            m[j * w + i] = 2;
            q[tail++] = j * w + i;
        }
    }
    for (int k = 1; k < na; ++k) ok = ok && m[CELL_AT(&arr[k])] == 2;
    for (int k = 0; k < nd; ++k) ok = ok && m[CELL_AT(&dep[k])] == 2;
#undef CELL_AT
    free(m); free(q);
    return ok;
}

/* ------------------------------------------------------------- the banks --- */

static BBank *bank_add(BLifts *L, int sec, int core, int from, const Place *p) {
    if (L->nbank >= BL_MAX_BANK) return NULL;
    BBank *b = &L->bank[L->nbank++];
    memset(b, 0, sizeof(*b));
    b->sec = sec; b->core = core; b->from = from; b->to = BL_NOWHERE; b->hall = p->h;
    return b;
}

/* Shares floors [lo, hi) out among n banks, the low ones first. */
static void share_floors(BBank **b, int n, int lo, int hi) {
    for (int k = 0; k < n; ++k) { b[k]->lo = lo + (hi - lo) * k / n; b[k]->hi = lo + (hi - lo) * (k + 1) / n; }
}

/* Everything that stands on the floor the lifts of `from` start on. */
static Taken landing(const BLifts *L, int from) {
    Taken t;
    t.n = 0;
    for (int k = 0; k < L->nbank; ++k)
        if (L->bank[k].from == from || L->bank[k].to == from) t.at[t.n++] = place_of(&L->bank[k].hall);
    return t;
}

/* A bank for the floors of section u, which stands on the tower: up through the tower's core from where the tower's own last start, its hall
 * there an alcove in that core. */
static int bank_above(const BGraph *g, const Building *b, BLifts *L, int u) {
    const int from = L->change == BL_NOWHERE ? BL_LOBBY : L->change;
    const Taken t = landing(L, from);
    BCore c;
    BHall h[MAX_PLACE];
    if (!core_halls(g, L->main, L->change == BL_NOWHERE ? g->sec[L->main].core : L->upper, &c, h, 1)) return 0;
    const Quad tower = core_quad(&c);
    float least = 1e9f;
    Place best;
    int bestCore = -1;
    for (int k = -1; k < OFFICE_CORE_SCHEMES * 4; k += k == 0 ? 4 : 1) {   /* its own core's place, then any */
        const int core = k < 0 ? g->sec[u].core : k;
        const float suits = k < 0 ? 0.0f : core_suits(g, b, u, core);
        if (suits < 0.0f) continue;
        const int n = core_halls(g, u, core, &c, h, MAX_PLACE);
        for (int i = 0; i < n; ++i) {
            Place p = place_of(&h[i]);
            if (!holds(&tower, &p.shaft, SNUG)) continue;
            int ok = 1;
            for (int s = 0; s < g->nsec && ok; ++s) {   /* and through what stands between them */
                BCore m;
                if (s == u || !core_stacked(g, u, s) || !core_stacked(g, s, L->main) || !planned_core(g, L, s, &m)) continue;
                const Quad q = core_quad(&m);
                ok = holds(&q, &p.shaft, SNUG);
            }
            /* the way out of the tower's core from its doors */
            float a, v, lu, lv, out = 1e9f;
            const float cx = 0.5f * (h[i].x[0] + h[i].x[h[i].lifts - 1]), cz = 0.5f * (h[i].z[0] + h[i].z[h[i].lifts - 1]);
            for (float r = 0.0f; r < 40.0f && out > 1e8f; r += 0.25f) {
                in_frame(&tower, cx + h[i].nx * r, cz + h[i].nz * r, &a, &v, &lu, &lv);
                if (a < 0.0f || v < 0.0f || a > lu || v > lv) out = r;
            }
            p.strip = hall_quad(&h[i], -maxf(STRIP, out), 0.0f, 0.0f);
            if (!ok || !fits(&p, &t)) continue;
            const float cost = suits + (k < 0 ? 0.0f : 0.5f) + 0.2f * out - 0.3f * (float)h[i].lifts + (i ? 0.1f : 0.0f);
            if (cost < least) { least = cost; best = p; bestCore = core; }
        }
    }
    if (bestCore < 0) return 0;
    BBank *k = bank_add(L, u, bestCore, from, &best);
    if (!k) return 0;
    bsec_floors(g, u, &k->lo, &k->hi);
    return 1;
}

/* Does section d's core c hold every shaft that goes up through it from the lobby? */
static int carries(const BGraph *g, const BLifts *L, int d, const BCore *c) {
    const Quad q = core_quad(c);
    for (int k = 0; k < L->nbank; ++k) {
        if (L->bank[k].from != BL_LOBBY || !core_stacked(g, L->bank[k].sec, d)) continue;
        const Place p = place_of(&L->bank[k].hall);
        if (!holds(&q, &p.shaft, SNUG)) return 0;
    }
    return 1;
}

/* A bank for the floors of section d, which carries the tower: from the lobby, in the tower's core if its hall can be there. Its core stays where
 * it is if that will do, else it moves to a place that still holds all that goes up through it. */
static int bank_below(const BGraph *g, const Building *b, BLifts *L, int d, int lobby) {
    const Taken t = landing(L, BL_LOBBY);
    BCore c;
    BHall h[MAX_PLACE], own[1];
    int lo, hi;
    if (!core_halls(g, L->main, g->sec[L->main].core, &c, own, 1)) return 0;
    const Quad tower = core_quad(&c);
    const int floors = bsec_floors(g, d, &lo, &hi);
    float least = 1e9f, leastAway = 0.0f;
    int bestCore = -1;
    Place best;
    for (int k = -1; k < OFFICE_CORE_SCHEMES * 4 && !(k == 0 && bestCore >= 0); k += k == 0 ? 4 : 1) {   /* its own core's place, then any */
        const int core = k < 0 ? g->sec[d].core : k;
        const float suits = k < 0 ? 0.0f : core_suits(g, b, d, core);
        if (suits < 0.0f) continue;
        const int n = core_halls(g, d, core, &c, h, MAX_PLACE);
        if (k >= 0 && n && !carries(g, L, d, &c)) continue;
        for (int i = 0; i < n; ++i) {
            const Place p = place_of(&h[i]);
            if (!fits(&p, &t) || !foot_holds(&g->sec[lobby].foot, &p.shaft) || !foot_holds(&g->sec[lobby].foot, &p.strip) || in_entrance(g, &p.shaft)) continue;
            int ok = 1;
            for (int s = 0; s < g->nsec && ok; ++s) {
                BCore m;
                if (s == d || s == lobby || !core_stacked(g, d, s) || !planned_core(g, L, s, &m)) continue;
                const Quad q = core_quad(&m);
                ok = holds(&q, &p.shaft, SNUG);
            }
            int ground[IN_TOWERS];
            for (int s = bgen_ground_cores(g, lobby, ground, IN_TOWERS) - 1; s >= 0 && ok; --s) {   /* a twin's other tower has its core there */
                BCore m;
                if (ground[s] == L->main || !bsec_core(g, ground[s], &m)) continue;
                const Quad q = core_quad(&m);
                ok = !meet(&q, &p.shaft, SNUG) && !meet(&q, &p.strip, SNUG);
            }
            if (!ok) continue;
            float away = 0.0f;   /* how far past the tower's core it stands */
            for (int e = 0; e < 4; ++e) {
                float u, v, lu, lv;
                in_frame(&tower, p.shaft.x[e], p.shaft.z[e], &u, &v, &lu, &lv);
                away = maxf(away, maxf(maxf(-u, u - lu), maxf(-v, v - lv)));
            }
            const float cost = suits + away + (i ? 0.2f : 0.0f) + (h[i].lifts == 2 && floors <= 4 ? 0.5f : 0.0f);
            if (cost < least) { least = cost; leastAway = away; best = p; bestCore = core; }
        }
    }
    if (bestCore < 0) return 0;
    BBank *k = bank_add(L, d, bestCore, BL_LOBBY, &best);
    if (!k) return 0;
    k->lo = lo; k->hi = hi;
    k->beside = leastAway >= SNUG + 0.7f;
    return 1;
}

/* What is wrong with a plan, the worst first: no change where there should be one, a core that moves at it, and the floors of the
 * sections its lifts miss. */
static int faults(const BGraph *g, const BLifts *L) {
    int n = (L->nochange ? 1000000 : 0) + (L->upper != g->sec[L->main].core ? 10000 : 0), lo, hi;
    for (int i = 0; i < g->nsec; ++i) if (L->missed >> i & 1u) n += bsec_floors(g, i, &lo, &hi);
    return n;
}

static int plan(const BGraph *g, const Building *b, int lobby, int tower, int first_, int shun, BLifts *L) {
    memset(L, 0, sizeof(*L));
    L->main = tower; L->change = BL_NOWHERE; L->upper = g->sec[tower].core;
    int lo, hi, top;
    bsec_floors(g, tower, &lo, &hi);
    top = hi;
    for (int u = 0; u < g->nsec; ++u) {
        int a, z;
        if (u == tower || !core_stacked(g, u, tower) || g->sec[u].type == SEC_BRIDGE) continue;
        bsec_floors(g, u, &a, &z);
        if (z > top) top = z;
    }
    Place p[MAX_WANT], q[MAX_WANT];
    BBank *of[MAX_WANT];
    int change = top >= CHANGE_FROM && hi - lo >= ONE_BANK + CHANGE_STOREYS ? change_floor(g, tower, lo, hi) : BL_NOWHERE;
    for (;;) {
        const int more = change != BL_NOWHERE, end = more ? change - 1 : hi, all = banks_wanted(end - lo), want = more && all > 2 ? 2 : all;
        const int n = choose_halls(g, tower, g->sec[tower].core, want + more, NULL, lobby, shun, p);
        if (!n) return 0;
        const int locals = n > want ? want : n;   /* short of room, the highest bank goes on to the change */
        if (more && n > want && p[n - 1].h.lifts == 1)   /* the one that only goes there would sooner be a pair */
            for (int k = n - 2; k > 0; --k) if (p[k].h.lifts == 2) { const Place s = p[k]; p[k] = p[n - 1]; p[n - 1] = s; break; }
        L->nbank = 0;
        for (int k = 0; k < n; ++k) of[k] = bank_add(L, tower, g->sec[tower].core, BL_LOBBY, &p[k]);
        share_floors(of, locals, lo, end);
        if (!more) break;
        of[n - 1]->to = change;
        /* the lifts above it: round the same core if both sets of doors are clear on the floor between, as real ones are, else round
         * whichever other leaves them so */
        Taken t;
        t.n = 1; t.at[0] = p[n - 1];
        const int first = change + CHANGE_STOREYS, wantUp = banks_wanted(hi - first);
        float least = 1e9f;
        int bestN = 0;
        Place up[MAX_WANT];
        for (int k = -1; k < OFFICE_CORE_SCHEMES * 4 && !(k > -1 && L->upper == g->sec[tower].core && bestN); k += k == 0 ? 4 : 1) {
            const int core = k < 0 ? g->sec[tower].core : k;
            const float suits = k < 0 ? 0.0f : core_suits(g, b, tower, core);
            if (suits < 0.0f) continue;
            const int m = choose_halls(g, tower, core, wantUp, &t, -1, 0, up);
            if (!m || !can_change(&g->sec[tower].foot, &p[n - 1], 1, up, m)) continue;
            int lifts = 0;
            for (int k = 0; k < m; ++k) lifts += up[k].h.lifts;
            const float cost = suits + (float)(wantUp - m) * 0.6f - 0.05f * (float)lifts;
            if (cost < least) { least = cost; L->upper = core; bestN = m; memcpy(q, up, sizeof(q)); }
        }
        if (!bestN) { change = BL_NOWHERE; L->upper = g->sec[tower].core; L->nochange = 1; continue; }   /* no room to change: the whole tower from the lobby */
        L->change = change;
        for (int k = 0; k < bestN; ++k) of[k] = bank_add(L, tower, L->upper, change, &q[k]);
        share_floors(of, bestN, first, hi);
        break;
    }
    for (int u = 0; u < g->nsec; ++u) {
        BCore m;
        if (u != tower && core_stacked(g, u, tower) && g->sec[u].type != SEC_BRIDGE && bsec_core(g, u, &m) && !bank_above(g, b, L, u)) L->missed |= 1u << u;
    }
    for (int d = g->nsec - 1; d >= 0 && first_; --d) {   /* a twin's podium has its bank by the first of them */
        BCore m;
        if (d != tower && d != lobby && !bsec_grounded(&g->sec[d]) && core_stacked(g, tower, d) && bsec_core(g, d, &m) && !bank_below(g, b, L, d, lobby)) L->missed |= 1u << d;
    }
    return 1;
}

int bgen_lifts(const BGraph *g, const Building *b, int lobby, int tower, BLifts *L) {
    BCore c;
    int ground[IN_TOWERS];
    if (!bsec_core(g, tower, &c)) return 0;
    const int nt = bgen_ground_cores(g, lobby, ground, IN_TOWERS), first = nt < 1 || ground[0] == tower;
    if (!plan(g, b, lobby, tower, first, 0, L)) return 0;
    int left = faults(g, L);
    for (int v = 1; v < 10 && left > 0; ++v) {   /* its own halls elsewhere, if that puts any of it right */
        BLifts M;
        if (!plan(g, b, lobby, tower, first, (v % 5 ? 1 << (v % 5 - 1) : 0) | (v >= 5 ? 16 : 0), &M)) continue;
        const int m = faults(g, &M);
        if (m < left) { left = m; *L = M; }
    }
    return 1;
}

int bgen_lifts_sound(const BGraph *g, const BLifts *L, const char **why) {
    for (int i = 0; i < L->nbank; ++i) {
        const BBank *a = &L->bank[i];
        const Place pa = place_of(&a->hall);
        if (a->lo >= a->hi && a->to == BL_NOWHERE) { *why = "a bank goes nowhere"; return 0; }
        for (int j = i + 1; j < L->nbank; ++j) {
            const BBank *c = &L->bank[j];
            const Place pc = place_of(&c->hall);
            /* two that start on one floor stand side by side all the way up the shorter; one that ends on the floor another starts from, there */
            if (a->from != c->from && a->to != c->from && c->to != a->from) continue;
            if (meet(&pa.shaft, &pc.shaft, SNUG + 0.02f)) { *why = "two banks share a shaft"; return 0; }
        }
    }
    int lo, hi;
    bsec_floors(g, L->main, &lo, &hi);
    for (int k = lo; k < hi; ++k) {
        int n = 0;
        for (int i = 0; i < L->nbank; ++i) n += L->bank[i].sec == L->main && k >= L->bank[i].lo && k < L->bank[i].hi;
        const int on = L->change != BL_NOWHERE && k >= L->change - 1 && k < L->change + CHANGE_STOREYS;
        if (n != (on ? 0 : 1)) { *why = "a floor hasn't one bank"; return 0; }
    }
    return 1;
}

void bgen_place_lifts(BGraph *g, const Building *b) {
    int sec[4], tower[BL_TOWERS];
    g->nlifts = 0;
    if (!interior_sections(g, sec, 4)) return;
    const int n = bgen_ground_cores(g, sec[0], tower, BL_TOWERS);
    for (int k = 0; k < n; ++k) if (bgen_lifts(g, b, sec[0], tower[k], &g->lifts[g->nlifts])) g->nlifts++;
    int of[BG_MAX_SECT] = { 0 };
    for (int k = 0; k < g->nlifts; ++k) {
        BLifts *L = &g->lifts[k];
        for (int i = 0; i < L->nbank; ++i) {
            BBank *q = &L->bank[i];
            q->nth = of[q->sec]++;
            if (q->sec != L->main) g->sec[q->sec].core = (uint8_t)q->core;
        }
        if (L->change != BL_NOWHERE) { g->sec[L->main].change = (int16_t)L->change; g->sec[L->main].upper = (uint8_t)L->upper; }
    }
}

const BLifts *bsec_lifts(const BGraph *g, int sec) {
    for (int k = 0; k < g->nlifts; ++k) if (g->lifts[k].main == sec) return &g->lifts[k];
    return NULL;
}

const BLifts *bsec_lifts_to(const BGraph *g, int sec) {
    for (int t = 0; t < g->nlifts; ++t)
        for (int k = 0; k < g->lifts[t].nbank; ++k) if (g->lifts[t].bank[k].sec == sec) return &g->lifts[t];
    return NULL;
}

int bsec_banks(const BGraph *g, int sec, const BBank **out, int max) {
    int n = 0;
    for (int t = 0; t < g->nlifts; ++t)   /* (as they are numbered: BBank.nth) */
        for (int k = 0; k < g->lifts[t].nbank && n < max; ++k) if (g->lifts[t].bank[k].sec == sec) out[n++] = &g->lifts[t].bank[k];
    return n;
}

void bbank_floors(const BBank *q, int *lowest, int *highest) {
    *lowest = q->hi > q->lo ? q->lo : q->to;
    *highest = q->to != BL_NOWHERE ? q->to : q->hi - 1;
}

int bsec_hall_code(const BGraph *g, int sec, int k) {
    for (int t = 0; t < g->nlifts; ++t)
        for (int i = 0; i < g->lifts[t].nbank; ++i) {
            const BBank *q = &g->lifts[t].bank[i];
            if (q->sec == sec && k >= q->lo && k < q->hi) return OFFICE_HALL_CODE(q->hall.face, q->hall.lifts, q->hall.at);
        }
    return 0;
}
