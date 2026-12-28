#include "build_kit.h"
#include "change_floor.h"
#include "gates.h"

/* The floor where lifts are changed, as things to draw, light and walk round (EI9c): change_floor.c's plan of it, made of the same kit as the floors
 * of offices (floor_build.c). See floor_build.h change_build.
 *
 * Its floor and the panelled part of its walls are the stone of the building's own lobby (OFFICE_PLAIN_STONE, _CLAD); over the ledge the walls are the
 * core's concrete as it was cast, washed with light from rails that stand off it; the slab is bare, and long lamps hang under it on their trunking. */

#define CHANGE_KEY 2046u          /* the parts' ids are under it (floor_build.c: SHELL_KEY is 2047) */
enum { IT_WALLS = 1, IT_RAILS, IT_ROOMS, IT_DOORS = 8, IT_LIFTS = 16, IT_SIGNS = 40, IT_PIECES = 80, IT_LAMPS = 200 };

#define LAMP_Y      4.35f         /* the hung lamps: how high, how long, how far apart, how far in from the glass and from ring to ring */
#define LAMP_LONG   2.4f
#define LAMP_PITCH  3.9f
#define LAMP_IN     2.3f
#define LAMP_RING   4.2f
#define RAIL_Y      3.27f         /* the rails of light along the walls: their undersides, */
#define RAIL_OUT    0.26f         /* and how far they stand off the wall over the ledge */
#define LM_RAIL_M   1100.0f       /* lumens a metre up the wall, and what it lets fall down the stone */
#define LM_RAIL_DOWN 420.0f
#define CLAD_PANEL  1.2f          /* the cladding's panels (shaders/city/office.glsl OF_CLAD) */

static const ChangeRect WHOLE = { -1e3f, -1e3f, 1e3f, 1e3f };

static bool over(const ChangeRect *a, const ChangeRect *b) { return a->x0 < b->x1 && b->x0 < a->x1 && a->z0 < b->z1 && b->z0 < a->z1; }
static int way_of(float nx, float nz) {
    for (int k = 0; k < 4; ++k) if (CHANGE_DIR[k][0] * nx + CHANGE_DIR[k][1] * nz > 0.5f) return k;
    return 0;
}

/* What is built next is in a frame of its own: its z the way `dir`, its origin at (x, z) of the plate. */
static void at(B *b, float x, float z, int dir) {
    const float n = CHANGE_DIR[dir][0], c = CHANGE_DIR[dir][1];
    b->px = x; b->pz = z;
    b->ax = c; b->az = -n; b->bx = n; b->bz = c;
}
static void plain(B *b) { at(b, 0.0f, 0.0f, 0); }
static void item(B *b, int k) { b->item = k; b->sub = 0; }

/* ------------------------------------------------------------ the shell --- */

static void lay_floor(const ChangeFloor *c, const OtPlate *plate, OfficeFloor *f) {
    ChangeRect r[OFFICE_MAX_BLOCKS];
    memset(f, 0, sizeof(*f));
    if (plate) f->p = *plate;
    f->floorIdx = c->site.floor;
    f->a = c->site.a; f->b = c->site.b; f->cut = c->site.cut;
    f->hallX = c->outX; f->hallZ = c->outZ;
    const int tall = change_walls(c, CW_TALL, r, OFFICE_MAX_BLOCKS);
    f->nblock = tall + change_walls(c, CW_LOW, r + tall, OFFICE_MAX_BLOCKS - tall);
    for (int k = 0; k < f->nblock; ++k) {
        const float x = 0.5f * (r[k].x0 + r[k].x1), z = 0.5f * (r[k].z0 + r[k].z1);
        f->block[k] = (OfficeBlock){ r[k].x0, r[k].z0, r[k].x1, r[k].z1, x > c->site.core[0] && x < c->site.core[2] && z > c->site.core[1] && z < c->site.core[3], k < tall ? 0.0f : CHANGE_LOW, k < tall ? CHANGE_LEDGE : 0.0f };
    }
}

static void build_walls(B *b, const ChangeFloor *c, const OfficeFloor *f) {
    ChangeBox r[256];
    const float top = b->ceil + 0.1f, *core = c->site.core;
    const int n = change_boxes(c, top, r, 256), first = b->o->npart;
    item(b, IT_WALLS);
    for (int k = 0; k < n; ++k) plate_boxes(b, f, r[k].low ? OFFICE_PLAIN_CLAD : OFFICE_PLAIN_CONCRETE, r[k].r.x0, r[k].r.z0, r[k].r.x1, r[k].r.z1, r[k].y0, r[k].y1, true, false);
    plate_boxes(b, f, OFFICE_PLAIN_CLAD, core[0], core[1], core[2], core[3], -0.1f, CHANGE_LOW, false, true);
    plate_boxes(b, f, OFFICE_PLAIN_CONCRETE, core[0], core[1], core[2], core[3], CHANGE_LOW, top, false, true);
    /* the cladding's joints begin at the core's corner, on every wall there is */
    const float px = core[0] / CLAD_PANEL, pz = core[1] / CLAD_PANEL;
    for (int i = first; i < b->o->npart; ++i) {
        OfficePart *p = &b->o->part[i];
        if (p->part != OFFICE_PLAIN_CLAD) continue;
        p->film = (uint8_t)(int)((px - floorf(px)) * 256.0f);
        p->mark = (uint8_t)(int)((pz - floorf(pz)) * 256.0f);
    }
}

