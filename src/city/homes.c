#include "city_internal.h"
#include "home_shell.h"
#include "pmodel_house.h"
#include "pmodel_retrofit.h"
#include "pmodel_region.h"
#include "noodle_bar.h"

/* ===========================================================================
 * The houses (residential roadmap HM3a, ~/.claude/plans/residential-buildings.md)
 *
 * The rows of the suburbs' plots (plots.c) near a chunk, their house graphs
 * (src/gen/building_residential.c), the ground each unit stands on, and their
 * shells (src/gen/home_shell.c) set down in the chunk that holds the row's
 * middle: the far shell in the base layer (city_build_mesh), the near one in
 * a layer of its own (city_build_homes, within HOME_NEAR_DISTANCE), which the
 * far shell gives way to while it is drawn (CHUNK_HOMES_NEAR_BIT).
 * ========================================================================= */

#define HOME_REACH   12.0   /* m: rows whose plots come this near the chunk are gathered (grass, collision; HM7a: their drives' crossovers
                                   out across the footway) */
#define STEP_JOIN    0.25f  /* m: units whose ground differs by less stand at one height, the highest */
#define LK_STEP_JOIN 0.05f   /* HM7b3: a lock-up row's bays this close in ground stand at one level, their lowest */

/* The row's middle and bounds (world). */
static void row_extent(const HomePlot *P, int n, HomeRow *r) {
    const HomePlot *a = &P[0], *b = &P[n - 1];
    const double um = 0.5 * (a->u0 + b->u1), vm = 0.5 * a->depth;
    r->mx = a->ox + um * a->tx + vm * a->nx;
    r->mz = a->oz + um * a->tz + vm * a->nz;
    r->x0 = r->z0 = 1e300; r->x1 = r->z1 = -1e300;
    for (int c = 0; c < 4; ++c) {
        const double u = c & 1 ? b->u1 : a->u0, v = c & 2 ? a->depth : 0.0;
        const double x = a->ox + u * a->tx + v * a->nx, z = a->oz + u * a->tz + v * a->nz;
        r->x0 = fmin(r->x0, x); r->x1 = fmax(r->x1, x); r->z0 = fmin(r->z0, z); r->z1 = fmax(r->z1, z);
    }
}

void chunk_gen_homes(ChunkGen *g) { chunk_gen_homes_reach(g, HOME_REACH); }

void chunk_gen_homes_reach(ChunkGen *g, double reach) {
    if (g->homesDone) return;
    g->homesDone = 1;
    HomePlot *P = (HomePlot *)malloc(sizeof(HomePlot) * HOME_MAX_PLOTS);
    if (!P) fatal("out of memory gathering houses");
    for (int bi = 0; bi < g->pa->nblocks; ++bi) {
        const Block *bk = &g->pa->blocks[bi];
        if (!city_block_homes(bk) || !chunk_gen_near(g, bk->x0, bk->z0, bk->x1, bk->z1, reach)) continue;   /* (HM8a: and estates' blocks) */
        const int n = city_block_plots(bk, P, HOME_MAX_PLOTS);
        for (int i = 0; i < n;) {
            int j = i + 1;
            while (j < n && P[j].row == P[i].row) j++;
            HomeRow r;
            memset(&r, 0, sizeof(r));
            row_extent(&P[i], j - i, &r);
            if (chunk_gen_near(g, r.x0, r.z0, r.x1, r.z1, reach)) {
                if (g->nhplot + (j - i) > g->caphplot) {
                    g->caphplot = (g->caphplot ? g->caphplot * 2 : 256) + (j - i);
                    g->hplot = (HomePlot *)realloc(g->hplot, sizeof(HomePlot) * (size_t)g->caphplot);
                }
                if (g->nhrow == g->caphrow) {
                    g->caphrow = g->caphrow ? g->caphrow * 2 : 64;
                    g->hrow = (HomeRow *)realloc(g->hrow, sizeof(HomeRow) * (size_t)g->caphrow);
                }
                if (!g->hplot || !g->hrow) fatal("out of memory gathering houses");
                r.first = g->nhplot;
                r.block = bi;
                r.n = j - i;
                memcpy(&g->hplot[g->nhplot], &P[i], sizeof(HomePlot) * (size_t)(j - i));
                g->nhplot += j - i;
                g->hrow[g->nhrow++] = r;
            }
            i = j;
        }
    }
    free(P);
}

/* Each unit's ground: the highest under what of the house stands on its plot, so nothing is buried (the walls
 * reach down to the ground where it falls away: Mesh.footing). Neighbours within STEP_JOIN of each other stand
 * at one height, the row stepping only where the ground does. */
static void row_bases(HGraph *G, HomeRow *r) {
    float raw[HG_MAX_UNITS];
    for (int k = 0; k < G->nunit; ++k) {
        const HUnit *u = &G->unit[k];
        float z0 = 1e9f, z1 = -1e9f;
        for (int i = 0; i < G->nvol; ++i) {
            const HVol *v = &G->vol[i];
            if (v->unit != k && v->unit != HG_ROW_WIDE) continue;
            if (v->x1 <= u->x0 + 0.01f || v->x0 >= u->x1 - 0.01f) continue;
            z0 = fminf(z0, v->z0); z1 = fmaxf(z1, v->z1);
        }
        if (z0 > z1) { z0 = u->front; z1 = u->front + 8.0f; }
        float hi = -1e9f;
        for (int a = 0; a < 3; ++a)
            for (int b = 0; b < 3; ++b) {
                double x, z;
                home_to_world(G, u->x0 + (u->x1 - u->x0) * (0.05f + 0.45f * a), z0 + (z1 - z0) * 0.5f * b, &x, &z);
                hi = fmaxf(hi, city_ground_y(x, z));
            }
        raw[k] = hi + 0.02f;
    }
    float base[HG_MAX_UNITS];
    int start = 0;
    if (home_lockup(G)) {
        /* HM7b3: a lock-up's floor is its court's lowest point along its door (the court lies on the ground, YARD_Y over
         * it, as the floors here count from), so a car drives straight in; bays within LK_STEP_JOIN share one level, their
         * lowest; the row steps between them (the shell a solid a run) */
        const float zd = G->nvol ? G->vol[0].z0 - 0.15f : 0.0f;
        for (int k = 0; k < G->nunit; ++k) {
            const HUnit *u = &G->unit[k];
            float lo = 1e9f;
            for (int a = 0; a <= 6; ++a) {
                double x, z;
                home_to_world(G, u->x0 + 0.2f + (u->x1 - u->x0 - 0.4f) * a / 6.0f, zd, &x, &z);
                lo = fminf(lo, city_ground_y(x, z));
            }
            raw[k] = lo + 0.006f;
        }
        while (start < G->nunit) {
            float lo = raw[start], top = raw[start];
            int end = start + 1;
            while (end < G->nunit && fmaxf(top, raw[end]) - fminf(lo, raw[end]) <= LK_STEP_JOIN) {
                lo = fminf(lo, raw[end]); top = fmaxf(top, raw[end]);
                end++;
            }
            for (int k = start; k < end; ++k) base[k] = lo;
            start = end;
        }
        start = G->nunit;
    }
    if (home_block(G)) {
        /* HM8a: a block stands at one height, its highest (its floors run through; its plinth takes the fall) */
        float top = -1e9f;
        for (int k = 0; k < G->nunit; ++k) top = fmaxf(top, raw[k]);
        /* HM9a2a: a chain's facets at one height, the highest over its annulus (each facet its own graph: their floors
         * and galleries run on through the joints) */
        if (G->bk.facet) {
            const HBlock *b = &G->bk;
            top = -1e9f;
            for (int a = 0; a <= 36; ++a)
                for (int q = 0; q < 3; ++q) {
                    const double ang = b->ca0 + b->cspan * a / 36.0, rr = b->cr0 + (b->cr1 - b->cr0) * 0.5 * q;
                    top = fmaxf(top, city_ground_y(b->ccx + rr * cos(ang), b->ccz + rr * sin(ang)));
                }
            top += 0.02f;
        }
        for (int k = 0; k < G->nunit; ++k) base[k] = top;
        start = G->nunit;
    }
    while (start < G->nunit) {
        float lo = raw[start], top = raw[start];
        int end = start + 1;
        while (end < G->nunit && fmaxf(top, raw[end]) - fminf(lo, raw[end]) <= STEP_JOIN) {
            lo = fminf(lo, raw[end]); top = fmaxf(top, raw[end]);
            end++;
        }
        for (int k = start; k < end; ++k) base[k] = top;
        start = end;
    }
    r->base = 1e30f;
    for (int k = 0; k < G->nunit; ++k) r->base = fminf(r->base, base[k]);
    for (int k = 0; k < HG_MAX_UNITS; ++k) r->dy[k] = k < G->nunit ? base[k] - r->base : 0.0f;
    /* (snag 2026-12-01) each unit's fall to its front steps' foot (HUnit.fall): the ground at its door's line about where a
     * stair down a stoop or a porch reaches the yard, under its footing; the steps add risers down to it, where its walls'
     * footing would otherwise have stretched the bottom step down to the ground (a first riser two or three risers tall) */
    for (int k = 0; k < G->nunit; ++k) {
        HUnit *u = &G->unit[k];
        u->fall = 0.0f;
        if (u->door < 0) continue;
        const HDoor *d = &G->door[u->door];
        const float zf = fmaxf(0.3f, fminf(d->z - 0.3f, d->z - 2.2f));
        double x, z;
        home_to_world(G, d->x, zf, &x, &z);
        const float fall = base[k] - 0.02f - city_ground_y(x, z);
        u->fall = fall < 0.05f ? 0.0f : fminf(fall, 1.2f);
    }
    /* (HM10b3a) a garage's floor at the lowest ground along its door, as a lock-up's (HM7b3), so a car drives straight in:
     * its body and its door go down to it (the house stands on the highest ground under it, and the walls' footing had
     * stretched the wall under the door into a step) */
    if (!home_lockup(G) && !home_block(G))
        for (int i = 0; i < G->nvol; ++i) {
            HVol *v = &G->vol[i];
            double gx, gw, gh;
            if (v->role != HV_WING || v->kind != HWING_GARAGE || v->y0 > 0.01f || v->unit >= G->nunit || !home_garage_door(G, i, &gx, &gw, &gh)) continue;
            float lo = 1e9f;
            for (int a = 0; a <= 6; ++a) {
                double x, z;
                home_to_world(G, (float)(gx + 0.1 + (gw - 0.2) * a / 6.0), v->z0 - 0.15f, &x, &z);
                lo = fminf(lo, city_ground_y(x, z));
            }
            v->y0 = fminf(0.0f, lo + 0.006f - base[v->unit]);
        }
}

