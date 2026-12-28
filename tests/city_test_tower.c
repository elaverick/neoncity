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
 *   city_test --tower X Z visit [DIR|- [F]]   can the tower at X Z be visited (EI2; its section with floor F, EI9b2, else the
 *                                        tallest): its identity, its lifts, the floors they stop at, and where to stand before
 *                                        them in the lobby; plans of the lobby and of the first of those floors in DIR, one frame for both
 *   city_test --visits [R [X Z [FLOORS]]]   every tower within R (default 1000 m) of X Z: how many can be, and why not;
 *                                        those of FLOORS floors or more listed; FLOORS -1: what stands on a tower or under it
 *   city_test --tower X Z plan DIR F...  the tiles of floors F of the tower at X Z (EI1b), face by face, and an SVG of each in DIR
 *   city_test --floors [N [DIR [SVGS [X Z]]]]   the N office towers nearest X Z (default 1000, round the capture spot):
 *                                        their impostor floors assembled from tiles and checked (EI1b: tests/floor_lab.c),
 *                                        drawn into DIR, the first SVGS of them as SVGs too
 *
 *   city_test --plates FILE.csv          every tower section with impostor floors in 24 cities and round the capture spot (EI1c3): its
 *                                        shape, the compartments it is cut into, which have tiles, and why the rest have none
 *   city_test --tower-facades X Z R      the plain run's test of the facades (below) over the towers within R of X Z
 *
 *   (and in the plain run)               the plates the towers' facades carry for the shader, read back as it reads
 *                                        them, are the towers' own from every face (EI1c: test_plates)
 *
 * The game's --interior X Z FLOOR [CORNER] stands on the same floors. */
#include "interior_def.h"
#include "floor_lab.h"
#include "floor_plate.h"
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
        if (!interior_is_whole(kinds[i])) continue;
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
    if (t->change) printf(", lifts changed on floor %d, core at %d from there", t->change, t->upper);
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
    p->seed = t->seed; p->section = t->section; p->n = t->n <= 16 ? t->n : 0;
    for (int k = 0; k < p->n; ++k) { p->x[k] = t->x[k]; p->z[k] = t->z[k]; }
    p->core = t->core; p->nbank = t->nbank; p->change = t->change; p->upper = t->upper;
    for (int k = 0; k < t->nbank; ++k) { p->bankLo[k] = t->bankLo[k]; p->hall[k] = t->hall[k]; }
    p->ox = t->ox; p->oz = t->oz;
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
        if (t.nhole || t.n != 4 && !(t.n == 8 && city_tower_corners(&t) == 8)) { floor_lab_parts(&L, t.hx, t.hz, t.nhole, atoi(argv[i])); continue; }
        snprintf(path, sizeof(path), "%s/%s_f%02d.svg", argv[5], L.name, atoi(argv[i]));
        bad += !floor_lab_plan(&L, atoi(argv[i]), path);
    }
    return bad != 0;
}

/* The lobby of a tower that can be visited as SVG, metres, in the frame its floors' plans are drawn in (floor_lab.c: svg_floor), so
 * one lies over the other: its rooms by kind, its core's parts, the doors, and the outline of the tower's plate above. */
