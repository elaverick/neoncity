/* Part of tests/city_test.c (#included, after city_test_slice.c): the
 * residential slice (roadmap HM0 in ~/.claude/plans/residential-buildings.md,
 * the target in docs/residential-target.md).
 *
 *   city_test --home [ARCHETYPE] [--style STYLE]
 *                        the slice block (HOME_SLICE_X/Z): its zone, fringe,
 *                        affluence and region, its street frontage, and the
 *                        capture views: --cam lines at 3, 10, 30 and 100 m from
 *                        its frontage and one from the air over it. ARCHETYPE
 *                        (detached, semi, terrace) and STYLE (one of the
 *                        region palettes') are checked and echoed: nothing
 *                        builds houses until HM2/HM3, which force them here.
 *                        It lists the block's plots (HM1, src/city/plots.c)
 *   city_test --home find [X Z]
 *                        suburb blocks through the home city's fringe
 *                        (or near X Z): candidates for HOME_SLICE_X/Z
 *   city_test --home regions
 *                        every settlement's region (the palette its houses
 *                        take), and how many fall in each
 *   city_test --home ring [RAYS]
 *                        the land in from the city's edge by real distance,
 *                        by zone, and how deep the houses reach (HM1)
 *   city_test --home blocks [RAYS] [VIEWS] [apartment|flats]
 *                        HM8a: blocks of flats on the estates and the suburbs'
 *                        street sides (home_blocks_survey)
 *   city_test --home rays [RAYS]
 *                        each ray's zones every 250 m out from the centre
 *   city_test --home gate [RAYS]
 *                        HM11, the suburb gate: the ring's chunks with houses
 *                        built and timed (base layer, homes layer), their sizes,
 *                        the worst; and the gate's views (the densest street,
 *                        a rise, the air; the inner pockets from the street,
 *                        a tower's height and the air) for tools/suburb_gate.py
 *
 * tools/home_capture.py reads the --cam lines (they start "view ") and takes
 * the shots; tools/home_board.py lays them beside the references. */

/* The slice block: a suburb block in the home city's ring of houses (HM1).
 * If a change to the zoning moves it out of the suburbs, the check fails:
 * pick another with `city_test --home find` and update these and the table
 * in docs/residential-target.md. HM2b cut HM1's block (8196.7, 7477.6) in
 * two along a lane; this is its half on the same street. */
#define HOME_SLICE_X 8220.6
#define HOME_SLICE_Z 7473.5

/* The regions (docs/residential-target.md, "Regions"; plan_region_of): each
 * settlement's houses take the palette of the region its centre lies in. */
#define HR_COUNT PLAN_REGION_COUNT
/* the styles of each region's palette (the mood board's) are the house generator's: src/gen/home.h, HS_* */
static const char *const HM_ARCH[] = { "detached", "semi", "terrace" };

static int home_regions(void) {
    int n[HR_COUNT] = { 0 };
    for (int k = 0; k < plan_settlement_count(); ++k) {
        double lat, lon;
        plan_settlement_latlon(k, &lat, &lon);
        const int r = plan_settlement_region(k);
        n[r]++;
        printf("  %-28s %7.2f %8.2f  %s\n", plan_settlement_name(k), lat, lon, plan_region_code(r));
    }
    for (int r = 0; r < HR_COUNT; ++r) printf("%-5s %-30s %d\n", plan_region_code(r), plan_region_title(r), n[r]);
    CHECK(plan_settlement_region(0) == PLAN_REGION_NA, "the home city falls in %s, not na", plan_region_code(plan_settlement_region(0)));
    return g_failures ? 1 : 0;
}

/* The block of the plan round (x, z) whose lot holds it; 0 if none. */
static int hm_block_at(PlanArea *pa, double x, double z, Block *out) {
    plan_area(x - 1.0, z - 1.0, x + 1.0, z + 1.0, pa);
    for (int i = 0; i < pa->nblocks; ++i)
        if (pa->blocks[i].lot.n >= 3 && poly_contains(&pa->blocks[i].lot, x, z, 0.0)) { *out = pa->blocks[i]; return 1; }
    return 0;
}

/* The lot's longest edge along a road (its street frontage): its index, or -1. */
static int hm_frontage(const Block *b) {
    int best = -1;
    double bl = 0.0;
    for (int i = 0; i < b->lot.n; ++i) {
        const DVec2 a = b->lot.v[i], c = b->lot.v[(i + 1) % b->lot.n];
        const double l = hypot(c.x - a.x, c.z - a.z);
        if (b->lot.e[i].cls == ROAD_NONE || b->lot.e[i].bank) continue;
        if (l > bl) { bl = l; best = i; }
    }
    return best;
}

static const char *hm_zone(int z) {
    static const char *const N[ZONE_COUNT] = { "core", "centre", "residential", "industrial", "park", "rural", "suburb" };
    return z >= 0 && z < ZONE_COUNT ? N[z] : "?";
}

static const char *hm_road(int c) { return c == ROAD_LOCAL ? "local" : c == ROAD_ARTERIAL ? "arterial" : c == ROAD_BOULEVARD ? "boulevard" : "none"; }

/* Lot width across its frontage and depth back from it (m). */
static void hm_lot_size(const Block *b, int f, double *w, double *d) {
    const DVec2 a = b->lot.v[f], c = b->lot.v[(f + 1) % b->lot.n];
    const double l = hypot(c.x - a.x, c.z - a.z), ux = (c.x - a.x) / l, uz = (c.z - a.z) / l;
    double s0 = 1e30, s1 = -1e30, t0 = 1e30, t1 = -1e30;
    for (int i = 0; i < b->lot.n; ++i) {
        const double px = b->lot.v[i].x - a.x, pz = b->lot.v[i].z - a.z, s = px * ux + pz * uz, t = -px * uz + pz * ux;
        s0 = fmin(s0, s); s1 = fmax(s1, s); t0 = fmin(t0, t); t1 = fmax(t1, t);
    }
    *w = s1 - s0;
    *d = t1 - t0;
}

static int home_find(double x, double z, int around) {
    PlanArea *pa = (PlanArea *)malloc(sizeof(PlanArea));
    if (!pa) fatal("out of memory finding home sites");
    const DVec2 home = plan_town_centre(0, 0);
    int shown = 0;
    for (int ray = 0; ray < (around ? 1 : 16) && shown < 40; ++ray) {
        const double th = ray * 2.0 * 3.14159265358979 / 16.0, dx = cos(th), dz = sin(th);
        /* out along the ray to the fringe's inner half (fringe 0.2 to 0.7), where the suburbs go, every 150 m */
        const double far = around ? 600.0 : dlen(home) + plan_home_reach() + 3000.0;
        for (double r = 0.0; r <= far; r += 150.0) {
            const double px = around ? x + r * dx : home.x + r * dx, pz = around ? z + r * dz : home.z + r * dz;
            const float fr = plan_fringe(px, pz);
            if (!around && fr < 0.2f) continue;
            if (!around && fr > 0.7f) break;
            Block b;
            if (!hm_block_at(pa, px, pz, &b) || b.zone != ZONE_SUBURB) continue;
            const int f = hm_frontage(&b);
            if (f < 0) continue;
            double w, d;
            hm_lot_size(&b, f, &w, &d);
            if (w < 60.0 || d < 30.0) continue;
            const DVec2 c = poly_centroid(&b.lot);
            printf("  suburb lot %.0f x %.0f m (%s frontage), fringe %.2f, affluence %.2f, density %.2f at (%.1f, %.1f)\n", w, d,
                   hm_road(b.lot.e[f].cls), plan_fringe(c.x, c.z), plan_affluence(c.x, c.z), b.density, c.x, c.z);
            shown++;
            break;   /* one a ray */
        }
        if (around) for (double a = 0.5; a < 6.3 && shown < 12; a += 0.5) {
            const double px = x + 150.0 * cos(a), pz = z + 150.0 * sin(a);
            Block b;
            if (!hm_block_at(pa, px, pz, &b) || b.zone != ZONE_SUBURB || hm_frontage(&b) < 0) continue;
            const DVec2 c = poly_centroid(&b.lot);
            printf("  suburb lot at (%.1f, %.1f), fringe %.2f\n", c.x, c.z, plan_fringe(c.x, c.z));
            shown++;
        }
    }
    free(pa);
    printf("%d candidates\n", shown);
    return 0;
}

/* ------------------------------------------------------------ HM11: the suburb gate --- */

/* A spot over the carriageway in front of block b's frontage (its middle, 6 m out from the lot: past the pavement, about
 * the lane's middle), and the street's direction there. 0 if the block has no street frontage. */
static int gate_street(const Block *b, double *x, double *z, double *ux, double *uz) {
    const int f = hm_frontage(b);
    if (f < 0) return 0;
    const DVec2 a = b->lot.v[f], c = b->lot.v[(f + 1) % b->lot.n], m = poly_centroid(&b->lot);
    const double l = hypot(c.x - a.x, c.z - a.z), mx = 0.5 * (a.x + c.x), mz = 0.5 * (a.z + c.z);
    double nx = -(c.z - a.z) / l, nz = (c.x - a.x) / l;
    if (nx * (mx - m.x) + nz * (mz - m.z) < 0.0) { nx = -nx; nz = -nz; }
    *x = mx + nx * 6.0; *z = mz + nz * 6.0;
    *ux = (c.x - a.x) / l; *uz = (c.z - a.z) / l;
    return 1;
}

/* The first suburb block (lot) round (x, z): a spiral of probes out to 60 m, so a point on a road still finds its block. */
static int gate_block_near(PlanArea *pa, double x, double z, Block *out) {
    for (double r = 0.0; r <= 60.0; r += 15.0)
        for (int k = 0; k < (r > 0.0 ? 8 : 1); ++k) {
            const double a = k * 0.785398;
            if (hm_block_at(pa, x + r * cos(a), z + r * sin(a), out) && out->zone == ZONE_SUBURB && hm_frontage(out) >= 0) return 1;
        }
    return 0;
}

static void gate_view(const char *name, double ex, double ez, double eye, double tx, double ty, double tz, const char *note) {
    const double d = hypot(tx - ex, tz - ez);
    printf("view %s --cam %.2f %.2f %.1f %.1f %.2f   (%s)\n", name, ex, ez, atan2(tx - ex, -(tz - ez)) * 57.2958,
           atan2(ty - eye, d) * 57.2958, eye, note);
}

/* A street view: from the street in front of the block round (x, z), looking along it (the way with more of the block
 * ahead: toward the side of (x, z)'s chunk the frontage's middle lies from); 0 if no suburb block is near. */
static int gate_street_view(PlanArea *pa, const char *name, double x, double z, const char *note) {
    Block b;
    double sx, sz, ux, uz;
    if (!gate_block_near(pa, x, z, &b) || !gate_street(&b, &sx, &sz, &ux, &uz)) return 0;
    const DVec2 c = poly_centroid(&b.lot);
    if ((c.x - sx) * ux + (c.z - sz) * uz < 0.0) { ux = -ux; uz = -uz; }
    /* back 25 m along the street, so the frontage and the street beyond it are ahead */
    sx -= 25.0 * ux; sz -= 25.0 * uz;
    const double g = city_ground_y(sx, sz), eye = g + 1.7;
    gate_view(name, sx, sz, eye, sx + 100.0 * ux, city_ground_y(sx + 100.0 * ux, sz + 100.0 * uz) + 1.7, sz + 100.0 * uz, note);
    return 1;
}

typedef struct GateChunk {
    int cx, cz, ray, nhome, parts;
    double baseMs, homesMs;
    uint32_t baseTris, homesTris, kit;
} GateChunk;

static int gate_cmp_ms(const void *a, const void *b) {
    const double x = ((const GateChunk *)a)->baseMs + ((const GateChunk *)a)->homesMs, y = ((const GateChunk *)b)->baseMs + ((const GateChunk *)b)->homesMs;
    return x < y ? 1 : x > y ? -1 : 0;
}

static double gate_pct(double *v, int n, double p) {   /* v sorted ascending */
    if (n <= 0) return 0.0;
    int i = (int)floor(p * (n - 1) + 0.5);
    return v[i < 0 ? 0 : i >= n ? n - 1 : i];
}

static int gate_cmp_d(const void *a, const void *b) { const double x = *(const double *)a, y = *(const double *)b; return x < y ? -1 : x > y; }

static void gate_spread(const char *what, const GateChunk *C, int n, int which) {
    double *v = (double *)malloc(sizeof(double) * (n ? n : 1)), sum = 0.0;
    for (int i = 0; i < n; ++i) {
        const GateChunk *g = &C[i];
        v[i] = which == 0 ? g->baseMs : which == 1 ? g->homesMs : which == 2 ? g->baseMs + g->homesMs
             : which == 3 ? (double)g->homesTris : which == 4 ? (double)g->kit : which == 5 ? (double)g->nhome
             : which == 6 ? (double)g->homesTris * sizeof(Vertex) * 3.0 / (1024.0 * 1024.0) : (double)g->baseTris;
        sum += v[i];
    }
    qsort(v, n, sizeof(double), gate_cmp_d);
    printf("  %-34s mean %8.1f  median %8.1f  p90 %8.1f  p99 %8.1f  most %8.1f\n", what, n ? sum / n : 0.0, gate_pct(v, n, 0.5),
           gate_pct(v, n, 0.9), gate_pct(v, n, 0.99), n ? v[n - 1] : 0.0);
    free(v);
}

static int home_gate(int rays) {
    PlanArea *pa = (PlanArea *)malloc(sizeof(PlanArea));
    if (!pa) fatal("out of memory surveying the suburbs");
    const DVec2 home = plan_town_centre(0, 0);
    enum { MAXC = 4096 };
    static GateChunk C[MAXC];
    int n = 0, probed = 0;
    double gateMs = 0.0;
    uint64_t homesFp = 0xcbf29ce484222325ULL;   /* the homes layers' vertices, kit and lamps: a refactor must keep it */
    /* 1. the ring's chunks: along each ray from where the last block ends, inward 4 km, a chunk every CHUNK_SIZE; each built
     * once as the streamer's workers build it (the base layer, then the homes layer's parts in one mesh), timed */
    for (int ray = 0; ray < rays; ++ray) {
        const double th = (ray + 0.5) * 2.0 * 3.14159265358979 / rays, dx = cos(th), dz = sin(th), end = ray_end(pa, home, dx, dz, 1);
        for (double r = end; r > end - 4000.0 && r > 0.0 && n < MAXC; r -= CHUNK_SIZE) {
            const int cx = (int)floor((home.x + r * dx) / CHUNK_SIZE), cz = (int)floor((home.z + r * dz) / CHUNK_SIZE);
            int dup = 0;
            for (int i = 0; i < n && !dup; ++i) dup = C[i].cx == cx && C[i].cz == cz;
            if (dup) continue;
            probed++;
            Mesh m;
            memset(&m, 0, sizeof(m));
            clock_t t0 = clock();
            city_build_mesh(cx, cz, &m);
            const double baseMs = 1000.0 * (double)(clock() - t0) / CLOCKS_PER_SEC;
            const uint32_t nh = m.nhome, bt = m.count / 3;
            mesh_free(&m);
            if (!nh) continue;
            GateChunk *g = &C[n++];
            g->cx = cx; g->cz = cz; g->ray = ray; g->nhome = (int)nh; g->baseMs = baseMs; g->baseTris = bt;
            memset(&m, 0, sizeof(m));
            t0 = clock();
            city_build_homes(cx, cz, &m);
            g->homesMs = 1000.0 * (double)(clock() - t0) / CLOCKS_PER_SEC;
            g->homesTris = m.count / 3; g->kit = m.nkit; g->parts = m.homeParts;
            homesFp = fnv_mesh(&m, homesFp);
            homesFp = fnv(m.kit, (size_t)m.nkit * sizeof(KitInst), homesFp);
            homesFp = fnv(m.lsrc, (size_t)m.nlsrc * sizeof(CityLight), homesFp);
            gateMs += baseMs + g->homesMs;
            mesh_free(&m);
        }
    }
    printf("the suburb gate (HM11): %d chunks probed along %d rays, %d with houses (built in %.1f s); the homes layers' fingerprint %016llx\n",
           probed, rays, n, gateMs / 1000.0, (unsigned long long)homesFp);
    gate_spread("base layer built in (ms)", C, n, 0);
    gate_spread("homes layer built in (ms)", C, n, 1);
    gate_spread("a chunk in all (ms)", C, n, 2);
    gate_spread("houses whose far shells it holds", C, n, 5);
    gate_spread("base layer triangles", C, n, 7);
    gate_spread("homes layer triangles", C, n, 3);
    gate_spread("homes layer MB", C, n, 6);
    gate_spread("kit instances", C, n, 4);
    {   /* the budget is 30 ms a chunk of 60 houses: by house */
        double worst = 0.0;
        int wi = -1, over = 0;
        for (int i = 0; i < n; ++i) {
            const double t = C[i].baseMs + C[i].homesMs;
            if (t > 30.0 * fmax(1.0, C[i].nhome / 60.0)) over++;
            if (C[i].nhome >= 10 && t / C[i].nhome > worst) { worst = t / C[i].nhome; wi = i; }
        }
        printf("  over the budget (30 ms a chunk, scaled past 60 houses): %d of %d; the most a house %.2f ms (chunk %d,%d)\n", over, n,
               worst, wi >= 0 ? C[wi].cx : 0, wi >= 0 ? C[wi].cz : 0);
    }
    GateChunk *S = (GateChunk *)malloc(sizeof(GateChunk) * (n ? n : 1));
    memcpy(S, C, sizeof(GateChunk) * n);
    qsort(S, n, sizeof(GateChunk), gate_cmp_ms);
    for (int i = 0; i < n && i < 6; ++i)
        printf("  slowest %d: chunk (%d,%d) at (%.0f, %.0f): base %.0f ms + homes %.0f ms, %d houses, %u + %u triangles, %u kit, %d parts\n", i + 1,
               S[i].cx, S[i].cz, (S[i].cx + 0.5) * CHUNK_SIZE, (S[i].cz + 0.5) * CHUNK_SIZE, S[i].baseMs, S[i].homesMs, S[i].nhome,
               S[i].baseTris, S[i].homesTris, S[i].kit, S[i].parts);
    {   /* where a homes layer's time goes, over every chunk (built again, warm): the plan and the rows gathered, the rows'
         * graphs (city_home_row and their ground), and the rest (shells, kit, lamps, the street's lines) */
        double tPlan = 0.0, tGraph = 0.0, tAll = 0.0, gBlocks = 0.0, gMost = 0.0;
        int rows = 0, owned = 0, gMostC = -1;
        for (int i = 0; i < n; ++i) {
            ChunkGen cg;
            clock_t t0 = clock();
            chunk_gen_init(&cg, C[i].cx, C[i].cz, 25.0, 0.0, 0.0);
            chunk_gen_homes(&cg);
            const clock_t t1 = clock();
            double gb = 0.0;
            for (int ri = 0; ri < cg.nhrow; ++ri) {
                rows++;
                if (!chunk_gen_owns_home(&cg, ri)) continue;
                owned++;
                const clock_t r0 = clock();
                const HGraph *G = chunk_gen_home(&cg, ri);
                const double ms = 1000.0 * (double)(clock() - r0) / CLOCKS_PER_SEC;
                if (home_arch_block(cg.hplot[cg.hrow[ri].first].arch)) gb += ms;
                if (ms > gMost) { gMost = ms; gMostC = i; }
                (void)G;
            }
            const clock_t t2 = clock();
            chunk_gen_free(&cg);
            Mesh m;
            memset(&m, 0, sizeof(m));
            const clock_t t3 = clock();
            city_build_homes(C[i].cx, C[i].cz, &m);
            tAll += 1000.0 * (double)(clock() - t3) / CLOCKS_PER_SEC;
            mesh_free(&m);
            tPlan += 1000.0 * (double)(t1 - t0) / CLOCKS_PER_SEC;
            tGraph += 1000.0 * (double)(t2 - t1) / CLOCKS_PER_SEC;
            gBlocks += gb;
        }
        printf("  a homes layer, warm, on average: %.1f ms in all; the plan and its rows %.1f ms, the owned rows' graphs %.1f ms (blocks' %.1f),"
               " the rest %.1f ms; %.1f rows gathered, %.1f owned; the slowest graph %.0f ms (chunk %d,%d)\n",
               n ? tAll / n : 0.0, n ? tPlan / n : 0.0, n ? tGraph / n : 0.0, n ? gBlocks / n : 0.0, n ? (tAll - tPlan - tGraph) / n : 0.0,
               n ? (double)rows / n : 0.0, n ? (double)owned / n : 0.0, gMost, gMostC >= 0 ? C[gMostC].cx : 0, gMostC >= 0 ? C[gMostC].cz : 0);
    }
    free(S);

    /* 2. the views. The densest street: the chunk whose homes layer holds the most triangles and kit */
    int di = -1;
    double best = -1.0;
    for (int i = 0; i < n; ++i) {
        const double w = C[i].homesTris + 40.0 * C[i].kit;
        if (w > best) { best = w; di = i; }
    }
    int views = 0;
    if (di >= 0) {
        const GateChunk *g = &C[di];
        const double x = (g->cx + 0.5) * CHUNK_SIZE, z = (g->cz + 0.5) * CHUNK_SIZE, gy = city_ground_y(x, z);
        const double th = (g->ray + 0.5) * 2.0 * 3.14159265358979 / rays, dx = cos(th), dz = sin(th);
        char note[160];
        snprintf(note, sizeof(note), "the densest chunk (%d,%d): %u + %u triangles, %u kit, %d houses", g->cx, g->cz, g->baseTris, g->homesTris, g->kit, g->nhome);
        views += gate_street_view(pa, "gate_street", x, z, note);
        /* from the air: low (150 m out toward the edge, 90 m up: the most near shells in view), high (600 m out, 300 m up, in
         * over the ring to the estates) and along the ring (200 m up, looking along it, where the most far shells are) */
        gate_view("gate_air_low", x + 150.0 * dx, z + 150.0 * dz, gy + 90.0, x, gy, z, "150 m out, 90 m up over the densest chunk");
        gate_view("gate_air_high", x + 600.0 * dx, z + 600.0 * dz, gy + 300.0, x - 400.0 * dx, gy, z - 400.0 * dz, "600 m out, 300 m up, in over the ring");
        gate_view("gate_air_along", x, z, gy + 200.0, x - 1500.0 * dz, gy, z + 1500.0 * dx, "200 m up, along the ring");
        views += 3;
    }
    {   /* on a rise: a suburb street standing highest over a dense suburb chunk 300-1200 m off (a hill in the ring looking
         * down over the houses), weighed by how many houses the chunk below holds */
        int ri = -1, rj = -1;
        double rbest = -1e30, rise = 0.0;
        for (int i = 0; i < n; ++i) {
            if (C[i].nhome < 25) continue;   /* the view's target: a chunk full of houses */
            const double x = (C[i].cx + 0.5) * CHUNK_SIZE, z = (C[i].cz + 0.5) * CHUNK_SIZE, g = city_ground_y(x, z);
            for (int j = 0; j < n; ++j) {
                const double ex = (C[j].cx + 0.5) * CHUNK_SIZE, ez = (C[j].cz + 0.5) * CHUNK_SIZE, d = hypot(ex - x, ez - z);
                if (d < 300.0 || d > 1200.0) continue;
                const double h = city_ground_y(ex, ez) - g, s = h / d;   /* the slope down to it: steeper is a better look over it */
                if (h > 15.0 && s * sqrt((double)C[i].nhome) > rbest) { rbest = s * sqrt((double)C[i].nhome); ri = i; rj = j; rise = h; }
            }
        }
        if (ri >= 0) {
            const double x = (C[ri].cx + 0.5) * CHUNK_SIZE, z = (C[ri].cz + 0.5) * CHUNK_SIZE;
            const double jx = (C[rj].cx + 0.5) * CHUNK_SIZE, jz = (C[rj].cz + 0.5) * CHUNK_SIZE;
            Block b;
            double sx = jx, sz = jz, ux, uz;
            if (gate_block_near(pa, jx, jz, &b)) gate_street(&b, &sx, &sz, &ux, &uz);
            const double eye = city_ground_y(sx, sz) + 1.7;
            char note[160];
            snprintf(note, sizeof(note), "on a rise: %.0f m over chunk (%d,%d)'s %d houses, %.0f m off", rise, C[ri].cx, C[ri].cz, C[ri].nhome, hypot(x - sx, z - sz));
            gate_view("gate_rise", sx, sz, eye, x, city_ground_y(x, z), z, note);
            gate_view("gate_rise_up", sx, sz, eye + 30.0, x, city_ground_y(x, z), z, "on the rise, 30 m up");
            views += 2;
        } else printf("view gate_rise: no suburb street stands 15 m over a chunk of houses\n");
    }

    /* 3. the inner pockets (as check_suburbs finds them): the largest and a middling one, from the street, from a tower's
     * height (45 m up over the estates next to it) and from the air */
    enum { MAXP = 4096 };
    static DVec2 pc[MAXP];
    static double parea[MAXP];
    static int parent[MAXP];
    int np = 0;
    const double H = 5000.0, T = 500.0;
    for (double tz = home.z - H; tz < home.z + H; tz += T)
        for (double tx = home.x - H; tx < home.x + H; tx += T) {
            plan_area(tx, tz, tx + T, tz + T, pa);
            for (int i = 0; i < pa->nblocks; ++i) {
                const Block *b = &pa->blocks[i];
                const DVec2 c = poly_centroid(&b->curb);
                if (c.x < tx || c.x >= tx + T || c.z < tz || c.z >= tz + T || b->lot.n < 3) continue;
                if (plan_edge_depth(c.x, c.z) < plan_suburb_depth(c.x, c.z) || b->zone != ZONE_SUBURB || np >= MAXP) continue;
                pc[np] = poly_centroid(&b->lot); parea[np] = poly_area(&b->lot); parent[np] = np; np++;
            }
        }
    for (int i = 0; i < np; ++i)
        for (int j = i + 1; j < np; ++j) {
            if (dlen(dsub(pc[i], pc[j])) > 300.0) continue;
            int a = i, b = j;
            while (parent[a] != a) a = parent[a];
            while (parent[b] != b) b = parent[b];
            if (a != b) parent[b] = a;
        }
    enum { MAXR = 512 };
    int root[MAXR], cnt[MAXR], nr = 0;
    for (int i = 0; i < np && nr < MAXR; ++i) {
        int r = i;
        while (parent[r] != r) r = parent[r];
        parent[i] = r;
        if (r != i) continue;
        root[nr] = r; cnt[nr] = 0; nr++;
    }
    for (int i = 0; i < np; ++i)
        for (int k = 0; k < nr; ++k) if (parent[i] == root[k]) { cnt[k]++; break; }
    /* the largest, and one near the median of those with 3 blocks or more */
    int big = -1, mid = -1;
    {
        int order[MAXR], no = 0;
        for (int k = 0; k < nr; ++k) {
            if (big < 0 || cnt[k] > cnt[big]) big = k;
            if (cnt[k] >= 3) order[no++] = k;
        }
        for (int a = 1; a < no; ++a) for (int b = a; b > 0 && cnt[order[b]] < cnt[order[b - 1]]; --b) { int t = order[b]; order[b] = order[b - 1]; order[b - 1] = t; }
        if (no > 1) mid = order[no / 2] == big ? order[no / 2 - 1] : order[no / 2];
    }
    printf("  inner pockets within %.0f km: %d of %d blocks; the largest %d blocks, the middling one shown %d\n", H / 1000.0, nr, np,
           big >= 0 ? cnt[big] : 0, mid >= 0 ? cnt[mid] : 0);
    for (int q = 0; q < 2; ++q) {
        const int k = q ? mid : big;
        if (k < 0) continue;
        double ax = 0.0, az = 0.0, aa = 0.0, rad = 0.0;
        for (int i = 0; i < np; ++i) if (parent[i] == root[k]) { ax += pc[i].x * parea[i]; az += pc[i].z * parea[i]; aa += parea[i]; }
        ax /= aa; az /= aa;
        for (int i = 0; i < np; ++i) if (parent[i] == root[k]) rad = fmax(rad, hypot(pc[i].x - ax, pc[i].z - az));
        /* its block nearest its middle */
        int bi = -1;
        double bd = 1e30;
        for (int i = 0; i < np; ++i) if (parent[i] == root[k] && hypot(pc[i].x - ax, pc[i].z - az) < bd) { bd = hypot(pc[i].x - ax, pc[i].z - az); bi = i; }
        /* the way out to the nearest estate (the centre's side: the towers stand that way) */
        const double ox = home.x - ax, oz = home.z - az, ol = fmax(hypot(ox, oz), 1.0), ux = ox / ol, uz = oz / ol;
        const double gy = city_ground_y(ax, az);
        char nm[64], note[128];
        snprintf(note, sizeof(note), "pocket of %d blocks at (%.0f, %.0f), %.0f m across, %.1f km from the centre", cnt[k], ax, az, 2.0 * rad + 100.0, ol / 1000.0);
        snprintf(nm, sizeof(nm), "gate_pocket%d_street", q + 1);
        views += gate_street_view(pa, nm, pc[bi].x, pc[bi].z, note);
        /* a tower's top floor at the pocket's edge (60 m up, its nearest blocks' side toward the centre), looking in and down */
        snprintf(nm, sizeof(nm), "gate_pocket%d_tower", q + 1);
        const double td = 0.5 * rad + 120.0, tx = ax + td * ux, tz = az + td * uz;
        gate_view(nm, tx, tz, city_ground_y(tx, tz) + 60.0, ax, gy, az, "60 m up at its edge (a tower's top floor), looking in");
        /* from the air: 350 m up, out from it away from the centre, looking down on it with the towers beyond */
        snprintf(nm, sizeof(nm), "gate_pocket%d_air", q + 1);
        gate_view(nm, ax - (rad + 300.0) * ux, az - (rad + 300.0) * uz, gy + 350.0, ax, gy, az, "350 m up, out from it, the centre beyond");
        views += 2;
    }
    printf("%d views\n", views);
    free(pa);
    return 0;
}

/* HM8a (the user's check of the traced stairwell): houses' glass stair towers as the city builds them (no style forced),
 * from a spiral of chunks round (x, z), each with a view from across its street, looked up at; up to n */
static int home_towers(double x, double z, int n) {
    const int kx0 = (int)floor(x / CHUNK_SIZE), kz0 = (int)floor(z / CHUNK_SIZE);
    static HomeInsertView iv[256];
    static const char *const WALLS[4] = { "front", "back", "side", "side" };
    int shown = 0, chunks = 0;
    for (int ring = 0; ring <= 40 && shown < n; ++ring)
        for (int j = -ring; j <= ring && shown < n; ++j)
            for (int i = -ring; i <= ring && shown < n; ++i) {
                if (abs(i) != ring && abs(j) != ring) continue;
                ++chunks;
                const int m = city_home_inserts(kx0 + i, kz0 + j, iv, 256);
                for (int q = 0; q < m && shown < n; ++q) {
                    const HomeInsertView *v = &iv[q];
                    if (v->kind != HI_TOWER || v->face != HIF_GLASS) continue;
                    const double gy = city_ground_y(v->x, v->z), eye0 = gy + SIDEWALK_HEIGHT + 1.68, vy = v->y - 0.2 * v->h;
                    const int sideways = v->wall == HIW_WEST || v->wall == HIW_EAST;
                    const double dl = hypot(v->fnx + 0.84 * v->nx, v->fnz + 0.84 * v->nz);
                    const double vnx = sideways ? (v->fnx + 0.84 * v->nx) / dl : v->nx, vnz = sideways ? (v->fnz + 0.84 * v->nz) / dl : v->nz;
                    const double past = sideways ? v->street + 0.6 : v->ground ? v->yard + 0.6 : 0.0;
                    const double tx = sideways ? v->x + v->fnx * past : v->x + vnx * past, tz = sideways ? v->z + v->fnz * past : v->z + vnz * past;
                    char name[32];
                    snprintf(name, sizeof(name), "glass_tower%d", shown);
                    if (!sl_view(name, tx, vy, tz, vnx, vnz, fmax(10.0, 6.6 * v->w), gy, fmax(0.0, fmin(4.5, vy - eye0 - 1.0)), 1)) continue;
                    printf("  (%s, %.1f x %.1f m, against the house's %s, at %.1f %.1f)\n", home_style_name(v->style), v->w, v->h,
                           WALLS[v->wall & 3], v->x, v->z);
                    shown++;
                }
            }
    printf("%d glass stair towers in %d chunks round (%.0f, %.0f)\n", shown, chunks, x, z);
    return 0;
}

/* Along rays out from the home city's centre: the zone every 250 m (one letter: C core, c centre, e estate,
 * i industrial, p park, r rural, S suburb, . unbuilt) and the depth inside the built edge every 2 km. */
static int home_rays(int rays) {
    static const char Z[ZONE_COUNT] = { 'C', 'c', 'e', 'i', 'p', 'r', 'S' };
    PlanArea *pa = (PlanArea *)malloc(sizeof(PlanArea));
    if (!pa) fatal("out of memory");
    const DVec2 home = plan_town_centre(0, 0);
    const double far = dlen(home) + plan_home_reach() + 3000.0;
    for (int ray = 0; ray < rays; ++ray) {
        const double th = (ray + 0.5) * 2.0 * 3.14159265358979 / rays, dx = cos(th), dz = sin(th);
        char line[1024];
        int n = 0, built = 0;
        for (double r = 0.0; r <= far && n < 1000; r += 250.0) {
            Block b;
            const double px = home.x + r * dx, pz = home.z + r * dz;
            line[n++] = hm_block_at(pa, px, pz, &b) ? Z[b.zone] : plan_city_edge(px, pz) < 0.0 ? ',' : '.';
            if (line[n - 1] != '.' && line[n - 1] != ',') built = n;
        }
        line[built] = 0;
        printf("%5.1f deg: %s\n", th * 57.2958, line);
    }
    free(pa);
    return 0;
}

/* The land in from the city's edge, by real distance: along `rays` rays from
 * the home centre, from where the last block ends (ray_end), each block whose
 * centre lies within 300 m of the ray counted once by its lot's area into the
 * 500 m band its centre falls in. Fills share[band][zone] (of the band's
 * land) and, for each ray, how deep its houses reach: the innermost band
 * still mostly (half or more) suburb, counting in from the edge. */
