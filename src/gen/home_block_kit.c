#include "home_char_internal.h"
#include "pmodel_retrofit.h"
#include "pmodel_house.h"
#include "pmodel_region.h"
#include "house_surf.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

/* ===========================================================================
 * The regions' kits on blocks of flats (residential roadmap HM8b2, ~/.claude/plans/residential-buildings.md "HM8b2"; the
 * picks in docs/reference/residential/blocks_*.jpg: A4, A5, A6, A14, A22, A23, C8, C10, D8, E2, E3, G2, G3)
 *
 * The block's shell is one blended style the world over (HM8a); what its owners have done to it is their region's: a flat is two
 * bays of a face counted out from its section's core at a storey, its owner drawing from their own hash (neighbours differ, a
 * stack is not one owner's) against the kit's profile (PROF), scaled by the row's affluence and the block's upkeep. Balconies
 * glazed in, boxed in, caged, grilled or under an awning (that storey's only; HM8b1's rail goes where one is enclosed: the
 * shell's dressing asks home_block_balc_change); windows caged, grilled, a box cage under a tin hood, or a window unit in them;
 * condensers in rows under the windows or clustered up the cores' blank walls, their line sets and drips (the shell's stain
 * faces: HsDrip); dishes; poles out of the windows (bare: the user, 2026-12-14); the roofs' tanks, canopies, water towers and
 * aerials; Central Europe's gas main; risers and cables. Everything from the windows the shell recorded (HsWin.bkind) and the
 * block's own layout (home_block_*), in the row's frame, y over the unit's ground (dy in).
 * ========================================================================= */

#define KB_MAX 192

/* ------------------------------------------------------------- regions --- */

static int g_force_kit = -1;
void home_block_force_kit(int kit) { g_force_kit = kit >= 0 && kit < BKIT_COUNT ? kit : -1; }
static HBlockKitStats *g_stats;   /* (the lab's: home.h) */
void home_block_kit_stats(HBlockKitStats *s) { g_stats = s; }
static const char *const KIT_NAME[BKIT_COUNT] = { "nw", "cee", "seu", "mena", "eas", "sea", "sas", "ssa", "lat", "na" };
const char *home_block_kit_name(int k) { return k >= 0 && k < BKIT_COUNT ? KIT_NAME[k] : "?"; }
int home_block_kit_code(const char *c) {
    for (int k = 0; c && k < BKIT_COUNT; ++k) if (!strcmp(c, KIT_NAME[k])) return k;
    return -1;
}

int home_block_kit(const HGraph *g) { return home_block_kit_at(g->region, g->lat, g->lon); }
int home_block_kit_at(int region, float lat, float lon) {
    if (g_force_kit >= 0) return g_force_kit;
    switch (region) {
    case PLAN_REGION_UK:   return lon > 15.0f && lat > 0.0f ? BKIT_CEE : BKIT_NW;   /* (Australia's and New Zealand's NW) */
    case PLAN_REGION_SEU:  return BKIT_SEU;
    case PLAN_REGION_MENA: return BKIT_MENA;
    case PLAN_REGION_EAS:  return BKIT_EAS;
    case PLAN_REGION_SEA:  return BKIT_SEA;
    case PLAN_REGION_SAS:  return BKIT_SAS;
    case PLAN_REGION_SSA:  return BKIT_SSA;
    case PLAN_REGION_LAT:  return BKIT_LAT;
    case PLAN_REGION_NA:   return BKIT_NA;
    default:               return BKIT_NW;
    }
}

/* -------------------------------------------------------------- profiles --- */

/* A kit's owners at middling affluence: a balcony's owner's change, a window's, the condensers a flat, a flat's dish, poles out
 * of a window, bare lines on an open balcony; the roof's tanks (BT_*; tanks a flat's share of one, 0: a few a section); risers,
 * cables, the gas main, a solar canopy, aerials, condensers clustered on blank walls (G2) */
enum { BT_NONE = 0, BT_POLY, BT_STEEL, BT_FIBRE, BT_ROWS };
typedef struct BKitProf {
    float glazed, boxed, caged, grilled, awning;
    float winCage, winGrille, winBox, winAc;
    float ac, dish, poles, lines;
    uint8_t tank;
    float tanks, stand;
    uint8_t risers, cables, gas, solar, aerials, cluster;
} BKitProf;
static const BKitProf PROF[BKIT_COUNT] = {
    [BKIT_NW]   = { .glazed = 0.05f, .ac = 0.10f, .dish = 0.06f, .tank = BT_POLY, .solar = 1 },
    [BKIT_CEE]  = { .glazed = 0.60f, .ac = 0.25f, .dish = 0.15f, .lines = 0.33f, .gas = 1, .aerials = 1 },
    [BKIT_SEU]  = { .awning = 0.45f, .glazed = 0.15f, .ac = 0.70f, .dish = 0.12f, .tank = BT_FIBRE },
    [BKIT_MENA] = { .boxed = 0.45f, .glazed = 0.10f, .winGrille = 0.20f, .ac = 0.90f, .dish = 0.45f, .tank = BT_FIBRE, .tanks = 0.5f },
    [BKIT_EAS]  = { .caged = 0.45f, .glazed = 0.20f, .winCage = 0.35f, .ac = 1.00f, .poles = 0.15f, .tank = BT_STEEL, .stand = 1.6f,
                    .risers = 1, .cables = 1, .cluster = 1 },
    [BKIT_SEA]  = { .caged = 0.30f, .winCage = 0.20f, .ac = 1.30f, .poles = 0.40f, .tank = BT_POLY },
    [BKIT_SAS]  = { .grilled = 0.65f, .winGrille = 0.60f, .winBox = 0.20f, .ac = 0.60f, .dish = 0.20f, .tank = BT_ROWS, .tanks = 1.0f,
                    .risers = 1, .cables = 1 },
    [BKIT_SSA]  = { .grilled = 0.50f, .winGrille = 0.60f, .ac = 0.30f, .lines = 0.30f, .tank = BT_POLY, .stand = 1.5f },
    [BKIT_LAT]  = { .grilled = 0.45f, .winGrille = 0.50f, .ac = 0.60f, .tank = BT_POLY, .tanks = 0.33f, .risers = 1 },
    [BKIT_NA]   = { .winAc = 0.35f, .ac = 0.05f, .tank = BT_STEEL },
};
/* The instances a section's bay a storey each kit adds at most, about (home_lab's per-kit table measures them) */
static const float RATE[BKIT_COUNT] = { 2.0f, 9.0f, 7.0f, 9.0f, 12.0f, 8.0f, 10.0f, 6.0f, 6.0f, 3.0f };
float home_block_kit_rate(const HGraph *g) { return RATE[home_block_kit(g)]; }

static uint32_t kh(const HGraph *g, uint32_t a, uint32_t b) { return hash_combine(hash_combine(g->seed, a), b); }
static float kf(uint32_t h, uint32_t salt) { return hash_float(hash_combine(h, salt)); }
static float clampf_(float v, float a, float b) { return v < a ? a : v > b ? b : v; }
/* the profile's scales: the poorer the more bars, the richer the more glass, awnings and condensers; run-down more bars */
static float scale_poor(const HGraph *g) {
    const float a = clampf_(g->affluence, 0.0f, 1.0f);
    return (1.4f - 0.8f * a) * (home_block_upkeep(g) == HK_RUNDOWN ? 1.15f : 1.0f);
}
static float scale_rich(const HGraph *g) { return 0.6f + 0.8f * clampf_(g->affluence, 0.0f, 1.0f); }

/* ----------------------------------------------------------------- owners --- */

static int unit_of_x(const HGraph *g, double x) {
    int u = 0;
    while (u + 1 < g->nunit && x >= g->unit[u + 1].x0) u++;
    return u;
}
/* HM9a1: bay i's storeys (its section's: a brutalist block's stepped wings) */
static int bay_storeys(const HGraph *g, double x0, double bay, int i) { return g->bk.secS[unit_of_x(g, x0 + (i + 0.5) * bay)]; }
/* section u's core bays (first, last) */
static void core_bays(const HGraph *g, int u, int *c0, int *c1) {
    const HBlock *b = &g->bk;
    const HVol *m = &g->vol[0];
    const double cw = home_block_core_w(b), a = b->cx[u] - 0.5 * cw;
    *c0 = (int)ceil((a - m->x0) / b->bay - 0.5 + 1e-4);
    *c1 = (int)floor((a + cw - m->x0) / b->bay - 0.5 - 1e-4);
    if (*c1 < *c0) *c1 = *c0;
}
int home_block_flat(const HGraph *g, int i, int *side, int *pair) {
    const HBlock *b = &g->bk;
    const HVol *m = &g->vol[0];
    const int u = unit_of_x(g, m->x0 + (i + 0.5) * b->bay);
    int c0, c1;
    core_bays(g, u, &c0, &c1);
    const int s = i > c1, dd = s ? i - c1 - 1 : c0 - 1 - i;
    if (side) *side = s;
    if (pair) *pair = dd < 0 ? 0 : dd / 2;
    return u;
}
/* an owner: face f (0 the front, 1 the back, 2 and 3 the ends), the flat of bay i (or a place along an end), storey k */
static uint32_t owner(const HGraph *g, int f, int i, int k) {
    if (i < 0) return kh(g, 0xB0E0u + (uint32_t)f, (uint32_t)(-i) * 64u + (uint32_t)k);
    int side, pair;
    const int u = home_block_flat(g, i, &side, &pair);
    return kh(g, 0xB0A0u + (uint32_t)f * 7u + (uint32_t)side * 3u, ((uint32_t)u * 64u + (uint32_t)pair) * 32u + (uint32_t)k);
}

int home_block_balc_change(const HGraph *g, int f, int k, int i0, int i1, int corner) {
    (void)i1;
    if (g->bk.balc == BLKB_NONE || k < 1) return BKC_NONE;
    const BKitProf *P = &PROF[home_block_kit(g)];
    const float poor = scale_poor(g), rich = scale_rich(g);
    float p[BKC_COUNT] = { 0 };
    p[BKC_GLAZED] = P->glazed;
    p[BKC_BOXED] = P->boxed * poor;
    p[BKC_CAGED] = P->caged * poor;
    p[BKC_GRILLED] = P->grilled * poor;
    p[BKC_AWNING] = P->awning * rich;
    float sum = 0.0f;
    for (int c = 1; c < BKC_COUNT; ++c) sum += p[c];
    const float norm = sum > 0.95f ? 0.95f / sum : 1.0f;
    float r = kf(owner(g, f, i0, k), 0xBA11u);
    for (int c = 1; c < BKC_COUNT; ++c) {
        r -= p[c] * norm;
        if (r < 0.0f) return corner && c != BKC_AWNING ? BKC_NONE : c;
    }
    return BKC_NONE;
}

int home_block_shop_board(const HGraph *g, int i) {
    const HBlock *b = &g->bk;
    if (b->ground != BLKG_SHOPS || home_block_kit(g) != BKIT_EAS || b->access == BLKA_DIAGONAL || b->access == BLKA_TOWER) return 0;
    if (home_block_decks(b) & 2u) return 0;
    return hash_float(kh(g, 0xC10Bu, (uint32_t)i)) < 0.4f;
}

/* ----------------------------------------------------------------- layout --- */