static void svg_lobby(const char *path, const CityVisit *v) {
    ChunkGen g;
    ILayout *L = (ILayout *)malloc(sizeof(ILayout));
    FILE *o = fopen(path, "wb");
    if (!L || !o) { free(L); if (o) fclose(o); return; }
    chunk_gen_init(&g, (int)floor(v->t.ox / CHUNK_SIZE), (int)floor(v->t.oz / CHUNK_SIZE), 25.0, 0.0, 0.0);
    L->ok = 0;
    for (int i = 0; i < g.nb; ++i)
        if (g.bld[i].ox == v->t.ox && g.bld[i].oz == v->t.oz) interior_plan(&g.bld[i], chunk_gen_graph(&g, i), v->lobby, 0, L, NULL);
    chunk_gen_free(&g);
    OfficePlace pl;
    const OtPlate p = office_plate(v->t.seed, v->t.section, v->t.x, v->t.z, v->t.n, v->t.core, city_tower_hall(&v->t, v->t.floor0), &pl);
    const float b = (float)p.b16 / 16.0f, a = (float)p.a16 / 16.0f;
    float X[2], Z[2], x0 = 1e9f, x1 = -1e9f, y0 = 1e9f, y1 = -1e9f;
#define AT(FX, FZ, K) do { float lx, lz; interior_to_local(L, (FX), (FZ), &lx, &lz); lx -= pl.ox; lz -= pl.oz; X[K] = lx * pl.ex + lz * pl.ez; Z[K] = b - (lx * pl.nx + lz * pl.nz); } while (0)
#define BOX(CLS, AX, AZ, BX, BZ) do { AT(AX, AZ, 0); AT(BX, BZ, 1); fprintf(o, "<rect class=\"%s\" x=\"%.2f\" y=\"%.2f\" width=\"%.2f\" height=\"%.2f\"/>\n", CLS, minf(X[0], X[1]), minf(Z[0], Z[1]), fabsf(X[1] - X[0]), fabsf(Z[1] - Z[0])); } while (0)
    for (int k = 0; k < L->foot.outer.n; ++k) { AT(L->foot.outer.x[k], L->foot.outer.z[k], 0); x0 = minf(x0, X[0]); x1 = maxf(x1, X[0]); y0 = minf(y0, Z[0]); y1 = maxf(y1, Z[0]); }
    fprintf(o, "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"%.2f %.2f %.2f %.2f\" class=\"lobby\" role=\"img\" aria-label=\"the lobby of %08x\">\n<path class=\"ground\" d=\"", x0 - 0.6f, y0 - 0.6f, x1 - x0 + 1.2f, y1 - y0 + 1.2f, v->t.seed);
    for (int k = 0; k < L->foot.outer.n; ++k) { AT(L->foot.outer.x[k], L->foot.outer.z[k], 0); fprintf(o, "%c%.2f %.2f", k ? 'L' : 'M', X[0], Z[0]); }
    fprintf(o, "Z\"/>\n");
    static int16_t rc[1024][4];
    for (int r = 1; r < L->nreg; ++r) {
        static const char *const CLS[3] = { "open", "room", "solid" };
        char cls[64];
        snprintf(cls, sizeof(cls), "%s %s", CLS[L->reg[r].kind], r == L->core[0].hall ? "hall" : L->reg[r].type == IR_LIFT ? "shaft" : L->reg[r].type == IR_STAIR ? "stair" : L->reg[r].type == IR_VESTIBULE ? "vest" : "any");
        const int n = region_rects(L, r, 0, rc, 1024);
        for (int k = 0; k < n; ++k) BOX(cls, L->gx0 + rc[k][0] * IN_CELL, L->gz0 + rc[k][1] * IN_CELL, L->gx0 + rc[k][2] * IN_CELL, L->gz0 + rc[k][3] * IN_CELL);
    }
    for (int f = 0; f < L->nfix; ++f) BOX("fix", L->fix[f].x0, L->fix[f].z0, L->fix[f].x1, L->fix[f].z1);
    for (int d = 0; d < L->ndoor; ++d) {
        const IDoor *dr = &L->door[d];
        const float c = ((float)dr->at + 0.5f * (float)dr->len) * IN_CELL + dr->shift, h = dr->kind == ID_LIFT ? 0.55f : 0.5f * (float)dr->len * IN_CELL, l = (float)dr->line * IN_CELL;
        const char *cls = dr->kind == ID_LIFT ? "lift" : dr->kind == ID_ENTRANCE ? "way" : "door";
        if (dr->axis == 0) BOX(cls, L->gx0 + c - h, L->gz0 + l - 0.1f, L->gx0 + c + h, L->gz0 + l + 0.1f);
        else               BOX(cls, L->gx0 + l - 0.1f, L->gz0 + c - h, L->gx0 + l + 0.1f, L->gz0 + c + h);
    }
    fprintf(o, "<rect class=\"plate\" x=\"0\" y=\"0\" width=\"%.2f\" height=\"%.2f\"/>\n</svg>\n", a, b);
#undef BOX
#undef AT
    fclose(o);
    free(L);
}

