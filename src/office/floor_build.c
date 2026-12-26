#include "floor_build.h"
#include "floor_plate.h"
#include "hash.h"
#include "lift_shape.h"
#include "pmodel.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* A floor's parts, lights and solids from its tiles' plans: see floor_build.h. The numbers for how things stand are
 * floor_scene.c's, item by item (interior_bake --parts holds them together). */

#ifndef PI_F
#define PI_F 3.14159265f
#endif

static float minf_(float a, float b) { return a < b ? a : b; }
static float maxf_(float a, float b) { return a > b ? a : b; }
static float yaw_of(int dir) { return (float)dir * PI_F * 0.5f; }

/* A float in 0..1 from a seed and a tag, and a variant for one of a run (floor_scene.c look, variant_of). */
static float look(uint32_t seed, uint32_t tag) {
    uint32_t s = (seed ^ (tag * 0x9E3779B1u)) | 1u;
    for (int i = 0; i < 3; ++i) { s ^= s << 13; s ^= s >> 17; s ^= s << 5; }
    return (float)(s >> 8) * (1.0f / 16777216.0f);
}
static int variant_of(uint32_t seed, uint32_t tag) {
    return look(seed, tag) < 0.7f ? (int)(look(seed & 0xFFFFFF00u, tag + 1u) * 2.99f) : (int)(look(seed, tag + 2u) * 2.99f);
}

/* A tile being built: how its module lies on the floor, and at what height its ceiling is. */
typedef struct B {
    OfficeBuild        *o;
    const OfficeBounds *g;
    const FloorPlan    *P;
    float px, pz, ax, az, bx, bz;    /* module to plate (OfficeTile) */
    float shift;                     /* of the item being built, along the module (office_item_on) */
    float ceil, k;                   /* the slab's underside; its height over the module's */
    bool  tiles;                     /* a suspended ceiling hides what is over it */
    float hand;                      /* -1 where the plate's frame is left-handed in the world */
    float cut;                       /* how far a corner tile's corner is cut off along each face (0: it isn't one, or square) */
    int   state;
    const OfficeTile *tile;          /* (build_casings) */
    uint32_t key; int item, sub;     /* the next part's id */
} B;

static void *grow(void *p, int n, int *cap, size_t size) {
    if (n < *cap) return p;
    *cap = *cap ? *cap * 2 : 1024;
    p = realloc(p, size * (size_t)*cap);
    if (!p) { fprintf(stderr, "out of memory building an office floor\n"); abort(); }
    return p;
}

#define OFFICE_SHELL_IN 0.12f   /* how far in from the glass the facade's bars stand */
#define FIXINGS 4095   /* the item the overhead fixings' ids are under */
static uint32_t part_id(B *b) { return b->key << 21 | (uint32_t)(b->item & 4095) << 9 | (uint32_t)(b->sub++ & 511); }

/* Module `module` at (x, y, z) of the tile's module, turned by yaw and stretched by (sx, sy, sz), as inst_add (kit.c) places a
 * bake's. */
static OfficePart *put(B *b, int module, int part, int lit, int laid, int use, float x, float y, float z, float yaw, float sx, float sy, float sz) {
    OfficeBuild *o = b->o;
    o->part = grow(o->part, o->npart, &o->cpart, sizeof(OfficePart));
    OfficePart *p = &o->part[o->npart++];
    memset(p, 0, sizeof(*p));
    x += b->shift;
    float ax = b->ax, az = b->az, bx = b->bx, bz = b->bz;
    if (laid != OK_FIT) {   /* turned and mirrored as the tile is, not stretched */
        const float la = sqrtf(ax * ax + az * az), lb = sqrtf(bx * bx + bz * bz);
        ax /= la; az /= la; bx /= lb; bz /= lb;
    }
    const float c = cosf(yaw), n = sinf(yaw);
    if (laid == OK_PRINT && (ax * bz - bx * az) * b->hand < 0.0f) sx = -sx;   /* its left where its right would have been */
    const float xf[12] = { (ax * c - bx * n) * sx, 0, (ax * n + bx * c) * sz, b->px + b->ax * x + b->bx * z,
                           0, sy, 0, y,
                           (az * c - bz * n) * sx, 0, (az * n + bz * c) * sz, b->pz + b->az * x + b->bz * z };
    memcpy(p->xf, xf, sizeof(xf));
    p->module = (uint16_t)module;
    p->part = (uint8_t)part;
    p->lit = (uint8_t)(lit != 0);
    p->laid = (uint8_t)laid;
    p->use = (uint8_t)use;
    p->id = part_id(b);
    return p;
}

static OfficePart *box(B *b, int finish, float x0, float y0, float z0, float x1, float y1, float z1) {
    return put(b, PMK_O_BOX, finish, 0, OK_FIT, OU_STATIC, (x0 + x1) * 0.5f, (y0 + y1) * 0.5f, (z0 + z1) * 0.5f, 0.0f, x1 - x0, y1 - y0, z1 - z0);
}
/* a lit strip's own surface: a box that casts nothing */
static OfficePart *glow(B *b, int kelvin, float x0, float y0, float z0, float x1, float y1, float z1) {
    return put(b, PMK_O_GLOW, kelvin, 1, OK_FIT, OU_STATIC, (x0 + x1) * 0.5f, (y0 + y1) * 0.5f, (z0 + z1) * 0.5f, 0.0f, x1 - x0, y1 - y0, z1 - z0);
}
/* glass from (x0, z0) to (x1, z1), a line along x or z; band: a frosted strip across it at waist height */
static void pane(B *b, int band, float x0, float y0, float z0, float x1, float y1, float z1) {
    const bool alongX = fabsf(x1 - x0) > fabsf(z1 - z0);
    put(b, PMK_O_PANE, band, 0, OK_FIT, OU_STATIC, (x0 + x1) * 0.5f, (y0 + y1) * 0.5f, (z0 + z1) * 0.5f, alongX ? 0.0f : PI_F * 0.5f,
        alongX ? x1 - x0 : z1 - z0, y1 - y0, 1.0f);
}

/* A direction of the tile's module on the floor, without its stretch. */
static void turned(const B *b, float x, float z, float out[2]) {
    const float vx = b->ax * x + b->bx * z, vz = b->az * x + b->bz * z, l = sqrtf(vx * vx + vz * vz);
    out[0] = l > 0.0f ? vx / l : 1.0f; out[1] = l > 0.0f ? vz / l : 0.0f;
}

/* A light of the part last put, at (x, y, z) of the module; (ux, uz) the way it runs, (nx, nz) the way it faces. */
static void light(B *b, int kind, int kelvin, float x, float y, float z, float ux, float uz, float nx, float nz, float len, float lumens) {
    OfficeBuild *o = b->o;
    o->light = grow(o->light, o->nlight, &o->clight, sizeof(OfficeLight));
    OfficeLight *l = &o->light[o->nlight++];
    memset(l, 0, sizeof(*l));
    l->kind = kind; l->kelvin = kelvin;
    x += b->shift;
    l->p[0] = b->px + b->ax * x + b->bx * z; l->p[1] = y; l->p[2] = b->pz + b->az * x + b->bz * z;
    turned(b, ux, uz, l->along);
    turned(b, nx, nz, l->out);
    if (kind == OL_COVE || kind == OL_COVE_UP) {   /* these are stretched with the tile */
        const float vx = b->ax * ux + b->bx * uz, vz = b->az * ux + b->bz * uz, s = sqrtf(vx * vx + vz * vz);
        len *= s; lumens *= s;
    }
    l->len = len; l->lumens = lumens;
    l->id = o->npart ? o->part[o->npart - 1].id : 0u;
}

static OfficeSolid *solid_add(B *b) {
    OfficeBuild *o = b->o;
    o->solid = grow(o->solid, o->nsolid, &o->csolid, sizeof(OfficeSolid));
    OfficeSolid *s = &o->solid[o->nsolid++];
    memset(s, 0, sizeof(*s));
    s->c = 1.0f;
    s->id = o->npart ? o->part[o->npart - 1].id : 0u;
    return s;
}
/* a rectangle of the module */
static void solid(B *b, float x0, float z0, float x1, float z1) {
    OfficeSolid *s = solid_add(b);
    x0 += b->shift; x1 += b->shift;
    const float ax = b->px + b->ax * x0 + b->bx * z0, az = b->pz + b->az * x0 + b->bz * z0, bx = b->px + b->ax * x1 + b->bx * z1, bz = b->pz + b->az * x1 + b->bz * z1;
    s->x = 0.5f * (ax + bx); s->z = 0.5f * (az + bz);
    s->hx = 0.5f * fabsf(bx - ax); s->hz = 0.5f * fabsf(bz - az);
}
/* what the part last put stands on, x0..x1 by z0..z1 of its own frame */
static void solid_part(B *b, float x0, float z0, float x1, float z1) {
    const OfficePart *p = &b->o->part[b->o->npart - 1];
    OfficeSolid *s = solid_add(b);
    const float ux = p->xf[0], uz = p->xf[8], vx = p->xf[2], vz = p->xf[10], lu = sqrtf(ux * ux + uz * uz), lv = sqrtf(vx * vx + vz * vz);
    const float cx = 0.5f * (x0 + x1), cz = 0.5f * (z0 + z1);
    s->x = p->xf[3] + ux * cx + vx * cz; s->z = p->xf[11] + uz * cx + vz * cz;
    s->hx = 0.5f * (x1 - x0) * lu; s->hz = 0.5f * (z1 - z0) * lv;
    s->c = ux / lu; s->s = uz / lu;
}

static bool on(const B *b, const FloorItem *it, int bit) { return (it->bit[bit] >> b->state) & 1u; }

/* ---------------------------------------------------------------- the items --- */

static void chair(B *b, float x, float z, float yaw, int variant) {
    put(b, PMK_O_CHAIR, variant, 0, OK_RIGID, OU_USE, x, 0.0f, z, yaw, 1, 1, 1);
    solid_part(b, -0.24f, -0.24f, 0.24f, 0.24f);   /* its seat: the arms and the castors give */
}