#define RING_BANDS 16
static double g_ringS[RING_BANDS], g_ringN[RING_BANDS];   /* the edge measure's depth (plan_edge_depth) summed per band, and how many */
static void ring_survey(int rays, double share[RING_BANDS][ZONE_COUNT], double *depthMean, double *depthMin, double *depthMax) {
    PlanArea *pa = (PlanArea *)malloc(sizeof(PlanArea));
    if (!pa) fatal("out of memory surveying the ring");
    const DVec2 home = plan_town_centre(0, 0);
    double land[RING_BANDS][ZONE_COUNT];
    memset(land, 0, sizeof(land));
    *depthMean = 0.0; *depthMin = 1e30; *depthMax = 0.0;
    uint32_t *seen = (uint32_t *)malloc(sizeof(uint32_t) * 65536);
    for (int ray = 0; ray < rays; ++ray) {
        const double th = (ray + 0.5) * 2.0 * 3.14159265358979 / rays, dx = cos(th), dz = sin(th);
        const double end = ray_end(pa, home, dx, dz, 1);
        double ray_land[RING_BANDS][ZONE_COUNT];
        memset(ray_land, 0, sizeof(ray_land));
        int nseen = 0;
        for (double r = end; r > end - 500.0 * RING_BANDS && r > 0.0; r -= 400.0) {
            const double px = home.x + r * dx, pz = home.z + r * dz;
            plan_area(px - 300.0, pz - 300.0, px + 300.0, pz + 300.0, pa);
            for (int i = 0; i < pa->nblocks; ++i) {
                const Block *b = &pa->blocks[i];
                if (b->lot.n < 3) continue;
                const DVec2 c = poly_centroid(&b->lot);
                const double along = (c.x - home.x) * dx + (c.z - home.z) * dz, across = fabs(-(c.x - home.x) * dz + (c.z - home.z) * dx);
                const int band = (int)floor((end - along) / 500.0);
                if (across > 300.0 || band < 0 || band >= RING_BANDS) continue;
                int dup = 0;
                for (int k = 0; k < nseen && !dup; ++k) dup = seen[k] == b->seed;
                if (dup || nseen >= 65536) continue;
                seen[nseen++] = b->seed;
                ray_land[band][b->zone] += poly_area(&b->lot);
                g_ringS[band] += plan_edge_depth(c.x, c.z);
                g_ringN[band] += 1.0;
            }
        }
        int deepest = -1;
        for (int k = 0; k < RING_BANDS; ++k) {
            double all = 0.0;
            for (int z = 0; z < ZONE_COUNT; ++z) { all += ray_land[k][z]; land[k][z] += ray_land[k][z]; }
            if (all > 0.0 && ray_land[k][ZONE_SUBURB] >= 0.5 * all) deepest = k;
        }
        const double depth = 500.0 * (deepest + 1);
        *depthMean += depth / rays;
        *depthMin = fmin(*depthMin, depth);
        *depthMax = fmax(*depthMax, depth);
    }
    for (int k = 0; k < RING_BANDS; ++k) {
        double all = 0.0;
        for (int z = 0; z < ZONE_COUNT; ++z) all += land[k][z];
        for (int z = 0; z < ZONE_COUNT; ++z) share[k][z] = all > 0.0 ? land[k][z] / all : 0.0;
    }
    free(seen);
    free(pa);
}

static int home_ring(int rays) {
    double share[RING_BANDS][ZONE_COUNT], mean, lo, hi;
    ring_survey(rays, share, &mean, &lo, &hi);
    printf("land in from the edge (%d rays), %% by zone:\n   km    core centre estate  indus   park  rural suburb\n", rays);
    for (int k = 0; k < RING_BANDS; ++k) {
        printf("  %4.1f", 0.5 * k);
        for (int z = 0; z < ZONE_COUNT; ++z) printf(" %6.0f", 100.0 * share[k][z]);
        printf("   (measure %.0f m)\n", g_ringN[k] > 0.0 ? g_ringS[k] / g_ringN[k] : 0.0);
    }
    printf("houses reach %.1f km in (%.1f to %.1f)\n", mean / 1000.0, lo / 1000.0, hi / 1000.0);
    return 0;
}

/* HM7b1a: the back lanes, by region (each forced over the home city's ring in turn: city_home_force_region). For each,
 * the suburb blocks found along rays through the ring: the share with a lane (the plan draws the region's share of leaves,
 * plots.c drops a lane too shallow or deep), widths, surfaces, open mouths and gated ones. Checked on every lane: no plot
 * stands in its band, each open mouth is clear of plots a metre into the lane, Britain's lane rows are pre-war terraces. */
/* HM9a2a: two facets of one horseshoe (their plots overlap where they meet, by design: the mitres cut them) */
static int chain_mates(const HomePlot *a, const HomePlot *b) { return a->facet && b->facet && a->chain == b->chain; }

static int lane_rect_overlap(const DVec2 c0, DVec2 a0, double ha0, double hb0, const DVec2 c1, DVec2 a1, double ha1, double hb1) {
    const DVec2 b0 = dv(-a0.z, a0.x), b1 = dv(-a1.z, a1.x), ax[4] = { a0, b0, a1, b1 };
    const DVec2 d = dsub(c1, c0);
    for (int k = 0; k < 4; ++k) {
        const double r0 = ha0 * fabs(ddot(a0, ax[k])) + hb0 * fabs(ddot(b0, ax[k])), r1 = ha1 * fabs(ddot(a1, ax[k])) + hb1 * fabs(ddot(b1, ax[k]));
        if (fabs(ddot(d, ax[k])) >= r0 + r1 - 0.02) return 0;
    }
    return 1;
}
static int home_lanes(int rays) {
    PlanArea *pa = (PlanArea *)malloc(sizeof(PlanArea));
    HomePlot *hp = (HomePlot *)malloc(sizeof(HomePlot) * HOME_MAX_PLOTS);
    uint32_t *seen = (uint32_t *)malloc(sizeof(uint32_t) * 8192);
    if (!pa || !hp || !seen) fatal("out of memory surveying the lanes");
    const DVec2 home = plan_town_centre(0, 0);
    printf("back lanes by region (%d rays through the home city's ring, each region forced):\n", rays);
    printf("  reg   blocks planned  lanes  width     open/lane gated  surfaces\n");
    int gchecked = 0;
    for (int reg = 0; reg < PLAN_REGION_COUNT; ++reg) {
        city_home_force_region(reg);
        int nseen = 0, blocks = 0, planned = 0, lanes = 0, mouths = 0, gated = 0, rows = 0, prewar = 0, fins[YF_COUNT] = { 0 }, drains = 0;
        double wsum = 0.0, wlo = 1e9, whi = 0.0;
        for (int ray = 0; ray < rays; ++ray) {
            const double th = (ray + 0.5) * 2.0 * 3.14159265358979 / rays, dx = cos(th), dz = sin(th);
            const double end = ray_end(pa, home, dx, dz, 1);
            for (double r = end - 300.0; r > end - 3300.0 && r > 0.0; r -= 500.0) {
                const double px = home.x + r * dx, pz = home.z + r * dz;
                plan_area(px - 150.0, pz - 150.0, px + 150.0, pz + 150.0, pa);
                for (int i = 0; i < pa->nblocks; ++i) {
                    const Block *b = &pa->blocks[i];
                    if (b->zone != ZONE_SUBURB || b->lot.n < 3) continue;
                    int dup = 0;
                    for (int k = 0; k < nseen && !dup; ++k) dup = seen[k] == b->seed;
                    if (dup || nseen >= 8192) continue;
                    seen[nseen++] = b->seed;
                    blocks++;
                    planned += b->back > 0.0f;
                    CityLane L;
                    if (!city_block_lane(b, &L)) continue;
                    lanes++;
                    wsum += L.w; wlo = fmin(wlo, L.w); whi = fmax(whi, L.w);
                    mouths += L.open[0] + L.open[1];
                    gated += L.gated;
                    fins[L.fin < YF_COUNT ? L.fin : 0]++;
                    drains += L.drain != 0;
                    CHECK(L.gated == 0 || reg == PLAN_REGION_UK, "a %s lane is gated", plan_region_code(reg));
                    /* the first few gated lanes' gates stand in their chunk's mesh, on the ground across the mouth (a draped
                     * mesh once raised them twice: buried 100 m down) */
                    for (int e = 0; e < 2 && L.gated && gchecked < 6; ++e) {
                        if (!L.open[e]) continue;
                        gchecked++;
                        const DVec2 c = dadd(dscale(dadd(L.m[e][0], L.m[e][1]), 0.5), dscale(L.d, e ? -0.15 : 0.15));
                        const int cx = (int)floor(c.x / CHUNK_SIZE), cz = (int)floor(c.z / CHUNK_SIZE);
                        const double gy = city_ground_y(c.x, c.z);
                        Mesh gm = { 0 };
                        city_build_mesh(cx, cz, &gm);
                        int steel = 0;
                        for (uint32_t q = 0; q < gm.count; ++q) {
                            const Vertex *v = &gm.v[q];
                            if (v->params[0] != MAT_METAL) continue;
                            const double vx = v->pos[0] + cx * (double)CHUNK_SIZE - c.x, vz = v->pos[2] + cz * (double)CHUNK_SIZE - c.z;
                            steel += fabs(ddot(dv(vx, vz), L.a)) < 0.5 * L.w + 0.05 && fabs(ddot(dv(vx, vz), L.d)) < 0.2 && v->pos[1] > gy - 0.1 && v->pos[1] < gy + 2.4;
                        }
                        /* (HM7b1c: the leaves are the kit's, turned when opened) */
                        int leaves = 0;
                        for (uint32_t q = 0; q < gm.nkit; ++q) {
                            const KitInst *k = &gm.kit[q];
                            const double vx = k->xf[3] + cx * (double)CHUNK_SIZE - c.x, vz = k->xf[11] + cz * (double)CHUNK_SIZE - c.z;
                            leaves += k->module == PMK_R_GATE_LANE && fabs(ddot(dv(vx, vz), L.d)) < 0.2 && k->xf[7] > gy - 0.1 && k->xf[7] < gy + 0.3;
                        }
                        mesh_free(&gm);
                        CHECK(steel >= 60 && leaves == 2, "block %08x: its lane's gate at (%.1f, %.1f) has %d steel vertices and %d leaves on the ground",
                              b->seed, c.x, c.z, steel, leaves);
                    }
                    const int n = city_block_plots(b, hp, HOME_MAX_PLOTS);
                    const DVec2 lc = dadd(L.o, dscale(L.d, 0.5 * (L.u0 + L.u1)));
                    for (int k = 0; k < n; ++k) {
                        const HomePlot *p = &hp[k];
                        const DVec2 t = dv(p->tx, p->tz), nn = dv(p->nx, p->nz);
                        const DVec2 pc = dadd(dv(p->ox, p->oz), dadd(dscale(t, 0.5 * (p->u0 + p->u1)), dscale(nn, 0.5 * p->depth)));
                        CHECK(!lane_rect_overlap(lc, L.d, 0.5 * (L.u1 - L.u0) + 1.0, 0.5 * L.w, pc, t, 0.5 * (p->u1 - p->u0), 0.5 * p->depth),
                              "block %08x: plot %d stands in its back lane", b->seed, k);
                        /* the lane's rows: backing onto it, their rear line on the band's side */
                        if (fabs(ddot(nn, L.a)) > 0.7) {
                            rows++;
                            prewar += p->arch == HOME_TERRACE && (p->style == HS_VICTORIAN || p->style == HS_GEORGIAN || p->style == HS_TENEMENT);
                        }
                        for (int e = 0; e < 2; ++e) {
                            if (!L.open[e]) continue;
                            const DVec2 mc = dscale(dadd(L.m[e][0], L.m[e][1]), 0.5), into = dscale(L.d, e ? -1.0 : 1.0);
                            const DVec2 q = dadd(mc, into);
                            const double ql = ddot(dsub(q, dv(p->ox, p->oz)), t), qn = ddot(dsub(q, dv(p->ox, p->oz)), nn);
                            CHECK(!(ql > p->u0 && ql < p->u1 && qn > 0.0 && qn < p->depth), "block %08x: plot %d stands across its lane's mouth", b->seed, k);
                        }
                    }
                }
            }
        }
        printf("  %-5s %6d %7.2f %6.2f  %.1f (%.1f-%.1f) %5.2f %5.2f ", plan_region_code(reg), blocks, blocks ? (double)planned / blocks : 0.0,
               blocks ? (double)lanes / blocks : 0.0, lanes ? wsum / lanes : 0.0, lanes ? wlo : 0.0, whi, lanes ? (double)mouths / lanes : 0.0,
               lanes ? (double)gated / lanes : 0.0);
        for (int f = 0; f < YF_COUNT; ++f) if (fins[f]) printf(" %s %.2f", home_finish_name(f), (double)fins[f] / lanes);
        if (drains) printf(", drains %.2f", (double)drains / lanes);
        if (reg == PLAN_REGION_UK) printf(", lane rows pre-war terraces %.2f", rows ? (double)prewar / rows : 0.0);
        printf("\n");
        CHECK(lanes > 0, "no %s suburb block has a back lane", plan_region_code(reg));
        if (reg == PLAN_REGION_UK) CHECK(rows > 0 && prewar >= 0.9 * rows, "Britain's lane rows: %d of %d pre-war terraces", prewar, rows);
    }
    city_home_force_region(-1);
    free(seen); free(hp); free(pa);
    printf("%d failure(s)\n", g_failures);
    return g_failures ? 1 : 0;
}

/* HM7b3 (survey): the backland: what a suburb block's lot leaves outside its plots and its lane, by region. The lot is
 * rasterised at 0.5 m in the block's lane frame (Block.bax); free cells form pieces (4-connected); each piece's area, the
 * largest rectangle in it (frame-aligned), whether it touches the lot's street edge or the lane. */
#define BL_CELL 0.5
#define BL_MAXN 640
static int bl_rect(const uint8_t *g, int nu, int nv, int comp, const int *lab, int *bw, int *bh) {
    /* the largest all-free rectangle of piece comp: histogram of runs, a stack per row */
    static int hgt[BL_MAXN], st[BL_MAXN + 1];
    int best = 0;
    *bw = *bh = 0;
    for (int u = 0; u < nu; ++u) hgt[u] = 0;
    for (int v = 0; v < nv; ++v) {
        for (int u = 0; u < nu; ++u) hgt[u] = (g[v * nu + u] && lab[v * nu + u] == comp) ? hgt[u] + 1 : 0;
        int sp = 0;
        for (int u = 0; u <= nu; ++u) {
            const int h = u < nu ? hgt[u] : 0;
            while (sp > 0 && hgt[st[sp - 1]] >= h) {
                const int hh = hgt[st[--sp]], w = sp > 0 ? u - st[sp - 1] - 1 : u;
                if (hh * w > best) { best = hh * w; *bw = w; *bh = hh; }
            }
            st[sp++] = u;
        }
    }
    return best;
}

static int home_backland(int rays) {
    PlanArea *pa = (PlanArea *)malloc(sizeof(PlanArea));
    HomePlot *hp = (HomePlot *)malloc(sizeof(HomePlot) * HOME_MAX_PLOTS);
    uint32_t *seen = (uint32_t *)malloc(sizeof(uint32_t) * 8192);
    uint8_t *g = (uint8_t *)malloc(BL_MAXN * BL_MAXN), *edge = (uint8_t *)malloc(BL_MAXN * BL_MAXN);
    int *lab = (int *)malloc(sizeof(int) * BL_MAXN * BL_MAXN), *q = (int *)malloc(sizeof(int) * BL_MAXN * BL_MAXN);
    if (!pa || !hp || !seen || !g || !edge || !lab || !q) fatal("out of memory surveying the backland");
    const DVec2 home = plan_town_centre(0, 0);
    printf("the backland by region (%d rays, each region forced): lot area outside plots and lane\n", rays);
    printf("  reg   blocks  lot ha  back%%   pieces>=150m2  w/ street  w/ lane   rect>=8x14  rect>=12x18  biggest rect\n");
    for (int reg = 0; reg < PLAN_REGION_COUNT; ++reg) {
        city_home_force_region(reg);
        int nseen = 0, blocks = 0, pieces = 0, pstreet = 0, plane = 0, r1 = 0, r2 = 0, bigw = 0, bigh = 0;
        double lotA = 0.0, backA = 0.0;
        for (int ray = 0; ray < rays; ++ray) {
            const double th = (ray + 0.5) * 2.0 * 3.14159265358979 / rays, dx = cos(th), dz = sin(th);
            const double end = ray_end(pa, home, dx, dz, 1);
            for (double r = end - 300.0; r > end - 3300.0 && r > 0.0; r -= 500.0) {
                const double px = home.x + r * dx, pz = home.z + r * dz;
                plan_area(px - 150.0, pz - 150.0, px + 150.0, pz + 150.0, pa);
                for (int i = 0; i < pa->nblocks; ++i) {
                    const Block *b = &pa->blocks[i];
                    if (b->zone != ZONE_SUBURB || b->lot.n < 3) continue;
                    int dup = 0;
                    for (int k = 0; k < nseen && !dup; ++k) dup = seen[k] == b->seed;
                    if (dup || nseen >= 8192) continue;
                    seen[nseen++] = b->seed;
                    const DVec2 a = dnorm(dv(b->bax, b->baz)), d = dv(-a.z, a.x);
                    double ua = 1e300, ub = -1e300, va = 1e300, vb = -1e300;
                    for (int k = 0; k < b->lot.n; ++k) {
                        ua = fmin(ua, ddot(b->lot.v[k], a)); ub = fmax(ub, ddot(b->lot.v[k], a));
                        va = fmin(va, ddot(b->lot.v[k], d)); vb = fmax(vb, ddot(b->lot.v[k], d));
                    }
                    const int nu = (int)ceil((ub - ua) / BL_CELL), nv = (int)ceil((vb - va) / BL_CELL);
                    if (nu > BL_MAXN || nv > BL_MAXN) continue;
                    blocks++;
                    const int n = city_block_plots(b, hp, HOME_MAX_PLOTS);
                    CityLane L;
                    const int lane = city_block_lane(b, &L);
                    for (int v = 0; v < nv; ++v)
                        for (int u = 0; u < nu; ++u) {
                            const DVec2 c = dadd(dscale(a, ua + (u + 0.5) * BL_CELL), dscale(d, va + (v + 0.5) * BL_CELL));
                            const int idx = v * nu + u;
                            g[idx] = 0; edge[idx] = 0; lab[idx] = -1;
                            if (!poly_contains(&b->lot, c.x, c.z, 0.0)) continue;
                            lotA += BL_CELL * BL_CELL;
                            /* by a street edge (within a cell of the lot's boundary) */
                            edge[idx] = !poly_contains(&b->lot, c.x, c.z, -BL_CELL * 1.5) ? 1 : 0;
                            int used = 0;
                            if (lane) {
                                const DVec2 o = dsub(c, L.o);
                                if (fabs(ddot(o, L.a)) < 0.5 * L.w + BL_CELL) { used = 1; edge[idx] = 2; }
                            }
                            for (int k = 0; k < n && !used; ++k) {
                                const HomePlot *p = &hp[k];
                                const double ou = (c.x - p->ox) * p->tx + (c.z - p->oz) * p->tz, on = (c.x - p->ox) * p->nx + (c.z - p->oz) * p->nz;
                                used = ou > p->u0 - 0.3 && ou < p->u1 + 0.3 && on > -0.3 && on < p->depth + 0.3;
                                if (used && p->arch == HOME_LOCKUP) edge[idx] = on > p->front ? 3 : 4;   /* (HM7b3: its garages, its court) */
                            }
                            if (!used) { g[idx] = 1; backA += BL_CELL * BL_CELL; }
                        }
                    /* pieces */
                    int nc = 0;
                    for (int s = 0; s < nu * nv; ++s) {
                        if (!g[s] || lab[s] >= 0) continue;
                        int qh = 0, qt = 0, cells = 0, st_ = 0, ln = 0;
                        q[qt++] = s; lab[s] = nc;
                        while (qh < qt) {
                            const int c = q[qh++], cu = c % nu, cv = c / nu;
                            cells++;
                            const int nbs[4] = { cu > 0 ? c - 1 : -1, cu < nu - 1 ? c + 1 : -1, cv > 0 ? c - nu : -1, cv < nv - 1 ? c + nu : -1 };
                            for (int k = 0; k < 4; ++k) {
                                const int o = nbs[k];
                                if (o < 0) continue;
                                if (edge[o] == 2) ln = 1;
                                if (g[o] && lab[o] < 0) { lab[o] = nc; q[qt++] = o; }
                            }
                            if (edge[c] == 1) st_ = 1;
                        }
                        const double A = cells * BL_CELL * BL_CELL;
                        if (A >= 150.0) {
                            pieces++; pstreet += st_; plane += ln;
                            int w, h;
                            bl_rect(g, nu, nv, nc, lab, &w, &h);
                            const double rw = fmin(w, h) * BL_CELL, rh = fmax(w, h) * BL_CELL;
                            r1 += rw >= 8.0 && rh >= 14.0;
                            r2 += rw >= 12.0 && rh >= 18.0;
                            if (rw * rh > bigw * BL_CELL * bigh * BL_CELL) { bigw = (int)(rw / BL_CELL); bigh = (int)(rh / BL_CELL); }
                        }
                        nc++;
                    }
                    /* BACKLAND_DUMP: the first blocks a region with any piece, as a picture (lot grey, plots dark, lane blue,
                     * free green, by an edge yellow) */
                    static int dumped[PLAN_REGION_COUNT];
                    if (getenv("BACKLAND_DUMP") && dumped[reg] < 6 && backA > 0.0 && nc > 0 && nu * nv > 4000) {
                        char fn[256];
                        snprintf(fn, sizeof fn, "%s/%s_%d.ppm", getenv("BACKLAND_DUMP"), plan_region_code(reg), dumped[reg]++);
                        FILE *f = fopen(fn, "wb");
                        if (f) {
                            fprintf(f, "P6 %d %d 255\n", nu, nv);
                            for (int v = 0; v < nv; ++v)
                                for (int u = 0; u < nu; ++u) {
                                    const int idx = v * nu + u;
                                    const DVec2 c = dadd(dscale(a, ua + (u + 0.5) * BL_CELL), dscale(d, va + (v + 0.5) * BL_CELL));
                                    unsigned char px[3] = { 0, 0, 0 };
                                    if (poly_contains(&b->lot, c.x, c.z, 0.0)) { px[0] = px[1] = px[2] = 70; }
                                    if (edge[idx] == 2) { px[0] = 40; px[1] = 80; px[2] = 200; }
                                    if (edge[idx] == 3) { px[0] = 220; px[1] = 40; px[2] = 40; }
                                    if (edge[idx] == 4) { px[0] = 230; px[1] = 140; px[2] = 60; }
                                    if (g[idx]) { px[0] = 60; px[1] = 190; px[2] = 70; }
                                    if (g[idx] && edge[idx] == 1) { px[0] = 230; px[1] = 210; px[2] = 50; }
                                    fwrite(px, 1, 3, f);
                                }
                            fclose(f);
                            printf("  dumped %s: block %08x at (%.0f, %.0f), %d x %d m\n", fn, b->seed, poly_centroid(&b->lot).x, poly_centroid(&b->lot).z,
                                   (int)(nu * BL_CELL), (int)(nv * BL_CELL));
                        }
                    }
                }
            }
        }
        printf("  %-5s %6d %7.1f %5.1f   %6d        %6d    %6d     %6d      %6d      %.0f x %.0f\n", plan_region_code(reg), blocks,
               lotA / 1e4, lotA > 0 ? 100.0 * backA / lotA : 0.0, pieces, pstreet, plane, r1, r2, bigw * BL_CELL, bigh * BL_CELL);
    }
    city_home_force_region(-1);
    free(q); free(lab); free(edge); free(g); free(seen); free(hp); free(pa);
    return 0;
}

/* HM7b3: the lock-ups by region (each forced over the home city's ring): the blocks with a row, rows, bays a row, their walls
 * and roofs and doors (the makes), the courts' lengths. Checked: a row's garages stand in no house's plot, the lane or
 * another row; its court's middle is in the lot; its graph builds a volume and its shell, near and far, has faces; its
 * court has a mouth on a street. The first rows' positions are printed (views for the captures). */
typedef struct LkFaces { int n, garage; } LkFaces;
/* a lock-up court's mouths (yards.c's lockup_mouths): its rectangle (the row's x, 0 to its doors) clipped to the convex lot,
 * the edges that lie on a street edge; then whether the block's crossings' drops leave it a crossover */
static int lk_court_crossed(const Block *b, const HomePlot *p0, const HomePlot *p1, int *mouths) {
    const DVec2 t = dv(p0->tx, p0->tz), nn = dv(p0->nx, p0->nz), o = dv(p0->ox, p0->oz);
    DVec2 a[24], q[24];
    int n = 4;
    a[0] = dadd(o, dscale(t, p0->u0)); a[1] = dadd(o, dscale(t, p1->u1));
    a[2] = dadd(a[1], dscale(nn, p0->front)); a[3] = dadd(a[0], dscale(nn, p0->front));
    const Poly *lot = &b->lot;
    double area = 0.0;
    for (int i = 0; i < lot->n; ++i) area += dcross(lot->v[i], lot->v[(i + 1) % lot->n]);
    const double sg = area >= 0.0 ? 1.0 : -1.0;
    for (int i = 0; i < lot->n && n >= 3; ++i) {
        const DVec2 p = lot->v[i], e = dsub(lot->v[(i + 1) % lot->n], p);
        int k = 0;
        for (int j = 0; j < n && k < 23; ++j) {
            const DVec2 c = a[j], d = a[(j + 1) % n];
            const double dc = sg * dcross(e, dsub(c, p)), dd = sg * dcross(e, dsub(d, p));
            if (dc >= 0.0) q[k++] = c;
            if ((dc >= 0.0) != (dd >= 0.0)) q[k++] = dadd(c, dscale(dsub(d, c), dc / (dc - dd)));
        }
        n = k;
        memcpy(a, q, sizeof(DVec2) * (size_t)n);
    }
    DVec2 mouth[8][2];
    uint8_t trim[8];
    int nm = 0;
    for (int i = 0; i < n && nm < 8; ++i) {
        const DVec2 c = a[i], d = a[(i + 1) % n], m = dscale(dadd(c, d), 0.5);
        if (dlen(dsub(d, c)) < 2.0) continue;
        for (int e = 0; e < lot->n; ++e) {
            if (lot->e[e].cls == ROAD_NONE || lot->e[e].bank) continue;
            const DVec2 v0 = lot->v[e], ev = dsub(lot->v[(e + 1) % lot->n], v0);
            const double u = ddot(dsub(m, v0), ev) / ddot(ev, ev);
            if (u < 0.0 || u > 1.0 || dlen(dsub(m, dadd(v0, dscale(ev, u)))) > 0.05) continue;
            mouth[nm][0] = c; mouth[nm][1] = d; trim[nm] = 1; nm++;
            break;
        }
    }
    *mouths = nm;
    if (!nm) return 0;
    static PlanArea pa;
    plan_area(b->x0 - 20.0, b->z0 - 20.0, b->x1 + 20.0, b->z1 + 20.0, &pa);
    DropKerb have[MAX_FRAME_DROPS], out[MAX_FRAME_DROPS];
    const int nh = city_block_drops(&pa, b, have, MAX_FRAME_DROPS);
    return city_block_crossovers(b, (const DVec2 (*)[2])mouth, trim, nm, have, nh, NULL, 0, out, MAX_FRAME_DROPS);
}
static void lk_count_face(void *ctx, const HShellFace *f) { LkFaces *c = (LkFaces *)ctx; c->n++; c->garage += f->surf == HF_GARAGE; }
/* HM9b2: a service tower's triangles (its faces past the main's end wall x xe, outward sg: the tower, its bridges and crown) */
typedef struct SvcTris { double xe, sg; long tris; } SvcTris;
static void svc_count_face(void *ctx, const HShellFace *f) {
    SvcTris *c = (SvcTris *)ctx;
    double cx = 0.0;
    for (int k = 0; k < f->n; ++k) cx += f->p[k][0] / f->n;
    if ((cx - c->xe) * c->sg > 0.01) c->tris += f->n - 2;
}
static int home_lockups_survey(int rays, int views) {
    PlanArea *pa = (PlanArea *)malloc(sizeof(PlanArea));
    HomePlot *hp = (HomePlot *)malloc(sizeof(HomePlot) * HOME_MAX_PLOTS);
    uint32_t *seen = (uint32_t *)malloc(sizeof(uint32_t) * 8192);
    HGraph *G = (HGraph *)malloc(sizeof(HGraph));
    if (!pa || !hp || !seen || !G) fatal("out of memory surveying the lock-ups");
    const DVec2 home = plan_town_centre(0, 0);
    static const char *const WALL[HW_COUNT] = { "brick", "render", "siding", "stone", "block", "concrete", "tile", "clay", "timber", "rubble", "shingle" };
    static const char *const ROOF[HRM_COUNT] = { "clay", "slate", "conc", "shingle", "sheet", "barrel", "glazed", "felt", "slab" };
    static const char *const DOOR[4] = { "ribbed", "panel", "timber", "shutter" };
    printf("lock-ups by region (%d rays through the home city's ring, each region forced):\n", rays);
    printf("  reg   blocks  w/ rows  rows  bays/row  court m (mean, max)   walls / roofs / doors\n");
    for (int reg = 0; reg < PLAN_REGION_COUNT; ++reg) {
        city_home_force_region(reg);
        int nseen = 0, blocks = 0, withRow = 0, rows = 0, bays = 0, wall[HW_COUNT] = { 0 }, roof[HRM_COUNT] = { 0 }, door[4] = { 0 }, shown = 0;
        int onStreet = 0, crossed = 0;
        double court = 0.0, courtMax = 0.0;
        for (int ray = 0; ray < rays; ++ray) {
            const double th = (ray + 0.5) * 2.0 * 3.14159265358979 / rays, dx = cos(th), dz = sin(th);
            const double end = ray_end(pa, home, dx, dz, 1);
            for (double r = end - 300.0; r > end - 3300.0 && r > 0.0; r -= 500.0) {
                const double px = home.x + r * dx, pz = home.z + r * dz;
                plan_area(px - 150.0, pz - 150.0, px + 150.0, pz + 150.0, pa);
                for (int i = 0; i < pa->nblocks; ++i) {
                    const Block *b = &pa->blocks[i];
                    if (b->zone != ZONE_SUBURB || b->lot.n < 3) continue;
                    int dup = 0;
                    for (int k = 0; k < nseen && !dup; ++k) dup = seen[k] == b->seed;
                    if (dup || nseen >= 8192) continue;
                    seen[nseen++] = b->seed;
                    blocks++;
                    const int n = city_block_plots(b, hp, HOME_MAX_PLOTS);
                    CityLane L;
                    const int lane = city_block_lane(b, &L);
                    int any = 0;
                    for (int k = 0; k < n;) {
                        int j = k + 1;
                        while (j < n && hp[j].row == hp[k].row) j++;
                        if (hp[k].arch != HOME_LOCKUP) { k = j; continue; }
                        any = 1; rows++; bays += j - k;
                        const HomePlot *p = &hp[k];
                        const DVec2 t = dv(p->tx, p->tz), nn = dv(p->nx, p->nz), o = dv(p->ox, p->oz);
                        const double gx0 = p->u0, gx1 = hp[j - 1].u1, gz0 = p->front, gz1 = p->depth;
                        court += p->front; courtMax = fmax(courtMax, p->front);
                        int nm;
                        const int nx = lk_court_crossed(b, p, &hp[j - 1], &nm);
                        if (nm) { onStreet++; crossed += nx > 0; }
                        /* the garages: clear of every other plot (a house's or another row's) and the lane */
                        const DVec2 gc = dadd(o, dadd(dscale(t, 0.5 * (gx0 + gx1)), dscale(nn, 0.5 * (gz0 + gz1))));
                        for (int q = 0; q < n; ++q) {
                            if (q >= k && q < j) continue;
                            const HomePlot *o2 = &hp[q];
                            const DVec2 t2 = dv(o2->tx, o2->tz), n2 = dv(o2->nx, o2->nz);
                            const double zlo = o2->arch == HOME_LOCKUP ? o2->front : 0.0;
                            const DVec2 c2 = dadd(dv(o2->ox, o2->oz), dadd(dscale(t2, 0.5 * (o2->u0 + o2->u1)), dscale(n2, 0.5 * (zlo + o2->depth))));
                            CHECK(!lane_rect_overlap(gc, t, 0.5 * (gx1 - gx0) - 0.05, 0.5 * (gz1 - gz0) - 0.05, c2, t2, 0.5 * (o2->u1 - o2->u0) - 0.05, 0.5 * (o2->depth - zlo) - 0.05),
                                  "block %08x: a lock-up row's garages stand in plot %d", b->seed, q);
                        }
                        if (lane) {
                            const DVec2 lc = dadd(L.o, dscale(L.d, 0.5 * (L.u0 + L.u1)));
                            CHECK(!lane_rect_overlap(lc, L.d, 0.5 * (L.u1 - L.u0), 0.5 * L.w, gc, t, 0.5 * (gx1 - gx0), 0.5 * (gz1 - gz0) - 0.05),
                                  "block %08x: a lock-up row stands in the lane", b->seed);
                        }
                        const DVec2 cc = dadd(o, dadd(dscale(t, 0.5 * (gx0 + gx1)), dscale(nn, gz0 - 0.5)));
                        CHECK(poly_contains(&b->lot, cc.x, cc.z, 0.0), "block %08x: a lock-up court's foot (%.1f, %.1f) is out of the lot", b->seed, cc.x, cc.z);
                        /* its graph and shell */
                        city_home_row(p, j - k, G);
                        CHECK(!G->empty && G->nvol == 1 && G->nunit == j - k, "block %08x: a lock-up row built %d volumes, %d units", b->seed, G->nvol, G->nunit);
                        if (!G->empty) {
                            wall[G->lk.fin < HW_COUNT ? G->lk.fin : 0]++; roof[G->lk.roof < HRM_COUNT ? G->lk.roof : 0]++; door[G->lk.door & 3]++;
                            if (rows <= 6) {
                                LkFaces near = { 0, 0 }, far = { 0, 0 };
                                home_shell(G, HSH_NEAR, NULL, lk_count_face, &near, NULL);
                                home_shell(G, HSH_FAR, NULL, lk_count_face, &far, NULL);
                                CHECK(near.n > 10 && near.garage >= j - k && far.n >= 5, "block %08x: a lock-up shell has %d faces near (%d doors), %d far",
                                      b->seed, near.n, near.garage, far.n);
                            }
                        }
                        if (shown < views) {
                            /* a view: 9 m out from the doors' middle, eye high, looking at them */
                            const DVec2 dm = dadd(o, dadd(dscale(t, 0.5 * (gx0 + gx1)), dscale(nn, gz0)));
                            /* (the game's --cam: x z yaw pitch y, yaw looking along (sin, -cos)); square on, then from one side */
                            for (int s = 0; s < 2; ++s) {
                                const double back = s ? 11.0 : 8.0, side = s ? 0.6 * back : 0.0;
                                const DVec2 eye = dadd(dsub(dm, dscale(nn, back)), dscale(t, side));
                                const DVec2 look = dsub(dm, eye);
                                printf("view lockup_%s_%d%s --cam %.2f %.2f %.1f %.1f %.2f   (%d bays, court %.1f m)\n", plan_region_code(reg), shown,
                                       s ? "s" : "", eye.x, eye.z, atan2(look.x, -look.z) * 57.2958, -6.0, city_ground_y(eye.x, eye.z) + SIDEWALK_HEIGHT + 1.7,
                                       j - k, p->front);
                            }
                            shown++;
                        }
                        k = j;
                    }
                    withRow += any;
                }
            }
        }
        printf("  %-5s %6d %7.2f %6d %7.1f   %5.1f %5.1f   ", plan_region_code(reg), blocks, blocks ? (double)withRow / blocks : 0.0, rows,
               rows ? (double)bays / rows : 0.0, rows ? court / rows : 0.0, courtMax);
        for (int f = 0; f < HW_COUNT; ++f) if (wall[f]) printf(" %s %.2f", WALL[f], (double)wall[f] / rows);
        printf(" /");
        for (int f = 0; f < HRM_COUNT; ++f) if (roof[f]) printf(" %s %.2f", ROOF[f], (double)roof[f] / rows);
        printf(" /");
        for (int f = 0; f < 4; ++f) if (door[f]) printf(" %s %.2f", DOOR[f], (double)door[f] / rows);
        printf("\n");
        printf("        courts on a street %d, with a crossover %d (%.0f%%)\n", onStreet, crossed, onStreet ? 100.0 * crossed / onStreet : 0.0);
        CHECK(rows > 0, "no %s block has lock-ups", plan_region_code(reg));
    }
    city_home_force_region(-1);
    free(G); free(seen); free(hp); free(pa);
    printf("%d failure(s)\n", g_failures);
    return g_failures ? 1 : 0;
}

