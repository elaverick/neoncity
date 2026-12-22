#include "city_internal.h"
#include "home.h"
#include "terrain.h"

/* ===========================================================================
 * The houses' plots (residential roadmap HM1, ~/.claude/plans/residential-buildings.md;
 * the target in docs/residential-target.md, "Plots")
 *
 * A suburb block (ZONE_SUBURB) is cut into plots along its streets, each
 * plot running in from its street: boundary, front garden, house, rear
 * garden (section 13.5's order). Each street side of the block is a strip as deep
 * as a plot, laid with one archetype (a street's houses are built together):
 * terraces in rows of 4.2-6 m units at most 48 m long with a passage between
 * rows, semi-detached pairs, or detached houses. The archetype comes from the
 * city's region (plan_settlement_region), and so since HM2b do the plots'
 * frontages, depths and yards (home_yard): a megacity's are tight, small and
 * mostly paved, some rows parking in their front yards.
 * The local streets are laid first, then the busier ones, the longest first;
 * a later strip keeps clear of the earlier ones, so a corner plot fronts one
 * street and the side street's first plot starts behind its rear garden. The
 * plan cuts a suburb into blocks about two plots deep (plan.c, split_suburb),
 * so they meet back to back; what a block leaves between them is backland
 * (yards, HM7).
 * ========================================================================= */

#define STRIP_MIN_LEN   10.0
#define PROBE           0.5     /* m: the step the free stretches of a strip are found at */
#define MAX_STRIPS      PLAN_MAX_PV

typedef struct Strip {
    DVec2 o, t, n;          /* origin on the lot's edge, along it, into the block */
    double u0, u1, depth;   /* the part its plots take */
    int back;               /* HM7b1b: what its plots' rear line faces (HPB_*) */
} Strip;

/* The u-extent of the convex polygon along v = const in the frame (o, t, n). */
static int slice(const Poly *p, DVec2 o, DVec2 t, DVec2 n, double v, double *lo, double *hi) {
    *lo = 1e300; *hi = -1e300;
    for (int i = 0; i < p->n; ++i) {
        DVec2 a = dsub(p->v[i], o), b = dsub(p->v[(i + 1) % p->n], o);
        double ua = ddot(a, t), va = ddot(a, n), ub = ddot(b, t), vb = ddot(b, n);
        if ((va - v) * (vb - v) > 0.0) continue;
        if (fabs(vb - va) < 1e-9) { *lo = fmin(*lo, fmin(ua, ub)); *hi = fmax(*hi, fmax(ua, ub)); }
        else { double u = ua + (ub - ua) * (v - va) / (vb - va); *lo = fmin(*lo, u); *hi = fmax(*hi, u); }
    }
    return *lo <= *hi;
}

/* An oriented rectangle: centre, unit axes, half extents. */
typedef struct ORect { DVec2 c, a, b; double ha, hb; } ORect;

static ORect strip_rect(DVec2 o, DVec2 t, DVec2 n, double u0, double u1, double v0, double v1) {
    ORect r;
    r.c = dadd(o, dadd(dscale(t, 0.5 * (u0 + u1)), dscale(n, 0.5 * (v0 + v1))));
    r.a = t; r.b = n; r.ha = 0.5 * (u1 - u0); r.hb = 0.5 * (v1 - v0);
    return r;
}

static double orect_reach(const ORect *r, DVec2 axis) { return r->ha * fabs(ddot(r->a, axis)) + r->hb * fabs(ddot(r->b, axis)); }

/* Separating axes: whether two oriented rectangles overlap. */
static int orect_overlap(const ORect *p, const ORect *q) {
    DVec2 d = dsub(q->c, p->c), ax[4] = { p->a, p->b, q->a, q->b };
    for (int k = 0; k < 4; ++k)
        if (fabs(ddot(d, ax[k])) > orect_reach(p, ax[k]) + orect_reach(q, ax[k])) return 0;
    return 1;
}

/* The archetypes' weights by region (detached, semi, terrace): docs/residential-target.md,
 * "Regions". North America's pairs are duplexes, one house in eight beside its detached ones (HM5n2a, the user's: a pair's
 * halves 6-8 m to a house's 9-12.5, 0.18 of the houses' street sides in pairs build one in eight: city_test measures it), and rowhouses
 * only in the north-east's old cities. */
static void region_weights(int region, double lat, double lon, float w[HOME_ARCH_COUNT]) {
    static const float W[PLAN_REGION_COUNT][HOME_ARCH_COUNT] = {
        { 0.738f, 0.162f, 0.10f },   /* na */
        { 0.31f, 0.31f, 0.38f },   /* uk: section 13.9's suburb weights over its houses */
        { 0.40f, 0.00f, 0.60f },   /* seu: terraced townhouses, detached villas */
        { 0.60f, 0.00f, 0.40f },   /* eas */
        { 0.25f, 0.05f, 0.70f },   /* sea: terraces most */
        { 0.35f, 0.00f, 0.65f },   /* sas */
        { 0.60f, 0.00f, 0.40f },   /* mena: walled detached, courtyard rows */
        { 0.90f, 0.00f, 0.10f },   /* ssa */
        { 0.15f, 0.00f, 0.85f },   /* lat: attached rows */
    };
    for (int k = 0; k < HOME_ARCH_COUNT; ++k) w[k] = W[region][k];
    if (region == PLAN_REGION_NA && lon > -82.0 && lat > 37.0) { w[0] = 0.369f; w[1] = 0.081f; w[2] = 0.55f; }   /* the north-east's rowhouses */
}

/* Frontage of a plot (m), per unit of a terrace, a half of a pair or a detached house: the region's (HM2b). */
static void frontage(int arch, int region, double *lo, double *hi) {
    const HomeYard *Y = home_yard(region);
    *lo = Y->width[arch][0]; *hi = Y->width[arch][1];
}

/* A plot's depth by archetype, the region's (HM2b: tight, between Tokyo's and a British terraced street's). */
static double plot_depth(int arch, int region, Rng *r) {
    const HomeYard *Y = home_yard(region);
    return rng_range(r, Y->depth[arch][0], Y->depth[arch][1]);
}

/* The front yard (HM2b): the region's small one, or a car's depth where the row parks in it (and the plot
 * leaves a house and the rear yard behind). Returns its depth; *pad says which. */
static float front_yard(int arch, int region, float depth, uint32_t h, uint8_t *pad) {
    const HomeYard *Y = home_yard(region);
    const float room = depth - HOME_HOUSE_MIN - Y->rearMin;
    *pad = hash_float(hash_combine(h, 0x9AD0u)) < Y->pad[arch] && room >= HOME_PAD0;
    float f = *pad ? HOME_PAD0 + (HOME_PAD1 - HOME_PAD0) * hash_float(h) : Y->front0 + (Y->front1 - Y->front0) * hash_float(h);
    if (*pad && f > room) f = room;
    return fmaxf(Y->frontMin, fminf(f, room));
}

typedef struct PlotCtx {
    const Block *bk;
    HomePlot    *out;
    int          n, max, rows, region;
    double       lat, lon;
    int          prewar;   /* HM7b1a: the strip backs onto a British back lane: its rows the pre-war terraces' */
    EstateGround *E;       /* HM8c: an estate's ground, laid with its rows (NULL: not wanted) */
} PlotCtx;

/* The harness's forcing (city_home_force): an archetype for every street, a style for every row. */
static int g_forceArch = -1, g_forceStyle = -1, g_forceStoreys = 0;
void city_home_force(int arch, int style) {
    g_forceArch = arch >= 0 && arch < HOME_ARCH_COUNT ? arch : -1;
    g_forceStyle = style >= 0 && style < HS_COUNT ? style : -1;
    plan_force_back_region(g_forceStyle >= 0 ? home_style_region(g_forceStyle) : -1);   /* HM7b1a: its back lanes the style's region's */
}
/* HM7b1a: the survey's (city_test --home lanes): every plot laid as a region's, the lanes that region's (-1: the city's) */
static int g_forceRegion = -1;
void city_home_force_region(int region) {
    g_forceRegion = region >= 0 && region < PLAN_REGION_COUNT ? region : -1;
    plan_force_back_region(g_forceRegion >= 0 ? g_forceRegion : g_forceStyle >= 0 ? home_style_region(g_forceStyle) : -1);
}
/* HM5b2: every row's storeys forced too (a style's rarer body for the captures: Korea's one-storey hanok); 0 lets them be */
void city_home_force_storeys(int n) { g_forceStoreys = n >= 1 && n <= HOME_STOREYS_MAX ? n : 0; }

/* A row's style: a row is built as one, its storeys and front garden the row's; a street's houses were mostly built
 * together, so three rows in four take the street's style and storeys (built: the hash they come from). */
static int row_style(const PlotCtx *P, uint32_t road, int arch, uint32_t rowSeed, uint32_t *built) {
    *built = hash_float(hash_combine(rowSeed, 0x5702u)) < 0.75f ? hash_combine(road, (uint32_t)arch) : rowSeed;
    if (g_forceStyle >= 0) return g_forceStyle;
    const uint64_t only = P->prewar ? (1ull << HS_VICTORIAN | 1ull << HS_GEORGIAN | 1ull << HS_TENEMENT) : ~0ull;
    return home_style_pick_in(P->region, arch, P->lat, P->lon, hash_combine(*built, 0x57E1u), only);
}

static void add_plot(PlotCtx *P, const Strip *s, uint32_t road, double u0, double u1, int arch, int unit, int units, uint32_t rowSeed) {
    if (P->n >= P->max) return;
    HomePlot *p = &P->out[P->n];
    memset(p, 0, sizeof(*p));
    p->ox = s->o.x; p->oz = s->o.z;
    p->tx = (float)s->t.x; p->tz = (float)s->t.z;
    p->nx = (float)s->n.x; p->nz = (float)s->n.z;
    p->u0 = (float)u0; p->u1 = (float)u1;
    p->depth = (float)s->depth;
    p->seed = hash_combine(rowSeed, (uint32_t)unit + 1u);
    p->road = road;
    p->row = (uint16_t)P->rows;
    p->arch = (uint8_t)arch;
    p->unit = (uint8_t)unit; p->units = (uint8_t)units;
    p->region = (uint8_t)P->region;
    p->back = (uint8_t)s->back;
    uint32_t built;
    p->style = (uint8_t)row_style(P, road, arch, rowSeed, &built);
    p->storeys = (uint8_t)(g_forceStoreys ? g_forceStoreys : home_style_storeys(p->style, arch, hash_combine(built, 0x5701u)));
    /* the row's front yard, with room behind it for the house and the rear yard */
    p->front = front_yard(arch, P->region, p->depth, hash_combine(rowSeed, 0xF407u), &p->pad);
    /* a style built on the street line (HM5e1: townhouses, shophouses, courtyard houses, colonial and self-built rows)
     * has no front yard, and parks in the street */
    if (home_style_street(p->style)) { p->front = 0.0f; p->pad = 0; }
    /* HM5n2a: a craftsman's raised veranda and its steps want the yard a stoop's run deeper (its sheet's panels 1-6) */
    /* (HM5n2c: and a triple-decker's porch stack and its stair up the basement's height, 2.2 m: its basement the taller) */
    if ((p->style == HS_CRAFTSMAN || p->style == HS_TRIPLEDECKER) && !p->pad)
        p->front = fminf(p->front + (p->style == HS_TRIPLEDECKER ? 2.2f : 1.5f), fmaxf(p->front, p->depth - HOME_HOUSE_MIN - home_yard(P->region)->rearMin));
    /* HM7b1b: a row laid hard against the row before it on the strip (semis and detached houses end to end), both drawing
     * their boundaries (a style without a sheet draws none: home_bounds): the two share a side line, the row before draws
     * it from its house front back (nbFront) */
    if (unit == 0 && P->n > 0) {
        HomePlot *q = &P->out[P->n - 1];
        if (q->row != (uint16_t)P->rows && q->ox == s->o.x && q->oz == s->o.z && fabsf(q->u1 - (float)u0) < 0.01f &&
            home_retrofit_style(p->style) && home_retrofit_style(q->style)) { p->nb |= 1; q->nb |= 2; p->nbFront = q->front; }
    }
    P->n++;
}

/* Lays one archetype's rows along [a, b] of the strip; returns where the last plot ends. */
static double lay_rows(PlotCtx *P, const Strip *s, uint32_t road, int arch, double a, double b, Rng *r) {
    double lo, hi, x = a, end = a;
    frontage(arch, P->region, &lo, &hi);
    while (P->n < P->max) {
        uint32_t rowSeed = hash_combine(P->bk->seed ^ 0x40FE0u, (uint32_t)P->rows * 2654435761u);
        if (arch == HOME_TERRACE) {
            /* (HM5d2: the row's style first: a tenement's units are closes, wider than a house's, two of them a row at least) */
            uint32_t built;
            const int style = row_style(P, road, arch, rowSeed, &built);
            float flo, fhi;
            home_style_frontage(style, arch, P->region, &flo, &fhi);
            double w = rng_range(r, flo, fhi);
            int units = (int)floor(fmin(48.0, b - x) / w);
            if (units > 12) units = 12;
            if (units < home_style_min_units(style, arch)) break;
            for (int k = 0; k < units; ++k) add_plot(P, s, road, x + k * w, x + (k + 1) * w, arch, k, units, rowSeed);
            end = x + units * w;
            x = end + rng_range(r, 1.2f, 3.0f);   /* a passage to the rear gardens */
        } else if (arch == HOME_SEMI) {
            double w = rng_range(r, (float)lo, (float)hi);
            if (b - x < 2.0 * w) break;
            add_plot(P, s, road, x, x + w, arch, 0, 2, rowSeed);
            add_plot(P, s, road, x + w, x + 2.0 * w, arch, 1, 2, rowSeed);
            end = x = x + 2.0 * w;
        } else {
            /* (HM5n2b1: a style's own frontage where it has one: the colonial's wider lot for its five bays and garage wing; the
             * row's style first, as a terrace's; HM10b3a: its design 3's owners' own, as its plot's seed draws it: add_plot's) */
            double dlo = lo, dhi = hi, slo = lo;
            {
                uint32_t built;
                float flo, fhi, glo, ghi;
                const int style = row_style(P, road, arch, rowSeed, &built);
                home_plot_frontage(style, arch, P->region, hash_combine(rowSeed, 1u), &flo, &fhi);
                home_style_frontage(style, arch, P->region, &glo, &ghi);
                dlo = flo; dhi = fhi; slo = glo;
            }
            double w = rng_range(r, (float)dlo, (float)dhi);
            if (b - x < w) { if (b - x >= dlo) w = b - x; else if (b - x >= slo) w = b - x; else break; }
            add_plot(P, s, road, x, x + w, arch, 0, 1, rowSeed);
            end = x = x + w;
        }
        P->rows++;
    }
    return end;
}

