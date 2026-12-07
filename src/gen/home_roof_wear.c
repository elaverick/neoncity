/* A roof's wear by its unit's upkeep (residential roadmap HM6d2; docs/residential-target.md "Roofs and replacements"):
 * what the dressing sets on a pitched roof once everything else is on it, keeping clear of it all.
 *
 * - Patches of newer tiles and slipped tiles: whole tiles on the covering's own grid (each tiled set's courses and joints,
 *   measured from its height map by tools/roof_courses.py into its material file), whole on one slope of the unit's part:
 *   every point of a patch, and a margin round it, over this slope's own slab, under nothing (a valley's other roof, a
 *   stack) and clear of the kit (dormers, rooflights, vents, panels, tarps). Recorded in Ctx.patch; the shell emits them
 *   as faces of their own over the covering (home_shell.c roof_patches) and the shader draws them newer, or gone.
 * - Tarps: a kit sheet whole on one slope under the ridge, weighted by region (tyres, blocks, Japan's sandbags).
 * - Weights on sheet roofs where the sheets are held down so (South Asia, Africa, Latin America, South-East Asia).
 * Sheet roofs' rust and flat roofs' felt are the shader's (house.glsl). */
#include "home_char_internal.h"
#include "pmodel_retrofit.h"
#include "json.h"
#include "assets.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

static int   ch(uint32_t h, uint32_t k, float p) { return hash_float(hash_combine(h, k)) < p; }
static float fr(uint32_t h, uint32_t k) { return hash_float(hash_combine(h, k)); }

/* ---------------------------------------------------------------------------
 * The tiles' grid
 * ------------------------------------------------------------------------- */

#define RG_ROWS 24
#define RG_J    48
typedef struct RGrid {
    int    rows, nj[RG_ROWS];
    double top, T;              /* course 0's top down the image (a fraction); metres an image across the slope's uv */
    double j[RG_ROWS][RG_J];    /* each course's joints across the image, ascending (fractions) */
} RGrid;
static RGrid g_grid[HRM_COUNT];
static int   g_gridOk[HRM_COUNT];
/* each covering's set (shaders/city/house.glsl houseRoofSet) and its uv's scale there (the glazed tiles' 0.85) */
static const char *const GRID_SET[HRM_COUNT] = {
    [HRM_CLAY] = "house_clay", [HRM_SLATE] = "house_slate", [HRM_CONCRETE] = "house_concrete_tile", [HRM_SHINGLE] = "house_shingle",
    [HRM_BARREL] = "roof_tiles", [HRM_GLAZED] = "roof_tiles",
};

static int grid_read(const char *path, RGrid *g) {
    char why[256];
    Json *doc = json_load(path, why, sizeof(why));
    if (!doc) return 0;
    const Json *tile = json_get(doc, "tile"), *c = json_get(doc, "courses");
    const Json *rows = c ? json_get(c, "rows") : NULL, *top = c ? json_get(c, "top") : NULL, *js = c ? json_get(c, "joints") : NULL;
    int ok = tile && tile->type == JSON_NUMBER && rows && rows->type == JSON_NUMBER && top && top->type == JSON_NUMBER &&
             js && js->type == JSON_ARRAY && (int)rows->number >= 1 && (int)rows->number <= RG_ROWS && json_count(js) == (int)rows->number;
    if (ok) {
        g->rows = (int)rows->number;
        g->top = top->number;
        g->T = tile->number;
        for (int r = 0; r < g->rows && ok; ++r) {
            const Json *row = json_at(js, r);
            g->nj[r] = row && row->type == JSON_ARRAY ? json_count(row) : 0;
            ok = g->nj[r] >= 1 && g->nj[r] <= RG_J;
            for (int k = 0; k < g->nj[r] && ok; ++k) {
                const Json *x = json_at(row, k);
                ok = x && x->type == JSON_NUMBER;
                if (ok) g->j[r][k] = x->number;
            }
        }
    }
    json_free(doc);
    return ok;
}

