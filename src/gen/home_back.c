#include "home_char_internal.h"
#include "pmodel_retrofit.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

/* ===========================================================================
 * Boundaries round the back (residential roadmap HM7b1b, ~/.claude/plans/residential-buildings.md "HM7b1b"; the HM7b
 * reference board's "What HM7b takes", docs/reference/residential/back_*.jpg; the user's walltop_spikes.jpg).
 *
 *   the graph     home_back_lines (the end of home_bounds): every line behind the front (a side or party line from the
 *                 house back, the rear line) takes its style's kind, height, finish, coping, crown and fence; the spikes on
 *                 walls facing a lane or a street, by region and affluence. home_back_gates (after the insertions): a
 *                 door or gate in each lane yard's rear line, a gate across a side passage. home_check_backs: their rules.
 *   the shell     home_shell.c: walls in their own finish and coping; a door's lintel where the wall stands over it; China's
 *                 plank leaves; China's gatehouse piers on a plinth
 *   the dressing  hs_backs: fence bays between their posts (weathered by the unit's upkeep), the spikes in their bed, starter
 *                 bars out of a bare wall, the doors' and gates' leaves
 *
 * One line, one boundary: of two rows back to back the one plots.c marks draws the line between them (HGraph.back), and a
 * row hard against the one before it on its street leaves the side line they share to that row (HGraph.nb).
 * ========================================================================= */

static float fr(uint32_t h, uint32_t k) { return hash_float(hash_combine(h, k)); }
static int ch(uint32_t h, uint32_t k, float p) { return fr(h, k) < p; }
static float lerp(float a, float b, float t) { return a + (b - a) * t; }

#define FIN_FRONT 254   /* the front's set's finish and colour */
#define FIN_OWN   255   /* the house's walls' (siding rendered over) */
#define FENCE_T   0.10f

typedef struct BackDef {
    uint8_t kind;               /* HB_WALL or HB_FENCE behind the house; HB_NONE: as home_bounds left them */
    float   h0, h1;             /* a wall's height, or a fence's top over its gravel board */
    uint8_t fin;                /* HW_*, FIN_FRONT, FIN_OWN */
    const char *col;            /* an own finish's palette */
    int     cope;               /* HBC_*, or -1 the front's */
    uint8_t keepH, keepTop;     /* the front's height, its top (the compound's breeze band) carried round */
    uint8_t piers;              /* the row's piers carried round */
    float   razor;              /* the row's chance of razor wire; -1 the front's */
    float   rebar;              /* the row's chance of starter bars out of a bare wall */
    uint8_t fence[3];           /* fence kinds (HB_FENCE) and their weights */
    float   fw[3];
    uint8_t poor;               /* a kind where the street is poor... */
    float   poorP;              /* ...its chance at affluence 0 (none past 0.6) */
    uint8_t poorWall;           /* (the self-built: the poor kind a fence where the rest are walls) */
    uint8_t door;               /* a lane yard's door or gate (HBG_*), a unit's chance */
    float   doorP;
    uint8_t pgate;              /* a side passage's gate, a unit's chance */
    float   pgateP;
    uint8_t japanTop;           /* Japan's pierced blocks or mesh on some walls */
} BackDef;

/* The spikes' chance by region, times (1.2 - affluence) a row (the user, 2026-12-08: every walled region, fewer in Britain and
 * East Asia; North America's few walls) */
static float region_spikes(int region) {
    switch (region) {
    case PLAN_REGION_SAS: case PLAN_REGION_SSA: case PLAN_REGION_LAT: return 0.6f;
    case PLAN_REGION_SEA:  return 0.5f;
    case PLAN_REGION_MENA: return 0.4f;
    case PLAN_REGION_SEU:  return 0.35f;
    case PLAN_REGION_UK: case PLAN_REGION_EAS: return 0.12f;
    case PLAN_REGION_NA:   return 0.1f;
    default: return 0.0f;
    }
}