const HGraph *chunk_gen_home(ChunkGen *g, int ri) {
    HomeRow *r = &g->hrow[ri];
    if (!r->graph) {
        r->graph = (HGraph *)malloc(sizeof(HGraph));
        if (!r->graph) fatal("out of memory building a house");
        city_home_row(&g->hplot[r->first], r->n, r->graph);
        if (!r->graph->empty) row_bases(r->graph, r);
    }
    return r->graph;
}

int chunk_gen_owns_home(const ChunkGen *g, int ri) { return chunk_gen_owns(g, g->hrow[ri].mx, g->hrow[ri].mz); }

/* ---------------------------------------------------------------------------
 * The far proxies' prisms (HM3b)
 * ------------------------------------------------------------------------- */

int city_home_prisms(const Block *bk, double x0, double z0, double x1, double z1, HGraph *G, HomePrism *out, int max) {
    if (!city_block_homes(bk) || city_homes_mode() == HOMES_OFF) return 0;
    HomePlot *P = (HomePlot *)malloc(sizeof(HomePlot) * HOME_MAX_PLOTS);
    if (!P) fatal("out of memory gathering houses");
    const int np = city_block_plots(bk, P, HOME_MAX_PLOTS);
    int n = 0;
    for (int i = 0; i < np && n < max;) {
        int j = i + 1;
        while (j < np && P[j].row == P[i].row) j++;
        HomeRow r;
        memset(&r, 0, sizeof(r));
        row_extent(&P[i], j - i, &r);
        if (r.mx >= x0 && r.mx < x1 && r.mz >= z0 && r.mz < z1 && P[i].arch != HOME_LOCKUP) {   /* (HM7b3: no lock-up's prism) */
            city_home_row(&P[i], j - i, G);
            if (!G->empty) {
                row_bases(G, &r);
                float lift = 0.0f;   /* the units' mean height over the lowest */
                for (int k = 0; k < G->nunit; ++k) lift += r.dy[k] / (float)G->nunit;
                HFinish f;
                home_finish(G, 0, &f);
                /* (HM9a1: a brutalist block's main a prism a section, each its own wing's height) */
                const int split = home_block(G) && G->bk.brut;
                for (int vi = 0, part = 0; vi < G->nvol && n < max; part = 0, ++vi)
                for (; part < (split && vi == 0 ? G->nunit : 1) && n < max; ++part) {
                    HVol vv = G->vol[vi];
                    const HVol *v = &vv;
                    if (split && vi == 0) {
                        if (part > 0) vv.x0 = fmaxf(vv.x0, G->unit[part].x0);
                        if (part < G->nunit - 1) vv.x1 = fminf(vv.x1, G->unit[part].x1);
                        if (vv.x1 - vv.x0 < 0.1f) continue;
                        vv.storeys = G->bk.secS[part];
                        vv.eaves = home_block_floor(G, G->bk.secS[part]);
                        vv.top = vv.eaves + G->bk.parapet;
                    }
                    if (v->role != HV_MAIN && v->role != HV_PAIR && v->role != HV_ROW && !(home_block(G) && v->role == HV_WING)) continue;   /* (HM8a: a block's arms and towers too) */
                    HomePrism *q = &out[n++];
                    double cx, cz, ex, ez;
                    const float mx = 0.5f * (v->x0 + v->x1), mz = 0.5f * (v->z0 + v->z1);
                    home_to_world(G, mx, mz, &cx, &cz);
                    if (v->ridgeX) home_to_world(G, mx + 1.0f, mz, &ex, &ez);
                    else home_to_world(G, mx, mz + 1.0f, &ex, &ez);
                    q->x = cx; q->z = cz; q->mx = r.mx; q->mz = r.mz;
                    q->ax = (float)(ex - cx); q->az = (float)(ez - cz);
                    q->hx = 0.5f * (v->ridgeX ? v->x1 - v->x0 : v->z1 - v->z0);
                    q->hz = 0.5f * (v->ridgeX ? v->z1 - v->z0 : v->x1 - v->x0);
                    float lo = 1e9f;
                    for (int c = 0; c < 4; ++c) {
                        double wx, wz;
                        home_to_world(G, c & 1 ? v->x1 : v->x0, c & 2 ? v->z1 : v->z0, &wx, &wz);
                        lo = fminf(lo, city_ground_y(wx, wz));
                    }
                    const float y = r.base + lift + SIDEWALK_HEIGHT;
                    q->y0 = fminf(lo, r.base) - 0.5f;
                    q->wall = f.wall; q->wallCol = f.wallCol; q->storeys = v->storeys;
                    if (v->roof == HR_FLAT) {
                        q->eaves = y + v->top; q->rise = 0.0f; q->inset = 0.0f;
                        q->roof = f.flat; q->roofCol = f.flatCol;
                        /* HM9a2a: a facet's main tapered to its mitres (shaders/proxy/proxy.vert prismCorner: rise -1 both
                         * ends, -2 its -x end, -3 its +x end; inset the taper, signed by the side it narrows: + its -z) */
                        if (vi == 0 && home_block(G) && G->bk.facet && v->ridgeX) {
                            const HBlock *b = &G->bk;
                            const int j0 = home_block_joined(b, 0), j1 = home_block_joined(b, 1);
                            const float det = G->tx * G->nz - G->tz * G->nx;   /* (the prism's +z the frame's z, or its -z) */
                            const float tp = fmaxf(b->mit[0], b->mit[1]) * (v->z1 - v->z0);
                            const int shortLo = b->mitBack ? det > 0.0f : det < 0.0f;   /* (the short face the prism's -z side) */
                            if ((j0 || j1) && tp > 0.01f) {
                                q->rise = j0 && j1 ? -1.0f : j0 ? -2.0f : -3.0f;
                                q->inset = shortLo ? tp : -tp;
                            }
                        }
                    } else {
                        q->eaves = y + v->eaves; q->rise = fmaxf(0.0f, v->top - v->eaves);
                        q->inset = v->roof == HR_HIP ? fminf(q->hx, q->hz) : 0.0f;
                        q->roof = f.roof; q->roofCol = f.roofCol;
                    }
                }
            }
        }
        i = j;
    }
    free(P);
    return n;
}

/* ---------------------------------------------------------------------------
 * The shells into a mesh
 * ------------------------------------------------------------------------- */

typedef struct HEmit { Mesh *m; const HomeRow *r; const HGraph *g; float sx; int near; uint8_t shop[HG_MAX_UNITS]; } HEmit;

/* HM6b: an open shop front's light: a tube under its head, 0.3 m out over the pavement or the five-foot way, as long as the
 * opening; once a unit. o: the opening's lower left corner, n its face's normal, t along it, in the mesh's frame. */
static void shop_light(HEmit *E, const HShellFace *f, int u, vec3 o, vec3 n, vec3 t) {
    if (!E->near || E->shop[u]) return;
    E->shop[u] = 1;
    const uint32_t seed = E->g->unit[u].seed;
    const uint8_t hours = (uint8_t)((f->aux >> HOUSE_AUX_HOURS) & 127u);
    if (hours == HOUSE_SHOP_VACANT) return;
    const float w = (float)((f->aux >> HOUSE_AUX_W) & 1023u) * 0.01f, h = (float)((f->aux >> HOUSE_AUX_H) & 1023u) * 0.01f;
    if (w < 0.6f) return;
    const Mesh *m = E->m;
    const vec3 c = v3_add(v3_add(o, v3_scale(t, 0.5f * w)), v3_add(v3(0.0f, h - 0.1f, 0.0f), v3_scale(n, 0.3f)));
    /* the mesh's frame to the chunk's (push_kit's turn and move); y over the unit's ground (m->xy, as the vertices) */
    const float x = m->xc * c.x - m->xs * c.z + m->xx, z = m->xs * c.x + m->xc * c.z + m->xz;
    const float ux = m->xc * t.x - m->xs * t.z, uz = m->xs * t.x + m->xc * t.z;
    city_shop_light(E->m, x, c.y + m->xy, z, ux, uz, w - 0.2f, home_shop_white(seed), hours, (uint8_t)(seed >> 24));
}

