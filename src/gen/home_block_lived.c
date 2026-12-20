#include "home_char_internal.h"
#include "pmodel_retrofit.h"
#include "pmodel_region.h"
#include "home_shell_internal.h"
#include "house_surf.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

/* ===========================================================================
 * Blocks of flats lived in at scale (residential roadmap HM8b3, ~/.claude/plans/residential-buildings.md "HM8b3"; the council
 * estate sheet's panels 3 and 4, the picks B12 and D7)
 *
 * What the landlord and the years add to every block, over the one blended shell (HM8a), its balconies (HM8b1) and its owners'
 * kits (HM8b2):
 *   - lamps: a bulkhead every second bay along each gallery and deck (and the ground storey under the first gallery),
 *     a bulkhead high on each of a void deck's columns, a downlight under about a third of the open balconies (their owners', on and off
 *     with them: HOUSE_KIT_OWNLAMP); the landlord's on whenever it is dark (src/city/homes.c block_lamp_seed)
 *   - the parapets' streaks (D7): stain records (HsDrip, HSD_PARAPET) the shell draws as the sills' streaks, from under the
 *     coping down every face, closer at the corners, longer the worse kept
 *   - letter-box banks (the kit's six-box mailbox modules) beside the lobby doors, or along the cores in a void deck
 * (the sills' streaks and the ground storey's graffiti are the shell's own: home_shell.c stain_len, wall_tags)
 * ========================================================================= */

static HBlockLivedStats *g_st;
void home_block_lived_stats(HBlockLivedStats *s) { g_st = s; }
#define ST(f, n) do { if (g_st) g_st->f += (n); } while (0)

static float lf(uint32_t h, uint32_t salt) { return hash_float(hash_combine(h, salt)); }
static uint32_t lh(const HGraph *g, uint32_t a, uint32_t b) { return hash_combine(hash_combine(g->seed, a), b); }
static double dyu(const DC *d, int u) { return d->C->dy ? d->C->dy[u] : 0.0; }
static int unit_at(const HGraph *g, double x) {
    int u = 0;
    while (u + 1 < g->nunit && x >= g->unit[u + 1].x0) u++;
    return u;
}

/* a frame on a wall facing (mx, mz) at p: z out, y up, x along the wall (as home_block_kit.c's push_face) */
static void push_face(DC *d, double x, double y, double z, double mx, double mz) {
    const double p[3] = { x, y, z }, ex[3] = { mz, 0.0, -mx }, ey[3] = { 0.0, 1.0, 0.0 };
    const double s = d->sx;
    const double xm[3] = { s * ex[0], ex[1], ex[2] }, ym[3] = { s * ey[0], ey[1], ey[2] };
    const double zm[3] = { xm[1] * ym[2] - xm[2] * ym[1], xm[2] * ym[0] - xm[0] * ym[2], xm[0] * ym[1] - xm[1] * ym[0] };
    const double ez[3] = { s * zm[0], zm[1], zm[2] };
    hc_push_yz(d, p, ey, ez);
}
static void place(DC *d, int id, uint8_t part) { d->pm->part = part; pm_place(d->pm, id); d->pm->part = d->part[d->unit]; }

/* ---------------------------------------------------------------- streaks --- */

static void streak(DC *d, int u, const double m[2], double at, double a0, double w, double y) {
    Ctx *C = d->C;
    GROW(C->drip, C->ndrip, C->capdrip);
    HsDrip *r = &C->drip[C->ndrip++];
    memset(r, 0, sizeof(*r));
    r->unit = (int8_t)u; r->kind = HSD_PARAPET; r->w = w;
    r->m[0] = m[0]; r->m[1] = m[1]; r->e[0] = -m[1]; r->e[1] = m[0]; r->at = at;
    r->a0 = a0; r->y = y;
    r->c0 = a0; r->c1 = a0 + w; r->top = y;
    ST(streaks, 1);
}

/* The streaks down one face of a parapet: from s0 to s1 along e (= (-m.z, m.x)), its top y (dy out); endU the unit an end's
 * face belongs to */
static void face_streaks(DC *d, int vi, int f, const double m[2], double at, double s0, double s1, double y, int up, int endU) {
    const HGraph *g = d->g;
    const uint32_t h = lh(g, 0x57EAu + (uint32_t)vi * 8u, (uint32_t)f);
    const float pc = up == HK_KEPT ? 0.3f : up == HK_TIRED ? 0.55f : 0.8f;
    /* the unit under a run from a: along the front e is +x (a = x), along the back -x (a = -x); an end's its own */
#define UNIT_ALONG(a) (fabs(m[1]) > 0.5 ? unit_at(g, m[1] < 0.0 ? (a) : -(a)) : endU)
    /* the corners first (the water runs off them), then along it */
    for (int c = 0; c < 2; ++c) {
        if (lf(h, 0x10u + (uint32_t)c) >= 0.75f) continue;
        const double w = 0.18 + 0.35 * lf(h, 0x20u + (uint32_t)c), in = 0.05 + 0.3 * lf(h, 0x30u + (uint32_t)c);
        const double a = c ? s1 - in - w : s0 + in;
        if (a < s0 + 0.02 || a + w > s1 - 0.02) continue;
        const int u = UNIT_ALONG(a + 0.5 * w);
        streak(d, u, m, at, a, w, y + dyu(d, u));
    }
    int k = 0;
    for (double a = s0 + 1.0 + 1.5 * lf(h, 0x40u); a < s1 - 1.0; a += 1.5 + 3.5 * lf(h, 0x50u + (uint32_t)k), ++k) {
        if (lf(h, 0x60u + (uint32_t)k) >= pc) continue;
        const float r = lf(h, 0x70u + (uint32_t)k);
        const double w = 0.12 + 0.45 * r * r;
        if (a + w > s1 - 0.6) break;
        const int u = UNIT_ALONG(a + 0.5 * w);
        streak(d, u, m, at, a, w, y + dyu(d, u));
    }
#undef UNIT_ALONG
}