static int tower_visit(double x, double z, const char *dir, int floor_) {
    CityVisit v;
    double cam[5];
    if (!city_visit_at(x, z, floor_, 0.4f, &v)) { printf("FAIL: no tower at (%.1f, %.1f)\n", x, z); return 1; }
    tw_print(&v.t);
    printf("         visit: %s\n", CITY_VISIT_NAMES[v.why]);
    if (v.why) return 0;
    printf("         id %016llx; lobby section %d, floor at %.1f; %d bank%s of lifts to %d floors (%d more shut out):", (unsigned long long)v.id, v.lobby, v.t.base + v.lobbyY, v.nbank, v.nbank == 1 ? "" : "s", v.nfloor, v.shut);
    for (int i = 0; i < v.nfloor; ++i) printf(" %d", v.floor[i]);
    printf("\n");
    for (int k = 0; k < v.nbank; ++k) {
        const struct CityBank *q = &v.bank[k];
        char say[80];
        snprintf(say, sizeof(say), "bank %d: %d lifts to %d-%d%s", q->bank, q->lifts, q->lo, q->hi - 1, q->from != BL_LOBBY ? ", from the change" : q->to != BL_NOWHERE ? " and the change" : "");
        if (q->from != BL_LOBBY) { printf("     %s\n", say); continue; }
        city_visit_lifts_view(&v, q, 4.0f, cam);
        printf("view lifts --cam %.2f %.2f %.1f %.1f %.2f (%s)\n", cam[0], cam[1], cam[2], cam[3], cam[4], say);
    }
    if (v.change) printf("         the lifts are changed on floor %d (section %d's), which its bank %d goes to\n", v.change, v.via.section, v.up.lifts ? v.up.bank : -1);
    city_visit_lifts_view(&v, v.bank[0].from == BL_LOBBY ? &v.bank[0] : &v.up, 0.0f, cam);
    if (dir) {
        char path[700];
        LabPlate P;
        lab_plate(&v.t, &P);
        snprintf(path, sizeof(path), "%s/%s_lobby.svg", dir, P.name);
        svg_lobby(path, &v);
        snprintf(path, sizeof(path), "%s/%s_f%02d.svg", dir, P.name, v.floor[0]);
        floor_lab_plan(&P, v.floor[0], path);
    }
    printf("view in --cam %.2f %.2f %.1f %.1f %.2f\n", cam[0], cam[1], cam[2], cam[3], cam[4]);
    return 0;
}

