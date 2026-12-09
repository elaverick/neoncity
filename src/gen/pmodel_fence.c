#include "pmodel_retrofit.h"
#include "mathlib.h"
#include <math.h>
#include <string.h>

/* ===========================================================================
 * Boundaries round the back (residential roadmap HM7b1b, ~/.claude/plans/residential-buildings.md "HM7b1b"; the HM7b
 * reference board, docs/reference/residential/back_*.jpg, and the user's docs/reference/residential/walltop_spikes.jpg):
 * the fences between the yards and along the lanes, their posts, the doors in the yard walls, and the steel plate spikes
 * on the walls' tops. Frames in pmodel_retrofit.h ("HM7b1b"). Materials: PMAT_HFENCE (fence timber: the vertex's piece 0
 * the boards, 1 the posts, rails and frames; its stain the instance's part), PMAT_HCHAIN (chain-link: the wire's diamonds
 * cut in the shader), PMAT_HSPIKE (piece 0 the plates, 1 their mortar bed), the concrete's PMAT_HCEMENT, the galvanised
 * PMAT_HGALV, the tin's PMAT_HTIN, a door's paint PMAT_HDOOR.
 * ========================================================================= */

#define L0 (pm->lod == PM_LOD0)
#define L1 (pm->lod == PM_LOD1)
#define L2 (pm->lod == PM_LOD2)
#define HALF_PI 1.5707963f

static void quiet(Pm *pm) { pm->support = 0.0f; pm->maxlen = 0.0f; }
static float rnd(uint32_t *h) { *h = *h * 1664525u + 1013904223u; return (float)(*h >> 8) / 16777216.0f; }
static void bx(Pm *pm, float x0, float y0, float z0, float x1, float y1, float z1, float bevel) {
    const float c[3] = { 0.5f * (x0 + x1), 0.5f * (y0 + y1), 0.5f * (z0 + z1) };
    const float h[3] = { 0.5f * fabsf(x1 - x0), 0.5f * fabsf(y1 - y0), 0.5f * fabsf(z1 - z0) };
    pm_bbox(pm, c, h, L2 ? 0.0f : bevel, 1);
}
/* a box turned about its own middle: a feather-edge board (about y) or a lap board (about x) */
static void bx_turned(Pm *pm, float x0, float y0, float z0, float x1, float y1, float z1, float ay, float ax) {
    pm_push(pm);
    pm_translate(pm, 0.5f * (x0 + x1), 0.5f * (y0 + y1), 0.5f * (z0 + z1));
    if (ay != 0.0f) pm_rotate_y(pm, ay);
    if (ax != 0.0f) pm_rotate_x(pm, ax);
    bx(pm, -0.5f * (x1 - x0), -0.5f * (y1 - y0), -0.5f * (z1 - z0), 0.5f * (x1 - x0), 0.5f * (y1 - y0), 0.5f * (z1 - z0), 0.0f);
    pm_pop(pm);
}

/* ------------------------------------------------------------- fence bays --- */

/* Britain's overlap panel (a bay between two posts, 1.83 m x 1.8 m as sold; x 0..1, y 0..1 stretched, centred on z 0):
 * horizontal boards lapped down the panel, each tilted out at its foot over the one below, in a frame of battens on both
 * faces. */
void m_r_fence_lap(Pm *pm) {
    quiet(pm);
    pm_mat(pm, PMAT_HFENCE);
    pm->part = 0;
    if (L2) bx(pm, 0.0f, 0.0f, -0.008f, 1.0f, 1.0f, 0.008f, 0.0f);
    else {
        const int n = L0 ? 12 : 7;
        const float bh = 1.0f / (float)n;
        for (int k = 0; k < n; ++k) {
            const float y0 = bh * (float)k - 0.25f * bh, y1 = bh * (float)(k + 1);
            bx_turned(pm, 0.01f, fmaxf(0.0f, y0), -0.005f, 0.99f, y1, 0.005f, 0.0f, -0.09f);
        }
    }
    pm->part = 1;
    const float f = 0.025f, t = 0.012f;   /* the battens: f of the panel's height and width (stretched), t thick */
    for (int s = 0; s < 2; ++s) {
        const float z0 = s ? 0.008f : -0.008f - t, z1 = s ? 0.008f + t : -0.008f;
        bx(pm, 0.0f, 1.0f - f, z0, 1.0f, 1.0f, z1, 0.0f);
        bx(pm, 0.0f, 0.0f, z0, 1.0f, f, z1, 0.0f);
        bx(pm, 0.0f, f, z0, f, 1.0f - f, z1, 0.0f);
        bx(pm, 1.0f - f, f, z0, 1.0f, 1.0f - f, z1, 0.0f);
    }
    pm->part = 0;
}

