#include "building_internal.h"
#include "change_floor.h"
#include "floor_plate.h"

/* Where an office tower's lifts, stairs and risers stand (explorable interiors, EI1c2a; docs/explorable-interiors-target.md,
 * "Where the core stands"): in the middle of the floor, off it, against a face or in a corner. A section's floors are
 * planned round it (src/office/tile_rules.h: OT_CORE_*, which BSection.core holds), its facades black out the glass it
 * stands against, and a section stacked on another keeps its lifts over that one's, so far as their plates let it.
 *
 * The tallest section of a stack chooses, by the building's seed; those above and below it follow. A core against a face
 * takes a side away from the street and the door if one will do, and every core stands on the floors below it, down to a
 * lobby with room before its lifts and round its door (EI2: src/gen/interior_anchors.c plans the lobby round the same core). */

enum { CK_MID = 0, CK_OFF, CK_FACE, CK_CORNER, CK_COUNT };
static const float KIND_SHARE[CK_COUNT] = { 0.46f, 0.17f, 0.26f, 0.11f };

#define CORE_SHARE  0.19f   /* of the plate: what a core's lifts, stairs, risers and toilets take */
#define SHARE_MIN   0.05f
#define SHARE_MAX   0.36f
#define ASPECT_MAX  3.4f
#define HALL_LEAST  3.2f    /* the floor a lobby needs before the lifts (m) */
#define DOOR_CLEAR  3.6f    /* and within its front door */
#define NO_LANDING  8.0f    /* what a core that can't come down to the ground costs: the last to be taken */

typedef struct CorePlate { int ok, a16, b16, cut16; float ox, oz, ex, ez; } CorePlate;   /* its frame: x along (ex, ez), z along (ez, -ex) */

static int kind_of(int core) {
    const int scheme = core >> 2;
    return scheme == 0 ? CK_MID : scheme < 3 ? CK_OFF : scheme < 8 ? CK_FACE : CK_CORNER;   /* OT_CORE_OFF, _FACE, _CORNER */
}

static CorePlate plate_of(const BGraph *g, const BSection *s) {
    CorePlate p;
    OfficeRect r;
    memset(&p, 0, sizeof(p));
    if (!bsec_open_plan(g, s) || s->foot.hole.n || !office_rect_outline(s->foot.outer.x, s->foot.outer.z, s->foot.outer.n, &r)) return p;
    p.ok = 1;
    p.cut16 = r.diag ? office_cut16(r.diag) : 0;
    p.a16 = r.own[0] + 2 * p.cut16; p.b16 = r.own[1] + 2 * p.cut16;
    p.ex = r.ex; p.ez = r.ez;
    p.ox = s->foot.outer.x[r.f0] - r.ex * r.cut; p.oz = s->foot.outer.z[r.f0] - r.ez * r.cut;
    return p;
}

/* A plate's core in its own frame, metres; the faces it stands against, a bit each. */
static int core_rect(const CorePlate *p, int core, Rect *r, int *wall) {
    int q[4];
    if (!office_core_rect(p->a16, p->b16, p->cut16, core, q, wall)) return 0;
    r->x0 = (float)q[0] / 16.0f; r->z0 = (float)q[1] / 16.0f; r->x1 = (float)q[2] / 16.0f; r->z1 = (float)q[3] / 16.0f;
    return 1;
}

/* Rect r of plate p in plate q's frame; 0 if one is turned against the other. */
static int rect_in(const CorePlate *p, const Rect *r, const CorePlate *q, Rect *out) {
    const float along = p->ex * q->ex + p->ez * q->ez;
    if (fabsf(along) > 0.01f && fabsf(along) < 0.9999f) return 0;
    float x[2], z[2];
    for (int i = 0; i < 2; ++i) {
        const float u = i ? r->x1 : r->x0, v = i ? r->z1 : r->z0;
        const float wx = p->ox + p->ex * u + p->ez * v - q->ox, wz = p->oz + p->ez * u - p->ex * v - q->oz;
        x[i] = wx * q->ex + wz * q->ez;
        z[i] = wx * q->ez - wz * q->ex;
    }
    out->x0 = minf(x[0], x[1]); out->x1 = maxf(x[0], x[1]);
    out->z0 = minf(z[0], z[1]); out->z1 = maxf(z[0], z[1]);
    return 1;
}

