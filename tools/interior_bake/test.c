#include "bake.h"
#include "floor_plate.h"
#include "floor_tiles.h"
#include "stb_image_write.h"

/* The path tracer's tests (ctest bake_test: interior_bake --test tests/data;
 * docs/interior-impostors.md, section 15). Each is small and runs in seconds.
 *
 *   furnace      A sealed room whose walls all emit Le and reflect: in a
 *                Lambert room of albedo a every point's radiance is
 *                Le / (1 - a), and for any surface, next-event estimation
 *                with MIS and BSDF sampling alone must agree. Within 1%.
 *   cornell      A Cornell box with a metal block, a clearcoated block and a
 *                pane of glass, against the reference in tests/data
 *                (cornell_ref.pfm, rendered by --write-ref at 16 times the
 *                samples): its mean within 1%, and every 8 x 8 block of
 *                pixels within the noise.
 *   determinism  The same capture and truth twice: the same bytes. Another
 *                seed: other bytes.
 *   calibration  A reference room: 1.2 m troffers on the lobby's 3.6 m grid, a
 *                sheet of albedo 0.5 at a table's height. Baked radiance times
 *                BAKE_SCALE matches the lobby's analytic light on it within
 *                10% (shaders/city/lobby.glsl: 0.55 * lobbyLight on what faces
 *                up, at a kelvin(3000) of luminance 0.737 times 1.35).
 *   tiles        Which tile lies where on an office floor (tile_rules.h), over 10,000
 *                floors of made-up plates, a place on each face of each: the GPU's
 *                answers are the CPU's, every choice exactly and every place to
 *                half a millimetre.
 *   encoders     BC6H and BC7 blocks decode near what went in, the anchor's
 *                implied bit included. */

#define CORNELL_RES  96
#define CORNELL_SPP  1024
#define CORNELL_REF_SPP (16 * CORNELL_SPP)
#define BLOCK 8

static int failures;

static void check(bool ok, const char *what) {
    printf("  %s  %s\n", ok ? "pass" : "FAIL", what);
    if (!ok) failures++;
}

static double image_mean(const float *rgba, int n) {
    double sum = 0.0;
    for (int i = 0; i < n; ++i) sum += (rgba[i * 4] + rgba[i * 4 + 1] + rgba[i * 4 + 2]) / 3.0;
    return sum / n;
}

/* ------------------------------------------------------------------ scenes --- */

/* A sealed room, inside [-1, 1]^3, every wall of one material emitting Le. */
static void furnace(Scene *s, float albedo, float rough, float metal, float f0, float coat, float le) {
    scene_begin(s, "furnace");
    s->W = 2.0f; s->H = 2.0f; s->D = 10.0f; s->ceilY = 2.0f;
    s->sealed = 1;
    float a[3] = { albedo, albedo, albedo }, e[3] = { le, le, le };
    int m = scene_material(s, a, e, rough, metal, f0, coat, 0.1f);
    const float r = 1.0f, t = 1.2f;
    scene_box(s, m, 0, -t, -t, -t, -r, t, t);
    scene_box(s, m, 0, r, -t, -t, t, t, t);
    scene_box(s, m, 0, -t, -t, -t, t, -r, t);
    scene_box(s, m, 0, -t, r, -t, t, t, t);
    scene_box(s, m, 0, -t, -t, -t, t, t, -r);
    scene_box(s, m, 0, -t, -t, r, t, t, t);
}