/* The board's table, style by style */
static void back_def(const HGraph *g, BackDef *D) {
    memset(D, 0, sizeof(*D));
    D->cope = -1;
    const uint32_t h = hash_combine(g->seed, 0xBAC0u);
    switch (g->style) {
    case HS_VICTORIAN: case HS_GEORGIAN: case HS_TENEMENT:   /* Britain's yard walls to the lane, a ledged door in each */
        D->kind = HB_WALL; D->h0 = 1.7f; D->h1 = 2.0f; D->fin = HW_BRICK; D->col = "0123";
        D->cope = ch(h, 1u, 0.6f) ? HBC_BRICK : HBC_SLAB;
        D->door = HBG_LEDGED; D->doorP = 0.95f;
        break;
    case HS_INTERWAR: case HS_POSTWAR: case HS_MODERN:       /* panels on concrete posts, close-board; gates to the lane and the passage */
        D->kind = HB_FENCE; D->h0 = 1.65f; D->h1 = 1.85f;
        D->fence[0] = HFK_LAP; D->fw[0] = 0.55f; D->fence[1] = HFK_CLOSE; D->fw[1] = 0.3f; D->fence[2] = HFK_CLOSE_TIMBER; D->fw[2] = 0.15f;
        D->door = HBG_CLOSE; D->doorP = 0.8f; D->pgate = HBG_CLOSE; D->pgateP = 0.7f;
        break;
    case HS_CRAFTSMAN: case HS_MIDCENTURY: case HS_BUILDERCOLONIAL: case HS_TRIPLEDECKER:   /* board fences; chain-link where poor */
        D->kind = HB_FENCE; D->h0 = 1.75f; D->h1 = 1.85f;
        D->fence[0] = HFK_BOARD; D->fw[0] = 1.0f; D->poor = HFK_CHAIN; D->poorP = 0.75f;
        D->door = HBG_BOARD; D->doorP = 0.85f; D->pgate = HBG_BOARD; D->pgateP = 0.6f;
        break;
    case HS_SPANISH:   /* a stucco wall round the yard on half, else board */
        if (ch(h, 2u, 0.5f)) { D->kind = HB_WALL; D->h0 = 1.7f; D->h1 = 2.0f; D->fin = FIN_OWN; D->cope = HBC_SLAB; D->door = HBG_LEDGED; }
        else { D->kind = HB_FENCE; D->h0 = 1.75f; D->h1 = 1.85f; D->fence[0] = HFK_BOARD; D->fw[0] = 1.0f; D->poor = HFK_CHAIN; D->poorP = 0.6f; D->door = HBG_BOARD; }
        D->doorP = 0.85f; D->pgate = HBG_BOARD; D->pgateP = 0.5f;
        break;
    case HS_ROWHOUSE:   /* the brownstone's yards: brick walls on some, board fences */
        if (ch(h, 3u, 0.4f)) { D->kind = HB_WALL; D->h0 = 1.7f; D->h1 = 2.0f; D->fin = HW_BRICK; D->col = "012"; D->cope = HBC_BRICK; D->door = HBG_LEDGED; }
        else { D->kind = HB_FENCE; D->h0 = 1.75f; D->h1 = 1.85f; D->fence[0] = HFK_BOARD; D->fw[0] = 1.0f; D->poor = HFK_CHAIN; D->poorP = 0.6f; D->door = HBG_BOARD; }
        D->doorP = 0.85f;
        break;
    case HS_SEU_VILLA:   /* the front's render carried round, higher behind */
        D->kind = HB_WALL; D->h0 = 1.8f; D->h1 = 2.2f; D->fin = FIN_FRONT; D->cope = HBC_SLAB; D->door = HBG_SHEET; D->doorP = 0.85f;
        break;
    case HS_TOWNHOUSE:
        D->kind = HB_WALL; D->h0 = 2.0f; D->h1 = 2.4f; D->fin = FIN_OWN; D->cope = HBC_SLAB; D->door = HBG_SHEET; D->doorP = 0.85f;
        break;
    case HS_JAPAN:   /* concrete block, pierced blocks or mesh on top of some */
        D->kind = HB_WALL; D->h0 = 1.2f; D->h1 = 1.6f; D->fin = HW_BLOCK; D->col = "001"; D->cope = HBC_SLAB; D->japanTop = 1;
        D->door = HBG_MESH; D->doorP = 0.7f;
        break;
    case HS_CHINA:   /* the courtyard's grey brick under its tile cap, all round */
        D->kind = HB_WALL; D->keepH = 1; D->fin = FIN_FRONT; D->door = HBG_PLANK; D->doorP = 0.8f;
        break;
    case HS_KOREA:
        if (home_hanok(g)) { D->kind = HB_WALL; D->keepH = 1; D->fin = FIN_FRONT; D->door = HBG_PLANK; }
        else { D->kind = HB_WALL; D->h0 = 1.6f; D->h1 = 2.0f; D->fin = HW_BRICK; D->col = "0123"; D->cope = HBC_SLAB; D->door = HBG_SHEET; }
        D->doorP = 0.8f;
        break;
    case HS_SHOPHOUSE:   /* rendered block on the lane, a steel grille gate */
        D->kind = HB_WALL; D->h0 = 2.0f; D->h1 = 2.4f; D->fin = FIN_OWN; D->cope = HBC_SLAB; D->door = HBG_BARS; D->doorP = 0.9f;
        break;
    case HS_LINKHOUSE:
        D->kind = HB_WALL; D->h0 = 1.8f; D->h1 = 2.1f; D->fin = FIN_OWN; D->cope = HBC_SLAB; D->door = HBG_BARS; D->doorP = 0.85f;
        break;
    case HS_RCC: case HS_BUNGALOW:   /* the front's render carried round, the RCC's band on its share */
        D->kind = HB_WALL; D->h0 = 1.6f; D->h1 = 2.0f; D->fin = FIN_FRONT; D->cope = HBC_SLAB; D->keepTop = g->style == HS_RCC;
        D->door = HBG_SHEET; D->doorP = 0.85f;
        break;
    case HS_MENA_VILLA:   /* the front's high wall and its piers all round */
        D->kind = HB_WALL; D->keepH = 1; D->fin = FIN_FRONT; D->piers = 1; D->door = HBG_PIERCED; D->doorP = 0.8f;
        break;
    case HS_COURTYARD:
        D->kind = HB_WALL; D->h0 = 2.2f; D->h1 = 2.8f; D->fin = FIN_OWN; D->cope = HBC_SLAB; D->door = HBG_SHEET; D->doorP = 0.8f;
        break;
    case HS_BLOCK:   /* bare grey block, razor wire on half */
        D->kind = HB_WALL; D->h0 = 1.8f; D->h1 = 2.2f; D->fin = HW_BLOCK; D->col = "0"; D->cope = HBC_SLAB; D->razor = 0.5f;
        D->door = HBG_SHEET; D->doorP = 0.9f;
        break;
    case HS_WALLED:   /* the compound: its front all round */
        D->kind = HB_WALL; D->keepH = 1; D->keepTop = 1; D->fin = FIN_FRONT; D->piers = 1; D->razor = -1.0f;
        D->door = HBG_SHEET; D->doorP = 0.9f;
        break;
    case HS_SELFBUILT:   /* block, bare with starter bars or rendered; sheet on the poorest */
        D->kind = HB_WALL; D->h0 = 1.8f; D->h1 = 2.4f; D->cope = HBC_SLAB;
        if (ch(h, 4u, 0.5f)) { D->fin = HW_CLAY; D->col = "0"; D->rebar = 0.6f; } else D->fin = FIN_OWN;
        D->poor = HFK_SHEET; D->poorP = 0.5f; D->poorWall = 1;
        D->door = HBG_SHEET; D->doorP = 0.85f;
        break;
    case HS_COLONIAL:
        D->kind = HB_WALL; D->h0 = 2.2f; D->h1 = 2.6f; D->fin = FIN_OWN; D->cope = HBC_SLAB; D->door = HBG_SHEET; D->doorP = 0.8f;
        break;
    default: break;
    }
}