/* ---------------------------------------------------------------------------
 * Blocks of flats (HM8a, ~/.claude/plans/residential-buildings.md "HM8a")
 * ------------------------------------------------------------------------- */

static int g_forceBlock = -1;   /* (-2: no blocks anywhere, the A/B's) */
void city_home_force_block(int arch) { g_forceBlock = home_arch_block(arch) || arch == -2 ? arch : -1; }
void city_home_force_extras(int mask) { home_block_force_extras(mask); }   /* HM9a3 */
static int g_forceHorse = 0, g_forceRing = 0;
void city_home_force_horseshoe(int on) { g_forceHorse = on; }
void city_home_force_ring(int on) { g_forceRing = on; }
static int g_forceService = 0;
void city_home_force_service(int on) { g_forceService = on; }   /* HM9b1 */
int city_home_force_kit(const char *code) {   /* HM8b2 */
    if (!code || !strcmp(code, "off")) { home_block_force_kit(-1); return 1; }
    const int k = home_block_kit_code(code);
    if (k < 0) return 0;
    home_block_force_kit(k);
    return 1;
}

int city_estate_blocks(const Block *bk) {
    if (bk->zone != ZONE_RESIDENTIAL || bk->lot.n < 3 || g_forceBlock == -2) return 0;
    /* (HM9a1: lots.c fill_estate's slab estates, its 60%, laid with blocks too, the user's: its point towers' estates stay) */
    return g_forceBlock >= 0 || hash_float(hash_combine(bk->seed, 0xE57Au)) < 0.5f || hash_float(hash_combine(bk->seed, 6u)) < 0.6f;
}
int city_block_homes(const Block *bk) { return bk->zone == ZONE_SUBURB || city_estate_blocks(bk); }

/* A block's line (a suburb's street side, an estate's row): its blocks' storeys, bay and depth the line's (built together),
 * their forecourt; an estate row behind the first faces the court before it */
typedef struct BLine { int arch, storeys, form, podium; float bay, front, depth, podE; uint8_t court; uint32_t scheme; } BLine;

static void block_line(BLine *L, int arch, uint32_t h, int cap, uint8_t court, uint32_t scheme, float density) {
    L->arch = arch;
    L->form = L->podium = 0;
    if (arch == HOME_BRUTALIST) L->storeys = home_block_brut_line(hash_combine(h, 1u), cap, density, &L->form, &L->podium);   /* HM9a1 */
    else L->storeys = home_block_storeys(arch, hash_combine(h, 1u), cap);
    L->bay = home_block_bay(hash_combine(h, 2u));
    L->depth = home_block_depth_want(arch, L->form, L->podium, L->storeys, L->bay, hash_combine(h, 3u), &L->front);
    /* HM9a2a: the podium runs round the slab's ends, 2-3 m past each (the plan's "Podium round the ends") */
    L->podE = L->podium ? 2.0f + hash_float(hash_combine(h, 0x90DEu)) : 0.0f;
    L->court = court;
    L->scheme = scheme;
}

/* Lays a line's blocks along [a, b] of a strip, 9-15 m between them, the run of them centred in the stretch; each a row of
 * core sections (home_block_sections), a plot a section. HM9a2a: a podium's ends (L->podE) take their room past each block's
 * plots, the gaps between them kept. Returns where the last ends (a, none). */
static double lay_blocks(PlotCtx *P, const Strip *s, uint32_t road, const BLine *L, double a, double b, Rng *r) {
    float w[32][HG_MAX_UNITS];
    int nsec[32], nb = 0;
    double gap[32], used = 0.0;
    const double pe = L->podE;
    for (double x = a; nb < 32;) {
        const uint32_t h = hash_combine(P->bk->seed ^ 0xB10Cu, (uint32_t)(P->rows + nb) * 2654435761u);
        const int n = home_block_sections(L->arch, L->form, L->storeys, h, b - x - 2.0 * pe, L->bay, w[nb], 8);
        if (n <= 0) break;
        double len = 0.0;
        for (int k = 0; k < n; ++k) len += w[nb][k];
        nsec[nb] = n;
        gap[nb] = rng_range(r, 9.0f, 15.0f);
        used += len + 2.0 * pe + (nb ? gap[nb - 1] : 0.0);
        x += len + 2.0 * pe + gap[nb];
        nb++;
    }
    if (!nb) return a;
    double x = a + 0.5 * (b - a - used) + pe;
    for (int q = 0; q < nb && P->n + nsec[q] <= P->max; ++q) {
        const uint32_t rowSeed = hash_combine(P->bk->seed ^ 0xB10Cu, (uint32_t)P->rows * 2654435761u);
        for (int k = 0; k < nsec[q]; ++k) {
            HomePlot *p = &P->out[P->n++];
            memset(p, 0, sizeof(*p));
            p->ox = s->o.x; p->oz = s->o.z;
            p->tx = (float)s->t.x; p->tz = (float)s->t.z;
            p->nx = (float)s->n.x; p->nz = (float)s->n.z;
            p->u0 = (float)x; p->u1 = (float)(x + w[q][k]);
            x += w[q][k];
            p->depth = (float)s->depth;
            p->front = L->front;
            p->seed = hash_combine(rowSeed, (uint32_t)k + 1u);
            p->road = road;
            p->row = (uint16_t)P->rows;
            p->arch = (uint8_t)L->arch;
            p->unit = (uint8_t)k; p->units = (uint8_t)nsec[q];
            p->storeys = (uint8_t)L->storeys;
            p->region = (uint8_t)P->region;
            /* (a block's style is none of the houses': the region's first detached style, for what reads a style's region) */
            p->style = (uint8_t)home_style_pick_in(P->region, HOME_DETACHED, P->lat, P->lon, rowSeed, ~0ull);
            p->back = HPB_OPEN;
            p->bays = (uint8_t)floorf(w[q][k] / L->bay + 0.5f);
            p->court = L->court;
            p->scheme = L->scheme;
            p->form = (uint8_t)L->form; p->podium = (uint8_t)L->podium;
            p->podE = (float)pe;
        }
        x += gap[q] + 2.0 * pe;
        P->rows++;
    }
    return x;
}

/* HM9b1: Trellick's slab as an estate's first row (the plan's "HM9b1"): the service slab (L's, its sections and tower from hs, the
 * plots' chain) at the row's end its tower faces, the tower outward; the rest of [a, b] a brutalist line capped at 12 storeys
 * (Trellick's low wing) where 16 m or more remain, 9-15 m between; alone, centred, where they do not. 0 if the slab does not fit. */
static int lay_service(PlotCtx *P, const Strip *s, uint32_t road, const BLine *L, double a, double b, uint32_t hs, Rng *r, float density) {
    float w[HG_MAX_UNITS];
    const int n = home_block_sections(HOME_BRUTALIST, BRF_SERVICE, L->storeys, hs, b - a, L->bay, w, HG_MAX_UNITS);
    if (n < 2 || P->n + n > P->max) return 0;
    double len = 0.0;
    for (int k = 0; k < n; ++k) len += w[k];
    HSvc sv;
    home_block_svc(hs, &sv);
    const double gapB = rng_range(r, 9.0f, 15.0f), rest = b - a - len - gapB;
    BLine L2;
    block_line(&L2, HOME_BRUTALIST, hash_combine(hs, 0x5E7Du), 12, L->court, L->scheme, density);
    L2.front = L->front; L2.podium = 0; L2.podE = 0.0f;
    const int beside = rest >= 16.0;
    double x = beside ? (sv.end ? b - len : a) : a + 0.5 * (b - a - len);
    if (beside && sv.end) lay_blocks(P, s, road, &L2, a, a + rest, r);   /* (the low wing before it: the plots in order along the row) */
    if (P->n + n > P->max) return 1;
    const uint32_t rowSeed = hash_combine(P->bk->seed ^ 0xB10Cu, (uint32_t)P->rows * 2654435761u);
    for (int k = 0; k < n; ++k) {
        HomePlot *p = &P->out[P->n++];
        memset(p, 0, sizeof(*p));
        p->ox = s->o.x; p->oz = s->o.z;
        p->tx = (float)s->t.x; p->tz = (float)s->t.z;
        p->nx = (float)s->n.x; p->nz = (float)s->n.z;
        p->u0 = (float)x; p->u1 = (float)(x + w[k]);
        x += w[k];
        p->depth = (float)s->depth;
        p->front = L->front;
        p->seed = hash_combine(hs, (uint32_t)k + 1u);
        p->road = road;
        p->row = (uint16_t)P->rows;
        p->arch = HOME_BRUTALIST;
        p->unit = (uint8_t)k; p->units = (uint8_t)n;
        p->storeys = (uint8_t)L->storeys;
        p->region = (uint8_t)P->region;
        p->style = (uint8_t)home_style_pick_in(P->region, HOME_DETACHED, P->lat, P->lon, rowSeed, ~0ull);
        p->back = HPB_OPEN;
        p->bays = (uint8_t)floorf((w[k] - (k == (sv.end ? n - 1 : 0) ? sv.room : 0.0f)) / L->bay + 0.5f);
        p->court = L->court;
        p->scheme = L->scheme;
        p->form = BRF_SERVICE;
        p->chain = hs;
        p->svc = k == (sv.end ? n - 1 : 0) ? sv.room : 0.0f;
    }
    P->rows++;
    if (beside && !sv.end) lay_blocks(P, s, road, &L2, b - rest, b, r);
    return 1;
}

/* ---------------------------------------------------------------------------
 * Back lanes (HM7b1a, ~/.claude/plans/residential-buildings.md "HM7b1a")
 * ------------------------------------------------------------------------- */

/* the city's region (the harness's forced style's for the lanes, plan_back_region) and its place */
static int city_region(double *lat, double *lon) {
    const TerrainFrame *tf = terrain_frame();
    const int k = tf && tf->settlement > 0 ? tf->settlement : 0;
    plan_settlement_latlon(k, lat, lon);
    return plan_region_of(*lat, *lon);
}

/* the lot's edge the point p lies on (nearest), or -1 */
static int lot_edge_at(const Poly *lot, DVec2 p) {
    int best = -1;
    double bd = 0.3;
    for (int i = 0; i < lot->n; ++i) {
        const double d = seg_dist(p, lot->v[i], lot->v[(i + 1) % lot->n]);
        if (d < bd) { bd = d; best = i; }
    }
    return best;
}

/* the lot within the band |dot(p - o, a)| <= w / 2 (convex in, convex out) */
static int band_clip(const Poly *lot, DVec2 o, DVec2 a, double w, DVec2 *out) {
    DVec2 t[LANE_MAX_V + 4];
    int n = 0;
    for (int pass = 0; pass < 2; ++pass) {
        const DVec2 *in = pass ? t : lot->v;
        const int m = pass ? n : lot->n;
        DVec2 *dst = pass ? out : t;
        const double sg = pass ? -1.0 : 1.0;   /* keep sg * dot(p - o, a) <= w / 2 */
        int k = 0;
        for (int i = 0; i < m && k < LANE_MAX_V; ++i) {
            const DVec2 p = in[i], q = in[(i + 1) % m];
            const double dp = sg * ddot(dsub(p, o), a) - 0.5 * w, dq = sg * ddot(dsub(q, o), a) - 0.5 * w;
            if (dp <= 0.0) dst[k++] = p;
            if ((dp <= 0.0) != (dq <= 0.0) && k < LANE_MAX_V) dst[k++] = dadd(p, dscale(dsub(q, p), dp / (dp - dq)));
        }
        n = k;
        if (n < 3) return 0;
    }
    return n;
}

