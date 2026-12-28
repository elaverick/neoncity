/* Explorable interiors, EI0 (~/.claude/plans/explorable-interiors.md): the office towers whose upper floors carry
 * interior impostors, found from the city's own plan, so the harness (city_test --tower) and the game (--interior)
 * stand on the same floors the facade shader draws. */
#include "city_internal.h"
#include "hash.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

_Static_assert(CITY_TOWER_PV == BG_MAX_PV, "a tower's outline is a section's");

static void tower_fill(CityTower *t, const Building *b, const BGraph *g, int si) {
    const BSection *s = &g->sec[si];
    memset(t, 0, sizeof(*t));
    t->seed = g->seed;
    t->archetype = g->archetype;
    t->section = si;
    t->plant = s->plant & 15;
    t->core = s->core; t->upper = s->upper; t->change = s->change;
    if (s->change) { bsec_change_site(g, bsec_lifts(g, si), &t->site); t->bay = bgen_bay_width(g->seed, g->fine); }
    const BBank *q[BL_MAX_BANK];
    for (int k = 0, n = bsec_banks(g, si, q, BL_MAX_BANK); k < n && t->nbank < CITY_TOWER_BANKS; ++k) {
        if (q[k]->hi <= q[k]->lo) continue;
        t->bankLo[t->nbank] = (int16_t)q[k]->lo;
        t->hall[t->nbank++] = (uint8_t)bsec_hall_code(g, si, q[k]->lo);
    }
    t->win = s->win; t->palette = s->palette; t->fine = g->fine;
    t->ox = b->ox; t->oz = b->oz; t->c = b->c; t->s = b->s;
    t->base = building_base(b);
    t->floorH = city_floor_height(g->seed);   /* the shader's facadeFloorH, not the graph's own */
    t->groundH = city_ground_height(g->seed) * (g->groundMode == GF_DOUBLE ? 2.0f : 1.0f);
    t->y0 = s->y0; t->y1 = s->y1;
    /* floors whose slab and ceiling lie in the section, give or take half a metre */
    const float first = G0 + t->groundH;
    t->floor0 = (int)ceilf((s->y0 - 0.5f - first) / t->floorH);
    if (t->floor0 < 0) t->floor0 = 0;
    t->floor1 = (int)floorf((s->y1 + 0.5f - first) / t->floorH);
    if (t->floor1 < t->floor0) t->floor1 = t->floor0;
    t->n = s->foot.outer.n;
    for (int k = 0; k < t->n; ++k) {
        t->x[k] = s->foot.outer.x[k];
        t->z[k] = s->foot.outer.z[k];
        t->plate[k] = bfoot_depth_across(&s->foot, &s->foot.outer, k);
    }
    t->nhole = s->foot.hole.n;
    for (int k = 0; k < t->nhole; ++k) {
        t->hx[k] = s->foot.hole.x[k];
        t->hz[k] = s->foot.hole.z[k];
    }
}

int city_towers(double x, double z, double r, CityTower *out, int max) {
    int n = 0;
    const int cx0 = (int)floor((x - r) / CHUNK_SIZE), cx1 = (int)floor((x + r) / CHUNK_SIZE);
    const int cz0 = (int)floor((z - r) / CHUNK_SIZE), cz1 = (int)floor((z + r) / CHUNK_SIZE);
    for (int cz = cz0; cz <= cz1; ++cz)
        for (int cx = cx0; cx <= cx1; ++cx) {
            ChunkGen g;
            chunk_gen_init(&g, cx, cz, 25.0, 0.0, 0.0);
            for (int i = 0; i < g.nb; ++i) {
                const Building *b = &g.bld[i];
                if (!chunk_gen_owns(&g, b->ox, b->oz)) continue;
                if ((b->ox - x) * (b->ox - x) + (b->oz - z) * (b->oz - z) > r * r) continue;
                const BGraph *bg = chunk_gen_graph(&g, i);
                for (int si = 0; si < bg->nsec; ++si) {
                    if (!open_plan_section(bg, &bg->sec[si])) continue;
                    if (n < max) tower_fill(&out[n], b, bg, si);
                    n++;
                }
            }
            chunk_gen_free(&g);
        }
    return n;
}