/* HM8a: blocks of flats over the home city: estates laid with blocks (ZONE_RESIDENTIAL where city_estate_blocks) and the
 * suburbs' street sides of them, along rays from the ring's edge 6 km in. By archetype: rows, sections, storeys, access,
 * ground; by place: estates', suburbs'. Checked: each section's plot in its lot and clear of every other plot; its graph
 * built; its near and far shells' faces (the first few); the skyline: no suburb block over 10 storeys, no suburb flats in the
 * ring's outer kilometre (unforced). ARCH forces every suburb street side and estate row (apartment, flats). Views: VIEWS a
 * place and archetype (blocks_<place>_<arch>_<k>: 14 m out from the front, from the pavement down the street, and from the
 * air). */
static void ct_no_face(void *ctx, const HShellFace *f) { (void)ctx; (void)f; }   /* (HM8b3: a dressing's kit only) */

/* HM8c: an estate's ground: what it laid, by kit; checked: every piece but those cut to the lot inside it, none on a plot (a
 * kerb may stand on a footway; a lock-up's plot is a court's), none overlapping another (but kerbs on their footways and bays,
 * islands' own kerbs), every lamp and bollard in the lot and on no plot */
typedef struct EstStats { long estates, courts, gapCourts, lockups, pieces[EP_COUNT], bays, lamps, bolls, gaps, worn, horseshoes, hsJoints, hsLobbies, hsProxies, rings, rgCorners, rgLobbies, rgGates, rgRoads, rgBays, rgShafts; int densest; char dense[160]; } EstStats;
static void est_piece_rect(const EstateGround *E, const EstPiece *p, double shrink, DVec2 *c, double *ha, double *hb) {
    const double u = 0.5 * (p->u0 + p->u1), v = 0.5 * (p->v0 + p->v1);
    double x, z;
    city_estate_to_world(E, u, v, &x, &z);
    *c = dv(x, z);
    *ha = 0.5 * (p->u1 - p->u0) - shrink; *hb = 0.5 * (p->v1 - p->v0) - shrink;
}
/* HM9a2a: shaders/proxy/proxy.vert prismCorner's base corners (c 0..3), in the prism's frame (x along its axis, z across) */
static void ct_prism_corner(int c, float hx, float hz, float rise, float inset, double *x, double *z) {
    float tlo = 0.0f, thi = 0.0f, e0 = 1.0f, e1 = 1.0f;
    if (rise < -0.5f) {
        const int mode = (int)(-rise + 0.5f);
        e0 = mode == 3 ? 0.0f : 1.0f; e1 = mode == 2 ? 0.0f : 1.0f;
        tlo = fmaxf(inset, 0.0f); thi = fmaxf(-inset, 0.0f);
    }
    const int k = c & 3;
    const float sx = k == 1 || k == 2 ? 1.0f : -1.0f, sz = k >= 2 ? 1.0f : -1.0f;
    *x = sx * (hx - (sx < 0.0f ? e0 : e1) * (sz < 0.0f ? tlo : thi));
    *z = sz * hz;
}