int city_block_lane(const Block *bk, CityLane *L) {
    memset(L, 0, sizeof(*L));
    if (bk->zone != ZONE_SUBURB || bk->back <= 0.0f || bk->lot.n < 3) return 0;
    const Poly *lot = &bk->lot;
    double lat, lon;
    const int city = city_region(&lat, &lon), reg = plan_back_region(city);
    const DVec2 a = dnorm(dv(bk->bax, bk->baz)), d = dv(-a.z, a.x);
    /* the band down the lot's middle across a */
    double amin = 1e300, amax = -1e300;
    for (int i = 0; i < lot->n; ++i) { const double k = ddot(lot->v[i], a); amin = fmin(amin, k); amax = fmax(amax, k); }
    const double w = bk->back, side = 0.5 * (amax - amin - w);
    /* its sides as deep as a plot: the region's least to its deepest (HM2b's tight plots; a deeper block keeps its backland,
     * HM7b3's lock-ups) */
    const HomeYard *Y = home_yard(reg);
    double deepest = 0.0;
    for (int k = 0; k < HOME_ARCH_COUNT; ++k) deepest = fmax(deepest, Y->depth[k][1]);
    if (side < Y->frontMin + HOME_HOUSE_MIN + Y->rearMin || side > deepest) return 0;
    const DVec2 cen = poly_centroid(lot);
    const double cd = ddot(cen, d), ca = 0.5 * (amin + amax);
    L->o = dadd(dscale(a, ca), dscale(d, cd));
    L->a = a; L->d = d; L->w = (float)w;
    double lo, hi;
    if (!slice(lot, L->o, d, a, 0.0, &lo, &hi) || hi - lo < STRIP_MIN_LEN) return 0;
    L->u0 = lo; L->u1 = hi;
    L->n = band_clip(lot, L->o, a, w, L->v);
    if (L->n < 3) return 0;
    /* its mouths: where each end meets a street (not a river's bank, nor the city's edge) */
    for (int e = 0; e < 2; ++e) {
        const double u = e ? hi : lo;
        const int ei = lot_edge_at(lot, dadd(L->o, dscale(d, u)));
        L->open[e] = ei >= 0 && lot->e[ei].cls != ROAD_NONE && !lot->e[ei].bank;
        for (int s = 0; s < 2; ++s) {
            const double off = (s ? 0.5 : -0.5) * w;
            double l2, h2;
            if (!slice(lot, L->o, d, a, off, &l2, &h2)) { l2 = lo; h2 = hi; }
            L->m[e][s] = dadd(L->o, dadd(dscale(d, e ? h2 : l2), dscale(a, off)));
        }
    }
    L->region = (uint8_t)reg;
    L->seed = hash_combine(bk->seed, 0xBAC7u);
    const DVec2 mid = dadd(L->o, dscale(d, 0.5 * (lo + hi)));
    L->affluence = plan_affluence(mid.x, mid.z);
    /* its surface (the regions' lanes on the HM7b board), worse where the street is poorer */
    const float r0 = hash_float(hash_combine(L->seed, 1u)), aff = L->affluence;
    const int poor = aff < 0.35f;
    L->fin = YF_CONCRETE;
    switch (reg) {
    case PLAN_REGION_UK:   L->fin = r0 < 0.6f ? YF_SETTS : YF_TARMAC; L->marks = YK_CHANNEL; break;
    case PLAN_REGION_NA:   L->fin = r0 < 0.7f ? YF_CONCRETE : YF_TARMAC; L->marks = L->fin == YF_CONCRETE ? YK_CHANNEL : 0; break;
    case PLAN_REGION_SEU:  L->fin = r0 < 0.4f ? YF_BLOCK : r0 < 0.8f ? YF_CONCRETE : YF_TARMAC; break;
    case PLAN_REGION_EAS:  L->fin = r0 < 0.6f ? YF_TARMAC : YF_CONCRETE; L->drain = hash_float(hash_combine(L->seed, 2u)) < 0.5f ? 1 : 0; break;
    case PLAN_REGION_SEA:  L->fin = YF_CONCRETE; L->drain = 1; break;
    case PLAN_REGION_SAS:  L->fin = poor && r0 < 0.6f ? YF_EARTH : YF_CONCRETE; L->drain = L->fin == YF_CONCRETE; break;
    case PLAN_REGION_MENA: L->fin = r0 < 0.6f ? YF_CONCRETE : YF_TARMAC; break;
    case PLAN_REGION_SSA:  L->fin = aff > 0.6f && r0 < 0.5f ? YF_CONCRETE : YF_EARTH; break;
    case PLAN_REGION_LAT:  L->fin = poor && r0 < 0.6f ? YF_EARTH : YF_CONCRETE; break;
    default: break;
    }
    if (L->drain && hash_float(hash_combine(L->seed, 3u)) < 0.5f) L->drain = 2;
    /* Britain's gated entries: a third of its lanes, both mouths (the user, 2026-12-08) */
    L->gated = reg == PLAN_REGION_UK && (L->open[0] || L->open[1]) && hash_float(hash_combine(L->seed, 4u)) < 1.0f / 3.0f;
    return 1;
}

/* The lane's lamps: the streets' lamp every LANE_LAMP_STEP or so down it on alternate sides, 0.3 m in from its side, the arm
 * across it; none within 6 m of an end (the mouth's own street lamps light it there). The street's kind of lamp. */
#define LANE_LAMP_STEP 30.0
int city_lane_lamps(const Block *bk, const CityLane *L, Lamp *out, int max) {
    const double len = L->u1 - L->u0 - 12.0;
    if (len < 1.0) return 0;
    const int n = (int)floor(len / LANE_LAMP_STEP) + 1;
    int type = 0;
    for (int i = 0; i < bk->lot.n; ++i) if (bk->lot.e[i].id) { type = bk->lot.e[i].lamp; break; }
    int k = 0;
    for (int i = 0; i < n && k < max; ++i) {
        const double u = L->u0 + 6.0 + (n > 1 ? len * (double)i / (double)(n - 1) : 0.5 * len);
        const double s = ((i + (int)(L->seed & 1u)) & 1) ? 1.0 : -1.0;
        const DVec2 q = dadd(L->o, dadd(dscale(L->d, u), dscale(L->a, s * (0.5 * L->w - 0.3))));
        Lamp *lp = &out[k++];
        lp->x = q.x; lp->z = q.z;
        lp->dx = (float)(-s * L->a.x); lp->dz = (float)(-s * L->a.z);
        lp->type = type;
    }
    return k;
}

/* ---------------------------------------------------------------------------
 * Lock-ups (HM7b3, ~/.claude/plans/residential-buildings.md "HM7b3")
 *
 * A row of lock-up garages backs onto a line of the block's strips (a strip's end or its rear line, LK_GAP off it), its
 * doors facing away, its court running out in front of it to the lot's street edge (a lane's band will do). Each line is
 * walked in columns LK_COL wide: a column is good where its stretch of the garages stands in the lot clear of the strips,
 * the lane and the rows laid before, and its court (the column carried on out until it leaves the lot or meets the lane)
 * is clear too, no longer than LK_COURT, ending on a street. The longest run of good columns that holds LK_MIN bays takes
 * a row, centred in it. Rows go down greedily, the most bays first, LK_ROWS a block at most, on the region's chance.
 * ------------------------------------------------------------------------- */

#define LK_GAP     0.10   /* m: the back wall off the strip's line */
#define LK_COL     0.5
#define LK_COURT   25.0   /* the longest court */
#define LK_APRON   1.2    /* the least in front of a door before the street */
#define LK_MIN     3
#define LK_MAX     10
#define LK_ROWS    2
#define LK_MAXCOL  160

/* How far a ray from p along d runs inside the convex lot, and the edge it leaves by (-1: p outside) */
static double lot_exit(const Poly *lot, DVec2 p, DVec2 d, int *edge) {
    double best = 1e300;
    *edge = -1;
    for (int i = 0; i < lot->n; ++i) {
        const DVec2 a = lot->v[i], b = lot->v[(i + 1) % lot->n], e = dsub(b, a);
        const double den = dcross(d, e);
        if (fabs(den) < 1e-12) continue;
        const DVec2 w = dsub(a, p);
        const double t = dcross(w, e) / den, s = dcross(w, d) / den;
        if (t > 1e-6 && s >= -1e-6 && s <= 1.0 + 1e-6 && t < best) { best = t; *edge = i; }
    }
    return *edge >= 0 ? best : -1.0;
}

/* Where a ray from p along d enters rectangle r (0 if it starts inside), or a big number if it misses */
static double rect_entry(const ORect *r, DVec2 p, DVec2 d) {
    const DVec2 q = dsub(p, r->c);
    const double pa = ddot(q, r->a), pb = ddot(q, r->b), da = ddot(d, r->a), db = ddot(d, r->b);
    double t0 = 0.0, t1 = 1e300;
    const double P_[2] = { pa, pb }, D_[2] = { da, db }, H_[2] = { r->ha, r->hb };
    for (int k = 0; k < 2; ++k) {
        if (fabs(D_[k]) < 1e-12) { if (fabs(P_[k]) > H_[k]) return 1e300; continue; }
        double ta = (-H_[k] - P_[k]) / D_[k], tb = (H_[k] - P_[k]) / D_[k];
        if (ta > tb) { const double x = ta; ta = tb; tb = x; }
        t0 = fmax(t0, ta); t1 = fmin(t1, tb);
        if (t0 > t1) return 1e300;
    }
    return t0;
}

typedef struct LkLine { DVec2 p, e, m; double len; } LkLine;
typedef struct LkRow { int line, bays; double s, bw, gd, cmax; } LkRow;

/* The best row on line L (its bays, start and court), or 0 */
static int lk_line_best(const Poly *lot, const LkLine *L, const ORect *used, int nused, int lane, double bw, double gd, LkRow *out) {
    const int nc = (int)fmin(LK_MAXCOL, floor(L->len / LK_COL));
    if (nc * LK_COL < LK_MIN * bw) return 0;
    uint8_t good[LK_MAXCOL];
    double court[LK_MAXCOL];
    for (int j = 0; j < nc; ++j) {
        good[j] = 0;
        const double x0 = j * LK_COL, x1 = x0 + LK_COL;
        /* its stretch of the garages: in the lot by 0.3 m, clear of everything (but its own line, LK_GAP behind it) */
        ORect G = strip_rect(L->p, L->e, L->m, x0, x1, LK_GAP + 0.05, LK_GAP + gd);
        int ok = 1;
        for (int c = 0; c < 4 && ok; ++c) {
            const DVec2 q = dadd(G.c, dadd(dscale(G.a, (c & 1 ? 1.0 : -1.0) * G.ha), dscale(G.b, (c & 2 ? 1.0 : -1.0) * G.hb)));
            ok = poly_contains(lot, q.x, q.z, -0.3);
        }
        G.ha += 0.15;   /* (a little room either side) */
        for (int k = 0; k < nused && ok; ++k) ok = !orect_overlap(&G, &used[k]);
        if (!ok) continue;
        /* its court: out from the doors until it leaves the lot (on a street) or meets the lane */
        const DVec2 r0 = dadd(L->p, dadd(dscale(L->e, 0.5 * (x0 + x1)), dscale(L->m, LK_GAP + gd)));
        int edge;
        double t = lot_exit(lot, r0, L->m, &edge);
        if (t < 0.0) continue;
        int street = edge >= 0 && lot->e[edge].cls != ROAD_NONE && !lot->e[edge].bank, onLane = 0;
        if (lane >= 0) {
            const double tl = rect_entry(&used[lane], r0, L->m);
            if (tl < t) { t = tl; street = 1; onLane = 1; }
        }
        if (!street || t > LK_COURT || t < LK_APRON) continue;
        ORect C = strip_rect(L->p, L->e, L->m, x0 + 0.05, x1 - 0.05, LK_GAP + gd + 0.05, LK_GAP + gd + t - 0.05);
        for (int k = 0; k < nused && ok; ++k) ok = k == lane || !orect_overlap(&C, &used[k]);
        if (!ok) continue;
        good[j] = (uint8_t)(1 + onLane);   /* (2: its court ends on the lane) */
        court[j] = t;
    }
    /* the longest run of good columns: its row centred in it. A run's courts all end the same way: on a street, or on the
     * lane all at one reach (a court as long as the longest under it must not carry on over the lane into the plots past it) */
    int best = 0;
    for (int a = 0; a < nc;) {
        if (!good[a]) { a++; continue; }
        int b = a;
        while (b < nc && good[b] == good[a] && (good[a] == 1 || fabs(court[b] - court[a]) < 0.4)) b++;
        const double run = (b - a) * LK_COL;
        const int bays = (int)fmin(LK_MAX, floor((run - 0.3) / bw));
        if (bays >= LK_MIN && bays > best) {
            const double s0 = a * LK_COL + 0.5 * (run - bays * bw);
            /* its court's longest reach under the row */
            double cm = 0.0;
            for (int c = a; c < b; ++c) {
                const double x0 = c * LK_COL, x1 = x0 + LK_COL;
                if (x1 > s0 && x0 < s0 + bays * bw) cm = fmax(cm, court[c]);
            }
            /* the whole court, as long as its longest column, clear of everything but the lane */
            const ORect C = strip_rect(L->p, L->e, L->m, s0 + 0.05, s0 + bays * bw - 0.05, LK_GAP + gd + 0.05, LK_GAP + gd + cm - 0.05);
            int clear = 1;
            for (int k = 0; k < nused && clear; ++k) clear = k == lane || !orect_overlap(&C, &used[k]);
            if (clear) {
                best = bays;
                out->bays = bays; out->bw = bw; out->gd = gd; out->s = s0; out->cmax = cm;
            }
        }
        a = b;
    }
    return best;
}

