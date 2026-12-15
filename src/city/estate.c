#include "city_internal.h"
#include "home.h"
#include "noodle_bar.h"
#include "pmodel.h"

/* ===========================================================================
 * An estate's ground between its blocks (residential roadmap HM8c, ~/.claude/plans/residential-buildings.md "HM8c: the
 * design"; laid with the rows by plots.c's lay_estate: city_estate_ground)
 *
 * Each piece is draped on the ground at the lot's height as the yards are (a lot of the yards' kind, MAT_LOT YARD_P: its
 * finish and marks in params w, its wear in z, its size in aux, its direction in the seed: shaders/city/ground.glsl
 * shadeYard), its uv metres along its length from its start and across it from the aisle's side (a run of bays' lines
 * stand across it, the aisle at uv.y 0); a piece that runs out over the lot's edge is cut to it. Kerbs (MAT_CURB) stand
 * EST_KERB_H over the court in pieces no longer than a metre so they follow the ground; an island is grass raised to its
 * kerb, kerbed on the three sides the bays' back kerb leaves. Its lawn (the court's verges, a gap's grass) is the lot's,
 * laid by streets.c's emit_lot round the pieces.
 * ========================================================================= */

#define YARD_P   2u                             /* MAT_LOT params y: a yard (yards.c) */
#define EST_Y    (SIDEWALK_HEIGHT + 0.006f)     /* as the lot */
#define KERB_SET 0.04f                          /* a kerb's depth set into the ground */
#define EST_MAX_V (PLAN_MAX_PV + 8)

/* the rectangle u0..u1 x v0..v1 (world), cut to the lot (convex) where clip */
int city_estate_poly(const Block *bk, const EstateGround *E, float u0, float v0, float u1, float v1, int clip, DVec2 *out) {
    DVec2 a[EST_MAX_V], b[EST_MAX_V];
    int n = 4;
    double x, z;
    city_estate_to_world(E, u0, v0, &x, &z); a[0] = dv(x, z);
    city_estate_to_world(E, u1, v0, &x, &z); a[1] = dv(x, z);
    city_estate_to_world(E, u1, v1, &x, &z); a[2] = dv(x, z);
    city_estate_to_world(E, u0, v1, &x, &z); a[3] = dv(x, z);
    if (clip) {
        const Poly *lot = &bk->lot;
        double area = 0.0;
        for (int i = 0; i < lot->n; ++i) area += dcross(lot->v[i], lot->v[(i + 1) % lot->n]);
        const double o = area >= 0.0 ? 1.0 : -1.0;
        for (int i = 0; i < lot->n && n >= 3; ++i) {
            const DVec2 p0 = lot->v[i], e = dsub(lot->v[(i + 1) % lot->n], p0);
            int k = 0;
            for (int j = 0; j < n && k < EST_MAX_V; ++j) {
                const DVec2 p = a[j], q = a[(j + 1) % n];
                const double dp = o * dcross(e, dsub(p, p0)), dq = o * dcross(e, dsub(q, p0));
                if (dp >= 0.0) b[k++] = p;
                if ((dp >= 0.0) != (dq >= 0.0) && k < EST_MAX_V) b[k++] = dadd(p, dscale(dsub(q, p), dp / (dp - dq)));
            }
            n = k;
            memcpy(a, b, sizeof(DVec2) * (size_t)n);
        }
    }
    if (n < 3) return 0;
    memcpy(out, a, sizeof(DVec2) * (size_t)n);
    return n;
}

int city_estate_piece_poly(const Block *bk, const EstateGround *E, const EstPiece *p, int clip, DVec2 *out) {
    if (p->kind == EP_COURT) {   /* HM9a2a: a horseshoe's court, laid within the lot */
        if (E->ncv < 3) return 0;
        for (int i = 0; i < E->ncv; ++i) {
            double x, z;
            city_estate_to_world(E, E->cv[i][0], E->cv[i][1], &x, &z);
            out[i] = dv(x, z);
        }
        return E->ncv;
    }
    return city_estate_poly(bk, E, p->u0, p->v0, p->u1, p->v1, clip, out);
}