void hs_block_streaks(DC *d) {
    const HGraph *g = d->g;
    const HBlock *b = &g->bk;
    const HVol *m = &g->vol[0];
    const int up = home_block_upkeep(g);
    for (int vi = 0; vi < g->nvol; ++vi) {
        const HVol *v = &g->vol[vi];
        if (!(vi == 0 || (v->role == HV_WING && v->kind == HWING_ROOM))) continue;
        for (int f = 0; f < 4; ++f) {
            if (vi != 0 && f == 2) continue;   /* (an arm's front is the main's back) */
            double x0 = v->x0, x1 = v->x1, z0 = v->z0, z1 = v->z1;
            if (vi == 0 && f == 3) {
                if (b->arm[0] > 0.0f) x0 = m->x0 + b->armW;
                if (b->arm[1] > 0.0f) x1 = m->x1 - b->armW;
            }
            if (vi != 0 && f < 2) z0 = m->z1;
            /* (HM9a2a: a facet's joined end has no face; its front and back as long as their runs) */
            if (vi == 0 && f < 2 && home_block_joined(b, f)) continue;
            if (vi == 0 && f >= 2 && b->facet) {
                double ra, re;
                home_block_run(g, f == 2 ? m->z0 : m->z1, &ra, &re);
                x0 = fmax(x0, ra + 0.3); x1 = fmin(x1, re - 0.3);
            }
            /* the face's normal, its line, its run along e = (-m.z, m.x) */
            double n[2], at, s0, s1;
            switch (f) {
            case 0:  n[0] = -1.0; n[1] = 0.0; at = -x0; s0 = -z1; s1 = -z0; break;
            case 1:  n[0] = 1.0;  n[1] = 0.0; at = x1;  s0 = z0;  s1 = z1;  break;
            case 2:  n[0] = 0.0; n[1] = -1.0; at = -z0; s0 = x0;  s1 = x1;  break;
            default: n[0] = 0.0; n[1] = 1.0;  at = z1;  s0 = -x1; s1 = -x0; break;
            }
            if (s1 - s0 < 1.0) continue;
            const int endU = vi ? (v->unit < g->nunit ? v->unit : 0) : (f == 0 ? 0 : g->nunit - 1);
            face_streaks(d, vi, f, n, at, s0, s1, v->top - 0.02, up, endU);
        }
    }
}

/* ------------------------------------------------------------------ lamps --- */

static void lamp_wall(DC *d, int u, double x, double y, double z) {
    hc_begin(d, u);
    const double c[3] = { x, y, z };
    hc_push_wall(d, c, 0.0, -1.0);
    pm_place(d->pm, PMK_R_BULKHEAD);
    hc_pop(d);
    hc_done(d);
}
static void lamp_ceiling(DC *d, int u, double x, double y, double z, uint8_t part) {
    hc_begin(d, u);
    const double c[3] = { x, y, z };
    hc_push_wall(d, c, 0.0, -1.0);
    place(d, PMK_R_DOWNLIGHT, part);
    hc_pop(d);
    hc_done(d);
}