static void build_desk(B *b, const FloorItem *it) {
    const OfficeBounds *g = b->g;
    const float yaw = yaw_of(it->dir), w = it->a, ox = it->ox, oz = it->oz, c = cosf(yaw), n = sinf(yaw);
    const uint32_t sd = it->seed;
#define WX(LX, LZ) (ox + c * (LX) + n * (LZ))
#define WZ(LX, LZ) (oz - n * (LX) + c * (LZ))
    const float back = 0.05f, depth = 0.75f, top = g->mx[OP_DESK][1];
    const float dw = g->mx[OP_DESK][0] - g->mn[OP_DESK][0], dd = g->mx[OP_DESK][2] - g->mn[OP_DESK][2];
    put(b, PMK_O_DESK, variant_of(sd, 70u), 0, OK_FIT, OU_STATIC, WX(0.0f, back + depth * 0.5f), 0.0f, WZ(0.0f, back + depth * 0.5f), yaw, w / dw, 1.0f, depth / dd);
    solid_part(b, g->mn[OP_DESK][0], g->mn[OP_DESK][2], g->mx[OP_DESK][0], g->mx[OP_DESK][2]);
    if (on(b, it, 3)) {   /* in the kneehole, under the top */
        put(b, PMK_O_GLOW, 1, 1, OK_FIT, OU_STATIC, WX(0.0f, 0.3f), top - 0.056f, WZ(0.0f, 0.3f), yaw, 0.6f, 0.004f, 0.015f);
        light(b, OL_STRIP, 1, WX(0.0f, 0.3f), top - 0.058f, WZ(0.0f, 0.3f), c, -n, n, c, 0.6f, LM_STRIP);
    }

    /* the computer, in the middle or a hand's breadth off it, facing its user */
    const float cz = back + 0.02f + (g->mx[OP_COMPUTER][2] - g->mn[OP_COMPUTER][2]) * 0.5f, cx = (look(sd, 88u) - 0.5f) * 0.12f;
    if (it->variant) put(b, PMK_O_COMPUTER, 0, 0, OK_PRINT, OU_USE, WX(cx, cz), top, WZ(cx, cz), yaw, 1, 1, 1);
    if (it->variant && on(b, it, 0)) {
        const OfficePart *p = put(b, PMK_O_SCREEN, (int)(look(sd, 80u) * 3.99f), 1, OK_PRINT, OU_USE, WX(cx, cz), top, WZ(cx, cz), yaw, 1, 1, 1);
        const float *s = g->screen, at[3] = { p->xf[3] + p->xf[0] * s[0] + p->xf[2] * s[2], top + s[1], p->xf[11] + p->xf[8] * s[0] + p->xf[10] * s[2] };
        light(b, OL_SCREEN, 3, WX(cx, cz), top + s[1], WZ(cx, cz), c, -n, n, c, 0.0f, 30.0f);
        OfficeLight *l = &b->o->light[b->o->nlight - 1];
        l->p[0] = at[0] + l->out[0] * 0.03f; l->p[2] = at[2] + l->out[1] * 0.03f;   /* clear of its glass */
    }

    /* a banker's lamp at the back corner, its shade towards the user */
    const float free_ = it->b != 0.0f ? -it->b : (look(sd, 1u) < 0.5f ? 1.0f : -1.0f);   /* the side without it */
    if (it->b != 0.0f) {
        const float lx = it->b * (w * 0.5f - 0.16f), lz = back + 0.17f;
        const int lit = on(b, it, 2);
        put(b, PMK_O_LAMP, 0, 0, OK_RIGID, OU_USE, WX(lx, lz), top, WZ(lx, lz), yaw, 1, 1, 1);
        const OfficePart *p = put(b, PMK_O_DIFFUSER, 0, lit, OK_RIGID, OU_USE, WX(lx, lz), top, WZ(lx, lz), yaw, 1, 1, 1);
        if (lit) {
            const float *s = g->glow, at[2] = { p->xf[3] + p->xf[0] * s[0] + p->xf[2] * s[2], p->xf[11] + p->xf[8] * s[0] + p->xf[10] * s[2] };
            light(b, OL_LAMP, 0, WX(lx, lz), top + s[1] - 0.012f, WZ(lx, lz), c, -n, n, c, 0.0f, LM_LAMP);
            OfficeLight *l = &b->o->light[b->o->nlight - 1];
            l->p[0] = at[0]; l->p[2] = at[1];
        }
    }

    /* what people leave out */
    float y = top + 0.0015f;
    const int sheets = it->variant == 0 ? (look(sd, 5u) < 0.3f ? 1 : 0) : (look(sd, 5u) < 0.7f ? 1 + (int)(look(sd, 6u) * 2.99f) : 0);
    const float px = -free_ * w * (0.1f + 0.22f * look(sd, 7u));
    for (int i = 0; i < sheets; ++i) {   /* A4, on its side across the desk's front */
        const float spin = PI_F * 0.5f + (look(sd, 90u + (uint32_t)i) - 0.5f) * 0.4f;
        const float sx = px + (look(sd, 95u + (uint32_t)i) - 0.5f) * 0.05f, sz = back + 0.62f + (look(sd, 99u + (uint32_t)i) - 0.5f) * 0.04f;
        put(b, PMK_O_CARD, OFFICE_PRINT_PAPER + (int)(look(sd, 103u + (uint32_t)i) * 3.99f), 0, OK_PRINT, OU_USE, WX(sx, sz), y, WZ(sx, sz), yaw + spin, 0.297f, 0.0012f, 0.21f);
        y += 0.0014f;
    }
    if (sheets && look(sd, 8u) < 0.5f) put(b, PMK_O_PEN, 0, 0, OK_RIGID, OU_USE, WX(px, back + 0.62f), y, WZ(px, back + 0.62f), yaw + look(sd, 9u) * 6.28f, 1, 1, 1);
    if (look(sd, 50u) < 0.5f) {
        const float x = free_ * (w * 0.5f - 0.13f), z = back + 0.58f;
        put(b, PMK_O_PHONE, 0, 0, OK_PRINT, OU_USE, WX(x, z), top, WZ(x, z), yaw + (look(sd, 51u) - 0.5f) * 0.6f, 1, 1, 1);
    }
    if (it->variant < 2 && w >= 1.5f && look(sd, 52u) < 0.45f) {
        const float x = free_ * (w * 0.5f - 0.2f), z = back + 0.16f;
        put(b, PMK_O_INTRAY, 0, 0, OK_PRINT, OU_USE, WX(x, z), top, WZ(x, z), yaw + (look(sd, 53u) - 0.5f) * 0.2f, 1, 1, 1);
    } else if (it->variant == 1 && look(sd, 3u) < 0.45f) {   /* or a stack of books */
        const float bx = free_ * (w * 0.5f - 0.16f);
        const int books = 2 + (int)(look(sd, 4u) * 3.0f);
        for (int i = 0; i < books; ++i) {
            const float by = top + 0.017f + 0.036f * (float)i, bz = back + 0.2f;
            put(b, PMK_O_BOOK_FLAT, OFFICE_PRINT_BOOK + (int)(look(sd, 10u + (uint32_t)i) * 6.99f), 0, OK_PRINT, OU_USE, WX(bx, bz), by, WZ(bx, bz),
                yaw + (look(sd, 30u + (uint32_t)i) - 0.5f) * 0.5f, 0.20f + 0.04f * look(sd, 20u + (uint32_t)i), 0.034f, 0.27f);
        }
    }
    if (it->variant > 0 && look(sd, 54u) < 0.6f) {
        const float mx = free_ * w * 0.3f, mz = back + 0.48f;
        put(b, PMK_O_MUG, 0, 0, OK_RIGID, OU_USE, WX(mx, mz), top, WZ(mx, mz), 0.0f, 0.04f, 0.095f, 0.04f);
    }

    /* the chair, somewhere near its desk, facing it */
    const float jx = (look(sd, 55u) - 0.5f) * 0.3f, sp = (look(sd, 40u) - 0.5f) * 0.7f, lz = 1.22f;
    chair(b, WX(jx, lz), WZ(jx, lz), yaw + PI_F + sp, variant_of(sd, 60u));
#undef WX
#undef WZ
}

/* A run of partitions on their feet between the desks, charts pinned on their pale upper panels. */
static void build_panel(B *b, const FloorItem *it) {
    const float *mn = b->g->mn[OP_PARTITION], *mx = b->g->mx[OP_PARTITION];
    const bool alongZ = it->dir == 1;
    const float len = alongZ ? it->z1 - it->z0 : it->x1 - it->x0, yaw = alongZ ? PI_F * 0.5f : 0.0f;
    const int n = (int)maxf_(roundf(len / 1.7f), 1.0f);
    const float seg = len / (float)n, pw = mx[0] - mn[0], ph = mx[1] - mn[1], pd = mx[2] - mn[2];
    const float sz = 0.09f / pd, face = 0.0177f * 0.84f * sz + 0.0015f;   /* the panel's half thickness, as packed, stretched: and a card's */
    const float c = cosf(yaw), m = sinf(yaw);
    for (int i = 0; i < n; ++i) {
        const float along = ((float)i + 0.5f) * seg;
        const float x = alongZ ? (it->x0 + it->x1) * 0.5f : it->x0 + along, z = alongZ ? it->z0 + along : (it->z0 + it->z1) * 0.5f;
        put(b, PMK_O_PARTITION, 0, 0, OK_FIT, OU_STATIC, x, 0.0f, z, yaw, seg / pw, FLOOR_PANEL_H / ph, sz);
        const uint32_t sd = (uint32_t)(i * 2654435761u) ^ (uint32_t)(x * 97.0f) ^ ((uint32_t)(z * 89.0f) << 12);
        for (int side = 0; side < 2; ++side) {
            const uint32_t t = (uint32_t)side * 16u;
            if (look(sd, 1u + t) > 0.55f) continue;
            const float lx = (look(sd, 2u + t) - 0.5f) * (seg - 0.6f), lz = side ? -face : face;
            put(b, PMK_O_CARD, OFFICE_PRINT_CHART + (int)(look(sd, 3u + t) * 5.99f), 0, OK_PRINT, OU_USE, x + c * lx + m * lz, 1.08f + (look(sd, 4u + t) - 0.5f) * 0.05f, z - m * lx + c * lz,
                yaw + (side ? PI_F : 0.0f), 0.42f, 0.297f, 0.002f);
        }
    }
    if (on(b, it, 0)) {
        glow(b, 1, it->x0, FLOOR_PANEL_H, it->z0, it->x1, FLOOR_PANEL_H + 0.004f, it->z1);
        const float wide = alongZ ? it->x1 - it->x0 : it->z1 - it->z0;   /* its face, against the nominal strip's 2 cm */
        light(b, OL_COVE_UP, 1, (it->x0 + it->x1) * 0.5f, FLOOR_PANEL_H + 0.005f, (it->z0 + it->z1) * 0.5f, alongZ ? 0.0f : 1.0f, alongZ ? 1.0f : 0.0f, alongZ ? 1.0f : 0.0f, alongZ ? 0.0f : 1.0f,
              len, LM_COVE_M * len * wide / 0.02f);
    }
    solid(b, minf_(it->x0, (it->x0 + it->x1) * 0.5f - 0.04f), minf_(it->z0, (it->z0 + it->z1) * 0.5f - 0.04f), maxf_(it->x1, (it->x0 + it->x1) * 0.5f + 0.04f), maxf_(it->z1, (it->z0 + it->z1) * 0.5f + 0.04f));
}

static void build_pendant(B *b, const FloorItem *it, float y) {
    const int lit = on(b, it, 0);
    const float x = it->ox, z = it->oz;
    put(b, PMK_O_PENDANT, 0, lit, OK_RIGID, OU_STATIC, x, y, z, it->dir ? PI_F * 0.5f : 0.0f, 1, 1, 1);
    if (lit) light(b, OL_PENDANT, 0, x, y - 0.004f, z, it->dir ? 0.0f : 1.0f, it->dir ? 1.0f : 0.0f, it->dir ? 1.0f : 0.0f, it->dir ? 0.0f : 1.0f, 1.56f, LM_PENDANT);
    /* on two wires from its trunking, or from the tiles */
    const float wx = it->dir ? 0.0f : 0.7f, wz = it->dir ? 0.7f : 0.0f, up = b->tiles ? floor_line(b->ceil) : floor_trunk_y(b->ceil);
    for (int w = -1; w <= 1; w += 2)
        put(b, PMK_O_BOX, OFFICE_PLAIN_WIRE, 0, OK_RIGID, OU_STATIC, x + wx * (float)w, 0.5f * (y + 0.05f + up), z + wz * (float)w, 0.0f, 0.008f, up - y - 0.05f, 0.008f);
}

/* A ceiling light, its face at the ceiling line: set in the tiles, whole ones of them, or its gear in a box between it and its trunking. */
static void build_troffer(B *b, const FloorItem *it) {
    if (b->cut > 0.0f && it->ox + it->oz < b->cut + 1.0f) return;
    const int lit = on(b, it, 0);
    const FloorGrid *t = &b->P->grid;
    const float x = it->ox, z = it->oz, y = floor_line(b->ceil) - FLOOR_PANEL_PROUD, up = floor_trunk_y(b->ceil);
    put(b, PMK_O_TROFFER, 2, lit, b->tiles ? OK_FIT : OK_RIGID, OU_STATIC, x, y, z, 0.0f, (b->tiles ? 2.0f * t->sx : it->x1 - it->x0) / 1.2f, 1.0f, (b->tiles ? 2.0f * t->sz : it->z1 - it->z0) / 1.2f);
    if (lit) light(b, OL_PANEL, 2, x, y - 0.004f, z, 1, 0, 0, 1, 1.2f, LM_TROFFER);
    if (!b->tiles) put(b, PMK_O_BOX, OFFICE_PLAIN_TRUNK, 0, OK_RIGID, OU_STATIC, x, 0.5f * (y + 0.08f + up), z, 0.0f, it->dir ? 0.18f : 0.9f, up - y - 0.08f, it->dir ? 0.9f : 0.18f);
}

