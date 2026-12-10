#include "pmodel_retrofit.h"
#include "mathlib.h"
#include <math.h>
#include <string.h>

/* ===========================================================================
 * Sheds and yard things (residential roadmap HM7b2, ~/.claude/plans/residential-buildings.md "HM7b2"; the HM7b reference
 * board, docs/reference/residential/back_*.jpg: Britain's timber apex shed back_uk_7, North America's gambrel back_na_3,
 * Japan's steel monooki back_eas_4 and its gas bottles back_eas_5, the brick store and cylinders back_uk_8, lines and
 * dryers back_uk_9 and back_aus_0, Africa's drums and jerrycans back_af_0). Frames in pmodel_retrofit.h ("HM7b2").
 *
 * Materials: fence timber (PMAT_HFENCE: piece 0 boards, 1 framing; the stain the instance's part), PMAT_HYARD (piece 0 painted
 * steel, 1 mineral felt, 2 rotomoulded plastic, 3 black plastic and rubber, 4 a washing line's coated wire, 5 pegs; the paint's
 * and the plastic's colours the instance's part: HYARD_*), the galvanised PMAT_HGALV, ironmongery PMAT_HIRON, glass
 * PMAT_HGLASS, a gambrel shed's paint PMAT_HTRIM and its covering PMAT_HROOF, the lean-to's tin PMAT_HTIN and polycarbonate
 * PMAT_HFROST.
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
/* a box turned about x through its own middle (a lapped board tilted out at its foot) */
static void bx_tilt(Pm *pm, float x0, float y0, float z0, float x1, float y1, float z1, float ax) {
    pm_push(pm);
    pm_translate(pm, 0.5f * (x0 + x1), 0.5f * (y0 + y1), 0.5f * (z0 + z1));
    pm_rotate_x(pm, ax);
    bx(pm, -0.5f * (x1 - x0), -0.5f * (y1 - y0), -0.5f * (z1 - z0), 0.5f * (x1 - x0), 0.5f * (y1 - y0), 0.5f * (z1 - z0), 0.0f);
    pm_pop(pm);
}
/* a cylinder along local x from x0 to x1 at (y, z) */
static void cyl_x(Pm *pm, float x0, float x1, float y, float z, float r, int segs) {
    pm_push(pm);
    pm_translate(pm, x0, y, z);
    pm_rotate_z(pm, -0.5f * PI_F);
    pm_cyl(pm, 0.0f, x1 - x0, r, segs);
    pm_pop(pm);
}
static void cyl_z(Pm *pm, float z0, float z1, float x, float y, float r, int segs) {
    pm_push(pm);
    pm_translate(pm, x, y, z0);
    pm_rotate_x(pm, 0.5f * PI_F);
    pm_cyl(pm, 0.0f, z1 - z0, r, segs);
    pm_pop(pm);
}
static int sg(const Pm *pm, int base, int least) { return pm_segs(pm, base, least); }

/* ------------------------------------------------------------- framing --- */

/* A length of timber (x 0..1, y 0..1, z -0.5..0.5, stretched: a post, a fascia, a barge board, a corner trim), the fence's
 * framing; and the same in galvanised steel (a lean-to's rafters and plate) */
void m_r_yard_beam(Pm *pm) {
    quiet(pm);
    pm_mat(pm, PMAT_HFENCE);
    pm->part = 1;
    bx(pm, 0.0f, 0.0f, -0.5f, 1.0f, 1.0f, 0.5f, 0.0f);
    pm->part = 0;
}
void m_r_yard_steel(Pm *pm) {
    quiet(pm);
    pm_mat(pm, PMAT_HGALV);
    bx(pm, 0.0f, 0.0f, -0.5f, 1.0f, 1.0f, 0.5f, 0.0f);
}

/* ------------------------------------------------------------ timber shed --- */

/* A shed's wall of shiplap (x 0..1 along it, y 0..1 up, stretched; its outside +z, its boards 0..HY_CLAD thick): boards lapped
 * down the wall, each tilted out at its foot over the one below (back_uk_7: the boards' shadow lines), about 125 mm a board */
void m_r_shed_wall(Pm *pm) {
    quiet(pm);
    pm_mat(pm, PMAT_HFENCE);
    pm->part = 0;
    if (L2) { bx(pm, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, HY_CLAD, 0.0f); return; }
    const int n = L0 ? 15 : 7;
    const float bh = 1.0f / (float)n;
    bx(pm, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 0.5f * HY_CLAD, 0.0f);   /* (the sheathing behind: no light through the laps) */
    for (int k = 0; k < n; ++k) {
        const float y0 = bh * (float)k - (k ? 0.2f * bh : 0.0f), y1 = bh * (float)(k + 1);
        bx_tilt(pm, 0.0f, y0, 0.45f * HY_CLAD, 1.0f, y1, HY_CLAD, -0.06f);
    }
}
/* Its gable's cladding above the eaves (x 0..1 across, its apex at x 0.5, y 0..1, stretched; outside +z) */
void m_r_shed_gable(Pm *pm) {
    quiet(pm);
    pm_mat(pm, PMAT_HFENCE);
    pm->part = 0;
    const float T[3][2] = { { 0.0f, 0.0f }, { 1.0f, 0.0f }, { 0.5f, 1.0f } };
    pm_extrude(pm, T, 3, 0.0f, HY_CLAD);
    if (L2) return;
    /* the boards' laps across it, as the walls' */
    const int n = L0 ? 4 : 2;
    for (int k = 1; k <= n; ++k) {
        const float y = (float)k / (float)(n + 1), hw = 0.5f * (1.0f - y);
        bx(pm, 0.5f - hw + 0.02f, y - 0.025f, HY_CLAD, 0.5f + hw - 0.02f, y, HY_CLAD + 0.006f, 0.0f);
    }
}
/* A slope of a felted roof (x 0..1 along the ridge, z 0..1 from the ridge down to the eaves, stretched; y its thickness in
 * metres: the boards, the mineral felt over them, a drip batten under its edge): its top at y 0 */
