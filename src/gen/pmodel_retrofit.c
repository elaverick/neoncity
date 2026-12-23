#include "pmodel_retrofit.h"
#include "mathlib.h"
#include "models.h"
#include <math.h>
#include <string.h>

/* ===========================================================================
 * The houses' shared retrofit kit (residential roadmap HM5c1): see
 * pmodel_retrofit.h for the frames, and the concept sheets in
 * docs/reference/international-residential for what each piece answers.
 *
 *   roof        solar panels and rows, canopy posts and beams, downlights,
 *               LED strips, tanks (plastic, steel), stands, aerials
 *   services    copper and steel pipes, elbows, a valve, clips, meters
 *   screens     breeze blocks (diamonds, rings), railings, gates, razor wire
 *   lights      lanterns, bulkheads
 *   plants      pots, a palm, troughs, vines, trailing plants
 *   assemblies  what places them (pmodel_retrofit.h)
 * ========================================================================= */

#define L0 (pm->lod == PM_LOD0)
#define L1 (pm->lod == PM_LOD1)
#define L2 (pm->lod == PM_LOD2)
#define HALF_PI 1.5707963f

/* ---------------------------------------------------------------- helpers --- */
/* the retrofit kit keeps no support loops either (pmodel_house.c's quiet) */
static void quiet(Pm *pm) { pm->support = 0.0f; pm->maxlen = 0.0f; }
static int segs(const Pm *pm, int base, int lo) { return pm_segs(pm, base, lo); }
static void bx(Pm *pm, float x0, float y0, float z0, float x1, float y1, float z1, float bevel) {
    const float c[3] = { 0.5f * (x0 + x1), 0.5f * (y0 + y1), 0.5f * (z0 + z1) };
    const float h[3] = { 0.5f * fabsf(x1 - x0), 0.5f * fabsf(y1 - y0), 0.5f * fabsf(z1 - z0) };
    pm_bbox(pm, c, h, L2 ? 0.0f : bevel, 1);
}
/* a cylinder along x (x0..x1) or z through (y, z) or (x, y) */
static void cyl_x(Pm *pm, float x0, float x1, float y, float z, float r, int s) {
    pm_push(pm); pm_translate(pm, 0.0f, y, z); pm_rotate_z(pm, -HALF_PI); pm_cyl(pm, x0, x1, r, s); pm_pop(pm);
}
static void cyl_z(Pm *pm, float z0, float z1, float x, float y, float r, int s) {
    pm_push(pm); pm_translate(pm, x, y, 0.0f); pm_rotate_x(pm, HALF_PI); pm_cyl(pm, z0, z1, r, s); pm_pop(pm);
}
static void cyl_y(Pm *pm, float y0, float y1, float x, float z, float r, int s) {
    pm_push(pm); pm_translate(pm, x, 0.0f, z); pm_cyl(pm, y0, y1, r, s); pm_pop(pm);
}
static void beam(Pm *pm, float ax, float ay, float az, float bxx, float by, float bz, float w, float h, const float *up) {
    const float a[3] = { ax, ay, az }, b[3] = { bxx, by, bz };
    pm_beam(pm, a, b, w, h, 0.0f, up);
}
/* a closed frustum of a square standing on y0: half side a at y0 to b at y1 */
static void frustum(Pm *pm, float y0, float y1, float a, float b, int s) {
    PmProf p[4] = { { 0, y0, 0 }, { a, y0, 1 }, { b, y1, 1 }, { 0, y1, 0 } };
    pm_push(pm); pm_rotate_y(pm, 0.7853982f);   /* the lathe's four segments as a square's sides */
    pm_lathe(pm, p, 4, s, 0, 0);
    pm_pop(pm);
}
/* ------------------------------------------------------------------- roof --- */
/* A panel in its aluminium frame, its middle at (cx, 0, 0): clamps to its feet, the cells under the glass. The
 * sheets' panels are framed black glass in a grid of cells (house.glsl draws the cells over HPOLY's metres). */
static void panel(Pm *pm, float cx) {
    const float hw = 0.5f * HR_PANEL_W, hl = 0.5f * HR_PANEL_L, t = HR_PANEL_H;
    if (L2) { pm_mat(pm, PMAT_HSOLAR); bx(pm, cx - hw, t - 0.04f, -hl, cx + hw, t, hl, 0.0f); return; }
    pm_mat(pm, PMAT_HGALV);
    for (int k = 0; k < 4; ++k) {   /* clamps and feet to the rails under it */
        const float x = cx + (k & 1 ? 0.38f : -0.38f), z = k & 2 ? 0.55f : -0.55f;
        bx(pm, x - 0.025f, 0.0f, z - 0.03f, x + 0.025f, t - 0.035f, z + 0.03f, 0.0f);
    }
    const float f = 0.035f;
    bx(pm, cx - hw, t - 0.04f, -hl, cx + hw, t, -hl + f, 0.003f);
    bx(pm, cx - hw, t - 0.04f, hl - f, cx + hw, t, hl, 0.003f);
    bx(pm, cx - hw, t - 0.04f, -hl + f, cx - hw + f, t, hl - f, 0.003f);
    bx(pm, cx + hw - f, t - 0.04f, -hl + f, cx + hw, t, hl - f, 0.003f);
    pm_mat(pm, PMAT_HSOLAR);
    bx(pm, cx - hw + f, t - 0.036f, -hl + f, cx + hw - f, t - 0.006f, hl - f, 0.0f);
}
void m_r_solar_panel(Pm *pm) { quiet(pm); panel(pm, 0.0f); }
void m_r_solar_row(Pm *pm) {
    quiet(pm);
    for (int k = 0; k < HR_ROW_N; ++k) panel(pm, (k - 0.5f * (HR_ROW_N - 1)) * (HR_PANEL_W + 0.02f));
    if (!L2) {   /* the two rails under the row */
        pm_mat(pm, PMAT_HGALV);
        const float half = 0.5f * HR_ROW_N * (HR_PANEL_W + 0.02f);
        for (int k = 0; k < 2; ++k) { const float z = k ? 0.55f : -0.55f; bx(pm, -half, 0.0f, z - 0.02f, half, 0.04f, z + 0.02f, 0.0f); }
    }
}

/* A canopy's post: an 80 mm square hollow section on a bolted base plate (stretched to its height). */
void m_r_frame_post(Pm *pm) {
    quiet(pm);
    pm_mat(pm, PMAT_HGALV);
    const float h = 0.5f * HR_POST;
    bx(pm, -h, 0.0f, -h, h, 1.0f, h, 0.004f);
    if (!L2) bx(pm, -0.08f, 0.0f, -0.08f, 0.08f, 0.012f, 0.08f, 0.0f);
    if (L0) for (int k = 0; k < 4; ++k) cyl_y(pm, 0.012f, 0.03f, k & 1 ? 0.055f : -0.055f, k & 2 ? 0.055f : -0.055f, 0.008f, 6);
}
/* A canopy's beam: a 140 x 60 mm rectangular hollow section along x, its top on y 0. */
void m_r_frame_beam(Pm *pm) {
    quiet(pm);
    pm_mat(pm, PMAT_HGALV);
    bx(pm, 0.0f, -HR_BEAM_H, -0.03f, 1.0f, 0.0f, 0.03f, 0.004f);
}
/* A downlight under a beam or a slab: a shallow can and its warm lens. */
void m_r_downlight(Pm *pm) {
    quiet(pm);
    pm_mat(pm, PMAT_HGALV);
    PmProf b[5] = { { 0, -0.03f, 0 }, { 0.05f, -0.03f, 1 }, { 0.058f, -0.024f, 0 }, { 0.058f, 0.0f, 1 }, { 0, 0.0f, 0 } };
    pm_lathe(pm, b, 5, segs(pm, 14, 6), 0, 0);
    pm_mat(pm, PMAT_HLED);
    PmProf g[4] = { { 0, -0.036f, 0 }, { 0.042f, -0.036f, 1 }, { 0.042f, -0.028f, 1 }, { 0, -0.028f, 0 } };
    pm_lathe(pm, g, 4, segs(pm, 14, 6), 0, 0);
}
/* An LED strip: an aluminium channel along x, its opal diffuser underneath. */
void m_r_led_strip(Pm *pm) {
    quiet(pm);
    pm_mat(pm, PMAT_HGALV);
    bx(pm, 0.0f, -0.014f, -0.0125f, 1.0f, 0.0f, 0.0125f, 0.0f);
    pm_mat(pm, PMAT_HLED);
    bx(pm, 0.0f, -0.019f, -0.009f, 1.0f, -0.012f, 0.009f, 0.0f);
}

/* A black 1000 litre tank (the sheets' rotomoulded ones, on every roof from Lagos to Delhi to Leeds): a ribbed drum,
 * a shoulder, its screw lid, the outlet's and the overflow's fittings. */
void m_r_tank_poly(Pm *pm) {
    quiet(pm);
    pm_mat(pm, PMAT_HPOLY);
    const float R = 0.5f * HR_TANK_D;
    if (L2) {
        PmProf p[5] = { { 0, 0, 0 }, { R, 0, 1 }, { R, 1.06f, 0 }, { 0.3f, 1.2f, 0 }, { 0, 1.24f, 0 } };
        pm_lathe(pm, p, 5, 8, 0, 0);
        return;
    }
    PmProf p[32];
    int n = 0;
    p[n++] = (PmProf){ 0, 0, 0 };
    p[n++] = (PmProf){ R - 0.04f, 0, 1 };
    p[n++] = (PmProf){ R, 0.04f, 0 };
    for (int k = 0; k < 4; ++k) {   /* the ribs: a groove every ~0.24 m */
        const float y = 0.17f + 0.24f * (float)k;
        if (L0) { p[n++] = (PmProf){ R, y, 0 }; p[n++] = (PmProf){ R - 0.025f, y + 0.025f, 0 }; p[n++] = (PmProf){ R, y + 0.05f, 0 }; }
        else if (k == 1 || k == 3) { p[n++] = (PmProf){ R, y, 0 }; p[n++] = (PmProf){ R - 0.02f, y + 0.025f, 0 }; p[n++] = (PmProf){ R, y + 0.05f, 0 }; }
    }
    p[n++] = (PmProf){ R, 1.05f, 0 };
    p[n++] = (PmProf){ R - 0.07f, 1.14f, 0 };
    p[n++] = (PmProf){ 0.30f, 1.19f, 0 };
    p[n++] = (PmProf){ 0.20f, 1.205f, 1 };
    p[n++] = (PmProf){ 0.20f, 1.25f, 1 };   /* the lid */
    p[n++] = (PmProf){ 0.17f, 1.265f, 0 };
    p[n++] = (PmProf){ 0, 1.27f, 0 };
    pm_lathe(pm, p, n, segs(pm, 22, 10), 0, 0);
    pm_mat(pm, PMAT_HGALV);   /* the outlet low on its side, the overflow high on the other */
    cyl_z(pm, R - 0.05f, R + 0.09f, 0.0f, 0.12f, 0.03f, segs(pm, 10, 6));
    cyl_z(pm, -R - 0.07f, -R + 0.05f, 0.0f, 1.0f, 0.022f, segs(pm, 10, 6));
}
/* A steel tank: an upright stainless drum with two bands on four short legs, a conical top and its vent. */
void m_r_tank_steel(Pm *pm) {
    quiet(pm);
    pm_mat(pm, PMAT_HGALV);
    const float R = 0.5f * HR_STEEL_D;
    for (int k = 0; k < 4; ++k) {
        const float x = (k & 1 ? 1.0f : -1.0f) * 0.62f * R, z = (k & 2 ? 1.0f : -1.0f) * 0.62f * R;
        bx(pm, x - 0.03f, 0.0f, z - 0.03f, x + 0.03f, 0.32f, z + 0.03f, 0.0f);
    }
    PmProf p[16];
    int n = 0;
    p[n++] = (PmProf){ 0, 0.28f, 0 };
    p[n++] = (PmProf){ R, 0.28f, 1 };
    if (!L2) {
        p[n++] = (PmProf){ R, 0.62f, 0 }; p[n++] = (PmProf){ R + 0.015f, 0.64f, 1 }; p[n++] = (PmProf){ R + 0.015f, 0.68f, 1 }; p[n++] = (PmProf){ R, 0.70f, 0 };
        p[n++] = (PmProf){ R, 1.04f, 0 }; p[n++] = (PmProf){ R + 0.015f, 1.06f, 1 }; p[n++] = (PmProf){ R + 0.015f, 1.10f, 1 }; p[n++] = (PmProf){ R, 1.12f, 0 };
    }
    p[n++] = (PmProf){ R, 1.36f, 1 };
    p[n++] = (PmProf){ 0.10f, 1.48f, 1 };
    p[n++] = (PmProf){ 0.10f, 1.52f, 1 };
    p[n++] = (PmProf){ 0.06f, HR_STEEL_H, 0 };
    p[n++] = (PmProf){ 0, HR_STEEL_H, 0 };
    pm_lathe(pm, p, n, segs(pm, 22, 10), 0, 0);
    if (!L2) cyl_z(pm, R - 0.05f, R + 0.1f, 0.0f, 0.38f, 0.025f, segs(pm, 10, 6));
}
/* One bay of a tank stand: four angle legs, a ring of angles round its head, X braces of flat bar on each face. */
void m_r_stand_bay(Pm *pm) {
    quiet(pm);
    pm_mat(pm, PMAT_HGALV);
    const float h = 0.5f * HR_STAND_W, H = HR_STAND_BAY, a = 0.05f, t = 0.006f;
    for (int k = 0; k < 4; ++k) {   /* the legs, their angles' backs to the outside */
        const float sx = k & 1 ? 1.0f : -1.0f, sz = k & 2 ? 1.0f : -1.0f, x = sx * h, z = sz * h;
        if (L2) { bx(pm, x - 0.5f * a, 0.0f, z - 0.5f * a, x + 0.5f * a, H, z + 0.5f * a, 0.0f); continue; }
        bx(pm, fminf(x, x - sx * a), 0.0f, fminf(z, z - sz * t), fmaxf(x, x - sx * a), H, fmaxf(z, z - sz * t), 0.0f);
        bx(pm, fminf(x, x - sx * t), 0.0f, fminf(z, z - sz * a), fmaxf(x, x - sx * t), H, fmaxf(z, z - sz * a), 0.0f);
    }
    /* the ring round the head */
    bx(pm, -h, H - a, -h, h, H, -h + t * 2.0f, 0.0f);
    bx(pm, -h, H - a, h - t * 2.0f, h, H, h, 0.0f);
    bx(pm, -h, H - a, -h + t * 2.0f, -h + t * 2.0f, H, h - t * 2.0f, 0.0f);
    bx(pm, h - t * 2.0f, H - a, -h + t * 2.0f, h, H, h - t * 2.0f, 0.0f);
    if (L2) return;
    /* the braces: across each face, corner to corner */
    for (int f = 0; f < 4; ++f) {
        const float up[3] = { f < 2 ? 0.0f : 1.0f, 0.0f, f < 2 ? 1.0f : 0.0f };
        for (int d = 0; d < 2; ++d) {
            const float s0 = d ? h : -h, s1 = -s0;
            if (f < 2) { const float z = f ? h - 0.004f : -h + 0.004f; beam(pm, s0, 0.04f, z, s1, H - a, z, 0.035f, 0.006f, up); }
            else       { const float x = f == 3 ? h - 0.004f : -h + 0.004f; beam(pm, x, 0.04f, s0, x, H - a, s1, 0.035f, 0.006f, up); }
        }
    }
}
/* A stand's platform: angle bearers and a deck of steel plate (what the tank stands on). */
void m_r_stand_top(Pm *pm) {
    quiet(pm);
    pm_mat(pm, PMAT_HGALV);
    const float h = 0.5f * HR_STAND_W + 0.08f;
    bx(pm, -h, HR_STAND_TOP - 0.012f, -h, h, HR_STAND_TOP, h, 0.0f);
    if (L2) return;
    for (int k = 0; k < 3; ++k) { const float z = (k - 1) * (h - 0.05f); bx(pm, -h, 0.0f, z - 0.03f, h, HR_STAND_TOP - 0.012f, z + 0.03f, 0.0f); }
    bx(pm, -h, HR_STAND_TOP, -h, h, HR_STAND_TOP + 0.04f, -h + 0.008f, 0.0f);   /* an upstand on two sides */
    bx(pm, -h, HR_STAND_TOP, h - 0.008f, h, HR_STAND_TOP + 0.04f, h, 0.0f);
}

/* An aerial on its mast: a Yagi on a boom at the top (eight directors and a reflector), the mast in a bracket. */
void m_r_aerial_yagi(Pm *pm) {
    quiet(pm);
    pm_mat(pm, PMAT_HGALV);
    const float H = HR_AERIAL_H;
    bx(pm, -0.06f, 0.0f, -0.06f, 0.06f, 0.012f, 0.06f, 0.0f);
    cyl_y(pm, 0.0f, H, 0.0f, 0.0f, 0.021f, segs(pm, 8, 5));
    const float y = H - 0.15f;
    cyl_x(pm, -0.45f, 0.75f, y, 0.0f, 0.011f, segs(pm, 6, 4));
    if (L2) return;
    bx(pm, -0.05f, y - 0.04f, -0.035f, 0.05f, y + 0.04f, 0.035f, 0.0f);   /* the clamp */
    const int n = L0 ? 8 : 4;
    for (int k = 0; k < n; ++k) {
        const float x = -0.35f + 1.05f * (float)k / (float)(n - 1), half = 0.2f - 0.07f * (float)k / (float)(n - 1);
        cyl_z(pm, -half, half, x, y, 0.004f, L0 ? 5 : 4);
    }
    /* the reflector: a short rack at the back */
    for (int k = 0; k < 2; ++k) cyl_y(pm, y - 0.18f, y + 0.18f, -0.43f, k ? 0.12f : -0.12f, 0.004f, 4);
    cyl_z(pm, -0.14f, 0.14f, -0.43f, y, 0.006f, 4);
}
/* The old cross aerial the sheets put on chimneys: a mast with two cross bars and spikes up from their ends. */
void m_r_aerial_cross(Pm *pm) {
    quiet(pm);
    pm_mat(pm, PMAT_HGALV);
    const float H = HR_AERIAL_H;
    bx(pm, -0.06f, 0.0f, -0.06f, 0.06f, 0.012f, 0.06f, 0.0f);
    cyl_y(pm, 0.0f, H, 0.0f, 0.0f, 0.021f, segs(pm, 8, 5));
    const float yA = H - 0.55f, yB = H - 0.15f;
    cyl_z(pm, -0.5f, 0.5f, 0.0f, yA, 0.012f, segs(pm, 6, 4));
    cyl_z(pm, -0.34f, 0.34f, 0.0f, yB, 0.012f, segs(pm, 6, 4));
    if (L2) return;
    for (int k = 0; k < 2; ++k) {
        const float z = k ? 0.5f : -0.5f, zb = k ? 0.34f : -0.34f;
        cyl_y(pm, yA - 0.05f, yA + 0.38f, 0.0f, z, 0.006f, 5);
        cyl_y(pm, yB - 0.05f, yB + 0.3f, 0.0f, zb, 0.006f, 5);
    }
    cyl_y(pm, H, H + 0.35f, 0.0f, 0.0f, 0.007f, 5);   /* the spike over the mast */
}