static int tower_visits(int argc, char **argv) {
    enum { MAX = 8192 };
    const double r = argc > 2 ? atof(argv[2]) : 1000.0, x = argc > 4 ? atof(argv[3]) : 1139.3, z = argc > 4 ? atof(argv[4]) : 262.0;
    CityTower *all = (CityTower *)malloc(sizeof(CityTower) * MAX);
    const int list = argc > 5 ? atoi(argv[5]) : 0;
    if (!floor_tiles_load(NEONCITY_ASSETS)) return 1;
    int n = city_towers(x, z, r, all, MAX), by[CV_COUNT] = { 0 }, floors[CV_COUNT] = { 0 }, stops = 0, shut = 0, gates = 0, banks[CITY_TOWER_BANKS + 1] = { 0 }, bad = 0, above = 0, aboveFloors = 0, changes = 0, over = 0;
    if (n > MAX) n = MAX;
    uint64_t *ids = (uint64_t *)malloc(sizeof(uint64_t) * MAX);
    int nid = 0;
    double best = 1e9;
    CityVisit near_, v, w;
    memset(&near_, 0, sizeof(near_));
    for (int i = 0; i < n; ++i) {
        int imp = 0;
        for (int k = all[i].floor0; k < all[i].floor1; ++k) imp += city_tower_impostor_floor(&all[i], k, 0.4f);
        if (!imp) continue;
        if (!city_visit(&all[i], 0.4f, &v)) { printf("FAIL: tower %08x/%d is not where it was\n", all[i].seed, all[i].section); bad++; continue; }
        by[v.why]++;
        floors[v.why] += imp;
        int main_ = i;   /* (the section whose lifts come down through the rest) */
        for (int k = 0; k < n; ++k)
            if (all[k].seed == all[i].seed && all[k].ox == all[i].ox && all[k].oz == all[i].oz && all[k].y1 - all[k].y0 > all[main_].y1 - all[main_].y0) main_ = k;
        if (main_ != i && all[i].y0 > all[main_].y0 && (v.why == CV_NO_LIFT || v.why == CV_NO_ROOM)) { above++; aboveFloors += imp; }
        if (list < 0 && main_ != i && v.why != CV_NO_LOBBY && v.why != CV_NO_CORE)   /* what stands on it or under it */
            printf("  %08x/%d at (%.1f, %.1f), floors %d-%d, %s section %d: %s%s\n", all[i].seed, all[i].section, all[i].ox, all[i].oz, all[i].floor0, all[i].floor1 - 1, all[i].y0 > all[main_].y0 ? "on" : "under", all[main_].section, CITY_VISIT_NAMES[v.why], v.gated ? ", gates" : "");
        if (v.why) continue;
        int own = 0;
        for (int k = 0; k < v.nbank; ++k) own += v.bank[k].from == BL_LOBBY;
        for (int k = 0; k < v.nfloor; ++k) {
            const struct CityBank *q = city_visit_bank(&v, v.floor[k]), *first = city_visit_first(&v, v.floor[k]);
            if (!q || !first || first->from != BL_LOBBY || (q->from != BL_LOBBY && (q->from != v.change || first->to != v.change))) { printf("FAIL: tower %08x/%d: no way to floor %d\n", all[i].seed, all[i].section, v.floor[k]); bad++; }
            else over += q->from != BL_LOBBY;
        }
        changes += v.change != 0;
        stops += v.nfloor; shut += v.shut; gates += v.gated; banks[own]++;
        if (i % 16 == 0) {
            memset(&w, 0, sizeof(w));
            if (!city_visit(&all[i], 0.4f, &w) || memcmp(&v, &w, sizeof(v))) { printf("FAIL: tower %08x/%d differs when met again\n", all[i].seed, all[i].section); bad++; }
        }
        for (int k = 0; k < nid; ++k) if (ids[k] == v.id) { printf("FAIL: two towers share the identity %016llx\n", (unsigned long long)v.id); bad++; }
        ids[nid++] = v.id;
        const double d = hypot(v.t.ox - x, v.t.oz - z);
        if (d < best) { best = d; near_ = v; }
        if (list > 0 && v.t.floor1 - v.t.floor0 >= list) {   /* the tall ones, with each face's ring (0: the core against it) and the bays some floors open from glass to glass */
            OfficePlace pl;
            const OtPlate p = office_plate(v.t.seed, v.t.section, v.t.x, v.t.z, v.t.n, v.t.core, city_tower_hall(&v.t, v.t.floor0), &pl);
            float ring[4];
            for (int f = 0; f < 4; ++f) ring[f] = p.wall >> f & 1 ? 0.0f : (float)office_ring16(office_class(&p, f)) / 16.0f;
            printf("  %08x/%d at (%.1f, %.1f), %.0f m off: %.1f x %.1f m, floors %d-%d, %d to visit (%d to %d), core %d, %d bank(s)%s, rings %g %g %g %g, opens %d\n", v.t.seed, v.t.section, v.t.ox, v.t.oz, d,
                   p.a16 / 16.0f, p.b16 / 16.0f, v.t.floor0, v.t.floor1 - 1, v.nfloor, v.nfloor ? v.floor[0] : -1, v.nfloor ? v.floor[v.nfloor - 1] : -1, v.t.core, v.nbank, v.gated ? ", gates" : "", ring[0], ring[1], ring[2], ring[3], p.tBays);
        }
    }
    printf("tower sections with impostor floors within %.0f m of (%.1f, %.1f), and those floors:\n", r, x, z);
    for (int k = 0; k < CV_COUNT; ++k) printf("  %-32s %5d %6d\n", CITY_VISIT_NAMES[k], by[k], floors[k]);
    printf("  (of those without lifts under a tower's own core, %d stand on it, not under it: %d floors)\n", above, aboveFloors);
    printf("  %d floors to stop at, %.1f a tower\n", stops, by[CV_OK] ? (double)stops / by[CV_OK] : 0.0);
    printf("  with 0, 1, 2, 3, 4 banks of their own in the lobby: %d %d %d %d %d; %d floors of banks it has no room for; %d with gates\n", banks[0], banks[1], banks[2], banks[3], banks[4], shut, gates);
    printf("  in %d the lifts are changed on the way to some: %d of the floors\n", changes, over);
    if (best < 1e9) printf("nearest: %08x/%d at (%.1f, %.1f)\n", near_.t.seed, near_.t.section, near_.t.ox, near_.t.oz);
    free(all); free(ids);
    return bad != 0;
}