void m_r_shed_felt(Pm *pm) {
    quiet(pm);
    pm_mat(pm, PMAT_HFENCE);
    pm->part = 1;
    bx(pm, 0.0f, -0.022f, 0.0f, 1.0f, -0.004f, 1.0f, 0.0f);
    pm_mat(pm, PMAT_HYARD);
    pm->part = 1;   /* (the felt) */
    bx(pm, -0.004f, -0.004f, 0.0f, 1.004f, 0.0f, 1.0f, 0.0f);
    /* the felt turned down over the eaves and the verges (a 4 cm skirt), its laps across the slope */
    bx(pm, -0.004f, -0.045f, 0.995f, 1.004f, 0.0f, 1.003f, 0.0f);
    if (!L2) {
        bx(pm, -0.006f, -0.04f, 0.0f, -0.002f, 0.0f, 1.0f, 0.0f);
        bx(pm, 1.002f, -0.04f, 0.0f, 1.006f, 0.0f, 1.0f, 0.0f);
        for (int k = 1; k < (L0 ? 3 : 2); ++k) {
            const float z = (float)k / (L0 ? 3.0f : 2.0f);
            bx(pm, -0.004f, 0.0f, z - 0.004f, 1.004f, 0.002f, z, 0.0f);
        }
    }
    pm->part = 0;
}
/* A ledged door (x 0..1, y 0..1, stretched; its face out +z, 0..0.022): boards upright, T-hinges strapped across them from the
 * hinge side (x 0), a hasp and padlock by the meeting edge (back_uk_7's), shut. A shed's, a store's. */
void m_r_shed_door(Pm *pm) {
    quiet(pm);
    pm_mat(pm, PMAT_HFENCE);
    pm->part = 0;
    const int n = L2 ? 1 : L1 ? 4 : 6;
    const float bw = 1.0f / (float)n;
    for (int k = 0; k < n; ++k) bx(pm, bw * (float)k + (L2 ? 0.0f : 0.004f), 0.0f, 0.0f, bw * (float)(k + 1) - (L2 ? 0.0f : 0.004f), 1.0f, 0.022f, 0.0f);
    if (L2) return;
    pm_mat(pm, PMAT_HIRON);
    for (int r = 0; r < 3; ++r) {   /* the T-hinges (three, back_uk_7's): a strap out across the boards, its T on the frame beside */
        const float y = r == 0 ? 0.12f : r == 1 ? 0.5f : 0.86f;
        bx(pm, 0.0f, y - 0.018f, 0.022f, 0.52f, y + 0.018f, 0.028f, 0.0f);
        bx(pm, -0.05f, y - 0.06f, 0.022f, 0.0f, y + 0.06f, 0.028f, 0.0f);
        if (L0) bx(pm, 0.40f, y - 0.012f, 0.028f, 0.52f, y + 0.012f, 0.031f, 0.0f);
    }
    /* the hasp over its staple, the padlock hanging from it */
    bx(pm, 0.80f, 0.53f, 0.022f, 1.04f, 0.56f, 0.03f, 0.0f);
    pm_mat(pm, PMAT_HGALV);
    bx(pm, 0.86f, 0.43f, 0.035f, 0.93f, 0.505f, 0.055f, L0 ? 0.004f : 0.0f);
    if (L0) {   /* its shackle */
        bx(pm, 0.866f, 0.505f, 0.042f, 0.874f, 0.545f, 0.048f, 0.0f);
        bx(pm, 0.916f, 0.505f, 0.042f, 0.924f, 0.545f, 0.048f, 0.0f);
        bx(pm, 0.866f, 0.545f, 0.042f, 0.924f, 0.553f, 0.048f, 0.0f);
    }
}
/* A shed's window (HY_WIN_W by HY_WIN_H, x and y from its lower left; its face out +z): a frame round one pane */
void m_r_shed_window(Pm *pm) {
    quiet(pm);
    pm_mat(pm, PMAT_HFENCE);
    pm->part = 1;
    const float W = HY_WIN_W, H = HY_WIN_H, f = 0.045f;
    bx(pm, 0.0f, 0.0f, 0.0f, W, f, 0.035f, 0.0f);
    bx(pm, 0.0f, H - f, 0.0f, W, H, 0.035f, 0.0f);
    bx(pm, 0.0f, f, 0.0f, f, H - f, 0.035f, 0.0f);
    bx(pm, W - f, f, 0.0f, W, H - f, 0.035f, 0.0f);
    bx(pm, -0.02f, -0.03f, 0.0f, W + 0.02f, 0.0f, 0.05f, 0.0f);   /* the sill */
    pm->part = 0;
    pm_mat(pm, PMAT_HGLASS);
    bx(pm, f, f, 0.012f, W - f, H - f, 0.018f, 0.0f);
}

/* ---------------------------------------------------------- gambrel shed --- */

/* Painted siding (x 0..1, y 0..1, stretched; out +z, 0..0.02): a sheet of grooved ply (T1-11) in fence timber (painted by the
 * instance's part, house.glsl's DP), its grooves every 0.2 m as battens' shadow */
void m_r_siding(Pm *pm) {
    quiet(pm);
    pm_mat(pm, PMAT_HFENCE);
    pm->part = 0;
    bx(pm, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 0.012f, 0.0f);
    if (L2) return;
    const int n = L0 ? 12 : 6;
    for (int k = 0; k <= n; ++k) {
        const float x = (float)k / (float)n;
        bx(pm, fmaxf(0.0f, x - 0.006f), 0.0f, 0.012f, fminf(1.0f, x + 0.006f), 1.0f, 0.02f, 0.0f);
    }
}
/* A gambrel's end over its eaves (x 0..1 across, y 0..1, stretched; out +z): the steep lower slopes to the knees at HY_KNEE_X
 * across and HY_KNEE_Y up, the shallow upper ones to the apex */