static void lay_lockups(PlotCtx *P, const ORect *strips, int nstrips, int lane) {
    if (P->rows >= 0xFFF0 || P->n + LK_MIN > P->max) return;
    const Block *bk = P->bk;
    const Poly *lot = &bk->lot;
    ORect used[MAX_STRIPS + 1 + 2 * LK_ROWS];
    int nused = 0;
    for (int k = 0; k < nstrips && nused < MAX_STRIPS + 1; ++k) used[nused++] = strips[k];
    /* the lines: each strip's ends and its rear (a = along its street, b = in from it: its front is the street's side) */
    LkLine line[3 * (MAX_STRIPS + 1)];
    int nl = 0;
    for (int k = 0; k < nstrips; ++k) {
        if (k == lane) continue;
        const ORect *r = &strips[k];
        const DVec2 rear0 = dadd(r->c, dadd(dscale(r->a, -r->ha), dscale(r->b, r->hb)));
        const DVec2 end0 = dadd(r->c, dadd(dscale(r->a, -r->ha), dscale(r->b, -r->hb)));
        const DVec2 end1 = dadd(r->c, dadd(dscale(r->a, r->ha), dscale(r->b, -r->hb)));
        line[nl].p = rear0; line[nl].e = r->a; line[nl].m = r->b; line[nl].len = 2.0 * r->ha; nl++;
        line[nl].p = end0; line[nl].e = r->b; line[nl].m = dscale(r->a, -1.0); line[nl].len = 2.0 * r->hb; nl++;
        line[nl].p = end1; line[nl].e = r->b; line[nl].m = r->a; line[nl].len = 2.0 * r->hb; nl++;
    }
    for (int row = 0; row < LK_ROWS; ++row) {
        LkRow best = { -1, 0, 0, 0, 0, 0 };
        for (int i = 0; i < nl; ++i) {
            /* the region's chance a leftover takes lock-ups, the line's own */
            const uint32_t h = hash_combine(bk->seed ^ 0x10C4u, (uint32_t)i);
            if (hash_float(h) >= home_lockup_chance(P->region)) continue;
            float bw, gd;
            home_lockup_bay(P->region, h, &bw, &gd);
            LkRow r;
            if (lk_line_best(lot, &line[i], used, nused, lane, bw, gd, &r) && r.bays > best.bays) { best = r; best.line = i; }
        }
        if (best.line < 0 || P->n + best.bays > P->max) return;
        const LkLine *L = &line[best.line];
        /* the row's plots: frame t along the line, n back from the court's far end to the wall */
        const double depth = best.cmax + best.gd + LK_GAP;
        const DVec2 o = dadd(L->p, dscale(L->m, depth));
        const uint32_t rowSeed = hash_combine(bk->seed ^ 0x10C70u, (uint32_t)P->rows * 2654435761u);
        uint32_t built;
        P->prewar = 0;
        const int style = row_style(P, 0u, HOME_TERRACE, rowSeed, &built);
        for (int b = 0; b < best.bays; ++b) {
            HomePlot *p = &P->out[P->n++];
            memset(p, 0, sizeof(*p));
            p->ox = o.x; p->oz = o.z;
            p->tx = (float)L->e.x; p->tz = (float)L->e.z;
            p->nx = (float)-L->m.x; p->nz = (float)-L->m.z;
            p->u0 = (float)(best.s + b * best.bw); p->u1 = (float)(best.s + (b + 1) * best.bw);
            p->depth = (float)(depth - LK_GAP);
            p->front = (float)best.cmax;
            p->seed = hash_combine(rowSeed, (uint32_t)b + 1u);
            p->road = 0u;
            p->row = (uint16_t)P->rows;
            p->arch = HOME_LOCKUP;
            p->unit = (uint8_t)b; p->units = (uint8_t)best.bays;
            p->storeys = 1;
            p->region = (uint8_t)P->region;
            p->style = (uint8_t)style;
            p->back = HPB_OPEN;
        }
        P->rows++;
        /* what it takes: the garages and the court's rectangle (to the lot's edge), for the rows after it */
        used[nused++] = strip_rect(L->p, L->e, L->m, best.s - 0.3, best.s + best.bays * best.bw + 0.3, 0.0, LK_GAP + best.gd + best.cmax);
    }
}

/* ---------------------------------------------------------------------------
 * Estates laid with blocks (HM8a) and their ground (HM8c, ~/.claude/plans/residential-buildings.md "HM8c: the design")
 *
 * Rows of blocks along the estate's longest street, the first facing it, each after it facing the court before it. A court
 * between two rows is green (a spine path along it, lot side to lot side) or, on the scheme's chance, a parking court: a
 * footway, bays, the aisle, bays (or a row of lock-ups, or nothing), a footway, the aisle running out to the lot's sides
 * where they are streets. In the first row a wide gap between two blocks may be a court from the street. The gaps between
 * blocks take an apron along each end wall and a path through to the court behind; neighbours' front aprons are joined
 * across them. Everything here is in the estate's frame (the strip's o, t, n: u along the first street, v in from it).
 * ------------------------------------------------------------------------- */

#define EST_FOOT     1.5
#define EST_BAY_D    4.8
#define EST_AISLE    6.0
#define EST_SPINE    1.8
#define EST_APRON    1.2
#define EST_GAPPATH  1.8
#define EST_FRONTAP  1.5    /* a block's front apron (its own graph's: home_block.c) */
#define EST_GAPCOURT 12.6   /* the least gap that takes a court: an apron, the aisle, a bay's depth and 0.6 m */
#define EST_PARK     0.6f   /* a court between rows parked */
#define EST_LOCKS    0.25f  /* a parked court with lock-ups on its near side */
#define EST_GAPPARK  0.35f  /* a wide gap in the first row a court */
#define EST_MAXBLK   32
#define EST_SERVICE  0.10f  /* HM9b1: an estate's first row Trellick's service slab (the user's: about one estate in ten) */
#define EST_HORSE    0.20f  /* HM9a2a: an estate's first brutalist row a horseshoe (A27): fewer than half fit, so about one estate in twenty */
#define EST_MOUTHW   3.6    /* the path from its mouth */

typedef struct EBlk { double u0, u1; int storeys, sections; } EBlk;
typedef struct EWay { double u0, u1; int piece, court; } EWay;   /* a way through a gap to the court behind: a path or an aisle */
typedef struct ELine { double v, depth, front; int nb, nw, arch, storeys; EBlk b[EST_MAXBLK]; EWay w[EST_MAXBLK]; } ELine;

static int est_add(EstateGround *E, int kind, double u0, double v0, double u1, double v1, int fin, int marks, int axis, int side, int clip) {
    if (!E || E->np >= EST_MAX_PIECES || u1 - u0 < 0.05 || v1 - v0 < 0.05) return -1;
    EstPiece *p = &E->p[E->np];
    memset(p, 0, sizeof(*p));
    p->u0 = (float)u0; p->v0 = (float)v0; p->u1 = (float)u1; p->v1 = (float)v1;
    p->kind = (uint8_t)kind; p->fin = (uint8_t)fin; p->marks = (uint8_t)marks;
    p->axis = (uint8_t)axis; p->side = (uint8_t)side; p->clip = (uint8_t)clip;
    p->reg = (int8_t)E->cur;
    return E->np++;
}
/* opens a region (the pieces laid after it are its own) */
static void est_region(EstateGround *E, double u0, double v0, double u1, double v1, int clip) {
    if (!E) return;
    if (E->nreg >= EST_MAX_REGS) { E->cur = -1; return; }
    EstRegion *R = &E->reg[E->nreg];
    R->u0 = (float)u0; R->v0 = (float)v0; R->u1 = (float)u1; R->v1 = (float)v1; R->clip = (uint8_t)clip;
    E->cur = E->nreg++;
}
static void est_boll(EstateGround *E, double u, double v) {
    if (E && E->nboll < EST_MAX_BOLL) { E->boll[E->nboll][0] = (float)u; E->boll[E->nboll][1] = (float)v; E->nboll++; }
}
static void est_lamp(EstateGround *E, double u, double v, float dir) {
    if (E && E->nlamp < EST_MAX_LAMPS) { E->lamp[E->nlamp][0] = (float)u; E->lamp[E->nlamp][1] = (float)v; E->lamp[E->nlamp][2] = dir; E->nlamp++; }
}

/* the bays a flat by kit (a megacity's: few own a car; North America's most) */
static float est_bays_a_flat(int kit) {
    static const float R[BKIT_COUNT] = { 0.5f, 0.4f, 0.5f, 0.5f, 0.3f, 0.3f, 0.2f, 0.3f, 0.4f, 1.0f };
    return kit >= 0 && kit < BKIT_COUNT ? R[kit] : 0.5f;
}

/* whether the lot's edge at p (on it) is a street */
static int est_street(const Poly *lot, DVec2 p) {
    const int e = lot_edge_at(lot, p);
    return e >= 0 && lot->e[e].cls != ROAD_NONE && !lot->e[e].bank;
}

/* the lot's extent along u over v0..v1: the outer (either line's widest) and the inner (both lines' narrowest) */
static int est_span(const Poly *lot, const Strip *s, double v0, double v1, double *olo, double *ohi, double *ilo, double *ihi) {
    double l0, h0, l1, h1;
    if (!slice(lot, s->o, s->t, s->n, v0 + 0.02, &l0, &h0) || !slice(lot, s->o, s->t, s->n, v1 - 0.02, &l1, &h1)) return 0;
    *olo = fmin(l0, l1); *ohi = fmax(h0, h1); *ilo = fmax(l0, l1); *ihi = fmin(h0, h1);
    return *ihi - *ilo > 1.0;
}

/* [a, b] less the ways' u-ranges (padded): its pieces, at most max */
static int est_less(double a, double b, const double (*cut)[2], int nc, double pad, double (*out)[2], int max) {
    double c[EST_MAXBLK + 2][2];
    int m = 0;
    for (int i = 0; i < nc; ++i)
        if (cut[i][1] + pad > a && cut[i][0] - pad < b && m < EST_MAXBLK + 2) {
            int at = m++;
            while (at > 0 && c[at - 1][0] > cut[i][0] - pad) { c[at][0] = c[at - 1][0]; c[at][1] = c[at - 1][1]; --at; }
            c[at][0] = cut[i][0] - pad; c[at][1] = cut[i][1] + pad;
        }
    int n = 0;
    double x = a;
    for (int i = 0; i < m; ++i) {
        if (c[i][0] > x + 0.05 && n < max) { out[n][0] = x; out[n][1] = fmin(c[i][0], b); n++; }
        x = fmax(x, c[i][1]);
    }
    if (b > x + 0.05 && n < max) { out[n][0] = x; out[n][1] = b; n++; }
    return n;
}

/* The lines of the parking court between `prev` and the row after it, from v: its pieces, lamps, bollards and lock-ups.
 * lock: its near side (row prev's) a row of lock-ups; two: bays on both sides (else the far side's only). */