/* the main volume's front (z), as home_bounds reads it */
static float main_front(const HGraph *g) {
    for (int i = 0; i < g->nvol; ++i)
        if (g->vol[i].role <= HV_ROW) return g->vol[i].z0;
    return 0.0f;
}

static int behind_front(const HBound *b, float front) {
    return b->role == HBR_REAR || fminf(b->z0, b->z1) > 0.01f || fmaxf(b->z0, b->z1) > front + 0.05f;
}

void home_back_lines(HGraph *g, int level) {
    if (!g->bset.drawn) return;
    const HBoundSet *S = &g->bset;
    BackDef D;
    back_def(g, &D);
    const uint32_t h = hash_combine(g->seed, 0xBAC1u);
    const float aff = g->affluence, front = main_front(g);
    /* the front's wall (its height and top), for what carries them round */
    float fh = 0.0f, fth = 0.0f;
    uint8_t ftop = HBT_NONE;
    for (int i = 0; i < g->nbound; ++i) {
        const HBound *b = &g->bound[i];
        if (b->role == HBR_FRONT && b->kind == HB_WALL && b->h > fh) { fh = b->h; fth = b->th; ftop = b->top; }
    }
    /* the row's choices: one height, finish and fence for all its lines behind */
    HFinish f;
    home_finish(g, 0, &f);
    uint8_t fin = S->fin, col = S->col;
    if (D.fin == FIN_OWN) { fin = f.wall == HW_SIDING || f.wall == HW_TILE || f.wall == HW_TIMBER || f.wall == HW_SHINGLE ? HW_RENDER : f.wall; col = f.wall == HW_SIDING ? 1 : f.wallCol; }
    else if (D.fin != FIN_FRONT && D.kind == HB_WALL) {
        fin = D.fin;
        const char *c = D.col ? D.col : "0";
        const size_t nc = strlen(c);
        const char hx = c[(size_t)(fr(h, 1u) * (float)nc) % nc];
        col = (uint8_t)(hx - '0');
        if (fin == HW_BRICK && f.wall == HW_BRICK) col = f.wallCol;   /* the house's own brick */
        if (fin == HW_BRICK && (g->style == HS_VICTORIAN || g->style == HS_GEORGIAN || g->style == HS_TENEMENT)) col |= HOUSE_COL_OLD;
    }
    const uint8_t cope = D.cope >= 0 ? (uint8_t)D.cope : S->coping;
    float wh = D.keepH && fh > 0.0f ? fh : lerp(D.h0, D.h1, fr(h, 2u));
    uint8_t top = HBT_NONE;
    float th = 0.0f;
    if (D.keepTop && ftop != HBT_NONE) { top = ftop; th = fth; }
    if (D.japanTop && level < 2) {   /* Japan's: pierced blocks on a third, a mesh on a quarter, over a lower wall */
        const float r = fr(h, 3u);
        if (r < 0.33f) { top = HBT_BREEZE; th = 0.3f; wh = fmaxf(0.9f, wh - 0.3f); }
        else if (r < 0.58f) { top = HBT_MESH; th = 0.5f; wh = fmaxf(0.8f, wh - 0.4f); }
    }
    /* a fence's kind: the row's, or the poor kind where the street is poor */
    uint8_t kind = D.kind, fence = HFK_NONE;
    if (kind == HB_FENCE) {
        const float r = fr(h, 4u) * (D.fw[0] + D.fw[1] + D.fw[2]);
        fence = r < D.fw[0] ? D.fence[0] : r < D.fw[0] + D.fw[1] ? D.fence[1] : D.fence[2];
    }
    if (D.poor && ch(h, 5u, D.poorP * fmaxf(0.0f, 1.0f - aff / 0.6f))) {
        if (D.poorWall) kind = HB_FENCE;
        fence = D.poor;
    }
    const float gravel = fence == HFK_LAP || fence == HFK_CLOSE ? 0.15f : 0.0f;
    const int razor = D.razor < 0.0f ? S->razor : D.razor > 0.0f && ch(h, 6u, D.razor * (1.3f - 0.6f * aff));
    const int rebar = D.rebar > 0.0f && kind == HB_WALL && ch(h, 7u, D.rebar);
    const int spikes = level < 2 && ch(h, 8u, region_spikes(home_style_region(g->style)) * fmaxf(0.0f, 1.2f - aff));
    for (int i = 0; i < g->nbound; ++i) {
        HBound *b = &g->bound[i];
        if (b->kind == HB_NONE || b->kind == HB_HEDGE) continue;
        b->fin = S->fin; b->col = S->col; b->cope = S->coping; b->crown = HCR_NONE; b->fence = HFK_NONE; b->piers = 0;
        const int behind = behind_front(b, front);
        if (!behind || D.kind == HB_NONE) {
            if (b->kind == HB_WALL && S->razor) b->crown = HCR_RAZOR;
            if (behind && b->kind == HB_WALL && b->role == HBR_REAR) b->crown = HCR_NONE;   /* (HM5e3's: none on a rear wall) */
        } else {
            b->kind = kind;
            b->fin = fin; b->col = col; b->cope = cope;
            b->piers = D.piers;
            if (kind == HB_WALL) {
                b->h = wh; b->top = top; b->th = th;
                if (razor) b->crown = HCR_RAZOR;
                else if (rebar) b->crown = HCR_REBAR;
            } else {
                b->fence = fence;
                b->h = gravel; b->th = lerp(D.h0, D.h1, fr(h, 9u)) - gravel; b->top = HBT_NONE;
            }
        }
        /* the spikes: a wall 1.5 m or more with nothing on its top but a band, not under a tile cap, facing a street or a lane
         * (its front; a rear line on a lane or the backland), on the row's chance */
        if (spikes && b->kind == HB_WALL && b->crown == HCR_NONE && b->cope != HBC_TILE &&
            (b->top == HBT_NONE || b->top == HBT_BREEZE || b->top == HBT_RINGS || b->top == HBT_SLOTS) && b->h + b->th >= 1.5f &&
            (b->role == HBR_FRONT || (b->role == HBR_REAR && b->unit >= 0 && b->unit < g->nunit && (g->unit[b->unit].back == HPB_LANE || g->unit[b->unit].back == HPB_OPEN))))
            b->crown = HCR_SPIKES;
    }
}