/* --------------------------------------------------------------- services --- */
void m_r_pipe_cu(Pm *pm) { quiet(pm); pm_mat(pm, PMAT_HCOPPER); pm_cyl(pm, 0.0f, 1.0f, HR_PIPE_CU, segs(pm, 10, 5)); }
void m_r_pipe_fe(Pm *pm) { quiet(pm); pm_mat(pm, PMAT_HGALV); pm_cyl(pm, 0.0f, 1.0f, HR_PIPE_FE, segs(pm, 12, 6)); }
/* A quarter bend from +y round to +z, its collars (a copper fitting's sockets, a steel one's threaded ends). */
static void elbow(Pm *pm, float r, int mat) {
    pm_mat(pm, mat);
    PmPath pa;
    pm_path_init(&pa, 12);
    const int n = L0 ? 8 : L1 ? 5 : 3;
    for (int k = 0; k <= n; ++k) {
        const float a = HALF_PI * (float)k / (float)n;
        pm_path_add(&pa, 0.0f, HR_BEND * sinf(a), HR_BEND * (1.0f - cosf(a)), 0);
    }
    pm_tube(pm, &pa, r, segs(pm, 10, 5), 3);
    pm_path_free(&pa);
    if (L2) return;
    cyl_y(pm, -0.035f, 0.0f, 0.0f, 0.0f, r * 1.18f, segs(pm, 10, 5));
    cyl_z(pm, HR_BEND, HR_BEND + 0.035f, 0.0f, HR_BEND, r * 1.18f, segs(pm, 10, 5));
}
void m_r_elbow_cu(Pm *pm) { quiet(pm); elbow(pm, HR_PIPE_CU, PMAT_HCOPPER); }
void m_r_elbow_fe(Pm *pm) { quiet(pm); elbow(pm, HR_PIPE_FE, PMAT_HGALV); }
/* A gate valve on a steel riser: its body round the pipe, the bonnet and a handwheel out towards +z. */
void m_r_valve(Pm *pm) {
    quiet(pm);
    pm_mat(pm, PMAT_HCOPPER);   /* bronze */
    bx(pm, -0.055f, -0.07f, -0.055f, 0.055f, 0.07f, 0.055f, 0.008f);
    cyl_y(pm, -0.09f, 0.09f, 0.0f, 0.0f, 0.05f, segs(pm, 10, 6));
    cyl_z(pm, 0.05f, 0.13f, 0.0f, 0.0f, 0.022f, segs(pm, 8, 5));
    pm_mat(pm, PMAT_HIRON);
    pm_push(pm); pm_translate(pm, 0.0f, 0.0f, 0.14f); pm_rotate_x(pm, HALF_PI);
    pm_torus(pm, 0.06f, 0.008f, segs(pm, 14, 6), L0 ? 6 : 4);
    pm_pop(pm);
    if (!L2) { beam(pm, -0.06f, 0.0f, 0.14f, 0.06f, 0.0f, 0.14f, 0.012f, 0.008f, NULL); beam(pm, 0.0f, -0.06f, 0.14f, 0.0f, 0.06f, 0.14f, 0.012f, 0.008f, NULL); }
}
/* A saddle clip: a band round the riser (its axis the origin's), a leg back to a plate on the wall. */
void m_r_pipe_clip(Pm *pm) {
    quiet(pm);
    pm_mat(pm, PMAT_HGALV);
    const float r = HR_PIPE_FE + 0.003f;
    PmProf b[4] = { { r, -0.015f, 1 }, { r + 0.006f, -0.015f, 1 }, { r + 0.006f, 0.015f, 1 }, { r, 0.015f, 1 } };
    PmProf c[5] = { b[0], b[1], b[2], b[3], b[0] };
    pm_lathe(pm, c, 5, segs(pm, 12, 6), 0, 0);
    bx(pm, -0.012f, -0.015f, -HR_PIPE_Z, 0.012f, 0.015f, -r, 0.0f);
    bx(pm, -0.04f, -0.02f, -HR_PIPE_Z, 0.04f, 0.02f, -HR_PIPE_Z + 0.008f, 0.0f);
}
/* HM10b1: North America's service runs (big steel pipes; scaled from HR_PIPE_FE to their own radius). A short-radius
 * bend (1.5 radii) from +y round to +z, a flanged joint at each end. */
void m_r_elbow_sr(Pm *pm) {
    quiet(pm);
    pm_mat(pm, PMAT_HGALV);
    const float r = HR_PIPE_FE, B = HR_BEND_SR;
    PmPath pa;
    pm_path_init(&pa, 12);
    const int n = L0 ? 8 : L1 ? 5 : 3;
    for (int k = 0; k <= n; ++k) {
        const float a = HALF_PI * (float)k / (float)n;
        pm_path_add(&pa, 0.0f, B * sinf(a), B * (1.0f - cosf(a)), 0);
    }
    pm_tube(pm, &pa, r, segs(pm, 12, 6), 3);
    pm_path_free(&pa);
    if (L2) return;
    cyl_y(pm, -0.012f, 0.0f, 0.0f, 0.0f, r * 1.45f, segs(pm, 12, 6));
    cyl_z(pm, B, B + 0.012f, 0.0f, B, r * 1.45f, segs(pm, 12, 6));
}
/* A flanged joint round a pipe along y (its axis the origin's): two plates and their bolts. */
void m_r_flange(Pm *pm) {
    quiet(pm);
    pm_mat(pm, PMAT_HGALV);
    const float r = HR_PIPE_FE, R = HR_FLANGE_R, t = 0.25f * r;
    cyl_y(pm, -t - 0.002f, -0.002f, 0.0f, 0.0f, R, segs(pm, 14, 8));
    cyl_y(pm, 0.002f, t + 0.002f, 0.0f, 0.0f, R, segs(pm, 14, 8));
    if (!L0) return;
    pm_mat(pm, PMAT_HIRON);
    for (int k = 0; k < 8; ++k) {
        const float a = 6.2831853f * ((float)k + 0.5f) / 8.0f, br = 0.5f * (R + r * 1.05f);
        cyl_y(pm, -t - 0.012f, t + 0.012f, br * cosf(a), br * sinf(a), 0.09f * r, 5);
    }
}
/* A pump or service cabinet on a wall (its foot's middle at the origin, out +z): a steel box on its brackets, a louvred
 * door, a drip hood, a handle. HR_CAB_* */
void m_r_cabinet(Pm *pm) {
    quiet(pm);
    pm_mat(pm, PMAT_HGALV);
    const float hw = 0.5f * HR_CAB_W, H = HR_CAB_H, D = HR_CAB_D;
    bx(pm, -hw, 0.0f, 0.0f, hw, H, D, L0 ? 0.015f : 0.0f);
    if (L2) return;
    bx(pm, -hw - 0.015f, H - 0.012f, -0.002f, hw + 0.015f, H + 0.025f, D + 0.035f, L0 ? 0.004f : 0.0f);   /* its hood */
    bx(pm, -hw + 0.03f, -0.05f, 0.0f, -hw + 0.07f, 0.0f, D - 0.04f, 0.0f);                   /* its brackets' feet */
    bx(pm, hw - 0.07f, -0.05f, 0.0f, hw - 0.03f, 0.0f, D - 0.04f, 0.0f);
    /* the door's louvres: slats canted out over a dark slot */
    pm_mat(pm, PMAT_HIRON);
    bx(pm, -hw + 0.08f, 0.12f, D - 0.004f, hw - 0.08f, 0.36f, D + 0.002f, 0.0f);
    pm_mat(pm, PMAT_HGALV);
    const int ns = L0 ? 6 : 2;
    for (int k = 0; k < ns; ++k) {
        const float y = 0.14f + 0.22f * ((float)k + 0.5f) / (float)ns;
        bx(pm, -hw + 0.08f, y - 0.008f, D, hw - 0.08f, y + 0.012f, D + 0.018f, 0.0f);
    }
    if (L0) {
        pm_mat(pm, PMAT_HIRON);
        bx(pm, hw - 0.06f, 0.42f, D, hw - 0.035f, 0.56f, D + 0.018f, 0.0f);    /* its handle */
        bx(pm, -hw + 0.03f, 0.03f, D, hw - 0.03f, 0.035f, D + 0.003f, 0.0f);   /* the door's seam */
        pm_mat(pm, PMAT_HGLASS);
        bx(pm, -0.08f, H - 0.2f, D - 0.006f, 0.08f, H - 0.1f, D + 0.004f, 0.0f);   /* a gauge's window */
    }
}
/* HM10b3b2: the plant box on the colonial's design 5's ridge (its sheet's panel 5; the lab's mock-up): a galvanised box, its
 * foot's middle at the origin, its front +z, HR_PBOX_* (its foot sits down in the ridge); its lid out over it all round, a
 * louvred panel and a door's seams on its front, a vent on its lid. */
void m_r_plant_box(Pm *pm) {
    quiet(pm);
    pm_mat(pm, PMAT_HGALV);
    const float hw = 0.5f * HR_PBOX_W, H = HR_PBOX_H, hd = 0.5f * HR_PBOX_D;
    bx(pm, -hw, 0.0f, -hd, hw, H, hd, L0 ? 0.02f : 0.0f);
    bx(pm, -hw - 0.1f, H, -hd - 0.1f, hw + 0.1f, H + 0.07f, hd + 0.1f, L0 ? 0.01f : 0.0f);   /* its lid */
    if (L2) return;
    /* the louvred panel: slats canted out over a dark slot */
    pm_mat(pm, PMAT_HIRON);
    bx(pm, -hw + 0.15f, 0.55f, hd - 0.004f, -0.1f, 1.2f, hd + 0.002f, 0.0f);
    pm_mat(pm, PMAT_HGALV);
    const int ns = L0 ? 7 : 3;
    for (int k = 0; k < ns; ++k) {
        const float y = 0.57f + 0.61f * ((float)k + 0.5f) / (float)ns;
        bx(pm, -hw + 0.15f, y - 0.012f, hd, -0.1f, y + 0.018f, hd + 0.025f, 0.0f);
    }
    bx(pm, 0.2f, H + 0.07f, -0.25f, 0.7f, H + 0.22f, 0.25f, 0.0f);   /* the vent on the lid */
    if (L0) {
        pm_mat(pm, PMAT_HIRON);
        bx(pm, 0.1f, 0.12f, hd, 0.105f, H - 0.12f, hd + 0.004f, 0.0f);          /* the door's seams */
        bx(pm, hw - 0.1f, 0.12f, hd, hw - 0.095f, H - 0.12f, hd + 0.004f, 0.0f);
        bx(pm, hw - 0.25f, 0.7f, hd, hw - 0.2f, 0.9f, hd + 0.025f, 0.0f);      /* its handle */
    }
}
/* HM10b4a: a sliding glass roof hatch (the craftsman's design 2's deck: its stair up from the attic), its middle on the deck at
 * the origin, HR_HATCH_W across (x) by HR_HATCH_L (z): a galvanised kerb, the glass lid in its aluminium frame on it, a
 * handle, and the two rails the lid slides back along (+z) */
void m_r_hatch(Pm *pm) {
    quiet(pm);
    const float hw = 0.5f * HR_HATCH_W, hl = 0.5f * HR_HATCH_L, k = 0.06f, H = HR_HATCH_H;
    pm_mat(pm, PMAT_HGALV);
    if (L2) {   /* (far: the kerb whole, the lid's frame one slab, its glass on it) */
        const float f = 0.05f;
        bx(pm, -hw, 0.0f, -hl, hw, H, hl, 0.0f);
        pm_mat(pm, PMAT_HALU);
        bx(pm, -hw - 0.01f, H, -hl - 0.01f, hw + 0.01f, H + 0.04f, hl + 0.01f, 0.0f);
        pm_mat(pm, PMAT_HGLASS);
        bx(pm, -hw + f, H + 0.04f, -hl + f, hw - f, H + 0.05f, hl - f, 0.0f);
        return;
    }
    bx(pm, -hw, 0.0f, -hl, hw, H, -hl + k, 0.0f);
    bx(pm, -hw, 0.0f, hl - k, hw, H, hl, 0.0f);
    bx(pm, -hw, 0.0f, -hl + k, -hw + k, H, hl - k, 0.0f);
    bx(pm, hw - k, 0.0f, -hl + k, hw, H, hl - k, 0.0f);
    for (int s = 0; s < 2; ++s) {   /* the rails, on past the kerb's back */
        const float x = s ? hw + 0.03f : -hw - 0.06f;
        bx(pm, x, 0.0f, -hl + 0.1f, x + 0.03f, H - 0.04f, hl + HR_HATCH_L - 0.1f, 0.0f);
    }
    pm_mat(pm, PMAT_HALU);
    const float f = 0.05f, y0 = H, y1 = H + 0.05f;
    bx(pm, -hw - 0.01f, y0, -hl - 0.01f, hw + 0.01f, y1, -hl + f, 0.0f);
    bx(pm, -hw - 0.01f, y0, hl - f, hw + 0.01f, y1, hl + 0.01f, 0.0f);
    bx(pm, -hw - 0.01f, y0, -hl + f, -hw + f, y1, hl - f, 0.0f);
    bx(pm, hw - f, y0, -hl + f, hw + 0.01f, y1, hl - f, 0.0f);
    if (L0) bx(pm, -0.12f, y1, -hl + 0.01f, 0.12f, y1 + 0.03f, -hl + 0.04f, 0.0f);   /* its handle */
    pm_mat(pm, PMAT_HGLASS);
    bx(pm, -hw + f, y0 + 0.015f, -hl + f, hw - f, y1 - 0.01f, hl - f, 0.0f);
}
/* HM10b3b3: a pane of frosted glass (the colonial's design 6's canopies: its mock-up's): the unit square in y and z from the
 * origin, thin in x, for a frame whose y and z are its edges (home_character.c hc_push_yzn); unlit */
void m_r_pane(Pm *pm) {
    quiet(pm);
    pm_mat(pm, PMAT_HFROST);
    pm->part = 0;
    bx(pm, -0.006f, 0.0f, 0.0f, 0.006f, 1.0f, 1.0f, 0.0f);
}
/* A junction box on a wall (its foot's middle at the origin, out +z): a cast box, its lid, a gland under it. HR_JBOX_* */
void m_r_jbox(Pm *pm) {
    quiet(pm);
    pm_mat(pm, PMAT_HGALV);
    const float hw = 0.5f * HR_JBOX_W, H = HR_JBOX_H, D = HR_JBOX_D;
    bx(pm, -hw, 0.0f, 0.0f, hw, H, D, L0 ? 0.01f : 0.0f);
    if (L2) return;
    bx(pm, -hw - 0.008f, 0.01f, D - 0.004f, hw + 0.008f, H - 0.01f, D + 0.012f, 0.0f);
    cyl_y(pm, -0.06f, 0.0f, 0.0f, 0.5f * D, 0.022f, segs(pm, 7, 5));
}
/* An electricity meter's cabinet: a grey steel box, a window over the dial, a latch; a conduit up from its top. */
void m_r_meter(Pm *pm) {
    quiet(pm);
    pm_mat(pm, PMAT_HGALV);
    const float hw = 0.5f * HR_METER_W, H = HR_METER_H, D = 0.16f;
    bx(pm, -hw, 0.0f, 0.0f, hw, H, D, 0.012f);
    if (!L2) {
        bx(pm, -hw - 0.006f, H - 0.01f, -0.002f, hw + 0.006f, H + 0.02f, D + 0.02f, 0.004f);   /* its drip hood */
        cyl_y(pm, H, H + 0.25f, 0.0f, 0.05f, 0.014f, segs(pm, 8, 4));
        cyl_y(pm, -0.2f, 0.0f, -0.08f, 0.05f, 0.018f, segs(pm, 8, 4));
        pm_mat(pm, PMAT_HGLASS);
        bx(pm, -0.09f, H - 0.21f, D - 0.01f, 0.09f, H - 0.09f, D + 0.006f, 0.0f);
    }
    if (L0) { pm_mat(pm, PMAT_HIRON); bx(pm, hw - 0.05f, 0.18f, D, hw - 0.025f, 0.26f, D + 0.012f, 0.0f); }
}

/* ---------------------------------------------------------------- screens --- */
/* Breeze-block panels: three blocks by three, their webs a grid of 35 mm, a pattern in each block. */
void m_r_breeze_diamond(Pm *pm) {
    quiet(pm);
    pm_mat(pm, PMAT_HBREEZE);
    const float B = HR_BREEZE, b = B / 3.0f, t = 0.5f * HR_BREEZE_T, w = 0.0175f;
    for (int k = 0; k <= 3; ++k) {
        const float y0 = k == 0 ? 0.0f : k == 3 ? B - 2.0f * w : b * (float)k - w, y1 = k == 0 ? 2.0f * w : k == 3 ? B : b * (float)k + w;
        bx(pm, 0.0f, y0, -t, B, y1, t, 0.0f);
    }
    for (int k = 0; k <= 3; ++k) {
        const float x0 = k == 0 ? 0.0f : k == 3 ? B - 2.0f * w : b * (float)k - w, x1 = k == 0 ? 2.0f * w : k == 3 ? B : b * (float)k + w;
        for (int j = 0; j < 3; ++j) bx(pm, x0, b * (float)j + w, -t, x1, b * (float)(j + 1) - w, t, 0.0f);
    }
    if (L2) return;
    const float up[3] = { 0.0f, 0.0f, 1.0f };
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 3; ++j) {
            const float cx = b * ((float)i + 0.5f), cy = b * ((float)j + 0.5f), r = 0.5f * b - w * 0.5f;
            /* a diamond from the middles of the block's sides */
            beam(pm, cx - r, cy, 0.0f, cx, cy + r, 0.0f, 0.03f, 2.0f * t * 0.9f, up);
            beam(pm, cx, cy + r, 0.0f, cx + r, cy, 0.0f, 0.03f, 2.0f * t * 0.9f, up);
            beam(pm, cx + r, cy, 0.0f, cx, cy - r, 0.0f, 0.03f, 2.0f * t * 0.9f, up);
            beam(pm, cx, cy - r, 0.0f, cx - r, cy, 0.0f, 0.03f, 2.0f * t * 0.9f, up);
            if (L0) bx(pm, cx - 0.025f, cy - 0.025f, -t * 0.9f, cx + 0.025f, cy + 0.025f, t * 0.9f, 0.0f);   /* the boss */
        }
}
/* HM10: the solid towers' block (colonial 2, craftsman 3, triple-decker 4 and 6: chunky pierced block that reads from the
 * street): two blocks of 0.5 m by two (a panel narrow enough for the triple-decker's strip), webs 70 mm, 0.2 m deep; in each a cross pierced through it, its four corners
 * solid (the classic cross block). Its faces at z -0.1..0.1. */