static void est_court(PlotCtx *P, const Strip *s, ELine *prev, double v, int lock, int two, int open[2], double lkD, float lkW,
                      uint32_t h, int aisleFin, int bayFin, int pathFin) {
    EstateGround *E = P->E;
    const Poly *lot = &P->bk->lot;
    const double W = (lock ? lkD + LK_APRON : two ? EST_FOOT + EST_BAY_D : 0.0) + EST_AISLE + EST_BAY_D + EST_FOOT;
    double olo, ohi, ilo, ihi;
    if (!est_span(lot, s, v, v + W, &olo, &ohi, &ilo, &ihi)) return;
    const double va0 = v + (lock ? lkD + LK_APRON : two ? EST_FOOT + EST_BAY_D : 0.0), va1 = va0 + EST_AISLE;
    est_region(E, olo - 1.0, v, ohi + 1.0, v + W, 1);
    const double bu0 = ilo + 2.5, bu1 = ihi - 2.5;
    /* the ways from the row before through its gaps: each runs on to the aisle where the near side has bays or lock-ups */
    double cut[EST_MAXBLK][2], ways[EST_MAXBLK][2];
    int nc = 0, nw = 0;
    for (int i = 0; i < prev->nw; ++i) {
        const EWay *w = &prev->w[i];
        ways[nw][0] = w->u0; ways[nw][1] = w->u1; nw++;
        if ((lock || (two && w->court)) && w->piece >= 0 && E) E->p[w->piece].v1 = (float)va0;   /* (a path ends on the near footway) */
        if ((lock || two) && (w->court || lock)) { cut[nc][0] = w->u0; cut[nc][1] = w->u1; nc++; }   /* (a path crosses bays as people do) */
    }
    /* the aisle: out to the lot's edge where a side is a street, else a turning head 1.5 m past the bays */
    const double au0 = open[0] ? olo - 1.0 : bu0 - 1.5, au1 = open[1] ? ohi + 1.0 : bu1 + 1.5;
    est_add(E, EP_AISLE, au0, va0, au1, va1, aisleFin, YK_CHANNEL, 0, 0, 1);
    /* the far footway (the next row's lobby paths reach it), and the near one */
    const double vf0 = va1 + EST_BAY_D;
    est_add(E, EP_FOOT, olo - 1.0, vf0, ohi + 1.0, vf0 + EST_FOOT, pathFin, YK_WORN, 0, 0, 1);
    if (!lock && two) {
        double seg[EST_MAXBLK + 1][2];
        const int ns = est_less(olo - 1.0, ohi + 1.0, (const double (*)[2])cut, nc, 0.0, seg, EST_MAXBLK + 1);
        for (int i = 0; i < ns; ++i) est_add(E, EP_FOOT, seg[i][0], v, seg[i][1], v + EST_FOOT, pathFin, YK_WORN, 0, 0, 1);
    }
    /* bollards where the footways meet the pavement */
    for (int e = 0; e < 2; ++e) {
        if (!open[e]) continue;
        double lo, hi;
        if (slice(lot, s->o, s->t, s->n, vf0 + 0.5 * EST_FOOT, &lo, &hi)) est_boll(E, e ? hi - 0.6 : lo + 0.6, vf0 + 0.5 * EST_FOOT);
        if (!lock && two && slice(lot, s->o, s->t, s->n, v + 0.5 * EST_FOOT, &lo, &hi)) est_boll(E, e ? hi - 0.6 : lo + 0.6, v + 0.5 * EST_FOOT);
    }
    /* the runs of bays: on the far side always, the near side too where two; an island a bay wide every K, a lamp in every
     * other island (the sides by turns) */
    const int K = 6 + (int)(hash_combine(h, 0x15Au) % 3u);
    const int ns = bu1 - bu0 >= EST_BAY_W ? (int)floor((bu1 - bu0) / EST_BAY_W) : 0;
    const double b0 = bu0 + 0.5 * ((bu1 - bu0) - ns * EST_BAY_W);
    for (int sd = 1; sd >= 0; --sd) {
        if (sd == 0 && (lock || !two)) break;
        const double y0 = sd ? va1 : va0 - EST_BAY_D, y1 = y0 + EST_BAY_D;
        const double kb = sd ? y1 : y0 - EST_KERB_W;   /* the kerb at the bays' back, on the footway's edge */
        int run = -1, isl = 0;
        double span0 = -1.0;
        for (int i = 0; i <= ns; ++i) {
            const double x0 = b0 + i * EST_BAY_W, x1 = x0 + EST_BAY_W;
            int blocked = i == ns;
            for (int c = 0; c < nc && !blocked && sd == 0; ++c) blocked = x1 > cut[c][0] - 0.3 && x0 < cut[c][1] + 0.3;
            const int isIsl = !blocked && i > 0 && i < ns - 1 && (i % (K + 1)) == K;
            if ((blocked || isIsl) && run >= 0) {
                est_add(E, EP_BAYS, b0 + run * EST_BAY_W, y0, x0, y1, bayFin, YK_BAYS, 0, (uint8_t)sd, 0);   /* (side: the aisle's) */
                run = -1;
            }
            if (blocked) {
                if (span0 >= 0.0) {
                    /* the span's back kerb and its two end kerbs (bays meeting the verge) */
                    est_add(E, EP_KERB, span0, kb, x0, kb + EST_KERB_W, 0, 0, 0, 0, 0);
                    est_add(E, EP_KERB, span0 - EST_KERB_W, y0, span0, y1, 0, 0, 1, 0, 0);
                    est_add(E, EP_KERB, x0, y0, x0 + EST_KERB_W, y1, 0, 0, 1, 0, 0);
                    span0 = -1.0;
                }
                continue;
            }
            if (span0 < 0.0) span0 = x0;
            if (isIsl) {
                est_add(E, EP_ISLAND, x0, y0, x1, y1, 0, 0, 0, (uint8_t)sd, 0);
                if (!two || lock || ((i / (K + 1)) & 1) == (sd ? 0 : 1)) est_lamp(E, 0.5 * (x0 + x1), sd ? y1 - 0.6 : y0 + 0.6, sd ? -1.0f : 1.0f);
                isl++;
            } else if (run < 0) run = i;
        }
        if (sd == 1 && isl == 0 && ns > 0) est_lamp(E, 0.5 * (bu0 + bu1), y1 + 0.3, -1.0f);   /* (a short court's one lamp) */
    }
    /* the lock-ups on the near side: two rows at most (LK_MIN..LK_MAX garages each), in the longest stretches between the ways
     * through, doors on the aisle (HM7b3's garages: the plot's frame from the aisle's near edge back into the court, its apron
     * the row's own court) */
    double lk[2][2];
    int nlk = 0;
    if (lock) {
        double seg[EST_MAXBLK + 1][2];
        const int nsg = est_less(bu0, bu1, (const double (*)[2])cut, nc, 0.3, seg, EST_MAXBLK + 1);
        const DVec2 o = dadd(s->o, dscale(s->n, va0));
        uint32_t built;
        P->prewar = 0;
        uint8_t used[EST_MAXBLK + 1] = { 0 };
        for (int row = 0; row < 2; ++row) {
            int bi = -1;
            for (int i = 0; i < nsg; ++i)
                if (!used[i] && (bi < 0 || seg[i][1] - seg[i][0] > seg[bi][1] - seg[bi][0])) bi = i;
            if (bi < 0) break;
            used[bi] = 1;
            int nb = (int)floor((seg[bi][1] - seg[bi][0]) / lkW);
            if (nb > LK_MAX) nb = LK_MAX;
            if (nb < LK_MIN || P->n + nb > P->max || P->rows >= 0xFFF0) break;
            const double x = 0.5 * (seg[bi][0] + seg[bi][1]) - 0.5 * nb * lkW;
            const uint32_t rowSeed = hash_combine(P->bk->seed ^ 0x10C70u, (uint32_t)P->rows * 2654435761u);
            const int style = row_style(P, 0u, HOME_TERRACE, rowSeed, &built);
            for (int b = 0; b < nb; ++b) {
                HomePlot *p = &P->out[P->n++];
                memset(p, 0, sizeof(*p));
                p->ox = o.x; p->oz = o.z;
                p->tx = (float)s->t.x; p->tz = (float)s->t.z;
                p->nx = (float)-s->n.x; p->nz = (float)-s->n.z;
                p->u0 = (float)(x + b * lkW); p->u1 = (float)(x + (b + 1) * lkW);
                p->depth = (float)(lkD + LK_APRON - LK_GAP);
                p->front = (float)LK_APRON;
                p->seed = hash_combine(rowSeed, (uint32_t)b + 1u);
                p->row = (uint16_t)P->rows;
                p->arch = HOME_LOCKUP;
                p->unit = (uint8_t)b; p->units = (uint8_t)nb;
                p->storeys = 1;
                p->region = (uint8_t)P->region;
                p->style = (uint8_t)style;
                p->back = HPB_OPEN;
            }
            P->rows++;
            lk[nlk][0] = x; lk[nlk][1] = x + nb * lkW; nlk++;
            if (E) E->lockups += nb;
        }
    }
    /* the aisle's edges where no bays or lock-ups stand beside it: a kerb on the verge, dropped across the ways through */
    for (int sd = 0; sd < 2; ++sd) {
        /* (on the verge's side of the aisle's edge; on the aisle's own where the row before's plot meets it) */
        const double ke = sd ? va1 : two || lock ? va0 - EST_KERB_W : va0;
        double kl = olo, kh = ohi;
        if (!slice(lot, s->o, s->t, s->n, ke + 0.5 * EST_KERB_W, &kl, &kh)) continue;
        const double x0 = (open[0] ? kl - 0.2 : au0) + 0.5, x1 = (open[1] ? kh + 0.2 : au1) - 0.5;   /* (0.5 m in from the lot's edge) */
        double skip[EST_MAXBLK + 3][2], seg[EST_MAXBLK + 4][2];
        int nsk = 0;
        if (sd == 1 || two) { if (ns) { skip[nsk][0] = b0; skip[nsk][1] = b0 + ns * EST_BAY_W; nsk++; } }
        else {
            for (int i = 0; i < nw; ++i) { skip[nsk][0] = ways[i][0]; skip[nsk][1] = ways[i][1]; nsk++; }
            for (int i = 0; i < nlk; ++i) { skip[nsk][0] = lk[i][0]; skip[nsk][1] = lk[i][1]; nsk++; }
        }
        if (sd == 0 && two)   /* (the near bays' span is cut by the aisles from the gaps: those run on through) */
            for (int i = 0; i < nc && nsk < EST_MAXBLK + 3; ++i) { skip[nsk][0] = cut[i][0]; skip[nsk][1] = cut[i][1]; nsk++; }
        const int nsg = est_less(x0, x1, (const double (*)[2])skip, nsk, 0.0, seg, EST_MAXBLK + 4);
        for (int k = 0; k < nsg; ++k)
            if (seg[k][1] - seg[k][0] > 0.3) est_add(E, EP_KERB, seg[k][0], ke, seg[k][1], ke + EST_KERB_W, 0, 0, 0, 0, 0);
    }
    if (E) { E->courts++; E->cur = -1; }
}

/* A line's gaps (between its blocks) and ends: aprons, paths through, links; a court in a wide gap of the first line */
static void est_gaps(PlotCtx *P, const Strip *s, ELine *Ln, int first, uint32_t scheme, int row, int aisleFin, int bayFin, int pathFin) {
    EstateGround *E = P->E;
    const double v = Ln->v, vf = v + Ln->front, vb = v + Ln->depth, vw = v + Ln->depth - BLK_BACK_MIN;
    Ln->nw = 0;
    if (E) E->cur = -1;
    if (!Ln->nb) return;
    /* the line's two ends: an apron along each end wall */
    est_add(E, EP_PATH, Ln->b[0].u0 - EST_APRON, vf - EST_FRONTAP, Ln->b[0].u0, vw, pathFin, 0, 1, 0, 0);
    est_add(E, EP_PATH, Ln->b[Ln->nb - 1].u1, vf - EST_FRONTAP, Ln->b[Ln->nb - 1].u1 + EST_APRON, vw, pathFin, 0, 1, 0, 0);
    for (int q = 0; q + 1 < Ln->nb; ++q) {
        const double g0 = Ln->b[q].u1, g1 = Ln->b[q + 1].u0, w = g1 - g0;
        const uint32_t h = hash_combine(scheme, 0x6A90u + (uint32_t)row * 64u + (uint32_t)q);
        if (E && E->ngap < EST_MAX_GAPS) {
            EstGap *G = &E->gap[E->ngap++];
            G->u0 = (float)g0; G->u1 = (float)g1; G->v0 = (float)vf; G->v1 = (float)vw;
            G->storeys[0] = (uint8_t)Ln->b[q].storeys; G->storeys[1] = (uint8_t)Ln->b[q + 1].storeys;
        }
        const int flip = hash_combine(h, 7u) & 1u;   /* which end the aisle or the path runs beside */
        est_region(E, g0, first ? v - 1.0 : v, g1, vb, first);
        if (first && w >= EST_GAPCOURT && hash_float(h) < EST_GAPPARK) {
            /* a court from the street: an apron along one end, the aisle, a run of bays along the other end's apron */
            const double a0 = flip ? g1 - EST_APRON - EST_AISLE : g0 + EST_APRON, a1 = a0 + EST_AISLE;
            const double c0 = flip ? a0 - EST_BAY_D : a1, c1 = c0 + EST_BAY_D;
            const double bv0 = v + 1.5, nb = floor((vb - 0.5 - bv0) / EST_BAY_W), bv1 = bv0 + nb * EST_BAY_W;
            est_add(E, EP_PATH, flip ? g1 - EST_APRON : g0, vf - EST_FRONTAP, flip ? g1 : g0 + EST_APRON, vw, pathFin, 0, 1, 0, 0);
            est_add(E, EP_PATH, flip ? g0 : c1, vf - EST_FRONTAP, flip ? c0 : g1, vw, pathFin, 0, 1, 0, 0);
            const int ai = est_add(E, EP_AISLE, a0, v - 1.0, a1, vb, aisleFin, YK_CHANNEL, 1, 0, 1);
            if (nb >= 2) {
                est_add(E, EP_BAYS, c0, bv0, c1, bv1, bayFin, YK_BAYS, 1, (uint8_t)(flip ? 1 : 0), 0);
                const double kx = flip ? c0 - EST_KERB_W : c1;
                est_add(E, EP_KERB, kx, bv0, kx + EST_KERB_W, bv1, 0, 0, 1, 0, 0);
                est_add(E, EP_KERB, c0, bv0 - EST_KERB_W, c1, bv0, 0, 0, 0, 0, 0);
                est_add(E, EP_KERB, c0, bv1, c1, bv1 + EST_KERB_W, 0, 0, 0, 0, 0);
                est_lamp(E, flip ? c0 - 0.4 : c1 + 0.4, 0.5 * (bv0 + bv1), flip ? 2.0f : -2.0f);   /* (2: the arm along t) */
            }
            if (Ln->nw < EST_MAXBLK) { EWay *wy = &Ln->w[Ln->nw++]; wy->u0 = a0; wy->u1 = a1; wy->piece = ai; wy->court = 1; }
            if (E) E->gapCourts++;
            continue;
        }
        /* an apron along one end, a path the row's depth along the other (from the street in the first line), and the two
         * blocks' front aprons joined across between them */
        const double p0 = flip ? g0 : g1 - EST_GAPPATH, p1 = p0 + EST_GAPPATH;
        est_add(E, EP_PATH, flip ? g1 - EST_APRON : g0, vf - EST_FRONTAP, flip ? g1 : g0 + EST_APRON, vw, pathFin, 0, 1, 0, 0);
        const int pi = est_add(E, EP_PATH, p0, first ? v - 1.0 : v, p1, vb, pathFin, YK_WORN, 1, 0, first);
        est_add(E, EP_PATH, flip ? p1 : g0 + EST_APRON, vf - EST_FRONTAP, flip ? g1 - EST_APRON : p0, vf, pathFin, 0, 0, 0, 0);
        if (first) est_boll(E, 0.5 * (p0 + p1), v + 0.45);
        if (Ln->nw < EST_MAXBLK) { EWay *wy = &Ln->w[Ln->nw++]; wy->u0 = p0; wy->u1 = p1; wy->piece = pi; wy->court = 0; }
    }
    if (E) E->cur = -1;
}

/* HM9a2a: A27's horseshoe as an estate's row from v (its front): its facets (home_block_horseshoe) round a centre on the row's
 * middle, the mouth to the row's front, every plot m behind that and 4 m within the lot's sides, its back before vlim; each
 * facet its own row of one plot. The court within paved (EP_COURT: the facets' court faces' corners and the chord across the
 * mouth), a path from the mouth to the row's front (bollards where that is the street). 0, nothing laid, where it does not fit. */
