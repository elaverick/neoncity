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
    t->core = s->core;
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
    const int every = 6 + 3 * t->plant;   /* a plant floor (the shader's plantCode) is no office */
    if (t->plant > 0 && k > 0 && k % every == every - 1) return 0;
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