void hs_block_lamps(DC *d) {
    const HGraph *g = d->g;
    const HBlock *b = &g->bk;
    const HVol *m = &g->vol[0];
    const int S = b->storeys < BLK_MAX_STOREYS ? b->storeys : BLK_MAX_STOREYS;
    double F[BLK_MAX_STOREYS + 2];
    for (int k = 0; k <= S; ++k) F[k] = home_block_floor(g, k);
    const int nb = (int)floor((m->x1 - m->x0) / b->bay + 1e-3);
    const double cw = home_block_core_w(b);
    /* galleries and decks: a bulkhead at every second bay line on the flats' wall, under the slab over it */
    const uint32_t decks = home_block_decks(b);
    if (decks) {
        double X0 = m->x0, X1 = m->x1;
        if (home_block_deck_towers(b)) { X0 += b->towerW; X1 -= b->towerW; }
        for (int k = 0; k < S; ++k) {
            int lit = (decks >> k) & 1u;
            /* the ground storey under the first gallery (flats on it: not shops' fronts or a void deck) */
            if (k == 0 && b->access == BLKA_GALLERY && b->ground == BLKG_FLATS) lit = 1;
            if (!lit) continue;
            const double over = k + 1 <= S - 1 && ((decks >> (k + 1)) & 1u) ? F[k + 1] - BLK_SLAB : F[k] + 2.75;
            const double y = fmin(F[k] + 2.4, over - 0.2);
            for (int i = 2; i < nb; i += 2) {
                const double x = m->x0 + i * b->bay;
                if (x < X0 + 0.4 || x > X1 - 0.4) continue;
                if (!home_block_in_run(g, m->z0, x - 0.3, x + 0.3, 0.1)) continue;   /* (HM9a2a) */
                int inCore = 0;
                for (int u = 0; u < g->nunit; ++u) inCore |= fabs(x - b->cx[u]) < 0.5 * cw + 0.3;
                if (inCore) continue;
                const int u = unit_at(g, x);
                if (k >= b->secS[u] || (x > m->x0 + 0.5 && b->secS[unit_at(g, x - 0.5)] <= k)) continue;   /* (HM9a1: a lower wing) */
                lamp_wall(d, u, x, y + dyu(d, u), m->z0 - 0.02);
                ST(galleryLamps, 1);
            }
        }
    }
    /* a void deck: a bulkhead high on each column's inner face, front row and back (B12: the columns and the ceiling lit,
     * the deck glowing through); the columns as home_shell_block.c add_void stands them */
    if (b->ground == BLKG_VOID && b->brut && b->form == BRF_PILOTIS) {
        /* HM9a1: on the round piers' inner sides (home_shell_block.c add_void's) */
        const double y = fmin(F[0] + 2.7, F[1] - 0.35), inset = fmin(3.0, 0.22 * (m->z1 - m->z0));
        float xs[32];
        const int np = home_block_piers(g, xs, 32, NULL);
        for (int q = 0; q < np && q < 32; ++q) {
            const int u = unit_at(g, xs[q]);
            for (int f = 0; f < 2; ++f) {
                const double z = f ? m->z1 - inset - 0.5 * b->pierW - 0.01 : m->z0 + inset + 0.5 * b->pierW + 0.01;
                hc_begin(d, u);
                const double c[3] = { xs[q], y + dyu(d, u), z };
                hc_push_wall(d, c, 0.0, f ? -1.0 : 1.0);
                pm_place(d->pm, PMK_R_BULKHEAD);
                hc_pop(d);
                hc_done(d);
                ST(voidLamps, 1);
            }
        }
    } else if (b->ground == BLKG_VOID) {
        const double y = fmin(F[0] + 2.7, F[1] - 0.35);
        for (int i = 0; i <= nb; i += 2) {
            const double x = i == nb ? m->x1 - 0.5 * BLK_COLUMN - 0.3 : fmax(m->x0 + 0.5 * BLK_COLUMN + 0.3, m->x0 + i * b->bay);
            int inCore = 0;
            for (int u = 0; u < g->nunit; ++u) inCore |= fabs(x - b->cx[u]) < 0.5 * cw + 0.4;
            if (inCore) continue;
            const int u = unit_at(g, x);
            for (int f = 0; f < 2; ++f) {
                const double z = f ? m->z1 - 0.9 - 0.5 * BLK_COLUMN - 0.01 : m->z0 + 0.9 + 0.5 * BLK_COLUMN + 0.01;
                hc_begin(d, u);
                const double c[3] = { x, y + dyu(d, u), z };
                hc_push_wall(d, c, 0.0, f ? -1.0 : 1.0);
                pm_place(d->pm, PMK_R_BULKHEAD);
                hc_pop(d);
                hc_done(d);
                ST(voidLamps, 1);
            }
        }
    }
    /* open balconies: a downlight under about a third of them, their owners' (lit with them) */
    if (b->balc != BLKB_NONE) {
        const int carved = home_block_balc_carved(b->balc);
        HBlkBalc bl[BLK_BALC_MAX];
        for (int f = 0; f < 2; ++f) {
            if (!((b->balcFace >> f) & 1u)) continue;
            const int n = home_block_balconies(g, f, bl, BLK_BALC_MAX);
            const double zw = f ? m->z1 : m->z0, out = f ? 1.0 : -1.0;
            for (int q = 0; q < n; ++q) {
                const HBlkBalc *B = &bl[q];
                const int SB = b->secS[B->unit] < S ? b->secS[B->unit] : S;   /* (HM9a1: its wing's) */
                for (int k = 1; k < SB; ++k) {
                    if (!carved && k + 1 >= SB) continue;   /* (the top storey's projecting balcony has no slab over it) */
                    const double sh = home_block_storey_h(g, k);
                    const double yc = carved ? F[k] + sh - 0.25 : F[k + 1] - BALC_DROP - BALC_SLAB;
                    const double z = carved ? zw - out * 0.5 * b->balcD : zw + out * 0.5 * b->balcD;
                    /* a flat's: two bays of a strip or a loggia, a stack's whole */
                    for (int i = B->i0; i < B->i1; i += 2) {
                        const int i1 = i + 2 < B->i1 ? i + 2 : B->i1;
                        if (home_block_balc_change(g, f, k, i, i1, B->corner) != BKC_NONE) continue;
                        const uint32_t h = lh(g, 0xBA1Au + (uint32_t)f, ((uint32_t)i * 32u + (uint32_t)k) * 7u + (uint32_t)q);
                        if (lf(h, 1u) >= 0.33f) continue;
                        const double xa = fmax(B->x0, m->x0 + i * b->bay), xb = fmin(B->x1, m->x0 + i1 * b->bay);
                        if (xb - xa < 0.6) continue;
                        const double x = 0.5 * (xa + xb);
                        const int u = unit_at(g, x);
                        lamp_ceiling(d, u, x, yc + dyu(d, u), z, (uint8_t)HOUSE_KIT_OWNLAMP);
                        ST(balcLamps, 1);
                    }
                }
            }
        }
    }
}

/* ----------------------------------------------------------- letter boxes --- */

/* the boxes a core's flats need: a flat is two bays of a face beside its core, at each storey of flats */
static int core_flats(const HGraph *g, int u) {
    const HBlock *b = &g->bk;
    const HVol *m = &g->vol[0];
    const double cw = home_block_core_w(b);
    int left = 0, right = 0;
    const int nb = (int)floor((m->x1 - m->x0) / b->bay + 1e-3);
    for (int i = 0; i < nb; ++i) {
        const double x = m->x0 + (i + 0.5) * b->bay;
        if (unit_at(g, x) != u || fabs(x - b->cx[u]) < 0.5 * cw) continue;
        if (x < b->cx[u]) left++; else right++;
    }
    const int perStorey = 2 * ((left + 1) / 2 + (right + 1) / 2);
    const int storeys = b->storeys - (b->ground != BLKG_FLATS);
    return perStorey * (storeys > 0 ? storeys : 0);
}

/* whether the wall facing (mx, mz) whose face is at `at` holds the rect (along e from a0 to a1, y0 to y1) whole: every sample
 * a little behind the face inside a solid that is not an opening, none inside an opening */
