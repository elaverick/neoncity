#include "bake.h"
#include "kit.h"
#include "models.h"
#include "cgltf.h"
#include "stb_image_write.h"

/* The office furniture's game-weight models beside the high-poly ones the bakes use (explorable interiors EI3;
 * docs/explorable-interiors-target.md, "The furniture in the game"): each path traced on its own in the same closed room
 * under the same panels, from 1, 3 and 10 m at an eye's height, at the game's own pixels (900 rows over 60 degrees), the
 * game's model at the level the game would draw there. What differs is the model: its shape, its maps, its normals. The
 * maps are tools/office_pack.py's PNGs (<build>/office), before block compression.
 *
 * Writes <dir>/<name>_<look>_<metres>m_{bake,game}.png, to be looked at side by side. */

#define PX_PER_TAN 779.4f   /* 450 / tan(30 degrees) */
#define COMPARE_EXPOSURE 4.0f   /* brighter than the game would show it, to see into the dark finishes */
static const struct { float d; int w, h; } SHOTS[3] = { { 1.0f, 640, 560 }, { 3.0f, 480, 420 }, { 10.0f, 192, 168 } };
/* name, looks, whether it stands on a desk's height */
static const struct { const char *name; int looks, small; } PIECES[] = {
    { "chair", 3, 0 }, { "desk", 3, 0 }, { "computer", 1, 1 }, { "lamp", 1, 1 }, { "partition", 1, 0 }, { "filing_cabinet", 1, 0 }, { "blackboard", 1, 0 },
    { "intray", 1, 1 }, { "phone", 1, 1 }, { "fountain_pen", 1, 1 }, { "armchair", 1, 0 }, { "printer", 1, 1 }, { "side_table", 1, 0 }, { "conference_table", 1, 0 },
};

static int add_image(Scene *s, const void *bytes, size_t size, bool colour, const char *name) {
    s->images = realloc(s->images, sizeof(BakeImage) * (size_t)(s->nimages + 1));
    BakeImage *im = &s->images[s->nimages++];
    im->bytes = malloc(size);
    if (!im->bytes) fatal("out of memory holding a texture");
    memcpy(im->bytes, bytes, size);
    im->size = size;
    im->colour = colour;
    snprintf(im->name, sizeof(im->name), "%s", name);
    return colour ? s->ncolour++ : s->ndata++;
}
static int add_file(Scene *s, const char *path, bool colour) {
    FILE *f = fopen(path, "rb");
    if (!f) { fprintf(stderr, "can't read %s (python tools/office_pack.py writes it)\n", path); return -1; }
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    uint8_t *b = malloc((size_t)n);
    if (!b || fread(b, 1, (size_t)n, f) != (size_t)n) fatal("can't read a texture");
    fclose(f);
    int l = add_image(s, b, (size_t)n, colour, "map");
    free(b);
    return l;
}
static int textured(Scene *s, int c, int orm, int nrm) {
    const float one[3] = { 1, 1, 1 }, none[3] = { 0, 0, 0 };
    int id = scene_material(s, one, none, 1.0f, 1.0f, 0.04f, 0.0f, 0.0f);
    s->mats[id].tex[0] = c; s->mats[id].tex[1] = orm; s->mats[id].tex[2] = nrm;
    return id;
}

