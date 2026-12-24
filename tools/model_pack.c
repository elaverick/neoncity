/* model_pack: converts a textured glTF binary (.glb) into one of NeonCity's
 * models: a mesh-only glTF binary, assets/models/<name>.glb (src/city/models.h),
 * and the maps of the authored PBR material that shades it, both read at run
 * time.
 *
 *   model_pack <in.glb> <name> [options]
 *
 *   --height H | --width W | --depth D   scale (uniformly) to this size, metres (default: as is)
 *   --yaw DEG        turn about the vertical first (counter-clockwise from above), so the front faces +z
 *   --stretch Y DY   lengthen whatever passes through height Y (metres, after scaling, from the
 *                    model's foot) by DY: everything above Y rises by DY, so a post grows
 *   --tris N         simplify to about N triangles (default 800)
 *   --tex PX         the maps' size (default 1024)
 *   --ao RAYS        ambient occlusion rays per texel (default 24; 0: none)
 *   --floor          the ground under the model occludes too (it stands on it)
 *   --glow           also bake emissive.png: the pale figures printed on the model's front,
 *                    those on its left half in red, its right in green (a pedestrian signal)
 *   --material NAME  the material that shades it (default <name>)
 *   --livery IN NAME another file of the same shape, whose look is baked onto this mesh too, as
 *                    material NAME (maps in assets/textures/NAME): one mesh, several liveries
 *   --variant K NAME the same file wearing its material K, baked onto this mesh as material NAME (a livery)
 *   --lods N1,N2     coarser levels of about N1 and N2 triangles, in the same atlas: the file then holds
 *                    named meshes, lod0 (--tris), lod1 and lod2
 *   --panel M NAME   what wears the file's material M is no part of the shape: it goes in as it is, with its own
 *                    texture coordinates, a mesh named M shaded by material NAME (a screen, a lamp's diffuser)
 *   --frame          keep the file's own frame (else the result is stood on y = 0 and centred again)
 *   --sheets         the file has panels with two sides at one place: keep each side's edges (else a whole panel can go),
 *                    and don't let one side shade the other
 *   --flat DEG       where the file's own normals lean further than this from its triangles (a flat panel shaded round, as
 *                    a box welded at its corners is), take the triangles'
 *   --chart COST     xatlas's most a chart may cost (default 2; more: fewer, larger charts)
 *   --out FILE       write the model here (default assets/models/<name>.glb)
 *   --maps DIR       write the maps here (default assets/textures/<material>)
 *   --preview FILE   draw the result from the front, the side, above and three-quarters (PNG)
 *
 * The files this is for are scans, or made like them: a million triangles in
 * hundreds of texture islands, each tessellated on its own, so no simplifier
 * can reduce them and keep their texture coordinates. So it starts again: the
 * shape alone is simplified (clustered, then collapsed), unwrapped into a new
 * atlas (xatlas), and every texel of that atlas is baked from the original by
 * casting a ray into it along the new surface's normal. One material comes out
 * however many the file has:
 *   albedo.png  base colour, sRGB
 *   normal.png  tangent-space normal, OpenGL convention (+Y green = image up),
 *               in the frame the city's shader builds from the surface's
 *               derivatives (shaders/city/props.glsl): T along +u, B along -v,
 *               both made square to the interpolated normal
 *   orm.png     R = ambient occlusion, G = roughness, B = metalness
 * The model stands on y = 0, centred on x and z, its front towards +z. Its
 * file holds the mesh alone: positions, normals and texture coordinates
 * (floats) and 16-bit indices, in metres, and materials that are only names
 * (assets/materials/<material>.json names these maps): its own, then each
 * livery's, listed as the file's variants (KHR_materials_variants). A
 * livery's file is placed as the first (turned, scaled, stood, stretched)
 * and baked by casting into it from this mesh, so it needs to be the same
 * shape near enough: what it has that this mesh hasn't, a dent or a bent
 * panel, comes out in its maps alone.
 *
 * Levels of detail (--lods) are each simplified from the original, not from the
 * level before, and each unwrapped and baked for itself, but into one atlas, the
 * coarser at a lower density (LOD_DENSITY): a level's texture coordinates never
 * have to survive another's simplification, and one material shades them all. */
#define CGLTF_IMPLEMENTATION
#include <cgltf.h>
#define STB_IMAGE_IMPLEMENTATION
#include <stb_image.h>
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include <stb_image_write.h>
#include <meshoptimizer.h>
#include <xatlas_c.h>

#include <float.h>
#include <math.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <direct.h>
#define make_dir(p) _mkdir(p)
#else
#include <sys/stat.h>
#define make_dir(p) mkdir(p, 0755)
#endif

static void die(const char *msg, const char *arg) {
    fprintf(stderr, "model_pack: %s%s%s\n", msg, arg ? " " : "", arg ? arg : "");
    exit(1);
}

static void *xmalloc(size_t n) {
    void *p = malloc(n ? n : 1);
    if (!p) die("out of memory", NULL);
    return p;
}