static int wall_holds(const Ctx *C, const double mm[2], double at, double a0, double a1, double y0, double y1) {
    const double e[2] = { -mm[1], mm[0] };
    for (int i = 0; i <= 6; ++i)
        for (int j = 0; j <= 3; ++j) {
            const double a = a0 + (a1 - a0) * i / 6.0, y = y0 + (y1 - y0) * j / 3.0;
            const double p[3] = { mm[0] * (at - 0.04) + e[0] * a, y, mm[1] * (at - 0.04) + e[1] * a };
            const double q[3] = { mm[0] * (at + 0.03) + e[0] * a, y, mm[1] * (at + 0.03) + e[1] * a };   /* (in front: nothing) */
            int in = 0;
            for (int s = 0; s < C->ns; ++s) {
                const Solid *T = &C->s[s];
                if (!T->live) continue;
                if (T->neg) { if (hs_in_solid(T, p, 0.0) || hs_in_solid(T, q, 0.0)) return 0; continue; }
                if (hs_in_solid(T, q, 0.0)) return 0;
                in |= hs_in_solid(T, p, 0.0);
            }
            if (!in) return 0;
        }
    return 1;
}

/* a bank of n modules (rows high, cols across) on the wall facing (mx, mz), its middle at a along e, its foot at y0 */
static void bank(DC *d, int u, const double mm[2], double at, double a, double y0, int rows, int cols, int n) {
    const double e[2] = { -mm[1], mm[0] };
    hc_begin(d, u);
    for (int r = 0; r < rows; ++r)
        for (int c = 0; c < cols; ++c) {
            if (r * cols + c >= n) break;
            const double s = a + (c - 0.5 * (cols - 1)) * HK_MAIL_W;
            push_face(d, mm[0] * at + e[0] * s, y0 + r * (HK_MAIL_H + 0.02), mm[1] * at + e[1] * s, mm[0], mm[1]);
            pm_place(d->pm, PMK_H_MAILBOX);
            hc_pop(d);
        }
    hc_done(d);
    ST(banks, 1);
    ST(bankMods, n < rows * cols ? n : rows * cols);
}

/* a kit's share of blocks whose letter boxes are outside (by their doors; CEE's are inside the stairs) */
static float bank_share(int kit) {
    static const float S[BKIT_COUNT] = { 1.0f, 0.0f, 0.33f, 0.15f, 0.5f, 0.4f, 0.1f, 0.1f, 0.33f, 0.5f };
    return kit >= 0 && kit < BKIT_COUNT ? S[kit] : 0.0f;
}

void hs_block_letters(DC *d) {
    const HGraph *g = d->g;
    const HBlock *b = &g->bk;
    const HVol *m = &g->vol[0];
    const int kit = home_block_kit(g);
    const int voidDeck = b->ground == BLKG_VOID;
    const float share = voidDeck && kit == BKIT_SEA ? 1.0f : bank_share(kit);
    if (lf(lh(g, 0x1E77u, 0u), 1u) >= share || b->access == BLKA_DIAGONAL) return;
    const double cw = home_block_core_w(b), F0 = home_block_floor(g, 0);
    for (int u = 0; u < g->nunit; ++u) {
        const int boxes = core_flats(g, u);
        const int n = (boxes + 5) / 6;
        if (n < 1) continue;
        const double dy = dyu(d, u);
        if (voidDeck) {
            /* along the core's ends in the deck (x faces), up to three high */
            const double za = m->z0 + 1.2 + 0.4, zb = m->z1 - 1.2 - 0.4;
            const int perRow = (int)floor((zb - za) / HK_MAIL_W);
            if (perRow < 1) continue;
            int left = n;
            for (int s = 0; s < 2 && left > 0; ++s) {
                const int rows = left > 2 * perRow ? 3 : left > perRow ? 2 : 1;
                const int cols = (left + rows - 1) / rows < perRow ? (left + rows - 1) / rows : perRow;
                const int put = rows * cols < left ? rows * cols : left;
                const double mm[2] = { s ? 1.0 : -1.0, 0.0 }, x = b->cx[u] + (s ? 0.5 : -0.5) * cw;
                const double at = mm[0] * x, zc = 0.5 * (za + zb);
                const double a = mm[0] < 0.0 ? -zc : zc;   /* (e = (-mz, mx): -x's e runs -z, +x's +z) */
                bank(d, u, mm, at, a, F0 + 0.75 + dy, rows, cols, put);
                left -= put;
            }
            continue;
        }
        if (n > 8) { ST(bankInside, 1); continue; }   /* (a bigger block's are inside its lobby) */
        const int rows = n > 2 ? 2 : 1, cols = (n + rows - 1) / rows;
        const double W = cols * HK_MAIL_W, H = rows * (HK_MAIL_H + 0.02);
        const double y0 = F0 + (rows == 2 ? 0.95 : 1.1) + dy;
        const double mm[2] = { 0.0, -1.0 }, at = -m->z0;
        /* beside the door, either side, a little further out each try (clear of the door, the windows, every opening) */
        const HDoor *dr = g->unit[u].door >= 0 ? &g->door[g->unit[u].door] : NULL;
        const double half = dr ? 0.5 * dr->width + 0.25 : 1.0;
        static const double OFF[5] = { 0.0, 0.3, 0.7, 1.2, 1.8 };
        const int first = lf(lh(g, 0x1E78u, (uint32_t)u), 1u) < 0.5f ? -1 : 1;
        int done = 0;
        for (int t = 0; t < 10 && !done; ++t) {
            const int side = t % 2 ? -first : first;
            const double x = b->cx[u] + side * (half + OFF[t / 2] + 0.5 * W);
            if (x - 0.5 * W < m->x0 + 0.3 || x + 0.5 * W > m->x1 - 0.3) continue;
            /* (the front's e is +x: a = x) */
            if (!wall_holds(d->C, mm, at, x - 0.5 * W - 0.08, x + 0.5 * W + 0.08, y0 - 0.06, y0 + H + 0.06)) continue;
            bank(d, u, mm, at, x, y0, rows, cols, n);
            done = 1;
        }
        if (!done) ST(bankNoRoom, 1);
    }
}

/* --------------------------------------------------------- planted fronts --- */

/* HM9a3 (F3, the Barbican's): a third of the brutalist schemes (home_block.c b->planted; BLX_PLANTED every one) have their
 * tenants' troughs along the decks' and galleries' copings, about two flats in five (fewer the worse kept), each a trough on
 * the coping in front of a flat (two bays) with a plant trailing over the front from it (S2's on its balconies' fronts) */