static float rect_area(const Rect *r) { return maxf(r->x1 - r->x0, 0.0f) * maxf(r->z1 - r->z0, 0.0f); }

/* The share of a not over b. */
static float rect_off(const Rect *a, const Rect *b) {
    const Rect c = { maxf(a->x0, b->x0), maxf(a->z0, b->z0), minf(a->x1, b->x1), minf(a->z1, b->z1) };
    return 1.0f - rect_area(&c) / maxf(rect_area(a), 1e-3f);
}

static int side_bit(float nx, float nz) { return fabsf(nx) > fabsf(nz) ? (nx < 0.0f ? SIDE_W : SIDE_E) : (nz < 0.0f ? SIDE_S : SIDE_N); }

/* The sides of the building (SIDE_*) that plate faces look out of. */
static int faces_sides(const CorePlate *p, int faces) {
    int sides = 0;
    for (int f = 0; f < 4; ++f) {
        if (!(faces >> f & 1)) continue;
        /* face 0 runs along (ex, ez) and looks out against (ez, -ex); each next one a quarter turn on */
        const float nx[4] = { -p->ez, p->ex, p->ez, -p->ex }, nz[4] = { p->ex, p->ez, -p->ex, -p->ez };
        sides |= side_bit(nx[f], nz[f]);
    }
    return sides;
}

static int door_side(const BGraph *g) {
    for (int d = 0; d < g->ndoor; ++d) {
        if (g->door[d].type != DOOR_PRIMARY) continue;
        const BLoop *l = &g->sec[g->door[d].section].foot.outer;
        const int k = g->door[d].face, j = (k + 1) % l->n;
        return side_bit(-(l->z[j] - l->z[k]), l->x[j] - l->x[k]);
    }
    return 0;
}

#define TO_BUILDING(PX, PZ, X, Z) do { const float u = (PX), v = (PZ); (X) = p->ox + p->ex * u + p->ez * v; (Z) = p->oz + p->ez * u - p->ex * v; } while (0)
/* The lifts of hall h of a plate p whose core is r, in the building's frame. */
static BHall hall_in_building(const CorePlate *p, const Rect *r, const OfficeHall *h) {
    static const float E[4][2] = { { 1, 0 }, { 0, 1 }, { -1, 0 }, { 0, -1 } };   /* the way each face of a plate runs, in its frame; it looks in the way the next one does */
    BHall q;
    memset(&q, 0, sizeof(q));
    const float a = (float)p->a16 / 16.0f, b = (float)p->b16 / 16.0f;
    const float *e = E[h->face], *n = E[(h->face + 1) & 3];
    const float ox = h->face == 1 || h->face == 2 ? a : 0.0f, oz = h->face >= 2 ? b : 0.0f;
    const float in = h->face == 0 ? r->z0 : h->face == 1 ? a - r->x1 : h->face == 2 ? b - r->z1 : r->x0;
    q.face = h->face; q.at = h->at; q.lifts = h->lifts;
    for (int k = 0; k < h->lifts; ++k) {
        const float along = h->u + ((float)k - 0.5f * (float)(h->lifts - 1)) * h->pitch;
        TO_BUILDING(ox + e[0] * along + n[0] * in, oz + e[1] * along + n[1] * in, q.x[k], q.z[k]);
    }
    q.nx = -(p->ex * n[0] + p->ez * n[1]); q.nz = -(p->ez * n[0] - p->ex * n[1]);
    return q;
}

/* Section i's core, standing where `core` says on its plate p. */
static int core_at(const BGraph *g, int i, const CorePlate *p, int core, BCore *c) {
    Rect r;
    OfficeHall h;
    memset(c, 0, sizeof(*c));
    if (!p->ok || !core_rect(p, core, &r, NULL) || !office_hall(g->seed, i, p->a16, p->b16, p->cut16, core, &h)) return 0;
    for (int k = 0; k < 4; ++k) TO_BUILDING(k == 1 || k == 2 ? r.x1 : r.x0, k >= 2 ? r.z1 : r.z0, c->x[k], c->z[k]);
    const BHall q = hall_in_building(p, &r, &h);
    c->lifts = q.lifts;
    for (int k = 0; k < q.lifts; ++k) { c->lx[k] = q.x[k]; c->lz[k] = q.z[k]; }
    c->nx = q.nx; c->nz = q.nz;
    return 1;
}