/* A 1 m Cornell box open towards -z, with a metal block, a clearcoated block and a pane of glass. */
static void cornell(Scene *s) {
    scene_begin(s, "cornell");
    s->W = 1.0f; s->H = 1.0f; s->D = 1.2f; s->ceilY = 1.0f;
    const float black[3] = { 0, 0, 0 }, white[3] = { 0.73f, 0.73f, 0.73f }, red[3] = { 0.63f, 0.065f, 0.05f };
    const float green[3] = { 0.14f, 0.45f, 0.091f }, steel[3] = { 0.9f, 0.85f, 0.8f }, light[3] = { 17.0f, 12.0f, 4.0f };
    int w = scene_material(s, white, black, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f);
    int r = scene_material(s, red, black, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f);
    int g = scene_material(s, green, black, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f);
    int metal = scene_material(s, steel, black, 0.3f, 1.0f, 0.04f, 0.0f, 0.0f);
    int coated = scene_material(s, white, black, 0.6f, 0.0f, 0.04f, 1.0f, 0.05f);
    int lamp = scene_material(s, white, light, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f);
    scene_box(s, w, 0, -0.05f, -0.05f, 0.0f, 1.05f, 0.0f, 1.05f);    /* floor */
    scene_box(s, w, 0, -0.05f, 1.0f, 0.0f, 1.05f, 1.05f, 1.05f);     /* ceiling */
    scene_box(s, w, 0, -0.05f, -0.05f, 1.0f, 1.05f, 1.05f, 1.05f);   /* back */
    scene_box(s, r, 0, -0.05f, -0.05f, 0.0f, 0.0f, 1.05f, 1.05f);    /* left */
    scene_box(s, g, 0, 1.0f, -0.05f, 0.0f, 1.05f, 1.05f, 1.05f);     /* right */
    scene_box(s, lamp, BF_EMITTER, 0.4f, 0.99f, 0.4f, 0.6f, 1.01f, 0.6f);
    scene_box(s, metal, 0, 0.55f, 0.0f, 0.5f, 0.85f, 0.6f, 0.8f);
    scene_box(s, coated, 0, 0.15f, 0.0f, 0.2f, 0.45f, 0.3f, 0.5f);
    scene_box(s, w, BF_GLASS, 0.1f, 0.3f, 0.1f, 0.5f, 0.7f, 0.112f);
}

/* --------------------------------------------------------------- the tests --- */

static TraceConfig test_trace(int spp, int bounces, int nee) {
    TraceConfig t = trace_defaults(1);
    t.spp = spp;
    t.batch = 64;
    t.bounces = bounces;
    t.clamp = 0.0f;
    t.nee = nee;
    return t;
}

static double furnace_mean(Gpu *g, const Scene *s, int nee) {
    TraceConfig t = test_trace(512, 64, nee);
    gpu_set_trace(g, &t);
    Camera c = { { 0.0f, 0.0f, -0.5f }, "inside", 0 };
    EvalGrid e = { -0.25f, -0.25f, 64.0f, 64.0f, 32, 32, 1 };
    float *rgba = malloc(sizeof(float) * 4 * e.w * e.h);
    if (!rgba) fatal("out of memory");
    gpu_truth(g, s, &c, &e, rgba);
    double m = image_mean(rgba, e.w * e.h);
    free(rgba);
    return m;
}

static void test_furnace(Gpu *g) {
    printf("furnace\n");
    char what[160];
    Scene s;
    furnace(&s, 0.8f, 1.0f, 0.0f, 0.0f, 0.0f, 0.2f);   /* Lambert: Le / (1 - a) = 1 */
    gpu_load_scene(g, &s);
    double mis = furnace_mean(g, &s, 1), bsdf = furnace_mean(g, &s, 0);
    snprintf(what, sizeof(what), "Lambert 0.8, emitting 0.2: %.4f with MIS, %.4f by BSDF sampling (1 expected)", mis, bsdf);
    check(fabs(mis - 1.0) < 0.01 && fabs(bsdf - 1.0) < 0.01, what);
    scene_free(&s);

    static const struct { const char *name; float albedo, rough, metal, f0, coat; } M[] = {
        { "glossy dielectric under a clearcoat", 0.5f, 0.4f, 0.0f, 0.04f, 1.0f },
        { "rough metal", 0.9f, 0.5f, 1.0f, 0.04f, 0.0f },
        { "near-mirror metal", 0.7f, 0.05f, 1.0f, 0.04f, 0.0f },
    };
    for (size_t i = 0; i < sizeof(M) / sizeof(M[0]); ++i) {
        furnace(&s, M[i].albedo, M[i].rough, M[i].metal, M[i].f0, M[i].coat, 0.2f);
        gpu_load_scene(g, &s);
        mis = furnace_mean(g, &s, 1);
        bsdf = furnace_mean(g, &s, 0);
        snprintf(what, sizeof(what), "%s: %.4f with MIS, %.4f by BSDF sampling (equal)", M[i].name, mis, bsdf);
        check(fabs(mis - bsdf) < 0.01 * bsdf, what);
        scene_free(&s);
    }
}