void hs_block_planted(DC *d) {
    const HGraph *g = d->g;
    const HBlock *b = &g->bk;
    const HVol *m = &g->vol[0];
    const uint32_t decks = home_block_decks(b);
    if (!b->brut || !b->planted || !decks) return;
    const int up = home_block_upkeep(g);
    const float share = up == HK_KEPT ? 0.45f : up == HK_TIRED ? 0.35f : 0.2f;
    const int S = b->storeys < BLK_MAX_STOREYS ? b->storeys : BLK_MAX_STOREYS;
    const int nb = (int)floor((m->x1 - m->x0) / b->bay + 1e-3);
    double X0 = m->x0, X1 = m->x1;
    if (home_block_deck_towers(b)) { X0 += b->towerW; X1 -= b->towerW; }
    const double zo = m->z0 - b->galW, zf = zo - BLK_BRUT_DRIP, zc = zo + 0.5 * (BLK_BRUT_FRONT - BLK_BRUT_DRIP + 0.02);
    const int fromX1 = d->sx > 0.0;   /* (the kit's x runs the row's -x on the front: from that end) */
    for (int k = 1; k < S; ++k) {
        if (!((decks >> k) & 1u)) continue;
        const double yt = home_block_floor(g, k) + BLK_UPSTAND + 0.06;
        for (int i = 0; i + 1 < nb; i += 2) {
            const double xa = fmax(X0 + 0.15, m->x0 + i * b->bay + 0.12), xb = fmin(X1 - 0.15, m->x0 + (i + 2) * b->bay - 0.12);
            if (xb - xa < 1.2) continue;
            const int u = unit_at(g, 0.5 * (xa + xb));
            if (b->secS[u] <= k || unit_at(g, xa) != u || unit_at(g, xb) != u) continue;
            if (!home_block_in_run(g, m->z0, xa, xb, 0.1)) continue;   /* (HM9a2a) */
            const uint32_t h = lh(g, 0xF3A1u + (uint32_t)k * 64u, (uint32_t)i);
            if (lf(h, 1u) >= share) continue;
            const double dy = dyu(d, u), len = fmin(xb - xa, 0.9 + 1.5 * lf(h, 2u));
            const double ta = fromX1 ? xb - len : xa;
            hc_begin(d, u);
            const double p0[3] = { ta, yt + dy, zc }, dir[3] = { 1.0, 0.0, 0.0 };
            hc_push_along(d, p0, dir);
            pm_scale(d->pm, (float)len, 0.8f, 0.7f);
            pm_place(d->pm, PMK_R_TROUGH);
            hc_pop(d);
            const double p[3] = { fromX1 ? xb : xa, yt + 0.05 + dy, zf + 0.01 };   /* (S2's: from over the lip) */
            hc_push_wall(d, p, 0.0, -1.0);
            hr_trail(d->pm, (float)len, 0.5f + 0.9f * lf(h, 3u), home_trail_species(g->style, h));
            hc_pop(d);
            hc_done(d);
            ST(planted, 1);
        }
    }
}

/* ---------------------------------------------------------------- slogans --- */

/* HM9a3 (G3, the sheets' panel 3): a slogan painted on a brutalist block's blank wall at the foot, a block in five (the
 * harness's BLX_SLOGAN every one): an end wall's ground storey (the podium's where it has one), clear of every opening and of
 * anything standing in front (the kit's frames), one or two lines across most of it, a bulkhead over it (the landlord's: on at
 * night). Recorded for the shell, which lays it on its wall as a tag face (home_shell.c slogan_face); its letters the
 * shader's (house.glsl houseSlogan). */
void hs_block_slogan(DC *d) {
    const HGraph *g = d->g;
    const HBlock *b = &g->bk;
    const HVol *m = &g->vol[0];
    if (!b->brut || b->ground == BLKG_VOID) return;
    const uint32_t h = lh(g, 0x63A0u, 0u);
    if (!(home_block_forced_extras() & BLX_SLOGAN) && lf(h, 1u) >= 0.2f) return;
    const double F0 = home_block_floor(g, 0), F1 = home_block_floor(g, 1);
    const int first = lf(h, 2u) < 0.5f;
    for (int t = 0; t < 2; ++t) {
        const int e = t ? !first : first;
        if (home_block_joined(b, e) || (b->butt >> e & 1u) || b->arm[e] > 0.0f || home_block_svc_end(b, e)) continue;   /* (HM9b1) */
        const int pod = b->podium && b->podE > 0.3f, u = e ? g->nunit - 1 : 0;
        const double dy = dyu(d, u);
        const double mm[2] = { e ? 1.0 : -1.0, 0.0 }, at = e ? m->x1 + (pod ? b->podE : 0.0) : -(m->x0 - (pod ? b->podE : 0.0));
        const double za = m->z0 - (pod ? b->podF : 0.0), zb = m->z1 + (pod ? b->podB : 0.0);
        const double D = zb - za, top = fmin(F0 + 3.0, F1 - 0.45);
        for (int q = 0; q < 12; ++q) {
            /* widest first, two lines where it is short (or the hash says), then narrower and off centre */
            const double W = floor(fmin(7.5, (D - 1.0) * (1.0 - 0.07 * q)) * 4.0) / 4.0;
            if (W < 2.5) break;
            int n = W < 4.0 || lf(h, 3u) < 0.4f ? 2 : 1;
            if (n == 2 && top - 0.45 - (2.0 * HOUSE_SLOGAN_LINE + 0.1) < F0 + 0.7) n = 1;   /* (two lines too tall for a low storey: one) */
            const double H = n * HOUSE_SLOGAN_LINE + 0.1, y0 = top - 0.45 - H + dy;
            if (y0 < F0 + 0.7 + dy) continue;
            const double zc = 0.5 * (za + zb) + (q & 1 ? 1.0 : -1.0) * 0.1 * (q / 2) * (D - W);
            const double a = e ? zc : -zc;   /* (e = (-mz, mx): +x's runs +z, -x's -z) */
            if (!wall_holds(d->C, mm, at, a - 0.5 * W - 0.1, a + 0.5 * W + 0.1, y0 - 0.05, y0 + H + 0.5)) continue;
            const double x = mm[0] * at;
            const double lo[3] = { x - 0.6, y0 - 0.05, zc - 0.5 * W - 0.2 }, hi[3] = { x + 0.6, y0 + H + 0.5, zc + 0.5 * W + 0.2 };
            if (!hc_free(d, lo, hi)) continue;   /* (the kit's frames: home_block_kit.c frames_plan) */
            Ctx *C = d->C;
            C->slogan.on = 1;
            C->slogan.m[0] = mm[0]; C->slogan.m[1] = mm[1]; C->slogan.at = at;
            C->slogan.a0 = a - 0.5 * W; C->slogan.a1 = a + 0.5 * W; C->slogan.y0 = y0; C->slogan.y1 = y0 + H;
            C->slogan.code = (uint8_t)(((uint32_t)(W * 4.0 + 0.5) & 31u) | (uint32_t)(n - 1) << 5);
            hc_begin(d, u);
            push_face(d, x + mm[0] * 0.02, y0 + H + 0.3, zc, mm[0], 0.0);
            pm_place(d->pm, PMK_R_BULKHEAD);
            hc_pop(d);
            hc_done(d);
            ST(slogans, 1);
            return;
        }
    }
    ST(sloganNoRoom, 1);
}

