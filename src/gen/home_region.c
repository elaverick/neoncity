#include "home_char_internal.h"
#include "pmodel_house.h"
#include "pmodel_region.h"
#include "pmodel_retrofit.h"   /* (HM5n2a: the breeze-block panels) */
#include <math.h>
#include <string.h>

/* ===========================================================================
 * The other regions' pieces (residential roadmap HM5b2; the plan's section
 * "HM5b2: the other regions' grammar, style by style"; the sheets in
 * docs/reference/international-residential): what the regional kit
 * (pmodel_region.h) sets down that is not a window, a door, a porch post or
 * a roof's edge, which home_character.c's passes dress in their own kinds.
 * Run after the posts, before the balconies, boundaries, insertions and the
 * retrofit layer, which keep clear of what is taken here (hc_occupy).
 *
 *   HM5b2a   China: the gatehouse's ridge, ends, eave tiles, knockers, drum
 *            stones, couplets and lanterns; a house door's knockers, couplets,
 *            the fu and its lanterns. Korea: the pilotis' hazard sleeves, the
 *            mailboxes by the stair; a hanok door's knockers. The shophouse:
 *            the five-foot way's columns, pilasters on its piers and upper
 *            storeys, lanterns from its ceiling. The link house: the car
 *            porch over its pad, the gable's roundel. Japan: a slat screen
 *            beside the door.
 * ========================================================================= */

/* HM5n2b1: the graph's and shell's copies of the kit's sizes (home.h) */
_Static_assert((int)(PED_CORNICE_H * 1000.0f + 0.5f) == (int)(HK_DENTIL_H * 1000.0f + 0.5f), "PED_CORNICE_H is HK_DENTIL_H");
_Static_assert((int)(PED_CORNICE_D * 1000.0f + 0.5f) == (int)((HK_DENTIL_D + 0.035f) * 1000.0f + 0.5f), "PED_CORNICE_D is the dentil cornice's reach");
_Static_assert((int)(DOOR_LIGHT_W * 1000.0f + 0.5f) == (int)(HK_SIDE_W * 1000.0f + 0.5f), "DOOR_LIGHT_W is HK_SIDE_W");
/* HM5n2c */
_Static_assert((int)(BCORNICE_H * 1000.0f + 0.5f) == (int)(HK_BCORNICE_H * 1000.0f + 0.5f) &&
               (int)(BCORNICE_D * 1000.0f + 0.5f) == (int)((HK_BCORNICE_D + 0.06f) * 1000.0f + 0.5f), "BCORNICE_* are the kit's bracketed cornice's");
_Static_assert((int)(DOOR_ARCH2 * 10000.0f + 0.5f) == (int)(HK_ADOOR_SPRING / HK_ADOOR_W * 10000.0f + 0.5f), "DOOR_ARCH2 is the kit's arched pair's");
_Static_assert((int)(SPAN_RWIN_W * 1000.0 + 0.5) == (int)(HK_RWIN_W * 1000.0f + 0.5f) && (int)(SPAN_RWIN_H * 1000.0 + 0.5) == (int)(HK_RWIN_H * 1000.0f + 0.5f),
               "SPAN_RWIN_* are the kit's round window's");
_Static_assert((int)(GARAGE_W1 * 1000.0f + 0.5f) == (int)(HK_GARAGE_W * 1000.0f + 0.5f) && (int)(GARAGE_W2 * 1000.0f + 0.5f) == (int)(HK_GARAGE2_W * 1000.0f + 0.5f) &&
               (int)(GARAGE_H * 1000.0f + 0.5f) == (int)(HK_GARAGE_H * 1000.0f + 0.5f), "GARAGE_* are the kit's");

static int ch(uint32_t h, uint32_t k, float p) { return hash_float(hash_combine(h, k)) < p; }
static double unit_dy(const DC *d, int u) { return d->C->dy && u >= 0 ? d->C->dy[u] : 0.0; }
static double unit_w(const HGraph *g, int u) { return g->unit[u].x1 - g->unit[u].x0; }
static const HVol *porch_of(const HGraph *g, int u) {
    for (int i = 0; i < g->nvol; ++i)
        if (g->vol[i].role == HV_PORCH && g->vol[i].unit == u) return &g->vol[i];
    return NULL;
}
static const double FRONT_M[2] = { 0.0, -1.0 }, FRONT_E[2] = { 1.0, 0.0 };

/* Whether a point stands in the open: no solid holds it, or an opening carved it out (a recess, the five-foot way, the
 * pilotis: hs_inside counts a body's solid whole) */
static int open_at(const DC *d, double x, double y, double z) {
    const double p[3] = { x, y, z };
    const Ctx *C = d->C;
    int held = 0;
    for (int i = 0; i < C->ns; ++i) {
        const Solid *s = &C->s[i];
        if (!s->live || p[0] < s->mn[0] || p[0] > s->mx[0] || p[1] < s->mn[1] || p[1] > s->mx[1] || p[2] < s->mn[2] || p[2] > s->mx[2]) continue;
        if (s->neg) { if (hs_in_solid(s, p, 0.003)) return 1; }
        else if (!held && hs_in_solid(s, p, 0.003)) held = 1;
    }
    return !held;
}
/* Whether a box is open: its corners and middle in no solid, and nothing the kit set down holds it */
static int open_box(const DC *d, const double lo[3], const double hi[3]) {
    if (!hc_free(d, lo, hi)) return 0;
    static const double F[3] = { 0.08, 0.5, 0.92 };
    for (int a = 0; a < 3; ++a)
        for (int b = 0; b < 3; ++b)
            for (int c = 0; c < 3; ++c)
                if (!open_at(d, lo[0] + (hi[0] - lo[0]) * F[a], lo[1] + (hi[1] - lo[1]) * F[b], lo[2] + (hi[2] - lo[2]) * F[c])) return 0;
    return 1;
}
/* A module on the front wall (its face at z, facing the street) at (x, y), stretched sx by sy, `out` off the face */
static void put_front(DC *d, int module, double x, double y, double z, double out, double sx, double sy) {
    const double p[3] = { x, y, z };
    hc_push_wall(d, p, FRONT_M[0], FRONT_M[1]);
    pm_translate(d->pm, 0.0f, 0.0f, (float)out);
    pm_scale(d->pm, (float)sx, (float)sy, 1.0f);
    pm_place(d->pm, module);
    hc_pop(d);
}
/* A paper lantern hung from (x, y, z), if the space under its hook is open */
static int lantern(DC *d, double x, double y, double z) {
    const double lo[3] = { x - 0.22, y - HK_LANTERN_H, z - 0.22 }, hi[3] = { x + 0.22, y - 0.03, z + 0.22 };
    if (!open_box(d, lo, hi)) return 0;
    const double p[3] = { x, y, z };
    hc_push_wall(d, p, FRONT_M[0], FRONT_M[1]);
    pm_place(d->pm, PMK_H_LANTERN_PAPER);
    hc_pop(d);
    hc_occupy(d, lo, hi);
    return 1;
}

/* ---------------------------------------------------------------------------
 * China: the gatehouse and the doors
 * ------------------------------------------------------------------------- */

/* The gatehouse over a courtyard gate (home_shell.c add_gatehouse's geometry: piers 0.5 m, the lintel wall to h + 0.55,
 * the tiled roof's eaves 0.5 m out at both faces, its ridge 0.62 m over them): the ridge's rolls and ends, eave tiles
 * along both eaves, knockers on the leaves, couplets on the piers and over the gate, drum stones, lanterns. */
static void gatehouse(DC *d, const HGate *gt) {
    const int u = gt->unit;
    const HCharSet *cs = &d->C->cs[u];
    const int korea = d->g->style == HS_KOREA, endM = korea ? PMK_H_RIDGE_END_KR : PMK_H_RIDGE_END;   /* a hanok's gate: Korea's ends, no
                                                                                                         couplets, stones or lanterns */
    const double dy = unit_dy(d, u), pw = 0.5, gx0 = gt->x - 0.5 * gt->w, gx1 = gt->x + 0.5 * gt->w;
    const double hp = gt->h + 0.55, zf = -0.12, zb = BOUND_T + 0.3;
    const double a0 = gx0 - pw - 0.4, a1 = gx1 + pw + 0.4, c0 = zf - 0.5, c1 = zb + 0.5, y0 = hp - 0.02 + dy, yr = y0 + 0.62;
    const double zc = 0.5 * (c0 + c1), zLeaf = 0.5 * BOUND_T - 0.04;
    hc_begin(d, u);
    {   /* the ridge */
        const double ra[3] = { a0, yr, zc }, rb[3] = { a1, yr, zc }, px[3] = { 1.0, 0.0, 0.0 }, nx[3] = { -1.0, 0.0, 0.0 };
        hc_push_along(d, ra, px); hk_ridge(d->pm, 0, (float)(a1 - a0)); hc_pop(d);
        hc_push_along(d, ra, px); pm_place(d->pm, endM); hc_pop(d);
        hc_push_along(d, rb, nx); pm_place(d->pm, endM); hc_pop(d);
    }
    {   /* the eave tiles, the street's eaves and the yard's */
        const double mb[2] = { 0.0, 1.0 }, eb[2] = { -1.0, 0.0 };
        double L = hc_push_run_wall(d, FRONT_M, FRONT_E, -c0, a0, a1, y0, 0.0);
        hk_run(d->pm, PMK_H_EAVE_TILES, (float)L, 1.0f);
        hc_pop(d);
        L = hc_push_run_wall(d, mb, eb, c1, -a1, -a0, y0, 0.0);
        hk_run(d->pm, PMK_H_EAVE_TILES, (float)L, 1.0f);
        hc_pop(d);
    }
    /* knockers on the leaves' street face, either side of their meeting */
    if (gt->w >= 0.9)
        for (int s = -1; s <= 1; s += 2) put_front(d, PMK_H_KNOCKER, gt->x + s * 0.14, dy + 1.15, zLeaf, 0.002, 1.0, 1.0);
    if (korea) { hc_done(d); return; }
    /* drum stones before the piers, the couplets on the piers over them, one over the gate on the lintel wall */
    for (int s = 0; s < 2; ++s) {
        const double xp = s ? gx1 + 0.5 * pw : gx0 - 0.5 * pw, xd = s ? gx1 + 0.2 : gx0 - 0.2;
        if (cs->drums) {
            const double lo[3] = { xd - 0.21, dy + 0.02, zf - 0.55 }, hi[3] = { xd + 0.21, dy + 0.9, zf - 0.02 };
            if (open_box(d, lo, hi)) { put_front(d, PMK_H_DRUM_STONE, xd, dy, zf - 0.27, 0.0, 1.0, 1.0); hc_occupy(d, lo, hi); }
        }
        if (cs->couplets) put_front(d, PMK_H_COUPLET, xp, dy + (cs->drums ? 0.95 : 0.75), zf, 0.002, 1.0, 1.0);
        if (cs->lanterns) lantern(d, s ? gx1 + 0.3 : gx0 - 0.3, y0 - 0.17, zf - 0.32);
    }
    if (cs->couplets) {
        /* the strip laid along the lintel wall's face, centred over the gate (its length, the module's y, along the wall) */
        const double p[3] = { gt->x, dy + gt->h + 0.27, zf + 0.06 };
        hc_push_wall(d, p, FRONT_M[0], FRONT_M[1]);
        pm_translate(d->pm, 0.0f, 0.0f, 0.002f);
        pm_rotate_z(d->pm, -1.5707963f);
        pm_translate(d->pm, 0.0f, (float)(-0.5 * HK_COUPLET_H), 0.0f);
        pm_place(d->pm, PMK_H_COUPLET);
        hc_pop(d);
        put_front(d, PMK_H_FU, gt->x - 0.18 * gt->w, dy + 1.6, zLeaf, 0.003, 1.0, 1.0);
    }
    hc_done(d);
}

/* A house's door with plank leaves (China's, a hanok's): knockers; China's couplets beside it (beside the recess's mouth
 * where it stands at the back of one), the fu on a leaf, a lintel couplet over it; a pair of lanterns from the recess's
 * ceiling or under its canopy. */
static void plank_door(DC *d, const HsDoor *dr) {
    const HGraph *g = d->g;
    const int u = dr->unit;
    const HCharSet *cs = &d->C->cs[u];
    const HVol *p = porch_of(g, u);
    const double dy = unit_dy(d, u);
    const int china = g->style == HS_CHINA;
    hc_begin(d, u);
    if (dr->w >= 0.8)
        for (int s = -1; s <= 1; s += 2) put_front(d, PMK_H_KNOCKER, dr->x + s * 0.14, dr->y0 + 1.1, dr->z, -dr->recess + 0.002, 1.0, 1.0);
    if (china && cs->couplets) {
        const int rec = p && home_porch_recessed(p->kind);
        const double e0 = rec ? p->x0 : dr->x - 0.5 * dr->w, e1 = rec ? p->x1 : dr->x + 0.5 * dr->w;
        const double zf = rec ? p->z0 : dr->z, top = rec ? p->eaves + dy : dr->y1;
        for (int s = 0; s < 2; ++s) {
            const double x = s ? e1 + 0.12 + 0.5 * HK_COUPLET_W : e0 - 0.12 - 0.5 * HK_COUPLET_W;
            const double y0 = fmax(dr->y0 + 0.2, top - HK_COUPLET_H - 0.05), y1 = y0 + HK_COUPLET_H;
            const double lo[3] = { x - 0.5 * HK_COUPLET_W, y0, zf - 0.04 }, hi[3] = { x + 0.5 * HK_COUPLET_W, y1, zf - 0.005 };
            if (!open_box(d, lo, hi) || open_at(d, x, 0.5 * (y0 + y1), zf + 0.05) || hc_window_near(d, FRONT_M, -zf, x, y0, y1, 0.08)) continue;
            put_front(d, PMK_H_COUPLET, x, y0, zf, 0.002, 1.0, 1.0);
            hc_occupy(d, lo, hi);
        }
        if (dr->arch && dr->w >= 0.8) put_front(d, PMK_H_FU, dr->x - 0.25 * dr->w, dr->y0 + 1.55, dr->z, -dr->recess + 0.003, 1.0, 1.0);
    }
    if (china && cs->lanterns && p) {
        if (home_porch_recessed(p->kind) && p->x1 - p->x0 >= 1.3) {
            for (int s = 0; s < 2; ++s) lantern(d, s ? p->x1 - 0.3 : p->x0 + 0.3, p->eaves + dy - 0.01, p->z0 + 0.3);
        } else if (p->kind == HP_CANOPY && d->doorTop[u] > p->y0 + dy + 0.05) {
            const double cx = 0.5 * (p->x0 + p->x1), hw = fmax(0.35, 0.5 * (p->x1 - p->x0) - 0.15);
            for (int s = -1; s <= 1; s += 2) lantern(d, cx + s * hw, p->y0 + dy - 0.02, p->z1 - 0.38);
        }
    }
    hc_done(d);
}

/* ---------------------------------------------------------------------------
 * Korea: the pilotis
 * ------------------------------------------------------------------------- */

/* Hazard sleeves on the pilotis' columns (home_shell.c add_pilotis's: the free corners front and back, the front's middle
 * ones), the bank of mailboxes on the core's wall beside the door. */
