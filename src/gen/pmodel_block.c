#include "pmodel_retrofit.h"
#include "mathlib.h"
#include <math.h>
#include <string.h>

/* ===========================================================================
 * The blocks' regional kits (residential roadmap HM8b2, ~/.claude/plans/residential-buildings.md "HM8b2"; the picks in
 * docs/reference/residential/blocks_*.jpg: A4's glazed-in patchwork, A5's gas main, A6's boxed-in balconies, A14's poles
 * out of the windows, A22's and A23's grilles and box cages, D8's and G2's condensers, E2's water towers, E3's fibre-cement
 * tank, G3's cages and cables). Frames in pmodel_retrofit.h ("HM8b2").
 *
 * Materials: PMAT_HOWN, the owners' things (the vertex's piece: 0 a light's frame, 1 a sheet or board panel, 2 the gas main's
 * yellow paint, 3 fibre-cement, 4 a water tower's staves, 5 a condenser's casing, 6 a fan's dark recess, 7 a water tower's
 * roof; the instance's part the owner's kind and colour: HOWN_*), PMAT_HYARD's painted steel for bars (the part its paint),
 * PMAT_HGALV for brackets, frames and poles, PMAT_HIRON for hoops and a fan's guard, its piece 8 for the lights' glass, PMAT_HCOPPER
 * for a condenser's valves, PMAT_HYARD's black plastic for cables, PMAT_HFENCE's timber for the bearers.
 * ========================================================================= */

#define L0 (pm->lod == PM_LOD0)
#define L1 (pm->lod == PM_LOD1)
#define L2 (pm->lod == PM_LOD2)
#ifndef PI_F
#define PI_F 3.14159265f
#endif

static void quiet(Pm *pm) { pm->support = 0.0f; pm->maxlen = 0.0f; }
static void bx(Pm *pm, float x0, float y0, float z0, float x1, float y1, float z1, float bevel) {
    const float c[3] = { 0.5f * (x0 + x1), 0.5f * (y0 + y1), 0.5f * (z0 + z1) };
    const float h[3] = { 0.5f * fabsf(x1 - x0), 0.5f * fabsf(y1 - y0), 0.5f * fabsf(z1 - z0) };
    pm_bbox(pm, c, h, L2 ? 0.0f : bevel, 1);
}
/* a cylinder along local x from x0 to x1 at (y, z) */
static void cyl_x(Pm *pm, float x0, float x1, float y, float z, float r, int segs) {
    pm_push(pm);
    pm_translate(pm, x0, y, z);
    pm_rotate_z(pm, -0.5f * PI_F);
    pm_cyl(pm, 0.0f, x1 - x0, r, segs);
    pm_pop(pm);
}
static int sg(const Pm *pm, int base, int least) { return pm_segs(pm, base, least); }

/* ---------------------------------------------------------- enclosures --- */

/* An enclosed balcony's lights (A4): a frame round the whole (its sides and sill a little heavier), a mullion, a transom with
 * top lights over it, the glass set in the frame's middle; x 0..1, y 0..1 stretched, centred on z 0. */
void m_r_enc_lights(Pm *pm) {
    quiet(pm);
    const float D = 0.5f * HB_FRAME, t = 0.055f, tm = 0.045f, ty = 0.74f;
    pm_mat(pm, PMAT_HOWN);
    pm->part = 0;
    if (L2) {
        bx(pm, 0.0f, 0.0f, -D, 1.0f, t, D, 0.0f);
        bx(pm, 0.0f, 1.0f - t, -D, 1.0f, 1.0f, D, 0.0f);
        pm->part = 8;   /* its glass (piece 8: dark, a room lit behind some) */
        bx(pm, 0.0f, t, -0.004f, 1.0f, 1.0f - t, 0.004f, 0.0f);
        pm->part = 0;
        return;
    }
    bx(pm, 0.0f, 0.0f, -D, 1.0f, t, D, 0.0f);                      /* the sill */
    bx(pm, 0.0f, 1.0f - t, -D, 1.0f, 1.0f, D, 0.0f);               /* the head */
    bx(pm, 0.0f, t, -D, t, 1.0f - t, D, 0.0f);                     /* the jambs */
    bx(pm, 1.0f - t, t, -D, 1.0f, 1.0f - t, D, 0.0f);
    bx(pm, 0.5f - 0.5f * tm, t, -D * 0.8f, 0.5f + 0.5f * tm, 1.0f - t, D * 0.8f, 0.0f);   /* the mullion */
    bx(pm, t, ty - 0.5f * tm, -D * 0.8f, 1.0f - t, ty + 0.5f * tm, D * 0.8f, 0.0f);       /* the transom */
    if (L0) {
        /* the opening lights' sashes inside the frame (a step proud of the fixed glass), one each side under the transom */
        const float s = 0.025f;
        for (int k = 0; k < 2; ++k) {
            const float x0 = k ? 0.5f + 0.5f * tm : t, x1 = k ? 1.0f - t : 0.5f - 0.5f * tm;
            bx(pm, x0, t, D * 0.2f, x1, t + s, D * 0.75f, 0.0f);
            bx(pm, x0, ty - 0.5f * tm - s, D * 0.2f, x1, ty - 0.5f * tm, D * 0.75f, 0.0f);
            bx(pm, x0, t + s, D * 0.2f, x0 + s, ty - 0.5f * tm - s, D * 0.75f, 0.0f);
            bx(pm, x1 - s, t + s, D * 0.2f, x1, ty - 0.5f * tm - s, D * 0.75f, 0.0f);
        }
    }
    pm->part = 8;   /* its glass (piece 8) */
    bx(pm, t, t, -0.004f, 1.0f - t, 1.0f - t, 0.004f, 0.0f);
    pm->part = 0;
}

