#include "home_char_internal.h"
#include "pmodel_retrofit.h"
#include "house_surf.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

/* ===========================================================================
 * A block of flats' shell (residential roadmap HM8a, ~/.claude/plans/residential-buildings.md "HM8a")
 *
 * The house shell's solids, openings and faces (home_shell.c: CSG, MAT_HOUSE, the windows' glass and dressing at night),
 * laid by the block's own grammar (home_block.c, HGraph.bk): its main a body solid a unit's slice a storey (so a wall face
 * holds a storey's windows, never more), split at an accent's bays; floor bands and the frame's piers proud of it; a window a
 * bay a storey (3.0 m, section 13.7), the stair's landing windows up its core, the lobby glazed at its foot; galleries and
 * decks along the front; S1's closed stair tower (glazed stair panes), B3's dog-leg and B4's zigzag up an end wall; the entrance's canopy or porch;
 * hoods and fins or sunshades; parapets, lift overruns and the plant enclosure on the roof; shops or a void deck under. Far:
 * a box a slice, its windows painted in the block's rhythm (house_surf.h HOUSE_AUX_BLOCK). The dressing (hs_blocks): the
 * lobbies' lamps, S1's breeze-block screens, B3's steel rails.
 *
 * The row's frame: x along the street, z in from it (the front faces -z), y up from the block's ground (its units stand at
 * one height: homes.c row_bases).
 * ========================================================================= */

#define TW        0.20    /* a stair tower's walls */
#define LAND      BLK_LANDING
#define FLIGHT_T  0.18    /* a flight's waist */
#define STAIR_PITCH BLK_STAIR_PITCH
#define GAP       0.12    /* between a dog-leg's lanes */
/* HM9a3: the heavy kit (the plan's "HM9a3") */
#define PIER_FLARE   1.6     /* a pier's head: its cap's half-width over the pier's apothem */
#define PIER_HEAD_H  0.45    /* ...the flare's height */
#define PIER_CAP_H   0.25    /* ...the square cap's, under the void deck's soffit */
#define BRUT_COLUMN  0.6     /* a brutalist void deck's columns (square) */
#define DECK_FRONT_T BLK_BRUT_FRONT    /* a brutalist deck's or gallery's upstand (B2, B4) */
#define DECK_BEAM_H  0.35    /* ...the downstand beam under its slab's edge */
#define DECK_DRIP    BLK_BRUT_DRIP    /* ...its coping's drip, proud of the front */
#define FIN_T        0.20    /* deep fins on a deck slab's back: thick, */
#define FIN_D        0.70    /* ...deep */

static double dyu(const Ctx *C, int u) { return C->dy ? C->dy[u] : 0.0; }

/* A box: its six faces' surfaces in the order -x, +x, -z, +z, +y, -y */
static Solid *box(Ctx *C, int u, int vol, double x0, double y0, double z0, double x1, double y1, double z1, const int sf[6]) {
    Solid *s = hs_solid_new(C, u, vol, 0);
    hs_plane(s, -1, 0, 0, x0, 0, 0, sf[0]); hs_plane(s, 1, 0, 0, x1, 0, 0, sf[1]);
    hs_plane(s, 0, 0, -1, 0, 0, z0, sf[2]); hs_plane(s, 0, 0, 1, 0, 0, z1, sf[3]);
    hs_plane(s, 0, 1, 0, 0, y1, 0, sf[4]);  hs_plane(s, 0, -1, 0, 0, y0, 0, sf[5]);
    hs_lift(s, dyu(C, u));
    return s;
}
static const int ALL_WALL[6] = { HF_WALL, HF_WALL, HF_WALL, HF_WALL, HF_WALL, HF_WALL };
/* the frame's concrete; HM9a3: a brutalist block's cast (F12: its formwork and tie holes), and bush-hammered on its piers,
 * columns, podium, towers and shafts (F13, F14: the user's "by part") */
static void frame_fin(const Ctx *C, Solid *s) {
    s->wallFin = HW_CONCRETE;
    s->wallCol = (uint8_t)(C->g->bk.frameCol | (C->g->bk.brut ? HWC_CAST : 0u));
}
static void bush_fin(const Ctx *C, Solid *s) {
    s->wallFin = HW_CONCRETE;
    s->wallCol = (uint8_t)(C->g->bk.frameCol | (C->g->bk.brut ? HWC_BUSH : 0u));
}

/* The main's bays: bay i from x0 + i bay; which unit's slice holds it */
typedef struct BLay {
    const HVol *m;
    int     nb;                 /* whole bays along the main */
    int     S;                  /* storeys */
    double  F[BLK_MAX_STOREYS + 2];  /* floors: F[k] storey k's, F[S] the roof's deck */
    int    *unitOf;             /* each bay's unit */
    int    *core;               /* each bay: 0 flats, 1 a core's stair bay, 2 a core's lift (or second) bay */
    int    *host;               /* each (storey, bay): its body solid (storey k, bay i: k * nb + i) */
    int     endHost[2][BLK_MAX_STOREYS + 1];  /* each end's body at each storey (the slice holding the end) */
    int    *hostB;              /* HM9a1: each (storey, bay)'s body on the back where it is not host's (a terrace's step) */
    double  zf;                 /* HM9a1: the street face of storey 0 (the podium's, else the main's) */
    HBlkBalc bl[2][BLK_BALC_MAX];  /* HM8b1: each face's balconies (the front's, the back's) */
    int     nbl[2];
    uint8_t *balcBay[2];        /* ...each bay's: 0 none, else 1 + its stack (its windows French windows over the ground) */
} BLay;

static int accent_bay(const HBlock *b, int i) { return b->colour == BLKC_BAY && (i + b->accPhase) % b->accEvery == 0; }

/* the far rhythm of a block's walls (house_surf.h): its storeys over a ground storey that is not flats painted from the first
 * floor up */
static uint32_t far_rhythm(const HGraph *g, int storeys) {
    const HBlock *b = &g->bk;
    const int skip = b->ground != BLKG_FLATS;
    const int n = storeys - skip;
    const double pl = g->plinth + (skip ? b->groundH : 0.0);
    const uint32_t sh = (uint32_t)fmax(0.0, fmin(127.0, (g->storeyH - 2.0f) * 100.0f + 0.5f));
    const uint32_t p = (uint32_t)fmax(0.0, fmin(255.0, pl * 25.0 + 0.5));   /* (4 cm: HOUSE_AUX_BLOCK) */
    const uint32_t s = (uint32_t)(n > 0 ? n - 1 : 0);
    return sh << HOUSE_AUX_STOREYH | p << HOUSE_AUX_PLINTH | (s & 3u) << HOUSE_AUX_STOREYS | ((s >> 2) & 3u) << HOUSE_AUX_STOREYS_HI |
           ((s >> 4) & 1u) << HOUSE_AUX_STOREYS_TOP | HOUSE_AUX_BLOCK;
}

/* ---------------------------------------------------------------------------
 * Far: a box a slice, the arms and towers whole
 * ------------------------------------------------------------------------- */

/* HM9a1: a brutalist main far: a box a section to its own height, a terraced section's steps a box each, the podium's storey */
static void far_brut(Ctx *C) {
    const HGraph *g = C->g;
    const HBlock *b = &g->bk;
    const HVol *m = &g->vol[0];
    const double F0 = home_block_floor(g, 0);
    for (int u = 0; u < g->nunit; ++u) {
        const double a = u == 0 ? m->x0 : fmax(m->x0, g->unit[u].x0), e = u == g->nunit - 1 ? m->x1 : fmin(m->x1, g->unit[u].x1);
        if (e - a < 0.05) continue;
        const int top = b->secS[u];
        /* (HM9a2b: a butted end runs on into its knuckle tower) */
        const int openL = (u == 0 && !(b->butt & 1u)) || (u > 0 && b->secS[u - 1] < top), openR = (u == g->nunit - 1 && !(b->butt & 2u)) || (u < g->nunit - 1 && b->secS[u + 1] < top);
        const uint32_t rh = far_rhythm(g, top);
        const double roof = home_block_floor(g, top) + b->parapet;
        if (b->setback > 0.0f) {
            /* the steps: storeys 0..setFrom to the back, then a box a storey set in */
            for (int k = b->setFrom - 1; k < top; ++k) {
                const double y0 = k < b->setFrom ? 0.0 : home_block_floor(g, k), y1 = k == top - 1 ? roof : home_block_floor(g, k + 1);
                const double zb = k < b->setFrom ? m->z1 : m->z1 - b->setback * (k - b->setFrom + 1);
                const int sf[6] = { openL ? HF_WALL : NOFACE, openR ? HF_WALL : NOFACE, HF_WALL, HF_WALL, HF_FLAT, NOFACE };
                Solid *s = box(C, u, 0, a, y0, m->z0, e, y1, zb, sf);
                s->kind = SK_BODY; s->aux = rh; s->noWin[0] = s->noWin[1] = 1;
            }
        } else if (b->gateK && b->gateX0 < e - 0.05 && b->gateX1 > a + 0.05) {
            /* HM9a2b: a ring side's section over its gate: the passage open, walled either side, its soffit */
            const double g0 = fmax(a, b->gateX0), g1 = fmin(e, b->gateX1), yg = home_block_floor(g, b->gateK);
            const double xs[4] = { a, g0, g1, e };
            for (int q = 0; q < 3; ++q) {
                if (xs[q + 1] - xs[q] < 0.05) continue;
                const int mid = q == 1;
                const int sf[6] = { q == 0 ? (openL ? HF_WALL : NOFACE) : q == 2 ? HF_WALL : NOFACE,
                                    q == 2 ? (openR ? HF_WALL : NOFACE) : q == 0 ? HF_WALL : NOFACE,
                                    HF_WALL, HF_WALL, HF_FLAT, mid ? HF_CEILING : NOFACE };
                int sfx[6];
                for (int f = 0; f < 6; ++f) sfx[f] = sf[f];
                /* (the walls at the passage only as tall as it: over it the bodies meet) */
                Solid *s = box(C, u, 0, xs[q], mid ? yg : 0.0, m->z0, xs[q + 1], mid ? roof : yg, m->z1, sfx);
                s->kind = SK_BODY; s->aux = rh; s->noWin[0] = s->noWin[1] = 1;
                if (!mid) {
                    const int su[6] = { q == 0 ? (openL ? HF_WALL : NOFACE) : NOFACE, q == 2 ? (openR ? HF_WALL : NOFACE) : NOFACE, HF_WALL, HF_WALL, HF_FLAT, NOFACE };
                    Solid *t = box(C, u, 0, xs[q], yg, m->z0, xs[q + 1], roof, m->z1, su);
                    t->kind = SK_BODY; t->aux = rh; t->noWin[0] = t->noWin[1] = 1;
                }
            }
        } else {
            const double y0 = b->ground == BLKG_VOID ? home_block_floor(g, 1) : 0.0;
            const int sf[6] = { openL ? HF_WALL : NOFACE, openR ? HF_WALL : NOFACE, HF_WALL, HF_WALL, HF_FLAT, y0 > 0.0 ? HF_CEILING : NOFACE };
            Solid *s = box(C, u, 0, a, y0, m->z0, e, roof, m->z1, sf);
            s->kind = SK_BODY; s->aux = rh; s->noWin[0] = s->noWin[1] = 1;
            /* the lobbies under a slab on pilotis: each core's box (its piers too small to count from afar) */
            if (y0 > 0.0) {
                const double cw = home_block_core_w(b);
                Solid *l = box(C, u, 0, b->cx[u] - 0.5 * cw, 0.0, m->z0 + 1.2, b->cx[u] + 0.5 * cw, y0 + 0.01, m->z1 - 1.2, ALL_WALL);
                frame_fin(C, l);
            }
        }
        (void)F0;
    }
}

/* HM9b2: the far shell's round prism, eight facets (facing +-x, +-z), its walls the stair towers' blank concrete */
static Solid *far_prism(Ctx *C, int u, int vol, double cx, double cz, double a, double y0, double y1, int top, int bot) {
    Solid *s = hs_solid_new(C, u, vol, 0);
    for (int k = 0; k < 8; ++k) {
        const double t = 0.78539816339744831 * k, nx = cos(t), nz = sin(t);
        hs_plane(s, nx, 0, nz, cx + nx * a, 0, cz + nz * a, HF_WALL);
    }
    hs_plane(s, 0, 1, 0, 0, y1, 0, top);
    hs_plane(s, 0, -1, 0, 0, y0, 0, bot);
    hs_lift(s, dyu(C, u));
    return s;
}
static void far_block(Ctx *C) {
    const HGraph *g = C->g;
    const uint32_t rh = far_rhythm(g, g->bk.storeys);
    if (g->bk.brut) far_brut(C);
    for (int vi = 0; vi < g->nvol; ++vi) {
        const HVol *v = &g->vol[vi];
        if (vi == 0 && g->bk.brut) continue;
        /* (HM9a1: a shaft and a podium blank concrete, as a stair tower) */
        const int stair = v->role == HV_WING && (v->kind == HWING_STAIR || v->kind == HWING_SHAFT || v->kind == HWING_PODIUM || v->kind == HWING_SERVICE);
        if (v->role == HV_WING && v->kind == HWING_SERVICE && g->bk.svcGenex) {   /* HM9b2: Genex's shaft round (eight facets) */
            const int u = v->unit < g->nunit ? v->unit : 0;
            const double rr = 0.5 * (v->x1 - v->x0);
            Solid *s = far_prism(C, u, vi, 0.5 * (v->x0 + v->x1), 0.5 * (v->z0 + v->z1), rr, 0.0, v->top, HF_FLAT, NOFACE);
            s->kind = SK_BODY;
            frame_fin(C, s);
            continue;
        }
        if (v->unit == HG_ROW_WIDE && !stair) {
            for (int u = 0; u < g->nunit; ++u) {
                const double a = fmax(v->x0, g->unit[u].x0), b = fmin(v->x1, g->unit[u].x1);
                if (b - a < 0.05) continue;
                const int sf[6] = { a > v->x0 + 0.01 ? NOFACE : HF_WALL, b < v->x1 - 0.01 ? NOFACE : HF_WALL, HF_WALL, HF_WALL, HF_FLAT, NOFACE };
                Solid *s = box(C, u, vi, a, 0.0, v->z0, b, v->top, v->z1, sf);
                s->kind = SK_BODY;
                s->aux = rh;
                s->noWin[0] = s->noWin[1] = 1;   /* (the ends: blank, mostly) */
            }
        } else {
            const int u = v->unit < g->nunit ? v->unit : 0;
            const int sf[6] = { HF_WALL, HF_WALL, HF_WALL, HF_WALL, HF_FLAT, NOFACE };
            Solid *s = box(C, u, vi, v->x0, 0.0, v->z0, v->x1, v->kind == HWING_PODIUM && v->role == HV_WING ? v->eaves : v->top, v->z1, sf);
            s->kind = SK_BODY;
            if (stair) frame_fin(C, s);
            else { s->aux = rh; s->noWin[3] = 1; }
        }
    }
    const HBlock *b = &g->bk;
    /* HM9b1: a service tower's bridges and its crown, a box each (the landmark's silhouette) */
    for (int vi = 1; vi < g->nvol && b->svcK > 0.0f; ++vi) {
        const HVol *t = &g->vol[vi];
        if (t->role != HV_WING || t->kind != HWING_SERVICE) continue;
        const HVol *m = &g->vol[0];
        const int u = t->unit < g->nunit ? t->unit : 0, e = b->svcEnd;
        const uint32_t corr = home_block_corridors(b);
        const double bz0 = m->z0 + BLK_SVC_CORR - 0.5 * BLK_SVC_BRIDGE_W, bz1 = bz0 + BLK_SVC_BRIDGE_W;
        const double xc = 0.5 * (t->x0 + t->x1), zc = 0.5 * (t->z0 + t->z1), rr = 0.5 * (t->x1 - t->x0);
        const double cq = sqrt(fmax(0.0, rr * rr - fmax((bz0 - zc) * (bz0 - zc), (bz1 - zc) * (bz1 - zc))));
        const double xe = e ? m->x1 : m->x0, xi = b->svcGenex ? xc - (e ? 1.0 : -1.0) * (cq - 0.15) : e ? t->x0 : t->x1, xo = e ? t->x1 : t->x0;   /* (HM9b2: into the shaft) */
        for (int k = 2; k < b->storeys; ++k) {
            if (!(corr >> k & 1u)) continue;
            const int bs[6] = { NOFACE, NOFACE, HF_WALL, HF_WALL, HF_FLAT, HF_CEILING };
            frame_fin(C, box(C, u, -1, fmin(xe, xi) - 0.02, home_block_floor(g, k) - 0.45, bz0, fmax(xe, xi) + 0.02, home_block_floor(g, k + 1) + 0.1, bz1, bs));
        }
        const double cy0 = home_block_floor(g, b->storeys) + BLK_SVC_CROWN_Y;
        if (b->svcGenex) {   /* HM9b2: the drum, eight facets */
            frame_fin(C, far_prism(C, u, -1, xc, zc, rr + b->svcOut, cy0, cy0 + 4.9, HF_FLAT, HF_CEILING));
            continue;
        }
        const int cs[6] = { e ? NOFACE : HF_WALL, e ? HF_WALL : NOFACE, HF_WALL, HF_WALL, HF_FLAT, HF_CEILING };
        frame_fin(C, box(C, u, -1, e ? xo - 0.02 : xo - b->svcOut, cy0, t->z0 - 0.3, e ? xo + b->svcOut : xo + 0.02, cy0 + 4.9, t->z1 + 0.3, cs));
    }
    /* the galleries and decks: a band a deck storey (slab and upstand as one) */
    const uint32_t decks = home_block_decks(b);
    const HVol *m = &g->vol[0];
    for (int k = 1; k < b->storeys && decks; ++k) {
        if (!(decks & (1u << k))) continue;
        const double F = home_block_floor(g, k);
        double x0 = m->x0, x1 = m->x1;
        if (home_block_deck_towers(b)) { x0 += b->towerW; x1 -= b->towerW; }
        /* (HM9a1: over the sections that reach it) */
        for (int u = 0; u < (b->brut ? g->nunit : 1); ++u) {   /* (HM8's: one box the block's length) */
            if (b->secS[u] <= k) continue;
            const double a = !b->brut ? x0 : fmax(x0, u == 0 ? x0 : g->unit[u].x0), e = !b->brut ? x1 : fmin(x1, u == g->nunit - 1 ? x1 : g->unit[u].x1);
            if (e - a < 0.05) continue;
            const int sf[6] = { HF_WALL, HF_WALL, HF_WALL, NOFACE, HF_COPING, HF_CEILING };
            Solid *s = box(C, u, 0, a, F - BLK_SLAB, m->z0 - b->galW, e, F + BLK_UPSTAND, m->z0, sf);
            frame_fin(C, s);
        }
    }
}

/* ---------------------------------------------------------------------------
 * Near: the main's bodies, bays and openings
 * ------------------------------------------------------------------------- */

static void lay_bays(const Ctx *C, BLay *L) {
    const HGraph *g = C->g;
    const HBlock *b = &g->bk;
    L->m = &g->vol[0];
    L->S = b->storeys;
    for (int k = 0; k <= L->S && k <= BLK_MAX_STOREYS + 1; ++k) L->F[k] = home_block_floor(g, k);
    L->zf = L->m->z0 - (b->podium ? b->podF : 0.0f);
    L->nb = (int)floor((L->m->x1 - L->m->x0) / b->bay + 1e-3);
    if (L->nb < 1) L->nb = 1;
    L->unitOf = (int *)calloc((size_t)L->nb, sizeof(int));
    L->core = (int *)calloc((size_t)L->nb, sizeof(int));
    L->host = (int *)malloc(sizeof(int) * (size_t)L->nb * (size_t)(L->S + 1));
    L->hostB = (int *)malloc(sizeof(int) * (size_t)L->nb * (size_t)(L->S + 1));
    if (!L->unitOf || !L->core || !L->host || !L->hostB) abort();
    for (int i = 0; i < L->nb * (L->S + 1); ++i) L->host[i] = L->hostB[i] = -1;
    for (int i = 0; i < L->nb; ++i) {
        const double mid = L->m->x0 + (i + 0.5) * b->bay;
        int u = 0;
        while (u + 1 < g->nunit && mid >= g->unit[u + 1].x0) u++;
        L->unitOf[i] = u;
        const double cw = home_block_core_w(b), c0 = b->cx[u] - 0.5 * cw;
        if (mid > c0 && mid < c0 + cw) L->core[i] = (int)floor((mid - c0) / b->bay) == 0 ? 1 : 2;
    }
    /* HM8b1: the balconies' bays */
    for (int f = 0; f < 2; ++f) {
        L->nbl[f] = home_block_balconies(g, f, L->bl[f], BLK_BALC_MAX);
        L->balcBay[f] = (uint8_t *)calloc((size_t)L->nb, 1);
        if (!L->balcBay[f]) abort();
        for (int q = 0; q < L->nbl[f]; ++q)
            for (int i = L->bl[f][q].i0; i < L->bl[f][q].i1 && i < L->nb; ++i) L->balcBay[f][i] = (uint8_t)(q + 1);
    }
}

