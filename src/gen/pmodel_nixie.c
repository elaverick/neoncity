#include "pmodel.h"
#include "mathlib.h"
#include "pmodel_retrofit.h"
#include <math.h>
#include <string.h>

/* ===========================================================================
 * The lifts' floor indicators (docs/reference/lifts/nixie_indicator.jpg): a brushed steel masking plate screwed over a row of Nixie tubes,
 * an arrow and then one to three figures (PMK_O_NIXIE + figures - 1). This is the plate, its windows' lips and bores, its screws, and a
 * flat glass at the foot of each bore, behind which the shader sees the tube (shaders/city/nixie.glsl, whose measures these are).
 *
 * The frame is the plate's own: 1 high, its middle at 0, its back on z = 0, its face to +z. A vertex's uv is in plate heights: on the
 * plate from its units' tube, on a glass from its own middle; on a screw from its middle, in its radii.
 * ========================================================================= */

#ifndef PI_F
#define PI_F 3.14159265f
#endif

#define NX_PITCH     0.645f   /* nixie.glsl's */
#define NX_ARROW     0.880f
#define NX_HALF_W    0.305f
#define NX_HALF_H    0.400f
#define NX_ROUND     0.185f
#define NX_GLASS_Z   0.032f   /* clear of the plain lamp a landing has under its indicator (mesh_lobby.c, floor_build.c) */
#define NX_LIP       0.014f
#define NX_EDGE      0.020f
#define NX_CORNER    0.155f
#define NX_SCREW     0.058f
#define MAX_RING     64

typedef struct Ring { int n; float p[MAX_RING][2], o[MAX_RING][2]; } Ring;   /* points anticlockwise as it is looked at, and the ways out there */

/* A rounded rectangle's outline, its corners' arcs from the top right one on, `seg` steps each. */
static void rounded(Ring *r, float hx, float hy, float rad, int seg) {
    static const float S[4][2] = { { 1, 1 }, { -1, 1 }, { -1, -1 }, { 1, -1 } };
    r->n = 0;
    for (int c = 0; c < 4; ++c)
        for (int i = 0; i <= seg; ++i) {
            const float a = PI_F * 0.5f * ((float)c + (float)i / (float)seg);
            float *p = r->p[r->n], *o = r->o[r->n++];
            o[0] = cosf(a); o[1] = sinf(a);
            p[0] = S[c][0] * (hx - rad) + rad * o[0];
            p[1] = S[c][1] * (hy - rad) + rad * o[1];
        }
}

static uint32_t at(Pm *pm, float x, float y, float z, float nx, float ny, float nz, float x0) {
    const float p[3] = { x, y, z }, n[3] = { nx, ny, nz };
    return pm_vert(pm, p, n, x - x0, y);
}

/* A quarter round from the plate's face (z1) over to its side and down that to z0, along a ring: `in` 1 for a hole's lip, -1 for the
 * plate's own edge. The ring is the side's line; cx its middle. */
static void turned(Pm *pm, const Ring *r, float cx, float x0, float round_, float in, float z0, float z1) {
    const int steps = pm->lod == PM_LOD0 ? 3 : 1;
    uint32_t prev[MAX_RING] = { 0 };
    for (int s = 0; s <= steps + 1; ++s) {
        const float a = PI_F * 0.5f * minf((float)s / (float)steps, 1.0f), out = in * round_ * (1.0f - sinf(a)), z = s > steps ? z0 : z1 - round_ * (1.0f - cosf(a));
        uint32_t v[MAX_RING];
        for (int i = 0; i < r->n; ++i) {
            const float *p = r->p[i], *o = r->o[i];
            v[i] = at(pm, cx + p[0] + o[0] * out, p[1] + o[1] * out, z, -in * o[0] * sinf(a), -in * o[1] * sinf(a), cosf(a), x0);
        }
        if (s) for (int i = 0; i < r->n; ++i) { const int j = (i + 1) % r->n; pm_quad(pm, prev[i], prev[j], v[j], v[i]); }
        memcpy(prev, v, sizeof(prev));
    }
}

static void screw(Pm *pm, float x, float y, float z) {
    static const float P[5][4] = { { 1.0f, 0.0f, 1.0f, 0.0f }, { 1.0f, 0.010f, 1.0f, 0.25f }, { 0.86f, 0.020f, 0.62f, 0.78f }, { 0.60f, 0.026f, 0.22f, 0.97f }, { 0.0f, 0.027f, 0.0f, 1.0f } };   /* radius, height, normal out and up */
    const int n = pm->lod == PM_LOD0 ? 20 : pm->lod == PM_LOD1 ? 10 : 6;
    uint32_t prev[20] = { 0 };
    pm->part = OM_NIXIE_SCREW;
    for (int k = 0; k < 5; ++k) {
        uint32_t v[20];
        for (int i = 0; i < n; ++i) {
            const float a = 2.0f * PI_F * (float)i / (float)n, c = cosf(a), s = sinf(a), r = NX_SCREW * P[k][0];
            const float p[3] = { x + r * c, y + r * s, z + P[k][1] }, nn[3] = { P[k][2] * c, P[k][2] * s, P[k][3] };
            v[i] = pm_vert(pm, p, nn, P[k][0] * c, P[k][0] * s);
        }
        if (k) for (int i = 0; i < n; ++i) { const int j = (i + 1) % n; if (k < 4) pm_quad(pm, prev[i], prev[j], v[j], v[i]); else pm_tri(pm, prev[i], prev[j], v[0]); }
        memcpy(prev, v, sizeof(prev));
    }
}