static void pilotis(DC *d, int u, const HVol *m, const HVol *p) {
    const HGraph *g = d->g;
    const HCharSet *cs = &d->C->cs[u];
    const double dy = unit_dy(d, u), c = PILOTIS_COL;
    const int freeW = p->x0 <= m->x0 + 0.05, freeE = p->x1 >= m->x1 - 0.05;
    const double fx0 = freeW ? p->x0 + c : p->x0 + 0.12, fx1 = freeE ? p->x1 - c : p->x1 - 0.12;
    double col[8][2];
    int n = 0;
    if (freeW) { col[n][0] = p->x0 + 0.5 * c; col[n++][1] = p->z0 + 0.5 * c; col[n][0] = p->x0 + 0.5 * c; col[n++][1] = p->z1 - 0.5 * c; }
    if (freeE) { col[n][0] = p->x1 - 0.5 * c; col[n++][1] = p->z0 + 0.5 * c; col[n][0] = p->x1 - 0.5 * c; col[n++][1] = p->z1 - 0.5 * c; }
    const int nbay = (int)fmax(1.0, ceil((fx1 - fx0) / PILOTIS_SPAN));
    const double bw = (fx1 - fx0 - (nbay - 1) * c) / nbay;
    for (int k = 0; k + 1 < nbay && n < 8; ++k) { col[n][0] = fx0 + (k + 1) * bw + k * c + 0.5 * c; col[n++][1] = p->z0 + 0.5 * c; }
    hc_begin(d, u);
    if (cs->hazard) {
        for (int k = 0; k < n; ++k) {
            const double q[3] = { col[k][0], dy, col[k][1] };
            hc_push_wall(d, q, FRONT_M[0], FRONT_M[1]);
            pm_scale(d->pm, (float)c, 1.0f, (float)c);
            pm_place(d->pm, PMK_H_HAZARD);
            hc_pop(d);
        }
        /* the party wall's fin between two units' pilotis: a band round its street end (from the unit west of it) */
        if (!freeE && u + 1 < g->nunit) {
            const double t = 0.24, dz = 0.4, q[3] = { g->unit[u].x1, dy, p->z0 + 0.5 * dz };
            const double lo[3] = { q[0] - 0.5 * t - 0.03, dy, p->z0 - 0.03 }, hi[3] = { q[0] + 0.5 * t + 0.03, dy + HK_HAZARD_H, p->z0 + dz };
            /* (the yards' dividing wall often runs up to it: the band meets the wall's end) */
            if (!open_at(d, q[0] - 0.06, dy + 0.6, q[2]) && open_at(d, q[0] - 0.06, dy + HK_HAZARD_H + 0.1, p->z0 - 0.05)) {
                hc_push_wall(d, q, FRONT_M[0], FRONT_M[1]);
                pm_scale(d->pm, (float)t, 1.0f, (float)dz);
                pm_place(d->pm, PMK_H_HAZARD);
                hc_pop(d);
                hc_occupy(d, lo, hi);
            }
        }
    }
    const HUnit *un = &g->unit[u];
    if (cs->mailbox && un->door >= 0) {
        const HDoor *dr = &g->door[un->door];
        int placed = 0;
        for (int s = 0; s < 2 && !placed; ++s) {
            const double x = s ? dr->x - 0.5 * dr->width - 0.3 - 0.5 * HK_MAIL_W : dr->x + 0.5 * dr->width + 0.3 + 0.5 * HK_MAIL_W;
            if (x - 0.5 * HK_MAIL_W < fx0 + 0.15 || x + 0.5 * HK_MAIL_W > fx1 - 0.15) continue;
            const double y = dy + 0.95;
            const double lo[3] = { x - 0.5 * HK_MAIL_W, y, p->z1 - 0.2 }, hi[3] = { x + 0.5 * HK_MAIL_W, y + HK_MAIL_H + 0.03, p->z1 - 0.01 };
            if (!open_box(d, lo, hi) || open_at(d, x, y + 0.25, p->z1 + 0.05)) continue;
            put_front(d, PMK_H_MAILBOX, x, y, p->z1, 0.0, 1.0, 1.0);
            hc_occupy(d, lo, hi);
            placed = 1;
        }
        if (!placed) hc_repair(d, HDR_REGION, "no wall beside its stair door for the mailboxes (%.1f m)", u, fx1 - fx0);
    }
    hc_done(d);
}

/* ---------------------------------------------------------------------------
 * The shophouse
 * ------------------------------------------------------------------------- */

/* The five-foot way's round column at the unit's x1 party line (its core the shell's: home_arcade_core), a pilaster on a
 * row end's pier; pilasters up the upper storeys at the party lines and between the front's bays; lanterns from the walk's
 * ceiling either side of the door. */
static void shophouse(DC *d, int u, int mi, const HVol *p) {
    const HGraph *g = d->g;
    const HCharSet *cs = &d->C->cs[u];
    const HUnit *un = &g->unit[u];
    HVol own;
    const HVol *m = home_unit_vol(g, mi, u, &own);
    const double dy = unit_dy(d, u), P = g->plinth, sh = g->storeyH, zf = m->z0;
    hc_begin(d, u);
    if (p && p->kind == HP_ARCADE && cs->columns) {
        const double H = p->eaves - P;
        for (int side = 0; side < 2; ++side) {
            double cx, cz0, cz1, half;
            if (home_arcade_core(g, u, side, &cx, &cz0, &cz1, &half)) {
                if (side == 1) {   /* a line's column belongs to the unit on its west */
                    const double q[3] = { cx, P + dy, 0.5 * (cz0 + cz1) };
                    hc_push_wall(d, q, FRONT_M[0], FRONT_M[1]);
                    pm_scale(d->pm, 1.0f, (float)(H / HK_COL_H), 1.0f);
                    pm_place(d->pm, PMK_H_COLUMN);
                    hc_pop(d);
                }
            } else {   /* the row's end: its pier stands, a pilaster on its front */
                const double xa = side ? p->x1 : un->x0, xb = side ? un->x1 : p->x0;
                if (xb - xa > 0.25) put_front(d, PMK_H_PILASTER, 0.5 * (xa + xb), P + dy, zf, 0.0, fmin(1.0, (xb - xa) / (HK_PIL_W + 0.12)), H / HK_COL_H);
            }
        }
        if (cs->lanterns && un->door >= 0) {
            const HDoor *dr = &g->door[un->door];
            const double off = fmax(0.9, 0.5 * dr->width + 0.5), z = zf + 0.5 * (p->z1 - zf);
            for (int s = -1; s <= 1; s += 2) {
                const double x = dr->x + s * off;
                if (x > p->x0 + 0.3 && x < p->x1 - 0.3) lantern(d, x, p->eaves + dy - 0.01, z);
            }
        }
    }
    /* the upper storeys' pilasters */
    float s0, bw;
    const int nb = home_front_bays(g, mi, u, &s0, &bw);
    const int first = u == 0 || un->x0 > g->vol[mi].x0 + 0.05, last = u == g->nunit - 1 || un->x1 < g->vol[mi].x1 - 0.05;
    double xs[12];
    int nx = 0;
    xs[nx++] = first ? un->x0 + 0.24 : un->x0;   /* a shared line's pilaster centred on it, the row's end's inset */
    for (int b = 1; b < nb && nx < 11; ++b) xs[nx++] = s0 + b * bw;
    if (last) xs[nx++] = un->x1 - 0.24;
    for (int k = 1; k < m->storeys; ++k) {
        const double y0 = P + k * sh + dy;
        const double y1 = k + 1 < m->storeys ? P + (k + 1) * sh - 0.12 + dy : m->eaves + dy - (m->parapet == 1 ? 0.45 : 0.25);
        if (y1 - y0 < 1.8) continue;
        for (int i = 0; i < nx; ++i) {
            if (hc_window_near(d, FRONT_M, -zf, xs[i], y0 + 0.3, y1 - 0.3, -0.02)) continue;
            if (!open_at(d, xs[i], 0.5 * (y0 + y1), zf - 0.05)) continue;
            put_front(d, PMK_H_PILASTER, xs[i], y0, zf, 0.0, 1.0, (y1 - y0) / HK_COL_H);
        }
    }
    hc_done(d);
}

/* ---------------------------------------------------------------------------
 * The link house
 * ------------------------------------------------------------------------- */

static float carport_y(double t) { return (float)(HK_CARPORT_RISE * sin(3.14159265358979 * 0.8 * t)); }

/* Whether a car porch over xa..xb, D out from the front (its face at z1), springing at ys, is clear of what stands there */
static int carport_clear(const DC *d, double xa, double xb, double z1, double D, double ys, double dy) {
    static const double TX[3] = { 0.05, 0.5, 0.97 };
    for (int i = 0; i < 3; ++i)
        for (int k = 0; k < 3; ++k) {
            const double x = xa + 0.15 + (xb - xa - 0.3) * 0.5 * i, t = TX[k];
            if (!open_at(d, x, ys + carport_y(t) - 0.06, z1 - D * t)) return 0;
            if (!open_at(d, x, ys + carport_y(t) + 0.06, z1 - D * t - 0.02)) return 0;
        }
    for (int s = 0; s < 2; ++s)
        for (double y = dy + 0.3; y < ys; y += 0.6)
            if (!open_at(d, s ? xb - 0.12 : xa + 0.12, y, z1 - D + 0.1)) return 0;
    const double lo[3] = { xa, ys - 0.12, z1 - D }, hi[3] = { xb, ys + HK_CARPORT_RISE + 0.05, z1 - 0.05 };
    return hc_free(d, lo, hi);
}

/* The car porch's curved canopy from the front wall over the pad (the whole front where it is clear, else the pad), two
 * posts at its front; a roundel in a gable the street or a side sees. */
static void linkhouse(DC *d, int u, int mi) {
    const HGraph *g = d->g;
    const HCharSet *cs = &d->C->cs[u];
    const HUnit *un = &g->unit[u];
    const double dy = unit_dy(d, u);
    hc_begin(d, u);
    float px0, px1, pz1;
    if (cs->carport && home_unit_pad(g, u, &px0, &px1, &pz1)) {
        const double z1 = g->vol[mi].z0, D = fmin(6.0, z1 - 0.4), ys = g->plinth + 2.45 + dy;
        double xa = un->x0 + 0.12, xb = un->x1 - 0.12;
        int ok = D >= 3.7 && carport_clear(d, xa, xb, z1, D, ys, dy);
        if (!ok && D >= 3.7) { xa = px0 + 0.05; xb = px1 - 0.05; ok = xb - xa > 2.2 && carport_clear(d, xa, xb, z1, D, ys, dy); }
        if (ok) {
            const double L = hc_push_run_wall(d, FRONT_M, FRONT_E, -z1, xa, xb, ys, 0.0);
            pm_scale(d->pm, 1.0f, 1.0f, (float)(D / HK_CARPORT_D));
            hk_run(d->pm, PMK_H_CARPORT, (float)L, 1.6f);
            hc_pop(d);
            const double top = ys + carport_y(1.0) - 0.14;
            for (int s = 0; s < 2; ++s) {
                const double q[3] = { s ? xb - 0.12 : xa + 0.12, dy, z1 - D + 0.1 };
                hc_push_wall(d, q, FRONT_M[0], FRONT_M[1]);
                pm_scale(d->pm, 1.0f, (float)((top - dy) / HK_POST_H), 1.0f);
                pm_place(d->pm, PMK_H_POST_SQUARE);
                hc_pop(d);
                const double lo[3] = { q[0] - 0.15, dy, q[2] - 0.15 }, hi[3] = { q[0] + 0.15, top, q[2] + 0.15 };
                hc_occupy(d, lo, hi);
            }
            const double lo[3] = { xa, ys - 0.15, z1 - D - 0.05 }, hi[3] = { xb, ys + HK_CARPORT_RISE + 0.1, z1 };
            hc_occupy(d, lo, hi);
        } else hc_repair(d, HDR_REGION, "no room for the car porch over a %.1f m front yard", u, z1);
    }
    if (cs->gableVent) {
        int done = 0;
        for (int i = 0; i < d->C->nroof && !done; ++i) {
            const HsRoof *hr = &d->C->roof[i];
            const Roof *R = &hr->R;
            if (hr->unit != u || !hc_is_house_body(g->vol[hr->vol].role) || R->kind != HR_GABLE || R->F.n != 4) continue;
            for (int f = 0; f < 4 && !done; ++f) {
                if (R->role[f] != ER_VERGE || R->cut[f] || R->W.m[f][1] > 0.7) continue;   /* not the back's */
                const double *a = R->W.p[f], *b = R->W.p[(f + 1) % 4], *mm = R->W.m[f];
                const double half = 0.5 * sqrt((b[0] - a[0]) * (b[0] - a[0]) + (b[1] - a[1]) * (b[1] - a[1]));
                if (R->t * half < 1.1) continue;
                const double y = R->E + hr->dy + 0.42 * R->t * half;
                const double q[3] = { 0.5 * (a[0] + b[0]), y, 0.5 * (a[1] + b[1]) };
                if (!open_at(d, q[0] + mm[0] * 0.08, y, q[2] + mm[1] * 0.08) || open_at(d, q[0] - mm[0] * 0.06, y, q[2] - mm[1] * 0.06)) continue;
                if (hc_window_near(d, mm, mm[0] * q[0] + mm[1] * q[2], -mm[1] * q[0] + mm[0] * q[2], y - HK_VENT_R, y + HK_VENT_R, 0.1)) continue;
                hc_push_wall(d, q, mm[0], mm[1]);
                pm_place(d->pm, PMK_H_GABLE_VENT);
                hc_pop(d);
                done = 1;
            }
        }
    }
    hc_done(d);
}

/* ---------------------------------------------------------------------------
 * Japan
 * ------------------------------------------------------------------------- */

/* A slat screen (panel 5) on the front beside the door or its porch, where the wall is bare. */
static void japan_slats(DC *d, int u, int mi) {
    const HGraph *g = d->g;
    const HUnit *un = &g->unit[u];
    if (un->door < 0) return;
    const HDoor *dr = &g->door[un->door];
    const HVol *p = porch_of(g, u);
    const double dy = unit_dy(d, u), zf = g->vol[mi].z0, W = 1.0, H = 2.3, y0 = dy + 0.1;
    double e0 = dr->x - 0.5 * dr->width, e1 = dr->x + 0.5 * dr->width;
    if (p) { e0 = fmin(e0, p->x0); e1 = fmax(e1, p->x1); }
    hc_begin(d, u);
    int placed = 0;
    for (int s = 0; s < 2 && !placed; ++s) {
        const double xa = s ? e0 - 0.25 - W : e1 + 0.25, xb = xa + W;
        if (xa < un->x0 + 0.15 || xb > un->x1 - 0.15) continue;
        const double lo[3] = { xa, y0, zf - 0.08 }, hi[3] = { xb, y0 + H, zf - 0.005 };
        if (!open_box(d, lo, hi) || open_at(d, 0.5 * (xa + xb), y0 + 1.0, zf + 0.05)) continue;
        if (hc_window_near(d, FRONT_M, -zf, 0.5 * (xa + xb), y0, y0 + H, 0.5 * W + 0.1)) continue;
        const double L = hc_push_run_wall(d, FRONT_M, FRONT_E, -zf, xa, xb, y0, 0.0);
        pm_scale(d->pm, (float)L, (float)H, 1.0f);
        pm_place(d->pm, PMK_H_SLATS);
        hc_pop(d);
        hc_occupy(d, lo, hi);
        placed = 1;
    }
    if (!placed) hc_repair(d, HDR_REGION, "no bare wall beside the door for a slat screen (%.1f m front)", u, un->x1 - un->x0);
    hc_done(d);
}

/* ---------------------------------------------------------------------------
 * HM5b2b: South Asia, the Middle East and Africa
 * ------------------------------------------------------------------------- */

/* Whether a street window of unit u's (other than `skip`) reaches into x0..x1 by y0..y1 on the front wall (face at z) */
static int front_windows_in(const DC *d, int u, double z, double x0, double x1, double y0, double y1, const HsWin *skip) {
    const Ctx *C = d->C;
    for (int i = 0; i < C->nwin; ++i) {
        const HsWin *w = &C->win[i];
        if (w == skip || w->unit != u || w->m[1] > -0.7 || fabs(w->at + z) > 0.05) continue;
        const double a = fmin(w->a0 * w->e[0], (w->a0 + w->w) * w->e[0]), b = fmax(w->a0 * w->e[0], (w->a0 + w->w) * w->e[0]);
        if (b > x0 && a < x1 && w->y1 > y0 && w->y0 < y1) return 1;
    }
    return 0;
}

/* The RCC's shop: a tin awning over its opening in the front wall (the sheet's panel 1 neighbours'; a five-foot way's shop has
 * a roof already) */