static void emit_face(void *ctx, const HShellFace *f) {
    HEmit *E = (HEmit *)ctx;
    Mesh *m = E->m;
    const int u = f->unit >= 0 && f->unit < E->g->nunit ? f->unit : 0;
    const float dy = E->r->dy[u];
    m->xy = E->r->base + dy;   /* the unit's ground: what its heights count from (Vertex.base), and its walls' footing */
    uint8_t fin = f->finish;
    /* HM10: a glass stair tower's sides swap in a mirrored row (house_surf.h HOUSE_STAIR_TOWER: in the world's turn) */
    if (E->sx < 0.0f && f->surf == HF_GLASS && (fin & (HOUSE_STAIR_SET | HOUSE_STAIR_TOWER)) == HOUSE_STAIR_TOWER && (fin & 3u) != 0u)
        fin = (uint8_t)(fin ^ 3u);
    const uint8_t prm[4] = { MAT_HOUSE, (uint8_t)(f->surf | f->wear), fin, f->colour };   /* HM6d1: upkeep, street, stain */
    const uint32_t seed = E->g->unit[u].seed;
    const vec3 n = v3(E->sx * f->nrm[0], f->nrm[1], f->nrm[2]);
    vec3 p[HSH_MAXV];
    float uv[HSH_MAXV][2];
    for (int q = 0; q < f->n; ++q) {
        p[q] = v3(E->sx * f->p[q][0], f->p[q][1] - dy + SIDEWALK_HEIGHT, f->p[q][2]);
        uv[q][0] = f->uv[q][0]; uv[q][1] = f->uv[q][1];
    }
    /* an opening's u runs along (-n.z, n.x) in the world, mirrored rows' too (house.glsl finds its corner by it) */
    if (E->sx < 0.0f && (f->surf == HF_GLASS || f->surf == HF_DOOR || f->surf == HF_GARAGE)) {
        const float w = (float)((f->aux >> HOUSE_AUX_W) & 1023u) * 0.01f;
        for (int q = 0; q < f->n; ++q) uv[q][0] = w - uv[q][0];
    }
    if (f->surf == HF_SIGN) {
        /* HM8b2: a neon board (a block's shop's fascia, East Asia's first floor): the city's sign over the face's bounds, its
         * lettering running to the right as seen from in front (the city's faces' t = up x n), its light in the chunk's table */
        if (f->n < 3 || n.y > 0.5f || n.y < -0.5f) return;
        const vec3 t = v3(n.z, 0.0f, -n.x);
        float u0 = 1e30f, u1 = -1e30f, y0 = 1e30f, y1 = -1e30f;
        for (int q = 0; q < f->n; ++q) {
            const float a = v3_dot(p[q], t);
            u0 = fminf(u0, a); u1 = fmaxf(u1, a); y0 = fminf(y0, p[q].y); y1 = fmaxf(y1, p[q].y);
        }
        const float w = u1 - u0, h = y1 - y0;
        if (w < 0.3f || h < 0.2f) return;
        const float d = v3_dot(p[0], n);
        const vec3 o = v3_add(v3_scale(n, d), v3_scale(t, u0));   /* the face's plane at u0 (y 0) */
        const vec3 a = v3_add(o, v3(0.0f, y0, 0.0f)), b = v3_add(a, v3_scale(t, w));
        const vec3 c = v3_add(b, v3(0.0f, h, 0.0f)), e = v3_add(a, v3(0.0f, h, 0.0f));
        const float uv4[4][2] = { { 0, 0 }, { 1, 0 }, { 1, 1 }, { 0, 1 } };
        const uint32_t ns = hash_combine(seed, f->aux * 0x9E37u + (uint32_t)(int)floorf(u0 * 4.0f));
        const Mat mt = mat(MAT_NEON, ns, (uint8_t)(f->aux & 0xFFu), q_half(w), q_half(h));
        emit_quad(m, a, b, c, e, n, uv4, mt);
        if (E->near) sign_lights(m, v3_add(v3_scale(v3_add(a, c), 0.5f), v3_scale(n, 0.05f)), n, w * h, mt);
        return;
    }
    if (f->surf == HF_GARAGE && ((f->aux >> HOUSE_AUX_PATTERN) & 15u) == 1u && f->n >= 3) {
        const vec3 t = v3(-n.z, 0.0f, n.x);
        const vec3 o = v3_sub(p[0], v3_add(v3_scale(t, uv[0][0]), v3(0.0f, uv[0][1], 0.0f)));
        shop_light(E, f, u, o, n, t);
    }
    /* a step's face reaches down to the ground by its foot alone (the user, after HM8a: a block's lobby steps on a slope,
     * their lower steps' tops under the unit's ground, had their risers' and sides' tops pulled down to the path with the
     * walls' footing, and stood as bare treads); everything else's foot as before, every corner at street level */
    float ylo = 1e30f;
    if (f->surf == HF_STEP) for (int q = 0; q < f->n; ++q) ylo = fminf(ylo, p[q].y);
    for (int t = 1; t + 1 < f->n; ++t) {
        int k[3] = { 0, t, t + 1 };
        if (v3_dot(v3_cross(v3_sub(p[k[1]], p[k[0]]), v3_sub(p[k[2]], p[k[0]])), n) < 0.0f) { k[1] = t + 1; k[2] = t; }
        for (int q = 0; q < 3; ++q) {
            m->footing = f->surf != HF_STEP || p[k[q]].y <= ylo + 1e-3f;
            mesh_push(m, p[k[q]], n, uv[k[q]][0], uv[k[q]][1], seed, prm, f->aux);
            m->v[m->count - 1].nrm[3] = f->wgt[k[q]];   /* HM6d1: a stain face's weight, a tag's size (0 elsewhere) */
            /* HM6d1: a tag face carries its square's corner where its base would be (house.glsl finds its ground from uv) */
            if ((f->wear & (HOUSE_SURF_STAIN | HOUSE_SURF_STREET)) == (HOUSE_SURF_STAIN | HOUSE_SURF_STREET)) m->v[m->count - 1].base = (float)f->tag;
        }
    }
    m->footing = 1;
}

static int g_homes = HOMES_NEAR;
void city_set_homes(int mode) { g_homes = mode; }
int  city_homes_mode(void) { return g_homes; }

/* ---------------------------------------------------------------------------
 * The houses' lights (HM6a): what of a unit's kit glows (a door's lantern or bulkhead, an iron or paper lantern, a
 * canopy's downlights, an LED strip) as lights in the chunk's table, so they light the walls, steps and yards round
 * them and cast ray-traced shadows. Each from its module's glass (its frame: src/gen/pmodel_retrofit.h); lamps of a
 * unit within LAMP_MERGE of each other are one (a canopy's row of downlights), and a unit keeps its LAMPS_A_UNIT
 * first: by the door, then downlights, then strips. On while its unit's lit kit is (common.glsl houseLampOn).
 * ------------------------------------------------------------------------- */

#define LAMPS_A_UNIT 3
#define LAMPS_A_BLOCK 4   /* HM8b3: a block's section's (its lowest) */
#define LAMPS_A_VOID  10  /* (a void deck's section's: its columns' lamps, B12) */
#define LAMP_MERGE   1.2f   /* m */

typedef struct HLamp { int u, prio, kind, colour, n; float p[3], ux, uz, len; } HLamp;

/* Module id's light, if it is one: its kind, colour, rank, and its glass's middle in its frame (a strip's: its middle,
 * along x). */
static int lamp_of(int id, int *kind, int *colour, int *prio, float off[3]) {
    *kind = NB_LIGHT_LAMP; *colour = 6; off[0] = off[1] = off[2] = 0.0f;
    switch (id) {
    case PMK_R_LANTERN:       *prio = 0; off[1] = -0.065f; off[2] = HR_LANTERN_Z; return 1;
    case PMK_H_LANTERN_IRON:  *prio = 0; off[1] = -0.08f; off[2] = HK_ILANTERN_Z; return 1;
    case PMK_R_BULKHEAD:      *prio = 0; off[2] = 0.09f; return 1;
    case PMK_H_LANTERN_PAPER: *prio = 0; *colour = 7; off[1] = -0.285f; return 1;
    case PMK_R_DOWNLIGHT:     *prio = 1; off[1] = -0.05f; return 1;
    case PMK_R_LED_STRIP:     *prio = 2; *kind = NB_LIGHT_TUBE; off[0] = 0.5f; off[1] = -0.03f; return 1;
    default:                  return 0;
    }
}

/* A unit's lamp byte (common.glsl houseLampOn): from the seed its lit kit carries (push_kit), as house.glsl's
 * houseLightOn takes it. */
static uint8_t home_lamp_byte(uint32_t unitSeed) { return (uint8_t)(hash_combine(hash_combine(unitSeed, 0x11D7u), 0x11D8u) >> 24); }

/* HM8b3: a block's lamps are the landlord's, on whenever it is dark (a kit seed whose lamp byte is under every hour's share:
 * common.glsl houseLampOn's 0.35 at least), but for an owner's (its instance's part HOUSE_KIT_OWNLAMP: a balcony's), on and off
 * by its own seed */
#define BLOCK_LAMP_BYTE 40u
static uint32_t block_lamp_seed(uint32_t unitSeed) {
    uint32_t s = hash_combine(unitSeed, 0x11D7u);
    while ((hash_combine(s, 0x11D8u) >> 24) >= BLOCK_LAMP_BYTE) s = hash_combine(s, 0x5EEDu);
    return s;
}

static int cmp_lamp(const void *a, const void *b) {
    const HLamp *x = (const HLamp *)a, *y = (const HLamp *)b;
    return x->u != y->u ? x->u - y->u : x->prio - y->prio;
}

/* The lamps of a dressed row's kit (its records from first on, units by unitOf) into m's lights. */
static void row_lamps(Mesh *m, const HGraph *G, uint32_t first, const uint8_t *unitOf, uint32_t n) {
    HLamp *L = (HLamp *)malloc(sizeof(HLamp) * (n ? n : 1));
    if (!L) fatal("out of memory gathering the houses' lights");
    int nl = 0;
    for (uint32_t i = 0; i < n; ++i) {
        const KitInst *k = &m->kit[first + i];
        int kind, colour, prio;
        float o[3];
        if (!lamp_of(k->module, &kind, &colour, &prio, o)) continue;
        if (home_block(G) && (k->part & HOUSE_KIT_OWNLAMP)) continue;   /* (HM8b3: an owner's lamp glows, lights nothing) */
        HLamp *l = &L[nl];
        l->u = unitOf[i] < G->nunit ? unitOf[i] : 0;
        l->prio = prio; l->kind = kind; l->colour = colour; l->n = 1;
        for (int a = 0; a < 3; ++a) l->p[a] = k->xf[a * 4] * o[0] + k->xf[a * 4 + 1] * o[1] + k->xf[a * 4 + 2] * o[2] + k->xf[a * 4 + 3];
        /* HM8b3: a block's lowest first (the ground storey's light its paths and its door), whatever their kind */
        if (home_block(G)) l->prio = (int)floorf((l->p[1] - k->base) / 2.0f);
        l->len = 0.0f; l->ux = 1.0f; l->uz = 0.0f;
        if (kind == NB_LIGHT_TUBE) {   /* its x column: along it, as long as it is stretched */
            const float ax = k->xf[0], az = k->xf[8];
            l->len = sqrtf(ax * ax + k->xf[4] * k->xf[4] + az * az);
            if (l->len < 0.2f) continue;
            const float h = sqrtf(ax * ax + az * az);
            if (h < 1e-3f) continue;
            l->ux = ax / h; l->uz = az / h;
        }
        nl++;
    }
    qsort(L, (size_t)nl, sizeof(HLamp), cmp_lamp);
    for (int a = 0; a < nl;) {
        int b = a;
        while (b < nl && L[b].u == L[a].u) b++;
        /* merge near lamps of a kind into their mean */
        for (int i = a; i < b; ++i) {
            if (!L[i].n || L[i].kind != NB_LIGHT_LAMP) continue;
            for (int j = i + 1; j < b; ++j) {
                if (!L[j].n || L[j].kind != NB_LIGHT_LAMP || L[j].colour != L[i].colour) continue;
                const float dx = L[j].p[0] - L[i].p[0] / (float)L[i].n, dy = L[j].p[1] - L[i].p[1] / (float)L[i].n,
                            dz = L[j].p[2] - L[i].p[2] / (float)L[i].n;
                if (dx * dx + dy * dy + dz * dz > LAMP_MERGE * LAMP_MERGE) continue;
                for (int c = 0; c < 3; ++c) L[i].p[c] += L[j].p[c];
                L[i].n++;
                L[j].n = 0;
            }
        }
        const uint8_t byte = home_block(G) ? (uint8_t)(hash_combine(block_lamp_seed(G->unit[L[a].u].seed), 0x11D8u) >> 24)
                                           : home_lamp_byte(G->unit[L[a].u].seed);
        int kept = 0;
        for (int i = a; i < b && kept < (home_block(G) ? (G->bk.ground == BLKG_VOID ? LAMPS_A_VOID : LAMPS_A_BLOCK) : LAMPS_A_UNIT); ++i) {
            if (!L[i].n) continue;
            const float w = 1.0f / (float)L[i].n;
            city_home_light(m, L[i].kind, L[i].p[0] * w, L[i].p[1] * w, L[i].p[2] * w, L[i].ux, L[i].uz, L[i].len, L[i].colour, byte);
            kept++;
        }
        a = b;
    }
    free(L);
}

