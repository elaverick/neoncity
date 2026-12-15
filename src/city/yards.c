#include "city_internal.h"
#include "home_shell.h"
#include "noodle_bar.h"
#include "pmodel.h"

/* ===========================================================================
 * The houses' yards (residential roadmap HM7a, ~/.claude/plans/residential-buildings.md)
 *
 * Each row's plots are cut out of its block's lot (emit_lot: city_yard_cut) and laid as the graph says (home_yards,
 * src/gen/home_yard.c): every unit's plot is divided on the lines of its sites and the volumes standing on it, and each
 * piece takes what lies there, first of a drain, a bed, a path, a drive, the house over it, the front or back yard or
 * the passage between. Pieces in a row of the same site join, and each is draped on the ground at the lot's height,
 * clipped to the chunk (every chunk lays its own part of each row over it, as the lot is).
 *
 * A piece is a lot (MAT_LOT) of the yards' kind (params y YARD_P, +1 where the row's z runs against the grain's normal),
 * its finish and marks (HSite.fin | yk << 4) in params w, its wear in params z; its uv metres from its site's corner along
 * the row and into the plot, the site's size (centimetres, x | z << 16) in aux, the row's direction (the angle, float
 * bits) in its seed: shaders/city/ground.glsl lays the site's material on it with its joints and edges where the site's
 * are. A lawn is the parks' grass, mown, its blades grown (city_grass_collect). A bed's concrete edging stands 6 cm
 * proud round it, the row's owner's to build.
 * ========================================================================= */

#define YARD_P       2u      /* MAT_LOT params y: a yard (shaders/city/ground.glsl) */
#define YARD_Y       (SIDEWALK_HEIGHT + 0.006f)   /* as the lot */
#define EDGE_W       0.05f   /* a bed's edging: its thickness, how proud it stands, how deep it is set */
#define EDGE_H       0.06f
#define EDGE_SET     0.04f
#define YMAX_CUTS    48

/* The piece's site: a site of the graph (its index), or the unit's plot under a building (-1 - unit) */
typedef struct YPiece { float x0, z0, x1, z1; int site; } YPiece;

static void to_local(const ChunkGen *g, const HGraph *G, float x, float z, DVec2 *p) {
    double wx, wz;
    home_to_world(G, x, z, &wx, &wz);
    *p = dv(wx - g->ox, wz - g->oz);
}

static int grounded_vol(const HVol *v) { return v->y0 < 0.01f && !(v->role == HV_PORCH && v->kind == HP_CANOPY); }

/* HM9a2a: how far a block's podium runs past its plots at each end (its own ground there) */
static float row_pe(const HGraph *G) { return home_block(G) && G->bk.podium ? G->bk.podE : 0.0f; }

/* The graph's units' whole extent along the row (the plots it built: a unit dropped as too long a row is left lot) */
static int row_extent(const HGraph *G, float *x0, float *x1, float *depth) {
    if (G->empty || G->nunit <= 0) return 0;
    *x0 = G->unit[0].x0 - row_pe(G); *x1 = G->unit[G->nunit - 1].x1 + row_pe(G); *depth = G->unit[0].depth;
    return *x1 - *x0 > 0.1f && *depth > 0.1f;
}

int city_yard_cut(const ChunkGen *g, int block, DVec2 (*q)[4], int max) {
    int n = 0;
    for (int ri = 0; ri < g->nhrow && n < max; ++ri) {
        const HomeRow *r = &g->hrow[ri];
        if (r->block != block || !r->graph) continue;
        float x0, x1, d;
        if (!row_extent(r->graph, &x0, &x1, &d)) continue;
        /* (HM9a2a: a horseshoe's facet from its main's front: the court before it is the estate's) */
        const float z0 = home_block(r->graph) && r->graph->bk.facet && r->graph->nvol ? r->graph->vol[0].z0 : 0.0f;
        to_local(g, r->graph, x0, z0, &q[n][0]);
        to_local(g, r->graph, x1, z0, &q[n][1]);
        to_local(g, r->graph, x1, d, &q[n][2]);
        to_local(g, r->graph, x0, d, &q[n][3]);
        n++;
    }
    return n;
}

/* What lies at (x, z) of unit u: the site (its index), or -1 - u under a building, or -1 - u where nothing does */
static int piece_site(const HGraph *G, int u, float x, float z) {
    static const uint8_t order[] = { HE_DRAIN, HE_BORDER, HE_BED, HE_PATH, HE_DRIVE };
    for (size_t o = 0; o < sizeof(order); ++o)
        for (int i = 0; i < G->nsite; ++i) {
            const HSite *s = &G->site[i];
            if (s->kind == order[o] && x > s->x0 && x < s->x1 && z > s->z0 && z < s->z1) return i;
        }
    for (int i = 0; i < G->nvol; ++i) {
        const HVol *v = &G->vol[i];
        if (grounded_vol(v) && x > v->x0 && x < v->x1 && z > v->z0 && z < v->z1) return -1 - u;
    }
    static const uint8_t yards[] = { HE_FRONT, HE_REAR, HE_PASSAGE };
    for (size_t o = 0; o < sizeof(yards); ++o)
        for (int i = 0; i < G->nsite; ++i) {
            const HSite *s = &G->site[i];
            if (s->kind == yards[o] && s->unit == u && x > s->x0 && x < s->x1 && z > s->z0 && z < s->z1) return i;
        }
    return -1 - u;
}