int city_estate_mouths(const Block *bk, const EstateGround *E, DVec2 (*out)[2], int max) {
    const Poly *lot = &bk->lot;
    int k = 0;
    for (int i = 0; i < E->np && k < max; ++i) {
        const EstPiece *p = &E->p[i];
        if (p->kind != EP_AISLE || !p->clip) continue;
        DVec2 w[EST_MAX_V];
        const int n = city_estate_poly(bk, E, p->u0, p->v0, p->u1, p->v1, 1, w);
        for (int j = 0; j < n && k < max; ++j) {
            const DVec2 a = w[j], b = w[(j + 1) % n], c = dscale(dadd(a, b), 0.5);
            if (dlen(dsub(b, a)) < 2.0) continue;
            for (int e = 0; e < lot->n; ++e) {
                if (lot->e[e].cls == ROAD_NONE || lot->e[e].bank) continue;
                if (seg_dist(c, lot->v[e], lot->v[(e + 1) % lot->n]) > 0.05) continue;
                out[k][0] = a; out[k][1] = b; k++;
                break;
            }
        }
    }
    return k;
}

/* the piece's frame for its uv: X along its length, Y across it from its low side (a run of bays': from the aisle's side) */
static void piece_frame(const EstateGround *E, const EstPiece *p, DVec2 *X, DVec2 *Y, double *len, double *wid) {
    if (p->axis == 0) { *X = E->t; *Y = E->n; *len = p->u1 - p->u0; *wid = p->v1 - p->v0; }
    else { *X = E->n; *Y = E->t; *len = p->v1 - p->v0; *wid = p->u1 - p->u0; }
    if (p->kind == EP_BAYS && p->side) *Y = dscale(*Y, -1.0);   /* (the aisle on its high side) */
}
/* a point's uv in the piece's frame from its (u, v) in the estate's */
static void piece_uv(const EstPiece *p, double u, double v, float *x, float *y) {
    const int hi = p->kind == EP_BAYS && p->side;
    if (p->axis == 0) { *x = (float)(u - p->u0); *y = (float)(hi ? p->v1 - v : v - p->v0); }
    else { *x = (float)(v - p->v0); *y = (float)(hi ? p->u1 - u : u - p->u0); }
}

static uint8_t est_wear(const EstateGround *E) { return (uint8_t)(clampf(1.0f - E->affluence, 0.0f, 1.0f) * 255.0f + 0.5f); }

/* a flat piece: paving, tarmac, a trodden track */
static void lay_flat(Mesh *m, const ChunkGen *g, const Block *bk, const EstateGround *E, const EstPiece *p) {
    DVec2 w[EST_MAX_V], cl[48];
    const int n = city_estate_piece_poly(bk, E, p, p->clip, w);
    if (!n) return;
    for (int i = 0; i < n; ++i) w[i] = dv(w[i].x - g->ox, w[i].z - g->oz);
    const int k = city_clip_chunk(w, n, cl);
    if (!k) return;
    DVec2 X, Y;
    double len, wid;
    piece_frame(E, p, &X, &Y, &len, &wid);
    const DVec2 o = dv(E->o.x - g->ox, E->o.z - g->oz);
    float uv[48][2];
    for (int i = 0; i < k; ++i) {
        const DVec2 d = dsub(cl[i], o);
        piece_uv(p, ddot(d, E->t), ddot(d, E->n), &uv[i][0], &uv[i][1]);
    }
    const float ang = (float)atan2(X.z, X.x);
    uint32_t ab;
    memcpy(&ab, &ang, 4);
    const int flip = (-sin(ang) * Y.x + cos(ang) * Y.z) < 0.0;
    uint8_t wear = est_wear(E);
    if (p->kind == EP_WORN) wear = 255;
    Mat mt = mat(MAT_LOT, ab, (uint8_t)(YARD_P + (flip ? 1u : 0u)), wear, (uint8_t)(p->fin | p->marks << 4));
    mt.aux = (uint32_t)fmin(65535.0, len * 100.0 + 0.5) | (uint32_t)fmin(65535.0, wid * 100.0 + 0.5) << 16;
    emit_flat(m, cl, k, EST_Y, (const float (*)[2])uv, mt);
}

/* whether the chunk-local point lies in the chunk */
static int in_chunk(const ChunkGen *g, DVec2 local) { return chunk_gen_owns(g, local.x + g->ox, local.z + g->oz); }