/* Close-board (a bay between two posts; x 0..1, y 0..1 stretched, centred on z 0): feather-edge boards upright, each
 * overlapping the last, on three arris rails at the back (-z), a capping strip along the top. `gap`: a board gone. */
static void close_board(Pm *pm, int gap) {
    quiet(pm);
    pm_mat(pm, PMAT_HFENCE);
    pm->part = 0;
    if (L2) bx(pm, 0.0f, 0.0f, -0.006f, 1.0f, 0.97f, 0.006f, 0.0f);
    else {
        const int n = L0 ? 16 : 8, miss = gap ? n / 3 : -1;
        const float bw = 1.0f / (float)n;
        for (int k = 0; k < n; ++k) {
            if (k == miss) continue;
            bx_turned(pm, bw * (float)k, 0.0f, -0.006f, fminf(1.0f, bw * (float)k + 1.2f * bw), 0.97f, 0.006f, -0.05f, 0.0f);
        }
    }
    pm->part = 1;
    const int nr = L2 ? 2 : 3;
    for (int r = 0; r < nr; ++r) {
        const float y = nr == 3 ? 0.12f + 0.38f * (float)r : 0.15f + 0.7f * (float)r;
        bx(pm, 0.0f, y, -0.05f, 1.0f, y + 0.04f, -0.007f, 0.0f);
    }
    bx(pm, 0.0f, 0.97f, -0.03f, 1.0f, 1.0f, 0.03f, 0.0f);   /* the capping strip */
    pm->part = 0;
}
void m_r_fence_close(Pm *pm) { close_board(pm, 0); }
void m_r_fence_close_gap(Pm *pm) { close_board(pm, 1); }

/* North America's board fence (a bay between two posts, about 2.4 m by 1.8 m; x 0..1, y 0..1 stretched, centred on z 0):
 * dog-eared boards butted with hairline gaps, their good side out (+z), on two rails at the back. `gap`: a board gone. */
static void board_fence(Pm *pm, int gap) {
    quiet(pm);
    pm_mat(pm, PMAT_HFENCE);
    pm->part = 0;
    if (L2) bx(pm, 0.0f, 0.0f, -0.008f, 1.0f, 0.985f, 0.008f, 0.0f);
    else {
        const int n = L0 ? 14 : 7, miss = gap ? n / 2 - 1 : -1;
        const float bw = 1.0f / (float)n, g = 0.04f * bw, e = 0.016f, ex = 0.28f * bw;
        for (int k = 0; k < n; ++k) {
            if (k == miss) continue;
            const float x0 = bw * (float)k + 0.5f * g, x1 = bw * (float)(k + 1) - 0.5f * g;
            if (L0) {   /* its top's corners cut off (the dog-ear) */
                const float P[6][2] = { { x0, 0.0f }, { x1, 0.0f }, { x1, 1.0f - e }, { x1 - ex, 1.0f }, { x0 + ex, 1.0f }, { x0, 1.0f - e } };
                pm_extrude(pm, P, 6, -0.008f, 0.008f);
            } else bx(pm, x0, 0.0f, -0.008f, x1, 1.0f, 0.008f, 0.0f);
        }
    }
    pm->part = 1;
    bx(pm, 0.0f, 0.14f, -0.05f, 1.0f, 0.19f, -0.008f, 0.0f);
    bx(pm, 0.0f, 0.80f, -0.05f, 1.0f, 0.85f, -0.008f, 0.0f);
    pm->part = 0;
}
void m_r_fence_board(Pm *pm) { board_fence(pm, 0); }
void m_r_fence_board_gap(Pm *pm) { board_fence(pm, 1); }

/* Corrugated sheet nailed to two timber rails (a bay; x 0..1, y 0..1 stretched, centred on z 0): the sheet's corrugations
 * upright, a little proud of the rails (+z); the poorest yards' and a run-down fence's patch. Close by, four facets a
 * corrugation; further off a flat sheet (the tin's shading draws its ribs). */