/* Its sheet or board panel: the panel, a capping over its top (a lip out over its face), its foot's edge. */
void m_r_enc_sheet(Pm *pm) {
    quiet(pm);
    pm_mat(pm, PMAT_HOWN);
    pm->part = 1;
    bx(pm, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, HB_SHEET, 0.0f);
    if (L2) { pm->part = 0; return; }
    bx(pm, -0.005f, 0.97f, -0.01f, 1.005f, 1.02f, HB_SHEET + 0.02f, L0 ? 0.004f : 0.0f);   /* the capping */
    if (L0) bx(pm, 0.0f, 0.0f, HB_SHEET, 1.0f, 0.025f, HB_SHEET + 0.008f, 0.0f);           /* the foot's flashing */
    pm->part = 0;
}

/* A bar panel (cages, grilles: G3, A22, A23): a flat frame round it, uprights at a metre panel's pitch, a rail across. */
void m_r_bars(Pm *pm) {
    quiet(pm);
    pm_mat(pm, PMAT_HYARD);
    pm->part = 0;
    const float t = 0.03f, Z = HB_BAR, b = 0.012f;
    bx(pm, 0.0f, 0.0f, 0.0f, 1.0f, t, Z, 0.0f);
    bx(pm, 0.0f, 1.0f - t, 0.0f, 1.0f, 1.0f, Z, 0.0f);
    bx(pm, 0.0f, t, 0.0f, t, 1.0f - t, Z, 0.0f);
    bx(pm, 1.0f - t, t, 0.0f, 1.0f, 1.0f - t, Z, 0.0f);
    const int n = L0 ? 9 : L1 ? 5 : 3;
    for (int k = 1; k < n; ++k) {
        const float x = (float)k / (float)n;
        bx(pm, x - 0.5f * b, t, 0.3f * Z, x + 0.5f * b, 1.0f - t, 0.7f * Z, 0.0f);
    }
    if (!L2) bx(pm, t, 0.5f - 0.5f * t, 0.1f * Z, 1.0f - t, 0.5f + 0.5f * t, 0.9f * Z, 0.0f);
}

/* ---------------------------------------------------------- condensers --- */

/* A condenser (D8, G2): a casing (bevelled near), its front panel round the fan's hole, the fan's recess behind it (piece 6: the
 * shader paints its blades and its guard's rings and spokes round (HB_FAN_X, HB_FAN_Y) in the recess face's uv, the module's
 * metres), a grille of louvres right of the fan, its valves on its +x side */