/* a kerb along a to b (chunk-local), its top EST_KERB_W across towards `in` (unit) from the line, standing h over y0's
 * ground and set KERB_SET into it: its top and both long faces in pieces no longer than a metre (draped), its two ends;
 * each piece and end drawn by the chunk its middle lies in (HM9a1: a court's kerb on the old slab estates runs past 140 m,
 * further than a chunk's mesh may reach outside it, CITY_OVERHANG) */
static void kerb_strip(Mesh *m, const ChunkGen *g, DVec2 a, DVec2 b, DVec2 in, float w, float y, float h) {
    const Mat mt = mat(MAT_CURB, 0, 0, 0, 0);
    const double L = dlen(dsub(b, a));
    if (L < 0.05) return;
    const float y0 = y - KERB_SET, y1 = y + h;
    const int ns = (int)ceil(L / 1.0);
    const DVec2 off = dscale(in, w);
    for (int i = 0; i < ns; ++i) {
        const DVec2 s0 = dadd(a, dscale(dsub(b, a), (double)i / ns)), s1 = dadd(a, dscale(dsub(b, a), (double)(i + 1) / ns));
        if (!in_chunk(g, dadd(dscale(dadd(s0, s1), 0.5), dscale(off, 0.5)))) continue;
        const float u0 = (float)(L * i / ns), u1 = (float)(L * (i + 1) / ns);
        const DVec2 top[4] = { s0, s1, dadd(s1, off), dadd(s0, off) };
        const float tuv[4][2] = { { u0, 0 }, { u1, 0 }, { u1, w }, { u0, w } };
        emit_flat(m, top, 4, y1, tuv, mt);
        for (int f = 0; f < 2; ++f) {
            const DVec2 p = f ? dadd(s1, off) : s0, q = f ? dadd(s0, off) : s1;
            const DVec2 nn = f ? in : dscale(in, -1.0);
            const float quv[4][2] = { { u0, y0 }, { u1, y0 }, { u1, y1 }, { u0, y1 } };
            emit_quad(m, v3((float)p.x, y0, (float)p.z), v3((float)q.x, y0, (float)q.z), v3((float)q.x, y1, (float)q.z),
                      v3((float)p.x, y1, (float)p.z), v3((float)nn.x, 0.0f, (float)nn.z), quv, mt);
        }
    }
    /* the ends */
    const DVec2 d = dnorm(dsub(b, a));
    for (int e = 0; e < 2; ++e) {
        const DVec2 p = e ? dadd(b, off) : a, q = e ? b : dadd(a, off);
        if (!in_chunk(g, dscale(dadd(p, q), 0.5))) continue;
        const DVec2 nn = e ? d : dscale(d, -1.0);
        const float quv[4][2] = { { 0, y0 }, { w, y0 }, { w, y1 }, { 0, y1 } };
        emit_quad(m, v3((float)p.x, y0, (float)p.z), v3((float)q.x, y0, (float)q.z), v3((float)q.x, y1, (float)q.z),
                  v3((float)p.x, y1, (float)p.z), v3((float)nn.x, 0.0f, (float)nn.z), quv, mt);
    }
}

static void lay_kerb(Mesh *m, const ChunkGen *g, const EstateGround *E, float u0, float v0, float u1, float v1) {
    double ax, az, bx, bz;
    const int alongU = u1 - u0 >= v1 - v0;
    /* its line on the rectangle's low side, its width across */
    city_estate_to_world(E, u0, v0, &ax, &az);
    if (alongU) city_estate_to_world(E, u1, v0, &bx, &bz); else city_estate_to_world(E, u0, v1, &bx, &bz);
    const DVec2 a = dv(ax - g->ox, az - g->oz), b = dv(bx - g->ox, bz - g->oz);
    const DVec2 in = alongU ? E->n : E->t;
    const float w = alongU ? v1 - v0 : u1 - u0;
    /* (a kerb's line runs its own way: the strip's inside towards +in from a, so both handednesses keep their faces out) */
    kerb_strip(m, g, a, b, in, w, EST_Y, EST_KERB_H);
}