/* ---------------------------------------------------------------------------
 * Doors and gates behind the front
 * ------------------------------------------------------------------------- */

/* whether a rectangle in a yard meets anything standing there: a grounded volume, an insertion on the ground, a chimney
 * mass, a shed or a tree's place (pad round them) */
static int yard_blocked(const HGraph *g, float x0, float z0, float x1, float z1, float pad) {
    for (int i = 0; i < g->nvol; ++i) {
        const HVol *v = &g->vol[i];
        if (v->y0 > 0.01f || (v->role == HV_PORCH && v->kind == HP_CANOPY)) continue;
        if (x1 + pad > v->x0 && x0 - pad < v->x1 && z1 + pad > v->z0 && z0 - pad < v->z1) return 1;
    }
    for (int i = 0; i < g->nins; ++i) {
        const HInsert *in = &g->ins[i];
        if (in->s0 != 0) continue;
        float a0, a1, b0, b1;
        home_ins_rect(in, in->x0, in->x1, 0.0f, fmaxf(in->depth, in->w) + 0.3f, &a0, &a1, &b0, &b1);
        if (x1 + pad > a0 && x0 - pad < a1 && z1 + pad > b0 && z0 - pad < b1) return 1;
    }
    for (int i = 0; i < g->nchim; ++i) {
        const HChimney *k = &g->chim[i];
        if (k->on == HC_MASS && x1 + pad > k->x - 0.5f * k->w && x0 - pad < k->x + 0.5f * k->w && z1 + pad > k->z - 0.5f * k->d && z0 - pad < k->z + 0.5f * k->d) return 1;
    }
    for (int i = 0; i < g->nsite; ++i) {
        const HSite *s = &g->site[i];
        if (home_site_cover(s->kind) || s->kind == HE_BED) continue;
        if (x1 + pad > s->x0 && x0 - pad < s->x1 && z1 + pad > s->z0 && z0 - pad < s->z1) return 1;
    }
    return 0;
}

static int add_bgate(HGraph *g, int unit, int line, int kind, float x0, float x1, float z, float h, int bound) {
    if (g->nbgate >= HG_MAX_BGATE) return -1;
    HBGate *gt = &g->bgate[g->nbgate++];
    memset(gt, 0, sizeof(*gt));
    gt->unit = (int8_t)unit; gt->line = (uint8_t)line; gt->kind = (uint8_t)kind; gt->bound = (int8_t)bound;
    gt->leaves = 1;
    gt->x0 = x0; gt->x1 = x1; gt->z = z; gt->h = h;
    return g->nbgate - 1;
}

/* A gate's kind for a fence's door (the lane's): its fence's own boards made a gate, chain-link's a chain-link gate */
static int fence_gate(int fence, int want) {
    if (fence == HFK_CHAIN) return HBG_CHAIN;
    if (fence == HFK_SHEET) return HBG_SHEET;
    if (fence == HFK_BOARD) return HBG_BOARD;
    if (fence == HFK_LAP || fence == HFK_CLOSE || fence == HFK_CLOSE_TIMBER) return HBG_CLOSE;
    return want;
}