int home_roof_grids_load(const char *dir) {
    char roots[2][1024];
    const int nr = dir ? 1 : asset_roots(roots);
    if (dir) snprintf(roots[0], sizeof(roots[0]), "%s", dir);
    int n = 0;
    for (int f = 0; f < HRM_COUNT; ++f) {
        g_gridOk[f] = 0;
        if (!GRID_SET[f]) continue;
        for (int r = 0; r < nr && !g_gridOk[f]; ++r) {
            char path[1200];
            snprintf(path, sizeof(path), "%s/materials/%s.json", roots[r], GRID_SET[f]);
            g_gridOk[f] = grid_read(path, &g_grid[f]);
        }
        if (g_gridOk[f]) {
            if (f == HRM_GLAZED) g_grid[f].T /= 0.85;
            n++;
        } else fprintf(stderr, "roof grid %s: no \"courses\" (tools/roof_courses.py); its roofs go unpatched\n", GRID_SET[f]);
    }
    return n;
}

/* course c (down the slope from course 0) of grid G: its band in v (lo, hi) and its image row */
static void course_band(const RGrid *G, int c, double *vlo, double *vhi, int *row) {
    *vhi = -(G->top + (double)c / G->rows) * G->T;
    *vlo = -(G->top + (double)(c + 1) / G->rows) * G->T;
    *row = ((c % G->rows) + G->rows) % G->rows;
}
static int course_at(const RGrid *G, double v) { return (int)floor((-v / G->T - G->top) * G->rows); }
/* the joint of course row r nearest u on its side: the last at or before u (dir < 0) or the first at or after it (dir > 0) */
static double joint(const RGrid *G, int r, double u, int dir) {
    const double s = u / G->T, base = floor(s);
    double best = dir < 0 ? -1e30 : 1e30;
    for (int k = -1; k <= 1; ++k)
        for (int i = 0; i < G->nj[r]; ++i) {
            const double x = base + k + G->j[r][i];
            if (dir < 0 && x <= s && x > best) best = x;
            if (dir > 0 && x >= s && x < best) best = x;
        }
    return best * G->T;
}

/* ---------------------------------------------------------------------------
 * A slope
 * ------------------------------------------------------------------------- */

typedef struct Slope {
    const HsRoof *hr;
    int     e, solid, fin;
    double  n[3], d, dy, h[3], b[3];
    double  dd[2], a, bnd, half;    /* the eaves' way, the unit's part along it, half the span to the ridge */
} Slope;

/* The slope over eaves edge e of roof hr: its covering's plane, the slab it is a face of */
static int slope_of(const DC *d, const HsRoof *hr, int e, Slope *S) {
    const Roof *R = &hr->R;
    const Ctx *C = d->C;
    memset(S, 0, sizeof(*S));
    double len, t0, t1;
    hc_eaves_line(R, e, S->dd, &len, &t0, &t1);
    S->a = fmax(t0, 0.0); S->bnd = fmin(t1, len);
    if (S->bnd - S->a < 1.2) return 0;
    const double *m = R->F.m[e];
    double span = 1e9;
    for (int f = 0; f < R->F.n; ++f)
        if (f != e && R->F.m[f][0] * m[0] + R->F.m[f][1] * m[1] < -0.99)
            span = fmin(span, fabs((R->F.p[f][0] - R->F.p[e][0]) * m[0] + (R->F.p[f][1] - R->F.p[e][1]) * m[1]));
    S->half = span > 1e8 ? 3.0 : 0.5 * span;
    double nx = R->t * m[0], ny = 1.0, nz = R->t * m[1];
    const double l = sqrt(nx * nx + ny * ny + nz * nz);
    nx /= l; ny /= l; nz /= l;
    for (int si = 0; si < C->ns; ++si) {
        const Solid *s = &C->s[si];
        if (!s->live || s->neg || s->kind != SK_SLAB || s->vol != hr->vol || s->unit != hr->unit) continue;
        for (int i = 0; i < s->np; ++i) {
            if (s->surf[i] != HF_ROOF) continue;
            if (s->pl[i].n[0] * nx + s->pl[i].n[1] * ny + s->pl[i].n[2] * nz < 0.9995) continue;
            S->hr = hr; S->e = e; S->solid = si; S->fin = s->roofFin;
            memcpy(S->n, s->pl[i].n, sizeof(S->n));
            S->d = s->pl[i].d;
            S->dy = hr->dy;
            hs_slope_frame(S->n, S->h, S->b);
            return 1;
        }
    }
    return 0;
}