static void build_table_chairs(B *b, const FloorItem *it) {
    const float *mn = b->g->mn[OP_TABLE], *mx = b->g->mx[OP_TABLE];
    const FloorTable t = floor_room_table(it);
    put(b, PMK_O_TABLE, 0, 0, OK_FIT, OU_STATIC, (t.x0 + t.x1) * 0.5f, 0.0f, (t.z0 + t.z1) * 0.5f, 0.0f, (t.x1 - t.x0) / (mx[0] - mn[0]), 0.76f / (mx[1] - mn[1]), (t.z1 - t.z0) / (mx[2] - mn[2]));
    solid(b, t.x0, t.z0, t.x1, t.z1);
    uint32_t i = 0;
    for (float x = t.x0 + 0.5f; x < t.x1 - 0.2f; x += 1.0f, ++i) {   /* a chair's front is its +z: towards the table */
        chair(b, x, t.z0 - 0.48f, (look(it->seed, 100u + i) - 0.5f) * 0.5f, variant_of(it->seed, 300u));
        chair(b, x, t.z1 + 0.48f, PI_F + (look(it->seed, 200u + i) - 0.5f) * 0.5f, variant_of(it->seed, 300u));
    }
}

static void build_room(B *b, const FloorItem *it) {
    const float xa = it->x0, xb = it->x1, za = it->z0, zb = it->z1, c = b->ceil, top = floor_room_top(b->P) * b->k, door = it->a;
    const float zd = it->dir == 0 ? za : zb, zo = it->dir == 0 ? zb : za, head = 2.15f;
    const bool near_ = it->variant == 0, start = it->variant < 2;   /* else the building's glass is that wall */
    if (near_) { pane(b, 1, xa, 0.0f, zo, xb, top, zo); solid(b, xa, zo - 0.03f, xb, zo + 0.03f); }
    if (start) { pane(b, 0, xa, 0.0f, za, xa, top, zb); solid(b, xa - 0.03f, za, xa + 0.03f, zb); }
    pane(b, 0, xb, 0.0f, za, xb, top, zb);
    solid(b, xb - 0.03f, za, xb + 0.03f, zb);
    if (door - 0.5f > xa) { pane(b, 1, xa, 0.0f, zd, door - 0.5f, top, zd); solid(b, xa, zd - 0.03f, door - 0.5f, zd + 0.03f); }
    if (xb > door + 0.5f) { pane(b, 1, door + 0.5f, 0.0f, zd, xb, top, zd); solid(b, door + 0.5f, zd - 0.03f, xb, zd + 0.03f); }
    if (top > head) pane(b, 0, door - 0.5f, head, zd, door + 0.5f, top, zd);
    for (int side = near_ ? 0 : 1; side < 2; ++side) {
        const float z = side ? zb : za;
        box(b, OFFICE_PLAIN_CORE, xa - 0.05f, top, z - 0.05f, xb + 0.05f, c, z + 0.05f);
        for (float x = xa; x <= xb + 0.01f; x += (xb - xa) / 4.0f)
            if (side != (it->dir == 2) || fabsf(x - door) > 0.53f) box(b, OFFICE_PLAIN_MULLION, x - 0.025f, 0.0f, z - 0.03f, x + 0.025f, top, z + 0.03f);
    }
    if (start) box(b, OFFICE_PLAIN_CORE, xa - 0.05f, top, za, xa + 0.05f, c, zb);
    box(b, OFFICE_PLAIN_CORE, xb - 0.05f, top, za, xb + 0.05f, c, zb);
    box(b, OFFICE_PLAIN_MULLION, door - 0.53f, 0.0f, zd - 0.03f, door - 0.5f, head, zd + 0.03f);
    box(b, OFFICE_PLAIN_MULLION, door + 0.5f, 0.0f, zd - 0.03f, door + 0.53f, head, zd + 0.03f);
    box(b, OFFICE_PLAIN_MULLION, door - 0.53f, head, zd - 0.03f, door + 0.53f, head + 0.05f, zd + 0.03f);
    build_table_chairs(b, it);
    /* a blackboard at the room's far end from its door, facing the table, where there's room for it and its feet */
    const float *bn = b->g->mn[OP_BLACKBOARD], *bm = b->g->mx[OP_BLACKBOARD];
    if (zb - za >= bm[0] - bn[0] + 0.3f && look(it->seed, 400u) < 0.75f) {
        const bool atMax = fabsf(door - xa) < fabsf(door - xb);
        put(b, PMK_O_BLACKBOARD, 0, 0, OK_RIGID, OU_USE, atMax ? xb - 0.4f : xa + 0.4f, 0.0f, (za + zb) * 0.5f, atMax ? -PI_F * 0.5f : PI_F * 0.5f, 1, 1, 1);
        solid_part(b, bn[0], bn[2], bm[0], bm[2]);
    }
    const float zc = near_ ? za + 0.05f : zb - 0.07f, zc1 = near_ ? za + 0.07f : zb - 0.05f;
    if (on(b, it, 0)) {
        glow(b, 1, xa, top - 0.02f, zc, xb, top, zc1);
        light(b, OL_COVE, 1, (xa + xb) * 0.5f, top - 0.022f, near_ ? zc1 : zc, 1.0f, 0.0f, 0.0f, near_ ? 1.0f : -1.0f, xb - xa, LM_COVE_M * (xb - xa));
    }
}

/* A table lamp on a side table: its foot and stem, and the shade, which is what glows. */
static void table_lamp(B *b, const FloorItem *it, float x, float z) {
    const float yaw = look(it->seed, 60u) * 2.0f * PI_F;
    const int lit = on(b, it, 0);
    put(b, PMK_O_TABLE_LAMP, 0, 0, OK_RIGID, OU_USE, x, FLOOR_TABLE_H, z, yaw, 1, 1, 1);
    put(b, PMK_O_SHADE, 0, lit, OK_RIGID, OU_USE, x, FLOOR_TABLE_H, z, yaw, 1, 1, 1);
    if (lit) light(b, OL_ORB, 0, x, FLOOR_SHADE_Y, z, 1.0f, 0.0f, 0.0f, 1.0f, 0.0f, LM_ORB);
}

static void side_table(B *b, float x, float z, float yaw) {
    const float *mn = b->g->mn[OP_SIDE_TABLE], *mx = b->g->mx[OP_SIDE_TABLE];
    put(b, PMK_O_SIDE_TABLE, 0, 0, OK_RIGID, OU_STATIC, x, 0.0f, z, yaw, 1.0f, FLOOR_TABLE_H / (mx[1] - mn[1]), 1.0f);
    solid_part(b, mn[0], mn[2], mx[0], mx[2]);
}

static void sofa(B *b, float x, float z, float yaw) {
    put(b, PMK_O_SOFA, 0, 0, OK_RIGID, OU_USE, x, 0.0f, z, yaw, 1, 1, 1);
    solid_part(b, b->g->sofa[0][0], b->g->sofa[0][2], b->g->sofa[1][0], b->g->sofa[1][2]);
}

static void build_lounge(B *b, const FloorItem *it) {
    const float x = it->ox, z = it->oz, f = it->dir == 2 ? -1.0f : 1.0f, yaw = it->dir == 2 ? PI_F : 0.0f;
    put(b, PMK_O_RUG, 0, 0, OK_RIGID, OU_STATIC, x, 0.006f, z, look(it->seed, 1u) < 0.5f ? 0.0f : PI_F, 2.8f, 0.012f, 2.2f);
    sofa(b, x, z - f * 0.6f, yaw);
    const float a = minf_(z + f * 0.15f, z + f * 0.55f), e = maxf_(z + f * 0.15f, z + f * 0.55f);
    box(b, OFFICE_PLAIN_MARBLE, x - 0.45f, 0.0f, a, x + 0.45f, 0.38f, e);
    solid(b, x - 0.45f, a, x + 0.45f, e);
    side_table(b, x + 1.7f, z - f * 0.6f, yaw);
    side_table(b, x - 1.72f, z - f * 0.6f, yaw);
    table_lamp(b, it, x - 1.72f, z - f * 0.6f);
    if (it->variant)   /* two armchairs, facing the sofa and turned a little towards each other */
        for (int side = -1; side <= 1; side += 2) {
            const float *mn = b->g->mn[OP_ARMCHAIR], *mx = b->g->mx[OP_ARMCHAIR];
            put(b, PMK_O_ARMCHAIR, 0, 0, OK_RIGID, OU_USE, x + (float)side * 0.9f, 0.0f, z + f * 1.05f, it->dir == 2 ? -(float)side * 0.25f : PI_F + (float)side * 0.25f, 1, 1, 1);
            solid_part(b, mn[0], mn[2], mx[0], mx[2]);
        }
}

static void build_sofa(B *b, const FloorItem *it) {
    const float yaw = it->dir == 2 ? PI_F : 0.0f;
    sofa(b, it->ox, it->oz, yaw);
    if (it->b == 0.0f) return;
    side_table(b, it->ox + it->b * 1.7f, it->oz, yaw);
    table_lamp(b, it, it->ox + it->b * 1.7f, it->oz);
}

/* A box on a wall facing dir (0 +z, 2 -z) at (x, z): d0..d1 out from it. */
static OfficePart *slab(B *b, const FloorItem *it, int finish, float x0, float y0, float x1, float y1, float d0, float d1) {
    const float n = it->dir == 0 ? 1.0f : -1.0f, x = it->ox, z = it->oz;
    return box(b, finish, x + x0, y0, minf_(z + n * d0, z + n * d1), x + x1, y1, maxf_(z + n * d0, z + n * d1));
}

static void build_art(B *b, const FloorItem *it) {
    const float w = it->a, h = it->b, cy = 1.55f;
    slab(b, it, OFFICE_PLAIN_MULLION, -w * 0.5f, cy - h * 0.5f, w * 0.5f, cy + h * 0.5f, 0.0f, 0.03f);
    slab(b, it, OFFICE_PLAIN_CANVAS, -w * 0.5f + 0.04f, cy - h * 0.5f + 0.04f, w * 0.5f - 0.04f, cy + h * 0.5f - 0.04f, 0.03f, 0.033f);
    const int shapes = 3 + (int)(look(it->seed, 1u) * 3.0f);
    for (int i = 0; i < shapes; ++i) {
        const uint32_t t = (uint32_t)i * 8u;
        const float p = look(it->seed, 10u + t), q = look(it->seed, 11u + t), r = look(it->seed, 12u + t), d = look(it->seed, 13u + t);
        const float iw = w - 0.08f, ih = h - 0.08f;
        const float x0 = -iw * 0.5f + p * iw * 0.7f, x1 = minf_(x0 + iw * (0.1f + 0.5f * r), iw * 0.5f);
        const float y0 = cy - ih * 0.5f + q * ih * 0.7f, y1 = minf_(y0 + ih * (0.1f + 0.5f * d), cy + ih * 0.5f);
        slab(b, it, OFFICE_PLAIN_INK + (int)(look(it->seed, 14u + t) * 4.99f), x0, y0, x1, y1, 0.033f + 0.0015f * (float)i, 0.0345f + 0.0015f * (float)i);
    }
}