void m_r_breeze_tower(Pm *pm) {
    quiet(pm);
    pm_mat(pm, PMAT_HBREEZE);
    const int N = 2;
    const float B = HR_BREEZE_TW, b = B / (float)N, t = 0.5f * HR_BREEZE_TW_T, w = 0.035f;
    for (int k = 0; k <= N; ++k) {
        const float y0 = k == 0 ? 0.0f : k == N ? B - 2.0f * w : b * (float)k - w, y1 = k == 0 ? 2.0f * w : k == N ? B : b * (float)k + w;
        bx(pm, 0.0f, y0, -t, B, y1, t, 0.0f);
    }
    for (int k = 0; k <= N; ++k) {
        const float x0 = k == 0 ? 0.0f : k == N ? B - 2.0f * w : b * (float)k - w, x1 = k == 0 ? 2.0f * w : k == N ? B : b * (float)k + w;
        for (int j = 0; j < N; ++j) bx(pm, x0, b * (float)j + w, -t, x1, b * (float)(j + 1) - w, t, 0.0f);
    }
    /* each block's four corners (its cross's arms 0.15 m wide between them), set 15 mm back from the webs' face */
    const float c = 0.5f * (b - 2.0f * w - 0.15f), tc = t - 0.015f;
    for (int i = 0; i < N; ++i)
        for (int j = 0; j < N; ++j) {
            const float ax = b * (float)i + w, ay = b * (float)j + w, bxx = b * (float)(i + 1) - w, byy = b * (float)(j + 1) - w;
            bx(pm, ax, ay, -tc, ax + c, ay + c, tc, 0.0f);
            bx(pm, bxx - c, ay, -tc, bxx, ay + c, tc, 0.0f);
            bx(pm, ax, byy - c, -tc, ax + c, byy, tc, 0.0f);
            bx(pm, bxx - c, byy - c, -tc, bxx, byy, tc, 0.0f);
        }
}
/* HM10b4b: the craftsman's X block (its sheet's panels 3 and 5: the raked wall's lattice, the bay's band): the tower block's
 * webs (two blocks of 0.5 m by two, 70 mm, 0.2 m deep); in each block an X from corner to corner, its arms 80 mm wide and
 * 15 mm back from the webs' face, a square boss where they cross. Far: the webs and the arms. Its faces at z -0.1..0.1. */
void m_r_breeze_x(Pm *pm) {
    quiet(pm);
    pm_mat(pm, PMAT_HBREEZE);
    const int N = 2;
    const float B = HR_BREEZE_TW, b = B / (float)N, t = 0.5f * HR_BREEZE_TW_T, w = 0.035f;
    for (int k = 0; k <= N; ++k) {
        const float y0 = k == 0 ? 0.0f : k == N ? B - 2.0f * w : b * (float)k - w, y1 = k == 0 ? 2.0f * w : k == N ? B : b * (float)k + w;
        bx(pm, 0.0f, y0, -t, B, y1, t, 0.0f);
    }
    for (int k = 0; k <= N; ++k) {
        const float x0 = k == 0 ? 0.0f : k == N ? B - 2.0f * w : b * (float)k - w, x1 = k == 0 ? 2.0f * w : k == N ? B : b * (float)k + w;
        for (int j = 0; j < N; ++j) bx(pm, x0, b * (float)j + w, -t, x1, b * (float)(j + 1) - w, t, 0.0f);
    }
    const float up[3] = { 0.0f, 0.0f, 1.0f }, tc = 2.0f * (t - 0.015f), a = 0.08f;
    for (int i = 0; i < N; ++i)
        for (int j = 0; j < N; ++j) {
            /* (the arms from the cell's corners, each in from the webs by half its width along the diagonal) */
            const float x0 = b * (float)i + w, y0 = b * (float)j + w, x1 = b * (float)(i + 1) - w, y1 = b * (float)(j + 1) - w, e = 0.5f * a * 0.7071f;
            beam(pm, x0 + e, y0 + e, 0.0f, x1 - e, y1 - e, 0.0f, a, tc, up);
            beam(pm, x0 + e, y1 - e, 0.0f, x1 - e, y0 + e, 0.0f, a, tc, up);
            if (!L2) { const float cx = 0.5f * (x0 + x1), cy = 0.5f * (y0 + y1); bx(pm, cx - 0.055f, cy - 0.055f, -t + 0.01f, cx + 0.055f, cy + 0.055f, t - 0.01f, 0.0f); }
        }
}
/* HM10b3a: the colonial's breeze tower's block (its sheet's panel 2: an ornamented rosette in each square cell): the tower
 * block's webs (two blocks of 0.5 m by two, 70 mm, 0.2 m deep); in each block a heavy ring (its tube 45 mm round) into the
 * webs, two spokes 30 mm wide across its diagonals, a small four-lobed flower of overlapping discs on their crossing with a
 * boss, a fillet across each corner to the ring: one casting, the light through four wide openings, the panel's lit
 * rosettes. Far: the ring an octagon, the spokes, a small square for the flower. Its faces at z -0.1..0.1. (Board round 2:
 * the first ring alone read as a plain pane; then the user's look at the mesh: the centre floated, then its gaps too
 * small for light.) */
void m_r_breeze_twring(Pm *pm) {
    quiet(pm);
    pm_mat(pm, PMAT_HBREEZE);
    const int N = 2;
    const float B = HR_BREEZE_TW, b = B / (float)N, t = 0.5f * HR_BREEZE_TW_T, w = 0.035f;
    for (int k = 0; k <= N; ++k) {
        const float y0 = k == 0 ? 0.0f : k == N ? B - 2.0f * w : b * (float)k - w, y1 = k == 0 ? 2.0f * w : k == N ? B : b * (float)k + w;
        bx(pm, 0.0f, y0, -t, B, y1, t, 0.0f);
    }
    for (int k = 0; k <= N; ++k) {
        const float x0 = k == 0 ? 0.0f : k == N ? B - 2.0f * w : b * (float)k - w, x1 = k == 0 ? 2.0f * w : k == N ? B : b * (float)k + w;
        for (int j = 0; j < N; ++j) bx(pm, x0, b * (float)j + w, -t, x1, b * (float)(j + 1) - w, t, 0.0f);
    }
    const float up[3] = { 0.0f, 0.0f, 1.0f }, tr = 0.045f;
    for (int i = 0; i < N; ++i)
        for (int j = 0; j < N; ++j) {
            const float cx = b * ((float)i + 0.5f), cy = b * ((float)j + 0.5f), q = 0.5f * b - w;   /* (q: the cell's half) */
            const float R = q - tr + 0.005f;   /* (the ring's tube into the webs a little) */
            pm_push(pm); pm_translate(pm, cx, cy, 0.0f); pm_scale(pm, 1.0f, 1.0f, t * 0.92f / tr); pm_rotate_x(pm, HALF_PI);
            pm_torus(pm, R, tr, L0 ? 16 : L1 ? 10 : 8, L0 ? 6 : L1 ? 4 : 3);
            pm_pop(pm);
            /* (far: the ring as an octagon, the flower as a diamond on its point, as the street sees the rosette: the game
             * draws this level from about 11 m, the board's captures showed plain panes without it) */
            /* (one casting: every part held to the frame. The user's look at the mesh, 2026-12-22: the far level's diamond
             * and the near levels' lobes had floated free of the ring) */
            const float ri = R - tr;   /* (the ring's inner radius) */
            /* two thin spokes across the diagonals from ring to ring, the centre held on them (the user, 2026-12-22: open
             * the gaps, the light through them) */
            const float e = 0.7071f * (ri + 0.5f * tr), sw = 0.03f;
            beam(pm, cx - e, cy - e, 0.0f, cx + e, cy + e, 0.0f, sw, 2.0f * t * 0.78f, up);
            beam(pm, cx - e, cy + e, 0.0f, cx + e, cy - e, 0.0f, sw, 2.0f * t * 0.78f, up);
            if (L2) {
                /* a small square on its corners' diagonals over the spokes' crossing: the light through four wide gaps */
                const float a = 0.44f * ri;
                bx(pm, cx - a, cy - a, -t * 0.82f, cx + a, cy + a, t * 0.82f, 0.0f);
                continue;
            }
            /* the flower: four discs on the diagonals, overlapping each other, reaching 0.62 of the way to the ring, on the
             * spokes, a boss over the middle; the light through four wide crescents between it and the ring */
            const float ld = 0.344f * ri, lr = 0.8f * ld;
            cyl_z(pm, -t * 0.86f, t * 0.86f, cx, cy, 0.6f * ld, L0 ? 8 : 6);
            for (int c = 0; c < 4; ++c) {
                const float sx = c & 1 ? 1.0f : -1.0f, sy = c & 2 ? 1.0f : -1.0f;
                cyl_z(pm, -t * 0.82f, t * 0.82f, cx + sx * ld * 0.7071f, cy + sy * ld * 0.7071f, lr, L0 ? 10 : 7);
                /* the corner's fillet out to the ring */
                beam(pm, cx + sx * q * 0.45f, cy + sy * q, 0.0f, cx + sx * q, cy + sy * q * 0.45f, 0.0f, 0.05f, 2.0f * t * 0.9f, up);
            }
        }
}
/* ------------------------------------------- the colonial's stone stack (HM10b3a) --- */
/* Design 3's plant (its sheet's panel 3 and the user's front, side and top views of it, 2026-12-22): the header tank on the
 * stone stack's cap, the horizontal vessel on the main roof by the steel tank, the evacuated-tube water heater on the
 * room's roof behind. */

/* The header tank: a low steel tank with round ends on four short feet over the stack's cap, a band round its middle, a
 * raised lid with two louvred vents, a flanged stub out of its +z side (towards +x) for the riser down to the glass room.
 * x along it, z across, feet on y 0. */
void m_r_header_tank(Pm *pm) {
    quiet(pm);
    pm_mat(pm, PMAT_HGALV);
    const float L = HR_HDR_L, D = HR_HDR_D, f = 0.07f, top = HR_HDR_H, rr = 0.16f, e = 0.14f;
    const float hx = 0.5f * L - rr, hz = 0.5f * D - rr;
    if (L2) {   /* far: a chamfered block on its feet */
        bx(pm, -0.5f * L, f, -0.5f * D, 0.5f * L, top, 0.5f * D, 0.0f);
        for (int k = 0; k < 4; ++k) {
            const float x = (k & 1 ? 1.0f : -1.0f) * (0.5f * L - 0.2f), z = (k & 2 ? 1.0f : -1.0f) * (0.5f * D - 0.17f);
            bx(pm, x - 0.035f, 0.0f, z - 0.035f, x + 0.035f, f, z + 0.035f, 0.0f);
        }
        return;
    }
    /* the body: its section round at the ends (e), turned round its plan's rounded rectangle */
    PmProf p[12];
    int n = 0;
    p[n++] = (PmProf){ 0.0f, f, 0 };
    {
        const int q = L0 ? 3 : 2;
        for (int k = 0; k <= q; ++k) { const float a = -HALF_PI + HALF_PI * (float)k / (float)q; p[n++] = (PmProf){ rr - e + e * cosf(a), f + e + e * sinf(a), 0 }; }
        for (int k = 0; k <= q; ++k) { const float a = HALF_PI * (float)k / (float)q; p[n++] = (PmProf){ rr - e + e * cosf(a), top - e + e * sinf(a), 0 }; }
    }
    p[n++] = (PmProf){ 0.0f, top, 0 };
    pm_lathe(pm, p, n, segs(pm, 16, 8), hx, hz);
    /* the feet */
    for (int k = 0; k < 4; ++k) {
        const float x = (k & 1 ? 1.0f : -1.0f) * (0.5f * L - 0.2f), z = (k & 2 ? 1.0f : -1.0f) * (0.5f * D - 0.17f);
        bx(pm, x - 0.035f, 0.0f, z - 0.035f, x + 0.035f, f + 0.02f, z + 0.035f, 0.0f);
    }
    /* the band: over its top and down both faces round x 0, a little proud of the body's section there */
    {
        float s[24][2];
        int m = 0;
        for (int k = 1; k + 1 < n; ++k) { s[m][0] = -(hz + p[k].r + 0.012f); s[m][1] = p[k].y; ++m; }   /* (up one face) */
        for (int k = n - 2; k >= 1; --k) { s[m][0] = hz + p[k].r + 0.012f; s[m][1] = p[k].y; ++m; }      /* (down the other) */
        pm_push(pm); pm_rotate_y(pm, HALF_PI); pm_extrude(pm, (const float (*)[2])s, m, -0.03f, 0.03f); pm_pop(pm);
    }
    /* the lid and its two louvred vents (HR_HDR_LID_X, _Z its half sizes; the vents HR_HDR_VENT_X out, inside 0.1 D of the
     * middle across: the pipes come in through the lid clear of them) */
    const float lx = HR_HDR_LID_X, lz = HR_HDR_LID_Z, vh = 0.09f * L, vz = 0.09f * D;
    bx(pm, -lx, top - 0.01f, -lz, lx, top + 0.035f, lz, 0.008f);
    for (int s2 = 0; s2 < 2; ++s2) {
        const float x = s2 ? HR_HDR_VENT_X : -HR_HDR_VENT_X;
        bx(pm, x - vh, top + 0.035f, -vz, x + vh, top + 0.075f, vz, 0.0f);
        if (L0) {
            pm_mat(pm, PMAT_HIRON);
            for (int k = 0; k < 4; ++k) { const float zz = -0.7f * vz + 0.4667f * vz * (float)k; bx(pm, x - vh + 0.025f, top + 0.075f, zz - 0.008f, x + vh - 0.025f, top + 0.088f, zz + 0.008f, 0.0f); }
            pm_mat(pm, PMAT_HGALV);
        }
    }
    /* the stub and its flange out of the +z side, low, towards +x */
    cyl_z(pm, 0.5f * D - 0.06f, 0.5f * D + 0.1f, HR_HDR_STUB_X, f + 0.13f, 0.045f, segs(pm, 10, 6));
    cyl_z(pm, 0.5f * D + 0.06f, 0.5f * D + 0.09f, HR_HDR_STUB_X, f + 0.13f, 0.075f, segs(pm, 12, 6));
}

/* HM10b4a2: the vertical vessel (the craftsman's design 6's service column; the lab's mock-up's cr_vessel): a steel cylinder
 * HR_VESV_R round, HR_VESV_H tall on a cone HR_VESV_C down to its pipe's HR_VESV_P at y 0, its top dished, two bands; scaled in
 * y to its height on the house (the dish a few per cent off at most) */
void m_r_vessel_v(Pm *pm) {
    quiet(pm);
    pm_mat(pm, PMAT_HGALV);
    const float R = HR_VESV_R, C = HR_VESV_C, H = HR_VESV_H, t = C + H;
    PmProf p[16];
    int n = 0;
    p[n++] = (PmProf){ 0.0f, 0.0f, 0 };
    p[n++] = (PmProf){ HR_VESV_P, 0.0f, 1 };
    p[n++] = (PmProf){ R, C, 1 };
    if (!L2)
        for (int b = 0; b < 2; ++b) {
            const float y = C + H * (b ? 0.7f : 0.3f);
            p[n++] = (PmProf){ R, y - 0.04f, 1 }; p[n++] = (PmProf){ R + 0.015f, y - 0.03f, 1 };
            p[n++] = (PmProf){ R + 0.015f, y + 0.03f, 1 }; p[n++] = (PmProf){ R, y + 0.04f, 1 };
        }
    p[n++] = (PmProf){ R, t, 1 };
    if (!L2) p[n++] = (PmProf){ 0.6f * R, t + 0.12f, 0 };
    p[n++] = (PmProf){ 0.0f, t + 0.16f, 0 };
    pm_lathe(pm, p, n, segs(pm, 20, 8), 0.0f, 0.0f);
}

/* The vessel: a horizontal steel cylinder with dished heads and two bands on two saddles, two nozzles on its top (the
 * pipes' to the tank and from the main), along x, on y 0 centred. */
void m_r_vessel(Pm *pm) {
    quiet(pm);
    pm_mat(pm, PMAT_HGALV);
    const float L = HR_VES_L, R = HR_VES_R, Y = HR_VES_Y, h = 0.5f * L;
    PmProf p[20];
    int n = 0;
    p[n++] = (PmProf){ 0.0f, -h, 0 };
    if (!L2) { p[n++] = (PmProf){ 0.55f * R, -h + 0.02f, 0 }; p[n++] = (PmProf){ 0.85f * R, -h + 0.07f, 0 }; }
    p[n++] = (PmProf){ R, -h + 0.17f, L2 };
    if (!L2)
        for (int b = 0; b < 2; ++b) {
            const float y = b ? h / 3.0f : -h / 3.0f;
            p[n++] = (PmProf){ R, y - 0.03f, 1 }; p[n++] = (PmProf){ R + 0.012f, y - 0.02f, 1 };
            p[n++] = (PmProf){ R + 0.012f, y + 0.02f, 1 }; p[n++] = (PmProf){ R, y + 0.03f, 1 };
        }
    p[n++] = (PmProf){ R, h - 0.17f, L2 };
    if (!L2) { p[n++] = (PmProf){ 0.85f * R, h - 0.07f, 0 }; p[n++] = (PmProf){ 0.55f * R, h - 0.02f, 0 }; }
    p[n++] = (PmProf){ 0.0f, h, 0 };
    pm_push(pm); pm_translate(pm, 0.0f, Y, 0.0f); pm_rotate_z(pm, -HALF_PI); pm_lathe(pm, p, n, segs(pm, 20, 8), 0.0f, 0.0f); pm_pop(pm);
    /* the saddles: a web into its underside on a base plate */
    for (int s = 0; s < 2; ++s) {
        const float x = s ? 0.3f * L : -0.3f * L;
        bx(pm, x - 0.05f, 0.02f, -0.75f * R, x + 0.05f, Y - 0.55f * R, 0.75f * R, 0.0f);
        bx(pm, x - 0.1f, 0.0f, -0.85f * R, x + 0.1f, 0.02f, 0.85f * R, 0.0f);
    }
    if (L2) return;
    /* the nozzles, flanged */
    for (int s = 0; s < 2; ++s) {
        const float x = s ? 0.36f * L : -0.36f * L, r = s ? 0.04f : 0.05f;
        cyl_y(pm, Y + 0.8f * R, Y + R + 0.13f, x, 0.0f, r, segs(pm, 10, 6));
        cyl_y(pm, Y + R + 0.1f, Y + R + 0.13f, x, 0.0f, r + 0.03f, segs(pm, 12, 6));
    }
}

/* The water heater: evacuated tubes in two banks lying up a slope from a bottom rail into a manifold under a storage
 * cylinder along its top, on rails and feet. Its frame the slope's: y 0 the roof's top, z up the slope from its foot,
 * x across it centred. */
void m_r_solar_tubes(Pm *pm) {
    quiet(pm);
    const float W = HR_STH_W, Z1 = HR_STH_L, yt = 0.17f, rt = 0.029f, zc = Z1 + 0.12f, yc = 0.36f, rc = 0.2f;
    pm_mat(pm, PMAT_HGALV);
    bx(pm, -0.5f * W, 0.11f, 0.0f, 0.5f * W, 0.16f, 0.07f, 0.0f);                        /* the foot rail */
    bx(pm, -0.5f * W - 0.02f, 0.12f, Z1 - 0.1f, 0.5f * W + 0.02f, 0.24f, Z1 + 0.02f, 0.0f);  /* the manifold */
    for (int k = 0; k < 3; ++k) {                                                              /* the side and middle rails */
        const float x = (float)(k - 1) * (0.5f * W - 0.02f);
        bx(pm, x - 0.02f, 0.08f, 0.0f, x + 0.02f, 0.12f, Z1, 0.0f);
        bx(pm, x - 0.035f, 0.0f, -0.02f, x + 0.035f, 0.11f, 0.09f, 0.0f);                     /* its foot */
    }
    for (int s = 0; s < 2; ++s) {                                                              /* the cylinder's cradles */
        const float x = s ? 0.4f * W : -0.4f * W;
        bx(pm, x - 0.03f, 0.0f, zc - 0.08f, x + 0.03f, yc - 0.1f, zc + 0.08f, 0.0f);
    }
    cyl_x(pm, -0.5f * W - 0.08f, 0.5f * W + 0.08f, yc, zc, rc, segs(pm, 20, 8));               /* the storage cylinder */
    if (!L2)
        for (int s = 0; s < 2; ++s) {                                                          /* its end caps */
            const float x = s ? 0.5f * W + 0.06f : -0.5f * W - 0.11f;
            cyl_x(pm, x, x + 0.05f, yc, zc, rc + 0.012f, segs(pm, 20, 8));
        }
    pm_mat(pm, PMAT_HGLASS);
    if (L2) { bx(pm, -0.5f * W + 0.04f, yt - rt, 0.07f, 0.5f * W - 0.04f, yt + rt, Z1 - 0.1f, 0.0f); return; }
    /* the tubes: two banks either side of the middle rail */
    const int N = 10;
    for (int b = 0; b < 2; ++b)
        for (int k = 0; k < N; ++k) {
            const float x0 = b ? 0.03f : -0.5f * W + 0.03f, x = x0 + (0.5f * W - 0.06f) * ((float)k + 0.5f) / (float)N;
            cyl_z(pm, 0.07f, Z1 - 0.1f, x, yt, rt, segs(pm, 8, 5));
        }
}

