/* House generator lab (residential roadmap HM2; src/gen/building_residential*.c).
 *
 *   home_lab [seeds] [out_dir] [verbose_seed]
 *
 * For each house archetype (detached, semi, terrace) it builds `seeds` rows
 * (default 10000) on synthetic plots cut by HM1's rules (frontages, depths,
 * front gardens, units a row), every style in turn, at random affluence. It
 * fails if a row is left without a house, if an accepted house breaks a rule,
 * or if building it twice differs. It prints the levels the proposals were
 * accepted at, the repairs and rejects by tag, what the houses got (roofs,
 * porches, bays, garages, extensions, outriggers, chimneys, boundaries, sheds,
 * cars, trees) and the time a house; with out_dir, a top-down plan sheet per
 * archetype (one row of each style) as home_<archetype>.png. verbose_seed
 * prints that seed's decision log for each archetype.
 *
 * HM3a: the shells (shell_check); HM5: the shells dressed in the character kit
 * (dress_check: instances a house against the budget, the placement rules'
 * repairs, every instance a proper rotation, the same twice; with out_dir,
 * dressed_<archetype>.png, the kit drawn on the shells).
 *
 *   home_lab --view ARCH STYLE SEED OUT.png YAW [PITCH [LOD|kit]]  one row, large
 *   home_lab --panel STYLE N OUT.png [SEED]                       HM10b0: a detached row of STYLE carrying sheet panel N's
 *                                                                  design, from the panel's own camera (home_design.c)
 *   home_lab --blocks [seeds] [out_dir] [verbose_seed]             HM8a: blocks of flats (block_lab) */
#include "home.h"
#include "home_shell.h"
#include "pmodel_house.h"
#include "pmodel_retrofit.h"
int home_retrofit_style(int style);   /* home_retrofit.c: the styles with a concept sheet */
#include "hash.h"
#include "mathlib.h"
#include <time.h>
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb_image_write.h"

static const char *const ARCH[HOME_ARCH_COUNT] = { "detached", "semi", "terrace" };

/* ---------------------------------------------------------------------------
 * Tags: "repair <tag>:" and "rejected <tag>:" lines of the logs, counted
 * ------------------------------------------------------------------------- */

#define MAX_TAGS 64
typedef struct Tag { char text[40]; int count, first; } Tag;   /* first: the seed it was first seen at */
static Tag g_rep[MAX_TAGS], g_rej[MAX_TAGS];
static int g_nrep, g_nrej;

static void count_tags(const char *log, const char *key, Tag *tags, int *n, int seed) {
    const size_t kl = strlen(key);
    for (const char *p = strstr(log, key); p; p = strstr(p + 1, key)) {
        const char *s = p + kl;
        char t[40];
        int k = 0;
        while (*s && *s != ':' && *s != '\n' && k < 39) t[k++] = *s++;
        t[k] = 0;
        int i = 0;
        while (i < *n && strcmp(tags[i].text, t)) i++;
        /* (a fresh slot's count from 0: an archetype's tally once began from the last one's at that slot) */
        if (i == *n && *n < MAX_TAGS) { strcpy(tags[i].text, t); tags[i].first = seed; tags[i].count = 0; (*n)++; }
        if (i < *n) tags[i].count++;
    }
}

static void print_tags(const char *what, Tag *tags, int n, int houses) {
    printf("  %s:", what);
    if (!n) printf(" none");
    printf("\n");
    for (int i = 1; i < n; ++i)
        for (int j = i; j > 0 && tags[j].count > tags[j - 1].count; --j) { Tag t = tags[j]; tags[j] = tags[j - 1]; tags[j - 1] = t; }
    for (int i = 0; i < n; ++i) printf("    %-18s %6d  (%.2f a house; first at seed %d)\n", tags[i].text, tags[i].count, (double)tags[i].count / houses, tags[i].first);
}

/* ---------------------------------------------------------------------------
 * Synthetic plots, by HM1's rules (src/city/plots.c; docs/residential-target.md, "Plots")
 * ------------------------------------------------------------------------- */

static int make_row(int arch, int style, uint32_t seed, HomePlot *P) {
    Rng r = rng_make(seed ^ 0x1AB5u);
    const int region = home_style_region(style);
    const HomeYard *Y = home_yard(region);   /* HM2b: the region's tight plots */
    float wlo, whi;   /* (HM5d2: a tenement's units are closes, 10.5-13.5 m: home_style_frontage) */
    home_plot_frontage(style, arch, region, hash_combine(seed, 1u), &wlo, &whi);   /* (HM10b3a: as the city's plots) */
    const float w = rng_range(&r, wlo, whi);
    int n = arch == HOME_TERRACE ? rng_int(&r, 3, 12) : arch == HOME_SEMI ? 2 : 1;
    while (arch == HOME_TERRACE && n > home_style_min_units(style, arch) && n * w > 48.0f) n--;
    const float least = Y->frontMin + HOME_HOUSE_MIN + Y->rearMin;
    float depth = rng_range(&r, Y->depth[arch][0], Y->depth[arch][1]);
    if (rng_float(&r) < 0.15f) depth = rng_range(&r, least, least + 2.0f);   /* the shallowest strip a block leaves */
    const float room = depth - HOME_HOUSE_MIN - Y->rearMin;
    const int pad = rng_float(&r) < Y->pad[arch] && room >= HOME_PAD0;
    const float fg = pad ? rng_range(&r, HOME_PAD0, HOME_PAD1) : rng_range(&r, Y->front0, Y->front1);
    const int street = home_style_street(style);   /* HM5e1: a street-line front has no yard (src/city/plots.c) */
    float front = street ? 0.0f : fmaxf(Y->frontMin, fminf(fg, room));
    if ((style == HS_CRAFTSMAN || style == HS_TRIPLEDECKER) && !pad) front = fminf(front + (style == HS_TRIPLEDECKER ? 2.2f : 1.5f), fmaxf(front, room));   /* (HM5n2a: src/city/plots.c's deeper yard) */
    const int storeys = home_style_storeys(style, arch, hash_combine(seed, 0x5701u));
    /* HM7b1b: what the row's back faces, as the city's strips give it (src/city/plots.c): a lane, a row back to back it draws
     * the line with or the other does, or open ground */
    const float bk = hash_float(hash_combine(seed, 0xBAC8u));
    const uint8_t back = (uint8_t)(bk < 0.4f ? HPB_LANE : bk < 0.7f ? HPB_SHARED : bk < 0.85f ? HPB_OTHER : HPB_OPEN);
    for (int k = 0; k < n; ++k) {
        HomePlot *p = &P[k];
        memset(p, 0, sizeof(*p));
        p->tx = 1.0f; p->nz = 1.0f;
        p->u0 = k * w; p->u1 = (k + 1) * w;
        p->depth = depth; p->front = front;
        p->seed = hash_combine(seed, (uint32_t)k + 1u);
        p->arch = (uint8_t)arch; p->unit = (uint8_t)k; p->units = (uint8_t)n;
        p->storeys = (uint8_t)storeys; p->region = (uint8_t)region; p->style = (uint8_t)style;
        p->pad = (uint8_t)(pad && !street);
        p->back = back;
    }
    return n;
}

/* HM5d2: a row the city builds (a tenement is a terrace's alone: the lab still builds it on a detached plot or a pair, as
 * city_test may force it, and checks those, but leaves them out of its style's tables and the archetypes' budgets) */
/* (HM5n2c: as are the brownstone's, a row of the north-east's, and the triple-decker, its detached house) */
static int city_row(int arch, int style) {
    if (style == HS_TENEMENT || style == HS_ROWHOUSE) return arch == HOME_TERRACE;
    return style != HS_TRIPLEDECKER || arch == HOME_DETACHED;
}

/* The lab's rows: every style in turn. HM5d2: the styles before the tenement keep the rows (the seeds' indices) they always had,
 * so their tables, coverage and budgets compare with every earlier run's; each round of them is followed by a row of each style
 * appended since, on indices of their own (LAB_NEW and up). lab_rows(seeds): the rows to walk; lab_row(i, seeds, &s): row i's
 * style and its index s, or -1 where an older style's index runs past `seeds`. */
#define LAB_OLD HS_TENEMENT
#define LAB_NEW 1000000
static int lab_rows(int seeds) { return (seeds / LAB_OLD + 1) * HS_COUNT; }
static int lab_row(int i, int seeds, int *s) {
    const int k = i / HS_COUNT, r = i % HS_COUNT;
    if (r < LAB_OLD) { *s = k * LAB_OLD + r; return *s < seeds ? r : -1; }
    *s = LAB_NEW + k * (HS_COUNT - LAB_OLD) + (r - LAB_OLD);
    return k * LAB_OLD < seeds ? r : -1;
}

/* ---------------------------------------------------------------------------
 * Plan sheets: top-down, the street along the bottom
 * ------------------------------------------------------------------------- */

typedef struct Image { int w, h; unsigned char *p; } Image;
#define PX 6.0f           /* pixels a metre */
#define CELL_W 320
#define CELL_H 320

static void put(Image *im, int x, int y, uint32_t c) {
    if (x < 0 || y < 0 || x >= im->w || y >= im->h) return;
    unsigned char *q = &im->p[(y * im->w + x) * 3];
    q[0] = (unsigned char)(c >> 16); q[1] = (unsigned char)(c >> 8); q[2] = (unsigned char)c;
}

typedef struct View { int ox, oy; float zmax; } View;   /* the cell's origin; the plot's depth (the street at the bottom) */
static int vx(const View *v, float x) { return v->ox + 10 + (int)lrintf(x * PX); }
static int vy(const View *v, float z) { return v->oy + 18 + (int)lrintf((v->zmax - z) * PX); }

static void fill_rect(Image *im, const View *v, float x0, float z0, float x1, float z1, uint32_t c) {
    const int a = vx(v, fminf(x0, x1)), b = vx(v, fmaxf(x0, x1)), t = vy(v, fmaxf(z0, z1)), d = vy(v, fminf(z0, z1));
    for (int y = t; y < d; ++y)
        for (int x = a; x < b; ++x) put(im, x, y, c);
}

static void line(Image *im, const View *v, float x0, float z0, float x1, float z1, uint32_t c, int thick) {
    const float l = hypotf(x1 - x0, z1 - z0) * PX;
    const int n = (int)l + 1;
    for (int i = 0; i <= n; ++i) {
        const float t = (float)i / (float)n;
        const int x = vx(v, x0 + t * (x1 - x0)), y = vy(v, z0 + t * (z1 - z0));
        for (int dy = 0; dy < thick; ++dy)
            for (int dx = 0; dx < thick; ++dx) put(im, x + dx - thick / 2, y + dy - thick / 2, c);
    }
}

static void fill_poly(Image *im, const View *v, const float (*p)[2], int n, uint32_t c) {
    float x0 = 1e9f, x1 = -1e9f, z0 = 1e9f, z1 = -1e9f;
    for (int i = 0; i < n; ++i) { x0 = fminf(x0, p[i][0]); x1 = fmaxf(x1, p[i][0]); z0 = fminf(z0, p[i][1]); z1 = fmaxf(z1, p[i][1]); }
    for (int y = vy(v, z1); y < vy(v, z0); ++y)
        for (int x = vx(v, x0); x < vx(v, x1); ++x) {
            const float px = (x - v->ox - 10 + 0.5f) / PX, pz = v->zmax - (y - v->oy - 18 + 0.5f) / PX;
            int in = 1, sgn = 0;
            for (int i = 0; i < n && in; ++i) {
                const int j = (i + 1) % n;
                const float cr = (p[j][0] - p[i][0]) * (pz - p[i][1]) - (p[j][1] - p[i][1]) * (px - p[i][0]);
                const int s = cr > 0.0f ? 1 : cr < 0.0f ? -1 : 0;
                if (s && sgn && s != sgn) in = 0;
                if (s) sgn = s;
            }
            if (in) put(im, x, y, c);
        }
}

static void outline_poly(Image *im, const View *v, const float (*p)[2], int n, uint32_t c) {
    for (int i = 0; i < n; ++i) line(im, v, p[i][0], p[i][1], p[(i + 1) % n][0], p[(i + 1) % n][1], c, 1);
}

/* A 5 x 7 font: letters, digits, the odd sign (as tests/pmodel_lab.c's). */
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
static void text(Image *im, int x, int y, const char *s, uint32_t c) {
    for (; *s; ++s, x += 6) {
        const uint8_t *g = glyph(*s);
        for (int r = 0; r < 7; ++r)
            for (int k = 0; k < 5; ++k)
                if (g[r] & (0x10 >> k)) put(im, x + k, y + r, c);
    }
}

static uint32_t roof_colour(const HVol *v) {
    switch (v->role) {
    case HV_BAY:   return 0x8FA6C0;
    case HV_PORCH: return v->kind == HP_CANOPY ? 0xC8B890 : 0xD8C080;
    case HV_WING:  return 0x8A8A86;
    default:       return v->roof == HR_FLAT ? 0x9A9690 : v->roof == HR_LEAN ? 0xB06850 : 0xA0483A;
    }
}

static void draw_house(Image *im, const View *V, const HGraph *g) {
    const float X1 = g->unit[g->nunit - 1].x1, D = g->unit[0].depth;
    fill_rect(im, V, -1.0f, -3.0f, X1 + 1.0f, 0.0f, 0x404448);                   /* the pavement */
    for (int k = 0; k < g->nunit; ++k) fill_rect(im, V, g->unit[k].x0, 0.0f, g->unit[k].x1, D, k & 1 ? 0x5E8A4A : 0x649050);
    for (int i = 0; i < g->nsite; ++i) {
        const HSite *s = &g->site[i];
        static const uint32_t YARD[HY_COUNT] = { 0x9C9A92, 0xC4BCA8, 0x6E9458, 0x8A6A48 };   /* paved, gravel, planted, soil (HM2b) */
        if ((s->kind == HE_FRONT || s->kind == HE_REAR) && s->surface < HY_COUNT) fill_rect(im, V, s->x0, s->z0, s->x1, s->z1, YARD[s->surface]);
        uint32_t c = s->kind == HE_PATH ? 0xC8B490 : s->kind == HE_DRIVE ? 0xA8A8A4 : s->kind == HE_SHED ? 0x7A5A3A : s->kind == HE_CAR ? 0x3050A0 : 0;
        if (c) fill_rect(im, V, s->x0, s->z0, s->x1, s->z1, c);
        if (s->kind == HE_TREE) {
            const float cx = 0.5f * (s->x0 + s->x1), cz = 0.5f * (s->z0 + s->z1), r = 0.5f * (s->x1 - s->x0);
            for (int a = 0; a < 48; ++a) {
                const float t0 = a * 6.2831853f / 48.0f, t1 = (a + 1) * 6.2831853f / 48.0f;
                line(im, V, cx + r * cosf(t0), cz + r * sinf(t0), cx + r * cosf(t1), cz + r * sinf(t1), 0x1E4A1E, 2);
            }
        }
    }
    for (int i = 0; i < g->nvol; ++i) {
        const HVol *v = &g->vol[i];
        float p[6][2];
        const int n = hvol_outline(v, p);
        if (v->role == HV_PORCH && v->kind == HP_RECESSED) { outline_poly(im, V, (const float (*)[2])p, n, 0xFFE080); continue; }
        fill_poly(im, V, (const float (*)[2])p, n, roof_colour(v));
        outline_poly(im, V, (const float (*)[2])p, n, 0x201810);
        /* the roof's lines: a ridge (with its hips), a lean-to's high side, a parapet */
        const float mx = 0.5f * (v->x0 + v->x1), mz = 0.5f * (v->z0 + v->z1);
        if (v->roof == HR_GABLE || v->roof == HR_HIP) {
            const float h = v->roof == HR_HIP ? 0.5f * (v->ridgeX ? v->z1 - v->z0 : v->x1 - v->x0) : 0.0f;
            if (v->ridgeX) {
                line(im, V, v->x0 + h, mz, v->x1 - h, mz, 0x200808, 2);
                if (h > 0.0f) {
                    line(im, V, v->x0, v->z0, v->x0 + h, mz, 0x200808, 1); line(im, V, v->x0, v->z1, v->x0 + h, mz, 0x200808, 1);
                    line(im, V, v->x1, v->z0, v->x1 - h, mz, 0x200808, 1); line(im, V, v->x1, v->z1, v->x1 - h, mz, 0x200808, 1);
                }
            } else {
                line(im, V, mx, v->z0 + h, mx, v->z1 - h, 0x200808, 2);
                if (h > 0.0f) {
                    line(im, V, v->x0, v->z0, mx, v->z0 + h, 0x200808, 1); line(im, V, v->x1, v->z0, mx, v->z0 + h, 0x200808, 1);
                    line(im, V, v->x0, v->z1, mx, v->z1 - h, 0x200808, 1); line(im, V, v->x1, v->z1, mx, v->z1 - h, 0x200808, 1);
                }
            }
        } else if (v->roof == HR_LEAN) {
            const float a = 0.12f;
            if (v->high == HSIDE_N) line(im, V, v->x0, v->z1 - a, v->x1, v->z1 - a, 0x200808, 2);
            if (v->high == HSIDE_S) line(im, V, v->x0, v->z0 + a, v->x1, v->z0 + a, 0x200808, 2);
            if (v->high == HSIDE_E) line(im, V, v->x0 + a, v->z0, v->x0 + a, v->z1, 0x200808, 2);
            if (v->high == HSIDE_W) line(im, V, v->x1 - a, v->z0, v->x1 - a, v->z1, 0x200808, 2);
        } else if (v->parapet) {
            const float a = 0.35f;
            line(im, V, v->x0 + a, v->z0 + a, v->x1 - a, v->z0 + a, 0x605A54, 1); line(im, V, v->x0 + a, v->z1 - a, v->x1 - a, v->z1 - a, 0x605A54, 1);
            line(im, V, v->x0 + a, v->z0 + a, v->x0 + a, v->z1 - a, 0x605A54, 1); line(im, V, v->x1 - a, v->z0 + a, v->x1 - a, v->z1 - a, 0x605A54, 1);
        }
        if (v->parapet == 1) line(im, V, v->x0, v->z0 + 0.1f, v->x1, v->z0 + 0.1f, 0xE0D8C8, 2);
    }
    for (int i = 0; i < g->nparty; ++i) line(im, V, g->party[i].x, g->party[i].z0, g->party[i].x, g->party[i].z1, 0x000000, 2);
    for (int i = 0; i < g->nchim; ++i) {
        const HChimney *c = &g->chim[i];
        fill_rect(im, V, c->x - 0.5f * c->w, c->z - 0.5f * c->d, c->x + 0.5f * c->w, c->z + 0.5f * c->d, 0x501010);
    }
    for (int i = 0; i < g->ndoor; ++i) {
        const HDoor *d = &g->door[i];
        line(im, V, d->x - 0.5f * d->width, d->z, d->x + 0.5f * d->width, d->z, 0xFF2020, 3);
    }
    for (int i = 0; i < g->nbound; ++i) {
        const HBound *b = &g->bound[i];
        if (b->kind == HB_NONE) continue;
        const uint32_t c = b->kind == HB_WALL ? 0xE0D8C0 : b->kind == HB_HEDGE ? 0x1C4018 : b->kind == HB_RAILING ? 0x303040 : 0x8A6030;
        line(im, V, b->x0, b->z0, b->x1, b->z1, c, b->kind == HB_HEDGE ? 4 : 2);
    }
}

/* ---------------------------------------------------------------------------
 * The survey
 * ------------------------------------------------------------------------- */

typedef struct Stats {
    int houses, units, levels[4], empty, invalid, nondet, repairs, fallback;
    int roofs[HR_COUNT], porch[HP_COUNT], bays, canted, bay2, garages, extensions, outriggers, chimneys, sheds, cars, trees;
    int bound[HB_COUNT], storeys[HOME_STOREYS_MAX + 1];
    double ms;
} Stats;

static void survey(const HGraph *g, Stats *st) {
    st->houses++;
    st->units += g->nunit;
    st->levels[g->level & 3]++;
    st->repairs += g->repairs;
    if (g->empty) { st->empty++; return; }
    for (int i = 0; i < g->nvol; ++i) {
        const HVol *v = &g->vol[i];
        if (v->role <= HV_ROW) { st->roofs[v->roof]++; st->storeys[v->storeys <= HOME_STOREYS_MAX ? v->storeys : 0]++; }
        if (v->role == HV_PORCH) st->porch[v->kind % HP_COUNT]++;
        if (v->role == HV_BAY) { st->bays++; st->canted += v->kind == HBAY_CANTED; st->bay2 += v->storeys == 2; }
        if (v->role == HV_WING && v->kind == HWING_GARAGE) st->garages++;
        if (v->role == HV_EXTENSION) st->extensions++;
        if (v->role == HV_OUTRIGGER) st->outriggers++;
    }
    st->chimneys += g->nchim;
    for (int i = 0; i < g->nsite; ++i) {
        st->sheds += g->site[i].kind == HE_SHED;
        st->cars += g->site[i].kind == HE_CAR;
        st->trees += g->site[i].kind == HE_TREE;
    }
    for (int i = 0; i < g->nbound; ++i)
        if (g->bound[i].role == HBR_FRONT) st->bound[g->bound[i].kind % HB_COUNT]++;
}

/* The rules bite: a valid house broken one rule at a time must be rejected with that rule's tag. */
enum { BITE_COUNT = 18 };
static const char *const BITE_TAG[BITE_COUNT] = { "chimney mid-slope", "front garden", "rear garden", "span side", "overlap", "path crosses",
                                                  "side clearance", "door width", "pitch", "party wall", "boundary", "porch", "recess", "shop",
                                                  "balcony", "gate", "kiosk", "insert" };
static int find_main(const HGraph *g) {
    for (int i = 0; i < g->nvol; ++i)
        if (g->vol[i].role <= HV_ROW) return i;
    return -1;
}
/* Breaks rule k on g; 0 if this house has nothing to break it with. */
static int bite(HGraph *g, int k) {
    const int mi = find_main(g);
    if (mi < 0) return 0;
    HVol *m = &g->vol[mi];
    const int pitched = m->roof == HR_GABLE || m->roof == HR_HIP;
    switch (k) {
    case 0: if (!g->nchim || !pitched) return 0;
            g->chim[0].on = HC_RIDGE; if (m->ridgeX) g->chim[0].z = m->z0 + 0.25f * (m->z1 - m->z0); else g->chim[0].x = m->x0 + 0.25f * (m->x1 - m->x0);
            return 1;
    case 1: m->z0 = home_style_street(g->style) ? -0.5f : home_yard(g->region)->frontMin - 0.5f; return 1;
    case 2: m->z1 = g->unit[0].depth - (home_yard(g->region)->rearMin - 1.0f); return 1;
    case 3: if (!pitched || fabsf((m->x1 - m->x0) - (m->z1 - m->z0)) < 0.5f) return 0; m->ridgeX = !m->ridgeX; return 1;
    case 4: for (int i = 0; i < g->nvol && g->nvol < HG_MAX_VOL; ++i)
                if (g->vol[i].role == HV_BAY || g->vol[i].role == HV_EXTENSION || g->vol[i].role == HV_WING) { g->vol[g->nvol] = g->vol[i]; g->vol[g->nvol].x0 += 0.3f; g->vol[g->nvol++].x1 += 0.3f; return 1; }
            return 0;
    case 5: if (!g->ndoor || g->door[0].path < 0) return 0; g->site[g->door[0].path].z1 = m->z0 + 1.0f; return 1;
    case 6: if (g->arch != HOME_DETACHED) return 0; m->x0 = g->unit[0].x0 + 0.5f * home_yard(g->region)->side; return 1;
    case 7: if (!g->ndoor) return 0; g->door[0].width = 0.8f; return 1;
    case 8: if (!pitched) return 0; m->pitch = fminf(15.0f, home_style_min_pitch(g->style) - 5.0f); return 1;   /* (HM5n2a: the craftsman's porches go to 15, the mid-century's gable to 12) */
    case 9: if (!g->nparty) return 0; g->party[0].x += 0.5f; return 1;
    case 10: if (g->nbound >= HG_MAX_BOUND) return 0;
             { HBound *b = &g->bound[g->nbound++]; memset(b, 0, sizeof(*b)); b->kind = HB_FENCE; b->role = HBR_SIDE;
               b->x0 = b->x1 = 0.5f * (m->x0 + m->x1); b->z0 = 0.0f; b->z1 = g->unit[0].depth; b->h = 1.5f; }
             return 1;
    case 12: for (int i = 0; i < g->nvol; ++i)   /* a recess run through to the back of its main (HM5e1) */
                 if (g->vol[i].role == HV_PORCH && home_porch_recessed(g->vol[i].kind)) { g->vol[i].z1 = m->z1 - 1.0f; return 1; }
             return 0;
    case 14: if (!g->nbalc) return 0;   /* a balcony run up to its party wall (HM5e2) */
             { float s0, bw; const int nb = home_front_bays(g, g->balc[0].vol, g->balc[0].unit, &s0, &bw); if (nb <= 0) return 0;
               g->balc[0].x1 = s0 + bw * (float)nb; }
             return 1;
    case 15: for (int i = 0; i < g->ngate; ++i)   /* a gate moved into its front wall (HM5e3) */
                 for (int j = 0; j < g->nbound; ++j) {
                     const HBound *b = &g->bound[j];
                     if (b->unit != g->gate[i].unit || b->role != HBR_FRONT || b->kind == HB_NONE || fabsf(b->x1 - b->x0) < 0.6f) continue;
                     g->gate[i].x = 0.5f * (b->x0 + b->x1);
                     return 1;
                 }
             return 0;
    case 16: for (int i = 0; i < g->nsite; ++i)   /* a gate kiosk run back into the house (HM5e3) */
                 if (g->site[i].kind == HE_KIOSK) { g->site[i].z1 = m->z0 + 0.5f; return 1; }
             return 0;
    case 17: for (int i = 0; i < g->nins; ++i) {   /* an insertion run up to its party wall (HM5c2): a box, a rounded bay, a frame
                                                       or a strip (fins and hexagons are laid out from the bays, not its ends) */
                 HInsert *in = &g->ins[i];
                 if (in->kind == HI_FINS || (in->kind == HI_HEX && in->shape == HIS_HONEYCOMB)) continue;
                 float s0, bw;
                 const int nb = home_front_bays(g, in->vol, in->unit, &s0, &bw);
                 if (nb <= 0) return 0;
                 /* a stair is laid out from its door: moved along until it passes the slice's end (HM5c2c1) */
                 /* (whichever wall it stands against: pushed off the end of its run) */
                 if (in->kind == HI_STAIRS) { const float by = in->x1 - in->x0 + 30.0f; in->door += by; in->x0 += by; in->x1 += by; return 1; }
                 /* (an unfinished storey stands on its whole slice already: run past it) */
                 if (in->kind == HI_UNFINISHED) { in->x1 += 0.6f; return 1; }
                 /* (HM5n3b2: a dormer through a side slope runs along it: on past the main's back) */
                 if (home_wall_side(in->wall)) { in->x1 = g->vol[in->vol].z1 + 0.5f; return 1; }
                 /* (HM10b3a: a design's tower may pass the end wall by the eaves' reach: run past that) */
                 if (in->design) { const float sh = g->vol[in->vol].x1 + COL_EXT_MAX + 0.3f - in->x1; in->x0 += sh; in->x1 += sh; return 1; }
                 in->x1 = s0 + bw * (float)nb;
                 return 1;
             }
             return 0;
    case 13: for (int k = 0; k < g->nunit; ++k)   /* a shop front over its door (HM5e1) */
                 if (g->unit[k].door >= 0) { const HDoor *d = &g->door[g->unit[k].door]; g->unit[k].shopX0 = d->x - 1.0f; g->unit[k].shopX1 = d->x + 1.0f; return 1; }
             return 0;
    default: if (home_door_insert(g, 0) >= 0 || home_door_balcony(g, 0) >= 0) return 0;   /* a box or a balcony over the door shelters it too */
             for (int i = 0; i < g->nvol; ++i)
                 if (g->vol[i].role == HV_PORCH && g->vol[i].unit == 0) { g->vol[i].x0 = g->vol[i].x1 - 0.32f; return 1; }   /* (0.3 itself rounds under "shape"'s 0.3 on some) */
             return 0;
    }
}

/* ---------------------------------------------------------------------------
 * The bodies against their sheets' panel 1 (HM5e1; ~/.claude/plans/residential-buildings.md "HM5e"): per style, over
 * every archetype, the share of units with each body feature, and the checks the sheets ask for
 * ------------------------------------------------------------------------- */

typedef struct Body {
    long units, storeys, tall, flat, bays, bayFull, street, arcade, pilotis, shop, arched, uneven;
    long capped;   /* HM5d2: bays under pyramid caps */
} Body;
static Body g_body[HS_COUNT];

static void survey_body(const HGraph *g) {
    if (g->empty) return;
    Body *b = &g_body[g->style];
    const int mi = find_main(g);
    if (mi < 0) return;
    const HVol *m = &g->vol[mi];
    for (int u = 0; u < g->nunit; ++u) {
        HVol tmp;
        const HVol *uv = home_unit_vol(g, mi, u, &tmp);
        b->units++;
        b->storeys += uv->storeys;
        b->tall += uv->storeys >= 3;
        b->flat += m->roof == HR_FLAT;
        b->street += m->z0 < 0.05f;
        b->shop += g->unit[u].shopX1 > g->unit[u].shopX0;
        b->uneven += g->unit[u].storeys != 0;
        if (g->unit[u].door >= 0) b->arched += g->door[g->unit[u].door].arch != 0;
    }
    for (int i = 0; i < g->nvol; ++i) {
        const HVol *v = &g->vol[i];
        if (v->role == HV_BAY) { b->bays++; b->bayFull += v->storeys >= m->storeys; b->capped += home_bay_capped(v); }
        if (v->role == HV_PORCH && v->kind == HP_ARCADE) b->arcade++;
        if (v->role == HV_PORCH && v->kind == HP_PILOTIS) b->pilotis++;
    }
}

/* The balconies by style (HM5e2): a unit's share with any, balconies a unit, and the kinds; checked against the sheets'
 * panel 1 (the styles whose sheets show none must have none) */
typedef struct Balc { long units, with, n, kind[HBK_COUNT], storeys; } Balc;
static Balc g_balc[HS_COUNT];
static void survey_balc(const HGraph *g) {
    if (g->empty) return;
    Balc *b = &g_balc[g->style];
    b->units += g->nunit;
    for (int u = 0; u < g->nunit; ++u) {
        int any = 0;
        for (int i = 0; i < g->nbalc; ++i) any |= g->balc[i].unit == u;
        for (int i = 0; i < g->nins; ++i) any |= g->ins[i].unit == u && g->ins[i].took;   /* HM5c2: built with them, taken in since */
        b->with += any;
    }
    for (int i = 0; i < g->nbalc; ++i) { b->n++; b->kind[g->balc[i].kind % HBK_COUNT]++; b->storeys += g->balc[i].storey; }
}
static int balc_check(void) {
    static const struct { const char *style; float with0; int kind; } WANT[] = {
        { "georgian", 0.5f, HBK_BALCONETTE }, { "townhouse", 0.6f, HBK_SLAB }, { "villa:seu", 0.45f, HBK_SLAB }, { "china", 0.2f, HBK_SLAB },
        { "korea", 0.6f, HBK_GLAZED }, { "linkhouse", 0.3f, HBK_SLAB }, { "rcc", 0.5f, HBK_SLAB }, { "selfbuilt", 0.4f, HBK_SLAB },
        { "villa:mena", 0.5f, HBK_LOGGIA }, { "walled", 0.25f, HBK_VERANDA },
        { "colonial", 0.3f, HBK_SLAB },   /* (HM5b2c: the two-storey rows' timber balcony, panels 2 and 5) */
        { "spanish", 0.08f, HBK_SLAB },   /* (HM5n3a: an iron balcony at one upper window of a two-storey house, panels 2, 3) */
    };
    int failures = 0;
    printf("\nthe balconies by style (HM5e2, against the sheets' panel 1): units with any, balconies a unit, kinds\n");
    printf("  %-11s %6s %5s %6s %10s %5s %6s %6s %7s %8s\n", "style", "units", "with", "a unit", "balconette", "slab", "glazed", "loggia", "veranda", "storey");
    for (int st = 0; st < HS_COUNT; ++st) {
        const Balc *b = &g_balc[st];
        if (!b->units) continue;
        const double U = (double)b->units, N = b->n ? (double)b->n : 1.0;
        printf("  %-11s %6ld %5.2f %6.2f %10.2f %5.2f %6.2f %6.2f %7.2f %8.2f\n", home_style_name(st), b->units, b->with / U, b->n / U,
               b->kind[0] / N, b->kind[1] / N, b->kind[2] / N, b->kind[3] / N, b->kind[4] / N, b->storeys / N);
    }
    for (int st = 0; st < HS_COUNT; ++st) {
        const Balc *b = &g_balc[st];
        if (b->units < 200) continue;
        int want = -1;
        for (size_t k = 0; k < sizeof(WANT) / sizeof(WANT[0]); ++k)
            if (home_style_find(-1, WANT[k].style) == st) want = (int)k;
        const double with = b->with / (double)b->units;
        if (want < 0) {
            if (b->n) { printf("FAIL: %s has balconies its sheet doesn't show\n", home_style_name(st)); failures++; }
            continue;
        }
        if (with < WANT[want].with0) { printf("FAIL: %s: balconies on %.0f%% of units (its sheet: %.0f%% at least)\n", WANT[want].style, 100.0 * with, 100.0 * WANT[want].with0); failures++; }
        else if (b->kind[WANT[want].kind] * 2 < b->n) { printf("FAIL: %s: its sheet's %s on only %ld of %ld\n", WANT[want].style, home_balcony_name(WANT[want].kind), b->kind[WANT[want].kind], b->n); failures++; }
    }
    printf("the balconies: %d short of their sheets\n", failures);
    return failures;
}

/* The boundaries by style (HM5e3): a unit's share with a front boundary built, by kind and top; the gates' kinds; the
 * walls' mean height; gatehouses, kiosks, razor wire, lamps, stoop rails. Checked against the sheets' panel 1 (the
 * plan's boundary column). */
typedef struct Bnd {
    long units, drawn, kind[HB_COUNT], top[HBT_COUNT], gates, gate[HGK_COUNT], gatehouse, pathGates, kiosks, rows, razor, lamps, stoop, any;
    double height; long nh;
} Bnd;
static Bnd g_bnd[HS_COUNT];
static void survey_bound(const HGraph *g) {
    if (g->empty) return;
    Bnd *b = &g_bnd[g->style];
    b->rows++;
    b->units += g->nunit;
    b->any += g->bset.drawn;
    b->razor += g->bset.razor;
    b->lamps += g->bset.lamps;
    b->stoop += g->bset.stoopRail;
    for (int u = 0; u < g->nunit; ++u) {
        int kind = -1, top = 0;
        for (int i = 0; i < g->nbound; ++i) {
            const HBound *bd = &g->bound[i];
            if (bd->unit != u || bd->role != HBR_FRONT || !home_bound_drawn(g, bd)) continue;
            kind = bd->kind; top = bd->top;
            b->height += bd->h + bd->th; b->nh++;
        }
        if (kind < 0) continue;
        b->drawn++; b->kind[kind]++; b->top[top]++;
    }
    for (int i = 0; i < g->ngate; ++i) {
        const HGate *gt = &g->gate[i];
        if (!gt->drive) b->pathGates++;
        if (gt->kind == HGK_OPEN) continue;
        b->gates++; b->gate[gt->kind % HGK_COUNT]++;
        b->gatehouse += gt->house != 0;
    }
    for (int i = 0; i < g->nsite; ++i) b->kiosks += g->site[i].kind == HE_KIOSK;
}
static int bound_check(void) {
    /* style, the share of units with a front built at least, its kind (-1 any) on 60% of those and its top (-1 any) on
     * top0 of them, the gate kind half the gates should be (-1 any), the walls' mean height at least */
    static const struct { const char *style; float drawn0; int kind, top; float top0; int gate; float h0; } WANT[] = {
        { "rowhouse",   0.85f, HB_RAILING, HBT_SPEAR,  0.8f, HGK_IRON,    0.0f },
        { "victorian",  0.85f, -1,         HBT_SPEAR,  0.6f, HGK_IRON,    0.0f },
        { "georgian",   0.85f, HB_RAILING, HBT_SPEAR,  0.8f, HGK_IRON,    0.0f },
        { "tenement",   0.85f, HB_RAILING, HBT_SPEAR,  0.8f, HGK_IRON,    0.0f },   /* HM5d2: area railings */
        { "interwar",   0.85f, HB_WALL,    -1,         0.0f, HGK_IRON,    0.0f },
        { "postwar",    0.85f, HB_WALL,    -1,         0.0f, HGK_IRON,    0.0f },
        { "villa:seu",  0.85f, HB_WALL,    HBT_IRON,   0.5f, HGK_IRON,    0.0f },
        { "japan",      0.85f, HB_FENCE,   HBT_MESH,   0.6f, HGK_MESH,    0.0f },
        { "china",      0.85f, HB_WALL,    -1,         0.0f, HGK_PLANK,   1.9f },
        { "korea",      0.6f,  HB_WALL,    -1,         0.0f, -1,          0.0f },
        { "linkhouse",  0.85f, HB_FENCE,   HBT_STEEL,  0.8f, HGK_STEEL,   0.0f },
        { "rcc",        0.85f, HB_WALL,    -1,         0.0f, -1,          0.0f },
        { "bungalow",   0.85f, HB_WALL,    HBT_RINGS,  0.6f, HGK_IRON,    0.0f },
        { "villa:mena", 0.85f, HB_WALL,    -1,         0.0f, HGK_PIERCED, 1.8f },
        { "block",      0.6f,  HB_WALL,    HBT_BREEZE, 0.6f, HGK_SHEET,   0.0f },
        { "walled",     0.85f, HB_WALL,    -1,         0.0f, HGK_SHEET,   2.0f },
        /* HM5n3a: North America's (the triple-decker's none: its sheet's fronts are open) */
        { "craftsman",  0.7f,  HB_WALL,    -1,         0.0f, -1,          0.6f },   /* rubble retaining walls */
        { "spanish",    0.65f, HB_WALL,    HBT_SLOTS,  0.4f, HGK_IRON,    0.0f },   /* slotted stucco, the gateway's iron */
        { "midcentury", 0.35f, HB_WALL,    -1,         0.0f, -1,          0.0f },   /* breeze screens, planters */
        { "buildercolonial", 0.3f, HB_WALL, -1,        0.0f, -1,          0.0f },   /* planter walls */
    };
    int failures = 0;
    printf("\nthe boundaries by style (HM5e3, against the sheets' panel 1): units with a front built, its kinds and tops, gates\n");
    printf("  %-11s %6s %5s %5s %5s %5s %5s %5s %5s %5s %5s %5s %5s %5s %6s %5s %5s %5s %5s\n", "style", "units", "built", "wall", "fence", "rail",
           "iron", "spear", "steel", "mesh", "brze", "rings", "high", "gates", "ghouse", "kiosk", "razor", "lamps", "stoop");
    for (int st = 0; st < HS_COUNT; ++st) {
        const Bnd *b = &g_bnd[st];
        if (!b->units) continue;
        const double U = (double)b->units, D = b->drawn ? (double)b->drawn : 1.0, R = (double)b->rows;
        printf("  %-11s %6ld %5.2f %5.2f %5.2f %5.2f %5.2f %5.2f %5.2f %5.2f %5.2f %5.2f %5.2f %5.2f %6.2f %5.2f %5.2f %5.2f %5.2f\n", home_style_name(st), b->units,
               b->drawn / U, b->kind[HB_WALL] / D, b->kind[HB_FENCE] / D, b->kind[HB_RAILING] / D, b->top[HBT_IRON] / D, b->top[HBT_SPEAR] / D,
               b->top[HBT_STEEL] / D, b->top[HBT_MESH] / D, b->top[HBT_BREEZE] / D, b->top[HBT_RINGS] / D, b->nh ? b->height / b->nh : 0.0,
               b->gates / U, b->pathGates ? (double)b->gatehouse / b->pathGates : 0.0, b->kiosks / R, b->razor / R, b->lamps / R, b->stoop / R);
    }
    for (int st = 0; st < HS_COUNT; ++st) {
        const Bnd *b = &g_bnd[st];
        if (b->units < 200) continue;
        int want = -1;
        for (size_t k = 0; k < sizeof(WANT) / sizeof(WANT[0]); ++k)
            if (home_style_find(-1, WANT[k].style) == st) want = (int)k;
        if (want < 0) {
            if (b->drawn) { printf("FAIL: %s builds front boundaries its sheet doesn't show (or has no sheet)\n", home_style_name(st)); failures++; }
            continue;
        }
        const double U = (double)b->units, D = b->drawn ? (double)b->drawn : 1.0;
        char why[160] = "";
        if (b->drawn / U < WANT[want].drawn0) snprintf(why, sizeof(why), "a front built on %.0f%% of units", 100.0 * b->drawn / U);
        else if (WANT[want].kind >= 0 && b->kind[WANT[want].kind] / D < 0.6) snprintf(why, sizeof(why), "%s on %.0f%% of fronts", home_bound_name(WANT[want].kind), 100.0 * b->kind[WANT[want].kind] / D);
        else if (WANT[want].top >= 0 && b->top[WANT[want].top] / D < WANT[want].top0) snprintf(why, sizeof(why), "%s on %.0f%% of fronts", home_top_name(WANT[want].top), 100.0 * b->top[WANT[want].top] / D);
        else if (WANT[want].gate >= 0 && b->gate[WANT[want].gate] * 2 < b->gates) snprintf(why, sizeof(why), "%s gates %ld of %ld", home_gate_name(WANT[want].gate), b->gate[WANT[want].gate], b->gates);
        else if (b->nh && b->height / b->nh < WANT[want].h0) snprintf(why, sizeof(why), "walls %.2f m high on average", b->height / b->nh);
        if (why[0]) { printf("FAIL: %s's boundaries miss its sheet: %s\n", WANT[want].style, why); failures++; }
    }
    {   /* the compound's razor wire and kiosk, China's gatehouse */
        const int w = home_style_find(-1, "walled"), c = home_style_find(-1, "china");
        if (g_bnd[w].rows >= 60 && (g_bnd[w].razor < 0.4 * g_bnd[w].rows || g_bnd[w].kiosks < 0.12 * g_bnd[w].rows)) {
            printf("FAIL: walled: razor wire on %ld of %ld rows, kiosks %ld\n", g_bnd[w].razor, g_bnd[w].rows, g_bnd[w].kiosks); failures++;
        }
        if (g_bnd[c].pathGates >= 60 && g_bnd[c].gatehouse < 0.4 * g_bnd[c].pathGates) {
            printf("FAIL: china: gatehouses over %ld of %ld path gates\n", g_bnd[c].gatehouse, g_bnd[c].pathGates); failures++;
        }
    }
    printf("the boundaries: %d short of their sheets\n", failures);
    return failures;
}