typedef struct KLay {
    DC *d;
    const HGraph *g;
    const HBlock *b;
    const HVol *m;
    const BKitProf *P;
    int kit, nb, S, lean;
    double F[BLK_MAX_STOREYS + 2];
    float poor, rich;
    uint32_t decks;
    HBlkBalc bl[2][BLK_BALC_MAX];
    int nbl[2];
    uint8_t balcBay[2][KB_MAX];
    uint8_t core[KB_MAX];
    /* per window (Ctx.win): what its owner set on it (WK_*), its condenser (AC_*), whether its storey's slot took it */
    uint8_t *wk, *ac;
    int     *winAt;       /* (face 0/1, bay, storey) -> its window, -1 none */
    /* HM9a3 (G1): the owners' rooms on steel frames up the back: each stack's bays i0..i1-1 and storeys k0..k1, its depth out;
     * framed[i] the back's bay i's stack + 1 (0 none) */
    struct { int f, i0, i1, k0, k1, u; double a0, a1, D; uint32_t h; } fr[3];   /* (HM9a3: f 1 the back, 2 x0's end, 3 x1's) */
    int nfr;
    uint8_t framed[KB_MAX];
} KLay;
enum { WK_NONE = 0, WK_CAGE, WK_GRILLE, WK_ORN, WK_BOX, WK_WAC };
enum { AC_NONE = 0, AC_UNDER, AC_LEFT, AC_RIGHT, AC_CLUSTER, AC_WANT };   /* (AC_WANT: no room by its window: a cluster's or none) */

static double dyu(const DC *d, int u) { return d->C->dy ? d->C->dy[u] : 0.0; }
static int win_face(const HsWin *w) { return w->m[1] < -0.7 ? 0 : w->m[1] > 0.7 ? 1 : w->m[0] < -0.7 ? 2 : 3; }
static int at_idx(const KLay *K, int f, int i, int k) { return (f * KB_MAX + i) * (BLK_MAX_STOREYS + 1) + k; }

static void klay(KLay *K, DC *d) {
    memset(K, 0, sizeof(*K));
    K->d = d;
    K->g = d->g;
    K->b = &d->g->bk;
    K->m = &d->g->vol[0];
    K->kit = home_block_kit(K->g);
    K->P = &PROF[K->kit];
    K->S = K->b->storeys < BLK_MAX_STOREYS ? K->b->storeys : BLK_MAX_STOREYS;
    for (int k = 0; k <= K->S; ++k) K->F[k] = home_block_floor(K->g, k);
    K->nb = (int)floor((K->m->x1 - K->m->x0) / K->b->bay + 1e-3);
    if (K->nb > KB_MAX) K->nb = KB_MAX;
    if (K->nb < 1) K->nb = 1;
    K->poor = scale_poor(K->g);
    K->rich = scale_rich(K->g);
    K->decks = home_block_decks(K->b);
    for (int u = 0; u < K->g->nunit && u < HG_MAX_UNITS; ++u) K->lean |= d->C->cs[u].lean;
    for (int f = 0; f < 2; ++f) {
        K->nbl[f] = home_block_balconies(K->g, f, K->bl[f], BLK_BALC_MAX);
        for (int q = 0; q < K->nbl[f]; ++q)
            for (int i = K->bl[f][q].i0; i < K->bl[f][q].i1 && i < K->nb; ++i) K->balcBay[f][i] = (uint8_t)(q + 1);
    }
    for (int u = 0; u < K->g->nunit; ++u) {
        int c0, c1;
        core_bays(K->g, u, &c0, &c1);
        for (int i = c0; i <= c1 && i < K->nb; ++i) if (i >= 0) K->core[i] = (uint8_t)(i == c0 ? 1 : 2);
    }
    const Ctx *C = d->C;
    K->wk = (uint8_t *)calloc((size_t)C->nwin + 1, 1);
    K->ac = (uint8_t *)calloc((size_t)C->nwin + 1, 1);
    K->winAt = (int *)malloc(sizeof(int) * 2 * KB_MAX * (BLK_MAX_STOREYS + 1));
    if (!K->wk || !K->ac || !K->winAt) abort();
    for (int q = 0; q < 2 * KB_MAX * (BLK_MAX_STOREYS + 1); ++q) K->winAt[q] = -1;
    for (int wi = 0; wi < C->nwin; ++wi) {
        const HsWin *w = &C->win[wi];
        const int f = win_face(w);
        if (w->bkind && f < 2 && w->bbay >= 0 && w->bbay < KB_MAX && w->storey <= BLK_MAX_STOREYS) K->winAt[at_idx(K, f, w->bbay, w->storey)] = wi;
    }
}
static void kfree(KLay *K) { free(K->wk); free(K->ac); free(K->winAt); }

/* whether face f at storey k takes things standing out from it (a gallery's or deck's face, B4's flights' lane: none) */
static int face_open(const KLay *K, int f, int k) {
    if (f != 0) return 1;
    if (K->b->access == BLKA_DIAGONAL) return 0;
    return !((K->decks >> k) & 1u);
}

/* HM9a3 (G1): the back's bay i at storey k behind a frame's room or deck; a bay line i on the back taken by a fin or a frame */
static int framed_at(const KLay *K, int i, int k) {
    if (i < 0 || i >= KB_MAX || !K->framed[i]) return 0;
    const int s = K->framed[i] - 1;
    return k >= K->fr[s].k0 && k <= K->fr[s].k1;
}
static int back_line_taken(const KLay *K, int i) {
    if (home_block_fins(K->b) && i % 2 == 0) return 1;
    return (i < KB_MAX && K->framed[i]) || (i > 0 && i - 1 < KB_MAX && K->framed[i - 1]);
}

/* ------------------------------------------------------------- placing --- */

/* a frame at p (the row's frame) with x along ex and y along ey (the row's; unit, square to each other): z = x cross y in the
 * mesh's frame, so x runs where asked whichever way the row is mirrored */
static void push_xy(DC *d, const double p[3], const double ex[3], const double ey[3]) {
    const double s = d->sx;
    const double xm[3] = { s * ex[0], ex[1], ex[2] }, ym[3] = { s * ey[0], ey[1], ey[2] };
    const double zm[3] = { xm[1] * ym[2] - xm[2] * ym[1], xm[2] * ym[0] - xm[0] * ym[2], xm[0] * ym[1] - xm[1] * ym[0] };
    const double ez[3] = { s * zm[0], zm[1], zm[2] };
    hc_push_yz(d, p, ey, ez);
}
/* on a wall facing (mx, mz) at p: z out, y up, x along the wall (mz, -mx) */
static void push_face(DC *d, double x, double y, double z, double mx, double mz) {
    const double p[3] = { x, y, z }, ex[3] = { mz, 0.0, -mx }, ey[3] = { 0.0, 1.0, 0.0 };
    push_xy(d, p, ex, ey);
}
static void place(DC *d, int id, uint8_t part) { d->pm->part = part; pm_place(d->pm, id); d->pm->part = d->part[d->unit]; }

/* a stretched panel (x 0..1, y 0..1) w wide and h tall, centred on (cx, cz) along a wall facing (mx, mz), its foot at y0, zo out */
static void panel(DC *d, int id, uint8_t part, double cx, double cz, double y0, double mx, double mz, double w, double h, double zo) {
    if (w < 0.08 || h < 0.08) return;
    push_face(d, cx, y0, cz, mx, mz);
    pm_translate(d->pm, (float)(-0.5 * w), 0.0f, (float)zo);
    pm_scale(d->pm, (float)w, (float)h, 1.0f);
    place(d, id, part);
    hc_pop(d);
}

/* An owner's look: their frames, their panel's kind and colour, their bars' paint (by kit) */
typedef struct Look { uint8_t frame, sheet, bars; float sillH; } Look;
static Look owner_look(const KLay *K, uint32_t h) {
    Look L;
    const float r0 = kf(h, 0x1001u), r1 = kf(h, 0x1002u), r2 = kf(h, 0x1003u);
    int fk, sk, col;
    if (K->kit == BKIT_CEE) {
        fk = r0 < 0.45f ? HOWN_FRAME_UPVC : r0 < 0.6f ? HOWN_FRAME_BROWN : r0 < 0.75f ? HOWN_FRAME_ALU : HOWN_FRAME_TIMBER;
        sk = r1 < 0.35f ? HOWN_SHEET_PROFILED : r1 < 0.6f ? HOWN_SHEET_LAP : r1 < 0.8f ? HOWN_SHEET_BOARDS : HOWN_SHEET_FLAT;
        static const uint8_t CC[9] = { HOWN_COL_CREAM, HOWN_COL_PALEBLUE, HOWN_COL_PALEGREEN, HOWN_COL_BEIGE, HOWN_COL_PALEYELLOW,
                                       HOWN_COL_MINT, HOWN_COL_SALMON, HOWN_COL_WHITE, HOWN_COL_GALV };
        col = CC[(int)(r2 * 8.999f)];
    } else if (K->kit == BKIT_MENA) {
        fk = r0 < 0.5f ? HOWN_FRAME_ALU : r0 < 0.75f ? HOWN_FRAME_UPVC : HOWN_FRAME_BROWN;
        sk = r1 < 0.4f ? HOWN_SHEET_PROFILED : r1 < 0.75f ? HOWN_SHEET_BOARDS : HOWN_SHEET_FLAT;
        static const uint8_t CM[7] = { HOWN_COL_GALV, HOWN_COL_RUST, HOWN_COL_WHITE, HOWN_COL_TIMBER, HOWN_COL_GREY, HOWN_COL_BROWN, HOWN_COL_BEIGE };
        col = CM[(int)(r2 * 6.999f)];
        if (sk == HOWN_SHEET_BOARDS && r2 < 0.6f) col = HOWN_COL_TIMBER;
    } else {
        fk = r0 < 0.5f ? HOWN_FRAME_ALU : r0 < 0.85f ? HOWN_FRAME_UPVC : HOWN_FRAME_BROWN;
        sk = r1 < 0.5f ? HOWN_SHEET_FLAT : HOWN_SHEET_PROFILED;
        static const uint8_t CO[5] = { HOWN_COL_WHITE, HOWN_COL_GREY, HOWN_COL_BEIGE, HOWN_COL_GALV, HOWN_COL_CREAM };
        col = CO[(int)(r2 * 4.999f)];
    }
    L.frame = (uint8_t)(hown_frame(fk, (int)(kf(h, 0x1004u) * 7.999f)) | (h >> 13 & 7u) << 5);   /* (bits 5-7: the owner's) */
    L.sheet = hown_sheet(sk, col);
    /* the bars' paint (PMAT_HYARD's: HYARD_*), rusting through on some (bit 4) */
    const float r3 = kf(h, 0x1005u);
    int bp;
    switch (K->kit) {
    case BKIT_EAS: bp = r3 < 0.35f ? HYARD_GREY : r3 < 0.6f ? HYARD_WHITE : r3 < 0.8f ? HYARD_SLATE : HYARD_DKGREEN; break;
    case BKIT_SEA: bp = r3 < 0.5f ? HYARD_WHITE : r3 < 0.8f ? HYARD_GREY : HYARD_BLACK; break;
    case BKIT_SAS: bp = r3 < 0.3f ? HYARD_DKGREEN : r3 < 0.5f ? HYARD_BLUE : r3 < 0.7f ? HYARD_GREY : r3 < 0.85f ? HYARD_WHITE : HYARD_BLACK; break;
    case BKIT_SSA: bp = r3 < 0.5f ? HYARD_BLACK : r3 < 0.75f ? HYARD_WHITE : HYARD_DKGREEN; break;
    default:       bp = r3 < 0.6f ? HYARD_BLACK : HYARD_WHITE; break;
    }
    const float rust = K->kit == BKIT_EAS || K->kit == BKIT_SAS ? 0.3f : 0.12f;
    L.bars = (uint8_t)(bp | (kf(h, 0x1006u) < rust * K->poor ? 16 : 0));
    L.sillH = 0.85f + 0.3f * kf(h, 0x1007u);   /* (a patchwork's: each owner's sheet its own height) */
    return L;
}