static int tower_cams(int argc, char **argv) {
    if (argc > 4 && strcmp(argv[4], "visit") == 0) { tw_load_modules(); return tower_visit(atof(argv[2]), atof(argv[3]), argc > 5 && strcmp(argv[5], "-") ? argv[5] : NULL, argc > 6 ? atoi(argv[6]) : -1); }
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
    int n = city_towers(x, z, r, all, MAX), tiled = 0, cut = 0, other = 0;
    if (n > MAX) n = MAX;
    uint32_t *faces = (uint32_t *)calloc((size_t)n + 1, sizeof(uint32_t));
    typedef struct Parts { int n; OfficeSection s[OFFICE_MAX_PARTS], up[OFFICE_MAX_PARTS]; } Parts;   /* up: from the change on */
    Parts *parts = (Parts *)calloc((size_t)n + 1, sizeof(Parts));
    if (!parts || !faces) { CHECK(0, "plates: out of memory"); free(all); free(parts); free(faces); return; }
    for (int t = 0; t < n; ++t) {
        float apart;
        parts[t].n = office_parts(all[t].seed, all[t].section, all[t].x, all[t].z, all[t].n, all[t].hx, all[t].hz, all[t].nhole, all[t].core, parts[t].s, OFFICE_MAX_PARTS, &apart);
        CHECK(parts[t].n >= 0 && apart < 0.2f, "tower %08x/%d: its facades disagree on its parts (%.2f m)", all[t].seed, all[t].section, apart);
        if (all[t].change) CHECK(office_parts(all[t].seed, all[t].section, all[t].x, all[t].z, all[t].n, all[t].hx, all[t].hz, all[t].nhole, all[t].upper, parts[t].up, OFFICE_MAX_PARTS, &apart) == parts[t].n && apart < 0.2f, "tower %08x/%d: other parts above its change", all[t].seed, all[t].section);
    }
    uint64_t seen = 0, relief = 0, kinds = 0;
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
                for (int t = 0; t < n && ti < 0; ++t) if (all[t].seed == v->seed && all[t].section == (v->params[1] & 31)) ti = t;
                if (ti < 0) continue;   /* beyond r */
                const CityTower *t = &all[ti];
                const uint32_t pack = (uint32_t)(v->uv[1] + 0.5f), corners = (v->aux >> 24) & 15u;
                const bool diag = trim ? (v->params[2] & 64) != 0 : ((-1 - v->nrm[3]) & 64) != 0;
                const int k = (int)((v->aux >> 12) & 63u);
                const int code = trim ? v->params[1] >> 5 | (v->params[3] >> 6) << 3 | (v->params[2] >> 7) << 5 | (diag ? 64 : 0) : -1 - v->nrm[3];
                const int extra = trim ? 0 : (v->params[1] >> 5) * 255 + (v->nrm[1] < 0 ? v->nrm[1] + 255 : v->nrm[1]), own = (int)(pack & 4095u);
                int uq = (int)(v->uv[0] * 256.0f);   /* a corner's vertex: the point of the glass beside it */
                uq = uq < 8 ? 8 : uq > own * 16 - 8 ? own * 16 - 8 : uq;
                const OtFace f = office_site_face(code, extra, own, (int)(pack >> 12 & 4095u), (int)(v->aux & 4095u), (corners & 12u) == 12u, k, uq);
                /* the floors this triangle is on (a beam is between two): where their core stands, and whether they have offices */
                const uint32_t tr = i - i % 3;
                const float y0 = minf(minf(m.v[tr].pos[1], m.v[tr + 1].pos[1]), m.v[tr + 2].pos[1]), y1 = maxf(maxf(m.v[tr].pos[1], m.v[tr + 1].pos[1]), m.v[tr + 2].pos[1]), slab0 = city_tower_floor_y(t, 0);
                const int kLo = (int)floorf((y0 + 0.05f - slab0) / t->floorH), kHi = (int)floorf((y1 - 0.05f - slab0) / t->floorH), beam = trim && (v->params[2] & 3) != 0;
                const int upper = t->change && (beam ? (code & 63) != t->core : kLo >= t->change);
                for (int fl = kLo > t->floor0 ? kLo : t->floor0; !beam && fl <= kHi && fl < t->floor1; ++fl) {   /* (impostor_pick.glsl: officesAt) */
                    const uint32_t kind = v->aux >> 28;
                    const int plant = kind >= BAND_CHANGE ? kind == BAND_PLANT : kind > 0 && fl > 0 && fl % (6 + 3 * (int)kind) == 5 + 3 * (int)kind;
                    CHECK((kind != BAND_CHANGE && !plant) == city_tower_impostor_floor(t, fl, 1.0f), "tower %08x/%d floor %d: its facade says %u of its floors", t->seed, t->section, fl, kind);
                    CHECK((t->change && fl >= t->change) == upper, "tower %08x/%d: one stretch of facade on both sides of its change", t->seed, t->section);
                    kinds++;
                }
                const OfficeSection *q = NULL;
                for (int i2 = 0; i2 < parts[ti].n && !q; ++i2) if (parts[ti].s[i2].f.sub == f.sub) q = upper ? &parts[ti].up[i2] : &parts[ti].s[i2];
                CHECK(q, "tower %08x/%d face %d is on a part %d its outline doesn't have", t->seed, t->section, k, f.sub);
                if (!q) continue;
                CHECK(f.a16 == q->f.a16 && f.b16 == q->f.b16 && f.cut16 == q->f.cut16 && f.core == q->f.core && f.round_ == q->f.round_ && f.party == q->f.party && f.pf == q->f.pf && f.p0 == q->f.p0 && f.p1 == q->f.p1,
                      "tower %08x/%d face %d carries a plate %d x %d cut %d core %d, not %d x %d cut %d core %d", t->seed, t->section, k, f.a16, f.b16, f.cut16, f.core, q->f.a16, q->f.b16, q->f.cut16, q->f.core);
                CHECK(code >= OFFICE_CODE_RECT || (code & 63) == OFFICE_CODE_RECT || (code & 63) == (upper ? t->upper : t->core), "tower %08x/%d face %d says its core stands at %d, not %d", t->seed, t->section, k, code & 63, upper ? t->upper : t->core);
                if (trim) { relief++; continue; }
                /* u along the facade, as plateRay places it on the plate, against where the vertex stands */
                static const float E[4][2] = { { 1, 0 }, { 0, 1 }, { -1, 0 }, { 0, -1 } };
                const OfficePlace pl = q->place;
                const float a = (float)f.a16 / 16.0f, b = (float)f.b16 / 16.0f, c = (float)f.cut16 / 16.0f, len = (f.face & 1) ? b : a;
                float u = v->uv[0] + c + (float)f.off16 / 16.0f, in = 0.0f;
                if (f.round_) {
                    const float h = a * 0.5f, an = 6.2831853f / (float)f.round_ * (float)f.diag, along = v->uv[0] - (float)f.own16 / 32.0f;
                    u = h + h * sinf(an) + along * cosf(an); in = h - h * cosf(an) + along * sinf(an);
                } else if (diag && (code & 63) <= OFFICE_CODE_RECT) { u = len - c + v->uv[0] * 0.70710678f; in = v->uv[0] * 0.70710678f; }
                const float *e = E[f.face], *w = E[(f.face + 1) & 3];
                const float px = (f.face == 1 || f.face == 2 ? a : 0.0f) + e[0] * u + w[0] * in, pz = (f.face >= 2 ? b : 0.0f) + e[1] * u + w[1] * in;
                const float ox = pl.ox + pl.ex * px + pl.nx * pz, oz = pl.oz + pl.ez * px + pl.nz * pz;
                const double dx = (double)cx * CHUNK_SIZE + v->pos[0] - t->ox, dz = (double)cz * CHUNK_SIZE + v->pos[2] - t->oz;
                const float lx = (float)(t->c * dx + t->s * dz), lz = (float)(-t->s * dx + t->c * dz);
                CHECK(hypotf(lx - ox, lz - oz) < 0.2f, "tower %08x/%d (code %d) face %d: the shader puts u %.2f at (%.2f, %.2f), the wall is at (%.2f, %.2f)",
                      t->seed, t->section, code, k, v->uv[0], ox, oz, lx, lz);
                faces[ti] |= 1u << k;
                seen++;
            }
            mesh_free(&m);
        }
    for (int t = 0; t < n; ++t) {
        if (!parts[t].n) { CHECK(!faces[t], "tower %08x/%d is no shape its floors can be tiled for, but its facades say so", all[t].seed, all[t].section); continue; }
        if (!faces[t]) continue;   /* in no chunk built, or no office tower's */
        tiled++;
        cut += parts[t].s[0].f.cut16 > 0;
        other += parts[t].n > 1 || parts[t].s[0].f.round_;
        CHECK(faces[t] == (1u << (all[t].n + all[t].nhole)) - 1u, "tower %08x/%d: only faces %x carry its plate", all[t].seed, all[t].section, faces[t]);
    }
    printf("tiled plates: %d tower sections (%d with cut corners, %d round or of several parts), %llu facade and %llu relief vertices agree, and on the offices of %llu floors behind them\n", tiled, cut, other, (unsigned long long)seen, (unsigned long long)relief, (unsigned long long)kinds);
    CHECK(tiled > 0, "no tiled plate within %.0f m of (%.0f, %.0f)", r, x, z);
    free(parts); free(faces); free(all);
}