int city_change_towers(int cx, int cz, CityTower *out, int max) {
    int n = 0;
    ChunkGen g;
    chunk_gen_init(&g, cx, cz, 25.0, 0.0, 0.0);
    for (int i = 0; i < g.nb; ++i) {
        const Building *b = &g.bld[i];
        if (!chunk_gen_owns(&g, b->ox, b->oz)) continue;
        const BGraph *bg = chunk_gen_graph(&g, i);
        for (int si = 0; si < bg->nsec; ++si)
            if (bg->sec[si].change && n < max && open_plan_section(bg, &bg->sec[si])) tower_fill(&out[n++], b, bg, si);
    }
    chunk_gen_free(&g);
    return n;
}

/* (x, z) in t's frame */
static void to_frame(const CityTower *t, double x, double z, float *lx, float *lz) {
    const double dx = x - t->ox, dz = z - t->oz;
    *lx = (float)(t->c * dx + t->s * dz);
    *lz = (float)(-t->s * dx + t->c * dz);
}

static int inside(const CityTower *t, float x, float z) {
    int in = 0;
    for (int i = 0, j = t->n - 1; i < t->n; j = i++)
        if ((t->z[i] > z) != (t->z[j] > z) && x < t->x[j] + (t->x[i] - t->x[j]) * (z - t->z[j]) / (t->z[i] - t->z[j])) in = !in;
    return in;
}

int city_tower_at(double x, double z, int floor, CityTower *out) {
    enum { MAX = 256 };   /* sections of buildings centred within 90 m: a downtown holds ~60 */
    CityTower *all = (CityTower *)malloc(sizeof(CityTower) * MAX);
    if (!all) return 0;
    int n = city_towers(x, z, 90.0, all, MAX), found = 0;
    if (n > MAX) n = MAX;
    for (int i = 0; i < n; ++i) {
        float lx, lz;
        to_frame(&all[i], x, z, &lx, &lz);
        if (!inside(&all[i], lx, lz)) continue;
        if (floor >= all[i].floor0 && floor < all[i].floor1) { *out = all[i]; found = 2; break; }
        if (!found) { *out = all[i]; found = 1; }
    }
    free(all);
    return found != 0;
}

float city_tower_floor_y(const CityTower *t, int k) {
    return t->base + G0 + t->groundH + (float)k * t->floorH;
}

int city_tower_impostor_floor(const CityTower *t, int k, float share) {
    if (k < t->floor0 || k >= t->floor1) return 0;
    const int every = 6 + 3 * t->plant;   /* a plant floor (bsec_plant_floor) is no office, nor is the change */
    if ((t->plant > 0 && k > 0 && k % every == every - 1) || (t->change && k == t->change - 1) || city_tower_changes_at(t, k)) return 0;
    return hash_float(hash3i(t->seed ^ 0x1A7Eu, t->section, k, 0)) < share;
}

/* Face k's inward normal (the generator's winding: bfoot_depth_across) and its unit direction. */
static void face_dirs(const CityTower *t, int k, float *nx, float *nz, float *ex, float *ez) {
    const int j = (k + 1) % t->n;
    float dx = t->x[j] - t->x[k], dz = t->z[j] - t->z[k], len = sqrtf(dx * dx + dz * dz);
    if (len < 1e-4f) len = 1e-4f;
    *ex = dx / len; *ez = dz / len;
    *nx = *ez; *nz = -*ex;
}

/* Vertex j turns towards the building (a corner with glass on both its faces). */
static int convex(const CityTower *t, int j) {
    float na, nza, ea, eza, nb, nzb, eb, ezb;
    face_dirs(t, (j + t->n - 1) % t->n, &na, &nza, &ea, &eza);
    face_dirs(t, j, &nb, &nzb, &eb, &ezb);
    return eb * na + ezb * nza > 0.2f;
}