static float *render_cornell(Gpu *g, const Scene *s, int spp, uint32_t seed) {
    TraceConfig t = test_trace(spp, 16, 1);
    t.seed = seed;
    gpu_set_trace(g, &t);
    Camera c = { { 0.5f, 0.5f, -1.4f }, "front", 0 };
    EvalGrid e = { 0.0f, 0.0f, (float)CORNELL_RES, (float)CORNELL_RES, CORNELL_RES, CORNELL_RES, 1 };
    float *rgba = malloc(sizeof(float) * 4 * CORNELL_RES * CORNELL_RES);
    if (!rgba) fatal("out of memory");
    gpu_truth(g, s, &c, &e, rgba);
    return rgba;
}

/* PFM: RGB floats, rows bottom up (as the truth's). */
static bool write_pfm(const char *path, const float *rgba, int w, int h) {
    FILE *f = fopen(path, "wb");
    if (!f) return false;
    fprintf(f, "PF\n%d %d\n-1.0\n", w, h);
    for (int i = 0; i < w * h; ++i) fwrite(rgba + i * 4, sizeof(float), 3, f);
    bool ok = !ferror(f);
    fclose(f);
    return ok;
}

static float *read_pfm(const char *path, int w, int h) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    int fw = 0, fh = 0;
    float scale = 0.0f;
    float *rgba = NULL;
    if (fscanf(f, "PF %d %d %f", &fw, &fh, &scale) == 3 && fw == w && fh == h && scale < 0.0f && fgetc(f) == '\n') {
        rgba = calloc((size_t)w * h * 4, sizeof(float));
        for (int i = 0; rgba && i < w * h; ++i)
            if (fread(rgba + i * 4, sizeof(float), 3, f) != 3) { free(rgba); rgba = NULL; }
    }
    fclose(f);
    return rgba;
}

static void write_png(const char *path, const float *rgba, int w, int h) {
    uint8_t *img = malloc((size_t)w * h * 3);
    if (!img) return;
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x)
            for (int k = 0; k < 3; ++k) {
                float v = rgba[((size_t)(h - 1 - y) * w + x) * 4 + k];
                v = v / (1.0f + v);
                v = v <= 0.0031308f ? v * 12.92f : 1.055f * powf(v, 1.0f / 2.4f) - 0.055f;
                img[((size_t)y * w + x) * 3 + k] = (uint8_t)(fminf(fmaxf(v, 0.0f), 1.0f) * 255.0f + 0.5f);
            }
    stbi_write_png(path, w, h, 3, img, w * 3);
    free(img);
}

static void test_cornell(Gpu *g, const char *dataDir, bool writeRef) {
    printf("cornell\n");
    char path[1200], what[200];
    Scene s;
    cornell(&s);
    gpu_load_scene(g, &s);
    snprintf(path, sizeof(path), "%s/cornell_ref.pfm", dataDir);
    if (writeRef) {
        float *ref = render_cornell(g, &s, CORNELL_REF_SPP, 1u);
        check(write_pfm(path, ref, CORNELL_RES, CORNELL_RES), "wrote the reference");
        snprintf(path, sizeof(path), "%s/cornell_ref.png", dataDir);
        write_png(path, ref, CORNELL_RES, CORNELL_RES);
        free(ref);
        scene_free(&s);
        return;
    }
    float *ref = read_pfm(path, CORNELL_RES, CORNELL_RES);
    if (!ref) { check(false, "read the reference cornell_ref.pfm"); scene_free(&s); return; }
    float *img = render_cornell(g, &s, CORNELL_SPP, 7u);
    int n = CORNELL_RES * CORNELL_RES;
    double mi = image_mean(img, n), mr = image_mean(ref, n);
    snprintf(what, sizeof(what), "mean %.4f against the reference's %.4f", mi, mr);
    check(fabs(mi - mr) < 0.01 * mr, what);
    /* each block's mean within 5% of the reference's, or of a floor for the darkest */
    double worst = 0.0;
    int wx = 0, wy = 0, nb = CORNELL_RES / BLOCK;
    for (int by = 0; by < nb; ++by)
        for (int bx = 0; bx < nb; ++bx) {
            double a = 0.0, b = 0.0;
            for (int y = by * BLOCK; y < (by + 1) * BLOCK; ++y)
                for (int x = bx * BLOCK; x < (bx + 1) * BLOCK; ++x)
                    for (int k = 0; k < 3; ++k) {
                        a += img[((size_t)y * CORNELL_RES + x) * 4 + k];
                        b += ref[((size_t)y * CORNELL_RES + x) * 4 + k];
                    }
            a /= BLOCK * BLOCK * 3; b /= BLOCK * BLOCK * 3;
            double err = fabs(a - b) / (b + 0.05 * mr);
            if (err > worst) { worst = err; wx = bx; wy = by; }
        }
    snprintf(what, sizeof(what), "every 8 x 8 block within 5%% of the reference (the worst, %d %d: %.1f%%)", wx, wy, worst * 100.0);
    check(worst < 0.05, what);
    free(img);
    free(ref);
    scene_free(&s);
}