void m_r_gambrel_end(Pm *pm) {
    quiet(pm);
    pm_mat(pm, PMAT_HFENCE);
    pm->part = 0;
    const float P[5][2] = { { 0.0f, 0.0f }, { 1.0f, 0.0f }, { 1.0f - HY_KNEE_X, HY_KNEE_Y }, { 0.5f, 1.0f }, { HY_KNEE_X, HY_KNEE_Y } };
    pm_extrude(pm, P, 5, 0.0f, 0.012f);
}
/* A slope of the house's covering (x 0..1 along, z 0..1 down it, stretched; its top at y 0, 3 cm deep): a gambrel's, a lean
 * roof's; shingles, tiles or sheet as the unit's (PMAT_HROOF) */
void m_r_roof_slope(Pm *pm) {
    quiet(pm);
    pm_mat(pm, PMAT_HROOF);
    bx(pm, 0.0f, -0.03f, 0.0f, 1.0f, 0.0f, 1.0f, 0.0f);
}
/* A gambrel shed's double doors (x 0..1, y 0..1, stretched; out +z): two leaves of the siding (fence timber, painted), the
 * house's trim paint round each and an X across its lower half (back_na_3's), a handle and a hasp at the meeting edges */
void m_r_double_door(Pm *pm) {
    quiet(pm);
    pm_mat(pm, PMAT_HFENCE);
    pm->part = 0;
    bx(pm, 0.0f, 0.0f, 0.0f, 0.497f, 1.0f, 0.02f, 0.0f);
    bx(pm, 0.503f, 0.0f, 0.0f, 1.0f, 1.0f, 0.02f, 0.0f);
    if (L2) return;
    pm_mat(pm, PMAT_HTRIM);
    for (int s = 0; s < 2; ++s) {
        const float a = s ? 0.503f : 0.0f, b = s ? 1.0f : 0.497f, t = 0.04f;
        bx(pm, a, 0.0f, 0.02f, b, t, 0.035f, 0.0f);
        bx(pm, a, 1.0f - t, 0.02f, b, 1.0f, 0.035f, 0.0f);
        bx(pm, a, 0.5f - 0.5f * t, 0.02f, b, 0.5f + 0.5f * t, 0.035f, 0.0f);
        bx(pm, a, t, 0.02f, a + 0.6f * t, 1.0f - t, 0.035f, 0.0f);
        bx(pm, b - 0.6f * t, t, 0.02f, b, 1.0f - t, 0.035f, 0.0f);
        if (!L1) {
            const float zc[3] = { 0.0f, 0.0f, 1.0f };
            const float p0[3] = { a + 0.03f, t, 0.027f }, p1[3] = { b - 0.03f, 0.5f - 0.5f * t, 0.027f };
            const float q0[3] = { b - 0.03f, t, 0.027f }, q1[3] = { a + 0.03f, 0.5f - 0.5f * t, 0.027f };
            pm_beam(pm, p0, p1, 0.035f, 0.014f, 0.0f, zc);
            pm_beam(pm, q0, q1, 0.035f, 0.014f, 0.0f, zc);
        }
    }
    pm->part = 0;
    pm_mat(pm, PMAT_HIRON);
    bx(pm, 0.47f, 0.45f, 0.035f, 0.485f, 0.55f, 0.05f, 0.0f);
    bx(pm, 0.515f, 0.45f, 0.035f, 0.53f, 0.55f, 0.05f, 0.0f);
}
/* A timber ramp up to a shed's doors (x 0..1 across, z 0..1 out from the door, y 0..1 its rise; stretched): boards across on
 * two bearers */
void m_r_ramp(Pm *pm) {
    quiet(pm);
    pm_mat(pm, PMAT_HFENCE);
    pm->part = 0;
    const int n = L2 ? 1 : L1 ? 4 : 7;
    for (int k = 0; k < n; ++k) {
        const float z0 = (float)k / (float)n, z1 = (float)(k + 1) / (float)n - (L2 ? 0.0f : 0.012f);
        const float y = 1.0f - 0.5f * (z0 + z1);
        bx(pm, 0.0f, y - 0.06f, z0, 1.0f, y + 0.04f, z1, 0.0f);
    }
}

/* ------------------------------------------------------- steel shed (monooki) --- */

/* Japan's steel store (back_eas_4; x 0..1 across its front, z 0..1 deep, stretched; y metres, HY_MONO_H to its roof's front):
 * a base channel, walls of painted sheet ribbed every 10 cm, two sliding doors across its front (the right in front of the
 * left), their handles, a lean roof falling to the back over a lip, the whole in one paint (the instance's: HYARD) */
void m_r_monooki(Pm *pm) {
    quiet(pm);
    pm_mat(pm, PMAT_HYARD);
    pm->part = 0;
    const float H = HY_MONO_H, Hb = HY_MONO_H - 0.08f;
    /* the carcass */
    bx(pm, 0.0f, 0.06f, 0.02f, 1.0f, Hb, 1.0f, 0.0f);
    bx(pm, -0.005f, 0.0f, 0.0f, 1.005f, 0.06f, 1.005f, 0.0f);   /* the base channel */
    /* the roof: over the front lip and down to the back */
    {
        const float P[4][2] = { { -0.04f, H - 0.03f }, { -0.04f, H }, { 1.06f, Hb + 0.02f }, { 1.06f, Hb - 0.01f } };
        pm_push(pm);
        pm_rotate_y(pm, -0.5f * PI_F);   /* (the profile in z-y: x' = z) */
        pm_translate(pm, 0.0f, 0.0f, -1.03f);
        pm_extrude(pm, P, 4, 0.0f, 1.06f);
        pm_pop(pm);
    }
    bx(pm, 0.0f, Hb, 0.0f, 1.0f, H - 0.02f, 0.03f, 0.0f);   /* the head over the doors */
    if (!L2) {
        /* the ribs on the sides and back: a rib every ~10 cm (stretched; its count by level) */
        const int nr = L0 ? 9 : 4;
        for (int k = 1; k < nr; ++k) {
            const float t = (float)k / (float)nr;
            bx(pm, -0.006f, 0.06f, t - 0.008f, 0.0f, Hb, t + 0.008f, 0.0f);
            bx(pm, 1.0f, 0.06f, t - 0.008f, 1.006f, Hb, t + 0.008f, 0.0f);
            bx(pm, t - 0.006f, 0.06f, 1.0f, t + 0.006f, Hb, 1.006f, 0.0f);
        }
    }
    /* the doors: two panels on their track, the right one 2 cm in front */
    for (int s = 0; s < 2; ++s) {
        const float x0 = s ? 0.48f : 0.0f, x1 = s ? 1.0f : 0.52f, z0 = s ? -0.03f : -0.01f;
        bx(pm, x0, 0.07f, z0, x1, Hb - 0.01f, z0 + 0.012f, 0.0f);
        if (!L2) {
            const int nr = L0 ? 4 : 2;
            for (int k = 1; k < nr; ++k) {
                const float x = x0 + (x1 - x0) * (float)k / (float)nr;
                bx(pm, x - 0.004f, 0.12f, z0 - 0.004f, x + 0.004f, Hb - 0.06f, z0, 0.0f);
            }
            pm_mat(pm, PMAT_HYARD);
            pm->part = 3;   /* (its handle's black plastic) */
            const float hx = s ? x0 + 0.04f : x1 - 0.06f;
            bx(pm, hx, 0.85f, z0 - 0.02f, hx + 0.02f, 1.0f, z0, 0.0f);
            pm->part = 0;
        }
    }
    bx(pm, 0.0f, 0.06f, -0.04f, 1.0f, 0.075f, 0.0f, 0.0f);   /* the bottom track */
}