int city_tower_corners(const CityTower *t) {
    int n = 0;
    for (int j = 0; j < t->n; ++j) n += convex(t, j);
    return n;
}

int city_tower_view(const CityTower *t, int k, int corner, int face, float out, double cam[5]) {
    float px, pz, dx, dz;
    if (face >= 0) {
        if (face >= t->n || out <= 0.0f) return 0;
        float nx, nz, ex, ez;
        face_dirs(t, face, &nx, &nz, &ex, &ez);
        const int j = (face + 1) % t->n;
        px = 0.5f * (t->x[face] + t->x[j]) - nx * out;
        pz = 0.5f * (t->z[face] + t->z[j]) - nz * out;
        dx = nx; dz = nz;
    } else {
        int j = -1;
        for (int i = 0, c = 0; i < t->n && j < 0; ++i)
            if (convex(t, i) && c++ == corner) j = i;
        if (j < 0) return 0;
        float na, nza, nb, nzb, e0, e1;
        face_dirs(t, (j + t->n - 1) % t->n, &na, &nza, &e0, &e1);
        face_dirs(t, j, &nb, &nzb, &e0, &e1);
        float bx = na + nb, bz = nza + nzb, bl = sqrtf(bx * bx + bz * bz);   /* in along the bisector */
        if (bl < 1e-4f) return 0;
        if (out <= 0.0f) {   /* 3 m in from each face (the sum of the two inward normals, for a right angle): clear of the corner's pier */
            px = t->x[j] + 3.0f * bx; pz = t->z[j] + 3.0f * bz;
            dx = -bx / bl; dz = -bz / bl;
        } else {
            px = t->x[j] - bx / bl * out; pz = t->z[j] - bz / bl * out;
            dx = bx / bl; dz = bz / bl;
        }
    }
    /* to the world */
    cam[0] = t->ox + t->c * px - t->s * pz;
    cam[1] = t->oz + t->s * px + t->c * pz;
    const double wx = t->c * dx - t->s * dz, wz = t->s * dx + t->c * dz;
    cam[2] = atan2(wx, -wz) * 57.29577951;
    cam[3] = out > 0.0f ? 0.0 : -6.0;   /* from inside, a little down: the streets and roofs below */
    cam[4] = city_tower_floor_y(t, k) + 1.7;
    return 1;
}

int city_tower_hall(const CityTower *t, int k) {
    int i = 0;
    while (i + 1 < t->nbank && k >= t->bankLo[i + 1]) i++;
    return t->nbank ? t->hall[i] : 0;
}
int city_tower_core(const CityTower *t, int k) { return t->change && k >= t->change ? t->upper : t->core; }
int city_tower_changes_at(const CityTower *t, int k) { return t->change && k >= t->change && k < t->change + CHANGE_STOREYS; }

/* ------------------------------------------------------------- visits (EI2) --- */

const char *const CITY_VISIT_NAMES[CV_COUNT] = { "can be visited", "no lobby", "no core", "no lift could be brought to it", "the lobby has a core of its own", "the lobby has no room for its lifts", "no impostor floor" };

static int section_stands_on(const BGraph *g, int i, int j) {
    for (int k = 0; k < g->sec[i].nbelow; ++k)
        if (g->sec[i].below[k] == j || section_stands_on(g, g->sec[i].below[k], j)) return 1;
    return 0;
}

static struct CityBank city_bank(const BBank *q) {
    struct CityBank o;
    memset(&o, 0, sizeof(o));
    o.bank = q->nth; o.lo = q->lo; o.hi = q->hi; o.from = q->from; o.to = q->to; o.lifts = q->hall.lifts; o.nx = q->hall.nx; o.nz = q->hall.nz;
    for (int l = 0; l < o.lifts; ++l) { o.lx[l] = q->hall.x[l]; o.lz[l] = q->hall.z[l]; }
    return o;
}