void m_r_fence_sheet(Pm *pm) {
    quiet(pm);
    pm_mat(pm, PMAT_HTIN);
    pm->part = 0;
    if (!L0) bx(pm, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 0.006f, 0.0f);
    else {
        const int per = 4, np = 26, n = per * np;
        const float amp = 0.006f;
        const uint32_t base = pm->out->nv;
        for (int side = 0; side < 2; ++side) {
            const float off = side ? -0.0015f : 0.0f, sg = side ? -1.0f : 1.0f;
            for (int i = 0; i <= n; ++i) {
                const float x = (float)i / (float)n, a = 6.2831853f * (float)i / (float)per;
                const float z = 0.008f + amp * sinf(a) + off, dz = amp * 6.2831853f * (float)np * cosf(a);
                float nn[3] = { -dz * sg, 0.0f, sg };
                const float l = sqrtf(nn[0] * nn[0] + nn[2] * nn[2]);
                nn[0] /= l; nn[2] /= l;
                for (int r = 0; r < 2; ++r) { const float p[3] = { x, (float)r, z }; pm_vert(pm, p, nn, x, (float)r); }
            }
        }
        const uint32_t back = base + (uint32_t)(n + 1) * 2;
        for (int i = 0; i < n; ++i) {
            const uint32_t a = base + (uint32_t)i * 2, b = back + (uint32_t)i * 2;
            pm_quad(pm, a, a + 2, a + 3, a + 1);
            pm_quad(pm, b, b + 1, b + 3, b + 2);
        }
    }
    pm_mat(pm, PMAT_HFENCE);
    pm->part = 1;
    bx(pm, 0.0f, 0.12f, -0.04f, 1.0f, 0.17f, 0.0f, 0.0f);
    bx(pm, 0.0f, 0.82f, -0.04f, 1.0f, 0.87f, 0.0f, 0.0f);
    pm->part = 0;
}

/* Chain-link (a bay between two posts; x 0..1, y 0..1 stretched, centred on z 0): the mesh a card each way (PMAT_HCHAIN,
 * its wire cut in the shader in the world's metres), a top rail and a tension wire along its foot. */
void m_r_fence_chain(Pm *pm) {
    quiet(pm);
    pm_mat(pm, PMAT_HCHAIN);
    pm->part = 0;
    for (int s = 0; s < 2; ++s) {
        const float z = s ? 0.001f : -0.001f, n[3] = { 0.0f, 0.0f, s ? 1.0f : -1.0f };
        const float p0[3] = { 0.0f, 0.03f, z }, p1[3] = { 1.0f, 0.03f, z }, p2[3] = { 1.0f, 0.985f, z }, p3[3] = { 0.0f, 0.985f, z };
        const uint32_t a = pm_vert(pm, p0, n, 0.0f, 0.0f), b = pm_vert(pm, p1, n, 1.0f, 0.0f), c = pm_vert(pm, p2, n, 1.0f, 1.0f), d = pm_vert(pm, p3, n, 0.0f, 1.0f);
        if (s) pm_quad(pm, a, b, c, d); else pm_quad(pm, a, d, c, b);
    }
    pm_mat(pm, PMAT_HGALV);
    const int sg = L0 ? 8 : L1 ? 6 : 4;
    pm_push(pm); pm_translate(pm, 0.0f, 0.99f, 0.0f); pm_rotate_z(pm, -HALF_PI); pm_cyl(pm, 0.0f, 1.0f, 0.011f, sg); pm_pop(pm);
    if (!L2) { pm_push(pm); pm_translate(pm, 0.0f, 0.03f, 0.0f); pm_rotate_z(pm, -HALF_PI); pm_cyl(pm, 0.0f, 1.0f, 0.003f, 4); pm_pop(pm); }
}

/* ------------------------------------------------------------------ posts --- */

/* A slotted concrete post (Britain's panels slide into it): 0.1 m square, its slots along x, y 0..1 stretched, standing on
 * y 0 centred; its top weathered to a shallow pyramid. */