static void add_cut(float *c, int *n, float v, float lo, float hi) {
    if (v <= lo + 1e-3f || v >= hi - 1e-3f || *n >= YMAX_CUTS) return;
    for (int i = 0; i < *n; ++i) if (fabsf(c[i] - v) < 1e-3f) return;
    c[(*n)++] = v;
}
static int cmpf(const void *a, const void *b) { float x = *(const float *)a, y = *(const float *)b; return (x > y) - (x < y); }

/* Lays piece P of unit u (draped, clipped to the chunk). */
static void lay_piece(Mesh *m, const ChunkGen *g, const HGraph *G, int u, const YPiece *P, uint32_t ang, int flip) {
    const HUnit *un = &G->unit[u];
    const HSite *s = P->site >= 0 ? &G->site[P->site] : NULL;
    int fin = s ? s->fin : YF_CONCRETE, yk = s ? s->yk : 0;
    /* the frame its uv count from: its site's corner, or the plot's under a building */
    const float ox = s ? s->x0 : un->x0, oz = s ? s->z0 : 0.0f, sw = s ? s->x1 - s->x0 : un->x1 - un->x0, sd = s ? s->z1 - s->z0 : un->depth;
    if (s && s->kind == HE_BED) fin = YF_SOIL;
    /* nothing grows under a building or a raised bed's walls: a lawn there is the front's concrete */
    if (fin == YF_LAWN && (!s || (s->kind != HE_FRONT && !(home_block(G) && s->kind == HE_REAR)))) fin = YF_CONCRETE;   /* (HM8a: a block's back is grass) */
    DVec2 q[4], cl[48];
    to_local(g, G, P->x0, P->z0, &q[0]);
    to_local(g, G, P->x1, P->z0, &q[1]);
    to_local(g, G, P->x1, P->z1, &q[2]);
    to_local(g, G, P->x0, P->z1, &q[3]);
    const int k = city_clip_chunk(q, 4, cl);
    if (!k) return;
    float uv[48][2];
    /* uv back from the clipped corners: along the row and into the plot from the site's corner */
    for (int i = 0; i < k; ++i) {
        const double wx = cl[i].x + g->ox - G->ox, wz = cl[i].z + g->oz - G->oz;
        uv[i][0] = (float)(wx * G->tx + wz * G->tz - G->u0) - ox;
        uv[i][1] = (float)(wx * G->nx + wz * G->nz) - oz;
    }
    const uint8_t wear = (uint8_t)(clampf(1.0f - G->affluence, 0.0f, 1.0f) * 255.0f + 0.5f);
    Mat mt;
    if (fin == YF_LAWN) mt = mat(MAT_LOT, 0, 1, wear, city_grass_param(1.0f));
    else {
        mt = mat(MAT_LOT, ang, (uint8_t)(YARD_P + (flip ? 1u : 0u)), wear, (uint8_t)(fin | yk << 4));
        const uint32_t cw = (uint32_t)fminf(65535.0f, sw * 100.0f + 0.5f), cd = (uint32_t)fminf(65535.0f, sd * 100.0f + 0.5f);
        mt.aux = cw | cd << 16;
    }
    emit_flat(m, cl, k, YARD_Y, (const float (*)[2])uv, mt);
}

/* A bed's concrete edging round its four sides (the row's owner's): each side a strip EDGE_W thick standing EDGE_H over
 * the yard and set EDGE_SET into it, draped; its uv as the kerbs' (metres along, height). */