/* The kit's instances of a dressed row (HM5: home_shell_kit, in the mesh's frame: the row's with x scaled by sx)
 * into the chunk: turned and moved as the shell's faces are (mesh_push), each with its unit's flags, its ground
 * and a seed of its own. */
/* (HM6c1: a condenser goes into the triangles, not the kit: kept gets the unit of each record set down, in order) */
static void row_leaves(Mesh *m, ChunkGen *g, int ri, uint32_t k0, const uint16_t *tag);

static void push_kit(Mesh *m, const HGraph *G, const HomeRow *r, const PmInstances *L, const uint8_t *unitOf, const uint16_t *leafOf,
                     uint8_t *kept, uint16_t *keptLeaf) {
    if (!L->n) return;
    uint16_t flags[HG_MAX_UNITS];
    int8_t up[HG_MAX_UNITS];
    for (int u = 0; u < G->nunit && u < HG_MAX_UNITS; ++u) { flags[u] = home_kit_flags(G, u, NULL); up[u] = (int8_t)(1 + home_upkeep(G, u)); }
    if (m->nkit + L->n > m->capkit) {
        m->capkit = (m->nkit + L->n) * 2;
        m->kit = (KitInst *)realloc(m->kit, sizeof(KitInst) * m->capkit);
        if (!m->kit) fatal("out of memory setting down the houses' kit");
    }
    const float R[3][3] = { { m->xc, 0.0f, -m->xs }, { 0.0f, 1.0f, 0.0f }, { m->xs, 0.0f, m->xc } };
    const float t[3] = { m->xx, r->base + SIDEWALK_HEIGHT, m->xz };
    const uint32_t first = m->nkit;
    for (uint32_t i = 0; i < L->n; ++i) {
        const PmInstance *pi = &L->v[i];
        const int u = unitOf[i] < G->nunit ? unitOf[i] : 0;
        kept[m->nkit - first] = (uint8_t)u;
        keptLeaf[m->nkit - first] = leafOf ? leafOf[i] : 0;   /* HM7b1c */
        KitInst *k = &m->kit[m->nkit++];
        memset(k, 0, sizeof(*k));   /* its padding too: chunks compare and hash kit records byte for byte */
        for (int a = 0; a < 3; ++a) {
            for (int c = 0; c < 4; ++c)
                k->xf[a * 4 + c] = R[a][0] * pi->xf[c] + R[a][1] * pi->xf[4 + c] + R[a][2] * pi->xf[8 + c];
            k->xf[a * 4 + 3] += t[a];
        }
        k->module = pi->module;
        k->part = pi->part;
        k->flags = flags[u];
        k->grime = up[u];   /* HM6d1: its unit's upkeep + 1 (kit.vert's grime; house.glsl shadeHouseKit) */
        /* HM5c1: a house's lights (its LEDs, downlights, lantern) share their unit's seed, so they are on or off together
         * (house.glsl houseLightOn) */
        k->seed = home_kit_light(pi->module) ? hash_combine(G->unit[u].seed, 0x11D7u) : hash_combine(G->unit[u].seed, i + 0x484Bu);
        if (home_block(G) && home_kit_light(pi->module))   /* HM8b3: the landlord's always, an owner's its own */
            k->seed = (pi->part & HOUSE_KIT_OWNLAMP) ? hash_combine(G->unit[u].seed, i + 0x484Bu) : block_lamp_seed(G->unit[u].seed);
        /* HM6c1: a number's plate carries its number and its kind (house_surf.h HOUSE_NUM_*) */
        if (pi->module == PMK_R_NUMBER)
            k->seed = (uint32_t)home_unit_number(G, u) | (uint32_t)home_number_kind(G, u) << HOUSE_NUM_KIND | (k->seed & 0xFFFFE000u);
        k->base = r->base + r->dy[u];
        /* HM6c2: a bin or a sack stands on the ground where it is (the yard's, the pavement's), not at its unit's footing */
        /* (HM8b3: not a block's: its bin stores' bins and sacks stand on their pads, a cage's in it) */
        if (!home_block(G) && (pi->module == PMK_R_WHEELIE || pi->module == PMK_R_DUSTBIN || pi->module == PMK_R_SACK || pi->module == PMK_R_BASKET)) {
            k->xf[7] = city_ground_y(m->ox + k->xf[3], m->oz + k->xf[11]) + SIDEWALK_HEIGHT;
            k->base = k->xf[7];
        }
        k->hours = NB_HOURS_ALWAYS;
        k->show = NB_SHOW_ALWAYS;
        for (int a = 0; a < 3; ++a) {
            const float p = k->xf[a * 4 + 3];
            m->mn[a] = minf(m->mn[a], p - KIT_PAD);
            m->mx[a] = maxf(m->mx[a], p + KIT_PAD);
        }
    }
}

/* Row r's shell at level lod (HSH_*) into m, in its frame; a near shell dressed in the kit unless --homes bare. */
static void emit_row(Mesh *m, ChunkGen *g, int ri, int lod) {
    const HGraph *G = chunk_gen_home(g, ri);
    if (G->empty) return;
    const HomeRow *r = &g->hrow[ri];
    /* the row's frame: x along its street from its first plot, z in; a frame whose z is t turned clockwise is a
     * mirror image of the mesh's, which is drawn with x reversed */
    const float sx = G->tx * G->nz - G->tz * G->nx > 0.0f ? 1.0f : -1.0f;
    const double ox = G->ox + (double)G->u0 * G->tx, oz = G->oz + (double)G->u0 * G->tz;
    m->xf = 1;
    m->xc = sx * G->tx; m->xs = sx * G->tz;
    m->xx = (float)(ox - g->ox); m->xz = (float)(oz - g->oz);
    m->footing = 1;
    HEmit E = { m, r, G, sx, lod == HSH_NEAR && g_homes == HOMES_NEAR, { 0 } };
    if (lod == HSH_NEAR && g_homes == HOMES_NEAR) {
        PmInstances inst = { 0 };
        Pm pm;
        pm_begin(&pm, NULL, &inst, PM_LOD1);
        HDress D;
        memset(&D, 0, sizeof(D));
        D.pm = &pm;
        D.sx = sx;
        home_shell_kit(G, r->dy, emit_face, &E, NULL, &D);
        const uint32_t k0 = m->nkit;
        uint8_t *kept = (uint8_t *)malloc(inst.n ? inst.n : 1);
        uint16_t *keptLeaf = (uint16_t *)malloc(sizeof(uint16_t) * (inst.n ? inst.n : 1));
        if (!kept || !keptLeaf) fatal("out of memory setting down the houses' kit");
        push_kit(m, G, r, &inst, D.unit, D.leaf, kept, keptLeaf);
        row_lamps(m, G, k0, kept, m->nkit - k0);
        row_leaves(m, g, ri, k0, keptLeaf);   /* HM7b1c: the gates' leaves among them, to turn */
        free(kept);
        free(keptLeaf);
        free(D.unit); free(D.leaf);
        pm_inst_free(&inst);
    } else home_shell(G, lod, r->dy, emit_face, &E, NULL);
    m->footing = 0;
    m->xf = 0;
}

void build_homes(Mesh *m, ChunkGen *g, int lod) {
    if (g_homes == HOMES_OFF) return;
    chunk_gen_homes(g);
    for (int ri = 0; ri < g->nhrow; ++ri) {
        if (!chunk_gen_owns_home(g, ri)) continue;
        if (lod == HSH_FAR && (g_homes == HOMES_NEAR || g_homes == HOMES_BARE)) m->nhome += (uint32_t)g->hrow[ri].n;
        emit_row(m, g, ri, lod);
    }
}

void city_build_homes(int cx, int cz, Mesh *m) {
    ChunkGen g;
    chunk_gen_init(&g, cx, cz, 25.0, 0.0, 0.0);
    mesh_begin(m, cx, cz);
    build_homes(m, &g, HSH_NEAR);
    chunk_gen_free(&g);
    city_home_lines(m, cx, cz, 1);   /* HM6c2: the street's poles and lines */
}

/* (snag 2026-12-14) Each row's near vertices, by chunk and row: part 0 measures them all, the other parts read them back.
 * One 64-bit word a slot (the key over the count), so the workers need no lock: a slot lost to another row is measured
 * again. */