/* ------------------------------------------------------------- starter bars --- */
void m_r_rebar(Pm *pm) {
    quiet(pm);
    pm_mat(pm, PMAT_HCOPPER);
    const float h = 0.1f;   /* the cage's half width */
    for (int k = 0; k < 4; ++k) {
        const float sx = k & 1 ? 1.0f : -1.0f, sz = k & 2 ? 1.0f : -1.0f;
        const float lean = 0.03f + 0.02f * (float)(k & 1) + 0.015f * (float)(k >> 1);
        PmPath pa;
        pm_path_init(&pa, 4);
        pm_path_add(&pa, sx * h, 0.0f, sz * h, 0);
        pm_path_add(&pa, sx * h, 0.86f + 0.04f * (float)k, sz * h, 1);
        pm_path_add(&pa, sx * (h + lean), 1.0f, sz * (h + lean * 0.7f), 0);
        pm_tube(pm, &pa, 0.009f, L0 ? 6 : 4, 3);
        pm_path_free(&pa);
    }
}

/* A builder's ladder (HM5c2c2): two timber stiles and rungs, 1 m long (stretched to its length: the rungs' thickness is
 * authored for one of about 3.5 m) */
void m_r_ladder(Pm *pm) {
    quiet(pm);
    pm_mat(pm, PMAT_HTIMBER);
    const float W = 0.22f, S = 0.035f, D = 0.065f;
    bx(pm, -W - S, 0.0f, 0.0f, -W, 1.0f, D, 0.0f);
    bx(pm, W, 0.0f, 0.0f, W + S, 1.0f, D, 0.0f);
    const int n = L2 ? 6 : 12;
    for (int k = 0; k < n; ++k) {
        const float y = ((float)k + 0.6f) / (float)n, t = 0.016f;
        bx(pm, -W, y - 0.5f * t, 0.015f, W, y + 0.5f * t, 0.05f, 0.0f);
    }
}

/* The star lattice (HM5c2b; the Georgian, Victorian and Middle Eastern sheets' mashrabiya): in each block an eight-pointed
 * star of two squares, one turned 45 degrees, its corners tied to the block's, so the stars interlock across the panel. */
void m_r_breeze_star(Pm *pm) {
    quiet(pm);
    pm_mat(pm, PMAT_HBREEZE);
    const float B = HR_BREEZE, b = B / 3.0f, t = 0.5f * HR_BREEZE_T, w = 0.0175f;
    for (int k = 0; k <= 3; ++k) {
        const float y0 = k == 0 ? 0.0f : k == 3 ? B - 2.0f * w : b * (float)k - w, y1 = k == 0 ? 2.0f * w : k == 3 ? B : b * (float)k + w;
        bx(pm, 0.0f, y0, -t, B, y1, t, 0.0f);
    }
    for (int k = 0; k <= 3; ++k) {
        const float x0 = k == 0 ? 0.0f : k == 3 ? B - 2.0f * w : b * (float)k - w, x1 = k == 0 ? 2.0f * w : k == 3 ? B : b * (float)k + w;
        for (int j = 0; j < 3; ++j) bx(pm, x0, b * (float)j + w, -t, x1, b * (float)(j + 1) - w, t, 0.0f);
    }
    if (L2) return;
    const float up[3] = { 0.0f, 0.0f, 1.0f }, d = 2.0f * t * 0.9f;
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 3; ++j) {
            const float cx = b * ((float)i + 0.5f), cy = b * ((float)j + 0.5f), r = 0.5f * b - w, s = 0.62f * r;
            const float D[4][2] = { { cx - r, cy }, { cx, cy + r }, { cx + r, cy }, { cx, cy - r } };
            const float S[4][2] = { { cx - s, cy - s }, { cx - s, cy + s }, { cx + s, cy + s }, { cx + s, cy - s } };
            for (int k = 0; k < 4; ++k) {
                beam(pm, D[k][0], D[k][1], 0.0f, D[(k + 1) & 3][0], D[(k + 1) & 3][1], 0.0f, 0.022f, d, up);
                if (!L0) continue;   /* past the near level the turned square alone (the diamond block's budget) */
                beam(pm, S[k][0], S[k][1], 0.0f, S[(k + 1) & 3][0], S[(k + 1) & 3][1], 0.0f, 0.022f, d, up);
                {
                    /* the square's corners out to the block's */
                    const float qx = S[k][0] + (S[k][0] > cx ? 1.0f : -1.0f) * (r - s), qy = S[k][1] + (S[k][1] > cy ? 1.0f : -1.0f) * (r - s);
                    beam(pm, S[k][0], S[k][1], 0.0f, qx, qy, 0.0f, 0.02f, d, up);
                }
            }
        }
}
void m_r_breeze_ring(Pm *pm) {
    quiet(pm);
    pm_mat(pm, PMAT_HBREEZE);
    const float B = HR_BREEZE, b = B / 3.0f, t = 0.5f * HR_BREEZE_T, w = 0.0175f;
    for (int k = 0; k <= 3; ++k) {
        const float y0 = k == 0 ? 0.0f : k == 3 ? B - 2.0f * w : b * (float)k - w, y1 = k == 0 ? 2.0f * w : k == 3 ? B : b * (float)k + w;
        bx(pm, 0.0f, y0, -t, B, y1, t, 0.0f);
    }
    for (int k = 0; k <= 3; ++k) {
        const float x0 = k == 0 ? 0.0f : k == 3 ? B - 2.0f * w : b * (float)k - w, x1 = k == 0 ? 2.0f * w : k == 3 ? B : b * (float)k + w;
        for (int j = 0; j < 3; ++j) bx(pm, x0, b * (float)j + w, -t, x1, b * (float)(j + 1) - w, t, 0.0f);
    }
    if (L2) return;
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 3; ++j) {
            const float cx = b * ((float)i + 0.5f), cy = b * ((float)j + 0.5f);
            /* a ring touching the block's sides, and four petals' worth of corner fillets */
            pm_push(pm); pm_translate(pm, cx, cy, 0.0f); pm_scale(pm, 1.0f, 1.0f, 2.2f); pm_rotate_x(pm, HALF_PI);
            pm_torus(pm, 0.5f * b - w - 0.02f, 0.02f, L0 ? 12 : 8, 4);
            pm_pop(pm);
            if (L0) {
                const float up[3] = { 0.0f, 0.0f, 1.0f }, q = 0.5f * b - w;
                for (int c = 0; c < 4; ++c) {
                    const float sx = c & 1 ? 1.0f : -1.0f, sy = c & 2 ? 1.0f : -1.0f;
                    beam(pm, cx + sx * q * 0.45f, cy + sy * q, 0.0f, cx + sx * q, cy + sy * q * 0.45f, 0.0f, 0.025f, 2.0f * t * 0.9f, up);
                }
            }
        }
}
/* A roof railing: a square post at x 0, a round top rail, a bottom rail, balusters at ~0.12 m (painted steel). */
void m_r_rail(Pm *pm) {
    quiet(pm);
    pm_mat(pm, PMAT_HGALV);
    const float H = HR_RAIL_H;
    bx(pm, 0.0f, 0.0f, -0.02f, 0.04f, H, 0.02f, 0.003f);
    cyl_x(pm, 0.0f, 1.0f, H - 0.02f, 0.0f, 0.021f, segs(pm, 8, 4));
    bx(pm, 0.0f, 0.08f, -0.012f, 1.0f, 0.12f, 0.012f, 0.0f);
    if (L2) return;
    bx(pm, 0.0f, 0.5f * H - 0.015f, -0.008f, 1.0f, 0.5f * H + 0.015f, 0.008f, 0.0f);
    const int n = L0 ? 7 : 3;
    for (int k = 1; k <= n; ++k) {
        const float x = (float)k / (float)(n + 1);
        bx(pm, x - 0.007f, 0.12f, -0.007f, x + 0.007f, H - 0.03f, 0.007f, 0.0f);
    }
}
/* A security gate in front of a door: a flat frame, round bars every 0.1 m, two rails and a lattice between them,
 * a padlocked hasp (the sheets' grilles over the South Asian, Latin American and African doors). */
void m_r_gate_bars(Pm *pm) {
    quiet(pm);
    pm_mat(pm, PMAT_HIRON);
    const float hw = 0.5f * HR_GATE_W, H = HR_GATE_H, f = 0.04f;
    bx(pm, -hw, 0.0f, 0.0f, hw, f, 0.04f, 0.0f);
    bx(pm, -hw, H - f, 0.0f, hw, H, 0.04f, 0.0f);
    bx(pm, -hw, f, 0.0f, -hw + f, H - f, 0.04f, 0.0f);
    bx(pm, hw - f, f, 0.0f, hw, H - f, 0.04f, 0.0f);
    const float r0 = 0.95f, r1 = 1.15f;
    bx(pm, -hw + f, r0 - 0.02f, 0.006f, hw - f, r0 + 0.02f, 0.034f, 0.0f);
    bx(pm, -hw + f, r1 - 0.02f, 0.006f, hw - f, r1 + 0.02f, 0.034f, 0.0f);
    const int nb = L2 ? 4 : 9;
    for (int k = 1; k <= nb; ++k) {
        const float x = -hw + HR_GATE_W * (float)k / (float)(nb + 1);
        if (L2) { bx(pm, x - 0.008f, f, 0.01f, x + 0.008f, H - f, 0.03f, 0.0f); continue; }
        cyl_y(pm, f, r0 - 0.02f, x, 0.02f, 0.009f, segs(pm, 6, 4));
        cyl_y(pm, r1 + 0.02f, H - f, x, 0.02f, 0.009f, segs(pm, 6, 4));
    }
    if (!L2) {   /* the lattice between the rails */
        const float up[3] = { 0.0f, 0.0f, 1.0f };
        const int nd = 5;
        for (int k = 0; k < nd; ++k) {
            const float x0 = -hw + f + (HR_GATE_W - 2.0f * f) * (float)k / (float)nd, x1 = -hw + f + (HR_GATE_W - 2.0f * f) * (float)(k + 1) / (float)nd;
            beam(pm, x0, r0 + 0.02f, 0.02f, x1, r1 - 0.02f, 0.02f, 0.015f, 0.02f, up);
            beam(pm, x1, r0 + 0.02f, 0.02f, x0, r1 - 0.02f, 0.02f, 0.015f, 0.02f, up);
        }
    }
    if (L0) {
        bx(pm, hw - 0.12f, 1.0f, 0.04f, hw - 0.02f, 1.1f, 0.05f, 0.0f);
        pm_mat(pm, PMAT_HCOPPER);
        bx(pm, hw - 0.1f, 0.93f, 0.05f, hw - 0.05f, 0.99f, 0.07f, 0.004f);
    }
}
/* A sheet gate for a yard (HM7 sets it in a boundary): painted sheet on a frame, a crown of bars over it. */
void m_r_gate_sheet(Pm *pm) {
    quiet(pm);
    pm_mat(pm, PMAT_HDOOR);
    const float hw = 0.5f * HR_GATE_W, H = HR_SHEET_H, f = 0.05f, s = 1.35f;
    bx(pm, -hw, 0.0f, 0.0f, hw, f, 0.05f, 0.0f);
    bx(pm, -hw, H - f, 0.0f, hw, H, 0.05f, 0.0f);
    bx(pm, -hw, f, 0.0f, -hw + f, H - f, 0.05f, 0.0f);
    bx(pm, hw - f, f, 0.0f, hw, H - f, 0.05f, 0.0f);
    bx(pm, -hw + f, s - 0.02f, 0.0f, hw - f, s + 0.02f, 0.05f, 0.0f);
    bx(pm, -hw + f, f, 0.012f, hw - f, s - 0.02f, 0.022f, 0.0f);
    if (!L2) for (int k = 0; k < 2; ++k) { const float y = f + (s - f) * (float)(k + 1) / 3.0f; bx(pm, -hw + f, y - 0.03f, 0.022f, hw - f, y + 0.03f, 0.04f, 0.0f); }
    const int nb = L2 ? 3 : 8;
    for (int k = 1; k <= nb; ++k) {
        const float x = -hw + HR_GATE_W * (float)k / (float)(nb + 1);
        bx(pm, x - 0.01f, s + 0.02f, 0.015f, x + 0.01f, H - f, 0.035f, 0.0f);
    }
}
/* HM5e3: a painted steel fence (the link house's), x 0..1 and y 0..1 stretched, centred on z 0: a post at x 0, flat bars
 * between a bottom, a middle and a top rail. Its paint is the unit's trim. */
void m_r_fence_steel(Pm *pm) {
    quiet(pm);
    pm_mat(pm, PMAT_HTRIM);
    bx(pm, 0.0f, 0.0f, -0.025f, 0.05f, 1.0f, 0.025f, 0.003f);
    bx(pm, 0.0f, 0.04f, -0.02f, 1.0f, 0.09f, 0.02f, 0.0f);
    bx(pm, 0.0f, 0.93f, -0.02f, 1.0f, 0.98f, 0.02f, 0.0f);
    if (!L2) bx(pm, 0.05f, 0.70f, -0.015f, 1.0f, 0.73f, 0.015f, 0.0f);
    const int n = L2 ? 4 : 9;
    for (int k = 0; k < n; ++k) {
        const float x = 0.05f + 0.95f * ((float)k + 0.5f) / (float)n;
        bx(pm, x - 0.012f, 0.09f, -0.006f, x + 0.012f, 0.93f, 0.006f, 0.0f);
    }
}
/* A galvanised welded-mesh fence (Japan's), x 0..1 and y 0..1 stretched, centred on z 0: a post at x 0, a frame, wires
 * every 0.1 m up and 0.2 m across. */
void m_r_fence_mesh(Pm *pm) {
    quiet(pm);
    pm_mat(pm, PMAT_HGALV);
    bx(pm, 0.0f, 0.0f, -0.02f, 0.04f, 1.0f, 0.02f, 0.0f);
    bx(pm, 0.04f, 0.0f, -0.015f, 1.0f, 0.035f, 0.015f, 0.0f);
    bx(pm, 0.04f, 0.965f, -0.015f, 1.0f, 1.0f, 0.015f, 0.0f);
    const int nv = L0 ? 10 : L1 ? 6 : 3, nh = L2 ? 1 : 4;
    for (int k = 1; k < nv; ++k) { const float x = 0.04f + 0.96f * (float)k / (float)nv; bx(pm, x - 0.003f, 0.035f, -0.003f, x + 0.003f, 0.965f, 0.003f, 0.0f); }
    for (int k = 1; k <= nh; ++k) { const float y = 0.035f + 0.93f * (float)k / (float)(nh + 1); bx(pm, 0.04f, y - 0.003f, 0.003f, 1.0f, y + 0.003f, 0.009f, 0.0f); }
}
/* A pierced steel gate's leaf (the Middle East's villa), x 0..1 and y 0..1 stretched, centred on z 0: a frame, a solid
 * panel low down, a lattice of diamonds over it with a boss at each crossing, a band of bars under the top rail. */
void m_r_gate_pierced(Pm *pm) {
    quiet(pm);
    pm_mat(pm, PMAT_HIRON);
    const float f = 0.045f, y0 = 0.32f, y1 = 0.86f;
    bx(pm, 0.0f, 0.0f, -0.02f, f, 1.0f, 0.02f, 0.0f);
    bx(pm, 1.0f - f, 0.0f, -0.02f, 1.0f, 1.0f, 0.02f, 0.0f);
    bx(pm, f, 0.0f, -0.02f, 1.0f - f, f, 0.02f, 0.0f);
    bx(pm, f, 1.0f - f, -0.02f, 1.0f - f, 1.0f, 0.02f, 0.0f);
    bx(pm, f, y0 - 0.03f, -0.02f, 1.0f - f, y0, 0.02f, 0.0f);
    bx(pm, f, y1, -0.02f, 1.0f - f, y1 + 0.03f, 0.02f, 0.0f);
    bx(pm, f, f, -0.006f, 1.0f - f, y0 - 0.03f, 0.006f, 0.0f);   /* the low panel */
    if (L2) {   /* far off: bars over the panel */
        for (int k = 1; k < 6; ++k) { const float x = f + (1.0f - 2.0f * f) * (float)k / 6.0f; bx(pm, x - 0.01f, y0, -0.008f, x + 0.01f, 1.0f - f, 0.008f, 0.0f); }
        return;
    }
    const float up[3] = { 0.0f, 0.0f, 1.0f };
    const int nc = 4, nr = 2;
    const float cw = (1.0f - 2.0f * f) / (float)nc, rh = (y1 - y0) / (float)nr;
    for (int i = 0; i < nc; ++i)
        for (int j = 0; j < nr; ++j) {
            const float xa = f + cw * (float)i, xb = xa + cw, ya = y0 + rh * (float)j, yb = ya + rh, xm = 0.5f * (xa + xb), ym = 0.5f * (ya + yb);
            /* a diamond in each cell, its points on the cell's sides */
            beam(pm, xa, ym, 0.0f, xm, yb, 0.0f, 0.018f, 0.025f, up);
            beam(pm, xm, yb, 0.0f, xb, ym, 0.0f, 0.018f, 0.025f, up);
            beam(pm, xb, ym, 0.0f, xm, ya, 0.0f, 0.018f, 0.025f, up);
            beam(pm, xm, ya, 0.0f, xa, ym, 0.0f, 0.018f, 0.025f, up);
            if (L0) { pm_push(pm); pm_translate(pm, xm, ym, 0.0f); pm_rotate_x(pm, HALF_PI); pm_cyl(pm, -0.016f, 0.016f, 0.035f, 8); pm_pop(pm); }
        }
    if (!L2) {   /* the band of bars under the top rail */
        for (int k = 1; k < 8; ++k) { const float x = f + (1.0f - 2.0f * f) * (float)k / 8.0f; bx(pm, x - 0.008f, y1 + 0.03f, -0.008f, x + 0.008f, 1.0f - f, 0.008f, 0.0f); }
    }
}

/* Razor wire: a helical coil along x, sitting on y 0. */
void m_r_razor(Pm *pm) {
    quiet(pm);
    pm_mat(pm, PMAT_HGALV);
    const float R = 0.5f * HR_RAZOR_D;
    const int turns = L2 ? 4 : 9, per = L0 ? 10 : L1 ? 6 : 4;
    PmPath pa;
    pm_path_init(&pa, turns * per + 2);
    for (int k = 0; k <= turns * per; ++k) {
        const float a = 6.2831853f * (float)k / (float)per, x = (float)k / (float)(turns * per);
        pm_path_add(&pa, x, R + R * cosf(a) * 0.96f, R * sinf(a) * 0.96f, 0);
    }
    pm_tube(pm, &pa, L2 ? 0.012f : 0.006f, 4, 3);
    pm_path_free(&pa);
}