/* [lo, hi] without what [a, b] takes of it: the stretches left, over those there were. */
typedef struct Gaps { float lo[32], hi[32]; int n; } Gaps;
static void take(Gaps *g, float a, float c) {
    const Gaps was = *g;
    g->n = 0;
    for (int k = 0; k < was.n; ++k) {
        if (c <= was.lo[k] || a >= was.hi[k]) { if (g->n < 32) { g->lo[g->n] = was.lo[k]; g->hi[g->n++] = was.hi[k]; } continue; }
        if (a > was.lo[k] && g->n < 32) { g->lo[g->n] = was.lo[k]; g->hi[g->n++] = a; }
        if (c < was.hi[k] && g->n < 32) { g->lo[g->n] = c; g->hi[g->n++] = was.hi[k]; }
    }
}

/* A rail of light along every wall that goes on up over the ledge: a steel channel off the wall on brackets, most of its light upwards. */
static void build_rails(B *b, const ChangeFloor *c, const OfficeFloor *f) {
    item(b, IT_RAILS);
    for (int i = 0; i < c->nfill; ++i) {
        if (c->fill[i].top > 0.0f) continue;
        const ChangeRect *r = &c->fill[i].r;
        for (int d = 0; d < 4; ++d) {
            const bool alongX = !(d & 1);
            const float sign = d < 2 ? 1.0f : -1.0f, w = d == 0 ? r->z1 : d == 1 ? r->x1 : d == 2 ? r->z0 : r->x0, end = d == 0 ? f->b : d == 1 ? f->a : 0.0f;
            if (fabsf(end - w) < 0.8f) continue;   /* it is at the glass */
            const float wall = w - sign * CHANGE_LEDGE, out = wall + sign * (RAIL_OUT + 0.05f);
            Gaps g = { { (alongX ? r->x0 : r->z0) + 0.12f }, { (alongX ? r->x1 : r->z1) - 0.12f }, 1 };
            for (int k = 0; k < c->nfill; ++k) {
                const ChangeRect *q = &c->fill[k].r;
                if (k == i || c->fill[k].top > 0.0f) continue;
                if (out > (alongX ? q->z0 : q->x0) - 0.1f && out < (alongX ? q->z1 : q->x1) + 0.1f) take(&g, (alongX ? q->x0 : q->z0) - 0.05f, (alongX ? q->x1 : q->z1) + 0.05f);
            }
            for (int k = 0; k < c->nsign; ++k) {   /* not across a sign */
                const ChangeSign *s = &c->sign[k];
                if (s->hangs || s->y - 0.5f * s->h > RAIL_Y + 0.15f || s->y < CHANGE_LOW || s->nx * CHANGE_DIR[d][0] + s->nz * CHANGE_DIR[d][1] < 0.5f || fabsf((alongX ? s->z : s->x) - wall) > 0.1f) continue;
                const float m = alongX ? s->x : s->z;
                take(&g, m - 0.5f * s->w - 0.15f, m + 0.5f * s->w + 0.15f);
            }
            if (f->cut > 0.0f) {   /* nor out of a corner's glass */
                const float deep = minf_(out, (alongX ? f->b : f->a) - out), len = alongX ? f->a : f->b, clear = f->cut + 0.35f - deep;
                take(&g, -1.0f, clear); take(&g, len - clear, len + 1.0f);
            }
            take(&g, -1.0f, 0.2f); take(&g, (alongX ? f->a : f->b) - 0.2f, 1e3f);
            for (int k = 0; k < g.n; ++k) {
                const float u0 = g.lo[k], u1 = g.hi[k], len = u1 - u0, v = wall + sign * RAIL_OUT, h = 0.04f;
                if (len < 0.6f) continue;
#define ON(M, U0, V0, Y0, U1, V1, Y1) (alongX ? M(U0, Y0, minf_(V0, V1), U1, Y1, maxf_(V0, V1)) : M(minf_(V0, V1), Y0, U0, maxf_(V0, V1), Y1, U1))
#define STEEL(...) box(b, OFFICE_PLAIN_MULLION, __VA_ARGS__)
#define LIT(...) glow(b, 1, __VA_ARGS__)
                ON(STEEL, u0, v - h, RAIL_Y, u1, v + h, RAIL_Y + 0.045f);
                ON(LIT, u0 + 0.02f, v - h + 0.012f, RAIL_Y + 0.045f, u1 - 0.02f, v + h - 0.012f, RAIL_Y + 0.049f);
                ON(LIT, u0 + 0.02f, v - 0.012f, RAIL_Y - 0.003f, u1 - 0.02f, v + 0.012f, RAIL_Y + 0.001f);
                const float m = 0.5f * (u0 + u1), n0 = CHANGE_DIR[d][0], n1 = CHANGE_DIR[d][1];
                light(b, OL_COVE_UP, 1, alongX ? m : v, RAIL_Y + 0.054f, alongX ? v : m, alongX ? 1.0f : 0.0f, alongX ? 0.0f : 1.0f, n0, n1, len, LM_RAIL_M * len);
                light(b, OL_PANEL, 1, alongX ? m : v, RAIL_Y - 0.008f, alongX ? v : m, alongX ? 1.0f : 0.0f, alongX ? 0.0f : 1.0f, n0, n1, len, LM_RAIL_DOWN * len);
                const int arms = (int)maxf_(2.0f, roundf(len / 1.6f) + 1.0f);
                for (int q = 0; q < arms; ++q) {
                    const float u = u0 + 0.12f + (len - 0.24f) * (float)q / (float)(arms - 1);
                    ON(STEEL, u - 0.01f, wall - sign * 0.01f, RAIL_Y + 0.008f, u + 0.01f, v - sign * h, RAIL_Y + 0.034f);
                }
#undef LIT
#undef STEEL
#undef ON
            }
        }
    }
}

