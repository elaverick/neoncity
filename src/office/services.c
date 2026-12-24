#include "floor_gen.h"
#include "office_finish.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* What an office floor has overhead (floor_gen.h): the lighting trunking the planner routed, as boxes, for the bakes
 * (floor_scene.c) and the game (floor_build.c) alike; the heights the services share; and how far the plants reach.
 *
 * Up from the ceiling line: the lights' panels, and between their rows the cable tray and the sprinkler pipes, 2 to 8 cm over it;
 * the trunking, 10 to 16.5, which passes over the tray that feeds it; the ducts, from 18.5 to just short of the slab. A lower slab
 * leaves the ducts flatter. */

static float minf_(float a, float b) { return a < b ? a : b; }
static float maxf_(float a, float b) { return a > b ? a : b; }

#define TRUNK_LOW  0.100f
#define TRUNK_TOP  0.165f
#define TRUNK_HALF 0.0325f

float floor_line(float ceil) { return ceil * (float)FINISH_HEIGHT; }
float floor_trunk_y(float ceil) { return floor_line(ceil) + TRUNK_LOW; }
float floor_duct_top(float ceil) { return ceil - 0.03f; }
float floor_room_top(const FloorPlan *P) { return minf_(minf_(2.7f, P->ceil - 0.2f), floor_line(P->ceil) - 0.05f); }

typedef struct Out { FloorFix *f; int n, max; } Out;
static void add(Out *o, int kind, float x0, float y0, float z0, float x1, float y1, float z1) {
    if (o->n >= o->max) return;
    FloorFix *f = &o->f[o->n++];
    f->kind = kind;
    f->x0 = minf_(x0, x1); f->x1 = maxf_(x0, x1);
    f->y0 = y0; f->y1 = y1;
    f->z0 = minf_(z0, z1); f->z1 = maxf_(z0, z1);
}

static bool along_z(const FloorRun *r) { return fabsf(r->z1 - r->z0) > fabsf(r->x1 - r->x0); }
/* Do two runs meet (to a centimetre)? *x, *z: where. */
static bool meet(const FloorRun *a, const FloorRun *b, float *x, float *z) {
    const float e = 0.01f, x0 = maxf_(minf_(a->x0, a->x1), minf_(b->x0, b->x1)), x1 = minf_(maxf_(a->x0, a->x1), maxf_(b->x0, b->x1));
    const float z0 = maxf_(minf_(a->z0, a->z1), minf_(b->z0, b->z1)), z1 = minf_(maxf_(a->z0, a->z1), maxf_(b->z0, b->z1));
    if (x0 > x1 + e || z0 > z1 + e) return false;
    *x = 0.5f * (x0 + x1); *z = 0.5f * (z0 + z1);
    return true;
}

int floor_fixings(const FloorPlan *P, float c, FloorFix *out, int max) {
    Out o = { out, 0, max };
    const float y0 = floor_line(c) + TRUNK_LOW, y1 = floor_line(c) + TRUNK_TOP, h = TRUNK_HALF;
    for (int i = 0; i < P->nrun; ++i) {
        const FloorRun *r = &P->run[i];
        const bool v = along_z(r);
        const float a0 = v ? minf_(r->z0, r->z1) : minf_(r->x0, r->x1), a1 = v ? maxf_(r->z0, r->z1) : maxf_(r->x0, r->x1), at = v ? r->x0 : r->z0;
        /* s from a0 to a1 along it, w either side */
#define ALONG(K, S0, Y0, W, S1, Y1) do { if (v) add(&o, (K), at - (W), (Y0), (S0), at + (W), (Y1), (S1)); else add(&o, (K), (S0), (Y0), at - (W), (S1), (Y1), at + (W)); } while (0)
        ALONG(FX_TRUNK, a0, y0, h, a1, y1);
        /* its lengths' couplers, and the rods it hangs by, where they fall whatever tile they are in */
        for (float s = 3.0f * ceilf((a0 + 0.2f) / 3.0f); s < a1 - 0.2f; s += 3.0f) ALONG(FX_COUPLER, s - 0.05f, y0 - 0.004f, h + 0.005f, s + 0.05f, y1 + 0.004f);
        if (a1 - a0 < 1.0f) { ALONG(FX_ROD, 0.5f * (a0 + a1) - 0.004f, y1, 0.004f, 0.5f * (a0 + a1) + 0.004f, c); continue; }
        for (float s = 0.35f + 1.5f * ceilf((a0 - 0.25f) / 1.5f); s < a1 - 0.05f; s += 1.5f) ALONG(FX_ROD, s - 0.004f, y1, 0.004f, s + 0.004f, c);
#undef ALONG
    }
    /* a box where two meet */
    for (int i = 0; i < P->nrun; ++i)
        for (int j = i + 1; j < P->nrun; ++j) {
            float x, z;
            if (along_z(&P->run[i]) == along_z(&P->run[j]) || !meet(&P->run[i], &P->run[j], &x, &z)) continue;
            add(&o, FX_COUPLER, x - 0.055f, y0 - 0.008f, z - 0.055f, x + 0.055f, y1 + 0.008f, z + 0.055f);
        }
    return o.n;
}