static void test_determinism(Gpu *g) {
    printf("determinism\n");
    Scene s;
    cornell(&s);
    gpu_load_scene(g, &s);
    float *a = render_cornell(g, &s, 64, 3u), *b = render_cornell(g, &s, 64, 3u), *c = render_cornell(g, &s, 64, 4u);
    size_t bytes = sizeof(float) * 4 * CORNELL_RES * CORNELL_RES;
    check(!memcmp(a, b, bytes), "the truth: same seed, same bytes");
    check(memcmp(a, c, bytes) != 0, "the truth: another seed, other bytes");
    free(a); free(b); free(c);

    ViewGrid v = { 2, 2, GRID_AZEL, 0.5f, -0.4f, 0.4f, 0.0f, 0.0f };
    TexGrid t = { 0.0f, 0.0f, 32.0f, 32, 32, 0 };
    TraceConfig tc = test_trace(32, 8, 1);
    tc.batch = 8;
    tc.slots = 2;
    gpu_set_trace(g, &tc);
    Capture c1, c2;
    gpu_capture(g, &s, &v, &t, &c1);
    gpu_capture(g, &s, &v, &t, &c2);
    size_t texels = (size_t)view_count(&v) * t.nx * t.ny;
    bool lit = false;
    for (size_t i = 0; i < texels * CAP_SLOTS && !lit; ++i) lit = c1.layers[i].lit[0] > 0.0f;
    check(lit && !memcmp(c1.layers, c2.layers, texels * CAP_SLOTS * sizeof(CapLayer)), "a capture: same seed, same bytes");
    free(c1.layers); free(c1.counts); free(c2.layers); free(c2.counts);
    scene_free(&s);
}

static void test_calibration(Gpu *g) {
    printf("calibration\n");
    const float tableY = 0.75f;
    Scene s;
    scene_calibration(&s, tableY);
    gpu_load_scene(g, &s);
    TraceConfig t = test_trace(2048, 8, 1);
    gpu_set_trace(g, &t);
    float fwd[3] = { 0.0f, -1.0f, 0.0f }, right[3] = { 0.1f, 0.0f, 0.0f }, up[3] = { 0.0f, 0.0f, 0.1f };
    gpu_set_perspective(g, fwd, right, up);
    Camera c = { { s.W * 0.5f, tableY + 1.0f, s.D * 0.5f }, "above", 0 };
    EvalGrid e = { 0.0f, 0.0f, 1.0f, 1.0f, 16, 16, 1 };
    float *rgba = malloc(sizeof(float) * 4 * e.w * e.h);
    if (!rgba) fatal("out of memory");
    gpu_truth(g, &s, &c, &e, rgba);
    gpu_set_perspective(g, NULL, NULL, NULL);
    double lum = 0.0;
    for (int i = 0; i < e.w * e.h; ++i) lum += 0.2126 * rgba[i * 4] + 0.7152 * rgba[i * 4 + 1] + 0.0722 * rgba[i * 4 + 2];
    lum /= e.w * e.h;
    free(rgba);
    double engine = 0.5 * 0.55 * 0.737 * 1.35, baked = lum * BAKE_SCALE;
    char what[200];
    snprintf(what, sizeof(what), "the table: %.4f baked (bake units %.4f, scale %.3f), %.4f in the lobby; the scale that matches: %.3f",
             baked, lum, BAKE_SCALE, engine, engine / lum);
    check(fabs(baked - engine) < 0.1 * engine, what);
    scene_free(&s);
}