/* Lamps hung in rings under the slab, as the glass runs, each from its ring's trunking. */
static void build_lamps(B *b, const ChangeFloor *c, const OfficeFloor *f) {
    const float a = f->a, d = f->b;
    int ring = 0;
    for (float in = LAMP_IN; in < 0.5f * minf_(a, d) - 0.6f; in += LAMP_RING, ++ring)
        for (int side = 0; side < 4; ++side) {
            const bool alongX = !(side & 1);
            const float v = side == 0 ? in : side == 1 ? a - in : side == 2 ? d - in : in, u0 = in + (alongX ? 0.0f : 1.4f), len = (alongX ? a : d) - in - u0 - (alongX ? 0.0f : 1.4f);
            item(b, IT_LAMPS + ring * 4 + side);
            if (len < LAMP_LONG + 0.2f) continue;
            const int n = (int)maxf_(1.0f, floorf(len / LAMP_PITCH + 0.35f));
            float from = 0.0f, to = -1.0f;
            for (int k = 0; k <= n; ++k) {
                const float u = u0 + len * ((float)k + 0.5f) / (float)n, x = alongX ? u : v, z = alongX ? v : u, hl = 0.5f * LAMP_LONG, hw = 0.06f;
                bool on_ = k < n;
                const ChangeRect r = { x - (alongX ? hl : hw) - 0.35f, z - (alongX ? hw : hl) - 0.35f, x + (alongX ? hl : hw) + 0.35f, z + (alongX ? hw : hl) + 0.35f };
                for (int q = 0; q < c->nfill && on_; ++q) on_ = c->fill[q].top > 0.0f || !over(&r, &c->fill[q].r);
                for (int q = 0; q < c->npiece && on_; ++q) on_ = c->piece[q].kind != CP_COLUMN || !over(&r, &c->piece[q].r);
                for (int q = 0; q < c->nsign && on_; ++q) {   /* clear of the rods the signs hang by */
                    const ChangeSign *s = &c->sign[q];
                    const float hx = 0.5f * s->w * fabsf(s->nz) + 0.05f, hz = 0.5f * s->w * fabsf(s->nx) + 0.05f;
                    const ChangeRect p = { s->x - hx, s->z - hz, s->x + hx, s->z + hz }, lamp = { r.x0 + 0.3f, r.z0 + 0.3f, r.x1 - 0.3f, r.z1 - 0.3f };
                    on_ = !s->hangs || !over(&lamp, &p);
                }
                if (on_ && f->cut > 0.0f) on_ = minf_(r.x0, a - r.x1) + minf_(r.z0, d - r.z1) > f->cut;
                if (on_) {
                    plain(b);
                    put(b, PMK_O_PENDANT, 0, 1, OK_RIGID, OU_STATIC, x, LAMP_Y, z, alongX ? 0.0f : PI_F * 0.5f, LAMP_LONG / 1.6f, 1, 1);
                    light(b, OL_PENDANT, 0, x, LAMP_Y - 0.004f, z, alongX ? 1.0f : 0.0f, alongX ? 0.0f : 1.0f, alongX ? 0.0f : 1.0f, alongX ? 1.0f : 0.0f, LAMP_LONG * 0.975f, LM_PENDANT * LAMP_LONG / 1.6f);
                    for (int w = -1; w <= 1; w += 2) {
                        const float q = (float)w * (hl - 0.15f), wx = x + (alongX ? q : 0.0f), wz = z + (alongX ? 0.0f : q);
                        box(b, OFFICE_PLAIN_WIRE, wx - 0.004f, LAMP_Y + 0.05f, wz - 0.004f, wx + 0.004f, b->ceil - 0.06f, wz + 0.004f);
                    }
                    if (to < from) from = u - hl;
                    to = u + hl;
                }
                if (!on_ && to > from) {   /* the trunking over those that hang in a row */
                    if (alongX) box(b, OFFICE_PLAIN_TRUNK, from, b->ceil - 0.06f, v - 0.05f, to, b->ceil + 0.01f, v + 0.05f);
                    else box(b, OFFICE_PLAIN_TRUNK, v - 0.05f, b->ceil - 0.06f, from, v + 0.05f, b->ceil + 0.01f, to);
                    from = 0.0f; to = -1.0f;
                }
            }
        }
    plain(b);
}

/* -------------------------------------------------- the lifts, the doors --- */