/* ------------------------------------------------------------- lean-to --- */

/* A lean-to's sheet (one HY_SHEET_W wide in x, z 0..1 down the slope stretched, its top at y 0): corrugated tin or frosted
 * polycarbonate (back_sea_1's) */
static void leanto_sheet(Pm *pm, int mat) {
    quiet(pm);
    pm_mat(pm, mat);
    if (!L0) { bx(pm, 0.0f, -0.01f, 0.0f, HY_SHEET_W, 0.0f, 1.0f, 0.0f); return; }   /* (the shader's stripes the corrugations) */
    /* 76 mm corrugations, four facets a wave, both faces (its edges open: a sheet) */
    const int per = 4, nw = 12, n = per * nw;
    const float amp = 0.008f;
    const uint32_t base = pm->out->nv;
    for (int side = 0; side < 2; ++side) {
        const float off = side ? -0.003f : 0.0f, sgn = side ? -1.0f : 1.0f;
        for (int i = 0; i <= n; ++i) {
            const float x = HY_SHEET_W * (float)i / (float)n, a = 2.0f * PI_F * (float)i / (float)per;
            const float y = -amp + amp * sinf(a) + off, dy = amp * 2.0f * PI_F * (float)n / ((float)per * HY_SHEET_W) * cosf(a);
            float nn[3] = { -dy * sgn, sgn, 0.0f };
            const float l = sqrtf(nn[0] * nn[0] + nn[1] * nn[1]);
            nn[0] /= l; nn[1] /= l;
            for (int r = 0; r < 2; ++r) { const float p[3] = { x, y, (float)r }; pm_vert(pm, p, nn, x, (float)r); }
        }
    }
    const uint32_t back = base + (uint32_t)(n + 1) * 2;
    for (int i = 0; i < n; ++i) {
        const uint32_t a = base + (uint32_t)i * 2, b = back + (uint32_t)i * 2;
        pm_quad(pm, a, a + 1, a + 3, a + 2);
        pm_quad(pm, b, b + 2, b + 3, b + 1);
    }
}
void m_r_leanto_tin(Pm *pm)  { leanto_sheet(pm, PMAT_HTIN); }
void m_r_leanto_poly(Pm *pm) { leanto_sheet(pm, PMAT_HFROST); }

/* ------------------------------------------------------- lines and dryers --- */

/* A rotary line's or a T-post's galvanised steel: a T-post (back_uk_9: about 2.1 m, a crossbar HY_TBAR wide at its top, two
 * braces up to it, an eye for each line), its foot set in the ground at y 0 */
void m_r_tpost(Pm *pm) {
    quiet(pm);
    pm_mat(pm, PMAT_HGALV);
    const int s = sg(pm, 10, 6);
    pm_cyl(pm, -0.05f, HY_TPOST_H, 0.024f, s);
    cyl_z(pm, -0.5f * HY_TBAR, 0.5f * HY_TBAR, 0.0f, HY_TPOST_H - 0.03f, 0.02f, s);
    if (L2) return;
    const float up[3] = { 1.0f, 0.0f, 0.0f };
    for (int k = 0; k < 2; ++k) {
        const float sz = k ? 1.0f : -1.0f;
        const float a[3] = { 0.0f, HY_TPOST_H - 0.45f, 0.0f }, b[3] = { 0.0f, HY_TPOST_H - 0.05f, sz * 0.24f };
        pm_beam(pm, a, b, 0.022f, 0.022f, 0.0f, up);
    }
    for (int k = 0; k < 4; ++k) {   /* the eyes the lines pass through */
        const float z = -0.24f + 0.16f * (float)k;
        bx(pm, -0.01f, HY_TPOST_H - 0.07f, z - 0.01f, 0.01f, HY_TPOST_H - 0.05f, z + 0.01f, 0.0f);
    }
}
/* A clothes post (a galvanised pipe to HY_POST_H, a ring at its top the line is tied to); its foot at y 0 */
void m_r_line_post(Pm *pm) {
    quiet(pm);
    pm_mat(pm, PMAT_HGALV);
    const int s = sg(pm, 10, 6);
    pm_cyl(pm, -0.05f, HY_POST_H, 0.03f, s);
    if (L2) return;
    pm_push(pm);
    pm_translate(pm, 0.0f, HY_POST_H - 0.06f, 0.0f);
    pm_torus(pm, 0.04f, 0.006f, sg(pm, 10, 6), 4);
    pm_pop(pm);
}
/* A hook on a wall the line is tied to (its plate on the wall at z 0, out +z) */
void m_r_line_hook(Pm *pm) {
    quiet(pm);
    pm_mat(pm, PMAT_HIRON);
    bx(pm, -0.03f, -0.04f, 0.0f, 0.03f, 0.04f, 0.008f, 0.0f);
    bx(pm, -0.006f, -0.006f, 0.008f, 0.006f, 0.006f, 0.07f, 0.0f);
    bx(pm, -0.006f, 0.006f, 0.058f, 0.006f, 0.04f, 0.07f, 0.0f);
}
/* Washing lines from x 0 to x 1 (stretched along; y and z metres): n coated lines HY_LINE_SAG low at their middles, pegs
 * clipped on them here and there (bare: the user's call, 2026-12-09) */