/* the source model wearing look k: its first primitive and that material's embedded maps (as furniture.c reads them) */
static bool add_source(Scene *s, const char *assets, const char *name, int k, int *mesh, int *mat) {
    char path[1200];
    snprintf(path, sizeof(path), "%s/../assets_src/interiors/%s.glb", assets, name);
    cgltf_options opt = { 0 };
    cgltf_data *d = NULL;
    if (cgltf_parse_file(&opt, path, &d) != cgltf_result_success || cgltf_load_buffers(&opt, d, path) != cgltf_result_success) {
        fprintf(stderr, "can't read %s\n", path);
        return false;
    }
    const cgltf_primitive *p = &d->meshes[0].primitives[0];
    const cgltf_accessor *pos = NULL, *nrm = NULL, *tex = NULL;
    for (cgltf_size i = 0; i < p->attributes_count; ++i) {
        const cgltf_attribute *at = &p->attributes[i];
        if (at->type == cgltf_attribute_type_position) pos = at->data;
        else if (at->type == cgltf_attribute_type_normal) nrm = at->data;
        else if (at->type == cgltf_attribute_type_texcoord && at->index == 0) tex = at->data;
    }
    if (!pos || !nrm || !tex) { fprintf(stderr, "%s lacks positions, normals or texture coordinates\n", path); return false; }
    uint32_t nv = (uint32_t)pos->count, ni = (uint32_t)p->indices->count;
    float *v = malloc(sizeof(float) * 3 * nv), *a = malloc(sizeof(float) * 5 * nv);
    uint32_t *ix = malloc(sizeof(uint32_t) * ni);
    if (!v || !a || !ix) fatal("out of memory reading a model");
    for (uint32_t i = 0; i < nv; ++i) {
        cgltf_accessor_read_float(pos, i, v + i * 3, 3);
        cgltf_accessor_read_float(nrm, i, a + i * 5, 3);
        cgltf_accessor_read_float(tex, i, a + i * 5 + 3, 2);
    }
    for (uint32_t i = 0; i < ni; ++i) ix[i] = (uint32_t)cgltf_accessor_read_index(p->indices, i);
    *mesh = mesh_add_attr(s, v, a, nv, ix, ni);
    free(v); free(a); free(ix);
    const cgltf_material *m = &d->materials[k];
    const cgltf_texture_view *tv[3] = { &m->pbr_metallic_roughness.base_color_texture, &m->pbr_metallic_roughness.metallic_roughness_texture, &m->normal_texture };
    int l[3];
    for (int i = 0; i < 3; ++i) {
        const cgltf_buffer_view *bv = tv[i]->texture->image->buffer_view;
        l[i] = add_image(s, (const uint8_t *)bv->buffer->data + bv->offset, bv->size, i == 0, "map");
    }
    *mat = textured(s, l[0], l[1], l[2]);
    cgltf_free(d);
    return true;
}

static bool add_game(Scene *s, const char *assets, const char *maps, const char *name, int looks, int k, int lod, int *mesh, int *mat, uint32_t *tris) {
    char path[1200], err[256], lv[8];
    snprintf(path, sizeof(path), "%s/models/office_%s.glb", assets, name);
    snprintf(lv, sizeof(lv), "lod%d", lod);
    Model m;
    if (!model_read_mesh(path, lv, &m, err, sizeof(err))) { fprintf(stderr, "%s: %s\n", path, err); return false; }
    float *v = malloc(sizeof(float) * 3 * m.nv), *a = malloc(sizeof(float) * 5 * m.nv);
    if (!v || !a) fatal("out of memory reading a model");
    for (uint32_t i = 0; i < m.nv; ++i) {
        memcpy(v + i * 3, m.v[i].p, sizeof(float) * 3);
        memcpy(a + i * 5, m.v[i].n, sizeof(float) * 3);
        memcpy(a + i * 5 + 3, m.v[i].uv, sizeof(float) * 2);
    }
    *mesh = mesh_add_attr(s, v, a, m.nv, m.ix, m.ni);
    *tris = m.ni / 3;
    free(v); free(a);
    model_free(&m);
    static const char *const MAP[3] = { "albedo", "orm", "normal" };
    char look[16] = "";
    if (looks > 1) snprintf(look, sizeof(look), "_%d", k);
    int l[3];
    for (int i = 0; i < 3; ++i) {
        snprintf(path, sizeof(path), "%s/office_%s%s/%s.png", maps, name, look, MAP[i]);
        if ((l[i] = add_file(s, path, i == 0)) < 0) return false;
    }
    *mat = textured(s, l[0], l[1], l[2]);
    return true;
}

/* The level the game draws at d metres (src/render/kit_gpu.c: kit_add). */
static int level_at(const float mn[3], const float mx[3], const uint32_t tris[3], float d) {
    float r = 0.0f;
    for (int k = 0; k < 3; ++k) r += 0.25f * (mx[k] - mn[k]) * (mx[k] - mn[k]);
    float px = sqrtf(r) / d * PX_PER_TAN, area = PI_F * px * px;
    int l = d < 8.0f ? 0 : d < 30.0f ? 1 : 2;
    while (l < 2 && (float)tris[l] > 0.15f * area) l++;
    return l;
}