static int lay_horseshoe(PlotCtx *P, const Strip *s, ELine *Ln, double v, double m, double vlim, uint32_t h, int first, uint32_t road,
                         uint32_t scheme, int pathFin) {
    const Poly *lot = &P->bk->lot;
    HomePlot hp[8];
    const double beta = atan2(-s->n.z, -s->n.x);
    int nf = home_block_horseshoe(h, 0, 0.0, 0.0, beta, 1e9, hp, 8);
    if (!nf || P->n + nf > P->max) return 0;
    /* its extent in the estate's frame, about its centre: every plot's corners */
    double u0 = 1e30, u1 = -1e30, v0 = 1e30, v1 = -1e30;
    for (int k = 0; k < nf; ++k)
        for (int c = 0; c < 4; ++c) {
            const double x = c & 1 ? hp[k].u1 : hp[k].u0, z = c & 2 ? hp[k].depth : 0.0;
            const DVec2 w = dv(hp[k].ox + hp[k].tx * x + hp[k].nx * z, hp[k].oz + hp[k].tz * x + hp[k].nz * z);
            u0 = fmin(u0, ddot(w, s->t)); u1 = fmax(u1, ddot(w, s->t));
            v0 = fmin(v0, ddot(w, s->n)); v1 = fmax(v1, ddot(w, s->n));
        }
    const double depth = m + (v1 - v0);
    if (v + depth > vlim) return 0;
    /* the lot's width over its band (each side 4 m clear) */
    double lo = -1e30, hi = 1e30;
    for (int q = 0; q <= 6; ++q) {
        double a, b;
        if (!slice(lot, s->o, s->t, s->n, v + 0.02 + (depth - 0.04) * q / 6.0, &a, &b)) return 0;
        lo = fmax(lo, a); hi = fmin(hi, b);
    }
    if ((hi - 4.0) - (lo + 4.0) < u1 - u0) return 0;
    const double uc = 0.5 * (lo + hi) - 0.5 * (u0 + u1), vc = v + m - v0;
    const DVec2 C = dadd(s->o, dadd(dscale(s->t, uc), dscale(s->n, vc)));
    nf = home_block_horseshoe(h, 0, C.x, C.z, beta, 1e9, hp, 8);   /* (the same, there) */
    const int style = home_style_pick_in(P->region, HOME_DETACHED, P->lat, P->lon, h, ~0ull);
    for (int k = 0; k < nf; ++k) {
        HomePlot *p = &P->out[P->n++];
        *p = hp[k];
        p->road = road; p->row = (uint16_t)P->rows++;
        p->region = (uint8_t)P->region; p->style = (uint8_t)style;
        p->court = (uint8_t)!first; p->scheme = scheme;
    }
    memset(Ln->b, 0, sizeof(Ln->b[0]));
    Ln->nb = 1; Ln->nw = 0;
    Ln->b[0].u0 = uc + u0; Ln->b[0].u1 = uc + u1; Ln->b[0].storeys = hp[0].storeys; Ln->b[0].sections = nf;
    Ln->depth = depth; Ln->front = m;
    EstateGround *E = P->E;
    if (!E) return 1;
    E->cur = -1;
    /* the court: each facet's court face's run (its main's front: the mitres cut it), the chord across the mouth closing it */
    double cv[12][2];
    int nc = 0;
    for (int k = 0; k < nf && nc < 11; ++k) {
        const HomePlot *p = &P->out[P->n - nf + k];
        const double z = p->front, xl = p->mit[0] * p->body, xh = p->u1 - p->mit[1] * p->body;
        for (int e = k ? 1 : 0; e < 2; ++e) {
            const double x = e ? xh : xl;
            const DVec2 w = dsub(dv(p->ox + p->tx * x + p->nx * z, p->oz + p->tz * x + p->nz * z), s->o);
            cv[nc][0] = ddot(w, s->t); cv[nc][1] = ddot(w, s->n); nc++;
        }
    }
    double area = 0.0;
    for (int i = 0; i < nc; ++i) area += cv[i][0] * cv[(i + 1) % nc][1] - cv[(i + 1) % nc][0] * cv[i][1];
    if (area < 0.0)
        for (int i = 0; i < nc / 2; ++i) { double t0 = cv[i][0], t1 = cv[i][1]; cv[i][0] = cv[nc - 1 - i][0]; cv[i][1] = cv[nc - 1 - i][1]; cv[nc - 1 - i][0] = t0; cv[nc - 1 - i][1] = t1; }
    double cu0 = 1e30, cu1 = -1e30, cv0 = 1e30, cv1 = -1e30, vm = -1e30;
    for (int i = 0; i < nc; ++i) {
        cu0 = fmin(cu0, cv[i][0]); cu1 = fmax(cu1, cv[i][0]); cv0 = fmin(cv0, cv[i][1]); cv1 = fmax(cv1, cv[i][1]);
    }
    /* (the mouth: its chord's ends are the outline's nearest the front, the free ends' court corners) */
    vm = cv0;
    const int ci = est_add(E, EP_COURT, cu0, cv0, cu1, cv1, pathFin, 0, 0, 0, 0);
    if (ci >= 0) {
        E->ncv = nc;
        for (int i = 0; i < nc; ++i) { E->cv[i][0] = (float)cv[i][0]; E->cv[i][1] = (float)cv[i][1]; }
    }
    /* the path from the mouth to the row's front (from the street in the first row: bollards across its end) */
    est_add(E, EP_PATH, uc - 0.5 * EST_MOUTHW, first ? v - 1.0 : v, uc + 0.5 * EST_MOUTHW, vm, pathFin, 0, 1, 0, first);
    if (first) { est_boll(E, uc - 0.9, v + 0.45); est_boll(E, uc + 0.9, v + 0.45); }
    return 1;
}

/* HM9a2b: A13's ring as an estate's row from v (its front: the street facet's yard behind it reaches v): its four sides
 * (home_block_ring) round a court on the row's middle, 4 m within the lot's sides, its back before vlim; each side its own row.
 * The court's ground: an apron along each court face (the decks' band and 1.5 m past), the passages paved. In the first row
 * (the HM9a2b board, the user) the street gate a road's: an aisle from the street through the street side's yard and the gate
 * into the court, bays either side of it in the court's middle (islands with lamps, kerbed round), grass round them, a path on
 * from the aisle's end to the far gate; elsewhere a spine path gate to gate with two lamps. 0, nothing laid, where it does not
 * fit. */
static int lay_ring(PlotCtx *P, const Strip *s, ELine *Ln, double v, double vlim, uint32_t h, int first, uint32_t road,
                    uint32_t scheme, int pathFin, int aisleFin, int bayFin) {
    const Poly *lot = &P->bk->lot;
    HomePlot hp[16];
    int ns[4];
    const double beta = atan2(-s->n.z, -s->n.x);
    int np = home_block_ring(h, 0, 0.0, 0.0, beta, hp, 16, ns);
    if (!np || P->n + np > P->max) return 0;
    double u0 = 1e30, u1 = -1e30, v0 = 1e30, v1 = -1e30;
    for (int k = 0; k < np; ++k)
        for (int c = 0; c < 4; ++c) {
            const double x = c & 1 ? hp[k].u1 : hp[k].u0, z = c & 2 ? hp[k].depth : 0.0;
            const DVec2 w = dv(hp[k].ox + hp[k].tx * x + hp[k].nx * z, hp[k].oz + hp[k].tz * x + hp[k].nz * z);
            u0 = fmin(u0, ddot(w, s->t)); u1 = fmax(u1, ddot(w, s->t));
            v0 = fmin(v0, ddot(w, s->n)); v1 = fmax(v1, ddot(w, s->n));
        }
    /* (its street side's yard set RING_IN in from v: the path out to it the estate's, bollards across it) */
    const double RING_IN = 1.4, depth = v1 - v0 + RING_IN;
    if (v + depth > vlim) return 0;
    double lo = -1e30, hi = 1e30;
    for (int q = 0; q <= 8; ++q) {
        double a, b;
        if (!slice(lot, s->o, s->t, s->n, v + 0.02 + (depth - 0.04) * q / 8.0, &a, &b)) return 0;
        lo = fmax(lo, a); hi = fmin(hi, b);
    }
    if ((hi - 4.0) - (lo + 4.0) < u1 - u0) return 0;
    const double uc = 0.5 * (lo + hi) - 0.5 * (u0 + u1), vc = v + RING_IN - v0;
    const DVec2 C = dadd(s->o, dadd(dscale(s->t, uc), dscale(s->n, vc)));
    np = home_block_ring(h, 0, C.x, C.z, beta, hp, 16, ns);
    const int style = home_style_pick_in(P->region, HOME_DETACHED, P->lat, P->lon, h, ~0ull);
    for (int k = 0, i = 0; k < 4; ++k) {
        for (int q = 0; q < ns[k]; ++q, ++i) {
            HomePlot *p = &P->out[P->n++];
            *p = hp[i];
            p->road = road; p->row = (uint16_t)P->rows;
            p->region = (uint8_t)P->region; p->style = (uint8_t)style;
            p->court = (uint8_t)!first; p->scheme = scheme;
            if (k == 0 && first && p->gate) p->gate = 2;   /* (the street gate a road's) */
        }
        P->rows++;
    }
    memset(Ln->b, 0, sizeof(Ln->b[0]));
    Ln->nb = 1; Ln->nw = 0;
    Ln->b[0].u0 = uc + u0; Ln->b[0].u1 = uc + u1; Ln->b[0].storeys = hp[0].storeys; Ln->b[0].sections = np;
    Ln->depth = depth; Ln->front = 0.0;
    EstateGround *E = P->E;
    if (!E) return 1;
    E->cur = -1;
    /* the court (between the decks' edges) a .. b about its centre (cu, cv): side 0's run along u, side 1's along v */
    const HomePlot *p0 = &hp[0], *pl0 = &hp[ns[0] - 1], *p1 = &hp[ns[0]], *pl1 = &hp[ns[0] + ns[1] - 1];
    const double a = 0.5 * (pl0->u1 - pl0->knuckle - p0->u0), b = 0.5 * (pl1->u1 - pl1->knuckle - p1->u0);
    const double galW = home_block_ring_galw(h), D = p0->body, ap = 1.5;
    const double cu = ddot(dsub(C, s->o), s->t), cv = ddot(dsub(C, s->o), s->n);
    /* the aprons: along the long sides the court's width, the short sides' between them */
    const int ap0 = est_add(E, EP_PATH, cu - a, cv - b - galW, cu + a, cv - b + ap, pathFin, 0, 0, 0, 0);
    est_add(E, EP_PATH, cu - a, cv + b - ap, cu + a, cv + b + galW, pathFin, 0, 0, 0, 0);
    est_add(E, EP_PATH, cu - a - galW, cv - b + ap, cu - a + ap, cv + b - ap, pathFin, 0, 1, 0, 0);
    est_add(E, EP_PATH, cu + a - ap, cv - b + ap, cu + a + galW, cv + b - ap, pathFin, 0, 1, 0, 0);
    /* the spine gate to gate, the passages (a bay either side of the long sides' middles) */
    const float bay = home_block_bay(hash_combine(h, 6u));
    if (ns[0] >= 2 && first) {
        /* the road: an aisle the gate's width from the street to the car park, the street side's apron either side of it */
        const double ci0 = cv - b + ap, ci1 = cv + b - ap, hw = a - ap;   /* (the court's grass between its aprons) */
        const double ba = bay, bd = EST_BAY_D, kw = EST_KERB_W;
        const double vb0 = ci0 + 4.0, turn = 1.5;
        const int nbay = (int)floor((ci1 - 4.0 - turn - vb0) / EST_BAY_W);
        const double vb1 = vb0 + nbay * EST_BAY_W, vE = nbay > 0 ? vb1 + turn : ci0 + 4.0;
        if (ap0 >= 0) E->p[ap0].u1 = (float)(cu - ba);   /* (the street side's apron: its -u part) */
        est_add(E, EP_PATH, cu + ba, cv - b - galW, cu + a, cv - b + ap, pathFin, 0, 0, 0, 0);
        est_add(E, EP_AISLE, cu - ba, v - 1.0, cu + ba, vE, aisleFin, YK_CHANNEL, 1, 0, 1);
        /* the far gate's passage, and the path on to it from the aisle's end across the grass */
        est_add(E, EP_PATH, cu - bay + 0.05, cv + b + galW, cu + bay - 0.05, cv + b + galW + D, pathFin, 0, 1, 0, 0);
        est_add(E, EP_PATH, cu - 2.0, vE, cu + 2.0, ci1, pathFin, YK_WORN, 1, 0, 0);
        /* the bays either side (the grass round them hw - ba - bd - kw, 2.5 m at least: the court is 24 m across at least),
         * an island a bay long every K with a lamp in every other (the sides by turns), kerbed at their backs and ends */
        if (nbay > 0 && hw - ba - bd - kw >= 2.0) {
            const int K = 6 + (int)(hash_combine(h, 0x15Bu) % 3u);
            for (int sd = 0; sd < 2; ++sd) {
                const double sg = sd ? 1.0 : -1.0, x0 = sd ? cu + ba : cu - ba - bd, x1 = x0 + bd;
                const double kb = sd ? x1 : x0 - kw;   /* (the back kerb, on the grass's side) */
                int run = -1, isl = 0;
                for (int i = 0; i <= nbay; ++i) {
                    const double y0 = vb0 + i * EST_BAY_W, y1 = y0 + EST_BAY_W;
                    const int isIsl = i > 0 && i < nbay - 1 && (i % (K + 1)) == K;
                    if ((i == nbay || isIsl) && run >= 0) {
                        est_add(E, EP_BAYS, x0, vb0 + run * EST_BAY_W, x1, y0, bayFin, YK_BAYS, 1, (uint8_t)(sd ? 0 : 1), 0);
                        run = -1;
                    }
                    if (i == nbay) break;
                    if (isIsl) {
                        est_add(E, EP_ISLAND, x0, y0, x1, y1, 0, 0, 1, (uint8_t)(sd ? 0 : 1), 0);
                        if (((i / (K + 1)) & 1) == sd) est_lamp(E, sd ? x1 - 0.6 : x0 + 0.6, 0.5 * (y0 + y1), (float)(-2.0 * sg));
                        isl++;
                    } else if (run < 0) run = i;
                }
                est_add(E, EP_KERB, kb, vb0 - kw, kb + kw, vb1 + kw, 0, 0, 1, 0, 0);   /* (the back kerb takes the corners) */
                est_add(E, EP_KERB, x0, vb0 - kw, x1, vb0, 0, 0, 0, 0, 0);
                est_add(E, EP_KERB, x0, vb1, x1, vb1 + kw, 0, 0, 0, 0, 0);
                if (!isl) est_lamp(E, sd ? x1 + 0.6 : x0 - 0.6, 0.5 * (vb0 + vb1), (float)(-2.0 * sg));   /* (a short car park's one lamp a side) */
                /* the aisle's edges on the grass: from the street side's apron to the bays, and the turning head */
                est_add(E, EP_KERB, sd ? cu + ba : cu - ba - kw, ci0, sd ? cu + ba + kw : cu - ba, vb0 - kw, 0, 0, 1, 0, 0);
                if (vE - vb1 > kw + 0.05) est_add(E, EP_KERB, sd ? cu + ba : cu - ba - kw, vb1 + kw, sd ? cu + ba + kw : cu - ba, vE, 0, 0, 1, 0, 0);
            }
        }
    } else if (ns[0] >= 2) {
        est_add(E, EP_PATH, cu - 2.0, cv - b + ap, cu + 2.0, cv + b - ap, pathFin, YK_WORN, 1, 0, 0);
        est_add(E, EP_PATH, cu - bay + 0.05, cv - b - galW - D, cu + bay - 0.05, cv - b - galW, pathFin, 0, 1, 0, 0);
        est_add(E, EP_PATH, cu - bay + 0.05, cv + b + galW, cu + bay - 0.05, cv + b + galW + D, pathFin, 0, 1, 0, 0);
        for (int q = 0; q < 2; ++q) est_lamp(E, cu + (q ? -2.5 : 2.5), cv + (q ? 0.45 : -0.45) * b, q ? -1.0f : 1.0f);
        if (first) {
            est_add(E, EP_PATH, cu - bay + 0.55, v - 1.0, cu + bay - 0.55, v + RING_IN, pathFin, 0, 1, 0, 1);
            est_boll(E, cu - 0.9, v + 0.45); est_boll(E, cu + 0.9, v + 0.45);
        }
    }
    return 1;
}