static void lines(Pm *pm, int n) {
    quiet(pm);
    pm_mat(pm, PMAT_HYARD);
    const int seg = L0 ? 12 : L1 ? 6 : 3, rs = L2 ? 3 : 4;
    for (int k = 0; k < n; ++k) {
        const float z = n == 1 ? 0.0f : -0.24f + 0.48f * (float)k / (float)(n - 1);
        pm->part = 4;
        PmPath pa;
        pm_path_init(&pa, seg + 1);
        for (int i = 0; i <= seg; ++i) {
            const float t = (float)i / (float)seg;
            pm_path_add(&pa, t, -4.0f * HY_LINE_SAG * t * (1.0f - t), z, 0);
        }
        pm_tube(pm, &pa, 0.0025f, rs, 0);
        pm_path_free(&pa);
        if (L2) continue;
        /* pegs: a few to a line, in twos and threes, hung where the line was last used */
        pm->part = 5;
        uint32_t h = 0x9E3779B9u * (uint32_t)(k + 1);
        const int np = L0 ? 5 : 2;
        for (int i = 0; i < np; ++i) {
            h = h * 1664525u + 1013904223u;
            const float t = 0.08f + 0.84f * (float)(h >> 8) / 16777216.0f;
            const float y = -4.0f * HY_LINE_SAG * t * (1.0f - t);
            /* (a peg's size in metres: undo the run's stretch is not possible here; pegs are narrow along x, so a stretched
             * one reads as a wider peg: kept small) */
            bx(pm, t - 0.002f, y - 0.07f, z - 0.006f, t + 0.002f, y + 0.012f, z + 0.006f, 0.0f);
        }
    }
    pm->part = 0;
}
void m_r_line(Pm *pm)  { lines(pm, 1); }
void m_r_line4(Pm *pm) { lines(pm, 4); }

/* A rotary dryer (back_aus_0; its pole at the origin, foot at y 0; its arms' reach HY_DRYER_R): a galvanised pole in its ground
 * socket, a winding collar, a head, four arms with their stays, lines in squares between the arms; open (the arms level, the
 * lines taut) or folded (the arms up along the pole, the lines hanging slack round it) */
static void dryer(Pm *pm, int open) {
    quiet(pm);
    pm_mat(pm, PMAT_HGALV);
    const int s = sg(pm, 10, 6);
    const float top = 1.85f, R = HY_DRYER_R;
    pm_cyl(pm, -0.1f, top, 0.025f, s);
    pm_cyl(pm, 0.0f, 0.06f, 0.04f, s);           /* the socket's lip */
    pm_cyl(pm, 0.95f, 1.1f, 0.04f, s);           /* the collar and its handle */
    if (!L2) cyl_x(pm, 0.03f, 0.13f, 1.02f, 0.0f, 0.008f, 5);
    pm_cyl(pm, top - 0.05f, top + 0.04f, 0.045f, s);   /* the head */
    const float up[3] = { 0.0f, 1.0f, 0.0f };
    float tips[4][3];
    for (int a = 0; a < 4; ++a) {
        const float th = 0.25f * PI_F + 0.5f * PI_F * (float)a, cx = cosf(th), cz = sinf(th);
        float tip[3];
        if (open) { tip[0] = cx * R; tip[1] = top + 0.12f; tip[2] = cz * R; }
        else { tip[0] = cx * 0.09f; tip[1] = top + 0.02f - R * 0.98f; tip[2] = cz * 0.09f; }   /* (folded: hanging down along the pole from the head) */
        if (!open) { tip[1] = top - R * 0.95f; }
        const float a0[3] = { cx * 0.04f, top, cz * 0.04f };
        pm_beam(pm, a0, tip, 0.022f, 0.022f, 0.0f, up);
        /* the stay from the collar out to the arm's middle */
        if (!L2) {
            const float m[3] = { 0.5f * (a0[0] + tip[0]), 0.5f * (a0[1] + tip[1]), 0.5f * (a0[2] + tip[2]) };
            const float c0[3] = { cx * 0.04f, 1.08f, cz * 0.04f };
            if (open) pm_beam(pm, c0, m, 0.014f, 0.014f, 0.0f, up);
        }
        memcpy(tips[a], tip, sizeof(tip));
    }
    if (L2) return;
    /* the lines */
    pm_mat(pm, PMAT_HYARD);
    pm->part = 4;
    const int rings = open ? (L0 ? 5 : 3) : (L0 ? 3 : 2);
    for (int r = 1; r <= rings; ++r) {
        const float f = (float)r / (float)rings;
        for (int a = 0; a < 4; ++a) {
            const float *p = tips[a], *q = tips[(a + 1) & 3];
            const float h0[3] = { 0.0f, top, 0.0f };
            float A[3], B[3];
            for (int k = 0; k < 3; ++k) { A[k] = h0[k] + (p[k] - h0[k]) * f; B[k] = h0[k] + (q[k] - h0[k]) * f; }
            if (open) pm_beam(pm, A, B, 0.005f, 0.005f, 0.0f, NULL);   /* (taut) */
            else {                                                    /* (slack between the folded arms: a V) */
                const float mid[3] = { 0.5f * (A[0] + B[0]) * 1.6f, 0.5f * (A[1] + B[1]) - 0.08f * f, 0.5f * (A[2] + B[2]) * 1.6f };
                pm_beam(pm, A, mid, 0.005f, 0.005f, 0.0f, NULL);
                pm_beam(pm, mid, B, 0.005f, 0.005f, 0.0f, NULL);
            }
        }
    }
    pm->part = 0;
}
void m_r_dryer_open(Pm *pm)   { dryer(pm, 1); }
void m_r_dryer_folded(Pm *pm) { dryer(pm, 0); }