static void rcc_awning(DC *d, int u, int mi, const HVol *p) {
    const HGraph *g = d->g;
    const HUnit *un = &g->unit[u];
    if (un->shopX1 <= un->shopX0 || (p && p->kind == HP_ARCADE)) return;
    const double dy = unit_dy(d, u), P = g->plinth, zf = g->vol[mi].z0;
    const double top = P + fmin(2.7, g->storeyH - 0.45), y = top + 0.15 + dy, xa = un->shopX0 - 0.15, xb = un->shopX1 + 0.15;
    const double lo[3] = { xa, y - HK_TIN_DROP - 0.1, zf - HK_TIN_D - 0.05 }, hi[3] = { xb, y + 0.05, zf - 0.03 };
    hc_begin(d, u);
    if (open_box(d, lo, hi) && !front_windows_in(d, u, zf, xa, xb, y - 0.05, y + 0.3, NULL)) {
        const double L = hc_push_run_wall(d, FRONT_M, FRONT_E, -zf, xa, xb, y, 0.0);
        hk_run(d->pm, PMK_H_AWNING_TIN, (float)L, 1.0f);
        hc_pop(d);
        hc_occupy(d, lo, hi);
    } else hc_repair(d, HDR_REGION, "no room over its shop for a tin awning (%.1f m front yard)", u, zf);
    hc_done(d);
}

/* The Art Deco bungalow's parapet (its sheet's panel 5): the pediment and its roundel on the main's front parapet, over the
 * veranda's middle (else the unit's front's) */
static void deco_roundel(DC *d, int u, int mi, const HVol *p) {
    const HGraph *g = d->g;
    const HUnit *un = &g->unit[u];
    HVol own;
    const HVol *m = home_unit_vol(g, mi, u, &own);
    if (m->roof != HR_FLAT || m->parapet != 2) return;
    const double dy = unit_dy(d, u), a = fmax(un->x0, m->x0), b = fmin(un->x1, m->x1);
    double cx = p && p->kind == HP_VERANDA ? 0.5 * (p->x0 + p->x1) : 0.5 * (a + b);
    const double sx = fmin(1.0, (b - a - 0.4) / HK_DECO_W);
    if (sx < 0.75) { hc_repair(d, HDR_REGION, "a front %.1f m wide: no room for the deco pediment", u, b - a); return; }
    const double hw = 0.5 * HK_DECO_W * sx;
    cx = fmax(a + hw + 0.2, fmin(b - hw - 0.2, cx));
    const double y = m->top + dy, zf = m->z0;
    const double lo[3] = { cx - hw, y, zf - 0.02 }, hi[3] = { cx + hw, y + HK_DECO_H, zf + 0.2 };
    hc_begin(d, u);
    if (hc_free(d, lo, hi)) {
        put_front(d, PMK_H_DECO_ROUNDEL, cx, y, zf, 0.0, sx, 1.0);
        hc_occupy(d, lo, hi);
    } else hc_repair(d, HDR_REGION, "something stands on its parapet where the deco pediment goes (%.0f)", u, 0.0);
    hc_done(d);
}

/* The pointed arch's carved surround (the Middle Eastern Villa sheet's panels 1, 5; the Courtyard's 1, 2, 4, 5) round an
 * opening at x0..x1 from its foot y (dy in it) springing s over it: the kit's built round HK_ARCH_W x HK_ARCH_SPRING,
 * stretched to it as the shell's arch is (POINT_RISE). Its alfiz clear of the windows, the wall's top and what stands there. */
static int pointed_surround(DC *d, int u, const HVol *m, double x0, double x1, double y, double s, double zf) {
    const double sx = (x1 - x0) / HK_ARCH_W, sy = s / HK_ARCH_SPRING, cx = 0.5 * (x0 + x1);
    const double hw = (HK_ARCH_ALFIZ + 0.05) * sx, top = y + (hk_arch_apex(HK_ARCH_BAND) + 0.37) * sy;
    const HUnit *un = &d->g->unit[u];
    /* on its own front's wall (a row's main's slice; a detached plot is wider than its house) */
    if (cx - hw < fmax(un->x0, m->x0) + 0.1 || cx + hw > fmin(un->x1, m->x1) - 0.1) return 0;
    if (top > m->top + unit_dy(d, u) - 0.12) return 0;
    for (int i = 0; i < d->g->nbalc; ++i) {   /* nor into a carved balcony's opening (a loggia off its door) */
        const HBalcony *b = &d->g->balc[i];
        const double by = home_balcony_floor(d->g, b) + unit_dy(d, u);
        if (b->unit == u && home_balcony_carved(b->kind) && by > y + 0.05 && by < top && b->x0 < cx + hw && b->x1 > cx - hw) return 0;
    }
    if (front_windows_in(d, u, zf, cx - hw - 0.05, cx + hw + 0.05, y, top + 0.05, NULL)) return 0;
    const double lo[3] = { cx - hw, y, zf - 0.11 }, hi[3] = { cx + hw, top, zf - 0.01 };
    if (!hc_free(d, lo, hi)) return 0;
    for (int k = -1; k <= 1; k += 2)   /* nothing standing before the wall at its sides (a boundary, a porch) */
        if (!open_at(d, cx + k * (hw - 0.1), y + 1.0, zf - 0.15) || !open_at(d, cx + k * (hw - 0.1), top - 0.2, zf - 0.15)) return 0;
    put_front(d, PMK_H_ARCH_SURROUND, cx, y, zf, 0.0, sx, sy);
    hc_occupy(d, lo, hi);
    return 1;
}

/* A unit's great arch: round the villa's pointed loggia (its sheet's panel 1), else round the door's reveal */
static void arch_surround(DC *d, int u, int mi, const HVol *p) {
    const HGraph *g = d->g;
    HVol own;
    const HVol *m = home_unit_vol(g, mi, u, &own);
    const double dy = unit_dy(d, u);
    hc_begin(d, u);
    int done = 0;
    for (int i = 0; i < g->nbalc && !done; ++i) {
        const HBalcony *b = &g->balc[i];
        if (b->unit != u || b->kind != HBK_LOGGIA || !b->arch) continue;
        const double y = home_balcony_floor(g, b), floorY = y + BALC_DROP, head = fmin(floorY + 2.6, m->eaves - 0.3);
        done = pointed_surround(d, u, m, b->x0, b->x1, y + dy, (head - y) / (1.0 + POINT_RISE), b->z);
    }
    if (!done && p && p->kind == HP_RECESSED && p->arch) {
        const double foot = home_style_street(g->style) ? 0.0 : g->plinth;
        const double spring = p->eaves - 0.01 * p->arch - foot;
        done = pointed_surround(d, u, m, p->x0, p->x1, foot + dy, spring, m->z0);
    }
    if (!done) hc_repair(d, HDR_REGION, "no room round its arch for the carved surround (%.0f)", u, 0.0);
    hc_done(d);
}

/* A timber mashrabiya oriel (the Middle Eastern Villa's panel 4, the Courtyard's 2) out over an upper street window: its
 * lattice before the window, its floor on corbels under the sill */
static void mashrabiya(DC *d, int u, int mi) {
    const HGraph *g = d->g;
    const Ctx *C = d->C;
    HVol own;
    const HVol *m = home_unit_vol(g, mi, u, &own);
    const double dy = unit_dy(d, u);
    const uint32_t h = hash_combine(g->unit[u].seed, 0x3A5Bu);
    const int start = (int)(hash_combine(h, 1u) % (uint32_t)(C->nwin ? C->nwin : 1));
    hc_begin(d, u);
    int placed = 0;
    for (int t = 0; t < C->nwin && !placed; ++t) {
        const HsWin *w = &C->win[(start + t) % C->nwin];
        if (w->unit != u || w->storey < 1 || w->balc >= 0 || w->bay || w->m[1] > -0.7 || fabs(w->at + m->z0) > 0.05) continue;
        const double cx = w->e[0] * (w->a0 + 0.5 * w->w), sx = fmax(0.8, fmin(1.15, (w->w + 0.6) / HK_MASH_W));
        const double sy = fmax(0.85, fmin(1.2, (w->y1 - w->y0 + 0.75) / HK_MASH_H)), y = w->y0 - 0.45 * sy, zf = -w->at;
        const double hw = 0.5 * HK_MASH_W * sx + 0.12, top = y + (HK_MASH_H + 0.22) * sy;
        if (top > m->top + dy - 0.1 || cx - hw < fmax(g->unit[u].x0, m->x0) + 0.1 || cx + hw > fmin(g->unit[u].x1, m->x1) - 0.1) continue;
        if (front_windows_in(d, u, zf, cx - hw - 0.1, cx + hw + 0.1, y - 0.75 * sy, top + 0.1, w)) continue;
        const double lo[3] = { cx - hw, y - 0.72 * sy, zf - HK_MASH_D - 0.12 }, hi[3] = { cx + hw, top, zf - 0.005 };
        if (!open_box(d, lo, hi)) continue;
        put_front(d, PMK_H_MASHRABIYA, cx, y, zf, 0.0, sx, sy);
        hc_occupy(d, lo, hi);
        placed = 1;
    }
    if (!placed) hc_repair(d, HDR_REGION, "no upper street window with room for a mashrabiya (%.0f)", u, 0.0);
    hc_done(d);
}

/* A girih screen (the Middle Eastern Villa's panels 1, 2): two by two of the kit's panels over an upper street window, 0.06 m
 * off the wall; else two high on bare wall beside the loggia */
static void girih(DC *d, int u, int mi) {
    const HGraph *g = d->g;
    const Ctx *C = d->C;
    HVol own;
    const HVol *m = home_unit_vol(g, mi, u, &own);
    const double dy = unit_dy(d, u), off = 0.06;
    hc_begin(d, u);
    int placed = 0;
    for (int i = 0; i < C->nwin && !placed; ++i) {
        const HsWin *w = &C->win[i];
        if (w->unit != u || w->storey < 1 || w->balc >= 0 || w->bay || w->m[1] > -0.7 || fabs(w->at + m->z0) > 0.05) continue;
        float s0, bw;
        if (home_front_bays(g, mi, u, &s0, &bw) <= 0) continue;
        const double cx = w->e[0] * (w->a0 + 0.5 * w->w), zf = -w->at;
        const double S = fmin(2.0 * HK_GIRIH, fmax(w->w + 0.5, fmin(bw - 0.35, 2.0 * HK_GIRIH))), k = S / (2.0 * HK_GIRIH);
        const double yc = 0.5 * (w->y0 + w->y1), y0 = yc - 0.5 * S, y1 = yc + 0.5 * S;
        if (y0 < w->floorY + 0.05 || y1 > m->top + dy - 0.15 || k < 0.75) continue;
        if (cx - 0.5 * S < fmax(g->unit[u].x0, m->x0) + 0.1 || cx + 0.5 * S > fmin(g->unit[u].x1, m->x1) - 0.1) continue;
        if (front_windows_in(d, u, zf, cx - 0.5 * S - 0.05, cx + 0.5 * S + 0.05, y0, y1, w)) continue;
        const double lo[3] = { cx - 0.5 * S, y0, zf - off - 0.06 }, hi[3] = { cx + 0.5 * S, y1, zf - 0.005 };
        if (!open_box(d, lo, hi)) continue;
        for (int a = 0; a < 2; ++a)
            for (int b = 0; b < 2; ++b) {
                /* the panel's x runs the kit's way along the wall (hc_push_wall): its frame is square, so each sits as a cell */
                const double x = cx - 0.5 * S + 0.5 * S * a + (d->sx > 0.0 ? 0.5 * S : 0.0);
                put_front(d, PMK_H_GIRIH, x, y0 + 0.5 * S * b, zf, off, k, k);
            }
        hc_occupy(d, lo, hi);
        placed = 1;
    }
    /* else a tall screen, a panel by two, on the bare wall of an upper storey (beside the great arch, as panel 1's) */
    float s0, bw;
    const int nb = home_front_bays(g, mi, u, &s0, &bw);
    const double wa = fmax(g->unit[u].x0, m->x0), wb = fmin(g->unit[u].x1, m->x1), zf = m->z0, kk = 0.9;
    const double W = HK_GIRIH * kk, H = 2.0 * HK_GIRIH * kk;
    for (int k = 1; k < m->storeys && !placed && nb > 0; ++k) {
        const double y0 = g->plinth + k * g->storeyH + dy + 0.3, y1 = y0 + H;
        if (y1 > m->top + dy - 0.15) continue;
        for (int t = 0; t + 1 < 2 * nb && !placed; ++t) {   /* the bays' middles and the lines between them */
            const double cx = s0 + 0.5 * bw * (t + 1);
            if (cx - 0.5 * W < wa + 0.15 || cx + 0.5 * W > wb - 0.15) continue;
            if (front_windows_in(d, u, zf, cx - 0.5 * W - 0.1, cx + 0.5 * W + 0.1, y0, y1, NULL)) continue;
            const double lo[3] = { cx - 0.5 * W, y0, zf - off - 0.06 }, hi[3] = { cx + 0.5 * W, y1, zf - 0.005 };
            if (!open_box(d, lo, hi)) continue;
            for (int b = 0; b < 2; ++b) put_front(d, PMK_H_GIRIH, cx - 0.5 * W + (d->sx > 0.0 ? W : 0.0), y0 + 0.5 * H * b, zf, off, kk, kk);
            hc_occupy(d, lo, hi);
            placed = 1;
        }
    }
    if (!placed) hc_repair(d, HDR_REGION, "no upper street window or bare wall with room for a girih screen (%.0f)", u, 0.0);
    hc_done(d);
}

/* Waterspouts through the front's parapet at the deck (the Courtyard's panel 4): n along the unit's front, clear of the
 * windows under them and of what the wall carries */
static void waterspouts(DC *d, int u, int mi, int n) {
    const HGraph *g = d->g;
    HVol own;
    const HVol *m = home_unit_vol(g, mi, u, &own);
    if (m->roof != HR_FLAT || m->parapet != 2) return;
    const HUnit *un = &g->unit[u];
    const double dy = unit_dy(d, u), y = home_deck_y(m) + dy, zf = m->z0, a = fmax(un->x0, m->x0) + 0.5, b = fmin(un->x1, m->x1) - 0.5;
    if (b - a < 0.5) return;
    hc_begin(d, u);
    int got = 0;
    /* the evenly spaced places first, then towards the ends (clear of a great arch's surround in the middle), then between */
    static const double MORE[6] = { 0.1, 0.9, 0.25, 0.75, 0.4, 0.6 };
    for (int k = 0; k < n + 6 && got < n; ++k) {
        const double x = a + (b - a) * (k < n ? (k + 0.5) / n : MORE[k - n]);
        const double lo[3] = { x - 0.12, y - 0.32, zf - HK_SPOUT_L - 0.05 }, hi[3] = { x + 0.12, y + 0.14, zf - 0.005 };
        if (front_windows_in(d, u, zf, x - 0.3, x + 0.3, y - 1.0, y + 0.3, NULL) || !open_box(d, lo, hi)) continue;
        put_front(d, PMK_H_WATERSPOUT, x, y, zf, 0.0, 1.0, 1.0);
        hc_occupy(d, lo, hi);
        got++;
    }
    hc_done(d);
}

/* A wind tower (the Middle Eastern Villa's panel 5) on the unit's deck, its back half, clear of what stands on the roof (the
 * tanks and panels of the retrofit layer keep clear of it after) */
static void wind_tower(DC *d, int u, int mi) {
    const HGraph *g = d->g;
    HVol own;
    const HVol *m = home_unit_vol(g, mi, u, &own);
    if (m->roof != HR_FLAT || m->parapet != 2) return;
    const HUnit *un = &g->unit[u];
    const double dy = unit_dy(d, u), y = home_deck_y(m) + dy, a = fmax(un->x0, m->x0) + 0.25, b = fmin(un->x1, m->x1) - 0.25;
    const double z0 = m->z0 + 0.25, z1 = m->z1 - 0.25;
    const double k = fmin(1.0, fmin(b - a - 0.4, z1 - z0 - 0.4) / HK_WIND_B), hb = 0.5 * HK_WIND_B * k + 0.1;
    hc_begin(d, u);
    int placed = 0;
    if (k >= 0.7)
        for (int t = 0; t < 6 && !placed; ++t) {
            /* a back corner, the back's middle, the middle */
            const double x = t % 3 == 0 ? a + hb + 0.2 : t % 3 == 1 ? b - hb - 0.2 : 0.5 * (a + b);
            const double z = t < 3 ? z1 - hb - 0.2 : 0.5 * (z0 + z1);
            const double lo[3] = { x - hb, y + 0.02, z - hb }, hi[3] = { x + hb, y + HK_WIND_H * k + 0.1, z + hb };
            if (!open_box(d, lo, hi)) continue;
            const double q[3] = { x, y, z };
            hc_push_wall(d, q, FRONT_M[0], FRONT_M[1]);
            pm_scale(d->pm, (float)k, (float)k, (float)k);
            pm_place(d->pm, PMK_H_WIND_TOWER);
            hc_pop(d);
            hc_occupy(d, lo, hi);
            placed = 1;
        }
    if (!placed) hc_repair(d, HDR_REGION, "no room on its deck for a wind tower (%.1f m)", u, b - a);
    hc_done(d);
}

