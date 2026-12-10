#include "home_internal.h"
#include "home_shell.h"
#include "house_surf.h"
#include <math.h>
#include <string.h>

/* ===========================================================================
 * Lock-up garages (residential roadmap HM7b3, ~/.claude/plans/residential-buildings.md "HM7b3")
 *
 * A row of lock-ups on a block's leftover ground (src/city/plots.c lay_lockups lays its plots, a bay each) as a graph of
 * its own: its units the bays, one volume (a garage wing, row-wide) where the walker, the grass and the overhead lines
 * meet it, and its make (HGraph.lk) by region and affluence, the HM7b board's five British courts and each region's own
 * walls, renders and shutters (the user, 2026-12-10: no new board). The shell builds it (home_shell.c shell_lockup): one
 * solid for the walls, a slab roof falling to the back, a door in each bay, shut and locked.
 * ========================================================================= */

static float lk_r(uint32_t s, uint32_t k) { return hash_float(hash_combine(s, k)); }

/* the bay (m): the region's width and depth (Britain's 2.6-2.8 by 5.2-5.5; North America's a little wider; the hot
 * regions' shutters on narrower bays) */
void home_lockup_bay(int region, uint32_t h, float *w, float *d) {
    static const float W[PLAN_REGION_COUNT][2] = {
        { 2.9f, 3.1f }, { 2.6f, 2.8f }, { 2.6f, 2.9f }, { 2.6f, 2.8f }, { 2.6f, 3.0f },
        { 2.7f, 3.0f }, { 2.8f, 3.1f }, { 2.7f, 3.0f }, { 2.7f, 3.0f } };
    const int r = region >= 0 && region < PLAN_REGION_COUNT ? region : PLAN_REGION_UK;
    *w = W[r][0] + (W[r][1] - W[r][0]) * lk_r(h, 1u);
    *d = 5.2f + 0.4f * lk_r(h, 2u);
}

/* a leftover's chance of lock-ups: Britain's garage courts most; the rest a little less (a corner left grass, a wedge) */
float home_lockup_chance(int region) {
    return region == PLAN_REGION_UK ? 0.85f : region == PLAN_REGION_NA ? 0.7f : 0.65f;
}

static uint8_t pick(const uint8_t *v, int n, float r) { int i = (int)(r * n); return v[i < n ? i : n - 1]; }