static void test_encoders(void) {
    printf("encoders\n");
    float rgb[16][3], back[16][3];
    uint8_t rgba[16][4], out[16][4], block[16];
    double worstH = 0.0, worstC = 0.0;
    uint32_t r = 12345u;
    for (int n = 0; n < 200; ++n) {
        float a[3], b[3];
        for (int k = 0; k < 3; ++k) {
            r = r * 1664525u + 1013904223u; a[k] = (float)(r >> 16) / 65536.0f * (n & 1 ? 40.0f : 1.0f);
            r = r * 1664525u + 1013904223u; b[k] = (float)(r >> 16) / 65536.0f * (n & 1 ? 40.0f : 1.0f);
        }
        for (int i = 0; i < 16; ++i) {
            float t = (float)i / 15.0f;
            for (int k = 0; k < 3; ++k) rgb[i][k] = expf(logf(a[k] + 1e-3f) * (1.0f - t) + logf(b[k] + 1e-3f) * t);
            for (int k = 0; k < 4; ++k) rgba[i][k] = (uint8_t)(k < 3 ? (a[k] + (b[k] - a[k]) * t) / (n & 1 ? 40.0f : 1.0f) * 255.0f : 255.0f * t);
        }
        bc6h_encode((const float (*)[3])rgb, NULL, block);
        bc6h_decode(block, back);
        for (int i = 0; i < 16; ++i)
            for (int k = 0; k < 3; ++k) worstH = fmax(worstH, fabs(log(back[i][k] + 1e-2) - log(rgb[i][k] + 1e-2)));
        bc7_encode((const uint8_t (*)[4])rgba, NULL, block);
        bc7_decode(block, out);
        for (int i = 0; i < 16; ++i)
            for (int k = 0; k < 4; ++k) worstC = fmax(worstC, fabs((double)out[i][k] - rgba[i][k]));
    }
    char what[160];
    snprintf(what, sizeof(what), "BC6H: the worst texel of a smooth block is off by %.1f%%", (exp(worstH) - 1.0) * 100.0);
    check(worstH < 0.25, what);
    snprintf(what, sizeof(what), "BC7: the worst channel of a smooth block is off by %.0f levels", worstC);
    check(worstC <= 20.0, what);
}

/* The generated floors: a module's scene comes out the same each time it is built (the plan's own
 * checks are interior_lab office's). */
static void test_floors(void) {
    printf("floors\n");
    int same = 0;
    check(floor_catalogue_load(NEONCITY_ASSETS), "the catalogue reads");
    for (int i = 0; i < FLOOR_CATALOGUE_COUNT; ++i) {
        Scene a, b;
        if (!scene_build(&a, FLOOR_CATALOGUE[i].name, -1, NEONCITY_ASSETS)) continue;
        if (scene_build(&b, FLOOR_CATALOGUE[i].name, -1, NEONCITY_ASSETS)) {
            same += scene_hash(&a) == scene_hash(&b);
            scene_free(&b);
        }
        scene_free(&a);
    }
    char what[120];
    snprintf(what, sizeof(what), "%d of %d generated floors build the same scene twice", same, FLOOR_CATALOGUE_COUNT);
    check(same == FLOOR_CATALOGUE_COUNT, what);
}

/* tiles_test.comp: Case and Answer */
typedef struct TileCase { uint32_t seed; int32_t section, a16, b16, cut16, core, floorIdx, face, uq, extra; } TileCase;
typedef struct TileAnswer { OtFace f; OtPlate p; int32_t open, state, tileState, pad; OtTile t; } TileAnswer;