#define ROWV_SLOTS 65536u
static volatile uint64_t g_rowVerts[ROWV_SLOTS];
static uint32_t rowv_key(int cx, int cz, int ri) { return hash_combine(hash_combine((uint32_t)cx * 0x9E3779B1u, (uint32_t)cz), (uint32_t)ri) | 1u; }
static int rowv_get(uint32_t key, uint32_t *v) {
    const uint64_t w = g_rowVerts[key & (ROWV_SLOTS - 1u)];
    if ((uint32_t)(w >> 32) != key) return 0;
    *v = (uint32_t)w;
    return 1;
}
static void rowv_put(uint32_t key, uint32_t v) { g_rowVerts[key & (ROWV_SLOTS - 1u)] = (uint64_t)key << 32 | v; }

void city_build_homes_part(int cx, int cz, int part, Mesh *m) {
    ChunkGen g;
    chunk_gen_init(&g, cx, cz, 25.0, 0.0, 0.0);
    mesh_begin(m, cx, cz);
    m->homeParts = 1;
    if (g_homes == HOMES_OFF) { chunk_gen_free(&g); if (part == 0) city_home_lines(m, cx, cz, 1); return; }
    chunk_gen_homes(&g);
    uint32_t *cnt = (uint32_t *)calloc((size_t)(g.nhrow ? g.nhrow : 1), sizeof(uint32_t));
    if (!cnt) fatal("out of memory parting the houses");
    /* the rows' counts: part 0 builds them all into m (the one part, mostly), the rest read them, measuring any lost */
    uint32_t total = 0;
    for (int ri = 0; ri < g.nhrow; ++ri) {
        if (!chunk_gen_owns_home(&g, ri)) continue;
        const uint32_t key = rowv_key(cx, cz, ri);
        if (part == 0) {
            const uint32_t c0 = m->count;
            emit_row(m, &g, ri, HSH_NEAR);
            cnt[ri] = m->count - c0;
            rowv_put(key, cnt[ri]);
        } else if (!rowv_get(key, &cnt[ri])) {
            Mesh s;
            memset(&s, 0, sizeof(s));
            mesh_begin(&s, cx, cz);
            emit_row(&s, &g, ri, HSH_NEAR);
            cnt[ri] = s.count;
            rowv_put(key, cnt[ri]);
            mesh_free(&s);
        }
        total += cnt[ri];
    }
    if (part == 0 && total <= HOMES_PART_VERTS) {   /* (the one part: m holds it) */
        free(cnt);
        chunk_gen_free(&g);
        city_home_lines(m, cx, cz, 1);
        return;
    }
    /* the parts: rows in order, a new part where the next would take this one past HOMES_PART_VERTS */
    int8_t *pt = (int8_t *)malloc((size_t)(g.nhrow ? g.nhrow : 1));
    if (!pt) fatal("out of memory parting the houses");
    int np = 0;
    uint32_t acc = 0;
    for (int ri = 0; ri < g.nhrow; ++ri) {
        pt[ri] = -1;
        if (!chunk_gen_owns_home(&g, ri)) continue;
        if (acc > 0 && acc + cnt[ri] > HOMES_PART_VERTS && np + 1 < HOMES_PARTS_MAX) { np++; acc = 0; }
        pt[ri] = (int8_t)np;
        acc += cnt[ri];
    }
    if (part == 0) { mesh_free(m); memset(m, 0, sizeof(*m)); mesh_begin(m, cx, cz); }
    m->homeParts = (uint8_t)(np + 1);
    for (int ri = 0; ri < g.nhrow; ++ri)
        if (pt[ri] == part) emit_row(m, &g, ri, HSH_NEAR);
    free(pt);
    free(cnt);
    chunk_gen_free(&g);
    if (part == 0) city_home_lines(m, cx, cz, 1);
}

int city_home_inserts(int cx, int cz, HomeInsertView *out, int max) {
    ChunkGen g;
    chunk_gen_init(&g, cx, cz, 25.0, 0.0, 0.0);
    chunk_gen_homes(&g);
    int n = 0;
    for (int ri = 0; ri < g.nhrow && n < max; ++ri) {
        if (!chunk_gen_owns_home(&g, ri)) continue;
        const HGraph *G = chunk_gen_home(&g, ri);
        const HomeRow *r = &g.hrow[ri];
        for (int i = 0; i < G->nins && n < max; ++i) {
            const HInsert *in = &G->ins[i];
            float y0, y1;
            home_insert_span(G, in, &y0, &y1);
            HomeInsertView *v = &out[n++];
            /* its outer face's middle and the way it faces (a stair's wall may be the back or a side: HM5c2c1), and how far
             * its plot runs on past it that way */
            float ex, ez, nx, nz, px, pz;
            home_ins_axes(in, &ex, &ez, &nx, &nz);
            home_ins_point(in, 0.5f * (in->x0 + in->x1), in->depth, &px, &pz);
            home_to_world(G, px, pz, &v->x, &v->z);
            v->y = r->base + r->dy[in->unit] + SIDEWALK_HEIGHT + 0.5 * (y0 + y1);
            v->nx = nx * G->tx + nz * G->nx; v->nz = nx * G->tz + nz * G->nz;
            v->w = in->x1 - in->x0; v->h = y1 - y0;
            v->kind = in->kind; v->face = in->face; v->style = G->style; v->ground = in->s0 == 0;
            const HUnit *un = &G->unit[in->unit];
            v->yard = in->wall == HIW_BACK ? un->depth - pz : in->wall == HIW_WEST ? px - un->x0 : in->wall == HIW_EAST ? un->x1 - px : pz;
            v->wall = in->wall;
            v->fnx = -G->nx; v->fnz = -G->nz; v->street = pz;
        }
    }
    chunk_gen_free(&g);
    return n;
}

int city_home_fronts(int cx, int cz, HomeFrontView *out, int max) {
    ChunkGen g;
    chunk_gen_init(&g, cx, cz, 25.0, 0.0, 0.0);
    chunk_gen_homes(&g);
    int n = 0;
    for (int ri = 0; ri < g.nhrow && n < max; ++ri) {
        if (!chunk_gen_owns_home(&g, ri)) continue;
        const HGraph *G = chunk_gen_home(&g, ri);
        const HomeRow *r = &g.hrow[ri];
        const int mi = home_main(G);
        if (G->empty || mi < 0) continue;
        const HDesign *D = home_design_forced(G->style);
        for (int u = 0; u < G->nunit && n < max; ++u) {
            HVol own;
            const HVol *m = home_unit_vol(G, mi, u, &own);
            if (fminf(m->x1, G->unit[u].x1) - fmaxf(m->x0, G->unit[u].x0) < 1.0f) continue;
            double a[2], b[2], depth, htop;
            home_design_box(G, u, a, b, &depth, &htop);
            HomeFrontView *v = &out[n++];
            home_to_world(G, (float)a[0], (float)a[1], &v->x0, &v->z0);
            home_to_world(G, (float)b[0], (float)b[1], &v->x1, &v->z1);
            v->y = r->base + r->dy[u] + SIDEWALK_HEIGHT;
            v->nx = -G->nx; v->nz = -G->nz;
            v->depth = (float)depth; v->h = (float)htop; v->street = (float)a[1];
            v->style = (uint8_t)G->style; v->storeys = m->storeys; v->units = (uint8_t)G->nunit;
            v->design = (uint8_t)(D ? home_design_has(G, u, D) : 0);
            v->hand = (int8_t)(D ? home_design_hand(G, u, D) : 0);
        }
    }
    chunk_gen_free(&g);
    return n;
}

/* HM10b1: North America's service runs in a chunk's rows, dressed as the near layer dresses them: each run's valve (one on
 * its largest pipe, 1.25 m up) and the way out of its wall, in the world. For city_test's views of them. */
static void runs_no_face(void *ctx, const HShellFace *f) { (void)ctx; (void)f; }
int city_home_runs(int cx, int cz, HomeRunView *out, int max) {
    ChunkGen g;
    chunk_gen_init(&g, cx, cz, 25.0, 0.0, 0.0);
    chunk_gen_homes(&g);
    int n = 0;
    for (int ri = 0; ri < g.nhrow && n < max; ++ri) {
        if (!chunk_gen_owns_home(&g, ri)) continue;
        const HGraph *G = chunk_gen_home(&g, ri);
        if (G->empty || home_style_region(G->style) != PLAN_REGION_NA || home_block(G) || home_lockup(G)) continue;
        const HomeRow *r = &g.hrow[ri];
        /* (emit_row's frame) */
        const float sx = G->tx * G->nz - G->tz * G->nx > 0.0f ? 1.0f : -1.0f;
        const double ox = G->ox + (double)G->u0 * G->tx, oz = G->oz + (double)G->u0 * G->tz;
        const double xc = sx * G->tx, xs = sx * G->tz;
        PmInstances inst = { 0 };
        Pm pm;
        pm_begin(&pm, NULL, &inst, PM_LOD1);
        HDress D;
        memset(&D, 0, sizeof(D));
        D.pm = &pm;
        D.sx = sx;
        home_shell_kit(G, r->dy, runs_no_face, NULL, NULL, &D);
        for (uint32_t i = 0; i < inst.n && n < max; ++i) {
            const float *x = inst.v[i].xf;
            if (inst.v[i].module != PMK_R_VALVE) continue;
            const double px = x[3], pz = x[11], dx = x[2], dz = x[10], dl = sqrt(dx * dx + dz * dz);
            HomeRunView *v = &out[n++];
            v->x = ox + xc * px - xs * pz;
            v->z = oz + xs * px + xc * pz;
            v->y = r->base + SIDEWALK_HEIGHT + x[7];
            v->nx = dl > 1e-6 ? (xc * dx - xs * dz) / dl : 0.0;
            v->nz = dl > 1e-6 ? (xs * dx + xc * dz) / dl : 0.0;
            v->fx = -G->nx; v->fz = -G->nz;
            v->style = (uint8_t)G->style;
            v->units = (uint8_t)G->nunit;
        }
        free(D.unit); free(D.leaf);
        pm_inst_free(&inst);
    }
    chunk_gen_free(&g);
    return n;
}

/* ---------------------------------------------------------------------------
 * What stands on the ground (collision, the grass)
 * ------------------------------------------------------------------------- */

/* A rectangle of the row's frame into the outlines. */
static int outline_rect(const HGraph *G, float x0, float z0, float x1, float z1, double (*v)[4][2], int n, int max) {
    if (n >= max || x1 - x0 < 0.02f || z1 - z0 < 0.02f) return n;
    const float q[4][2] = { { x0, z0 }, { x1, z0 }, { x1, z1 }, { x0, z1 } };
    for (int c = 0; c < 4; ++c) home_to_world(G, q[c][0], q[c][1], &v[n][c][0], &v[n][c][1]);
    return n + 1;
}