void m_r_post_conc(Pm *pm) {
    quiet(pm);
    pm_mat(pm, PMAT_HCEMENT);
    pm->part = 0;
    if (L2) { bx(pm, -0.05f, 0.0f, -0.05f, 0.05f, 1.0f, 0.05f, 0.0f); return; }
    const float bv = L0 ? 0.004f : 0.0f;
    bx(pm, -0.05f, 0.0f, 0.02f, 0.05f, 0.985f, 0.05f, bv);    /* the flanges either side of the slots */
    bx(pm, -0.05f, 0.0f, -0.05f, 0.05f, 0.985f, -0.02f, bv);
    bx(pm, -0.02f, 0.0f, -0.02f, 0.02f, 0.985f, 0.02f, 0.0f);     /* the web between them */
    if (L0) {
        PmProf pr[3] = { { 0.0f, 0.0f, 0 }, { 0.0707f, 0.0f, 1 }, { 0.0f, 0.015f, 0 } };
        pm_push(pm); pm_translate(pm, 0.0f, 0.985f, 0.0f); pm_rotate_y(pm, 0.7853982f); pm_lathe(pm, pr, 3, 4, 0.0f, 0.0f); pm_pop(pm);
    } else bx(pm, -0.05f, 0.985f, -0.05f, 0.05f, 1.0f, 0.05f, 0.0f);
}

/* A timber post, 0.1 m square, y 0..1 stretched, standing on y 0 centred, a cap board over it. */
void m_r_post_timber(Pm *pm) {
    quiet(pm);
    pm_mat(pm, PMAT_HFENCE);
    pm->part = 1;
    bx(pm, -0.045f, 0.0f, -0.045f, 0.045f, 0.98f, 0.045f, L0 ? 0.004f : 0.0f);
    if (!L2) bx(pm, -0.06f, 0.98f, -0.06f, 0.06f, 1.0f, 0.06f, L0 ? 0.003f : 0.0f);
    pm->part = 0;
}

/* A round galvanised post for chain-link, y 0..1 stretched, standing on y 0 centred, its dome cap. */
void m_r_post_pipe(Pm *pm) {
    quiet(pm);
    pm_mat(pm, PMAT_HGALV);
    const int s = L0 ? 10 : L1 ? 6 : 4;
    pm_cyl(pm, 0.0f, 0.99f, 0.024f, s);
    if (!L2) {
        PmProf pr[4] = { { 0.0f, 0.985f, 0 }, { 0.03f, 0.985f, 1 }, { 0.028f, 0.997f, 0 }, { 0.0f, 1.0f, 0 } };
        pm_lathe(pm, pr, 4, s, 0.0f, 0.0f);
    }
}

/* A concrete gravel board under a panel, x 0..1, y 0..1 stretched (0.15 m as laid), centred on z 0, 0.05 m thick. */
void m_r_gravel_board(Pm *pm) {
    quiet(pm);
    pm_mat(pm, PMAT_HCEMENT);
    pm->part = 0;
    bx(pm, 0.0f, 0.0f, -0.025f, 1.0f, 1.0f, 0.025f, 0.004f);
}

/* ----------------------------------------------------------- doors, gates --- */

/* A ledged and braced yard door (Britain's in its yard wall to the lane; x 0..1, y 0..1 stretched, centred on z 0, its
 * face +z): tongued boards upright, three ledges and two braces on its back rising to the hinge side (x 0), a thumb latch
 * and a ring on its face, strap hinges on its back. Fence timber: its stain or paint the instance's (house.glsl). */
void m_r_door_ledged(Pm *pm) {
    quiet(pm);
    pm_mat(pm, PMAT_HFENCE);
    pm->part = 0;
    const int n = L2 ? 1 : L1 ? 4 : 7;
    const float bw = 1.0f / (float)n;
    for (int k = 0; k < n; ++k) bx(pm, bw * (float)k + (L2 ? 0.0f : 0.004f), 0.0f, -0.011f, bw * (float)(k + 1) - (L2 ? 0.0f : 0.004f), 1.0f, 0.011f, 0.0f);
    if (!L2) {
        pm->part = 1;
        for (int r = 0; r < 3; ++r) { const float y = 0.08f + 0.39f * (float)r; bx(pm, 0.03f, y, -0.04f, 0.97f, y + 0.06f, -0.011f, 0.003f); }
        const float up[3] = { 0.0f, 0.0f, 1.0f };
        for (int r = 0; r < 2; ++r) {
            const float ya = 0.14f + 0.39f * (float)r, yb = 0.47f + 0.39f * (float)r;
            const float a[3] = { 0.9f, ya, -0.025f }, b[3] = { 0.1f, yb, -0.025f };
            pm_beam(pm, a, b, 0.05f, 0.028f, 0.0f, up);
        }
    }
    pm->part = 0;
    pm_mat(pm, PMAT_HIRON);
    if (!L2) {
        bx(pm, 0.86f, 0.47f, 0.011f, 0.88f, 0.57f, 0.02f, 0.0f);   /* the latch's handle */
        bx(pm, 0.84f, 0.56f, 0.011f, 0.95f, 0.575f, 0.016f, 0.0f);  /* its bar through to the back */
        for (int r = 0; r < 2; ++r) { const float y = 0.1f + 0.78f * (float)r; bx(pm, 0.0f, y, -0.046f, 0.55f, y + 0.025f, -0.04f, 0.0f); }
    }
}