static void edge_side(Mesh *m, const ChunkGen *g, const HGraph *G, float ax, float az, float bx, float bz, float ox, float oz) {
    DVec2 a, b, c, d;
    to_local(g, G, ax, az, &a);
    to_local(g, G, bx, bz, &b);
    to_local(g, G, bx + ox, bz + oz, &c);
    to_local(g, G, ax + ox, az + oz, &d);
    const Mat mt = mat(MAT_CURB, 0, 0, 0, 0);
    const float y0 = YARD_Y - EDGE_SET, y1 = YARD_Y + EDGE_H, L = (float)dlen(dsub(b, a));
    const DVec2 top[4] = { a, b, c, d };
    const float tuv[4][2] = { { 0, 0 }, { L, 0 }, { L, EDGE_W }, { 0, EDGE_W } };
    emit_flat(m, top, 4, y1, tuv, mt);
    /* its two long faces, in pieces no longer than a metre so they follow the ground as the top does */
    const DVec2 sideA[2][2] = { { a, b }, { d, c } };
    for (int f = 0; f < 2; ++f) {
        DVec2 p = sideA[f][0], e = sideA[f][1];
        DVec2 nn = dnorm(dsub(f ? a : d, f ? d : a));   /* out of the strip */
        const int ns = (int)ceil(L / 1.0f);
        for (int i = 0; i < ns; ++i) {
            const DVec2 s0 = dadd(p, dscale(dsub(e, p), (double)i / ns)), s1 = dadd(p, dscale(dsub(e, p), (double)(i + 1) / ns));
            const float u0 = L * (float)i / ns, u1 = L * (float)(i + 1) / ns;
            const float quv[4][2] = { { u0, y0 }, { u1, y0 }, { u1, y1 }, { u0, y1 } };
            emit_quad(m, v3((float)s0.x, y0, (float)s0.z), v3((float)s1.x, y0, (float)s1.z), v3((float)s1.x, y1, (float)s1.z),
                      v3((float)s0.x, y1, (float)s0.z), v3((float)nn.x, 0.0f, (float)nn.z), quv, mt);
        }
    }
}

static void bed_edging(Mesh *m, const ChunkGen *g, const HGraph *G, const HSite *s) {
    const float e = EDGE_W;
    edge_side(m, g, G, s->x0, s->z0, s->x1, s->z0, 0.0f, e);              /* along its front */
    edge_side(m, g, G, s->x0, s->z1 - e, s->x1, s->z1 - e, 0.0f, e);      /* its back */
    edge_side(m, g, G, s->x0, s->z0 + e, s->x0, s->z1 - e, e, 0.0f);      /* its ends, between */
    edge_side(m, g, G, s->x1 - e, s->z0 + e, s->x1 - e, s->z1 - e, e, 0.0f);
}

/* ---------------------------------------------------------------------------
 * HM7b3: a lock-up row's court: the row's rectangle from its doors out to its far end (z 0), clipped to the block's lot (so
 * it meets the street on the lot's own edge, a corner's diagonal), laid as a yard: tarmac in Britain and North America,
 * concrete elsewhere, earth or laterite where the street is poor; worn as the row is. Its mouth: its edge on a street.
 * ------------------------------------------------------------------------- */

#define COURT_MAX_V (PLAN_MAX_PV + 8)

/* the court's outline (world): its rectangle in the row's frame, clipped to the lot (convex) */
static int court_outline(const HGraph *G, const Poly *lot, DVec2 *out) {
    const HVol *v = &G->vol[0];
    DVec2 a[COURT_MAX_V], b[COURT_MAX_V];
    int n = 4;
    double wx, wz;
    home_to_world(G, v->x0, 0.0f, &wx, &wz); a[0] = dv(wx, wz);
    home_to_world(G, v->x1, 0.0f, &wx, &wz); a[1] = dv(wx, wz);
    home_to_world(G, v->x1, v->z0, &wx, &wz); a[2] = dv(wx, wz);
    home_to_world(G, v->x0, v->z0, &wx, &wz); a[3] = dv(wx, wz);
    double area = 0.0;
    for (int i = 0; i < lot->n; ++i) area += dcross(lot->v[i], lot->v[(i + 1) % lot->n]);
    const double o = area >= 0.0 ? 1.0 : -1.0;
    for (int i = 0; i < lot->n && n >= 3; ++i) {
        const DVec2 p0 = lot->v[i], e = dsub(lot->v[(i + 1) % lot->n], p0);
        int k = 0;
        for (int j = 0; j < n && k < COURT_MAX_V; ++j) {
            const DVec2 p = a[j], q = a[(j + 1) % n];
            const double dp = o * dcross(e, dsub(p, p0)), dq = o * dcross(e, dsub(q, p0));
            if (dp >= 0.0) b[k++] = p;
            if ((dp >= 0.0) != (dq >= 0.0) && k < COURT_MAX_V) b[k++] = dadd(p, dscale(dsub(q, p), dp / (dp - dq)));
        }
        n = k;
        memcpy(a, b, sizeof(DVec2) * (size_t)n);
    }
    if (n < 3) return 0;
    memcpy(out, a, sizeof(DVec2) * (size_t)n);
    return n;
}

static int court_fin(const HGraph *G) {
    const float r = hash_float(hash_combine(G->seed, 0x10CEu)), a = G->affluence;
    switch (G->region) {
    case PLAN_REGION_UK: case PLAN_REGION_NA: return r < 0.8f ? YF_TARMAC : YF_CONCRETE;
    case PLAN_REGION_SSA: case PLAN_REGION_SAS: case PLAN_REGION_LAT: return a < 0.4f && r < 0.6f ? YF_EARTH : YF_CONCRETE;
    case PLAN_REGION_SEU: return r < 0.3f ? YF_BLOCK : YF_CONCRETE;
    default: return r < 0.5f ? YF_TARMAC : YF_CONCRETE;
    }
}