static void est_survey(const Block *b, const HomePlot *hp, int n, EstStats *st) {
    static EstateGround E;
    if (!city_estate_ground(b, &E)) return;
    st->estates++; st->courts += E.courts; st->gapCourts += E.gapCourts; st->lockups += E.lockups; st->lamps += E.nlamp; st->bolls += E.nboll;
    st->gaps += E.ngap;
    const DVec2 t = E.t;
    for (int i = 0; i < E.np; ++i) {
        const EstPiece *p = &E.p[i];
        st->pieces[p->kind]++;
        if (p->kind == EP_BAYS) st->bays += (long)floorf(((p->axis ? p->v1 - p->v0 : p->u1 - p->u0) + 0.01f) / EST_BAY_W);
        if (p->kind == EP_WORN) st->worn++;
        DVec2 c;
        double ha, hb;
        est_piece_rect(&E, p, 0.05, &c, &ha, &hb);
        if (!p->clip)
            for (int k = 0; k < 4; ++k) {
                const double u = k & 1 ? p->u1 - 0.05 : p->u0 + 0.05, v = k & 2 ? p->v1 - 0.05 : p->v0 + 0.05;
                double x, z;
                city_estate_to_world(&E, u, v, &x, &z);
                CHECK(poly_contains(&b->lot, x, z, 0.0), "estate %08x: a %d piece's corner (%.1f, %.1f) is out of the lot", b->seed, p->kind, x, z);
            }
        for (int q = 0; q < n; ++q) {
            const HomePlot *o2 = &hp[q];
            if (p->kind == EP_COURT && o2->facet) continue;   /* (HM9a2a: a horseshoe's court runs up to its facets' court faces) */
            if ((p->kind == EP_PATH || (p->kind == EP_AISLE && o2->gate == 2)) && o2->facet && o2->form == BRF_RING) continue;   /* (HM9a2b: a ring's aprons and passages, its plots' fronts and gates; its road through the street gate) */
            const DVec2 t2 = dv(o2->tx, o2->tz), n2 = dv(o2->nx, o2->nz);
            const DVec2 c2 = dadd(dv(o2->ox, o2->oz), dadd(dscale(t2, 0.5 * (o2->u0 + o2->u1)), dscale(n2, 0.5 * o2->depth)));
            CHECK(!lane_rect_overlap(c, t, ha, hb, c2, t2, 0.5 * (o2->u1 - o2->u0) - 0.05, 0.5 * o2->depth - 0.05),
                  "estate %08x: a %d piece (%.1f..%.1f, %.1f..%.1f) stands on plot %d (row %d, %s)", b->seed, p->kind, p->u0, p->u1, p->v0, p->v1, q, o2->row,
                  o2->arch == HOME_LOCKUP ? "lock-up" : "block");
        }
        if (p->kind == EP_KERB) continue;
        for (int j = i + 1; j < E.np; ++j) {
            const EstPiece *r = &E.p[j];
            if (r->kind == EP_KERB) continue;
            DVec2 c2;
            double ha2, hb2;
            est_piece_rect(&E, r, 0.05, &c2, &ha2, &hb2);
            CHECK(!lane_rect_overlap(c, t, ha, hb, c2, t, ha2, hb2), "estate %08x: pieces %d (kind %d, %.1f..%.1f, %.1f..%.1f) and %d (kind %d, %.1f..%.1f, %.1f..%.1f) overlap",
                  b->seed, i, p->kind, p->u0, p->u1, p->v0, p->v1, j, r->kind, r->u0, r->u1, r->v0, r->v1);
        }
    }
    /* HM9a2a: each horseshoe: one court piece a chain; its joints closed (each facet's long-face corner on the next's, at the
     * foot and the roof: the mitres meet); its every lobby opening into the court */
    {
        static HGraph HA, HB;
        int chains = 0, courts = 0;
        for (int i = 0; i < E.np; ++i) courts += E.p[i].kind == EP_COURT;
        for (int i = 0; i < n; ++i) {
            if (hp[i].facet != 1 || hp[i].form != BRF_HORSESHOE) continue;
            chains++;
            st->horseshoes++;
            const uint32_t ch = hp[i].chain;
            int f[8], nf = 0;
            for (int k = 1; k <= hp[i].nfacet; ++k)
                for (int q = 0; q < n && nf < 8; ++q)
                    if (hp[q].facet == k && hp[q].chain == ch) { f[nf++] = q; break; }
            CHECK(nf == hp[i].nfacet, "estate %08x: a horseshoe of %d facets has %d plots", b->seed, hp[i].nfacet, nf);
            /* its proxies (homes.c city_home_prisms, drawn by proxy.vert): each facet's main a prism tapered to its trapezoid */
            static HomePrism PR[1024];
            static HGraph HC;
            const int npr = city_home_prisms(b, b->x0 - 1.0, b->z0 - 1.0, b->x1 + 1.0, b->z1 + 1.0, &HC, PR, 1024);
            for (int k = 0; k < nf; ++k) {
                city_home_row(&hp[f[k]], hp[f[k]].units, &HA);
                if (HA.empty || !home_block(&HA)) { CHECK(0, "estate %08x: horseshoe facet %d built nothing", b->seed, k + 1); continue; }
                const HVol *m0 = &HA.vol[0];
                /* the lobby: 1 m out of the core's front, in the court (cv: convex, anticlockwise in the estate's u, v) */
                double lx, lz;
                home_to_world(&HA, HA.bk.cx[0], m0->z0 - 1.0f, &lx, &lz);
                const double lu = (lx - E.o.x) * E.t.x + (lz - E.o.z) * E.t.z, lv = (lx - E.o.x) * E.n.x + (lz - E.o.z) * E.n.z;
                int in = E.ncv >= 3;
                for (int c = 0; c < E.ncv && in; ++c) {
                    const float *a = E.cv[c], *bb = E.cv[(c + 1) % E.ncv];
                    in = (bb[0] - a[0]) * (lv - a[1]) - (bb[1] - a[1]) * (lu - a[0]) >= -1e-3;
                }
                CHECK(in, "estate %08x: horseshoe facet %d's lobby (%.1f, %.1f) is not in the court", b->seed, k + 1, lx, lz);
                if (in) st->hsLobbies++;
                {   /* the facet's proxy: its base corners on the main's trapezoid's (the short face mitred at each joined end) */
                    double mx, mz;
                    home_to_world(&HA, 0.5f * (m0->x0 + m0->x1), 0.5f * (m0->z0 + m0->z1), &mx, &mz);
                    const HomePrism *q = NULL;
                    for (int r = 0; r < npr && !q; ++r)
                        if (PR[r].rise < -0.5f && hypot(PR[r].x - mx, PR[r].z - mz) < 0.5) q = &PR[r];
                    CHECK(q != NULL, "estate %08x: horseshoe facet %d has no tapered proxy", b->seed, k + 1);
                    if (q) {
                        const float D = m0->z1 - m0->z0, t0 = HA.bk.mit[0] * D, t1 = HA.bk.mit[1] * D;
                        double want[4][2];
                        for (int c = 0; c < 4; ++c) {   /* (the long face full, the short face less each end's mitre) */
                            const int back = c >> 1, hiX = c & 1;
                            const int longF = HA.bk.mitBack ? back : !back;
                            const float x = hiX ? m0->x1 - (longF ? 0.0f : t1) : m0->x0 + (longF ? 0.0f : t0);
                            home_to_world(&HA, x, back ? m0->z1 : m0->z0, &want[c][0], &want[c][1]);
                        }
                        const double L = hypot(q->ax, q->az), ux = q->ax / L, uz = q->az / L, vx = -uz, vz = ux;
                        double worst = 0.0;
                        for (int c = 0; c < 4; ++c) {
                            double px, pz;
                            ct_prism_corner(c, q->hx, q->hz, q->rise, q->inset, &px, &pz);
                            const double wx = q->x + ux * px + vx * pz, wz = q->z + uz * px + vz * pz;
                            double best = 1e9;
                            for (int w = 0; w < 4; ++w) best = fmin(best, hypot(wx - want[w][0], wz - want[w][1]));
                            worst = fmax(worst, best);
                        }
                        CHECK(worst < 0.05, "estate %08x: horseshoe facet %d's proxy is off its trapezoid by %.3f m", b->seed, k + 1, worst);
                        if (worst < 0.05) st->hsProxies++;
                    }
                }
                if (k + 1 >= nf) continue;
                city_home_row(&hp[f[k + 1]], hp[f[k + 1]].units, &HB);
                if (HB.empty || !home_block(&HB)) continue;
                const HVol *m1 = &HB.vol[0];
                double ax, az, bx, bz;
                home_to_world(&HA, m0->x1, m0->z1, &ax, &az);
                home_to_world(&HB, m1->x0, m1->z1, &bx, &bz);
                const double gap = hypot(ax - bx, az - bz);
                CHECK(gap < 0.05, "estate %08x: horseshoe joint %d-%d open by %.3f m at (%.1f, %.1f)", b->seed, k + 1, k + 2, gap, ax, az);
                CHECK(HA.bk.storeys == HB.bk.storeys && fabsf(home_block_floor(&HA, HA.bk.storeys) - home_block_floor(&HB, HB.bk.storeys)) < 0.01f,
                      "estate %08x: horseshoe facets %d and %d differ in height", b->seed, k + 1, k + 2);
                if (gap < 0.05) st->hsJoints++;
            }
        }
        CHECK(courts == chains, "estate %08x: %d horseshoes but %d courts", b->seed, chains, courts);
    }
    /* HM9a2b: each ring: four sides built as rings' sides; each corner closed (a side's knuckle tower's inner corner on the next
     * side's decks' edge at its start, its outer on the next's outer face); every lobby on an apron; each long side's gate
     * clear of its cores, a path piece through it */
    {
        static HGraph RA, RB;
        for (int i = 0; i < n; ++i) {
            if (hp[i].facet != 1 || hp[i].form != BRF_RING || hp[i].unit != 0) continue;
            st->rings++;
            const uint32_t ch = hp[i].chain;
            int f[4], nf = 0;
            for (int k = 1; k <= 4; ++k)
                for (int q = 0; q < n && nf < 4; ++q)
                    if (hp[q].facet == k && hp[q].chain == ch && hp[q].form == BRF_RING && hp[q].unit == 0) { f[nf++] = q; break; }
            CHECK(nf == 4, "estate %08x: a ring has %d sides", b->seed, nf);
            if (nf != 4) continue;
            int corners = 0, lobbies = 0, lobbyN = 0, gates = 0;
            for (int k = 0; k < 4; ++k) {
                city_home_row(&hp[f[k]], hp[f[k]].units, &RA);
                city_home_row(&hp[f[(k + 1) & 3]], hp[f[(k + 1) & 3]].units, &RB);
                if (RA.empty || RB.empty || !home_block(&RA) || !home_block(&RB)) { CHECK(0, "estate %08x: ring side %d built nothing", b->seed, k); continue; }
                CHECK(RA.bk.form == BRF_RING && RA.bk.butt == 3u, "estate %08x: ring side %d is no ring's (form %d)", b->seed, k, RA.bk.form);
                const HVol *m = &RA.vol[0], *mn = &RB.vol[0], *t = NULL;
                for (int v = 1; v < RA.nvol; ++v)
                    if (RA.vol[v].role == HV_WING && RA.vol[v].kind == HWING_STAIR && RA.vol[v].x0 >= m->x1 - 1e-3f) t = &RA.vol[v];
                CHECK(t != NULL, "estate %08x: ring side %d has no knuckle", b->seed, k);
                if (t) {
                    double ax, az, bx, bz, cx, cz, dx, dz;
                    home_to_world(&RA, t->x0, t->z0, &ax, &az);
                    home_to_world(&RB, mn->x0, mn->z0 - RB.bk.galW, &bx, &bz);
                    home_to_world(&RA, t->x1 - RA.bk.knOut, t->z0, &cx, &cz);
                    home_to_world(&RB, mn->x0, mn->z1, &dx, &dz);
                    const double e0 = hypot(ax - bx, az - bz), e1 = hypot(cx - dx, cz - dz);
                    CHECK(e0 < 0.05 && e1 < 0.05, "estate %08x: ring corner %d open by %.3f / %.3f m", b->seed, k, e0, e1);
                    CHECK(fabsf(home_block_floor(&RA, RA.bk.storeys) - home_block_floor(&RB, RB.bk.storeys)) < 0.01f, "estate %08x: ring sides %d and %d differ in height", b->seed, k, (k + 1) & 3);
                    corners += e0 < 0.05 && e1 < 0.05;
                }
                /* HM9a2b board: a service shaft up the outer face at every core */
                {
                    int sh = 0;
                    for (int v = 1; v < RA.nvol; ++v)
                        if (RA.vol[v].role == HV_WING && RA.vol[v].kind == HWING_SHAFT && RA.vol[v].z0 >= m->z1 - 0.05f && RA.vol[v].top > m->top + 1.0f) sh++;
                    CHECK(sh == RA.nunit, "estate %08x: ring side %d has %d shafts for %d cores", b->seed, k, sh, RA.nunit);
                    st->rgShafts += sh;
                }
                for (int u = 0; u < RA.nunit; ++u) {
                    double lx, lz;
                    home_to_world(&RA, RA.bk.cx[u], m->z0 - 1.0f, &lx, &lz);
                    const double lu = (lx - E.o.x) * E.t.x + (lz - E.o.z) * E.t.z, lv = (lx - E.o.x) * E.n.x + (lz - E.o.z) * E.n.z;
                    int on = 0;
                    for (int q = 0; q < E.np && !on; ++q)
                        on = E.p[q].kind == EP_PATH && lu > E.p[q].u0 && lu < E.p[q].u1 && lv > E.p[q].v0 && lv < E.p[q].v1;
                    CHECK(on, "estate %08x: ring side %d core %d's lobby (%.1f, %.1f) is on no apron", b->seed, k, u, lx, lz);
                    lobbies += on; lobbyN++;
                }
                const int want = !(k & 1) && RA.nunit >= 2;
                CHECK((RA.bk.gateK > 0) == want, "estate %08x: ring side %d gate %d (want %d)", b->seed, k, RA.bk.gateK, want);
                if (RA.bk.gateK) {
                    double gx, gz;
                    home_to_world(&RA, 0.5f * (RA.bk.gateX0 + RA.bk.gateX1), 0.5f * (m->z0 + m->z1), &gx, &gz);
                    const double gu = (gx - E.o.x) * E.t.x + (gz - E.o.z) * E.t.z, gv = (gx - E.o.x) * E.n.x + (gz - E.o.z) * E.n.z;
                    /* (HM9a2b board: the street gate a road's: an aisle through it from the street, out over the lot's edge) */
                    int on = 0;
                    for (int q = 0; q < E.np && !on; ++q)
                        on = (E.p[q].kind == (RA.bk.gateRoad ? EP_AISLE : EP_PATH)) && (!RA.bk.gateRoad || E.p[q].clip) &&
                             gu > E.p[q].u0 && gu < E.p[q].u1 && gv > E.p[q].v0 && gv < E.p[q].v1;
                    CHECK(RA.bk.gateRoad == (k == 0), "estate %08x: ring side %d's gate a road's %d", b->seed, k, RA.bk.gateRoad);
                    st->rgRoads += RA.bk.gateRoad && on;
                    const float cw = home_block_core_w(&RA.bk);
                    int clear = 1;
                    for (int u = 0; u < RA.nunit; ++u) clear &= !home_block_in_gate(&RA.bk, RA.bk.cx[u] - 0.5f * cw, RA.bk.cx[u] + 0.5f * cw, 0);
                    CHECK(on && clear, "estate %08x: ring side %d's gate (%.1f, %.1f): path %d, cores clear %d", b->seed, k, gx, gz, on, clear);
                    gates += on && clear;
                }
            }
            st->rgCorners += corners; st->rgLobbies += lobbies == lobbyN; st->rgGates += gates;
            /* the car park: bays in the court (an estate has one ring at most) */
            long bays = 0;
            for (int q = 0; q < E.np; ++q)
                if (E.p[q].kind == EP_BAYS && E.p[q].axis == 1) bays += (long)floorf((E.p[q].v1 - E.p[q].v0 + 0.01f) / EST_BAY_W);
            CHECK(bays >= 8, "estate %08x: a ring's car park has %ld bays", b->seed, bays);
            st->rgBays += bays;
        }
    }
    /* views: the first of each (a court both sides, one side, with lock-ups; a gap court; a spine; a desire line) */
    static int shownEst[6];
    double lku = 0.0;
    for (int i = 0; i < E.np; ++i) {
        const EstPiece *p = &E.p[i];
        int kind = -1;
        if (p->kind == EP_AISLE && p->axis == 0) {
            int sides = 0;
            for (int j = 0; j < E.np; ++j)
                if (E.p[j].kind == EP_BAYS && E.p[j].axis == 0 && E.p[j].v1 > p->v0 - 5.0f && E.p[j].v0 < p->v1 + 5.0f) sides |= 1 << E.p[j].side;
            kind = sides == 3 ? 0 : 1;
            for (int q = 0; q < n && kind == 1; ++q)   /* (a court's lock-ups' frame stands on its aisle's near edge) */
                if (hp[q].arch == HOME_LOCKUP && fabs(ddot(dsub(dv(hp[q].ox, hp[q].oz), E.o), E.n) - p->v0) < 0.1) {
                    kind = 2;
                    lku = ddot(dsub(dv(hp[q].ox, hp[q].oz), E.o), E.t) + 0.5 * (hp[q].u0 + hp[q].u1);
                }
        } else if (p->kind == EP_AISLE) kind = 3;
        else if (p->kind == EP_PATH && p->clip && p->axis == 0) kind = 4;
        else if (p->kind == EP_WORN) kind = 5;
        if (kind < 0 || shownEst[kind] >= 1) continue;
        shownEst[kind]++;
        static const char *const NM[6] = { "court2", "court1", "courtlk", "gapcourt", "spine", "worn" };
        const double um = 0.5 * (p->u0 + p->u1), vm = 0.5 * (p->v0 + p->v1);
        double tu = um, tv = vm, eu, ev, h = 1.7, aim = 0.0;
        if (kind == 2) { eu = lku - 9.0; ev = p->v1 - 0.5; tu = lku; tv = p->v0 - 3.0; aim = 1.2; }   /* (the lock-ups' doors from the aisle) */
        else if (kind <= 2 || kind == 4) { eu = um - 18.0; ev = p->v1 + (kind == 4 ? 0.0 : 6.0); tu = um; tv = vm; }
        else { eu = um; ev = p->v0 + (kind == 3 ? -1.0 : -2.0); tv = fminf(p->v1, p->v0 + 25.0f); }
        for (int s = 0; s < 2; ++s) {
            double ex, ez, tx, tz;
            if (s) { eu = um - 30.0; ev = kind == 2 ? vm : vm - 30.0; h = kind == 2 ? 22.0 : 35.0; tu = um; tv = vm; aim = 0.0; }   /* (lock-ups: along the aisle, clear of the rows' roofs) */
            city_estate_to_world(&E, eu, ev, &ex, &ez);
            city_estate_to_world(&E, tu, tv, &tx, &tz);
            const double ey = city_ground_y(ex, ez) + SIDEWALK_HEIGHT + h, dd = hypot(tx - ex, tz - ez);
            printf("view est_%s%s --cam %.2f %.2f %.1f %.1f %.2f   (estate %08x, kit %d)\n", NM[kind], s ? "_a" : "", ex, ez, atan2(tx - ex, -(tz - ez)) * 57.2958,
                   atan2(city_ground_y(tx, tz) + aim - ey, dd) * 57.2958, ey, b->seed, E.kit);
        }
    }
    /* (est_gap: in the first gap, looking up between the end walls (EAS's cables); est_front: across the street from the
     * estate's first row, its gap's way out (SSA's wall)) */
    /* (est_dense: the estate with the most ground, from 30 m up over its first street, for the frame against HM8b3's) */
    if (E.np + E.nlamp + E.nboll > st->densest) {
        st->densest = E.np + E.nlamp + E.nboll;
        double ex, ez, tx, tz, lo = 1e300, hi = -1e300;
        for (int i = 0; i < E.np; ++i) { lo = fmin(lo, E.p[i].u0); hi = fmax(hi, E.p[i].u1); }
        city_estate_to_world(&E, 0.5 * (lo + hi), -25.0, &ex, &ez);
        city_estate_to_world(&E, 0.5 * (lo + hi), 30.0, &tx, &tz);
        const double ey = city_ground_y(ex, ez) + 30.0;
        snprintf(st->dense, sizeof(st->dense), "view est_dense --cam %.2f %.2f %.1f %.1f %.2f   (estate %08x, %d pieces, %d lamps, %d bollards)", ex, ez,
                 atan2(tx - ex, -(tz - ez)) * 57.2958, atan2(city_ground_y(tx, tz) - ey, hypot(tx - ex, tz - ez)) * 57.2958, ey, b->seed, E.np, E.nlamp, E.nboll);
    }
    static int shownGap;
    if (!shownGap && E.ngap > 0) {
        shownGap = 1;
        const EstGap *gp = &E.gap[0];
        const double um = 0.5 * (gp->u0 + gp->u1);
        const struct { const char *nm; double ev, tv, h, ty; } V[2] = { { "gap", gp->v0 - 1.0, gp->v0 + 8.0, 1.7, 9.0 }, { "front", -9.0, 6.0, 1.7, 1.5 } };
        for (int s = 0; s < 2; ++s) {
            double ex, ez, tx, tz;
            city_estate_to_world(&E, um - (s ? 6.0 : 0.0), V[s].ev, &ex, &ez);
            city_estate_to_world(&E, um, V[s].tv, &tx, &tz);
            const double ey = city_ground_y(ex, ez) + SIDEWALK_HEIGHT + V[s].h, dd = hypot(tx - ex, tz - ez);
            printf("view est_%s --cam %.2f %.2f %.1f %.1f %.2f   (estate %08x, kit %d)\n", V[s].nm, ex, ez, atan2(tx - ex, -(tz - ez)) * 57.2958,
                   atan2(city_ground_y(tx, tz) + V[s].ty - ey, dd) * 57.2958, ey, b->seed, E.kit);
        }
    }
    for (int i = 0; i < E.nlamp + E.nboll; ++i) {
        const float *q = i < E.nlamp ? E.lamp[i] : E.boll[i - E.nlamp];
        double x, z;
        city_estate_to_world(&E, q[0], q[1], &x, &z);
        CHECK(poly_contains(&b->lot, x, z, 0.0), "estate %08x: a %s at (%.1f, %.1f) is out of the lot", b->seed, i < E.nlamp ? "lamp" : "bollard", x, z);
        for (int k = 0; k < n; ++k) {
            const HomePlot *o2 = &hp[k];
            const DVec2 t2 = dv(o2->tx, o2->tz), n2 = dv(o2->nx, o2->nz), d = dsub(dv(x, z), dv(o2->ox, o2->oz));
            const double u = ddot(d, t2), v = ddot(d, n2);
            CHECK(!(u > o2->u0 + 0.1 && u < o2->u1 - 0.1 && v > 0.1 && v < o2->depth - 0.1), "estate %08x: a %s at (%.1f, %.1f) stands on plot %d",
                  b->seed, i < E.nlamp ? "lamp" : "bollard", x, z, k);
        }
    }
    /* (no two lamps, or two bollards, in one place) */
    for (int i = 0; i < E.nlamp; ++i)
        for (int k = i + 1; k < E.nlamp; ++k)
            CHECK(fabs(E.lamp[i][0] - E.lamp[k][0]) + fabs(E.lamp[i][1] - E.lamp[k][1]) > 0.5f, "estate %08x: lamps %d and %d at (%.1f, %.1f)", b->seed, i, k, E.lamp[i][0], E.lamp[i][1]);
    for (int i = 0; i < E.nboll; ++i)
        for (int k = i + 1; k < E.nboll; ++k)
            CHECK(fabs(E.boll[i][0] - E.boll[k][0]) + fabs(E.boll[i][1] - E.boll[k][1]) > 0.3f, "estate %08x: bollards %d and %d at (%.1f, %.1f)", b->seed, i, k, E.boll[i][0], E.boll[i][1]);
}
static int home_blocks_survey(int rays, int views, int force) {
    PlanArea *pa = (PlanArea *)malloc(sizeof(PlanArea));
    HomePlot *hp = (HomePlot *)malloc(sizeof(HomePlot) * HOME_MAX_PLOTS);
    uint32_t *seen = (uint32_t *)malloc(sizeof(uint32_t) * 16384);
    HGraph *G = (HGraph *)malloc(sizeof(HGraph));
    if (!pa || !hp || !seen || !G) fatal("out of memory surveying the blocks");
    city_home_force_block(force);
    const DVec2 home = plan_town_centre(0, 0);
    int nseen = 0, estates = 0, estBlk = 0, suburbs = 0, subBlk = 0, shown[2][3] = { { 0 } }, shells = 0;
    long rows[2][3] = { { 0 } }, secs[2][3] = { { 0 } }, storeys[2][3] = { { 0 } }, maxSt[2][3] = { { 0 } }, empty = 0, courtRows = 0, lobbyPaths = 0;
    long access[3][BLKA_COUNT] = { { 0 } }, ground[3][BLKG_COUNT] = { { 0 } }, houses = 0, outerFlats = 0;
    int tcx[8], tcz[8], tn = 0, tkind[8];   /* chunks to time (the views' blocks') */
    int shownAcc[BLKA_COUNT + 2] = { 0 };   /* a view of each access kind's first, and of a void deck's and shops' */
    int shownStair[2] = { 0 };              /* HM8a: close views of a walk-up's stair panes, and of a lift lobby */
    int shownBalc[BLKB_COUNT] = { 0 };      /* HM8b1: a view of each balcony kind's first */
    int shownStore[BST_COUNT] = { 0 };      /* HM8b3: and of each bin store make's */
    int shownBank = 0;                      /* HM8b3: and of the first letter-box banks */
    int shownForm[BRF_COUNT + 2] = { 0 };
    static int ck[4096][2];   /* (snag 2026-12-15) every chunk a block's middle stands in, for the homes layer's vertex cap */
    int nck = 0;   /* HM9a1: each brutalist form's first, a podium's, stepped wings' */
    long balcs[3][BLKB_COUNT] = { { 0 } };
    long forms[BRF_COUNT] = { 0 }, podia = 0, stepped = 0, brutSt[BLK_MAX_STOREYS + 1] = { 0 };   /* HM9a1 */
    long svcN = 0, svcSt = 0, svcBr = 0, svcTop = 0;   /* HM9b1 */
    long gxN = 0;  double gxOut = 0.0, gxD = 0.0, gxPorch = 0.0;   /* HM9b2 */
    long svTri[2][2] = { { 0 } }, svTriMax[2][2] = { { 0 } }, svTriN[2] = { 0 };   /* (by kind: Trellick, Genex; near, far) */
    double svcGap = 0.0, svcRise = 0.0;
    int svcShown = 0;
    static const char *const AN[3] = { "apartment", "flats", "brutalist" };
    EstStats es;
    memset(&es, 0, sizeof(es));
    printf("blocks of flats over the home city (%d rays, the ring's edge to 6 km in%s%s):\n", rays, force >= 0 ? ", forced " : "",
           force == HOME_APARTMENT ? "apartments" : force == HOME_FLATS ? "flats" : force == HOME_BRUTALIST ? "brutalist" : "");
    for (int ray = 0; ray < rays; ++ray) {
        const double th = (ray + 0.5) * 2.0 * 3.14159265358979 / rays, dx = cos(th), dz = sin(th);
        const double end = ray_end(pa, home, dx, dz, 1);
        for (double r = end - 300.0; r > end - 6300.0 && r > 0.0; r -= 500.0) {
            const double px = home.x + r * dx, pz = home.z + r * dz;
            plan_area(px - 150.0, pz - 150.0, px + 150.0, pz + 150.0, pa);
            for (int i = 0; i < pa->nblocks; ++i) {
                const Block *b = &pa->blocks[i];
                if ((b->zone != ZONE_RESIDENTIAL && b->zone != ZONE_SUBURB) || b->lot.n < 3) continue;
                int dup = 0;
                for (int k = 0; k < nseen && !dup; ++k) dup = seen[k] == b->seed;
                if (dup || nseen >= 16384) continue;
                seen[nseen++] = b->seed;
                const int est = b->zone == ZONE_RESIDENTIAL;
                if (est) { estates++; estBlk += city_estate_blocks(b); }
                if (!city_block_homes(b)) continue;
                const int n = city_block_plots(b, hp, HOME_MAX_PLOTS);
                if (est) est_survey(b, hp, n, &es);   /* HM8c */
                int any = 0;
                for (int k = 0; k < n;) {
                    int j = k + 1;
                    while (j < n && hp[j].row == hp[k].row) j++;
                    const HomePlot *p = &hp[k];
                    if (!home_arch_block(p->arch)) { houses += j - k; k = j; continue; }
                    any = 1;
                    const int a = p->arch == HOME_BRUTALIST ? 2 : p->arch == HOME_FLATS;
                    rows[est][a]++; secs[est][a] += j - k; storeys[est][a] += p->storeys;
                    if (p->storeys > maxSt[est][a]) maxSt[est][a] = p->storeys;
                    courtRows += p->court;
                    const DVec2 t = dv(p->tx, p->tz), nn = dv(p->nx, p->nz), o = dv(p->ox, p->oz);
                    const double x0 = p->u0, x1 = hp[j - 1].u1;
                    {
                        const DVec2 c = dadd(o, dadd(dscale(t, 0.5 * (x0 + x1)), dscale(nn, 0.5 * p->depth)));
                        const int cx = (int)floor(c.x / CHUNK_SIZE), cz = (int)floor(c.z / CHUNK_SIZE);
                        int dupc = 0;
                        for (int q = 0; q < nck && !dupc; ++q) dupc = ck[q][0] == cx && ck[q][1] == cz;
                        if (!dupc && nck < 4096) { ck[nck][0] = cx; ck[nck][1] = cz; nck++; }
                    }
                    if (!est) {
                        CHECK(p->storeys <= 10, "block %08x: a suburb block of %d storeys", b->seed, p->storeys);
                        const DVec2 mid = dadd(o, dscale(t, 0.5 * (x0 + x1)));
                        if (a == 1 && force < 0 && plan_edge_depth(mid.x, mid.z) - plan_open_depth(mid.x, mid.z) < 1000.0) outerFlats++;
                    }
                    /* every section's plot: its corners (0.3 m in) in the lot, clear of every other row's plots */
                    for (int q = k; q < j; ++q) {
                        const HomePlot *s = &hp[q];
                        for (int c = 0; c < 4; ++c) {
                            const double u = c & 1 ? s->u1 - 0.3 : s->u0 + 0.3, v = c & 2 ? s->depth - 0.3 : 0.3;
                            const DVec2 w = dadd(o, dadd(dscale(t, u), dscale(nn, v)));
                            CHECK(poly_contains(&b->lot, w.x, w.z, 0.0), "block %08x: a %s section's corner (%.1f, %.1f) is out of the lot",
                                  b->seed, AN[a], w.x, w.z);
                        }
                        const DVec2 c0 = dadd(o, dadd(dscale(t, 0.5 * (s->u0 + s->u1)), dscale(nn, 0.5 * s->depth)));
                        for (int q2 = 0; q2 < n; ++q2) {
                            if (q2 >= k && q2 < j) continue;
                            const HomePlot *o2 = &hp[q2];
                            if (chain_mates(s, o2)) continue;
                            const DVec2 t2 = dv(o2->tx, o2->tz), n2 = dv(o2->nx, o2->nz);
                            const double zlo = o2->arch == HOME_LOCKUP ? o2->front : 0.0;
                            const DVec2 c2 = dadd(dv(o2->ox, o2->oz), dadd(dscale(t2, 0.5 * (o2->u0 + o2->u1)), dscale(n2, 0.5 * (zlo + o2->depth))));
                            CHECK(!lane_rect_overlap(c0, t, 0.5 * (s->u1 - s->u0) - 0.05, 0.5 * s->depth - 0.05, c2, t2, 0.5 * (o2->u1 - o2->u0) - 0.05,
                                                     0.5 * (o2->depth - zlo) - 0.05),
                                  "block %08x: a %s section (row %d) overlaps plot %d (row %d)", b->seed, AN[a], p->row, q2, o2->row);
                        }
                    }
                    /* its graph */
                    city_home_row(p, j - k, G);
                    if (G->empty || !home_block(G)) { empty++; CHECK(0, "block %08x: a%s %s row of %d sections built nothing (form %d, %d storeys, depth %.1f, front %.1f, %.1f long)", b->seed, est ? "n estate" : " suburb", AN[a], j - k,
                                                  p->form, p->storeys, p->depth, p->front, hp[j - 1].u1 - p->u0);
                                                  if (getenv("NC_BLOCKLOG")) { static HGraph TG; BLog lg = { (char *)calloc(1, 1 << 16), 1 << 16, 0 }; home_build(p, j - k, 0.5f, &TG, &lg); printf("%s", lg.buf); free(lg.buf); } }
                    else {
                        /* HM8c: every lobby's path reaches the street or the estate's ground (a path, footway, spine, aisle) */
                        static EstateGround EP;
                        if (est && city_estate_ground(b, &EP))
                            for (int d = 0; d < G->ndoor; ++d) {
                                if (G->door[d].path < 0 || G->bk.access == BLKA_TOWER) continue;
                                const HSite *ps = &G->site[G->door[d].path];
                                double wx, wz;
                                home_to_world(G, 0.5f * (ps->x0 + ps->x1), ps->z0 - 0.4f, &wx, &wz);
                                int ok = !poly_contains(&b->lot, wx, wz, 0.0);
                                for (int i = 0; i < EP.np && !ok; ++i) {
                                    const EstPiece *e = &EP.p[i];
                                    if (e->kind == EP_KERB || e->kind == EP_BAYS || e->kind == EP_ISLAND) continue;
                                    const double du = (wx - EP.o.x) * EP.t.x + (wz - EP.o.z) * EP.t.z, dvv = (wx - EP.o.x) * EP.n.x + (wz - EP.o.z) * EP.n.z;
                                    ok = du > e->u0 - 0.05 && du < e->u1 + 0.05 && dvv > e->v0 - 0.05 && dvv < e->v1 + 0.05;
                                }
                                CHECK(ok, "block %08x: row %d's lobby path %d meets neither the street nor the estate's ground at (%.1f, %.1f)", b->seed, p->row, d, wx, wz);
                                lobbyPaths++;
                            }
                        access[a][G->bk.access]++; ground[a][G->bk.ground]++; balcs[a][G->bk.balc]++;
                        if (G->bk.brut) {
                            forms[G->bk.form < BRF_COUNT ? G->bk.form : 0]++; podia += G->bk.podium;
                            brutSt[G->bk.storeys <= BLK_MAX_STOREYS ? G->bk.storeys : BLK_MAX_STOREYS]++;
                            int st = 0;
                            for (int u = 1; u < G->nunit; ++u) st |= G->bk.secS[u] != G->bk.secS[0];
                            stepped += st;
                            /* HM9b1: a service slab's tower, its bridges (a corridor storey each), every storey within one of a corridor */
                            if (G->bk.form == BRF_SERVICE) {
                                const HBlock *bb = &G->bk;
                                const HVol *t = NULL, *m = &G->vol[0];
                                for (int v = 1; v < G->nvol; ++v) if (G->vol[v].role == HV_WING && G->vol[v].kind == HWING_SERVICE) t = &G->vol[v];
                                CHECK(t != NULL, "block %08x: a service slab without its tower", b->seed);
                                const uint32_t cm = home_block_corridors(bb);
                                for (int k = 1; k < bb->storeys; ++k)
                                    CHECK((cm >> k & 1u) || (cm >> (k + 1) & 1u) || (k > 0 && (cm >> (k - 1) & 1u)), "block %08x: storey %d of %d out of reach of a corridor", b->seed, k, bb->storeys);
                                svcN++; svcSt += bb->storeys;
                                for (int k = 0; k < 32; ++k) svcBr += cm >> k & 1u;
                                if (t) {
                                    svcGap += bb->svcEnd ? t->x0 - m->x1 : m->x0 - t->x1;
                                    svcRise += t->top - m->top; svcTop++;
                                    if (svTriN[bb->svcGenex] < 40) {   /* (the first 40 of each kind's triangles) */
                                        for (int lv = 0; lv < 2; ++lv) {
                                            SvcTris st = { bb->svcEnd ? m->x1 : m->x0, bb->svcEnd ? 1.0 : -1.0, 0 };
                                            home_shell(G, lv ? HSH_FAR : HSH_NEAR, NULL, svc_count_face, &st, NULL);
                                            svTri[bb->svcGenex][lv] += st.tris;
                                            if (st.tris > svTriMax[bb->svcGenex][lv]) svTriMax[bb->svcGenex][lv] = st.tris;
                                        }
                                        svTriN[bb->svcGenex]++;
                                    }
                                    if (bb->svcGenex) {   /* HM9b2: Genex's: round, its drum clear of the end wall and the street line */
                                        gxN++; gxOut += bb->svcOut; gxD += t->x1 - t->x0; gxPorch += home_block_svc_porch(bb, t->z0);
                                        CHECK(fabsf((t->x1 - t->x0) - (t->z1 - t->z0)) < 1e-3f, "block %08x: Genex's shaft not round", b->seed);
                                        CHECK((bb->svcEnd ? t->x0 - m->x1 : m->x0 - t->x1) - bb->svcOut >= 1.0f - 1e-3f, "block %08x: the drum within 1 m of the end wall", b->seed);
                                        CHECK(t->z0 - bb->svcOut >= -1e-3f, "block %08x: the drum past the street line", b->seed);
                                    }
                                    if (!svcShown) {
                                        svcShown = 1;
                                        /* (svc_street: from the street 60 m out, square on the tower; svc_under: under the bridges looking up; svc_air:
                                         * 150 m off the corner at the roof's height; svc_far: 600 m out) */
                                        const float txm = 0.5f * (t->x0 + t->x1), xe = bb->svcEnd ? m->x1 : m->x0, gx = 0.5f * (xe + (bb->svcEnd ? t->x0 : t->x1));
                                        const double H = t->top;
                                        const float tzm = 0.5f * (t->z0 + t->z1), so = bb->svcEnd ? 1.0f : -1.0f;
                                        const struct { const char *nm; float ex, ez, tx, tz; double ey, ty; } V[10] = {
                                            { "svc_street", txm - (bb->svcEnd ? 25.0f : -25.0f), m->z0 - 55.0f, 0.5f * (txm + xe), m->z0, 1.6, 0.45 * H },
                                            { "svc_under", gx, m->z0 - 4.0f, gx, m->z0 + 2.0f, 1.6, 30.0 },
                                            { "svc_air", txm + (bb->svcEnd ? 90.0f : -90.0f), m->z0 - 110.0f, 0.5f * (m->x0 + m->x1), m->z1, H, 0.6 * H },
                                            { "svc_back", 0.5f * (m->x0 + m->x1), m->z1 + 70.0f, 0.5f * (m->x0 + m->x1), m->z1, 1.6, 0.5 * H },
                                            { "svc_far", txm, m->z0 - 600.0f, 0.5f * (txm + xe), m->z0, 20.0, 0.5 * H },
                                            /* (HM9b2: svc_up from the tower's foot, D6's, up at its crown; svc_crown level with the crown, 45 m off) */
                                            { "svc_up", txm + so * 3.0f, t->z0 - 7.0f, txm, tzm, 1.6, H - 6.0 },
                                            { "svc_crown", txm + so * 32.0f, t->z0 - 32.0f, txm, tzm, H - 3.0, H - 5.0 },
                                            /* (svc_q from the street off the tower's front corner, 70 m; svc_hi from the air the same way; svc_dist 450 m) */
                                            { "svc_q", txm + so * 40.0f, t->z0 - 58.0f, txm - so * 6.0f, tzm, 1.6, 0.42 * H },
                                            { "svc_hi", txm + so * 85.0f, t->z0 - 95.0f, txm - so * 10.0f, tzm, 0.9 * H, 0.6 * H },
                                            { "svc_dist", txm + so * 260.0f, t->z0 - 370.0f, txm - so * 10.0f, tzm, 12.0, 0.55 * H } };
                                        for (int v = 0; v < 10; ++v) {
                                            double ex, ez, tx, tz;
                                            home_to_world(G, V[v].ex, V[v].ez, &ex, &ez);
                                            home_to_world(G, V[v].tx, V[v].tz, &tx, &tz);
                                            const double gy = city_ground_y(tx, tz), ey = city_ground_y(ex, ez) + SIDEWALK_HEIGHT + V[v].ey, dd = hypot(tx - ex, tz - ez);
                                            printf("view %s --cam %.2f %.2f %.1f %.1f %.2f   (block %08x, %d storeys)\n", V[v].nm, ex, ez, atan2(tx - ex, -(tz - ez)) * 57.2958,
                                                   atan2(gy + SIDEWALK_HEIGHT + V[v].ty - ey, dd) * 57.2958, ey, b->seed, bb->storeys);
                                        }
                                    }
                                }
                            }
                        }
                        if (shells < 12) {
                            LkFaces nf = { 0, 0 }, ff = { 0, 0 };
                            home_shell(G, HSH_NEAR, NULL, lk_count_face, &nf, NULL);
                            home_shell(G, HSH_FAR, NULL, lk_count_face, &ff, NULL);
                            CHECK(nf.n > 100 && ff.n >= 5, "block %08x: a block shell has %d faces near, %d far", b->seed, nf.n, ff.n);
                            shells++;
                        }
                    }
                    if (!G->empty) {
                        /* (blocks_acc_<kind>: 16 m out, square on, eye high, looking a third of the way up) */
                        /* (blocks_stair_*: a walk-up's stair panes close, its lobby from 4 m and askew, a landing window from the
                         * pavement; a lift block's lobby, both its core's panes) */
                        const int sk = G->bk.access == BLKA_WALKUP && G->bk.ground == BLKG_FLATS ? (G->bk.lift ? 1 : 0) : -1;
                        if (sk >= 0 && !shownStair[sk] && G->bk.storeys >= 4) {
                            shownStair[sk] = 1;
                            const HVol *m = &G->vol[0];
                            const float cx = G->bk.cx[0];
                            const double sh = home_block_floor(G, 2) - home_block_floor(G, 1);
                            const struct { const char *nm; float ex, ez; double ly; } V[4] = {
                                { "lobby", cx, m->z0 - 4.0f, home_block_floor(G, 0) + 1.3 },
                                { "askew", cx - 3.5f, m->z0 - 2.5f, home_block_floor(G, 0) + 1.3 },
                                { "landing", cx + 1.5f, m->z0 - 6.5f, home_block_floor(G, 2) + 0.5 * sh + 0.3 },
                                { "lift", cx, m->z0 - 5.0f, home_block_floor(G, 0) + 1.3 } };
                            for (int v = sk ? 3 : 0; v < (sk ? 4 : 3); ++v) {
                                double ex, ez, tx, tz;
                                home_to_world(G, V[v].ex, V[v].ez, &ex, &ez);
                                home_to_world(G, cx, m->z0, &tx, &tz);
                                const double gy = city_ground_y(tx, tz), ey = city_ground_y(ex, ez) + SIDEWALK_HEIGHT + 1.6, dd = hypot(tx - ex, tz - ez);
                                printf("view blocks_stair_%s --cam %.2f %.2f %.1f %.1f %.2f   (block %08x)\n", V[v].nm, ex, ez, atan2(tx - ex, -(tz - ez)) * 57.2958,
                                       atan2(gy + SIDEWALK_HEIGHT + V[v].ly - ey, dd) * 57.2958, ey, b->seed);
                            }
                        }
                        /* (blocks_balc_<kind>: a face with them, 14 m out square on and 6 m out along it looking up; the back's
                         * from behind) */
                        if (G->bk.balc != BLKB_NONE && !shownBalc[G->bk.balc] && G->bk.storeys >= 4) {
                            shownBalc[G->bk.balc] = 1;
                            const HVol *m = &G->vol[0];
                            const int back = !(G->bk.balcFace & 1u);
                            const float zf = back ? m->z1 : m->z0, out = back ? 1.0f : -1.0f, xm = 0.5f * (m->x0 + m->x1);
                            const double h = home_block_floor(G, G->bk.storeys) + G->bk.parapet;
                            const struct { const char *sfx; float ex, ez, tx; double aim; } V[2] = {
                                { "n", xm, zf + out * 14.0f, xm, 0.35 * h }, { "c", xm - 9.0f, zf + out * 6.0f, xm - 2.0f, 0.3 * h } };
                            for (int v = 0; v < 2; ++v) {
                                double ex, ez, tx, tz;
                                home_to_world(G, V[v].ex, V[v].ez, &ex, &ez);
                                home_to_world(G, V[v].tx, zf, &tx, &tz);
                                const double ey = city_ground_y(ex, ez) + SIDEWALK_HEIGHT + 1.7, dd = hypot(tx - ex, tz - ez);
                                printf("view blocks_balc_%s_%s --cam %.2f %.2f %.1f %.1f %.2f   (%s %s, %d storeys, the %s, %s)\n", home_block_balc_name(G->bk.balc), V[v].sfx,
                                       ex, ez, atan2(tx - ex, -(tz - ez)) * 57.2958, atan2(city_ground_y(tx, tz) + V[v].aim - ey, dd) * 57.2958, ey,
                                       est ? "estate" : "suburb", AN[a], G->bk.storeys, back ? "back" : "front", home_block_access_name(G->bk.access));
                            }
                        }
                        if (shownBank < 3 && a) {   /* HM8b3: views of the first letter-box banks outside, from in front */
                            static PmInstances I;
                            static HDress D;
                            static float dy0[HG_MAX_UNITS];
                            const HVol *m = &G->vol[0];
                            Pm pm;
                            I.n = 0;
                            pm_begin(&pm, NULL, &I, PM_LOD1);
                            uint8_t *keep = D.unit;
                            uint16_t *keepLeaf = D.leaf;
                            const uint32_t cap = D.capUnit;
                            memset(&D, 0, sizeof(D));
                            D.unit = keep; D.leaf = keepLeaf; D.capUnit = cap;
                            D.pm = &pm; D.sx = 1.0f;
                            home_shell_kit(G, dy0, ct_no_face, NULL, NULL, &D);
                            for (uint32_t i = 0; i < I.n; ++i) {
                                const PmInstance *pi = &I.v[i];
                                if (pi->module != PMK_H_MAILBOX) continue;   /* (on the lobby's front, or a void deck's core) */
                                double ex, ez, tx, tz;
                                const float nx = pi->xf[2], nz = pi->xf[10], nl = sqrtf(nx * nx + nz * nz) > 1e-3f ? sqrtf(nx * nx + nz * nz) : 1.0f;   /* (out of its face) */
                                home_to_world(G, pi->xf[3] + 3.5f * nx / nl, pi->xf[11] + 3.5f * nz / nl, &ex, &ez);
                                home_to_world(G, pi->xf[3], pi->xf[11], &tx, &tz);
                                const double ey = city_ground_y(ex, ez) + SIDEWALK_HEIGHT + 1.6, dd = hypot(tx - ex, tz - ez);
                                printf("view blocks_bank_%d --cam %.2f %.2f %.1f %.1f %.2f   (%s %s, %s, %s, kit %d)\n", shownBank, ex, ez,
                                       atan2(tx - ex, -(tz - ez)) * 57.2958, atan2(city_ground_y(tx, tz) + 1.2 - ey, dd) * 57.2958, ey,
                                       est ? "estate" : "suburb", "flats", pi->xf[11] < m->z0 + 0.5f ? "the front" : "a void deck", home_block_access_name(G->bk.access), (int)home_block_kit(G));
                                shownBank++;
                                break;
                            }
                        }
                        for (int q = 0; q < G->nsite; ++q) {   /* HM8b3: a view of each bin store make's first */
                            const HSite *k = &G->site[q];
                            if (k->kind != HE_BINS || k->thing >= BST_COUNT || shownStore[k->thing]) continue;
                            shownStore[k->thing] = 1;
                            const float xm = 0.5f * (k->x0 + k->x1);
                            double ex, ez, tx, tz;
                            home_to_world(G, k->x0 - 4.5f, k->z0 - 2.0f, &ex, &ez);   /* (from beside it and a little out: one behind its block too) */
                            home_to_world(G, xm, 0.5f * (k->z0 + k->z1), &tx, &tz);
                            const double ey = city_ground_y(ex, ez) + SIDEWALK_HEIGHT + 2.4, dd = hypot(tx - ex, tz - ez);
                            printf("view blocks_store_%s --cam %.2f %.2f %.1f %.1f %.2f   (%s %s, %d bins, %s)\n", home_block_bin_name(k->thing), ex, ez,
                                   atan2(tx - ex, -(tz - ez)) * 57.2958, atan2(city_ground_y(tx, tz) + 0.8 - ey, dd) * 57.2958, ey,
                                   est ? "estate" : "suburb", AN[a], k->n, k->z0 > G->vol[0].z1 ? "back" : "front");
                            home_to_world(G, xm, k->z0 - 2.5f, &ex, &ez);   /* (and from over its mouth, to see in) */
                            const double ey2 = city_ground_y(ex, ez) + SIDEWALK_HEIGHT + 4.5, dd2 = hypot(tx - ex, tz - ez);
                            printf("view blocks_storein_%s --cam %.2f %.2f %.1f %.1f %.2f\n", home_block_bin_name(k->thing), ex, ez,
                                   atan2(tx - ex, -(tz - ez)) * 57.2958, atan2(city_ground_y(tx, tz) + 0.5 - ey2, dd2) * 57.2958, ey2);
                        }
                        /* HM9a1: each brutalist form's first (a podium's, stepped wings'), three-quarters on from 45 m out; a terraced
                         * section's from behind, its steps */
                        if (G->bk.brut) {
                            int st = 0;
                            for (int u = 1; u < G->nunit; ++u) st |= G->bk.secS[u] != G->bk.secS[0];
                            const int fk[3] = { G->bk.form, G->bk.podium ? BRF_COUNT : -1, st ? BRF_COUNT + 1 : -1 };
                            for (int q = 0; q < 3; ++q) {
                                if (fk[q] < 0 || shownForm[fk[q]]) continue;
                                shownForm[fk[q]] = 1;
                                const double h = home_block_floor(G, G->bk.storeys) + G->bk.parapet;
                                const int back = fk[q] == BRF_TERRACE;
                                const DVec2 fm = dadd(o, dadd(dscale(t, 0.5 * (x0 + x1)), dscale(nn, back ? p->front + G->bk.depth : p->front)));
                                /* (from the first of a few places not in another block's footprint) */
                                DVec2 eye = dadd(fm, dadd(dscale(nn, back ? 30.0 : -32.0), dscale(t, 32.0)));
                                static const double TRY[8][2] = { { 32, 32 }, { 32, -32 }, { 45, 20 }, { 45, -20 }, { 24, 12 }, { 24, -12 }, { 60, 0 }, { 18, 0 } };   /* (out, along) */
                                for (int c = 0; c < 8; ++c) {
                                    const DVec2 e = dadd(fm, dadd(dscale(nn, back ? TRY[c][0] - 2.0 : -TRY[c][0]), dscale(t, TRY[c][1])));
                                    int in = 0;
                                    for (int r = 0; r < n && !in; ++r) {
                                        if (!home_arch_block(hp[r].arch) || (r >= k && r < j)) continue;
                                        const DVec2 d = dsub(e, dv(hp[r].ox, hp[r].oz));
                                        const double pu = d.x * hp[r].tx + d.z * hp[r].tz, pv = d.x * hp[r].nx + d.z * hp[r].nz;
                                        in = pu > hp[r].u0 - 1.0 && pu < hp[r].u1 + 1.0 && pv > hp[r].front - 1.0 && pv < hp[r].front + 19.0;
                                    }
                                    if (!in) { eye = e; break; }
                                }
                                const DVec2 look = dsub(fm, eye);
                                const double ey = city_ground_y(eye.x, eye.z) + SIDEWALK_HEIGHT + 1.7;
                                char nm[32];
                                snprintf(nm, sizeof(nm), "%s", fk[q] == BRF_COUNT ? "podium" : fk[q] == BRF_COUNT + 1 ? "stepped" : home_block_form_name(fk[q]));
                                for (char *c = nm; *c; ++c) if (*c == ' ' || *c == '-') *c = '_';
                                printf("view blocks_brut_%s --cam %.2f %.2f %.1f %.1f %.2f   (%s, %d storeys, %s, %d sections)\n", nm, eye.x, eye.z,
                                       atan2(look.x, -look.z) * 57.2958, atan2(city_ground_y(fm.x, fm.z) + 0.4 * h - ey, dlen(look)) * 57.2958, ey,
                                       est ? "estate" : "suburb", G->bk.storeys, home_block_form_name(G->bk.form), j - k);
                            }
                        }
                        /* HM9a3: the concrete and the kit, each from where it shows (graph points, home_to_world): a deck slab's back
                         * (its fins, G1's frames) and its front (F3's troughs, the heavy deck fronts), an end at its foot (G3's
                         * slogan), under a pilotis slab (the pier heads), a point's shaft mouth (S6's screen), a front up close
                         * (F1's spandrels); with --extras forced on every block, so each is there to see */
                        if (G->bk.brut) {
                            static int shownA3[8];
                            const HVol *m0 = &G->vol[0];
                            const float xm = 0.5f * (m0->x0 + m0->x1), zm = 0.5f * (m0->z0 + m0->z1);
                            const float h = home_block_floor(G, G->bk.storeys);
                            /* name, look at (x, y over the ground, z), from (x, z) and an eye over the ground */
                            struct { const char *nm; int ok; float lx, ly, lz, ex, ez, ey; } V[7] = {
                                { "a3_back", G->bk.form == BRF_DECK, xm, 0.45f * h, m0->z1, xm + 12.0f, m0->z1 + 34.0f, 1.7f },
                                { "a3_end", G->bk.ground != BLKG_VOID && G->bk.form != BRF_RING && G->bk.form != BRF_HORSESHOE,
                                  m0->x0, 0.35f * h, zm, m0->x0 - 26.0f, zm - 12.0f, 1.7f },
                                { "a3_slogan", G->bk.ground != BLKG_VOID && G->bk.form != BRF_RING && G->bk.form != BRF_HORSESHOE,
                                  m0->x0, 2.2f, zm, m0->x0 - 11.0f, zm - 3.0f, 1.7f },
                                { "a3_decks", G->bk.access == BLKA_DECK || G->bk.access == BLKA_GALLERY, xm, home_block_floor(G, 3) + 1.0f, m0->z0,
                                  xm + 9.0f, m0->z0 - 16.0f, 1.7f },
                                { "a3_piers", G->bk.form == BRF_PILOTIS, m0->x0 + 9.0f, 2.6f, zm, m0->x0 + 2.0f, m0->z0 - 9.0f, 1.7f },
                                { "a3_screen", G->bk.form == BRF_POINT, 0, 0, 0, 0, 0, 0 },
                                { "a3_spandrel", G->bk.spandrel != 0, xm, home_block_floor(G, 2) + 1.0f, m0->z0, xm + 6.0f, m0->z0 - 14.0f, 1.7f },
                            };
                            if (V[5].ok) {   /* (the shaft: its mouth's middle, from out along the end) */
                                V[5].ok = 0;
                                for (int vi = 1; vi < G->nvol; ++vi) {
                                    const HVol *s = &G->vol[vi];
                                    if (s->role != HV_WING || s->kind != HWING_SHAFT) continue;
                                    const int e = G->bk.shaftEnd;
                                    const float xo = e ? s->x1 : s->x0, zc = 0.5f * (s->z0 + s->z1);
                                    V[5].ok = 1; V[5].lx = xo; V[5].ly = 0.4f * s->top; V[5].lz = zc;
                                    V[5].ex = xo + (e ? 22.0f : -22.0f); V[5].ez = zc - 6.0f; V[5].ey = 1.7f;
                                    break;
                                }
                            }
                            for (int q = 0; q < 7; ++q) {
                                if (!V[q].ok || shownA3[q] >= 2) continue;
                                shownA3[q]++;
                                double lx, lz, ex, ez;
                                home_to_world(G, V[q].lx, V[q].lz, &lx, &lz);
                                home_to_world(G, V[q].ex, V[q].ez, &ex, &ez);
                                const double gy = city_ground_y(ex, ez) + SIDEWALK_HEIGHT, ey = gy + V[q].ey, ly = city_ground_y(lx, lz) + SIDEWALK_HEIGHT + V[q].ly;
                                printf("view %s%d --cam %.2f %.2f %.1f %.1f %.2f   (%s, %s, %d storeys, kit %s)\n", V[q].nm, shownA3[q], ex, ez,
                                       atan2(lx - ex, -(lz - ez)) * 57.2958, atan2(ly - ey, hypot(lx - ex, lz - ez)) * 57.2958, ey,
                                       est ? "estate" : "suburb", home_block_form_name(G->bk.form), G->bk.storeys, home_block_kit_name(home_block_kit(G)));
                            }
                        }
                        /* HM9a2a: a horseshoe's first two: through its mouth, in its court, from behind, from the air; its centre
                         * for the z-fight scan */
                        /* HM9a2b: a ring's first two: through its street gate, in its court, a corner from outside, from the
                         * air; its centre for the z-fight scan */
                        static int shownRing = 0;
                        if (p->facet == 1 && p->form == BRF_RING && p->unit == 0 && shownRing < 2) {
                            shownRing++;
                            const double C[2] = { p->ccx, p->ccz }, h = home_block_floor(G, G->bk.storeys) + G->bk.parapet, gy = city_ground_y(C[0], C[1]);
                            const DVec2 out = dv(p->nx, p->nz), al = dv(p->tx, p->tz);
                            const DVec2 dg = dadd(out, al);
                            /* (a corner's views from past its knuckle's outer corner, cr1 out along both sides' normals) */
                            static const struct { const char *nm; int corner; double dist, add, up, aim; } RV[5] = {
                                { "gate", 0, 1.05, 0.0, 1.7, 0.2 }, { "court", 0, 0.05, 0.0, 1.7, 0.5 }, { "corner", 1, 1.4142, 22.0, 1.7, 0.45 },
                                { "face", 0, 1.0, 55.0, 1.7, 0.45 }, { "air", 1, 1.4142, 30.0, 70.0, 0.2 } };
                            for (int q = 0; q < 5; ++q) {
                                const DVec2 dir = RV[q].corner ? dscale(dg, 1.0 / dlen(dg)) : out;
                                const DVec2 eye = dadd(dv(C[0], C[1]), dscale(dir, RV[q].dist * p->cr1 + RV[q].add));
                                const DVec2 look = q == 1 ? dscale(out, -1.0) : dsub(dv(C[0], C[1]), eye);
                                const double ey = city_ground_y(eye.x, eye.z) + SIDEWALK_HEIGHT + RV[q].up;
                                printf("view rg%d_%s --cam %.2f %.2f %.1f %.1f %.2f   (ring, %d storeys)\n", shownRing, RV[q].nm, eye.x, eye.z,
                                       atan2(look.x, -look.z) * 57.2958, atan2(gy + RV[q].aim * h - ey, q == 1 ? 25.0 : dlen(look)) * 57.2958, ey, G->bk.storeys);
                            }
                            printf("zfight rg%d %.2f %.2f %.0f\n", shownRing, C[0], C[1], p->cr1 + 2.0);
                        }
                        static int shownHorse = 0;
                        if (p->facet == 1 && p->form == BRF_HORSESHOE && shownHorse < 2) {
                            shownHorse++;
                            const double C[2] = { p->ccx, p->ccz }, beta = p->ca0 - 0.5 * (2.0 * 3.14159265358979 - p->cspan);
                            const double h = home_block_floor(G, G->bk.storeys) + G->bk.parapet, gy = city_ground_y(C[0], C[1]);
                            static const struct { const char *nm; double ang, dist, up, aim; } HV[4] = {
                                { "mouth", 0.0, 1.0, 1.7, 0.45 }, { "court", 0.0, 0.25, 1.7, 0.55 }, { "back", 3.14159, 1.35, 1.7, 0.4 }, { "air", 0.7, 1.9, 60.0, 0.3 } };
                            for (int q = 0; q < 4; ++q) {
                                const double a = beta + HV[q].ang, r = HV[q].dist * p->cr1;
                                const DVec2 eye = dv(C[0] + cos(a) * r, C[1] + sin(a) * r), look = dsub(dv(C[0], C[1]), eye);
                                const double ey = city_ground_y(eye.x, eye.z) + SIDEWALK_HEIGHT + HV[q].up;
                                printf("view hs%d_%s --cam %.2f %.2f %.1f %.1f %.2f   (horseshoe, %d facets, %d storeys)\n", shownHorse, HV[q].nm, eye.x, eye.z,
                                       atan2(look.x, -look.z) * 57.2958, atan2(gy + HV[q].aim * h - ey, dlen(look)) * 57.2958, ey, p->nfacet, G->bk.storeys);
                            }
                            printf("zfight hs%d %.2f %.2f %.0f\n", shownHorse, C[0], C[1], p->cr1 + 2.0);
                        }
                        const int kinds[3] = { G->bk.access, G->bk.ground == BLKG_VOID ? BLKA_COUNT : -1, G->bk.ground == BLKG_SHOPS ? BLKA_COUNT + 1 : -1 };
                        for (int q = 0; q < 3; ++q) {
                            const int kq = kinds[q];
                            if (kq < 0 || shownAcc[kq]) continue;
                            shownAcc[kq] = 1;
                            const double h = home_block_floor(G, G->bk.storeys) + G->bk.parapet;
                            const DVec2 fm = dadd(o, dadd(dscale(t, 0.5 * (x0 + x1)), dscale(nn, p->front)));
                            const DVec2 eye = dsub(fm, dscale(nn, 16.0)), look = dsub(fm, eye);
                            const double ey = city_ground_y(eye.x, eye.z) + SIDEWALK_HEIGHT + 1.7;
                            char nm[32];
                            snprintf(nm, sizeof(nm), "%s", kq == BLKA_COUNT ? "void" : kq == BLKA_COUNT + 1 ? "shops" : home_block_access_name(kq));
                            for (char *c = nm; *c; ++c) if (*c == ' ' || *c == '-') *c = '_';
                            printf("view blocks_acc_%s --cam %.2f %.2f %.1f %.1f %.2f   (%s %s, %d storeys, %s, %s)\n", nm, eye.x, eye.z, atan2(look.x, -look.z) * 57.2958,
                                   atan2(city_ground_y(fm.x, fm.z) + 0.33 * h - ey, dlen(look)) * 57.2958, ey, est ? "estate" : "suburb", AN[a],
                                   G->bk.storeys, home_block_access_name(G->bk.access), home_block_ground_name(G->bk.ground));
                            if (kq == BLKA_LANDINGS) {
                                /* (and B3's stair, on its end wall: from 10 m out past that end and 4 m out from the front) */
                                const HVol *m = &G->vol[0];
                                const float xe = G->bk.escEnd ? m->x1 : m->x0, sx = G->bk.escEnd ? 1.0f : -1.0f;
                                double tx, tz, ex, ez;
                                home_to_world(G, xe, 0.5f * (m->z0 + m->z1), &tx, &tz);
                                home_to_world(G, xe + sx * 10.0f, m->z0 - 4.0f, &ex, &ez);
                                const double ey2 = city_ground_y(ex, ez) + SIDEWALK_HEIGHT + 1.7, dd = hypot(tx - ex, tz - ez);
                                printf("view blocks_acc_landings_end --cam %.2f %.2f %.1f %.1f %.2f   (B3's end wall)\n", ex, ez, atan2(tx - ex, -(tz - ez)) * 57.2958,
                                       atan2(city_ground_y(tx, tz) + 0.4 * h - ey2, dd) * 57.2958, ey2);
                            }
                        }
                    }
                    if (shown[est][a] < views && !G->empty) {
                        const double fz = p->front, h = home_block_floor(G, G->bk.storeys) + G->bk.parapet;
                        const DVec2 fm = dadd(o, dadd(dscale(t, 0.5 * (x0 + x1)), dscale(nn, fz)));
                        const double gy = city_ground_y(fm.x, fm.z);
                        for (int s = 0; s < 2; ++s) {
                            /* (n: 14 m out, square on; m: down the street, on the pavement 1.5 m out from the plot's line and 35 m
                             * along from the block's middle, looking back at it) */
                            const DVec2 eye = s ? dadd(dadd(o, dscale(t, 0.5 * (x0 + x1) + 35.0)), dscale(nn, -1.5)) : dsub(fm, dscale(nn, 14.0)),
                                        look = dsub(fm, eye);
                            const double ey = city_ground_y(eye.x, eye.z) + SIDEWALK_HEIGHT + 1.7, aim = s ? 0.45 * h : 0.3 * h;
                            printf("view blocks_%s_%s_%d%s --cam %.2f %.2f %.1f %.1f %.2f   (%s, %d storeys, %s, %s, %d sections, front %.1f m%s)\n",
                                   est ? "estate" : "suburb", AN[a], shown[est][a], s ? "m" : "n", eye.x, eye.z,
                                   atan2(look.x, -look.z) * 57.2958, atan2(gy + aim - ey, dlen(look)) * 57.2958, ey,
                                   est ? "estate" : "suburb", G->bk.storeys, home_block_access_name(G->bk.access), home_block_ground_name(G->bk.ground),
                                   j - k, p->front, p->court ? ", a court" : "");
                        }
                        {
                            const DVec2 eye = dsub(fm, dscale(nn, 110.0)), c = dadd(fm, dscale(nn, 0.5 * (p->depth - fz)));
                            const DVec2 look = dsub(c, eye);
                            const double ey = gy + 70.0;
                            printf("view blocks_%s_%s_%da --cam %.2f %.2f %.1f %.1f %.2f   (from the air)\n", est ? "estate" : "suburb",
                                   AN[a], shown[est][a], eye.x, eye.z, atan2(look.x, -look.z) * 57.2958,
                                   atan2(city_ground_y(c.x, c.z) - ey, dlen(look)) * 57.2958, ey);
                        }
                        shown[est][a]++;
                        if (tn < 8) { tcx[tn] = (int)floor(fm.x / CHUNK_SIZE); tcz[tn] = (int)floor(fm.z / CHUNK_SIZE); tkind[tn++] = est * 3 + a; }
                    }
                    k = j;
                }
                if (!est) { suburbs++; subBlk += any; }
            }
        }
    }
    static const char *const PL[2] = { "suburbs", "estates" }, *const *const AR = AN;
    printf("  estates %d, laid with blocks %d (%.2f; the rest the estates' slabs); suburb blocks %d, with a street side of blocks %d (%.2f); %ld houses beside\n",
           estates, estBlk, estates ? (double)estBlk / estates : 0.0, suburbs, subBlk, suburbs ? (double)subBlk / suburbs : 0.0, houses);
    for (int e = 0; e < 2; ++e)
        for (int a = 0; a < 3; ++a)
            if (rows[e][a])
                printf("  %-8s %-9s %5ld blocks, %5ld sections (%.1f a block), storeys mean %.1f, most %ld\n", PL[e], AR[a], rows[e][a], secs[e][a],
                       (double)secs[e][a] / rows[e][a], (double)storeys[e][a] / rows[e][a], maxSt[e][a]);
    for (int a = 0; a < 3; ++a) {
        long t = 0;
        for (int k = 0; k < BLKA_COUNT; ++k) t += access[a][k];
        if (!t) continue;
        printf("  %-9s access:", AR[a]);
        for (int k = 0; k < BLKA_COUNT; ++k) if (access[a][k]) printf(" %s %.1f%%", home_block_access_name(k), 100.0 * access[a][k] / t);
        printf("; ground:");
        for (int k = 0; k < BLKG_COUNT; ++k) if (ground[a][k]) printf(" %s %.1f%%", home_block_ground_name(k), 100.0 * ground[a][k] / t);
        printf("; balconies:");
        for (int k = 0; k < BLKB_COUNT; ++k) if (balcs[a][k]) printf(" %s %.1f%%", home_block_balc_name(k), 100.0 * balcs[a][k] / t);
        printf("\n");
    }
    const long nrow = rows[0][0] + rows[0][1] + rows[0][2] + rows[1][0] + rows[1][1] + rows[1][2];
    {   /* HM9a1 */
        long t = 0;
        for (int k = 0; k < BRF_COUNT; ++k) t += forms[k];
        if (t) {
            printf("  brutalist forms:");
            for (int k = 0; k < BRF_COUNT; ++k) printf(" %s %.1f%%", home_block_form_name(k), 100.0 * forms[k] / t);
            printf("; podium %.1f%%, stepped wings %.1f%%; storeys:", 100.0 * podia / t, 100.0 * stepped / t);
            for (int k = 0; k <= BLK_MAX_STOREYS; ++k) if (brutSt[k]) printf(" %d %.1f%%", k, 100.0 * brutSt[k] / t);
            printf("\n");
        }
    }
    printf("  blocks %ld, rows facing a court %ld; built nothing %ld; suburb flats in the ring's outer km %ld\n", nrow, courtRows, empty, outerFlats);
    CHECK(outerFlats == 0, "%ld suburb blocks of flats in the ring's outer kilometre", outerFlats);
    printf("  HM8c ground: %ld estates; parking courts %ld (%.2f an estate), gap courts %ld, lock-ups in courts %ld; bays %ld; pieces: aisles %ld, bay runs %ld,"
           " islands %ld, footways %ld, paths %ld, worn %ld, kerbs %ld, horseshoe courts %ld (1 in %.0f estates); lamps %ld, bollards %ld; gaps %ld\n", es.estates, es.courts,
           es.estates ? (double)es.courts / es.estates : 0.0, es.gapCourts, es.lockups, es.bays, es.pieces[EP_AISLE], es.pieces[EP_BAYS], es.pieces[EP_ISLAND],
           es.pieces[EP_FOOT], es.pieces[EP_PATH], es.pieces[EP_WORN], es.pieces[EP_KERB], es.pieces[EP_COURT],
           es.pieces[EP_COURT] ? (double)es.estates / es.pieces[EP_COURT] : 0.0, es.lamps, es.bolls, es.gaps);
    printf("  HM8c lobby paths checked %ld\n", lobbyPaths);
    printf("  HM9a2b rings %ld: corners closed %ld, rings with every lobby on an apron %ld, gates open %ld, roads in from the street %ld, bays %ld (%.1f a ring), shafts %ld\n",
           es.rings, es.rgCorners, es.rgLobbies, es.rgGates, es.rgRoads, es.rgBays, es.rings ? (double)es.rgBays / es.rings : 0.0, es.rgShafts);
    for (int kd = 0; kd < 2; ++kd)
        if (svTriN[kd]) printf("  HM9b2 %s towers (with bridges and crown): near %.0f triangles (most %ld), far %.0f (most %ld), over %ld\n", kd ? "Genex" : "Trellick",
                               (double)svTri[kd][0] / svTriN[kd], svTriMax[kd][0], (double)svTri[kd][1] / svTriN[kd], svTriMax[kd][1], svTriN[kd]);
    if (gxN) printf("  HM9b2 Genex towers %ld of %ld: shaft %.1f m across, drum %.1f m out round it, porch %.2f m\n", gxN, svcTop, gxD / gxN, gxOut / gxN, gxPorch / gxN);
    if (svcN) printf("  HM9b1 service slabs %ld (towers %ld): storeys %.1f mean, bridges %.1f a slab, gap %.1f m, tower %.1f m over the parapet\n", svcN, svcTop,
                     (double)svcSt / svcN, (double)svcBr / svcN, svcTop ? svcGap / svcTop : 0.0, svcTop ? svcRise / svcTop : 0.0);
    printf("  HM9a2a horseshoes %ld: joints closed %ld, lobbies in their courts %ld, proxies on their trapezoids %ld\n", es.horseshoes, es.hsJoints, es.hsLobbies,
           es.hsProxies);
    if (es.dense[0]) printf("%s\n", es.dense);
    {   /* (snag 2026-12-15) every block's chunk's near homes layer against the chunk system's cap (chunks.c: MAX_CHUNK_PAGES pages) */
        const uint32_t cap = (uint32_t)MAX_CHUNK_PAGES * PAGE_VERTS;
        uint32_t most = 0;
        int over = 0, mx = 0, mz = 0;
        long hist[8] = { 0 };
        long partsN[HOMES_PARTS_MAX + 1] = { 0 };
        for (int q = 0; q < nck; ++q) {
            /* (each part of its homes layer, as the streamer builds them: city_build_homes_part) */
            Mesh m;
            memset(&m, 0, sizeof(m));
            city_build_homes_part(ck[q][0], ck[q][1], 0, &m);
            const int np = m.homeParts;
            partsN[np <= HOMES_PARTS_MAX ? np : HOMES_PARTS_MAX]++;
            for (int pp = 0; pp < np; ++pp) {
                if (pp) { memset(&m, 0, sizeof(m)); city_build_homes_part(ck[q][0], ck[q][1], pp, &m); }
                if (m.count > most) { most = m.count; mx = ck[q][0]; mz = ck[q][1]; }
                over += m.count > cap;
                hist[m.count / (cap / 4) < 7 ? m.count / (cap / 4) : 7]++;
                mesh_free(&m);
            }
        }
        printf("  homes layers' parts in %d blocks' chunks (chunks by parts:", nck);
        for (int k = 1; k <= HOMES_PARTS_MAX; ++k) if (partsN[k]) printf(" %d %ld", k, partsN[k]);
        printf("): the most %u vertices (chunk %d,%d) of the cap's %u; %d over; by quarter of the cap:", most, mx, mz, cap, over);
        for (int k = 0; k < 8; ++k) printf(" %ld", hist[k]);
        printf("\n");
        CHECK(over == 0, "%d chunks' homes layers over the chunk system's %u vertices (the most %u)", over, cap, most);
    }
    {   /* the views' chunks' near layers (city_build_homes: the shells and kit), built twice, the second timed; and the slice's */
        const int sx = (int)floor(HOME_SLICE_X / CHUNK_SIZE), sz = (int)floor(HOME_SLICE_Z / CHUNK_SIZE);
        if (tn < 8) { tcx[tn] = sx; tcz[tn] = sz; tkind[tn++] = -1; }
        static const char *const KN[6] = { "suburb apartment", "suburb flats", "suburb brutalist", "estate apartment", "estate flats", "estate brutalist" };
        for (int i = 0; i < tn; ++i) {
            Mesh m;
            memset(&m, 0, sizeof(m));
            city_build_homes(tcx[i], tcz[i], &m);
            mesh_free(&m);
            memset(&m, 0, sizeof(m));
            const clock_t c0 = clock();
            city_build_homes(tcx[i], tcz[i], &m);
            const double ms = 1000.0 * (double)(clock() - c0) / CLOCKS_PER_SEC;
            printf("  chunk (%d,%d) of a view's %s: near layer %u triangles, %u kit instances, built in %.0f ms\n", tcx[i], tcz[i],
                   tkind[i] < 0 ? "slice (houses)" : KN[tkind[i]], m.count / 3, m.nkit, ms);
            mesh_free(&m);
        }
    }
    CHECK(force >= 0 || (estBlk > 0 && subBlk > 0), "no blocks laid (estates %d, suburbs %d)", estBlk, subBlk);
    city_home_force_block(-1);
    free(G); free(seen); free(hp); free(pa);
    printf("%d failure(s)\n", g_failures);
    return g_failures ? 1 : 0;
}

