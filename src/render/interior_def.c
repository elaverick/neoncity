#include "interior_def.h"
#include "json.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

const char *const INTERIOR_CHANNEL_NAMES[INTERIOR_CHANNELS] = { "lint", "albedo", "depth", "flags", "ext", "lint_after", "lint_late", "lint_cleaners" };
/* VK_FORMAT_BC6H_UFLOAT_BLOCK, BC7_UNORM_BLOCK, BC5_UNORM_BLOCK, R8_UNORM, BC7_UNORM_BLOCK */
const uint32_t INTERIOR_CHANNEL_FORMATS[INTERIOR_CHANNELS] = { 143u, 145u, 141u, 9u, 145u, 143u, 143u, 143u };

const char *const INTERIOR_SIDE_SUFFIX[INTERIOR_SIDES] = { "", ".left", ".right", ".back" };

bool interior_has_side(int kind, int side) {
    return side == INTERIOR_FRONT || (kind != INTERIOR_WHOLE && (side != INTERIOR_BACK || kind == INTERIOR_WHOLE_THROUGH || kind == INTERIOR_CORNER_TILE));
}

bool interior_is_whole(int kind) { return kind <= INTERIOR_WHOLE_EDGE; }

bool interior_has_channel(const InteriorModule *m, int c) { return m->files[c][0] != 0; }

int interior_state_channel(const InteriorModule *m, int state) {
    if (state == m->state) return INTERIOR_LINT;
    return state != INTERIOR_STATE_SCREENS && interior_has_channel(m, INTERIOR_LINT_AFTER + state) ? INTERIOR_LINT_AFTER + state : -1;
}

bool interior_catalogue_load(const char *path, char names[][64], int *kinds, int max, int *count, char *err, size_t errSize) {
    *count = 0;
    char why[256];
    Json *doc = json_load(path, why, sizeof(why));
    if (!doc) { snprintf(err, errSize, "%s", why); return false; }
    const Json *mods = json_get(doc, "modules");
    bool ok = mods && mods->type == JSON_ARRAY;
    if (!ok) snprintf(err, errSize, "%s: no \"modules\" list", path);
    for (int i = 0; ok && i < json_count(mods); ++i) {
        const Json *e = json_at(mods, i);
        const Json *name = json_get(e, "name"), *drawn = json_get(e, "drawn"), *tile = json_get(e, "tile"), *rings = json_get(e, "in_rings"), *core = json_get(e, "core");
        if (!name || name->type != JSON_STRING || !name->string[0] || strlen(name->string) >= 64) { snprintf(err, errSize, "line %d: a module must have a \"name\"", e->line); ok = false; }
        else if (drawn && drawn->type == JSON_BOOL && drawn->number == 0.0) continue;
        else if (*count >= max) { snprintf(err, errSize, "%s: more than %d modules", path, max); ok = false; }
        else {
            const bool inRings = rings && rings->type == JSON_BOOL && rings->number != 0.0, back = core && core->type == JSON_STRING && !strcmp(core->string, "back");
            if (kinds) kinds[*count] = !tile || tile->type != JSON_STRING ? (!inRings ? INTERIOR_WHOLE : back ? INTERIOR_WHOLE_EDGE : INTERIOR_WHOLE_THROUGH) : !strcmp(tile->string, "corner") ? INTERIOR_CORNER_TILE : INTERIOR_EDGE_TILE;
            snprintf(names[(*count)++], 64, "%s", name->string);
        }
    }
    json_free(doc);
    return ok;
}

/* n numbers from an array (or a member that's a number, for n = 1). */
static bool nums(const Json *obj, const char *key, float *v, int n) {
    const Json *j = json_get(obj, key);
    if (!j) return false;
    if (n == 1 && j->type == JSON_NUMBER) { v[0] = (float)j->number; return true; }
    if (j->type != JSON_ARRAY || json_count(j) != n) return false;
    for (int i = 0; i < n; ++i) {
        const Json *e = json_at(j, i);
        if (e->type != JSON_NUMBER) return false;
        v[i] = (float)e->number;
    }
    return true;
}

static bool flag(const Json *obj, const char *key, bool *v) {
    const Json *j = json_get(obj, key);
    if (!j || j->type != JSON_BOOL) return false;
    *v = j->number != 0.0;
    return true;
}

