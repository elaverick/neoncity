#include "building_internal.h"
#include "floor_plate.h"

/* Where an office tower's lifts, stairs and risers stand (explorable interiors, EI1c2a; docs/explorable-interiors-target.md,
 * "Where the core stands"): in the middle of the floor, off it, against a face or in a corner. A section's floors are
 * planned round it (src/office/tile_rules.h: OT_CORE_*, which BSection.core holds), its facades black out the glass it
 * stands against, and a section stacked on another keeps its lifts over that one's, so far as their plates let it.
 *
 * The tallest section of a stack chooses, by the building's seed; those above and below it follow. A core against a face
 * takes a side away from the street and the door if one will do. */

enum { CK_MID = 0, CK_OFF, CK_FACE, CK_CORNER, CK_COUNT };
static const float KIND_SHARE[CK_COUNT] = { 0.46f, 0.17f, 0.26f, 0.11f };

#define CORE_SHARE  0.19f   /* of the plate: what a core's lifts, stairs, risers and toilets take */
#define SHARE_MIN   0.05f
#define SHARE_MAX   0.36f
#define ASPECT_MAX  3.4f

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

/* How ill a core place suits a plate (below 0: it won't do). seat: a neighbour in the stack's core in this plate's frame,
 * which this one is to stand over (seated 1) or carry (seated -1). */
static float core_cost(const BGraph *g, const Building *b, const CorePlate *p, int core, const Rect *seat, int seated, int keep) {
    Rect r;
    int wall;
    if (!core_rect(p, core, &r, &wall)) return -1.0f;
    const float w = r.x1 - r.x0, d = r.z1 - r.z0, share = w * d * 256.0f / ((float)p->a16 * (float)p->b16);
    const int kind = kind_of(core);
    if (kind != CK_MID && (share < SHARE_MIN || share > SHARE_MAX || maxf(w, d) > ASPECT_MAX * minf(w, d))) return -1.0f;
    float cost = fabsf(share - CORE_SHARE) + 0.10f * hash_float(hash3i(g->seed ^ 0x1A8Du, core, 0, 0));
    const int blank = faces_sides(p, wall), front = b->frontage, door = door_side(g);
    for (int s = 1; s <= 8; s <<= 1) if (blank & s) cost += (front & s ? 0.10f : 0.0f) + (door & s ? 0.25f : 0.0f);
    if (seated) cost += 3.0f * (seated > 0 ? rect_off(&r, seat) : rect_off(seat, &r)) + (kind != keep ? 0.12f : 0.0f);
    return cost;
}

/* The best place for a section's core: of one kind (kind >= 0), or of any. -1 if there is none. */
static int core_best(const BGraph *g, const Building *b, const CorePlate *p, int kind, const Rect *seat, int seated, int keep) {
    int best = -1;
    float least = 1e30f;
    for (int core = 0; core < OFFICE_CORE_SCHEMES * 4; core += core < 4 ? 4 : 1) {   /* 0 to 3 are all the middle */
        if (kind >= 0 && kind_of(core) != kind) continue;
        const float c = core_cost(g, b, p, core, seat, seated, keep);
        if (c >= 0.0f && c < least) { least = c; best = core; }
    }
    return best;
}

static int core_choose(const BGraph *g, const Building *b, const CorePlate *p) {
    static const int ELSE[CK_COUNT] = { CK_MID, CK_FACE, CK_OFF, CK_CORNER };
    float h = hash_float(hash3i(g->seed ^ 0x1A88u, 0, 0, 0));
    int kind = 0;
    while (kind < CK_COUNT - 1 && h >= KIND_SHARE[kind]) h -= KIND_SHARE[kind++];
    int core = core_best(g, b, p, kind, NULL, 0, 0);
    for (int i = 0; i < CK_COUNT && core < 0; ++i) core = core_best(g, b, p, ELSE[i], NULL, 0, 0);
    return core < 0 ? 0 : core;
}

typedef struct Cores { BGraph *g; const Building *b; CorePlate p[BG_MAX_SECT]; uint8_t done[BG_MAX_SECT]; } Cores;

/* Section i's core, seated on (1) or carrying (-1) section j's, which is placed. */
static void core_follow(Cores *C, int i, int j, int seated) {
    Rect own, seat;
    const int keep = C->g->sec[j].core;
    C->done[i] = 1;
    int core;
    if (core_rect(&C->p[j], keep, &own, NULL) && rect_in(&C->p[j], &own, &C->p[i], &seat)) core = core_best(C->g, C->b, &C->p[i], -1, &seat, seated, kind_of(keep));
    else core = core_choose(C->g, C->b, &C->p[i]);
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
        g->sec[main_].core = (uint8_t)core_choose(g, b, &C.p[main_]);
        C.done[main_] = 1;
        cores_up(&C, main_);
        cores_down(&C, main_);   /* what else stands on those (a twin's other shaft) chooses for itself */
    }
}

int bsec_core_sides(const BGraph *g, const BSection *s) {
    const CorePlate p = plate_of(g, s);
    Rect r;
    int wall;
    return p.ok && core_rect(&p, s->core, &r, &wall) ? faces_sides(&p, wall) : 0;
}

float bsec_core_seat(const BGraph *g, int i, int j) {
    const CorePlate p = plate_of(g, &g->sec[i]), q = plate_of(g, &g->sec[j]);
    Rect a, b, c;
    if (!p.ok || !q.ok || !core_rect(&p, g->sec[i].core, &a, NULL) || !core_rect(&q, g->sec[j].core, &b, NULL) || !rect_in(&p, &a, &q, &c)) return -1.0f;
    return 1.0f - rect_off(&c, &b);
}