void m_r_ac_block(Pm *pm) {
    quiet(pm);
    const float hw = 0.5f * HR_AC_W, H = HR_AC_H, D = HR_AC_D;
    const float fx = HB_FAN_X, fy = HB_FAN_Y, e = HB_FAN_R + 0.01f, zb = D - 0.09f;
    pm_mat(pm, PMAT_HOWN);
    pm->part = 5;
    if (L2) {
        bx(pm, -hw, 0.0f, 0.0f, hw, H, D, 0.0f);
        pm->part = 0;
        return;
    }
    {   /* the casing behind its front panel */
        const float c[3] = { 0.0f, 0.5f * H, 0.5f * zb }, h[3] = { hw, 0.5f * H, 0.5f * zb };
        pm_bbox(pm, c, h, L0 ? 0.012f : 0.0f, 1);
    }
    /* the front panel round the fan's square hole, as four plates */
    bx(pm, -hw, 0.0f, zb, hw, fy - e, D, 0.0f);
    bx(pm, -hw, fy + e, zb, hw, H, D, 0.0f);
    bx(pm, -hw, fy - e, zb, fx - e, fy + e, D, 0.0f);
    bx(pm, fx + e, fy - e, zb, hw, fy + e, D, 0.0f);
    /* the fan's recess, its face 50 mm behind the panel's */
    pm->part = 6;
    bx(pm, fx - e, fy - e, zb, fx + e, fy + e, D - 0.05f, 0.0f);
    if (L0) {   /* the louvred grille right of the fan: slats proud of the face */
        pm->part = 5;
        for (int k = 0; k < 5; ++k) {
            const float y = 0.12f + 0.07f * (float)k;
            bx(pm, fx + e + 0.04f, y, D, hw - 0.04f, y + 0.012f, D + 0.006f, 0.0f);
        }
        /* the valves: two stubs and their caps on the +x side, near the foot */
        pm_mat(pm, PMAT_HCOPPER);
        pm->part = 0;
        for (int k = 0; k < 2; ++k)
            cyl_x(pm, hw - 0.005f, hw + 0.045f, 0.07f + 0.055f * (float)k, 0.6f * D, 0.009f + 0.004f * (float)k, sg(pm, 8, 4));
    }
    pm->part = 0;
}

/* A window unit (North America): its body through the window's lower part, a grille on its outer face, louvres on its sides,
 * the curtains (dark panels) closing the gap either side to the frame, a bracket under its outer half. */
void m_r_window_ac(Pm *pm) {
    quiet(pm);
    const float hw = 0.5f * HB_WAC_W, H = HB_WAC_H, z0 = -HB_WAC_IN, z1 = HB_WAC_OUT;
    pm_mat(pm, PMAT_HOWN);
    pm->part = 5;
    bx(pm, -hw, 0.0f, z0, hw, H, z1, L0 ? 0.01f : 0.0f);
    if (L2) { pm->part = 0; return; }
    /* the front's grille (bars across it) */
    const int n = L0 ? 7 : 3;
    for (int k = 0; k < n; ++k) {
        const float y = 0.06f + (H - 0.12f) * ((float)k + 0.5f) / (float)n;
        bx(pm, -hw + 0.04f, y - 0.008f, z1, hw - 0.04f, y + 0.008f, z1 + 0.008f, 0.0f);
    }
    if (L0)   /* its sides' louvres, outside the window */
        for (int s = -1; s <= 1; s += 2)
            for (int k = 0; k < 4; ++k) {
                const float z = 0.06f + 0.06f * (float)k, x = (float)s * hw;
                bx(pm, s < 0 ? x - 0.006f : x, 0.12f, z, s < 0 ? x : x + 0.006f, H - 0.08f, z + 0.025f, 0.0f);
            }
    /* the bracket: a leg from under its outer front back to the wall under the sill */
    pm->part = 0;
    pm_mat(pm, PMAT_HGALV);
    for (int s = -1; s <= 1; s += 2) {
        const float x = (float)s * (hw - 0.08f);
        bx(pm, x - 0.012f, -0.025f, 0.0f, x + 0.012f, 0.0f, z1 - 0.03f, 0.0f);
        const float a[3] = { x, -0.28f, 0.01f }, b[3] = { x, -0.02f, z1 - 0.06f };
        pm_beam(pm, a, b, 0.02f, 0.02f, 0.0f, NULL);
    }
    /* the side curtains (the casing's off-white plastic concertinas inside the window, to the frame: piece 5) */
    pm_mat(pm, PMAT_HOWN);
    pm->part = 5;
    for (int s = -1; s <= 1; s += 2) {
        const float x0 = s < 0 ? -hw - 0.22f : hw, x1 = s < 0 ? -hw : hw + 0.22f;
        bx(pm, x0, 0.0f, -0.03f, x1, H - 0.02f, -0.01f, 0.0f);
    }
    pm->part = 0;
}

/* ---------------------------------------------------------------- tanks --- */