/* ---------------------------------------------------------------------------
 * HM5b2c: Southern Europe and Latin America
 * ------------------------------------------------------------------------- */

/* Whether a balcony's slab over unit u's front comes down into x0..x1 under `top` (dy in it) */
static int slab_over(const DC *d, int u, double x0, double x1, double top) {
    for (int i = 0; i < d->g->nbalc; ++i) {
        const HBalcony *b = &d->g->balc[i];
        if (b->unit != u || b->x1 < x0 || b->x0 > x1) continue;
        const double under = home_balcony_floor(d->g, b) - (home_balcony_carved(b->kind) ? 0.0 : BALC_SLAB) + unit_dy(d, u);
        if (under < top + 0.03) return 1;
    }
    return 0;
}

/* The round arch's stone surround (the Villa sheet's panel 1, the Colonial's 1, 3) round the arched reveal's mouth: the kit's
 * built round HK_RARCH_W x HK_RARCH_SPRING and stretched to it, as the shell cut the reveal's arch (ROUND_RISE) */
static void stone_arch(DC *d, int u, int mi, const HVol *p) {
    const HGraph *g = d->g;
    if (!p || p->kind != HP_RECESSED || !p->arch) return;
    HVol own;
    const HVol *m = home_unit_vol(g, mi, u, &own);
    const HUnit *un = &g->unit[u];
    const double dy = unit_dy(d, u), foot = home_style_street(g->style) ? 0.0 : g->plinth, zf = m->z0;
    const double spring = p->eaves - 0.01 * p->arch - foot, sx = (p->x1 - p->x0) / HK_RARCH_W, sy = spring / HK_RARCH_SPRING;
    const double cx = 0.5 * (p->x0 + p->x1), hw = (0.5 * HK_RARCH_W + 0.25) * sx, y = foot + dy;
    const double top = y + spring + 0.01 * p->arch + (0.2 + 0.12) * sy;   /* (its band and the keystone over the crown) */
    hc_begin(d, u);
    int ok = cx - hw >= fmax(un->x0, m->x0) + 0.05 && cx + hw <= fmin(un->x1, m->x1) - 0.05 && top < m->eaves + dy - 0.1;
    if (ok && (slab_over(d, u, cx - hw, cx + hw, top) || front_windows_in(d, u, zf, cx - hw - 0.05, cx + hw + 0.05, y, top + 0.05, NULL))) ok = 0;
    const double lo[3] = { cx - hw, y, zf - 0.13 }, hi[3] = { cx + hw, top, zf - 0.01 };
    if (ok && !hc_free(d, lo, hi)) ok = 0;
    for (int k = -1; k <= 1 && ok; k += 2)   /* nothing standing before the wall at its sides (a boundary, a porch) */
        if (!open_at(d, cx + k * (hw - 0.08), y + 1.0, zf - 0.15)) ok = 0;
    if (ok) {
        put_front(d, PMK_H_ARCH_STONE, cx, y, zf, 0.0, sx, sy);
        hc_occupy(d, lo, hi);
    } else hc_repair(d, HDR_REGION, "no room round its arched door for the stone surround (%.0f)", u, 0.0);
    hc_done(d);
}

/* A stucco crest on the wall over a square door's reveal (the Colonial sheet's panels 2, 4, 6) */
static void door_crest(DC *d, int u, int mi, const HVol *p) {
    const HGraph *g = d->g;
    if (!p || p->kind != HP_RECESSED || p->arch) return;
    HVol own;
    const HVol *m = home_unit_vol(g, mi, u, &own);
    const double dy = unit_dy(d, u), zf = m->z0, cx = 0.5 * (p->x0 + p->x1);
    const double sx = fmin(1.3, (p->x1 - p->x0 + 0.3) / HK_WCREST_W), hw = 0.5 * HK_WCREST_W * sx, y = p->eaves + dy + 0.03;
    const double top = y + HK_WCREST_H;
    hc_begin(d, u);
    const double lo[3] = { cx - hw, y, zf - 0.1 }, hi[3] = { cx + hw, top, zf - 0.01 };
    if (top < m->eaves + dy - 0.1 && !slab_over(d, u, cx - hw, cx + hw, top) && !front_windows_in(d, u, zf, cx - hw, cx + hw, y, top, NULL) &&
        hc_free(d, lo, hi)) {
        put_front(d, PMK_H_WIN_CREST, cx, y, zf, 0.0, sx, 1.0);
        hc_occupy(d, lo, hi);
    } else hc_repair(d, HDR_REGION, "no room over its door for the stucco crest (%.0f)", u, 0.0);
    hc_done(d);
}

static int cut(Ival *r, int n, double x0, double x1, int max);
/* The villa's pergola on its front, beside the door on the side with more wall (the Villa sheet's panel 4; the vignette's): its
 * rafters from the wall over the ground floor's heads, the beam on two posts */
static void pergola(DC *d, int u, int mi) {
    const HGraph *g = d->g;
    const HUnit *un = &g->unit[u];
    HVol own;
    const HVol *m = home_unit_vol(g, mi, u, &own);
    if (d->doorX[u] > 1e8) return;
    const double dy = unit_dy(d, u), zf = m->z0, a = fmax(un->x0, m->x0) + 0.3, b = fmin(un->x1, m->x1) - 0.3;
    /* the longest stretch of its front clear of the door and of the first floor's balconies */
    Ival r[16] = { { a, b } };
    int n = cut(r, 1, d->doorX[u] - d->doorHalf[u] - 0.3, d->doorX[u] + d->doorHalf[u] + 0.3, 16);
    for (int i = 0; i < g->nbalc; ++i)
        if (g->balc[i].unit == u && g->balc[i].storey == 1) n = cut(r, n, g->balc[i].x0 - 0.1, g->balc[i].x1 + 0.1, 16);
    double xa = 0.0, xb = 0.0;
    for (int i = 0; i < n; ++i) if (r[i].b - r[i].a > xb - xa) { xa = r[i].a; xb = r[i].b; }
    if (xb - xa > 4.0) { if (fabs(xa - a) < 1e-6) xa = xb - 4.0; else xb = xa + 4.0; }
    /* (just under the first floor: over the ground floor's heads and what stands round them, under the upper sills) */
    const double ytop = g->plinth + g->storeyH - 0.1 + dy;
    const double plo[3] = { xa, ytop - 0.22, zf - 0.12 }, phi[3] = { xb, ytop, zf - 0.01 };   /* its wall plate */
    hc_begin(d, u);
    int placed = 0;
    if (xb - xa >= 1.8 && ytop < m->eaves + dy - 0.3 && !front_windows_in(d, u, zf, xa, xb, ytop - 0.25, ytop + 0.05, NULL) &&
        hc_free(d, plo, phi) && !slab_over(d, u, xa, xb, ytop + 0.05)) {
        static const double SZ[3] = { 1.0, 0.85, 0.72 };
        for (int k = 0; k < 3 && !placed; ++k) {
            const double D = HK_PERGOLA_D * SZ[k];
            /* (its rafters out over what the ground floor set on its wall: the box from 0.25 m out) */
            const double lo[3] = { xa, dy + 0.15, zf - D - 0.05 }, hi[3] = { xb, ytop + 0.05, zf - 0.25 };
            if (!open_box(d, lo, hi)) continue;
            const double L = hc_push_run_wall(d, FRONT_M, FRONT_E, -zf, xa, xb, ytop, 0.0);
            pm_scale(d->pm, 1.0f, 1.0f, (float)SZ[k]);
            hk_run(d->pm, PMK_H_PERGOLA, (float)L, 1.0f);
            hc_pop(d);
            const double zb = (HK_PERGOLA_D - 0.39) * SZ[k], ph = ytop - 0.4 - dy;
            for (int s = 0; s < 2; ++s) {
                const double p[3] = { s ? xb - 0.12 : xa + 0.12, dy, zf };
                hc_push_wall(d, p, FRONT_M[0], FRONT_M[1]);
                pm_translate(d->pm, 0.0f, 0.0f, (float)zb);
                pm_scale(d->pm, 1.0f, (float)ph, 1.0f);
                pm_place(d->pm, PMK_H_PERGOLA_POST);
                hc_pop(d);
            }
            hc_occupy(d, lo, hi);
            hc_occupy(d, plo, phi);
            placed = 1;
        }
    }
    if (!placed) hc_repair(d, HDR_REGION, "no room on its front for a pergola (%.1f m of wall)", u, xb - xa);
    hc_done(d);
}

/* Cuts x0..x1 out of the runs r (n of them, at most max) */
static int cut(Ival *r, int n, double x0, double x1, int max) {
    Ival o[16];
    int k = 0;
    for (int i = 0; i < n; ++i) {
        if (x1 <= r[i].a || x0 >= r[i].b) { if (k < 16) o[k++] = r[i]; continue; }
        if (x0 > r[i].a + 0.3 && k < 16) { o[k].a = r[i].a; o[k].b = x0; k++; }
        if (x1 < r[i].b - 0.3 && k < 16) { o[k].a = x1; o[k].b = r[i].b; k++; }
    }
    if (k > max) k = max;
    memcpy(r, o, sizeof(Ival) * (size_t)k);
    return k;
}

/* An upright frame strip from y0 to y1 centred at x on the front (face at zf) */
static void strip_up(DC *d, double x, double y0, double y1, double zf) {
    const double p[3] = { x, y0, zf };
    hc_push_wall(d, p, FRONT_M[0], FRONT_M[1]);
    pm_translate(d->pm, 0.5f * HK_FRAME_W, 0.0f, 0.0f);
    pm_rotate_z(d->pm, 0.5f * 3.14159265f);
    pm_scale(d->pm, (float)(y1 - y0), 1.0f, 1.0f);
    pm_place(d->pm, PMK_H_FRAME_STRIP);
    hc_pop(d);
}

/* The self-built house's concrete frame bare on its front (its sheet's panels 1-6): beams along each floor and the roof's edge,
 * columns at its ends and between the bays, storey by storey, each clear of the openings, the balconies' slabs and what stands
 * on the wall */
static void selfbuilt_frame(DC *d, int u, int mi) {
    const HGraph *g = d->g;
    const Ctx *C = d->C;
    const HUnit *un = &g->unit[u];
    HVol own;
    const HVol *m = home_unit_vol(g, mi, u, &own);
    const double dy = unit_dy(d, u), zf = m->z0, xa = fmax(un->x0, m->x0), xb = fmin(un->x1, m->x1), P = g->plinth;
    if (xb - xa < 2.0 || m->storeys < 1) return;
    const double W = HK_FRAME_W, top = m->eaves + dy;
    hc_begin(d, u);
    /* the beams: each upper floor's and the roof's */
    for (int k = 1; k <= m->storeys; ++k) {
        const double y = (k == m->storeys ? m->eaves : P + k * g->storeyH) + dy;
        Ival r[16] = { { xa + 0.02, xb - 0.02 } };
        int n = 1;
        for (int i = 0; i < g->nbalc; ++i) {
            const HBalcony *b = &g->balc[i];
            const double by = home_balcony_floor(g, b) + dy;
            if (b->unit == u && !home_balcony_carved(b->kind) && by > y - 0.5 && by < y + 0.3) n = cut(r, n, b->x0 - 0.05, b->x1 + 0.05, 16);
        }
        for (int i = 0; i < C->nwin; ++i) {
            const HsWin *w = &C->win[i];
            if (w->unit != u || w->m[1] > -0.7 || fabs(w->at + zf) > 0.05 || w->y1 < y - W - 0.03 || w->y0 > y + 0.03) continue;
            n = cut(r, n, fmin(w->a0 * w->e[0], (w->a0 + w->w) * w->e[0]) - 0.05, fmax(w->a0 * w->e[0], (w->a0 + w->w) * w->e[0]) + 0.05, 16);
        }
        for (int i = 0; i < n; ++i) {
            if (r[i].b - r[i].a < 0.4) continue;
            const double lo[3] = { r[i].a, y - W, zf - 0.07 }, hi[3] = { r[i].b, y, zf - 0.01 };
            if (!hc_free(d, lo, hi)) continue;
            const double L = hc_push_run_wall(d, FRONT_M, FRONT_E, -zf, r[i].a, r[i].b, y - W, 0.0);
            hk_run(d->pm, PMK_H_FRAME_STRIP, (float)L, 0.0f);
            hc_pop(d);
        }
    }
    /* the columns: at its ends (inside its own front) and on the bays' lines */
    float s0, bw;
    const int nb = home_front_bays(g, mi, u, &s0, &bw);
    double xs[12];
    int nx = 0;
    xs[nx++] = xa + 0.5 * W + 0.02;
    for (int j = 1; j < nb && nx < 11; ++j) xs[nx++] = s0 + j * bw;
    xs[nx++] = xb - 0.5 * W - 0.02;
    for (int j = 0; j < nx; ++j) {
        const double x = xs[j];
        for (int k = 0; k < m->storeys; ++k) {
            const double y0 = (k ? P + k * g->storeyH : 0.0) + dy, y1 = (k + 1 == m->storeys ? m->eaves : P + (k + 1) * g->storeyH) + dy - W;
            if (y1 - y0 < 1.0 || y1 > top) continue;
            if (front_windows_in(d, u, zf, x - 0.5 * W - 0.04, x + 0.5 * W + 0.04, y0, y1, NULL)) continue;
            if (k == 0 && un->shopX1 > un->shopX0 && x + 0.5 * W > un->shopX0 - 0.04 && x - 0.5 * W < un->shopX1 + 0.04) continue;
            int door = 0;
            for (int i = 0; i < C->ndoor && !door; ++i) {
                const HsDoor *dr = &C->door[i];
                if (dr->unit == u && !dr->porch && fabs(x - dr->x) < 0.5 * dr->w + 0.5 * W + 0.06 && dr->y0 < y1) door = 1;
            }
            const HVol *p = porch_of(g, u);   /* (nor down a recess's or a five-foot way's mouth) */
            if (k == 0 && p && home_porch_recessed(p->kind) && x + 0.5 * W > p->x0 - 0.04 && x - 0.5 * W < p->x1 + 0.04) door = 1;
            if (door) continue;
            const double lo[3] = { x - 0.5 * W, y0, zf - 0.07 }, hi[3] = { x + 0.5 * W, y1, zf - 0.01 };
            if (!hc_free(d, lo, hi) || !open_at(d, x, 0.5 * (y0 + y1), zf - 0.1)) continue;
            strip_up(d, x, y0, y1, zf);
        }
    }
    hc_done(d);
}

/* The self-built shop's striped canvas awning over its opening (its sheet's panel 1) */
static void canvas_awning(DC *d, int u, int mi, const HVol *p) {
    const HGraph *g = d->g;
    const HUnit *un = &g->unit[u];
    if (un->shopX1 <= un->shopX0 || (p && p->kind == HP_ARCADE)) return;
    const double dy = unit_dy(d, u), P = g->plinth, zf = g->vol[mi].z0;
    const double top = P + fmin(2.7, g->storeyH - 0.45), y = top + 0.12 + dy;
    double xa = un->shopX0 - 0.1, xb = un->shopX1 + 0.1;
    const double n = floor(xb - xa);   /* (whole metres) */
    if (n < 1.0) return;
    xa = 0.5 * (xa + xb) - 0.5 * n; xb = xa + n;
    const double lo[3] = { xa, y - HK_AWNING_DROP - 0.1, zf - HK_AWNING_D - 0.05 }, hi[3] = { xb, y + 0.05, zf - 0.03 };
    hc_begin(d, u);
    if (open_box(d, lo, hi) && !front_windows_in(d, u, zf, xa, xb, y - 0.05, y + 0.3, NULL)) {
        const double L = hc_push_run_wall(d, FRONT_M, FRONT_E, -zf, xa, xb, y, 0.0);
        hk_run(d->pm, PMK_H_AWNING, (float)L, 1.0f);
        hc_pop(d);
        hc_occupy(d, lo, hi);
    } else hc_repair(d, HDR_REGION, "no room over its shop for an awning (%.1f m front)", u, xb - xa);
    hc_done(d);
}