static void build_filing(B *b, const FloorItem *it) {
    const float *mn = b->g->mn[OP_CABINET], *mx = b->g->mx[OP_CABINET];
    const float h = it->variant ? 1.9f : 1.05f, zc = (it->z0 + it->z1) * 0.5f;
    const int n = (int)floorf((it->x1 - it->x0) / 0.8f + 0.01f);
    const float sx = 0.79f / (mx[0] - mn[0]), sy = h / (mx[1] - mn[1]), pd = mx[2] - mn[2];
    const bool two = it->b > 0.5f;
    const float depth = two ? (it->z1 - it->z0) * 0.5f - 0.005f : it->z1 - it->z0;
    for (int i = 0; i < n; ++i) {
        const float x = it->x0 + 0.8f * (float)i + 0.395f;
        if (two) {
            put(b, PMK_O_CABINET, 0, 0, OK_FIT, OU_USE, x, 0.0f, zc + depth * 0.5f + 0.005f, 0.0f, sx, sy, depth / pd);
            put(b, PMK_O_CABINET, 0, 0, OK_FIT, OU_USE, x, 0.0f, zc - depth * 0.5f - 0.005f, PI_F, sx, sy, depth / pd);
        } else {
            put(b, PMK_O_CABINET, 0, 0, OK_FIT, OU_USE, x, 0.0f, zc, it->dir == 2 ? PI_F : 0.0f, sx, sy, depth / pd);
        }
        if (!it->variant && look(it->seed, 20u + (uint32_t)i) < 0.5f) {   /* box files on the low ones */
            const int nb = 3 + (int)(look(it->seed, 40u + (uint32_t)i) * 5.0f);
            for (int k = 0; k < nb; ++k) {   /* spines towards the side the cabinets face */
                const float bh = 0.26f + 0.04f * look(it->seed, 60u + (uint32_t)k);
                put(b, PMK_O_BOOK_UP, OFFICE_PRINT_BOOK + (int)(look(it->seed, 80u + (uint32_t)(i * 8 + k)) * 6.99f), 0, OK_PRINT, OU_USE, x - 0.2775f + 0.075f * (float)k, h + bh * 0.5f, zc,
                    it->dir == 2 ? PI_F : 0.0f, 0.065f, bh, 0.26f);
            }
        }
    }
    solid(b, it->x0, it->z0, it->x1, it->z1);
}

static void build_printer(B *b, const FloorItem *it) {
    const float *mn = b->g->mn[OP_CABINET], *mx = b->g->mx[OP_CABINET];
    const float x = (it->x0 + it->x1) * 0.5f, z = (it->z0 + it->z1) * 0.5f, standH = 0.72f;
    put(b, PMK_O_CABINET, 0, 0, OK_FIT, OU_USE, x, 0.0f, z, 0.0f, (it->x1 - it->x0) / (mx[0] - mn[0]), standH / (mx[1] - mn[1]), (it->z1 - it->z0) / (mx[2] - mn[2]));
    solid(b, it->x0, it->z0, it->x1, it->z1);
    put(b, PMK_O_PRINTER, 0, 0, OK_PRINT, OU_USE, x, standH, z, 0.0f, 1, 1, 1);
}

/* A lift's doors in the core's wall: two steel leaves in a deep frame, a lamp over them, a button beside. */
static void build_lift(B *b, const FloorItem *it) {
    if (b->o->nlift && b->o->lift[0].open) return;   /* EI5a: the floor's own work (open_lifts), cut into the core */
    const float w = it->a * 0.5f;
#define L(M, X0, Y0, X1, Y1, D0, D1) slab(b, it, (M), (X0), (Y0), (X1), (Y1), (D0), (D1))
    L(OFFICE_PLAIN_STEEL, -w, 0.0f, -0.004f, 2.15f, -0.01f, 0.012f)->use = OU_USE;
    L(OFFICE_PLAIN_STEEL, 0.004f, 0.0f, w, 2.15f, -0.01f, 0.012f)->use = OU_USE;
    L(OFFICE_PLAIN_MULLION, -0.004f, 0.0f, 0.004f, 2.15f, -0.01f, 0.006f);
    L(OFFICE_PLAIN_MULLION, -w - 0.14f, 0.0f, -w, 2.42f, -0.01f, 0.07f);
    L(OFFICE_PLAIN_MULLION, w, 0.0f, w + 0.14f, 2.42f, -0.01f, 0.07f);
    L(OFFICE_PLAIN_MULLION, -w, 2.15f, w, 2.42f, -0.01f, 0.07f);
    const float n = it->dir == 0 ? 1.0f : -1.0f, z0 = it->oz + n * 0.07f, z1 = it->oz + n * 0.074f;
    glow(b, 0, it->ox - 0.17f, 2.25f, minf_(z0, z1), it->ox + 0.17f, 2.32f, maxf_(z0, z1));
    L(OFFICE_PLAIN_STEEL, w + 0.26f, 1.0f, w + 0.36f, 1.22f, -0.01f, 0.012f)->use = OU_USE;
#undef L
}

static void build_door(B *b, const FloorItem *it) {
    const float w = it->a * 0.5f;
#define D(M, X0, Y0, X1, Y1, D0, D1) slab(b, it, (M), (X0), (Y0), (X1), (Y1), (D0), (D1))
    D(OFFICE_PLAIN_DOOR, -w, 0.0f, w, 2.15f, -0.01f, 0.03f)->use = OU_USE;
    D(OFFICE_PLAIN_MULLION, -w - 0.05f, 0.0f, -w, 2.2f, -0.01f, 0.05f);
    D(OFFICE_PLAIN_MULLION, w, 0.0f, w + 0.05f, 2.2f, -0.01f, 0.05f);
    D(OFFICE_PLAIN_MULLION, -w - 0.05f, 2.15f, w + 0.05f, 2.2f, -0.01f, 0.05f);
    /* what a bake is too coarse to want: a lever on its rose, a plate where feet push it, its closer */
    D(OFFICE_PLAIN_STEEL, w - 0.11f, 0.98f, w - 0.06f, 1.10f, 0.03f, 0.038f)->use = OU_USE;
    D(OFFICE_PLAIN_STEEL, w - 0.20f, 1.03f, w - 0.07f, 1.05f, 0.065f, 0.085f)->use = OU_USE;
    D(OFFICE_PLAIN_STEEL, w - 0.095f, 1.03f, w - 0.075f, 1.05f, 0.038f, 0.066f)->use = OU_USE;
    D(OFFICE_PLAIN_STEEL, -w + 0.02f, 0.02f, w - 0.02f, 0.24f, 0.03f, 0.032f);
    D(OFFICE_PLAIN_MULLION, -w + 0.05f, 2.04f, -w + 0.33f, 2.10f, 0.03f, 0.075f);
#undef D
}

/* The plant and its pot: a box of dressed stone, a hand's depth of soil under its rim (plant() in kit.c: a plain box). */
static void build_plant(B *b, const FloorItem *it) {
    const float x = it->ox, z = it->oz, r = 0.24f, t = 0.025f, h = 0.45f;
    static const float S[4][4] = { { -1, -1, 1, 0 }, { -1, 1, 1, 0 }, { -1, -1, 0, 1 }, { 1, -1, 0, 1 } };
    for (int i = 0; i < 4; ++i) {   /* four sides, two of them between the others */
        const float along = S[i][2], sx = S[i][0], sz = S[i][1];
        if (along > 0.5f) put(b, PMK_O_BOX, OFFICE_PLAIN_POT, 0, OK_RIGID, OU_STATIC, x, h * 0.5f, z + sz * (r - t * 0.5f), 0.0f, 2.0f * r, h, t);
        else put(b, PMK_O_BOX, OFFICE_PLAIN_POT, 0, OK_RIGID, OU_STATIC, x + sx * (r - t * 0.5f), h * 0.5f, z, 0.0f, t, h, 2.0f * (r - t));
    }
    put(b, PMK_O_BOX, OFFICE_PLAIN_SOIL, 0, OK_RIGID, OU_STATIC, x, h * 0.5f - 0.02f, z, 0.0f, 2.0f * (r - t), h - 0.04f, 2.0f * (r - t));
    const int species = it->variant >= 0 && it->variant < OFFICE_PLANTS ? it->variant : 0;
    const float s = it->a / FLOOR_PLANT_H;   /* the module's plant is this tall */
    put(b, PMK_O_PLANT + species, 0, 0, OK_RIGID, OU_STATIC, x, 0.42f, z, (float)(it->seed & 0xFFFFu) * 0.37f, s, s, s);
    solid(b, x - r, z - r, x + r, z + r);
}

/* ------------------------------------------------------------- the services --- */

/* A duct's, a tray's or a pipe's run, kept to the stretch [lo, hi] of the tile it is on. */
typedef struct Run { bool alongZ; float lo, hi; } Run;
static void run(B *b, const Run *r, int finish, float a0, float y0, float b0, float a1, float y1, float b1) {
    a0 = maxf_(a0, r->lo); a1 = minf_(a1, r->hi);
    if (a1 - a0 < 0.004f) return;
    if (r->alongZ) box(b, finish, b0, y0, a0, b1, y1, a1);
    else box(b, finish, a0, y0, b0, a1, y1, b1);
}

/* The modules that repeat (floor_scene.c build_services), over [x0, x1] of the module. */
static void build_services(B *b, float x0, float x1) {
    const FloorPlan *P = b->P;
    const float c = b->ceil, line = floor_line(c), zEnd = P->zMax, db = line + FLOOR_DUCT_Y, dt = floor_duct_top(c);
    const Run all = { false, x0, x1 };
    for (int i = 0; i < P->nduct; ++i)
        for (float dx = P->ductX[i] + P->W * ceilf((x0 - P->ductX[i]) / P->W); dx < x1; dx += P->W) {
            if (dx - 0.35f < x0 || dx + 0.35f > x1) continue;
            box(b, OFFICE_PLAIN_DUCT, dx - 0.35f, db, 0.4f, dx + 0.35f, dt, zEnd - 0.4f);
            int j = 0;
            for (float z = 1.15f; z < zEnd - 0.5f; z += 1.5f, ++j) {
                box(b, OFFICE_PLAIN_DUCT, dx - 0.365f, db - 0.015f, z - 0.02f, dx + 0.365f, dt + 0.015f, z + 0.02f);
                if (j & 1) continue;
                for (int side = -1; side <= 1; side += 2) box(b, OFFICE_PLAIN_WIRE, dx + 0.38f * (float)side - 0.005f, db - 0.01f, z + 0.105f, dx + 0.38f * (float)side + 0.005f, c, z + 0.115f);
            }
        }
    for (int i = 0; i < P->ntray; ++i) run(b, &all, OFFICE_PLAIN_TRAY, x0, line + FLOOR_TRAY_Y, P->trayZ[i] - 0.18f, x1, line + FLOOR_TRAY_Y + 0.06f, P->trayZ[i] + 0.18f);
    for (int i = 0; i < P->npipe; ++i) run(b, &all, OFFICE_PLAIN_PIPE, x0, line + FLOOR_PIPE_Y, P->pipeZ[i] - 0.02f, x1, line + FLOOR_PIPE_Y + 0.04f, P->pipeZ[i] + 0.02f);
}