/* an island: grass raised to just under its kerb, kerbed on its aisle side and both ends */
static void lay_island(Mesh *m, const ChunkGen *g, const Block *bk, const EstateGround *E, const EstPiece *p) {
    const float kw = EST_KERB_W;
    const float ya = p->side ? p->v1 - kw : p->v0;   /* the aisle's side (the run's back kerb is the bays') */
    lay_kerb(m, g, E, p->u0, ya, p->u1, ya + kw);
    const float yb0 = p->side ? p->v0 : p->v0 + kw, yb1 = p->side ? p->v1 - kw : p->v1;
    lay_kerb(m, g, E, p->u0, yb0, p->u0 + kw, yb1);
    lay_kerb(m, g, E, p->u1 - kw, yb0, p->u1, yb1);
    DVec2 w[EST_MAX_V], cl[48];
    const int n = city_estate_poly(bk, E, p->u0 + kw, yb0, p->u1 - kw, yb1, 0, w);
    if (!n) return;
    for (int i = 0; i < n; ++i) w[i] = dv(w[i].x - g->ox, w[i].z - g->oz);
    const int k = city_clip_chunk(w, n, cl);
    if (!k) return;
    float uv[48][2];
    for (int i = 0; i < k; ++i) { uv[i][0] = (float)(cl[i].x + g->ox); uv[i][1] = (float)(cl[i].z + g->oz); }
    const uint8_t kept = city_grass_param(1.0f - 0.6f * clampf(1.0f - E->affluence, 0.0f, 1.0f));
    emit_flat(m, cl, k, EST_Y + EST_KERB_H - 0.03f, (const float (*)[2])uv, mat(MAT_LOT, 0, 1, est_wear(E), kept));
}

void build_estates(Mesh *m, ChunkGen *g) {
    if (city_homes_mode() == HOMES_OFF) return;
    const double P = CHUNK_SIZE;
    static _Thread_local EstateGround E;   /* (chunks build on worker threads) */
    for (int bi = 0; bi < g->pa->nblocks; ++bi) {
        const Block *bk = &g->pa->blocks[bi];
        if (bk->x1 < g->ox - 1.0 || bk->x0 > g->ox + P + 1.0 || bk->z1 < g->oz - 1.0 || bk->z0 > g->oz + P + 1.0) continue;
        if (!city_estate_ground(bk, &E)) continue;
        for (int i = 0; i < E.np; ++i) {
            const EstPiece *p = &E.p[i];
            if (p->kind == EP_KERB) lay_kerb(m, g, &E, p->u0, p->v0, p->u1, p->v1);
            else if (p->kind == EP_ISLAND) lay_island(m, g, bk, &E, p);
            else lay_flat(m, g, bk, &E, p);
        }
    }
}

/* ---------------------------------------------------------------------------
 * Sub-Saharan Africa's wall round the estate (A35): on every street edge of the lot, its line EST_WALL_IN in, a rendered
 * block wall EST_WALL_H high on a footing, piers every 3 m at most and at every end, a coping; a steel railing
 * EST_RAIL_H over it between the piers. Open where a path, a footway, a court's aisle or a lobby's path meets the street,
 * and along the whole front of a block with shops under. Each panel stands at its own ground (the wall steps with it).
 * ------------------------------------------------------------------------- */

#define EST_WALL_IN   0.15
#define EST_WALL_T    0.20
#define EST_WALL_H    1.40f
#define EST_RAIL_H    1.00f
#define EST_PIER      0.36
#define EST_PIER_STEP 3.0