/* The row's make (HGraph.lk) by its region and its affluence. */
static void lockup_make(HGraph *g) {
    HLockup *k = &g->lk;
    const uint32_t s = hash_combine(g->seed, 0x10C9u);
    const float a = g->affluence, r0 = lk_r(s, 1u), r1 = lk_r(s, 2u), r2 = lk_r(s, 3u);
    const int poor = a < 0.35f;
    k->door = HLK_RIBBED;
    k->fall = 0.2f;
    k->top = 2.45f + 0.15f * lk_r(s, 4u);
    k->trimCol = 0;
    switch (g->region) {
    case PLAN_REGION_UK: {
        /* the board's courts: brick, painted block, pebbledash, timber-clad boards; felt over a fascia or sheet falling back */
        static const uint8_t brick[] = { 0, 1, 2, 4, 0 | HOUSE_COL_OLD }, render[] = { 0, 3, 4, 15, 2 }, block[] = { 0, 2, 3, 4, 5 };
        static const uint8_t siding[] = { 3, 10, 11, 5 };
        if (r0 < 0.40f)      { k->fin = HW_BRICK;  k->col = pick(brick, 5, r1); }
        else if (r0 < 0.65f) { k->fin = HW_BLOCK;  k->col = pick(block, 5, r1); }
        else if (r0 < 0.90f) { k->fin = HW_RENDER; k->col = pick(render, 5, r1); }
        else                 { k->fin = HW_SIDING; k->col = pick(siding, 4, r1); }
        k->roof = r2 < 0.6f ? HRM_FELT : HRM_METAL;
        k->roofCol = k->roof == HRM_METAL ? 0 : 0;
        k->door = lk_r(s, 5u) < 0.8f ? HLK_RIBBED : lk_r(s, 6u) < 0.6f ? HLK_PANEL : HLK_TIMBER;
        /* the board's greens, blues, whites, a maroon, a cream */
        static const uint8_t col[] = { 6, 7, 0, 8, 9, 6, 7, 10 };
        k->doorCol = pick(col, 8, lk_r(s, 7u));
        k->trimCol = lk_r(s, 8u) < 0.5f ? 0 : 2;
        break;
    }
    case PLAN_REGION_NA: {
        static const uint8_t block[] = { 0, 2, 5 }, siding[] = { 0, 1, 5, 9 };
        if (r0 < 0.5f)       { k->fin = HW_BLOCK;  k->col = pick(block, 3, r1); }
        else if (r0 < 0.85f) { k->fin = HW_SIDING; k->col = pick(siding, 4, r1); }
        else                 { k->fin = HW_BRICK;  k->col = 2; }
        k->roof = r2 < 0.65f ? HRM_FELT : HRM_METAL;
        k->door = lk_r(s, 5u) < 0.6f ? HLK_RIBBED : HLK_PANEL;
        static const uint8_t col[] = { 0, 1, 2, 0, 5, 11 };
        k->doorCol = pick(col, 6, lk_r(s, 7u));
        break;
    }
    case PLAN_REGION_SEU: {
        static const uint8_t render[] = { 1, 2, 5, 8, 0, 6 };
        if (r0 < 0.8f) { k->fin = HW_RENDER; k->col = pick(render, 6, r1); }
        else           { k->fin = HW_BRICK;  k->col = 7; }
        k->roof = r2 < 0.6f ? HRM_SLAB : HRM_CLAY;
        k->fall = k->roof == HRM_SLAB ? 0.08f : 0.35f;
        k->door = lk_r(s, 5u) < 0.55f ? HLK_RIBBED : HLK_SHUTTER;
        static const uint8_t col[] = { 2, 3, 4, 1, 11, 5 };
        k->doorCol = pick(col, 6, lk_r(s, 7u));
        break;
    }
    case PLAN_REGION_EAS: {
        if (r0 < 0.5f)      { k->fin = HW_BLOCK;    k->col = r1 < 0.5f ? 0 : 2; }
        else if (r0 < 0.8f) { k->fin = HW_BRICK;    k->col = 6; }
        else                { k->fin = HW_CONCRETE; k->col = 2; }
        k->roof = r2 < 0.6f ? HRM_METAL : HRM_SLAB;
        k->roofCol = 0;
        k->door = HLK_SHUTTER;
        k->doorCol = 2;
        break;
    }
    default: {
        /* South and South-East Asia, the Middle East, Africa, Latin America: block bare or rendered, clay block where poor;
         * a concrete slab or a sheet; shutters (their garages', HM6c1) */
        static const uint8_t render[] = { 0, 1, 2, 3, 8, 10, 11, 12 }, block[] = { 0, 1, 2, 5 };
        const float clay = g->region == PLAN_REGION_MENA ? 0.0f : poor ? 0.35f : 0.1f;
        if (r0 < clay)             { k->fin = HW_CLAY;   k->col = (uint8_t)(lk_r(s, 9u) * 4.0f) & 3u; }
        else if (r0 < clay + 0.4f) { k->fin = HW_BLOCK;  k->col = pick(block, 4, r1); }
        else                       { k->fin = HW_RENDER; k->col = pick(render, 8, r1); }
        k->roof = r2 < (g->region == PLAN_REGION_MENA ? 0.85f : 0.5f) ? HRM_SLAB : HRM_METAL;
        k->roofCol = k->roof == HRM_METAL ? (uint8_t)(lk_r(s, 10u) < 0.6f ? 0 : 1) : 0;
        k->fall = k->roof == HRM_SLAB ? 0.08f : 0.2f;
        k->door = HLK_SHUTTER;
        k->doorCol = (uint8_t)(lk_r(s, 7u) * 6.0f) % 6u;
        break;
    }
    }
    /* a court's doors mostly one colour; some owners' their own (fewer where kept) */
    k->odd = (uint8_t)((0.05f + 0.2f * (1.0f - a)) * 255.0f);   /* (back_lockup_1-3: one colour a row; 0 and 4 mixed, the poorer) */
}