/* Does section i stand, by way of others, on section j? */
static int stack_on(const BGraph *g, int i, int j) {
    const BSection *s = &g->sec[i];
    for (int k = 0; k < s->nbelow; ++k)
        if (s->below[k] == j || (g->sec[s->below[k]].y0 < s->y0 - 0.01f && stack_on(g, s->below[k], j))) return 1;
    return 0;
}

/* Does the core stand wholly in footprint f (its corners do, a hair inside)? */
static int core_within(const BCore *c, const BFoot *f) {
    for (int k = 0; k < 4; ++k)
        if (!bfoot_contains(f, 0.99f * c->x[k] + 0.01f * c->x[(k + 2) & 3], 0.99f * c->z[k] + 0.01f * c->z[(k + 2) & 3])) return 0;
    return 1;
}

/* Would this core do on the ground? 0 if it would stand past the sections below, or in the way of the front door, or with its
 * lifts opening on less floor than their hall takes. */
static int core_lands(const BGraph *g, int i, const BCore *c) {
    for (int j = 0; j < g->nsec; ++j) {
        const BFoot *f = &g->sec[j].foot;
        if (!stack_on(g, i, j)) continue;
        if (!core_within(c, f)) return 0;
        if (!bsec_grounded(&g->sec[j]) || g->groundMode == GF_RETAIL || g->groundMode == GF_VOID) continue;
        for (int k = 0; k < c->lifts; ++k)
            for (int e = -1; e <= 1; e += 2) {
                const float side = (float)e * 0.48f * OFFICE_LIFT;
                if (!bfoot_contains(f, c->lx[k] + c->nx * HALL_LEAST - c->nz * side, c->lz[k] + c->nz * HALL_LEAST + c->nx * side)) return 0;
            }
        for (int d = 0; d < g->ndoor; ++d) {
            const BDoor *dr = &g->door[d];
            if (dr->section != j || dr->type != DOOR_PRIMARY) continue;
            const BLoop *l = &f->outer;
            const int k1 = (dr->face + 1) % l->n;
            float ex = l->x[k1] - l->x[dr->face], ez = l->z[k1] - l->z[dr->face];
            const float len = sqrtf(ex * ex + ez * ez);
            ex /= len; ez /= len;
            /* the core's corners as the door sees them: along the face from its middle, and in from it */
            float a0 = 1e9f, a1 = -1e9f, d0 = 1e9f;
            for (int k = 0; k < 4; ++k) {
                const float x = c->x[k] - l->x[dr->face], z = c->z[k] - l->z[dr->face], a = x * ex + z * ez - dr->u, in = x * ez - z * ex;
                a0 = minf(a0, a); a1 = maxf(a1, a); d0 = minf(d0, in);
            }
            if (d0 < DOOR_CLEAR && a0 < 0.5f * dr->width + 1.5f && a1 > -0.5f * dr->width - 1.5f) return 0;
        }
    }
    return 1;
}

/* How ill a core place suits a plate (below 0: it won't do). seat: a neighbour in the stack's core in this plate's frame,
 * which this one is to stand over (seated 1) or carry (seated -1). */
static float core_cost(const BGraph *g, const Building *b, int i, const CorePlate *p, int core, const Rect *seat, int seated, int keep) {
    Rect r;
    int wall;
    if (!core_rect(p, core, &r, &wall)) return -1.0f;
    const float w = r.x1 - r.x0, d = r.z1 - r.z0, share = w * d * 256.0f / ((float)p->a16 * (float)p->b16);
    const int kind = kind_of(core);
    if (kind != CK_MID && (share < SHARE_MIN || share > SHARE_MAX || maxf(w, d) > ASPECT_MAX * minf(w, d))) return -1.0f;
    float cost = fabsf(share - CORE_SHARE) + 0.10f * hash_float(hash3i(g->seed ^ 0x1A8Du, core, 0, 0));
    const int blank = faces_sides(p, wall), front = b->frontage, door = door_side(g);
    for (int s = 1; s <= 8; s <<= 1) if (blank & s) cost += (front & s ? 0.10f : 0.0f) + (door & s ? 0.25f : 0.0f);
    BCore at;
    if (core_at(g, i, p, core, &at) && !core_lands(g, i, &at)) cost += NO_LANDING;
    if (seated) cost += 3.0f * (seated > 0 ? rect_off(&r, seat) : rect_off(seat, &r)) + (kind != keep ? 0.12f : 0.0f);
    return cost;
}