/* HM5n2a: the mid-century's beams out under its flat roof's deep eaves (its sheet's panels 3, 4): squared timbers from inside
 * the front wall to just short of the fascia under the slab, about every 1.15 m along the front where nothing stands under
 * them. */
static void mc_beams(DC *d, int u, int mi) {
    const HGraph *g = d->g;
    const HVol *m = &g->vol[mi];
    if (!home_open_flat(g->style, m) || m->overhang < 0.6f) return;
    const double dy = unit_dy(d, u), zf = m->z0, len = m->overhang - 0.08 + 0.3;
    const double x0 = fmax(m->x0, g->unit[u].x0) + 0.35, x1 = fmin(m->x1, g->unit[u].x1) - 0.35;
    const int n = (int)floor((x1 - x0) / 1.15 + 0.5);
    if (n < 1) return;
    hc_begin(d, u);
    for (int k = 0; k <= n; ++k) {
        const double x = x0 + (x1 - x0) * k / n, y = m->eaves - 0.5 * HK_TMEMBER + dy;
        const double lo[3] = { x - 0.1, y - 0.1, zf - m->overhang + 0.1 }, hi[3] = { x + 0.1, y + 0.05, zf - 0.05 };
        if (!open_box(d, lo, hi)) continue;
        const double a[3] = { x + (d->sx > 0 ? -0.5 : 0.5) * HK_TMEMBER, y, zf + 0.3 }, dir[3] = { 0.0, 0.0, -1.0 };
        hc_push_along(d, a, dir);
        pm_scale(d->pm, (float)len, 1.0f, 1.0f);
        pm_place(d->pm, PMK_H_TIMBER_MEMBER);
        hc_pop(d);
    }
    hc_done(d);
}
/* HM5n2a: a breeze-block screen wall in the front yard beside the mid-century's door (its sheet's panel 1): two of the
 * retrofit kit's ring panels on the ground, a metre out from the wall, on the side away from its chimney mass. */
static void mc_screen(DC *d, int u, int mi) {
    const HGraph *g = d->g;
    const HUnit *un = &g->unit[u];
    if (un->door < 0) return;
    const HDoor *dr = &g->door[un->door];
    const double zf = g->vol[mi].z0, z = zf - 1.0, dy = unit_dy(d, u), W = 2.0 * HR_BREEZE;
    if (z < 0.6) return;
    double mass = 1e9;
    for (int i = 0; i < g->nchim; ++i) if (g->chim[i].on == HC_MASS) mass = g->chim[i].x;
    const int first = mass < 1e8 ? mass < dr->x : (int)(un->seed & 1u);
    hc_begin(d, u);
    for (int t = 0; t < 2; ++t) {
        const int right = (t == 0) == first;
        const double xa = right ? dr->x + 0.5 * dr->width + 0.7 : dr->x - 0.5 * dr->width - 0.7 - W, xb = xa + W;
        if (xa < un->x0 + 0.3 || xb > un->x1 - 0.3) continue;
        const double lo[3] = { xa, dy + 0.05, z - 0.12 }, hi[3] = { xb, dy + HR_BREEZE, z + 0.12 };
        if (!open_box(d, lo, hi)) continue;
        for (int k = 0; k < 2; ++k) {
            const double p[3] = { d->sx > 0 ? xa + (k + 1) * HR_BREEZE : xa + k * HR_BREEZE, dy, z };   /* (the kit's x runs along -sx) */
            hc_push_wall(d, p, FRONT_M[0], FRONT_M[1]);
            pm_place(d->pm, PMK_R_BREEZE_RING);
            hc_pop(d);
        }
        hc_occupy(d, lo, hi);
        break;
    }
    hc_done(d);
}

/* HM5n2b1: the builder's colonial (its sheet's panel 1). A run of the dentil cornice along a wall's face (m, at) from sa to sb
 * (along e) with its foot at y, where it is clear of what stands there; returns (the cornice turned back along the side
 * walls, butted as hk_pediment's) at the ends that are free corners. */
static void dentil_run(DC *d, const double m[2], double at, double sa, double sb, double y, int retA, int retB) {
    const double e[2] = { -m[1], m[0] }, D = PED_CORNICE_D;
    const double p0[3] = { m[0] * at + e[0] * sa, y + 0.5 * PED_CORNICE_H, m[1] * at + e[1] * sa }, dir[3] = { e[0], 0.0, e[1] };
    const double off[3] = { m[0] * 0.5 * D, 0.0, m[1] * 0.5 * D };
    Ival r[8];
    const int n = hc_clear_runs(d->C, p0, dir, off, 0.0, sb - sa, 0.1, 0.4, r, 8);
    for (int k = 0; k < n; ++k) {
        const double a = sa + r[k].a, b = sa + r[k].b;
        const double L = hc_push_run_wall(d, m, e, at, a, b, y, 0.0);
        hk_run(d->pm, PMK_H_CORNICE_DENTIL, (float)L, 1.0f);
        hc_pop(d);
        /* the returns: along the side wall at each free end, from the cornice's front back 0.1 m past the corner */
        for (int s = 0; s < 2; ++s) {
            if (!(s ? retB && b > sb - 0.05 : retA && a < sa + 0.05)) continue;
            const double sm[2] = { s ? e[0] : -e[0], s ? e[1] : -e[1] }, se[2] = { -sm[1], sm[0] };
            const double corner[2] = { m[0] * at + e[0] * (s ? b : a), m[1] * at + e[1] * (s ? b : a) };
            const double sat = sm[0] * corner[0] + sm[1] * corner[1];
            /* along the side wall: from D out in front of the front's face to 0.1 behind it */
            const double s0 = se[0] * (corner[0] + m[0] * D) + se[1] * (corner[1] + m[1] * D), s1 = se[0] * (corner[0] - m[0] * 0.1) + se[1] * (corner[1] - m[1] * 0.1);
            const double La = hc_push_run_wall(d, sm, se, sat, fmin(s0, s1), fmax(s0, s1), y, 0.0);
            hk_run(d->pm, PMK_H_CORNICE_DENTIL, (float)La, 1.0f);
            hc_pop(d);
        }
    }
}
static void colonial(DC *d, int u, int mi, const HVol *p) {
    const HGraph *g = d->g;
    const HCharSet *cs = &d->C->cs[u];
    const HVol *m = &g->vol[mi];
    const HUnit *un = &g->unit[u];
    const double dy = unit_dy(d, u);
    hc_begin(d, u);
    /* the front gable over the middle bays dressed as a pediment: the level cornice across its foot (the eaves' run's height),
     * the raking cornices up its rakes under the covering they carry; the link house's roundel as its vent */
    float xa = 0.0f, xb = 0.0f, pg, ft;
    const int xg = home_xgable(g, u, &xa, &xb, &pg, &ft);
    const double yl = home_cornice_top(m) - PED_CORNICE_H + dy;
    const double zx = m->z0 - un->xgOut;   /* (HM10b3a: design 3's section built out) */
    if (xg) {
        const double hw = 0.5 * (xb - xa), xc = 0.5 * (xa + xb), rise = hw * tan(pg * 0.017453292519943295);
        const double q[3] = { xc, yl, zx };
        hc_push_wall(d, q, FRONT_M[0], FRONT_M[1]);
        hk_pediment(d->pm, (float)hw, pg, 0.0f);
        hc_pop(d);
        const double yv = 0.5 * (m->eaves + ft + rise - PED_HEAD_H) - 0.05;
        if (yv - HK_VENT_R > m->eaves + 0.15 && yv + HK_VENT_R < ft + rise - PED_HEAD_H - 0.25) put_front(d, PMK_H_GABLE_VENT, xc, yv + dy, zx, 0.0, 1.0, 1.0);
    }
    /* the eaves' dentil cornice along the front (the main's slice of it), cut where the pediment's level one stands */
    if (cs->dentil && m->roof != HR_FLAT) {
        const double sa = fmax(m->x0, un->x0), sb = fmin(m->x1, un->x1);
        const int freeA = m->x0 >= un->x0 - 0.01, freeB = m->x1 <= un->x1 + 0.01;   /* (not at a party wall) */
        if (xg) {
            /* (HM10b3a: short of design 3's section's side walls, the fascias' ends there) */
            const double cut = un->xgOut > 0.0f ? 0.01 : 0.0;
            if (xa - sa > 0.3) dentil_run(d, FRONT_M, -m->z0, sa, xa - cut, yl, freeA, 0);
            if (sb - xb > 0.3) dentil_run(d, FRONT_M, -m->z0, xb + cut, sb, yl, 0, freeB);
        } else dentil_run(d, FRONT_M, -m->z0, sa, sb, yl, freeA, freeB);
        /* and the side-gabled garage's, along its front eaves, returned at its free end */
        for (int i = 0; i < g->nvol; ++i) {
            const HVol *w = &g->vol[i];
            if (w->role != HV_WING || w->kind != HWING_GARAGE || w->unit != u || w->roof != HR_GABLE || !w->ridgeX) continue;
            if (home_jut(g, u)) continue;   /* (HM10b3a: design 3's plain under its downlights, its panel's) */
            const int mainW = fabsf(w->x0 - m->x1) < 0.05f;
            dentil_run(d, FRONT_M, -w->z0, w->x0, w->x1, home_cornice_top(w) - PED_CORNICE_H + dy, !mainW, mainW);
        }
    }
    /* the portico's pediment: its entablature (the level cornice and its returns back to the wall) on the columns, the raking
     * cornices its covering's edge, at PORTICO_S */
    if (p && p->kind == HP_OPEN && p->roof == HR_GABLE) {
        const double half = 0.5 * (p->x1 - p->x0), S = PORTICO_S;
        const double q[3] = { 0.5 * (p->x0 + p->x1), home_portico_foot(p) + dy, p->z0 };
        hc_push_wall(d, q, FRONT_M[0], FRONT_M[1]);
        pm_scale(d->pm, (float)S, (float)S, (float)S);
        hk_pediment(d->pm, (float)(half / S), p->pitch, (float)((p->z1 - p->z0 - 0.01) / S));
        hc_pop(d);
    }
    /* by the garage doors (the shell's, the user's art: houseGarageDoor) */
    for (int i = 0; i < g->nvol; ++i) {
        const HVol *w = &g->vol[i];
        double gx, gw, gh;
        if (w->role != HV_WING || w->kind != HWING_GARAGE || w->unit != u || !home_garage_door(g, i, &gx, &gw, &gh)) continue;
        /* a lantern beside it, on the side away from the house */
        if (cs->ilantern & 2) {
            const int mainW = fabsf(w->x0 - m->x1) < 0.05f;
            const double x = mainW ? gx + gw + 0.38 : gx - 0.38, y = 1.95 + dy;
            const double lo[3] = { x - 0.15, y - 0.4, w->z0 - 0.45 }, hi[3] = { x + 0.15, y + 0.3, w->z0 - 0.02 };
            if (x > w->x0 + 0.15 && x < w->x1 - 0.15 && open_box(d, lo, hi)) { put_front(d, PMK_H_LANTERN_IRON, x, y, w->z0, 0.0, 0.85, 0.85); hc_occupy(d, lo, hi); }
        }
    }
    /* iron lanterns either side of the doorway, both or none: in the wall between its frame and the nearest window's shutter */
    if ((cs->ilantern & 1) && un->door >= 0) {
        const Ctx *C = d->C;
        const HDoor *dr = &g->door[un->door];
        const double span = home_door_span(dr), y = g->plinth + 1.8 + dy;
        double room = 0.9;
        for (int i = 0; i < C->nwin; ++i) {
            const HsWin *w = &C->win[i];
            if (w->unit != u || w->storey != 0 || w->kind != HSW_WINDOW || w->m[1] > -0.7 || fabs(w->at + dr->z) > 0.05) continue;
            const double near = fabs(w->a0 + 0.5 * w->w - dr->x) - 0.5 * w->w - (cs->shutters ? 0.5 * w->w + 0.06 : 0.06);
            room = fmin(room, near - 0.5 * span - 0.08);
        }
        const double off = 0.5 * span + 0.08 + fmin(0.5 * room, 0.4);
        double lo[2][3], hi[2][3];
        int ok = room >= 0.3;
        for (int s = 0; s < 2 && ok; ++s) {
            const double x = dr->x + (s ? off : -off);
            lo[s][0] = x - 0.13; lo[s][1] = y - 0.4; lo[s][2] = dr->z - 0.45;
            hi[s][0] = x + 0.13; hi[s][1] = y + 0.3; hi[s][2] = dr->z - 0.02;
            for (int k = 0; k < 8 && ok; ++k) ok = open_at(d, k & 1 ? hi[s][0] : lo[s][0], k & 2 ? hi[s][1] : lo[s][1], k & 4 ? hi[s][2] : lo[s][2]);
        }
        if (ok)
            for (int s = 0; s < 2; ++s) {
                put_front(d, PMK_H_LANTERN_IRON, dr->x + (s ? off : -off), y, dr->z, 0.0, 1.0, 1.0);
                hc_occupy(d, lo[s], hi[s]);
            }
    }
    hc_done(d);
}

/* HM5n2c: the triple-decker (its sheet's panels 1, 5). A cornice run (the kit's `module`, `D` its reach, foot at y) along a wall's
 * face (m, at) from sa to sb (along e), where it is clear of what stands there. */
/* (HM10b2b: S its section's scale, the triple-decker's design 5's cornice at the panel's size: H and D already scaled) */
static void cornice_run(DC *d, int module, double H, double D, double S, const double m[2], double at, double sa, double sb, double y) {
    const double e[2] = { -m[1], m[0] };
    const double p0[3] = { m[0] * at + e[0] * sa, y + 0.5 * H, m[1] * at + e[1] * sa }, dir[3] = { e[0], 0.0, e[1] };
    const double off[3] = { m[0] * 0.5 * D, 0.0, m[1] * 0.5 * D };
    Ival r[8];
    const int n = hc_clear_runs(d->C, p0, dir, off, 0.0, sb - sa, 0.1, 0.4, r, 8);
    for (int k = 0; k < n; ++k) {
        const double L = hc_push_run_wall(d, m, e, at, sa + r[k].a, sa + r[k].b, y, 0.0);
        if (S != 1.0) pm_scale(d->pm, 1.0f, (float)S, (float)S);
        hk_run(d->pm, module, (float)L, 1.0f);
        hc_pop(d);
    }
}
/* ---------------------------------------------------------------------------
 * HM10b2a: the triple-decker's designs (its sheet's panels 2 and 3; docs/residential-panels-na.md TD2, TD3): the stack's decks'
 * rails, design 2's breeze panels in their cast frames (the shell's) on the half of each upper deck nearer the bay and its
 * stack's railed roof, design 3's steel rails; downlights under every slab; the stoop's steel rails; design 3's curved rail round
 * the main's roof, the louvred panel on the side wall behind its drum, the louvres on the drum's two lower spandrels and the
 * aerials on its cap.
 * ------------------------------------------------------------------------- */

