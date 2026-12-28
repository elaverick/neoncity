#include "floor_build.h"
#include "hash.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

/* An office floor's lights as the shaders read them (shaders/office_light.glsl has the layout): cells of the plate, each with
 * the lights that reach it past the core, and what comes back off the surfaces there. See floor_build.h. */

#ifndef PI_F
#define PI_F 3.14159265f
#endif
#define OFFICE_CELL 2.5f          /* m: a cell */
#define OFFICE_COVE 8.0f          /* m: a longer strip is several */
#define OFFICE_LIGHT_HEAD 7       /* records before the cells */
/* How far each kind of light is followed, as office_light.glsl's OL_REACH. */
static const float REACH[OL_COUNT] = { 9.5f, 8.5f, 4.0f, 7.0f, 6.0f, 6.0f, 2.2f, 3.0f };
/* what comes back off a floor's surfaces of the light its fittings shed: they are dark, mostly. Only where there are no probes (EI7: without ray tracing) */
#define OFFICE_BOUNCE 0.28f
#define OFFICE_LUX (0.375f * 0.01f / 3.14159265f)   /* as office_light.glsl's */

static int mini(int a, int b) { return a < b ? a : b; }
static int maxi(int a, int b) { return a > b ? a : b; }
static float minf(float a, float b) { return a < b ? a : b; }
static float maxf(float a, float b) { return a > b ? a : b; }
static float clampf(float x, float lo, float hi) { return x < lo ? lo : x > hi ? hi : x; }

static bool crosses(const OfficeBlock *b, float ax, float az, float bx, float bz) {   /* the segment a to b meets the block, 5 cm in (or as far as its walls stand back from its foot) */
    float t0 = 0.0f, t1 = 1.0f;
    const float in = 0.05f + b->ledge, o[2] = { ax, az }, d[2] = { bx - ax, bz - az }, lo[2] = { b->x0 + in, b->z0 + in }, hi[2] = { b->x1 - in, b->z1 - in };
    for (int i = 0; i < 2; ++i) {
        if (fabsf(d[i]) < 1e-6f) { if (o[i] < lo[i] || o[i] > hi[i]) return false; continue; }
        float a = (lo[i] - o[i]) / d[i], c = (hi[i] - o[i]) / d[i];
        if (a > c) { const float t = a; a = c; c = t; }
        t0 = maxf(t0, a); t1 = minf(t1, c);
    }
    return t0 < t1;
}
/* y: how high the light is at a; walls that stop short of the slab don't stop what is from over them (EI9c). */
static bool blocked(const OfficeFloor *f, float y, float ax, float az, float bx, float bz) {
    for (int i = 0; i < f->nblock; ++i) if ((f->block[i].top <= 0.0f || y < f->block[i].top) && crosses(&f->block[i], ax, az, bx, bz)) return true;
    return false;
}

static void put4(uint32_t *r, float a, float b, float c, float d) { const float v[4] = { a, b, c, d }; memcpy(r, v, sizeof(v)); }

/* The part of a level element's view that a wall of glass fills: high m tall over it, d away, from a to b m along it. */
static float glass_share(float d, float high, float a, float b) {
    d = maxf(d, 0.1f);
    const float s = sqrtf(d * d + high * high);
    return ((atanf(b / d) - atanf(a / d)) - d / s * (atanf(b / s) - atanf(a / s))) / (2.0f * PI_F);
}