/* A main's ground storey as the walker meets it, unit by unit: a five-foot way's piers and the shop behind, pilotis'
 * columns, the party walls' fins and the core (HM5e1); a unit with neither, its slice whole. */
static int outline_main_walk(const HGraph *G, const HVol *m, double (*v)[4][2], int n, int max) {
    for (int u = 0; u < G->nunit; ++u) {
        const float sx0 = fmaxf(m->x0, G->unit[u].x0), sx1 = fminf(m->x1, G->unit[u].x1);
        if (sx1 - sx0 < 0.05f) continue;
        const HVol *p = NULL;
        for (int i = 0; i < G->nvol; ++i)
            if (G->vol[i].role == HV_PORCH && G->vol[i].unit == u && (G->vol[i].kind == HP_ARCADE || G->vol[i].kind == HP_PILOTIS)) p = &G->vol[i];
        if (!p) { n = outline_rect(G, sx0, m->z0, sx1, m->z1, v, n, max); continue; }
        n = outline_rect(G, sx0, p->z1, sx1, m->z1, v, n, max);
        if (p->kind == HP_ARCADE) {
            /* a row's end keeps its pier; a party line's is a column's core, the walk running on past it (HM5b2a) */
            for (int side = 0; side < 2; ++side) {
                double cx, cz0, cz1, half;
                if (home_arcade_core(G, u, side, &cx, &cz0, &cz1, &half))
                    n = side ? outline_rect(G, (float)(cx - half), (float)cz0, (float)cx, (float)cz1, v, n, max)
                             : outline_rect(G, (float)cx, (float)cz0, (float)(cx + half), (float)cz1, v, n, max);
                else n = side ? outline_rect(G, p->x1, m->z0, sx1, p->z1, v, n, max) : outline_rect(G, sx0, m->z0, p->x0, p->z1, v, n, max);
            }
            continue;
        }
        /* pilotis: the columns at the free corners and along the front, a fin down each party wall */
        const float c = PILOTIS_COL;
        const int freeW = p->x0 <= m->x0 + 0.05f, freeE = p->x1 >= m->x1 - 0.05f;
        const float fx0 = freeW ? p->x0 + c : p->x0 + 0.12f, fx1 = freeE ? p->x1 - c : p->x1 - 0.12f;
        if (freeW) { n = outline_rect(G, p->x0, p->z0, p->x0 + c, p->z0 + c, v, n, max); n = outline_rect(G, p->x0, p->z1 - c, p->x0 + c, p->z1, v, n, max); }
        else n = outline_rect(G, p->x0, p->z0, fx0, p->z1, v, n, max);
        if (freeE) { n = outline_rect(G, p->x1 - c, p->z0, p->x1, p->z0 + c, v, n, max); n = outline_rect(G, p->x1 - c, p->z1 - c, p->x1, p->z1, v, n, max); }
        else n = outline_rect(G, fx1, p->z0, p->x1, p->z1, v, n, max);
        const int nbay = (int)fmaxf(1.0f, ceilf((fx1 - fx0) / PILOTIS_SPAN));
        const float bw = (fx1 - fx0 - (float)(nbay - 1) * c) / (float)nbay;
        for (int k = 0; k + 1 < nbay; ++k) {
            const float a = fx0 + (float)(k + 1) * bw + (float)k * c;
            n = outline_rect(G, a, p->z0, a + c, p->z0 + c, v, n, max);
        }
    }
    return n;
}

/* HM8a: a block's (home_shell_block.c's solids where they meet the ground): its main whole, or a void deck's cores and
 * columns; its arms and B9's towers whole; S1's towers by their walls (the walker goes in at their open sides, the lobby
 * behind); B3's stair's and B4's first flights' feet */
static int block_outlines(const HGraph *G, double (*v)[4][2], int max, int walk) {
    const HBlock *b = &G->bk;
    const HVol *m = &G->vol[0];
    const float cw = home_block_core_w(b);
    int n = 0;
    for (int i = 0; i < G->nvol && n < max; ++i) {
        const HVol *vo = &G->vol[i];
        if (i == 0 && b->ground == BLKG_VOID) {
            for (int u = 0; u < G->nunit; ++u) n = outline_rect(G, b->cx[u] - 0.5f * cw, m->z0 + 1.2f, b->cx[u] + 0.5f * cw, m->z1 - 1.2f, v, n, max);
            const int nb = (int)floorf((m->x1 - m->x0) / b->bay + 1e-3f);
            for (int k = 0; k <= nb; k += 2) {
                const float x = k == nb ? m->x1 - 0.5f * BLK_COLUMN - 0.3f : fmaxf(m->x0 + 0.5f * BLK_COLUMN + 0.3f, m->x0 + (float)k * b->bay);
                int core = 0;
                for (int u = 0; u < G->nunit; ++u) core |= fabsf(x - b->cx[u]) < 0.5f * cw + 0.4f;
                if (core) continue;
                for (int f = 0; f < 2; ++f) {
                    const float z = f ? m->z1 - 0.9f : m->z0 + 0.9f, h = 0.5f * BLK_COLUMN;
                    n = outline_rect(G, x - h, z - h, x + h, z + h, v, n, max);
                }
            }
            continue;
        }
        /* HM9a2a: a facet's main its trapezoid (its mitres' run at its two faces) */
        if (i == 0 && b->facet && b->gateK && n + 1 < max) {   /* HM9a2b: a ring side either side of its gate */
            n = outline_rect(G, m->x0, m->z0, b->gateX0, m->z1, v, n, max);
            n = outline_rect(G, b->gateX1, m->z0, m->x1, m->z1, v, n, max);
            continue;
        }
        if (i == 0 && b->facet && n < max) {
            double a0, e0, a1, e1;
            home_block_run(G, m->z0, &a0, &e0);
            home_block_run(G, m->z1, &a1, &e1);
            const double q[4][2] = { { a0, m->z0 }, { e0, m->z0 }, { e1, m->z1 }, { a1, m->z1 } };
            for (int c = 0; c < 4; ++c) home_to_world(G, (float)q[c][0], (float)q[c][1], &v[n][c][0], &v[n][c][1]);
            n++;
            continue;
        }
        /* HM9b2: Genex's round shaft an octagon round it (three quads: the middle band, a trapezoid either side), its porch a box */
        if (vo->role == HV_WING && vo->kind == HWING_SERVICE && b->svcGenex && n + 3 < max) {
            const float xc = 0.5f * (vo->x0 + vo->x1), zc = 0.5f * (vo->z0 + vo->z1), r = 0.5f * (vo->x1 - vo->x0), a = 0.41421356f * r;
            const float Q[3][4][2] = { { { xc - a, zc - r }, { xc + a, zc - r }, { xc + a, zc + r }, { xc - a, zc + r } },
                                       { { xc - r, zc - a }, { xc - a, zc - r }, { xc - a, zc + r }, { xc - r, zc + a } },
                                       { { xc + a, zc - r }, { xc + r, zc - a }, { xc + r, zc + a }, { xc + a, zc + r } } };
            for (int k = 0; k < 3; ++k, ++n)
                for (int c = 0; c < 4; ++c) home_to_world(G, Q[k][c][0], Q[k][c][1], &v[n][c][0], &v[n][c][1]);
            const float pd = home_block_svc_porch(b, vo->z0);
            if (pd > 0.0f) n = outline_rect(G, xc - 0.5f * BLK_SVC_PORCH_W, vo->z0 - pd, xc + 0.5f * BLK_SVC_PORCH_W, zc, v, n, max);
            continue;
        }
        /* (S1's towers closed since HM8a's game test: their whole box) */
        n = outline_rect(G, vo->x0, vo->z0, vo->x1, vo->z1, v, n, max);
    }
    if (b->access == BLKA_LANDINGS) {
        const float wx = b->escEnd ? m->x1 : m->x0, out = 0.05f + 2.0f * b->escW + 0.12f, zc = 0.5f * (m->z0 + m->z1);
        const float run = 0.5f * (G->storeyH > b->groundH ? G->storeyH : b->groundH) / BLK_STAIR_PITCH;
        const float a = b->escEnd ? wx : wx - out, e = b->escEnd ? wx + out : wx;
        n = outline_rect(G, a, zc - 0.5f * run - BLK_LANDING, e, zc + 0.5f * run + BLK_LANDING, v, n, max);
    } else if (b->access == BLKA_DIAGONAL) {
        for (int u = 0; u < G->nunit; ++u) {
            float xs, xe;
            home_block_zigzag(G, u, &xs, &xe);
            /* (the first flight's lower half, in the lane against the wall: under its upper half the walker passes, and
             * under the outer lane's flights) */
            const float L = 0.5f * (xe - xs - BLK_LANDING);
            const float a = b->escEnd ? xs : xe - L, e = b->escEnd ? xs + L : xe;
            n = outline_rect(G, a, m->z0 - 0.05f - b->escW, e, m->z0 - 0.05f, v, n, max);
        }
    }
    /* HM8b3: its bin stores (whole) */
    for (int i = 0; i < G->nsite && n < max; ++i) {
        float R[HOME_THING_SOLIDS][4];
        const int nr = home_thing_solids(&G->site[i], R, HOME_THING_SOLIDS);
        for (int k = 0; k < nr; ++k) n = outline_rect(G, R[k][0], R[k][1], R[k][2], R[k][3], v, n, max);
    }
    return n;
}