static void lay_lockup(Mesh *m, ChunkGen *g, int ri) {
    const HGraph *G = chunk_gen_home(g, ri);
    if (G->empty || !G->nvol) return;
    const Poly *lot = &g->pa->blocks[g->hrow[ri].block].lot;
    DVec2 w[COURT_MAX_V], q[COURT_MAX_V], cl[48];
    const int n = court_outline(G, lot, w);
    if (!n) return;
    for (int i = 0; i < n; ++i) q[i] = dv(w[i].x - g->ox, w[i].z - g->oz);
    const int k = city_clip_chunk(q, n, cl);
    if (!k) return;
    float ang = (float)atan2(G->tz, G->tx);
    uint32_t ab;
    memcpy(&ab, &ang, 4);
    const int flip = (-sin(ang) * G->nx + cos(ang) * G->nz) < 0.0;
    const HVol *v = &G->vol[0];
    float uv[48][2];
    for (int i = 0; i < k; ++i) {
        const double wx = cl[i].x + g->ox - G->ox, wz = cl[i].z + g->oz - G->oz;
        uv[i][0] = (float)(wx * G->tx + wz * G->tz - G->u0) - v->x0;
        uv[i][1] = (float)(wx * G->nx + wz * G->nz);
    }
    const int up = home_upkeep(G, 0);
    const uint8_t wear = (uint8_t)(clampf(1.0f - G->affluence + 0.25f * (float)up, 0.0f, 1.0f) * 255.0f + 0.5f);
    Mat mt = mat(MAT_LOT, ab, (uint8_t)(YARD_P + (flip ? 1u : 0u)), wear, (uint8_t)court_fin(G));
    const float sw = v->x1 - v->x0, sd = v->z0;
    mt.aux = (uint32_t)fminf(65535.0f, sw * 100.0f + 0.5f) | (uint32_t)fminf(65535.0f, sd * 100.0f + 0.5f) << 16;
    emit_flat(m, cl, k, YARD_Y, (const float (*)[2])uv, mt);
}

/* the court's mouths: its outline's edges lying on a street edge of the lot (world) */
static int lockup_mouths(const ChunkGen *g, int ri, DVec2 (*out)[2], int max) {
    const HGraph *G = g->hrow[ri].graph;
    if (!G || G->empty || !G->nvol) return 0;
    const Poly *lot = &g->pa->blocks[g->hrow[ri].block].lot;
    DVec2 w[COURT_MAX_V];
    const int n = court_outline(G, lot, w);
    int k = 0;
    for (int i = 0; i < n && k < max; ++i) {
        const DVec2 a = w[i], b = w[(i + 1) % n], c = dscale(dadd(a, b), 0.5);
        if (dlen(dsub(b, a)) < 2.0) continue;
        for (int e = 0; e < lot->n; ++e) {
            if (lot->e[e].cls == ROAD_NONE || lot->e[e].bank) continue;
            if (seg_dist(c, lot->v[e], lot->v[(e + 1) % lot->n]) > 0.05) continue;
            out[k][0] = a; out[k][1] = b; k++;
            break;
        }
    }
    return k;
}