/* An estate laid with blocks: rows along its longest street, the first facing it, the rest each facing the court before it;
 * section 13.9's estate weights over the two archetypes built so far (apartments 0.375, flats 0.625) a row */
static void lay_estate(PlotCtx *P) {
    const Block *bk = P->bk;
    const Poly *lot = &bk->lot;
    EstateGround *E = P->E;
    if (E) memset(E, 0, sizeof(*E));
    int best = -1;
    double bl = 0.0;
    for (int i = 0; i < lot->n; ++i) {
        const RoadAttr *e = &lot->e[i];
        const double len = dlen(dsub(lot->v[(i + 1) % lot->n], lot->v[i]));
        if (e->cls == ROAD_NONE || e->bank || len < 30.0) continue;
        if (len > bl) { bl = len; best = i; }
    }
    if (best < 0) return;
    Strip s;
    s.o = lot->v[best];
    s.t = dnorm(dsub(lot->v[(best + 1) % lot->n], s.o));
    s.n = dv(-s.t.z, s.t.x);
    if (ddot(dsub(poly_centroid(lot), s.o), s.n) < 0.0) s.n = dv(-s.n.x, -s.n.z);
    s.back = HPB_OPEN;
    double vmax = 0.0;
    for (int v = 0; v < lot->n; ++v) vmax = fmax(vmax, ddot(dsub(lot->v[v], s.o), s.n));
    Rng r = rng_make(bk->seed ^ 0xE57Bu);
    const uint32_t scheme = hash_combine(bk->seed, 0xE57Cu), road = lot->e[best].id;
    /* HM8c: the ground's finishes (the scheme's): paths flags or concrete, courts tarmac (concrete on some; the bays block
     * paving on some of Britain's and Europe's) */
    const int kit = home_block_kit_at(P->region, (float)P->lat, (float)P->lon);
    const float fh = hash_float(hash_combine(scheme, 0xE5A0u)), ch = hash_float(hash_combine(scheme, 0xE5A1u));
    const int pathFin = kit == BKIT_NA ? YF_CONCRETE : fh < 0.55f ? YF_FLAGS : YF_CONCRETE;
    const int aisleFin = ch < 0.75f ? YF_TARMAC : YF_CONCRETE;
    const int bayFin = aisleFin == YF_TARMAC && (kit == BKIT_NW || kit == BKIT_SEU || kit == BKIT_CEE) && hash_float(hash_combine(scheme, 0xE5A2u)) < 0.4f
                       ? YF_BLOCK : aisleFin;
    if (E) {
        E->cur = -1;
        E->o = s.o; E->t = s.t; E->n = s.n;
        E->kit = (uint8_t)kit; E->region = (uint8_t)P->region; E->seed = scheme;
        const DVec2 c = poly_centroid(lot);
        E->affluence = plan_affluence(c.x, c.z);
    }
    ELine line[2];
    int cur = 0, have = 0, horseTried = 0;
    double v = 0.0;
    for (int row = 0; P->n < P->max; ++row) {
        const uint32_t h = hash_combine(scheme, (uint32_t)row + 1u);
        /* (HM9a1, the user: section 13.9's estate weights over the three built, apartments 0.225, flats 0.375, brutalist 0.40) */
        const float ah = hash_float(h);
        /* HM9b1: about one estate in ten its first row Trellick's service slab (its tower outward), the rest of the row lower */
        const int svc = row == 0 && (g_forceService || hash_float(hash_combine(scheme, 0x5E7C0u)) < EST_SERVICE);
        const int arch = svc ? HOME_BRUTALIST : g_forceBlock >= 0 ? g_forceBlock : ah < 0.225f ? HOME_APARTMENT : ah < 0.6f ? HOME_FLATS : HOME_BRUTALIST;
        BLine L;
        block_line(&L, arch, h, 0, (uint8_t)(row > 0), scheme, bk->density);
        const uint32_t hsv = hash_combine(scheme, 0x5E7C1u);
        if (svc) {
            L.form = BRF_SERVICE; L.podium = 0; L.podE = 0.0f;
            L.storeys = BLK_SVC_MIN + (int)floorf((float)(BLK_MAX_STOREYS - BLK_SVC_MIN + 1) * hash_float(hash_combine(hsv, 1u)) * (0.75f + 0.25f * fminf(1.0f, fmaxf(0.0f, bk->density))));
            if (L.storeys > BLK_MAX_STOREYS) L.storeys = BLK_MAX_STOREYS;
            L.depth = home_block_depth_want(HOME_BRUTALIST, BRF_SERVICE, 0, L.storeys, L.bay, hash_combine(h, 3u), &L.front);
            horseTried = 1;
        }
        /* the court before a row after the first: green (a spine along it, the row's front the court's far half: the court
         * 14-24 m between the blocks with the row before's back) or parked (the court's own width, the row's front a
         * forecourt) */
        double W = 0.0, lkD = 0.0;
        float lkW = 0.0f;
        int band = 0, lock = 0, two = 0, open[2] = { 0, 0 };
        if (row > 0) {
            const float f = rng_range(&r, 9.0f, 16.0f);
            band = 1;
            const uint32_t hc = hash_combine(scheme, 0xC0A7u + (uint32_t)row);
            if (have && hash_float(hc) < EST_PARK) {
                const ELine *pv = &line[1 - cur];
                lock = hash_float(hash_combine(hc, 1u)) < EST_LOCKS;
                float gd;
                home_lockup_bay(P->region, hash_combine(hc, 2u), &lkW, &gd);
                lkD = LK_GAP + gd;
                /* both sides' bays where the two rows' flats want more than one side holds (about two flats a core a floor) */
                long flats = 0;
                for (int b = 0; b < pv->nb; ++b) flats += 2L * pv->b[b].storeys * pv->b[b].sections;
                double olo, ohi, ilo, ihi;
                const double W1 = EST_AISLE + EST_BAY_D + EST_FOOT;
                if (est_span(lot, &s, v, v + W1 + EST_FOOT + EST_BAY_D, &olo, &ohi, &ilo, &ihi)) {
                    const double side = floor((ihi - ilo - 5.0) / EST_BAY_W) * 0.86;
                    two = !lock && est_bays_a_flat(kit) * 2.0 * (double)flats > side;
                    W = (lock ? lkD + LK_APRON : two ? EST_FOOT + EST_BAY_D : 0.0) + W1;
                    double lo, hi;
                    if (slice(lot, s.o, s.t, s.n, v + 0.5 * W, &lo, &hi)) {
                        open[0] = est_street(lot, dadd(s.o, dadd(dscale(s.t, lo), dscale(s.n, v + 0.5 * W))));
                        open[1] = est_street(lot, dadd(s.o, dadd(dscale(s.t, hi), dscale(s.n, v + 0.5 * W))));
                    }
                    if ((open[0] || open[1]) && ihi - ilo >= 30.0) band = 2;
                }
            }
            if (band == 2) {
                const float front = 3.5f + 2.0f * hash_float(hash_combine(hc, 3u));
                L.depth += front - L.front; L.front = front;
            } else {
                W = EST_SPINE;
                L.depth += (f - (float)EST_SPINE) - L.front; L.front = f - (float)EST_SPINE;
                lock = two = 0;
            }
        }
        if (v + W + L.depth > vmax - 3.0) break;
        if (band == 2) est_court(P, &s, &line[1 - cur], v, lock, two, open, lkD, lkW, hash_combine(scheme, 0xC0A8u + (uint32_t)row), aisleFin, bayFin, pathFin);
        else if (band == 1) {
            /* the spine: a path along the green court, lot side to lot side, the row before's ways through ending on it */
            double olo, ohi, ilo, ihi;
            if (est_span(lot, &s, v, v + W, &olo, &ohi, &ilo, &ihi)) {
                est_add(E, EP_PATH, olo - 1.0, v, ohi + 1.0, v + W, pathFin, YK_WORN, 0, 0, 1);
                for (int e = 0; e < 2; ++e) {
                    double lo, hi;
                    if (!slice(lot, s.o, s.t, s.n, v + 0.5 * W, &lo, &hi)) continue;
                    const DVec2 p = dadd(s.o, dadd(dscale(s.t, e ? hi : lo), dscale(s.n, v + 0.5 * W)));
                    if (est_street(lot, p)) est_boll(E, e ? hi - 0.6 : lo + 0.6, v + 0.5 * W);
                }
                /* a court's aisle from the street in the row before ends on it: two bollards across its end */
                if (have)
                    for (int i = 0; i < line[1 - cur].nw; ++i)
                        if (line[1 - cur].w[i].court) { est_boll(E, line[1 - cur].w[i].u0 + 1.5, v - 0.4); est_boll(E, line[1 - cur].w[i].u1 - 1.5, v - 0.4); }
            }
        }
        v += W;
        Strip q = s;
        q.depth = L.depth;
        double l0, h0, l1, h1;
        ELine *Ln = &line[cur];
        memset(Ln, 0, sizeof(*Ln));
        Ln->v = v; Ln->depth = L.depth; Ln->front = L.front; Ln->arch = arch; Ln->storeys = L.storeys;
        /* HM9a2a: the first brutalist row of about one estate in twenty a horseshoe, where it fits (else the line) */
        if (arch == HOME_BRUTALIST && !horseTried) {
            horseTried = 1;
            /* HM9a2b: a ring (A13) or a horseshoe, half and half, the other where the first does not fit */
            if (g_forceHorse || g_forceRing || hash_float(hash_combine(scheme, 0x40550u)) < EST_HORSE) {
                const uint32_t hh = hash_combine(scheme, 0x40551u + (uint32_t)row);
                const int ringFirst = g_forceRing || (!g_forceHorse && hash_float(hash_combine(scheme, 0x40552u)) < 0.5f);
                int done = 0;
                for (int t = 0; t < 2 && !done; ++t) {
                    const int ring = t ? !ringFirst : ringFirst;
                    if ((ring && g_forceHorse) || (!ring && g_forceRing)) continue;
                    if (ring && row != 0) continue;   /* (HM9a2b board: a ring on the street only, its road through the street gate) */
                    done = ring ? lay_ring(P, &s, Ln, v, vmax - 3.0, hh, row == 0, road, L.scheme, pathFin, aisleFin, bayFin)
                                : lay_horseshoe(P, &s, Ln, v, L.front, vmax - 3.0, hh, row == 0, road, L.scheme, pathFin);
                }
                if (done) {
                    have = 1;
                    v += Ln->depth;
                    cur = 1 - cur;
                    continue;
                }
            }
        }
        if (slice(lot, s.o, s.t, s.n, v + 0.02, &l0, &h0) && slice(lot, s.o, s.t, s.n, v + L.depth, &l1, &h1)) {
            /* (the row's plots from the row's own line: the strip's origin moved in to it) */
            q.o = dadd(s.o, dscale(s.n, v));
            const double ul = fmax(l0, l1) + 4.0, ur = fmin(h0, h1) - 4.0;
            const int n0 = P->n;
            if (svc && lay_service(P, &q, road, &L, ul, ur, hsv, &r, bk->density)) { }
            else {
                if (svc) {   /* (no room for it: the row a brutalist line, in the service row's depth and forecourt, no podium) */
                    const float fd = L.depth, ff = L.front;
                    block_line(&L, arch, h, 0, 0, scheme, bk->density);
                    L.podium = 0; L.podE = 0.0f; L.front = ff; L.depth = fd;
                }
                if (ur - ul >= 16.0) lay_blocks(P, &q, road, &L, ul, ur, &r);
            }
            /* its blocks (each a run of plots of one row) */
            for (int k = n0; k < P->n && Ln->nb < EST_MAXBLK;) {
                int j = k + 1;
                while (j < P->n && P->out[j].row == P->out[k].row) j++;
                EBlk *b = &Ln->b[Ln->nb++];
                /* (HM9a2a: a podium's ends its own: the aprons and the ways through run past them) */
                b->u0 = P->out[k].u0 - P->out[k].podE; b->u1 = P->out[j - 1].u1 + P->out[k].podE; b->storeys = P->out[k].storeys; b->sections = j - k;
                k = j;
            }
        }
        est_gaps(P, &s, Ln, row == 0, scheme, row, aisleFin, bayFin, pathFin);
        have = Ln->nb > 0;
        if (!have) { v += L.depth; cur = 1 - cur; continue; }
        v += L.depth;
        cur = 1 - cur;
    }
    /* behind the last row: where a street runs within 30 m of its back, its ways through wear on across the grass to it */
    if (have && E) {
        const ELine *Ln = &line[1 - cur];
        const double vb = Ln->v + Ln->depth;
        for (int i = 0; i < Ln->nw; ++i) {
            if (Ln->w[i].court) continue;
            const double um = 0.5 * (Ln->w[i].u0 + Ln->w[i].u1);
            const DVec2 p = dadd(s.o, dadd(dscale(s.t, um), dscale(s.n, vb + 0.05)));
            int edge;
            const double t = lot_exit(lot, p, s.n, &edge);
            if (t < 0.0 || t > 30.0 || lot->e[edge].cls == ROAD_NONE || lot->e[edge].bank) continue;
            if (t < 1.0) continue;
            est_add(E, EP_WORN, um - 0.45, vb, um + 0.45, vb + t + 1.0, YF_EARTH, YK_WORN, 1, 0, 1);
        }
    }
}

int city_estate_ground(const Block *bk, EstateGround *out) {
    if (!out) return 0;
    memset(out, 0, sizeof(*out));
    if (!city_estate_blocks(bk)) return 0;
    HomePlot *hp = (HomePlot *)malloc(sizeof(HomePlot) * HOME_MAX_PLOTS);
    if (!hp) fatal("out of memory laying an estate's ground");
    PlotCtx P;
    memset(&P, 0, sizeof(P));
    double lat, lon;
    P.bk = bk; P.out = hp; P.max = HOME_MAX_PLOTS; P.E = out;
    P.region = city_region(&lat, &lon);
    if (g_forceStyle >= 0) P.region = home_style_region(g_forceStyle);
    if (g_forceRegion >= 0) P.region = g_forceRegion;
    P.lat = lat; P.lon = lon;
    lay_estate(&P);
    free(hp);
    return out->np > 0 || out->nlamp > 0;
}