/* ---------------------------------------------------------------- gas --- */

/* A tall gas bottle (Britain's 47 kg propane, Japan's 50 kg, Latin America's 30 kg; HY_GAS_TALL_H high, HY_GAS_TALL_D across;
 * its foot at the origin): a foot ring, the body, the shoulder, a shroud round the valve open on one side (+z), the valve and
 * its black cap (back_uk_8, back_eas_5) */
void m_r_gas_tall(Pm *pm) {
    quiet(pm);
    pm_mat(pm, PMAT_HYARD);
    pm->part = 0;
    const float R = 0.5f * HY_GAS_TALL_D, H = HY_GAS_TALL_H, s = (float)sg(pm, 18, 8);
    PmProf p[10];
    int n = 0;
    p[n++] = (PmProf){ 0.0f, 0.03f, 0 };
    p[n++] = (PmProf){ R - 0.01f, 0.03f, 1 };
    p[n++] = (PmProf){ R, 0.06f, 0 };
    p[n++] = (PmProf){ R, H - 0.32f, 0 };
    p[n++] = (PmProf){ R - 0.04f, H - 0.24f, 0 };
    p[n++] = (PmProf){ 0.09f, H - 0.18f, 0 };
    p[n++] = (PmProf){ 0.0f, H - 0.175f, 0 };
    pm_lathe(pm, p, n, (int)s, 0, 0);
    pm_cyl(pm, 0.0f, 0.06f, R - 0.015f, (int)s);   /* the foot ring */
    /* the shroud: a short tube round the valve, a window cut on its front (L2: a plain ring) */
    if (L2) pm_cyl(pm, H - 0.18f, H - 0.02f, 0.11f, 6);
    else {
        const int ns = L0 ? 10 : 6;
        for (int k = 0; k < ns; ++k) {
            const float a0 = 2.0f * PI_F * (float)k / (float)ns, a1 = 2.0f * PI_F * (float)(k + 1) / (float)ns;
            const float am = 0.5f * (a0 + a1);
            if (sinf(am) > 0.6f) continue;   /* (the opening towards +z) */
            const float r = 0.11f, c0 = cosf(a0) * r, s0 = sinf(a0) * r, c1 = cosf(a1) * r, s1 = sinf(a1) * r;
            const float P[4][2] = { { c0, s0 }, { c1, s1 }, { c1 * 0.88f, s1 * 0.88f }, { c0 * 0.88f, s0 * 0.88f } };
            pm_push(pm);
            pm_translate(pm, 0.0f, H - 0.18f, 0.0f);
            pm_rotate_x(pm, -0.5f * PI_F);
            pm_extrude(pm, P, 4, 0.0f, 0.16f);
            pm_pop(pm);
        }
    }
    pm_mat(pm, PMAT_HGALV);
    pm_cyl(pm, H - 0.18f, H - 0.08f, 0.025f, (int)sg(pm, 8, 5));   /* the valve */
    if (!L2) cyl_z(pm, 0.0f, 0.07f, 0.0f, H - 0.12f, 0.012f, 6);
    pm_mat(pm, PMAT_HYARD);
    pm->part = 3;
    pm_cyl(pm, H - 0.08f, H - 0.05f, 0.03f, (int)sg(pm, 8, 5));
    pm->part = 0;
}
/* A squat gas bottle (South Asia's 14.2 kg, Southern Europe's 12.5 kg butane, East Asia's 15 kg; HY_GAS_SQUAT_H high,
 * HY_GAS_SQUAT_D across): the body on its foot ring, a collar round the valve with two hand holes (a ring guard), the
 * regulator's black body on the valve */
void m_r_gas_squat(Pm *pm) {
    quiet(pm);
    pm_mat(pm, PMAT_HYARD);
    pm->part = 0;
    const float R = 0.5f * HY_GAS_SQUAT_D, H = HY_GAS_SQUAT_H;
    const int s = sg(pm, 18, 8);
    PmProf p[8];
    int n = 0;
    p[n++] = (PmProf){ 0.0f, 0.05f, 0 };
    p[n++] = (PmProf){ R - 0.03f, 0.05f, 0 };
    p[n++] = (PmProf){ R, 0.1f, 0 };
    p[n++] = (PmProf){ R, H - 0.24f, 0 };
    p[n++] = (PmProf){ R - 0.05f, H - 0.15f, 0 };
    p[n++] = (PmProf){ 0.07f, H - 0.11f, 0 };
    p[n++] = (PmProf){ 0.0f, H - 0.105f, 0 };
    pm_lathe(pm, p, n, s, 0, 0);
    pm_cyl(pm, 0.0f, 0.06f, R - 0.02f, s);
    /* the ring guard: a band standing on the shoulder */
    if (L2) pm_cyl(pm, H - 0.13f, H - 0.02f, 0.10f, 6);
    else {
        pm_push(pm);
        pm_translate(pm, 0.0f, H - 0.04f, 0.0f);
        pm_torus(pm, 0.1f, 0.012f, s, 4);
        pm_pop(pm);
        for (int k = 0; k < 3; ++k) {
            const float a = 2.0f * PI_F * (float)k / 3.0f + 0.5f;
            bx(pm, cosf(a) * 0.1f - 0.012f, H - 0.13f, sinf(a) * 0.1f - 0.012f, cosf(a) * 0.1f + 0.012f, H - 0.04f, sinf(a) * 0.1f + 0.012f, 0.0f);
        }
    }
    pm_mat(pm, PMAT_HGALV);
    pm_cyl(pm, H - 0.11f, H - 0.06f, 0.02f, sg(pm, 8, 5));
    pm_mat(pm, PMAT_HYARD);
    pm->part = 3;
    if (!L2) bx(pm, -0.03f, H - 0.07f, -0.035f, 0.03f, H - 0.03f, 0.035f, 0.005f);   /* the regulator */
    pm->part = 0;
}
/* A strap holding bottles to the wall behind them (x 0..1 along the bottles' fronts, at y 0, its band at z 0..0.01; its arms
 * back to the wall at z -1, stretched): Japan's, a steel band */