/* Section si's visit, L its building's lobby (planned here the first time it is wanted: L->nx 0 until then). */
static void visit_fill(CityVisit *v, const Building *b, const BGraph *g, int si, float share, ILayout *L) {
    int sec[4];
    BCore C;
    const BBank *q[BL_MAX_BANK], *up = NULL;
    memset(v, 0, sizeof(*v));
    tower_fill(&v->t, b, g, si);
    const uint32_t place = hash2i((uint32_t)si, (int32_t)floor(b->ox * 4.0), (int32_t)floor(b->oz * 4.0));
    v->id = (uint64_t)g->seed << 32 | place;
    v->why = CV_NO_LOBBY;
    if (!interior_sections(g, sec, 4) || !section_stands_on(g, si, sec[0])) return;
    v->lobby = sec[0];
    v->why = CV_NO_CORE;
    if (!bsec_core(g, si, &C)) return;
    v->why = CV_NO_LIFT;
    const int nq = bsec_banks(g, si, q, BL_MAX_BANK);
    if (!nq) return;
    const BLifts *T = bsec_lifts_to(g, si);
    for (int i = 0; i < nq && T->change != BL_NOWHERE; ++i) if (q[i]->from == T->change || q[i]->to == T->change) v->change = T->change;
    for (int k = 0; k < T->nbank && v->change; ++k) if (T->bank[k].to == v->change) up = &T->bank[k];
    if (v->change) tower_fill(&v->via, b, g, T->main);
    if (!L->nx) interior_plan(b, g, sec[0], 0, L, NULL);
    v->why = CV_LOBBY_CORE;
    if (!L->planned || !L->ok) return;
    unsigned in = 0;
    int core = 0;
    for (int k = 0; k < L->ncore; ++k)
        for (int l = 0; L->core[k].section >= 0 && l < L->core[k].shown; ++l) {
            core = 1;
            const int first = up && L->core[k].sec[l] == up->sec && L->core[k].bank[l] == up->nth;
            if (first) v->up = city_bank(up);
            if (L->core[k].sec[l] == si) in |= 1u << L->core[k].bank[l]; else if (!first) continue;
            v->gated = v->gated || L->core[k].gated;
        }
    if (core) v->why = CV_NO_ROOM;
    for (int i = 0; i < nq && v->nbank < CITY_TOWER_BANKS; ++i)
        if (q[i]->from == BL_LOBBY ? in >> i & 1u : v->up.lifts > 0) v->bank[v->nbank++] = city_bank(q[i]);
    if (!v->nbank) return;
    v->lobbyY = L->floorY;
    interior_to_local(L, L->gx0 + ((float)(L->routeStart % L->nx) + 0.5f) * IN_CELL, L->gz0 + ((float)(L->routeStart / L->nx) + 0.5f) * IN_CELL, &v->inX, &v->inZ);
    /* a podium atrium's void takes the middle out of the floors right over the lobby */
    const float clear = L->atrium.mode == IA_PODIUM ? L->atrium.topY : 0.0f;
    for (int f = v->t.floor0; f < v->t.floor1 && v->nfloor < CITY_VISIT_FLOORS; ++f)
        if (G0 + v->t.groundH + (float)f * v->t.floorH > clear - 0.1f && city_tower_impostor_floor(&v->t, f, share)) {
            if (city_visit_bank(v, f)) v->floor[v->nfloor++] = (int16_t)f; else v->shut++;
        }
    v->why = v->nfloor ? CV_OK : CV_NO_FLOOR;
}

const struct CityBank *city_visit_bank(const CityVisit *v, int f) {
    for (int k = 0; k < v->nbank; ++k) if (f >= v->bank[k].lo && f < v->bank[k].hi) return &v->bank[k];
    return NULL;
}

