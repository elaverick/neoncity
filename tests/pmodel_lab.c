/* The procedural modelling kit's lab (src/gen/pmodel*.c; the street vendor rework, NB1).
 *
 * Builds every library module at its three levels of detail and every part
 * (the hood straight and round a corner, a sheet wall, corrugated sheet, a
 * pipe run, a cable bundle, grates and grilles), and checks: the same input
 * gives the same mesh (twice over), closed modules are watertight and the
 * right way out, every vertex normal agrees with the faces using it, each
 * level keeps to its module's triangle budget, the library as a whole keeps
 * to NB0's 300,000 triangles over its levels, occlusion and wear are baked;
 * every material is drawn with an authored set (PM_MAT_SET, its file in
 * assets/materials/) or painted by the shader, and no one set covers over
 * 40% of a noodle bar's area (the plausible kit and the body's main
 * surfaces, NB3).
 * It prints a table (triangles, vertices, bytes, build time) per module and
 * level, then the noodle bar's body (NB4, src/gen/noodle_bar.c) in both its
 * forms at the slice's site and wider ones: the merged structure's triangles,
 * its instances, its far shell's, the time to build and bake it, the same
 * plan twice over, the budgets (the structure, the far shell's 500).
 *
 * With an output directory it also renders contact sheets, lit by a key
 * light with ray-traced shadows over an ambient term scaled by the baked
 * occlusion: each module or part a row, the columns LOD0, LOD1, LOD2, then
 * LOD0's occlusion and its wear alone; a faint 10 cm checker shows the
 * metre UVs.
 *
 *   pmodel_lab [out_dir] [--only NAME]   (NAME body: the noodle bar's bodies and lines; line: the lines) */
#include "pmodel.h"
#include "noodle_bar.h"
#include "pmodel_house.h"
#include "pmodel_retrofit.h"
#include "pmodel_region.h"
#include "hash.h"
#include "mathlib.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb_image_write.h"

static int g_fail = 0;
#define CHECK(c, ...) do { if (!(c)) { printf("FAIL: " __VA_ARGS__); printf("\n"); g_fail++; } } while (0)

static double now_ms(void) { return 1000.0 * (double)clock() / (double)CLOCKS_PER_SEC; }

/* --------------------------------------------------------------- parts --- */
enum { PART_HOOD = 0, PART_HOOD_CORNER, PART_SHEET_WALL, PART_CORRUGATED, PART_PIPE, PART_CABLES, PART_GRATE, PART_GRILLE_ROUND,
       PART_GRILLE_BARS, PART_BEVEL_BOXES, PART_COUNT };
static const char *PART_NAME[PART_COUNT] = { "hood", "hood_corner", "sheet_wall", "corrugated", "pipe_run", "cable_bundle", "grate", "grille_round",
                                             "grille_bars", "bevel_boxes" };

static void build_part(int id, Pm *pm);

/* Triangle areas of m by material, added to area[] times n. */
static void add_area(const PmMesh *m, double n, double area[PMAT_COUNT]) {
    for (uint32_t i = 0; i + 2 < m->ni; i += 3) {
        const PmVertex *a = &m->v[m->idx[i]], *b = &m->v[m->idx[i + 1]], *c = &m->v[m->idx[i + 2]];
        float e[3], f[3], x[3];
        for (int k = 0; k < 3; ++k) { e[k] = b->p[k] - a->p[k]; f[k] = c->p[k] - a->p[k]; }
        x[0] = e[1] * f[2] - e[2] * f[1]; x[1] = e[2] * f[0] - e[0] * f[2]; x[2] = e[0] * f[1] - e[1] * f[0];
        if (a->mat < PMAT_COUNT) area[a->mat] += n * 0.5 * sqrt((double)(x[0] * x[0] + x[1] * x[1] + x[2] * x[2]));
    }
}

/* The noodle bar's materials (NB3): each one's set exists, and no one set covers over 40% of the area of the
 * slice's bar: its body and its cooking line (NB5), modules and all. */
static void material_share(void) {
    double area[PMAT_COUNT] = { 0 };
    {
        /* the slice's bar (NB4, NB5): its body, its modules and its cooking line's, built in */
        NbPlan p;
        nb_plan(&p, 3.85f, 3.48f, 0.0f, 0x5EED01u, NB_STRAIGHT, VT_NOODLE, 0.5f);
        NbLine L;
        nb_line(&p, &L);
        PmMesh m = { 0 }, none = { 0 };
        PmInstances li = { 0 };
        Pm pm;
        pm_begin(&pm, &m, &li, PM_LOD0);
        nb_body(&pm, &p);
        pm_begin(&pm, &none, &li, PM_LOD0);
        nb_line_place(&pm, &p, &L);
        pm_instances_bake(&m, &li, PM_LOD0);
        add_area(&m, 1.0, area);
        pm_mesh_free(&m); pm_mesh_free(&none); pm_inst_free(&li);
    }
    double total = 0.0, set[PMAT_COUNT] = { 0 }, painted = 0.0;
    for (int i = 0; i < PMAT_COUNT; ++i) total += area[i];
    /* sets serving two materials count once: fold each onto the first material naming it */
    for (int i = 0; i < PMAT_COUNT; ++i) {
        if (!PM_MAT_SET[i]) { painted += area[i]; continue; }
        int first = i;
        for (int j = 0; j < i; ++j) if (PM_MAT_SET[j] && !strcmp(PM_MAT_SET[j], PM_MAT_SET[i])) { first = j; break; }
        set[first] += area[i];
    }
    const char *dirs[] = { "assets/materials", "../assets/materials", "build/assets/materials" };
    int dir = -1;
    for (int d = 0; d < 3 && dir < 0; ++d) {
        char path[512];
        snprintf(path, sizeof(path), "%s/%s.json", dirs[d], PM_MAT_SET[PMAT_RUST]);
        FILE *f = fopen(path, "rb");
        if (f) { fclose(f); dir = d; }
    }
    printf("\nmaterials (the slice's bar: its body and its cooking line, %.1f m2)\n", total);
    for (int i = 0; i < PMAT_COUNT; ++i) {
        if (!PM_MAT_SET[i]) continue;
        if (dir >= 0) {
            char path[512];
            snprintf(path, sizeof(path), "%s/%s.json", dirs[dir], PM_MAT_SET[i]);
            FILE *f = fopen(path, "rb");
            CHECK(f != NULL, "material %s names the set %s, but %s is missing", PM_MAT_NAME[i], PM_MAT_SET[i], path);
            if (f) fclose(f);
        }
        if (set[i] <= 0.0) continue;
        printf("  %-20s %6.2f m2 %5.1f%%\n", PM_MAT_SET[i], set[i], 100.0 * set[i] / total);
        CHECK(set[i] <= 0.4 * total, "the set %s covers %.0f%% of a noodle bar (at most 40%%)", PM_MAT_SET[i], 100.0 * set[i] / total);
    }
    printf("  %-20s %6.2f m2 %5.1f%%  (glass, glazes, printed faces, food)\n", "painted by the shader", painted, 100.0 * painted / total);
    if (dir < 0) printf("  (assets/materials not found from here: the sets' files not checked)\n");
}

static void build_part(int id, Pm *pm) {
    switch (id) {
    case PART_HOOD: { PmHood h; pm_hood_default(&h, 3.85f, 4.2f); pm_hood(pm, &h); break; }
    case PART_HOOD_CORNER: {
        PmHood h;
        pm_hood_default(&h, 3.0f, 3.2f);
        h.spine[0][0] = -2.6f; h.spine[0][1] = 0.0f;
        h.spine[1][0] = 0.0f;  h.spine[1][1] = 0.0f;
        h.spine[2][0] = 0.0f;  h.spine[2][1] = -2.2f;
        h.nspine = 3;
        pm_hood(pm, &h);
        break;
    }
    case PART_SHEET_WALL: pm_mat(pm, PMAT_RUST); pm_sheet_wall(pm, 3.0f, 2.3f, 1.2f, 0.0015f, 1); break;
    case PART_CORRUGATED: pm_mat(pm, PMAT_GALV); pm_corrugated(pm, 1.2f, 1.8f, 0.076f, 0.018f, 0.0008f); break;
    case PART_PIPE: {
        PmPath pa;
        pm_path_init(&pa, 8);
        pm_path_add(&pa, -0.6f, 0.0f, 0.06f, 0); pm_path_add(&pa, 0.2f, 0.0f, 0.06f, 0); pm_path_add(&pa, 0.2f, 0.9f, 0.06f, 0);
        pm_path_add(&pa, 0.2f, 0.9f, 0.4f, 0); pm_path_add(&pa, 0.7f, 0.9f, 0.4f, 0);
        pm_mat(pm, PMAT_COPPER);
        pm_pipe(pm, &pa, 0.011f, 0.05f, 3);
        PmPath pb;
        pm_path_init(&pb, 8);
        pm_path_add(&pb, -0.6f, 0.25f, 0.08f, 0); pm_path_add(&pb, 0.0f, 0.25f, 0.08f, 0); pm_path_add(&pb, 0.0f, 0.7f, 0.25f, 0);
        pm_mat(pm, PMAT_GALV);
        pm_pipe(pm, &pb, 0.03f, 0.12f, 7);
        /* a gauge and a valve on the copper line, saddle clips along it */
        pm_push(pm); pm_translate(pm, -0.3f, 0.011f, 0.06f); pm_place(pm, PMK_GAUGE); pm_pop(pm);
        pm_push(pm); pm_translate(pm, 0.2f, 0.5f, 0.06f); pm_rotate_z(pm, 0.5f * PI_F); pm_place(pm, PMK_VALVE_WHEEL); pm_pop(pm);
        for (int k = 0; k < 2; ++k) { pm_push(pm); pm_translate(pm, -0.5f + 0.35f * (float)k, -0.012f, 0.06f); pm_rotate_z(pm, PI_F); pm_rotate_y(pm, 0.5f * PI_F); pm_place(pm, PMK_SADDLE); pm_pop(pm); }
        pm_path_free(&pa); pm_path_free(&pb);
        break;
    }
    case PART_CABLES: {
        float a[3] = { -1.2f, 0.6f, 0 }, b[3] = { 1.2f, 0.5f, 0 };
        pm_cable_bundle(pm, a, b, 0.25f, 5, 0.008f, 7u);
        float c[3] = { -1.2f, 0.7f, 0.1f }, d[3] = { 1.2f, 0.75f, 0.1f };
        pm_cable(pm, c, d, 0.35f, 0.012f);
        break;
    }
    case PART_GRATE: pm_place(pm, PMK_GRATE); pm_push(pm); pm_translate(pm, 0, 0.0f, 0); pm_place(pm, PMK_BURNER); pm_pop(pm); break;
    case PART_GRILLE_ROUND: pm_mat(pm, PMAT_STEEL); pm_grille_round(pm, 0.18f, 0.003f, 7, 8); break;
    case PART_GRILLE_BARS: pm_mat(pm, PMAT_PAINTED); pm_grille_bars(pm, 0.6f, 0.4f, 0.006f, 0.03f); break;
    case PART_BEVEL_BOXES: {
        pm_mat(pm, PMAT_STAINLESS);
        float h[3] = { 0.2f, 0.1f, 0.15f };
        for (int k = 0; k < 4; ++k) {
            float c[3] = { -0.75f + 0.5f * (float)k, 0.1f, 0 };
            pm_bbox(pm, c, h, k == 0 ? 0.0f : 0.02f, k == 0 ? 1 : k == 1 ? 1 : k == 2 ? 3 : 6);
        }
        break;
    }
    default: break;
    }
}

/* ------------------------------------------------------------- render --- */
typedef struct Image { int w, h; unsigned char *p; } Image;
static Image image_new(int w, int h) {
    Image im = { w, h, (unsigned char *)malloc((size_t)w * h * 3) };
    for (int i = 0; i < w * h; ++i) { im.p[i * 3] = 22; im.p[i * 3 + 1] = 22; im.p[i * 3 + 2] = 28; }
    return im;
}
static float srgb_to_lin(float s) { return s <= 0.04045f ? s / 12.92f : powf((s + 0.055f) / 1.055f, 2.4f); }
static float lin_to_srgb(float l) { l = clampf(l, 0.0f, 1.0f); return l <= 0.0031308f ? l * 12.92f : 1.055f * powf(l, 1.0f / 2.4f) - 0.055f; }
static void hex_lin(uint32_t c, float o[3]) { for (int k = 0; k < 3; ++k) o[k] = srgb_to_lin((float)((c >> (16 - 8 * k)) & 255u) / 255.0f); }

static const uint32_t MAT_RGB[PMAT_COUNT] = {
    0x7A4A2E, 0x56605E, 0x9A9C9E, 0xB06A3C, 0x2E2C2A, 0x3F5A52, 0xD8D6CC, 0x1C1C1C, 0xE0DCCF, 0x6F8A86, 0xB89A4A, 0x7A5A3A,
    0x262A28, 0xE8E4DA, 0xC2A46A, 0xE2D8B0, 0x222222, 0x8A9092, 0x4A4C4E, 0xF0EEE6, 0xA02A20, 0xB07A3A, 0xE8D49A, 0xB8761C,
    0xF2EFE6, 0x9A1A0A, 0xE8A0A0, 0x5E4A40, 0x6A6E72, 0xA8AAAC,
    0xF4F8FF, 0xFF3060, 0x4080FF, 0xFFD090, 0xC04080,     /* NB6: tube, neon, flame, bulb, the far icon face */
    0x6A2E14, 0xE6DCC4, 0xC89050, 0xD49A30, 0x8A5A10, 0x4A2410, 0x3A7A20, 0xA02010, 0x1E1C1A, 0xFF7020, 0xFF6418,   /* SF1's food, grit, embers */
    0x7FA0A8, 0xFFC888,     /* SF2: glazing, the far window */
    0x8A9092,               /* SF4: the shutter */
    /* HM4, the houses' kit: trim, door, stone, brick, clay, hung tile, rainwater, lead, iron, plant, glass, timber,
     * plastic, the roof (slate here), cement */
    0xD6D0C2, 0x1F4A33, 0xB5A88C, 0x8C4A32, 0xA4542F, 0x9A4A30, 0x1E1F20, 0x6B7275, 0x1A1A1C, 0x3E6B2C, 0x2B3A40,
    0x2E241D, 0xEEEEEA, 0x464C55, 0x9A978F,
    /* HM5c1, the retrofit kit: galvanised steel, copper, tank plastic, solar cells, breeze blocks, flowers, LED, lamp glass */
    0x8E9496, 0xA8582C, 0x1C1C1E, 0x1A2440, 0xB8B2A2, 0xC0287A, 0xFFE2B0, 0xFFC27A,
    0x3E6B2C,               /* HMv: a vine's card */
    /* HM5b1a: aluminium, red paper, a lit lantern, hazard yellow, canvas (green here), frosted glass */
    0xA8ACB0, 0xB0201A, 0xFF4A28, 0xE0B020, 0x2E7A4A, 0xD8DCD8,
    0x8A6A50 };             /* HM5b1b: tin (rusting) */
/* The house vignettes' stand-ins for the shells' surfaces (a part number from LAB_STANDIN: drawn flat in these) */
#define LAB_STANDIN 250
static const uint32_t STANDIN_RGB[6] = { 0xC9BFA6, 0x7D8A80, 0x40454C, 0x8E3F2A, 0x7A4030, 0x5A5550 };   /* render, siding, slate, clay roof, brick, dark */
static float g_az = 0.65f, g_el = 0.42f;   /* the view (the vignettes turn it to the street) */

/* A 5 x 7 font: digits, letters, underscore, point. */
static const uint8_t *glyph(char c) {
    static const uint8_t G[40][7] = {
        { 0x0E, 0x11, 0x11, 0x1F, 0x11, 0x11, 0x11 }, { 0x1E, 0x11, 0x11, 0x1E, 0x11, 0x11, 0x1E }, { 0x0E, 0x11, 0x10, 0x10, 0x10, 0x11, 0x0E },
        { 0x1E, 0x11, 0x11, 0x11, 0x11, 0x11, 0x1E }, { 0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x1F }, { 0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x10 },
        { 0x0E, 0x11, 0x10, 0x17, 0x11, 0x11, 0x0F }, { 0x11, 0x11, 0x11, 0x1F, 0x11, 0x11, 0x11 }, { 0x0E, 0x04, 0x04, 0x04, 0x04, 0x04, 0x0E },
        { 0x07, 0x02, 0x02, 0x02, 0x02, 0x12, 0x0C }, { 0x11, 0x12, 0x14, 0x18, 0x14, 0x12, 0x11 }, { 0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x1F },
        { 0x11, 0x1B, 0x15, 0x15, 0x11, 0x11, 0x11 }, { 0x11, 0x11, 0x19, 0x15, 0x13, 0x11, 0x11 }, { 0x0E, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E },
        { 0x1E, 0x11, 0x11, 0x1E, 0x10, 0x10, 0x10 }, { 0x0E, 0x11, 0x11, 0x11, 0x15, 0x12, 0x0D }, { 0x1E, 0x11, 0x11, 0x1E, 0x14, 0x12, 0x11 },
        { 0x0F, 0x10, 0x10, 0x0E, 0x01, 0x01, 0x1E }, { 0x1F, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04 }, { 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E },
        { 0x11, 0x11, 0x11, 0x11, 0x11, 0x0A, 0x04 }, { 0x11, 0x11, 0x11, 0x15, 0x15, 0x15, 0x0A }, { 0x11, 0x11, 0x0A, 0x04, 0x0A, 0x11, 0x11 },
        { 0x11, 0x11, 0x11, 0x0A, 0x04, 0x04, 0x04 }, { 0x1F, 0x01, 0x02, 0x04, 0x08, 0x10, 0x1F },
        { 0x0E, 0x11, 0x13, 0x15, 0x19, 0x11, 0x0E }, { 0x04, 0x0C, 0x04, 0x04, 0x04, 0x04, 0x0E }, { 0x0E, 0x11, 0x01, 0x02, 0x04, 0x08, 0x1F },
        { 0x1F, 0x02, 0x04, 0x02, 0x01, 0x11, 0x0E }, { 0x02, 0x06, 0x0A, 0x12, 0x1F, 0x02, 0x02 }, { 0x1F, 0x10, 0x1E, 0x01, 0x01, 0x11, 0x0E },
        { 0x06, 0x08, 0x10, 0x1E, 0x11, 0x11, 0x0E }, { 0x1F, 0x01, 0x02, 0x04, 0x08, 0x08, 0x08 }, { 0x0E, 0x11, 0x11, 0x0E, 0x11, 0x11, 0x0E },
        { 0x0E, 0x11, 0x11, 0x0F, 0x01, 0x02, 0x0C }, { 0, 0, 0, 0, 0, 0, 0x1F }, { 0, 0, 0, 0, 0, 0x0C, 0x0C }, { 0, 0, 0, 0, 0, 0, 0 } };
    if (c >= 'a' && c <= 'z') return G[c - 'a'];
    if (c >= 'A' && c <= 'Z') return G[c - 'A'];
    if (c >= '0' && c <= '9') return G[26 + c - '0'];
    if (c == '_') return G[36];
    if (c == '.') return G[37];
    return G[38];
}
static void text(Image *im, int x, int y, const char *s, int scale) {
    for (; *s; ++s, x += 6 * scale) {
        const uint8_t *g = glyph(*s);
        for (int r = 0; r < 7; ++r)
            for (int c = 0; c < 5; ++c) {
                if (!(g[r] & (0x10 >> c))) continue;
                for (int dy = 0; dy < scale; ++dy)
                    for (int dx = 0; dx < scale; ++dx) {
                        int px = x + c * scale + dx, py = y + r * scale + dy;
                        if (px < 0 || py < 0 || px >= im->w || py >= im->h) continue;
                        unsigned char *p = &im->p[(py * im->w + px) * 3];
                        p[0] = 235; p[1] = 230; p[2] = 200;
                    }
            }
    }
}

enum { SHOW_LIT = 0, SHOW_OCC, SHOW_WEAR };

/* Renders mesh m into cell (cx, cy, cw, ch) of the image. */
static void render(Image *im, const PmMesh *m, int cx, int cy, int cw, int ch, int show) {
    if (!m->ni) return;
    const int SS = 2, W = cw * SS, H = ch * SS;
    float az = g_az, el = g_el;
    float ez[3] = { sinf(az) * cosf(el), sinf(el), cosf(az) * cosf(el) };   /* to the viewer */
    float ex[3] = { cosf(az), 0.0f, -sinf(az) };
    float ey[3] = { ez[1] * ex[2] - ez[2] * ex[1], ez[2] * ex[0] - ez[0] * ex[2], ez[0] * ex[1] - ez[1] * ex[0] };
    PmStats st;
    pm_stats(m, &st);
    float mnx = 1e30f, mxx = -1e30f, mny = 1e30f, mxy = -1e30f;
    for (int c = 0; c < 8; ++c) {
        float p[3] = { (c & 1) ? st.hi[0] : st.lo[0], (c & 2) ? st.hi[1] : st.lo[1], (c & 4) ? st.hi[2] : st.lo[2] };
        float x = p[0] * ex[0] + p[1] * ex[1] + p[2] * ex[2], y = p[0] * ey[0] + p[1] * ey[1] + p[2] * ey[2];
        mnx = minf(mnx, x); mxx = maxf(mxx, x); mny = minf(mny, y); mxy = maxf(mxy, y);
    }
    float scale = 0.84f * minf((float)W / maxf(mxx - mnx, 1e-4f), (float)H / maxf(mxy - mny, 1e-4f));
    float ox = 0.5f * (float)W - 0.5f * (mnx + mxx) * scale, oy = 0.5f * (float)H + 0.5f * (mny + mxy) * scale + 0.02f * (float)H;
    float *zb = (float *)malloc(sizeof(float) * (size_t)W * H);
    int32_t *tid = (int32_t *)malloc(sizeof(int32_t) * (size_t)W * H);
    float (*bw)[3] = (float (*)[3])malloc(sizeof(float) * 3 * (size_t)W * H);
    for (int i = 0; i < W * H; ++i) { zb[i] = -1e30f; tid[i] = -1; }
    for (uint32_t t = 0; t < m->ni / 3; ++t) {
        float sx[3], sy[3], sz[3];
        for (int k = 0; k < 3; ++k) {
            const float *p = m->v[m->idx[t * 3 + k]].p;
            sx[k] = ox + (p[0] * ex[0] + p[1] * ex[1] + p[2] * ex[2]) * scale;
            sy[k] = oy - (p[0] * ey[0] + p[1] * ey[1] + p[2] * ey[2]) * scale;
            sz[k] = p[0] * ez[0] + p[1] * ez[1] + p[2] * ez[2];
        }
        float d = (sx[1] - sx[0]) * (sy[2] - sy[0]) - (sx[2] - sx[0]) * (sy[1] - sy[0]);
        if (fabsf(d) < 1e-9f) continue;
        int x0 = (int)floorf(minf(sx[0], minf(sx[1], sx[2]))), x1 = (int)ceilf(maxf(sx[0], maxf(sx[1], sx[2])));
        int y0 = (int)floorf(minf(sy[0], minf(sy[1], sy[2]))), y1 = (int)ceilf(maxf(sy[0], maxf(sy[1], sy[2])));
        if (x0 < 0) x0 = 0;
        if (y0 < 0) y0 = 0;
        if (x1 > W - 1) x1 = W - 1;
        if (y1 > H - 1) y1 = H - 1;
        for (int y = y0; y <= y1; ++y)
            for (int x = x0; x <= x1; ++x) {
                float px = (float)x + 0.5f, py = (float)y + 0.5f;
                float w1 = ((px - sx[0]) * (sy[2] - sy[0]) - (sx[2] - sx[0]) * (py - sy[0])) / d;
                float w2 = ((sx[1] - sx[0]) * (py - sy[0]) - (px - sx[0]) * (sy[1] - sy[0])) / d;
                float w0 = 1.0f - w1 - w2;
                if (w0 < 0 || w1 < 0 || w2 < 0) continue;
                float z = w0 * sz[0] + w1 * sz[1] + w2 * sz[2];
                int i = y * W + x;
                if (z <= zb[i]) continue;
                zb[i] = z; tid[i] = (int32_t)t; bw[i][0] = w0; bw[i][1] = w1; bw[i][2] = w2;
            }
    }
    PmBvh *bvh = show == SHOW_LIT ? pm_bvh_build(m) : NULL;
    float L[3] = { 0.55f, 0.75f, 0.38f };
    float ll = sqrtf(L[0] * L[0] + L[1] * L[1] + L[2] * L[2]);
    for (int k = 0; k < 3; ++k) L[k] /= ll;
    float diag = sqrtf((st.hi[0] - st.lo[0]) * (st.hi[0] - st.lo[0]) + (st.hi[1] - st.lo[1]) * (st.hi[1] - st.lo[1]) + (st.hi[2] - st.lo[2]) * (st.hi[2] - st.lo[2]));
    float ground = st.lo[1];
    for (int y = 0; y < ch; ++y)
        for (int x = 0; x < cw; ++x) {
            float acc[3] = { 0, 0, 0 };
            for (int sy2 = 0; sy2 < SS; ++sy2)
                for (int sx2 = 0; sx2 < SS; ++sx2) {
                    int i = (y * SS + sy2) * W + x * SS + sx2;
                    float col[3];
                    if (tid[i] < 0) {
                        /* the ground under it, catching its shadow */
                        float a = ((float)(x * SS + sx2) + 0.5f - ox) / scale, b = (oy - ((float)(y * SS + sy2) + 0.5f)) / scale;
                        float q[3] = { a * ex[0] + b * ey[0], a * ex[1] + b * ey[1], a * ex[2] + b * ey[2] };
                        float t = (q[1] - ground) / ez[1];
                        float P[3] = { q[0] - t * ez[0], ground, q[2] - t * ez[2] };
                        float cxz = 0.5f * (st.lo[0] + st.hi[0]), czz = 0.5f * (st.lo[2] + st.hi[2]);
                        float r = sqrtf((P[0] - cxz) * (P[0] - cxz) + (P[2] - czz) * (P[2] - czz));
                        float g = 0.055f * clampf(1.4f - r / maxf(diag, 1e-3f), 0.0f, 1.0f);
                        if (show == SHOW_LIT && g > 0.0f) {
                            float o2[3] = { P[0], P[1] + 1e-4f, P[2] };
                            if (pm_bvh_ray(bvh, o2, L, 0.0f, 1e3f) > 0.0f) g *= 0.45f;
                        }
                        col[0] = 0.0085f + g; col[1] = 0.0085f + g; col[2] = 0.011f + g;
                    } else {
                        const uint32_t *ix = &m->idx[tid[i] * 3];
                        const PmVertex *v0 = &m->v[ix[0]], *v1 = &m->v[ix[1]], *v2 = &m->v[ix[2]];
                        float n[3], P[3], uv[2], occ, wear;
                        for (int k = 0; k < 3; ++k) {
                            n[k] = bw[i][0] * v0->n[k] + bw[i][1] * v1->n[k] + bw[i][2] * v2->n[k];
                            P[k] = bw[i][0] * v0->p[k] + bw[i][1] * v1->p[k] + bw[i][2] * v2->p[k];
                        }
                        float nl = sqrtf(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
                        for (int k = 0; k < 3; ++k) n[k] /= maxf(nl, 1e-9f);
                        for (int k = 0; k < 2; ++k) uv[k] = bw[i][0] * v0->uv[k] + bw[i][1] * v1->uv[k] + bw[i][2] * v2->uv[k];
                        occ = (bw[i][0] * v0->occ + bw[i][1] * v1->occ + bw[i][2] * v2->occ) / 255.0f;
                        wear = (bw[i][0] * v0->wear + bw[i][1] * v1->wear + bw[i][2] * v2->wear) / 255.0f;
                        if (show == SHOW_OCC) { float o = 0.02f + 0.75f * occ * occ; col[0] = col[1] = col[2] = o; }
                        else if (show == SHOW_WEAR) {
                            float w = (wear - 0.5f) * 2.0f;
                            col[0] = w > 0 ? 0.08f + 0.9f * w : 0.08f; col[1] = 0.08f + 0.02f * fabsf(w); col[2] = w < 0 ? 0.08f - 0.9f * w : 0.08f;
                            if (fabsf(w) < 0.04f) col[0] = col[1] = col[2] = 0.08f;
                        } else {
                            float base[3];
                            hex_lin(MAT_RGB[v0->mat < PMAT_COUNT ? v0->mat : 0], base);
                            if (v0->part >= LAB_STANDIN && v0->part < LAB_STANDIN + 6) hex_lin(STANDIN_RGB[v0->part - LAB_STANDIN], base);
                            /* per-part variation and the 10 cm checker */
                            float pv = v0->part >= LAB_STANDIN ? 1.0f : 0.9f + 0.2f * hash_float(hash_u32(v0->part * 7919u + 13u));
                            int chk = ((int)floorf(uv[0] / 0.1f) + (int)floorf(uv[1] / 0.1f)) & 1;
                            float k = pv * (chk ? 1.06f : 0.94f);
                            float w = (wear - 0.5f) * 2.0f;
                            k *= w > 0 ? 1.0f + 0.35f * w : 1.0f + 0.35f * w;
                            float ndl = maxf(0.0f, n[0] * L[0] + n[1] * L[1] + n[2] * L[2]);
                            if (ndl > 0.0f) {
                                float o2[3] = { P[0] + n[0] * 2e-4f, P[1] + n[1] * 2e-4f, P[2] + n[2] * 2e-4f };
                                if (pm_bvh_ray(bvh, o2, L, 0.0f, 1e3f) > 0.0f) ndl = 0.0f;
                            }
                            float sky = 0.28f * occ * (0.6f + 0.4f * n[1]);
                            /* a little specular for the metals, to read their shape */
                            float h[3] = { L[0] + ez[0], L[1] + ez[1], L[2] + ez[2] }, hl = sqrtf(h[0] * h[0] + h[1] * h[1] + h[2] * h[2]);
                            float sp = ndl > 0.0f ? powf(maxf(0.0f, (n[0] * h[0] + n[1] * h[1] + n[2] * h[2]) / hl), 40.0f) * 0.25f : 0.0f;
                            for (int c = 0; c < 3; ++c) col[c] = base[c] * k * (1.1f * ndl + sky) + sp;
                        }
                    }
                    for (int c = 0; c < 3; ++c) acc[c] += col[c];
                }
            unsigned char *p = &im->p[((cy + y) * im->w + cx + x) * 3];
            for (int c = 0; c < 3; ++c) p[c] = (unsigned char)(lin_to_srgb(acc[c] / (float)(SS * SS)) * 255.0f + 0.5f);
        }
    pm_bvh_free(bvh);
    free(zb); free(tid); free(bw);
}

/* ------------------------------------------------------- the bar's body --- */
#define NB_STRUCT_BUDGET 17500   /* the merged structure at its one (near) level; NB0 guessed 6,000; NB6 +1,200
                                  * for the bench's and counter's fine top sheets (contact darkening) */
#define NB_FAR_BUDGET    500

static void body_section(const char *out) {
    static const struct { const char *name; float w, d, ceil; int form, side, host; uint32_t seed; float recess; int site; } B[] = {
        { "straight (slice)", 3.85f, 3.48f, 0.0f, NB_STRAIGHT, 0, 1, 0x5EED01u },
        { "straight wide", 5.2f, 3.3f, 0.0f, NB_STRAIGHT, 0, 1, 0x5EED04u },
        { "corner right", 4.4f, 3.6f, 0.0f, NB_CORNER, 1, 1, 0x5EED02u },
        { "corner left", 4.0f, 3.4f, 0.0f, NB_CORNER, -1, 1, 0x5EED03u },
        /* SF2's forms */
        { "stall compact", 2.4f, 2.5f, 0.0f, NB_STRAIGHT, 0, 1, 0x5EED05u },
        { "stall free", 3.4f, 3.1f, 0.0f, NB_STRAIGHT, 0, 0, 0x5EED06u },
        { "hatch kerb", 2.3f, 1.8f, 0.0f, NB_HATCH, 0, 0, 0x5EED07u },
        { "hatch wide", 3.2f, 2.6f, 0.0f, NB_HATCH, 0, 1, 0x5EED08u },
        { "arcade low", 3.2f, 3.0f, 2.9f, NB_ARCADE, 0, 1, 0x5EED09u },
        { "arcade vault", 3.6f, 3.3f, 3.8f, NB_ARCADE, 0, 1, 0x5EED0Au },
        { "tiered lantern", 4.6f, 3.9f, 0.0f, NB_TIERED, 0, 0, 0x5EED0Bu },
        { "tiered plant", 4.6f, 3.9f, 0.0f, NB_TIERED, 0, 0, 0x5EED0Bu },
        { "tiered both", 4.6f, 3.9f, 0.0f, NB_TIERED, 0, 0, 0x5EED0Bu },
        /* SF3's sites: a shop bay's stall (stools; a standing counter), the deep shop unit (the arcade counter at
         * the back of its room; with an awning), the inset corner unit in a building's corner shop (a whole bay; a
         * short one under a high head) */
        { "shop bay", 5.5f, 3.9f, 3.6f, NB_STRAIGHT, 0, 1, 0x5EED0Cu, 2.45f, 0 },
        { "shop standing", 5.5f, 2.95f, 4.4f, NB_STRAIGHT, 0, 1, 0x5EED0Du, 2.45f, 0 },
        { "shop deep", 5.5f, 5.8f, 3.4f, NB_ARCADE, 0, 1, 0x5EED0Eu, 5.2f, NB_SITE_DEEP },
        { "shop deep awning", 5.5f, 6.5f, 4.3f, NB_ARCADE, 0, 1, 0x5EED0Fu, 5.5f, NB_SITE_DEEP },
        { "corner inset", 5.8f, 3.6f, 3.6f, NB_CORNER, 1, 1, 0x5EED10u, 3.55f, NB_SITE_CORNER_POS },
        { "corner inset short", 4.2f, 3.4f, 4.6f, NB_CORNER, -1, 1, 0x5EED11u, 3.35f, NB_SITE_CORNER_NEG } };
    const int nb = (int)(sizeof(B) / sizeof(B[0]));
    const int BW = 620, BH = 460;
    Image im = { 0, 0, NULL };
    if (out) im = image_new(3 * BW, nb * BH);
    printf("\n%-18s %7s %6s %8s %5s %8s %6s %6s %6s  %s\n", "body", "struct", "inst", "drawn", "far", "KB", "build", "bake", "far ms", "checks");
    for (int b = 0; b < nb; ++b) {
        NbPlan p;
        uint32_t seed = B[b].seed;
        int fits = 0;
        /* SF2: the tiered kiosk's upper tier in each of its kinds */
        nb_force_upper(strstr(B[b].name, "lantern") ? NB_UPPER_LANTERN : strstr(B[b].name, "plant") ? NB_UPPER_PLANT :
                       strstr(B[b].name, "both") ? NB_UPPER_BOTH : -1);
        for (int t = 0; t < 64; ++t, seed += 7919u) {   /* a seed whose plan turns the corner the way asked */
            fits = nb_plan_site(&p, B[b].w, B[b].d, B[b].ceil, seed, B[b].form, VT_NOODLE, 0.5f, B[b].host | B[b].site, B[b].recess);
            if (!B[b].side || p.side == B[b].side) break;
        }
        CHECK(fits, "body %s: the plan doesn't fit its %.2f x %.2f m site", B[b].name, B[b].w, B[b].d);
        CHECK(p.form == B[b].form, "body %s: the plan's form is %d, asked %d", B[b].name, p.form, B[b].form);
        PmMesh m = { 0 }, m2 = { 0 }, f = { 0 }, line = { 0 };
        PmInstances li = { 0 }, li2 = { 0 }, ll = { 0 };
        Pm pm;
        double t0 = now_ms();
        pm_begin(&pm, &m, &li, PM_LOD0);
        nb_body(&pm, &p);
        double tb = now_ms() - t0;
        t0 = now_ms();
        PmMesh oc = { 0 };
        nb_line_occluders(&p, &oc);   /* the line darkens the bench and counter round it (NB6) */
        pm_bake_with(&m, &oc, NB_BAKE_RAYS, NB_BAKE_REACH);
        double tk = now_ms() - t0;
        PmStats s, s2;
        pm_stats(&m, &s);
        NbPlan q;
        nb_plan_site(&q, B[b].w, B[b].d, B[b].ceil, seed, B[b].form, VT_NOODLE, 0.5f, B[b].host | B[b].site, B[b].recess);
        pm_begin(&pm, &m2, &li2, PM_LOD0);
        nb_body(&pm, &q);
        nb_line_occluders(&q, &oc);
        pm_bake_with(&m2, &oc, NB_BAKE_RAYS, NB_BAKE_REACH);
        pm_mesh_free(&oc);
        pm_stats(&m2, &s2);
        if (b == 0) {
            int bym[PMAT_COUNT] = { 0 };
            for (uint32_t i = 0; i + 2 < m.ni; i += 3) bym[m.v[m.idx[i]].mat]++;
            for (uint32_t i = 0; i < m.nv; ++i)
                if (m.v[i].p[2] < -0.005f) { printf("  behind the wall: %s part %d at (%.3f, %.3f, %.3f)\n", PM_MAT_NAME[m.v[i].mat], m.v[i].part, m.v[i].p[0], m.v[i].p[1], m.v[i].p[2]); break; }
            printf("  the slice's structure by material:");
            for (int k = 0; k < PMAT_COUNT; ++k) if (bym[k]) printf(" %s %d", PM_MAT_NAME[k], bym[k]);
            printf("\n");
        }
        CHECK(s.hash == s2.hash && li.n == li2.n, "body %s: not deterministic", B[b].name);
        {   /* SF2: the body at the coarser levels (what a lane of bodies would cost the pool) */
            PmMesh m1 = { 0 };
            int lt[2];
            for (int l = 0; l < 2; ++l) {
                m1.nv = m1.ni = 0;
                pm_begin(&pm, &m1, &li2, l ? PM_LOD2 : PM_LOD1);
                li2.n = 0;
                nb_body(&pm, &p);
                lt[l] = (int)(m1.ni / 3);
            }
            pm_mesh_free(&m1);
            li2.n = 0;
            printf("  %s: body at LOD1 %d, LOD2 %d triangles\n", B[b].name, lt[0], lt[1]);
        }
        CHECK(s.bad_normals == 0, "body %s: %d vertices whose normals disagree with their faces", B[b].name, s.bad_normals);
        /* SF2: the tiered kiosk (three counters, an upper tier) has a budget of its own */
        const int sbud = B[b].form == NB_TIERED ? 24000 : B[b].recess > 0.0f ? 22000 : NB_STRUCT_BUDGET,   /* SF3: the widest, its jambs to the head */ fbud = B[b].form == NB_TIERED ? 700 : B[b].site & (NB_SITE_CORNER_POS | NB_SITE_CORNER_NEG) ? 600 : NB_FAR_BUDGET;   /* (SF3: the inset unit's two panels, eight stools) */
        CHECK(s.tris <= sbud, "body %s: %d structure triangles, over %d", B[b].name, s.tris, sbud);
        t0 = now_ms();
        pm_begin(&pm, &f, NULL, PM_LOD2);
        nb_shell(&pm, &p);
        pm_bake(&f, NB_BAKE_RAYS, pm_reach(&f));
        double tf = now_ms() - t0;
        PmStats sf;
        pm_stats(&f, &sf);
        CHECK(sf.tris <= fbud, "body %s: far shell %d triangles, over %d", B[b].name, sf.tris, fbud);
        CHECK(sf.bad_normals == 0, "body %s: far shell: %d vertices whose normals disagree with their faces", B[b].name, sf.bad_normals);
        /* inside the site, under the duct's cap */
        CHECK(s.lo[0] > -0.5f * B[b].w - 0.01f && s.hi[0] < 0.5f * B[b].w + 0.01f && s.lo[2] > -0.01f && s.hi[2] < B[b].d + 0.25f,
              "body %s: reaches x %.2f..%.2f z %.2f..%.2f on a %.2f x %.2f m site", B[b].name, s.lo[0], s.hi[0], s.lo[2], s.hi[2], B[b].w, B[b].d);
        CHECK(B[b].ceil <= 0.0f || s.hi[1] <= B[b].ceil + 0.002f, "body %s: reaches %.2f m, over its ceiling at %.2f", B[b].name, s.hi[1], B[b].ceil);
        {   /* SF2: the line's rules hold in every form */
            NbLine Lc;
            nb_line(&p, &Lc);
            char err[512];
            const int bad = nb_line_check(&p, &Lc, err, sizeof(err));
            CHECK(bad == 0, "body %s: the line breaks %d rules: %s", B[b].name, bad, err);
        }
        /* the drawn bar: the structure, its modules and the cooking line's built in */
        NbLine L;
        nb_line(&p, &L);
        pm_begin(&pm, &line, &ll, PM_LOD0);
        nb_line_place(&pm, &p, &L);
        uint32_t ninst = li.n;
        pm_instances_bake(&m, &li, PM_LOD0);
        pm_instances_bake(&m, &ll, PM_LOD0);
        PmStats sd;
        pm_stats(&m, &sd);
        printf("%-18s %7d %6u %8d %5d %8.0f %6.1f %6.1f %6.1f  %s %s, %.2f x %.2f, %d stools, %d tubes, %d icons, open %d\n",
               B[b].name, s.tris, ninst, sd.tris, sf.tris, (double)(s.tris * 3 * 40) / 1024.0, tb, tk, tf,
               nb_form_name(p.form), p.side > 0 ? "+x" : "-x", B[b].w, B[b].d, p.nstool, p.ntube, p.nicon, s.open_edges);
        if (out) {
            render(&im, &m, 0, b * BH, BW, BH, SHOW_LIT);
            render(&im, &f, BW, b * BH, BW, BH, SHOW_LIT);
            render(&im, &m, 2 * BW, b * BH, BW, BH, SHOW_OCC);
            text(&im, 8, b * BH + 8, B[b].name, 2);
            text(&im, BW + 8, b * BH + 8, "far shell", 2);
            text(&im, 2 * BW + 8, b * BH + 8, "occlusion", 2);
        }
        pm_mesh_free(&m); pm_mesh_free(&m2); pm_mesh_free(&f); pm_mesh_free(&line);
        pm_inst_free(&li); pm_inst_free(&li2); pm_inst_free(&ll);
    }
    printf("(struct: merged triangles, near; KB: in the pool at 40 B a vertex, unindexed)\n");
    if (out) {
        char path[512];
        snprintf(path, sizeof(path), "%s/pmodel_body.png", out);
        stbi_write_png(path, im.w, im.h, 3, im.p, im.w * 3);
        free(im.p);
    }
}

/* The kitchen of a bar's mesh m, cut away (the hood, the counter and the street taken off), into im's tile. */
static void cutaway(Image *im, const PmMesh *mm, const NbPlan *pp, int x, int y, int w, int h) {
    const PmMesh m = *mm;
    const NbPlan p = *pp;
    PmMesh cut = { 0 };
    /* keep the kitchen: under 2.5 m, behind the counter's back, inside the side walls (the near one, +x,
     * taken off to see the bottles' end); its vertices compacted so the view fits it */
    cut.v = (PmVertex *)malloc(sizeof(PmVertex) * m.nv);
    cut.shell = (uint16_t *)malloc(sizeof(uint16_t) * m.nv);
    cut.idx = (uint32_t *)malloc(sizeof(uint32_t) * m.ni);
    uint32_t *remap = (uint32_t *)malloc(sizeof(uint32_t) * m.nv);
    for (uint32_t i = 0; i < m.nv; ++i) remap[i] = UINT32_MAX;
    for (uint32_t i = 0; i + 2 < m.ni; i += 3) {
        float c[3] = { 0, 0, 0 };
        for (int k = 0; k < 3; ++k) for (int a = 0; a < 3; ++a) c[a] += m.v[m.idx[i + k]].p[a] / 3.0f;
        if (c[1] > 2.5f || c[2] > p.kz1 - 0.02f || c[0] < p.x0 + 0.003f || c[0] > p.kx1 + 0.02f) continue;
        for (int k = 0; k < 3; ++k) {
        uint32_t v = m.idx[i + k];
        if (remap[v] == UINT32_MAX) { remap[v] = cut.nv; cut.shell[cut.nv] = m.shell[v]; cut.v[cut.nv++] = m.v[v]; }
        cut.idx[cut.ni++] = remap[v];
        }
    }
    free(remap);
    render(im, &cut, x, y, w, h, SHOW_LIT);
    free(cut.idx); free(cut.v); free(cut.shell);
}

static const char *const TRADE_NAME[VT_COUNT] = { "noodles", "soup", "dumplings", "skewers", "kebab", "burgers", "fried",
                                                  "curry", "tacos", "crepes", "roast", "drinks" };

/* --------------------------------------------------- the cooking line --- */
/* NB5: the line's rules over a sweep of sites and seeds in both forms (nb_line_check), its determinism, the
 * second burner's mix; cutaway renders of four kitchens (the hood, the counter and the street taken off). */
static void line_section(const char *out) {
    static const float WS[] = { 3.2f, 3.5f, 3.85f, 4.2f, 4.6f, 5.2f }, DS[] = { 3.0f, 3.3f, 3.48f, 3.8f };
    int lines = 0, failing = 0, shown = 0, kinds[NB_POT_KINDS] = { 0 }, items = 0, fans = 0, bms = 0, steams = 0, trades[VT_COUNT] = { 0 }, mids = 0, aframes = 0;
    double t0 = now_ms();
    for (size_t wi = 0; wi < sizeof(WS) / sizeof(WS[0]); ++wi)
        for (size_t di = 0; di < sizeof(DS) / sizeof(DS[0]); ++di)
            for (int form = 0; form < NB_FORMS; ++form)
                for (uint32_t k = 0; k < 40; ++k) {
                    NbPlan p;
                    const uint32_t seed = hash_combine(0x11E5u, (uint32_t)(wi * 1000 + di * 100 + (size_t)form * 50) + k);
                    /* SF1: every trade, every clutter */
                    const int trade = (int)(k % VT_COUNT);
                    if (!nb_plan(&p, WS[wi], DS[di], 0.0f, seed, form, trade, (float)((k * 37u) % 100u) / 100.0f)) continue;
                    trades[trade]++; mids += p.rangeMid; aframes += p.aframeOn;
                    if (p.aframeOn) {   /* SF2: the A-frame clear of the stools, posts and counters (nb_solids) */
                        float sb[NB_SOLIDS_MAX][4];
                        NbPlan q = p;
                        q.aframeOn = 0;
                        const int ns = nb_solids(&q, sb, NB_SOLIDS_MAX);
                        const float ca = fabsf(cosf(p.aframe[2])), sa = fabsf(sinf(p.aframe[2]));
                        const float hx = 0.32f * ca + 0.22f * sa, hz = 0.32f * sa + 0.22f * ca;
                        for (int i = 0; i < ns; ++i)
                            CHECK(!(p.aframe[0] + hx > sb[i][0] && p.aframe[0] - hx < sb[i][2] && p.aframe[1] + hz > sb[i][1] && p.aframe[1] - hz < sb[i][3]),
                                  "line %.2f x %.2f seed %08x: the A-frame meets solid %d", WS[wi], DS[di], seed, i);
                    }
                    NbLine L, L2;
                    nb_line(&p, &L);
                    nb_line(&p, &L2);
                    CHECK(!memcmp(&L, &L2, sizeof(L)), "line %.2f x %.2f seed %08x: not deterministic", WS[wi], DS[di], seed);
                    char err[2048];
                    const int bad = nb_line_check(&p, &L, err, sizeof(err));
                    lines++; items += L.n; kinds[L.kind]++; fans += L.fan[1] > 0.0f; bms += L.bmPans > 0;
                    /* NB7: its steam's paths stay under the extractor and the hood, out past the lip, lit */
                    NbSteam st[NB_STEAMS_MAX];
                    const float ceil = (k & 3u) == 3u ? 3.4f : 0.0f;
                    const int nst = nb_steam(&p, &L, ceil, st, NB_STEAMS_MAX);
                    steams += nst;
                    CHECK(nst >= 2, "line %.2f x %.2f seed %08x: %d plumes", WS[wi], DS[di], seed, nst);
                    for (int i = 0; i < nst; ++i) {
                        const NbSteam *e = &st[i];
                        for (int c = 0; c < 9; ++c)
                            CHECK(e->light[c / 3][c % 3] >= 0.0f && e->light[c / 3][c % 3] < 200.0f, "line seed %08x: steam %d's light %g", seed, i, e->light[c / 3][c % 3]);
                        CHECK(e->rise > 0.0f || ceil > 0.0f, "line seed %08x: steam %d rises %g", seed, i, e->rise);
                        for (int q = 1; q < e->nknot; ++q) {
                            const float y = e->pos[1] + e->knot[q][1], z = e->pos[2] + e->knot[q][0];
                            CHECK(z > p.lip || y < nb_ceil(&p, e->pos[0], z) - 0.02f,
                                  "line %.2f x %.2f seed %08x: steam %d's knot %d (%.2f m up at z %.2f) through the hood", WS[wi], DS[di], seed, i, q, y, z);
                            CHECK(q != 1 || y < 1.97f, "line seed %08x: steam %d over the extractor's baffles", seed, i);
                            CHECK(e->knot[q][0] >= e->knot[q - 1][0] - 1e-4f, "line seed %08x: steam %d runs back in", seed, i);
                            if (e->knot[q][2] > 0.0f) CHECK(e->knot[q][1] < e->knot[q][2], "line seed %08x: steam %d's knot %d over its ceiling", seed, i, q);
                        }
                        const float g0 = nb_grime(&p, &L, st, nst, e->pos, NULL), g1 = nb_grime(&p, &L, st, nst, e->pos, NULL);
                        CHECK(g0 == g1 && g0 >= -1.0f && g0 <= 1.0f, "line seed %08x: grime %g %g", seed, g0, g1);
                    }
                    if (bad) {
                        failing++;
                        if (shown < 24) { printf("  line %.2f x %.2f %s seed %08x (%s, %s): %d broken\n%s", WS[wi], DS[di], p.form ? "corner" : "straight", seed, TRADE_NAME[trade], L.kind == NB_POT_WOK ? "wok" : L.kind == NB_POT_STEAMER ? "steamer" : L.kind == NB_POT_SAUCEPAN ? "saucepan" : "noodles", bad, err); shown++; }
                    }
                }
    printf("\nthe cooking line: %d lines over the sweep (%.1f ms), %d break a rule; %.1f items a line; second burner: noodles %d, wok %d, steamer %d, saucepan %d; a bain-marie in %d, a fan in %d; %d plumes\n",
           lines, now_ms() - t0, failing, lines ? (double)items / lines : 0.0, kinds[0], kinds[1], kinds[2], kinds[3], bms, fans, steams);
    printf("  the range along the bench in %d, an A-frame out at %d\n", mids, aframes);
    printf("  by trade:");
    for (int t = 0; t < VT_COUNT; ++t) printf(" %s %d", TRADE_NAME[t], trades[t]);
    printf("\n");
    CHECK(failing == 0, "%d of %d cooking lines break a rule", failing, lines);
    if (!out) return;
    /* cutaways of the body_section's four bars */
    static const struct { float w, d; int form, side; uint32_t seed; } B[] = {
        { 3.85f, 3.48f, NB_STRAIGHT, 0, 0x5EED01u }, { 5.2f, 3.3f, NB_STRAIGHT, 0, 0x5EED04u },
        { 4.4f, 3.6f, NB_CORNER, 1, 0x5EED02u }, { 4.0f, 3.4f, NB_CORNER, -1, 0x5EED03u } };
    const int CWL = 900, CHL = 640;
    Image im = image_new(2 * CWL, 2 * CHL);
    for (int b = 0; b < 4; ++b) {
        NbPlan p;
        uint32_t seed = B[b].seed;
        for (int t = 0; t < 64; ++t, seed += 7919u) {
            nb_plan(&p, B[b].w, B[b].d, 0.0f, seed, B[b].form, VT_NOODLE, 0.5f);
            if (!B[b].side || p.side == B[b].side) break;
        }
        NbLine L;
        nb_line(&p, &L);
        PmMesh m = { 0 }, none = { 0 };
        PmInstances li = { 0 };
        Pm pm;
        pm_begin(&pm, &m, &li, PM_LOD0);
        nb_body(&pm, &p);
        pm_begin(&pm, &none, &li, PM_LOD0);
        nb_line_place(&pm, &p, &L);
        pm_instances_bake(&m, &li, PM_LOD0);
        cutaway(&im, &m, &p, (b & 1) * CWL, (b >> 1) * CHL, CWL, CHL);
        static const char *const KIND[NB_POT_KINDS] = { "noodles", "wok", "steamer", "saucepan" };
        char label[96];
        snprintf(label, sizeof(label), "%s %.2fx%.2f %s %d pans", p.form ? "corner" : "straight", B[b].w, B[b].d, KIND[L.kind], L.bmPans);
        text(&im, (b & 1) * CWL + 8, (b >> 1) * CHL + 8, label, 2);
        pm_mesh_free(&m); pm_mesh_free(&none); pm_inst_free(&li);
    }
    char path[512];
    snprintf(path, sizeof(path), "%s/pmodel_line.png", out);
    stbi_write_png(path, im.w, im.h, 3, im.p, im.w * 3);
    free(im.p);
    /* SF1: the slice's bar in every trade */
    Image tr = image_new(4 * CWL, 3 * CHL);
    for (int t = 0; t < VT_COUNT; ++t) {
        NbPlan p;
        nb_plan(&p, 3.85f, 3.48f, 0.0f, 0x5EED01u, NB_STRAIGHT, t, 0.3f);
        NbLine L;
        nb_line(&p, &L);
        PmMesh m = { 0 }, none = { 0 };
        PmInstances li = { 0 };
        Pm pm;
        pm_begin(&pm, &m, &li, PM_LOD0);
        nb_body(&pm, &p);
        pm_begin(&pm, &none, &li, PM_LOD0);
        nb_line_place(&pm, &p, &L);
        pm_instances_bake(&m, &li, PM_LOD0);
        cutaway(&tr, &m, &p, (t & 3) * CWL, (t >> 2) * CHL, CWL, CHL);
        char label[96];
        snprintf(label, sizeof(label), "%s %d items", TRADE_NAME[t], L.n);
        text(&tr, (t & 3) * CWL + 8, (t >> 2) * CHL + 8, label, 2);
        pm_mesh_free(&m); pm_mesh_free(&none); pm_inst_free(&li);
    }
    snprintf(path, sizeof(path), "%s/pmodel_trades.png", out);
    stbi_write_png(path, tr.w, tr.h, 3, tr.p, tr.w * 3);
    free(tr.p);
}

/* ----------------------------------------------------------------- main --- */
#define CW 300
#define CH 240
#define ROWS_PER_SHEET 8

static void sheet_row(Image *im, int row, const char *name, PmMesh lods[PM_LODS]) {
    int y = row * CH;
    for (int l = 0; l < PM_LODS; ++l) render(im, &lods[l], l * CW, y, CW, CH, SHOW_LIT);
    render(im, &lods[0], 3 * CW, y, CW, CH, SHOW_OCC);
    render(im, &lods[0], 4 * CW, y, CW, CH, SHOW_WEAR);
    text(im, 6, y + 6, name, 2);
    PmStats st;
    pm_stats(&lods[0], &st);
    char buf[64];
    snprintf(buf, sizeof(buf), "%.2fm", maxf(st.hi[0] - st.lo[0], maxf(st.hi[1] - st.lo[1], st.hi[2] - st.lo[2])));
    text(im, 6, y + 24, buf, 1);
    for (int l = 0; l < PM_LODS; ++l) {
        snprintf(buf, sizeof(buf), "l%d %d", l, (int)(lods[l].ni / 3));
        text(im, l * CW + 6, y + CH - 14, buf, 1);
    }
    text(im, 3 * CW + 6, y + CH - 14, "occlusion", 1);
    text(im, 4 * CW + 6, y + CH - 14, "wear", 1);
}

/* ------------------------------------------------ the houses' kit (HM4) --- */
/* Vignettes: the kit's assemblies (pmodel_house.h) dressing stand-ins for the house shells (walls with their
 * openings, roofs, stacks, drawn flat in LAB_STANDIN colours), each the street side of a style, so the board
 * shows what the kit adds to a house. Each is built twice: its modules as instances (counted against the
 * target's 150 instances a house within 60 m, and their triangles at each level) and built in (drawn). */
enum { SI_RENDER = LAB_STANDIN, SI_SIDING, SI_SLATE, SI_CLAY, SI_BRICK, SI_DARK };
static void si(Pm *pm, int part) { pm_mat(pm, PMAT_HCEMENT); pm->part = (uint8_t)part; }
static void si_end(Pm *pm) { pm->part = 0; }
/* a wall in the xy plane from (x0, y0) w by h, its face at z 0 (t behind), less openings o (x0, y0, x1, y1 in
 * the wall's own frame), each with dark glass `reveal` behind the face */
static void si_wall(Pm *pm, int part, float x0, float y0, float w, float h, float t, const float (*o)[4], int n, float reveal) {
    float xs[64], ys[64];
    int nx = 0, ny = 0;
    xs[nx++] = x0; xs[nx++] = x0 + w; ys[ny++] = y0; ys[ny++] = y0 + h;
    for (int k = 0; k < n; ++k) { xs[nx++] = o[k][0]; xs[nx++] = o[k][2]; ys[ny++] = o[k][1]; ys[ny++] = o[k][3]; }
    for (int i = 0; i < nx; ++i) for (int j = i + 1; j < nx; ++j) if (xs[j] < xs[i]) { float q = xs[i]; xs[i] = xs[j]; xs[j] = q; }
    for (int i = 0; i < ny; ++i) for (int j = i + 1; j < ny; ++j) if (ys[j] < ys[i]) { float q = ys[i]; ys[i] = ys[j]; ys[j] = q; }
    si(pm, part);
    for (int i = 0; i + 1 < nx; ++i)
        for (int j = 0; j + 1 < ny; ++j) {
            const float a = xs[i], b = xs[i + 1], c = ys[j], d = ys[j + 1];
            if (b - a < 1e-4f || d - c < 1e-4f || a < x0 - 1e-4f || b > x0 + w + 1e-4f || c < y0 - 1e-4f || d > y0 + h + 1e-4f) continue;
            const float mx = 0.5f * (a + b), my = 0.5f * (c + d);
            int hole = 0;
            for (int k = 0; k < n; ++k) if (mx > o[k][0] && mx < o[k][2] && my > o[k][1] && my < o[k][3]) hole = 1;
            if (!hole) pm_box(pm, a, c, -t, b, d, 0.0f);
        }
    si_end(pm);
    pm_mat(pm, PMAT_HGLASS);
    for (int k = 0; k < n; ++k) pm_box(pm, o[k][0], o[k][1], -reveal - 0.03f, o[k][2], o[k][3], -reveal);
}
/* a box stand-in */
static void si_box(Pm *pm, int part, float x0, float y0, float z0, float x1, float y1, float z1) { si(pm, part); pm_box(pm, x0, y0, z0, x1, y1, z1); si_end(pm); }
/* a gabled roof over x0..x1 (its ridge along x): the front eaves at (y, zf), depth back to the rear eaves, pitch
 * degrees, slabs t thick; returns the ridge's top (y, z) */
static void si_roof(Pm *pm, int part, float x0, float x1, float y, float zf, float depth, float pitch, float t, float *ry, float *rz) {
    const float a = pitch * PI_F / 180.0f, run = 0.5f * depth / cosf(a);
    si(pm, part);
    pm_push(pm); pm_translate(pm, x0, y, zf); pm_rotate_x(pm, a); pm_box(pm, 0.0f, 0.0f, -run, x1 - x0, t, 0.0f); pm_pop(pm);
    pm_push(pm); pm_translate(pm, x0, y, zf - depth); pm_rotate_x(pm, -a); pm_box(pm, 0.0f, 0.0f, 0.0f, x1 - x0, t, run); pm_pop(pm);
    si_end(pm);
    *ry = y + t * cosf(a) + run * sinf(a);
    *rz = zf - 0.5f * depth + t * sinf(a) * 0.0f;
}
/* a point on a roof plane rising from the eaves (y, zf) at pitch: s metres up the slope, on its top (t thick) */
static void slope_pt(float y, float zf, float pitch, float t, float s, float *py, float *pz) {
    const float a = pitch * PI_F / 180.0f;
    *py = y + t * cosf(a) + s * sinf(a);
    *pz = zf + t * sinf(a) - s * cosf(a);
}

/* 1. Victorian terraced: brick, a two-storey canted bay, sashes, stone dressings, a hood mould, a hopper. */
static void vig_victorian(Pm *pm) {
    const float W = 5.0f, pl = 0.3f, sh = 2.9f, eaves = 6.0f;
    const float o[3][4] = { { 3.45f, pl, 4.35f, pl + 2.15f }, { 3.45f, pl + sh + 0.8f, 4.35f, pl + sh + 2.4f }, { 0.4f, 0.0f, 0.401f, 0.001f } };
    si_wall(pm, SI_BRICK, 0.0f, 0.0f, W, eaves, 0.3f, o, 2, 0.14f);
    si_box(pm, SI_DARK, 3.45f, 0.0f, -0.6f, 4.35f, pl, 0.0f);   /* the step into the recess */
    /* the bay's walls */
    HkBay b = { HK_BAY_CANTED, 2, HK_FRAME_SASH, HK_SILL_STONE, 1.3f, 0.75f, sh, 0.8f, 2.4f };
    const float bx0 = 1.6f, F = b.front, P = b.proj;
    const float c[4][2] = { { -0.5f * F - P, 0 }, { -0.5f * F, P }, { 0.5f * F, P }, { 0.5f * F + P, 0 } };
    for (int f = 0; f < 3; ++f) {
        const float dx = c[f + 1][0] - c[f][0], dz = c[f + 1][1] - c[f][1], len = sqrtf(dx * dx + dz * dz), light = len - 0.13f;
        const float ex[3] = { dx / len, 0, dz / len }, ey[3] = { 0, 1, 0 }, ez[3] = { -dz / len, 0, dx / len };
        const float org[3] = { bx0 + 0.5f * (c[f][0] + c[f + 1][0]), 0.0f, 0.5f * (c[f][1] + c[f + 1][1]) };
        pm_push(pm); pm_frame(pm, org, ex, ey, ez);
        float oo[2][4];
        for (int s = 0; s < 2; ++s) { oo[s][0] = -0.5f * light; oo[s][2] = 0.5f * light; oo[s][1] = pl + sh * (float)s + b.sillH; oo[s][3] = pl + sh * (float)s + b.headH; }
        si_wall(pm, SI_BRICK, -0.5f * len, 0.0f, len, eaves - 0.25f, 0.25f, (const float (*)[4])oo, 2, 0.08f);
        pm_pop(pm);
    }
    si_box(pm, SI_DARK, bx0 - 0.5f * F - P - 0.05f, eaves - 0.25f, 0.0f, bx0 + 0.5f * F + P + 0.05f, eaves - 0.17f, P + 0.08f);
    pm_push(pm); pm_translate(pm, bx0, pl, 0.0f); hk_bay(pm, &b); pm_pop(pm);
    /* the door with a fanlight, the window over it with its hood mould */
    pm_push(pm); pm_translate(pm, 3.9f, pl, 0.0f); hk_door(pm, HK_DOOR_4P, HK_CASE_NONE, 0.9f, 2.15f, 0.14f); pm_pop(pm);
    HkWindow w = { HK_FRAME_SASH, HK_SILL_STONE, HK_HEAD_HOOD, 0, 0, 0.9f, 1.6f, 0.14f };
    pm_push(pm); pm_translate(pm, 3.9f, pl + sh + 0.8f, 0.0f); hk_window(pm, &w); pm_pop(pm);
    pm_push(pm); pm_translate(pm, 0.0f, pl + sh - 0.1f, 0.0f); hk_run(pm, PMK_H_STRING_COURSE, W, 0.0f); pm_pop(pm);
    pm_push(pm); pm_translate(pm, 0.0f, 0.0f, 0.0f); hk_run(pm, PMK_H_PLINTH, W, 0.0f); pm_pop(pm);
    /* eaves: brackets under a shallow soffit, a fascia, the ogee gutter */
    si_box(pm, SI_DARK, 0.0f, eaves - 0.02f, 0.0f, W, eaves, 0.3f);
    for (int k = 0; k < 4; ++k) { pm_push(pm); pm_translate(pm, 3.0f + 0.65f * (float)k, eaves - 0.02f, 0.0f); pm_place(pm, PMK_H_EAVES_BRACKET); pm_pop(pm); }
    pm_mat(pm, PMAT_HTRIM); pm_box(pm, 0.0f, eaves - 0.18f, 0.28f, W, eaves + 0.05f, 0.31f);
    pm_push(pm); pm_translate(pm, 0.0f, eaves - 0.02f, 0.31f); hk_gutter(pm, HK_GUTTER_OGEE, W, 1); pm_pop(pm);
    pm_push(pm); pm_translate(pm, W - 0.12f, 0.0f, 0.0f); hk_downpipe(pm, eaves - 0.12f, 0.31f + HK_GUTTER_Z, 1); pm_pop(pm);
    float ry, rz;
    si_roof(pm, SI_SLATE, 0.0f, W, eaves + 0.05f, 0.33f, 6.6f, 40.0f, 0.12f, &ry, &rz);
    pm_push(pm); pm_translate(pm, 0.0f, ry, rz); hk_ridge(pm, 1, W); pm_pop(pm);
    si_box(pm, SI_BRICK, W - 0.55f, ry - 1.5f, rz - 0.3f, W + 0.45f, ry + 1.2f, rz + 0.3f);
    pm_push(pm); pm_translate(pm, W - 0.05f, ry + 1.2f, rz); hk_chimney_top(pm, 1.0f, 0.6f, 4, 7u); pm_pop(pm);
}

/* 2. Georgian: three storeys of brick over a stone plinth, six over six sashes under lintels and keystones, quoins,
 * a string course, a pedimented doorcase, a cornice under the parapet. */
static void vig_georgian(Pm *pm) {
    const float W = 6.5f, pl = 0.45f, sh = 3.0f, top = 9.6f;
    const float xs[3] = { 1.2f, 3.25f, 5.3f };
    const float sill[3] = { 0.75f, 0.6f, 0.6f }, hgt[3] = { 1.8f, 2.0f, 1.4f };
    float o[9][4];
    int n = 0;
    for (int f = 0; f < 3; ++f)
        for (int k = 0; k < 3; ++k) {
            if (f == 0 && k == 2) { o[n][0] = 4.8f; o[n][1] = pl; o[n][2] = 5.8f; o[n][3] = pl + 2.1f; n++; continue; }
            o[n][0] = xs[k] - 0.475f; o[n][2] = xs[k] + 0.475f; o[n][1] = pl + sh * (float)f + sill[f]; o[n][3] = o[n][1] + hgt[f]; n++;
        }
    si_wall(pm, SI_BRICK, 0.0f, 0.0f, W, top, 0.3f, (const float (*)[4])o, n, 0.14f);
    for (int f = 0; f < 3; ++f)
        for (int k = 0; k < 3; ++k) {
            if (f == 0 && k == 2) continue;
            HkWindow w = { HK_FRAME_GEORGIAN, HK_SILL_STONE, f == 2 ? HK_HEAD_LINTEL : HK_HEAD_KEYSTONE, 0, 0, 0.95f, hgt[f], 0.14f };
            pm_push(pm); pm_translate(pm, xs[k], pl + sh * (float)f + sill[f], 0.0f); hk_window(pm, &w); pm_pop(pm);
        }
    si_box(pm, SI_DARK, 4.7f, 0.0f, 0.0f, 5.9f, 0.15f, 0.35f);
    si_box(pm, SI_DARK, 4.75f, 0.15f, 0.0f, 5.85f, 0.3f, 0.2f);
    pm_push(pm); pm_translate(pm, 5.3f, pl, 0.0f); hk_door(pm, HK_DOOR_6P, HK_CASE_PEDIMENT, 1.0f, 2.1f, 0.14f); pm_pop(pm);
    hk_run(pm, PMK_H_PLINTH, W, 0.0f);
    pm_push(pm); pm_translate(pm, 0.0f, pl + sh - 0.12f, 0.0f); hk_run(pm, PMK_H_STRING_COURSE, W, 0.0f); pm_pop(pm);
    pm_push(pm); pm_translate(pm, 0.0f, top - 0.75f, 0.0f); hk_run(pm, PMK_H_BAY_CORNICE, W, 1.0f); pm_pop(pm);
    pm_push(pm); pm_translate(pm, W, 0.45f, 0.0f); hk_quoins(pm, top - 1.3f); pm_pop(pm);
    pm_push(pm); pm_translate(pm, 0.0f, 0.45f, 0.0f); pm_rotate_y(pm, -0.5f * PI_F); hk_quoins(pm, top - 1.3f); pm_pop(pm);
    pm_push(pm); pm_translate(pm, 0.15f, 0.0f, 0.0f); hk_downpipe(pm, top - 0.4f, 0.1f, 1); pm_pop(pm);
}

/* 3. Craftsman bungalow: siding, a front gable on knee braces, exposed rafter tails along the side, a porch on
 * tapered columns over brick piers, grid windows in casings, the craftsman door. */
static void vig_craftsman(Pm *pm) {
    const float W = 8.0f, deck = 0.6f, wall = 3.2f, pitch = 30.0f, tp = tanf(pitch * PI_F / 180.0f), ov = 0.6f;
    const float o[3][4] = { { 1.85f, deck, 2.75f, deck + 2.05f }, { 5.0f, deck + 0.9f, 6.0f, deck + 2.3f }, { 6.6f, deck + 0.9f, 7.6f, deck + 2.3f } };
    si_wall(pm, SI_SIDING, 0.0f, 0.0f, W, wall, 0.25f, o, 3, 0.10f);
    {   /* the gable's triangle */
        si(pm, SI_SIDING);
        const float tri[3][2] = { { 0.0f, wall }, { W, wall }, { 0.5f * W, wall + 0.5f * W * tp } };
        pm_extrude(pm, tri, 3, -0.25f, 0.0f);
        si_end(pm);
    }
    /* the roof: two slopes, the ridge along z, the verges 0.6 m out over the gable */
    si(pm, SI_DARK);
    for (int s = 0; s < 2; ++s) {
        const float a = pitch * PI_F / 180.0f, run = (0.5f * W + ov) / cosf(a);
        pm_push(pm);
        pm_translate(pm, 0.5f * W, wall + 0.5f * W * tp + 0.05f, 0.0f);
        pm_rotate_z(pm, s ? -a : a);
        if (s) pm_box(pm, 0.0f, 0.0f, -9.0f, run, 0.15f, ov); else pm_box(pm, -run, 0.0f, -9.0f, 0.0f, 0.15f, ov);
        pm_pop(pm);
    }
    si_end(pm);
    /* knee braces under the verges, a plain bargeboard (the shell's verge) */
    const float bxs[3] = { 0.5f, 0.5f * W, W - 0.5f };
    for (int k = 0; k < 3; ++k) {
        const float y = wall + (0.5f * W - fabsf(bxs[k] - 0.5f * W)) * tp + 0.05f;
        pm_push(pm); pm_translate(pm, bxs[k], y - 0.05f, 0.0f); pm_scale(pm, 1.0f, 1.0f, ov / 0.75f); pm_place(pm, PMK_H_KNEE_BRACE); pm_pop(pm);
    }
    /* rafter tails along the right side's eaves */
    pm_push(pm); pm_translate(pm, W, wall, 0.0f); pm_rotate_y(pm, 0.5f * PI_F); hk_rafter_tails(pm, 8.0f, 0.6f, pitch, ov); pm_pop(pm);
    si_box(pm, SI_SIDING, W - 0.25f, 0.0f, -8.0f, W, wall, 0.0f);
    /* the porch: a deck, piers and columns, a beam, a shed roof back to the wall */
    si_box(pm, SI_DARK, 0.2f, 0.0f, 0.0f, 4.6f, deck, 2.6f);
    for (int k = 0; k < 2; ++k) { pm_push(pm); pm_translate(pm, k ? 4.25f : 0.55f, 0.0f, 2.25f); pm_scale(pm, 1.0f, 2.7f / HK_POST_H, 1.0f); pm_place(pm, PMK_H_POST_CRAFT); pm_pop(pm); }
    pm_mat(pm, PMAT_HTRIM); pm_box(pm, 0.25f, 2.7f, 2.1f, 4.55f, 3.0f, 2.4f);
    {
        si(pm, SI_DARK);
        const float a = atan2f(0.45f, 2.6f);
        pm_push(pm); pm_translate(pm, 0.1f, 3.0f, 2.75f); pm_rotate_x(pm, a); pm_box(pm, 0.0f, 0.0f, -2.9f, 4.6f, 0.12f, 0.0f); pm_pop(pm);
        si_end(pm);
    }
    pm_push(pm); pm_translate(pm, 0.55f, deck, 2.25f); hk_balustrade(pm, 1.0f); pm_pop(pm);
    pm_push(pm); pm_translate(pm, 2.3f, deck, 0.0f); hk_door(pm, HK_DOOR_CRAFT, HK_CASE_NONE, 0.9f, 2.05f, 0.1f); pm_pop(pm);
    for (int k = 0; k < 2; ++k) {
        HkWindow w = { HK_FRAME_GRID, HK_SILL_TIMBER, HK_HEAD_CASING, 0, 0, 1.0f, 1.4f, 0.10f };
        pm_push(pm); pm_translate(pm, k ? 7.1f : 5.5f, deck + 0.9f, 0.0f); hk_window(pm, &w); pm_pop(pm);
    }
}

/* 4. Inter-war semi: render over brick, a square bay under a half-timbered gable with scalloped bargeboards,
 * casements, a tile-hung band, a gabled door canopy, a half-glazed door, the half-round gutter. */
static void vig_interwar(Pm *pm) {
    const float W = 5.5f, pl = 0.25f, sh = 2.75f, eaves = 5.7f, pitch = 45.0f;
    const float o[3][4] = { { 3.9f, pl, 4.8f, pl + 2.05f }, { 3.75f, pl + sh + 0.8f, 4.95f, pl + sh + 1.8f }, { 0, 0, 0, 0 } };
    si_wall(pm, SI_BRICK, 0.0f, 0.0f, W, pl + sh, 0.25f, o, 1, 0.1f);
    si_wall(pm, SI_RENDER, 0.0f, pl + sh, W, eaves - pl - sh, 0.25f, o + 1, 1, 0.1f);
    /* the square bay */
    HkBay b = { HK_BAY_SQUARE, 2, HK_FRAME_CASEMENT, HK_SILL_TIMBER, 2.4f, 0.6f, sh, 0.85f, 2.2f };
    const float bc = 1.6f;
    for (int s = 0; s < 2; ++s) {
        float oo[1][4] = { { bc - 1.2f + 0.065f, pl + sh * (float)s + b.sillH, bc + 1.2f - 0.065f, pl + sh * (float)s + b.headH } };
        pm_push(pm); pm_translate(pm, 0.0f, 0.0f, b.proj);
        si_wall(pm, s ? SI_RENDER : SI_BRICK, bc - 1.2f, pl + sh * (float)s - (s ? 0.0f : pl), 2.4f, s ? eaves - pl - sh : pl + sh, 0.6f, (const float (*)[4])oo, 1, 0.08f);
        pm_pop(pm);
    }
    pm_push(pm); pm_translate(pm, bc, pl, 0.0f); hk_bay(pm, &b); pm_pop(pm);
    /* the gable over the bay: render, half-timbered, bargeboards, a finial */
    const float half = 1.45f, tp = tanf(pitch * PI_F / 180.0f);
    {
        si(pm, SI_RENDER);
        const float tri[3][2] = { { bc - half, eaves }, { bc + half, eaves }, { bc, eaves + half * tp } };
        pm_push(pm); pm_translate(pm, 0.0f, 0.0f, b.proj); pm_extrude(pm, tri, 3, -0.6f, 0.0f); pm_pop(pm);
        si_end(pm);
        si(pm, SI_CLAY);
        for (int s = 0; s < 2; ++s) {
            const float a = pitch * PI_F / 180.0f, run = (half + 0.25f) / cosf(a);
            pm_push(pm); pm_translate(pm, bc, eaves + half * tp + 0.03f, 0.0f); pm_rotate_z(pm, s ? -a : a);
            if (s) pm_box(pm, 0.0f, 0.0f, -3.0f, run, 0.1f, b.proj + 0.25f); else pm_box(pm, -run, 0.0f, -3.0f, 0.0f, 0.1f, b.proj + 0.25f);
            pm_pop(pm);
        }
        si_end(pm);
    }
    pm_push(pm); pm_translate(pm, bc, eaves, b.proj); hk_tudor_gable(pm, half, pitch, 0.45f); pm_pop(pm);
    pm_push(pm); pm_translate(pm, bc, eaves + half * tp + 0.02f, b.proj + 0.27f); hk_bargeboards(pm, HK_BARGE_SCALLOP, half + 0.25f, pitch, 1); pm_pop(pm);
    /* the tile-hung band between the storeys on the right, the casement over it */
    pm_push(pm); pm_translate(pm, 3.3f, pl + 2.35f, 0.0f); hk_hung_tiles(pm, 2.2f, 1.1f); pm_pop(pm);
    HkWindow w = { HK_FRAME_CASEMENT, HK_SILL_TIMBER, HK_HEAD_NONE, 0, 0, 1.2f, 1.0f, 0.1f };
    pm_push(pm); pm_translate(pm, 4.35f, pl + sh + 0.8f, 0.0f); hk_window(pm, &w); pm_pop(pm);
    pm_push(pm); pm_translate(pm, 4.35f, pl, 0.0f); hk_door(pm, HK_DOOR_HALF, HK_CASE_NONE, 0.9f, 2.05f, 0.1f); pm_pop(pm);
    pm_push(pm); pm_translate(pm, 4.35f, pl + 2.25f, 0.0f); pm_place(pm, PMK_H_CANOPY_GABLE); pm_pop(pm);
    /* the main roof, its eaves and gutter */
    pm_mat(pm, PMAT_HTRIM); pm_box(pm, 2.9f, eaves - 0.2f, 0.25f, W, eaves + 0.02f, 0.28f);
    pm_push(pm); pm_translate(pm, 2.9f, eaves, 0.28f); hk_gutter(pm, HK_GUTTER_HALF, W - 2.9f, 1); pm_pop(pm);
    pm_push(pm); pm_translate(pm, W - 0.12f, 0.0f, 0.0f); hk_downpipe(pm, eaves - 0.1f, 0.28f + HK_GUTTER_Z, 0); pm_pop(pm);
    float ry, rz;
    si_roof(pm, SI_CLAY, 0.0f, W, eaves + 0.02f, 0.3f, 7.0f, 40.0f, 0.12f, &ry, &rz);
    pm_push(pm); pm_translate(pm, 0.0f, ry, rz); hk_ridge(pm, 0, W); pm_pop(pm);
}

/* 5. The roofscape: a slate roof with a gable verge (gothic bargeboards, a finial), the three dormers, a rooflight,
 * a vent pipe, ridge tiles, a stack with its cap and each kind of pot, the ogee gutter and a swan neck. */
static void vig_roofscape(Pm *pm) {
    const float W = 7.0f, eaves = 3.0f, pitch = 45.0f, t = 0.12f, depth = 7.0f;
    si_wall(pm, SI_BRICK, 0.0f, 0.0f, W, eaves, 0.3f, NULL, 0, 0.1f);
    float ry, rz;
    si_roof(pm, SI_SLATE, -0.3f, W, eaves, 0.3f, depth, pitch, t, &ry, &rz);
    {   /* the gable end's wall */
        si(pm, SI_BRICK);
        const float h = 0.5f * depth * tanf(pitch * PI_F / 180.0f);
        const float tri[3][2] = { { 0.3f, eaves }, { 0.3f - depth, eaves }, { 0.3f - 0.5f * depth, eaves + h - 0.1f } };
        pm_push(pm); pm_rotate_y(pm, -0.5f * PI_F);   /* its plane x 0, facing -x: the triangle's x along +z */
        pm_extrude(pm, tri, 3, -0.3f, 0.0f);
        pm_pop(pm);
        si_end(pm);
        si_box(pm, SI_BRICK, -0.0f, 0.0f, 0.3f - depth, 0.3f, eaves, 0.0f);
    }
    pm_push(pm); pm_translate(pm, -0.33f, ry - 0.06f, rz); pm_rotate_y(pm, -0.5f * PI_F); hk_bargeboards(pm, HK_BARGE_GOTHIC, 0.5f * depth + 0.3f, pitch, 1); pm_pop(pm);
    pm_push(pm); pm_translate(pm, -0.3f, ry, rz); hk_ridge(pm, 0, W + 0.3f); pm_pop(pm);
    const int kinds[3] = { HK_DORMER_GABLE, HK_DORMER_HIP, HK_DORMER_FLAT };
    for (int k = 0; k < 3; ++k) {
        float py, pz;
        slope_pt(eaves, 0.3f, pitch, t, 1.1f, &py, &pz);
        pm_push(pm); pm_translate(pm, 1.3f + 1.95f * (float)k, py, pz); hk_dormer(pm, kinds[k], k == 2 ? 2.0f : 1.6f); pm_pop(pm);
    }
    {
        float py, pz;
        slope_pt(eaves, 0.3f, pitch, t, 3.4f, &py, &pz);
        pm_push(pm); pm_translate(pm, 2.3f, py, pz); pm_rotate_x(pm, pitch * PI_F / 180.0f); pm_place(pm, PMK_H_ROOFLIGHT); pm_pop(pm);
        slope_pt(eaves, 0.3f, pitch, t, 3.0f, &py, &pz);
        pm_push(pm); pm_translate(pm, 5.6f, py, pz); pm_place(pm, PMK_H_VENT_PIPE); pm_pop(pm);
    }
    /* the stack on the ridge, its cap and four pots, one of each */
    si_box(pm, SI_BRICK, 3.9f, ry - 1.2f, rz - 0.3f, 5.1f, ry + 1.1f, rz + 0.3f);
    pm_push(pm); pm_translate(pm, 4.5f, ry + 1.1f, rz); pm_scale(pm, 1.2f, 1.0f, 0.6f / HK_STACK_D); pm_place(pm, PMK_H_STACK_CAP); pm_pop(pm);
    const int pots[4] = { PMK_H_POT_PLAIN, PMK_H_POT_CANNON, PMK_H_POT_CROWN, PMK_H_POT_COWL };
    for (int k = 0; k < 4; ++k) { pm_push(pm); pm_translate(pm, 4.5f - 0.45f + 0.3f * (float)k, ry + 1.14f, rz); pm_place(pm, pots[k]); pm_pop(pm); }
    pm_mat(pm, PMAT_HTRIM); pm_box(pm, -0.3f, eaves - 0.18f, 0.28f, W, eaves + 0.02f, 0.31f);
    pm_push(pm); pm_translate(pm, -0.3f, eaves - 0.02f, 0.31f); hk_gutter(pm, HK_GUTTER_OGEE, W + 0.3f, 1); pm_pop(pm);
    pm_push(pm); pm_translate(pm, 6.5f, 0.0f, 0.0f); hk_downpipe(pm, eaves - 0.1f, 0.31f + HK_GUTTER_Z, 0); pm_pop(pm);
}

/* 6. Post-war, run-down: render, plastic replacement windows and door, concrete sills and lintels, a flat canopy, a
 * grille over a ground-floor window, grey plastic rainwater goods. */
static void vig_postwar(Pm *pm) {
    const float W = 6.0f, pl = 0.15f, sh = 2.6f, eaves = 5.4f;
    const float o[5][4] = { { 0.7f, pl + 0.85f, 1.9f, pl + 2.05f }, { 2.55f, pl, 3.45f, pl + 2.05f }, { 4.0f, pl + 0.85f, 5.2f, pl + 2.05f },
                            { 0.7f, pl + sh + 0.85f, 1.9f, pl + sh + 2.05f }, { 4.0f, pl + sh + 0.85f, 5.2f, pl + sh + 2.05f } };
    si_wall(pm, SI_RENDER, 0.0f, 0.0f, W, eaves, 0.25f, o, 5, 0.08f);
    for (int k = 0; k < 5; ++k) {
        if (k == 1) continue;
        HkWindow w = { HK_FRAME_UPVC, HK_SILL_CONCRETE, HK_HEAD_CONCRETE, 0, k == 0, 1.2f, 1.2f, 0.08f };
        pm_push(pm); pm_translate(pm, 0.5f * (o[k][0] + o[k][2]), o[k][1], 0.0f); hk_window(pm, &w); pm_pop(pm);
    }
    pm_push(pm); pm_translate(pm, 3.0f, pl, 0.0f); hk_door(pm, HK_DOOR_UPVC, HK_CASE_NONE, 0.9f, 2.05f, 0.08f); pm_pop(pm);
    pm_push(pm); pm_translate(pm, 3.0f, pl + 2.3f, 0.0f); pm_place(pm, PMK_H_CANOPY_FLAT); pm_pop(pm);
    pm_mat(pm, PMAT_HTRIM); pm_box(pm, 0.0f, eaves - 0.2f, 0.2f, W, eaves + 0.02f, 0.23f);
    pm_push(pm); pm_translate(pm, 0.0f, eaves, 0.23f); hk_gutter(pm, HK_GUTTER_HALF, W, 3); pm_pop(pm);
    pm_push(pm); pm_translate(pm, 0.15f, 0.0f, 0.0f); hk_downpipe(pm, eaves - 0.1f, 0.23f + HK_GUTTER_Z, 0); pm_pop(pm);
    float ry, rz;
    si_roof(pm, SI_DARK, -0.2f, W + 0.2f, eaves + 0.02f, 0.25f, 7.5f, 35.0f, 0.12f, &ry, &rz);
    pm_push(pm); pm_translate(pm, -0.2f, ry, rz); hk_ridge(pm, 0, W + 0.4f); pm_pop(pm);
}

/* 7. Shutters and the southern dressings: render, panelled shutters, louvred ones, a grille, flat
 * sills, a pedimented door (fanlight alone over it). */
static void vig_shutters(Pm *pm) {
    const float W = 5.6f, pl = 0.2f, sh = 3.1f, top = 6.6f;
    const float o[5][4] = { { 0.9f, pl + 0.8f, 1.9f, pl + 2.1f }, { 3.75f, pl, 4.75f, pl + 2.2f }, { 0.95f, pl + sh + 0.6f, 1.85f, pl + sh + 2.2f },
                            { 3.8f, pl + sh + 0.6f, 4.7f, pl + sh + 2.2f }, { 0, 0, 0, 0 } };
    si_wall(pm, SI_RENDER, 0.0f, 0.0f, W, top, 0.3f, o, 4, 0.12f);
    HkWindow a = { HK_FRAME_CASEMENT, HK_SILL_STONE, HK_HEAD_NONE, HK_SHUT_PANEL, 0, 1.0f, 1.3f, 0.12f };
    pm_push(pm); pm_translate(pm, 1.4f, pl + 0.8f, 0.0f); hk_window(pm, &a); pm_pop(pm);
    HkWindow b = { HK_FRAME_SASH, HK_SILL_STONE, HK_HEAD_LINTEL, HK_SHUT_LOUVRE, 0, 0.9f, 1.6f, 0.12f };
    pm_push(pm); pm_translate(pm, 1.4f, pl + sh + 0.6f, 0.0f); hk_window(pm, &b); pm_pop(pm);
    HkWindow c = { HK_FRAME_SASH, HK_SILL_STONE, HK_HEAD_LINTEL, 0, 1, 0.9f, 1.6f, 0.12f };
    pm_push(pm); pm_translate(pm, 4.25f, pl + sh + 0.6f, 0.0f); hk_window(pm, &c); pm_pop(pm);
    pm_push(pm); pm_translate(pm, 4.25f, pl, 0.0f); hk_door(pm, HK_DOOR_6P, HK_CASE_FANLIGHT, 1.0f, 2.2f, 0.12f); pm_pop(pm);
    pm_push(pm); pm_translate(pm, 0.0f, top - 0.2f, 0.0f); hk_run(pm, PMK_H_BAY_CORNICE, W, 1.0f); pm_pop(pm);
    pm_push(pm); pm_translate(pm, 0.0f, pl + sh - 0.15f, 0.0f); hk_run(pm, PMK_H_STRING_COURSE, W, 0.0f); pm_pop(pm);
}

/* HM5c1, the shared retrofit kit (pmodel_retrofit.h) on stand-ins after the concept sheets
 * (docs/reference/international-residential): 8. a flat-roofed house (the RCC, self-built and shophouse sheets' panel
 * 1): a black tank on a stand and one on the deck, a solar canopy with its downlights over the front of the roof,
 * railings on the parapet, plants trailing over it, steel risers up the front and over onto the deck, a bank of
 * meters, a security gate over the door, a bulkhead, a vine and an aerial. */
static void vig_retrofit_flat(Pm *pm) {
    const float W = 7.0f, D = 8.0f, pl = 0.15f, sh = 3.0f, deck = 6.0f, top = 6.9f;
    const float o[5][4] = { { 0.5f, pl + 0.8f, 1.9f, pl + 2.0f }, { 3.7f, pl, 4.7f, pl + 2.2f },
                            { 0.5f, pl + sh + 0.8f, 1.9f, pl + sh + 2.0f }, { 3.7f, pl + sh + 0.8f, 5.1f, pl + sh + 2.0f }, { 0, 0, 0, 0 } };
    si_wall(pm, SI_RENDER, 0.0f, 0.0f, W, top, 0.3f, o, 4, 0.1f);
    si_box(pm, SI_DARK, 0.25f, deck - 0.1f, -D + 0.25f, W - 0.25f, deck, -0.3f);
    si_box(pm, SI_RENDER, 0.0f, 0.0f, -D, 0.25f, top, -0.3f);
    si_box(pm, SI_RENDER, W - 0.25f, 0.0f, -D, W, top, -0.3f);
    si_box(pm, SI_RENDER, 0.25f, deck, -D, W - 0.25f, top, -D + 0.25f);
    for (int k = 0; k < 4; ++k) {
        if (k == 1) continue;
        HkWindow w = { HK_FRAME_CASEMENT, HK_SILL_NONE, HK_HEAD_CONCRETE, 0, k == 0, o[k][2] - o[k][0], 1.2f, 0.1f };
        pm_push(pm); pm_translate(pm, 0.5f * (o[k][0] + o[k][2]), o[k][1], 0.0f); hk_window(pm, &w); pm_pop(pm);
    }
    pm_push(pm); pm_translate(pm, 4.2f, pl, 0.0f); hk_door(pm, HK_DOOR_4P, HK_CASE_NONE, 1.0f, 2.2f, 0.1f); pm_pop(pm);
    pm_push(pm); pm_translate(pm, 4.2f, pl, 0.004f); pm_scale(pm, 1.14f / HR_GATE_W, 2.26f / HR_GATE_H, 1.0f); pm_place(pm, PMK_R_GATE_BARS); pm_pop(pm);
    pm_push(pm); pm_translate(pm, 4.2f, pl + 2.4f, 0.0f); pm_place(pm, PMK_R_BULKHEAD); pm_pop(pm);
    for (int k = 0; k < 3; ++k) { pm_push(pm); pm_translate(pm, 2.3f + 0.42f * (float)k, 1.3f, 0.0f); pm_place(pm, PMK_R_METER); pm_pop(pm); }
    pm_push(pm); pm_translate(pm, 2.72f, 2.05f, 0.05f); pm_scale(pm, 0.35f, top - 0.15f - 2.05f, 0.35f); pm_place(pm, PMK_R_PIPE_FE); pm_pop(pm);
    /* risers up the front's corner, over the parapet, down onto the deck */
    for (int k = 0; k < 2; ++k) {
        const float x = 6.55f + 0.12f * (float)k, H = top + 0.18f + 0.06f * (float)k;
        const float P[4][3] = { { x, 0.0f, HR_PIPE_Z }, { x, H, HR_PIPE_Z }, { x, H, HR_PIPE_Z - 0.55f }, { x, deck + 0.08f, HR_PIPE_Z - 0.55f } };
        hr_pipe_path(pm, 1, P, 4);
        if (!k) { const float a[3] = { x, 0.0f, HR_PIPE_Z }, b[3] = { x, H - 0.2f, HR_PIPE_Z }; hr_pipe_clips(pm, 1, a, b); }
    }
    pm_push(pm); pm_translate(pm, 6.55f, 1.1f, HR_PIPE_Z); pm_place(pm, PMK_R_VALVE); pm_pop(pm);
    pm_push(pm); pm_translate(pm, 5.65f, 0.0f, 0.0f); hr_vine(pm, 0.9f, 2.7f, HR_VINE_IVY); pm_pop(pm);
    /* the roof: tanks along the back, the canopy over the front, railings round the parapet, plants over its front */
    pm_push(pm); pm_translate(pm, W - 1.1f, deck, -D + 1.1f); hr_tank(pm, 0, 1.0f, 1.2f); pm_pop(pm);
    pm_push(pm); pm_translate(pm, W - 2.7f, deck, -D + 0.9f); hr_tank(pm, 0, 0.8f, 0.0f); pm_pop(pm);
    pm_push(pm); pm_translate(pm, 3.2f, deck, -2.4f); pm_rotate_y(pm, PI_F); hr_solar_canopy(pm, 5.2f, 3.4f, 2.4f, 0.25f, 1, NULL); pm_pop(pm);
    pm_push(pm); pm_translate(pm, 0.2f, top, -0.125f); hr_rail(pm, W - 0.4f); pm_pop(pm);
    pm_push(pm); pm_translate(pm, W - 0.125f, top, -0.3f); pm_rotate_y(pm, 0.5f * PI_F); hr_rail(pm, D - 0.6f); pm_pop(pm);
    pm_push(pm); pm_translate(pm, 0.6f, top, 0.0f); hr_trail(pm, 2.6f, 0.95f, HR_VINE_BOUGAINVILLEA); pm_pop(pm);
    pm_push(pm); pm_translate(pm, 0.5f, deck, -D + 0.5f); pm_place(pm, PMK_R_AERIAL_YAGI); pm_pop(pm);
}
/* 9. A pitched roof (the Victorian and inter-war sheets' panel 1): panels on the street's slope, a black tank on a
 * cradle by the ridge, a cross aerial on the stack, copper risers up the corner into the eaves, an LED strip under the
 * soffit, a lantern and a low meter by the door, a vine and a trough. */
static void vig_retrofit_pitched(Pm *pm) {
    const float W = 6.0f, pl = 0.15f, sh = 2.8f, eaves = 5.6f, pitch = 40.0f, depth = 8.0f, t = 0.12f;
    const float o[5][4] = { { 0.9f, pl + 0.8f, 2.4f, pl + 2.0f }, { 3.3f, pl, 4.2f, pl + 2.1f },
                            { 0.9f, pl + sh + 0.8f, 2.4f, pl + sh + 2.0f }, { 3.6f, pl + sh + 0.8f, 4.8f, pl + sh + 2.0f }, { 0, 0, 0, 0 } };
    si_wall(pm, SI_BRICK, 0.0f, 0.0f, W, eaves, 0.3f, o, 4, 0.1f);
    for (int k = 0; k < 4; ++k) {
        if (k == 1) continue;
        HkWindow w = { HK_FRAME_CASEMENT, HK_SILL_CONCRETE, HK_HEAD_SOLDIER, 0, 0, o[k][2] - o[k][0], 1.2f, 0.1f };
        pm_push(pm); pm_translate(pm, 0.5f * (o[k][0] + o[k][2]), o[k][1], 0.0f); hk_window(pm, &w); pm_pop(pm);
    }
    pm_push(pm); pm_translate(pm, 3.75f, pl, 0.0f); hk_door(pm, HK_DOOR_HALF, HK_CASE_NONE, 0.9f, 2.1f, 0.1f); pm_pop(pm);
    si_box(pm, SI_DARK, 0.0f, eaves - 0.02f, 0.0f, W, eaves, 0.35f);
    pm_mat(pm, PMAT_HTRIM); pm_box(pm, 0.0f, eaves - 0.18f, 0.33f, W, eaves + 0.05f, 0.36f);
    pm_push(pm); pm_translate(pm, 0.0f, eaves - 0.02f, 0.36f); hk_gutter(pm, HK_GUTTER_HALF, W, 3); pm_pop(pm);
    pm_push(pm); pm_translate(pm, 0.3f, eaves - 0.022f, 0.17f); hr_led(pm, W - 0.6f); pm_pop(pm);
    float ry, rz;
    si_roof(pm, SI_CLAY, -0.2f, W + 0.2f, eaves + 0.05f, 0.38f, depth, pitch, t, &ry, &rz);
    pm_push(pm); pm_translate(pm, -0.2f, ry, rz); hk_ridge(pm, 0, W + 0.4f); pm_pop(pm);
    /* panels on the street's slope */
    {
        const float a = pitch * PI_F / 180.0f;
        float py, pz;
        slope_pt(eaves + 0.05f, 0.38f, pitch, t, 0.9f, &py, &pz);
        const float org[3] = { 2.4f, py + 0.004f, pz }, ey[3] = { 0.0f, cosf(a), sinf(a) }, ez[3] = { 0.0f, sinf(a), -cosf(a) }, ex[3] = { -1.0f, 0.0f, 0.0f };
        pm_push(pm); pm_frame(pm, org, ex, ey, ez); hr_solar_flush(pm, 3, 2); pm_pop(pm);
    }
    /* the stack and its cross aerial */
    si_box(pm, SI_BRICK, W - 0.55f, ry - 1.5f, rz - 0.3f, W + 0.45f, ry + 1.2f, rz + 0.3f);
    pm_push(pm); pm_translate(pm, W - 0.05f, ry + 1.2f, rz); hk_chimney_top(pm, 1.0f, 0.6f, 2, 9u); pm_pop(pm);
    pm_push(pm); pm_translate(pm, W + 0.35f, ry + 1.23f, rz + 0.23f); pm_rotate_y(pm, 0.4f); pm_place(pm, PMK_R_AERIAL_CROSS); pm_pop(pm);
    /* a tank on a cradle behind the ridge: legs down to the back slope */
    {
        const float a = pitch * PI_F / 180.0f, top = ry - 0.25f, zc = rz - 0.95f, hp = 0.5f * (HR_STAND_W + 0.16f);
        pm_push(pm); pm_translate(pm, 1.6f, top, zc);
        for (int k = 0; k < 4; ++k) {
            const float lx = k & 1 ? hp - 0.06f : -hp + 0.06f, lz = k & 2 ? hp - 0.06f : -hp + 0.06f;
            const float foot = ry - (rz - (zc + lz)) * tanf(a) - t;
            pm_push(pm); pm_translate(pm, lx, foot - top, lz); pm_scale(pm, 0.75f, top - foot, 0.75f); pm_place(pm, PMK_R_FRAME_POST); pm_pop(pm);
        }
        pm_place(pm, PMK_R_STAND_TOP);
        pm_push(pm); pm_translate(pm, 0.0f, HR_STAND_TOP, 0.0f); hr_tank(pm, 0, 0.9f, 0.0f); pm_pop(pm);
        pm_pop(pm);
    }
    /* copper risers up the left corner into the wall under the soffit */
    for (int k = 0; k < 2; ++k) {
        const float x = 0.25f + 0.085f * (float)k, H = eaves - 0.35f;
        const float P[3][3] = { { x, 0.0f, HR_PIPE_Z }, { x, H, HR_PIPE_Z }, { x, H, -0.08f } };
        hr_pipe_path(pm, 0, P, 3);
        if (!k) { const float a[3] = { x, 0.0f, HR_PIPE_Z }, b[3] = { x, H - 0.2f, HR_PIPE_Z }; hr_pipe_clips(pm, 0, a, b); }
    }
    pm_push(pm); pm_translate(pm, 4.45f, pl + 1.95f, 0.0f); pm_place(pm, PMK_R_LANTERN); pm_pop(pm);
    pm_push(pm); pm_translate(pm, 2.85f, 0.45f, 0.0f); pm_place(pm, PMK_R_METER); pm_pop(pm);
    pm_push(pm); pm_translate(pm, 5.35f, 0.0f, 0.0f); hr_vine(pm, 1.0f, 4.6f, HR_VINE_BOUGAINVILLEA); pm_pop(pm);
    pm_push(pm); pm_translate(pm, 0.9f, 0.0f, 0.25f); pm_scale(pm, 1.5f, 1.0f, 1.0f); pm_place(pm, PMK_R_TROUGH); pm_pop(pm);
}
/* 10. The yard's pieces (the block, compound and inter-war sheets' boundaries, which HM7 sets down): breeze-block
 * screens of both patterns on a low wall, razor wire along a wall's top, a sheet gate, a black tank on a tall stand
 * (the African sheets), a steel tank. */
static void vig_retrofit_yard(Pm *pm) {
    si_box(pm, SI_RENDER, 0.0f, 0.0f, -0.2f, 5.6f, 0.6f, 0.0f);
    pm_push(pm); pm_translate(pm, 0.2f, 0.6f, -0.1f); hr_breeze(pm, 0, 2.4f, HR_BREEZE); pm_pop(pm);
    pm_push(pm); pm_translate(pm, 3.0f, 0.6f, -0.1f); hr_breeze(pm, 1, 2.4f, HR_BREEZE); pm_pop(pm);
    si_box(pm, SI_RENDER, 5.6f, 0.0f, -0.2f, 8.2f, 1.9f, 0.0f);
    pm_push(pm); pm_translate(pm, 5.6f, 1.9f, -0.1f); hr_razor(pm, 2.6f); pm_pop(pm);
    pm_push(pm); pm_translate(pm, 9.2f, 0.0f, -0.1f); pm_scale(pm, 1.6f, 1.0f, 1.0f); pm_place(pm, PMK_R_GATE_SHEET); pm_pop(pm);
    pm_push(pm); pm_translate(pm, 11.6f, 0.0f, -1.2f); hr_tank(pm, 0, 1.0f, 3.5f); pm_pop(pm);
    pm_push(pm); pm_translate(pm, 13.6f, 0.0f, -0.9f); hr_tank(pm, 1, 1.0f, 0.0f); pm_pop(pm);
}

/* HM5b1a, the other regions' kit (pmodel_region.h), each on its sheet's panel 1 (docs/reference/international-residential). */
/* a module at (x, y, z) stretched sx by sy (an opening's piece: built at its usual size) */
static void put(Pm *pm, int id, float x, float y, float z, float sx, float sy) {
    pm_push(pm); pm_translate(pm, x, y, z); pm_scale(pm, sx, sy, 1.0f); pm_place(pm, id); pm_pop(pm);
}
/* a triangular gable wall stand-in over (x0..x1) at y, rising h, its face at z 0 */
static void si_gable(Pm *pm, int part, float x0, float x1, float y, float h, float t) {
    const float tri[3][2] = { { x0, y }, { x1, y }, { 0.5f * (x0 + x1), y + h } };
    si(pm, part); pm_extrude(pm, tri, 3, -t, 0.0f); si_end(pm);
}
/* 11. Japan (the Japan sheet's panel 1): a narrow two-storey house, a low metal roof; aluminium sliding windows, the
 * ground one frosted, storm-shutter boxes and their rails; a hood over the door; a slat band under the eaves (panel 5). */
static void vig_japan(Pm *pm) {
    const float W = 6.0f, pl = 0.1f, sh = 2.8f, eaves = 5.9f;
    const float o[4][4] = { { 0.6f, pl, 1.5f, pl + 2.1f }, { 2.6f, pl + 0.9f, 4.2f, pl + 2.0f },
                            { 0.6f, pl + sh + 0.8f, 2.2f, pl + sh + 1.9f }, { 3.4f, pl + sh + 0.8f, 5.0f, pl + sh + 1.9f } };
    si_wall(pm, SI_SIDING, 0.0f, 0.0f, W, eaves, 0.25f, o, 4, 0.1f);
    pm_push(pm); pm_translate(pm, 1.05f, pl, 0.0f); hk_door(pm, HK_DOOR_UPVC, HK_CASE_NONE, 0.9f, 2.1f, 0.1f); pm_pop(pm);
    put(pm, PMK_H_HISASHI, 0.35f, pl + 2.35f, 0.0f, 1.4f, 1.0f);
    for (int k = 1; k < 4; ++k) {
        const float cx = 0.5f * (o[k][0] + o[k][2]);
        put(pm, k == 1 ? PMK_H_WIN_SLIDING_FROST : PMK_H_WIN_SLIDING, cx, o[k][1], -0.1f, 1.0f, 1.0f);
        put(pm, PMK_H_AMADO, o[k][2], o[k][1], 0.0f, 1.0f, 1.0f);
        put(pm, PMK_H_AMADO_RAIL, o[k][0], o[k][3], 0.0f, o[k][2] - o[k][0] + HK_AMADO_W, 1.0f);
        put(pm, PMK_H_SILL_CONCRETE, cx, o[k][1], 0.0f, 1.0f, 1.0f);
    }
    put(pm, PMK_H_SLATS, 0.0f, eaves - 0.75f, 0.0f, W, 0.7f);
    si_box(pm, SI_DARK, -0.3f, eaves - 0.02f, 0.0f, W + 0.3f, eaves, 0.5f);
    float ry, rz;
    si_roof(pm, SI_SLATE, -0.3f, W + 0.3f, eaves, 0.5f, 8.0f, 12.0f, 0.08f, &ry, &rz);
    pm_push(pm); pm_translate(pm, -0.3f, eaves - 0.02f, 0.52f); hk_gutter(pm, HK_GUTTER_HALF, W + 0.6f, 3); pm_pop(pm);
    pm_push(pm); pm_translate(pm, W - 0.2f, 0.0f, 0.0f); hk_downpipe(pm, eaves - 0.1f, 0.52f + HK_GUTTER_Z, 0); pm_pop(pm);
}
/* 12. China (the China sheet's panel 1): the courtyard's gatehouse in a grey brick wall: its tiled roof with ridge ends
 * and eave tiles, a red double door with ring knockers between drum stones, couplets and the fu, lanterns from the eaves,
 * a lattice window; behind, a white-tiled block with steel cages out from its windows (panel 2). */
static void vig_china(Pm *pm) {
    const float W = 8.0f, H = 3.2f, x0 = 2.6f, x1 = 5.4f, dx0 = 3.2f, dx1 = 4.8f, dh = 2.6f;
    const float o[3][4] = { { dx0, 0.0f, dx1, dh }, { 0.7f, 1.1f, 0.7f + HK_LAT_W, 1.1f + HK_LAT_H }, { 6.3f, 1.1f, 7.3f, 2.3f } };
    si_wall(pm, SI_BRICK, 0.0f, 0.0f, W, H, 0.4f, o, 3, 0.2f);
    for (int s = 0; s < 2; ++s) {
        const float cx = s ? 4.4f : 3.6f;
        pm_push(pm); pm_translate(pm, cx, 0.12f, 0.0f); hk_door(pm, HK_DOOR_4P, HK_CASE_NONE, 0.8f, dh - 0.12f, 0.25f); pm_pop(pm);
        put(pm, PMK_H_KNOCKER, s ? 4.1f : 3.9f, 1.25f, -0.2f, 1.0f, 1.0f);
        put(pm, PMK_H_DRUM_STONE, s ? dx1 + 0.3f : dx0 - 0.3f, 0.0f, 0.3f, 1.0f, 1.0f);
        put(pm, PMK_H_COUPLET, s ? dx1 + 0.3f : dx0 - 0.3f, 0.95f, 0.0f, 1.0f, 1.0f);
        put(pm, PMK_H_LANTERN_PAPER, s ? x1 - 0.25f : x0 + 0.25f, H + 0.05f, 0.45f, 1.0f, 1.0f);
    }
    si_box(pm, SI_DARK, dx0, 0.0f, -0.2f, dx1, 0.12f, 0.25f);   /* the threshold */
    pm_push(pm); pm_translate(pm, 0.5f * (dx0 + dx1) - 0.75f, dh + 0.25f, 0.0f); pm_rotate_z(pm, -0.5f * PI_F); pm_place(pm, PMK_H_COUPLET); pm_pop(pm);
    put(pm, PMK_H_FU, 6.8f, 2.75f, 0.0f, 1.0f, 1.0f);
    put(pm, PMK_H_LATTICE, 0.7f + 0.5f * HK_LAT_W, 1.1f, -0.2f, 1.0f, 1.0f);
    put(pm, PMK_H_GRILLE, 6.8f, 1.05f, 0.0f, 1.1f, 1.3f);
    /* the gatehouse roof: tiles to the front's eaves, ridge ends, eave tiles */
    si_box(pm, SI_BRICK, x0, H, -0.4f, x1, H + 0.3f, 0.0f);
    float ry, rz;
    si_roof(pm, SI_SLATE, x0 - 0.3f, x1 + 0.3f, H + 0.25f, 0.7f, 3.0f, 30.0f, 0.1f, &ry, &rz);
    pm_push(pm); pm_translate(pm, x0 - 0.3f, ry, rz); hk_ridge(pm, 0, x1 - x0 + 0.6f); pm_pop(pm);
    pm_push(pm); pm_translate(pm, x0 - 0.3f, ry, rz); pm_place(pm, PMK_H_RIDGE_END); pm_pop(pm);
    pm_push(pm); pm_translate(pm, x1 + 0.3f, ry, rz); pm_rotate_y(pm, PI_F); pm_place(pm, PMK_H_RIDGE_END); pm_pop(pm);
    pm_push(pm); pm_translate(pm, x0 - 0.3f, H + 0.25f, 0.7f); hk_run(pm, PMK_H_EAVE_TILES, x1 - x0 + 0.6f, 1.0f); pm_pop(pm);
    /* the wall's coping: a tiled ridge along it */
    pm_push(pm); pm_translate(pm, 0.0f, H, -0.2f); hk_ridge(pm, 0, x0); pm_pop(pm);
    pm_push(pm); pm_translate(pm, x1, H, -0.2f); hk_ridge(pm, 0, W - x1); pm_pop(pm);
    /* the block behind: white tile, windows with cages */
    const float bz = -6.0f, bo[4][4] = { { 1.0f, 4.0f, 2.6f, 5.4f }, { 4.4f, 4.0f, 6.0f, 5.4f }, { 1.0f, 7.0f, 2.6f, 8.4f }, { 4.4f, 7.0f, 6.0f, 8.4f } };
    pm_push(pm); pm_translate(pm, 0.0f, 0.0f, bz);
    si_wall(pm, SI_RENDER, 0.0f, 0.0f, 7.0f, 9.6f, 0.3f, bo, 4, 0.1f);
    for (int k = 0; k < 4; ++k) {
        HkWindow w = { HK_FRAME_GRID, HK_SILL_CONCRETE, HK_HEAD_NONE, 0, 0, bo[k][2] - bo[k][0], bo[k][3] - bo[k][1], 0.1f };
        pm_push(pm); pm_translate(pm, 0.5f * (bo[k][0] + bo[k][2]), bo[k][1], 0.0f); hk_window(pm, &w); pm_pop(pm);
        put(pm, PMK_H_CAGE, 0.5f * (bo[k][0] + bo[k][2]), bo[k][1] - 0.15f, 0.0f, bo[k][2] - bo[k][0] + 0.3f, bo[k][3] - bo[k][1] + 0.3f);
    }
    pm_pop(pm);
}
/* 13. Korea (the Korea sheet's panel 1): a brick walk-up villa over pilotis, the columns in hazard sleeves, a bank of
 * mailboxes by the entry; beside it a hanok's wall (panel 4): a fine-grid lattice window under its little tiled roof,
 * Korea's ridge ends and eave tiles. */
static void vig_korea(Pm *pm) {
    const float W = 7.0f, gh = 2.7f, sh = 2.8f, top = gh + 3.0f * sh;
    const float o[6][4] = { { 0.6f, gh + 0.9f, 2.2f, gh + 2.2f }, { 4.4f, gh + 0.9f, 6.0f, gh + 2.2f }, { 0.6f, gh + sh + 0.9f, 2.2f, gh + sh + 2.2f },
                            { 4.4f, gh + sh + 0.9f, 6.0f, gh + sh + 2.2f }, { 0.6f, gh + 2 * sh + 0.9f, 2.2f, gh + 2 * sh + 2.2f }, { 4.4f, gh + 2 * sh + 0.9f, 6.0f, gh + 2 * sh + 2.2f } };
    si_wall(pm, SI_BRICK, 0.0f, gh, W, top - gh, 0.3f, o, 6, 0.1f);
    si_box(pm, SI_DARK, 0.0f, gh - 0.25f, -9.0f, W, gh, 0.0f);   /* the deck over the parking */
    si_box(pm, SI_RENDER, 0.0f, 0.0f, -9.0f, W, gh, -8.7f);
    for (int k = 0; k < 6; ++k) {
        HkWindow w = { HK_FRAME_UPVC, HK_SILL_CONCRETE, HK_HEAD_NONE, 0, 0, o[k][2] - o[k][0], o[k][3] - o[k][1], 0.1f };
        pm_push(pm); pm_translate(pm, 0.5f * (o[k][0] + o[k][2]), o[k][1], 0.0f); hk_window(pm, &w); pm_pop(pm);
    }
    for (int k = 0; k < 3; ++k) {
        const float x = k == 0 ? 0.3f : k == 1 ? 3.5f : W - 0.3f;
        si_box(pm, SI_RENDER, x - 0.2f, 0.0f, -0.5f, x + 0.2f, gh - 0.25f, -0.1f);
        pm_push(pm); pm_translate(pm, x, 0.0f, -0.3f); pm_scale(pm, 0.4f, 1.0f, 0.4f); pm_place(pm, PMK_H_HAZARD); pm_pop(pm);
    }
    si_box(pm, SI_RENDER, 4.6f, 0.0f, -3.2f, 6.4f, gh - 0.25f, -3.0f);   /* the entry's wall, the mailboxes on it */
    put(pm, PMK_H_MAILBOX, 5.5f, 1.0f, -3.0f, 1.0f, 1.0f);
    si_box(pm, SI_DARK, -0.1f, top, -0.3f, W + 0.1f, top + 0.9f, 0.0f);   /* the parapet */
    /* the hanok's wall to the left */
    const float hx0 = -6.0f, hx1 = -0.5f, hw = 2.4f;
    const float ho[2][4] = { { hx0 + 1.0f, 0.9f, hx0 + 1.0f + HK_LAT_W, 0.9f + HK_LAT_H }, { hx0 + 3.2f, 0.9f, hx0 + 3.2f + HK_LAT_W, 0.9f + HK_LAT_H } };
    si_wall(pm, SI_SIDING, hx0, 0.0f, hx1 - hx0, hw, 0.25f, ho, 2, 0.15f);
    for (int k = 0; k < 2; ++k) put(pm, PMK_H_LATTICE_KR, 0.5f * (ho[k][0] + ho[k][2]), ho[k][1], -0.15f, 1.0f, 1.0f);
    float ry, rz;
    si_roof(pm, SI_SLATE, hx0 - 0.4f, hx1 + 0.4f, hw, 0.9f, 4.0f, 28.0f, 0.1f, &ry, &rz);
    pm_push(pm); pm_translate(pm, hx0 - 0.4f, ry, rz); hk_ridge(pm, 0, hx1 - hx0 + 0.8f); pm_pop(pm);
    pm_push(pm); pm_translate(pm, hx0 - 0.4f, ry, rz); pm_place(pm, PMK_H_RIDGE_END_KR); pm_pop(pm);
    pm_push(pm); pm_translate(pm, hx1 + 0.4f, ry, rz); pm_rotate_y(pm, PI_F); pm_place(pm, PMK_H_RIDGE_END_KR); pm_pop(pm);
    pm_push(pm); pm_translate(pm, hx0 - 0.4f, hw, 0.9f); hk_run(pm, PMK_H_EAVE_TILES, hx1 - hx0 + 0.8f, 1.0f); pm_pop(pm);
}
/* 14. The shophouse (its sheet's panel 1): the upper storey on round columns over the five-foot way, pilasters between
 * louvred French windows with vent panels over them, the parapet's crest; under it the shop's front with swing half
 * doors before its doors, lanterns; the neighbour's canvas awning. */
static void vig_shophouse(Pm *pm) {
    const float W = 5.0f, fd = 1.9f, gh = 3.0f, uh = 3.3f, pt = gh + uh;
    const float o[3][4] = { { 0.55f, gh + 0.35f, 1.55f, gh + 2.45f }, { 2.0f, gh + 0.35f, 3.0f, gh + 2.45f }, { 3.45f, gh + 0.35f, 4.45f, gh + 2.45f } };
    si_wall(pm, SI_RENDER, 0.0f, gh, W, uh + 0.7f, 0.3f, o, 3, 0.12f);
    si_box(pm, SI_DARK, 0.0f, gh - 0.2f, -fd, W, gh, 0.0f);   /* the five-foot way's ceiling */
    for (int k = 0; k < 3; ++k) {
        const float cx = 0.5f * (o[k][0] + o[k][2]);
        put(pm, PMK_H_WIN_LOUVRE, cx, o[k][1], -0.12f, 1.0f / HK_LOUVRE_W, (o[k][3] - o[k][1]) / HK_LOUVRE_H);
        put(pm, PMK_H_VENT_PANEL, cx, o[k][3] + 0.12f, 0.0f, 1.05f, 1.0f);
        put(pm, PMK_H_SILL_STONE, cx, o[k][1], 0.0f, 1.0f, 1.0f);
    }
    for (int k = 0; k < 4; ++k) put(pm, PMK_H_PILASTER, k == 0 ? 0.2f : k == 3 ? W - 0.2f : 1.775f + 1.45f * (float)(k - 1), gh, 0.0f, 0.8f, uh / HK_COL_H);
    for (int k = 0; k < 2; ++k) put(pm, PMK_H_COLUMN, k ? W - 0.3f : 0.3f, 0.0f, -0.22f, 1.0f, (gh - 0.2f) / HK_COL_H);
    pm_push(pm); pm_translate(pm, 0.0f, gh - 0.05f, 0.0f); hk_run(pm, PMK_H_STRING_COURSE, W, 0.0f); pm_pop(pm);
    pm_push(pm); pm_translate(pm, 0.0f, pt + 0.5f, 0.0f); hk_run(pm, PMK_H_BAY_CORNICE, W, 1.0f); pm_pop(pm);
    put(pm, PMK_H_CREST, 0.5f * W, pt + 0.7f, -0.15f, 1.0f, 1.0f);
    /* the shop's front, set back over the five-foot way */
    const float so[3][4] = { { 1.8f, 0.15f, 3.2f, 2.75f }, { 0.4f, 0.9f, 1.4f, 2.2f }, { 3.6f, 0.9f, 4.6f, 2.2f } };
    pm_push(pm); pm_translate(pm, 0.0f, 0.0f, -fd);
    si_wall(pm, SI_RENDER, 0.0f, 0.0f, W, gh - 0.2f, 0.3f, so, 3, 0.15f);
    for (int s = 0; s < 2; ++s) { pm_push(pm); pm_translate(pm, s ? 2.85f : 2.15f, 0.15f, 0.0f); hk_door(pm, HK_DOOR_4P, HK_CASE_NONE, 0.7f, 2.6f, 0.15f); pm_pop(pm); }
    put(pm, PMK_H_PINTU_PAGAR, 2.5f, 0.15f, 0.0f, 1.0f, 1.0f);
    for (int k = 1; k < 3; ++k) {
        HkWindow w = { HK_FRAME_CASEMENT, HK_SILL_STONE, HK_HEAD_NONE, 0, 1, 1.0f, 1.3f, 0.15f };
        pm_push(pm); pm_translate(pm, 0.5f * (so[k][0] + so[k][2]), so[k][1], 0.0f); hk_window(pm, &w); pm_pop(pm);
    }
    pm_pop(pm);
    for (int k = 0; k < 2; ++k) put(pm, PMK_H_LANTERN_PAPER, k ? 3.6f : 1.4f, gh - 0.2f, -0.9f, 1.0f, 1.0f);
    /* the neighbour: a plain shop front under a canvas awning */
    si_box(pm, SI_SIDING, W, 0.0f, -0.3f, W + 4.0f, gh + uh, 0.0f);
    pm_push(pm); pm_translate(pm, W + 0.5f, 2.6f, 0.0f); hk_run(pm, PMK_H_AWNING, 3.0f, 1.0f); pm_pop(pm);
}
/* 15. The link house (its sheet's panel 1): a terrace house with a front gable and its vent, gridded windows under hoods,
 * the curved car-porch canopy on two posts over the yard. */
static void vig_linkhouse(Pm *pm) {
    const float W = 6.5f, pl = 0.15f, sh = 3.0f, eaves = 6.2f;
    const float o[4][4] = { { 0.6f, pl, 1.5f, pl + 2.2f }, { 2.4f, pl + 0.9f, 5.6f, pl + 2.3f },
                            { 0.7f, pl + sh + 0.9f, 2.9f, pl + sh + 2.3f }, { 3.6f, pl + sh + 0.9f, 5.8f, pl + sh + 2.3f } };
    si_wall(pm, SI_RENDER, 0.0f, 0.0f, W, eaves, 0.25f, o, 4, 0.1f);
    pm_push(pm); pm_translate(pm, 1.05f, pl, 0.0f); hk_door(pm, HK_DOOR_4P, HK_CASE_NONE, 0.9f, 2.2f, 0.1f); pm_pop(pm);
    for (int k = 1; k < 4; ++k) {
        const float cx = 0.5f * (o[k][0] + o[k][2]), w = o[k][2] - o[k][0];
        HkWindow hw = { HK_FRAME_GRID, HK_SILL_CONCRETE, HK_HEAD_NONE, 0, k == 1 ? 1 : 0, w, o[k][3] - o[k][1], 0.1f };
        pm_push(pm); pm_translate(pm, cx, o[k][1], 0.0f); hk_window(pm, &hw); pm_pop(pm);
        if (k > 1) put(pm, PMK_H_WIN_HOOD, o[k][0] - 0.1f, o[k][3] + 0.25f, 0.0f, w + 0.2f, 1.0f);
    }
    si_gable(pm, SI_RENDER, 1.2f, 5.3f, eaves, 1.9f, 0.25f);
    put(pm, PMK_H_GABLE_VENT, 3.25f, eaves + 0.75f, 0.0f, 1.0f, 1.0f);
    float ry, rz;
    si_box(pm, SI_DARK, -0.3f, eaves - 0.02f, 0.0f, W + 0.3f, eaves, 0.5f);
    si_roof(pm, SI_CLAY, -0.3f, W + 0.3f, eaves, 0.5f, 9.0f, 30.0f, 0.1f, &ry, &rz);
    pm_push(pm); pm_translate(pm, -0.3f, ry, rz); hk_ridge(pm, 0, W + 0.6f); pm_pop(pm);
    /* the car porch: its canopy from the wall over the yard, two posts at its front */
    pm_push(pm); pm_translate(pm, 0.0f, 2.75f, 0.0f); hk_run(pm, PMK_H_CARPORT, W, 1.6f); pm_pop(pm);
    for (int k = 0; k < 2; ++k) put(pm, PMK_H_POST_SQUARE, k ? W - 0.15f : 0.15f, 0.0f, HK_CARPORT_D - 0.1f, 1.0f, (2.75f + HK_CARPORT_RISE * sinf(0.8f * PI_F) - 0.14f) / HK_POST_H);
}

/* HM5b1b, South Asia, the Middle East and Africa. */
/* a precast balustrade along z from the origin (out from a wall) for len */
static void run_out(Pm *pm, int module, float x, float y, float z, float len) {
    pm_push(pm); pm_translate(pm, x, y, z); pm_rotate_y(pm, -0.5f * PI_F); hk_run(pm, module, len, 1.0f); pm_pop(pm);
}
/* 16. RCC (the RCC sheet's panel 1): a narrow frame house of three storeys over a shop: chajjas over the windows,
 * ornamental grilles over them, a balcony on precast pierced balustrades (panel 4), the shop under a tin awning; the
 * roof's parapet, starter bars out of its columns, a tank. */
static void vig_rcc(Pm *pm) {
    const float W = 6.0f, gh = 3.2f, sh = 3.0f, top = gh + 3.0f * sh;
    float o[8][4];
    int n = 0;
    o[n][0] = 0.6f; o[n][1] = 0.0f; o[n][2] = 4.4f; o[n][3] = 2.6f; n++;   /* the shop */
    o[n][0] = 4.9f; o[n][1] = 0.0f; o[n][2] = 5.8f; o[n][3] = 2.2f; n++;   /* the stair's door */
    for (int s = 0; s < 3; ++s)
        for (int k = 0; k < 2; ++k) { const float x0 = k ? 3.6f : 0.8f, y0 = gh + sh * (float)s + 0.9f; o[n][0] = x0; o[n][1] = y0; o[n][2] = x0 + 1.5f; o[n][3] = y0 + 1.3f; n++; }
    si_wall(pm, SI_RENDER, 0.0f, 0.0f, W, top, 0.25f, (const float (*)[4])o, n, 0.12f);
    for (int k = 2; k < n; ++k) {
        const float w = o[k][2] - o[k][0], h = o[k][3] - o[k][1], cx = 0.5f * (o[k][0] + o[k][2]);
        HkWindow hw = { HK_FRAME_CASEMENT, HK_SILL_CONCRETE, HK_HEAD_NONE, 0, 0, w, h, 0.12f };
        pm_push(pm); pm_translate(pm, cx, o[k][1], 0.0f); hk_window(pm, &hw); pm_pop(pm);
        put(pm, PMK_H_GRILLE_ORN, cx, o[k][1] - 0.05f, 0.03f, w + 0.1f, h + 0.1f);
        si_box(pm, SI_DARK, o[k][0] - 0.25f, o[k][3] + 0.12f, 0.0f, o[k][2] + 0.25f, o[k][3] + 0.2f, 0.6f);   /* the chajja */
    }
    pm_push(pm); pm_translate(pm, 5.35f, 0.0f, 0.0f); hk_door(pm, HK_DOOR_4P, HK_CASE_NONE, 0.9f, 2.2f, 0.12f); pm_pop(pm);
    /* the first floor's balcony */
    si_box(pm, SI_RENDER, 0.3f, gh - 0.15f, 0.0f, 5.7f, gh, 1.1f);
    pm_push(pm); pm_translate(pm, 0.3f, gh, 1.0f); hk_run(pm, PMK_H_BALUSTRADE_PC, 5.4f, 1.0f); pm_pop(pm);
    run_out(pm, PMK_H_BALUSTRADE_PC, 0.4f, gh, 0.05f, 0.9f);
    run_out(pm, PMK_H_BALUSTRADE_PC, 5.6f, gh, 0.05f, 0.9f);
    /* the shop's awning */
    pm_push(pm); pm_translate(pm, 0.4f, 2.85f, 0.0f); hk_run(pm, PMK_H_AWNING_TIN, 4.2f, 1.0f); pm_pop(pm);
    /* the roof: a parapet, the columns' stubs with their bars, a tank */
    si_box(pm, SI_RENDER, 0.0f, top, -0.2f, W, top + 1.0f, 0.0f);
    for (int k = 0; k < 2; ++k) {
        const float x = k ? W - 0.3f : 0.0f;
        si_box(pm, SI_RENDER, x, top, -0.3f, x + 0.3f, top + 1.4f, 0.0f);
        put(pm, PMK_R_REBAR, x + 0.15f, top + 1.4f, -0.15f, 1.0f, 0.9f);
    }
    pm_push(pm); pm_translate(pm, 4.0f, top, -1.8f); hr_tank(pm, 0, 1.0f, 0.0f); pm_pop(pm);
}
/* 17. The bungalow (the Bungalow sheet's panels 1 and 5): a single storey under a hipped clay roof; a deep veranda on
 * round columns, fretwork friezes between them under its flat roof, pierced balustrades but for the steps' bay; the
 * veranda's parapet carries the deco pediment and its roundel (panel 5). */
static void vig_bungalow(Pm *pm) {
    const float W = 10.0f, eh = 4.2f, vd = 2.6f, deck = 0.45f, vr = 3.2f;
    const float o[3][4] = { { 1.0f, 0.9f, 2.4f, 2.7f }, { 4.3f, deck, 5.7f, deck + 2.5f }, { 7.6f, 0.9f, 9.0f, 2.7f } };
    si_wall(pm, SI_RENDER, 0.0f, 0.0f, W, eh, 0.3f, o, 3, 0.12f);
    for (int k = 0; k < 3; k += 2) {
        HkWindow hw = { HK_FRAME_CASEMENT, HK_SILL_STONE, HK_HEAD_NONE, 0, 1, o[k][2] - o[k][0], o[k][3] - o[k][1], 0.12f };
        pm_push(pm); pm_translate(pm, 0.5f * (o[k][0] + o[k][2]), o[k][1], 0.0f); hk_window(pm, &hw); pm_pop(pm);
    }
    for (int s = 0; s < 2; ++s) { pm_push(pm); pm_translate(pm, s ? 5.35f : 4.65f, deck, 0.0f); hk_door(pm, HK_DOOR_4P, HK_CASE_NONE, 0.7f, 2.5f, 0.12f); pm_pop(pm); }
    si_box(pm, SI_RENDER, -0.2f, 0.0f, 0.0f, W + 0.2f, deck, vd + 0.3f);   /* the veranda's floor */
    si_box(pm, SI_DARK, 3.8f, 0.0f, vd + 0.3f, 6.2f, 0.22f, vd + 0.65f);    /* its step */
    si_box(pm, SI_RENDER, -0.2f, vr, 0.0f, W + 0.2f, vr + 0.25f, vd + 0.3f);   /* its roof */
    si_box(pm, SI_RENDER, -0.2f, vr + 0.25f, vd + 0.1f, W + 0.2f, vr + 0.8f, vd + 0.3f);   /* its parapet */
    put(pm, PMK_H_DECO_ROUNDEL, 0.5f * W, vr + 0.8f, vd + 0.3f, 1.0f, 1.0f);
    const float cx[4] = { 0.3f, 3.5f, 6.5f, 9.7f };
    for (int k = 0; k < 4; ++k) put(pm, PMK_H_COLUMN, cx[k], deck, vd, 1.0f, (vr - deck) / HK_COL_H);
    for (int b = 0; b < 3; ++b) {
        const float x0 = cx[b] + 0.25f, x1 = cx[b + 1] - 0.25f;
        pm_push(pm); pm_translate(pm, x0, vr, vd); hk_run(pm, PMK_H_FRIEZE, x1 - x0, 1.0f); pm_pop(pm);
        if (b != 1) { pm_push(pm); pm_translate(pm, x0, deck, vd); hk_run(pm, PMK_H_BALUSTRADE_PC, x1 - x0, 1.0f); pm_pop(pm); }
    }
    float ry, rz;
    si_roof(pm, SI_CLAY, -0.4f, W + 0.4f, eh, 0.4f, 9.0f, 25.0f, 0.1f, &ry, &rz);
    pm_push(pm); pm_translate(pm, -0.4f, ry, rz); hk_ridge(pm, 0, W + 0.8f); pm_pop(pm);
}
/* 18. The Middle Eastern villa (its sheet's panel 1, with panels 4 and 5's pieces): a two-storey stone block, crenellated;
 * the door under a pointed arch in its carved surround; a mashrabiya oriel (panel 4) and a girih screen over the upper
 * windows; a wind tower on the roof (panel 5). */
static void vig_mena(Pm *pm) {
    const float W = 10.0f, H = 7.2f, cx = 5.0f, apex = hk_arch_apex(0.0f), hw = 0.5f * HK_ARCH_W;
    const float o[5][4] = { { cx - hw, 0.0f, cx + hw, apex }, { 1.4f, 4.3f, 3.0f, 5.9f }, { 7.0f, 3.9f, 9.4f, 6.3f },
                            { 1.2f, 1.0f, 2.8f, 2.4f }, { 7.4f, 1.0f, 9.0f, 2.4f } };
    si_wall(pm, SI_RENDER, 0.0f, 0.0f, W, H, 0.3f, o, 5, 0.15f);
    put(pm, PMK_H_ARCH_SURROUND, cx, 0.0f, 0.0f, 1.0f, 1.0f);
    put(pm, PMK_H_DOOR_STUDDED_ARCH, cx, 0.0f, -0.12f, 1.0f, 1.0f);
    for (int k = 3; k < 5; ++k) {
        HkWindow w = { HK_FRAME_GRID, HK_SILL_STONE, HK_HEAD_NONE, 0, 1, o[k][2] - o[k][0], o[k][3] - o[k][1], 0.15f };
        pm_push(pm); pm_translate(pm, 0.5f * (o[k][0] + o[k][2]), o[k][1], 0.0f); hk_window(pm, &w); pm_pop(pm);
    }
    put(pm, PMK_H_MASHRABIYA, 2.2f, 4.0f, 0.0f, 1.0f, 1.0f);
    for (int i = 0; i < 2; ++i) for (int j = 0; j < 2; ++j) put(pm, PMK_H_GIRIH, 7.0f + HK_GIRIH * (float)i, 3.9f + HK_GIRIH * (float)j, 0.05f, 1.0f, 1.0f);
    for (int k = 0; k < 11; ++k) { const float x = 0.1f + 0.92f * (float)k; si_box(pm, SI_RENDER, x, H, -0.3f, x + 0.5f, H + 0.6f, 0.0f); }
    si_box(pm, SI_RENDER, 0.0f, H - 0.2f, -8.0f, W, H, -0.3f);   /* the roof */
    put(pm, PMK_H_WIND_TOWER, 7.6f, H, -3.0f, 1.0f, 1.0f);
}
/* 19. The courtyard house (its sheet's panel 1, with panels 2 and 4): a blank crenellated wall, the great studded door
 * under its pointed arch, a square studded door to the side; small windows behind timber lattice; waterspouts through
 * the parapet (panel 4); a mashrabiya (panel 2). */
static void vig_courtyard(Pm *pm) {
    const float W = 13.0f, H = 5.6f, cx = 5.2f, apex = hk_arch_apex(0.0f), hw = 0.5f * HK_ARCH_W;
    const float o[6][4] = { { cx - hw, 0.0f, cx + hw, apex }, { 10.4f, 0.0f, 12.0f, HK_STUD_H }, { 7.6f, 2.0f, 8.4f, 3.0f },
                            { 2.8f, 2.0f, 3.6f, 3.0f }, { 0.9f, 3.9f, 2.9f, 5.1f }, { 8.8f, 3.8f, 9.4f, 4.6f } };
    si_wall(pm, SI_RENDER, 0.0f, 0.0f, W, H, 0.4f, o, 6, 0.2f);
    put(pm, PMK_H_ARCH_SURROUND, cx, 0.0f, 0.0f, 1.0f, 1.0f);
    put(pm, PMK_H_DOOR_STUDDED_ARCH, cx, 0.0f, -0.15f, 1.0f, 1.0f);
    put(pm, PMK_H_DOOR_STUDDED, 11.2f, 0.0f, -0.15f, 1.0f, 1.0f);
    pm_push(pm); pm_translate(pm, 10.2f, HK_STUD_H, 0.0f); hk_run(pm, PMK_H_LINTEL_STONE, 2.0f, 0.0f); pm_pop(pm);
    for (int k = 2; k < 6; ++k) {
        if (k == 4) continue;
        const float w = o[k][2] - o[k][0], h = o[k][3] - o[k][1];
        put(pm, PMK_H_GRILLE_LATTICE, 0.5f * (o[k][0] + o[k][2]), o[k][1] - 0.06f, 0.0f, w + 0.12f, h + 0.12f);
    }
    put(pm, PMK_H_MASHRABIYA, 1.9f, 3.6f, 0.0f, 1.0f, 1.0f);
    for (int k = 0; k < 4; ++k) put(pm, PMK_H_WATERSPOUT, 4.0f + 2.6f * (float)k, H - 0.45f, 0.0f, 1.0f, 1.0f);
    for (int k = 0; k < 14; ++k) { const float x = 0.1f + 0.93f * (float)k; si_box(pm, SI_RENDER, x, H, -0.4f, x + 0.5f, H + 0.55f, 0.0f); }
}
/* 20. The block house (the Block sheet's panels 1 and 4): a single storey of rendered block under a hipped sheet roof;
 * glass louvre windows behind bars, a tin awning over them (panel 4), a barred security door over the front door, a
 * breeze-block screen at the side. */
static void vig_block(Pm *pm) {
    const float W = 9.0f, eh = 3.0f, pl = 0.3f, dx = 5.05f;
    const float o[3][4] = { { 0.9f, 1.1f, 0.9f + HK_JAL_W, 1.1f + HK_JAL_H }, { 2.8f, 1.1f, 2.8f + HK_JAL_W, 1.1f + HK_JAL_H },
                            { dx - 0.5f * HK_SEC_W, pl, dx + 0.5f * HK_SEC_W, pl + HK_SEC_H } };
    si_wall(pm, SI_RENDER, 0.0f, 0.0f, W, eh, 0.2f, o, 3, 0.1f);
    si_box(pm, SI_DARK, -0.1f, 0.0f, 0.0f, W + 0.1f, pl, 0.35f);   /* the plinth */
    for (int k = 0; k < 2; ++k) {
        const float cx = 0.5f * (o[k][0] + o[k][2]);
        put(pm, PMK_H_WIN_JALOUSIE, cx, o[k][1], -0.1f, 1.0f, 1.0f);
        put(pm, PMK_H_GRILLE, cx, o[k][1] - 0.05f, 0.0f, HK_JAL_W + 0.1f, HK_JAL_H + 0.1f);
        put(pm, PMK_H_SILL_CONCRETE, o[k][0] - 0.08f, o[k][1], 0.0f, HK_JAL_W + 0.16f, 1.0f);
    }
    pm_push(pm); pm_translate(pm, dx, pl, 0.0f); hk_door(pm, HK_DOOR_4P, HK_CASE_NONE, HK_SEC_W, HK_SEC_H, 0.12f); pm_pop(pm);
    put(pm, PMK_H_DOOR_SECURITY, dx, pl, 0.0f, 1.0f, 1.0f);
    pm_push(pm); pm_translate(pm, 0.5f, 2.6f, 0.0f); hk_run(pm, PMK_H_AWNING_TIN, 3.6f, 1.0f); pm_pop(pm);
    /* the yard's screen wall at the side */
    si_box(pm, SI_RENDER, W, 0.0f, 0.6f, W + 0.2f, 1.7f, 3.0f);
    pm_push(pm); pm_translate(pm, W + 0.2f, 0.4f, 1.8f); pm_rotate_y(pm, -0.5f * PI_F); pm_translate(pm, -1.2f, 0.0f, 0.0f); hr_breeze(pm, 0, 2.4f, HR_BREEZE); pm_pop(pm);
    float ry, rz;
    si_roof(pm, SI_SLATE, -0.4f, W + 0.4f, eh, 0.5f, 8.0f, 18.0f, 0.06f, &ry, &rz);
}
/* 21. The walled compound (its sheet's panel 3): a rendered wall with razor wire over it, piers either side of a pierced
 * gate, CCTV cameras and lanterns on the piers; behind, a two-storey house with an upper veranda on round columns and
 * a pierced balustrade (the columns and balustrade shared). */
static void vig_walled(Pm *pm) {
    const float wh = 2.6f;
    si_box(pm, SI_RENDER, 0.0f, 0.0f, -0.2f, 4.2f, wh, 0.0f);
    si_box(pm, SI_RENDER, 7.8f, 0.0f, -0.2f, 12.0f, wh, 0.0f);
    for (int k = 0; k < 2; ++k) {
        const float x = k ? 7.2f : 4.2f;
        si_box(pm, SI_RENDER, x, 0.0f, -0.35f, x + 0.6f, wh + 0.4f, 0.1f);
        put(pm, PMK_H_CCTV, x + 0.3f, wh + 0.1f, 0.1f, 1.0f, 1.0f);
        put(pm, PMK_R_LANTERN, x + 0.3f, 1.9f, 0.1f, 1.0f, 1.0f);
        pm_push(pm); pm_translate(pm, k ? 6.0f : 4.8f, 0.05f, -0.1f); pm_scale(pm, 1.2f, 2.3f, 1.0f); pm_place(pm, PMK_R_GATE_PIERCED); pm_pop(pm);
    }
    put(pm, PMK_H_CCTV, 11.7f, wh - 0.3f, 0.0f, 1.0f, 1.0f);
    pm_push(pm); pm_translate(pm, 0.0f, wh, -0.1f); hr_razor(pm, 4.2f); pm_pop(pm);
    pm_push(pm); pm_translate(pm, 7.8f, wh, -0.1f); hr_razor(pm, 4.2f); pm_pop(pm);
    /* the house behind */
    const float hz = -6.0f, sh = 3.3f, top = 2.0f * sh;
    const float o[4][4] = { { 1.5f, 0.9f, 3.1f, 2.4f }, { 8.9f, 0.9f, 10.5f, 2.4f }, { 3.5f, sh + 0.2f, 5.3f, sh + 2.6f }, { 6.7f, sh + 0.2f, 8.5f, sh + 2.6f } };
    pm_push(pm); pm_translate(pm, 0.0f, 0.0f, hz);
    si_wall(pm, SI_RENDER, 0.5f, 0.0f, 11.0f, top + 0.4f, 0.3f, o, 4, 0.12f);
    si_box(pm, SI_RENDER, 0.5f, sh - 0.2f, 0.0f, 11.5f, sh, 2.2f);   /* the upper veranda's floor */
    si_box(pm, SI_RENDER, 0.5f, top, 0.0f, 11.5f, top + 0.2f, 2.4f);  /* its roof */
    for (int k = 0; k < 4; ++k) put(pm, PMK_H_COLUMN, 0.8f + 3.4f * (float)k, sh, 2.0f, 0.8f, (top - sh) / HK_COL_H);
    for (int b = 0; b < 3; ++b) { pm_push(pm); pm_translate(pm, 1.05f + 3.4f * (float)b, sh, 2.0f); hk_run(pm, PMK_H_BALUSTRADE_PC, 2.9f, 1.0f); pm_pop(pm); }
    float ry, rz;
    si_roof(pm, SI_CLAY, 0.2f, 11.8f, top + 0.2f, 2.6f, 11.0f, 24.0f, 0.1f, &ry, &rz);
    pm_pop(pm);
    pm_push(pm); pm_translate(pm, 12.6f, 0.0f, -9.0f); hr_tank(pm, 0, 1.0f, 3.5f); pm_pop(pm);
}

/* HM5b1c, Southern Europe and Latin America. */
/* the corners between a square opening (cx -+R, up to S + R over y0) and its round arch, filled with the wall's stand-in */
static void si_arch_fill(Pm *pm, int part, float cx, float y0, float R, float S, float t) {
    si(pm, part);
    for (int s = 0; s < 2; ++s) {
        float p[12][2], q[12][2];
        int n = 0;
        for (int k = 0; k <= 8; ++k) { const float a = PI_F - 0.5f * PI_F * (float)k / 8.0f; p[n][0] = R * cosf(a); p[n][1] = S + R * sinf(a); n++; }
        p[n][0] = -R; p[n][1] = S + R; n++;
        for (int i = 0; i < n; ++i) { const int j = s ? n - 1 - i : i; q[i][0] = (s ? -1.0f : 1.0f) * p[j][0]; q[i][1] = p[j][1]; }
        pm_push(pm); pm_translate(pm, cx, y0, 0.0f); pm_extrude(pm, (const float (*)[2])q, n, -t, 0.0f); pm_pop(pm);
    }
    si_end(pm);
}
/* a window dressed the Southern European way: its frame, an architrave stretched to it, a cornice head on top if asked */
static void seu_window(Pm *pm, float cx, float y, float w, float h, int frame, int shutters, int cornice) {
    HkWindow hw = { (uint8_t)frame, HK_SILL_STONE, HK_HEAD_NONE, (uint8_t)shutters, 0, w, h, 0.12f };
    pm_push(pm); pm_translate(pm, cx, y, 0.0f); hk_window(pm, &hw); pm_pop(pm);
    const float sx = w / HK_ARCHI_W, sy = h / HK_ARCHI_H;
    put(pm, PMK_H_ARCHITRAVE, cx, y, 0.0f, sx, sy);
    if (!cornice) return;
    const float half = (0.5f * HK_ARCHI_W + HK_ARCHI_B + 0.07f) * sx + 0.06f;
    pm_push(pm); pm_translate(pm, cx - half, y + (HK_ARCHI_H + HK_ARCHI_B) * sy, 0.0f); hk_run(pm, PMK_H_CORNICE_HEAD, 2.0f * half, 0.0f); pm_pop(pm);
}
/* a balcony slab out from a wall over x0..x1 at y (its top), d deep, on consoles, an iron rail round it */
static void seu_balcony(Pm *pm, float x0, float x1, float y, float d, int ornate) {
    si_box(pm, SI_RENDER, x0, y - 0.14f, 0.0f, x1, y, d);
    for (int k = 0; k < 2; ++k) put(pm, PMK_H_CONSOLE, k ? x1 - 0.15f : x0 + 0.15f, y - 0.14f, 0.0f, 1.0f, 1.0f);
    pm_push(pm); pm_translate(pm, x0 + 0.04f, y, d - 0.04f); hk_rail(pm, ornate, x1 - x0 - 0.08f, 1); pm_pop(pm);
    run_out(pm, ornate ? PMK_H_RAIL_ORNATE : PMK_H_RAIL_IRON, x0 + 0.04f, y, 0.05f, d - 0.09f);
    run_out(pm, ornate ? PMK_H_RAIL_ORNATE : PMK_H_RAIL_IRON, x1 - 0.04f, y, 0.05f, d - 0.09f);
}
/* 22. The Southern European villa (its sheet's panel 1, with panel 4's pergola): two storeys of render on quoins under a
 * clay roof on rafter tails; the door in a round-arched stone surround, urns either side; windows in eared architraves
 * with cornice heads and louvred shutters; the middle one onto an iron balcony on consoles; a pergola over the terrace. */
static void vig_villa_seu(Pm *pm) {
    const float W = 9.0f, pl = 0.3f, sh = 3.2f, eaves = pl + 2.0f * sh + 0.2f, cx = 4.5f, R = 0.5f * HK_RARCH_W, S = HK_RARCH_SPRING;
    const float o[6][4] = { { cx - R, pl, cx + R, pl + S + R }, { 1.3f, pl + 0.9f, 2.3f, pl + 2.5f }, { 6.7f, pl + 0.9f, 7.7f, pl + 2.5f },
                            { 1.3f, pl + sh + 0.7f, 2.3f, pl + sh + 2.3f }, { cx - 0.55f, pl + sh + 0.05f, cx + 0.55f, pl + sh + 2.35f },
                            { 6.7f, pl + sh + 0.7f, 7.7f, pl + sh + 2.3f } };
    si_wall(pm, SI_RENDER, 0.0f, 0.0f, W, eaves, 0.3f, o, 6, 0.12f);
    si_arch_fill(pm, SI_RENDER, cx, pl, R, S, 0.3f);
    si_box(pm, SI_DARK, cx - R - 0.3f, 0.0f, 0.0f, cx + R + 0.3f, pl, 0.6f);   /* the step */
    put(pm, PMK_H_ARCH_STONE, cx, pl, 0.0f, 1.0f, 1.0f);
    pm_push(pm); pm_translate(pm, cx, pl, 0.0f); hk_door(pm, HK_DOOR_6P, HK_CASE_NONE, 2.0f * R, S, 0.15f); pm_pop(pm);
    for (int k = 1; k < 6; ++k) {
        if (k == 4) continue;
        seu_window(pm, 0.5f * (o[k][0] + o[k][2]), o[k][1], o[k][2] - o[k][0], o[k][3] - o[k][1], HK_FRAME_CASEMENT, HK_SHUT_LOUVRE, k >= 3);
    }
    seu_window(pm, cx, o[4][1], o[4][2] - o[4][0], o[4][3] - o[4][1], HK_FRAME_FRENCH, HK_SHUT_LOUVRE, 1);
    seu_balcony(pm, cx - 1.1f, cx + 1.1f, pl + sh + 0.05f, 0.75f, 0);
    pm_push(pm); pm_translate(pm, W, 0.0f, 0.0f); hk_quoins(pm, eaves); pm_pop(pm);
    pm_push(pm); pm_translate(pm, 0.0f, 0.0f, 0.0f); pm_rotate_y(pm, -0.5f * PI_F); hk_quoins(pm, eaves); pm_pop(pm);
    /* the pergola over the terrace in front of the left-hand room */
    const float py = pl + 2.95f;
    pm_push(pm); pm_translate(pm, 0.0f, py, 0.0f); hk_run(pm, PMK_H_PERGOLA, 3.0f, 1.0f); pm_pop(pm);
    for (int k = 0; k < 2; ++k) put(pm, PMK_H_PERGOLA_POST, k ? 2.85f : 0.15f, 0.0f, HK_PERGOLA_D - 0.39f, 1.0f, py - 0.4f);
    float ry, rz;
    si_roof(pm, SI_CLAY, -0.5f, W + 0.5f, eaves, 0.55f, 10.0f, 25.0f, 0.1f, &ry, &rz);
    pm_push(pm); pm_translate(pm, -0.5f, ry, rz); hk_ridge(pm, 0, W + 1.0f); pm_pop(pm);
    pm_push(pm); pm_translate(pm, 0.0f, eaves, 0.0f); hk_rafter_tails(pm, W, 0.6f, 25.0f, 0.5f); pm_pop(pm);
}
/* 23. The townhouse (its sheet's panel 1, with panel 3's blind): a tall narrow front of three storeys over the ground
 * between its neighbours; the double door under its transom in an architrave; French windows in architraves onto iron
 * balconettes on consoles; a roller blind half down from its box; an urn by the door. */
static void vig_townhouse(Pm *pm) {
    const float W = 6.0f, pl = 0.15f, gh = 3.7f, sh = 3.3f, top = gh + 3.0f * sh;
    float o[8][4];
    int n = 0;
    o[n][0] = 1.0f; o[n][1] = pl; o[n][2] = 1.0f + HK_DDOOR_W; o[n][3] = pl + HK_DDOOR_H; n++;
    o[n][0] = 3.7f; o[n][1] = 1.0f; o[n][2] = 4.9f; o[n][3] = 2.9f; n++;
    for (int s = 0; s < 3; ++s)
        for (int k = 0; k < 2; ++k) { const float x0 = k ? 3.75f : 1.1f, y0 = gh + sh * (float)s + 0.05f; o[n][0] = x0; o[n][1] = y0; o[n][2] = x0 + 1.1f; o[n][3] = y0 + 2.3f; n++; }
    si_wall(pm, SI_RENDER, 0.0f, 0.0f, W, top, 0.3f, (const float (*)[4])o, n, 0.12f);
    const float dx = 1.0f + 0.5f * HK_DDOOR_W;
    put(pm, PMK_H_DOOR_TRANSOM, dx, pl, -0.15f, 1.0f, 1.0f);
    {
        const float sx = HK_DDOOR_W / HK_ARCHI_W, sy = HK_DDOOR_H / HK_ARCHI_H, half = (0.5f * HK_ARCHI_W + HK_ARCHI_B + 0.07f) * sx + 0.06f;
        put(pm, PMK_H_ARCHITRAVE, dx, pl, 0.0f, sx, sy);
        pm_push(pm); pm_translate(pm, dx - half, pl + (HK_ARCHI_H + HK_ARCHI_B) * sy, 0.0f); hk_run(pm, PMK_H_CORNICE_HEAD, 2.0f * half, 0.0f); pm_pop(pm);
    }
    seu_window(pm, 4.3f, o[1][1], 1.2f, 1.9f, HK_FRAME_CASEMENT, 0, 0);
    put(pm, PMK_H_GRILLE, 4.3f, o[1][1] - 0.05f, 0.0f, 1.3f, 2.0f);
    for (int k = 2; k < n; ++k) {
        const float cx = 0.5f * (o[k][0] + o[k][2]), w = o[k][2] - o[k][0], h = o[k][3] - o[k][1];
        seu_window(pm, cx, o[k][1], w, h, HK_FRAME_FRENCH, 0, k < 4);
        seu_balcony(pm, o[k][0] - 0.2f, o[k][2] + 0.2f, o[k][1], 0.45f, 1);
    }
    /* the blind half down over the second floor's right-hand window, in its box over the head */
    {
        const float x0 = o[5][0] - 0.03f, w = o[5][2] - o[5][0] + 0.06f, y = o[5][3] + 0.01f;
        pm_push(pm); pm_translate(pm, x0, y, 0.0f); pm_scale(pm, w, 1.0f, 1.0f); pm_place(pm, PMK_H_BLIND_BOX); pm_pop(pm);
        pm_push(pm); pm_translate(pm, x0, y, 0.0f); pm_scale(pm, w, 1.25f, 1.0f); pm_place(pm, PMK_H_BLIND); pm_pop(pm);
    }
    pm_push(pm); pm_translate(pm, 0.0f, gh - 0.1f, 0.0f); hk_run(pm, PMK_H_STRING_COURSE, W, 0.0f); pm_pop(pm);
    pm_push(pm); pm_translate(pm, 0.0f, top - 0.3f, 0.0f); hk_run(pm, PMK_H_BAY_CORNICE, W, 1.0f); pm_pop(pm);
    float ry, rz;
    si_roof(pm, SI_CLAY, -0.05f, W + 0.05f, top, 0.35f, 10.0f, 26.0f, 0.1f, &ry, &rz);
    /* the neighbours */
    si_box(pm, SI_SIDING, -4.0f, 0.0f, -0.3f, 0.0f, top - 1.5f, 0.0f);
    si_box(pm, SI_BRICK, W, 0.0f, -0.3f, W + 4.0f, top + 0.8f, 0.0f);
}
/* a frame member from (x0, y0) along x for len (a beam), or up y (a column: x its middle) */
static void frame_beam(Pm *pm, float x0, float y0, float len) {
    pm_push(pm); pm_translate(pm, x0, y0, 0.0f); pm_scale(pm, len, 1.0f, 1.0f); pm_place(pm, PMK_H_FRAME_STRIP); pm_pop(pm);
}
static void frame_col(Pm *pm, float x, float y0, float len) {
    pm_push(pm); pm_translate(pm, x + 0.5f * HK_FRAME_W, y0, 0.0f); pm_rotate_z(pm, 0.5f * PI_F); pm_scale(pm, len, 1.0f, 1.0f); pm_place(pm, PMK_H_FRAME_STRIP); pm_pop(pm);
}
/* 24. The self-built house (its sheet's panel 1): four storeys of hollow brick in an exposed concrete frame, columns
 * and beams proud of it; the corner shop under a canvas awning; steel-framed windows behind grilles; a balcony; on the
 * roof the columns' starter bars and a tank. */
static void vig_selfbuilt(Pm *pm) {
    const float W = 6.6f, gh = 3.1f, sh = 2.9f, top = gh + 3.0f * sh;
    float o[10][4];
    int n = 0;
    o[n][0] = 0.4f; o[n][1] = 0.1f; o[n][2] = 3.9f; o[n][3] = 2.6f; n++;   /* the shop */
    o[n][0] = 4.6f; o[n][1] = 0.1f; o[n][2] = 5.6f; o[n][3] = 2.3f; n++;   /* the stair's door */
    for (int s = 0; s < 3; ++s)
        for (int k = 0; k < 2; ++k) { const float x0 = k ? 3.8f : 0.6f, y0 = gh + sh * (float)s + 0.9f; o[n][0] = x0; o[n][1] = y0; o[n][2] = x0 + 2.0f; o[n][3] = y0 + 1.3f; n++; }
    si_wall(pm, SI_BRICK, 0.0f, 0.0f, W, top, 0.25f, (const float (*)[4])o, n, 0.1f);
    for (int k = 2; k < n; ++k) {
        const float w = o[k][2] - o[k][0], h = o[k][3] - o[k][1], cx = 0.5f * (o[k][0] + o[k][2]);
        HkWindow hw = { HK_FRAME_GRID, HK_SILL_CONCRETE, HK_HEAD_NONE, 0, 0, w, h, 0.1f };
        pm_push(pm); pm_translate(pm, cx, o[k][1], 0.0f); hk_window(pm, &hw); pm_pop(pm);
        put(pm, PMK_H_GRILLE, cx, o[k][1] - 0.05f, 0.0f, w + 0.1f, h + 0.1f);
    }
    pm_push(pm); pm_translate(pm, 5.1f, 0.1f, 0.0f); hk_door(pm, HK_DOOR_4P, HK_CASE_NONE, 0.9f, 2.2f, 0.1f); pm_pop(pm);
    /* the frame: columns at the ends and the middle, a beam at each floor and the roof */
    const float cols[3] = { 0.0f, 3.3f - 0.5f * HK_FRAME_W, W - HK_FRAME_W };
    for (int k = 0; k < 3; ++k) frame_col(pm, cols[k] + 0.5f * HK_FRAME_W, 0.0f, top + 0.15f);
    for (int s = 1; s <= 3; ++s) frame_beam(pm, 0.0f, gh + sh * (float)(s - 1) - HK_FRAME_W, W);
    frame_beam(pm, 0.0f, top - HK_FRAME_W + 0.15f, W);
    /* the shop's awning; the second floor's balcony */
    pm_push(pm); pm_translate(pm, 0.3f, 2.75f, 0.0f); hk_run(pm, PMK_H_AWNING, 3.7f, 1.0f); pm_pop(pm);
    const float by = gh + sh;
    si_box(pm, SI_RENDER, 0.4f, by - 0.15f, 0.0f, 3.0f, by, 0.9f);
    pm_push(pm); pm_translate(pm, 0.45f, by, 0.85f); hr_rail(pm, 2.5f); pm_pop(pm);
    /* the roof: the columns' stubs with their bars, a tank on a stand */
    for (int k = 0; k < 3; ++k) {
        const float x = cols[k];
        si_box(pm, SI_RENDER, x, top + 0.15f, -0.25f, x + HK_FRAME_W, top + 0.9f, 0.0f);
        put(pm, PMK_R_REBAR, x + 0.5f * HK_FRAME_W, top + 0.9f, -0.12f, 1.0f, 0.9f);
    }
    pm_push(pm); pm_translate(pm, 4.6f, top + 0.15f, -1.5f); hr_tank(pm, 0, 1.0f, 1.0f); pm_pop(pm);
    si_box(pm, SI_RENDER, 0.0f, top - 0.1f, -6.0f, W, top + 0.15f, 0.0f);
}
/* 25. The colonial house (its sheet's panel 1): one tall storey of render, a deep tile eave on carved corbels; the
 * studded door in a round-arched stone surround with a crest over it; iron rejas with their crests over the windows. */
static void vig_colonial(Pm *pm) {
    const float W = 11.0f, eaves = 4.4f, cx = 5.5f, R = 0.5f * HK_RARCH_W, S = HK_RARCH_SPRING, ov = 1.0f;
    const float o[3][4] = { { cx - R, 0.0f, cx + R, S + R }, { 1.6f, 0.8f, 2.8f, 2.4f }, { 8.2f, 0.8f, 9.4f, 2.4f } };
    si_wall(pm, SI_RENDER, 0.0f, 0.0f, W, eaves, 0.4f, o, 3, 0.15f);
    si_arch_fill(pm, SI_RENDER, cx, 0.0f, R, S, 0.4f);
    put(pm, PMK_H_ARCH_STONE, cx, 0.0f, 0.0f, 1.0f, 1.0f);
    put(pm, PMK_H_DOOR_STUDDED, cx, 0.0f, -0.15f, HK_RARCH_W / HK_ARCH_W, S / HK_STUD_H);
    put(pm, PMK_H_WIN_CREST, cx, S + R + 0.32f, 0.0f, 1.0f, 1.0f);
    for (int k = 1; k < 3; ++k) {
        const float wx = 0.5f * (o[k][0] + o[k][2]);
        HkWindow hw = { HK_FRAME_CASEMENT, HK_SILL_STONE, HK_HEAD_NONE, 0, 0, 1.2f, 1.6f, 0.15f };
        pm_push(pm); pm_translate(pm, wx, o[k][1], 0.0f); hk_window(pm, &hw); pm_pop(pm);
        put(pm, PMK_H_REJA, wx, o[k][1] - 0.1f, 0.0f, 1.1f, 1.1f);
    }
    si_box(pm, SI_BRICK, 0.0f, 0.0f, 0.0f, W, 0.6f, 0.04f);   /* the painted plinth band */
    for (int k = 0; k < 16; ++k) put(pm, PMK_H_CORBEL_CARVED, 0.3f + 0.69f * (float)k, eaves, 0.0f, 1.0f, 1.0f);
    float ry, rz;
    si_roof(pm, SI_CLAY, -0.4f, W + 0.4f, eaves, ov, 10.0f, 22.0f, 0.12f, &ry, &rz);
    pm_push(pm); pm_translate(pm, -0.4f, ry, rz); hk_ridge(pm, 0, W + 0.8f); pm_pop(pm);
}
/* 26. The colonial house of two storeys (its sheet's panels 2 and 5): a long timber balcony on carved brackets, turned
 * balusters, French windows onto it; the transom door in an architrave under a stucco crest, crests over the ground's
 * windows behind their rejas. */
static void vig_colonial2(Pm *pm) {
    const float W = 10.0f, gh = 3.8f, sh = 3.4f, eaves = gh + sh + 0.3f, cx = 5.0f, bd = 1.15f, dh = 2.7f;
    const float o[6][4] = { { cx - 0.5f * HK_DDOOR_W, 0.0f, cx + 0.5f * HK_DDOOR_W, dh }, { 1.4f, 0.8f, 2.6f, 2.3f }, { 7.4f, 0.8f, 8.6f, 2.3f },
                            { 1.5f, gh + 0.05f, 2.6f, gh + 2.45f }, { cx - 0.55f, gh + 0.05f, cx + 0.55f, gh + 2.45f }, { 7.4f, gh + 0.05f, 8.5f, gh + 2.45f } };
    si_wall(pm, SI_RENDER, 0.0f, 0.0f, W, eaves, 0.35f, o, 6, 0.15f);
    put(pm, PMK_H_DOOR_TRANSOM, cx, 0.0f, -0.15f, 1.0f, dh / HK_DDOOR_H);
    const float sx = HK_DDOOR_W / HK_ARCHI_W, sy = dh / HK_ARCHI_H;
    put(pm, PMK_H_ARCHITRAVE, cx, 0.0f, 0.0f, sx, sy);
    put(pm, PMK_H_WIN_CREST, cx, (HK_ARCHI_H + HK_ARCHI_B) * sy, 0.0f, 1.0f, 1.0f);
    for (int k = 1; k < 3; ++k) {
        const float wx = 0.5f * (o[k][0] + o[k][2]);
        HkWindow hw = { HK_FRAME_CASEMENT, HK_SILL_STONE, HK_HEAD_NONE, 0, 0, 1.2f, 1.5f, 0.15f };
        pm_push(pm); pm_translate(pm, wx, o[k][1], 0.0f); hk_window(pm, &hw); pm_pop(pm);
        put(pm, PMK_H_REJA, wx, o[k][1] - 0.1f, 0.0f, 1.1f, 1.7f / HK_REJA_H);
        put(pm, PMK_H_WIN_CREST, wx, o[k][3] + 0.1f, 0.0f, 0.9f, 0.9f);
    }
    for (int k = 3; k < 6; ++k) {
        const float wx = 0.5f * (o[k][0] + o[k][2]);
        HkWindow hw = { HK_FRAME_FRENCH, HK_SILL_NONE, HK_HEAD_NONE, 0, 0, o[k][2] - o[k][0], o[k][3] - o[k][1], 0.15f };
        pm_push(pm); pm_translate(pm, wx, o[k][1], 0.0f); hk_window(pm, &hw); pm_pop(pm);
    }
    /* the balcony: its floor on brackets, the rail round it */
    const float bx0 = 0.6f, bx1 = W - 0.6f;
    si_box(pm, SI_DARK, bx0, gh - 0.12f, 0.0f, bx1, gh, bd);
    const float bxs[4] = { bx0 + 0.25f, 3.45f, 6.55f, bx1 - 0.25f };   /* between the crests under it */
    for (int k = 0; k < 4; ++k) put(pm, PMK_H_BRACKET_TIMBER, bxs[k], gh - 0.12f, 0.0f, 1.0f, 1.0f);
    pm_push(pm); pm_translate(pm, bx0, gh, bd - 0.06f); hk_run(pm, PMK_H_BALUSTER_TIMBER, bx1 - bx0 - 0.1f, 1.0f); pm_pop(pm);
    put(pm, PMK_H_PERGOLA_POST, bx1 - 0.05f, gh, bd - 0.06f, 0.8f, HK_TBAL_H + 0.06f);
    run_out(pm, PMK_H_BALUSTER_TIMBER, bx0 + 0.05f, gh, 0.05f, bd - 0.16f);
    run_out(pm, PMK_H_BALUSTER_TIMBER, bx1 - 0.05f, gh, 0.05f, bd - 0.16f);
    for (int k = 0; k < 14; ++k) put(pm, PMK_H_CORBEL_CARVED, 0.3f + 0.72f * (float)k, eaves, 0.0f, 1.0f, 1.0f);
    float ry, rz;
    si_roof(pm, SI_CLAY, -0.4f, W + 0.4f, eaves, 1.3f, 10.0f, 22.0f, 0.12f, &ry, &rz);
    pm_push(pm); pm_translate(pm, -0.4f, ry, rz); hk_ridge(pm, 0, W + 0.8f); pm_pop(pm);
}

/* HM5n1, North America. */
/* a run module along a slope in a frame whose y stays plumb (a stair's rail, its pickets upright): from (x, y, z) along
 * +z for `run` metres rising `rise`, stretched to it (y by sy) */
static void run_plumb_z(Pm *pm, int module, float x, float y, float z, float run, float rise, float sy) {
    const float o[3] = { x, y, z }, ex[3] = { 0.0f, rise, run }, ey[3] = { 0.0f, sy, 0.0f }, ez[3] = { -1.0f, 0.0f, 0.0f };
    pm_push(pm); pm_frame(pm, o, ex, ey, ez); pm_place(pm, module); pm_pop(pm);
}
/* a timber member from a to b (world points in the vignette's frame), its section's z along `side` */
static void lab_member(Pm *pm, float ax, float ay, float az, float bx_, float by, float bz) {
    const float a[3] = { ax, ay, az }, d[3] = { bx_ - ax, by - ay, bz - az };
    const float l = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    if (l < 1e-3f) return;
    /* x along d, z level and square to it, y their cross (up-ish) */
    float ez[3] = { -d[2], 0.0f, d[0] };
    float lz = sqrtf(ez[0] * ez[0] + ez[2] * ez[2]);
    if (lz < 1e-4f) { ez[0] = 0.0f; ez[2] = 1.0f; lz = 1.0f; }
    ez[0] /= lz; ez[2] /= lz;
    const float ex[3] = { d[0], d[1], d[2] };
    float ey[3] = { ez[1] * d[2] - ez[2] * d[1], ez[2] * d[0] - ez[0] * d[2], ez[0] * d[1] - ez[1] * d[0] };
    const float ly = sqrtf(ey[0] * ey[0] + ey[1] * ey[1] + ey[2] * ey[2]);
    for (int i = 0; i < 3; ++i) ey[i] /= ly;
    const float o[3] = { a[0] - 0.5f * HK_TMEMBER * ez[0], a[1], a[2] - 0.5f * HK_TMEMBER * ez[2] };   /* centred across */
    pm_push(pm); pm_frame(pm, o, ex, ey, ez); pm_place(pm, PMK_H_TIMBER_MEMBER); pm_pop(pm);
}
/* 27. The craftsman bungalow (its sheet's panel 1): siding over a raised stone basement; a low front gable with deep
 * verges on knee braces and purlin ends, a stick truss over a ribbon of three gridded windows; a full-width porch on
 * tapered columns standing on stone piers with a solid stone parapet, braces from the columns to the beam; stone steps
 * between cheek walls; a retaining wall at the street; rafter tails along the side. */
static void vig_craftsman_na(Pm *pm) {
    const float W = 10.0f, deck = 0.9f, wall = 3.9f, pitch = 30.0f, tp = tanf(pitch * PI_F / 180.0f), ov = 0.8f, cx = 5.0f;
    const float rise = 0.5f * W * tp, pz = 2.9f, beam = deck + 2.6f;
    const float o[5][4] = { { cx - 0.45f, deck, cx + 0.45f, deck + 2.05f }, { 1.2f, deck + 0.9f, 2.2f, deck + 2.3f }, { 2.4f, deck + 0.9f, 3.4f, deck + 2.3f },
                            { 6.6f, deck + 0.9f, 7.6f, deck + 2.3f }, { 7.8f, deck + 0.9f, 8.8f, deck + 2.3f } };
    si_box(pm, SI_DARK, 0.0f, 0.0f, -8.0f, W, deck, 0.0f);                       /* the rubble basement */
    si_wall(pm, SI_SIDING, 0.0f, deck, W, wall - deck, 0.25f, o, 5, 0.1f);
    si_gable(pm, SI_SIDING, 0.0f, W, wall, rise, 0.25f);
    pm_push(pm); pm_translate(pm, cx, deck, 0.0f); hk_door(pm, HK_DOOR_CRAFT, HK_CASE_NONE, 0.9f, 2.05f, 0.1f); pm_pop(pm);
    for (int k = 1; k < 5; ++k) {
        HkWindow w = { HK_FRAME_GRID, HK_SILL_TIMBER, HK_HEAD_CASING, 0, 0, 1.0f, 1.4f, 0.1f, 0, 0.0f, 0.0f };
        pm_push(pm); pm_translate(pm, 0.5f * (o[k][0] + o[k][2]), o[k][1], 0.0f); hk_window(pm, &w); pm_pop(pm);
    }
    /* the gable: a ribbon of three windows, the stick truss over them */
    for (int k = 0; k < 3; ++k) {
        const float x = cx - 1.1f + 1.1f * (float)k, y = wall + 0.3f;
        pm_mat(pm, PMAT_HGLASS); pm_box(pm, x - 0.5f, y, -0.01f, x + 0.5f, y + 1.4f, 0.004f);
        HkWindow w = { HK_FRAME_GRID, k == 1 ? HK_SILL_TIMBER : HK_SILL_NONE, HK_HEAD_NONE, 0, 0, 1.0f, 1.4f, 0.0f, 0, 0.0f, 0.0f };
        pm_push(pm); pm_translate(pm, x, y, 0.0f); hk_window(pm, &w); pm_pop(pm);
    }
    {
        const float yb = wall + 1.85f, half = 0.5f * W - 1.85f / tp;
        pm_push(pm); pm_translate(pm, cx, yb, 0.0f); hk_gable_truss(pm, half, pitch); pm_pop(pm);
    }
    /* the roof: two slopes, the verges ov out over the gable; under them knee braces and purlin ends */
    si(pm, SI_DARK);
    for (int s = 0; s < 2; ++s) {
        const float a = pitch * PI_F / 180.0f, run = (0.5f * W + 0.6f) / cosf(a);
        pm_push(pm); pm_translate(pm, cx, wall + rise + 0.05f, 0.0f); pm_rotate_z(pm, s ? -a : a);
        if (s) pm_box(pm, 0.0f, 0.0f, -9.0f, run, 0.15f, ov); else pm_box(pm, -run, 0.0f, -9.0f, 0.0f, 0.15f, ov);
        pm_pop(pm);
    }
    si_end(pm);
    const float under[6] = { 0.45f, 1.9f, 3.4f, 6.6f, 8.1f, 9.55f };
    for (int k = 0; k < 6; ++k) {
        const float y = wall + (0.5f * W - fabsf(under[k] - cx)) * tp + 0.05f;
        if (k == 0 || k == 5) { pm_push(pm); pm_translate(pm, under[k], y, 0.0f); pm_scale(pm, 1.0f, 1.0f, ov / 0.75f); pm_place(pm, PMK_H_KNEE_BRACE); pm_pop(pm); }
        else put(pm, PMK_H_PURLIN_END, under[k], y, 0.0f, 1.0f, 1.0f);
    }
    pm_push(pm); pm_translate(pm, W, wall, 0.0f); pm_rotate_y(pm, 0.5f * PI_F); hk_rafter_tails(pm, 7.0f, 0.6f, pitch, ov); pm_pop(pm);
    si_box(pm, SI_SIDING, W - 0.25f, deck, -8.0f, W, wall, 0.0f);
    /* the porch: its deck, piers rising past it with the parapet between, the columns on their cap stones, the beam, the
     * braces, a shed roof back to the wall */
    si_box(pm, SI_DARK, 0.0f, 0.0f, 0.0f, W, deck, pz + 0.3f);
    const float px[4] = { 0.4f, 3.75f, 6.25f, 9.6f }, ptop = deck + 0.95f;
    for (int k = 0; k < 4; ++k) {
        si_box(pm, SI_DARK, px[k] - 0.38f, 0.0f, pz - 0.38f, px[k] + 0.38f, ptop, pz + 0.38f);
        put(pm, PMK_H_COLUMN_TAPER, px[k], ptop, pz, 1.0f, (beam - ptop) / HK_TCOL_H);
    }
    si_box(pm, SI_DARK, px[0] + 0.38f, deck, pz - 0.15f, px[1] - 0.38f, deck + 0.8f, pz + 0.15f);
    si_box(pm, SI_DARK, px[2] + 0.38f, deck, pz - 0.15f, px[3] - 0.38f, deck + 0.8f, pz + 0.15f);
    pm_mat(pm, PMAT_HTRIM); pm_box(pm, 0.0f, beam, pz - 0.2f, W, beam + 0.4f, pz + 0.2f);
    for (int k = 0; k < 4; ++k)
        for (int s = 0; s < 2; ++s) {
            if ((k == 0 && !s) || (k == 3 && s)) continue;
            pm_push(pm); pm_translate(pm, px[k] + (s ? 0.2f : -0.2f), beam, pz); pm_rotate_y(pm, s ? 0.5f * PI_F : -0.5f * PI_F);
            pm_scale(pm, 1.0f, 1.0f, 0.8f); pm_place(pm, PMK_H_KNEE_BRACE); pm_pop(pm);
        }
    {
        si(pm, SI_DARK);
        const float a = atan2f(0.55f, pz + 0.6f);
        pm_push(pm); pm_translate(pm, -0.2f, beam + 0.4f, pz + 0.6f); pm_rotate_x(pm, a); pm_box(pm, 0.0f, 0.0f, -(pz + 0.6f) / cosf(a), W + 0.4f, 0.14f, 0.0f); pm_pop(pm);
        si_end(pm);
    }
    /* steps between cheek walls, the retaining wall at the street */
    for (int k = 0; k < 5; ++k) si_box(pm, SI_DARK, 4.15f, 0.0f, pz + 0.3f, 5.85f, deck - 0.18f * (float)k, pz + 0.3f + 0.36f * (float)(k + 1));
    for (int s = 0; s < 2; ++s) { const float x = s ? 5.85f : 3.85f; si_box(pm, SI_DARK, x, 0.0f, pz + 0.3f, x + 0.3f, deck + 0.3f, pz + 2.2f); }
    si_box(pm, SI_DARK, -1.0f, 0.0f, 6.0f, 4.15f, 0.75f, 6.35f);
    si_box(pm, SI_DARK, 5.85f, 0.0f, 6.0f, W + 1.0f, 0.75f, 6.35f);
    put(pm, PMK_R_LANTERN, cx - 0.85f, deck + 1.8f, 0.0f, 1.0f, 1.0f);
}
/* 28. The mid-century house (its sheet's panel 1): long and low under very deep overhangs; a brick wing with a picture
 * window; the living room's window wall under a shallow glazed gable, its mullions run up to the rake; beams out through
 * the wall under the flat roofs; the flush door with its staggered lights; a rubble chimney mass; a clerestory band in
 * the far wing; a breeze-block screen wall in front. */
static void vig_midcentury(Pm *pm) {
    const float pl = 0.45f, eaves = 3.15f, ov = 1.3f, pitch = 12.0f, tp = tanf(pitch * PI_F / 180.0f);
    const float gx0 = 4.0f, gx1 = 9.2f, gc = 0.5f * (gx0 + gx1), gh = 0.5f * (gx1 - gx0);
    si_box(pm, SI_DARK, -0.5f, 0.0f, -7.0f, 16.0f, pl, 1.2f);   /* the slab and its step */
    /* the brick wing and its picture window */
    {
        const float o[1][4] = { { 0.9f, pl + 0.8f, 2.9f, pl + 2.1f } };
        si_wall(pm, SI_BRICK, 0.0f, pl, gx0, eaves - pl, 0.25f, o, 1, 0.1f);
        HkWindow w = { HK_FRAME_PICTURE, HK_SILL_NONE, HK_HEAD_NONE, 0, 0, 2.0f, 1.3f, 0.1f, 0, 0.0f, 0.0f };
        pm_push(pm); pm_translate(pm, 1.9f, pl + 0.8f, 0.0f); hk_window(pm, &w); pm_pop(pm);
    }
    /* the window wall: tall lights, a transom at the eaves, the gable's triangle glazed over it up to the rake */
    pm_mat(pm, PMAT_HGLASS);
    pm_box(pm, gx0, pl, -0.03f, gx1, eaves, -0.01f);
    {
        const float tri[3][2] = { { gx0, eaves }, { gx1, eaves }, { gc, eaves + gh * tp } };
        pm_extrude(pm, tri, 3, -0.03f, -0.01f);
    }
    const int nb = 4;
    const float bw = (gx1 - gx0) / (float)nb;
    pm_push(pm); pm_translate(pm, gx0, pl, 0.0f); pm_scale(pm, 1.0f, eaves - pl, 1.0f); hk_run(pm, PMK_H_WIN_WALL, gx1 - gx0, bw); pm_pop(pm);
    put(pm, PMK_H_WIN_WALL, gx1 - 0.05f, pl, 0.0f, 1.0f, eaves - pl);
    for (int k = 0; k <= nb; ++k) {   /* the mullions on up into the gable */
        const float x = gx0 + bw * (float)k - (k == nb ? 0.05f : 0.0f), top = eaves + (gh - fabsf(x + 0.025f - gc)) * tp - 0.04f;
        if (top > eaves + 0.06f) put(pm, PMK_H_WIN_WALL, x, eaves + 0.045f, 0.0f, 1.0f, top - eaves - 0.045f);
    }
    const float bars[3] = { pl + 0.045f, pl + 2.15f, eaves };
    for (int k = 0; k < 3; ++k) { pm_push(pm); pm_translate(pm, gx0, bars[k], 0.0f); hk_run(pm, PMK_H_TRANSOM_BAR, gx1 - gx0, 0.0f); pm_pop(pm); }
    /* the door's bay, the chimney mass, the far wing */
    {
        const float o[2][4] = { { 9.7f, pl, 10.6f, pl + 2.05f }, { 9.65f, pl + 2.15f, 10.65f, eaves - 0.15f } };
        si_wall(pm, SI_RENDER, gx1, pl, 1.6f, eaves - pl, 0.25f, o, 2, 0.06f);
        pm_push(pm); pm_translate(pm, 10.15f, pl, -0.06f); pm_place(pm, PMK_H_DOOR_FLUSH); pm_pop(pm);
        pm_push(pm); pm_translate(pm, 9.65f, pl + 2.15f, 0.0f); hk_run(pm, PMK_H_TRANSOM_BAR, 1.0f, 0.0f); pm_pop(pm);
    }
    si_box(pm, SI_DARK, 10.8f, 0.0f, -1.2f, 12.6f, 4.7f, 0.5f);
    {
        const float o[1][4] = { { 13.1f, eaves - 0.75f, 15.4f, eaves - 0.1f } };
        si_wall(pm, SI_BRICK, 12.6f, pl, 3.4f, eaves - pl, 0.25f, o, 1, 0.08f);
        pm_push(pm); pm_translate(pm, 13.1f, eaves - 0.75f, 0.0f); pm_scale(pm, 1.0f, 0.65f, 1.0f); hk_run(pm, PMK_H_WIN_WALL, 2.3f, 0.6f); pm_pop(pm);
        put(pm, PMK_H_WIN_WALL, 15.35f, eaves - 0.75f, 0.0f, 1.0f, 0.65f);
        pm_push(pm); pm_translate(pm, 13.1f, eaves - 0.75f, 0.0f); hk_run(pm, PMK_H_TRANSOM_BAR, 2.3f, 0.0f); pm_pop(pm);
    }
    /* the roofs: flat and thin with deep overhangs, the gable's two shallow slopes out over the window wall */
    si_box(pm, SI_DARK, -ov, eaves + 0.14f, -7.0f, gx0, eaves + 0.3f, ov);
    si_box(pm, SI_DARK, gx1, eaves + 0.14f, -7.0f, 16.0f + ov, eaves + 0.3f, ov);
    si(pm, SI_DARK);
    for (int s = 0; s < 2; ++s) {
        const float a = pitch * PI_F / 180.0f, run = (gh + 0.4f) / cosf(a);
        pm_push(pm); pm_translate(pm, gc, eaves + gh * tp + 0.02f, 0.0f); pm_rotate_z(pm, s ? -a : a);
        if (s) pm_box(pm, 0.0f, 0.0f, -7.0f, run, 0.16f, ov + 0.3f); else pm_box(pm, -run, 0.0f, -7.0f, 0.0f, 0.16f, ov + 0.3f);
        pm_pop(pm);
    }
    si_end(pm);
    /* the beams out through the walls under the flat roofs */
    for (int k = 0; k < 4; ++k) { const float x = 0.3f + 1.15f * (float)k; lab_member(pm, x, eaves + 0.07f, -0.6f, x, eaves + 0.07f, ov - 0.1f); }
    for (int k = 0; k < 4; ++k) { const float x = 12.9f + 1.0f * (float)k; lab_member(pm, x, eaves + 0.07f, -0.6f, x, eaves + 0.07f, ov - 0.1f); }
    /* the breeze-block screen in front of the brick wing: two courses of panels on a low plinth */
    si_box(pm, SI_DARK, 0.2f, pl, 2.6f, 4.0f, pl + 0.15f, 2.8f);
    for (int k = 0; k < 3; ++k) put(pm, PMK_R_BREEZE_RING, 0.3f + 1.2f * (float)k, pl + 0.15f, 2.7f, 1.0f, 1.0f);
    /* the steps up to the slab by the door */
    si_box(pm, SI_DARK, 9.2f, 0.0f, 1.2f, 11.0f, 0.3f, 1.6f);
    si_box(pm, SI_DARK, 9.2f, 0.0f, 1.6f, 11.0f, 0.15f, 2.0f);
}
/* 29. The builder's colonial (its sheet's panel 1): two storeys of brick, five bays of 6/6 sashes between louvred
 * shutters under flat lintels; a box cornice with dentils along the eaves; the middle three bays under a front gable
 * dressed as a pediment with a round vent; the door with its sidelights and transom in a portico of paired round
 * columns under its own pediment; carriage lanterns; the garage wing with its double door. */
static void vig_buildercolonial(Pm *pm) {
    const float W = 12.0f, pl = 0.3f, gh = 3.1f, sh = 3.0f, eaves = pl + gh + sh, cx = 6.0f, pitch = 32.0f;
    const float wx[5] = { 1.3f, 3.6f, 6.0f, 8.4f, 10.7f };
    float o[11][4];
    int n = 0;
    o[n][0] = cx - 1.0f; o[n][1] = pl; o[n][2] = cx + 1.0f; o[n][3] = pl + 2.75f; n++;   /* the door, sidelights, transom */
    for (int f = 0; f < 2; ++f)
        for (int k = 0; k < 5; ++k) {
            if (!f && k == 2) continue;
            o[n][0] = wx[k] - 0.5f; o[n][2] = wx[k] + 0.5f; o[n][1] = pl + gh * (float)f + (f ? 0.6f : 0.75f); o[n][3] = o[n][1] + 1.6f; n++;
        }
    si_wall(pm, SI_BRICK, 0.0f, 0.0f, W, eaves, 0.3f, (const float (*)[4])o, n, 0.12f);
    for (int k = 1; k < n; ++k) {
        HkWindow w = { HK_FRAME_GEORGIAN, HK_SILL_STONE, HK_HEAD_LINTEL, HK_SHUT_LOUVRE, 0, 1.0f, 1.6f, 0.12f, 0, 0.0f, 0.0f };
        pm_push(pm); pm_translate(pm, 0.5f * (o[k][0] + o[k][2]), o[k][1], 0.0f); hk_window(pm, &w); pm_pop(pm);
    }
    /* the doorway: the six-panel door, a sidelight each side, the fanlight across them */
    pm_push(pm); pm_translate(pm, cx, pl, 0.0f); hk_door(pm, HK_DOOR_6P, HK_CASE_NONE, 1.0f, 2.2f, 0.12f); pm_pop(pm);
    for (int s = 0; s < 2; ++s) put(pm, PMK_H_SIDELIGHT, cx + (s ? 0.75f : -0.75f), pl, -0.1f, 1.0f, 2.2f / HK_DOOR_H);
    put(pm, PMK_H_FANLIGHT, cx, pl + 2.25f, -0.1f, 2.0f / HK_FAN_W, 0.5f / HK_FAN_H);
    /* the portico: a step, paired columns, the entablature, its pediment and roof back to the wall */
    const float pd = 1.8f, ptop = pl + 3.0f;
    si_box(pm, SI_DARK, cx - 1.8f, 0.0f, 0.0f, cx + 1.8f, pl, pd + 0.4f);
    const float cols[4] = { cx - 1.45f, cx - 1.0f, cx + 1.0f, cx + 1.45f };
    for (int k = 0; k < 4; ++k) put(pm, PMK_H_COLUMN, cols[k], pl, pd - 0.25f, 1.0f, (ptop - pl - 0.35f) / HK_COL_H);
    pm_mat(pm, PMAT_HTRIM); pm_box(pm, cx - 1.75f, ptop - 0.35f, 0.0f, cx + 1.75f, ptop, pd);
    pm_push(pm); pm_translate(pm, cx, ptop, pd); hk_pediment(pm, 1.75f, 25.0f, pd); pm_pop(pm);
    {
        const float rise = 1.75f * tanf(25.0f * PI_F / 180.0f) + HK_DENTIL_H;
        const float tri[3][2] = { { cx - 1.75f, ptop }, { cx + 1.75f, ptop }, { cx, ptop + rise } };
        si(pm, SI_SIDING); pm_extrude(pm, tri, 3, 0.0f, pd - 0.02f); si_end(pm);
    }
    for (int s = 0; s < 2; ++s) put(pm, PMK_H_LANTERN_IRON, cx + (s ? 1.35f : -1.35f), pl + 1.75f, 0.0f, 1.0f, 1.0f);
    /* the eaves' dentil cornice, and the middle three bays' gable dressed as a pediment, its round vent */
    const float half = 3.6f, H = HK_DENTIL_H, ce = eaves - H;
    pm_push(pm); pm_translate(pm, 0.0f, ce, 0.0f); hk_run(pm, PMK_H_CORNICE_DENTIL, cx - half, 1.0f); pm_pop(pm);
    pm_push(pm); pm_translate(pm, cx + half, ce, 0.0f); hk_run(pm, PMK_H_CORNICE_DENTIL, W - cx - half, 1.0f); pm_pop(pm);
    pm_push(pm); pm_translate(pm, cx, ce, 0.0f); hk_pediment(pm, half, pitch, 0.0f); pm_pop(pm);
    const float rise = half * tanf(pitch * PI_F / 180.0f);
    si_gable(pm, SI_SIDING, cx - half, cx + half, eaves, rise, 0.3f);
    put(pm, PMK_H_GABLE_VENT, cx, eaves + 0.42f * rise, 0.0f, 1.0f, 1.0f);
    float ry, rz;
    si_roof(pm, SI_SLATE, -0.2f, cx - half, eaves, 0.4f, 9.0f, 34.0f, 0.12f, &ry, &rz);
    si_roof(pm, SI_SLATE, cx + half, W + 0.2f, eaves, 0.4f, 9.0f, 34.0f, 0.12f, &ry, &rz);
    si_roof(pm, SI_SLATE, cx - half, cx + half, eaves, -0.3f, 7.6f, 34.0f, 0.12f, &ry, &rz);
    si(pm, SI_SLATE);   /* the front gable's roof back to the main one */
    for (int s = 0; s < 2; ++s) {
        const float a = pitch * PI_F / 180.0f, run = (half + 0.15f) / cosf(a);
        pm_push(pm); pm_translate(pm, cx, eaves + rise + 0.25f, 0.0f); pm_rotate_z(pm, s ? -a : a);
        if (s) pm_box(pm, 0.0f, 0.0f, -4.0f, run, 0.12f, 0.45f); else pm_box(pm, -run, 0.0f, -4.0f, 0.0f, 0.12f, 0.45f);
        pm_pop(pm);
    }
    si_end(pm);
    /* the garage wing, set back, its double door and a lantern; its eaves' cornice */
    const float gx = W + 0.3f, gw = 6.0f, gz = -1.8f, ge = 3.0f;
    {
        const float og[1][4] = { { gx + 0.5f, 0.0f, gx + 0.5f + HK_GARAGE2_W, HK_GARAGE_H } };
        pm_push(pm); pm_translate(pm, 0.0f, 0.0f, gz); si_wall(pm, SI_BRICK, gx, 0.0f, gw, ge, 0.3f, og, 1, 0.2f); pm_pop(pm);
        put(pm, PMK_H_GARAGE2, gx + 0.5f + 0.5f * HK_GARAGE2_W, 0.0f, gz - 0.12f, 1.0f, 1.0f);
        put(pm, PMK_H_LANTERN_IRON, gx + 0.25f, 1.9f, gz, 0.8f, 0.8f);
        pm_push(pm); pm_translate(pm, gx, ge - H, gz); hk_run(pm, PMK_H_CORNICE_DENTIL, gw, 1.0f); pm_pop(pm);
        si_roof(pm, SI_SLATE, gx - 0.1f, gx + gw + 0.3f, ge, gz + 0.4f, 7.0f, 22.0f, 0.12f, &ry, &rz);
    }
}
/* 30. The Spanish colonial house (its sheet's panel 1, with panel 6's chimney): stucco under red barrel tiles on rafter
 * tails; the street gable rising into a bell gable with the bell in its niche; a reja over the window beside it; the
 * loggia behind an arcade of two round arches on piers with moulded caps and bases; iron lanterns; tiled steps; a low
 * wall at the street; the chimney with its arched vents. */
static void vig_spanish(Pm *pm) {
    const float eaves = 3.4f, fz = 1.9f, pitch = 22.0f;
    /* the street gable's wall (x 0..4.6) at the arcade's plane, its window, the bell gable over it */
    {
        const float o[1][4] = { { 1.4f, 0.9f, 2.8f, 2.5f } };
        pm_push(pm); pm_translate(pm, 0.0f, 0.0f, fz); si_wall(pm, SI_RENDER, 0.0f, 0.0f, 4.6f, eaves, 0.5f, o, 1, 0.15f); pm_pop(pm);
        HkWindow w = { HK_FRAME_CASEMENT, HK_SILL_NONE, HK_HEAD_NONE, 0, 0, 1.4f, 1.6f, 0.15f, 0, 0.0f, 0.0f };
        pm_push(pm); pm_translate(pm, 2.1f, 0.9f, fz); hk_window(pm, &w); pm_pop(pm);
        put(pm, PMK_H_REJA, 2.1f, 0.8f, fz, 1.4f / HK_REJA_W, 1.15f);
        /* the gable stepping up to the bell's niche: a round-headed opening, the bell in it */
        si_box(pm, SI_RENDER, 0.0f, eaves, fz - 0.5f, 4.6f, eaves + 0.9f, fz);
        si_box(pm, SI_RENDER, 0.8f, eaves + 0.9f, fz - 0.5f, 3.8f, eaves + 1.5f, fz);
        const float nw = 0.9f, nx = 2.3f, ny = eaves + 1.5f, R = 0.5f * nw, S = 0.9f;
        const float on[1][4] = { { nx - R, ny, nx + R, ny + S + R } };
        pm_push(pm); pm_translate(pm, 0.0f, 0.0f, fz); si_wall(pm, SI_RENDER, 1.5f, ny, 1.6f, S + R + 0.35f, 0.5f, on, 1, 0.45f); pm_pop(pm);
        pm_push(pm); pm_translate(pm, 0.0f, 0.0f, fz); si_arch_fill(pm, SI_RENDER, nx, ny, R, S, 0.5f); pm_pop(pm);
        si_box(pm, SI_RENDER, 1.45f, ny + S + R + 0.35f, fz - 0.5f, 3.15f, ny + S + R + 0.47f, fz + 0.05f);
        put(pm, PMK_H_BELL, nx, ny + S + 0.1f, fz - 0.25f, 0.9f, 0.9f);
    }
    /* the arcade (x 4.6..11.1): two round arches springing at S on piers, caps under the springing, bases at the foot */
    const float R = 1.25f, S = 2.0f, x0 = 4.6f, pw = 0.5f;
    const float ox[2] = { x0 + pw, x0 + pw + 2.0f * R + pw };
    {
        float o[2][4];
        for (int k = 0; k < 2; ++k) { o[k][0] = ox[k]; o[k][1] = 0.0f; o[k][2] = ox[k] + 2.0f * R; o[k][3] = S + R; }
        pm_push(pm); pm_translate(pm, 0.0f, 0.0f, fz); si_wall(pm, SI_RENDER, x0, 0.0f, 3.0f * pw + 4.0f * R, eaves, pw, (const float (*)[4])o, 2, fz + 0.6f); pm_pop(pm);   /* open: its "glass" behind the loggia's wall */
        for (int k = 0; k < 2; ++k) { pm_push(pm); pm_translate(pm, 0.0f, 0.0f, fz); si_arch_fill(pm, SI_RENDER, ox[k] + R, 0.0f, R, S, pw); pm_pop(pm); }
        for (int k = 0; k < 3; ++k) {
            const float px = x0 + 0.5f * pw + (float)k * (2.0f * R + pw);
            put(pm, PMK_H_PIER_CAP, px, S - 0.3f, fz - 0.5f * pw, 1.0f, 1.0f);
            pm_push(pm); pm_translate(pm, px, 0.3f, fz - 0.5f * pw); pm_rotate_z(pm, PI_F); pm_place(pm, PMK_H_PIER_CAP); pm_pop(pm);
        }
    }
    /* the loggia's back wall, its door and window, a lantern inside */
    {
        const float o[2][4] = { { 6.3f, 0.2f, 7.3f, 2.4f }, { 8.6f, 0.9f, 9.8f, 2.4f } };
        si_wall(pm, SI_RENDER, 4.6f, 0.0f, 6.5f, eaves, 0.3f, o, 2, 0.12f);
        put(pm, PMK_H_DOOR_STUDDED, 6.8f, 0.2f, -0.12f, 1.0f / HK_ARCH_W, 2.2f / HK_STUD_H);
        HkWindow w = { HK_FRAME_CASEMENT, HK_SILL_NONE, HK_HEAD_NONE, 0, 0, 1.2f, 1.5f, 0.12f, 0, 0.0f, 0.0f };
        pm_push(pm); pm_translate(pm, 9.2f, 0.9f, 0.0f); hk_window(pm, &w); pm_pop(pm);
        si_box(pm, SI_DARK, 4.6f, 0.0f, 0.0f, 11.1f, 0.2f, fz - 0.5f);   /* the loggia's tiled floor */
        put(pm, PMK_H_LANTERN_IRON, 7.8f, 2.3f, 0.0f, 1.0f, 1.0f);
    }
    put(pm, PMK_H_LANTERN_IRON, 4.35f, 2.4f, fz, 1.0f, 1.0f);
    /* the roof over the arcade and loggia: barrel tiles on rafter tails, the tiles' ends along the eave */
    {
        float ry, rz;
        const float ez = fz + 0.55f;
        si_roof(pm, SI_CLAY, 4.4f, 11.5f, eaves, ez, 7.5f, pitch, 0.12f, &ry, &rz);
        pm_push(pm); pm_translate(pm, 4.4f, ry, rz); hk_ridge(pm, 0, 7.1f); pm_pop(pm);
        pm_push(pm); pm_translate(pm, 4.6f, eaves, fz); hk_rafter_tails(pm, 6.4f, 0.55f, pitch, 0.5f); pm_pop(pm);
        pm_push(pm); pm_translate(pm, 4.4f, eaves - 0.02f, ez + 0.02f); hk_run(pm, PMK_H_TILE_ENDS, 7.0f, 1.0f); pm_pop(pm);
        /* the chimney stack through the roof, its top */
        si_box(pm, SI_RENDER, 9.6f - 0.35f, ry - 1.4f, rz - 0.35f, 9.6f + 0.35f, ry + 0.6f, rz + 0.35f);
        put(pm, PMK_H_CHIMNEY_SPANISH, 9.6f, ry + 0.6f, rz, 1.0f, 1.0f);
    }
    /* tiled steps up to the left arch; the low wall at the street with its piers */
    for (int k = 0; k < 3; ++k) si_box(pm, SI_DARK, ox[0] + 0.1f, 0.0f, fz, ox[0] + 2.0f * R - 0.1f, 0.2f - 0.065f * (float)k + 0.0f, fz + 0.4f * (float)(k + 1));
    si_box(pm, SI_RENDER, -0.5f, 0.0f, 4.6f, ox[0] - 0.4f, 1.0f, 4.9f);
    si_box(pm, SI_RENDER, ox[0] + 2.0f * R + 0.4f, 0.0f, 4.6f, 12.0f, 1.0f, 4.9f);
    for (int s = 0; s < 2; ++s) { const float x = s ? ox[0] + 2.0f * R + 0.4f : ox[0] - 1.0f; si_box(pm, SI_RENDER, x, 0.0f, 4.5f, x + 0.6f, 1.35f, 5.0f); }
}
/* 31. The triple-decker (its sheet's panel 1): three storeys of shingle over a stone basement; three porches stacked on
 * the left, boxed columns and balustrades on all three; a full-height canted bay beside them; a timber stair with newels
 * up to the first porch; the front gable with its returned cornice. */
static void vig_tripledecker(Pm *pm) {
    const float W = 8.6f, base = 1.0f, sh = 2.9f, eaves = base + 3.0f * sh, pd = 2.4f, px1 = 4.6f, pitch = 35.0f;
    float o[6][4];
    for (int s = 0; s < 3; ++s) {
        const float y = base + sh * (float)s;
        o[2 * s][0] = 2.0f; o[2 * s][1] = y; o[2 * s][2] = 2.9f; o[2 * s][3] = y + 2.05f;
        o[2 * s + 1][0] = 3.3f; o[2 * s + 1][1] = y + 0.8f; o[2 * s + 1][2] = 4.2f; o[2 * s + 1][3] = y + 2.3f;
    }
    si_box(pm, SI_DARK, 0.0f, 0.0f, -9.0f, W, base, 0.0f);
    si_wall(pm, SI_SIDING, 0.0f, base, W, eaves - base, 0.25f, (const float (*)[4])o, 6, 0.1f);
    for (int s = 0; s < 3; ++s) {
        pm_push(pm); pm_translate(pm, 2.45f, base + sh * (float)s, 0.0f); hk_door(pm, HK_DOOR_4P, HK_CASE_NONE, 0.9f, 2.05f, 0.1f); pm_pop(pm);
        HkWindow w = { HK_FRAME_SASH, HK_SILL_TIMBER, HK_HEAD_CASING, 0, 0, 0.9f, 1.5f, 0.1f, 0, 0.0f, 0.0f };
        pm_push(pm); pm_translate(pm, 3.75f, o[2 * s + 1][1], 0.0f); hk_window(pm, &w); pm_pop(pm);
    }
    /* the porches: floors and ceilings, boxed columns, balustrades across their fronts */
    const float cx[3] = { 0.2f, 2.3f, px1 - 0.2f };
    for (int s = 0; s < 3; ++s) {
        const float y = base + sh * (float)s;
        si_box(pm, SI_DARK, 0.0f, y - 0.2f, 0.0f, px1, y, pd);
        for (int k = 0; k < 3; ++k) put(pm, PMK_H_COLUMN_BOXED, cx[k], y, pd - 0.2f, 1.0f, (sh - 0.25f) / HK_BCOL_H);
        for (int k = 0; k < 2; ++k) {
            if (s == 0 && k == 0) continue;   /* the stair comes up through the first porch's left bay */
            pm_push(pm); pm_translate(pm, cx[k] + 0.18f, y, pd - 0.2f); hk_balustrade(pm, cx[k + 1] - cx[k] - 0.36f); pm_pop(pm);
        }
    }
    si_box(pm, SI_DARK, -0.1f, eaves - 0.25f, 0.0f, px1 + 0.1f, eaves, pd + 0.1f);   /* the top porch's roof */
    /* the bay: three storeys, canted, beside the porches; its cornice under the eaves */
    {
        HkBay b = { HK_BAY_CANTED, 3, HK_FRAME_SASH, HK_SILL_TIMBER, 1.5f, 0.75f, sh, 0.85f, 2.35f };
        const float bc = 6.6f, F = b.front, P = b.proj;
        const float c[4][2] = { { -0.5f * F - P, 0 }, { -0.5f * F, P }, { 0.5f * F, P }, { 0.5f * F + P, 0 } };
        for (int f = 0; f < 3; ++f) {
            const float dx = c[f + 1][0] - c[f][0], dz = c[f + 1][1] - c[f][1], len = sqrtf(dx * dx + dz * dz), light = len - 0.13f;
            const float ex[3] = { dx / len, 0, dz / len }, ey[3] = { 0, 1, 0 }, ez[3] = { -dz / len, 0, dx / len };
            const float org[3] = { bc + 0.5f * (c[f][0] + c[f + 1][0]), 0.0f, 0.5f * (c[f][1] + c[f + 1][1]) };
            pm_push(pm); pm_frame(pm, org, ex, ey, ez);
            float oo[3][4];
            for (int s = 0; s < 3; ++s) { oo[s][0] = -0.5f * light; oo[s][2] = 0.5f * light; oo[s][1] = base + sh * (float)s + b.sillH; oo[s][3] = base + sh * (float)s + b.headH; }
            si_wall(pm, SI_SIDING, -0.5f * len, base, len, eaves - base - 0.85f, 0.25f, (const float (*)[4])oo, 3, 0.08f);
            pm_pop(pm);
        }
        pm_push(pm); pm_translate(pm, bc, base, 0.0f); hk_bay(pm, &b); pm_pop(pm);
        si_box(pm, SI_DARK, bc - 0.5f * F - P - 0.05f, eaves - 0.85f, 0.0f, bc + 0.5f * F + P + 0.05f, eaves - 0.8f, P + 0.05f);
        pm_push(pm); pm_translate(pm, bc - 0.5f * F - P - 0.3f, eaves - 0.85f, P); hk_run(pm, PMK_H_CORNICE_BRACKET, F + 2.0f * P + 0.6f, 1.0f); pm_pop(pm);
    }
    /* the front gable with its returned cornice */
    const float half = 0.5f * W, rise = half * tanf(pitch * PI_F / 180.0f), H = HK_DENTIL_H;
    pm_push(pm); pm_translate(pm, half, eaves, 0.0f); hk_pediment(pm, half, pitch, 0.6f); pm_pop(pm);
    si_gable(pm, SI_SIDING, 0.0f, W, eaves + H, rise, 0.25f);
    {
        HkWindow w = { HK_FRAME_SASH, HK_SILL_TIMBER, HK_HEAD_CASING, 0, 0, 0.8f, 1.2f, 0.1f, 0, 0.0f, 0.0f };
        pm_mat(pm, PMAT_HGLASS); pm_box(pm, half - 0.4f, eaves + H + 0.6f, -0.01f, half + 0.4f, eaves + H + 1.8f, 0.004f);
        pm_push(pm); pm_translate(pm, half, eaves + H + 0.6f, 0.0f); hk_window(pm, &w); pm_pop(pm);
    }
    si(pm, SI_SLATE);
    for (int s = 0; s < 2; ++s) {
        const float a = pitch * PI_F / 180.0f, run = (half + 0.45f) / cosf(a);
        pm_push(pm); pm_translate(pm, half, eaves + H + rise + 0.32f, 0.0f); pm_rotate_z(pm, s ? -a : a);
        if (s) pm_box(pm, 0.0f, 0.0f, -10.0f, run, 0.12f, 0.45f); else pm_box(pm, -run, 0.0f, -10.0f, 0.0f, 0.12f, 0.45f);
        pm_pop(pm);
    }
    si_end(pm);
    /* the stair: treads up to the first porch, a newel at each end of each side, the handrail and balusters between */
    const float sx0 = 0.3f, sx1 = 1.9f, run = 1.9f, nst = 6.0f;
    for (int k = 0; k < (int)nst; ++k) si_box(pm, SI_DARK, sx0, 0.0f, pd, sx1, base - base / nst * (float)k, pd + run * (float)(k + 1) / nst);
    for (int s = 0; s < 2; ++s) {
        const float x = s ? sx1 - 0.1f : sx0 + 0.1f;
        put(pm, PMK_H_NEWEL, x, 0.0f, pd + run + 0.05f, 1.0f, 1.0f);
        put(pm, PMK_H_NEWEL, x, base, pd - 0.05f, 1.0f, 0.9f);
        lab_member(pm, x, HK_NEWEL_H - 0.25f, pd + run, x, base + 0.95f, pd);
        for (int k = 1; k < 6; ++k) {
            const float t = (float)k / 6.0f, z = pd + run * (1.0f - t), y = base * t + 0.06f;
            put(pm, PMK_H_POST_SQUARE, x, y, z, 0.45f, 0.75f / HK_POST_H);
        }
    }
}
/* 32. The brownstone (its sheet's panel 1): four storeys, the parlour floor over a raised basement, a high stoop with
 * iron rails up to a pair of arched doors under the entrance's hood on long consoles; pedimented hoods over the parlour's
 * windows, flat cornice hoods above; the bracketed cornice over a panelled frieze along the top; area railings. */
static void vig_brownstone(Pm *pm) {
    const float W = 6.0f, pf = 1.9f, s1 = 3.5f, s2 = 3.0f, s3 = 2.8f, top = pf + s1 + s2 + s3, dx = 1.5f;
    const float R = 0.5f * HK_ADOOR_W, S = HK_ADOOR_SPRING;
    const float wx[2] = { 3.35f, 4.85f }, ux[3] = { 1.5f, 3.35f, 4.85f };
    float o[12][4];
    int n = 0;
    o[n][0] = dx - R; o[n][1] = pf; o[n][2] = dx + R; o[n][3] = pf + S + R; n++;
    for (int k = 0; k < 2; ++k) { o[n][0] = wx[k] - 0.5f; o[n][1] = pf + 0.5f; o[n][2] = wx[k] + 0.5f; o[n][3] = pf + 3.0f; n++; }
    for (int f = 0; f < 2; ++f)
        for (int k = 0; k < 3; ++k) { const float y = pf + s1 + (f ? s2 : 0.0f) + 0.6f; o[n][0] = ux[k] - 0.5f; o[n][1] = y; o[n][2] = ux[k] + 0.5f; o[n][3] = y + (f ? 1.8f : 2.0f); n++; }
    for (int k = 0; k < 2; ++k) { o[n][0] = wx[k] - 0.45f; o[n][1] = 0.4f; o[n][2] = wx[k] + 0.45f; o[n][3] = 1.4f; n++; }
    si_wall(pm, SI_BRICK, 0.0f, 0.0f, W, top, 0.35f, (const float (*)[4])o, n, 0.14f);
    si_arch_fill(pm, SI_BRICK, dx, pf, R, S, 0.35f);
    put(pm, PMK_H_DOOR_ARCH2, dx, pf, -0.2f, 1.0f, 1.0f);
    put(pm, PMK_H_DOOR_HOOD, dx, pf + S + R, 0.0f, (HK_ADOOR_W + 0.1f) / HK_DHOOD_W, 1.0f);
    for (int k = 1; k < n; ++k) {
        const float cx = 0.5f * (o[k][0] + o[k][2]), w = o[k][2] - o[k][0], h = o[k][3] - o[k][1];
        HkWindow hw = { HK_FRAME_SASH, HK_SILL_STONE, HK_HEAD_NONE, 0, k >= 9 ? HK_GRILLE_BARS : 0, w, h, 0.14f, 0, 0.0f, 0.0f };
        pm_push(pm); pm_translate(pm, cx, o[k][1], 0.0f); hk_window(pm, &hw); pm_pop(pm);
        if (k >= 9) continue;
        put(pm, k < 3 ? PMK_H_HOOD_PEDIMENT : PMK_H_HOOD_FLAT, cx, o[k][3], 0.0f, w / HK_WHOOD_W, 1.0f);
    }
    pm_push(pm); pm_translate(pm, 0.0f, top - HK_BCORNICE_H, 0.0f); hk_run(pm, PMK_H_CORNICE_BRACKET, W, 1.0f); pm_pop(pm);
    pm_push(pm); pm_translate(pm, 0.0f, pf - 0.1f, 0.0f); hk_run(pm, PMK_H_STRING_COURSE, W, 0.0f); pm_pop(pm);
    /* the stoop: a landing at the door, steps down towards the street, iron rails each side along its slope */
    const float land = 1.3f, run = 3.2f, sx0 = dx - 0.85f, sx1 = dx + 0.85f, nst = 10.0f;
    si_box(pm, SI_DARK, sx0, 0.0f, 0.0f, sx1, pf, land);
    for (int k = 0; k < (int)nst; ++k) si_box(pm, SI_DARK, sx0, 0.0f, land, sx1, pf - pf / nst * (float)(k + 1), land + run * (float)(k + 1) / nst);
    for (int s = 0; s < 2; ++s) {
        const float x = s ? sx1 - 0.05f : sx0 + 0.05f;
        pm_push(pm); pm_translate(pm, x, pf, 0.0f); pm_rotate_y(pm, -0.5f * PI_F); pm_scale(pm, land, 0.95f, 1.0f); pm_place(pm, PMK_H_RAIL_SPEAR); pm_pop(pm);
        for (int k = 0; k < 3; ++k) {   /* in whole metres down the slope */
            const float z0 = land + run * (float)k / 3.0f, y0 = pf - pf * (float)k / 3.0f;
            run_plumb_z(pm, PMK_H_RAIL_SPEAR, x, y0, z0, run / 3.0f, -pf / 3.0f, 0.95f);
        }
    }
    /* the area railings along the street, the area behind them */
    pm_push(pm); pm_translate(pm, sx1 + 0.05f, 0.0f, land + 1.6f); hk_run(pm, PMK_H_RAIL_SPEAR, W - sx1 - 0.05f, 1.0f); pm_pop(pm);
    si_box(pm, SI_DARK, sx1, -0.01f, 0.0f, W, 0.0f, land + 1.6f);
    /* the neighbours */
    si_box(pm, SI_BRICK, -4.0f, 0.0f, -0.35f, 0.0f, top + 0.4f, 0.0f);
    si_box(pm, SI_BRICK, W, 0.0f, -0.35f, W + 4.0f, top - 0.3f, 0.0f);
}

/* HM10b3a, the builder's colonial's design 3 (its sheet's panel 3, and the user's front, side and top views of it,
 * 2026-12-22, and their notes on the first mock-up): the kit and the stand-ins as read from the views, before any shell
 * (approved; the game's design 3 is built to it). x east (the garage's side), z to the street (the first floor's front on
 * z 0), y up. */
#define C3_HP 1.5707963f
/* a face of a stand-in solid round c: its normal outward, fanned */
static void si_face(Pm *pm, float (*p)[3], int n, const float c[3]) {
    float nm[3] = { 0, 0, 0 }, m[3] = { 0, 0, 0 };
    for (int i = 0; i < n; ++i) {
        const float *a = p[i], *b = p[(i + 1) % n];
        nm[0] += (a[1] - b[1]) * (a[2] + b[2]); nm[1] += (a[2] - b[2]) * (a[0] + b[0]); nm[2] += (a[0] - b[0]) * (a[1] + b[1]);
        for (int k = 0; k < 3; ++k) m[k] += a[k] / (float)n;
    }
    const float l = sqrtf(nm[0] * nm[0] + nm[1] * nm[1] + nm[2] * nm[2]);
    if (l < 1e-9f) return;
    for (int k = 0; k < 3; ++k) nm[k] /= l;
    int rev = nm[0] * (m[0] - c[0]) + nm[1] * (m[1] - c[1]) + nm[2] * (m[2] - c[2]) < 0.0f;
    if (rev) for (int k = 0; k < 3; ++k) nm[k] = -nm[k];
    uint32_t v[8];
    for (int i = 0; i < n; ++i) { const float *q = p[rev ? n - 1 - i : i]; v[i] = pm_vert(pm, q, nm, q[0], q[2]); }
    for (int i = 1; i + 1 < n; ++i) pm_tri(pm, v[0], v[i], v[i + 1]);
}
/* a hipped roof over x0..x1 by z0..z1, its eaves at y, its faces at pitch degrees (its ridge along the longer side); g0, g1:
 * a gable at that end of the ridge instead of a hip, its triangle in `gpart` (both: the ridge along x whatever its shape,
 * sloped front and back alone) */
static float si_hip(Pm *pm, int part, float x0, float x1, float z0, float z1, float y, float pitch, int g0, int g1, int gpart) {
    const float t = tanf(pitch * PI_F / 180.0f), dx = x1 - x0, dz = z1 - z0, xc = 0.5f * (x0 + x1), zc = 0.5f * (z0 + z1);
    float h;
    if (dx >= dz || (g0 && g1)) {
        const float q = 0.5f * dz, ra = g0 ? x0 : x0 + q, rb = g1 ? x1 : x1 - q;
        h = q * t;
        const float c[3] = { xc, y + 0.3f * h, zc };
        si(pm, part);
        float f[4][3] = { { x0, y, z1 }, { x1, y, z1 }, { rb, y + h, zc }, { ra, y + h, zc } }; si_face(pm, f, 4, c);
        float b[4][3] = { { x1, y, z0 }, { x0, y, z0 }, { ra, y + h, zc }, { rb, y + h, zc } }; si_face(pm, b, 4, c);
        float u[4][3] = { { x0, y, z0 }, { x1, y, z0 }, { x1, y, z1 }, { x0, y, z1 } }; si_face(pm, u, 4, c);
        if (!g0) { float w[3][3] = { { x0, y, z0 }, { x0, y, z1 }, { ra, y + h, zc } }; si_face(pm, w, 3, c); }
        if (!g1) { float e[3][3] = { { x1, y, z1 }, { x1, y, z0 }, { rb, y + h, zc } }; si_face(pm, e, 3, c); }
        si_end(pm);
        si(pm, gpart);
        if (g0) { float w[3][3] = { { x0, y, z0 }, { x0, y, z1 }, { ra, y + h, zc } }; si_face(pm, w, 3, c); }
        if (g1) { float e[3][3] = { { x1, y, z1 }, { x1, y, z0 }, { rb, y + h, zc } }; si_face(pm, e, 3, c); }
    } else {
        const float q = 0.5f * dx;
        h = q * t;
        const float c[3] = { xc, y + 0.3f * h, zc };
        si(pm, part);
        float w[4][3] = { { x0, y, z0 }, { x0, y, z1 }, { xc, y + h, z1 - q }, { xc, y + h, z0 + q } }; si_face(pm, w, 4, c);
        float e[4][3] = { { x1, y, z1 }, { x1, y, z0 }, { xc, y + h, z0 + q }, { xc, y + h, z1 - q } }; si_face(pm, e, 4, c);
        float b[3][3] = { { x1, y, z0 }, { x0, y, z0 }, { xc, y + h, z0 + q } }; si_face(pm, b, 3, c);
        float f[3][3] = { { x0, y, z1 }, { x1, y, z1 }, { xc, y + h, z1 - q } }; si_face(pm, f, 3, c);
        float u[4][3] = { { x0, y, z0 }, { x1, y, z0 }, { x1, y, z1 }, { x0, y, z1 } }; si_face(pm, u, 4, c);
    }
    si_end(pm);
    return y + h;
}
/* a glazed face in the xy plane, its face on z 0, w across: up to hf at x 0, its top rising to hb at xk and level on to w
 * (hb = hf: a rectangle); nx by ny lights (the rows under hf) on frames `bar` wide */
static void glaze(Pm *pm, float w, float hf, float hb, float xk, int nx, int ny, float bar) {
    const float poly[5][2] = { { 0.0f, 0.0f }, { w, 0.0f }, { w, hb }, { xk, hb }, { 0.0f, hf } };
    pm_mat(pm, PMAT_HGLASS);
    pm_extrude(pm, poly, hb > hf + 1e-3f ? 5 : 4, -0.07f, -0.05f);
    pm_mat(pm, PMAT_HIRON);
    for (int i = 0; i <= nx; ++i) {
        const float x = w * (float)i / (float)nx, top = x < xk ? hf + (hb - hf) * x / xk : hb, xa = fminf(fmaxf(x - 0.5f * bar, 0.0f), w - bar);
        pm_box(pm, xa, 0.0f, -0.08f, xa + bar, top, 0.01f);
    }
    for (int j = 0; j <= ny; ++j) { const float y = fminf(fmaxf(hf * (float)j / (float)ny - 0.5f * bar, 0.0f), hf - bar); pm_box(pm, 0.0f, y, -0.08f, w, y + bar, 0.01f); }
    if (hb > hf + 1e-3f) {
        const float p0[3] = { 0.0f, hf - 0.5f * bar, -0.035f }, p1[3] = { xk, hb - 0.5f * bar, -0.035f };
        pm_beam(pm, p0, p1, 0.09f, bar, 0.0f, NULL);
        pm_box(pm, xk, hb - bar, -0.08f, w, hb, 0.01f);
    }
}
/* a module at p, turned a about y */
static void put_y(Pm *pm, int id, float x, float y, float z, float a) { pm_push(pm); pm_translate(pm, x, y, z); pm_rotate_y(pm, a); pm_place(pm, id); pm_pop(pm); }
static void pipe3(Pm *pm, float r, const float (*p)[3], int n) { hr_pipe_big(pm, r, p, n); }
/* a wall facing +x at x, from z0 back (z falling) w long: si_wall turned, its openings in its own frame (x back from z0) */
static void si_wall_x(Pm *pm, int part, float x, float z0, float y0, float w, float h, const float (*o)[4], int n) {
    pm_push(pm); pm_translate(pm, x, 0.0f, z0); pm_rotate_y(pm, C3_HP); si_wall(pm, part, 0.0f, y0, w, h, 0.3f, o, n, 0.1f); pm_pop(pm);
}
/* a shuttered sash in a wall facing +x at (x, sill y, middle z) */
static void win_x(Pm *pm, float x, float y, float z, float w, float h) {
    HkWindow k = { HK_FRAME_GEORGIAN, HK_SILL_STONE, HK_HEAD_LINTEL, HK_SHUT_LOUVRE, 0, w, h, 0.1f, 0, 0.0f, 0.0f };
    pm_push(pm); pm_translate(pm, x, y, z); pm_rotate_y(pm, C3_HP); hk_window(pm, &k); pm_pop(pm);
}
static void vig_colonial3(Pm *pm) {
    const float W = 10.0f, D = 7.2f, pl = 0.3f, gh = 3.1f, E = 6.4f, F = pl + gh, pitch = 32.0f, tp = tanf(pitch * PI_F / 180.0f);
    const float sx = 3.2f, cx = 0.5f * (sx + W), half = 0.5f * (W - sx), out = 0.3f, gz = 1.0f;   /* the gabled section, its jut; the ground floor's */
    const float H = HK_DENTIL_H;
    /* ---- the house as it was: the first floor's three-bay middle out under its front gable, the ground floor out under a
     * sloped roof across the front to the portico; the main hipped at its far end, gabled at the stack's; a rear wing ---- */
    {
        HkWindow ws = { HK_FRAME_GEORGIAN, HK_SILL_STONE, HK_HEAD_LINTEL, HK_SHUT_LOUVRE, 0, 0.95f, 1.5f, 0.12f, 0, 0.0f, 0.0f };
        /* the first floor: one bay on the left at z 0, three in the section out on z out (a window's shutters reach its width
         * + 0.03 from its middle: every one clear of its neighbours, corners and the stone) */
        const float o1[1][4] = { { 1.6f - 0.475f, F + 0.65f, 1.6f + 0.475f, F + 2.15f } };
        si_wall(pm, SI_SIDING, 0.0f, F, sx, E - F, 0.3f, o1, 1, 0.12f);
        pm_push(pm); pm_translate(pm, 1.6f, F + 0.65f, 0.0f); hk_window(pm, &ws); pm_pop(pm);
        float o2[3][4];
        for (int k = 0; k < 3; ++k) { const float x = cx + 2.1f * (float)(k - 1); o2[k][0] = x - 0.475f; o2[k][1] = F + 0.65f; o2[k][2] = x + 0.475f; o2[k][3] = F + 2.15f; }
        pm_push(pm); pm_translate(pm, 0.0f, 0.0f, out); si_wall(pm, SI_SIDING, sx, F, W - sx, E - F, 0.3f, (const float (*)[4])o2, 3, 0.12f); pm_pop(pm);
        for (int k = 0; k < 3; ++k) { pm_push(pm); pm_translate(pm, cx + 2.1f * (float)(k - 1), F + 0.65f, out); hk_window(pm, &ws); pm_pop(pm); }
        si_box(pm, SI_SIDING, 0.0f, 0.0f, -D, W, E, -0.3f);
        /* the ground floor out to z gz: the big window, the door, the window by the stack; the door's lanterns */
        const float og[3][4] = { { 1.4f, pl + 0.6f, 3.0f, pl + 2.4f }, { cx - 1.0f, pl, cx + 1.0f, pl + 2.75f }, { 8.65f, pl + 0.6f, 9.45f, pl + 2.4f } };
        pm_push(pm); pm_translate(pm, 0.0f, 0.0f, gz); si_wall(pm, SI_SIDING, 0.0f, 0.0f, W, F - 0.05f, 0.3f, og, 3, 0.12f); pm_pop(pm);
        si_box(pm, SI_SIDING, 0.0f, 0.0f, -0.3f, W, F - 0.05f, gz - 0.3f);
        {
            HkWindow wb = { HK_FRAME_GEORGIAN, HK_SILL_STONE, HK_HEAD_LINTEL, HK_SHUT_LOUVRE, 0, 1.6f, 1.8f, 0.12f, 0, 0.0f, 0.0f };
            pm_push(pm); pm_translate(pm, 2.2f, pl + 0.6f, gz); hk_window(pm, &wb); pm_pop(pm);
            HkWindow wr = { HK_FRAME_GEORGIAN, HK_SILL_STONE, HK_HEAD_LINTEL, HK_SHUT_LOUVRE, 0, 0.8f, 1.8f, 0.12f, 0, 0.0f, 0.0f };
            pm_push(pm); pm_translate(pm, 9.05f, pl + 0.6f, gz); hk_window(pm, &wr); pm_pop(pm);
        }
        pm_push(pm); pm_translate(pm, cx, pl, gz); hk_door(pm, HK_DOOR_6P, HK_CASE_NONE, 1.0f, 2.2f, 0.12f); pm_pop(pm);
        for (int s = 0; s < 2; ++s) put(pm, PMK_H_SIDELIGHT, cx + (s ? 0.75f : -0.75f), pl, gz - 0.1f, 1.0f, 2.2f / HK_DOOR_H);
        put(pm, PMK_H_FANLIGHT, cx, pl + 2.25f, gz - 0.1f, 2.0f / HK_FAN_W, 0.5f / HK_FAN_H);
        for (int s = 0; s < 2; ++s) put(pm, PMK_H_LANTERN_IRON, cx + (s ? 1.42f : -1.42f), pl + 1.75f, gz, 1.0f, 1.0f);
        /* its sloped roof from under the first floor's sills down to the ground floor's eaves */
        {
            const float a = 25.0f * PI_F / 180.0f, run = (gz + 0.3f) / cosf(a), y0 = F - 0.05f + (gz + 0.3f) * tanf(a);
            si(pm, SI_SLATE); pm_push(pm); pm_translate(pm, -0.25f, y0, 0.0f); pm_rotate_x(pm, a); pm_box(pm, 0.0f, 0.0f, 0.0f, W + 0.25f, 0.12f, run); pm_pop(pm); si_end(pm);
        }
        /* the portico: its step, two columns, the entablature, its pediment, and its roof back to the sloped one */
        const float pd = 1.5f, ptop = pl + 3.0f, ph = 1.3f, ppitch = 30.0f, pz = gz + pd;
        si_box(pm, SI_DARK, cx - ph, 0.0f, gz, cx + ph, pl, pz + 0.6f);
        for (int s = 0; s < 2; ++s) put(pm, PMK_H_COLUMN, cx + (s ? 1.0f : -1.0f), pl, pz - 0.25f, 1.0f, (ptop - pl - 0.35f) / HK_COL_H);
        pm_mat(pm, PMAT_HTRIM); pm_box(pm, cx - ph, ptop - 0.35f, gz, cx + ph, ptop, pz);
        pm_push(pm); pm_translate(pm, cx, ptop, pz); hk_pediment(pm, ph, ppitch, pd); pm_pop(pm);
        const float prise = ph * tanf(ppitch * PI_F / 180.0f);
        {   /* the tympanum from the level cornice's top up behind the raking ones to under the roof (0.3 over their line: under
             * their tops, so never past them) */
            const float ty[5][2] = { { cx - ph, ptop }, { cx + ph, ptop }, { cx + ph, ptop + H + 0.3f }, { cx, ptop + H + prise + 0.3f }, { cx - ph, ptop + H + 0.3f } };
            si(pm, SI_SIDING); pm_extrude(pm, ty, 5, gz, pz - 0.02f); si_end(pm);
        }
        si(pm, SI_SLATE);
        for (int s = 0; s < 2; ++s) {
            const float a = ppitch * PI_F / 180.0f, run = (ph + 0.4f) / cosf(a);   /* (out over the cornice's returns: HK_DENTIL_D + 0.035) */
            pm_push(pm); pm_translate(pm, cx, ptop + H + prise + 0.32f, 0.0f); pm_rotate_z(pm, s ? -a : a);   /* (on the raking cornices: 0.31 tall) */
            if (s) pm_box(pm, 0.0f, 0.0f, gz - 0.4f, run, 0.1f, pz + 0.35f); else pm_box(pm, -run, 0.0f, gz - 0.4f, 0.0f, 0.1f, pz + 0.35f);
            pm_pop(pm);
        }
        si_end(pm);
        /* the eaves' cornice; the front gable over the section, dressed as a pediment, its louvred vent; its roof */
        pm_push(pm); pm_translate(pm, 0.0f, E - H, 0.0f); hk_run(pm, PMK_H_CORNICE_DENTIL, sx, 1.0f); pm_pop(pm);
        pm_push(pm); pm_translate(pm, cx, E - H, out); hk_pediment(pm, half, pitch, 0.0f); pm_pop(pm);
        const float rise = half * tp;
        pm_push(pm); pm_translate(pm, 0.0f, 0.0f, out); si_gable(pm, SI_SIDING, cx - half, cx + half, E, rise, 0.3f + out); pm_pop(pm);
        put(pm, PMK_H_GABLE_VENT, cx, E + 0.45f * rise, out, 1.0f, 1.0f);
        si(pm, SI_SLATE);
        for (int s = 0; s < 2; ++s) {
            const float a = pitch * PI_F / 180.0f, run = (half + 0.15f) / cosf(a);
            pm_push(pm); pm_translate(pm, cx, E + rise + 0.32f, 0.0f); pm_rotate_z(pm, s ? -a : a);   /* (on the raking cornices) */
            if (s) pm_box(pm, 0.0f, 0.0f, -4.0f, run, 0.12f, out + 0.45f); else pm_box(pm, -run, 0.0f, -4.0f, 0.0f, 0.12f, out + 0.45f);
            pm_pop(pm);
        }
        si_end(pm);
        /* the main's roof: hipped at the far end, its ridge on across to the stack's gable; the gable's bargeboards */
        si_hip(pm, SI_SLATE, -0.35f, W, -D - 0.35f, 0.35f, E, pitch, 0, 1, SI_SIDING);
        pm_mat(pm, PMAT_HTRIM);
        for (int s = 0; s < 2; ++s) {
            const float zA = s ? -D - 0.35f : 0.35f, p0[3] = { W + 0.03f, E - 0.12f, zA }, p1[3] = { W + 0.03f, E - 0.12f + (0.5f * D + 0.35f) * tp, -0.5f * D };
            pm_beam(pm, p0, p1, 0.06f, 0.22f, 0.0f, NULL);
        }
        /* the rear wing: hipped, its window to the garage's side */
        const float ow[1][4] = { { 3.4f, F + 0.6f, 4.4f, F + 2.1f } };
        si_box(pm, SI_SIDING, W - 4.6f, 0.0f, -12.6f, W - 0.3f, E, -D);
        si_wall_x(pm, SI_SIDING, W, -D, 0.0f, 12.6f - D, E, ow, 1);
        win_x(pm, W, F + 0.6f, -D - 3.9f, 1.0f, 1.5f);
        si_hip(pm, SI_SLATE, W - 4.95f, W - 0.01f, -12.95f, -1.0f, E, pitch, 0, 0, SI_SIDING);
    }
    const float ridge = E + (0.5f * D + 0.35f) * tp, zr = -0.5f * D;
    /* the garage, set back under the slab's end: its double door, downlights under its eaves; a window and the aircon on
     * its side */
    const float gx0 = W + 1.4f, gx1 = W + 7.4f, gzz = -4.8f, ge = 2.55f;
    {
        const float og[1][4] = { { gx0 + 0.5f, 0.0f, gx0 + 0.5f + HK_GARAGE2_W, HK_GARAGE_H } };
        pm_push(pm); pm_translate(pm, 0.0f, 0.0f, gzz); si_wall(pm, SI_SIDING, gx0, 0.0f, gx1 - gx0, ge, 0.3f, og, 1, 0.2f); pm_pop(pm);
        put(pm, PMK_H_GARAGE2, gx0 + 0.5f + 0.5f * HK_GARAGE2_W, 0.0f, gzz - 0.12f, 1.0f, 1.0f);
        si_box(pm, SI_SIDING, gx0, 0.0f, -11.0f, gx1 - 0.3f, ge, gzz - 0.3f);
        const float os[1][4] = { { 4.0f, 0.9f, 4.8f, 2.2f } };
        si_wall_x(pm, SI_SIDING, gx1, gzz - 0.3f, 0.0f, 11.0f + gzz - 0.3f, ge, os, 1);
        win_x(pm, gx1, 0.9f, gzz - 0.3f - 4.4f, 0.8f, 1.3f);
        /* (the user at the board's round 3: sloped front and back alone, its ridge up into the slab, not hipped) */
        const float gp3 = atanf((F - 0.15f - ge) / (0.5f * (11.3f + gzz + 0.3f))) * 180.0f / PI_F;
        si_hip(pm, SI_SLATE, gx0, gx1 + 0.3f, -11.3f, gzz + 0.3f, ge, gp3, 1, 1, SI_SIDING);
        for (int k = 0; k < 3; ++k) put_y(pm, PMK_R_DOWNLIGHT, gx0 + 1.0f + 2.0f * (float)k, ge, gzz + 0.15f, 0.0f);
        put_y(pm, PMK_R_AC_PAD, gx1, 0.0f, -10.35f, C3_HP);
        put_y(pm, PMK_R_AIRCON, gx1 + HR_AC_GAP, HR_AC_PAD_H, -10.35f, C3_HP);
    }
    /* ---- design 3 ---- */
    /* the stone breast on the gable, its shoulders weathered back to the stack; the stack over the ridge, its cast cap */
    const float bx1 = W + 1.4f, zs0 = zr - 1.0f, zs1 = zr + 1.0f, S = ridge + 1.4f, cap = S + 0.15f, bz1 = out;
    pm_mat(pm, PMAT_HSTONE);
    pm_box(pm, W, 0.0f, zs0, bx1, E + 0.25f, bz1);
    pm_box(pm, W, E + 0.25f, zs0, bx1, S, zs1);
    {
        const float sh[3][2] = { { bz1, E + 0.25f }, { zs1, E + 0.25f }, { zs1, E + 0.25f + 1.35f } };
        pm_push(pm); pm_translate(pm, W, 0.0f, 0.0f); pm_rotate_y(pm, -C3_HP); pm_extrude(pm, sh, 3, -1.4f, 0.0f); pm_pop(pm);
    }
    pm_mat(pm, PMAT_HCEMENT); pm_box(pm, W - 0.1f, S, zs0 - 0.1f, bx1 + 0.1f, cap, zs1 + 0.1f);
    const float hx = W + 0.7f, hz = zr;
    put_y(pm, PMK_R_HEADER_TANK, hx, cap, hz, C3_HP);   /* (along z: its stub to the east) */
    /* the glass room on the slab against the breast: glazed front and side; its roof up from the front and level on to the
     * back against the stack, the side's glass under both */
    const float gz1 = -1.2f, gz0 = -4.2f, gw = 1.5f, gd = gz1 - gz0, gp = 32.0f, Ef = E - 0.25f, zk = gz1 - 0.62f * gd;
    const float Yf = Ef + 0.62f * gd * tanf(gp * PI_F / 180.0f);
    /* the slab: under the glass room and on back along the gable over the garage's edge, its downlights, a lantern under it */
    const float sz1 = gz1 + 0.2f, sz0 = -8.8f, sx1 = W + 3.1f;
    si_box(pm, SI_RENDER, bx1, F - 0.3f, zs0, sx1, F, sz1);
    si_box(pm, SI_RENDER, W, F - 0.3f, sz0, sx1, F, zs0);
    put_y(pm, PMK_R_DOWNLIGHT, W + 2.25f, F - 0.3f, gz1 - 0.5f, 0.0f);
    put_y(pm, PMK_R_DOWNLIGHT, W + 2.25f, F - 0.3f, gz0 + 0.6f, 0.0f);
    put_y(pm, PMK_H_LANTERN_IRON, bx1, 1.9f, gz0 + 0.4f, C3_HP);
    pm_push(pm); pm_translate(pm, bx1, F, gz1); glaze(pm, gw, Ef - F, Ef - F, 0.0f, 2, 3, 0.07f); pm_pop(pm);
    pm_push(pm); pm_translate(pm, bx1 + gw, F, gz1); pm_rotate_y(pm, C3_HP); glaze(pm, gd, Ef - F, Yf - F, gz1 - zk, 3, 2, 0.07f); pm_pop(pm);
    si_box(pm, SI_SIDING, bx1, F, gz0, bx1 + gw, Yf, gz0 + 0.12f);   /* (its back wall) */
    {
        const float a = gp * PI_F / 180.0f, run = (gz1 + 0.15f - zk) / cosf(a);
        si(pm, SI_SLATE);
        pm_push(pm); pm_translate(pm, bx1, Yf, zk); pm_rotate_x(pm, a); pm_box(pm, 0.0f, 0.0f, 0.0f, gw + 0.15f, 0.1f, run); pm_pop(pm);
        pm_box(pm, bx1, Yf, gz0 - 0.15f, bx1 + gw + 0.15f, Yf + 0.1f, zk);
        si_end(pm);
    }
    /* the box room on the slab behind, against the gable: flat-roofed under a thin slab out past it, its window boxed out to
     * the side over a ledge */
    {
        const float rz1 = -5.4f, rz0 = sz0, rx1 = W + 2.8f, top = F + 2.5f;
        const float ow[1][4] = { { 0.75f, 0.55f, 2.65f, 1.75f } };
        si_box(pm, SI_SIDING, W, F, rz0, rx1 - 0.3f, top, rz1);
        pm_push(pm); pm_translate(pm, rx1, F, rz1); pm_rotate_y(pm, C3_HP); si_wall(pm, SI_SIDING, 0.0f, 0.0f, rz1 - rz0, top - F, 0.3f, ow, 1, 0.1f);
        HkWindow w = { HK_FRAME_GEORGIAN, HK_SILL_STONE, HK_HEAD_LINTEL, 0, 0, 1.9f, 1.2f, 0.1f, 0, 0.0f, 0.0f };
        pm_push(pm); pm_translate(pm, 1.7f, 0.55f, 0.0f); hk_window(pm, &w); pm_pop(pm);
        si_box(pm, SI_SIDING, 0.55f, 0.2f, 0.0f, 2.85f, 0.5f, 0.3f);   /* its ledge */
        pm_pop(pm);
        si_box(pm, SI_SLATE, W, top, rz0 - 0.25f, rx1 + 0.3f, top + 0.14f, rz1 + 0.25f);
    }
    /* ---- the plant on the main roof: the steel tank on its stand behind the ridge, the vessel on its frame west of it ---- */
    const float tx = 5.6f, tz = zr - 2.1f, ttop = 8.3f;
    {
        const float hp = 0.5f * (HR_STAND_W + 0.16f);
        pm_push(pm); pm_translate(pm, tx, ttop, tz);
        for (int k = 0; k < 4; ++k) {
            const float lx = k & 1 ? hp - 0.06f : -hp + 0.06f, lz = k & 2 ? hp - 0.06f : -hp + 0.06f;
            const float foot = E + (tz + lz + D + 0.35f) * tp;
            pm_push(pm); pm_translate(pm, lx, foot - ttop, lz); pm_scale(pm, 0.75f, ttop - foot, 0.75f); pm_place(pm, PMK_R_FRAME_POST); pm_pop(pm);
        }
        pm_place(pm, PMK_R_STAND_TOP);
        pm_push(pm); pm_translate(pm, 0.0f, HR_STAND_TOP, 0.0f); hr_tank(pm, 1, 1.0f, 0.0f); pm_pop(pm);
        pm_pop(pm);
    }
    const float vx = 2.8f, vz = zr - 0.7f, vb = 8.95f;
    for (int s = 0; s < 2; ++s) {
        const float x = vx + (s ? 0.54f : -0.54f), za = vz - 0.4f, zb = vz + 0.4f;
        pm_push(pm); pm_translate(pm, x, vb, za); pm_rotate_y(pm, -C3_HP); pm_scale(pm, zb - za, 1.0f, 1.0f); pm_place(pm, PMK_R_FRAME_BEAM); pm_pop(pm);
        for (int e = 0; e < 2; ++e) {
            const float z = e ? zb - 0.05f : za + 0.05f, foot = E + (z + D + 0.35f) * tp, top = vb - HR_BEAM_H;
            if (top - foot > 0.03f) { pm_push(pm); pm_translate(pm, x, foot, z); pm_scale(pm, 1.0f, top - foot, 1.0f); pm_place(pm, PMK_R_FRAME_POST); pm_pop(pm); }
        }
    }
    put_y(pm, PMK_R_VESSEL, vx, vb, vz, 0.0f);
    /* ---- the pipes ---- */
    const float yn = vb + HR_VES_Y + HR_VES_R + 0.13f, tr = 0.5f * HR_STEEL_D, ty = ttop + HR_STAND_TOP;
    {   /* the vessel to the tank, twice */
        const float a[5][3] = { { vx + 0.648f, yn, vz }, { vx + 0.648f, ty + 1.2f, vz }, { tx - 0.7f, ty + 1.2f, vz }, { tx - 0.7f, ty + 1.2f, tz }, { tx - tr + 0.02f, ty + 1.2f, tz } };
        pipe3(pm, 0.05f, a, 5);
        const float b[5][3] = { { vx - 0.648f, yn, vz }, { vx - 0.648f, ty + 1.42f, vz }, { vx - 0.648f, ty + 1.42f, tz - 0.75f }, { tx, ty + 1.42f, tz - 0.75f }, { tx, ty + 1.42f, tz - tr + 0.02f } };
        pipe3(pm, 0.04f, b, 5);
    }
    {   /* the tank across the roof and up the stack's side into the header tank's lid */
        const float zl = hz + 0.2f, xl = hx - 0.2f, yl = cap + HR_HDR_H + 0.03f, yp = ty + 0.75f;
        const float c[6][3] = { { tx + tr - 0.02f, yp, tz }, { W - 0.25f, yp, tz }, { W - 0.25f, yp, zl }, { W - 0.25f, yl + 0.3f, zl }, { xl, yl + 0.3f, zl }, { xl, yl, zl } };
        pipe3(pm, 0.05f, c, 6);
        const float v[3] = { W - 0.25f, yp + 0.5f, zl }, up[3] = { 0, 1, 0 };
        hr_pipe_piece(pm, PMK_R_VALVE, 0.05f, v, up);
    }
    {   /* the header tank's stub down onto the glass room's level roof */
        const float sz = hz - HR_HDR_STUB_X;
        const float c[3][3] = { { hx + 0.5f * HR_HDR_D + 0.1f, cap + 0.2f, sz }, { bx1 + 0.25f, cap + 0.2f, sz }, { bx1 + 0.25f, Yf + 0.1f, sz } };
        pipe3(pm, 0.045f, c, 3);
    }
    {   /* two down the stack's back from the header tank: one into the slab, one through it to the ground (its valve, the
         * meter); one out of the gable down into the slab */
        const float zb = zs0 - 0.17f, zt = hz - 0.5f * HR_HDR_L + 0.03f, yt = cap + 0.25f;
        const float d1[3][3] = { { hx + 0.25f, yt, zt }, { hx + 0.25f, yt, zb }, { hx + 0.25f, 0.02f, zb } };
        pipe3(pm, 0.05f, d1, 3);
        const float d2[3][3] = { { hx - 0.25f, yt - 0.08f, zt }, { hx - 0.25f, yt - 0.08f, zb }, { hx - 0.25f, F, zb } };
        pipe3(pm, 0.04f, d2, 3);
        const float d3[3][3] = { { W, E + 0.5f, zb - 0.35f }, { W + 1.25f, E + 0.5f, zb - 0.35f }, { W + 1.25f, F, zb - 0.35f } };
        pipe3(pm, 0.05f, d3, 3);
        const float v[3] = { hx + 0.25f, 1.1f, zb }, up[3] = { 0, 1, 0 };
        hr_pipe_piece(pm, PMK_R_VALVE, 0.05f, v, up);
        put_y(pm, PMK_R_METER, W, 0.9f, zb - 0.6f, C3_HP);
    }
    /* ---- the water heater on the rear wing's garage-side slope ---- */
    {
        const float a = pitch * PI_F / 180.0f, s0 = 0.3f;
        const float org[3] = { W - s0 * cosf(a), E + s0 * sinf(a) + 0.004f, -9.6f };
        const float ex[3] = { 0.0f, 0.0f, 1.0f }, ey[3] = { sinf(a), cosf(a), 0.0f }, ez[3] = { -cosf(a), sinf(a), 0.0f };
        pm_push(pm); pm_frame(pm, org, ex, ey, ez); pm_place(pm, PMK_R_SOLAR_TUBES); pm_pop(pm);
    }
}

/* HM10b3b, the builder's colonial's designs 4, 5 and 6 (its sheet's panels 4-6), mocked up from my reading of the panels
 * for the user's corrections before any shell (the user, 2026-12-22; panel 5's garage converted, panel 6's pylon porch
 * across the front). The house as built (panel 1), in clapboard as the panels draw it: a main CB_W x CB_D of two storeys
 * over a plinth, five bays, hipped; the garage wing set back at its east end. x east (the garage's side, the viewer's
 * right), z to the street (the front on z 0), y up. */
#define CB_W  12.0f
#define CB_D  9.0f
#define CB_PL 0.3f
#define CB_F  3.4f    /* the first floor (the plinth and the ground storey) */
#define CB_E  6.4f    /* the eaves */
#define CB_P  34.0f   /* the main's pitch */
#define CB_OV 0.35f   /* its eaves out */
static const float CB_WX[5] = { 1.3f, 3.6f, 6.0f, 8.4f, 10.7f };
static float cb_tp(void) { return tanf(CB_P * PI_F / 180.0f); }
static float cb_ridge(void) { return CB_E + (0.5f * CB_D + CB_OV) * cb_tp(); }
static float cb_slope(float z) { return CB_E + (CB_OV - z) * cb_tp(); }   /* the main's front slope over z */
/* a shuttered sash (w x h), its foot's middle at (x, y, z) on a wall turned ay (0 the front, +pi/2 the east, -pi/2 the west) */
static void cb_win(Pm *pm, float x, float y, float z, float w, float h, float ay) {
    HkWindow k = { HK_FRAME_GEORGIAN, HK_SILL_STONE, HK_HEAD_LINTEL, HK_SHUT_LOUVRE, 0, w, h, 0.12f, 0, 0.0f, 0.0f };
    pm_push(pm); pm_translate(pm, x, y, z); pm_rotate_y(pm, ay); hk_window(pm, &k); pm_pop(pm);
}
/* an end wall at x facing s (-1 the west, +1 the east) over z0..z1 (z0 < z1) and y0..y1, its openings (z0', y0', z1', y1')
 * in the world's z, each a shuttered sash */
static void cb_end(Pm *pm, int part, float x, int s, float z0, float z1, float y0, float y1, const float (*o)[4], int n, int sash) {
    float oo[8][4];
    for (int k = 0; k < n; ++k) {
        if (s > 0) { oo[k][0] = z1 - o[k][2]; oo[k][2] = z1 - o[k][0]; } else { oo[k][0] = o[k][0] - z0; oo[k][2] = o[k][2] - z0; }
        oo[k][1] = o[k][1]; oo[k][3] = o[k][3];
    }
    pm_push(pm);
    if (s > 0) { pm_translate(pm, x, 0.0f, z1); pm_rotate_y(pm, C3_HP); } else { pm_translate(pm, x, 0.0f, z0); pm_rotate_y(pm, -C3_HP); }
    si_wall(pm, part, 0.0f, y0, z1 - z0, y1 - y0, 0.3f, (const float (*)[4])oo, n, 0.12f);
    pm_pop(pm);
    if (sash) for (int k = 0; k < n; ++k) cb_win(pm, x, o[k][1], 0.5f * (o[k][0] + o[k][2]), o[k][2] - o[k][0], o[k][3] - o[k][1], s > 0 ? C3_HP : -C3_HP);
}
/* the main's two storeys of end windows (world z, y), two along a storey */
static const float CB_ENDW[4][4] = { { -6.9f, CB_PL + 0.75f, -5.9f, CB_PL + 2.35f }, { -3.1f, CB_PL + 0.75f, -2.1f, CB_PL + 2.35f },
                                     { -6.9f, CB_F + 0.6f, -5.9f, CB_F + 2.2f }, { -3.1f, CB_F + 0.6f, -2.1f, CB_F + 2.2f } };
/* the main's ends (unless bare: bit 0 the west, 1 the east), its back, its hipped roof */
static void cb_body(Pm *pm, int bare) {
    const float zb = -CB_D + 0.3f, zf = -0.3f;
    if (!(bare & 1)) cb_end(pm, SI_SIDING, 0.0f, -1, zb, zf, 0.0f, CB_E, CB_ENDW, 4, 1);
    if (!(bare & 2)) cb_end(pm, SI_SIDING, CB_W, +1, zb, zf, 0.0f, CB_E, CB_ENDW, 4, 1);
    si_box(pm, SI_SIDING, 0.0f, 0.0f, -CB_D, CB_W, CB_E, zb);
    si_hip(pm, SI_SLATE, -CB_OV, CB_W + CB_OV, -CB_D - CB_OV, CB_OV, CB_E, CB_P, 0, 0, SI_SIDING);
}
static void cb_cornice(Pm *pm, float x0, float x1) {
    if (x1 - x0 < 0.3f) return;
    pm_push(pm); pm_translate(pm, x0, CB_E - HK_DENTIL_H, 0.0f); hk_run(pm, PMK_H_CORNICE_DENTIL, x1 - x0, 1.0f); pm_pop(pm);
}
/* the front gable as built over cx +- half, dressed as a pediment, its vent; its roof back into the main's */
static void cb_xgable(Pm *pm, float cx, float half) {
    const float rise = half * cb_tp(), a = CB_P * PI_F / 180.0f, run = (half + 0.15f) / cosf(a);
    pm_push(pm); pm_translate(pm, cx, CB_E - HK_DENTIL_H, 0.0f); hk_pediment(pm, half, CB_P, 0.0f); pm_pop(pm);
    si_gable(pm, SI_SIDING, cx - half, cx + half, CB_E, rise, 0.3f);
    put(pm, PMK_H_GABLE_VENT, cx, CB_E + 0.45f * rise, 0.0f, 1.0f, 1.0f);
    si(pm, SI_SLATE);
    for (int s = 0; s < 2; ++s) {
        pm_push(pm); pm_translate(pm, cx, CB_E + rise + 0.32f, 0.0f); pm_rotate_z(pm, s ? -a : a);
        if (s) pm_box(pm, 0.0f, 0.0f, -4.0f, run, 0.12f, 0.45f); else pm_box(pm, -run, 0.0f, -4.0f, 0.0f, 0.12f, 0.45f);
        pm_pop(pm);
    }
    si_end(pm);
}
/* the door as built at cx: six panels between sidelights under a fanlight, a lantern each side */
static void cb_door(Pm *pm, float cx) {
    pm_push(pm); pm_translate(pm, cx, CB_PL, 0.0f); hk_door(pm, HK_DOOR_6P, HK_CASE_NONE, 1.0f, 2.2f, 0.12f); pm_pop(pm);
    for (int s = 0; s < 2; ++s) put(pm, PMK_H_SIDELIGHT, cx + (s ? 0.75f : -0.75f), CB_PL, -0.1f, 1.0f, 2.2f / HK_DOOR_H);
    put(pm, PMK_H_FANLIGHT, cx, CB_PL + 2.25f, -0.1f, 2.0f / HK_FAN_W, 0.5f / HK_FAN_H);
}
/* the portico as built (panel 1): a step, four columns, the entablature, its pediment and roof back to the wall; lanterns */
static void cb_portico(Pm *pm, float cx) {
    const float pd = 1.8f, ptop = CB_PL + 3.0f, rise = 1.75f * tanf(25.0f * PI_F / 180.0f) + HK_DENTIL_H;
    si_box(pm, SI_DARK, cx - 1.8f, 0.0f, 0.0f, cx + 1.8f, CB_PL, pd + 0.4f);
    const float cols[4] = { cx - 1.45f, cx - 1.0f, cx + 1.0f, cx + 1.45f };
    for (int k = 0; k < 4; ++k) put(pm, PMK_H_COLUMN, cols[k], CB_PL, pd - 0.25f, 1.0f, (ptop - CB_PL - 0.35f) / HK_COL_H);
    pm_mat(pm, PMAT_HTRIM); pm_box(pm, cx - 1.75f, ptop - 0.35f, 0.0f, cx + 1.75f, ptop, pd);
    pm_push(pm); pm_translate(pm, cx, ptop, pd); hk_pediment(pm, 1.75f, 25.0f, pd); pm_pop(pm);
    const float tri[3][2] = { { cx - 1.75f, ptop }, { cx + 1.75f, ptop }, { cx, ptop + rise } };
    si(pm, SI_SIDING); pm_extrude(pm, tri, 3, 0.0f, pd - 0.02f); si_end(pm);
    si(pm, SI_SLATE);
    for (int s = 0; s < 2; ++s) {
        const float a = 25.0f * PI_F / 180.0f, run = 2.0f / cosf(a);
        pm_push(pm); pm_translate(pm, cx, ptop + rise + 0.02f, 0.0f); pm_rotate_z(pm, s ? -a : a);
        if (s) pm_box(pm, 0.0f, 0.0f, -0.2f, run, 0.1f, pd + 0.3f); else pm_box(pm, -run, 0.0f, -0.2f, 0.0f, 0.1f, pd + 0.3f);
        pm_pop(pm);
    }
    si_end(pm);
    for (int s = 0; s < 2; ++s) put(pm, PMK_H_LANTERN_IRON, cx + (s ? 1.35f : -1.35f), CB_PL + 1.75f, 0.0f, 1.0f, 1.0f);
}
/* the garage wing as built: gx0 east gw wide, its front on gz, eaves at ge; the double door, its roof gabled along x (its
 * east gable closed), downlights under its eaves */
static void cb_garage(Pm *pm, float gx0, float gw, float gz, float ge) {
    const float og[1][4] = { { gx0 + 0.5f, 0.0f, gx0 + 0.5f + HK_GARAGE2_W, HK_GARAGE_H } };
    pm_push(pm); pm_translate(pm, 0.0f, 0.0f, gz); si_wall(pm, SI_SIDING, gx0, 0.0f, gw, ge, 0.3f, og, 1, 0.2f); pm_pop(pm);
    put(pm, PMK_H_GARAGE2, gx0 + 0.5f + 0.5f * HK_GARAGE2_W, 0.0f, gz - 0.12f, 1.0f, 1.0f);
    si_box(pm, SI_SIDING, gx0, 0.0f, gz - 6.5f, gx0 + gw, ge, gz - 0.3f);
    float ry, rz;
    si_roof(pm, SI_SLATE, gx0 - 0.1f, gx0 + gw + 0.3f, ge, gz + 0.4f, 7.3f, 22.0f, 0.12f, &ry, &rz);
    float t[3][3] = { { gx0 + gw, ge, gz }, { gx0 + gw, ge, gz - 6.5f }, { gx0 + gw, ge + 3.65f * tanf(22.0f * PI_F / 180.0f), gz - 3.25f } };
    const float c[3] = { gx0, ge, gz - 3.25f };
    si(pm, SI_SIDING); si_face(pm, t, 3, c); si_end(pm);
    for (int k = 0; k < 3; ++k) put_y(pm, PMK_R_DOWNLIGHT, gx0 + 1.0f + 2.0f * (float)k, ge, gz + 0.2f, 0.0f);
}
/* a tapered pier on y0..y1 round (cx, cz): half sides hx0, hz0 at its foot, hx1, hz1 at its top */
static void cb_frustum(Pm *pm, int part, float cx, float cz, float y0, float y1, float hx0, float hz0, float hx1, float hz1) {
    const float B[4][3] = { { cx - hx0, y0, cz - hz0 }, { cx + hx0, y0, cz - hz0 }, { cx + hx0, y0, cz + hz0 }, { cx - hx0, y0, cz + hz0 } };
    float T[4][3] = { { cx - hx1, y1, cz - hz1 }, { cx + hx1, y1, cz - hz1 }, { cx + hx1, y1, cz + hz1 }, { cx - hx1, y1, cz + hz1 } };
    const float c[3] = { cx, 0.5f * (y0 + y1), cz };
    si(pm, part);
    for (int k = 0; k < 4; ++k) {
        float f[4][3];
        for (int i = 0; i < 3; ++i) { f[0][i] = B[k][i]; f[1][i] = B[(k + 1) & 3][i]; f[2][i] = T[(k + 1) & 3][i]; f[3][i] = T[k][i]; }
        si_face(pm, f, 4, c);
    }
    si_face(pm, T, 4, c);
    si_end(pm);
}
/* a cast beam of w by h from a to b (centre line; its ends square to the line in plan, plumb): a stand-in's box along
 * the line in x = const (the pylons' beams run front to back) */
static void cb_beam_cast(Pm *pm, const float a[3], const float b[3], float w, float h) {
    const float x0 = a[0] - 0.5f * w, x1 = a[0] + 0.5f * w;
    const float P[8][3] = { { x0, a[1] - 0.5f * h, a[2] }, { x1, a[1] - 0.5f * h, a[2] }, { x1, a[1] + 0.5f * h, a[2] }, { x0, a[1] + 0.5f * h, a[2] },
                            { x0, b[1] - 0.5f * h, b[2] }, { x1, b[1] - 0.5f * h, b[2] }, { x1, b[1] + 0.5f * h, b[2] }, { x0, b[1] + 0.5f * h, b[2] } };
    static const int F[6][4] = { { 0, 1, 2, 3 }, { 5, 4, 7, 6 }, { 1, 5, 6, 2 }, { 4, 0, 3, 7 }, { 3, 2, 6, 7 }, { 4, 5, 1, 0 } };
    const float c[3] = { a[0], 0.5f * (a[1] + b[1]), 0.5f * (a[2] + b[2]) };
    si(pm, SI_RENDER);
    for (int k = 0; k < 6; ++k) {
        float f[4][3];
        for (int i = 0; i < 4; ++i) for (int j = 0; j < 3; ++j) f[i][j] = P[F[k][i]][j];
        si_face(pm, f, 4, c);
    }
    si_end(pm);
}
/* a glass triangle (one-sided, facing away from c) */
static void cb_glass(Pm *pm, const float a[3], const float b[3], const float d[3], const float c[3]) {
    float f[3][3];
    for (int i = 0; i < 3; ++i) { f[0][i] = a[i]; f[1][i] = b[i]; f[2][i] = d[i]; }
    pm_mat(pm, PMAT_HFROST); pm->part = 0; si_face(pm, f, 3, c);
}
/* a steel pipe through points in any direction (a mock-up's: the game's runs are hr_pipe_big's, axis-aligned) */
static void cb_pipe(Pm *pm, float r, const float (*p)[3], int n) {
    PmPath pa;
    pm_path_init(&pa, n);
    for (int i = 0; i < n; ++i) pm_path_add(&pa, p[i][0], p[i][1], p[i][2], 1);
    PmPath f;
    pm_path_init(&f, 4 * n + 4);
    pm_path_fillet(&pa, 3.0f * r, 3, &f);
    pm_mat(pm, PMAT_HGALV); pm->part = 0;
    pm_tube(pm, &f, r, 10, 3);
    pm_path_free(&f); pm_path_free(&pa);
}
/* a frame of steel glazing in the xy plane (face on z 0): x0..x1 by y0..y1, mullions at nx + 1 even places, transoms at the
 * heights ty (n of them) */
static void cb_glazing(Pm *pm, float x0, float x1, float y0, float y1, int nx, const float *ty, int n, float bar, int mat) {
    pm_mat(pm, mat); pm->part = 0;
    pm_box(pm, x0, y0, -0.05f, x1, y1, -0.03f);
    pm_mat(pm, PMAT_HIRON);
    for (int i = 0; i <= nx; ++i) {
        const float x = fminf(fmaxf(x0 + (x1 - x0) * (float)i / (float)nx - 0.5f * bar, x0), x1 - bar);
        pm_box(pm, x, y0, -0.07f, x + bar, y1, 0.02f);
    }
    pm_box(pm, x0, y0, -0.07f, x1, y0 + bar, 0.02f);
    pm_box(pm, x0, y1 - bar, -0.07f, x1, y1, 0.02f);
    for (int j = 0; j < n; ++j) pm_box(pm, x0, ty[j] - 0.5f * bar, -0.07f, x1, ty[j] + 0.5f * bar, 0.02f);
}

/* Design 4, the sunroom (panel 4, seen from the house's west: its left): a grand glass room on the first floor at the main's
 * west end, out past its front and its end wall, glazed on both, in a heavy concrete frame (a slab with an upstand under it,
 * a deep band over it), a rail across its glass at three quarters, a sloped roof over it behind the band, a concrete box on
 * the band's inner end; the ground floor under it clad in concrete; the front gable, portico and garage kept; [K] a steel
 * tank and aerials on the ridge. */
static void vig_colonial4(Pm *pm) {
    const float W = CB_W, cx = 6.0f, half = 3.6f;
    /* the room: x rx0..rx1 (its east end at the front gable's section), z rz0..rz1; the glass yg..yt, 0.15 in from the bands */
    const float rx0 = -1.6f, rx1 = cx - 1.85f, rz0 = -3.5f, rz1 = 1.7f, yg = CB_F + 0.25f, yt = CB_E - 0.1f, bt = yt + 0.75f;
    const float gx = rx0 + 0.15f, gz = rz1 - 0.15f;
    /* ---- the house: the ground floor's west bay and end clad in concrete under the room, the rest as built ---- */
    {
        const float og[2][4] = { { CB_WX[0] - 0.5f, CB_PL + 0.75f, CB_WX[0] + 0.5f, CB_PL + 2.35f }, { CB_WX[1] - 0.5f, CB_PL + 0.75f, CB_WX[1] + 0.5f, CB_PL + 2.35f } };
        si_wall(pm, SI_RENDER, 0.0f, 0.0f, rx1, CB_F, 0.3f, og, 2, 0.12f);
        for (int k = 0; k < 2; ++k) cb_win(pm, CB_WX[k], CB_PL + 0.75f, 0.0f, 1.0f, 1.6f, 0.0f);
        float o[3][4];
        const int bay[2] = { 3, 4 };
        for (int k = 0; k < 2; ++k) { o[k][0] = CB_WX[bay[k]] - 0.5f; o[k][1] = CB_PL + 0.75f; o[k][2] = CB_WX[bay[k]] + 0.5f; o[k][3] = CB_PL + 2.35f; }
        o[2][0] = cx - 1.0f; o[2][1] = CB_PL; o[2][2] = cx + 1.0f; o[2][3] = CB_PL + 2.75f;
        si_wall(pm, SI_SIDING, rx1, 0.0f, W - rx1, CB_F, 0.3f, (const float (*)[4])o, 3, 0.12f);
        for (int k = 0; k < 2; ++k) cb_win(pm, CB_WX[bay[k]], CB_PL + 0.75f, 0.0f, 1.0f, 1.6f, 0.0f);
        float o1[3][4];
        for (int k = 0; k < 3; ++k) { o1[k][0] = CB_WX[k + 2] - 0.5f; o1[k][1] = CB_F + 0.6f; o1[k][2] = CB_WX[k + 2] + 0.5f; o1[k][3] = CB_F + 2.2f; }
        si_wall(pm, SI_SIDING, rx1, CB_F, W - rx1, CB_E - CB_F, 0.3f, (const float (*)[4])o1, 3, 0.12f);
        for (int k = 0; k < 3; ++k) cb_win(pm, CB_WX[k + 2], CB_F + 0.6f, 0.0f, 1.0f, 1.6f, 0.0f);
        cb_door(pm, cx);
        /* the west end: concrete on the ground floor, siding over it behind the room */
        cb_end(pm, SI_RENDER, 0.0f, -1, -CB_D + 0.3f, -0.3f, 0.0f, CB_F, CB_ENDW, 2, 1);
        cb_end(pm, SI_SIDING, 0.0f, -1, -CB_D + 0.3f, rz0, CB_F, CB_E, CB_ENDW + 2, 1, 1);
        cb_body(pm, 1);
        cb_cornice(pm, cx + half, W);
        cb_xgable(pm, cx, half);
        cb_portico(pm, cx);
        cb_garage(pm, W, 6.0f, -1.8f, 3.0f);
        /* [K] a steel tank on the ridge between aerials */
        const float ridge = cb_ridge();
        pm_push(pm); pm_translate(pm, 6.6f, ridge - 0.1f, -4.5f); hr_tank(pm, 1, 1.0f, 0.0f); pm_pop(pm);
        put_y(pm, PMK_R_AERIAL_YAGI, 5.3f, ridge - 0.05f, -4.5f, 0.0f);
        put_y(pm, PMK_R_AERIAL_YAGI, 7.9f, ridge - 0.05f, -4.6f, 0.6f);
    }
    /* ---- the room ---- */
    /* the slab under it and its upstand round the front and the west (the heavy frame's foot), downlights under its reach */
    si_box(pm, SI_RENDER, rx0, CB_F - 0.45f, rz0, rx1, CB_F, rz1);
    si_box(pm, SI_RENDER, rx0, CB_F, rz1 - 0.15f, rx1, yg, rz1);
    si_box(pm, SI_RENDER, rx0, CB_F, rz0, rx0 + 0.15f, yg, rz1 - 0.15f);
    for (int k = 0; k < 4; ++k) put_y(pm, PMK_R_DOWNLIGHT, -0.8f + 1.5f * (float)k, CB_F - 0.45f, 0.85f, 0.0f);
    for (int k = 0; k < 2; ++k) put_y(pm, PMK_R_DOWNLIGHT, -0.8f, CB_F - 0.45f, -1.0f - 1.4f * (float)k, 0.0f);
    /* the glass: the front and the west, dark steel mullions, the rail at three quarters of its height */
    {
        const float rail = yg + 0.75f * (yt - yg);
        pm_push(pm); pm_translate(pm, 0.0f, 0.0f, gz); cb_glazing(pm, gx, rx1, yg, yt, 6, &rail, 1, 0.08f, PMAT_HLAMP); pm_pop(pm);
        pm_push(pm); pm_translate(pm, gx, 0.0f, rz0); pm_rotate_y(pm, -C3_HP); cb_glazing(pm, 0.0f, gz - rz0, yg, yt, 4, &rail, 1, 0.08f, PMAT_HLAMP); pm_pop(pm);
        /* (its inner walls: the room's back and its east end, lit) */
        si_box(pm, SI_RENDER, rx0, CB_F, rz0, rx1, yt, rz0 + 0.12f);
        si_box(pm, SI_RENDER, rx1 - 0.12f, CB_F, rz0, rx1, yt, gz);
    }
    /* the band over it, out past the glass; the box on its inner end; the room's sloped roof behind the band */
    si_box(pm, SI_RENDER, rx0 - 0.25f, yt, rz0 - 0.1f, rx1, bt, rz1 + 0.25f);
    si_box(pm, SI_RENDER, rx1 - 1.1f, bt, 0.2f, rx1, bt + 0.6f, rz1 + 0.25f);
    si_hip(pm, SI_SLATE, rx0 - 0.1f, rx1 - 1.1f, rz0 - 0.1f, rz1 + 0.1f, bt - 0.3f, 30.0f, 0, 0, SI_SIDING);
    /* the concrete stack over the room's back (the panel's box behind the band) */
    si_box(pm, SI_RENDER, -1.1f, bt - 0.3f, rz0 + 0.3f, 0.7f, bt + 1.6f, rz0 + 1.6f);
}

/* Design 5, the arch (panel 5): the front gable rebuilt as a concrete frame standing out from the front, a round-headed
 * opening up through it into the gable, its deep reveal; in it a two-storey glazed entrance (the double door between
 * sidelights, a cast box across at the first floor with a downlight under it, the arched window over it to the arch); a slit
 * up the west pier and one near the apex, lanterns on the piers; steps up into the reveal between low cast walls, a breeze
 * band in the east one; the garage converted (the user's call), a sixth of the main's width: one cast storey of rooms behind a
 * breeze screen, a balcony on it behind a short breeze rail, the upper storey inset behind the balcony (round 2, the user's
 * markup); [K] a plant box on the ridge, solar panels on the upper storey's roof; pipes from the plant box down the east hip
 * and the main's east end onto the balcony. */
static void vig_colonial5(Pm *pm) {
    const float W = CB_W, cx = 6.0f, fh = 2.5f, R = 1.5f, S = 5.5f, fz = 1.2f, Ef = CB_E + 0.2f, gp = 50.0f;
    const float A = Ef + fh * tanf(gp * PI_F / 180.0f), ridge = cb_ridge();
    /* ---- the main: a bay each side of the frame (the east one's lights paired); hipped ---- */
    {
        const float o[5][4] = { { 0.8f, CB_PL + 0.75f, 1.8f, CB_PL + 2.35f }, { 0.8f, CB_F + 0.6f, 1.8f, CB_F + 2.2f },
                                { 9.6f, CB_PL + 0.75f, 11.0f, CB_PL + 2.35f }, { 9.6f, CB_F + 0.6f, 11.0f, CB_F + 2.2f }, { cx - R, 0.0f, cx + R, CB_E } };
        si_wall(pm, SI_SIDING, 0.0f, 0.0f, W, CB_E, 0.3f, o, 5, 0.3f);
        for (int k = 0; k < 4; ++k) cb_win(pm, 0.5f * (o[k][0] + o[k][2]), o[k][1], 0.0f, o[k][2] - o[k][0], 1.6f, 0.0f);
        cb_body(pm, 2);
        cb_end(pm, SI_SIDING, W, +1, -CB_D + 0.3f, -0.3f, 0.0f, CB_E, NULL, 0, 1);
        cb_cornice(pm, 0.0f, cx - fh); cb_cornice(pm, cx + fh, W);
    }
    /* ---- the frame: its piers either side of the round-headed opening and the gable over it to its apex, cast, from the
     * front's plane out fz; its coping; the cross roof behind its rakes back into the main's ---- */
    {
        float poly[40][2];
        int n = 0;
        poly[n][0] = cx - fh; poly[n][1] = 0.0f; n++;
        poly[n][0] = cx - R; poly[n][1] = 0.0f; n++;
        const int seg = 14;
        for (int i = 0; i <= seg; ++i) { const float t = PI_F * (1.0f - (float)i / (float)seg); poly[n][0] = cx + R * cosf(t); poly[n][1] = S + R * sinf(t); n++; }
        poly[n][0] = cx + R; poly[n][1] = 0.0f; n++;
        poly[n][0] = cx + fh; poly[n][1] = 0.0f; n++;
        poly[n][0] = cx + fh; poly[n][1] = Ef; n++;
        poly[n][0] = cx; poly[n][1] = A; n++;
        poly[n][0] = cx - fh; poly[n][1] = Ef; n++;
        si(pm, SI_RENDER); pm_extrude(pm, (const float (*)[2])poly, n, -0.3f, fz); si_end(pm);
        const float a = gp * PI_F / 180.0f, run = (fh + 0.2f) / cosf(a);
        pm_mat(pm, PMAT_HTRIM);
        for (int s = 0; s < 2; ++s) {
            pm_push(pm); pm_translate(pm, cx, A + 0.02f, 0.0f); pm_rotate_z(pm, s ? -a : a);
            if (s) pm_box(pm, 0.0f, 0.0f, -0.35f, run, 0.16f, fz + 0.08f); else pm_box(pm, -run, 0.0f, -0.35f, 0.0f, 0.16f, fz + 0.08f);
            pm_pop(pm);
        }
        const float zr = CB_OV - (A - CB_E) / cb_tp();   /* (where its ridge meets the main's slope) */
        si(pm, SI_SLATE);
        for (int s = 0; s < 2; ++s) {
            pm_push(pm); pm_translate(pm, cx, A + 0.02f, 0.0f); pm_rotate_z(pm, s ? -a : a);
            if (s) pm_box(pm, 0.0f, 0.0f, zr - 0.3f, run, 0.12f, -0.3f); else pm_box(pm, -run, 0.0f, zr - 0.3f, 0.0f, 0.12f, -0.3f);
            pm_pop(pm);
        }
        si_end(pm);
        /* the slit near its apex, the one up the west pier, the piers' lanterns */
        pm_mat(pm, PMAT_HGLASS); pm->part = 0;
        pm_box(pm, cx - 0.11f, A - 2.3f, fz, cx + 0.11f, A - 1.1f, fz + 0.01f);
        pm_box(pm, cx - fh + 0.35f, CB_F + 0.3f, fz, cx - fh + 0.6f, CB_F + 2.4f, fz + 0.01f);
        for (int s = 0; s < 2; ++s) put(pm, PMK_H_LANTERN_IRON, cx + (s ? fh - 0.5f : 0.5f - fh), 2.3f, fz, 1.0f, 1.0f);
    }
    /* ---- the entrance in the arch: the double door between sidelights, a transom over; the box across at the first floor; the
     * arched window over it ---- */
    {
        const float yb = CB_F - 0.3f, yt = CB_F + 0.6f, bar = 0.08f;
        put(pm, PMK_H_DOOR_TRANSOM, cx, CB_PL, -0.05f, 1.0f, (yb - CB_PL) / HK_DDOOR_H);
        for (int s = 0; s < 2; ++s) {
            const float xa = s ? cx + 0.5f * HK_DDOOR_W + 0.05f : cx - R, xb = s ? cx + R : cx - 0.5f * HK_DDOOR_W - 0.05f, ty = yb - 0.6f;
            cb_glazing(pm, xa, xb, CB_PL, yb, 1, &ty, 1, bar, PMAT_HLAMP);
        }
        si_box(pm, SI_RENDER, cx - R, yb, 0.0f, cx + R, yt, 0.9f);
        put_y(pm, PMK_R_DOWNLIGHT, cx, yb, 0.45f, 0.0f);
        float g[24][2];
        int n = 0;
        g[n][0] = cx - R; g[n][1] = yt; n++;
        g[n][0] = cx + R; g[n][1] = yt; n++;
        const int seg = 14;
        for (int i = 0; i <= seg; ++i) { const float t = PI_F * (float)i / (float)seg; g[n][0] = cx + R * cosf(t); g[n][1] = S + R * sinf(t); n++; }
        pm_mat(pm, PMAT_HLAMP); pm->part = 0;
        pm_extrude(pm, (const float (*)[2])g, n, -0.05f, -0.03f);
        pm_mat(pm, PMAT_HIRON);
        for (int i = -1; i <= 1; ++i) {
            const float x = cx + 0.75f * (float)i, top = S + sqrtf(R * R - (x - cx) * (x - cx));
            pm_box(pm, x - 0.5f * bar, yt, -0.07f, x + 0.5f * bar, top, 0.02f);
        }
        pm_box(pm, cx - R, 4.75f, -0.07f, cx + R, 4.75f + bar, 0.02f);
        pm_box(pm, cx - R, S - bar, -0.07f, cx + R, S, 0.02f);
        const float up[3] = { 0.0f, 0.0f, 1.0f };
        for (int i = 0; i < seg; ++i) {
            const float t0 = PI_F * (float)i / (float)seg, t1 = PI_F * (float)(i + 1) / (float)seg;
            const float p0[3] = { cx + (R - 0.05f) * cosf(t0), S + (R - 0.05f) * sinf(t0), -0.025f }, p1[3] = { cx + (R - 0.05f) * cosf(t1), S + (R - 0.05f) * sinf(t1), -0.025f };
            pm_beam(pm, p0, p1, bar, 0.09f, 0.0f, up);
        }
    }
    /* ---- the steps up into the reveal, the low cast walls either side (no planting), a breeze band in the east one ---- */
    si_box(pm, SI_DARK, cx - R - 0.2f, 0.0f, 0.0f, cx + R + 0.2f, CB_PL, fz + 0.4f);
    si_box(pm, SI_DARK, cx - R - 0.2f, 0.0f, fz + 0.4f, cx + R + 0.2f, 0.15f, fz + 0.8f);
    si_box(pm, SI_RENDER, cx - fh - 1.0f, 0.0f, 0.4f, cx - fh - 0.05f, 0.9f, fz + 1.0f);
    si_box(pm, SI_RENDER, cx + fh + 0.05f, 0.0f, fz - 0.3f, cx + fh + 3.3f, 0.85f, fz + 0.4f);
    pm_push(pm); pm_translate(pm, cx + fh + 0.65f, 0.2f, fz + 0.41f); hr_breeze_twring(pm, 2.0f, 0.5f); pm_pop(pm);
    /* ---- the garage converted (the user's call), 2 m wide (round 3: half round 2's): one cast storey of rooms, its front
     * a breeze screen over glass, a tall window down its east side; on its roof a balcony behind a short rail of breeze
     * blocks along the front and round the east side, a glazed door onto it from the main's first floor; the upper storey
     * inset behind it (the user's markup), its front a breeze screen over glass, its east side breeze; [K] solar panels on
     * its roof ---- */
    {
        const float wx0 = W, wx1 = W + 2.0f, wz = -0.8f, wb = -8.0f, gt = CB_F + 0.3f, ins = 1.4f, uz = wz - ins;
        const float ut = CB_E + 0.6f, rk = 0.15f, rb = 0.7f, rc = 0.15f, rt = gt + rk + rb + rc;
        /* the ground storey: its front wall round the screen, the screen and its glass, its body and slab */
        const float o[1][4] = { { wx0 + 0.3f, 0.9f, wx1 - 0.3f, gt - 0.65f } };
        pm_push(pm); pm_translate(pm, 0.0f, 0.0f, wz); si_wall(pm, SI_RENDER, wx0, 0.0f, wx1 - wx0, gt - 0.3f, 0.3f, o, 1, 0.3f); pm_pop(pm);
        pm_push(pm); pm_translate(pm, o[0][0], o[0][1], wz - 0.1f); hr_breeze_twring(pm, o[0][2] - o[0][0], o[0][3] - o[0][1]); pm_pop(pm);
        pm_mat(pm, PMAT_HLAMP); pm->part = 0;
        pm_box(pm, o[0][0], o[0][1], wz - 0.32f, o[0][2], o[0][3], wz - 0.3f);
        si_box(pm, SI_RENDER, wx0, 0.0f, wb, wx1, gt - 0.3f, wz - 0.3f);
        si_box(pm, SI_RENDER, wx0, gt - 0.3f, wb, wx1 + 0.05f, gt, wz + 0.05f);
        pm_mat(pm, PMAT_HLAMP); pm->part = 0;
        pm_box(pm, wx1, 0.5f, wz - 2.8f, wx1 + 0.02f, gt - 0.8f, wz - 1.6f);
        /* the rail: a cast kerb, the breeze, a cast coping; along the front, then back down the east side to the upper storey */
        si_box(pm, SI_RENDER, wx0, gt, wz - 0.2f, wx1, gt + rk, wz + 0.05f);
        si_box(pm, SI_RENDER, wx0, rt - rc, wz - 0.22f, wx1 + 0.02f, rt, wz + 0.07f);
        pm_push(pm); pm_translate(pm, wx0 + 0.05f, gt + rk, wz - 0.06f); hr_breeze_twring(pm, wx1 - wx0 - 0.25f, rb); pm_pop(pm);
        si_box(pm, SI_RENDER, wx1 - 0.2f, gt, uz, wx1 + 0.05f, gt + rk, wz - 0.2f);
        si_box(pm, SI_RENDER, wx1 - 0.22f, rt - rc, uz, wx1 + 0.07f, rt, wz - 0.2f);
        pm_push(pm); pm_translate(pm, wx1 - 0.06f, gt + rk, wz - 0.2f); pm_rotate_y(pm, C3_HP); hr_breeze_twring(pm, ins - 0.2f, rb); pm_pop(pm);
        /* the door onto the balcony from the main's first floor, in its east end */
        pm_push(pm); pm_translate(pm, W + 0.08f, 0.0f, wz - 0.2f); pm_rotate_y(pm, C3_HP); cb_glazing(pm, 0.0f, 0.8f, gt, gt + 2.2f, 1, NULL, 0, 0.06f, PMAT_HLAMP); pm_pop(pm);
        /* the upper storey: its front (the screen over glass), its body and parapet, its east screen */
        const float uo[1][4] = { { wx0 + 0.3f, gt + 0.4f, wx1 - 0.3f, ut - 0.4f } };
        pm_push(pm); pm_translate(pm, 0.0f, 0.0f, uz); si_wall(pm, SI_RENDER, wx0, gt, wx1 - wx0, ut - gt, 0.3f, uo, 1, 0.3f); pm_pop(pm);
        pm_push(pm); pm_translate(pm, uo[0][0], uo[0][1], uz - 0.1f); hr_breeze_twring(pm, uo[0][2] - uo[0][0], uo[0][3] - uo[0][1]); pm_pop(pm);
        pm_mat(pm, PMAT_HLAMP); pm->part = 0;
        pm_box(pm, uo[0][0], uo[0][1], uz - 0.32f, uo[0][2], uo[0][3], uz - 0.3f);
        si_box(pm, SI_RENDER, wx0, gt, wb, wx1, ut, uz - 0.3f);
        si_box(pm, SI_RENDER, wx0, ut, wb, wx1 + 0.05f, ut + 0.3f, uz + 0.05f);
        pm_push(pm); pm_translate(pm, wx1 + 0.01f, gt + 0.5f, uz - 0.6f); pm_rotate_y(pm, C3_HP); hr_breeze_twring(pm, 3.0f, ut - gt - 1.0f); pm_pop(pm);
        const float a = 15.0f * PI_F / 180.0f, ex[3] = { 1.0f, 0.0f, 0.0f };
        const float ey[3] = { 0.0f, cosf(a), sinf(a) }, ez[3] = { 0.0f, sinf(a), -cosf(a) };
        for (int k = 0; k < 2; ++k) {
            const float org[3] = { wx0 + 0.45f, ut + 0.75f, uz - 0.8f - 2.2f * (float)k };
            pm_push(pm); pm_frame(pm, org, ex, ey, ez); hr_solar_flush(pm, 1, 1); pm_pop(pm);
        }
    }
    /* ---- [K] the plant box on the ridge, an aerial; pipes from the box down the east hip and the main's east end onto the
     * wing's balcony, into its floor ---- */
    {
        pm_mat(pm, PMAT_HGALV); pm->part = 0;
        pm_box(pm, 4.9f, ridge - 0.5f, -5.15f, 6.9f, ridge + 1.05f, -3.85f);
        pm_box(pm, 4.8f, ridge + 1.05f, -5.25f, 7.0f, ridge + 1.12f, -3.75f);
        put_y(pm, PMK_R_AERIAL_YAGI, 4.2f, ridge - 0.05f, -4.5f, 0.0f);
        for (int k = 0; k < 3; ++k) {
            /* side by side down the east hip face, on clips 0.15 off it, over the eaves and down the end in front of the wing */
            const float r = k ? 0.045f : 0.06f, dz = 0.12f * (float)k, z = -2.1f + dz, t = tanf(CB_P * PI_F / 180.0f);
            const float p[5][3] = { { 6.9f, ridge + 0.5f, -4.75f + dz }, { 7.6f, ridge + 0.4f, -4.75f + dz },
                                    { 10.0f, CB_E + t * (CB_W - 10.0f) + 0.15f + r, -2.6f + dz },
                                    { CB_W + 0.15f, CB_E + 0.3f, z }, { CB_W + 0.15f, CB_F + 0.3f, z } };
            cb_pipe(pm, r, p, 5);
        }
    }
}

/* Design 6, the pylons and the service tower (panel 6): the portico replaced by a porch across the front (the user's call):
 * two tapered concrete pylons, one at the main's west end and one west of the door, each carrying a cast beam that
 * cantilevers a little past it and rises back to the wall (round 2, the user's markup), a lean-to of glass on steel between
 * the beams, and over the door a gabled canopy of steel and glass from the east beam to the tower, its apex over the door;
 * a raised terrace under it behind a low wall between the pylons; the door moved east beside the tower (the panel's 0.7 W);
 * a concrete tower at the main's east end (0.2 W), proud of the front, over the ridge, with slits up it and a shoulder
 * against the main to over the eaves; [K] a steel tank on its cap; four pipes from the tank over its east edge and down its
 * east face to a cabinet; the body (two dormers, no front gable) and the garage kept. */
static void vig_colonial6(Pm *pm) {
    const float W = CB_W, ridge = cb_ridge(), tw = 2.4f, tx0 = W - tw, sx0 = tx0 + 0.75f, tz = 1.2f, tzb = -5.0f, ttop = ridge + 1.0f;
    const float dx = 8.3f, PZ = 2.6f, ph = 3.0f, lx = 0.45f, rx = 6.9f;
    /* ---- the house as built: four bays west of the tower, the door in the fourth; hipped, two dormers; the garage ---- */
    {
        float o[8][4];
        int n = 0;
        for (int k = 0; k < 3; ++k) { o[n][0] = CB_WX[k] - 0.5f; o[n][1] = CB_PL + 0.75f; o[n][2] = CB_WX[k] + 0.5f; o[n][3] = CB_PL + 2.35f; n++; }
        for (int k = 0; k < 4; ++k) { o[n][0] = CB_WX[k] - 0.5f; o[n][1] = CB_F + 0.6f; o[n][2] = CB_WX[k] + 0.5f; o[n][3] = CB_F + 2.2f; n++; }
        o[n][0] = dx - 0.5f; o[n][1] = CB_PL; o[n][2] = dx + 0.5f; o[n][3] = CB_PL + 2.75f; n++;
        si_wall(pm, SI_SIDING, 0.0f, 0.0f, W, CB_E, 0.3f, (const float (*)[4])o, n, 0.12f);
        for (int k = 0; k < n - 1; ++k) cb_win(pm, 0.5f * (o[k][0] + o[k][2]), o[k][1], 0.0f, 1.0f, 1.6f, 0.0f);
        pm_push(pm); pm_translate(pm, dx, CB_PL, 0.0f); hk_door(pm, HK_DOOR_6P, HK_CASE_NONE, 1.0f, 2.2f, 0.12f); pm_pop(pm);
        put(pm, PMK_H_FANLIGHT, dx, CB_PL + 2.25f, -0.1f, 1.0f / HK_FAN_W, 0.5f / HK_FAN_H);
        for (int s = 0; s < 2; ++s) put(pm, PMK_H_LANTERN_IRON, dx + (s ? 0.85f : -0.85f), CB_PL + 1.75f, 0.0f, 1.0f, 1.0f);
        cb_body(pm, 0);
        cb_cornice(pm, 0.0f, tx0);
        for (int k = 0; k < 2; ++k) {
            const float x = k ? 7.2f : 4.6f, z = -1.3f;
            pm_push(pm); pm_translate(pm, x, cb_slope(z), z); hk_dormer(pm, HK_DORMER_GABLE, 1.4f); pm_pop(pm);
        }
        cb_garage(pm, W, 6.0f, -1.8f, 3.0f);
    }
    /* ---- the tower: its shaft (slits up its front by its east edge, one up its east face), the shoulder west of it to over
     * the eaves, its cap; the tank on it and the pipes down its east face ---- */
    {
        const float sl[3][4] = { { W - 0.62f, 0.9f, W - 0.34f, 2.9f }, { W - 0.62f, CB_F + 0.4f, W - 0.34f, CB_F + 2.6f }, { W - 0.62f, CB_E + 0.6f, W - 0.34f, ridge - 0.2f } };
        pm_push(pm); pm_translate(pm, 0.0f, 0.0f, tz); si_wall(pm, SI_RENDER, sx0, 0.0f, W - sx0, ttop, 0.3f, sl, 3, 0.12f); pm_pop(pm);
        pm_mat(pm, PMAT_HLAMP); pm->part = 0;
        for (int k = 0; k < 3; ++k) pm_box(pm, sl[k][0], sl[k][1], tz - 0.13f, sl[k][2], sl[k][3], tz - 0.11f);
        si_box(pm, SI_RENDER, sx0, 0.0f, tzb, W, ttop, tz - 0.3f);
        si_box(pm, SI_RENDER, tx0, 0.0f, -2.2f, sx0, CB_E + 0.9f, tz);
        si_box(pm, SI_RENDER, sx0 - 0.08f, ttop, tzb - 0.08f, W + 0.08f, ttop + 0.18f, tz + 0.08f);
        pm_mat(pm, PMAT_HLAMP); pm->part = 0;
        pm_box(pm, W, CB_F + 0.4f, tz - 0.6f, W + 0.01f, CB_E + 1.6f, tz - 0.35f);
        const float cxs = 0.5f * (sx0 + W) - 0.05f, cy = ttop + 0.18f, czt = -2.6f;
        pm_push(pm); pm_translate(pm, cxs, cy, czt); hr_tank(pm, 1, 1.0f, 0.0f); pm_pop(pm);
        for (int k = 0; k < 4; ++k) {
            const float r = k == 0 ? 0.09f : 0.06f, z = 0.55f - 0.27f * (float)k, y = cy + 0.95f - 0.17f * (float)k, x = W + 0.16f;
            const float p[4][3] = { { cxs + 0.3f, y, czt + 0.3f }, { cxs + 0.3f, y, z }, { x, y, z }, { x, 0.95f, z } };
            cb_pipe(pm, r, p, 4);
        }
        put_y(pm, PMK_R_CABINET, W, 0.0f, 0.1f, C3_HP);
    }
    /* ---- the porch: the pylons, the terrace and its low wall, the steps to the door ---- */
    cb_frustum(pm, SI_RENDER, lx, PZ, 0.0f, ph, 0.65f, 0.6f, 0.42f, 0.4f);
    cb_frustum(pm, SI_RENDER, rx, PZ, 0.0f, ph, 0.65f, 0.6f, 0.42f, 0.4f);
    si_box(pm, SI_DARK, 0.0f, 0.0f, 0.0f, rx + 0.4f, CB_PL, PZ + 0.3f);
    si_box(pm, SI_RENDER, lx + 0.66f, 0.0f, PZ - 0.05f, rx - 0.66f, 0.8f, PZ + 0.25f);
    si_box(pm, SI_DARK, rx + 0.4f, 0.0f, 0.0f, tx0 - 0.05f, CB_PL, 1.4f);
    si_box(pm, SI_DARK, dx - 1.0f, 0.0f, 1.4f, dx + 1.0f, 0.15f, 1.8f);
    /* the cantilevers (round 2, the user's markup): a cast beam on each pylon's head, square ended a little proud of the
     * pylon's front, rising back to the wall, the east one heavier and higher; a cast beam along the wall from the east one's
     * back end to the tower */
    const float bz0 = PZ + 0.7f, bzw = 0.35f;
    {
        const float l0[3] = { lx, ph + 0.25f, bz0 }, l1[3] = { lx, 3.85f, 0.0f };
        const float r0[3] = { rx, ph + 0.3f, bz0 }, r1[3] = { rx, 4.0f, bzw };
        cb_beam_cast(pm, l0, l1, 0.5f, 0.5f);
        cb_beam_cast(pm, r0, r1, 0.6f, 0.6f);
        si_box(pm, SI_RENDER, rx + 0.3f, 3.6f, 0.0f, tx0, CB_F + 0.55f, bzw);
    }
    /* the lean-to between them: a steel front beam just under the cast beams' tops, a wall plate under the first floor's
     * sills, five rafters and the glass over them, downlights under the front beam */
    {
        const float xa = lx + 0.25f, xb = rx - 0.3f, wq = CB_F + 0.15f, fy = ph + 0.1f, fz2 = PZ + 0.45f;
        pm_mat(pm, PMAT_HIRON); pm->part = 0;
        const float f0[3] = { xa, fy, fz2 }, f1[3] = { xb, fy, fz2 }, w0[3] = { xa, wq, 0.08f }, w1[3] = { xb, wq, 0.08f };
        pm_beam(pm, f0, f1, 0.18f, 0.26f, 0.0f, NULL);
        pm_beam(pm, w0, w1, 0.12f, 0.2f, 0.0f, NULL);
        for (int k = 1; k <= 5; ++k) {
            const float x = xa + (xb - xa) * (float)k / 6.0f;
            const float a[3] = { x, fy + 0.15f, fz2 }, b[3] = { x, wq + 0.12f, 0.08f };
            pm_beam(pm, a, b, 0.07f, 0.14f, 0.0f, NULL);
        }
        const float g0[3] = { xa, fy + 0.24f, fz2 + 0.1f }, g1[3] = { xb, fy + 0.24f, fz2 + 0.1f }, g2[3] = { xb, wq + 0.2f, 0.08f }, g3[3] = { xa, wq + 0.2f, 0.08f };
        const float c[3] = { 0.5f * (xa + xb), 0.0f, 1.0f };
        cb_glass(pm, g0, g1, g2, c); cb_glass(pm, g0, g2, g3, c);
        for (int k = 0; k < 3; ++k) put_y(pm, PMK_R_DOWNLIGHT, xa + (xb - xa) * (0.2f + 0.3f * (float)k), fy - 0.13f, fz2, 0.0f);
    }
    /* the door's canopy between the east cast beam and the tower: steel and glass, a gable to the street with its apex over
     * the door, its ridge rising gently back to the wall beam's face */
    {
        const float xa = rx + 0.3f, xb = tx0, xm = 0.5f * (xa + xb), ye = ph + 0.15f, ya = ye + 0.5f, yeb = 3.6f, yab = 3.9f, zf = PZ + 0.45f;
        pm_mat(pm, PMAT_HIRON); pm->part = 0;
        const float e0[3] = { xa, ye, zf }, e1[3] = { xb, ye, zf }, ap[3] = { xm, ya, zf }, aw[3] = { xm, yab, bzw }, b0[3] = { xa, yeb, bzw }, b1[3] = { xb, yeb, bzw };
        pm_beam(pm, e0, ap, 0.16f, 0.24f, 0.0f, NULL);
        pm_beam(pm, ap, e1, 0.16f, 0.24f, 0.0f, NULL);
        pm_beam(pm, ap, aw, 0.12f, 0.2f, 0.0f, NULL);
        pm_beam(pm, e1, b1, 0.12f, 0.2f, 0.0f, NULL);
        const float c[3] = { xm, ye - 2.0f, 1.0f };
        cb_glass(pm, e0, ap, aw, c); cb_glass(pm, e0, aw, b0, c);
        cb_glass(pm, ap, e1, b1, c); cb_glass(pm, ap, b1, aw, c);
        put_y(pm, PMK_R_DOWNLIGHT, xm, ye, 1.7f, 0.0f);
        put_y(pm, PMK_R_DOWNLIGHT, xm, ye, 0.8f, 0.0f);
    }
}

/* HM10b4a, the craftsman's designs 2 and 6 (its sheet's panels 2 and 6), mocked up from my reading of the panels for the
 * user's corrections before any shell (as the colonial's b3b). The house as built (panel 1): a main CR_W x CR_D on a raised
 * rubble basement CR_PL, its door right of the middle (the panels': about 0.6 of the front), the veranda across the front
 * on four rubble piers with tapered columns, its steps between the second and third. x east (the viewer's right: the
 * panels are seen from 32 degrees right of the front), z to the street (the front wall on z 0), y up. */
#define CR_W  10.0f
#define CR_D  10.0f
#define CR_PL 0.9f    /* the raised basement */
#define CR_PZ 2.9f    /* the veranda's depth */
#define CR_DX 6.0f    /* the door */
static const float CR_PX[4] = { 0.4f, 4.2f, 7.0f, 9.6f };
/* a craftsman grid window (w x h) with its casing, its sill's middle at (x, y) on a wall at z facing ay */
static void cr_win(Pm *pm, float x, float y, float z, float w, float h, float ay) {
    HkWindow k = { HK_FRAME_GRID, HK_SILL_TIMBER, HK_HEAD_CASING, 0, 0, w, h, 0.1f, 0, 0.0f, 0.0f };
    pm_push(pm); pm_translate(pm, x, y, z); pm_rotate_y(pm, ay); hk_window(pm, &k); pm_pop(pm);
}
/* the basement, the veranda (its deck, piers, parapets, columns, beam, braces) and its shed roof over x0..x1 back to the wall
 * (the roof's top at the wall returned), the steps and their cheeks, the retaining wall at the street */
static float cr_porch(Pm *pm, float x0, float x1) {
    const float beam = CR_PL + 2.45f, ptop = CR_PL + 0.95f, pz = CR_PZ;
    si_box(pm, SI_DARK, 0.0f, 0.0f, -CR_D, CR_W, CR_PL, 0.0f);
    si_box(pm, SI_DARK, 0.0f, 0.0f, 0.0f, CR_W, CR_PL, pz + 0.3f);
    for (int k = 0; k < 4; ++k) {
        si_box(pm, SI_DARK, CR_PX[k] - 0.38f, 0.0f, pz - 0.38f, CR_PX[k] + 0.38f, ptop, pz + 0.38f);
        put(pm, PMK_H_COLUMN_TAPER, CR_PX[k], ptop, pz, 1.0f, (beam - ptop) / HK_TCOL_H);
    }
    si_box(pm, SI_DARK, CR_PX[0] + 0.38f, CR_PL, pz - 0.15f, CR_PX[1] - 0.38f, CR_PL + 0.8f, pz + 0.15f);
    si_box(pm, SI_DARK, CR_PX[2] + 0.38f, CR_PL, pz - 0.15f, CR_PX[3] - 0.38f, CR_PL + 0.8f, pz + 0.15f);
    pm_mat(pm, PMAT_HTIMBER); pm->part = 0; pm_box(pm, 0.0f, beam, pz - 0.2f, CR_W, beam + 0.4f, pz + 0.2f);
    for (int k = 0; k < 4; ++k)
        for (int s = 0; s < 2; ++s) {
            if ((k == 0 && !s) || (k == 3 && s)) continue;
            pm_push(pm); pm_translate(pm, CR_PX[k] + (s ? 0.2f : -0.2f), beam, pz); pm_rotate_y(pm, s ? 0.5f * PI_F : -0.5f * PI_F);
            pm_scale(pm, 1.0f, 1.0f, 0.8f); pm_place(pm, PMK_H_KNEE_BRACE); pm_pop(pm);
        }
    const float a = atan2f(0.4f, pz + 0.6f);
    if (x1 > x0) {
        si(pm, SI_DARK);
        pm_push(pm); pm_translate(pm, x0 - 0.2f * (x0 < 0.1f), beam + 0.4f, pz + 0.6f); pm_rotate_x(pm, a);
        pm_box(pm, 0.0f, 0.0f, -(pz + 0.6f) / cosf(a), x1 - x0 + 0.2f * (x0 < 0.1f) + 0.2f * (x1 > CR_W - 0.1f), 0.14f, 0.0f); pm_pop(pm);
        si_end(pm);
    }
    /* the steps between the second and third piers, their cheeks; the retaining wall */
    const float sa = CR_PX[1] + 0.4f, sb = CR_PX[2] - 0.4f;
    for (int k = 0; k < 5; ++k) si_box(pm, SI_DARK, sa, 0.0f, pz + 0.3f, sb, CR_PL - 0.18f * (float)k, pz + 0.3f + 0.36f * (float)(k + 1));
    for (int s = 0; s < 2; ++s) { const float x = s ? sb : sa - 0.3f; si_box(pm, SI_DARK, x, 0.0f, pz + 0.3f, x + 0.3f, CR_PL + 0.3f, pz + 2.2f); }
    si_box(pm, SI_DARK, -1.0f, 0.0f, 6.0f, sa - 0.3f, 0.75f, 6.35f);
    si_box(pm, SI_DARK, sb + 0.3f, 0.0f, 6.0f, CR_W + 1.0f, 0.75f, 6.35f);
    put(pm, PMK_R_LANTERN, CR_DX - 0.85f, CR_PL + 1.8f, 0.0f, 1.0f, 1.0f);
    return beam + 0.4f + 0.14f + (pz + 0.6f) * tanf(a);
}
/* the ground storey's front from x0 to x1 (y CR_PL..y1): a ribbon of three lights left of the door, the door, one window
 * right of it */
static void cr_ground(Pm *pm, int part, float y1) {
    const float o[3][4] = { { CR_DX - 0.45f, CR_PL, CR_DX + 0.45f, CR_PL + 2.05f }, { 1.2f, CR_PL + 0.8f, 3.6f, CR_PL + 2.2f },
                            { 7.9f, CR_PL + 0.8f, 9.0f, CR_PL + 2.2f } };
    si_wall(pm, part, 0.0f, CR_PL, CR_W, y1 - CR_PL, 0.25f, o, 3, 0.1f);
    pm_push(pm); pm_translate(pm, CR_DX, CR_PL, 0.0f); hk_door(pm, HK_DOOR_CRAFT, HK_CASE_NONE, 0.9f, 2.05f, 0.1f); pm_pop(pm);
    for (int k = 0; k < 3; ++k) cr_win(pm, 1.6f + 0.8f * (float)k, CR_PL + 0.8f, 0.0f, 0.8f, 1.4f, 0.0f);
    cr_win(pm, 8.45f, CR_PL + 0.8f, 0.0f, 1.1f, 1.4f, 0.0f);
}
/* a steel deck rail from a to b (level), h tall, balusters every 0.12 m */
static void cr_rail(Pm *pm, const float a[3], const float b[3], float h) {
    pm_mat(pm, PMAT_HIRON); pm->part = 0;
    const float t0[3] = { a[0], a[1] + h, a[2] }, t1[3] = { b[0], b[1] + h, b[2] }, m0[3] = { a[0], a[1] + 0.1f, a[2] }, m1[3] = { b[0], b[1] + 0.1f, b[2] };
    pm_beam(pm, t0, t1, 0.06f, 0.05f, 0.0f, NULL);
    pm_beam(pm, m0, m1, 0.04f, 0.04f, 0.0f, NULL);
    const float L = sqrtf((b[0] - a[0]) * (b[0] - a[0]) + (b[2] - a[2]) * (b[2] - a[2]));
    const int n = (int)(L / 0.12f);
    for (int i = 0; i <= n; ++i) {
        const float t = (float)i / (float)(n > 0 ? n : 1), x = a[0] + (b[0] - a[0]) * t, z = a[2] + (b[2] - a[2]) * t;
        const float w = (i == 0 || i == n) ? 0.06f : 0.018f;
        pm_box(pm, x - 0.5f * w, a[1], z - 0.5f * w, x + 0.5f * w, a[1] + h, z + 0.5f * w);
    }
}
/* HM10b4a (the user at the board, 2026-12-23: "make sure the awning reads as solar panels", "make sure the deck is
 * wooden"): the deck's solar awning, the game's (hr_solar_awning), its posts at the corners of x0..x1 by z0..z1 on the deck
 * y, its beams' tops at yt, the panels out ov past the posts */
static void cr_awning(Pm *pm, float x0, float x1, float z0, float z1, float y, float yt, float ov) {
    pm_push(pm); pm_translate(pm, 0.5f * (x0 + x1), y, 0.5f * (z0 + z1)); hr_solar_awning(pm, x1 - x0, z1 - z0, yt - y, ov, 1); pm_pop(pm);
}
/* ...a timber deck over x0..x1 by z0..z1, its boards' tops at y (along x, 0.14 m with 10 mm gaps) on bearers 0.1 m deep */
static void cr_deck(Pm *pm, float x0, float x1, float z0, float z1, float y) {
    pm_mat(pm, PMAT_HTIMBER); pm->part = 0;
    for (float z = z0; z < z1 - 0.02f; z += 0.15f) pm_box(pm, x0, y - 0.03f, z, x1, y, fminf(z + 0.14f, z1));
    pm_box(pm, x0 + 0.02f, y - 0.13f, z0 + 0.02f, x1 - 0.02f, y - 0.031f, z1 - 0.02f);
}
/* a timber louvre panel in the xy plane (face on z 0): x0..x1 by y0..y1, its frame and level slats */
static void cr_louvre(Pm *pm, float x0, float x1, float y0, float y1) {
    pm_mat(pm, PMAT_HTIMBER); pm->part = 0;
    pm_box(pm, x0, y0, -0.1f, x0 + 0.08f, y1, 0.02f); pm_box(pm, x1 - 0.08f, y0, -0.1f, x1, y1, 0.02f);
    pm_box(pm, x0, y0, -0.1f, x1, y0 + 0.08f, 0.02f); pm_box(pm, x0, y1 - 0.08f, -0.1f, x1, y1, 0.02f);
    pm_mat(pm, PMAT_HGLASS); pm_box(pm, x0, y0, -0.16f, x1, y1, -0.14f);
    pm_mat(pm, PMAT_HTIMBER);
    for (float y = y0 + 0.12f; y < y1 - 0.08f; y += 0.11f) {
        const float a = -0.6f;
        pm_push(pm); pm_translate(pm, 0.5f * (x0 + x1), y, -0.05f); pm_rotate_x(pm, a); pm_box(pm, -0.5f * (x1 - x0) + 0.08f, -0.008f, -0.06f, 0.5f * (x1 - x0) - 0.08f, 0.008f, 0.06f); pm_pop(pm);
    }
}
/* a vertical steel vessel: a cylinder r from y0 to y1 on a cone down to the pipe's r at yc (yc < y0), its top dished */
static void cr_vessel(Pm *pm, float x, float z, float yc, float y0, float y1, float r, float rp) {
    const PmProf p[6] = { { 0.0f, yc, 0 }, { rp, yc, 1 }, { r, y0, 1 }, { r, y1, 1 }, { 0.6f * r, y1 + 0.12f, 0 }, { 0.0f, y1 + 0.16f, 0 } };
    pm_mat(pm, PMAT_HGALV); pm->part = 0;
    pm_push(pm); pm_translate(pm, x, 0.0f, z); pm_lathe(pm, p, 6, 20, 0.0f, 0.0f); pm_pop(pm);
    for (int b = 0; b < 2; ++b) {
        const float y = y0 + (y1 - y0) * (b ? 0.7f : 0.3f);
        const PmProf q[4] = { { r, y - 0.04f, 1 }, { r + 0.015f, y - 0.03f, 1 }, { r + 0.015f, y + 0.03f, 1 }, { r, y + 0.04f, 1 } };
        pm_push(pm); pm_translate(pm, x, 0.0f, z); pm_lathe(pm, q, 4, 20, 0.0f, 0.0f); pm_pop(pm);
    }
}

/* Design 2, the added storey (panel 2): the front gable kept but narrowed to the left 0.56 of the front (its apex lower,
 * as the panel's: the whole gable stands left of the box); the right of the main rebuilt as a two-storey flat-roofed block
 * in concrete panels, its upper storey's front pushed out over the veranda's roof as a box: a deep band under it, a
 * framed corner window wrapping the right corner, a timber louvre panel in the front's left third, an overhanging roof
 * slab; a deck on the gable's roof beside the box, its timber floor just over the ridge on a boarded base, a sliding
 * glass hatch in it (a stair up from the attic), a steel rail round it and the solar awning over it (downlights); [K] two steel tanks and a mast aerial on the block's roof; a
 * large pipe from the tanks down the block's side behind the box, elbowing forward to the front corner and down to a
 * meter box. */
static void vig_craftsman2(Pm *pm) {
    const float W = CR_W, gx = 6.4f, E = CR_PL + 3.5f, pitch = 33.0f, tp = tanf(pitch * PI_F / 180.0f), ov = 0.8f;
    const float apex = E + 0.5f * gx * tp, gc = 0.5f * gx;
    const float bx0 = 5.7f, bz0 = -3.5f, bz1 = 1.3f, bs = 4.6f, bf = bs + 0.3f, sill = bf + 0.4f, head = 7.3f, btop = 7.6f, slab = 0.35f;
    const float dk = apex + 0.15f, dx0 = 0.3f, dz0 = -3.3f, dz1 = -0.7f, be = 6.0f;
    cr_porch(pm, 0.0f, W);
    /* ---- the left: the ground storey's front in shingle, the gable (its ribbon, the stick truss), its roof ---- */
    cr_ground(pm, SI_SIDING, E);
    si_box(pm, SI_RENDER, gx, CR_PL, -0.25f, W, E, 0.0f);   /* (the right of the front: the block's concrete over the shingle) */
    si_box(pm, SI_SIDING, 0.0f, CR_PL, -CR_D, 0.25f, E, 0.0f);
    si_box(pm, SI_SIDING, 0.0f, CR_PL, -CR_D, gx, E, -CR_D + 0.25f);
    si_gable(pm, SI_SIDING, 0.0f, gx, E, apex - E, 0.25f);
    for (int k = 0; k < 3; ++k) {
        const float x = gc - 0.85f + 0.85f * (float)k, y = E + 0.15f;
        pm_mat(pm, PMAT_HGLASS); pm_box(pm, x - 0.38f, y, -0.01f, x + 0.38f, y + 0.9f, 0.004f);
        HkWindow w = { HK_FRAME_GRID, k == 1 ? HK_SILL_TIMBER : HK_SILL_NONE, HK_HEAD_NONE, 0, 0, 0.76f, 0.9f, 0.0f, 0, 0.0f, 0.0f };
        pm_push(pm); pm_translate(pm, x, y, 0.0f); hk_window(pm, &w); pm_pop(pm);
    }
    { const float yb = E + 1.15f, half = 0.5f * gx - 1.15f / tp; pm_push(pm); pm_translate(pm, gc, yb, 0.0f); hk_gable_truss(pm, half, pitch); pm_pop(pm); }
    si(pm, SI_DARK);
    for (int s = 0; s < 2; ++s) {
        const float a = pitch * PI_F / 180.0f, run = (s ? (W - gc) : (gc + ov)) / cosf(a);
        pm_push(pm); pm_translate(pm, gc, apex + 0.05f, 0.0f); pm_rotate_z(pm, s ? -a : a);
        if (s) pm_box(pm, 0.0f, 0.0f, -CR_D - ov, fminf(run, (gx - gc + 0.5f) / cosf(a)), 0.15f, ov); else pm_box(pm, -run, 0.0f, -CR_D - ov, 0.0f, 0.15f, ov);
        pm_pop(pm);
    }
    si_end(pm);
    for (int s = 0; s < 2; ++s) {
        const float x = s ? gx - 0.3f : 0.3f, y = E + (0.5f * gx - fabsf(x - gc)) * tp + 0.05f;
        pm_push(pm); pm_translate(pm, x, y, 0.0f); pm_scale(pm, 1.0f, 1.0f, ov / 0.75f); pm_place(pm, PMK_H_KNEE_BRACE); pm_pop(pm);
    }
    pm_push(pm); pm_translate(pm, 0.0f, E, -CR_D); pm_rotate_y(pm, -0.5f * PI_F); hk_rafter_tails(pm, CR_D, 0.6f, pitch, ov); pm_pop(pm);
    /* ---- the block: two storeys of concrete panels over the main's right, a low hipped roof behind the box; the box its upper
     * storey's front, rising over it ---- */
    {
        const float so[4][4] = { { 4.2f, CR_PL + 0.8f, 5.3f, CR_PL + 2.2f }, { 4.2f, E - 0.1f, 5.3f, be - 0.4f }, { 1.2f, CR_PL + 0.8f, 2.3f, CR_PL + 2.2f },
                                 { 1.2f, E - 0.1f, 2.3f, be - 0.4f } };
        si_wall_x(pm, SI_RENDER, W, bz0, CR_PL, CR_D + bz0, be - CR_PL, so, 4);
        for (int k = 0; k < 4; ++k) cr_win(pm, W, so[k][1], bz0 - 0.5f * (so[k][0] + so[k][2]), 1.1f, so[k][3] - so[k][1], C3_HP);
        const float s0[1][4] = { { 1.2f, CR_PL + 0.8f, 2.3f, CR_PL + 2.2f } };
        si_wall_x(pm, SI_RENDER, W, 0.0f, CR_PL, -bz0, bs - CR_PL, s0, 1);
        cr_win(pm, W, s0[0][1], -1.75f, 1.1f, 1.4f, C3_HP);
        si_box(pm, SI_RENDER, gx, CR_PL, -CR_D, W, be, -CR_D + 0.25f);
        si_box(pm, SI_RENDER, gx, E, -CR_D, gx + 0.25f, be, 0.0f);   /* (its west wall over the gable's roof) */
        si_box(pm, SI_RENDER, gx, E, -0.25f, W, bs, 0.0f);            /* (the front under the box's band) */
        si_hip(pm, SI_SLATE, gx - 0.4f, W + 0.4f, -CR_D - 0.4f, bz0 - 0.2f, be, 15.0f, 0, 0, SI_RENDER);
    }
    /* the box: the band under it (its slab's soffit lit), the frame, the louvre panel, the corner window, its roof slab */
    {
        si_box(pm, SI_RENDER, bx0, bs, bz0, W, sill, bz1);
        for (int k = 0; k < 3; ++k) put_y(pm, PMK_R_DOWNLIGHT, bx0 + 1.0f + 1.6f * (float)k, bs, bz1 - 0.45f, 0.0f);
        /* the front: the frame round the louvre (x bx0 + 0.25 .. lx) and the window (wx .. W - 0.25 and on round the corner) */
        const float lx = bx0 + 0.25f + 1.4f, wx = lx + 0.3f, fr = 0.25f;
        si_box(pm, SI_RENDER, bx0, sill, bz1 - 0.3f, bx0 + fr, head, bz1);
        si_box(pm, SI_RENDER, lx, sill, bz1 - 0.3f, wx, head, bz1);
        si_box(pm, SI_RENDER, bx0, head, bz0, W, btop, bz1);
        pm_push(pm); pm_translate(pm, 0.0f, 0.0f, bz1 - 0.05f); cr_louvre(pm, bx0 + fr, lx, sill, head); pm_pop(pm);
        const float tr = head - 0.45f;
        pm_push(pm); pm_translate(pm, 0.0f, 0.0f, bz1 - 0.1f); cb_glazing(pm, wx, W - 0.1f, sill, head, 3, &tr, 1, 0.07f, PMAT_HLAMP); pm_pop(pm);
        const float sz = bz1 - 2.3f;   /* the window's return down the east side, then the frame */
        pm_push(pm); pm_translate(pm, W - 0.1f, 0.0f, bz1 - 0.1f); pm_rotate_y(pm, C3_HP); cb_glazing(pm, 0.0f, bz1 - 0.1f - sz, sill, head, 2, &tr, 1, 0.07f, PMAT_HLAMP); pm_pop(pm);
        si_box(pm, SI_RENDER, W - 0.3f, sill, bz0, W, head, sz);
        si_box(pm, SI_RENDER, bx0, sill, bz0, bx0 + 0.25f, head, bz1 - 0.3f);
        pm_mat(pm, PMAT_HLAMP); pm->part = 0; pm_box(pm, bx0 + 0.25f, sill, bz0 + 0.2f, W - 0.3f, head, bz0 + 0.3f);
        si_box(pm, SI_RENDER, bx0 - slab, btop, bz0 - 0.2f, W + slab, btop + slab, bz1 + slab);
    }
    /* ---- the deck on the gable's roof: its boarded base up from the eaves to its floor, the rail, the awning ---- */
    {
        pm_mat(pm, PMAT_HTIMBER); pm->part = 0;
        pm_box(pm, dx0, E, dz1 - 0.2f, bx0, dk, dz1);
        pm_box(pm, dx0, E, dz0, dx0 + 0.2f, dk, dz1);
        pm_box(pm, dx0, E, dz0, bx0, dk, dz0 + 0.2f);
        cr_deck(pm, dx0, bx0, dz0, dz1, dk + 0.1f);
        /* (HM10b4a, the user, 2026-12-23: "D2 - a": a sliding glass hatch in its floor over a stair up from the attic, the lid
         * sliding back towards the gable's west end) */
        put_y(pm, PMK_R_HATCH, bx0 - 1.0f, dk + 0.1f, -1.9f, -0.5f * PI_F);
        const float r0[3] = { dx0 + 0.05f, dk + 0.1f, dz1 - 0.05f }, r1[3] = { bx0, dk + 0.1f, dz1 - 0.05f }, r2[3] = { dx0 + 0.05f, dk + 0.1f, dz0 + 0.05f };
        cr_rail(pm, r0, r1, 1.0f);
        cr_rail(pm, r2, r0, 1.0f);
        cr_awning(pm, dx0 + 0.2f, bx0 - 0.3f, dz0 + 0.3f, dz1 - 0.25f, dk + 0.1f, dk + 2.55f, 0.35f);
    }
    /* ---- [K] the tanks and the aerial on the block's roof; the pipe down its side to the meter box ---- */
    {
        const float rt = btop + slab;
        pm_push(pm); pm_translate(pm, 7.2f, rt, -2.2f); hr_tank(pm, 1, 1.0f, 0.0f); pm_pop(pm);
        pm_push(pm); pm_translate(pm, 8.6f, rt, -2.5f); hr_tank(pm, 1, 1.15f, 0.0f); pm_pop(pm);
        put_y(pm, PMK_R_AERIAL_YAGI, 6.3f, rt, -3.0f, 0.3f);
        const float xs = W + 0.16f, zb = bz0 + 0.35f, ye = bs - 0.25f, zf = -0.45f;
        const float p[6][3] = { { 8.6f, rt + 1.3f, -2.5f }, { 8.6f, rt + 1.3f, zb }, { xs, rt + 1.3f, zb }, { xs, ye, zb }, { xs, ye, zf }, { xs, 0.05f, zf } };
        pipe3(pm, 0.1f, p, 6);
        const float q[3][3] = { { xs + 0.02f, ye, zf - 0.45f }, { xs + 0.02f, ye, zf - 0.75f }, { xs + 0.02f, 0.05f, zf - 0.75f } };
        pipe3(pm, 0.06f, q, 3);
        for (int k = 0; k < 2; ++k) { const float v[3] = { xs, k ? 2.6f : ye + 1.6f, k ? zf : zb }, up[3] = { 0, 1, 0 }; hr_pipe_piece(pm, PMK_R_FLANGE, 0.1f, v, up); }
        put_y(pm, PMK_R_METER, W, 1.5f, zf - 1.3f, C3_HP);
    }
}

/* Design 6, the cantilever and the service column (panel 6): the house two full storeys, the upper in brick under a flat
 * roof with a deep eave on knee braces; the upper storey's right pushed out over the veranda as a concrete box to the
 * veranda's front, its front on the third and fourth columns: a solid parapet, a corner window wrapping the right corner,
 * an overhanging roof slab; the veranda's roof stopping at the box; the solar awning on the flat roof's left, set back,
 * over a timber deck with a rail round it; the stair head behind the box, its door out onto the deck, two steel tanks on it; the steel service column up the right side
 * behind the box: a vessel on a cone, three large pipes from the tanks down to the ground, a cabinet and meter on them;
 * the annexe set back on the right: a garage under a lean-to canopy, a balcony on brackets over it, a low front gable. */
static void vig_craftsman6(Pm *pm) {
    const float W = CR_W, F = CR_PL + 3.0f, E = F + 2.8f, eo = 0.9f, slab = 0.35f;
    const float bx0 = 5.4f, bz0 = -3.0f, bz1 = CR_PZ - 0.1f, bs = CR_PL + 3.0f, bf = bs + 0.35f, sill = bf + 0.95f, head = E + 0.2f, btop = head + 0.3f;
    cr_porch(pm, 0.0f, bx0);
    /* ---- the ground storey; the upper storey in brick, its four windows left of the box; the flat roof and its eave ---- */
    cr_ground(pm, SI_SIDING, F);
    si_box(pm, SI_SIDING, 0.0f, CR_PL, -CR_D, 0.25f, F, 0.0f);
    {
        const float o[4][4] = { { 0.6f, F + 0.7f, 1.4f, F + 2.1f }, { 1.7f, F + 0.7f, 2.5f, F + 2.1f }, { 2.8f, F + 0.7f, 3.6f, F + 2.1f }, { 3.9f, F + 0.7f, 4.6f, F + 2.1f } };
        si_wall(pm, SI_BRICK, 0.0f, F, bx0, E - F, 0.25f, o, 4, 0.1f);
        for (int k = 0; k < 4; ++k) cr_win(pm, 0.5f * (o[k][0] + o[k][2]), o[k][1], 0.0f, o[k][2] - o[k][0], 1.4f, 0.0f);
        pm_mat(pm, PMAT_HTIMBER); pm->part = 0;
        for (int k = 0; k < 5; ++k) { const float x = k == 0 ? 0.0f : k == 4 ? bx0 - 0.15f : o[k][0] - 0.24f; pm_box(pm, x, F, -0.02f, x + 0.15f, E, 0.03f); }
        pm_box(pm, 0.0f, F, -0.02f, bx0, F + 0.15f, 0.03f);
        si_box(pm, SI_BRICK, 0.0f, F, -CR_D, 0.25f, E, 0.0f);
        si_box(pm, SI_BRICK, 0.0f, CR_PL, -CR_D, W, E, -CR_D + 0.25f);
        const float wo[3][4] = { { 3.6f, CR_PL + 0.8f, 4.7f, CR_PL + 2.2f }, { 5.6f, F + 0.7f, 6.5f, F + 2.1f }, { 7.6f, F + 0.7f, 8.5f, F + 2.1f } };
        si_wall_x(pm, SI_BRICK, W, -3.3f, CR_PL, CR_D - 3.3f, E - CR_PL, wo, 3);
        for (int k = 0; k < 3; ++k) cr_win(pm, W, wo[k][1], -3.3f - 0.5f * (wo[k][0] + wo[k][2]), wo[k][2] - wo[k][0], 1.4f, C3_HP);
        si_box(pm, SI_SIDING, W - 0.25f, CR_PL, bz0, W, F, 0.0f);
        si_box(pm, SI_BRICK, bx0, F, bz0 - 0.3f, W, E, bz0);
        /* the eave: a deep slab round the front (to the box) and the west, a fascia, knee braces under it */
        si_box(pm, SI_RENDER, -eo, E, -CR_D - eo, W, E + slab, eo);
        for (int k = 0; k < 5; ++k) {
            const float x = 0.35f + 1.05f * (float)k;
            pm_push(pm); pm_translate(pm, x, E - 0.02f, 0.0f); pm_scale(pm, 1.0f, 1.0f, eo / 0.75f); pm_place(pm, PMK_H_KNEE_BRACE); pm_pop(pm);
        }
        for (int k = 0; k < 4; ++k) {
            pm_push(pm); pm_translate(pm, 0.0f, E - 0.02f, -1.2f - 2.4f * (float)k); pm_rotate_y(pm, -0.5f * PI_F); pm_scale(pm, 1.0f, 1.0f, eo / 0.75f);
            pm_place(pm, PMK_H_KNEE_BRACE); pm_pop(pm);
        }
    }
    /* ---- the box: its floor on the veranda's beam over the third and fourth columns, a solid parapet, the corner window, the
     * roof slab; the soffit's downlights ---- */
    {
        si_box(pm, SI_RENDER, bx0, bs, bz0, W, sill, bz1);
        for (int k = 0; k < 3; ++k) put_y(pm, PMK_R_DOWNLIGHT, bx0 + 0.9f + 1.6f * (float)k, bs, bz1 - 1.2f, 0.0f);
        const float wx = bx0 + 1.1f, tr = head - 0.45f, sz = bz1 - 2.2f;
        si_box(pm, SI_RENDER, bx0, sill, bz1 - 0.3f, wx, head, bz1);
        si_box(pm, SI_RENDER, bx0, sill, bz0, bx0 + 0.3f, head, bz1);
        pm_push(pm); pm_translate(pm, 0.0f, 0.0f, bz1 - 0.1f); cb_glazing(pm, wx, W - 0.1f, sill, head, 4, &tr, 1, 0.07f, PMAT_HLAMP); pm_pop(pm);
        pm_push(pm); pm_translate(pm, W - 0.1f, 0.0f, bz1 - 0.1f); pm_rotate_y(pm, C3_HP); cb_glazing(pm, 0.0f, bz1 - 0.1f - sz, sill, head, 2, &tr, 1, 0.07f, PMAT_HLAMP); pm_pop(pm);
        si_box(pm, SI_RENDER, W - 0.3f, sill, bz0, W, head, sz);
        pm_mat(pm, PMAT_HLAMP); pm->part = 0; pm_box(pm, bx0 + 0.3f, sill, bz0 + 0.2f, W - 0.3f, head, bz0 + 0.3f);
        si_box(pm, SI_RENDER, bx0, head, bz0, W, btop, bz1);
        si_box(pm, SI_RENDER, bx0 - 0.4f, btop, bz0 - 0.2f, W + 0.4f, btop + slab, bz1 + 0.4f);
    }
    /* ---- the awning on the flat roof's left, set back, over its deck ---- */
    const float rt = E + slab, dk = rt + 0.12f;
    const float kx0 = 7.4f, kz0 = -5.8f, kz1 = bz0 - 0.2f, ktop = dk + 2.6f, vtop = btop + slab + 0.6f;
    {
        /* (HM10b4a: the deck timber, from the rail out to the stair head's door) */
        cr_deck(pm, 0.8f, bx0 - 0.2f, -5.2f, -1.1f, dk);
        cr_deck(pm, bx0 - 0.19f, kx0, -5.2f, kz1 - 0.2f, dk);
        const float r0[3] = { 0.8f, dk, -1.1f }, r1[3] = { bx0 - 0.2f, dk, -1.1f }, r2[3] = { 0.8f, dk, -5.2f };
        cr_rail(pm, r0, r1, 1.0f);
        cr_rail(pm, r2, r0, 1.0f);
        cr_awning(pm, 1.1f, bx0 - 0.4f, -4.9f, -1.4f, dk, dk + 2.45f, 0.35f);
    }
    /* the stair head behind the box (the user, 2026-12-23: "D6 - ok, door"): up TOWER_HEAD over the deck, its door out onto the
     * deck in its west face, a bulkhead over it; the tanks on its top */
    {
        const float dz = -4.5f, dw = 0.9f, dh = 2.05f;
        si_box(pm, SI_RENDER, kx0, rt, kz0, kx0 + 0.25f, ktop, dz - 0.5f * dw);
        si_box(pm, SI_RENDER, kx0, rt, dz + 0.5f * dw, kx0 + 0.25f, ktop, kz1);
        si_box(pm, SI_RENDER, kx0, dk + dh, dz - 0.5f * dw, kx0 + 0.25f, ktop, dz + 0.5f * dw);
        si_box(pm, SI_RENDER, kx0 + 0.25f, rt, kz0, W, ktop, kz1);
        si_box(pm, SI_RENDER, kx0 - 0.1f, ktop, kz0 - 0.1f, W + 0.1f, ktop + 0.15f, kz1 + 0.1f);
        pm_push(pm); pm_translate(pm, kx0 + 0.1f, dk, dz); pm_rotate_y(pm, -0.5f * PI_F); hk_door(pm, HK_DOOR_FLUSH, HK_CASE_NONE, dw, dh, 0.0f); pm_pop(pm);
        put_y(pm, PMK_R_BULKHEAD, kx0, dk + dh + 0.25f, dz, -0.5f * PI_F);
    }
    pm_push(pm); pm_translate(pm, 8.1f, ktop + 0.15f, -4.6f); hr_tank(pm, 1, 1.0f, 0.0f); pm_pop(pm);
    pm_push(pm); pm_translate(pm, 9.3f, ktop + 0.15f, -4.9f); hr_tank(pm, 1, 1.1f, 0.0f); pm_pop(pm);
    /* ---- the service column up the east side behind the box ---- */
    {
        const float xv = W + 0.55f, zv = -3.9f;
        cr_vessel(pm, xv, zv, F + 0.4f, F + 1.0f, vtop, 0.42f, 0.1f);
        for (int k = 0; k < 3; ++k) {
            const float r = k == 0 ? 0.12f : 0.08f, x = W + 0.18f + 0.06f * (float)k, z = -3.25f - 0.28f * (float)k - (k == 2 ? 1.0f : 0.0f), yt = ktop + 1.25f + 0.15f * (float)k;
            const float p[5][3] = { { 8.6f + 0.5f * (float)k, yt, -4.6f }, { 8.6f + 0.5f * (float)k, yt, z }, { x, yt, z }, { x, 0.25f, z }, { x + 0.35f, 0.25f, z } };
            pipe3(pm, r, p, 5);
        }
        const float vp[3][3] = { { xv, F + 0.4f, zv }, { xv, F - 0.1f, zv }, { W + 0.2f, F - 0.1f, zv } };
        pipe3(pm, 0.1f, vp, 3);
        put_y(pm, PMK_R_CABINET, W + 0.3f, 2.0f, -3.55f, C3_HP);
        put_y(pm, PMK_R_METER, W + 0.3f, 1.4f, -4.3f, C3_HP);
        for (int k = 0; k < 2; ++k) { const float v[3] = { W + 0.18f, k ? 5.6f : 3.2f, -3.25f }, up[3] = { 0, 1, 0 }; hr_pipe_piece(pm, PMK_R_FLANGE, 0.12f, v, up); }
    }
    /* ---- the annexe on the east, set back: the garage (its door, a lean-to canopy, a downlight), a balcony on brackets over it,
     * the upper storey, a low front gable ---- */
    {
        const float ax0 = W + 1.1f, ax1 = ax0 + 3.6f, az = -4.4f, ae = 6.0f, ap = 25.0f;
        const float og[2][4] = { { ax0 + 0.5f, 0.0f, ax0 + 0.5f + HK_GARAGE_W, HK_GARAGE_H }, { ax0 + 0.8f, 3.4f, ax1 - 0.8f, 5.6f } };
        pm_push(pm); pm_translate(pm, 0.0f, 0.0f, az); si_wall(pm, SI_SIDING, ax0, 0.0f, ax1 - ax0, ae, 0.25f, og, 2, 0.15f); pm_pop(pm);
        put(pm, PMK_H_GARAGE, ax0 + 0.5f + 0.5f * HK_GARAGE_W, 0.0f, az - 0.12f, 1.0f, 1.0f);
        si_box(pm, SI_SIDING, ax0, 0.0f, -CR_D, ax1, ae, az - 0.25f);
        si_box(pm, SI_DARK, ax0 - 0.1f, HK_GARAGE_H + 0.2f, az, ax1 + 0.1f, HK_GARAGE_H + 0.32f, az + 0.8f);
        put_y(pm, PMK_R_DOWNLIGHT, 0.5f * (ax0 + ax1), HK_GARAGE_H + 0.2f, az + 0.4f, 0.0f);
        si_box(pm, SI_RENDER, ax0 + 0.2f, 3.2f, az, ax1 - 0.2f, 3.4f, az + 1.1f);
        for (int s = 0; s < 2; ++s) {
            pm_push(pm); pm_translate(pm, s ? ax1 - 0.5f : ax0 + 0.5f, 3.2f, az); pm_scale(pm, 1.0f, 1.0f, 1.1f / 0.75f); pm_place(pm, PMK_H_KNEE_BRACE); pm_pop(pm);
        }
        const float b0[3] = { ax0 + 0.25f, 3.4f, az + 1.05f }, b1[3] = { ax1 - 0.25f, 3.4f, az + 1.05f }, b2[3] = { ax0 + 0.25f, 3.4f, az + 0.05f }, b3[3] = { ax1 - 0.25f, 3.4f, az + 0.05f };
        cr_rail(pm, b0, b1, 1.0f); cr_rail(pm, b2, b0, 1.0f); cr_rail(pm, b1, b3, 1.0f);
        const float tp = tanf(ap * PI_F / 180.0f), half = 0.5f * (ax1 - ax0);
        si_gable(pm, SI_SIDING, ax0, ax1, ae, half * tp, 0.0f);
        pm_push(pm); pm_translate(pm, 0.0f, 0.0f, az); si_gable(pm, SI_SIDING, ax0, ax1, ae, half * tp, 0.25f); pm_pop(pm);
        si(pm, SI_DARK);
        for (int s = 0; s < 2; ++s) {
            const float a = ap * PI_F / 180.0f, run = (half + 0.5f) / cosf(a), cx = 0.5f * (ax0 + ax1);
            pm_push(pm); pm_translate(pm, cx, ae + half * tp + 0.04f, 0.0f); pm_rotate_z(pm, s ? -a : a);
            if (s) pm_box(pm, 0.0f, 0.0f, -CR_D - 0.4f, run, 0.14f, az + 0.6f); else pm_box(pm, -run, 0.0f, -CR_D - 0.4f, 0.0f, 0.14f, az + 0.6f);
            pm_pop(pm);
        }
        si_end(pm);
    }
}

/* HM10b4b, the craftsman's designs 3, 4 and 5 (its sheet's panels 3-5; docs/residential-panels-na.md CR3-CR5 as the user
 * corrected them at HM10b0), mocked up from my reading of the panels for the user's corrections before any shell, as b4a's. */
/* a solid of eight corners (p[0..3] its foot, p[4..7] its top, each quad in the same turn) */
static void si_hexa(Pm *pm, int part, const float p[8][3]) {
    float c[3] = { 0, 0, 0 };
    for (int i = 0; i < 8; ++i) for (int k = 0; k < 3; ++k) c[k] += p[i][k] / 8.0f;
    static const int F[6][4] = { { 0, 1, 2, 3 }, { 4, 5, 6, 7 }, { 0, 1, 5, 4 }, { 1, 2, 6, 5 }, { 2, 3, 7, 6 }, { 3, 0, 4, 7 } };
    si(pm, part);
    for (int f = 0; f < 6; ++f) {
        float q[4][3];
        for (int i = 0; i < 4; ++i) for (int k = 0; k < 3; ++k) q[i][k] = p[F[f][i]][k];
        si_face(pm, q, 4, c);
    }
    si_end(pm);
}
/* a ring's segments about (cx, cz) from angle a0 to a1 (0 east, pi/2 south to the street), radii r0..r1, y0..y1 */
static void cr_arc(Pm *pm, int part, float cx, float cz, float r0, float r1, float a0, float a1, float y0, float y1, int n) {
    for (int i = 0; i < n; ++i) {
        const float a = a0 + (a1 - a0) * (float)i / (float)n, b = a0 + (a1 - a0) * (float)(i + 1) / (float)n;
        const float ca = cosf(a), sa = sinf(a), cb = cosf(b), sb = sinf(b);
        const float p[8][3] = { { cx + r0 * ca, y0, cz + r0 * sa }, { cx + r1 * ca, y0, cz + r1 * sa }, { cx + r1 * cb, y0, cz + r1 * sb }, { cx + r0 * cb, y0, cz + r0 * sb },
                                { cx + r0 * ca, y1, cz + r0 * sa }, { cx + r1 * ca, y1, cz + r1 * sa }, { cx + r1 * cb, y1, cz + r1 * sb }, { cx + r0 * cb, y1, cz + r0 * sb } };
        si_hexa(pm, part, p);
    }
}
/* a slab in the front's plane leaning: its foot xl0..xr0 at y0, its top xl1..xr1 at y1, z0..z1 */
static void cr_lean(Pm *pm, int part, float xl0, float xr0, float xl1, float xr1, float y0, float y1, float z0, float z1) {
    const float g[4][2] = { { xl0, y0 }, { xr0, y0 }, { xr1, y1 }, { xl1, y1 } };
    si(pm, part); pm_extrude(pm, g, 4, z0, z1); si_end(pm);
}
/* the craftsman's pier (rubble to the deck's parapet) and its tapered column up to y1 */
static void cr_pier(Pm *pm, float x, float z, float y1) {
    const float ptop = CR_PL + 0.95f;
    si_box(pm, SI_DARK, x - 0.38f, 0.0f, z - 0.38f, x + 0.38f, ptop, z + 0.38f);
    put(pm, PMK_H_COLUMN_TAPER, x, ptop, z, 1.0f, (y1 - ptop) / HK_TCOL_H);
}
/* the steps from the street up to the veranda's front between sa and sb, their cheeks (part, h over the deck), the
 * retaining wall at the street with its gap (to xr: its east end) */
static void cr_steps(Pm *pm, float sa, float sb, int part, float h, float xr) {
    const float pz = CR_PZ;
    for (int k = 0; k < 5; ++k) si_box(pm, SI_DARK, sa, 0.0f, pz + 0.3f, sb, CR_PL - 0.18f * (float)k, pz + 0.3f + 0.36f * (float)(k + 1));
    for (int s = 0; s < 2; ++s) { const float x = s ? sb : sa - 0.3f; si_box(pm, part, x, 0.0f, pz + 0.3f, x + 0.3f, CR_PL + h, pz + 2.2f); }
    si_box(pm, SI_DARK, -1.0f, 0.0f, 6.0f, sa - 0.3f, 0.75f, 6.35f);
    si_box(pm, SI_DARK, sb + 0.3f, 0.0f, 6.0f, xr, 0.75f, 6.35f);
}
/* a front gable's two slopes from its apex (cx, apex) out to x0 - ov and x1 + ov, z from zb back to the verge zf */
static void cr_slopes(Pm *pm, float cx, float apex, float half, float pitch, float ov, float zb, float zf, int west, int east) {
    const float a = pitch * PI_F / 180.0f, run = (half + ov) / cosf(a);
    si(pm, SI_DARK);
    for (int s = 0; s < 2; ++s) {
        if ((s == 0 && !west) || (s == 1 && !east)) continue;
        pm_push(pm); pm_translate(pm, cx, apex + 0.05f, 0.0f); pm_rotate_z(pm, s ? -a : a);
        if (s) pm_box(pm, 0.0f, 0.0f, zb, run, 0.15f, zf); else pm_box(pm, -run, 0.0f, zb, 0.0f, 0.15f, zf);
        pm_pop(pm);
    }
    si_end(pm);
}
/* the gable's ribbon of three lights and the stick truss over them (the house as built's) */
static void cr_gable_dress(Pm *pm, float cx, float E, float half, float pitch) {
    const float tp = tanf(pitch * PI_F / 180.0f);
    for (int k = 0; k < 3; ++k) {
        const float x = cx - 1.1f + 1.1f * (float)k, y = E + 0.3f;
        pm_mat(pm, PMAT_HGLASS); pm_box(pm, x - 0.5f, y, -0.01f, x + 0.5f, y + 1.4f, 0.004f);
        HkWindow w = { HK_FRAME_GRID, k == 1 ? HK_SILL_TIMBER : HK_SILL_NONE, HK_HEAD_NONE, 0, 0, 1.0f, 1.4f, 0.0f, 0, 0.0f, 0.0f };
        pm_push(pm); pm_translate(pm, x, y, 0.0f); hk_window(pm, &w); pm_pop(pm);
    }
    const float yb = E + 1.85f, h = half - 1.85f / tp;
    pm_push(pm); pm_translate(pm, cx, yb, 0.0f); hk_gable_truss(pm, h, pitch); pm_pop(pm);
}
/* knee braces under an eave along x at y (z: the wall's face), out ov; or along z on a wall at x facing +x (east) or -x */
static void cr_brace(Pm *pm, float x, float y, float z, float ov, float ay) {
    pm_push(pm); pm_translate(pm, x, y, z); pm_rotate_y(pm, ay); pm_scale(pm, 1.0f, 1.0f, ov / 0.75f); pm_place(pm, PMK_H_KNEE_BRACE); pm_pop(pm);
}
/* ...a small one: the brace drop deep (the module's 0.75 m scaled) */
static void cr_brace_s(Pm *pm, float x, float y, float z, float ov, float ay, float drop) {
    pm_push(pm); pm_translate(pm, x, y, z); pm_rotate_y(pm, ay); pm_scale(pm, 1.0f, drop / 0.75f, ov / 0.75f); pm_place(pm, PMK_H_KNEE_BRACE); pm_pop(pm);
}

/* Design 3, the cantilevered section (panel 3). My reading from the panel's camera (32 degrees right of the front, the eye
 * low): the front gable kept whole (its apex over the front's middle, as the panel draws it); the main's east third rebuilt
 * from the front wall 5.5 m back as a flat-roofed precast block rising through the roof's east slope, its roof 0.4 m under
 * the apex on a slab overhanging the side and back on braces; the block's front a loggia 0.6 m deep behind a breeze X
 * lattice running from its corner pier to the raked wall: a slab in the front's plane leaning west 10 degrees, its foot
 * 1.3 m wide (1 m out past the east wall, on a rubble plinth), its top the block's corner. The section: a precast slab
 * 0.8 m deep over the veranda from past the west wall to the block, a fascia round its front and west end, downlights in
 * its soffit; carried at its east end by the strut, a fin the veranda's depth leaning west 20 degrees from the deck right
 * of the steps; the first two piers kept under it, the third (the strut's place) and fourth (the block's) gone; the door
 * 0.6 m west, its steps between precast cheeks; [K] tilted solar and two steel tanks on the block's roof. */
static void vig_craftsman3(Pm *pm) {
    const float W = CR_W, E = CR_PL + 3.0f, pitch = 30.0f, tp = tanf(pitch * PI_F / 180.0f), ov = 0.8f, cx = 0.5f * W;
    const float apex = E + cx * tp;
    const float dxd = 5.4f, bx = 6.7f, bz = -5.5f, lz = -0.6f, btop = apex - 0.4f, slab = 0.3f;
    const float sy0 = CR_PL + 2.4f, sy1 = sy0 + 0.8f, sx0 = -0.4f, sz1 = CR_PZ + 0.3f;
    /* ---- the house as built west of the block: the basement, the ground storey's front, the gable clipped at the block,
     * the west slope whole and the east slope's front part to the block ---- */
    si_box(pm, SI_DARK, 0.0f, 0.0f, -CR_D, W, CR_PL, 0.0f);
    {
        const float o[2][4] = { { dxd - 0.45f, CR_PL, dxd + 0.45f, CR_PL + 2.05f }, { 1.2f, CR_PL + 0.8f, 3.6f, CR_PL + 2.2f } };
        si_wall(pm, SI_SIDING, 0.0f, CR_PL, bx, E - CR_PL, 0.25f, o, 2, 0.1f);
        pm_push(pm); pm_translate(pm, dxd, CR_PL, 0.0f); hk_door(pm, HK_DOOR_CRAFT, HK_CASE_NONE, 0.9f, 2.05f, 0.1f); pm_pop(pm);
        for (int k = 0; k < 3; ++k) cr_win(pm, 1.6f + 0.8f * (float)k, CR_PL + 0.8f, 0.0f, 0.8f, 1.4f, 0.0f);
        const float g[4][2] = { { 0.0f, E }, { bx, E }, { bx, E + (W - bx) * tp }, { cx, apex } };
        si(pm, SI_SIDING); pm_extrude(pm, g, 4, -0.25f, 0.0f); si_end(pm);
        cr_gable_dress(pm, cx, E, cx, pitch);
        si_box(pm, SI_SIDING, 0.0f, CR_PL, -CR_D, 0.25f, E, 0.0f);
        si_box(pm, SI_SIDING, W - 0.25f, CR_PL, -CR_D, W, E, bz);
        cr_slopes(pm, cx, apex, cx, pitch, ov, -CR_D - ov, ov, 1, 0);
        cr_slopes(pm, cx, apex, cx, pitch, ov, -CR_D - ov, bz, 0, 1);
        cr_slopes(pm, cx, apex, bx - cx - ov, pitch, ov, bz, ov, 0, 1);
        for (int s = 0; s < 2; ++s) cr_brace(pm, s ? 3.4f : 0.45f, E + (s ? 1.6f : 0.25f) * tp + 0.05f, 0.0f, ov, 0.0f);
    }
    /* ---- the block: its side and back walls, the loggia's back wall behind the lattice, the corner pier, bands, roof ---- */
    {
        const float so[3][4] = { { 1.0f, CR_PL + 0.8f, 2.1f, CR_PL + 2.2f }, { 3.4f, CR_PL + 0.8f, 4.5f, CR_PL + 2.2f }, { 1.6f, E + 0.6f, 3.4f, E + 1.6f } };
        si_wall_x(pm, SI_RENDER, W, 0.0f, CR_PL, -bz, btop - CR_PL, so, 3);
        for (int k = 0; k < 2; ++k) cr_win(pm, W, so[k][1], -0.5f * (so[k][0] + so[k][2]), 1.1f, 1.4f, C3_HP);
        si_box(pm, SI_RENDER, bx, CR_PL, bz, W, btop, bz + 0.25f);
        si_box(pm, SI_RENDER, bx, E, bz, bx + 0.25f, btop, lz);
        const float lo[2][4] = { { 8.0f, CR_PL + 0.8f, 9.3f, CR_PL + 2.2f }, { 8.0f, E + 0.5f, 9.3f, E + 1.9f } };
        pm_push(pm); pm_translate(pm, 0.0f, 0.0f, lz); si_wall(pm, SI_RENDER, bx, CR_PL, W - bx, btop - CR_PL, 0.25f, lo, 2, 0.1f); pm_pop(pm);
        pm_mat(pm, PMAT_HLAMP); pm->part = 0;
        for (int k = 0; k < 2; ++k) pm_box(pm, lo[k][0], lo[k][1], lz - 0.12f, lo[k][2], lo[k][3], lz - 0.1f);
        si_box(pm, SI_RENDER, bx, CR_PL, lz, bx + 0.35f, btop, 0.15f);              /* the corner pier */
        si_box(pm, SI_RENDER, bx, btop - 0.4f, lz, W, btop, 0.15f);                 /* the top band */
        si_box(pm, SI_RENDER, bx + 0.35f, CR_PL, lz, W, CR_PL + 0.3f, 0.15f);       /* the sill */
        si_box(pm, SI_RENDER, bx - 0.1f, btop, bz - 0.7f, W + 0.7f, btop + slab, 0.15f);
        for (int k = 0; k < 3; ++k) cr_brace(pm, W, btop - 0.02f, -1.2f - 1.7f * (float)k, 0.7f, 0.5f * PI_F);
        /* the lattice between the pier and the raked wall's inner face, row by row (its panels into the fin) */
        const float y0 = CR_PL + 0.3f, y1 = btop - 0.4f, rl0 = 9.7f, rl1 = 8.7f, rr0 = 11.0f, rr1 = W;   /* the raked wall's edges, foot and top */
        const int ny = (int)floorf((y1 - y0) / HR_BREEZE_TW + 0.5f);
        const float rh = (y1 - y0) / (float)ny;
        for (int j = 0; j < ny; ++j) {
            const float ya = y0 + rh * (float)j, xr = rl0 + (rl1 - rl0) * (ya - CR_PL) / (btop - CR_PL) + 0.15f;
            pm_push(pm); pm_translate(pm, bx + 0.35f, ya, 0.0f); hr_breeze_x(pm, xr - bx - 0.35f, rh); pm_pop(pm);
        }
        /* the raked wall: a slab in the front's plane leaning west, wide at its foot (on a rubble plinth, out past the east
         * wall), its top the block's corner under the roof slab */
        si_box(pm, SI_DARK, rl0 - 0.1f, 0.0f, -0.3f, rr0 + 0.1f, CR_PL, 0.45f);
        cr_lean(pm, SI_RENDER, rl0, rr0, rl1, rr1, CR_PL, btop, -0.2f, 0.35f);
    }
    /* ---- the veranda west of the strut: its deck, the first two piers and their parapet, the section over it, the strut ---- */
    {
        si_box(pm, SI_DARK, 0.0f, 0.0f, 0.0f, 7.4f, CR_PL, sz1);
        for (int k = 0; k < 2; ++k) cr_pier(pm, CR_PX[k], CR_PZ, sy0);
        si_box(pm, SI_DARK, CR_PX[0] + 0.38f, CR_PL, CR_PZ - 0.15f, CR_PX[1] - 0.38f, CR_PL + 0.8f, CR_PZ + 0.15f);
        si_box(pm, SI_RENDER, sx0, sy0, sz1 - 0.3f, bx + 0.35f, sy1, sz1);    /* the fascia */
        si_box(pm, SI_RENDER, sx0, sy0, 0.0f, sx0 + 0.3f, sy1, sz1 - 0.3f);    /* its west end */
        si_box(pm, SI_RENDER, sx0 + 0.3f, sy1 - 0.3f, 0.0f, bx, sy1, sz1 - 0.3f);   /* the slab */
        for (int k = 0; k < 3; ++k) put_y(pm, PMK_R_DOWNLIGHT, 1.2f + 2.2f * (float)k, sy1 - 0.3f, 1.4f, 0.0f);
        /* the strut: a fin the veranda's depth leaning west from its foot right of the steps up under the section's end, its
         * back edge against the block's pier */
        {   const float x0 = 7.15f, x1 = 7.65f, dx = -0.85f, y1 = sy0 + 0.05f, zf = CR_PZ + 0.15f;
            const float p[8][3] = { { x0, CR_PL, 0.0f }, { x1, CR_PL, 0.0f }, { x1, CR_PL, zf }, { x0, CR_PL, zf },
                                    { x0 + dx, y1, 0.0f }, { x1 + dx, y1, 0.0f }, { x1 + dx, y1, zf }, { x0 + dx, y1, zf } };
            si_box(pm, SI_DARK, 7.4f, 0.0f, 0.0f, x1 + 0.05f, CR_PL, sz1);
            si_hexa(pm, SI_RENDER, p); }
        put(pm, PMK_R_LANTERN, dxd - 0.85f, CR_PL + 1.8f, 0.0f, 1.0f, 1.0f);
    }
    cr_steps(pm, dxd - 1.05f, dxd + 0.95f, SI_RENDER, 0.4f, W + 1.5f);
    /* ---- [K] on the block's roof: two steel tanks at the back, solar panels tilted on a frame, a vent ---- */
    {
        const float rt = btop + slab;
        pm_push(pm); pm_translate(pm, 8.3f, rt, -4.4f); hr_tank(pm, 1, 1.0f, 0.0f); pm_pop(pm);
        pm_push(pm); pm_translate(pm, 9.4f, rt, -4.7f); hr_tank(pm, 1, 1.15f, 0.0f); pm_pop(pm);
        pm_push(pm); pm_translate(pm, 8.3f, rt + 0.3f, -1.4f); pm_rotate_x(pm, -0.45f); pm_rotate_y(pm, 0.0f); hr_solar_flush(pm, 2, 1); pm_pop(pm);
        put_y(pm, PMK_R_AERIAL_YAGI, 7.6f, rt, -3.4f, 0.3f);
    }
}

/* a band of glazing in a wall's own frame (the wall the xy plane at z 0, outside +z): x g0..g1, from a sill at wy0 to wy1,
 * the sill stepping up to ypk at xpk (slope k each side, the line of a roof that meets the wall there, 0.15-0.2 m clear)
 * and the wall under it following; nm bays of mullions, a transom at tr where the glass reaches under it */
static void cr_peak_band(Pm *pm, float g0, float g1, float wy0, float wy1, float xpk, float ypk, float k, int nm, float tr) {
    float xs[16];
    int n = 0;
    xs[n++] = g0;
    const float top = wy1 - 0.25f, d = (ypk - wy0) / k, e = (ypk - top) / k;
    const float cut[5] = { xpk - d, xpk, xpk + d, xpk - e, xpk + e };
    for (int i = 1; i < nm; ++i) xs[n++] = g0 + (g1 - g0) * (float)i / (float)nm;
    for (int i = 0; i < (ypk > top ? 5 : 3); ++i) if (cut[i] > g0 + 0.01f && cut[i] < g1 - 0.01f) xs[n++] = cut[i];
    xs[n++] = g1;
    for (int i = 1; i < n; ++i) for (int j = i; j > 0 && xs[j] < xs[j - 1]; --j) { const float t = xs[j]; xs[j] = xs[j - 1]; xs[j - 1] = t; }
#define SILL(x) fmaxf(wy0, ypk - fabsf((x) - xpk) * k)
    for (int i = 0; i + 1 < n; ++i) {
        const float xa = xs[i], xb = xs[i + 1], sa = SILL(xa), sb = SILL(xb);
        if (xb - xa < 0.005f) continue;
        if (SILL(0.5f * (xa + xb)) > top - 0.005f) {   /* the sill too near the head: wall to the head */
            const float w[2][2] = { { xa, wy0 - 0.01f }, { xb, wy1 } };
            si(pm, SI_SIDING); pm_box(pm, w[0][0], w[0][1], -0.2f, w[1][0], w[1][1], 0.0f); si_end(pm);
            continue;
        }
        if (sa > wy0 + 0.005f || sb > wy0 + 0.005f) {
            const float w[4][2] = { { xa, wy0 - 0.01f }, { xb, wy0 - 0.01f }, { xb, sb }, { xa, sa } };
            si(pm, SI_SIDING); pm_extrude(pm, w, 4, -0.2f, 0.0f); si_end(pm);
        }
        const float g[4][2] = { { xa, sa }, { xb, sb }, { xb, wy1 }, { xa, wy1 } };
        pm_mat(pm, PMAT_HGLASS); pm->part = 0; pm_extrude(pm, g, 4, -0.05f, -0.03f);
        pm_mat(pm, PMAT_HIRON);
        const float s0[3] = { xa, sa + 0.035f, 0.0f }, s1[3] = { xb, sb + 0.035f, 0.0f };
        pm_beam(pm, s0, s1, 0.07f, 0.07f, 0.0f, NULL);
        if (sa < tr - 0.1f && sb < tr - 0.1f) pm_box(pm, xa, tr - 0.035f, -0.07f, xb, tr + 0.035f, 0.02f);
    }
    pm_mat(pm, PMAT_HIRON);
    for (int i = 0; i <= nm; ++i) {
        const float x = g0 + (g1 - g0) * (float)i / (float)nm, xa = fminf(fmaxf(x - 0.035f, g0), g1 - 0.07f);
        if (SILL(x) < top) pm_box(pm, xa, SILL(x), -0.07f, xa + 0.07f, wy1, 0.02f);
    }
    pm_box(pm, g0, wy1 - 0.07f, -0.07f, g1, wy1, 0.02f);
#undef SILL
}

/* Design 4, the beam, the glazed gable, the dormer and the attic room (panel 4; round 2, the user's corrections: the room
 * sits on the roof inside its outline, the main roof running on round it and behind it to the back wall; the side gable
 * higher than the front, the room butting up to it at its peak, the room a little lower; no roof terrace: the "rail" is
 * pipework round a chimney stack, which carries the tanks). My reading: the front gable kept whole, its upper part glazed
 * between the rakes over the beam; the main roof whole to the back; the attic room a box 5.6 m across and 5.2 m deep
 * astride the ridge 1.4 m behind the front wall, rising out of both slopes (2.2 m from the foot of its side walls to its
 * roof), glazed on the front and sides from a sill 0.85 m over that foot, the sill stepping up over the roofs that meet its
 * walls (the main ridge at the front, the dormer's on the east), not at the back; its flat roof as thin as the gables', its
 * top in line with the dormer's ridge, on a deep eave on small brackets; a wall dormer on the east, its face the east wall carried up 1.5 m past the eave into a gable 4.4 m long, its
 * ridge 0.6 m over the front gable's apex and level with the room's roof, running back into it; a chimney stack on the east slope
 * behind the room, two tanks on it and their pipes round it down to the roof. The veranda: a precast beam 0.6 m deep
 * across its front, round its east end (the corner pier 0.45 m out past the east wall) and back along the east side 3.6 m
 * past the front wall as a canopy over the side's windows, solar panels on a rack on it; the middle piers gone; its east
 * part boxed in by timber louvres on three sides (a room, its door in its west side); the steps and garden walls kept. */
static void vig_craftsman4(Pm *pm) {
    const float W = CR_W, E = CR_PL + 3.0f, pitch = 30.0f, tp = tanf(pitch * PI_F / 180.0f), ov = 0.8f, cx = 0.5f * W;
    const float apex = E + cx * tp;
    const float by0 = CR_PL + 2.6f, by1 = by0 + 0.6f, pz = CR_PZ, xp = W + 0.45f;   /* the beam; the corner pier's x */
    const float ax0 = 2.2f, ax1 = 7.8f, az0 = -1.4f, az1 = -6.6f, fl = E + ax0 * tp;   /* the attic room (fl: where its side
                                     * walls leave the roof) */
    const float d0 = -0.8f, d1 = -5.2f, dE = E + 1.5f, dR = fl + 2.23f;   /* the dormer: its z, eave, ridge (over the front's
                                     * apex, running into the room's roof) */
    const float slab = 0.15f, ue = dR + 0.14f - slab;   /* the room's roof as thick as the gables', its top in line with the
                                     * dormer's ridge; ue its underside */
    const float dhalf = 0.5f * (d0 - d1), dzc = 0.5f * (d0 + d1), dk = (dR - dE) / dhalf;
    si_box(pm, SI_DARK, 0.0f, 0.0f, -CR_D, W, CR_PL, 0.0f);
    cr_ground(pm, SI_SIDING, E);
    si_box(pm, SI_SIDING, 0.0f, CR_PL, -CR_D, 0.25f, E, 0.0f);
    {   const float so[2][4] = { { 0.6f, CR_PL + 0.8f, 1.7f, CR_PL + 2.2f }, { 2.4f, CR_PL + 0.8f, 3.5f, CR_PL + 2.2f } };
        si_wall_x(pm, SI_SIDING, W, 0.0f, CR_PL, CR_D, E - CR_PL, so, 2);
        for (int k = 0; k < 2; ++k) cr_win(pm, W, so[k][1], -0.5f * (so[k][0] + so[k][2]), 1.1f, 1.4f, C3_HP); }
    /* ---- the front gable: its wall, its glazed band between the rakes (mullions, a transom), the truss over ---- */
    {
        si_gable(pm, SI_SIDING, 0.0f, W, E, apex - E, 0.25f);
        const float ga = by1 + 0.05f, gb = E + 2.05f, in = 0.3f, xa = (ga - E) / tp + in, xb = (gb - E) / tp + in;
        const float g[4][2] = { { xa, ga }, { W - xa, ga }, { W - xb, gb }, { xb, gb } };
        pm_mat(pm, PMAT_HGLASS); pm->part = 0; pm_extrude(pm, g, 4, 0.0f, 0.012f);
        pm_mat(pm, PMAT_HIRON);
        for (int k = 0; k <= 6; ++k) {
            const float x = xa + (W - 2.0f * xa) * (float)k / 6.0f, top = fminf(gb, E + (fminf(x, W - x) - in) * tp);
            pm_box(pm, x - 0.04f, ga, 0.012f, x + 0.04f, top, 0.05f);
        }
        pm_box(pm, xa, ga, 0.012f, W - xa, ga + 0.08f, 0.05f);
        { const float y = ga + 0.8f, x0 = (y - E) / tp + in; pm_box(pm, x0, y - 0.04f, 0.012f, W - x0, y + 0.04f, 0.05f); }
        pm_box(pm, xb, gb - 0.08f, 0.012f, W - xb, gb, 0.05f);
        const float yb = gb + 0.15f, h = cx - (yb - E) / tp;
        pm_push(pm); pm_translate(pm, cx, yb, 0.0f); hk_gable_truss(pm, h, pitch); pm_pop(pm);
        for (int s = 0; s < 2; ++s) cr_brace(pm, s ? W - 0.45f : 0.45f, E + 0.45f * tp + 0.05f, 0.0f, ov, 0.0f);
        /* the main roof whole, front to back; its east eave broken by the dormer */
        cr_slopes(pm, cx, apex, cx, pitch, ov, -CR_D - ov, ov, 1, 0);
        cr_slopes(pm, cx, apex, cx, pitch, ov, d0, ov, 0, 1);
        cr_slopes(pm, cx, apex, cx, pitch, ov, -CR_D - ov, d1, 0, 1);
        cr_slopes(pm, cx, apex, cx, pitch, 0.0f, d1, d0, 0, 1);
        pm_push(pm); pm_translate(pm, 0.0f, 0.0f, -CR_D + 0.25f); si_gable(pm, SI_SIDING, 0.0f, W, E, apex - E, 0.25f); pm_pop(pm);
    }
    /* ---- the wall dormer on the east: its face (the east wall carried up, a window in it), its gable and truss, its cheeks
     * off the main slope, its roof from the gable back into the room's east wall ---- */
    {
        const float da = atanf(dk), xv = W - (dE - E) / tp, dov = 0.45f;
        const float o[1][4] = { { dhalf - 0.8f, E + 0.2f, dhalf + 0.8f, dE - 0.1f } };
        si_wall_x(pm, SI_SIDING, W, d0, E, d0 - d1, dE - E, o, 1);
        cr_win(pm, W, o[0][1], dzc, 1.6f, o[0][3] - o[0][1], C3_HP);
        {   const float tri[3][2] = { { -d0, dE }, { -d1, dE }, { -dzc, dR } };
            pm_push(pm); pm_translate(pm, W, 0.0f, 0.0f); pm_rotate_y(pm, C3_HP); si(pm, SI_SIDING); pm_extrude(pm, tri, 3, -0.25f, 0.0f); si_end(pm); pm_pop(pm); }
        pm_push(pm); pm_translate(pm, W + 0.05f, dE + 0.12f, dzc); pm_rotate_y(pm, C3_HP); hk_gable_truss(pm, dhalf - 0.35f, da * 180.0f / PI_F); pm_pop(pm);
        for (int s = 0; s < 2; ++s) {
            const float z = s ? d1 : d0, ch[3][2] = { { xv, dE }, { W, dE }, { W, E } };
            si(pm, SI_SIDING); pm_extrude(pm, ch, 3, s ? z : z - 0.2f, s ? z + 0.2f : z); si_end(pm);
        }
        {   /* its roof: two slabs whose top faces meet in a sharp ridge exactly at the room's roof's top (in a frame whose
             * local x runs back along -z from the dormer's middle, local z along +x), from x 7 (inside the room) to the barge */
            const float top = dR + 0.14f, h = dhalf + dov, tv = 0.12f / cosf(da), lo = top - h * dk;
            const float ex[3] = { 0.0f, 0.0f, -1.0f }, ey[3] = { 0.0f, 1.0f, 0.0f }, ez[3] = { 1.0f, 0.0f, 0.0f }, org[3] = { 0.0f, 0.0f, dzc };
            const float qf[4][2] = { { -h, lo - tv }, { 0.0f, top - tv }, { 0.0f, top }, { -h, lo } };
            const float qb[4][2] = { { 0.0f, top - tv }, { h, lo - tv }, { h, lo }, { 0.0f, top } };
            pm_push(pm); pm_frame(pm, org, ex, ey, ez);
            si(pm, SI_DARK); pm_extrude(pm, qf, 4, 7.0f, W + 0.6f); pm_extrude(pm, qb, 4, 7.0f, W + 0.6f); si_end(pm);
            pm_pop(pm);
        }
        for (int s = 0; s < 2; ++s) cr_brace(pm, W, dE - 0.05f, s ? d1 + 0.3f : d0 - 0.3f, 0.55f, 0.5f * PI_F);
    }
    /* ---- the attic room astride the ridge: its walls out of the slopes, its glazing (the front's and east's sills stepping
     * up over the roofs that meet them), its flat roof on a deep eave and knee braces ---- */
    {
        const float wy0 = fl + 0.85f, wy1 = ue - 0.22f, t = 0.2f, tr = wy1 - 0.35f, eo = 0.9f;
        si_box(pm, SI_SIDING, ax0, E, az0 - t, ax1, wy0, az0);                    /* the front: under the band, over it */
        si_box(pm, SI_SIDING, ax0, wy1, az0 - t, ax1, ue, az0);
        si_box(pm, SI_SIDING, ax1 - t, E, az1, ax1, wy0, az0);                    /* the sides */
        si_box(pm, SI_SIDING, ax1 - t, wy1, az1, ax1, ue, az0);
        si_box(pm, SI_SIDING, ax0, E, az1, ax0 + t, wy0, az0);
        si_box(pm, SI_SIDING, ax0, wy1, az1, ax0 + t, ue, az0);
        si_box(pm, SI_SIDING, ax0, E, az1, ax1, ue, az1 + t);                     /* the back, solid */
        for (int s = 0; s < 2; ++s) { const float x = s ? ax1 - 0.18f : ax0; si_box(pm, SI_SIDING, x, wy0, az0 - 0.18f, x + 0.18f, wy1, az0 + 0.02f);
                                      si_box(pm, SI_SIDING, x, wy0, az1 + t, x + 0.18f, wy1, az1 + 0.4f); }
        pm_push(pm); pm_translate(pm, 0.0f, 0.0f, az0); cr_peak_band(pm, ax0 + 0.18f, ax1 - 0.18f, wy0, wy1, cx, apex + 0.2f, tp, 4, tr); pm_pop(pm);
        const float L = az0 - az1 - 0.58f;
        pm_push(pm); pm_translate(pm, ax1, 0.0f, az0 - 0.18f); pm_rotate_y(pm, C3_HP);
        cr_peak_band(pm, 0.0f, L, wy0, wy1, az0 - 0.18f - dzc, dR + 0.15f, dk, 4, tr); pm_pop(pm);
        pm_push(pm); pm_translate(pm, ax0, 0.0f, az1 + 0.4f); pm_rotate_y(pm, -C3_HP); cb_glazing(pm, 0.0f, L, wy0, wy1, 4, &tr, 1, 0.07f, PMAT_HGLASS); pm_pop(pm);
        si_box(pm, SI_DARK, ax0 - eo, ue, az1 - eo, ax1 + eo, ue + slab, az0 + eo);
        si_box(pm, SI_SIDING, ax0 - eo, ue - 0.02f, az0 + eo - 0.06f, ax1 + eo, ue + slab, az0 + eo);
        /* small brackets under the eave (0.3 m deep, a little less than a pane), the front's six, the sides' four (on the
         * east only behind the dormer) */
        for (int k = 0; k < 6; ++k) cr_brace_s(pm, ax0 + 0.3f + (ax1 - ax0 - 0.6f) * (float)k / 5.0f, ue - 0.01f, az0, 0.5f, 0.0f, 0.3f);
        for (int k = 0; k < 4; ++k) { const float z = az0 - 0.4f - (az0 - az1 - 0.8f) * (float)k / 3.0f;
            if (z < d1 - 0.3f) cr_brace_s(pm, ax1, ue - 0.01f, z, 0.5f, 0.5f * PI_F, 0.3f);
            cr_brace_s(pm, ax0, ue - 0.01f, z, 0.5f, -0.5f * PI_F, 0.3f); }
        put_y(pm, PMK_R_AERIAL_YAGI, ax0 - 0.2f, ue + slab, az0 + 0.3f, 0.3f);
    }
    /* ---- the chimney stack on the east slope behind the room: two tanks on it, their pipes out over the slope and down to
     * the roof, one down the stack's back ---- */
    {
        const float sx0 = 6.7f, sx1 = 8.1f, sz0 = -9.0f, sz1 = -7.7f, st = ue + 0.6f;
        si_box(pm, SI_RENDER, sx0, E, sz0, sx1, st, sz1);
        si_box(pm, SI_RENDER, sx0 - 0.08f, st - 0.15f, sz0 - 0.08f, sx1 + 0.08f, st, sz1 + 0.08f);
        pm_push(pm); pm_translate(pm, 7.05f, st, -8.35f); hr_tank(pm, 1, 0.8f, 0.0f); pm_pop(pm);
        pm_push(pm); pm_translate(pm, 7.8f, st, -8.4f); hr_tank(pm, 1, 0.85f, 0.0f); pm_pop(pm);
        const float roofy[2] = { E + (W - 8.9f) * tp, E + (W - 9.4f) * tp };
        const float a[4][3] = { { 7.8f, st + 0.35f, -7.95f }, { 8.9f, st + 0.35f, -7.95f }, { 8.9f, roofy[0] + 0.25f, -7.95f }, { 8.9f, roofy[0] + 0.25f, -7.2f } };
        const float b[4][3] = { { 7.9f, st + 0.6f, -8.75f }, { 9.4f, st + 0.6f, -8.75f }, { 9.4f, roofy[1] + 0.2f, -8.75f }, { 9.4f, roofy[1] + 0.2f, -9.6f } };
        const float c[3][3] = { { 7.1f, st + 0.3f, -9.15f }, { 7.1f, E + (W - 7.1f) * tp + 0.1f, -9.15f }, { 7.1f, E + (W - 7.1f) * tp + 0.1f, -9.8f } };
        pipe3(pm, 0.09f, a, 4); pipe3(pm, 0.07f, b, 4); pipe3(pm, 0.07f, c, 3);
        const float up[3] = { 0, 1, 0 }, f0[3] = { 8.9f, 0.5f * (st + roofy[0]), -7.95f }, f1[3] = { 9.4f, 0.5f * (st + roofy[1]), -8.75f };
        hr_pipe_piece(pm, PMK_R_FLANGE, 0.09f, f0, up); hr_pipe_piece(pm, PMK_R_FLANGE, 0.07f, f1, up);
    }
    /* ---- the veranda: its deck out to the corner pier, the end piers, the beam across and round the east end and back along
     * the side as a canopy (its slab, a rack of solar panels on it, a brace at its end), the porch's slab; the boxed room ---- */
    {
        si_box(pm, SI_DARK, 0.0f, 0.0f, 0.0f, xp + 0.4f, CR_PL, pz + 0.3f);
        cr_pier(pm, CR_PX[0], pz, by0);
        cr_pier(pm, xp, pz, by0);
        si_box(pm, SI_DARK, CR_PX[0] + 0.38f, CR_PL, pz - 0.15f, CR_PX[1] + 0.1f, CR_PL + 0.8f, pz + 0.15f);
        const float bz = -3.6f, bx0 = W + 0.55f, bx1 = W + 0.95f;
        si_box(pm, SI_RENDER, -0.3f, by0, pz - 0.2f, bx1, by1, pz + 0.25f);            /* across */
        si_box(pm, SI_RENDER, bx0, by0, bz, bx1, by1, pz - 0.2f);                       /* round the end and back */
        si_box(pm, SI_RENDER, -0.3f, by1 - 0.2f, 0.0f, bx0, by1, pz - 0.2f);            /* the porch's slab */
        si_box(pm, SI_RENDER, W, by1 - 0.2f, bz, bx0, by1, 0.0f);                       /* the canopy's slab */
        cr_brace(pm, W, by0 - 0.02f, bz + 0.25f, 0.9f, 0.5f * PI_F);
        for (int k = 0; k < 3; ++k) put_y(pm, PMK_R_DOWNLIGHT, 1.6f + 2.0f * (float)k, by1 - 0.2f, 1.4f, 0.0f);
        for (int k = 0; k < 2; ++k) put_y(pm, PMK_R_DOWNLIGHT, W + 0.45f, by1 - 0.2f, -0.8f - 1.8f * (float)k, 0.0f);
        /* the solar rack: two galvanised rails along the canopy on legs bolted to its slab (the high one by the wall, the low
         * one over the beam), the panels on the rails tilted 15 degrees out from the wall */
        {
            const float a = 15.0f * PI_F / 180.0f, ca = cosf(a), sa = sinf(a), xc = W + 0.485f, yo = by1 + 0.23f;
            const float z0 = 1.7f, z1 = -3.45f, rx[2] = { xc - 0.35f * ca, xc + 0.35f * ca }, ry[2] = { yo + 0.35f * sa, yo - 0.35f * sa };
            pm_mat(pm, PMAT_HGALV); pm->part = 0;
            for (int r = 0; r < 2; ++r) {
                pm_box(pm, rx[r] - 0.025f, ry[r] - 0.05f, z1, rx[r] + 0.025f, ry[r], z0);
                for (int k = 0; k < 4; ++k) {
                    const float z = z0 - 0.15f - (z0 - z1 - 0.3f) * (float)k / 3.0f;
                    pm_box(pm, rx[r] - 0.025f, by1, z - 0.025f, rx[r] + 0.025f, ry[r] - 0.05f, z + 0.025f);
                    pm_box(pm, rx[r] - 0.06f, by1, z - 0.06f, rx[r] + 0.06f, by1 + 0.01f, z + 0.06f);
                }
            }
            const float ex[3] = { ca, -sa, 0.0f }, ey[3] = { sa, ca, 0.0f }, ez[3] = { 0.0f, 0.0f, 1.0f };
            for (int k = 0; k < 3; ++k) {
                const float org[3] = { xc, yo, 0.8f - 1.67f * (float)k - 0.5f * HR_PANEL_L };
                pm_push(pm); pm_frame(pm, org, ex, ey, ez); hr_solar_flush(pm, 1, 1); pm_pop(pm);
            }
        }
        const float rx0 = 6.9f, rx1 = W - 0.05f, rz1 = 2.45f, ry0 = CR_PL + 0.85f, ry1 = by1 - 0.2f;
        pm_mat(pm, PMAT_HTIMBER); pm->part = 0;
        pm_box(pm, rx0, CR_PL, rz1 - 0.06f, rx1, ry0, rz1);
        pm_box(pm, rx1 - 0.06f, CR_PL, 0.0f, rx1, ry0, rz1);
        pm_box(pm, rx0, CR_PL, 1.25f, rx0 + 0.06f, ry0, rz1);
        for (int k = 0; k < 3; ++k) { pm_push(pm); pm_translate(pm, 0.0f, 0.0f, rz1); cr_louvre(pm, rx0 + (rx1 - rx0) * (float)k / 3.0f, rx0 + (rx1 - rx0) * (float)(k + 1) / 3.0f, ry0, ry1); pm_pop(pm); }
        for (int k = 0; k < 2; ++k) { pm_push(pm); pm_translate(pm, rx1, 0.0f, rz1 - 1.22f * (float)k); pm_rotate_y(pm, C3_HP); cr_louvre(pm, 0.0f, 1.22f, ry0, ry1); pm_pop(pm); }
        { pm_push(pm); pm_translate(pm, rx0, 0.0f, 0.0f); pm_rotate_y(pm, -C3_HP); cr_louvre(pm, -rz1, -1.25f, ry0, ry1); pm_pop(pm); }
        pm_push(pm); pm_translate(pm, rx0 - 0.02f, CR_PL, 0.65f); pm_rotate_y(pm, -C3_HP); hk_door(pm, HK_DOOR_CRAFT, HK_CASE_NONE, 0.9f, 2.05f, 0.0f); pm_pop(pm);
        pm_mat(pm, PMAT_HTIMBER); pm_box(pm, rx0, ry0, 1.15f, rx0 + 0.06f, ry1, 1.25f);
        put(pm, PMK_R_LANTERN, CR_DX - 0.85f, CR_PL + 1.8f, 0.0f, 1.0f, 1.0f);
    }
    cr_steps(pm, CR_PX[1] + 0.4f, CR_PX[2] - 0.4f, SI_DARK, 0.3f, W + 1.5f);
}

/* design 5's hip, x0..x1 by z0..z1 (dz > dx: a short ridge along z) at eave y, its front-east corner rounded into a cone about
 * (cx, cz) that runs into the front slope along x = cx and the east slope along z = cz (cx, cz: x1 - R, z1 - R) */
static float cr5_roof(Pm *pm, float x0, float x1, float z0, float z1, float y, float pitch, float cx, float cz) {
    const float t = tanf(pitch * PI_F / 180.0f), q = 0.5f * (x1 - x0), xc = 0.5f * (x0 + x1), h = q * t, R = x1 - cx;
    const float zf = z1 - q, zb = z0 + q, yk = y + R * t, c[3] = { xc, y + 0.3f * h, 0.5f * (z0 + z1) };
    si(pm, SI_DARK);
    float w[4][3] = { { x0, y, z0 }, { x0, y, z1 }, { xc, y + h, zf }, { xc, y + h, zb } }; si_face(pm, w, 4, c);
    float e[5][3] = { { x1, y, cz }, { x1, y, z0 }, { xc, y + h, zb }, { xc, y + h, zf }, { cx, yk, cz } }; si_face(pm, e, 5, c);
    float b[3][3] = { { x1, y, z0 }, { x0, y, z0 }, { xc, y + h, zb } }; si_face(pm, b, 3, c);
    float f[4][3] = { { x0, y, z1 }, { cx, y, z1 }, { cx, yk, cz }, { xc, y + h, zf } }; si_face(pm, f, 4, c);
    float u0[4][3] = { { x0, y, z0 }, { x1, y, z0 }, { x1, y, cz }, { x0, y, cz } }; si_face(pm, u0, 4, c);
    float u1[4][3] = { { x0, y, cz }, { cx, y, cz }, { cx, y, z1 }, { x0, y, z1 } }; si_face(pm, u1, 4, c);
    for (int i = 0; i < 8; ++i) {
        const float a = 0.5f * PI_F * (float)i / 8.0f, bb = 0.5f * PI_F * (float)(i + 1) / 8.0f;
        const float pa[3] = { cx + R * cosf(a), y, cz + R * sinf(a) }, pb[3] = { cx + R * cosf(bb), y, cz + R * sinf(bb) };
        float k[3][3] = { { cx, yk, cz }, { pa[0], y, pa[2] }, { pb[0], y, pb[2] } }; si_face(pm, k, 3, c);
        float s[3][3] = { { cx, y, cz }, { pa[0], y, pa[2] }, { pb[0], y, pb[2] } }; const float cs[3] = { cx, y + 1.0f, cz }; si_face(pm, s, 3, cs);
        float fa[4][3] = { { pa[0], y - 0.15f, pa[2] }, { pb[0], y - 0.15f, pb[2] }, { pb[0], y, pb[2] }, { pa[0], y, pa[2] } }; const float cf[3] = { cx, y, cz }; si_face(pm, fa, 4, cf);
    }
    si_end(pm);
    return y + h;
}
/* Design 5, the round bay (panel 5; round 2, the user's correction: the bay stands a little out past the side wall and
 * meets it just as its curve starts back). My reading: the house hipped (30 degrees), its front slope carried down over the
 * veranda to the porch's beam (the bungalow's roof over its porch), a shed dormer in it; the bay on the front's east corner
 * over both floors, round on a radius of 2.4 m about a point 0.4 m in front of the front wall: 0.2 m out past the east
 * wall, meeting it 0.56 m behind the corner and the front wall 4.6 m in from it (0.48 W across, its front 2.8 m out);
 * from the ground: rubble to the ground floor's sill, then curved glass in timber frames (two lights a facet under a
 * row of small ones) round its west and front, the breeze X band on its east part, a head band; the hip's front-east
 * corner rounded into a cone about the bay's centre, its eave 0.6 m out from the bay and running on into the front and
 * side eaves, downlights in its soffit; the door moved west of the steps, the steps before it, the porch on the west part (two piers); [K] two tanks on
 * a plant base at the roof's back, their pipes over the east eave and down the east wall to a meter; a steel gate in the
 * garden wall at the east end. */
static void vig_craftsman5(Pm *pm) {
    const float W = CR_W, E = CR_PL + 3.0f, pitch = 30.0f, tp = tanf(pitch * PI_F / 180.0f), ov = 0.8f, pz = CR_PZ;
    const float ey = CR_PL + 2.95f, ez = pz + 0.5f;   /* the roof's eave: over the porch's beam */
    const float br = 2.4f, bcx = W + 0.2f - br, bcz = ez - (W + ov - bcx), sill = CR_PL + 0.75f, head = ey - 0.45f, R = W + ov - bcx;
    const float ae = -asinf(sqrtf(br * br - (W - bcx) * (W - bcx)) / br), aw = PI_F + asinf(bcz / br);   /* the bay's ends */
    const float xw = bcx + br * cosf(aw), ze = bcz + br * sinf(ae);                                         /* where it meets the walls */
    const float dx = 2.3f;   /* the door, moved west */
    si_box(pm, SI_DARK, 0.0f, 0.0f, -CR_D, W, CR_PL, 0.0f);
    {
        const float o[3][4] = { { dx - 0.45f, CR_PL, dx + 0.45f, CR_PL + 2.05f }, { 3.4f, CR_PL + 0.8f, 4.9f, CR_PL + 2.2f }, { 0.4f, CR_PL + 0.8f, 1.3f, CR_PL + 2.2f } };
        si_wall(pm, SI_SIDING, 0.0f, CR_PL, xw + 0.1f, E - CR_PL, 0.25f, o, 3, 0.1f);
        pm_push(pm); pm_translate(pm, dx, CR_PL, 0.0f); hk_door(pm, HK_DOOR_CRAFT, HK_CASE_NONE, 0.9f, 2.05f, 0.1f); pm_pop(pm);
        for (int k = 0; k < 2; ++k) cr_win(pm, 3.775f + 0.75f * (float)k, CR_PL + 0.8f, 0.0f, 0.75f, 1.4f, 0.0f);
        cr_win(pm, 0.85f, CR_PL + 0.8f, 0.0f, 0.9f, 1.4f, 0.0f);
        si_box(pm, SI_SIDING, 0.0f, CR_PL, -CR_D, 0.25f, E, 0.0f);
        const float so[2][4] = { { 2.0f, CR_PL + 0.8f, 3.1f, CR_PL + 2.2f }, { 5.5f, CR_PL + 0.8f, 6.6f, CR_PL + 2.2f } };
        si_wall_x(pm, SI_SIDING, W, ze + 0.1f, CR_PL, CR_D + ze + 0.1f, E - CR_PL, so, 2);
        for (int k = 0; k < 2; ++k) cr_win(pm, W, so[k][1], ze + 0.1f - 0.5f * (so[k][0] + so[k][2]), 1.1f, 1.4f, C3_HP);
    }
    /* ---- the hip over the house and the veranda; the shed dormer in its front slope ---- */
    const float ridge = cr5_roof(pm, -ov, W + ov, -CR_D - ov, ez, ey, pitch, bcx, bcz);
    {
        const float fz = 0.6f, fy = ey + (ez - fz) * tp, de = fy + 0.95f, bz = ez - (de - ey) / tp, x0 = 1.6f, x1 = 5.9f;
        const float o[1][4] = { { x0 + 0.25f, fy + 0.15f, x1 - 0.25f, de - 0.2f } };
        pm_push(pm); pm_translate(pm, 0.0f, 0.0f, fz); si_wall(pm, SI_SIDING, x0, fy - 0.3f, x1 - x0, de - fy + 0.3f, 0.2f, o, 1, 0.1f); pm_pop(pm);
        for (int k = 0; k < 5; ++k) { const float w = (x1 - x0 - 0.5f) / 5.0f; cr_win(pm, x0 + 0.25f + w * ((float)k + 0.5f), fy + 0.15f, fz, w, de - fy - 0.35f, 0.0f); }
        si_box(pm, SI_SIDING, x0, fy - 0.3f, bz, x0 + 0.2f, de, fz - 0.2f);
        si_box(pm, SI_SIDING, x1 - 0.2f, fy - 0.3f, bz, x1, de, fz - 0.2f);
        si_box(pm, SI_DARK, x0 - 0.4f, de, bz - 0.2f, x1 + 0.4f, de + 0.3f, fz + 0.45f);
        si_box(pm, SI_RENDER, x0 - 0.4f, de, fz + 0.4f, x1 + 0.4f, de + 0.3f, fz + 0.45f);
    }
    /* ---- the bay: the rubble from the ground to the sill, its glass and breeze band, the head band, the half cone and its
     * soffit's lights ---- */
    {
        const int n = 10, nb = 4;
        cr_arc(pm, SI_DARK, bcx, bcz, 0.0f, br, 0.0f, 2.0f * PI_F, 0.0f, sill, 24);
        cr_arc(pm, SI_RENDER, bcx, bcz, 0.0f, br + 0.05f, 0.0f, 2.0f * PI_F, sill, sill + 0.1f, 24);
        cr_arc(pm, SI_RENDER, bcx, bcz, 0.0f, br, 0.0f, 2.0f * PI_F, head, ey, 24);
        const float r = br - 0.12f;
        for (int i = 0; i < n; ++i) {
            const float a = ae + (aw - ae) * (float)i / (float)n, b = ae + (aw - ae) * (float)(i + 1) / (float)n;
            const float pa[2] = { bcx + r * cosf(a), bcz + r * sinf(a) }, pb[2] = { bcx + r * cosf(b), bcz + r * sinf(b) };
            const float L = sqrtf((pb[0] - pa[0]) * (pb[0] - pa[0]) + (pb[1] - pa[1]) * (pb[1] - pa[1])), ang = atan2f(pb[1] - pa[1], pb[0] - pa[0]);
            pm_push(pm); pm_translate(pm, pa[0], 0.0f, pa[1]); pm_rotate_y(pm, -ang);
            if (i < nb) { pm_push(pm); pm_translate(pm, 0.0f, sill + 0.1f, 0.0f); hr_breeze_x(pm, L, head - sill - 0.1f); pm_pop(pm); }
            else {   /* the glass: two lights under a transom, a row of small lights over it, in timber frames */
                const float y0 = sill + 0.1f, yt = head - 0.55f, f = 0.06f;
                /* (the facet's local +z points in, to the bay's centre: the frames stand outside the glass) */
                pm_mat(pm, PMAT_HGLASS); pm->part = 0; pm_box(pm, 0.0f, y0, 0.01f, L, head, 0.03f);
                pm_mat(pm, PMAT_HTIMBER);
                for (int m = 0; m <= 2; ++m) { const float x = fminf(0.5f * L * (float)m, L - f); pm_box(pm, x, y0, -0.05f, x + f, head, 0.03f); }
                for (int m = 0; m < 2; ++m) { const float x = 0.25f * L + 0.5f * L * (float)m - 0.02f; pm_box(pm, x, yt, -0.04f, x + 0.04f, head, 0.03f); }
                pm_box(pm, 0.0f, yt - 0.03f, -0.05f, L, yt + 0.03f, 0.03f);
                pm_box(pm, 0.0f, y0, -0.05f, L, y0 + f, 0.03f);
                pm_box(pm, 0.0f, head - f, -0.05f, L, head, 0.03f);
            }
            pm_pop(pm);
        }
        /* the cone's soffit lights, between the bay and the curved eave */
        for (int k = 0; k < 5; ++k) { const float a = PI_F * (0.05f + 0.15f * (float)k), rr = 0.5f * (br + R); put_y(pm, PMK_R_DOWNLIGHT, bcx + rr * cosf(a), ey, bcz + rr * sinf(a), 0.0f); }
    }
    /* ---- the veranda on the west part: its deck, two piers, the beam, rafter tails under the eave over it ---- */
    {
        si_box(pm, SI_DARK, 0.0f, 0.0f, 0.0f, xw, CR_PL, pz + 0.3f);
        const float px[2] = { 0.4f, 4.6f };
        for (int k = 0; k < 2; ++k) cr_pier(pm, px[k], pz, ey - 0.4f);
        pm_mat(pm, PMAT_HTIMBER); pm->part = 0; pm_box(pm, -0.3f, ey - 0.4f, pz - 0.2f, px[1] + 0.3f, ey, pz + 0.2f);
        si_box(pm, SI_DARK, px[0] + 0.38f, CR_PL, pz - 0.15f, dx - 1.3f, CR_PL + 0.8f, pz + 0.15f);
        si_box(pm, SI_DARK, dx + 1.3f, CR_PL, pz - 0.15f, px[1] - 0.38f, CR_PL + 0.8f, pz + 0.15f);
        put(pm, PMK_R_LANTERN, dx + 0.85f, CR_PL + 1.8f, 0.0f, 1.0f, 1.0f);
    }
    for (int k = 0; k < 5; ++k) si_box(pm, SI_DARK, dx - 1.0f, 0.0f, pz + 0.3f, dx + 1.0f, CR_PL - 0.18f * (float)k, pz + 0.3f + 0.36f * (float)(k + 1));
    for (int s = 0; s < 2; ++s) { const float x = s ? dx + 1.0f : dx - 1.3f; si_box(pm, SI_DARK, x, 0.0f, pz + 0.3f, x + 0.3f, CR_PL + 0.3f, pz + 2.2f); }
    /* the garden wall, its gap for the steps and the steel gate at the east end between piers */
    si_box(pm, SI_DARK, -1.0f, 0.0f, 6.0f, dx - 1.3f, 0.75f, 6.35f);
    si_box(pm, SI_DARK, dx + 1.3f, 0.0f, 6.0f, W - 0.2f, 0.75f, 6.35f);
    for (int s = 0; s < 2; ++s) { const float x = s ? W + 1.2f : W - 0.2f; si_box(pm, SI_DARK, x - 0.2f, 0.0f, 5.98f, x + 0.2f, 1.1f, 6.37f); }
    put(pm, PMK_R_GATE_BARS, W + 0.5f, 0.0f, 6.15f, 1.0f / HR_GATE_W, 1.0f / HR_GATE_H);
    si_box(pm, SI_DARK, W + 1.4f, 0.0f, 6.0f, W + 2.5f, 0.75f, 6.35f);
    /* ---- [K] the tanks on a plant base at the roof's back, their pipes over the east eave and down to a meter ---- */
    {
        const float py = ridge - 0.7f, z0 = -6.6f, z1 = -4.4f;
        si_box(pm, SI_RENDER, 6.4f, ridge - 2.2f, z0, 9.0f, py, z1);
        pm_push(pm); pm_translate(pm, 7.1f, py, -5.3f); hr_tank(pm, 1, 1.0f, 0.0f); pm_pop(pm);
        pm_push(pm); pm_translate(pm, 8.3f, py, -5.6f); hr_tank(pm, 1, 1.15f, 0.0f); pm_pop(pm);
        const float xs = W + 0.18f;
        for (int k = 0; k < 2; ++k) {
            const float r = k ? 0.08f : 0.11f, z = -4.6f + 0.35f * (float)k, y = py + 0.9f + 0.2f * (float)k;
            const float p[5][3] = { { 7.4f + 1.0f * (float)k, y, z }, { xs, y, z }, { xs, ey - 0.6f, z }, { xs, ey - 0.6f, z + 1.3f }, { xs, 0.05f, z + 1.3f } };
            pipe3(pm, r, p, 5);
            const float v[3] = { xs, 2.4f, z + 1.3f }, up[3] = { 0, 1, 0 };
            hr_pipe_piece(pm, PMK_R_FLANGE, r, v, up);
        }
        put_y(pm, PMK_R_METER, W, 1.3f, -2.4f, C3_HP);
    }
}

typedef void (*VigFn)(Pm *pm);
static const struct { const char *name; VigFn fn; float az, el; } VIG[] = {
    { "victorian", vig_victorian, 0.42f, 0.16f }, { "georgian", vig_georgian, 0.38f, 0.10f }, { "craftsman", vig_craftsman, 0.75f, 0.02f },
    { "interwar", vig_interwar, 0.45f, 0.15f }, { "roofscape", vig_roofscape, 0.55f, 0.42f }, { "postwar", vig_postwar, 0.4f, 0.12f },
    { "shutters", vig_shutters, 0.35f, 0.1f },
    { "retrofit_flat", vig_retrofit_flat, 0.5f, 0.32f }, { "retrofit_pitched", vig_retrofit_pitched, 0.45f, 0.3f },
    { "retrofit_yard", vig_retrofit_yard, 0.3f, 0.22f },
    { "japan", vig_japan, 0.45f, 0.12f }, { "china", vig_china, 0.35f, 0.18f }, { "korea", vig_korea, 0.5f, 0.12f },
    { "shophouse", vig_shophouse, 0.42f, 0.12f }, { "linkhouse", vig_linkhouse, 0.55f, 0.2f },
    { "rcc", vig_rcc, 0.42f, 0.12f }, { "bungalow", vig_bungalow, 0.45f, 0.14f }, { "villa_mena", vig_mena, 0.4f, 0.12f },
    { "courtyard", vig_courtyard, 0.35f, 0.1f }, { "block", vig_block, 0.45f, 0.14f }, { "walled", vig_walled, 0.42f, 0.16f },
    { "villa_seu", vig_villa_seu, 0.42f, 0.12f }, { "townhouse", vig_townhouse, 0.4f, 0.1f }, { "selfbuilt", vig_selfbuilt, 0.42f, 0.12f },
    { "colonial", vig_colonial, 0.38f, 0.1f }, { "colonial2", vig_colonial2, 0.42f, 0.1f },
    { "craftsman_na", vig_craftsman_na, 0.42f, 0.08f }, { "midcentury", vig_midcentury, 0.4f, 0.08f },
    { "buildercolonial", vig_buildercolonial, 0.4f, 0.1f }, { "spanish", vig_spanish, 0.4f, 0.1f },
    { "tripledecker", vig_tripledecker, 0.45f, 0.08f }, { "brownstone", vig_brownstone, 0.38f, 0.06f },
    { "colonial3", vig_colonial3, 0.8f, 0.1f }, { "colonial3_front", vig_colonial3, 0.0f, 0.02f },
    { "colonial3_side", vig_colonial3, 1.5708f, 0.02f }, { "colonial3_top", vig_colonial3, 0.0f, 1.42f },
    /* HM10b3b: the panels' bearings (4 from the west, 30 degrees; 5 and 6 from the east, 10 and 14), front, side, top */
    { "colonial4", vig_colonial4, -0.52f, 0.1f }, { "colonial4_front", vig_colonial4, 0.0f, 0.02f },
    { "colonial4_side", vig_colonial4, -1.5708f, 0.02f }, { "colonial4_top", vig_colonial4, 0.0f, 1.42f },
    { "colonial5", vig_colonial5, 0.17f, 0.08f }, { "colonial5_front", vig_colonial5, 0.0f, 0.02f },
    { "colonial5_side", vig_colonial5, 1.5708f, 0.02f }, { "colonial5_top", vig_colonial5, 0.0f, 1.42f },
    { "colonial6", vig_colonial6, 0.24f, 0.08f }, { "colonial6_front", vig_colonial6, 0.0f, 0.02f },
    { "colonial6_side", vig_colonial6, 1.5708f, 0.02f }, { "colonial6_top", vig_colonial6, 0.0f, 1.42f },
    /* HM10b4a: the craftsman's panels' bearing (32 degrees from the east, the eye low), front, side, top */
    { "craftsman2", vig_craftsman2, 0.56f, 0.05f }, { "craftsman2_front", vig_craftsman2, 0.0f, 0.02f },
    { "craftsman2_side", vig_craftsman2, 1.5708f, 0.02f }, { "craftsman2_top", vig_craftsman2, 0.0f, 1.42f }, { "craftsman2_under", vig_craftsman2, 0.56f, -0.3f },
    { "craftsman6", vig_craftsman6, 0.56f, 0.05f }, { "craftsman6_front", vig_craftsman6, 0.0f, 0.02f },
    { "craftsman6_side", vig_craftsman6, 1.5708f, 0.02f }, { "craftsman6_top", vig_craftsman6, 0.0f, 1.42f }, { "craftsman6_under", vig_craftsman6, 0.56f, -0.3f },
    /* HM10b4b: designs 3-5's mock-ups (the panel's bearing, then front, side, top; 5's under its curved eave) */
    { "craftsman3", vig_craftsman3, 0.56f, 0.05f }, { "craftsman3_front", vig_craftsman3, 0.0f, 0.02f },
    { "craftsman3_side", vig_craftsman3, 1.5708f, 0.02f }, { "craftsman3_top", vig_craftsman3, 0.0f, 1.42f },
    { "craftsman4", vig_craftsman4, 0.56f, 0.05f }, { "craftsman4_front", vig_craftsman4, 0.0f, 0.02f },
    { "craftsman4_side", vig_craftsman4, 1.5708f, 0.0f }, { "craftsman4_top", vig_craftsman4, 0.0f, 1.42f },
    { "craftsman5", vig_craftsman5, 0.56f, 0.05f }, { "craftsman5_front", vig_craftsman5, 0.0f, 0.02f },
    { "craftsman5_side", vig_craftsman5, 1.5708f, 0.02f }, { "craftsman5_top", vig_craftsman5, 0.0f, 1.42f }, { "craftsman5_under", vig_craftsman5, 0.56f, -0.3f },
};
#define NVIG ((int)(sizeof(VIG) / sizeof(VIG[0])))

/* The house kit: its modules' rows (as the rest of the library) are drawn by main; here the vignettes. */
static void house_section(const char *out, const char *one) {
    static int tris[PMK_COUNT][PM_LODS];
    for (int id = 0; id < PMK_COUNT; ++id)
        for (int l = 0; l < PM_LODS; ++l) { PmMesh m = { 0 }; pm_module_mesh(id, l, &m); tris[id][l] = (int)(m.ni / 3); pm_mesh_free(&m); }
    printf("\nthe house kit's vignettes: instances (budget 150 a house within 60 m), their triangles by level, the stand-ins'\n");
    printf("%-11s %6s %8s %8s %8s %8s\n", "vignette", "inst", "L0", "L1", "L2", "shell");
    for (int v = 0; v < NVIG; ++v) {
        if (one && strncmp(one, VIG[v].name, strlen(one))) continue;   /* (a name's views: its prefix) */
        PmMesh m = { 0 };
        PmInstances li = { 0 };
        Pm pm;
        pm_begin(&pm, &m, &li, PM_LOD0);
        VIG[v].fn(&pm);
        long k[PM_LODS] = { 0, 0, 0 };
        for (uint32_t i = 0; i < li.n; ++i) for (int l = 0; l < PM_LODS; ++l) k[l] += tris[li.v[i].module][l];
        int house = 0;
        for (uint32_t i = 0; i < li.n; ++i) if (pm_module_is_house(li.v[i].module)) house++;
        CHECK(house == (int)li.n, "vignette %s places %d modules that are not the houses'", VIG[v].name, (int)li.n - house);
        CHECK(li.n <= 150, "vignette %s places %u instances (a house's budget is 150)", VIG[v].name, li.n);
        printf("%-11s %6u %8ld %8ld %8ld %8u\n", VIG[v].name, li.n, k[0], k[1], k[2], m.ni / 3);
        pm_mesh_free(&m); pm_inst_free(&li);
        if (!out) continue;
        PmMesh d = { 0 };
        pm_begin(&pm, &d, NULL, PM_LOD0);
        VIG[v].fn(&pm);
        pm_bake(&d, 16, 0.5f);
        const int W = 1100, H = 820;
        Image im = image_new(W, H);
        g_az = VIG[v].az; g_el = VIG[v].el;
        render(&im, &d, 0, 0, W, H, SHOW_LIT);
        g_az = 0.65f; g_el = 0.42f;
        text(&im, 10, 10, VIG[v].name, 3);
        char path[512];
        snprintf(path, sizeof(path), "%s/house_vignette_%s.png", out, VIG[v].name);
        stbi_write_png(path, im.w, im.h, 3, im.p, im.w * 3);
        free(im.p);
        pm_mesh_free(&d);
    }
}

int main(int argc, char **argv) {
    const char *out = NULL, *only = NULL;
    for (int i = 1; i < argc; ++i) {
        if (!strcmp(argv[i], "--vig") && i + 1 < argc) { house_section(i + 2 < argc ? argv[i + 2] : NULL, argv[i + 1]); return g_fail ? 1 : 0; }   /* one vignette's views */
        if (!strcmp(argv[i], "--only") && i + 1 < argc) only = argv[++i];
        else out = argv[i];
    }
    const int house_only = only && !strcmp(only, "house");   /* HM4: the house kit's modules and vignettes alone */
    printf("pmodel_lab: %d modules, %d parts\n", pm_module_count(), PART_COUNT);
    printf("%-15s %4s %7s %7s %8s %8s %6s  %s\n", "module", "lod", "tris", "budget", "verts", "KB", "ms", "checks");
    long total = 0;
    static int mod_tris[PMK_COUNT][PM_LODS];
    Image im = { 0, 0, NULL };
    int row = 0, sheet = 0;
    const int nmod = pm_module_count();
    for (int id = 0; id < nmod; ++id) {
        const PmModuleDef *d = pm_module(id);
        if (house_only ? !pm_module_is_house(id) : only && strcmp(only, d->name)) continue;
        PmMesh lods[PM_LODS];
        memset(lods, 0, sizeof(lods));
        for (int l = 0; l < PM_LODS; ++l) {
            double t0 = now_ms();
            pm_module_mesh(id, l, &lods[l]);
            double ms = now_ms() - t0;
            PmMesh again = { 0 };
            pm_module_mesh(id, l, &again);
            PmStats s, s2;
            pm_stats(&lods[l], &s);
            pm_stats(&again, &s2);
            pm_mesh_free(&again);
            total += s.tris;
            mod_tris[id][l] = s.tris;
            char checks[160] = "";
            CHECK(s.hash == s2.hash, "%s L%d: not deterministic", d->name, l);
            CHECK(s.tris <= d->budget[l], "%s L%d: %d triangles over its budget %d", d->name, l, s.tris, d->budget[l]);
            CHECK(s.bad_normals == 0, "%s L%d: %d triangles whose vertex normals disagree with them", d->name, l, s.bad_normals);
            if (d->closed && s.tris) {
                CHECK(s.open_edges == 0, "%s L%d: %d open edges (should be closed)", d->name, l, s.open_edges);
                CHECK(s.inverted == 0, "%s L%d: %d shells inside out", d->name, l, s.inverted);
            }
            if (s.tris) {
                int occ_lo = 255, wear_hi = 0;
                for (uint32_t i = 0; i < lods[l].nv; ++i) { if (lods[l].v[i].occ < occ_lo) occ_lo = lods[l].v[i].occ; if (lods[l].v[i].wear > wear_hi) wear_hi = lods[l].v[i].wear; }
                snprintf(checks, sizeof(checks), "open %d bad %d inv %d occ>=%d wear<=%d", s.open_edges, s.bad_normals, s.inverted, occ_lo, wear_hi);
            }
            printf("%-15s %4d %7d %7d %8d %8.1f %6.1f  %s\n", d->name, l, s.tris, d->budget[l], s.verts,
                   (double)(lods[l].nv * sizeof(PmVertex) + lods[l].ni * 4) / 1024.0, ms, checks);
            if (l == 0 && s.tris)
                printf("%-15s      bounds x %.3f..%.3f y %.3f..%.3f z %.3f..%.3f\n", "", s.lo[0], s.hi[0], s.lo[1], s.hi[1], s.lo[2], s.hi[2]);
        }
        if (out) {
            if (!im.p) im = image_new(5 * CW, ROWS_PER_SHEET * CH);
            sheet_row(&im, row, d->name, lods);
            if (++row == ROWS_PER_SHEET) {
                char path[512];
                snprintf(path, sizeof(path), "%s/%s_%d.png", out, house_only ? "house_modules" : "pmodel_modules", sheet++);
                stbi_write_png(path, im.w, im.h, 3, im.p, im.w * 3);
                free(im.p); im.p = NULL; row = 0;
            }
        }
        for (int l = 0; l < PM_LODS; ++l) pm_mesh_free(&lods[l]);
    }
    if (out && im.p) {
        char path[512];
        snprintf(path, sizeof(path), "%s/%s_%d.png", out, house_only ? "house_modules" : "pmodel_modules", sheet++);
        im.h = row * CH;
        stbi_write_png(path, im.w, im.h, 3, im.p, im.w * 3);
        free(im.p); im.p = NULL;
    }
    printf("library: %ld triangles over its levels (budget 583000: NB0's 300000 raised for SF1's trades, HM4's house kit, HM5c1's retrofit kit, HM5b1's and HM5n1's regional kits, HM6c2's bins and poles, HM7b2's yard things, HM8b2's blocks' kits, HM8b3's bin stores, EI3's office fittings, the lifts' Nixie indicators, EI9c's signs and coffee counter; its models count for themselves, tools/office_pack.py)\n", total);
    if (!only) CHECK(total <= 583000, "the library holds %ld triangles over its levels, over 583000", total);
    if (house_only) {
        house_section(out, NULL);
        printf("\n%s (%d failures)\n", g_fail ? "FAILED" : "ok", g_fail);
        return g_fail ? 1 : 0;
    }
    if (!only) {
        /* the slice's cooking line (NB5) at each level: its modules as set down */
        NbPlan p;
        nb_plan(&p, 3.85f, 3.48f, 0.0f, 0x5EED01u, NB_STRAIGHT, VT_NOODLE, 0.5f);
        NbLine L;
        nb_line(&p, &L);
        PmMesh none = { 0 };
        PmInstances li = { 0 };
        Pm pm;
        pm_begin(&pm, &none, &li, PM_LOD0);
        nb_line_place(&pm, &p, &L);
        long kit[PM_LODS] = { 0, 0, 0 };
        for (uint32_t k = 0; k < li.n; ++k)
            for (int l = 0; l < PM_LODS; ++l) kit[l] += (long)mod_tris[li.v[k].module][l];
        printf("the slice's cooking line (%u instances, %d items): L0 %ld, L1 %ld, L2 %ld triangles\n", li.n, L.n, kit[0], kit[1], kit[2]);
        pm_mesh_free(&none); pm_inst_free(&li);
        material_share();
    }

    /* the parts, with their modules as instances (counted) and built in (drawn) */
    printf("\n%-15s %4s %7s %7s %9s %8s %6s  %s\n", "part", "lod", "struct", "inst", "drawn", "KB", "ms", "checks");
    row = 0; sheet = 0;
    for (int id = 0; id < PART_COUNT; ++id) {
        if (only && strcmp(only, PART_NAME[id])) continue;
        PmMesh drawn[PM_LODS];
        memset(drawn, 0, sizeof(drawn));
        for (int l = 0; l < PM_LODS; ++l) {
            PmMesh m = { 0 };
            PmInstances li = { 0 };
            Pm pm;
            double t0 = now_ms();
            pm_begin(&pm, &m, &li, l);
            build_part(id, &pm);
            double ms = now_ms() - t0;
            PmStats s;
            pm_stats(&m, &s);
            /* determinism */
            PmMesh m2 = { 0 };
            PmInstances li2 = { 0 };
            Pm pm2;
            pm_begin(&pm2, &m2, &li2, l);
            build_part(id, &pm2);
            PmStats s2;
            pm_stats(&m2, &s2);
            CHECK(s.hash == s2.hash && li.n == li2.n, "%s L%d: not deterministic", PART_NAME[id], l);
            CHECK(s.bad_normals == 0, "%s L%d: %d triangles whose vertex normals disagree with them", PART_NAME[id], l, s.bad_normals);
            pm_mesh_free(&m2); pm_inst_free(&li2);
            /* the drawn mesh: the structure baked, the instances built in */
            pm_bake(&m, 24, pm_reach(&m));
            pm_instances_bake(&m, &li, l);
            PmStats sd;
            pm_stats(&m, &sd);
            printf("%-15s %4d %7d %7u %9d %8.1f %6.1f  open %d bad %d\n", PART_NAME[id], l, s.tris, li.n, sd.tris,
                   (double)(m.nv * sizeof(PmVertex) + m.ni * 4) / 1024.0, ms, s.open_edges, s.bad_normals);
            drawn[l] = m;
            pm_inst_free(&li);
        }
        if (out) {
            if (!im.p) im = image_new(5 * CW, ROWS_PER_SHEET * CH);
            sheet_row(&im, row, PART_NAME[id], drawn);
            if (++row == ROWS_PER_SHEET) {
                char path[512];
                snprintf(path, sizeof(path), "%s/pmodel_parts_%d.png", out, sheet++);
                stbi_write_png(path, im.w, im.h, 3, im.p, im.w * 3);
                free(im.p); im.p = NULL; row = 0;
            }
        }
        for (int l = 0; l < PM_LODS; ++l) pm_mesh_free(&drawn[l]);
    }
    if (out && im.p) {
        char path[512];
        snprintf(path, sizeof(path), "%s/pmodel_parts_%d.png", out, sheet++);
        im.h = row * CH;
        stbi_write_png(path, im.w, im.h, 3, im.p, im.w * 3);
        free(im.p);
    }
    if (!only) house_section(out, NULL);
    if (!only || !strcmp(only, "body")) body_section(out);
    if (!only || !strcmp(only, "body") || !strcmp(only, "line")) line_section(out);
    printf("\n%s (%d failures)\n", g_fail ? "FAILED" : "ok", g_fail);
    return g_fail ? 1 : 0;
}