static void build_lifts(B *b, const ChangeFloor *c) {
    OfficeBuild *o = b->o;
    const float *core = c->site.core;
    o->nlift = 0;
    for (int k = 0; k < c->site.nhall; ++k) {
        const ChangeHall *h = &c->site.hall[k];
        for (int i = 0; i < h->lifts && o->nlift < OFFICE_MAX_LIFTS; ++i) {
            OfficeLift *l = &o->lift[o->nlift];
            *l = (OfficeLift){ h->x[i], h->z[i], -h->nx, -h->nz, -h->nz, h->nx, -1, true };
            item(b, IT_LIFTS + o->nlift);
            plain(b);
            office_lift_case(b, l, o->nlift++);
        }
        /* a hall that is let into the core: its mouth cased in steel, a panel of light in its ceiling */
        const float x = 0.5f * (h->x[0] + h->x[h->lifts - 1]), z = 0.5f * (h->z[0] + h->z[h->lifts - 1]);
        const float deep = h->nx > 0.5f ? core[2] - x : h->nx < -0.5f ? x - core[0] : h->nz > 0.5f ? core[3] - z : z - core[1];
        for (int q = 0; q < c->ncut; ++q) {
            const ChangeRect *r = &c->cut[q].r;
            if (c->cut[q].kind != CV_ALCOVE || x + h->nx * 0.1f < r->x0 || x + h->nx * 0.1f > r->x1 || z + h->nz * 0.1f < r->z0 || z + h->nz * 0.1f > r->z1) continue;
            const float half = 0.5f * (h->nx != 0.0f ? r->z1 - r->z0 : r->x1 - r->x0) - 0.003f, t = 0.09f, out = deep + 0.022f, top = CHANGE_ALCOVE - 0.003f;
            at(b, x, z, way_of(h->nx, h->nz));
            for (int s = -1; s <= 1; s += 2) box(b, OFFICE_PLAIN_STEEL, s < 0 ? -half - t : half, 0.0f, deep - 0.004f, s < 0 ? -half : half + t, top, out);
            box(b, OFFICE_PLAIN_STEEL, -half - t, top, deep - 0.004f, half + t, top + t, out);
            if (deep < 0.5f) continue;
            put(b, PMK_O_TROFFER, 1, 1, OK_RIGID, OU_STATIC, 0.0f, top - 0.008f, 0.5f * deep, 0.0f, 1.0f, 1.0f, minf_(0.5f, (deep - 0.2f) / 1.2f));
            light(b, OL_PANEL, 1, 0.0f, top - 0.012f, 0.5f * deep, 1, 0, 0, 1, 1.2f, 1600.0f);
        }
    }
    plain(b);
}

/* A piece of a door's leaf: from a to c of its middle, towards its free edge (along the frame's x if free_ is 1). */
static void leaf(B *b, float free_, int finish, float a, float c, float y0, float y1, float z0, float z1) {
    box(b, finish, minf_(free_ * a, free_ * c), y0, minf_(z0, z1), maxf_(free_ * a, free_ * c), y1, maxf_(z0, z1))->use = OU_USE;
}
/* A door that opens: its leaf at the wall's outer face, hung on the side its hinges are, its furniture on both faces; the casing it shuts into. */
static void hung_door(B *b, const ChangeDoor *d, float thick, float head) {
    OfficeBuild *o = b->o;
    const float jamb = 0.02f, w = 0.5f * d->w - jamb, s = -d->hinge, t = 0.045f, h = head - jamb - 0.004f, arch = 0.055f;   /* s: the side of its middle it hangs on, along the frame's x */
    const int k = o->ndoor, frame = OFFICE_PLAIN_MULLION, steel = OFFICE_PLAIN_STEEL;
    for (int q = -1; q <= 1; q += 2) {
        const float e = 0.5f * d->w * (float)q, i = e - 0.003f * (float)q;   /* its cheeks a little proud of the wall's */
        box(b, frame, minf_(e, e - (float)q * jamb), 0.0f, -thick - 0.012f, maxf_(e, e - (float)q * jamb), head, -t - 0.003f);
        box(b, frame, minf_(i, e + (float)q * arch), 0.0f, -0.004f, maxf_(i, e + (float)q * arch), head + arch, 0.012f);
        box(b, frame, minf_(i, e + (float)q * arch), 0.0f, -thick - 0.012f, maxf_(i, e + (float)q * arch), head + arch, -thick + 0.004f);
    }
    const float e = 0.5f * d->w;
    box(b, frame, -e + jamb, head - jamb, -thick - 0.012f, e - jamb, head, -t - 0.003f);
    box(b, frame, -e + 0.003f, head - 0.003f, -0.004f, e - 0.003f, head + arch, 0.012f);
    box(b, frame, -e + 0.003f, head - 0.003f, -thick - 0.012f, e, head + arch, -thick + 0.004f);
    if (k >= OFFICE_MAX_DOORS) return;
    const int first = o->npart;
    leaf(b, -s, OFFICE_PLAIN_DOOR, -w + 0.003f, w - 0.003f, 0.008f, h, -t, 0.0f);
    for (int face = 0; face < 2; ++face) {   /* both its faces' furniture: a lever on its rose, a plate where feet push it */
        const float z = face ? -t : 0.0f, out = face ? -1.0f : 1.0f;
        leaf(b, -s, steel, w - 0.105f, w - 0.055f, 0.98f, 1.10f, z, z + out * 0.008f);
        leaf(b, -s, steel, w - 0.09f, w - 0.07f, 1.03f, 1.05f, z + out * 0.008f, z + out * 0.036f);
        leaf(b, -s, steel, w - 0.20f, w - 0.07f, 1.03f, 1.05f, z + out * 0.036f, z + out * 0.056f);
        leaf(b, -s, steel, -w + 0.02f, w - 0.02f, 0.02f, 0.24f, z, z + out * 0.002f);
    }
    for (int i = first; i < o->npart; ++i) o->part[i].leaf = (uint8_t)(OFFICE_HUNG | k);
    OfficeHinge *H = &o->door[o->ndoor++];
    H->x = b->px + b->ax * s * w; H->z = b->pz + b->az * s * w;
    H->ax = -s * b->ax; H->az = -s * b->az;
    H->len = 2.0f * w - 0.003f;
    H->turn = 1.62f * gate_sign(H->ax, H->az, b->bx, b->bz);
}

