#include "home_internal.h"
#include <math.h>
#include <string.h>

/* ===========================================================================
 * The yards' finishes (residential roadmap HM7a, ~/.claude/plans/residential-buildings.md; the reference board's "What
 * HM7a takes", region by region, from the concept sheets first and Wikimedia Commons for the backs)
 *
 * What each unit's front and rear yard, path and drive is laid in (HSite.fin), and the beds and drains laid with them:
 *
 * - North America: poured concrete drives with saw-cut joints, concrete or flagstone paths; lawn strips in front of the
 *   colonial and the mid-century where the street is well off (the user, 2026-12-07: nowhere else), beds of mulch at the
 *   foundation; brick paver paths now and then; the backs concrete patios, flagstones, gravel, brick.
 * - Britain: concrete flags or block paving behind the dwarf wall, beds along it, a paved-over drive in grey block, red
 *   brick pavers or concrete; flags behind, tarmac side passages.
 * - Southern Europe: terracotta and stone (flagstones) inside the wall, gravel; a tiled or concrete court behind.
 * - East Asia: concrete to the kerb, China's grey block and flags; concrete passages behind.
 * - South-East Asia: the car porch in concrete or tiles, a drain grate where it meets the street.
 * - South Asia: a paved forecourt (tiles or concrete), swept earth where poorer.
 * - The Middle East: stone or tiles inside the wall; concrete behind.
 * - Sub-Saharan Africa and Latin America: concrete in front, swept earth behind (and in front, where HM2b's surfaces
 *   say soil), more of it the poorer the street.
 *
 * HY_SOIL is swept earth, HY_GRAVEL gravel, HY_PAVED the region's paving and HY_PLANTED the same paving with beds. A
 * yard's paving is its path's too, where the region lays them alike; a drive is its own. The beds (HE_BORDER) run along
 * the front boundary inside it, at the house's foundation and along the back fence, round the paths, drives, porches,
 * bays, stairs and the places kept for trees; their plants come with the greenery (pots as the kit has them). A drain
 * (HE_DRAIN) crosses a drive's mouth just inside its gate.
 *
 * From the row's own stream (its seed and "yard"), after everything else is laid, so no house built before changes.
 * ========================================================================= */

#define BORDER_MIN_L  0.8f   /* m: the shortest bed worth laying */
#define BORDER_CLEAR  0.15f  /* m: kept off a path, a drive, a porch, a bay */
#define DRAIN_Z0      0.30f  /* m: a drive's drain, in from the boundary's line */
#define DRAIN_W       0.15f

const char *home_finish_name(int f) {
    static const char *const N[YF_COUNT] = { "concrete", "flags", "block", "brick", "flagstone", "gravel", "terracotta", "earth",
                                             "tarmac", "soil", "mulch", "lawn", "grate", "setts" };
    return f >= 0 && f < YF_COUNT ? N[f] : "?";
}

static int pick(Rng *r, const float *w, const int *f, int n) {
    float t = 0.0f;
    for (int i = 0; i < n; ++i) t += w[i];
    float x = rng_float(r) * t;
    for (int i = 0; i < n; ++i) {
        if (x < w[i]) return f[i];
        x -= w[i];
    }
    return f[n - 1];
}
#define PICK(r, ...) do { static const int F_[] = { __VA_ARGS__ }; out = F_; nf = (int)(sizeof(F_) / sizeof(F_[0])); (void)r; } while (0)

enum { ROLE_FRONT = 0, ROLE_REAR, ROLE_DRIVE, ROLE_PATH, ROLE_SIDE };

