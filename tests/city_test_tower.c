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
 *   city_test --tower X Z plan DIR F...  the tiles of floors F of the tower at X Z (EI1b), face by face, and an SVG of each in DIR
 *   city_test --floors [N [DIR [SVGS [X Z]]]]   the N office towers nearest X Z (default 1000, round the capture spot):
 *                                        their impostor floors assembled from tiles and checked (EI1b: tests/floor_lab.c),
 *                                        drawn into DIR, the first SVGS of them as SVGs too
 *
 *   (and in the plain run)               the plates the towers' facades carry for the shader, read back as it reads
 *                                        them, are the towers' own from every face (EI1c: test_plates)
 *
 * The game's --interior X Z FLOOR [CORNER] stands on the same floors. */
#include "interior_def.h"
#include "floor_lab.h"
#include "floor_tiles.h"
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb_image_write.h"

static InteriorModule g_twMods[INTERIOR_MAX_WHOLE];
static int g_twN;

static void tw_load_modules(void) {
    char names[INTERIOR_MAX_NAMES][64], err[512], path[1200];
    int kinds[INTERIOR_MAX_NAMES];
    snprintf(path, sizeof(path), "%s/interiors/catalogue.json", NEONCITY_ASSETS);
    int named = 0;
    if (!interior_catalogue_load(path, names, kinds, INTERIOR_MAX_NAMES, &named, err, sizeof(err))) { printf("catalogue: %s\n", err); return; }
    for (int i = 0; i < named && g_twN < INTERIOR_MAX_WHOLE; ++i) {
        if (kinds[i] != INTERIOR_WHOLE) continue;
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
    printf("; core at %d", t->core);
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

static void lab_plate(const CityTower *t, LabPlate *p) {
    memset(p, 0, sizeof(*p));
    p->seed = t->seed; p->section = t->section; p->n = t->n < 16 ? t->n : 0;
    for (int k = 0; k < p->n; ++k) { p->x[k] = t->x[k]; p->z[k] = t->z[k]; }
    p->core = t->core;
    p->floor0 = t->floor0; p->floor1 = t->floor1; p->floorH = t->floorH; p->plant = t->plant;
    snprintf(p->name, sizeof(p->name), "%08x_%d", t->seed, t->section);
}

static int tower_plan(int argc, char **argv) {
    CityTower t;
    LabPlate L;
    if (argc < 7 || !city_tower_at(atof(argv[2]), atof(argv[3]), atoi(argv[6]), &t)) { printf("FAIL: no tower there, or no floor asked for\n"); return 1; }
    lab_plate(&t, &L);
    int bad = 0;
    for (int i = 6; i < argc; ++i) {
        char path[700];
        snprintf(path, sizeof(path), "%s/%s_f%02d.svg", argv[5], L.name, atoi(argv[i]));
        bad += !floor_lab_plan(&L, atoi(argv[i]), path);
    }
    return bad != 0;
}

static int tower_cams(int argc, char **argv) {
    if (argc > 4 && strcmp(argv[4], "plan") == 0) return tower_plan(argc, argv);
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

/* Every facade of a tower whose floors are tiled gives the shader the same plate, and its place on it, that the
 * tower's outline gives floor_tiles.c: so every face plans the same floor (shaders/city/impostor_pick.glsl: plateFace,
 * plateRay). Likewise the relief on its curtain walls. */
static void test_plates(double x, double z, double r) {
    enum { MAX = 2048 };
    CityTower *all = (CityTower *)malloc(sizeof(CityTower) * MAX);
    if (!all || !floor_tiles_load(NEONCITY_ASSETS)) { CHECK(0, "plates: the tiles don't load"); free(all); return; }
    int n = city_towers(x, z, r, all, MAX), tiled = 0, cut = 0;
    if (n > MAX) n = MAX;
    int *faces = (int *)calloc((size_t)n + 1, sizeof(int));
    uint64_t seen = 0, relief = 0;
    const int c0 = (int)floor((x - r - 60.0) / CHUNK_SIZE), c1 = (int)floor((x + r + 60.0) / CHUNK_SIZE);
    const int d0 = (int)floor((z - r - 60.0) / CHUNK_SIZE), d1 = (int)floor((z + r + 60.0) / CHUNK_SIZE);
    for (int cz = d0; cz <= d1; ++cz)
        for (int cx = c0; cx <= c1; ++cx) {
            Mesh m = { 0 };
            city_build_mesh(cx, cz, &m);
            for (uint32_t i = 0; i < m.count; ++i) {
                const Vertex *v = &m.v[i];
                const bool trim = v->params[0] == MAT_TRIM && (v->params[2] & 3) != 3 && (v->params[2] & 32);
                if (!trim && !(v->params[0] == MAT_FACADE && v->nrm[3] < 0)) continue;
                int ti = -1;
                for (int t = 0; t < n && ti < 0; ++t) if (all[t].seed == v->seed && all[t].section == (trim ? v->params[1] & 31 : v->params[1])) ti = t;
                if (ti < 0) continue;   /* beyond r */
                const CityTower *t = &all[ti];
                const uint32_t pack = (uint32_t)(v->uv[1] + 0.5f), corners = (v->aux >> 24) & 15u;
                const bool diag = trim ? (v->params[2] & 64) != 0 : ((-1 - v->nrm[3]) & 64) != 0;
                const int k = (int)((v->aux >> 12) & 63u);
                OtFace f = office_face((int)(pack & 4095u), (int)(pack >> 12 & 4095u), (int)(v->aux & 4095u), (corners & 12u) == 12u, diag, k);
                OfficePlace pl;
                OtPlate p = office_plate(t->seed, t->section, t->x, t->z, t->n, t->core, &pl);
                CHECK(p.reject != OT_R_SHAPE && f.a16 == p.a16 && f.b16 == p.b16 && f.cut16 == p.cut16,
                      "tower %08x/%d face %d carries a plate %d x %d cut %d, not %d x %d cut %d", t->seed, t->section, k, f.a16, f.b16, f.cut16, p.a16, p.b16, p.cut16);
                const int core = trim ? v->params[1] >> 5 | (v->params[3] >> 6) << 3 | (v->params[2] >> 7) << 5 : (-1 - v->nrm[3]) & 63;
                CHECK(core == t->core, "tower %08x/%d face %d says its core stands at %d, not %d", t->seed, t->section, k, core, t->core);
                if (trim) { relief++; continue; }
                /* u along the facade, as plateRay places it on the plate, against where the vertex stands */
                static const float E[4][2] = { { 1, 0 }, { 0, 1 }, { -1, 0 }, { 0, -1 } };
                const float a = (float)p.a16 / 16.0f, b = (float)p.b16 / 16.0f, c = (float)p.cut16 / 16.0f, len = (f.face & 1) ? b : a;
                float u = v->uv[0] + c, in = 0.0f;
                if (diag) { u = len - c + v->uv[0] * 0.70710678f; in = v->uv[0] * 0.70710678f; }
                const float *e = E[f.face], *w = E[(f.face + 1) & 3];
                const float px = (f.face == 1 || f.face == 2 ? a : 0.0f) + e[0] * u + w[0] * in, pz = (f.face >= 2 ? b : 0.0f) + e[1] * u + w[1] * in;
                const float ox = pl.ox + pl.ex * px + pl.nx * pz, oz = pl.oz + pl.ez * px + pl.nz * pz;
                const double dx = (double)cx * CHUNK_SIZE + v->pos[0] - t->ox, dz = (double)cz * CHUNK_SIZE + v->pos[2] - t->oz;
                const float lx = (float)(t->c * dx + t->s * dz), lz = (float)(-t->s * dx + t->c * dz);
                CHECK(hypotf(lx - ox, lz - oz) < 0.15f, "tower %08x/%d face %d: the shader puts u %.2f at (%.2f, %.2f), the wall is at (%.2f, %.2f)",
                      t->seed, t->section, k, v->uv[0], ox, oz, lx, lz);
                faces[ti] |= 1 << k;
                seen++;
            }
            mesh_free(&m);
        }
    for (int t = 0; t < n; ++t) {
        OfficePlace pl;
        OtPlate p = office_plate(all[t].seed, all[t].section, all[t].x, all[t].z, all[t].n, all[t].core, &pl);
        if (p.reject == OT_R_SHAPE) { CHECK(!faces[t], "tower %08x/%d is no rectangle, but its facades say so", all[t].seed, all[t].section); continue; }
        if (!faces[t]) continue;   /* in no chunk built, or with a courtyard */
        tiled++;
        cut += p.cut16 > 0;
        CHECK(faces[t] == (1 << all[t].n) - 1, "tower %08x/%d: only faces %x carry its plate", all[t].seed, all[t].section, faces[t]);
    }
    printf("tiled plates: %d tower sections (%d with cut corners), %llu facade and %llu relief vertices agree\n", tiled, cut, (unsigned long long)seen, (unsigned long long)relief);
    CHECK(tiled > 0, "no tiled plate within %.0f m of (%.0f, %.0f)", r, x, z);
    free(faces); free(all);
}

static double g_flX, g_flZ;
static int by_distance(const void *a, const void *b) {
    const CityTower *p = (const CityTower *)a, *q = (const CityTower *)b;
    double d = hypot(p->ox - g_flX, p->oz - g_flZ), e = hypot(q->ox - g_flX, q->oz - g_flZ);
    if (d != e) return d < e ? -1 : 1;
    return p->section - q->section;
}

static int tower_floors(int argc, char **argv) {
    enum { MAX = 8192 };
    int want = argc > 2 ? atoi(argv[2]) : 1000, svgs = argc > 4 ? atoi(argv[4]) : 0, n = 0, m = 0;
    g_flX = argc > 6 ? atof(argv[5]) : 1139.3; g_flZ = argc > 6 ? atof(argv[6]) : 262.0;
    CityTower *all = (CityTower *)malloc(sizeof(CityTower) * MAX);
    LabPlate *L = (LabPlate *)calloc(MAX, sizeof(LabPlate));
    if (!all || !L) return 1;
    for (double r = 300.0; r <= 3000.0 && m < want; r *= 1.5) {   /* the ones with an impostor floor, nearest first */
        n = city_towers(g_flX, g_flZ, r, all, MAX);
        if (n > MAX) { printf("FAIL: %d towers within %.0f m, more than %d\n", n, r, MAX); return 1; }
        qsort(all, (size_t)n, sizeof(CityTower), by_distance);
        m = 0;
        for (int i = 0; i < n && m < want; ++i) {
            const CityTower *t = &all[i];
            int shows = 0;
            for (int k = t->floor0; k < t->floor1; ++k) shows += city_tower_impostor_floor(t, k, 0.4f);
            if (!shows || t->n > 16) continue;
            lab_plate(t, &L[m++]);
        }
        if (m >= want || r >= 2000.0) printf("%d office towers within %.0f m of (%.1f, %.1f) with floors to show\n", m, r, g_flX, g_flZ);
    }
    int failures = floor_lab_run(L, m, 0, argc > 3 && strcmp(argv[3], "-") ? argv[3] : NULL, svgs);
    free(all); free(L);
    if (failures) { printf("%d failure(s)\n", failures); return 1; }
    printf("every tiled floor sound\n");
    return 0;
}