/* ------------------------------------------------------------------ checks --- */

#define COMPLAIN(...) do { if (why && whySize > 0) snprintf(why, (size_t)whySize, __VA_ARGS__); return false; } while (0)

bool floor_runs_ok(const FloorPlan *P, char *why, int whySize) {
    int root[FLOOR_MAX_RUNS];
    float x, z;
    if (P->nrun >= FLOOR_MAX_RUNS) COMPLAIN("more than %d lengths of trunking", FLOOR_MAX_RUNS);
    for (int i = 0; i < P->nrun; ++i) root[i] = i;
    for (int pass = 0, moved = 1; moved && pass < P->nrun; ++pass) {
        moved = 0;
        for (int i = 0; i < P->nrun; ++i)
            for (int j = 0; j < P->nrun; ++j)
                if (root[j] < root[i] && meet(&P->run[i], &P->run[j], &x, &z)) { root[i] = root[j]; moved = 1; }
    }
    for (int i = 0; i < P->nrun; ++i)
        if (root[i] != 0) COMPLAIN("the trunking at (%.1f, %.1f) joins nothing", P->run[i].x0, P->run[i].z0);
    /* the tray: beside a ring tile's main duct, else in the aisles; or the core's wall */
    bool fed = !P->nrun;
    for (int i = 0; i < P->nrun && !fed; ++i) {
        const float a = minf_(P->run[i].z0, P->run[i].z1), b = maxf_(P->run[i].z0, P->run[i].z1);
        if (P->p.tile) fed = a <= P->tray + 0.01f && b >= P->tray - 0.01f && (!P->p.corner || maxf_(P->run[i].x0, P->run[i].x1) >= P->trayX - 0.01f);
        for (int k = 0; k < P->ntray && !fed; ++k) fed = a <= P->trayZ[k] && b >= P->trayZ[k];
        fed = fed || b >= P->zMax - 0.05f;
    }
    if (!fed) COMPLAIN("the trunking doesn't reach the cable tray");
    for (int i = 0; i < P->nitem; ++i) {   /* nothing that lights a floor floats */
        const FloorItem *it = &P->item[i];
        const bool pendant = it->kind == FI_PENDANT;
        if (!pendant && it->kind != FI_TROFFER) continue;
        const float half = pendant ? 0.7f : 0.4f;
        bool held = false;
        for (int k = 0; k < P->nrun && !held; ++k) {
            const FloorRun *r = &P->run[k];
            const float x0 = minf_(r->x0, r->x1) - 0.01f, x1 = maxf_(r->x0, r->x1) + 0.01f, z0 = minf_(r->z0, r->z1) - 0.01f, z1 = maxf_(r->z0, r->z1) + 0.01f;
            const float hx = it->dir ? 0.0f : half, hz = it->dir ? half : 0.0f;
            held = it->ox - hx >= x0 && it->ox + hx <= x1 && it->oz - hz >= z0 && it->oz + hz <= z1;
        }
        if (!held) COMPLAIN("the light at (%.1f, %.1f) hangs from nothing", it->ox, it->oz);
    }
    return true;
}

/* ------------------------------------------------------------------ plants --- */

/* Over the plants' models (plant.h PLANT_OFFICE_SEED), as shares of the height: how far their leaves reach in each fifth of it over the
 * soil, and their tops. interior_lab floors measures them. */
#define BANDS 6
static const float REACH[6][BANDS] = {
    { 0.05f, 0.67f, 0.67f, 0.63f, 0.40f, 0.00f }, { 0.06f, 0.07f, 0.32f, 0.35f, 0.33f, 0.19f }, { 0.24f, 0.26f, 0.37f, 0.39f, 0.37f, 0.36f },
    { 0.05f, 0.05f, 0.50f, 0.50f, 0.48f, 0.38f }, { 0.29f, 0.53f, 0.61f, 0.54f, 0.46f, 0.22f }, { 0.25f, 0.44f, 0.53f, 0.58f, 0.56f, 0.01f } };
static const float TOP[6] = { 0.84f, 1.10f, 1.08f, 1.20f, 1.12f, 1.00f };

float floor_plant_reach(int species, float height, float y) {
    if (species < 0 || species > 5 || height <= 0.0f) return 0.0f;
    const float s = y / height;
    if (s > TOP[species] || s < -0.05f) return 0.0f;
    int b = (int)floorf(s * 5.0f);
    if (b < 0) b = 0;
    if (b >= BANDS) b = BANDS - 1;
    return REACH[species][b] * height;
}
float floor_plant_top(int species, float height) { return species < 0 || species > 5 ? 0.0f : TOP[species] * height; }