void home_back_gates(HGraph *g, int level, BLog *log) {
    g->nbgate = 0;
    if (!g->bset.drawn || g->empty) return;
    BackDef D;
    back_def(g, &D);
    if (D.kind == HB_NONE) return;
    /* a door in each lane yard's rear line */
    if (g->back == HPB_LANE && D.doorP > 0.0f)
        for (int u = 0; u < g->nunit; ++u) {
            const HUnit *un = &g->unit[u];
            if (!ch(un->seed, 0xBAC2u, D.doorP)) continue;
            int bi = -1;
            for (int i = 0; i < g->nbound; ++i) {
                const HBound *b = &g->bound[i];
                if (b->unit == u && b->role == HBR_REAR && home_bound_drawn(g, b) && fabsf(b->x1 - b->x0) > 1.4f) { bi = i; break; }
            }
            if (bi < 0) continue;
            const HBound B = g->bound[bi];
            const int kind = B.kind == HB_FENCE ? fence_gate(B.fence, D.door) : D.door;
            const float w = kind == HBG_LEDGED || kind == HBG_SHEET || kind == HBG_MESH || kind == HBG_PLANK || kind == HBG_PIERCED
                          ? 0.9f + 0.1f * fr(un->seed, 0xBAC3u) : 1.0f + 0.2f * fr(un->seed, 0xBAC3u);
            const float a = fminf(B.x0, B.x1) + 0.35f, b = fmaxf(B.x0, B.x1) - 0.35f - w;
            if (b < a) continue;
            /* clear of what stands in the yard against its back: from the end the shed isn't at, stepping 0.1 m */
            float sx = 0.5f * (un->x0 + un->x1);
            for (int i = 0; i < g->nsite; ++i)
                if (g->site[i].kind == HE_SHED && g->site[i].unit == u) sx = 0.5f * (g->site[i].x0 + g->site[i].x1);
            const int fromHi = sx < 0.5f * (un->x0 + un->x1);
            float x = -1.0f;
            for (float t = 0.0f; t <= b - a + 1e-4f; t += 0.1f) {
                const float c = fromHi ? b - t : a + t;
                if (!yard_blocked(g, c - 0.1f, un->depth - 0.9f, c + w + 0.1f, un->depth, 0.0f)) { x = c; break; }
            }
            if (x < 0.0f) { home_repair(g, log, "bgate", "unit %d: no room for a door to the lane", u); continue; }
            /* the line cut round it */
            const float lo = fminf(B.x0, B.x1), hi = fmaxf(B.x0, B.x1);
            HBound *bb = &g->bound[bi];
            bb->x0 = lo; bb->x1 = x; bb->z0 = bb->z1 = B.z0;
            if (g->nbound < HG_MAX_BOUND) { HBound *r = &g->bound[g->nbound++]; *r = B; r->x0 = x + w; r->x1 = hi; }
            const float top = B.h + (B.kind == HB_FENCE ? B.th : 0.0f);
            const float dh = B.kind == HB_FENCE ? top - 0.03f : top >= 2.15f ? 2.0f : top - 0.02f;
            add_bgate(g, u, HBR_REAR, kind, x, x + w, un->depth - 0.5f * home_bound_thick(&B), dh, -1);   /* (z: the line's middle) */
        }
    /* a gate across a side passage, at the house's front face, from the side line to the house */
    if (D.pgateP > 0.0f && level < 2) {
        const float zf = main_front(g);
        for (int u = 0; u < g->nunit; ++u) {
            const HUnit *un = &g->unit[u];
            for (int s = 0; s < 2; ++s) {
                if (s == 0 ? u > 0 : u + 1 < g->nunit) continue;   /* a row's ends alone: a terrace's or a pair's middles have none */
                if (!ch(un->seed, 0xBAC4u + (uint32_t)s, D.pgateP)) continue;
                const float lx = s ? un->x1 : un->x0;
                /* the side line drawn behind the house there, and where it starts */
                int li = -1;
                for (int i = 0; i < g->nbound; ++i) {
                    const HBound *b = &g->bound[i];
                    if (b->unit != u || (b->role != HBR_SIDE && b->role != HBR_PARTY) || fabsf(b->x0 - lx) > 0.01f || !home_bound_drawn(g, b)) continue;
                    if (fminf(b->z0, b->z1) > 0.05f) { li = i; break; }
                }
                if (li < 0) continue;
                const HBound *L = &g->bound[li];
                float z = fminf(L->z0, L->z1) + 0.05f;
                if (z < zf - 0.01f) continue;
                /* HM10b2a: a triple-decker design's run comes down its side wall's front end (its panel's corner bundle, its
                 * drum's crown pipe): the gate stands behind it, its leaf swinging clear */
                {
                    const int rs = home_td_run_side(g, u);
                    const int dz = home_unit_design(g, u);   /* (HM10b2b: 4-6's runs further back, TD_RUN_BACK: the gate stays) */
                    if (rs && (s ? rs > 0 : rs < 0) && dz <= 3) z += dz == 2 ? TD2_GATE_BACK : TD3_GATE_BACK;
                }
                /* the house's side nearest the line at z */
                float hx = s ? un->x0 : un->x1;
                for (int i = 0; i < g->nvol; ++i) {
                    const HVol *v = &g->vol[i];
                    if (v->y0 > 0.01f || z < v->z0 - 0.05f || z > v->z1 + 0.05f) continue;
                    if (s == 0 && v->x0 >= lx - 0.01f && v->x0 < hx) hx = v->x0;
                    if (s == 1 && v->x1 <= lx + 0.01f && v->x1 > hx) hx = v->x1;
                }
                const float t = home_bound_thick(L), a = s ? hx : lx + t, b = s ? lx - t : hx;
                if (b - a < 0.75f || b - a > 3.5f || yard_blocked(g, a + 0.05f, z, b - 0.05f, z + 0.1f, 0.0f)) continue;
                const float top = L->h + (L->kind == HB_FENCE ? L->th : 0.0f);
                const int kind = L->kind == HB_FENCE ? fence_gate(L->fence, D.pgate) : D.pgate;
                add_bgate(g, u, HBR_SIDE, kind, a, b, z, fminf(top - 0.03f, 1.85f), li);
            }
        }
    }
}

/* The rules: a gate in its unit's plot; a lane door in a gap of its rear line (no drawn boundary of its unit across it);
 * a passage gate clear of the house. */
#define REJECT(tag, ...) do { if (log) { blog_printf(log, "  rejected %s: ", tag); blog_printf(log, __VA_ARGS__); blog_printf(log, "\n"); } ok = 0; } while (0)
int home_check_backs(const HGraph *g, BLog *log) {
    int ok = 1;
    for (int i = 0; i < g->nbgate; ++i) {
        const HBGate *gt = &g->bgate[i];
        if (gt->unit < 0 || gt->unit >= g->nunit) { REJECT("bgate", "gate %d belongs to no unit", i); continue; }
        const HUnit *u = &g->unit[gt->unit];
        if (gt->x1 - gt->x0 < 0.5f || gt->x0 < u->x0 - HEPS || gt->x1 > u->x1 + HEPS) REJECT("bgate", "gate %d (%.2f..%.2f) off its plot", i, (double)gt->x0, (double)gt->x1);
        if (gt->line == HBR_REAR)
            for (int j = 0; j < g->nbound; ++j) {
                const HBound *b = &g->bound[j];
                if (b->unit != gt->unit || b->role != HBR_REAR || !home_bound_drawn(g, b)) continue;
                if (fminf(b->x0, b->x1) < gt->x1 - 0.05f && fmaxf(b->x0, b->x1) > gt->x0 + 0.05f) { REJECT("bgate", "gate %d stands in boundary %d", i, j); break; }
            }
        else if (yard_blocked(g, gt->x0 + 0.05f, gt->z, gt->x1 - 0.05f, gt->z + 0.06f, 0.0f)) REJECT("bgate", "passage gate %d runs into the house", i);
    }
    return ok;
}
#undef REJECT

/* ---------------------------------------------------------------------------
 * The dressing
 * ------------------------------------------------------------------------- */

static void push_at(DC *d, double x, double y, double z, double dx, double dz) {
    const double p[3] = { x, y, z }, dir[3] = { dx, 0.0, dz };
    hc_push_along(d, p, dir);
}