/* HM7b1b: what the suburbs' plots' backs face, by region (each forced over the home city's ring in turn): a lane, a row back
 * to back that this row draws the line with (shared) or that draws it (other), open ground; rows hard against the one before.
 * Checked: one line, one boundary: behind a plot that leaves its rear line to the row at its back, that row's rear line runs
 * (sampled along the plot's back, within 0.6 m of a shared plot's back in the block). And rows hard against each other close
 * the gap between them behind the nearer front (holes no more than one pair in fifty; BACKS_DEBUG in the environment prints
 * the first few holed pairs' lines). */
static int home_backs(int rays) {
    PlanArea *pa = (PlanArea *)malloc(sizeof(PlanArea));
    HomePlot *hp = (HomePlot *)malloc(sizeof(HomePlot) * HOME_MAX_PLOTS);
    uint32_t *seen = (uint32_t *)malloc(sizeof(uint32_t) * 8192);
    HGraph *ga = (HGraph *)malloc(sizeof(HGraph)), *gb = (HGraph *)malloc(sizeof(HGraph));
    if (!pa || !hp || !seen || !ga || !gb) fatal("out of memory surveying the backs");
    const DVec2 home = plan_town_centre(0, 0);
    printf("the plots' backs by region (%d rays through the home city's ring, each region forced), shares of plots:\n", rays);
    printf("  reg    plots   lane shared  other   open  touching  other's backs covered\n");
    for (int reg = 0; reg < PLAN_REGION_COUNT; ++reg) {
        city_home_force_region(reg);
        int nseen = 0;
        long plots = 0, by[4] = { 0 }, touch = 0, samples = 0, covered = 0, pairs = 0, holed = 0;
        double holeM = 0.0;
        for (int ray = 0; ray < rays; ++ray) {
            const double th = (ray + 0.5) * 2.0 * 3.14159265358979 / rays, dx = cos(th), dz = sin(th);
            const double end = ray_end(pa, home, dx, dz, 1);
            for (double r = end - 300.0; r > end - 3300.0 && r > 0.0; r -= 500.0) {
                const double px = home.x + r * dx, pz = home.z + r * dz;
                plan_area(px - 150.0, pz - 150.0, px + 150.0, pz + 150.0, pa);
                for (int i = 0; i < pa->nblocks; ++i) {
                    const Block *b = &pa->blocks[i];
                    if (b->zone != ZONE_SUBURB || b->lot.n < 3) continue;
                    int dup = 0;
                    for (int k = 0; k < nseen && !dup; ++k) dup = seen[k] == b->seed;
                    if (dup || nseen >= 8192) continue;
                    seen[nseen++] = b->seed;
                    const int n = city_block_plots(b, hp, HOME_MAX_PLOTS);
                    /* two rows hard against each other: the side line between them, built from both, closed from the street to
                     * the back (their lines drawn, either house's walls standing on it) */
                    for (int k = 0; k < n && pairs < 400; ++k) {
                        const HomePlot *p = &hp[k];
                        if (p->unit != 0 || !(p->nb & 1) || k == 0) continue;
                        const int a0 = k - hp[k - 1].units, b0 = k;
                        if (a0 < 0 || hp[a0].unit != 0 || k + p->units > n) continue;
                        city_home_row(&hp[a0], hp[k - 1].units, ga);
                        city_home_row(&hp[b0], p->units, gb);
                        if (ga->empty || gb->empty) continue;
                        const float la = ga->unit[ga->nunit - 1].x1, depth = fminf(ga->unit[0].depth, gb->unit[0].depth);
                        enum { NB = 200 };
                        uint8_t cov[NB] = { 0 };
                        for (int pass = 0; pass < 2; ++pass) {
                            const HGraph *g = pass ? gb : ga;
                            const float lx = pass ? 0.0f : la;
                            for (int i = 0; i < g->nbound; ++i) {
                                const HBound *bd = &g->bound[i];
                                if (!home_bound_drawn(g, bd) || fabsf(bd->x0 - lx) > 0.02f || fabsf(bd->x1 - lx) > 0.02f) continue;
                                for (int q = 0; q < NB; ++q) { const float z = depth * (q + 0.5f) / NB; if (z >= fminf(bd->z0, bd->z1) - 0.05f && z <= fmaxf(bd->z0, bd->z1) + 0.05f) cov[q] = 1; }
                            }
                            for (int i = 0; i < g->nvol; ++i) {
                                const HVol *v = &g->vol[i];
                                if (v->y0 > 0.01f || lx < v->x0 - 0.3f || lx > v->x1 + 0.3f) continue;
                                for (int q = 0; q < NB; ++q) { const float z = depth * (q + 0.5f) / NB; if (z >= v->z0 - 0.05f && z <= v->z1 + 0.05f) cov[q] = 1; }
                            }
                        }
                        /* (from the nearer house's front back: in front of it an open front or a hedge is the sheets') */
                        float zf = 1e9f;
                        for (int i = 0; i < ga->nvol; ++i) if (ga->vol[i].role <= HV_ROW) zf = fminf(zf, ga->vol[i].z0);
                        for (int i = 0; i < gb->nvol; ++i) if (gb->vol[i].role <= HV_ROW) zf = fminf(zf, gb->vol[i].z0);
                        int open = 0;
                        for (int q = 0; q < NB; ++q) open += !cov[q] && depth * (q + 0.5f) / NB > zf;
                        pairs++;
                        if (getenv("BACKS_DEBUG") && open * depth / NB > 0.3f && holed < 4) {
                            printf("    holed pair: %s %s | %s %s, depth %.1f, open from z", HM_ARCH[hp[a0].arch], home_style_name(hp[a0].style), HM_ARCH[p->arch], home_style_name(p->style), depth);
                            for (int q = 0; q < NB; ++q) if (!cov[q] && depth * (q + 0.5f) / NB > zf && (q == 0 || cov[q - 1])) printf(" %.1f", depth * (q + 0.5f) / NB);
                            printf("; nbFront %.2f, fronts %.2f %.2f\n", gb->nbFront, ga->unit[0].front, gb->unit[0].front);
                            for (int pass = 0; pass < 2; ++pass) {
                                const HGraph *g = pass ? gb : ga;
                                const float lx = pass ? 0.0f : la;
                                for (int i = 0; i < g->nbound; ++i) {
                                    const HBound *bd = &g->bound[i];
                                    if (fabsf(bd->x0 - lx) > 0.02f || fabsf(bd->x1 - lx) > 0.02f) continue;
                                    printf("      row %c line kind %d role %d z %.2f..%.2f drawn %d\n", pass ? 'b' : 'a', bd->kind, bd->role, bd->z0, bd->z1, home_bound_drawn(g, bd));
                                }
                                for (int i = 0; i < g->nvol; ++i) if (g->vol[i].y0 < 0.01f) printf("      row %c vol role %d x %.2f..%.2f z %.2f..%.2f\n", pass ? 'b' : 'a', g->vol[i].role, g->vol[i].x0, g->vol[i].x1, g->vol[i].z0, g->vol[i].z1);
                            }
                        }
                        holed += open * depth / NB > 0.3f;
                        holeM += open * depth / NB;
                    }
                    for (int k = 0; k < n; ++k) {
                        const HomePlot *p = &hp[k];
                        plots++;
                        by[p->back < 4 ? p->back : 0]++;
                        touch += (p->nb & 1) != 0;
                        if (p->back != HPB_OTHER) continue;
                        for (int s = 0; s < 3; ++s) {
                            const double u = p->u0 + (p->u1 - p->u0) * (0.2 + 0.3 * s);
                            const DVec2 q = dv(p->ox + p->tx * u + p->nx * p->depth, p->oz + p->tz * u + p->nz * p->depth);
                            samples++;
                            int hit = 0;
                            for (int j = 0; j < n && !hit; ++j) {
                                const HomePlot *o = &hp[j];
                                if (o->back != HPB_SHARED) continue;
                                const DVec2 o0 = dv(o->ox + o->tx * o->u0 + o->nx * o->depth, o->oz + o->tz * o->u0 + o->nz * o->depth);
                                const DVec2 t = dv(o->tx, o->tz), d = dsub(q, o0);
                                const double a = ddot(d, t);
                                hit = a > -0.3 && a < o->u1 - o->u0 + 0.3 && fabs(ddot(d, dv(o->nx, o->nz))) < 0.6;
                            }
                            covered += hit;
                        }
                    }
                }
            }
        }
        printf("  %-5s %6ld %6.2f %6.2f %6.2f %6.2f %9.2f %10.2f\n", plan_region_code(reg), plots, plots ? (double)by[HPB_LANE] / plots : 0.0,
               plots ? (double)by[HPB_SHARED] / plots : 0.0, plots ? (double)by[HPB_OTHER] / plots : 0.0, plots ? (double)by[HPB_OPEN] / plots : 0.0,
               plots ? (double)touch / plots : 0.0, samples ? (double)covered / samples : 1.0);
        printf("        touching rows' side lines holed: %.3f of %ld pairs, %.2f m a pair\n", pairs ? (double)holed / pairs : 0.0, pairs, pairs ? holeM / pairs : 0.0);
        CHECK(holed <= pairs / 50, "%s: %ld of %ld touching rows' shared side lines open behind the houses", plan_region_code(reg), holed, pairs);
        CHECK(samples == 0 || covered >= 0.9 * samples, "%s: the rear line behind a row that leaves it to the row at its back is there at %ld of %ld places",
              plan_region_code(reg), covered, samples);
    }
    city_home_force_region(-1);
    free(ga); free(gb);
    free(seen); free(hp); free(pa);
    printf("%d failure(s)\n", g_failures);
    return g_failures ? 1 : 0;
}

/* HM7b1c: the gates that open, by region (each forced over the home city's ring in turn, `chunks` chunks with houses a
 * region): the layout's (city_layout: collision, the E key) beside the meshes' (the homes layer's and the base layer's kit
 * leaves). Checked: every layout gate's leaves are in a mesh under its key, hinged where the layout has them, turning as far;
 * every mesh leaf belongs to a gate; a leaf's instances are its gate's modules. Printed by kind: how many, their leaves,
 * the share opening short of 90 degrees and the least, the sliders. */
static int home_gates(int chunks) {
    static const char *const KIND[HGW_COUNT] = { "front", "rear", "passage", "lane" };
    PlanArea *pa = (PlanArea *)malloc(sizeof(PlanArea));
    BlockLayout *L = (BlockLayout *)malloc(sizeof(BlockLayout));
    if (!pa || !L) fatal("out of memory surveying the gates");
    const DVec2 home = plan_town_centre(0, 0);
    printf("the gates that open by region (%d chunks with houses a region, each forced):\n", chunks);
    for (int reg = 0; reg < PLAN_REGION_COUNT; ++reg) {
        city_home_force_region(reg);
        long gates[HGW_COUNT] = { 0 }, leaves[HGW_COUNT] = { 0 }, shortL[HGW_COUNT] = { 0 }, slides[HGW_COUNT] = { 0 };
        float least[HGW_COUNT];
        for (int k = 0; k < HGW_COUNT; ++k) least[k] = 90.0f;
        int done = 0, tried = 0, seenN = 0, shown[HGW_COUNT + 2] = { 0 };
        int seen[512][2];
        for (int ray = 0; ray < 64 && done < chunks; ++ray) {
            const double th = (ray + 0.5) * 2.0 * 3.14159265358979 / 64, dx = cos(th), dz = sin(th);
            const double end = ray_end(pa, home, dx, dz, 1);
            for (double r = end - 400.0; r > end - 3000.0 && r > 0.0 && done < chunks; r -= 700.0) {
                const int cx = (int)floor((home.x + r * dx) / CHUNK_SIZE), cz = (int)floor((home.z + r * dz) / CHUNK_SIZE);
                int dup = 0;
                for (int k = 0; k < seenN && !dup; ++k) dup = seen[k][0] == cx && seen[k][1] == cz;
                if (dup || seenN >= 512) continue;
                seen[seenN][0] = cx; seen[seenN++][1] = cz;
                tried++;
                city_layout(cx, cz, L);
                if (!L->ngate) continue;
                done++;
                Mesh hm = { 0 }, bm = { 0 };
                city_build_homes(cx, cz, &hm);
                city_build_mesh(cx, cz, &bm);
                const double ox = cx * (double)CHUNK_SIZE, oz = cz * (double)CHUNK_SIZE;
                for (int i = 0; i < L->ngate; ++i) {
                    const HouseGate *g = &L->gate[i];
                    const int kd = g->kind < HGW_COUNT ? g->kind : 0;
                    gates[kd]++;
                    {   /* the captures' views (tools/gate_capture.py): a gate of each kind, a pair and a slider, from 4.5 m out
                         * on the side its leaves swing away from, at eye height */
                        const GateLeaf *l = &g->leaf[0];
                        const int slide = l->slide[0] != 0.0f || l->slide[1] != 0.0f;
                        const int vk = slide ? HGW_COUNT + 1 : g->nleaf == 2 && kd == HGW_FRONT ? HGW_COUNT : kd;
                        if (g->nleaf && !shown[vk]) {
                            static const char *const VK[HGW_COUNT + 2] = { "front", "rear", "passage", "lane", "pair", "slide" };
                            shown[vk] = 1;
                            double mx, mz;
                            if (g->nleaf == 2) { mx = 0.5 * (l->h[0] + g->leaf[1].h[0]); mz = 0.5 * (l->h[1] + g->leaf[1].h[1]); }
                            else { mx = l->h[0] + l->a[0] * 0.5 * l->len; mz = l->h[1] + l->a[1] * 0.5 * l->len; }
                            float sx, sz;
                            gate_turn(slide ? 1.5707963f : (l->angle >= 0.0f ? 1.5707963f : -1.5707963f), l->a[0], l->a[1], &sx, &sz);
                            /* (a single leaf from 30 degrees round towards its free end, so it is not seen edge on open; a rear
                             * door from 2.5 m, a lane being narrow) */
                            float ux = -sx, uz = -sz;
                            if (g->nleaf == 1 && !slide) {
                                float px, pz, qx, qz;
                                gate_turn(0.5236f, -sx, -sz, &px, &pz);
                                gate_turn(-0.5236f, -sx, -sz, &qx, &qz);
                                if (px * l->a[0] + pz * l->a[1] > qx * l->a[0] + qz * l->a[1]) { ux = px; uz = pz; } else { ux = qx; uz = qz; }
                            }
                            const double back = kd == HGW_REAR ? 2.5 : 4.5;
                            const double ex = mx + ux * back, ez = mz + uz * back, ey = g->y + 1.6, ty = g->y + 1.0;
                            printf("view gate_%s_%s --cam %.2f %.2f %.1f %.1f %.2f   (%s, %.0f degrees)\n", plan_region_code(reg), VK[vk], ex, ez,
                                   atan2(mx - ex, -(mz - ez)) * 57.2958, atan2(ty - ey, back) * 57.2958, ey, VK[vk],
                                   fabsf(l->angle) * 57.29578f);
                        }
                    }
                    const Mesh *m = kd == HGW_LANE ? &bm : &hm;
                    for (int f = 0; f < g->nleaf; ++f) {
                        const GateLeaf *l = &g->leaf[f];
                        leaves[kd]++;
                        const int slide = l->slide[0] != 0.0f || l->slide[1] != 0.0f;
                        slides[kd] += slide;
                        if (!slide) {
                            const float deg = fabsf(l->angle) * 57.29578f;
                            shortL[kd] += deg < 85.0f;
                            least[kd] = fminf(least[kd], deg);
                            CHECK(deg >= 30.0f || getenv("GATES_LAX"), "%s %s gate %08x at (%.1f, %.1f): a leaf opens only %.0f degrees",
                                  plan_region_code(reg), KIND[kd], g->key, l->h[0], l->h[1], deg);
                        }
                        /* its leaf in the mesh */
                        int found = 0;
                        for (uint32_t q = 0; q < m->nleaf && !found; ++q) {
                            const KitLeaf *k = &m->leaf[q];
                            if (k->key != g->key || fabs(k->h[0] + ox - l->h[0]) > 0.02 || fabs(k->h[1] + oz - l->h[1]) > 0.02) continue;
                            found = 1;
                            CHECK(fabsf(k->angle - l->angle) < 1e-3f && fabsf(k->slide[0] - l->slide[0]) < 1e-3f && fabsf(k->slide[1] - l->slide[1]) < 1e-3f,
                                  "%s %s gate %08x: the mesh turns its leaf %.2f, the layout %.2f", plan_region_code(reg), KIND[kd], g->key, k->angle, l->angle);
                            CHECK(k->n > 0 && k->first + k->n <= m->nkit, "%s gate %08x: its leaf's instances %u+%u of %u", KIND[kd], g->key, k->first, k->n, m->nkit);
                        }
                        CHECK(found, "%s %s gate %08x at (%.1f, %.1f): leaf %d not in the mesh", plan_region_code(reg), KIND[kd], g->key, l->h[0], l->h[1], f);
                    }
                }
                /* every mesh leaf a layout gate's */
                for (int pass = 0; pass < 2; ++pass) {
                    const Mesh *m = pass ? &bm : &hm;
                    for (uint32_t q = 0; q < m->nleaf; ++q) {
                        int found = 0;
                        for (int i = 0; i < L->ngate && !found; ++i) found = L->gate[i].key == m->leaf[q].key;
                        CHECK(found, "chunk %d %d: a %s leaf (key %08x) has no gate in the layout", cx, cz, pass ? "lane's" : "house's", m->leaf[q].key);
                    }
                }
                mesh_free(&hm); mesh_free(&bm);
            }
        }
        printf("  %-5s %d chunks (of %d):", plan_region_code(reg), done, tried);
        for (int k = 0; k < HGW_COUNT; ++k)
            if (gates[k]) printf("  %s %ld (%ld leaves, %.2f short of 90, least %.0f%s)", KIND[k], gates[k], leaves[k],
                                 leaves[k] - slides[k] ? (double)shortL[k] / (leaves[k] - slides[k]) : 0.0, least[k], slides[k] ? ", sliding" : "");
        printf("\n");
    }
    city_home_force_region(-1);
    free(L); free(pa);
    printf("%d failure(s)\n", g_failures);
    return g_failures ? 1 : 0;
}

/* HM7b2: the yards' things by region and style (each region forced over the home city's ring in turn, `rays` rays): the units
 * with a rear yard, the share with each make, and the rules (home_check_things) over every row; a view of the first of each
 * make a region (tools/home_capture.py's lines), from 3.5 m in front of it at eye height. */