/* A gate's brace on the back (-z) of a fence bay made a gate (x 0..1, y 0..1 stretched, centred on z 0): two rails and a
 * diagonal rising to the hinge side (x 0), a hasp. */
void m_r_gate_brace(Pm *pm) {
    quiet(pm);
    pm_mat(pm, PMAT_HFENCE);
    pm->part = 1;
    bx(pm, 0.02f, 0.10f, -0.05f, 0.98f, 0.16f, -0.012f, 0.0f);
    bx(pm, 0.02f, 0.80f, -0.05f, 0.98f, 0.86f, -0.012f, 0.0f);
    if (!L2) {
        const float up[3] = { 0.0f, 0.0f, 1.0f };
        const float a[3] = { 0.92f, 0.17f, -0.031f }, b[3] = { 0.08f, 0.79f, -0.031f };
        pm_beam(pm, a, b, 0.06f, 0.036f, 0.0f, up);
        pm_mat(pm, PMAT_HIRON);
        bx(pm, 0.9f, 0.5f, 0.008f, 0.99f, 0.53f, 0.016f, 0.0f);
    }
    pm->part = 0;
}

/* ----------------------------------------------------------------- spikes --- */

/* The steel plate spikes in their mortar bed on a wall's top (the user's walltop_spikes.jpg): a run of n plates a row at
 * HR_SPIKE_PITCH (x 0..1, stretched; built at n pitches: 13 the 2 m run, 8, 4, 2 and 1 the short ones a span's rest is made
 * up of, so the plates keep their spacing however short the span; the user, 2026-12-08), on y 0 (the coping's top), its bed
 * 0.2 m across centred on z 0 (scaled to the wall). Flat kite plates 19-26 cm (their feet in the bed), 14-19 cm wide,
 * widest about halfway up, set upright in two loose staggered rows 8-12 cm apart, leaning and turned a little, some more;
 * a lumpy ridge of mortar round their feet. Piece 0 the plates (their uv the plate's own metres), 1 the mortar, 2 the plates'
 * faces near (uv: across, and in from the edge: their frame, bevel and grooves the shader's). The rows'
 * lattice is the same turned end for end, so runs either way round meet at the pitch. */