/* ------------------------------------------------------------- bin stores --- */

/* the bins' colours (PMAT_HBIN: house.glsl's table; home_retrofit.c BC_*), a part's body (low four bits) and lid (high four) */
enum { BB_BLACK = 0, BB_GREY, BB_GREEN, BB_BLUE, BB_BROWN, BB_PALE, BB_GALV, BB_DRUM, BB_LIME, BB_ORANGE, BB_SACK, BB_SACK_WHITE,
       BB_SACK_BLUE, BB_MAROON, BB_PURPLE, BB_YELLOW };
static uint8_t bin_part(int body, int lid) { return (uint8_t)((body & 15) | (lid & 15) << 4); }

/* a frame at p with x along ex and y along ey (the row's; unit, square), z = x cross y in the mesh's frame (home_block_kit.c's
 * push_xy) */
static void push_xy(DC *d, const double p[3], const double ex[3], const double ey[3]) {
    const double s = d->sx;
    const double xm[3] = { s * ex[0], ex[1], ex[2] }, ym[3] = { s * ey[0], ey[1], ey[2] };
    const double zm[3] = { xm[1] * ym[2] - xm[2] * ym[1], xm[2] * ym[0] - xm[0] * ym[2], xm[0] * ym[1] - xm[1] * ym[0] };
    const double ez[3] = { s * zm[0], zm[1], zm[2] };
    hc_push_yz(d, p, ey, ez);
}

/* a thing standing at (x, y, z) facing -z (the store's front), scaled (sx, sy, sz), turned yaw about y */
static void stand(DC *d, int id, uint8_t part, double x, double y, double z, float sx, float sy, float sz, float yaw) {
    push_face(d, x, y, z, 0.0, -1.0);
    if (yaw != 0.0f) pm_rotate_y(d->pm, yaw);
    pm_scale(d->pm, sx, sy, sz);
    place(d, id, part);
    hc_pop(d);
}
/* a stretched panel (x 0..1, y 0..1) on the line from (xa, za) to (xb, zb), its foot at y, h tall, its face out to the side
 * the frame's z gives (x along the line, y up) */
static void panel_line(DC *d, int id, uint8_t part, double xa, double za, double xb, double zb, double y, double h) {
    const double L = hypot(xb - xa, zb - za);
    if (L < 0.05) return;
    const double p[3] = { xa, y, za }, ex[3] = { (xb - xa) / L, 0.0, (zb - za) / L }, ey[3] = { 0.0, 1.0, 0.0 };
    push_xy(d, p, ex, ey);
    pm_scale(d->pm, (float)L, (float)h, 1.0f);
    place(d, id, part);
    hc_pop(d);
}
/* a steel post (the yard's galvanised member) w square from y0 up h at (x, z) */
static void post(DC *d, double x, double y0, double z, double w, double h) {
    const double p[3] = { x - 0.5 * w, y0, z }, ex[3] = { 1.0, 0.0, 0.0 }, ey[3] = { 0.0, 1.0, 0.0 };
    push_xy(d, p, ex, ey);
    pm_scale(d->pm, (float)w, (float)h, (float)w);
    place(d, PMK_R_YARD_STEEL, 0);
    hc_pop(d);
}
static void sacks(DC *d, uint32_t h, int n, double xa, double xb, double za, double zb, double y) {
    for (int i = 0; i < n; ++i) {
        const float c = lf(h, 0x51u + (uint32_t)i);
        const int col = c < 0.7f ? BB_SACK : c < 0.85f ? BB_SACK_WHITE : BB_SACK_BLUE;
        const float s = 0.8f + 0.35f * lf(h, 0x61u + (uint32_t)i);
        const double x = xa + (xb - xa) * lf(h, 0x71u + (uint32_t)i), z = za + (zb - za) * lf(h, 0x81u + (uint32_t)i);
        stand(d, PMK_R_SACK, bin_part(col, col), x, y, z, s, s * (0.85f + 0.3f * lf(h, 0x91u + (uint32_t)i)), s, 6.2832f * lf(h, 0xA1u + (uint32_t)i));
    }
}