static void lay_row(Mesh *m, ChunkGen *g, int ri) {
    const HGraph *G = chunk_gen_home(g, ri);
    if (home_lockup(G)) { lay_lockup(m, g, ri); return; }   /* HM7b3 */
    float rx0, rx1, rd;
    if (!row_extent(G, &rx0, &rx1, &rd)) return;
    float ang = (float)atan2(G->tz, G->tx);
    uint32_t ab;
    memcpy(&ab, &ang, 4);
    /* the plot's z runs along (-sin, cos) of the row's direction, or against it */
    const int flip = (-sin(ang) * G->nx + cos(ang) * G->nz) < 0.0;
    for (int u = 0; u < G->nunit; ++u) {
        HUnit unx = G->unit[u];   /* (HM9a2a: the first's and the last's past a podium's ends) */
        if (u == 0) unx.x0 -= row_pe(G);
        if (u == G->nunit - 1) unx.x1 += row_pe(G);
        const HUnit *un = &unx;
        float xc[YMAX_CUTS + 2], zc[YMAX_CUTS + 2];
        int nx = 0, nz = 0;
        add_cut(zc, &nz, G->vol[home_main(G) >= 0 ? home_main(G) : 0].z0, 0.0f, un->depth);
        add_cut(zc, &nz, home_unit_rear(G, u), 0.0f, un->depth);
        for (int i = 0; i < G->nsite; ++i) {
            const HSite *s = &G->site[i];
            if (s->unit != u || s->kind == HE_TREE || s->kind == HE_SHED || s->kind == HE_CAR || s->kind == HE_KIOSK || s->kind >= HE_STORE) continue;   /* (HM7b2: the yard laid under its things) */
            add_cut(xc, &nx, s->x0, un->x0, un->x1); add_cut(xc, &nx, s->x1, un->x0, un->x1);
            add_cut(zc, &nz, s->z0, 0.0f, un->depth); add_cut(zc, &nz, s->z1, 0.0f, un->depth);
        }
        for (int i = 0; i < G->nvol; ++i) {
            const HVol *v = &G->vol[i];
            if (!grounded_vol(v) || v->x1 <= un->x0 || v->x0 >= un->x1) continue;
            add_cut(xc, &nx, v->x0, un->x0, un->x1); add_cut(xc, &nx, v->x1, un->x0, un->x1);
            add_cut(zc, &nz, v->z0, 0.0f, un->depth); add_cut(zc, &nz, v->z1, 0.0f, un->depth);
        }
        /* HM9a2b board: a ring's road gate leaves its span behind the side bare (the estate's aisle runs through it) */
        const int road = home_block(G) && G->bk.gateRoad;
        if (road) { add_cut(xc, &nx, G->bk.gateX0, un->x0, un->x1); add_cut(xc, &nx, G->bk.gateX1, un->x0, un->x1); }
        xc[nx++] = un->x0; xc[nx++] = un->x1;
        zc[nz++] = 0.0f; zc[nz++] = un->depth;
        qsort(xc, (size_t)nx, sizeof(float), cmpf);
        qsort(zc, (size_t)nz, sizeof(float), cmpf);
        for (int j = 0; j + 1 < nz; ++j) {
            const float z0 = zc[j], z1 = zc[j + 1], zm = 0.5f * (z0 + z1);
            /* HM9a2a: a horseshoe's facet lays its yard behind it only (its plot overlaps its neighbours' about the mitres;
             * behind their long faces their yards fan apart) */
            if (home_block(G) && G->bk.facet && zm < G->vol[0].z1) continue;
            YPiece P = { xc[0], z0, xc[0], z1, -1000 };
            for (int i = 0; i + 1 < nx; ++i) {
                const float xm = 0.5f * (xc[i] + xc[i + 1]);
                const int site = road && xm > G->bk.gateX0 && xm < G->bk.gateX1 ? -2 : piece_site(G, u, xm, zm);
                if (site != P.site && P.x1 > P.x0 && P.site != -2) lay_piece(m, g, G, u, &P, ab, flip);
                if (site != P.site) { P.x0 = xc[i]; P.site = site; }
                P.x1 = xc[i + 1];
            }
            if (P.x1 > P.x0 && P.site != -2) lay_piece(m, g, G, u, &P, ab, flip);
        }
    }
    if (chunk_gen_owns_home(g, ri))
        for (int i = 0; i < G->nsite; ++i)
            if (G->site[i].kind == HE_BORDER) bed_edging(m, g, G, &G->site[i]);
}

/* ---------------------------------------------------------------------------
 * Back lanes (HM7b1a): the lane's surface over its outline, a piece across its width (from its -a side), uv metres along it
 * from its start and across it, its length and width in aux, its direction in the seed: the yards' shading (shadeYard), its
 * channel (YK_CHANNEL) down its middle; a grated drain along one side where it has one, a piece of its own.
 * ------------------------------------------------------------------------- */

static void lane_piece(Mesh *m, const ChunkGen *g, const CityLane *L, double a0, double a1, int fin, int marks, uint8_t wear) {
    /* its outline within a0..a1 across (from the -a side) */
    DVec2 t[LANE_MAX_V + 4], q[LANE_MAX_V + 4], cl[48];
    int n = 0;
    for (int i = 0; i < L->n; ++i) t[i] = dv(L->v[i].x - g->ox, L->v[i].z - g->oz);
    n = L->n;
    const DVec2 ol = dv(L->o.x - g->ox, L->o.z - g->oz);
    const double c0 = ddot(ol, L->a) - 0.5 * L->w;   /* the -a side's offset along a */
    if (a0 > 1e-3) n = clip_hp(t, NULL, n, dv(-L->a.x, -L->a.z), -(c0 + a0), 0, q, NULL); else { memcpy(q, t, sizeof(DVec2) * (size_t)n); }
    if (n && a1 < L->w - 1e-3) n = clip_hp(q, NULL, n, L->a, c0 + a1, 0, t, NULL); else memcpy(t, q, sizeof(DVec2) * (size_t)n);
    if (n < 3) return;
    const int k = city_clip_chunk(t, n, cl);
    if (!k) return;
    float uv[48][2];
    const double s0 = ddot(ol, L->d) + L->u0;
    for (int i = 0; i < k; ++i) {
        uv[i][0] = (float)(ddot(cl[i], L->d) - s0);
        uv[i][1] = (float)(ddot(cl[i], L->a) - c0 - a0);
    }
    const float ang = (float)atan2(L->d.z, L->d.x);
    uint32_t ab;
    memcpy(&ab, &ang, 4);
    const int flip = (-sin(ang) * L->a.x + cos(ang) * L->a.z) < 0.0;
    Mat mt = mat(MAT_LOT, ab, (uint8_t)(YARD_P + (flip ? 1u : 0u)), wear, (uint8_t)(fin | marks << 4));
    const uint32_t cw = (uint32_t)fmin(65535.0, (L->u1 - L->u0) * 100.0 + 0.5), cd = (uint32_t)fmin(65535.0, (a1 - a0) * 100.0 + 0.5);
    mt.aux = cw | cd << 16;
    emit_flat(m, cl, k, YARD_Y, (const float (*)[2])uv, mt);
}