/* E3: a fibre-cement tank, a rounded box with a groove under its lip and a lid, on two timber bearers. */
void m_r_tank_fibre(Pm *pm) {
    quiet(pm);
    const float W = HB_FIBRE_W, Dp = HB_FIBRE_D, H = HB_FIBRE_H, bh = 0.12f;
    pm_mat(pm, PMAT_HFENCE);
    pm->part = 1;
    for (int s = -1; s <= 1; s += 2) bx(pm, -0.5f * W, 0.0f, (float)s * 0.28f * Dp - 0.06f, 0.5f * W, bh, (float)s * 0.28f * Dp + 0.06f, 0.0f);
    pm_mat(pm, PMAT_HOWN);
    pm->part = 3;
    const float c[3] = { 0.0f, bh + 0.5f * (H - bh - 0.06f), 0.0f }, h[3] = { 0.5f * W, 0.5f * (H - bh - 0.06f), 0.5f * Dp };
    pm_bbox(pm, c, h, L2 ? 0.0f : 0.07f, L0 ? 3 : 1);
    if (L2) { pm->part = 0; return; }
    /* the lid, a little in from the rim, and the groove's lip round it */
    const float c2[3] = { 0.0f, H - 0.04f, 0.0f }, h2[3] = { 0.5f * W - 0.04f, 0.03f, 0.5f * Dp - 0.04f };
    pm_bbox(pm, c2, h2, L0 ? 0.02f : 0.0f, 1);
    if (L0) {
        const float c3[3] = { 0.0f, H - 0.15f, 0.0f }, h3[3] = { 0.5f * W + 0.008f, 0.02f, 0.5f * Dp + 0.008f };
        pm_bbox(pm, c3, h3, 0.012f, 1);
    }
    pm->part = 0;
}

/* E2: a water tower's tank: staves (a cylinder narrowing a little to its top; piece 4, the shader drawing the staves' joints and
 * the steel hoops round them, closer at the foot), a floor's rim proud at its foot, a cone roof over it with a hatch and a vent
 * at its peak. */
void m_r_wt_tank(Pm *pm) {
    quiet(pm);
    const float R0 = HB_WT_R, R1 = HB_WT_R * 0.95f, H = HB_WT_H, RF = HB_WT_ROOF;
    const int segs = L0 ? 20 : L1 ? 12 : 8;
    pm_mat(pm, PMAT_HOWN);
    pm->part = 4;
    {
        /* the staves (piece 4): a lathe up the tapered side, its foot and top closed */
        const PmProf P[4] = { { 0.0f, 0.0f, 1 }, { R0, 0.0f, 1 }, { R1, H, 1 }, { 0.0f, H, 1 } };
        pm_lathe(pm, P, 4, segs, 0.0f, 0.0f);
    }
    /* the roof (piece 7): a cone over the staves' top, its eaves a little out */
    pm->part = 7;
    {
        const PmProf P[3] = { { 0.0f, H - 0.02f, 1 }, { R1 + 0.12f, H - 0.02f, 1 }, { 0.0f, H + RF, 1 } };
        pm_lathe(pm, P, 3, segs, 0.0f, 0.0f);
    }
    pm->part = 0;
    if (L2) return;
    /* (its hoops painted on the staves: the shader's, in their uv: metres round and up the profile) */
    /* the floor's rim at its foot (timber, as the staves): a disc a little wider */
    pm_mat(pm, PMAT_HOWN);
    pm->part = 4;
    {
        const PmProf P[4] = { { 0.0f, -0.18f, 1 }, { R0 + 0.06f, -0.18f, 1 }, { R0 + 0.06f, 0.0f, 1 }, { 0.0f, 0.0f, 1 } };
        pm_lathe(pm, P, 4, segs, 0.0f, 0.0f);
    }
    pm->part = 0;
    /* the hatch on the roof's slope and a vent at its peak */
    pm_mat(pm, PMAT_HGALV);
    pm_push(pm);   /* the vent: an upright stub out of the peak, a cap over it */
    pm_translate(pm, 0.0f, H + RF - 0.06f, 0.0f);
    pm_cyl(pm, 0.0f, 0.24f, 0.06f, sg(pm, 8, 5));
    pm_cyl(pm, 0.22f, 0.27f, 0.12f, sg(pm, 8, 5));
    pm_pop(pm);
    {
        pm_push(pm);
        pm_translate(pm, 0.0f, H + 0.45f * RF, -0.5f * R1);
        pm_rotate_x(pm, -atanf(RF / R1));
        bx(pm, -0.3f, -0.02f, -0.25f, 0.3f, 0.05f, 0.25f, 0.0f);
        pm_pop(pm);
    }
}

/* Its steel frame: four legs (square steel) at the corners of HB_WT_FRAME, HB_WT_LEGS tall, cross-braced in each face with a
 * girt half way, a ring of beams at the top under the tank and joists across. */