static int g_thingStyle = -1;
static int home_things_survey(int rays) {
    enum { NK = HE_THING - HE_SHED + 1, NT = 8 };
    PlanArea *pa = (PlanArea *)malloc(sizeof(PlanArea));
    HomePlot *hp = (HomePlot *)malloc(sizeof(HomePlot) * HOME_MAX_PLOTS);
    uint32_t *seen = (uint32_t *)malloc(sizeof(uint32_t) * 8192);
    HGraph *g = (HGraph *)malloc(sizeof(HGraph));
    if (!pa || !hp || !seen || !g) fatal("out of memory surveying the yards' things");
    const DVec2 home = plan_town_centre(0, 0);
    printf("the yards' things by region and style (%d rays through the home city's ring, each region forced): shares of units\n", rays);
    for (int reg = 0; reg < PLAN_REGION_COUNT; ++reg) {
        if (g_thingStyle >= 0 && home_style_region(g_thingStyle) != reg) continue;
        city_home_force_region(reg);
        int nseen = 0;
        long units[HS_COUNT] = { 0 }, yards[HS_COUNT] = { 0 }, cnt[HS_COUNT][NK][NT];
        long fronts = 0, levels[4] = { 0 }, rows = 0;
        double ydep = 0.0;
        memset(cnt, 0, sizeof(cnt));
        int shown[NK][NT];
        memset(shown, 0, sizeof(shown));
        for (int ray = 0; ray < rays; ++ray) {
            const double th = (ray + 0.5) * 2.0 * 3.14159265358979 / rays, dx = cos(th), dz = sin(th);
            const double end = ray_end(pa, home, dx, dz, 1);
            for (double r = end - 300.0; r > end - 3300.0 && r > 0.0; r -= 500.0) {
                const double px = home.x + r * dx, pz = home.z + r * dz;
                plan_area(px - 150.0, pz - 150.0, px + 150.0, pz + 150.0, pa);
                for (int i = 0; i < pa->nblocks; ++i) {
                    const Block *b = &pa->blocks[i];
                    if (b->zone != ZONE_SUBURB || b->lot.n < 3) continue;
                    int dup = 0;
                    for (int k = 0; k < nseen && !dup; ++k) dup = seen[k] == b->seed;
                    if (dup || nseen >= 8192) continue;
                    seen[nseen++] = b->seed;
                    const int n = city_block_plots(b, hp, HOME_MAX_PLOTS);
                    for (int k = 0; k < n; k += hp[k].units > 0 ? hp[k].units : 1) {
                        if (hp[k].unit != 0) continue;
                        city_home_row(&hp[k], hp[k].units, g);
                        if (g->empty) continue;
                        rows++;
                        levels[g->level < 4 ? g->level : 3]++;
                        if (g->level > 0 && getenv("THINGS_DEBUG")) {   /* (why level 0 was rejected) */
                            BLog lg = { (char *)calloc(1, 1 << 16), 1 << 16, 0 };
                            HGraph *g2 = (HGraph *)malloc(sizeof(HGraph));
                            home_build(&hp[k], hp[k].units, g->affluence, g2, &lg);
                            for (char *ln = lg.buf; ln && *ln;) {
                                char *e = strchr(ln, '\n');
                                if (e) *e = 0;
                                if (strstr(ln, "reject")) printf("    %s %08x: %s\n", home_style_name(g->style), g->seed, ln);
                                if (!e) break;
                                ln = e + 1;
                            }
                            free(g2); free(lg.buf);
                        }
                        BLog log = { (char *)calloc(1, 4096), 4096, 0 };
                        CHECK(home_check_things(g, &log), "%s %s row %08x: its things break the rules: %s", plan_region_code(reg), home_style_name(g->style), g->seed, log.buf ? log.buf : "");
                        free(log.buf);
                        const int st = g->style;
                        for (int u = 0; u < g->nunit; ++u) {
                            units[st]++;
                            const float rd = g->unit[u].depth - home_unit_rear(g, u);
                            if (rd >= 1.2f) { yards[st]++; ydep += rd; }
                        }
                        for (int s = 0; s < g->nsite; ++s) {
                            const HSite *t = &g->site[s];
                            if (t->kind < HE_SHED || t->kind > HE_THING || (t->kind > HE_SHED && t->kind < HE_STORE)) continue;
                            const int kk = t->kind == HE_SHED ? 0 : t->kind - HE_STORE + 1;
                            if (kk >= NK || t->thing >= NT) continue;
                            cnt[st][kk][t->thing]++;
                            const int front = t->z1 < home_unit_rear(g, t->unit) - 0.5f;
                            fronts += front;
                            if (!shown[kk][t->thing]) {
                                shown[kk][t->thing] = 1;
                                static const float FX[4] = { -1, 1, 0, 0 }, FZ[4] = { 0, 0, -1, 1 };   /* (HSIDE_W, E, S, N) */
                                const float cx = 0.5f * (t->x0 + t->x1), cz = 0.5f * (t->z0 + t->z1);
                                float back = 3.5f, vx = cx + FX[t->turn & 3] * back, vz = cz + FZ[t->turn & 3] * back;
                                const float rear = home_unit_rear(g, t->unit);
                                if (t->kind == HE_LINE || t->kind == HE_DRYER) {   /* (from just outside the back wall, a little aside) */
                                    vx = cx + 0.9f; vz = rear + 0.6f; back = cz - vz;
                                } else if (t->kind == HE_LEANTO) {                /* (from the yard, back to the house) */
                                    const float room = fmaxf(0.8f, fminf(3.0f, g->unit[t->unit].depth - t->z1 - 0.4f));
                                    vx = cx; vz = t->z1 + room; back = room + 0.5f * (t->z1 - t->z0);
                                }
                                {   /* (inside its own plot: a narrow yard's far wall not between) */
                                    const float ux0 = g->unit[t->unit].x0 + 0.3f, ux1 = g->unit[t->unit].x1 - 0.3f;
                                    const float uz0 = front ? 0.3f : rear + 0.3f, uz1 = front ? rear - 0.3f : g->unit[t->unit].depth - 0.3f;
                                    const float qx = fminf(fmaxf(vx, ux0), ux1), qz = fminf(fmaxf(vz, uz0), uz1);
                                    if (qx != vx || qz != vz) { vx = qx; vz = qz; back = sqrtf((vx - cx) * (vx - cx) + (vz - cz) * (vz - cz)); }
                                }
                                if (back < 1.0f) back = 1.0f;
                                double wx, wz, ex, ez;
                                home_to_world(g, cx, cz, &wx, &wz);
                                home_to_world(g, vx, vz, &ex, &ez);
                                const double gy = city_ground_y(wx, wz) + SIDEWALK_HEIGHT, ey = gy + 1.6, ty = t->kind == HE_LINE ? 1.5 : 0.8;   /* (rows from the plan carry no ground: the land under the thing; lines looked at, not under) */
                                printf("view things_%s_%s --cam %.2f %.2f %.1f %.1f %.2f   (%s %s, %s, %.1f x %.1f)\n", plan_region_code(reg),
                                       home_thing_name(t->kind, t->thing), ex, ez, atan2(wx - ex, -(wz - ez)) * 57.2958, atan2(ty - 1.6, back) * 57.2958,
                                       ey, home_style_name(st), HM_ARCH[g->arch], front ? "front" : "rear", t->x1 - t->x0, t->z1 - t->z0);
                            }
                        }
                    }
                }
            }
        }
        long all = 0;
        for (int s = 0; s < HS_COUNT; ++s) all += units[s];
        if (!all) continue;
        printf("  %-5s %ld rows (levels %ld %ld %ld %ld), %ld units, things in front yards %ld\n", plan_region_code(reg), rows, levels[0], levels[1], levels[2],
               levels[3], all, fronts);
        for (int s = 0; s < HS_COUNT; ++s) {
            if (!units[s]) continue;
            printf("    %-14s %5ld units, %.2f with a yard:", home_style_name(s), units[s], (double)yards[s] / units[s]);
            for (int kk = 0; kk < NK; ++kk)
                for (int t = 0; t < NT; ++t)
                    if (cnt[s][kk][t]) printf(" %s %.2f", home_thing_name(kk == 0 ? HE_SHED : HE_STORE + kk - 1, t), (double)cnt[s][kk][t] / units[s]);
            printf("\n");
        }
    }
    city_home_force_region(-1);
    free(g); free(seen); free(hp); free(pa);
    printf("%d failure(s)\n", g_failures);
    return g_failures ? 1 : 0;
}

/* HM7b1b: the row standing at a world point (city_test --home at X Z [ARCH] [--style S]): its plots, and its boundaries and
 * back gates in the row's frame (x along the street from its first plot, z in from it), the point among them */
static int home_at(double x, double z) {
    PlanArea *pa = (PlanArea *)malloc(sizeof(PlanArea));
    HomePlot *hp = (HomePlot *)malloc(sizeof(HomePlot) * HOME_MAX_PLOTS);
    HGraph *g = (HGraph *)malloc(sizeof(HGraph));
    if (!pa || !hp || !g) fatal("out of memory");
    plan_area(x - 100.0, z - 100.0, x + 100.0, z + 100.0, pa);
    for (int i = 0; i < pa->nblocks; ++i)   /* (HM8a: the block the point is in, and its zone) */
        if (pa->blocks[i].lot.n >= 3 && poly_contains(&pa->blocks[i].lot, x, z, 0.0)) {
            printf("block %08x: %s, lot %.0f m2%s\n", pa->blocks[i].seed, hm_zone(pa->blocks[i].zone), poly_area(&pa->blocks[i].lot),
                   city_estate_blocks(&pa->blocks[i]) ? ", an estate of blocks" : "");
            /* (HM9a2a: the estate's pieces and regions over the point) */
            static EstateGround EG;
            if (pa->blocks[i].zone == ZONE_RESIDENTIAL && city_estate_ground(&pa->blocks[i], &EG)) {
                DVec2 w[64];
                for (int k = 0; k < EG.np; ++k) {
                    const int n = city_estate_piece_poly(&pa->blocks[i], &EG, &EG.p[k], EG.p[k].clip, w);
                    Poly q;
                    memset(&q, 0, sizeof(q));
                    q.n = n < PLAN_MAX_PV ? n : PLAN_MAX_PV;
                    for (int j = 0; j < q.n; ++j) q.v[j] = w[j];
                    if (q.n >= 3 && poly_contains(&q, x, z, 0.0))
                        printf("  estate piece %d kind %d reg %d clip %d: u %.1f..%.1f v %.1f..%.1f (%d corners)\n", k, EG.p[k].kind, EG.p[k].reg, EG.p[k].clip,
                               EG.p[k].u0, EG.p[k].u1, EG.p[k].v0, EG.p[k].v1, n);
                }
                for (int k = 0; k < EG.nreg; ++k) {
                    const EstRegion *R = &EG.reg[k];
                    const int n = city_estate_poly(&pa->blocks[i], &EG, R->u0, R->v0, R->u1, R->v1, R->clip, w);
                    Poly q;
                    memset(&q, 0, sizeof(q));
                    q.n = n < PLAN_MAX_PV ? n : PLAN_MAX_PV;
                    for (int j = 0; j < q.n; ++j) q.v[j] = w[j];
                    if (q.n >= 3 && poly_contains(&q, x, z, 0.0)) printf("  estate region %d: u %.1f..%.1f v %.1f..%.1f\n", k, R->u0, R->u1, R->v0, R->v1);
                }
                const double du = (x - EG.o.x) * EG.t.x + (z - EG.o.z) * EG.t.z, dvv = (x - EG.o.x) * EG.n.x + (z - EG.o.z) * EG.n.z;
                printf("  the point at estate u %.2f v %.2f; court %d corners:", du, dvv, EG.ncv);
                for (int k = 0; k < EG.ncv; ++k) printf(" (%.1f %.1f)", EG.cv[k][0], EG.cv[k][1]);
                printf("\n");
            }
        }
    for (int i = 0; i < pa->nblocks; ++i) {
        const Block *b = &pa->blocks[i];
        if (!city_block_homes(b)) continue;
        const int n = city_block_plots(b, hp, HOME_MAX_PLOTS);
        for (int k = 0; k < n; ++k) {
            const HomePlot *p = &hp[k];
            const double ex = x - p->ox, ez = z - p->oz, u = ex * p->tx + ez * p->tz, v = ex * p->nx + ez * p->nz;
            if (u < p->u0 - 0.3 || u > p->u1 + 0.3 || v < -0.3 || v > p->depth + 0.3) continue;
            const int r0 = k - p->unit;
            city_home_row(&hp[r0], p->units, g);
            printf("block %08x plot %d (row %d, unit %d of %d): %s %s, back %d nb %d nbFront %.2f; the point at row x %.2f z %.2f\n", b->seed, k, p->row,
                   p->unit, p->units, p->arch == HOME_APARTMENT ? "apartment" : p->arch == HOME_FLATS ? "flats" : p->arch < 3 ? HM_ARCH[p->arch] : "lock-up",
                   home_style_name(p->style), p->back, p->nb, p->nbFront, u - hp[r0].u0, v);
            if (home_block(g)) printf("  a block: %d storeys, %s, %s, %s, %s; front %.1f depth %.1f\n", g->bk.storeys, home_block_access_name(g->bk.access),
                                      home_block_ground_name(g->bk.ground), home_block_finish_name(g->bk.finish), home_block_plan_name(g->bk.plan), p->front, p->depth);
            for (int j = 0; j < g->nbound; ++j) {
                const HBound *bd = &g->bound[j];
                float a0, c0, a1, c1;
                home_bound_rect(g, bd, &a0, &c0, &a1, &c1);
                printf("  bound %2d unit %d kind %d role %d fence %d crown %d h %.2f th %.2f drawn %d: x %.2f..%.2f z %.2f..%.2f\n", j, bd->unit, bd->kind,
                       bd->role, bd->fence, bd->crown, bd->h, bd->th, home_bound_drawn(g, bd), a0, a1, c0, c1);
            }
            {
                HPier P[160];
                const int np = home_piers(g, P, 160);
                for (int j = 0; j < np; ++j) printf("  pier %d unit %d at x %.2f z %.2f top %.2f (%.2f wide)\n", j, P[j].unit, P[j].x, P[j].z, P[j].top, g->bset.pierW);
            }
            for (int j = 0; j < g->nbgate; ++j)
                printf("  bgate %d unit %d line %d kind %d: x %.2f..%.2f z %.2f h %.2f\n", j, g->bgate[j].unit, g->bgate[j].line, g->bgate[j].kind,
                       g->bgate[j].x0, g->bgate[j].x1, g->bgate[j].z, g->bgate[j].h);
            for (int j = 0; j < g->nsite; ++j)
                if (g->site[j].kind == HE_BED || g->site[j].kind == HE_KIOSK)
                    printf("  site %d kind %d unit %d: x %.2f..%.2f z %.2f..%.2f\n", j, g->site[j].kind, g->site[j].unit, g->site[j].x0, g->site[j].x1, g->site[j].z0, g->site[j].z1);
            free(g); free(hp); free(pa);
            return 0;
        }
    }
    printf("no plot at %.1f %.1f\n", x, z);
    free(g); free(hp); free(pa);
    return 1;
}

static int home_slice_plots(const Block *b);
static const HDesign *g_design;   /* HM10b0: --design STYLE N */
static int g_runs;                /* HM10b1: --runs, views of North America's service runs */

static void home_run_views(double sx, double sz);   /* HM10b1 (after the panels' sight lines) */
static void home_panel_view(const HDesign *D, double sx, double sz);