/* The best place for section i's core: of one kind (kind >= 0), or of any. -1 if there is none; its cost in *least. */
static int core_best(const BGraph *g, const Building *b, int i, const CorePlate *p, int kind, const Rect *seat, int seated, int keep, float *least) {
    int best = -1;
    *least = 1e30f;
    for (int core = 0; core < OFFICE_CORE_SCHEMES * 4; core += core < 4 ? 4 : 1) {   /* 0 to 3 are all the middle */
        if (kind >= 0 && kind_of(core) != kind) continue;
        const float c = core_cost(g, b, i, p, core, seat, seated, keep);
        if (c >= 0.0f && c < *least) { *least = c; best = core; }
    }
    return best;
}

static int core_choose(const BGraph *g, const Building *b, int i, const CorePlate *p) {
    static const int ELSE[CK_COUNT] = { CK_MID, CK_FACE, CK_OFF, CK_CORNER };
    float h = hash_float(hash3i(g->seed ^ 0x1A88u, 0, 0, 0));
    int kind = 0;
    while (kind < CK_COUNT - 1 && h >= KIND_SHARE[kind]) h -= KIND_SHARE[kind++];
    float cost, least;
    int core = core_best(g, b, i, p, kind, NULL, 0, 0, &least);
    for (int k = 0; k < CK_COUNT && (core < 0 || least >= NO_LANDING); ++k) {
        const int c = core_best(g, b, i, p, ELSE[k], NULL, 0, 0, &cost);
        if (c >= 0 && (core < 0 || cost < NO_LANDING)) { core = c; least = cost; }
    }
    return core < 0 ? 0 : core;
}

typedef struct Cores { BGraph *g; const Building *b; CorePlate p[BG_MAX_SECT]; uint8_t done[BG_MAX_SECT]; } Cores;

/* Section i's core, seated on (1) or carrying (-1) section j's, which is placed. */
static void core_follow(Cores *C, int i, int j, int seated) {
    Rect own, seat;
    const int keep = C->g->sec[j].core;
    C->done[i] = 1;
    int core;
    float cost;
    if (core_rect(&C->p[j], keep, &own, NULL) && rect_in(&C->p[j], &own, &C->p[i], &seat)) core = core_best(C->g, C->b, i, &C->p[i], -1, &seat, seated, kind_of(keep), &cost);
    else core = core_choose(C->g, C->b, i, &C->p[i]);
    C->g->sec[i].core = (uint8_t)(core < 0 ? 0 : core);
}

static int stands_on(const BSection *s, int j) {
    for (int k = 0; k < s->nbelow; ++k) if (s->below[k] == j) return 1;
    return 0;
}

static void cores_up(Cores *C, int i) {
    for (int k = 0; k < C->g->nsec; ++k)
        if (C->p[k].ok && !C->done[k] && stands_on(&C->g->sec[k], i)) { core_follow(C, k, i, 1); cores_up(C, k); }
}

static void cores_down(Cores *C, int i) {
    for (int k = 0; k < C->g->sec[i].nbelow; ++k) {
        const int j = C->g->sec[i].below[k];
        if (C->p[j].ok && !C->done[j]) { core_follow(C, j, i, -1); cores_down(C, j); }
    }
}

void bgen_place_cores(BGraph *g, const Building *b) {
    Cores C;
    memset(&C, 0, sizeof(C));
    C.g = g; C.b = b;
    for (int i = 0; i < g->nsec; ++i) C.p[i] = plate_of(g, &g->sec[i]);
    for (;;) {
        int main_ = -1;
        for (int i = 0; i < g->nsec; ++i)
            if (C.p[i].ok && !C.done[i] && (main_ < 0 || g->sec[i].y1 - g->sec[i].y0 > g->sec[main_].y1 - g->sec[main_].y0 + 0.01f)) main_ = i;
        if (main_ < 0) return;
        g->sec[main_].core = (uint8_t)core_choose(g, b, main_, &C.p[main_]);
        C.done[main_] = 1;
        cores_up(&C, main_);
        cores_down(&C, main_);   /* what else stands on those (a twin's other shaft) chooses for itself */
    }
}

int bsec_core_sides(const BGraph *g, const BSection *s) {
    const CorePlate p = plate_of(g, s);
    Rect r;
    int wall;
    if (!p.ok) return 0;
    if (!core_rect(&p, s->core, &r, &wall)) wall = office_auto_walls(g->seed, (int)(s - g->sec), p.a16, p.b16, p.cut16);
    return faces_sides(&p, wall);
}

