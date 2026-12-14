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
             * row's style first, as a terrace's) */
            double dlo = lo, dhi = hi;
            {
                uint32_t built;
                float flo, fhi;
                home_style_frontage(row_style(P, road, arch, rowSeed, &built), arch, P->region, &flo, &fhi);
                dlo = flo; dhi = fhi;
            }
            double w = rng_range(r, (float)dlo, (float)dhi);
            if (b - x < w) { if (b - x >= dlo) w = b - x; else break; }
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
void city_home_force_block(int arch) { g_forceBlock = arch == HOME_APARTMENT || arch == HOME_FLATS || arch == -2 ? arch : -1; }
int city_home_force_kit(const char *code) {   /* HM8b2 */
    if (!code || !strcmp(code, "off")) { home_block_force_kit(-1); return 1; }
    const int k = home_block_kit_code(code);
    if (k < 0) return 0;
    home_block_force_kit(k);
    return 1;
}

int city_estate_blocks(const Block *bk) {
    if (bk->zone != ZONE_RESIDENTIAL || bk->lot.n < 3 || g_forceBlock == -2) return 0;
    return g_forceBlock >= 0 || hash_float(hash_combine(bk->seed, 0xE57Au)) < 0.5f;
}
int city_block_homes(const Block *bk) { return bk->zone == ZONE_SUBURB || city_estate_blocks(bk); }

/* A block's line (a suburb's street side, an estate's row): its blocks' storeys, bay and depth the line's (built together),
 * their forecourt; an estate row behind the first faces the court before it */
typedef struct BLine { int arch, storeys; float bay, front, depth; uint8_t court; uint32_t scheme; } BLine;

static void block_line(BLine *L, int arch, uint32_t h, int cap, uint8_t court, uint32_t scheme) {
    L->arch = arch;
    L->storeys = home_block_storeys(arch, hash_combine(h, 1u), cap);
    L->bay = home_block_bay(hash_combine(h, 2u));
    L->depth = home_block_depth_want(arch, L->storeys, L->bay, hash_combine(h, 3u), &L->front);
    L->court = court;
    L->scheme = scheme;
}

/* Lays a line's blocks along [a, b] of a strip, 9-15 m between them, the run of them centred in the stretch; each a row of
 * core sections (home_block_sections), a plot a section. Returns where the last ends (a, none). */
static double lay_blocks(PlotCtx *P, const Strip *s, uint32_t road, const BLine *L, double a, double b, Rng *r) {
    float w[32][HG_MAX_UNITS];
    int nsec[32], nb = 0;
    double gap[32], used = 0.0;
    for (double x = a; nb < 32;) {
        const uint32_t h = hash_combine(P->bk->seed ^ 0xB10Cu, (uint32_t)(P->rows + nb) * 2654435761u);
        const int n = home_block_sections(L->arch, L->storeys, h, b - x, L->bay, w[nb], 8);
        if (n <= 0) break;
        double len = 0.0;
        for (int k = 0; k < n; ++k) len += w[nb][k];
        nsec[nb] = n;
        gap[nb] = rng_range(r, 9.0f, 15.0f);
        used += len + (nb ? gap[nb - 1] : 0.0);
        x += len + gap[nb];
        nb++;
    }
    if (!nb) return a;
    double x = a + 0.5 * (b - a - used);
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
        }
        x += gap[q];
        P->rows++;
    }
    return x;
}

/* An estate laid with blocks: rows along its longest street, the first facing it, the rest each facing the court before it;
 * section 13.9's estate weights over the two archetypes built so far (apartments 0.375, flats 0.625) a row */
static void lay_estate(PlotCtx *P) {
    const Block *bk = P->bk;
    const Poly *lot = &bk->lot;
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
    double v = 0.0;
    for (int row = 0; P->n < P->max; ++row) {
        const uint32_t h = hash_combine(scheme, (uint32_t)row + 1u);
        const int arch = g_forceBlock >= 0 ? g_forceBlock : hash_float(h) < 0.375f ? HOME_APARTMENT : HOME_FLATS;
        BLine L;
        block_line(&L, arch, h, 0, (uint8_t)(row > 0), scheme);
        /* (a row behind the first: its front the court's far half, the court 14-24 m between the blocks with the row before's back) */
        if (row > 0) { const float f = rng_range(&r, 9.0f, 16.0f); L.depth += f - L.front; L.front = f; }
        if (v + L.depth > vmax - 3.0) break;
        Strip q = s;
        q.depth = L.depth;
        double l0, h0, l1, h1;
        if (slice(lot, s.o, s.t, s.n, v + 0.02, &l0, &h0) && slice(lot, s.o, s.t, s.n, v + L.depth, &l1, &h1)) {
            /* (the row's plots from the row's own line: the strip's origin moved in to it) */
            q.o = dadd(s.o, dscale(s.n, v));
            const double ul = fmax(l0, l1) + 4.0, ur = fmin(h0, h1) - 4.0;
            if (ur - ul >= 16.0) lay_blocks(P, &q, road, &L, ul, ur, &r);
        }
        v += L.depth;
    }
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

int city_block_plots(const Block *bk, HomePlot *out, int max) {
    if (!city_block_homes(bk) || bk->lot.n < 3) return 0;
    const Poly *lot = &bk->lot;
    const TerrainFrame *tf = terrain_frame();
    int k = tf && tf->settlement > 0 ? tf->settlement : 0;
    double lat, lon;
    plan_settlement_latlon(k, &lat, &lon);
    PlotCtx P;
    P.bk = bk; P.out = out; P.n = 0; P.max = max; P.rows = 0; P.prewar = 0;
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
            else if (g_forceBlock == -1 && g_forceArch < 0 && g_forceStyle < 0 && g_forceRegion < 0 && !onLane) blk = bp < 0.055f ? HOME_APARTMENT : bp < 0.085f ? HOME_FLATS : -1;
            if (blk == HOME_FLATS && g_forceBlock < 0) {
                const DVec2 mid = dadd(s.o, dscale(s.t, 0.5 * dlen(dsub(lot->v[(i + 1) % lot->n], s.o))));
                if (plan_edge_depth(mid.x, mid.z) - plan_open_depth(mid.x, mid.z) < 1000.0) blk = -1;
            }
            if (blk >= 0) block_line(&BL2, blk, hash_combine(bk->seed ^ 0xB10Eu, (uint32_t)i), blk == HOME_FLATS ? 10 : 0, 0,
                                     hash_combine(lot->e[i].id, 0xB10Fu));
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