void m_r_wt_frame(Pm *pm) {
    quiet(pm);
    pm_mat(pm, PMAT_HGALV);
    const float h = 0.5f * HB_WT_FRAME, s = 0.14f, T = HB_WT_LEGS;
    const float C[4][2] = { { -h, -h }, { h, -h }, { h, h }, { -h, h } };
    for (int i = 0; i < 4; ++i) bx(pm, C[i][0] - 0.5f * s, 0.0f, C[i][1] - 0.5f * s, C[i][0] + 0.5f * s, T, C[i][1] + 0.5f * s, 0.0f);
    /* the top's beams round it and across */
    for (int k = 0; k < 2; ++k) {
        const float zz = k ? h : -h;
        bx(pm, -h - 0.12f, T - 0.25f, zz - 0.09f, h + 0.12f, T, zz + 0.09f, 0.0f);
        bx(pm, zz - 0.09f, T - 0.25f, -h - 0.12f, zz + 0.09f, T, h + 0.12f, 0.0f);
    }
    if (L2) return;
    bx(pm, -h, T - 0.2f, -0.07f, h, T, 0.07f, 0.0f);
    bx(pm, -0.07f, T - 0.2f, -h, 0.07f, T, h, 0.0f);
    for (int f = 0; f < 4; ++f) {
        const float *p = C[f], *q = C[(f + 1) & 3];
        const float a[3] = { p[0], 0.15f, p[1] }, b[3] = { q[0], T - 0.3f, q[1] };
        const float c[3] = { q[0], 0.15f, q[1] }, d[3] = { p[0], T - 0.3f, p[1] };
        pm_beam(pm, a, b, 0.04f, 0.04f, 0.0f, NULL);
        pm_beam(pm, c, d, 0.04f, 0.04f, 0.0f, NULL);
        if (L0) {
            const float g0[3] = { p[0], 0.5f * T, p[1] }, g1[3] = { q[0], 0.5f * T, q[1] };
            pm_beam(pm, g0, g1, 0.08f, 0.08f, 0.0f, NULL);
        }
    }
}

/* ---------------------------------------------------------------- pipes --- */

/* A5's gas main: yellow steel, along x. */
void m_r_gas_main(Pm *pm) {
    quiet(pm);
    pm_mat(pm, PMAT_HOWN);
    pm->part = 2;
    cyl_x(pm, 0.0f, 1.0f, 0.0f, 0.0f, HB_GAS_R, sg(pm, 10, 5));
    pm->part = 0;
}
/* Its bend: a quarter round (in along +x to (-R, 0), out heading +y from (0, R)), a collar at each end. */
void m_r_gas_bend(Pm *pm) {
    quiet(pm);
    pm_mat(pm, PMAT_HOWN);
    pm->part = 2;
    const float R = HB_GAS_BEND;
    PmPath pa;
    pm_path_init(&pa, 16);
    const float c[3] = { -R, R, 0.0f }, ex[3] = { 1.0f, 0.0f, 0.0f }, ey[3] = { 0.0f, 1.0f, 0.0f };
    pm_path_arc(&pa, c, ex, ey, R, -0.5f * PI_F, 0.0f, L0 ? 6 : L1 ? 3 : 2);
    pm_tube(pm, &pa, HB_GAS_R, L0 ? 8 : 6, 0);
    pm_path_free(&pa);
    if (L2) { pm->part = 0; return; }
    if (L0) {   /* its welded collars */
        cyl_x(pm, -R - 0.03f, -R + 0.03f, 0.0f, 0.0f, HB_GAS_R + 0.008f, 8);
        pm_push(pm);
        pm_translate(pm, 0.0f, R, 0.0f);
        pm_cyl(pm, -0.03f, 0.03f, HB_GAS_R + 0.008f, 8);
        pm_pop(pm);
    }
    pm->part = 0;
}

/* A bundle of black cables (A23, G3), each with its own sag, a few centimetres apart. */
void m_r_cables(Pm *pm) {
    quiet(pm);
    pm_mat(pm, PMAT_HYARD);
    pm->part = 3;
    const int n = L0 ? 3 : L1 ? 2 : 1, seg = L0 ? 10 : L1 ? 6 : 3;
    for (int k = 0; k < n; ++k) {
        const float z = 0.012f * (float)k, sag = HB_CABLE_SAG * (0.8f + 0.18f * (float)k), r = k == 0 ? 0.009f : 0.0055f;
        const float a[3] = { 0.0f, -0.004f * (float)k, z }, b[3] = { 1.0f, -0.004f * (float)k, z };
        PmPath pa;
        pm_path_init(&pa, seg + 2);
        pm_path_catenary(&pa, a, b, sag, seg);
        pm_tube(pm, &pa, r, L0 ? 5 : 3, 0);
        pm_path_free(&pa);
    }
    pm->part = 0;
}