/* A ring tile's (build_ring_services), as far as extX along x, and along z extZ (a corner's other arm). */
static void build_ring_services(B *b, float x0, float extX, float extZ) {
    const FloorPlan *P = b->P;
    const bool corner = P->p.corner != 0;
    const float c = b->ceil, line = floor_line(c), db = line + FLOOR_DUCT_Y, dt = floor_duct_top(c), tray = line + FLOOR_TRAY_Y, pipe = line + FLOOR_PIPE_Y;
    for (int arm = 0; arm < (corner ? 2 : 1); ++arm) {
        const Run r = { arm == 1, corner ? 0.0f : x0, arm ? extZ : extX };
        const float t = arm ? P->trunkX : P->trunk, tr = arm ? P->trayX : P->tray, end = !corner ? P->W + 0.5f : arm ? P->zMax : P->xMax;
        const float a0 = !corner ? -0.5f : arm ? P->trunk : P->trunkX;
        run(b, &r, OFFICE_PLAIN_DUCT, a0 - (corner ? 0.35f : 0.0f), db, t - 0.35f, end, dt, t + 0.35f);
        for (float a = corner ? a0 + 1.0f : P->p.bayW * 0.25f; a < (corner ? end : P->W); a += P->p.bayW * 0.5f) {   /* its joints, and the rods that hold it */
            if (a + 0.12f > r.hi) break;
            run(b, &r, OFFICE_PLAIN_DUCT, a - 0.02f, db - 0.015f, t - 0.365f, a + 0.02f, dt + 0.015f, t + 0.365f);
            for (int side = -1; side <= 1; side += 2) run(b, &r, OFFICE_PLAIN_WIRE, a + 0.105f, db - 0.01f, t + 0.38f * (float)side - 0.005f, a + 0.115f, c, t + 0.38f * (float)side + 0.005f);
        }
        run(b, &r, OFFICE_PLAIN_TRAY, corner ? (arm ? P->tray : P->trayX) - 0.12f : -0.5f, tray, tr - 0.12f, end, tray + 0.06f, tr + 0.12f);
        for (int i = 0; i < P->npipe; ++i) {
            const float q = P->pipeZ[i];
            run(b, &r, OFFICE_PLAIN_PIPE, corner ? maxf_(q - 0.02f, b->cut > 0.0f ? b->cut + 0.15f - q : 0.0f) : -0.5f, pipe, q - 0.02f, end, pipe + 0.04f, q + 0.02f);
        }
    }
    const float t = P->trunk;
    for (int i = 0; i < P->nduct; ++i) {
        const float dx = P->ductX[i];
        box(b, OFFICE_PLAIN_DUCT, dx - 0.25f, db + 0.02f, 0.5f, dx + 0.25f, dt, t - 0.3f);
        for (float z = 1.1f; z < t - 0.6f; z += 1.5f) box(b, OFFICE_PLAIN_DUCT, dx - 0.265f, db + 0.005f, z - 0.02f, dx + 0.265f, dt + 0.015f, z + 0.02f);
        box(b, OFFICE_PLAIN_DUCT, dx - 0.2f, line + 0.03f, 0.55f, dx + 0.2f, db + 0.02f, 0.8f);   /* a grille by the glass */
    }
}

/* The lights' trunking, as far as the tile goes: x0 to x1 of the module, z to z1. */
static void build_trunking(B *b, float x0, float x1, float z1) {
    static FloorFix fix[FLOOR_MAX_FIXES];
    const int n = floor_fixings(b->P, b->ceil, fix, FLOOR_MAX_FIXES);
    for (int i = 0; i < n; ++i) {
        const FloorFix *f = &fix[i];
        const float cx = 0.5f * (f->x0 + f->x1), cz = 0.5f * (f->z0 + f->z1);
        if (f->kind != FX_TRUNK) {   /* whole, or on the next tile */
            if (cx < x0 || cx >= x1 || cz >= z1) continue;
            box(b, f->kind == FX_ROD ? OFFICE_PLAIN_WIRE : OFFICE_PLAIN_TRUNK, f->x0, f->y0, f->z0, f->x1, f->y1, f->z1);
            continue;
        }
        const float a0 = maxf_(f->x0, x0), a1 = minf_(f->x1, x1), c1 = minf_(f->z1, z1);
        if (a1 - a0 > 0.004f && c1 - f->z0 > 0.004f) box(b, OFFICE_PLAIN_TRUNK, a0, f->y0, f->z0, a1, f->y1, c1);
    }
}

/* The metal grid a suspended ceiling's tiles lie in, over the same: the module's own (FloorPlan.grid), and a line where it meets the next
 * tile's. A corner's goes round the core, which stands past (P->W, d). The tiles are the floor's (office_build). */
static void build_grid(B *b, float x0, float x1, float z1) {
    const FloorPlan *P = b->P;
    const FloorGrid *t = &P->grid;
    const bool corner = P->p.corner != 0;
    const float y = floor_line(b->ceil), w = 0.012f, cut = b->cut > 0.0f ? b->cut + 0.06f : -1e3f, d = P->p.D - 0.5f;
    for (float x = t->px + t->sx * ceilf((x0 - t->px) / t->sx); x < x1; x += t->sx) {
        const float a = maxf_(0.0f, cut - x), e = corner && x > P->W ? minf_(z1, d) : z1;
        if (e - a > 0.05f) box(b, OFFICE_PLAIN_TEE, x - w, y - 0.003f, a, x + w, y, e);
    }
    for (float z = t->pz + t->sz * ceilf(-t->pz / t->sz); z < z1; z += t->sz) {
        const float a = maxf_(x0, cut - z), e = corner && z > d ? minf_(x1, P->W) : x1;
        if (e - a > 0.05f) box(b, OFFICE_PLAIN_TEE, a, y - 0.003f, z - w, e, y, z + w);
    }
    box(b, OFFICE_PLAIN_TEE, x1 - w, y - 0.0035f, 0.0f, x1, y, corner ? minf_(z1, d) : z1);
    if (corner) box(b, OFFICE_PLAIN_TEE, 0.0f, y - 0.0035f, z1 - w, minf_(x1, P->W), y, z1);
}

/* A plasterboard edge from a suspended ceiling up to the slab, behind the glass all round the plate. */
static void build_edges(B *b, const OfficeFloor *f) {
    const float y = floor_line(b->ceil), c = b->ceil, i0 = 0.13f, i1 = 0.16f, cut = f->cut > 0.0f ? f->cut + 0.05f : i0;
    box(b, OFFICE_PLAIN_EDGE, cut, y - 0.02f, i0, f->a - cut, c, i1);
    box(b, OFFICE_PLAIN_EDGE, cut, y - 0.02f, f->b - i1, f->a - cut, c, f->b - i0);
    box(b, OFFICE_PLAIN_EDGE, i0, y - 0.02f, cut, i1, c, f->b - cut);
    box(b, OFFICE_PLAIN_EDGE, f->a - i1, y - 0.02f, cut, f->a - i0, c, f->b - cut);
    for (int k = 0; k < 4 && f->cut > 0.0f; ++k) {
        const float m = 0.5f * f->cut + 0.145f * 0.70710678f, x = k & 1 ? f->a - m : m, z = k & 2 ? f->b - m : m;
        put(b, PMK_O_BOX, OFFICE_PLAIN_EDGE, 0, OK_RIGID, OU_STATIC, x, 0.5f * (y - 0.02f + c), z, k == 0 || k == 3 ? PI_F * 0.25f : -PI_F * 0.25f, f->cut * 1.41421356f - 0.12f, c - y + 0.02f, 0.03f);
    }
}

/* The cove along the head of the core's wall, along z = d from x0 to x1 of the module (a corner's other: along x = d from z0). */
static void core_cove(B *b, bool alongZ, float at, float a0, float a1) {
    if (a1 - a0 < 0.05f) return;
    const float y0 = floor_line(b->ceil) + FLOOR_COVE_Y, y1 = y0 + 0.02f, mid = 0.5f * (a0 + a1), len = a1 - a0;
    if (alongZ) glow(b, 1, at - 0.02f, y0, a0, at, y1, a1);
    else glow(b, 1, a0, y0, at - 0.02f, a1, y1, at);
    if (alongZ) light(b, OL_COVE, 1, at - 0.023f, y0 + 0.01f, mid, 0, 1, -1, 0, len, LM_COVE_M * len);
    else light(b, OL_COVE, 1, mid, y0 + 0.01f, at - 0.023f, 1, 0, 0, -1, len, LM_COVE_M * len);
}

/* --------------------------------------------------------------- the pieces --- */

static void build_item(B *b, const FloorItem *it) {
    const float pendantY = minf_(2.62f, b->P->ceil - 0.78f) * b->k;
    switch (it->kind) {
    case FI_COLUMN:
        box(b, OFFICE_PLAIN_CONCRETE, it->x0, -0.1f, it->z0, it->x1, b->ceil + 0.1f, it->z1);
        solid(b, it->x0, it->z0, it->x1, it->z1);
        break;
    case FI_DOOR:    build_door(b, it); break;
    case FI_DESK:    build_desk(b, it); break;
    case FI_PANEL:   build_panel(b, it); break;
    case FI_PENDANT: build_pendant(b, it, pendantY); break;
    case FI_TROFFER: build_troffer(b, it); break;
    case FI_ROOM:    build_room(b, it); break;
    case FI_LOUNGE:  build_lounge(b, it); break;
    case FI_WALL: {
        const float h = it->b * b->k;
        box(b, OFFICE_PLAIN_WOOD, it->x0, 0.0f, it->z0, it->x1, h, it->z1);
        solid(b, it->x0, it->z0, it->x1, it->z1);
        if (on(b, it, 0)) {
            glow(b, 1, it->x0, h, it->z0, it->x1, h + 0.004f, it->z1);
            light(b, OL_COVE_UP, 1, (it->x0 + it->x1) * 0.5f, h + 0.005f, (it->z0 + it->z1) * 0.5f, 1, 0, 0, 1, it->x1 - it->x0, LM_COVE_M * (it->x1 - it->x0) * (it->z1 - it->z0) / 0.02f);
        }
        break;
    }
    case FI_ART:     build_art(b, it); break;
    case FI_FILING:  build_filing(b, it); break;
    case FI_PRINTER: build_printer(b, it); break;
    case FI_LIFT:    build_lift(b, it); break;
    case FI_SOFA:    build_sofa(b, it); break;
    case FI_PLANT:   build_plant(b, it); break;
    default: break;
    }
}

bool office_bounds_read(OfficeBounds *b, const Model *(*get)(int pm)) {
    for (int i = 0; i < OP_COUNT; ++i) {
        const Model *m = get(PM_OFFICE + i * PM_OFFICE_LODS);
        if (!m) return false;
        memcpy(b->mn[i], m->mn, sizeof(m->mn));
        memcpy(b->mx[i], m->mx, sizeof(m->mx));
    }
    const Model *s = get(PM_O_SCREEN), *g = get(PM_O_DIFFUSER), *so = get(PM_SOFA);
    if (!s || !g || !so) return false;
    for (int i = 0; i < 3; ++i) {
        b->screen[i] = 0.5f * (s->mn[i] + s->mx[i]);
        b->glow[i] = 0.5f * (g->mn[i] + g->mx[i]);
        b->sofa[0][i] = so->mn[i]; b->sofa[1][i] = so->mx[i];
    }
    return true;
}

/* A rectangle of the plate less its cut corners, y0 to y1: up to three boxes and a prism at each corner it holds. */
static void plate_boxes(B *b, const OfficeFloor *f, int finish, float x0, float z0, float x1, float z1, float y0, float y1, bool boxes, bool corners) {
    const float in = 0.03f, cut = f->cut > 0.0f ? f->cut - 2.0f * in + in * 1.41421356f : 0.0f;   /* the glass stands clear of it */
    const float A = f->a - in, C = f->b - in;
    const float R[3][4] = { { in + cut, in, A - cut, C }, { in, in + cut, in + cut, C - cut }, { A - cut, in + cut, A, C - cut } };
    for (int i = 0; i < (!boxes ? 0 : cut > 0.0f ? 3 : 1); ++i) {
        const float a0 = maxf_(R[i][0], x0), a1 = minf_(R[i][2], x1), c0 = maxf_(R[i][1], z0), c1 = minf_(R[i][3], z1);
        if (a1 - a0 > 0.002f && c1 - c0 > 0.002f) box(b, finish, a0, y0, c0, a1, y1, c1);
    }
    for (int i = 0; i < 4 && corners && cut > 0.0f; ++i) {
        const bool hx = i & 1, hz = i & 2;   /* its right angle is inward, at (in + cut, in + cut) from the corner */
        const float cx = hx ? A - cut : in + cut, cz = hz ? C - cut : in + cut, sx = hx ? cut : -cut, sz = hz ? cut : -cut;
        if ((hx ? A : in) < x0 - 0.05f || (hx ? A : in) > x1 + 0.05f || (hz ? C : in) < z0 - 0.05f || (hz ? C : in) > z1 + 0.05f) continue;
        put(b, PMK_O_WEDGE, finish, 0, OK_FIT, OU_STATIC, cx, y0, cz, 0.0f, sx, y1 - y0, sz);
    }
}