/* An owner's change across an opening w wide (centred at (cx, cz) on a plane facing (mx, mz)), from ylo (its floor or the top
 * of a solid front, solid true) to yhi: glazed (a sheet to the owner's sill height, framed lights over it), boxed (sheet and
 * boards to the top with one small window), caged or grilled (bar panels) */
static void enclose(DC *d, const KLay *K, int change, const Look *L, double cx, double cz, double mx, double mz, double w,
                    double ylo, int solid, double yhi) {
    const double H = yhi - ylo;
    if (w < 0.4 || H < 0.4) return;
    (void)K;
    if (change == BKC_CAGED || change == BKC_GRILLED) {
        const int n = (int)fmax(1.0, ceil(w / 1.25));
        for (int q = 0; q < n; ++q) {
            const double off = (q + 0.5) * w / n - 0.5 * w;
            panel(d, PMK_R_BARS, L->bars, cx + mz * off, cz - mx * off, ylo, mx, mz, w / n, H, 0.0);
        }
        return;
    }
    double ys = ylo;
    if (!solid) {
        const double sh = change == BKC_BOXED ? H : fmin(L->sillH, H - 0.5);
        if (change == BKC_BOXED && w >= 1.3 && H >= 2.0) {
            /* a small window in the boxing: the sheet under it, either side and over it */
            const double wy0 = ylo + 1.05, wy1 = fmin(yhi - 0.2, ylo + 1.95), ww = 0.9;
            panel(d, PMK_R_ENC_SHEET, L->sheet, cx, cz, ylo, mx, mz, w, wy0 - ylo, -0.5 * HB_SHEET);
            panel(d, PMK_R_ENC_SHEET, L->sheet, cx, cz, wy1 + 0.005, mx, mz, w, yhi - wy1 - 0.005, -0.5 * HB_SHEET);
            const double sw = 0.5 * (w - ww);
            for (int s = -1; s <= 1; s += 2) {
                const double off = s * (0.5 * ww + 0.5 * sw);
                /* (5 mm over the sheet under it, the sheet over them 5 mm over theirs: no foot's edge in a capping's plane: HM9a3's
                 * z-fight scan) */
                panel(d, PMK_R_ENC_SHEET, L->sheet, cx + mz * off, cz - mx * off, wy0 + 0.005, mx, mz, sw, wy1 - wy0 - 0.005, -0.5 * HB_SHEET);
            }
            panel(d, PMK_R_ENC_LIGHTS, L->frame, cx, cz, wy0, mx, mz, ww, wy1 - wy0, 0.0);
            return;
        }
        panel(d, PMK_R_ENC_SHEET, L->sheet, cx, cz, ylo, mx, mz, w, sh, -0.5 * HB_SHEET);
        ys = ylo + sh;
        if (change == BKC_BOXED) return;
    } else if (change == BKC_BOXED) {
        panel(d, PMK_R_ENC_SHEET, L->sheet, cx, cz, ylo, mx, mz, w, H, -0.5 * HB_SHEET);
        return;
    }
    /* the lights over it, in frames of about 1.4 m */
    const int n = (int)fmax(1.0, floor(w / 1.4 + 0.5));
    for (int q = 0; q < n; ++q) {
        const double off = (q + 0.5) * w / n - 0.5 * w;
        panel(d, PMK_R_ENC_LIGHTS, L->frame, cx + mz * off, cz - mx * off, ys, mx, mz, w / n, yhi - ys, 0.0);
    }
}

/* a lean-to of sheet over an enclosure at the top storey: from the wall (face zw, out) at y out over D, falling 0.15 */
static void lean_roof(DC *d, const Look *L, double x0, double x1, double zw, double out, double D, double y) {
    const double len = sqrt((D + 0.12) * (D + 0.12) + 0.15 * 0.15);
    const double ey[3] = { 0.0, -0.15 / len, out * (D + 0.12) / len }, ex[3] = { 1.0, 0.0, 0.0 };
    const double p[3] = { x0, y + 0.15, zw };
    push_xy(d, p, ex, ey);
    pm_scale(d->pm, (float)(x1 - x0), (float)len, 1.0f);
    place(d, PMK_R_ENC_SHEET, L->sheet);
    hc_pop(d);
}

/* ----------------------------------------------------------- frames (HM9a3) --- */

#define FR_DMIN 2.0    /* a frame's depth out from its wall */
#define FR_DMAX 2.4
#define FR_COL  0.14   /* its columns' and beams' steel */
#define FR_BEAM 0.20

/* a stack's point a along its wall, o out from it (the row's x, z): the back's a runs +x, an end's along (mz, -mx) */
static void fr_at(const KLay *K, int s, double a, double o, double *x, double *z) {
    const HVol *m = K->m;
    switch (K->fr[s].f) {
    case 1:  *x = a; *z = m->z1 + o; break;
    case 2:  *x = m->x0 - o; *z = a; break;
    default: *x = m->x1 + o; *z = -a; break;
    }
}
static void fr_n(const KLay *K, int s, double *nx, double *nz) {
    const int f = K->fr[s].f;
    *nx = f == 2 ? -1.0 : f == 3 ? 1.0 : 0.0;
    *nz = f == 1 ? 1.0 : 0.0;
}

/* whether an end of the block is free for a stack: blank (no windows across it), nothing built against it (a stair tower, a
 * shaft, a podium, an arm, a facet's neighbour, a deck's towers, a stair climbing it); its plot ends at its end, but
 * src/city/plots.c lay_blocks leaves 9-15 m between blocks, room for two stacks facing */
static int fr_end_free(const KLay *K, int e) {
    const HGraph *g = K->g;
    const HBlock *b = K->b;
    const HVol *m = K->m;
    if (hash_float(hash_combine(b->look, 0xE9D5u)) < 0.4f) return 0;   /* (home_shell_block.c add_main's end windows) */
    if (home_block_joined(b, e) || (b->butt >> e & 1u) || b->arm[e] > 0.0f || (b->podium && b->podE > 0.3f)) return 0;
    if (home_block_deck_towers(b) || ((b->access == BLKA_LANDINGS || b->access == BLKA_DIAGONAL) && b->escEnd == e)) return 0;
    for (int vi = 1; vi < g->nvol; ++vi) {
        const HVol *v = &g->vol[vi];
        if (e ? v->x1 > m->x1 + 0.05 : v->x0 < m->x0 - 0.05) return 0;   /* (a wing standing past the end) */
    }
    return 1;
}

/* G1 (Tbilisi's): the owners' rooms hung on steel frames up a brutalist block, in the post-Soviet, Middle Eastern, Latin
 * American, South Asian and African kits (a block in four, more as its upkeep falls; the harness's BLX_FRAMES anywhere): one to
 * three stacks, each two bays of one section's flats on the back (between the fins where it has them; not over its
 * balconies) or the middle of a free blank end, from the first floor up two to six storeys, 2.0-2.4 m out. Laid out before
 * the windows' draws, which leave the windows behind a back stack bare. */
static void frames_plan(KLay *K) {
    const HGraph *g = K->g;
    const HBlock *b = K->b;
    const HVol *m = K->m;
    if (!b->brut || K->lean || b->setback > 0.0f || b->form == BRF_TERRACE) return;
    const int forced = (home_block_forced_extras() & BLX_FRAMES) != 0;
    const int region = K->kit == BKIT_CEE || K->kit == BKIT_MENA || K->kit == BKIT_LAT || K->kit == BKIT_SAS || K->kit == BKIT_SSA;
    if (!forced && !region) return;
    const int up = home_block_upkeep(g);
    const float share = 0.65f * (up == HK_KEPT ? 0.6f : up == HK_TIRED ? 1.2f : 1.8f);   /* (of the blocks with room, ~2 in 5: a block in four) */
    if (!forced && kf(kh(g, 0x61A0u, 0u), 1u) >= share) return;
    const int want = 1 + (int)(kf(kh(g, 0x61A0u, 1u), 1u) * 2.999f);
    const int fins = home_block_fins(b);
    /* the candidates: the back's bay pairs (i), then the ends (-1 x0's, -2 x1's) */
    int cand[KB_MAX + 2], nc = 0;
    for (int i = 0; i + 1 < K->nb; ++i) {
        if (fins && i % 2) continue;   /* (between two fins) */
        if (K->core[i] || K->core[i + 1] || K->balcBay[1][i] || K->balcBay[1][i + 1]) continue;
        const int u = unit_of_x(g, m->x0 + (i + 0.5) * b->bay);
        if (unit_of_x(g, m->x0 + (i + 1.5) * b->bay) != u || b->secS[u] < 4) continue;
        if (m->z1 + FR_DMAX + 1.0 > g->unit[u].depth) continue;
        cand[nc++] = i;
    }
    const double Dz = m->z1 - m->z0;
    for (int e = 0; e < 2; ++e)
        if (Dz >= 4.0 && b->secS[e ? g->nunit - 1 : 0] >= 4 && fr_end_free(K, e)) cand[nc++] = -1 - e;
    for (int t = 0; t < 16 && K->nfr < want && nc > 0; ++t) {
        const int c = cand[(int)(kf(kh(g, 0x61A1u, (uint32_t)t), 1u) * (float)nc) % nc];
        const int s = K->nfr;
        if (c >= 0) {
            /* (a bay at least between two stacks) */
            if (K->framed[c] || K->framed[c + 1] || (c > 0 && K->framed[c - 1]) || (c + 2 < KB_MAX && K->framed[c + 2])) continue;
            K->fr[s].f = 1; K->fr[s].u = unit_of_x(g, m->x0 + (c + 0.5) * b->bay);
            K->fr[s].a0 = m->x0 + c * b->bay + 0.3; K->fr[s].a1 = m->x0 + (c + 2) * b->bay - 0.3;
            K->fr[s].i0 = c; K->fr[s].i1 = c + 2;
        } else {
            const int e = -1 - c;
            int taken = 0;
            for (int q = 0; q < K->nfr; ++q) taken |= K->fr[q].f == 2 + e;
            if (taken) continue;
            const double w = fmin(2.0 * b->bay, Dz - 1.6), zc = 0.5 * (m->z0 + m->z1);
            K->fr[s].f = 2 + e; K->fr[s].u = e ? g->nunit - 1 : 0;
            K->fr[s].a0 = e ? -zc - 0.5 * w : zc - 0.5 * w; K->fr[s].a1 = K->fr[s].a0 + w;
            K->fr[s].i0 = K->fr[s].i1 = -1;
        }
        const int u = K->fr[s].u;
        const uint32_t h = kh(g, 0x61A2u, (uint32_t)(c + 8));
        int k1 = 2 + (int)(kf(h, 1u) * 5.0f);
        if (k1 > b->secS[u] - 2) k1 = b->secS[u] - 2;
        if (k1 < 1) continue;
        /* (over a podium's back the stack stands on its roof, from the storey over it) */
        const int onPod = K->fr[s].f == 1 && b->podium && b->podB > 0.3f;
        if (onPod && k1 < 2) continue;
        K->fr[s].k0 = 1 + onPod; K->fr[s].k1 = k1; K->fr[s].h = h;
        K->fr[s].D = FR_DMIN + (FR_DMAX - FR_DMIN) * kf(h, 2u);
        if (c >= 0) K->framed[c] = K->framed[c + 1] = (uint8_t)(s + 1);
        K->nfr++;
        /* (taken, the ground up: the slogans keep clear) */
        double xa, za, xb, zb;
        fr_at(K, s, K->fr[s].a0, 0.0, &xa, &za);
        fr_at(K, s, K->fr[s].a1, K->fr[s].D, &xb, &zb);
        const double lo[3] = { fmin(xa, xb), -1.0, fmin(za, zb) }, hi[3] = { fmax(xa, xb), 200.0, fmax(za, zb) };
        hc_occupy(K->d, lo, hi);
        if (g_stats) g_stats->frames++;
    }
}