static double bay_x0(const BLay *L, const HBlock *b, int i) { return L->m->x0 + i * b->bay; }
/* HM9a2b: whether bay i lies in a ring side's gate */
static int gate_bay(const BLay *L, const HBlock *b, int i) {
    if (!b->gateK) return 0;
    const double mid = L->m->x0 + (i + 0.5) * b->bay;
    return mid > b->gateX0 && mid < b->gateX1;
}
/* HM9a1: a bay's storeys (its section's: stepped wings), and the back face's z at storey k (a terraced section's set in a storey
 * at a time from setFrom) */
static int bay_top(const BLay *L, const HBlock *b, int i) { return b->secS[L->unitOf[i < 0 ? 0 : i >= L->nb ? L->nb - 1 : i]]; }
static double back_z(const BLay *L, const HBlock *b, int k) {
    return b->setback > 0.0f && k >= b->setFrom ? L->m->z1 - b->setback * (k - b->setFrom + 1) : L->m->z1;
}

/* The bodies: a unit's slice a storey, split where an accent's bays begin and end. The void deck's ground storey has none
 * (its cores and columns stand in it). */
static void add_bodies(Ctx *C, BLay *L) {
    const HGraph *g = C->g;
    const HBlock *b = &g->bk;
    const HVol *m = L->m;
    for (int k = 0; k < L->S; ++k) {
        if (k == 0 && b->ground == BLKG_VOID) continue;
        const double y0 = k == 0 ? 0.0 : L->F[k], y1 = L->F[k + 1];
        /* HM9a1: a terraced section's storey k under a set-in storey k + 1: its body to that storey's back, the step a slab of its
         * own behind (its roof the terrace) */
        const double zb = back_z(L, b, k), zn = back_z(L, b, k + 1);
        int i = 0;
        while (i < L->nb) {
            int j = i + 1;
            while (j < L->nb && L->unitOf[j] == L->unitOf[i] && accent_bay(b, j) == accent_bay(b, i) && gate_bay(L, b, j) == gate_bay(L, b, i)) j++;
            const int u = L->unitOf[i], top = b->secS[u];
            if (k >= top) { i = j; continue; }   /* (HM9a1: a lower wing) */
            if (k < b->gateK && gate_bay(L, b, i)) { i = j; continue; }   /* (HM9a2b: the gate's passage) */
            const double x0 = i == 0 ? m->x0 : bay_x0(L, b, i), x1 = j == L->nb ? m->x1 : bay_x0(L, b, j);
            /* (an end, or a step down to a lower wing beside, shows its wall) */
            /* (HM9a2b: a butted end runs on into its knuckle tower; the gate's passage walled either side) */
            const int openL = (i == 0 && !(b->butt & 1u)) || (i > 0 && bay_top(L, b, i - 1) <= k) || (i > 0 && k < b->gateK && gate_bay(L, b, i - 1)),
                      openR = (j == L->nb && !(b->butt & 2u)) || (j < L->nb && bay_top(L, b, j) <= k) || (j < L->nb && k < b->gateK && gate_bay(L, b, j));
            const int step = k + 1 < top && zn < zb - 0.01, pod = k == 0 && b->podium;
            /* (HM9a2a: the podium's ends round the slab's: its end walls theirs) */
            const int podL = pod && b->podE > 0.3f && i == 0, podR = pod && b->podE > 0.3f && j == L->nb;
            const int sf[6] = { openL && !podL ? HF_WALL : NOFACE, openR && !podR ? HF_WALL : NOFACE, pod ? NOFACE : HF_WALL, step || pod ? NOFACE : HF_WALL,
                                k == top - 1 ? HF_FLAT : NOFACE, (k == 1 && b->ground == BLKG_VOID) || (b->gateK && k == b->gateK && gate_bay(L, b, i)) ? HF_CEILING : NOFACE };
            Solid *s = box(C, u, 0, x0, y0, m->z0, x1, y1, step ? zn : zb, sf);
            s->kind = SK_BODY;
            if (accent_bay(b, i)) { s->wallFin = HW_RENDER; s->wallCol = b->accCol; }
            const int idx = (int)(s - C->s);
            int idxB = idx;
            if (step) {
                const int st[6] = { openL ? HF_WALL : NOFACE, openR ? HF_WALL : NOFACE, NOFACE, HF_WALL, HF_FLAT, NOFACE };
                Solid *t = box(C, u, 0, x0, y0, zn, x1, y1, zb, st);
                t->kind = SK_BODY;
                idxB = (int)(t - C->s);
            }
            /* HM9a1: the podium: storey 0 out before and behind the slab, strips of their own (their roofs paved) */
            if (pod) {
                const int pf[6] = { openL && !podL ? HF_WALL : NOFACE, openR && !podR ? HF_WALL : NOFACE, HF_WALL, NOFACE, HF_STEP, NOFACE };
                Solid *f = box(C, u, -1, x0, y0, L->zf, x1, y1, m->z0, pf);
                f->kind = SK_BODY; bush_fin(C, f);
                const int pb[6] = { openL && !podL ? HF_WALL : NOFACE, openR && !podR ? HF_WALL : NOFACE, NOFACE, HF_WALL, HF_STEP, NOFACE };
                Solid *r = box(C, u, -1, x0, y0, m->z1, x1, y1, m->z1 + b->podB, pb);
                r->kind = SK_BODY; bush_fin(C, r);
                /* HM9a2a: its ends, podE past the slab's, the whole podium's depth (their roofs paved, their walls blank) */
                for (int e = 0; e < 2; ++e) {
                    if (!(e ? podR : podL)) continue;
                    const int pe[6] = { e ? NOFACE : HF_WALL, e ? HF_WALL : NOFACE, HF_WALL, HF_WALL, HF_STEP, NOFACE };
                    Solid *q = box(C, u, -1, e ? x1 : x0 - b->podE, y0, L->zf, e ? x1 + b->podE : x0, y1, m->z1 + b->podB, pe);
                    q->kind = SK_BODY; bush_fin(C, q);
                }
                bush_fin(C, s);
                const int fi = (int)(f - C->s);
                for (int q = i; q < j; ++q) L->host[q] = fi;
                idxB = (int)(r - C->s);
            } else for (int q = i; q < j; ++q) L->host[k * L->nb + q] = idx;
            for (int q = i; q < j; ++q) L->hostB[k * L->nb + q] = idxB;
            if (i == 0) L->endHost[0][k] = idx;
            if (j == L->nb) L->endHost[1][k] = idx;
            i = j;
        }
    }
}

/* HM9a2a: whether an opening from (ax, az) w along e on a wall facing m lies on a facet's run, `in` clear of its mitres (an end
 * wall's never at a joined end); every block's that is no facet */
static int on_run(const Ctx *C, const double m[2], const double e[2], double ax, double az, double w, double in) {
    const HGraph *g = C->g;
    if (!g->bk.facet || C->offRun) return 1;
    if (fabs(m[0]) > 0.5) return !home_block_joined(&g->bk, m[0] > 0.0);
    const double xa = ax, xb = ax + e[0] * w;
    return home_block_in_run(g, az, fmin(xa, xb), fmax(xa, xb), in);
}

/* a window: an opening in host on the wall (m outward, e along it) from a0 along e, sill to head over the floor; HM8b2: recorded
 * (Ctx.win: its kind HBW_*, its bay along the main or -1, its storey and floor) for the kit's owners and its condensers' drips */
static void window(Ctx *C, int host, int u, const double m[2], const double e[2], double ax, double az, double w, double y0, double y1, int pattern,
                   int bkind, int bay, int storey, double floorY) {
    if (host < 0 || w < 0.3 || y1 - y0 < 0.3 || !on_run(C, m, e, ax, az, w, 0.3)) return;
    const int o = hs_opening(C, host, u, m, e, ax, az, w, y0, y1, 0.12, HF_GLASS, hs_opening_aux(w, y1 - y0, pattern));
    if (o < 0 || !C->kit) return;
    GROW(C->win, C->nwin, C->capwin);
    HsWin *hw = &C->win[C->nwin++];
    memset(hw, 0, sizeof(*hw));
    const double dy = dyu(C, u);
    hw->unit = (int8_t)u; hw->vol = 0; hw->storey = (uint8_t)storey; hw->balc = -1; hw->host = host;
    hw->m[0] = m[0]; hw->m[1] = m[1]; hw->e[0] = e[0]; hw->e[1] = e[1];
    hw->at = m[0] * ax + m[1] * az;
    hw->a0 = e[0] * ax + e[1] * az; hw->w = w;
    hw->s0 = hw->a0 - 0.5; hw->s1 = hw->a0 + w + 0.5;
    hw->y0 = y0 + dy; hw->y1 = y1 + dy; hw->depth = 0.12; hw->floorY = floorY + dy;
    hw->kind = HSW_WINDOW; hw->bkind = (uint8_t)bkind; hw->bbay = (int16_t)bay;
}
/* HM8a: a pane with a stairwell behind it (house_surf.h HOUSE_STAIR_*): its layout, its storey's floor fl and height sh */
static void stair_window_d(Ctx *C, int host, int u, const double m[2], const double e[2], double ax, double az, double w, double y0, double y1,
                           int pattern, int layout, double fl, double sh, double dep) {
    if (host < 0 || w < 0.3 || y1 - y0 < 0.3 || !on_run(C, m, e, ax, az, w, 0.2)) return;
    const uint32_t hc = (uint32_t)fmax(0.0, fmin(31.0, (sh - 2.6) / 0.06 + 0.5));
    const int o = hs_opening(C, host, u, m, e, ax, az, w, y0, y1, dep, HF_GLASS, hs_opening_aux(w, y1 - y0, pattern) | hc << HOUSE_AUX_STAIRH);
    /* (fl < 0: a hall alone, house_surf.h HOUSE_STAIR_HALL) */
    const uint32_t off = fl < 0.0 ? HOUSE_STAIR_HALL : (uint32_t)fmax(0.0, fmin(30.0, (y0 - fl) / 0.05 + 0.5));
    if (o >= 0) C->s[o].stair = (uint8_t)(HOUSE_STAIR_SET | (uint32_t)layout << HOUSE_STAIR_LAYOUT | off);
}
static void stair_window(Ctx *C, int host, int u, const double m[2], const double e[2], double ax, double az, double w, double y0, double y1,
                         int pattern, int layout, double fl, double sh) {
    stair_window_d(C, host, u, m, e, ax, az, w, y0, y1, pattern, layout, fl, sh, 0.12);
}
static void door(Ctx *C, int host, int u, const double m[2], const double e[2], double ax, double az, double w, double y0, double y1) {
    if (host < 0 || !on_run(C, m, e, ax, az, w, 0.2)) return;
    hs_opening(C, host, u, m, e, ax, az, w, y0, y1, 0.10, HF_DOOR, hs_opening_aux(w, y1 - y0, 0));
}

/* hoods and fins round a window (C12), or a sunshade over it (A23): on a wall facing (m), its opening a0..a0+w along e */
static void hood(Ctx *C, int u, const double m[2], const double e[2], double ax, double az, double w, double sill, double head) {
    const HBlock *b = &C->g->bk;
    if (b->hoods == BLKH_NONE) return;
    const double out = b->hoods == BLKH_HOODS ? 0.42 : 0.55, t = b->hoods == BLKH_HOODS ? 0.12 : 0.10, over = b->hoods == BLKH_HOODS ? 0.16 : 0.25;
    if (!on_run(C, m, e, ax - e[0] * over, az - e[1] * over, w + 2.0 * over, 0.04)) return;   /* (HM9a2a) */
    /* the slab over the head: along the wall from ax - over e to ax + (w + over) e, out to `out` */
    const double pa[2] = { ax - e[0] * over, az - e[1] * over }, pb[2] = { ax + e[0] * (w + over), az + e[1] * (w + over) };
    double lo[3], hi[3];
    lo[0] = fmin(pa[0], pb[0]); hi[0] = fmax(pa[0], pb[0]);
    lo[2] = fmin(pa[1], pb[1]); hi[2] = fmax(pa[1], pb[1]);
    if (m[0] != 0.0) { lo[0] = m[0] > 0 ? ax - 0.02 : ax - out; hi[0] = m[0] > 0 ? ax + out : ax + 0.02; }
    else             { lo[2] = m[1] > 0 ? az - 0.02 : az - out; hi[2] = m[1] > 0 ? az + out : az + 0.02; }
    const int sfs[6] = { HF_WALL, HF_WALL, HF_WALL, HF_WALL, HF_COPING, HF_CEILING };
    Solid *s = box(C, u, -1, lo[0], head + 0.06, lo[2], hi[0], head + 0.06 + t, hi[2], sfs);
    frame_fin(C, s);
    if (b->hoods != BLKH_HOODS) return;
    /* the fins either side, from under the sill's line to the slab */
    for (int sd = 0; sd < 2; ++sd) {
        const double c = sd ? w + over - 0.5 * t : -over + 0.5 * t;   /* along e from ax */
        const double px = ax + e[0] * c, pz = az + e[1] * c;
        double flo[3] = { lo[0], sill - 0.12, lo[2] }, fhi[3] = { hi[0], head + 0.06, hi[2] };
        if (m[0] != 0.0) { flo[2] = pz - 0.5 * t; fhi[2] = pz + 0.5 * t; }
        else             { flo[0] = px - 0.5 * t; fhi[0] = px + 0.5 * t; }
        Solid *f = box(C, u, -1, flo[0], flo[1], flo[2], fhi[0], fhi[1], fhi[2], ALL_WALL);
        frame_fin(C, f);
    }
}

/* HM9a3: F1's enamelled spandrel under a flat's window (on a wall facing m, its opening a0..a0+w along e, the storey's floor F
 * and the sill): 3 cm proud of the face (its back 2 cm into the wall), past each jamb, from over the floor (its band's top) to
 * just under the sill */
static int block_bands(const HBlock *b);
static uint8_t spandrel_col(const HBlock *b) { return (uint8_t)(HWC_ENAMEL | (uint32_t)(b->spandrel - 1)); }
static void spandrel(Ctx *C, int u, const double m[2], const double e[2], double ax, double az, double w, double F, double sill) {
    const HBlock *b = &C->g->bk;
    if (!b->spandrel) return;
    const double over = b->hoods == BLKH_HOODS ? 0.03 : 0.1;   /* (clear of a hood's fins) */
    const double y0 = F + (block_bands(b) ? 0.5 * BLK_BAND_H + 0.02 : 0.05), y1 = sill - 0.03;
    if (y1 - y0 < 0.3 || !on_run(C, m, e, ax - e[0] * over, az - e[1] * over, w + 2.0 * over, 0.04)) return;
    const double pa[2] = { ax - e[0] * over, az - e[1] * over }, pb[2] = { ax + e[0] * (w + over), az + e[1] * (w + over) };
    double lo[3] = { fmin(pa[0], pb[0]), y0, fmin(pa[1], pb[1]) }, hi[3] = { fmax(pa[0], pb[0]), y1, fmax(pa[1], pb[1]) };
    int sf[6] = { HF_WALL, HF_WALL, HF_WALL, HF_WALL, HF_COPING, HF_WALL };
    if (m[0] != 0.0) { lo[0] = m[0] > 0 ? ax - 0.02 : ax - 0.03; hi[0] = m[0] > 0 ? ax + 0.03 : ax + 0.02; sf[m[0] > 0 ? 0 : 1] = NOFACE; }
    else             { lo[2] = m[1] > 0 ? az - 0.02 : az - 0.03; hi[2] = m[1] > 0 ? az + 0.03 : az + 0.02; sf[m[1] > 0 ? 2 : 3] = NOFACE; }
    Solid *s = box(C, u, -1, lo[0], lo[1], lo[2], hi[0], hi[1], hi[2], sf);
    s->wallFin = HW_CONCRETE; s->wallCol = spandrel_col(b);
}

/* B4: whether a landing of its zigzags at storey k stands in front of a..b along the front (its door is there, not a window) */
static int zig_landing(const HGraph *g, int k, double a, double b) {
    const HBlock *bk = &g->bk;
    if (bk->access != BLKA_DIAGONAL || k < 1) return 0;
    for (int u = 0; u < g->nunit; ++u) {
        float xs, xe;
        home_block_zigzag(g, u, &xs, &xe);
        const double near = bk->escEnd ? xs : xe, far = bk->escEnd ? xe : xs, dir = bk->escEnd ? 1.0 : -1.0;
        const double from = (k & 1) == 0 ? near : far, fsg = (k & 1) == 0 ? dir : -dir;
        const double la = fmin(from, from + fsg * LAND), lb = fmax(from, from + fsg * LAND);
        if (a < lb && la < b) return 1;
    }
    return 0;
}

/* ---------------------------------------------------------------------------
 * HM8b1: balconies as built (the plan's "HM8b1"; home_block.c home_block_balconies lays the stacks)
 * ------------------------------------------------------------------------- */

static int block_bands(const HBlock *b) { return b->finish != BLKF_PANEL || b->colour == BLKC_BAND; }

/* the French window behind a balcony on face f (0 the front, 1 the back) in the bay centred at mid, storey floor F: on the
 * wall, or at the back of a carved one; its threshold over the floor band where one crosses it */
static void french(Ctx *C, const BLay *L, int f, int host, int u, double mid, double F, int k) {
    const HBlock *b = &C->g->bk;
    const HVol *m = L->m;
    const int carved = home_block_balc_carved(b->balc);
    const double w = fmin(1.7, b->bay - 1.0), in = carved ? b->balcD : 0.0;
    const double sill = F + (carved ? 0.05 : block_bands(b) ? 0.16 : 0.03), head = F + b->head;
    const int pattern = (C->g->bk.look >> 7) % 3u == 0 ? HG_PLAIN : HG_CASEMENT;   /* (HM9a2a: the look's) */
    const int bay = (int)floor((mid - m->x0) / b->bay);
    if (f == 0) {
        const double mm[2] = { 0.0, -1.0 }, e[2] = { 1.0, 0.0 };
        window(C, host, u, mm, e, mid - 0.5 * w, m->z0 + in, w, sill, head, pattern, HBW_FRENCH, bay, k, F);
    } else {
        const double mm[2] = { 0.0, 1.0 }, e[2] = { -1.0, 0.0 };
        window(C, host, u, mm, e, mid + 0.5 * w, m->z1 - in, w, sill, head, pattern, HBW_FRENCH, bay, k, F);
    }
}

/* a box on a balcony (its six faces' surfaces), the frame's concrete or the accent's render */
static Solid *balc_part(Ctx *C, int u, double x0, double y0, double z0, double x1, double y1, double z1, const int sf[6], int accent) {
    Solid *s = box(C, u, -1, fmin(x0, x1), y0, fmin(z0, z1), fmax(x0, x1), y1, fmax(z0, z1), sf);
    s->kind = SK_BALC;
    frame_fin(C, s);
    if (accent && C->g->bk.spandrel) s->wallCol = spandrel_col(&C->g->bk);   /* (HM9a3: F1's enamel) */
    else if (accent && C->g->bk.colour != BLKC_NONE) { s->wallFin = HW_RENDER; s->wallCol = C->g->bk.accCol; }
    return s;
}