static void spikes_run(Pm *pm, int n) {
    quiet(pm);
    pm_mat(pm, PMAT_HSPIKE);
    const float RUN = HR_SPIKE_PITCH * (float)n, S = 1.0f / RUN;   /* built in metres along x, then squeezed to the unit run */
    const uint32_t salt = n == 13 ? 0u : 0x9E37u * (uint32_t)n;     /* (the 2 m run's as before; the short ones their own) */
    pm_push(pm);
    pm_scale(pm, S, 1.0f, 1.0f);
    /* the bed: a ridge across z, lumpy along and across it, its skirt down to the coping at its edges */
    pm->part = 1;
    {
        int nx = (int)lroundf((float)(L0 ? 40 : L1 ? 16 : 4) * (float)n / 13.0f);
        if (nx < 1) nx = 1;
        const int nz = L0 ? 6 : L1 ? 4 : 2;
        uint32_t idx[41 * 7];
        uint32_t h = 0x5B1Eu ^ salt;
        float lump[41 * 7];
        for (int k = 0; k < (nx + 1) * (nz + 1); ++k) lump[k] = rnd(&h);
        for (int j = 0; j <= nz; ++j)
            for (int i = 0; i <= nx; ++i) {
                const float x = RUN * (float)i / (float)nx, t = (float)j / (float)nz, z = -0.1f + 0.2f * t;
                const float across = sinf(3.14159265f * t);   /* 0 at the edges, 1 down its middle */
                const float bump = (j == 0 || j == nz) ? 0.0f : (L2 ? 0.0f : 0.045f * (lump[j * (nx + 1) + i] - 0.5f) * across);
                const float y = (j == 0 || j == nz) ? 0.0f : 0.015f + 0.075f * powf(across, 0.5f) + bump;   /* (the photo's mound, 8-11 cm) */
                /* its normal: the ridge's slope across, the lumps' a guess (the shading's noise does the rest) */
                float n[3] = { L2 ? 0.0f : 0.3f * (lump[j * (nx + 1) + i] - 0.5f), 1.0f, -0.05f * 3.14159265f * cosf(3.14159265f * t) / 0.2f * 0.6f };
                const float l = sqrtf(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
                n[0] /= l; n[1] /= l; n[2] /= l;
                const float p[3] = { x, y, z };
                idx[j * (nx + 1) + i] = pm_vert(pm, p, n, x, z);
            }
        for (int j = 0; j < nz; ++j)
            for (int i = 0; i < nx; ++i) {
                const uint32_t a = idx[j * (nx + 1) + i], b = idx[j * (nx + 1) + i + 1], c = idx[(j + 1) * (nx + 1) + i + 1], d = idx[(j + 1) * (nx + 1) + i];
                pm_quad(pm, a, d, c, b);
            }
    }
    /* the plates */
    pm->part = 0;
    {
        uint32_t h = 0x5B1Fu ^ salt;
        int perRow = L0 ? n : (int)lroundf((float)n * (L1 ? 9.0f : 5.0f) / 13.0f);   /* (the photo's: about a plate's width apart) */
        if (perRow < 1) perRow = 1;
        for (int row = 0; row < 2; ++row) {
            const float step = RUN / (float)perRow;
            for (int k = 0; k < perRow; ++k) {
                const float x = step * ((float)k + 0.5f * (float)row + 0.25f) + (rnd(&h) - 0.5f) * 0.35f * step;
                const float z = (row ? 0.035f : -0.035f) + (rnd(&h) - 0.5f) * 0.025f;
                const float H = 0.19f + 0.07f * rnd(&h), W = 0.14f + 0.05f * rnd(&h), mid = (0.42f + 0.12f * rnd(&h)) * H;   /* (broad: over the mound the photo's kites show their widest) */
                const float yaw = (rnd(&h) - 0.5f) * 0.9f + (rnd(&h) < 0.25f ? (rnd(&h) - 0.5f) * 1.4f : 0.0f);
                const float lean = (rnd(&h) - 0.5f) * 0.35f, tip = (rnd(&h) - 0.5f) * 0.25f;
                const float T = 0.006f;
                pm_push(pm);
                pm_translate(pm, x, 0.05f, z);   /* (their feet buried in the mound) */
                pm_rotate_y(pm, yaw);
                pm_rotate_z(pm, lean);
                pm_rotate_x(pm, tip);
                if (L2) {
                    const float n[3] = { 0.0f, 0.0f, 1.0f }, nb[3] = { 0.0f, 0.0f, -1.0f };
                    const float a[3] = { 0.0f, -0.03f, 0.0f }, b[3] = { 0.5f * W, mid, 0.0f }, c[3] = { 0.0f, H, 0.0f }, d[3] = { -0.5f * W, mid, 0.0f };
                    const uint32_t va = pm_vert(pm, a, n, 0.0f, 0.0f), vb = pm_vert(pm, b, n, 0.5f * W, mid), vc = pm_vert(pm, c, n, 0.0f, H), vd = pm_vert(pm, d, n, -0.5f * W, mid);
                    pm_quad(pm, va, vb, vc, vd);
                    const uint32_t wa = pm_vert(pm, a, nb, 0.0f, 0.0f), wb = pm_vert(pm, b, nb, 0.5f * W, mid), wc = pm_vert(pm, c, nb, 0.0f, H), wd = pm_vert(pm, d, nb, -0.5f * W, mid);
                    pm_quad(pm, wa, wd, wc, wb);
                } else {
                    /* a kite: its foot 3 cm down in the mortar, widest a third of the way up, its edges ground to a bevel (a
                     * narrower kite on each face: the shading catches the bevels as the photo's bright rims) */
                    const float K[4][2] = { { 0.0f, -0.03f }, { 0.5f * W, mid }, { 0.0f, H }, { -0.5f * W, mid } };
                    if (L1) pm_extrude(pm, K, 4, -0.5f * T, 0.5f * T);
                    else {
                        /* its faces a smaller kite each side, bevels from them out to the sharp rim at z 0 */
                        const float in = 0.012f, K2[4][2] = { { 0.0f, -0.03f + in }, { 0.5f * W - in, mid }, { 0.0f, H - 1.6f * in }, { -0.5f * W + in, mid } };
                        /* each face a fan from the kite's incentre (a kite has an incircle: the fan's lines are its corners'
                         * bisectors), each triangle's v the distance in from its own edge, which is so the nearest edge: 0 on
                         * the edge, the incircle's radius at the centre; u across the plate. The shader cuts the photo's
                         * frame, its inner bevel and the grooved recess from them (part 2; the user, 2026-12-08) */
                        const float xw = K2[1][0], y0 = K2[0][1], ym = K2[1][1], yt = K2[2][1];
                        const float L01 = sqrtf(xw * xw + (ym - y0) * (ym - y0)), L12 = sqrtf(xw * xw + (yt - ym) * (yt - ym));
                        const float yc = (y0 * L12 + yt * L01) / (L01 + L12), rin = xw * (yc - y0) / L01;
                        pm->part = 2;
                        for (int sd = 0; sd < 2; ++sd) {
                            const float zf = sd ? 0.5f * T : -0.5f * T, nf[3] = { 0.0f, 0.0f, sd ? 1.0f : -1.0f };
                            const float pc[3] = { 0.0f, yc, zf };
                            for (int e = 0; e < 4; ++e) {
                                const int f = (e + 1) & 3;
                                const float pa[3] = { K2[e][0], K2[e][1], zf }, pb[3] = { K2[f][0], K2[f][1], zf };
                                pm_tri(pm, pm_vert(pm, pa, nf, K2[e][0], 0.0f), pm_vert(pm, pb, nf, K2[f][0], 0.0f), pm_vert(pm, pc, nf, 0.0f, rin));
                            }
                        }
                        pm->part = 0;
                        for (int s = 0; s < 2; ++s)
                            for (int e = 0; e < 4; ++e) {
                                const int f = (e + 1) & 3;
                                const float zf = s ? 0.5f * T : -0.5f * T;
                                const float a[3] = { K2[e][0], K2[e][1], zf }, b[3] = { K2[f][0], K2[f][1], zf };
                                const float c[3] = { K[f][0], K[f][1], 0.0f }, d[3] = { K[e][0], K[e][1], 0.0f };
                                const float ox = 0.5f * (K[e][0] + K[f][0] - K2[e][0] - K2[f][0]), oy = 0.5f * (K[e][1] + K[f][1] - K2[e][1] - K2[f][1]);
                                const float ol = sqrtf(ox * ox + oy * oy) + 1e-6f;
                                float n[3] = { ox / ol, oy / ol, s ? 0.8f : -0.8f };
                                const float nl = sqrtf(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
                                n[0] /= nl; n[1] /= nl; n[2] /= nl;
                                const uint32_t va = pm_vert(pm, a, n, a[0], a[1]), vb = pm_vert(pm, b, n, b[0], b[1]);
                                const uint32_t vc = pm_vert(pm, c, n, c[0], c[1]), vd = pm_vert(pm, d, n, d[0], d[1]);
                                pm_quad(pm, va, vb, vc, vd);
                            }
                    }
                }
                pm_pop(pm);
            }
        }
    }
    pm_pop(pm);
    pm->part = 0;
}
void m_r_spikes(Pm *pm)   { spikes_run(pm, 13); }
void m_r_spikes_8(Pm *pm) { spikes_run(pm, 8); }
void m_r_spikes_4(Pm *pm) { spikes_run(pm, 4); }
void m_r_spikes_2(Pm *pm) { spikes_run(pm, 2); }
void m_r_spikes_1(Pm *pm) { spikes_run(pm, 1); }

/* ------------------------------------------------------------ gate leaves --- */

/* HM7b1c: China's and Korea's plank leaf (a gatehouse's pair, a yard door to the lane; x 0..1 and y 0..1 stretched, centred
 * on z 0, its hinge at x 0): boards in the door's paint (the unit's door colour, PMAT_HDOOR: China's red), rows of iron studs
 * and a ring handle by the meeting edge, the same on both faces (so a pair's leaves, hung from either end, read alike). As
 * house.glsl's pattern 4 drew the shell's shut leaves. */
void m_r_gate_plank(Pm *pm) {
    quiet(pm);
    pm_mat(pm, PMAT_HDOOR);
    const int nb = L2 ? 1 : L1 ? 4 : 7;
    const float bw = 1.0f / (float)nb;
    for (int k = 0; k < nb; ++k)
        bx(pm, bw * (float)k + (L2 ? 0.0f : 0.004f), 0.0f, -0.03f, bw * (float)(k + 1) - (L2 ? 0.0f : 0.004f), 1.0f, 0.03f, L0 ? 0.003f : 0.0f);
    if (L2) return;
    pm_mat(pm, PMAT_HIRON);
    const int rows = L0 ? 7 : 4, cols = L0 ? 3 : 2;
    for (int s = 0; s < 2; ++s) {
        const float z0 = s ? 0.03f : -0.042f, z1 = s ? 0.042f : -0.03f;
        for (int r = 0; r < rows; ++r)
            for (int c = 0; c < cols; ++c) {
                const float x = 0.2f + 0.6f * (float)c / (float)(cols - 1), y = 0.12f + 0.78f * (float)r / (float)(rows - 1);
                bx(pm, x - 0.014f, y - 0.008f, z0, x + 0.014f, y + 0.008f, z1, 0.0f);
            }
        /* the ring handle on its boss, by the meeting edge, under the middle row */
        const float rx = 0.86f, ry = 0.52f, zo = s ? 0.042f : -0.058f, zi = s ? 0.058f : -0.042f;
        bx(pm, rx - 0.02f, ry - 0.012f, s ? 0.03f : -0.046f, rx + 0.02f, ry + 0.012f, s ? 0.046f : -0.03f, 0.0f);
        if (L0) {
            bx(pm, rx - 0.035f, ry - 0.045f, zo, rx - 0.025f, ry - 0.005f, zi, 0.0f);
            bx(pm, rx + 0.025f, ry - 0.045f, zo, rx + 0.035f, ry - 0.005f, zi, 0.0f);
            bx(pm, rx - 0.035f, ry - 0.05f, zo, rx + 0.035f, ry - 0.045f, zi, 0.0f);
        }
    }
}

/* HM7b1c: a leaf of Britain's gated lane entries (x 0..1 stretched to the leaf, its hinge at x 0; y in metres; centred on
 * z 0; the HM7b board's Salford photo, back_uk_2.jpg, as yards.c drew it before): flat rails low, middle and high, stiles,
 * round bars every 12 cm or so from the low rail to 2 m, a tapering spike over the top rail on each. */
void m_r_gate_lane(Pm *pm) {
    quiet(pm);
    pm_mat(pm, PMAT_HIRON);
    static const float RAIL[3][2] = { { 0.08f, 0.13f }, { 0.95f, 1.0f }, { 1.80f, 1.85f } };
    const float st = 0.03f;   /* the stiles (of the leaf's length) */
    for (int r = 0; r < 3; ++r) bx(pm, 0.0f, RAIL[r][0], -0.025f, 1.0f, RAIL[r][1], 0.025f, 0.0f);
    bx(pm, 0.0f, 0.08f, -0.025f, st, 1.85f, 0.025f, 0.0f);
    bx(pm, 1.0f - st, 0.08f, -0.025f, 1.0f, 1.85f, 0.025f, 0.0f);
    const int nb = L2 ? 5 : 10;
    for (int k = 1; k <= nb; ++k) {
        const float x = st + (1.0f - 2.0f * st) * (float)k / (float)(nb + 1);
        bx(pm, x - 0.007f, 0.13f, -0.009f, x + 0.007f, 2.0f, 0.009f, 0.0f);
        if (!L2) bx(pm, x - 0.004f, 2.0f, -0.005f, x + 0.004f, 2.07f, 0.005f, 0.0f);
    }
}
