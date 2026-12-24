#include "material_def.h"
#include "json.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

const char *const PBR_MATERIAL_NAMES[PBR_MATERIAL_COUNT] = {
#include "pbr_material_names.inc"
};

const char *const PBR_MAP_KEYS[PBR_MAPS_PER_MATERIAL] = {
    [PBR_ALBEDO] = "albedo", [PBR_NORMAL] = "normal", [PBR_ORM] = "orm", [PBR_EMISSIVE] = "emissive",
};

bool material_map_required(int map) { return map != PBR_EMISSIVE; }

/* dir/rel with "." and ".." segments taken out, so two materials naming one
 * file by different routes name it the same way (the renderer loads it once). */
static void resolve(const char *dir, const char *rel, char *out, size_t size) {
    char joined[2048];
    bool absolute = rel[0] == '/' || rel[0] == '\\' || (rel[0] && rel[1] == ':');
    snprintf(joined, sizeof(joined), absolute ? "%s%s" : "%s/%s", absolute ? "" : dir, rel);
    for (char *c = joined; *c; ++c) if (*c == '\\') *c = '/';
    /* split into segments, dropping "." and folding ".." into the one before */
    char *seg[256];
    int n = 0;
    bool rooted = joined[0] == '/';
    for (char *tok = strtok(joined, "/"); tok && n < 256; tok = strtok(NULL, "/")) {
        if (strcmp(tok, ".") == 0) continue;
        if (strcmp(tok, "..") == 0 && n > 0 && strcmp(seg[n - 1], "..") != 0) { n--; continue; }   /* a leading ".." stays */
        seg[n++] = tok;
    }
    size_t len = 0;
    out[0] = 0;
    if (rooted && len + 1 < size) out[len++] = '/', out[len] = 0;
    for (int i = 0; i < n; ++i) len += (size_t)snprintf(out + len, len < size ? size - len : 0, i ? "/%s" : "%s", seg[i]);
}

/* Reads one or `n` numbers into v (one number fills all n). */
static bool numbers(const Json *j, float *v, int lo, int n, const char *key, char *err, size_t errSize) {
    if (j->type == JSON_NUMBER) {
        for (int i = 0; i < n; ++i) v[i] = (float)j->number;
        return true;
    }
    int count = json_count(j);
    if (j->type != JSON_ARRAY || count < lo || count > n) {
        if (lo == n) snprintf(err, errSize, "line %d: \"%s\" must be a number or %d numbers", j->line, key, n);
        else snprintf(err, errSize, "line %d: \"%s\" must be %d to %d numbers", j->line, key, lo, n);
        return false;
    }
    for (int i = 0; i < count; ++i) {
        const Json *e = json_at(j, i);
        if (e->type != JSON_NUMBER) { snprintf(err, errSize, "line %d: \"%s\" holds %s", e->line, key, json_type_name(e->type)); return false; }
        v[i] = (float)e->number;
    }
    return true;
}

