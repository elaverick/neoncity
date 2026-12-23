/* Part of tests/city_test.c (#included): the explorable interiors' towers (roadmap EI0 in
 * ~/.claude/plans/explorable-interiors.md; src/city/towers.c).
 *
 *   city_test --tower [X Z [R]]          the office towers within R (default 250 m) of X Z (default the impostor
 *                                        work's capture spot): each impostor section's floors, plates, and which
 *                                        floors show impostors at the default share (0.4), as the shader picks them
 *   city_test --tower X Z views [F...]   the tower at X Z: views of floors F (default the impostor floors nearest
 *                                        5, 20 and 50) from inside at each convex corner (in_), and of the first
 *                                        from outside, 30 m off each corner (out_) and each face (face_): the
 *                                        before shots of EI1c. tools/interior_capture.py takes them
 *
 * The game's --interior X Z FLOOR [CORNER] stands on the same floors. */
#include "interior_def.h"

static InteriorModule g_twMods[INTERIOR_MAX_MODULES];
static int g_twN;

static void tw_load_modules(void) {
    char names[INTERIOR_MAX_MODULES][64], err[512], path[1200];
    snprintf(path, sizeof(path), "%s/interiors/catalogue.json", NEONCITY_ASSETS);
    int named = 0;
    if (!interior_catalogue_load(path, names, INTERIOR_MAX_MODULES, &named, err, sizeof(err))) { printf("catalogue: %s\n", err); return; }
    for (int i = 0; i < named; ++i) {
        snprintf(path, sizeof(path), "%s/interiors/%s.json", NEONCITY_ASSETS, names[i]);
        if (interior_module_load(path, &g_twMods[g_twN], err, sizeof(err))) g_twN++;
        else printf("module %s: %s\n", names[i], err);
    }
}

/* The faces of t that a module suits (the shader's plate: half metres, int8 in the vertex; mesh_building.c facade_mat). */
static int tw_faces_drawn(const CityTower *t) {
    int n = 0;
    for (int k = 0; k < t->n; ++k) {
        float half = t->plate[k] * 2.0f + 0.5f;
        int plate = (int)(half < 0.0f ? 0.0f : half > 127.0f ? 127.0f : half), metres = plate >> 1;
        if (metres > 63) metres = 63;
        n += interior_plate_mask(g_twMods, g_twN, metres) != 0;
    }
    return n;
}

/* Floor k shows impostors behind at least one of t's faces. */
static int tw_impostor(const CityTower *t, int k) { return city_tower_impostor_floor(t, k, 0.4f) && tw_faces_drawn(t) > 0; }

static void tw_print(const CityTower *t) {
    static const char *const ARCH[] = { "office", "skyscraper", "projection", "twin", "gateway" };
    int imp = 0, first = -1, last = -1;
    for (int k = t->floor0; k < t->floor1; ++k)
        if (tw_impostor(t, k)) { imp++; if (first < 0) first = k; last = k; }
    float w0 = 1e9f, w1 = -1e9f, d0 = 1e9f, d1 = -1e9f;
    for (int k = 0; k < t->n; ++k) {
        w0 = minf(w0, t->x[k]); w1 = maxf(w1, t->x[k]);
        d0 = minf(d0, t->z[k]); d1 = maxf(d1, t->z[k]);
    }
    printf("tower %08x/%d %-10s at (%.1f, %.1f) base %.1f: %4.1f x %4.1f m, %d faces (%d with a module), %d corners; "
           "floors %d-%d of %.2f m (top %.0f m up); %d show impostors",
           t->seed, t->section, t->archetype < 5 ? ARCH[t->archetype] : "?", t->ox, t->oz, t->base, w1 - w0, d1 - d0, t->n,
           tw_faces_drawn(t), city_tower_corners(t), t->floor0, t->floor1 - 1, t->floorH, t->y1, imp);
    if (imp) printf(" (%d .. %d)", first, last);
    printf("\n         outline (frame):");
    for (int k = 0; k < t->n; ++k) printf(" (%.2f, %.2f)", t->x[k], t->z[k]);
    printf(" c %.3f s %.3f", t->c, t->s);
    printf("\n         plates (m):");
    for (int k = 0; k < t->n; ++k) printf(" %.1f", t->plate[k]);
    printf("\n");
}