/* a steel member: the box over the stack's a0..a1 along its wall, y0..y1, o0..o1 out */
static void steel(KLay *K, int s, double a0, double y0, double o0, double a1, double y1, double o1) {
    double xa, za, xb, zb;
    fr_at(K, s, a0, o0, &xa, &za);
    fr_at(K, s, a1, o1, &xb, &zb);
    const double x0 = fmin(xa, xb), x1 = fmax(xa, xb), z0 = fmin(za, zb), z1 = fmax(za, zb);
    const double p[3] = { x0, y0, 0.5 * (z0 + z1) }, dir[3] = { 1.0, 0.0, 0.0 };
    hc_push_along(K->d, p, dir);
    pm_scale(K->d->pm, (float)(x1 - x0), (float)(y1 - y0), (float)(z1 - z0));
    place(K->d, PMK_R_YARD_STEEL, 0);
    hc_pop(K->d);
}
/* a tube rail from (a, o) len long, along the wall (along 1) or out from it */
static void frame_rail(KLay *K, int s, double a, double y, double o, int along, double len) {
    if (len < 0.3) return;
    double x, z, nx, nz;
    fr_at(K, s, a, o, &x, &z);
    fr_n(K, s, &nx, &nz);
    const double p[3] = { x, y, z }, dir[3] = { along ? nz : nx, 0.0, along ? -nx : nz };
    hc_push_along(K->d, p, dir);
    hk_run(K->d->pm, PMK_R_RAIL, (float)len, 2.0f);
    hc_pop(K->d);
}

/* each stack: two steel columns at its outer corners from the ground, a beam round three sides of each floor with a plate on them;
 * at each storey the owner's room (sheet walls, its front's window, the top one's lean-to roof) or an open deck (rails) */
static void frames(KLay *K) {
    DC *d = K->d;
    for (int s = 0; s < K->nfr; ++s) {
        const int u = K->fr[s].u, k0 = K->fr[s].k0, k1 = K->fr[s].k1;
        const uint32_t h = K->fr[s].h;
        const double dy = dyu(d, u), D = K->fr[s].D, C = FR_COL, a0 = K->fr[s].a0, a1 = K->fr[s].a1;
        double nx, nz;
        fr_n(K, s, &nx, &nz);
        const Look L = owner_look(K, h);
        uint8_t room[BLK_MAX_STOREYS + 2] = { 0 };
        for (int k = k0; k <= k1; ++k) room[k] = kf(h, 0x10u + (uint32_t)k) < (k == k1 ? 0.75f : 0.55f);
        const double top = room[k1] ? K->F[k1 + 1] + dy - 0.1 : K->F[k1] + dy + 1.1;
        const double foot = k0 > 1 ? K->F[1] + dy : dy - 0.5;   /* (the ground, or a podium's roof) */
        hc_begin(d, u);
        /* (the columns a centimetre proud of the beams and the roof all round: no face shared) */
        steel(K, s, a0 - 0.01, foot, D - C - 0.01, a0 + C + 0.01, top, D + 0.01);
        steel(K, s, a1 - C - 0.01, foot, D - C - 0.01, a1 + 0.01, top, D + 0.01);
        for (int k = k0; k <= k1; ++k) {
            const double F = K->F[k] + dy, sh = K->F[k + 1] - K->F[k];
            steel(K, s, a0, F - FR_BEAM - 0.06, D - C, a1, F - 0.06, D);
            steel(K, s, a0, F - FR_BEAM - 0.06, 0.0, a0 + C, F - 0.06, D - C);
            steel(K, s, a1 - C, F - FR_BEAM - 0.06, 0.0, a1, F - 0.06, D - C);
            steel(K, s, a0 + 0.02, F - 0.06, 0.005, a1 - 0.02, F, D - 0.02);
            if (room[k]) {
                const double yh = F + sh - 0.1;
                double x, z;
                fr_at(K, s, 0.5 * (a0 + a1), D - C - 0.04, &x, &z);
                /* (its sides 3 cm inside the side beams, clear of their capping's lip, from the wall to the front's back; the
                 * front between them, its ends 5 mm into theirs) */
                enclose(d, K, BKC_BOXED, &L, x, z, nx, nz, a1 - a0 - 2.0 * C - 0.075, F, 0, yh);
                const double ow = D - C - 0.04 - 0.5 * HB_SHEET - 0.01;
                fr_at(K, s, a0 + C + 0.03, 0.01 + 0.5 * ow, &x, &z);
                panel(d, PMK_R_ENC_SHEET, L.sheet, x, z, F, -nz, nx, ow, yh - F, -0.5 * HB_SHEET);
                fr_at(K, s, a1 - C - 0.03, 0.01 + 0.5 * ow, &x, &z);
                panel(d, PMK_R_ENC_SHEET, L.sheet, x, z, F, nz, -nx, ow, yh - F, -0.5 * HB_SHEET);
                if (k == k1) {   /* the lean-to roof, from the wall down and out over the frame (lean_roof's, along any wall) */
                    const double len = sqrt((D + 0.12) * (D + 0.12) + 0.15 * 0.15);
                    const double ey[3] = { nx * (D + 0.12) / len, -0.15 / len, nz * (D + 0.12) / len }, ex[3] = { nz, 0.0, -nx };
                    fr_at(K, s, a0 + 0.03, 0.0, &x, &z);
                    const double p[3] = { x, yh + 0.15, z };
                    push_xy(d, p, ex, ey);
                    pm_scale(d->pm, (float)(a1 - a0 - 0.06), (float)len, 1.0f);
                    place(d, PMK_R_ENC_SHEET, L.sheet);
                    hc_pop(d);
                }
            } else {
                /* (the owner's door out to it, knocked through the wall: between a back stack's two windows, on an end its middle) */
                double x, z;
                fr_at(K, s, 0.5 * (a0 + a1), 0.0, &x, &z);
                push_face(d, x, F, z, nx, nz);
                hk_door(d->pm, HK_DOOR_UPVC, HK_CASE_NONE, 0.9f, 2.05f, -0.03f);
                hc_pop(d);
                frame_rail(K, s, a0 + C, F, D - 0.5 * C, 1, a1 - a0 - 2.0 * C);
                frame_rail(K, s, a0 + 0.5 * C, F, 0.05, 0, D - C - 0.05);
                frame_rail(K, s, a1 - 0.5 * C, F, 0.05, 0, D - C - 0.05);
            }
        }
        hc_done(d);
    }
}

/* --------------------------------------------------------------- balconies --- */

/* HM8b1's balcony q of face f at storey k (its bays i0..i1; a strip's flat's): what its owner did to it */
static void balcony_at(KLay *K, int f, const HBlkBalc *B, int k, int i0, int i1, double xa, double xb) {
    DC *d = K->d;
    const HGraph *g = K->g;
    const HBlock *b = K->b;
    const HVol *m = K->m;
    const int change = home_block_balc_change(g, f, k, i0, i1, B->corner);
    const uint32_t h = owner(g, f, i0, k);
    const Look L = owner_look(K, h);
    const double dy = dyu(d, B->unit), F = K->F[k] + dy, sh = home_block_storey_h(g, k);
    const double zw = f ? m->z1 : m->z0, out = f ? 1.0 : -1.0, D = b->balcD, mz = out;
    const int carved = home_block_balc_carved(b->balc), top = k == b->secS[B->unit] - 1 || k == K->S - 1;
    hc_begin(d, B->unit);
    if (change == BKC_NONE) {
        /* bare lines on an open one (Central Europe, Africa: the laundry later) */
        if (K->P->lines > 0.0f && !K->lean && kf(h, 0x2201u) < K->P->lines && xb - xa > 1.2) {
            const double y = carved ? F + sh - 0.45 : F - BALC_DROP + 1.95, dep = carved ? D - 0.2 : D - 0.25;
            for (int q = 0; q < 3; ++q) {
                const double z = zw + out * (carved ? -(0.15 + dep * (q + 0.5) / 3.0) : 0.15 + dep * (q + 0.5) / 3.0);
                const double p[3] = { xa + 0.08, y, z }, dir[3] = { 1.0, 0.0, 0.0 };
                hc_push_along(d, p, dir);
                pm_scale(d->pm, (float)(xb - xa - 0.16), 0.8f, 1.0f);
                place(d, PMK_R_LINE, 0);
                hc_pop(d);
            }
        }
        hc_done(d);
        return;
    }
    if (change == BKC_AWNING) {
        /* canvas from under the slab above (or the wall at the top) over the balcony, whole metres (C8); on a projecting
         * balcony from the slab's edge above, falling steeply to arms on the rail */
        const double n = floor(xb - xa - 0.1);
        if (n >= 1.0) {
            /* (from under the slab above at its edge, out over the front, as Athens's; carved: under the band over the mouth) */
            const double c = 0.5 * (xa + xb), y = carved ? F + sh - 0.17 : (top ? F + 2.55 : K->F[k + 1] + dy - BALC_DROP - BALC_SLAB - 0.03);
            const double mm[2] = { 0.0, out }, ee[2] = { -out, 0.0 };
            const int drop = !carved && !top;
            const double at = out * (carved || top ? zw : zw + out * (D - 0.05));
            const double s0 = ee[0] * (c - 0.5 * n), s1 = ee[0] * (c + 0.5 * n);
            const double L2 = hc_push_run_wall(d, mm, ee, at, fmin(s0, s1), fmax(s0, s1), y, 0.0);
            /* (a projecting balcony's falls steeply from the slab's edge above, its arms down on the rail, a metre over its
             * floor: the module's arm 0.95 m long, so drawn taller and shallower) */
            if (drop) pm_scale(d->pm, 1.0f, (float)fmin(2.0, fmax(1.0, (y - (F - BALC_DROP + 1.0)) / 0.95)), 0.65f);
            d->pm->part = d->part[d->unit];
            hk_run(d->pm, PMK_H_AWNING, (float)L2, 1.0f);
            hc_pop(d);
        }
        hc_done(d);
        return;
    }
    if (carved) {
        /* across each bay's mouth, just inside the face; a loggia's wall is its front to a metre */
        for (int i = i0; i < i1; ++i) {
            const double bx = m->x0 + i * b->bay;
            const double x0 = fmax(B->x0, bx + 0.18), x1 = fmin(B->x1, bx + b->bay - 0.18);
            if (x1 - x0 < 0.8) continue;
            const double z = zw - out * 0.06, y0 = F + 0.02, y1 = F + sh - 0.25;
            const int loggia = b->balc == BLKB_LOGGIA;
            enclose(d, K, change, &L, 0.5 * (x0 + x1), z, 0.0, mz, x1 - x0 - 0.02, loggia ? F + 1.0 : y0, loggia, y1);
        }
        hc_done(d);
        return;
    }
    /* a slab out of the wall: round its front edge and back up each side to the wall */
    const double y1 = F - BALC_DROP, zf = zw + out * D;
    const double yTop = top ? y1 + 2.45 : K->F[k + 1] + dy - BALC_DROP - BALC_SLAB;
    double ylo = y1;
    int solid = 0;
    if (b->balc == BLKB_FRONT) { ylo = y1 + BLK_UPSTAND; solid = 1; }
    else if (b->balc == BLKB_STRIP) { ylo = y1 + 0.45; solid = 0; }
    const double zi = zf - out * 0.06;   /* (on the slab, inside its edge: over an upstand its middle) */
    enclose(d, K, change, &L, 0.5 * (xa + xb), zi, 0.0, mz, xb - xa - 0.04, ylo, solid, yTop);
    /* (each side from 2 cm off the wall to the front's frame's back: their sills and heads butt, never overlap) */
    const double sw = fabs(zi - zw) - 0.02 - 0.5 * HB_FRAME;
    for (int s = 0; s < 2; ++s) {
        const double x = s ? xb - 0.06 : xa + 0.06, zc = zw + out * (0.02 + 0.5 * sw);
        enclose(d, K, change, &L, x, zc, s ? 1.0 : -1.0, 0.0, sw, ylo, solid, yTop);
    }
    if (top && change != BKC_GRILLED) lean_roof(d, &L, xa - 0.05, xb + 0.05, zw, out, D, yTop);
    hc_done(d);
}