static int home_cams(int argc, char **argv) {
    if (argc > 4 && strcmp(argv[2], "at") == 0) {   /* HM7b1b */
        int fa = -1, fs = -1;
        for (int i = 5; i < argc; ++i) {
            if (strcmp(argv[i], "--style") == 0 && i + 1 < argc) fs = home_style_find(-1, argv[++i]);
            else if (strcmp(argv[i], "brutalist") == 0) city_home_force_block(HOME_BRUTALIST);   /* HM9a2b */
            else if (strcmp(argv[i], "ring") == 0) city_home_force_ring(1);
            else if (strcmp(argv[i], "service") == 0) city_home_force_service(1);   /* HM9b1 */
            else if (strcmp(argv[i], "genex") == 0) { city_home_force_service(1); home_block_svc_force(1); }   /* HM9b2 */
            else if (strcmp(argv[i], "trellick") == 0) { city_home_force_service(1); home_block_svc_force(0); }
            else if (strcmp(argv[i], "horseshoe") == 0) city_home_force_horseshoe(1);
            else if (strcmp(argv[i], "extras") == 0) city_home_force_extras(15);   /* HM9a3 */
            else if (strcmp(argv[i], "--region") == 0 && i + 1 < argc) {   /* HM7b1c: as --home gates and the game's --home-region */
                const char *v = argv[++i];
                for (int r = 0; r < PLAN_REGION_COUNT; ++r)
                    if (strcmp(plan_region_code(r), v) == 0) city_home_force_region(r);
            }
            else for (int k = 0; k < 3; ++k) if (strcmp(argv[i], HM_ARCH[k]) == 0) fa = k;
        }
        if (fa >= 0 || fs >= 0) city_home_force(fa, fs);
        return home_at(atof(argv[3]), atof(argv[4]));
    }
    if (argc > 2 && strcmp(argv[2], "backland") == 0) return home_backland(argc > 3 ? atoi(argv[3]) : 12);   /* HM7b3 */
    if (argc > 2 && strcmp(argv[2], "blocks") == 0) {   /* HM8a: [RAYS] [VIEWS] [apartment|flats] */
        int force = -1, nums[2] = { 12, 2 }, nn = 0;
        for (int i = 3; i < argc; ++i) {
            if (strcmp(argv[i], "apartment") == 0) force = HOME_APARTMENT;
            else if (strcmp(argv[i], "flats") == 0) force = HOME_FLATS;
            else if (strcmp(argv[i], "brutalist") == 0) force = HOME_BRUTALIST;   /* HM9a1 */
            else if (strcmp(argv[i], "--horseshoe") == 0) city_home_force_horseshoe(1);   /* HM9a2a: every estate's first brutalist row */
            else if (strcmp(argv[i], "--ring") == 0) city_home_force_ring(1);             /* HM9a2b: ...a ring */
            else if (strcmp(argv[i], "--service") == 0) city_home_force_service(1);       /* HM9b1: every estate's first row a service slab */
            else if (strcmp(argv[i], "--genex") == 0) home_block_svc_force(1);            /* HM9b2: every service tower Genex's */
            else if (strcmp(argv[i], "--trellick") == 0) home_block_svc_force(0);         /* ...Trellick's */
            else if (strcmp(argv[i], "--extras") == 0) city_home_force_extras(15);        /* HM9a3: every block's extras */
            else if (strcmp(argv[i], "--kit") == 0 && i + 1 < argc) {   /* HM8b2: every block's kit */
                if (!city_home_force_kit(argv[++i])) { printf("unknown kit %s\n", argv[i]); return 1; }
            }
            else if (nn < 2) nums[nn++] = atoi(argv[i]);
        }
        return home_blocks_survey(nums[0], nums[1], force);
    }
    if (argc > 2 && strcmp(argv[2], "lockups") == 0) return home_lockups_survey(argc > 3 ? atoi(argv[3]) : 12, argc > 4 ? atoi(argv[4]) : 2);
    if (argc > 2 && strcmp(argv[2], "backs") == 0) return home_backs(argc > 3 ? atoi(argv[3]) : 12);   /* HM7b1b */
    if (argc > 2 && strcmp(argv[2], "ring") == 0) return home_ring(argc > 3 ? atoi(argv[3]) : 24);
    if (argc > 2 && strcmp(argv[2], "rays") == 0) return home_rays(argc > 3 ? atoi(argv[3]) : 8);
    if (argc > 2 && strcmp(argv[2], "gate") == 0) return home_gate(argc > 3 ? atoi(argv[3]) : 16);   /* HM11 */
    if (argc > 2 && strcmp(argv[2], "find") == 0) return home_find(argc > 4 ? atof(argv[3]) : 0.0, argc > 4 ? atof(argv[4]) : 0.0, argc > 4);
    if (argc > 4 && strcmp(argv[2], "towers") == 0) return home_towers(atof(argv[3]), atof(argv[4]), argc > 5 ? atoi(argv[5]) : 4);   /* HM8a */
    if (argc > 2 && strcmp(argv[2], "regions") == 0) return home_regions();
    if (argc > 2 && strcmp(argv[2], "lanes") == 0) return home_lanes(argc > 3 ? atoi(argv[3]) : 12);   /* HM7b1a */
    if (argc > 2 && strcmp(argv[2], "gates") == 0) return home_gates(argc > 3 ? atoi(argv[3]) : 8);   /* HM7b1c */
    if (argc > 2 && strcmp(argv[2], "things") == 0) {   /* HM7b2: [RAYS] [--style S] */
        for (int i = 3; i < argc; ++i)
            if (strcmp(argv[i], "--style") == 0 && i + 1 < argc) { g_thingStyle = home_style_find(-1, argv[i + 1]); city_home_force(-1, g_thingStyle); }
        return home_things_survey(argc > 3 && argv[3][0] != '-' ? atoi(argv[3]) : 12);
    }
    const char *arch = NULL, *style = NULL;
    for (int i = 2; i < argc; ++i) {
        if (strcmp(argv[i], "--style") == 0 && i + 1 < argc) style = argv[++i];
        else if (strcmp(argv[i], "--storeys") == 0 && i + 1 < argc) city_home_force_storeys(atoi(argv[++i]));   /* HM5b2 */
        else if (strcmp(argv[i], "--runs") == 0) g_runs = 1;   /* HM10b1 */
        else if (strcmp(argv[i], "--design") == 0 && i + 2 < argc) {   /* HM10b0: STYLE N, a sheet's panel on every house that takes it */
            g_design = home_design_find(argv[i + 1], atoi(argv[i + 2]));
            CHECK(g_design != NULL, "no design %s %s (tripledecker, colonial, craftsman; panels 1-6)", argv[i + 1], argv[i + 2]);
            if (g_design) { style = home_style_name(g_design->style); home_design_force(g_design->style, g_design->panel); }
            i += 2;
        }
        else arch = argv[i];
    }
    const int region = plan_settlement_region(0);
    int forceArch = -1, forceStyle = -1;
    if (arch) {
        for (int k = 0; k < 3; ++k)
            if (strcmp(arch, HM_ARCH[k]) == 0) forceArch = k;
        CHECK(forceArch >= 0, "no house archetype %s (detached, semi, terrace)", arch);
    }
    if (style) {
        forceStyle = home_style_find(region, style);   /* the city's own region's first ("villa" is seu's and mena's) */
        if (forceStyle < 0) forceStyle = home_style_find(-1, style);
        CHECK(forceStyle >= 0, "no house style %s", style);
        const int ok = home_style_region(forceStyle);
        if (forceStyle >= 0 && ok != region) printf("note: %s is a %s style, forced in a %s city\n", style, plan_region_code(ok), plan_region_code(region));
    }
    city_home_force(forceArch, forceStyle);   /* HM2: the slice's plots and houses take them */

    PlanArea *pa = (PlanArea *)malloc(sizeof(PlanArea));
    if (!pa) fatal("out of memory");
    Block b;
    const int found = hm_block_at(pa, HOME_SLICE_X, HOME_SLICE_Z, &b);
    free(pa);
    CHECK(found, "no block's lot holds the slice (%.1f, %.1f)", HOME_SLICE_X, HOME_SLICE_Z);
    if (!found) { printf("%d failure(s)\n", g_failures); return 1; }
    CHECK(b.zone == ZONE_SUBURB, "the slice's block is %s, not suburb", hm_zone(b.zone));
    const int f = hm_frontage(&b);
    CHECK(f >= 0, "the slice's block has no street frontage");
    if (f < 0) { printf("%d failure(s)\n", g_failures); return 1; }
    double w, d;
    hm_lot_size(&b, f, &w, &d);
    const DVec2 c = poly_centroid(&b.lot);
    printf("home slice: a %s block, lot %.0f x %.0f m (%.0f m2) on a %s street, at (%.1f, %.1f); fringe %.2f, affluence %.2f, density %.2f\n",
           hm_zone(b.zone), w, d, poly_area(&b.lot), hm_road(b.lot.e[f].cls), c.x, c.z, plan_fringe(c.x, c.z),
           plan_affluence(c.x, c.z), b.density);
    printf("  %.0f m inside the built edge (city edge %.0f, built edge %.0f); the suburbs' ring %.0f m deep, open land %.0f m\n",
           plan_edge_depth(c.x, c.z), plan_city_edge(c.x, c.z), plan_built_edge(c.x, c.z), plan_suburb_depth(c.x, c.z), plan_open_depth(c.x, c.z));
    printf("  city %s, region %s (%s); forced: %s, %s\n", plan_settlement_name(0), plan_region_code(region), plan_region_title(region),
           arch ? arch : "no archetype", style ? style : "no style");
    CHECK(w >= 60.0 && d >= 30.0, "the slice's lot is %.0f x %.0f m, under 60 x 30", w, d);
    home_slice_plots(&b);

    /* the views: the frontage's middle, looking in at a house front 6 m back */
    const DVec2 a = b.lot.v[f], e = b.lot.v[(f + 1) % b.lot.n];
    const double l = hypot(e.x - a.x, e.z - a.z), ux = (e.x - a.x) / l, uz = (e.z - a.z) / l;
    double nx = uz, nz = -ux;   /* out of the lot, into the street */
    const DVec2 mid = dv((a.x + e.x) * 0.5, (a.z + e.z) * 0.5);
    if ((c.x - mid.x) * nx + (c.z - mid.z) * nz > 0.0) { nx = -nx; nz = -nz; }
    const double tx = mid.x - nx * 6.0, tz = mid.z - nz * 6.0, gy = city_ground_y(tx, tz);
    sl_load(tx, tz, 2);
    static const int DIST[4] = { 3, 10, 30, 100 };
    int views = 0;
    for (int k = 0; k < 4; ++k) {
        char name[32];
        snprintf(name, sizeof(name), "home_%03dm", DIST[k]);
        /* near, square on to a house front 6 m back; from 30 m on (HM3a: the houses stand), down the street, at the
         * pavement in front of the slice: across the street stand its other houses */
        if (DIST[k] < 30) {
            /* a terrace's or a pair's front stands nearer the street than 6 m (HM2b's tight yards): the point looked at
             * steps out into its front yard until there is a line of sight to it (HM5: the forced styles' close views) */
            int got = 0;
            /* ...and a street-line front (HM5e1), on the boundary itself: the point just in front of it */
            static const double IN[5] = { 6.0, 3.0, 1.5, 0.4, -0.25 };
            for (int q = 0; q < 5 && !got; ++q) {
                const double qx = mid.x - nx * IN[q], qz = mid.z - nz * IN[q];
                got = sl_view(name, qx, gy + 3.0, qz, nx, nz, DIST[k] + IN[q], gy, 0.0, q < 3);
            }
            views += got;
        } else {
            const double px = mid.x + nx * 1.0, pz = mid.z + nz * 1.0;
            views += sl_view(name, px, city_ground_y(px, pz) + 3.5, pz, nx, nz, (double)DIST[k], gy, 0.0, 0);
        }
    }
    {   /* from the air: 150 m out over the street, 90 m up, looking down at the block */
        const double px = c.x + nx * 150.0, pz = c.z + nz * 150.0, eye = city_ground_y(c.x, c.z) + 90.0;
        const double yaw = atan2(c.x - px, -(c.z - pz)) * 57.2958, pitch = atan2(city_ground_y(c.x, c.z) - eye, 150.0) * 57.2958;
        printf("view home_aerial --cam %.2f %.2f %.1f %.1f %.2f   (150 m out, 90 m up)\n", px, pz, yaw, pitch, eye);
        views++;
    }
    {   /* over the roofs (HM3b): 40 m out over the street, 22 m up, the coverings close */
        const double px = c.x + nx * 40.0, pz = c.z + nz * 40.0, eye = city_ground_y(c.x, c.z) + 22.0;
        const double yaw = atan2(c.x - px, -(c.z - pz)) * 57.2958, pitch = atan2(city_ground_y(c.x, c.z) + 6.0 - eye, 40.0) * 57.2958;
        printf("view home_roofs --cam %.2f %.2f %.1f %.1f %.2f   (40 m out, 22 m up)\n", px, pz, yaw, pitch, eye);
        views++;
    }
    {   /* HM7b1a: the back lane nearest the slice with a mouth open (home_lane_mouth: from across the street into it;
         * home_lane_down: from 3 m in, down it; home_lane_air: over its mouth, down along it), and the nearest gated entry
         * (home_lane_gate: from 7 m out, square to it); not counted */
        PlanArea *lp = (PlanArea *)malloc(sizeof(PlanArea));
        if (!lp) fatal("out of memory finding a lane");
        plan_area(c.x - 400.0, c.z - 400.0, c.x + 400.0, c.z + 400.0, lp);
        double bestL = 1e30, bestG = 1e30;
        CityLane BL, BG;
        int eL = -1, eG = -1;
        for (int i = 0; i < lp->nblocks; ++i) {
            CityLane L;
            if (!city_block_lane(&lp->blocks[i], &L) || L.u1 - L.u0 < 30.0) continue;
            for (int e = 0; e < 2; ++e) {
                if (!L.open[e]) continue;
                const DVec2 mc = dscale(dadd(L.m[e][0], L.m[e][1]), 0.5);
                const double dd = hypot(mc.x - c.x, mc.z - c.z);
                if (dd < bestL) { bestL = dd; BL = L; eL = e; }
                if (L.gated && dd < bestG) { bestG = dd; BG = L; eG = e; }
            }
        }
        free(lp);
        if (eL >= 0) {
            const DVec2 in = dscale(BL.d, eL ? -1.0 : 1.0), mc = dscale(dadd(BL.m[eL][0], BL.m[eL][1]), 0.5);
            const char *fn[] = { "concrete", "flags", "block", "brick", "flagstone", "gravel", "terracotta", "earth", "tarmac", "soil", "mulch", "lawn", "grate", "setts" };
            printf("lane: %.1f m wide, %.0f m long, %s%s%s, mouths %d %d, at %.1f %.1f (%.0f m from the slice)\n", BL.w, BL.u1 - BL.u0,
                   BL.fin < 14 ? fn[BL.fin] : "?", BL.marks ? " with its channel" : "", BL.drain ? " and a drain" : "", BL.open[0], BL.open[1], mc.x, mc.z, bestL);
            {
                const DVec2 e = dsub(mc, dscale(in, 11.0)), t = dadd(mc, dscale(in, 8.0));
                const double ey = city_ground_y(e.x, e.z) + 1.7;
                printf("view home_lane_mouth --cam %.2f %.2f %.1f %.1f %.2f   (across the street from its mouth)\n", e.x, e.z,
                       atan2(t.x - e.x, -(t.z - e.z)) * 57.2958, atan2(city_ground_y(t.x, t.z) + 1.2 - ey, 19.0) * 57.2958, ey);
            }
            {
                const DVec2 e = dadd(dadd(mc, dscale(in, 3.0)), dscale(BL.a, 0.2 * BL.w)), t = dadd(dadd(mc, dscale(in, 30.0)), dscale(BL.a, -0.05 * BL.w));
                const double ey = city_ground_y(e.x, e.z) + 1.7;
                printf("view home_lane_down --cam %.2f %.2f %.1f %.1f %.2f   (3 m in, down it)\n", e.x, e.z,
                       atan2(t.x - e.x, -(t.z - e.z)) * 57.2958, atan2(city_ground_y(t.x, t.z) + 1.4 - ey, 27.0) * 57.2958, ey);
            }
            {
                const DVec2 e = dsub(mc, dscale(in, 8.0)), t = dadd(mc, dscale(in, 22.0));
                const double ey = city_ground_y(e.x, e.z) + 18.0;
                printf("view home_lane_air --cam %.2f %.2f %.1f %.1f %.2f   (over its mouth, down along it)\n", e.x, e.z,
                       atan2(t.x - e.x, -(t.z - e.z)) * 57.2958, atan2(city_ground_y(t.x, t.z) - ey, 30.0) * 57.2958, ey);
            }
        } else printf("view home_lane: no back lane near the slice\n");
        if (eG >= 0) {
            const DVec2 in = dscale(BG.d, eG ? -1.0 : 1.0), mc = dscale(dadd(BG.m[eG][0], BG.m[eG][1]), 0.5);
            const DVec2 e = dsub(mc, dscale(in, 7.0)), t = dadd(mc, dscale(in, 1.0));
            const double ey = city_ground_y(e.x, e.z) + 1.7;
            printf("view home_lane_gate --cam %.2f %.2f %.1f %.1f %.2f   (a gated entry from 7 m out, %.0f m from the slice)\n", e.x, e.z,
                   atan2(t.x - e.x, -(t.z - e.z)) * 57.2958, atan2(city_ground_y(t.x, t.z) + 1.3 - ey, hypot(t.x - e.x, t.z - e.z)) * 57.2958, ey, bestG);
        }
    }
    {   /* HM6c2: the street's pole nearest the slice (home_pole: from 7 m along the kerb at eye height; home_poletop: up at
         * its arm from 5 m off it; not counted) */
        const int kx0 = (int)floor(tx / CHUNK_SIZE), kz0 = (int)floor(tz / CHUNK_SIZE);
        double best = 1e30, px = 0.0, pz = 0.0, py = 0.0, ax = 0.0, az = 0.0;
        for (int j = -1; j <= 1; ++j)
            for (int i = -1; i <= 1; ++i) {
                Mesh hm;
                memset(&hm, 0, sizeof(hm));
                city_build_homes(kx0 + i, kz0 + j, &hm);
                for (uint32_t q = 0; q < hm.nkit; ++q) {
                    const KitInst *k = &hm.kit[q];
                    if (k->module != PMK_R_POLE_TIMBER && k->module != PMK_R_POLE_ROUND && k->module != PMK_R_POLE_SQUARE) continue;
                    const double wx = k->xf[3] + (kx0 + i) * (double)CHUNK_SIZE, wz = k->xf[11] + (kz0 + j) * (double)CHUNK_SIZE;
                    const double d = hypot(wx - tx, wz - tz);
                    if (d < best) { best = d; px = wx; pz = wz; py = k->xf[7]; ax = k->xf[2]; az = k->xf[10]; }
                }
                mesh_free(&hm);
            }
        {   /* what the lines cost to work out: the 3 x 3 chunks round the slice, each level (the base layer's stand-ins, the near
             * layer's poles, lines and drops) against the near layer's whole build */
            extern void city_home_lines(Mesh *m, int cx, int cz, int near);
            extern void mesh_begin(Mesh *m, int cx, int cz);
            double ms[3] = { 0.0, 0.0, 0.0 };
            for (int pass = 0; pass < 3; ++pass)
                for (int j = -1; j <= 1; ++j)
                    for (int i = -1; i <= 1; ++i) {
                        Mesh hm;
                        memset(&hm, 0, sizeof(hm));
                        if (pass < 2) mesh_begin(&hm, kx0 + i, kz0 + j);
                        const clock_t c0 = clock();
                        if (pass < 2) city_home_lines(&hm, kx0 + i, kz0 + j, pass);
                        else city_build_homes(kx0 + i, kz0 + j, &hm);
                        ms[pass] += 1000.0 * (double)(clock() - c0) / CLOCKS_PER_SEC;
                        mesh_free(&hm);
                    }
            printf("lines: %.1f ms a chunk far, %.1f near, of the near layer's %.1f\n", ms[0] / 9.0, ms[1] / 9.0, ms[2] / 9.0);
        }
        if (best < 200.0) {
            const double an = hypot(ax, az), cx = ax / an, cz = az / an;   /* across, towards the road */
            const double lx = cz, lz = -cx;   /* along the kerb */
            const double ex = px + lx * 7.0 - cx * 1.5, ez = pz + lz * 7.0 - cz * 1.5, ey = city_ground_y(ex, ez) + 1.7;
            printf("view home_pole --cam %.2f %.2f %.1f %.1f %.2f   (7 m from the pole at %.1f %.1f)\n", ex, ez,
                   atan2(px - ex, -(pz - ez)) * 57.2958, atan2(py + 4.5 - ey, hypot(px - ex, pz - ez)) * 57.2958, ey, px, pz);
            const double fx = px + lx * 3.5 - cx * 3.5, fz = pz + lz * 3.5 - cz * 3.5, fy = city_ground_y(fx, fz) + 1.7;
            printf("view home_poletop --cam %.2f %.2f %.1f %.1f %.2f   (up at its arm)\n", fx, fz,
                   atan2(px - fx, -(pz - fz)) * 57.2958, atan2(py + 9.0 - fy, hypot(px - fx, pz - fz)) * 57.2958, fy);
        }
    }
    {   /* HM6d2: the tarp nearest the slice, from 7 m off its sheet and above it (home_tarp: not counted) */
        const int kx0 = (int)floor(tx / CHUNK_SIZE), kz0 = (int)floor(tz / CHUNK_SIZE);
        double best = 1e30, m[3] = { 0.0, 0.0, 0.0 }, up[3] = { 0.0, 1.0, 0.0 };
        int found = 0;
        for (int j = -1; j <= 1; ++j)
            for (int i = -1; i <= 1; ++i) {
                Mesh hm;
                memset(&hm, 0, sizeof(hm));
                city_build_homes(kx0 + i, kz0 + j, &hm);
                for (uint32_t q = 0; q < hm.nkit; ++q) {
                    const KitInst *k = &hm.kit[q];
                    if (k->module != PMK_R_TARP) continue;
                    const float *x = k->xf;   /* rows; the sheet's middle is (0, 0, 0.5), its normal the local +y */
                    const double wx = x[2] * 0.5 + x[3] + (kx0 + i) * (double)CHUNK_SIZE, wy = x[6] * 0.5 + x[7];
                    const double wz = x[10] * 0.5 + x[11] + (kz0 + j) * (double)CHUNK_SIZE;
                    const double d = hypot(wx - tx, wz - tz);
                    const double nl = sqrt(x[1] * x[1] + x[5] * x[5] + x[9] * x[9]);
                    if (d >= best || nl < 1e-6) continue;
                    best = d; found = 1;
                    m[0] = wx; m[1] = wy; m[2] = wz; up[0] = x[1] / nl; up[1] = x[5] / nl; up[2] = x[9] / nl;
                }
                mesh_free(&hm);
            }
        if (found) {
            /* out along the sheet's normal, lifted to look down on it */
            const double ex = m[0] + up[0] * 7.0, ez = m[2] + up[2] * 7.0, ey = m[1] + up[1] * 7.0 + 2.0;
            printf("view home_tarp --cam %.2f %.2f %.1f %.1f %.2f   (%.0f m from the slice)\n", ex, ez, atan2(m[0] - ex, -(m[2] - ez)) * 57.2958,
                   atan2(m[1] - ey, hypot(m[0] - ex, m[2] - ez)) * 57.2958, ey, best);
        } else printf("view home_tarp: no tarp near the slice\n");
    }
    {   /* HM7b1b: the boundaries behind, by the kit instance nearest the slice of each kind (not counted): home_spikes (the
         * spikes on a wall's top from 1.6 m off it, 0.6 m above them), home_backdoor (a ledged door or a braced gate from
         * 2 m off it, at eye height: within a lane), home_fence (a fence's run from 5 m off it along a third of a bay, at eye height) */
        static const struct { const char *name; int mods[4]; double off, up, along, lookUp; } KINDS[] = {
            { "home_spikes", { PMK_R_SPIKES, PMK_R_SPIKES_8, -1, -1 }, 1.6, 0.6, 0.5, -0.15 },
            { "home_backdoor", { PMK_R_DOOR_LEDGED, PMK_R_GATE_BRACE, -1, -1 }, 2.0, 1.7, 0.5, 1.0 },   /* (in a lane: 2 m out) */
            { "home_fence", { PMK_R_FENCE_LAP, PMK_R_FENCE_CLOSE, PMK_R_FENCE_BOARD, PMK_R_FENCE_CHAIN }, 5.0, 1.7, 0.3, 0.9 },
        };
        const int kx0 = (int)floor(tx / CHUNK_SIZE), kz0 = (int)floor(tz / CHUNK_SIZE);
        for (int kind = 0; kind < 3; ++kind) {
            double best = 1e30, o[3] = { 0 }, ax[3] = { 0 }, az[3] = { 0 };
            for (int j = -1; j <= 1; ++j)
                for (int i = -1; i <= 1; ++i) {
                    Mesh hm;
                    memset(&hm, 0, sizeof(hm));
                    city_build_homes(kx0 + i, kz0 + j, &hm);
                    for (uint32_t q = 0; q < hm.nkit; ++q) {
                        const KitInst *k = &hm.kit[q];
                        int want = 0;
                        for (int m = 0; m < 4; ++m) want |= KINDS[kind].mods[m] == (int)k->module;
                        if (!want) continue;
                        const float *x = k->xf;   /* rows: the module's x (along the run, scaled to it), y, z (its face out) */
                        const double wx = x[3] + (kx0 + i) * (double)CHUNK_SIZE, wz = x[11] + (kz0 + j) * (double)CHUNK_SIZE;
                        const double d = hypot(wx - tx, wz - tz);
                        if (d >= best) continue;
                        best = d;
                        o[0] = wx; o[1] = x[7]; o[2] = wz;
                        ax[0] = x[0]; ax[1] = x[4]; ax[2] = x[8];
                        const double zl = sqrt(x[2] * x[2] + x[10] * x[10]);
                        az[0] = zl > 1e-6 ? x[2] / zl : 0.0; az[2] = zl > 1e-6 ? x[10] / zl : 1.0;
                    }
                    mesh_free(&hm);
                }
            if (best > 300.0) { printf("view %s: none near the slice\n", KINDS[kind].name); continue; }
            /* the point looked at: along the run, at its foot (spikes: on the wall's top) */
            const double mx = o[0] + ax[0] * KINDS[kind].along, mz = o[2] + ax[2] * KINDS[kind].along, my = o[1] + KINDS[kind].lookUp;
            /* from its face out (the module's +z), turned a little along the run to see its depth */
            const double ex = mx + (az[0] * 0.9 + ax[0] * 0.25) * KINDS[kind].off, ez = mz + (az[2] * 0.9 + ax[2] * 0.25) * KINDS[kind].off;
            const double ey = kind == 0 ? my + KINDS[kind].up : city_ground_y(ex, ez) + KINDS[kind].up;
            printf("view %s --cam %.2f %.2f %.1f %.1f %.2f   (%.0f m from the slice)\n", KINDS[kind].name, ex, ez, atan2(mx - ex, -(mz - ez)) * 57.2958,
                   atan2(my - ey, hypot(mx - ex, mz - ez)) * 57.2958, ey, best);
        }
    }
    {   /* HM6d2: the condenser's drip nearest the slice (its stain face's head: weight -1), from 4 m off its wall, a little below
         * the condenser (home_drip: not counted) */
        const int kx0 = (int)floor(tx / CHUNK_SIZE), kz0 = (int)floor(tz / CHUNK_SIZE);
        double best = 1e30, m[3] = { 0.0, 0.0, 0.0 }, nr[2] = { 0.0, 0.0 };
        for (int j = -1; j <= 1; ++j)
            for (int i = -1; i <= 1; ++i) {
                Mesh hm;
                memset(&hm, 0, sizeof(hm));
                city_build_homes(kx0 + i, kz0 + j, &hm);
                for (uint32_t q = 0; q < hm.count; ++q) {
                    const Vertex *v = &hm.v[q];
                    if (v->params[0] != MAT_HOUSE || (v->params[1] & (HOUSE_SURF_STAIN | HOUSE_SURF_STREET)) != HOUSE_SURF_STAIN || v->nrm[3] > -120)
                        continue;
                    const double wx = v->pos[0] + (kx0 + i) * (double)CHUNK_SIZE, wz = v->pos[2] + (kz0 + j) * (double)CHUNK_SIZE;
                    const double d = hypot(wx - tx, wz - tz);
                    const double nl = hypot(v->nrm[0], v->nrm[2]);
                    if (d >= best || nl < 1.0) continue;
                    best = d;
                    m[0] = wx; m[1] = v->pos[1]; m[2] = wz; nr[0] = v->nrm[0] / nl; nr[1] = v->nrm[2] / nl;
                }
                mesh_free(&hm);
            }
        if (best < 1e29) {
            const double ex = m[0] + nr[0] * 4.0, ez = m[2] + nr[1] * 4.0, ey = fmax(city_ground_y(ex, ez) + 1.7, m[1] - 1.0);
            printf("view home_drip --cam %.2f %.2f %.1f %.1f %.2f   (%.0f m from the slice)\n", ex, ez, atan2(m[0] - ex, -(m[2] - ez)) * 57.2958,
                   atan2(m[1] - 1.0 - ey, hypot(m[0] - ex, m[2] - ez)) * 57.2958, ey, best);
        } else printf("view home_drip: no drip near the slice\n");
    }
    {   /* HM6d2: the patch of newer tiles nearest the slice (a roof's stain face, weight 1), from 6 m off its slope and above
         * (home_patch: not counted) */
        const int kx0 = (int)floor(tx / CHUNK_SIZE), kz0 = (int)floor(tz / CHUNK_SIZE);
        double best = 1e30, m[3] = { 0.0, 0.0, 0.0 }, nr[3] = { 0.0, 1.0, 0.0 };
        int count = 0, fin = 0;
        for (int j = -1; j <= 1; ++j)
            for (int i = -1; i <= 1; ++i) {
                Mesh hm;
                memset(&hm, 0, sizeof(hm));
                city_build_homes(kx0 + i, kz0 + j, &hm);
                for (uint32_t q = 0; q < hm.count; ++q) {
                    const Vertex *v = &hm.v[q];
                    if (v->params[0] != MAT_HOUSE || (v->params[1] & HOUSE_SURF_MASK) != HF_ROOF || !(v->params[1] & HOUSE_SURF_STAIN) || v->nrm[3] < 120)
                        continue;
                    count++;
                    const double wx = v->pos[0] + (kx0 + i) * (double)CHUNK_SIZE, wz = v->pos[2] + (kz0 + j) * (double)CHUNK_SIZE;
                    const double d = hypot(wx - tx, wz - tz);
                    if (d >= best) continue;
                    best = d;
                    const double nl = sqrt((double)v->nrm[0] * v->nrm[0] + (double)v->nrm[1] * v->nrm[1] + (double)v->nrm[2] * v->nrm[2]);
                    m[0] = wx; m[1] = v->pos[1]; m[2] = wz; nr[0] = v->nrm[0] / nl; nr[1] = v->nrm[1] / nl; nr[2] = v->nrm[2] / nl;
                    fin = v->params[2];
                }
                mesh_free(&hm);
            }
        if (best < 1e29) {
            /* the roof faces round it on its slope (same normal, within 3 m): how far each lies off the patch's plane */
            double lo = 1e9, hi = -1e9;
            for (int j = -1; j <= 1; ++j)
                for (int i = -1; i <= 1; ++i) {
                    Mesh hm;
                    memset(&hm, 0, sizeof(hm));
                    city_build_homes(kx0 + i, kz0 + j, &hm);
                    for (uint32_t q = 0; q < hm.count; ++q) {
                        const Vertex *v = &hm.v[q];
                        if (v->params[0] != MAT_HOUSE || (v->params[1] & HOUSE_SURF_MASK) != HF_ROOF || (v->params[1] & HOUSE_SURF_STAIN)) continue;
                        const double nl = sqrt((double)v->nrm[0] * v->nrm[0] + (double)v->nrm[1] * v->nrm[1] + (double)v->nrm[2] * v->nrm[2]);
                        if (fabs(v->nrm[0] / nl - nr[0]) + fabs(v->nrm[1] / nl - nr[1]) + fabs(v->nrm[2] / nl - nr[2]) > 0.02) continue;
                        const double wx = v->pos[0] + (kx0 + i) * (double)CHUNK_SIZE, wz = v->pos[2] + (kz0 + j) * (double)CHUNK_SIZE;
                        if (hypot(wx - m[0], wz - m[2]) > 3.0) continue;
                        const double off = (wx - m[0]) * nr[0] + (v->pos[1] - m[1]) * nr[1] + (wz - m[2]) * nr[2];
                        lo = fmin(lo, off); hi = fmax(hi, off);
                    }
                    mesh_free(&hm);
                }
            printf("  (the roof's faces round it lie %.3f .. %.3f m off the patch's face)\n", lo, hi);
            const double ex = m[0] + nr[0] * 6.0, ez = m[2] + nr[2] * 6.0, ey = m[1] + nr[1] * 6.0 + 1.5;
            printf("view home_patch --cam %.2f %.2f %.1f %.1f %.2f   (%.0f m from the slice; %d patch vertices round it; at %.2f %.2f %.2f, n %.2f %.2f %.2f, covering %d)\n", ex, ez,
                   atan2(m[0] - ex, -(m[2] - ez)) * 57.2958, atan2(m[1] - ey, hypot(m[0] - ex, m[2] - ez)) * 57.2958, ey, best, count,
                   m[0], m[1], m[2], nr[0], nr[1], nr[2], fin);
        } else printf("view home_patch: no patch near the slice\n");
    }
    {   /* HMv: up to three vines near the slice, each from 3.5 m off its card's middle (home_vine0..2: not counted) */
        static const char *const SPECIES[HR_VINE_SPECIES] = { "clematis", "ivy", "wisteria", "passionflower", "bougainvillea", "black-eyed Susan" };
        const int kx0 = (int)floor(tx / CHUNK_SIZE), kz0 = (int)floor(tz / CHUNK_SIZE);
        int shown = 0;
        for (int j = -1; j <= 1 && shown < 3; ++j)
            for (int i = -1; i <= 1 && shown < 3; ++i) {
                Mesh hm;
                memset(&hm, 0, sizeof(hm));
                city_build_homes(kx0 + i, kz0 + j, &hm);
                for (uint32_t q = 0; q < hm.nkit && shown < 3; ++q) {
                    const KitInst *k = &hm.kit[q];
                    if (k->module != PMK_R_VINE) continue;
                    const float *x = k->xf;   /* rows; the card's middle is (0, 0.5, HR_VINE_DEPTH), its normal +z */
                    const double vx = x[1] * 0.5 + x[2] * HR_VINE_DEPTH + x[3] + (kx0 + i) * (double)CHUNK_SIZE;
                    const double vy = x[5] * 0.5 + x[6] * HR_VINE_DEPTH + x[7];
                    const double vz = x[9] * 0.5 + x[10] * HR_VINE_DEPTH + x[11] + (kz0 + j) * (double)CHUNK_SIZE;
                    const double wn = hypot(x[2], x[10]), vw = sqrt(x[0] * x[0] + x[4] * x[4] + x[8] * x[8]);
                    if (wn < 1e-6) continue;
                    char name[32];
                    snprintf(name, sizeof(name), "home_vine%d", shown);
                    if (sl_view(name, vx, vy, vz, x[2] / wn, x[10] / wn, 3.5, city_ground_y(vx, vz), 0.0, 1)) {
                        printf("  (%s, %.1f x %.1f m)\n", SPECIES[k->part < HR_VINE_SPECIES ? k->part : 0], vw, 2.0 * (vy - x[7]));
                        shown++;
                    }
                }
                mesh_free(&hm);
            }
        if (!shown) printf("view home_vine: no vine with a line of sight near the slice\n");
    }
    {   /* HM5c2: up to three insertions near the slice, each kind and make once if it can (home_ins0..2: not counted), from
         * far enough off to take in the whole of it and the house round it */
        const int kx0 = (int)floor(tx / CHUNK_SIZE), kz0 = (int)floor(tz / CHUNK_SIZE);
        static HomeInsertView iv[256];
        int seen[HI_COUNT * HIF_COUNT * 4] = { 0 }, shown = 0;   /* a kind, its make and its wall (HM5c2c1: a stair's front, side, back) */
        double at[3][2];
        /* pass 0 a kind and make once from across the front; pass 1 any not shown yet; pass 2 any from 7 m (a narrow street) */
        for (int pass = 0; pass < 3 && shown < 3; ++pass)
            for (int j = -1; j <= 1 && shown < 3; ++j)
                for (int i = -1; i <= 1 && shown < 3; ++i) {
                    const int n = city_home_inserts(kx0 + i, kz0 + j, iv, 256);
                    for (int q = 0; q < n && shown < 3; ++q) {
                        const HomeInsertView *v = &iv[q];
                        /* NC_INS_KINDS: a mask of the kinds (bits of HI_*) a milestone's captures look for (HM5c2b: 60) */
                        const char *mk = getenv("NC_INS_KINDS");
                        if (mk && !((unsigned)strtoul(mk, NULL, 0) >> v->kind & 1u)) continue;
                        const int key = (v->kind * HIF_COUNT + v->face) * 4 + (v->wall == HIW_EAST ? HIW_WEST : v->wall);
                        if (!pass && seen[key]) continue;
                        int dup = 0;
                        for (int k = 0; k < shown; ++k) dup |= hypot(at[k][0] - v->x, at[k][1] - v->z) < 1.0;
                        if (dup) continue;
                        char name[32];
                        snprintf(name, sizeof(name), "home_ins%d", shown);
                        /* from across the front, the eye raised towards its middle (at most 4.5 m), so a hung one is seen whole */
                        const double gy = city_ground_y(v->x, v->z);
                        /* (a stair tower, the house's height, framed by its width from across the street, looked up at) */
                        const int tall = v->kind == HI_TOWER;
                        const double vy = tall ? v->y - 0.2 * v->h : v->y;
                        /* HM5c2c2: the roof's kinds; a roof room from a neighbour's upper window across the street (the eye 6 m
                         * out from the street's boundary, aimed past it below: its front yard and set-back put the room 10-15 m
                         * off; the eye 2.5 m over its deck, looking a little down onto it: from the pavement a parapet hides a room
                         * set back on it); an unfinished storey's front stands on the front wall, looked up at as the rest */
                        const int roof = home_insert_roof(v->kind);
                        const double deck = v->y - 0.5 * v->h, eye0 = gy + SIDEWALK_HEIGHT + 1.68;
                        const double d = v->kind == HI_ROOFROOM ? (pass < 2 ? 6.0 : 5.0) : roof ? (pass < 2 ? fmax(14.0, 2.0 * v->w) : 9.0)
                                                                : pass < 2 ? fmax(10.0, 2.2 * (tall ? 3.0 * v->w : fmax(v->w, v->h))) : 7.0;
                        const double lift = v->kind == HI_ROOFROOM ? fmax(0.0, fmin(14.0, deck + 2.5 - eye0))
                                                                   : fmax(0.0, fmin(pass < 2 ? 4.5 : 2.5, vy - eye0 - 1.0));
                        /* (seen past its front boundary: the line of sight is a plan's, and an area's railings would stop it) */
                        /* (a stair against a side is seen from the street, past the front boundary, looking diagonally into its
                         * side gap: from 40 degrees off the front towards the side it faces) */
                        const int sideways = v->wall == HIW_WEST || v->wall == HIW_EAST;
                        const double dl = hypot(v->fnx + 0.84 * v->nx, v->fnz + 0.84 * v->nz);
                        const double vnx = sideways ? (v->fnx + 0.84 * v->nx) / dl : v->nx, vnz = sideways ? (v->fnz + 0.84 * v->nz) / dl : v->nz;
                        /* (HM5c2c2: a roof kind's middle stands over the house in plan: aimed at from past its front boundary) */
                        const double past = sideways ? v->street + 0.6 : roof ? v->street + 0.6 : (tall || v->kind == HI_STAIRS) && v->ground ? v->yard + 0.6 : 0.0;
                        const double tx = sideways ? v->x + v->fnx * past : v->x + vnx * past, tz = sideways ? v->z + v->fnz * past : v->z + vnz * past;
                        if (sl_view(name, tx, vy, tz, vnx, vnz, v->wall == HIW_BACK ? fmax(6.0, d - past) : d, gy, lift, 1)) {
                            static const char *const WALLS[4] = { "", ", against the back", ", against a side", ", against a side" };
                            printf("  (%s %s, %.1f x %.1f m%s%s)\n", home_insert_face_name(v->face), home_insert_name(v->kind), v->w, v->h,
                                   v->ground ? ", on the ground" : "", WALLS[v->wall & 3]);
                            /* ...and from the air: 22 m off, the eye 12 m over its deck (home_air0..2) */
                            if (roof) {
                                char air[32];
                                snprintf(air, sizeof(air), "home_air%d", shown);
                                sl_view(air, tx, deck + 1.0, tz, vnx, vnz, 22.0, gy, fmax(0.0, deck + 12.0 - eye0), 1);
                            }
                            seen[key]++;
                            at[shown][0] = v->x; at[shown][1] = v->z;
                            shown++;
                        }
                    }
                }
        if (!shown) printf("view home_ins: no insertion with a line of sight near the slice\n");
        {   /* what the chunks round the slice hold, by kind (HM5c2c1: the rare ones, stair towers, may have none in sight) */
            int count[HI_COUNT] = { 0 };
            for (int j = -1; j <= 1; ++j)
                for (int i = -1; i <= 1; ++i) {
                    const int n = city_home_inserts(kx0 + i, kz0 + j, iv, 256);
                    for (int q = 0; q < n; ++q) count[iv[q].kind % HI_COUNT]++;
                }
            printf("  insertions round the slice:");
            for (int k = 0; k < HI_COUNT; ++k) if (count[k]) printf(" %s %d", home_insert_name(k), count[k]);
            printf("\n");
        }
    }
    if (g_design) home_panel_view(g_design, tx, tz);   /* HM10b0: from its panel's camera (not counted) */
    if (g_runs) home_run_views(tx, tz);   /* HM10b1 (not counted) */
    CHECK(views == 6, "only %d of the 6 views have a line of sight", views);
    if (g_failures) { printf("%d failure(s)\n", g_failures); return 1; }
    printf("ok\n");
    return 0;
}

/* ---------------------------------------------------------------------------
 * HM1: the suburbs' plots and where the suburbs go
 * ------------------------------------------------------------------------- */

typedef struct PlotStats {
    int    blocks, plots, rows, arch[HOME_ARCH_COUNT], semisNA, detachedNA;
    int    houses, levels[4], repairs, closeDetached;   /* HM2: the houses built on them */
    int    pads, cars, yards, surface[HY_COUNT];        /* HM2b: rows parking in their front yards, cars, the yards' surfaces */
    int    lockups, lockupRows;                         /* HM7b3: the lock-ups' bays and rows (not plots) */
    int    blockSecs, blockRows;                        /* HM8a: blocks of flats' core sections and blocks (not plots) */
    double lotArea, plotArea, ms;
} PlotStats;

static void plot_corner(const HomePlot *p, double u, double v, double *x, double *z) {
    *x = p->ox + p->tx * u + p->nx * v;
    *z = p->oz + p->tz * u + p->nz * v;
}

static int plots_overlap(const HomePlot *p, const HomePlot *q) {
    const double eps = 0.02;
    double cp[4][2], cq[4][2];
    plot_corner(p, p->u0 + eps, eps, &cp[0][0], &cp[0][1]); plot_corner(p, p->u1 - eps, eps, &cp[1][0], &cp[1][1]);
    plot_corner(p, p->u1 - eps, p->depth - eps, &cp[2][0], &cp[2][1]); plot_corner(p, p->u0 + eps, p->depth - eps, &cp[3][0], &cp[3][1]);
    plot_corner(q, q->u0 + eps, eps, &cq[0][0], &cq[0][1]); plot_corner(q, q->u1 - eps, eps, &cq[1][0], &cq[1][1]);
    plot_corner(q, q->u1 - eps, q->depth - eps, &cq[2][0], &cq[2][1]); plot_corner(q, q->u0 + eps, q->depth - eps, &cq[3][0], &cq[3][1]);
    const double ax[4][2] = { { p->tx, p->tz }, { p->nx, p->nz }, { q->tx, q->tz }, { q->nx, q->nz } };
    for (int k = 0; k < 4; ++k) {
        double a0 = 1e30, a1 = -1e30, b0 = 1e30, b1 = -1e30;
        for (int i = 0; i < 4; ++i) {
            const double s = cp[i][0] * ax[k][0] + cp[i][1] * ax[k][1], t = cq[i][0] * ax[k][0] + cq[i][1] * ax[k][1];
            a0 = fmin(a0, s); a1 = fmax(a1, s); b0 = fmin(b0, t); b1 = fmax(b1, t);
        }
        if (a1 <= b0 || b1 <= a0) return 0;
    }
    return 1;
}

/* HM2: a block's houses (src/gen/building_residential*.c), each row's built on its plots and valid by
 * section 13.5's rules; across rows (which home_validate cannot see) no two houses overlap, and two detached
 * houses stand 4 m apart at least, measured between their outlines in the world. A garage wing is held to
 * its own rule (a metre from the boundary) instead: 1 m beside a neighbour's 2 m side clearance is 3 m. */
typedef struct HouseShape { int row, arch, role; uint32_t chain; double p[4][2], x0, z0, x1, z1; } HouseShape;

static double hs_gap(const HouseShape *a, const HouseShape *b) {
    /* separating axes: the largest gap along the edges' normals (negative: they overlap) */
    double best = -1e30;
    for (int pass = 0; pass < 2; ++pass) {
        const HouseShape *s = pass ? b : a;
        for (int i = 0; i < 4; ++i) {
            const int j = (i + 1) % 4;
            double nx = -(s->p[j][1] - s->p[i][1]), nz = s->p[j][0] - s->p[i][0];
            const double l = sqrt(nx * nx + nz * nz);
            if (l < 1e-9) continue;
            nx /= l; nz /= l;
            double a0 = 1e30, a1 = -1e30, b0 = 1e30, b1 = -1e30;
            for (int k = 0; k < 4; ++k) {
                const double da = a->p[k][0] * nx + a->p[k][1] * nz, db = b->p[k][0] * nx + b->p[k][1] * nz;
                a0 = fmin(a0, da); a1 = fmax(a1, da); b0 = fmin(b0, db); b1 = fmax(b1, db);
            }
            best = fmax(best, fmax(b0 - a1, a0 - b1));
        }
    }
    if (best <= 0.0) return best;
    /* apart: the least distance from a corner of one to an edge of the other */
    double d = 1e30;
    for (int pass = 0; pass < 2; ++pass) {
        const HouseShape *s = pass ? b : a, *t = pass ? a : b;
        for (int i = 0; i < 4; ++i)
            for (int e = 0; e < 4; ++e) {
                const double *q0 = t->p[e], *q1 = t->p[(e + 1) % 4], ex = q1[0] - q0[0], ez = q1[1] - q0[1];
                double u = ((s->p[i][0] - q0[0]) * ex + (s->p[i][1] - q0[1]) * ez) / fmax(ex * ex + ez * ez, 1e-12);
                u = fmax(0.0, fmin(1.0, u));
                d = fmin(d, hypot(s->p[i][0] - (q0[0] + u * ex), s->p[i][1] - (q0[1] + u * ez)));
            }
    }
    return d;
}

static void check_block_houses(const Block *b, const HomePlot *P, int n, PlotStats *st) {
    enum { MAXS = 4096 };
    static HGraph g;
    static HouseShape S[MAXS];
    int ns = 0;
    for (int i = 0; i < n;) {
        int j = i + 1;
        while (j < n && P[j].row == P[i].row) j++;
        if (P[i].arch == HOME_LOCKUP) { i = j; continue; }   /* (HM7b3: `--home lockups` checks them) */
        const DVec2 c = dv(P[i].ox, P[i].oz);
        const clock_t t0 = clock();
        home_build(&P[i], j - i, plan_affluence(c.x, c.z), &g, NULL);
        st->ms += 1000.0 * (double)(clock() - t0) / CLOCKS_PER_SEC;
        if (!home_arch_block(P[i].arch)) st->houses += j - i;   /* (HM8a: a block's sections are not houses) */
        st->levels[g.level & 3]++;
        st->repairs += g.repairs;
        for (int s = 0; s < g.nsite; ++s) {
            const HSite *e = &g.site[s];
            if (e->kind == HE_CAR) st->cars++;
            if ((e->kind == HE_FRONT || e->kind == HE_REAR) && e->surface < HY_COUNT) { st->yards++; st->surface[e->surface]++; }
        }
        CHECK(!g.empty, "block %08x row %d (%s, %s): no house on its %d plots", b->seed, P[i].row, HM_ARCH[P[i].arch % 3], home_style_name(P[i].style), j - i);
        if (!g.empty && !home_validate(&g, NULL)) {
            static char buf[1 << 14];
            BLog log = { buf, sizeof(buf), 0 };
            buf[0] = 0;
            home_validate(&g, &log);
            CHECK(0, "block %08x row %d (%s, %s) breaks the rules:\n%s", b->seed, P[i].row, HM_ARCH[P[i].arch % 3], home_style_name(P[i].style), buf);
        }
        for (int v = 0; v < g.nvol && ns < MAXS; ++v) {
            const HVol *h = &g.vol[v];
            if (h->role == HV_PORCH && h->kind == HP_CANOPY) continue;
            float o[6][2];
            hvol_outline(h, o);
            HouseShape *s = &S[ns++];
            s->row = P[i].row; s->arch = P[i].arch; s->role = h->role; s->chain = P[i].facet ? P[i].chain : 0u;
            s->x0 = s->z0 = 1e30; s->x1 = s->z1 = -1e30;
            for (int k = 0; k < 4; ++k) {
                home_to_world(&g, o[k][0], o[k][1], &s->p[k][0], &s->p[k][1]);
                s->x0 = fmin(s->x0, s->p[k][0]); s->x1 = fmax(s->x1, s->p[k][0]);
                s->z0 = fmin(s->z0, s->p[k][1]); s->z1 = fmax(s->z1, s->p[k][1]);
            }
        }
        i = j;
    }
    /* between two detached houses: section 13.5's 4 m, the region's since HM2b (home_yard) */
    const double gap = n > 0 ? home_yard(P[0].region)->gap : 4.0;
    for (int i = 0; i < ns; ++i)
        for (int j = i + 1; j < ns; ++j) {
            const HouseShape *a = &S[i], *q = &S[j];
            if (a->row == q->row || a->x1 + 4.0 < q->x0 || q->x1 + 4.0 < a->x0 || a->z1 + 4.0 < q->z0 || q->z1 + 4.0 < a->z0) continue;
            if (a->chain && a->chain == q->chain) continue;   /* (HM9a2a: a horseshoe's facets meet on their mitres) */
            const double d = hs_gap(a, q);
            CHECK(d > -0.02, "block %08x: rows %d and %d's houses overlap by %.2f m", b->seed, a->row, q->row, -d);
            /* a garage wing keeps its own clearance to the boundary (section 13.5's access rule), so the gap is between the houses */
            if (a->arch == HOME_DETACHED && q->arch == HOME_DETACHED && a->role != HV_WING && q->role != HV_WING && d < gap - 0.02) {
                st->closeDetached++;
                CHECK(0, "block %08x: detached houses of rows %d and %d stand %.2f m apart (%.1f m at least: their %s and %s)", b->seed, a->row, q->row, d,
                      gap, home_role_name(a->role), home_role_name(q->role));
            }
        }
}

/* One suburb block's plots (src/city/plots.c) against docs/residential-target.md, "Plots": each inside
 * the lot and clear of the others; frontages, depths and front gardens in range; terraces in rows of
 * 3 or more units at most 48 m long, semis in pairs (none in North America). */