static void plate_slab(B *b, const OfficeFloor *f, int finish, float x0, float z0, float x1, float z1, float y0, float y1) {
    plate_boxes(b, f, finish, x0, z0, x1, z1, y0, y1, true, true);
}

/* --------------------------------------------------------------- the lifts --- */

int office_lifts(const OfficeFloor *f, OfficeLift out[OFFICE_MAX_LIFTS]) {
    int np, n = 0;
    const OtPiece *pc = floor_tiles_pieces(&np);
    for (int t = 0; t < f->ntile; ++t) {
        const OfficeTile *T = &f->tile[t];
        const FloorPlan *P = floor_tiles_plan(pc[T->t.piece].module);
        for (int i = 0; i < P->nitem && n < OFFICE_MAX_LIFTS; ++i) {
            const FloorItem *it = &P->item[i];
            float s;
            if (it->kind != FI_LIFT || !office_item_on(T, it, &s)) continue;
            OfficeLift *l = &out[n++];
            const float in = it->dir == 0 ? -1.0f : 1.0f, lu = sqrtf(T->ax * T->ax + T->az * T->az), lv = sqrtf(T->bx * T->bx + T->bz * T->bz);
            office_to_plate(T, it->ox + s, it->oz, &l->x, &l->z);
            l->ux = roundf(T->ax / lu); l->uz = roundf(T->az / lu);   /* (the tiles lie square to the plate) */
            l->vx = roundf(in * T->bx / lv); l->vz = roundf(in * T->bz / lv);
            l->block = -1;
            l->open = false;
            for (int k = 0; k < f->nblock; ++k) {
                const OfficeBlock *b = &f->block[k];
                if (!b->core) continue;
                const float face = l->vx > 0.5f ? b->x0 - l->x : l->vx < -0.5f ? l->x - b->x1 : l->vz > 0.5f ? b->z0 - l->z : l->z - b->z1;
                const float deep = l->vx != 0.0f ? b->x1 - b->x0 : b->z1 - b->z0;
                const float side = l->vx != 0.0f ? minf_(l->z - b->z0, b->z1 - l->z) : minf_(l->x - b->x0, b->x1 - l->x);
                if (fabsf(face) > 0.02f || side < 0.0f) continue;
                l->block = k;
                l->open = deep > LIFT_SHAFT_DEEP + 0.05f && side > LIFT_SHAFT_HALF + 0.05f;
            }
        }
    }
    for (int i = 0; i < n; ++i)   /* all of them or none: they stand on one wall */
        if (!out[i].open || out[i].block != out[0].block || out[i].vx != out[0].vx || out[i].vz != out[0].vz) { for (int k = 0; k < n; ++k) out[k].open = false; break; }
    return n;
}

/* A box of lift l's: u0 to u1 along the wall, v0 to v1 into the shaft, y0 to y1. */
static OfficePart *lift_box(B *b, const OfficeLift *l, int finish, float u0, float u1, float v0, float v1, float y0, float y1) {
    const float ax = l->x + l->ux * u0 + l->vx * v0, az = l->z + l->uz * u0 + l->vz * v0, bx = l->x + l->ux * u1 + l->vx * v1, bz = l->z + l->uz * u1 + l->vz * v1;
    return box(b, finish, minf_(ax, bx), y0, minf_(az, bz), maxf_(ax, bx), y1, maxf_(az, bz));
}

/* The core with its lifts' shafts let into it: a wall LIFT_SKIN thick, an opening in it for each; behind that the shafts, as deep
 * as a car; and the rest solid. Each opening cased, with its landing's leaves in the wall, its lamp and its call plate. */
static void core_open(B *b, const OfficeFloor *f, const OfficeBlock *k) {
    const OfficeBuild *o = b->o;
    const int n = o->nlift, core = OFFICE_PLAIN_CORE;
    const bool alongX = o->lift[0].vz != 0.0f;
    const float y0 = -0.1f, y1 = o->ceil + 0.1f, lo = alongX ? k->x0 : k->z0, hi = alongX ? k->x1 : k->z1;
    const float in = alongX ? o->lift[0].vz : o->lift[0].vx, face = alongX ? (in > 0.0f ? k->z0 : k->z1) : (in > 0.0f ? k->x0 : k->x1), back = alongX ? (in > 0.0f ? k->z1 : k->z0) : (in > 0.0f ? k->x1 : k->x0);
    float at[OFFICE_MAX_LIFTS];
    for (int i = 0; i < n; ++i) {
        at[i] = alongX ? o->lift[i].x : o->lift[i].z;
        for (int j = i; j > 0 && at[j] < at[j - 1]; --j) { const float t = at[j]; at[j] = at[j - 1]; at[j - 1] = t; }
    }
    /* W: from a to c along the wall, from v0 in to v1 (a depth from the face, or the core's back) */
#define W(A, C, V0, V1, Y0, Y1) do { \
        const float p = face + in * (V0), q = (V1) < 0.0f ? back : face + in * (V1); \
        if ((C) - (A) > 0.002f) plate_boxes(b, f, core, alongX ? (A) : minf_(p, q), alongX ? minf_(p, q) : (A), alongX ? (C) : maxf_(p, q), alongX ? maxf_(p, q) : (C), (Y0), (Y1), true, false); } while (0)
    for (int layer = 0; layer < 2; ++layer) {
        const float half = layer ? LIFT_SHAFT_HALF : LIFT_DOOR_HALF, v0 = layer ? LIFT_SKIN : 0.0f, v1 = layer ? LIFT_SHAFT_DEEP : LIFT_SKIN;
        float from = lo;
        for (int i = 0; i < n; ++i) { W(from, at[i] - half, v0, v1, y0, y1); from = at[i] + half; }
        W(from, hi, v0, v1, y0, y1);
        for (int i = 0; i < n && !layer; ++i) W(at[i] - half, at[i] + half, v0, v1, LIFT_DOOR_H, y1);
    }
    W(lo, hi, LIFT_SHAFT_DEEP, -1.0f, y0, y1);
#undef W
    plate_boxes(b, f, core, k->x0, k->z0, k->x1, k->z1, y0, y1, false, true);
    for (int i = 0; i < n; ++i) {
        const OfficeLift *l = &o->lift[i];
        const float w = LIFT_DOOR_HALF, c = LIFT_CASE, d = -LIFT_CASE_OUT, s = LIFT_SKIN - 0.002f;
        const int steel = OFFICE_PLAIN_STEEL, frame = OFFICE_PLAIN_MULLION;
        for (int side = 0; side < 2; ++side) {
            OfficePart *p = side ? lift_box(b, l, steel, 0.002f, w + 0.01f, LIFT_LEAF_V0, LIFT_LEAF_V1, 0.008f, LIFT_DOOR_H + 0.01f)
                                 : lift_box(b, l, steel, -w - 0.01f, -0.002f, LIFT_LEAF_V0, LIFT_LEAF_V1, 0.008f, LIFT_DOOR_H + 0.01f);
            p->leaf = (uint8_t)(1 + (i << 1 | side)); p->use = OU_USE;
        }
        lift_box(b, l, frame, -w - c, -w, d, s, 0.0f, LIFT_CASE_H);
        lift_box(b, l, frame, w, w + c, d, s, 0.0f, LIFT_CASE_H);
        lift_box(b, l, frame, -w, w, d, s, LIFT_DOOR_H, LIFT_CASE_H);
        lift_box(b, l, steel, -w, w, 0.0f, 0.085f, -0.02f, 0.006f);   /* its sill */
        const float g0x = l->x + l->ux * -0.17f + l->vx * d, g0z = l->z + l->uz * -0.17f + l->vz * d, g1x = l->x + l->ux * 0.17f + l->vx * (d - 0.004f), g1z = l->z + l->uz * 0.17f + l->vz * (d - 0.004f);
        glow(b, 0, minf_(g0x, g1x), 2.25f, minf_(g0z, g1z), maxf_(g0x, g1x), 2.32f, maxf_(g0z, g1z));
        lift_box(b, l, steel, LIFT_BUTTON_U - 0.05f, LIFT_BUTTON_U + 0.05f, -0.012f, 0.01f, LIFT_BUTTON_Y - 0.11f, LIFT_BUTTON_Y + 0.11f)->use = OU_USE;
    }
}

/* How far of its module a tile shows: x from *x0 to *x1, z to *z1 (a corner's: as far as it owns along each of its faces, the aisles beside it too). */
static void tile_extent(const OfficeFloor *f, const OfficeTile *T, const FloorPlan *P, float *x0, float *x1, float *z1) {
    if (T->t.kind == OT_CORNER) {
        const int before = (T->face + 3) & 3;
        const float own = T->t.hi, back = (float)((before & 1 ? f->p.b16 : f->p.a16) * 16 - office_run(&f->p, before).to) / 256.0f;
        *x0 = 0.0f;
        *x1 = T->t.mirror ? back : own; *z1 = T->t.mirror ? own : back;
        return;
    }
    const float m0 = T->t.ox + T->t.xu * T->t.lo, m1 = T->t.ox + T->t.xu * T->t.hi;
    *x0 = minf_(m0, m1); *x1 = maxf_(m0, m1); *z1 = P->zMax;
}

static void build_tile(B *b, const OfficeFloor *f, const OfficeTile *T, float ceil) {
    int np;
    const OtPiece *q = &floor_tiles_pieces(&np)[T->t.piece];
    const FloorPlan *P = floor_tiles_plan(q->module);
    b->P = P;
    b->px = T->px; b->pz = T->pz; b->ax = T->ax; b->az = T->az; b->bx = T->bx; b->bz = T->bz;
    b->ceil = ceil; b->k = ceil / P->ceil;
    b->state = T->state;
    b->key = (uint32_t)T->t.key; b->item = 0; b->sub = 0; b->shift = 0.0f;
    b->cut = T->t.kind == OT_CORNER ? f->cut : 0.0f;
    for (int i = 0; i < P->nitem; ++i) {
        if (!office_item_on(T, &P->item[i], &b->shift)) continue;
        b->item = i + 2; b->sub = 0;
        build_item(b, &P->item[i]);
    }
    b->item = 0; b->sub = 0; b->shift = 0.0f;
    const float d = P->p.D - 0.5f;
    if (T->t.kind == OT_CORNER) {
        float zero, ex, ez;
        tile_extent(f, T, P, &zero, &ex, &ez);
        if (!b->tiles) build_ring_services(b, 0.0f, ex, ez);
        b->item = FIXINGS; b->sub = 0;
        if (b->tiles) build_grid(b, 0.0f, ex, ez); else build_trunking(b, 0.0f, ex, ez);
        b->item = 1; b->sub = 0;
        for (int i = 0; i < P->nitem; ++i)
            if (P->item[i].kind == FI_CORE && P->item[i].variant == 1 && on(b, &P->item[i], 0)) {
                core_cove(b, false, d, P->W, ex);
                core_cove(b, true, P->W, d, ez);
            }
        return;
    }
    /* the stretch of the module it shows */
    float x0, x1, end;
    tile_extent(f, T, P, &x0, &x1, &end);
    if (b->tiles) ;   /* all hidden */
    else if (P->p.tile != FT_NONE) build_ring_services(b, x0, x1, 0.0f);
    else build_services(b, x0, x1);
    b->item = FIXINGS; b->sub = 0;
    if (b->tiles) build_grid(b, x0, x1, P->zMax); else build_trunking(b, x0, x1, P->zMax);
    b->item = 1; b->sub = 0;
    if (T->t.kind != OT_THROUGH)
        for (int i = 0; i < P->nitem; ++i)
            if (P->item[i].kind == FI_CORE && on(b, &P->item[i], 0)) { core_cove(b, false, d, x0, x1); break; }
}