/* the slope's (u, v) at tc along its eaves and `in` in from them (on its plane) */
static void slope_uv(const Slope *S, double tc, double in, double *u, double *v) {
    const Roof *R = &S->hr->R;
    const double *m = R->F.m[S->e];
    const double x = R->F.p[S->e][0] + S->dd[0] * tc - m[0] * in, z = R->F.p[S->e][1] + S->dd[1] * tc - m[1] * in;
    const double y = (S->d - S->n[0] * x - S->n[2] * z) / S->n[1];
    const double pp[3] = { x, y - S->dy, z };
    *u = pp[0] * S->h[0] + pp[1] * S->h[1] + pp[2] * S->h[2];
    *v = pp[0] * S->b[0] + pp[1] * S->b[1] + pp[2] * S->b[2];
}

/* Whether (u, v) of the slope is its own covering, open above and clear of the kit: just under it in one of this roof's
 * slabs of this unit; nothing over it (a valley's other roof, a stack, a wall run up); no kit's box over it */
static int slope_point_clear(const DC *d, const Slope *S, double u, double v, double tall) {
    double p[3], q[3];
    hs_slope_point(S->n, S->d, S->dy, u, v, 0.0, p);
    const Ctx *C = d->C;
    for (int k = 0; k < 3; ++k) q[k] = p[k] - S->n[k] * 0.04;
    int on = 0;
    for (int si = 0; si < C->ns && !on; ++si) {
        const Solid *s = &C->s[si];
        on = s->live && !s->neg && s->kind == SK_SLAB && s->vol == S->hr->vol && s->unit == S->hr->unit && hs_in_solid(s, q, 0.0);
    }
    if (!on) return 0;
    for (int j = 1; j <= 2; ++j) {
        for (int k = 0; k < 3; ++k) q[k] = p[k] + S->n[k] * (j == 1 ? 0.05 : tall);
        if (hs_inside(C, q, -1, 0.0) >= 0) return 0;
    }
    const double lo[3] = { p[0] - 0.05, p[1] - 0.05, p[2] - 0.05 }, hi[3] = { p[0] + 0.05, p[1] + tall, p[2] + 0.05 };
    return hc_free(d, lo, hi);
}
/* ...over a rectangle in (u, v), a margin round it, points at most `step` apart */
static int slope_rect_clear(const DC *d, const Slope *S, double u0, double u1, double v0, double v1, double margin, double tall) {
    u0 -= margin; u1 += margin; v0 -= margin; v1 += margin;
    const int nu = 1 + (int)ceil((u1 - u0) / 0.25), nv = 1 + (int)ceil((v1 - v0) / 0.25);
    for (int i = 0; i <= nu; ++i)
        for (int j = 0; j <= nv; ++j)
            if (!slope_point_clear(d, S, u0 + (u1 - u0) * i / nu, v0 + (v1 - v0) * j / nv, tall)) return 0;
    return 1;
}
static void occupy_rect(DC *d, const Slope *S, double u0, double u1, double v0, double v1, double tall) {
    double lo[3] = { 1e30, 1e30, 1e30 }, hi[3] = { -1e30, -1e30, -1e30 };
    for (int c = 0; c < 4; ++c) {
        double p[3];
        hs_slope_point(S->n, S->d, S->dy, c & 1 ? u1 : u0, c & 2 ? v1 : v0, 0.0, p);
        for (int k = 0; k < 3; ++k) { lo[k] = fmin(lo[k], p[k]); hi[k] = fmax(hi[k], p[k]); }
    }
    hi[1] += tall;
    hc_occupy(d, lo, hi);
}

/* ---------------------------------------------------------------------------
 * Patches and slipped tiles
 * ------------------------------------------------------------------------- */

/* A patch of newer tiles round (uc, vc): nc courses, each from a joint at or before its left end to one at or after its
 * right (the ends jittered course by course, ragged as a repair is); or a slipped tile, the one at (uc, vc). */