static void add_balconies(Ctx *C, const BLay *L) {
    const HGraph *g = C->g;
    const HBlock *b = &g->bk;
    const HVol *m = L->m;
    if (b->balc == BLKB_NONE) return;
    const int carved = home_block_balc_carved(b->balc);
    const double D = b->balcD;
    const double D2 = m->z1 - m->z0;
    const int ne = (int)fmax(1.0, floor(D2 / b->bay + 1e-3));
    const double wrap = D2 / ne;   /* a corner's turn along the end wall: its first bay */
    for (int f = 0; f < 2; ++f) {
        const double zw = f ? m->z1 : m->z0, out = f ? 1.0 : -1.0;   /* the face, and out from it */
        for (int q = 0; q < L->nbl[f]; ++q) {
            const HBlkBalc *bl = &L->bl[f][q];
            const int u = bl->unit;
            for (int k = 1; k < L->S && k < b->secS[u]; ++k) {   /* (HM9a1: to its wing's top) */
                if (f == 0 && (home_block_corridors(b) >> k & 1u)) continue;   /* (HM9b1: a corridor's storey on the front) */
                const double F = L->F[k], sh = home_block_storey_h(g, k);
                if (carved) {
                    /* a carve a bay (each its own storey's body: a loggia's piers stand between them) */
                    for (int i = bl->i0; i < bl->i1; ++i) {
                        const int host = L->host[k * L->nb + i];
                        const double bx = bay_x0(L, b, i);
                        const double x0 = fmax(bl->x0, bx + 0.18), x1 = fmin(bl->x1, bx + b->bay - 0.18);   /* (clear of a brick pier's faces) */
                        if (host < 0 || x1 - x0 < 0.8) continue;
                        const double za = f ? zw - D : zw - 0.3, zb = f ? zw + 0.3 : zw + D;
                        if (b->balc != BLKB_LOGGIA) {
                            hs_carve(C, host, u, x0, za, x1, zb, F + 0.02, F + sh - 0.25, HST_CONCRETE);
                            continue;
                        }
                        /* C10's solid front is the wall itself, a metre high and 0.18 thick: under it the carve stops behind it
                         * (a solid set in a carve would be cut away with it), over it the carve runs out through the face */
                        const double FT = 0.18, FH = 1.0;
                        const double la = f ? zw - D : zw + FT, lb = f ? zw - FT : zw + D;
                        hs_carve(C, host, u, x0, la, x1, lb, F + 0.02, F + FH + 0.01, HST_CONCRETE);
                        hs_carve(C, host, u, x0, za, x1, zb, F + FH, F + sh - 0.25, HST_CONCRETE);
                        if (b->colour != BLKC_NONE || b->spandrel) {
                            /* painted in the accent: a skin 12 mm proud of the face across the front */
                            const int sf[6] = { HF_WALL, HF_WALL, HF_WALL, HF_WALL, HF_COPING, NOFACE };
                            balc_part(C, u, x0, F + 0.02, zw + out * 0.012, x1, F + FH, zw, sf, 1);
                        }
                    }
                    continue;
                }
                /* a slab out of the wall, its top a step under the floor (its back into the wall) */
                const double y1 = F - BALC_DROP, y0 = y1 - BALC_SLAB, zf = zw + out * D, zb = zw - out * 0.03;
                {
                    const int sf[6] = { HF_WALL, HF_WALL, f ? NOFACE : HF_WALL, f ? HF_WALL : NOFACE, HF_STEP, HF_SOFFIT };
                    balc_part(C, u, bl->x0, y0, zf, bl->x1, y1, zb, sf, 0);
                }
                /* C8's turn onto the end wall: a slab along it a bay deep, butting the face's slab */
                for (int e = 0; e < 2; ++e) {
                    if (!(bl->corner & (1u << e))) continue;
                    const double xw = e ? m->x1 : m->x0, xo = xw + (e ? D : -D), xi = xw + (e ? -0.03 : 0.03);
                    const double za = zb, zz = zw - out * wrap;
                    const int sf[6] = { e ? NOFACE : HF_WALL, e ? HF_WALL : NOFACE, f ? HF_WALL : NOFACE, f ? NOFACE : HF_WALL, HF_STEP, HF_SOFFIT };
                    balc_part(C, u, xo, y0, za, xi, y1, zz, sf, 0);
                }
                /* S2's solid front (1.05 m) and C6's low upstand (0.45, a rail over): along the front edge and back up each end */
                if (b->balc == BLKB_FRONT || b->balc == BLKB_STRIP) {
                    const double h = b->balc == BLKB_FRONT ? BLK_UPSTAND : 0.45, t = 0.12;
                    const int sf[6] = { HF_WALL, HF_WALL, HF_WALL, HF_WALL, HF_COPING, NOFACE };
                    /* (on the slab, its foot hidden; the ends butt the front's back, their ends in the wall) */
                    const int se[6] = { HF_WALL, HF_WALL, NOFACE, NOFACE, HF_COPING, NOFACE };
                    balc_part(C, u, bl->x0, y1, zf, bl->x1, y1 + h, zf - out * t, sf, b->balc == BLKB_FRONT);
                    balc_part(C, u, bl->x0, y1, zf - out * t, bl->x0 + t, y1 + h, zb, se, b->balc == BLKB_FRONT);
                    balc_part(C, u, bl->x1 - t, y1, zf - out * t, bl->x1, y1 + h, zb, se, b->balc == BLKB_FRONT);
                }
            }
        }
    }
}

/* HM8b2: a neon board on the front from x0 to x1, y0 to y1 (y1 its top), 0.14 out from the face at z (house_surf.h HF_SIGN:
 * src/city/homes.c draws its face as the city's sign, its tubes' colour and lettering from its own hash, salt) */
static void sign_board(Ctx *C, int u, double x0, double x1, double y1, double y0, double z, int salt) {
    if (x1 - x0 < 0.6 || y1 - y0 < 0.3) return;
    const uint32_t h = hash_combine(hash_combine(C->g->seed, 0x5160u), (uint32_t)salt);
    const int sf[6] = { HF_WALL, HF_WALL, HF_SIGN, NOFACE, HF_COPING, HF_WALL };
    Solid *s = box(C, u, -1, x0, y0, z - 0.14, x1, y1, z + 0.01, sf);
    frame_fin(C, s);
    s->wallFin = HW_RENDER; s->wallCol = (uint8_t)(h >> 8 & 7u);
    /* the tubes: a colour, the lettering's style (the towers' signs' 1 mostly), one in ten flickering */
    const uint32_t col = h & 7u, style = hash_float(hash_combine(h, 1u)) < 0.75f ? 1u : 2u, flick = hash_float(hash_combine(h, 2u)) < 0.1f;
    s->aux = col | style << 3 | flick << 6;
}

/* The front's and back's openings, a bay a storey */
static void add_faces(Ctx *C, BLay *L) {
    const HGraph *g = C->g;
    const HBlock *b = &g->bk;
    const HVol *m = L->m;
    const uint32_t decks = home_block_decks(b), corr = home_block_corridors(b);
    const double FN[2] = { 0.0, -1.0 }, FE[2] = { 1.0, 0.0 }, BN[2] = { 0.0, 1.0 }, BE[2] = { -1.0, 0.0 };
    const int pattern = (b->look >> 7) % 3u == 0 ? HG_PLAIN : HG_CASEMENT;
    const double ww = b->winW;
    for (int k = 0; k < L->S; ++k) {
        if (k == 0 && b->ground == BLKG_VOID) continue;
        const double F = L->F[k], sh = home_block_storey_h(g, k);
        const int deck = (decks >> k) & 1u;
        /* HM9a1: the front's face (storey 0's on a podium: its street face) and the back's (a terrace's set-in, a podium's) */
        const int podk = k == 0 && b->podium;
        const double fz = podk ? L->zf : m->z0, zk = podk ? m->z1 + b->podB : back_z(L, b, k);
        for (int i = 0; i < L->nb; ++i) {
            const int host = L->host[k * L->nb + i], hostB = L->hostB[k * L->nb + i], u = L->unitOf[i];
            if (host < 0) continue;
            const double bx = bay_x0(L, b, i), mid = bx + 0.5 * b->bay;
            /* the front */
            if (L->core[i]) {
                const int stairBay = L->core[i] == 1;
                if (k == 0) {
                    /* the lobby: glazed across the core (its stair behind), its door in it */
                    /* (behind S1's tower its stair is the tower's, and a core whose lift went (home_block.c's repairs) keeps a bin
                     * store: a hall alone, HSL_LIFT with no lifts) */
                    const int hall = stairBay ? b->access == BLKA_TOWER : !b->lift;
                    stair_window(C, host, u, FN, FE, bx + 0.12, fz, b->bay - 0.24, F + 0.03, F + fmin(2.9, sh - 0.35), stairBay ? HG_STAIR_DOOR : HG_STAIR,
                                 stairBay && !hall ? HSL_LOBBY : HSL_LIFT, hall ? -1.0 : F, sh);   /* (a threshold over the step) */
                } else if (b->access == BLKA_TOWER) {
                    /* the landings' doors behind S1's tower */
                    door(C, host, u, FN, FE, mid - 0.5, fz, 1.0, F, F + 2.1);
                } else if (stairBay) {
                    /* the stair's landing window, half a storey up */
                    stair_window(C, host, u, FN, FE, mid - 0.45, fz, 0.9, F + 0.5 * sh - 0.35, F + 0.5 * sh + 0.95, HG_STAIR, HSL_INTO, F, sh);
                }
            } else if (k == 0 && b->ground == BLKG_SHOPS) {
                const double w = b->bay - 0.5;
                /* (HM9a1: a podium on a court: lock-ups, their shutters always down) */
                const int hours = b->podium && !b->podShops ? HOUSE_SHOP_VACANT : home_shop_hours(g->unit[u].seed ^ (uint32_t)i * 0x9E37u);
                hs_opening(C, host, u, FN, FE, bx + 0.25, fz, w, F, F + fmin(3.0, sh - 0.6), 0.22, HF_GARAGE,
                           hs_opening_aux(w, fmin(3.0, sh - 0.6), 1) | (uint32_t)hours << HOUSE_AUX_HOURS);
                /* HM8b2: its neon fascia between its head and the first floor's band (a let shop's) */
                if (hours != HOUSE_SHOP_VACANT) {
                    const double y0 = F + fmin(3.0, sh - 0.6) + 0.14, y1 = L->F[1] - (block_bands(b) ? 0.5 * BLK_BAND_H + 0.05 : 0.08);
                    if (y1 - y0 >= 0.4) sign_board(C, u, bx + 0.18, bx + b->bay - 0.18, fmin(y1, y0 + 1.1), y0, fz, i);
                }
            } else if (k == 1 && b->ground == BLKG_SHOPS && !deck && !L->balcBay[0][i] && home_block_shop_board(g, i)) {
                /* HM8b2: East Asia's first floor the shop's own, its board across it (C10), no window */
                sign_board(C, u, bx + 0.12, bx + b->bay - 0.12, F + sh - 0.4, F + 0.3, fz, i + 0x100);
            } else if (deck && (i + 1 < L->nb && L->core[i + 1] == 1 || i > 0 && L->core[i - 1] && !L->core[i])) {
                /* a flat's door onto the gallery beside the core, a small window beside it */
                door(C, host, u, FN, FE, bx + 0.35, fz, 0.95, F, F + 2.1);
                window(C, host, u, FN, FE, bx + 1.55, fz, fmax(0.5, b->bay - 1.95), F + 1.1, F + b->head, pattern, HBW_GALLERY, i, k, F);
            } else if ((corr >> k) & 1u) {
                /* HM9b1: a service slab's corridor: a ribbon of high windows across the flats' bays, their doors along its back
                 * (traced as a lift lobby's), lit at night as the stairs */
                stair_window(C, host, u, FN, FE, bx + 0.15, fz, b->bay - 0.3, F + 1.3, F + fmin(2.3, sh - 0.4), HG_STAIR, HSL_LIFT, F, sh);
            } else if (k > 0 && L->balcBay[0][i]) {
                french(C, L, 0, host, u, mid, F, k);   /* HM8b1 */
            } else if (!zig_landing(g, k, mid - 0.5 * ww - 0.25, mid + 0.5 * ww + 0.25)) {
                const double sill = deck ? 1.1 : b->sill;
                window(C, host, u, FN, FE, mid - 0.5 * ww, fz, ww, F + sill, F + b->head, pattern, HBW_FLAT, i, k, F);
                if (!deck && b->access != BLKA_DIAGONAL) hood(C, u, FN, FE, mid - 0.5 * ww, fz, ww, F + sill, F + b->head);   /* (B4: the flights pass) */
                if (!deck && (k > 0 || b->ground == BLKG_FLATS)) spandrel(C, u, FN, FE, mid - 0.5 * ww, fz, ww, F, F + sill);   /* HM9a3 */
            }
            /* the back: windows, the cores blank (or the lift's) */
            if (!L->core[i] && k > 0 && L->balcBay[1][i] && zk >= m->z1 - 0.01) {
                french(C, L, 1, hostB, u, mid, F, k);   /* HM8b1 */
            } else if (!L->core[i]) {
                const double sill = k == 0 && b->ground == BLKG_SHOPS ? 1.4 : b->sill;
                window(C, hostB, u, BN, BE, mid + 0.5 * ww, zk, ww, F + sill, F + b->head, pattern, HBW_FLAT, i, k, F);
                hood(C, u, BN, BE, mid + 0.5 * ww, zk, ww, F + sill, F + b->head);
                if (k > 0 || b->ground == BLKG_FLATS) spandrel(C, u, BN, BE, mid + 0.5 * ww, zk, ww, F, F + sill);   /* HM9a3 */
            } else if (L->core[i] == 1 && k > 0) {
                stair_window(C, hostB, u, BN, BE, mid + 0.45, zk, 0.9, F + 0.5 * sh - 0.35, F + 0.5 * sh + 0.95, HG_STAIR, HSL_INTO, F, sh);
            }
        }
        /* the ends: windows across them where the block has them (two in five), never where a stair climbs */
        const int endWin = hash_float(hash_combine(b->look, 0xE9D5u)) < 0.4f;   /* (HM9a2a: the look's: a horseshoe's two free ends alike) */
        if (!endWin) continue;
        const double D = m->z1 - m->z0;
        const int ne = (int)floor(D / b->bay + 1e-3);
        for (int e = 0; e < 2; ++e) {
            if ((b->access == BLKA_LANDINGS || b->access == BLKA_DIAGONAL) && b->escEnd == e) continue;
            if (b->arm[e] > 0.0f || home_block_joined(b, e) || home_block_svc_end(b, e)) continue;   /* (HM9b1: the bridges' wall blank) */
            const int host = L->endHost[e][k], u = e ? g->nunit - 1 : 0;
            const double mx = e ? m->x1 : m->x0, EN[2] = { e ? 1.0 : -1.0, 0.0 }, EE[2] = { 0.0, e ? 1.0 : -1.0 };
            const double bz = D / ne;
            for (int q = 1; q + 1 < ne || (ne <= 2 && q < ne); ++q) {
                const double zm = m->z0 + (q + 0.5) * bz;
                const double az = e ? zm - 0.5 * ww : zm + 0.5 * ww;
                if (k == 0 && b->ground != BLKG_FLATS) continue;
                window(C, host, u, EN, EE, mx, az, ww, F + b->sill, F + b->head, pattern, HBW_END, -1, k, F);
            }
        }
    }
}

/* the arms (an L's, a U's): a body a storey, windows along both sides, its back end blank */
static void add_arms(Ctx *C, const BLay *L) {
    const HGraph *g = C->g;
    const HBlock *b = &g->bk;
    const int pattern = (b->look >> 7) % 3u == 0 ? HG_PLAIN : HG_CASEMENT;
    for (int vi = 1; vi < g->nvol; ++vi) {
        const HVol *a = &g->vol[vi];
        if (a->role != HV_WING || a->kind != HWING_ROOM) continue;
        const int u = a->unit < g->nunit ? a->unit : 0;
        const int atX0 = a->x0 <= L->m->x0 + 0.01;
        for (int k = 0; k < L->S; ++k) {
            const double y0 = k == 0 ? 0.0 : L->F[k], y1 = L->F[k + 1];
            const int sf[6] = { HF_WALL, HF_WALL, NOFACE, HF_WALL, k == L->S - 1 ? HF_FLAT : NOFACE, NOFACE };
            Solid *s = box(C, u, vi, a->x0, y0, a->z0 - 0.02, a->x1, y1, a->z1, sf);
            s->kind = SK_BODY;
            const int host = (int)(s - C->s);
            const double len = a->z1 - a->z0;
            const int nz = (int)floor(len / b->bay + 1e-3);
            const double F = L->F[k];
            for (int q = 0; q < nz; ++q) {
                const double zm = a->z0 + (q + 0.5) * len / nz;
                if (zm - a->z0 < 1.2) continue;
                for (int sd = 0; sd < 2; ++sd) {
                    /* (the inner side faces the court; the outer side continues the main's end) */
                    if (k == 0 && b->ground != BLKG_FLATS && sd == (atX0 ? 0 : 1)) continue;
                    const double N[2] = { sd ? 1.0 : -1.0, 0.0 }, E[2] = { 0.0, sd ? 1.0 : -1.0 };
                    const double ax = sd ? a->x1 : a->x0, az = sd ? zm - 0.5 * b->winW : zm + 0.5 * b->winW;
                    window(C, host, u, N, E, ax, az, b->winW, F + b->sill, F + b->head, pattern, HBW_ARM, -1, k, F);
                }
            }
        }
    }
}

/* HM9a1: a ring of four boxes round x0..x1, z0..z1 from y0 to y1, out from the faces by `out` (in from them by t), the left
 * and right ends where openL/openR; under a ring standing out (a crown's), soffits */
static void ring(Ctx *C, int u, double x0, double z0, double x1, double z1, double y0, double y1, double t, double out, int openL, int openR) {
    const int sf[6] = { HF_WALL, HF_WALL, HF_WALL, HF_WALL, HF_COPING, out > 0.01 ? HF_SOFFIT : NOFACE };
    const double X0 = x0 - (openL ? out : 0.0), X1 = x1 + (openR ? out : 0.0);
    frame_fin(C, box(C, u, -1, X0, y0, z0 - out, X1, y1, z0 + t, sf));
    frame_fin(C, box(C, u, -1, X0, y0, z1 - t, X1, y1, z1 + out, sf));
    if (openL) frame_fin(C, box(C, u, -1, X0, y0, z0 + t, x0 + t, y1, z1 - t, sf));
    if (openR) frame_fin(C, box(C, u, -1, x1 - t, y0, z0 + t, X1, y1, z1 - t, sf));
}

/* HM9a1: a brutalist block's frame, a section at a time to its own top: the brick's bands and piers (A32), the parapet or the
 * crown's fascia (cantilevered out crownOut, a metre deep), a terraced section's parapets along its terraces, each core's
 * plant room over its lift (the crown's) */