/* The lavatory: tiled, a light in its ceiling, and empty until there are fittings for it. The frame is its door's, the wall's outer face at z = 0. */
static void build_wc(B *b, const ChangeFloor *c, const ChangeDoor *d) {
    const ChangeCut *room = NULL;
    float head = 2.12f;
    for (int k = 0; k < c->ncut; ++k) { if (c->cut[k].kind == CV_ROOM) room = &c->cut[k]; else if (c->cut[k].kind == CV_DOOR) head = c->cut[k].top; }
    if (!room) return;
    const float ax = room->r.x0 - d->x, az = room->r.z0 - d->z, cx = room->r.x1 - d->x, cz = room->r.z1 - d->z;
    const float p = ax * b->ax + az * b->az, q = cx * b->ax + cz * b->az, m = ax * b->bx + az * b->bz, n = cx * b->bx + cz * b->bz;
    const float x0 = minf_(p, q), x1 = maxf_(p, q), z0 = minf_(m, n), z1 = maxf_(m, n), top = room->top, t = 0.009f, e = 0.5f * d->w + 0.055f, y = head + 0.055f;
    const int tile = OFFICE_PLAIN_GLAZED;
    box(b, tile, x0, 0.0f, z0, x1, 0.005f, z1);
    box(b, tile, x0, 0.005f, z0, x1, top - 0.01f, z0 + t);
    box(b, tile, x0, 0.005f, z0 + t, x0 + t, top - 0.01f, z1 - t);
    box(b, tile, x1 - t, 0.005f, z0 + t, x1, top - 0.01f, z1 - t);
    if (-e > x0 + 0.01f) box(b, tile, x0, 0.005f, z1 - t, -e, top - 0.01f, z1);
    if (e < x1 - 0.01f) box(b, tile, e, 0.005f, z1 - t, x1, top - 0.01f, z1);
    box(b, tile, maxf_(-e, x0), y, z1 - t, minf_(e, x1), top - 0.01f, z1);
    box(b, OFFICE_PLAIN_CEILING, x0, top - 0.01f, z0, x1, top + 0.01f, z1);
    const float lx = 0.5f * (x0 + x1), lz = 0.5f * (z0 + z1);
    put(b, PMK_O_TROFFER, 2, 1, OK_RIGID, OU_STATIC, lx, top - 0.016f, lz, 0.0f, 0.5f, 1.0f, 0.5f);
    light(b, OL_PANEL, 2, lx, top - 0.02f, lz, 1, 0, 0, 1, 0.6f, 1500.0f);
}

/* ------------------------------------------------------------- the signs --- */

static void build_signs(B *b, const ChangeFloor *c) {
    float under = 0.0f;   /* the plate that hangs over the next */
    for (int k = 0; k < c->nsign; ++k) {
        const ChangeSign *s = &c->sign[k];
        const float hw = 0.5f * s->w, hh = 0.5f * s->h, z = s->hangs ? 0.007f : 0.04f;
        item(b, IT_SIGNS + k);
        at(b, s->x, s->z, way_of(s->nx, s->nz));
        OfficePart *p = put(b, PMK_O_SIGN, 0, 1, OK_PRINT, OU_STATIC, 0.0f, s->y, z, 0.0f, s->w, s->h, 0.012f);
        p->mark = (uint8_t)((s->text == CS_LOBBY ? SIGN_LOBBY : s->text == CS_WC ? SIGN_WC : s->text == CS_STAIRS ? SIGN_STAIRS : s->text == CS_COFFEE ? SIGN_COFFEE : SIGN_FLOORS) |
                            (s->hangs ? SIGN_HANGS : 0) | (s->arrow == CA_LEFT ? SIGN_LEFT : s->arrow == CA_RIGHT ? SIGN_RIGHT : SIGN_NO_ARROW) << SIGN_ARROW);
        if (s->text == CS_FLOORS) { p->part = (uint8_t)floor_number(s->lo); p->film = (uint8_t)floor_number(s->hi - 1); }
        if (s->hangs && s->text == CS_FLOORS) {   /* the same on its back, where the arrow points the other way */
            const OfficePart front = *p;
            p = put(b, PMK_O_SIGN, 0, 1, OK_PRINT, OU_STATIC, 0.0f, s->y, -z, PI_F, s->w, s->h, 0.012f);
            p->part = front.part;
            p->film = front.film;
            p->mark = (uint8_t)(SIGN_FLOORS | SIGN_HANGS | (s->arrow == CA_LEFT ? SIGN_RIGHT : s->arrow == CA_RIGHT ? SIGN_LEFT : SIGN_NO_ARROW) << SIGN_ARROW);
        }
        if (s->hangs) {
            const float up = under > 0.0f ? under : b->ceil + 0.01f;
            for (int q = -1; q <= 1; q += 2) box(b, OFFICE_PLAIN_MULLION, (float)q * (hw - 0.12f) - 0.006f, s->y + hh, -0.006f, (float)q * (hw - 0.12f) + 0.006f, up, 0.006f);
            under = s->y - hh;
            continue;
        }
        /* lit from behind: a box of light that shows at its edges, and falls on the wall round it */
        glow(b, 0, -hw + 0.03f, s->y - hh + 0.03f, 0.004f, hw - 0.03f, s->y + hh - 0.03f, 0.026f);
        if (s->y > CHANGE_LOW) light(b, OL_COVE, 0, 0.0f, s->y, 0.030f, 1, 0, 0, 1, s->w, 150.0f * s->w);
    }
    plain(b);
}

/* ------------------------------------------------------------ the pieces --- */

/* A counter that people stand at: its body on a dark plinth set back, a light under its front's edge and at its foot, a stone top. x0 to x1, its front
 * at z1 and its body dw deep; h: how high. */