/* A yard's paving by its region and style (HY_PAVED, HY_PLANTED); poor: how poor the street is (0 .. 1) */
static int paving(Rng *r, int region, int style, int role, float poor) {
    float w[4] = { 1, 1, 1, 1 };
    const int *out = NULL;
    int nf = 0;
    switch (region) {
    case PLAN_REGION_NA:
        if (role == ROLE_FRONT)      { PICK(r, YF_CONCRETE, YF_FLAGSTONE); w[0] = 0.8f; w[1] = 0.2f; }
        else if (role == ROLE_REAR)  { PICK(r, YF_CONCRETE, YF_FLAGSTONE, YF_GRAVEL, YF_BRICK); w[0] = 0.4f; w[1] = 0.3f; w[2] = 0.2f; w[3] = 0.1f; }
        else if (role == ROLE_PATH)  { PICK(r, YF_CONCRETE, YF_FLAGSTONE, YF_BRICK); w[0] = 0.6f; w[1] = 0.25f; w[2] = 0.15f; }
        else                         { PICK(r, YF_CONCRETE); }
        break;
    case PLAN_REGION_UK:
        if (role == ROLE_FRONT)      { PICK(r, YF_FLAGS, YF_BLOCK); w[0] = 0.55f; w[1] = 0.45f; }
        else if (role == ROLE_REAR)  { PICK(r, YF_FLAGS, YF_CONCRETE); w[0] = 0.7f; w[1] = 0.3f; }
        else if (role == ROLE_DRIVE) { PICK(r, YF_BLOCK, YF_BRICK, YF_CONCRETE); w[0] = 0.45f; w[1] = 0.2f; w[2] = 0.35f; }
        else if (role == ROLE_SIDE)  { PICK(r, YF_TARMAC, YF_CONCRETE); w[0] = 0.6f; w[1] = 0.4f; }
        else                         { PICK(r, YF_FLAGS); }
        break;
    case PLAN_REGION_SEU:
        if (role == ROLE_FRONT || role == ROLE_PATH) { PICK(r, YF_TERRACOTTA, YF_FLAGSTONE, YF_CONCRETE); w[0] = 0.45f; w[1] = 0.35f; w[2] = 0.2f; }
        else if (role == ROLE_REAR)  { PICK(r, YF_TERRACOTTA, YF_CONCRETE); }
        else if (role == ROLE_DRIVE) { PICK(r, YF_BLOCK, YF_CONCRETE); }
        else                         { PICK(r, YF_CONCRETE); }
        break;
    case PLAN_REGION_EAS:
        if (style == HS_CHINA && role != ROLE_DRIVE) { PICK(r, YF_BLOCK, YF_FLAGS); }
        else                         { PICK(r, YF_CONCRETE); }
        break;
    case PLAN_REGION_SEA:
        if (role == ROLE_FRONT || role == ROLE_PATH) { PICK(r, YF_CONCRETE, YF_TERRACOTTA); w[0] = 0.6f; w[1] = 0.4f; }
        else                         { PICK(r, YF_CONCRETE); }
        break;
    case PLAN_REGION_SAS:
        if (role == ROLE_FRONT || role == ROLE_PATH) { PICK(r, YF_CONCRETE, YF_TERRACOTTA); w[0] = 0.6f; w[1] = 0.4f; }
        else if (role == ROLE_REAR || role == ROLE_SIDE) { PICK(r, YF_CONCRETE, YF_EARTH); w[0] = 0.6f; w[1] = 0.4f * (0.4f + 1.2f * poor); }
        else                         { PICK(r, YF_CONCRETE); }
        break;
    case PLAN_REGION_MENA:
        if (role == ROLE_FRONT || role == ROLE_PATH) { PICK(r, YF_FLAGSTONE, YF_TERRACOTTA, YF_CONCRETE); w[0] = 0.4f; w[1] = 0.35f; w[2] = 0.25f; }
        else if (role == ROLE_REAR)  { PICK(r, YF_CONCRETE, YF_TERRACOTTA); w[0] = 0.7f; w[1] = 0.3f; }
        else                         { PICK(r, YF_CONCRETE); }
        break;
    case PLAN_REGION_SSA:
    case PLAN_REGION_LAT:
        if (role == ROLE_REAR || role == ROLE_SIDE) {
            PICK(r, YF_CONCRETE, YF_EARTH);
            w[0] = region == PLAN_REGION_SSA ? 0.3f : 0.6f;
            w[1] = (region == PLAN_REGION_SSA ? 0.7f : 0.4f) * (0.4f + 1.2f * poor);
        } else                       { PICK(r, YF_CONCRETE); }
        break;
    default:
        PICK(r, YF_CONCRETE);
        break;
    }
    return pick(r, w, out, nf);
}