static int build_patch(const RGrid *G, double uc, double vc, int nc, double W, int kind, uint32_t h, HsPatch *P) {
    P->nq = 0;
    const int c0 = course_at(G, vc) - (kind == HRP_SLIP ? 0 : nc / 2);
    if (kind == HRP_SLIP) nc = 1;
    for (int k = 0; k < nc && P->nq < HP_MAXQ; ++k) {
        double vlo, vhi;
        int row;
        course_band(G, c0 + k, &vlo, &vhi, &row);
        double ul, ur;
        if (kind == HRP_SLIP) { ul = joint(G, row, uc, -1); ur = joint(G, row, uc + 1e-4, 1); }
        else {
            const double jl = (fr(h, 10u + (uint32_t)k) - 0.5) * 0.5, jr = (fr(h, 40u + (uint32_t)k) - 0.5) * 0.5;
            /* (the top and bottom courses a little shorter: a patch is rounder than a box) */
            const double in = (k == 0 || k == nc - 1) ? 0.12 * W : 0.0;
            ul = joint(G, row, uc - 0.5 * W + in + jl * 0.4, -1);
            ur = joint(G, row, uc + 0.5 * W - in + jr * 0.4, 1);
        }
        if (!(ur - ul > 0.05 && ur - ul < 4.0)) return 0;
        float *q = P->q[P->nq++];
        q[0] = (float)ul; q[1] = (float)ur; q[2] = (float)vlo; q[3] = (float)vhi;
    }
    return P->nq > 0;
}

static int patch_clear(const DC *d, const Slope *S, const HsPatch *P) {
    for (int k = 0; k < P->nq; ++k)
        if (!slope_rect_clear(d, S, P->q[k][0], P->q[k][1], P->q[k][2], P->q[k][3], 0.2, 0.3)) return 0;
    return 1;
}

static void patches(DC *d, const Slope *S, int kind, int want, uint32_t o) {
    if (!g_gridOk[S->fin]) return;
    const RGrid *G = &g_grid[S->fin];
    Ctx *C = d->C;
    for (int n = 0, t = 0; n < want && t < 8 * want; ++t) {
        const uint32_t h = hash_combine(o, 0x6D30u + (uint32_t)t * 31u);
        const double tc = S->a + 0.4 + fr(h, 1u) * (S->bnd - S->a - 0.8);
        const double in = 0.6 + fr(h, 2u) * fmax(0.1, S->half - 1.0);
        double uc, vc;
        slope_uv(S, tc, in, &uc, &vc);
        HsPatch P;
        memset(&P, 0, sizeof(P));
        const int nc = 3 + (int)(fr(h, 3u) * 5.99f);
        const double W = 0.8 + 1.6 * fr(h, 4u);
        if (!build_patch(G, uc, vc, nc, W, kind, h, &P) || !patch_clear(d, S, &P)) continue;
        P.unit = (int8_t)S->hr->unit;
        P.vol = (int8_t)C->s[S->solid].vol;
        P.kind = (uint8_t)kind;
        memcpy(P.n, S->n, sizeof(P.n));
        P.d = S->d;
        P.dy = S->dy;
        GROW(C->patch, C->npatch, C->cappatch);
        C->patch[C->npatch++] = P;
        for (int k = 0; k < P.nq; ++k) occupy_rect(d, S, P.q[k][0], P.q[k][1], P.q[k][2], P.q[k][3], 0.05);
        n++;
    }
}

/* ---------------------------------------------------------------------------
 * Tarps and weights
 * ------------------------------------------------------------------------- */

enum { WT_TYRE = 0, WT_BLOCK, WT_SANDBAG };
/* What a region weighs a roof down with */
static int weight_kind(const HGraph *g, uint32_t h) {
    if (g->style == HS_JAPAN) return ch(h, 1u, 0.8f) ? WT_SANDBAG : WT_BLOCK;
    switch (g->region) {
    case PLAN_REGION_SAS: case PLAN_REGION_SSA: case PLAN_REGION_LAT: return ch(h, 1u, 0.6f) ? WT_TYRE : WT_BLOCK;
    case PLAN_REGION_SEA: case PLAN_REGION_MENA: return ch(h, 1u, 0.4f) ? WT_TYRE : ch(h, 2u, 0.3f) ? WT_SANDBAG : WT_BLOCK;
    default: return ch(h, 1u, 0.25f) ? WT_TYRE : WT_BLOCK;
    }
}
static void place_weight(DC *d, const Slope *S, double u, double v, double off, int kind, uint32_t h) {
    double p[3];
    hs_slope_point(S->n, S->d, S->dy, u, v, off, p);
    const double a = 6.2831853 * fr(h, 7u), ca = cos(a), sa = sin(a);
    const double ez[3] = { -S->b[0] * ca + S->h[0] * sa, -S->b[1] * ca + S->h[1] * sa, -S->b[2] * ca + S->h[2] * sa };
    hc_push_yz(d, p, S->n, ez);
    pm_place(d->pm, kind == WT_TYRE ? PMK_R_TYRE : kind == WT_SANDBAG ? PMK_R_SANDBAG : PMK_R_BLOCK);
    hc_pop(d);
}