static void frame_brut(Ctx *C, const BLay *L) {
    const HGraph *g = C->g;
    const HBlock *b = &g->bk;
    const HVol *m = L->m;
    const uint32_t decks = home_block_decks(b);
    const int bands = b->finish != BLKF_PANEL;
    for (int u = 0; u < g->nunit; ++u) {
        const double x0 = u == 0 ? m->x0 : fmax(m->x0, g->unit[u].x0), x1 = u == g->nunit - 1 ? m->x1 : fmin(m->x1, g->unit[u].x1);
        if (x1 - x0 < 0.1) continue;
        const int top = b->secS[u];
        /* (HM9a2a: a facet's joined end runs on into its neighbour: no parapet or band across it) */
        const int jL = u == 0 && home_block_joined(b, 0), jR = u == g->nunit - 1 && home_block_joined(b, 1);
        const int openL = (u == 0 && !jL) || (u > 0 && b->secS[u - 1] < top), openR = (u == g->nunit - 1 && !jR) || (u < g->nunit - 1 && b->secS[u + 1] < top);
        for (int k = 1; k < top && bands; ++k) {
            /* (a band a floor: the front's not under a deck; each face's own, buried where a neighbour stands as tall) */
            const double y = L->F[k], h0 = y - 0.5 * BLK_BAND_H, h1 = y + 0.5 * BLK_BAND_H, o = BLK_BAND_OUT, zb = back_z(L, b, k);
            if (!((decks >> k) & 1u)) frame_fin(C, box(C, u, -1, x0 - o, h0, m->z0 - o, x1 + o, h1, m->z0 + 0.05, ALL_WALL));
            frame_fin(C, box(C, u, -1, x0 - o, h0, zb - 0.05, x1 + o, h1, zb + o, ALL_WALL));
            const int nL = u > 0 && b->secS[u - 1] > k, nR = u < g->nunit - 1 && b->secS[u + 1] > k;
            if (!nL && !jL) frame_fin(C, box(C, u, -1, x0 - o, h0, m->z0 - o, x0 + 0.05, h1, zb + o, ALL_WALL));
            if (!nR && !jR) frame_fin(C, box(C, u, -1, x1 - 0.05, h0, m->z0 - o, x1 + o, h1, zb + o, ALL_WALL));
        }
        if (bands)   /* the brick's piers at the bay lines, the back's where it stands straight */
            for (int i = 0; i <= L->nb; ++i) {
                const double x = i == L->nb ? m->x1 : bay_x0(L, b, i);
                if (x < x0 - 0.01 || x > x1 + 0.01 || (x > x1 - 0.01 && u < g->nunit - 1)) continue;
                const double px0 = fmax(m->x0 - BLK_BAND_OUT, x - 0.5 * BLK_PIER_W), px1 = fmin(m->x1 + BLK_BAND_OUT, x + 0.5 * BLK_PIER_W);
                const int tp = i == L->nb ? bay_top(L, b, L->nb - 1) : i == 0 ? bay_top(L, b, 0) : (bay_top(L, b, i) > bay_top(L, b, i - 1) ? bay_top(L, b, i) : bay_top(L, b, i - 1));
                if (!(decks & ~1u)) frame_fin(C, box(C, u, -1, px0, L->F[1] - 0.5 * BLK_BAND_H, m->z0 - BLK_BAND_OUT, px1, L->F[tp], m->z0 + 0.05, ALL_WALL));
                if (b->setback <= 0.0f) frame_fin(C, box(C, u, -1, px0, L->F[1] - 0.5 * BLK_BAND_H, m->z1 - 0.05, px1, L->F[tp], m->z1 + BLK_BAND_OUT, ALL_WALL));
            }
        /* HM9a3: deep fins on a deck slab's back where it has no loggias, at every second bay line inside the section, from under
         * the first floor to just under the parapet's top (the lower bay's beside a step) */
        if (home_block_fins(b))
            for (int i = 2; i < L->nb; i += 2) {
                const double x = bay_x0(L, b, i);
                if (x < x0 + 0.5 || x > x1 - 0.5) continue;
                const int ta = bay_top(L, b, i), tb = bay_top(L, b, i - 1), tp = ta < tb ? ta : tb;
                const int sf[6] = { HF_WALL, HF_WALL, NOFACE, HF_WALL, HF_COPING, HF_CEILING };
                frame_fin(C, box(C, u, -1, x - 0.5 * FIN_T, L->F[1] - 0.3, m->z1 - 0.02, x + 0.5 * FIN_T, L->F[tp] + b->parapet - 0.05, m->z1 + FIN_D, sf));
            }
        /* the parapet */
        const double zt = back_z(L, b, top - 1), yr = L->F[top];
        ring(C, u, x0, m->z0, x1, zt, yr - 0.01, yr + b->parapet, PARAPET_W, 0.0, openL, openR);
        /* a terraced section's terraces: a parapet along each step's edge (its ends where open) */
        if (b->setback > 0.0f)
            for (int k = b->setFrom; k < top; ++k) {
                const double zo = back_z(L, b, k - 1), zi = back_z(L, b, k), y = L->F[k];
                const int sf[6] = { HF_WALL, HF_WALL, HF_WALL, HF_WALL, HF_COPING, NOFACE };
                frame_fin(C, box(C, u, -1, x0, y - 0.01, zo - PARAPET_W, x1, y + 1.05, zo, sf));
                if (openL) frame_fin(C, box(C, u, -1, x0, y - 0.01, zi, x0 + PARAPET_W, y + 1.05, zo - PARAPET_W, sf));
                if (openR) frame_fin(C, box(C, u, -1, x1 - PARAPET_W, y - 0.01, zi, x1, y + 1.05, zo - PARAPET_W, sf));
            }
        /* the lift's overrun (the crown's plant room takes it in) */
        const double cw = home_block_core_w(b), zc = 0.5 * (m->z0 + zt);
        const int sf[6] = { HF_WALL, HF_WALL, HF_WALL, HF_WALL, HF_COPING, NOFACE };
        if (b->tower) {
            /* HM9a2a: A27's service tower over a horseshoe facet's core: the core's width and most of the depth, a storey and a
             * half over the parapet, its roof flat behind a low upstand */
            const double hd = fmax(1.6, 0.5 * (zt - m->z0) - 1.0);
            const int st[6] = { HF_WALL, HF_WALL, HF_WALL, HF_WALL, HF_FLAT, NOFACE };
            bush_fin(C, box(C, u, -1, b->cx[u] - 0.5 * cw - 0.3, yr - 0.01, zc - hd, b->cx[u] + 0.5 * cw + 0.3, yr + BLK_HS_TOWER, zc + hd, st));
            ring(C, u, b->cx[u] - 0.5 * cw - 0.3, zc - hd, b->cx[u] + 0.5 * cw + 0.3, zc + hd, yr + BLK_HS_TOWER - 0.01, yr + BLK_HS_TOWER + 0.45, 0.2, 0.0, 1, 1);
        } else if (!b->crown) frame_fin(C, box(C, u, -1, b->cx[u] - 0.5 * cw + 0.1, yr - 0.01, zc - 1.6, b->cx[u] + 0.5 * cw - 0.1, yr + 2.6, zc + 1.6, sf));
    }
    /* the podium's roof deck: a parapet along its outer edges, front and back, and across its ends */
    if (b->podium) {
        /* (HM9a2a: round its ends, podE past the slab's, the parapet across each end whole) */
        const double y0 = L->F[1] - 0.01, y1 = L->F[1] + 1.05, t = PARAPET_W, zb = m->z1 + b->podB, pe = b->podE;
        const int sf[6] = { HF_WALL, HF_WALL, HF_WALL, HF_WALL, HF_COPING, NOFACE };
        frame_fin(C, box(C, 0, -1, m->x0 - pe, y0, L->zf, m->x1 + pe, y1, L->zf + t, sf));
        frame_fin(C, box(C, g->nunit - 1, -1, m->x0 - pe, y0, zb - t, m->x1 + pe, y1, zb, sf));
        for (int e = 0; e < 2; ++e) {
            const double x = e ? m->x1 + pe - t : m->x0 - pe;
            const int u = e ? g->nunit - 1 : 0;
            if (pe > 0.3) { frame_fin(C, box(C, u, -1, x, y0, L->zf + t, x + t, y1, zb - t, sf)); continue; }
            frame_fin(C, box(C, u, -1, x, y0, L->zf + t, x + t, y1, m->z0, sf));
            frame_fin(C, box(C, u, -1, x, y0, m->z1, x + t, y1, zb - t, sf));
        }
    }
    /* the crown: over each run of sections as tall, a plant room joining their cores' overruns, a slab over it cantilevered
     * crownOut all round; a point's out to its shaft's end, the slab capping the shaft (S6) */
    if (!b->crown) return;
    for (int u0 = 0; u0 < g->nunit;) {
        int u1 = u0 + 1;
        while (u1 < g->nunit && b->secS[u1] == b->secS[u0]) u1++;
        double hx0, hx1, hz0, hz1;
        if (home_block_crown(g, u0, u1, &hx0, &hz0, &hx1, &hz1)) {
            const double yr = L->F[b->secS[u0]];
            const int sf[6] = { HF_WALL, HF_WALL, HF_WALL, HF_WALL, HF_FLAT, NOFACE };
            Solid *p = box(C, u0, -1, hx0, yr - 0.01, hz0, hx1, yr + BLK_CROWN_H, hz1, sf);
            frame_fin(C, p);
            double sx0 = hx0 - b->crownOut, sx1 = hx1 + b->crownOut;
            for (int vi = 1; vi < g->nvol; ++vi) {   /* (over the shaft) */
                const HVol *t = &g->vol[vi];
                if (t->role != HV_WING || t->kind != HWING_SHAFT) continue;
                if (b->shaftEnd) sx1 = fmax(sx1, t->x1 + b->crownOut); else sx0 = fmin(sx0, t->x0 - b->crownOut);
            }
            const int ss[6] = { HF_WALL, HF_WALL, HF_WALL, HF_WALL, HF_COPING, HF_SOFFIT };
            frame_fin(C, box(C, u0, -1, sx0, yr + BLK_CROWN_H - 0.02, hz0 - b->crownOut, sx1, yr + BLK_CROWN_H + 0.45, hz1 + b->crownOut, ss));
        }
        u0 = u1;
    }
}

/* floor bands (render, brick, pebble-dash; the accent's on any), the brick infill's piers, the parapets */
static void add_frame(Ctx *C, const BLay *L) {
    const HGraph *g = C->g;
    const HBlock *b = &g->bk;
    const HVol *m = L->m;
    const uint32_t decks = home_block_decks(b);
    if (b->brut) { frame_brut(C, L); return; }
    const int bands = b->finish != BLKF_PANEL || b->colour == BLKC_BAND;
    for (int vi = 0; vi < g->nvol; ++vi) {
        const HVol *v = &g->vol[vi];
        if (!(vi == 0 || (v->role == HV_WING && v->kind == HWING_ROOM))) continue;
        const int u0 = vi == 0 ? 0 : (v->unit < g->nunit ? v->unit : 0);
        for (int k = 1; k < L->S && bands; ++k) {
            const double y = L->F[k];
            const double h0 = y - 0.5 * BLK_BAND_H, h1 = y + 0.5 * BLK_BAND_H;
            /* a band round the volume's open faces (the front's under a gallery hidden by it: none) */
            for (int f = 0; f < 4; ++f) {
                if (vi == 0 && f == 2 && ((decks >> k) & 1u)) continue;
                if (vi != 0 && f == 2) continue;   /* (an arm's front is the main's back) */
                double x0 = v->x0, x1 = v->x1, z0 = v->z0, z1 = v->z1;
                const double o = BLK_BAND_OUT;
                if (f == 0) { x1 = x0 + 0.05; x0 -= o; z0 -= f == 0 ? 0.0 : 0.0; }
                else if (f == 1) { x0 = x1 - 0.05; x1 += o; }
                else if (f == 2) { z1 = z0 + 0.05; z0 -= o; x0 -= o; x1 += o; }
                else { z0 = z1 - 0.05; z1 += o; x0 -= o; x1 += o; }
                if (f < 2) { z0 -= o; z1 += o; }
                /* the main's back between its arms: cut where an arm meets it */
                if (vi == 0 && f == 3) {
                    if (b->arm[0] > 0.0f) x0 = m->x0 + b->armW;
                    if (b->arm[1] > 0.0f) x1 = m->x1 - b->armW;
                }
                if (x1 - x0 < 0.1) continue;
                Solid *s = box(C, u0, -1, x0, h0, z0, x1, h1, z1, ALL_WALL);
                frame_fin(C, s);
                if (b->colour == BLKC_BAND) { s->wallFin = HW_RENDER; s->wallCol = b->accCol; }
            }
        }
    }
    /* the brick infill's piers: at each bay line front and back, from the first floor's band to the parapet's foot */
    if (b->finish == BLKF_BRICK) {
        for (int i = 0; i <= L->nb; ++i) {
            const double x = i == L->nb ? m->x1 : bay_x0(L, b, i);
            const int u = L->unitOf[i < L->nb ? i : L->nb - 1];
            for (int f = 0; f < 2; ++f) {
                if (f == 0 && (decks & ~1u)) continue;   /* (galleries hide the front's) */
                if (f == 1 && ((b->arm[0] > 0.0f && x < m->x0 + b->armW + 0.2) || (b->arm[1] > 0.0f && x > m->x1 - b->armW - 0.2))) continue;
                const double z0 = f ? m->z1 - 0.05 : m->z0 - BLK_BAND_OUT, z1 = f ? m->z1 + BLK_BAND_OUT : m->z0 + 0.05;
                const double x0 = fmax(m->x0 - BLK_BAND_OUT, x - 0.5 * BLK_PIER_W), x1 = fmin(m->x1 + BLK_BAND_OUT, x + 0.5 * BLK_PIER_W);
                Solid *s = box(C, u, -1, x0, L->F[1] - 0.5 * BLK_BAND_H, z0, x1, L->F[L->S], z1, ALL_WALL);
                frame_fin(C, s);
            }
        }
    }
    /* parapets: round each volume's open edges, the walls' finish (a panel block's its frame's), coped */
    for (int vi = 0; vi < g->nvol; ++vi) {
        const HVol *v = &g->vol[vi];
        if (!(vi == 0 || (v->role == HV_WING && v->kind == HWING_ROOM))) continue;
        const int u0 = vi == 0 ? 0 : (v->unit < g->nunit ? v->unit : 0);
        const double y0 = L->F[L->S], y1 = v->top, t = PARAPET_W;
        for (int f = 0; f < 4; ++f) {
            double x0 = v->x0, x1 = v->x1, z0 = v->z0, z1 = v->z1;
            if (f == 0) x1 = x0 + t; else if (f == 1) x0 = x1 - t; else if (f == 2) z1 = z0 + t; else z0 = z1 - t;
            if (vi != 0 && f == 2) continue;
            if (vi == 0 && f == 3) {
                if (b->arm[0] > 0.0f) x0 = m->x0 + b->armW - t;
                if (b->arm[1] > 0.0f) x1 = m->x1 - b->armW + t;
            }
            if (vi != 0 && f < 2) z0 = m->z1 - t;   /* (an arm's sides run on into the main's back parapet) */
            if (x1 - x0 < 0.05) continue;
            const int sf[6] = { HF_WALL, HF_WALL, HF_WALL, HF_WALL, HF_COPING, NOFACE };
            Solid *s = box(C, u0, vi, x0, y0 - 0.01, z0, x1, y1, z1, sf);
            if (b->finish == BLKF_PANEL) frame_fin(C, s);
        }
    }
    /* the roof's boxes: an overrun over each lift (its stair's head beside it), the plant enclosure on flats */
    for (int u = 0; u < g->nunit; ++u) {
        if (!b->lift && b->access != BLKA_WALKUP) continue;
        const double cw = home_block_core_w(b), zc = 0.5 * (m->z0 + m->z1);
        const double y0 = L->F[L->S] - 0.01, y1 = L->F[L->S] + (b->lift ? 2.6 : 2.3);
        const int sf[6] = { HF_WALL, HF_WALL, HF_WALL, HF_WALL, HF_COPING, NOFACE };
        Solid *s = box(C, u, -1, b->cx[u] - 0.5 * cw + 0.1, y0, zc - 1.6, b->cx[u] + 0.5 * cw - 0.1, y1, zc + 1.6, sf);
        frame_fin(C, s);
    }
    if (b->plant) {
        const double xc = 0.5 * (m->x0 + m->x1), zc = 0.5 * (m->z0 + m->z1), hw = fmin(4.0, 0.25 * (m->x1 - m->x0)), hd = fmin(2.8, 0.3 * (m->z1 - m->z0));
        int u = 0;
        while (u + 1 < g->nunit && xc >= g->unit[u + 1].x0) u++;
        /* (clear of the overruns: between two cores, or off the one) */
        double x = xc;
        for (int q = 0; q < g->nunit; ++q)
            if (fabs(x - b->cx[q]) < 0.5 * home_block_core_w(b) + hw + 0.4) x = b->cx[q] + (x >= b->cx[q] ? 1.0 : -1.0) * (0.5 * home_block_core_w(b) + hw + 0.5);
        if (x - hw > m->x0 + 0.6 && x + hw < m->x1 - 0.6) {
            const int sf[6] = { HF_WALL, HF_WALL, HF_WALL, HF_WALL, HF_COPING, NOFACE };
            Solid *s = box(C, u, -1, x - hw, L->F[L->S] - 0.01, zc - hd, x + hw, L->F[L->S] + 2.2, zc + hd, sf);
            s->wallFin = HW_SIDING; s->wallCol = 5;
        }
    }
}

/* the entrance at each core: a cast canopy on its own frame (S2) or a porch on square columns (B11), a step up to the lobby
 * where the ground floor stands over the forecourt; none where a gallery, a deck or a tower shelters the door */
static void add_entrances(Ctx *C, const BLay *L) {
    const HGraph *g = C->g;
    const HBlock *b = &g->bk;
    const HVol *m = L->m;
    if (b->access == BLKA_TOWER || b->access == BLKA_GALLERY || b->access == BLKA_DIAGONAL) return;   /* (B4: its first flight beside) */
    if (b->brut && b->ground == BLKG_VOID) return;   /* (HM9a1: under the slab on its piers) */
    const double fz = L->zf;   /* (HM9a1: the podium's face) */
    for (int u = 0; u < g->nunit; ++u) {
        const double cw = home_block_core_w(b), x0 = b->cx[u] - 0.5 * cw - 0.4, x1 = b->cx[u] + 0.5 * cw + 0.4;
        const double D = b->entrance == BLKE_PORCH ? b->canopyD + 1.0 : b->canopyD;
        const double z0 = fz - D, top = L->F[0] + fmin(3.3, home_block_storey_h(g, 0) - 0.15);
        const int slab[6] = { HF_WALL, HF_WALL, HF_WALL, NOFACE, HF_FLAT, HF_CEILING };
        Solid *s = box(C, u, -1, x0, top - 0.28, z0, x1, top, fz + 0.02, slab);
        frame_fin(C, s);
        /* columns: S2's two at the front corners, B11's four along the front */
        const int nc = b->entrance == BLKE_PORCH ? 4 : 2;
        const double cs = b->entrance == BLKE_PORCH ? 0.42 : 0.3;
        for (int q = 0; q < nc; ++q) {
            const double cx = x0 + 0.5 * cs + 0.05 + (x1 - x0 - cs - 0.1) * q / (nc - 1);
            Solid *c = box(C, u, -1, cx - 0.5 * cs, 0.0, z0 + 0.05, cx + 0.5 * cs, top - 0.27, z0 + 0.05 + cs, ALL_WALL);
            frame_fin(C, c);
        }
    }
}

/* A lobby door's steps (after HM8a's game test, the user: a door a metre over the pavement on a slope, a block standing at
 * its highest ground): a landing at the threshold F0 before the door, out to 1 m from the face, then risers of 0.175 m at
 * most down to the ground before it, HUnit.fall under the unit's footing (src/city/homes.c measures it 2.2 m out from the
 * door, as the houses' steps), their sides on down 0.9 m below it into the ground (the user: the path falls on past where
 * the fall is measured, and the bottom step stood over it with no sides). axis 1: the face at z = face, out to -z; axis 0: at x = face, out the way sg says. xc, w:
 * the steps' middle along the face and their width. */
static void lobby_steps(Ctx *C, int u, int axis, double face, double sg, double xc, double w, double F0) {
    const double fall = u >= 0 && u < C->g->nunit ? C->g->unit[u].fall : 0.0, total = F0 + fall;
    if (total < 0.06 || w < 0.5) return;
    const int nr = (int)fmax(1.0, ceil(total / 0.175 - 1e-6));
    const double rise = total / nr, LD = nr == 1 ? 0.45 : 1.0, TR = 0.3;
    for (int i = 0; i < nr; ++i) {
        const double d0 = i == 0 ? -0.02 : LD + (i - 1) * TR, d1 = i == 0 ? LD : LD + i * TR, top = F0 - i * rise;
        int sf[6] = { HF_STEP, HF_STEP, HF_STEP, HF_STEP, HF_STEP, NOFACE };
        double x0, x1, z0, z1;
        if (axis == 1) { x0 = xc - 0.5 * w; x1 = xc + 0.5 * w; z0 = face - d1; z1 = face - d0; sf[3] = NOFACE; }
        else if (sg < 0.0) { z0 = xc - 0.5 * w; z1 = xc + 0.5 * w; x0 = face - d1; x1 = face - d0; sf[1] = NOFACE; }
        else { z0 = xc - 0.5 * w; z1 = xc + 0.5 * w; x0 = face + d0; x1 = face + d1; sf[0] = NOFACE; }
        box(C, u, -1, x0, -fall - 0.9, z0, x1, top, z1, sf);
    }
}
static void add_lobby_steps(Ctx *C, const BLay *L) {
    const HGraph *g = C->g;
    const HBlock *b = &g->bk;
    if (b->ground == BLKG_VOID) return;   /* (a void deck's lobbies stand in its open ground storey, on its floor) */
    if (b->access == BLKA_TOWER) {
        /* S1: the closed tower's glazed doors in its sides (add_towers), the tower's floor at its footing */
        for (int vi = 1; vi < g->nvol; ++vi) {
            const HVol *t = &g->vol[vi];
            if (t->role != HV_WING || t->kind != HWING_STAIR) continue;
            const int u = t->unit < g->nunit ? t->unit : 0;
            const double za = t->z0 + TW + 0.35, zb = t->z1 - 0.35;
            lobby_steps(C, u, 0, t->x0, -1.0, 0.5 * (za + zb), fmin(1.6, zb - za), 0.0);
            lobby_steps(C, u, 0, t->x1, 1.0, 0.5 * (za + zb), fmin(1.6, zb - za), 0.0);
        }
        return;
    }
    /* the lobby's screen in each core's stair bay (hs_blocks' front: stair_window HG_STAIR_DOOR), its doors in its middle */
    for (int i = 0; i < L->nb; ++i)
        if (L->core[i] == 1) lobby_steps(C, L->unitOf[i], 1, L->zf, -1.0, bay_x0(L, b, i) + 0.5 * b->bay, b->bay - 0.3, L->F[0]);
        /* HM8c (TODO's "Blocks on slopes"): a shop under the block takes the same steps across its front where the block stands
         * over the pavement before it (the opening's width, its floor the threshold) */
        else if (!L->core[i] && b->ground == BLKG_SHOPS && L->host[i] >= 0)
            lobby_steps(C, L->unitOf[i], 1, L->zf, -1.0, bay_x0(L, b, i) + 0.5 * b->bay, b->bay - 0.5, L->F[0]);
}

/* the void deck: each core's lobby a box in the open ground storey, columns on the bay lines front and back (every other
 * one), set in from the faces */