/* the posts already set down (row frame): a corner's post is shared by its two lines */
typedef struct Posts { float x[512], z[512]; int n; } Posts;
static int post_taken(Posts *P, float x, float z) {
    for (int i = 0; i < P->n; ++i) if (fabsf(P->x[i] - x) < 0.12f && fabsf(P->z[i] - z) < 0.12f) return 1;
    if (P->n < 512) { P->x[P->n] = x; P->z[P->n] = z; P->n++; }
    return 0;
}

static float fence_bay(int fence) {
    switch (fence) {
    case HFK_LAP: case HFK_CLOSE: return 1.93f;
    case HFK_BOARD: return 2.4f;
    case HFK_CHAIN: return 2.5f;
    case HFK_SHEET: return 2.0f;
    default: return 1.8f;
    }
}
static int fence_post(int fence) {
    return fence == HFK_LAP || fence == HFK_CLOSE ? PMK_R_POST_CONC : fence == HFK_CHAIN ? PMK_R_POST_PIPE : PMK_R_POST_TIMBER;
}
static int fence_panel(int fence) {
    switch (fence) {
    case HFK_LAP: return PMK_R_FENCE_LAP;
    case HFK_CLOSE: case HFK_CLOSE_TIMBER: return PMK_R_FENCE_CLOSE;
    case HFK_BOARD: return PMK_R_FENCE_BOARD;
    case HFK_CHAIN: return PMK_R_FENCE_CHAIN;
    default: return PMK_R_FENCE_SHEET;
    }
}

/* the row's stain (HFENCE part bits): Britain's treated golden and red-brown, dark brown, green; North America's cedar,
 * silvered, dark, a few painted; elsewhere dark brown */
static uint8_t row_stain(const HGraph *g) {
    const float r = fr(g->seed, 0xBAC5u);
    if (home_style_region(g->style) == PLAN_REGION_UK) return (uint8_t)(r < 0.45f ? 0 : r < 0.7f ? 1 : r < 0.8f ? 2 : 3);
    if (home_style_region(g->style) == PLAN_REGION_NA) return (uint8_t)(r < 0.5f ? 6 : r < 0.75f ? 4 : r < 0.85f ? 2 : 7);
    return 2;
}

/* A fence line's bays between their posts, weathered by its unit's upkeep: tired, a bay in six leaning and one in eight a
 * newer panel; run-down, a bay in three leaning, a board gone, a bay patched in sheet, chain-link rusting. Its good face
 * out from the yard that owns it (a rear line's out to the lane; a side line's out of the plot). */
static void dress_fence(DC *d, const HBound *b, Posts *P, uint8_t stain) {
    const HGraph *g = d->g;
    const int u = b->unit >= 0 && b->unit < g->nunit ? b->unit : 0;
    const HUnit *un = &g->unit[u];
    const double dy = d->C->dy ? d->C->dy[u] : 0.0;
    float x0, z0, x1, z1;
    home_bound_rect(g, b, &x0, &z0, &x1, &z1);
    const int alongX = fabsf(b->z1 - b->z0) < 0.01f;
    /* its centreline from s 0 to L along (dx, dz), the frame's +z its good face */
    double ox, oz, dx, dz, L;
    if (alongX) { ox = x0; oz = 0.5 * (z0 + z1); dx = 1.0; dz = 0.0; L = x1 - x0; }
    else {
        const int left = fabsf(x0 - un->x0) < 0.2f && b->role != HBR_PARTY;   /* the plot's x0 side: out is -x */
        ox = 0.5 * (x0 + x1); dx = 0.0;
        if (left || b->role == HBR_PARTY) { oz = z0; dz = 1.0; }   /* (along +z the frame's +z is -x) */
        else { oz = z1; dz = -1.0; }
        L = z1 - z0;
    }
    if (L < 0.3) return;
    const int up = home_upkeep(g, u);
    const float bay = fence_bay(b->fence);
    const int n = (int)ceilf((float)L / bay - 0.15f) < 1 ? 1 : (int)ceilf((float)L / bay - 0.15f);
    const double seg = L / n, ph = b->th, gb = b->h;
    const int post = fence_post(b->fence);
    const uint32_t hs = hash_combine(un->seed, (uint32_t)(int)floorf((float)(ox * 7.0 + oz * 13.0)) + 0xBAC6u);
    d->pm->part = stain;
    /* the posts */
    for (int k = 0; k <= n; ++k) {
        const double s = seg * k, px = ox + dx * s, pz = oz + dz * s;
        if (post_taken(P, (float)px, (float)pz)) continue;
        push_at(d, px, dy, pz, dx, dz);
        pm_scale(d->pm, 1.0f, (float)(gb + ph + (b->fence == HFK_CHAIN ? 0.03 : 0.06)), 1.0f);
        pm_place(d->pm, post);
        hc_pop(d);
    }
    /* the bays */
    const float lean = up == 0 ? 0.0f : up == 1 ? 1.0f / 6.0f : 1.0f / 3.0f, newer = up == 0 ? 0.04f : up == 1 ? 0.125f : 0.17f;
    for (int k = 0; k < n; ++k) {
        const uint32_t hk = hash_combine(hs, (uint32_t)k);
        const double s0 = seg * k + 0.05, len = seg - 0.1;
        if (len < 0.2) continue;
        int panel = fence_panel(b->fence);
        uint8_t part = stain;
        if (b->fence == HFK_CHAIN) part = (uint8_t)(up >= 1 ? 1 : ch(hk, 1u, 0.2f) ? 2 : 0);
        else if (b->fence != HFK_SHEET) {
            if (ch(hk, 2u, newer)) part = (uint8_t)((home_style_region(g->style) == PLAN_REGION_NA ? 6 : 5) | 8);
            if (up == 2 && (panel == PMK_R_FENCE_CLOSE || panel == PMK_R_FENCE_BOARD) && ch(hk, 3u, 0.2f)) panel = panel == PMK_R_FENCE_CLOSE ? PMK_R_FENCE_CLOSE_GAP : PMK_R_FENCE_BOARD_GAP;
            if (up == 2 && ch(hk, 4u, 0.125f)) panel = PMK_R_FENCE_SHEET;
        }
        if (panel == PMK_R_FENCE_LAP) part |= 32u;   /* (its boards run across: house.glsl's board shading) */
        const double px = ox + dx * s0, pz = oz + dz * s0;
        /* the gravel board under it */
        if (gb > 0.01) {
            push_at(d, px, dy, pz, dx, dz);
            pm_scale(d->pm, (float)len, (float)gb, 1.0f);
            pm_place(d->pm, PMK_R_GRAVEL_BOARD);
            hc_pop(d);
        }
        push_at(d, px, dy + gb, pz, dx, dz);
        if (ch(hk, 5u, lean)) {   /* leaning out or in about its foot */
            const float a = (2.0f + 3.0f * fr(hk, 6u) + (up == 2 ? 2.0f * fr(hk, 7u) : 0.0f)) * 0.01745f;
            pm_rotate_x(d->pm, ch(hk, 8u, 0.5f) ? a : -a);
        }
        pm_scale(d->pm, (float)len, (float)ph, 1.0f);
        d->pm->part = part;
        pm_place(d->pm, panel);
        hc_pop(d);
    }
    hc_begin(d, u);   /* (the unit's part back for what follows) */
}