bool material_def_load(const char *path, MaterialDef *def, char *err, size_t errSize) {
    static const MaterialDef DEFAULTS = {
        .tile = { 1.0f, 1.0f }, .albedoScale = 1.0f, .albedoMean = { 0.5f, 0.5f, 0.5f }, .relief = { 0.5f, 1.0f },
        .snow = { 1.0f, 0.0f },
    };
    *def = DEFAULTS;
    char why[256];
    Json *doc = json_load(path, why, sizeof(why));
    if (!doc) { snprintf(err, errSize, "%s", why); return false; }

    char dir[1024];
    snprintf(dir, sizeof(dir), "%s", path);
    char *slash = strrchr(dir, '/'), *bs = strrchr(dir, '\\');
    if (bs > slash) slash = bs;
    if (slash) *slash = 0; else snprintf(dir, sizeof(dir), ".");

    bool ok = doc->type == JSON_OBJECT;
    if (!ok) snprintf(err, errSize, "the file holds %s, not an object", json_type_name(doc->type));
    for (const Json *m = ok ? doc->child : NULL; m && ok; m = m->next) {
        if (strcmp(m->key, "maps") == 0) {
            if (m->type != JSON_OBJECT) { snprintf(err, errSize, "line %d: \"maps\" must be an object", m->line); ok = false; break; }
            for (const Json *e = m->child; e && ok; e = e->next) {
                int k = 0;
                while (k < PBR_MAPS_PER_MATERIAL && strcmp(e->key, PBR_MAP_KEYS[k]) != 0) k++;
                if (k == PBR_MAPS_PER_MATERIAL) { snprintf(err, errSize, "line %d: unknown map \"%s\"", e->line, e->key); ok = false; }
                else if (e->type != JSON_STRING || !e->string[0]) { snprintf(err, errSize, "line %d: map \"%s\" must be a file name", e->line, e->key); ok = false; }
                else resolve(dir, e->string, def->maps[k], sizeof(def->maps[k]));
            }
        }
        else if (strcmp(m->key, "tile") == 0)         ok = numbers(m, def->tile, 2, 2, m->key, err, errSize);
        else if (strcmp(m->key, "albedo_scale") == 0) ok = numbers(m, &def->albedoScale, 1, 1, m->key, err, errSize);
        else if (strcmp(m->key, "albedo_mean") == 0)  ok = numbers(m, def->albedoMean, 3, 3, m->key, err, errSize);
        else if (strcmp(m->key, "relief") == 0)       ok = numbers(m, def->relief, 2, 2, m->key, err, errSize);
        else if (strcmp(m->key, "depth") == 0)        ok = numbers(m, &def->depth, 1, 1, m->key, err, errSize);
        else if (strcmp(m->key, "wet") == 0)          ok = numbers(m, def->wet, 3, 3, m->key, err, errSize);
        else if (strcmp(m->key, "snow") == 0)         ok = numbers(m, def->snow, 2, 2, m->key, err, errSize);
        else if (strcmp(m->key, "params") == 0)       ok = m->type == JSON_ARRAY ? numbers(m, def->params, 1, 4, m->key, err, errSize)
                                                         : (snprintf(err, errSize, "line %d: \"params\" must be an array", m->line), false);
        /* HM6d2: a tiled roof's courses and joints (tools/roof_courses.py), read by the houses' generator, not the renderer
         * (src/gen/home_roof_wear.c) */
        else if (strcmp(m->key, "courses") == 0)      ok = m->type == JSON_OBJECT ? true
                                                         : (snprintf(err, errSize, "line %d: \"courses\" must be an object", m->line), false);
        else { snprintf(err, errSize, "line %d: unknown key \"%s\"", m->line, m->key); ok = false; }
    }
    for (int k = 0; k < PBR_MAPS_PER_MATERIAL && ok; ++k)
        if (material_map_required(k) && !def->maps[k][0]) { snprintf(err, errSize, "no \"%s\" map", PBR_MAP_KEYS[k]); ok = false; }
    if (ok && (def->tile[0] <= 0.0f || def->tile[1] <= 0.0f)) { snprintf(err, errSize, "\"tile\" must be positive"); ok = false; }
    if (ok && def->relief[1] <= 0.0f) { snprintf(err, errSize, "\"relief\" spread must be positive"); ok = false; }
    if (ok && (def->depth < 0.0f || def->depth > 0.25f)) { snprintf(err, errSize, "\"depth\" must lie in 0 .. 0.25 m"); ok = false; }
    for (int i = 0; i < 3 && ok; ++i)
        if (def->wet[i] < 0.0f || def->wet[i] > 1.0f) { snprintf(err, errSize, "\"wet\" must lie in 0 .. 1"); ok = false; }
    if (ok && (def->snow[0] <= 0.0f || def->snow[1] < 0.0f || def->snow[1] > 1.0f)) { snprintf(err, errSize, "\"snow\" must be positive, then in 0 .. 1"); ok = false; }
    for (int i = 0; i < 3 && ok; ++i)
        if (def->albedoMean[i] <= 0.0f) { snprintf(err, errSize, "\"albedo_mean\" must be positive"); ok = false; }
    json_free(doc);
    return ok;
}

