#include "home_shell_internal.h"
#include "noodle_bar.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

#define PI_D 3.14159265358979323846

/* ===========================================================================
 * Houses' shells (residential roadmap HM3a): see home_shell.h.
 *
 *   finishes   each style's walls, roofs, trim and glazing, and a unit's picks
 *   solids     convex polyhedra as half-spaces (n.p <= d), a face on each plane
 *   clipping   a face less the solids it meets, an opening's faces inside its host
 *   the house  the volumes' bodies and roof slabs, parapets, upstands, stacks,
 *              porches' floors and posts, steps, and the openings
 * ========================================================================= */

/* ---------------------------------------------------------------------------
 * Finishes (house_surf.h; the palettes' colours are shaders/city/house.glsl's)
 *
 *   brick    0 red, 1 dark red-brown, 2 orange-red, 3 buff stock, 4 brown, 5 blue-black, 6 grey, 7 cream
 *   render   0 white, 1 cream, 2 magnolia, 3 pale grey, 4 stone grey, 5 sand, 6 ochre, 7 terracotta, 8 peach,
 *            9 pink, a pale blue, b pale green, c yellow, d turquoise, e lilac, f pebbledash
 *   siding   0 white, 1 cream, 2 pale yellow, 3 sage, 4 slate blue, 5 grey, 6 dark grey, 7 barn red,
 *            8 light blue, 9 tan, a dark green, b brown
 *   stone    0 limestone, 1 sandstone, 2 brownstone, 3 red sandstone (HM5d2, the tenements'; granite until then, unused)
 *   block    0 bare grey, 1 dark grey, 2 whitewash, 3 pale pink, 4 pale blue, 5 sand
 *   trim     0 white, 1 cream, 2 black, 3 dark green, 4 grey, 5 brown, 6 navy, 7 red
 *   tile     the set (HWT_*), and beside it the render's entry << 3 (a tiled front's margins)
 *   clay     0 orange, 1 red-orange, 2 pale, 3 dark
 *   timber   0 charred black, 1 deep char, 2 brushed, 3 weathered grey
 * ------------------------------------------------------------------------- */

#define NROOFP 7   /* the pitched coverings: HRM_CLAY .. HRM_GLAZED */
static const uint8_t ROOF_COLOURS[HRM_COUNT] = { 4, 3, 4, 6, 6, 3, 3, 2, 2 };

typedef struct FinishDef {
    float       wall[HW_COUNT];
    const char *col[HW_COUNT];    /* each finish's colours, palette entries as hex digits (a repeat weighs) */
    float       roof[NROOFP];
    const char *trim;
    uint8_t     glazing, step;
    float       winW, winH;       /* a window's usual size (m) */
} FinishDef;

static const FinishDef FIN[HS_COUNT] = {
    /* (HM5n2a: the craftsman's cedar shingles (0.6) or lap siding over its rubble basement, its stone steps) */
    [HS_CRAFTSMAN]    = { { [HW_SIDING] = 0.4f, [HW_SHINGLE] = 0.6f }, { [HW_SIDING] = "34ab9017", [HW_RUBBLE] = "0012", [HW_SHINGLE] = "000112345" },
                          { [HRM_SHINGLE] = 0.8f, [HRM_METAL] = 0.1f, [HRM_CLAY] = 0.1f }, "0153", HG_GRID, HST_STONE, 1.0f, 1.4f },
    /* (HM5n2b2: the Spanish's rough stucco in white, cream, sand, ochre and pale pink under barrel tile; dark timber and iron
     * trim; casements a metre wide, tiled steps) */
    [HS_SPANISH]      = { { 0, 1, 0, 0, 0 }, { "", "0011569", "", "", "" }, { [HRM_BARREL] = 1.0f }, "5552", HG_CASEMENT, HST_TILE, 1.0f, 1.4f },
    /* (HM5n2a: the mid-century's Roman brick in tans and browns, render, boards) */
    [HS_MIDCENTURY]   = { { 0.40f, 0.30f, 0.30f, 0, 0 }, { "34713", "0123f5", "05961b", "", "", "", "", "", "", "0123" }, { [HRM_SHINGLE] = 0.6f, [HRM_CONCRETE] = 0.25f, [HRM_METAL] = 0.15f }, "015", HG_PLAIN, HST_CONCRETE, 1.5f, 1.1f },
    /* (HM5n2b1: the colonial's red brick (0.45: panel 1) or lap siding in greys, tans and creams (panels 2-6); white trim;
     * 6/6 sashes a metre wide) */
    [HS_BUILDERCOLONIAL] = { { [HW_BRICK] = 0.45f, [HW_SIDING] = 0.55f }, { [HW_BRICK] = "00140", [HW_SIDING] = "5591195" }, { [HRM_SHINGLE] = 0.8f, [HRM_CONCRETE] = 0.2f }, "0001", HG_GEORGIAN, HST_CONCRETE, 1.0f, 1.5f },
    /* (HM5n2c: the brownstone's brown sandstone ashlar on three rows in four (its sheet's panel 1), red-brown brick on the rest;
     * its cornices and frames painted dark brown mostly, black on the rest) */
    [HS_ROWHOUSE]     = { { [HW_BRICK] = 0.25f, [HW_STONE] = 0.75f }, { [HW_BRICK] = "114", [HW_STONE] = "2" }, { [HRM_SLATE] = 0.6f, [HRM_SHINGLE] = 0.4f }, "55255", HG_SASH, HST_STONE, 0.95f, 1.7f },
    /* (HM5n2c: the triple-decker's cedar shingles, silvered and grey on most (0.6: its sheet's panels 1, 5), or clapboard in
     * whites, creams, greys and slate blue; white or cream trim) */
    [HS_TRIPLEDECKER] = { { [HW_SIDING] = 0.4f, [HW_SHINGLE] = 0.6f }, { [HW_SIDING] = "0145559", [HW_RUBBLE] = "0112", [HW_SHINGLE] = "1115502" },
                          { [HRM_SHINGLE] = 1.0f }, "001", HG_SASH, HST_TIMBER, 0.9f, 1.5f },
    [HS_VICTORIAN]    = { { 0.75f, 0.25f, 0, 0, 0 }, { "01342", "013", "", "", "" }, { [HRM_SLATE] = 0.65f, [HRM_CONCRETE] = 0.25f, [HRM_CLAY] = 0.1f }, "00011", HG_SASH, HST_STONE, 0.95f, 1.6f },
    [HS_GEORGIAN]     = { { 0.60f, 0.40f, 0, 0, 0 }, { "1403", "012", "", "", "" }, { [HRM_SLATE] = 0.8f, [HRM_CONCRETE] = 0.2f }, "0001", HG_GEORGIAN, HST_STONE, 0.95f, 1.6f },
    [HS_INTERWAR]     = { { 0.45f, 0.55f, 0, 0, 0 }, { "024", "012f3", "", "", "" }, { [HRM_CLAY] = 0.8f, [HRM_CONCRETE] = 0.2f }, "031", HG_CASEMENT, HST_CONCRETE, 1.5f, 1.2f },
    [HS_POSTWAR]      = { { 0.70f, 0.30f, 0, 0, 0 }, { "0432", "01f3", "", "", "" }, { [HRM_CONCRETE] = 0.8f, [HRM_CLAY] = 0.2f }, "045", HG_CASEMENT, HST_CONCRETE, 1.4f, 1.2f },
    [HS_MODERN]       = { { 0.50f, 0.30f, 0.20f, 0, 0 }, { "3074", "034", "6b59", "", "" }, { [HRM_CONCRETE] = 0.7f, [HRM_SLATE] = 0.3f }, "240", HG_PLAIN, HST_CONCRETE, 1.6f, 1.3f },
    [HS_SEU_VILLA]    = { { 0, 0.85f, 0, 0.15f, 0 }, { "", "1567802", "", "01", "" }, { [HRM_CLAY] = 1.0f }, "0351", HG_CASEMENT, HST_STONE, 1.0f, 1.3f },
    [HS_TOWNHOUSE]    = { { 0, 0.85f, 0, 0.15f, 0 }, { "", "56789abc1", "", "01", "" }, { [HRM_CLAY] = 1.0f }, "0365", HG_CASEMENT, HST_STONE, 0.9f, 1.6f },
    [HS_JAPAN]        = { { 0, 0.30f, 0.70f, 0, 0 }, { "", "0342", "01596", "", "" }, { [HRM_GLAZED] = 0.6f, [HRM_METAL] = 0.2f, [HRM_SLATE] = 0.2f }, "240", HG_GRID, HST_CONCRETE, 1.6f, 1.0f },
    [HS_CHINA]        = { { 0.55f, 0.45f, 0, 0, 0 }, { "667", "034", "", "", "" }, { [HRM_GLAZED] = 0.7f, [HRM_CLAY] = 0.3f }, "247", HG_GRID, HST_STONE, 1.2f, 1.3f },
    [HS_KOREA]        = { { 0.60f, 0.40f, 0, 0, 0 }, { "0142", "031", "", "", "" }, { [HRM_GLAZED] = 0.4f, [HRM_METAL] = 0.3f, [HRM_CLAY] = 0.3f }, "04", HG_PLAIN, HST_CONCRETE, 1.4f, 1.2f },
    [HS_SHOPHOUSE]    = { { 0, 1, 0, 0, 0 }, { "", "1289abcd6", "", "", "" }, { [HRM_CLAY] = 1.0f }, "0001", HG_CASEMENT, HST_TILE, 1.0f, 1.6f },
    [HS_LINKHOUSE]    = { { 0, 1, 0, 0, 0 }, { "", "013abc", "", "", "" }, { [HRM_CONCRETE] = 0.6f, [HRM_CLAY] = 0.4f }, "04", HG_CASEMENT, HST_CONCRETE, 1.4f, 1.3f },
    [HS_RCC]          = { { 0, 0.80f, 0, 0, 0.20f }, { "", "9abcde605", "", "", "01" }, { [HRM_METAL] = 0.5f, [HRM_CLAY] = 0.5f }, "0367", HG_PLAIN, HST_CONCRETE, 1.2f, 1.3f },
    [HS_BUNGALOW]     = { { 0.20f, 0.80f, 0, 0, 0 }, { "02", "015bca", "", "", "" }, { [HRM_CLAY] = 0.6f, [HRM_CONCRETE] = 0.4f }, "03", HG_CASEMENT, HST_TILE, 1.2f, 1.3f },
    [HS_MENA_VILLA]   = { { 0, 0.85f, 0, 0.15f, 0 }, { "", "01523", "", "01", "" }, { [HRM_CLAY] = 1.0f }, "150", HG_PLAIN, HST_STONE, 1.1f, 1.3f },
    [HS_COURTYARD]    = { { 0, 0.70f, 0, 0, 0.30f }, { "", "561f", "", "", "05" }, { [HRM_CLAY] = 1.0f }, "51", HG_PLAIN, HST_STONE, 0.6f, 0.8f },
    [HS_BLOCK]        = { { 0, 0.50f, 0, 0, 0.50f }, { "", "015bcda", "", "", "012345" }, { [HRM_METAL] = 0.85f, [HRM_CONCRETE] = 0.15f }, "0367", HG_PLAIN, HST_CONCRETE, 1.0f, 1.2f },
    [HS_WALLED]       = { { 0, 0.70f, 0, 0, 0.30f }, { "", "015ca", "", "", "02" }, { [HRM_METAL] = 0.5f, [HRM_CONCRETE] = 0.3f, [HRM_CLAY] = 0.2f }, "03", HG_PLAIN, HST_CONCRETE, 1.1f, 1.2f },
    [HS_SELFBUILT]    = { { 0, 0.35f, 0, 0, 0.15f, 0, 0, 0.50f }, { "", "9abcde60", "", "", "01", "", "", "00123" }, { [HRM_METAL] = 0.5f, [HRM_CLAY] = 0.5f }, "037", HG_PLAIN, HST_CONCRETE, 1.0f, 1.2f },
    [HS_COLONIAL]     = { { 0, 1, 0, 0, 0 }, { "", "c9ad6807", "", "", "" }, { [HRM_CLAY] = 1.0f }, "015", HG_CASEMENT, HST_STONE, 1.0f, 1.8f },
    /* HM5d2: red sandstone on three rows in five, blond on the rest (their sheet's panel 1); slate; tall sashes */
    [HS_TENEMENT]     = { { 0, 0, 0, 1.0f, 0 }, { "", "", "", "13313", "" }, { [HRM_SLATE] = 0.9f, [HRM_CONCRETE] = 0.1f }, "00012", HG_SASH, HST_STONE, 1.05f, 1.95f },
};

static int hexval(char c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : 0; }
static int pick_hex(const char *s, uint32_t h) {
    const size_t n = s ? strlen(s) : 0;
    return n ? hexval(s[h % (uint32_t)n]) : 0;
}
static int pick_w(const float *w, int n, uint32_t h) {
    float sum = 0.0f;
    for (int i = 0; i < n; ++i) sum += w[i];
    if (sum <= 0.0f) return 0;
    float x = hash_float(h) * sum;
    for (int i = 0; i < n; ++i) {
        if (x < w[i]) return i;
        x -= w[i];
    }
    return n - 1;
}

/* HM5b2d: the finishes the sheets show over the walls (docs/residential-target.md "Finishes (HM5b2d)"): a unit's lower
 * zone, a street face of its own, its render's spalling; the owner's (own), over the row's walls. */
static void finish_zones(const HGraph *g, int unit, uint32_t own, HFinish *f) {
    f->zoneFin = f->frontFin = 255; f->zoneCol = f->frontCol = 0; f->zoneFront = 0; f->spall = 0; f->under = 0;
    f->zoneTop = 0.0f;
    if (home_hanok(g)) return;
    const uint32_t z = hash_combine(own, 0x20E5u);
    const float r0 = hash_float(hash_combine(z, 1u)), r1 = hash_float(hash_combine(z, 2u)), r2 = hash_float(hash_combine(z, 3u));
    const float aff = g->affluence;
    const int up = home_upkeep(g, unit);
    int zf = -1, zc = 0, front = 0;
    float lo = 0.0f, hi = 0.0f;
    switch (g->style) {
    case HS_TOWNHOUSE:   /* azulejo: a whole street face (panel 2), or a dado (panels 4, 6) */
        if (f->wall != HW_RENDER) break;
        if (r0 < 0.3f) {
            f->frontFin = HW_TILE;
            f->frontCol = (uint8_t)((r1 < 0.65f ? HWT_AZULEJO_A : HWT_AZULEJO_B) | (f->wallCol & 15u) << 3);
        } else if (r0 < 0.55f) { zf = HW_TILE; zc = r1 < 0.6f ? HWT_AZULEJO_A : HWT_AZULEJO_B; lo = 0.9f; hi = 1.3f; front = 1; }
        break;
    case HS_SHOPHOUSE:   /* Peranakan majolica under the five-foot way's front (panel 1): the richer rows the more */
        if (r0 < 0.45f + 0.35f * aff) { zf = HW_TILE; zc = r1 < 0.5f ? HWT_PERANAKAN_A : HWT_PERANAKAN_B; lo = 1.0f; hi = 1.3f; front = 1; }
        break;
    case HS_MENA_VILLA: case HS_COURTYARD:   /* zellige by the door */
        if (r0 < 0.3f) { zf = HW_TILE; zc = r1 < 0.6f ? HWT_ZELLIGE_A : HWT_ZELLIGE_B; lo = 1.0f; hi = 1.4f; front = 1; }
        break;
    case HS_JAPAN:       /* charred timber (panels 1, 4): the whole house, or its upper storeys over a rendered ground storey */
        if (r0 < 0.3f) {
            const uint8_t was = f->wall, wasCol = f->wallCol;
            f->wall = HW_TIMBER; f->wallCol = (uint8_t)pick_hex("00112", hash_combine(z, 4u));
            f->stack = HW_RENDER; f->stackCol = 3;
            if (r1 >= 0.4f) {
                f->zoneFin = HW_RENDER;
                f->zoneCol = was == HW_RENDER ? wasCol : (uint8_t)pick_hex("034", hash_combine(z, 5u));
                f->zoneTop = g->plinth + g->storeyH;   /* the first floor's level */
            }
        }
        break;
    case HS_COLONIAL:    /* a painted plinth band (panels 1, 5), ragged where the render spalls */
        if (r0 < 0.8f) { zf = HW_RENDER; zc = pick_hex("77774b", hash_combine(z, 6u)); lo = 0.7f; hi = 1.1f; }
        f->spall = (uint8_t)(up == HK_KEPT ? 1 + (r1 < 0.5f) : up == HK_TIRED ? 3 + (int)(r1 * 2.0f) : 5 + (int)(r1 * 2.99f));
        break;
    case HS_SELFBUILT:   /* render over the clay block, half finished or falling off it (panel 1); plinths on some */
        if (f->wall == HW_CLAY && hash_float(hash_combine(z, 7u)) < 0.3f) {   /* an owner who rendered theirs, the row bare */
            f->wall = HW_RENDER; f->wallCol = (uint8_t)pick_hex("9abcde6", hash_combine(z, 8u));
            f->stack = HW_RENDER; f->stackCol = f->wallCol;
        }
        if (f->wall == HW_RENDER) {
            f->under = 1;
            f->spall = (uint8_t)(up == HK_KEPT ? 2 + (r1 < 0.5f) : up == HK_TIRED ? 4 + (int)(r1 * 2.0f) : 6 + (r1 < 0.5f));
            if (r0 < 0.3f) { zf = HW_RENDER; zc = pick_hex("74b4", hash_combine(z, 6u)); lo = 0.6f; hi = 1.0f; }
        }
        break;
    case HS_BLOCK:       /* a painted plinth against the splash */
        if (r0 < 0.5f) { zf = HW_RENDER; zc = pick_hex("4477d", hash_combine(z, 6u)); lo = 0.5f; hi = 0.9f; }
        break;
    case HS_RCC:
        if (r0 < 0.4f) { zf = HW_RENDER; zc = pick_hex("447be", hash_combine(z, 6u)); lo = 0.5f; hi = 0.9f; }
        break;
    /* HM5n2a, North America: the craftsman's raised basement in rubble (its sheet's panels 1-6), on some up to the sills
     * (4-6), its side stack the same stone; the mid-century's chimney mass in rubble or brick (1, 3) */
    case HS_CRAFTSMAN:
        zf = HW_RUBBLE; zc = pick_hex(FIN[HS_CRAFTSMAN].col[HW_RUBBLE], hash_combine(hash_combine(g->seed, 0x20E6u), 1u));
        if (r0 < 0.65f) { lo = -0.02f; hi = 0.0f; } else { lo = 0.75f; hi = 0.9f; }
        f->stack = HW_RUBBLE; f->stackCol = (uint8_t)zc;
        break;
    /* HM5n2c: the triple-decker's raised basement (its sheet's panels 1, 5): rubble to the floor on most, else parged concrete */
    case HS_TRIPLEDECKER:
        if (r0 < 0.6f) { zf = HW_RUBBLE; zc = pick_hex(FIN[HS_TRIPLEDECKER].col[HW_RUBBLE], hash_combine(z, 9u)); }
        else { zf = HW_RENDER; zc = 4; }
        lo = -0.02f; hi = 0.0f;
        break;
    case HS_MIDCENTURY:
        if (r0 < 0.5f) { f->stack = HW_RUBBLE; f->stackCol = (uint8_t)pick_hex(FIN[HS_MIDCENTURY].col[HW_RUBBLE], hash_combine(z, 9u)); }
        break;
    /* HM5n2b2: the Spanish's stucco stacks, its walls' (its sheet's panel 6), and the stucco worn by upkeep, lightly */
    case HS_SPANISH:
        f->stack = HW_RENDER; f->stackCol = f->wallCol;
        f->spall = (uint8_t)(up == HK_KEPT ? (r1 < 0.4f) : up == HK_TIRED ? 2 + (r1 < 0.5f) : 3 + (int)(r1 * 2.0f));
        break;
    default: break;
    }
    if (zf >= 0) {
        /* a band the colour of the wall it is painted on is no band */
        if (zf == HW_RENDER && f->wall == HW_RENDER && zc == (f->wallCol & 15)) zc = zc == 4 ? 7 : 4;
        f->zoneFin = (uint8_t)zf; f->zoneCol = (uint8_t)zc; f->zoneFront = (uint8_t)front;
        f->zoneTop = g->plinth + lo + (hi - lo) * r2;
    }
}

void home_finish(const HGraph *g, int unit, HFinish *f) {
    if (home_lockup(g)) { home_lockup_finish(g, unit, f); return; }   /* HM7b3 */
    if (home_block(g)) { home_block_finish(g, unit, f); return; }     /* HM8a */
    const FinishDef *D = &FIN[g->style < HS_COUNT ? g->style : HS_BUILDERCOLONIAL];
    const uint32_t row = hash_combine(g->seed, 0xF1A1u);
    const uint32_t own = hash_combine(unit >= 0 && unit < g->nunit ? g->unit[unit].seed : g->seed, 0xF1A2u);
    memset(f, 0, sizeof(*f));
    /* the row's walls and roof: built as one */
    f->wall = (uint8_t)pick_w(D->wall, HW_COUNT, hash_combine(row, 1u));
    if (!D->col[f->wall][0]) f->wall = HW_RENDER;
    f->wallCol = (uint8_t)pick_hex(D->col[f->wall], hash_combine(row, 2u));
    f->roof = (uint8_t)pick_w(D->roof, NROOFP, hash_combine(row, 3u));
    f->roofCol = (uint8_t)(hash_combine(row, 4u) % ROOF_COLOURS[f->roof]);
    const int wet = g->region == PLAN_REGION_NA || g->region == PLAN_REGION_UK || g->region == PLAN_REGION_SEU || g->region == PLAN_REGION_EAS;
    f->flat = wet ? HRM_FELT : HRM_SLAB;
    f->flatCol = (uint8_t)(hash_combine(row, 5u) & 1u);
    f->trimCol = (uint8_t)pick_hex(D->trim, hash_combine(row, 6u));
    f->garageCol = (uint8_t)(hash_combine(row, 7u) % 6u);
    /* owners: render and siding repainted (three in ten), a brick front painted over (one in twelve), the trim
     * their own (one in five), the door always their own */
    const int painted = f->wall == HW_BRICK && hash_float(hash_combine(own, 1u)) < 0.08f;
    if (painted) { f->wall = HW_RENDER; f->wallCol = (uint8_t)pick_hex("0123", hash_combine(own, 2u)); }
    else if ((f->wall == HW_RENDER || f->wall == HW_SIDING || f->wall == HW_SHINGLE) && hash_float(hash_combine(own, 3u)) < 0.3f)
        f->wallCol = (uint8_t)pick_hex(D->col[f->wall], hash_combine(own, 4u));
    if (hash_float(hash_combine(own, 5u)) < 0.2f) f->trimCol = (uint8_t)pick_hex(D->trim, hash_combine(own, 6u));
    f->doorCol = (uint8_t)(hash_combine(own, 7u) % 12u);
    /* HM5e1: the sheets' doors: China's red (a dark timber one in six), the Middle East's and Latin America's timber */
    if (g->style == HS_CHINA) f->doorCol = hash_float(hash_combine(own, 9u)) < 0.84f ? 0 : 9;
    else if (g->style == HS_COURTYARD || g->style == HS_MENA_VILLA) f->doorCol = (uint8_t)pick_hex("8899", hash_combine(own, 9u));
    else if (g->style == HS_COLONIAL) f->doorCol = (uint8_t)pick_hex("889935", hash_combine(own, 9u));
    /* stacks: brick where the walls are, or in Britain and North America whatever the walls; else rendered */
    if (f->wall == HW_BRICK) { f->stack = HW_BRICK; f->stackCol = f->wallCol; }
    else if (g->style == HS_TENEMENT) { f->stack = f->wall; f->stackCol = f->wallCol; }   /* HM5d2: ashlar stacks, the walls' stone */
    else if (g->region == PLAN_REGION_UK || g->region == PLAN_REGION_NA) { f->stack = HW_BRICK; f->stackCol = (uint8_t)pick_hex("014", hash_combine(row, 8u)); }
    else { f->stack = f->wall; f->stackCol = f->wallCol; }
    /* the styles built before the war lay old stock brick, sooted (house_brick); later ones a cleaner wire-cut */
    const int old = g->style == HS_VICTORIAN || g->style == HS_GEORGIAN || g->style == HS_ROWHOUSE || g->style == HS_INTERWAR ||
                    g->style == HS_CHINA || g->style == HS_SELFBUILT;
    if (old && f->wall == HW_BRICK) f->wallCol |= HOUSE_COL_OLD;
    if (old && f->stack == HW_BRICK) f->stackCol |= HOUSE_COL_OLD;
    f->glazing = D->glazing;
    f->step = D->step;
    f->winW = D->winW;
    f->winH = D->winH;
    /* HM5b2a: Korea's hanok (panel 4): white lime walls under the grey glazed tile, stone steps */
    if (home_hanok(g)) {
        f->wall = HW_RENDER; f->wallCol = 0;
        f->roof = HRM_GLAZED; f->roofCol = 0;
        f->stack = HW_RENDER; f->stackCol = 0;
        f->step = HST_STONE;
        f->winW = 1.0f; f->winH = 1.2f;
        f->doorCol = (uint8_t)pick_hex("889", hash_combine(own, 9u));   /* bare timber leaves */
    }
    finish_zones(g, unit, own, f);
    /* HM10b2a: the triple-decker's designs re-clad it (its sheet's panels 2, 3): the concrete front's (2) walls red-brown brick,
     * its street faces small precast panels (1.2 x 0.9 m, pale); the drum's (3) walls precast panels (1.5 x 1.2 m) all round.
     * The stone plinth kept (the basement's rubble, the sheets' both); the walls' stack brick */
    const int dsg = g->style == HS_TRIPLEDECKER && unit >= 0 && unit < g->nunit ? home_unit_design(g, unit) : 0;
    /* (HM10b2b: the tower's (6) its front's walls in the precast panels too, its shingle sides kept; the buttresses' (4) its
     * walls kept, the bay and the buttresses precast: home_td_precast) */
    if (dsg == 6) {
        f->frontFin = HW_CONCRETE; f->frontCol = home_td_precast(g, unit);
        if (f->zoneFin == HW_RENDER) { f->zoneFin = HW_RUBBLE; f->zoneCol = (uint8_t)pick_hex(FIN[HS_TRIPLEDECKER].col[HW_RUBBLE], hash_combine(own, 0xD2C2u)); }
    }
    if (dsg == 2 || dsg == 3) {
        const uint8_t pal = (uint8_t)pick_hex("0012", hash_combine(own, 0xD2C0u));
        if (dsg == 2) {
            f->wall = HW_BRICK; f->wallCol = (uint8_t)pick_hex("0044", hash_combine(own, 0xD2C1u));
            f->frontFin = HW_CONCRETE; f->frontCol = (uint8_t)(pal | HWC_PRECAST | HWC_HEX);
        } else {
            f->wall = HW_CONCRETE; f->wallCol = (uint8_t)(pal | HWC_PRECAST);
            f->frontFin = 255;
        }
        f->stack = HW_BRICK; f->stackCol = (uint8_t)pick_hex("014", hash_combine(row, 8u));
        if (f->zoneFin == HW_RENDER) { f->zoneFin = HW_RUBBLE; f->zoneCol = (uint8_t)pick_hex(FIN[HS_TRIPLEDECKER].col[HW_RUBBLE], hash_combine(own, 0xD2C2u)); }
        f->spall = 0;
    }
    /* HM10b3a: the colonial's breeze tower (its sheet's panel 2) re-clads the house in clapboard (the style's siding; a brick
     * house's stacks stay brick) */
    if (g->style == HS_BUILDERCOLONIAL && unit >= 0 && unit < g->nunit && home_unit_design(g, unit) == 2 && f->wall != HW_SIDING) {
        if (f->wall == HW_BRICK) { f->stack = HW_BRICK; f->stackCol = f->wallCol; }
        f->wall = HW_SIDING; f->wallCol = (uint8_t)pick_hex(D->col[HW_SIDING], hash_combine(own, 0xC02Cu));
    }
}

/* ---------------------------------------------------------------------------
 * Solids
 * ------------------------------------------------------------------------- */

#define EPS_S   0.002     /* a face runs this far into a solid it meets, so no crack shows where they join */
#define EPS_N   0.008     /* coplanar: how near a face must lie to another solid's plane to count as on it */
#define ON_TOL  1e-3
#define BIG     400.0
#define UPSTAND   0.25f   /* a party wall's rise over the roof */

static double dot3(const double *a, const double *b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
static void cross3(const double *a, const double *b, double *o) {
    o[0] = a[1] * b[2] - a[2] * b[1]; o[1] = a[2] * b[0] - a[0] * b[2]; o[2] = a[0] * b[1] - a[1] * b[0];
}
static void norm3(double *a) {
    double l = sqrt(dot3(a, a));
    if (l > 1e-12) { a[0] /= l; a[1] /= l; a[2] /= l; }
}

static Solid *solid_new(Ctx *C, int unit, int vol, int neg) {
    if (C->ns == C->cap) {
        C->cap = C->cap ? C->cap * 2 : 256;
        C->s = (Solid *)realloc(C->s, sizeof(Solid) * (size_t)C->cap);
        if (!C->s) abort();
    }
    Solid *s = &C->s[C->ns++];
    memset(s, 0, sizeof(*s));
    s->unit = (int8_t)unit; s->vol = (int8_t)vol; s->neg = (uint8_t)neg; s->host = -1;
    const HFinish *f = &C->fin[unit >= 0 && unit < HG_MAX_UNITS ? unit : 0];
    s->wallFin = f->wall; s->wallCol = f->wallCol;
    s->roofFin = f->roof; s->roofCol = f->roofCol;
    s->trimCol = f->trimCol; s->stepFin = f->step;
    return s;
}

/* The half-space n.p <= n.q (n outward, through point q), its face's surface. */
static void plane_at(Solid *s, double nx, double ny, double nz, double qx, double qy, double qz, int surf) {
    if (s->np >= MAXP) return;
    SPlane *p = &s->pl[s->np];
    p->n[0] = nx; p->n[1] = ny; p->n[2] = nz;
    norm3(p->n);
    p->d = p->n[0] * qx + p->n[1] * qy + p->n[2] * qz;
    s->surf[s->np] = (uint8_t)surf;
    s->noWin[s->np] = 0;
    s->np++;
}

/* An axis-aligned box's six planes: sides, top, bottom. */
static void box_planes(Solid *s, double x0, double y0, double z0, double x1, double y1, double z1, int side, int top, int bot) {
    plane_at(s, -1, 0, 0, x0, 0, 0, side); plane_at(s, 1, 0, 0, x1, 0, 0, side);
    plane_at(s, 0, 0, -1, 0, 0, z0, side); plane_at(s, 0, 0, 1, 0, 0, z1, side);
    plane_at(s, 0, 1, 0, 0, y1, 0, top);   plane_at(s, 0, -1, 0, 0, y0, 0, bot);
}

/* Raises a solid by dy (its unit's floor over the row's lowest). */
static void solid_lift(Solid *s, double dy) {
    for (int i = 0; i < s->np; ++i) s->pl[i].d += s->pl[i].n[1] * dy;
    s->o[1] += dy;
}

/* keeps the part of in where sgn (n.p - d) <= 0 */
static void clip_poly(const SPoly *in, const double *n, double d, double sgn, SPoly *out) {
    out->n = 0;
    for (int i = 0; i < in->n; ++i) {
        const double *a = in->p[i], *b = in->p[(i + 1) % in->n];
        const double da = sgn * (dot3(n, a) - d), db = sgn * (dot3(n, b) - d);
        if (da <= 0.0 && out->n < PV) { memcpy(out->p[out->n], a, sizeof(double) * 3); out->n++; }
        if (((da < 0.0 && db > 0.0) || (da > 0.0 && db < 0.0)) && out->n < PV) {
            const double t = da / (da - db);
            for (int k = 0; k < 3; ++k) out->p[out->n][k] = a[k] + t * (b[k] - a[k]);
            out->n++;
        }
    }
}

/* Twice the area, seen along n. */
static double poly_area2(const SPoly *p, const double *n) {
    double a = 0.0, e1[3], e2[3], c[3];
    for (int i = 1; i + 1 < p->n; ++i) {
        for (int k = 0; k < 3; ++k) { e1[k] = p->p[i][k] - p->p[0][k]; e2[k] = p->p[i + 1][k] - p->p[0][k]; }
        cross3(e1, e2, c);
        a += dot3(c, n);
    }
    return a;
}

static int poly_ok(const SPoly *p, const double *n) { return p->n >= 3 && poly_area2(p, n) > 2e-6; }

/* Drops corners closer than a tenth of a millimetre to the one before. */
static void poly_weld(SPoly *p) {
    int w = 0;
    for (int i = 0; i < p->n; ++i) {
        const double *a = p->p[i], *b = w ? p->p[w - 1] : p->p[p->n - 1];
        const double dx = a[0] - b[0], dy = a[1] - b[1], dz = a[2] - b[2];
        if (w && dx * dx + dy * dy + dz * dz < 1e-8) continue;
        if (w != i) memcpy(p->p[w], a, sizeof(double) * 3);
        w++;
    }
    if (w > 1) {
        const double *a = p->p[w - 1], *b = p->p[0];
        const double dx = a[0] - b[0], dy = a[1] - b[1], dz = a[2] - b[2];
        if (dx * dx + dy * dy + dz * dz < 1e-8) w--;
    }
    p->n = w;
}

/* The face of solid s on its plane i: a big square on the plane, clipped by the rest. */
static int solid_face(const Solid *s, int i, SPoly *out, SPoly *tmp) {
    const double *n = s->pl[i].n;
    double a[3] = { 0, 1, 0 }, u[3], v[3], c[3];
    if (fabs(n[1]) > 0.9) { a[0] = 1; a[1] = 0; }
    cross3(a, n, u); norm3(u);
    cross3(n, u, v);
    for (int k = 0; k < 3; ++k) c[k] = n[k] * s->pl[i].d;
    static const double S[4][2] = { { -1, -1 }, { 1, -1 }, { 1, 1 }, { -1, 1 } };
    out->n = 4;
    for (int q = 0; q < 4; ++q)
        for (int k = 0; k < 3; ++k) out->p[q][k] = c[k] + BIG * (S[q][0] * u[k] + S[q][1] * v[k]);
    for (int j = 0; j < s->np && out->n >= 3; ++j) {
        if (j == i) continue;
        clip_poly(out, s->pl[j].n, s->pl[j].d, 1.0, tmp);
        *out = *tmp;
    }
    poly_weld(out);
    return poly_ok(out, n);
}

/* A solid's bounds and whether it has any faces at all. */
static void solid_bounds(Solid *s, SPoly *f, SPoly *tmp) {
    for (int k = 0; k < 3; ++k) { s->mn[k] = 1e30; s->mx[k] = -1e30; }
    s->live = 0;
    if (s->ghost) return;
    for (int i = 0; i < s->np; ++i) {
        if (!solid_face(s, i, f, tmp)) continue;
        s->live = 1;
        for (int q = 0; q < f->n; ++q)
            for (int k = 0; k < 3; ++k) { s->mn[k] = fmin(s->mn[k], f->p[q][k]); s->mx[k] = fmax(s->mx[k], f->p[q][k]); }
    }
}

/* HM9a2a: a solid's bounds (its faces' extent), for the files that add their own (home_shell_block.c's mitres) */
void hs_solid_bounds(Solid *s) {
    SPoly f, tmp;
    solid_bounds(s, &f, &tmp);
}

static int boxes_meet(const double *amn, const double *amx, const double *bmn, const double *bmx, double pad) {
    for (int k = 0; k < 3; ++k)
        if (amx[k] < bmn[k] - pad || amn[k] > bmx[k] + pad) return 0;
    return 1;
}

int hs_in_solid(const Solid *s, const double p[3], double in) {
    for (int j = 0; j < s->np; ++j)
        if (dot3(s->pl[j].n, p) > s->pl[j].d - in) return 0;
    return 1;
}

int hs_inside(const Ctx *C, const double p[3], int skip, double in) {
    if (C->gcell && C->gns == C->ns) {   /* (HM11) the grid's cell: the same solids, in the same order, as the scan below */
        const int ix = (int)floor((p[0] - C->g0[0]) / C->gsz), iz = (int)floor((p[2] - C->g0[1]) / C->gsz);
        if (ix < 0 || iz < 0 || ix >= C->gnx || iz >= C->gnz) return -1;
        const int c = iz * C->gnx + ix;
        for (int k = C->gcell[c]; k < C->gcell[c + 1]; ++k) {
            const int i = C->gidx[k];
            const Solid *s = &C->s[i];
            if (i == skip || s->neg) continue;
            if (p[0] < s->mn[0] || p[0] > s->mx[0] || p[1] < s->mn[1] || p[1] > s->mx[1] || p[2] < s->mn[2] || p[2] > s->mx[2]) continue;
            if (hs_in_solid(s, p, in)) return i;
        }
        return -1;
    }
    for (int i = 0; i < C->ns; ++i) {
        const Solid *s = &C->s[i];
        if (i == skip || s->neg || !s->live) continue;
        if (p[0] < s->mn[0] || p[0] > s->mx[0] || p[1] < s->mn[1] || p[1] > s->mx[1] || p[2] < s->mn[2] || p[2] > s->mx[2]) continue;
        if (hs_in_solid(s, p, in)) return i;
    }
    return -1;
}

static uint32_t opening_aux(double w, double h, int pattern);

/* The dressing's records, grown as the shell is built (kit only). */

/* The parts of piece P (normal nf) outside solid T, into out (at most max); returns how many. tie: T was made
 * first, so where P lies on one of T's faces looking the same way, P gives way. Openings (T->neg) shrink by
 * EPS_S, so the face round an opening runs on under its reveals. */
static int subtract(const SPoly *P, const double *nf, const Solid *T, int tie, int exact, SPoly *out, int max, SPoly *tmp) {
    double dd[MAXP];
    int on = -1;
    for (int j = 0; j < T->np && on < 0; ++j) {
        const double c = dot3(T->pl[j].n, nf);
        if (fabs(c) < 0.999) continue;
        int all = 1;
        for (int q = 0; q < P->n && all; ++q) all = fabs(dot3(T->pl[j].n, P->p[q]) - T->pl[j].d) < ON_TOL;
        if (!all) continue;
        if (!T->neg) {
            /* on T's face, looking out of it: P stays if its solid came first, or T has no face there to show */
            if (c > 0.0 && (!tie || T->surf[j] == NOFACE)) { out[0] = *P; return 1; }
        } else if (c > 0.0 || !tie) {
            /* an opening's face on another opening's side (a door's threshold on a recessed porch's floor): the
             * earlier keeps what they share */
            out[0] = *P;
            return 1;
        }
        on = j;
    }
    for (int j = 0; j < T->np; ++j) dd[j] = on >= 0 || exact || (T->flush && T->pl[j].n[1] < -0.99) ? T->pl[j].d : T->pl[j].d - EPS_S;
    if (on >= 0) dd[on] = T->pl[on].d + EPS_N;
    /* wholly outside one of T's planes: all of P stays */
    for (int j = 0; j < T->np; ++j) {
        int outside = 1;
        for (int q = 0; q < P->n && outside; ++q) outside = dot3(T->pl[j].n, P->p[q]) >= dd[j] - 1e-9;
        if (outside) { out[0] = *P; return 1; }
    }
    SPoly rem = *P;
    int k = 0;
    for (int j = 0; j < T->np; ++j) {
        clip_poly(&rem, T->pl[j].n, dd[j], -1.0, tmp);
        poly_weld(tmp);
        if (poly_ok(tmp, nf) && k < max) out[k++] = *tmp;
        clip_poly(&rem, T->pl[j].n, dd[j], 1.0, tmp);
        poly_weld(tmp);
        if (!poly_ok(tmp, nf)) return k;
        rem = *tmp;
    }
    return k;   /* what is left lies inside T */
}

/* ---------------------------------------------------------------------------
 * Emitting a face: its surface, finish, colour, uv and aux
 * ------------------------------------------------------------------------- */

/* HM6d1: the streaks under the sills on wall piece P (a near wall's, vertical, normal n; f the face as it was emitted, h
 * and u0 its uv's frame): for each window in P's plane, the stain under it, in three linear pieces (its sill's width and a
 * wedge each side), each clipped to P, so a stain lies on the wall alone (never over an opening below, a corner or a
 * bay's side); emitted as the wall's own face pushed 8 mm out, with its weight a corner (1 at the sill, 0 at the stain's
 * foot and its wedges' tips; linear in a piece, so exact a vertex). house.glsl draws the wall there and streaks it. */
#define STAIN_WEDGE 0.25
/* How far window w's stain runs down under its sill (0: none), its unit's upkeep up */
/* HM6d2: two runs along a wall (its normal m, its face at) on the same wall, and overlapping along it (a..b each) */
static int same_wall(const double *m1, double at1, const double *m2, double at2) {
    return fabs(m1[0] - m2[0]) + fabs(m1[1] - m2[1]) <= 0.02 && fabs(at1 - at2) <= 0.02;
}
static int runs_meet(double a0, double a1, double b0, double b1) { return a0 < b1 && b0 < a1; }

static double stain_len(const Ctx *C, const HsWin *w, int up) {
    if (w->balc >= 0 || w->kind == HSW_WALL) return 0.0;
    if (w->bkind == HBW_FRENCH || w->bkind == HBW_GALLERY) return 0.0;   /* HM8b3: a block's sills streak (not a French window's,
                                                                          nor a gallery's, sheltered) */
    const double L0 = up == HK_KEPT ? 0.6 : up == HK_TIRED ? 1.1 : 1.7, ys = w->y0;
    const int wu = w->unit >= 0 && w->unit < C->g->nunit ? w->unit : 0;
    const uint32_t hw = hash_combine(hash_combine(C->g->unit[wu].seed, 0x5711u),
                                     (uint32_t)(int)floor(w->a0 * 10.0) * 977u + (uint32_t)(int)floor(ys * 10.0));
    double L = fmin(L0 * (0.8 + 0.4 * hash_float(hw)), ys - (C->dy ? C->dy[wu] : 0.0) - 0.05);
    /* HM6d2: a condenser under the sill catches its water: the streak stops on the condenser's top (or its drip's run) */
    for (int di = 0; di < C->ndrip; ++di) {
        const HsDrip *r = &C->drip[di];
        if (!same_wall(r->m, r->at, w->m, w->at)) continue;
        if (!runs_meet(w->a0 - STAIN_WEDGE, w->a0 + w->w + STAIN_WEDGE, fmin(r->c0, r->a0 - DRIP_WEDGE), fmax(r->c1, r->a0 + r->w + DRIP_WEDGE)))
            continue;
        if (r->top <= ys + 0.01 && r->top > ys - L) L = ys - r->top;
    }
    return L < 0.2 ? 0.0 : L;
}

/* HM6d2: how far a condenser's drip runs down the wall under it (to just over the ground at most), its unit's upkeep up;
 * HM8b3: a parapet's streak from under its coping, longer (D7) */
static double drip_l0(const HsDrip *r, int up) {
    if (r->kind == HSD_PARAPET) return up == HK_KEPT ? 1.0 : up == HK_TIRED ? 2.5 : 5.0;
    return up == HK_KEPT ? 1.0 : up == HK_TIRED ? 1.8 : 2.8;
}
static double drip_len(const Ctx *C, const HsDrip *r, int up) {
    const int u = r->unit >= 0 && r->unit < C->g->nunit ? r->unit : 0;
    const double L0 = drip_l0(r, up);
    const uint32_t hw = hash_combine(hash_combine(C->g->unit[u].seed, 0x5712u), (uint32_t)(int)floor(r->a0 * 10.0) * 977u + (uint32_t)(int)floor(r->y * 10.0));
    double L = fmin(L0 * (0.75 + 0.5 * hash_float(hw)), r->y - (C->dy ? C->dy[u] : 0.0) - 0.05);
    const double d0 = r->a0 - DRIP_WEDGE, d1 = r->a0 + r->w + DRIP_WEDGE;
    /* it runs onto a window's head below it, or a condenser's top, and stops there */
    for (int wi = 0; wi < C->nwin; ++wi) {
        const HsWin *w = &C->win[wi];
        if (!same_wall(w->m, w->at, r->m, r->at) || !runs_meet(d0, d1, w->a0, w->a0 + w->w)) continue;
        if (w->y1 <= r->y + 0.01 && w->y1 > r->y - L) L = r->y - w->y1;
    }
    for (int di = 0; di < C->ndrip; ++di) {
        const HsDrip *o = &C->drip[di];
        if (o == r || !same_wall(o->m, o->at, r->m, r->at) || !runs_meet(d0, d1, fmin(o->c0, o->a0 - DRIP_WEDGE), fmax(o->c1, o->a0 + o->w + DRIP_WEDGE)))
            continue;
        if (o->top <= r->y + 0.01 && o->top > r->y - L) L = r->y - o->top;
    }
    if (L < 0.25) return 0.0;
    /* where it would still lie over a sill's streak (a condenser beside a window, its wedge over the streak's), or over an
     * earlier drip beside it (that one's whole run at most), it goes: two stain faces on one plane would fight */
    for (int wi = 0; wi < C->nwin; ++wi) {
        const HsWin *w = &C->win[wi];
        if (!same_wall(w->m, w->at, r->m, r->at) || !runs_meet(d0, d1, w->a0 - STAIN_WEDGE, w->a0 + w->w + STAIN_WEDGE)) continue;
        const double Ls = stain_len(C, w, up);
        if (Ls > 0.0 && runs_meet(r->y - L, r->y, w->y0 - Ls, w->y0)) return 0.0;
    }
    for (const HsDrip *o = C->drip; o < r; ++o) {
        if (!same_wall(o->m, o->at, r->m, r->at) || !runs_meet(d0, d1, o->a0 - DRIP_WEDGE, o->a0 + o->w + DRIP_WEDGE)) continue;
        if (runs_meet(r->y - L, r->y, o->y - drip_l0(o, up) * 1.25, o->y)) return 0.0;
    }
    return L;
}

/* One stain on wall piece P (its face m.(x, z) = faceAt, the stain's run along e from a0 to a1, from ys down L, a wedge E each
 * side; c P's middle): three linear pieces each clipped to P, emitted as the wall's own face pushed 8 mm out, weight 1 at
 * the top falling to 0 at the foot and the wedges' tips, times sign (HM6d2: a condenser's drip is negative). */
static void stain_emit(Ctx *C, const HShellFace *f, const SPoly *P, const double *n, const double *h, double u0, double dy,
                       const double *c, double faceAt, const double e[2], double a0, double a1, double ys, double L, double E,
                       double sign) {
    const double off = 0.008, yb = ys - L;
    /* the pieces in (a along e, y): the middle, the left wedge, the right */
    const double pc[3][4][2] = {
        { { a0, yb }, { a1, yb }, { a1, ys }, { a0, ys } },
        { { a0 - E, ys }, { a0, yb }, { a0, ys }, { 0, 0 } },
        { { a1, yb }, { a1 + E, ys }, { a1, ys }, { 0, 0 } },
    };
    for (int k = 0; k < 3; ++k) {
        SPoly A, B;
        A.n = k == 0 ? 4 : 3;
        for (int q = 0; q < A.n; ++q) {
            const double a = pc[k][q][0];
            A.p[q][0] = n[0] * faceAt + e[0] * a;
            A.p[q][1] = pc[k][q][1];
            A.p[q][2] = n[2] * faceAt + e[1] * a;
        }
        /* clipped to P's edges */
        for (int q = 0; q < P->n && A.n >= 3; ++q) {
            const double *pa = P->p[q], *pb = P->p[(q + 1) % P->n];
            const double d[3] = { pb[0] - pa[0], pb[1] - pa[1], pb[2] - pa[2] };
            double en[3];
            cross3(d, n, en);
            if (dot3(en, en) < 1e-12) continue;
            double ed = dot3(en, pa);
            if (dot3(en, c) > ed) { for (int j = 0; j < 3; ++j) en[j] = -en[j]; ed = -ed; }
            clip_poly(&A, en, ed, 1.0, &B);
            A = B;
        }
        poly_weld(&A);
        if (poly_area2(&A, n) < 0.0)   /* anticlockwise seen from in front, as every face */
            for (int q = 0; q < A.n / 2; ++q) {
                double t[3];
                memcpy(t, A.p[q], sizeof(t)); memcpy(A.p[q], A.p[A.n - 1 - q], sizeof(t)); memcpy(A.p[A.n - 1 - q], t, sizeof(t));
            }
        if (!poly_ok(&A, n) || A.n > HSH_MAXV) continue;
        HShellFace g = *f;
        g.n = A.n;
        g.wear |= HOUSE_SURF_STAIN;
        g.wear &= (uint8_t)~HOUSE_SURF_STREET;   /* (STAIN and STREET together mark a tag) */
        int any = 0;
        for (int q = 0; q < A.n; ++q) {
            const double *p = A.p[q];
            const double a = e[0] * p[0] + e[1] * p[2];
            double wt = k == 0 ? (p[1] - yb) / L : 1.0 - (ys - p[1]) / L - (k == 1 ? a0 - a : a - a1) / E;
            wt = fmin(1.0, fmax(0.0, wt));
            any |= wt > 0.02;
            g.wgt[q] = (int8_t)(sign * (wt * 127.0 + 0.5));
            for (int j = 0; j < 3; ++j) g.p[q][j] = (float)(p[j] + n[j] * off);
            g.uv[q][0] = (float)(dot3(p, h) - u0);
            g.uv[q][1] = (float)(p[1] - dy);
        }
        if (!any) continue;
        C->fn(C->ctx, &g);
        C->st.faces++;
        C->st.tris += g.n - 2;
    }
}

/* (HM11) whether piece P reaches into a0..a1 along e (a streak's run, its wedges with it): a streak wholly past its ends is
 * clipped away to nothing in stain_emit, so it is not tried */
static int piece_spans(const SPoly *P, const double e[2], double a0, double a1) {
    double lo = 1e30, hi = -1e30;
    for (int q = 0; q < P->n; ++q) {
        const double a = e[0] * P->p[q][0] + e[1] * P->p[q][2];
        lo = fmin(lo, a); hi = fmax(hi, a);
    }
    return hi > a0 - 1e-6 && lo < a1 + 1e-6;
}

static void sill_stains(Ctx *C, const HShellFace *f, const SPoly *P, const double *n, const double *h, double u0, double dy, int up) {
    if ((!C->nwin && !C->ndrip) || P->n < 3) return;
    /* P's middle (its edges' outward normals are found from it) and its face */
    double c[3] = { 0.0, 0.0, 0.0 };
    for (int q = 0; q < P->n; ++q) for (int k = 0; k < 3; ++k) c[k] += P->p[q][k] / P->n;
    const double faceAt = n[0] * c[0] + n[2] * c[2];
    double ymin = 1e30, ymax = -1e30;
    for (int q = 0; q < P->n; ++q) { ymin = fmin(ymin, P->p[q][1]); ymax = fmax(ymax, P->p[q][1]); }
    /* (HM11) the windows and drips near this plane, within 0.03 (the tests below are 0.02 off the piece's own), found once a face */
    if (!C->swOn || C->swKey[0] != n[0] || C->swKey[1] != n[2] || fabs(C->swKey[2] - faceAt) > 1e-6) {
        C->swOn = 1; C->swKey[0] = n[0]; C->swKey[1] = n[2]; C->swKey[2] = faceAt; C->nsw = 0;
        if (C->capsw < C->nwin + C->ndrip) {
            C->capsw = C->nwin + C->ndrip + 16;
            C->sw = (int *)realloc(C->sw, sizeof(int) * (size_t)C->capsw);
            if (!C->sw) abort();
        }
        for (int wi = 0; wi < C->nwin; ++wi) {
            const HsWin *w = &C->win[wi];
            if (fabs(w->m[0] - n[0]) + fabs(w->m[1] - n[2]) <= 0.03 && fabs(w->at - faceAt) <= 0.03) C->sw[C->nsw++] = wi;
        }
        for (int di = 0; di < C->ndrip; ++di) {
            const HsDrip *r = &C->drip[di];
            if (fabs(r->m[0] - n[0]) + fabs(r->m[1] - n[2]) <= 0.03 && fabs(r->at - faceAt) <= 0.03) C->sw[C->nsw++] = C->nwin + di;
        }
    }
    for (int k = 0; k < C->nsw && C->sw[k] < C->nwin; ++k) {
        const HsWin *w = &C->win[C->sw[k]];
        if (fabs(w->m[0] - n[0]) + fabs(w->m[1] - n[2]) > 0.02 || fabs(w->at - faceAt) > 0.02) continue;
        const double ys = w->y0;
        if (ys <= ymin + 0.05 || ys - 0.05 > ymax) continue;
        if (!piece_spans(P, w->e, w->a0 - STAIN_WEDGE, w->a0 + w->w + STAIN_WEDGE)) continue;   /* (HM11: a streak past the piece's ends) */
        const double L = stain_len(C, w, up);
        if (L <= 0.0) continue;
        stain_emit(C, f, P, n, h, u0, dy, c, faceAt, w->e, w->a0, w->a0 + w->w, ys, L, STAIN_WEDGE, 1.0);
    }
    /* HM6d2: the condensers' drips (home_retrofit.c ac_at), their weights negative */
    for (int k = 0; k < C->nsw; ++k) {
        if (C->sw[k] < C->nwin) continue;
        const HsDrip *r = &C->drip[C->sw[k] - C->nwin];
        if (fabs(r->m[0] - n[0]) + fabs(r->m[1] - n[2]) > 0.02 || fabs(r->at - faceAt) > 0.02) continue;
        if (r->y <= ymin + 0.05 || r->y - 0.05 > ymax) continue;
        if (!piece_spans(P, r->e, r->a0 - DRIP_WEDGE, r->a0 + r->w + DRIP_WEDGE)) continue;
        const double L = drip_len(C, r, up);
        if (L <= 0.0) continue;
        stain_emit(C, f, P, n, h, u0, dy, c, faceAt, r->e, r->a0, r->a0 + r->w, r->y, L, DRIP_WEDGE, r->kind == HSD_PARAPET ? 1.0 : -1.0);
    }
}

/* HM6d1: graffiti on a street-facing wall: each tag a square wholly on the wall, never cut by an edge. Spots along the face
 * (its whole face before it is cut, F; tmpl one of its pieces as emitted), one a 2.6 m cell, each tried at sizes from its
 * hash's down to 0.6 m until one fits: inside F, between 0.25 and 2.6 m over the unit's garden, over no opening (a point
 * behind it in no opening), behind nothing (a point in front of it in no other solid: a pier, a bay, a porch, a step), and
 * clear of the sills' streaks. A spot that fits is a face of its own (the wall's shading 12 mm proud, as a stain face's),
 * marked STAIN | STREET, its square's corner and size in its vertices (HShellFace.tag, .wgt; house.glsl paints the piece
 * inside it, whether by the district's level and the upkeep). Only spots the upkeep's share could ever paint are kept (the
 * shader's draw is the same hash, its share under this one). */
static int tag_point_clear(const Ctx *C, int si, const double *p, const double *n) {
    double f[3], b[3];
    for (int k = 0; k < 3; ++k) { f[k] = p[k] + n[k] * 0.03; b[k] = p[k] - n[k] * 0.03; }
    if (C->gcell && C->gns == C->ns) {   /* (HM11) the solids round f, then the openings round b, by the grid */
        for (int pass = 0; pass < 2; ++pass) {
            const double *q = pass ? b : f;
            const int ix = (int)floor((q[0] - C->g0[0]) / C->gsz), iz = (int)floor((q[2] - C->g0[1]) / C->gsz);
            if (ix < 0 || iz < 0 || ix >= C->gnx || iz >= C->gnz) continue;
            const int c = iz * C->gnx + ix;
            for (int k = C->gcell[c]; k < C->gcell[c + 1]; ++k) {
                const int i = C->gidx[k];
                const Solid *T = &C->s[i];
                if (i == si || (T->neg != 0) != pass) continue;
                if (q[0] < T->mn[0] || q[0] > T->mx[0] || q[1] < T->mn[1] || q[1] > T->mx[1] || q[2] < T->mn[2] || q[2] > T->mx[2]) continue;
                if (hs_in_solid(T, q, 0.0)) return 0;
            }
        }
        return 1;
    }
    for (int i = 0; i < C->ns; ++i) {
        const Solid *T = &C->s[i];
        if (i == si || !T->live) continue;
        const double *q = T->neg ? b : f;
        if (q[0] < T->mn[0] || q[0] > T->mx[0] || q[1] < T->mn[1] || q[1] > T->mx[1] || q[2] < T->mn[2] || q[2] > T->mx[2]) continue;
        if (hs_in_solid(T, q, 0.0)) return 0;
    }
    return 1;
}

static void wall_tags(Ctx *C, int si, const HShellFace *tmpl, const SPoly *F, const double *n, const double *h, double u0) {
    if (F->n < 3) return;
    const int unit = tmpl->unit >= 0 && tmpl->unit < C->g->nunit ? tmpl->unit : 0;
    const double dy = C->dy ? C->dy[unit] : 0.0;
    const int up = home_upkeep(C->g, unit);
    const float share = up == HK_KEPT ? 0.2f : up == HK_TIRED ? 0.6f : 1.0f;   /* house.glsl's, over the district's level */
    const uint32_t useed = C->g->unit[unit].seed;
    /* F's inside (its edges' outward normals) and its extent */
    double c[3] = { 0.0, 0.0, 0.0 }, en[HSH_MAXV + 8][3], ed[HSH_MAXV + 8];
    int ne = 0;
    for (int q = 0; q < F->n; ++q) for (int k = 0; k < 3; ++k) c[k] += F->p[q][k] / F->n;
    for (int q = 0; q < F->n && ne < HSH_MAXV + 8; ++q) {
        const double *pa = F->p[q], *pb = F->p[(q + 1) % F->n];
        const double d[3] = { pb[0] - pa[0], pb[1] - pa[1], pb[2] - pa[2] };
        cross3(d, n, en[ne]);
        if (dot3(en[ne], en[ne]) < 1e-12) continue;
        ed[ne] = dot3(en[ne], pa);
        if (dot3(en[ne], c) > ed[ne]) { for (int j = 0; j < 3; ++j) en[ne][j] = -en[ne][j]; ed[ne] = -ed[ne]; }
        ++ne;
    }
    const double at = n[0] * c[0] + n[2] * c[2];
    double ua = 1e30, ub = -1e30, ytop = -1e30;
    for (int q = 0; q < F->n; ++q) { const double u = dot3(F->p[q], h); ua = fmin(ua, u); ub = fmax(ub, u); ytop = fmax(ytop, F->p[q][1]); }
    const double hiUv = fmin(2.6, ytop - dy - 0.1), loUv = 0.25, cw = 2.6;
    if (hiUv - loUv < 0.6 || ub - ua < 0.8) return;
    const int ncell = (int)fmax(1.0, floor((ub - ua) / cw));
    for (int ci = 0; ci < ncell; ++ci) {
        const double c0 = ua + ci * cw, c1 = ci == ncell - 1 ? ub : c0 + cw;
        const uint32_t hc = hash_combine(hash_combine(useed, 0x7A60u), (uint32_t)(int)floor(c0 * 4.0 + 0.5) * 131u + (uint32_t)si);
        double E = 0.9 + 1.0 * hash_float(hash_combine(hc, 1u));
        for (int t = 0; t < 8; ++t, E *= 0.85) {
            E = fmin(E, fmin(c1 - c0 - 0.2, hiUv - loUv));
            if (E < 0.6) break;
            const uint32_t ht = hash_combine(hc, (uint32_t)t + 2u);
            const double a = c0 + 0.1 + hash_float(hash_combine(ht, 1u)) * (c1 - c0 - 0.2 - E);
            const double y = loUv + hash_float(hash_combine(ht, 2u)) * (hiUv - loUv - E);
            /* snapped to what the vertices carry: its corner in cm (uv), its size in 2 cm */
            const int xcm = (int)floor((a - u0) * 100.0 + 0.5), ycm = (int)floor(y * 100.0 + 0.5), ecode = (int)floor(E / 0.02);
            if (xcm < 0 || xcm > 4095 || ycm > 511 || ecode > 127 || ecode < 30) continue;
            const double A = u0 + xcm * 0.01, Y = ycm * 0.01 + dy, S = ecode * 0.02;
            /* on F, over no opening, behind nothing */
            int ok = 1;
            for (int i = 0; i <= 4 && ok; ++i)
                for (int j = 0; j <= 4 && ok; ++j) {
                    const double u = A + S * (0.01 + 0.98 * i / 4.0), yy = Y + S * (0.01 + 0.98 * j / 4.0);
                    const double p[3] = { n[0] * at + h[0] * u, yy, n[2] * at + h[2] * u };
                    for (int e = 0; e < ne && ok; ++e) ok = dot3(en[e], p) <= ed[e] - 0.02;
                    if (ok) ok = tag_point_clear(C, si, p, n);
                }
            /* clear of the sills' streaks (a stain face over it would hide the paint) */
            for (int wi = 0; wi < C->nwin && ok; ++wi) {
                const HsWin *w = &C->win[wi];
                if (fabs(w->m[0] - n[0]) + fabs(w->m[1] - n[2]) > 0.02 || fabs(w->at - at) > 0.02) continue;
                const double L = stain_len(C, w, up);
                if (L <= 0.0) continue;
                /* the window's run along h (its e runs the other way) */
                const double w0 = -(w->a0 + w->w) - STAIN_WEDGE, w1 = -w->a0 + STAIN_WEDGE;
                ok = A + S <= w0 || A >= w1 || Y + S <= w->y0 - L || Y >= w->y0;
            }
            /* ...and of the condensers' drips (HM6d2) */
            for (int di = 0; di < C->ndrip && ok; ++di) {
                const HsDrip *r = &C->drip[di];
                if (fabs(r->m[0] - n[0]) + fabs(r->m[1] - n[2]) > 0.02 || fabs(r->at - at) > 0.02) continue;
                const double L = drip_len(C, r, up);
                if (L <= 0.0) continue;
                const double w0 = -(r->a0 + r->w) - DRIP_WEDGE, w1 = -r->a0 + DRIP_WEDGE;
                ok = A + S <= w0 || A >= w1 || Y + S <= r->y - L || Y >= r->y;
            }
            if (!ok) continue;
            const uint32_t code = (uint32_t)xcm | (uint32_t)ycm << 12;
            if (hash_float(hash_combine(hash_combine(useed, 0x7A61u), code)) >= share) break;   /* never painted: no face */
            HShellFace g = *tmpl;
            g.n = 4;
            g.wear = (uint8_t)(up << HOUSE_SURF_UPKEEP | HOUSE_SURF_STREET | HOUSE_SURF_STAIN);
            g.tag = code;
            const double cu[4] = { A, A + S, A + S, A }, cy[4] = { Y, Y, Y + S, Y + S };
            SPoly Q;
            Q.n = 4;
            for (int q = 0; q < 4; ++q) { Q.p[q][0] = n[0] * at + h[0] * cu[q]; Q.p[q][1] = cy[q]; Q.p[q][2] = n[2] * at + h[2] * cu[q]; }
            if (poly_area2(&Q, n) < 0.0)
                for (int q = 0; q < 2; ++q) {
                    double tt[3];
                    memcpy(tt, Q.p[q], sizeof(tt)); memcpy(Q.p[q], Q.p[3 - q], sizeof(tt)); memcpy(Q.p[3 - q], tt, sizeof(tt));
                }
            for (int q = 0; q < 4; ++q) {
                for (int j = 0; j < 3; ++j) g.p[q][j] = (float)(Q.p[q][j] + n[j] * 0.012);
                g.uv[q][0] = (float)(dot3(Q.p[q], h) - u0);
                g.uv[q][1] = (float)(Q.p[q][1] - dy);
                g.wgt[q] = (int8_t)ecode;
            }
            C->fn(C->ctx, &g);
            C->st.faces++;
            C->st.tris += 2;
            break;
        }
    }
}

/* HM9a3 (G3): the slogan the dressing recorded (C->slogan), on the wall face F it lies on whole: a tag face (STAIN | STREET,
 * the wall's shading 12 mm proud) whose tag is its lower left corner in uv cm as a tag's, with HOUSE_SLOGAN_TAG over it, and
 * whose weight is its width in 0.25 m and its lines (house.glsl paints the letters) */
static void slogan_face(Ctx *C, const HShellFace *tmpl, const SPoly *F, const double *n, const double *h, double u0) {
    const double *m = C->slogan.m;
    if (fabs(m[0] - n[0]) + fabs(m[1] - n[2]) > 0.02 || F->n < 3) return;
    double c[3] = { 0.0, 0.0, 0.0 }, ya = 1e30, yb = -1e30;
    for (int q = 0; q < F->n; ++q) { for (int k = 0; k < 3; ++k) c[k] += F->p[q][k] / F->n; ya = fmin(ya, F->p[q][1]); yb = fmax(yb, F->p[q][1]); }
    if (fabs(n[0] * c[0] + n[2] * c[2] - C->slogan.at) > 0.02 || C->slogan.y0 < ya - 0.01 || C->slogan.y1 > yb + 0.01) return;
    const double e[2] = { -m[1], m[0] };
    const int unit = tmpl->unit >= 0 && tmpl->unit < C->g->nunit ? tmpl->unit : 0;
    const double dy = C->dy ? C->dy[unit] : 0.0;
    /* its corners, and the face's u over them (u along h, which runs either way along e) */
    double P[4][3], ua = 1e30, ub = -1e30;
    const double ca[4] = { C->slogan.a0, C->slogan.a1, C->slogan.a1, C->slogan.a0 }, cy[4] = { C->slogan.y0, C->slogan.y0, C->slogan.y1, C->slogan.y1 };
    for (int q = 0; q < 4; ++q) {
        P[q][0] = m[0] * C->slogan.at + e[0] * ca[q]; P[q][1] = cy[q]; P[q][2] = m[1] * C->slogan.at + e[1] * ca[q];
        const double u = dot3(P[q], h);
        ua = fmin(ua, u); ub = fmax(ub, u);
    }
    double fa = 1e30, fb = -1e30;
    for (int q = 0; q < F->n; ++q) { const double u = dot3(F->p[q], h); fa = fmin(fa, u); fb = fmax(fb, u); }
    if (ua < fa - 0.01 || ub > fb + 0.01) return;
    const int xcm = (int)floor((ua - u0) * 100.0 + 0.5), ycm = (int)floor((C->slogan.y0 - dy) * 100.0 + 0.5);
    if (xcm < 0 || xcm > 4095 || ycm < 0 || ycm > 511) return;
    C->slogan.on = 2;
    HShellFace g = *tmpl;
    g.n = 4;
    g.wear = (uint8_t)((tmpl->wear & ~(HOUSE_SURF_STAIN | HOUSE_SURF_STREET)) | HOUSE_SURF_STREET | HOUSE_SURF_STAIN);
    g.tag = (uint32_t)xcm | (uint32_t)ycm << 12 | HOUSE_SLOGAN_TAG;
    SPoly Q;
    Q.n = 4;
    memcpy(Q.p, P, sizeof(P));
    if (poly_area2(&Q, n) < 0.0)
        for (int q = 0; q < 2; ++q) {
            double tt[3];
            memcpy(tt, Q.p[q], sizeof(tt)); memcpy(Q.p[q], Q.p[3 - q], sizeof(tt)); memcpy(Q.p[3 - q], tt, sizeof(tt));
        }
    for (int q = 0; q < 4; ++q) {
        for (int j = 0; j < 3; ++j) g.p[q][j] = (float)(Q.p[q][j] + n[j] * 0.012);
        g.uv[q][0] = (float)(dot3(Q.p[q], h) - u0);
        g.uv[q][1] = (float)(Q.p[q][1] - dy);
        g.wgt[q] = (int8_t)(C->slogan.code & 127u);
    }
    C->fn(C->ctx, &g);
    C->st.faces++;
    C->st.tris += 2;
}

/* HM6d2: a slope's uv frame (emit_piece's for a face neither upright nor level) */
void hs_slope_frame(const double n[3], double h[3], double b[3]) {
    h[0] = n[2]; h[1] = 0.0; h[2] = -n[0];
    norm3(h);
    b[0] = -n[0] * n[1]; b[1] = 1.0 - n[1] * n[1]; b[2] = -n[2] * n[1];
    norm3(b);
}
void hs_slope_point(const double n[3], double d, double dy, double u, double v, double out, double p[3]) {
    double h[3], b[3];
    hs_slope_frame(n, h, b);
    const double t = d - n[1] * dy + out;   /* (p - (0, dy, 0)).n */
    for (int k = 0; k < 3; ++k) p[k] = h[k] * u + b[k] * v + n[k] * t;
    p[1] += dy;
}

/* HM6d2: the patches recorded on this slope (home_roof_wear.c: whole tiles on the covering's own grid, placed whole on the
 * slope): each piece a face of its own 6 mm proud, shaded as the covering (tmpl: one of its faces as emitted), marked STAIN,
 * its kind in its weight (newer tiles 1, a slipped tile's hole 0.5) */
static void roof_patches(Ctx *C, const Solid *s, const SPlane *pl, const HShellFace *tmpl) {
    for (int pi = 0; pi < C->npatch; ++pi) {
        HsPatch *r = &C->patch[pi];
        if (r->done || r->vol != s->vol || r->unit != s->unit) continue;
        if (fabs(r->n[0] - pl->n[0]) + fabs(r->n[1] - pl->n[1]) + fabs(r->n[2] - pl->n[2]) > 0.003 || fabs(r->d - pl->d) > 0.005) continue;
        r->done = 1;
        for (int k = 0; k < r->nq; ++k) {
            HShellFace g = *tmpl;
            g.n = 4;
            g.wear = (uint8_t)((tmpl->wear & ~(HOUSE_SURF_STREET)) | HOUSE_SURF_STAIN);
            g.tag = 0;
            const double cu[4] = { r->q[k][0], r->q[k][1], r->q[k][1], r->q[k][0] }, cv[4] = { r->q[k][2], r->q[k][2], r->q[k][3], r->q[k][3] };
            SPoly Q;
            Q.n = 4;
            for (int q = 0; q < 4; ++q) hs_slope_point(r->n, r->d, r->dy, cu[q], cv[q], 0.006, Q.p[q]);
            int rev = poly_area2(&Q, r->n) < 0.0;
            for (int q = 0; q < 4; ++q) {
                const int j = rev ? 3 - q : q;
                for (int c = 0; c < 3; ++c) g.p[q][c] = (float)Q.p[j][c];
                g.uv[q][0] = (float)cu[j]; g.uv[q][1] = (float)cv[j];
                g.wgt[q] = (int8_t)(r->kind == HRP_NEW ? 127 : 64);
            }
            C->fn(C->ctx, &g);
            C->st.faces++;
            C->st.tris += 2;
        }
    }
}

static void emit_piece(Ctx *C, const Solid *s, int surf, const SPoly *P, const double *n, double u0, double ulen, HShellFace *tmpl) {
    HShellFace f;
    memset(&f, 0, sizeof(f));
    const int unit = s->unit >= 0 ? s->unit : 0;
    const double dy = C->dy ? C->dy[unit] : 0.0;
    f.n = P->n < HSH_MAXV ? P->n : HSH_MAXV;
    f.surf = (uint8_t)surf;
    f.unit = (int8_t)unit;
    for (int k = 0; k < 3; ++k) f.nrm[k] = (float)n[k];
    switch (surf) {
    case HF_ROOF:    f.finish = s->roofFin; f.colour = s->roofCol; break;
    case HF_FLAT:    f.finish = C->fin[unit].flat; f.colour = C->fin[unit].flatCol; break;
    case HF_SOFFIT: case HF_FASCIA: case HF_TRIM: case HF_CEILING: f.colour = s->trimCol; break;
    case HF_DOOR:    f.colour = C->fin[unit].doorCol; break;
    case HF_GLASS:   f.colour = s->trimCol; f.finish = s->stair ? s->stair : (uint8_t)home_window_dress(C->g); break;   /* HM6b: its dressing (HM8a: a stair pane's stairwell) */
    case HF_GARAGE:  f.colour = C->fin[unit].garageCol; break;
    case HF_STEP:    f.finish = s->stepFin; break;
    default:         f.finish = s->wallFin; f.colour = s->wallCol; break;
    }
    if (surf == HF_GLASS || surf == HF_DOOR || surf == HF_GARAGE || surf == HF_SIGN) f.aux = s->aux;   /* (HM8b2: a sign's tubes) */
    /* the uv frame */
    double h[3] = { n[2], 0.0, -n[0] }, b[3];
    const int vertical = fabs(n[1]) < 0.05, flat = fabs(n[1]) > 0.95;
    norm3(h);
    b[0] = -n[0] * n[1]; b[1] = 1.0 - n[1] * n[1]; b[2] = -n[2] * n[1];
    norm3(b);
    const int opening = surf == HF_GLASS || surf == HF_DOOR || surf == HF_GARAGE;
    for (int q = 0; q < f.n; ++q) {
        const double *p = P->p[q];
        double y = p[1] - dy;
        f.p[q][0] = (float)p[0]; f.p[q][1] = (float)p[1]; f.p[q][2] = (float)p[2];
        if (opening) {
            const double r[3] = { p[0] - s->o[0], p[1] - s->o[1], p[2] - s->o[2] };
            f.uv[q][0] = (float)dot3(r, s->t); f.uv[q][1] = (float)r[1];
        } else if (flat) {
            f.uv[q][0] = (float)p[0]; f.uv[q][1] = (float)p[2];
        } else if (vertical) {
            f.uv[q][0] = (float)(dot3(p, h) - u0); f.uv[q][1] = (float)y;
        } else {
            const double pp[3] = { p[0], y, p[2] };
            f.uv[q][0] = (float)dot3(pp, h); f.uv[q][1] = (float)dot3(pp, b);
        }
    }
    /* HM5b2d: the house's own walls (its volumes' and their openings': not an insertion's, a boundary's, a kiosk's,
     * vol -1) take its street face, its lower zone and its render's spalling (house_surf.h HOUSE_AUX_ZONE on); near,
     * aux is otherwise unused there */
    /* (HM10b2a: and walls clad in the street face's finish all round, the concrete front's bay: its stone plinth with the
     * rest) */
    const HFinish *of = &C->fin[unit];
    if ((surf == HF_WALL || surf == HF_REVEAL) && s->vol >= 0 &&
        ((s->wallFin == of->wall && s->wallCol == of->wallCol) || (of->frontFin != 255 && s->wallFin == of->frontFin && s->wallCol == of->frontCol))) {
        const HFinish *uf = of;
        const int street = vertical && n[2] < -0.7;
        if (uf->frontFin != 255 && street && surf == HF_WALL) {
            f.finish = uf->frontFin; f.colour = uf->frontCol;
            if (C->lod == HSH_NEAR) f.aux |= (uint32_t)fmin(127.0, ulen * 4.0 + 0.5) << HOUSE_AUX_FLEN;
        }
        if (C->lod == HSH_NEAR) {
            if (uf->zoneFin != 255 && uf->zoneTop > 0.0f && (!uf->zoneFront || street))
                f.aux |= (uint32_t)(uf->zoneFin + 1) << HOUSE_AUX_ZONE | (uint32_t)(uf->zoneCol & 31u) << HOUSE_AUX_ZCOL |
                         (uint32_t)fmin(511.0, uf->zoneTop / 0.02 + 0.5) << HOUSE_AUX_ZTOP;
            if (uf->spall) f.aux |= (uint32_t)(uf->spall & 7u) << HOUSE_AUX_SPALL | (uint32_t)(uf->under & 1u) << HOUSE_AUX_UNDER;
        }
    }
    if (C->lod == HSH_FAR) {
        f.aux |= HOUSE_AUX_FAR;
        if (surf == HF_WALL && vertical && s->aux) {
            /* (HM9a1: a block's in 2 dm, 9 bits, its storeys' top bit over them) */
            const uint32_t len = (s->aux & HOUSE_AUX_BLOCK) ? (uint32_t)fmin(511.0, ulen * 5.0 + 0.5) : (uint32_t)fmin(1023.0, ulen * 10.0 + 0.5);
            f.aux |= s->aux | HOUSE_AUX_WINDOWS | len << HOUSE_AUX_LENGTH;
        }
    }
    /* HM6d1: its unit's upkeep, and whether it looks at the street (house_surf.h HOUSE_SURF_*) */
    const int up = home_upkeep(C->g, unit);
    f.wear = (uint8_t)(up << HOUSE_SURF_UPKEEP);
    if (vertical && (n[2] < -0.7 || home_lockup(C->g)) && !s->neg) f.wear |= HOUSE_SURF_STREET;   /* (HM7b3: a lock-up's every wall) */
    if (tmpl) *tmpl = f;
    C->fn(C->ctx, &f);
    C->st.faces++;
    C->st.tris += f.n - 2;
    if (C->kit && surf == HF_WALL && vertical && !s->neg && s->vol >= 0) sill_stains(C, &f, P, n, h, u0, dy, up);
}

/* Every face of every solid, less the others. */
static void emit_all(Ctx *C) {
    SPoly face, tmp;
    /* (HM11) the solids each one's faces may meet, in order: those whose boxes come within 0.02 of its own (a face lies
     * in its solid's box, and each face is tested again against them within 0.01 below), so a row of hundreds of solids
     * tests each pair once, not once a face; the same cuts in the same order */
    int *cand = (int *)malloc(sizeof(int) * (size_t)(C->ns ? C->ns : 1));
    if (!cand) abort();
    for (int si = 0; si < C->ns; ++si) {
        const Solid *s = &C->s[si];
        if (!s->live) continue;
        int nc = 0;
        for (int ti = 0; ti < C->ns; ++ti) {
            const Solid *T = &C->s[ti];
            if (ti != si && T->live && !(s->neg && !T->neg) && boxes_meet(s->mn, s->mx, T->mn, T->mx, 0.02)) cand[nc++] = ti;
        }
        for (int i = 0; i < s->np; ++i) {
            if (s->surf[i] == NOFACE || !solid_face(s, i, &face, &tmp)) continue;
            double n[3] = { s->pl[i].n[0], s->pl[i].n[1], s->pl[i].n[2] };
            /* a far wall's windows are spread along the whole face, before it is cut */
            double h[3] = { n[2], 0.0, -n[0] }, u0 = 1e30, u1 = -1e30;
            norm3(h);
            for (int q = 0; q < face.n; ++q) { const double u = dot3(face.p[q], h); u0 = fmin(u0, u); u1 = fmax(u1, u); }
            Solid sw = *s;
            if (s->noWin[i]) sw.aux = 0;
            if (!s->neg && s->surf[i] == HF_GLASS && fabs(n[1]) < 0.05) {
                /* glass on a solid's face (HM5c2: an insertion's): a pane the whole face, its uv from its lower left corner
                 * across (-n.z, n.x) as an opening's are, its size in its aux */
                const double t[3] = { -n[2], 0.0, n[0] };
                double a0 = 1e30, a1 = -1e30, y0 = 1e30, y1 = -1e30;
                for (int q = 0; q < face.n; ++q) {
                    const double a = dot3(face.p[q], t);
                    a0 = fmin(a0, a); a1 = fmax(a1, a); y0 = fmin(y0, face.p[q][1]); y1 = fmax(y1, face.p[q][1]);
                }
                sw.o[0] = a0 * t[0]; sw.o[1] = y0; sw.o[2] = a0 * t[2];
                memcpy(sw.t, t, sizeof(t));
                sw.aux = (s->aux & ~(1023u << HOUSE_AUX_W | 1023u << HOUSE_AUX_H)) | (opening_aux(a1 - a0, y1 - y0, 0) & (1023u << HOUSE_AUX_W | 1023u << HOUSE_AUX_H));
            }
            if (s->neg) {
                /* an opening's face, turned in, inside its host */
                for (int q = 0; q < face.n / 2; ++q) {
                    double t3[3];
                    memcpy(t3, face.p[q], sizeof(t3));
                    memcpy(face.p[q], face.p[face.n - 1 - q], sizeof(t3));
                    memcpy(face.p[face.n - 1 - q], t3, sizeof(t3));
                }
                for (int k = 0; k < 3; ++k) n[k] = -n[k];
                const Solid *H = &C->s[s->host];
                for (int j = 0; j < H->np && face.n >= 3; ++j) {
                    clip_poly(&face, H->pl[j].n, H->pl[j].d, 1.0, &tmp);
                    face = tmp;
                }
                poly_weld(&face);
                if (!poly_ok(&face, n)) continue;
            }
            int np = 1;
            C->piece[0] = face;
            double fmn[3] = { 1e30, 1e30, 1e30 }, fmx[3] = { -1e30, -1e30, -1e30 };
            for (int q = 0; q < face.n; ++q)
                for (int k = 0; k < 3; ++k) { fmn[k] = fmin(fmn[k], face.p[q][k]); fmx[k] = fmax(fmx[k], face.p[q][k]); }
            for (int c = 0; c < nc && np; ++c) {
                const int ti = cand[c];
                const Solid *T = &C->s[ti];
                if (!boxes_meet(fmn, fmx, T->mn, T->mx, 0.01)) continue;
                int nn = 0;
                for (int p = 0; p < np && nn < C->maxPieces; ++p)
                    nn += subtract(&C->piece[p], n, T, ti < si, s->neg && T->neg, C->next + nn, C->maxPieces - nn, &tmp);
                SPoly *sw2 = C->piece; C->piece = C->next; C->next = sw2;
                np = nn;
            }
            HShellFace tmpl;
            for (int p = 0; p < np; ++p) emit_piece(C, &sw, s->surf[i], &C->piece[p], n, u0, u1 - u0, &tmpl);
            /* HM6d2: a roof's patches, on the slope they were placed on whole */
            if (np > 0 && C->kit && C->npatch && s->surf[i] == HF_ROOF && !s->neg) roof_patches(C, s, &s->pl[i], &tmpl);
            /* HM6d1: graffiti on a street-facing wall, placed whole (wall_tags) */
            if (np > 0 && C->kit && s->surf[i] == HF_WALL && !s->neg && fabs(n[1]) < 0.05 && (n[2] < -0.7 || home_lockup(C->g) || home_block(C->g)))
                wall_tags(C, si, &tmpl, &face, n, h, u0);
            /* HM9a3: a brutalist block's slogan, on the wall it was placed on */
            if (np > 0 && C->kit && C->slogan.on == 1 && s->surf[i] == HF_WALL && !s->neg && fabs(n[1]) < 0.05)
                slogan_face(C, &tmpl, &face, n, h, u0);
        }
    }
    free(cand);
}

/* ---------------------------------------------------------------------------
 * The house
 * ------------------------------------------------------------------------- */

static void foot_of(const float (*q)[2], int n, Foot *F) {
    double cx = 0.0, cz = 0.0;
    F->n = n;
    for (int i = 0; i < n; ++i) { F->p[i][0] = q[i][0]; F->p[i][1] = q[i][1]; cx += q[i][0] / n; cz += q[i][1] / n; }
    for (int i = 0; i < n; ++i) {
        const double *a = F->p[i], *b = F->p[(i + 1) % n];
        double mx = b[1] - a[1], mz = -(b[0] - a[0]);
        const double l = sqrt(mx * mx + mz * mz);
        if (l < 1e-9) { F->m[i][0] = F->m[i][1] = 0.0; continue; }
        mx /= l; mz /= l;
        if (mx * (0.5 * (a[0] + b[0]) - cx) + mz * (0.5 * (a[1] + b[1]) - cz) < 0.0) { mx = -mx; mz = -mz; }
        F->m[i][0] = mx; F->m[i][1] = mz;
    }
}

/* The roof plane over eaves edge e: y <= E + t * (distance in from the edge). */
static void eaves_plane(const Roof *R, int e, double off, double out[4]);
void hs_eaves_plane(const Roof *R, int e, double off, double out[4]) { eaves_plane(R, e, off, out); }
static void eaves_plane(const Roof *R, int e, double off, double out[4]) {
    const double mx = R->F.m[e][0], mz = R->F.m[e][1], a = mx * R->F.p[e][0] + mz * R->F.p[e][1];
    double n[3] = { R->t * mx, 1.0, R->t * mz };
    const double l = sqrt(dot3(n, n));
    out[0] = n[0] / l; out[1] = n[1] / l; out[2] = n[2] / l;
    out[3] = (R->E + off + R->t * a) / l;
}

/* The horizontal half-space where eaves plane e lies at or under plane f (their hip or ridge). */
static void under_plane(const Roof *R, int e, int f, double out[4]) {
    const double ae = R->F.m[e][0] * R->F.p[e][0] + R->F.m[e][1] * R->F.p[e][1];
    const double af = R->F.m[f][0] * R->F.p[f][0] + R->F.m[f][1] * R->F.p[f][1];
    double n[3] = { R->t * (R->F.m[f][0] - R->F.m[e][0]), 0.0, R->t * (R->F.m[f][1] - R->F.m[e][1]) };
    const double l = sqrt(dot3(n, n));
    if (l < 1e-9) { out[0] = out[1] = out[2] = 0.0; out[3] = 1.0; return; }
    out[0] = n[0] / l; out[1] = 0.0; out[2] = n[2] / l;
    out[3] = R->t * (af - ae) / l;
}

static void add_plane4(Solid *s, const double *p4, int surf) {
    if (s->np >= MAXP || (p4[0] == 0.0 && p4[1] == 0.0 && p4[2] == 0.0)) return;
    SPlane *p = &s->pl[s->np];
    p->n[0] = p4[0]; p->n[1] = p4[1]; p->n[2] = p4[2]; p->d = p4[3];
    s->surf[s->np] = (uint8_t)surf;
    s->noWin[s->np] = 0;
    s->np++;
}

/* A vertical plane along footprint edge e, pushed out by off. */
static void edge_plane(Solid *s, const Foot *F, int e, double off, int surf) {
    const double mx = F->m[e][0], mz = F->m[e][1];
    plane_at(s, mx, 0.0, mz, F->p[e][0] + mx * off, 0.0, F->p[e][1] + mz * off, surf);
}

static int edge_along_x(const Foot *F, int e) { return fabs(F->m[e][1]) > fabs(F->m[e][0]); }
static int side_of(const Foot *F, int e) {   /* HSIDE_* of an edge (by its normal) */
    const double mx = F->m[e][0], mz = F->m[e][1];
    return fabs(mx) > fabs(mz) ? (mx < 0.0 ? HSIDE_W : HSIDE_E) : (mz < 0.0 ? HSIDE_S : HSIDE_N);
}

static int habitable(const HVol *v) { return (v->role <= HV_EXTENSION || v->role == HV_OUTRIGGER || v->role == HV_BAY) && !home_carport(v); }

/* A far body's walls' window rhythm (house_surf.h), or 0 for a garage or a porch. */
static uint32_t window_rhythm(const HGraph *g, const HVol *v) {
    if (!habitable(v) || (v->role == HV_WING && v->kind == HWING_GARAGE)) return 0;
    const uint32_t sh = (uint32_t)fmax(0.0, fmin(127.0, (g->storeyH - 2.0f) * 100.0f + 0.5f));
    const uint32_t pl = (uint32_t)fmax(0.0, fmin(255.0, g->plinth * 100.0f + 0.5f));
    return sh << HOUSE_AUX_STOREYH | pl << HOUSE_AUX_PLINTH | (uint32_t)((v->storeys > 0 ? v->storeys - 1 : 0) & 3) << HOUSE_AUX_STOREYS;
}

uint32_t hs_window_rhythm(const HGraph *g, const HVol *v) { return window_rhythm(g, v); }

/* HM10b4b: the craftsman's design 5's rounded hip corner (Roof.cone): facet k of n's chord's ends on the eaves' line, its apex
 * over the centre on the hip, and its plane (the covering's top, lowered by off plumb) */
#define CONE_N     8
#define CONE_N_FAR 4
static void cone_q(const Roof *R, int k, int n, double q[2]) {
    const double a = 0.5 * PI_D * k / n;
    q[0] = R->ccx + R->co * R->cr * cos(a); q[1] = R->ccz - R->cr * sin(a);
}
static void cone_plane(const Roof *R, int k, int n, double off, double out[4]) {
    double qa[2], qb[2];
    cone_q(R, k, n, qa); cone_q(R, k + 1, n, qb);
    const double y0 = R->E - R->ov * R->t, yA = y0 + R->cr * R->t;
    const double u[3] = { qa[0] - R->ccx, y0 - yA, qa[1] - R->ccz }, w[3] = { qb[0] - R->ccx, y0 - yA, qb[1] - R->ccz };
    double nv[3] = { u[1] * w[2] - u[2] * w[1], u[2] * w[0] - u[0] * w[2], u[0] * w[1] - u[1] * w[0] };
    if (nv[1] < 0.0) { nv[0] = -nv[0]; nv[1] = -nv[1]; nv[2] = -nv[2]; }
    const double l = sqrt(dot3(nv, nv));
    out[0] = nv[0] / l; out[1] = nv[1] / l; out[2] = nv[2] / l;
    out[3] = out[0] * R->ccx + out[1] * yA + out[2] * R->ccz + off * out[1];
}
/* ...every facet's plane on s (a body's, the eave block's: the facets bound the roof everywhere, its corner the cone's) */
static void cone_planes(Solid *s, const Roof *R, int n, double off, int surf) {
    for (int k = 0; k < n; ++k) {
        double p4[4];
        cone_plane(R, k, n, off, p4);
        add_plane4(s, p4, surf);
    }
}

/* The volume's body: its walls up to its roof's planes, from yb (ground, or a porch's eaves: its attic). */
static int add_body(Ctx *C, const HVol *v, int vi, int unit, const Roof *R, double yb, int ceiling) {
    Solid *s = solid_new(C, unit, vi, 0);
    s->kind = SK_BODY;
    const int far = C->lod == HSH_FAR;
    for (int e = 0; e < R->W.n; ++e) {
        edge_plane(s, &R->W, e, 0.0, v->role == HV_PORCH ? HF_TRIM : HF_WALL);
        s->noWin[s->np - 1] = (uint8_t)(R->cut[e] || R->role[e] == ER_HIGH || R->role[e] == ER_EXT);
    }
    /* a roof extended into its parent: its body runs in too, out of sight */
    for (int e = 0; e < R->F.n; ++e)
        if (R->role[e] == ER_EXT) { s->np = 0; break; }
    if (s->np == 0)
        for (int e = 0; e < R->F.n; ++e) {
            edge_plane(s, &R->F, e, 0.0, v->role == HV_PORCH ? HF_TRIM : HF_WALL);
            s->noWin[s->np - 1] = (uint8_t)(R->cut[e] || R->role[e] == ER_HIGH || R->role[e] == ER_EXT);
        }
    plane_at(s, 0, -1, 0, 0, yb, 0, ceiling ? HF_CEILING : NOFACE);
    if (R->kind == HR_FLAT) {
        const double top = far && v->parapet == 2 ? v->top : R->E;
        plane_at(s, 0, 1, 0, 0, top, 0, v->parapet == 2 || far ? HF_FLAT : NOFACE);
    } else {
        for (int e = 0; e < R->F.n; ++e) {
            if (R->role[e] != ER_EAVES) continue;
            double p4[4];
            eaves_plane(R, e, 0.0, p4);
            add_plane4(s, p4, far ? HF_ROOF : NOFACE);
        }
        if (R->cone) cone_planes(s, R, far ? CONE_N_FAR : CONE_N, 0.0, far ? HF_ROOF : NOFACE);   /* (HM10b4b) */
    }
    if (far) s->aux = window_rhythm(C->g, v);
    return (int)(s - C->s);
}

/* A slab of a row's main cut to its unit's slice. */
static void slab_cut(Solid *s, const Roof *R) {
    if (R->cx0 > -1e29) plane_at(s, -1, 0, 0, R->cx0, 0, 0, R->cutSurf);
    if (R->cx1 < 1e29) plane_at(s, 1, 0, 0, R->cx1, 0, 0, R->cutSurf);
}

/* HM10b4b: the craftsman's design 5's eaves boxed over a flat soffit: a block from the soffit up under the slabs (far, its top
 * the covering) over the whole eaves' outline, its corner the cone's; near, the cone's covering in wedges between its facets'
 * chords (their fascias) */
static void cone_eaves(Ctx *C, int vi, int unit, const Roof *R) {
    const int far = C->lod == HSH_FAR, n = far ? CONE_N_FAR : CONE_N;
    const double y0 = R->E - R->ov * R->t, yA = y0 + R->cr * R->t;
    Solid *s = solid_new(C, unit, vi, 0);
    s->kind = SK_SLAB;
    for (int e = 0; e < R->F.n; ++e) {
        edge_plane(s, &R->F, e, R->ext[e], far ? HF_FASCIA : NOFACE);
        double p4[4];
        eaves_plane(R, e, far ? 0.0 : -SLAB_T, p4);
        add_plane4(s, p4, far ? HF_ROOF : NOFACE);
    }
    cone_planes(s, R, n, far ? 0.0 : -SLAB_T, far ? HF_ROOF : NOFACE);
    plane_at(s, 0, -1, 0, 0, y0 - SLAB_T, 0, HF_SOFFIT);
    slab_cut(s, R);
    if (far) return;
    for (int k = 0; k < n; ++k) {
        double qa[2], qb[2], p4[4];
        cone_q(R, k, n, qa); cone_q(R, k + 1, n, qb);
        Solid *w = solid_new(C, unit, vi, 0);
        w->kind = SK_SLAB;
        cone_plane(R, k, n, 0.0, p4); add_plane4(w, p4, HF_ROOF);
        cone_plane(R, k, n, -SLAB_T, p4); p4[0] = -p4[0]; p4[1] = -p4[1]; p4[2] = -p4[2]; p4[3] = -p4[3]; add_plane4(w, p4, NOFACE);
        /* its fascia along the chord, out; its sides the radials through the apex, out of the wedge */
        const double cx = 0.5 * (qa[0] + qb[0]), cz = 0.5 * (qa[1] + qb[1]);
        double fx = qb[1] - qa[1], fz = -(qb[0] - qa[0]);
        if (fx * (cx - R->ccx) + fz * (cz - R->ccz) < 0.0) { fx = -fx; fz = -fz; }
        plane_at(w, fx, 0, fz, qa[0], 0, qa[1], HF_FASCIA);
        for (int j = 0; j < 2; ++j) {
            const double *q = j ? qb : qa;
            double rx = -(q[1] - R->ccz), rz = q[0] - R->ccx;
            if (rx * (cx - R->ccx) + rz * (cz - R->ccz) > 0.0) { rx = -rx; rz = -rz; }
            plane_at(w, rx, 0, rz, R->ccx, 0, R->ccz, NOFACE);
        }
        (void)yA;
    }
}

/* The roof's slabs: one a pitched plane (its covering, soffit, fascia and verges), or a flat one's. */
static void add_slabs(Ctx *C, const HVol *v, int vi, int unit, const Roof *R) {
    if (R->cone && R->kind != HR_FLAT) cone_eaves(C, vi, unit, R);   /* (HM10b4b: design 5's) */
    if (C->lod == HSH_FAR) return;
    if (R->kind == HR_FLAT) {
        if (v->parapet == 2) return;   /* a deck inside its parapets (add_parapets) */
        /* HM10b2a: a steel stack's roof (the triple-decker's panel 3): a cast slab cantilevered past its front and free side */
        float cx0, cz0, cx1;
        if (v->role == HV_PORCH && home_porch_stack(v) && home_stack_cant(C->g, v->unit, &cx0, &cz0, &cx1)) {
            Solid *s = solid_new(C, unit, vi, 0);
            s->kind = SK_SLAB;
            /* (HM10b2b: the tower's design's (6) thicker, TD2's 0.35, in its precast's tone) */
            const int td6 = home_unit_design(C->g, v->unit) == 6;
            box_planes(s, cx0, v->top - (td6 ? STACK_SLAB_C : STACK_SLAB_S), cz0, cx1, v->top, v->z1 + EPS_S, HF_WALL, HF_FLAT, HF_WALL);
            s->wallFin = HW_CONCRETE; s->wallCol = (uint8_t)((td6 ? home_td_precast(C->g, v->unit) : C->fin[unit].wallCol) & 7u);
            return;
        }
        Solid *s = solid_new(C, unit, vi, 0);
        s->kind = SK_SLAB;
        /* (HM5n3b2: a concrete stack's roof a cast slab, its edges and soffit concrete) */
        const int conc = v->role == HV_PORCH && home_porch_stack(v) && home_stack_concrete(C->g, v->unit);
        /* (HM10b4a2: the craftsman's design 6's eave slab: precast, CR6_EAVE_T thick from CR6_EAVE_DOWN under the eaves, flush
         * with the end wall at the box's end) */
        const int c6 = v->role == HV_MAIN && v->unit < C->g->nunit ? home_cr6_side(C->g, v->unit) : 0;
        for (int e = 0; e < R->F.n; ++e) {
            const int sd = side_of(&R->F, e);
            double off = R->role[e] == ER_HIGH || R->role[e] == ER_EXT ? R->ext[e] : R->ov;
            if (c6 && (sd == HSIDE_E || sd == HSIDE_W) && (sd == HSIDE_E) == (c6 > 0)) off = 0.0;
            edge_plane(s, &R->F, e, off, R->role[e] == ER_HIGH || R->role[e] == ER_EXT ? NOFACE : conc || c6 ? HF_WALL : HF_FASCIA);
        }
        slab_cut(s, R);
        plane_at(s, 0, 1, 0, 0, v->top, 0, HF_FLAT);
        plane_at(s, 0, -1, 0, 0, c6 ? R->E - CR6_EAVE_DOWN : conc ? fmin(R->E, v->top - STACK_SLAB_C) : R->E, 0, conc || c6 ? HF_WALL : HF_SOFFIT);   /* (HM10: 0.3 m edges) */
        if (conc) { s->wallFin = HW_CONCRETE; s->wallCol = STACK_CONC; }
        if (c6) { s->wallFin = HW_CONCRETE; s->wallCol = home_cr6_precast(C->g, v->unit); for (int q = 0; q < s->np; ++q) s->noWin[q] = 1; }
        return;
    }
    for (int e = 0; e < R->F.n; ++e) {
        if (R->role[e] != ER_EAVES) continue;
        /* (HM10b4b: the craftsman's design 3's slope on its block's side in two: in front of the block's back cut at its inner
         * face, behind it whole; their cut faces fascias where they show past the block) */
        HCr3 a3;
        const int split = R->kze1 == e + 1 && v->role == HV_MAIN && v->unit < C->g->nunit && home_cr3_u(C->g, v->unit, &a3);
        /* (and design 4's in three: in front of the dormer, under it cut at the end wall, behind it) */
        HCr4 a4;
        const int split4 = !split && R->kze1 == e + 1 && v->role == HV_MAIN && v->unit < C->g->nunit && home_cr4_u(C->g, v->unit, &a4);
        for (int part = 0; part < (split ? 2 : split4 ? 3 : 1); ++part) {
            Solid *s = solid_new(C, unit, vi, 0);
            s->kind = SK_SLAB;
            double p4[4];
            eaves_plane(R, e, 0.0, p4);
            add_plane4(s, p4, HF_ROOF);
            eaves_plane(R, e, -SLAB_T, p4);
            p4[0] = -p4[0]; p4[1] = -p4[1]; p4[2] = -p4[2]; p4[3] = -p4[3];
            add_plane4(s, p4, HF_SOFFIT);
            edge_plane(s, &R->F, e, R->ext[e], HF_FASCIA);   /* R->ov, but none over a neighbour's (roof_of) */
            for (int f = 0; f < R->F.n; ++f) {
                if (f == e) continue;
                if (R->role[f] == ER_EAVES) { under_plane(R, e, f, p4); add_plane4(s, p4, NOFACE); }
                else edge_plane(s, &R->F, f, R->ext[f], R->role[f] == ER_VERGE ? HF_FASCIA : NOFACE);
            }
            slab_cut(s, R);
            if (split && part == 0) {
                plane_at(s, a3.o, 0, 0, a3.xb, 0, 0, HF_FASCIA);
                plane_at(s, 0, 0, 1, 0, 0, a3.zb, NOFACE);
            } else if (split) plane_at(s, 0, 0, -1, 0, 0, a3.zb, HF_FASCIA);
            if (split4 && part == 0) plane_at(s, 0, 0, 1, 0, 0, a4.dz0, HF_FASCIA);
            else if (split4 && part == 1) {
                plane_at(s, 0, 0, -1, 0, 0, a4.dz0, NOFACE);
                plane_at(s, 0, 0, 1, 0, 0, a4.dz1, NOFACE);
                plane_at(s, a4.o, 0, 0, a4.xe, 0, 0, NOFACE);
            } else if (split4) plane_at(s, 0, 0, -1, 0, 0, a4.dz1, HF_FASCIA);
            /* (HM10b4b: design 5's front and o's slopes stopped at the cone's radials) */
            if (R->cone && side_of(&R->F, e) == HSIDE_S) plane_at(s, R->co, 0, 0, R->ccx, 0, 0, NOFACE);
            else if (R->cone && side_of(&R->F, e) == (R->co > 0.0 ? HSIDE_E : HSIDE_W)) plane_at(s, 0, 0, -1, 0, 0, R->ccz, NOFACE);
        }
    }
}

/* Whether the unit across a row's party wall (the slice's cut edge e) stands lower: the deck's edge there wants a
 * parapet of its own (an unevenly built flat row, HM5e1). */
static int cut_over_lower(const Ctx *C, int vi, int unit, const Roof *R, int e) {
    const HGraph *g = C->g;
    const int side = side_of(&R->W, e), nb = side == HSIDE_W ? unit - 1 : side == HSIDE_E ? unit + 1 : -1;
    if (nb < 0 || nb >= g->nunit) return 0;
    HVol a, b;
    const HVol *va = home_unit_vol(g, vi, unit, &a), *vb = home_unit_vol(g, vi, nb, &b);
    const double da = C->dy ? C->dy[unit] : 0.0, db = C->dy ? C->dy[nb] : 0.0;
    return vb->top + db < va->eaves + da - 0.05;
}

/* The sheets' crenellations (HM5e1: the courtyard house's and the Middle East's villa's parapets): merlons along the
 * coping of parapet edge e, 0.4 m square in section, a crenel of the same between, the street's front and its ends. */
static void add_merlons(Ctx *C, int vi, int unit, const Roof *R, int e, double top) {
    const double mx = R->W.m[e][0], mz = R->W.m[e][1], ex = -mz, ez = mx;
    const double *a = R->W.p[e], *b = R->W.p[(e + 1) % R->W.n];
    const double sa = ex * a[0] + ez * a[1], sb = ex * b[0] + ez * b[1], at = mx * a[0] + mz * a[1];
    const double s0 = fmin(sa, sb), s1 = fmax(sa, sb), L = s1 - s0;
    const int n = (int)floor((L + 0.4) / 0.8);
    if (n < 2) return;
    const double pitch = (L - 0.4) / (n - 1);
    for (int k = 0; k < n; ++k) {
        const double c = s0 + 0.2 + pitch * k;
        Solid *s = solid_new(C, unit, vi, 0);
        plane_at(s, mx, 0, mz, mx * at, 0, mz * at, HF_WALL);
        s->noWin[s->np - 1] = 1;
        plane_at(s, -mx, 0, -mz, mx * (at - PARAPET_W), 0, mz * (at - PARAPET_W), HF_WALL);
        s->noWin[s->np - 1] = 1;
        plane_at(s, ex, 0, ez, ex * (c + 0.2), 0, ez * (c + 0.2), HF_WALL);
        s->noWin[s->np - 1] = 1;
        plane_at(s, -ex, 0, -ez, ex * (c - 0.2), 0, ez * (c - 0.2), HF_WALL);
        s->noWin[s->np - 1] = 1;
        plane_at(s, 0, 1, 0, 0, top + 0.4, 0, HF_COPING);
        plane_at(s, 0, -1, 0, 0, top - 0.02, 0, NOFACE);
    }
}
static int style_crenellated(int style) { return style == HS_COURTYARD || style == HS_MENA_VILLA; }

/* Parapets round a flat roof's deck (and a georgian front's), their copings on top. sliced: a row's main cut to a
 * unit (its cut edges over a lower neighbour take a parapet too). */
int hs_balustraded(const Ctx *C, const HVol *v) { return C->kit && v->parapet == 1 && C->g->style == HS_GEORGIAN; }
static void add_parapets(Ctx *C, const HVol *v, int vi, int unit, const Roof *R, int sliced) {
    if (C->lod == HSH_FAR) return;
    const int bal = hs_balustraded(C, v);   /* HM5d1: the kit's balustrade on a base, between piers */
    for (int e = 0; e < R->W.n; ++e) {
        if (v->parapet == 1 && side_of(&R->W, e) != HSIDE_S) continue;
        if (v->parapet != 1 && (v->roof != HR_FLAT || v->parapet != 2)) return;
        if ((R->cut[e] && !(sliced && v->parapet == 2 && cut_over_lower(C, vi, unit, R, e))) || R->role[e] == ER_HIGH || R->role[e] == ER_EXT) continue;
        Solid *s = solid_new(C, unit, vi, 0);
        edge_plane(s, &R->W, e, 0.0, HF_WALL);
        s->noWin[s->np - 1] = 1;
        const double mx = R->W.m[e][0], mz = R->W.m[e][1];
        plane_at(s, -mx, 0.0, -mz, R->W.p[e][0] - mx * PARAPET_W, 0.0, R->W.p[e][1] - mz * PARAPET_W, HF_WALL);
        s->noWin[s->np - 1] = 1;
        for (int f = 0; f < R->W.n; ++f) {
            if (f == e || fabs(R->W.m[f][0] * mx + R->W.m[f][1] * mz) >= 0.5) continue;
            edge_plane(s, &R->W, f, 0.0, HF_WALL);
            s->noWin[s->np - 1] = 1;
        }
        const double top = v->parapet == 1 ? R->E + (bal ? BAL_BASE : 0.8) : v->top;
        plane_at(s, 0, 1, 0, 0, top, 0, HF_COPING);
        if (bal) {
            plane_at(s, 0, -1, 0, 0, R->E - 0.3, 0, NOFACE);   /* (s is not touched past here: the piers may move the array) */
            /* its piers, at the slice's ends (half a pier each side of a party wall), capped */
            for (int f = 0; f < R->W.n; ++f) {
                if (f == e || fabs(R->W.m[f][0] * mx + R->W.m[f][1] * mz) >= 0.5) continue;
                const double w = R->cut[f] ? BAL_PIER : BAL_PIER_END;
                const double fx = R->W.m[f][0], fz = R->W.m[f][1], fat = fx * R->W.p[f][0] + fz * R->W.p[f][1];
                for (int c = 0; c < 2; ++c) {
                    Solid *p = solid_new(C, unit, vi, 0);
                    edge_plane(p, &R->W, e, 0.0, HF_WALL);
                    p->noWin[p->np - 1] = 1;
                    plane_at(p, -mx, 0.0, -mz, R->W.p[e][0] - mx * PARAPET_W, 0.0, R->W.p[e][1] - mz * PARAPET_W, HF_WALL);
                    p->noWin[p->np - 1] = 1;
                    edge_plane(p, &R->W, f, 0.0, R->cut[f] ? NOFACE : HF_WALL);
                    p->noWin[p->np - 1] = 1;
                    plane_at(p, -fx, 0.0, -fz, fx * (fat - w), 0.0, fz * (fat - w), HF_WALL);
                    p->noWin[p->np - 1] = 1;
                    if (c == 0) {   /* the pier */
                        plane_at(p, 0, 1, 0, 0, R->E + 0.8, 0, NOFACE);
                        plane_at(p, 0, -1, 0, 0, top - 0.01, 0, NOFACE);
                    } else {        /* its cap, 3 cm proud all round but the party wall */
                        p->np = 0;
                        edge_plane(p, &R->W, e, 0.03, HF_COPING);
                        plane_at(p, -mx, 0.0, -mz, R->W.p[e][0] - mx * (PARAPET_W + 0.03), 0.0, R->W.p[e][1] - mz * (PARAPET_W + 0.03), HF_COPING);
                        edge_plane(p, &R->W, f, R->cut[f] ? 0.0 : 0.03, R->cut[f] ? NOFACE : HF_COPING);
                        plane_at(p, -fx, 0.0, -fz, fx * (fat - w - 0.03), 0.0, fz * (fat - w - 0.03), HF_COPING);
                        plane_at(p, 0, 1, 0, 0, R->E + 0.8 + BAL_CAP, 0, HF_COPING);
                        plane_at(p, 0, -1, 0, 0, R->E + 0.8, 0, HF_COPING);
                    }
                }
            }
            continue;
        }
        plane_at(s, 0, -1, 0, 0, v->parapet == 1 ? R->E - 0.3 : R->E, 0, NOFACE);
        /* the street's front and its returns crenellated; the back plain */
        if (v->parapet == 2 && style_crenellated(C->g->style) && (v->role <= HV_ROW) && side_of(&R->W, e) != HSIDE_N && !R->cut[e])
            add_merlons(C, vi, unit, R, e, top);
    }
}

/* The roof of volume v: its planes from its whole outline F (a row's main's, not a unit's slice of it: its
 * hips stand at the row's ends), its walls on W (the slice), cut at x0 where cutW, at x1 where cutE. */
static void roof_of(const HGraph *g, const HVol *v, const Foot *W, const Foot *F, int cutW, int cutE, Roof *R) {
    memset(R, 0, sizeof(*R));
    R->W = *W;
    R->F = *F;
    R->cx0 = -1e30; R->cx1 = 1e30;
    R->cutSurf = NOFACE;
    /* HM10b4a2: the craftsman's design 6's veranda: its lean-to stopped at the box's inner face, a fascia there (the box's soffit
     * over the rest) */
    if (v->role == HV_PORCH && v->kind == HP_VERANDA && v->unit < g->nunit && g->style == HS_CRAFTSMAN) {
        HCr6 a;
        if (home_cr6_u(g, v->unit, &a)) {
            if (a.o > 0.0f) R->cx1 = a.xi; else R->cx0 = a.xi;
            R->cutSurf = HF_FASCIA;
        }
    }
    for (int e = 0; e < W->n; ++e) {
        const int side = side_of(W, e);
        if (side == HSIDE_W && cutW) { R->cut[e] = 1; R->cx0 = W->p[e][0]; }
        if (side == HSIDE_E && cutE) { R->cut[e] = 1; R->cx1 = W->p[e][0]; }
    }
    R->kind = v->roof;
    R->E = v->eaves;
    R->t = tan(v->pitch * 0.017453292519943295);
    R->ov = fmax(v->overhang, v->role == HV_PORCH ? 0.12 : 0.04);
    /* the verges: half the eaves' overhang, to 0.3 m; a craftsman's gables reach as far as its eaves (deep verges on
     * knee braces, HM5) */
    const double ovg = g->style == HS_CRAFTSMAN && v->roof == HR_GABLE ? fmin(0.75, fmax(0.3, v->overhang)) : fmin(0.3, fmax(0.05, 0.5 * v->overhang));
    const HVol *par = v->parent >= 0 ? &g->vol[v->parent] : NULL;
    for (int e = 0; e < F->n; ++e) {
        const int side = side_of(F, e);
        int role;
        switch (v->roof) {
        case HR_GABLE: role = (edge_along_x(F, e) == (v->ridgeX != 0)) ? ER_EAVES : ER_VERGE;
            if (v->hipEnd && side == v->hipEnd - 1) role = ER_EAVES;   /* (HM10b3a: an end hipped) */
            break;
        case HR_HIP:   role = ER_EAVES; break;
        case HR_LEAN: {
            const double hx = v->high == HSIDE_E ? 1.0 : v->high == HSIDE_W ? -1.0 : 0.0, hz = v->high == HSIDE_N ? 1.0 : v->high == HSIDE_S ? -1.0 : 0.0;
            const double c = F->m[e][0] * hx + F->m[e][1] * hz;
            role = c > 0.9 ? ER_HIGH : c < -0.3 ? ER_EAVES : ER_VERGE;
            break;
        }
        default: role = ER_VERGE; break;
        }
        R->ext[e] = role == ER_VERGE ? ovg : role == ER_EAVES ? R->ov : 0.15;
        /* HM5n2b1: a colonial portico's pediment: its raking cornices are its front edge, its covering on them (no verge out
         * past the tympanum) */
        if (role == ER_VERGE && side == HSIDE_S && g->style == HS_BUILDERCOLONIAL && v->role == HV_PORCH && v->kind == HP_OPEN) R->ext[e] = 0.0;
        /* HM5n2b2: a Spanish bell gable: the street gable carried up as its parapet, the covering stopped at the wall */
        if (role == ER_VERGE && side == HSIDE_S && g->style == HS_SPANISH && v->gtop) R->ext[e] = 0.0;
        /* HM5n2c: a triple-decker's street gable closed as a pediment: the kit's raking cornices its edge, its covering on them */
        if (role == ER_VERGE && side == HSIDE_S && home_td_pediment(g, v)) R->ext[e] = 0.0;
        /* HM10b3a: a colonial's design tower at its main's gable end (COL2, COL3): the verge there stops inside the tower's
         * outer face (the board's round 2: not out past the stack where the garage door keeps the tower in) */
        /* (HM10b3b3: and design 6's at its gabled main's end, the board's round 3: the verge there stops inside its outer face) */
        if ((role == ER_VERGE || role == ER_EAVES) && g->style == HS_BUILDERCOLONIAL && (side == HSIDE_E || side == HSIDE_W))
            for (int i = 0; i < g->nins; ++i) {
                const HInsert *in = &g->ins[i];
                if (in->kind != HI_TOWER || !in->design || in->vol < 0) continue;
                if (role == ER_EAVES && in->design != 6) continue;
                const HVol *mv = &g->vol[in->vol];
                if (fabsf(mv->x0 - v->x0) > 0.01f || fabsf(mv->x1 - v->x1) > 0.01f || fabsf(mv->z0 - v->z0) > 0.01f) continue;
                const int east = in->x0 + in->x1 > v->x0 + v->x1;
                if (east != (side == HSIDE_E)) continue;
                R->ext[e] = fmin(R->ext[e], fmax(0.0, (east ? in->x1 - v->x1 : v->x0 - in->x0) - 0.02));
                if (in->design == 3) R->ext[e] = 0.0;   /* (design 3's breast against the gable wall: the roof stops at it) */
            }
        /* HM10b3a: the colonial's design 3's garage: its verge against the house stops at its wall (the breast's face, the
         * passage under the slab beside it) */
        if (role == ER_VERGE && home_car_wing(v) && v->unit < g->nunit && home_jut(g, v->unit) && v->parent >= 0 && (side == HSIDE_E || side == HSIDE_W)) {
            const int east = v->x0 + v->x1 > g->vol[v->parent].x0 + g->vol[v->parent].x1;   /* (the garage east of its main) */
            if ((side == HSIDE_W) == east) R->ext[e] = 0.0;
        }
        /* HM10b4a1: the craftsman's design 2: its gable's eaves on the block's side stop just inside the block's wall (no
         * corner out past its front or its back); the block's own gable against the box's back stops at it */
        if (role == ER_EAVES && v->role == HV_MAIN && g->style == HS_CRAFTSMAN && (side == HSIDE_E || side == HSIDE_W) && v->unit < g->nunit) {
            const int cs = home_cr2_side(g, v->unit);
            if (cs && (side == HSIDE_E) == (cs > 0)) R->ext[e] = 0.05;
        }
        if (role == ER_VERGE && side == HSIDE_S && v->role == HV_WING && v->kind == HWING_CRBLOCK) R->ext[e] = 0.0;
        /* HM10b4a2: the craftsman's design 6's annexe: its eaves on the house's side short, clear of the service column's vessel */
        if (role == ER_EAVES && v->role == HV_WING && v->kind == HWING_GARAGE && v->storeys == 2 && v->unit < g->nunit && (side == HSIDE_E || side == HSIDE_W)) {
            const int o6 = home_cr6_side(g, v->unit);
            if (o6 && (side == HSIDE_W) == (o6 > 0)) R->ext[e] = fmin(R->ext[e], 0.1);
        }
        /* HM10b3a: the colonial's design 3's jut: its lean-to stops at the stone's end (the breast before it) */
        if (role == ER_VERGE && v->role == HV_WING && v->kind == HWING_JUT && v->unit < g->nunit) {
            const int stoneE = g->unit[v->unit].xgB >= v->x1 - 0.01f;
            if ((side == HSIDE_E) == stoneE) R->ext[e] = 0.0;
        }
        /* ...and a portico before it: its roof run on back over the jut's lean-to into the section's walls (or the main's) */
        {
            const HVol *jt = v->role == HV_PORCH && v->unit < g->nunit ? home_jut(g, v->unit) : NULL;
            if (jt && role == ER_VERGE && side == HSIDE_N && fabs(v->z1 - jt->z0) < 0.05) {
                const HUnit *un = &g->unit[v->unit];
                const double out = v->x0 >= un->xgA - 0.01f && v->x1 <= un->xgB + 0.01f ? un->xgOut : 0.0;
                R->ext[e] = (jt->z1 - jt->z0) - out + 0.15;
                R->role[e] = ER_EXT;
                continue;
            }
        }
        /* a unit's own part against a party wall (an outrigger back to back with its neighbour's): its verge or eaves
         * stops at the wall, never over the neighbour's (HM5e1: the townhouses' tall outriggers met there) */
        if ((role == ER_VERGE || role == ER_EAVES) && v->unit != HG_ROW_WIDE && v->unit < g->nunit) {
            const int u = v->unit;
            if ((side == HSIDE_W && u > 0 && fabs(v->x0 - g->unit[u].x0) < 0.02) || (side == HSIDE_E && u + 1 < g->nunit && fabs(v->x1 - g->unit[u].x1) < 0.02))
                R->ext[e] = 0.0;
        }
        /* the edge against its parent: a gabled outrigger's or porch's roof runs on into the parent's, to its
         * ridge, where that is pitched across it; anything else stops just inside the parent's wall */
        if (par && role != ER_EAVES) {
            const int touch = (side == HSIDE_S && fabs(v->z0 - par->z1) < 0.05f) || (side == HSIDE_N && fabs(v->z1 - par->z0) < 0.05f) ||
                              (side == HSIDE_W && fabs(v->x0 - par->x1) < 0.05f) || (side == HSIDE_E && fabs(v->x1 - par->x0) < 0.05f);
            if (touch) {
                double run = 0.15;
                if (v->roof == HR_GABLE && (par->roof == HR_GABLE || par->roof == HR_HIP) && (par->ridgeX != 0) == (side == HSIDE_S || side == HSIDE_N))
                    run = 0.5 * (par->ridgeX ? par->z1 - par->z0 : par->x1 - par->x0);
                role = role == ER_HIGH ? ER_HIGH : ER_EXT;
                R->ext[e] = run;
            }
        }
        R->role[e] = (uint8_t)role;
    }
    /* a roof run on into its parent: its footprint moved in */
    for (int e = 0; e < R->F.n; ++e) {
        if (R->role[e] != ER_EXT) continue;
        const int a = e, b = (e + 1) % R->F.n;
        const double mx = R->F.m[e][0], mz = R->F.m[e][1], run = R->ext[e];
        R->F.p[a][0] += mx * run; R->F.p[a][1] += mz * run;
        R->F.p[b][0] += mx * run; R->F.p[b][1] += mz * run;
        R->ext[e] = 0.0;
    }
    /* HM10b4b: the craftsman's design 3's main: its eaves on the block's side kept behind the block (its slope there cut at the
     * block's inner face, add_slabs) */
    if (v->role == HV_MAIN && g->style == HS_CRAFTSMAN && v->unit < g->nunit) {
        HCr3 a;
        if (home_cr3_u(g, v->unit, &a))
            for (int e = 0; e < R->F.n; ++e)
                if (R->role[e] == ER_EAVES && side_of(&R->F, e) == (a.o > 0.0f ? HSIDE_E : HSIDE_W)) { R->kze1 = e + 1; R->kz0 = a.zb; R->kz1 = 1e30; }
        /* (and design 4's on the dormer's side, kept behind the dormer: no eaves under its face, add_slabs) */
        HCr4 a4;
        if (home_cr4_u(g, v->unit, &a4))
            for (int e = 0; e < R->F.n; ++e)
                if (R->role[e] == ER_EAVES && side_of(&R->F, e) == (a4.o > 0.0f ? HSIDE_E : HSIDE_W)) { R->kze1 = e + 1; R->kz0 = a4.dz1; R->kz1 = 1e30; }
    }
    /* HM10b4b: the craftsman's design 5's main: its front eave carried out over the veranda to CR5_ROOF_PAST past the deck (the
     * footprint's front moved out, its overhang CR5_OV as every eave's); its corner over the bay rounded (the cone, home_cr5_u's
     * centre, out to the eaves' line) */
    if (v->role == HV_MAIN && g->style == HS_CRAFTSMAN && v->unit < g->nunit) {
        HCr5 a5;
        if (home_cr5_u(g, v->unit, &a5)) {
            for (int e = 0; e < R->F.n; ++e) {
                if (side_of(&R->F, e) != HSIDE_S) continue;
                const double mv = (a5.z0 - a5.rz) - R->ov;
                R->F.p[e][1] -= mv; R->F.p[(e + 1) % R->F.n][1] -= mv;
            }
            R->cone = 1; R->ccx = a5.bcx; R->ccz = a5.bcz; R->cr = a5.Rc; R->co = a5.o;
        }
    }
}

static void foot_rect(double x0, double z0, double x1, double z1, Foot *F) {
    const float q[4][2] = { { (float)x0, (float)z0 }, { (float)x1, (float)z0 }, { (float)x1, (float)z1 }, { (float)x0, (float)z1 } };
    foot_of(q, 4, F);
}

/* HM5d1: an inter-war bay under its front gable (building_residential.c): the canted bay's walls up to the gable's
 * foot, BAYG_DROP under the wall plate, then the gable as a body of its own, square over the bay's corners (its
 * underside a soffit there), rendered, run on into the main's roof with the roof's slabs. */
#define BAYG_DROP 0.35
int home_bay_gabled(const HVol *v) { return v->role == HV_BAY && v->roof == HR_GABLE; }
static void add_gabled_bay(Ctx *C, const HVol *v, int vi, int unit, const Foot *Wc, const Roof *R) {
    const int far = C->lod == HSH_FAR;
    const double foot = R->E - BAYG_DROP;
    Solid *a = solid_new(C, unit, vi, 0);
    a->kind = SK_BODY;
    for (int e = 0; e < Wc->n; ++e) {
        edge_plane(a, Wc, e, 0.0, HF_WALL);
        a->noWin[a->np - 1] = (uint8_t)(side_of(Wc, e) == HSIDE_N);   /* against the main's wall */
    }
    plane_at(a, 0, -1, 0, 0, v->y0, 0, NOFACE);
    plane_at(a, 0, 1, 0, 0, foot, 0, NOFACE);
    if (far) a->aux = window_rhythm(C->g, v);
    C->body[vi][unit] = (int)(a - C->s);
    Solid *b = solid_new(C, unit, vi, 0);
    b->kind = SK_BODY;
    /* the gable's render: white or cream, the row's (the sheet's black and white) */
    b->wallFin = HW_RENDER;
    b->wallCol = (uint8_t)((C->g->unit[0].seed >> 7) % 3u == 0u ? 1 : 0);
    for (int e = 0; e < R->F.n; ++e) {
        edge_plane(b, &R->F, e, 0.0, HF_WALL);
        b->noWin[b->np - 1] = 1;
    }
    plane_at(b, 0, -1, 0, 0, foot, 0, HF_CEILING);
    for (int e = 0; e < R->F.n; ++e) {
        if (R->role[e] != ER_EAVES) continue;
        double p4[4];
        eaves_plane(R, e, 0.0, p4);
        add_plane4(b, p4, far ? HF_ROOF : NOFACE);
    }
    add_slabs(C, v, vi, unit, R);
}

/* HM5d2: a tenement's bay under its pyramid cap (building_residential.c pair_bays): the canted (or square) bay's walls to its
 * own wall plate, over the main's (the cap stands over the eaves); stone cheeks where its run back meets the main's slope;
 * then the cap, a hipped body over the bay's outline run back into the main's roof (home_bay_cap_back), its slabs at the
 * cap's pitch all round: its back buried in the main's front slope, its front rising as a pyramid. */
int home_bay_capped(const HVol *v) { return v->role == HV_BAY && v->roof == HR_HIP; }
float home_bay_cap_back(const HVol *v) { return fmaxf(0.4f, (v->x1 - v->x0) - (v->z1 - v->z0)); }
static void cap_foot(const HVol *v, Foot *F) {
    const float back = home_bay_cap_back(v);
    float q[6][2];
    hvol_outline(v, q);   /* its front light, its canted sides, the two corners on the main's wall */
    if (v->kind != HBAY_CANTED || q[0][0] - v->x0 < 0.01f) { foot_rect(v->x0, v->z0, v->x1, v->z1 + back, F); return; }
    q[5][0] = q[3][0]; q[5][1] = q[3][1];
    q[3][0] = v->x1; q[3][1] = v->z1 + back;
    q[4][0] = v->x0; q[4][1] = v->z1 + back;
    foot_of((const float (*)[2])q, 6, F);
}
static void add_capped_bay(Ctx *C, const HVol *v, int vi, int unit, const Foot *Wc, const Roof *R) {
    const int far = C->lod == HSH_FAR;
    Solid *a = solid_new(C, unit, vi, 0);
    a->kind = SK_BODY;
    for (int e = 0; e < Wc->n; ++e) {
        edge_plane(a, Wc, e, 0.0, HF_WALL);
        a->noWin[a->np - 1] = (uint8_t)(side_of(Wc, e) == HSIDE_N);   /* against the main's wall */
    }
    plane_at(a, 0, -1, 0, 0, v->y0, 0, NOFACE);
    plane_at(a, 0, 1, 0, 0, R->E, 0, NOFACE);
    if (far) a->aux = window_rhythm(C->g, v);
    C->body[vi][unit] = (int)(a - C->s);   /* (before the next solid: the array may move) */
    const double em = v->parent >= 0 ? C->g->vol[v->parent].eaves : R->E;
    if (R->E > em + 0.05) {
        /* the cheeks: the run back, between the main's wall and the cap's back, from under the main's slope to the bay's wall
         * plate: their sides show where the slope is lower than that */
        Solid *c = solid_new(C, unit, vi, 0);
        c->kind = SK_BODY;
        const double zb = v->z1 + home_bay_cap_back(v);
        plane_at(c, -1, 0, 0, v->x0, 0, 0, HF_WALL); c->noWin[c->np - 1] = 1;
        plane_at(c, 1, 0, 0, v->x1, 0, 0, HF_WALL); c->noWin[c->np - 1] = 1;
        plane_at(c, 0, 0, -1, 0, 0, v->z1, NOFACE);
        plane_at(c, 0, 0, 1, 0, 0, zb, NOFACE);
        plane_at(c, 0, -1, 0, 0, em - 0.3, 0, NOFACE);
        plane_at(c, 0, 1, 0, 0, R->E, 0, NOFACE);
    }
    Solid *b = solid_new(C, unit, vi, 0);
    b->kind = SK_BODY;
    for (int e = 0; e < R->F.n; ++e) edge_plane(b, &R->F, e, 0.0, NOFACE);
    plane_at(b, 0, -1, 0, 0, R->E - 0.01, 0, NOFACE);
    for (int e = 0; e < R->F.n; ++e) {
        double p4[4];
        eaves_plane(R, e, 0.0, p4);
        add_plane4(b, p4, far ? HF_ROOF : NOFACE);
    }
    add_slabs(C, v, vi, unit, R);
}

/* HM5n2b1: the colonial's front gable over its middle bays (home_xgable; its sheet's panel 1), near: the tympanum flush with
 * the front wall from the main's wall plate up to its rakes (siding, the trim's white or cream over a brick front), its two
 * slopes run back to just short of the main's ridge, buried in the main's roof behind the wall; no verge out past the
 * tympanum (the kit's raking cornices are its edge) nor at the back (inside the main's roof). */
/* HM10b2a: the concrete front's plant box (the triple-decker's panel 2, its [K] item 9): a precast box on the roof's deck at
 * its front corner over the bay's side, flush with the side wall, set back from the front (both levels) */
static void td2_plant_box(Ctx *C, int u) {
    const HGraph *g = C->g;
    if (g->style != HS_TRIPLEDECKER || (home_unit_design(g, u) != 2 && home_unit_design(g, u) != 4) || g->nvol < 1) return;   /* (HM10b2b: and 4's) */
    const int mi = home_main(g);
    const HVol *m = &g->vol[mi], *b = NULL;
    if (m->roof != HR_FLAT) return;
    for (int i = 0; i < g->nvol; ++i) if (g->vol[i].role == HV_BAY && g->vol[i].unit == u) b = &g->vol[i];
    const int west = b ? 0.5f * (b->x0 + b->x1) < 0.5f * (m->x0 + m->x1) : 1;
    const double W = TD_PLANT_W, x0 = west ? m->x0 : m->x1 - W, z0 = m->z0 + TD_PLANT_SET;
    if (z0 + W > m->z1 - 1.0) return;
    Solid *s = solid_new(C, u, -1, 0);
    s->kind = SK_BODY;
    box_planes(s, x0, m->eaves - 0.05, z0, x0 + W, m->eaves + TD_PLANT_H, z0 + W, HF_WALL, HF_COPING, NOFACE);
    s->wallFin = C->fin[u].frontFin != 255 ? C->fin[u].frontFin : HW_CONCRETE;
    s->wallCol = C->fin[u].frontFin != 255 ? C->fin[u].frontCol : home_td_precast(g, u);
    for (int i = 0; i < s->np; ++i) s->noWin[i] = 1;
    solid_lift(s, C->dy ? C->dy[u] : 0.0);
}

static void add_xgable(Ctx *C, int u) {
    const HGraph *g = C->g;
    float xa, xb, pg, ft;
    if (C->lod == HSH_FAR || !home_xgable(g, u, &xa, &xb, &pg, &ft)) return;
    const int mi = home_main(g);
    const HVol *m = &g->vol[mi];
    HVol x;
    memset(&x, 0, sizeof(x));
    x.role = HV_MAIN; x.roof = HR_GABLE; x.ridgeX = 0; x.unit = (uint8_t)u; x.parent = -1; x.storeys = 1;
    const float out = g->unit[u].xgOut;   /* (HM10b3a: design 3's built out) */
    x.x0 = xa; x.x1 = xb; x.z0 = m->z0 - out; x.z1 = 0.5f * (m->z0 + m->z1) - 0.3f;
    x.eaves = ft; x.pitch = pg; x.overhang = m->overhang;
    home_vol_top(&x);
    Foot F;
    foot_rect(x.x0, x.z0, x.x1, x.z1, &F);
    Roof R;
    roof_of(g, &x, &F, &F, 0, 0, &R);
    for (int e = 0; e < R.F.n; ++e)
        if (R.role[e] == ER_VERGE) R.ext[e] = 0.0;
    /* (HM10b3a: design 3's eaves at the stone's end stop at the end wall, the breast against it) */
    if (out > 0.0f) {
        const int stoneE = xb >= m->x1 - 0.01f;
        for (int e = 0; e < R.F.n; ++e)
            if (R.role[e] == ER_EAVES && fabs(R.F.m[e][0]) > 0.7 && (R.F.m[e][0] > 0.0) == stoneE) R.ext[e] = 0.0;
    }
    const int first = C->ns;
    Solid *s = solid_new(C, u, mi, 0);
    s->kind = SK_BODY;
    if (C->fin[u].wall == HW_BRICK) { s->wallFin = HW_SIDING; s->wallCol = C->fin[u].trimCol == 1 ? 1 : 0; }
    for (int e = 0; e < F.n; ++e) {
        edge_plane(s, &F, e, 0.0, HF_WALL);
        s->noWin[s->np - 1] = 1;
    }
    plane_at(s, 0, -1, 0, 0, m->eaves, 0, NOFACE);
    for (int e = 0; e < R.F.n; ++e) {
        if (R.role[e] != ER_EAVES) continue;
        double p4[4];
        eaves_plane(&R, e, 0.0, p4);
        add_plane4(s, p4, NOFACE);
    }
    add_slabs(C, &x, mi, u, &R);
    /* HM10b3a: design 3's section's walls under it, from the ground (the jut before their foot), into the main's wall; the
     * house's cladding, its windows cut in them (add_windows: col3_bays) */
    if (out > 0.0f) {
        Solid *w = solid_new(C, u, mi, 0);
        w->kind = SK_BODY;
        box_planes(w, xa, m->y0, m->z0 - out, xb, m->eaves, m->z0 + 0.1, HF_WALL, NOFACE, NOFACE);
        for (int q = 0; q < w->np; ++q) w->noWin[q] = 1;
        C->xsec[u] = (int)(w - C->s);
    }
    const double dy = C->dy ? C->dy[u] : 0.0;
    for (int i = first; i < C->ns; ++i) solid_lift(&C->s[i], dy);
}

/* ---------------------------------------------------------------------------
 * HM5n2b2: the Spanish's bell gable and towers (its sheet's panels 1, 2, 5)
 * ------------------------------------------------------------------------- */

static int add_opening_arch(Ctx *C, int host, int unit, const double m[2], const double e[2], double ax, double az, double w,
                            double y0, double y1, double depth, int back, uint32_t aux, double rise, int pointed);
static int add_carve(Ctx *C, int host, int unit, double x0, double z0, double x1, double z1, double y0, double y1, int fin);
static const double FRONT_N[2] = { 0.0, -1.0 }, FRONT_A[2] = { 1.0, 0.0 };

/* The row's azulejo (the user's sets): HW_TILE's colour, its set and the render beside it */
static uint8_t spanish_tile(const Ctx *C, int u) {
    const int set = hash_float(hash_combine(C->g->seed, 0xA2E1u)) < 0.6f ? HWT_AZULEJO_A : HWT_AZULEJO_B;
    return (uint8_t)(set | (C->fin[u].wallCol & 15u) << 3);
}
/* A panel of it on a wall facing (mx, mz) whose face is m.(x, z) = at: a0..a1 along e = (-mz, mx), y0..y1, 1.5 cm proud */
static void tile_panel(Ctx *C, int u, int vi, double mx, double mz, double at, double a0, double a1, double y0, double y1) {
    if (a1 - a0 < 0.1 || y1 - y0 < 0.1) return;
    Solid *s = solid_new(C, u, vi, 0);
    s->wallFin = HW_TILE; s->wallCol = spanish_tile(C, u);
    const double ex = -mz, ez = mx;
    plane_at(s, mx, 0, mz, mx * (at + 0.015), 0, mz * (at + 0.015), HF_WALL);
    plane_at(s, -mx, 0, -mz, mx * (at - 0.03), 0, mz * (at - 0.03), NOFACE);
    plane_at(s, ex, 0, ez, ex * a1, 0, ez * a1, HF_WALL);
    plane_at(s, -ex, 0, -ez, ex * a0, 0, ez * a0, HF_WALL);
    plane_at(s, 0, 1, 0, 0, y1, 0, HF_WALL);
    plane_at(s, 0, -1, 0, 0, y0, 0, HF_WALL);
    for (int i = 0; i < s->np; ++i) s->noWin[i] = 1;
    solid_lift(s, C->dy ? C->dy[u] : 0.0);
}
/* A convex polygon in a street wall's elevation (x along it, y up, anticlockwise) pushed back from z0 to z1: an edge facing up
 * more than 0.3 takes `top`, the rest `side`; its front and back faces the wall's. Not lifted. */
static int elev_prism(Ctx *C, int u, int vi, const double (*p)[2], int n, double z0, double z1, int side, int top) {
    Solid *s = solid_new(C, u, vi, 0);
    plane_at(s, 0, 0, -1, 0, 0, z0, HF_WALL);
    plane_at(s, 0, 0, 1, 0, 0, z1, HF_WALL);
    for (int i = 0; i < n; ++i) {
        const double *a = p[i], *b = p[(i + 1) % n];
        double nx = b[1] - a[1], ny = -(b[0] - a[0]);
        const double l = sqrt(nx * nx + ny * ny);
        if (l < 1e-6) continue;
        nx /= l; ny /= l;
        plane_at(s, nx, ny, 0, a[0], a[1], 0, ny > 0.3 ? top : side);
    }
    for (int i = 0; i < s->np; ++i) s->noWin[i] = 1;
    return (int)(s - C->s);
}

/* The bell gable (home_bell_gable; its sheet's panel 1): the street gable wall carried up flush past the covering as a parapet,
 * 0.32-0.44 m over the rakes, then shoulders (quarter ellipses, or two steps) up to a central tier whose round cap (or flat
 * coping) stands over the apex; a round-headed niche through the tier for the kit's bell. Convex pieces (the CSG unions them);
 * far, the rakes and the tier alone. */
static void add_bell_gable(Ctx *C, const HVol *v, int vi, int u) {
    const HGraph *g = C->g;
    float xcf, hwf, sillf, nwf, springf, topf;
    if (!home_bell_gable(g, v, &xcf, &hwf, &sillf, &nwf, &springf, &topf)) return;
    const int far = C->lod == HSH_FAR, curved = v->gtop == HBG_CURVED;
    const double dy = C->dy ? C->dy[u] : 0.0, E = v->eaves, t = tan(v->pitch * PI_D / 180.0), xa = v->x0, xb = v->x1;
    const double z0 = v->z0, z1 = v->z0 + PARAPET_W + 0.05, yb = E - 0.5, xc = xcf, hw = hwf, xl = xc - hw, xr = xc + hw;
    const uint32_t h = hash_combine(g->seed, 0xBE12u);
    const double hp = 0.32 + 0.12 * hash_float(h), ytop = topf + (curved ? 0.0 : 0.2);
    const int first = C->ns;
    if (!far) {   /* the rakes' parapets (far, the tier alone: the rakes' 0.3-0.4 m is lost at that distance) */
        const double l[4][2] = { { xa, yb }, { xl, yb }, { xl, E + t * (xl - xa) + hp }, { xa, E + hp } };
        const double r[4][2] = { { xr, yb }, { xb, yb }, { xb, E + hp }, { xr, E + t * (xb - xr) + hp } };
        elev_prism(C, u, vi, l, 4, z0, z1, HF_WALL, HF_COPING);
        elev_prism(C, u, vi, r, 4, z0, z1, HF_WALL, HF_COPING);
    }
    int tier;
    {   /* the tier: a round cap over its walls (curved), or a flat coping (stepped) */
        double q[12][2];
        int n = 0;
        q[n][0] = xl; q[n][1] = yb; n++;
        q[n][0] = xr; q[n][1] = yb; n++;
        q[n][0] = xr; q[n][1] = ytop; n++;
        if (curved && !far) {
            const int K = 6;
            for (int k = 1; k < K; ++k) { const double a = PI_D * k / K; q[n][0] = xc + hw * cos(a); q[n][1] = ytop + 0.45 * sin(a); n++; }
        }
        q[n][0] = xl; q[n][1] = ytop; n++;
        tier = elev_prism(C, u, vi, (const double (*)[2])q, n, z0, z1, HF_WALL, curved ? HF_WALL : HF_COPING);
    }
    /* the shoulders, from the rakes' tops up the tier's sides */
    const double a = 0.7 + 0.35 * hash_float(hash_combine(h, 1u)), ys = E + t * (xl - a - xa) + hp, b = ytop - 0.3 - ys;
    if (b > 0.3 && xl - a > xa + 0.3 && !far)
        for (int side = 0; side < 2; ++side) {
            const double c = side ? xr : xl, sg = side ? 1.0 : -1.0;
            if (curved) {
                const int K = far ? 2 : 4;
                double q[8][2];
                int n = 0;
                /* anticlockwise: the left one from its outer foot, the right one from its inner */
                if (!side) {
                    q[n][0] = c - a; q[n][1] = ys; n++;
                    q[n][0] = c; q[n][1] = ys; n++;
                    q[n][0] = c; q[n][1] = ys + b; n++;
                    for (int k = 1; k < K; ++k) { const double th = 0.5 * PI_D + 0.5 * PI_D * k / K; q[n][0] = c + a * cos(th); q[n][1] = ys + b * sin(th); n++; }
                } else {
                    q[n][0] = c; q[n][1] = ys; n++;
                    q[n][0] = c + a; q[n][1] = ys; n++;
                    for (int k = 1; k < K; ++k) { const double th = 0.5 * PI_D * k / K; q[n][0] = c + a * cos(th); q[n][1] = ys + b * sin(th); n++; }
                    q[n][0] = c; q[n][1] = ys + b; n++;
                }
                elev_prism(C, u, vi, (const double (*)[2])q, n, z0, z1, HF_WALL, HF_WALL);
            } else {
                for (int s = 0; s < 2; ++s) {
                    const double o0 = s ? 0.5 * a : a, o1 = s ? 0.0 : 0.5 * a, top = ys + b * (s ? 0.8 : 0.45);
                    const double x0 = fmin(c + sg * o0, c + sg * o1), x1 = fmax(c + sg * o0, c + sg * o1);
                    const double q[4][2] = { { x0, yb }, { x1, yb }, { x1, top }, { x0, top } };
                    elev_prism(C, u, vi, q, 4, z0, z1, HF_WALL, HF_COPING);
                }
            }
        }
    if (!far) {   /* the tier's moulding round its walls' top */
        Solid *s = solid_new(C, u, vi, 0);
        box_planes(s, xl - 0.05, ytop - 0.09, z0 - 0.05, xr + 0.05, ytop, z1 + 0.04, HF_COPING, HF_COPING, HF_COPING);
    }
    for (int i = first; i < C->ns; ++i) solid_lift(&C->s[i], dy);
    /* the niche, through the tier (its back in the open: no face) */
    if (!far) add_opening_arch(C, tier, u, FRONT_N, FRONT_A, xc - 0.5 * nwf, z0, nwf, sillf, springf, z1 - z0 + 0.1, NOFACE, 0, 0.5 * nwf, 0);
}

/* A bell tower's belfry (home_belfry; its sheet's panel 2): a chamber carved in its top, TOWER_WALL in from its faces, a round arch
 * through each face into it (the kit's bell in the front one); an azulejo panel in its front between its top storey's window and
 * the belfry. Near. */
static void add_belfry(Ctx *C, const HVol *v, int vi, int u) {
    const int host = C->body[vi][u];
    if (C->lod == HSH_FAR || host < 0) return;
    const HGraph *g = C->g;
    float sill, w, spring;
    home_belfry(v, &sill, &w, &spring);
    const double W = TOWER_WALL, xc = 0.5 * (v->x0 + v->x1), zc = 0.5 * (v->z0 + v->z1), rise = 0.5 * w;
    add_carve(C, host, u, v->x0 + W, v->z0 + W, v->x1 - W, v->z1 - W, sill, spring + rise + 0.15, HST_TILE);
    static const double M[4][2] = { { 0, -1 }, { 0, 1 }, { -1, 0 }, { 1, 0 } };
    for (int f = 0; f < 4; ++f) {
        const double e[2] = { -M[f][1], M[f][0] };
        const double ax = f == 0 ? xc - 0.5 * w : f == 1 ? xc + 0.5 * w : f == 2 ? v->x0 : v->x1;
        const double az = f == 0 ? v->z0 : f == 1 ? v->z1 : f == 2 ? zc + 0.5 * w : zc - 0.5 * w;
        add_opening_arch(C, host, u, M[f], e, ax, az, w, sill, spring, W + 0.1, NOFACE, 0, rise, 0);
    }
    const double lo = g->plinth + (v->storeys - 1) * g->storeyH + home_win_head(g) + 0.3, hi = sill - 0.3;
    if (hi - lo >= 0.7) {
        const double s = fmin(0.95, hi - lo), ym = 0.5 * (lo + hi);
        tile_panel(C, u, vi, 0.0, -1.0, -v->z0, xc - 0.5 * s, xc + 0.5 * s, ym - 0.5 * s, ym + 0.5 * s);
    }
}

/* A round tower (its sheet's panel 5): a drum of DRUM_N facets inside its volume's square, its walls to its eaves, a cone of barrel
 * tile over them out DRUM_OV past them (the cone's foot just under the walls' top: the overhang's soffit); an azulejo band round it
 * near the main's eaves. Its windows are add_windows'. Not lifted (add_volume lifts it). */
#define DRUM_N 12
#define DRUM_NFAR 8
static void drum_dir_n(int k, int n, double *nx, double *nz) { const double a = -0.5 * PI_D + 2.0 * PI_D * k / n; *nx = cos(a); *nz = sin(a); }
static void drum_dir(int k, double *nx, double *nz) { drum_dir_n(k, DRUM_N, nx, nz); }
static void add_drum(Ctx *C, const HVol *v, int vi, int u) {
    const int far = C->lod == HSH_FAR;
    const double r = 0.5 * (v->x1 - v->x0), cx = 0.5 * (v->x0 + v->x1), cz = 0.5 * (v->z0 + v->z1), t = tan(v->pitch * PI_D / 180.0);
    Solid *s = solid_new(C, u, vi, 0);
    s->kind = SK_BODY;
    const int N = far ? DRUM_NFAR : DRUM_N;   /* (far, eight facets) */
    for (int k = 0; k < N; ++k) {
        double nx, nz;
        drum_dir_n(k, N, &nx, &nz);
        plane_at(s, nx, 0, nz, cx + nx * r, 0, cz + nz * r, HF_WALL);
        s->noWin[s->np - 1] = 1;
    }
    plane_at(s, 0, -1, 0, 0, v->y0, 0, NOFACE);
    plane_at(s, 0, 1, 0, 0, v->eaves, 0, NOFACE);
    C->body[vi][u] = (int)(s - C->s);
    /* the cone: its foot DRUM_OV out, 0.12 under the walls' top; its apex over the middle */
    const double R = r + v->overhang, foot = v->eaves - 0.12, apex = foot + t * R;
    Solid *c = solid_new(C, u, vi, 0);
    c->kind = SK_SLAB;
    for (int k = 0; k < N; ++k) {
        double nx, nz;
        drum_dir_n(k, N, &nx, &nz);
        plane_at(c, t * nx, 1.0, t * nz, cx, apex, cz, HF_ROOF);
    }
    plane_at(c, 0, -1, 0, 0, foot - 0.12, 0, far ? NOFACE : HF_SOFFIT);
    if (far || !C->g->nvol) return;
    /* the band, 0.3 m tall, its foot 0.6 m under the main's eaves */
    const HVol *m = v->parent >= 0 ? &C->g->vol[v->parent] : v;
    const double b0 = m->eaves - 0.6, b1 = b0 + 0.3;
    if (b1 > v->eaves - 0.3) return;
    Solid *bd = solid_new(C, u, vi, 0);
    bd->wallFin = HW_TILE; bd->wallCol = spanish_tile(C, u);
    for (int k = 0; k < DRUM_N; ++k) {
        double nx, nz;
        drum_dir(k, &nx, &nz);
        plane_at(bd, nx, 0, nz, cx + nx * (r + 0.015), 0, cz + nz * (r + 0.015), HF_WALL);
    }
    plane_at(bd, 0, 1, 0, 0, b1, 0, HF_WALL);
    plane_at(bd, 0, -1, 0, 0, b0, 0, HF_WALL);
    for (int i = 0; i < bd->np; ++i) bd->noWin[i] = 1;
}

/* One volume (or a slice of a row's main): body, roof, parapets. */
/* HM10b4a2: the craftsman's design 6's brick (its mock-up's, pmodel_lab --vig craftsman6): the upper storey all round, and the
 * ground storey's too along the back and up the end wall at the box's end behind the box's back (CR6_BACK + 0.3 m); solids on
 * the body's own wall planes, made before it so their faces win where they meet (emit_all's tie), the rest inside it. Far, the
 * body's window rhythm on them. */
static void cr6_brick(Ctx *C, const HVol *v, int vi, int unit) {
    const HGraph *g = C->g;
    HCr6 a;
    if (!home_cr6_u(g, unit, &a)) return;
    const uint8_t bc = home_cr6_brick(g, unit);
    const uint32_t rh = C->lod == HSH_FAR ? window_rhythm(g, v) : 0u;
    const double F = a.F, P = g->plinth, T = 0.3, zs = a.zb + 0.3;
    double b[3][6] = { { v->x0, F, v->z0, v->x1, v->eaves, v->z1 }, { v->x0, P, v->z1 - T, v->x1, F, v->z1 }, { 0, P, zs, 0, F, v->z1 - T } };
    b[2][0] = a.o > 0.0f ? a.xe - T : a.xe; b[2][3] = a.o > 0.0f ? a.xe : a.xe + T;
    for (int k = 0; k < (C->lod == HSH_FAR ? 1 : 3); ++k) {   /* (far, the upper storey's alone) */
        if (b[k][5] - b[k][2] < 0.2) continue;
        Solid *s = solid_new(C, unit, vi, 0);
        box_planes(s, b[k][0], b[k][1], b[k][2], b[k][3], b[k][4], b[k][5], HF_WALL, NOFACE, NOFACE);
        s->wallFin = HW_BRICK; s->wallCol = bc;
        s->aux = rh;
    }
}

/* HM10b4b: a design's own window in a wall of its own (host): an opening at a0..a0 + w along e on the wall at `at` along m, sill
 * to head, its frame the kit's (the house's own frames: home_char_frame_at) and its HsWin for the dressing, lit as the house's */
int hs_window(Ctx *C, int host, int unit, int vi, int storey, const double m[2], const double e[2], double at, double a0, double w,
              double sill, double head, double floorY) {
    const HGraph *g = C->g;
    if (host < 0 || w < 0.3 || head - sill < 0.3) return -1;
    const double ax = m[0] * at + e[0] * a0, az = m[1] * at + e[1] * a0, depth = 0.1, dy = C->dy ? C->dy[unit] : 0.0;
    uint32_t aux = opening_aux(w, head - sill, C->fin[unit].glazing);
    if (C->kit) {
        const int fr = home_char_frame_at(g, unit, &C->cs[unit], m[1] < -0.7, storey, w, home_window_key(a0, storey, m[0], m[1]));
        static const uint8_t PAT[] = { HG_PLAIN, HG_SASH, HG_GEORGIAN, HG_CASEMENT, HG_GRID, HG_PLAIN, HG_PLAIN };
        aux = opening_aux(w, head - sill, PAT[fr <= HK_FRAME_UPVC ? fr : 0]) | HOUSE_AUX_FRAMED;
    }
    const int r = add_opening_arch(C, host, unit, m, e, ax, az, w, sill, head, depth, HF_GLASS, aux, 0.0, 0);
    if (r < 0) return -1;
    C->st.windows++;
    if (C->kit) {
        GROW(C->win, C->nwin, C->capwin);
        HsWin *hw = &C->win[C->nwin++];
        memset(hw, 0, sizeof(*hw));
        hw->unit = (int8_t)unit; hw->vol = (int8_t)vi; hw->storey = (uint8_t)storey; hw->host = host; hw->balc = -1;
        hw->m[0] = m[0]; hw->m[1] = m[1]; hw->e[0] = e[0]; hw->e[1] = e[1]; hw->at = at;
        hw->a0 = a0; hw->w = w; hw->s0 = a0 - 1.0; hw->s1 = a0 + w + 1.0;
        hw->y0 = sill + dy; hw->y1 = head + dy; hw->depth = depth; hw->floorY = floorY + dy;
    }
    return r;
}

/* HM10b4b: a ribbon of lights side by side in one opening (the craftsman's gable's way: gridded glass, the kit's frames
 * across it under one sill, no head): design 5's shed dormer */
int hs_ribbon(Ctx *C, int host, int unit, int vi, int storey, const double m[2], const double e[2], double at, double a0, double w,
              double sill, double head, double floorY) {
    if (host < 0 || w < 0.3 || head - sill < 0.3) return -1;
    const double ax = m[0] * at + e[0] * a0, az = m[1] * at + e[1] * a0, depth = 0.1, dy = C->dy ? C->dy[unit] : 0.0;
    const int r = add_opening_arch(C, host, unit, m, e, ax, az, w, sill, head, depth, HF_GLASS,
                                   opening_aux(w, head - sill, HG_GRID) | (C->kit ? HOUSE_AUX_FRAMED : 0u), 0.0, 0);
    if (r < 0) return -1;
    C->st.windows++;
    if (C->kit) {
        GROW(C->win, C->nwin, C->capwin);
        HsWin *hw = &C->win[C->nwin++];
        memset(hw, 0, sizeof(*hw));
        hw->unit = (int8_t)unit; hw->vol = (int8_t)vi; hw->storey = (uint8_t)storey; hw->host = host; hw->balc = -1; hw->kind = HSW_RIBBON;
        hw->m[0] = m[0]; hw->m[1] = m[1]; hw->e[0] = e[0]; hw->e[1] = e[1]; hw->at = at;
        hw->a0 = a0; hw->w = w; hw->s0 = a0 - 1.0; hw->s1 = a0 + w + 1.0;
        hw->y0 = sill + dy; hw->y1 = head + dy; hw->depth = depth; hw->floorY = floorY + dy;
    }
    return r;
}

/* HM10b4b: the craftsman's design 3's block (home.h CR3_*, home_cr3_u; the lab's mock-up, pmodel_lab --vig craftsman3), in its
 * precast: a box xa..xb (either order; fa its face at xa, fb at xb), each face its own (NOFACE where another solid's covers it) */
static int cr3_box(Ctx *C, int unit, int vi, double xa, int fa, double xb, int fb, double y0, double y1, double z0, double z1,
                   int ffront, int fback, int ftop, int fbot, int col, double dy) {
    Solid *s = solid_new(C, unit, vi, 0);
    plane_at(s, -1, 0, 0, fmin(xa, xb), 0, 0, xa < xb ? fa : fb);
    plane_at(s, 1, 0, 0, fmax(xa, xb), 0, 0, xa < xb ? fb : fa);
    plane_at(s, 0, 0, -1, 0, 0, z0, ffront);
    plane_at(s, 0, 0, 1, 0, 0, z1, fback);
    plane_at(s, 0, 1, 0, 0, y1, 0, ftop);
    plane_at(s, 0, -1, 0, 0, y0, 0, fbot);
    s->wallFin = HW_CONCRETE; s->wallCol = (uint8_t)col; s->trimCol = (uint8_t)col;
    s->stepFin = HST_CONCRETE;
    for (int i = 0; i < s->np; ++i) s->noWin[i] = 1;
    solid_lift(s, dy);
    return (int)(s - C->s);
}
/* ...its side wall, made before the main's body so its face wins on the body's side wall (emit_all's tie) */
static int cr3_side_wall(Ctx *C, int vi, int unit) {
    HCr3 a;
    if (!home_cr3_u(C->g, unit, &a)) return -1;
    const int col = home_cr3_precast(C->g, unit), W_ = HF_WALL, NF = NOFACE;
    return cr3_box(C, unit, vi, a.xe - a.o * CR3_WALL, W_, a.xe, W_, a.P, a.top, a.z0, a.zb, W_, NF, NF, NF, col, 0.0);   /* (add_volume lifts it) */
}
/* ...and the rest, after it: the back wall, the inner wall over the slope, the loggia's back wall, the corner pier, the sill, the
 * head band and the roof slab; the loggia carved out of the body (its faces the precast's where the body is: the pier's, the
 * sill's, the wall's, made before it, where it isn't); two windows in the loggia's back, three in the side wall. Far: the walls,
 * the slab and the block's front over the body's. */
static void cr3_block(Ctx *C, int vi, int unit, int sw) {
    const HGraph *g = C->g;
    HCr3 a;
    if (!home_cr3_u(g, unit, &a)) return;
    const int col = home_cr3_precast(g, unit), W_ = HF_WALL, NF = NOFACE, FL = HF_FLAT, ST = HF_STEP;
    const double dy = C->dy ? C->dy[unit] : 0.0;
    const double o = a.o, T = CR3_WALL, zp = a.z0 - CR3_PROUD, bt = a.top - CR3_BAND, xp = a.xb + o * CR3_PIER;
    cr3_box(C, unit, vi, a.xb - o * CR3_SLAB_IN, W_, a.xe + o * CR3_SLAB_OV, W_, a.top, a.slab, zp, a.zb + CR3_SLAB_OV, W_, W_, FL, W_, col, dy);
    if (C->lod == HSH_FAR) {   /* (the block one box, its front over the body's) */
        cr3_box(C, unit, vi, a.xb, W_, a.xe, W_, a.P, a.top, zp, a.zb, W_, W_, NF, NF, col, dy);
        return;
    }
    cr3_box(C, unit, vi, a.xb, W_, a.xe, W_, a.P, a.top, a.zb - T, a.zb, NF, W_, NF, NF, col, dy);
    cr3_box(C, unit, vi, a.xb, W_, a.xb + o * T, NF, a.E, a.top, a.zl, a.zb - T, NF, NF, NF, NF, col, dy);
    const int lw = cr3_box(C, unit, vi, a.xb, W_, a.xe, NF, a.P, a.top, a.zl, a.zl + T, W_, NF, NF, NF, col, dy);
    cr3_box(C, unit, vi, a.xb, W_, xp, W_, a.P, bt, zp, a.zl, W_, NF, NF, NF, col, dy);
    cr3_box(C, unit, vi, xp, NF, a.xe, W_, a.P, a.P + CR3_SILL, zp, a.zl, W_, NF, ST, W_, col, dy);
    cr3_box(C, unit, vi, a.xb, W_, a.xe, W_, bt, a.top, zp, a.zl, W_, NF, NF, W_, col, dy);
    const int body = C->body[vi][unit];
    const int cv = add_carve(C, body, unit, fmin(xp, a.xe - o * T), a.z0 - 0.05, fmax(xp, a.xe - o * T), a.zl, a.P + CR3_SILL, bt, HST_CONCRETE);
    if (cv >= 0) {
        C->s[cv].wallFin = HW_CONCRETE; C->s[cv].wallCol = (uint8_t)col; C->s[cv].trimCol = (uint8_t)col;
        /* its faces in the body drawn in by EPS_S, as the body takes the pier's, the sill's, the band's and the walls' faces on
         * its sides: the two meet at the body's front and roof, not overlap there (the loggia runs on up out of the roof) */
        Solid *h = solid_new(C, unit, C->s[body].vol, 0);
        const int hi = (int)(h - C->s);
        *h = C->s[body];
        h->ghost = 1; h->live = 0;
        for (int j = 0; j < h->np; ++j) { h->pl[j].d -= EPS_S; h->surf[j] = NOFACE; }
        C->s[cv].host = hi;
    }
    /* the loggia's two (one a storey), its side's three */
    {
        const double mf[2] = { 0.0, -1.0 }, ef[2] = { 1.0, 0.0 }, xc = 0.5 * (xp + a.xe - o * T), w = fmin(1.3, fabs(a.xe - o * T - xp) - 0.6);
        if (w >= 0.7) {
            hs_window(C, lw, unit, vi, 0, mf, ef, -a.zl, xc - 0.5 * w, w, a.P + 0.8, a.P + 2.2, a.P);
            hs_window(C, lw, unit, vi, 1, mf, ef, -a.zl, xc - 0.5 * w, w, a.F + 0.8, a.F + 2.2, a.F);
        }
    }
    if (sw >= 0) {
        const double ms[2] = { o, 0.0 }, es[2] = { 0.0, o };
        const double zw[3][2] = { { 1.0, 2.1 }, { 3.4, 4.5 }, { 1.6, 3.4 } };
        for (int k = 0; k < 3; ++k) {
            const double za = a.z0 + zw[k][0], zb = a.z0 + zw[k][1], a0 = fmin(o * za, o * zb);
            const double y0 = k < 2 ? a.P + 0.8 : a.F + 0.9, y1 = k < 2 ? a.P + 2.2 : a.F + 1.9;
            hs_window(C, sw, unit, vi, k < 2 ? 0 : 1, ms, es, o * a.xe, a0, zb - za, y0, y1, k < 2 ? a.P : a.F);
        }
    }
}

static void add_volume(Ctx *C, int vi, int unit, double sx0, double sx1, int cutW, int cutE) {
    const HGraph *g = C->g;
    HVol own;
    const HVol *v = home_unit_vol(g, vi, unit, &own);   /* a unevenly built row's unit at its own storeys (HM5e1) */
    Foot W, F;
    float q[6][2];
    const int n = hvol_outline(v, q);
    foot_of((const float (*)[2])q, n, &F);
    const int gabled = home_bay_gabled(v), capped = home_bay_capped(v);
    Foot Wc = F;   /* a gabled bay's canted walls; its roof's on the square (HM5d1); a capped one's run back (HM5d2) */
    if (gabled) foot_rect(v->x0, v->z0, v->x1, v->z1, &F);
    if (capped) cap_foot(v, &F);
    if (sx0 < sx1) foot_rect(sx0, v->z0, sx1, v->z1, &W);
    else W = F;
    Roof R;
    roof_of(g, v, &W, &F, cutW, cutE, &R);
    /* HM10b4b: the craftsman's design 3's veranda: its roof the section (home_shell_ins.c add_cr3), its piers and steps the
     * front's (craft_porch) */
    if (v->role == HV_PORCH && v->kind == HP_VERANDA && unit < g->nunit && g->style == HS_CRAFTSMAN && home_cr3_side(g, unit)) return;
    /* (and design 4's: its roof the beam's and the slabs', add_cr4) */
    if (v->role == HV_PORCH && v->kind == HP_VERANDA && unit < g->nunit && g->style == HS_CRAFTSMAN && home_cr4_side(g, unit)) return;
    /* (and design 5's: under the main's roof, carried out over it (roof_of)) */
    if (v->role == HV_PORCH && v->kind == HP_VERANDA && unit < g->nunit && g->style == HS_CRAFTSMAN && home_cr5_side(g, unit)) return;
    const int first = C->ns;
    int c3w = -1;
    const double dy = C->dy ? C->dy[unit] : 0.0;
    if (C->kit && C->lod == HSH_NEAR && !(v->role == HV_PORCH && (home_porch_recessed(v->kind) || v->kind == HP_CANOPY)) &&
        !(v->role == HV_WING && (v->kind == HWING_DRUM || v->kind == HWING_TDTOWER))) {   /* (HM5n2b2: a drum's cone is no rectangle's roof; HM10b2b: the tower's cap its own) */
        GROW(C->roof, C->nroof, C->caproof);
        HsRoof *hr = &C->roof[C->nroof++];
        hr->vol = (int8_t)vi; hr->unit = (int8_t)unit; hr->dy = dy; hr->R = R;
    }
    if (v->role == HV_PORCH) {
        if (home_porch_recessed(v->kind)) return;   /* an opening (add_front) */
        if (v->kind == HP_CANOPY && home_canopy_cast(g->style)) {
            /* HM5b2b: South Asia's and the walled compound's door hood, a cast slab like the RCC windows' chajjas, out over
             * the canopy's footprint (the kit sets nothing there) */
            if (C->lod == HSH_FAR) return;
            Solid *s = solid_new(C, unit, vi, 0);
            box_planes(s, v->x0, v->eaves - 0.12, v->z0, v->x1, v->eaves, v->z1 + 0.02, HF_WALL, HF_COPING, HF_WALL);
            for (int i = first; i < C->ns; ++i) solid_lift(&C->s[i], dy);
            return;
        }
        if (v->kind == HP_CANOPY && C->kit) return;   /* the kit's canopy on its brackets (home_character.c) */
        if (C->lod == HSH_FAR && v->kind != HP_ENCLOSED) return;
        /* its attic: a pediment and a ceiling (a flat-roofed one has none: its slab's soffit is its ceiling) */
        /* (HM5n2b1: a colonial portico's from its entablature's top: its tympanum closes the frieze over the level cornice) */
        if ((v->kind == HP_OPEN || v->kind == HP_VERANDA) && R.kind == HR_GABLE)
            C->body[vi][unit] = add_body(C, v, vi, unit, &R, g->style == HS_BUILDERCOLONIAL && v->kind == HP_OPEN && C->kit ?
                                         home_portico_foot(v) + PORTICO_S * PED_CORNICE_H : R.E, 1);
        else if (v->kind == HP_ENCLOSED) C->body[vi][unit] = add_body(C, v, vi, unit, &R, 0.0, 0);
        add_slabs(C, v, vi, unit, &R);
    } else if (home_carport(v)) {
        /* HM5n2a: a carport (the mid-century's, its sheet's panel 3): its thin flat roof out past posts at its free corners (the
         * main's side wall carries the rest), no walls; nothing far */
        if (C->lod == HSH_FAR) return;
        add_slabs(C, v, vi, unit, &R);
        const HVol *par = v->parent >= 0 ? &g->vol[v->parent] : NULL;
        const int mainW = par && fabs(v->x0 - par->x1) < 0.05;   /* the main on its x0 side */
        const double px = mainW ? v->x1 - 0.12 : v->x0 + 0.12, D = v->z1 - v->z0;
        const int n = (int)fmax(2.0, ceil(D / 3.2) + 1.0);
        for (int k = 0; k < n; ++k) {
            const double z = v->z0 + 0.12 + (D - 0.24) * k / (n - 1);
            Solid *ps = solid_new(C, unit, vi, 0);
            box_planes(ps, px - 0.06, 0.0, z - 0.06, px + 0.06, v->eaves, z + 0.06, HF_TRIM, NOFACE, NOFACE);
        }
    } else if (gabled) add_gabled_bay(C, v, vi, unit, &Wc, &R);
    else if (capped) add_capped_bay(C, v, vi, unit, &Wc, &R);
    else if (v->role == HV_WING && v->kind == HWING_DRUM && g->style == HS_TRIPLEDECKER) hs_td_drum(C, v, vi, unit);   /* HM10b2a */
    else if (v->role == HV_WING && v->kind == HWING_TDTOWER) hs_td_tower(C, v, vi, unit);   /* HM10b2b */
    else if (v->role == HV_WING && v->kind == HWING_DRUM) add_drum(C, v, vi, unit);   /* HM5n2b2 */
    else {
        if (v->role == HV_MAIN && unit < g->nunit && home_cr6_side(g, unit)) cr6_brick(C, v, vi, unit);   /* (HM10b4a2: before the body, its faces win) */
        c3w = v->role == HV_MAIN && unit < g->nunit && g->style == HS_CRAFTSMAN ? cr3_side_wall(C, vi, unit) : -1;   /* (HM10b4b) */
        C->body[vi][unit] = add_body(C, v, vi, unit, &R, v->y0, 0);
        add_slabs(C, v, vi, unit, &R);
        add_parapets(C, v, vi, unit, &R, sx0 < sx1);
    }
    /* HM10b2a: the concrete front's bay (the triple-decker's panel 2) clad all round in its street faces' precast panels */
    if (v->role == HV_BAY && g->style == HS_TRIPLEDECKER && home_unit_design(g, unit) == 2 && C->fin[unit].frontFin != 255)
        for (int i = first; i < C->ns; ++i)
            if (C->s[i].wallFin == C->fin[unit].wall && C->s[i].wallCol == C->fin[unit].wallCol) {
                C->s[i].wallFin = C->fin[unit].frontFin; C->s[i].wallCol = C->fin[unit].frontCol;
            }
    /* HM10b2b: the buttresses' bay (the triple-decker's panel 4) in precast panels on its shingle front, a cast band round it at
     * each floor (its body's sides 0.04 m out) */
    if (v->role == HV_BAY && g->style == HS_TRIPLEDECKER && home_unit_design(g, unit) == 4) {
        const uint8_t pc = home_td_precast(g, unit);
        for (int i = first; i < C->ns; ++i)
            if (C->s[i].wallFin == C->fin[unit].wall && C->s[i].wallCol == C->fin[unit].wallCol) { C->s[i].wallFin = HW_CONCRETE; C->s[i].wallCol = pc; }
        const int bb = C->body[vi][unit];
        if (C->lod == HSH_NEAR && bb >= 0)
            for (int k = 1; k < v->storeys; ++k) {
                const double fy = g->plinth + k * g->storeyH;
                Solid *s = solid_new(C, unit, vi, 0);
                const Solid *B = &C->s[bb];
                for (int q = 0; q < B->np; ++q)
                    if (fabs(B->pl[q].n[1]) < 0.1) {
                        const double *n = B->pl[q].n, d = B->pl[q].d + 0.04;
                        plane_at(s, n[0], 0.0, n[2], n[0] * d, 0.0, n[2] * d, n[2] > 0.7 ? NOFACE : HF_WALL);
                    }
                plane_at(s, 0, 1, 0, 0, fy + 0.1, 0, HF_COPING);
                plane_at(s, 0, -1, 0, 0, fy - 0.16, 0, HF_WALL);
                s->wallFin = HW_CONCRETE; s->wallCol = (uint8_t)(pc & 7u);
                for (int q = 0; q < s->np; ++q) s->noWin[q] = 1;
            }
    }
    /* HM10b4a1: the craftsman's design 2's block in its box's precast panels (its basement's rubble kept) */
    if (home_cr2_part(v) && unit < g->nunit) {
        const uint8_t pc = home_cr2_precast(g, unit);
        for (int i = first; i < C->ns; ++i)
            if (C->s[i].wallFin == C->fin[unit].wall && C->s[i].wallCol == C->fin[unit].wallCol) { C->s[i].wallFin = HW_CONCRETE; C->s[i].wallCol = pc; }
    }
    for (int i = first; i < C->ns; ++i) solid_lift(&C->s[i], dy);
    /* HM10b4b (each lifted as it is made): the craftsman's design 3's block's other walls, its loggia carved from the body */
    if (c3w >= 0) cr3_block(C, vi, unit, c3w);
    /* HM5n2b2 (each lifted as it is made): a bell tower's belfry and its tiles; a bell gable on the street gable */
    if (v->role == HV_WING && v->kind == HWING_TOWER) add_belfry(C, v, vi, unit);
    if (v->gtop) add_bell_gable(C, v, vi, unit);
}

/* A party wall's upstand through a stepped (or a style's) row's roof, or a flat row's dividing parapet. */
static void add_upstand(Ctx *C, const HParty *p) {
    const HGraph *g = C->g;
    const HVol *v = &g->vol[p->vol];
    const double da = C->dy ? C->dy[p->a] : 0.0, db = C->dy ? C->dy[p->b] : 0.0;
    const int st = g->style == HS_VICTORIAN || g->style == HS_GEORGIAN || g->style == HS_TOWNHOUSE || g->style == HS_SHOPHOUSE ||
                   g->style == HS_CHINA || g->style == HS_ROWHOUSE;
    if (C->lod == HSH_FAR || (v->roof != HR_FLAT && fabs(da - db) < 1e-3 && !st)) return;
    const int hi = da >= db ? p->a : p->b;
    /* an unevenly built flat row: the dividing parapet stands to the lower unit's top (the taller one's deck has its
     * own parapet over it: add_parapets) */
    HVol ua, ub;
    const HVol *va = home_unit_vol(g, p->vol, p->a, &ua), *vb = home_unit_vol(g, p->vol, p->b, &ub);
    if (v->roof == HR_FLAT && va->storeys != vb->storeys) {
        const int lo = va->top + da <= vb->top + db ? p->a : p->b;
        const HVol *vl = lo == p->a ? va : vb;
        Solid *s = solid_new(C, lo, p->vol, 0);
        plane_at(s, -1, 0, 0, p->x - 0.12, 0, 0, HF_WALL); s->noWin[s->np - 1] = 1;
        plane_at(s, 1, 0, 0, p->x + 0.12, 0, 0, HF_WALL);  s->noWin[s->np - 1] = 1;
        plane_at(s, 0, 0, -1, 0, 0, v->z0, HF_WALL);       s->noWin[s->np - 1] = 1;
        plane_at(s, 0, 0, 1, 0, 0, v->z1, HF_WALL);        s->noWin[s->np - 1] = 1;
        plane_at(s, 0, -1, 0, 0, vl->eaves - 0.5, 0, NOFACE);
        plane_at(s, 0, 1, 0, 0, vl->top, 0, HF_COPING);
        solid_lift(s, lo == p->a ? da : db);
        return;
    }
    Solid *s = solid_new(C, hi, p->vol, 0);
    const double half = v->roof == HR_FLAT ? 0.12 : 0.15;
    plane_at(s, -1, 0, 0, p->x - half, 0, 0, HF_WALL); s->noWin[s->np - 1] = 1;
    plane_at(s, 1, 0, 0, p->x + half, 0, 0, HF_WALL);  s->noWin[s->np - 1] = 1;
    plane_at(s, 0, 0, -1, 0, 0, v->z0, HF_WALL);       s->noWin[s->np - 1] = 1;
    plane_at(s, 0, 0, 1, 0, 0, v->z1, HF_WALL);        s->noWin[s->np - 1] = 1;
    plane_at(s, 0, -1, 0, 0, v->eaves - 0.5, 0, NOFACE);
    if (v->roof == HR_FLAT) plane_at(s, 0, 1, 0, 0, v->top, 0, HF_COPING);
    else {
        Foot W;
        foot_rect(v->x0, v->z0, v->x1, v->z1, &W);
        Roof R;
        roof_of(g, v, &W, &W, 0, 0, &R);
        for (int e = 0; e < R.F.n; ++e) {
            if (R.role[e] != ER_EAVES) continue;
            double p4[4];
            eaves_plane(&R, e, UPSTAND, p4);
            add_plane4(s, p4, HF_COPING);
        }
    }
    solid_lift(s, da >= db ? da : db);
}

/* A chimney stack and its cap; a stack outside its gable wall stands on the ground. */
static void add_stack(Ctx *C, const HChimney *k) {
    const HGraph *g = C->g;
    const HVol *v = &g->vol[k->vol];
    int unit = k->unit >= 0 && k->unit < g->nunit ? k->unit : 0;
    if (k->on == HC_PARTY && unit + 1 < g->nunit && C->dy && C->dy[unit + 1] > C->dy[unit]) unit++;
    const double x0 = k->x - 0.5 * k->w, x1 = k->x + 0.5 * k->w, z0 = k->z - 0.5 * k->d, z1 = k->z + 0.5 * k->d;
    const int outside = x1 < v->x0 + 0.01f || x0 > v->x1 - 0.01f || z1 < v->z0 + 0.01f || z0 > v->z1 - 0.01f;
    const double yb = outside || k->on == HC_MASS ? 0.0 : v->eaves - 0.6, top = k->top;
    const double dy = C->dy ? C->dy[unit] : 0.0;
    Solid *s = solid_new(C, unit, k->vol, 0);
    s->wallFin = C->fin[unit].stack; s->wallCol = C->fin[unit].stackCol;
    if (C->lod == HSH_FAR) { box_planes(s, x0, yb, z0, x1, top, z1, HF_CHIMNEY, HF_COPING, NOFACE); solid_lift(s, dy); return; }
    if (C->kit && k->on != HC_MASS) {   /* (HM5n2a: a mass takes the plain cap below, no pots) */
        /* the kit's corbelled cap and its pots (hk_chimney_top) stand over the stack's top */
        box_planes(s, x0, yb, z0, x1, top, z1, HF_CHIMNEY, HF_COPING, NOFACE);
        solid_lift(s, dy);
        GROW(C->stack, C->nstack, C->capstack);
        HsStack *hs = &C->stack[C->nstack++];
        hs->unit = (int8_t)unit; hs->chim = (int8_t)(k - g->chim);
        hs->x = k->x; hs->z = k->z; hs->w = k->w; hs->d = k->d; hs->top = top + dy;
        return;
    }
    box_planes(s, x0, yb, z0, x1, top - 0.12, z1, HF_CHIMNEY, NOFACE, NOFACE);
    solid_lift(s, dy);
    Solid *c = solid_new(C, unit, k->vol, 0);
    c->wallFin = C->fin[unit].stack; c->wallCol = C->fin[unit].stackCol;
    box_planes(c, x0 - 0.06, top - 0.18, z0 - 0.06, x1 + 0.06, top, z1 + 0.06, HF_COPING, HF_COPING, HF_COPING);
    solid_lift(c, dy);
}

/* ---------------------------------------------------------------------------
 * Openings, steps, posts (near)
 * ------------------------------------------------------------------------- */

/* An opening in host's wall: along the wall (its outward normal m, the way across it e) from a, across w,
 * from y0 to y1, set back `depth` behind the wall's face (at `wall`, its offset along m). Its faces: the
 * back's `back`, the rest reveals. */
static int add_opening_arch(Ctx *C, int host, int unit, const double m[2], const double e[2], double ax, double az, double w,
                            double y0, double y1, double depth, int back, uint32_t aux, double rise, int pointed);
static int add_opening(Ctx *C, int host, int unit, const double m[2], const double e[2], double ax, double az, double w,
                       double y0, double y1, double depth, int back, uint32_t aux) {
    return add_opening_arch(C, host, unit, m, e, ax, az, w, y0, y1, depth, back, aux, 0.0, 0);
}
/* The pointed arch (HM5b2b): the kit's two-centred one (pmodel_region.h HK_ARCH_*: jambs 1.6 m apart, each side an arc round
 * a centre 0.3 m across the middle at the springing, 1.0583 m from the springing to the point) stretched to an opening w
 * wide and rise high. Its tangents at K points up each side as planes: (along, up) normals and points from the springing's
 * middle (pointed_tangent). An affine stretch of a convex shape is convex, so the opening stays one convex solid. */
#define PARCH_W  1.6
#define PARCH_E  0.3
#define PARCH_R  1.0583005244258363   /* sqrt((0.8 + 0.3)^2 - 0.3^2) */
static void pointed_tangent(double w, double rise, int k, int K, int right, double n[2], double p[2]) {
    const double r = 0.5 * PARCH_W + PARCH_E, tm = acos(PARCH_E / r), t = tm * k / K;
    const double sx = w / PARCH_W, sy = rise / PARCH_R;
    double nx = -cos(t), ny = sin(t), px = PARCH_E - r * cos(t), py = r * sin(t);   /* the left side, from the middle */
    if (right) { nx = -nx; px = -px; }
    n[0] = nx / sx; n[1] = ny / sy;   /* a normal stretched by the inverse */
    const double l = sqrt(n[0] * n[0] + n[1] * n[1]);
    n[0] /= l; n[1] /= l;
    p[0] = px * sx; p[1] = py * sy;
}
/* ...with an arched head (HM5e1): y1 its springing, rise its arch's over that (a half circle at most, w / 2), the head
 * a polygon of tangent planes round the arc (convex, as every solid here); pointed 1 (HM5b2b): the Middle East's two-centred
 * arch instead (pointed_tangent), any rise; 2 (HM5b2c): the kit's half circle stretched to w by rise (home_arch_kind). */
static int add_opening_arch(Ctx *C, int host, int unit, const double m[2], const double e[2], double ax, double az, double w,
                            double y0, double y1, double depth, int back, uint32_t aux, double rise, int pointed) {
    if (host < 0) return -1;
    Solid *s = solid_new(C, unit, C->s[host].vol, 1);
    s->host = host;
    s->aux = aux;
    s->flush = back == HF_GARAGE;   /* (HM10b3a: a garage door, a lock-up's, a shop's shutter: down to the ground) */
    s->wallFin = C->s[host].wallFin; s->wallCol = C->s[host].wallCol;   /* (its reveals its host's: HM10b2a's precast bay on brick) */
    /* (HM10b4a2: the craftsman's design 6's upper storey brick over its boards: the reveals there its brick (cr6_brick)) */
    if (C->s[host].kind == SK_BODY && C->s[host].vol >= 0 && unit >= 0 && unit < C->g->nunit && C->g->vol[C->s[host].vol].role == HV_MAIN &&
        home_cr6_side(C->g, unit) && y0 > C->g->plinth + C->g->storeyH - 0.05) { s->wallFin = HW_BRICK; s->wallCol = home_cr6_brick(C->g, unit); }
    const double out = 0.02;
    /* front (open), back, the two jambs, head and sill */
    plane_at(s, m[0], 0, m[1], ax + m[0] * out, 0, az + m[1] * out, NOFACE);
    plane_at(s, -m[0], 0, -m[1], ax - m[0] * depth, 0, az - m[1] * depth, back);
    plane_at(s, -e[0], 0, -e[1], ax, 0, az, HF_REVEAL);
    plane_at(s, e[0], 0, e[1], ax + e[0] * w, 0, az + e[1] * w, HF_REVEAL);
    /* (a pointed head's crown is its point: the plane over it stands clear, faceless) */
    plane_at(s, 0, 1, 0, 0, y1 + rise + (pointed == 1 ? 0.01 : 0.0), 0, pointed == 1 && rise > 0.02 ? NOFACE : HF_REVEAL);
    plane_at(s, 0, -1, 0, 0, y0, 0, back == HF_GARAGE ? NOFACE : HF_REVEAL);
    if (pointed == 1 && rise > 0.02) {
        const int K = w > 1.3 ? 4 : 3;   /* (facets a side: the semi's near shell keeps its 700 triangles) */
        const double cs = 0.5 * w;
        for (int side = 0; side < 2; ++side)
            for (int k = 1; k <= K; ++k) {
                double n[2], p[2];
                pointed_tangent(w, rise, k, K, side, n, p);
                const double px = ax + e[0] * (cs + p[0]), pz = az + e[1] * (cs + p[0]);
                plane_at(s, e[0] * n[0], n[1], e[1] * n[0], px, y1 + p[1], pz, HF_REVEAL);
            }
    } else if (pointed == 3) {
        /* HM9b2: a porthole: the circle inscribed in w by y1 - y0, a sixteen-sided polygon (the box's four sides and twelve
         * tangents between) */
        const double R = 0.5 * fmin(w, y1 - y0), cs = 0.5 * w, cy = 0.5 * (y0 + y1);
        for (int k = 0; k < 16; ++k) {
            if (k % 4 == 0) continue;
            const double t = PI_D * k / 8.0, ce = cos(t), su = sin(t);
            const double px = ax + e[0] * (cs + R * ce), pz = az + e[1] * (cs + R * ce), py = cy + R * su;
            plane_at(s, e[0] * ce, su, e[1] * ce, px, py, pz, HF_REVEAL);
        }
    } else if (pointed == 2 && rise > 0.02) {
        /* HM5b2c: the kit's half circle (HK_RARCH_*) stretched to w by rise: an ellipse's tangents, three a side */
        const double half = 0.5 * w, cs = 0.5 * w;
        static const double T[6] = { 0.19634954, 0.58904862, 0.98174770, 2.15984495, 2.55254403, 2.94524311 };   /* (2k+1) pi / 16, k 0-2, 5-7 */
        for (int k = 0; k < 6; ++k) {
            const double ce = cos(T[k]), su = sin(T[k]);
            double nx = ce / half, ny = su / rise;
            const double l = sqrt(nx * nx + ny * ny);
            nx /= l; ny /= l;
            const double px = ax + e[0] * (cs + half * ce), pz = az + e[1] * (cs + half * ce), py = y1 + rise * su;
            plane_at(s, e[0] * nx, ny, e[1] * nx, px, py, pz, HF_REVEAL);
        }
    } else if (rise > 0.02) {
        /* the arc through both springings and the crown: radius R, its centre under the crown */
        const double half = 0.5 * w, r = fmin(rise, half), R = (half * half + r * r) / (2.0 * r);
        const double cs = 0.5 * w, cy = y1 + r - R;                       /* centre: along the opening, up */
        const double t0 = asin(fmax(-1.0, fmin(1.0, (y1 - cy) / R)));    /* the springing's angle over the horizontal */
        const int K = r > 0.45 * w ? 8 : 5;
        for (int k = 0; k <= K; ++k) {
            const double t = t0 + (PI_D - 2.0 * t0) * k / K;
            const double ce = cos(t), su = sin(t);
            if (su > 0.9995 || fabs(ce) > 0.9995) continue;               /* the crown's and the jambs' planes are there */
            /* the tangent at angle t: n = (cos t) e + (sin t) up, through the arc's point */
            const double px = ax + e[0] * (cs + R * ce), pz = az + e[1] * (cs + R * ce), py = cy + R * su;
            plane_at(s, e[0] * ce, su, e[1] * ce, px, py, pz, HF_REVEAL);
        }
    }
    s->o[0] = ax - m[0] * depth; s->o[1] = y0; s->o[2] = az - m[1] * depth;
    s->t[0] = e[0]; s->t[1] = 0.0; s->t[2] = e[1];
    solid_lift(s, C->dy ? C->dy[unit] : 0.0);
    return (int)(s - C->s);
}

static uint32_t opening_aux(double w, double h, int pattern) {
    const uint32_t cw = (uint32_t)fmin(1023.0, w * 100.0 + 0.5), ch = (uint32_t)fmin(1023.0, h * 100.0 + 0.5);
    return cw << HOUSE_AUX_W | ch << HOUSE_AUX_H | (uint32_t)(pattern & 15) << HOUSE_AUX_PATTERN;
}

/* HM6b: the windows' dressing by region (house_surf.h HWD_*, in PLAN_REGION_* order), Japan's its own */
_Static_assert(HWD_NA == PLAN_REGION_NA && HWD_UK == PLAN_REGION_UK && HWD_SEU == PLAN_REGION_SEU && HWD_EAS == PLAN_REGION_EAS &&
               HWD_SEA == PLAN_REGION_SEA && HWD_SAS == PLAN_REGION_SAS && HWD_MENA == PLAN_REGION_MENA &&
               HWD_SSA == PLAN_REGION_SSA && HWD_LAT == PLAN_REGION_LAT && HWD_JAPAN == PLAN_REGION_COUNT, "HWD_* follow PLAN_REGION_*");
int home_window_dress(const HGraph *g) {
    if (g->style == HS_JAPAN) return HWD_JAPAN;
    return g->region >= 0 && g->region < PLAN_REGION_COUNT ? g->region : HWD_NA;
}

/* HM6b: a shop's hours: most a day's trading (7-19) or the long day (10-23), some mornings, evenings or late, a few never shut,
 * one in ten empty (its shutter never up) */
uint8_t home_shop_hours(uint32_t unitSeed) {
    const uint32_t h = hash_combine(unitSeed, 0x5408u);
    const float u = hash_float(h);
    const uint8_t jitter = (uint8_t)(hash_combine(h, 1u) & 15u);
    if (u < 0.10f) return (uint8_t)HOUSE_SHOP_VACANT;
    const int kind = u < 0.16f ? NB_HOURS_ALWAYS : u < 0.50f ? NB_HOURS_DAY : u < 0.78f ? NB_HOURS_ALLDAY : u < 0.86f ? NB_HOURS_MORNING
                   : u < 0.94f ? NB_HOURS_EVENING : NB_HOURS_LATE;
    return (uint8_t)(kind == NB_HOURS_ALWAYS ? 0 : kind | jitter << 3);
}
int home_shop_white(uint32_t unitSeed) {
    return hash_float(hash_combine(hash_combine(unitSeed, 0x5409u), 2u)) >= 0.55f ? NB_WHITE_5000 : NB_WHITE_3000;
}

/* HM6c1: the numbers along a street. The street's direction one way round (east, else south) and the position of the unit's
 * middle along it, in steps of 3.5 m (narrower than any house, so neighbours differ), from a start of the street's own: the
 * side walking that way odd, the other even. */
int home_unit_number(const HGraph *g, int u) {
    if (u < 0 || u >= g->nunit) return 1;
    const HUnit *U = &g->unit[u];
    const double um = 0.5 * (U->x0 + U->x1) + g->u0;
    const double x = g->ox + um * g->tx, z = g->oz + um * g->tz;
    const int fwd = g->tx > 1e-3f || (fabsf(g->tx) <= 1e-3f && g->tz > 0.0f);
    const double cx = fwd ? g->tx : -g->tx, cz = fwd ? g->tz : -g->tz;
    const long step = (long)floor((x * cx + z * cz) / 3.5);
    const long base = (long)(hash_combine(g->road, 0x4E55u) % 97u);
    const long k = ((step + base) % 300 + 300) % 300;
    return (int)(2 * k + (fwd ? 1 : 2));
}
int home_number_kind(const HGraph *g, int u) {
    const float r = hash_float(hash_combine(u >= 0 && u < g->nunit ? g->unit[u].seed : g->seed, 0x4E56u));
    if (g->style == HS_JAPAN) return HN_JAPAN;
    switch (home_style_region(g->style)) {
    case PLAN_REGION_NA:   return r < 0.7f ? HN_PLAQUE : HN_CERAMIC;
    case PLAN_REGION_UK:   return r < 0.7f ? HN_CERAMIC : HN_PLAQUE;
    case PLAN_REGION_SEU:  return r < 0.5f ? HN_TILE : HN_ENAMEL;
    case PLAN_REGION_EAS:  return HN_ENAMEL;
    case PLAN_REGION_SEA:  return r < 0.6f ? HN_PAINTED : HN_ENAMEL;
    case PLAN_REGION_MENA: return r < 0.6f ? HN_PAINTED : HN_TILE;
    case PLAN_REGION_LAT:  return r < 0.6f ? HN_TILE : HN_PAINTED;
    default:               return HN_PAINTED;
    }
}
void home_number_plate(const HGraph *g, int u, float *w, float *h) {
    const int digits = home_unit_number(g, u) >= 100 ? 3 : home_unit_number(g, u) >= 10 ? 2 : 1;
    switch (home_number_kind(g, u)) {
    case HN_CERAMIC: *w = 0.10f + 0.05f * (float)digits; *h = 0.11f; break;
    case HN_PLAQUE:  *w = 0.12f + 0.07f * (float)digits; *h = 0.13f; break;
    case HN_ENAMEL:  *w = 0.11f + 0.04f * (float)digits; *h = 0.12f; break;
    case HN_TILE:    *w = 0.15f; *h = 0.15f; break;
    case HN_JAPAN:   *w = 0.09f; *h = 0.26f; break;
    default:         *w = 0.10f + 0.045f * (float)digits; *h = 0.12f; break;
    }
}

/* home_shell_internal.h's makings, for home_shell_ins.c */
Solid   *hs_solid_new(Ctx *C, int unit, int vol, int neg) { return solid_new(C, unit, vol, neg); }
void     hs_plane(Solid *s, double nx, double ny, double nz, double qx, double qy, double qz, int surf) { plane_at(s, nx, ny, nz, qx, qy, qz, surf); }
void     hs_lift(Solid *s, double dy) { solid_lift(s, dy); }
Solid   *hs_box(Ctx *C, int unit, int vol, double x0, double y0, double z0, double x1, double y1, double z1, int side, int top, int bot) {
    Solid *s = solid_new(C, unit, vol, 0);
    box_planes(s, x0, y0, z0, x1, y1, z1, side, top, bot);
    return s;
}
int      hs_opening(Ctx *C, int host, int unit, const double m[2], const double e[2], double ax, double az, double w,
                    double y0, double y1, double depth, int back, uint32_t aux) { return add_opening(C, host, unit, m, e, ax, az, w, y0, y1, depth, back, aux); }
uint32_t hs_opening_aux(double w, double h, int pattern) { return opening_aux(w, h, pattern); }
int      hs_opening_round(Ctx *C, int host, int unit, const double m[2], const double e[2], double ax, double az, double d,
                          double y0, double depth, int back, uint32_t aux) {
    return add_opening_arch(C, host, unit, m, e, ax, az, d, y0, y0 + d, depth, back, aux, 0.0, 3);
}

/* Whether a box (corners lo, hi) meets any solid (other than the volume's own; a window's ignores the balconies, HM5e2,
 * whose rules keep them off the windows they don't open from) */
static int box_blocked_by(const Ctx *C, int vi, int unit, const double *lo, const double *hi, int balc) {
    for (int i = 0; i < C->ns; ++i) {
        const Solid *s = &C->s[i];
        if (s->neg || !s->live || (s->vol == vi && s->unit == unit && s->kind != SK_OTHER) || (!balc && s->kind == SK_BALC)) continue;
        if (!boxes_meet(lo, hi, s->mn, s->mx, 0.0)) continue;
        int sep = 0;
        for (int j = 0; j < s->np && !sep; ++j) {
            sep = 1;
            for (int c = 0; c < 8 && sep; ++c) {
                const double p[3] = { c & 1 ? hi[0] : lo[0], c & 2 ? hi[1] : lo[1], c & 4 ? hi[2] : lo[2] };
                sep = dot3(s->pl[j].n, p) >= s->pl[j].d;
            }
        }
        if (!sep) return 1;
    }
    return 0;
}
static int box_blocked(const Ctx *C, int vi, int unit, const double *lo, const double *hi) { return box_blocked_by(C, vi, unit, lo, hi, 0); }

/* The windows of volume vi's body (a row's main's slice for unit): each wall that faces out, each storey, a
 * window in each bay of about 2.7 m (section 13.7) where nothing stands in front of it and no door is. */
/* Whether a ground-storey window centred at (x, z) on its wall stands where its unit's ground floor is carved out (a five-
 * foot way, pilotis, a reveal) or its shop front is (HM5e1). */
static int ground_taken(const HGraph *g, int unit, double x, double z, double hw, int front) {
    for (int i = 0; i < g->nvol; ++i) {
        const HVol *p = &g->vol[i];
        if (p->role != HV_PORCH || p->unit != unit || !home_porch_recessed(p->kind)) continue;
        const double pad = p->kind == HP_PILOTIS ? PILOTIS_COL + 0.5 : 0.3;
        if (x + hw > p->x0 - pad && x - hw < p->x1 + pad && z > p->z0 - 0.6 && z < p->z1 + (p->kind == HP_PILOTIS ? 0.2 : -0.05)) return 1;
    }
    const HUnit *u = &g->unit[unit];
    if (front && u->shopX1 > u->shopX0 && z < g->vol[0].z0 + 2.5 && x + hw > u->shopX0 - 0.3 && x - hw < u->shopX1 + 0.3) return 1;
    return 0;
}

/* An RCC window's chajja (HM5e1, the South Asian sheet): a thin concrete sunshade slab over its head, 0.5 m out. */
static void add_chajja(Ctx *C, int vi, int unit, const double m[2], const double e[2], double at, double a0, double w, double head) {
    const double dy = C->dy ? C->dy[unit] : 0.0, out = 0.5, y0 = head + 0.1, y1 = head + 0.2;
    const double s0 = a0 - 0.18, s1 = a0 + w + 0.18;
    double lo[3] = { 1e30, y0 + dy, 1e30 }, hi[3] = { -1e30, y1 + dy, -1e30 };
    for (int a = 0; a < 2; ++a)
        for (int b = 0; b < 2; ++b) {
            const double ss = a ? s1 : s0, o = b ? out : 0.02;
            const double x = m[0] * (at + o) + e[0] * ss, z = m[1] * (at + o) + e[1] * ss;
            lo[0] = fmin(lo[0], x); hi[0] = fmax(hi[0], x); lo[2] = fmin(lo[2], z); hi[2] = fmax(hi[2], z);
        }
    if (box_blocked(C, vi, unit, lo, hi)) return;
    Solid *s = solid_new(C, unit, vi, 0);
    plane_at(s, m[0], 0, m[1], m[0] * (at + out), 0, m[1] * (at + out), HF_WALL);
    s->noWin[s->np - 1] = 1;
    plane_at(s, -m[0], 0, -m[1], m[0] * (at - 0.03), 0, m[1] * (at - 0.03), NOFACE);
    plane_at(s, e[0], 0, e[1], e[0] * s1, 0, e[1] * s1, HF_WALL);
    s->noWin[s->np - 1] = 1;
    plane_at(s, -e[0], 0, -e[1], e[0] * s0, 0, e[1] * s0, HF_WALL);
    s->noWin[s->np - 1] = 1;
    plane_at(s, 0, 1, 0, 0, y1, 0, HF_COPING);
    plane_at(s, 0, -1, 0, 0, y0, 0, HF_WALL);
    solid_lift(s, dy);
}

/* ---------------------------------------------------------------------------
 * Balconies (HM5e2; the graph's HBalcony, placed by home_balcony.c)
 * ------------------------------------------------------------------------- */

/* The balcony of a unit's storey whose span holds x (along its main's front), or -1. */
static int balc_at(const HGraph *g, int unit, int storey, double x) {
    for (int i = 0; i < g->nbalc; ++i) {
        const HBalcony *b = &g->balc[i];
        if (b->unit == unit && b->storey == storey && x > b->x0 && x < b->x1) return i;
    }
    return -1;
}

/* A balcony slab's top: stone in Britain and Southern Europe, tiles in the Middle East, Africa and the link house's,
 * else the concrete's own. */
static int balc_step(int style) {
    switch (style) {
    case HS_GEORGIAN: case HS_TOWNHOUSE: case HS_SEU_VILLA: return HST_STONE;
    case HS_MENA_VILLA: case HS_WALLED: case HS_LINKHOUSE: return HST_TILE;
    default: return HST_CONCRETE;
    }
}

/* A box standing out of the front wall (its face at z, facing -z): x0..x1, from zf (its front) back into the wall to
 * zb, y0..y1 over the unit's floor; its front and ends `edge`, its top and underside. */
static Solid *balc_box(Ctx *C, int unit, int vi, double x0, double x1, double zf, double zb, double y0, double y1, int edge, int top, int bot) {
    Solid *s = solid_new(C, unit, vi, 0);
    s->kind = SK_BALC;
    plane_at(s, -1, 0, 0, x0, 0, 0, edge); s->noWin[s->np - 1] = 1;
    plane_at(s, 1, 0, 0, x1, 0, 0, edge);  s->noWin[s->np - 1] = 1;
    plane_at(s, 0, 0, -1, 0, 0, zf, edge); s->noWin[s->np - 1] = 1;
    plane_at(s, 0, 0, 1, 0, 0, zb, NOFACE);
    plane_at(s, 0, 1, 0, 0, y1, 0, top);
    plane_at(s, 0, -1, 0, 0, y0, 0, bot);
    solid_lift(s, C->dy ? C->dy[unit] : 0.0);
    return s;
}

/* What of the balconies stands out of the walls, at both levels: slabs (a balconette's ledge), a glazed one's upstand and
 * the slab over it where no balcony over it serves. Carved ones are the near shell's (add_balcony_carves). */
static void add_balcony_solids(Ctx *C) {
    const HGraph *g = C->g;
    for (int i = 0; i < g->nbalc; ++i) {
        const HBalcony *b = &g->balc[i];
        if (home_balcony_carved(b->kind) || b->unit < 0 || b->unit >= g->nunit) continue;
        const int u = b->unit, vi = b->vol;
        const double y = home_balcony_floor(g, b), zf = b->z - b->depth, zb = b->z + 0.03;
        if (C->lod == HSH_FAR && b->rail == HBL_TIMBER) continue;   /* (HM5b2c: the colonial's, thin, in its deep eaves' shade) */
        if (b->kind == HBK_BALCONETTE) {
            Solid *s = balc_box(C, u, vi, b->x0, b->x1, zf, zb, y - 0.12, y, HF_COPING, HF_STEP, HF_COPING);
            s->stepFin = HST_STONE;
            continue;
        }
        Solid *s = balc_box(C, u, vi, b->x0, b->x1, zf, zb, y - BALC_SLAB, y, HF_COPING, HF_STEP, HF_SOFFIT);
        s->stepFin = (uint8_t)balc_step(g->style);
        if (b->kind != HBK_GLAZED) continue;
        /* the glazed one's upstand (its front and ends, the unit's wall), the glass over it the kit's */
        const double t = 0.12, h = 0.95;
        balc_box(C, u, vi, b->x0, b->x1, zf, zf + t, y, y + h, HF_WALL, HF_COPING, NOFACE);
        balc_box(C, u, vi, b->x0, b->x0 + t, zf + t - 0.01, zb, y, y + h, HF_WALL, HF_COPING, NOFACE);
        balc_box(C, u, vi, b->x1 - t, b->x1, zf + t - 0.01, zb, y, y + h, HF_WALL, HF_COPING, NOFACE);
        /* the slab over it: the next storey's balcony where one covers it, else its own under the next floor or the eaves */
        int over = 0;
        for (int j = 0; j < g->nbalc && !over; ++j) {
            const HBalcony *o = &g->balc[j];
            over = o->unit == b->unit && o->storey == b->storey + 1 && !home_balcony_carved(o->kind) &&
                   o->x0 <= b->x0 + 0.01 && o->x1 >= b->x1 - 0.01 && o->depth >= b->depth - 0.01;
        }
        if (over) continue;
        HVol own;
        const HVol *m = home_unit_vol(g, vi, u, &own);
        const double top = fmin(y + BALC_DROP + g->storeyH - BALC_DROP, m->eaves - 0.02);
        balc_box(C, u, vi, b->x0, b->x1, zf, zb, top - BALC_SLAB, top, HF_COPING, HF_COPING, HF_SOFFIT);
    }
}

/* ---------------------------------------------------------------------------
 * Boundaries and gates (HM5e3; the graph's HBound, HGate and kiosk, set by home_bound.c)
 * ------------------------------------------------------------------------- */

/* (bot: its underside, where it stands off the ground: a coping's or a pier cap's overhang, a lintel over a gateway; NOFACE
 * on the ground) */
static Solid *bound_box(Ctx *C, int unit, double dy, double x0, double y0, double z0, double x1, double y1, double z1, int side, int top,
                        int bot, int fin, int col) {
    Solid *s = solid_new(C, unit, -1, 0);
    s->wallFin = (uint8_t)fin; s->wallCol = (uint8_t)col;
    box_planes(s, x0, y0, z0, x1, y1, z1, side, top, bot);
    for (int i = 0; i < s->np; ++i) s->noWin[i] = 1;
    solid_lift(s, dy);
    return s;
}

/* A gabled roof as one solid: its ridge along x (alongX) or z, over a0..a1 along it and c0..c1 across, its eaves at y0
 * rising `rise` to the ridge, `thick` deep at its eaves (its soffit flat under it). Its slopes the house's roof covering,
 * its gable ends `ends`. China's tile cap on a wall, its gatehouse's roof. */
static void roof_prism(Ctx *C, int unit, double dy, int alongX, double a0, double a1, double c0, double c1, double y0, double rise,
                       double thick, int ends) {
    Solid *s = solid_new(C, unit, -1, 0);
    if (C->g->style == HS_CHINA || home_hanok(C->g)) { s->roofFin = HRM_GLAZED; s->roofCol = 0; }   /* the sheet's dark grey tile, whatever the house's roof */
    const double half = 0.5 * (c1 - c0);
    if (alongX) {
        plane_at(s, 0, half, rise, 0, y0, c1, HF_ROOF);
        plane_at(s, 0, half, -rise, 0, y0, c0, HF_ROOF);
        plane_at(s, -1, 0, 0, a0, 0, 0, ends);
        plane_at(s, 1, 0, 0, a1, 0, 0, ends);
        plane_at(s, 0, 0, 1, 0, 0, c1, HF_FASCIA);
        plane_at(s, 0, 0, -1, 0, 0, c0, HF_FASCIA);
    } else {
        plane_at(s, rise, half, 0, c1, y0, 0, HF_ROOF);
        plane_at(s, -rise, half, 0, c0, y0, 0, HF_ROOF);
        plane_at(s, 0, 0, -1, 0, 0, a0, ends);
        plane_at(s, 0, 0, 1, 0, 0, a1, ends);
        plane_at(s, 1, 0, 0, c1, 0, 0, HF_FASCIA);
        plane_at(s, -1, 0, 0, c0, 0, 0, HF_FASCIA);
    }
    plane_at(s, 0, -1, 0, 0, y0 - thick, 0, HF_SOFFIT);
    for (int i = 0; i < s->np; ++i) s->noWin[i] = 1;
    solid_lift(s, dy);
}

/* The gate kiosk (the walled compound's): a small rendered room beside the gate, its front in the wall's line with a
 * window to the street, its door to the yard, under a hipped roof of the house's covering. */
static void add_kiosk(Ctx *C, const HSite *k) {
    const HGraph *g = C->g;
    const int u = k->unit;
    const double dy = C->dy ? C->dy[u] : 0.0;
    double wallTop = 0.0;
    for (int i = 0; i < g->nbound; ++i)
        if (g->bound[i].unit == u && home_bound_drawn(g, &g->bound[i])) wallTop = fmax(wallTop, g->bound[i].h + g->bound[i].th);
    const double Ye = fmax(2.5, wallTop + 0.25), ov = 0.35, tp = tan(25.0 * PI_D / 180.0);
    const int host = (int)C->ns;
    Solid *b = solid_new(C, u, -1, 0);
    box_planes(b, k->x0, 0.0, k->z0, k->x1, Ye, k->z1, HF_WALL, NOFACE, NOFACE);
    for (int i = 0; i < b->np; ++i) b->noWin[i] = 1;
    solid_lift(b, dy);
    /* the roof: four slopes through the wall plates, the overhang's fascias, a flat soffit */
    Solid *r = solid_new(C, u, -1, 0);
    const double ct = cos(atan(tp)), st = sin(atan(tp));
    plane_at(r, 0, ct, -st, 0, Ye, k->z0, HF_ROOF);
    plane_at(r, 0, ct, st, 0, Ye, k->z1, HF_ROOF);
    plane_at(r, -st, ct, 0, k->x0, Ye, 0, HF_ROOF);
    plane_at(r, st, ct, 0, k->x1, Ye, 0, HF_ROOF);
    plane_at(r, 0, 0, -1, 0, 0, k->z0 - ov, HF_FASCIA);
    plane_at(r, 0, 0, 1, 0, 0, k->z1 + ov, HF_FASCIA);
    plane_at(r, -1, 0, 0, k->x0 - ov, 0, 0, HF_FASCIA);
    plane_at(r, 1, 0, 0, k->x1 + ov, 0, 0, HF_FASCIA);
    plane_at(r, 0, -1, 0, 0, Ye - ov * tp - 0.12, 0, HF_SOFFIT);
    for (int i = 0; i < r->np; ++i) r->noWin[i] = 1;
    solid_lift(r, dy);
    if (C->lod != HSH_NEAR) return;
    const double ms[2] = { 0.0, -1.0 }, es[2] = { 1.0, 0.0 }, mb[2] = { 0.0, 1.0 }, eb[2] = { -1.0, 0.0 };
    const double kw = k->x1 - k->x0, ww = fmin(0.9, kw - 0.8);
    if (ww > 0.4) add_opening(C, host, u, ms, es, k->x0 + 0.5 * (kw - ww), k->z0, ww, 1.15, 1.95, 0.12, HF_GLASS, opening_aux(ww, 0.8, C->fin[u].glazing));
    add_opening(C, host, u, mb, eb, k->x1 - 0.3, k->z1, 0.85, 0.0, 2.05, 0.1, HF_DOOR, opening_aux(0.85, 2.05, 1));
}

/* HM7b2: a yard's store (home_things.c HE_STORE, HST_*): a small masonry room in a corner, its door (HM7b2's ledged leaf, the
 * dressing's) in the face `turn`, under a lean roof falling to its front from its back against the boundary. Built in the yard
 * walls' finish where it stands among them (Britain's brick outhouse, Africa's block, Southern Europe's render, China's and
 * Korea's grey brick), else its make's; roofed in the house's covering (Britain's slate, Southern Europe's tile), corrugated
 * sheet (the block store's) or grey tile (the grey store's). */
static void add_store(Ctx *C, const HSite *k) {
    const HGraph *g = C->g;
    const int u = k->unit;
    const double dy = C->dy ? C->dy[u] : 0.0;
    /* its finish: a wall of the unit's own behind the house in the make's finish, else the house's, else the make's */
    static const uint8_t MF[HST_COUNT] = { HW_BRICK, HW_BLOCK, HW_RENDER, HW_BRICK };
    const int want = k->thing < HST_COUNT ? MF[k->thing] : HW_BLOCK;
    int fin = want, col = k->thing == HST_GREY ? 5 : 0, found = 0;
    for (int i = 0; i < g->nbound && !found; ++i) {
        const HBound *b = &g->bound[i];
        if (b->unit == u && b->kind == HB_WALL && b->role != HBR_FRONT && b->fin == want && home_bound_drawn(g, b)) { col = b->col; found = 1; }
    }
    if (!found && C->fin[u].wall == want) col = C->fin[u].wallCol;
    /* its front's normal (HSIDE_*: S -z, N +z, W -x, E +x), its depth along it */
    const int t = k->turn;
    const double ox = t == HSIDE_W ? -1.0 : t == HSIDE_E ? 1.0 : 0.0, oz = t == HSIDE_S ? -1.0 : t == HSIDE_N ? 1.0 : 0.0;
    const double D = fabs(ox) > 0.5 ? k->x1 - k->x0 : k->z1 - k->z0, W = fabs(ox) > 0.5 ? k->z1 - k->z0 : k->x1 - k->x0;
    const double fx = ox > 0.5 ? k->x1 : ox < -0.5 ? k->x0 : 0.0, fz = oz > 0.5 ? k->z1 : oz < -0.5 ? k->z0 : 0.0;   /* (the front face's line) */
    const double Yf = 2.05, Yb = 2.05 + fmin(0.45, 0.22 * D), sl = (Yb - Yf) / D;
    const int host = (int)C->ns;
    Solid *w = solid_new(C, u, -1, 0);
    w->wallFin = (uint8_t)fin; w->wallCol = (uint8_t)col;
    plane_at(w, -1, 0, 0, k->x0, 0, 0, HF_WALL); plane_at(w, 1, 0, 0, k->x1, 0, 0, HF_WALL);
    plane_at(w, 0, 0, -1, 0, 0, k->z0, HF_WALL); plane_at(w, 0, 0, 1, 0, 0, k->z1, HF_WALL);
    plane_at(w, 0, -1, 0, 0, 0, 0, NOFACE);
    const int far = C->lod == HSH_FAR;
    const int rf = k->thing == HST_BLOCK ? HRM_METAL : k->thing == HST_GREY ? HRM_GLAZED : k->thing == HST_RENDER ? HRM_CLAY :
                   C->fin[u].roof == HRM_SLATE || C->fin[u].roof == HRM_CLAY ? C->fin[u].roof : HRM_SLATE;
    if (far) { w->roofFin = (uint8_t)rf; if (rf != C->fin[u].roof) w->roofCol = 0; }
    plane_at(w, ox * sl, 1, oz * sl, fx, far ? Yf + 0.1 : Yf, fz, far ? HF_ROOF : NOFACE);   /* (its top under the roof; far, the roof) */
    for (int i = 0; i < w->np; ++i) w->noWin[i] = 1;
    solid_lift(w, dy);
    if (far) return;   /* (far: the walls' box under its slope alone) */
    /* the roof: a slab along the slope, 10 cm, over the front 15 cm and the sides 6, flush at the back */
    Solid *r = solid_new(C, u, -1, 0);
    r->roofFin = (uint8_t)rf;
    if (rf != C->fin[u].roof) r->roofCol = 0;
    const double th = 0.1, ovF = 0.15, ovS = 0.06;
    plane_at(r, ox * sl, 1, oz * sl, fx, Yf + th, fz, HF_ROOF);
    plane_at(r, -ox * sl, -1, -oz * sl, fx, Yf, fz, HF_SOFFIT);
    plane_at(r, ox, 0, oz, fx + ox * ovF, 0, fz + oz * ovF, HF_FASCIA);
    plane_at(r, -ox, 0, -oz, fx - ox * D, 0, fz - oz * D, HF_FASCIA);
    if (fabs(ox) > 0.5) { plane_at(r, 0, 0, -1, 0, 0, k->z0 - ovS, HF_FASCIA); plane_at(r, 0, 0, 1, 0, 0, k->z1 + ovS, HF_FASCIA); }
    else { plane_at(r, -1, 0, 0, k->x0 - ovS, 0, 0, HF_FASCIA); plane_at(r, 1, 0, 0, k->x1 + ovS, 0, 0, HF_FASCIA); }
    for (int i = 0; i < r->np; ++i) r->noWin[i] = 1;
    solid_lift(r, dy);
    if (C->lod != HSH_NEAR) return;
    /* its door: a shallow reveal, the dressing's leaf in it (home_things.c hs_things) */
    const double m[2] = { ox, oz }, e[2] = { -oz, ox };
    float cx, cz, mx, mz;
    const double dw = home_store_door(k, &cx, &cz, &mx, &mz);
    (void)W;
    /* (the opening runs along e from its start) */
    if (dw > 0.5) add_opening(C, host, u, m, e, cx - e[0] * 0.5 * dw, cz - e[1] * 0.5 * dw, dw, 0.0, STORE_DOOR_H, STORE_REVEAL, HF_DOOR, opening_aux(dw, STORE_DOOR_H, 1));
}

/* China's gatehouse over its gate: deep brick piers on stone plinths (HM7b1b: its sheet's; the piers a darker brick than the
 * wall's, to read as piers), a lintel wall over the red plank doors, a tile roof along the wall. */
static void add_gatehouse(Ctx *C, const HGate *gt, double t, int fin, int col) {
    const int u = gt->unit;
    const double dy = C->dy ? C->dy[u] : 0.0, gx0 = gt->x - 0.5 * gt->w, gx1 = gt->x + 0.5 * gt->w, pw = 0.5;
    const double hp = gt->h + 0.55, zf = -0.12, zb = t + 0.3, ph = 0.45, po = 0.05;
    const int pc = fin == HW_BRICK ? (col & ~7) | 5 : col;
    if (C->lod != HSH_FAR) {
        bound_box(C, u, dy, gx0 - pw - po, 0.0, zf - po, gx0, ph, zb + po, HF_WALL, HF_WALL, NOFACE, HW_STONE, 0);
        bound_box(C, u, dy, gx1, 0.0, zf - po, gx1 + pw + po, ph, zb + po, HF_WALL, HF_WALL, NOFACE, HW_STONE, 0);
    }
    const double py = C->lod != HSH_FAR ? ph : 0.0;
    bound_box(C, u, dy, gx0 - pw, py, zf, gx0, hp, zb, HF_WALL, NOFACE, NOFACE, fin, pc);
    bound_box(C, u, dy, gx1, py, zf, gx1 + pw, hp, zb, HF_WALL, NOFACE, NOFACE, fin, pc);
    bound_box(C, u, dy, gx0 - 0.01, gt->h, zf + 0.06, gx1 + 0.01, hp, zb - 0.06, HF_WALL, NOFACE, C->lod == HSH_FAR ? NOFACE : HF_WALL, fin, col);   /* (its underside over the gateway, near) */
    roof_prism(C, u, dy, 1, gx0 - pw - 0.4, gx1 + pw + 0.4, zf - 0.5, zb + 0.5, hp - 0.02, 0.62, 0.16, HF_WALL);
    /* the doors: a pair of plank leaves (house.glsl's door pattern 4) in the wall's middle, both faces; near, the kit's
     * leaves, which open (HM7b1c: home_bound.c dress_leaf) */
    if (C->lod != HSH_FAR) return;
    Solid *s = solid_new(C, u, -1, 0);
    const double zc = 0.5 * t;
    box_planes(s, gx0, 0.0, zc - 0.04, gx1, gt->h, zc + 0.04, NOFACE, NOFACE, NOFACE);
    for (int i = 0; i < s->np; ++i) if (fabs(s->pl[i].n[2]) > 0.5) s->surf[i] = HF_DOOR;
    s->aux = opening_aux(gt->w, gt->h, 4);
    s->o[0] = gx0; s->o[1] = 0.0; s->o[2] = zc - 0.04;
    s->t[0] = 1.0; s->t[1] = 0.0; s->t[2] = 0.0;
    solid_lift(s, dy);
}

/* HM5n3a: the Spanish's arched gateway (its sheet's panel 4): a block of the wall's render GATEWAY_JAMB past the opening each
 * side, rising over the high wall to a segmental top, a round arch through it springing at the gate's height (its iron leaves
 * hung under the springing: home_bound.c). Far, the block alone. */
static void add_gateway(Ctx *C, const HGate *gt, double t, int fin, int col) {
    const int u = gt->unit;
    const double dy = C->dy ? C->dy[u] : 0.0, gx0 = gt->x - 0.5 * gt->w, gx1 = gt->x + 0.5 * gt->w, pw = GATEWAY_JAMB;
    const double X0 = gx0 - pw, X1 = gx1 + pw, rise = 0.5 * gt->w, crown = gt->h + rise;
    const double top = crown + 0.5, shoulder = top - 0.35, zf = -0.08, zb = t + 0.08;
    /* the outline, anticlockwise: the foot, the jambs up to the shoulders, a segmental top */
    double P[12][2];
    int n = 0;
    P[n][0] = X0; P[n][1] = 0.0; n++;
    P[n][0] = X1; P[n][1] = 0.0; n++;
    P[n][0] = X1; P[n][1] = shoulder; n++;
    const int K = C->lod == HSH_FAR ? 2 : 6;
    for (int k = 1; k < K; ++k) {
        const double f = (double)k / K, x = X1 + (X0 - X1) * f, s01 = 1.0 - (2.0 * f - 1.0) * (2.0 * f - 1.0);
        P[n][0] = x; P[n][1] = shoulder + (top - shoulder) * s01; n++;
    }
    P[n][0] = X0; P[n][1] = shoulder; n++;
    const int host = elev_prism(C, u, -1, (const double (*)[2])P, n, zf, zb, HF_WALL, HF_COPING);
    C->s[host].wallFin = (uint8_t)fin; C->s[host].wallCol = (uint8_t)col;
    solid_lift(&C->s[host], dy);
    if (C->lod == HSH_FAR) return;
    add_opening_arch(C, host, u, FRONT_N, FRONT_A, gx0, zf, gt->w, -0.1, gt->h, zb - zf + 0.1, NOFACE, 0, rise, 0);
}

/* HM5n3a: a raised bed's walls (home_bound.c lay_beds): its back, and its ends where they stand at a gap (not at a side line's
 * wall), as high as the front wall before it; the soil is the dressing's (hs_bounds) */
float home_bed_height(const HGraph *g, const HSite *b) {
    float h = 0.0f;
    for (int i = 0; i < g->nbound; ++i) {
        const HBound *bd = &g->bound[i];
        if (bd->unit != b->unit || bd->role != HBR_FRONT || !home_bound_drawn(g, bd)) continue;
        if (fmaxf(bd->x0, bd->x1) > b->x0 && fminf(bd->x0, bd->x1) < b->x1) h = fmaxf(h, bd->h);
    }
    return h;
}
static void add_bed(Ctx *C, const HSite *b) {
    const HGraph *g = C->g;
    const int u = b->unit;
    const double dy = C->dy ? C->dy[u] : 0.0, H = home_bed_height(g, b), w = BED_WALL;
    if (H < 0.2) return;
    const int fin = g->bset.fin, col = g->bset.col, ends = home_bed_ends(g, b);
    bound_box(C, u, dy, b->x0, 0.0, b->z1 - w, b->x1, H, b->z1, HF_WALL, HF_COPING, NOFACE, fin, col);
    if (ends & 1) bound_box(C, u, dy, b->x0, 0.0, b->z0, b->x0 + w, H, b->z1 - w, HF_WALL, HF_COPING, NOFACE, fin, col);
    if (ends & 2) bound_box(C, u, dy, b->x1 - w, 0.0, b->z0, b->x1, H, b->z1 - w, HF_WALL, HF_COPING, NOFACE, fin, col);
}

/* a wall's coping along x0..x1 (z0..z1) at y: a tile cap, or a slab with its underside drawn (the overhang seen from below;
 * else the sky shows through it) */
/* (out0, out1: no overhang past x0, x1: a side line back to back with a touching row's, whose wall its coping would run into) */
static void bound_cap(Ctx *C, int u, double dy, int alongX, double x0, double z0, double x1, double z1, double y, int cope, int fin, int col,
                      int out0, int out1) {
    if (cope == HBC_TILE) {
        if (alongX) roof_prism(C, u, dy, 1, x0, x1, z0 - 0.12, z1 + 0.12, y, 0.16, 0.05, HF_COPING);
        else roof_prism(C, u, dy, 0, z0, z1, x0 - 0.12, x1 + 0.12, y, 0.16, 0.05, HF_COPING);
        return;
    }
    const double c = BOUND_COPE;
    if (alongX) bound_box(C, u, dy, x0, y, z0 - c, x1, y + 0.07, z1 + c, HF_COPING, HF_COPING, HF_COPING, fin, col);
    else bound_box(C, u, dy, x0 - (out0 ? 0.0 : c), y, z0, x1 + (out1 ? 0.0 : c), y + 0.07, z1, HF_COPING, HF_COPING, HF_COPING, fin, col);
}

static void add_bounds(Ctx *C) {
    const HGraph *g = C->g;
    const HBoundSet *S = &g->bset;
    if (!S->drawn) return;
    const int far = C->lod == HSH_FAR;
    /* HM7b1b: far off, the walls behind only where the front's (1.8 m or more) hides the garden too (a compound's, China's, the
     * Middle East's villa's): the yard walls
     * behind every other house are seen from the lanes and the backs, near */
    float frontH = 0.0f;
    for (int i = 0; i < g->nbound; ++i)
        if (g->bound[i].role == HBR_FRONT && g->bound[i].kind == HB_WALL) {
            const HBound *b = &g->bound[i];
            const int bd = b->top == HBT_BREEZE || b->top == HBT_RINGS;
            frontH = fmaxf(frontH, b->h + (bd ? b->th : 0.0f));
        }
    for (int i = 0; i < g->nbound; ++i) {
        const HBound *b = &g->bound[i];
        if (!home_bound_drawn(g, b)) continue;
        if (b->kind == HB_FENCE && b->fence) continue;
        if (far && b->role != HBR_FRONT && frontH < 1.8f) continue;   /* HM7b1b: a fence's posts, panels and gravel boards are the dressing's */
        const int u = b->unit >= 0 && b->unit < g->nunit ? b->unit : 0;
        const double dy = C->dy ? C->dy[u] : 0.0;
        const double total = b->h + b->th;
        const int band = b->top == HBT_BREEZE || b->top == HBT_RINGS, slots = b->top == HBT_SLOTS;
        /* far off, only a wall tall enough to hide a garden (a compound's, China's): its solid part, a breeze band as solid */
        if (far && b->h + (band ? b->th : 0.0f) < 1.5f) continue;
        float x0, z0, x1, z1;
        home_bound_rect(g, b, &x0, &z0, &x1, &z1);
        /* HM7b1b: a side or party wall running into a rear wall stops at its inner face (its end flush with the rear wall's
         * outer face would share its plane) */
        if (b->role == HBR_SIDE || b->role == HBR_PARTY)
            for (int j = 0; j < g->nbound; ++j) {
                const HBound *r = &g->bound[j];
                if (r->role != HBR_REAR || r->kind != HB_WALL || !home_bound_drawn(g, r)) continue;
                float rx0, rz0, rx1, rz1;
                home_bound_rect(g, r, &rx0, &rz0, &rx1, &rz1);
                if (rx0 < x1 - 0.01f && rx1 > x0 + 0.01f && z1 > rz0 + 0.01f && z1 <= rz1 + 0.01f) { z1 = rz0; break; }
            }
        if (z1 - z0 < 0.02f) continue;
        /* a railing's kerb is stone; the rest the line's finish (HM7b1b: the front's set's, or its style's behind) */
        const int fin = b->kind == HB_RAILING ? HW_STONE : b->fin, col = b->kind == HB_RAILING && b->fin != HW_STONE ? 0 : b->col;
        const int capped = b->kind == HB_WALL && (b->top == HBT_NONE || band || slots || b->top == HBT_IRON || b->top == HBT_SPEAR);
        if (far && S->farStreet && b->role != HBR_FRONT) continue;
        if (far) { bound_box(C, u, dy, x0, 0.0, z0, x1, band || slots ? total : b->h, z1, HF_WALL, HF_COPING, NOFACE, fin, col); continue; }
        const double y = band || slots ? total : b->h;
        const int alongX = fabsf(b->z1 - b->z0) < 0.01f;
        /* (a slab coping straight on the wall covers its top: the coping's underside stands in for it, below) */
        const int slab = capped && !band && b->cope != HBC_TILE;
        Solid *ws = bound_box(C, u, dy, x0, 0.0, z0, x1, slots ? total : b->h, z1, HF_WALL, slab ? NOFACE : HF_COPING, NOFACE, fin, col);
        /* HM5n3a: the Spanish's slots through its band, along a street wall, between its piers */
        if (slots && alongX) {
            const int host = (int)(ws - C->s);
            HPier Ps[160];
            const int nps = home_piers(g, Ps, 160);
            const double sw = 0.12, sh = fmin(0.16, b->th - 0.06), sy = b->h + 0.5 * (b->th - sh), step = 0.7;
            for (double x = x0 + 0.4; x + sw <= x1 - 0.3; x += step) {
                int clear = 1;
                for (int k = 0; k < nps && clear; ++k) clear = fabs(Ps[k].x - (x + 0.5 * sw)) > 0.5 * S->pierW + 0.2;
                if (clear) add_opening(C, host, u, FRONT_N, FRONT_A, x, z0, sw, sy, sy + sh, z1 - z0 + 0.1, NOFACE, 0);
            }
        }
        if (!capped) continue;
        /* HM7b1b: a row touching another (HomePlot.nb) has its side wall back to back with that row's */
        const int t0 = b->role == HBR_SIDE && (g->nb & 1) && fabsf(x0 - g->unit[0].x0) < 0.01f;
        const int t1 = b->role == HBR_SIDE && (g->nb & 2) && fabsf(x1 - g->unit[g->nunit - 1].x1) < 0.01f;
        bound_cap(C, u, dy, alongX, x0, z0, x1, z1, y, b->cope, fin, col, t0, t1);
    }
    /* HM7b1b: the wall carried over a door in it on a lintel, where it stands 0.15 m or more over the door */
    for (int i = 0; i < g->nbgate && !far; ++i) {
        const HBGate *gt = &g->bgate[i];
        if (gt->line != HBR_REAR) continue;
        const HBound *w = NULL;
        for (int j = 0; j < g->nbound && !w; ++j) {
            const HBound *b = &g->bound[j];
            if (b->unit == gt->unit && b->role == HBR_REAR && b->kind == HB_WALL && home_bound_drawn(g, b) &&
                (fabsf(fmaxf(b->x0, b->x1) - gt->x0) < 0.01f || fabsf(fminf(b->x0, b->x1) - gt->x1) < 0.01f)) w = b;
        }
        if (!w || w->top != HBT_NONE || w->h - gt->h < 0.15f) continue;
        float x0, z0, x1, z1;
        home_bound_rect(g, w, &x0, &z0, &x1, &z1);
        const double dy = C->dy ? C->dy[gt->unit] : 0.0;
        const int slab = w->cope != HBC_TILE;
        bound_box(C, gt->unit, dy, gt->x0, gt->h + 0.04, z0, gt->x1, w->h, z1, HF_WALL, slab ? NOFACE : HF_COPING, HF_WALL, w->fin, w->col);
        bound_cap(C, gt->unit, dy, 1, gt->x0, z0, gt->x1, z1, w->h, w->cope, w->fin, w->col, 0, 0);
    }
    /* the piers: a party line's stands on the lower of its two units' grounds, reaching up to the higher's */
    HPier P[160];
    const int np = home_piers(g, P, 160);
    const double pw = S->pierW;
    for (int k = 0; k < np; ++k) {
        int u = P[k].unit >= 0 && P[k].unit < g->nunit ? P[k].unit : 0;
        double lo = C->dy ? C->dy[u] : 0.0, hi = lo;
        for (int n = 0; n < g->nunit && C->dy; ++n)
            if (P[k].x > g->unit[n].x0 - 0.5 * pw && P[k].x < g->unit[n].x1 + 0.5 * pw) {
                if (C->dy[n] < lo) { lo = C->dy[n]; u = n; }
                hi = fmax(hi, C->dy[n]);
            }
        const double top = P[k].top + (hi - lo);
        if (far) break;   /* past the near layer's 220 m a pier doesn't read: the far shell keeps the walls alone */
        bound_box(C, u, lo, P[k].x - 0.5 * pw, 0.0, P[k].z - 0.5 * pw, P[k].x + 0.5 * pw, top, P[k].z + 0.5 * pw, HF_WALL, S->pierStep ? HF_COPING : NOFACE, NOFACE, S->fin, S->col);   /* (its cap's underside its top) */
        /* HM5n3a: the Spanish's pier stepped up over the wall, an azulejo panel on its street face */
        double ct = top;
        if (S->pierStep) {
            const double in = 0.07;
            ct = top + 0.22;
            bound_box(C, u, lo, P[k].x - 0.5 * pw + in, top, P[k].z - 0.5 * pw + in, P[k].x + 0.5 * pw - in, ct, P[k].z + 0.5 * pw - in, HF_WALL, NOFACE, NOFACE, S->fin, S->col);
        }
        if (S->pierTile && top - 0.8 >= 0.25)
            bound_box(C, u, lo, P[k].x - 0.14, top - 0.78, P[k].z - 0.5 * pw - 0.012, P[k].x + 0.14, top - 0.5, P[k].z - 0.5 * pw, HF_WALL, HF_WALL, HF_WALL, HW_TILE, spanish_tile(C, u));
        {
            const double c = 0.04, cw = S->pierStep ? 0.5 * pw - 0.07 : 0.5 * pw;
            bound_box(C, u, lo, P[k].x - cw - c, ct, P[k].z - cw - c, P[k].x + cw + c, ct + 0.08, P[k].z + cw + c,
                      HF_COPING, HF_COPING, HF_COPING, S->fin, S->col);   /* (the cap's overhang seen from below) */
        }
    }
    /* China's gatehouses, the compound's kiosk */
    for (int i = 0; i < g->ngate; ++i) {
        const HGate *gt = &g->gate[i];
        if (gt->house && gt->unit >= 0 && gt->unit < g->nunit) add_gatehouse(C, gt, BOUND_T, S->fin, S->col);
        if (gt->arch && !far && gt->unit >= 0 && gt->unit < g->nunit) add_gateway(C, gt, BOUND_T, S->fin, S->col);   /* (far, its gap in the wall) */
    }
    for (int i = 0; i < g->nsite && !far; ++i)
        if (g->site[i].kind == HE_BED && g->site[i].unit >= 0 && g->site[i].unit < g->nunit) add_bed(C, &g->site[i]);
    for (int i = 0; i < g->nsite; ++i)
        if (g->site[i].kind == HE_KIOSK && g->site[i].unit >= 0 && g->site[i].unit < g->nunit) add_kiosk(C, &g->site[i]);
    for (int i = 0; i < g->nsite; ++i)   /* HM7b2: the yards' stores */
        if (g->site[i].kind == HE_STORE && g->site[i].unit >= 0 && g->site[i].unit < g->nunit) add_store(C, &g->site[i]);
}

/* A French window out onto balcony bi: centred at c in the front wall (its face at zface, facing the street), its sill a
 * threshold over the storey's floor. */
static void add_french(Ctx *C, int host, int vi, int unit, int storey, int bi, double c, double w, double floorY, double head,
                       double zface, double s0, double s1) {
    const double m[2] = { 0.0, -1.0 }, e[2] = { 1.0, 0.0 }, sill = floorY + 0.03, depth = 0.1;
    const double a0 = c - 0.5 * w, dy = C->dy ? C->dy[unit] : 0.0;
    if (head - sill < 1.8 || w < 0.6) return;
    uint32_t aux = opening_aux(w, head - sill, HG_CASEMENT);
    if (C->kit) aux |= HOUSE_AUX_FRAMED;
    const int opened = add_opening(C, host, unit, m, e, a0, zface, w, sill, head, depth, HF_GLASS, aux);
    if (opened < 0) return;
    C->st.windows++;
    if (!C->kit) return;
    GROW(C->win, C->nwin, C->capwin);
    HsWin *hw = &C->win[C->nwin++];
    memset(hw, 0, sizeof(*hw));
    hw->unit = (int8_t)unit; hw->vol = (int8_t)vi; hw->storey = (uint8_t)storey; hw->bay = 0; hw->balc = (int8_t)bi; hw->host = host;
    hw->m[0] = m[0]; hw->m[1] = m[1]; hw->e[0] = e[0]; hw->e[1] = e[1]; hw->at = -zface;
    hw->a0 = a0; hw->w = w; hw->s0 = s0; hw->s1 = s1;
    hw->y0 = sill + dy; hw->y1 = head + dy; hw->depth = depth; hw->floorY = floorY + dy;
}

/* The French windows at the back of a carved balcony: one in each bay of the front's rhythm whose middle falls in an
 * opening a0..a1 (else one in its middle). */
static void french_at_back(Ctx *C, int host, const HBalcony *b, int bi, double a0, double a1, double ceiling) {
    const HGraph *g = C->g;
    float s0, bw;
    const int nb = home_front_bays(g, b->vol, b->unit, &s0, &bw);
    if (nb <= 0) return;
    const double floorY = home_balcony_floor(g, b) + BALC_DROP, head = fmin(floorY + 2.2, ceiling - 0.15);
    const double w = fmin(home_french_width(C->fin[b->unit].winW, bw), a1 - a0 - 0.6);
    int n = 0;
    for (int k = 0; k < nb; ++k) {
        const double c = s0 + (k + 0.5) * bw;
        if (c - 0.5 * w < a0 + 0.3 || c + 0.5 * w > a1 - 0.3) continue;
        add_french(C, host, b->vol, b->unit, b->storey, bi, c, w, floorY, head, b->z + b->depth, a0, a1);
        n++;
    }
    if (!n) add_french(C, host, b->vol, b->unit, b->storey, bi, 0.5 * (a0 + a1), w, floorY, head, b->z + b->depth, a0, a1);
}

static int add_carve(Ctx *C, int host, int unit, double x0, double z0, double x1, double z1, double y0, double y1, int fin);

/* The carved balconies (near): a loggia cut into the front under a flat or arched head, a veranda's openings between its
 * piers (open behind the piers), and the French windows at their backs. */
static void add_balcony_carves(Ctx *C) {
    const HGraph *g = C->g;
    for (int i = 0; i < g->nbalc; ++i) {
        const HBalcony *b = &g->balc[i];
        if (!home_balcony_carved(b->kind) || b->unit < 0 || b->unit >= g->nunit) continue;
        const int u = b->unit, host = C->body[b->vol][u];
        if (host < 0) continue;
        HVol own;
        const HVol *m = home_unit_vol(g, b->vol, u, &own);
        const double y = home_balcony_floor(g, b), floorY = y + BALC_DROP;
        const int fin = balc_step(g->style);
        if (b->kind == HBK_LOGGIA) {
            const double mm[2] = { 0.0, -1.0 }, e[2] = { 1.0, 0.0 };
            const double head = fmin(floorY + 2.6, m->eaves - 0.3);
            /* a pointed one (HM5b2b, the villa's) springs at the kit's share of its height, so its carved surround fits */
            const int pointed = b->arch && home_pointed(g);
            const double rise = pointed ? (head - y) - (head - y) / (1.0 + POINT_RISE) : 0.01 * b->arch;
            const int r = add_opening_arch(C, host, u, mm, e, b->x0, b->z, b->x1 - b->x0, y, head - rise, b->depth, HF_WALL, 0, rise, pointed);
            if (r < 0) continue;
            Solid *s = &C->s[r];
            for (int k = 0; k < s->np; ++k) {
                if (s->pl[k].n[1] > 0.5 && rise <= 0.0) s->surf[k] = HF_CEILING;
                else if (s->pl[k].n[1] < -0.5) s->surf[k] = HF_STEP;
                else if (s->surf[k] == HF_REVEAL) s->surf[k] = HF_WALL;
            }
            s->stepFin = (uint8_t)fin;
            /* (a pointed one's French window rises into its point: at its corners the arch still stands over it) */
            french_at_back(C, host, b, i, b->x0, b->x1, head - rise + (pointed ? 0.6 * rise : 0.0));
        } else {
            float w;
            const int n = home_veranda_bays(b, &w);
            const double top = fmin(floorY + g->storeyH - 0.3, m->eaves - 0.3);
            for (int k = 0; k < n; ++k) {
                const double a = b->x0 + BALC_PIER + k * (w + BALC_PIER);
                add_carve(C, host, u, a, b->z - 0.3, a + w, b->z + b->depth, y, top, fin);
                if (k + 1 < n) add_carve(C, host, u, a + w - 0.01, b->z + BALC_PIER, a + w + BALC_PIER + 0.01, b->z + b->depth, y, top, fin);
                french_at_back(C, host, b, i, a, a + w, top);   /* each opening its French window */
            }
        }
    }
}

/* HM5n2a: the mid-century's front (its sheet's panels 1, 3, 4): what its door, a porch or canopy and a chimney mass take of
 * it; in the longest stretch left, a window wall [*wa, *wb] along it: the whole stretch under a front gable (its triangle
 * glazed over it), else 3.5-5 m of it; on half the flat-roofed rows a clerestory band high in every bay clear of all of them. */
static void mc_front(const Ctx *C, const HVol *v, int unit, const double m[2], const double e[2], double at, double s0, double s1,
                     double bw, int nb, double *wa, double *wb, uint32_t *clere) {
    const HGraph *g = C->g;
    double tk[16][2];
    int nt = 0;
    *wa = *wb = 0.0; *clere = 0;
    const uint32_t h = hash_combine(g->unit[unit].seed, 0x3C17u);
    for (int d = 0; d < g->ndoor && nt < 16; ++d) {
        const HDoor *dr = &g->door[d];
        if (dr->unit != unit || fabs(dr->x * m[0] + dr->z * m[1] - at) > 1.6) continue;
        const double ds = dr->x * e[0] + dr->z * e[1];
        tk[nt][0] = ds - 0.5 * dr->width - 0.35; tk[nt][1] = ds + 0.5 * dr->width + 0.35; nt++;
    }
    for (int i = 0; i < g->nvol && nt < 16; ++i) {
        const HVol *p = &g->vol[i];
        if (p->role != HV_PORCH || p->unit != unit) continue;
        const double a = p->x0 * e[0] + p->z1 * e[1], b = p->x1 * e[0] + p->z1 * e[1];
        tk[nt][0] = fmin(a, b) - 0.15; tk[nt][1] = fmax(a, b) + 0.15; nt++;
    }
    /* HM5n3b1: an insertion on the ground in front of the wall (a rounded bay in a front bay's place: its panel 5) */
    for (int i = 0; i < g->nins && nt < 16; ++i) {
        const HInsert *in = &g->ins[i];
        if (in->unit != unit || in->s0 != 0 || in->wall != HIW_FRONT || home_insert_membered(in) || home_insert_roof(in->kind)) continue;
        const double a = in->x0 * e[0], b = in->x1 * e[0];
        tk[nt][0] = fmin(a, b) - 0.15; tk[nt][1] = fmax(a, b) + 0.15; nt++;
    }
    for (int i = 0; i < g->nchim && nt < 16; ++i) {
        const HChimney *k = &g->chim[i];
        if (k->on != HC_MASS || fabs(k->z - 0.5 * k->d - (v->z0 - 0.6)) > 0.8) continue;
        const double a = (k->x - 0.5 * k->w) * e[0] + k->z * e[1], b = (k->x + 0.5 * k->w) * e[0] + k->z * e[1];
        tk[nt][0] = fmin(a, b) - 0.2; tk[nt][1] = fmax(a, b) + 0.2; nt++;
    }
    /* the longest free stretch of [s0, s1]: the taken stretches sorted and merged, the gaps between them */
    for (int t = 1; t < nt; ++t)
        for (int q = t; q > 0 && tk[q][0] < tk[q - 1][0]; --q) {
            const double t0 = tk[q][0], t1 = tk[q][1];
            tk[q][0] = tk[q - 1][0]; tk[q][1] = tk[q - 1][1]; tk[q - 1][0] = t0; tk[q - 1][1] = t1;
        }
    double fa = 0.0, fb = 0.0, x = s0 + 0.25;
    const double end = s1 - 0.25;
    for (int t = 0; t <= nt; ++t) {
        const double gap1 = t < nt ? fmin(tk[t][0], end) : end;
        if (gap1 - x > fb - fa) { fa = x; fb = gap1; }
        if (t < nt) x = fmax(x, tk[t][1]);
    }
    const int gable = v->roof == HR_GABLE && !v->ridgeX;
    if (fb - fa >= 2.4) {
        if (gable) { *wa = fa; *wb = fb; }
        else {
            const double L = fmin(fb - fa, 3.5 + 1.5 * hash_float(hash_combine(h, 1u)));
            *wa = fa + (fb - fa - L) * hash_float(hash_combine(h, 3u)); *wb = *wa + L;
        }
    }
    if (v->roof == HR_FLAT && hash_float(hash_combine(h, 2u)) < 0.5f && nb <= 30)
        for (int b = 0; b < nb; ++b) {
            const double c0 = s0 + b * bw + 0.1, c1 = c0 + bw - 0.2;
            int free = !(*wb > *wa && c1 > *wa - 0.1 && c0 < *wb + 0.1);
            for (int t = 0; t < nt && free; ++t) free = !(c1 > tk[t][0] && c0 < tk[t][1]);
            if (free) *clere |= 1u << b;
        }
}

/* HM5n2b2: a round tower's windows (its sheet's panel 5): a narrow casement in its street facet and the two beside it, a storey,
 * and in its top stage over the main's eaves where it is tall enough; where nothing stands before them */
static void drum_windows(Ctx *C, int vi, int u, const HVol *v, int host) {
    const HGraph *g = C->g;
    const double r = 0.5 * (v->x1 - v->x0), cx = 0.5 * (v->x0 + v->x1), cz = 0.5 * (v->z0 + v->z1);
    const double side = 2.0 * r * tan(PI_D / DRUM_N), ww = fmin(0.55, side - 0.25), dy = C->dy ? C->dy[u] : 0.0;
    if (ww < 0.4) return;
    const HVol *m = v->parent >= 0 ? &g->vol[v->parent] : v;
    for (int lev = 0; lev <= v->storeys; ++lev) {
        const double floorY = g->plinth + lev * g->storeyH;
        double sill = floorY + 0.9, head = floorY + home_win_head(g);
        if (lev == v->storeys) { sill = fmax(floorY + 0.4, m->eaves + 0.3); head = v->eaves - 0.45; }
        if (head - sill < 0.8) continue;
        static const int K[3] = { DRUM_N - 1, 0, 1 };
        for (int q = 0; q < 3; ++q) {
            double nx, nz;
            drum_dir(K[q], &nx, &nz);
            const double mm[2] = { nx, nz }, e[2] = { -nz, nx };
            const double fx = cx + nx * r, fz = cz + nz * r, at = nx * fx + nz * fz, sc = e[0] * fx + e[1] * fz, a0 = sc - 0.5 * ww;
            const double ax = mm[0] * at + e[0] * a0, az = mm[1] * at + e[1] * a0;
            double lo[3] = { 1e30, sill - 0.12 + dy, 1e30 }, hi[3] = { -1e30, head + 0.12 + dy, -1e30 };
            for (int a = 0; a < 2; ++a)
                for (int b = 0; b < 2; ++b) {
                    const double s = a ? ww + 0.12 : -0.12, o = b ? 0.35 : 0.01;
                    const double x = ax + e[0] * s + mm[0] * o, z = az + e[1] * s + mm[1] * o;
                    lo[0] = fmin(lo[0], x); hi[0] = fmax(hi[0], x); lo[2] = fmin(lo[2], z); hi[2] = fmax(hi[2], z);
                }
            if (box_blocked(C, vi, u, lo, hi)) continue;
            const uint32_t aux = opening_aux(ww, head - sill, HG_CASEMENT) | (C->kit ? HOUSE_AUX_FRAMED : 0u);
            const int opened = add_opening_arch(C, host, u, mm, e, ax, az, ww, sill, head, 0.2, HF_GLASS, aux, 0.0, 0);
            if (opened >= 0 && C->kit) {
                GROW(C->win, C->nwin, C->capwin);
                HsWin *w = &C->win[C->nwin++];
                memset(w, 0, sizeof(*w));
                w->unit = (int8_t)u; w->vol = (int8_t)vi; w->storey = (uint8_t)(lev < v->storeys ? lev : v->storeys - 1); w->host = host;
                w->balc = -1;
                w->m[0] = mm[0]; w->m[1] = mm[1]; w->e[0] = e[0]; w->e[1] = e[1]; w->at = at;
                w->a0 = a0; w->w = ww; w->s0 = sc - 0.5 * side; w->s1 = sc + 0.5 * side;
                w->y0 = sill + dy; w->y1 = head + dy; w->depth = 0.2; w->floorY = floorY + dy;
            }
            if (opened >= 0) C->st.windows++;
        }
    }
}

/* HM5n2c: a porch's deck in front of the front at x (a basement light behind it would open on its rubble) */
static int front_porch_at(const HGraph *g, int unit, double x) {
    for (int i = 0; i < g->nvol; ++i) {
        const HVol *p = &g->vol[i];
        if (p->role == HV_PORCH && p->unit == unit && !home_porch_recessed(p->kind) && p->kind != HP_CANOPY && x > p->x0 - 0.8 && x < p->x1 + 0.8) return 1;
    }
    return 0;
}
/* HM10b3a: the colonial's design 3's own bays (its sheet's panel 3, the user's front view; the lab's mock-up), a window's
 * shutters reaching its width + 0.03 from its middle each way, kept on its own wall's run: on the main's front (the first
 * floor: the jut before the ground floor's) the far part's window over its middle and the section's three, cut in its walls
 * (add_xgable's) at its front; on the jut's front a wide window between the far end and the portico, a narrow one between the
 * portico and the stone; on the garage's outer side one, behind its middle; on the rear wing's outer side one on the first
 * floor (the garage beside its ground floor); none on the main's stone end (the breast and the rooms on it) or the jut's.
 * The count (0: the face's own rhythm; -1: none), each one's middle along the wall, width, wall (m.(x, z) = at), its run
 * along it and its host; k0 the first storey that has them. */
typedef struct C3Bay { double c, w, at, s0, s1; int host; } C3Bay;
static int col3_bays(const Ctx *C, const HVol *v, int unit, const double m[2], double at, int host, C3Bay *B, int *k0) {
    const HGraph *g = C->g;
    *k0 = 0;
    if (g->style != HS_BUILDERCOLONIAL || unit >= g->nunit || g->unit[unit].xgOut <= 0.0f) return 0;
    const HUnit *un = &g->unit[unit];
    const HVol *mn = &g->vol[home_main(g)];
    const double winW = C->fin[unit].winW;
    const int east = un->xgB >= mn->x1 - 0.01f;   /* (the section and the stone at the main's x1 end) */
    const double ox = east ? 1.0 : -1.0;
    int n = 0;
#define C3_PUT(C_, W_, AT_, S0_, S1_, H_) do { B[n].c = (C_); B[n].w = (W_); B[n].at = (AT_); B[n].s0 = (S0_); B[n].s1 = (S1_); B[n].host = (H_); n++; } while (0)
    if (v->role <= HV_ROW) {
        if (m[0] * ox > 0.7) return -1;
        if (m[1] > -0.7) return 0;
        *k0 = 1;
        const double f0 = east ? v->x0 : un->xgB, f1 = east ? un->xgA : v->x1;
        C3_PUT(0.5 * (f0 + f1), fmin(winW, 0.5 * (f1 - f0) - 0.25), at, f0, f1, host);
        const double L = un->xgB - un->xgA;
        const int nb = home_bay_count(g->style, L, 0);
        const double sb = L / nb;
        for (int b = 0; b < nb && n < 8 && C->xsec[unit] >= 0; ++b)
            C3_PUT(un->xgA + (b + 0.5) * sb, fmin(winW, 0.5 * sb - 0.08), at + un->xgOut, un->xgA, un->xgB, C->xsec[unit]);
        return n;
    }
    if (v->role == HV_WING && v->kind == HWING_JUT) {
        if (m[0] * ox > 0.7) return -1;
        if (m[1] > -0.7) return 0;
        double px0 = v->x1, px1 = v->x0;   /* (the portico) */
        for (int i = 0; i < g->nvol; ++i)
            if (g->vol[i].role == HV_PORCH && g->vol[i].unit == unit) { px0 = g->vol[i].x0; px1 = g->vol[i].x1; }
        if (px1 < px0) return 0;
        const double a0 = east ? v->x0 : px1, a1 = east ? px0 : v->x1;   /* the far one's run */
        const double b0 = east ? px1 : v->x0, b1 = east ? v->x1 : px0;   /* the stone's side's */
        const double wa = fmin(1.6, 0.5 * (a1 - a0 - 0.6) - 0.05), wb = fmin(0.9, 0.5 * (b1 - b0 - 0.3) - 0.05);
        if (wa >= 0.6) C3_PUT(0.5 * (a0 + a1), wa, at, a0 + 0.15, a1 - 0.15, host);
        if (wb >= 0.5) C3_PUT(0.5 * (b0 + b1), wb, at, b0 + 0.08, b1 - 0.08, host);
        return n ? n : -1;
    }
    if (v->role == HV_WING && v->kind == HWING_GARAGE) {
        if (fabs(m[0]) < 0.7 || m[0] * ox < 0.0) return -1;   /* (its outer side alone) */
        const double e1 = m[0], zc = v->z0 + 0.72 * (v->z1 - v->z0);   /* (e = (-m.z, m.x): along it e1 z) */
        const double s0 = fmin(e1 * v->z0, e1 * v->z1), s1 = fmax(e1 * v->z0, e1 * v->z1);
        C3_PUT(e1 * zc, 0.8, at, s0, s1, host);
        return n;
    }
    if (v->role == HV_OUTRIGGER && fabs(m[0]) > 0.7 && m[0] * ox > 0.0) {
        *k0 = 1;
        const double e1 = m[0], zc = v->z0 + 0.72 * (v->z1 - v->z0);
        const double s0 = fmin(e1 * v->z0, e1 * v->z1), s1 = fmax(e1 * v->z0, e1 * v->z1);
        C3_PUT(e1 * zc, fmin(winW, 1.0), at, s0, s1, host);
        return n;
    }
#undef C3_PUT
    return 0;
}

static void add_windows(Ctx *C, int vi, int unit) {
    const HGraph *g = C->g;
    HVol own;
    const HVol *v = home_unit_vol(g, vi, unit, &own);
    const int host = C->body[vi][unit];
    /* (HM10b3a: but the colonial's design 3's garage: a window on its outer side) */
    const int col3g = v->role == HV_WING && v->kind == HWING_GARAGE && g->style == HS_BUILDERCOLONIAL && unit < g->nunit && g->unit[unit].xgOut > 0.0f;
    if (host < 0 || !habitable(v) || (v->role == HV_WING && v->kind == HWING_GARAGE && !col3g)) return;
    if (home_col_arch_wing(g, unit) == vi) return;   /* (HM10b3b2: the arch's converted wing's are its own: add_col5) */
    if (v->role == HV_WING && v->kind == HWING_DRUM && g->style == HS_TRIPLEDECKER) { hs_td_drum_windows(C, vi, unit, host); return; }
    if (v->role == HV_WING && v->kind == HWING_TDTOWER) { hs_td_tower_windows(C, vi, unit, host); return; }   /* HM10b2b */   /* HM10b2a */
    if (v->role == HV_WING && v->kind == HWING_DRUM) { drum_windows(C, vi, unit, v, host); return; }   /* HM5n2b2 */
    const Solid Hc = C->s[host], *H = &Hc;   /* a copy: adding openings may move the array */
    const HFinish *fin = &C->fin[unit];
    const double dy = C->dy ? C->dy[unit] : 0.0;
    for (int i = 0; i < H->np; ++i) {
        if (H->surf[i] != HF_WALL || H->noWin[i] || fabs(H->pl[i].n[1]) > 0.01) continue;
        /* the wall face at ground level: its run along the wall */
        SPoly f, tmp;
        if (!solid_face(H, i, &f, &tmp)) continue;
        const double m[2] = { H->pl[i].n[0], H->pl[i].n[2] }, e[2] = { -m[1], m[0] };
        double s0 = 1e30, s1 = -1e30, v0 = 1e30, v1 = -1e30;
        for (int q = 0; q < f.n; ++q) {
            const double s = f.p[q][0] * e[0] + f.p[q][2] * e[1];
            s0 = fmin(s0, s); s1 = fmax(s1, s);
        }
        /* within the volume's own outline (a body run on into its parent is longer than its walls) */
        float ol[6][2];
        const int no = hvol_outline(v, ol);
        for (int q = 0; q < no; ++q) {
            const double s = ol[q][0] * e[0] + ol[q][1] * e[1];
            v0 = fmin(v0, s); v1 = fmax(v1, s);
        }
        s0 = fmax(s0, v0); s1 = fmin(s1, v1);
        const double L = s1 - s0, at = H->pl[i].d;   /* the wall: m.(x, z) = at */
        const int bay = v->role == HV_BAY;
        const int td2bay = bay && g->style == HS_TRIPLEDECKER && (home_unit_design(g, unit) == 2 || home_unit_design(g, unit) == 4);   /* (HM10b2b: 4's) */
        if (L < (bay ? 0.5 : 1.4)) continue;
        /* a side wall (square to the street) has fewer: wider bays, and some left blank */
        const int side = !bay && fabs(m[0]) > 0.7;
        /* (HM10b3a: the colonial's design 3's own bays) */
        C3Bay cb[8];
        int ck0 = 0;
        const int ncb = col3_bays(C, v, unit, m, at, host, cb, &ck0);
        if (ncb < 0 || (col3g && ncb == 0)) continue;
        const int nb = ncb > 0 ? ncb : bay ? 1 : home_bay_count(g->style, L, side);
        const double bw = L / nb;
        const double atF = at, s0F = s0, s1F = s1;
        const int hostF = host;
        /* the courtyard house's street walls (HM5e1): blank but for a few small windows, the ground floor's set high */
        const int blank = g->style == HS_COURTYARD && !bay;
        /* HM5n2a: the mid-century's window wall and clerestory band (mc_front): their bays' own windows give way */
        double wwa = 0.0, wwb = 0.0;
        uint32_t clere = 0;
        if (g->style == HS_MIDCENTURY && v->role <= HV_ROW && m[1] < -0.7 && !bay) mc_front(C, v, unit, m, e, at, s0, s1, bw, nb, &wwa, &wwb, &clere);
        /* HM5n2b2: the Spanish's round-headed picture window (its sheet's panel 2) on half the units: the ground floor's street
         * bay farthest from the door (1.5 m off it at least), the kit's frame scaled whole to the bay and the storey */
        int rb = -1;
        if (g->style == HS_SPANISH && v->role <= HV_ROW && m[1] < -0.7 && !bay && hash_float(hash_combine(g->unit[unit].seed, 0x40D0u)) < 0.65f) {
            const double dx = g->unit[unit].door >= 0 ? g->door[g->unit[unit].door].x : 1e9;
            double far = 1.5;
            for (int b = 0; b < nb; ++b) {
                const double cb = s0 + (b + 0.5) * bw;
                if (fabs(cb - dx) > far) { far = fabs(cb - dx); rb = b; }
            }
        }
        for (int k = ncb > 0 ? ck0 : 0; k < v->storeys; ++k) {
            const double floorY = g->plinth + k * g->storeyH;
            double sill = floorY + (k == 0 ? 0.75 : 0.85), head = fmin(floorY + home_win_head(g), v->eaves - (home_bay_gabled(v) ? BAYG_DROP + 0.15 : 0.25));
            /* a bay's lights reach its corner posts when the kit dresses it (hk_bay's: the face less 0.13 m) */
            /* (HM10b2a: the concrete front's framed in its panels, a margin each side) */
            double ww0 = bay ? fmax(0.3, L - (td2bay ? 0.5 : C->kit ? 0.13 : 0.3)) : fmin(fin->winW, bw - 0.6);
            /* a Georgian front's attic storey: short windows (its top storey of three or four) */
            if (!bay && k == g->vol[0].storeys - 1 && g->style == HS_GEORGIAN && v->storeys >= 3) head = fmin(head, sill + 1.0);
            if (blank && k == 0) { sill = floorY + 1.6; head = fmin(head, sill + 0.7); }
            if (head - sill < (blank ? 0.5 : 0.8) || ww0 < 0.3) continue;
            if (head - sill > fin->winH && !bay) sill = head - fin->winH;
            /* HM5b2a: a richer shophouse's upper storeys: louvred French windows near the floor's height (their front) */
            float tSill, tHead;
            const int tall = !bay && m[1] < -0.7 && home_tall_front(g, k, (float)floorY, v->eaves, &tSill, &tHead);
            if (tall) { sill = tSill; head = tHead; ww0 = fmin(1.15, bw - 0.5); }
            const double sill0 = sill, head0 = head;
            for (int b = 0; b < nb; ++b) {
                const double c = ncb > 0 ? cb[b].c : s0 + (b + 0.5) * bw;
                double ww = ncb > 0 ? cb[b].w : ww0, sill = sill0, head = head0, rrise = 0.0;
                const double at = ncb > 0 ? cb[b].at : atF;   /* (design 3's section's windows in its walls, before the main's) */
                const int host = ncb > 0 ? cb[b].host : hostF;
                const double s0 = ncb > 0 ? cb[b].s0 : s0F, s1 = ncb > 0 ? cb[b].s1 : s1F;
                if (ncb > 0 && (host < 0 || ww < 0.4)) continue;
                if (k == 0 && b == rb) {
                    const double crown = fmin(floorY + g->storeyH - 0.35, v->eaves - 0.3);
                    const double sc = fmin(1.1, fmin((bw - 0.7) / SPAN_RWIN_W, (crown - floorY - 0.3) / SPAN_RWIN_H));
                    if (sc >= 0.75) { ww = SPAN_RWIN_W * sc; head = crown; sill = crown - SPAN_RWIN_H * sc; rrise = 0.5 * ww; }
                }
                if (k == 0 && ((wwb > wwa && c + 0.5 * ww0 + 0.15 > wwa && c - 0.5 * ww0 - 0.15 < wwb) || (clere >> b & 1u))) continue;
                /* a balcony in front of it (HM5e2): a carved one's windows are at its back; else a French window */
                const int fb = k > 0 && v->role <= HV_ROW && m[1] < -0.7 ? balc_at(g, unit, k, c) : -1;
                if (fb >= 0 && home_balcony_carved(g->balc[fb].kind)) continue;
                /* a stair's door in its place (HM5c2c1: hs_add_inserts cut it) */
                if (k > 0 && v->role <= HV_ROW && home_insert_door_at(g, unit, k, (float)(m[0] * at + e[0] * c), (float)(m[1] * at + e[1] * c), (float)(0.5 * ww),
                                                                      (float)m[0], (float)m[1])) continue;
                /* HM5n2c: nor where a triple-decker's upper flat's door opens onto its deck of the stack */
                {
                    float sdx, sdw;
                    if (v->role <= HV_ROW && m[1] < -0.7 && home_stack_door(g, unit, k, &sdx, &sdw) && fabs(c - sdx) < 0.5 * (ww + sdw) + 0.3) continue;
                }
                /* HM10b2a: nor at the concrete front's corner by its bay, up the side wall's front end: its service run's (the
                 * panel's bundle at the front's corner; along e = (-m.z, m.x) the front's corner is at m.x z0) */
                if (v->role <= HV_ROW && fabs(m[0]) > 0.7 && home_unit_design(g, unit) == 2 && m[0] * home_td_run_side(g, unit) > 0.0 &&
                    fabs(c - m[0] * v->z0) - 0.5 * ww < TD2_RUN_CLEAR) continue;
                /* HM10b4a2: nor up the craftsman's design 6's end wall at the box's end where its service column runs (its vessel,
                 * its pipes, its cabinet: just behind the box's back; along e = (0, m.x) a point at z is at m.x z) */
                if (v->role <= HV_ROW && fabs(m[0]) > 0.7 && g->style == HS_CRAFTSMAN && m[0] * home_cr6_side(g, unit) > 0.0) {
                    const double za = m[0] * (c - 0.5 * ww), zb2 = m[0] * (c + 0.5 * ww);
                    if (fmax(za, zb2) > v->z0 + CR6_BACK - 0.3 && fmin(za, zb2) < v->z0 + 5.7) continue;
                }
                /* HM10b4b: nor in the craftsman's design 3's block: its front's past the block's inner face, its side's in front of
                 * its back (cr3_block's own there) */
                if (v->role <= HV_ROW && g->style == HS_CRAFTSMAN) {
                    HCr3 a3;
                    if (home_cr3_u(g, unit, &a3)) {
                        if (m[1] < -0.7 && fmax(a3.o * (c - 0.5 * ww), a3.o * (c + 0.5 * ww)) > a3.o * a3.xb - 0.05) continue;
                        if (fabs(m[0]) > 0.7 && m[0] * a3.o > 0.0 && fmin(m[0] * (c - 0.5 * ww), m[0] * (c + 0.5 * ww)) < a3.zb + 0.3) continue;
                    }
                    /* (and in design 4's front behind its louvre room) */
                    HCr4 a4;
                    if (home_cr4_u(g, unit, &a4) && m[1] < -0.7 && fmax(a4.o * (c - 0.5 * ww), a4.o * (c + 0.5 * ww)) > a4.o * a4.lx - 0.3) continue;
                    /* (and design 5's behind its bay, front and end wall; up the end wall where its pipes come down) */
                    HCr5 a5;
                    if (home_cr5_u(g, unit, &a5)) {
                        if (m[1] < -0.7 && fmax(a5.o * (c - 0.5 * ww), a5.o * (c + 0.5 * ww)) > a5.o * a5.xw - 0.3) continue;
                        if (fabs(m[0]) > 0.7 && m[0] * a5.o > 0.0) {
                            const double za = fmin(m[0] * (c - 0.5 * ww), m[0] * (c + 0.5 * ww)), zb2 = fmax(m[0] * (c - 0.5 * ww), m[0] * (c + 0.5 * ww));
                            if (za < a5.ze + 0.3) continue;
                            if (zb2 > a5.z0 + CR5_PLANT_Z0 - 2.4 && za < a5.z0 + CR5_PLANT_Z0 + 0.4) continue;
                        }
                    }
                }
                if (fb >= 0) {
                    ww = home_french_width((float)ww0, (float)bw);
                    sill = floorY + 0.03;
                    head = fmin(floorY + 2.2, v->eaves - 0.2);
                }
                const double a0 = c - 0.5 * ww;
                /* HM5b2b: nor where a carved balcony's opening meets it (the villa's pointed loggia, centred over its door off
                 * the bays' rhythm) */
                if (fb < 0 && k > 0 && v->role <= HV_ROW && m[1] < -0.7) {
                    int meets = 0;
                    for (int q = 0; q < g->nbalc && !meets; ++q) {
                        const HBalcony *bb = &g->balc[q];
                        meets = bb->unit == unit && bb->storey == k && home_balcony_carved(bb->kind) && bb->x0 < a0 + ww + 0.3 && bb->x1 > a0 - 0.3;
                    }
                    if (meets) continue;
                }
                if (blank && hash_float(hash3i(g->unit[unit].seed ^ 0xB1A4u, vi * 8 + i, k, b)) < (k == 0 ? 0.6f : 0.35f)) continue;
                /* the ground floor carved out under it, or a shop front there (HM5e1) */
                if (k == 0 && ground_taken(g, unit, m[0] * at + e[0] * c, m[1] * at + e[1] * c, 0.5 * ww, m[1] < -0.7)) continue;
                /* no window over a door */
                int clash = 0;
                for (int d = 0; d < g->ndoor && !clash; ++d) {
                    const HDoor *dr = &g->door[d];
                    if (k || dr->unit != unit) continue;
                    const double ds = dr->x * e[0] + dr->z * e[1], dm = dr->x * m[0] + dr->z * m[1];
                    /* (HM5b2b: the Middle East's wider: its pointed door's carved surround stands round it) */
                    /* (HM5b2c: and the stone surround round a round one's reveal) */
                    /* (HM5n2b1: the colonial's lights beside it its own) */
                    clash = fabs(dm - at) < 1.6 && fabs(ds - c) < 0.5 * (ww + home_door_span(dr)) + (home_pointed(g) && dr->arch ? 1.2 : home_round_kit(g) && dr->arch ? 0.7 : 0.3);
                }
                if (clash) continue;
                /* (HM10b3a: none left blank on design 3's garage or its rear wing's outer side: the user's side view) */
                const int keep3 = ncb > 0 || (v->role == HV_OUTRIGGER && g->style == HS_BUILDERCOLONIAL && g->unit[unit].xgOut > 0.0f);
                if (side && !keep3 && hash_float(hash3i(g->unit[unit].seed ^ 0x51DEu, vi * 8 + i, k, b)) < 0.4f) continue;
                /* nothing standing in front of it: a box from the wall out 0.35 m round the window */
                double lo[3], hi[3];
                const double ax = m[0] * at + e[0] * a0, az = m[1] * at + e[1] * a0;
                for (int q = 0; q < 2; ++q) {
                    const double mg = bay && C->kit ? -0.02 : 0.12;
                    const double s = q ? ww + mg : -mg;
                    const double px = ax + e[0] * s, pz = az + e[1] * s;
                    for (int r = 0; r < 2; ++r) {
                        const double o = r ? 0.35 : 0.01, x = px + m[0] * o, z = pz + m[1] * o;
                        if (!q && !r) { lo[0] = hi[0] = x; lo[2] = hi[2] = z; }
                        lo[0] = fmin(lo[0], x); hi[0] = fmax(hi[0], x); lo[2] = fmin(lo[2], z); hi[2] = fmax(hi[2], z);
                    }
                }
                lo[1] = sill - 0.12 + dy; hi[1] = head + 0.12 + dy;
                /* (a bay's no further back than its own back line: a cant's box, square to the axes, else reaches past the main's
                 * front where the bay stands in from the main's corner, and its windows were refused) */
                if (bay && m[1] < 0.0) hi[2] = fmin(hi[2], v->z1 - 0.02);
                if (box_blocked(C, vi, unit, lo, hi)) continue;
                double depth = g->style == HS_GEORGIAN || g->style == HS_VICTORIAN || g->style == HS_ROWHOUSE || g->style == HS_TENEMENT ? 0.14 : 0.1;
                if (g->style == HS_SPANISH && !bay) depth = 0.2;   /* (HM5n2b2: deep in the stucco's thick walls) */
                uint32_t aux = opening_aux(ww, head - sill, fin->glazing);
                if (C->kit) {
                    /* the kit's frame stands in it: the shader paints the glazing bars only past the kit's reach,
                     * and they are the frame's (a replacement's plain glass) */
                    if (bay) depth = td2bay ? 0.16 : 0.08;   /* a bay's thin walls (hk_bay's frames; HM10b2a: deep in the concrete front's panels) */
                    /* (HM6d2: window by window, as the kit's frame is: a bay's lights the bay's, as dress_bay's) */
                    const int fr = fb >= 0 ? HK_FRAME_CASEMENT : bay ? home_char_frame_at(g, unit, &C->cs[unit], 1, k, ww, home_bay_key(vi, k))
                                 : home_char_frame_at(g, unit, &C->cs[unit], m[1] < -0.7, k, ww, home_window_key(a0, k, m[0], m[1]));
                    static const uint8_t PAT[] = { HG_PLAIN, HG_SASH, HG_GEORGIAN, HG_CASEMENT, HG_GRID, HG_PLAIN, HG_PLAIN };
                    int pat = PAT[fr <= HK_FRAME_UPVC ? fr : 0];
                    /* HM5d1: the inter-war's leaded top lights, its street's casements (the bays' too) */
                    if (fr == HK_FRAME_CASEMENT && C->cs[unit].leaded && (bay || m[1] < -0.7)) pat = HG_LEADED;
                    aux = opening_aux(ww, head - sill, rrise > 0.0 ? HG_PLAIN : pat) | HOUSE_AUX_FRAMED;
                } else if (fb >= 0) aux = opening_aux(ww, head - sill, HG_CASEMENT);
                /* HM5b2b: a villa's pointed ground-floor window (one unit in two, its street front): the point at the usual head,
                 * the kit's arch at its own proportions (rise 1.32 of half the width), the frame stood in it whole */
                /* HM6b: a bay's lights are one room's: lit and dressed as one (house.glsl's shared key, insertion 15) */
                if (bay) aux |= HOUSE_AUX_SHARED | 15u << HOUSE_AUX_INS;
                double prise = 0.0;
                if (k == 0 && !bay && fb < 0 && m[1] < -0.7 && home_pointed_windows(g, unit)) prise = fmin(0.6614 * ww, 0.45 * (head - sill));
                const int opened = add_opening_arch(C, host, unit, m, e, ax, az, ww, sill, head - prise - rrise, depth, HF_GLASS, aux, prise + rrise, prise > 0.0);
                /* an RCC window's chajja, but where a balcony over it shades it (HM5e2) */
                if (opened >= 0 && g->style == HS_RCC && !bay && (m[1] > -0.7 || balc_at(g, unit, k + 1, c) < 0))
                    add_chajja(C, vi, unit, m, e, at, a0, ww, head);
                if (opened >= 0 && C->kit) {
                    GROW(C->win, C->nwin, C->capwin);
                    HsWin *w = &C->win[C->nwin++];
                    memset(w, 0, sizeof(*w));
                    w->unit = (int8_t)unit; w->vol = (int8_t)vi; w->storey = (uint8_t)k; w->bay = (uint8_t)bay; w->host = host;
                    w->balc = (int8_t)fb;
                    w->m[0] = m[0]; w->m[1] = m[1]; w->e[0] = e[0]; w->e[1] = e[1]; w->at = at;
                    w->a0 = a0; w->w = ww; w->s0 = s0; w->s1 = s1;
                    w->y0 = sill + dy; w->y1 = head + dy; w->depth = depth; w->floorY = floorY + dy;
                    w->spring = prise > 0.0 ? head - prise + dy : 0.0;
                    if (rrise > 0.0) w->kind = HSW_ROUND;
                }
                /* HM5d2: a tenement's basement light under each of the ground floor's street windows and its bays' front lights
                 * (its sheet's panel 1: the windows in the area behind the railings), its sash bars painted (no kit frame) */
                /* (HM5n2c: and a triple-decker's, its basement's windows: its sheet's panels 1, 5) */
                if (opened >= 0 && k == 0 && (g->style == HS_TENEMENT || g->style == HS_TRIPLEDECKER) && m[1] < -0.9 && g->plinth >= 0.75f &&
                    !front_porch_at(g, unit, c)) {
                    const double lw = bay ? fmin(ww, 1.3) : ww, la = c - 0.5 * lw, l0 = 0.12, l1 = g->plinth - 0.2;
                    if (add_opening(C, host, unit, m, e, m[0] * at + e[0] * la, m[1] * at + e[1] * la, lw, l0, l1, depth, HF_GLASS,
                                    opening_aux(lw, l1 - l0, HG_SASH)) >= 0)
                        C->st.windows++;
                }
                C->st.windows++;
            }
        }
        /* HM5n2a: the mid-century's window wall (its sheet's panels 1, 3, 4): floor to eaves across its bays, under a front gable
         * on up into the triangle to just under the rakes; its clerestory band high in the bays it takes */
        const double dyu = C->dy ? C->dy[unit] : 0.0, P = g->plinth, E = v->eaves;
        if (wwb > wwa) {
            const int gable = v->roof == HR_GABLE && !v->ridgeX;
            const double a = wwa, ww = wwb - wwa, t = tan(v->pitch * PI_D / 180.0);
            const double rE = E - SLAB_T - 0.12, half = 0.5 * (v1 - v0);
            const double y0 = P + 0.03, y1 = gable ? rE + t * half : E - 0.12;
            const double ax = m[0] * at + e[0] * a, az = m[1] * at + e[1] * a;
            const int r = add_opening_arch(C, host, unit, m, e, ax, az, ww, y0, y1, 0.1, HF_GLASS,
                                           opening_aux(ww, (gable ? E : y1) - y0, HG_CURTAIN) | (C->kit ? HOUSE_AUX_FRAMED : 0u), 0.0, 0);
            if (r >= 0 && gable) {
                /* the rakes: y - t (s - v0) <= rE, y + t (s - v1) <= rE (dy lifted, as the rest) */
                Solid *o = &C->s[r];
                for (int side = 0; side < 2; ++side) {
                    const double sg = side ? 1.0 : -1.0, sv = side ? v1 : v0;
                    plane_at(o, sg * t * e[0], 1.0, sg * t * e[1], m[0] * at + e[0] * sv, rE + dyu, m[1] * at + e[1] * sv, HF_REVEAL);
                }
            }
            if (r >= 0 && C->kit) {
                GROW(C->win, C->nwin, C->capwin);
                HsWin *w = &C->win[C->nwin++];
                memset(w, 0, sizeof(*w));
                w->unit = (int8_t)unit; w->vol = (int8_t)vi; w->storey = 0; w->host = host; w->balc = -1; w->kind = HSW_WALL;
                w->m[0] = m[0]; w->m[1] = m[1]; w->e[0] = e[0]; w->e[1] = e[1]; w->at = at;
                w->a0 = a; w->w = ww; w->s0 = s0; w->s1 = s1;
                w->y0 = y0 + dyu; w->y1 = (gable ? E : y1) + dyu; w->depth = 0.1; w->floorY = P + dyu;
                if (gable) { w->rE = rE + dyu; w->rT = t; w->rL = v0; w->rR = v1; }
            }
            if (r >= 0) C->st.windows++;
        }
        for (int b = 0; b < nb && clere; ++b) {
            if (!(clere >> b & 1u)) continue;
            int b1 = b;
            while (b1 + 1 < nb && (clere >> (b1 + 1) & 1u)) b1++;
            const double a = s0 + b * bw + 0.12, ww = (b1 - b + 1) * bw - 0.24, y0 = E - 0.72, y1 = E - 0.12;
            const double ax = m[0] * at + e[0] * a, az = m[1] * at + e[1] * a;
            const int r = add_opening_arch(C, host, unit, m, e, ax, az, ww, y0, y1, 0.1, HF_GLASS,
                                           opening_aux(ww, y1 - y0, HG_CURTAIN) | (C->kit ? HOUSE_AUX_FRAMED : 0u), 0.0, 0);
            if (r >= 0 && C->kit) {
                GROW(C->win, C->nwin, C->capwin);
                HsWin *w = &C->win[C->nwin++];
                memset(w, 0, sizeof(*w));
                w->unit = (int8_t)unit; w->vol = (int8_t)vi; w->storey = 0; w->host = host; w->balc = -1; w->kind = HSW_CLERESTORY;
                w->m[0] = m[0]; w->m[1] = m[1]; w->e[0] = e[0]; w->e[1] = e[1]; w->at = at;
                w->a0 = a; w->w = ww; w->s0 = s0; w->s1 = s1;
                w->y0 = y0 + dyu; w->y1 = y1 + dyu; w->depth = 0.1; w->floorY = P + dyu;
            }
            if (r >= 0) C->st.windows++;
            b = b1;
        }
        /* HM5n2a: the craftsman's ribbon of gridded lights in its front gable (its sheet's panel 1), lighting the rooms in its roof:
         * over the attic's floor and the porch's roof, clear of the rakes; three where the gable has the room, else two */
        /* (HM10b4b: none in the craftsman's design 4's: its band of glass instead, home_shell_ins.c add_cr4) */
        if (g->style == HS_CRAFTSMAN && v->role <= HV_ROW && v->unit != HG_ROW_WIDE && v->roof == HR_GABLE && !v->ridgeX && m[1] < -0.7 && !bay &&
            !home_cr4_side(g, unit)) {
            const double t = tan(v->pitch * PI_D / 180.0), half = 0.5 * (v1 - v0), sc = 0.5 * (v0 + v1);
            const double yA = P + v->storeys * g->storeyH;
            double ptop = -1.0;
            for (int i2 = 0; i2 < g->nvol; ++i2) {
                const HVol *p = &g->vol[i2];
                if (p->role == HV_PORCH && p->unit == unit && fabs(p->z1 - v->z0) < 0.05) ptop = fmax(ptop, p->top);
            }
            const double sill = fmax(yA + 0.45, ptop + 0.25);
            for (int n = 3; n >= 2; --n) {
                const double lw = 0.9 + 0.1 * hash_float(hash_combine(g->unit[unit].seed, 0x51B0u)), Wr = n * lw;
                const double rake = E - SLAB_T - 0.15 + t * (half - 0.5 * Wr - 0.1);
                const double head = fmin(sill + 1.3, rake);
                if (head - sill < 0.85 || Wr > 2.0 * half - 1.0) continue;
                const double a = sc - 0.5 * Wr, ax = m[0] * at + e[0] * a, az = m[1] * at + e[1] * a;
                const int r = add_opening_arch(C, host, unit, m, e, ax, az, Wr, sill, head, 0.1, HF_GLASS,
                                               opening_aux(Wr, head - sill, HG_GRID) | (C->kit ? HOUSE_AUX_FRAMED : 0u), 0.0, 0);
                if (r >= 0 && C->kit) {
                    GROW(C->win, C->nwin, C->capwin);
                    HsWin *w = &C->win[C->nwin++];
                    memset(w, 0, sizeof(*w));
                    w->unit = (int8_t)unit; w->vol = (int8_t)vi; w->storey = (uint8_t)v->storeys; w->host = host; w->balc = -1; w->kind = HSW_RIBBON;
                    w->m[0] = m[0]; w->m[1] = m[1]; w->e[0] = e[0]; w->e[1] = e[1]; w->at = at;
                    w->a0 = a; w->w = Wr; w->s0 = s0; w->s1 = s1;
                    w->y0 = sill + dyu; w->y1 = head + dyu; w->depth = 0.1; w->floorY = yA + dyu;
                }
                if (r >= 0) C->st.windows++;
                break;
            }
        }
        /* HM5n2c: a pair of sashes in a triple-decker's pedimented street gable (its sheet's panel 1), over its level cornice and
         * clear of the raking cornices (their undersides rise from its top at the main's pitch); one in the middle where the
         * gable is too low for two */
        if (home_td_pediment(g, v) && v->unit != HG_ROW_WIDE && m[1] < -0.7 && !bay) {
            const double t = tan(v->pitch * PI_D / 180.0), half = 0.5 * (v1 - v0), sc = 0.5 * (v0 + v1);
            const double ct = home_cornice_top(v), sill = ct + 0.3, lw = 0.78, gap = 0.36;
            for (int n = 2; n >= 1; --n) {
                const double off = n == 2 ? 0.5 * gap + lw : 0.5 * lw;
                const double head = fmin(sill + 1.3, ct + t * (half - off) - 0.3);
                if (head - sill < 0.85) continue;
                for (int q = 0; q < n; ++q) {
                    const double a = n == 2 ? (q ? sc + 0.5 * gap : sc - 0.5 * gap - lw) : sc - 0.5 * lw;
                    const double ax = m[0] * at + e[0] * a, az = m[1] * at + e[1] * a;
                    const int r = add_opening_arch(C, host, unit, m, e, ax, az, lw, sill, head, 0.1, HF_GLASS,
                                                   opening_aux(lw, head - sill, HG_SASH) | (C->kit ? HOUSE_AUX_FRAMED : 0u), 0.0, 0);
                    if (r >= 0 && C->kit) {
                        GROW(C->win, C->nwin, C->capwin);
                        HsWin *w = &C->win[C->nwin++];
                        memset(w, 0, sizeof(*w));
                        w->unit = (int8_t)unit; w->vol = (int8_t)vi; w->storey = (uint8_t)v->storeys; w->host = host; w->balc = -1;
                        w->m[0] = m[0]; w->m[1] = m[1]; w->e[0] = e[0]; w->e[1] = e[1]; w->at = at;
                        w->a0 = a; w->w = lw; w->s0 = s0; w->s1 = s1;
                        w->y0 = sill + dyu; w->y1 = head + dyu; w->depth = 0.1; w->floorY = P + v->storeys * g->storeyH + dyu;
                    }
                    if (r >= 0) C->st.windows++;
                }
                break;
            }
        }
    }
}

/* A box of steps' or a deck's: its top and sides HF_STEP, standing on the garden. */
static void add_step_box(Ctx *C, int unit, int vi, double x0, double z0, double x1, double z1, double y1, int fin) {
    /* (snag 2026-12-01: from the ground at the steps' foot, HUnit.fall under the unit's footing) */
    const double y0 = unit >= 0 && unit < C->g->nunit ? -C->g->unit[unit].fall : 0.0;
    if (x1 - x0 < 0.05 || z1 - z0 < 0.05 || y1 < y0 + 0.02) return;
    Solid *s = solid_new(C, unit, vi, 0);
    s->stepFin = (uint8_t)fin;
    box_planes(s, x0, y0, z0, x1, y1, z1, HF_STEP, HF_STEP, NOFACE);
    solid_lift(s, C->dy ? C->dy[unit] : 0.0);
}

static void add_post(Ctx *C, int unit, int vi, double x, double z, double y0, double y1) {
    Solid *s = solid_new(C, unit, vi, 0);
    box_planes(s, x - 0.07, y0, z - 0.07, x + 0.07, y1, z + 0.07, HF_TRIM, HF_TRIM, NOFACE);
    solid_lift(s, C->dy ? C->dy[unit] : 0.0);
}

/* Steps down from zf (the front of a stoop or a porch's floor) towards the street, x0..x1 wide, from the floor P. */
/* (tread0 > 0: a stoop's, home_stoop's) */
static void add_steps(Ctx *C, int unit, int vi, double x0, double x1, double zf, double P, int fin, double tread0) {
    /* (snag 2026-12-01: down to the ground at their foot, HUnit.fall under the floor's footing: home_step_risers) */
    double h;
    const int nr = home_step_risers(C->g, unit, P, &h);
    if (!nr) return;
    double tread = 0.28;
    /* (snag 2026-12-01: shallower, to STEP_TREAD_MIN at the steepest (0.16 before), before a step is lost at the street and
     * the first riser left several risers tall) */
    if (nr > 1 && zf - 0.1 < tread * (nr - 1)) tread = fmax(STEP_TREAD_MIN, (zf - 0.1) / (nr - 1));
    if (tread0 > 0.0) tread = tread0;
    for (int i = 1; i < nr; ++i) {
        const double za = zf - i * tread, zb = zf - (i - 1) * tread;
        if (zb < 0.05) break;
        add_step_box(C, unit, vi, x0, fmax(0.02, za), x1, zb + 0.05, P - i * h, fin);
    }
}

/* A box carved out of a body (HM5e1: pilotis' and a five-foot way's spaces): its top a ceiling, its floor a step's
 * finish, its sides walls (the columns' and piers' faces, the core's front). */
static int add_carve(Ctx *C, int host, int unit, double x0, double z0, double x1, double z1, double y0, double y1, int fin) {
    if (host < 0 || x1 - x0 < 0.05 || z1 - z0 < 0.05) return -1;
    Solid *s = solid_new(C, unit, C->s[host].vol, 1);
    s->host = host;
    box_planes(s, x0, y0, z0, x1, y1, z1, HF_WALL, HF_CEILING, HF_STEP);
    s->stepFin = (uint8_t)fin;
    s->o[0] = x0; s->o[1] = y0; s->o[2] = z0;
    s->t[0] = 1.0; s->t[1] = 0.0; s->t[2] = 0.0;
    solid_lift(s, C->dy ? C->dy[unit] : 0.0);
    return (int)(s - C->s);
}
int hs_carve(Ctx *C, int host, int unit, double x0, double z0, double x1, double z1, double y0, double y1, int fin) {
    return add_carve(C, host, unit, x0, z0, x1, z1, y0, y1, fin);
}

static int add_carve(Ctx *C, int host, int unit, double x0, double z0, double x1, double z1, double y0, double y1, int fin);
/* Pilotis (HM5e1, the Korean villa): the ground storey of the unit's slice carved open from the front back to the core,
 * columns at its free corners and along a long front; where the slice ends at a party wall that wall comes down as a fin. */
static void add_pilotis(Ctx *C, int u, const HVol *m, const HVol *p, int host, int fin) {
    const double c = PILOTIS_COL, out = 0.3, y1 = p->eaves;
    const int freeW = p->x0 <= m->x0 + 0.05, freeE = p->x1 >= m->x1 - 0.05;
    const double fx0 = freeW ? p->x0 + c : p->x0 + 0.12, fx1 = freeE ? p->x1 - c : p->x1 - 0.12;
    /* the front between its columns: a middle column where the span runs past PILOTIS_SPAN */
    const int nbay = (int)fmax(1.0, ceil((fx1 - fx0) / PILOTIS_SPAN));
    const double bw = (fx1 - fx0 - (nbay - 1) * c) / nbay;
    for (int k = 0; k < nbay; ++k) {
        const double a = fx0 + k * (bw + c);
        add_carve(C, host, u, a, p->z0 - out, a + bw, p->z1, 0.0, y1, fin);
        /* under the middle columns' line, behind them, open too */
        if (k + 1 < nbay) add_carve(C, host, u, a + bw - 0.01, p->z0 + c, a + bw + c + 0.01, p->z1, 0.0, y1, fin);
    }
    /* the free sides open between a column at the front corner and one at the core */
    if (freeW) add_carve(C, host, u, p->x0 - out, p->z0 + c, fx0 + 0.01, p->z1 - c, 0.0, y1, fin);
    if (freeE) add_carve(C, host, u, fx1 - 0.01, p->z0 + c, p->x1 + out, p->z1 - c, 0.0, y1, fin);
}

/* HM5b2a: a five-foot way runs on through its party lines (the shophouse sheet's panels 1-6: a covered walk along the
 * row), the shared pier between two units cut back to a core inside the kit's round column (home_arcade_core); a row's
 * end keeps its pier as the walk's end wall. Each unit carves its own side of the line and a little past it. */
static void add_arcade_through(Ctx *C, int u, const HVol *m, const HVol *p, int host, int fin) {
    const HGraph *g = C->g;
    const double y0 = g->plinth, y1 = p->eaves, zf = m->z0, zb = p->z1;
    for (int side = 0; side < 2; ++side) {
        double cx, cz0, cz1, half;
        if (!home_arcade_core(g, u, side, &cx, &cz0, &cz1, &half)) continue;
        if (side == 0) {   /* the line at the unit's x0 */
            add_carve(C, host, u, cx + half, zf - 0.3, p->x0 + 0.01, zb, y0, y1, fin);
            add_carve(C, host, u, cx - 0.3, cz1, cx + half + 0.01, zb, y0, y1, fin);
            add_carve(C, host, u, cx - 0.3, zf - 0.3, cx + half + 0.01, cz0, y0, y1, fin);
        } else {           /* the line at its x1 */
            add_carve(C, host, u, p->x1 - 0.01, zf - 0.3, cx - half, zb, y0, y1, fin);
            add_carve(C, host, u, cx - half - 0.01, cz1, cx + 0.3, zb, y0, y1, fin);
            add_carve(C, host, u, cx - half - 0.01, zf - 0.3, cx + 0.3, cz0, y0, y1, fin);
        }
    }
}

/* HM5n2a: the craftsman's porch (its sheet's panels 1-6): steps as wide as a pier's bay, centred on the door; the deck's front
 * and sides rubble to its floor; battered rubble piers at its corners and between, each under a cap stone that the kit's
 * tapered column stands on (HsPost), a solid rubble parapet between them with its coping, open at the steps. */
int home_craft_porch(const HGraph *g, const HVol *p) {
    return g->style == HS_CRAFTSMAN && p && (p->kind == HP_VERANDA || p->kind == HP_OPEN) && g->plinth >= 0.5f;
}
void home_craft_steps(const HGraph *g, int u, double *x0, double *x1) {
    const HUnit *un = &g->unit[u];
    const HDoor *d = un->door >= 0 ? &g->door[un->door] : NULL;
    const double w = 2.0 + 0.5 * hash_float(hash_combine(un->seed, 0x57E9u));
    const double cx = d ? d->x : 0.5 * (un->x0 + un->x1);
    *x0 = cx - 0.5 * w; *x1 = cx + 0.5 * w;
    /* (HM10b4b: the craftsman's design 4's clear of its louvre room, 0.3 m: the mock-up's) */
    HCr4 a4;
    if (home_cr4_u(g, u, &a4)) {
        const double lim = a4.lx - a4.o * 0.3;
        if (a4.o > 0.0f && *x1 > lim) { *x0 -= *x1 - lim; *x1 = lim; }
        else if (a4.o < 0.0f && *x0 < lim) { *x1 += lim - *x0; *x0 = lim; }
    }
}
#define CRAFT_PIER0 0.36   /* a pier's half side at its foot */
#define CRAFT_PIER1 0.29   /* ...under its cap */
#define CRAFT_CAP   0.08
static Solid *rubble_solid(Ctx *C, int u, int vi) {
    Solid *s = solid_new(C, u, vi, 0);
    s->wallFin = HW_RUBBLE;
    s->wallCol = C->fin[u].zoneFin == HW_RUBBLE ? C->fin[u].zoneCol : 0;
    return s;
}
static void craft_porch(Ctx *C, int u, int pi, const HVol *m, const HVol *p) {
    const HGraph *g = C->g;
    const double P = g->plinth, dyu = C->dy ? C->dy[u] : 0.0;
    const uint32_t h = hash_combine(g->unit[u].seed, 0x9C3Eu);
    double sx0, sx1;
    home_craft_steps(g, u, &sx0, &sx1);
    /* between the corner piers with room for the cheek walls; (snag 2026-12-01) where that leaves under 1.2 m of steps, the
     * steps fill the room between the piers' feet, no cheek walls (a narrow porch's: the piers flank them) */
    int cheeks = 1;
    {
        double lo = p->x0 + 2.0 * CRAFT_PIER0 + 0.32, hi = p->x1 - 2.0 * CRAFT_PIER0 - 0.32;
        if (hi - lo < 1.2) { cheeks = 0; lo = p->x0 + 2.0 * CRAFT_PIER0 + 0.02; hi = p->x1 - 2.0 * CRAFT_PIER0 - 0.02; }
        if (sx1 - sx0 > hi - lo) { sx0 = lo; sx1 = hi; }
        else if (sx0 < lo) { sx1 += lo - sx0; sx0 = lo; }
        else if (sx1 > hi) { sx0 -= sx1 - hi; sx1 = hi; }
    }
    /* the deck: rubble walls to the floor, a stone top */
    Solid *dk = rubble_solid(C, u, pi);
    box_planes(dk, p->x0, 0.0, p->z0, p->x1, P, m->z0, HF_WALL, HF_STEP, NOFACE);
    dk->stepFin = HST_STONE;
    /* a pair's or a row's decks meet at the party line: the side there is the neighbour's deck's, unless it stands lower */
    for (int side = 0; side < 2; ++side) {
        const int nb = side ? u + 1 : u - 1;
        const double edge = side ? g->unit[u].x1 : g->unit[u].x0;
        if (nb < 0 || nb >= g->nunit || fabs((side ? p->x1 : p->x0) - edge) > 0.02) continue;
        if ((C->dy ? C->dy[nb] : 0.0) >= dyu - 1e-3) dk->surf[side] = NOFACE;
    }
    solid_lift(dk, dyu);
    /* the piers: at the corners and about every 3.3 m between, none in the steps' way */
    const double ptop = P + 0.85 + 0.15 * hash_float(hash_combine(h, 1u)), zc = p->z0 + CRAFT_PIER0 - 0.04;
    double px[8];
    int np = 0;
    /* (a corner pier at a party line keeps to its own side: the neighbour's stands across it) */
    const int partyW = u > 0 && fabs(p->x0 - g->unit[u].x0) < 0.02, partyE = u + 1 < g->nunit && fabs(p->x1 - g->unit[u].x1) < 0.02;
    const double a = p->x0 + CRAFT_PIER0 + (partyW ? 0.02 : -0.04), b = p->x1 - CRAFT_PIER0 - (partyE ? 0.02 : -0.04);
    const int mid = (int)fmax(0.0, floor((b - a) / 3.3 + 0.5) - 1.0);
    px[np++] = a;
    for (int k = 1; k <= mid && np < 7; ++k) {
        double x = a + (b - a) * k / (mid + 1);
        if (x + CRAFT_PIER0 > sx0 - 0.05 && x - CRAFT_PIER0 < sx1 + 0.05) {
            /* moved to the steps' nearer side, if it stays clear of its neighbours */
            x = x < 0.5 * (sx0 + sx1) ? sx0 - 0.05 - CRAFT_PIER0 : sx1 + 0.05 + CRAFT_PIER0;
            if (x - a < 1.2 || b - x < 1.2) continue;
        }
        px[np++] = x;
    }
    px[np++] = b;
    /* (HM10b4b: the craftsman's design 3's: none at the block's end, the strut's place; its columns to the section's fascia, no
     * beam (HsPost.cast 5); its steps' cheeks precast, CR3_CHEEK over the deck) */
    const int c3 = home_cr3_side(g, u), c4 = home_cr4_side(g, u) != 0, c5 = home_cr5_side(g, u);
    if (c3 > 0) np--;
    else if (c3 < 0) { for (int k = 0; k + 1 < np; ++k) px[k] = px[k + 1]; np--; }
    /* (HM10b4b: design 4's at its two ends alone, under the beam) */
    if ((c4 || c5) && np > 2) { px[1] = px[np - 1]; np = 2; }   /* (and design 5's, under its timber beam) */
    for (int k = 0; k < np; ++k) {
        /* battered: its faces lean in from CRAFT_PIER0 at the foot to CRAFT_PIER1 under the cap */
        Solid *s = rubble_solid(C, u, pi);
        const double lean = (CRAFT_PIER0 - CRAFT_PIER1) / ptop;
        for (int q = 0; q < 4; ++q) {
            const double nx = q == 0 ? -1.0 : q == 1 ? 1.0 : 0.0, nz = q == 2 ? -1.0 : q == 3 ? 1.0 : 0.0;
            plane_at(s, nx, lean, nz, px[k] + nx * CRAFT_PIER0, 0.0, zc + nz * CRAFT_PIER0, HF_WALL);
        }
        plane_at(s, 0, 1, 0, 0, ptop, 0, NOFACE);
        plane_at(s, 0, -1, 0, 0, 0.0, 0, NOFACE);
        solid_lift(s, dyu);
        Solid *c = rubble_solid(C, u, pi);
        box_planes(c, px[k] - CRAFT_PIER1 - 0.05, ptop, zc - CRAFT_PIER1 - 0.05, px[k] + CRAFT_PIER1 + 0.05, ptop + CRAFT_CAP, zc + CRAFT_PIER1 + 0.05,
                   HF_COPING, HF_COPING, HF_COPING);
        solid_lift(c, dyu);
        if (C->kit) {
            GROW(C->post, C->npost, C->cappost);
            HsPost *hp = &C->post[C->npost++];
            hp->unit = (int8_t)u; hp->vol = (int8_t)pi; hp->storey = 0; hp->cast = c3 || c4 || c5 ? 5 : 0; hp->x = px[k]; hp->z = zc; hp->y0 = ptop + CRAFT_CAP + dyu; hp->y1 = p->eaves + dyu;
        } else add_post(C, u, pi, px[k], zc, ptop + CRAFT_CAP, p->eaves);
    }
    /* the parapet between them along the front and back along the sides, open at the steps */
    const double pt = 0.3, top = P + 0.78;
    for (int k = 0; k + 1 < np; ++k) {
        const double r0 = px[k] + CRAFT_PIER1, r1 = px[k + 1] - CRAFT_PIER1;
        double run[2][2];
        int nrun = 0;
        if (sx1 + 0.02 <= r0 || sx0 - 0.02 >= r1) { run[0][0] = r0; run[0][1] = r1; nrun = 1; }
        else {
            if (sx0 - 0.02 - r0 >= 0.15) { run[nrun][0] = r0; run[nrun][1] = sx0 - 0.02; nrun++; }
            if (r1 - sx1 - 0.02 >= 0.15) { run[nrun][0] = sx1 + 0.02; run[nrun][1] = r1; nrun++; }
        }
        for (int q = 0; q < nrun; ++q) {
            const double q0 = run[q][0], q1 = run[q][1];
            /* (HM10b4b: design 4's none between its steps and its corner pier: the louvre room's front there) */
            if (c4 && home_cr4_side(g, u) * (q0 + q1 - sx0 - sx1) > 0.0) continue;
            Solid *s = rubble_solid(C, u, pi);
            box_planes(s, q0, P - 0.05, zc - 0.5 * pt, q1, top, zc + 0.5 * pt, HF_WALL, HF_COPING, NOFACE);
            solid_lift(s, dyu);
        }
    }
    for (int side = 0; side < 2; ++side) {
        if (c3 && (side ? 1 : -1) == c3) continue;   /* (HM10b4b: none at design 3's strut) */
        if (c4 && (side ? 1 : -1) == home_cr4_side(g, u)) continue;   /* (nor at design 4's corner pier: the canopy's side open) */
        if (c5 && (side ? 1 : -1) == c5) continue;   /* (nor at design 5's bay) */
        /* (stopping short of the wall: a window may stand behind its end) */
        const double x = side ? b : a, z0 = zc + CRAFT_PIER1, z1 = m->z0 - 0.45;
        if (z1 - z0 < 0.3) continue;
        Solid *s = rubble_solid(C, u, pi);
        box_planes(s, x - 0.5 * pt, P - 0.05, z0, x + 0.5 * pt, top, z1, HF_WALL, HF_COPING, NOFACE);
        solid_lift(s, dyu);
    }
    /* the steps down from the deck between rubble cheek walls with cap stones */
    const int nr = home_step_risers(g, u, P, NULL);   /* (snag 2026-12-01: down to the ground at their foot) */
    double tread = 0.28;
    if (nr > 1 && p->z0 - 0.1 < tread * (nr - 1)) tread = fmax(STEP_TREAD_MIN, (p->z0 - 0.1) / (nr - 1));   /* (snag 2026-12-01: 0.2 before) */
    const double run = tread * (nr - 1) + 0.1, zs = fmax(0.05, p->z0 - run);
    add_steps(C, u, pi, sx0, sx1, p->z0, P, HST_STONE, tread);
    for (int side = 0; side < 2 && cheeks; ++side) {
        const double x0 = side ? sx1 : sx0 - 0.3, x1 = x0 + 0.3;
        Solid *s = rubble_solid(C, u, pi);
        box_planes(s, x0, -g->unit[u].fall, zs, x1, P + (c3 ? CR3_CHEEK : 0.25), p->z0 + 0.01, HF_WALL, c3 ? HF_WALL : HF_COPING, NOFACE);
        if (c3) { s->wallFin = HW_CONCRETE; s->wallCol = home_cr3_precast(g, u); }
        solid_lift(s, dyu);
    }
}

/* HM5n2c: the triple-decker's porch stack (home_porch_stack; its sheet's panels 1, 5): a timber deck on the basement's height,
 * a slab at each upper floor (its top a timber deck, its underside the ceiling of the porch below, its edges the trim's), the
 * flat roof over the top one the volume's own (add_volume); the kit's boxed columns at its free front corners on every deck,
 * each to the slab over it (HsPost.storey: the dressing's balustrades along each deck); a door to each upper flat at the
 * ground door's place (home_stack_door), the kit's half-glazed door in it. */
/* (HM10b2a) the concrete front's stack (design 2): each upper deck's two halves between its piers' faces (h), which of them
 * is the bay's (returned: 0 the low x's), its columns (*n) */
/* HM10b2b: unit u's porch stack, or NULL */
static const HVol *td_stack(const HGraph *g, int u) {
    for (int i = 0; i < g->nvol; ++i)
        if (g->vol[i].unit == u && g->vol[i].role == HV_PORCH && home_porch_stack(&g->vol[i])) return &g->vol[i];
    return NULL;
}
static int td2_halves(const HGraph *g, int u, const HVol *p, float h[2][2], int *n) {
    const HVol *b = NULL, *m = &g->vol[home_main(g)];
    for (int i = 0; i < g->nvol; ++i)
        if (g->vol[i].unit == u && g->vol[i].role == HV_BAY) b = &g->vol[i];
    const float bx = b ? 0.5f * (b->x0 + b->x1) : 0.5f * (m->x0 + m->x1);
    float px[3];
    *n = home_stack_cols(g, p, px);
    const float mid = *n == 3 ? px[1] : 0.5f * (px[0] + px[*n - 1]), pier = *n == 3 ? STACK_PIER : 0.0f;
    h[0][0] = px[0] + STACK_PIER; h[0][1] = mid - pier;
    h[1][0] = mid + pier; h[1][1] = px[*n - 1] - STACK_PIER;
    return bx < 0.5f * (p->x0 + p->x1) ? 0 : 1;
}
int home_td_run_side(const HGraph *g, int u) {
    if (g->style != HS_TRIPLEDECKER || u < 0 || u >= g->nunit) return 0;
    const int dsg = home_unit_design(g, u);
    if (dsg < 2) return 0;
    const HVol *m = &g->vol[home_main(g)];
    /* (HM10b2b: 4 and 5 their bay's side, 6 its tower's: each panel's run down the far side) */
    for (int i = 0; i < g->nvol; ++i) {
        const HVol *v = &g->vol[i];
        const int sig = dsg == 3 ? v->role == HV_WING && v->kind == HWING_DRUM : dsg == 6 ? v->role == HV_WING && v->kind == HWING_TDTOWER : v->role == HV_BAY;
        if (v->unit != u || !sig) continue;
        return 0.5f * (v->x0 + v->x1) < 0.5f * (m->x0 + m->x1) ? -1 : 1;
    }
    return 0;
}
int home_stack_door(const HGraph *g, int u, int k, float *x, float *w) {
    if (u < 0 || u >= g->nunit || k < 0 || g->unit[u].door < 0) return 0;
    const HDoor *d = &g->door[g->unit[u].door];
    const HVol *p = NULL;
    for (int i = 0; i < g->nvol; ++i)
        if (g->vol[i].role == HV_PORCH && g->vol[i].unit == u) p = &g->vol[i];
    /* (HM10b2b: the tower's design (6): the front door in its tower, a door off every deck, the ground's the ground flat's own,
     * between the middle post and the buttress; the buttresses' (4): its upper flats' in the outer half of their deck) */
    const int dsg = g->style == HS_TRIPLEDECKER ? home_unit_design(g, u) : 0;
    if (!home_porch_stack(p) || k >= p->storeys) return 0;
    const float dw = fminf(d->width, 0.95f);
    float px[3], a, b;
    if (dsg == 6 && home_td_deck(g, u, 0, &a, &b) && home_stack_cols_at(g, p, 0, px) == 2) {
        const int free0 = a <= p->x0 + 0.01f;
        const float lo = free0 ? px[1] : a, hi = free0 ? b : px[0];
        if (hi - lo < dw + 0.2f) return 0;
        if (x) *x = 0.5f * (lo + hi);
        if (w) *w = dw;
        return 1;
    }
    if (k < 1 || fabsf(p->z1 - d->z) > 0.05f) return 0;
    float dx = d->x;
    HTdButt bt[2];
    if (dsg == 4 && home_td_deck(g, u, 1, &a, &b) && home_td_butts(g, u, bt) == 2) {
        const float mid = 0.5f * (a + b);
        const int lo0 = bt[1].x0 + bt[1].x1 < p->x0 + p->x1;   /* (the outer buttress at x0) */
        dx = lo0 ? fmaxf(0.5f * (a + mid), a + 0.08f + 0.5f * dw) : fminf(0.5f * (mid + b), b - 0.08f - 0.5f * dw);
        if (x) *x = dx;
        if (w) *w = dw;
        return 1;
    }
    if (g->style == HS_TRIPLEDECKER && home_unit_design(g, u) == 2) {
        /* (HM10b2a: the concrete front's upper doors in the half away from the bay, behind rails, the panel's: the breeze
         * blocks take the bay's; a deck with no middle pier's at 0.1 m in from its end pier, else its half's middle) */
        float h[2][2];
        int n;
        const int o = 1 - td2_halves(g, u, p, h, &n);
        if (n == 3) dx = 0.5f * (h[o][0] + h[o][1]);
        else dx = o == 0 ? h[0][0] + 0.1f + 0.5f * dw : h[1][1] - 0.1f - 0.5f * dw;
    }
    if (x) *x = dx;
    if (w) *w = dw;
    return 1;
}
/* HM5n3b2: the stack rebuilt in cast concrete by its owner (the triple-decker's panel 2, call 4: about one in five) */
int home_stack_concrete(const HGraph *g, int u) {
    if (g->style != HS_TRIPLEDECKER || u < 0 || u >= g->nunit) return 0;
    const HVol *p = NULL;
    for (int i = 0; i < g->nvol; ++i)
        if (g->vol[i].role == HV_PORCH && g->vol[i].unit == u) p = &g->vol[i];
    /* (HM10b2a: the owner's design 2, its sheet's panel 2: drawn with the graph, the harness's forced one too; was one in five) */
    /* (HM10b2b: and the buttresses' (4), its piers and slabs TD2's between the buttresses) */
    return home_porch_stack(p) && (home_unit_design(g, u) == 2 || home_unit_design(g, u) == 4);
}
int home_stack_steel(const HGraph *g, int u) {
    if (g->style != HS_TRIPLEDECKER || u < 0 || u >= g->nunit || home_unit_design(g, u) != 3) return 0;
    for (int i = 0; i < g->nvol; ++i)
        if (g->vol[i].role == HV_PORCH && g->vol[i].unit == u && home_porch_stack(&g->vol[i])) return 1;
    return 0;
}
/* the steel stack's roof slab out STACK_CANT past its front and its free side (the main's corner's, away from the drum) */
int home_stack_cant(const HGraph *g, int u, float *x0, float *z0, float *x1) {
    /* (HM10b2b: and the tower's design's (6): out past its front and its free side, its other end at the tower) */
    if (!home_stack_steel(g, u) && !(g->style == HS_TRIPLEDECKER && home_unit_design(g, u) == 6 && td_stack(g, u))) return 0;
    const HVol *p = NULL, *m = &g->vol[home_main(g)];
    for (int i = 0; i < g->nvol; ++i)
        if (g->vol[i].role == HV_PORCH && g->vol[i].unit == u && home_porch_stack(&g->vol[i])) p = &g->vol[i];
    if (!p) return 0;
    *x0 = p->x0 - (fabsf(p->x0 - m->x0) < 0.05f ? STACK_CANT : 0.0f);
    *x1 = p->x1 + (fabsf(p->x1 - m->x1) < 0.05f ? STACK_CANT : 0.0f);
    *z0 = p->z0 - STACK_CANT;
    return 1;
}
/* the concrete front's breeze panels (design 2): across the half of each upper deck nearer the bay (its two piers' span
 * there, or the deck's half where it has two), between the piers' faces; clear of the upper flats' doors (the panel's
 * doors stand behind rails, home_stack_door puts them in the other half): what is left of the bay's half beside a door,
 * else the other's */
int home_stack_breeze(const HGraph *g, int u, float *xa, float *xb) {
    if (g->style != HS_TRIPLEDECKER || u < 0 || u >= g->nunit || home_unit_design(g, u) != 2) return 0;
    const HVol *p = NULL;
    for (int i = 0; i < g->nvol; ++i)
        if (g->vol[i].unit == u && g->vol[i].role == HV_PORCH && home_porch_stack(&g->vol[i])) p = &g->vol[i];
    if (!p) return 0;
    float h[2][2], dx, dw;
    int n;
    const int bay = td2_halves(g, u, p, h, &n);
    if (home_stack_door(g, u, 1, &dx, &dw)) {
        const float d0 = dx - 0.5f * dw - TD_BREEZE_DOOR, d1 = dx + 0.5f * dw + TD_BREEZE_DOOR;
        for (int s = 0; s < 2; ++s)
            if (d1 > h[s][0] && d0 < h[s][1]) {
                if (d0 - h[s][0] >= h[s][1] - d1) h[s][1] = d0;
                else h[s][0] = d1;
            }
    }
    const int s = h[bay][1] - h[bay][0] >= TD_BREEZE_MIN ? bay : 1 - bay;
    *xa = h[s][0];
    *xb = h[s][1];
    return *xb - *xa >= TD_BREEZE_MIN;
}
/* HM10b2b: the triple-decker's raked buttresses (designs 4, 6; home.h HTdButt) */
int home_td_tower(const HGraph *g, int u) {
    for (int i = 0; i < g->nvol; ++i)
        if (g->vol[i].unit == u && g->vol[i].role == HV_WING && g->vol[i].kind == HWING_TDTOWER) return i;
    return -1;
}
uint8_t home_td_precast(const HGraph *g, int u) {
    const uint32_t own = hash_combine(u >= 0 && u < g->nunit ? g->unit[u].seed : g->seed, 0xF1A2u);
    return (uint8_t)(pick_hex("0012", hash_combine(own, 0xD2C0u)) | HWC_PRECAST);
}
static void butt_set(HTdButt *b, float xa, float xb, float y1, float zf, float zt, float z1) {
    b->x0 = fminf(xa, xb); b->x1 = fmaxf(xa, xb);
    b->y1 = y1; b->zf = fminf(zf, zt); b->zt = zt; b->z1 = z1;
}
int home_td_butts(const HGraph *g, int u, HTdButt b[2]) {
    if (g->style != HS_TRIPLEDECKER || u < 0 || u >= g->nunit || g->nvol < 1) return 0;
    const int dsg = home_unit_design(g, u);
    if (dsg != 4 && dsg != 6) return 0;
    const HVol *m = &g->vol[home_main(g)], *p = td_stack(g, u), *o = NULL;
    for (int i = 0; i < g->nvol; ++i) {
        const HVol *v = &g->vol[i];
        if (v->unit == u && (dsg == 4 ? v->role == HV_BAY : v->role == HV_WING && v->kind == HWING_TDTOWER)) o = v;
    }
    if (!p || !o) return 0;
    /* (s: from the stack towards the bay or the tower; in: their side by the stack) */
    const float s = 0.5f * (o->x0 + o->x1) > 0.5f * (p->x0 + p->x1) ? 1.0f : -1.0f, in = s > 0.0f ? o->x0 : o->x1;
    /* (each raked towards the pavement only: its foot TD_BUTT_FOOT past the stack's front, as far as the front yard holds it
     * clear of the street's line, its back into the main's front) */
    const float foot = fmaxf(p->z0 - TD_BUTT_FOOT, TD_BUTT_YARD), z1 = m->z0 + 0.02f;
    if (dsg == 6) {
        /* against the tower's face, its top under the stack's roof slab, just behind the slab's cantilevered edge */
        butt_set(&b[0], in - s * TD6_BUTT_W, in, p->top - STACK_SLAB_C + 0.02f, foot, p->z0 - STACK_CANT + TD6_BUTT_IN, z1);
        return 1;
    }
    /* design 4: the inner against the bay's side (2 cm into it); the outer at the stack's free corner, out past the side wall
     * as far as the side yard spares (HVol.butt); both up to the main's coping */
    const float top = p->z0 - TD4_BUTT_TOP;
    butt_set(&b[0], in - s * TD4_IN_W, in + s * 0.02f, m->top, foot, top, z1);
    const float e = s > 0.0f ? p->x0 : p->x1, out = fminf(0.01f * p->butt, TD4_OUT_MAX);
    butt_set(&b[1], e - s * out, e + s * TD4_OUT_IN, m->top, foot, top, z1);
    return 2;
}
/* HM10b2b: the inner buttress's cutouts (design 4; home.h HTdCut): one a storey, each deck's end, its back clear of the bay
 * (a canted bay's cant falls away from the buttress; a square one's side lies against it, so in front of it) */
int home_td_cuts(const HGraph *g, int u, HTdCut c[4]) {
    HTdButt b[2];
    if (g->style != HS_TRIPLEDECKER || home_unit_design(g, u) != 4 || home_td_butts(g, u, b) != 2) return 0;
    const HVol *m = &g->vol[home_main(g)], *p = td_stack(g, u), *bay = NULL;
    for (int i = 0; i < g->nvol; ++i) if (g->vol[i].unit == u && g->vol[i].role == HV_BAY) bay = &g->vol[i];
    if (!p || !bay) return 0;
    const float P = g->plinth, sh = g->storeyH;
    const float zb = bay->kind == HBAY_CANTED ? m->z0 - TD4_CUT_EDGE : fminf(m->z0 - TD4_CUT_EDGE, bay->z0 - 0.1f);
    int n = 0;
    for (int k = 0; k < p->storeys && n < 4; ++k) {
        const float y0 = k ? P + (float)k * sh + TD4_CUT_SILL : P + 0.02f;
        const float y1 = (k + 1 < p->storeys ? P + (float)(k + 1) * sh - STACK_SLAB_C : p->top - STACK_SLAB_C) - TD4_CUT_HEAD;
        const float zf0 = home_butt_front(&b[0], y0) + TD4_CUT_EDGE, zf1 = home_butt_front(&b[0], y1) + TD4_CUT_EDGE;
        if (y1 - y0 < 1.0f || zb - zf1 < 0.5f) continue;
        c[n].y0 = y0; c[n].y1 = y1; c[n].zb = zb; c[n].zf0 = zf0; c[n].zf1 = zf1; c[n].breeze = k > 0;
        n++;
    }
    return n;
}
int home_td_deck(const HGraph *g, int u, int k, float *x0, float *x1) {
    const HVol *p = td_stack(g, u);
    if (!p) return 0;
    *x0 = p->x0; *x1 = p->x1;
    HTdButt b[2];
    const int n = home_td_butts(g, u, b);
    const float pc = 0.5f * (p->x0 + p->x1);
    (void)k;   /* (the buttresses plumb: every deck's span the same) */
    for (int i = 0; i < n; ++i) {
        if (0.5f * (b[i].x0 + b[i].x1) < pc) *x0 = fmaxf(*x0, b[i].x1);
        else *x1 = fminf(*x1, b[i].x0);
    }
    return n > 0;
}
int home_stack_cols(const HGraph *g, const HVol *p, float *x) { return home_stack_cols_at(g, p, 0, x); }
int home_stack_cols_at(const HGraph *g, const HVol *p, int k, float *x) {
    const HDoor *d = p->unit < g->nunit && g->unit[p->unit].door >= 0 ? &g->door[g->unit[p->unit].door] : NULL;
    const int dsg = g->style == HS_TRIPLEDECKER && p->unit < g->nunit ? home_unit_design(g, p->unit) : 0;
    float a, b;
    if ((dsg == 4 || dsg == 6) && home_td_deck(g, p->unit, dsg == 4 ? 1 : 0, &a, &b)) {
        /* HM10b2b: 4's piers one line up the decks, the middle of the first upper deck's span (none at the ground where the
         * stair comes up); 6's free corner's post and one in the middle of the ground deck's span, each line up the decks */
        if (dsg == 4) {
            const float mid = 0.5f * (a + b), sw = d ? 0.5f * fminf(1.6f, d->width + 0.5f) + 0.1f + STACK_PIER : 0.0f;
            if (k == 0 && d && fabsf(mid - d->x) < sw) return 0;
            x[0] = mid;
            return 1;
        }
        const int free0 = a <= p->x0 + 0.01f;   /* (the free corner at x0: the tower at x1) */
        if (free0) { x[0] = p->x0 + STACK_COL_IN; x[1] = 0.5f * (a + b); }
        else { x[0] = 0.5f * (a + b); x[1] = p->x1 - STACK_COL_IN; }
        return 2;
    }
    (void)k;
    int n = 0;
    x[n++] = p->x0 + STACK_COL_IN;
    if (p->x1 - p->x0 > 3.4f) {
        const float mid = 0.5f * (p->x0 + p->x1), sw = d ? 0.5f * fminf(1.6f, d->width + 0.5f) + 0.3f : 0.0f;
        if (!d || fabsf(mid - d->x) > sw) x[n++] = mid;
    }
    x[n++] = p->x1 - STACK_COL_IN;
    return n;
}
static void stack_porch(Ctx *C, int u, int pi, const HVol *m, const HVol *p, const HDoor *d) {
    const HGraph *g = C->g;
    const double P = g->plinth, sh = g->storeyH, dyu = C->dy ? C->dy[u] : 0.0;
    /* (HM5n3b2: rebuilt in concrete, its decks' slabs cast, square piers for its columns; HM10b2a: the drum's design's in
     * steel, its decks' slabs thinner, cast in the walls' concrete, on slim steel posts) */
    const int conc = home_stack_concrete(g, u), steel = home_stack_steel(g, u), cast = conc || steel;
    /* (HM10b2b: the cornice slab's (design 5): the decks kept, the posts panelled concrete piers, hs_td5_pier) */
    const int td5 = g->style == HS_TRIPLEDECKER && home_unit_design(g, u) == 5;
    const double slab = conc ? STACK_SLAB_C : steel ? STACK_SLAB_S : STACK_SLAB;
    /* (HM10b2b: the buttressed (4, 6): each deck from buttress face to face at its floor, run 0.2 m into each one) */
    const int td6 = g->style == HS_TRIPLEDECKER && home_unit_design(g, u) == 6;
    double xa[4], xb[4];
    for (int k = 0; k < p->storeys && k < 4; ++k) {
        float a, b;
        xa[k] = p->x0; xb[k] = p->x1;
        if (home_td_deck(g, u, k, &a, &b)) {
            if (a > p->x0 + 0.01f) xa[k] = a - 0.2;
            if (b < p->x1 - 0.01f) xb[k] = b + 0.2;
        }
    }
    add_step_box(C, u, pi, xa[0], p->z0, xb[0], m->z0, P, cast ? HST_CONCRETE : HST_TIMBER);
    for (int k = 1; k < p->storeys && k < 4; ++k) {
        const double y1 = P + k * sh;
        Solid *s = solid_new(C, u, pi, 0);
        box_planes(s, xa[k], y1 - slab, p->z0, xb[k], y1, m->z0 + EPS_S, cast ? HF_WALL : HF_TRIM, HF_STEP, cast ? HF_WALL : HF_CEILING);
        s->stepFin = cast ? HST_CONCRETE : HST_TIMBER;
        if (conc) { s->wallFin = HW_CONCRETE; s->wallCol = STACK_CONC; }
        if (steel) { s->wallFin = HW_CONCRETE; s->wallCol = (uint8_t)(C->fin[u].wallCol & 7u); }
        solid_lift(s, dyu);
    }
    /* the columns: at its free front corners (a corner on the main's side wall's line stands too: the deck's free side), and
     * one between where it runs past 3.4 m, clear of the door's stair (home_stack_cols) */
    const double z = p->z0 + STACK_COL_IN;
    float px[3];
    (void)d;
    for (int k = 0; k < p->storeys; ++k) {
        const double y0 = P + k * sh, y1 = k + 1 < p->storeys ? P + (k + 1) * sh - slab : p->eaves;
        const int n = home_stack_cols_at(g, p, k, px);   /* (HM10b2b: a buttressed stack's storey's own) */
        for (int c = 0; c < n; ++c) {
            if (C->kit) {
                GROW(C->post, C->npost, C->cappost);
                HsPost *hp = &C->post[C->npost++];
                memset(hp, 0, sizeof(*hp));
                hp->unit = (int8_t)u; hp->vol = (int8_t)pi; hp->x = px[c]; hp->z = z; hp->y0 = y0 + dyu; hp->y1 = y1 + dyu;
                hp->storey = (uint8_t)k; hp->cast = (uint8_t)(conc ? 1 : steel ? 2 : td5 ? 3 : td6 ? 4 : 0);
            }
            if (td5) hs_td5_pier(C, u, pi, px[c], z, y0, y1, k == 0);
            else if (steel) {
                /* a slim steel post, painted black (the panel's) */
                Solid *ps = solid_new(C, u, pi, 0);
                box_planes(ps, px[c] - STACK_POST_S, y0, z - STACK_POST_S, px[c] + STACK_POST_S, y1, z + STACK_POST_S, HF_TRIM, NOFACE, NOFACE);
                ps->trimCol = 2;
                solid_lift(ps, dyu);
            } else if (conc) {
                /* a cast pier (the dressing's balustrades hang off its HsPost) */
                Solid *ps = solid_new(C, u, pi, 0);
                box_planes(ps, px[c] - STACK_PIER, y0, z - STACK_PIER, px[c] + STACK_PIER, y1, z + STACK_PIER, HF_WALL, NOFACE, NOFACE);
                ps->wallFin = HW_CONCRETE; ps->wallCol = STACK_CONC;
                solid_lift(ps, dyu);
            } else if (!C->kit) add_post(C, u, pi, px[c], z, y0, y1);
        }
        /* HM10b2a: the concrete front's (the triple-decker's panel 2): each upper deck's breeze panels in a cast frame, a
         * coping over and a jamb at each end standing off the piers (the kit's blocks between: home_region.c) */
        float xa, xb;
        if (k > 0 && home_stack_breeze(g, u, &xa, &xb)) {
            const double zf0 = z - 0.1, zf1 = z + 0.1, top = y0 + TD_BREEZE_H;
            Solid *cp = solid_new(C, u, pi, 0);
            box_planes(cp, xa - 0.01, top, zf0 - 0.03, xb + 0.01, top + TD_BREEZE_CAP, zf1 + 0.03, HF_WALL, HF_COPING, HF_WALL);
            cp->wallFin = HW_CONCRETE; cp->wallCol = STACK_CONC;
            solid_lift(cp, dyu);
            for (int s = 0; s < 2; ++s) {
                Solid *jb = solid_new(C, u, pi, 0);
                const double x0 = s ? xb - TD_BREEZE_JAMB : xa - 0.01, x1 = s ? xb + 0.01 : xa + TD_BREEZE_JAMB;
                box_planes(jb, x0, y0 - 0.01, zf0, x1, top + 0.01, zf1, HF_WALL, NOFACE, NOFACE);
                jb->wallFin = HW_CONCRETE; jb->wallCol = STACK_CONC;
                solid_lift(jb, dyu);
            }
        }
    }
    /* the upper flats' doors (their windows give way: add_windows) (HM10b2b: and the ground flat's, the tower's design's) */
    const int host = C->body[m - g->vol][u];
    if (host < 0) return;
    for (int k = 0; k < p->storeys; ++k) {
        float dx, dw;
        if (!home_stack_door(g, u, k, &dx, &dw)) continue;
        const double mm[2] = { 0.0, -1.0 }, e[2] = { 1.0, 0.0 }, y0 = P + k * sh, h = fmin(2.05, sh - 0.45);
        add_opening(C, host, u, mm, e, dx - 0.5 * dw, p->z1, dw, y0, y0 + h, 0.12, HF_DOOR, opening_aux(dw, h, 1));
        C->st.doors++;
        if (C->kit) {
            GROW(C->door, C->ndoor, C->capdoor);
            HsDoor *hd = &C->door[C->ndoor++];
            memset(hd, 0, sizeof(*hd));
            hd->unit = (int8_t)u; hd->vol = (int8_t)(m - g->vol); hd->porch = 1;
            hd->x = dx; hd->z = p->z1; hd->w = dw; hd->y0 = y0 + dyu; hd->y1 = y0 + h + dyu; hd->recess = 0.12;
        }
    }
}

/* HM5n2b2: the Spanish's arcade (home_arcade; its sheet's panels 1, 5). Projecting: a tiled deck, a stucco front wall ARC_WALL
 * thick up into the lean-to's slab pierced by the round arches, side walls back to the main's wall each with an arch where the
 * depth holds one; azulejo panels on the piers' fronts between the kit's bases and caps (home_region.c). */
static void arch_floor(Ctx *C, int r) {
    if (r < 0) return;
    Solid *o = &C->s[r];
    for (int i = 0; i < o->np; ++i) if (o->pl[i].n[1] < -0.5) o->surf[i] = HF_STEP;
    o->stepFin = HST_TILE;
}
static void spanish_arcade(Ctx *C, int u, int pi, const HVol *m, const HVol *p, const HArcade *a) {
    const HGraph *g = C->g;
    const double P = g->plinth, D = ARC_WALL, dyu = C->dy ? C->dy[u] : 0.0, t = tan(p->pitch * PI_D / 180.0);
    Solid *dk = solid_new(C, u, pi, 0);
    box_planes(dk, p->x0, 0.0, p->z0, p->x1, P, m->z0, HF_WALL, HF_STEP, NOFACE);
    dk->stepFin = HST_TILE;
    solid_lift(dk, dyu);
    /* (the walls' tops 5 cm into the lean-to's slab, under its covering: y <= eaves + 0.05 + t (z - z0)) */
    int fw;
    {
        Solid *s = solid_new(C, u, pi, 0);
        box_planes(s, p->x0, P - 0.02, p->z0, p->x1, p->top + 1.0, p->z0 + D, HF_WALL, NOFACE, NOFACE);
        plane_at(s, 0, 1, -t, 0, p->eaves + 0.05, p->z0, NOFACE);
        for (int i = 0; i < s->np; ++i) s->noWin[i] = 1;
        solid_lift(s, dyu);
        fw = (int)(s - C->s);
    }
    const double L = m->z0 - (p->z0 + D);
    for (int side = 0; side < 2 && L > 0.3; ++side) {
        const double x0 = side ? p->x1 - D : p->x0;
        Solid *s = solid_new(C, u, pi, 0);
        box_planes(s, x0, P - 0.02, p->z0 + D - 0.01, x0 + D, p->top + 1.0, m->z0, HF_WALL, NOFACE, NOFACE);
        plane_at(s, 0, 1, -t, 0, p->eaves + 0.05, p->z0, NOFACE);
        for (int i = 0; i < s->np; ++i) s->noWin[i] = 1;
        solid_lift(s, dyu);
        const int sw = (int)(s - C->s);
        if (L < 1.4) continue;
        const double ws = fmin(a->w, L - 0.5), zc = p->z0 + D + 0.5 * L;
        const double rise = fmin(0.5 * ws, p->eaves + t * (zc - 0.5 * ws - p->z0) - 0.35 - P - a->spring);
        if (rise < 0.0) continue;
        const double mm[2] = { side ? 1.0 : -1.0, 0.0 }, e[2] = { 0.0, side ? 1.0 : -1.0 };
        arch_floor(C, add_opening_arch(C, sw, u, mm, e, side ? p->x1 : p->x0, side ? zc - 0.5 * ws : zc + 0.5 * ws, ws, P, P + a->spring, D + 0.1,
                                       NOFACE, 0, rise, 0));
    }
    for (int k = 0; k < a->n; ++k)
        arch_floor(C, add_opening_arch(C, fw, u, FRONT_N, FRONT_A, a->x0 + a->pier + k * (a->w + a->pier), p->z0, a->w, P, P + a->spring, D + 0.1,
                                       NOFACE, 0, a->rise, 0));
    for (int j = 0; j <= a->n; ++j) {
        const double xm = home_pier_mid(a, j), hw = 0.5 * a->pier - 0.07;
        tile_panel(C, u, pi, 0.0, -1.0, -p->z0, xm - hw, xm + hw, P + 0.4, P + a->spring - 0.4);
    }
}
/* ...a loggia: carved behind the main's front wall between its end piers, back to the door's wall, the arches through the wall
 * into it, the piers' panels; a window beside the door in its back wall where there is room */
static void spanish_loggia(Ctx *C, int u, const HVol *m, const HVol *p, int host, const HArcade *a, const HDoor *d) {
    const HGraph *g = C->g;
    const double P = g->plinth, D = ARC_WALL, dyu = C->dy ? C->dy[u] : 0.0;
    add_carve(C, host, u, p->x0 + a->pier, m->z0 + D - 0.01, p->x1 - a->pier, p->z1, P, p->eaves, HST_TILE);
    for (int k = 0; k < a->n; ++k)
        arch_floor(C, add_opening_arch(C, host, u, FRONT_N, FRONT_A, a->x0 + a->pier + k * (a->w + a->pier), m->z0, a->w, P, P + a->spring, D + 0.05,
                                       NOFACE, 0, a->rise, 0));
    for (int j = 0; j <= a->n; ++j) {
        const double xm = home_pier_mid(a, j), hw = 0.5 * a->pier - 0.07;
        tile_panel(C, u, (int)(m - g->vol), 0.0, -1.0, -m->z0, xm - hw, xm + hw, P + 0.4, P + a->spring - 0.4);
    }
    const double l0 = p->x0 + a->pier + 0.3, l1 = d->x - 0.5 * d->width - 0.4, r0 = d->x + 0.5 * d->width + 0.4, r1 = p->x1 - a->pier - 0.3;
    const int right = r1 - r0 > l1 - l0;
    const double room = right ? r1 - r0 : l1 - l0;
    const double head = fmin(P + home_win_head(g), p->eaves - 0.3), sill = P + 0.9;
    if (room < 1.0 || head - sill < 0.8) return;
    const double ww = fmin(1.2, room - 0.1), x0 = (right ? r0 : l0) + 0.5 * (room - ww);
    const uint32_t aux = opening_aux(ww, head - sill, HG_CASEMENT) | (C->kit ? HOUSE_AUX_FRAMED : 0u);
    const int r = add_opening(C, host, u, FRONT_N, FRONT_A, x0, p->z1, ww, sill, head, 0.1, HF_GLASS, aux);
    if (r >= 0 && C->kit) {
        GROW(C->win, C->nwin, C->capwin);
        HsWin *w = &C->win[C->nwin++];
        memset(w, 0, sizeof(*w));
        w->unit = (int8_t)u; w->vol = (int8_t)(m - g->vol); w->storey = 0; w->host = host; w->balc = -1;
        w->m[0] = 0.0; w->m[1] = -1.0; w->e[0] = 1.0; w->e[1] = 0.0; w->at = -p->z1;
        w->a0 = x0; w->w = ww; w->s0 = p->x0 + a->pier; w->s1 = p->x1 - a->pier;
        w->y0 = sill + dyu; w->y1 = head + dyu; w->depth = 0.1; w->floorY = P + dyu;
    }
    if (r >= 0) C->st.windows++;
}
/* ...the risers of steps (add_steps' and their stoop's or deck's front at zf) faced in azulejo */
static void spanish_risers(Ctx *C, int u, int vi, double x0, double x1, double zf, double P) {
    double h;
    const int nr = home_step_risers(C->g, u, P, &h);   /* (as add_steps') */
    if (!nr) return;
    double tread = 0.28;
    if (nr > 1 && zf - 0.1 < tread * (nr - 1)) tread = fmax(STEP_TREAD_MIN, (zf - 0.1) / (nr - 1));   /* (as add_steps') */
    for (int i = 0; i < nr; ++i) {
        if (i > 0 && zf - (i - 1) * tread < 0.05) break;
        const double za = i > 0 ? fmax(0.02, zf - i * tread) : zf;
        Solid *s = solid_new(C, u, vi, 0);
        s->wallFin = HW_TILE; s->wallCol = spanish_tile(C, u);
        box_planes(s, x0 + 0.01, P - (i + 1) * h + 0.01, za - 0.012, x1 - 0.01, P - i * h - 0.012, za + 0.01, NOFACE, NOFACE, NOFACE);
        s->surf[2] = HF_WALL;   /* (its front: box_planes' third plane, z0) */
        for (int k = 0; k < s->np; ++k) s->noWin[k] = 1;
        solid_lift(s, C->dy ? C->dy[u] : 0.0);
    }
}

/* (snag 2026-12-01) the steps down from an open porch's, a lean-to's or a veranda's deck: as wide as the stoop's (the door's
 * plus 0.5 m, 1.6 at most), on the door; where the yard before the deck can't hold them at 0.24 m treads, notched back into the
 * deck's front (0.7 m of deck kept behind) and slid along to keep within it: returns the notch's depth (0: none), its x0..x1 */
double home_deck_steps(const HGraph *g, int u, const HVol *p, double *x0, double *x1) {
    const HDoor *d = g->unit[u].door >= 0 ? &g->door[g->unit[u].door] : NULL;
    /* (add_front's width: a colonial portico's as wide as its doorway and a little more) */
    const double sw = !d ? 1.2 : g->style == HS_BUILDERCOLONIAL && p->kind == HP_OPEN ? fmin(p->x1 - p->x0 - 0.3, home_door_span(d) + 0.4)
                                                                                       : fmin(1.6, d->width + 0.5);
    const double dx = d ? d->x : 0.5 * (p->x0 + p->x1), P = g->plinth;
    double s = 0.0;
    if (dx - 0.5 * sw < p->x0 + 0.06) s = p->x0 + 0.06 - (dx - 0.5 * sw);
    else if (dx + 0.5 * sw > p->x1 - 0.06) s = p->x1 - 0.06 - (dx + 0.5 * sw);
    const int nrs = home_step_risers(g, u, P, NULL);
    const HVol *jt = home_jut(g, u);   /* (HM10b3a: a portico on design 3's jut, its deck to the jut's front) */
    const double back = jt && fabs(p->z1 - jt->z0) < 0.05 ? p->z1 : p->parent >= 0 ? g->vol[p->parent].z0 : p->z1;
    double notch = nrs > 1 ? fmin(0.24 * (nrs - 1) - (p->z0 - 0.1), back - p->z0 - 0.7) : 0.0;
    if (notch < 0.05 || sw > p->x1 - p->x0 - 0.12) { notch = 0.0; s = 0.0; }
    *x0 = dx + s - 0.5 * sw; *x1 = dx + s + 0.5 * sw;
    return notch;
}
static void add_front(Ctx *C, int u) {
    const HGraph *g = C->g;
    const HUnit *un = &g->unit[u];
    if (un->door < 0) return;
    const HDoor *d = &g->door[un->door];
    /* HM10b3b2: the arch's door, landing and steps are its frame's (home_shell_ins.c add_col5) */
    HColArch A5;
    if (home_col_arch_u(g, u, &A5)) return;
    /* (HM10b3b3: the pylons' door: onto the porch's terrace, up its steps at the tower (home_shell_ins.c add_col6), no stoop) */
    HColPylon P6;
    const int c6 = home_col_pylon_u(g, u, &P6);
    const int mi = d->vol;
    const HVol *m = &g->vol[mi];
    const HFinish *fin = &C->fin[u];
    const double P = g->plinth;
    const int host = C->body[mi][u];
    const int street = home_style_street(g->style);
    /* the porch */
    int pi = -1;
    for (int i = 0; i < g->nvol; ++i)
        if (g->vol[i].role == HV_PORCH && g->vol[i].unit == u) pi = i;
    const HVol *p = pi >= 0 ? &g->vol[pi] : NULL;
    const int kind = p ? p->kind : HP_CANOPY;
    double zf = m->z0;   /* where the steps start down */
    double stoopTread = 0.0;   /* a bare stoop's (home_stoop), else add_steps' own */
    double stx = 0.0;          /* (snag 2026-12-01: a porch deck's steps slid along to stay within it, off the door's middle) */
    /* (HM5n2b1: a colonial portico's steps as wide as its doorway and a little more, between its columns) */
    /* (HM5n2b2: a Spanish arcade's as wide as the arch its door is behind) */
    HArcade arc;
    const int sarc = p && home_arcade(g, p, &arc);
    const double sw = sarc ? fmax(1.2, arc.w - 0.1) :
                      g->style == HS_BUILDERCOLONIAL && kind == HP_OPEN && p ? fmin(p->x1 - p->x0 - 0.3, home_door_span(d) + 0.4) : fmin(1.6, d->width + 0.5);
    /* a front on the street line, or a five-foot way or pilotis: no stoop or steps out over the pavement or the yard;
     * a step up at the door inside its reveal at most (HM5e1) */
    const int stoop = !street && kind != HP_ARCADE && kind != HP_PILOTIS;
    if (sarc && kind == HP_VERANDA) { spanish_arcade(C, u, pi, m, p, &arc); zf = p->z0; }   /* HM5n2b2 */
    else if (p && home_craft_porch(g, p)) { craft_porch(C, u, pi, m, p); zf = p->z0; }
    else if (p && home_porch_stack(p)) { stack_porch(C, u, pi, p->parent >= 0 ? &g->vol[p->parent] : m, p, d); zf = p->z0; }   /* HM5n2c (HM10b2b: the door may be in the tower) */
    else if (p && (kind == HP_OPEN || kind == HP_LEAN || kind == HP_VERANDA)) {
        /* the porch's floor, its posts */
        const int deckFin = fin->step == HST_TIMBER || kind == HP_VERANDA ? HST_TIMBER : fin->step;
        /* (snag 2026-12-01: where the yard before the deck can't hold the steps at 0.24 m treads, the steps notched back into
         * the deck's front, every riser kept: a bungalow's veranda kept on South Asia's shallow yards came within 0.4 m of the
         * street and its first riser stood two risers tall) */
        double sx0, sx1;
        const double notch = home_deck_steps(g, u, p, &sx0, &sx1);
        stx = 0.5 * (sx0 + sx1) - d->x;
        if (notch > 0.0) {
            add_step_box(C, u, pi, p->x0, p->z0, sx0, m->z0, P, deckFin);
            add_step_box(C, u, pi, sx1, p->z0, p->x1, m->z0, P, deckFin);
            add_step_box(C, u, pi, sx0, p->z0 + notch, sx1, m->z0, P, deckFin);
        } else
        add_step_box(C, u, pi, p->x0, p->z0, p->x1, m->z0, P, deckFin);   /* to the wall: its back face and the wall's meet and go */
        zf = p->z0 + notch;
        const double y0 = P > 0.02 ? P : 0.0, y1 = p->eaves;
        /* (HM5b2b: the bungalow's and the walled compound's round columns stand their plinths on the deck) */
        /* (HM5n2b1: the colonial portico's round columns, paired where it is wide enough, to its entablature) */
        const int portico = g->style == HS_BUILDERCOLONIAL && kind == HP_OPEN;
        const double inset = home_round_posts(g->style) || portico ? 0.27 : 0.1;
        const int paired = portico && p->x1 - p->x0 >= home_door_span(d) + PORTICO_PAIR - 0.02f;
        const int nposts = kind == HP_VERANDA ? (int)fmax(2.0, ceil((p->x1 - p->x0) / 2.4) + 1.0) : paired ? 4 : 2;
        const double ytop = portico ? home_portico_foot(p) : y1;
        for (int k = 0; k < nposts; ++k) {
            double x = p->x0 + inset + (p->x1 - p->x0 - 2.0 * inset) * k / (nposts - 1);
            if (paired) x = k < 2 ? p->x0 + inset + PORTICO_COLS * k : p->x1 - inset - PORTICO_COLS * (3 - k);
            if (notch > 0.0 && x > sx0 - 0.15 && x < sx1 + 0.15) continue;   /* (none over the notch) */
            if (C->kit) {   /* the kit's posts (turned, a craftsman's column, square) */
                const double dyu = C->dy ? C->dy[u] : 0.0;
                GROW(C->post, C->npost, C->cappost);
                HsPost *hp = &C->post[C->npost++];
                hp->unit = (int8_t)u; hp->vol = (int8_t)pi; hp->storey = 0; hp->cast = 0; hp->x = x; hp->z = p->z0 + inset; hp->y0 = y0 + dyu; hp->y1 = ytop + dyu;
            } else add_post(C, u, pi, x, p->z0 + inset, y0, y1);   /* (no entablature without the kit: to the pediment) */
        }
    } else if (kind == HP_ENCLOSED && p) {
        zf = p->z0;
        /* its own door, in its front */
        const int ph = C->body[pi][u];
        if (ph >= 0) {
            const double mm[2] = { 0.0, -1.0 }, e[2] = { 1.0, 0.0 };
            const double dx = fmax(p->x0 + 0.15, fmin(p->x1 - 0.15 - d->width, d->x - 0.5 * d->width));
            add_opening(C, ph, u, mm, e, dx, p->z0, d->width, P, P + d->height, 0.06, HF_DOOR,
                        opening_aux(d->width, d->height, 1));
            if (C->kit) {
                const double dyu = C->dy ? C->dy[u] : 0.0;
                GROW(C->door, C->ndoor, C->capdoor);
                HsDoor *hd = &C->door[C->ndoor++];
                memset(hd, 0, sizeof(*hd));
                hd->unit = (int8_t)u; hd->vol = (int8_t)pi; hd->porch = 1;
                hd->x = dx + 0.5 * d->width; hd->z = p->z0; hd->w = d->width; hd->y0 = P + dyu; hd->y1 = P + d->height + dyu; hd->recess = 0.06;
            }
        }
    } else if (P > 0.05 && stoop && !c6) {
        /* a stoop at the door (home_stoop: its landing and treads, every riser kept; HM5d2: a tenement's landing over the
         * area, its steps down to the railings) */
        float df, tr;
        int nr;
        home_stoop(g, u, m->z0, &df, &tr, &nr);
        const double depth = df;
        stoopTread = tr;
        add_step_box(C, u, mi, d->x - 0.5 * sw, m->z0 - depth, d->x + 0.5 * sw, m->z0, P, fin->step);
        zf = m->z0 - depth;
    }
    if (stoop && !c6 && !(p && home_craft_porch(g, p))) add_steps(C, u, mi, d->x + stx - 0.5 * sw, d->x + stx + 0.5 * sw, zf, P, fin->step, stoopTread);
    if (stoop && g->style == HS_SPANISH && (!p || kind != HP_VERANDA || sarc)) spanish_risers(C, u, mi, d->x - 0.5 * sw, d->x + 0.5 * sw, zf, P);   /* HM5n2b2 */
    if (sarc && kind == HP_RECESSED && host >= 0) spanish_loggia(C, u, m, p, host, &arc, d);   /* HM5n2b2 */
    /* a recessed porch: carved out of the front, the door at its back; a street-line front's reveal from the pavement,
     * a five-foot way at the ground floor's level behind its piers (HM5e1) */
    if (p && (kind == HP_RECESSED || kind == HP_ARCADE) && host >= 0 && !sarc) {
        const double mm[2] = { 0.0, -1.0 }, e[2] = { 1.0, 0.0 };
        const double rise = 0.01 * p->arch;
        const double y0 = street && kind == HP_RECESSED ? 0.0 : P;
        const double y1 = rise > 0.0 ? p->eaves - rise : p->eaves;
        const int r = add_opening_arch(C, host, u, mm, e, p->x0, m->z0, p->x1 - p->x0, y0, y1, p->z1 - m->z0, HF_WALL, 0, rise,
                                       rise > 0.0 ? home_arch_kind(g) : 0);
        if (r >= 0) {
            Solid *s = &C->s[r];
            /* its ceiling and floor (not reveals); an arch's soffit is its wall's */
            for (int i = 0; i < s->np; ++i) {
                if (s->pl[i].n[1] > 0.5 && rise <= 0.0) s->surf[i] = HF_CEILING;
                else if (s->pl[i].n[1] < -0.5) s->surf[i] = HF_STEP;
                else if (s->surf[i] == HF_REVEAL) s->surf[i] = HF_WALL;
            }
            s->stepFin = street || kind == HP_ARCADE || rise > 0.0 ? fin->step : HST_TILE;
        }
    }
    if (p && kind == HP_ARCADE && host >= 0) add_arcade_through(C, u, m, p, host, fin->step);
    if (p && kind == HP_PILOTIS && host >= 0) add_pilotis(C, u, m, p, host, fin->step);
    /* the door itself: its leaves a pattern of their own under an arch or in China's red gate (HM5e1) */
    if (host >= 0) {
        const double mm[2] = { 0.0, -1.0 }, e[2] = { 1.0, 0.0 };
        const double rise = 0.01 * d->arch;
        const int plank = d->arch || g->style == HS_CHINA || home_hanok(g);
        add_opening_arch(C, host, u, mm, e, d->x - 0.5 * d->width, d->z, d->width, P, P + d->height, 0.12, HF_DOOR,
                         opening_aux(d->width, d->height + rise, plank ? 4 : (int)(hash_combine(un->seed, 0xD00Bu) & 3u)), rise,
                         rise > 0.0 ? home_arch_kind(g) : 0);
        C->st.doors++;
        if (C->kit) {
            const double dyu = C->dy ? C->dy[u] : 0.0;
            GROW(C->door, C->ndoor, C->capdoor);
            HsDoor *hd = &C->door[C->ndoor++];
            memset(hd, 0, sizeof(*hd));
            hd->unit = (int8_t)u; hd->vol = (int8_t)mi; hd->porch = 0; hd->arch = (uint8_t)(plank != 0);
            hd->pointed = (uint8_t)(rise > 0.0 && home_pointed(g));
            hd->x = d->x; hd->z = d->z; hd->w = d->width; hd->y0 = P + dyu; hd->y1 = P + d->height + dyu; hd->recess = 0.12;
            hd->lights = d->lights;
        }
        /* HM5n2b1: the colonial's doorway (its sheet's panel 1): a sidelight each side (the kit's frame in each), a transom light
         * over the door and both (its bars the shader's) */
        if (d->lights) {
            const double lw = DOOR_LIGHT_W, h = d->height, span = home_door_span(d);
            for (int s = 0; s < 2; ++s) {
                const double x0 = s ? d->x + 0.5 * d->width + DOOR_LIGHT_GAP : d->x - 0.5 * d->width - DOOR_LIGHT_GAP - lw;
                add_opening(C, host, u, mm, e, x0, d->z, lw, P, P + h, 0.12, HF_GLASS, opening_aux(lw, h, HG_PLAIN) | (C->kit ? HOUSE_AUX_FRAMED : 0u));
            }
            add_opening(C, host, u, mm, e, d->x - 0.5 * span, d->z, span, P + h + 0.06, P + h + 0.06 + DOOR_TRANSOM, 0.12, HF_GLASS,
                        opening_aux(span, DOOR_TRANSOM, HG_GRID));
        }
    }
    /* a shop front (HM5e1): a roller-shuttered opening in the ground storey, at the back of a five-foot way or in the front */
    if (un->shopX1 > un->shopX0 && host >= 0) {
        const double mm[2] = { 0.0, -1.0 }, e[2] = { 1.0, 0.0 };
        const double z = p && kind == HP_ARCADE ? p->z1 : m->z0;
        const double top = p && kind == HP_ARCADE ? p->eaves - 0.25 : P + fmin(2.7, g->storeyH - 0.45);
        const double w = un->shopX1 - un->shopX0, h = top - P;
        /* HM6c1: the RCC's and the self-built's lock-ups (a third: a store, a workshop shut, a car), their shutters always down */
        const int lockup = (g->style == HS_RCC || g->style == HS_SELFBUILT) && hash_float(hash_combine(g->unit[u].seed, 0x10C7u)) < 0.33f;
        const uint32_t hours = lockup ? HOUSE_SHOP_VACANT : (uint32_t)home_shop_hours(g->unit[u].seed);
        if (h > 1.9) add_opening(C, host, u, mm, e, un->shopX0, z, w, P, top, 0.22, HF_GARAGE, opening_aux(w, h, 1) | hours << HOUSE_AUX_HOURS);
    }
}

/* HM7b3: a row of lock-ups (home_lockup.c): its walls a solid for each run of bays at one level (homes.c's row_bases sets
 * each bay at the lowest ground along its door, so every door meets its court; a row on a slope steps, as real ones do),
 * one finish, no seams between the bays of a run; its roof a slab falling to the back (felt over a fascia board, a sheet,
 * a concrete slab) over each run; a door in each bay between piers: up-and-over steel (the user's ribbed or panelled art
 * in the court's colour, worn as the row is: HOUSE_AUX_LOCKUP) or a shutter, shut. Far, each run's box under its slope. */
#define LOCKUP_PIER 0.22   /* each side of a door */
static void shell_lockup(Ctx *C) {
    const HGraph *g = C->g;
    const HLockup *k = &g->lk;
    const HVol *v = &g->vol[0];
    const double zf = v->z0, zb = v->z1, D = zb - zf;
    const double Yf = k->top, Yb = k->top - k->fall, sl = (Yb - Yf) / D;
    const int far = C->lod == HSH_FAR;
    const int deck = k->roof == HRM_FELT || k->roof == HRM_SLAB;
    const double th = k->roof == HRM_SLAB ? 0.15 : 0.12, ovF = k->roof == HRM_FELT ? 0.12 : 0.2, ovS = 0.06, ovB = 0.1;
    const int edge = k->roof == HRM_SLAB ? HF_WALL : HF_FASCIA;
    int host[HG_MAX_UNITS];
    for (int a = 0; a < g->nunit;) {
        const double dy = C->dy ? C->dy[a] : 0.0;
        int b = a + 1;
        while (b < g->nunit && (C->dy ? C->dy[b] : 0.0) == dy) b++;
        const double x0 = a == 0 ? v->x0 : g->unit[a].x0, x1 = b == g->nunit ? v->x1 : g->unit[b - 1].x1;
        const double sa = a == 0 ? ovS : 0.0, sb = b == g->nunit ? ovS : 0.0;   /* (the roof past the row's ends only) */
        for (int u = a; u < b; ++u) host[u] = (int)C->ns;
        Solid *w = solid_new(C, a, -1, 0);
        plane_at(w, -1, 0, 0, x0, 0, 0, HF_WALL); plane_at(w, 1, 0, 0, x1, 0, 0, HF_WALL);
        plane_at(w, 0, 0, -1, 0, 0, zf, HF_WALL); plane_at(w, 0, 0, 1, 0, 0, zb, HF_WALL);
        plane_at(w, 0, -1, 0, 0, 0, 0, NOFACE);
        plane_at(w, 0, 1, -sl, 0, far ? Yf + 0.12 : Yf, zf, far ? HF_ROOF : NOFACE);   /* (its top under the roof; far, the roof) */
        for (int i = 0; i < w->np; ++i) w->noWin[i] = 1;
        solid_lift(w, dy);
        if (!far) {
            /* the roof: a slab along the slope over the walls, its front past them; felt and slab decks flat-shaded */
            Solid *r = solid_new(C, a, -1, 0);
            if (k->roof == HRM_SLAB) { r->wallFin = HW_CONCRETE; r->wallCol = 1; }
            plane_at(r, 0, 1, -sl, 0, Yf + th, zf, deck ? HF_FLAT : HF_ROOF);
            plane_at(r, 0, -1, sl, 0, Yf, zf, HF_SOFFIT);
            plane_at(r, 0, 0, -1, 0, 0, zf - ovF, edge);
            plane_at(r, 0, 0, 1, 0, 0, zb + ovB, edge);
            plane_at(r, -1, 0, 0, x0 - sa, 0, 0, edge);
            plane_at(r, 1, 0, 0, x1 + sb, 0, 0, edge);
            for (int i = 0; i < r->np; ++i) r->noWin[i] = 1;
            solid_lift(r, dy);
        }
        a = b;
    }
    if (C->lod != HSH_NEAR) return;
    /* the doors, a bay each (cut once the solids know their bounds, as the houses' windows are), from its run's floor */
    {
        SPoly f, tmp;
        for (int i = 0; i < C->ns; ++i) solid_bounds(&C->s[i], &f, &tmp);
    }
    const double h = fmin(2.1, Yf - 0.3);
    for (int u = 0; u < g->nunit; ++u) {
        const HUnit *un = &g->unit[u];
        const double gw = un->x1 - un->x0 - 2.0 * LOCKUP_PIER;
        if (gw < 1.8) continue;
        uint32_t aux;
        if (k->door == HLK_SHUTTER) aux = opening_aux(gw, h, 1) | HOUSE_SHOP_VACANT << HOUSE_AUX_HOURS;
        else aux = opening_aux(gw, h, HGD_PATTERN + (k->door == HLK_PANEL ? HGD_PANEL : k->door == HLK_TIMBER ? HGD_TIMBER : HGD_RIBBED)) | HOUSE_AUX_LOCKUP;
        add_opening(C, host[u], u, FRONT_N, FRONT_A, un->x0 + LOCKUP_PIER, zf, gw, 0.0, h, 0.12, HF_GARAGE, aux);   /* (add_opening lifts it by its unit's dy) */
        C->st.doors++;
    }
}

int home_garage_door(const HGraph *g, int vi, double *x0, double *w, double *h) {
    const HVol *v = &g->vol[vi];
    const double W = v->x1 - v->x0;
    double gw = fmin(W - 0.5, W > 4.8 ? 4.8 : 2.5), gh = fmin(2.1, v->eaves - 0.3);
    /* HM5n2b1: the colonial's sectional doors, the kit's (its sheet's panel 1: a double on the double garage) */
    /* (HM10b3a: a double garage's double door, its piers 0.2 m at least: a 5.4 m garage had the single; a 3.0 m one none) */
    if (g->style == HS_BUILDERCOLONIAL) { gw = W - 0.4 >= GARAGE_W2 ? GARAGE_W2 : W - 0.4 >= GARAGE_W1 ? GARAGE_W1 : 0.0; gh = fmin(GARAGE_H, v->eaves - 0.35); }
    if (gw < 1.8) return 0;
    *x0 = 0.5 * (v->x0 + v->x1) - 0.5 * gw; *w = gw; *h = gh;
    return 1;
}
static void add_garage_door(Ctx *C, int vi) {
    const HGraph *g = C->g;
    const HVol *w = &g->vol[vi];
    const int u = w->unit < g->nunit ? w->unit : 0;
    const int host = C->body[vi][u];
    double x0, gw, h;
    if (host < 0 || !home_garage_door(g, vi, &x0, &gw, &h)) return;
    const double mm[2] = { 0.0, -1.0 }, e[2] = { 1.0, 0.0 };
    /* HM5n2b1: its door the user's art (house_surf.h HGD_*), by the style's taste: the colonial's raised panels mostly, the
     * craftsman's boards, steel ribs elsewhere most */
    const float r = hash_float(hash_combine(g->unit[u].seed, 0x6A2Du));
    int kind;
    switch (g->style) {
    case HS_BUILDERCOLONIAL: kind = r < 0.65f ? HGD_PANEL : r < 0.85f ? HGD_RIBBED : HGD_TIMBER; break;
    case HS_CRAFTSMAN:       kind = r < 0.55f ? HGD_TIMBER : HGD_PANEL; break;
    case HS_MIDCENTURY:      kind = r < 0.5f ? HGD_RIBBED : r < 0.8f ? HGD_PANEL : HGD_TIMBER; break;
    default:                 kind = r < 0.55f ? HGD_RIBBED : r < 0.85f ? HGD_PANEL : HGD_TIMBER; break;
    }
    /* HM6c1: South and South-East Asia's, Latin America's, the Middle East's and Africa's garages are roller shutters (the
     * shops', always down: their sheets') */
    const int reg = home_style_region(g->style);
    if (reg == PLAN_REGION_SAS || reg == PLAN_REGION_SEA || reg == PLAN_REGION_LAT || reg == PLAN_REGION_MENA || reg == PLAN_REGION_SSA) {
        add_opening(C, host, u, mm, e, x0, w->z0, gw, w->y0, w->y0 + h, 0.15, HF_GARAGE, opening_aux(gw, h, 1) | HOUSE_SHOP_VACANT << HOUSE_AUX_HOURS);
        return;
    }
    /* (HM10b3a: from the garage's floor, the lowest ground at its door in the city: src/city/homes.c row_bases) */
    add_opening(C, host, u, mm, e, x0, w->z0, gw, w->y0, w->y0 + h, 0.15, HF_GARAGE, opening_aux(gw, h, HGD_PATTERN + kind));
}

/* ---------------------------------------------------------------------------
 * The driver
 * ------------------------------------------------------------------------- */

float home_top(const HGraph *g) {
    float top = 0.0f;
    for (int i = 0; i < g->nvol; ++i) top = fmaxf(top, g->vol[i].top);
    for (int i = 0; i < g->nchim; ++i) top = fmaxf(top, g->chim[i].top);
    for (int i = 0; i < g->nins; ++i) {   /* HM5c2c2: a storey begun on the roof, a room on it */
        float y0, y1;
        if (!home_insert_roof(g->ins[i].kind)) continue;
        home_insert_span(g, &g->ins[i], &y0, &y1);
        top = fmaxf(top, y1);
    }
    return top;
}

/* (HM11) hs_inside's grid over the live solids (openings too: it passes those by, tag_point_clear takes them), each in
 * every cell its box meets, in index order: the scan's candidates for a point, so it finds the same solid first. Cells
 * about 2 m, at most 64 a side. */
static void grid_build(Ctx *C) {
    double lo[2] = { 1e30, 1e30 }, hi[2] = { -1e30, -1e30 };
    int any = 0;
    for (int i = 0; i < C->ns; ++i) {
        const Solid *s = &C->s[i];
        if (!s->live) continue;
        any = 1;
        lo[0] = fmin(lo[0], s->mn[0]); lo[1] = fmin(lo[1], s->mn[2]); hi[0] = fmax(hi[0], s->mx[0]); hi[1] = fmax(hi[1], s->mx[2]);
    }
    if (!any || C->ns < 24) return;   /* (a few solids: the scan is as quick) */
    C->gsz = fmax(2.0, fmax(hi[0] - lo[0], hi[1] - lo[1]) / 64.0);
    C->g0[0] = lo[0]; C->g0[1] = lo[1];
    C->gnx = (int)floor((hi[0] - lo[0]) / C->gsz) + 1;
    C->gnz = (int)floor((hi[1] - lo[1]) / C->gsz) + 1;
    const int nc = C->gnx * C->gnz;
    C->gcell = (int *)calloc((size_t)nc + 1, sizeof(int));
    if (!C->gcell) abort();
    for (int pass = 0; pass < 2; ++pass) {
        for (int i = 0; i < C->ns; ++i) {
            const Solid *s = &C->s[i];
            if (!s->live) continue;
            const int x0 = (int)floor((s->mn[0] - C->g0[0]) / C->gsz), x1 = (int)floor((s->mx[0] - C->g0[0]) / C->gsz);
            const int z0 = (int)floor((s->mn[2] - C->g0[1]) / C->gsz), z1 = (int)floor((s->mx[2] - C->g0[1]) / C->gsz);
            for (int z = z0 < 0 ? 0 : z0; z <= z1 && z < C->gnz; ++z)
                for (int x = x0 < 0 ? 0 : x0; x <= x1 && x < C->gnx; ++x) {
                    const int c = z * C->gnx + x;
                    if (pass == 0) C->gcell[c + 1]++;
                    else C->gidx[C->gcell[c]++] = i;
                }
        }
        if (pass == 0) {
            for (int c = 0; c < nc; ++c) C->gcell[c + 1] += C->gcell[c];
            C->gidx = (int *)malloc(sizeof(int) * (size_t)(C->gcell[nc] ? C->gcell[nc] : 1));
            if (!C->gidx) abort();
        }
    }
    /* (the second pass left each cell's start at the next one's: back one cell) */
    for (int c = nc; c > 0; --c) C->gcell[c] = C->gcell[c - 1];
    C->gcell[0] = 0;
    C->gns = C->ns;
}

static void shell_build(const HGraph *g, int lod, const float *dy, HShellFn fn, void *ctx, HShellStats *st, HDress *D) {
    Ctx C;
    memset(&C, 0, sizeof(C));
    C.g = g; C.lod = lod; C.dy = dy; C.fn = fn; C.ctx = ctx;
    C.kit = D != NULL && lod == HSH_NEAR;
    if (g->empty || !g->nvol) { if (st) memset(st, 0, sizeof(*st)); return; }
    for (int u = 0; u < g->nunit && u < HG_MAX_UNITS; ++u) home_finish(g, u, &C.fin[u]);
    if (C.kit)
        for (int u = 0; u < g->nunit && u < HG_MAX_UNITS; ++u) home_char_set(g, u, &C.cs[u]);
    for (int i = 0; i < HG_MAX_VOL; ++i)
        for (int u = 0; u < HG_MAX_UNITS; ++u) C.body[i][u] = -1;
    for (int u = 0; u < HG_MAX_UNITS; ++u) C.xsec[u] = -1;
    C.maxPieces = 256;
    C.pool = (SPoly *)malloc(sizeof(SPoly) * (size_t)C.maxPieces * 2);
    if (!C.pool) abort();
    C.piece = C.pool;
    C.next = C.pool + C.maxPieces;
    /* the volumes: a pair's or row's main in a slice a unit, the rest whole (HM7b3: a lock-up row's its own) */
    SPoly f, tmp;
    if (home_lockup(g)) shell_lockup(&C);
    else if (home_block(g)) {
        /* HM8a: a block of flats' (home_shell_block.c) */
        hs_shell_block(&C);
    } else {
    for (int vi = 0; vi < g->nvol; ++vi) {
        const HVol *v = &g->vol[vi];
        if (v->unit == HG_ROW_WIDE) {
            for (int u = 0; u < g->nunit; ++u) {
                const double a = fmax(v->x0, g->unit[u].x0), b = fmin(v->x1, g->unit[u].x1);
                if (b - a < 0.05) continue;
                add_volume(&C, vi, u, a, b, a > v->x0 + 0.01, b < v->x1 - 0.01);
            }
        } else add_volume(&C, vi, v->unit < g->nunit ? v->unit : 0, 0.0, -1.0, 0, 0);
    }
    for (int u = 0; u < g->nunit; ++u) add_xgable(&C, u);   /* HM5n2b1 */
    for (int u = 0; u < g->nunit; ++u) td2_plant_box(&C, u);   /* HM10b2a */
    for (int u = 0; u < g->nunit; ++u) hs_td_butts(&C, u);     /* HM10b2b: before the windows, so none is cut behind one */
    for (int i = 0; i < g->nparty; ++i) add_upstand(&C, &g->party[i]);
    for (int i = 0; i < g->nchim; ++i) add_stack(&C, &g->chim[i]);
    add_balcony_solids(&C);
    add_bounds(&C);   /* HM5e3 */
    hs_add_inserts(&C);   /* HM5c2: before the windows, so none is cut behind one */
    if (lod == HSH_NEAR) {
        for (int u = 0; u < g->nunit; ++u) add_front(&C, u);
        add_balcony_carves(&C);
        for (int i = 0; i < C.ns; ++i) solid_bounds(&C.s[i], &f, &tmp);
        const int positives = C.ns;
        for (int vi = 0; vi < g->nvol; ++vi) {
            const HVol *v = &g->vol[vi];
            if (v->role == HV_WING && v->kind == HWING_GARAGE) add_garage_door(&C, vi);
            for (int u = 0; u < g->nunit; ++u)
                if (C.body[vi][u] >= 0) add_windows(&C, vi, u);
        }
        (void)positives;
    }
    }
    for (int i = 0; i < C.ns; ++i) solid_bounds(&C.s[i], &f, &tmp);
    for (int i = 0; i < C.ns; ++i) {
        if (C.s[i].neg) C.st.openings++;
        else C.st.solids++;
    }
    if (C.kit) grid_build(&C);
    if (C.kit) hs_dress(&C, D);
    emit_all(&C);
    if (D) {   /* HM6d2: what the roofs' wear recorded, and how much of it found its slope */
        for (int i = 0; i < C.npatch; ++i) {
            if (C.patch[i].kind == HRP_NEW) D->st.patches++;
            else D->st.slips++;
            D->st.laid += C.patch[i].done;
        }
        D->st.drips += C.ndrip;
    }
    if (st) *st = C.st;
    free(C.pool);
    free(C.gcell); free(C.gidx); free(C.sw);
    free(C.s);
    free(C.win); free(C.door); free(C.post); free(C.stack); free(C.roof); free(C.drip); free(C.patch);
}

void home_shell(const HGraph *g, int lod, const float *dy, HShellFn fn, void *ctx, HShellStats *st) { shell_build(g, lod, dy, fn, ctx, st, NULL); }
void home_shell_kit(const HGraph *g, const float *dy, HShellFn fn, void *ctx, HShellStats *st, HDress *D) {
    shell_build(g, HSH_NEAR, dy, fn, ctx, st, D);
}