int city_home_outlines(ChunkGen *g, int ri, double (*v)[4][2], int max, int walk) {
    const HGraph *G = chunk_gen_home(g, ri);
    if (G->empty) return 0;
    if (home_block(G)) return block_outlines(G, v, max, walk);   /* HM8a */
    int n = 0;
    for (int i = 0; i < G->nvol && n < max; ++i) {
        const HVol *vo = &G->vol[i];
        if (vo->y0 > 0.01f || (vo->role == HV_PORCH && vo->kind != HP_ENCLOSED)) continue;   /* canopies hang; open porches stand on posts */
        if (walk && vo->role <= HV_ROW) { n = outline_main_walk(G, vo, v, n, max); continue; }
        /* (HM10b2a: the triple-decker's drum round, not its square: a cross of two boxes, the corners cut where the round is) */
        if (vo->role == HV_WING && vo->kind == HWING_DRUM && G->style == HS_TRIPLEDECKER) {
            const float cx = 0.5f * (vo->x0 + vo->x1), cz = 0.5f * (vo->z0 + vo->z1), r = 0.5f * (vo->x1 - vo->x0), k = 0.72f * r;
            n = outline_rect(G, cx - k, cz - r, cx + k, cz + r, v, n, max);
            if (n < max) n = outline_rect(G, cx - r, cz - k, cx + r, cz + k, v, n, max);
            continue;
        }
        float q[6][2];
        if (hvol_outline(vo, q) != 4) continue;
        for (int c = 0; c < 4; ++c) home_to_world(G, q[c][0], q[c][1], &v[n][c][0], &v[n][c][1]);
        n++;
    }
    /* open porches' posts */
    for (int i = 0; i < G->nvol && n < max; ++i) {
        const HVol *p = &G->vol[i];
        if (p->role != HV_PORCH || (p->kind != HP_OPEN && p->kind != HP_LEAN && p->kind != HP_VERANDA)) continue;
        /* (HM5n2c: a triple-decker's porch stack's boxed columns where the shell stands them, clear of its stair) */
        float sx[3];
        const int stack = home_porch_stack(p), ns = stack ? home_stack_cols(G, p, sx) : 0;
        const int np = stack ? ns : p->kind == HP_VERANDA ? (int)fmaxf(2.0f, ceilf((p->x1 - p->x0) / 2.4f) + 1.0f) : 2;
        const float hw = stack && home_stack_concrete(G, p->unit) ? STACK_PIER : 0.08f;   /* (HM5n3b2: a concrete stack's piers) */
        for (int k = 0; k < np && n < max; ++k) {
            const float x = stack ? sx[k] : p->x0 + 0.1f + (p->x1 - p->x0 - 0.2f) * (float)k / (float)(np - 1), z = p->z0 + (stack ? STACK_COL_IN : 0.1f);
            const float C[4][2] = { { -hw, -hw }, { hw, -hw }, { hw, hw }, { -hw, hw } };
            for (int c = 0; c < 4; ++c) home_to_world(G, x + C[c][0], z + C[c][1], &v[n][c][0], &v[n][c][1]);
            n++;
        }
    }
    /* HM10b2b: the triple-decker's buttresses' feet (designs 4 and 6) */
    for (int u = 0; u < G->nunit && n < max; ++u) {
        HTdButt bt[2];
        const int nb = home_td_butts(G, u, bt);
        for (int i = 0; i < nb && n < max; ++i) n = outline_rect(G, bt[i].x0, bt[i].zf, bt[i].x1, bt[i].z1, v, n, max);
    }
    /* HM5c2: insertions standing on the ground (in a bay's place) */
    for (int i = 0; i < G->nins && n < max; ++i) {
        const HInsert *in = &G->ins[i];
        if (!home_insert_membered(in)) {
            /* (HM10b3b2: the colonial's arch: its piers, the entrance's glass at the back of its reveal (the door in it), its low
             * walls; the landing and steps walked up as a stoop's) */
            HColArch A5;
            if (home_col_arch(G, in, &A5)) {
                const float o = A5.sd, cx = A5.cx;
                n = outline_rect(G, cx - A5.fh, A5.zf, cx - A5.R, in->z, v, n, max);
                n = outline_rect(G, cx + A5.R, A5.zf, cx + A5.fh, in->z, v, n, max);
                n = outline_rect(G, cx - A5.R, A5.ze, cx + A5.R, in->z, v, n, max);
                const float wa = cx - o * (A5.fh + 0.05f), wb = cx - o * (A5.fh + 0.05f + COL5_WALL_W);
                n = outline_rect(G, fminf(wa, wb), A5.zf - COL5_WALL_PAST, fmaxf(wa, wb), in->z - COL5_WALL_IN, v, n, max);
                if (A5.eL > 0.0f) n = outline_rect(G, fminf(A5.ea, A5.ea + o * A5.eL), A5.ez0, fmaxf(A5.ea, A5.ea + o * A5.eL), A5.zf + 0.3f, v, n, max);
                continue;
            }
            /* (HM10b3b3: the pylons' feet, the low wall's two runs, the tower's front part before the front, its shaft and its
             * secondary tower past the end wall; the terrace and its steps walked up as a stoop's) */
            HColPylon P6;
            if (home_col_pylon(G, in, &P6)) {
                for (int s = 0; s < 2 && n < max; ++s)
                    n = outline_rect(G, P6.px[s] - COL6_PY_X0, P6.pz - COL6_PY_Z0, P6.px[s] + COL6_PY_X0, P6.pz + COL6_PY_Z0, v, n, max);
                if (n < max) n = outline_rect(G, fminf(P6.wa, P6.wb), P6.pz - 0.25f, fmaxf(P6.wa, P6.wb), P6.pz + 0.05f, v, n, max);
                if (n < max) n = outline_rect(G, fminf(P6.wc, P6.wd), P6.pz - 0.25f, fmaxf(P6.wc, P6.wd), P6.pz + 0.05f, v, n, max);
                if (n < max) n = outline_rect(G, fminf(P6.xi, P6.xs), P6.tzf, fmaxf(P6.xi, P6.xs), in->z, v, n, max);
                if (n < max) n = outline_rect(G, fminf(P6.xe, P6.xo), P6.zs, fmaxf(P6.xe, P6.xo), P6.tzb, v, n, max);
                if (n < max) n = outline_rect(G, fminf(P6.xe, P6.qx1), P6.qz0, fmaxf(P6.xe, P6.qx1), P6.qz1, v, n, max);
                continue;
            }
            if (in->s0 == 0) n = outline_rect(G, in->x0, in->z - in->depth, in->x1, in->z, v, n, max);
            continue;
        }
        /* HM5c2b: a frame's legs, a fin's or a strip's posts where they meet the ground (their footprints' boxes) */
        HMember M[HG_MAX_MEMBERS];
        const int nm = home_insert_members(G, in, M, HG_MAX_MEMBERS);
        for (int k = 0; k < nm && n < max; ++k) {
            const HMember *e = &M[k];
            float x0 = 1e9f, x1 = -1e9f, c0 = 1e9f, c1 = -1e9f;
            for (int q = 0; q < e->n; ++q) {
                x0 = fminf(x0, e->p[q][0]); x1 = fmaxf(x1, e->p[q][0]);
                c0 = fminf(c0, e->p[q][1]); c1 = fmaxf(c1, e->p[q][1]);
            }
            const float ya = e->axis == HMB_ELEV ? c0 : e->a0, d0 = e->axis == HMB_ELEV ? e->a0 : c0, d1 = e->axis == HMB_ELEV ? e->a1 : c1;
            if (ya > 0.3f) continue;
            if (e->axis == HMB_ELEV && c1 - c0 > 0.6f) {
                /* a raked leg: its foot only */
                float fx0 = 1e9f, fx1 = -1e9f;
                for (int q = 0; q < e->n; ++q) if (e->p[q][1] < c0 + 0.05f) { fx0 = fminf(fx0, e->p[q][0]); fx1 = fmaxf(fx1, e->p[q][0]); }
                x0 = fx0; x1 = fx1;
            }
            /* (along its wall: HM5c2c1's stairs stand against the back or a side too) */
            float px, pz, qx, qz;
            home_ins_point(in, x0, fmaxf(d0, 0.0f), &px, &pz);
            home_ins_point(in, x1, d1, &qx, &qz);
            n = outline_rect(G, fminf(px, qx), fminf(pz, qz), fmaxf(px, qx), fmaxf(pz, qz), v, n, max);
        }
    }
    /* HM5e3: the boundaries built (walls, kerbs and plinths), their piers, the gates' leaves (shut), China's gatehouses'
     * piers, the gate kiosk */
    if (G->bset.drawn) {
        for (int i = 0; i < G->nbound && n < max; ++i) {
            const HBound *b = &G->bound[i];
            if (!home_bound_drawn(G, b)) continue;
            float x0, z0, x1, z1;
            home_bound_rect(G, b, &x0, &z0, &x1, &z1);
            n = outline_rect(G, x0, z0, x1, z1, v, n, max);
        }
        HPier P[160];
        const int np = home_piers(G, P, 160);
        const float pw = 0.5f * G->bset.pierW;
        for (int k = 0; k < np; ++k) n = outline_rect(G, P[k].x - pw, P[k].z - pw, P[k].x + pw, P[k].z + pw, v, n, max);
        /* (HM7b1c: the gates' and doors' leaves are the walker's to open: city_home_gates, src/app/house_gates.c) */
        for (int i = 0; i < G->ngate; ++i) {
            const HGate *gt = &G->gate[i];
            if (gt->kind == HGK_OPEN || !gt->house) continue;
            const float a = gt->x - 0.5f * gt->w, b = gt->x + 0.5f * gt->w;
            n = outline_rect(G, a - 0.5f, -0.12f, a, BOUND_T + 0.3f, v, n, max);
            n = outline_rect(G, b, -0.12f, b + 0.5f, BOUND_T + 0.3f, v, n, max);
        }
        /* HM5n3a: an arched gateway's jambs (an open one's too) */
        for (int i = 0; i < G->ngate; ++i) {
            const HGate *gt = &G->gate[i];
            if (!gt->arch) continue;
            const float a = gt->x - 0.5f * gt->w, b = gt->x + 0.5f * gt->w;
            n = outline_rect(G, a - GATEWAY_JAMB, -0.08f, a, BOUND_T + 0.08f, v, n, max);
            n = outline_rect(G, b, -0.08f, b + GATEWAY_JAMB, BOUND_T + 0.08f, v, n, max);
        }
        /* (HM5n3a: a raised bed as a whole) */
        for (int i = 0; i < G->nsite; ++i)
            if (G->site[i].kind == HE_KIOSK || G->site[i].kind == HE_BED) n = outline_rect(G, G->site[i].x0, G->site[i].z0, G->site[i].x1, G->site[i].z1, v, n, max);
    }
    /* HM7b2: the yards' sheds, stores and things (whole), the lean-tos', lines' and dryers' posts */
    for (int i = 0; i < G->nsite && n < max; ++i) {
        float R[HOME_THING_SOLIDS][4];
        const int nr = home_thing_solids(&G->site[i], R, HOME_THING_SOLIDS);
        for (int k = 0; k < nr; ++k) n = outline_rect(G, R[k][0], R[k][1], R[k][2], R[k][3], v, n, max);
    }
    return n;
}