static const char *str(const Json *obj, const char *key) {
    const Json *j = json_get(obj, key);
    return j && j->type == JSON_STRING ? j->string : NULL;
}

bool interior_module_load(const char *path, InteriorModule *m, char *err, size_t errSize) {
    memset(m, 0, sizeof(*m));
    char why[256];
    Json *doc = json_load(path, why, sizeof(why));
    if (!doc) { snprintf(err, errSize, "%s", why); return false; }
    const char *bad = NULL;
    float f[4];
    const Json *views = json_get(doc, "views"), *march = json_get(doc, "march"), *grid = json_get(doc, "grid");
    const Json *means = json_get(json_get(doc, "bay_means"), "lint"), *extMeans = json_get(json_get(doc, "bay_means"), "ext"), *files = json_get(doc, "files");
    const char *type = str(doc, "type"), *kind = views ? str(views, "kind") : NULL, *name = str(doc, "module"), *state = str(doc, "light_state"), *side = str(doc, "side");
    if (!nums(doc, "version", f, 1) || (int)f[0] != INTERIOR_FORMAT_VERSION) bad = "is not format version 3 (re-bake it)";
    else if (!name || strlen(name) >= sizeof(m->name)) bad = "has no \"module\" name";
    else if (!type || (strcmp(type, "through") && strcmp(type, "core") && strcmp(type, "corner") && strcmp(type, "tile"))) bad = "has no \"type\" (through, core, corner or tile)";
    else if (!strcmp(type, "tile") && (!side || (strcmp(side, "front") && strcmp(side, "left") && strcmp(side, "right") && strcmp(side, "back")))) bad = "is a tile without its \"side\" (front, left, right or back)";
    else if (side && strcmp(side, "front") && !nums(doc, "side_at", &m->sideAt, 1)) bad = "is a tile's side without its \"side_at\"";
    else if (!state || (strncmp(state, "after", 5) && strncmp(state, "late", 4) && strcmp(state, "cleaners") && strcmp(state, "screens")))
        bad = "has no \"light_state\"";
    else if (!nums(doc, "size", m->size, 3) || !nums(doc, "ceiling", &m->ceiling, 1) || !nums(doc, "opening", m->opening, 2)) bad = "lacks its size, ceiling or opening";
    else if (!nums(doc, "bays", f, 1) || !nums(doc, "bay_width", &m->bayWidth, 1) || !nums(doc, "bake_scale", &m->bakeScale, 1)) bad = "lacks its bays or bake scale";
    else if (!views || !kind || !nums(views, "n", f + 2, 2) || !nums(views, "range", m->viewRange, 4)) bad = "lacks its view grid";
    else if (!nums(doc, "layers", &f[1], 1) || !flag(doc, "last_slot", &m->lastSlot)) bad = "lacks its layers";
    else if (!march || !grid || !files || !means || !extMeans) bad = "lacks its march, grid, files or bay means";
    else if (!nums(doc, "ext_max", &m->extMax, 1) || !(m->extMax > 0.0f)) bad = "lacks its ext_max";
    if (!bad) {
        snprintf(m->name, sizeof(m->name), "%s", name);
        const Json *plan = json_get(doc, "floor");
        const char *over = plan ? str(plan, "overhead") : NULL;
        m->plain = over && !strcmp(over, "over the line");
        m->type = !strcmp(type, "through") ? INTERIOR_THROUGH : !strcmp(type, "core") ? INTERIOR_CORE : !strcmp(type, "tile") ? INTERIOR_TILE : INTERIOR_CORNER;
        m->side = m->type != INTERIOR_TILE || !strcmp(side, "front") ? INTERIOR_FRONT : !strcmp(side, "left") ? INTERIOR_LEFT : !strcmp(side, "right") ? INTERIOR_RIGHT : INTERIOR_BACK;
        m->state = !strncmp(state, "after", 5) ? INTERIOR_STATE_AFTER_HOURS : !strncmp(state, "late", 4) ? INTERIOR_STATE_LATE_SHIFT :
                   !strcmp(state, "cleaners") ? INTERIOR_STATE_CLEANERS : INTERIOR_STATE_SCREENS;
        m->bays = (int)f[0];
        m->layers = (int)f[1];
        m->viewN[0] = (int)f[2]; m->viewN[1] = (int)f[3];
        m->viewKind = !strcmp(kind, "azel") ? 0 : !strcmp(kind, "hemioct") ? 1 : !strcmp(kind, "slope") ? 2 : -1;
        float ms[5], dim[2];
        if (!nums(march, "max_steps", &ms[0], 1) || !nums(march, "texels_a_step", &ms[1], 1) || !nums(march, "bisections", &ms[2], 1) ||
            !nums(march, "guess_weight", &ms[3], 1) || !nums(march, "off_grid_weight", &ms[4], 1)) bad = "lacks a march parameter";
        else if (!nums(grid, "origin", m->origin, 2) || !nums(grid, "texels_per_metre", &m->tpm, 1) || !nums(grid, "size", dim, 2) ||
                 !flag(grid, "wrap_x", &m->wrapX)) bad = "lacks a grid parameter";
        else {
            m->maxSteps = (int)ms[0]; m->texStep = ms[1]; m->bisections = (int)ms[2];
            m->guessWeight = ms[3]; m->offGridWeight = ms[4];
            m->dim[0] = (int)dim[0]; m->dim[1] = (int)dim[1];
        }
    }
    if (!bad) {
        if (m->viewKind < 0) bad = "has an unknown view grid";
        else if (m->viewN[0] < 2 || m->viewN[1] < 2 || m->viewN[0] * m->viewN[1] * m->layers > 2048) bad = "has a view grid out of range";
        else if (m->layers < 1 || m->layers > 4) bad = "has layers out of range (1 to 4)";
        else if (m->dim[0] < 4 || m->dim[1] < 4 || m->dim[0] > 4096 || m->dim[1] > 4096 || !(m->tpm > 0.0f)) bad = "has a texel grid out of range";
        else if (!(m->size[0] > 0.0f && m->size[1] > 0.0f && m->size[2] > 0.0f) || !(m->ceiling > 0.0f && m->ceiling <= m->size[1])) bad = "has a size out of range";
        else if (m->bays < 1 || m->bays > INTERIOR_MAX_BAYS || json_count(means) != m->bays || json_count(extMeans) != m->bays || !(m->bayWidth > 0.0f)) bad = "has bays out of range, or not a mean for each";
        else if (!(m->bakeScale > 0.0f) || m->maxSteps < 1 || m->maxSteps > 256 || !(m->texStep > 0.0f)) bad = "has a scale or march out of range";
    }
    for (int b = 0; !bad && b < m->bays; ++b) {
        const Json *e = json_at(means, b);
        bool ok = e->type == JSON_ARRAY && json_count(e) == 3;
        for (int k = 0; ok && k < 3; ++k) {
            ok = json_at(e, k)->type == JSON_NUMBER && json_at(e, k)->number >= 0.0;
            if (ok) m->bayMean[b][k] = (float)json_at(e, k)->number;
        }
        if (!ok) bad = "has a bay mean that isn't three non-negative numbers";
        const Json *x = json_at(extMeans, b);
        ok = x->type == JSON_ARRAY && json_count(x) == 4;
        for (int k = 0; ok && k < 4; ++k) {
            ok = json_at(x, k)->type == JSON_NUMBER && json_at(x, k)->number >= 0.0;
            if (ok) m->bayExt[b][k] = (float)json_at(x, k)->number;
        }
        if (!ok && !bad) bad = "has an exterior bay mean that isn't four non-negative numbers";
    }
    for (int c = INTERIOR_LINT_AFTER; !bad && c < INTERIOR_CHANNELS; ++c) {
        const Json *st = json_get(json_get(doc, "bay_means"), INTERIOR_CHANNEL_NAMES[c]);
        if (!st) { if (str(files, INTERIOR_CHANNEL_NAMES[c])) bad = "lacks a light state's bay means"; continue; }
        bool ok = st->type == JSON_ARRAY && json_count(st) == m->bays;
        for (int b = 0; ok && b < m->bays; ++b) {
            const Json *e = json_at(st, b);
            ok = e->type == JSON_ARRAY && json_count(e) == 3;
            for (int k = 0; ok && k < 3; ++k) {
                ok = json_at(e, k)->type == JSON_NUMBER && json_at(e, k)->number >= 0.0;
                if (ok) m->bayState[c - INTERIOR_LINT_AFTER][b][k] = (float)json_at(e, k)->number;
            }
        }
        if (!ok) bad = "has a light state's bay means that aren't three non-negative numbers a bay";
    }
    /* the files beside the sidecar */
    const char *slash = strrchr(path, '/'), *bs = strrchr(path, '\\');
    if (bs > slash) slash = bs;
    int dir = slash ? (int)(slash - path) + 1 : 0;
    for (int c = 0; !bad && c < INTERIOR_CHANNELS; ++c) {
        const char *file = str(files, INTERIOR_CHANNEL_NAMES[c]);
        if (!file && c >= INTERIOR_LINT_AFTER) continue;
        if (!file || !file[0]) bad = "doesn't name each channel's file";
        else snprintf(m->files[c], sizeof(m->files[c]), "%.*s%s", dir, path, file);
    }
    if (bad) snprintf(err, errSize, "%s %s", path, bad);
    json_free(doc);
    return !bad;
}