/* [a, b] less the openings (padded), as plots.c's est_less */
static int est_less_world(double a, double b, const double (*cut)[2], int nc, double pad, double (*out)[2], int max) {
    double c[128][2];
    int m = 0;
    for (int i = 0; i < nc && m < 128; ++i)
        if (cut[i][1] + pad > a && cut[i][0] - pad < b) {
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

/* the openings along edge e (s from its start): pieces and lobby paths reaching it, shop fronts */
static int wall_openings(ChunkGen *g, int bi, const EstateGround *E, int e, double (*op)[2], int max) {
    const Block *bk = &g->pa->blocks[bi];
    const Poly *lot = &bk->lot;
    const DVec2 a = lot->v[e], b = lot->v[(e + 1) % lot->n], d = dnorm(dsub(b, a));
    int n = 0;
    for (int i = 0; i < E->np && n < max; ++i) {
        const EstPiece *p = &E->p[i];
        if (!p->clip || p->kind == EP_KERB || p->kind == EP_BAYS || p->kind == EP_ISLAND) continue;
        DVec2 w[EST_MAX_V];
        const int k = city_estate_poly(bk, E, p->u0, p->v0, p->u1, p->v1, 1, w);
        double s0 = 1e300, s1 = -1e300;
        for (int j = 0; j < k; ++j)
            if (seg_dist(w[j], a, b) < 0.05) { const double s = ddot(dsub(w[j], a), d); s0 = fmin(s0, s); s1 = fmax(s1, s); }
        if (s1 - s0 > 0.3) { op[n][0] = s0; op[n][1] = s1; n++; }
    }
    if (city_homes_mode() == HOMES_OFF) return n;
    chunk_gen_homes(g);
    for (int ri = 0; ri < g->nhrow && n < max; ++ri) {
        if (g->hrow[ri].block != bi) continue;
        const HGraph *G = chunk_gen_home(g, ri);
        if (G->empty || !home_block(G)) continue;
        const int shops = G->bk.ground == BLKG_SHOPS;
        for (int q = 0; q < G->nsite + shops && n < max; ++q) {
            float x0, x1;
            if (q == G->nsite) { x0 = G->unit[0].x0; x1 = G->unit[G->nunit - 1].x1; }
            else {
                const HSite *s = &G->site[q];
                if (s->kind != HE_PATH || s->door < 0 || s->z0 > 0.05f) continue;
                x0 = s->x0; x1 = s->x1;
            }
            double ax, az, bx, bz;
            home_to_world(G, x0, 0.0f, &ax, &az);
            home_to_world(G, x1, 0.0f, &bx, &bz);
            if (seg_dist(dv(ax, az), a, b) > 0.3 || seg_dist(dv(bx, bz), a, b) > 0.3) continue;
            const double sa = ddot(dsub(dv(ax, az), a), d), sb = ddot(dsub(dv(bx, bz), a), d);
            op[n][0] = fmin(sa, sb); op[n][1] = fmax(sa, sb); n++;
        }
    }
    return n;
}

int city_estate_walls(ChunkGen *g, int bi, EstWallPiece *out, int max) {
    const Block *bk = &g->pa->blocks[bi];
    static _Thread_local EstateGround E;
    if (bk->zone != ZONE_RESIDENTIAL || !city_estate_ground(bk, &E) || E.kit != BKIT_SSA) return 0;
    const Poly *lot = &bk->lot;
    double area = 0.0;
    for (int i = 0; i < lot->n; ++i) area += dcross(lot->v[i], lot->v[(i + 1) % lot->n]);
    int n = 0;
    for (int e = 0; e < lot->n && n < max; ++e) {
        if (lot->e[e].cls == ROAD_NONE || lot->e[e].bank) continue;
        const DVec2 a = lot->v[e], b = lot->v[(e + 1) % lot->n];
        const double len = dlen(dsub(b, a));
        if (len < 4.0) continue;
        const DVec2 d = dscale(dsub(b, a), 1.0 / len);
        DVec2 in = dv(-d.z, d.x);
        if ((area > 0.0) != (dcross(d, in) > 0.0)) in = dscale(in, -1.0);   /* (in towards the lot: left of a counter-clockwise edge) */
        if (!poly_contains(lot, a.x + d.x * 0.5 * len + in.x * 1.0, a.z + d.z * 0.5 * len + in.z * 1.0, 0.0)) in = dscale(in, -1.0);
        const DVec2 o = dadd(a, dscale(in, EST_WALL_IN + 0.5 * EST_WALL_T));   /* the wall's middle line */
        double op[96][2], run[97][2];
        const int no = wall_openings(g, bi, &E, e, op, 96);
        /* (the runs: the edge less 0.6 m at each corner, less the openings and a pier's width beside each) */
        const int nr = est_less_world(0.6, len - 0.6, (const double (*)[2])op, no, 0.5 * EST_PIER, run, 97);
        for (int r = 0; r < nr && n < max; ++r) {
            const double s0 = run[r][0], s1 = run[r][1], L = s1 - s0;
            if (L < 1.2) continue;
            const int np = (int)ceil((L - EST_PIER) / EST_PIER_STEP);
            const double step = (L - EST_PIER) / np;
            for (int k = 0; k <= np && n < max; ++k) {
                const double sp = s0 + 0.5 * EST_PIER + k * step;
                /* the pier */
                const DVec2 c = dadd(o, dscale(d, sp));
                if (chunk_gen_owns(g, c.x, c.z)) {
                    EstWallPiece *w = &out[n++];
                    memset(w, 0, sizeof(*w));
                    w->ax = c.x - d.x * 0.5 * EST_PIER; w->az = c.z - d.z * 0.5 * EST_PIER;
                    w->bx = c.x + d.x * 0.5 * EST_PIER; w->bz = c.z + d.z * 0.5 * EST_PIER;
                    w->half = (float)(0.5 * EST_PIER); w->ix = (float)in.x; w->iz = (float)in.z;
                    w->pier = 1;
                    w->seed = hash_combine(E.seed, 0xA36u + (uint32_t)(e * 4096 + r * 64 + k));
                }
                if (k == np || n >= max) break;
                /* the panel to the next */
                const DVec2 p0 = dadd(o, dscale(d, sp + 0.5 * EST_PIER)), p1 = dadd(o, dscale(d, sp + step - 0.5 * EST_PIER)), m = dscale(dadd(p0, p1), 0.5);
                if (!chunk_gen_owns(g, m.x, m.z)) continue;
                EstWallPiece *w = &out[n++];
                memset(w, 0, sizeof(*w));
                w->ax = p0.x; w->az = p0.z; w->bx = p1.x; w->bz = p1.z;
                w->half = (float)(0.5 * EST_WALL_T); w->ix = (float)in.x; w->iz = (float)in.z;
                w->seed = hash_combine(E.seed, 0xA35u + (uint32_t)(e * 4096 + r * 64 + k));
            }
        }
    }
    /* their heights: each at the lowest of the ground under its ends, its top EST_WALL_H over the highest; a pier over the
     * panels either side of it */
    for (int i = 0; i < n; ++i) {
        EstWallPiece *w = &out[i];
        w->col = (uint8_t)(hash_combine(E.seed, 0xC01u) & 3u);
        const double ga = city_ground_y(w->ax, w->az), gb = city_ground_y(w->bx, w->bz);
        w->y0 = (float)fmin(ga, gb) + SIDEWALK_HEIGHT - 0.3f;
        w->y1 = (float)fmax(ga, gb) + SIDEWALK_HEIGHT + 0.006f + EST_WALL_H + (w->pier ? 0.06f + EST_RAIL_H + 0.08f : 0.0f);
    }
    return n;
}

/* a kit instance (chunk-local origin T; X, Y, Z its axes, scaled) */
static void put_kit(Mesh *m, int module, const float X[3], const float Y[3], const float Z[3], const float T[3], uint32_t seed, float base, uint8_t part) {
    if (m->nkit == m->capkit) {
        m->capkit = m->capkit ? m->capkit * 2 : 16;
        m->kit = (KitInst *)realloc(m->kit, sizeof(KitInst) * m->capkit);
        if (!m->kit) fatal("out of memory railing an estate's wall");
    }
    KitInst *k = &m->kit[m->nkit++];
    memset(k, 0, sizeof(*k));   /* (its padding too: chunks compare kit records byte for byte) */
    for (int r = 0; r < 3; ++r) { k->xf[r * 4 + 0] = X[r]; k->xf[r * 4 + 1] = Y[r]; k->xf[r * 4 + 2] = Z[r]; k->xf[r * 4 + 3] = T[r]; }
    k->module = (uint16_t)module;
    k->part = part;
    k->grime = 1;
    k->seed = seed;
    k->base = base;
    k->hours = NB_HOURS_ALWAYS;
    k->show = NB_SHOW_ALWAYS;
    const float reach = KIT_PAD + sqrtf(X[0] * X[0] + X[2] * X[2]);
    for (int a = 0; a < 3; ++a) { m->mn[a] = minf(m->mn[a], T[a] - reach); m->mx[a] = maxf(m->mx[a], T[a] + reach); }
}

static void lay_walls(Mesh *m, ChunkGen *g, int bi) {
    EstWallPiece w[256];
    const int n = city_estate_walls(g, bi, w, 256);
    if (!n) return;
    const int drape = m->drape;
    m->drape = 0;
    for (int i = 0; i < n; ++i) {
        const EstWallPiece *p = &w[i];
        const double dx = p->bx - p->ax, dz = p->bz - p->az, L = hypot(dx, dz);
        if (L < 0.05) continue;
        const float c = (float)(dx / L), s = (float)(dz / L), h = p->half;
        /* (the houses' painted render (HW_RENDER), a colour an estate, some panels tired; its coping the render's too) */
        const uint8_t col = p->col, wear = (uint8_t)((p->seed >> 12 & 3u) == 0 ? 1u << HOUSE_SURF_UPKEEP : 0u);
        const Mat render = mat(MAT_HOUSE, p->seed, (uint8_t)(HF_WALL | wear | HOUSE_SURF_STREET), HW_RENDER, col);
        const Mat cope = mat(MAT_HOUSE, p->seed, HF_COPING, HW_RENDER, col);
        m->xf = 1; m->xc = c; m->xs = s; m->xx = (float)(p->ax - g->ox); m->xz = (float)(p->az - g->oz);
        const float gy = p->y0 + 0.3f - SIDEWALK_HEIGHT;   /* (the ground under it: its vertices' base, which the light reads) */
        m->xy = gy;
        if (p->pier) {
            emit_box(m, v3(0.0f, p->y0 - gy, -h), v3((float)L, p->y1 - gy, h), F_NOBOT, render, UV_FACADE);
            emit_box(m, v3(-0.03f, p->y1 - gy, -h - 0.03f), v3((float)L + 0.03f, p->y1 + 0.06f - gy, h + 0.03f), F_NOBOT, cope, UV_FACADE);
        } else {
            emit_box(m, v3(0.0f, p->y0 - gy, -h), v3((float)L, p->y1 - gy, h), F_NOBOT & ~(F_NX | F_PX), render, UV_FACADE);   /* (its ends in the piers) */
            emit_box(m, v3(0.0f, p->y1 - gy, -h - 0.025f), v3((float)L, p->y1 + 0.06f - gy, h + 0.025f), F_NOBOT & ~(F_NX | F_PX), cope, UV_FACADE);
        }
        m->xf = 0;
        if (!p->pier) {
            /* the railing over it (HM5e3's steel fence panel, stretched: x along it, y up, z across) */
            const float X[3] = { (float)dx, 0.0f, (float)dz }, Y[3] = { 0.0f, 1.0f, 0.0f }, Z[3] = { -s, 0.0f, c };
            const float T[3] = { (float)(p->ax - g->ox), p->y1 + 0.06f, (float)(p->az - g->oz) };
            /* (the module's own post at x 0 stands against the pier: a panel a metre and a bit, so a run of them) */
            const int k = (int)fmax(1.0, floor(L / 1.2 + 0.5));
            for (int q = 0; q < k; ++q) {
                const float Xq[3] = { X[0] / (float)k, 0.0f, X[2] / (float)k };
                const float Tq[3] = { T[0] + Xq[0] * (float)q, T[1], T[2] + Xq[2] * (float)q };
                const float Yq[3] = { 0.0f, EST_RAIL_H, 0.0f };
                put_kit(m, PMK_R_FENCE_STEEL, Xq, Yq, Z, Tq, hash_combine(p->seed, (uint32_t)q), p->y1, 0);
            }
            (void)Y;
        }
    }
    m->xf = 0;
    m->drape = drape;
}

/* SSA's walls, after the streets' range (the ground's surfaces alone lie in it: grass, the ground's shading) */
void build_estate_walls(Mesh *m, ChunkGen *g) {
    if (city_homes_mode() == HOMES_OFF) return;
    for (int bi = 0; bi < g->pa->nblocks; ++bi) {
        const Block *bk = &g->pa->blocks[bi];
        if (bk->zone != ZONE_RESIDENTIAL || bk->x1 < g->ox - 2.0 || bk->x0 > g->ox + CHUNK_SIZE + 2.0 || bk->z1 < g->oz - 2.0 || bk->z0 > g->oz + CHUNK_SIZE + 2.0) continue;
        lay_walls(m, g, bi);
    }
}