float bsec_core_seat(const BGraph *g, int i, int j) {
    const CorePlate p = plate_of(g, &g->sec[i]), q = plate_of(g, &g->sec[j]);
    Rect a, b, c;
    if (!p.ok || !q.ok || !core_rect(&p, g->sec[i].core, &a, NULL) || !core_rect(&q, g->sec[j].core, &b, NULL) || !rect_in(&p, &a, &q, &c)) return -1.0f;
    return 1.0f - rect_off(&c, &b);
}

int bsec_core(const BGraph *g, int i, BCore *c) {
    const CorePlate p = plate_of(g, &g->sec[i]);
    return core_at(g, i, &p, g->sec[i].core, c);
}

int core_halls(const BGraph *g, int i, int core, BCore *c, BHall *out, int max) {
    enum { MOST = 192 };
    OfficeHall h[MOST];
    const CorePlate p = plate_of(g, &g->sec[i]);
    Rect r;
    if (!core_at(g, i, &p, core, c)) return 0;
    core_rect(&p, core, &r, NULL);
    const int n = office_halls(g->seed, i, p.a16, p.b16, p.cut16, core, h, max < MOST ? max : MOST);
    for (int k = 0; k < n; ++k) out[k] = hall_in_building(&p, &r, &h[k]);
    return n;
}

int core_stacked(const BGraph *g, int i, int j) { return stack_on(g, i, j); }

float core_suits(const BGraph *g, const Building *b, int i, int core) {
    const CorePlate p = plate_of(g, &g->sec[i]);
    const float cost = p.ok ? core_cost(g, b, i, &p, core, NULL, 0, 0) : -1.0f;
    return cost >= NO_LANDING ? cost - NO_LANDING : cost;
}

int bgen_ground_cores(const BGraph *g, int si, int *out, int max) {
    int n = 0;
    while (n < max) {
        int best = -1;
        for (int i = 0; i < g->nsec; ++i) {
            BCore c;
            if (!stack_on(g, i, si) || (best >= 0 && g->sec[i].y1 - g->sec[i].y0 <= g->sec[best].y1 - g->sec[best].y0 + 0.01f)) continue;
            int apart = 1;   /* from the stacks that have their lifts */
            for (int k = 0; k < n && apart; ++k) apart = i != out[k] && !stack_on(g, i, out[k]) && !stack_on(g, out[k], i);
            if (apart && bsec_core(g, i, &c)) best = i;
        }
        if (best < 0) break;
        out[n++] = best;
    }
    return n;
}

int bsec_change_site(const BGraph *g, const BLifts *L, ChangeSite *s) {
    const CorePlate q = plate_of(g, &g->sec[L->main]), *p = &q;
    Rect r;
    memset(s, 0, sizeof(*s));
    if (L->change == BL_NOWHERE || !p->ok || !core_rect(p, L->upper, &r, &s->wall)) return 0;
    s->seed = g->seed; s->section = L->main; s->floor = L->change;
    s->a = (float)p->a16 / 16.0f; s->b = (float)p->b16 / 16.0f; s->cut = (float)p->cut16 / 16.0f;
    s->core[0] = r.x0; s->core[1] = r.z0; s->core[2] = r.x1; s->core[3] = r.z1;
    for (int k = 0; k < L->nbank && s->nhall < CHANGE_HALLS; ++k) {
        const BBank *b = &L->bank[k];
        if (b->from != L->change && b->to != L->change) continue;
        ChangeHall *h = &s->hall[s->nhall++];
        h->bank = k; h->lifts = b->hall.lifts; h->lo = b->lo; h->hi = b->hi; h->arrives = b->to == L->change;
        for (int i = 0; i < h->lifts; ++i) {   /* (TO_BUILDING, the other way) */
            const float x = b->hall.x[i] - p->ox, z = b->hall.z[i] - p->oz;
            h->x[i] = x * p->ex + z * p->ez;
            h->z[i] = x * p->ez - z * p->ex;
        }
        h->nx = roundf(b->hall.nx * p->ex + b->hall.nz * p->ez);
        h->nz = roundf(b->hall.nx * p->ez - b->hall.nz * p->ex);
    }
    return 1;
}