const struct CityBank *city_visit_first(const CityVisit *v, int f) {
    const struct CityBank *b = city_visit_bank(v, f);
    return b && b->from == BL_LOBBY ? b : (b || (v->change && f == v->change)) && v->up.lifts ? &v->up : NULL;
}

/* The building at (ox, oz): of section `section` of seed `seed`, or (section < 0) of all its sections with lifts. */
static int visits(double ox, double oz, uint32_t seed, int section, float share, CityVisit *out, int max) {
    ChunkGen g;
    ILayout *L = (ILayout *)malloc(sizeof(ILayout));
    int n = 0;
    if (!L) fatal("out of memory planning a lobby");
    L->nx = 0;
    chunk_gen_init(&g, (int)floor(ox / CHUNK_SIZE), (int)floor(oz / CHUNK_SIZE), 25.0, 0.0, 0.0);
    for (int i = 0; i < g.nb && !n; ++i) {
        const Building *b = &g.bld[i];
        if (b->ox != ox || b->oz != oz) continue;
        const BGraph *bg = chunk_gen_graph(&g, i);
        const BBank *q[1];
        if (section >= 0) {
            if (bg->seed == seed && section < bg->nsec) visit_fill(&out[n++], b, bg, section, share, L);
            continue;
        }
        for (uint32_t done = 0; n < max; ) {   /* (BG_MAX_SECT of them) */
            int best = -1;
            for (int k = 0; k < bg->nsec; ++k)
                if (!(done >> k & 1u) && bsec_banks(bg, k, q, 1) && (best < 0 || bg->sec[k].y1 - bg->sec[k].y0 > bg->sec[best].y1 - bg->sec[best].y0)) best = k;
            if (best < 0) break;
            done |= 1u << best;
            visit_fill(&out[n++], b, bg, best, share, L);
        }
    }
    chunk_gen_free(&g);
    free(L);
    return n;
}

int city_visit(const CityTower *t, float share, CityVisit *out) { return visits(t->ox, t->oz, t->seed, t->section, share, out, 1); }
int city_visits(double ox, double oz, float share, CityVisit *out, int max) { return visits(ox, oz, 0, -1, share, out, max); }

int city_visit_at(double x, double z, int floor_, float share, CityVisit *out) {
    enum { MAX = 256 };
    CityTower *all = (CityTower *)malloc(sizeof(CityTower) * MAX);
    if (!all) return 0;
    int n = city_towers(x, z, 90.0, all, MAX), best = -1, has = 0;
    if (n > MAX) n = MAX;
    for (int i = 0; i < n; ++i) {
        float lx, lz;
        to_frame(&all[i], x, z, &lx, &lz);
        const int have = floor_ >= all[i].floor0 && floor_ < all[i].floor1;
        if (inside(&all[i], lx, lz) && (best < 0 || have > has || (have == has && all[i].y1 - all[i].y0 > all[best].y1 - all[best].y0))) { best = i; has = have; }
    }
    const int found = best >= 0 && city_visit(&all[best], share, out);
    free(all);
    return found;
}

void city_visit_lifts_view(const CityVisit *v, const struct CityBank *k, float back, double cam[5]) {
    const CityTower *t = &v->t;
    const float mx = 0.5f * (k->lx[0] + k->lx[k->lifts - 1]), mz = 0.5f * (k->lz[0] + k->lz[k->lifts - 1]);
    const float x = back > 0.0f ? mx + k->nx * back : v->inX, z = back > 0.0f ? mz + k->nz * back : v->inZ, dx = mx - x, dz = mz - z;
    cam[0] = t->ox + t->c * x - t->s * z;
    cam[1] = t->oz + t->s * x + t->c * z;
    cam[2] = atan2(t->c * dx - t->s * dz, -(t->s * dx + t->c * dz)) * 57.29577951;
    cam[3] = 0.0;
    cam[4] = t->base + v->lobbyY + 1.7;
}