/* every balcony's owners: a strip's each flat's, the rest each stack's own */
static void balconies(KLay *K) {
    const HBlock *b = K->b;
    const HVol *m = K->m;
    if (b->balc == BLKB_NONE) return;
    for (int f = 0; f < 2; ++f)
        for (int q = 0; q < K->nbl[f]; ++q) {
            const HBlkBalc *B = &K->bl[f][q];
            for (int k = 1; k < K->S && k < b->secS[B->unit]; ++k) {   /* (HM9a1: to its wing's top) */
                if (b->balc != BLKB_STRIP) { balcony_at(K, f, B, k, B->i0, B->i1, B->x0, B->x1); continue; }
                /* a strip's flats: its bays grouped by flat */
                int i = B->i0;
                while (i < B->i1) {
                    int s0, p0, s1, p1;
                    const int u0 = home_block_flat(K->g, i, &s0, &p0);
                    int j = i + 1;
                    while (j < B->i1) {
                        const int u1 = home_block_flat(K->g, j, &s1, &p1);
                        if (u1 != u0 || s1 != s0 || p1 != p0) break;
                        j++;
                    }
                    const double xa = fmax(B->x0, m->x0 + i * b->bay), xb = fmin(B->x1, m->x0 + j * b->bay);
                    balcony_at(K, f, B, k, i, j, xa, xb);
                    i = j;
                }
            }
        }
}

/* ---------------------------------------------------------------- windows --- */

/* what each window's owner set on it, and whether they have a condenser (rows; clustered later) */
static void window_draws(KLay *K) {
    const Ctx *C = K->d->C;
    const HBlock *b = K->b;
    const BKitProf *P = K->P;
    for (int wi = 0; wi < C->nwin; ++wi) {
        const HsWin *w = &C->win[wi];
        if (!w->bkind || w->bkind == HBW_FRENCH) continue;
        const int f = win_face(w), k = w->storey;
        if (f == 1 && framed_at(K, w->bbay, k)) continue;   /* HM9a3: behind an owner's room or deck on its frame */
        const uint32_t h = owner(K->g, f, w->bbay >= 0 ? w->bbay : -(int)(1 + floor(fabs(w->a0))), k);
        const uint32_t hw = hash_combine(h, (uint32_t)wi * 0x9E37u + 17u);
        const int open = f >= 2 || face_open(K, f, k), gallery = w->bkind == HBW_GALLERY;
        const float low = k == 0 ? (K->kit == BKIT_SSA ? 1.5f : 1.2f) : k == 1 ? 1.15f : 1.0f;   /* (bars the more the lower) */
        float pc = P->winCage * K->poor, pg = P->winGrille * K->poor * low, pb = P->winBox * K->poor, pa = P->winAc * K->rich;
        if (!open || gallery) { pg += pc + pb; pc = pb = 0.0f; pa = 0.0f; }
        if (b->hoods != BLKH_NONE) { pg += pc + pb; pc = pb = 0.0f; }   /* (a hood's fins or a sunshade over it: flush) */
        const float r = kf(hw, 0x3101u);
        if (r < pc) K->wk[wi] = WK_CAGE;
        else if (r < pc + pb) K->wk[wi] = WK_BOX;
        else if (r < pc + pb + pg) K->wk[wi] = K->kit == BKIT_SAS && kf(hw, 0x3102u) < 0.5f ? WK_ORN : WK_GRILLE;
        /* (the user, 2026-12-14: no window units, the aircon set has none: that owner hangs the set's condenser under the sill
         * instead; still counted as WK_WAC's owners) */
        const int wac = r >= pc + pb + pg && r < pc + pb + pg + pa;
        if (g_stats) { g_stats->windows++; g_stats->open += open && !gallery; g_stats->wk[wac ? WK_WAC : K->wk[wi]]++; }
        if (wac && k >= 1) K->ac[wi] = w->y0 - w->floorY >= 0.75 ? AC_UNDER : AC_WANT;
        /* a condenser: a flat's share at this window (two a flat); none on a gallery's face or the ground's */
        else if (open && !gallery && k >= 1 && !wac && kf(hw, 0x3103u) < 0.5f * P->ac * K->rich) {
            const double room = 0.5 * (b->bay - w->w);
            /* (HM9a3: never beside a window between deep fins) */
            if (f < 2 && b->hoods == BLKH_NONE && room >= HR_AC_W + 0.25 && !(f == 1 && home_block_fins(b))) K->ac[wi] = kf(hw, 0x3104u) < 0.5f ? AC_LEFT : AC_RIGHT;
            else if (w->y0 - w->floorY >= 0.75) K->ac[wi] = AC_UNDER;
            else K->ac[wi] = AC_WANT;
        }
    }
}

/* a condenser on its brackets with its foot at y, its middle at s along wall (m, e, at); its line set up beside it (lines
 * long, its axis lo along the wall from s, on side's side: lo 0 the row's own, just past the casing's end) and its drip */
static void condenser(KLay *K, int u, const double m[2], const double e[2], double at, double s, double y, double lines, int side, double lo) {
    DC *d = K->d;
    const double x = m[0] * at + e[0] * s, z = m[1] * at + e[1] * s;
    hc_begin(d, u);
    push_face(d, x, y, z, m[0], m[1]);
    place(d, PMK_R_AC_BRACKET, 0);
    pm_translate(d->pm, 0.0f, 0.0f, HR_AC_GAP);
    place(d, PMK_R_AIRCON, 0);   /* (the street's aircon.glb in the city, as on the houses: homes.c; the user, 2026-12-14) */
    hc_pop(d);
    if (lines > 0.3 && !K->lean) {
        const double ls = s + side * (lo > 0.0 ? lo : 0.5 * HR_AC_W + 0.07);
        push_face(d, m[0] * at + e[0] * ls, y + 0.12, m[1] * at + e[1] * ls, m[0], m[1]);
        pm_scale(d->pm, 1.0f, (float)lines, 1.0f);
        place(d, PMK_R_LINESET, 0);
        hc_pop(d);
    }
    hc_done(d);
    /* its drip, from the drain at the end away from its lines (the shell's stain face) */
    Ctx *C = d->C;
    GROW(C->drip, C->ndrip, C->capdrip);
    HsDrip *dr = &C->drip[C->ndrip++];
    dr->unit = (int8_t)u; dr->kind = HSD_AC; dr->w = DRIP_W;
    dr->m[0] = m[0]; dr->m[1] = m[1]; dr->e[0] = e[0]; dr->e[1] = e[1]; dr->at = at;
    dr->a0 = s - side * (0.5 * HR_AC_W - 0.12) - 0.5 * DRIP_W;
    dr->y = y;
    dr->c0 = s - 0.5 * HR_AC_W; dr->c1 = s + 0.5 * HR_AC_W; dr->top = y + HR_AC_H;
}

/* G2: condensers clustered up a section's lift bay, back (and front where it takes them), the flats' that want one in order;
 * those that do not fit stay under their windows */
static void clusters(KLay *K) {
    if (!K->P->cluster) return;
    const Ctx *C = K->d->C;
    const HBlock *b = K->b;
    const HVol *m = K->m;
    for (int u = 0; u < K->g->nunit; ++u) {
        int c0, c1;
        core_bays(K->g, u, &c0, &c1);
        const int iL = c1 > c0 ? c1 : -1;
        if (iL < 0 || iL >= K->nb) continue;
        const double mid = m->x0 + (iL + 0.5) * b->bay;
        const double pitch = fmin(0.9, 0.5 * (b->bay - 0.36 - HR_AC_W));
        const int cols = pitch >= HR_AC_W + 0.04 ? 3 : 2;
        const double dy = dyu(K->d, u);
        for (int k = 1; k < K->S; ++k) {
            const int fronts = b->access != BLKA_TOWER && face_open(K, 0, k);
            const int slots = cols * 2 * (1 + fronts);
            int used = 0;
            for (int wi = 0; wi < C->nwin && used < slots; ++wi) {
                const HsWin *w = &C->win[wi];
                if (w->storey != k || !K->ac[wi] || w->bbay < 0 || unit_of_x(K->g, m->x0 + (w->bbay + 0.5) * b->bay) != u) continue;
                const int sl = used++;
                const int f = (sl / cols) % (1 + fronts) == 0 ? 1 : 0, row = sl / (cols * (1 + fronts)), col = sl % cols;
                const double M[2] = { 0.0, f ? 1.0 : -1.0 }, E[2] = { f ? -1.0 : 1.0, 0.0 }, at = f ? m->z1 : -m->z0;
                const double x = cols == 3 ? mid + (col - 1) * pitch : mid + (col ? 0.5 : -0.5) * (pitch + 0.05);
                const double y = K->F[k] + dy + (row ? 1.55 : 0.45);
                /* its lines up the gap towards the next column (+x; one set a gap, in its middle): three columns' last
                 * has none (they go into the wall behind it), two columns' last runs its own up its outer end */
                const double gap = cols == 3 ? 0.5 * pitch : 0.5 * (pitch + 0.05);
                const int last = col == cols - 1, side = E[0] > 0.0 ? 1 : -1;   /* (+x along the wall) */
                condenser(K, u, M, E, at, E[0] * x, y, last && cols == 3 ? 0.0 : 0.45, side, last ? 0.0 : gap);
                K->ac[wi] = AC_CLUSTER;
                if (g_stats) g_stats->acCluster++;
            }
        }
    }
}