/* the spikes along a wall's top between its piers at one pitch however long the span (the user, 2026-12-08: a short span
 * two or three plates, not a run squeezed in): the nearest whole number of plates a row, as many 13-plate runs as fit then
 * the rest in runs of 8, 4, 2 and 1, all stretched alike to the span (half a pitch over it at most); every other run turned
 * end for end (the pattern's repeat) */
static void dress_spikes(DC *d, const HBound *b, const HPier *P, int np) {
    const HGraph *g = d->g;
    const int u = b->unit >= 0 && b->unit < g->nunit ? b->unit : 0;
    const double dy = d->C->dy ? d->C->dy[u] : 0.0;
    const int band = b->top == HBT_BREEZE || b->top == HBT_RINGS || b->top == HBT_SLOTS;
    const double y = (band ? b->h + b->th : b->h) + 0.07 + dy;
    double ox, oz, dx, dz;
    HBRun runs[24];
    const int nr = home_bound_runs(g, b, P, np, &ox, &oz, &dx, &dz, runs, 24);
    const float wz = (home_bound_thick(b) + 2.0f * BOUND_COPE - 0.04f) / HR_SPIKE_BED;
    for (int i = 0; i < nr; ++i) {
        const double a = runs[i].s0 + 0.04, L = runs[i].s1 - runs[i].s0 - 0.08;
        if (L < 0.3) continue;
        static const int per[5] = { 13, 8, 4, 2, 1 }, kind[5] = { PMK_R_SPIKES, PMK_R_SPIKES_8, PMK_R_SPIKES_4, PMK_R_SPIKES_2, PMK_R_SPIKES_1 };
        const int n = (int)floor(L / HR_SPIKE_PITCH + 0.5) < 1 ? 1 : (int)floor(L / HR_SPIKE_PITCH + 0.5);
        const double str = L / (n * (double)HR_SPIKE_PITCH);
        double at = a;
        int left = n, k = 0;
        for (int m = 0; m < 5; ++m)
            for (; left >= per[m]; left -= per[m], ++k) {
                const int flip = (k + i) & 1;
                const double seg = per[m] * (double)HR_SPIKE_PITCH * str, s = at + (flip ? seg : 0.0);
                push_at(d, ox + dx * s, y, oz + dz * s, flip ? -dx : dx, flip ? -dz : dz);
                pm_scale(d->pm, (float)seg, 1.0f, wz);
                pm_place(d->pm, kind[m]);
                hc_pop(d);
                at += seg;
            }
    }
}

/* starter bars out of a bare wall's top every 2.5-3.5 m, as if its columns' cages ran on up (the self-built's) */
static void dress_rebar(DC *d, const HBound *b) {
    const HGraph *g = d->g;
    const int u = b->unit >= 0 && b->unit < g->nunit ? b->unit : 0;
    const double dy = d->C->dy ? d->C->dy[u] : 0.0;
    float x0, z0, x1, z1;
    home_bound_rect(g, b, &x0, &z0, &x1, &z1);
    const int alongX = fabsf(b->z1 - b->z0) < 0.01f;
    const double L = alongX ? x1 - x0 : z1 - z0;
    const uint32_t h = hash_combine(g->unit[u].seed, 0xBAC7u + (uint32_t)(int)(x0 * 10.0f));
    for (double s = 0.3 + fr(h, 1u); s < L - 0.2; s += 2.5 + fr(h, (uint32_t)(s * 10.0)) ) {
        const double px = alongX ? x0 + s : 0.5 * (x0 + x1), pz = alongX ? 0.5 * (z0 + z1) : z0 + s;
        push_at(d, px, b->h + 0.07 + dy, pz, 1.0, 0.0);
        pm_scale(d->pm, 0.9f, 0.35f + 0.4f * fr(h, (uint32_t)(s * 7.0) + 3u), 0.9f);
        pm_place(d->pm, PMK_R_REBAR);
        hc_pop(d);
    }
}

/* a door's or gate's leaf across x0..x1 of a line along x at z (its face out +z: the lane's side, or the street's), tagged as
 * its leaf (HM7b1c: home_gate_leaves, which hangs it on the module's x 0) */