static void counter(B *b, int body, float x0, float x1, float z0, float z1, float h) {
    const float dx = 0.05f, lip = 0.03f, len = x1 - x0;
    box(b, OFFICE_PLAIN_DARK, x0 + dx, 0.0f, z0 + 0.02f, x1 - dx, 0.10f, z1 - 0.10f);
    box(b, body, x0 + lip, 0.10f, z0, x1 - lip, h - 0.04f, z1 - lip);
    box(b, OFFICE_PLAIN_MARBLE, x0, h - 0.04f, z0 - 0.01f, x1, h, z1);
    glow(b, 1, x0 + 0.08f, 0.088f, z1 - 0.075f, x1 - 0.08f, 0.0995f, z1 - 0.055f);
    light(b, OL_STRIP, 1, 0.5f * (x0 + x1), 0.085f, z1 - 0.065f, 1, 0, 0, 1, len - 0.16f, 260.0f * len);
    solid(b, x0, z0, x1, z1);
}

/* Something of the kit's that stands on a top. */
static OfficePart *stand_on(B *b, int module, int laid, float x, float y, float z, float yaw) { return put(b, module, 0, 0, laid, OU_USE, x, y, z, yaw, 1, 1, 1); }

static void build_reception(B *b, const ChangePiece *p, float w, float d) {
    const float x1 = 0.5f * w, z1 = 0.5f * d, zd = z1 - 0.36f, wt = 0.735f, back = zd - 0.52f;
    const OfficeBounds *g = b->g;
    /* the stone front, breast high, and a worktop behind it; an end wall at each side of that */
    counter(b, OFFICE_PLAIN_MARBLE, -x1, x1, zd, z1, 1.10f);
    for (int s = -1; s <= 1; s += 2) {
        const float e = (float)s * (x1 - 0.03f), i = (float)s * (x1 - 0.09f);
        box(b, OFFICE_PLAIN_WOOD, minf_(e, i), 0.0f, back, maxf_(e, i), 0.90f, zd - 0.0005f);
    }
    box(b, OFFICE_PLAIN_WOOD, -x1 + 0.09f, wt - 0.03f, back, x1 - 0.09f, wt, zd - 0.0005f);
    solid(b, -x1, back, x1, zd);
    /* its keeper's things, facing them */
    const float cx = (look(p->seed, 1u) - 0.5f) * (w - 1.9f), cz = zd - 0.03f - 0.5f * (g->mx[OP_COMPUTER][2] - g->mn[OP_COMPUTER][2]);
    stand_on(b, PMK_O_COMPUTER, OK_PRINT, cx, wt, cz, PI_F);
    const OfficePart *q = put(b, PMK_O_SCREEN, (int)(look(p->seed, 2u) * 3.99f), 1, OK_PRINT, OU_USE, cx, wt, cz, PI_F, 1, 1, 1);
    const float *s = g->screen, sx = q->xf[3] + q->xf[0] * s[0] + q->xf[2] * s[2], sz = q->xf[11] + q->xf[8] * s[0] + q->xf[10] * s[2];
    light(b, OL_SCREEN, 3, cx, wt + s[1], cz, -1, 0, 0, -1, 0.0f, 30.0f);
    OfficeLight *l = &b->o->light[b->o->nlight - 1];
    l->p[0] = sx + l->out[0] * 0.03f; l->p[2] = sz + l->out[1] * 0.03f;
    const float side = cx > 0.0f ? -1.0f : 1.0f;
    stand_on(b, PMK_O_PHONE, OK_PRINT, cx + side * 0.48f, wt, zd - 0.24f, PI_F + 0.2f);
    if (look(p->seed, 3u) < 0.7f) stand_on(b, PMK_O_INTRAY, OK_PRINT, cx + side * 0.86f, wt, zd - 0.24f, PI_F);
    chair(b, cx + 0.05f, back - 0.36f, (look(p->seed, 4u) - 0.5f) * 0.7f, variant_of(p->seed, 5u));
    /* a lamp on the front, to be seen from the lifts */
    const float lx = side * (x1 - 0.32f);
    stand_on(b, PMK_O_LAMP, OK_RIGID, lx, 1.10f, z1 - 0.19f, 0.0f);
    q = put(b, PMK_O_DIFFUSER, 0, 1, OK_RIGID, OU_USE, lx, 1.10f, z1 - 0.19f, 0.0f, 1, 1, 1);
    const float *e = g->glow, ex = q->xf[3] + q->xf[0] * e[0] + q->xf[2] * e[2], ez = q->xf[11] + q->xf[8] * e[0] + q->xf[10] * e[2];
    light(b, OL_LAMP, 0, lx, 1.10f + e[1] - 0.012f, z1 - 0.19f, 1, 0, 0, 1, 0.0f, LM_LAMP);
    l = &b->o->light[b->o->nlight - 1];
    l->p[0] = ex; l->p[2] = ez;
}