static void add_void(Ctx *C, const BLay *L) {
    const HGraph *g = C->g;
    const HBlock *b = &g->bk;
    const HVol *m = L->m;
    if (b->ground != BLKG_VOID) return;
    const double top = L->F[1];
    const double FN[2] = { 0.0, -1.0 }, FE[2] = { 1.0, 0.0 };
    for (int u = 0; u < g->nunit; ++u) {
        const double cw = home_block_core_w(b), x0 = b->cx[u] - 0.5 * cw, x1 = b->cx[u] + 0.5 * cw;
        const int sf[6] = { HF_WALL, HF_WALL, HF_WALL, HF_WALL, NOFACE, NOFACE };
        Solid *s = box(C, u, 0, x0, 0.0, m->z0 + 1.2, x1, top + 0.01, m->z1 - 1.2, sf);
        s->kind = SK_BODY;
        frame_fin(C, s);
        stair_window(C, (int)(s - C->s), u, FN, FE, x0 + 0.15, m->z0 + 1.2, cw - 0.3, L->F[0], L->F[0] + fmin(2.9, top - L->F[0] - 0.4), HG_STAIR_DOOR,
                     HSL_LOBBY, L->F[0], top - L->F[0]);
    }
    if (b->brut && b->form == BRF_PILOTIS) {
        /* HM9a1: A8's round piers in two rows, their pitch and the ends cantilevered past them home_block_piers', octagons */
        float xs[32];
        const int np = home_block_piers(g, xs, 32, NULL);
        const double r = 0.5 * b->pierW, inset = fmin(3.0, 0.22 * (m->z1 - m->z0));
        for (int q = 0; q < np && q < 32; ++q) {
            int u = 0;
            while (u + 1 < g->nunit && xs[q] >= g->unit[u + 1].x0) u++;
            for (int f = 0; f < 2; ++f) {
                const double cx = xs[q], cz = f ? m->z1 - inset : m->z0 + inset;
                Solid *c = hs_solid_new(C, u, 0, 0);
                c->kind = SK_BODY;
                bush_fin(C, c);
                for (int a = 0; a < 8; ++a) {
                    const double t = (a + 0.5) * 0.78539816339744831, nx = cos(t), nz = sin(t);
                    hs_plane(c, nx, 0, nz, cx + nx * r, 0, cz + nz * r, HF_WALL);
                }
                hs_plane(c, 0, 1, 0, 0, top + 0.01, 0, NOFACE);
                hs_plane(c, 0, -1, 0, 0, -0.6, 0, NOFACE);
                hs_lift(c, dyu(C, u));
                /* HM9a3 (C4, C5): its head, cast: flaring to PIER_FLARE times over PIER_HEAD_H under a square cap */
                const double R = PIER_FLARE * r, ya = top - PIER_CAP_H - PIER_HEAD_H, yb = top - PIER_CAP_H;
                Solid *f = hs_solid_new(C, u, 0, 0);
                f->kind = SK_BODY;
                frame_fin(C, f);
                const double hl = hypot(PIER_HEAD_H, R - r);
                for (int a = 0; a < 8; ++a) {
                    const double t = (a + 0.5) * 0.78539816339744831, nx = cos(t), nz = sin(t);
                    hs_plane(f, nx * PIER_HEAD_H / hl, -(R - r) / hl, nz * PIER_HEAD_H / hl, cx + nx * r, ya, cz + nz * r, HF_WALL);
                }
                hs_plane(f, 0, 1, 0, 0, yb, 0, NOFACE);
                hs_plane(f, 0, -1, 0, 0, ya, 0, NOFACE);
                hs_lift(f, dyu(C, u));
                const int cf[6] = { HF_WALL, HF_WALL, HF_WALL, HF_WALL, NOFACE, HF_CEILING };
                frame_fin(C, box(C, u, 0, cx - R, yb, cz - R, cx + R, top + 0.01, cz + R, cf));
            }
        }
        return;
    }
    for (int i = 0; i <= L->nb; i += 2) {
        const double x = i == L->nb ? m->x1 - 0.5 * BLK_COLUMN - 0.3 : fmax(m->x0 + 0.5 * BLK_COLUMN + 0.3, bay_x0(L, b, i));
        int inCore = 0;
        for (int u = 0; u < g->nunit; ++u) inCore |= fabs(x - b->cx[u]) < 0.5 * home_block_core_w(b) + 0.4;
        if (inCore) continue;
        const int u = L->unitOf[i < L->nb ? i : L->nb - 1];
        const double cw = b->brut ? BRUT_COLUMN : BLK_COLUMN;   /* (HM9a3: heavier) */
        for (int f = 0; f < 2; ++f) {
            const double z = f ? m->z1 - 0.9 : m->z0 + 0.9;
            Solid *c = box(C, u, 0, x - 0.5 * cw, 0.0, z - 0.5 * cw, x + 0.5 * cw, top + 0.01, z + 0.5 * cw, ALL_WALL);
            bush_fin(C, c);
        }
    }
}

/* galleries and decks along the front: a slab at each floor they serve, a solid upstand along its edge and ends */
static void add_decks(Ctx *C, const BLay *L) {
    const HGraph *g = C->g;
    const HBlock *b = &g->bk;
    const HVol *m = L->m;
    const uint32_t decks = home_block_decks(b);
    if (!decks) return;
    double X0 = m->x0, X1 = m->x1;
    const int towers = home_block_deck_towers(b);
    if (towers) { X0 += b->towerW; X1 -= b->towerW; }
    for (int k = 1; k < L->S; ++k) {
        if (!((decks >> k) & 1u)) continue;
        const double F = L->F[k];
        for (int u = 0; u < g->nunit; ++u) {
            if (b->secS[u] <= k) continue;   /* (HM9a1: a lower wing has no deck this high) */
            const double a = fmax(X0, u == 0 ? X0 : g->unit[u].x0), e = fmin(X1, u == g->nunit - 1 ? X1 : g->unit[u].x1);
            if (e - a < 0.05) continue;
            /* (an end: the block's, or a step down to a lower wing: its upstand across it; HM9a2a: never a facet's joined end,
             * where the deck runs on round the corner into its neighbour's) */
            const int jL = u == 0 && home_block_joined(b, 0), jR = u == g->nunit - 1 && home_block_joined(b, 1);
            const int endL = (u == 0 && !jL) || (u > 0 && b->secS[u - 1] <= k), endR = (u == g->nunit - 1 && !jR) || (u < g->nunit - 1 && b->secS[u + 1] <= k);
            if (b->brut && (endL && (!towers || u > 0) || endR && (!towers || u < g->nunit - 1)))
                for (int s2 = 0; s2 < 2; ++s2) {
                    if (!(s2 ? endR && (!towers || u < g->nunit - 1) : endL && (!towers || u > 0))) continue;
                    const double x = s2 ? e - 0.14 : a;
                    frame_fin(C, box(C, u, -1, x, F - 0.01, m->z0 - b->galW + 0.13, x + 0.14, F + BLK_UPSTAND, m->z0 + 0.02, ALL_WALL));
                }
            const int sl[6] = { endL ? HF_WALL : NOFACE, endR ? HF_WALL : NOFACE, HF_WALL, NOFACE, HF_STEP, HF_CEILING };
            Solid *s = box(C, u, -1, a, F - BLK_SLAB, m->z0 - b->galW, e, F, m->z0 + 0.02, sl);
            frame_fin(C, s);
            /* (HM9a3, B2 and B4: a brutalist's front heavier, a downstand beam under the slab's edge and a drip coping over) */
            const double ut = b->brut ? DECK_FRONT_T : 0.14, zo = m->z0 - b->galW;
            const int up[6] = { endL ? HF_WALL : NOFACE, endR ? HF_WALL : NOFACE, HF_WALL, HF_WALL, b->brut ? NOFACE : HF_COPING, NOFACE };
            Solid *w = box(C, u, -1, a, F - 0.01, zo, e, F + BLK_UPSTAND, zo + ut, up);
            frame_fin(C, w);
            if (b->colour == BLKC_BAND) { w->wallFin = HW_RENDER; w->wallCol = b->accCol; }
            if (b->brut) {
                const int bm[6] = { endL ? HF_WALL : NOFACE, endR ? HF_WALL : NOFACE, HF_WALL, HF_WALL, NOFACE, HF_CEILING };
                frame_fin(C, box(C, u, -1, a, F - BLK_SLAB - DECK_BEAM_H, zo, e, F - BLK_SLAB, zo + ut, bm));
                const double xa = endL ? a - DECK_DRIP : a, xb = endR ? e + DECK_DRIP : e;
                const int cp[6] = { endL ? HF_WALL : NOFACE, endR ? HF_WALL : NOFACE, HF_WALL, HF_WALL, HF_COPING, HF_CEILING };
                frame_fin(C, box(C, u, -1, xa, F + BLK_UPSTAND - 0.08, zo - DECK_DRIP, xb, F + BLK_UPSTAND + 0.06, zo + ut + 0.02, cp));
            }
        }
        /* the ends' upstands (a gallery's open ends; a deck's meet its towers) */
        if (b->access == BLKA_GALLERY)
            for (int e = 0; e < 2; ++e) {
                if (home_block_joined(b, e)) continue;   /* (HM9a2a) */
                const double x = e ? X1 - 0.14 : X0;
                Solid *w = box(C, e ? g->nunit - 1 : 0, -1, x, F - 0.01, m->z0 - b->galW + 0.13, x + 0.14, F + BLK_UPSTAND, m->z0 + 0.02, ALL_WALL);
                frame_fin(C, w);
            }
    }
}

/* ---------------------------------------------------------------------------
 * Stairs: a flight as a sloped prism, landings as slabs
 * ------------------------------------------------------------------------- */

/* A sloped solid along x (ax 0) or z (ax 1) from (a0, y0) to (a1, y1), across c0..c1: its top `up` over the line through
 * them (surface top), its underside a flight's waist under the line; its sides `side`, its ends open. A flight (up 0) or
 * the solid upstand along one (up BLK_UPSTAND). */
static Solid *slope_box(Ctx *C, int u, int ax, double a0, double y0, double a1, double y1, double c0, double c1, double up, int top, int side) {
    Solid *s = hs_solid_new(C, u, -1, 0);
    const double sl = (y1 - y0) / (a1 - a0);
    double n[3] = { 0, 1, 0 };
    if (ax == 0) n[0] = -sl; else n[2] = -sl;
    const double ln = sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
    const double q[3] = { ax == 0 ? a0 : 0.0, y0, ax == 1 ? a0 : 0.0 };
    hs_plane(s, n[0] / ln, n[1] / ln, n[2] / ln, q[0], q[1] + up, q[2], top);
    hs_plane(s, -n[0] / ln, -n[1] / ln, -n[2] / ln, q[0], q[1] - FLIGHT_T * ln, q[2], HF_CEILING);
    const double lo = fmin(a0, a1), hi = fmax(a0, a1);
    if (ax == 0) {
        hs_plane(s, -1, 0, 0, lo, 0, 0, NOFACE); hs_plane(s, 1, 0, 0, hi, 0, 0, NOFACE);
        hs_plane(s, 0, 0, -1, 0, 0, c0, side); hs_plane(s, 0, 0, 1, 0, 0, c1, side);
    } else {
        hs_plane(s, 0, 0, -1, 0, 0, lo, NOFACE); hs_plane(s, 0, 0, 1, 0, 0, hi, NOFACE);
        hs_plane(s, -1, 0, 0, c0, 0, 0, side); hs_plane(s, 1, 0, 0, c1, 0, 0, side);
    }
    hs_plane(s, 0, -1, 0, 0, fmin(y0, y1) - FLIGHT_T * 2.0, 0, NOFACE);
    hs_lift(s, dyu(C, u));
    frame_fin(C, s);
    return s;
}
/* A flight: its waist (the sloped solid, its top along the steps' roots) and a box a step on it, risers about 0.175 m (the user,
 * at HM8a's game test: a sloped slab alone read as a wedge from S1's open sides). The steps share the waist's sides, which it
 * keeps (made first); their backs and bottoms lie in the waist and the next step. open: which of the steps' sides show (1 c0's,
 * 2 c1's); a side in an upstand, a spine wall or against a wall none. */
static Solid *flight(Ctx *C, int u, int ax, double a0, double y0, double a1, double y1, double c0, double c1, int open) {
    Solid *w = slope_box(C, u, ax, a0, y0, a1, y1, c0, c1, 0.0, HF_STEP, HF_WALL);
    const int n = (int)fmax(1.0, floor(fabs(y1 - y0) / 0.175 + 0.5));
    const double up = a1 > a0 ? 1.0 : -1.0;
    for (int j = 0; j < n; ++j) {
        const double sa = a0 + (a1 - a0) * j / n, sb = a0 + (a1 - a0) * (j + 1) / n;
        const double ya = y0 + (y1 - y0) * j / n - 0.05, yb = y0 + (y1 - y0) * (j + 1) / n;
        /* its faces: -x +x -z +z top bottom; the riser looks back down the flight, the back none */
        int sf[6] = { NOFACE, NOFACE, NOFACE, NOFACE, HF_STEP, NOFACE };
        const int c = ax == 0 ? 2 : 0, a = ax == 0 ? 0 : 2;   /* the sides' planes, the run's */
        if (open & 1) sf[c] = HF_WALL;
        if (open & 2) sf[c + 1] = HF_WALL;
        sf[up > 0 ? a : a + 1] = HF_STEP;
        Solid *st = ax == 0 ? box(C, u, -1, fmin(sa, sb), ya, c0, fmax(sa, sb), yb, c1, sf) : box(C, u, -1, c0, ya, fmin(sa, sb), c1, yb, fmax(sa, sb), sf);
        frame_fin(C, st);
    }
    return w;
}
static Solid *landing(Ctx *C, int u, double x0, double z0, double x1, double z1, double y) {
    const int sf[6] = { HF_WALL, HF_WALL, HF_WALL, HF_WALL, HF_STEP, HF_CEILING };
    Solid *s = box(C, u, -1, x0, y - BLK_SLAB, z0, x1, y, z1, sf);
    frame_fin(C, s);
    return s;
}

/* S1: each core's precast tower on the front, closed (the user, at HM8a's game test: no stair built in it): its front wall's
 * tall mouth glazed behind the kit's breeze-block screen, the half landings at that glass (HSL_INTO); its sides glazed a storey
 * at a time over the flights (HSL_ACROSS), the ground storey's a glazed door each side onto its hall (HSL_LOBBY); a roof slab.
 * The panes show the traced stairwell (house.glsl houseStairwell). */
static void add_towers(Ctx *C, const BLay *L) {
    const HGraph *g = C->g;
    const HBlock *b = &g->bk;
    if (b->access != BLKA_TOWER) return;
    for (int vi = 1; vi < g->nvol; ++vi) {
        const HVol *t = &g->vol[vi];
        if (t->role != HV_WING || t->kind != HWING_STAIR) continue;
        const int u = t->unit < g->nunit ? t->unit : 0;
        const double x0 = t->x0, x1 = t->x1, z0 = t->z0, z1 = t->z1, top = t->top;
        const double H0 = L->F[1] - L->F[0], H1 = L->S > 1 ? L->F[2] - L->F[1] : H0;
        /* the walls */
        const int fw[6] = { HF_WALL, HF_WALL, HF_WALL, HF_WALL, HF_COPING, NOFACE };
        Solid *front = box(C, u, vi, x0, 0.0, z0, x1, top, z0 + TW, fw);
        frame_fin(C, front);
        const double FN[2] = { 0.0, -1.0 }, FE[2] = { 1.0, 0.0 };
        stair_window_d(C, (int)(front - C->s), u, FN, FE, x0 + 0.4, z0, x1 - x0 - 0.8, L->F[1] + 0.05, top - 0.9, HG_STAIR, HSL_INTO, L->F[1], H1, TW + 0.02);
        for (int sd = 0; sd < 2; ++sd) {
            const double a = sd ? x1 - TW : x0, e = sd ? x1 : x0 + TW;
            Solid *w = box(C, u, vi, a, 0.0, z0 + TW - 0.01, e, top, z1, fw);
            frame_fin(C, w);
            const int host = (int)(w - C->s);
            const double N[2] = { sd ? 1.0 : -1.0, 0.0 }, E[2] = { 0.0, sd ? 1.0 : -1.0 };
            const double za = z0 + TW + 0.35, zb = z1 - 0.35, ax = sd ? x1 : x0;
            for (int k = 0; k < L->S; ++k) {
                const double F = L->F[k], H = L->F[k + 1] - F;
                if (k == 0) stair_window(C, host, u, N, E, ax, sd ? za : zb, zb - za, 0.03, 2.4, HG_STAIR_DOOR, HSL_LOBBY, 0.0, H0);
                else stair_window(C, host, u, N, E, ax, sd ? za : zb, zb - za, F + 0.95, L->F[k + 1] - 0.25, HG_STAIR, HSL_ACROSS, F, H);
            }
        }
        const int rf[6] = { HF_WALL, HF_WALL, HF_WALL, NOFACE, HF_FLAT, HF_CEILING };
        Solid *roof = box(C, u, vi, x0, top - 0.3, z0, x1, top - 0.02, z1, rf);
        frame_fin(C, roof);
    }
}

/* B9: the decks' end towers, closed concrete with a slit a storey up their fronts */
static void add_deck_towers(Ctx *C, const BLay *L) {
    const HGraph *g = C->g;
    const HBlock *b = &g->bk;
    if (b->access != BLKA_DECK || b->knK > 0.0f) return;   /* (HM9a2b: a ring's are its knuckles) */
    const double FN[2] = { 0.0, -1.0 }, FE[2] = { 1.0, 0.0 };
    for (int vi = 1; vi < g->nvol; ++vi) {
        const HVol *t = &g->vol[vi];
        if (t->role != HV_WING || t->kind != HWING_STAIR) continue;
        const int u = t->unit < g->nunit ? t->unit : 0;
        const int sf[6] = { HF_WALL, HF_WALL, HF_WALL, NOFACE, HF_FLAT, NOFACE };
        Solid *s = box(C, u, vi, t->x0, 0.0, t->z0, t->x1, t->top, t->z1 + 0.02, sf);
        s->kind = SK_BODY;
        bush_fin(C, s);
        const int host = (int)(s - C->s);
        const double xm = 0.5 * (t->x0 + t->x1);
        for (int k = 0; k < L->S && k < t->storeys; ++k) {   /* (HM9a1: an end wing's height) */
            const double F = L->F[k], H = L->F[k + 1] - F;
            if (k == 0) door(C, host, u, FN, FE, xm - 0.6, t->z0, 1.2, F, F + 2.2);
            else stair_window(C, host, u, FN, FE, xm - 0.35, t->z0, 0.7, F + 0.5 * H - 0.6, F + 0.5 * H + 1.1, HG_STAIR, HSL_ACROSS, F, H);
        }
    }
}

/* HM9a2b: a ring's knuckle tower (A13's): closed raw concrete the sides' height and BLK_KN_OVER over, its inner corner the
 * court's at the decks' edge; a door from each deck (this side's on its -x face, the next side's on its -z face) and onto the
 * court at the foot; a slit a storey up each outer face (+x, +z); a coping round its roof */
static void add_knuckle(Ctx *C, const BLay *L) {
    const HGraph *g = C->g;
    const HBlock *b = &g->bk;
    if (b->knK <= 0.0f) return;
    const HVol *m = L->m;
    const uint32_t decks = home_block_decks(b);
    C->offRun = 1;   /* (its faces are past the main's run) */
    for (int vi = 1; vi < g->nvol; ++vi) {
        const HVol *t = &g->vol[vi];
        if (t->role != HV_WING || t->kind != HWING_STAIR) continue;
        const int u = t->unit < g->nunit ? t->unit : 0;
        const int sf[6] = { HF_WALL, HF_WALL, HF_WALL, HF_WALL, HF_FLAT, NOFACE };
        Solid *s = box(C, u, vi, t->x0, 0.0, t->z0, t->x1, t->top, t->z1, sf);
        s->kind = SK_BODY;
        bush_fin(C, s);
        const int host = (int)(s - C->s);
        const double WN[2] = { -1.0, 0.0 }, WE[2] = { 0.0, -1.0 }, FN[2] = { 0.0, -1.0 }, FE[2] = { 1.0, 0.0 };
        const double EN[2] = { 1.0, 0.0 }, EE[2] = { 0.0, 1.0 }, BN[2] = { 0.0, 1.0 }, BE[2] = { -1.0, 0.0 };
        const double gw = m->z0 - t->z0;   /* (the decks' band before the main) */
        for (int k = 0; k < L->S; ++k) {
            const double F = L->F[k], H = L->F[k + 1] - F;
            if (k == 0 || ((decks >> k) & 1u)) {
                const double dw = fmin(1.2, gw - 0.5);
                if (dw >= 0.9) {
                    door(C, host, u, WN, WE, t->x0, m->z0 - 0.25, dw, F, F + 2.2);
                    door(C, host, u, FN, FE, t->x0 + 0.25, t->z0, dw, F, F + 2.2);
                }
            }
            if (k == 0) continue;
            const double zm = 0.5 * (t->z0 + t->z1), xm = 0.5 * (t->x0 + t->x1);
            stair_window(C, host, u, EN, EE, t->x1, zm - 0.35, 0.7, F + 0.5 * H - 0.6, F + 0.5 * H + 1.1, HG_STAIR, HSL_ACROSS, F, H);
            stair_window(C, host, u, BN, BE, xm + 0.35, t->z1, 0.7, F + 0.5 * H - 0.6, F + 0.5 * H + 1.1, HG_STAIR, HSL_ACROSS, F, H);
        }
        /* a fin either side of each outer face's slits, from the first floor to the coping (D6's ribbed shafts) */
        {
            const double zm = 0.5 * (t->z0 + t->z1), xm = 0.5 * (t->x0 + t->x1), fw = 0.35, fo = 0.45, y0 = L->F[1];
            for (int sd = -1; sd <= 1; sd += 2) {
                const double c = 1.05 * sd;
                const int fx[6] = { HF_WALL, HF_WALL, HF_WALL, HF_WALL, HF_COPING, HF_SOFFIT };
                frame_fin(C, box(C, u, -1, t->x1 - 0.02, y0, zm + c - 0.5 * fw, t->x1 + fo, t->top, zm + c + 0.5 * fw, fx));
                frame_fin(C, box(C, u, -1, xm + c - 0.5 * fw, y0, t->z1 - 0.02, xm + c + 0.5 * fw, t->top, t->z1 + fo, fx));
            }
        }
        ring(C, u, t->x0, t->z0, t->x1, t->z1, t->top - 0.01, t->top + 0.45, 0.2, 0.0, 1, 1);
    }
    C->offRun = 0;
}

/* HM8b3: B3's first flight runs on down to the ground (the lowest under its end's section: its unit's fall) at the stair's
 * pitch, its foot out past za towards the front (to 0.1 m in from it, steeper if it must): the foot's z, *yg the ground's y */
static double b3_foot(const HGraph *g, double za, double zmin, double *yg) {
    const int u = g->bk.escEnd ? g->nunit - 1 : 0;
    const double F0 = home_block_floor(g, 0);
    *yg = -(double)g->unit[u].fall;
    if (F0 - *yg < 0.03) { *yg = F0; return za; }
    return fmax(za - (F0 - *yg) / STAIR_PITCH, zmin + 0.1);
}