/* a steel rail along x (the row's) from x0 to x1 at y, z; along z where alongZ */
static void td_rail(DC *d, double x0, double z0, double len, double y, int alongZ) {
    if (len < 0.3) return;
    const double a[3] = { x0, y, z0 }, dd[3] = { alongZ ? 0.0 : 1.0, 0.0, alongZ ? 1.0 : 0.0 };
    hc_push_along(d, a, dd);
    hr_rail(d->pm, (float)len);
    hc_pop(d);
}
/* a railing along a path of n points (x, z) at y: one post at each turn (each length's own first, the last's end post) */
static void td_rail_path(DC *d, const double (*q)[2], int n, double y) {
    int last = -1;
    for (int i = 0; i + 1 < n; ++i)
        if (hypot(q[i + 1][0] - q[i][0], q[i + 1][1] - q[i][1]) >= 0.2) last = i;
    for (int i = 0; i <= last; ++i) {
        const double a[3] = { q[i][0], y, q[i][1] }, dd[3] = { q[i + 1][0] - q[i][0], 0.0, q[i + 1][1] - q[i][1] };
        const double L = sqrt(dd[0] * dd[0] + dd[2] * dd[2]);
        if (L < 0.2) continue;
        hc_push_along(d, a, dd);
        if (i < last) hr_rail_open(d->pm, (float)L); else hr_rail(d->pm, (float)L);
        hc_pop(d);
    }
}
/* a downlight under a slab's soffit at y */
static void td_downlight(DC *d, double x, double y, double z) {
    const double q[3] = { x, y, z };
    hc_push_wall(d, q, FRONT_M[0], FRONT_M[1]);
    pm_place(d->pm, PMK_R_DOWNLIGHT);
    hc_pop(d);
}
/* the kit's louvred leaf w by h on a wall facing (mx, mz), its middle's foot at c (centred: the frame's x runs the wall's
 * way as seen from outside, sx (mz, -mx) in the row's frame) */
static void td_louvre(DC *d, const double c[3], double mx, double mz, double w, double h, uint8_t part) {
    const double ex = d->sx * mz, ez = -d->sx * mx;
    const double p[3] = { c[0] - 0.5 * w * ex + 0.015 * mx, c[1], c[2] - 0.5 * w * ez + 0.015 * mz };
    hc_push_wall(d, p, mx, mz);
    pm_scale(d->pm, (float)w, (float)h, 1.0f);
    const uint8_t part0 = d->pm->part;
    d->pm->part = part;
    pm_place(d->pm, PMK_R_LOUVRE_DOOR);
    d->pm->part = part0;
    hc_pop(d);
}

/* the kit's timber balustrade along x from x0 (along z where alongZ), len long, on y */
static void td_bal(DC *d, double x0, double z0, double len, double y, int alongZ) {
    if (len < 0.3) return;
    const double a[3] = { x0, y, z0 }, dd[3] = { alongZ ? 0.0 : 1.0, 0.0, alongZ ? 1.0 : 0.0 };
    hc_push_along(d, a, dd);
    hk_balustrade(d->pm, (float)len);
    hc_pop(d);
}

/* HM10b2b: the buttressed stacks' (designs 4 and 6, the sheet's panels 4 and 6): each deck's front balustraded from buttress face
 * to face between its piers or posts (the ground's of 4 open at its stair; 6's ground deck railed across, its front door in
 * the tower) and 6's free side back from its corner post; a downlight under the slab over each deck between them. Design 4:
 * the stack's roof railed between the buttresses' tops, the main's deck railed round from the inner buttress to the far corner
 * and back to the stack's side; ring breeze blocks in the inner buttress's upper cutouts and a black iron rail across its
 * ground one (the gap), all in its middle plane; the solar canopy over the deck's front from the stack's middle to the inner
 * buttress.
 * Design 6: the main's deck railed round to the tower; the star blocks in the tower's strip, a downlight under its door's
 * canopy, the aircon on its cap. */
static void td_buttressed(DC *d, int u, const HVol *m, const HVol *p) {
    const HGraph *g = d->g;
    const HUnit *un = &g->unit[u];
    const int dsg = home_unit_design(g, u);
    HTdButt bt[2];
    const int nb = home_td_butts(g, u, bt);
    if (!nb) return;
    const double dy = unit_dy(d, u), P = g->plinth, sh = g->storeyH, z = p->z0 + STACK_COL_IN;
    /* (6's posts the kit's boxed columns, the triple-decker's always: their plinths' half side, as dress_posts cuts its rails) */
    const double half = dsg == 4 ? STACK_PIER : 0.19, slab = dsg == 4 ? STACK_SLAB_C : STACK_SLAB;
    const int towards = 0.5f * (bt[0].x0 + bt[0].x1) > 0.5f * (p->x0 + p->x1) ? 1 : -1;   /* (the inner buttress's side) */
    double sa = 1e9, sb = -1e9;   /* the ground deck's stair's opening (design 4's: its front door behind it) */
    if (dsg == 4 && un->door >= 0) {
        const HDoor *dr = &g->door[un->door];
        const double sw = fmin(1.6, dr->width + 0.5);
        sa = dr->x - 0.5 * sw - 0.05; sb = dr->x + 0.5 * sw + 0.05;
    }
    for (int k = 0; k < p->storeys && k < 4; ++k) {
        float a, b, px[3];
        if (!home_td_deck(g, u, k, &a, &b)) continue;
        const int n = home_stack_cols_at(g, p, k, px);
        /* (a free corner's run starts at its post) */
        double lo = a, hi = b;
        if (dsg == 6 && n == 2) { if (towards > 0) lo = px[0]; else hi = px[1]; }
        /* the cuts along it: its columns, the stair */
        double cut[8][2];
        int nc = 0;
        for (int c = 0; c < n; ++c) { cut[nc][0] = px[c] - half; cut[nc][1] = px[c] + half; nc++; }
        if (k == 0 && sb > sa) { cut[nc][0] = sa; cut[nc][1] = sb; nc++; }
        for (int i = 1; i < nc; ++i)
            for (int j = i; j > 0 && cut[j][0] < cut[j - 1][0]; --j) { double t0 = cut[j][0], t1 = cut[j][1]; cut[j][0] = cut[j - 1][0]; cut[j][1] = cut[j - 1][1]; cut[j - 1][0] = t0; cut[j - 1][1] = t1; }
        const double y = P + k * sh + dy;
        double x = lo;
        for (int i = 0; i <= nc; ++i) {
            const double e = i < nc ? cut[i][0] : hi;
            if (e - x > 0.3) td_bal(d, x, z, e - x, y, 0);
            if (i < nc) x = fmax(x, cut[i][1]);
        }
        /* 6's free side, from the corner post back to the main's wall (none at a party line) */
        if (dsg == 6 && n == 2) {
            const double cx = towards > 0 ? px[0] : px[1];
            td_bal(d, cx, z + half, p->z1 - 0.06 - (z + half), y, 1);
        }
        /* a downlight under the slab over this deck between each pair of its stops */
        const double soffit = (k + 1 < p->storeys ? P + (k + 1) * sh - slab : p->top - STACK_SLAB_C) + dy;
        double s0 = a;
        for (int c = 0; c <= n; ++c) {
            const double s1 = c < n ? px[c] : b;
            if (s1 - s0 > 0.8) td_downlight(d, 0.5 * (s0 + s1), soffit, 0.5 * (p->z0 + p->z1));
            s0 = s1;
        }
    }
    const double xs = towards > 0 ? m->x0 : m->x1;   /* (the stack's side wall) */
    const double sg = towards;
    if (dsg == 4 && nb == 2) {
        const HVol *bay = NULL;
        for (int i = 0; i < g->nvol; ++i) if (g->vol[i].unit == u && g->vol[i].role == HV_BAY) bay = &g->vol[i];
        if (!bay) return;
        const double in = towards > 0 ? bay->x0 : bay->x1;
        /* the stack's roof railed between the buttresses' tops */
        {
            const double xa = towards > 0 ? bt[1].x1 : bt[0].x1, xb = towards > 0 ? bt[0].x0 : bt[1].x0;
            td_rail(d, xa + 0.02, p->z0 + 0.08, xb - xa - 0.04, p->top + dy, 0);
        }
        /* the main's deck railed round its upstand from the inner buttress to the far corner, back and up the stack's side */
        {
            const double r = 0.1, xf = towards > 0 ? m->x1 - r : m->x0 + r, xn = xs + sg * r, zf = m->z0 + r, zb = m->z1 - r;
            const double q[5][2] = { { in + sg * 0.02, zf }, { xf, zf }, { xf, zb }, { xn, zb }, { xn, m->z0 + 0.1 } };
            td_rail_path(d, q, 5, m->top + dy);
        }
        /* the inner buttress's cutouts (home_td_cuts), in its middle plane: breeze blocks filling each upper one, from the cut's
         * front at its sill (its head's front raked back over them: the blocks run on into the concrete) to its back; a black
         * steel rail across the ground's (the gap), behind the raked edge at its own height */
        {
            HTdCut cut[4];
            const int nc = home_td_cuts(g, u, cut);
            const double xm = 0.5 * (bt[0].x0 + bt[0].x1);
            for (int k = 0; k < nc; ++k) {
                const HTdCut *c = &cut[k];
                if (c->breeze) {
                    const double za = fmax(c->zf0, home_butt_front(&bt[0], c->y1) + 0.05), zb = c->zb;
                    const double q[3] = { xm, c->y0 + dy, d->sx > 0.0 ? zb : za };
                    hc_push_wall(d, q, 1.0, 0.0);
                    hr_breeze(d->pm, 1, (float)(zb - za), (float)(c->y1 - c->y0));
                    hc_pop(d);
                } else {
                    const double t = fmin(HK_RAIL_H / (c->y1 - c->y0), 1.0), za = c->zf0 + (c->zf1 - c->zf0) * t + 0.03;
                    const double a[3] = { xm, c->y0 + dy, za }, dd[3] = { 0.0, 0.0, 1.0 };
                    hc_push_along(d, a, dd);
                    hk_rail(d->pm, 0, (float)(c->zb - 0.03 - za), 1);
                    hc_pop(d);
                }
            }
        }
        /* the solar canopy: over the stack's roof and the deck's front, from the stack's middle over the inner buttress's top and
         * on over the bay's top (the panel's, about half the front), its posts on the stack's roof, the buttress's top and the
         * deck behind; none in front of the bay (its corner there carried out from the buttress's) */
        {
            const double reach = TD4_CANOPY_BAY;
            const double xa = towards > 0 ? 0.5 * (p->x0 + p->x1) : in - reach, xb = towards > 0 ? in + reach : 0.5 * (p->x0 + p->x1);
            const double z0 = p->z0 + 0.25, dep = fmin(m->z0 + 1.5 - z0, 4.0), w = xb - xa, h = 2.4, rise = 0.2;
            if (w > 1.2 && dep > 1.5) {
                const double q[3] = { xa + 0.5 * w, p->top + dy, z0 + 0.5 * dep };
                /* (each post's foot: its x the frame's, d->sx times the row's) */
                const int nx = w > 3.6 ? 1 + (int)ceil(w / 3.6) : 2;
                const double bx = 0.5 * (bt[0].x0 + bt[0].x1);   /* (the inner buttress's top's middle) */
                float feet[16];
                int onButt = 0;
                for (int i = 0; i < nx && i < 8; ++i) {
                    const double lx = -0.5 * w + 0.5 * HR_POST + (w - HR_POST) * i / (nx - 1), x = q[0] + d->sx * lx;
                    const int butt = x > bt[0].x0 - 0.02 && x < bt[0].x1 + 0.02, past = (x - bx) * towards > 0.0 && !butt;
                    feet[2 * i] = butt ? (float)(m->top - p->top) : past ? (float)h : 0.0f;   /* (a foot at its top: no post) */
                    feet[2 * i + 1] = (float)(m->eaves - p->top);
                    onButt |= butt;
                }
                hc_push_wall(d, q, 0.0, 1.0);
                hr_solar_canopy(d->pm, (float)w, (float)dep, (float)h, (float)rise, 1, nx <= 8 ? feet : NULL);
                if (!onButt) {   /* (a post of its own on the buttress's top, under the front beam) */
                    const float foot = (float)(m->top - p->top), top = (float)h - HR_BEAM_H;
                    pm_push(d->pm);
                    pm_translate(d->pm, (float)(d->sx * (bx - q[0])), foot, (float)(-0.5 * dep + 0.5 * HR_POST));
                    pm_scale(d->pm, 1.0f, top - foot, 1.0f);
                    pm_place(d->pm, PMK_R_FRAME_POST);
                    pm_pop(d->pm);
                }
                /* (the panel's about eight points of light under its glass: at a third and two thirds up it, between the
                 * kit's rafters (three across where it has only its end pair), the kit's on its front beam and middle rafters
                 * besides) */
                {
                    double cx[8];
                    int ncx = 0;
                    if (nx == 2) for (int c = 0; c < 3; ++c) cx[ncx++] = w * ((c + 0.5) / 3.0 - 0.5);
                    else for (int i = 0; i + 1 < nx && ncx < 8; ++i) cx[ncx++] = -0.5 * w + 0.5 * HR_POST + (w - HR_POST) * (i + 0.5) / (nx - 1);
                    for (int r = 1; r <= 2; ++r)
                        for (int c = 0; c < ncx; ++c) {
                            const float s = (float)r / 3.0f;
                            pm_push(d->pm);
                            pm_translate(d->pm, (float)cx[c], (float)(h + rise * s), (float)(dep * (s - 0.5)));   /* (under the panels) */
                            pm_place(d->pm, PMK_R_DOWNLIGHT);
                            pm_pop(d->pm);
                        }
                }
                hc_pop(d);
                const double lo[3] = { xa, p->top + dy, z0 }, hi[3] = { xb, p->top + h + rise + 0.3 + dy, z0 + dep };
                hc_occupy(d, lo, hi);
            }
        }
        /* (the stack and the buttresses out to their feet) */
        const double lo[3] = { fmin(bt[0].x0, bt[1].x0) - 0.1, P + dy, fmin(bt[0].zf, bt[1].zf) - 0.1 }, hi[3] = { fmax(bt[0].x1, bt[1].x1) + 0.1, m->top + 1.1 + dy, p->z1 };
        hc_occupy(d, lo, hi);
        return;
    }
    if (dsg != 6) return;
    const int ti = home_td_tower(g, u);
    if (ti < 0) return;
    const HVol *v = &g->vol[ti];
    /* the main's deck railed round from the tower's side at the front to its back */
    {
        const double r = 0.1, xn = xs + sg * r, xf = towards > 0 ? m->x1 - r : m->x0 + r, zf = m->z0 + r, zb = m->z1 - r;
        const double xt = towards > 0 ? v->x0 - 0.02 : v->x1 + 0.02;
        const double q[5][2] = { { xt, zf }, { xn, zf }, { xn, zb }, { xf, zb }, { xf, v->z1 + 0.1 } };
        td_rail_path(d, q, 5, m->top + dy);
    }
    /* the strip's star blocks in its mouth */
    {
        const int east = towards > 0;
        const double sw = TD6_STRIP * (m->x1 - m->x0), far = east ? v->x1 - 0.35 : v->x0 + 0.35;
        const double x0 = east ? far - sw : far, x1 = east ? far : far + sw, y0 = P + sh + 0.1, y1 = v->top - 0.25 - 0.3;
        if (y1 - y0 > 1.5) {
            const double q[3] = { d->sx > 0.0 ? x1 : x0, y0 + dy, v->z0 + 0.06 };
            hc_push_wall(d, q, FRONT_M[0], FRONT_M[1]);
            hr_breeze(d->pm, 2, (float)(x1 - x0), (float)(y1 - y0));
            hc_pop(d);
        }
    }
    /* a downlight under its door's canopy */
    if (un->door >= 0 && g->door[un->door].vol == ti) td_downlight(d, g->door[un->door].x, P + 2.6 + dy, v->z0 - 0.4);
    /* the aircon on its cap, on a pad, facing the street */
    {
        const double q[3] = { 0.5 * (v->x0 + v->x1), v->top + dy, v->z0 + 0.35 * (v->z1 - v->z0) };
        hc_push_wall(d, q, FRONT_M[0], FRONT_M[1]);
        pm_place(d->pm, PMK_R_AC_PAD);
        pm_translate(d->pm, 0.0f, HR_AC_PAD_H, 0.15f);
        pm_place(d->pm, PMK_R_AIRCON);
        hc_pop(d);
        const double lo[3] = { v->x0, v->top + dy, v->z0 }, hi[3] = { v->x1, v->top + 1.5 + dy, v->z1 };
        hc_occupy(d, lo, hi);
    }
    const double lo[3] = { bt[0].x0 - 0.1, P + dy, fmin(p->z0 - STACK_CANT, bt[0].zf - 0.1) }, hi[3] = { bt[0].x1 + 0.1, p->top + dy, p->z1 };
    hc_occupy(d, lo, hi);
}