int interior_channel_layers(const InteriorModule *m, int c) {
    int views = m->viewN[0] * m->viewN[1];
    return c == INTERIOR_FLAGS ? views : views * m->layers;
}

static uint32_t u32(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }
static uint64_t u64(const uint8_t *p) { return (uint64_t)u32(p) | (uint64_t)u32(p + 4) << 32; }

/* The KTX2 layout as advert_frames_load reads it (src/render/advert_def.c). */
bool interior_image_load(const InteriorModule *m, int c, InteriorImage *img, char *err, size_t errSize) {
    static const uint8_t ID[12] = { 0xAB, 'K', 'T', 'X', ' ', '2', '0', 0xBB, '\r', '\n', 0x1A, '\n' };
    memset(img, 0, sizeof(*img));
    const char *path = m->files[c];
    FILE *fp = fopen(path, "rb");
    if (!fp) { snprintf(err, errSize, "can't open %s", path); return false; }
    fseek(fp, 0, SEEK_END);
    long size = ftell(fp);
    fseek(fp, 0, SEEK_SET);
    uint8_t *d = size > 0 ? (uint8_t *)malloc((size_t)size) : NULL;
    bool ok = d && fread(d, 1, (size_t)size, fp) == (size_t)size;
    fclose(fp);
    if (!ok) { free(d); snprintf(err, errSize, "can't read %s", path); return false; }
    img->data = d; img->size = (size_t)size;

    const char *why = NULL;
    if (size < 104 || memcmp(d, ID, 12) != 0) why = "isn't a KTX2 file";
    else {
        img->format = u32(d + 12);
        img->width = u32(d + 20); img->height = u32(d + 24);
        img->layers = u32(d + 32);
        uint32_t depth = u32(d + 28), faces = u32(d + 36), levels = u32(d + 40), super = u32(d + 44);
        img->offset = u64(d + 80);
        img->length = u64(d + 88);
        uint32_t block = c == INTERIOR_FLAGS ? 1u : 4u, bytes = c == INTERIOR_FLAGS ? 1u : 16u;
        uint64_t want = (uint64_t)((img->width + block - 1) / block) * ((img->height + block - 1) / block) * bytes * img->layers;
        if (img->format != INTERIOR_CHANNEL_FORMATS[c]) why = "isn't in its channel's format";
        else if (depth != 0 || faces != 1 || levels != 1 || super != 0) why = "isn't a 2D array of one level, without supercompression";
        else if (img->width != (uint32_t)m->dim[0] || img->height != (uint32_t)m->dim[1] || img->layers != (uint32_t)interior_channel_layers(m, c))
            why = "doesn't match the sidecar's grid, views and layers";
        else if (img->length != want) why = "has a level of the wrong size";
        else if (img->offset % 4 || img->offset + img->length > (uint64_t)size) why = "has its level outside the file";
    }
    if (why) {
        snprintf(err, errSize, "%s %s", path, why);
        interior_image_free(img);
        return false;
    }
    return true;
}