static void check_block_plots(const Block *b, PlotStats *st) {
    static HomePlot P[HOME_MAX_PLOTS];
    static double rowLen[HOME_MAX_PLOTS];
    const int n = city_block_plots(b, P, HOME_MAX_PLOTS);
    st->blocks++;
    st->plots += n;
    st->lotArea += poly_area(&b->lot);
    memset(rowLen, 0, sizeof(rowLen));
    int lastRow = -1;
    for (int i = 0; i < n; ++i) {
        const HomePlot *p = &P[i];
        const double w = p->u1 - p->u0, c[4][2] = { { p->u0, 0.0 }, { p->u1, 0.0 }, { p->u1, p->depth }, { p->u0, p->depth } };
        if (p->arch == HOME_LOCKUP) {
            /* HM7b3: a lock-up bay (its court runs out to the street, so only the garage's corners are on the lot; the
             * rest is `--home lockups`'s) */
            const double g[4][2] = { { p->u0, p->front }, { p->u1, p->front }, { p->u1, p->depth }, { p->u0, p->depth } };
            for (int k = 0; k < 4; ++k) {
                double x, z;
                plot_corner(p, g[k][0], g[k][1], &x, &z);
                CHECK(poly_contains(&b->lot, x, z, 0.05), "block %08x lock-up %d corner %d (%.1f, %.1f) is off its lot", b->seed, i, k, x, z);
            }
            CHECK(w >= 2.4 && w <= 3.4 && p->depth - p->front >= 5.0 && p->depth - p->front <= 6.0, "block %08x lock-up %d is %.2f x %.2f m", b->seed, i, w, p->depth - p->front);
            if (p->row != lastRow) { st->lockupRows++; lastRow = p->row; }
            st->lockups++; st->plots--;
            continue;
        }
        for (int k = 0; k < 4; ++k) {
            double x, z;
            plot_corner(p, c[k][0], c[k][1], &x, &z);
            CHECK(poly_contains(&b->lot, x, z, 0.05), "block %08x plot %d corner %d (%.1f, %.1f) is off its lot", b->seed, i, k, x, z);
        }
        for (int j = i + 1; j < n; ++j) {
            if (P[j].arch == HOME_LOCKUP && plots_overlap(p, &P[j])) {   /* (HM7b3: its garage, or only its court?) */
                HomePlot gq = P[j];
                gq.ox += gq.nx * gq.front; gq.oz += gq.nz * gq.front; gq.depth -= gq.front;
                CHECK(0, "block %08x plot %d and lock-up %d overlap (%s; plot %.1f,%.1f t %.2f,%.2f u %.1f-%.1f d %.1f; lock-up %.1f,%.1f t %.2f,%.2f u %.1f-%.1f court %.1f d %.1f)",
                      b->seed, i, j, plots_overlap(p, &gq) ? "its garage" : "its court", p->ox, p->oz, p->tx, p->tz, p->u0, p->u1, p->depth,
                      P[j].ox, P[j].oz, P[j].tx, P[j].tz, P[j].u0, P[j].u1, P[j].front, P[j].depth);
                continue;
            }
            CHECK(chain_mates(p, &P[j]) || !plots_overlap(p, &P[j]), "block %08x plots %d and %d overlap", b->seed, i, j);
        }
        if (home_arch_block(p->arch)) {
            /* HM8a: a block's core section: whole bays of 2.8-3.3 m, its storeys (10 at most in the suburbs), its forecourt
             * (the rest is `--home blocks`') */
            CHECK(p->bays >= 3 && w >= 2.8 * p->bays - 0.01 && w <= 3.3 * p->bays + 0.01, "block %08x plot %d (a block's section) is %.2f m wide for %d bays",
                  b->seed, i, w, p->bays);
            CHECK(p->storeys >= 3 && p->storeys <= (b->zone == ZONE_SUBURB ? 10 : 14), "block %08x plot %d (a block's section) has %d storeys", b->seed, i, p->storeys);
            CHECK(p->front >= BLK_FRONT_MIN - 1e-3f && p->front + 8.0f < p->depth, "block %08x plot %d (a block's section): front %.1f of %.1f m",
                  b->seed, i, p->front, p->depth);
            CHECK(p->unit < p->units, "block %08x plot %d is section %d of %d", b->seed, i, p->unit, p->units);
            if (p->row != lastRow) { st->blockRows++; lastRow = p->row; }
            st->blockSecs++; st->plots--;
            continue;
        }
        /* the region's yards (HM2b): frontage and depth in its ranges, the front yard between its least and what
         * leaves a house and the least rear yard; a car pad a car's depth */
        const HomeYard *Y = home_yard(p->region);
        float dmax = 0.0f;
        for (int a = 0; a < HOME_ARCH_COUNT; ++a) dmax = fmaxf(dmax, Y->depth[a][1]);
        const float room = p->depth - HOME_HOUSE_MIN - Y->rearMin;
        /* (HM5d2: by style: a tenement's units are closes, home_style_frontage) */
        float wlo, whi, plo, phi;
        home_style_frontage(p->style, p->arch % 3, p->region, &wlo, &whi);
        /* (HM10b3a: a plot whose design wants its own lot (the colonial's design 3) up to that lot's width; one the
         * row's end cut short as narrow as the style's) */
        home_plot_frontage(p->style, p->arch % 3, p->region, p->seed, &plo, &phi);
        whi = fmaxf(whi, phi);
        CHECK(p->arch < HOME_ARCH_COUNT && w >= wlo - 1e-3 && w <= whi + 1e-3, "block %08x plot %d (%s) is %.2f m wide",
              b->seed, i, HM_ARCH[p->arch % 3], w);
        CHECK(p->depth >= Y->frontMin + HOME_HOUSE_MIN + Y->rearMin - 1e-3f && p->depth <= dmax + 1e-3f, "block %08x plot %d is %.1f m deep", b->seed, i, p->depth);
        /* a street-line style's front stands on the boundary (HM5e1) */
        const float fmin = home_style_street(p->style) ? 0.0f : Y->frontMin;
        CHECK(p->front >= fmin - 1e-3f && p->front <= room + 1e-3f, "block %08x plot %d's front yard is %.1f m of %.1f", b->seed, i, p->front, p->depth);
        CHECK(!home_style_street(p->style) || (p->front == 0.0f && !p->pad), "block %08x plot %d (%s) is off the street line", b->seed, i, home_style_name(p->style));
        CHECK(!p->pad || p->front >= HOME_PAD0 - 1e-3f, "block %08x plot %d parks in a %.1f m front yard", b->seed, i, p->front);
        if (p->unit == 0) st->pads += p->pad;
        CHECK(p->storeys >= 1 && p->storeys <= HOME_STOREYS_MAX, "block %08x plot %d has %d storeys", b->seed, i, p->storeys);
        CHECK(p->unit < p->units, "block %08x plot %d is unit %d of %d", b->seed, i, p->unit, p->units);
        if (p->arch == HOME_TERRACE) CHECK(p->units >= home_style_min_units(p->style, p->arch) && p->units <= 12, "block %08x plot %d's terrace has %d units", b->seed, i, p->units);
        if (p->arch == HOME_SEMI) CHECK(p->units == 2, "block %08x plot %d's pair has %d halves", b->seed, i, p->units);
        if (p->arch == HOME_SEMI && p->region == PLAN_REGION_NA) st->semisNA++;
        if (p->arch == HOME_DETACHED && p->region == PLAN_REGION_NA) st->detachedNA++;
        rowLen[p->row % HOME_MAX_PLOTS] += w;
        if (p->row != lastRow) { st->rows++; lastRow = p->row; }
        st->arch[p->arch % 3]++;
        st->plotArea += w * p->depth;
    }
    for (int i = 0; i < n; ++i)
        if (P[i].arch == HOME_TERRACE)
            CHECK(rowLen[P[i].row % HOME_MAX_PLOTS] <= 48.0 + 1e-3, "block %08x's terrace %d is %.1f m long", b->seed, P[i].row, rowLen[P[i].row % HOME_MAX_PLOTS]);
    check_block_houses(b, P, n, st);
}

static void print_plot_stats(const char *what, const PlotStats *st) {
    printf("  %s: %d suburb blocks, %d plots in %d rows (%d detached, %d semi, %d terrace), %.0f%% of the lots' land; %.1f plots a block\n",
           what, st->blocks, st->plots, st->rows, st->arch[HOME_DETACHED], st->arch[HOME_SEMI], st->arch[HOME_TERRACE],
           st->lotArea > 0.0 ? 100.0 * st->plotArea / st->lotArea : 0.0, st->blocks ? (double)st->plots / st->blocks : 0.0);
    if (st->lockupRows) printf("    lock-ups (HM7b3): %d rows of %d garages, %.2f rows a block\n", st->lockupRows, st->lockups, (double)st->lockupRows / st->blocks);
    if (st->blockRows) printf("    blocks of flats (HM8a): %d of %d core sections\n", st->blockRows, st->blockSecs);
    /* HM2b: how tight (houses a hectare of the blocks' lots, the plots' mean area), who parks in front, the yards' surfaces */
    printf("    %.1f houses a hectare of lot, plots %.0f m2 on average; %d of %d rows park in the front yard, %d cars; yards %.0f%% paved, %.0f%% gravel, %.0f%% planted, %.0f%% soil\n",
           st->lotArea > 0.0 ? 1e4 * st->plots / st->lotArea : 0.0, st->plots ? st->plotArea / st->plots : 0.0, st->pads, st->rows, st->cars,
           st->yards ? 100.0 * st->surface[HY_PAVED] / st->yards : 0.0, st->yards ? 100.0 * st->surface[HY_GRAVEL] / st->yards : 0.0,
           st->yards ? 100.0 * st->surface[HY_PLANTED] / st->yards : 0.0, st->yards ? 100.0 * st->surface[HY_SOIL] / st->yards : 0.0);
    const int rows = st->levels[0] + st->levels[1] + st->levels[2] + st->levels[3];
    printf("    houses: %d in %d rows, accepted at level 0 %d, 1 %d, 2 %d, the simplest %d; %.2f repairs a row; %.3f ms a house\n",
           st->houses, rows, st->levels[0], st->levels[1], st->levels[2], st->levels[3], rows ? (double)st->repairs / rows : 0.0,
           st->houses ? st->ms / st->houses : 0.0);
}

/* Where the suburbs go (the user's answers, 2026-11-16, in the roadmap): a ring of houses round the edge,
 * 1-2.5 km deep (varied) since HM2b tightened the plots (2-4 km before), houses most of its land, the estates inside; inner suburbs only as pockets of
 * a few streets, a few per cent of the inner residential land; every suburb block's plots valid. */
static void check_suburbs(void) {
    double share[RING_BANDS][ZONE_COUNT], mean, lo, hi;
    ring_survey(24, share, &mean, &lo, &hi);
    double ring = 0.0, inner = 0.0;
    for (int k = 1; k <= 3; ++k) ring += share[k][ZONE_SUBURB] / 3.0;
    for (int k = 12; k < RING_BANDS; ++k) inner += share[k][ZONE_SUBURB] / (RING_BANDS - 12);
    printf("suburbs: houses reach %.1f km in from the edge (%.1f to %.1f over 24 rays); %.0f%% of the land 0.5-2 km in, %.0f%% 6-8 km in\n",
           mean / 1000.0, lo / 1000.0, hi / 1000.0, 100.0 * ring, 100.0 * inner);
    CHECK(mean >= 1000.0 && mean <= 2500.0, "the houses reach %.1f km in, not 1-2.5", mean / 1000.0);
    /* 0.35 since the cities stood where the real ones do (2026-12-16): LA's edge, no longer pushed off the San Gabriels, runs where its
     * ring is at its shallowest (2 km of the edge measure, about 1 km of houses before the estates), and its industrial and park
     * patches take the rest; the user's call, rather than forcing houses against them (0.38 then; 0.42 before) */
    CHECK(ring >= 0.35, "houses are only %.0f%% of the ring's land", 100.0 * ring);
    CHECK(inner <= 0.1, "houses are %.0f%% of the land 6-8 km in", 100.0 * inner);

    /* the inner pockets: round the home centre, clusters of suburb blocks among the estates */
    PlanArea *pa = (PlanArea *)malloc(sizeof(PlanArea));
    if (!pa) fatal("out of memory checking the suburbs");
    enum { MAXP = 4096 };
    static DVec2 pc[MAXP];
    static double parea[MAXP];
    static int parent[MAXP];
    int np = 0;
    double estate = 0.0, pocket = 0.0;
    const DVec2 home = plan_town_centre(0, 0);
    PlotStats st;
    memset(&st, 0, sizeof(st));
    const double H = 5000.0, T = 500.0;
    for (double tz = home.z - H; tz < home.z + H; tz += T)
        for (double tx = home.x - H; tx < home.x + H; tx += T) {
            plan_area(tx, tz, tx + T, tz + T, pa);
            for (int i = 0; i < pa->nblocks; ++i) {
                const Block *b = &pa->blocks[i];
                const DVec2 c = poly_centroid(&b->curb);
                if (c.x < tx || c.x >= tx + T || c.z < tz || c.z >= tz + T || b->lot.n < 3) continue;   /* each block once, by its centre */
                if (plan_edge_depth(c.x, c.z) < plan_suburb_depth(c.x, c.z)) continue;          /* the ring's, not a pocket */
                if (b->zone == ZONE_RESIDENTIAL) estate += poly_area(&b->lot);
                if (b->zone != ZONE_SUBURB || np >= MAXP) continue;
                pocket += poly_area(&b->lot);
                pc[np] = c; parea[np] = poly_area(&b->lot); parent[np] = np; np++;
                if (st.blocks < 400) check_block_plots(b, &st);
            }
        }
    /* a pocket: the blocks whose centres lie within 300 m of one another's, chained */
    for (int i = 0; i < np; ++i)
        for (int j = i + 1; j < np; ++j) {
            if (dlen(dsub(pc[i], pc[j])) > 300.0) continue;
            int a = i, b = j;
            while (parent[a] != a) a = parent[a];
            while (parent[b] != b) b = parent[b];
            if (a != b) parent[b] = a;
        }
    int pockets = 0, biggest = 0;
    double biggestArea = 0.0;
    for (int i = 0; i < np; ++i) {
        int r = i;
        while (parent[r] != r) r = parent[r];
        if (r != i) continue;
        pockets++;
        int n = 0;
        double a = 0.0;
        for (int j = 0; j < np; ++j) {
            int q = j;
            while (parent[q] != q) q = parent[q];
            if (q == i) { n++; a += parea[j]; }
        }
        if (n > biggest) biggest = n;
        biggestArea = fmax(biggestArea, a);
    }
    const double pshare = estate + pocket > 0.0 ? pocket / (estate + pocket) : 0.0;
    printf("  inner suburbs within %.0f km of the centre: %d pockets of %d blocks (the largest %d blocks, %.0f m2), %.1f%% of the inner residential land\n",
           H / 1000.0, pockets, np, biggest, biggestArea, 100.0 * pshare);
    CHECK(pockets > 0, "no inner suburbs within %.0f km of the centre", H / 1000.0);
    /* the land is the measure; since HM2b cuts suburbs into blocks two plots deep, a few streets hold ~2.5 times
     * as many blocks as HM1's (10 then) */
    CHECK(biggest <= 25 && biggestArea <= 200000.0, "an inner suburb of %d blocks (%.0f m2) is a district, not a few streets", biggest, biggestArea);
    CHECK(pshare <= 0.1, "inner suburbs are %.1f%% of the inner residential land", 100.0 * pshare);
    print_plot_stats("the pockets' plots", &st);

    /* the ring's plots: along 8 rays, 0.3-3 km in from the edge */
    memset(&st, 0, sizeof(st));
    int seenN = 0;
    static uint32_t seen[8192];
    for (int ray = 0; ray < 8; ++ray) {
        const double th = (ray + 0.25) * 2.0 * 3.14159265358979 / 8.0, dx = cos(th), dz = sin(th), end = ray_end(pa, home, dx, dz, 1);
        for (double r = end - 300.0; r > end - 3000.0 && r > 0.0; r -= 450.0) {
            const double x = home.x + r * dx, z = home.z + r * dz;
            plan_area(x - 200.0, z - 200.0, x + 200.0, z + 200.0, pa);
            for (int i = 0; i < pa->nblocks; ++i) {
                const Block *b = &pa->blocks[i];
                if (b->zone != ZONE_SUBURB || b->lot.n < 3) continue;
                int dup = 0;
                for (int k = 0; k < seenN && !dup; ++k) dup = seen[k] == b->seed;
                if (dup || seenN >= 8192) continue;
                seen[seenN++] = b->seed;
                check_block_plots(b, &st);
            }
        }
    }
    print_plot_stats("the ring's plots", &st);
    CHECK(st.blocks >= 20, "only %d suburb blocks along 8 rays through the ring", st.blocks);
    CHECK(st.plotArea >= 0.45 * st.lotArea, "the ring's plots take only %.0f%% of their blocks' land", 100.0 * st.plotArea / fmax(st.lotArea, 1.0));
    {   /* HM5n2a (the user's): North America's duplexes one house in eight (a pair two plots) */
        const double pairs = 0.5 * st.semisNA, share = pairs / fmax(1.0, pairs + st.detachedNA);
        printf("  North America's duplexes: %.0f pairs to %d detached houses, %.3f of them (one in eight wanted)\n", pairs, st.detachedNA, share);
        CHECK(st.detachedNA < 50 || (share >= 0.08 && share <= 0.18), "North America's duplexes %.3f of its houses, not about one in eight", share);
    }
    CHECK(st.arch[HOME_DETACHED] > st.arch[HOME_TERRACE], "the home city's suburbs have more terraced (%d) than detached (%d) houses",
          st.arch[HOME_TERRACE], st.arch[HOME_DETACHED]);
    free(pa);
}

/* The slice block's plots, checked and listed (HM1). */
static int home_slice_plots(const Block *b) {
    static HomePlot P[HOME_MAX_PLOTS];
    const int n = city_block_plots(b, P, HOME_MAX_PLOTS);
    PlotStats st;
    memset(&st, 0, sizeof(st));
    check_block_plots(b, &st);
    print_plot_stats("the slice's plots", &st);
    for (int i = 0; i < n; ++i) {
        const HomePlot *p = &P[i];
        printf("    plot %2d: %-8s %-12s row %2d, unit %d of %d, %4.1f m wide, %4.1f deep, front garden %.1f m, %d storeys, %.1f m high\n", i,
               HM_ARCH[p->arch % 3], home_style_name(p->style), p->row, p->unit + 1, p->units, p->u1 - p->u0, p->depth, p->front, p->storeys,
               city_home_height(p));
    }
    CHECK(n >= 6, "the slice's block has only %d plots", n);
    /* HM2: the rows' houses, and the first one's decisions */
    static HGraph g;
    static char buf[1 << 15];
    for (int i = 0, first = 1; i < n; first = 0) {
        int j = i + 1;
        while (j < n && P[j].row == P[i].row) j++;
        BLog log = { buf, sizeof(buf), 0 };
        buf[0] = 0;
        home_build(&P[i], j - i, plan_affluence(P[i].ox, P[i].oz), &g, first ? &log : NULL);
        int roles[HV_ROLE_COUNT] = { 0 };
        for (int v = 0; v < g.nvol; ++v) roles[g.vol[v].role]++;
        const int mi = 0;
        printf("    row %2d: %s %s, level %d, %d repairs: %s roof at %.0f deg, %.1f m deep, ridge %.1f m; %d bays, %d porches, %d garages, %d extensions, %d outriggers, %d stacks\n",
               P[i].row, home_style_name(g.style), HM_ARCH[g.arch % 3], g.level, g.repairs, g.nvol ? home_roof_name(g.vol[mi].roof) : "-",
               g.nvol ? g.vol[mi].pitch : 0.0f, g.nvol ? g.vol[mi].z1 - g.vol[mi].z0 : 0.0f, g.nvol ? g.vol[mi].top : 0.0f,
               roles[HV_BAY], roles[HV_PORCH], roles[HV_WING], roles[HV_EXTENSION], roles[HV_OUTRIGGER], g.nchim);
        if (first) printf("%s", buf);
        i = j;
    }
    return n;
}

/* ---------------------------------------------------------------------------
 * HM10b0: a design from its panel's camera (city_test --home --design STYLE N; tools/panel_capture.py)
 * ------------------------------------------------------------------------- */

/* The game's frame is 1600 x 900 and its pitch 0 here (the panel's verticals upright), so the horizon is its middle row: the
 * panel's frame, its horizon D->horizon down it, is cut out of it (--crop X Y W H), as tall as the half above the horizon
 * allows. The vertical field (--fov) is the one that gives that cut the horizontal field the house needs. */
#define PANEL_SHOT_W 1600
#define PANEL_SHOT_H 900
#define PANEL_ASPECT (494.0 / 492.0)   /* the sheets' panels */

/* the thin things standing on the street round (x, z), as circles (x, z, r): the lamp columns (the walker meets them by
 * BlockLayout.lamp, not the collision) and the collision's posts under 0.5 m across outside every lot (a crossing's signal
 * pole, bollards: sl_clear's 0.15 m steps pass through them). A sight line within 0.15 m of one is stopped. The posts inside
 * the lots (fences, gate piers) stay sl_clear's: a front fence is seen over. Call after sl_load round the same place. */
static double g_plamp[1024][3];
static int g_nplamp;
static void panel_lamps(double x, double z, PlanArea *pa) {
    static BlockLayout L;
    const int cx = (int)floor(x / CHUNK_SIZE), cz = (int)floor(z / CHUNK_SIZE);
    g_nplamp = 0;
    for (int j = -1; j <= 1; ++j)
        for (int i = -1; i <= 1; ++i) {
            city_layout(cx + i, cz + j, &L);
            for (int k = 0; k < L.nlamps && g_nplamp < 1024; ++k) {
                g_plamp[g_nplamp][0] = L.lamp[k].x; g_plamp[g_nplamp][1] = L.lamp[k].z; g_plamp[g_nplamp][2] = 0.15; g_nplamp++;
            }
        }
    plan_area(x - 60.0, z - 60.0, x + 60.0, z + 60.0, pa);
    for (int i = 0; i < g_nvsp && g_nplamp < 1024; ++i) {
        const VsPoly *q = &g_vsp[i];
        const double px = 0.5 * (q->x0 + q->x1), pz = 0.5 * (q->z0 + q->z1);
        if (fmax(q->x1 - q->x0, q->z1 - q->z0) >= 0.5 || fabs(px - x) > 60.0 || fabs(pz - z) > 60.0) continue;
        int inLot = 0;
        for (int b = 0; b < pa->nblocks && !inLot; ++b) inLot = pa->blocks[b].lot.n >= 3 && poly_contains(&pa->blocks[b].lot, px, pz, 0.0);
        if (inLot) continue;
        g_plamp[g_nplamp][0] = px; g_plamp[g_nplamp][1] = pz;
        g_plamp[g_nplamp][2] = 0.5 * hypot(q->x1 - q->x0, q->z1 - q->z0);
        g_nplamp++;
    }
}
static int panel_clear(double ax, double az, double bx, double bz) {
    const double dx = bx - ax, dz = bz - az, l2 = dx * dx + dz * dz;
    for (int k = 0; k < g_nplamp; ++k) {
        const double t = l2 > 0.0 ? fmax(0.0, fmin(1.0, ((g_plamp[k][0] - ax) * dx + (g_plamp[k][1] - az) * dz) / l2)) : 0.0;
        if (hypot(ax + dx * t - g_plamp[k][0], az + dz * t - g_plamp[k][1]) < g_plamp[k][2] + 0.15) return 0;
    }
    return sl_clear(ax, az, bx, bz);
}
/* HM10b2b: a sight line to a point of front f, clear of the lamps and of the collision but for the house's own: what stands
 * out of its front no further than prot, along it (a buttress hides the front beside it from the panel's corner) */
static int panel_sees(const HomeFrontView *f, double prot, double ax, double az, double bx, double bz) {
    const double dx = bx - ax, dz = bz - az, l2 = dx * dx + dz * dz;
    for (int k = 0; k < g_nplamp; ++k) {
        const double t = l2 > 0.0 ? fmax(0.0, fmin(1.0, ((g_plamp[k][0] - ax) * dx + (g_plamp[k][1] - az) * dz) / l2)) : 0.0;
        if (hypot(ax + dx * t - g_plamp[k][0], az + dz * t - g_plamp[k][1]) < g_plamp[k][2] + 0.15) return 0;
    }
    const double ux = f->x1 - f->x0, uz = f->z1 - f->z0, ul2 = ux * ux + uz * uz;
    const int n = (int)ceil(sqrt(l2) / 0.15);
    for (int k = 0; k <= n; ++k) {
        const double t = n ? (double)k / n : 0.0, x = ax + dx * t, z = az + dz * t;
        if (!vs_solid(x, z)) continue;
        const double s = ul2 > 0.0 ? ((x - f->x0) * ux + (z - f->z0) * uz) / ul2 : -1.0, h = (x - f->x0) * f->nx + (z - f->z0) * f->nz;
        if (s < -0.02 || s > 1.02 || h > prot + 0.05) return 0;
    }
    return 1;
}

static void home_panel_view(const HDesign *D, double sx, double sz) {
    static HomeFrontView fv[512];
    HomeFrontView cand[512];
    int nc = 0, style = 0, with = 0, all = 0;
    const int kx0 = (int)floor(sx / CHUNK_SIZE), kz0 = (int)floor(sz / CHUNK_SIZE);
    for (int j = -2; j <= 2; ++j)
        for (int i = -2; i <= 2; ++i) {
            const int n = city_home_fronts(kx0 + i, kz0 + j, fv, 512);
            for (int q = 0; q < n; ++q) {
                if (fv[q].style != D->style) continue;
                style++;
                if (!fv[q].design) continue;
                with++;
                all += fv[q].design == 2;
                if (nc < 512) cand[nc++] = fv[q];
            }
        }
    printf("design %s %d (%s): stands in as %s; on %d of the %d %s houses round the slice (%.2f), all its kinds on %d\n", home_style_name(D->style),
           D->panel, D->name, D->standin, with, style, home_style_name(D->style), style ? (double)with / style : 0.0, all);
    /* built the panel's way round first (its signature on the panel's side: else the capture is the panel mirrored), then
     * nearest the slice */
    int ways = 0;
    for (int i = 0; i < nc; ++i) ways += !D->hand || cand[i].hand == D->hand;
    printf("  %d of them the panel's way round\n", ways);
    for (int i = 1; i < nc; ++i)
        for (int j = i; j > 0; --j) {
            /* (all its kinds first, then a house standing alone as the panels' do, then the panel's way round) */
            const int wj = (!D->hand || cand[j].hand == D->hand) + 2 * (cand[j].units == 1) + 4 * (cand[j].design == 2);
            const int wk = (!D->hand || cand[j - 1].hand == D->hand) + 2 * (cand[j - 1].units == 1) + 4 * (cand[j - 1].design == 2);
            const double dj = hypot(0.5 * (cand[j].x0 + cand[j].x1) - sx, 0.5 * (cand[j].z0 + cand[j].z1) - sz) - 1e6 * wj;
            const double dk = hypot(0.5 * (cand[j - 1].x0 + cand[j - 1].x1) - sx, 0.5 * (cand[j - 1].z0 + cand[j - 1].z1) - sz) - 1e6 * wk;
            if (dj >= dk) break;
            const HomeFrontView t = cand[j]; cand[j] = cand[j - 1]; cand[j - 1] = t;
        }
    PlanArea *pa = (PlanArea *)malloc(sizeof(PlanArea));
    if (!pa) fatal("out of memory finding a panel's view");
    const double ch = floor(0.5 * PANEL_SHOT_H / D->horizon), cw = floor(ch * PANEL_ASPECT);
    const double cy0 = 0.5 * PANEL_SHOT_H - D->horizon * ch, cx0 = 0.5 * (PANEL_SHOT_W - cw);
    for (int c = 0; c < nc && c < 64; ++c) {
        const HomeFrontView *f = &cand[c];
        const double a[2] = { f->x0, f->z0 }, b[2] = { f->x1, f->z1 }, n[2] = { f->nx, f->nz };
        sl_load(0.5 * (f->x0 + f->x1), 0.5 * (f->z0 + f->z1), 1);   /* (the collision round it, not the slice's) */
        panel_lamps(0.5 * (f->x0 + f->x1), 0.5 * (f->z0 + f->z1), pa);
        const double ideal = home_design_distance(D, a, b, n, f->depth, f->h);
        /* from the panel's own distance in, until the eye stands clear and sees the front's corners and middle */
        for (double d = ideal; d >= fmin(ideal, 9.0); d -= 1.0) {
            double eye[3], yaw, hfov;
            home_design_camera(D, a, b, f->y, n, f->depth, f->h, d, eye, &yaw, &hfov);
            /* the eye on the street, in no block's lot (a front yard's stoop or gate beside it fills the frame's edge), and
             * clear by 1.6 m all round */
            Block lotB;
            int open = !hm_block_at(pa, eye[0], eye[2], &lotB) && !sl_under_building(eye[0], eye[2]) && !vs_solid(eye[0], eye[2]);
            for (int k = 0; k < 16 && open; ++k) {
                const double r = k < 8 ? 1.0 : 1.6, t = k * 0.7854 + (k < 8 ? 0.0 : 0.3927);
                open = !vs_solid(eye[0] + r * cos(t), eye[2] + r * sin(t));
                for (int q = 0; q < g_nplamp && open; ++q) open = hypot(eye[0] - g_plamp[q][0], eye[2] - g_plamp[q][1]) > 1.6;
            }
            if (!open) continue;
            /* a fan of sight lines across its front, 25 of them (a lamp's column or a pole slips between fewer), from the eye
             * and 0.6 m either side of it (a thin line slips past a gate's pier), clear of the collision and the lamps; each to
             * 0.4 m in front of the front, or of what of the house stands out of it there (HM10b2b: a buttress's foot, a
             * stack), and none hidden but by the house's own (panel_sees: what stands out no further than the furthest) */
            double tp[25][2], prot = 0.4;
            for (int k = 0; k <= 24; ++k) {
                const double s = 0.04 + 0.92 * k / 24.0;
                double px = f->x0 + (f->x1 - f->x0) * s + f->nx * 0.4, pz = f->z0 + (f->z1 - f->z0) * s + f->nz * 0.4;
                for (int st = 0; st < 15 && vs_solid(px, pz); ++st) { px += f->nx * 0.2; pz += f->nz * 0.2; }
                tp[k][0] = px; tp[k][1] = pz;
                prot = fmax(prot, (px - f->x0) * f->nx + (pz - f->z0) * f->nz);
            }
            int seen = 1;
            for (int k = 0; k <= 24 && seen; ++k)
                for (int o = -1; o <= 1 && seen; ++o)   /* (the look's right is (cos yaw, sin yaw)) */
                    seen = panel_sees(f, prot, eye[0] + o * cos(yaw) * 0.6, eye[2] + o * sin(yaw) * 0.6, tp[k][0], tp[k][1]);
            if (!seen) continue;
            /* the eye over the street where it stands (the panel's is over the pavement in front of it) */
            const double ground = fmax(f->y - SIDEWALK_HEIGHT, city_ground_y(eye[0], eye[2]) + SIDEWALK_HEIGHT);
            const double eyeY = ground + D->eye;
            const double fs = 0.5 * cw / tan(0.5 * hfov * 3.14159265 / 180.0), fovY = 2.0 * atan(0.5 * PANEL_SHOT_H / fs) * 57.2958;
            printf("view home_panel --cam %.2f %.2f %.1f 0.0 %.2f --fov %.2f --crop %.0f %.0f %.0f %.0f   (%.1f m off, the panel's %.1f m; "
                   "field %.1f degrees, the panel's %.0f; %d storeys, front %.1f m%s)\n",
                   eye[0], eye[2], yaw * 57.2958, eyeY, fovY, cx0, cy0, cw, ch, d, ideal, hfov, D->hfov, f->storeys,
                   hypot(f->x1 - f->x0, f->z1 - f->z0), D->hand && f->hand != D->hand ? "; the panel's mirror image" : "");
            free(pa);
            return;
        }
    }
    free(pa);
    printf("view home_panel: no house with the design and a clear view near the slice\n");
}

/* HM10b1: views of the service runs of each North American style round (sx, sz), detached houses first, then nearest: the
 * eye on open ground 6-14 m off the run, swung from square to its wall round towards the street, clear by 1 m all round,
 * the run seen past the collision and the lamps from the eye and 0.5 m either side; the eye 1.7 m up, looking at the run
 * 2.5 m up. Two a style. */
static void home_run_views(double sx, double sz) {
    static HomeRunView rv[512], all[4096];
    int na = 0;
    const int kx0 = (int)floor(sx / CHUNK_SIZE), kz0 = (int)floor(sz / CHUNK_SIZE);
    for (int j = -2; j <= 2; ++j)
        for (int i = -2; i <= 2; ++i) {
            const int n = city_home_runs(kx0 + i, kz0 + j, rv, 512);
            for (int q = 0; q < n && na < 4096; ++q) all[na++] = rv[q];
        }
    {
        int nf = 0, ns = 0, nb = 0;
        for (int q = 0; q < na; ++q) {
            const double fd = all[q].nx * all[q].fx + all[q].nz * all[q].fz;
            if (fd > 0.7) nf++; else if (fd < -0.7) nb++; else ns++;
        }
        printf("service runs round the slice: %d (on a front %d, a side %d, a back %d)\n", na, nf, ns, nb);
    }
    PlanArea *pa = (PlanArea *)malloc(sizeof(PlanArea));
    if (!pa) fatal("out of memory finding a run's view");
    for (int s = 0; s < HS_COUNT; ++s) {
        HomeRunView cand[64];
        double cd[64];
        int nc = 0;
        for (int q = 0; q < na; ++q) {
            const HomeRunView *v = &all[q];
            if (v->style != s || v->nx * v->fx + v->nz * v->fz < -0.3) continue;   /* (not the back's: seen from the street) */
            const double dd = hypot(v->x - sx, v->z - sz) + (v->units > 1 ? 1e5 : 0.0);
            int k = nc < 64 ? nc++ : 63;
            if (k == 63 && dd >= cd[63]) continue;
            while (k > 0 && cd[k - 1] > dd) { cand[k] = cand[k - 1]; cd[k] = cd[k - 1]; --k; }
            cand[k] = *v; cd[k] = dd;
        }
        int shown = 0;
        for (int c = 0; c < nc && shown < 2; ++c) {
            const HomeRunView *v = &cand[c];
            if (c == 0 || hypot(v->x - cand[c - 1].x, v->z - cand[c - 1].z) > 1.0) { sl_load(v->x, v->z, 1); panel_lamps(v->x, v->z, pa); }
            const double px = v->x + 0.3 * v->nx, pz = v->z + 0.3 * v->nz;
            /* the side towards the street: f's part along the wall */
            const double ex = -v->nz, ez = v->nx, sg = ex * v->fx + ez * v->fz >= 0.0 ? 1.0 : -1.0;
            int found = 0;
            for (int ai = 0; ai < 8 && !found; ++ai)
                for (int di = 0; di < 5 && !found; ++di) {
                    const double t = (30.0 + 7.5 * (ai & 1 ? (ai + 1) / 2 : -(ai / 2))) * 3.14159265 / 180.0, d = 9.0 + 2.0 * (di & 1 ? (di + 1) / 2 : -(di / 2));
                    if (t < 0.0) continue;
                    const double ox = cos(t) * v->nx + sin(t) * sg * ex, oz = cos(t) * v->nz + sin(t) * sg * ez;
                    const double eye[2] = { v->x + d * ox, v->z + d * oz };
                    int open = !sl_under_building(eye[0], eye[1]) && !vs_solid(eye[0], eye[1]);
                    for (int k = 0; k < 8 && open; ++k) open = !vs_solid(eye[0] + cos(k * 0.7854), eye[1] + sin(k * 0.7854));
                    for (int q = 0; q < g_nplamp && open; ++q) open = hypot(eye[0] - g_plamp[q][0], eye[1] - g_plamp[q][1]) > 1.2;
                    if (!open) continue;
                    const double lx = -oz, lz = ox;   /* (across the sight line) */
                    int seen = 1;
                    for (int o = -1; o <= 1 && seen; ++o) seen = panel_clear(eye[0] + o * 0.5 * lx, eye[1] + o * 0.5 * lz, px, pz);
                    if (!seen) continue;
                    found = 1;
                    const double ey = city_ground_y(eye[0], eye[1]) + SIDEWALK_HEIGHT + 1.7, ty = v->y + 1.25, dd = hypot(px - eye[0], pz - eye[1]);
                    printf("view run_%s_%d --cam %.2f %.2f %.1f %.1f %.2f   (%s, %d units, %.0f m from the slice, %.0f m off at %.0f degrees)\n",
                           home_style_name(s), shown, eye[0], eye[1], atan2(px - eye[0], -(pz - eye[1])) * 57.2958, atan2(ty - ey, dd) * 57.2958, ey,
                           home_style_name(s), v->units, fmod(cd[c], 1e5), d, t * 57.2958);
                    shown++;
                }
        }
    }
    free(pa);
}