static void plate(Pm *pm, int figures) {
    const int seg = pm->lod == PM_LOD0 ? 9 : pm->lod == PM_LOD1 ? 4 : 2, n = figures + 1;
    const float W = NIXIE_WIDTH(figures), T = NIXIE_DEEP, hw = 0.5f * W;
    const float x0 = hw - 0.83f;   /* the units' tube */
    float cx[4], b[5];
    cx[0] = x0 - (float)(figures - 1) * NX_PITCH - NX_ARROW;
    for (int i = 1; i < n; ++i) cx[i] = x0 - (float)(figures - i) * NX_PITCH;
    b[0] = cx[0] - 0.36f; b[n] = cx[n - 1] + 0.36f;
    for (int i = 1; i < n; ++i) b[i] = 0.5f * (cx[i - 1] + cx[i]);

    pm->support = pm->maxlen = 0.0f;
    pm_mat(pm, PMAT_OFFICE);
    pm->part = (uint8_t)(OM_NIXIE + figures - 1);
    Ring hole, lip;
    rounded(&hole, NX_HALF_W, NX_HALF_H, NX_ROUND, seg);
    rounded(&lip, NX_HALF_W + NX_LIP, NX_HALF_H + NX_LIP, NX_ROUND + NX_LIP, seg);
    /* the face: about each window, out to its share of the plate */
    const float top = 0.5f - NX_EDGE;
    for (int w = 0; w < n; ++w) {
        const float R[4][2] = { { b[w + 1], top }, { b[w], top }, { b[w], -top }, { b[w + 1], -top } };
        uint32_t c[4], v[MAX_RING];
        for (int k = 0; k < 4; ++k) c[k] = at(pm, R[k][0], R[k][1], T, 0, 0, 1, x0);
        for (int i = 0; i < lip.n; ++i) v[i] = at(pm, cx[w] + lip.p[i][0], lip.p[i][1], T, 0, 0, 1, x0);
        for (int k = 0; k < 4; ++k) {
            for (int i = 0; i < seg; ++i) pm_tri(pm, c[k], v[k * (seg + 1) + i], v[k * (seg + 1) + i + 1]);
            const int k1 = (k + 1) & 3;
            pm_quad(pm, c[k], v[k * (seg + 1) + seg], v[k1 * (seg + 1)], c[k1]);
        }
        turned(pm, &hole, cx[w], x0, NX_LIP, 1.0f, NX_GLASS_Z, T);
    }
    /* its two ends */
    Ring edge, inner;
    rounded(&edge, hw, 0.5f, NX_CORNER, seg);
    rounded(&inner, hw - NX_EDGE, top, NX_CORNER - NX_EDGE, seg);
    for (int s = 0; s < 2; ++s) {
        const float x = s ? b[0] : b[n];
        const int first = s ? seg + 1 : 3 * (seg + 1);   /* the left end's arcs, or the right's: the lower one, then the upper */
        uint32_t v[MAX_RING];
        int k = 0;
        v[k++] = at(pm, x, s ? top : -top, T, 0, 0, 1, x0);
        for (int i = 0; i < 2 * (seg + 1); ++i) { const float *p = inner.p[(first + i) % inner.n]; v[k++] = at(pm, p[0], p[1], T, 0, 0, 1, x0); }
        v[k++] = at(pm, x, s ? -top : top, T, 0, 0, 1, x0);
        for (int i = 1; i + 1 < k; ++i) pm_tri(pm, v[0], v[i], v[i + 1]);
    }
    turned(pm, &edge, 0.0f, x0, NX_EDGE, -1.0f, 0.0f, T);
    /* the glasses */
    for (int w = 0; w < n; ++w) {
        pm->part = (uint8_t)(w ? OM_NIXIE_TUBE + n - 1 - w : OM_NIXIE_TUBE + 3);
        uint32_t v[MAX_RING];
        const uint32_t mid = at(pm, cx[w], 0.0f, NX_GLASS_Z, 0, 0, 1, cx[w]);
        for (int i = 0; i < hole.n; ++i) v[i] = at(pm, cx[w] + hole.p[i][0], hole.p[i][1], NX_GLASS_Z, 0, 0, 1, cx[w]);
        for (int i = 0; i < hole.n; ++i) pm_tri(pm, mid, v[i], v[(i + 1) % hole.n]);
    }
    for (int i = 0; i < 4; ++i) screw(pm, (i & 1 ? 1.0f : -1.0f) * (hw - 0.133f), (i & 2 ? 1.0f : -1.0f) * 0.357f, T);
}
void m_o_nixie1(Pm *pm) { plate(pm, 1); }
void m_o_nixie2(Pm *pm) { plate(pm, 2); }
void m_o_nixie3(Pm *pm) { plate(pm, 3); }