/* A yard's finish from its HM2b surface (HY_*): paved and planted the region's paving, gravel, swept earth. */
static int yard_finish(Rng *r, const HGraph *g, int surface, int role, float poor) {
    switch (surface) {
    case HY_GRAVEL: return YF_GRAVEL;
    case HY_SOIL:   return YF_EARTH;
    default:        return paving(r, g->region, g->style, role, poor);
    }
}

/* Whether the plan's rectangle meets anything standing in the yard: a grounded volume, a stair or box on the ground, a
 * chimney mass, or a site other than the yards themselves and the beds and drains being laid (pad: kept off them) */
static int blocked(const HGraph *g, float x0, float z0, float x1, float z1, float pad, int skipKind) {
    for (int i = 0; i < g->nvol; ++i) {
        const HVol *v = &g->vol[i];
        if (v->role == HV_PORCH && v->kind == HP_CANOPY) continue;   /* (over the door, standing on nothing) */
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
        if (s->kind == HE_FRONT || s->kind == HE_REAR || s->kind == HE_PASSAGE || s->kind == skipKind) continue;   /* (a bed or drain laid already blocks) */
        if (x1 + pad > s->x0 && x0 - pad < s->x1 && z1 + pad > s->z0 && z0 - pad < s->z1) return 1;
    }
    return 0;
}

static int add_yard_site(HGraph *g, int kind, int unit, float x0, float z0, float x1, float z1, int fin) {
    if (g->nsite >= HG_MAX_SITE) return -1;
    HSite *s = &g->site[g->nsite];
    memset(s, 0, sizeof(*s));
    s->kind = (uint8_t)kind; s->unit = (int8_t)unit; s->door = -1; s->fin = (uint8_t)fin;
    s->x0 = x0; s->z0 = z0; s->x1 = x1; s->z1 = z1;
    return g->nsite++;
}

/* Beds along a band z0..z1 of unit u from x0 to x1: in the stretches clear of everything standing there (BORDER_CLEAR
 * off it), each BORDER_MIN_L long at least. Steps along x in 0.1 m. */
static void border_band(HGraph *g, int u, float x0, float x1, float z0, float z1, int fin) {
    const float step = 0.1f;
    float run0 = -1.0f;
    for (float x = x0; x <= x1 + 1e-4f; x += step) {
        const float xa = x, xb = fminf(x + step, x1);
        const int clear = xb - xa > 1e-4f && !blocked(g, xa, z0, xb, z1, BORDER_CLEAR, -1);
        if (clear && run0 < 0.0f) run0 = xa;
        if ((!clear || xb >= x1 - 1e-4f) && run0 >= 0.0f) {
            const float end = clear ? xb : xa;
            if (end - run0 >= BORDER_MIN_L) add_yard_site(g, HE_BORDER, u, run0, z0, end, z1, fin);
            run0 = -1.0f;
        }
        if (xb >= x1 - 1e-4f) break;
    }
}

static int site_of(const HGraph *g, int kind, int u) {
    for (int i = 0; i < g->nsite; ++i) if (g->site[i].kind == kind && g->site[i].unit == u) return i;
    return -1;
}