/* B3 (landings): a dog-leg up the end wall at escEnd, in the bays the main gave up there: two lanes out from the wall, a floor
 * landing and a half landing a storey (the kit's steel rails along them: hs_blocks); a door from each floor's landing */
static void add_end_stair(Ctx *C, const BLay *L) {
    const HGraph *g = C->g;
    const HBlock *b = &g->bk;
    if (b->access != BLKA_LANDINGS) return;
    const HVol *m = L->m;
    const int e = b->escEnd, u = e ? g->nunit - 1 : 0;
    const double wx = e ? m->x1 : m->x0, sg = e ? 1.0 : -1.0;   /* the wall, and out of it */
    const double N[2] = { sg, 0.0 }, E[2] = { 0.0, sg };
    const double zc = 0.5 * (m->z0 + m->z1);
    const double out0 = 0.05;
    for (int k = 0; k < L->S; ++k) {
        const double F = L->F[k], H = L->F[k + 1] - F;
        const double run = 0.5 * H / STAIR_PITCH, za = zc - 0.5 * run, zb = zc + 0.5 * run;
        const double o1 = out0 + b->escW, o2 = o1 + GAP, o3 = o2 + b->escW;
        const double xa = wx + sg * out0, xb = wx + sg * o3;
        if (k > 0) landing(C, u, fmin(xa, xb), za - LAND, fmax(xa, xb), za, F);
        if (k + 1 < L->S) {
            landing(C, u, fmin(xa, xb), zb, fmax(xa, xb), zb + LAND, F + 0.5 * H);
            const double c0 = wx + sg * out0, c1 = wx + sg * o1, d0 = wx + sg * o2, d1 = wx + sg * o3;
            double yf = F, zf = za;
            if (k == 0) zf = b3_foot(g, za, m->z0, &yf);   /* (HM8b3: the first from the ground) */
            flight(C, u, 1, zf, yf, zb, F + 0.5 * H, fmin(c0, c1), fmax(c0, c1), 3);
            flight(C, u, 1, zb, F + 0.5 * H, za, F + H, fmin(d0, d1), fmax(d0, d1), 3);
        }
        if (k > 0) {
            const int host = L->endHost[e][k];
            const double az = e ? za - LAND + 0.1 : za - 0.1;
            door(C, host, u, N, E, wx, az, 0.95, F, F + 2.1);
        }
    }
}

/* the body solid behind x at storey k (the main's front), or -1 */
static int host_at(const BLay *L, const HBlock *b, int k, double x) {
    int i = (int)floor((x - L->m->x0) / b->bay);
    if (i < 0) i = 0;
    if (i >= L->nb) i = L->nb - 1;
    return L->host[k * L->nb + i];
}

/* B4 (diagonal): beside each core a stair zigzagging up the front (home_block_zigzag: its run), two lanes out from the face
 * (home_block_zig_out): a flight a storey between landings at alternate ends, the even storeys' in the lane against the wall,
 * the odd storeys' in the outer one, so a flight leaves each landing beside the one that reached it (snag 2026-12-20: in one
 * lane the next flight started over the last's top steps, the landing a dead end beyond them); solid upstands along each
 * flight's open sides and round the landings, which span both lanes; the flats' doors off each floor's landing */
static void add_zigzag(Ctx *C, const BLay *L) {
    const HGraph *g = C->g;
    const HBlock *b = &g->bk;
    if (b->access != BLKA_DIAGONAL) return;
    const HVol *m = L->m;
    const double FN[2] = { 0.0, -1.0 }, FE[2] = { 1.0, 0.0 };
    const double zb = m->z0 - 0.05, zi = zb - b->escW;     /* the lane against the wall: zi..zb */
    const double zo = zi - BLK_ZIG_GAP, za = zo - b->escW;  /* the outer lane: za..zo, its outer edge at za */
    const double T = 0.14;                                  /* an upstand's thickness */
    for (int u = 0; u < g->nunit; ++u) {
        float xs, xe;
        home_block_zigzag(g, u, &xs, &xe);
        /* (the flights start from the end nearer the core: escEnd 1 runs out to +x) */
        const double near = b->escEnd ? xs : xe, far = b->escEnd ? xe : xs, dir = b->escEnd ? 1.0 : -1.0;
        for (int k = 0; k < L->S; ++k) {
            const double F = L->F[k], H = L->F[k + 1] - F;
            const int even = (k & 1) == 0;
            const double from = even ? near : far;   /* this floor's landing's end */
            const double fsg = even ? dir : -dir;    /* the flight from it runs this way */
            if (k > 0) {
                const double la = fmin(from, from + fsg * LAND), lb = fmax(from, from + fsg * LAND);
                landing(C, u, la, za, lb, m->z0 + 0.02, F);
                Solid *w = box(C, u, -1, la, F - 0.01, za, lb, F + BLK_UPSTAND, za + T, ALL_WALL);
                frame_fin(C, w);
                const double ex = fsg > 0 ? la : lb - T;   /* the end beyond the landing */
                Solid *w2 = box(C, u, -1, ex, F - 0.01, za + T - 0.01, ex + T, F + BLK_UPSTAND, zb, ALL_WALL);
                frame_fin(C, w2);
                const int host = host_at(L, b, k, 0.5 * (la + lb));
                const double dx = 0.5 * (la + lb) - 0.475;
                door(C, host, u, FN, FE, dx, m->z0, 0.95, F, F + 2.1);
            }
            if (k + 1 >= L->S) continue;
            const double a0 = from + fsg * (k > 0 ? LAND : 0.0), a1 = (even ? far : near) - fsg * LAND;
            /* (HM8b3: the first flight from the ground, its unit's fall below the footing, not the ground floor's level) */
            const double y0 = k == 0 ? fmin(F, -(double)g->unit[u].fall) : F;
            if (even) {   /* against the wall: an upstand on its side to the outer lane */
                flight(C, u, 0, a0, y0, a1, F + H, zi + T - 0.01, zb, 0);
                slope_box(C, u, 0, a0, y0, a1, F + H, zi, zi + T, BLK_UPSTAND, HF_COPING, HF_WALL);
            } else {      /* the outer lane: upstands on both sides */
                flight(C, u, 0, a0, y0, a1, F + H, za + T - 0.01, zo - T + 0.01, 0);
                slope_box(C, u, 0, a0, y0, a1, F + H, za, za + T, BLK_UPSTAND, HF_COPING, HF_WALL);
                slope_box(C, u, 0, a0, y0, a1, F + H, zo - T, zo, BLK_UPSTAND, HF_COPING, HF_WALL);
            }
        }
    }
}

/* ---------------------------------------------------------------------------
 * The shell
 * ------------------------------------------------------------------------- */

/* ---------------------------------------------------------------------------
 * HM8b3: the bin stores (HE_BINS sites: home_block.c place_bins). Each on a concrete pad (down into the ground where it falls),
 * its walls by its make (BST_*): Britain's brick store under a slab, its louvred doors the kit's (a lintel over them);
 * Central Europe's concrete pen; Southern Europe's rendered screen; the rendered and bare block pens; South-East Asia's bin centre
 * (a rendered room, a shutter shut, a slab roof); North America's block corral (its gates the kit's). East Asia's steel shelter
 * is the kit's posts and mesh under a sheet roof (the shell's); Latin America's cage the kit's on its pad. Far: the walls' box.
 * ------------------------------------------------------------------------- */

#define BIN_PAD_DOWN 0.8   /* how far a pad runs down into the ground (a store stands at its block's level) */

void hs_bin_room(const HSite *k, double *x1) { *x1 = k->thing == BST_ROOM ? k->x0 + 3.2 : k->x1; }

static void bin_wall_fin(const Ctx *C, const HSite *k, Solid *s) {
    const HGraph *g = C->g;
    const HBlock *b = &g->bk;
    const uint32_t h = hash_combine(g->seed, 0xB1D0u + k->var);
    switch (k->thing) {
    case BST_BRICK:
        s->wallFin = HW_BRICK;
        s->wallCol = b->fin == HW_BRICK ? b->col : (uint8_t)(h % 5u);
        break;
    case BST_PEN: case BST_SHELTER: frame_fin(C, s); break;
    case BST_PEN_BLOCK: case BST_CORRAL: s->wallFin = HW_BLOCK; s->wallCol = (uint8_t)(k->thing == BST_CORRAL ? h % 3u : 0u); break;
    default:   /* rendered: a pale palette entry (the block's accent where it has one) */
        s->wallFin = HW_RENDER;
        s->wallCol = b->colour != BLKC_NONE && (h & 1u) ? b->accCol : (uint8_t)(h % 4u);
        break;
    }
}

static void add_binstores(Ctx *C) {
    const HGraph *g = C->g;
    static const int PADF[6] = { HF_WALL, HF_WALL, HF_WALL, HF_WALL, HF_STEP, NOFACE };
    static const int WALL[6] = { HF_WALL, HF_WALL, HF_WALL, HF_WALL, HF_COPING, NOFACE };
    for (int i = 0; i < g->nsite; ++i) {
        const HSite *k = &g->site[i];
        if (k->kind != HE_BINS) continue;
        const int u = k->unit >= 0 && k->unit < g->nunit ? k->unit : 0;
        float Wf, Df, Hf;
        home_block_bin_size(k->thing, k->n, &Wf, &Df, &Hf);
        const double H = Hf, x0 = k->x0, x1 = k->x1, z0 = k->z0, z1 = k->z1;
        const int mk = k->thing;
        const int masonry = mk != BST_SHELTER && mk != BST_CAGE;
        if (C->lod != HSH_NEAR) {
            if (!masonry) continue;
            double xr;
            hs_bin_room(k, &xr);
            const int sf[6] = { HF_WALL, HF_WALL, HF_WALL, HF_WALL, mk == BST_BRICK || mk == BST_ROOM ? HF_FLAT : HF_COPING, NOFACE };
            Solid *s = box(C, u, -1, x0, -BIN_PAD_DOWN, z0, xr, H, z1, sf);
            bin_wall_fin(C, k, s);
            continue;
        }
        /* the pad: 6 cm over the ground, 10 cm round the store (more in front of an open one) */
        {
            Solid *p = box(C, u, -1, x0 - 0.1, -BIN_PAD_DOWN, z0 - (masonry ? 0.35 : 0.1), x1 + 0.1, 0.06, z1 + 0.1, PADF);
            frame_fin(C, p);
            p->stepFin = HST_CONCRETE;
        }
        if (!masonry) {
            if (mk == BST_SHELTER) {   /* the sheet roof over the posts, falling to the back */
                Solid *r = hs_solid_new(C, u, -1, 0);
                const double fall = 0.18 / (z1 - z0 + 0.3);
                hs_plane(r, 0, 1, fall, x0, H, z0 - 0.15, HF_ROOF);
                hs_plane(r, 0, -1, -fall, x0, H - 0.05, z0 - 0.15, HF_SOFFIT);
                hs_plane(r, -1, 0, 0, x0 - 0.12, 0, 0, HF_FASCIA); hs_plane(r, 1, 0, 0, x1 + 0.12, 0, 0, HF_FASCIA);
                hs_plane(r, 0, 0, -1, 0, 0, z0 - 0.15, HF_FASCIA); hs_plane(r, 0, 0, 1, 0, 0, z1 + 0.15, HF_FASCIA);
                hs_lift(r, dyu(C, u));
                r->roofFin = HRM_METAL; r->roofCol = 0;
            }
            continue;
        }
        double xr;
        hs_bin_room(k, &xr);
        const double t = mk == BST_PEN ? 0.15 : mk == BST_BRICK ? 0.215 : 0.2;
        const double top = mk == BST_BRICK || mk == BST_ROOM ? H : H;
        /* the back and the sides */
        Solid *w;
        w = box(C, u, -1, x0, 0.0, z1 - t, xr, top, z1, WALL); bin_wall_fin(C, k, w);
        w = box(C, u, -1, x0, 0.0, z0, x0 + t, top, z1 - t, WALL); bin_wall_fin(C, k, w);
        w = box(C, u, -1, xr - t, 0.0, z0, xr, top, z1 - t, WALL); bin_wall_fin(C, k, w);
        if (mk == BST_BRICK) {   /* a lintel over the doors */
            w = box(C, u, -1, x0 + t, top - 0.25, z0, xr - t, top, z0 + t, WALL); bin_wall_fin(C, k, w);
        }
        if (mk == BST_ROOM) {   /* its front, a shutter in it (shut) */
            w = box(C, u, -1, x0 + t, 0.0, z0, xr - t, top, z0 + t, WALL); bin_wall_fin(C, k, w);
            w->kind = SK_BODY;
            const double FN[2] = { 0.0, -1.0 }, FE[2] = { 1.0, 0.0 };
            const double sw = fmin(2.2, xr - x0 - 2.0 * t - 0.5);
            const uint32_t aux = hs_opening_aux(sw, 2.1, 1) | HOUSE_SHOP_VACANT << HOUSE_AUX_HOURS;
            hs_opening(C, (int)(w - C->s), u, FN, FE, 0.5 * (x0 + xr) - 0.5 * sw, z0, sw, 0.0, 2.1, 0.1, HF_GARAGE, aux);
        }
        if (mk == BST_BRICK || mk == BST_ROOM) {   /* a slab roof, a little over the walls */
            const int sf[6] = { HF_WALL, HF_WALL, HF_WALL, HF_WALL, HF_FLAT, HF_CEILING };
            Solid *r = box(C, u, -1, x0 - 0.08, top, z0 - 0.12, xr + 0.08, top + 0.14, z1 + 0.06, sf);
            frame_fin(C, r);
        }
    }
}

/* HM9a1: S6's service shaft up a point block's end: blank concrete a storey over the roof, a slit a storey up its outer face
 * (its stair's), a steel door at its foot, a fascia over it as the crown's */
static void add_shaft(Ctx *C, const BLay *L) {
    const HGraph *g = C->g;
    const HBlock *b = &g->bk;
    for (int vi = 1; vi < g->nvol; ++vi) {
        const HVol *t = &g->vol[vi];
        if (t->role != HV_WING || t->kind != HWING_SHAFT || b->form == BRF_RING) continue;   /* (a ring's: add_ring_shafts) */
        const int u = t->unit < g->nunit ? t->unit : 0, e = b->shaftEnd;
        const int sf[6] = { e ? NOFACE : HF_WALL, e ? HF_WALL : NOFACE, HF_WALL, HF_WALL, HF_FLAT, NOFACE };
        /* (into the main's end 2 cm, so no seam shows) */
        Solid *s = box(C, u, vi, t->x0 - (e ? 0.02 : 0.0), 0.0, t->z0, t->x1 + (e ? 0.0 : 0.02), t->top, t->z1, sf);
        s->kind = SK_BODY;
        bush_fin(C, s);
        const int host = (int)(s - C->s);
        const double xo = e ? t->x1 : t->x0, N[2] = { e ? 1.0 : -1.0, 0.0 }, E[2] = { 0.0, e ? 1.0 : -1.0 };
        const double zm = 0.5 * (t->z0 + t->z1);
        /* HM9a3 (S6 as drawn): its outer face a tall mouth from the first floor to under its top, concrete each side, the stair's
         * glass at its back (lit at night as S1's towers'), the kit's star breeze blocks in it (hs_blocks); else a slit a storey */
        const double mw = home_block_shaft_mouth(g, t);
        for (int k = 0; k < L->S; ++k) {
            const double F = L->F[k], H = L->F[k + 1] - F;
            if (k == 0) door(C, host, u, N, E, xo, e ? zm - 0.55 : zm + 0.55, 1.1, F, F + 2.2);
            else if (mw <= 0.0) stair_window(C, host, u, N, E, xo, e ? zm - 0.2 : zm + 0.2, 0.4, F + 0.5 * H - 0.4, F + 0.5 * H + 1.3, HG_STAIR, HSL_ACROSS, F, H);
        }
        if (mw > 0.0 && L->S > 1)
            stair_window_d(C, host, u, N, E, xo, e ? zm - 0.5 * mw : zm + 0.5 * mw, mw, L->F[1] + 0.05, t->top - SHAFT_MOUTH_TOP, HG_STAIR, HSL_ACROSS,
                           L->F[1], L->F[2] - L->F[1], SHAFT_MOUTH_D);
    }
}

/* HM9a2b board: a ring's service shafts (A13's) up its outer face at the cores: blank concrete, open into the main below its
 * parapet and closed over it, a steel door at the foot, a coping round the top */
static void add_ring_shafts(Ctx *C, const BLay *L) {
    const HGraph *g = C->g;
    const HBlock *b = &g->bk;
    if (b->form != BRF_RING || !g->nvol) return;
    const HVol *m = L->m;
    C->offRun = 1;
    for (int vi = 1; vi < g->nvol; ++vi) {
        const HVol *t = &g->vol[vi];
        if (t->role != HV_WING || t->kind != HWING_SHAFT) continue;
        const int u = t->unit < g->nunit ? t->unit : 0;
        const int lo[6] = { HF_WALL, HF_WALL, NOFACE, HF_WALL, NOFACE, NOFACE };
        const int hi[6] = { HF_WALL, HF_WALL, HF_WALL, HF_WALL, HF_FLAT, NOFACE };
        Solid *s = box(C, u, vi, t->x0, 0.0, t->z0 - 0.02, t->x1, m->top, t->z1, lo);
        s->kind = SK_BODY;
        bush_fin(C, s);
        const int host = (int)(s - C->s);
        Solid *h = box(C, u, vi, t->x0, m->top, t->z0 - 0.02, t->x1, t->top, t->z1, hi);
        h->kind = SK_BODY;
        bush_fin(C, h);
        const double BN[2] = { 0.0, 1.0 }, BE[2] = { -1.0, 0.0 }, xm = 0.5 * (t->x0 + t->x1);
        door(C, host, u, BN, BE, xm + 0.55, t->z1, 1.1, L->F[0], L->F[0] + 2.2);
        ring(C, u, t->x0, t->z0 - 0.02, t->x1, t->z1, t->top - 0.01, t->top + 0.3, 0.15, 0.0, 1, 1);
    }
    C->offRun = 0;
}

/* HM9b1: Trellick's service tower, its bridges and its crown (A1, D1, D2, B10; the plan's "HM9b1"). The tower bush-hammered,
 * the slab's height and BLK_SVC_TOP over its roof deck: two columns of stair slits on its front and back, staggered half a
 * storey (D2's), one up its outer face under the crown, the stair traced behind; its foot the block's main entrance (the lift
 * lobby glazed on the front, a canopy, steps). A closed bridge at every corridor storey from the end wall to the tower's inner
 * face (B10: a deep beam under, a window band each side, lit as a hall). The crown (the boiler house) off its outer face: a
 * closed base, a glazed room with concrete mullions (lit as a hall), a slab proud over it; a coping round the tower's top. */
#define SVC_SLIT_W  0.32
#define SVC_SLIT_H  1.15
static void svc_slits(Ctx *C, int host, int u, const double N[2], const double E[2], double ax, double az, const double *ys, const double *hs,
                      int ny, double half) {
    for (int q = 0; q < ny; ++q) {
        const double F = ys[q], H = hs[q], y0 = F + half * H + 0.5 * (0.5 * H - SVC_SLIT_H);
        stair_window(C, host, u, N, E, ax, az, SVC_SLIT_W, y0, y0 + SVC_SLIT_H, HG_STAIR, HSL_ACROSS, F, H);
    }
}
/* HM9b1: the bridges, closed boxes at the corridor storeys from the main's end wall (e's) to the tower: its inner face at the
 * bridge's front edge xf and back edge xb (a flat face's: both its x; HM9b2: a round shaft's chord at each), the box on to xd
 * (into the shaft); a window band each side, 0.4 m clear of each end */
static void svc_bridges(Ctx *C, const BLay *L, int u, int e, double xf, double xb, double xd) {
    const HVol *m = L->m;
    const uint32_t corr = home_block_corridors(&C->g->bk);
    const double FN[2] = { 0.0, -1.0 }, FE[2] = { 1.0, 0.0 }, BN[2] = { 0.0, 1.0 }, BE[2] = { -1.0, 0.0 };
    const double xe = e ? m->x1 : m->x0;   /* (the main's end wall) */
    const double bz0 = m->z0 + BLK_SVC_CORR - 0.5 * BLK_SVC_BRIDGE_W, bz1 = bz0 + BLK_SVC_BRIDGE_W;
    const double ba = fmin(xe, xd) - 0.02, bb = fmax(xe, xd) + 0.02;
    const double fa = fmin(xe, xf), fb = fmax(xe, xf), ka = fmin(xe, xb), kb = fmax(xe, xb);
    for (int k = 2; k < L->S; ++k) {
        if (!(corr >> k & 1u)) continue;
        const double F = L->F[k], y0 = F - 0.45, y1 = L->F[k + 1] + 0.1;
        const int bs[6] = { NOFACE, NOFACE, HF_WALL, HF_WALL, HF_FLAT, HF_SOFFIT };
        Solid *br = box(C, u, -1, ba, y0, bz0, bb, y1, bz1, bs);
        br->kind = SK_BODY;
        bush_fin(C, br);
        const int bh_ = (int)(br - C->s);
        const double wf = fb - fa - 0.8, wk = kb - ka - 0.8;
        if (wf >= 0.8) stair_window(C, bh_, u, FN, FE, fa + 0.4, bz0, wf, F + 0.9, F + 2.2, HG_STAIR, HSL_LIFT, -1.0, L->F[k + 1] - F);
        if (wk >= 0.8) stair_window(C, bh_, u, BN, BE, kb - 0.4, bz1, wk, F + 0.9, F + 2.2, HG_STAIR, HSL_LIFT, -1.0, L->F[k + 1] - F);
    }
}