void interior_image_free(InteriorImage *img) {
    free(img->data);
    memset(img, 0, sizeof(*img));
}

/* For bakes made before the baker's "ei1cs-solids-1". A ray that clips a mesh's edge was out of it again unseen, within the capture's
 * step to its next hit, so a texel in two thousand says it is solid to where its ray leaves the module, by its back or its side, or to
 * another mesh's far face (capture.comp ends every solid at its bounds now); and a bright one streaks over whatever stands behind it. Only the slabs, the core and what stands at its wall, and what
 * hangs from the ceiling do run on that far, and nothing between the desks and LEAK_TOP is as deep as LEAK_DEEP but a row of
 * cabinets from its end. Such a solid is made to end LEAK_ENDS in. It is done here, as the bakes are read, and not where they are marched: there it cost 2 ms. */
#define LEAK_ENDS  0.3f     /* metres */
#define LEAK_BACK  2.4f     /* from the module's end: the core's 1.5, and the deepest thing against its wall */
#define LEAK_SIDE  0.35f    /* from its side: things stand further off it (half an aisle), and the exit is a rough one (BC5) */
#define LEAK_CORE  1.6f     /* a tile's far side, seen from its ends, that is the core */
#define LEAK_OVER  0.9f     /* higher than a desk's top */
#define LEAK_TOP   1.8f     /* no furniture is higher */
#define LEAK_DEEP  1.1f