static void build_coffee(B *b, const ChangePiece *p, float w, float d) {
    const float x1 = 0.5f * w, z1 = 0.5f * d, z0 = -z1, bd = 0.62f, bh = 0.92f;
    counter(b, OFFICE_PLAIN_WOOD, -x1, x1, z1 - 0.62f, z1, 1.08f);
    /* behind it, the machine's counter */
    box(b, OFFICE_PLAIN_DARK, -x1 + 0.04f, 0.0f, z0 + 0.03f, x1 - 0.04f, 0.10f, z0 + bd - 0.06f);
    box(b, OFFICE_PLAIN_WOOD, -x1 + 0.01f, 0.10f, z0, x1 - 0.01f, bh - 0.03f, z0 + bd - 0.02f);
    box(b, OFFICE_PLAIN_STEEL, -x1, bh - 0.03f, z0, x1, bh, z0 + bd);
    solid(b, -x1, z0, x1, z0 + bd);
    const float side = look(p->seed, 1u) < 0.5f ? -1.0f : 1.0f, mx = side * w * 0.2f;
    stand_on(b, PMK_O_ESPRESSO, OK_RIGID, mx, bh, z0 + 0.33f, 0.0f);
    for (int k = 0; k < 6; ++k) stand_on(b, PMK_O_CUPS, OK_RIGID, mx + side * (0.38f + 0.095f * (float)(k % 3)), bh, z0 + 0.20f + 0.11f * (float)(k / 3), (float)k);
    for (int k = 0; k < 8; ++k)   /* cups on the warmer */
        put(b, PMK_O_MUG, 0, 0, OK_RIGID, OU_USE, mx - 0.19f + 0.125f * (float)(k % 4), bh + 0.4105f, z0 + 0.20f + 0.10f * (float)(k / 4), 0.0f, 0.038f, 0.07f, 0.038f);
    for (int k = 0; k < 3; ++k) stand_on(b, PMK_O_CUPS, OK_RIGID, -mx + 0.1f * (float)k, 1.08f, z1 - 0.40f, (float)k * 2.0f);
    const float ty = 1.08f;
    put(b, PMK_O_CARD, OFFICE_PRINT_PAPER + (int)(look(p->seed, 3u) * 3.99f), 0, OK_PRINT, OU_USE, -mx - side * 0.35f, ty + 0.0012f, z1 - 0.32f, 0.12f, 0.21f, 0.0012f, 0.297f);
    if (p->backed != 1) return;
    /* where there is a wall behind: stone up it, two shelves with a light under each */
    box(b, OFFICE_PLAIN_MARBLE, -x1, bh, z0 - 0.036f, x1, 2.42f, z0 + 0.006f);
    for (int s = 0; s < 2; ++s) {
        const float y = 1.50f + 0.42f * (float)s;
        box(b, OFFICE_PLAIN_WOOD, -x1 + 0.12f, y, z0 + 0.0065f, x1 - 0.12f, y + 0.03f, z0 + 0.24f);
        glow(b, 1, -x1 + 0.18f, y - 0.008f, z0 + 0.03f, x1 - 0.18f, y - 0.0005f, z0 + 0.05f);
        light(b, OL_STRIP, 1, 0.0f, y - 0.012f, z0 + 0.04f, 1, 0, 0, 1, w - 0.36f, 280.0f * (w - 0.36f));
        const int n = (int)((w - 0.5f) / 0.14f);
        for (int k = 0; k < n; ++k) {
            const float r = look(p->seed, 20u + (uint32_t)(s * 40 + k)), x = -x1 + 0.25f + 0.14f * (float)k;
            if (r < 0.3f) continue;
            if (r < 0.75f) put(b, PMK_O_MUG, 0, 0, OK_RIGID, OU_USE, x, y + 0.03f, z0 + 0.13f, 0.0f, 0.042f, 0.09f, 0.042f);
            else stand_on(b, PMK_O_CUPS, OK_RIGID, x, y + 0.03f, z0 + 0.13f, r * 20.0f);
        }
    }
}