static void test_tiles(Gpu *g) {
    enum { FLOORS = 10000, SITES = 30000, N = FLOORS * 4 + SITES };   /* made-up rectangles, a place on each face; then facades of every shape a tower comes in */
    printf("tiles\n");
    if (!floor_tiles_load(NEONCITY_ASSETS)) { check(false, "the tiles' modules plan"); return; }
    int np;
    const OtPiece *pieces = floor_tiles_pieces(&np);
    const size_t head = sizeof(int32_t) * (OT_SLOTS * 2 + 2), tb = head + sizeof(OtPiece) * (size_t)np;
    uint8_t *table = calloc(1, tb);
    TileCase *cases = malloc(sizeof(TileCase) * N);
    TileAnswer *gpu = calloc(N, sizeof(TileAnswer));
    if (!table || !cases || !gpu) fatal("out of memory");
    memcpy(table, floor_tiles_slots(), sizeof(int32_t) * OT_SLOTS * 2);
    memcpy(table + head, pieces, sizeof(OtPiece) * (size_t)np);
    uint32_t r = 0x71135u;
#define NEXT() (r ^= r << 13, r ^= r >> 17, r ^= r << 5, r)
    for (int i = 0; i < FLOORS; ++i) {
        TileCase c;
        c.a16 = 160 + (int)(NEXT() % 640u); c.b16 = 160 + (int)(NEXT() % 640u);
        c.cut16 = NEXT() % 3u ? 0 : (int)(NEXT() % 90u);
        c.seed = NEXT();
        c.extra = -1;
        c.section = (int)(NEXT() % 6u); c.floorIdx = (int)(NEXT() % 120u);
        c.core = NEXT() % 3u ? (int)(NEXT() % (OT_CORE_SCHEMES * 4)) : 0;   /* two in three somewhere but the middle */
        for (int face = 0; face < 4; ++face) {
            c.face = face;
            c.uq = (int)(NEXT() % (uint32_t)((face & 1 ? c.b16 : c.a16) * 16));
            cases[i * 4 + face] = c;
        }
    }
    for (int i = 0; i < SITES; ++i) {
        TileCase c;
        c.seed = NEXT(); c.section = (int)(NEXT() % 6u); c.floorIdx = (int)(NEXT() % 120u);
        const uint32_t kind = NEXT() % 6u;
        const bool cut = kind == 0 && NEXT() % 3u == 0, diag = cut && NEXT() % 2u;
        c.a16 = 112 + (int)(NEXT() % 500u); c.b16 = 112 + (int)(NEXT() % 500u); c.cut16 = 112 + (int)(NEXT() % 500u);
        c.extra = 0; c.face = (int)(NEXT() % 24u);
        if (kind == 0) {   /* a rectangle, with corners cut or not */
            c.core = OT_AUTO | (cut ? 128 : 0) | (diag ? 64 : 0);
            if (diag) c.a16 = 16 + (int)(NEXT() % 150u); else if (cut) c.b16 = 16 + (int)(NEXT() % 150u);
            c.face = cut ? (int)(NEXT() % 4u) * 2 + diag : (int)(NEXT() % 4u);
            if (!cut && NEXT() % 2u) {   /* EI9b1: a tower's, its lifts at one of the places they could be */
                OfficeHall h[96];
                c.core = (int)(NEXT() % (uint32_t)OT_AUTO);
                const int nh = office_halls(c.seed, c.section, c.face & 1 ? c.b16 : c.a16, c.face & 1 ? c.a16 : c.b16, 0, c.core, h, 96);
                if (nh) { const OfficeHall *q = &h[NEXT() % (uint32_t)nh]; c.extra = OFFICE_HALL_CODE(q->face, q->lifts, q->at); }
            }
        } else if (kind == 1) { c.core = OT_ELL; c.extra = (int)(NEXT() % (uint32_t)OT_EXTRAS); c.face %= c.extra < 1024 ? 6 : 8; }
        else if (kind == 2) { c.core = OT_PLAIN; c.extra = (int)(NEXT() % 1024u); c.a16 = 20 + (int)(NEXT() % 100u); c.face %= c.extra >= 512 ? 16 : 12; }
        else if (kind == 3) { c.core = OT_PLAIN; c.extra = 1024; c.face %= 12; }
        else { c.core = (kind == 4 ? OT_UEE : OT_COURT) + (int)(NEXT() % 4u) + (NEXT() % 2u ? 64 : 0); c.extra = (int)(NEXT() % (uint32_t)OT_EXTRAS); c.face %= 8; }
        c.uq = (int)(NEXT() % (uint32_t)(c.a16 * 16));
        cases[FLOORS * 4 + i] = c;
    }
#undef NEXT
    gpu_tiles(g, table, tb, cases, sizeof(TileCase) * N, gpu, sizeof(TileAnswer) * N, N);
    int wrong = 0, tiled = 0, sites = 0, kinds[5] = { 0 }, moved = 0;
    double off = 0.0;
    for (int i = 0; i < N; ++i) {
        const TileCase *c = &cases[i];
        TileAnswer a;
        memset(&a, 0, sizeof(a));
        int face = c->face, uq = c->uq;
        if (c->extra < 0) {
            a.f = office_face(1, 1, 1, true, false, 0);
            a.p = office_plan(c->seed, c->section, c->a16, c->b16, c->cut16, c->core);
        } else {
            a.f = office_site_face(c->core & 127, c->extra, c->a16, c->b16, c->cut16, (c->core & 128) == 0, c->face, c->uq);
            a.p = office_site_plan(c->seed, c->section, &a.f);
            face = a.f.face;
            const int most = (face & 1 ? a.p.b16 : a.p.a16) * 16 - 1;
            uq = c->uq + a.f.off16 * 16;
            uq = uq > most ? most : uq;
            uq = uq < 0 ? 0 : uq;
        }
        if (a.p.cls >= 0) {
            moved += c->extra < 0 && c->core >= 4;
            sites += c->extra >= 0;
            a.open = office_open(&a.p, c->floorIdx);
            a.state = office_state(&a.p, c->floorIdx, 9227468u, 12582912u, 14596178u);
            a.t = office_tile_at(&a.p, c->floorIdx, face, uq);
            if (a.t.kind != OT_SOLID) a.tileState = office_tile_state(&a.p, c->floorIdx, &a.t, a.state);
            tiled++;
            kinds[a.t.kind]++;
        }
        const TileAnswer *b = &gpu[i];
        bool same = !memcmp(&a, b, offsetof(TileAnswer, t) + offsetof(OtTile, ox));   /* every whole number */
        /* where the tile's ends and its middle, at the glass and a ring in, land in its module */
        for (int k = 0; k < 4 && a.p.cls >= 0; ++k) {
            float u = k & 1 ? a.t.hi : a.t.lo, z = k & 2 ? 6.0f : 0.0f;
            double dx = (a.t.ox + a.t.xu * u + a.t.xz * z) - (b->t.ox + b->t.xu * u + b->t.xz * z), dz = (a.t.oz + a.t.zu * u + a.t.zz * z) - (b->t.oz + b->t.zu * u + b->t.zz * z);
            off = fmax(off, fmax(fabs(dx), fabs(dz)));
        }
        off = fmax(off, fmax(fabs((double)a.t.lo - b->t.lo), fabs((double)a.t.hi - b->t.hi)));
        if (!same && wrong++ < 4)
            printf("    plate %u/%d %d x %d cut %d core %d floor %d face %d at %d: class %d and %d, tile %d and %d, module %d and %d\n", c->seed, c->section, c->a16, c->b16, c->cut16,
                   c->core, c->floorIdx, c->face, c->uq, a.p.cls, b->p.cls, a.t.key, b->t.key, a.t.piece, b->t.piece);
    }
    char what[400];
    snprintf(what, sizeof(what), "%d places on %d floors (%d tiled, %d with the core off the middle, %d of towers of other shapes or too thin: %d edge, %d hall, %d corner, %d through, %d the core against the glass): %d chosen otherwise by the GPU", N, FLOORS + SITES, tiled, moved, sites,
             kinds[0], kinds[1], kinds[2], kinds[3], kinds[4], wrong);
    check(!wrong && kinds[0] && kinds[1] && kinds[2] && kinds[3] && kinds[4], what);
    snprintf(what, sizeof(what), "and each lands in its module within %.3f mm of where the CPU puts it", off * 1000.0);
    check(off < 0.0005, what);
    free(table); free(cases); free(gpu);
}

int test_run(Gpu *g, const char *dataDir, bool writeRef) {
    printf("the path tracer's tests on %s\n", gpu_name(g));
    if (writeRef) {
        test_cornell(g, dataDir, true);
    } else {
        test_furnace(g);
        test_cornell(g, dataDir, false);
        test_determinism(g);
        test_calibration(g);
        test_tiles(g);
        test_encoders();
        test_floors();
    }
    gpu_set_trace(g, NULL);
    printf(failures ? "%d failed\n" : "all passed\n", failures);
    return failures ? 1 : 0;
}