void m_r_gas_strap(Pm *pm) {
    quiet(pm);
    pm_mat(pm, PMAT_HGALV);
    bx(pm, 0.0f, -0.012f, 0.0f, 1.0f, 0.012f, 0.01f, 0.0f);
    bx(pm, -0.01f, -0.025f, -1.0f, 0.01f, 0.025f, 0.01f, 0.0f);
    bx(pm, 0.99f, -0.025f, -1.0f, 1.01f, 0.025f, 0.01f, 0.0f);
}
/* A bottle's pigtail (copper): up from its valve at the origin, back to the wall at z -1 (stretched), up the wall to its
 * fixing 0.25 m higher */
void m_r_gas_pipe(Pm *pm) {
    quiet(pm);
    pm_mat(pm, PMAT_HCOPPER);
    PmPath pa;
    pm_path_init(&pa, 4);
    pm_path_add(&pa, 0.0f, 0.0f, 0.0f, 1);
    pm_path_add(&pa, 0.0f, 0.08f, 0.0f, 1);
    pm_path_add(&pa, 0.0f, 0.08f, -1.0f, 1);
    pm_path_add(&pa, 0.0f, 0.33f, -1.0f, 1);
    pm_tube(pm, &pa, 0.006f, L2 ? 3 : 5, 0);
    pm_path_free(&pa);
    if (!L2) { pm_mat(pm, PMAT_HGALV); bx(pm, -0.025f, 0.3f, -1.0f, 0.025f, 0.36f, -0.985f, 0.0f); }
}

/* ---------------------------------------------------------------- drums --- */

/* A 220 litre plastic drum (HY_DRUM_D across, HY_DRUM_H high; its foot at the origin): rolling ribs, its top's rim, two bungs
 * (back_af_0's blue ones) */
void m_r_drum_poly(Pm *pm) {
    quiet(pm);
    pm_mat(pm, PMAT_HYARD);
    pm->part = 2;
    const float R = 0.5f * HY_DRUM_D, H = HY_DRUM_H;
    const int s = sg(pm, 20, 8);
    PmProf p[16];
    int n = 0;
    p[n++] = (PmProf){ 0.0f, 0.0f, 0 };
    p[n++] = (PmProf){ R - 0.03f, 0.0f, 1 };
    p[n++] = (PmProf){ R, 0.04f, 0 };
    if (!L2)
        for (int k = 0; k < 2; ++k) {   /* the rolling hoops, moulded in */
            const float y = H * (k ? 0.66f : 0.33f);
            p[n++] = (PmProf){ R, y - 0.03f, 0 };
            p[n++] = (PmProf){ R + 0.012f, y, 0 };
            p[n++] = (PmProf){ R, y + 0.03f, 0 };
        }
    p[n++] = (PmProf){ R, H - 0.04f, 0 };
    p[n++] = (PmProf){ R - 0.02f, H, 1 };
    p[n++] = (PmProf){ R - 0.05f, H, 1 };
    p[n++] = (PmProf){ R - 0.06f, H - 0.015f, 0 };
    p[n++] = (PmProf){ 0.0f, H - 0.015f, 0 };
    pm_lathe(pm, p, n, s, 0, 0);
    if (L2) return;
    for (int k = 0; k < 2; ++k) {
        const float x = k ? 0.16f : -0.16f;
        pm_push(pm);
        pm_translate(pm, x, H - 0.015f, -0.05f);
        pm_cyl(pm, 0.0f, 0.02f, 0.03f, 8);
        pm_pop(pm);
    }
}
/* A steel drum (HY_DRUM_D, HY_DRUM_H): its chimes top and bottom, two rolling hoops, the lid's bungs; painted (HYARD), rust by
 * the street's upkeep */
void m_r_drum_steel(Pm *pm) {
    quiet(pm);
    pm_mat(pm, PMAT_HYARD);
    pm->part = 0;
    const float R = 0.5f * HY_DRUM_D - 0.01f, H = HY_DRUM_H;
    const int s = sg(pm, 20, 8);
    PmProf p[20];
    int n = 0;
    p[n++] = (PmProf){ 0.0f, 0.01f, 0 };
    p[n++] = (PmProf){ R - 0.01f, 0.01f, 1 };
    p[n++] = (PmProf){ R + 0.006f, 0.0f, 1 };     /* the chime */
    p[n++] = (PmProf){ R + 0.006f, 0.025f, 1 };
    p[n++] = (PmProf){ R, 0.03f, 1 };
    if (!L2)
        for (int k = 0; k < 2; ++k) {
            const float y = H * (k ? 0.67f : 0.33f);
            p[n++] = (PmProf){ R, y - 0.02f, 0 };
            p[n++] = (PmProf){ R + 0.015f, y, 1 };
            p[n++] = (PmProf){ R, y + 0.02f, 0 };
        }
    p[n++] = (PmProf){ R, H - 0.03f, 1 };
    p[n++] = (PmProf){ R + 0.006f, H - 0.025f, 1 };
    p[n++] = (PmProf){ R + 0.006f, H, 1 };
    p[n++] = (PmProf){ R - 0.01f, H, 1 };
    p[n++] = (PmProf){ R - 0.012f, H - 0.012f, 1 };
    p[n++] = (PmProf){ 0.0f, H - 0.012f, 0 };
    pm_lathe(pm, p, n, s, 0, 0);
    if (L2) return;
    pm_mat(pm, PMAT_HGALV);
    pm_push(pm); pm_translate(pm, 0.17f, H - 0.012f, 0.0f); pm_cyl(pm, 0.0f, 0.01f, 0.035f, 8); pm_pop(pm);
    pm_push(pm); pm_translate(pm, -0.2f, H - 0.012f, 0.0f); pm_cyl(pm, 0.0f, 0.01f, 0.02f, 6); pm_pop(pm);
}
/* A 20 litre jerrycan (HY_JERRY_W along x, HY_JERRY_D deep, HY_JERRY_H high; its foot's middle at the origin): the moulded body,
 * its handle bridged over the top, the spout's black cap at a corner (back_af_0's yellow ones) */