/* The door colour of bay u (the court's, or its owner's own) */
int home_lockup_door_col(const HGraph *g, int u) {
    const uint32_t s = hash_combine(u >= 0 && u < g->nunit ? g->unit[u].seed : g->seed, 0x10CAu);
    if (hash_float(s) * 255.0f >= (float)g->lk.odd) return g->lk.doorCol;
    return (int)(hash_float(hash_combine(s, 1u)) * 11.0f);
}

void home_lockup_finish(const HGraph *g, int u, HFinish *f) {
    memset(f, 0, sizeof(*f));
    const HLockup *k = &g->lk;
    f->wall = k->fin; f->wallCol = k->col;
    f->roof = k->roof; f->roofCol = k->roofCol;
    f->flat = k->roof; f->flatCol = k->roofCol;
    f->stack = k->fin; f->stackCol = k->col;
    f->trimCol = k->trimCol;
    f->doorCol = 4;
    f->garageCol = (uint8_t)home_lockup_door_col(g, u);
    f->step = HST_CONCRETE;
    f->zoneFin = 255; f->frontFin = 255;
}

/* A lock-up's upkeep: the row's, worse than the houses' (a lock-up is nobody's front) */
int home_lockup_upkeep(const HGraph *g) {
    const float kept = 0.25f + 0.35f * g->affluence, r = hash_float(hash_combine(g->seed, 0x10CBu));
    return r < kept ? HK_KEPT : r < kept + (1.0f - kept) * 0.6f ? HK_TIRED : HK_RUNDOWN;
}

void home_lockup_build(const HomePlot *row, int n, float affluence, HGraph *g) {
    memset(g, 0, sizeof(*g));
    g->seed = row[0].seed;
    g->arch = HOME_LOCKUP;
    g->style = row[0].style;
    g->region = row[0].region;
    g->affluence = affluence;
    g->storeyH = 2.6f;
    g->u0 = row[0].u0;
    g->ox = row[0].ox; g->oz = row[0].oz;
    g->tx = row[0].tx; g->tz = row[0].tz; g->nx = row[0].nx; g->nz = row[0].nz;
    g->back = HPB_OPEN;
    g->attempts = 1;
    if (n <= 0) { g->empty = 1; return; }
    if (n > HG_MAX_UNITS) n = HG_MAX_UNITS;
    g->nunit = n;
    for (int i = 0; i < n; ++i) {
        HUnit *u = &g->unit[i];
        u->x0 = row[i].u0 - g->u0; u->x1 = row[i].u1 - g->u0;
        u->depth = row[i].depth; u->front = row[i].front;
        u->seed = row[i].seed;
        u->door = -1;
        u->back = HPB_OPEN;
    }
    lockup_make(g);
    /* the row-wide volume (a garage wing): the walker's, the grass's, the lines' */
    HVol *v = &g->vol[g->nvol++];
    v->role = HV_WING; v->kind = HWING_GARAGE; v->unit = HG_ROW_WIDE; v->parent = -1;
    v->roof = HR_FLAT; v->storeys = 1;
    v->x0 = g->unit[0].x0; v->x1 = g->unit[n - 1].x1;
    v->z0 = row[0].front; v->z1 = row[0].depth;
    v->y0 = 0.0f; v->top = g->lk.top; v->eaves = g->lk.top - g->lk.fall;
}