/* A tarp over part of a slope, weighted at its points: tried at a few sizes and places, whole on the slope */
static int tarp(DC *d, const Slope *S, uint32_t o) {
    const HGraph *g = d->g;
    for (int t = 0; t < 10; ++t) {
        const uint32_t h = hash_combine(o, 0x6D50u + (uint32_t)t * 17u);
        const double W = fmin(S->bnd - S->a - 0.6, (1.8 + 1.8 * fr(h, 1u)) * (t < 5 ? 1.0 : 0.7));
        const double L = fmin(S->half * sqrt(1.0 + S->hr->R.t * S->hr->R.t) - 0.9, (1.5 + 1.7 * fr(h, 2u)) * (t < 5 ? 1.0 : 0.7));
        if (W < 1.2 || L < 1.0) continue;
        const double tc = S->a + 0.3 + 0.5 * W + fr(h, 3u) * fmax(0.0, S->bnd - S->a - 0.6 - W);
        /* its top edge under the ridge (a little lower now and then: a leak's own patch) */
        const double inTop = S->half - 0.3 - (ch(h, 4u, 0.3f) ? fr(h, 5u) * 0.8 : 0.0);
        double uc, vt;
        slope_uv(S, tc, inTop, &uc, &vt);
        /* thrown over, not laid square: turned a few degrees in the slope about its top edge's middle. A point (X across,
         * Z down) of it is at u = uc + X cos r + Z sin r, v = vt + X sin r - Z cos r (the frame's x is ey x ez: n x -b = h,
         * turned) */
        const double r = (fr(h, 6u) - 0.5) * 0.17, cr = cos(r), sr = sin(r);
        const double eu = 0.5 * W * cr + L * fabs(sr), ev = 0.5 * W * fabs(sr);   /* its box in (u, v) */
        /* (v runs up the slope, so the tarp is about vt - L .. vt) */
        if (!slope_rect_clear(d, S, uc - eu, uc + eu, vt - L * cr - ev, vt + ev, 0.1, 0.4)) continue;
        double p[3];
        hs_slope_point(S->n, S->d, S->dy, uc, vt, 0.0, p);
        const double ez[3] = { -S->b[0] * cr + S->h[0] * sr, -S->b[1] * cr + S->h[1] * sr, -S->b[2] * cr + S->h[2] * sr };
        hc_push_yz(d, p, S->n, ez);
        pm_scale(d->pm, (float)W, 1.0f, (float)L);
        pm_place(d->pm, PMK_R_TARP);
        hc_pop(d);
        const int kind = weight_kind(g, h);
        for (int k = 0; k < HR_TARP_NW; ++k) {
            /* its four corners always held (the wind lifts a loose one first), the middle ones now and then */
            if ((k == 1 || k == 5) && ch(h, 20u + (uint32_t)k, 0.4f)) continue;
            const double X = HR_TARP_WT[k][0] * W, Z = HR_TARP_WT[k][1] * L;
            place_weight(d, S, uc + X * cr + Z * sr, vt + X * sr - Z * cr, 0.008, kind, hash_combine(h, 30u + (uint32_t)k));
        }
        occupy_rect(d, S, uc - eu, uc + eu, vt - L * cr - ev, vt + ev, 0.35);
        return 1;
    }
    return 0;
}

/* Weights on a sheet roof (where sheets are held down so): a row under the ridge, sometimes one over the eaves */
static void sheet_weights(DC *d, const Slope *S, uint32_t o) {
    const int kind = weight_kind(d->g, o);
    for (int row = 0; row < 2; ++row) {
        if (row == 1 && !ch(o, 2u, 0.4f)) break;
        const double in = row == 0 ? S->half - 0.45 : 0.55;
        for (double tc = S->a + 0.4 + fr(o, 3u + (uint32_t)row) * 0.8; tc < S->bnd - 0.4; tc += 0.8 + 1.1 * fr(o, (uint32_t)(tc * 10.0) + 9u)) {
            const uint32_t h = hash_combine(o, (uint32_t)(tc * 100.0) + (uint32_t)row * 7919u);
            if (ch(h, 1u, 0.25f)) continue;
            double u, v;
            slope_uv(S, tc, in, &u, &v);
            if (!slope_rect_clear(d, S, u - 0.32, u + 0.32, v - 0.32, v + 0.32, 0.0, 0.3)) continue;
            place_weight(d, S, u, v, 0.03, kind, h);   /* (on the sheet's crests) */
            occupy_rect(d, S, u - 0.32, u + 0.32, v - 0.32, v + 0.32, 0.3);
        }
    }
}