static void windows(KLay *K) {
    DC *d = K->d;
    const Ctx *C = d->C;
    const HBlock *b = K->b;
    const BKitProf *P = K->P;
    double aim[2], el = 0.0;
    const int dishes = P->dish > 0.0f && !K->lean && hc_dish_aim(K->g, aim, &el);
    for (int wi = 0; wi < C->nwin; ++wi) {
        const HsWin *w = &C->win[wi];
        if (!w->bkind || w->bkind == HBW_FRENCH) continue;
        const int f = win_face(w), k = w->storey, u = w->unit >= 0 ? w->unit : 0;
        if (f == 1 && framed_at(K, w->bbay, k)) continue;   /* HM9a3 */
        const uint32_t hw = hash_combine(owner(K->g, f, w->bbay >= 0 ? w->bbay : -(int)(1 + floor(fabs(w->a0))), k), (uint32_t)wi * 0x9E37u + 17u);
        const double c = w->a0 + 0.5 * w->w, x = w->m[0] * w->at + w->e[0] * c, z = w->m[1] * w->at + w->e[1] * c;
        const double gh = w->y1 - w->y0;
        hc_begin(d, u);
        switch (K->wk[wi]) {
        case WK_CAGE: case WK_BOX:
            push_face(d, x, w->y0, z, w->m[0], w->m[1]);
            pm_translate(d->pm, 0.0f, -0.15f, 0.0f);
            pm_scale(d->pm, (float)(w->w + 0.3), (float)(gh + 0.3), 1.0f);
            place(d, PMK_H_CAGE, d->part[u]);
            hc_pop(d);
            if (K->wk[wi] == WK_BOX) {
                /* A23: a tin hood over the cage */
                const double L = hc_push_run_wall(d, w->m, w->e, w->at, w->a0 - 0.3, w->a0 + w->w + 0.3, w->y1 + 0.32, 0.0);
                d->pm->part = d->part[u];
                hk_run(d->pm, PMK_H_AWNING_TIN, (float)L, 1.0f);
                hc_pop(d);
            }
            break;
        case WK_GRILLE: {
            const Look L = owner_look(K, hw);
            panel(d, PMK_R_BARS, L.bars, x, z, w->y0 - 0.04, w->m[0], w->m[1], w->w + 0.08, gh + 0.08, 0.0);
            break;
        }
        case WK_ORN:
            push_face(d, x, w->y0, z, w->m[0], w->m[1]);
            pm_translate(d->pm, 0.0f, -0.04f, 0.0f);
            pm_scale(d->pm, (float)(w->w + 0.08), (float)(gh + 0.08), 1.0f);
            place(d, PMK_H_GRILLE_ORN, d->part[u]);
            hc_pop(d);
            break;
        default: break;
        }
        hc_done(d);
        /* its condenser in a row: under the sill, or beside the window on the pier */
        if (g_stats) { g_stats->acRow += K->ac[wi] >= AC_UNDER && K->ac[wi] <= AC_RIGHT; g_stats->acLost += K->ac[wi] == AC_WANT; }
        if (K->ac[wi] == AC_UNDER) {
            const double y = w->y0 - 0.1 - HR_AC_H;
            const int side = kf(hw, 0x3301u) < 0.5f ? -1 : 1;
            condenser(K, u, w->m, w->e, w->at, c, y, K->wk[wi] == WK_CAGE || K->wk[wi] == WK_BOX ? 0.0 : w->y0 + 0.35 - y - 0.12, side, 0.0);
        } else if (K->ac[wi] == AC_LEFT || K->ac[wi] == AC_RIGHT) {
            const int s = K->ac[wi] == AC_LEFT ? -1 : 1;
            const double sc = s < 0 ? w->a0 - 0.12 - 0.5 * HR_AC_W : w->a0 + w->w + 0.12 + 0.5 * HR_AC_W;
            condenser(K, u, w->m, w->e, w->at, sc, w->y0 + 0.05, 0.9, -s, 0.0);
        }
        /* poles out of the window under its sill (A14; bare), where nothing hangs there */
        if (P->poles > 0.0f && !K->lean && k >= 1 && f < 2 && face_open(K, f, k) && w->bkind == HBW_FLAT && K->ac[wi] != AC_UNDER &&
            K->wk[wi] != WK_CAGE && K->wk[wi] != WK_BOX && kf(hw, 0x3401u) < P->poles) {
            hc_begin(d, u);
            push_face(d, x, w->y0, z, w->m[0], w->m[1]);
            place(d, PMK_R_POLES, 0);
            hc_pop(d);
            hc_done(d);
        }
        /* a dish on its arm over the window (facing the satellite; nothing on the window over it) */
        if (dishes && k >= 1 && w->bkind == HBW_FLAT && f < 2 && face_open(K, f, k) && b->hoods == BLKH_NONE &&
            w->m[0] * aim[0] + w->m[1] * aim[1] > -0.17 && kf(hw, 0x3501u) < 0.5f * P->dish) {
            const int up = k + 1 < K->S && w->bbay >= 0 ? K->winAt[at_idx(K, f, w->bbay, k + 1)] : -1;
            if (up < 0 || K->ac[up] != AC_UNDER) {
                const float size = kf(hw, 0x3502u) < 0.5f ? 0.45f : 0.6f;
                const double y = w->y1 + 0.18, cy = y + HR_DISH_ARM_Y - 0.06;
                const double cx = x + w->m[0] * HR_DISH_ARM_Z, cz = z + w->m[1] * HR_DISH_ARM_Z;
                hc_begin(d, u);
                push_face(d, x, y, z, w->m[0], w->m[1]);
                place(d, PMK_R_DISH_ARM, 0);
                hc_pop(d);
                hc_done(d);
                const double p[3] = { cx, cy, cz };
                hc_dish_place(d, u, p, aim, el, size);
            }
        }
    }
}

/* -------------------------------------------------------------------- roofs --- */

typedef struct RBox { double x0, z0, x1, z1; } RBox;
typedef struct Deck { double x0, x1, z0, z1, y; RBox ban[8]; int nban; RBox used[160]; int nused; } Deck;
static int deck_free(const Deck *k, double x0, double z0, double x1, double z1) {
    if (x0 < k->x0 || x1 > k->x1 || z0 < k->z0 || z1 > k->z1) return 0;
    for (int i = 0; i < k->nban; ++i) if (x0 < k->ban[i].x1 && x1 > k->ban[i].x0 && z0 < k->ban[i].z1 && z1 > k->ban[i].z0) return 0;
    for (int i = 0; i < k->nused; ++i) if (x0 < k->used[i].x1 && x1 > k->used[i].x0 && z0 < k->used[i].z1 && z1 > k->used[i].z0) return 0;
    return 1;
}
static void deck_take(Deck *k, double x0, double z0, double x1, double z1) {
    if (k->nused < 160) { RBox r = { x0, z0, x1, z1 }; k->used[k->nused++] = r; }
}
/* section u's deck inside its parapets, clear of its overrun and the plant enclosure (as the shell lays them) */
static int section_deck(const KLay *K, int u, Deck *k) {
    const HGraph *g = K->g;
    const HBlock *b = K->b;
    const HVol *m = K->m;
    memset(k, 0, sizeof(*k));
    k->x0 = fmax(g->unit[u].x0 + 0.3, m->x0 + PARAPET_W + 0.35);
    k->x1 = fmin(g->unit[u].x1 - 0.3, m->x1 - PARAPET_W - 0.35);
    if (b->facet) {   /* (HM9a2a: a facet's roof is a trapezoid: the rectangle its short face leaves) */
        double ra, re;
        home_block_run(g, b->mitBack ? m->z0 : m->z1, &ra, &re);
        k->x0 = fmax(k->x0, ra + PARAPET_W + 0.35);
        k->x1 = fmin(k->x1, re - PARAPET_W - 0.35);
    }
    k->z0 = m->z0 + PARAPET_W + 0.35;
    k->z1 = m->z1 - PARAPET_W - 0.35;
    if (b->arm[0] > 0.0f && k->x0 < m->x0 + b->armW) k->z1 = fmin(k->z1, m->z1 - 0.3);
    k->y = K->F[b->secS[u] < K->S ? b->secS[u] : K->S] + dyu(K->d, u);   /* (HM9a1: its wing's roof) */
    if (b->setback > 0.0f) k->z1 = m->z1 - b->setback * (b->secS[u] - b->setFrom) - PARAPET_W - 0.35;   /* (a terrace's top storey) */
    const double cw = home_block_core_w(b), zc = 0.5 * (m->z0 + m->z1);
    for (int q = 0; q < g->nunit && k->nban < 6; ++q) {
        if (!b->lift && b->access != BLKA_WALKUP) break;
        RBox r = { b->cx[q] - 0.5 * cw - 0.3, zc - 2.0, b->cx[q] + 0.5 * cw + 0.3, zc + 2.0 };
        if (b->crown) { r.x0 -= 1.8; r.x1 += 1.8; r.z0 -= 1.8; r.z1 += 1.8; }   /* (HM9a1: the crown's plant room, wider) */
        if (b->tower) { r.x0 -= 0.4; r.x1 += 0.4; r.z0 = m->z0 + 0.4; r.z1 = m->z1 - 0.4; }   /* (HM9a2a: a service tower) */
        k->ban[k->nban++] = r;
    }
    if (b->plant) {
        const double xc = 0.5 * (m->x0 + m->x1), hw = fmin(4.0, 0.25 * (m->x1 - m->x0)), hd = fmin(2.8, 0.3 * (m->z1 - m->z0));
        double x = xc;
        for (int q = 0; q < g->nunit; ++q)
            if (fabs(x - b->cx[q]) < 0.5 * cw + hw + 0.4) x = b->cx[q] + (x >= b->cx[q] ? 1.0 : -1.0) * (0.5 * cw + hw + 0.5);
        RBox r = { x - hw - 0.4, zc - hd - 0.4, x + hw + 0.4, zc + hd + 0.4 };
        k->ban[k->nban++] = r;
    }
    return k->x1 - k->x0 > 2.0 && k->z1 - k->z0 > 2.0;
}

/* the flats a section has (both faces, its storeys of flats) */
static int section_flats(const KLay *K, int u) {
    int bays = 0;
    for (int i = 0; i < K->nb; ++i)
        if (!K->core[i] && unit_of_x(K->g, K->m->x0 + (i + 0.5) * K->b->bay) == u) bays++;
    const int storeys = K->S - (K->b->ground != BLKG_FLATS ? 1 : 0);
    return (bays + 1) / 2 * 2 * (storeys > 0 ? storeys : 1);
}

static void tank_at(KLay *K, int u, double x, double y, double z, int kind, float size, float stand) {
    DC *d = K->d;
    hc_begin(d, u);
    const double p[3] = { x, y, z };
    if (kind == BT_FIBRE) {   /* (on its own bearers on the deck) */
        (void)stand;
        hc_push_wall(d, p, 0.0, -1.0);
        place(d, PMK_R_TANK_FIBRE, 0);
        hc_pop(d);
    } else {
        hc_push_wall(d, p, 0.0, -1.0);
        d->pm->part = d->part[u];
        hr_tank(d->pm, kind == BT_STEEL ? 1 : 0, size, stand);
        hc_pop(d);
    }
    hc_done(d);
}