/* The key the floor's own parts have: its slabs, the core and the facade's inside. */
#define SHELL_KEY 2047u

/* ------------------------------------------------------------- the facade --- */

static float hf(uint32_t h, uint32_t k) { return hash_float(hash_combine(h, k)); }

OfficeShell office_shell(uint32_t seed, int section, bool ribbon, int palette, bool fine, int floorIdx, int face0, int n) {
    const uint32_t sh = hash_u32(seed ^ 0x5f3759dfu);   /* styleHash */
    OfficeShell s;
    memset(&s, 0, sizeof(s));
    const float h = hf(sh, 4u), winH = ribbon ? 0.4f + 0.15f * hf(sh, 9u) : 0.86f;
    s.ribbon = ribbon;
    s.bay = fine ? 1.6f + 0.8f * h : 2.4f + 2.6f * h;
    s.winW = ribbon ? 1.0f : 0.94f;
    s.sill = (1.0f - winH) * 0.42f; s.head = s.sill + winH;
    s.tint = palette == 7 ? 1 : palette == 4 ? 2 : palette == 6 ? 3 : 0;
    s.lights = !ribbon && hf(sh, 76u) < 1.0f / 6.0f;
    s.seed = seed; s.section = section; s.floorIdx = floorIdx; s.face0 = face0; s.n = n;
    return s;
}

int office_sides(const OfficeFloor *f, OfficeSide side[8]) {
    const float a = f->a, b = f->b, c = f->cut, q = 0.70710678f;
    const float C[4][2] = { { 0, 0 }, { a, 0 }, { a, b }, { 0, b } }, E[4][2] = { { 1, 0 }, { 0, 1 }, { -1, 0 }, { 0, -1 } };
    int n = 0;
    for (int k = 0; k < 4; ++k) {
        const float len = (k & 1 ? b : a) - 2.0f * c, ex = E[k][0], ez = E[k][1];
        side[n] = (OfficeSide){ C[k][0] + ex * c, C[k][1] + ez * c, ex, ez, len, n }; n++;
        if (c <= 0.0f) continue;
        side[n] = (OfficeSide){ C[k][0] + ex * (len + c), C[k][1] + ez * (len + c), q * (ex - ez), q * (ez + ex), c * 1.41421356f, n }; n++;
    }
    return n;
}

/* A box, or a pane, against side s: u0 to u1 along it, y0 to y1, and d0 to d1 in from the glass's plane. */
static OfficePart *against(B *b, const OfficeSide *s, int module, int part, float u0, float u1, float y0, float y1, float d0, float d1) {
    const float u = 0.5f * (u0 + u1), d = 0.5f * (d0 + d1);
    return put(b, module, part, 0, OK_RIGID, OU_STATIC, s->x + s->ex * u - s->ez * d, 0.5f * (y0 + y1), s->z + s->ez * u + s->ex * d, atan2f(-s->ez, s->ex), u1 - u0, y1 - y0,
               module == PMK_O_PANE ? 1.0f : d1 - d0);
}

/* Is it black glass at u along side s? The core stands against it there. */
static bool behind_core(const OfficeFloor *f, const OfficeSide *s, float u) {
    const float x = s->x + s->ex * u - s->ez * 0.3f, z = s->z + s->ez * u + s->ex * 0.3f;
    for (int c = 0; c < f->nblock; ++c) if (x > f->block[c].x0 && x < f->block[c].x1 && z > f->block[c].z0 && z < f->block[c].z1) return true;
    return false;
}
static int side_bays(const OfficeShell *S, const OfficeSide *s) { return (int)maxf_(1.0f, floorf(s->len / S->bay + 0.5f)); }

/* The next stretch of side s, from bay *k, whose bays have windows: u0 to u1 along it. */
static bool side_run(const OfficeFloor *f, const OfficeShell *S, const OfficeSide *s, int *k, float *u0, float *u1) {
    const int bays = side_bays(S, s);
    const float bay = s->len / (float)bays;
    while (*k < bays && behind_core(f, s, ((float)*k + 0.5f) * bay)) ++*k;
    if (*k >= bays) return false;
    *u0 = (float)*k * bay;
    while (*k < bays && !behind_core(f, s, ((float)*k + 0.5f) * bay)) ++*k;
    *u1 = (float)*k * bay;
    return true;
}

int office_portals(const OfficeFloor *f, const OfficeShell *S, const OfficeBuild *o, float out[OFFICE_PORTALS][4][3]) {
    OfficeSide side[8];
    const int n = office_sides(f, side);
    int np = 0;
    for (int i = 0; i < n; ++i) {
        float u[2];
        for (int k = 0; np < OFFICE_PORTALS && side_run(f, S, &side[i], &k, &u[0], &u[1]); ++np)
            for (int c = 0; c < 4; ++c) {   /* round it */
                const float at = u[c == 1 || c == 2];
                out[np][c][0] = side[i].x + side[i].ex * at; out[np][c][1] = c < 2 ? o->sill : o->head; out[np][c][2] = side[i].z + side[i].ez * at;
            }
    }
    return np;
}

/* The facade from inside: in each bay its glass in a frame, the bars between, and what is under and over it. The glass comes first, then the
 * blinds, then all else see-through (the rooms' glass, in the tiles): the way they lie from anywhere on the floor (kit_gpu.c keeps the order). */
static void build_facade(B *b, const OfficeFloor *f, const OfficeShell *S, float floorH) {
    OfficeSide side[8];
    const int n = office_sides(f, side);
    const float y0 = b->o->sill, y1 = b->o->head, ceil = b->o->ceil, fr = 0.05f;   /* the frame round each window */
    const int frame = OFFICE_PLAIN_MULLION, wall = S->ribbon ? OFFICE_PLAIN_EDGE : OFFICE_PLAIN_MULLION;
    for (int pass = 0; pass < 3; ++pass)
        for (int i = 0; i < n; ++i) {
            const OfficeSide *s = &side[i];
            const int bays = side_bays(S, s), out = (S->face0 + s->outline) % S->n, next = (out + 1) % S->n;
            const float bay = s->len / (float)bays, gap = 0.5f * (1.0f - S->winW) * bay;
            b->item = 3000 + pass * 16 + i; b->sub = 0;
            for (int k = 0; k < bays; ++k) {
                const float u0 = (float)k * bay, u1 = u0 + bay, w0 = u0 + gap, w1 = u1 - gap;
                if (behind_core(f, s, 0.5f * (u0 + u1))) continue;
                /* the bay's room, as the facade numbers it (cornerKey): its film and its blind */
                const bool last = k == bays - 1 && k > 0;
                const uint32_t h = hash3i(S->seed ^ (uint32_t)(last ? next : out) * 0x9E3779B1u, last ? 0 : k, S->floorIdx, S->section);
                if (pass == 0) {
                    OfficePart *p = against(b, s, PMK_O_PANE, OPANE_WINDOW | S->tint, w0 + 0.02f, w1 - 0.02f, y0 + 0.02f, y1, 0.03f, 0.03f);
                    if (hf(h, 52u) < 0.3f) p->film = (uint8_t)(255.0f * minf_((0.2f + 0.18f * hf(h, 53u)) * (S->head - S->sill) * floorH / (y1 - y0), 1.0f));
                    continue;
                }
                if (pass == 1) {   /* let down from the window's head: behind a ceiling lower than that, less of it is seen */
                    const float foot = S->head * floorH - (hf(h, 7u) < 0.45f ? 0.15f + 0.8f * hf(h, 8u) : 0.0f) * (S->head - S->sill) * floorH;
                    if (foot < y1 - 0.05f) against(b, s, PMK_O_PANE, OPANE_BLIND, w0 + fr, w1 - fr, foot, y1, 0.085f, 0.085f);
                    continue;
                }
                /* between two bays, half of it in each; the frame; bars where the facade has them */
                const float post = gap + 0.005f;
                if (gap > 0.01f) { against(b, s, PMK_O_BOX, frame, u0, u0 + post, y0, ceil, 0.004f, 0.115f); against(b, s, PMK_O_BOX, frame, u1 - post, u1, y0, ceil, 0.004f, 0.115f); }
                against(b, s, PMK_O_BOX, frame, w0, w0 + fr, y0, y1, 0.008f, 0.062f);
                against(b, s, PMK_O_BOX, frame, w1 - fr, w1, y0, y1, 0.008f, 0.062f);
                against(b, s, PMK_O_BOX, frame, w0 + fr, w1 - fr, y0, y0 + fr, 0.008f, 0.060f);
                if (y1 < ceil - 0.02f) against(b, s, PMK_O_BOX, frame, w0 + fr, w1 - fr, y1 - fr, y1, 0.008f, 0.060f);
                if (S->ribbon) {
                    for (float u = 1.25f * ceilf((w0 + fr) / 1.25f); u < w1 - fr - 0.04f; u += 1.25f) against(b, s, PMK_O_BOX, frame, u, u + 0.0375f, y0 + fr, y1 - fr, 0.010f, 0.055f);
                } else if (S->lights) {
                    const int m = bay >= 3.6f ? 3 : bay >= 2.4f ? 2 : 1;
                    for (int q = 1; q < m; ++q) against(b, s, PMK_O_BOX, frame, u0 + bay * (float)q / (float)m - 0.035f, u0 + bay * (float)q / (float)m + 0.035f, y0 + fr, y1, 0.010f, 0.075f);
                }
            }
            if (pass < 2) continue;
            /* under the windows and over them, a stretch between the core's ends at a time */
            float from, u;
            for (int k = 0; side_run(f, S, s, &k, &from, &u);) {
                against(b, s, PMK_O_BOX, wall, from, u, -0.03f, y0 - 0.02f, 0.002f, 0.110f);
                against(b, s, PMK_O_BOX, S->ribbon ? OFFICE_PLAIN_WOOD : frame, from, u, y0 - 0.02f, y0 + 0.002f, 0.001f, S->ribbon ? 0.160f : 0.125f);   /* the ledge over it */
                if (S->ribbon) against(b, s, PMK_O_BOX, OFFICE_PLAIN_DARK, from, u, 0.0f, 0.09f, 0.108f, 0.120f);   /* a skirting */
                if (y1 < ceil - 0.02f) against(b, s, PMK_O_BOX, wall, from, u, y1, ceil + 0.02f, 0.002f, 0.110f);
            }
        }
}

/* What the shell adds to a tile's own things: a glass room's walls carried on to the facade, whose bars are where they are; and the columns'
 * feet cased against trolleys. */