/* ---------------------------------------------------------------------------
 * HM7b1c: the gates that open
 * ------------------------------------------------------------------------- */

#define GATE_STEP   (5.0f * 3.14159265f / 180.0f)   /* the swing tried every 5 degrees */
#define GATE_FULL   (90.0f * 3.14159265f / 180.0f)
#define GATE_FROM   0.3f                             /* the leaf's first 0.3 m by its pier or post left out */
#define GATE_MARGIN 0.005f
#define GATE_OUT_BELOW (60.0f * 3.14159265f / 180.0f)   /* a leaf that opens in less than this tries opening out */
#define GATE_TIP    0.06f                            /* ...and its last 6 cm, shut against (or 1 cm into) its far jamb, which it
                                                        swings away from */

/* How far point (x, z) lies outside a quad (an outline, either winding; negative inside): the distance to its nearest edge */
static double quad_out(const double q[4][2], double x, double z) {
    double area = 0.0, best = 1e30;
    for (int c = 0; c < 4; ++c) area += q[c][0] * q[(c + 1) & 3][1] - q[(c + 1) & 3][0] * q[c][1];
    int inside = fabs(area) > 1e-9;
    for (int c = 0; c < 4; ++c) {
        const double ax = q[c][0], az = q[c][1], ex = q[(c + 1) & 3][0] - ax, ez = q[(c + 1) & 3][1] - az, l2 = ex * ex + ez * ez;
        double t = l2 > 1e-18 ? ((x - ax) * ex + (z - az) * ez) / l2 : 0.0;
        t = t < 0.0 ? 0.0 : t > 1.0 ? 1.0 : t;
        const double dx = x - (ax + t * ex), dz = z - (az + t * ez);
        best = fmin(best, sqrt(dx * dx + dz * dz));
        if ((area > 0.0 ? 1.0 : -1.0) * (ex * (z - az) - ez * (x - ax)) < 0.0) inside = 0;
    }
    return inside ? -best : best;
}

float city_gate_clearance(const GateLeaf *l, const double (*v)[4][2], int nv, const double (*post)[3], int npost) {
    if (l->slide[0] != 0.0f || l->slide[1] != 0.0f) return 0.0f;
    const float sg = l->angle >= 0.0f ? 1.0f : -1.0f;
    float best = 0.0f;
    for (float t = GATE_STEP; t <= GATE_FULL + 1e-4f; t += GATE_STEP) {
        float dx, dz;
        gate_turn(sg * t, l->a[0], l->a[1], &dx, &dz);
        int hit = 0;
        const float tip = l->len - GATE_TIP;
        for (float s = GATE_FROM; s <= tip + 1e-4f && !hit; s = s + 0.1f > tip && s < tip ? tip : s + 0.1f) {
            const double x = l->h[0] + dx * s, z = l->h[1] + dz * s;
            for (int k = 0; k < nv && !hit; ++k) hit = quad_out(v[k], x, z) < GATE_LEAF_HALF + GATE_MARGIN;
            for (int k = 0; k < npost && !hit; ++k) {
                const double px = x - post[k][0], pz = z - post[k][1];
                hit = px * px + pz * pz < (post[k][2] + GATE_LEAF_HALF + GATE_MARGIN) * (post[k][2] + GATE_LEAF_HALF + GATE_MARGIN);
            }
        }
        if (hit) break;
        best = t;
    }
    return sg * best;
}

uint32_t city_gate_key(uint32_t seed, uint32_t tag) { const uint32_t k = hash_combine(seed, 0x6A7E0000u | tag); return k ? k : 1u; }

int city_home_gates(ChunkGen *g, int ri, HouseGate *out, int max) {
    const HGraph *G = chunk_gen_home(g, ri);
    if (G->empty || !G->bset.drawn) return 0;
    const HomeRow *r = &g->hrow[ri];
    HLeaf L[2 * HG_MAX_GATE + HG_MAX_BGATE];
    const int nl = home_gate_leaves(G, L, 2 * HG_MAX_GATE + HG_MAX_BGATE);
    if (!nl) return 0;
    double (*v)[4][2] = (double (*)[4][2])malloc(sizeof(double[4][2]) * 512);
    if (!v) fatal("out of memory opening gates");
    const int nv = city_home_outlines(g, ri, v, 512, 1);
    int n = 0;
    for (int i = 0; i < nl; ++i) {
        const HLeaf *l = &L[i];
        /* a pair's second leaf joins its first's gate */
        const int pair = l->kind == HLK_FRONT && i > 0 && L[i - 1].kind == HLK_FRONT && L[i - 1].gate == l->gate && n > 0;
        HouseGate *gt = pair ? &out[n - 1] : n < max ? &out[n++] : NULL;
        if (!gt) break;
        const int u = l->unit >= 0 && l->unit < G->nunit ? l->unit : 0;
        if (!pair) {
            memset(gt, 0, sizeof(*gt));
            gt->key = city_gate_key(G->unit[u].seed, l->tag);
            gt->kind = l->kind == HLK_FRONT ? HGW_FRONT : l->kind == HLK_REAR ? HGW_REAR : HGW_PASSAGE;
            gt->region = (uint8_t)G->region; gt->style = (uint8_t)G->style;
            gt->y = r->base + r->dy[u] + SIDEWALK_HEIGHT + l->y;
            gt->height = l->h;
        }
        if (gt->nleaf >= GATE_MAX_LEAVES) continue;
        GateLeaf *f = &gt->leaf[gt->nleaf++];
        memset(f, 0, sizeof(*f));
        double hx, hz, ex, ez, ox, oz;
        home_to_world(G, l->x, l->z, &hx, &hz);
        home_to_world(G, l->x + (float)l->dir, l->z, &ex, &ez);
        home_to_world(G, l->x, l->z + (l->open ? (float)l->open : 1.0f), &ox, &oz);
        f->h[0] = hx; f->h[1] = hz;
        f->a[0] = (float)(ex - hx); f->a[1] = (float)(ez - hz);
        f->len = l->len;
        if (l->slide) {
            double sx, sz;
            home_to_world(G, l->x + (float)l->slide, l->z, &sx, &sz);
            const float d = l->len - 0.05f;   /* (home_bound.c SLIDE_LAP: it clears the gap, lapping the wall still) */
            f->slide[0] = (float)(sx - hx) * d; f->slide[1] = (float)(sz - hz) * d;
            continue;
        }
        /* (the street's lamps and poles near: a leaf that swings out to the pavement keeps off them) */
        double post[32][3];
        int np = 0;
        for (int k = 0; k < g->nl && np < 32; ++k)
            if (fabs(g->lamp[k].x - hx) < 4.0 && fabs(g->lamp[k].z - hz) < 4.0) { post[np][0] = g->lamp[k].x; post[np][1] = g->lamp[k].z; post[np++][2] = 0.15; }
        f->angle = gate_sign(f->a[0], f->a[1], (float)(ox - hx), (float)(oz - hz)) * GATE_FULL;
        const float in = city_gate_clearance(f, (const double (*)[4][2])v, nv, (const double (*)[3])post, np);
        /* boxed in (a bay, a bed, a neighbour's pier): it opens out instead where that lets it open further */
        if (fabsf(in) < GATE_OUT_BELOW) {
            f->angle = -f->angle;
            const float out = city_gate_clearance(f, (const double (*)[4][2])v, nv, (const double (*)[3])post, np);
            f->angle = fabsf(out) > fabsf(in) ? out : in;
        } else f->angle = in;
    }
    free(v);
    return n;
}

/* The gates' leaves of row ri's dressed kit (its records from k0 on; leaf tags by tag, one a record) into m's leaves,
 * chunk-local, as city_home_gates opens them */
static void row_leaves(Mesh *m, ChunkGen *g, int ri, uint32_t k0, const uint16_t *tag) {
    HouseGate gates[2 * HG_MAX_GATE + HG_MAX_BGATE];
    const int ng = city_home_gates(g, ri, gates, 2 * HG_MAX_GATE + HG_MAX_BGATE);
    if (!ng) return;
    const HGraph *G = chunk_gen_home(g, ri);
    HLeaf L[2 * HG_MAX_GATE + HG_MAX_BGATE];
    const int nl = home_gate_leaves(G, L, 2 * HG_MAX_GATE + HG_MAX_BGATE);
    for (uint32_t i = k0; i < m->nkit;) {
        const uint16_t t = tag[i - k0];
        uint32_t j = i + 1;
        while (j < m->nkit && tag[j - k0] == t) j++;
        if (t) {
            /* its leaf, its gate (the gates list the leaves in home_gate_leaves' order) */
            int li = -1;
            for (int k = 0; k < nl; ++k) if (L[k].tag == t) { li = k; break; }
            int gi = -1, fi = 0;
            for (int k = 0, at = 0; k < ng && gi < 0; ++k)
                for (int f = 0; f < gates[k].nleaf; ++f, ++at) if (at == li) { gi = k; fi = f; break; }
            if (gi >= 0) {
                if (m->nleaf == m->capleaf) {
                    m->capleaf = m->capleaf ? m->capleaf * 2 : 64;
                    m->leaf = (KitLeaf *)realloc(m->leaf, sizeof(KitLeaf) * m->capleaf);
                    if (!m->leaf) fatal("out of memory hanging gates");
                }
                const GateLeaf *f = &gates[gi].leaf[fi];
                KitLeaf *k = &m->leaf[m->nleaf++];
                k->key = gates[gi].key; k->first = i; k->n = j - i;
                k->h[0] = (float)(f->h[0] - m->ox); k->h[1] = (float)(f->h[1] - m->oz);
                k->angle = f->angle; k->slide[0] = f->slide[0]; k->slide[1] = f->slide[1];
            }
        }
        i = j;
    }
}