uint32_t office_light_table(const OfficeFloor *f, const OfficeBuild *o, const OfficeStand *at, float dim, uint32_t hash, int tint, uint32_t *recs, uint32_t max) {
    const float a = f->a, b = f->b;
    const int nx = (int)ceilf(a / OFFICE_CELL), nz = (int)ceilf(b / OFFICE_CELL), nc = nx * nz;
    const uint32_t words = (uint32_t)((nc + 3) / 4), bounce = OFFICE_LIGHT_HEAD + words;
    uint32_t next = bounce + (uint32_t)nc;
    if (next >= max) return 0;
    OfficeLight *l = (OfficeLight *)malloc(sizeof(OfficeLight) * (size_t)(o->nlight * 4 + 1));
    if (!l) return 0;
    int n = 0;
    for (int i = 0; i < o->nlight; ++i) {   /* the long strips cut up */
        const OfficeLight *s = &o->light[i];
        const int cut = s->len > OFFICE_COVE ? mini((int)ceilf(s->len / OFFICE_COVE), 4) : 1;
        for (int c = 0; c < cut; ++c) {
            l[n] = *s;
            l[n].len = s->len / (float)cut; l[n].lumens = s->lumens / (float)cut;
            const float at = (((float)c + 0.5f) / (float)cut - 0.5f) * s->len;
            l[n].p[0] += s->along[0] * at; l[n].p[2] += s->along[1] * at;
            n++;
        }
    }
    memset(recs, 0, sizeof(uint32_t) * 4 * next);
    put4(recs, at->x, at->z, at->y, o->top);
    put4(recs + 4, at->xx, at->xz, at->zx, at->zz);
    put4(recs + 8, 1.0f / OFFICE_CELL, dim, a, b);
    recs[12] = (uint32_t)nx; recs[13] = (uint32_t)nz; recs[14] = OFFICE_LIGHT_HEAD; recs[15] = bounce;
    put4(recs + 16, f->cut, 0.0f, 0.0f, o->sill);   /* no black glass is in reach: the core stands before it */
    recs[17] = (uint32_t)tint << 8;
    recs[18] = hash;
    /* the screens' colour: the mean of what they show (office_screen's four pictures, all of them green and within a few hundredths of each other), at luminance 0.8 */
    put4(recs + 20, 0.19f, 1.03f, 0.35f, minf(o->head, o->top));
    put4(recs + 24, o->storey, o->lowHead, 0.0f, 0.0f);   /* two storeys: office_light.glsl officeWindows */

    static const float TINT[4][3] = { { 1.4725f, 0.9130f, 0.4712f }, { 1.3580f, 0.9370f, 0.5703f }, { 1.1594f, 0.9739f, 0.7884f }, { 0.9650f, 1.0065f, 1.0377f } };   /* OFFICE_TINT */
    for (int c = 0; c < nc; ++c) {
        const float cx0 = (float)(c % nx) * OFFICE_CELL, cz0 = (float)(c / nx) * OFFICE_CELL, cx1 = minf(cx0 + OFFICE_CELL, a), cz1 = minf(cz0 + OFFICE_CELL, b);
        const float mx = 0.5f * (cx0 + cx1), mz = 0.5f * (cz0 + cz1), S5[5][2] = { { mx, mz }, { cx0, cz0 }, { cx1, cz0 }, { cx0, cz1 }, { cx1, cz1 } };
        const uint32_t first = next;
        uint32_t count = 0;
        float back[3] = { 0, 0, 0 };
        for (int i = 0; i < n; ++i) {
            const OfficeLight *q = &l[i];
            const float h = 0.5f * q->len, lx = q->p[0], lz = q->p[2];
            /* what comes back off the surfaces round it: thinning over a few metres, a little of it round the core */
            const float dx = mx - lx, dz = mz - lz, d2 = dx * dx + dz * dz;
            const float all = q->lumens * (q->kind == OL_PENDANT ? 1.4f : q->kind == OL_COVE ? 3.0f : 1.0f);
            const float e = all * OFFICE_BOUNCE * expf(-sqrtf(d2) / 8.0f) / (2.0f * PI_F * (d2 + 6.25f) * 2.4f) * (blocked(f, q->p[1], lx, lz, mx, mz) ? 0.15f : 1.0f);
            static const float SURFACE[3] = { 1.08f, 0.98f, 0.86f };   /* off warm greys and wood */
            for (int r = 0; r < 3; ++r) back[r] += e * (q->kind == OL_SCREEN ? 1.0f : TINT[q->kelvin & 3][r]) * SURFACE[r];
            /* can it reach the cell? the nearest point of it to the cell's box, then a way there clear of the core */
            float best = 1e9f;
            for (int s = 0; s <= 8; ++s) {
                const float t = ((float)s / 8.0f * 2.0f - 1.0f) * h, px = lx + q->along[0] * t, pz = lz + q->along[1] * t;
                const float ex = maxf(maxf(cx0 - px, px - cx1), 0.0f), ez = maxf(maxf(cz0 - pz, pz - cz1), 0.0f);
                best = minf(best, sqrtf(ex * ex + ez * ez));
                if (h <= 0.0f) break;
            }
            if (best > REACH[q->kind]) continue;
            bool sees = false;
            for (int s = 0; s < 3 && !sees; ++s)
                for (int m = 0; m < 5 && !sees; ++m) sees = !blocked(f, q->p[1], lx + q->along[0] * h * (float)(s - 1), lz + q->along[1] * h * (float)(s - 1), S5[m][0], S5[m][1]);
            if (!sees) continue;
            if (next >= max || count >= 4095u) { free(l); return 0; }
            uint32_t *r = &recs[(size_t)next * 4];
            const float wx = at->xx * q->out[0] + at->zx * q->out[1], wz = at->xz * q->out[0] + at->zz * q->out[1];
            const uint32_t angle = (uint32_t)(int)floorf(atan2f(wz, wx) / (2.0f * PI_F) * 4096.0f + 4096.5f) & 4095u;
            put4(r, at->x + at->xx * lx + at->zx * lz, at->y + q->p[1], at->z + at->xz * lx + at->zz * lz, 0.0f);
            r[3] = (uint32_t)q->kind | angle << 3 | (uint32_t)mini((int)(q->len * 16.0f + 0.5f), 255) << 15 | (uint32_t)(q->kelvin & 3) << 23 |
                   (uint32_t)mini(maxi((int)floorf(log2f(maxf(q->lumens, 1.0f)) * 8.0f + 0.5f), 0), 127) << 25;
            next++; count++;
        }
        recs[OFFICE_LIGHT_HEAD * 4 + c] = first << 12 | count;
        /* the glass a desk's height of it sees, past the core */
        float share = 0.0f;   /* from the windows' head down to their sill, or the desk's height */
        for (int e = 0; e < 2; ++e) {
            const float up = e ? maxf(o->sill - 0.75f, 0.0f) : minf(o->head, o->top) - 0.75f;
            if (up <= 0.0f) continue;
            share += (e ? -1.0f : 1.0f) *
                     ((blocked(f, 0.75f, mx, mz, mx, 0.0f) ? 0.0f : glass_share(mz, up, -mx, a - mx)) + (blocked(f, 0.75f, mx, mz, mx, b) ? 0.0f : glass_share(b - mz, up, -mx, a - mx)) +
                      (blocked(f, 0.75f, mx, mz, 0.0f, mz) ? 0.0f : glass_share(mx, up, -mz, b - mz)) + (blocked(f, 0.75f, mx, mz, a, mz) ? 0.0f : glass_share(a - mx, up, -mz, b - mz)));
        }
        put4(&recs[((size_t)bounce + (size_t)c) * 4], back[0] * OFFICE_LUX * dim, back[1] * OFFICE_LUX * dim, back[2] * OFFICE_LUX * dim, clampf(share, 0.0f, 1.0f));
    }
    free(l);
    return next;
}