static void roofs(KLay *K) {
    DC *d = K->d;
    const HGraph *g = K->g;
    const BKitProf *P = K->P;
    const HVol *m = K->m;
    const double zc = 0.5 * (m->z0 + m->z1);
    /* NA's timber water towers in the old cities (north of 37 N, east of 100 W) or when the harness asks for its kit */
    const int towers = K->kit == BKIT_NA && ((g->lat >= 37.0f && g->lon >= -100.0f && g->lon < -30.0f) || g_force_kit == BKIT_NA);
    double aim[2], el = 0.0;
    const int roofDish = (K->kit == BKIT_MENA || K->kit == BKIT_SAS) && !K->lean && hc_dish_aim(g, aim, &el);
    for (int u = 0; u < g->nunit; ++u) {
        Deck k;
        if (!section_deck(K, u, &k)) continue;
        const uint32_t h = kh(g, 0x7A00u, (uint32_t)u);
        /* a water tower, or two on a long section */
        if (towers && (u == 0 || kf(h, 1u) < 0.6f)) {
            const double r = 0.5 * HB_WT_FRAME + 0.45;
            for (int t = 0; t < 8; ++t) {
                const double x = k.x0 + r + (k.x1 - k.x0 - 2.0 * r) * kf(h, 10u + (uint32_t)t), z = zc + (kf(h, 30u + (uint32_t)t) - 0.5) * fmax(0.0, k.z1 - k.z0 - 2.0 * r);
                if (!deck_free(&k, x - r, z - r, x + r, z + r)) continue;
                hc_begin(d, u);
                const double p[3] = { x, k.y, z };
                hc_push_wall(d, p, 0.0, -1.0);
                place(d, PMK_R_WT_FRAME, 0);
                pm_translate(d->pm, 0.0f, HB_WT_LEGS + 0.18f, 0.0f);
                place(d, PMK_R_WT_TANK, 0);
                hc_pop(d);
                hc_done(d);
                deck_take(&k, x - r, z - r, x + r, z + r);
                break;
            }
        }
        /* NW's solar canopy over the deck's front on half its blocks (S1, S2), tanks under it */
        if (P->solar && kf(kh(g, 0x7A01u, 0u), 1u) < 0.5f) {
            const double w = fmin(7.5, k.x1 - k.x0 - 0.4), dep = fmin(4.5, zc - 2.0 - k.z0 - 0.2);
            if (w >= 3.0 && dep >= 2.4 && deck_free(&k, k.x0 + 0.2, k.z0, k.x0 + 0.2 + w, k.z0 + dep)) {
                const double p[3] = { k.x0 + 0.2 + 0.5 * w, k.y, k.z0 + 0.5 * dep };
                hc_begin(d, u);
                hc_push_wall(d, p, 0.0, 1.0);
                d->pm->part = d->part[u];
                hr_solar_canopy(d->pm, (float)w, (float)dep, 2.4f, 0.25f, kf(h, 2u) < 0.5f, NULL);
                hc_pop(d);
                hc_done(d);
                deck_take(&k, k.x0 + 0.2, k.z0, k.x0 + 0.2 + w, k.z0 + dep);
            }
        }
        /* tanks: a few a section, or a share a flat in rows along the parapets and across the deck (A22) */
        if (P->tank != BT_NONE && !towers) {
            int want = P->tanks > 0.0f ? (int)floor(section_flats(K, u) * P->tanks * (0.8f + 0.4f * kf(h, 3u)) + 0.5f) : 2 + (int)(kf(h, 4u) * 1.999f);
            if (want > 150) want = 150;
            const int kind = P->tank == BT_ROWS ? BT_POLY : (K->kit == BKIT_MENA && kf(h, 5u) < 0.5f) ? BT_POLY : P->tank;
            const float size = kind == BT_POLY ? (P->tanks > 0.0f ? 0.7f + 0.2f * kf(h, 6u) : 1.0f) : kind == BT_STEEL ? 0.9f : 1.0f;
            const float stand = P->stand > 0.0f ? P->stand * (0.85f + 0.3f * kf(h, 7u)) : 0.0f;
            const double hx = kind == BT_FIBRE ? 0.5 * HB_FIBRE_W + 0.1 : fmax(0.5 * HR_TANK_D * size, stand > 0.3f ? 0.5 * HR_STAND_W : 0.0) + 0.08;
            const double hz = kind == BT_FIBRE ? 0.5 * HB_FIBRE_D + 0.1 : hx;
            /* rows from the back parapet and the front, then inward */
            for (int row = 0; row < 12 && want > 0; ++row) {
                const int back = row % 2 == 0;
                const double z = back ? k.z1 - hz - (row / 2) * (2.0 * hz + 0.15) : k.z0 + hz + (row / 2) * (2.0 * hz + 0.15);
                if (z - hz < k.z0 || z + hz > k.z1) break;
                if (P->tanks <= 0.0f && !back) continue;   /* (a few: along the back) */
                for (double x = k.x0 + hx; x + hx <= k.x1 && want > 0; x += 2.0 * hx + (P->tanks > 0.0f ? 0.12 : 1.4)) {
                    if (!deck_free(&k, x - hx, z - hz, x + hx, z + hz)) continue;
                    tank_at(K, u, x, k.y, z, kind, size, stand);
                    deck_take(&k, x - hx, z - hz, x + hx, z + hz);
                    want--;
                }
            }
        }
        /* Central Europe's aerials along the parapets */
        if (P->aerials && !K->lean) {
            const int n = 2 + (int)(kf(h, 8u) * 2.999f);
            for (int t = 0; t < n; ++t) {
                const double x = k.x0 + 0.3 + (k.x1 - k.x0 - 0.6) * kf(h, 50u + (uint32_t)t), z = t & 1 ? k.z1 - 0.25 : k.z0 + 0.25;
                if (!deck_free(&k, x - 0.25, z - 0.25, x + 0.25, z + 0.25)) continue;
                hc_begin(d, u);
                const double p[3] = { x, k.y, z };
                hc_push_wall(d, p, 0.0, t & 1 ? 1.0 : -1.0);
                pm_rotate_y(d->pm, (float)((kf(h, 60u + (uint32_t)t) - 0.5) * 1.2));
                place(d, kf(h, 70u + (uint32_t)t) < 0.7f ? PMK_R_AERIAL_YAGI : PMK_R_AERIAL_CROSS, 0);
                hc_pop(d);
                hc_done(d);
                deck_take(&k, x - 0.25, z - 0.25, x + 0.25, z + 0.25);
            }
        }
        /* MENA's and South Asia's dishes in a group on the roof */
        if (roofDish) {
            const int n = 2 + (int)(kf(h, 9u) * (K->kit == BKIT_MENA ? 4.999f : 2.999f));
            for (int t = 0, put = 0; t < 16 && put < n; ++t) {
                const double x = k.x0 + 0.6 + (k.x1 - k.x0 - 1.2) * kf(h, 80u + (uint32_t)t), z = k.z0 + 0.6 + (k.z1 - k.z0 - 1.2) * kf(h, 100u + (uint32_t)t);
                if (!deck_free(&k, x - 0.55, z - 0.55, x + 0.55, z + 0.55)) continue;
                hc_begin(d, u);
                const double p[3] = { x, k.y, z };
                hc_push_wall(d, p, 0.0, -1.0);
                place(d, PMK_R_DISH_FOOT, 0);
                hc_pop(d);
                hc_done(d);
                const double c[3] = { x, k.y + HR_DISH_FOOT_H, z };
                hc_dish_place(d, u, c, aim, el, kf(h, 120u + (uint32_t)t) < 0.5f ? 0.6f : 0.8f);
                deck_take(&k, x - 0.55, z - 0.55, x + 0.55, z + 0.55);
                put++;
            }
        }
    }
}

/* -------------------------------------------------------------------- faces --- */

/* a straight run of the gas main from a to b (the row's frame, axis-aligned) */
static void gas_run(DC *d, const double a[3], const double b[3]) {
    const double v[3] = { b[0] - a[0], b[1] - a[1], b[2] - a[2] };
    const double L = sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
    if (L < 0.02) return;
    const double ex[3] = { v[0] / L, v[1] / L, v[2] / L };
    const int vert = fabs(ex[1]) > 0.9;
    const double ey[3] = { vert ? 1.0 : 0.0, vert ? 0.0 : 1.0, 0.0 };
    push_xy(d, a, ex, ey);
    pm_scale(d->pm, (float)L, 1.0f, 1.0f);
    place(d, PMK_R_GAS_MAIN, 0);
    hc_pop(d);
}
/* a bend at corner c (where the straight axes meet), coming in along `in` and turning along `to` */
static void gas_bend(DC *d, const double c[3], const double in[3], const double to[3]) {
    push_xy(d, c, in, to);
    place(d, PMK_R_GAS_BEND, 0);
    hc_pop(d);
}
/* a polyline of the gas main through corners p (axis-aligned turns), its bends at the corners */
static void gas_path(DC *d, const double (*p)[3], int n) {
    const double R = HB_GAS_BEND;
    for (int i = 0; i + 1 < n; ++i) {
        double a[3], b[3], v[3];
        for (int j = 0; j < 3; ++j) v[j] = p[i + 1][j] - p[i][j];
        const double L = sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
        if (L < 1e-3) continue;
        for (int j = 0; j < 3; ++j) v[j] /= L;
        const double s0 = i > 0 ? R : 0.0, s1 = i + 2 < n ? R : 0.0;
        for (int j = 0; j < 3; ++j) { a[j] = p[i][j] + v[j] * s0; b[j] = p[i + 1][j] - v[j] * s1; }
        gas_run(d, a, b);
        if (i + 2 < n) {
            double w[3];
            for (int j = 0; j < 3; ++j) w[j] = p[i + 2][j] - p[i + 1][j];
            const double L2 = sqrt(w[0] * w[0] + w[1] * w[1] + w[2] * w[2]);
            if (L2 < 1e-3) continue;
            for (int j = 0; j < 3; ++j) w[j] /= L2;
            gas_bend(d, p[i + 1], v, w);
        }
    }
}

/* A5: Central Europe's gas main along the front over the ground floor's windows, looped up over each entrance's canopy, down
 * into the ground at one end; on three blocks in four of flats over flats with canopied entrances */