/* The insertions by style (HM5c2; the plan's "HM5c2" survey of panels 2-6): the units retrofitted (drawn, built or not) and
 * the kinds drawn; the boxes and rounded bays built (HM5c2a) and their makes, those on the ground in a bay's place, storeys
 * a one spans. Checked: three in five retrofitted on every style with a sheet, none on the rest; most of the boxes and
 * rounded bays drawn find a place; a style's boxes mostly of its table's heaviest make. */
typedef struct Ins { long units, planned, kind[HI_COUNT], wantA, gotA, want[HI_COUNT], got[HI_COUNT], built[HI_COUNT], face[HIF_COUNT], shape[HIS_COUNT], ground, storeys, n, members, mUnits;
                     /* HM5c2c1: stairs steel, with solid upstands, hung, two storeys, members, windows lost; towers with a head */
                     long stSteel, stSolid, stSide, stBack, stTwo, stMembers, stLost, stMost, twHead;
                     /* HM5c2c2: unfinished storeys on a cast deck, with every wall full, with a ladder; roof rooms as dormers, by make,
                      * rounded; the flat roofs' units (no unfinished storey) and those with stubs, and the stubs */
                     long unCast, unFull, unLadder, rmDormer, rmFace[HIF_COUNT], rmRound, flatUnits, stubUnits, stubs;
                     /* HM5n3b1: arched frames, frames centred on a porch */
                     long arch, centred;
                     /* HM5n3b2: roof rooms through a side slope (glass); towers by make, with a deck; porch stacks, rebuilt in concrete */
                     long rmSide, rmSideGlass, twFace[HIF_COUNT], twDeck, stacks, stackConc;
                     long framed, pergola, canopy; } Ins;   /* HM10 */
static Ins g_ins[HS_COUNT];
static long g_design[HS_COUNT][8], g_drums[HS_COUNT], g_breeze[HS_COUNT][2], g_dtower[HS_COUNT][7];   /* (HM10b3a: the designs' own towers, 2 and 3; HM10b3b1: 4's room; HM10b3b2: 5's arch; HM10b3b3: 6's tower) */   /* HM10b2a: a drawn style's units by their design; its drums built */
/* HM7a: what the yards are laid in, by style: the fronts', backs', paths', drives' and passages' finishes, lawns (and among the
 * well-off colonials and mid-centuries), beds and drains a unit, and the yards' sites checked inside their plots and clear of
 * the house (home_yards) */
typedef struct Yd { long units, front[YF_COUNT], rear[YF_COUNT], path[YF_COUNT], drive[YF_COUNT], pass[YF_COUNT], lawnRich, rich,
                    borders, drains, drives, bad; } Yd;
static Yd g_yd[HS_COUNT];
static void survey_yard(const HGraph *g) {
    if (g->empty) return;
    Yd *y = &g_yd[g->style];
    y->units += g->nunit;
    const int rich = g->affluence >= 0.65f;
    y->rich += rich ? g->nunit : 0;
    for (int i = 0; i < g->nsite; ++i) {
        const HSite *s = &g->site[i];
        const int f = s->fin < YF_COUNT ? s->fin : 0;
        switch (s->kind) {
        case HE_FRONT:   y->front[f]++; if (rich && f == YF_LAWN) y->lawnRich++; break;
        case HE_REAR:    y->rear[f]++; break;
        case HE_PATH:    y->path[f]++; break;
        case HE_DRIVE:   y->drive[f]++; y->drives++; break;
        case HE_PASSAGE: y->pass[f]++; break;
        case HE_BORDER:  y->borders++; break;
        case HE_DRAIN:   y->drains++; break;
        default: break;
        }
        if (s->kind == HE_BORDER || s->kind == HE_DRAIN) {
            for (int v = 0; v < g->nvol; ++v) {
                const HVol *w = &g->vol[v];
                if (w->y0 > 0.01f || (w->role == HV_PORCH && w->kind == HP_CANOPY)) continue;
                if (s->x1 > w->x0 + 0.01f && s->x0 < w->x1 - 0.01f && s->z1 > w->z0 + 0.01f && s->z0 < w->z1 - 0.01f) { y->bad++; break; }
            }
        }
    }
}
/* HM7b1b: the boundaries behind by style (the plan's table): the lines drawn behind the front as walls or by fence kind,
 * their tops (spikes, razor wire, starter bars), units with a door to their lane among those on one, passage gates; and the
 * rows with spikes by region */
typedef struct Bk { long units, laneUnits, lines, wall, fence[HFK_COUNT], crown[HCR_COUNT], doors, pgates, door[HBG_COUNT], rows, spikeRows; } Bk;
static Bk g_bk[HS_COUNT];
static long g_spReg[PLAN_REGION_COUNT][2];
static void survey_back(const HGraph *g) {
    if (g->empty || !g->bset.drawn) return;
    Bk *k = &g_bk[g->style];
    k->units += g->nunit;
    k->rows++;
    if (g->back == HPB_LANE) k->laneUnits += g->nunit;
    int spiked = 0;
    for (int i = 0; i < g->nbound; ++i) {
        const HBound *b = &g->bound[i];
        if (!home_bound_drawn(g, b)) continue;
        if (b->crown < HCR_COUNT) k->crown[b->crown]++;
        spiked |= b->crown == HCR_SPIKES;
        if (b->role == HBR_FRONT) continue;
        k->lines++;
        if (b->kind == HB_WALL) k->wall++;
        else if (b->kind == HB_FENCE && b->fence < HFK_COUNT) k->fence[b->fence]++;
    }
    for (int i = 0; i < g->nbgate; ++i) {
        if (g->bgate[i].line == HBR_REAR) k->doors++; else k->pgates++;
        if (g->bgate[i].kind < HBG_COUNT) k->door[g->bgate[i].kind]++;
    }
    k->spikeRows += spiked;
    if (g->region < PLAN_REGION_COUNT) { g_spReg[g->region][0]++; g_spReg[g->region][1] += spiked; }
}
static int back_check(void) {
    static const char *FK[HFK_COUNT] = { "-", "lap", "close", "close-timber", "board", "chain", "sheet" };
    static const char *GK[HBG_COUNT] = { "ledged", "board", "close", "chain", "sheet", "bars", "mesh", "plank", "pierced" };
    int failures = 0;
    printf("\nthe boundaries behind by style (HM7b1b, the plan's table): lines behind drawn, as walls or fences by kind; tops; doors a lane"
           " unit; passage gates a unit; the doors' kinds; rows with spikes\n");
    for (int st = 0; st < HS_COUNT; ++st) {
        const Bk *k = &g_bk[st];
        if (!k->units) continue;
        printf("  %-11s lines %.2f a unit: wall %.2f", home_style_name(st), (double)k->lines / k->units, k->lines ? (double)k->wall / k->lines : 0.0);
        for (int f = 1; f < HFK_COUNT; ++f) if (k->fence[f]) printf(" %s %.2f", FK[f], (double)k->fence[f] / k->lines);
        printf(" | razor %ld spikes %ld rebar %ld | doors %.2f a lane unit, passage gates %.2f |", k->crown[HCR_RAZOR], k->crown[HCR_SPIKES], k->crown[HCR_REBAR],
               k->laneUnits ? (double)k->doors / k->laneUnits : 0.0, (double)k->pgates / k->units);
        for (int d = 0; d < HBG_COUNT; ++d) if (k->door[d]) printf(" %s %ld", GK[d], k->door[d]);
        printf(" | spikes on %.2f of rows\n", (double)k->spikeRows / k->rows);
        /* every style draws its lines behind (but where only the front is the row's: none drawn) */
        if (k->units >= 200 && k->lines < k->units) { printf("FAIL: %s: %ld lines behind for %ld units\n", home_style_name(st), k->lines, k->units); failures++; }
        /* a lane door on most lane units */
        if (k->laneUnits >= 100 && k->doors < 0.5 * k->laneUnits) { printf("FAIL: %s: doors on %ld of %ld lane units\n", home_style_name(st), k->doors, k->laneUnits); failures++; }
    }
    printf("  spikes by region (rows with any):");
    for (int r = 0; r < PLAN_REGION_COUNT; ++r) if (g_spReg[r][0]) printf(" %s %.3f", plan_region_code(r), (double)g_spReg[r][1] / g_spReg[r][0]);
    printf("\n");
    /* the user (2026-12-08): spikes in every walled region */
    for (int r = 0; r < PLAN_REGION_COUNT; ++r)
        if (g_spReg[r][0] >= 300 && g_spReg[r][1] == 0) { printf("FAIL: no spikes in %s\n", plan_region_code(r)); failures++; }
    return failures;
}
static void yard_row(const char *what, const long *c) {
    long t = 0;
    for (int f = 0; f < YF_COUNT; ++f) t += c[f];
    printf(" %s", what);
    if (!t) { printf(" -"); return; }
    for (int f = 0; f < YF_COUNT; ++f) if (c[f]) printf(" %s %.2f", home_finish_name(f), (double)c[f] / t);
}
static int yard_check(void) {
    int failures = 0;
    printf("\nthe yards by style (HM7a): what the fronts, backs, paths, drives and passages are laid in; lawns among the well-off;"
           " beds and drains a unit\n");
    for (int st = 0; st < HS_COUNT; ++st) {
        const Yd *y = &g_yd[st];
        if (!y->units) continue;
        printf("  %-11s", home_style_name(st));
        yard_row("| front", y->front); yard_row("| back", y->rear); yard_row("| path", y->path); yard_row("| drive", y->drive);
        yard_row("| passage", y->pass);
        printf(" | lawns %.2f of the well-off | beds %.2f drains %.2f a unit\n", y->rich ? (double)y->lawnRich / y->rich : 0.0,
               (double)y->borders / y->units, (double)y->drains / y->units);
        if (y->bad) { printf("FAIL: %s: %ld beds or drains under the house\n", home_style_name(st), y->bad); failures++; }
        const int lawnStyle = st == HS_BUILDERCOLONIAL || st == HS_MIDCENTURY;
        long lawns = y->front[YF_LAWN];
        if (!lawnStyle && lawns) { printf("FAIL: %s has lawns (the colonial's and the mid-century's only)\n", home_style_name(st)); failures++; }
        if (lawnStyle && y->rich >= 200 && y->lawnRich < 0.5 * y->rich) { printf("FAIL: %s: lawns on %ld of %ld well-off units\n", home_style_name(st), y->lawnRich, y->rich); failures++; }
        if (y->units >= 200 && y->front[YF_CONCRETE] + y->front[YF_FLAGS] + y->front[YF_BLOCK] + y->front[YF_FLAGSTONE] + y->front[YF_TERRACOTTA] +
                               y->front[YF_GRAVEL] + y->front[YF_EARTH] + y->front[YF_LAWN] == 0) { printf("FAIL: %s: no front yard laid\n", home_style_name(st)); failures++; }
    }
    /* the drains at the link house's car porch (its sheet's): on most of its drives */
    const Yd *lh = &g_yd[HS_LINKHOUSE];
    if (lh->drives >= 100 && lh->drains < 0.6 * lh->drives) { printf("FAIL: linkhouse: drains on %ld of %ld drives\n", lh->drains, lh->drives); failures++; }
    return failures;
}

static void survey_ins(const HGraph *g) {
    if (g->empty) return;
    /* (HM10b2a: a style whose owners draw designs, the triple-decker's: its detached houses at levels 0-1 alone, the city's own,
     * a unit retrofitted where it drew a design, built or standing in) */
    const int drawn = home_design_drawn(g->style);
    if (drawn && (g->arch != HOME_DETACHED || g->level >= 2)) return;
    Ins *b = &g_ins[g->style];
    b->units += g->nunit;
    for (int u = 0; u < g->nunit; ++u) {
        const unsigned p = g->insPlan[u];
        b->planned += p != 0 || (drawn && g->unit[u].design);
        if (drawn) g_design[g->style][g->unit[u].design & 7]++;
        for (int k = 0; k < HI_COUNT; ++k) b->kind[k] += p >> k & 1u;
        for (int k = 0; k < HI_COUNT; ++k) {
            if (!(p >> k & 1u)) continue;
            b->want[k]++;
            int got = 0;
            for (int i = 0; i < g->nins; ++i) got |= g->ins[i].unit == u && g->ins[i].kind == k;
            b->got[k] += got;
        }
        if (!(p & (1u << HI_BOX | 1u << HI_ROUND))) continue;
        b->wantA++;
        int got = 0;
        for (int i = 0; i < g->nins; ++i) got |= g->ins[i].unit == u;
        b->gotA += got;
    }
    for (int i = 0; i < g->nins; ++i) {
        const HInsert *in = &g->ins[i];
        b->n++;
        b->built[in->kind % HI_COUNT]++;
        if (in->kind == HI_BOX) b->face[in->face % HIF_COUNT]++;
        b->ground += in->s0 == 0;
        b->storeys += in->s1 - in->s0 + 1;
        if (in->kind >= HI_FRAME && in->kind <= HI_STAIRS) b->shape[in->shape % HIS_COUNT]++;
        if (in->kind == HI_FRAME && g->unit[in->unit].door >= 0) {   /* HM5n3b1: an arch round the door, a frame centred on it */
            const HDoor *d = &g->door[g->unit[in->unit].door];
            b->arch += in->shape == HIS_ARCH;
            b->centred += in->s0 == 0 && fabsf(0.5f * (in->x0 + in->x1) - d->x) < 0.6f && in->x0 < d->x - 0.5f * d->width && in->x1 > d->x + 0.5f * d->width;
        }
        if (in->kind == HI_STAIRS) {
            HMember M[HG_MAX_MEMBERS];
            const int nm = home_insert_members(g, in, M, HG_MAX_MEMBERS), lost = home_insert_windows_lost(g, in);
            b->stSteel += in->cage; b->stSolid += in->screen && !in->cage; b->stSide += home_wall_side(in->wall); b->stBack += in->wall == HIW_BACK; b->stTwo += in->s1 - in->s0 >= 2;
            b->stMembers += nm; b->stLost += lost;
            if (lost > b->stMost) b->stMost = lost;
        }
        {   /* (HM10b4a1: the craftsman's 2 counted where its box stands on its house: home_cr_add) */
            HCrAdd A2;
            if (in->kind == HI_BOX && in->design == 2 && home_cr_add(g, in, &A2)) g_dtower[g->style][2]++;
            HCr6 A6;   /* (HM10b4a2: and its 6: home_cr6) */
            if (in->kind == HI_BOX && in->design == 6 && home_cr6(g, in, &A6)) g_dtower[g->style][6]++;
            HCr3 A3;   /* (HM10b4b: and its 3: home_cr3) */
            if (in->kind == HI_BOX && in->design == 3 && home_cr3(g, in, &A3)) g_dtower[g->style][3]++;
            HCr4 A4;   /* (and its 4: home_cr4) */
            if (in->kind == HI_BOX && in->design == 4 && home_cr4(g, in, &A4)) g_dtower[g->style][4]++;
            HCr5 A5;   /* (and its 5: home_cr5) */
            if (in->kind == HI_BOX && in->design == 5 && home_cr5(g, in, &A5)) g_dtower[g->style][5]++;
        }
        if (in->kind == HI_TOWER) {
            if (in->design >= 2 && in->design <= 4) g_dtower[g->style][in->design]++;
            {   /* (HM10b3b2: 5's counted where its arch stands: home_col_arch, its wing and its slope) */
                HColArch A5;
                if (in->design == 5 && home_col_arch(g, in, &A5)) g_dtower[g->style][5]++;
                HColPylon P6;   /* (HM10b3b3: 6's where its tower and porch stand: home_col_pylon) */
                if (in->design == 6 && home_col_pylon(g, in, &P6)) g_dtower[g->style][6]++;
            }
            b->twHead += home_tower_back(g, in) > 0.0f;
            float dx0, dz0, dx1, dz1, dy;
            b->twFace[in->face % HIF_COUNT]++; b->twDeck += home_tower_deck(g, in, &dx0, &dz0, &dx1, &dz1, &dy);   /* HM5n3b2 */
            float cy, cz0;
            b->canopy += home_tower_canopy(g, in, &dx0, &dx1, &cy, &cz0, &dz1);   /* HM10 */
        }
        if (in->kind == HI_ROOFROOM && home_wall_side(in->wall)) { b->rmSide++; b->rmSideGlass += in->face == HIF_GLASS; }
        if (home_box_framed(g, in)) {   /* HM10 */
            float pd, pt, pz;
            b->framed++; b->pergola += home_box_pergola(g, in, &pd, &pt, &pz);
        }
        if (in->kind == HI_UNFINISHED) { b->unCast += in->cage; b->unFull += in->cells == 0xFF; b->unLadder += in->screen; }
        if (in->kind == HI_ROOFROOM) { b->rmDormer += in->raised; b->rmFace[in->face % HIF_COUNT]++; b->rmRound += in->r > 0.05f; }
        if (home_insert_membered(in)) {
            HMember M[HG_MAX_MEMBERS];
            b->members += home_insert_members(g, in, M, HG_MAX_MEMBERS);
            b->mUnits++;
        }
    }
    /* HM5n3b2: the porch stacks, and those rebuilt in concrete */
    for (int i = 0; i < g->nvol; ++i) {
        if (home_porch_stack(&g->vol[i])) { b->stacks++; b->stackConc += home_stack_concrete(g, g->vol[i].unit); }
        if (g->vol[i].role == HV_WING && g->vol[i].kind == HWING_DRUM && g->style == HS_TRIPLEDECKER) g_drums[g->style]++;
        if (home_porch_stack(&g->vol[i]) && home_stack_concrete(g, g->vol[i].unit) && home_unit_design(g, g->vol[i].unit) == 2) {   /* (design 2's stacks, and those with their breeze; HM10b2b: 4's breeze is in its inner buttress's cutouts) */
            float xa, xb;
            g_breeze[g->style][0]++;
            g_breeze[g->style][1] += home_stack_breeze(g, g->vol[i].unit, &xa, &xb);
        }
    }
    /* HM5c2c2: the stubs on the flat roofs without an unfinished storey */
    int mi = -1;
    for (int i = 0; i < g->nvol && mi < 0; ++i) if (g->vol[i].role <= HV_ROW) mi = i;
    for (int u = 0; u < g->nunit && mi >= 0; ++u) {
        HVol own;
        const HVol *m = home_unit_vol(g, mi, u, &own);
        int unf = 0;
        for (int i = 0; i < g->nins; ++i) unf |= g->ins[i].unit == u && g->ins[i].kind == HI_UNFINISHED;
        if (m->roof != HR_FLAT || m->parapet != 2 || unf) continue;
        b->flatUnits++;
        float st[24][3], deck, base;
        const int n = home_stubs(g, u, st, 24, &deck, &base);
        b->stubUnits += n > 0; b->stubs += n;
    }
}
/* HM5b2d: the finishes by style (docs/residential-target.md "Finishes (HM5b2d)"): a unit's tiled front, its lower zone's
 * kind (a tile dado, a painted band, a rendered ground storey under timber), charred timber and clay walls, spalling */
typedef struct Fin { long units, front, dado, band, under, timber, clay, spalled, spall, rubble, shingle; } Fin;
static Fin g_fin[HS_COUNT];
static void survey_fin(const HGraph *g) {
    if (g->empty) return;
    Fin *b = &g_fin[g->style];
    for (int u = 0; u < g->nunit; ++u) {
        HFinish f;
        home_finish(g, u, &f);
        b->units++;
        b->front += f.frontFin == HW_TILE;
        b->dado += f.zoneFin == HW_TILE;
        b->band += f.zoneFin == HW_RENDER && f.wall != HW_TIMBER;
        b->under += f.zoneFin == HW_RENDER && f.wall == HW_TIMBER;
        b->timber += f.wall == HW_TIMBER;
        b->clay += f.wall == HW_CLAY;
        b->spalled += f.spall > 0;
        b->spall += f.spall;
        b->rubble += f.zoneFin == HW_RUBBLE;   /* (HM5n2a: a raised rubble basement) */
        b->shingle += f.wall == HW_SHINGLE;
    }
}
static int fin_check(void) {
    /* the shares the plan sets (about 0.8 of each), on the styles that take them */
    static const struct { int style; const char *what; double min, max; } WANT[] = {
        { HS_TOWNHOUSE, "front", 0.18, 0.40 }, { HS_TOWNHOUSE, "dado", 0.15, 0.35 }, { HS_SHOPHOUSE, "dado", 0.45, 0.85 },
        { HS_MENA_VILLA, "dado", 0.2, 0.4 }, { HS_COURTYARD, "dado", 0.2, 0.4 }, { HS_JAPAN, "timber", 0.22, 0.38 },
        { HS_SELFBUILT, "clay", 0.28, 0.45 }, { HS_SELFBUILT, "spalled", 0.4, 0.62 }, { HS_COLONIAL, "band", 0.65, 0.9 },
        { HS_COLONIAL, "spalled", 0.99, 1.0 }, { HS_BLOCK, "band", 0.35, 0.6 }, { HS_RCC, "band", 0.25, 0.5 },
        { HS_CRAFTSMAN, "rubble", 0.99, 1.0 }, { HS_CRAFTSMAN, "shingle", 0.45, 0.75 },   /* HM5n2a */
        { HS_TRIPLEDECKER, "rubble", 0.45, 0.75 }, { HS_TRIPLEDECKER, "shingle", 0.45, 0.75 },   /* HM5n2c */
    };
    int failures = 0;
    printf("\nthe finishes by style (HM5b2d): a unit's share with a tiled front, a tile dado, a painted band, a rendered ground storey\n"
           "under timber, charred timber walls, clay walls, spalled render (and its mean, 0-7, where spalled)\n");
    printf("  %-11s %6s %6s %6s %6s %6s %6s %6s %6s %5s %6s %6s\n", "style", "units", "front", "dado", "band", "under", "timber", "clay", "spall", "mean",
           "rubble", "shingl");
    for (int st = 0; st < HS_COUNT; ++st) {
        const Fin *b = &g_fin[st];
        if (!b->units) continue;
        const double U = (double)b->units;
        printf("  %-11s %6ld %6.2f %6.2f %6.2f %6.2f %6.2f %6.2f %6.2f %5.1f %6.2f %6.2f\n", home_style_name(st), b->units, b->front / U, b->dado / U, b->band / U,
               b->under / U, b->timber / U, b->clay / U, b->spalled / U, b->spalled ? (double)b->spall / b->spalled : 0.0, b->rubble / U, b->shingle / U);
    }
    for (size_t k = 0; k < sizeof(WANT) / sizeof(WANT[0]); ++k) {
        const Fin *b = &g_fin[WANT[k].style];
        const double U = b->units ? (double)b->units : 1.0;
        const char *w = WANT[k].what;
        const double v = (strcmp(w, "front") == 0 ? b->front : strcmp(w, "dado") == 0 ? b->dado : strcmp(w, "band") == 0 ? b->band :
                          strcmp(w, "timber") == 0 ? b->timber : strcmp(w, "clay") == 0 ? b->clay : strcmp(w, "rubble") == 0 ? b->rubble :
                          strcmp(w, "shingle") == 0 ? b->shingle : b->spalled) / U;
        if (v < WANT[k].min || v > WANT[k].max) {
            printf("FAIL: %s's %s on %.2f of its units, not %.2f-%.2f\n", home_style_name(WANT[k].style), w, v, WANT[k].min, WANT[k].max);
            failures++;
        }
    }
    /* none where no sheet shows one */
    for (int st = 0; st < HS_COUNT; ++st) {
        const Fin *b = &g_fin[st];
        const int tiles = st == HS_TOWNHOUSE || st == HS_SHOPHOUSE || st == HS_MENA_VILLA || st == HS_COURTYARD;
        if (!tiles && (b->front || b->dado)) { printf("FAIL: %s wears tiles its sheet never shows\n", home_style_name(st)); failures++; }
        if (st != HS_JAPAN && b->timber) { printf("FAIL: %s wears charred timber\n", home_style_name(st)); failures++; }
        if (st != HS_SELFBUILT && b->clay) { printf("FAIL: %s wears bare clay\n", home_style_name(st)); failures++; }
        if (st != HS_CRAFTSMAN && st != HS_TRIPLEDECKER && b->rubble) { printf("FAIL: %s stands on a rubble basement\n", home_style_name(st)); failures++; }
        if (st != HS_CRAFTSMAN && st != HS_TRIPLEDECKER && b->shingle) { printf("FAIL: %s wears cedar shingles\n", home_style_name(st)); failures++; }
    }
    return failures;
}

static int ins_check(void) {
    int failures = 0;
    printf("\nthe insertions by style (HM5c2, against the sheets' panels 2-6): retrofitted (drawn), kinds drawn a retrofitted unit;\n"
           "boxes and rounded bays (HM5c2a) found a place, built a unit, boxes' makes, on the ground, storeys\n");
    printf("  %-11s %6s %5s %5s %5s %5s %5s %5s %5s %5s %5s %5s %5s | %5s %5s %5s %5s %5s %5s %5s %5s %5s\n", "style", "units", "retro", "box", "round", "frame",
           "hex", "fins", "scrn", "stair", "tower", "unfin", "room", "found", "boxes", "round", "conc", "glass", "scrn", "cont", "groun", "strys");
    for (int st = 0; st < HS_COUNT; ++st) {
        const Ins *b = &g_ins[st];
        if (!b->units) continue;
        const double U = (double)b->units, R = b->planned ? (double)b->planned : 1.0, N = b->n ? (double)b->n : 1.0;
        const double B = b->built[HI_BOX] ? (double)b->built[HI_BOX] : 1.0;
        printf("  %-11s %6ld %5.2f", home_style_name(st), b->units, b->planned / U);
        for (int k = 0; k < HI_COUNT; ++k) printf(" %5.2f", b->kind[k] / R);
        printf(" | %5.2f %5.2f %5.2f %5.2f %5.2f %5.2f %5.2f %5.2f %5.2f\n", b->wantA ? (double)b->gotA / b->wantA : 0.0, b->built[HI_BOX] / U, b->built[HI_ROUND] / U,
               b->face[HIF_CONCRETE] / B, b->face[HIF_GLASS] / B, b->face[HIF_SCREEN] / B, b->face[HIF_CONTAINER] / B, b->ground / N, b->storeys / N);
    }
    /* HM5c2b: frames, hexagons, fins and screen strips: of the units drawing each, the share that found a place; their forms */
    printf("\nHM5c2b's kinds: found a place (of the units drawing it) and built a unit; forms built; members an insertion\n");
    printf("  %-11s %11s %11s %11s %11s | forms\n", "style", "frame", "hex", "fins", "screen");
    for (int st = 0; st < HS_COUNT; ++st) {
        const Ins *b = &g_ins[st];
        if (!b->units || !home_retrofit_style(st)) continue;
        printf("  %-11s", home_style_name(st));
        for (int k = HI_FRAME; k <= HI_SCREEN; ++k) {
            if (b->want[k]) printf("  %4.2f %4.2f", (double)b->got[k] / b->want[k], b->built[k] / (double)b->units);
            else printf("  %9s", "-");
        }
        printf(" |");
        for (int s = 0; s < HIS_COUNT; ++s) if (b->shape[s]) printf(" %s %ld", home_insert_shape_name(s), b->shape[s]);
        if (b->mUnits) printf(" (%.0f members)", (double)b->members / b->mUnits);
        printf("\n");
    }
    /* HM5c2c1: stairs and stair towers */
    printf("\nHM5c2c1's kinds: found a place (of the units drawing it) and built a unit; stairs: dog-legs, steel, solid upstands, against\n"
           "a side, the back, two storeys, members a stair, windows a stair costs on its wall (and the most); towers: with a head\n");
    printf("  %-11s %11s %6s %6s %6s %6s %6s %6s %6s %5s %10s | %11s %5s\n", "style", "stairs", "dog", "steel", "solid", "side", "back", "two", "membs", "lost",
           "(most)", "towers", "head");
    for (int st = 0; st < HS_COUNT; ++st) {
        const Ins *b = &g_ins[st];
        if (!b->units || !home_retrofit_style(st) || (!b->want[HI_STAIRS] && !b->want[HI_TOWER])) continue;
        const double S = b->built[HI_STAIRS] ? (double)b->built[HI_STAIRS] : 1.0, T = b->built[HI_TOWER] ? (double)b->built[HI_TOWER] : 1.0;
        printf("  %-11s", home_style_name(st));
        if (b->want[HI_STAIRS]) printf("  %4.2f %4.2f %6.2f %6.2f %6.2f %6.2f %6.2f %6.2f %6.1f %5.2f %10ld", (double)b->got[HI_STAIRS] / b->want[HI_STAIRS],
                                       b->built[HI_STAIRS] / (double)b->units, b->shape[HIS_DOGLEG] / S, b->stSteel / S, b->stSolid / S, b->stSide / S, b->stBack / S,
                                       b->stTwo / S, b->stMembers / S, b->stLost / S, b->stMost);
        else printf("  %9s %6s %6s %6s %6s %6s %6s %6s %5s %10s", "-", "", "", "", "", "", "", "", "", "");
        if (b->want[HI_TOWER]) printf(" | %4.2f %4.2f %5.2f\n", (double)b->got[HI_TOWER] / b->want[HI_TOWER], b->built[HI_TOWER] / (double)b->units, b->twHead / T);
        else printf(" | %11s\n", "-");
    }
    /* HM5c2c2: unfinished storeys and roof rooms; the stubs on the flat roofs (RCC and self-built panel 1) */
    printf("\nHM5c2c2's kinds: found a place (of the units drawing it) and built a unit; unfinished: on a cast deck, every wall full,\n"
           "a ladder; rooms: dormers, makes, rounded; stubs: the flat roofs' units with them, stubs a unit with them\n");
    printf("  %-11s %11s %5s %5s %5s | %11s %5s %5s %5s %5s %5s %5s | %11s\n", "style", "unfinished", "cast", "full", "ladr", "rooms", "dorm",
           "conc", "glass", "scrn", "cont", "round", "stubs");
    for (int st = 0; st < HS_COUNT; ++st) {
        const Ins *b = &g_ins[st];
        if (!b->units || !home_retrofit_style(st) || (!b->want[HI_UNFINISHED] && !b->want[HI_ROOFROOM] && !b->stubUnits)) continue;
        const double Un = b->built[HI_UNFINISHED] ? (double)b->built[HI_UNFINISHED] : 1.0, Rm = b->built[HI_ROOFROOM] ? (double)b->built[HI_ROOFROOM] : 1.0;
        printf("  %-11s", home_style_name(st));
        if (b->want[HI_UNFINISHED]) printf("  %4.2f %4.2f %5.2f %5.2f %5.2f", (double)b->got[HI_UNFINISHED] / b->want[HI_UNFINISHED], b->built[HI_UNFINISHED] / (double)b->units,
                                           b->unCast / Un, b->unFull / Un, b->unLadder / Un);
        else printf("  %9s %5s %5s %5s", "-", "", "", "");
        if (b->want[HI_ROOFROOM]) printf(" |  %4.2f %4.2f %5.2f %5.2f %5.2f %5.2f %5.2f %5.2f", (double)b->got[HI_ROOFROOM] / b->want[HI_ROOFROOM],
                                         b->built[HI_ROOFROOM] / (double)b->units, b->rmDormer / Rm, b->rmFace[HIF_CONCRETE] / Rm, b->rmFace[HIF_GLASS] / Rm,
                                         b->rmFace[HIF_SCREEN] / Rm, b->rmFace[HIF_CONTAINER] / Rm, b->rmRound / Rm);
        else printf(" |  %9s %5s %5s %5s %5s %5s %5s", "-", "", "", "", "", "", "");
        if (b->stubUnits) printf(" |  %4.2f %4.1f\n", b->stubUnits / (double)b->flatUnits, b->stubs / (double)b->stubUnits);
        else printf(" |  %9s\n", "-");
    }
    for (int st = 0; st < HS_COUNT; ++st) {
        const Ins *b = &g_ins[st];
        if (b->units < 200) continue;
        const double U = (double)b->units;
        for (int k = HI_FRAME; k <= HI_ROOFROOM && home_retrofit_style(st); ++k)
            /* half at least: a bungalow's veranda or an inter-war semi's two-storey bay fills most of its front, and a South
             * Asian yard (1-2.5 m) is too shallow to stand a frame or strip in front of either. (HM5c2c1's stairs too: against
             * the front, a side or the back, where a front alone had held a quarter to three fifths of them) */
            /* (HM5b2b: the bungalow's veranda stands on most of its units since, a narrower deck kept: 0.45) */
            if (b->want[k] >= 50 && b->got[k] < (st == HS_BUNGALOW ? 0.45 : 0.5) * b->want[k]) {
                printf("FAIL: %s: %ld of %ld units drawing a %s got one\n", home_style_name(st), b->got[k], b->want[k], home_insert_name(k));
                failures++;
            }
        if (!home_retrofit_style(st)) {
            if (b->planned || b->n) { printf("FAIL: %s has insertions without a sheet\n", home_style_name(st)); failures++; }
            continue;
        }
        /* (HM10b3b3: the colonial's five designs all built to their mock-ups, none a stand-in left to take the rest: three in
         * five draw one, a design that won't stand on the house (a narrow main, a shallow front yard, one storey) leaves the
         * house as built: about 0.43 retrofitted at the board) */
        const double lo = st == HS_BUILDERCOLONIAL ? 0.38 : 0.5;
        if (b->planned / U < lo || b->planned / U > 0.7) { printf("FAIL: %s: %.0f%% of units retrofitted (three in five)\n", home_style_name(st), 100.0 * b->planned / U); failures++; }
        if (b->wantA >= 50 && b->gotA < 0.6 * b->wantA) { printf("FAIL: %s: %ld of %ld units drawing a box or rounded bay got one\n", home_style_name(st), b->gotA, b->wantA); failures++; }
        /* HM5c2c2: the RCC and self-built sheets' panel 1: stubs on most of their flat roofs */
        if ((st == HS_RCC || st == HS_SELFBUILT) && b->flatUnits >= 200 && (b->stubUnits < 0.55 * b->flatUnits || b->stubUnits > 0.85 * b->flatUnits)) {
            printf("FAIL: %s: stubs on %ld of %ld flat roofs (most of them)\n", home_style_name(st), b->stubUnits, b->flatUnits); failures++;
        }
    }
    /* HM5n3b1: North America's five: their kinds found (of the units drawing each), the arches round the door and the frames
     * centred on it; HM5n3b2: the roof rooms through a side slope (of the rooms built) and their glass, the towers by make (of
     * those built) and those with a deck over a pitched roof, the porch stacks rebuilt in concrete */
    printf("\nHM5n3b1-HM5n3b2, North America: found (of the units drawing each); arched frames and frames centred on the door;\n"
           "roof rooms through a side slope (of the rooms) and glass of them; towers by make (screen, rubble, glass), with a deck;\n"
           "porch stacks and their share rebuilt in concrete\n");
    printf("  %-15s %5s %5s %5s %5s %5s %5s %5s | %5s %5s | %5s %5s | %5s %5s %5s %5s | %6s %5s\n", "style", "box", "round", "frame", "fins", "scrn", "tower", "room",
           "arch", "centr", "side", "glass", "scrn", "rubb", "glass", "deck", "stacks", "conc");
    for (int st = 0; st < HS_COUNT; ++st) {
        const Ins *b = &g_ins[st];
        if (!b->units || home_style_region(st) != PLAN_REGION_NA || st == HS_ROWHOUSE) continue;
        static const int K[7] = { HI_BOX, HI_ROUND, HI_FRAME, HI_FINS, HI_SCREEN, HI_TOWER, HI_ROOFROOM };
        printf("  %-15s", home_style_name(st));
        for (int k = 0; k < 7; ++k) {
            if (b->want[K[k]]) printf(" %5.2f", b->got[K[k]] / (double)b->want[K[k]]);
            else printf(" %5s", "-");
        }
        const double F = b->built[HI_FRAME] ? (double)b->built[HI_FRAME] : 1.0, R = b->built[HI_ROOFROOM] ? (double)b->built[HI_ROOFROOM] : 1.0;
        const double RS = b->rmSide ? (double)b->rmSide : 1.0, T = b->built[HI_TOWER] ? (double)b->built[HI_TOWER] : 1.0, SK = b->stacks ? (double)b->stacks : 1.0;
        printf(" | %5.2f %5.2f | %5.2f %5.2f | %5.2f %5.2f %5.2f %5.2f | %6ld %5.2f\n", b->arch / F, b->centred / F, b->rmSide / R, b->rmSideGlass / RS,
               b->twFace[HIF_SCREEN] / T, b->twFace[HIF_CONCRETE] / T, b->twFace[HIF_GLASS] / T, b->twDeck / T, b->stacks, b->stackConc / SK);
        if (b->framed || b->canopy)   /* HM10 */
            printf("  %-15s HM10: %ld framed boxes (%.2f with a pergola), %.2f of solid towers with a door canopy\n", "", b->framed,
                   b->pergola / (double)(b->framed ? b->framed : 1), b->canopy / (double)((b->twFace[HIF_SCREEN] + b->twFace[HIF_CONCRETE]) ? b->twFace[HIF_SCREEN] + b->twFace[HIF_CONCRETE] : 1));
        /* HM5n3b2's forms: the craftsman's roof rooms through a side slope (its front-gabled detached houses'), the colonial's
         * towers of all three makes near their draw (glass 0.2, screen 0.5, rubble 0.3), the triple-decker's of screen, about
         * one stack in five of concrete */
        if (st == HS_CRAFTSMAN && b->built[HI_ROOFROOM] >= 100 && !b->rmSide) {
            printf("FAIL: craftsman: %ld of %ld roof rooms through a side slope\n", b->rmSide, b->built[HI_ROOFROOM]); failures++;
        }
        /* (HM10b3a: the colonial's designs 2 and 3 each with its own tower; 6's stand-in its rubble tower until HM10b3b; HM10b3b1:
         * 4 its room; HM10b3b2: 5 its arch) */
        if (st == HS_BUILDERCOLONIAL && b->units >= 200 && (g_dtower[st][2] != g_design[st][2] || g_dtower[st][3] != g_design[st][3] || g_dtower[st][4] != g_design[st][4]
                                                             || g_dtower[st][5] != g_design[st][5] || g_dtower[st][6] != g_design[st][6])) {
            printf("FAIL: buildercolonial: towers %ld (design 2's %ld of %ld, 3's %ld of %ld, 4's rooms %ld of %ld, 5's arches %ld of %ld, 6's %ld of %ld)\n", b->built[HI_TOWER],
                   g_dtower[st][2], g_design[st][2], g_dtower[st][3], g_design[st][3], g_dtower[st][4], g_design[st][4], g_dtower[st][5], g_design[st][5],
                   g_dtower[st][6], g_design[st][6]); failures++;
        }
        /* (HM10b4a1: the craftsman's design 2 each with its box) */
        if (st == HS_CRAFTSMAN && b->units >= 200 && (g_dtower[st][2] != g_design[st][2] || g_dtower[st][3] != g_design[st][3] || g_dtower[st][4] != g_design[st][4] || g_dtower[st][5] != g_design[st][5] || g_dtower[st][6] != g_design[st][6])) {   /* (HM10b4a2: and 6; HM10b4b: 3-5) */
            printf("FAIL: craftsman: design 2's boxes %ld of %ld, 3's %ld of %ld, 4's %ld of %ld, 5's %ld of %ld, 6's %ld of %ld\n", g_dtower[st][2], g_design[st][2], g_dtower[st][3], g_design[st][3], g_dtower[st][4], g_design[st][4], g_dtower[st][5], g_design[st][5], g_dtower[st][6], g_design[st][6]); failures++;
        }
        (void)T;
        if (st == HS_TRIPLEDECKER && b->built[HI_TOWER] && b->twFace[HIF_SCREEN] != b->built[HI_TOWER]) {
            printf("FAIL: tripledecker: %ld of %ld towers of screen\n", b->twFace[HIF_SCREEN], b->built[HI_TOWER]); failures++;
        }
        if (st == HS_TRIPLEDECKER && b->stacks >= 50 && (b->stackConc < 0.1 * b->stacks || b->stackConc > 0.3 * b->stacks)) {
            printf("FAIL: tripledecker: %ld of %ld porch stacks of concrete (designs 2 and 4: about one in four)\n", b->stackConc, b->stacks); failures++;
        }
        /* HM10b2a: the designs drawn (a unit's, its detached houses'), the drums found (3s whose drum did not fit build as 2) */
        if (home_design_drawn(st) && b->units) {
            const double U = (double)b->units;
            printf("  %-15s HM10b2a: designs a unit: 2 %.3f, 3 %.3f, 4 %.3f, 5 %.3f, 6 %.3f, none %.3f; %ld drums built; breeze on %ld of %ld concrete stacks\n", "",
                   g_design[st][2] / U, g_design[st][3] / U, g_design[st][4] / U, g_design[st][5] / U, g_design[st][6] / U, g_design[st][0] / U, g_drums[st],
                   g_breeze[st][1], g_breeze[st][0]);
            if (g_breeze[st][1] != g_breeze[st][0]) { printf("FAIL: %s: %ld concrete stacks without their breeze panels\n", home_style_name(st), g_breeze[st][0] - g_breeze[st][1]); failures++; }
            if (st == HS_TRIPLEDECKER && b->units >= 200 && g_drums[st] != g_design[st][3]) { printf("FAIL: %s: %ld drums for %ld design 3s\n", home_style_name(st), g_drums[st], g_design[st][3]); failures++; }
        }
    }
    /* (HM5n3b2: no other style has a solid tower, a side dormer or a concrete stack) */
    for (int st = 0; st < HS_COUNT; ++st) {
        const Ins *b = &g_ins[st];
        if (home_style_region(st) == PLAN_REGION_NA && st != HS_ROWHOUSE) continue;
        if (b->rmSide || b->twFace[HIF_SCREEN] || b->twFace[HIF_CONCRETE] || b->stackConc) {
            printf("FAIL: %s has HM5n3b2's forms\n", home_style_name(st)); failures++;
        }
    }
    printf("the insertions: %d short of their sheets\n", failures);
    return failures;
}