static void td_design(DC *d, int u, int mi, const HVol *p) {
    const HGraph *g = d->g;
    const int dsg = home_unit_design(g, u);
    if (dsg < 2 || dsg == 5) return;
    const HVol *m = &g->vol[mi];
    const HUnit *un = &g->unit[u];
    const double dy = unit_dy(d, u), P = g->plinth, sh = g->storeyH;
    /* HM10b2b: the buttressed (4, 6) */
    if (home_porch_stack(p) && p->unit == u && dsg >= 4) td_buttressed(d, u, m, p);
    /* the stack */
    if (home_porch_stack(p) && p->unit == u && dsg <= 3) {
        float px[3], xa = 0.0f, xb = 0.0f;
        const int n = home_stack_cols(g, p, px), breeze = dsg == 2 && home_stack_breeze(g, u, &xa, &xb);
        const double half = dsg == 2 ? STACK_PIER : STACK_POST_S, z = p->z0 + STACK_COL_IN, slab = dsg == 2 ? STACK_SLAB_C : STACK_SLAB_S;
        double sa = 1e9, sb = -1e9;   /* the ground deck's stair's opening */
        if (un->door >= 0) {
            const HDoor *dr = &g->door[un->door];
            const double sw = fmin(1.6, dr->width + 0.5);
            sa = dr->x - 0.5 * sw - 0.05; sb = dr->x + 0.5 * sw + 0.05;
        }
        for (int k = 0; k < p->storeys; ++k) {
            const double y = P + k * sh + dy;
            for (int c = 0; c + 1 < n; ++c) {
                double a = px[c] + half, b = px[c + 1] - half;
                if (breeze && a < xb - 0.05 && b > xa + 0.05) {
                    if (k > 0) {
                        /* the blocks in the frame's mouth, between its jambs, under its coping */
                        const double q[3] = { d->sx > 0.0 ? xb - TD_BREEZE_JAMB : xa + TD_BREEZE_JAMB, y, z };
                        hc_push_wall(d, q, FRONT_M[0], FRONT_M[1]);
                        hr_breeze(d->pm, 1, (float)(xb - xa - 2.0 * TD_BREEZE_JAMB), TD_BREEZE_H);
                        hc_pop(d);
                        /* the rest of the span (a two-column deck's other half) railed */
                        if (xa - a > 0.3) td_rail(d, a, z, xa - a, y, 0);
                        if (b - xb > 0.3) td_rail(d, xb, z, b - xb, y, 0);
                        continue;
                    }
                }
                if (k == 0 && b > sa && a < sb) {
                    if (sa - a > 0.3) td_rail(d, a, z, sa - a, y, 0);
                    if (b - sb > 0.3) td_rail(d, sb, z, b - sb, y, 0);
                } else td_rail(d, a, z, b - a, y, 0);
            }
            /* the free sides, from the end columns back to the main's wall (none at a party line) */
            for (int s = 0; s < 2; ++s) {
                const int party = s ? u + 1 < g->nunit && fabs(p->x1 - un->x1) < 0.02 : u > 0 && fabs(p->x0 - un->x0) < 0.02;
                if (party) continue;
                td_rail(d, px[s ? n - 1 : 0], z + half, p->z1 - 0.06 - (z + half), y, 1);
            }
            /* a downlight under the slab over this deck between each pair of columns */
            const double soffit = (k + 1 < p->storeys ? P + (k + 1) * sh : p->top) - slab + dy;
            for (int c = 0; c + 1 < n; ++c) td_downlight(d, 0.5 * (px[c] + px[c + 1]), soffit, 0.5 * (p->z0 + p->z1));
        }
        /* design 2: its roof a deck, railed along its front and free sides */
        if (dsg == 2) {
            const double y = p->top + dy, zf = p->z0 + 0.08;
            const double q[4][2] = { { p->x0 + 0.08, p->z1 - 0.1 }, { p->x0 + 0.08, zf }, { p->x1 - 0.08, zf }, { p->x1 - 0.08, p->z1 - 0.1 } };
            td_rail_path(d, q, 4, y);
        }
        const double lo[3] = { p->x0 - 0.1, P + dy, p->z0 - (dsg == 3 ? STACK_CANT : 0.0) }, hi[3] = { p->x1 + 0.1, p->top + 1.1 + dy, p->z1 };
        hc_occupy(d, lo, hi);
    }
    /* the stoop's steel rails (both designs): a rail down each side of the stair from the deck to its foot */
    if (home_porch_stack(p) && un->door >= 0 && P > 0.4) {
        const HDoor *dr = &g->door[un->door];
        const double sw = fmin(1.6, dr->width + 0.5), zf = p->z0;
        double h;
        const int nr = home_step_risers(g, u, P, &h);
        double tread = 0.28;
        if (nr > 1 && zf - 0.1 < tread * (nr - 1)) tread = fmax(STEP_TREAD_MIN, (zf - 0.1) / (nr - 1));
        const double run = tread * (nr - 1) + 0.12, rise = nr * h, t = run > 0.1 ? (rise - h) / run : 0.0;
        for (int s = 0; s < 2 && run > 0.5; ++s) {
            const double x = dr->x + (s ? 1.0 : -1.0) * (0.5 * sw - 0.06);
            const double q[3] = { x, P + dy, zf + 0.06 };
            hc_push_wall(d, q, FRONT_M[0], FRONT_M[1]);
            const float o[3] = { 0.0f, 0.0f, 0.0f }, ex[3] = { 0.0f, (float)-t, 1.0f }, ey[3] = { 0.0f, 1.0f, 0.0f }, ez[3] = { -1.0f, 0.0f, 0.0f };
            pm_push(d->pm); pm_frame(d->pm, o, ex, ey, ez); hr_rail(d->pm, (float)(run + 0.06)); pm_pop(d->pm);
            hc_pop(d);
        }
    }
    if (dsg != 3) return;
    /* design 3: the drum */
    int di = -1;
    for (int i = 0; i < g->nvol; ++i)
        if (g->vol[i].role == HV_WING && g->vol[i].kind == HWING_DRUM && g->vol[i].unit == u) di = i;
    HTdDrum D;
    if (di < 0 || !home_td_drum(g, di, &D)) return;
    const int west = D.cx < 0.5f * (m->x0 + m->x1);
    const double sg = west ? 1.0 : -1.0;   /* towards the stack's side */
    const uint8_t paint = hash_float(hash_combine(un->seed, 0x10F2u)) < 0.67f ? HYARD_BROWN : HYARD_BLACK;
    /* the louvres on the drum's two lower spandrels, on its two facets nearest the street on the stack's side */
    const double fw = 2.0 * D.r * tan(3.14159265358979 / TD_DRUM_N);
    for (int k = 0; k + 1 < D.storeys && k < 2; ++k) {
        const double y0 = D.head[k] + TD_DRUM_NOSE + 0.1, y1 = D.sill[k + 1] - TD_DRUM_NOSE - 0.1;
        if (y1 - y0 < 0.3) continue;
        for (int f = 1; f <= 2; ++f) {
            const double a = -0.5 * 3.14159265358979 + 2.0 * 3.14159265358979 * (west ? f : TD_DRUM_N - f) / TD_DRUM_N;
            const double nx = cos(a), nz = sin(a);
            const double c[3] = { D.cx + nx * D.r, y0 + dy, D.cz + nz * D.r };
            td_louvre(d, c, nx, nz, fw - 0.1, y1 - y0, paint);
        }
    }
    /* the aerials on its cap */
    for (int s = 0; s < 2; ++s) {
        const double q[3] = { D.cx + (s ? 0.45 : -0.35) * D.r, D.cap1 + dy, D.cz + (s ? 0.1 : -0.25) * D.r };
        hc_push_wall(d, q, FRONT_M[0], FRONT_M[1]);
        pm_rotate_y(d->pm, (float)(hash_float(hash_combine(un->seed, 0xAE1u + (uint32_t)s)) * 6.2831853));
        pm_place(d->pm, s ? PMK_R_AERIAL_YAGI : PMK_R_AERIAL_CROSS);
        hc_pop(d);
    }
    {
        const double lo[3] = { D.cx - D.r - 0.2, D.cap1 + dy, D.cz - D.r - 0.2 }, hi[3] = { D.cx + D.r + 0.2, D.cap1 + 3.0 + dy, D.cz + D.r + 0.2 };
        hc_occupy(d, lo, hi);
    }
    d->D->st.tdDrums++;
    /* the crown pipe (the panel's item 9; the rest of its run, the retrofit's bundle, comes down the side behind the louvres):
     * one big pipe up out of the main's deck behind the drum, round the drum's crown outside its cap (straight lengths, each
     * long enough past its joints to close them, the elbows at its two turns), out over the upstand, and down the side wall's
     * angle with the drum into the ground, clear of the side's windows; the drum's side rail starts behind it */
    double zCross = -1e9;
    {
        const double PI_ = 3.14159265358979, rp = TD_CROWN_R, sd = west ? -1.0 : 1.0, xw = west ? m->x0 : m->x1;
        const double Ra = (D.r + 0.08) / cos(PI_ / TD_DRUM_N) + rp + 0.04, B = HR_BEND_SR * rp / HR_PIPE_FE + 0.03;
        const double cosE = (fabs(xw - D.cx) + rp + 0.03) / Ra, aS = 100.0 * PI_ / 180.0;
        const double yA = 0.5 * (D.cap0 + D.cap1) + dy, yDeck = m->eaves + dy, yFoot = dy - un->fall - 0.15;
        if (cosE < 0.97 && m->storeys >= 3) {
            const double aE = acos(cosE);
            const double wm[2] = { sd, 0.0 }, at = sd * xw;
            const double zDrop = D.cz + Ra * sin(aE);
            const double xD = D.cx + sd * Ra * cosE;
            const double lo[3] = { xD - rp - 0.05, yFoot, zDrop - rp - 0.05 }, hi[3] = { xD + rp + 0.05, yA - B, zDrop + rp + 0.05 };   /* (to its elbow) */
            if (!hc_window_near(d, wm, at, sd * zDrop, 0.0, m->eaves, rp + 0.12) && hc_free(d, lo, hi) && aS - aE > 2.0 * B / Ra + 0.1) {
                /* a point round it at angle a (0 the side's, pi/2 straight back), its way on (a falling) */
                #define CR_PT(a, y, o) do { (o)[0] = (float)(d->sx * (D.cx + sd * Ra * cos(a))); (o)[1] = (float)(y); (o)[2] = (float)(D.cz + Ra * sin(a)); } while (0)
                #define CR_ON(a, o) do { (o)[0] = (float)(d->sx * sd * sin(a)); (o)[1] = 0.0f; (o)[2] = (float)-cos(a); } while (0)
                float t[3], up[3] = { 0.0f, 1.0f, 0.0f };
                /* up out of the deck and onto the round */
                float R1[3][3];
                CR_PT(aS, yDeck, R1[0]);
                CR_PT(aS, yA, R1[1]);
                CR_ON(aS, t);
                for (int k = 0; k < 3; ++k) R1[2][k] = R1[1][k] + t[k] * (float)B;
                hr_pipe_big(d->pm, (float)rp, (const float (*)[3])R1, 3);
                hr_pipe_piece(d->pm, PMK_R_FLANGE, (float)rp, R1[0], up);
                /* down the side to the ground */
                float R2[3][3];
                CR_PT(aE, yA, R2[1]);
                CR_ON(aE, t);
                for (int k = 0; k < 3; ++k) R2[0][k] = R2[1][k] - t[k] * (float)B;
                CR_PT(aE, yFoot, R2[2]);
                hr_pipe_big(d->pm, (float)rp, (const float (*)[3])R2, 3);
                for (double y = yFoot + 0.4; y < yA - B - 0.3; y += sh) {
                    const float o[3] = { R2[2][0], (float)y, R2[2][2] };
                    hr_pipe_piece(d->pm, PMK_R_FLANGE, (float)rp, o, up);
                }
                /* round the crown between: from the rise's elbow's end to the drop's, in lengths of 8 degrees or less */
                const double a0 = aS - B / Ra, a1 = aE + B / Ra;
                const int n = (int)ceil((a0 - a1) / (8.0 * PI_ / 180.0));
                const double ext = rp * tan(0.5 * (a0 - a1) / n) + 0.006;
                float prev[3];
                for (int k = 0; k < 3; ++k) prev[k] = R1[2][k];
                for (int i = 1; i <= n; ++i) {
                    float nx[3];
                    if (i == n) { for (int k = 0; k < 3; ++k) nx[k] = R2[0][k]; }
                    else CR_PT(a0 - (a0 - a1) * i / n, yA, nx);
                    float dd[3] = { nx[0] - prev[0], 0.0f, nx[2] - prev[2] };
                    const float l = sqrtf(dd[0] * dd[0] + dd[2] * dd[2]);
                    if (l > 1e-4f) {
                        dd[0] /= l; dd[2] /= l;
                        const float S[2][3] = { { prev[0] - dd[0] * (float)ext, (float)yA, prev[2] - dd[2] * (float)ext },
                                                { nx[0] + dd[0] * (float)ext, (float)yA, nx[2] + dd[2] * (float)ext } };
                        hr_pipe_big(d->pm, (float)rp, S, 2);
                    }
                    for (int k = 0; k < 3; ++k) prev[k] = nx[k];
                }
                #undef CR_PT
                #undef CR_ON
                /* its drop's box taken (the bundle and the louvres keep clear of it); where it crosses the side rail's line */
                hc_occupy(d, lo, hi);
                const double cx2 = (fabs(xw - D.cx) - 0.1) / Ra;
                zCross = D.cz + Ra * sqrt(fmax(0.0, 1.0 - cx2 * cx2));
                d->D->st.tdCrown++;
            }
        }
    }
    /* the main's roof railed round its upstand, the corner on the stack's side rounded (the panel's curved rail): along the
     * front from the drum to the corner, round it, down the side and along the back, up the drum's side to the drum */
    const double yr = m->top + dy, in = 0.1, R = 0.9;
    const double xs = west ? m->x1 - in : m->x0 + in, xd = west ? m->x0 + in : m->x1 - in, zf = m->z0 + in, zb = m->z1 - in;
    const double xdrum = D.cx + sg * (D.r + 0.1);
    const double zdrum = fmax(D.cz + sqrt(fmax(0.0, D.r * D.r - (D.cx - xd) * (D.cx - xd))) + 0.1,   /* (where the drum's round meets the rail's line) */
                              zCross + TD_CROWN_R + 0.12);                                          /* (behind the crown pipe) */
    {
        /* (one path, a post at each turn: the round in four lengths) */
        enum { NS = 4 };
        double q[NS + 6][2];
        int nq = 0;
        q[nq][0] = xdrum; q[nq++][1] = zf;
        for (int k = 0; k <= NS; ++k) {
            const double a = 0.5 * 3.14159265358979 * k / NS;
            q[nq][0] = xs - sg * R + sg * R * sin(a); q[nq++][1] = zf + R - R * cos(a);
        }
        q[nq][0] = xs; q[nq++][1] = zb;
        q[nq][0] = xd; q[nq++][1] = zb;
        if (zb - zdrum > 0.3) { q[nq][0] = xd; q[nq++][1] = zdrum; }
        td_rail_path(d, (const double (*)[2])q, nq, yr);
    }
    /* the louvred panel on the side wall behind the drum, two storeys, clear of that wall's windows */
    const double mxs = west ? -1.0 : 1.0, at = west ? -m->x0 : m->x1, lw = 1.3, ly0 = P + sh + 0.25, ly1 = P + 3.0 * sh - 0.35;
    if (m->storeys >= 3)
        for (int tries = 0; tries < 4; ++tries) {
            /* (behind the run, which comes down beside the drum: where the drum meets the wall, then a metre for the bundle) */
            const double zm = D.cz + sqrt(fmax(0.0, D.r * D.r - (D.r - TD_DRUM_OUT) * (D.r - TD_DRUM_OUT)));
            const double zc = zm + 1.0 + 0.5 * lw + 1.1 * tries;
            if (zc + 0.5 * lw > m->z1 - 0.5) break;
            const double s = west ? -zc : zc;   /* (along e = (-m.z, m.x)) */
            const double wm[2] = { mxs, 0.0 };
            if (hc_window_near(d, wm, at, s, ly0, ly1, 0.5 * lw + 0.1)) continue;
            const double c[3] = { west ? m->x0 : m->x1, ly0 + dy, zc };
            td_louvre(d, c, mxs, 0.0, lw, ly1 - ly0, paint);
            const double lo[3] = { c[0] - 0.2, ly0 + dy, zc - 0.5 * lw }, hi[3] = { c[0] + 0.2, ly1 + dy, zc + 0.5 * lw };
            hc_occupy(d, lo, hi);
            break;
        }
}