void m_r_jerry(Pm *pm) {
    quiet(pm);
    pm_mat(pm, PMAT_HYARD);
    pm->part = 2;
    const float W = HY_JERRY_W, D = HY_JERRY_D, H = HY_JERRY_H;
    bx(pm, -0.5f * W, 0.0f, -0.5f * D, 0.5f * W, H - 0.05f, 0.5f * D, L0 ? 0.02f : 0.0f);
    /* the shoulder and handle */
    bx(pm, -0.5f * W + 0.02f, H - 0.05f, -0.5f * D + 0.02f, 0.5f * W - 0.02f, H - 0.03f, 0.5f * D - 0.02f, 0.0f);
    if (!L2) {
        bx(pm, -0.08f, H - 0.03f, -0.02f, -0.06f, H + 0.02f, 0.02f, 0.0f);
        bx(pm, 0.06f, H - 0.03f, -0.02f, 0.08f, H + 0.02f, 0.02f, 0.0f);
        bx(pm, -0.08f, H + 0.0f, -0.018f, 0.08f, H + 0.025f, 0.018f, L0 ? 0.006f : 0.0f);
        if (L0)   /* the side panels' recesses */
            for (int s = 0; s < 2; ++s) bx(pm, -0.5f * W + 0.04f, 0.05f, s ? 0.5f * D : -0.5f * D - 0.004f, 0.5f * W - 0.04f, H - 0.1f, s ? 0.5f * D + 0.004f : -0.5f * D, 0.0f);
    }
    pm->part = 3;
    pm_push(pm);
    pm_translate(pm, 0.5f * W - 0.05f, H - 0.04f, 0.0f);
    pm_cyl(pm, 0.0f, 0.05f, 0.022f, sg(pm, 8, 5));
    pm_pop(pm);
    pm->part = 0;
}
/* A water butt (Britain's 210 litre; HY_BUTT_D across, HY_BUTT_H high; its foot at the origin): a barrel's taper, ribs, its lid,
 * a tap low on its front (+z) */
void m_r_butt(Pm *pm) {
    quiet(pm);
    pm_mat(pm, PMAT_HYARD);
    pm->part = 2;
    const float R = 0.5f * HY_BUTT_D, H = HY_BUTT_H;
    const int s = sg(pm, 20, 8);
    PmProf p[14];
    int n = 0;
    p[n++] = (PmProf){ 0.0f, 0.0f, 0 };
    p[n++] = (PmProf){ R - 0.06f, 0.0f, 1 };
    p[n++] = (PmProf){ R - 0.03f, 0.08f, 0 };
    p[n++] = (PmProf){ R, 0.5f * H, 0 };
    p[n++] = (PmProf){ R - 0.02f, H - 0.06f, 0 };
    p[n++] = (PmProf){ R - 0.02f, H - 0.04f, 1 };
    p[n++] = (PmProf){ R - 0.005f, H - 0.035f, 1 };   /* the lid's rim */
    p[n++] = (PmProf){ R - 0.005f, H - 0.01f, 1 };
    p[n++] = (PmProf){ R - 0.03f, H, 0 };
    p[n++] = (PmProf){ 0.0f, H + 0.01f, 0 };
    pm_lathe(pm, p, n, s, 0, 0);
    if (L2) return;
    pm->part = 3;
    cyl_z(pm, R - 0.04f, R + 0.04f, 0.0f, 0.12f, 0.015f, 6);
    bx(pm, -0.03f, 0.13f, R + 0.02f, 0.03f, 0.15f, R + 0.04f, 0.0f);
    pm->part = 0;
}

/* HM7b3: a lock-up's lock at an up-and-over door's foot (back_lockup_*: the doors' own handles over a padlocked hasp): a hasp
 * plate on the door's bottom rail, a galvanised staple set in a plate in the ground just before it, the padlock through both.
 * Metres; its face out +z from the door's face; x across from the door's middle; y up from the ground. */
void m_r_lockup_lock(Pm *pm) {
    quiet(pm);
    pm_mat(pm, PMAT_HIRON);
    pm->part = 0;
    if (pm->lod == PM_LOD2) {   /* (far: the lock as one dark block) */
        bx(pm, -0.03f, 0.0f, 0.0f, 0.03f, 0.10f, 0.065f, 0.0f);
        return;
    }
    bx(pm, -0.05f, 0.03f, 0.0f, 0.05f, 0.13f, 0.006f, 0.0f);          /* the hasp's plate on the door */
    bx(pm, -0.012f, 0.03f, 0.006f, 0.012f, 0.10f, 0.022f, 0.0f);      /* its tongue, folded out over the staple */
    pm_mat(pm, PMAT_HGALV);
    bx(pm, -0.06f, 0.0f, 0.0f, 0.06f, 0.008f, 0.09f, 0.0f);            /* the ground plate */
    bx(pm, -0.008f, 0.008f, 0.03f, 0.008f, 0.05f, 0.04f, 0.0f);        /* the staple */
    bx(pm, -0.026f, -0.0f + 0.012f, 0.045f, 0.026f, 0.062f, 0.067f, L0 ? 0.003f : 0.0f);   /* the padlock's body */
    if (L0) {
        bx(pm, -0.019f, 0.062f, 0.051f, -0.013f, 0.086f, 0.059f, 0.0f);   /* its shackle */
        bx(pm, 0.013f, 0.062f, 0.051f, 0.019f, 0.086f, 0.059f, 0.0f);
        bx(pm, -0.019f, 0.086f, 0.051f, 0.019f, 0.092f, 0.059f, 0.0f);
    }
}