static void build_piece(B *b, const ChangePiece *p) {
    const OfficeBounds *g = b->g;
    const bool turned_ = p->dir & 1;
    const float x = 0.5f * (p->r.x0 + p->r.x1), z = 0.5f * (p->r.z0 + p->r.z1), w = turned_ ? p->r.z1 - p->r.z0 : p->r.x1 - p->r.x0, d = turned_ ? p->r.x1 - p->r.x0 : p->r.z1 - p->r.z0;
    FloorItem it;
    memset(&it, 0, sizeof(it));
    memset(it.bit, 255, sizeof(it.bit));
    it.seed = p->seed;
    at(b, x, z, p->dir);
    switch (p->kind) {
    case CP_DESK:   build_reception(b, p, w, d); break;
    case CP_COFFEE: build_coffee(b, p, w, d); break;
    case CP_LOUNGE:   /* its sofa's back a hand's breadth inside the plan's */
        it.oz = -0.5f * d + 0.04f - g->sofa[0][2] + 0.6f;
        it.variant = 1;
        build_lounge(b, &it);
        break;
    case CP_SOFA: {
        const float half = g->mx[OP_SIDE_TABLE][0], len = g->sofa[1][0] - g->sofa[0][0], s = look(p->seed, 1u) < 0.5f ? -1.0f : 1.0f, gap = minf_(w - len - 2.0f * half, 0.12f);
        const float sx = -s * (half + 0.5f * maxf_(gap, 0.0f)), sz = -0.5f * d + 0.03f - g->sofa[0][2], tx = sx + s * (0.5f * len + maxf_(gap, 0.0f) + half);
        sofa(b, sx, sz, 0.0f);
        side_table(b, tx, sz, 0.0f);
        table_lamp(b, &it, tx, sz);
        break;
    }
    case CP_BENCH:   /* a plank on two steel legs, a cushion along it */
        for (int s = -1; s <= 1; s += 2) {
            const float e = (float)s * (0.5f * w - 0.35f);
            box(b, OFFICE_PLAIN_MULLION, e - 0.03f, 0.0f, -0.5f * d + 0.06f, e + 0.03f, 0.36f, 0.5f * d - 0.06f);
        }
        box(b, OFFICE_PLAIN_WOOD, -0.5f * w + 0.02f, 0.36f, -0.5f * d + 0.02f, 0.5f * w - 0.02f, 0.40f, 0.5f * d - 0.02f)->use = OU_USE;
        for (int k = 0; k < 3; ++k) {
            const float c0 = -0.5f * w + 0.04f + (w - 0.08f) * (float)k / 3.0f, c1 = c0 + (w - 0.08f) / 3.0f;
            box(b, OFFICE_PLAIN_INK, c0 + 0.004f, 0.40f, -0.5f * d + 0.035f, c1 - 0.004f, 0.47f, 0.5f * d - 0.035f)->use = OU_USE;
        }
        solid(b, -0.5f * w, -0.5f * d, 0.5f * w, 0.5f * d);
        break;
    case CP_TABLE: {
        const float turn = look(p->seed, 1u) * 2.0f * PI_F;
        put(b, PMK_O_CAFE_TABLE, 0, 0, OK_RIGID, OU_USE, 0.0f, 0.0f, 0.0f, turn * 0.25f, 1, 1, 1);
        solid_part(b, -0.3f, -0.3f, 0.3f, 0.3f);
        for (int k = 0; k < 3; ++k) {
            const float a = turn + 2.0f * PI_F * ((float)k + 0.25f * (look(p->seed, 2u + (uint32_t)k) - 0.5f)) / 3.0f, r = 0.60f + 0.08f * look(p->seed, 6u + (uint32_t)k);
            put(b, PMK_O_STOOL, 0, 0, OK_RIGID, OU_USE, r * cosf(a), 0.0f, r * sinf(a), a, 1, 1, 1);
            solid_part(b, -0.15f, -0.15f, 0.15f, 0.15f);
            if (look(p->seed, 12u + (uint32_t)k) < 0.4f) stand_on(b, PMK_O_MUG, OK_RIGID, 0.17f * cosf(a), 0.74f, 0.17f * sinf(a), 0.0f);
            OfficePart *c = &b->o->part[b->o->npart - 1];
            if (c->module == PMK_O_MUG) { c->xf[0] *= 0.04f; c->xf[2] *= 0.04f; c->xf[8] *= 0.04f; c->xf[10] *= 0.04f; c->xf[5] = 0.09f; }
        }
        break;
    }
    case CP_COLUMN: {
        const float hx = 0.5f * w, hz = 0.5f * d, o = 0.006f, h = 0.14f;
        box(b, OFFICE_PLAIN_CONCRETE, -hx, -0.1f, -hz, hx, b->ceil + 0.1f, hz);
        box(b, OFFICE_PLAIN_STEEL, -hx - o, 0.0f, -hz - o, hx + o, h, -hz);   /* cased against trolleys */
        box(b, OFFICE_PLAIN_STEEL, -hx - o, 0.0f, hz, hx + o, h, hz + o);
        box(b, OFFICE_PLAIN_STEEL, -hx - o, 0.0f, -hz, -hx, h, hz);
        box(b, OFFICE_PLAIN_STEEL, hx, 0.0f, -hz, hx + o, h, hz);
        solid(b, -hx, -hz, hx, hz);
        break;
    }
    default: break;
    }
    plain(b);
}

/* ------------------------------------------------------------- all of it --- */

void change_build(const ChangeFloor *c, const OtPlate *plate, float floorH, bool leftHanded, const OfficeShell *shell, const OfficeBounds *g, OfficeFloor *f, OfficeBuild *o) {
    lay_floor(c, plate, f);
    o->npart = o->nlight = o->nsolid = o->ndoor = o->nlift = 0;
    B b;
    memset(&b, 0, sizeof(b));
    b.o = o; b.g = g;
    b.hand = leftHanded ? -1.0f : 1.0f;
    b.key = CHANGE_KEY; b.k = 1.0f;
    plain(&b);
    b.ceil = o->ceil = o->top = floorH * ((float)(CHANGE_STOREYS - 1) + 3.3f / 3.9f);
    o->sill = shell ? shell->sill * floorH : 0.0f;
    o->head = shell ? minf_(floorH + shell->head * floorH, o->ceil) : o->ceil;
    o->storey = shell ? floorH : 0.0f;
    o->lowHead = shell ? shell->head * floorH : 0.0f;

    plate_slab(&b, f, OFFICE_PLAIN_STONE, WHOLE.x0, WHOLE.z0, WHOLE.x1, WHOLE.z1, -0.3f, 0.0f);
    plate_slab(&b, f, OFFICE_PLAIN_SLAB, WHOLE.x0, WHOLE.z0, WHOLE.x1, WHOLE.z1, o->ceil, o->ceil + 0.3f);
    if (shell) {   /* first, for the order its glass is drawn in */
        const Storey low = { -0.03f, o->sill, o->lowHead, floorH, floorH, 0, true }, high = { floorH, floorH + o->sill, o->head, o->ceil, o->ceil + 0.02f, 1, true };
        office_facade_in(&b, f, shell, floorH, &low);
        office_facade_in(&b, f, shell, floorH, &high);
    }
    build_walls(&b, c, f);
    for (int k = 0; k < f->nblock; ++k) solid(&b, f->block[k].x0, f->block[k].z0, f->block[k].x1, f->block[k].z1);
    build_rails(&b, c, f);
    build_lifts(&b, c);
    for (int k = 0; k < c->ndoor; ++k) {
        const ChangeDoor *d = &c->door[k];
        item(&b, IT_DOORS + k);
        at(&b, d->x, d->z, way_of(d->nx, d->nz));
        if (d->opens) {
            hung_door(&b, d, 0.12f, 2.12f);
            item(&b, IT_ROOMS + k);
            build_wc(&b, c, d);
        } else {
            FloorItem it;
            memset(&it, 0, sizeof(it));
            it.a = d->w;
            build_door(&b, &it);
        }
        plain(&b);
    }
    for (int k = 0; k < c->npiece; ++k) { item(&b, IT_PIECES + k); build_piece(&b, &c->piece[k]); }
    build_signs(&b, c);
    build_lamps(&b, c, f);
}