/* city_test --plates OUT.csv [R [EVERY]]: every open-plan section with impostor floors within R of the capture spot, and of the centre
 * and a place halfway out of every EVERY-th settlement, a row each: what EI1c3's survey is made from. */
static void plates_at(FILE *fp, const char *name, int region, double x, double z, double r, CityTower *all, int max) {
    int n = city_towers(x, z, r, all, max);
    if (n > max) { printf("%s: %d towers, %d of them read\n", name, n, max); n = max; }
    int rows = 0;
    for (int i = 0; i < n; ++i) {
        const CityTower *t = &all[i];
        int shows = 0, first = -1;
        for (int k = t->floor0; k < t->floor1; ++k) if (city_tower_impostor_floor(t, k, 0.4f)) { shows++; if (first < 0) first = k; }
        if (!shows) continue;
        OfficePlace place;
        const OtPlate p = office_plate(t->seed, t->section, t->x, t->z, t->n, city_tower_core(t, first), city_tower_hall(t, first), &place);
        fprintf(fp, "%s,%d,%.1f,%.1f,%08x,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%.3f,", name, region, t->ox, t->oz, t->seed, t->section, t->archetype, t->n, t->nhole, shows, first,
                p.cls, p.reject, p.core, p.a16, p.b16, p.cut16, tw_faces_drawn(t), t->win, t->floorH);
        for (int k = 0; k < t->n; ++k) fprintf(fp, "%s%.3f %.3f", k ? ";" : "", t->x[k], t->z[k]);
        fputc(',', fp);
        for (int k = 0; k < t->nhole; ++k) fprintf(fp, "%s%.3f %.3f", k ? ";" : "", t->hx[k], t->hz[k]);
        int parts = 0, floors = 0, bad = 0, done = 1;
        char why[256] = "";
        if (p.cls < 0 || t->nhole) {   /* one EI1c3 has to lay out: as the shader now does */
            const int each = shows < 3 ? shows : 3;
            done = floor_lab_section(t->seed, t->section, t->x, t->z, t->n, t->hx, t->hz, t->nhole, city_tower_core(t, first), first, each, &parts, &floors, &bad, why, sizeof(why));
            for (char *c = why; *c; ++c) if (*c == ',') *c = ';';
        }
        fprintf(fp, ",%d,%d,%d,%d,%s\n", parts, done, floors, bad, why);
        rows++;
    }
    printf("%-24s %5d sections, %5d with impostor floors\n", name, n, rows);
    fflush(stdout);
}