/* Poles out of a window (A14; bare): two brackets on the wall under a sill, three poles laid in them out to HB_POLE_L,
 * rising a little. */
void m_r_poles(Pm *pm) {
    quiet(pm);
    pm_mat(pm, PMAT_HGALV);
    const float L = HB_POLE_L;
    for (int s = -1; s <= 1; s += 2) {
        const float x = (float)s * 0.35f;
        bx(pm, x - 0.02f, -0.18f, 0.0f, x + 0.02f, -0.12f, 0.16f, 0.0f);   /* the holder's arm */
        if (!L2) bx(pm, x - 0.03f, -0.24f, 0.0f, x + 0.03f, -0.06f, 0.008f, 0.0f);   /* its plate */
    }
    const int n = L2 ? 1 : 3;
    for (int k = 0; k < n; ++k) {
        const float x = n == 1 ? 0.0f : -0.2f + 0.2f * (float)k;
        PmPath pa;
        pm_path_init(&pa, 3);
        pm_path_add(&pa, x, -0.11f, 0.02f, 0);
        pm_path_add(&pa, x + 0.04f * (float)(k - 1), -0.11f + 0.12f * L * 0.12f, L, 0);
        pm_tube(pm, &pa, 0.016f, L0 ? 6 : 4, 1);
        pm_path_free(&pa);
    }
}

/* ===========================================================================
 * HM8b3: the blocks' bin stores' bins and doors (~/.claude/plans/residential-buildings.md "HM8b3"). Bins in PMAT_HBIN (the
 * vertex's piece: 0 the body, 1 the lid, 2 a tyre, 3 dark steel; the body's and lid's colours the instance's part, BC_* as
 * HM6c2's), standing on y 0 centred, their fronts +z, their lids' hinges at -z.
 * ========================================================================= */

/* the castors under a big bin: a swivel's plate and fork (dark steel) and its wheel (a tyre) at each corner */
static void castors(Pm *pm, float hx, float hz, float top) {
    for (int sx = -1; sx <= 1; sx += 2)
        for (int sz = -1; sz <= 1; sz += 2) {
            const float x = (float)sx * hx, z = (float)sz * hz;
            pm->part = 3;
            bx(pm, x - 0.06f, top - 0.02f, z - 0.06f, x + 0.06f, top, z + 0.06f, 0.0f);
            if (L0) {
                bx(pm, x - 0.035f, 0.07f, z - 0.012f, x - 0.025f, top - 0.02f, z + 0.012f, 0.0f);
                bx(pm, x + 0.025f, 0.07f, z - 0.012f, x + 0.035f, top - 0.02f, z + 0.012f, 0.0f);
            }
            pm->part = 2;
            if (L2) bx(pm, x - 0.022f, 0.0f, z - 0.07f, x + 0.022f, 0.15f, z + 0.07f, 0.0f);
            else cyl_x(pm, x - 0.022f, x + 0.022f, 0.075f, z, 0.075f, sg(pm, 10, 6));
        }
}

/* An 1100 litre bin (Britain's, Europe's): a moulded or steel body flaring from its castors to its rim, side pins for the lorry's
 * arms, handles at its ends, a comb bar across its front; its lid flat (dome 0) or Central Europe's domed steel one. */