static void dress_store(DC *d, const HSite *k) {
    const HGraph *g = d->g;
    const int u = k->unit >= 0 && k->unit < g->nunit ? k->unit : 0;
    const int kit = home_block_kit(g), mk = k->thing, n = k->n;
    const uint32_t h = lh(g, 0xB1E0u + k->var, (uint32_t)mk);
    const double dy = dyu(d, u), y = 0.06 + dy, x0 = k->x0, x1 = k->x1, z0 = k->z0, z1 = k->z1;
    const int up = home_block_upkeep(g);
    const int nsack = up == HK_KEPT ? 0 : up == HK_TIRED ? 1 + (int)(lf(h, 3u) * 2.0f) : 2 + (int)(lf(h, 3u) * 3.0f);
    float Wf, Df, Hf;
    home_block_bin_size(mk, n, &Wf, &Df, &Hf);
    hc_begin(d, u);
    switch (mk) {
    case BST_BRICK: case BST_PEN: {
        const double t = mk == BST_PEN ? 0.15 : 0.215, pitch = (x1 - x0 - 2.0 * t) / n;
        const double zc = z1 - t - 0.08 - 0.5 * HB_EURO_D;
        for (int i = 0; i < n; ++i) {
            int body, lid;
            const float r = lf(h, 0x10u + (uint32_t)i);
            if (mk == BST_PEN) { body = r < 0.75f ? BB_GALV : BB_GREEN; lid = body == BB_GALV ? (r < 0.5f ? BB_GALV : BB_GREEN) : BB_GREEN; }
            else {
                body = r < 0.45f ? BB_GREY : r < 0.7f ? BB_GALV : r < 0.85f ? BB_BLACK : BB_GREEN;
                lid = i == n - 1 && n > 2 ? BB_BLUE : lf(h, 0x20u + (uint32_t)i) < 0.2f ? BB_BLUE : body == BB_GALV ? BB_BLACK : body;
            }
            stand(d, mk == BST_PEN ? PMK_R_EUROBIN_DOME : PMK_R_EUROBIN, bin_part(body, lid), x0 + t + pitch * (i + 0.5), y, zc, 1.0f, 1.0f, 1.0f,
                  0.04f * (lf(h, 0x30u + (uint32_t)i) - 0.5f));
        }
        if (mk == BST_BRICK) {   /* the louvred leaves, a pair a bin or so, shut, across the mouth under the lintel */
            static const uint8_t PAINT[5] = { HYARD_DKGREEN, HYARD_GREY, HYARD_BLACK, HYARD_SLATE, HYARD_BLUE };
            const uint8_t paint = PAINT[(int)(lf(h, 5u) * 4.999f)];
            const int nl = n * 2 > 6 ? 6 : n * 2;
            const double a = x0 + t + 0.01, b = x1 - t - 0.01, lw = (b - a) / nl, H = Hf - 0.25 - 0.02;
            for (int i = 0; i < nl; ++i) panel_line(d, PMK_R_LOUVRE_DOOR, paint, a + lw * (i + 1) - 0.004, z0 + 0.06, a + lw * i + 0.004, z0 + 0.06, y + 0.02, H - 0.08);
        } else if (nsack) sacks(d, h, nsack > 2 ? 2 : nsack, x0 + 0.3, x1 - 0.3, z0 - 0.25, z0 + 0.1, y);
        break;
    }
    case BST_SCREEN: {   /* the containers: general green, yellow plastics, blue paper, brown organics */
        static const uint8_t C3[4] = { BB_GREEN, BB_YELLOW, BB_BLUE, BB_BROWN };
        const double pitch = (x1 - x0 - 0.4) / n, zc = z1 - 0.2 - 0.05 - 0.5 * HB_CONT_D;
        const int first = (int)(lf(h, 7u) * 3.999f);
        for (int i = 0; i < n; ++i) {
            const int c = C3[(first + i) & 3];
            stand(d, PMK_R_CONTAINER, bin_part(c, c), x0 + 0.2 + pitch * (i + 0.5), y, zc, 1.0f, 1.0f, 1.0f, 0.03f * (lf(h, 0x30u + (uint32_t)i) - 0.5f));
        }
        if (nsack) sacks(d, h, nsack, x0 + 0.3, x1 - 0.3, z0 - 0.3, z0 + 0.05, y);
        break;
    }
    case BST_PEN_RENDER: case BST_PEN_BLOCK: {
        const double zc = z1 - 0.2 - 0.05 - 0.5 * HB_DUMP_D;
        const int skip = kit == BKIT_MENA || (kit == BKIT_SSA && lf(h, 9u) < 0.4f);
        if (skip) {
            const int c = lf(h, 0x11u) < 0.6f ? BB_DRUM : BB_GREEN;
            stand(d, PMK_R_DUMPSTER, bin_part(c, BB_BLACK), 0.5 * (x0 + x1), y, zc, 1.0f, 1.0f, 1.0f, 0.03f * (lf(h, 0x12u) - 0.5f));
        } else {   /* dustbins (South Asia's plastic) or steel drums (Africa's), in a row at the back */
            const int drums = kit == BKIT_SSA, m = 3 + (lf(h, 0x13u) < 0.5f);
            for (int i = 0; i < m; ++i) {
                const float r = lf(h, 0x20u + (uint32_t)i);
                const int c = drums ? (r < 0.6f ? BB_DRUM : BB_GALV) : r < 0.35f ? BB_BLUE : r < 0.65f ? BB_GREEN : r < 0.85f ? BB_GREY : BB_ORANGE;
                const float s = drums ? 1.12f : 1.0f;
                stand(d, PMK_R_DUSTBIN, bin_part(c, c), x0 + 0.45 + (x1 - x0 - 0.9) * (i + 0.5) / m, y, z1 - 0.2 - 0.38, s, drums ? 1.2f : 1.0f, s,
                      6.2832f * lf(h, 0x28u + (uint32_t)i));
            }
        }
        sacks(d, h, nsack + (up == HK_KEPT ? 1 : 0) + (kit == BKIT_SAS), x0 + 0.35, x1 - 0.35, z0 + 0.1, z0 + 0.6, y);
        break;
    }
    case BST_SHELTER: {   /* posts at the corners, mesh round the back and sides, four sorting bins under the roof */
        const double ya = y - 0.05, H = Hf - 0.06;
        const double px[2] = { x0 + 0.05, x1 - 0.05 }, pz[2] = { z0 + 0.05, z1 - 0.05 };
        for (int a = 0; a < 2; ++a) for (int b = 0; b < 2; ++b) post(d, px[a], ya, pz[b], 0.08, H - (b ? 0.18 * (z1 - z0 - 0.1) / (z1 - z0 + 0.3) : 0.0) + 0.05);
        panel_line(d, PMK_R_FENCE_CHAIN, 0, px[1], pz[1], px[0], pz[1], ya + 0.05, 1.7);
        panel_line(d, PMK_R_FENCE_CHAIN, 0, px[0], pz[1], px[0], pz[0], ya + 0.05, 1.7);
        panel_line(d, PMK_R_FENCE_CHAIN, 0, px[1], pz[0], px[1], pz[1], ya + 0.05, 1.7);
        static const uint8_t C4[4] = { BB_GREY, BB_BLUE, BB_MAROON, BB_GREEN };
        for (int i = 0; i < 4; ++i) stand(d, PMK_R_WHEELIE, bin_part(C4[i], C4[i]), x0 + 0.2 + (x1 - x0 - 0.4) * (i + 0.5) / 4.0, y, z1 - 0.2 - 0.42,
                                          1.0f, 1.0f, 1.0f, 0.06f * (lf(h, 0x40u + (uint32_t)i) - 0.5f));
        if (nsack) sacks(d, h, nsack, x0 + 0.3, x1 - 0.3, z0 - 0.15, z0 + 0.2, y);
        break;
    }
    case BST_ROOM: {   /* the room's own (the shell's), its green 660 l bin beside it */
        double xr;
        hs_bin_room(k, &xr);
        stand(d, PMK_R_EUROBIN, bin_part(BB_GREEN, BB_GREEN), 0.5 * (xr + x1), y, 0.5 * (z0 + z1), 0.8f, 0.85f, 0.85f, 1.5708f + 0.1f * (lf(h, 0x41u) - 0.5f));
        if (nsack) sacks(d, h, nsack, xr + 0.1, x1 - 0.1, z0 + 0.1, z0 + 0.5, y);
        break;
    }
    case BST_CAGE: {   /* the lixeira: a mesh box on four legs, its lid of bars, sacks in it */
        const double leg = 0.6, top = Hf;
        const double ax = x0 + 0.05, bx2 = x1 - 0.05, az = z0 + 0.05, bz = z1 - 0.05;
        static const uint8_t PAINT[4] = { HYARD_GREY, HYARD_DKGREEN, HYARD_BLACK, HYARD_BLUE };
        const uint8_t paint = PAINT[(int)(lf(h, 6u) * 3.999f)];
        post(d, ax, y - 0.05, az, 0.05, top + 0.05); post(d, bx2, y - 0.05, az, 0.05, top + 0.05);
        post(d, ax, y - 0.05, bz, 0.05, top + 0.05); post(d, bx2, y - 0.05, bz, 0.05, top + 0.05);
        const double yb = y + leg, hh = top - leg;
        panel_line(d, PMK_R_BARS, paint, bx2, az, ax, az, yb, hh);   /* (its bars' face out: the front's -z) */
        panel_line(d, PMK_R_BARS, paint, ax, bz, bx2, bz, yb, hh);
        panel_line(d, PMK_R_BARS, paint, ax, az, ax, bz, yb, hh);
        panel_line(d, PMK_R_BARS, paint, bx2, bz, bx2, az, yb, hh);
        {   /* its floor and its lid: panels lying flat (y across z) */
            for (int f = 0; f < 2; ++f) {
                const double p[3] = { ax, f ? y + top : yb, az }, ex[3] = { 1.0, 0.0, 0.0 }, ey[3] = { 0.0, 0.0, 1.0 };
                push_xy(d, p, ex, ey);
                pm_scale(d->pm, (float)(bx2 - ax), (float)(bz - az), 1.0f);
                place(d, PMK_R_BARS, paint);
                hc_pop(d);
            }
        }
        sacks(d, h, 2 + (int)(lf(h, 8u) * 3.0f), ax + 0.3, bx2 - 0.3, az + 0.25, bz - 0.25, yb + 0.03);
        break;
    }
    default: {   /* the corral: a dumpster in the block walls, two sheet gates across its mouth, shut */
        const double t = 0.2;
        stand(d, PMK_R_DUMPSTER, bin_part(lf(h, 0x11u) < 0.5f ? BB_DRUM : BB_GREEN, BB_BLACK), 0.5 * (x0 + x1), y, z1 - t - 0.1 - 0.5 * HB_DUMP_D,
              1.0f, 1.0f, 1.0f, 0.04f * (lf(h, 0x12u) - 0.5f));
        const double a = x0 + t + 0.01, b = x1 - t - 0.01, gw = 0.5 * (b - a);
        for (int i = 0; i < 2; ++i) {
            push_face(d, a + gw * (i + 0.5), y + 0.04, z0 + 0.02, 0.0, -1.0);
            pm_scale(d->pm, (float)(gw / HR_GATE_W) * 0.99f, (float)((Hf - 0.1) / HR_SHEET_H), 1.0f);
            place(d, PMK_R_GATE_SHEET, 0);
            hc_pop(d);
        }
        if (nsack) sacks(d, h, nsack, x0 + 0.3, x1 - 0.3, z0 - 0.5, z0 - 0.15, y);
        break;
    }
    }
    hc_done(d);
}

void hs_block_bins(DC *d) {
    const HGraph *g = d->g;
    for (int i = 0; i < g->nsite; ++i)
        if (g->site[i].kind == HE_BINS) { dress_store(d, &g->site[i]); ST(stores, 1); }
}