static int tower_plates(int argc, char **argv) {
    enum { MAX = 65536 };
    if (argc < 3) return 2;
    const double r = argc > 3 ? atof(argv[3]) : 900.0;
    const int every = argc > 4 ? atoi(argv[4]) : 8;
    CityTower *all = (CityTower *)malloc(sizeof(CityTower) * MAX);
    FILE *fp = fopen(argv[2], "wb");
    if (!all || !fp) return 1;
    tw_load_modules();
    fprintf(fp, "place,region,x,z,seed,section,arch,n,nhole,floors,first,cls,reject,core,a16,b16,cut16,drawn,win,floorH,outline,hole,parts,tiled,checked,bad,why\n");
    plates_at(fp, "capture", plan_settlement_region(0), 1139.3, 262.0, r * 2.0, all, MAX);
    for (int k = 0; k < plan_settlement_count(); k += every) {
        const PlanSettlement s = plan_settlement(k);
        char name[64];
        snprintf(name, sizeof(name), "%.40s", plan_settlement_name(k));
        for (char *c = name; *c; ++c) if (*c == ',') *c = ' ';
        terrain_frame_bind(plan_frame_settlement(k));   /* (x, z) as the city is laid out */
        plates_at(fp, name, plan_settlement_region(k), s.centre.x, s.centre.z, r, all, MAX);
        plates_at(fp, name, plan_settlement_region(k), s.centre.x + 0.35 * s.radius, s.centre.z + 0.2 * s.radius, r, all, MAX);
        terrain_frame_bind(NULL);
    }
    fclose(fp);
    free(all);
    return 0;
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