/* The checklist (the plan's "Panel 1, style by style"): what each sheet's original house must show, as shares of a style's
 * units (bays a unit). Styles without a sheet are not asked. */
static int body_check(void) {
    static const struct { const char *style; float bays0, bays1, storeys0, flat0, street0, arcade0, pilotis0, shop0, shop1, arched0, uneven0; } WANT[] = {
        /* style        bays        storeys flat  street arcade pilotis shop        arched uneven */
        { "victorian",  0.3f, 9.0f, 2.0f,   0.0f, 0.0f,  0.0f,  0.0f,   0.0f, 1.0f, 0.0f,  0.0f },
        { "interwar",   0.3f, 9.0f, 2.0f,   0.0f, 0.0f,  0.0f,  0.0f,   0.0f, 1.0f, 0.0f,  0.0f },
        { "rowhouse",   0.3f, 9.0f, 3.2f,   0.95f,0.0f,  0.0f,  0.0f,   0.0f, 1.0f, 0.0f,  0.0f },
        { "georgian",   0.0f, 0.0f, 3.1f,   0.0f, 0.0f,  0.0f,  0.0f,   0.0f, 1.0f, 0.0f,  0.0f },
        /* HM5d2: a close's two bays (fewer where an owner rebuilt one, HM5c2), four storeys most, a round-arched close on some */
        { "tenement",   1.5f, 2.0f, 3.7f,   0.0f, 0.0f,  0.0f,  0.0f,   0.0f, 0.0f, 0.15f, 0.0f },
        { "postwar",    0.0f, 0.0f, 1.8f,   0.0f, 0.0f,  0.0f,  0.0f,   0.0f, 1.0f, 0.0f,  0.0f },
        { "townhouse",  0.0f, 0.0f, 3.2f,   0.3f, 0.95f, 0.0f,  0.0f,   0.0f, 1.0f, 0.2f,  0.0f },
        { "japan",      0.0f, 0.0f, 1.8f,   0.0f, 0.0f,  0.0f,  0.0f,   0.0f, 1.0f, 0.0f,  0.0f },
        { "china",      0.0f, 0.0f, 2.4f,   0.55f,0.0f,  0.0f,  0.0f,   0.0f, 1.0f, 0.0f,  0.0f },
        { "korea",      0.0f, 0.0f, 3.0f,   0.5f, 0.0f,  0.0f,  0.5f,   0.0f, 1.0f, 0.0f,  0.0f },
        { "shophouse",  0.0f, 0.0f, 2.3f,   0.0f, 0.95f, 0.85f, 0.0f,   0.75f,1.0f, 0.0f,  0.0f },
        { "linkhouse",  0.0f, 0.0f, 1.8f,   0.0f, 0.0f,  0.0f,  0.0f,   0.0f, 1.0f, 0.0f,  0.0f },
        { "rcc",        0.0f, 0.0f, 2.6f,   0.95f,0.0f,  0.0f,  0.0f,   0.25f,0.7f, 0.0f,  0.1f },
        { "bungalow",   0.0f, 0.0f, 1.0f,   0.0f, 0.0f,  0.0f,  0.0f,   0.0f, 1.0f, 0.0f,  0.0f },
        { "courtyard",  0.0f, 0.0f, 1.4f,   0.95f,0.95f, 0.0f,  0.0f,   0.0f, 1.0f, 0.75f, 0.0f },
        { "block",      0.0f, 0.0f, 1.0f,   0.0f, 0.0f,  0.0f,  0.0f,   0.0f, 1.0f, 0.0f,  0.0f },
        { "walled",     0.0f, 0.0f, 1.5f,   0.0f, 0.0f,  0.0f,  0.0f,   0.0f, 1.0f, 0.0f,  0.0f },
        { "selfbuilt",  0.0f, 0.0f, 2.1f,   0.95f,0.95f, 0.0f,  0.0f,   0.25f,0.65f,0.0f,  0.15f },
        { "colonial",   0.0f, 0.0f, 1.0f,   0.0f, 0.95f, 0.0f,  0.0f,   0.0f, 1.0f, 0.35f, 0.0f },
        /* HM5n2b1: two storeys on most, no bays (the sheet's panel 1) */
        { "buildercolonial", 0.0f, 0.0f, 1.8f, 0.0f, 0.0f,  0.0f,  0.0f,   0.0f, 1.0f, 0.0f,  0.0f },
    };
    int failures = 0;
    printf("\nthe bodies by style (HM5e1, against the sheets' panel 1): a unit's share of each\n");
    printf("  %-11s %6s %7s %5s %5s %6s %6s %6s %7s %5s %6s %6s\n", "style", "units", "storeys", "3+", "flat", "bays", "street", "arcade", "pilotis", "shop", "arched", "uneven");
    for (int st = 0; st < HS_COUNT; ++st) {
        const Body *b = &g_body[st];
        if (!b->units) continue;
        const double U = (double)b->units;
        printf("  %-11s %6ld %7.2f %5.2f %5.2f %6.2f %6.2f %6.2f %7.2f %5.2f %6.2f %6.2f\n", home_style_name(st), b->units, b->storeys / U, b->tall / U,
               b->flat / U, b->bays / U, b->street / U, b->arcade / U, b->pilotis / U, b->shop / U, b->arched / U, b->uneven / U);
    }
    for (size_t k = 0; k < sizeof(WANT) / sizeof(WANT[0]); ++k) {
        /* two styles are named villa: Southern Europe's and the Middle East's; neither is in this table by name */
        const int st = home_style_find(-1, WANT[k].style);
        if (st < 0) { printf("FAIL: the body table names %s, which doesn't exist\n", WANT[k].style); failures++; continue; }
        const Body *b = &g_body[st];
        if (b->units < 200) continue;
        const double U = (double)b->units;
        char why[160] = "";
        if (b->bays / U < WANT[k].bays0 || b->bays / U > WANT[k].bays1 + 1e-9) snprintf(why, sizeof(why), "bays %.2f a unit", b->bays / U);
        else if (WANT[k].bays0 > 0.0f && st == home_style_find(-1, "rowhouse") && b->bayFull < 0.9 * b->bays) snprintf(why, sizeof(why), "bays full height on %.0f%%", 100.0 * b->bayFull / (b->bays ? b->bays : 1));
        else if (st == HS_TENEMENT && (b->bayFull < 0.95 * b->bays || b->capped < 0.7 * b->bays))   /* HM5d2: full height, capped */
            snprintf(why, sizeof(why), "bays full height on %.0f%%, capped on %.0f%%", 100.0 * b->bayFull / (b->bays ? b->bays : 1), 100.0 * b->capped / (b->bays ? b->bays : 1));
        else if (b->storeys / U < WANT[k].storeys0) snprintf(why, sizeof(why), "%.2f storeys on average", b->storeys / U);
        else if (b->flat / U < WANT[k].flat0) snprintf(why, sizeof(why), "flat roofs on %.0f%%", 100.0 * b->flat / U);
        else if (b->street / U < WANT[k].street0) snprintf(why, sizeof(why), "on the street line %.0f%%", 100.0 * b->street / U);
        else if (b->arcade / U < WANT[k].arcade0) snprintf(why, sizeof(why), "five-foot ways on %.0f%%", 100.0 * b->arcade / U);
        else if (b->pilotis / U < WANT[k].pilotis0) snprintf(why, sizeof(why), "pilotis on %.0f%%", 100.0 * b->pilotis / U);
        else if (b->shop / U < WANT[k].shop0 || b->shop / U > WANT[k].shop1) snprintf(why, sizeof(why), "shop fronts on %.0f%%", 100.0 * b->shop / U);
        else if (b->arched / U < WANT[k].arched0) snprintf(why, sizeof(why), "arched doors on %.0f%%", 100.0 * b->arched / U);
        else if (b->uneven / U < WANT[k].uneven0) snprintf(why, sizeof(why), "built up unevenly on %.0f%%", 100.0 * b->uneven / U);
        if (why[0]) { printf("FAIL: %s's body misses its sheet: %s\n", WANT[k].style, why); failures++; }
    }
    /* the two villas, by region */
    for (int st = 0; st < HS_COUNT; ++st) {
        if (strcmp(home_style_name(st), "villa") || g_body[st].units < 200) continue;
        const Body *b = &g_body[st];
        const double U = (double)b->units;
        const int mena = home_style_region(st) == PLAN_REGION_MENA;
        if (b->bays) { printf("FAIL: villa (%s) has bays\n", mena ? "mena" : "seu"); failures++; }
        if (mena && (b->flat / U < 0.95 || b->arched / U < 0.75 || b->storeys / U < 2.2)) {
            printf("FAIL: villa (mena)'s body misses its sheet: flat %.2f, arched %.2f, storeys %.2f\n", b->flat / U, b->arched / U, b->storeys / U);
            failures++;
        }
    }
    printf("the bodies: %d short of their sheets\n", failures);
    return failures;
}

/* ---------------------------------------------------------------------------
 * Shells (HM3a; src/gen/home_shell.c): their triangles near and far, their time,
 * their sanity, and a contact sheet of each style seen from the street
 * ------------------------------------------------------------------------- */

typedef struct FaceList { HShellFace *f; int n, cap; } FaceList;
static void collect_face(void *ctx, const HShellFace *f) {
    FaceList *L = (FaceList *)ctx;
    if (L->n == L->cap) {
        L->cap = L->cap ? L->cap * 2 : 1024;
        L->f = (HShellFace *)realloc(L->f, sizeof(HShellFace) * (size_t)L->cap);
    }
    L->f[L->n++] = *f;
}

/* A face's problems: corners not finite or far outside the row's plots (down to 1.05 m: a block's lobby steps run their
 * sides 0.9 m into the ground, home_shell_block.c lobby_steps), a normal not of unit length, or
 * corners not anticlockwise about it. */
static int face_bad(const HGraph *g, const HShellFace *f, float top, const char **why) {
    const float X0 = g->unit[0].x0 - 3.0f, X1 = g->unit[g->nunit - 1].x1 + 3.0f, Z1 = g->unit[0].depth + 3.0f;
    const float nl = sqrtf(f->nrm[0] * f->nrm[0] + f->nrm[1] * f->nrm[1] + f->nrm[2] * f->nrm[2]);
    if (fabsf(nl - 1.0f) > 1e-3f) { *why = "normal"; return 1; }
    if (f->n < 3) { *why = "corners"; return 1; }
    double area = 0.0;
    for (int q = 0; q < f->n; ++q) {
        const float *p = f->p[q];
        if (!isfinite(p[0]) || !isfinite(p[1]) || !isfinite(p[2])) { *why = "not finite"; return 1; }
        if (p[0] < X0 || p[0] > X1 || p[2] < -3.0f || p[2] > Z1 || p[1] < -1.05f || p[1] > top + 4.0f) { *why = "off its plots"; return 1; }
        if (q >= 1 && q + 1 < f->n) {
            const float *a = f->p[0], *b = f->p[q], *c = f->p[q + 1];
            const double e1[3] = { b[0] - a[0], b[1] - a[1], b[2] - a[2] }, e2[3] = { c[0] - a[0], c[1] - a[1], c[2] - a[2] };
            area += (e1[1] * e2[2] - e1[2] * e2[1]) * f->nrm[0] + (e1[2] * e2[0] - e1[0] * e2[2]) * f->nrm[1] + (e1[0] * e2[1] - e1[1] * e2[0]) * f->nrm[2];
        }
    }
    if (area <= 0.0) { *why = "winding"; return 1; }
    return 0;
}

/* The area two faces share where they lie in one plane looking the same way (they would z-fight): face a
 * clipped by the planes square to b through b's edges. */
static double coplanar_overlap(const HShellFace *a, const HShellFace *b) {
    const float c = a->nrm[0] * b->nrm[0] + a->nrm[1] * b->nrm[1] + a->nrm[2] * b->nrm[2];
    if (c < 0.999f) return 0.0;
    const double da = a->nrm[0] * a->p[0][0] + a->nrm[1] * a->p[0][1] + a->nrm[2] * a->p[0][2];
    const double db = a->nrm[0] * b->p[0][0] + a->nrm[1] * b->p[0][1] + a->nrm[2] * b->p[0][2];
    if (fabs(da - db) > 1e-3) return 0.0;
    double P[64][3], Q[64][3];
    int n = a->n;
    for (int i = 0; i < n; ++i)
        for (int k = 0; k < 3; ++k) P[i][k] = a->p[i][k];
    for (int e = 0; e < b->n && n >= 3; ++e) {
        const float *p0 = b->p[e], *p1 = b->p[(e + 1) % b->n];
        const double ed[3] = { p1[0] - p0[0], p1[1] - p0[1], p1[2] - p0[2] };
        /* inward: n x edge (b anticlockwise about n) */
        const double in[3] = { b->nrm[1] * ed[2] - b->nrm[2] * ed[1], b->nrm[2] * ed[0] - b->nrm[0] * ed[2], b->nrm[0] * ed[1] - b->nrm[1] * ed[0] };
        const double d0 = in[0] * p0[0] + in[1] * p0[1] + in[2] * p0[2];
        int m = 0;
        for (int i = 0; i < n && m < 62; ++i) {
            const double *x = P[i], *y = P[(i + 1) % n];
            const double sx = in[0] * x[0] + in[1] * x[1] + in[2] * x[2] - d0, sy = in[0] * y[0] + in[1] * y[1] + in[2] * y[2] - d0;
            if (sx >= 0.0) { memcpy(Q[m++], x, sizeof(Q[0])); }
            if ((sx >= 0.0) != (sy >= 0.0)) {
                const double t = sx / (sx - sy);
                for (int k = 0; k < 3; ++k) Q[m][k] = x[k] + t * (y[k] - x[k]);
                m++;
            }
        }
        n = m;
        memcpy(P, Q, sizeof(double) * 3 * (size_t)m);
    }
    double area = 0.0;
    for (int i = 1; i + 1 < n; ++i) {
        const double e1[3] = { P[i][0] - P[0][0], P[i][1] - P[0][1], P[i][2] - P[0][2] }, e2[3] = { P[i + 1][0] - P[0][0], P[i + 1][1] - P[0][1], P[i + 1][2] - P[0][2] };
        area += 0.5 * ((e1[1] * e2[2] - e1[2] * e2[1]) * a->nrm[0] + (e1[2] * e2[0] - e1[0] * e2[2]) * a->nrm[1] + (e1[0] * e2[1] - e1[1] * e2[0]) * a->nrm[2]);
    }
    return area;
}

static uint32_t faces_hash(const FaceList *L) {
    uint32_t h = 0x5E11u;
    for (int i = 0; i < L->n; ++i) {
        const HShellFace *f = &L->f[i];
        h = hash_combine(h, (uint32_t)f->n | (uint32_t)f->surf << 8 | (uint32_t)f->finish << 16 | (uint32_t)f->colour << 24);
        h = hash_combine(h, f->aux);
        for (int q = 0; q < f->n; ++q)
            for (int k = 0; k < 3; ++k) h = hash_combine(h, (uint32_t)lrintf(f->p[q][k] * 1000.0f));
    }
    return h;
}

/* Rough colours for the contact sheet: the surface, its finish. */
static void face_colour(const HShellFace *f, float c[3]) {
    if (f->surf >= 100) {   /* a kit triangle (HM5): by its material */
        static const float K[PMAT_COUNT - PMAT_HTRIM][3] = {
            { 0.93f, 0.92f, 0.88f }, { 0.20f, 0.30f, 0.55f }, { 0.80f, 0.76f, 0.66f }, { 0.62f, 0.28f, 0.20f }, { 0.70f, 0.36f, 0.22f },
            { 0.66f, 0.30f, 0.20f }, { 0.12f, 0.12f, 0.13f }, { 0.45f, 0.47f, 0.50f }, { 0.08f, 0.08f, 0.09f }, { 0.20f, 0.45f, 0.15f },
            { 0.30f, 0.45f, 0.60f }, { 0.25f, 0.17f, 0.10f }, { 0.97f, 0.97f, 0.95f }, { 0.35f, 0.33f, 0.36f }, { 0.60f, 0.60f, 0.58f } };
        const int m = f->surf - 100 - PMAT_HTRIM;
        const float *k = m >= 0 && m < PMAT_COUNT - PMAT_HTRIM ? K[m] : K[0];
        memcpy(c, k, sizeof(float) * 3);
        return;
    }
    static const float WALL[HW_COUNT][3] = { { 0.62f, 0.30f, 0.22f }, { 0.86f, 0.82f, 0.72f }, { 0.68f, 0.76f, 0.80f }, { 0.78f, 0.70f, 0.56f }, { 0.60f, 0.60f, 0.58f },
                                             { 0.74f, 0.72f, 0.66f }, { 0.5f, 0.7f, 0.8f }, { 0.7f, 0.35f, 0.2f }, { 0.12f, 0.1f, 0.1f },
                                             { 0.55f, 0.52f, 0.46f }, { 0.52f, 0.40f, 0.30f } };
    static const float ROOF[HRM_COUNT][3] = { { 0.62f, 0.26f, 0.16f }, { 0.26f, 0.28f, 0.32f }, { 0.42f, 0.34f, 0.30f }, { 0.30f, 0.30f, 0.30f }, { 0.55f, 0.58f, 0.60f },
                                              { 0.75f, 0.36f, 0.20f }, { 0.22f, 0.26f, 0.32f }, { 0.20f, 0.20f, 0.20f }, { 0.50f, 0.50f, 0.48f } };
    const float *s;
    static const float FASCIA[3] = { 0.92f, 0.92f, 0.90f }, SOFFIT[3] = { 0.70f, 0.70f, 0.68f }, GLASS[3] = { 0.12f, 0.18f, 0.28f },
                       DOOR[3] = { 0.55f, 0.12f, 0.10f }, GARAGE[3] = { 0.75f, 0.75f, 0.74f }, STEP[3] = { 0.66f, 0.64f, 0.60f },
                       COPING[3] = { 0.78f, 0.76f, 0.72f }, CEIL[3] = { 0.85f, 0.85f, 0.82f }, REVEAL[3] = { 0.2f, 0.75f, 0.3f },
                       SIGN[3] = { 0.95f, 0.20f, 0.70f };   /* (HM8b2: a neon board, drawn by the city as MAT_NEON) */
    switch (f->surf) {
    case HF_ROOF: case HF_FLAT: s = ROOF[f->finish % HRM_COUNT]; break;
    case HF_SOFFIT: s = SOFFIT; break;
    case HF_FASCIA: case HF_TRIM: s = FASCIA; break;
    case HF_COPING: s = COPING; break;
    case HF_GLASS: s = GLASS; break;
    case HF_DOOR: s = DOOR; break;
    case HF_GARAGE: s = GARAGE; break;
    case HF_STEP: s = STEP; break;
    case HF_CEILING: s = CEIL; break;
    case HF_REVEAL: s = REVEAL; break;
    case HF_SIGN: s = SIGN; break;
    case HF_CHIMNEY: default: s = WALL[f->finish % HW_COUNT]; break;
    }
    memcpy(c, s, sizeof(float) * 3);
}

typedef struct Raster { Image *im; float *z; int x0, y0, w, h; float s, ox, oy; float d[3], r[3], u[3];
                        int persp; float e[3], f, pcx, pcy; } Raster;   /* (HM10b0: persp, a pinhole at e, focal f px, its middle pcx, pcy) */

static void raster_face(Raster *R, const HShellFace *f) {
    const float facing = R->persp ? f->nrm[0] * (f->p[0][0] - R->e[0]) + f->nrm[1] * (f->p[0][1] - R->e[1]) + f->nrm[2] * (f->p[0][2] - R->e[2])
                                  : f->nrm[0] * R->d[0] + f->nrm[1] * R->d[1] + f->nrm[2] * R->d[2];
    if (facing >= 0.0f) return;   /* turned away: culled, as the renderer does */
    float c[3];
    face_colour(f, c);
    const float L[3] = { -0.45f, 0.8f, -0.4f };
    const float ll = 1.0f / sqrtf(L[0] * L[0] + L[1] * L[1] + L[2] * L[2]);
    const float ndl = fmaxf(0.0f, (f->nrm[0] * L[0] + f->nrm[1] * L[1] + f->nrm[2] * L[2]) * ll);
    const float k = 0.35f + 0.65f * ndl;
    const uint32_t col = (uint32_t)fminf(255.0f, c[0] * k * 255.0f) << 16 | (uint32_t)fminf(255.0f, c[1] * k * 255.0f) << 8 | (uint32_t)fminf(255.0f, c[2] * k * 255.0f);
    float sx[HSH_MAXV], sy[HSH_MAXV], sz[HSH_MAXV];
    for (int q = 0; q < f->n; ++q) {
        const float *p = f->p[q];
        if (R->persp) {   /* (HM10b0: depth as -1/z, which runs straight across the screen) */
            const float v[3] = { p[0] - R->e[0], p[1] - R->e[1], p[2] - R->e[2] };
            const float x = v[0] * R->r[0] + v[1] * R->r[1] + v[2] * R->r[2], y = v[0] * R->u[0] + v[1] * R->u[1] + v[2] * R->u[2];
            const float z = v[0] * R->d[0] + v[1] * R->d[1] + v[2] * R->d[2];
            if (z < 0.1f) return;
            sx[q] = R->pcx + R->f * x / z; sy[q] = R->pcy - R->f * y / z; sz[q] = -1.0f / z;
            continue;
        }
        sx[q] = R->ox + R->s * (p[0] * R->r[0] + p[1] * R->r[1] + p[2] * R->r[2]);
        sy[q] = R->oy - R->s * (p[0] * R->u[0] + p[1] * R->u[1] + p[2] * R->u[2]);
        sz[q] = p[0] * R->d[0] + p[1] * R->d[1] + p[2] * R->d[2];
    }
    for (int t = 1; t + 1 < f->n; ++t) {
        const int a = 0, b = t, cc = t + 1;
        const float minx = fminf(sx[a], fminf(sx[b], sx[cc])), maxx = fmaxf(sx[a], fmaxf(sx[b], sx[cc]));
        const float miny = fminf(sy[a], fminf(sy[b], sy[cc])), maxy = fmaxf(sy[a], fmaxf(sy[b], sy[cc]));
        const float den = (sx[b] - sx[a]) * (sy[cc] - sy[a]) - (sx[cc] - sx[a]) * (sy[b] - sy[a]);
        if (fabsf(den) < 1e-6f) continue;
        for (int y = (int)floorf(fmaxf(miny, 0.0f)); y <= (int)ceilf(fminf(maxy, (float)R->h - 1)); ++y)
            for (int x = (int)floorf(fmaxf(minx, 0.0f)); x <= (int)ceilf(fminf(maxx, (float)R->w - 1)); ++x) {
                const float px = x + 0.5f, py = y + 0.5f;
                const float w1 = ((px - sx[a]) * (sy[cc] - sy[a]) - (sx[cc] - sx[a]) * (py - sy[a])) / den;
                const float w2 = ((sx[b] - sx[a]) * (py - sy[a]) - (px - sx[a]) * (sy[b] - sy[a])) / den;
                if (w1 < 0.0f || w2 < 0.0f || w1 + w2 > 1.0f) continue;
                const float z = sz[a] + w1 * (sz[b] - sz[a]) + w2 * (sz[cc] - sz[a]);
                float *zb = &R->z[y * R->w + x];
                if (z >= *zb) continue;
                *zb = z;
                put(R->im, R->x0 + x, R->y0 + y, col);
            }
    }
}

/* One cell: the row seen from the street, front left and above, fitted to the cell. */
static void draw_shell(Image *im, int cx, int cy, int cw, int ch, const FaceList *L, float yawDeg, float pitchDeg) {
    Raster R;
    memset(&R, 0, sizeof(R));
    R.im = im; R.x0 = cx; R.y0 = cy + 14; R.w = cw; R.h = ch - 14;
    const float yaw = yawDeg * 0.0174533f, pit = pitchDeg * 0.0174533f;
    R.d[0] = sinf(yaw) * cosf(pit); R.d[1] = -sinf(pit); R.d[2] = cosf(yaw) * cosf(pit);
    R.r[0] = cosf(yaw); R.r[1] = 0.0f; R.r[2] = -sinf(yaw);   /* cross(up, d), normalised */
    R.u[0] = R.d[1] * R.r[2] - R.d[2] * R.r[1]; R.u[1] = R.d[2] * R.r[0] - R.d[0] * R.r[2]; R.u[2] = R.d[0] * R.r[1] - R.d[1] * R.r[0];
    float mnx = 1e30f, mxx = -1e30f, mny = 1e30f, mxy = -1e30f;
    for (int i = 0; i < L->n; ++i)
        for (int q = 0; q < L->f[i].n; ++q) {
            const float *p = L->f[i].p[q];
            const float x = p[0] * R.r[0] + p[1] * R.r[1] + p[2] * R.r[2], y = p[0] * R.u[0] + p[1] * R.u[1] + p[2] * R.u[2];
            mnx = fminf(mnx, x); mxx = fmaxf(mxx, x); mny = fminf(mny, y); mxy = fmaxf(mxy, y);
        }
    if (mnx > mxx) return;
    R.s = fminf((R.w - 12) / (mxx - mnx), (R.h - 12) / (mxy - mny));
    R.ox = 6.0f - mnx * R.s + 0.5f * ((R.w - 12) - (mxx - mnx) * R.s);
    R.oy = 6.0f + mxy * R.s + 0.5f * ((R.h - 12) - (mxy - mny) * R.s);
    R.z = (float *)malloc(sizeof(float) * (size_t)R.w * R.h);
    for (int i = 0; i < R.w * R.h; ++i) R.z[i] = 1e30f;
    for (int i = 0; i < L->n; ++i) raster_face(&R, &L->f[i]);
    free(R.z);
}

/* The kit built into a mesh (pm with no instance list) as faces for the raster: a triangle each, surf 100 + its
 * material, facing as its vertices' normals do. */