/* ----------------------------------------------------------------- lights --- */
/* A coach lantern hanging from its bracket: a wall plate, the arm, a tapered glass body with corner bars, a roof and
 * a finial (the sheets' lanterns beside Georgian, Victorian and Middle Eastern doors and on gate piers). */
void m_r_lantern(Pm *pm) {
    quiet(pm);
    pm_mat(pm, PMAT_HIRON);
    const float z = HR_LANTERN_Z;
    bx(pm, -0.045f, -0.08f, 0.0f, 0.045f, 0.2f, 0.014f, 0.004f);
    beam(pm, 0.0f, 0.17f, 0.01f, 0.0f, 0.17f, z + 0.02f, 0.016f, 0.016f, NULL);
    if (!L2) beam(pm, 0.0f, 0.0f, 0.012f, 0.0f, 0.17f, z * 0.6f, 0.012f, 0.012f, NULL);   /* the strut */
    pm_push(pm); pm_translate(pm, 0.0f, 0.0f, z);
    frustum(pm, -0.2f, -0.17f, 0.05f, 0.075f, 4);                          /* the base */
    pm_mat(pm, PMAT_HLAMP);
    frustum(pm, -0.17f, 0.04f, 0.065f, 0.085f, 4);                         /* the glass */
    pm_mat(pm, PMAT_HIRON);
    frustum(pm, 0.04f, 0.12f, 0.1f, 0.02f, 4);                             /* the roof */
    if (!L2) {
        for (int k = 0; k < 4; ++k) {
            const float sx = k & 1 ? 1.0f : -1.0f, sz = k & 2 ? 1.0f : -1.0f;
            beam(pm, sx * 0.066f, -0.17f, sz * 0.066f, sx * 0.086f, 0.04f, sz * 0.086f, 0.012f, 0.012f, NULL);
        }
        cyl_y(pm, 0.12f, 0.17f, 0.0f, 0.0f, 0.008f, 5);                     /* the hanger */
    }
    if (L0) { PmProf f[4] = { { 0, -0.24f, 0 }, { 0.016f, -0.225f, 0 }, { 0.008f, -0.2f, 0 }, { 0, -0.198f, 0 } }; pm_lathe(pm, f, 4, 8, 0, 0); }
    pm_pop(pm);
}
/* A bulkhead: an oval cast body on the wall, its opal lens, a cage of three bars over it. */
void m_r_bulkhead(Pm *pm) {
    quiet(pm);
    pm_push(pm); pm_rotate_x(pm, HALF_PI);   /* the lathe's y out of the wall (+z), its long axis along x */
    pm_mat(pm, PMAT_HGALV);
    PmProf b[5] = { { 0, 0.0f, 0 }, { 0.075f, 0.0f, 1 }, { 0.075f, 0.03f, 0 }, { 0.068f, 0.04f, 1 }, { 0, 0.04f, 0 } };
    pm_lathe(pm, b, 5, segs(pm, 16, 8), 0.05f, 0.0f);
    pm_mat(pm, PMAT_HLAMP);
    PmProf g[4] = { { 0, 0.036f, 0 }, { 0.062f, 0.036f, 1 }, { 0.05f, 0.07f, 0 }, { 0, 0.078f, 0 } };
    pm_lathe(pm, g, 4, segs(pm, 16, 8), 0.05f, 0.0f);
    pm_pop(pm);
    if (L0) {
        pm_mat(pm, PMAT_HGALV);
        for (int k = -1; k <= 1; ++k) beam(pm, -0.11f, 0.03f * (float)k, 0.06f, 0.11f, 0.03f * (float)k, 0.06f, 0.008f, 0.008f, NULL);
    }
}

/* ----------------------------------------------------------------- plants --- */
/* The plants are the vines' cards (hr_vine, hr_trail, from the user's art). The clumps of leaves that stood in troughs,
 * window boxes and urns read as cartoon blobs and are gone (the user, 2026-12-20): a trough holds bare soil, the vine
 * climbing or trailing from it its only plant. */
/* A concrete trough along x: its walls 0.35 m tall round a bed of soil 0.04 m under their tops. */
void m_r_trough(Pm *pm) {
    quiet(pm);
    pm_mat(pm, PMAT_HCEMENT);
    const float W = 0.035f, top = 0.35f, soil = 0.30f, bv = L0 ? 0.005f : 0.0f;
    if (L2) { bx(pm, 0.0f, 0.0f, -0.17f, 1.0f, top, 0.17f, 0.0f); return; }   /* (far: a block) */
    bx(pm, 0.0f, 0.0f, -0.17f, 1.0f, soil, 0.17f, 0.0f);   /* the body under the soil, its walls round it */
    bx(pm, 0.0f, soil, -0.17f, 1.0f, top, -0.17f + W, bv); bx(pm, 0.0f, soil, 0.17f - W, 1.0f, top, 0.17f, bv);
    bx(pm, 0.0f, soil, -0.17f + W, W, top, 0.17f - W, bv); bx(pm, 1.0f - W, soil, -0.17f + W, 1.0f, top, 0.17f - W, bv);
    pm_mat(pm, PMAT_HSOIL);
    bx(pm, W, soil, -0.17f + W, 1.0f - W, soil + 0.01f, 0.17f - W, 0.0f);
}
/* HM5n3a: a raised bed's soil: x 0..1 and z 0..1 (stretched over the bed), its rim at y 0 against the bed's walls, mounded
 * a few centimetres to the middle and lumpy (a grid of heights: its normals from their slopes). */