void city_estate_to_world(const EstateGround *E, double u, double v, double *x, double *z) {
    *x = E->o.x + E->t.x * u + E->n.x * v;
    *z = E->o.z + E->t.z * u + E->n.z * v;
}

/* the courts' lamp columns: the streets' kind of lamp, its arm across the aisle */
int city_estate_lamps(const Block *bk, const EstateGround *E, Lamp *out, int max) {
    int type = 0;
    for (int i = 0; i < bk->lot.n; ++i) if (bk->lot.e[i].id) { type = bk->lot.e[i].lamp; break; }
    int k = 0;
    for (int i = 0; i < E->nlamp && k < max; ++i) {
        double x, z;
        city_estate_to_world(E, E->lamp[i][0], E->lamp[i][1], &x, &z);
        Lamp *lp = &out[k++];
        memset(lp, 0, sizeof(*lp));
        lp->x = x; lp->z = z;
        const float d = E->lamp[i][2];   /* (+-1: the arm along n; +-2 along t) */
        const DVec2 ax = fabsf(d) > 1.5f ? dscale(E->t, d > 0.0f ? 1.0 : -1.0) : dscale(E->n, d > 0.0f ? 1.0 : -1.0);
        lp->dx = (float)ax.x; lp->dz = (float)ax.z;
        lp->type = type;
    }
    return k;
}

int city_block_plots(const Block *bk, HomePlot *out, int max) {
    if (!city_block_homes(bk) || bk->lot.n < 3) return 0;
    const Poly *lot = &bk->lot;
    const TerrainFrame *tf = terrain_frame();
    int k = tf && tf->settlement > 0 ? tf->settlement : 0;
    double lat, lon;
    plan_settlement_latlon(k, &lat, &lon);
    PlotCtx P;
    P.bk = bk; P.out = out; P.n = 0; P.max = max; P.rows = 0; P.prewar = 0; P.E = NULL;
    P.region = plan_region_of(lat, lon);
    /* a style the harness forces into another region's city lays its plots as its own region does (its frontages, depths,
     * yards and pads), and its rows are its region's (owners, flat roofs, yards' rules): as in a city of its own (HM5b2a) */
    if (g_forceStyle >= 0) P.region = home_style_region(g_forceStyle);
    if (g_forceRegion >= 0) P.region = g_forceRegion;
    P.lat = lat; P.lon = lon;
    if (bk->zone == ZONE_RESIDENTIAL) { lay_estate(&P); return P.n; }   /* HM8a */
    float w[HOME_ARCH_COUNT];
    region_weights(P.region, lat, lon, w);
    /* the shallowest strip: the region's least front yard, a house and its least rear yard (HM2b) */
    const HomeYard *Y = home_yard(P.region);
    const double minDepth = Y->frontMin + HOME_HOUSE_MIN + Y->rearMin;
    Rng r = rng_make(bk->seed ^ 0x9107u);

    /* the street edges: the local streets first, then by length */
    int order[MAX_STRIPS], ne = 0;
    double key[MAX_STRIPS];
    for (int i = 0; i < lot->n; ++i) {
        const RoadAttr *e = &lot->e[i];
        double len = dlen(dsub(lot->v[(i + 1) % lot->n], lot->v[i]));
        if (e->cls == ROAD_NONE || e->bank || len < STRIP_MIN_LEN) continue;
        key[ne] = len + (e->cls == ROAD_LOCAL ? 1e4 : 0.0);
        order[ne++] = i;
    }
    for (int i = 1; i < ne; ++i)
        for (int j = i; j > 0 && key[j] > key[j - 1]; --j) {
            double tk = key[j]; key[j] = key[j - 1]; key[j - 1] = tk;
            int to = order[j]; order[j] = order[j - 1]; order[j - 1] = to;
        }

    DVec2 cen = poly_centroid(lot);
    ORect used[MAX_STRIPS + 1];
    int nused = 0;
    /* HM7b1a: the back lane's band first, so no strip's plots stand in it and the end strips leave its mouths open */
    CityLane BL;
    const int lane = city_block_lane(bk, &BL);
    if (lane) {
        used[nused].c = dadd(BL.o, dscale(BL.d, 0.5 * (BL.u0 + BL.u1)));
        used[nused].a = BL.d; used[nused].b = BL.a;
        used[nused].ha = 0.5 * (BL.u1 - BL.u0) + 5.0; used[nused].hb = 0.5 * BL.w;
        nused++;
    }
    for (int q = 0; q < ne && P.n < max; ++q) {
        int i = order[q];
        Strip s;
        s.o = lot->v[i];
        s.t = dnorm(dsub(lot->v[(i + 1) % lot->n], s.o));
        s.n = dv(-s.t.z, s.t.x);
        if (ddot(dsub(cen, s.o), s.n) < 0.0) s.n = dv(-s.n.x, -s.n.z);
        /* the archetype of this side of the street: a hash of the block and the side */
        float pick = hash_float(hash_combine(bk->seed ^ 0xA2C4u, (uint32_t)i));
        int arch = 0;
        for (float acc = 0.0f; arch < HOME_ARCH_COUNT - 1; ++arch) { acc += w[arch]; if (pick < acc) break; }
        /* HM7b1a: a strip backing onto the lane (square to its axis): back to it; in Britain the pre-war terraces' */
        const int onLane = lane && fabs(ddot(s.n, BL.a)) > 0.7;
        P.prewar = onLane && P.region == PLAN_REGION_UK && g_forceStyle < 0;
        if (P.prewar) arch = HOME_TERRACE;
        if (g_forceArch >= 0) arch = g_forceArch;
        /* HM8a: a street side of blocks (apartments 0.055, flats 0.03, the houses' over the rest: a third of section 13.9's 0.16
         * and 0.09, the user at HM8a's game test, 2026-12-13: too many blocks, the suburbs' houses back), never backing onto a lane; flats only in the ring's inner part (a kilometre and more in from the open land) and at most
         * 10 storeys, so the skyline still steps down to two at the edge */
        BLine BL2;
        int blk = -1;
        {
            const float bp = hash_float(hash_combine(bk->seed ^ 0xB10Du, (uint32_t)i));
            if (g_forceBlock >= 0) blk = g_forceBlock;
            else if (g_forceBlock == -1 && g_forceArch < 0 && g_forceStyle < 0 && g_forceRegion < 0 && !onLane)
                blk = bp < 0.055f ? HOME_APARTMENT : bp < 0.085f ? HOME_FLATS : bp < 0.102f ? HOME_BRUTALIST : -1;   /* (HM9a1: 13.9's 0.05, a third) */
            if ((blk == HOME_FLATS || blk == HOME_BRUTALIST) && g_forceBlock < 0) {
                const DVec2 mid = dadd(s.o, dscale(s.t, 0.5 * dlen(dsub(lot->v[(i + 1) % lot->n], s.o))));
                if (fmin(plan_edge_depth(mid.x, mid.z), bk->depth) - plan_open_depth(mid.x, mid.z) < 1000.0) blk = -1;   /* the block's depth: from where the city stops */
            }
            if (blk >= 0) block_line(&BL2, blk, hash_combine(bk->seed ^ 0xB10Eu, (uint32_t)i), blk == HOME_FLATS || blk == HOME_BRUTALIST ? 10 : 0, 0,
                                     hash_combine(lot->e[i].id, 0xB10Fu), bk->density);
        }
        /* the block's depth square to this edge: back to back with the far side's plots, or alone */
        double vmax = 0.0;
        for (int v = 0; v < lot->n; ++v) vmax = fmax(vmax, ddot(dsub(lot->v[v], s.o), s.n));
        double want = plot_depth(arch, P.region, &r);
        s.depth = vmax < 2.0 * want ? 0.5 * vmax - 0.05 : want;
        if (blk >= 0 && vmax < BL2.depth + 0.5) blk = -1;   /* (the lot too shallow for the line's blocks: its houses) */
        if (blk >= 0) s.depth = BL2.depth;
        if (onLane) {   /* the nearer of its edge's ends to the band's near side, along its normal */
            const double na = ddot(s.n, BL.a);
            double dl = 1e300;
            for (int e = 0; e < 2; ++e) {
                const double k = ddot(dsub(lot->v[(i + e) % lot->n], BL.o), BL.a);
                dl = fmin(dl, na > 0.0 ? (-0.5 * BL.w - k) / na : (k - 0.5 * BL.w) / -na);
            }
            s.depth = dl - 0.05;
        }
        int b2b = vmax < 2.0 * want && blk < 0;
        if (s.depth < minDepth && !onLane) { s.depth = fmin(want, vmax - 0.5); b2b = 0; }
        /* HM7b1b: what lies behind: the lane, the far side's plots back to back (of the two, the strip whose normal leans to a
         * fixed oblique draws the line between them), or nothing (the block's middle, its far edge) */
        s.back = onLane ? HPB_LANE : b2b ? (s.n.x * 0.6 + s.n.z * 0.8 > 0.0 ? HPB_SHARED : HPB_OTHER) : HPB_OPEN;
        if (s.depth < minDepth) continue;
        double l0, h0, l1, h1;
        if (!slice(lot, s.o, s.t, s.n, 0.02, &l0, &h0) || !slice(lot, s.o, s.t, s.n, s.depth, &l1, &h1)) continue;
        double ul = fmax(l0, l1) + 0.3, ur = fmin(h0, h1) - 0.3;
        if (ur - ul < STRIP_MIN_LEN) continue;
        /* the free stretches: clear of the earlier strips' plots */
        double first = 1e300, last = -1e300, a = 0.0;
        int run = 0;
        uint32_t road = lot->e[i].id;
        for (double u = ul; ; u += PROBE) {
            int done = u + PROBE > ur, free_ = 0;
            if (!done) {
                ORect pr = strip_rect(s.o, s.t, s.n, u, u + PROBE, 0.01, s.depth - 0.01);
                free_ = 1;
                for (int j = 0; j < nused && free_; ++j) free_ = !orect_overlap(&pr, &used[j]);
            }
            if (free_ && !run) { a = u; run = 1; }
            if ((!free_ || done) && run) {
                double b = u;   /* the stretch ends where the first blocked (or untested) probe starts */
                run = 0;
                if (b - a >= STRIP_MIN_LEN) {
                    int before = P.n;
                    double end = blk >= 0 ? lay_blocks(&P, &s, road, &BL2, a, b, &r) : lay_rows(&P, &s, road, arch, a, b, &r);
                    if (blk >= 0 && P.n == before) end = a;   /* (no block fits the stretch) */
                    /* what a terrace or pair leaves at the end takes a detached house, if it fits */
                    if (blk < 0 && arch != HOME_DETACHED && b - end >= Y->width[HOME_DETACHED][0]) end = lay_rows(&P, &s, road, HOME_DETACHED, end, b, &r);
                    if (P.n > before) { first = fmin(first, P.out[before].u0); last = fmax(last, end); }
                }
            }
            if (done) break;
        }
        if (last > first && nused < MAX_STRIPS) used[nused++] = strip_rect(s.o, s.t, s.n, first, last, 0.0, s.depth);
    }
    /* HM7b1b: one line, one boundary: a plot leaving its rear line to the row at its back draws its own where that row's
     * rear line doesn't run all along behind it (the strips back to back needn't line up: corners, a shorter strip, a
     * stretch too short for a house); the two walls then stand back to back, each in its own plot, as yard walls do */
    for (int k = 0; k < P.n; ++k) {
        HomePlot *p = &out[k];
        if (p->back != HPB_OTHER) continue;
        const double len = p->u1 - p->u0;
        const int ns = (int)ceil(len / 0.5) + 1;
        int all = 1;
        for (int q = 0; q < ns && all; ++q) {
            const double u = p->u0 + 0.05 + (len - 0.1) * q / (ns - 1);
            const double qx = p->ox + p->tx * u + p->nx * p->depth, qz = p->oz + p->tz * u + p->nz * p->depth;
            int hit = 0;
            for (int j = 0; j < P.n && !hit; ++j) {
                const HomePlot *o = &out[j];
                if (o->back != HPB_SHARED) continue;
                const double dx = qx - (o->ox + o->tx * o->u0 + o->nx * o->depth), dz = qz - (o->oz + o->tz * o->u0 + o->nz * o->depth);
                const double a = dx * o->tx + dz * o->tz;
                hit = a > -0.05 && a < o->u1 - o->u0 + 0.05 && fabs(dx * o->nx + dz * o->nz) < 0.6;
            }
            all = hit;
        }
        if (!all) p->back = HPB_OPEN;
    }
    /* HM7b3: lock-up garages on what the strips leave */
    if (g_forceArch < 0) lay_lockups(&P, used, nused, lane ? 0 : -1);
    return P.n;
}

/* A rough figure: storeys of 2.85 m over a 0.3 m plinth, and a roof over a 9 m deep house at 35 degrees. */
float city_home_height(const HomePlot *p) { return 0.3f + 2.85f * p->storeys + 3.2f; }

void city_home_row(const HomePlot *row, int n, HGraph *g) {
    double x = row[0].ox, z = row[0].oz;
    if (n > 0) {
        const double u = 0.5 * (row[0].u0 + row[n - 1].u1), v = 0.5 * row[0].depth;
        x += u * row[0].tx + v * row[0].nx;
        z += u * row[0].tz + v * row[0].nz;
    }
    home_build(row, n, plan_affluence(x, z), g, NULL);
    /* HM6c1: the city's place on the globe (its dishes' satellite) and the street (its numbers) */
    const TerrainFrame *tf = terrain_frame();
    double lat, lon;
    plan_settlement_latlon(tf && tf->settlement > 0 ? tf->settlement : 0, &lat, &lon);
    g->lat = (float)lat; g->lon = (float)lon;
    g->road = n > 0 ? row[0].road : 0u;
}