/* HM9b2: an N-sided prism round (cx, cz), facets facing +x first and on round by +z (N a multiple of 4: facets face +-x, +-z),
 * its apothem a0 at y0 and a1 at y1 (a frustum where they differ); its sides', top's and foot's surfaces */
#define GX_N    20
static Solid *prism_n(Ctx *C, int u, int vol, double cx, double cz, double a0, double a1, double y0, double y1, int N, int side, int top, int bot) {
    Solid *s = hs_solid_new(C, u, vol, 0);
    const double h = y1 - y0, l = hypot(h, a0 - a1);
    for (int k = 0; k < N; ++k) {
        const double t = 2.0 * 3.14159265358979323846 * k / N, nx = cos(t), nz = sin(t);
        hs_plane(s, nx * h / l, (a0 - a1) / l, nz * h / l, cx + nx * a0, y0, cz + nz * a0, side);
    }
    hs_plane(s, 0, 1, 0, 0, y1, 0, top);
    hs_plane(s, 0, -1, 0, 0, y0, 0, bot);
    hs_lift(s, dyu(C, u));
    return s;
}
/* HM9b2: a porthole (round, d across, its foot at y0) in host's facet facing m, from ax along e; the stair traced behind */
#define GX_PORT 0.62
static void porthole(Ctx *C, int host, int u, const double m[2], const double e[2], double ax, double az, double y0, double fl, double sh) {
    if (host < 0) return;
    const uint32_t hc = (uint32_t)fmax(0.0, fmin(31.0, (sh - 2.6) / 0.06 + 0.5));
    const int o = hs_opening_round(C, host, u, m, e, ax, az, GX_PORT, y0, 0.2, HF_GLASS, hs_opening_aux(GX_PORT, GX_PORT, HG_STAIR) | hc << HOUSE_AUX_STAIRH);
    const uint32_t off = (uint32_t)fmax(0.0, fmin(30.0, (y0 - fl) / 0.05 + 0.5));
    if (o >= 0) C->s[o].stair = (uint8_t)(HOUSE_STAIR_SET | (uint32_t)HSL_ACROSS << HOUSE_STAIR_LAYOUT | off);
}
/* HM9b2: Genex's tower (D6; the plan's "HM9b2"): its round shaft a stack of GX_N-sided bands two a storey (the lifts it was
 * cast in), each GX_RIB wider at its foot; a column of portholes in its front and back facets staggered half a storey, one
 * in its outer facet under the drum, the stair traced behind; a porch at its foot (the lift lobby glazed across its front, a
 * canopy, steps); the bridges into it; the drum round it at Trellick's crown's levels (a closed frustum flaring out, a glazed
 * band a pane a facet, lit as a hall, a slab over), the shaft's stub over it capped. Bush-hammered as Trellick's tower. */
#define GX_RIB 0.06
static void add_genex(Ctx *C, const BLay *L, int vi) {
    const HGraph *g = C->g;
    const HBlock *b = &g->bk;
    const HVol *t = &g->vol[vi];
    const int u = t->unit < g->nunit ? t->unit : 0, e = b->svcEnd;
    const double so = e ? 1.0 : -1.0;
    const double xc = 0.5 * (t->x0 + t->x1), zc = 0.5 * (t->z0 + t->z1), rr = 0.5 * (t->x1 - t->x0), r = rr - GX_RIB;
    const double roof = L->F[L->S], cy0 = roof + BLK_SVC_CROWN_Y, cy1 = cy0 + 1.4, cy2 = cy1 + 3.0, cy3 = cy2 + 0.5;
    const double Rd = rr + b->svcOut;
    /* the bands: the storeys' halves (the ground storey's from the foot), on at the storey height to the top */
    enum { GX_MAXB = 2 * (BLK_MAX_STOREYS + 8) + 2 };
    double yb[GX_MAXB + 1], fl[GX_MAXB], sh[GX_MAXB];   /* (each band's foot; its storey's floor and height) */
    int nb = 0, half[GX_MAXB];
    yb[0] = 0.0; fl[0] = L->F[0]; sh[0] = L->F[1] - L->F[0]; half[0] = 0; nb = 1;   /* (the ground storey one band: the door's) */
    for (int k = 1; k < L->S; ++k)
        for (int q = 0; q < 2; ++q) { yb[nb] = q ? 0.5 * (L->F[k] + L->F[k + 1]) : L->F[k]; fl[nb] = L->F[k]; sh[nb] = L->F[k + 1] - L->F[k]; half[nb++] = q; }
    for (double y = roof; y + 0.5 * g->storeyH < t->top - 0.7 && nb < GX_MAXB - 1; y += g->storeyH)
        for (int q = 0; q < 2 && nb < GX_MAXB - 1; ++q) {
            yb[nb] = y + 0.5 * q * g->storeyH; fl[nb] = y; sh[nb] = g->storeyH; half[nb++] = q;
            if (y + 0.5 * (q + 1) * g->storeyH >= t->top - 0.7) break;
        }
    yb[nb] = t->top;
    int band[GX_MAXB];
    for (int i = 0; i < nb; ++i) {
        /* (its foot faced: the ledge over the band below, GX_RIB proud of that band's head) */
        Solid *s = prism_n(C, u, i == 0 ? vi : -1, xc, zc, rr, r, yb[i] - (i == 0 ? 0.6 : 0.0), yb[i + 1], GX_N, HF_WALL, i + 1 == nb ? HF_FLAT : NOFACE, i ? HF_WALL : NOFACE);
        s->kind = SK_BODY;
        bush_fin(C, s);
        band[i] = (int)(s - C->s);
    }
    /* the portholes: in the band at each storey's half (front at its first, back its second: D2's stagger), the outer face's
     * at each first half under the drum; centred in the band */
    const double FN[2] = { 0.0, -1.0 }, FE[2] = { 1.0, 0.0 }, BN[2] = { 0.0, 1.0 }, BE[2] = { -1.0, 0.0 };
    const double ON[2] = { so, 0.0 }, OE[2] = { 0.0, so };
    for (int i = 1; i < nb; ++i) {   /* (from storey 1: the porch at the foot) */
        const double y0 = yb[i], y1 = yb[i + 1], h = y1 - y0, py = y0 + 0.5 * (h - GX_PORT);
        if (h < GX_PORT + 0.3 || (y1 > cy0 - 0.2 && y0 < cy3 + 0.2)) continue;   /* (none behind the drum) */
        if (!half[i]) porthole(C, band[i], u, FN, FE, xc - 0.5 * GX_PORT, zc - rr, py, fl[i], sh[i]);
        else          porthole(C, band[i], u, BN, BE, xc + 0.5 * GX_PORT, zc + rr, py, fl[i], sh[i]);
        if (!half[i] && y1 < cy0 - 0.3) porthole(C, band[i], u, ON, OE, xc + so * rr, zc - so * 0.5 * GX_PORT, py, fl[i], sh[i]);
    }
    /* the porch: flat-fronted, from the shaft's front facet out pd, the lift lobby glazed across it, a canopy, steps */
    const double pd = home_block_svc_porch(b, t->z0);
    {
        const double F0 = L->F[0], H0 = L->F[1] - F0, top = F0 + fmin(3.2, H0 - 0.1), hw = 0.5 * BLK_SVC_PORCH_W;
        const double zp = t->z0 - pd, w = BLK_SVC_PORCH_W - 0.8;
        int host = band[0];
        if (pd > 0.0) {
            const int ps[6] = { HF_WALL, HF_WALL, HF_WALL, NOFACE, HF_FLAT, NOFACE };
            Solid *p = box(C, u, -1, xc - hw, -0.6, zp, xc + hw, top + 0.4, zc, ps);
            p->kind = SK_BODY;
            bush_fin(C, p);
            host = (int)(p - C->s);
        }
        /* (no porch: a narrower door in the front facet) */
        const double dw = pd > 0.0 ? w : 0.9;
        stair_window(C, host, u, FN, FE, xc - 0.5 * dw, zp, dw, F0 + 0.03, F0 + fmin(2.8, H0 - 0.3), HG_STAIR_DOOR, HSL_LIFT, F0, H0);
        const int cs[6] = { HF_WALL, HF_WALL, HF_WALL, NOFACE, HF_FLAT, HF_CEILING };
        frame_fin(C, box(C, u, -1, xc - 0.5 * dw - 0.6, top - 0.3, zp - 1.6, xc + 0.5 * dw + 0.6, top, zp + 0.02, cs));
        lobby_steps(C, u, 1, zp, -1.0, xc, dw, F0);
    }
    /* the bridges: into the shaft, each face's window band to the circle's chord at its edge */
    {
        const HVol *m = L->m;
        const double bz0 = m->z0 + BLK_SVC_CORR - 0.5 * BLK_SVC_BRIDGE_W, bz1 = bz0 + BLK_SVC_BRIDGE_W;
        const double c0 = sqrt(fmax(0.0, rr * rr - (bz0 - zc) * (bz0 - zc))), c1 = sqrt(fmax(0.0, rr * rr - (bz1 - zc) * (bz1 - zc)));
        svc_bridges(C, L, u, e, xc - so * c0, xc - so * c1, xc - so * (fmin(c0, c1) - 0.15));
    }
    /* the drum: a closed frustum flaring from the shaft to the drum, the glazed band, the slab over (0.15 proud, coped) */
    {
        Solid *f = prism_n(C, u, -1, xc, zc, r, Rd, cy0, cy1, GX_N, HF_WALL, NOFACE, NOFACE);
        bush_fin(C, f);
        Solid *gr = prism_n(C, u, -1, xc, zc, Rd, Rd, cy1 - 0.01, cy2 + 0.01, GX_N, HF_WALL, NOFACE, NOFACE);
        frame_fin(C, gr);
        const int gh = (int)(gr - C->s);
        const double hw = Rd * tan(3.14159265358979323846 / GX_N), pw = 2.0 * (hw - 0.2);
        for (int k = 0; k < GX_N && pw >= 0.6; ++k) {
            const double a = 2.0 * 3.14159265358979323846 * k / GX_N, nx = cos(a), nz = sin(a);
            const double M[2] = { nx, nz }, E[2] = { -nz, nx };
            const double px = xc + nx * Rd - E[0] * 0.5 * pw, pz = zc + nz * Rd - E[1] * 0.5 * pw;
            stair_window(C, gh, u, M, E, px, pz, pw, cy1 + 0.25, cy2 - 0.2, HG_STAIR, HSL_LIFT, -1.0, cy2 - cy1);
        }
        frame_fin(C, prism_n(C, u, -1, xc, zc, Rd + 0.15, Rd + 0.15, cy2, cy3, GX_N, HF_WALL, HF_COPING, HF_SOFFIT));
    }
    /* the stub's cap */
    frame_fin(C, prism_n(C, u, -1, xc, zc, r + 0.12, r + 0.12, t->top - 0.01, t->top + 0.35, GX_N, HF_WALL, HF_COPING, HF_SOFFIT));
}

static void add_service(Ctx *C, const BLay *L) {
    const HGraph *g = C->g;
    const HBlock *b = &g->bk;
    if (b->svcK <= 0.0f) return;
    const double FN[2] = { 0.0, -1.0 }, FE[2] = { 1.0, 0.0 }, BN[2] = { 0.0, 1.0 }, BE[2] = { -1.0, 0.0 };
    for (int vi = 1; vi < g->nvol; ++vi) {
        const HVol *t = &g->vol[vi];
        if (t->role != HV_WING || t->kind != HWING_SERVICE) continue;
        if (b->svcGenex) { add_genex(C, L, vi); continue; }   /* HM9b2 */
        const int u = t->unit < g->nunit ? t->unit : 0, e = b->svcEnd;
        const double xo = e ? t->x1 : t->x0, xi = e ? t->x0 : t->x1, so = e ? 1.0 : -1.0;   /* (its outer face, inner, outward) */
        const double xm = 0.5 * (t->x0 + t->x1), zm = 0.5 * (t->z0 + t->z1);
        const double roof = L->F[L->S], cy0 = roof + BLK_SVC_CROWN_Y, cy1 = cy0 + 1.4, cy2 = cy1 + 3.0, cy3 = cy2 + 0.5;
        const int sf[6] = { HF_WALL, HF_WALL, HF_WALL, HF_WALL, HF_FLAT, NOFACE };
        Solid *s = box(C, u, vi, t->x0, 0.0, t->z0, t->x1, t->top, t->z1, sf);
        s->kind = SK_BODY;
        bush_fin(C, s);
        const int host = (int)(s - C->s);
        /* the stair's storeys: the slab's, then on at its storey height up to under the tower's top */
        double ys[BLK_MAX_STOREYS + 8], hs[BLK_MAX_STOREYS + 8];
        int ny = 0;
        for (int k = 1; k < L->S && ny < BLK_MAX_STOREYS + 8; ++k) { ys[ny] = L->F[k]; hs[ny++] = L->F[k + 1] - L->F[k]; }
        for (double y = roof; y + g->storeyH < t->top - 0.6 && ny < BLK_MAX_STOREYS + 8; y += g->storeyH) { ys[ny] = y; hs[ny++] = g->storeyH; }
        const double sx = fmin(1.3, 0.5 * (t->x1 - t->x0) - 0.9);
        svc_slits(C, host, u, FN, FE, xm - sx - 0.5 * SVC_SLIT_W, t->z0, ys, hs, ny, 0.0);
        svc_slits(C, host, u, FN, FE, xm + sx - 0.5 * SVC_SLIT_W, t->z0, ys, hs, ny, 0.5);
        svc_slits(C, host, u, BN, BE, xm + sx + 0.5 * SVC_SLIT_W, t->z1, ys, hs, ny, 0.0);
        svc_slits(C, host, u, BN, BE, xm - sx + 0.5 * SVC_SLIT_W, t->z1, ys, hs, ny, 0.5);
        {   /* the outer face's column, under the crown */
            int nk = 0;
            while (nk < ny && ys[nk] + hs[nk] < cy0 - 0.3) nk++;
            const double ON[2] = { so, 0.0 }, OE[2] = { 0.0, so };
            svc_slits(C, host, u, ON, OE, xo, e ? zm - 0.5 * SVC_SLIT_W : zm + 0.5 * SVC_SLIT_W, ys, hs, nk, 0.25);
        }
        /* the entrance: the lift lobby glazed across the front, a canopy over it, steps where the floor stands over the path */
        {
            const double F0 = L->F[0], H0 = L->F[1] - F0, w = fmin(2.6, t->x1 - t->x0 - 2.0);
            stair_window(C, host, u, FN, FE, xm - 0.5 * w, t->z0, w, F0 + 0.03, F0 + fmin(2.8, H0 - 0.3), HG_STAIR_DOOR, HSL_LIFT, F0, H0);
            const double top = F0 + fmin(3.2, H0 - 0.1);
            const int cs[6] = { HF_WALL, HF_WALL, HF_WALL, NOFACE, HF_FLAT, HF_CEILING };
            frame_fin(C, box(C, u, -1, xm - 0.5 * w - 0.6, top - 0.3, t->z0 - 1.8, xm + 0.5 * w + 0.6, top, t->z0 + 0.02, cs));
            lobby_steps(C, u, 1, t->z0, -1.0, xm, w, F0);
        }
        svc_bridges(C, L, u, e, xi, xi, xi);
        /* the crown: off the outer face, the tower's width and 0.3 m either side */
        {
            const double c0 = e ? xo - 0.02 : xo - b->svcOut, c1 = e ? xo + b->svcOut : xo + 0.02, z0 = t->z0 - 0.3, z1 = t->z1 + 0.3;
            const int bs[6] = { e ? NOFACE : HF_WALL, e ? HF_WALL : NOFACE, HF_WALL, HF_WALL, NOFACE, HF_SOFFIT };
            bush_fin(C, box(C, u, -1, c0, cy0, z0, c1, cy1, z1, bs));
            const int gs[6] = { e ? NOFACE : HF_WALL, e ? HF_WALL : NOFACE, HF_WALL, HF_WALL, NOFACE, NOFACE };
            Solid *gr = box(C, u, -1, c0, cy1 - 0.01, z0, c1, cy2 + 0.01, z1, gs);
            frame_fin(C, gr);
            const int gh = (int)(gr - C->s);
            /* the glass a pane a 1.2 m bay, concrete mullions between (the room's walls), on its three outer faces */
            const double ON[2] = { so, 0.0 }, OE[2] = { 0.0, so }, H = cy2 - cy1;
            const int np = (int)fmax(1.0, floor((z1 - z0 - 0.3) / 1.35));
            const double pw = (z1 - z0 - 0.3) / np;
            for (int q = 0; q < np; ++q) {
                const double za = e ? z0 + 0.15 + q * pw + 0.1 : z1 - 0.15 - q * pw - 0.1;
                stair_window(C, gh, u, ON, OE, e ? c1 : c0, za, pw - 0.2, cy1 + 0.25, cy2 - 0.2, HG_STAIR, HSL_LIFT, -1.0, H);
            }
            const double ow = fabs(c1 - c0) - 0.02, ax0 = e ? xo + 0.15 : xo - ow + 0.15;
            const int ns = (int)fmax(1.0, floor((ow - 0.3) / 1.35));
            const double sw = (ow - 0.3) / ns;
            for (int q = 0; q < ns; ++q) {
                stair_window(C, gh, u, FN, FE, ax0 + q * sw + 0.1, z0, sw - 0.2, cy1 + 0.25, cy2 - 0.2, HG_STAIR, HSL_LIFT, -1.0, H);
                stair_window(C, gh, u, BN, BE, ax0 + (q + 1) * sw - 0.1, z1, sw - 0.2, cy1 + 0.25, cy2 - 0.2, HG_STAIR, HSL_LIFT, -1.0, H);
            }
            const int ss[6] = { HF_WALL, HF_WALL, HF_WALL, HF_WALL, HF_COPING, HF_SOFFIT };
            frame_fin(C, box(C, u, -1, e ? xo - 0.02 : c0 - 0.15, cy2, z0 - 0.15, e ? c1 + 0.15 : xo + 0.02, cy3, z1 + 0.15, ss));
        }
        ring(C, u, t->x0, t->z0, t->x1, t->z1, t->top - 0.01, t->top + 0.45, 0.2, 0.0, 1, 1);
    }
}

/* HM9a2a: a facet's joined ends (the plan's "HM9a2a"). Each joined end's mitre is the plane through its long face's corner on
 * the bisector of the chain's angle there, which the neighbour's shares. A solid that ends at a joined end (its end plane, +-x,
 * within a band's reach of the main's end) ends on the mitre instead, so bodies, bands, piers, galleries, parapets and roofs
 * turn the corner and meet the neighbour's; any other solid crossing the mitre is cut by it (faceless: what crosses is the
 * neighbour's as well, or nothing), and one wholly past it is left empty. */
static void mitre_solids(Ctx *C) {
    const HGraph *g = C->g;
    const HBlock *b = &g->bk;
    if (!b->facet || !g->nvol) return;
    const HVol *m = &g->vol[0];
    const double zp = b->mitBack ? m->z1 : m->z0;
    for (int e = 0; e < 2; ++e) {
        if (!home_block_joined(b, e) || (b->butt >> e & 1u)) continue;   /* (HM9a2b: a butted end needs none) */
        const double sx = e ? 1.0 : -1.0, X = e ? m->x1 : m->x0, t = b->mit[e], l = sqrt(1.0 + t * t);
        /* sx (x - X) + t c(z) <= 0, c the depth in from the long face */
        const double n[3] = { sx / l, 0.0, (b->mitBack ? -t : t) / l };
        const double d = n[0] * X + n[2] * zp;
        for (int i = 0; i < C->ns; ++i) {
            Solid *s = &C->s[i];
            int swapped = 0;
            for (int p = 0; p < s->np; ++p) {
                SPlane *P = &s->pl[p];
                if (fabs(P->n[0] - sx) > 1e-6 || fabs(P->n[1]) > 1e-6 || fabs(P->n[2]) > 1e-6) continue;
                const double past = P->d - sx * X;   /* (how far past the end the plane stands) */
                if (past < -0.03 || past > 0.12) continue;
                P->n[0] = n[0]; P->n[1] = 0.0; P->n[2] = n[2]; P->d = d;
                swapped = 1;
            }
            if (swapped) continue;
            hs_solid_bounds(s);
            if (!s->live) continue;
            double hi = -1e30;
            for (int c = 0; c < 4; ++c) hi = fmax(hi, n[0] * (c & 1 ? s->mx[0] : s->mn[0]) + n[2] * (c & 2 ? s->mx[2] : s->mn[2]) - d);
            if (hi <= 1e-4 || s->np >= MAXP) continue;
            SPlane *P = &s->pl[s->np];
            P->n[0] = n[0]; P->n[1] = 0.0; P->n[2] = n[2]; P->d = d;
            s->surf[s->np] = NOFACE; s->noWin[s->np] = 1;
            s->np++;
        }
    }
}