static void tripledecker(DC *d, int u, int mi, const HVol *p) {
    const HGraph *g = d->g;
    const HVol *m = &g->vol[mi];
    const HUnit *un = &g->unit[u];
    const double dy = unit_dy(d, u), P = g->plinth;
    if (m->unit != HG_ROW_WIDE && m->unit != u) return;
    hc_begin(d, u);
    const double sa = fmax(m->x0, un->x0), sb = fmin(m->x1, un->x1);
    const int freeA = m->x0 >= un->x0 - 0.01, freeB = m->x1 <= un->x1 + 0.01;   /* (not at a party wall) */
    if (home_td_pediment(g, m)) {
        /* panel 1: the street gable closed as a pediment: the level dentil cornice across its foot (returned under the sides'
         * eaves, cut where the stack's roof stands), the raking cornices up its rakes under the covering, from its top at the
         * corners to a plumb joint at the apex */
        const double yl = home_cornice_top(m) - PED_CORNICE_H + dy;
        dentil_run(d, FRONT_M, -m->z0, sa, sb, yl, freeA, freeB);
        if (freeA && freeB) {
            const double half = 0.5 * (m->x1 - m->x0), tp = tan(m->pitch * 0.017453292519943295);
            const double q[3] = { 0.5 * (m->x0 + m->x1), yl, m->z0 };
            hc_push_wall(d, q, FRONT_M[0], FRONT_M[1]);
            const float ey[3] = { 0.0f, 1.0f, 0.0f }, ez[3] = { 0.0f, 0.0f, 1.0f };
            for (int s = 0; s < 2; ++s) {
                const float o[3] = { s ? 0.0f : (float)-half, (float)(PED_CORNICE_H + (s ? half * tp : 0.0)), 0.0f };
                const float ex[3] = { 1.0f, (float)(s ? -tp : tp), 0.0f };
                pm_push(d->pm); pm_frame(d->pm, o, ex, ey, ez); hk_run(d->pm, PMK_H_CORNICE_HEAD, (float)half, 0.0f); pm_pop(d->pm);
            }
            hc_pop(d);
        }
        /* the stack's roof: the entablature carried round its front, returned at its corners */
        if (home_porch_stack(p) && !home_stack_concrete(g, u)) dentil_run(d, FRONT_M, -(p->z0 - 0.05), p->x0 - 0.05, p->x1 + 0.05, p->top - PED_CORNICE_H + dy, 1, 1);   /* (HM5n3b2: a concrete one's slab bare) */
    } else if (m->roof == HR_FLAT && m->parapet == 2 && g->level < 2 && (!home_unit_design(g, u) || home_unit_design(g, u) == 5)) {
        /* panel 5: the bracketed cornice at the wall head along the front (on past the free corners, the sides' butted to it)
         * and down the free sides, its top the parapet's: over the stack's roof and the bay's top, unbroken (HM10b2a: a
         * design's roof has none; HM10b2b: but design 5's, the cornice slab, at the panel's size: TD5_CORN_S of the kit's) */
        const int td5 = home_unit_design(g, u) == 5;
        const double S = td5 ? TD5_CORN_S : 1.0, H = BCORNICE_H * S, D = BCORNICE_D * S;
        const double y = m->eaves - (td5 ? TD5_CORN_DROP : BCORNICE_DROP) + dy;
        cornice_run(d, PMK_H_CORNICE_BRACKET, H, D, S, FRONT_M, -m->z0, sa - (freeA ? D : 0.0), sb + (freeB ? D : 0.0), y);
        if (freeA) { const double mw[2] = { -1.0, 0.0 }; cornice_run(d, PMK_H_CORNICE_BRACKET, H, D, S, mw, -m->x0, -m->z1, -m->z0, y); }
        if (freeB) { const double me[2] = { 1.0, 0.0 }; cornice_run(d, PMK_H_CORNICE_BRACKET, H, D, S, me, m->x1, m->z0, m->z1, y); }
    }
    td_design(d, u, mi, p);   /* HM10b2a */
    /* the stair up to the stack's ground deck: a newel at its foot and its head each side, a handrail between over square
     * balusters (the vignette's, panel 1; HM10b2a: a design's steel, td_design) */
    if (home_porch_stack(p) && un->door >= 0 && P > 0.4 && !home_unit_design(g, u)) {
        const HDoor *dr = &g->door[un->door];
        const double sw = fmin(1.6, dr->width + 0.5), zf = p->z0;
        double h;
        const int nr = home_step_risers(g, u, P, &h);   /* (as add_steps': down to the ground at the foot, HUnit.fall) */
        double tread = 0.28;
        if (nr > 1 && zf - 0.1 < tread * (nr - 1)) tread = fmax(STEP_TREAD_MIN, (zf - 0.1) / (nr - 1));   /* (as add_steps') */
        const double zfoot = zf - tread * (nr - 1);
        const double zn0 = zfoot - 0.12 > 0.08 ? zfoot - 0.12 : zfoot + 0.12, yn0 = zn0 < zfoot ? -un->fall : P - (nr - 1) * h;
        const double zn1 = zf + 0.12;
        for (int s = 0; s < 2; ++s) {
            const double x = dr->x + (s ? 1.0 : -1.0) * (0.5 * sw - 0.1);
            for (int k = 0; k < 2; ++k) {
                const double q[3] = { x, (k ? P : yn0) + dy, k ? zn1 : zn0 };
                hc_push_wall(d, q, FRONT_M[0], FRONT_M[1]);
                pm_place(d->pm, PMK_H_NEWEL);
                hc_pop(d);
            }
            /* the handrail from the foot newel's cap to the head's */
            const double a[3] = { x, yn0 + HK_NEWEL_H - 0.12 + dy, zn0 }, b[3] = { x, P + HK_NEWEL_H - 0.12 + dy, zn1 };
            const double dd[3] = { 0.0, b[1] - a[1], b[2] - a[2] }, L = sqrt(dd[1] * dd[1] + dd[2] * dd[2]);
            if (L < 0.5) continue;
            hc_push_along(d, a, dd);
            pm_translate(d->pm, 0.0f, 0.0f, -0.035f);
            pm_scale(d->pm, (float)L, 0.06f / HK_TMEMBER, 0.07f / HK_TMEMBER);
            pm_place(d->pm, PMK_H_TIMBER_MEMBER);
            hc_pop(d);
            /* the balusters under it, one a tread, from the step to the rail */
            for (int i = 1; i < nr; ++i) {
                const double z = zf - (i - 0.5) * tread, t = (z - zn0) / (zn1 - zn0);
                if (t <= 0.05 || t >= 0.95) continue;
                const double y0 = P - i * h, y1 = a[1] - dy + t * (b[1] - a[1]) - 0.04;
                if (y1 - y0 < 0.4) continue;
                const double q[3] = { x, y0 + dy, z };
                hc_push_wall(d, q, FRONT_M[0], FRONT_M[1]);
                pm_scale(d->pm, 0.45f, (float)((y1 - y0) / HK_POST_H), 0.45f);
                pm_place(d->pm, PMK_H_POST_SQUARE);
                hc_pop(d);
            }
        }
    }
    hc_done(d);
}

/* HM5n2b2: the Spanish (its sheet's panels 1, 2, 5). A module hung from (x, y) in a wall's thickness (the front's, z), facing the
 * street, scaled s */
static void put_in(DC *d, int module, double x, double y, double z, double s) {
    const double p[3] = { x, y, z };
    hc_push_wall(d, p, FRONT_M[0], FRONT_M[1]);
    pm_scale(d->pm, (float)s, (float)s, (float)s);
    pm_place(d->pm, module);
    hc_pop(d);
}
static void spanish(DC *d, int u, int mi, const HVol *p) {
    const HGraph *g = d->g;
    const HCharSet *cs = &d->C->cs[u];
    const HVol *m = &g->vol[mi];
    const double dy = unit_dy(d, u), P = g->plinth;
    hc_begin(d, u);
    /* the bell in the bell gable's niche, its yoke in the niche's jambs, in the wall's thickness */
    float xc, hw, sill, nw, spring, top;
    if (u == 0 && home_bell_gable(g, m, &xc, &hw, &sill, &nw, &spring, &top))
        put_in(d, PMK_H_BELL, xc, spring + 0.1 + dy, m->z0 + 0.5 * (PARAPET_W + 0.05), nw / 0.96);
    /* ...and in a bell tower's front arch */
    for (int i = 0; i < g->nvol; ++i) {
        const HVol *t = &g->vol[i];
        if (t->role != HV_WING || t->kind != HWING_TOWER || t->unit != u) continue;
        float bs, bw, bsp;
        home_belfry(t, &bs, &bw, &bsp);
        put_in(d, PMK_H_BELL, 0.5 * (t->x0 + t->x1), bsp + 0.1 + dy, t->z0 + 0.5 * TOWER_WALL, fmin(1.3, fmax(0.9, bw / 0.96)));
    }
    /* the arcade's piers: their moulded caps under the springing, the same turned over as their bases */
    HArcade a;
    const int arc = home_arcade(g, p, &a);
    const double zp = arc ? (p->kind == HP_VERANDA ? p->z0 : m->z0) : 0.0, zc = zp + 0.5 * ARC_WALL;
    if (arc)
        for (int j = 0; j <= a.n; ++j) {
            const double x = home_pier_mid(&a, j), sx = a.pier / HK_PIER_W, sz = ARC_WALL / HK_PIER_W;
            for (int b = 0; b < 2; ++b) {
                const double q[3] = { x, b ? P + 0.3 + dy : P + a.spring - 0.3 + dy, zc };
                hc_push_wall(d, q, FRONT_M[0], FRONT_M[1]);
                if (b) pm_rotate_z(d->pm, 3.14159265f);
                pm_scale(d->pm, (float)sx, 1.0f, (float)sz);
                pm_place(d->pm, PMK_H_PIER_CAP);
                hc_pop(d);
            }
        }
    /* iron lanterns: on the arcade's end piers under their caps, else either side of the door's reveal */
    if (cs->ilantern) {
        double xs[2];
        double y = P + 1.9 + dy, z = m->z0;
        int n = 0;
        if (arc) {
            xs[0] = home_pier_mid(&a, 0); xs[1] = home_pier_mid(&a, a.n); n = 2;
            y = P + a.spring - 0.65 + dy; z = zp;
        } else if (g->unit[u].door >= 0) {
            const HDoor *dr = &g->door[g->unit[u].door];
            const double half = fmax(0.5 * dr->width + 0.2, p && p->kind == HP_RECESSED ? 0.5 * (p->x1 - p->x0) + 0.05 : 0.0) + 0.3;
            xs[0] = dr->x - half; xs[1] = dr->x + half; n = 2;
        }
        for (int k = 0; k < n; ++k) {
            const double lo[3] = { xs[k] - 0.15, y - 0.4, z - 0.45 }, hi[3] = { xs[k] + 0.15, y + 0.3, z - 0.02 };
            if (!open_box(d, lo, hi)) continue;
            put_front(d, PMK_H_LANTERN_IRON, xs[k], y, z, 0.0, 1.0, 1.0);
            hc_occupy(d, lo, hi);
        }
    }
    /* a flat roof's front parapet: barrel tiles laid along its coping, canales through it */
    HVol own;
    const HVol *mu = home_unit_vol(g, mi, u, &own);
    if (mu->roof == HR_FLAT && mu->parapet == 2) {
        const double sa = fmax(m->x0, g->unit[u].x0), sb = fmin(m->x1, g->unit[u].x1);
        if (cs->tileEnds && sb - sa > 1.0) {
            const double L = hc_push_run_wall(d, FRONT_M, FRONT_E, -m->z0, sa, sb, mu->top + dy, 0.04);
            hk_run(d->pm, PMK_H_TILE_ENDS, (float)L, 1.0f);
            hc_pop(d);
        }
    }
    hc_done(d);
    if (cs->spouts2) waterspouts(d, u, mi, unit_w(g, u) > 8.0 ? 2 : 1);
}

/* ---------------------------------------------------------------------------
 * The driver
 * ------------------------------------------------------------------------- */

void hs_region(DC *d) {
    const HGraph *g = d->g;
    const Ctx *C = d->C;
    const int mi = home_main(g);
    if (mi < 0) return;
    const int hanok = home_hanok(g);
    /* the doors with plank leaves: China's, a hanok's */
    if (g->style == HS_CHINA || hanok)
        for (int i = 0; i < C->ndoor; ++i)
            if (!C->door[i].porch && C->door[i].arch) plank_door(d, &C->door[i]);
    if (g->style == HS_CHINA || hanok)
        for (int i = 0; i < g->ngate; ++i)
            if (g->gate[i].house && g->gate[i].unit >= 0 && g->gate[i].unit < g->nunit) gatehouse(d, &g->gate[i]);
    for (int u = 0; u < g->nunit && u < HG_MAX_UNITS; ++u) {
        const HCharSet *cs = &C->cs[u];
        const HVol *p = porch_of(g, u);
        switch (g->style) {
        case HS_KOREA:
            if (p && p->kind == HP_PILOTIS && (cs->hazard || cs->mailbox)) pilotis(d, u, &g->vol[mi], p);
            break;
        case HS_SHOPHOUSE: shophouse(d, u, mi, p); break;
        case HS_LINKHOUSE: linkhouse(d, u, mi); break;
        case HS_JAPAN: if (cs->slats) japan_slats(d, u, mi); break;
        /* HM5b2b */
        case HS_RCC: if (cs->awning) rcc_awning(d, u, mi, p); break;
        case HS_BUNGALOW: if (cs->deco) deco_roundel(d, u, mi, p); break;
        /* HM5n2a */
        case HS_MIDCENTURY:
            if (cs->beams) mc_beams(d, u, mi);
            if (cs->screen) mc_screen(d, u, mi);
            break;
        /* HM5n2b1 */
        case HS_BUILDERCOLONIAL: colonial(d, u, mi, p); break;
        case HS_SPANISH: spanish(d, u, mi, p); break;   /* HM5n2b2 */
        case HS_TRIPLEDECKER: tripledecker(d, u, mi, p); break;   /* HM5n2c */
        case HS_MENA_VILLA: case HS_COURTYARD:
            if (cs->archSurround) arch_surround(d, u, mi, p);
            if (cs->mash) mashrabiya(d, u, mi);
            if (cs->girih) girih(d, u, mi);
            if (cs->spouts) waterspouts(d, u, mi, g->style == HS_COURTYARD || unit_w(g, u) > 7.0 ? 2 : 1);
            if (cs->wind) wind_tower(d, u, mi);
            break;
        /* HM5b2c */
        case HS_SEU_VILLA:
            if (cs->stoneArch) stone_arch(d, u, mi, p);
            if (cs->pergola) pergola(d, u, mi);
            break;
        case HS_TOWNHOUSE: break;
        case HS_COLONIAL:
            if (cs->stoneArch) stone_arch(d, u, mi, p);
            if (cs->doorCrest) door_crest(d, u, mi, p);
            break;
        case HS_SELFBUILT:
            if (cs->awning) canvas_awning(d, u, mi, p);
            if (cs->strips) selfbuilt_frame(d, u, mi);
            break;
        default: break;
        }
    }
    (void)ch;
}