typedef struct { float x, y, z; } v3;
static v3 V3(float x, float y, float z) { v3 r = { x, y, z }; return r; }
static v3 add(v3 a, v3 b) { return V3(a.x + b.x, a.y + b.y, a.z + b.z); }
static v3 sub(v3 a, v3 b) { return V3(a.x - b.x, a.y - b.y, a.z - b.z); }
static v3 mul(v3 a, float s) { return V3(a.x * s, a.y * s, a.z * s); }
static float dot(v3 a, v3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static v3 cross(v3 a, v3 b) { return V3(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x); }
static float len(v3 a) { return sqrtf(dot(a, a)); }
static v3 norm(v3 a) { float l = len(a); return l > 1e-20f ? mul(a, 1.0f / l) : V3(0, 1, 0); }
static float lerpf(float a, float b, float t) { return a + (b - a) * t; }
static float srgb_to_linear(float c) { return c <= 0.04045f ? c / 12.92f : powf((c + 0.055f) / 1.055f, 2.4f); }
static float linear_to_srgb(float c) { return c <= 0.0031308f ? c * 12.92f : 1.055f * powf(c, 1.0f / 2.4f) - 0.055f; }
static unsigned char to_byte(float c) { c = c < 0.0f ? 0.0f : c > 1.0f ? 1.0f : c; return (unsigned char)(c * 255.0f + 0.5f); }

/* ------------------------------------------------------------- the file --- */

typedef struct Img { int w, h; unsigned char *px; } Img;   /* RGBA8 */
typedef struct Mat { Img albedo, mr, normal, ao; float baseFactor[3], roughF, metalF, normalScale; } Mat;

/* The original: every triangle of the file, in the model's frame. */
typedef struct High {
    v3 *p, *n;
    float (*uv)[2];
    size_t nv;
    unsigned *ix;     /* 3 per triangle */
    int *mat;         /* per triangle */
    size_t nt;
    Mat mats[16];
    int nm;
} High;

/* --panel: what is left out of the shape, whole */
typedef struct Panel { const char *mat, *name; float *v; unsigned *ix; size_t nv, ni; } Panel;   /* v: position, normal, uv */
static Panel g_panel;

static Img load_image(const cgltf_texture_view *tv, const char *what) {
    Img im = { 0 };
    if (!tv->texture || !tv->texture->image) return im;
    const cgltf_image *ci = tv->texture->image;
    if (!ci->buffer_view) die("image not embedded in the file:", what);
    const unsigned char *src = (const unsigned char *)ci->buffer_view->buffer->data + ci->buffer_view->offset;
    int c;
    im.px = stbi_load_from_memory(src, (int)ci->buffer_view->size, &im.w, &im.h, &c, 4);
    if (!im.px) die("can't decode the image:", what);
    printf("    %-11s %dx%d\n", what, im.w, im.h);
    return im;
}

static Mat load_material(const cgltf_material *m) {
    Mat M;
    memset(&M, 0, sizeof(M));
    if (!m || !m->has_pbr_metallic_roughness) die("a material isn't metallic-roughness PBR", NULL);
    const cgltf_pbr_metallic_roughness *pb = &m->pbr_metallic_roughness;
    M.albedo = load_image(&pb->base_color_texture, "albedo");
    M.mr = load_image(&pb->metallic_roughness_texture, "metal-rough");
    M.normal = load_image(&m->normal_texture, "normal");
    M.ao = load_image(&m->occlusion_texture, "occlusion");
    for (int k = 0; k < 3; ++k) M.baseFactor[k] = pb->base_color_factor[k];
    M.roughF = pb->roughness_factor;
    M.metalF = pb->metallic_factor;
    M.normalScale = m->normal_texture.texture && m->normal_texture.scale > 0.0f ? m->normal_texture.scale : 1.0f;
    return M;
}

/* Bilinear, wrapping (the files' samplers repeat). */
static void sample(const Img *im, float u, float v, float *out, int srgb) {
    if (!im->px) { out[0] = out[1] = out[2] = -1.0f; return; }
    float x = u * im->w - 0.5f, y = v * im->h - 0.5f;
    float fx = floorf(x), fy = floorf(y), tx = x - fx, ty = y - fy;
    int x0 = (int)fx, y0 = (int)fy;
    float acc[3] = { 0, 0, 0 };
    for (int j = 0; j < 2; ++j)
        for (int i = 0; i < 2; ++i) {
            int xi = ((x0 + i) % im->w + im->w) % im->w, yi = ((y0 + j) % im->h + im->h) % im->h;
            const unsigned char *p = im->px + ((size_t)yi * im->w + xi) * 4;
            float w = (i ? tx : 1.0f - tx) * (j ? ty : 1.0f - ty);
            for (int k = 0; k < 3; ++k) acc[k] += w * (srgb ? srgb_to_linear(p[k] / 255.0f) : p[k] / 255.0f);
        }
    for (int k = 0; k < 3; ++k) out[k] = acc[k];
}

/* variant >= 0: every primitive wears the file's material of that number, not its own. */
static void read_file(const char *in, int variant, High *H) {
    cgltf_options opt;
    memset(&opt, 0, sizeof(opt));
    cgltf_data *data = NULL;
    if (cgltf_parse_file(&opt, in, &data) != cgltf_result_success) die("can't read", in);
    if (cgltf_load_buffers(&opt, data, in) != cgltf_result_success) die("can't load the buffers of", in);
    if (variant >= 0 && (cgltf_size)variant >= data->materials_count) die("no such variant in", in);
    const cgltf_material *mats[16];
    memset(H, 0, sizeof(*H));
    size_t capv = 0, capt = 0;
    for (int pass = 0; pass < 2; ++pass) {
        if (pass == 1) {
            H->p = (v3 *)xmalloc(sizeof(v3) * capv);
            H->n = (v3 *)xmalloc(sizeof(v3) * capv);
            H->uv = (float (*)[2])xmalloc(sizeof(float) * 2 * capv);
            H->ix = (unsigned *)xmalloc(sizeof(unsigned) * 3 * capt);
            H->mat = (int *)xmalloc(sizeof(int) * capt);
        }
        for (cgltf_size ni = 0; ni < data->nodes_count; ++ni) {
            const cgltf_node *nd = &data->nodes[ni];
            if (!nd->mesh) continue;
            float mtx[16];
            cgltf_node_transform_world(nd, mtx);
            for (cgltf_size pi = 0; pi < nd->mesh->primitives_count; ++pi) {
                const cgltf_primitive *pr = &nd->mesh->primitives[pi];
                if (pr->type != cgltf_primitive_type_triangles) continue;
                const cgltf_accessor *pos = NULL, *nrm = NULL, *uv = NULL;
                for (cgltf_size a = 0; a < pr->attributes_count; ++a) {
                    const cgltf_attribute *at = &pr->attributes[a];
                    if (at->type == cgltf_attribute_type_position) pos = at->data;
                    else if (at->type == cgltf_attribute_type_normal) nrm = at->data;
                    else if (at->type == cgltf_attribute_type_texcoord && at->index == 0) uv = at->data;
                }
                if (!pos || !nrm || !uv) die("a primitive lacks positions, normals or texture coordinates", NULL);
                size_t nt = (pr->indices ? pr->indices->count : pos->count) / 3;
                if (g_panel.mat && pr->material && pr->material->name && !strcmp(pr->material->name, g_panel.mat)) {
                    if (pass == 0 || g_panel.v || !pr->indices) continue;
                    g_panel.nv = pos->count; g_panel.ni = pr->indices->count;
                    g_panel.v = (float *)xmalloc(sizeof(float) * 8 * g_panel.nv);
                    g_panel.ix = (unsigned *)xmalloc(sizeof(unsigned) * g_panel.ni);
                    for (size_t i = 0; i < g_panel.nv; ++i) {
                        cgltf_accessor_read_float(pos, i, g_panel.v + i * 8, 3);
                        cgltf_accessor_read_float(nrm, i, g_panel.v + i * 8 + 3, 3);
                        cgltf_accessor_read_float(uv, i, g_panel.v + i * 8 + 6, 2);
                    }
                    for (size_t i = 0; i < g_panel.ni; ++i) g_panel.ix[i] = (unsigned)cgltf_accessor_read_index(pr->indices, i);
                    continue;
                }
                if (pass == 0) { capv += pos->count; capt += nt; continue; }
                const cgltf_material *wears = variant >= 0 ? &data->materials[variant] : pr->material;
                int mi = 0;
                while (mi < H->nm && mats[mi] != wears) mi++;
                if (mi == H->nm) {
                    if (H->nm == 16) die("too many materials", NULL);
                    printf("  material %d\n", mi);
                    mats[H->nm] = wears;
                    H->mats[H->nm++] = load_material(wears);
                }
                size_t base = H->nv;
                for (size_t i = 0; i < pos->count; ++i) {
                    float p[3], n[3], t[2];
                    cgltf_accessor_read_float(pos, i, p, 3);
                    cgltf_accessor_read_float(nrm, i, n, 3);
                    cgltf_accessor_read_float(uv, i, t, 2);
                    float wp[3], wn[3];
                    for (int k = 0; k < 3; ++k) {
                        wp[k] = mtx[k] * p[0] + mtx[4 + k] * p[1] + mtx[8 + k] * p[2] + mtx[12 + k];
                        wn[k] = mtx[k] * n[0] + mtx[4 + k] * n[1] + mtx[8 + k] * n[2];
                    }
                    H->p[H->nv] = V3(wp[0], wp[1], wp[2]);
                    H->n[H->nv] = norm(V3(wn[0], wn[1], wn[2]));
                    H->uv[H->nv][0] = t[0]; H->uv[H->nv][1] = t[1];
                    H->nv++;
                }
                for (size_t t = 0; t < nt; ++t) {
                    for (int k = 0; k < 3; ++k)
                        H->ix[H->nt * 3 + k] = (unsigned)(base + (pr->indices ? cgltf_accessor_read_index(pr->indices, t * 3 + k) : t * 3 + k));
                    H->mat[H->nt++] = mi;
                }
            }
        }
    }
    if (!H->nt) die("no triangles in", in);
    cgltf_free(data);   /* the images were decoded already */
}

/* ------------------------------------------------------------------ BVH --- */

typedef struct Node { float mn[3], mx[3]; int left, first, count; } Node;   /* count 0: inner, children left, left + 1 */
typedef struct Bvh { Node *node; int nn; unsigned *tri; const High *H; } Bvh;

static void tri_bounds(const High *H, unsigned t, float *mn, float *mx) {
    for (int k = 0; k < 3; ++k) { mn[k] = FLT_MAX; mx[k] = -FLT_MAX; }
    for (int c = 0; c < 3; ++c) {
        const float *p = &H->p[H->ix[t * 3 + c]].x;
        for (int k = 0; k < 3; ++k) { mn[k] = fminf(mn[k], p[k]); mx[k] = fmaxf(mx[k], p[k]); }
    }
}

static float *g_cent;   /* triangles' centroids, for the build's sort */
static int g_axis;
static int cmp_cent(const void *a, const void *b) {
    float x = g_cent[*(const unsigned *)a * 3 + g_axis], y = g_cent[*(const unsigned *)b * 3 + g_axis];
    return x < y ? -1 : x > y;
}

static void bvh_build(Bvh *B, const High *H) {
    B->H = H;
    B->tri = (unsigned *)xmalloc(sizeof(unsigned) * H->nt);
    B->node = (Node *)xmalloc(sizeof(Node) * (2 * H->nt + 1));
    g_cent = (float *)xmalloc(sizeof(float) * 3 * H->nt);
    for (unsigned t = 0; t < H->nt; ++t) {
        B->tri[t] = t;
        float mn[3], mx[3];
        tri_bounds(H, t, mn, mx);
        for (int k = 0; k < 3; ++k) g_cent[t * 3 + k] = 0.5f * (mn[k] + mx[k]);
    }
    int stack[128], sp = 0;
    B->nn = 1;
    B->node[0].first = 0; B->node[0].count = (int)H->nt;
    stack[sp++] = 0;
    while (sp) {
        Node *nd = &B->node[stack[--sp]];
        for (int k = 0; k < 3; ++k) { nd->mn[k] = FLT_MAX; nd->mx[k] = -FLT_MAX; }
        float cmn[3] = { FLT_MAX, FLT_MAX, FLT_MAX }, cmx[3] = { -FLT_MAX, -FLT_MAX, -FLT_MAX };
        for (int i = 0; i < nd->count; ++i) {
            unsigned t = B->tri[nd->first + i];
            float mn[3], mx[3];
            tri_bounds(H, t, mn, mx);
            for (int k = 0; k < 3; ++k) {
                nd->mn[k] = fminf(nd->mn[k], mn[k]); nd->mx[k] = fmaxf(nd->mx[k], mx[k]);
                cmn[k] = fminf(cmn[k], g_cent[t * 3 + k]); cmx[k] = fmaxf(cmx[k], g_cent[t * 3 + k]);
            }
        }
        if (nd->count <= 4) continue;
        g_axis = cmx[0] - cmn[0] > cmx[1] - cmn[1] ? 0 : 1;
        if (cmx[2] - cmn[2] > cmx[g_axis] - cmn[g_axis]) g_axis = 2;
        if (cmx[g_axis] - cmn[g_axis] <= 0.0f) continue;
        qsort(B->tri + nd->first, (size_t)nd->count, sizeof(unsigned), cmp_cent);
        int half = nd->count / 2, l = B->nn;
        B->nn += 2;
        B->node[l].first = nd->first; B->node[l].count = half;
        B->node[l + 1].first = nd->first + half; B->node[l + 1].count = nd->count - half;
        nd->left = l; nd->count = 0;
        if (sp + 2 > 128) die("BVH too deep", NULL);
        stack[sp++] = l; stack[sp++] = l + 1;
    }
    free(g_cent);
}

static int slab(const Node *nd, v3 o, v3 inv, float t0, float t1) {
    const float *oo = &o.x, *iv = &inv.x;
    for (int k = 0; k < 3; ++k) {
        float a = (nd->mn[k] - oo[k]) * iv[k], b = (nd->mx[k] - oo[k]) * iv[k];
        if (a > b) { float c = a; a = b; b = c; }
        t0 = fmaxf(t0, a); t1 = fminf(t1, b);
        if (t0 > t1) return 0;
    }
    return 1;
}

/* The hit along o + t d with t in [t0, t1] nearest t = 0 (any: the first one found; facing: only surfaces
 * whose outside looks along d, so a thin sheet's far side isn't taken for its near one; -1: only those that look back at it). */
typedef struct Hit { int tri; float t, b1, b2; } Hit;
static Hit bvh_cast(const Bvh *B, v3 o, v3 d, float t0, float t1, int any, int facing) {
    Hit h = { -1, FLT_MAX, 0, 0 };
    v3 inv = V3(1.0f / (fabsf(d.x) > 1e-12f ? d.x : 1e-12f), 1.0f / (fabsf(d.y) > 1e-12f ? d.y : 1e-12f), 1.0f / (fabsf(d.z) > 1e-12f ? d.z : 1e-12f));
    int stack[128], sp = 0;
    stack[sp++] = 0;
    const High *H = B->H;
    while (sp) {
        const Node *nd = &B->node[stack[--sp]];
        float lo = t0, hi = t1;
        if (h.tri >= 0) { lo = fmaxf(lo, -fabsf(h.t)); hi = fminf(hi, fabsf(h.t)); }
        if (!slab(nd, o, inv, lo, hi)) continue;
        if (nd->count == 0) { stack[sp++] = nd->left; stack[sp++] = nd->left + 1; continue; }
        for (int i = 0; i < nd->count; ++i) {
            unsigned t = B->tri[nd->first + i];
            v3 a = H->p[H->ix[t * 3]], b = H->p[H->ix[t * 3 + 1]], c = H->p[H->ix[t * 3 + 2]];
            v3 e1 = sub(b, a), e2 = sub(c, a), pv = cross(d, e2);
            float det = dot(e1, pv);
            if (fabsf(det) < 1e-14f || (float)facing * det > 0.0f) continue;   /* det = -d . (e1 x e2) */
            float id = 1.0f / det;
            v3 tv = sub(o, a);
            float u = dot(tv, pv) * id;
            if (u < 0.0f || u > 1.0f) continue;
            v3 qv = cross(tv, e1);
            float v = dot(d, qv) * id;
            if (v < 0.0f || u + v > 1.0f) continue;
            float tt = dot(e2, qv) * id;
            if (tt < t0 || tt > t1 || fabsf(tt) >= fabsf(h.t)) continue;
            h.tri = (int)t; h.t = tt; h.b1 = u; h.b2 = v;
            if (any) return h;
        }
    }
    return h;
}

/* ----------------------------------------------------------- the shape --- */

typedef struct Low { v3 *p, *n; float (*uv)[2]; size_t nv; unsigned *ix; size_t ni; } Low;

/* A sheet with two sides at one place (a panel's faces back to back) welds into something with no edges of its own, which
 * the collapses may then fold away whole at no cost. So a vertex whose faces look opposite ways becomes one for each side,
 * and each sheet keeps its border. Only for a file built of such sheets (--sheets): a scan's noise has faces opposed all
 * over, and torn apart at them it simplifies far worse. p has room for twice nv; returns the vertices. */
static int g_sheets;   /* --sheets */
static float g_flat = -2.0f;   /* --flat's cosine */
static size_t split_sides(v3 *p, size_t nv, unsigned *ix, size_t ni) {
    v3 *side = (v3 *)calloc(nv, sizeof(v3));
    unsigned *back = (unsigned *)calloc(nv, sizeof(unsigned));
    if (!side || !back) die("out of memory", NULL);
    const size_t first = nv;
    for (size_t t = 0; t + 2 < ni; t += 3) {
        v3 n = cross(sub(p[ix[t + 1]], p[ix[t]]), sub(p[ix[t + 2]], p[ix[t]]));
        if (len(n) < 1e-14f) continue;
        n = norm(n);
        for (int c = 0; c < 3; ++c) {
            unsigned v = ix[t + c];
            if (dot(side[v], side[v]) == 0.0f) side[v] = n;
            else if (dot(side[v], n) < -0.5f) {
                if (!back[v]) { back[v] = (unsigned)nv; p[nv++] = p[v]; }
                ix[t + c] = back[v];
            }
        }
    }
    if (nv > first) printf("  %zu vertices have two sides\n", nv - first);
    free(side); free(back);
    return nv;
}

/* The shape alone, simplified: positions welded, clustered down if the
 * collapses can't get there on their own (the islands' borders hold them), then collapsed. */
static void simplify_shape(const High *H, size_t tris, v3 **outP, size_t *outNv, unsigned **outIx, size_t *outNi) {
    unsigned *remap = (unsigned *)xmalloc(sizeof(unsigned) * H->nv);
    size_t nv = meshopt_generateVertexRemap(remap, H->ix, H->nt * 3, H->p, H->nv, sizeof(v3));
    v3 *p = (v3 *)xmalloc(sizeof(v3) * nv * 2);
    unsigned *ix = (unsigned *)xmalloc(sizeof(unsigned) * H->nt * 3), *tmp = (unsigned *)xmalloc(sizeof(unsigned) * H->nt * 3);
    meshopt_remapVertexBuffer(p, H->p, H->nv, sizeof(v3), remap);
    meshopt_remapIndexBuffer(ix, H->ix, H->nt * 3, remap);
    free(remap);
    if (g_sheets) nv = split_sides(p, nv, ix, H->nt * 3);
    size_t ni = H->nt * 3, target = tris * 3;
    float err = 0.0f;
    size_t n = meshopt_simplify(tmp, ix, ni, &p[0].x, nv, sizeof(v3), target, FLT_MAX, 0, &err);
    printf("  collapsed %zu -> %zu triangles (error %.4f)\n", ni / 3, n / 3, err);
    if (n > target * 5 / 4) {
        n = meshopt_simplifySloppy(tmp, ix, ni, &p[0].x, nv, sizeof(v3), NULL, target * 3, FLT_MAX, &err);
        printf("  clustered to %zu triangles (error %.4f)\n", n / 3, err);
        memcpy(ix, tmp, sizeof(unsigned) * n);
        ni = n;
        n = meshopt_simplify(tmp, ix, ni, &p[0].x, nv, sizeof(v3), target, FLT_MAX, 0, &err);
        printf("  collapsed to %zu triangles (error %.4f)\n", n / 3, err);
    }
    memcpy(ix, tmp, sizeof(unsigned) * n);
    free(tmp);
    ni = n;
    remap = (unsigned *)xmalloc(sizeof(unsigned) * nv);
    size_t used = meshopt_optimizeVertexFetchRemap(remap, ix, ni, nv);
    v3 *q = (v3 *)xmalloc(sizeof(v3) * used);
    meshopt_remapVertexBuffer(q, p, nv, sizeof(v3), remap);
    meshopt_remapIndexBuffer(ix, ix, ni, remap);
    free(remap); free(p);
    *outP = q; *outNv = used; *outIx = ix; *outNi = ni;
}

/* Smooth normals, split at creases sharper than `crease` degrees: each corner
 * averages the faces round its vertex that lie within the crease of its own. */
static void crease_normals(const v3 *p, size_t nv, const unsigned *ix, size_t ni, float crease, Low *L) {
    size_t nt = ni / 3;
    v3 *fn = (v3 *)xmalloc(sizeof(v3) * nt);
    for (size_t t = 0; t < nt; ++t) fn[t] = cross(sub(p[ix[t * 3 + 1]], p[ix[t * 3]]), sub(p[ix[t * 3 + 2]], p[ix[t * 3]]));   /* area-weighted */
    /* the faces round each vertex */
    int *cnt = (int *)calloc(nv + 1, sizeof(int)), *list = (int *)xmalloc(sizeof(int) * ni);
    for (size_t i = 0; i < ni; ++i) cnt[ix[i] + 1]++;
    for (size_t v = 0; v < nv; ++v) cnt[v + 1] += cnt[v];
    int *fill = (int *)xmalloc(sizeof(int) * nv);
    memcpy(fill, cnt, sizeof(int) * nv);
    for (size_t i = 0; i < ni; ++i) list[fill[ix[i]]++] = (int)(i / 3);
    free(fill);
    float cc = cosf(crease * 3.14159265f / 180.0f);
    L->p = (v3 *)xmalloc(sizeof(v3) * ni);
    L->n = (v3 *)xmalloc(sizeof(v3) * ni);
    L->ix = (unsigned *)xmalloc(sizeof(unsigned) * ni);
    L->nv = 0; L->ni = ni;
    for (size_t i = 0; i < ni; ++i) {
        size_t t = i / 3;
        unsigned v = ix[i];
        v3 own = norm(fn[t]), s = V3(0, 0, 0);
        for (int k = cnt[v]; k < cnt[v + 1]; ++k)
            if (dot(norm(fn[list[k]]), own) >= cc) s = add(s, fn[list[k]]);
        L->p[L->nv] = p[v];
        L->n[L->nv] = norm(s);
        L->ix[i] = (unsigned)L->nv++;
    }
    free(cnt); free(list); free(fn);
    /* weld the corners that came out alike */
    typedef struct PN { v3 p, n; } PN;
    PN *pn = (PN *)xmalloc(sizeof(PN) * L->nv);
    for (size_t i = 0; i < L->nv; ++i) { pn[i].p = L->p[i]; pn[i].n = L->n[i]; }
    unsigned *remap = (unsigned *)xmalloc(sizeof(unsigned) * L->nv);
    size_t u = meshopt_generateVertexRemap(remap, L->ix, ni, pn, L->nv, sizeof(PN));
    PN *w = (PN *)xmalloc(sizeof(PN) * u);
    meshopt_remapVertexBuffer(w, pn, L->nv, sizeof(PN), remap);
    meshopt_remapIndexBuffer(L->ix, L->ix, ni, remap);
    for (size_t i = 0; i < u; ++i) { L->p[i] = w[i].p; L->n[i] = w[i].n; }
    L->nv = u;
    free(pn); free(w); free(remap);
}

/* A new atlas for the simplified shape: its levels side by side, each at its share of the first's density. */
#define MAX_LODS 3
static const float LOD_DENSITY[MAX_LODS] = { 1.0f, 0.5f, 0.25f };
static void unwrap(Low *lod, int nlod, int size, int padding, float maxCost) {
    xatlasAtlas *atlas = xatlasCreate();
    v3 *scaled[MAX_LODS] = { NULL };
    for (int k = 0; k < nlod; ++k) {
        const Low *L = &lod[k];
        scaled[k] = (v3 *)xmalloc(sizeof(v3) * L->nv);
        for (size_t i = 0; i < L->nv; ++i) scaled[k][i] = mul(L->p[i], LOD_DENSITY[k]);
        xatlasMeshDecl md;
        xatlasMeshDeclInit(&md);
        md.vertexPositionData = scaled[k]; md.vertexPositionStride = sizeof(v3);
        md.vertexNormalData = L->n; md.vertexNormalStride = sizeof(v3);
        md.vertexCount = (uint32_t)L->nv;
        md.indexData = L->ix; md.indexCount = (uint32_t)L->ni; md.indexFormat = XATLAS_INDEX_FORMAT_UINT32;
        if (xatlasAddMesh(atlas, &md, (uint32_t)nlod) != XATLAS_ADD_MESH_ERROR_SUCCESS) die("xatlas won't take the mesh", NULL);
    }
    xatlasChartOptions co;
    xatlasChartOptionsInit(&co);
    if (maxCost > 0.0f) co.maxCost = maxCost;
    xatlasComputeCharts(atlas, &co);
    /* packed at a density that fills `size`, which xatlas can overshoot: then again, a little sparser */
    xatlasPackOptions po;
    xatlasPackOptionsInit(&po);
    po.resolution = (uint32_t)size;
    po.padding = (uint32_t)padding;
    po.bilinear = true;
    po.bruteForce = true;
    xatlasPackCharts(atlas, &po);
    for (int tries = 0; tries < 8 && (atlas->width > (uint32_t)size || atlas->height > (uint32_t)size); ++tries) {
        float big = (float)(atlas->width > atlas->height ? atlas->width : atlas->height);
        po.texelsPerUnit = atlas->texelsPerUnit * (float)size / big * 0.98f;
        po.resolution = 0;   /* one atlas, as big as it takes */
        xatlasPackCharts(atlas, &po);
    }
    /* the texture coordinates are in texels of the whole map, which is `size` square */
    atlas->width = atlas->height = (uint32_t)size;
    if (atlas->atlasCount != 1) die("the charts didn't fit one atlas", NULL);
    printf("  atlas: %u charts, %ux%u, %.0f%% used, %.0f texels a metre\n", atlas->chartCount, atlas->width, atlas->height,
           atlas->utilization[0] * 100.0f, atlas->texelsPerUnit);
    for (int k = 0; k < nlod; ++k) {
        Low *L = &lod[k];
        const xatlasMesh *m = &atlas->meshes[k];
        v3 *p = (v3 *)xmalloc(sizeof(v3) * m->vertexCount), *n = (v3 *)xmalloc(sizeof(v3) * m->vertexCount);
        float (*uv)[2] = (float (*)[2])xmalloc(sizeof(float) * 2 * m->vertexCount);
        for (uint32_t i = 0; i < m->vertexCount; ++i) {
            const xatlasVertex *v = &m->vertexArray[i];
            p[i] = L->p[v->xref]; n[i] = L->n[v->xref];
            uv[i][0] = v->uv[0] / (float)atlas->width;
            uv[i][1] = v->uv[1] / (float)atlas->height;
        }
        free(L->p); free(L->n);
        L->p = p; L->n = n; L->uv = uv; L->nv = m->vertexCount;
        if (m->indexCount != L->ni) die("xatlas changed the triangles", NULL);
        for (uint32_t i = 0; i < m->indexCount; ++i) L->ix[i] = m->indexArray[i];
        if (nlod > 1) printf("  level %d: %zu triangles, %zu vertices\n", k, L->ni / 3, L->nv);
        free(scaled[k]);
    }
    xatlasDestroy(atlas);
}

/* ----------------------------------------------------------------- bake --- */

/* A triangle's texture frame: T along +u, B along -v (image up), made square to n. */
static void frame(v3 p0, v3 p1, v3 p2, const float *t0, const float *t1, const float *t2, v3 n, v3 *T, v3 *B) {
    v3 e1 = sub(p1, p0), e2 = sub(p2, p0);
    float du1 = t1[0] - t0[0], dv1 = t1[1] - t0[1], du2 = t2[0] - t0[0], dv2 = t2[1] - t0[1];
    float det = du1 * dv2 - du2 * dv1;
    if (fabsf(det) < 1e-20f) det = 1e-20f;
    v3 dpdu = mul(sub(mul(e1, dv2), mul(e2, dv1)), 1.0f / det);
    v3 dpdv = mul(sub(mul(e2, du1), mul(e1, du2)), 1.0f / det);
    v3 t = norm(sub(dpdu, mul(n, dot(n, dpdu))));
    float hand = dot(cross(n, t), mul(dpdv, -1.0f)) < 0.0f ? -1.0f : 1.0f;
    *T = t;
    *B = mul(cross(n, t), hand);
}

typedef struct Sample { float albedo[3], rough, metal, occ; v3 n; } Sample;

/* What the original's surface is at triangle t, barycentrics (b1, b2): its maps there, its normal mapped. */
static Sample surface(const High *H, int t, float b1, float b2) {
    Sample s;
    const unsigned *ix = &H->ix[t * 3];
    float b0 = 1.0f - b1 - b2;
    float u = b0 * H->uv[ix[0]][0] + b1 * H->uv[ix[1]][0] + b2 * H->uv[ix[2]][0];
    float v = b0 * H->uv[ix[0]][1] + b1 * H->uv[ix[1]][1] + b2 * H->uv[ix[2]][1];
    const Mat *M = &H->mats[H->mat[t]];
    float c[3];
    sample(&M->albedo, u, v, c, 1);
    for (int k = 0; k < 3; ++k) s.albedo[k] = (c[0] < 0.0f ? 1.0f : c[k]) * M->baseFactor[k];
    sample(&M->mr, u, v, c, 0);
    s.rough = (c[0] < 0.0f ? 1.0f : c[1]) * M->roughF;
    s.metal = (c[0] < 0.0f ? 1.0f : c[2]) * M->metalF;
    sample(&M->ao, u, v, c, 0);
    s.occ = c[0] < 0.0f ? 1.0f : c[0];
    v3 n = norm(add(add(mul(H->n[ix[0]], b0), mul(H->n[ix[1]], b1)), mul(H->n[ix[2]], b2)));
    v3 fn = norm(cross(sub(H->p[ix[1]], H->p[ix[0]]), sub(H->p[ix[2]], H->p[ix[0]])));
    if (dot(n, fn) < g_flat) n = fn;
    sample(&M->normal, u, v, c, 0);
    if (c[0] >= 0.0f) {
        v3 T, B;
        frame(H->p[ix[0]], H->p[ix[1]], H->p[ix[2]], H->uv[ix[0]], H->uv[ix[1]], H->uv[ix[2]], n, &T, &B);
        v3 tn = V3((c[0] * 2.0f - 1.0f) * M->normalScale, (c[1] * 2.0f - 1.0f) * M->normalScale, c[2] * 2.0f - 1.0f);
        n = norm(add(add(mul(T, tn.x), mul(B, tn.y)), mul(n, tn.z)));
    }
    s.n = n;
    return s;
}

static uint32_t hash32(uint32_t x) {
    x ^= x >> 16; x *= 0x7feb352dU; x ^= x >> 15; x *= 0x846ca68bU; x ^= x >> 16;
    return x;
}

/* How open the hemisphere over p (normal n) is: rays at it from the original's surface, and the floor's. */
static float occlusion_from(const Bvh *B, v3 p, v3 n, int rays, float reach, int floor_, uint32_t seed, float clear) {
    if (rays <= 0) return 1.0f;
    v3 t = norm(fabsf(n.y) < 0.9f ? cross(n, V3(0, 1, 0)) : cross(n, V3(1, 0, 0))), b = cross(n, t);
    int open = 0;
    v3 o = add(p, mul(n, clear));
    for (int r = 0; r < rays; ++r) {
        float u1 = ((r + (hash32(seed + r * 2u) & 0xFFFF) / 65536.0f)) / rays;   /* stratified in the elevation */
        float u2 = (hash32(seed * 7u + r * 2u + 1u) & 0xFFFFFF) / 16777216.0f;
        float rr = sqrtf(u1), phi = 6.2831853f * u2;
        v3 d = norm(add(add(mul(t, rr * cosf(phi)), mul(b, rr * sinf(phi))), mul(n, sqrtf(fmaxf(0.0f, 1.0f - u1)))));
        if (floor_ && d.y < 0.0f && -o.y / d.y < reach) continue;   /* the ground it stands on */
        if (bvh_cast(B, o, d, 0.0f, reach, 1, g_sheets ? -1 : 0).tri < 0) open++;
    }
    return (float)open / rays;
}
/* Of a warped panel with two sides at one place, cut into triangles two ways, one side stands a few millimetres out of the other in
 * places: there the rays start clear of it, and the more open of the two answers holds. And only a surface's outside stands in a
 * ray's way: a side turned from it is the panel's own other face. */
static float occlusion(const Bvh *B, v3 p, v3 n, int rays, float reach, int floor_, uint32_t seed) {
    float open = occlusion_from(B, p, n, rays, reach, floor_, seed, reach * 0.004f);
    return g_sheets ? fmaxf(open, occlusion_from(B, p, n, rays, reach, floor_, seed, 0.004f)) : open;
}

/* The share of the original's exposed surface that a level has lost: points spread evenly over it by area, those open to
 * the air, with nothing of the level within `reach` of them along their normal. The simplifier's own error doesn't see a
 * whole panel go. Where it was lost most, on stdout. */
static float lost_surface(const High *H, const Bvh *B, const Low *L, float reach, float aoReach) {
    High G;
    memset(&G, 0, sizeof(G));
    G.p = L->p; G.n = L->n; G.uv = L->uv; G.nv = L->nv; G.ix = L->ix; G.nt = L->ni / 3;
    Bvh C;
    bvh_build(&C, &G);
    double area = 0.0;
    for (size_t t = 0; t < H->nt; ++t) area += len(cross(sub(H->p[H->ix[t * 3 + 1]], H->p[H->ix[t * 3]]), sub(H->p[H->ix[t * 3 + 2]], H->p[H->ix[t * 3]])));
    const int N = 40000;
    double step = area / N, at = 0.5 * step, run = 0.0;
    int seen = 0, lost = 0;
    v3 sum = V3(0, 0, 0);
    for (size_t t = 0; t < H->nt; ++t) {
        v3 a = H->p[H->ix[t * 3]], b = H->p[H->ix[t * 3 + 1]], c = H->p[H->ix[t * 3 + 2]], n = cross(sub(b, a), sub(c, a));
        run += len(n);
        for (; at < run; at += step) {
            uint32_t h = hash32((uint32_t)(seen + lost * 7 + t * 31) + (uint32_t)(at / step) * 2654435761u);
            float u = (h & 0xFFFF) / 65536.0f, v = (h >> 16) / 65536.0f;
            if (u + v > 1.0f) { u = 1.0f - u; v = 1.0f - v; }
            v3 p = add(a, add(mul(sub(b, a), u), mul(sub(c, a), v))), nn = norm(n);
            if (occlusion(B, p, nn, 16, aoReach, 0, h) < 0.2f) continue;
            seen++;
            if (bvh_cast(&C, p, nn, -reach, reach, 1, 0).tri < 0) { lost++; sum = add(sum, p); }
        }
    }
    free(C.node); free(C.tri);
    float share = seen ? (float)lost / seen : 0.0f;
    if (lost) printf("  lost %.2f%% of the exposed surface (within %.0f mm), about (%.2f, %.2f, %.2f)\n", share * 100.0f, reach * 1000.0f, sum.x / lost, sum.y / lost, sum.z / lost);
    else printf("  lost 0.00%% of the exposed surface\n");
    return share;
}

/* The maps being baked; emis (--glow) is NULL unless asked for: R the figures
 * lit on the model's left half (x < 0), G those on its right, on its front
 * (z >= glowZ) inside its frame (|x| <= glowX, glowY0 <= y <= glowY1): a
 * signal head's hand and walking man. */
typedef struct Out { int size; float *albedo, *orm, *nrm, *emis; float glowZ, glowX, glowY0, glowY1; unsigned char *mask; } Out;

/* Bakes every texel the low mesh covers: ss x ss samples a texel, each cast
 * along the low surface's normal into the original, from `reach` out to `reach` in. */
static void bake(const Low *L, const High *H, const Bvh *B, Out *O, float reach, int aoRays, float aoReach, int floor_) {
    int S = O->size;
    const int ss = 2;
    int nt = (int)(L->ni / 3), t;
    long missed = 0, hit = 0;
#pragma omp parallel for schedule(dynamic, 4) reduction(+ : missed, hit)
    for (t = 0; t < nt; ++t) {
        const unsigned *ix = &L->ix[t * 3];
        float px[3], py[3];
        for (int k = 0; k < 3; ++k) { px[k] = L->uv[ix[k]][0] * S; py[k] = L->uv[ix[k]][1] * S; }
        float area = (px[1] - px[0]) * (py[2] - py[0]) - (px[2] - px[0]) * (py[1] - py[0]);
        if (fabsf(area) < 1e-12f) continue;
        v3 fnrm = norm(cross(sub(L->p[ix[1]], L->p[ix[0]]), sub(L->p[ix[2]], L->p[ix[0]])));
        int x0 = (int)floorf(fminf(px[0], fminf(px[1], px[2]))) - 1, x1 = (int)ceilf(fmaxf(px[0], fmaxf(px[1], px[2]))) + 1;
        int y0 = (int)floorf(fminf(py[0], fminf(py[1], py[2]))) - 1, y1 = (int)ceilf(fmaxf(py[0], fmaxf(py[1], py[2]))) + 1;
        if (x0 < 0) x0 = 0;
        if (y0 < 0) y0 = 0;
        if (x1 > S - 1) x1 = S - 1;
        if (y1 > S - 1) y1 = S - 1;
        for (int y = y0; y <= y1; ++y)
            for (int x = x0; x <= x1; ++x) {
                float acc[3] = { 0, 0, 0 }, rough = 0, metal = 0, occ = 0, glow[2] = { 0, 0 };
                v3 nacc = V3(0, 0, 0);
                int got = 0, inside = 0;
                for (int sj = 0; sj < ss; ++sj)
                    for (int si = 0; si < ss; ++si) {
                        float sx = x + (si + 0.5f) / ss, sy = y + (sj + 0.5f) / ss;
                        float w1 = ((px[2] - px[0]) * (sy - py[0]) - (py[2] - py[0]) * (sx - px[0])) / -area;
                        float w2 = ((px[1] - px[0]) * (sy - py[0]) - (py[1] - py[0]) * (sx - px[0])) / area;
                        float w0 = 1.0f - w1 - w2;
                        /* a little past the edges too, so the charts' borders are filled */
                        const float e = -0.02f;
                        if (w0 < e || w1 < e || w2 < e) continue;
                        inside++;
                        v3 P = add(add(mul(L->p[ix[0]], w0), mul(L->p[ix[1]], w1)), mul(L->p[ix[2]], w2));
                        v3 N = norm(add(add(mul(L->n[ix[0]], w0), mul(L->n[ix[1]], w1)), mul(L->n[ix[2]], w2)));
                        Hit h = bvh_cast(B, P, N, -reach, reach, 0, 1);
                        if (h.tri < 0) h = bvh_cast(B, P, fnrm, -reach, reach, 0, 1);
                        if (h.tri < 0) h = bvh_cast(B, P, N, -reach, reach, 0, 0);
                        if (h.tri < 0) h = bvh_cast(B, P, fnrm, -reach, reach, 0, 0);
                        if (h.tri < 0) continue;
                        Sample s = surface(H, h.tri, h.b1, h.b2);
                        v3 T, Bt;
                        frame(L->p[ix[0]], L->p[ix[1]], L->p[ix[2]], L->uv[ix[0]], L->uv[ix[1]], L->uv[ix[2]], N, &T, &Bt);
                        v3 tn = V3(dot(s.n, T), dot(s.n, Bt), dot(s.n, N));
                        if (tn.z < 0.05f) { tn.z = 0.05f; tn = norm(tn); }   /* faces the surface's way, however the original folds */
                        for (int k = 0; k < 3; ++k) acc[k] += s.albedo[k];
                        rough += s.rough; metal += s.metal;
                        nacc = add(nacc, tn);
                        if (O->emis && N.z > 0.6f && P.z >= O->glowZ && fabsf(P.x) <= O->glowX && P.y >= O->glowY0 && P.y <= O->glowY1) {
                            /* pale, unsaturated print on the front: the figures (the frame is saturated yellow, the panel black) */
                            float hi = fmaxf(s.albedo[0], fmaxf(s.albedo[1], s.albedo[2])), lo = fminf(s.albedo[0], fminf(s.albedo[1], s.albedo[2]));
                            float lum = 0.2126f * s.albedo[0] + 0.7152f * s.albedo[1] + 0.0722f * s.albedo[2];
                            if (lum > 0.08f && (hi - lo) < 0.45f * hi) glow[P.x < 0.0f ? 0 : 1] += 1.0f;
                        }
                        if (got == 0) {
                            const unsigned *hx = &H->ix[h.tri * 3];
                            float b0 = 1.0f - h.b1 - h.b2;
                            v3 hp = add(add(mul(H->p[hx[0]], b0), mul(H->p[hx[1]], h.b1)), mul(H->p[hx[2]], h.b2));
                            v3 hn = norm(cross(sub(H->p[hx[1]], H->p[hx[0]]), sub(H->p[hx[2]], H->p[hx[0]])));
                            if (dot(hn, N) < 0.0f) hn = mul(hn, -1.0f);
                            occ = s.occ * occlusion(B, hp, hn, aoRays, aoReach, floor_, (uint32_t)(y * S + x) * 2654435761u);
                        }
                        got++;
                    }
                if (!inside) continue;
                if (!got) { missed++; continue; }
                hit++;
                size_t o = (size_t)y * S + x;
                /* the texel's own triangle wins over a neighbour's skirt: only fill what's empty or less covered */
                if (O->mask[o] >= (unsigned char)got) continue;
                O->mask[o] = (unsigned char)got;
                for (int k = 0; k < 3; ++k) O->albedo[o * 3 + k] = acc[k] / got;
                O->orm[o * 3 + 0] = occ;
                O->orm[o * 3 + 1] = rough / got;
                O->orm[o * 3 + 2] = metal / got;
                v3 n = norm(nacc);
                O->nrm[o * 3 + 0] = n.x; O->nrm[o * 3 + 1] = n.y; O->nrm[o * 3 + 2] = n.z;
                if (O->emis) { O->emis[o * 3] = glow[0] / got; O->emis[o * 3 + 1] = glow[1] / got; O->emis[o * 3 + 2] = 0.0f; }
            }
    }
    printf("  baked %ld texels (%ld found nothing within %.3f m)\n", hit, missed, reach);
}

/* Grows the baked texels outwards over the empty ones, so filtering and mipmaps
 * don't bleed the background in at the charts' edges. */
static void dilate(Out *O) {
    int S = O->size;
    unsigned char *m = O->mask, *nm = (unsigned char *)xmalloc((size_t)S * S);
    for (int it = 0; it < 64; ++it) {
        memcpy(nm, m, (size_t)S * S);
        int grew = 0;
        for (int y = 0; y < S; ++y)
            for (int x = 0; x < S; ++x) {
                size_t o = (size_t)y * S + x;
                if (m[o]) continue;
                float a[11] = { 0 };
                int n = 0;
                for (int dy = -1; dy <= 1; ++dy)
                    for (int dx = -1; dx <= 1; ++dx) {
                        int xx = x + dx, yy = y + dy;
                        if (xx < 0 || yy < 0 || xx >= S || yy >= S) continue;
                        size_t q = (size_t)yy * S + xx;
                        if (!m[q]) continue;
                        for (int k = 0; k < 3; ++k) { a[k] += O->albedo[q * 3 + k]; a[3 + k] += O->orm[q * 3 + k]; a[6 + k] += O->nrm[q * 3 + k]; }
                        if (O->emis) for (int k = 0; k < 2; ++k) a[9 + k] += O->emis[q * 3 + k];
                        n++;
                    }
                if (!n) continue;
                for (int k = 0; k < 3; ++k) { O->albedo[o * 3 + k] = a[k] / n; O->orm[o * 3 + k] = a[3 + k] / n; O->nrm[o * 3 + k] = a[6 + k] / n; }
                if (O->emis) for (int k = 0; k < 2; ++k) O->emis[o * 3 + k] = a[9 + k] / n;
                nm[o] = 1;
                grew = 1;
            }
        memcpy(m, nm, (size_t)S * S);
        if (!grew) break;
    }
    /* whatever is left: flat, mid grey */
    for (size_t o = 0; o < (size_t)S * S; ++o)
        if (!m[o]) {
            for (int k = 0; k < 3; ++k) O->albedo[o * 3 + k] = 0.2f;
            O->orm[o * 3] = 1.0f; O->orm[o * 3 + 1] = 0.8f; O->orm[o * 3 + 2] = 0.0f;
            O->nrm[o * 3] = 0.0f; O->nrm[o * 3 + 1] = 0.0f; O->nrm[o * 3 + 2] = 1.0f;
        }
    free(nm);
}

static void write_maps(const Out *O, const char *dir) {
    int S = O->size;
    unsigned char *px = (unsigned char *)xmalloc((size_t)S * S * 3);
    char path[1200];
    make_dir(dir);
    for (size_t i = 0; i < (size_t)S * S * 3; ++i) px[i] = to_byte(linear_to_srgb(O->albedo[i]));
    snprintf(path, sizeof(path), "%s/albedo.png", dir);
    if (!stbi_write_png(path, S, S, 3, px, S * 3)) die("can't write", path);
    for (size_t i = 0; i < (size_t)S * S; ++i) {
        v3 n = norm(V3(O->nrm[i * 3], O->nrm[i * 3 + 1], O->nrm[i * 3 + 2]));
        px[i * 3] = to_byte(n.x * 0.5f + 0.5f); px[i * 3 + 1] = to_byte(n.y * 0.5f + 0.5f); px[i * 3 + 2] = to_byte(n.z * 0.5f + 0.5f);
    }
    snprintf(path, sizeof(path), "%s/normal.png", dir);
    if (!stbi_write_png(path, S, S, 3, px, S * 3)) die("can't write", path);
    for (size_t i = 0; i < (size_t)S * S * 3; ++i) px[i] = to_byte(O->orm[i]);
    snprintf(path, sizeof(path), "%s/orm.png", dir);
    if (!stbi_write_png(path, S, S, 3, px, S * 3)) die("can't write", path);
    if (O->emis) {
        for (size_t i = 0; i < (size_t)S * S * 3; ++i) px[i] = to_byte(O->emis[i]);
        snprintf(path, sizeof(path), "%s/emissive.png", dir);
        if (!stbi_write_png(path, S, S, 3, px, S * 3)) die("can't write", path);
    }
    printf("  wrote %s/{albedo,normal,orm%s}.png (%dx%d)\n", dir, O->emis ? ",emissive" : "", S, S);
    free(px);
}

/* ------------------------------------------------------------- preview --- */

/* Draws the low mesh with its baked maps, lit by one light, in an orthographic view. */
static void draw_view(unsigned char *rgb, float *zb, int W, int x0, int size, const Low *L, const Out *O,
                      v3 R, v3 U, v3 F, float cy, float half) {
    v3 light = norm(V3(0.4f, 0.8f, 0.6f));
    int S = O->size;
    for (size_t t = 0; t + 2 < L->ni; t += 3) {
        float sx[3], sy[3], sz[3];
        const unsigned *ix = &L->ix[t];
        for (int k = 0; k < 3; ++k) {
            v3 p = L->p[ix[k]];
            sx[k] = x0 + (dot(p, R) + half) / (2 * half) * size;
            sy[k] = (1.0f - (dot(p, U) - cy + half) / (2 * half)) * size;
            sz[k] = dot(p, F);
        }
        float area = (sx[1] - sx[0]) * (sy[2] - sy[0]) - (sx[2] - sx[0]) * (sy[1] - sy[0]);
        if (fabsf(area) < 1e-6f || area > 0.0f) continue;   /* seen from behind: culled, as the city does */
        int bx0 = (int)fmaxf((float)x0, floorf(fminf(sx[0], fminf(sx[1], sx[2])))), bx1 = (int)fminf((float)(x0 + size - 1), ceilf(fmaxf(sx[0], fmaxf(sx[1], sx[2]))));
        int by0 = (int)fmaxf(0.0f, floorf(fminf(sy[0], fminf(sy[1], sy[2])))), by1 = (int)fminf((float)(size - 1), ceilf(fmaxf(sy[0], fmaxf(sy[1], sy[2]))));
        v3 N0 = norm(cross(sub(L->p[ix[1]], L->p[ix[0]]), sub(L->p[ix[2]], L->p[ix[0]])));
        for (int y = by0; y <= by1; ++y)
            for (int x = bx0; x <= bx1; ++x) {
                float qx = x + 0.5f, qy = y + 0.5f;
                float w0 = ((sx[1] - qx) * (sy[2] - qy) - (sx[2] - qx) * (sy[1] - qy)) / area;
                float w1 = ((sx[2] - qx) * (sy[0] - qy) - (sx[0] - qx) * (sy[2] - qy)) / area;
                float w2 = 1.0f - w0 - w1;
                if (w0 < 0 || w1 < 0 || w2 < 0) continue;
                float z = w0 * sz[0] + w1 * sz[1] + w2 * sz[2];
                size_t o = (size_t)y * W + x;
                if (z <= zb[o]) continue;
                zb[o] = z;
                float u = w0 * L->uv[ix[0]][0] + w1 * L->uv[ix[1]][0] + w2 * L->uv[ix[2]][0];
                float v = w0 * L->uv[ix[0]][1] + w1 * L->uv[ix[1]][1] + w2 * L->uv[ix[2]][1];
                int tx = (int)(u * S), ty = (int)(v * S);
                tx = tx < 0 ? 0 : tx >= S ? S - 1 : tx; ty = ty < 0 ? 0 : ty >= S ? S - 1 : ty;
                size_t q = (size_t)ty * S + tx;
                v3 N = norm(add(add(mul(L->n[ix[0]], w0), mul(L->n[ix[1]], w1)), mul(L->n[ix[2]], w2)));
                if (dot(N, F) < 0.0f && dot(N0, F) < 0.0f) N = mul(N, -1.0f);
                v3 T, B;
                frame(L->p[ix[0]], L->p[ix[1]], L->p[ix[2]], L->uv[ix[0]], L->uv[ix[1]], L->uv[ix[2]], N, &T, &B);
                v3 n = norm(add(add(mul(T, O->nrm[q * 3]), mul(B, O->nrm[q * 3 + 1])), mul(N, O->nrm[q * 3 + 2])));
                float lit = (0.25f + 0.75f * fmaxf(0.0f, dot(n, light))) * (0.4f + 0.6f * O->orm[q * 3]);
                for (int k = 0; k < 3; ++k) rgb[o * 3 + k] = to_byte(linear_to_srgb(O->albedo[q * 3 + k] * lit * 1.6f));
            }
    }
}

static void preview(const char *path, const Low *lod, int nlod, const Out *O, const float mn[3], const float mx[3]) {
    const int S = 420, W = S * (3 + nlod);
    const Low *L = &lod[0];
    unsigned char *rgb = (unsigned char *)xmalloc((size_t)W * S * 3);
    float *zb = (float *)xmalloc(sizeof(float) * W * S);
    for (int i = 0; i < W * S; ++i) { zb[i] = -FLT_MAX; rgb[i * 3] = 40; rgb[i * 3 + 1] = 44; rgb[i * 3 + 2] = 52; }
    float ext = fmaxf(mx[0] - mn[0], fmaxf(mx[1] - mn[1], mx[2] - mn[2])) * 0.6f, cy = 0.5f * (mn[1] + mx[1]), s = 0.70710678f;
    draw_view(rgb, zb, W, 0, S, L, O, V3(1, 0, 0), V3(0, 1, 0), V3(0, 0, 1), cy, ext);        /* front */
    draw_view(rgb, zb, W, S, S, L, O, V3(0, 0, -1), V3(0, 1, 0), V3(1, 0, 0), cy, ext);       /* its right side */
    draw_view(rgb, zb, W, 2 * S, S, L, O, V3(1, 0, 0), V3(0, 0, -1), V3(0, 1, 0), 0.0f, ext); /* above, front at the foot */
    for (int k = 0; k < nlod; ++k)   /* three-quarters, each level */
        draw_view(rgb, zb, W, (3 + k) * S, S, &lod[k], O, V3(s, 0, -s), V3(-0.35f * s, 0.94f, -0.35f * s), V3(s * 0.94f, 0.35f, s * 0.94f), cy * 0.94f, ext);
    int bar = (int)(S / (2 * ext));   /* a metre, along the foot of the front view */
    for (int x = 10; x < 10 + bar && x < S; ++x)
        for (int y = S - 8; y < S - 5; ++y) { size_t o = (size_t)y * W + x; rgb[o * 3] = 255; rgb[o * 3 + 1] = 210; rgb[o * 3 + 2] = 0; }
    stbi_write_png(path, W, S, 3, rgb, W * 3);
    printf("  preview %s\n", path);
    free(rgb); free(zb);
}

/* ----------------------------------------------------------------- glb --- */

/* The model as a glTF 2.0 binary: a node and a mesh for each part, a mesh being one
 * indexed triangle primitive (POSITION and NORMAL float3, TEXCOORD_0 float2, uint16
 * indices); the materials are only names. A part wearing material 0 wears the
 * liveries too (KHR_materials_variants: variant k is material k). Anything that reads
 * glTF opens it. keep: the parts stay where the original has them; else the first is
 * stood on y = 0 and centred, which the simplified shape is a little short of. */
typedef struct Part { const char *name; const Low *L; int mat; } Part;
typedef struct Text { char *s; size_t n, cap; } Text;
static void put(Text *t, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    char one[2048];
    int k = vsnprintf(one, sizeof(one), fmt, ap);
    va_end(ap);
    if (k < 0 || k >= (int)sizeof(one)) die("the model's description is too long", NULL);
    if (t->n + (size_t)k + 8 > t->cap) {
        t->cap = (t->n + (size_t)k + 8) * 2;
        t->s = (char *)realloc(t->s, t->cap);
        if (!t->s) die("out of memory", NULL);
    }
    memcpy(t->s + t->n, one, (size_t)k + 1);
    t->n += (size_t)k;
}

static void write_glb(const char *path, const Part *part, int nparts, const char *const *mat, int nliv, int nmat, int keep) {
    size_t binLen = 0;
    for (int k = 0; k < nparts; ++k) {
        if (part[k].L->nv > 65535) die("too many vertices for 16-bit indices", NULL);
        binLen += (part[k].L->nv * 32 + part[k].L->ni * 2 + 3) & ~(size_t)3;
    }
    unsigned char *bin = (unsigned char *)calloc(binLen, 1);
    if (!bin) die("out of memory", NULL);
    float off[3] = { 0.0f, 0.0f, 0.0f };
    if (!keep) {
        float lo[3] = { FLT_MAX, FLT_MAX, FLT_MAX }, hi[3] = { -FLT_MAX, -FLT_MAX, -FLT_MAX };
        for (size_t i = 0; i < part[0].L->nv; ++i) {
            const float *q = &part[0].L->p[i].x;
            for (int k = 0; k < 3; ++k) { lo[k] = fminf(lo[k], q[k]); hi[k] = fmaxf(hi[k], q[k]); }
        }
        off[0] = -0.5f * (lo[0] + hi[0]); off[1] = -lo[1]; off[2] = -0.5f * (lo[2] + hi[2]);
    }
    Text nodes = { 0 }, list = { 0 }, meshes = { 0 }, views = { 0 }, acc = { 0 }, mats = { 0 }, variants = { 0 }, mappings = { 0 }, json = { 0 };
    for (int k = 0; k < nmat; ++k) put(&mats, "%s{\"name\":\"%s\"}", k ? "," : "", mat[k]);
    for (int k = 0; k < nliv; ++k) {
        put(&variants, "%s{\"name\":\"%s\"}", k ? "," : "", mat[k]);
        put(&mappings, "%s{\"material\":%d,\"variants\":[%d]}", k ? "," : "", k, k);
    }
    size_t at = 0;
    for (int k = 0; k < nparts; ++k) {
        const Low *L = part[k].L;
        size_t nv = L->nv, ni = L->ni, offN = at + nv * 12, offT = at + nv * 24, offI = at + nv * 32;
        float mn[3] = { FLT_MAX, FLT_MAX, FLT_MAX }, mx[3] = { -FLT_MAX, -FLT_MAX, -FLT_MAX };
        for (size_t i = 0; i < nv; ++i) {
            float p[3] = { L->p[i].x + off[0], L->p[i].y + off[1], L->p[i].z + off[2] }, n[3] = { L->n[i].x, L->n[i].y, L->n[i].z };
            memcpy(bin + at + i * 12, p, 12);
            memcpy(bin + offN + i * 12, n, 12);
            memcpy(bin + offT + i * 8, L->uv[i], 8);
            for (int q = 0; q < 3; ++q) { mn[q] = fminf(mn[q], p[q]); mx[q] = fmaxf(mx[q], p[q]); }
        }
        for (size_t i = 0; i < ni; ++i) { uint16_t x = (uint16_t)L->ix[i]; memcpy(bin + offI + i * 2, &x, 2); }
        const char *c = k ? "," : "";
        put(&list, "%s%d", c, k);
        put(&nodes, "%s{\"mesh\":%d,\"name\":\"%s\"}", c, k, part[k].name);
        put(&meshes, "%s{\"name\":\"%s\",\"primitives\":[{\"attributes\":{\"POSITION\":%d,\"NORMAL\":%d,\"TEXCOORD_0\":%d},\"indices\":%d,\"material\":%d",
            c, part[k].name, k * 4, k * 4 + 1, k * 4 + 2, k * 4 + 3, part[k].mat);
        if (nliv > 1 && part[k].mat == 0) put(&meshes, ",\"extensions\":{\"KHR_materials_variants\":{\"mappings\":[%s]}}", mappings.s);
        put(&meshes, "}]}");
        put(&views, "%s{\"buffer\":0,\"byteOffset\":%zu,\"byteLength\":%zu,\"target\":34962},{\"buffer\":0,\"byteOffset\":%zu,\"byteLength\":%zu,\"target\":34962},"
                    "{\"buffer\":0,\"byteOffset\":%zu,\"byteLength\":%zu,\"target\":34962},{\"buffer\":0,\"byteOffset\":%zu,\"byteLength\":%zu,\"target\":34963}",
            c, at, nv * 12, offN, nv * 12, offT, nv * 8, offI, ni * 2);
        put(&acc, "%s{\"bufferView\":%d,\"componentType\":5126,\"count\":%zu,\"type\":\"VEC3\",\"min\":[%.9g,%.9g,%.9g],\"max\":[%.9g,%.9g,%.9g]},"
                  "{\"bufferView\":%d,\"componentType\":5126,\"count\":%zu,\"type\":\"VEC3\"},{\"bufferView\":%d,\"componentType\":5126,\"count\":%zu,\"type\":\"VEC2\"},"
                  "{\"bufferView\":%d,\"componentType\":5123,\"count\":%zu,\"type\":\"SCALAR\"}",
            c, k * 4, nv, mn[0], mn[1], mn[2], mx[0], mx[1], mx[2], k * 4 + 1, nv, k * 4 + 2, nv, k * 4 + 3, ni);
        printf("  %s: %.3f x %.3f x %.3f m, foot at %.4f, %zu triangles, %zu vertices\n", part[k].name, mx[0] - mn[0], mx[1] - mn[1], mx[2] - mn[2], mn[1], ni / 3, nv);
        at += (nv * 32 + ni * 2 + 3) & ~(size_t)3;
    }
    put(&json, "{\"asset\":{\"version\":\"2.0\",\"generator\":\"NeonCity tools/model_pack.c\"},");
    if (nliv > 1) put(&json, "\"extensionsUsed\":[\"KHR_materials_variants\"],\"extensions\":{\"KHR_materials_variants\":{\"variants\":[%s]}},", variants.s);
    const char *const names[] = { "nodes", "meshes", "materials", "bufferViews", "accessors" };
    const Text *const lists[] = { &nodes, &meshes, &mats, &views, &acc };
    put(&json, "\"scene\":0,\"scenes\":[{\"nodes\":[%s]}],\"buffers\":[{\"byteLength\":%zu}]", list.s, binLen);
    for (int k = 0; k < 5; ++k) {
        put(&json, ",\"%s\":[", names[k]);
        for (size_t i = 0; i < lists[k]->n; i += 1024) put(&json, "%.1024s", lists[k]->s + i);
        put(&json, "]");
    }
    put(&json, "}");
    while (json.n % 4) put(&json, " ");
    FILE *f = fopen(path, "wb");
    if (!f) die("can't write", path);
    uint32_t hdr[3] = { 0x46546C67u, 2u, (uint32_t)(12 + 8 + json.n + 8 + binLen) };
    uint32_t jh[2] = { (uint32_t)json.n, 0x4E4F534Au }, bh[2] = { (uint32_t)binLen, 0x004E4942u };
    fwrite(hdr, 4, 3, f);
    fwrite(jh, 4, 2, f); fwrite(json.s, 1, json.n, f);
    fwrite(bh, 4, 2, f); fwrite(bin, 1, binLen, f);
    fclose(f);
    free(bin);
    free(nodes.s); free(list.s); free(meshes.s); free(views.s); free(acc.s); free(mats.s); free(variants.s); free(mappings.s); free(json.s);
    printf("  wrote %s\n", path);
}

/* ---------------------------------------------------------------- main --- */

typedef struct Shape { int sizeAxis; float sizeM, yaw, stretchY, stretchD; } Shape;

/* Turns, scales, stands on y = 0 centred, then stretches the original; its bounds into mn, mx. */
static void place(High *H, const Shape *S, float mn[3], float mx[3]) {
    float cs = cosf(S->yaw * 3.14159265f / 180.0f), sn = sinf(S->yaw * 3.14159265f / 180.0f);
    for (int k = 0; k < 3; ++k) { mn[k] = FLT_MAX; mx[k] = -FLT_MAX; }
    for (size_t i = 0; i < H->nv; ++i) {
        v3 p = H->p[i], n = H->n[i];
        H->p[i] = V3(cs * p.x + sn * p.z, p.y, -sn * p.x + cs * p.z);
        H->n[i] = V3(cs * n.x + sn * n.z, n.y, -sn * n.x + cs * n.z);
        const float *q = &H->p[i].x;
        for (int k = 0; k < 3; ++k) { mn[k] = fminf(mn[k], q[k]); mx[k] = fmaxf(mx[k], q[k]); }
    }
    float scale = S->sizeAxis >= 0 ? S->sizeM / (mx[S->sizeAxis] - mn[S->sizeAxis]) : 1.0f;
    v3 off = V3(-0.5f * (mn[0] + mx[0]), -mn[1], -0.5f * (mn[2] + mx[2]));
    for (int k = 0; k < 3; ++k) { mn[k] = FLT_MAX; mx[k] = -FLT_MAX; }
    for (size_t i = 0; i < H->nv; ++i) {
        v3 p = mul(add(H->p[i], off), scale);
        if (S->stretchD != 0.0f && p.y >= S->stretchY) p.y += S->stretchD;
        H->p[i] = p;
        const float *q = &p.x;
        for (int k = 0; k < 3; ++k) { mn[k] = fminf(mn[k], q[k]); mx[k] = fmaxf(mx[k], q[k]); }
    }
    printf("  size %.3f x %.3f x %.3f m (scale %.4f)\n", mx[0] - mn[0], mx[1] - mn[1], mx[2] - mn[2], scale);
}

/* Bakes one original's maps onto the low mesh into dir (and its preview, if asked). `slack`
 * widens the search for a livery's surface, which is the low mesh's original's only roughly. */
static void bake_maps(const Low *lod, int nlod, High *H, int texSize, int aoRays, int floor_, int glowOn, float slack,
                      const float mn[3], const float mx[3], const char *dir, const char *prevPath) {
    float extent = fmaxf(mx[0] - mn[0], fmaxf(mx[1] - mn[1], mx[2] - mn[2]));
    Bvh B;
    bvh_build(&B, H);
    Out O;
    O.size = texSize;
    O.albedo = (float *)calloc((size_t)texSize * texSize * 3, sizeof(float));
    O.orm = (float *)calloc((size_t)texSize * texSize * 3, sizeof(float));
    O.nrm = (float *)calloc((size_t)texSize * texSize * 3, sizeof(float));
    O.mask = (unsigned char *)calloc((size_t)texSize * texSize, 1);
    O.emis = glowOn ? (float *)calloc((size_t)texSize * texSize * 3, sizeof(float)) : NULL;
    O.glowZ = mx[2] - 0.35f * (mx[2] - mn[2]);
    O.glowX = 0.42f * (mx[0] - mn[0]);
    O.glowY0 = mn[1] + 0.14f * (mx[1] - mn[1]);
    O.glowY1 = mx[1] - 0.14f * (mx[1] - mn[1]);
    if (!O.albedo || !O.orm || !O.nrm || !O.mask) die("out of memory", NULL);
    for (int k = 0; k < nlod; ++k) bake(&lod[k], H, &B, &O, extent * 0.04f * slack, aoRays, extent * 0.35f, floor_);
    dilate(&O);
    write_maps(&O, dir);
    if (prevPath && prevPath[0]) preview(prevPath, lod, nlod, &O, mn, mx);
    free(O.albedo); free(O.orm); free(O.nrm); free(O.mask); free(O.emis);
    free(B.node); free(B.tri);
}

#define MAX_LIVERIES 4

int main(int argc, char **argv) {
    if (argc < 3) {
        fprintf(stderr, "usage: model_pack <in.glb> <name> [--height H | --width W | --depth D] [--yaw DEG] [--stretch Y DY]\n"
                        "                  [--tris N] [--tex PX] [--ao RAYS] [--floor] [--glow] [--material NAME]\n"
                        "                  [--livery IN.glb NAME]... [--variant K NAME]... [--lods N1,N2] [--panel MATERIAL NAME]\n"
                        "                  [--frame] [--sheets] [--flat DEG] [--chart COST] [--out FILE] [--maps DIR] [--preview FILE]\n");
        return 1;
    }
    const char *in = argv[1], *name = argv[2];
    int texSize = 1024, aoRays = 24, floor_ = 0, glowOn = 0, nl = 0, nlod = 1, keep = 0;
    int variant[MAX_LIVERIES] = { -1, -1, -1, -1 };   /* a livery's material in its file, or -1: as each primitive has it */
    float chart = 0.0f;
    Shape S = { -1, 0.0f, 0.0f, 0.0f, 0.0f };
    size_t tris[MAX_LODS] = { 800 };
    const char *mat[MAX_LIVERIES] = { name }, *src[MAX_LIVERIES] = { in };
    char outPath[1024], mapsDir[1024] = "", prevPath[1024] = "";
    snprintf(outPath, sizeof(outPath), "assets/models/%s.glb", name);
    for (int i = 3; i < argc; ++i) {
        const char *a = argv[i];
        int more = i + 1 < argc;
        if (!strcmp(a, "--height") && more) { S.sizeAxis = 1; S.sizeM = (float)atof(argv[++i]); }
        else if (!strcmp(a, "--width") && more) { S.sizeAxis = 0; S.sizeM = (float)atof(argv[++i]); }
        else if (!strcmp(a, "--depth") && more) { S.sizeAxis = 2; S.sizeM = (float)atof(argv[++i]); }
        else if (!strcmp(a, "--yaw") && more) S.yaw = (float)atof(argv[++i]);
        else if (!strcmp(a, "--stretch") && i + 2 < argc) { S.stretchY = (float)atof(argv[++i]); S.stretchD = (float)atof(argv[++i]); }
        else if (!strcmp(a, "--tris") && more) tris[0] = (size_t)atol(argv[++i]);
        else if (!strcmp(a, "--lods") && more) {
            int one = 0, two = 0, got = sscanf(argv[++i], "%d,%d", &one, &two);
            if (got < 1 || one < 4 || (got > 1 && two < 4)) die("--lods wants triangle counts:", argv[i]);
            tris[1] = (size_t)one; tris[2] = (size_t)two; nlod = 1 + got;
        }
        else if (!strcmp(a, "--panel") && i + 2 < argc) { g_panel.mat = argv[++i]; g_panel.name = argv[++i]; }
        else if (!strcmp(a, "--frame")) keep = 1;
        else if (!strcmp(a, "--sheets")) g_sheets = 1;
        else if (!strcmp(a, "--flat") && more) g_flat = cosf((float)atof(argv[++i]) * 0.017453293f);
        else if (!strcmp(a, "--chart") && more) chart = (float)atof(argv[++i]);
        else if (!strcmp(a, "--tex") && more) texSize = atoi(argv[++i]);
        else if (!strcmp(a, "--ao") && more) aoRays = atoi(argv[++i]);
        else if (!strcmp(a, "--floor")) floor_ = 1;
        else if (!strcmp(a, "--glow")) glowOn = 1;
        else if (!strcmp(a, "--material") && more) mat[0] = argv[++i];
        else if (!strcmp(a, "--livery") && i + 2 < argc) {
            if (++nl >= MAX_LIVERIES) die("too many liveries", NULL);
            src[nl] = argv[++i]; mat[nl] = argv[++i];
        }
        else if (!strcmp(a, "--variant") && i + 2 < argc) {
            if (++nl >= MAX_LIVERIES) die("too many liveries", NULL);
            src[nl] = in; variant[nl] = atoi(argv[++i]); mat[nl] = argv[++i];
        }
        else if (!strcmp(a, "--out") && more) snprintf(outPath, sizeof(outPath), "%s", argv[++i]);
        else if (!strcmp(a, "--maps") && more) snprintf(mapsDir, sizeof(mapsDir), "%s", argv[++i]);
        else if (!strcmp(a, "--preview") && more) snprintf(prevPath, sizeof(prevPath), "%s", argv[++i]);
        else die("unknown option", a);
    }
    for (int k = 0; k <= nl; ++k)
        for (const char *c = k ? mat[k] : name; *c; ++c)
            if (!((*c >= 'a' && *c <= 'z') || (*c >= '0' && *c <= '9') || *c == '_')) die("names are lower case letters, digits and underscores:", k ? mat[k] : name);
    if (!mapsDir[0]) snprintf(mapsDir, sizeof(mapsDir), "assets/textures/%s", mat[0]);

    printf("%s\n", in);
    High H;
    read_file(in, -1, &H);
    printf("  %zu vertices, %zu triangles, %d material%s\n", H.nv, H.nt, H.nm, H.nm > 1 ? "s" : "");
    float mn[3], mx[3];
    place(&H, &S, mn, mx);

    Low L[MAX_LODS];
    for (int k = 0; k < nlod; ++k) {
        v3 *sp;
        size_t snv, sni;
        unsigned *six;
        simplify_shape(&H, tris[k], &sp, &snv, &six, &sni);
        crease_normals(sp, snv, six, sni, 40.0f, &L[k]);
        free(sp); free(six);
    }
    {
        float extent = fmaxf(mx[0] - mn[0], fmaxf(mx[1] - mn[1], mx[2] - mn[2]));
        static const float REACH[MAX_LODS] = { 0.01f, 0.02f, 0.04f };   /* of its extent */
        Bvh B;
        bvh_build(&B, &H);
        for (int k = 0; k < nlod; ++k) lost_surface(&H, &B, &L[k], extent * REACH[k], extent * 0.35f);
        free(B.node); free(B.tri);
    }
    unwrap(L, nlod, texSize, 4, chart);
    bake_maps(L, nlod, &H, texSize, aoRays, floor_, glowOn, 1.0f, mn, mx, mapsDir, prevPath);

    /* the liveries: other files of (nearly) the same shape, placed alike and baked onto this mesh, its texture coordinates */
    for (int k = 1; k <= nl; ++k) {
        char dir[1100], pv[1100] = "";
        snprintf(dir, sizeof(dir), "assets/textures/%s", mat[k]);
        if (variant[k] >= 0) {   /* beside the first's */
            const char *sl = strrchr(mapsDir, '/');
            if (sl) snprintf(dir, sizeof(dir), "%.*s/%s", (int)(sl - mapsDir), mapsDir, mat[k]);
        }
        if (prevPath[0]) {
            const char *dot_ = strrchr(prevPath, '.');
            int stem = dot_ ? (int)(dot_ - prevPath) : (int)strlen(prevPath);
            snprintf(pv, sizeof(pv), "%.*s_%s%s", stem, prevPath, mat[k], dot_ ? dot_ : ".png");
        }
        printf("%s (livery %s)\n", src[k], mat[k]);
        High V;
        float vn[3], vx[3];
        read_file(src[k], variant[k], &V);
        place(&V, &S, vn, vx);
        bake_maps(L, nlod, &V, texSize, aoRays, floor_, glowOn, variant[k] >= 0 ? 1.0f : 2.0f, mn, mx, dir, pv);
    }

    /* one mesh by the model's name, or its levels by theirs, then the panel */
    static const char *const LOD_NAMES[MAX_LODS] = { "lod0", "lod1", "lod2" };
    Part part[MAX_LODS + 1];
    const char *names[MAX_LIVERIES + 1];
    int np = 0;
    for (int k = 0; k <= nl; ++k) names[k] = mat[k];
    for (int k = 0; k < nlod; ++k) { part[np].name = nlod > 1 ? LOD_NAMES[k] : name; part[np].L = &L[k]; part[np++].mat = 0; }
    Low pan;
    if (g_panel.mat) {
        if (!g_panel.v) die("nothing in the file wears", g_panel.mat);
        memset(&pan, 0, sizeof(pan));
        pan.nv = g_panel.nv; pan.ni = g_panel.ni; pan.ix = g_panel.ix;
        pan.p = (v3 *)xmalloc(sizeof(v3) * pan.nv); pan.n = (v3 *)xmalloc(sizeof(v3) * pan.nv);
        pan.uv = (float (*)[2])xmalloc(sizeof(float) * 2 * pan.nv);
        for (size_t i = 0; i < pan.nv; ++i) {
            const float *v = g_panel.v + i * 8;
            pan.p[i] = V3(v[0], v[1], v[2]); pan.n[i] = V3(v[3], v[4], v[5]); pan.uv[i][0] = v[6]; pan.uv[i][1] = v[7];
        }
        names[nl + 1] = g_panel.name;
        part[np].name = g_panel.mat; part[np].L = &pan; part[np++].mat = nl + 1;
    }
    write_glb(outPath, part, np, names, nl + 1, nl + 1 + (g_panel.mat != NULL), keep);
    (void)lerpf;
    return 0;
}