static float aces(float x) { return fminf(fmaxf(x * (2.51f * x + 0.03f) / (x * (2.43f * x + 0.59f) + 0.14f), 0.0f), 1.0f); }

int compare_run(Gpu *g, const char *dir, const char *assets, const char *maps, const char *only, int spp) {
    TraceConfig t = trace_defaults(4);
    t.spp = spp; t.visibleCap = BAKE_VISIBLE_CAP;
    gpu_set_trace(g, &t);
    uint8_t *img[2] = { malloc(640 * 560 * 3), malloc(640 * 560 * 3) };
    float *rgba = malloc(sizeof(float) * 4 * 640 * 560);
    if (!img[0] || !img[1] || !rgba) fatal("out of memory");
    for (size_t pc = 0; pc < sizeof(PIECES) / sizeof(PIECES[0]); ++pc) {
        const char *name = PIECES[pc].name;
        if (only && strcmp(only, name)) continue;
        for (int k = 0; k < PIECES[pc].looks; ++k) {
            uint32_t tris[3] = { 0 };
            for (int l = 0; l < 3; ++l) {
                char path[1200], err[256], lv[8];
                snprintf(path, sizeof(path), "%s/models/office_%s.glb", assets, name);
                snprintf(lv, sizeof(lv), "lod%d", l);
                Model m;
                if (!model_read_mesh(path, lv, &m, err, sizeof(err))) { fprintf(stderr, "%s: %s\n", path, err); return 1; }
                tris[l] = m.ni / 3;
                model_free(&m);
            }
            Scene s;
            scene_begin(&s, "compare");
            const float W = 7.2f, D = 14.4f, H = 2.8f, none[3] = { 0, 0, 0 };
            s.W = W; s.H = H + 0.6f; s.D = D; s.ceilY = H; s.period = W; s.sealed = 1;
            const float wall[3] = { 0.42f, 0.40f, 0.37f }, ceiling[3] = { 0.55f, 0.54f, 0.52f }, floor_[3] = { 0.075f, 0.08f, 0.09f }, stand[3] = { 0.30f, 0.29f, 0.28f };
            float c[3], e[3], L = LM_TROFFER / (PI_F * 1.2f * 1.2f) * BAKE_NIT;
            kelvin_unit(4000.0f, c);
            for (int i = 0; i < 3; ++i) e[i] = c[i] * L;
            int mw = scene_material(&s, wall, none, 0.8f, 0, 0.04f, 0, 0), mc = scene_material(&s, ceiling, none, 0.9f, 0, 0.04f, 0, 0);
            int mf = scene_material(&s, floor_, none, 0.95f, 0, 0.04f, 0, 0), ml = scene_material(&s, wall, e, 0.8f, 0, 0.04f, 0, 0), ms = scene_material(&s, stand, none, 0.6f, 0, 0.04f, 0, 0);
            scene_box(&s, mf, 0, -1, -1, -1, W + 1, 0, D + 1);
            scene_box(&s, mc, 0, -1, H, -1, W + 1, H + 1, D + 1);
            scene_box(&s, mw, 0, -1, -1, -1, W + 1, H + 1, 0);
            scene_box(&s, mw, 0, -1, -1, D, W + 1, H + 1, D + 1);
            scene_box(&s, mw, 0, -1, -1, -1, 0, H + 1, D + 1);
            scene_box(&s, mw, 0, W, -1, -1, W + 1, H + 1, D + 1);
            for (float z = 1.8f; z < D; z += 3.6f)
                for (float x = 1.8f; x < W; x += 3.6f) scene_box(&s, ml, BF_EMITTER, x - 0.6f, H - 0.01f, z - 0.6f, x + 0.6f, H, z + 0.6f);
            const float ox = W * 0.5f, oz = 2.2f, y = PIECES[pc].small ? 0.74f : 0.0f;
            if (y > 0.0f) scene_box(&s, ms, 0, ox - 0.5f, 0, oz - 0.4f, ox + 0.5f, y, oz + 0.4f);
            const int standing = s.ninsts;
            int mesh[4], mat[4];
            if (!add_source(&s, assets, name, k, &mesh[3], &mat[3])) return 1;
            for (int l = 0; l < 3; ++l) if (!add_game(&s, assets, maps, name, PIECES[pc].looks, k, l, &mesh[l], &mat[l], &tris[l])) return 1;
            float mn[3], mx[3];
            memcpy(mn, s.meshes[mesh[3]].mn, sizeof(mn)); memcpy(mx, s.meshes[mesh[3]].mx, sizeof(mx));
            inst_add(&s, mesh[3], mat[3], BF_LEAKY, ox, y, oz, 1, 1, 1, 0.0f);
            for (int which = 3, loaded = -1, shot = 0; shot < 6; ++shot) {   /* the high-poly from each distance, then the game's */
                const int sh = shot % 3, game = shot >= 3;
                which = game ? level_at(mn, mx, tris, SHOTS[sh].d) : 3;
                if (which != loaded) {
                    s.insts[standing].mesh = (uint32_t)mesh[which]; s.insts[standing].mat = (uint32_t)mat[which];
                    gpu_load_scene(g, &s);
                    loaded = which;
                }
                /* from its front, a third of a turn round, at a standing eye's height or 35 degrees up */
                const float d = SHOTS[sh].d, ty = y + 0.5f * (mn[1] + mx[1]), el = fminf(asinf(fminf(fmaxf((1.6f - ty) / d, 0.0f), 0.99f)), 0.61f), az = d > 5.0f ? 0.2f : 0.55f;
                const float to[3] = { sinf(az) * cosf(el), sinf(el), cosf(az) * cosf(el) };
                const float fwd[3] = { -to[0], -to[1], -to[2] };
                const float hw = 0.5f * (float)SHOTS[sh].w / PX_PER_TAN, hh = 0.5f * (float)SHOTS[sh].h / PX_PER_TAN;
                /* right = fwd x up, so what is printed reads the right way round */
                const float rl = sqrtf(fwd[0] * fwd[0] + fwd[2] * fwd[2]);
                const float r[3] = { -fwd[2] / rl, 0.0f, fwd[0] / rl };
                const float u[3] = { r[1] * fwd[2] - r[2] * fwd[1], r[2] * fwd[0] - r[0] * fwd[2], r[0] * fwd[1] - r[1] * fwd[0] };
                const float right[3] = { r[0] * hw, r[1] * hw, r[2] * hw }, up[3] = { u[0] * hh, u[1] * hh, u[2] * hh };
                gpu_set_perspective(g, fwd, right, up);
                Camera cam = { { ox + to[0] * d, ty + to[1] * d, oz + to[2] * d }, "compare", 0 };
                EvalGrid eg = { 0.0f, 0.0f, 1.0f, 1.0f, SHOTS[sh].w, SHOTS[sh].h, 1 };
                gpu_truth(g, &s, &cam, &eg, rgba);
                const int w = eg.w, h = eg.h;
                for (int yy = 0; yy < h; ++yy)
                    for (int x = 0; x < w; ++x)
                        for (int q = 0; q < 3; ++q) {
                            float v = aces(rgba[((size_t)(h - 1 - yy) * w + x) * 4 + q] * BAKE_SCALE * COMPARE_EXPOSURE);
                            v = v <= 0.0031308f ? v * 12.92f : 1.055f * powf(v, 1.0f / 2.4f) - 0.055f;
                            img[game][((size_t)yy * w + x) * 3 + q] = (uint8_t)(v * 255.0f + 0.5f);
                        }
                char out[1200];
                snprintf(out, sizeof(out), "%s/%s_%d_%.0fm_%s.png", dir, name, k, d, game ? "game" : "bake");
                if (!stbi_write_png(out, w, h, 3, img[game], w * 3)) { fprintf(stderr, "can't write %s\n", out); return 1; }
                if (game) printf("%-17s look %d %4.0f m: level %d, %5u triangles for %7u\n", name, k, d, which, tris[which], s.meshes[mesh[3]].indexCount / 3);
                fflush(stdout);
            }
            gpu_set_perspective(g, NULL, NULL, NULL);
            scene_free(&s);
        }
    }
    free(img[0]); free(img[1]); free(rgba);
    return 0;
}