static void bc4_read(const uint8_t *b, uint8_t v[16]) {
    int pal[8] = { b[0], b[1] };
    if (b[0] > b[1]) for (int i = 1; i < 7; ++i) pal[i + 1] = ((7 - i) * b[0] + i * b[1] + 3) / 7;
    else { for (int i = 1; i < 5; ++i) pal[i + 1] = ((5 - i) * b[0] + i * b[1] + 2) / 5; pal[6] = 0; pal[7] = 255; }
    uint64_t bits = 0;
    for (int i = 0; i < 6; ++i) bits |= (uint64_t)b[2 + i] << (8 * i);
    for (int i = 0; i < 16; ++i) v[i] = (uint8_t)pal[(bits >> (3 * i)) & 7];
}

/* In the 8-level mode, as the bakes' (tools/interior_bake/bc.c). */
static void bc4_write(uint8_t *b, const uint8_t v[16]) {
    int lo = 255, hi = 0, pal[8];
    for (int i = 0; i < 16; ++i) { if (v[i] < lo) lo = v[i]; if (v[i] > hi) hi = v[i]; }
    if (hi == lo) { if (hi < 255) hi++; else lo--; }
    pal[0] = hi; pal[1] = lo;
    for (int i = 1; i < 7; ++i) pal[i + 1] = ((7 - i) * hi + i * lo + 3) / 7;
    uint64_t bits = 0;
    for (int i = 0; i < 16; ++i) {
        int best = 0;
        for (int k = 1; k < 8; ++k) if (abs(pal[k] - v[i]) < abs(pal[best] - v[i])) best = k;
        bits |= (uint64_t)best << (3 * i);
    }
    b[0] = (uint8_t)hi; b[1] = (uint8_t)lo;
    for (int i = 0; i < 6; ++i) b[2 + i] = (uint8_t)(bits >> (8 * i));
}

/* Is a view solid at column x, row y from depth a to b (0 to 255)? */
static bool solid_at(const InteriorModule *m, const InteriorImage *img, int view, int x, int y, int a, int b) {
    const int bw = (m->dim[0] + 3) / 4, bh = (m->dim[1] + 3) / 4;
    if (y < 0 || y >= m->dim[1]) return false;
    for (int l = 0; l < m->layers; ++l) {
        const uint8_t *at = img->data + img->offset + ((size_t)(view * m->layers + l) * (size_t)bh + (size_t)(y / 4)) * (size_t)bw * 16 + (size_t)(x / 4) * 16;
        uint8_t e[16], o[16];
        bc4_read(at, e);
        bc4_read(at + 8, o);
        const int k = (y & 3) * 4 + (x & 3);
        if (e[k] <= a && o[k] >= b) return true;
    }
    return false;
}