void hs_shell_block(Ctx *C) {
    const HGraph *g = C->g;
    if (!g->nvol) return;
    if (C->lod != HSH_NEAR) { far_block(C); add_binstores(C); mitre_solids(C); return; }
    BLay L;
    memset(&L, 0, sizeof(L));
    for (int e = 0; e < 2; ++e) for (int k = 0; k <= BLK_MAX_STOREYS; ++k) L.endHost[e][k] = -1;
    lay_bays(C, &L);
    add_bodies(C, &L);
    add_void(C, &L);
    add_arms(C, &L);
    add_frame(C, &L);
    add_decks(C, &L);
    add_entrances(C, &L);
    add_lobby_steps(C, &L);
    add_towers(C, &L);
    add_deck_towers(C, &L);
    add_knuckle(C, &L);     /* HM9a2b */
    add_shaft(C, &L);       /* HM9a1 */
    add_ring_shafts(C, &L); /* HM9a2b board */
    add_service(C, &L);     /* HM9b1 */
    add_end_stair(C, &L);
    add_zigzag(C, &L);
    add_balconies(C, &L);   /* HM8b1 */
    add_binstores(C);       /* HM8b3 */
    /* the openings last, once every solid knows its bounds */
    add_faces(C, &L);
    mitre_solids(C);   /* HM9a2a */
    free(L.unitOf); free(L.core); free(L.host); free(L.hostB); free(L.balcBay[0]); free(L.balcBay[1]);
}

/* ---------------------------------------------------------------------------
 * The dressing (HM8a's: the rest is HM8b's)
 * ------------------------------------------------------------------------- */

/* HM8b1: a railing of kind rail from (x, y, z) along (dx, dz), len long, its height scaled by hs (C6's over its upstand) */
static void balc_rail(DC *d, int rail, double x, double y, double z, double dx, double dz, double len, double hs) {
    if (len < 0.15) return;
    const double p[3] = { x, y, z }, dir[3] = { dx, 0.0, dz };
    hc_push_along(d, p, dir);
    if (hs != 1.0) pm_scale(d->pm, 1.0f, (float)hs, 1.0f);
    if (rail == HBL_IRON || rail == HBL_ORNATE) hk_rail(d->pm, rail == HBL_ORNATE, (float)len, 1);
    else {
        /* (a tube rail in 2 m lengths: a block has hundreds of metres of it) */
        hk_run(d->pm, PMK_R_RAIL, (float)len, 2.0f);
        /* (its end post 5 mm past the rail's end, so the rails' ends are inside it, not in its face) */
        pm_push(d->pm); pm_translate(d->pm, (float)len - 0.015f, 0.0f, 0.0f); pm_scale(d->pm, 0.5f, HR_RAIL_H, 0.5f); pm_place(d->pm, PMK_R_FRAME_POST); pm_pop(d->pm);
    }
    hc_pop(d);
}

/* HM8b3: a stair's balustrade along a..b (the rows' frame, before the unit's lift dy): its foot 0.15 m under the line, the
 * handrail 1.0 m over it; the kit's rail module sheared, not turned, so its posts and balusters stand upright and its rails
 * follow the pitch; a post at a (the module's), and at b if cap (else the next run's first post ends it) */
#define STAIR_RAIL_FOOT 0.15
static void stair_rail(DC *d, double dy, const double a[3], const double b[3], int cap) {
    double h[3] = { b[0] - a[0], 0.0, b[2] - a[2] };
    const double L = hypot(h[0], h[2]);
    if (L < 0.12) return;
    h[0] /= L; h[2] /= L;
    const double p[3] = { a[0], a[1] + dy - STAIR_RAIL_FOOT, a[2] };
    hc_push_along(d, p, h);
    const float o[3] = { 0.0f, 0.0f, 0.0f }, ex[3] = { 1.0f, (float)((b[1] - a[1]) / L), 0.0f };
    const float ey[3] = { 0.0f, (float)((1.0 + STAIR_RAIL_FOOT) / HR_RAIL_H), 0.0f }, ez[3] = { 0.0f, 0.0f, 1.0f };
    pm_frame(d->pm, o, ex, ey, ez);
    const int n = L > 0.6 ? (int)floor(L + 0.5) : 1;
    const float seg = (float)L / (float)(n > 0 ? n : 1);
    for (int k = 0; k < n; ++k) {
        pm_push(d->pm); pm_translate(d->pm, seg * (float)k, 0.0f, 0.0f); pm_scale(d->pm, seg, 1.0f, 1.0f);
        pm_place(d->pm, PMK_R_RAIL);
        pm_pop(d->pm);
    }
    if (cap) {
        pm_push(d->pm); pm_translate(d->pm, (float)L - 0.015f, 0.0f, 0.0f); pm_scale(d->pm, 0.5f, HR_RAIL_H, 0.5f);
        pm_place(d->pm, PMK_R_FRAME_POST);
        pm_pop(d->pm);
    }
    hc_pop(d);
}

/* HM8b1: the balconies' rails, S2's troughs and what trails from them */
static void dress_balconies(DC *d) {
    const HGraph *g = d->g;
    const HBlock *b = &g->bk;
    if (b->balc == BLKB_NONE || b->balc == BLKB_LOGGIA) return;
    const HVol *m = &g->vol[0];
    const double D = b->balcD, D2 = m->z1 - m->z0;
    const int ne = (int)fmax(1.0, floor(D2 / b->bay + 1e-3));
    const double wrap = D2 / ne;
    const int up = home_block_upkeep(g);
    HBlkBalc bl[BLK_BALC_MAX];
    for (int f = 0; f < 2; ++f) {
        const int n = home_block_balconies(g, f, bl, BLK_BALC_MAX);
        const double zw = f ? m->z1 : m->z0, out = f ? 1.0 : -1.0, zf = zw + out * D;
        for (int q = 0; q < n; ++q) {
            const HBlkBalc *B = &bl[q];
            const int u = B->unit;
            const double dy = d->C->dy ? d->C->dy[u] : 0.0;
            hc_begin(d, u);
            for (int k = 1; k < b->storeys; ++k) {
                const double F = home_block_floor(g, k) + dy, y1 = F - BALC_DROP;
                const uint32_t h = hash_combine(hash_combine(g->seed, 0xBA1Bu + (uint32_t)f * 977u), (uint32_t)q * 131u + (uint32_t)k);
                /* HM8b2: an owner who enclosed theirs (glazed, boxed, caged, grilled: home_block_kit.c) has no rail or trough */
                const int ch = b->balc == BLKB_STRIP ? BKC_NONE : home_block_balc_change(g, f, k, B->i0, B->i1, B->corner);
                if (ch != BKC_NONE && ch != BKC_AWNING) continue;
                switch (b->balc) {
                case BLKB_INSET:   /* S1's bars across each bay's mouth, behind the band */
                    for (int i = B->i0; i < B->i1; ++i) {
                        const double bx = m->x0 + i * b->bay;
                        const double x0 = fmax(B->x0, bx + 0.18), x1 = fmin(B->x1, bx + b->bay - 0.18);
                        if (x1 - x0 < 0.8) continue;
                        balc_rail(d, b->balcRail, x0 + 0.03, F + 0.02, zw - out * 0.08, 1.0, 0.0, x1 - x0 - 0.06, 1.0);
                    }
                    break;
                case BLKB_STRIP: {   /* C6's tube rail over its upstand, along the front and back up each end */
                    /* HM8b2: a flat's length at a time, none along an enclosed one's (a closing panel there instead) */
                    int i = B->i0;
                    while (i < B->i1) {
                        int s0, p0, s1, p1;
                        const int u0 = home_block_flat(g, i, &s0, &p0);
                        int j = i + 1;
                        while (j < B->i1 && home_block_flat(g, j, &s1, &p1) == u0 && s1 == s0 && p1 == p0) j++;
                        const int cs = home_block_balc_change(g, f, k, i, j, 0);
                        if (cs == BKC_NONE || cs == BKC_AWNING) {
                            const double xa = i == B->i0 ? B->x0 : m->x0 + i * b->bay, xb = j == B->i1 ? B->x1 : m->x0 + j * b->bay;
                            balc_rail(d, HBL_STEEL, xa + (i == B->i0 ? 0.03 : 0.0), y1 + 0.45, zf - out * 0.06, 1.0, 0.0,
                                      xb - xa - (i == B->i0 ? 0.03 : 0.0) - (j == B->i1 ? 0.03 : 0.0), 0.6);
                            if (i == B->i0) balc_rail(d, HBL_STEEL, B->x0 + 0.06, y1 + 0.45, zf - out * 0.12, 0.0, -out, D - 0.15, 0.6);
                            if (j == B->i1) balc_rail(d, HBL_STEEL, B->x1 - 0.06, y1 + 0.45, zf - out * 0.12, 0.0, -out, D - 0.15, 0.6);
                        }
                        i = j;
                    }
                    break;
                }
                case BLKB_ROUND: {   /* C8's rail round the slab's edge, and round its turn onto the end wall */
                    balc_rail(d, b->balcRail, B->x0 + 0.04, y1, zf - out * 0.05, 1.0, 0.0, B->x1 - B->x0 - 0.08, 1.0);
                    for (int e = 0; e < 2; ++e) {
                        const double xe = e ? B->x1 - 0.04 : B->x0 + 0.04;
                        if (!(B->corner & (1u << e))) { balc_rail(d, b->balcRail, xe, y1, zf - out * 0.1, 0.0, -out, D - 0.12, 1.0); continue; }
                        /* down the end slab's outer edge, then back to the end wall at its turn's end */
                        balc_rail(d, b->balcRail, xe, y1, zf - out * 0.1, 0.0, -out, D + wrap - 0.16, 1.0);
                        const double xw = e ? m->x1 : m->x0;
                        balc_rail(d, b->balcRail, xe, y1, zw - out * (wrap - 0.05), e ? -1.0 : 1.0, 0.0, fabs(xe - xw) - 0.05, 1.0);
                    }
                    break;
                }
                case BLKB_FRONT: {   /* S2's solid front: a trough along its top where a plant trails over it */
                    const float keep = up == HK_RUNDOWN ? 0.45f : up == HK_TIRED ? 0.7f : 0.9f;
                    if (hash_float(hash_combine(h, 1u)) >= keep) break;
                    const double yt = y1 + BLK_UPSTAND, L = B->x1 - B->x0 - 0.24;
                    if (L < 0.6) break;
                    /* (snag 2026-12-20: the troughs' blob shrubs gone; a trough only under a plant trailing over the front,
                     * its bare soil that plant's) */
                    if (hash_float(hash_combine(h, 2u)) >= 0.55f) break;
                    /* (the kit's x runs the row's -x on the front, +x on the back: from that end) */
                    const double len = fmin(L, 0.8 + 1.6 * hash_float(hash_combine(h, 3u)));
                    const int fromX1 = (f == 0) == (d->sx > 0.0);
                    const double ta = fromX1 ? B->x1 - 0.12 - len : B->x0 + 0.12;
                    const double p0[3] = { ta, yt, zf - out * 0.06 }, dir[3] = { 1.0, 0.0, 0.0 };
                    hc_push_along(d, p0, dir);
                    pm_scale(d->pm, (float)len, 1.0f, 0.55f);
                    pm_place(d->pm, PMK_R_TROUGH);
                    hc_pop(d);
                    const double p[3] = { fromX1 ? B->x1 - 0.12 : B->x0 + 0.12, yt + 0.05, zf - out * 0.01 };
                    hc_push_wall(d, p, 0.0, out);
                    hr_trail(d->pm, (float)len, 0.4f + 0.6f * hash_float(hash_combine(h, 4u)), home_trail_species(g->style, h));
                    hc_pop(d);
                    break;
                }
                default: break;
                }
            }
            hc_done(d);
        }
    }
}

void hs_blocks(DC *d) {
    const HGraph *g = d->g;
    const HBlock *b = &g->bk;
    if (!g->nvol) return;
    dress_balconies(d);   /* HM8b1 */
    hs_block_kit(d);      /* HM8b2: the regions' kits (home_block_kit.c) */
    hs_block_streaks(d);  /* HM8b3 (home_block_lived.c) */
    hs_block_lamps(d);
    hs_block_letters(d);
    hs_block_slogan(d);   /* HM9a3 */
    hs_block_planted(d);
    hs_block_bins(d);
    const HVol *m = &g->vol[0];
    const double F1 = home_block_floor(g, 1), F0 = home_block_floor(g, 0);
    /* a lamp at each lobby: downlights under a canopy, a bulkhead over the door elsewhere */
    for (int u = 0; u < g->nunit; ++u) {
        const double dy = d->C->dy ? d->C->dy[u] : 0.0;
        hc_begin(d, u);
        if (b->access != BLKA_TOWER && b->access != BLKA_GALLERY && b->access != BLKA_DIAGONAL) {
            const double top = F0 + fmin(3.3, home_block_storey_h(g, 0) - 0.15) - 0.28;
            const double D = b->entrance == BLKE_PORCH ? b->canopyD + 1.0 : b->canopyD;
            const double c[3] = { b->cx[u], top + dy, m->z0 - 0.5 * D };
            hc_push_wall(d, c, 0.0, -1.0);
            pm_place(d->pm, PMK_R_DOWNLIGHT);
            hc_pop(d);
        } else {
            const double y = b->access == BLKA_GALLERY ? F1 - BLK_SLAB - 0.15 : F0 + 2.55;
            const double c[3] = { b->cx[u], y + dy, m->z0 - 0.02 };
            hc_push_wall(d, c, 0.0, -1.0);
            pm_place(d->pm, PMK_R_BULKHEAD);
            hc_pop(d);
        }
        hc_done(d);
    }
    /* S1's towers: the breeze-block screen in each front's mouth (before its glass) */
    if (b->access == BLKA_TOWER)
        for (int vi = 1; vi < g->nvol; ++vi) {
            const HVol *t = &g->vol[vi];
            if (t->role != HV_WING || t->kind != HWING_STAIR) continue;
            const int u = t->unit < g->nunit ? t->unit : 0;
            const double dy = d->C->dy ? d->C->dy[u] : 0.0;
            const double x0 = t->x0 + 0.4, x1 = t->x1 - 0.4, ya = F1 + 0.05, yb = t->top - 0.9;
            hc_begin(d, u);
            const double sx0 = d->sx > 0.0 ? x0 : x1;
            const double q[3] = { sx0, ya + dy, t->z0 + 0.5 * TW };
            hc_push_wall(d, q, 0.0, 1.0);
            hr_breeze(d->pm, (int)(g->seed >> 3 & 1u), (float)(x1 - x0), (float)(yb - ya));
            hc_pop(d);
            hc_done(d);
        }
    /* HM9a3 (S6 as drawn): the point's shaft: the kit's star breeze blocks in its mouth, near its face (the stair's glass behind) */
    for (int vi = 1; vi < g->nvol; ++vi) {
        const HVol *t = &g->vol[vi];
        if (t->role != HV_WING || t->kind != HWING_SHAFT || b->storeys < 2) continue;
        const double mw = home_block_shaft_mouth(g, t);
        if (mw <= 0.0) continue;
        const int u = t->unit < g->nunit ? t->unit : 0, e = b->shaftEnd;
        const double dy = d->C->dy ? d->C->dy[u] : 0.0;
        const double zm = 0.5 * (t->z0 + t->z1), za = zm - 0.5 * mw, zb = zm + 0.5 * mw;
        const double ya = F1 + 0.05, yb = t->top - SHAFT_MOUTH_TOP;
        /* (facing in, the kit's x runs along z: +z from za on the x1 end, -z from zb on the x0 end, mirrored with the row) */
        const double q[3] = { e ? t->x1 - 0.12 : t->x0 + 0.12, ya + dy, (e ? d->sx > 0.0 : d->sx < 0.0) ? za : zb };
        hc_begin(d, u);
        hc_push_wall(d, q, e ? -1.0 : 1.0, 0.0);
        hr_breeze(d->pm, 2, (float)mw, (float)(yb - ya));
        hc_pop(d);
        hc_done(d);
    }
    /* HM9b1: Trellick's aerials on the service tower's roof: three, at its corners inside the coping, half again the houses' size */
    for (int vi = 1; vi < g->nvol && b->svcK > 0.0f; ++vi) {
        const HVol *t = &g->vol[vi];
        if (t->role != HV_WING || t->kind != HWING_SERVICE) continue;
        const int u = t->unit < g->nunit ? t->unit : 0;
        const uint32_t h = hash_combine(g->seed, 0x5FA0u);
        for (int q = 0; q < 3; ++q) {
            double x = q & 1 ? t->x1 - 0.7 : t->x0 + 0.7, z = q & 2 ? t->z1 - 0.7 : t->z0 + 0.7, y = t->top;
            if (b->svcGenex) {   /* HM9b2: on the stub's cap, inside its round */
                const double a = 2.0944 * q + 0.4, R = 0.5 * (t->x1 - t->x0) - 1.0;
                x = 0.5 * (t->x0 + t->x1) + R * cos(a); z = 0.5 * (t->z0 + t->z1) + R * sin(a); y = t->top + 0.35;
            }
            const double p[3] = { x, y + (d->C->dy ? d->C->dy[u] : 0.0), z };
            hc_begin(d, u);
            hc_push_wall(d, p, 0.0, q & 2 ? 1.0 : -1.0);
            pm_rotate_y(d->pm, (float)((hash_float(hash_combine(h, (uint32_t)q)) - 0.5) * 1.4));
            pm_scale(d->pm, 1.5f, 1.5f, 1.5f);
            pm_place(d->pm, hash_float(hash_combine(h, 8u + (uint32_t)q)) < 0.6f ? PMK_R_AERIAL_YAGI : PMK_R_AERIAL_CROSS);
            hc_pop(d);
            hc_done(d);
        }
    }
    /* B3's balustrade (HM8b3, the user's): fixed to the sides of the flights and landings, 0.03 m out from their edges, posts and
     * balusters upright and the rails along the pitch (stair_rail); round every open edge: the well's two sides, the outer
     * edge, the landings' open ends, the top landing's edge over the drop; a post at each corner, once */
    if (b->access == BLKA_LANDINGS) {
        const int e = b->escEnd, u = e ? g->nunit - 1 : 0;
        const double dy = d->C->dy ? d->C->dy[u] : 0.0;
        const double wx = e ? m->x1 : m->x0, sg = e ? 1.0 : -1.0, zc = 0.5 * (m->z0 + m->z1);
        const double o1 = 0.05 + b->escW, o2 = o1 + GAP, o3 = o2 + b->escW;
        const double XW = wx + sg * 0.03, X1 = wx + sg * (o1 + 0.03), X2 = wx + sg * (o2 - 0.03), XO = wx + sg * (o3 + 0.03);
        hc_begin(d, u);
        for (int k = 0; k < b->storeys; ++k) {
            const double F = home_block_floor(g, k), H = home_block_floor(g, k + 1) - F, half = F + 0.5 * H;
            const double run = 0.5 * H / STAIR_PITCH, za = zc - 0.5 * run, zb = zc + 0.5 * run;
            const double zL = za - LAND - 0.03, zE = zb + LAND + 0.03;   /* the landings' ends' rails */
            if (k > 0) {   /* the floor landing: its outer edge from the flight's top, its end to the wall */
                const double p0[3] = { XO, F, za }, p1[3] = { XO, F, zL }, p2[3] = { XW, F, zL };
                stair_rail(d, dy, p0, p1, 0);
                stair_rail(d, dy, p1, p2, 1);
            }
            if (k + 1 >= b->storeys) {   /* the top landing's edge over the drop to the half landing below, to the last well rail */
                if (k > 0) {
                    const double p0[3] = { XW, F, za + 0.03 }, p1[3] = { X2 - sg * 0.07, F, za + 0.03 };
                    stair_rail(d, dy, p0, p1, 1);
                }
                continue;
            }
            /* the half landing: its end from the wall, its outer edge to the outer flight's foot */
            {
                const double p0[3] = { XW, half, zE }, p1[3] = { XO, half, zE }, p2[3] = { XO, half, zb };
                stair_rail(d, dy, p0, p1, 0);
                stair_rail(d, dy, p1, p2, 0);
            }
            /* the outer flight's outer edge, up to the next floor's landing (whose rail's first post ends it) */
            {
                const double p0[3] = { XO, half, zb }, p1[3] = { XO, F + H, za };
                stair_rail(d, dy, p0, p1, 0);
            }
            /* the well: the inner flight's side (from the ground, the first) and the outer flight's, each short of the landings */
            {
                double yf = F, zf = za;
                if (k == 0) zf = b3_foot(g, za, m->z0, &yf);
                const double t0 = k == 0 ? 0.0 : 0.05;
                const double sl = (half - yf) / (zb - zf);
                const double p0[3] = { X1, yf + sl * t0, zf + t0 }, p1[3] = { X1, half - sl * 0.05, zb - 0.05 };
                stair_rail(d, dy, p0, p1, 1);
                const double sl2 = 0.5 * H / (zb - za);
                const double q0[3] = { X2, half + sl2 * 0.05, zb - 0.05 }, q1[3] = { X2, F + H - sl2 * 0.05, za + 0.05 };
                stair_rail(d, dy, q0, q1, 1);
            }
        }
        hc_done(d);
    }
}