static float soil_y(float x, float z) {
    const float m = 16.0f * x * (1.0f - x) * z * (1.0f - z);   /* 0 at the rim, 1 in the middle */
    return 0.035f * sqrtf(fmaxf(m, 0.0f)) + 0.008f * m * sinf(19.0f * x + 7.0f * z) * cosf(13.0f * z - 5.0f * x);
}
void m_h_bed_soil(Pm *pm) {
    quiet(pm);
    pm_mat(pm, PMAT_HSOIL);
    const int nx = L0 ? 8 : L1 ? 4 : 1, nz = L0 ? 4 : L1 ? 2 : 1;
    uint32_t id[9][5];
    for (int j = 0; j <= nz; ++j)
        for (int i = 0; i <= nx; ++i) {
            const float x = (float)i / (float)nx, z = (float)j / (float)nz, e = 0.01f;
            const float p[3] = { x, soil_y(x, z), z };
            float n[3] = { -(soil_y(x + e, z) - soil_y(x - e, z)) / (2.0f * e), 1.0f, -(soil_y(x, z + e) - soil_y(x, z - e)) / (2.0f * e) };
            const float l = sqrtf(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
            n[0] /= l; n[1] /= l; n[2] /= l;
            id[i][j] = pm_vert(pm, p, n, x, z);
        }
    for (int j = 0; j < nz; ++j)
        for (int i = 0; i < nx; ++i) pm_quad(pm, id[i][j], id[i][j + 1], id[i + 1][j + 1], id[i + 1][j]);
}

/* HMv: a climbing plant is one card standing HR_VINE_DEPTH off its wall, a unit across (x -0.5..0.5) and up (y 0..1),
 * stretched over the plant by its instance; its uv the card's own unit square. Its leaves are the card's steep
 * parallax down to the wall (shaders/city/house.glsl shadeVine), so it is the same two triangles at every level. */
void m_r_vine(Pm *pm) {
    quiet(pm);
    pm_mat(pm, PMAT_HVINE);
    const float n[3] = { 0.0f, 0.0f, 1.0f }, z = HR_VINE_DEPTH;
    const float p0[3] = { -0.5f, 0.0f, z }, p1[3] = { 0.5f, 0.0f, z }, p2[3] = { 0.5f, 1.0f, z }, p3[3] = { -0.5f, 1.0f, z };
    const uint32_t a = pm_vert(pm, p0, n, 0.0f, 0.0f), b = pm_vert(pm, p1, n, 1.0f, 0.0f);
    const uint32_t c = pm_vert(pm, p2, n, 1.0f, 1.0f), d = pm_vert(pm, p3, n, 0.0f, 1.0f);
    pm_quad(pm, a, b, c, d);
}

/* ------------------------------------------------------------- assemblies --- */
static void place_at(Pm *pm, int module, float x, float y, float z, float sx, float sy, float sz) {
    pm_push(pm); pm_translate(pm, x, y, z); pm_scale(pm, sx, sy, sz); pm_place(pm, module); pm_pop(pm);
}

void hr_solar_canopy(Pm *pm, float w, float d, float h, float rise, int lights, const float *feet) {
    const int nx = w > 3.6f ? 1 + (int)ceilf(w / 3.6f) : 2;
    const float hw = 0.5f * w, hd = 0.5f * d, in = 0.5f * HR_POST;
    const float L = sqrtf(d * d + rise * rise), tilt = atan2f(rise, d);
    for (int i = 0; i < nx; ++i) {
        const float x = -hw + in + (w - 2.0f * in) * (float)i / (float)(nx - 1);
        for (int k = 0; k < 2; ++k) {
            const float top = (k ? h + rise : h) - HR_BEAM_H, foot = feet ? feet[2 * i + k] : 0.0f;
            if (top - foot > 0.02f) place_at(pm, PMK_R_FRAME_POST, x, foot, k ? hd - in : -hd + in, 1.0f, top - foot, 1.0f);
        }
        /* a rafter along the slope over the post pair */
        pm_push(pm); pm_translate(pm, x, h, -hd); pm_rotate_x(pm, -tilt); pm_rotate_y(pm, -HALF_PI); pm_scale(pm, L, 1.0f, 1.0f);
        pm_place(pm, PMK_R_FRAME_BEAM);
        pm_pop(pm);
        /* downlights under the rafters, between the posts */
        if (lights && i > 0 && i < nx - 1)
            for (int k = 1; k <= 2; ++k) {
                const float s = (float)k / 3.0f;
                place_at(pm, PMK_R_DOWNLIGHT, x, h + rise * s - HR_BEAM_H, -hd + d * s, 1.0f, 1.0f, 1.0f);
            }
    }
    /* the front and back beams */
    place_at(pm, PMK_R_FRAME_BEAM, -hw, h - 0.002f, -hd + in, w, 1.0f, 1.0f);
    place_at(pm, PMK_R_FRAME_BEAM, -hw, h + rise - 0.002f, hd - in, w, 1.0f, 1.0f);
    if (lights) {   /* along the front beam's underside: the sheets' warm points of light under the canopy's edge */
        const int nl = nx > 2 ? nx - 1 : 2;
        for (int k = 0; k < nl; ++k) place_at(pm, PMK_R_DOWNLIGHT, -hw + w * ((float)k + 0.5f) / (float)nl, h - HR_BEAM_H, -hd + in + 0.07f, 1.0f, 1.0f, 1.0f);
    }
    /* the panels: rows of three across, whole rows up the slope, each stretched a little to fill the deck */
    const float rowW = (float)HR_ROW_N * (HR_PANEL_W + 0.02f);
    int nr = (int)floorf(w / rowW + 0.5f), nd = (int)floorf(L / (HR_PANEL_L + 0.02f) + 0.5f);
    if (nd < 1) nd = 1;
    const int single = nr < 1 || w / ((float)nr * rowW) > 1.3f || w / ((float)nr * rowW) < 0.75f;
    const float cell = single ? HR_PANEL_W + 0.02f : rowW;
    int nc = single ? (int)floorf(w / cell + 0.5f) : nr;
    if (nc < 1) nc = 1;
    const float sx = w / ((float)nc * cell), sz = L / ((float)nd * (HR_PANEL_L + 0.02f));
    for (int j = 0; j < nd; ++j)
        for (int i = 0; i < nc; ++i) {
            const float s = L * ((float)j + 0.5f) / (float)nd;
            pm_push(pm);
            pm_translate(pm, -hw + w * ((float)i + 0.5f) / (float)nc, h, -hd);
            pm_rotate_x(pm, -tilt);
            pm_translate(pm, 0.0f, 0.0f, s);
            pm_scale(pm, sx, 1.0f, sz);
            pm_place(pm, single ? PMK_R_SOLAR_PANEL : PMK_R_SOLAR_ROW);
            pm_pop(pm);
        }
}

/* HM10b4a: a solar awning over a roof deck (the craftsman's designs 2 and 6, the user: "make sure the awning reads as solar
 * panels"): its posts at the corners of w (x) by d (z) about the origin (and one in each long side's middle over 4.2 m),
 * standing on y 0; the panels level on beams along x (over the posts, and under each joint between rows), out `ov` past
 * the posts all round, their glass HR_PANEL_H over the beams' tops at h; a fascia round the edge as deep as the beams and
 * the panels; downlights under the beams if lights. The panels are the kit's (their cells under glass, seen from under
 * the awning as from over it). */
void hr_solar_awning(Pm *pm, float w, float d, float h, float ov, int lights) {
    const float in = 0.5f * HR_POST, hw = 0.5f * w, hd = 0.5f * d;
    const float X0 = -hw - ov, X1 = hw + ov, Z0 = -hd - ov, Z1 = hd + ov, W = X1 - X0, D = Z1 - Z0;
    const int np = w > 4.2f ? 3 : 2;
    for (int i = 0; i < np; ++i)
        for (int k = 0; k < 2; ++k)
            place_at(pm, PMK_R_FRAME_POST, -hw + in + (w - 2.0f * in) * (float)i / (float)(np - 1), 0.0f, k ? hd - in : -hd + in,
                     1.0f, h - HR_BEAM_H, 1.0f);
    int nd = (int)floorf(D / (HR_PANEL_L + 0.02f) + 0.5f), nc = (int)floorf(W / (HR_PANEL_W + 0.02f) + 0.5f);
    if (nd < 1) nd = 1;
    if (nc < 1) nc = 1;
    const float cd = D / (float)nd, cw = W / (float)nc, e = 0.005f;
    /* the beams: over the posts, and under each joint between the rows that isn't over them */
    float bz[8];
    int nb = 0;
    bz[nb++] = -hd + in; bz[nb++] = hd - in;
    for (int j = 1; j < nd && nb < 8; ++j) {
        const float z = Z0 + cd * (float)j;
        if (fabsf(z - bz[0]) > 0.3f && fabsf(z - bz[1]) > 0.3f) bz[nb++] = z;
    }
    for (int b = 0; b < nb; ++b) place_at(pm, PMK_R_FRAME_BEAM, X0 + e, h, bz[b], W - 2.0f * e, 1.0f, 1.0f);
    /* the fascia round the edge, from the beams' foot to over the panels' glass */
    const float fh = HR_BEAM_H + HR_PANEL_H + 0.03f, fy = fh / HR_BEAM_H, ft = h + HR_PANEL_H + 0.03f;
    place_at(pm, PMK_R_FRAME_BEAM, X0 - 0.06f, ft, Z0 - 0.03f, W + 0.12f, fy, 1.0f);
    place_at(pm, PMK_R_FRAME_BEAM, X0 - 0.06f, ft, Z1 + 0.03f, W + 0.12f, fy, 1.0f);
    for (int s = 0; s < 2; ++s) {
        pm_push(pm); pm_translate(pm, s ? X1 + 0.03f : X0 - 0.03f, ft, Z0 + e); pm_rotate_y(pm, -HALF_PI); pm_scale(pm, D - 2.0f * e, fy, 1.0f);
        pm_place(pm, PMK_R_FRAME_BEAM);
        pm_pop(pm);
    }
    /* the panels: rows of three across where the columns come in threes, single panels else */
    const int rows3 = nc % HR_ROW_N == 0;
    const float sx = cw / (HR_PANEL_W + 0.02f), sz = cd / (HR_PANEL_L + 0.02f);
    for (int j = 0; j < nd; ++j)
        for (int i = 0; i < nc; i += rows3 ? HR_ROW_N : 1) {
            const float x = X0 + cw * ((float)i + (rows3 ? 0.5f * HR_ROW_N : 0.5f));
            place_at(pm, rows3 ? PMK_R_SOLAR_ROW : PMK_R_SOLAR_PANEL, x, h, Z0 + cd * ((float)j + 0.5f), sx, 1.0f, sz);
        }
    /* downlights under the beams: the front's and the joints' */
    if (lights) {
        const int nl = W > 4.6f ? 4 : W > 3.0f ? 3 : 2;
        for (int b = 1; b < nb; ++b)
            for (int k = 0; k < nl; ++k)
                place_at(pm, PMK_R_DOWNLIGHT, X0 + W * ((float)k + 0.5f) / (float)nl, h - HR_BEAM_H, bz[b], 1.0f, 1.0f, 1.0f);
    }
}

void hr_solar_flush(Pm *pm, int cols, int rows) {
    const float pw = HR_PANEL_W + 0.02f, pl = HR_PANEL_L + 0.02f;
    for (int j = 0; j < rows; ++j) {
        const float z = pl * ((float)j + 0.5f);
        int i = 0;
        while (i < cols) {
            if (cols - i >= HR_ROW_N) {
                const float x = pw * ((float)i + 0.5f * HR_ROW_N - 0.5f * (float)cols);
                place_at(pm, PMK_R_SOLAR_ROW, x, 0.0f, z, 1.0f, 1.0f, 1.0f);
                i += HR_ROW_N;
            } else {
                const float x = pw * ((float)i + 0.5f - 0.5f * (float)cols);
                place_at(pm, PMK_R_SOLAR_PANEL, x, 0.0f, z, 1.0f, 1.0f, 1.0f);
                i++;
            }
        }
    }
}

float hr_tank(Pm *pm, int kind, float size, float stand) {
    float y = 0.0f;
    if (stand > 0.3f) {
        int n = (int)floorf(stand / HR_STAND_BAY + 0.5f);
        if (n < 1) n = 1;
        const float bh = stand / (float)n;
        for (int k = 0; k < n; ++k) place_at(pm, PMK_R_STAND_BAY, 0.0f, bh * (float)k, 0.0f, 1.0f, bh / HR_STAND_BAY, 1.0f);
        place_at(pm, PMK_R_STAND_TOP, 0.0f, stand, 0.0f, 1.0f, 1.0f, 1.0f);
        y = stand + HR_STAND_TOP;
    }
    if (kind == 0) { place_at(pm, PMK_R_TANK_POLY, 0.0f, y, 0.0f, size, size, size); return y + HR_TANK_H * size; }
    place_at(pm, PMK_R_TANK_STEEL, 0.0f, y, 0.0f, size, size, size);
    return y + HR_STEEL_H * size;
}

/* a frame with its y along unit d from o (x and z square to it, right-handed) */
static void frame_y(Pm *pm, const float o[3], const float d[3]) {
    float ez[3] = { 0.0f, 0.0f, 1.0f };
    if (fabsf(d[2]) > 0.9f) { ez[0] = 1.0f; ez[2] = 0.0f; }
    float ex[3] = { d[1] * ez[2] - d[2] * ez[1], d[2] * ez[0] - d[0] * ez[2], d[0] * ez[1] - d[1] * ez[0] };
    const float l = sqrtf(ex[0] * ex[0] + ex[1] * ex[1] + ex[2] * ex[2]);
    for (int k = 0; k < 3; ++k) ex[k] /= l;
    const float z2[3] = { ex[1] * d[2] - ex[2] * d[1], ex[2] * d[0] - ex[0] * d[2], ex[0] * d[1] - ex[1] * d[0] };
    pm_push(pm);
    pm_frame(pm, o, ex, d, z2);
}

void hr_pipe_path(Pm *pm, int fe, const float (*p)[3], int n) {
    const int pipe = fe ? PMK_R_PIPE_FE : PMK_R_PIPE_CU, bend = fe ? PMK_R_ELBOW_FE : PMK_R_ELBOW_CU;
    for (int i = 0; i + 1 < n; ++i) {
        float d[3] = { p[i + 1][0] - p[i][0], p[i + 1][1] - p[i][1], p[i + 1][2] - p[i][2] };
        const float len = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
        if (len < 1e-4f) continue;
        for (int k = 0; k < 3; ++k) d[k] /= len;
        const float a = i > 0 ? HR_BEND : 0.0f, b = i + 2 < n ? HR_BEND : 0.0f;
        if (len - a - b > 0.005f) {
            const float o[3] = { p[i][0] + d[0] * a, p[i][1] + d[1] * a, p[i][2] + d[2] * a };
            frame_y(pm, o, d);
            pm_scale(pm, 1.0f, len - a - b, 1.0f);
            pm_place(pm, pipe);
            pm_pop(pm);
        }
        if (i + 2 < n) {   /* the bend at p[i + 1]: in along d, out along the next leg */
            float e[3] = { p[i + 2][0] - p[i + 1][0], p[i + 2][1] - p[i + 1][1], p[i + 2][2] - p[i + 1][2] };
            const float le = sqrtf(e[0] * e[0] + e[1] * e[1] + e[2] * e[2]);
            if (le < 1e-4f) continue;
            for (int k = 0; k < 3; ++k) e[k] /= le;
            const float o[3] = { p[i + 1][0] - d[0] * HR_BEND, p[i + 1][1] - d[1] * HR_BEND, p[i + 1][2] - d[2] * HR_BEND };
            const float ex[3] = { d[1] * e[2] - d[2] * e[1], d[2] * e[0] - d[0] * e[2], d[0] * e[1] - d[1] * e[0] };
            pm_push(pm);
            pm_frame(pm, o, ex, d, e);
            pm_place(pm, bend);
            pm_pop(pm);
        }
    }
}

void hr_pipe_big(Pm *pm, float r, const float (*p)[3], int n) {
    const float k = r / HR_PIPE_FE, B = HR_BEND_SR * k;
    for (int i = 0; i + 1 < n; ++i) {
        float d[3] = { p[i + 1][0] - p[i][0], p[i + 1][1] - p[i][1], p[i + 1][2] - p[i][2] };
        const float len = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
        if (len < 1e-4f) continue;
        for (int c = 0; c < 3; ++c) d[c] /= len;
        const float a = i > 0 ? B + 0.008f : 0.0f, b = i + 2 < n ? B + 0.008f : 0.0f;   /* (short of the bends, under their collars) */
        if (len - a - b > 0.005f) {
            const float o[3] = { p[i][0] + d[0] * a, p[i][1] + d[1] * a, p[i][2] + d[2] * a };
            frame_y(pm, o, d);
            pm_scale(pm, k, len - a - b, k);
            pm_place(pm, PMK_R_PIPE_FE);
            pm_pop(pm);
        }
        if (i + 2 < n) {
            float e[3] = { p[i + 2][0] - p[i + 1][0], p[i + 2][1] - p[i + 1][1], p[i + 2][2] - p[i + 1][2] };
            const float le = sqrtf(e[0] * e[0] + e[1] * e[1] + e[2] * e[2]);
            if (le < 1e-4f) continue;
            for (int c = 0; c < 3; ++c) e[c] /= le;
            const float o[3] = { p[i + 1][0] - d[0] * B, p[i + 1][1] - d[1] * B, p[i + 1][2] - d[2] * B };
            const float ex[3] = { d[1] * e[2] - d[2] * e[1], d[2] * e[0] - d[0] * e[2], d[0] * e[1] - d[1] * e[0] };
            pm_push(pm);
            pm_frame(pm, o, ex, d, e);
            pm_scale(pm, k, k, k);
            pm_place(pm, PMK_R_ELBOW_SR);
            pm_pop(pm);
        }
    }
}

void hr_pipe_piece(Pm *pm, int module, float r, const float o[3], const float d[3]) {
    const float k = r / HR_PIPE_FE;
    frame_y(pm, o, d);
    pm_scale(pm, k, k, k);
    pm_place(pm, module);
    pm_pop(pm);
}

void hr_pipe_clips(Pm *pm, int fe, const float a[3], const float b[3]) {
    (void)fe;
    const float d[3] = { b[0] - a[0], b[1] - a[1], b[2] - a[2] };
    const float len = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    if (len < 0.5f) return;
    const int n = (int)floorf((len - 0.3f) / 1.2f) + 1;
    for (int k = 0; k < n; ++k) {
        const float t = n > 1 ? (0.15f + (len - 0.3f) * (float)k / (float)(n - 1)) / len : 0.5f;
        place_at(pm, PMK_R_PIPE_CLIP, a[0] + d[0] * t, a[1] + d[1] * t, a[2] + d[2] * t, 1.0f, 1.0f, 1.0f);
    }
}

void hr_breeze(Pm *pm, int kind, float w, float h) {
    int nx = (int)floorf(w / HR_BREEZE + 0.5f), ny = (int)floorf(h / HR_BREEZE + 0.5f);
    if (nx < 1) nx = 1;
    if (ny < 1) ny = 1;
    const float sx = w / ((float)nx * HR_BREEZE), sy = h / ((float)ny * HR_BREEZE);
    for (int j = 0; j < ny; ++j)
        for (int i = 0; i < nx; ++i)
            place_at(pm, kind == 2 ? PMK_R_BREEZE_STAR : kind ? PMK_R_BREEZE_RING : PMK_R_BREEZE_DIAMOND, HR_BREEZE * sx * (float)i, HR_BREEZE * sy * (float)j, 0.0f, sx, sy, 1.0f);
}

void hr_breeze_tower(Pm *pm, float w, float h) {
    int nx = (int)floorf(w / HR_BREEZE_TW + 0.5f), ny = (int)floorf(h / HR_BREEZE_TW + 0.5f);
    if (nx < 1) nx = 1;
    if (ny < 1) ny = 1;
    const float sx = w / ((float)nx * HR_BREEZE_TW), sy = h / ((float)ny * HR_BREEZE_TW);
    for (int j = 0; j < ny; ++j)
        for (int i = 0; i < nx; ++i) place_at(pm, PMK_R_BREEZE_TOWER, HR_BREEZE_TW * sx * (float)i, HR_BREEZE_TW * sy * (float)j, 0.0f, sx, sy, 1.0f);
}

void hr_breeze_twring(Pm *pm, float w, float h) {
    int nx = (int)floorf(w / HR_BREEZE_TW + 0.5f), ny = (int)floorf(h / HR_BREEZE_TW + 0.5f);
    if (nx < 1) nx = 1;
    if (ny < 1) ny = 1;
    const float sx = w / ((float)nx * HR_BREEZE_TW), sy = h / ((float)ny * HR_BREEZE_TW);
    for (int j = 0; j < ny; ++j)
        for (int i = 0; i < nx; ++i) place_at(pm, PMK_R_BREEZE_TWRING, HR_BREEZE_TW * sx * (float)i, HR_BREEZE_TW * sy * (float)j, 0.0f, sx, sy, 1.0f);
}

void hr_breeze_x(Pm *pm, float w, float h) {
    int nx = (int)floorf(w / HR_BREEZE_TW + 0.5f), ny = (int)floorf(h / HR_BREEZE_TW + 0.5f);
    if (nx < 1) nx = 1;
    if (ny < 1) ny = 1;
    const float sx = w / ((float)nx * HR_BREEZE_TW), sy = h / ((float)ny * HR_BREEZE_TW);
    for (int j = 0; j < ny; ++j)
        for (int i = 0; i < nx; ++i) place_at(pm, PMK_R_BREEZE_X, HR_BREEZE_TW * sx * (float)i, HR_BREEZE_TW * sy * (float)j, 0.0f, sx, sy, 1.0f);
}

void hr_rail_open(Pm *pm, float len) {
    if (len < 0.2f) return;
    int n = (int)floorf(len + 0.5f);
    if (n < 1) n = 1;
    const float seg = len / (float)n;
    for (int k = 0; k < n; ++k) place_at(pm, PMK_R_RAIL, seg * (float)k, 0.0f, 0.0f, seg, 1.0f, 1.0f);
}
void hr_rail(Pm *pm, float len) {
    if (len < 0.2f) return;
    hr_rail_open(pm, len);
    place_at(pm, PMK_R_FRAME_POST, len - 0.015f, 0.0f, 0.0f, 0.5f, HR_RAIL_H, 0.5f);   /* (5 mm past the rails' ends: not in its face) */
}

void hr_razor(Pm *pm, float len) {
    if (len < 0.3f) return;
    int n = (int)floorf(len + 0.5f);
    if (n < 1) n = 1;
    const float seg = len / (float)n;
    for (int k = 0; k < n; ++k) place_at(pm, PMK_R_RAZOR, seg * (float)k, 0.0f, 0.0f, seg, 1.0f, 1.0f);
}

void hr_vine(Pm *pm, float w, float h, int species) {
    if (w < 0.2f || h < 0.5f) return;
    const uint8_t part = pm->part;
    pm->part = (uint8_t)species;   /* the instance's part: house.glsl shadeVine's atlas column */
    pm_push(pm);
    pm_scale(pm, w, h, 1.0f);
    pm_place(pm, PMK_R_VINE);
    pm_pop(pm);
    pm->part = part;
}

/* Plants trailing over an edge, from the vines' art (the leaf-blob strands read as rows of bells close to): a vine's
 * card hung upside down in front of the edge's face, its thinning top become the strands' tips, and a low card of the
 * same plant standing on the edge behind it, its top thinning to tufts; both cards' cut edges at the edge's line. */
void hr_trail(Pm *pm, float len, float drop, int species) {
    if (len < 0.4f || drop < 0.15f) return;
    const uint8_t part = pm->part;
    pm->part = (uint8_t)species;   /* house.glsl shadeVine's atlas column */
    pm_push(pm);                   /* hanging: the card's foot at the edge (a little over it), its top the tips */
    pm_translate(pm, 0.5f * len, 0.04f, 0.0f);
    pm_rotate_z(pm, PI_F);
    pm_scale(pm, len, drop + 0.04f, 1.0f);
    pm_place(pm, PMK_R_VINE);
    pm_pop(pm);
    pm_push(pm);                   /* on the edge: standing just in front of the face's plane, set back by its depth */
    pm_translate(pm, 0.5f * len, 0.0f, -HR_VINE_DEPTH);
    pm_scale(pm, 0.92f * len, 0.32f, 1.0f);
    pm_place(pm, PMK_R_VINE);
    pm_pop(pm);
    pm->part = part;
}

void hr_led(Pm *pm, float len) { if (len > 0.2f) place_at(pm, PMK_R_LED_STRIP, 0.0f, 0.0f, 0.0f, len, 1.0f, 1.0f); }

/* ------------------------------------------------------- HM6c1: the houses' own --- */
/* A split air-con unit's condenser: what the tools draw. The city draws the street's aircon.glb in its place (src/city/
 * homes.c), so this keeps to its size (HR_AC_*): a cased box, its fan's grille on the front, the valves on its right. */
const Model *(*pm_model_source)(int pm) = NULL;   /* (models.h: set by models_load) */

void m_r_aircon(Pm *pm) {
    quiet(pm);
    /* (snag 2026-12-15) the street's aircon.glb where it is loaded (models.h; the game and the tests load the models before
     * any kit is built), but its coarsest level: the model is centred on x and z, its front to +z, so its back goes to
     * the wall's plane; instanced like the rest of the kit, not baked into every chunk's triangles */
    const Model *M = pm_model_source ? pm_model_source(PM_AIRCON) : NULL;
    if (M && !L2) {
        pm_mat(pm, PMAT_HAIRCON);
        const uint32_t v0 = pm->out->nv;
        const float hd = 0.5f * HR_AC_D;
        for (uint32_t i = 0; i < M->nv; ++i) {
            const ModelVertex *v = &M->v[i];
            const float p[3] = { v->p[0], v->p[1], v->p[2] + hd };
            pm_vert(pm, p, v->n, v->uv[0], v->uv[1]);
        }
        for (uint32_t t = 0; t + 2 < M->ni; t += 3) pm_tri(pm, v0 + M->ix[t], v0 + M->ix[t + 1], v0 + M->ix[t + 2]);
        return;
    }
    pm_mat(pm, PMAT_HUPVC);
    const float hw = 0.5f * HR_AC_W, H = HR_AC_H, D = HR_AC_D;
    bx(pm, -hw, 0.0f, 0.0f, hw, H, D, 0.015f);
    if (L2) return;
    pm_mat(pm, PMAT_HIRON);
    cyl_z(pm, D - 0.004f, D + 0.008f, -0.09f, 0.5f * H, 0.2f, segs(pm, 20, 10));
    pm_mat(pm, PMAT_HCOPPER);
    for (int k = 0; k < 2; ++k) cyl_x(pm, hw - 0.01f, hw + 0.05f, 0.1f + 0.06f * (float)k, 0.6f * D, 0.008f + 0.004f * (float)k, segs(pm, 8, 4));
}
/* ------------------------------------------------------------ vehicles --- */
/* The urban pod's pieces: its model's meshes (models.h PM_POD_*) whole at every level, in the car's frame (on y = 0,
 * centred, its front to +z; the doors where they shut: vehicles.c turns them about their hinges). The body is a
 * generator's single surfaces (its seats, its cabin's trim) seen from inside through the glass as well: each of its
 * triangles twice, the second turned round. Empty where the model isn't loaded (the labs). */
static void pod_piece(Pm *pm, int model, int mat, int twice) {
    quiet(pm);
    const Model *M = pm_model_source ? pm_model_source(model) : NULL;
    if (!M) return;
    pm_mat(pm, mat);
    for (int side = 0; side < (twice ? 2 : 1); ++side) {
        const uint32_t v0 = pm->out->nv;
        for (uint32_t i = 0; i < M->nv; ++i) {
            const ModelVertex *v = &M->v[i];
            const float n[3] = { side ? -v->n[0] : v->n[0], side ? -v->n[1] : v->n[1], side ? -v->n[2] : v->n[2] };
            pm_vert(pm, v->p, n, v->uv[0], v->uv[1]);
        }
        for (uint32_t t = 0; t + 2 < M->ni; t += 3) {
            if (side) pm_tri(pm, v0 + M->ix[t], v0 + M->ix[t + 2], v0 + M->ix[t + 1]);
            else pm_tri(pm, v0 + M->ix[t], v0 + M->ix[t + 1], v0 + M->ix[t + 2]);
        }
    }
}
void m_v_pod_body(Pm *pm) { pod_piece(pm, PM_POD_BODY, PMAT_POD, 1); }
void m_v_pod_glass(Pm *pm) { pod_piece(pm, PM_POD_GLASS, PMAT_POD_GLASS, 0); }
void m_v_pod_door_l(Pm *pm) { pod_piece(pm, PM_POD_DOOR_L, PMAT_POD_DOOR, 0); }
void m_v_pod_door_l_glass(Pm *pm) { pod_piece(pm, PM_POD_DOOR_L_GLASS, PMAT_POD_GLASS, 0); }
void m_v_pod_door_r(Pm *pm) { pod_piece(pm, PM_POD_DOOR_R, PMAT_POD_DOOR, 0); }
void m_v_pod_door_r_glass(Pm *pm) { pod_piece(pm, PM_POD_DOOR_R_GLASS, PMAT_POD_GLASS, 0); }

/* Its two angle brackets: arms out from the wall under it (their tops on y 0, out to HR_AC_D + 0.06), struts back up. */
void m_r_ac_bracket(Pm *pm) {
    quiet(pm);
    pm_mat(pm, PMAT_HGALV);
    const float depth = HR_AC_D + 0.06f;
    for (int s = -1; s <= 1; s += 2) {
        const float x = (float)s * (0.5f * HR_AC_W - 0.12f);
        bx(pm, x - 0.02f, -0.035f, 0.0f, x + 0.02f, 0.0f, depth, 0.0f);
        /* the plate on the wall: 16 mm, proud of a drip's stain (8 mm) and a tag (12 mm) on the wall behind it (HM8b2) */
        bx(pm, x - 0.035f, -0.32f, 0.0f, x + 0.035f, 0.0f, 0.016f, 0.0f);
        const float up[3] = { 1.0f, 0.0f, 0.0f };
        beam(pm, x, -0.29f, 0.016f, x, -0.03f, depth * 0.85f, 0.025f, 0.025f, up);
    }
}
/* A cast concrete pad on the ground (x -0.5..0.5, y 0..HR_AC_PAD_H, z 0..HR_AC_PAD_D: its back to the wall). */
void m_r_ac_pad(Pm *pm) {
    quiet(pm);
    pm_mat(pm, PMAT_HCEMENT);
    bx(pm, -0.5f, 0.0f, 0.0f, 0.5f, HR_AC_PAD_H, HR_AC_PAD_D, 0.01f);
}
/* Ivory plastic trunking for a line set: y 0..1 (stretched), its back on z 0. */
void m_r_duct(Pm *pm) {
    quiet(pm);
    pm_mat(pm, PMAT_HUPVC);
    bx(pm, -0.5f * HR_DUCT_W, 0.0f, 0.0f, 0.5f * HR_DUCT_W, 1.0f, HR_DUCT_D, L0 ? 0.006f : 0.0f);
}
/* A line set without trunking: the lagged pipe (black foam) and the thin copper beside it, y 0..1 (stretched), their
 * axes HR_PIPE_Z off the wall. */
void m_r_lineset(Pm *pm) {
    quiet(pm);
    pm_mat(pm, PMAT_HPOLY);
    cyl_y(pm, 0.0f, 1.0f, -0.012f, HR_PIPE_Z, 0.022f, segs(pm, 8, 5));
    pm_mat(pm, PMAT_HCOPPER);
    cyl_y(pm, 0.0f, 1.0f, 0.03f, HR_PIPE_Z - 0.01f, 0.007f, segs(pm, 6, 4));
}
/* An offset satellite dish, HR_DISH_D across (scaled for the others): its clamp round the origin (the top of a mast along
 * y), aimed along +z (its boresight: the placing turns it in azimuth and tilts it up to the satellite). The reflector
 * looks below its boresight by the offset angle, so it stands near upright; the LNB on its arm out in front and below. */
void m_r_dish(Pm *pm) {
    quiet(pm);
    const float R = 0.5f * HR_DISH_D, off = 0.40f;   /* the reflector's radius; its offset angle (radians, ~23 degrees) */
    /* the reflector: a shallow paraboloid shell, a little taller than wide, opening along its normal */
    pm_mat(pm, PMAT_HGALV);
    pm_push(pm);
    pm_translate(pm, 0.0f, 0.05f, 0.09f);
    pm_rotate_x(pm, HALF_PI + off);
    pm_scale(pm, 1.0f, 1.0f, 1.1f);
    {
        PmProf o[6], s[40];
        const int n = L2 ? 3 : 6;
        for (int i = 0; i < n; ++i) {
            const float r = R * (float)i / (float)(n - 1);
            o[i] = (PmProf){ r, 0.16f * r * r / R, 0 };
        }
        const int k = pm_prof_shell(o, n, 0.006f, 0.0f, L0 ? 3 : 1, s, 40);
        if (k) pm_lathe(pm, s, k, segs(pm, 22, 10), 0.0f, 0.0f);
    }
    pm_pop(pm);
    /* its back: the mount from the clamp to the reflector's back */
    bx(pm, -0.035f, -0.06f, -0.03f, 0.035f, 0.06f, 0.07f, 0.004f);
    if (!L2) {
        const float up[3] = { 1.0f, 0.0f, 0.0f };
        beam(pm, 0.0f, -0.04f, 0.04f, 0.0f, 0.05f - R * 0.75f, 0.09f + R * 0.3f, 0.02f, 0.02f, up);   /* to its lower rim */
    }
    /* the arm from the lower rim out to the LNB, and the LNB looking back into the reflector */
    const float ly = 0.05f - 0.95f * R, lz = 0.09f + 1.25f * R + 0.15f, ry = 0.05f - R * 0.85f, rz = 0.09f + R * 0.3f;
    {
        const float up[3] = { 1.0f, 0.0f, 0.0f };
        beam(pm, 0.0f, ry, rz, 0.0f, ly - 0.03f, lz - 0.05f, 0.022f, 0.018f, up);
    }
    pm_mat(pm, PMAT_HUPVC);
    pm_push(pm);
    {
        const float a[3] = { 0.0f, ly - 0.03f, lz - 0.06f }, b[3] = { 0.0f, ly + 0.03f, lz - 0.17f };
        pm_aim_y(pm, a, b, NULL);
        pm_cyl(pm, 0.0f, 0.12f, 0.022f, segs(pm, 10, 6));
        if (!L2) pm_cyl(pm, 0.12f, 0.15f, 0.03f, segs(pm, 10, 6));   /* the feedhorn's cap */
    }
    pm_pop(pm);
}
/* A dish's wall arm: a plate on the wall (its middle at the origin), a tube out to a short mast whose top is at
 * (0, HR_DISH_ARM_Y, HR_DISH_ARM_Z), where the dish's clamp goes. */
void m_r_dish_arm(Pm *pm) {
    quiet(pm);
    pm_mat(pm, PMAT_HGALV);
    bx(pm, -0.06f, -0.12f, 0.0f, 0.06f, 0.12f, 0.012f, 0.003f);
    cyl_z(pm, 0.01f, HR_DISH_ARM_Z, 0.0f, 0.0f, 0.02f, segs(pm, 8, 5));
    cyl_y(pm, -0.1f, HR_DISH_ARM_Y + 0.04f, 0.0f, HR_DISH_ARM_Z, 0.022f, segs(pm, 8, 5));
    if (!L2) {
        const float up[3] = { 1.0f, 0.0f, 0.0f };
        beam(pm, 0.0f, -0.1f, 0.01f, 0.0f, -0.02f, HR_DISH_ARM_Z * 0.8f, 0.016f, 0.016f, up);   /* its strut */
    }
}
/* A dish's stand on a flat roof: a square frame of steel angles weighted by four concrete blocks, a mast up from its
 * middle to HR_DISH_FOOT_H, standing on y 0. */
void m_r_dish_foot(Pm *pm) {
    quiet(pm);
    const float h = 0.36f;
    pm_mat(pm, PMAT_HCEMENT);
    for (int k = 0; k < 4; ++k) {
        const float x = (k & 1) ? h : -h, z = (k & 2) ? h : -h;
        bx(pm, x - 0.11f, 0.0f, z - 0.11f, x + 0.11f, 0.06f, z + 0.11f, 0.004f);
    }
    pm_mat(pm, PMAT_HGALV);
    for (int k = 0; k < 2; ++k) {
        bx(pm, -h, 0.06f, (k ? h : -h) - 0.02f, h, 0.1f, (k ? h : -h) + 0.02f, 0.0f);
        bx(pm, (k ? h : -h) - 0.02f, 0.06f, -h, (k ? h : -h) + 0.02f, 0.1f, h, 0.0f);
    }
    cyl_y(pm, 0.1f, HR_DISH_FOOT_H + 0.04f, 0.0f, 0.0f, 0.024f, segs(pm, 8, 5));
    if (!L2) {
        const float up[3] = { 0.0f, 1.0f, 0.0f };
        for (int k = 0; k < 4; ++k) {   /* stays from the frame's corners to the mast */
            const float x = (k & 1) ? h : -h, z = (k & 2) ? h : -h;
            const float a[3] = { x, 0.1f, z }, b[3] = { 0.0f, 0.55f * HR_DISH_FOOT_H, 0.0f };
            pm_beam(pm, a, b, 0.016f, 0.016f, 0.0f, up);
        }
    }
}
/* A house number's plate: x -0.5..0.5, y 0..1, z 0..1, all stretched to its size; its face (z 1) piece 1 with uv the
 * plate's unit square (house.glsl draws the number), the rest piece 0. */
void m_r_number(Pm *pm) {
    quiet(pm);
    pm_mat(pm, PMAT_HNUMBER);
    const float x0 = -0.5f, x1 = 0.5f;
    static const float N[6][3] = { { 0, 0, 1 }, { 0, 0, -1 }, { 1, 0, 0 }, { -1, 0, 0 }, { 0, 1, 0 }, { 0, -1, 0 } };
    for (int f = 0; f < 6; ++f) {
        float c[4][3];
        switch (f) {
        case 0: { const float q[4][3] = { { x0, 0, 1 }, { x1, 0, 1 }, { x1, 1, 1 }, { x0, 1, 1 } }; memcpy(c, q, sizeof(c)); } break;
        case 1: { const float q[4][3] = { { x1, 0, 0 }, { x0, 0, 0 }, { x0, 1, 0 }, { x1, 1, 0 } }; memcpy(c, q, sizeof(c)); } break;
        case 2: { const float q[4][3] = { { x1, 0, 1 }, { x1, 0, 0 }, { x1, 1, 0 }, { x1, 1, 1 } }; memcpy(c, q, sizeof(c)); } break;
        case 3: { const float q[4][3] = { { x0, 0, 0 }, { x0, 0, 1 }, { x0, 1, 1 }, { x0, 1, 0 } }; memcpy(c, q, sizeof(c)); } break;
        case 4: { const float q[4][3] = { { x0, 1, 1 }, { x1, 1, 1 }, { x1, 1, 0 }, { x0, 1, 0 } }; memcpy(c, q, sizeof(c)); } break;
        default: { const float q[4][3] = { { x0, 0, 0 }, { x1, 0, 0 }, { x1, 0, 1 }, { x0, 0, 1 } }; memcpy(c, q, sizeof(c)); } break;
        }
        pm->part = f == 0 ? 1 : 0;
        uint32_t v[4];
        for (int k = 0; k < 4; ++k) v[k] = pm_vert(pm, c[k], N[f], f == 0 ? c[k][0] + 0.5f : 0.0f, f == 0 ? c[k][1] : 0.0f);
        pm_quad(pm, v[0], v[1], v[2], v[3]);
    }
    pm->part = 0;
}

/* ------------------------------------------------------- the street's (HM6c2) --- */
/* Bins and sacks are PMAT_HBIN: the vertex's piece says what (0 the body, 1 the lid, 2 a tyre, 3 dark steel: axles,
 * hinges, a drum's rims), the instance's part its colours (house.glsl: the body's in the low four bits, the lid's in the
 * high four). Poles are concrete (PMAT_HCEMENT) or PMAT_HUTIL: piece 0 weathered pole timber, 1 porcelain, 2 a
 * transformer's grey paint. */

/* A 240 litre wheelie bin: a tapered body (a rounded rectangle turned up from its foot, flaring to a rim), its lid
 * overhanging the rim and lipped at the front, the hinge bar and handle across its back, two wheels on an axle under it,
 * a foot under its front and the lifting comb's ledge across its front. Standing on y 0, its front +z. */
void m_r_wheelie(Pm *pm) {
    quiet(pm);
    pm_mat(pm, PMAT_HBIN);
    const float hx = 0.17f, hz = 0.21f, s = (float)segs(pm, 24, 8);
    pm->part = 0;
    {   /* the body: up from its foot (0.04) flaring to the rim's step (0.93), the rim's band to 1.0 */
        static const PmProf p[7] = { { 0.0f, 0.04f, 0 }, { 0.07f, 0.04f, 1 }, { 0.112f, 0.88f, 0 }, { 0.118f, 0.93f, 1 }, { 0.13f, 0.935f, 1 },
                                     { 0.13f, 1.0f, 1 }, { 0.0f, 1.0f, 0 } };
        static const PmProf q[4] = { { 0.0f, 0.04f, 0 }, { 0.07f, 0.04f, 1 }, { 0.13f, 1.0f, 1 }, { 0.0f, 1.0f, 0 } };
        pm_lathe(pm, L2 ? q : p, L2 ? 4 : 7, (int)s, hx, hz);
    }
    /* its foot under the front and the comb's ledge across the front */
    bx(pm, -0.17f, 0.0f, 0.17f, 0.17f, 0.05f, 0.27f, 0.01f);
    if (!L2) bx(pm, -0.24f, 0.80f, 0.30f, 0.24f, 0.85f, 0.345f, 0.008f);
    /* the lid: over the rim, a little proud all round and lipped at the front */
    pm->part = 1;
    {
        PmProf p[5] = { { 0.0f, 1.0f, 0 }, { 0.145f, 1.0f, 1 }, { 0.15f, 1.02f, 0 }, { 0.14f, 1.065f, 1 }, { 0.0f, 1.07f, 0 } };
        pm_push(pm); pm_translate(pm, 0.0f, 0.0f, 0.012f);
        pm_lathe(pm, p, 5, (int)s, hx, hz);
        pm_pop(pm);
    }
    if (!L2) bx(pm, -0.09f, 1.0f, 0.35f, 0.09f, 1.045f, 0.38f, 0.008f);   /* the front tab */
    /* the hinge bar and handle across the back, on lugs moulded with the body */
    pm->part = 0;
    if (!L2) for (int k = -1; k <= 1; k += 2) bx(pm, (float)k * 0.2f - 0.03f, 0.92f, -0.375f, (float)k * 0.2f + 0.03f, 1.0f, -0.33f, 0.008f);
    pm->part = 3;
    if (!L2) {
        cyl_x(pm, -0.27f, 0.27f, 0.965f, -0.385f, 0.02f, segs(pm, 10, 4));
        /* the axle and its wheels in the back corners */
        cyl_x(pm, -0.26f, 0.26f, 0.1f, -0.29f, 0.013f, segs(pm, 6, 4));
    }
    pm->part = 2;
    for (int k = -1; k <= 1; k += 2) {
        cyl_x(pm, (float)k * 0.215f - 0.026f, (float)k * 0.215f + 0.026f, 0.1f, -0.29f, 0.1f, segs(pm, 16, 6));
        if (L0) { pm->part = 0; cyl_x(pm, (float)k * 0.215f - 0.03f, (float)k * 0.215f + 0.03f, 0.1f, -0.29f, 0.045f, 8); pm->part = 2; }   /* the hub */
    }
    pm->part = 0;
}

/* A round dustbin with its lid on: ribbed, its handles at the sides, a grip on the lid. Standing on y 0. */
void m_r_dustbin(Pm *pm) {
    quiet(pm);
    pm_mat(pm, PMAT_HBIN);
    const int s = segs(pm, 22, 8);
    pm->part = 0;
    {
        PmProf p[6] = { { 0.0f, 0.0f, 0 }, { 0.20f, 0.0f, 1 }, { 0.237f, 0.63f, 0 }, { 0.25f, 0.64f, 1 }, { 0.25f, 0.665f, 1 }, { 0.0f, 0.665f, 0 } };
        pm_lathe(pm, p, 6, s, 0.0f, 0.0f);
    }
    if (!L2) {
        pm->part = 3;
        for (int k = 0; k < 2; ++k) {   /* two ribs (a drum's rolling hoops when it is steel) */
            const float y = k ? 0.46f : 0.2f, r = 0.20f + 0.037f * y / 0.63f;
            pm_push(pm); pm_translate(pm, 0.0f, y, 0.0f); pm_torus(pm, r, 0.011f, s, L0 ? 6 : 4); pm_pop(pm);
        }
        pm->part = 0;
        for (int k = -1; k <= 1; k += 2) bx(pm, (float)k * 0.25f - 0.02f, 0.53f, -0.06f, (float)k * 0.25f + 0.02f, 0.58f, 0.06f, 0.006f);
    }
    pm->part = 1;
    {
        PmProf p[5] = { { 0.0f, 0.655f, 0 }, { 0.265f, 0.655f, 1 }, { 0.265f, 0.68f, 0 }, { 0.20f, 0.715f, 0 }, { 0.0f, 0.725f, 0 } };
        pm_lathe(pm, p, 5, s, 0.0f, 0.0f);
    }
    bx(pm, -0.07f, 0.715f, -0.02f, 0.07f, HR_DUSTBIN_H, 0.02f, L0 ? 0.006f : 0.0f);
    pm->part = 0;
}

/* A tied refuse sack: a heavy lump with two bulges where its contents push out, gathered at a neck and tied in two ears.
 * Standing on y 0. */
void m_r_sack(Pm *pm) {
    quiet(pm);
    pm_mat(pm, PMAT_HBIN);
    pm->part = 0;
    const int s = segs(pm, 14, 6);
    {
        PmProf p[7] = { { 0.0f, 0.0f, 0 }, { 0.17f, 0.01f, 0 }, { 0.245f, 0.13f, 0 }, { 0.235f, 0.31f, 0 }, { 0.15f, 0.45f, 0 },
                        { 0.045f, 0.52f, 0 }, { 0.0f, 0.53f, 0 } };
        pm_push(pm); pm_scale(pm, 1.0f, 1.0f, 0.86f);
        pm_lathe(pm, p, 7, s, 0.0f, 0.0f);
        pm_pop(pm);
    }
    if (!L2) {   /* the bulges, low on one side and higher on the other */
        PmProf b[4] = { { 0.0f, -0.1f, 0 }, { 0.12f, 0.0f, 0 }, { 0.08f, 0.1f, 0 }, { 0.0f, 0.13f, 0 } };
        pm_push(pm); pm_translate(pm, 0.11f, 0.12f, 0.06f); pm_scale(pm, 1.0f, 1.0f, 0.9f); pm_lathe(pm, b, 4, segs(pm, 10, 5), 0.0f, 0.0f); pm_pop(pm);
        pm_push(pm); pm_translate(pm, -0.08f, 0.24f, -0.07f); pm_scale(pm, 0.9f, 0.8f, 1.0f); pm_lathe(pm, b, 4, segs(pm, 10, 5), 0.0f, 0.0f); pm_pop(pm);
    }
    /* the neck and the knot's two ears */
    {
        PmProf n[4] = { { 0.0f, 0.50f, 0 }, { 0.035f, 0.51f, 0 }, { 0.028f, 0.575f, 0 }, { 0.0f, 0.58f, 0 } };
        pm_lathe(pm, n, 4, segs(pm, 8, 4), 0.0f, 0.0f);
    }
    if (!L2) for (int k = -1; k <= 1; k += 2) {
        const float a[3] = { 0.0f, 0.565f, 0.0f }, b[3] = { (float)k * 0.07f, HR_SACK_H, (float)k * 0.025f }, up[3] = { 0.0f, 0.0f, 1.0f };
        pm_beam(pm, a, b, 0.05f, 0.012f, 0.0f, up);
    }
}

/* Brazil's lixeira: a steel post with a mesh basket on it, its long side along x, the rim's top at HR_BASKET_H; bars up
 * its sides between a rim and a bottom frame, a flat bottom grid. Standing on y 0. */
void m_r_basket(Pm *pm) {
    quiet(pm);
    pm_mat(pm, PMAT_HGALV);
    const float hw = 0.5f * HR_BASKET_W, hd = 0.5f * HR_BASKET_D, y1 = HR_BASKET_H, y0 = y1 - 0.34f, w = 0.012f;
    cyl_y(pm, 0.0f, y0 + 0.02f, 0.0f, 0.0f, 0.03f, segs(pm, 10, 5));
    bx(pm, -0.06f, y0 - 0.04f, -0.06f, 0.06f, y0, 0.06f, 0.0f);   /* its saddle under the basket */
    for (int k = 0; k < 2; ++k) {   /* the rim and the bottom frame */
        const float y = k ? y1 - 0.02f : y0, t = k ? 0.02f : 0.016f;
        bx(pm, -hw, y, -hd, hw, y + t, -hd + t, 0.0f); bx(pm, -hw, y, hd - t, hw, y + t, hd, 0.0f);
        bx(pm, -hw, y, -hd, -hw + t, y + t, hd, 0.0f); bx(pm, hw - t, y, -hd, hw, y + t, hd, 0.0f);
    }
    const float pitch = L0 ? 0.07f : L1 ? 0.14f : 0.32f;
    const int nx = (int)(HR_BASKET_W / pitch), nz = (int)(HR_BASKET_D / pitch);
    for (int i = 1; i < nx; ++i) {   /* the bars up the long sides, and across the bottom */
        const float x = -hw + HR_BASKET_W * (float)i / (float)nx;
        for (int k = -1; k <= 1; k += 2) bx(pm, x - 0.5f * w, y0, (float)k * hd - 0.5f * w, x + 0.5f * w, y1 - 0.02f, (float)k * hd + 0.5f * w, 0.0f);
        if (!L2) bx(pm, x - 0.5f * w, y0, -hd, x + 0.5f * w, y0 + w, hd, 0.0f);
    }
    for (int i = 1; i < nz; ++i) {   /* and up the ends */
        const float z = -hd + HR_BASKET_D * (float)i / (float)nz;
        for (int k = -1; k <= 1; k += 2) bx(pm, (float)k * hw - 0.5f * w, y0, z - 0.5f * w, (float)k * hw + 0.5f * w, y1 - 0.02f, z + 0.5f * w, 0.0f);
    }
}

/* A spun concrete pole tapering from HR_POLE_R0 to HR_POLE_R1 over HR_POLE_H, its top chamfered; step bolts up it from
 * 2.2 m, on alternate sides along the line (x). */
void m_r_pole_round(Pm *pm) {
    quiet(pm);
    pm_mat(pm, PMAT_HCEMENT);
    const float H = HR_POLE_H;
    PmProf p[5] = { { 0.0f, 0.0f, 0 }, { HR_POLE_R0, 0.0f, 1 }, { HR_POLE_R1, H - 0.03f, 1 }, { HR_POLE_R1 - 0.03f, H, 1 }, { 0.0f, H, 0 } };
    pm_lathe(pm, p, 5, segs(pm, 18, 6), 0.0f, 0.0f);
    if (L2) return;
    pm_mat(pm, PMAT_HGALV);
    int k = 0;
    for (float y = 2.2f; y < H - 1.4f; y += 0.45f, ++k) {
        const float r = HR_POLE_R0 + (HR_POLE_R1 - HR_POLE_R0) * y / H, sx = (k & 1) ? 1.0f : -1.0f;
        cyl_x(pm, sx > 0.0f ? r - 0.02f : -r - 0.17f, sx > 0.0f ? r + 0.17f : -r + 0.02f, y, 0.0f, 0.012f, segs(pm, 6, 4));
    }
    /* the bands the arms and the rack clamp to are the placing's; a number plate at 2.5 m on the street side (+z) */
    pm_mat(pm, PMAT_HUTIL);
    pm->part = 2;
    bx(pm, -0.08f, 2.4f, HR_POLE_R0 - 0.01f, 0.08f, 2.72f, HR_POLE_R0 + 0.006f, 0.0f);
    pm->part = 0;
}

/* Latin America's tapered concrete pole, a double tee: two flanges facing +-z joined by a web and its edge ribs, narrowing
 * along x from 2 HR_SPOLE_X0 at its foot to 2 HR_SPOLE_X1 at its top, its faces between the ribs sunk. */
void m_r_pole_square(Pm *pm) {
    quiet(pm);
    pm_mat(pm, PMAT_HCEMENT);
    const float H = HR_POLE_H, a = HR_SPOLE_X0, b = HR_SPOLE_X1, zf = HR_SPOLE_Z, tf = 0.04f;
    const float face[4][2] = { { -a, 0.0f }, { a, 0.0f }, { b, H }, { -b, H } };
    pm_extrude(pm, face, 4, zf - tf, zf);
    pm_extrude(pm, face, 4, -zf, -zf + tf);
    if (L2) {
        const float web[4][2] = { { -a + 0.02f, 0.0f }, { a - 0.02f, 0.0f }, { b - 0.02f, H }, { -b + 0.02f, H } };
        pm_extrude(pm, web, 4, -zf + tf, zf - tf);
        return;
    }
    /* the web down the middle, and a rib along each edge between the flanges (the sunk faces between them) */
    const float web[4][2] = { { -0.03f, 0.0f }, { 0.03f, 0.0f }, { 0.03f, H }, { -0.03f, H } };
    pm_extrude(pm, web, 4, -zf + tf, zf - tf);
    const float ribL[4][2] = { { -a, 0.0f }, { -a + 0.035f, 0.0f }, { -b + 0.03f, H }, { -b, H } };
    const float ribR[4][2] = { { a - 0.035f, 0.0f }, { a, 0.0f }, { b, H }, { b - 0.03f, H } };
    pm_extrude(pm, ribL, 4, -zf + tf, zf - tf);
    pm_extrude(pm, ribR, 4, -zf + tf, zf - tf);
    pm_mat(pm, PMAT_HUTIL);
    pm->part = 2;
    bx(pm, -0.07f, 2.4f, zf - 0.005f, 0.07f, 2.7f, zf + 0.006f, 0.0f);
    pm->part = 0;
}

/* North America's creosoted timber pole, tapering from HR_TPOLE_R0 to HR_TPOLE_R1, its top bevelled; a tag at 1.8 m and
 * steps from 2.6 m on alternate sides. */
void m_r_pole_timber(Pm *pm) {
    quiet(pm);
    pm_mat(pm, PMAT_HUTIL);
    pm->part = 0;
    const float H = HR_POLE_H;
    PmProf p[6] = { { 0.0f, 0.0f, 0 }, { HR_TPOLE_R0, 0.0f, 1 }, { 0.5f * (HR_TPOLE_R0 + HR_TPOLE_R1) + 0.004f, 0.5f * H, 0 },
                    { HR_TPOLE_R1, H - 0.06f, 1 }, { 0.05f, H, 1 }, { 0.0f, H, 0 } };
    pm_lathe(pm, p, 6, segs(pm, 16, 6), 0.0f, 0.0f);
    if (L2) return;
    pm_mat(pm, PMAT_HGALV);
    int k = 0;
    for (float y = 2.6f; y < H - 1.6f; y += 0.46f, ++k) {
        const float r = HR_TPOLE_R0 + (HR_TPOLE_R1 - HR_TPOLE_R0) * y / H, sx = (k & 1) ? 1.0f : -1.0f;
        cyl_x(pm, sx > 0.0f ? r - 0.02f : -r - 0.16f, sx > 0.0f ? r + 0.16f : -r + 0.02f, y, 0.0f, 0.011f, segs(pm, 6, 4));
    }
    if (L0) bx(pm, -0.05f, 1.75f, HR_TPOLE_R0 - 0.012f, 0.05f, 1.85f, HR_TPOLE_R0 + 0.004f, 0.0f);   /* its tag */
}

/* Japan's hazard sleeve round a round pole's foot: yellow and black, HR_SLEEVE_H tall. */
void m_r_pole_sleeve(Pm *pm) {
    quiet(pm);
    pm_mat(pm, PMAT_HHAZARD);
    pm->part = 1;   /* (house.glsl: wound round it, not flat) */
    const float r0 = HR_POLE_R0 + 0.012f, r1 = HR_POLE_R0 + (HR_POLE_R1 - HR_POLE_R0) * HR_SLEEVE_H / HR_POLE_H + 0.012f;
    PmProf p[4] = { { 0.0f, 0.05f, 0 }, { r0, 0.05f, 1 }, { r1, HR_SLEEVE_H, 1 }, { 0.0f, HR_SLEEVE_H, 0 } };
    pm_lathe(pm, p, 4, segs(pm, 18, 6), 0.0f, 0.0f);
    pm->part = 0;
}

/* A pin insulator on its spindle, its foot at (x, y0, 0): porcelain sheds, the wire's groove at HR_ARM_WIRE_Y. */
static void pin_insulator(Pm *pm, float x, float y0) {
    pm_mat(pm, PMAT_HGALV);
    cyl_y(pm, y0 - 0.01f, y0 + 0.05f, x, 0.0f, 0.012f, segs(pm, 6, 4));
    pm_mat(pm, PMAT_HUTIL);
    pm->part = 1;
    const float b = y0 + 0.04f;
    const PmProf p[8] = { { 0.0f, b, 0 }, { 0.03f, b, 1 }, { 0.062f, b + 0.045f, 1 }, { 0.036f, b + 0.055f, 0 }, { 0.052f, b + 0.095f, 1 },
                          { 0.032f, b + 0.105f, 0 }, { 0.026f, HR_ARM_WIRE_Y + 0.02f, 0 }, { 0.0f, HR_ARM_WIRE_Y + 0.025f, 0 } };
    const PmProf q[4] = { { 0.0f, b, 0 }, { 0.055f, b + 0.04f, 1 }, { 0.03f, HR_ARM_WIRE_Y + 0.02f, 0 }, { 0.0f, HR_ARM_WIRE_Y + 0.025f, 0 } };
    pm_push(pm); pm_translate(pm, x, 0.0f, 0.0f);
    pm_lathe(pm, L2 ? q : p, L2 ? 4 : 8, segs(pm, 12, 5), 0.0f, 0.0f);
    pm_pop(pm);
    pm->part = 0;
}

/* A timber crossarm 2.4 m long (0.09 by 0.11), its insulators on its top, two steel braces down the pole's face. */
void m_r_arm_timber(Pm *pm) {
    quiet(pm);
    pm_mat(pm, PMAT_HUTIL);
    pm->part = 0;
    bx(pm, -1.2f, -0.055f, -0.045f, 1.2f, 0.055f, 0.045f, 0.006f);
    pm_mat(pm, PMAT_HGALV);
    if (!L2) for (int s = -1; s <= 1; s += 2) {
        const float up[3] = { 0.0f, 0.0f, 1.0f };
        beam(pm, (float)s * 0.62f, -0.05f, 0.06f, 0.0f, -0.68f, HR_TPOLE_R1 + 0.02f, 0.035f, 0.008f, up);
    }
    for (int k = 0; k < HR_ARM_N; ++k) pin_insulator(pm, HR_ARM_X[k], 0.055f);
}

/* A galvanised steel angle crossarm 2.2 m long, its insulators on it, two angle braces down the pole. */
void m_r_arm_steel(Pm *pm) {
    quiet(pm);
    pm_mat(pm, PMAT_HGALV);
    const float L = 1.1f, t = 0.007f, f = 0.075f;
    bx(pm, -L, 0.055f - t, -0.5f * f, L, 0.055f, 0.5f * f, 0.0f);          /* its top flange */
    bx(pm, -L, 0.055f - f, 0.5f * f - t, L, 0.055f, 0.5f * f, 0.0f);      /* its upstand, on the street side */
    if (!L2) {
        bx(pm, -0.09f, -0.12f, -0.5f * f - 0.03f, 0.09f, 0.055f, -0.5f * f, 0.0f);   /* the clamp's plate behind the pole */
        for (int s = -1; s <= 1; s += 2) {
            const float up[3] = { 0.0f, 0.0f, 1.0f };
            beam(pm, (float)s * 0.6f, 0.0f, 0.0f, 0.0f, -0.62f, HR_POLE_R1 + 0.02f, 0.04f, 0.006f, up);
        }
    }
    for (int k = 0; k < HR_ARM_N; ++k) pin_insulator(pm, HR_ARM_X[k], 0.055f);
}

/* A pole transformer: a grey can (its lid domed) on two hangers whose backs are on the pole at z 0, its foot at y 0; two
 * porcelain bushings on its lid. */
void m_r_transformer(Pm *pm) {
    quiet(pm);
    pm_mat(pm, PMAT_HUTIL);
    pm->part = 2;
    const float R = HR_XF_R;
    PmProf p[7] = { { 0.0f, 0.0f, 0 }, { R - 0.02f, 0.0f, 1 }, { R, 0.03f, 1 }, { R, 0.74f, 1 }, { R + 0.012f, 0.76f, 1 }, { R - 0.05f, 0.84f, 0 }, { 0.0f, 0.86f, 0 } };
    pm_push(pm); pm_translate(pm, 0.0f, 0.0f, HR_XF_Z);
    pm_lathe(pm, p, 7, segs(pm, 20, 8), 0.0f, 0.0f);
    pm_pop(pm);
    if (!L2) {   /* cooling ribs down its sides away from the pole */
        for (int k = -2; k <= 2; ++k) {
            const float a = 0.55f * (float)k, x = sinf(a) * R, z = HR_XF_Z + cosf(a) * R;
            pm_push(pm); pm_translate(pm, x, 0.0f, z); pm_rotate_y(pm, a);
            bx(pm, -0.008f, 0.12f, -0.01f, 0.008f, 0.66f, 0.05f, 0.0f);
            pm_pop(pm);
        }
    }
    pm_mat(pm, PMAT_HGALV);
    for (int k = 0; k < 2; ++k) bx(pm, -0.14f, k ? 0.58f : 0.16f, 0.0f, 0.14f, (k ? 0.58f : 0.16f) + 0.07f, HR_XF_Z - R + 0.02f, 0.0f);
    pm_mat(pm, PMAT_HUTIL);
    pm->part = 1;
    for (int k = -1; k <= 1; k += 2) {
        PmProf b[6] = { { 0.0f, 0.80f, 0 }, { 0.04f, 0.80f, 1 }, { 0.045f, 0.84f, 0 }, { 0.03f, 0.87f, 0 }, { 0.022f, HR_XF_H, 0 }, { 0.0f, HR_XF_H + 0.005f, 0 } };
        pm_push(pm); pm_translate(pm, (float)k * 0.1f, 0.0f, HR_XF_Z - 0.04f);
        pm_lathe(pm, b, 6, segs(pm, 10, 5), 0.0f, 0.0f);
        pm_pop(pm);
    }
    pm->part = 0;
}

/* A spool insulator on its bolt along +z from the strap (its waist at z HR_RACK_Z), at height y. */
static void spool(Pm *pm, float x, float y, float z0) {
    pm_mat(pm, PMAT_HGALV);
    cyl_z(pm, z0, z0 + HR_RACK_Z + 0.04f, x, y, 0.008f, segs(pm, 6, 4));
    pm_mat(pm, PMAT_HUTIL);
    pm->part = 1;
    /* (the lathe's axis, local y, turned to +z) */
    const PmProf p[6] = { { 0.0f, 0.025f, 0 }, { 0.036f, 0.025f, 1 }, { 0.036f, 0.04f, 0 }, { 0.026f, HR_RACK_Z, 0 },
                          { 0.036f, HR_RACK_Z + 0.025f, 1 }, { 0.0f, HR_RACK_Z + 0.03f, 0 } };
    pm_push(pm); pm_translate(pm, x, y, z0); pm_rotate_x(pm, HALF_PI);
    pm_lathe(pm, p, 6, segs(pm, 10, 5), 0.0f, 0.0f);
    pm_pop(pm);
    pm->part = 0;
}

/* A secondary rack: a steel strap on the pole's face (z 0), three spools up it every HR_RACK_PITCH from y 0. */
void m_r_rack(Pm *pm) {
    quiet(pm);
    pm_mat(pm, PMAT_HGALV);
    bx(pm, -0.025f, -0.06f, 0.0f, 0.025f, 2.0f * HR_RACK_PITCH + 0.06f, 0.014f, 0.0f);
    if (L2) { bx(pm, -0.03f, -0.03f, 0.014f, 0.03f, 2.0f * HR_RACK_PITCH + 0.03f, HR_RACK_Z + 0.03f, 0.0f); return; }   /* the spools as one */
    for (int k = 0; k < 3; ++k) spool(pm, 0.0f, (float)k * HR_RACK_PITCH, 0.0f);
}

/* A house's drop hook: a plate on the wall (z 0) and a spool out from it, its waist at (0, 0, HR_HOOK_Z). */
void m_r_hook(Pm *pm) {
    quiet(pm);
    pm_mat(pm, PMAT_HGALV);
    bx(pm, -0.035f, -0.035f, 0.0f, 0.035f, 0.035f, 0.01f, 0.0f);
    if (L2) { bx(pm, -0.03f, -0.03f, 0.01f, 0.03f, 0.03f, HR_HOOK_Z + 0.03f, 0.0f); return; }
    spool(pm, 0.0f, 0.0f, 0.0f);
}

/* ---------------------------------------------------------------------------
 * HM6d2: a roof's wear
 * ------------------------------------------------------------------------- */

/* A tarp's height off the covering at (x, z) of its unit square: pressed to the tiles at its weights, billowing between them
 * in folds that run from them, its hem down at its edges. */
static float tarp_h(float x, float z) {
    float press = 1.0f;
    for (int k = 0; k < HR_TARP_NW; ++k) {
        const float dx = (x - HR_TARP_WT[k][0]) / 0.26f, dz = (z - HR_TARP_WT[k][1]) / 0.2f;
        press = fminf(press, 1.0f - expf(-(dx * dx + dz * dz) * 1.6f));
    }
    float edge = fminf(fminf(x + 0.5f, 0.5f - x), fminf(z, 1.0f - z)) / 0.06f;
    edge = edge >= 1.0f ? 1.0f : edge <= 0.0f ? 0.0f : edge * edge * (3.0f - 2.0f * edge);
    /* folds: creases running down and across from the weights, a slack belly below the top row */
    const float f1 = sinf(x * 21.0f + z * 6.0f + 1.3f * sinf(z * 7.0f)), f2 = sinf(x * 9.0f - z * 17.0f + 0.7f);
    const float folds = 0.55f + 0.3f * f1 * f1 + 0.15f * f2;
    const float belly = 0.7f + 0.3f * sinf(z * 3.14159f);
    return 0.004f + edge * (0.006f + 0.04f * press * folds * belly);
}

void m_r_tarp(Pm *pm) {
    quiet(pm);
    pm_mat(pm, PMAT_HTARP);
    pm->part = 0;
    const int nx = L0 ? 18 : L1 ? 9 : 2, nz = L0 ? 16 : L1 ? 8 : 2;
    uint32_t idx[19 * 17];
    for (int j = 0; j <= nz; ++j)
        for (int i = 0; i <= nx; ++i) {
            const float x = -0.5f + (float)i / (float)nx, z = (float)j / (float)nz, e = 0.004f;
            const float y = L2 ? 0.02f * (i > 0 && i < nx && j > 0 && j < nz) + 0.006f : tarp_h(x, z);
            const float hx = L2 ? 0.0f : (tarp_h(x + e, z) - tarp_h(x - e, z)) / (2.0f * e);
            const float hz = L2 ? 0.0f : (tarp_h(x, z + e) - tarp_h(x, z - e)) / (2.0f * e);
            float n[3] = { -hx, 1.0f, -hz };
            const float l = sqrtf(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
            n[0] /= l; n[1] /= l; n[2] /= l;
            const float p[3] = { x, y, z };
            idx[j * (nx + 1) + i] = pm_vert(pm, p, n, x + 0.5f, z);
        }
    for (int j = 0; j < nz; ++j)
        for (int i = 0; i < nx; ++i) {
            const uint32_t a = idx[j * (nx + 1) + i], b = idx[j * (nx + 1) + i + 1], c = idx[(j + 1) * (nx + 1) + i + 1], d = idx[(j + 1) * (nx + 1) + i];
            pm_quad(pm, a, d, c, b);
        }
}

/* A car tyre lying flat: its tread round the outside, its sidewalls rounded into it, the bead round its hole. */
void m_r_tyre(Pm *pm) {
    quiet(pm);
    pm_mat(pm, PMAT_HTARP);
    pm->part = 1;
    const float R = HR_TYRE_R, Ri = HR_TYRE_RI, W = HR_TYRE_W;
    const PmProf p[11] = { { Ri + 0.01f, 0.015f, 1 }, { Ri + 0.05f, 0.0f, 0 }, { R - 0.02f, 0.006f, 0 }, { R - 0.003f, 0.04f, 0 },
                           { R, 0.5f * W, 0 }, { R - 0.003f, W - 0.04f, 0 }, { R - 0.02f, W - 0.006f, 0 }, { Ri + 0.05f, W, 0 },
                           { Ri + 0.01f, W - 0.015f, 1 }, { Ri, 0.5f * W, 0 }, { Ri + 0.01f, 0.015f, 1 } };
    /* (further off its section a box with its corners cut, then a plain box) */
    const PmProf p1[7] = { { Ri, 0.0f, 1 }, { R - 0.02f, 0.0f, 1 }, { R, 0.04f, 1 }, { R, W - 0.04f, 1 }, { R - 0.02f, W, 1 },
                           { Ri, W, 1 }, { Ri, 0.0f, 1 } };
    const PmProf p2[5] = { { Ri, 0.0f, 1 }, { R, 0.0f, 1 }, { R, W, 1 }, { Ri, W, 1 }, { Ri, 0.0f, 1 } };
    if (L0) pm_lathe(pm, p, 11, 24, 0.0f, 0.0f);
    else if (L1) pm_lathe(pm, p1, 7, 14, 0.0f, 0.0f);
    else pm_lathe(pm, p2, 5, 7, 0.0f, 0.0f);
    pm->part = 0;
}

/* A filled sandbag lying flat: a pillow of woven sacking, its tied end tucked under. */
void m_r_sandbag(Pm *pm) {
    quiet(pm);
    pm_mat(pm, PMAT_HTARP);
    pm->part = 2;
    const float c[3] = { 0.0f, 0.5f * HR_SANDBAG_H, 0.0f }, h[3] = { 0.5f * HR_SANDBAG_W, 0.5f * HR_SANDBAG_H, 0.5f * HR_SANDBAG_D };
    pm_bbox(pm, c, h, L2 ? 0.0f : 0.055f, L0 ? 3 : 1);
    pm->part = 0;
}

/* A concrete block lying on its side. */
void m_r_block(Pm *pm) {
    quiet(pm);
    pm_mat(pm, PMAT_HCEMENT);
    bx(pm, -0.5f * HR_BLOCK_W, 0.0f, -0.5f * HR_BLOCK_D, 0.5f * HR_BLOCK_W, HR_BLOCK_H, 0.5f * HR_BLOCK_D, L0 ? 0.006f : 0.0f);
}