int interior_depth_mend(const InteriorModule *m, InteriorImage *img, int view) {
    if (m->viewKind != 0 && m->viewKind != 2) return 0;   /* IMP_GRID_AZEL, IMP_GRID_SLOPE (shaders/city/impostor.glsl, impViewDir) */
    const int W = m->dim[0], H = m->dim[1], bw = (W + 3) / 4, bh = (H + 3) / 4, i = view % m->viewN[0], j = view / m->viewN[0];
    const float D = m->size[2], az = -m->viewRange[0] + 2.0f * m->viewRange[0] * (float)i / (float)(m->viewN[0] - 1);
    float el = m->viewRange[1] + (m->viewRange[2] - m->viewRange[1]) * (float)j / (float)(m->viewN[1] - 1);
    if (m->viewKind == 2) el = atanf(m->viewRange[3] * sinhf(el));
    const float along = tanf(az), up = tanf(el) / cosf(az);   /* the view's way along the wall and up, a metre of depth */
    const float slab = 0.1f + 0.02f * D * fabsf(up);   /* how near one a point may be of it: its depth is a rough one too */
    const int thin = (int)(LEAK_ENDS / D * 255.0f + 0.5f);
    int mended = 0;
    for (int l = 0; l < m->layers; ++l) {
        uint8_t *at = img->data + img->offset + (size_t)(view * m->layers + l) * (size_t)(bw * bh) * 16;
        for (int by = 0; by < bh; ++by) for (int bx = 0; bx < bw; ++bx, at += 16) {
            const uint8_t *x = at + 8;
            const int most = x[0] > x[1] ? x[0] : 255, least = at[0] > at[1] ? at[1] : 0;   /* no more, no less than the block's ends */
            if (most - least <= thin) continue;
            uint8_t e[16], o[16];
            bc4_read(at, e);
            bc4_read(at + 8, o);
            bool any = false;
            for (int k = 0; k < 16; ++k) {
                if ((int)o[k] - e[k] <= thin) continue;
                const float in = (float)e[k] / 255.0f * D, out = (float)o[k] / 255.0f * D;
                if (in >= D - LEAK_BACK) continue;
                const float px = m->origin[0] + ((float)(bx * 4 + (k & 3)) + 0.5f) / m->tpm, py = m->origin[1] + ((float)(by * 4 + (k >> 2)) + 0.5f) / m->tpm;
                const float y = py + in * up;
                if (y <= slab || y >= LEAK_TOP || y + LEAK_DEEP * up <= slab) continue;   /* or it stands on the floor, and the ray goes on down into that */
                float side = (px + out * along) / m->size[0], from = (px + in * along) / m->size[0];
                side -= floorf(side); from -= floorf(from);
                if (m->type == INTERIOR_TILE && m->side != INTERIOR_FRONT && (1.0f - from) * m->size[0] < LEAK_CORE) continue;
                if (side > 0.5f) side = 1.0f - side;
                if (o[k] < 251 && side * m->size[0] >= LEAK_SIDE && !(y > LEAK_OVER && out - in > LEAK_DEEP)) continue;
                /* a column, or a wall that stands out in the floor (through24_core's core), goes on up past the furniture */
                if (solid_at(m, img, view, bx * 4 + (k & 3), by * 4 + (k >> 2) + (int)ceilf((LEAK_TOP + 0.1f - y) * m->tpm), e[k] + thin / 2, o[k] < e[k] + 2 * thin ? o[k] - thin / 2 : e[k] + 2 * thin)) continue;
                o[k] = (uint8_t)(e[k] + thin);
                any = true;
                mended++;
            }
            if (any) bc4_write(at + 8, o);
        }
    }
    return mended;
}

/* A through module runs to the far glass, so it stretches in z to fit, by up to a fifth (or to the nearest, for a
 * plate that falls between two). A core module stands in front of a core: anything deep enough to hold one such
 * floor each side of a core 4 m across or more. Corner modules aren't drawn: they don't tile. */
uint32_t interior_plate_mask(const InteriorModule *mods, int n, int d) {
    float depth = (float)d + 0.5f, nearest = 1e9f;
    uint32_t mask = 0, closest = 0;
    for (int i = 0; i < n; ++i) {
        const InteriorModule *m = &mods[i];
        float D = m->size[2];
        if (m->type == INTERIOR_CORE && depth >= 2.0f * D + 4.0f) mask |= 1u << i;
        if (m->type != INTERIOR_THROUGH) continue;
        float k = depth > D ? depth / D : D / depth;
        if (k <= 1.2f) mask |= 1u << i;
        if (k < nearest - 0.01f) { nearest = k; closest = 1u << i; }
        else if (k < nearest + 0.01f) closest |= 1u << i;
    }
    if (!mask && nearest <= 1.4f) mask = closest;
    if (n == 1 && mods[0].type != INTERIOR_TILE && depth >= 4.0f) mask = 1u;   /* a catalogue of one, to look at a module: on every plate */
    return mask;
}