/* ---------------------------------------------------------------- KTX2 --- */

bool material_map_is_ktx2(const char *path) {
    size_t n = strlen(path);
    return n > 5 && strcmp(path + n - 5, ".ktx2") == 0;
}

static uint32_t u32(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }
static uint64_t u64(const uint8_t *p) { return (uint64_t)u32(p) | (uint64_t)u32(p + 4) << 32; }

/* The layout: src/render/advert_def.c (advert_frames_load). */
bool material_ktx2_load(const char *path, int map, MaterialKtx2 *k, char *err, size_t errSize) {
    static const uint8_t ID[12] = { 0xAB, 'K', 'T', 'X', ' ', '2', '0', 0xBB, '\r', '\n', 0x1A, '\n' };
    memset(k, 0, sizeof(*k));
    FILE *fp = fopen(path, "rb");
    if (!fp) { snprintf(err, errSize, "can't open %s", path); return false; }
    fseek(fp, 0, SEEK_END);
    long size = ftell(fp);
    fseek(fp, 0, SEEK_SET);
    uint8_t *d = size > 0 ? (uint8_t *)malloc((size_t)size) : NULL;
    bool ok = d && fread(d, 1, (size_t)size, fp) == (size_t)size;
    fclose(fp);
    if (!ok) { free(d); snprintf(err, errSize, "can't read %s", path); return false; }
    const uint32_t want = map == PBR_NORMAL ? MATERIAL_BC5 : map == PBR_ORM ? MATERIAL_BC7 : MATERIAL_BC7_SRGB;
    const char *why = NULL;
    if (size < 80 || memcmp(d, ID, 12) != 0) why = "isn't a KTX2 file (is Git LFS pulled?)";
    else {
        k->format = u32(d + 12);
        k->width = u32(d + 20); k->height = u32(d + 24);
        k->levels = u32(d + 40);
        const uint32_t depth = u32(d + 28), layers = u32(d + 32), faces = u32(d + 36), super = u32(d + 44);
        const uint32_t most = k->width > k->height ? k->width : k->height;
        uint32_t chain = 1;
        while (most >> chain) chain++;
        if (k->format != want) why = map == PBR_NORMAL ? "isn't BC5" : map == PBR_ORM ? "isn't BC7, linear" : "isn't BC7, sRGB";
        else if (depth || layers > 1 || faces != 1 || super) why = "isn't one plain 2D image";
        else if (!k->width || !k->height || most > 8192 || k->width % 4 || k->height % 4) why = "has a size out of range, or not of whole blocks";
        else if (k->levels != chain || chain > MATERIAL_KTX2_LEVELS || (size_t)size < 80 + 24 * (size_t)k->levels) why = "doesn't have its whole mip chain";
        for (uint32_t l = 0; l < k->levels && !why; ++l) {
            const uint32_t w = k->width >> l ? k->width >> l : 1, h = k->height >> l ? k->height >> l : 1;
            k->offset[l] = u64(d + 80 + 24 * l);
            k->length[l] = u64(d + 88 + 24 * l);
            if (k->length[l] != (uint64_t)((w + 3) / 4) * ((h + 3) / 4) * 16) why = "has a level of the wrong size";
            else if (k->offset[l] % 16 || k->offset[l] + k->length[l] > (uint64_t)size) why = "has a level outside the file";
        }
    }
    if (why) {
        snprintf(err, errSize, "%s %s", path, why);
        free(d);
        memset(k, 0, sizeof(*k));
        return false;
    }
    k->data = d;
    k->size = (size_t)size;
    return true;
}