static void lay_lane(Mesh *m, const ChunkGen *g, const Block *bk) {
    CityLane L;
    if (!city_block_lane(bk, &L)) return;
    const uint8_t wear = (uint8_t)(clampf(1.0f - L.affluence, 0.0f, 1.0f) * 255.0f + 0.5f);
    const double w = L.w, dw = LANE_DRAIN_W;
    if (L.drain == 1) { lane_piece(m, g, &L, 0.0, dw, YF_GRATE, 0, wear); lane_piece(m, g, &L, dw, w, L.fin, L.marks, wear); }
    else if (L.drain == 2) { lane_piece(m, g, &L, 0.0, w - dw, L.fin, L.marks, wear); lane_piece(m, g, &L, w - dw, w, YF_GRATE, 0, wear); }
    else lane_piece(m, g, &L, 0.0, w, L.fin, L.marks, wear);
}

/* Britain's gated entries (HM7b1a; the HM7b board's Salford photo, docs/reference/residential/back_uk_2.jpg): across an open
 * mouth, GATE_IN into the lane from the lot's edge, two square steel posts at its sides and a pair of leaves between, each a
 * frame of flat rails with round-topped bars, spikes over the top rail, painted dark (shut till HM7b1c). The gate's frame:
 * its middle, the way across the lane (a) and into it. */
#define GATE_IN    0.15
#define GATE_H     2.0f
#define GATE_POST  0.10f
static int lane_gate(const CityLane *L, int e, DVec2 *c, DVec2 *into) {
    if (!L->gated || !L->open[e]) return 0;
    *into = dscale(L->d, e ? -1.0 : 1.0);
    *c = dadd(dscale(dadd(L->m[e][0], L->m[e][1]), 0.5), dscale(*into, GATE_IN));
    return 1;
}

/* HM7b1c: entry e's gate as the walker opens it (world): its two leaves hung on the posts, meeting at the middle, opening
 * into the lane; how far, clear of the lane's lamps. Its leaves' frame across the lane: x along a from -in to in. */
static float gate_in(const CityLane *L) { return 0.5f * L->w - 0.03f - GATE_POST - 0.02f; }
static void lane_gate_rec(const ChunkGen *g, const CityLane *L, int e, DVec2 c, DVec2 into, HouseGate *gt) {
    memset(gt, 0, sizeof(*gt));
    gt->key = city_gate_key(L->seed, 0x100u + (uint32_t)e);
    gt->kind = HGW_LANE;
    gt->region = L->region;
    gt->style = 0xFF;
    gt->y = city_ground_y(c.x, c.z) + YARD_Y;
    gt->height = GATE_H + 0.07f;
    gt->nleaf = 2;
    const float in = gate_in(L);
    double post[64][3];
    int np = 0;
    for (int i = 0; i < g->nl && np < 64; ++i)
        if (fabs(g->lamp[i].x - c.x) < 6.0 && fabs(g->lamp[i].z - c.z) < 6.0) { post[np][0] = g->lamp[i].x; post[np][1] = g->lamp[i].z; post[np++][2] = 0.15; }
    for (int s = 0; s < 2; ++s) {
        GateLeaf *f = &gt->leaf[s];
        const double sg = s ? 1.0 : -1.0;
        f->h[0] = c.x + L->a.x * sg * in; f->h[1] = c.z + L->a.z * sg * in;
        f->a[0] = (float)(-sg * L->a.x); f->a[1] = (float)(-sg * L->a.z);
        f->len = in - 0.012f;
        f->angle = gate_sign(f->a[0], f->a[1], (float)into.x, (float)into.z) * 1.5707963f;
        f->angle = city_gate_clearance(f, NULL, 0, (const double (*)[3])post, np);
    }
}

/* The gate's posts (in its frame: x across the lane (a), z its thickness, y up from the ground at its middle); its leaves the
 * kit's (HM7b1c: PMK_R_GATE_LANE, turned as KitLeaf says) */