static void eurobin(Pm *pm, int dome) {
    quiet(pm);
    pm_mat(pm, PMAT_HBIN);
    const float hx = 0.5f * HB_EURO_W - 0.12f, hz = 0.5f * HB_EURO_D - 0.12f, y0 = 0.2f, ry = HB_EURO_H - 0.08f;
    const int s = sg(pm, 16, 4);
    pm->part = 0;
    {
        const PmProf p[6] = { { 0.0f, y0, 0 }, { 0.05f, y0, 1 }, { 0.10f, ry - 0.03f, 0 }, { 0.12f, ry, 1 }, { 0.12f, ry + 0.035f, 1 },
                              { 0.0f, ry + 0.035f, 0 } };
        const PmProf q[4] = { { 0.0f, y0, 0 }, { 0.06f, y0, 1 }, { 0.12f, ry + 0.035f, 1 }, { 0.0f, ry + 0.035f, 0 } };
        pm_lathe(pm, L2 ? q : p, L2 ? 4 : 6, s, hx, hz);
    }
    pm->part = 1;
    {
        const float t = ry + 0.035f;
        if (dome) {
            const PmProf p[5] = { { 0.0f, t, 0 }, { 0.13f, t, 1 }, { 0.12f, t + 0.08f, 0 }, { 0.07f, t + 0.17f, 0 }, { 0.0f, t + 0.20f, 0 } };
            pm_lathe(pm, p, 5, s, hx, hz);
        } else {
            const PmProf p[4] = { { 0.0f, t, 0 }, { 0.135f, t, 1 }, { 0.13f, t + 0.05f, 1 }, { 0.0f, t + 0.05f, 0 } };
            pm_lathe(pm, p, 4, s, hx, hz);
        }
    }
    if (!L2) bx(pm, -0.18f, ry - 0.02f, hz + 0.12f, 0.18f, ry + 0.05f, hz + 0.16f, 0.006f);   /* the lid's front grip */
    pm->part = 3;
    const float pin = hx + 0.12f;
    cyl_x(pm, -pin - 0.07f, -pin + 0.01f, ry - 0.42f, 0.0f, 0.035f, sg(pm, 10, 4));   /* the side pins */
    cyl_x(pm, pin - 0.01f, pin + 0.07f, ry - 0.42f, 0.0f, 0.035f, sg(pm, 10, 4));
    if (!L2) {
        bx(pm, -0.45f, ry - 0.30f, hz + 0.11f, 0.45f, ry - 0.24f, hz + 0.15f, 0.006f);   /* the comb bar */
        for (int k = -1; k <= 1; k += 2) {   /* handles on its ends */
            const float x = (float)k * (hx + 0.12f);
            bx(pm, x - 0.02f, ry - 0.2f, -0.25f, x + 0.02f, ry - 0.16f, 0.25f, 0.004f);
        }
    }
    castors(pm, hx - 0.02f, hz - 0.02f, y0);
    pm->part = 0;
}
void m_r_eurobin(Pm *pm) { eurobin(pm, 0); }
void m_r_eurobin_dome(Pm *pm) { eurobin(pm, 1); }

/* Southern Europe's street container (a side-loader's 2400 litres): a tall moulded body on four feet, its curved lid in two halves,
 * a foot pedal at its front, the lifting pin on its top. */
void m_r_container(Pm *pm) {
    quiet(pm);
    pm_mat(pm, PMAT_HBIN);
    const float hx = 0.5f * HB_CONT_W - 0.1f, hz = 0.5f * HB_CONT_D - 0.1f, y0 = 0.1f, ry = HB_CONT_H - 0.2f;
    const int s = sg(pm, 20, 8);
    pm->part = 0;
    {
        const PmProf p[5] = { { 0.0f, y0, 0 }, { 0.06f, y0, 1 }, { 0.10f, ry, 0 }, { 0.10f, ry + 0.03f, 1 }, { 0.0f, ry + 0.03f, 0 } };
        pm_lathe(pm, p, 5, s, hx, hz);
    }
    pm->part = 1;
    {
        const float t = ry + 0.03f;
        const PmProf p[5] = { { 0.0f, t, 0 }, { 0.11f, t, 1 }, { 0.09f, t + 0.08f, 0 }, { 0.04f, t + 0.15f, 0 }, { 0.0f, t + 0.17f, 0 } };
        pm_lathe(pm, p, 5, s, hx, hz * 0.9f);
        if (!L2) bx(pm, -0.006f, t + 0.02f, -hz, 0.006f, t + 0.18f, hz, 0.0f);   /* the halves' joint */
    }
    pm->part = 3;
    for (int sx = -1; sx <= 1; sx += 2)
        for (int sz = -1; sz <= 1; sz += 2)
            bx(pm, (float)sx * (hx - 0.05f) - 0.06f, 0.0f, (float)sz * (hz - 0.05f) - 0.06f, (float)sx * (hx - 0.05f) + 0.06f, y0 + 0.01f,
               (float)sz * (hz - 0.05f) + 0.06f, 0.0f);
    bx(pm, -0.16f, 0.12f, hz + 0.08f, 0.16f, 0.16f, hz + 0.3f, 0.006f);   /* the pedal */
    if (!L2) {
        bx(pm, -0.03f, 0.16f, hz + 0.08f, 0.03f, ry - 0.1f, hz + 0.12f, 0.0f);   /* its rod up to the lid */
        cyl_x(pm, -0.18f, 0.18f, HB_CONT_H + 0.02f, 0.0f, 0.04f, sg(pm, 10, 4));   /* the lifting pin */
        bx(pm, -0.04f, ry + 0.15f, -0.04f, 0.04f, HB_CONT_H, 0.04f, 0.0f);
    }
    pm->part = 0;
}