/* ---------------------------------------------------------------------------
 * The driver
 * ------------------------------------------------------------------------- */

/* tarps by region: Japan's blue sheet, the poorer regions' most, Britain's and North America's least */
static float tarp_region(const HGraph *g) {
    if (g->style == HS_JAPAN) return 1.0f;
    switch (g->region) {
    case PLAN_REGION_SAS: return 1.3f;
    case PLAN_REGION_SEA: case PLAN_REGION_LAT: case PLAN_REGION_SSA: return 1.0f;
    case PLAN_REGION_MENA: case PLAN_REGION_EAS: return 0.6f;
    case PLAN_REGION_SEU: return 0.4f;
    case PLAN_REGION_NA: return 0.3f;
    default: return 0.25f;
    }
}

void hs_roof_wear(DC *d) {
    Ctx *C = d->C;
    const HGraph *g = d->g;
    for (int u = 0; u < g->nunit && u < HG_MAX_UNITS; ++u) {
        const int up = home_upkeep(g, u);
        const uint32_t o = hash_combine(g->unit[u].seed, 0x6D00u);
        const float poor = 1.0f - (float)fmax(0.0, fmin(1.0, g->affluence));
        /* the unit's slopes: its pitched house bodies' eaves */
        Slope sl[16];
        int ns = 0;
        for (int i = 0; i < C->nroof && ns < 16; ++i) {
            const HsRoof *hr = &C->roof[i];
            if (hr->unit != u || !hc_is_house_body(g->vol[hr->vol].role) || hr->R.F.n != 4 || (hr->R.kind != HR_GABLE && hr->R.kind != HR_HIP)) continue;
            for (int e = 0; e < 4 && ns < 16; ++e)
                if (hr->R.role[e] == ER_EAVES && slope_of(d, hr, e, &sl[ns])) ns++;
        }
        if (!ns) continue;
        hc_begin(d, u);
        /* a tarp first (the patches keep off it); the lean pass (a unit over its kit budget) keeps the shell's patches and
         * leaves the kit's sheet and weights out */
        const int lean = C->cs[u].lean;
        const float pt = (up == HK_RUNDOWN ? 0.35f : up == HK_TIRED ? 0.04f : 0.0f) * tarp_region(g) * (0.7f + 0.6f * poor);
        if (!lean && ch(o, 1u, pt)) {
            const int s0 = (int)(fr(o, 2u) * ns);
            for (int k = 0; k < ns && !tarp(d, &sl[(s0 + k) % ns], hash_combine(o, 3u + (uint32_t)k)); ++k) {}
        }
        /* sheet roofs held down */
        const int heavy = g->region == PLAN_REGION_SAS || g->region == PLAN_REGION_SSA || g->region == PLAN_REGION_LAT || g->region == PLAN_REGION_SEA;
        if (!lean && heavy && ch(o, 4u, up == HK_RUNDOWN ? 0.6f : up == HK_TIRED ? 0.25f : 0.05f))
            for (int k = 0; k < ns; ++k) if (sl[k].fin == HRM_METAL) sheet_weights(d, &sl[k], hash_combine(o, 5u + (uint32_t)k));
        hc_done(d);
        /* patches of newer tiles; slipped tiles */
        int nNew = 0, nSlip = 0;
        if (up == HK_KEPT) nNew = ch(o, 6u, 0.08f);
        else if (up == HK_TIRED) { nNew = ch(o, 6u, 0.4f) + ch(o, 7u, 0.15f); nSlip = ch(o, 8u, 0.25f); }
        else { nNew = ch(o, 6u, 0.85f) + ch(o, 7u, 0.5f) + ch(o, 9u, 0.2f); nSlip = ch(o, 8u, 0.8f) ? 1 + (int)(fr(o, 10u) * 3.99f) : 0; }
        for (int k = 0; k < nNew + nSlip; ++k) {
            const Slope *S = &sl[(int)(fr(o, 20u + (uint32_t)k) * ns) % ns];
            patches(d, S, k < nNew ? HRP_NEW : HRP_SLIP, 1, hash_combine(o, 40u + (uint32_t)k));
        }
    }
}