static void lay_gate(Mesh *m, const ChunkGen *g, const CityLane *L, int e, DVec2 c, DVec2 into) {
    /* the streets' mesh is draped (each vertex raised by the ground): the frame's xy raises the gate whole instead, once */
    const int drape = m->drape;
    m->drape = 0;
    m->xf = 1;
    m->xc = (float)L->a.x; m->xs = (float)L->a.z;
    m->xx = (float)(c.x - g->ox); m->xz = (float)(c.z - g->oz);
    m->xy = city_ground_y(c.x, c.z);
    const Mat steel = mat(MAT_METAL, L->seed, 4, 0, 0);
    const float hw = 0.5f * L->w - 0.03f, pw = 0.5f * GATE_POST, y0 = YARD_Y;
    /* the posts, a cap on each */
    for (int s = -1; s <= 1; s += 2) {
        const float x = (float)s * (hw - pw);
        emit_box(m, v3(x - pw, y0, -pw), v3(x + pw, y0 + GATE_H + 0.12f, pw), F_NOBOT, steel, UV_FACADE);
        emit_box(m, v3(x - pw - 0.015f, y0 + GATE_H + 0.12f, -pw - 0.015f), v3(x + pw + 0.015f, y0 + GATE_H + 0.15f, pw + 0.015f), F_NOBOT, steel, UV_FACADE);
    }
    const float ground = m->xy;
    m->xf = 0;
    m->xy = 0.0f;
    m->drape = drape;
    /* the two leaves, a hand's gap at the middle: kit instances, each hung from its post */
    HouseGate gt;
    lane_gate_rec(g, L, e, c, into, &gt);
    for (int s = 0; s < 2; ++s) {
        const GateLeaf *f = &gt.leaf[s];
        if (m->nkit == m->capkit) {
            m->capkit = m->capkit ? m->capkit * 2 : 16;
            m->kit = (KitInst *)realloc(m->kit, sizeof(KitInst) * m->capkit);
        }
        if (m->nleaf == m->capleaf) {
            m->capleaf = m->capleaf ? m->capleaf * 2 : 16;
            m->leaf = (KitLeaf *)realloc(m->leaf, sizeof(KitLeaf) * m->capleaf);
        }
        if (!m->kit || !m->leaf) fatal("out of memory hanging a lane's gate");
        KitInst *k = &m->kit[m->nkit];
        memset(k, 0, sizeof(*k));   /* (its padding too: chunks compare kit records byte for byte) */
        /* the module's x along the leaf (len), y up, z = x cross y (right-handed: never mirrored) */
        const float ax = f->a[0], az = f->a[1], hx = (float)(f->h[0] - g->ox), hz = (float)(f->h[1] - g->oz);
        const float X[3] = { ax * f->len, 0.0f, az * f->len }, Z[3] = { -az, 0.0f, ax };
        const float T[3] = { hx, ground + YARD_Y, hz };
        for (int r = 0; r < 3; ++r) {
            k->xf[r * 4 + 0] = X[r]; k->xf[r * 4 + 1] = r == 1 ? 1.0f : 0.0f; k->xf[r * 4 + 2] = Z[r]; k->xf[r * 4 + 3] = T[r];
        }
        k->module = PMK_R_GATE_LANE;
        k->grime = 1;
        k->seed = hash_combine(L->seed, 0x6A7Fu + (uint32_t)(e * 2 + s));
        k->base = ground;
        k->hours = NB_HOURS_ALWAYS;
        k->show = NB_SHOW_ALWAYS;
        for (int a = 0; a < 3; ++a) {
            m->mn[a] = minf(m->mn[a], T[a] - KIT_PAD - f->len);
            m->mx[a] = maxf(m->mx[a], T[a] + KIT_PAD + f->len);
        }
        KitLeaf *kl = &m->leaf[m->nleaf++];
        kl->key = gt.key; kl->first = m->nkit; kl->n = 1;
        kl->h[0] = hx; kl->h[1] = hz;
        kl->angle = f->angle; kl->slide[0] = kl->slide[1] = 0.0f;
        m->nkit++;
    }
}

int city_lane_gate_recs(ChunkGen *g, HouseGate *out, int max) {
    int n = 0;
    for (int bi = 0; bi < g->pa->nblocks && n < max; ++bi) {
        const Block *bk = &g->pa->blocks[bi];
        if (bk->back <= 0.0f) continue;
        CityLane L;
        if (!city_block_lane(bk, &L) || !L.gated) continue;
        for (int e = 0; e < 2 && n < max; ++e) {
            DVec2 c, in;
            if (!lane_gate(&L, e, &c, &in) || !chunk_gen_owns(g, c.x, c.z)) continue;
            lane_gate_rec(g, &L, e, c, in, &out[n++]);
        }
    }
    return n;
}