void home_yards(HGraph *g) {
    if (g->empty || g->nunit <= 0) return;
    const int mi = home_main(g);
    if (mi < 0) return;
    const HVol *m = &g->vol[mi];
    Rng r = rng_make(hash_combine(g->seed, 0x7A4D0001u));   /* stream(seed, "yard") */
    const float aff = g->affluence, poor = 1.0f - aff;
    const int na = g->region == PLAN_REGION_NA;
    const int bedFin = na && aff > 0.45f ? YF_MULCH : YF_SOIL;
    for (int k = 0; k < g->nunit; ++k) {
        const HUnit *un = &g->unit[k];
        const int fi = site_of(g, HE_FRONT, k), ri = site_of(g, HE_REAR, k);
        const int fs = fi >= 0 ? g->site[fi].surface : HY_PAVED, rs = ri >= 0 ? g->site[ri].surface : HY_PAVED;
        int ff = yard_finish(&r, g, fs, ROLE_FRONT, poor);
        const int rf = yard_finish(&r, g, rs, ROLE_REAR, poor);
        /* lawn strips: the colonial's and the mid-century's, only where the street is well off (the user, 2026-12-07) */
        const int lawn = (g->style == HS_BUILDERCOLONIAL || g->style == HS_MIDCENTURY) && aff >= 0.65f && m->z0 >= 2.0f;
        if (lawn) ff = YF_LAWN;
        if (fi >= 0) g->site[fi].fin = (uint8_t)ff;
        if (ri >= 0) g->site[ri].fin = (uint8_t)rf;
        /* the path: the yard's own paving where the yard is paved and the region lays them alike, else its own */
        const int pathOwn = paving(&r, g->region, g->style, ROLE_PATH, poor);
        const int driveOwn = paving(&r, g->region, g->style, ROLE_DRIVE, poor);
        const int paved = fs == HY_PAVED || fs == HY_PLANTED;
        for (int i = 0; i < g->nsite; ++i) {
            HSite *s = &g->site[i];
            if (s->unit != k) continue;
            if (s->kind == HE_PATH) {
                s->fin = (uint8_t)(paved && !lawn && g->region != PLAN_REGION_NA ? ff : pathOwn);
                if (s->fin == YF_EARTH || s->fin == YF_GRAVEL) s->fin = YF_CONCRETE;
                s->yk = YK_WORN;
            } else if (s->kind == HE_DRIVE) {
                s->fin = (uint8_t)driveOwn;
                s->yk = YK_OIL;
            }
        }
        /* a drain across each drive's mouth, inside its gate: always at a link house's car porch (its sheet's), about half
         * the time in Britain and East Asia, less elsewhere */
        const float pDrain = g->region == PLAN_REGION_SEA ? 1.0f : g->region == PLAN_REGION_UK || g->region == PLAN_REGION_EAS ? 0.5f
                           : na ? 0.25f : 0.35f;
        const int nsite0 = g->nsite;
        for (int i = 0; i < nsite0; ++i) {
            const HSite s = g->site[i];
            if (s.unit != k || s.kind != HE_DRIVE || s.z0 > 0.05f || s.z1 < DRAIN_Z0 + DRAIN_W + 1.0f || s.x1 - s.x0 < 1.5f) continue;
            if (!(rng_float(&r) < pDrain)) continue;
            add_yard_site(g, HE_DRAIN, k, s.x0 + 0.05f, DRAIN_Z0, s.x1 - 0.05f, DRAIN_Z0 + DRAIN_W, YF_GRATE);
        }
        /* the beds: a planted yard's along its front boundary inside it (none where a raised bed stands behind the wall) and
         * at the house's foundation; a lawn's at the foundation (the colonial's); a planted back's along its back fence */
        const float fd = m->z0;
        const int raised = site_of(g, HE_BED, k) >= 0;
        if ((fs == HY_PLANTED || lawn) && fd >= 1.8f) {
            const float d = fminf(rng_range(&r, 0.6f, 1.0f), 0.35f * fd);
            if (fs == HY_PLANTED && !raised) border_band(g, k, un->x0 + 0.25f, un->x1 - 0.25f, 0.25f, 0.25f + d, bedFin);
            /* (off the wall by the clearance: a strip of the yard's paving between, as a drip strip) */
            if ((lawn || (rng_float(&r) < 0.5f)) && fd >= 2.6f + d) border_band(g, k, un->x0 + 0.3f, un->x1 - 0.3f, fd - BORDER_CLEAR - 0.02f - d, fd - BORDER_CLEAR - 0.02f, bedFin);
        }
        const float rear = home_unit_rear(g, k), rd = un->depth - rear;
        /* the passage beside the house, front yard to back: the side's own paving (Britain's tarmac), else the back's */
        if (rear > m->z0 + 0.3f) {
            const int pf = paving(&r, g->region, g->style, ROLE_SIDE, poor);
            const int pi = add_yard_site(g, HE_PASSAGE, k, un->x0, m->z0, un->x1, rear, rf == YF_EARTH || rf == YF_GRAVEL ? rf : pf);
            if (pi >= 0) g->site[pi].yk = YK_WORN;
        }
        if (rs == HY_PLANTED && rd >= 3.0f) {
            const float d = fminf(rng_range(&r, 0.7f, 1.2f), 0.3f * rd);
            border_band(g, k, un->x0 + 0.25f, un->x1 - 0.25f, un->depth - 0.25f - d, un->depth - 0.25f, bedFin);
        }
    }
}