static void kit_faces(const PmMesh *M, FaceList *L) {
    for (uint32_t t = 0; t + 2 < M->ni; t += 3) {
        HShellFace f;
        memset(&f, 0, sizeof(f));
        f.n = 3;
        const PmVertex *v[3] = { &M->v[M->idx[t]], &M->v[M->idx[t + 1]], &M->v[M->idx[t + 2]] };
        for (int q = 0; q < 3; ++q) memcpy(f.p[q], v[q]->p, sizeof(float) * 3);
        const float e1[3] = { f.p[1][0] - f.p[0][0], f.p[1][1] - f.p[0][1], f.p[1][2] - f.p[0][2] };
        const float e2[3] = { f.p[2][0] - f.p[0][0], f.p[2][1] - f.p[0][1], f.p[2][2] - f.p[0][2] };
        float n[3] = { e1[1] * e2[2] - e1[2] * e2[1], e1[2] * e2[0] - e1[0] * e2[2], e1[0] * e2[1] - e1[1] * e2[0] };
        const float l = sqrtf(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
        if (l < 1e-9f) continue;
        for (int k = 0; k < 3; ++k) f.nrm[k] = n[k] / l;
        f.surf = (uint8_t)(100 + v[0]->mat);
        collect_face(L, &f);
    }
}

/* HM5d2: a tenement close's triangles, near and far (docs/residential-target.md "Budgets": 1,513 and 105 on average at its
 * first 10,000 rows, a terraced house's 120 a metre of frontage near and the close's 12 m and four storeys) */
#define CLOSE_NEAR 1700.0f
#define CLOSE_FAR  115.0f
typedef struct ShellStats { double nearTris, farTris, ms; int nearMax, farMax, units, houses, bad, nondet, windows, zfight; } ShellStats;

/* Builds shells for `seeds` rows of archetype a; checks them; with out, writes shell_<arch>.png. */
static int g_coverage;   /* (defined with --coverage's other tables below) */
static int shell_check(int a, int seeds, const char *out, HGraph *g, HomePlot *P) {
    double styleTris[HS_COUNT][2] = { { 0 } };   /* (--coverage: each style's near and far triangles a unit or house) */
    double closeTris[2] = { 0 };                 /* HM5d2: a tenement close's, near and far */
    int closeN = 0, closeMax[2] = { 0 };
    int styleN[HS_COUNT] = { 0 };
    int failures = 0, shown = 0;
    ShellStats S;
    memset(&S, 0, sizeof(S));
    FaceList L = { 0 }, L2 = { 0 };
    float dy[HG_MAX_UNITS];
    for (int i = 0; i < lab_rows(seeds); ++i) {
        int s;
        const int style = lab_row(i, seeds, &s);
        if (style < 0) continue;
        const uint32_t seed = hash_combine(0x40A1Bu + (uint32_t)a * 7919u, (uint32_t)s);
        const int n = make_row(a, style, seed, P);
        home_build(P, n, hash_float(hash_combine(seed, 0xAFFu)), g, NULL);
        if (g->empty) continue;
        /* a slope along the row on one row in three: its units step (dy) */
        for (int k = 0; k < g->nunit; ++k) dy[k] = s % 3 == 0 ? 0.15f * (float)k * (float)(s % 7) / 6.0f : 0.0f;
        const float top = home_top(g) + dy[g->nunit - 1];
        for (int lod = 0; lod < 2; ++lod) {
            L.n = 0;
            HShellStats hs;
            const clock_t t0 = clock();
            home_shell(g, lod, dy, collect_face, &L, &hs);
            S.ms += 1000.0 * (double)(clock() - t0) / CLOCKS_PER_SEC;
            const int per = hs.tris / (a == HOME_DETACHED ? 1 : g->nunit);
            /* (HM5d2: a tenement's closes against a budget of their own: each two or three houses' frontage, four storeys) */
            if (style == HS_TENEMENT) {
                if (a == HOME_TERRACE) {
                    if (lod == HSH_NEAR) { closeTris[0] += hs.tris; closeN += g->nunit; closeMax[0] = per > closeMax[0] ? per : closeMax[0]; }
                    else { closeTris[1] += hs.tris; closeMax[1] = per > closeMax[1] ? per : closeMax[1]; }
                }
            } else if (!city_row(a, style)) {
                /* (HM5n2c: a row the city never builds, the brownstone's pairs and houses, the triple-decker's pairs and rows: off
                 * the archetype's budget, its faces still checked) */
            } else if (lod == HSH_NEAR) { S.nearTris += hs.tris; S.nearMax = per > S.nearMax ? per : S.nearMax; S.windows += hs.windows; }
            else { S.farTris += hs.tris; S.farMax = per > S.farMax ? per : S.farMax; }
            styleTris[style][lod] += hs.tris;
            if (lod == HSH_NEAR) styleN[style] += a == HOME_DETACHED ? 1 : g->nunit;
            for (int i = 0; i < L.n; ++i) {
                const char *why = "";
                if (!face_bad(g, &L.f[i], top, &why)) continue;
                if (shown++ < 4) printf("FAIL: %s seed %d (%s) %s face %d (surface %d): %s\n", ARCH[a], s, home_style_name(style), lod ? "far" : "near", i, L.f[i].surf, why);
                S.bad++;
                failures++;
                break;
            }
            /* no two faces z-fight (one row in eight: it is quadratic) */
            for (int i = 0; i < L.n && s % 8 == 0; ++i)
                for (int j = i + 1; j < L.n; ++j) {
                    const double ov = coplanar_overlap(&L.f[i], &L.f[j]);
                    if (ov < 2e-3) continue;   /* slivers under 20 cm2 (soffits meeting at a corner) are not seen */
                    if (shown++ < 6) printf("FAIL: %s seed %d (%s) %s: surfaces %d and %d share %.4f m2 in one plane\n", ARCH[a], s, home_style_name(style),
                                            lod ? "far" : "near", L.f[i].surf, L.f[j].surf, ov);
                    for (int w = 0; w < 2 && shown <= 2; ++w) {
                        const HShellFace *f = &L.f[w ? j : i];
                        float mn[3] = { 1e9f, 1e9f, 1e9f }, mx[3] = { -1e9f, -1e9f, -1e9f };
                        for (int q = 0; q < f->n; ++q)
                            for (int k = 0; k < 3; ++k) { mn[k] = fminf(mn[k], f->p[q][k]); mx[k] = fmaxf(mx[k], f->p[q][k]); }
                        printf("    surface %d: x %.3f..%.3f y %.3f..%.3f z %.3f..%.3f\n", f->surf, mn[0], mx[0], mn[1], mx[1], mn[2], mx[2]);
                    }
                    S.zfight++;
                    failures++;
                    i = L.n;
                    break;
                }
            if (s % 16 == 0) {
                L2.n = 0;
                home_shell(g, lod, dy, collect_face, &L2, NULL);
                if (L2.n != L.n || faces_hash(&L) != faces_hash(&L2)) {
                    if (shown++ < 4) printf("FAIL: %s seed %d (%s): its %s shell differs when built twice\n", ARCH[a], s, home_style_name(style), lod ? "far" : "near");
                    S.nondet++;
                    failures++;
                }
            }
        }
        if (style == HS_TENEMENT || !city_row(a, style)) continue;
        S.units += g->nunit;
        S.houses++;
    }
    const int per = a == HOME_DETACHED ? S.houses : S.units;
    printf("  shells: near %.1f triangles a %s (most %d), far %.1f (most %d); %.2f windows a unit; %.3f ms a unit (both levels); %d bad, %d not deterministic, %d z-fighting\n",
           S.nearTris / (per ? per : 1), a == HOME_DETACHED ? "house" : "unit", S.nearMax, S.farTris / (per ? per : 1), S.farMax,
           (double)S.windows / (S.units ? S.units : 1), S.ms / (S.units ? S.units : 1), S.bad, S.nondet, S.zfight);
    /* the budgets (docs/residential-target.md): near 1,000 a detached house, 735 a unit (700 until HM5b2b drew the boundary
     * copings' and pier caps' undersides, the sky having shown through them from below; 725 until HM5d1's inter-war bay
     * gables and Georgian balustrade piers took the semis' average from 720.9 to 725.2); far 60 a unit, 61 a detached house
     * (HM5b2c: the colonial's two-storey rows and the villa's recessed doorways took the detached average from 59.9 to 60.0) */
    if (g_coverage) {
        printf("  by style (near / far):");
        for (int st = 0; st < HS_COUNT; ++st)
            if (styleN[st]) printf(" %s %.0f/%.0f", home_style_name(st), styleTris[st][0] / styleN[st], styleTris[st][1] / styleN[st]);
        printf("\n");
    }
    /* (HM5n3a: 770 a semi's unit: North America's pairs' front walls and their returns to the house, path piers, raised beds and
     * the Spanish's slots, which its sheets draw on every front, took the average from 733.7 to 765.5, their piers at the path's
     * gap alone already) */
    /* (HM5n3b1: 780: North America's five retrofitted as every other sheet's, their pairs' units from 765.5 to 775.9) */
    /* (HM7b1b: 1090 a detached house, 880 a semi's unit: the walls round the backs, their copings, the doors' lintels and the
     * compounds' piers carried round took HEAD's 967.7 to 1081.7 and 775.7 to 873.6, the lab's rows given the city's backs;
     * the terraces' 687.2 to 766.9 within 780; the fences behind are kit, apart from the shells) */
    /* (HM10b3b1: 1100 a detached house: the colonial's sunroom, a body change (the room, the main hipped at its end, the front
     * gable and the portico on every one), took HM10b3a's 1089.8 to 1093.4) */
    /* (HM10b3b2: 1110: the colonial's arch, its frame, glazing steel, landing, low walls and the converted wing (about 1,980 a
     * house, as designs 3's and 4's) on one colonial house in nine, took 1093.4 to 1100.4; signed off at the board) */
    const float nearBudget = a == HOME_DETACHED ? 1110.0f : a == HOME_SEMI ? 880.0f : 780.0f;
    if (S.nearTris / (per ? per : 1) > nearBudget) { printf("FAIL: %s: near shells over budget\n", ARCH[a]); failures++; }
    /* (HM5n2c: 62.5 a detached house, its average taken over the rows the city builds alone (city_row): the lab's brownstone houses,
     * which no city builds, had held it at 60.8; on the city's own rows HEAD's was 61.95, the triple-decker's full bay and stack 62.2) */
    /* (HM5n3b1: 63 a detached house: North America's insertions took HEAD's 62.4 to 62.8) */
    /* (HM5n3b2: 64: the solid towers, which rise past the roofs and are seen far, and the side dormers, about one detached
     * North American house in five (the user, 2026-12-06), took 62.8 to 63.6) */
    /* (HM10b3b2: 66: the colonial's arch, its frame, wing and upper storey seen far on one colonial house in nine (about 257
     * triangles at far, as designs 3's and 4's), and the draws it refuses falling to design 6's stand-in tower, took 63.6 to
     * 65.3; signed off at the board) */
    /* (HM10b4a2: 67: the craftsman's design 6, its two full storeys, box, stair head and two-storey annexe seen far on one
     * craftsman house in nine (112 triangles at far on the panel's house, its deck, cap and brick strips near only), took
     * 66.0 to 66.3; a call for its board) */
    /* (HM10b4b: 68: the craftsman's designs 3-5, about one craftsman house in nine each: 3's raised gable and trusses, 4's
     * attic room, band and dormer, 5's bay prisms and the cone's covering over the hip's corner, took 66.3 to 67.7; signed off
     * at its board) */
    if (S.farTris / (per ? per : 1) > (a == HOME_DETACHED ? 68.0f : 60.0f)) { printf("FAIL: %s: far shells over budget\n", ARCH[a]); failures++; }
    if (closeN) {
        /* HM5d2: a tenement close (docs/residential-target.md "Budgets") */
        printf("  tenement closes: near %.1f triangles a close (most %d), far %.1f (most %d)\n", closeTris[0] / closeN, closeMax[0], closeTris[1] / closeN, closeMax[1]);
        if (closeTris[0] / closeN > CLOSE_NEAR) { printf("FAIL: tenement closes' near shells over budget (%.0f)\n", CLOSE_NEAR); failures++; }
        if (closeTris[1] / closeN > CLOSE_FAR) { printf("FAIL: tenement closes' far shells over budget (%.0f)\n", CLOSE_FAR); failures++; }
    }
    if (out) {
        const int cols = 4, cw = 480, chh = 340, rows = (HS_COUNT + cols - 1) / cols;
        for (int lod = 0; lod < 2; ++lod) {
            Image im = { cols * cw, rows * chh, NULL };
            im.p = (unsigned char *)malloc((size_t)im.w * im.h * 3);
            for (int i = 0; i < im.w * im.h; ++i) { im.p[i * 3] = 30; im.p[i * 3 + 1] = 34; im.p[i * 3 + 2] = 40; }
            for (int style = 0; style < HS_COUNT; ++style) {
                const uint32_t seed = hash_combine(0x40A1Bu + (uint32_t)a * 7919u, (uint32_t)style);
                const int n = make_row(a, style, seed, P);
                home_build(P, n, 0.5f, g, NULL);
                const int x0 = (style % cols) * cw, y0 = (style / cols) * chh;
                char label[64];
                snprintf(label, sizeof(label), "%s %s", home_style_name(style), plan_region_code(home_style_region(style)));
                text(&im, x0 + 6, y0 + 4, label, 0xF0E8D0);
                if (g->empty) continue;
                L.n = 0;
                for (int k = 0; k < g->nunit; ++k) dy[k] = 0.0f;
                home_shell(g, lod, dy, collect_face, &L, NULL);
                draw_shell(&im, x0, y0, cw, chh, &L, 28.0f, 24.0f);
            }
            char path[512];
            snprintf(path, sizeof(path), "%s/shell_%s_%s.png", out, ARCH[a], lod ? "far" : "near");
            if (stbi_write_png(path, im.w, im.h, 3, im.p, im.w * 3)) printf("  wrote %s\n", path);
            free(im.p);
        }
    }
    free(L.f); free(L2.f);
    return failures;
}

/* ---------------------------------------------------------------------------
 * HM5: the dressing
 * ------------------------------------------------------------------------- */

static uint32_t inst_hash(const PmInstances *l, const uint8_t *unit) {
    uint32_t h = 0xD5E5u;
    for (uint32_t i = 0; i < l->n; ++i) {
        h = hash_combine(h, l->v[i].module | (uint32_t)l->v[i].part << 16 | (uint32_t)unit[i] << 24);
        for (int k = 0; k < 12; ++k) h = hash_combine(h, (uint32_t)lrintf(l->v[i].xf[k] * 1000.0f));
    }
    return h;
}

static void no_face(void *ctx, const HShellFace *f) { (void)ctx; (void)f; }

/* A row dressed (sx -1: as a mirrored row is), into a list of instances; D's unit tags kept. */
static void dress_row(const HGraph *g, const float *dy, float sx, PmInstances *inst, HDress *D, FaceList *faces, BLog *log) {
    Pm pm;
    inst->n = 0;
    pm_begin(&pm, NULL, inst, PM_LOD1);
    uint8_t *keep = D->unit;
    uint16_t *keepLeaf = D->leaf;   /* (HM7b1c: the leaves' tags grow with the units') */
    const uint32_t cap = D->capUnit;
    memset(D, 0, sizeof(*D));
    D->unit = keep; D->leaf = keepLeaf; D->capUnit = cap;
    D->pm = &pm; D->sx = sx; D->log = log;
    if (faces) faces->n = 0;
    home_shell_kit(g, dy, faces ? collect_face : no_face, faces, NULL, D);
}

/* Coverage (HM5): for each style, how many of its units got at least one of each module, over every archetype. */
static long g_covUnits[HS_COUNT], g_cov[HS_COUNT][PMK_COUNT];
/* HM5n2b1: ...and a detached house's alone (a sheet's panel 1 is one; North America's terraces, the colonial's rows, are narrow
 * units with no portico, garage or front gable, and outnumber its houses in the lab's rows) */
static long g_covUnitsD[HS_COUNT], g_covD[HS_COUNT][PMK_COUNT];
static int  g_coverage;   /* home_lab ... --coverage: print the table */
/* HM6a: units with a lamp by the door (a lantern, an iron or paper lantern, a bulkhead) and with any light (downlights,
 * strips too): what src/city/homes.c row_lamps puts in the light tables */
static long g_lampDoor[HS_COUNT], g_lampAny[HS_COUNT];

static void cover(const HGraph *g, const PmInstances *I, const uint8_t *unit) {
    static uint8_t has[HG_MAX_UNITS][PMK_COUNT];
    memset(has, 0, sizeof(has));
    for (uint32_t i = 0; i < I->n; ++i)
        if (I->v[i].module < PMK_COUNT && unit[i] < HG_MAX_UNITS) has[unit[i]][I->v[i].module] = 1;
    for (int u = 0; u < g->nunit; ++u) {
        g_covUnits[g->style]++;
        for (int m = 0; m < PMK_COUNT; ++m) g_cov[g->style][m] += has[u][m];
        const int door = has[u][PMK_R_LANTERN] || has[u][PMK_R_BULKHEAD] || has[u][PMK_H_LANTERN_IRON] || has[u][PMK_H_LANTERN_PAPER];
        g_lampDoor[g->style] += door;
        g_lampAny[g->style] += door || has[u][PMK_R_DOWNLIGHT] || has[u][PMK_R_LED_STRIP];
        if (g->arch != HOME_DETACHED) continue;
        g_covUnitsD[g->style]++;
        for (int m = 0; m < PMK_COUNT; ++m) g_covD[g->style][m] += has[u][m];
    }
}

/* a unit's kit instances (src/gen/home_character.c UNIT_BUDGET: HM5's 150 and HM5c1's retrofit kit) */
#define KIT_BUDGET 230
/* the dressing's repairs by what they say ("repair char-<rule>: unit N: <why> (...)"), so a rule's refusals can be told apart */
static void count_dress_whys(const char *log, Tag *tags, int *n, int seed) {
    for (const char *p = strstr(log, "repair char-"); p; p = strstr(p + 1, "repair char-")) {
        const char *s = p + 12, *u = strstr(s, ": unit ");
        if (!u) break;
        char t[40];
        int k = 0;
        while (s < u && k < 10) t[k++] = *s++;
        t[k++] = ':';
        s = u + 7;
        while (*s && *s != ':') s++;
        if (*s == ':') s += 2;
        while (*s && *s != '(' && *s != '\n' && k < 39) t[k++] = *s++;
        t[k] = 0;
        int i = 0;
        while (i < *n && strcmp(tags[i].text, t)) i++;
        if (i == *n && *n < MAX_TAGS) { strcpy(tags[i].text, t); tags[i].first = seed; tags[i].count = 0; (*n)++; }
        if (i < *n) tags[i].count++;
    }
}
static int dress_check(int a, int seeds, const char *out, HGraph *g, HomePlot *P, char *buf) {
    int failures = 0, shown = 0, houses = 0, units = 0, maxUnit = 0, over = 0, improper = 0, nondet = 0, bad = 0, zf = 0;
    long inst = 0;
    int repairs[HDR_COUNT] = { 0 };
    static Tag whys[MAX_TAGS];
    int nwhy = 0;
    static long modCount[PMK_COUNT];
    memset(modCount, 0, sizeof(modCount));
    long windows = 0, doors = 0, gutters = 0, pipes = 0, dormers = 0, stacks = 0, retro = 0, backs = 0;
    long patches = 0, slips = 0, laid = 0, drips = 0;   /* HM6d2 */
    long runU[HS_COUNT] = { 0 }, runN[HS_COUNT] = { 0 }, runEnd[4] = { 0 }, runInst = 0;   /* HM10b1: units and runs by style; their ends */
    long tdDrums = 0, tdCrown = 0, td2Runs = 0, td2Corner = 0;   /* HM10b2a */
    double ms = 0.0;
    PmInstances I1 = { 0 }, I2 = { 0 };
    HDress D1, D2;
    memset(&D1, 0, sizeof(D1)); memset(&D2, 0, sizeof(D2));
    FaceList L = { 0 };
    float dy[HG_MAX_UNITS];
    for (int i = 0; i < lab_rows(seeds); ++i) {
        int s;
        const int style = lab_row(i, seeds, &s);
        if (style < 0) continue;
        const uint32_t seed = hash_combine(0xD2E55u + (uint32_t)a * 7919u, (uint32_t)s);
        const int n = make_row(a, style, seed, P);
        home_build(P, n, hash_float(hash_combine(seed, 0xAFFu)), g, NULL);
        if (g->empty) continue;
        for (int k = 0; k < g->nunit; ++k) dy[k] = s % 3 == 0 ? 0.15f * (float)k * (float)(s % 7) / 6.0f : 0.0f;
        const float sx = s & 1 ? -1.0f : 1.0f;
        BLog log = { buf, 1 << 16, 0 };
        buf[0] = 0;
        const clock_t t0 = clock();
        dress_row(g, dy, sx, &I1, &D1, s % 8 == 0 ? &L : NULL, &log);
        ms += 1000.0 * (double)(clock() - t0) / CLOCKS_PER_SEC;
        count_dress_whys(buf, whys, &nwhy, s);
        houses++;
        units += g->nunit;
        inst += D1.st.instances;
        if (D1.st.maxUnit > maxUnit) maxUnit = D1.st.maxUnit;
        for (int r = 0; r < HDR_COUNT; ++r) repairs[r] += D1.st.repairs[r];
        patches += D1.st.patches; slips += D1.st.slips; laid += D1.st.laid; drips += D1.st.drips;
        backs += D1.st.backs;
        runU[style] += g->nunit; runN[style] += D1.st.runs;
        runInst += D1.st.runInst;
        runEnd[0] += D1.st.runTank; runEnd[1] += D1.st.runSlope; runEnd[2] += D1.st.runWall; runEnd[3] += D1.st.runs;
        tdDrums += D1.st.tdDrums; tdCrown += D1.st.tdCrown; td2Runs += D1.st.td2Runs; td2Corner += D1.st.td2Corner;
        retro += D1.st.retrofit; windows += D1.st.windows; doors += D1.st.doors; gutters += D1.st.gutters; pipes += D1.st.pipes; dormers += D1.st.dormers; stacks += D1.st.stacks;
        if (D1.st.repairs[HDR_BUDGET] && over++ < 6)
            printf("  over budget: %s seed %d (%s, design %d), %d on a unit\n", ARCH[a], s, home_style_name(style), home_unit_design(g, 0), D1.st.maxUnit);
        for (uint32_t i = 0; i < I1.n; ++i) if (I1.v[i].module < PMK_COUNT) modCount[I1.v[i].module]++;
        if (city_row(a, style)) cover(g, &I1, D1.unit);
        /* every instance a house module, finite, a proper rotation (never mirrored: the city culls back faces) */
        for (uint32_t i = 0; i < I1.n; ++i) {
            const float *x = I1.v[i].xf;
            int ok = pm_module_is_house(I1.v[i].module);
            for (int k = 0; k < 12 && ok; ++k) ok = isfinite(x[k]);
            const double det = (double)x[0] * (x[5] * x[10] - x[6] * x[9]) - (double)x[1] * (x[4] * x[10] - x[6] * x[8]) + (double)x[2] * (x[4] * x[9] - x[5] * x[8]);
            if (!ok || det <= 0.0) {
                if (shown++ < 4) printf("FAIL: %s seed %d (%s): instance %u (module %d) %s\n", ARCH[a], s, home_style_name(style), i, I1.v[i].module, ok ? "mirrored" : "bad");
                improper++;
                failures++;
                break;
            }
        }
        /* the dressed shell's faces as good as the bare one's (one row in eight) */
        if (s % 8 == 0) {
            const float top = home_top(g) + dy[g->nunit - 1] + 1.5f;
            for (int i = 0; i < L.n; ++i) {
                const char *why = "";
                if (!face_bad(g, &L.f[i], top, &why)) continue;
                if (shown++ < 4) printf("FAIL: %s seed %d (%s) dressed shell face %d (surface %d): %s\n", ARCH[a], s, home_style_name(style), i, L.f[i].surf, why);
                bad++;
                failures++;
                break;
            }
            for (int i = 0; i < L.n; ++i)
                for (int j = i + 1; j < L.n; ++j) {
                    if (coplanar_overlap(&L.f[i], &L.f[j]) < 2e-3) continue;
                    if (shown++ < 4) printf("FAIL: %s seed %d (%s) dressed shell: surfaces %d and %d share a plane\n", ARCH[a], s, home_style_name(style), L.f[i].surf, L.f[j].surf);
                    for (int w = 0; w < 2; ++w) {
                        const HShellFace *f = &L.f[w ? j : i];
                        float mn[3] = { 1e9f, 1e9f, 1e9f }, mx[3] = { -1e9f, -1e9f, -1e9f };
                        for (int q = 0; q < f->n; ++q)
                            for (int k = 0; k < 3; ++k) { mn[k] = fminf(mn[k], f->p[q][k]); mx[k] = fmaxf(mx[k], f->p[q][k]); }
                        printf("    surface %d unit %d: x %.3f..%.3f y %.3f..%.3f z %.3f..%.3f\n", f->surf, f->unit, mn[0], mx[0], mn[1], mx[1], mn[2], mx[2]);
                    }
                    for (int v = 0; v < g->nvol; ++v)
                        if (g->vol[v].role == HV_PORCH)
                            printf("    porch unit %d kind %d: x %.2f..%.2f z %.2f..%.2f y0 %.2f eaves %.2f\n", g->vol[v].unit, g->vol[v].kind, g->vol[v].x0,
                                   g->vol[v].x1, g->vol[v].z0, g->vol[v].z1, g->vol[v].y0, g->vol[v].eaves);
                    zf++;
                    failures++;
                    i = L.n;
                    break;
                }
        }
        if (s % 16 == 0) {
            dress_row(g, dy, sx, &I2, &D2, NULL, NULL);
            if (I1.n != I2.n || inst_hash(&I1, D1.unit) != inst_hash(&I2, D2.unit)) {
                if (shown++ < 4) printf("FAIL: %s seed %d (%s): its dressing differs when built twice\n", ARCH[a], s, home_style_name(style));
                nondet++;
                failures++;
            }
        }
    }
    const int per = a == HOME_DETACHED ? houses : units;
    printf("  dressed: %.1f kit instances a %s (most on a unit %d, budget %d), %.3f ms a unit for the dressed shell; a unit: windows %.2f, "
           "doors %.2f, gutters %.2f, downpipes %.2f, dormers %.3f, stacks topped %.2f\n",
           (double)inst / (per ? per : 1), a == HOME_DETACHED ? "house" : "unit", maxUnit, KIT_BUDGET, ms / (units ? units : 1),
           (double)windows / units, (double)doors / units, (double)gutters / units, (double)pipes / units, (double)dormers / units, (double)stacks / units);
    {   /* the modules most placed */
        int top[10] = { -1, -1, -1, -1, -1, -1, -1, -1, -1, -1 };
        for (int m = 0; m < PMK_COUNT; ++m)
            for (int k = 0; k < 10; ++k)
                if (top[k] < 0 || modCount[m] > modCount[top[k]]) { for (int j = 9; j > k; --j) top[j] = top[j - 1]; top[k] = m; break; }
        printf("  most placed (a %s):", a == HOME_DETACHED ? "house" : "unit");
        for (int k = 0; k < 10 && top[k] >= 0 && modCount[top[k]]; ++k) printf(" %s %.1f,", pm_module(top[k])->name, (double)modCount[top[k]] / (per ? per : 1));
        printf("\n");
        /* every house module's share of the houses that got one (a coverage check on the kit) */
        printf("  every module (a %s):", a == HOME_DETACHED ? "house" : "unit");
        for (int m = 0; m < PMK_COUNT; ++m)
            if (pm_module_is_house(m)) printf(" %s %.3f,", pm_module(m)->name, (double)modCount[m] / (per ? per : 1));
        printf("\n");
    }
    printf("  the retrofit kit (HM5c1): %.1f instances a %s\n", (double)retro / (per ? per : 1), a == HOME_DETACHED ? "house" : "unit");
    if (runEnd[3]) {   /* HM10b1: North America's service runs: each style's share of units (the sheets': 1, 5/6, 4/6, 4/6, 3/6, 1/6) */
        printf("  service runs (HM10b1): %ld; into a tank %ld, a roof's slope %ld, the wall %ld, onto a deck the rest; a unit's share:", runEnd[3], runEnd[0], runEnd[1], runEnd[2]);
        for (int st = 0; st < HS_COUNT; ++st) if (runU[st] && home_style_region(st) == PLAN_REGION_NA) printf(" %s %.2f,", home_style_name(st), (double)runN[st] / runU[st]);
        printf(" %.1f kit instances a run\n", (double)runInst / runEnd[3]);
    }
    if (tdDrums || td2Runs) {   /* HM10b2a: the designs' panel runs: the concrete front's at its corner, the drum's crown pipe */
        printf("  HM10b2a runs: the concrete fronts' %ld, %ld at the corner by the bay; the drums' crown pipes %ld of %ld\n", td2Runs, td2Corner, tdCrown, tdDrums);
        if (td2Runs >= 10 && td2Corner < 0.9 * td2Runs) { printf("FAIL: the concrete fronts' runs at their corners %ld of %ld (0.9 wanted)\n", td2Corner, td2Runs); failures++; }
        if (tdDrums >= 10 && tdCrown < 0.9 * tdDrums) { printf("FAIL: the drums' crown pipes %ld of %ld (0.9 wanted)\n", tdCrown, tdDrums); failures++; }
    }
    printf("  the boundaries behind (HM7b1b, apart from the budget): %.1f instances a %s\n", (double)backs / (per ? per : 1), a == HOME_DETACHED ? "house" : "unit");
    printf("  the roofs' wear (HM6d2): patches %.3f a unit, slipped tiles %.3f, %ld of %ld laid on their slopes; drips %.3f\n",
           (double)patches / (units ? units : 1), (double)slips / (units ? units : 1), laid, patches + slips, (double)drips / (units ? units : 1));
    if (laid < patches + slips) { printf("FAIL: %s: %ld of the roofs' patches found no slope to lie on\n", ARCH[a], patches + slips - laid); failures++; }
    print_tags("the dressing's repairs by reason", whys, nwhy, units);
    printf("  the dressing's repairs:");
    for (int r = 0; r < HDR_COUNT; ++r) if (repairs[r]) printf(" %s %d (%.3f a unit),", home_dress_rule(r), repairs[r], (double)repairs[r] / units);
    printf("\n  %d mirrored or bad, %d not deterministic, %d bad faces, %d z-fighting, %d rows with a unit over budget\n", improper, nondet, bad, zf, over);
    if (over * 100 > houses) { printf("FAIL: %s: over 1%% of rows have a unit over the %d instance budget\n", ARCH[a], KIT_BUDGET); failures++; }
    if (out) {
        /* the kit drawn on the shells: one row of each style */
        const int cols = 4, cw = 480, chh = 340, rows = (HS_COUNT + cols - 1) / cols;
        Image im = { cols * cw, rows * chh, NULL };
        im.p = (unsigned char *)malloc((size_t)im.w * im.h * 3);
        for (int i = 0; i < im.w * im.h; ++i) { im.p[i * 3] = 30; im.p[i * 3 + 1] = 34; im.p[i * 3 + 2] = 40; }
        for (int style = 0; style < HS_COUNT; ++style) {
            const uint32_t seed = hash_combine(0x40A1Bu + (uint32_t)a * 7919u, (uint32_t)style);
            const int n = make_row(a, style, seed, P);
            home_build(P, n, 0.5f, g, NULL);
            const int x0 = (style % cols) * cw, y0 = (style / cols) * chh;
            char label[64];
            snprintf(label, sizeof(label), "%s %s", home_style_name(style), plan_region_code(home_style_region(style)));
            text(&im, x0 + 6, y0 + 4, label, 0xF0E8D0);
            if (g->empty) continue;
            for (int k = 0; k < g->nunit; ++k) dy[k] = 0.0f;
            PmMesh M = { 0 };
            Pm pm;
            pm_begin(&pm, &M, NULL, PM_LOD1);
            HDress D;
            memset(&D, 0, sizeof(D));
            D.pm = &pm; D.sx = 1.0f;
            L.n = 0;
            home_shell_kit(g, dy, collect_face, &L, NULL, &D);
            kit_faces(&M, &L);
            draw_shell(&im, x0, y0, cw, chh, &L, 28.0f, 24.0f);
            pm_mesh_free(&M);
            free(D.unit); free(D.leaf);
        }
        char path[512];
        snprintf(path, sizeof(path), "%s/dressed_%s.png", out, ARCH[a]);
        if (stbi_write_png(path, im.w, im.h, 3, im.p, im.w * 3)) printf("  wrote %s\n", path);
        free(im.p);
    }
    pm_inst_free(&I1); pm_inst_free(&I2);
    free(D1.unit); free(D2.unit); free(D1.leaf); free(D2.leaf); free(L.f);
    return failures;
}

/* ---------------------------------------------------------------------------
 * HM8a: blocks of flats (src/gen/home_block.c, home_shell_block.c)
 *
 *   home_lab --blocks [seeds] [out_dir] [verbose_seed]   apartment blocks and blocks of flats, `seeds` each
 *   home_lab --blockview ARCH SEED OUT.png YAW [PITCH [LOD|kit [EXTRAS [KIT]]]]   one block, large (ARCH apartment or flats;
 *       HM9a3: EXTRAS home_block_force_extras's mask, KIT a region's kit forced, -1 none)
 *
 * Synthetic plots as plots.c lays them: a run of core sections (home_block_sections) a block's depth deep
 * (home_block_depth_want, now and then deeper so an L or a U has room), a third in a suburb (flats at most 10 storeys).
 * The same checks as the houses': a block on every plot, the rules on what was accepted, each fallback level on its
 * own, the same twice; the shells' faces sound, no z-fighting, the same twice, their triangles; the dressing's
 * instances proper. Shares of the choices against the plan's.
 * ------------------------------------------------------------------------- */

static const char *const BARCH[3] = { "apartment", "flats", "brutalist" };
static const int BARCH_ID[3] = { HOME_APARTMENT, HOME_FLATS, HOME_BRUTALIST };
static int barch_index(int arch) { return arch == HOME_BRUTALIST ? 2 : arch == HOME_FLATS; }

static int make_block(int arch, uint32_t seed, HomePlot *P) {
    Rng r = rng_make(seed ^ 0xB10Cu);
    const int style = rng_int(&r, 0, HS_COUNT - 1);
    const int suburb = rng_float(&r) < 0.33f;
    /* (HM9a1: a brutalist block's form, plinth and storeys as plots.c's block_line draws them, over a density) */
    int form = 0, podium = 0;
    const int cap = suburb && (arch == HOME_FLATS || arch == HOME_BRUTALIST) ? 10 : 0;
    const int storeys = arch == HOME_BRUTALIST ? home_block_brut_line(hash_combine(seed, 1u), cap, rng_float(&r), &form, &podium)
                                               : home_block_storeys(arch, hash_combine(seed, 1u), cap);
    float w[HG_MAX_UNITS];
    const float bay = home_block_bay(hash_combine(seed, 6u));
    const float len = rng_range(&r, 24.0f, 150.0f);
    const int n = home_block_sections(arch, form, storeys, hash_combine(seed, 2u), len, bay, w, 8);
    if (n <= 0) return 0;
    float front;
    float depth = home_block_depth_want(arch, form, podium, storeys, bay, hash_combine(seed, 3u), &front);
    if (rng_float(&r) < 0.35f) depth += rng_range(&r, 8.0f, 22.0f);   /* (the estates' deeper strips: room behind for an arm) */
    const uint32_t scheme = hash_combine(seed, 4u);
    const uint8_t court = (uint8_t)(!suburb && rng_float(&r) < 0.5f);
    float x = 0.0f;
    for (int k = 0; k < n; ++k) {
        HomePlot *p = &P[k];
        memset(p, 0, sizeof(*p));
        p->tx = 1.0f; p->nz = 1.0f;
        p->u0 = x; p->u1 = x + w[k];
        x += w[k];
        p->depth = depth; p->front = front;
        p->seed = hash_combine(seed, (uint32_t)k + 1u);
        p->road = hash_combine(seed, 5u);
        p->arch = (uint8_t)arch; p->unit = (uint8_t)k; p->units = (uint8_t)n;
        p->storeys = (uint8_t)storeys; p->region = (uint8_t)home_style_region(style); p->style = (uint8_t)style;
        p->bays = (uint8_t)floorf(w[k] / bay + 0.5f);
        p->court = court;
        p->scheme = scheme;
        p->form = (uint8_t)form; p->podium = (uint8_t)podium;
        p->podE = podium ? 2.0f + hash_float(hash_combine(seed, 0x90DEu)) : 0.0f;   /* (HM9a2a: round its ends, as plots.c's lines) */
        p->back = HPB_OPEN;
    }
    return n;
}
static uint32_t block_seed(int ba, int s) { return hash_combine(0xB10C5u + (uint32_t)ba * 7919u, (uint32_t)s); }

/* the block's flats (for the budgets: a block's triangles a flat): its sections' bays of flats, two bays a flat, a storey */
static int block_flats(const HGraph *g) {
    const HBlock *b = &g->bk;
    int bays = 0;
    for (int u = 0; u < g->nunit; ++u) bays += (int)floorf((g->unit[u].x1 - g->unit[u].x0) / b->bay + 0.5f) - b->coreBays;
    const int floors = b->storeys - (b->ground != BLKG_FLATS);
    const int f = bays / 2 * floors;
    return f > 0 ? f : 1;
}

static void block_view(int argc, char **argv) {
    const int ba = strcmp(argv[2], "brutalist") == 0 ? 2 : strcmp(argv[2], "flats") == 0;
    const int arch = BARCH_ID[ba];
    HomePlot P[HG_MAX_UNITS];
    HGraph *g = (HGraph *)malloc(sizeof(HGraph));
    const int n = make_block(arch, block_seed(ba, atoi(argv[3])), P);
    if (argc > 8) home_block_force_extras(atoi(argv[8]));   /* HM9a3 */
    if (argc > 9) home_block_force_kit(atoi(argv[9]));
    char *gb = (char *)malloc(1 << 16);
    BLog glog = { gb, 1 << 16, 0 };
    gb[0] = 0;
    home_build(P, n, 0.5f, g, &glog);
    printf("%s", gb);
    FaceList L = { 0 };
    float dy[HG_MAX_UNITS] = { 0 };
    HShellStats hs;
    memset(&hs, 0, sizeof(hs));
    if (argc > 7 && strcmp(argv[7], "kit") == 0) {
        PmMesh M = { 0 };
        Pm pm;
        pm_begin(&pm, &M, NULL, PM_LOD0);
        HDress D;
        memset(&D, 0, sizeof(D));
        D.pm = &pm; D.sx = 1.0f;
        BLog log = { gb, 1 << 16, 0 };
        gb[0] = 0;
        D.log = &log;
        home_shell_kit(g, dy, collect_face, &L, &hs, &D);
        kit_faces(&M, &L);
        printf("%s", gb);
    } else home_shell(g, argc > 7 ? atoi(argv[7]) : HSH_NEAR, dy, collect_face, &L, &hs);
    Image im = { 1600, 1200, NULL };
    im.p = (unsigned char *)malloc((size_t)im.w * im.h * 3);
    for (int i = 0; i < im.w * im.h; ++i) { im.p[i * 3] = 30; im.p[i * 3 + 1] = 34; im.p[i * 3 + 2] = 40; }
    draw_shell(&im, 0, 0, im.w, im.h, &L, (float)atof(argv[5]), argc > 6 ? (float)atof(argv[6]) : 15.0f);
    stbi_write_png(argv[4], im.w, im.h, 3, im.p, im.w * 3);
    printf("%d faces, %d triangles, %d solids, %d openings, %d windows; %d flats\n", L.n, hs.tris, hs.solids, hs.openings, hs.windows, block_flats(g));
    home_block_force_extras(0);
    home_block_force_kit(-1);
    free(gb);
}

/* HM8b2: each region's kit forced on every block of an archetype in turn (home_block_force_kit), dressed: what it sets down
 * against its profile (the kit-coverage rule): balconies changed by kind (the owners' draws over every balcony a storey),
 * the windows' cages, grilles and units, condensers and dishes a flat, the roofs' tanks a section, the rest a block; the
 * instances a block, a section's most and the blocks over a section's budget; the neon boards a block */
static int block_kits(int arch, int seeds, HGraph *g, HDress *D1, PmInstances *I1) {
    static const struct { int id; const char *name; } M[] = {
        { PMK_R_ENC_LIGHTS, "lights" }, { PMK_R_ENC_SHEET, "sheet" }, { PMK_R_BARS, "bars" }, { PMK_H_CAGE, "cage" },
        { PMK_H_GRILLE_ORN, "grille_orn" }, { PMK_H_AWNING, "awning" }, { PMK_H_AWNING_TIN, "tin_hood" }, { PMK_R_AC_BLOCK, "condenser" },
        { PMK_R_WINDOW_AC, "window_unit" }, { PMK_R_DISH, "dish" }, { PMK_R_POLES, "poles" }, { PMK_R_LINE, "line" },
        { PMK_R_TANK_POLY, "tank_poly" }, { PMK_R_TANK_STEEL, "tank_steel" }, { PMK_R_TANK_FIBRE, "tank_fibre" }, { PMK_R_WT_TANK, "water_tower" },
        { PMK_R_SOLAR_ROW, "solar_row" }, { PMK_R_AERIAL_YAGI, "aerial" }, { PMK_R_GAS_MAIN, "gas_main" }, { PMK_H_DOWNPIPE, "riser" },
        { PMK_R_CABLES, "cables" }, { PMK_R_EUROBIN, "eurobin" }, { PMK_R_EUROBIN_DOME, "domed_bin" }, { PMK_R_CONTAINER, "container" },
        { PMK_R_DUMPSTER, "dumpster" }, { PMK_R_LOUVRE_DOOR, "louvre" }, { PMK_H_MAILBOX, "mailbox" }, { PMK_R_SACK, "sack" } };
    enum { NM = (int)(sizeof(M) / sizeof(M[0])) };
    int failures = 0;
    HomePlot P[HG_MAX_UNITS];
    float dy[HG_MAX_UNITS] = { 0 };
    FaceList L = { 0 };
    printf("  kits (%s, %d blocks each):\n", BARCH[barch_index(arch)], seeds);
    for (int kit = 0; kit < BKIT_COUNT; ++kit) {
        home_block_force_kit(kit);
        long cnt[NM] = { 0 }, blocksWith[NM] = { 0 }, inst = 0, flats = 0, signs = 0, sections = 0;
        long balcN = 0, balcC[BKC_COUNT] = { 0 }, framedB = 0, spandB = 0, plantB = 0;
        int blocks = 0, maxUnit = 0, over = 0;
        HBlockKitStats ks;
        memset(&ks, 0, sizeof(ks));
        home_block_kit_stats(&ks);
        HBlockLivedStats ls;   /* HM8b3 */
        memset(&ls, 0, sizeof(ls));
        home_block_lived_stats(&ls);
        for (int s = 0; s < seeds; ++s) {
            const uint32_t seed = block_seed(barch_index(arch), s);
            const int n = make_block(arch, seed, P);
            if (!n) continue;
            home_build(P, n, hash_float(hash_combine(seed, 0xAFFu)), g, NULL);
            if (g->empty) continue;
            blocks++;
            sections += g->nunit;
            flats += block_flats(g);
            L.n = 0;
            const long fr0 = ks.frames;
            dress_row(g, dy, s & 1 ? -1.0f : 1.0f, I1, D1, &L, NULL);
            framedB += ks.frames > fr0; spandB += g->bk.spandrel != 0; plantB += g->bk.planted != 0;   /* (HM9a3) */
            inst += D1->st.instances;
            if (D1->st.maxUnit > maxUnit) maxUnit = D1->st.maxUnit;
            over += D1->st.repairs[HDR_BUDGET] > 0;
            int has[NM] = { 0 };
            for (uint32_t i = 0; i < I1->n; ++i)
                for (int q = 0; q < NM; ++q) if ((int)I1->v[i].module == M[q].id) { cnt[q]++; has[q] = 1; }
            for (int q = 0; q < NM; ++q) blocksWith[q] += has[q];
            for (int i = 0; i < L.n; ++i) {
                if (L.f[i].surf == HF_SIGN) signs++;
            }
            /* the owners' draws over every balcony a storey */
            HBlkBalc bl[BLK_BALC_MAX];
            for (int f = 0; f < 2; ++f) {
                const int nb = home_block_balconies(g, f, bl, BLK_BALC_MAX);
                for (int q = 0; q < nb; ++q)
                    for (int k = 1; k < g->bk.storeys; ++k) { balcC[home_block_balc_change(g, f, k, bl[q].i0, bl[q].i1, bl[q].corner)]++; balcN++; }
            }
        }
        home_block_kit_stats(NULL);
        home_block_lived_stats(NULL);
        const double Bk = blocks ? blocks : 1, Fl = flats ? flats : 1, Bn = balcN ? balcN : 1, Wn = ks.windows ? (double)ks.windows : 1.0;
        printf("    %-4s %6.0f instances a block (a section's most %d, %d of %d blocks over budget); balconies glazed %.0f%% boxed %.0f%% caged %.0f%% grilled %.0f%% awning %.0f%%; %.2f signs a block\n",
               home_block_kit_name(kit), inst / Bk, maxUnit, over, blocks, 100.0 * balcC[BKC_GLAZED] / Bn, 100.0 * balcC[BKC_BOXED] / Bn,
               100.0 * balcC[BKC_CAGED] / Bn, 100.0 * balcC[BKC_GRILLED] / Bn, 100.0 * balcC[BKC_AWNING] / Bn, signs / Bk);
        printf("         a flat: condensers %.2f (rows %.2f, clusters %.2f, %.2f wanted with no room), dishes %.2f; a section: tanks %.1f\n",
               cnt[7] / Fl, ks.acRow / Fl, ks.acCluster / Fl, ks.acLost / Fl, cnt[9] / Fl, (cnt[12] + cnt[13] + cnt[14] + cnt[15]) / (sections ? (double)sections : 1.0));
        printf("         the flats' windows (%.0f a block, %.0f%% open): cages %.1f%%, grilles %.1f%%, ornamental %.1f%%, box cages %.1f%%, window units %.1f%%\n",
               ks.windows / Bk, 100.0 * ks.open / Wn, 100.0 * ks.wk[1] / Wn, 100.0 * ks.wk[2] / Wn, 100.0 * ks.wk[3] / Wn, 100.0 * ks.wk[4] / Wn, 100.0 * ks.wk[5] / Wn);
        printf("         lived in: %.1f parapet streaks, %.1f gallery lamps, %.1f void deck lamps, %.1f balcony lamps a block; banks %.2f a block (%.1f modules each), cores %.2f no room, %.2f inside; stores %.2f a block\n",
               ls.streaks / Bk, ls.galleryLamps / Bk, ls.voidLamps / Bk, ls.balcLamps / Bk, ls.banks / Bk, ls.banks ? (double)ls.bankMods / ls.banks : 0.0,
               ls.bankNoRoom / Bk, ls.bankInside / Bk, ls.stores / Bk);
        if (arch == HOME_BRUTALIST)   /* HM9a3 */
            printf("         %s: frames %.2f a block (%.0f%% of blocks), slogans %.2f (%.2f with no room), planted troughs %.1f; spandrels on %.0f%%, planted schemes %.0f%%\n",
                   home_block_forced_extras() ? "forced" : "the concrete and kit", ks.frames / Bk, 100.0 * framedB / Bk, ls.slogans / Bk, ls.sloganNoRoom / Bk,
                   ls.planted / Bk, 100.0 * spandB / Bk, 100.0 * plantB / Bk);
        printf("         blocks with:");
        for (int q = 0; q < NM; ++q) if (blocksWith[q]) printf(" %s %.0f%%", M[q].name, 100.0 * blocksWith[q] / Bk);
        printf("\n");
        if (over * 20 > blocks) { printf("FAIL: kit %s: %d of %d blocks over a section's budget\n", home_block_kit_name(kit), over, blocks); failures++; }
    }
    home_block_force_kit(-1);
    free(L.f);
    return failures;
}

static int block_lab(int seeds, const char *out, int verbose) {
    HGraph *g = (HGraph *)malloc(sizeof(HGraph)), *g2 = (HGraph *)malloc(sizeof(HGraph));
    char *buf = (char *)malloc(1 << 16);
    HomePlot P[HG_MAX_UNITS];
    int failures = 0;
    printf("home_lab --blocks: %d blocks an archetype\n", seeds);
    FaceList L = { 0 }, L2 = { 0 };
    PmInstances I1 = { 0 };
    HDress D1;
    memset(&D1, 0, sizeof(D1));
    for (int ba = 0; ba < 3; ++ba) {
        const int arch = BARCH_ID[ba];
        int shown = 0, blocks = 0, empty = 0, invalid = 0, fallback = 0, nondet = 0, noplot = 0;
        int levels[4] = { 0 }, access[BLKA_COUNT] = { 0 }, ground[BLKG_COUNT] = { 0 }, finish[BLKF_COUNT] = { 0 }, plan[BLKP_COUNT] = { 0 };
        int hoods[3] = { 0 }, colour[3] = { 0 }, storeys[BLK_MAX_STOREYS + 1] = { 0 }, sections[9] = { 0 }, scissor = 0, lifts = 0;
        int form[BRF_COUNT] = { 0 }, podium = 0, crown = 0, stepped = 0, terrace = 0;   /* HM9a1 */
        int balc[BLKB_COUNT] = { 0 }, bface[4] = { 0 }, bstacks = 0;   /* HM8b1 */
        double ms = 0.0;
        g_nrep = g_nrej = 0;
        for (int s = 0; s < seeds; ++s) {
            const uint32_t seed = block_seed(ba, s);
            const int n = make_block(arch, seed, P);
            if (!n) { noplot++; continue; }
            const float aff = hash_float(hash_combine(seed, 0xAFFu));
            BLog log = { buf, 1 << 16, 0 };
            buf[0] = 0;
            const clock_t t0 = clock();
            home_build(P, n, aff, g, &log);
            ms += 1000.0 * (double)(clock() - t0) / CLOCKS_PER_SEC;
            count_tags(buf, "  repair ", g_rep, &g_nrep, s);
            count_tags(buf, "  rejected ", g_rej, &g_nrej, s);
            if (s == verbose) printf("--- %s seed %d ---\n%s", BARCH[ba], s, buf);
            if (g->empty) {
                if (shown++ < 3) printf("FAIL: %s seed %d left no block\n%s", BARCH[ba], s, buf);
                empty++; failures++;
                continue;
            }
            blocks++;
            levels[g->level & 3]++;
            const HBlock *b = &g->bk;
            access[b->access]++; ground[b->ground]++; finish[b->finish]++; plan[b->plan]++; hoods[b->hoods]++; colour[b->colour]++;
            storeys[b->storeys <= BLK_MAX_STOREYS ? b->storeys : BLK_MAX_STOREYS]++; sections[g->nunit < 8 ? g->nunit : 8]++;
            if (b->brut) {
                form[b->form < BRF_COUNT ? b->form : 0]++; podium += b->podium; crown += b->crown; terrace += b->setback > 0.0f;
                int st = 0;
                for (int u = 1; u < g->nunit; ++u) st |= b->secS[u] != b->secS[0];
                stepped += st;
            }
            scissor += b->scissor; lifts += b->lift;
            balc[b->balc]++; if (b->balc) bface[b->balcFace & 3]++;
            { HBlkBalc tmp[BLK_BALC_MAX]; bstacks += home_block_balconies(g, 0, tmp, BLK_BALC_MAX) + home_block_balconies(g, 1, tmp, BLK_BALC_MAX); }
            if (!home_validate(g, NULL)) {
                BLog l2 = { buf, 1 << 16, 0 };
                buf[0] = 0;
                home_validate(g, &l2);
                if (shown++ < 3) printf("FAIL: %s seed %d accepted invalid:\n%s", BARCH[ba], s, buf);
                invalid++; failures++;
            }
            for (int lv = 1; lv <= 3 && s % 4 == 0; ++lv) {
                home_build_at(P, n, aff, lv, g2, NULL);
                if (g2->empty || !home_validate(g2, NULL) || g2->level < lv) {
                    BLog l2 = { buf, 1 << 16, 0 };
                    buf[0] = 0;
                    home_build_at(P, n, aff, lv, g2, &l2);
                    if (shown++ < 3) printf("FAIL: %s seed %d from level %d: %s\n%s", BARCH[ba], s, lv, g2->empty ? "no block" : "invalid", buf);
                    fallback++; failures++;
                }
            }
            home_build(P, n, aff, g2, NULL);
            if (memcmp(g, g2, sizeof(HGraph)) != 0) {
                if (shown++ < 3) printf("FAIL: %s seed %d differs when built twice\n", BARCH[ba], s);
                nondet++; failures++;
            }
        }
        const int B = blocks ? blocks : 1;
        printf("%s: %d blocks (%d plots too short); accepted at level 0 %.1f%%, 1 %.1f%%, 2 %.1f%%, the simplest %.2f%%; %d empty, %d invalid, %d not deterministic, %d fallbacks failed; %.3f ms a block\n",
               BARCH[ba], blocks, noplot, 100.0 * levels[0] / B, 100.0 * levels[1] / B, 100.0 * levels[2] / B, 100.0 * levels[3] / B,
               empty, invalid, nondet, fallback, ms / B);
        printf("  access:");
        for (int k = 0; k < BLKA_COUNT; ++k) printf(" %s %.1f%%", home_block_access_name(k), 100.0 * access[k] / B);
        printf("\n  ground:");
        for (int k = 0; k < BLKG_COUNT; ++k) printf(" %s %.1f%%", home_block_ground_name(k), 100.0 * ground[k] / B);
        printf("; finish:");
        for (int k = 0; k < BLKF_COUNT; ++k) printf(" %s %.1f%%", home_block_finish_name(k), 100.0 * finish[k] / B);
        printf("\n  plan:");
        for (int k = 0; k < BLKP_COUNT; ++k) printf(" %s %.1f%%", home_block_plan_name(k), 100.0 * plan[k] / B);
        printf("; hoods none %.0f%% hoods %.0f%% sunshades %.0f%%; colour none %.0f%% by bay %.0f%% by band %.0f%%; lifts %.0f%%, scissor stairs %.0f%%\n",
               100.0 * hoods[0] / B, 100.0 * hoods[1] / B, 100.0 * hoods[2] / B, 100.0 * colour[0] / B, 100.0 * colour[1] / B, 100.0 * colour[2] / B,
               100.0 * lifts / B, 100.0 * scissor / B);
        printf("  balconies:");
        for (int k = 0; k < BLKB_COUNT; ++k) printf(" %s %.1f%%", home_block_balc_name(k), 100.0 * balc[k] / B);
        printf("; on the front %.1f%%, the back %.1f%%, both %.1f%%; %.1f stacks a block\n", 100.0 * bface[1] / B, 100.0 * bface[2] / B, 100.0 * bface[3] / B, (double)bstacks / B);
        printf("  storeys:");
        for (int k = 2; k <= BLK_MAX_STOREYS; ++k) if (storeys[k]) printf(" %d %.1f%%", k, 100.0 * storeys[k] / B);
        printf("; sections:");
        for (int k = 1; k <= 8; ++k) if (sections[k]) printf(" %d %.1f%%", k, 100.0 * sections[k] / B);
        printf("\n");
        if (arch == HOME_BRUTALIST) {
            printf("  forms:");
            for (int k = 0; k < BRF_COUNT; ++k) printf(" %s %.1f%%", home_block_form_name(k), 100.0 * form[k] / B);
            printf("; podium %.1f%%, crown %.1f%%, stepped wings %.1f%%, terraced back %.1f%%\n", 100.0 * podium / B, 100.0 * crown / B, 100.0 * stepped / B, 100.0 * terrace / B);
        }
        print_tags("repairs", g_rep, g_nrep, B);
        print_tags("rejects", g_rej, g_nrej, B);
        if (levels[0] < blocks / 2) { printf("FAIL: %s: under half the blocks accepted at level 0\n", BARCH[ba]); failures++; }

        /* the shells (a block in four: they are big), both levels */
        double nearT = 0.0, farT = 0.0, sms = 0.0, flats = 0.0, nearB = 0.0, farB = 0.0, nearBal[2] = { 0.0, 0.0 };
        int nBal[2] = { 0, 0 };
        double nearF[BRF_COUNT] = { 0 }, farF[BRF_COUNT] = { 0 }, flatsF[BRF_COUNT] = { 0 };   /* (HM9a2a: brutalist by form) */
        int nF[BRF_COUNT] = { 0 };
        int nearMax = 0, farMax = 0, sb = 0, bad = 0, zf = 0, snd = 0;
        float dy[HG_MAX_UNITS] = { 0 };
        const int every = seeds >= 400 ? 4 : 1;
        for (int s = 0; s < seeds; s += every) {
            const int n = make_block(arch, block_seed(ba, s), P);
            if (!n) continue;
            home_build(P, n, hash_float(hash_combine(block_seed(ba, s), 0xAFFu)), g, NULL);
            if (g->empty) continue;
            const float top = home_top(g);
            const int fl = block_flats(g);
            for (int lod = 0; lod < 2; ++lod) {
                L.n = 0;
                HShellStats hs;
                const clock_t t0 = clock();
                home_shell(g, lod, dy, collect_face, &L, &hs);
                sms += 1000.0 * (double)(clock() - t0) / CLOCKS_PER_SEC;
                if (lod == HSH_NEAR) { nearT += hs.tris; nearB += hs.tris; if (hs.tris > nearMax) nearMax = hs.tris; nearBal[g->bk.balc != BLKB_NONE] += hs.tris; nBal[g->bk.balc != BLKB_NONE]++; }
                else { farT += hs.tris; farB += hs.tris; if (hs.tris > farMax) farMax = hs.tris; }
                if (g->bk.brut) { if (lod == HSH_NEAR) nearF[g->bk.form] += hs.tris; else farF[g->bk.form] += hs.tris; }
                for (int i = 0; i < L.n; ++i) {
                    const char *why = "";
                    if (!face_bad(g, &L.f[i], top, &why)) continue;
                    if (shown++ < 4) printf("FAIL: %s seed %d %s face %d (surface %d): %s\n", BARCH[ba], s, lod ? "far" : "near", i, L.f[i].surf, why);
                    bad++; failures++;
                    break;
                }
                for (int i = 0; i < L.n && s % (8 * every) == 0; ++i)
                    for (int j = i + 1; j < L.n; ++j) {
                        const double ov = coplanar_overlap(&L.f[i], &L.f[j]);
                        if (ov < 2e-3) continue;
                        if (shown++ < 6) {
                            printf("FAIL: %s seed %d %s: surfaces %d and %d share %.4f m2 in one plane\n", BARCH[ba], s, lod ? "far" : "near", L.f[i].surf, L.f[j].surf, ov);
                            for (int w = 0; w < 2; ++w) {
                                const HShellFace *f = &L.f[w ? j : i];
                                float mn[3] = { 1e9f, 1e9f, 1e9f }, mx[3] = { -1e9f, -1e9f, -1e9f };
                                for (int q = 0; q < f->n; ++q)
                                    for (int k = 0; k < 3; ++k) { mn[k] = fminf(mn[k], f->p[q][k]); mx[k] = fmaxf(mx[k], f->p[q][k]); }
                                printf("    surface %d: x %.3f..%.3f y %.3f..%.3f z %.3f..%.3f\n", f->surf, mn[0], mx[0], mn[1], mx[1], mn[2], mx[2]);
                            }
                        }
                        zf++; failures++;
                        i = L.n;
                        break;
                    }
                if (s % (16 * every) == 0) {
                    L2.n = 0;
                    home_shell(g, lod, dy, collect_face, &L2, NULL);
                    if (L2.n != L.n || faces_hash(&L) != faces_hash(&L2)) {
                        if (shown++ < 4) printf("FAIL: %s seed %d: its %s shell differs when built twice\n", BARCH[ba], s, lod ? "far" : "near");
                        snd++; failures++;
                    }
                }
            }
            flats += fl;
            if (g->bk.brut) { flatsF[g->bk.form] += fl; nF[g->bk.form]++; }
            sb++;
        }
        printf("  shells: near %.0f triangles a block (most %d), %.0f a flat; far %.0f a block (most %d), %.1f a flat; %.2f ms a block (both levels); %d bad, %d not deterministic, %d z-fighting\n",
               nearT / (sb ? sb : 1), nearMax, nearB / (flats > 0 ? flats : 1), farT / (sb ? sb : 1), farMax, farB / (flats > 0 ? flats : 1),
               sms / (sb ? sb : 1), bad, snd, zf);
        printf("  near with balconies %.0f triangles a block, without %.0f\n", nearBal[1] / (nBal[1] ? nBal[1] : 1), nearBal[0] / (nBal[0] ? nBal[0] : 1));
        if (arch == HOME_BRUTALIST) {   /* (HM9a2a: the horseshoe's facet set against these; home_lab --horseshoe) */
            printf("  by form (near a flat, far a block):");
            for (int f = 0; f < BRF_COUNT; ++f)
                if (nF[f]) printf(" %s %.0f, %.0f (%d);", home_block_form_name(f), nearF[f] / (flatsF[f] > 0 ? flatsF[f] : 1), farF[f] / nF[f], nF[f]);
            printf("\n");
        }

        /* the dressing (a block in eight) */
        long inst = 0;
        int dressed = 0, improper = 0, maxUnit = 0, overBudget = 0;
        double dms = 0.0;
        for (int s = 0; s < seeds; s += 2 * every) {
            const int n = make_block(arch, block_seed(ba, s), P);
            if (!n) continue;
            home_build(P, n, 0.5f, g, NULL);
            if (g->empty) continue;
            BLog log = { buf, 1 << 16, 0 };
            buf[0] = 0;
            const clock_t t0 = clock();
            dress_row(g, dy, s & 1 ? -1.0f : 1.0f, &I1, &D1, NULL, &log);
            dms += 1000.0 * (double)(clock() - t0) / CLOCKS_PER_SEC;
            dressed++;
            inst += D1.st.instances;
            if (D1.st.maxUnit > maxUnit) maxUnit = D1.st.maxUnit;
            overBudget += D1.st.repairs[HDR_BUDGET] > 0;
            for (uint32_t i = 0; i < I1.n; ++i) {
                const float *x = I1.v[i].xf;
                int ok = pm_module_is_house(I1.v[i].module);
                for (int k = 0; k < 12 && ok; ++k) ok = isfinite(x[k]);
                const double det = (double)x[0] * (x[5] * x[10] - x[6] * x[9]) - (double)x[1] * (x[4] * x[10] - x[6] * x[8]) + (double)x[2] * (x[4] * x[9] - x[5] * x[8]);
                if (!ok || det <= 0.0) {
                    if (shown++ < 4) printf("FAIL: %s seed %d: instance %u (module %d) %s\n", BARCH[ba], s, i, I1.v[i].module, ok ? "mirrored" : "bad");
                    improper++; failures++;
                    break;
                }
            }
        }
        printf("  dressed: %.1f kit instances a block (a section's most %d; %d blocks over a section's budget), %.2f ms a block (shell and kit); %d improper\n",
               (double)inst / (dressed ? dressed : 1), maxUnit, overBudget, dms / (dressed ? dressed : 1), improper);
        failures += block_kits(arch, seeds >= 400 ? seeds / 8 : seeds, g, &D1, &I1);   /* HM8b2 */
        if (arch == HOME_BRUTALIST) {   /* HM9a3: the extras forced on every block, their coverage by kit */
            home_block_force_extras(BLX_SPANDREL | BLX_PLANTED | BLX_FRAMES | BLX_SLOGAN);
            failures += block_kits(arch, seeds >= 400 ? seeds / 8 : seeds, g, &D1, &I1);
            home_block_force_extras(0);
        }

        if (out) {
            /* a sheet of twelve blocks each way: near shells from the street's corner, and from above */
            for (int view = 0; view < 3; ++view) {
                const int cols = 4, cw = 600, chh = 420, rows = 3;
                Image im = { cols * cw, rows * chh, NULL };
                im.p = (unsigned char *)malloc((size_t)im.w * im.h * 3);
                for (int i = 0; i < im.w * im.h; ++i) { im.p[i * 3] = 30; im.p[i * 3 + 1] = 34; im.p[i * 3 + 2] = 40; }
                for (int c = 0; c < cols * rows; ++c) {
                    const int n = make_block(arch, block_seed(ba, c), P);
                    if (!n) continue;
                    home_build(P, n, 0.5f, g, NULL);
                    if (g->empty) continue;
                    const int x0 = (c % cols) * cw, y0 = (c / cols) * chh;
                    char label[128];
                    snprintf(label, sizeof(label), "%d: %s %s %s %dst %s L%d", c, home_block_access_name(g->bk.access), home_block_ground_name(g->bk.ground),
                             home_block_finish_name(g->bk.finish), g->bk.storeys, home_block_balc_name(g->bk.balc), g->level);
                    text(&im, x0 + 6, y0 + 4, label, 0xF0E8D0);
                    L.n = 0;
                    home_shell(g, view == 2 ? HSH_FAR : HSH_NEAR, dy, collect_face, &L, NULL);
                    draw_shell(&im, x0, y0, cw, chh, &L, view == 1 ? 0.0f : -32.0f, view == 1 ? 89.0f : 18.0f);
                }
                char path[512];
                snprintf(path, sizeof(path), "%s/block_%s_%s.png", out, BARCH[ba], view == 0 ? "near" : view == 1 ? "plan" : "far");
                if (stbi_write_png(path, im.w, im.h, 3, im.p, im.w * 3)) printf("  wrote %s\n", path);
                free(im.p);
            }
        }
    }
    free(L.f); free(L2.f);
    free(g); free(g2); free(buf);
    printf(failures ? "home_lab --blocks: %d failures\n" : "home_lab --blocks: ok\n", failures);
    return failures ? 1 : 0;
}

/* ---------------------------------------------------------------------------
 * HM9a2a: horseshoes (A27's: home_block_horseshoe's facets, each its own graph, mitred where they meet)
 *
 *   home_lab --horseshoe [seeds] [out.png]           chains: built, alike, their joints closed, z-fighting none (within a
 *                                                    facet and across each joint), triangles a flat; one drawn whole
 *   home_lab --horseshoeview SEED OUT.png YAW [PITCH [kit|far]]   one chain, large, in the world's frame
 * ------------------------------------------------------------------------- */

static uint32_t hs_chain_seed(int s) { return hash_combine(0x4055Eu, (uint32_t)s); }

/* a facet's faces into the chain's frame (the world's, about its centre) */
static void facet_to_world(const HGraph *g, FaceList *L, int from) {
    for (int i = from; i < L->n; ++i) {
        HShellFace *f = &L->f[i];
        for (int q = 0; q < f->n; ++q) {
            const float x = f->p[q][0] + g->u0, z = f->p[q][2];
            f->p[q][0] = (float)(g->ox + g->tx * x + g->nx * z);
            f->p[q][2] = (float)(g->oz + g->tz * x + g->nz * z);
        }
        const float nx = f->nrm[0], nz = f->nrm[2];
        f->nrm[0] = g->tx * nx + g->nx * nz;
        f->nrm[2] = g->tz * nx + g->nz * nz;
    }
}

/* chain s's facets built into g[0..n-1]; their faces (lod; kit: dressed) into L in the world's frame, each facet's from at[k] */
static int build_chain(int s, HGraph *g, HomePlot *P, int lod, int kit, FaceList *L, int *at, HShellStats *hs, char *buf) {
    const uint32_t h = hs_chain_seed(s);
    const int n = home_block_horseshoe(h, 0, 0.0, 0.0, -1.5707963, 500.0, P, 8);
    const uint32_t scheme = hash_combine(h, 4u);
    for (int k = 0; k < n; ++k) {
        P[k].style = (uint8_t)(hash_combine(h, 9u) % HS_COUNT);
        P[k].region = (uint8_t)home_style_region(P[k].style);
        P[k].road = hash_combine(h, 5u); P[k].scheme = scheme; P[k].court = 1;
        BLog log = { buf, 1 << 16, 0 };
        if (buf) buf[0] = 0;
        home_build(&P[k], 1, 0.5f, &g[k], buf ? &log : NULL);
        if (!L) continue;
        float dy[HG_MAX_UNITS] = { 0 };
        at[k] = L->n;
        HShellStats one;
        memset(&one, 0, sizeof(one));
        if (kit) {
            PmMesh M = { 0 };
            Pm pm;
            pm_begin(&pm, &M, NULL, PM_LOD0);
            HDress D;
            memset(&D, 0, sizeof(D));
            D.pm = &pm; D.sx = 1.0f;
            home_shell_kit(&g[k], dy, collect_face, L, &one, &D);
            kit_faces(&M, L);
        } else home_shell(&g[k], lod, dy, collect_face, L, &one);
        if (hs) { hs->tris += one.tris; hs->solids += one.solids; hs->openings += one.openings; hs->windows += one.windows; }
        facet_to_world(&g[k], L, at[k]);
    }
    if (L) at[n] = L->n;
    return n;
}

static void horseshoe_view(int argc, char **argv) {
    HGraph *g = (HGraph *)malloc(sizeof(HGraph) * 8);
    HomePlot P[8];
    char *buf = (char *)malloc(1 << 16);
    FaceList L = { 0 };
    int at[9];
    HShellStats hs;
    memset(&hs, 0, sizeof(hs));
    const int kit = argc > 6 && strcmp(argv[6], "kit") == 0, lod = argc > 6 && strcmp(argv[6], "far") == 0 ? HSH_FAR : HSH_NEAR;
    const int n = build_chain(atoi(argv[2]), g, P, lod, kit, &L, at, &hs, buf);
    if (!n) { printf("no horseshoe fits\n"); return; }
    const HBlock *b = &g[0].bk;
    printf("%d facets, %d storeys, bay %.2f, depth %.1f, gallery %.1f, %s balconies, mitre %.1f degrees; levels",
           n, b->storeys, b->bay, b->depth, b->galW, b->balc == BLKB_LOGGIA ? "loggia" : "strip", 2.0 * atan(P[0].mit[1]) * 57.29578);
    for (int k = 0; k < n; ++k) printf(" %d%s", g[k].level, g[k].bk.tower ? "t" : "");
    printf("\n");
    Image im = { 1600, 1200, NULL };
    im.p = (unsigned char *)malloc((size_t)im.w * im.h * 3);
    for (int i = 0; i < im.w * im.h; ++i) { im.p[i * 3] = 30; im.p[i * 3 + 1] = 34; im.p[i * 3 + 2] = 40; }
    draw_shell(&im, 0, 0, im.w, im.h, &L, (float)atof(argv[4]), argc > 5 ? (float)atof(argv[5]) : 25.0f);
    stbi_write_png(argv[3], im.w, im.h, 3, im.p, im.w * 3);
    printf("%d faces, %d triangles\n", L.n, hs.tris);
    free(im.p); free(L.f); free(g); free(buf);
}

static int horseshoe_lab(int seeds, const char *out) {
    HGraph *g = (HGraph *)malloc(sizeof(HGraph) * 8), *g2 = (HGraph *)malloc(sizeof(HGraph) * 8);
    HomePlot P[8], P2[8];
    char *buf = (char *)malloc(1 << 16);
    int failures = 0, chains = 0, none = 0, shown = 0, nf[9] = { 0 }, levels[4] = { 0 }, towers = 0, facets = 0, loggia = 0;
    double nearTris = 0.0, farTris = 0.0, flats = 0.0;
    int nearMax = 0;
    printf("home_lab --horseshoe: %d chains\n", seeds);
    FaceList L = { 0 }, L2 = { 0 };
    int at[9], at2[9];
    for (int s = 0; s < seeds; ++s) {
        HShellStats hs;
        memset(&hs, 0, sizeof(hs));
        L.n = 0;
        const int n = build_chain(s, g, P, HSH_NEAR, 0, &L, at, &hs, buf);
        if (!n) { none++; continue; }
        chains++; nf[n]++;
        int bad = 0;
        for (int k = 0; k < n; ++k) {
            const HBlock *b = &g[k].bk, *b0 = &g[0].bk;
            facets++;
            levels[g[k].level & 3]++;
            towers += b->tower;
            loggia += b->balc == BLKB_LOGGIA;
            if (g[k].empty) { if (shown++ < 6) printf("FAIL: chain %d facet %d left empty\n%s", s, k + 1, buf); bad++; continue; }
            if (!b->facet || b->form != BRF_HORSESHOE || b->access != BLKA_GALLERY) { if (shown++ < 6) printf("FAIL: chain %d facet %d not a facet (form %d access %d)\n", s, k + 1, b->form, b->access); bad++; }
            if (fabsf(b->depth - P[k].body) > 1e-3f || b->storeys != b0->storeys || fabsf(b->bay - b0->bay) > 1e-4f ||
                fabsf(g[k].storeyH - g[0].storeyH) > 1e-4f || fabsf(g[k].plinth - g[0].plinth) > 1e-4f || fabsf(b->galW - b0->galW) > 1e-4f ||
                b->balc != b0->balc || b->finish != b0->finish || b->colour != b0->colour) {
                if (shown++ < 6) printf("FAIL: chain %d facet %d unlike the first (depth %.2f/%.2f storeys %d/%d)\n", s, k + 1, b->depth, P[k].body, b->storeys, b0->storeys);
                bad++;
            }
            if (!home_validate(&g[k], NULL)) { if (shown++ < 6) printf("FAIL: chain %d facet %d breaks its rules\n", s, k + 1); bad++; }
            /* the joint with the next: the long faces' corners, the court faces' corners, the gallery's edge, one place */
            if (k + 1 < n) {
                const HVol *m = &g[k].vol[0], *m1 = &g[k + 1].vol[0];
                const double zs[3] = { m->z1, m->z0, m->z0 - b->galW };
                for (int q = 0; q < 3; ++q) {
                    double xa, xe, ya, ye, ax, az, bx, bz;
                    home_block_run(&g[k], zs[q], &xa, &xe);
                    home_block_run(&g[k + 1], zs[q], &ya, &ye);
                    home_to_world(&g[k], (float)xe, (float)zs[q], &ax, &az);
                    home_to_world(&g[k + 1], (float)ya, (float)zs[q], &bx, &bz);
                    if (hypot(ax - bx, az - bz) > 5e-3) {
                        if (shown++ < 6) printf("FAIL: chain %d joint %d-%d open %.3f m at depth %.1f\n", s, k + 1, k + 2, hypot(ax - bx, az - bz), zs[q]);
                        bad++;
                    }
                }
                (void)m1;
            }
        }
        /* z-fighting: within each facet (every fourth chain), and across each joint (faces within 4 m of it) */
        for (int k = 0; k < n && s % 4 == 0; ++k)
            for (int i = at[k]; i < at[k + 1]; ++i)
                for (int j = i + 1; j < at[k + 1]; ++j) {
                    const double ov = coplanar_overlap(&L.f[i], &L.f[j]);
                    if (ov < 2e-3) continue;
                    if (shown++ < 6) printf("FAIL: chain %d facet %d: surfaces %d and %d share %.4f m2\n", s, k + 1, L.f[i].surf, L.f[j].surf, ov);
                    bad++;
                    i = at[k + 1]; break;
                }
        for (int k = 0; k + 1 < n; ++k) {
            /* the joint's plane: through the centre and the long faces' shared corner */
            double cx, cz;
            double xa, xe;
            home_block_run(&g[k], g[k].vol[0].z1, &xa, &xe);
            home_to_world(&g[k], (float)xe, g[k].vol[0].z1, &cx, &cz);
            const double l = hypot(cx, cz), jx = -cz / l, jz = cx / l;   /* (its normal) */
            for (int i = at[k]; i < at[k + 1]; ++i) {
                const HShellFace *a = &L.f[i];
                double d = 1e9;
                for (int q = 0; q < a->n; ++q) d = fmin(d, fabs(a->p[q][0] * jx + a->p[q][2] * jz));
                if (d > 4.0) continue;
                for (int j = at[k + 1]; j < at[k + 2]; ++j) {
                    const HShellFace *c = &L.f[j];
                    const double ov = coplanar_overlap(a, c);
                    if (ov < 2e-3) continue;
                    if (shown++ < 6) printf("FAIL: chain %d joint %d-%d: surfaces %d and %d share %.4f m2\n", s, k + 1, k + 2, a->surf, c->surf, ov);
                    bad++;
                    i = at[k + 1]; break;
                }
            }
        }
        /* the same twice */
        if (s % 8 == 0) {
            L2.n = 0;
            build_chain(s, g2, P2, HSH_NEAR, 0, &L2, at2, NULL, NULL);
            if (L2.n != L.n || faces_hash(&L2) != faces_hash(&L)) { if (shown++ < 6) printf("FAIL: chain %d not the same twice\n", s); bad++; }
        }
        /* triangles: near a flat, far a chain */
        int fl = 0;
        for (int k = 0; k < n; ++k) fl += block_flats(&g[k]);
        nearTris += hs.tris; flats += fl;
        const int per = hs.tris / (fl ? fl : 1);
        nearMax = per > nearMax ? per : nearMax;
        HShellStats hf;
        memset(&hf, 0, sizeof(hf));
        for (int k = 0; k < n; ++k) {
            float dy[HG_MAX_UNITS] = { 0 };
            HShellStats one;
            memset(&one, 0, sizeof(one));
            L2.n = 0;
            home_shell(&g[k], HSH_FAR, dy, collect_face, &L2, &one);
            hf.tris += one.tris;
        }
        farTris += hf.tris;
        if (bad) failures++;
        if (out && s == 0) {
            Image im = { 2400, 900, NULL };
            im.p = (unsigned char *)malloc((size_t)im.w * im.h * 3);
            for (int i = 0; i < im.w * im.h; ++i) { im.p[i * 3] = 30; im.p[i * 3 + 1] = 34; im.p[i * 3 + 2] = 40; }
            draw_shell(&im, 0, 0, 800, 900, &L, 0.0f, 89.0f);
            draw_shell(&im, 800, 0, 800, 900, &L, 200.0f, 25.0f);
            draw_shell(&im, 1600, 0, 800, 900, &L, 20.0f, 20.0f);
            stbi_write_png(out, im.w, im.h, 3, im.p, im.w * 3);
            free(im.p);
        }
    }
    printf("  %d chains (%d fit none); facets:", chains, none);
    for (int k = 6; k <= 8; ++k) printf(" %d %d", k, nf[k]);
    printf("; levels %d %d %d %d; towers %.0f%%, loggias %.0f%%\n", levels[0], levels[1], levels[2], levels[3],
           100.0 * towers / (facets ? facets : 1), 100.0 * loggia / (facets ? facets : 1));
    printf("  near %.0f triangles a flat (most %d), far %.0f a chain\n", nearTris / (flats > 0 ? flats : 1), nearMax, farTris / (chains ? chains : 1));
    free(L.f); free(L2.f); free(g); free(g2); free(buf);
    printf(failures ? "home_lab --horseshoe: %d failures\n" : "home_lab --horseshoe: ok\n", failures);
    return failures ? 1 : 0;
}

/* ---------------------------------------------------------------------------
 * HM9a2b: rings (A13's: home_block_ring's four sides, each its own graph, butted on knuckle towers at the corners)
 *
 *   home_lab --ring [seeds] [out.png]                rings: built, alike, their corners closed on the towers, gates on the long
 *                                                    sides clear of the cores, z-fighting none (within a side and across each
 *                                                    corner), triangles a flat; one drawn whole
 *   home_lab --ringview SEED OUT.png YAW [PITCH [kit|far]]   one ring, large, in the world's frame
 * ------------------------------------------------------------------------- */

static uint32_t ring_seed(int s) { return hash_combine(0x41B6u, (uint32_t)s); }

/* ring s's sides built into g[0..3]; their faces (lod; kit: dressed) into L in the world's frame, each side's from at[k] */
static int build_ring(int s, HGraph *g, HomePlot *P, int *ns, int lod, int kit, FaceList *L, int *at, HShellStats *hs, char *buf) {
    const uint32_t h = ring_seed(s);
    const int np = home_block_ring(h, 0, 0.0, 0.0, -1.5707963, P, 16, ns);
    if (!np) return 0;
    const uint32_t scheme = hash_combine(h, 4u);
    for (int i = 0; i < np; ++i) {
        P[i].style = (uint8_t)(hash_combine(h, 9u) % HS_COUNT);
        P[i].region = (uint8_t)home_style_region(P[i].style);
        P[i].road = hash_combine(h, 5u); P[i].scheme = scheme; P[i].court = 1;
    }
    for (int k = 0, off = 0; k < 4; off += ns[k], ++k) {
        BLog log = { buf, 1 << 16, 0 };
        if (buf) buf[0] = 0;
        home_build(&P[off], ns[k], 0.5f, &g[k], buf ? &log : NULL);
        if (!L) continue;
        float dy[HG_MAX_UNITS] = { 0 };
        at[k] = L->n;
        HShellStats one;
        memset(&one, 0, sizeof(one));
        if (kit) {
            PmMesh M = { 0 };
            Pm pm;
            pm_begin(&pm, &M, NULL, PM_LOD0);
            HDress D;
            memset(&D, 0, sizeof(D));
            D.pm = &pm; D.sx = 1.0f;
            home_shell_kit(&g[k], dy, collect_face, L, &one, &D);
            kit_faces(&M, L);
        } else home_shell(&g[k], lod, dy, collect_face, L, &one);
        if (hs) { hs->tris += one.tris; hs->solids += one.solids; hs->openings += one.openings; hs->windows += one.windows; }
        facet_to_world(&g[k], L, at[k]);
    }
    if (L) at[4] = L->n;
    return 4;
}

/* the knuckle tower of side g (its HWING_STAIR past the main), or NULL */
static const HVol *ring_knuckle(const HGraph *g) {
    for (int i = 1; i < g->nvol; ++i)
        if (g->vol[i].role == HV_WING && g->vol[i].kind == HWING_STAIR && g->vol[i].x0 >= g->vol[0].x1 - 1e-3f) return &g->vol[i];
    return NULL;
}

static void ring_view(int argc, char **argv) {
    HGraph *g = (HGraph *)malloc(sizeof(HGraph) * 4);
    HomePlot P[16];
    int ns[4];
    char *buf = (char *)malloc(1 << 16);
    FaceList L = { 0 };
    int at[5];
    HShellStats hs;
    memset(&hs, 0, sizeof(hs));
    const int kit = argc > 6 && strcmp(argv[6], "kit") == 0, lod = argc > 6 && strcmp(argv[6], "far") == 0 ? HSH_FAR : HSH_NEAR;
    if (!build_ring(atoi(argv[2]), g, P, ns, lod, kit, &L, at, &hs, buf)) { printf("no ring fits\n"); return; }
    const HBlock *b = &g[0].bk;
    printf("sections %d %d %d %d, %d storeys, bay %.2f, depth %.1f, decks %.1f, knuckle %.1f (%.1f proud), gate %.1f..%.1f; levels",
           ns[0], ns[1], ns[2], ns[3], b->storeys, b->bay, b->depth, b->galW, g[0].bk.knK, b->knOut, b->gateX0, b->gateX1);
    for (int k = 0; k < 4; ++k) {
        HBlkBalc bl[BLK_BALC_MAX];
        printf(" %d (balc %d, %d stacks out)", g[k].level, g[k].bk.balc, home_block_balconies(&g[k], 1, bl, BLK_BALC_MAX));
    }
    printf("\n");
    Image im = { 1600, 1200, NULL };
    im.p = (unsigned char *)malloc((size_t)im.w * im.h * 3);
    for (int i = 0; i < im.w * im.h; ++i) { im.p[i * 3] = 30; im.p[i * 3 + 1] = 34; im.p[i * 3 + 2] = 40; }
    draw_shell(&im, 0, 0, im.w, im.h, &L, (float)atof(argv[4]), argc > 5 ? (float)atof(argv[5]) : 25.0f);
    stbi_write_png(argv[3], im.w, im.h, 3, im.p, im.w * 3);
    printf("%d faces, %d triangles\n", L.n, hs.tris);
    free(im.p); free(L.f); free(g); free(buf);
}

static int ring_lab(int seeds, const char *out) {
    HGraph *g = (HGraph *)malloc(sizeof(HGraph) * 4), *g2 = (HGraph *)malloc(sizeof(HGraph) * 4);
    HomePlot P[16], P2[16];
    int ns[4], ns2[4];
    char *buf = (char *)malloc(1 << 16);
    int failures = 0, rings = 0, none = 0, shown = 0, levels[4] = { 0 }, sides = 0, gates = 0, shapes[3][3] = { { 0 } };
    double nearTris = 0.0, farTris = 0.0, flats = 0.0;
    int nearMax = 0;
    printf("home_lab --ring: %d rings\n", seeds);
    FaceList L = { 0 }, L2 = { 0 };
    int at[5], at2[5];
    for (int s = 0; s < seeds; ++s) {
        HShellStats hs;
        memset(&hs, 0, sizeof(hs));
        L.n = 0;
        if (!build_ring(s, g, P, ns, HSH_NEAR, 0, &L, at, &hs, buf)) { none++; continue; }
        rings++;
        shapes[ns[0]][ns[1]]++;
        int bad = 0;
        for (int k = 0; k < 4; ++k) {
            const HBlock *b = &g[k].bk, *b0 = &g[0].bk;
            sides++;
            levels[g[k].level & 3]++;
            if (g[k].empty) {
                if (shown++ < 6) {
                    char *bb = (char *)malloc(1 << 16);
                    int off = 0;
                    for (int q = 0; q < k; ++q) off += ns[q];
                    BLog log = { bb, 1 << 16, 0 };
                    bb[0] = 0;
                    HGraph *t = (HGraph *)malloc(sizeof(HGraph));
                    home_build(&P[off], ns[k], 0.5f, t, &log);
                    printf("FAIL: ring %d side %d left empty\n%s", s, k, bb);
                    free(t); free(bb);
                }
                bad++; continue;
            }
            if (!b->facet || b->form != BRF_RING || b->access != BLKA_DECK || b->butt != 3u) { if (shown++ < 6) printf("FAIL: ring %d side %d not a ring's (form %d access %d)\n", s, k, b->form, b->access); bad++; }
            if (fabsf(b->depth - b0->depth) > 1e-3f || b->storeys != b0->storeys || fabsf(b->bay - b0->bay) > 1e-4f ||
                fabsf(g[k].storeyH - g[0].storeyH) > 1e-4f || fabsf(g[k].plinth - g[0].plinth) > 1e-4f || fabsf(b->galW - b0->galW) > 1e-4f ||
                b->balc != b0->balc || b->finish != b0->finish || b->colour != b0->colour) {
                if (shown++ < 6) printf("FAIL: ring %d side %d unlike the first (depth %.2f/%.2f storeys %d/%d)\n", s, k, b->depth, b0->depth, b->storeys, b0->storeys);
                bad++;
            }
            if (!home_validate(&g[k], NULL)) { if (shown++ < 6) printf("FAIL: ring %d side %d breaks its rules\n", s, k); bad++; }
            const int wantGate = !(k & 1) && ns[k] >= 2;
            gates += b->gateK > 0;
            if ((b->gateK > 0) != wantGate) { if (shown++ < 6) printf("FAIL: ring %d side %d gate %d (want %d)\n", s, k, b->gateK, wantGate); bad++; }
            /* the corner: this side's knuckle's inner corner the next's decks' edge at its start, its outer the next's outer face,
             * both knOut proud */
            const HVol *t = ring_knuckle(&g[k]);
            if (!t) { if (shown++ < 6) printf("FAIL: ring %d side %d has no knuckle\n", s, k); bad++; continue; }
            const HGraph *n1 = &g[(k + 1) & 3];
            const HVol *m = &g[k].vol[0], *mn = &n1->vol[0];
            double ax, az, bx, bz;
            home_to_world(&g[k], t->x0, t->z0, &ax, &az);
            home_to_world(n1, mn->x0, mn->z0 - n1->bk.galW, &bx, &bz);
            const double e0 = hypot(ax - bx, az - bz);
            home_to_world(&g[k], t->x1 - b->knOut, t->z0, &ax, &az);
            home_to_world(n1, mn->x0, mn->z1, &bx, &bz);
            const double e1 = hypot(ax - bx, az - bz);
            if (e0 > 5e-3 || e1 > 5e-3 || fabsf(t->z1 - m->z1 - b->knOut) > 1e-3f) {
                if (shown++ < 6) printf("FAIL: ring %d corner %d-%d open %.3f / %.3f m\n", s, k, (k + 1) & 3, e0, e1);
                bad++;
            }
        }
        /* z-fighting: within each side (every fourth ring), and across each corner (faces within 25 m of it) */
        for (int k = 0; k < 4 && s % 4 == 0; ++k)
            for (int i = at[k]; i < at[k + 1]; ++i)
                for (int j = i + 1; j < at[k + 1]; ++j) {
                    const double ov = coplanar_overlap(&L.f[i], &L.f[j]);
                    if (ov < 2e-3) continue;
                    if (shown++ < 6) printf("FAIL: ring %d side %d: surfaces %d and %d share %.4f m2\n", s, k, L.f[i].surf, L.f[j].surf, ov);
                    bad++;
                    i = at[k + 1]; break;
                }
        for (int k = 0; k < 4; ++k) {
            const int k1 = (k + 1) & 3;
            const HVol *t = ring_knuckle(&g[k]);
            if (!t) continue;
            double cx, cz;
            home_to_world(&g[k], 0.5f * (t->x0 + t->x1), 0.5f * (t->z0 + t->z1), &cx, &cz);
            for (int i = at[k]; i < at[k + 1]; ++i) {
                const HShellFace *a = &L.f[i];
                double d = 1e9;
                for (int q = 0; q < a->n; ++q) d = fmin(d, hypot(a->p[q][0] - cx, a->p[q][2] - cz));
                if (d > 25.0) continue;
                for (int j = at[k1]; j < at[k1 + 1]; ++j) {
                    const double ov = coplanar_overlap(a, &L.f[j]);
                    if (ov < 2e-3) continue;
                    if (shown++ < 6) printf("FAIL: ring %d corner %d-%d: surfaces %d and %d share %.4f m2\n", s, k, k1, a->surf, L.f[j].surf, ov);
                    bad++;
                    i = at[k + 1]; break;
                }
            }
        }
        if (s % 8 == 0) {
            L2.n = 0;
            build_ring(s, g2, P2, ns2, HSH_NEAR, 0, &L2, at2, NULL, NULL);
            if (L2.n != L.n || faces_hash(&L2) != faces_hash(&L)) { if (shown++ < 6) printf("FAIL: ring %d not the same twice\n", s); bad++; }
        }
        int fl = 0;
        for (int k = 0; k < 4; ++k) fl += block_flats(&g[k]);
        nearTris += hs.tris; flats += fl;
        const int per = hs.tris / (fl ? fl : 1);
        nearMax = per > nearMax ? per : nearMax;
        HShellStats hf;
        memset(&hf, 0, sizeof(hf));
        for (int k = 0; k < 4; ++k) {
            float dy[HG_MAX_UNITS] = { 0 };
            HShellStats one;
            memset(&one, 0, sizeof(one));
            L2.n = 0;
            home_shell(&g[k], HSH_FAR, dy, collect_face, &L2, &one);
            hf.tris += one.tris;
        }
        farTris += hf.tris;
        if (bad) failures++;
        if (out && s == 0) {
            Image im = { 2400, 900, NULL };
            im.p = (unsigned char *)malloc((size_t)im.w * im.h * 3);
            for (int i = 0; i < im.w * im.h; ++i) { im.p[i * 3] = 30; im.p[i * 3 + 1] = 34; im.p[i * 3 + 2] = 40; }
            draw_shell(&im, 0, 0, 800, 900, &L, 0.0f, 89.0f);
            draw_shell(&im, 800, 0, 800, 900, &L, 200.0f, 25.0f);
            draw_shell(&im, 1600, 0, 800, 900, &L, 20.0f, 20.0f);
            stbi_write_png(out, im.w, im.h, 3, im.p, im.w * 3);
            free(im.p);
        }
    }
    printf("  %d rings (%d fit none); sections long x short: 2x1 %d, 2x2 %d; gates %d; levels %d %d %d %d\n", rings, none,
           shapes[2][1], shapes[2][2], gates, levels[0], levels[1], levels[2], levels[3]);
    printf("  near %.0f triangles a flat (most %d), far %.0f a ring\n", nearTris / (flats > 0 ? flats : 1), nearMax, farTris / (rings ? rings : 1));
    free(L.f); free(L2.f); free(g); free(g2); free(buf);
    printf(failures ? "home_lab --ring: %d failures\n" : "home_lab --ring: ok\n", failures);
    (void)sides;
    return failures ? 1 : 0;
}

/* HM10b0: --panel STYLE N OUT.png [SEED]: the first detached row from SEED on (0) whose house carries design N of STYLE (the
 * North American sheets' panels: 1 the house as built, 2-6 their designs; home.h HDesign), forced as the harness forces it,
 * its near shell dressed in the kit, from the panel's camera at the panel's own distance and field (nothing stands in the
 * way here, as in the street it does), the panel's frame twice over (988 x 984). Prints the row, the camera and the
 * house's and its insertions' measures (the designs' proportions, HM10b's tables). */
static int lab_panel(int argc, char **argv) {
    const HDesign *D = home_design_find(argv[2], atoi(argv[3]));
    if (!D) { printf("no design %s %s (tripledecker, colonial, craftsman; 1-6)\n", argv[2], argv[3]); return 1; }
    home_design_force(D->style, D->panel);
    HomePlot P[HG_MAX_UNITS];
    HGraph *g = (HGraph *)malloc(sizeof(HGraph));
    const int from = argc > 5 ? atoi(argv[5]) : 0;
    int seed = -1, tried = 0;
    /* (HM10b3a: the colonial's 2 and 3 with the garage wing beside the tower, as their panels draw it, in a first pass) */
    /* (HM10b3b1: and 4 with it on the far side from the sunroom, its panel's) */
    /* (HM10b3b3: and 6 with it beside the tower, its panel's) */
    const int wantWing = D->style == HS_BUILDERCOLONIAL && ((D->panel >= 2 && D->panel <= 4) || D->panel == 6);
    for (int pass = wantWing ? 0 : 1; pass < 2 && seed < 0; ++pass)
    for (int s = from; s < from + 4000 && seed < 0; ++s, ++tried) {
        const int n = make_row(0, D->style, hash_combine(0x40A1Bu, (uint32_t)s), P);   /* (detached: archetype 0, as --view's) */
        home_build(P, n, 0.5f, g, NULL);
        /* (built the panel's way round: its signature on the panel's side) */
        if (g->empty || home_design_has(g, 0, D) != 2 || (D->hand && home_design_hand(g, 0, D) != D->hand)) continue;
        if (pass == 0) {
            int wing = 0;
            const int mi = home_main(g);
            for (int i = 0; i < g->nins && mi >= 0; ++i) {
                const HInsert *tw = &g->ins[i];
                if (tw->kind != HI_TOWER || !tw->design) continue;
                for (int k = 0; k < g->nvol; ++k)
                    if (home_car_wing(&g->vol[k]) && ((g->vol[k].x0 + g->vol[k].x1 > g->vol[mi].x0 + g->vol[mi].x1) == (tw->x0 + tw->x1 > g->vol[mi].x0 + g->vol[mi].x1)) != (tw->design == 4)) wing = 1;
            }
            if (!wing || (mi >= 0 && g->vol[mi].x1 - g->vol[mi].x0 < 9.5f)) continue;   /* (and the sheet's wide five-bay main) */
        }
        seed = s;
    }
    if (seed < 0) {
        /* (HM10b2b: and the first row's build log, why) */
        printf("design %s %d: on none of %d rows; the first's log:\n", home_style_name(D->style), D->panel, tried);
        char *gb = (char *)malloc(1 << 16);
        BLog glog = { gb, 1 << 16, 0 };
        gb[0] = 0;
        const int n = make_row(0, D->style, hash_combine(0x40A1Bu, (uint32_t)from), P);
        home_build(P, n, 0.5f, g, &glog);
        printf("%s(design %d, empty %d)\n", gb, g->nunit > 0 ? g->unit[0].design : -1, g->empty);
        free(gb);
        return 1;
    }
    {   /* (HM10b3a: the row's repairs and rejections, rebuilt with its log) */
        char *gb = (char *)malloc(1 << 16);
        BLog glog = { gb, 1 << 16, 0 };
        gb[0] = 0;
        const int n = make_row(0, D->style, hash_combine(0x40A1Bu, (uint32_t)seed), P);
        home_build(P, n, 0.5f, g, &glog);
        for (char *ln = gb; ln && *ln;) {
            char *nl = strchr(ln, '\n');
            if (nl) *nl = 0;
            if (strstr(ln, "repair") || strstr(ln, "rejected") || strstr(ln, "level ")) printf("  log: %s\n", ln);
            ln = nl ? nl + 1 : NULL;
        }
        free(gb);
    }
    FaceList L = { 0 };
    float dy[HG_MAX_UNITS] = { 0 };
    PmMesh M = { 0 };
    Pm pm;
    pm_begin(&pm, &M, NULL, PM_LOD0);
    HDress Dr;
    memset(&Dr, 0, sizeof(Dr));
    Dr.pm = &pm; Dr.sx = 1.0f;
    char *lb = (char *)malloc(1 << 16);
    BLog log = { lb, 1 << 16, 0 };
    lb[0] = 0;
    Dr.log = &log;
    home_shell_kit(g, dy, collect_face, &L, NULL, &Dr);
    kit_faces(&M, &L);
    /* HM10b1: its service run (and why not, where it found no corner) */
    printf("  service runs %d (into a tank %d, a roof's slope %d, the wall %d); drums %d, crown pipes %d\n", Dr.st.runs, Dr.st.runTank, Dr.st.runSlope, Dr.st.runWall,
           Dr.st.tdDrums, Dr.st.tdCrown);
    /* (HM10b4a1: and the kit's instances on the house against its budget, a design's extra in it: home_kit_budget) */
    {
        PmInstances KI = { 0 };
        HDress KD;
        memset(&KD, 0, sizeof(KD));
        dress_row(g, dy, 1.0f, &KI, &KD, NULL, NULL);
        printf("  kit: %d instances on its unit (budget %d)\n", KD.st.maxUnit, home_kit_budget(g, 0));
        free(KI.v); free(KD.unit); free(KD.leaf);
    }
    for (char *ln = lb; ln && *ln;) {
        char *nl = strchr(ln, '\n');
        if (nl) *nl = 0;
        if (strstr(ln, "char-riser") || strstr(ln, "run refusals") || strstr(ln, "  run: ")) printf("  %s\n", ln);
        ln = nl ? nl + 1 : NULL;
    }
    free(lb);
    const int mi = home_main(g);
    HVol own;
    const HVol *m = home_unit_vol(g, mi, 0, &own);
    double a[2], b[2], depth, htop;
    home_design_box(g, 0, a, b, &depth, &htop);   /* (the whole house, its porches, bays and insertions) */
    const double nrm[2] = { 0.0, -1.0 };   /* (the street at -z) */
    const double dist = home_design_distance(D, a, b, nrm, depth, htop);
    double eye[3], yaw, hf;
    /* (HM10b1: an optional bearing of its own, degrees off the front, negative its left side: the run on any wall) */
    HDesign Dv = *D;
    if (argc > 6) { const float o = (float)atof(argv[6]); Dv.off = fabsf(o); Dv.side = o < 0.0f ? -1 : 1; }
    home_design_camera(&Dv, a, b, m->y0, nrm, depth, htop, dist, eye, &yaw, &hf);
    Image im = { 988, 984, NULL };
    im.p = (unsigned char *)malloc((size_t)im.w * im.h * 3);
    Raster R;
    memset(&R, 0, sizeof(R));
    R.im = &im; R.w = im.w; R.h = im.h; R.persp = 1;
    R.e[0] = (float)eye[0]; R.e[1] = (float)eye[1]; R.e[2] = (float)eye[2];
    R.d[0] = (float)sin(yaw); R.d[2] = (float)-cos(yaw);
    R.r[0] = -R.d[2]; R.r[2] = R.d[0];   /* the game's right of the look */
    R.u[1] = 1.0f;
    R.f = 0.5f * (float)im.w / tanf(0.5f * (float)hf * 0.0174533f);
    R.pcx = 0.5f * (float)im.w; R.pcy = D->horizon * (float)im.h;
    for (int y = 0; y < im.h; ++y)
        for (int x = 0; x < im.w; ++x) {
            unsigned char *q = &im.p[(y * im.w + x) * 3];
            const int sky = y < (int)R.pcy;
            q[0] = sky ? 62 : 46; q[1] = sky ? 68 : 44; q[2] = sky ? 84 : 42;
        }
    R.z = (float *)malloc(sizeof(float) * (size_t)R.w * R.h);
    for (int i = 0; i < R.w * R.h; ++i) R.z[i] = 1e30f;
    for (int i = 0; i < L.n; ++i) raster_face(&R, &L.f[i]);
    free(R.z);
    stbi_write_png(argv[4], im.w, im.h, 3, im.p, im.w * 3);
    const float W = m->x1 - m->x0;
    printf("design %s %d (%s), stand-in %s: seed %d (%d rows tried)\n", home_style_name(D->style), D->panel, D->name, D->standin, seed, tried);
    printf("  house: main %.1f m wide, %.1f m deep, %.1f m to its top (eaves %.1f), %d storeys\n", W, m->z1 - m->z0, m->top - m->y0, m->eaves - m->y0, m->storeys);
    printf("  camera: %.1f m off its front's middle, %.0f degrees off its normal (%s side), eye %.1f m, field %.1f degrees\n", dist, D->off,
           D->side > 0 ? "right" : "left", D->eye, hf);
    {   /* (HM10b3b3: the house's shell, near and far: a design's cost against the budgets) */
        FaceList Ls = { 0 };
        HShellStats sn, sf;
        home_shell(g, HSH_NEAR, dy, collect_face, &Ls, &sn);
        Ls.n = 0;
        home_shell(g, HSH_FAR, dy, collect_face, &Ls, &sf);
        free(Ls.f);
        printf("  shell: near %d triangles, far %d\n", sn.tris, sf.tris);
    }
    for (int i = 0; i < g->nins; ++i) {
        const HInsert *in = &g->ins[i];
        float y0, y1;
        home_insert_span(g, in, &y0, &y1);
        printf("  insertion %s %s%s: %.2f..%.2f along (%.2f m, %.2f of the front), %.2f m out, %.1f..%.1f m up (%.2f of the top), storeys %d-%d\n",
               home_insert_face_name(in->face), home_insert_name(in->kind), in->kind == HI_FRAME ? home_insert_shape_name(in->shape) : "",
               in->x0, in->x1, in->x1 - in->x0, (in->x1 - in->x0) / W, in->depth, y0, y1, (y1 - y0) / (m->top - m->y0), in->s0, in->s1);
    }
    for (int i = 0; i < g->nvol; ++i)
        if (g->vol[i].role == HV_PORCH && home_porch_stack(&g->vol[i]))
            printf("  porch stack: %.2f..%.2f along (%.2f of the front), %.2f m out, %d storeys%s\n", g->vol[i].x0, g->vol[i].x1,
                   (g->vol[i].x1 - g->vol[i].x0) / W, g->vol[i].z1 - g->vol[i].z0, g->vol[i].storeys,
                   home_stack_concrete(g, g->vol[i].unit) ? ", concrete" : home_stack_steel(g, g->vol[i].unit) ? ", steel" : "");
    /* HM10b2a: the panels' proportions (docs/residential-panels-na.md TD2, TD3; the inventory's 15% tolerance), failed out of range */
    int bad = 0;
#define PROP(name, val, lo, hi) do { const double v_ = (val); const int ok_ = v_ >= (lo) && v_ <= (hi); bad += !ok_; \
        printf("  %-44s %6.2f  (%.2f..%.2f)%s\n", name, v_, (double)(lo), (double)(hi), ok_ ? "" : "  OUT OF RANGE"); } while (0)
    const int dsg = home_unit_design(g, 0);
    const HVol *pstack = NULL;
    for (int i = 0; i < g->nvol; ++i) if (g->vol[i].role == HV_PORCH && home_porch_stack(&g->vol[i])) pstack = &g->vol[i];
    if (D->style == HS_TRIPLEDECKER && dsg >= 2) {
        const int wall = dsg == 2 || dsg == 5;   /* (a parapet wall; the rest a slab's edge and a rail) */
        PROP("the roof: its deck over the old wall plate (m)", m->eaves - (m->y0 + g->plinth + m->storeys * g->storeyH), 0.6, 0.9);
        PROP("the roof line over the old eaves (m)", m->top - m->eaves, wall ? 0.5 : 0.25, wall ? 0.75 : 0.35);
    }
    /* HM10b2b: the cornice slab (TD5): the cornice's height and reach (the panel's 0.6 m slab on brackets, 0.8 m out), the
     * stack's roof under its foot, the piers */
    if (D->style == HS_TRIPLEDECKER && dsg == 5) {
        PROP("cornice: its height (m)", TD5_CORN_H, 0.95, 1.25);
        PROP("cornice: its reach (m)", TD5_CORN_D + 0.06 * TD5_CORN_S, 0.68, 0.92);
        if (pstack) PROP("stack: its roof under the cornice's foot (m)", (m->eaves - TD5_CORN_DROP) - pstack->top, 0.15, 0.6);
        else { printf("  no porch stack  OUT OF RANGE\n"); bad++; }
        PROP("stack: its piers (m)", 2.0 * TD5_PIER, 0.36, 0.50);
    }
    /* HM10b2b: the buttresses (TD4): their feet and tops, the inner against the bay, its cutouts, the bay over the front; the tower (TD6): its
     * width and rise, its strip, its buttress, the stack's slab's cantilever */
    if (D->style == HS_TRIPLEDECKER && (dsg == 4 || dsg == 6)) {
        HTdButt bt[2];
        const int nb = home_td_butts(g, 0, bt);
        const float W = m->x1 - m->x0;
        if (nb != (dsg == 4 ? 2 : 1)) { printf("  %d buttresses  OUT OF RANGE\n", nb); bad++; }
        else if (dsg == 4) {
            const HVol *bay = NULL;
            for (int i = 0; i < g->nvol; ++i) if (g->vol[i].role == HV_BAY) bay = &g->vol[i];
            /* (plumb, raked only towards the pavement: across the front the same all the way up) */
            PROP("inner buttress: across the front (m)", bt[0].x1 - bt[0].x0, 0.5, 0.7);
            PROP("outer buttress: across the front (m)", bt[1].x1 - bt[1].x0, 0.3, 0.6);
            if (pstack) {
                PROP("buttresses: their feet past the stack's front (m)", pstack->z0 - bt[0].zf, 0.9, 1.5);
                PROP("buttresses: their tops past the stack's front (m)", pstack->z0 - bt[0].zt, 0.05, 0.3);
            }
            const int east = bay && bay->x0 + bay->x1 > bt[0].x0 + bt[0].x1;   /* (the bay on the inner buttress's +x side) */
            const float in = !bay ? 0.0f : east ? bay->x0 : bay->x1;
            if (bay) {
                PROP("inner buttress: into the bay's side (m)", east ? bt[0].x1 - in : in - bt[0].x0, 0.0, 0.05);
                PROP("the bay over the front", (bay->x1 - bay->x0) / W, 0.26, 0.38);
            } else { printf("  no bay  OUT OF RANGE\n"); bad++; }
            if (pstack) {   /* (its cutouts: one a storey, breeze in all but the ground's) */
                HTdCut cut[4];
                const int nc = home_td_cuts(g, 0, cut);
                int nbz = 0;
                float dmin = 1e9f, hmin = 1e9f;
                for (int k = 0; k < nc; ++k) { nbz += cut[k].breeze; dmin = fminf(dmin, cut[k].zb - cut[k].zf1); hmin = fminf(hmin, cut[k].y1 - cut[k].y0); }
                PROP("inner buttress: its cutouts, one a storey", (float)nc, pstack->storeys, pstack->storeys);
                PROP("inner buttress: its breeze-filled cutouts (all but the ground's)", (float)nbz, pstack->storeys - 1, pstack->storeys - 1);
                PROP("inner buttress: its cutouts' least depth along it (m)", dmin, 0.8, 2.6);
                PROP("inner buttress: its cutouts' least height (m)", hmin, 2.0, 2.8);
            }
            if (pstack && bay) {   /* (the canopy: from the stack's middle over the inner buttress to the bay, as home_region.c lays it) */
                PROP("solar canopy: over the front", (fabsf(in - 0.5f * (pstack->x0 + pstack->x1)) + TD4_CANOPY_BAY) / W, 0.45, 0.62);
            }
        } else {
            const int ti = home_td_tower(g, 0);
            if (ti < 0) { printf("  no tower  OUT OF RANGE\n"); bad++; }
            else {
                const HVol *tw = &g->vol[ti];
                PROP("tower: over the front", (tw->x1 - tw->x0) / W, 0.30, 0.42);
                PROP("tower: its cap over the deck (m)", tw->top - m->eaves, 2.3, 2.9);
                PROP("tower: its strip over the front", TD6_STRIP, 0.09, 0.15);
            }
            PROP("buttress: across the front (m)", bt[0].x1 - bt[0].x0, 0.4, 0.6);
            if (pstack) PROP("buttress: its foot past the stack's front (m)", pstack->z0 - bt[0].zf, 0.9, 1.5);
            float cx0, cz0, cx1;
            if (pstack && home_stack_cant(g, 0, &cx0, &cz0, &cx1)) {
                PROP("stack: its slab's cantilever (m)", pstack->z0 - cz0, 0.4, 0.6);
                PROP("buttress: its top behind the slab's edge (m)", bt[0].zt - cz0, 0.0, 0.15);
            } else { printf("  no cantilevered slab  OUT OF RANGE\n"); bad++; }
        }
    }
    if (D->style == HS_TRIPLEDECKER && dsg == 2) {
        PROP("stack: its decks' slabs (m)", STACK_SLAB_C, 0.30, 0.40);
        PROP("stack: its piers (m)", 2.0 * STACK_PIER, 0.34, 0.46);
        float xa, xb;
        const HVol *p = NULL;
        for (int i = 0; i < g->nvol; ++i) if (g->vol[i].role == HV_PORCH && home_porch_stack(&g->vol[i])) p = &g->vol[i];
        if (p && home_stack_breeze(g, 0, &xa, &xb)) PROP("stack: its breeze panels' share of its front", (xb - xa) / (p->x1 - p->x0), 0.30, 0.60);
        else { printf("  stack: no breeze panels  OUT OF RANGE\n"); bad++; }
    }
    if (D->style == HS_TRIPLEDECKER && dsg == 3) {
        int di = -1;
        for (int i = 0; i < g->nvol; ++i) if (g->vol[i].role == HV_WING && g->vol[i].kind == HWING_DRUM) di = i;
        HTdDrum T;
        if (di >= 0 && home_td_drum(g, di, &T)) {
            PROP("drum: across, of W", 2.0 * T.r / W, 0.38, 0.52);
            PROP("drum: its cap over the deck (m)", T.cap1 - m->eaves, 0.9, 1.3);
            PROP("drum: its spandrels' share of a storey", 1.0 - (T.head[0] - T.sill[0]) / g->storeyH, 0.30, 0.40);
            PROP("drum: past the side wall (m)", fmax(g->vol[di].x1 - m->x1, m->x0 - g->vol[di].x0), 0.0, 0.2);
            PROP("drum: its base course to the ground storey's sill (m)", T.base - m->y0, 0.6, 2.5);
        } else { printf("  no drum  OUT OF RANGE\n"); bad++; }
        PROP("stack: its decks' slabs (m)", STACK_SLAB_S, 0.2, 0.3);
        PROP("stack: its posts (m)", 2.0 * STACK_POST_S, 0.08, 0.16);
        PROP("stack: its roof's cantilever (m)", STACK_CANT, 0.4, 0.6);
    }
    /* HM10b3a: the colonial's designs (COL2, COL3): their towers' measures */
    if (D->style == HS_BUILDERCOLONIAL && (dsg == 2 || dsg == 3)) {
        const HInsert *tw = NULL;
        for (int i = 0; i < g->nins; ++i) if (g->ins[i].kind == HI_TOWER && g->ins[i].design == dsg) tw = &g->ins[i];
        if (!tw) { printf("  no design tower  OUT OF RANGE\n"); bad++; }
        else {
            float y0, y1;
            home_insert_span(g, tw, &y0, &y1);
            const double past = tw->x0 + tw->x1 > m->x0 + m->x1 ? tw->x1 - m->x1 : m->x0 - tw->x0;
            if (dsg == 2) {
                PROP("tower: past the main's end wall (m)", past, 0.0, COL_EXT_MAX + 0.01);
                float a0, a1, ya, yb, sz, sy0, sy1;
                int ss;
                PROP("tower: across, of W", (tw->x1 - tw->x0) / W, 0.23, 0.31);
                /* (the board's round 2: its top about the ridge's height; the rosettes from the first floor's sills up) */
                PROP("tower: its cap's top over the ridge (m)", y1 + TOWER_CAP - m->top, -0.5, 0.1);
                if (home_tower_screen(g, tw, &a0, &a1, &ya, &yb)) {
                    const double bs = (a1 - a0) / COL2_ACROSS;
                    PROP("grid: blocks up", (yb - ya) / bs, 6.0, 12.0);
                    PROP("grid: a block's side (m)", bs, 0.4, 0.6);
                    PROP("grid: its foot over the first floor's sills (m)", ya - (g->plinth + g->storeyH + 0.85), -0.05, 0.3);
                    PROP("grid: its top under the cap (m)", y1 - yb, 0.2, 0.5);
                } else { printf("  no grid  OUT OF RANGE\n"); bad++; }
                PROP("slit: up its free side (m)", home_col_slit(g, tw, &sz, &sy0, &sy1, &ss) ? sy1 - sy0 : 0.0, 3.0, 6.5);
                PROP("tower: its door's canopy (none)", home_tower_canopy(g, tw, &a0, &a1, &ya, &sz, &yb), 0.0, 0.0);
            } else {
                /* (the lab's mock-up, pmodel_lab --vig colonial3, signed off 2026-12-22: W 10, D 7.2) */
                HColStone S;
                const HUnit *un = &g->unit[tw->unit];
                const HVol *jt = home_jut(g, tw->unit);
                if (home_col_stone(g, tw, &S) && jt) {
                    const double t = tan(m->pitch * 0.017453292519943295);
                    PROP("section: across, of W", (un->xgB - un->xgA) / W, 0.5, 0.8);
                    PROP("section: out from the main's front (m)", un->xgOut, 0.25, 0.35);
                    PROP("section: its end at the stone's (m)", S.out > 0.0f ? m->x1 - un->xgB : un->xgA - m->x0, 0.0, 0.01);
                    PROP("jut: out from the main's front (m)", jt->z1 - jt->z0, 0.9, 1.1);
                    PROP("jut: across the main's front, of W", (jt->x1 - jt->x0) / W, 0.99, 1.01);
                    PROP("jut: its lean-to's pitch", jt->pitch, 20.0, 30.0);
                    if (un->door >= 0) {
                        const HDoor *dr = &g->door[un->door];
                        PROP("door: off the section's middle (m)", fabs(dr->x - 0.5 * (un->xgA + un->xgB)), 0.0, 0.05);
                        PROP("door: in the jut's front (m)", fabs(dr->z - jt->z0), 0.0, 0.01);
                    } else { printf("  no door  OUT OF RANGE\n"); bad++; }
                    PROP("main: hipped at its far end", m->hipEnd == (S.out > 0.0f ? HSIDE_W : HSIDE_E) + 1, 1.0, 1.0);
                    PROP("breast: out past the end wall (m)", past, COL3_BREAST - 0.01, COL3_BREAST + 0.01);
                    PROP("breast: its front with the section's (m)", fabs(S.zf - (m->z0 - un->xgOut)), 0.0, 0.01);
                    PROP("breast: its top over the eaves (m)", S.yb - m->eaves, 0.2, 0.3);
                    PROP("shoulders: up to the stack (m)", S.ys - S.yb, 1.2, 1.5);
                    PROP("stack: over the ridge (m)", S.top - m->top, 1.2, 1.6);
                    PROP("stack: deep (m)", S.zb - S.zs, 1.8, 2.2);
                    PROP("stack: off the ridge's line (m)", fabs(0.5 * (S.zs + S.zb) - 0.5 * (m->z0 + m->z1)), 0.0, 0.01);
                    PROP("slab: its depth (m)", S.floor - S.foot, 0.25, 0.35);
                    PROP("slab: out past the end wall (m)", fabs(S.sx - S.xw), 3.0, 3.2);
                    PROP("slab: its front behind the breast's (m)", S.sz0 - S.zf, 1.2, 1.4);
                    PROP("room: out past the breast (m)", fabs(S.rx - S.xb), 1.4, 1.6);
                    PROP("room: deep (m)", S.rz1 - S.rz0, 2.0, 4.2);
                    PROP("room: its front's glass under the eaves (m)", m->eaves - S.ye, 0.2, 0.3);
                    PROP("room: its level roof over its front's glass (m)", S.yt - S.ye, 0.6, 1.9);
                    PROP("room: its level roof under the stack's cap (m)", S.cap - S.yt, 1.5, 6.0);
                    PROP("box room: behind the glass room (m)", S.bz0 - S.rz1, 1.1, 1.3);
                    PROP("box room: its roof under the main's eaves (m)", m->eaves - (S.by + 0.14), 0.1, 1.2);
                    if (S.wing >= 0) {
                        const HVol *gv = &g->vol[S.wing];
                        const double gin = S.out > 0.0f ? gv->x0 : gv->x1;
                        PROP("garage: its inner wall at the breast's face (m)", fabs(gin - S.xb), 0.0, 0.01);
                        PROP("garage: set back behind the stack (m)", gv->z0 - S.zb, 0.1, 0.3);
                        /* (round 3: sloped front and back alone, its ridge along it up into the slab: no hip's ends under it) */
                        PROP("garage: sloped front and back alone", gv->roof == HR_GABLE && gv->ridgeX, 1.0, 1.0);
                        PROP("garage: its roof's pitch", gv->pitch, 10.0, 25.0);
                        PROP("garage: its ridge under the box room's floor (m)", (S.foot + COL3_SLAB) - gv->top, 0.1, 0.3);
                        PROP("garage: its eaves (m)", gv->eaves, 2.3, 2.6);
                        PROP("garage: its ridge up into the slab (m)", gv->top - S.foot, 0.1, 0.2);
                        PROP("garage: its ridge under the slab's outer part (m)", fabs(S.sx - gin), 1.5, 1.9);
                    } else { printf("  no garage  OUT OF RANGE\n"); bad++; }
                    int rw = 0;
                    for (int i = 0; i < g->nvol; ++i)
                        if (g->vol[i].role == HV_OUTRIGGER && g->vol[i].unit == tw->unit && fabs((S.out > 0.0f ? g->vol[i].x1 : g->vol[i].x0) - S.xw) < 0.05) {
                            rw = 1;
                            PROP("rear wing: across, of W", (g->vol[i].x1 - g->vol[i].x0) / W, 0.3, 0.6);
                            PROP("rear wing: hipped at its back", g->vol[i].hipEnd == HSIDE_N + 1, 1.0, 1.0);
                        }
                    printf("  %-44s %s\n", "rear wing: at the stone's end", rw ? "yes" : "none");
                    (void)t;
                } else { printf("  no stone, or no jut  OUT OF RANGE\n"); bad++; }
            }
            int wing = 0;
            for (int i = 0; i < g->nvol; ++i)
                if (home_car_wing(&g->vol[i]) && (g->vol[i].x0 + g->vol[i].x1 > m->x0 + m->x1) == (tw->x0 + tw->x1 > m->x0 + m->x1)) wing = 1;
            printf("  %-44s %s\n", "tower: by the garage wing", wing ? "yes" : "no wing on its side");
        }
    }
    /* HM10b3b1: the colonial's sunroom (COL4; the lab's mock-up, pmodel_lab --vig colonial4, signed off 2026-12-22: on a 12 m
     * main, 5.75 m across from 1.6 m past the end wall, 1.7 m out, 3.5 m back) */
    if (D->style == HS_BUILDERCOLONIAL && dsg == 4) {
        HColSun S;
        if (!home_col_sun_u(g, 0, &S)) { printf("  no sunroom  OUT OF RANGE\n"); bad++; }
        else {
            const double o = S.out;
            PROP("room: across, of W", o * (S.xo - S.xi) / W, 0.40, 0.56);
            PROP("room: out past the end wall (m)", o * (S.xo - S.xw), COL4_PAST - 0.01, COL4_PAST + 0.01);
            PROP("room: proud of the front (m)", m->z0 - S.zf, COL4_OUT - 0.01, COL4_OUT + 0.01);
            PROP("room: back behind the front (m)", S.zb - m->z0, 3.0, COL4_BACK + 0.01);
            if (g->unit[0].door >= 0) PROP("room: its inner end short of the door's middle (m)", o * (S.xi - g->door[g->unit[0].door].x), 1.8, 2.4);
            else { printf("  no door  OUT OF RANGE\n"); bad++; }
            for (int i = 0; i < g->nvol; ++i)
                if (g->vol[i].role == HV_PORCH && g->vol[i].z1 <= m->z0 + 0.05f)
                    PROP("room: clear of the portico (m)", o > 0.0 ? S.xi - g->vol[i].x1 : g->vol[i].x0 - S.xi, 0.04, 1.0);
            PROP("slab: under the floor (m)", S.floor - S.foot, 0.35, COL4_SLAB + 0.01);
            PROP("slab: its foot over the ground floor's window heads (m)", S.foot - (g->plinth + home_win_head(g)), 0.14, 1.0);
            PROP("slab: its upstand round the glass (m)", S.yg - S.floor, 0.2, 0.3);
            PROP("glass: its height (m)", S.yt - S.yg, 2.1, 2.9);
            PROP("glass: its head under the eaves (m)", m->eaves - S.yt, 0.05, 0.15);
            PROP("glass: in from the slab's edge (m)", S.zg - S.zf, 0.1, 0.2);
            PROP("band: its depth (m)", S.bt - S.yt, 0.7, 0.8);
            PROP("box: on the band's inner end, long (m)", o * (S.rx - S.xi), 1.0, 1.2);
            PROP("stack box: over the band (m)", S.sy1 - S.bt, 1.4, 1.8);
            PROP("stack box: its back in from the room's (m)", S.zb - S.sz1, 0.2, 0.4);
            PROP("cladding: along the front (m)", o * (S.xw - S.px), 0.8, COL4_PIER + 0.01);
            PROP("main: hipped at the room's end", m->hipEnd == (o > 0.0 ? HSIDE_E : HSIDE_W) + 1, 1.0, 1.0);
            PROP("main: its front gable kept", home_xgable(g, 0, NULL, NULL, NULL, NULL), 1.0, 1.0);
            int wing = 0;
            for (int i = 0; i < g->nvol; ++i)
                if (home_car_wing(&g->vol[i]) && (g->vol[i].x0 + g->vol[i].x1 > m->x0 + m->x1) != (o > 0.0)) wing = 1;
            PROP("garage: on the far side", wing, 1.0, 1.0);
        }
    }
    /* HM10b3b2: the colonial's arch (COL5; the lab's mock-up, pmodel_lab --vig colonial5, signed off 2026-12-22: on a 12 m main,
     * the frame 5 m across and 1.2 m out of the glass, the arch 3 m across springing at 5.5 m, its gable at 50 degrees to 9.6 m;
     * the wing 2 m wide, 0.8 m back, its upper storey 1.4 m behind its front to 0.6 m over the eaves) */
    if (D->style == HS_BUILDERCOLONIAL && dsg == 5) {
        HColArch A;
        if (!home_col_arch_u(g, 0, &A)) { printf("  no arch  OUT OF RANGE\n"); bad++; }
        else {
            const HVol *wv = &g->vol[A.wing];
            PROP("frame: across, of W", 2.0 * A.fh / W, COL5_W_F - 0.04, COL5_W_F + 0.01);
            PROP("frame: proud of the front (m)", m->z0 - A.zf, COL5_OUT - 0.01, COL5_OUT + 0.01);
            PROP("frame: its reveal, the glass back from its front (m)", A.ze - A.zf, 0.8, 1.2);
            PROP("glass: out past the eaves (m)", m->z0 - m->overhang - A.ze, COL5_GLASS_IN - 0.01, COL5_GLASS_IN + 0.01);
            PROP("arch: across, of the frame", A.R / A.fh, COL5_R_F - 0.01, COL5_R_F + 0.01);
            PROP("arch: its crown over the eaves (m)", A.crown - m->eaves, 0.5, 0.7);
            PROP("arch: its springing over the box (m)", A.S - A.yt, 0.3, 2.0);
            PROP("gable: its pitch", A.pitch, COL5_PITCH_MIN, COL5_PITCH + 0.01);
            PROP("gable: its apex under the ridge (m)", m->top - A.A, 0.1, 0.8);
            PROP("coping: its top over the ridge (m)", A.A + COL5_COPE * sqrt(1.0 + (double)A.t * A.t) - m->top, -0.6, 0.2);
            {   /* (its ridge meets the street slope short of the main's; the mock-up's 12 m by 9 main, its ridge about 3 m long) */
                const double zv = m->z0 + (A.A + COL5_ROOF_T - m->eaves) / tan(m->pitch * 0.017453292519943295);
                PROP("cross roof: its meeting short of the ridge's line (m)", 0.5 * (m->z0 + m->z1) - zv, 0.1, 1.5);
                PROP("main: deep, of W", (m->z1 - m->z0) / W, 0.65, 0.85);
                PROP("main: its ridge's length (m)", (m->x1 - m->x0) - (m->z1 - m->z0), 2.4, 4.5);
            }
            if (g->unit[0].door >= 0) {
                const HDoor *dr = &g->door[g->unit[0].door];
                PROP("door: off the frame's middle (m)", fabs(dr->x - A.cx), 0.0, 0.01);
                PROP("door: its head the box's foot (m)", fabs(g->plinth + dr->height - A.yb), 0.0, 0.01);
            } else { printf("  no door  OUT OF RANGE\n"); bad++; }
            PROP("box: its foot under the first floor (m)", A.floor - A.yb, COL5_BOX_DOWN - 0.01, COL5_BOX_DOWN + 0.01);
            PROP("box: out of the glass (m)", A.bo, 0.45, 0.95);
            PROP("main: hipped", m->roof == HR_HIP, 1.0, 1.0);
            PROP("main: no front gable", home_xgable(g, 0, NULL, NULL, NULL, NULL), 0.0, 0.0);
            PROP("main: two storeys", m->storeys, 2.0, 2.0);
            PROP("wing: across (m)", wv->x1 - wv->x0, COL5_WING_W - 0.01, COL5_WING_W + 0.01);
            PROP("wing: set back (m)", wv->z0 - m->z0, COL5_WING_SET - 0.01, COL5_WING_SET + 0.01);
            PROP("wing: its slab's top at the first floor (m)", fabs(A.gt - A.floor), 0.0, 0.01);
            PROP("wing: its upper storey behind its front (m)", A.uz - A.wz0, COL5_INSET - 0.01, COL5_INSET + 0.01);
            PROP("wing: its upper storey over the eaves (m)", A.ut - m->eaves, COL5_UP - 0.01, COL5_UP + 0.01);
            PROP("wing: its upper storey deep (m)", A.wz1 - A.uz, 3.0, 9.0);
            PROP("balcony door: behind the rail (m)", A.dz0 - A.wz0, COL5_RAIL_D - 0.01, COL5_RAIL_D + 0.3);
            int porch = 0, car = 0;
            for (int i = 0; i < g->nvol; ++i) porch += g->vol[i].role == HV_PORCH && g->vol[i].unit == 0;
            for (int i = 0; i < g->nsite; ++i) car += g->site[i].kind == HE_CAR;
            PROP("porch: none (the reveal's)", porch, 0.0, 0.0);
            PROP("car: on the drive", car, 1.0, 1.0);
            PROP("chimneys: none", g->nchim, 0.0, 0.0);
            PROP("low wall: on the wing's side, long (m)", A.eL, 1.2, COL5_EWALL_L + 0.01);
        }
    }
    /* HM10b3b3: the colonial's pylons and service tower (COL6; the lab's mock-up, pmodel_lab --vig colonial6, signed off
     * 2026-12-22: on a 12 m main, the tower 2.4 m across at the garage's end, 1.2 m out, 1.0 m over the ridge, its shoulder 0.9 m
     * over the eaves; the pylons 3 m tall, 2.6 m out, the far one 0.45 m in, the door's at 6.9 m (0.575 of the front); the door at
     * 8.3 m (0.69); four windows up, three down; at the board, 2026-12-22: the lean-to the front's length to the tower, no gable, the
     * steps up in front of the tower; round 3: the tower in three (the front part, its top rising back up the roof to the slim
     * shaft at the ridge, the secondary tower behind the shaft at the dormers' height), the main side-gabled) */
    if (D->style == HS_BUILDERCOLONIAL && dsg == 6) {
        HColPylon Q;
        if (!home_col_pylon_u(g, 0, &Q)) { printf("  no pylons  OUT OF RANGE\n"); bad++; }
        else {
            const double o = Q.sd, sill = Q.F + 0.85;
            PROP("tower: its inner face in from the end, of W", o * (Q.xe - Q.xi) / W, COL6_TW_F - 0.01, COL6_TW_F + 0.01);
            PROP("tower: out past the end wall (m)", o * (Q.xo - Q.xe), 0.1, COL_EXT_MAX + 0.01);
            PROP("front part: of the tower's width", (Q.xs - Q.xi) / (Q.xo - Q.xi), COL6_FR_F - 0.01, COL6_FR_F + 0.01);
            PROP("front part: across (m)", o * (Q.xs - Q.xi), 1.3, 1.9);
            PROP("front part: proud of the front (m)", m->z0 - Q.tzf, COL6_OUT - 0.01, COL6_OUT + 0.01);
            PROP("front part: its front's top over the eaves (m)", Q.fy - m->eaves, COL6_FR_UP - 0.01, COL6_FR_UP + 0.01);
            PROP("front part: its top at the shaft under the ridge (m)", m->top - (Q.fy + Q.tp * (Q.zs - Q.tzf)), -0.05, 0.6);
            PROP("shaft: across (m)", o * (Q.xo - Q.xs), 1.1, 1.6);
            PROP("shaft: deep (m)", Q.tzb - Q.zs, COL6_SH_D - 0.01, COL6_SH_D + 0.01);
            PROP("shaft: its front behind the front (m)", Q.zs - m->z0, 2.0, 4.5);
            PROP("shaft: its back before the ridge's line (m)", 0.5 * (m->z0 + m->z1) - Q.tzb, -0.01, 1.5);
            PROP("shaft: its top over the ridge (m)", Q.top - m->top, COL6_OVER - 0.01, COL6_OVER + 0.01);
            PROP("side tower: past the shaft (m)", o * (Q.qx1 - Q.xo), COL6_ST_W - 0.01, COL6_ST_W + 0.01);
            PROP("side tower: behind the shaft's front (m)", Q.qz0 - Q.zs, COL6_ST_IN - 0.01, COL6_ST_IN + 0.01);
            PROP("side tower: its top over the eaves (the dormers') (m)", Q.qtop - m->eaves, 1.5, 2.6);
            PROP("pylons: their heads over the ground (m)", Q.ph, 2.6, 3.3);
            PROP("pylons: out from the front (m)", m->z0 - Q.pz, COL6_PZ - 0.01, COL6_PZ + 0.01);
            PROP("pylons: the far one in from the far end (m)", o * (Q.px[0] - Q.xf), COL6_PY_FAR - 0.01, COL6_PY_FAR + 0.01);
            PROP("pylons: the door's along the front, of W", o * (Q.px[1] - Q.xf) / W, 0.55, 0.61);
            PROP("beams: past the pylons' heads (m)", Q.pz - COL6_PY_Z1 - Q.bz, COL6_BM_PAST - 0.01, COL6_BM_PAST + 0.01);
            PROP("far beam: its top under the sills at the wall (m)", sill - Q.fb1, 0.1, 0.25);
            PROP("door's beam: its rise to the wall (m)", Q.db1 - Q.db0, 0.4, 1.0);
            PROP("door's beam: its top under the sills at the wall (m)", sill - Q.db1, 0.05, 0.25);
            PROP("lean-to: from the far beam to the tower's face (m)", o * (Q.lb - Q.la) - (W - COL6_PY_FAR - 0.5 * COL6_BM_FAR - COL6_TW_F * W), -0.01, 0.01);
            PROP("lean-to: before the door, across (m)", o * (Q.lb - Q.na), 1.5, 2.7);
            PROP("lean-to: its front past the beams' ends (m)", Q.bz - Q.gz, -0.3, 0.1);
            PROP("terrace: out from the front (m)", m->z0 - Q.tz, COL6_TER - 0.01, COL6_TER + 0.01);
            PROP("terrace: to the tower (m)", o * (Q.xi - Q.tb), -0.01, 0.01);
            PROP("low wall: to the tower (m)", o * (Q.xi - Q.wd), -0.01, 0.01);
            PROP("steps: across, the wall to the tower (m)", Q.sz1 - Q.sz0, 1.09, 2.0);
            PROP("steps: their foot in front of the tower, of its width", (Q.sf - Q.xi) / (Q.xo - Q.xi), 0.0, 0.8);
            if (g->unit[0].door >= 0) {
                const HDoor *dr = &g->door[g->unit[0].door];
                PROP("door: along the front, of W", o * (dr->x - Q.xf) / W, 0.66, 0.76);
                PROP("door: in the middle before the door's beam and the tower (m)", fabs(dr->x - 0.5 * (Q.na + Q.lb)), 0.0, 0.02);
                if (dr->path >= 0) {
                    const HSite *ps = &g->site[dr->path];
                    PROP("path: from the steps' foot (m)", fabs((o > 0.0 ? ps->x0 : ps->x1) - Q.sf), 0.0, 0.02);
                    PROP("path: to the tower's front (m)", Q.tzf - ps->z1, -0.01, 0.01);
                } else { printf("  no path  OUT OF RANGE\n"); bad++; }
            } else { printf("  no door  OUT OF RANGE\n"); bad++; }
            PROP("main: side-gabled", m->roof == HR_GABLE && m->ridgeX && !m->hipEnd, 1.0, 1.0);
            PROP("main: no front gable", home_xgable(g, 0, NULL, NULL, NULL, NULL), 0.0, 0.0);
            PROP("main: two storeys", m->storeys, 2.0, 2.0);
            PROP("main: five bays", home_bay_count(g->style, W, 0), 5.0, 5.0);
            int porch = 0, wing = 0, up = 0, down = 0;
            for (int i = 0; i < g->nvol; ++i) {
                porch += g->vol[i].role == HV_PORCH && g->vol[i].unit == 0;
                if (home_car_wing(&g->vol[i]) && (g->vol[i].x0 + g->vol[i].x1 > m->x0 + m->x1) == (o > 0.0)) wing = 1;
            }
            /* (the front's windows: the shell's glass in the main's front, not the slits) */
            for (int i = 0; i < L.n; ++i) {
                const HShellFace *f = &L.f[i];
                if (f->surf != HF_GLASS || f->nrm[2] > -0.9f || f->n < 3) continue;
                double cxw = 0.0, cyw = 0.0, czw = 0.0;
                for (int k = 0; k < f->n; ++k) { cxw += f->p[k][0]; cyw += f->p[k][1]; czw += f->p[k][2]; }
                cxw /= f->n; cyw /= f->n; czw /= f->n;
                if (czw < m->z0 - 0.02 || czw > m->z0 + 0.4 || cxw < m->x0 || cxw > m->x1 || cyw > m->eaves) continue;
                if (cyw < Q.F) down++; else up++;
            }
            PROP("porch: none (the pylons')", porch, 0.0, 0.0);
            PROP("garage: beside the tower", wing, 1.0, 1.0);
            PROP("chimneys: none", g->nchim, 0.0, 0.0);
            PROP("windows: up the front", up, 4.0, 4.0);
            PROP("windows: down the front", down, 3.0, 3.0);
        }
    }
    /* HM10b4a1: the craftsman's added storey (CR2; the lab's mock-up, pmodel_lab --vig craftsman2, the board 2JTLhkRbJypXNUEsm3cTjx
     * answered 2026-12-23: the gable narrowed to 0.64 of the front, the rest a two-storey block in precast panels under a low
     * hip, the box 0.43 of the front out 1.3 m over the veranda's roof and back 3.5 m, the deck over the gable's ridge beside it,
     * a glass hatch in it, the solar awning over it) */
    if (D->style == HS_CRAFTSMAN && dsg == 2) {
        HCrAdd A;
        if (!home_cr_add_u(g, 0, &A)) { printf("  no box  OUT OF RANGE\n"); bad++; }
        else {
            const double o = A.o;
            const HVol *fv = &g->vol[A.front], *bv = &g->vol[A.block], *pv = &g->vol[A.porch];
            PROP("front: across, the gable and the block (m)", A.W, CR2_W_MIN - 0.01, 14.0);
            PROP("gable: of the front", o * (A.xg - A.xf) / A.W, CR2_GABLE_F - 0.01, CR2_GABLE_F + 0.01);
            PROP("gable: a storey and a half (its knee)", m->storeys == 1 && m->roof == HR_GABLE && !m->ridgeX, 1.0, 1.0);
            PROP("gable: its pitch (degrees)", m->pitch, 30.0, 34.0);
            PROP("box: of the front", o * (A.xe - A.xi) / A.W, CR2_BOX_F - 0.01, CR2_BOX_F + 0.01);
            PROP("box: over the gable's roof (m)", o * (A.xg - A.xi), 0.3, 1.2);
            PROP("box: proud of the front (m)", A.z0 - A.zf, CR2_OUT - 0.01, CR2_OUT + 0.01);
            PROP("box: back behind the front (m)", A.zb - A.z0, CR2_BACK - 0.01, CR2_BACK + 0.01);
            PROP("box: its soffit over the veranda's roof (m)", A.bs - pv->top, CR2_SOFFIT - 0.01, 1.2);
            PROP("box: its soffit over the gable's eaves (m)", A.bs - A.E, CR2_OVER_E - 0.01, 1.2);
            PROP("box: its band, the soffit to the sill (m)", A.sill - A.bs, CR2_BAND - 0.01, CR2_BAND + 0.01);
            PROP("box: its glass (m)", A.head - A.sill, CR2_WIN_H - 0.01, CR2_WIN_H + 0.01);
            PROP("box: its slab's top over the gable's apex (m)", A.slab - A.apex, 0.6, 2.4);
            PROP("box: its louvre panel across (m)", o * (A.xl - A.xi) - CR2_FRAME, 0.8, CR2_LOUVRE + 0.01);
            PROP("box: the glass round the corner, back (m)", A.zr - A.zf, CR2_RETURN - 0.01, CR2_RETURN + 0.01);
            PROP("block: under the box, a storey to its soffit", fv->storeys == 1 && fabsf(fv->eaves - A.bs) < 0.01f, 1.0, 1.0);
            PROP("block: behind it, two storeys", bv->storeys, 2.0, 2.0);
            PROP("block: its roof's pitch (degrees)", bv->pitch, CR2_HIP_P - 0.01, CR2_HIP_P + 0.01);
            PROP("block: hipped at the back", bv->hipEnd == HSIDE_N + 1 && !bv->ridgeX, 1.0, 1.0);
            PROP("block: its roof's top under the box's slab (m)", A.slab - bv->top, 0.3, 3.0);
            PROP("veranda: across the whole front (m)", fabs((pv->x1 - pv->x0) - A.W), 0.0, 0.02);
            PROP("veranda: deep (m)", pv->z1 - pv->z0, CR2_YARD - 0.01, 2.51);
            PROP("deck: its floor over the gable's apex (m)", A.dk - A.apex, CR2_DECK_UP - 0.01, CR2_DECK_UP + 0.01);
            PROP("deck: in from the gable's outer wall (m)", o * (A.dxo - A.xf), CR2_DECK_IN - 0.01, CR2_DECK_IN + 0.01);
            PROP("deck: across, to the box (m)", o * (A.xi - A.dxo), 3.5, 6.5);
            PROP("deck: deep (m)", A.dzb - A.dzf, CR2_DECK_Z1 - CR2_DECK_Z0 - 0.01, CR2_DECK_Z1 - CR2_DECK_Z0 + 0.01);
            PROP("deck: the box's wall over its floor (m)", A.slab - A.dk, 0.6, 2.0);
            PROP("deck: its hatch's slide clear of the outer rail (m)", o * (A.xi - A.dxo) - CR2_HATCH_IN - (1.5 * HR_HATCH_L - 0.1) - 0.1, 0.0, 9.0);
            PROP("awning: its panels over the deck (m)", CR2_AWN_H, 2.3, 2.6);
            if (g->unit[0].door >= 0) {
                const HDoor *dr = &g->door[g->unit[0].door];
                PROP("door: in from the gable's end by the block (m)", o * (A.xg - dr->x) - 0.5 * dr->width, CR2_DOOR_IN - 0.01, CR2_DOOR_IN + 0.01);
            } else { printf("  no door  OUT OF RANGE\n"); bad++; }
            PROP("chimneys: none", g->nchim, 0.0, 0.0);
        }
    }
    /* HM10b4a2: the craftsman's cantilever and service column (CR6; the lab's mock-up, pmodel_lab --vig craftsman6, the board
     * 2JTLhkRbJypXNUEsm3cTjx answered 2026-12-23: two storeys, the upper brick under a flat precast eave slab 0.9 m out, the box
     * 0.46 of the front over the veranda, the deck under the solar awning, the stair head and its tanks, the vessel and its
     * pipes, the two-storey annexe 1.1 m off the end wall) */
    if (D->style == HS_CRAFTSMAN && dsg == 6) {
        HCr6 A;
        int nb = 0;
        for (int i = 0; i < g->nins; ++i) nb += home_cr6(g, &g->ins[i], &A);
        if (!nb || !home_cr6_u(g, 0, &A)) { printf("  no box  OUT OF RANGE\n"); bad++; }
        else {
            const double o = A.o;
            const HVol *pv = &g->vol[A.porch], *av = &g->vol[A.annexe];
            PROP("main: across (m)", A.W, CR6_W_MIN - 0.01, CR6_W_MAX + 0.01);
            PROP("main: two storeys, flat, no parapet", m->storeys == 2 && m->roof == HR_FLAT && m->parapet == 0, 1.0, 1.0);
            PROP("main: its eave slab out (m)", m->overhang, CR6_EAVE - 0.01, CR6_EAVE + 0.01);
            PROP("main: deep (m)", m->z1 - m->z0, CR6_DEPTH_MIN - 0.01, 12.5);
            PROP("box: of the front", o * (A.xe - A.xi) / A.W, CR6_BOX_F - 0.01, CR6_BOX_F + 0.01);
            PROP("box: proud of the end wall (m)", o * (A.xo - A.xe), CR6_BOX_PROUD - 0.01, CR6_BOX_PROUD + 0.01);
            PROP("box: proud of the front (m)", A.z0 - A.zf, CR6_VER0 - CR6_BOX_IN - 0.01, CR6_VER1 - CR6_BOX_IN + 0.01);
            PROP("box: short of the veranda's front (m)", A.zf - A.pz, CR6_BOX_IN - 0.01, CR6_BOX_IN + 0.01);
            PROP("box: back behind the front (m)", A.zb - A.z0, CR6_BACK - 0.01, CR6_BACK + 0.01);
            PROP("box: its soffit over the veranda's eaves (m)", A.bs - A.pe, CR6_SOFFIT - 0.01, 0.5);
            PROP("box: its soffit under the first floor (m)", A.F - A.bs, 0.1, 0.5);
            PROP("box: its parapet, the soffit to the sill (m)", A.sill - A.bs, 1.3, 1.8);
            PROP("box: its glass (m)", A.head - A.sill, 1.4, 2.0);
            PROP("box: its glass's head over the eaves (m)", A.head - A.E, CR6_HEAD_UP - 0.01, CR6_HEAD_UP + 0.01);
            PROP("box: its slab's top over the roof (m)", A.slab - A.rt, 0.5, 0.7);
            PROP("box: its solid at the inner end (m)", o * (A.xw - A.xi), CR6_FRAME_IN - 0.01, CR6_FRAME_IN + 0.01);
            PROP("box: the glass round the corner, back (m)", A.zr - A.zf, CR6_RETURN - 0.01, CR6_RETURN + 0.01);
            PROP("veranda: across the whole front (m)", fabs((pv->x1 - pv->x0) - A.W), 0.0, 0.02);
            PROP("veranda: deep (m)", pv->z1 - pv->z0, CR6_VER0 - 0.01, CR6_VER1 + 0.01);
            PROP("veranda: its lean-to's pitch (degrees)", pv->pitch, 14.99, 20.01);
            PROP("deck: in from the far end (m)", o * (A.dxo - A.xf), CR6_DECK_IN - 0.01, CR6_DECK_IN + 0.01);
            PROP("deck: across, to the box (m)", o * (A.dxi - A.dxo), 2.8, 6.0);
            PROP("deck: from behind the front (m)", A.dzf - A.z0, CR6_DECK_Z0 - 0.01, CR6_DECK_Z0 + 0.01);
            PROP("deck: deep (m)", A.dzb - A.dzf, CR6_DECK_Z1 - CR6_DECK_Z0 - 0.01, CR6_DECK_Z1 - CR6_DECK_Z0 + 0.01);
            PROP("deck: the box's wall over its floor (m)", A.slab - A.dk, 0.4, 0.6);
            PROP("stair head: across (m)", o * (A.xe - A.kxi), CR6_HEAD_W - 0.01, CR6_HEAD_W + 0.01);
            PROP("stair head: behind the box's back (m)", A.kz0 - A.zb, 0.15, 0.25);
            PROP("stair head: in front of the main's back (m)", m->z1 - A.kz1, 0.5, 9.0);
            PROP("stair head: over the deck (m)", A.ktop - A.dk, CR6_HEAD_H - 0.01, CR6_HEAD_H + 0.01);
            PROP("vessel: its top over the box's slab (m)", A.vy1 - A.slab, CR6_VES_UP - 0.01, CR6_VES_UP + 0.01);
            PROP("vessel: clear of the annexe (m)", o * (A.axi - A.vx) - CR6_VES_R, 0.1, 0.3);
            PROP("vessel: in front of the annexe (m)", A.az0 - (A.vz + CR6_VES_R), 0.05, 0.3);
            PROP("annexe: off the end wall (m)", o * (A.axi - A.xe), CR6_ANX_GAP - 0.01, CR6_ANX_GAP + 0.01);
            PROP("annexe: across (m)", fabs(A.axo - A.axi), CR6_ANX_W - 0.01, CR6_ANX_W + 0.01);
            PROP("annexe: set back (m)", A.az0 - A.z0, CR6_ANX_SET - 0.01, CR6_ANX_SET + 0.01);
            PROP("annexe: deep (m)", A.az1 - A.az0, CR6_ANX_D - 0.01, 9.0);
            PROP("annexe: two storeys, front-gabled", av->storeys == 2 && av->roof == HR_GABLE && !av->ridgeX, 1.0, 1.0);
            PROP("annexe: its pitch (degrees)", av->pitch, CR6_ANX_P - 0.01, CR6_ANX_P + 0.01);
            PROP("annexe: its upper floor under the house's (m)", A.F - A.af, CR6_ANX_DROP - 0.01, CR6_ANX_DROP + 0.01);
            PROP("annexe: its ridge under the eave slab's top (m)", A.rt - av->top, 0.0, 0.6);
            if (g->unit[0].door >= 0) {
                const HDoor *dr = &g->door[g->unit[0].door];
                PROP("door: under the box, in from its inner face (m)", o * (dr->x - A.xi), CR6_DOOR_IN - 0.01, 0.75);
            } else { printf("  no door  OUT OF RANGE\n"); bad++; }
            PROP("chimneys: none", g->nchim, 0.0, 0.0);
        }
    }
    /* HM10b4b: the craftsman's cantilevered section (CR3; the lab's mock-up, pmodel_lab --vig craftsman3, signed off 2026-12-23:
     * the front gable whole, the block 0.33 of the front 5.5 m back under the apex, its loggia 0.6 m deep behind the lattice, the
     * raked wall 1 m past the end wall, the section over the veranda from 0.4 m past the far wall, its first piers, the strut) */
    if (D->style == HS_CRAFTSMAN && dsg == 3) {
        HCr3 A;
        int nb = 0;
        for (int i = 0; i < g->nins; ++i) nb += home_cr3(g, &g->ins[i], &A);
        if (!nb || !home_cr3_u(g, 0, &A)) { printf("  no block  OUT OF RANGE\n"); bad++; }
        else {
            const double o = A.o;
            const HVol *pv = &g->vol[A.porch];
            const double bw = o * (A.xe - A.xb);
            PROP("main: across (m)", A.W, CR3_W_MIN - 0.01, CR3_W_MAX + 0.01);
            PROP("main: storey and a half, front-gabled", m->storeys == 1 && m->roof == HR_GABLE && !m->ridgeX && m->eaves > A.F + 0.3, 1.0, 1.0);
            PROP("main: deep behind the block (m)", m->z1 - A.zb, 2.5, 9.0);
            PROP("block: of the front", bw / A.W, 0.3, CR3_BLOCK_F + 0.01);
            PROP("block: the gable's ribbon clear (m)", fabs(A.xb - 0.5 * (m->x0 + m->x1)), CR3_RIB_CLR - 0.01, 9.0);
            PROP("block: back from the front (m)", A.zb - A.z0, CR3_BACK - 0.01, CR3_BACK + 0.01);
            PROP("block: its top under the apex (m)", A.apex - A.top, CR3_UNDER - 0.01, CR3_UNDER + 0.01);
            PROP("block: its top over the eaves (m)", A.top - A.E, 1.6, 4.0);
            PROP("block: its upper storey's room, the floor to the band (m)", A.top - CR3_BAND - A.F, 2.4, 3.6);
            PROP("loggia: deep (m)", A.zl - A.z0, CR3_LOGGIA - 0.01, CR3_LOGGIA + 0.01);
            PROP("loggia: across inside (m)", bw - CR3_PIER - CR3_WALL, 1.9, 3.5);
            PROP("raked wall: its foot past the end wall (m)", o * (A.rr0 - A.xe), CR3_RAKE_OUT - 0.01, CR3_RAKE_OUT + 0.01);
            PROP("raked wall: its lean (degrees)", atan(fabs(A.rl0 - A.rl1) / (A.top - A.P)) * 57.29578, 8.0, 13.0);
            PROP("raked wall: its foot inside the plot (m)", o > 0.0 ? g->unit[0].x1 - (A.rr0 + 0.1) : (A.rr0 - 0.1) - g->unit[0].x0, 0.3, 9.0);
            PROP("section: its fascia's foot over the deck (m)", A.sy0 - A.P, CR3_SEC_Y0 - 0.01, CR3_SEC_Y0 + 0.01);
            PROP("section: its top under the eaves (m)", A.E - A.sy1, 0.3, 2.0);
            PROP("veranda: from the far end (m)", o > 0.0 ? pv->x0 - m->x0 : m->x1 - pv->x1, -0.01, 0.02);
            PROP("veranda: its end past the block's inner face (m)", o > 0.0 ? pv->x1 - A.xb : A.xb - pv->x0, CR3_VER_PAST - 0.01, CR3_VER_PAST + 0.01);
            PROP("veranda: deep (m)", pv->z1 - pv->z0, CR3_VER0 - 0.01, CR3_VER1 + 0.01);
            PROP("veranda: its columns to the fascia (m)", pv->eaves - A.sy0, -0.01, 0.01);
            if (g->unit[0].door >= 0) {
                const HDoor *dr = &g->door[g->unit[0].door];
                PROP("door: short of the block (m)", o * (A.xb - dr->x), CR3_DOOR - 0.01, CR3_DOOR + 0.01);
            } else { printf("  no door  OUT OF RANGE\n"); bad++; }
            PROP("chimneys: none", g->nchim, 0.0, 0.0);
        }
    }
    /* HM10b4b: the craftsman's attic room and glazed gable (CR4; the lab's mock-up, pmodel_lab --vig craftsman4, signed off
     * 2026-12-23: the room 0.56 of the front astride the ridge 1.4-6.6 m back, its floor where its sides meet the slopes, its
     * top 2.37 m over that; the wall dormer's ridge in line with the room's top; the band 0.25-2.05 m over the eaves; the beam
     * over the veranda and round the corner pier; the stack behind the room) */
    if (D->style == HS_CRAFTSMAN && dsg == 4) {
        HCr4 A;
        int nb = 0;
        for (int i = 0; i < g->nins; ++i) nb += home_cr4(g, &g->ins[i], &A);
        if (!nb || !home_cr4_u(g, 0, &A)) { printf("  no attic room  OUT OF RANGE\n"); bad++; }
        else {
            const double o = A.o;
            const HVol *pv = &g->vol[A.porch];
            PROP("main: across (m)", A.W, CR4_W_MIN - 0.01, CR4_W_MAX + 0.01);
            PROP("main: one storey, front-gabled, no knee wall", m->storeys == 1 && m->roof == HR_GABLE && !m->ridgeX, 1.0, 1.0);
            PROP("main: its pitch (degrees)", m->pitch, CR4_PITCH - 0.01, CR4_PITCH + 0.01);
            PROP("main: deep (m)", A.z1 - A.z0, CR4_DEPTH_MIN - 0.01, 14.0);
            PROP("room: of the front", fabs(A.rx1 - A.rx0) / A.W, CR4_ROOM_F - 0.01, CR4_ROOM_F + 0.01);
            PROP("room: back from the front (m)", A.rz0 - A.z0, CR4_ROOM_Z0 - 0.01, CR4_ROOM_Z0 + 0.01);
            PROP("room: behind it to the back wall (m)", A.z1 - A.rz1, 2.5, 8.0);
            PROP("room: its floor to its top (m)", A.rtop - A.fl, CR4_ROOM_UP - 0.01, CR4_ROOM_UP + 0.01);
            PROP("room: its top over the apex (m)", A.rtop - A.apex, 0.2, 1.4);
            PROP("room: its lights (m)", A.wy1 - A.wy0, 0.9, 1.6);
            PROP("dormer: its ridge at the room's top (m)", A.dR + 0.14 - A.rtop, -0.01, 0.01);
            PROP("dormer: its face over the eaves (m)", A.dE - A.E, CR4_DORM_E - 0.01, CR4_DORM_E + 0.01);
            PROP("band: over the eaves (m)", A.gb - A.E, CR4_BAND1 - 0.01, CR4_BAND1 + 0.01);
            PROP("band: its head under the apex (m)", A.apex - A.gb, 0.5, 1.6);
            PROP("beam: its foot over the deck (m)", A.by0 - A.P, 2.2, 3.2);
            PROP("beam: its outer face inside the plot (m)", o > 0.0 ? g->unit[0].x1 - (A.xe + CR4_BEAM_OUT) : (A.xe - CR4_BEAM_OUT) - g->unit[0].x0, 0.3, 9.0);
            PROP("veranda: from the far end (m)", o > 0.0 ? pv->x0 - m->x0 : m->x1 - pv->x1, -0.01, 0.02);
            PROP("veranda: past the end wall (m)", o > 0.0 ? pv->x1 - m->x1 : m->x0 - pv->x0, CR4_PAST - 0.01, CR4_PAST + 0.01);
            PROP("veranda: deep (m)", pv->z1 - pv->z0, CR4_VER0 - 0.01, CR4_VER1 + 0.01);
            PROP("veranda: its columns to the beam (m)", pv->eaves - A.by0, -0.01, 0.01);
            PROP("stack: behind the room (m)", A.kz0 - A.rz1, 0.5, 2.0);
            PROP("stack: before the back wall (m)", A.z1 - A.kz1, 0.4, 6.0);
            if (g->unit[0].door >= 0) {
                const HDoor *dr = &g->door[g->unit[0].door];
                PROP("door: of the front from the far end", o * (dr->x - A.xf) / A.W, CR4_DOOR - 0.01, CR4_DOOR + 0.01);
                PROP("door: short of the louvre room (m)", o * (A.lx - dr->x) - 0.5 * dr->width, 0.2, 2.0);
            } else { printf("  no door  OUT OF RANGE\n"); bad++; }
            PROP("chimneys: none", g->nchim, 0.0, 0.0);
        }
    }
    /* HM10b4b: the craftsman's half-round bay (CR5; the lab's mock-up, pmodel_lab --vig craftsman5, signed off 2026-12-23: hipped
     * at 30, the front slope over the veranda to 0.2 m past the deck, the soffit 2.95 m over the plinth; the bay r 2.4 m 0.2 m out
     * past the end wall, its centre on the cone's; the veranda to the bay on two piers; the shed dormer; the plant base) */
    if (D->style == HS_CRAFTSMAN && dsg == 5) {
        HCr5 A;
        int nb = 0;
        for (int i = 0; i < g->nins; ++i) nb += home_cr5(g, &g->ins[i], &A);
        if (!nb || !home_cr5_u(g, 0, &A)) { printf("  no bay  OUT OF RANGE\n"); bad++; }
        else {
            const double o = A.o;
            const HVol *pv = &g->vol[A.porch];
            PROP("main: across (m)", A.W, CR5_W_MIN - 0.01, CR5_W_MAX + 0.01);
            PROP("main: one storey, hipped", m->storeys == 1 && m->roof == HR_HIP, 1.0, 1.0);
            PROP("main: its pitch (degrees)", m->pitch, CR5_PITCH - 0.01, CR5_PITCH + 0.01);
            PROP("main: deep (m)", A.z1 - A.z0, CR5_DEPTH_MIN - 0.01, 14.0);
            PROP("roof: its soffit over the plinth (m)", A.ey - A.P, CR5_SOFFIT - 0.01, CR5_SOFFIT + 0.01);
            PROP("roof: its slopes over the walls the hip's (m)", A.E - (A.rt + CR5_OV * A.tp), -0.01, 0.01);
            PROP("roof: its front eave past the deck (m)", A.pz - A.rz, CR5_ROOF_PAST - 0.01, CR5_ROOF_PAST + 0.01);
            PROP("bay: out past the end wall (m)", o * (A.bcx - A.xe) + CR5_BAY_R, CR5_BAY_OUT - 0.01, CR5_BAY_OUT + 0.01);
            PROP("bay: its centre in front of the wall (m)", A.z0 - A.bcz, 0.2, 0.6);
            PROP("bay: meets the end wall behind the corner (m)", A.ze - A.z0, 0.3, 0.8);
            PROP("bay: of the front", o * (A.xe - A.xw) / A.W, 0.38, 0.52);
            PROP("bay: its lights (m)", A.head - A.sill, 1.4, 2.2);
            PROP("cone: its eave out from the bay (m)", A.Rc - CR5_BAY_R, CR5_OV - CR5_BAY_OUT - 0.01, CR5_OV - CR5_BAY_OUT + 0.01);
            PROP("veranda: from the far end (m)", o > 0.0 ? pv->x0 - m->x0 : m->x1 - pv->x1, -0.01, 0.02);
            PROP("veranda: to the bay (m)", o > 0.0 ? A.xw - pv->x1 : pv->x0 - A.xw, -0.02, 0.02);
            PROP("veranda: deep (m)", pv->z1 - pv->z0, CR5_VER - 0.01, CR5_VER + 0.01);
            PROP("veranda: its columns to the beam (m)", pv->eaves - (A.ey - CR5_BEAM), -0.01, 0.01);
            PROP("dormer: its top under the ridge (m)", A.ridge - A.de, 0.3, 3.0);
            PROP("dormer: across (m)", A.dx1 - A.dx0, 3.5, 5.2);
            PROP("plant base: before the back wall (m)", A.z1 - A.kz1, 0.6, 7.0);
            PROP("plant base: its top under the ridge (m)", A.ridge - A.ky1, CR5_PLANT_DN - 0.01, CR5_PLANT_DN + 0.01);
            {   /* (the side gate's piers clear of every other) */
                HPier P[32];
                const int np = home_piers(g, P, 32);
                int clash = 0;
                for (int i = 0; i < np; ++i)
                    for (int j = i + 1; j < np; ++j)
                        if (fabsf(P[i].x - P[j].x) < g->bset.pierW - 0.01f && fabsf(P[i].z - P[j].z) < g->bset.pierW - 0.01f) clash++;
                PROP("garden wall: piers overlapping", clash, 0.0, 0.0);
            }
            if (g->unit[0].door >= 0) {
                const HDoor *dr = &g->door[g->unit[0].door];
                PROP("door: of the front from the far end", o * (dr->x - A.xf) / A.W, CR5_DOOR - 0.01, CR5_DOOR + 0.01);
            } else { printf("  no door  OUT OF RANGE\n"); bad++; }
            PROP("chimneys: none", g->nchim, 0.0, 0.0);
        }
    }
#undef PROP
    if (bad) printf("FAIL: %d of the panel's proportions out of range\n", bad);
    return bad ? 1 : 0;
}