void build_yards(Mesh *m, ChunkGen *g) {
    if (city_homes_mode() == HOMES_OFF) return;
    chunk_gen_homes(g);
    const double P = CHUNK_SIZE;
    for (int bi = 0; bi < g->pa->nblocks; ++bi) {   /* HM7b1a */
        const Block *bk = &g->pa->blocks[bi];
        if (bk->back <= 0.0f || bk->x1 < g->ox - 1.0 || bk->x0 > g->ox + P + 1.0 || bk->z1 < g->oz - 1.0 || bk->z0 > g->oz + P + 1.0) continue;
        lay_lane(m, g, bk);
        CityLane L;
        if (!city_block_lane(bk, &L) || !L.gated) continue;
        for (int e = 0; e < 2; ++e) {
            DVec2 c, in;
            if (lane_gate(&L, e, &c, &in) && chunk_gen_owns(g, c.x, c.z)) lay_gate(m, g, &L, e, c, in);
        }
    }
    for (int ri = 0; ri < g->nhrow; ++ri) {
        const HomeRow *r = &g->hrow[ri];
        if (r->x1 < g->ox || r->x0 > g->ox + P || r->z1 < g->oz || r->z0 > g->oz + P) continue;
        lay_row(m, g, ri);
    }
}


/* the lamps along a block's roads (a crossover stops short of one) */
static int block_posts(const ChunkGen *g, const Block *bk, DVec2 *post, int max) {
    int np = 0;
    for (int i = 0; i < bk->curb.n && np < max; ++i) {
        const uint32_t id = bk->curb.e[i].id;
        if (!id) continue;
        int dup = 0;
        for (int j = 0; j < i && !dup; ++j) dup = bk->curb.e[j].id == id;
        if (dup) continue;
        for (int ri = 0; ri < g->pa->nroads; ++ri) {
            if (g->pa->roads[ri].at.id != id) continue;
            Lamp L[32];
            const int nl = city_road_lamps(g->pa, ri, bk->x0 - 1.0, bk->z0 - 1.0, bk->x1 + 1.0, bk->z1 + 1.0, L, 32);
            for (int k = 0; k < nl && np < max; ++k) post[np++] = dv(L[k].x, L[k].z);
            break;
        }
    }
    return np;
}

int city_chunk_block_drops(ChunkGen *g, int bi, DropKerb *out, int max) {
    const Block *bk = &g->pa->blocks[bi];
    int nd = city_block_drops(g->pa, bk, out, max < MAX_BLOCK_DROPS ? max : MAX_BLOCK_DROPS);
    if (bk->zone == ZONE_RESIDENTIAL && nd < max && city_homes_mode() != HOMES_OFF) {   /* HM8c: an estate's courts' mouths */
        static _Thread_local EstateGround E;   /* (chunks build on worker threads) */
        if (city_estate_ground(bk, &E)) {
            DVec2 mouth[32][2], post[64];
            uint8_t court[32];
            const int nm = city_estate_mouths(bk, &E, mouth, 32);
            for (int k = 0; k < nm; ++k) court[k] = 1;
            const int np = block_posts(g, bk, post, 64);
            nd += city_block_crossovers(bk, (const DVec2 (*)[2])mouth, court, nm, out, nd, post, np, out + nd, max - nd);
        }
    }
    if (bk->zone == ZONE_SUBURB && nd < max) {
        DVec2 mouth[96][2];
        uint8_t court[96] = { 0 };
        int nm = city_drive_mouths(g, bi, mouth, court, 94);
        /* HM7b1a: the back lane's mouths */
        CityLane L;
        if (city_block_lane(bk, &L))
            for (int e = 0; e < 2; ++e)
                if (L.open[e]) { mouth[nm][0] = L.m[e][0]; mouth[nm][1] = L.m[e][1]; nm++; }
        /* the lamps along its roads: a crossover stops short of one */
        DVec2 post[64];
        const int np = block_posts(g, bk, post, 64);
        nd += city_block_crossovers(bk, (const DVec2 (*)[2])mouth, court, nm, out, nd, post, np, out + nd, max - nd);
    }
    return nd;
}

int city_drive_mouths(ChunkGen *g, int block, DVec2 (*out)[2], uint8_t *court, int max) {
    if (city_homes_mode() == HOMES_OFF) return 0;
    chunk_gen_homes(g);
    int n = 0;
    for (int ri = 0; ri < g->nhrow && n < max; ++ri) {
        if (g->hrow[ri].block != block) continue;
        const HGraph *G = chunk_gen_home(g, ri);
        if (G->empty) continue;
        if (home_lockup(G)) {   /* HM7b3: a court's */
            const int k = lockup_mouths(g, ri, out + n, max - n);
            if (court) for (int j = 0; j < k; ++j) court[n + j] = 1;
            n += k;
            continue;
        }
        for (int i = 0; i < G->nsite && n < max; ++i) {
            const HSite *s = &G->site[i];
            if (s->kind != HE_DRIVE || s->z0 > 0.05f) continue;
            double ax, az, bx, bz;
            home_to_world(G, s->x0, 0.0f, &ax, &az);
            home_to_world(G, s->x1, 0.0f, &bx, &bz);
            out[n][0] = dv(ax, az); out[n][1] = dv(bx, bz);
            n++;
        }
    }
    return n;
}