static void gas_main(KLay *K) {
    const HGraph *g = K->g;
    const HBlock *b = K->b;
    const HVol *m = K->m;
    if (!K->P->gas || b->ground != BLKG_FLATS || kf(kh(g, 0x6A50u, 0u), 1u) >= 0.75f) return;
    if (b->access == BLKA_TOWER || b->access == BLKA_DIAGONAL) return;   /* (S1's towers, B4's flights on the front) */
    /* a gallery's or deck's slab over the ground floor's front: no room to loop over a door, so the main dives into the
     * ground before each entrance and comes up after it */
    const int under = (b->access == BLKA_GALLERY || b->access == BLKA_DECK) && ((K->decks >> 1) & 1u);
    for (int u = 1; u < g->nunit; ++u) if (fabs(dyu(K->d, u) - dyu(K->d, 0)) > 0.05) return;   /* (one level along) */
    const double dy = dyu(K->d, 0), F0 = K->F[0] + dy, F1 = K->F[1] + dy;
    double y = F0 + b->head + (b->hoods != BLKH_NONE ? 0.36 : 0.22);
    if (y + 0.06 > (under ? F1 - BLK_SLAB - 0.08 : F1 - 0.5 * BLK_BAND_H)) return;
    /* (a loop rises at least two bends and 10 cm over the main: a low ground storey's main, over hooded windows, is near
     * its canopy's top) */
    const double z = m->z0 - HB_GAS_Z, top = F0 + fmin(3.3, home_block_storey_h(g, 0) - 0.15);
    const double loop = fmax(top + 0.2, y + 2.0 * HB_GAS_BEND + 0.1);
    const double cw = home_block_core_w(b);
    const int downAt = b->access == BLKA_LANDINGS ? !b->escEnd : (int)(kf(kh(g, 0x6A50u, 1u), 2u) < 0.5f);
    double P[64][3];
    int n = 0;
    const double tw = b->access == BLKA_DECK ? b->towerW : 0.0;   /* (a deck's towers at its ends) */
    double xs = m->x0 + tw + 0.35, xe = m->x1 - tw - 0.35;
    if (b->facet) {   /* (HM9a2a: a facet's front run) */
        double ra, re;
        home_block_run(g, z, &ra, &re);
        xs = fmax(xs, ra + 0.35); xe = fmin(xe, re - 0.35);
        if (xe - xs < 2.0) return;
    }
    /* from the ground at the down end (or the run's end) */
    if (downAt == 0) { P[n][0] = xs; P[n][1] = dy - 0.3; P[n][2] = z; n++; }
    P[n][0] = xs; P[n][1] = y; P[n][2] = z; n++;
    /* each entrance's span, in order along, merged where two meet (one entrance to two flats, or doors side by side: one
     * loop over both, not two loops' bends in one place) */
    double S[32][2];
    int ns = 0;
    for (int u = 0; u < g->nunit && ns < 32; ++u) {
        const double xa = b->cx[u] - 0.5 * cw - 0.4 - 0.3, xb = b->cx[u] + 0.5 * cw + 0.4 + 0.3;
        if (xa < xs + 0.3 || xb > xe - 0.3) continue;
        int i = ns++;
        for (; i > 0 && S[i - 1][0] > xa; --i) { S[i][0] = S[i - 1][0]; S[i][1] = S[i - 1][1]; }
        S[i][0] = xa; S[i][1] = xb;
    }
    int nm = 0;
    for (int i = 0; i < ns; ++i) {
        if (nm && S[i][0] < S[nm - 1][1] + 0.3) { S[nm - 1][1] = fmax(S[nm - 1][1], S[i][1]); continue; }
        S[nm][0] = S[i][0]; S[nm][1] = S[i][1]; nm++;
    }
    for (int i = 0; i < nm && n < 58; ++i) {
        const double xa = S[i][0], xb = S[i][1], yl = under ? dy - 0.6 : loop;
        P[n][0] = xa; P[n][1] = y; P[n][2] = z; n++;
        P[n][0] = xa; P[n][1] = yl; P[n][2] = z; n++;
        P[n][0] = xb; P[n][1] = yl; P[n][2] = z; n++;
        P[n][0] = xb; P[n][1] = y; P[n][2] = z; n++;
    }
    P[n][0] = xe; P[n][1] = y; P[n][2] = z; n++;
    if (downAt == 1) { P[n][0] = xe; P[n][1] = dy - 0.3; P[n][2] = z; n++; }
    hc_begin(K->d, 0);
    gas_path(K->d, (const double (*)[3])P, n);
    /* its brackets back to the wall every ~2.5 m along (the pipe clip's saddle) */
    for (double x = xs + 1.0; x < xe - 0.5; x += 2.5) {
        int skip = 0;
        for (int u = 0; u < g->nunit; ++u) if (x > b->cx[u] - 0.5 * cw - 0.8 && x < b->cx[u] + 0.5 * cw + 0.8) skip = 1;
        if (skip) continue;
        const double p[3] = { x, y, z }, ex[3] = { 0.0, 1.0, 0.0 }, ey[3] = { 1.0, 0.0, 0.0 };
        push_xy(K->d, p, ex, ey);
        pm_scale(K->d->pm, 1.6f, 1.6f, HB_GAS_Z / HR_PIPE_Z);
        place(K->d, PMK_R_PIPE_CLIP, 0);
        hc_pop(K->d);
    }
    hc_done(K->d);
}

/* G3, A23: risers up piers between flats (a white soil stack, a steel supply beside it), and cable bundles sagging along the
 * floor bands, one dropping down a pier */
static void risers_cables(KLay *K) {
    DC *d = K->d;
    const HGraph *g = K->g;
    const HBlock *b = K->b;
    const HVol *m = K->m;
    const BKitProf *P = K->P;
    if (!P->risers && !P->cables) return;
    const double off = b->finish == BLKF_BRICK ? 0.26 : 0.0;   /* (beside the brick infill's piers) */
    const double y0 = b->ground == BLKG_FLATS ? 0.0 : K->F[1] - 0.1;
    for (int f = 0; f < 2; ++f) {
        if (f == 0 && (b->access == BLKA_DIAGONAL || b->access == BLKA_GALLERY || b->access == BLKA_DECK)) continue;
        if (f == 1 && b->setback > 0.0f) continue;   /* (HM9a1: a terraced back steps in a storey at a time) */
        const double zw = f ? m->z1 : m->z0, out = f ? 1.0 : -1.0;
        for (int i = 1; i < K->nb; ++i) {
            if (!P->risers || K->lean) break;
            /* at a line between two flats' bays (neither a core's), clear of the balconies */
            if (K->core[i] || K->core[i - 1] || K->balcBay[f][i] || K->balcBay[f][i - 1]) continue;
            if (f == 1 && back_line_taken(K, i)) continue;   /* (HM9a3: a fin or a frame there) */
            int s0, p0, s1, p1;
            const int u0 = home_block_flat(g, i - 1, &s0, &p0), u1 = home_block_flat(g, i, &s1, &p1);
            if (u0 == u1 && s0 == s1 && p0 == p1) continue;
            if (kf(kh(g, 0x71E0u + (uint32_t)f, (uint32_t)i), 1u) >= 0.6f) continue;
            const double x = m->x0 + i * b->bay + off, dy = dyu(d, u1);
            if (!home_block_in_run(g, zw, x - 0.35, x + 0.35, 0.05)) continue;   /* (HM9a2a) */
            const int st = bay_storeys(g, m->x0, b->bay, i - 1) < bay_storeys(g, m->x0, b->bay, i) ? bay_storeys(g, m->x0, b->bay, i - 1) : bay_storeys(g, m->x0, b->bay, i);
            const double top = (b->brut ? home_block_floor(g, st) + b->parapet : m->top) + dy + 0.15;   /* (HM9a1: the lower wing's) */
            hc_begin(d, u1);
            push_face(d, x, y0 + dy, zw + out * 0.12, 0.0, out);
            pm_scale(d->pm, 1.6f, (float)(top - y0 - dy), 1.6f);
            place(d, PMK_H_DOWNPIPE, d->part[u1]);
            hc_pop(d);
            /* the supply beside it, steel, from a storey up */
            const float sp[2][3] = { { (float)(x + 0.2 * (f ? -1.0 : 1.0)), (float)(K->F[1] + dy), (float)(zw + out * HR_PIPE_Z) },
                                     { (float)(x + 0.2 * (f ? -1.0 : 1.0)), (float)(top - 0.3), (float)(zw + out * HR_PIPE_Z) } };
            {
                const double p[3] = { sp[0][0], sp[0][1], sp[0][2] }, ex[3] = { 1.0, 0.0, 0.0 }, ey[3] = { 0.0, 1.0, 0.0 };
                push_xy(d, p, ex, ey);
                pm_scale(d->pm, 0.7f, sp[1][1] - sp[0][1], 0.7f);
                place(d, PMK_R_PIPE_FE, d->part[u1]);
                hc_pop(d);
            }
            hc_done(d);
        }
        if (!P->cables || K->lean) continue;
        /* the bundles: along each storey's band, bay line to bay line over the flats' bays, none across a balcony */
        /* (in front of the bands; the strands spread a few centimetres either way) */
        const double zc = zw + out * ((b->finish != BLKF_PANEL || b->colour == BLKC_BAND ? BLK_BAND_OUT : 0.0) + 0.06);
        for (int k = 1; k < K->S; ++k) {
            if (!face_open(K, f, k)) continue;
            if (kf(kh(g, 0xCAB0u + (uint32_t)f, (uint32_t)k), 1u) >= 0.55f) continue;
            for (int i = 0; i < K->nb; ++i) {
                if (K->core[i] || K->balcBay[f][i]) continue;
                if (f == 1 && (home_block_fins(b) || K->framed[i])) continue;   /* (HM9a3: across the fins or a frame) */
                if (k >= bay_storeys(g, m->x0, b->bay, i)) continue;   /* (HM9a1) */
                const int u = unit_of_x(g, m->x0 + (i + 0.5) * b->bay);
                const double dy = dyu(d, u), y = K->F[k] + dy + 0.02, xa = m->x0 + i * b->bay, xb = xa + b->bay;
                if (!home_block_in_run(g, zw, xa, xb, 0.05)) continue;   /* (HM9a2a) */
                const double p[3] = { xa, y, zc }, dir[3] = { 1.0, 0.0, 0.0 };
                hc_begin(d, u);
                hc_push_along(d, p, dir);
                pm_scale(d->pm, (float)(xb - xa), 0.8f + 0.6f * kf(kh(g, 0xCAB1u, (uint32_t)(i * 32 + k)), 1u), 1.0f);
                place(d, PMK_R_CABLES, 0);
                hc_pop(d);
                hc_done(d);
            }
        }
        /* one dropping down a pier from the top storey's band to the first's */
        for (int i = 1; i < K->nb; ++i) {
            if (K->core[i] || K->core[i - 1] || K->balcBay[f][i] || K->balcBay[f][i - 1]) continue;
            if (f == 1 && back_line_taken(K, i)) continue;   /* (HM9a3) */
            if (kf(kh(g, 0xCAB2u + (uint32_t)f, (uint32_t)i), 1u) >= 0.25f) continue;
            const int u = unit_of_x(g, m->x0 + (i + 0.5) * b->bay);
            const double dy = dyu(d, u), x = m->x0 + i * b->bay - off - 0.12;
            if (!home_block_in_run(g, zw, x - 0.3, x + 0.3, 0.05)) continue;   /* (HM9a2a) */
            /* (4 cm in front of the bands' bundles it crosses) */
            const double p[3] = { x, K->F[1] + dy + 0.02, zc + out * 0.04 }, dir[3] = { 0.0, 1.0, 0.0 }, side[3] = { -1.0, 0.0, 0.0 };
            hc_begin(d, u);
            push_xy(d, p, dir, side);
            const int st = bay_storeys(g, m->x0, b->bay, i - 1) < bay_storeys(g, m->x0, b->bay, i) ? bay_storeys(g, m->x0, b->bay, i - 1) : bay_storeys(g, m->x0, b->bay, i);
            pm_scale(d->pm, (float)(K->F[(st < K->S ? st : K->S) - 1] - K->F[1]), 0.4f, 1.0f);
            place(d, PMK_R_CABLES, 0);
            hc_pop(d);
            hc_done(d);
            break;
        }
    }
}

/* ------------------------------------------------------------------ driver --- */

void hs_block_kit(DC *d) {
    if (!d->g->nvol || !d->C->kit) return;
    KLay K;
    klay(&K, d);
    balconies(&K);
    frames_plan(&K);   /* HM9a3 (G1) */
    window_draws(&K);
    clusters(&K);
    windows(&K);
    frames(&K);
    roofs(&K);
    gas_main(&K);
    risers_cables(&K);
    kfree(&K);
}