int main(int argc, char **argv) {
    if (argc > 1 && strcmp(argv[1], "--ring") == 0)   /* HM9a2b */
        return ring_lab(argc > 2 ? atoi(argv[2]) : 200, argc > 3 ? argv[3] : NULL);
    if (argc > 4 && strcmp(argv[1], "--ringview") == 0) { ring_view(argc, argv); return 0; }
    if (argc > 1 && strcmp(argv[1], "--horseshoe") == 0)   /* HM9a2a */
        return horseshoe_lab(argc > 2 ? atoi(argv[2]) : 200, argc > 3 ? argv[3] : NULL);
    if (argc > 4 && strcmp(argv[1], "--horseshoeview") == 0) { horseshoe_view(argc, argv); return 0; }
    if (argc > 1 && strcmp(argv[1], "--blocks") == 0)   /* HM8a */
        return block_lab(argc > 2 ? atoi(argv[2]) : 10000, argc > 3 ? argv[3] : NULL, argc > 4 ? atoi(argv[4]) : -1);
    if (argc > 5 && strcmp(argv[1], "--blockview") == 0) { block_view(argc, argv); return 0; }
    home_roof_grids_load(NEONCITY_ASSETS);   /* HM6d2: the tiled roofs' grids */
    if (argc > 5 && strcmp(argv[1], "--find") == 0) {   /* --find ARCH STYLE KIND N: the --view seeds under N whose row has an insertion of KIND */
        int a = 0, style = home_style_find(-1, argv[3]), kind = -1, found = 0;
        for (int k = 0; k < HOME_ARCH_COUNT; ++k) if (strcmp(argv[2], ARCH[k]) == 0) a = k;
        for (int k = 0; k < HI_COUNT; ++k) if (strcmp(argv[4], home_insert_name(k)) == 0) kind = k;
        HomePlot P[HG_MAX_UNITS];
        HGraph *g = (HGraph *)malloc(sizeof(HGraph));
        for (int s = 0; s < atoi(argv[5]) && found < 12; ++s) {
            const int n = make_row(a, style < 0 ? 0 : style, hash_combine(0x40A1Bu + (uint32_t)a * 7919u, (uint32_t)s), P);
            home_build(P, n, 0.5f, g, NULL);
            if (strcmp(argv[4], "stackconc") == 0) {   /* (HM10: the rows with a concrete porch stack) */
                for (int i = 0; i < g->nvol; ++i)
                    if (home_porch_stack(&g->vol[i]) && home_stack_concrete(g, g->vol[i].unit)) { printf("seed %d: unit %d, a concrete stack\n", s, g->vol[i].unit); found++; break; }
                continue;
            }
            for (int i = 0; i < g->nins; ++i) {
                const HInsert *in = &g->ins[i];
                if (in->kind != kind) continue;
                static const char *const WALLS[4] = { "front", "back", "west side", "east side" };
                /* (HM5c2c2: a roof kind's make, and a room's a dormer) */
                printf("seed %d: unit %d, %s, %s, storeys %d-%d, %.1f..%.1f, out %.2f%s%s%s%s\n", s, in->unit,
                       home_insert_roof(in->kind) ? home_insert_face_name(in->face) : home_insert_shape_name(in->shape),
                       WALLS[in->wall & 3], in->s0, in->s1, in->x0, in->x1, in->depth, in->cage ? ", steel" : "", in->screen ? ", screen" : "",
                       in->raised ? ", raised" : "", in->r > 0.05f && home_insert_roof(in->kind) ? ", rounded" : "");
                found++;
                break;
            }
        }
        return 0;
    }
    if (argc > 4 && strcmp(argv[1], "--panel") == 0) return lab_panel(argc, argv);   /* HM10b0 */
    if (argc > 6 && strcmp(argv[1], "--view") == 0) {   /* --view ARCH STYLE SEED OUT.png YAW [PITCH [LOD|kit]]: one row's near shell, large */
        int a = 0, style = home_style_find(-1, argv[3]);
        for (int k = 0; k < HOME_ARCH_COUNT; ++k) if (strcmp(argv[2], ARCH[k]) == 0) a = k;
        HomePlot P[HG_MAX_UNITS];
        HGraph *g = (HGraph *)malloc(sizeof(HGraph));
        const int n = make_row(a, style < 0 ? 0 : style, hash_combine(0x40A1Bu + (uint32_t)a * 7919u, (uint32_t)atoi(argv[4])), P);
        {   /* the row's decision log (its repairs: why a part was left off) */
            char *gb = (char *)malloc(1 << 16);
            BLog glog = { gb, 1 << 16, 0 };
            gb[0] = 0;
            home_build(P, n, 0.5f, g, &glog);
            printf("%s", gb);
            free(gb);
        }
        FaceList L = { 0 };
        float dy[HG_MAX_UNITS] = { 0 };
        if (argc > 8 && strcmp(argv[8], "kit") == 0) {   /* HM5: dressed, the kit built in */
            PmMesh M = { 0 };
            Pm pm;
            pm_begin(&pm, &M, NULL, PM_LOD0);
            HDress D;
            memset(&D, 0, sizeof(D));
            D.pm = &pm; D.sx = 1.0f;
            char *lb = (char *)malloc(1 << 16);
            BLog log = { lb, 1 << 16, 0 };
            lb[0] = 0;
            D.log = &log;
            home_shell_kit(g, dy, collect_face, &L, NULL, &D);
            kit_faces(&M, &L);
            printf("%s", lb);
            free(lb);
        } else home_shell(g, argc > 8 ? atoi(argv[8]) : HSH_NEAR, dy, collect_face, &L, NULL);
        Image im = { 1600, 1200, NULL };
        im.p = (unsigned char *)malloc((size_t)im.w * im.h * 3);
        for (int i = 0; i < im.w * im.h; ++i) { im.p[i * 3] = 30; im.p[i * 3 + 1] = 34; im.p[i * 3 + 2] = 40; }
        draw_shell(&im, 0, 0, im.w, im.h, &L, (float)atof(argv[6]), argc > 7 ? (float)atof(argv[7]) : 15.0f);
        stbi_write_png(argv[5], im.w, im.h, 3, im.p, im.w * 3);
        printf("%d faces\n", L.n);
        for (int i = 0; i < L.n; ++i) {
            const HShellFace *f = &L.f[i];
            if (f->surf != HF_GLASS && f->surf != HF_DOOR) continue;
            float u0 = 1e9f, u1 = -1e9f, v0 = 1e9f, v1 = -1e9f;
            for (int q = 0; q < f->n; ++q) { u0 = fminf(u0, f->uv[q][0]); u1 = fmaxf(u1, f->uv[q][0]); v0 = fminf(v0, f->uv[q][1]); v1 = fmaxf(v1, f->uv[q][1]); }
            printf("  %s: uv %.2f..%.2f x %.2f..%.2f, size %.2f x %.2f, normal %.2f %.2f %.2f\n", f->surf == HF_GLASS ? "glass" : "door", u0, u1, v0, v1,
                   (f->aux & 1023u) * 0.01f, ((f->aux >> 10) & 1023u) * 0.01f, f->nrm[0], f->nrm[1], f->nrm[2]);
        }
        return 0;
    }
    if (argc > 1 && strcmp(argv[argc - 1], "--coverage") == 0) { g_coverage = 1; argc--; }
    const int seeds = argc > 1 ? atoi(argv[1]) : 10000;
    const char *out = argc > 2 ? argv[2] : NULL;
    const int verbose = argc > 3 ? atoi(argv[3]) : -1;
    HGraph *g = (HGraph *)malloc(sizeof(HGraph)), *g2 = (HGraph *)malloc(sizeof(HGraph));
    char *buf = (char *)malloc(1 << 16);
    HomePlot P[HG_MAX_UNITS];
    int failures = 0;
    printf("home_lab: %d rows an archetype, every style in turn (%d styles)\n", seeds, HS_COUNT);
    for (int a = 0; a < HOME_ARCH_COUNT; ++a) {
        Stats st;
        memset(&st, 0, sizeof(st));
        g_nrep = g_nrej = 0;
        int shown = 0;
        for (int i = 0; i < lab_rows(seeds); ++i) {
            int s;
            const int style = lab_row(i, seeds, &s);
            if (style < 0) continue;
            const uint32_t seed = hash_combine(0x40A1Bu + (uint32_t)a * 7919u, (uint32_t)s);
            const int n = make_row(a, style, seed, P);
            const float aff = hash_float(hash_combine(seed, 0xAFFu));
            BLog log = { buf, 1 << 16, 0 };
            buf[0] = 0;
            const clock_t t0 = clock();
            home_build(P, n, aff, g, &log);
            st.ms += 1000.0 * (double)(clock() - t0) / CLOCKS_PER_SEC;
            count_tags(buf, "  repair ", g_rep, &g_nrep, s);
            count_tags(buf, "  rejected ", g_rej, &g_nrej, s);
            survey(g, &st);
            if (city_row(a, style)) {
                survey_body(g);
                survey_balc(g);
                survey_bound(g);
                survey_ins(g);
                survey_yard(g);
                survey_back(g);   /* HM7b1b */
                survey_fin(g);
            }
            if (s == verbose) printf("--- %s seed %d ---\n%s", ARCH[a], s, buf);
            if (g->empty) {
                if (shown++ < 3) printf("FAIL: %s seed %d (%s) left no house\n%s", ARCH[a], s, home_style_name(style), buf);
                failures++;
                continue;
            }
            if (!home_validate(g, NULL)) {
                BLog l2 = { buf, 1 << 16, 0 };
                home_validate(g, &l2);
                if (shown++ < 3) printf("FAIL: %s seed %d (%s) accepted invalid:\n%s", ARCH[a], s, home_style_name(style), buf);
                st.invalid++;
                failures++;
            }
            /* every fallback level stands on its own: a valid house, never an empty plot */
            for (int lv = 1; lv <= 3 && s % 4 == 0; ++lv) {
                home_build_at(P, n, aff, lv, g2, NULL);
                if (g2->empty || !home_validate(g2, NULL) || g2->level < lv) {
                    BLog l2 = { buf, 1 << 16, 0 };
                    buf[0] = 0;
                    home_build_at(P, n, aff, lv, g2, &l2);
                    if (shown++ < 3) printf("FAIL: %s seed %d (%s) from level %d: %s\n%s", ARCH[a], s, home_style_name(style), lv,
                                            g2->empty ? "no house" : "invalid", buf);
                    st.fallback++;
                    failures++;
                }
            }
            home_build(P, n, aff, g2, NULL);
            if (memcmp(g, g2, sizeof(HGraph)) != 0) {
                if (shown++ < 3) printf("FAIL: %s seed %d (%s) differs when built twice\n", ARCH[a], s, home_style_name(style));
                st.nondet++;
                failures++;
            }
        }
        const int H = st.houses ? st.houses : 1, U = st.units ? st.units : 1;
        printf("%s: %d rows, %d houses; accepted at level 0 %.1f%%, 1 %.1f%%, 2 %.1f%%, the simplest %.2f%%; %d empty, %d invalid, %d not deterministic, %d fallbacks failed\n",
               ARCH[a], st.houses, st.units, 100.0 * st.levels[0] / H, 100.0 * st.levels[1] / H, 100.0 * st.levels[2] / H, 100.0 * st.levels[3] / H,
               st.empty, st.invalid, st.nondet, st.fallback);
        printf("  %.3f ms a row, %.3f ms a house\n", st.ms / H, st.ms / U);
        printf("  roofs: gable %d, hip %d, flat %d; storeys 1 %d, 2 %d, 3 %d, 4 %d\n", st.roofs[HR_GABLE], st.roofs[HR_HIP], st.roofs[HR_FLAT],
               st.storeys[1], st.storeys[2], st.storeys[3], st.storeys[4]);
        printf("  a house: porches");
        for (int k = 0; k < HP_COUNT; ++k) printf(" %s %.2f", home_porch_name(k), (double)st.porch[k] / U);
        printf("\n  a house: bays %.2f (canted %.0f%%, two storeys %.0f%%), garages %.2f, extensions %.2f, outriggers %.2f, chimneys %.2f\n",
               (double)st.bays / U, st.bays ? 100.0 * st.canted / st.bays : 0.0, st.bays ? 100.0 * st.bay2 / st.bays : 0.0,
               (double)st.garages / U, (double)st.extensions / U, (double)st.outriggers / U, (double)st.chimneys / U);
        printf("  gardens: sheds %.2f, cars %.2f, trees' places %.2f a house; front boundary pieces: wall %d, hedge %d, fence %d, railing %d\n",
               (double)st.sheds / U, (double)st.cars / U, (double)st.trees / U, st.bound[HB_WALL], st.bound[HB_HEDGE], st.bound[HB_FENCE], st.bound[HB_RAILING]);
        print_tags("repairs", g_rep, g_nrep, U);
        print_tags("rejects", g_rej, g_nrej, U);
        /* the rules bite */
        {
            int tried[BITE_COUNT] = { 0 }, caught[BITE_COUNT] = { 0 };
            for (int s = 0; s < 400; ++s) {
                const int style = s % HS_COUNT;
                const uint32_t seed = hash_combine(0xB17Eu + (uint32_t)a * 7919u, (uint32_t)s);
                const int n = make_row(a, style, seed, P);
                home_build(P, n, 0.5f, g, NULL);
                if (g->empty) continue;
                for (int k = 0; k < BITE_COUNT; ++k) {
                    *g2 = *g;
                    if (!bite(g2, k)) continue;
                    BLog l = { buf, 1 << 16, 0 };
                    buf[0] = 0;
                    const int ok = home_validate(g2, &l);
                    char key[64];
                    snprintf(key, sizeof(key), "rejected %s:", BITE_TAG[k]);
                    tried[k]++;
                    if (!ok && strstr(buf, key)) caught[k]++;
                    else if (shown++ < 6) printf("FAIL: %s seed %d (%s): breaking \"%s\" was %s\n%s", ARCH[a], s, home_style_name(style), BITE_TAG[k],
                                                 ok ? "accepted" : "rejected under other tags", buf);
                }
            }
            printf("  the rules bite:");
            for (int k = 0; k < BITE_COUNT; ++k) {
                if (tried[k]) printf(" %s %d/%d,", BITE_TAG[k], caught[k], tried[k]);
                if (caught[k] < tried[k]) failures++;
            }
            printf("\n");
        }
        if (st.levels[0] < st.houses / 2) { printf("FAIL: %s: under half the rows accepted at level 0\n", ARCH[a]); failures++; }

        /* the plan sheet: one row of each style */
        if (out) {
            const int cols = 6, rows = (HS_COUNT + cols - 1) / cols;
            Image im = { cols * CELL_W, rows * CELL_H, NULL };
            im.p = (unsigned char *)malloc((size_t)im.w * im.h * 3);
            for (int i = 0; i < im.w * im.h; ++i) { im.p[i * 3] = 28; im.p[i * 3 + 1] = 30; im.p[i * 3 + 2] = 34; }
            for (int style = 0; style < HS_COUNT; ++style) {
                const uint32_t seed = hash_combine(0x40A1Bu + (uint32_t)a * 7919u, (uint32_t)style);
                const int n = make_row(a, style, seed, P);
                home_build(P, n, 0.5f, g, NULL);
                View V = { (style % cols) * CELL_W, (style / cols) * CELL_H, g->nunit ? g->unit[0].depth : 30.0f };
                /* a terrace too long for the cell is drawn to its first units */
                if (!g->empty) draw_house(&im, &V, g);
                char label[64];
                snprintf(label, sizeof(label), "%s %s L%d R%d", home_style_name(style), plan_region_code(home_style_region(style)), g->level, g->repairs);
                text(&im, V.ox + 10, V.oy + 4, label, 0xF0E8D0);
            }
            char path[512];
            snprintf(path, sizeof(path), "%s/home_%s.png", out, ARCH[a]);
            if (stbi_write_png(path, im.w, im.h, 3, im.p, im.w * 3)) printf("  wrote %s\n", path);
            else { printf("FAIL: could not write %s\n", path); failures++; }
            free(im.p);
        }
        /* HM3a: the shells */
        failures += shell_check(a, seeds < 2600 ? seeds : 2600, out, g, P);
        /* HM5: the shells dressed */
        failures += dress_check(a, seeds < 2600 ? seeds : 2600, out, g, P, buf);
    }
    {   /* the kit used, not just built (HM5, after the user asked why so few of its pieces showed): each North American
         * and British style's signature pieces on at least this share of its units. A gable piece's share is bounded by
         * the roofs: inter-war mains are 60% hipped (no gables), so its bargeboards and half-timbering ask less */
        static const struct { const char *style, *module; float min; } WANT[] = {
            { "victorian", "h_win_sash", 0.5f }, { "victorian", "h_hood_mould", 0.8f }, { "victorian", "h_bay_post", 0.5f },
            { "victorian", "h_barge_gothic", 0.3f }, { "victorian", "h_finial", 0.3f }, { "victorian", "h_fanlight", 0.35f },
            { "victorian", "h_hopper", 0.5f }, { "victorian", "h_eaves_bracket", 0.4f }, { "victorian", "h_string_course", 0.5f },
            { "victorian", "h_ridge_crest", 0.2f },
            { "georgian", "h_win_georgian", 0.75f }, { "georgian", "h_keystone", 0.8f }, { "georgian", "h_doorcase", 0.3f },
            { "georgian", "h_doorcase_ped", 0.2f }, { "georgian", "h_string_course", 0.8f }, { "georgian", "h_quoin", 0.15f },
            { "georgian", "h_balustrade_stone", 0.8f },   /* (HM5d1: its sheet's roof balustrade) */
            /* HM5d2: the tenement's (its sheet's panel 1) */
            { "tenement", "h_win_sash", 0.55f }, { "tenement", "h_sill_stone", 0.8f }, { "tenement", "h_string_course", 0.8f },
            { "tenement", "h_plinth", 0.8f }, { "tenement", "h_architrave", 0.35f }, { "tenement", "h_fanlight", 0.55f },
            { "tenement", "h_finial", 0.35f }, { "tenement", "h_hopper", 0.6f }, { "tenement", "h_dormer_gable", 0.3f },
            { "tenement", "h_rail_spear", 0.8f }, { "tenement", "h_gate_iron", 0.8f }, { "tenement", "h_bar_iron", 0.8f },
            { "tenement", "r_lantern", 0.25f },
            { "interwar", "h_win_casement", 0.6f }, { "interwar", "h_barge_scallop", 0.25f }, { "interwar", "h_timber", 0.12f },
            /* (HM5c2: panels 2, 4 and 6 rebuild the inter-war bays, about a quarter of the units' since, so fewer keep the posts) */
            { "interwar", "h_hung_tiles", 0.3f }, { "interwar", "h_bay_post", 0.4f }, { "interwar", "h_soldier", 0.3f },
            { "postwar", "h_lintel_concrete", 0.8f }, { "postwar", "h_win_casement", 0.35f }, { "postwar", "h_canopy_flat", 0.3f },
            { "craftsman", "h_rafter_tail", 0.9f }, { "craftsman", "h_knee_brace", 0.5f },
            { "craftsman", "h_win_grid", 0.75f }, { "craftsman", "h_casing", 0.9f }, { "craftsman", "h_door_craft", 0.6f },
            /* HM5n2a: the craftsman's and the mid-century's own (their sheets' panel 1), at about four fifths of what they place */
            { "craftsman", "h_column_taper", 0.55f }, { "craftsman", "h_purlin_end", 0.5f }, { "craftsman", "h_timber_member", 0.5f },
            { "midcentury", "h_win_wall", 0.6f }, { "midcentury", "h_transom_bar", 0.6f }, { "midcentury", "h_door_flush", 0.6f },
            { "midcentury", "h_win_sliding", 0.5f },
            /* HM5n2b1: the builder's colonial's (its sheet's panel 1; dormers from 2, 4, 6), at about four fifths of what it places */
            { "buildercolonial", "h_win_georgian", 0.7f }, { "buildercolonial", "h_shutter_louvre", 0.45f }, { "buildercolonial", "h_door_6p", 0.8f },
            { "buildercolonial", "h_cornice_dentil", 0.65f }, { "buildercolonial", "h_lantern_iron", 0.4f }, { "buildercolonial", "h_dormer_gable", 0.2f },
            { "buildercolonial", "h_canopy_flat", 0.75f },
            /* HM5n2c: the brownstone's (its sheet's panel 1: the bracketed cornice, hoods, the arched pair under the entrance's hood)
             * and the triple-decker's (panels 1, 5: the stack's boxed columns, balustrades, the stair's newels; the pediment's or the
             * bracketed cornice), at about four fifths of what they place */
            { "rowhouse", "h_cornice_bracket_stone", 0.8f }, { "rowhouse", "h_hood_flat", 0.75f }, { "rowhouse", "h_hood_pediment", 0.2f },
            { "rowhouse", "h_door_arch2", 0.45f }, { "rowhouse", "h_door_hood", 0.35f }, { "rowhouse", "h_fanlight", 0.2f },
            { "rowhouse", "h_plinth", 0.8f },
            { "tripledecker", "h_column_boxed", 0.7f }, { "tripledecker", "h_newel", 0.65f }, { "tripledecker", "h_balustrade", 0.65f },
            { "tripledecker", "h_door_half", 0.8f }, { "tripledecker", "h_win_sash", 0.6f }, { "tripledecker", "h_casing", 0.8f },
            { "tripledecker", "h_cornice_dentil", 0.4f }, { "tripledecker", "h_cornice_head", 0.4f }, { "tripledecker", "h_cornice_bracket", 0.3f },
            { "tripledecker", "h_bay_post", 0.5f },
            /* HM5n2b2: the Spanish's (its sheet's panels 1, 2, 5), at about four fifths of what it places (the lab's units mostly
             * duplexes' halves: their arcades and arched reveals take most of the ground floor's street bays from the rejas) */
            { "spanish", "h_win_casement", 0.65f }, { "spanish", "h_door_studded_round", 0.8f }, { "spanish", "h_lantern_iron", 0.6f },
            { "spanish", "h_tile_ends", 0.8f }, { "spanish", "h_rafter_tail", 0.65f }, { "spanish", "h_pier_cap", 0.45f },
            { "spanish", "h_win_round", 0.18f },   /* (HM5n3b1: 0.22 before a one-storey house's grounded box took the bay farthest from the door, its place, on some) */
             { "spanish", "h_reja", 0.15f }, { "spanish", "h_chimney_spanish", 0.3f },
            { "spanish", "h_waterspout", 0.1f },
            /* HM5e3: each sheet's boundary and its gate */
            { "georgian", "h_rail_spear", 0.7f }, { "rowhouse", "h_rail_spear", 0.7f }, { "rowhouse", "h_bar_iron", 0.4f },
            { "victorian", "h_gate_iron", 0.4f }, { "japan", "r_fence_mesh", 0.6f }, { "linkhouse", "r_fence_steel", 0.7f },
            { "villa:mena", "r_gate_pierced", 0.4f }, { "walled", "r_razor", 0.4f }, { "bungalow", "r_breeze_ring", 0.5f },
            { "block", "r_breeze_diamond", 0.4f }, { "villa:seu", "r_lantern", 0.4f },
            /* HM5b2a: East and South-East Asia's own (the plan's "HM5b2" table), at about four fifths of what they place */
            { "japan", "h_win_sliding", 0.8f }, { "japan", "h_win_sliding_frost", 0.7f }, { "japan", "h_amado", 0.33f },
            { "japan", "h_hisashi", 0.45f }, { "japan", "h_slats", 0.07f },
            { "china", "h_ridge_end", 0.8f }, { "china", "h_eave_tiles", 0.8f }, { "china", "h_knocker", 0.8f }, { "china", "h_couplet", 0.55f },
            { "china", "h_lantern_paper", 0.42f }, { "china", "h_cage", 0.62f }, { "china", "h_drum_stone", 0.42f }, { "china", "h_lattice", 0.12f },
            { "korea", "h_mailbox", 0.4f }, { "korea", "h_hazard", 0.3f }, { "korea", "h_lattice_kr", 0.06f }, { "korea", "h_ridge_end_kr", 0.06f },
            { "shophouse", "h_pilaster", 0.9f }, { "shophouse", "h_column", 0.54f }, { "shophouse", "h_win_louvre", 0.44f },
            { "shophouse", "h_vent_panel", 0.44f }, { "shophouse", "h_crest", 0.37f }, { "shophouse", "h_door_transom", 0.9f },
            { "shophouse", "h_pintu_pagar", 0.26f }, { "shophouse", "h_lantern_paper", 0.37f },
            { "linkhouse", "h_win_hood", 0.65f }, { "linkhouse", "h_carport", 0.36f }, { "linkhouse", "h_gable_vent", 0.16f },
            { "linkhouse", "h_win_grid", 0.8f },
            /* HM5b2b: South Asia's, the Middle East's and Africa's own */
            { "rcc", "h_grille_orn", 0.45f }, { "rcc", "h_awning_tin", 0.15f }, { "rcc", "h_balustrade_pc", 0.25f }, { "rcc", "h_win_casement", 0.7f },
            { "bungalow", "h_column", 0.55f }, { "bungalow", "h_frieze", 0.33f }, { "bungalow", "h_balustrade_pc", 0.35f },
            { "bungalow", "h_grille_orn", 0.5f }, { "bungalow", "h_deco_roundel", 0.18f },
            { "villa:mena", "h_door_studded_arch", 0.9f }, { "villa:mena", "h_arch_surround", 0.4f }, { "villa:mena", "h_mashrabiya", 0.1f },
            { "villa:mena", "h_girih", 0.3f }, { "villa:mena", "h_wind_tower", 0.1f }, { "villa:mena", "h_waterspout", 0.45f },
            { "villa:mena", "h_grille_orn", 0.5f },
            { "courtyard", "h_door_studded_arch", 0.9f }, { "courtyard", "h_grille_lattice", 0.8f }, { "courtyard", "h_waterspout", 0.55f },
            { "courtyard", "h_arch_surround", 0.4f }, { "courtyard", "h_mashrabiya", 0.1f },
            { "block", "h_win_jalousie", 0.8f }, { "block", "h_door_security", 0.4f },
            { "walled", "h_cctv", 0.35f }, { "walled", "h_column", 0.7f }, { "walled", "h_balustrade_pc", 0.35f },
            { "walled", "h_win_jalousie", 0.5f }, { "walled", "h_door_security", 0.4f },
            /* HM5b2c: Southern Europe's and Latin America's own */
            { "villa:seu", "h_architrave", 0.45f }, { "villa:seu", "h_cornice_head", 0.45f }, { "villa:seu", "h_door_studded_round", 0.3f },
            { "villa:seu", "h_arch_stone", 0.25f }, { "villa:seu", "h_pergola", 0.08f },
            { "villa:seu", "h_rafter_tail", 0.5f }, { "villa:seu", "h_shutter_louvre", 0.35f },
            { "townhouse", "h_door_transom", 0.8f }, { "townhouse", "h_architrave", 0.6f }, { "townhouse", "h_cornice_head", 0.6f },
            { "townhouse", "h_blind", 0.4f },
            { "selfbuilt", "h_frame_strip", 0.55f }, { "selfbuilt", "h_awning", 0.15f }, { "selfbuilt", "h_door_security", 0.4f },
            { "colonial", "h_corbel_carved", 0.8f }, { "colonial", "h_reja", 0.45f }, { "colonial", "h_win_crest", 0.3f },
            { "colonial", "h_door_studded_round", 0.4f }, { "colonial", "h_arch_stone", 0.35f }, { "colonial", "h_door_transom", 0.2f },
            { "colonial", "h_baluster_timber", 0.18f }, { "colonial", "h_bracket_timber", 0.17f },
            /* HM6c1: the houses' own, at about four fifths of what they place: condensers where it is hot (North America's on
             * pads, its share of the 0.6 a house), dishes where they are the television, a number by nearly every door */
            { "japan", "r_aircon", 0.75f }, { "china", "r_aircon", 0.75f }, { "shophouse", "r_aircon", 0.75f },
            { "rcc", "r_aircon", 0.75f }, { "courtyard", "r_aircon", 0.8f }, { "villa:mena", "r_aircon", 0.8f },
            { "craftsman", "r_aircon", 0.4f }, { "townhouse", "r_aircon", 0.45f }, { "craftsman", "r_ac_pad", 0.4f },
            { "courtyard", "r_dish", 0.55f }, { "villa:mena", "r_dish", 0.55f }, { "rcc", "r_dish", 0.28f }, { "georgian", "r_dish", 0.25f },
            { "victorian", "r_number", 0.7f }, { "georgian", "r_number", 0.75f }, { "japan", "r_number", 0.75f },
            { "korea", "r_number", 0.75f }, { "shophouse", "r_number", 0.65f }, { "rcc", "r_number", 0.7f },
            { "craftsman", "r_number", 0.8f }, { "tenement", "r_number", 0.8f }, { "villa:mena", "r_number", 0.8f },
        };
        int short_ = 0;
        for (size_t k = 0; k < sizeof(WANT) / sizeof(WANT[0]); ++k) {
            const int st = home_style_find(-1, WANT[k].style);
            int m = -1;
            for (int j = 0; j < PMK_COUNT; ++j) if (pm_module_is_house(j) && strcmp(pm_module(j)->name, WANT[k].module) == 0) m = j;
            if (st < 0 || m < 0) { printf("FAIL: the coverage table names %s %s, which don't exist\n", WANT[k].style, WANT[k].module); failures++; continue; }
            if (g_covUnits[st] < 200) continue;   /* too few rows to judge */
            const double share = (double)g_cov[st][m] / g_covUnits[st];
            if (share < WANT[k].min) {
                printf("FAIL: %s: %s on %.0f%% of its units (wanted %.0f%%)\n", WANT[k].style, WANT[k].module + 2, 100.0 * share, 100.0 * WANT[k].min);
                short_++;
                failures++;
            }
        }
        printf("the kit's coverage: %d of %d signature pieces short\n", short_, (int)(sizeof(WANT) / sizeof(WANT[0])));
        /* HM5n2b1: a sheet's panel 1 pieces only a detached house has room for (its portico, garage, front gable), its detached
         * houses' shares */
        static const struct { const char *style, *module; float min; } WANTD[] = {
            { "buildercolonial", "h_column", 0.5f }, { "buildercolonial", "h_cornice_head", 0.5f }, { "buildercolonial", "h_sidelight", 0.15f },
            { "buildercolonial", "h_gable_vent", 0.2f }, { "buildercolonial", "h_lantern_iron", 0.4f },
            /* HM5n2b2: the Spanish's bell (its bell gable's and its bell tower's) and its rejas */
            { "spanish", "h_bell", 0.22f }, { "spanish", "h_reja", 0.28f }, { "spanish", "h_pier_cap", 0.5f },
        };
        int shortD = 0;
        for (size_t k = 0; k < sizeof(WANTD) / sizeof(WANTD[0]); ++k) {
            const int st = home_style_find(-1, WANTD[k].style);
            int m = -1;
            for (int j = 0; j < PMK_COUNT; ++j) if (pm_module_is_house(j) && strcmp(pm_module(j)->name, WANTD[k].module) == 0) m = j;
            if (st < 0 || m < 0) { printf("FAIL: the detached coverage table names %s %s, which don't exist\n", WANTD[k].style, WANTD[k].module); failures++; continue; }
            if (g_covUnitsD[st] < 100) continue;
            const double share = (double)g_covD[st][m] / g_covUnitsD[st];
            if (share < WANTD[k].min) {
                printf("FAIL: %s's detached houses: %s on %.0f%% (wanted %.0f%%)\n", WANTD[k].style, WANTD[k].module + 2, 100.0 * share, 100.0 * WANTD[k].min);
                shortD++;
                failures++;
            }
        }
        printf("the kit's coverage on detached houses: %d of %d short\n", shortD, (int)(sizeof(WANTD) / sizeof(WANTD[0])));
        /* HM6c2: the bins by style: the share of units with each kind put out */
        printf("the bins by style (HM6c2): units with a wheelie bin, a dustbin, a sack, a basket\n");
        for (int st = 0; st < HS_COUNT; ++st) {
            if (g_covUnits[st] < 50) continue;
            const double n = (double)g_covUnits[st];
            printf("  %-16s %5.2f %5.2f %5.2f %5.2f\n", home_style_name(st), g_cov[st][PMK_R_WHEELIE] / n, g_cov[st][PMK_R_DUSTBIN] / n,
                   g_cov[st][PMK_R_SACK] / n, g_cov[st][PMK_R_BASKET] / n);
        }
    }
    {   /* HM5b2: the British pieces a region's sheet never shows (the first drafts' leftovers), on none of its units */
        static const char *const BRIT[] = { "h_canopy_gable", "h_fanlight", "h_doorcase", "h_doorcase_ped", "h_hood_mould", "h_barge_gothic",
                                            "h_win_sash", "h_win_georgian", "h_door_6p", "h_post_turned", "h_spandrel" };
        static const struct { const char *style; const char *more[10]; int own; } FORBID[] = {
            /* HM5d2: the tenement's ashlar takes no quoins, its bays no timber posts or aprons; no bargeboards, half-timbering,
             * hung tiles, shutters or gabled canopies (own: the British pieces are its own) */
            { "tenement",   { "h_quoin", "h_barge_gothic", "h_barge_scallop", "h_timber", "h_hung_tiles", "h_canopy_gable",
                              "h_bay_post", "h_bay_apron", "h_shutter_louvre", "h_shutter_panel" }, 1 },
            { "japan",     { "h_canopy_flat", "h_win_casement", "h_win_upvc", "h_win_grid", "h_door_4p", "h_string_course", "h_quoin" } },
            { "china",     { "h_barge_scallop", "h_win_upvc", "h_quoin" } },
            { "korea",     { "h_quoin" } },
            { "shophouse", { "h_canopy_flat", "h_door_4p" } },
            { "linkhouse", { "h_canopy_flat" } },
            /* HM5b2b (the cast hoods and tin awnings took the British canopies; precast for the turned balustrade; round columns
             * for square posts where the sheet shows them; no lintels or shutters the sheets never show) */
            { "rcc",        { "h_canopy_flat", "h_balustrade", "h_post_square", "h_lintel_stone" } },
            { "bungalow",   { "h_canopy_flat", "h_balustrade", "h_post_square" } },
            { "villa:mena", { "h_canopy_flat", "h_shutter_panel", "h_shutter_louvre", "h_door_4p" } },
            { "courtyard",  { "h_canopy_flat", "h_door_4p", "h_win_upvc" } },
            { "block",      { "h_canopy_flat", "h_balustrade", "h_win_upvc" } },
            { "walled",     { "h_canopy_flat", "h_balustrade", "h_post_square", "h_win_upvc" } },
            /* HM5b2c (transom doors and the kit's studded leaves for the British panelled ones; louvred shutters alone; no string
             * course on the villa; the colonial's corbels for rafter tails) */
            { "villa:seu",  { "h_door_4p", "h_door_half", "h_shutter_panel", "h_string_course" } },
            { "townhouse",  { "h_door_4p", "h_door_half" } },
            { "selfbuilt",  { "h_door_4p", "h_door_half", "h_canopy_flat" } },
            { "colonial",   { "h_door_4p", "h_door_half", "h_shutter_panel", "h_rafter_tail" } },
            /* HM5n2a: the craftsman's columns on their piers for HM5's slim posts and balustrade, no bays; the mid-century's flush
             * door, no shutters, sills or bays */
            { "craftsman",  { "h_post_craft", "h_post_square", "h_balustrade", "h_bay_post", "h_quoin", "h_shutter_panel" } },
            { "midcentury", { "h_door_4p", "h_door_half", "h_shutter_panel", "h_shutter_louvre", "h_sill_timber", "h_bay_post" } },
            /* HM5n2b1: the colonial's round columns, flat hoods, louvred shutters and sashes; no bays, bargeboards or quoins (own: its
             * six-panel doors and 6/6 sashes are British too) */
            { "buildercolonial", { "h_canopy_gable", "h_bay_post", "h_shutter_panel", "h_post_turned", "h_post_square", "h_spandrel",
                                   "h_barge_gothic", "h_barge_scallop", "h_quoin", "h_win_casement" }, 1 },
            /* HM5n2c: the brownstone's hoods and bracketed cornice for HM5's brackets, no quoins; the triple-decker's boxed columns for
             * turned posts, no spandrels, gabled canopies or shutters (own: their sashes and doors are British too) */
            { "rowhouse",   { "h_eaves_bracket", "h_quoin", "h_canopy_gable", "h_hood_mould" }, 1 },
            { "tripledecker", { "h_canopy_gable", "h_post_turned", "h_spandrel", "h_quoin", "h_shutter_louvre", "h_shutter_panel",
                                "h_eaves_bracket" }, 1 },
            /* HM5n2b2: the Spanish's arched doors in the kit's studded leaves, casements without sills, no gutters, no canopies or posts
             * (its arcades' piers are the shell's) */
            { "spanish",    { "h_door_4p", "h_door_half", "h_sill_stone", "h_sill_timber", "h_sill_concrete", "h_post_square",
                              "h_shutter_panel", "h_gutter_half", "h_canopy_flat", "h_bay_post" } },
        };
        int left = 0;
        for (size_t k = 0; k < sizeof(FORBID) / sizeof(FORBID[0]); ++k) {
            const int st = home_style_find(-1, FORBID[k].style);
            if (st < 0 || g_covUnits[st] < 200) continue;
            for (int j = 0; j < (int)(sizeof(BRIT) / sizeof(BRIT[0])) + 10; ++j) {
                if (FORBID[k].own && j < (int)(sizeof(BRIT) / sizeof(BRIT[0]))) continue;
                const char *name = j < (int)(sizeof(BRIT) / sizeof(BRIT[0])) ? BRIT[j] : FORBID[k].more[j - (int)(sizeof(BRIT) / sizeof(BRIT[0]))];
                if (!name) continue;
                int m = -1;
                for (int i = 0; i < PMK_COUNT; ++i) if (pm_module_is_house(i) && strcmp(pm_module(i)->name, name) == 0) m = i;
                if (m < 0) { printf("FAIL: the leftovers' table names %s, which doesn't exist\n", name); failures++; continue; }
                if (g_cov[st][m]) {
                    printf("FAIL: %s places %s (on %.1f%% of its units), which its sheet never shows\n", FORBID[k].style, name + 2,
                           100.0 * g_cov[st][m] / g_covUnits[st]);
                    left++;
                    failures++;
                }
            }
        }
        printf("the leftovers: %d British pieces on styles whose sheets never show them\n", left);
    }
    failures += body_check();
    failures += balc_check();
    failures += bound_check();
    failures += ins_check();
    failures += yard_check();
    failures += back_check();   /* HM7b1b */
    failures += fin_check();
    if (g_coverage) {
        printf("\nthe kit's coverage by style: the share of a style's units with at least one of each module (over every archetype)\n");
        for (int st = 0; st < HS_COUNT; ++st) {
            if (!g_covUnits[st]) continue;
            printf("%-12s %6ld units:", home_style_name(st), g_covUnits[st]);
            for (int m = 0; m < PMK_COUNT; ++m)
                if (pm_module_is_house(m) && g_cov[st][m]) printf(" %s %.2f", pm_module(m)->name + 2, (double)g_cov[st][m] / g_covUnits[st]);
            printf("\n");
        }
        printf("\nthe houses' lights (HM6a): the share of a style's units with a lamp by the door, and with any light\n");
        for (int st = 0; st < HS_COUNT; ++st)
            if (g_covUnits[st]) printf("%-12s door %.2f any %.2f\n", home_style_name(st), (double)g_lampDoor[st] / g_covUnits[st], (double)g_lampAny[st] / g_covUnits[st]);
        printf("\n...and on detached houses alone (North America's)\n");
        for (int st = 0; st < HS_COUNT; ++st) {
            if (!g_covUnitsD[st] || home_style_region(st) != PLAN_REGION_NA) continue;
            printf("%-12s %6ld detached:", home_style_name(st), g_covUnitsD[st]);
            for (int m = 0; m < PMK_COUNT; ++m)
                if (pm_module_is_house(m) && g_covD[st][m]) printf(" %s %.2f", pm_module(m)->name + 2, (double)g_covD[st][m] / g_covUnitsD[st]);
            printf("\n");
        }
    }
    free(g); free(g2); free(buf);
    if (failures) { printf("%d failure(s)\n", failures); return 1; }
    printf("ok\n");
    return 0;
}
