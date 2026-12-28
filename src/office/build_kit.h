#pragma once
#include "floor_build.h"
#include "floor_plate.h"
#include "hash.h"
#include "lift_shape.h"
#include "pmodel.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* What the builders of the explorable floors (floor_build.c, change_build.c) lay their parts, lights and solids down with, and the pieces both have.
 * Theirs alone. The numbers for how things stand are floor_scene.c's (interior_bake --parts holds them together). */

#ifndef PI_F
#define PI_F 3.14159265f
#endif

static inline float minf_(float a, float b) { return a < b ? a : b; }
static inline float maxf_(float a, float b) { return a > b ? a : b; }
static inline float yaw_of(int dir) { return (float)dir * PI_F * 0.5f; }
/* A float in 0..1 from a seed and a tag, and a variant for one of a run (floor_scene.c look, variant_of). */
static inline float look(uint32_t seed, uint32_t tag) {
    uint32_t s = (seed ^ (tag * 0x9E3779B1u)) | 1u;
    for (int i = 0; i < 3; ++i) { s ^= s << 13; s ^= s >> 17; s ^= s << 5; }
    return (float)(s >> 8) * (1.0f / 16777216.0f);
}

static inline int variant_of(uint32_t seed, uint32_t tag) {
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

static inline void *grow(void *p, int n, int *cap, size_t size) {
    if (n < *cap) return p;
    *cap = *cap ? *cap * 2 : 1024;
    p = realloc(p, size * (size_t)*cap);
    if (!p) { fprintf(stderr, "out of memory building an office floor\n"); abort(); }
    return p;
}

#define OFFICE_SHELL_IN 0.12f   /* how far in from the glass the facade's bars stand */
#define FIXINGS 4095   /* the item the overhead fixings' ids are under */
static inline uint32_t part_id(B *b) { return b->key << 21 | (uint32_t)(b->item & 4095) << 9 | (uint32_t)(b->sub++ & 511); }
/* Module `module` at (x, y, z) of the tile's module, turned by yaw and stretched by (sx, sy, sz), as inst_add (kit.c) places a
 * bake's. */
static inline OfficePart *put(B *b, int module, int part, int lit, int laid, int use, float x, float y, float z, float yaw, float sx, float sy, float sz) {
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

static inline OfficePart *box(B *b, int finish, float x0, float y0, float z0, float x1, float y1, float z1) {
    return put(b, PMK_O_BOX, finish, 0, OK_FIT, OU_STATIC, (x0 + x1) * 0.5f, (y0 + y1) * 0.5f, (z0 + z1) * 0.5f, 0.0f, x1 - x0, y1 - y0, z1 - z0);
}

/* a lit strip's own surface: a box that casts nothing */
static inline OfficePart *glow(B *b, int kelvin, float x0, float y0, float z0, float x1, float y1, float z1) {
    return put(b, PMK_O_GLOW, kelvin, 1, OK_FIT, OU_STATIC, (x0 + x1) * 0.5f, (y0 + y1) * 0.5f, (z0 + z1) * 0.5f, 0.0f, x1 - x0, y1 - y0, z1 - z0);
}

/* glass from (x0, z0) to (x1, z1), a line along x or z; band: a frosted strip across it at waist height */
static inline void pane(B *b, int band, float x0, float y0, float z0, float x1, float y1, float z1) {
    const bool alongX = fabsf(x1 - x0) > fabsf(z1 - z0);
    put(b, PMK_O_PANE, band, 0, OK_FIT, OU_STATIC, (x0 + x1) * 0.5f, (y0 + y1) * 0.5f, (z0 + z1) * 0.5f, alongX ? 0.0f : PI_F * 0.5f,
        alongX ? x1 - x0 : z1 - z0, y1 - y0, 1.0f);
}

/* A direction of the tile's module on the floor, without its stretch. */
static inline void turned(const B *b, float x, float z, float out[2]) {
    const float vx = b->ax * x + b->bx * z, vz = b->az * x + b->bz * z, l = sqrtf(vx * vx + vz * vz);
    out[0] = l > 0.0f ? vx / l : 1.0f; out[1] = l > 0.0f ? vz / l : 0.0f;
}

/* A light of the part last put, at (x, y, z) of the module; (ux, uz) the way it runs, (nx, nz) the way it faces. */
static inline void light(B *b, int kind, int kelvin, float x, float y, float z, float ux, float uz, float nx, float nz, float len, float lumens) {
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

static inline OfficeSolid *solid_add(B *b) {
    OfficeBuild *o = b->o;
    o->solid = grow(o->solid, o->nsolid, &o->csolid, sizeof(OfficeSolid));
    OfficeSolid *s = &o->solid[o->nsolid++];
    memset(s, 0, sizeof(*s));
    s->c = 1.0f;
    s->id = o->npart ? o->part[o->npart - 1].id : 0u;
    return s;
}

/* a rectangle of the module */
static inline void solid(B *b, float x0, float z0, float x1, float z1) {
    OfficeSolid *s = solid_add(b);
    x0 += b->shift; x1 += b->shift;
    const float ax = b->px + b->ax * x0 + b->bx * z0, az = b->pz + b->az * x0 + b->bz * z0, bx = b->px + b->ax * x1 + b->bx * z1, bz = b->pz + b->az * x1 + b->bz * z1;
    s->x = 0.5f * (ax + bx); s->z = 0.5f * (az + bz);
    s->hx = 0.5f * fabsf(bx - ax); s->hz = 0.5f * fabsf(bz - az);
}

/* what the part last put stands on, x0..x1 by z0..z1 of its own frame */
static inline void solid_part(B *b, float x0, float z0, float x1, float z1) {
    const OfficePart *p = &b->o->part[b->o->npart - 1];
    OfficeSolid *s = solid_add(b);
    const float ux = p->xf[0], uz = p->xf[8], vx = p->xf[2], vz = p->xf[10], lu = sqrtf(ux * ux + uz * uz), lv = sqrtf(vx * vx + vz * vz);
    const float cx = 0.5f * (x0 + x1), cz = 0.5f * (z0 + z1);
    s->x = p->xf[3] + ux * cx + vx * cz; s->z = p->xf[11] + uz * cx + vz * cz;
    s->hx = 0.5f * (x1 - x0) * lu; s->hz = 0.5f * (z1 - z0) * lv;
    s->c = ux / lu; s->s = uz / lu;
}

static inline bool on(const B *b, const FloorItem *it, int bit) { return (it->bit[bit] >> b->state) & 1u; }
static inline void chair(B *b, float x, float z, float yaw, int variant) {
    put(b, PMK_O_CHAIR, variant, 0, OK_RIGID, OU_USE, x, 0.0f, z, yaw, 1, 1, 1);
    solid_part(b, -0.24f, -0.24f, 0.24f, 0.24f);   /* its seat: the arms and the castors give */
}

/* A table lamp on a side table: its foot and stem, and the shade, which is what glows. */
static inline void table_lamp(B *b, const FloorItem *it, float x, float z) {
    const float yaw = look(it->seed, 60u) * 2.0f * PI_F;
    const int lit = on(b, it, 0);
    put(b, PMK_O_TABLE_LAMP, 0, 0, OK_RIGID, OU_USE, x, FLOOR_TABLE_H, z, yaw, 1, 1, 1);
    put(b, PMK_O_SHADE, 0, lit, OK_RIGID, OU_USE, x, FLOOR_TABLE_H, z, yaw, 1, 1, 1);
    if (lit) light(b, OL_ORB, 0, x, FLOOR_SHADE_Y, z, 1.0f, 0.0f, 0.0f, 1.0f, 0.0f, LM_ORB);
}

static inline void side_table(B *b, float x, float z, float yaw) {
    const float *mn = b->g->mn[OP_SIDE_TABLE], *mx = b->g->mx[OP_SIDE_TABLE];
    put(b, PMK_O_SIDE_TABLE, 0, 0, OK_RIGID, OU_STATIC, x, 0.0f, z, yaw, 1.0f, FLOOR_TABLE_H / (mx[1] - mn[1]), 1.0f);
    solid_part(b, mn[0], mn[2], mx[0], mx[2]);
}

static inline void sofa(B *b, float x, float z, float yaw) {
    put(b, PMK_O_SOFA, 0, 0, OK_RIGID, OU_USE, x, 0.0f, z, yaw, 1, 1, 1);
    solid_part(b, b->g->sofa[0][0], b->g->sofa[0][2], b->g->sofa[1][0], b->g->sofa[1][2]);
}

static inline void build_lounge(B *b, const FloorItem *it) {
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

static inline void build_sofa(B *b, const FloorItem *it) {
    const float yaw = it->dir == 2 ? PI_F : 0.0f;
    sofa(b, it->ox, it->oz, yaw);
    if (it->b == 0.0f) return;
    side_table(b, it->ox + it->b * 1.7f, it->oz, yaw);
    table_lamp(b, it, it->ox + it->b * 1.7f, it->oz);
}

/* A box on a wall facing dir (0 +z, 2 -z) at (x, z): d0..d1 out from it. */
static inline OfficePart *slab(B *b, const FloorItem *it, int finish, float x0, float y0, float x1, float y1, float d0, float d1) {
    const float n = it->dir == 0 ? 1.0f : -1.0f, x = it->ox, z = it->oz;
    return box(b, finish, x + x0, y0, minf_(z + n * d0, z + n * d1), x + x1, y1, maxf_(z + n * d0, z + n * d1));
}

static inline void build_door(B *b, const FloorItem *it) {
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

/* A rectangle of the plate less its cut corners, y0 to y1: up to three boxes and a prism at each corner it holds. */
static inline void plate_boxes(B *b, const OfficeFloor *f, int finish, float x0, float z0, float x1, float z1, float y0, float y1, bool boxes, bool corners) {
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

static inline void plate_slab(B *b, const OfficeFloor *f, int finish, float x0, float z0, float x1, float z1, float y0, float y1) {
    plate_boxes(b, f, finish, x0, z0, x1, z1, y0, y1, true, true);
}

/* A box of lift l's: u0 to u1 along the wall, v0 to v1 into the shaft, y0 to y1. */
static inline OfficePart *lift_box(B *b, const OfficeLift *l, int finish, float u0, float u1, float v0, float v1, float y0, float y1) {
    const float ax = l->x + l->ux * u0 + l->vx * v0, az = l->z + l->uz * u0 + l->vz * v0, bx = l->x + l->ux * u1 + l->vx * v1, bz = l->z + l->uz * u1 + l->vz * v1;
    return box(b, finish, minf_(ax, bx), y0, minf_(az, bz), maxf_(ax, bx), y1, maxf_(az, bz));
}

/* A box, or a pane, against side s: u0 to u1 along it, y0 to y1, and d0 to d1 in from the glass's plane. */
static inline OfficePart *against(B *b, const OfficeSide *s, int module, int part, float u0, float u1, float y0, float y1, float d0, float d1) {
    const float u = 0.5f * (u0 + u1), d = 0.5f * (d0 + d1);
    return put(b, module, part, 0, OK_RIGID, OU_STATIC, s->x + s->ex * u - s->ez * d, 0.5f * (y0 + y1), s->z + s->ez * u + s->ex * d, atan2f(-s->ez, s->ex), u1 - u0, y1 - y0,
               module == PMK_O_PANE ? 1.0f : d1 - d0);
}

/* A lift's opening in a wall that is cut there: its landing's leaves, the casing, its sill, its lamp and its call plate. i: which of the floor's it is. */
void office_lift_case(B *b, const OfficeLift *l, int i);
/* A storey of the facade from inside: from foot up to the windows' foot y0, their head y1, and top (over: how far what is over them goes on up). k: how
 * many storeys up it is. bare: no blinds and no film. */
typedef struct Storey { float foot, y0, y1, top, over; int k; bool bare; } Storey;
void office_facade_in(B *b, const OfficeFloor *f, const OfficeShell *S, float floorH, const Storey *w);