/* The impostor floor of t nearest want (-1 if none). */
static int tw_nearest(const CityTower *t, int want) {
    int best = -1;
    for (int k = t->floor0; k < t->floor1; ++k)
        if (tw_impostor(t, k) && (best < 0 || abs(k - want) < abs(best - want))) best = k;
    return best;
}

static void tw_view(const char *name, const double cam[5]) {
    printf("view %s --cam %.2f %.2f %.1f %.1f %.2f\n", name, cam[0], cam[1], cam[2], cam[3], cam[4]);
}

static int tower_cams(int argc, char **argv) {
    tw_load_modules();
    printf("%d impostor modules drawn\n", g_twN);
    double x = argc > 3 ? atof(argv[2]) : 1139.3, z = argc > 3 ? atof(argv[3]) : 262.0;
    if (argc > 4 && strcmp(argv[4], "views") == 0) {
        int floors[16], nf = 0;
        for (int i = 5; i < argc && nf < 16; ++i) floors[nf++] = atoi(argv[i]);
        CityTower t;
        if (!city_tower_at(x, z, nf ? floors[0] : 20, &t)) { printf("FAIL: no tower at (%.1f, %.1f)\n", x, z); return 1; }
        tw_print(&t);
        if (!nf) {
            static const int WANT[3] = { 5, 20, 50 };
            for (int i = 0; i < 3; ++i) {
                int k = tw_nearest(&t, WANT[i]);
                if (k >= 0 && (nf == 0 || floors[nf - 1] != k)) floors[nf++] = k;
            }
        }
        if (!nf) { printf("FAIL: the tower shows no impostor floor\n"); return 1; }
        char name[64];
        double cam[5];
        const int corners = city_tower_corners(&t);
        for (int f = 0; f < nf; ++f) {
            printf("floor %d: slab at %.2f m, %s\n", floors[f], city_tower_floor_y(&t, floors[f]),
                   tw_impostor(&t, floors[f]) ? "impostors" : "no impostors (interior mapping)");
            for (int c = 0; c < corners && c < 4; ++c)
                if (city_tower_view(&t, floors[f], c, -1, 0.0f, cam)) {
                    snprintf(name, sizeof(name), "in_f%02d_c%d", floors[f], c);
                    tw_view(name, cam);
                }
        }
        for (int c = 0; c < corners && c < 4; ++c)
            if (city_tower_view(&t, floors[0], c, -1, 30.0f, cam)) {
                snprintf(name, sizeof(name), "out_f%02d_c%d", floors[0], c);
                tw_view(name, cam);
            }
        for (int k = 0; k < t.n && k < 8; ++k)
            if (city_tower_view(&t, floors[0], 0, k, 30.0f, cam)) {
                snprintf(name, sizeof(name), "face_f%02d_k%d", floors[0], k);
                tw_view(name, cam);
            }
        return 0;
    }
    double r = argc > 4 ? atof(argv[4]) : 250.0;
    static CityTower all[512];
    int n = city_towers(x, z, r, all, 512);
    printf("%d impostor sections within %.0f m of (%.1f, %.1f)\n", n, r, x, z);
    if (n > 512) n = 512;
    int eligible = 0, best = -1;
    for (int i = 0; i < n; ++i) {
        tw_print(&all[i]);
        int imp = 0;
        for (int k = all[i].floor0; k < all[i].floor1; ++k) imp += tw_impostor(&all[i], k);
        eligible += imp > 0;
        if (imp > 0 && (best < 0 || all[i].floor1 > all[best].floor1)) best = i;
    }
    printf("%d with impostor floors", eligible);
    if (best >= 0) printf("; the tallest: %08x/%d at (%.1f, %.1f), floors to %d", all[best].seed, all[best].section, all[best].ox, all[best].oz, all[best].floor1 - 1);
    printf("\n");
    return 0;
}