static void dress_bgate(DC *d, int i, const HLeaf *lf, uint8_t stain) {
    const HGraph *g = d->g;
    const HBGate *gt = &g->bgate[i];
    const int u = gt->unit;
    const double dy = d->C->dy ? d->C->dy[u] : 0.0;
    const double z = gt->z;
    /* (a door in a wall closes against its stops: its edges 1 cm into the wall's ends and its top to the lintel, else the
     * yard's light shows round it) */
    const int inwall = gt->kind == HBG_LEDGED;
    const double L = lf->len, H = lf->h;
    hc_begin(d, u);
    d->leaf = lf->tag;
    Pm *pm = d->pm;
    /* (a rear line's face out is +z, the lane's side; a passage gate's -z, the street's: turned end for end) */
    push_at(d, lf->x, dy + lf->y, z, (double)lf->dir, 0.0);
    switch (gt->kind) {
    case HBG_LEDGED: {   /* painted on two in three (a muted colour: house.glsl's DP), else the row's stain */
        const uint32_t h = hash_combine(g->unit[u].seed, 0xBAC9u);
        pm_scale(pm, (float)L, (float)H, 1.0f);
        d->pm->part = ch(h, 1u, 0.67f) ? (uint8_t)(16u | ((uint32_t)(fr(h, 2u) * 8.0f) & 7u) << 5) : stain;
        pm_place(pm, PMK_R_DOOR_LEDGED);
        hc_begin(d, u);
        break;
    }
    case HBG_BOARD: case HBG_CLOSE:
        pm_scale(pm, (float)L, (float)H, 1.0f);
        d->pm->part = stain;
        pm_place(pm, gt->kind == HBG_BOARD ? PMK_R_FENCE_BOARD : PMK_R_FENCE_CLOSE);
        pm_place(pm, PMK_R_GATE_BRACE);
        hc_begin(d, u);
        break;
    case HBG_CHAIN: pm_scale(pm, (float)L, (float)H, 1.0f); d->pm->part = 0; pm_place(pm, PMK_R_FENCE_CHAIN); hc_begin(d, u); break;
    case HBG_MESH: pm_scale(pm, (float)L, (float)H, 1.0f); pm_place(pm, PMK_R_FENCE_MESH); break;
    case HBG_PIERCED: pm_scale(pm, (float)L, (float)H, 1.0f); pm_place(pm, PMK_R_GATE_PIERCED); break;
    case HBG_PLANK: pm_scale(pm, (float)L, (float)H, 1.0f); pm_place(pm, PMK_R_GATE_PLANK); break;   /* (HM7b1c: China's, Korea's) */
    case HBG_SHEET: case HBG_BARS: {
        const float HH = gt->kind == HBG_BARS ? HR_GATE_H : HR_SHEET_H;
        pm_translate(pm, (float)(0.5 * L), 0.0f, -0.02f);
        pm_scale(pm, (float)(L / HR_GATE_W), (float)H / HH, 1.0f);
        pm_place(pm, gt->kind == HBG_BARS ? PMK_R_GATE_BARS : PMK_R_GATE_SHEET);
        break;
    }
    default: break;
    }
    hc_pop(d);
    hc_done(d);
    d->leaf = 0;
    (void)inwall;
    /* a passage gate's post against the house */
    if (gt->line == HBR_SIDE && (gt->kind == HBG_BOARD || gt->kind == HBG_CLOSE || gt->kind == HBG_CHAIN)) {
        const int left = fabsf(gt->x0 - g->unit[u].x0) < 0.3f;
        push_at(d, left ? gt->x1 + 0.02 : gt->x0 - 0.02, dy, z, 1.0, 0.0);
        pm_scale(d->pm, 0.8f, gt->h + 0.06f, 0.8f);
        pm_place(d->pm, gt->kind == HBG_CHAIN ? PMK_R_POST_PIPE : PMK_R_POST_TIMBER);
        hc_pop(d);
    }
    hc_done(d);
    /* the retrofit layer keeps off its swing (HM7b1c: the whole sweep, the way it opens) */
    float sx0, sz0, sx1, sz1;
    home_leaf_sweep(lf, &sx0, &sz0, &sx1, &sz1);
    const double lo[3] = { fmin(sx0, gt->x0), dy, fmin(sz0, z - 0.2) }, hi[3] = { fmax(sx1, gt->x1), dy + gt->h + 0.3, fmax(sz1, z + 0.2) };
    hc_occupy(d, lo, hi);
}

void hs_backs(DC *d) {
    const HGraph *g = d->g;
    if (!g->bset.drawn) return;
    HPier P[160];
    const int np = home_piers(g, P, 160);
    Posts *posts = (Posts *)calloc(1, sizeof(Posts));
    if (!posts) return;
    const uint8_t stain = row_stain(g);
    int c0[HG_MAX_UNITS];
    memcpy(c0, d->count, sizeof(c0));
    for (int i = 0; i < g->nbound; ++i) {
        const HBound *b = &g->bound[i];
        if (!home_bound_drawn(g, b)) continue;
        hc_begin(d, b->unit);
        if (b->kind == HB_FENCE && b->fence) dress_fence(d, b, posts, stain);
        if (b->kind == HB_WALL && b->crown == HCR_SPIKES) dress_spikes(d, b, P, np);
        if (b->kind == HB_WALL && b->crown == HCR_REBAR) dress_rebar(d, b);
        hc_done(d);
        /* the retrofit layer keeps off a line behind (its troughs and pots stand in the yards) */
        if (b->role != HBR_FRONT) {
            float x0, z0, x1, z1;
            home_bound_rect(g, b, &x0, &z0, &x1, &z1);
            const double dy = d->C->dy ? d->C->dy[b->unit] : 0.0;
            const double lo[3] = { x0 - 0.15, dy, z0 - 0.15 }, hi[3] = { x1 + 0.15, dy + b->h + b->th + 0.4, z1 + 0.15 };
            hc_occupy(d, lo, hi);
        }
    }
    {   /* HM7b1c: each door and gate hung as its leaf says */
        HLeaf LV[2 * HG_MAX_GATE + HG_MAX_BGATE];
        const int nlv = home_gate_leaves(g, LV, 2 * HG_MAX_GATE + HG_MAX_BGATE);
        for (int k = 0; k < nlv; ++k)
            if (LV[k].kind != HLK_FRONT) dress_bgate(d, LV[k].gate, &LV[k], stain);
    }
    free(posts);
    /* counted apart from the house's budget (HDressStats.backs) */
    for (int u = 0; u < HG_MAX_UNITS; ++u) { d->D->st.backs += d->count[u] - c0[u]; d->count[u] = c0[u]; }
}