static void build_casings(B *b) {
    const FloorPlan *P = b->P;
    const float top = floor_room_top(P) * b->k;
    for (int i = 0; i < P->nitem; ++i) {
        const FloorItem *it = &P->item[i];
        if (!office_item_on(b->tile, it, &b->shift)) continue;
        b->item = 2900 - i; b->sub = 0;
        if (it->kind == FI_ROOM && it->variant) {
            const float m = OFFICE_SHELL_IN;
            if (it->variant < 2) box(b, OFFICE_PLAIN_MULLION, it->x0 - 0.03f, 0.0f, 0.02f, it->x0 + 0.03f, top, m);
            box(b, OFFICE_PLAIN_MULLION, it->x1 - 0.03f, 0.0f, 0.02f, it->x1 + 0.03f, top, m);
            if (it->variant == 2) box(b, OFFICE_PLAIN_MULLION, 0.02f, 0.0f, it->z1 - 0.03f, m, top, it->z1 + 0.03f);
        } else if (it->kind == FI_COLUMN) {
            const float o = 0.006f, h = 0.14f;
            box(b, OFFICE_PLAIN_STEEL, it->x0 - o, 0.0f, it->z0 - o, it->x1 + o, h, it->z0);
            box(b, OFFICE_PLAIN_STEEL, it->x0 - o, 0.0f, it->z1, it->x1 + o, h, it->z1 + o);
            box(b, OFFICE_PLAIN_STEEL, it->x0 - o, 0.0f, it->z0, it->x0, h, it->z1);
            box(b, OFFICE_PLAIN_STEEL, it->x1, 0.0f, it->z0, it->x1 + o, h, it->z1);
        }
    }
    b->shift = 0.0f;
}

void office_build(const OfficeFloor *f, float floorH, bool leftHanded, OfficeFinish finish, const OfficeShell *shell, const OfficeBounds *g, OfficeBuild *o) {
    o->npart = o->nlight = o->nsolid = 0;
    B b;
    memset(&b, 0, sizeof(b));
    b.o = o; b.g = g;
    b.hand = leftHanded ? -1.0f : 1.0f;
    b.ax = b.bz = 1.0f;
    int np;
    const OtPiece *pc = floor_tiles_pieces(&np);
    float ratio = 3.3f / 3.9f;
    for (int t = 0; t < f->ntile; ++t) {   /* a tile's ceiling over its floor to floor: the same in all of them */
        const FloorPlan *P = floor_tiles_plan(pc[f->tile[t].t.piece].module);
        if (P->p.tile != FT_NONE) { ratio = P->ceil / P->p.H; break; }
    }
    o->ceil = floorH * ratio;
    o->top = finish.tiles ? floor_line(o->ceil) : o->ceil;
    b.tiles = finish.tiles;
    o->sill = shell ? shell->sill * floorH : 0.0f;
    o->head = shell ? minf_(shell->head * floorH, o->ceil) : o->ceil;

    /* the slabs, and what stands in the ring */
    b.key = SHELL_KEY;
    b.ceil = o->ceil; b.k = 1.0f;
    plate_slab(&b, f, finish.carpet ? OFFICE_PLAIN_CARPET : OFFICE_PLAIN_FLOOR, 0.0f, 0.0f, f->a, f->b, -0.3f, 0.0f);
    plate_slab(&b, f, OFFICE_PLAIN_SLAB, 0.0f, 0.0f, f->a, f->b, o->ceil, o->ceil + 0.3f);
    if (finish.tiles) {
        plate_slab(&b, f, OFFICE_PLAIN_TILE, 0.0f, 0.0f, f->a, f->b, o->top, o->top + 0.02f);
        build_edges(&b, f);
    }
    o->nlift = office_lifts(f, o->lift);
    for (int i = 0; i < f->nblock; ++i) {
        const OfficeBlock *k = &f->block[i];
        if (o->nlift && o->lift[0].open && o->lift[0].block == i) core_open(&b, f, k);
        else plate_slab(&b, f, OFFICE_PLAIN_CORE, k->x0, k->z0, k->x1, k->z1, -0.1f, o->ceil + 0.1f);
        solid(&b, k->x0, k->z0, k->x1, k->z1);   /* (whole: who is in a lift is the lift's: src/app/lifts.c) */
    }
    if (shell) build_facade(&b, f, shell, floorH);
    for (int t = 0; t < f->ntile; ++t) {
        build_tile(&b, f, &f->tile[t], o->ceil);
        b.tile = &f->tile[t];
        if (shell) build_casings(&b);
    }
}

void office_build_module(const FloorPlan *P, int state, const OfficeBounds *g, OfficeBuild *o) {
    o->npart = o->nlight = o->nsolid = o->nlift = 0;
    B b;
    memset(&b, 0, sizeof(b));
    b.o = o; b.g = g; b.P = P;
    b.hand = 1.0f;
    b.ax = b.bz = 1.0f;
    b.ceil = o->ceil = o->top = P->ceil; b.k = 1.0f;
    b.state = state;
    for (int i = 0; i < P->nitem; ++i) { b.item = i + 2; b.sub = 0; build_item(&b, &P->item[i]); }
    b.item = 0; b.sub = 0;
    if (P->p.tile != FT_NONE) build_ring_services(&b, -0.5f, P->p.corner ? P->xMax : P->W + 0.5f, P->zMax);
    else build_services(&b, P->p.corner ? 0.0f : -0.5f, P->p.corner ? P->xMax : P->W + 0.5f);
    b.item = FIXINGS; b.sub = 0;
    build_trunking(&b, P->p.corner ? 0.0f : -0.5f, P->p.corner ? P->xMax : P->W + 0.5f, 1e3f);
}

/* ------------------------------------------------------------ the test room --- */

#define ROOM_WALL 0.12f
static bool room_fits(const OfficeFloor *f, float x0, float z0, float x1, float z1) {
    const float m = ROOM_WALL + 0.3f;
    x0 -= m; z0 -= m; x1 += m; z1 += m;
    if (x0 < 0.6f || z0 < 0.6f || x1 > f->a - 0.6f || z1 > f->b - 0.6f) return false;
    if (f->cut > 0.0f && minf_(x0, f->a - x1) + minf_(z0, f->b - z1) < f->cut + 0.6f) return false;
    for (int k = 0; k < f->nblock; ++k) if (x1 > f->block[k].x0 && x0 < f->block[k].x1 && z1 > f->block[k].z0 && z0 < f->block[k].z1) return false;
    return true;
}

bool office_test_room(const OfficeFloor *f, OfficeBuild *o, bool lit, float r[4]) {
    if (r[2] <= r[0]) {   /* the nearest place to the lifts, but not in front of them */
        float best = 1e9f;
        for (int way = 0; way < 2; ++way)
            for (float z = 0.0f; z < f->b; z += 0.25f)
                for (float x = 0.0f; x < f->a; x += 0.25f) {
                    const float w = way ? 3.2f : 4.2f, d = way ? 4.2f : 3.2f, dx = x + 0.5f * w - f->hallX, dz = z + 0.5f * d - f->hallZ, far_ = sqrtf(dx * dx + dz * dz);
                    if (far_ < 5.0f || far_ >= best || !room_fits(f, x, z, x + w, z + d)) continue;
                    best = far_;
                    r[0] = x; r[1] = z; r[2] = x + w; r[3] = z + d;
                }
        if (best > 1e8f) return false;
    } else if (!room_fits(f, r[0], r[1], r[2], r[3])) return false;
    /* what is there goes: all whose middle is in it or in its walls, and every light that reaches in */
    const float m = ROOM_WALL + 0.25f, x0 = r[0] - m, z0 = r[1] - m, x1 = r[2] + m, z1 = r[3] + m;
#define IN(X, Z) ((X) > x0 && (X) < x1 && (Z) > z0 && (Z) < z1)
    int n = 0;
    for (int i = 0; i < o->npart; ++i) {
        const OfficePart *p = &o->part[i];
        const float hx = 0.5f * (fabsf(p->xf[0]) + fabsf(p->xf[2])), hz = 0.5f * (fabsf(p->xf[8]) + fabsf(p->xf[10]));
        const bool slab = p->module == PMK_O_BOX && minf_(hx, hz) > 1.5f;   /* (the floor's and the ceiling's, which it stands between) */
        if (!slab && IN(p->xf[3], p->xf[11])) continue;
        o->part[n++] = *p;
    }
    o->npart = n;
    for (int i = n = 0; i < o->nlight; ++i) {
        const OfficeLight *l = &o->light[i];
        bool in = false;
        for (int k = -2; k <= 2; ++k) in = in || IN(l->p[0] + l->along[0] * l->len * 0.25f * (float)k, l->p[2] + l->along[1] * l->len * 0.25f * (float)k);
        if (!in) o->light[n++] = *l;
    }
    o->nlight = n;
    for (int i = n = 0; i < o->nsolid; ++i) if (!IN(o->solid[i].x, o->solid[i].z)) o->solid[n++] = o->solid[i];
    o->nsolid = n;
#undef IN
    B b;
    memset(&b, 0, sizeof(b));
    b.o = o; b.hand = -1.0f; b.ax = b.bz = 1.0f; b.key = SHELL_KEY; b.item = FIXINGS - 1;
    const float w = ROOM_WALL, y0 = -0.02f, y1 = o->ceil + 0.02f;
    const float wall[4][4] = { { r[0] - w, r[1] - w, r[2] + w, r[1] }, { r[0] - w, r[3], r[2] + w, r[3] + w }, { r[0] - w, r[1], r[0], r[3] }, { r[2], r[1], r[2] + w, r[3] } };
    for (int i = 0; i < 4; ++i) {
        box(&b, OFFICE_PLAIN_CORE, wall[i][0], y0, wall[i][1], wall[i][2], y1, wall[i][3]);
        solid(&b, wall[i][0], wall[i][1], wall[i][2], wall[i][3]);
    }
    const float x = 0.5f * (r[0] + r[2]), z = 0.5f * (r[1] + r[3]), y = o->top - 0.03f;
    put(&b, PMK_O_TROFFER, 2, lit, OK_RIGID, OU_STATIC, x, y, z, 0.0f, 1.0f, 1.0f, 1.0f);
    if (lit) light(&b, OL_PANEL, 2, x, y - 0.004f, z, 1, 0, 0, 1, 1.2f, LM_TROFFER);
    return true;
}

void office_build_free(OfficeBuild *o) {
    free(o->part); free(o->light); free(o->solid);
    memset(o, 0, sizeof(*o));
}

/* ----------------------------------------------------------------- walking --- */

void office_push(const OfficeFloor *f, const OfficeBuild *o, float r, float *x, float *z) {
    for (int pass = 0; pass < 4; ++pass) {
        bool moved = false;
        for (int i = 0; i < o->nsolid; ++i) {
            const OfficeSolid *s = &o->solid[i];
            const float dx = *x - s->x, dz = *z - s->z, u = s->c * dx + s->s * dz, v = -s->s * dx + s->c * dz;
            if (fabsf(u) > s->hx + r || fabsf(v) > s->hz + r) continue;
            const float qu = minf_(maxf_(u, -s->hx), s->hx), qv = minf_(maxf_(v, -s->hz), s->hz), eu = u - qu, ev = v - qv, d2 = eu * eu + ev * ev;
            float nu = u, nv = v;
            if (d2 >= r * r) continue;
            if (d2 > 1e-8f) { const float d = sqrtf(d2); nu = qu + eu / d * r; nv = qv + ev / d * r; }
            else if (s->hx - fabsf(u) < s->hz - fabsf(v)) nu = u < 0.0f ? -s->hx - r : s->hx + r;   /* inside: out by the nearest side */
            else nv = v < 0.0f ? -s->hz - r : s->hz + r;
            *x = s->x + s->c * nu - s->s * nv;
            *z = s->z + s->s * nu + s->c * nv;
            moved = true;
        }
        /* the glass */
        if (*x < r) { *x = r; moved = true; }
        if (*z < r) { *z = r; moved = true; }
        if (*x > f->a - r) { *x = f->a - r; moved = true; }
        if (*z > f->b - r) { *z = f->b - r; moved = true; }
        if (f->cut > 0.0f) {
            const bool hx = *x > f->a * 0.5f, hz = *z > f->b * 0.5f;
            const float cx = hx ? f->a - *x : *x, cz = hz ? f->b - *z : *z, short_ = f->cut + r * 1.41421356f - cx - cz;
            if (short_ > 1e-5f) { *x += (hx ? -0.5f : 0.5f) * short_; *z += (hz ? -0.5f : 0.5f) * short_; moved = true; }
        }
        if (!moved) break;
    }
}