/* A front-load dumpster (North America's; the Middle East's and Africa's skips): a steel box on skids, its front raked back at the
 * foot, fork pockets along its sides, two plastic lids. */
void m_r_dumpster(Pm *pm) {
    quiet(pm);
    pm_mat(pm, PMAT_HBIN);
    const float hx = 0.5f * HB_DUMP_W, hz = 0.5f * HB_DUMP_D, H = HB_DUMP_H;
    pm->part = 0;
    bx(pm, -hx, 0.1f, -hz, hx, H, hz - 0.25f, 0.01f);   /* the box */
    {   /* the front raked from its foot: a wedge as a box turned about x */
        pm_push(pm);
        pm_translate(pm, 0.0f, 0.1f, hz - 0.25f);
        pm_rotate_x(pm, -0.2f);
        bx(pm, -hx, 0.0f, -0.25f, hx, H - 0.05f, 0.0f, 0.01f);
        pm_pop(pm);
    }
    if (!L2) bx(pm, -hx - 0.03f, H - 0.06f, -hz - 0.03f, hx + 0.03f, H, hz + 0.03f, 0.005f);   /* the top's rim */
    if (L0) {   /* the ribs down its sides */
        for (int k = -1; k <= 1; ++k)
            for (int sd = -1; sd <= 1; sd += 2)
                bx(pm, (float)sd * hx - 0.02f, 0.15f, (float)k * 0.35f - 0.03f, (float)sd * hx + 0.02f, H - 0.06f, (float)k * 0.35f + 0.03f, 0.0f);
    }
    pm->part = 3;
    for (int sd = -1; sd <= 1; sd += 2) {
        bx(pm, (float)sd * (hx - 0.25f) - 0.05f, 0.0f, -hz, (float)sd * (hx - 0.25f) + 0.05f, 0.1f, hz - 0.1f, 0.0f);   /* skids */
        bx(pm, (float)sd * hx - 0.02f + (float)sd * 0.02f, 0.75f, -hz + 0.1f, (float)sd * hx + (float)sd * 0.14f, 0.92f, hz - 0.2f, 0.006f);   /* fork pockets */
    }
    pm->part = 1;
    for (int k = 0; k < 2; ++k) {   /* the lids, each half its length, hinged at the back, lying a little up from it */
        const float x0 = k ? 0.01f : -hx - 0.02f, x1 = k ? hx + 0.02f : -0.01f;
        pm_push(pm);
        pm_translate(pm, 0.0f, H + 0.005f, -hz - 0.04f);
        pm_rotate_x(pm, 0.03f);
        bx(pm, x0, 0.0f, 0.0f, x1, 0.05f, 2.0f * hz + 0.08f, 0.008f);
        pm_pop(pm);
    }
    pm->part = 0;
}

/* A louvred steel door leaf (Britain's bin stores): x 0..1 (its width), y 0..1 (its height), its face +z from z 0 to HB_LOUVRE_T; a
 * frame of stiles and rails, slats raked down and out between them, a locking handle on its free edge (x 1); PMAT_HYARD painted
 * (the part its paint) */
void m_r_louvre_door(Pm *pm) {
    quiet(pm);
    pm_mat(pm, PMAT_HYARD);
    const float T = HB_LOUVRE_T, st = 0.06f, rl = 0.07f;
    bx(pm, 0.0f, 0.0f, 0.0f, st, 1.0f, T, 0.0f);
    bx(pm, 1.0f - st, 0.0f, 0.0f, 1.0f, 1.0f, T, 0.0f);
    bx(pm, st, 0.0f, 0.0f, 1.0f - st, rl, T, 0.0f);
    bx(pm, st, 1.0f - rl, 0.0f, 1.0f - st, 1.0f, T, 0.0f);
    const int n = L0 ? 16 : L1 ? 10 : 0;
    if (!n) { bx(pm, st, rl, 0.3f * T, 1.0f - st, 1.0f - rl, 0.7f * T, 0.0f); return; }
    const float span = 1.0f - 2.0f * rl, step = span / (float)n;
    for (int k = 0; k < n; ++k) {
        pm_push(pm);
        pm_translate(pm, 0.0f, rl + step * ((float)k + 0.5f), 0.5f * T);
        pm_rotate_x(pm, -0.7f);
        bx(pm, st, -0.5f * step * 1.15f, -0.004f, 1.0f - st, 0.5f * step * 1.15f, 0.004f, 0.0f);
        pm_pop(pm);
    }
    if (!L2) bx(pm, 1.0f - st - 0.02f, 0.47f, T, 1.0f - st + 0.01f, 0.53f, T + 0.04f, 0.0f);   /* the handle */
}
