#include "renderer_internal.h"
#include "city.h"
#include "floor_build.h"
#include "floor_probes.h"
#include "pmodel.h"
#include "terrain.h"

/* The office floor's light probes and the lifts' cars' (explorable interiors EI7a; docs/explorable-interiors-target.md, "The bounced
 * light"): dynamic diffuse global illumination. shaders/probe/volumes.glsl says what a probe holds and how a surface is lit by them.
 *
 * Each frame every probe that is on sends PROBE_RAYS rays (trace.comp) through a TLAS of its own: the floor's and the cars'
 * instances of the kit, by the BLASes the kit has them in, the shell of the building with them (src/office/floor_build.c builds
 * the facade's inside), and works what they bring into its pictures of the light and the distances round it (blend.comp). A surface
 * a ray meets is lit by the fittings and the sun (EI7b: shaders/probe/light.glsl), and by the probes as they were the frame before, so the
 * light goes on from wall to wall, a bounce a frame. A ray out of the windows brings the city's light (outside_gpu.c).
 *
 * The TLAS is built again only when something in it stands elsewhere: a floor, a lift's doors. A car is in it at the floor being
 * explored, wherever it is in its shaft: with its doors shut it could as well be anywhere, and with them open that is where it is.
 *
 * Before a volume gathers its probes find where to stand (EI7c: settle.comp): PROBE_BEFORE frames in which they move off what is about them, and
 * one that sees nothing near enough to be lit by it is put to sleep.
 *
 * A floor's probes begin when it is first known of, laid out during the ride to it (ChunksOffice.coming). What is new to them is
 * taken in fast, each frame's rays counting two in all those so far and two, until a frame's share is down to PROBE_SHARE. The lift's doors wait
 * for PROBE_SETTLED frames of it (renderer_floor_lit). When a door moves the share goes up again for a while.
 *
 * The floor and the cars are lit by them (shaders/city/office.glsl) wherever rays are traced; NEONCITY_PROBES=0: by the stand-in
 * for them, to compare. NEONCITY_PROBE_CHECK=N, once all is in place (or NEONCITY_PROBE_SETTLE frames after they begin to gather), traces N frames of paths from points of what the probes see, and says how the
 * probes' light compares (check.comp). */

static const uint32_t SPV_trace[] = {
#include "probe/trace.comp.inc"
};
static const uint32_t SPV_settle[] = {
#include "probe/settle.comp.inc"
};
static const uint32_t SPV_blend[] = {
#include "probe/blend.comp.inc"
};
static const uint32_t SPV_check[] = {
#include "probe/check.comp.inc"
};
static const uint32_t SPV_debug[] = {
#include "probe/debug.frag.inc"
};
static const uint32_t SPV_probe_fullscreen[] = {
#include "fullscreen.vert.inc"
};

#define SCENE_MAX    6144     /* the TLAS's instances: a floor's parts (4252 at most in floor_lab) and two cars' */
#define PROBE_SHARE  0.015f   /* of a frame's rays in what a probe holds, once it has settled */
#define LOOK_FAR     1.5f     /* how far a probe's distances go, of the way to the opposite corner of its cell */
#define THIN         0.04f    /* m: a box thinner than this two ways (a tee, a wire) or shorter than SHORT stands in no light's way */
#define SHORT        0.15f
#define FIRST        PMK_O_CHAIR   /* the kit's first module of an office's */
#define FITTING      3.0f     /* a lit fitting's face, to the probes of a room its light isn't worked out in: some 2500 lumens from 0.8 m2, in the engine's units */
#define LOBBY        0.19f    /* what there is out of a car's doors with no floor there: a lobby's walls (officeTestLight: 4000 K panels) */
/* the instances' masks (shaders/probe/scene.glsl) */
#define M_SOLID      1u
#define M_GLOW       2u
#define M_PANE       4u
#define PROBE_SETTLED 60      /* frames a floor's probes have gathered, by when its light is as good as settled: the lift's doors may open on it */
#define PROBE_MOVED  30       /* and what they count as having had once something in the scene has moved, to follow it */
#define CHECK_SETTLE 300      /* frames the probes have before they are checked, */
#define CHECK_LOOK   64       /* and the last of the check's that their own light is taken in */

/* shaders/probe/volumes.glsl: Probes */
typedef struct VolumeGPU { float at[4], axes[4], size[4], shift[4]; int32_t n[4]; } VolumeGPU;
typedef struct ProbesGPU { VolumeGPU vol[PROBE_VOLUMES]; float eye[4], window[4], room[4]; uint32_t info[4]; int32_t table[4]; float cars[4]; } ProbesGPU;
typedef struct CheckPoint { float p[4], n[4], traced[4], probes[4]; } CheckPoint;   /* check.comp: Point */

struct ProbeGpu {
    bool     built, fresh;            /* they are wanted, and there; the images are in no layout yet */
    int      lit;                     /* NEONCITY_PROBES: 1 the floor is lit by them, (0) they only run for the debug views and the check, 2 lit, but the city sends them nothing */
    bool     on;                      /* this frame gathers */
    RtScene *scene;
    Buffer   ubo[MAX_FRAMES], list[MAX_FRAMES], told[MAX_FRAMES], states, rays, modules, points;
    Image    irr, dep;                                              /* always GENERAL */
    VkDescriptorPool pool;
    VkDescriptorSetLayout layout;
    VkPipelineLayout pl, debugPL;
    VkPipeline trace, settle, blend, check, debug;
    VkDescriptorSet set[MAX_FRAMES];
    /* what the probes hold: whose each volume is, and how many frames of it */
    uint32_t key[PROBE_VOLUMES];
    int      frames[PROBE_VOLUMES];   /* PROBE_BEFORE of them before it gathers */
    bool     settling;                /* a volume is in those this frame */
    bool     whole;                   /* the outside cube was the floor's own in the last */
    uint32_t telling[MAX_FRAMES];     /* the slot's frame judges these volumes, a bit each; and what came of each: moved, asleep, inside, the farthest moved (mm) */
    uint32_t told_[PROBE_VOLUMES][4];
    uint64_t stamp;                   /* of all that stands in the TLAS */
    bool     build;                   /* this frame builds it */
    uint32_t nlist, nparts, left;     /* the probes listed this frame; the TLAS's instances, and those left out as too small */
    uint32_t frame;
    float    share;
    /* the check */
    int      checkSettle;             /* the frames gathered before the check (NEONCITY_PROBE_SETTLE), */
    bool     checkNow;                /* and then the probes' light is taken as it is in that frame */
    int      checkFrames, checkAt;    /* how many it is to trace, how many it has; -1 before it begins, -2 once it is told */
    int      builds;
    double   ms, slowestMs, makeMs;   /* the frame's part, the slowest frame's; and what making the GPU side took, once */
};

static uint64_t mix64(uint64_t h, uint64_t v) { return (h ^ v) * 1099511628211ull; }
static uint64_t hash_bytes(uint64_t h, const void *p, size_t n) {
    for (size_t i = 0; i + 4 <= n; i += 4) { uint32_t w; memcpy(&w, (const char *)p + i, 4); h = mix64(h, w); }
    return h;
}

static void build(Renderer *r);

void probe_gpu_create(Renderer *r) {
    ProbeGpu *g = r->probes = (ProbeGpu *)calloc(1, sizeof(ProbeGpu));
    if (!g) fatal("out of memory");
    const char *on = getenv("NEONCITY_PROBES"), *check = getenv("NEONCITY_PROBE_CHECK"), *share = getenv("NEONCITY_PROBE_SHARE");
    g->checkFrames = check ? atoi(check) : 0;
    g->checkAt = g->checkFrames > 0 ? -1 : -2;
    const char *settle = getenv("NEONCITY_PROBE_SETTLE");
    g->checkNow = settle != NULL;
    g->checkSettle = settle ? atoi(settle) : CHECK_SETTLE;
    g->lit = on ? atoi(on) : 1;
    g->share = share ? clampf((float)atof(share), 0.001f, 1.0f) : PROBE_SHARE;
    if (!r->rt) return;
    const double t = glfwGetTime();
    build(r);
    g->makeMs = (glfwGetTime() - t) * 1000.0;
}

/* Its GPU side, and the scene's sets' part of it. */
static void build(Renderer *r) {
    ProbeGpu *g = r->probes;
    VkCore *vk = r->vk;
    KitGpu *kit = chunks_kit(r->chunks);
    const VkMemoryPropertyFlags host = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
    const VkDescriptorType UB = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, SB = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, SI = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, CIS = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    const VkShaderStageFlags CS = VK_SHADER_STAGE_COMPUTE_BIT, FS = VK_SHADER_STAGE_FRAGMENT_BIT;
    const VkImageUsageFlags USE = VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
    g->scene = rt_scene_create(r->rt, SCENE_MAX);
    g->irr = vk_image(vk, PROBE_COLS * (PROBE_IRR + 2), PROBE_ROWS * (PROBE_IRR + 2), 1, VK_FORMAT_R16G16B16A16_SFLOAT, USE, VK_SAMPLE_COUNT_1_BIT, VK_IMAGE_ASPECT_COLOR_BIT);
    g->dep = vk_image(vk, PROBE_COLS * (PROBE_DEP + 2), PROBE_ROWS * (PROBE_DEP + 2), 1, VK_FORMAT_R16G16_SFLOAT, USE, VK_SAMPLE_COUNT_1_BIT, VK_IMAGE_ASPECT_COLOR_BIT);
    g->fresh = true;
    g->rays = vk_buffer(vk, 8u * PROBE_RAYS * PROBE_COUNT, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    g->states = vk_buffer(vk, 32u * PROBE_COUNT, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    g->points = vk_buffer(vk, sizeof(CheckPoint) * PROBE_POINTS, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, host);
    g->modules = vk_buffer(vk, 8u * (PMK_COUNT - FIRST), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, host);
    for (int m = FIRST; m < PMK_COUNT; ++m) {
        const KitRays k = kit_rays(kit, m);
        ((uint32_t *)g->modules.mapped)[2 * (m - FIRST)] = k.firstIndex;
        ((uint32_t *)g->modules.mapped)[2 * (m - FIRST) + 1] = (uint32_t)k.vertexOffset;
    }

    const VkDescriptorSetLayoutBinding b[22] = {
        { 0, UB, 1, CS | FS, NULL }, { 2, SB, 1, CS, NULL }, { 5, VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR, 1, CS, NULL }, { 18, CIS, 1, CS, NULL }, { 3, CIS, PBR_TEXTURE_COUNT, CS, NULL }, { 8, UB, 1, CS, NULL }, { 20, UB, 1, CS | FS, NULL },
        { 21, VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR, 1, CS, NULL }, { 22, SB, 1, CS, NULL }, { 23, SB, 1, CS, NULL }, { 24, SB, 1, CS, NULL },
        { 25, SB, 1, CS, NULL }, { 26, SB, 1, CS, NULL }, { 27, CIS, 1, CS | FS, NULL }, { 28, CIS, 1, CS | FS, NULL }, { 29, SI, 1, CS, NULL }, { 30, SI, 1, CS, NULL },
        { 31, SB, 1, CS, NULL }, { 32, CIS, 1, FS, NULL }, { 33, CIS, 1, FS, NULL }, { 34, SB, 1, CS | FS, NULL }, { 35, SB, 1, CS, NULL },
    };
    g->layout = make_set_layout(vk, b, 22);
    g->pl = make_pipeline_layout(vk, g->layout, 0, 0);
    g->debugPL = make_pipeline_layout(vk, g->layout, sizeof(int32_t), FS);
    g->trace = make_compute(vk, SPV_trace, sizeof(SPV_trace), g->pl);
    g->settle = make_compute(vk, SPV_settle, sizeof(SPV_settle), g->pl);
    g->blend = make_compute(vk, SPV_blend, sizeof(SPV_blend), g->pl);
    if (g->checkFrames > 0) g->check = make_compute(vk, SPV_check, sizeof(SPV_check), g->pl);
    GfxDesc d = { SPV_probe_fullscreen, sizeof(SPV_probe_fullscreen), SPV_debug, sizeof(SPV_debug), g->debugPL, HDR_FORMAT, VK_FORMAT_UNDEFINED, VK_SAMPLE_COUNT_1_BIT };
    d.blend = true;
    g->debug = make_graphics(vk, &d);

    const VkDescriptorPoolSize sizes[5] = { { UB, 3 * MAX_FRAMES }, { SB, 9 * MAX_FRAMES }, { SI, 2 * MAX_FRAMES }, { CIS, (PBR_TEXTURE_COUNT + 5) * MAX_FRAMES },
                                            { VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR, 2 * MAX_FRAMES } };
    VkDescriptorPoolCreateInfo pi = { VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO };
    pi.maxSets = MAX_FRAMES; pi.poolSizeCount = 5; pi.pPoolSizes = sizes;
    VK_CHECK(vkCreateDescriptorPool(vk->device, &pi, NULL, &g->pool));
    VkDescriptorSetAllocateInfo ai = { VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO };
    ai.descriptorPool = g->pool; ai.descriptorSetCount = 1; ai.pSetLayouts = &g->layout;
    for (int i = 0; i < MAX_FRAMES; ++i) {
        g->ubo[i] = vk_buffer(vk, sizeof(ProbesGPU), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, host);
        g->list[i] = vk_buffer(vk, 4u * PROBE_COUNT, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, host);
        g->told[i] = vk_buffer(vk, sizeof(g->told_), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, host);
        VK_CHECK(vkAllocateDescriptorSets(vk->device, &ai, &g->set[i]));
        const VkDescriptorSet s = g->set[i];
        write_buf_set(vk, s, 0, UB, r->ubo[i].buf, sizeof(FrameUBO));
        write_material_set(r, s);
        write_buf_set(vk, s, 2, SB, chunks_light_buffer(r->chunks), chunks_light_buffer_size());
        write_as_set(vk, s, 5, rt_tlas(r->rt, i));
        write_tex_set(vk, s, 18, CIS, r->linearClamp, outside_gpu_cube(r), VK_IMAGE_LAYOUT_GENERAL);
        write_buf_set(vk, s, 20, UB, g->ubo[i].buf, sizeof(ProbesGPU));
        write_as_set(vk, s, 21, rt_scene_tlas(g->scene));
        write_buf_set(vk, s, 22, SB, kit_vertices(kit)->buf, kit_vertices(kit)->size);
        write_buf_set(vk, s, 23, SB, kit_indices(kit)->buf, kit_indices(kit)->size);
        write_buf_set(vk, s, 24, SB, g->modules.buf, g->modules.size);
        write_buf_set(vk, s, 25, SB, g->rays.buf, g->rays.size);
        write_buf_set(vk, s, 26, SB, g->list[i].buf, g->list[i].size);
        write_tex_set(vk, s, 27, CIS, r->linearClamp, g->irr.view, VK_IMAGE_LAYOUT_GENERAL);
        write_tex_set(vk, s, 28, CIS, r->linearClamp, g->dep.view, VK_IMAGE_LAYOUT_GENERAL);
        write_tex_set(vk, s, 29, SI, VK_NULL_HANDLE, g->irr.view, VK_IMAGE_LAYOUT_GENERAL);
        write_tex_set(vk, s, 30, SI, VK_NULL_HANDLE, g->dep.view, VK_IMAGE_LAYOUT_GENERAL);
        write_buf_set(vk, s, 31, SB, g->points.buf, g->points.size);
        write_buf_set(vk, s, 34, SB, g->states.buf, g->states.size);
        write_buf_set(vk, s, 35, SB, g->told[i].buf, g->told[i].size);
        /* and what is lit by them reads */
        memset(g->ubo[i].mapped, 0, sizeof(ProbesGPU));
        write_buf_set(vk, r->sceneSet[i], 20, UB, g->ubo[i].buf, sizeof(ProbesGPU));
        write_tex_set(vk, r->sceneSet[i], 27, CIS, r->linearClamp, g->irr.view, VK_IMAGE_LAYOUT_GENERAL);
        write_tex_set(vk, r->sceneSet[i], 28, CIS, r->linearClamp, g->dep.view, VK_IMAGE_LAYOUT_GENERAL);
        write_buf_set(vk, r->sceneSet[i], 34, SB, g->states.buf, g->states.size);
    }
    g->built = true;
}

void probe_gpu_destroy(Renderer *r) {
    ProbeGpu *g = r->probes;
    if (!g) return;
    if (g->built) {
        VkCore *vk = r->vk;
        rt_scene_destroy(g->scene);
        vkDestroyPipeline(vk->device, g->trace, NULL);
        vkDestroyPipeline(vk->device, g->settle, NULL);
        vkDestroyPipeline(vk->device, g->blend, NULL);
        if (g->check) vkDestroyPipeline(vk->device, g->check, NULL);
        vkDestroyPipeline(vk->device, g->debug, NULL);
        vkDestroyPipelineLayout(vk->device, g->pl, NULL);
        vkDestroyPipelineLayout(vk->device, g->debugPL, NULL);
        vkDestroyDescriptorPool(vk->device, g->pool, NULL);
        vkDestroyDescriptorSetLayout(vk->device, g->layout, NULL);
        for (int i = 0; i < MAX_FRAMES; ++i) { vk_buffer_destroy(vk, &g->ubo[i]); vk_buffer_destroy(vk, &g->list[i]); vk_buffer_destroy(vk, &g->told[i]); }
        vk_buffer_destroy(vk, &g->states);
        vk_buffer_destroy(vk, &g->rays);
        vk_buffer_destroy(vk, &g->modules);
        vk_buffer_destroy(vk, &g->points);
        vk_image_destroy(vk, &g->irr);
        vk_image_destroy(vk, &g->dep);
    }
    free(g);
    r->probes = NULL;
}

/* ---------------------------------------------------------------- the scene --- */

/* Puts a kit list's pieces in the TLAS, d metres from where they are given. */
static void add_parts(ProbeGpu *g, const KitGpu *kit, int slot, const KitInst *inst, uint32_t n, const float d[3]) {
    for (uint32_t i = 0; i < n; ++i) {
        const KitInst *k = &inst[i];
        if (k->module < FIRST || k->module >= PMK_COUNT) continue;
        const KitRays m = kit_rays(kit, k->module);
        const bool pane = k->module == PMK_O_PANE;
        if (k->module == PMK_O_SHADE) continue;   /* (it hinders no light: only the windows mirror it, RT_MASK_SHADE) */
        if (m.blas < 0 || (pane && !(k->part & (OPANE_WINDOW | OPANE_BLIND)))) continue;   /* (a meeting room's glass: as if it weren't there) */
        if (k->module == PMK_O_BOX || k->module == PMK_O_GLOW) {
            float e[3];
            for (int c = 0; c < 3; ++c) e[c] = sqrtf(k->xf[c] * k->xf[c] + k->xf[4 + c] * k->xf[4 + c] + k->xf[8 + c] * k->xf[8 + c]);
            const float most = maxf(e[0], maxf(e[1], e[2])), least = minf(e[0], minf(e[1], e[2])), mid = e[0] + e[1] + e[2] - most - least;
            if (most < SHORT || (mid < THIN && k->module == PMK_O_BOX)) { g->left++; continue; }
        }
        float xf[3][4];
        memcpy(xf, k->xf, sizeof(xf));
        for (int a = 0; a < 3; ++a) xf[a][3] += d[a];
        const uint32_t what = (uint32_t)(k->module - FIRST) | (uint32_t)k->part << 8 | (pane ? kit_pane_look(k) : (uint32_t)(k->flags & 1u)) << 16;
        if (rt_scene_add(g->scene, slot, m.blas, (const float (*)[4])xf, pane ? M_PANE : k->module == PMK_O_GLOW ? M_GLOW : M_SOLID, what, !pane)) g->nparts++;
        else g->left++;
    }
}

/* A volume of probes: b as it is given, d from there to where it stands in the scene, away from there to where it is. */
static void place(ProbeGpu *g, VolumeGPU *v, int i, const ProbeBox *b, const float d[3], const float away[3], uint32_t key) {
    if (g->key[i] != key) { g->key[i] = key; g->frames[i] = 0; }
    float cell = 0.0f;
    for (int a = 0; a < 3; ++a) {
        v->at[a] = b->at[a] + d[a];
        v->size[a] = b->grid.step[a] * (float)b->grid.n[a];
        v->shift[a] = away[a];
        v->n[a] = b->grid.n[a];
        cell += b->grid.step[a] * b->grid.step[a];
    }
    memcpy(v->axes, b->ax, sizeof(v->axes));
    const int had = g->frames[i] - PROBE_BEFORE;   /* frames gathered, or less than none */
    v->at[3] = (float)had;
    v->size[3] = LOOK_FAR * sqrtf(cell);
    v->shift[3] = had < 0 ? 1.0f : maxf(2.0f / (float)(had + 2), g->share);
    v->n[3] = i ? PROBES_FLOOR + (i - 1) * PROBES_CAR : 0;
}

void probe_gpu_update(Renderer *r, int slot, const double cam[3]) {
    ProbeGpu *g = r->probes;
    g->on = g->build = false;
    if (!g->built) return;
    const ChunksOffice *f = chunks_office_set(r->chunks);
    const ChunksLift *l = chunks_lift_set(r->chunks);
    const bool looking = r->shadowDebug == DEBUG_VIEW_PROBES || r->shadowDebug == DEBUG_VIEW_BALLS;
    const bool floor_ = f && f->probes;
    if (!(g->lit || looking || g->checkFrames > 0) || (!floor_ && !(l && l->ncar))) {
        memset(g->key, 0, sizeof(g->key));
        memset(g->ubo[slot].mapped, 0, sizeof(ProbesGPU));   /* (what reads it finds no volumes) */
        return;
    }
    const double t0 = glfwGetTime();
    if (g->telling[slot]) {   /* (its frame is over: frame_acquire) */
        for (int v = 0; v < PROBE_VOLUMES; ++v)
            if (g->telling[slot] >> v & 1u) memcpy(g->told_[v], (const uint32_t *)g->told[slot].mapped + 4 * v, sizeof(g->told_[v]));
        g->telling[slot] = 0;
    }
    g->settling = false;
    if (kit_stats(chunks_kit(r->chunks)).blasWaiting) memset(g->frames, 0, sizeof(g->frames));   /* (at the start: what they would see isn't all there) */
    const bool whole = outside_gpu_whole(r);
    if (whole && !g->whole && g->frames[0] > PROBE_BEFORE) g->frames[0] = PROBE_BEFORE;   /* the city in its glass was another floor's till now */
    g->whole = whole;

    /* the scene's frame: the floor's chunk's, or the lifts' */
    const int cx = floor_ ? f->cx : l->cx, cz = floor_ ? f->cz : l->cz;
    static ProbesGPU u;
    memset(&u, 0, sizeof(u));
    const float none[3] = { 0.0f, 0.0f, 0.0f };
    const KitGpu *kit = chunks_kit(r->chunks);
    uint64_t stamp = mix64(mix64(kit_rays_stamp(kit, FIRST), (uint64_t)(uint32_t)cx), (uint64_t)(uint32_t)cz);
    if (floor_) {
        place(g, &u.vol[0], 0, f->probes, none, none, f->version);
        stamp = mix64(mix64(stamp, f->version), f->pose);
        memcpy(u.room, f->room, sizeof(u.room));
        u.info[0] = f->hash;
    } else g->key[0] = 0;
    float toScene[3] = { 0.0f, 0.0f, 0.0f };
    int cars = 0;
    if (l && l->ncar) {
        toScene[0] = (float)((l->cx - cx) * (double)CHUNK_SIZE); toScene[2] = (float)((l->cz - cz) * (double)CHUNK_SIZE);
        toScene[1] = floor_ ? f->probes->at[1] - l->probes[0].at[1] : 0.0f;
        const float away[3] = { 0.0f, l->rise - toScene[1], 0.0f };
        for (; cars < l->ncar && cars < PROBE_VOLUMES - 1; ++cars) place(g, &u.vol[1 + cars], 1 + cars, &l->probes[cars], toScene, away, l->car[cars]);
        for (uint32_t i = 0; i < l->ninst; ++i) stamp = hash_bytes(mix64(stamp, l->inst[i].module), l->inst[i].xf, sizeof(l->inst[i].xf));
    }
    for (int i = 1 + cars; i < PROBE_VOLUMES; ++i) g->key[i] = 0;
    stamp = hash_bytes(stamp, toScene, sizeof(toScene));
    if (stamp != g->stamp) {
        g->stamp = stamp;
        g->build = true;
        g->builds++;
        for (int v = 0; v < PROBE_VOLUMES; ++v) if (g->frames[v] > PROBE_BEFORE + PROBE_MOVED) g->frames[v] = PROBE_BEFORE + PROBE_MOVED;
        g->nparts = g->left = 0;
        rt_scene_begin(g->scene);
        if (floor_) add_parts(g, kit, slot, f->inst, f->ninst, none);
        if (cars) add_parts(g, kit, slot, l->inst, l->ninst, toScene);
    }

    /* the probes to gather for: all that are on; and those that are off, once, to be cleared */
    uint32_t *list = (uint32_t *)g->list[slot].mapped, n = 0;
    for (int v = 0; v < PROBE_VOLUMES; ++v) {
        const VolumeGPU *q = &u.vol[v];
        const uint8_t *off = v == 0 && floor_ ? f->probes->off : NULL;
        const int count = q->n[0] * q->n[1] * q->n[2], most = v ? PROBES_CAR : PROBES_FLOOR;
        for (int i = 0; i < count && i < most; ++i) {
            const bool o = off && off[i];
            if (o && g->frames[v] > PROBE_BEFORE) continue;
            list[n++] = (uint32_t)(q->n[3] + i) | (uint32_t)v << 16 | (o ? PROBE_OFF : 0u);
        }
        if (!count) continue;
        g->settling = g->settling || g->frames[v] < PROBE_BEFORE;
        if (g->frames[v] == PROBE_BEFORE - 1) {
            if (!g->telling[slot]) memset(g->told[slot].mapped, 0, sizeof(g->told_));
            g->telling[slot] |= 1u << v;
        }
        g->frames[v]++;
    }
    g->nlist = n;
    u.eye[0] = (float)(cam[0] - cx * (double)CHUNK_SIZE); u.eye[1] = (float)cam[1]; u.eye[2] = (float)(cam[2] - cz * (double)CHUNK_SIZE);
    u.eye[3] = (float)(g->frame++ & 0xFFFFu);
    u.window[0] = 1.16f * LOBBY; u.window[1] = 0.97f * LOBBY; u.window[2] = 0.79f * LOBBY;
    u.window[3] = FITTING;
    u.table[0] = floor_ ? chunks_office_table(r->chunks) : -1;
    u.table[1] = cars ? chunks_lift_table(r->chunks) : -1;
    memcpy(u.cars, toScene, sizeof(toScene));
    u.info[1] = (uint32_t)g->lit;
    u.info[2] = n;

    /* the check, once the floor is there, all of it in the TLAS and its probes settled; begun again if they are */
    if (g->checkAt != -2) {
        const bool ready = floor_ && !f->coming && !kit_stats(kit).blasWaiting && g->frames[0] > PROBE_BEFORE + g->checkSettle && !g->build;
        if (!ready) g->checkAt = -1;
        else if (++g->checkAt == 0) u.info[3] = 1u;
        else if (g->checkAt <= g->checkFrames) u.info[3] = 2u | ((g->checkNow ? g->checkAt == 1 : g->checkAt > g->checkFrames - CHECK_LOOK) ? 4u : 0u);
    }
    if (looking && r->shadowsOn) {   /* (the slot's set is free: frame_acquire) */
        const VkImageLayout READ = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        const VkDescriptorType CIS = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        write_tex_set(r->vk, g->set[slot], 32, CIS, r->nearestClamp, r->vk->msaa != VK_SAMPLE_COUNT_1_BIT ? r->depthResolve.view : r->depth.view, READ);
        write_tex_set(r->vk, g->set[slot], 33, CIS, r->nearestClamp, r->gbuf.view, READ);
    }
    memcpy(g->ubo[slot].mapped, &u, sizeof(u));
    g->on = true;
    g->ms = (glfwGetTime() - t0) * 1000.0;
    g->slowestMs = fmax(g->slowestMs, g->ms);
}

/* ---------------------------------------------------------------- the check --- */

static int by_float(const void *a, const void *b) { const float x = *(const float *)a, y = *(const float *)b; return x < y ? -1 : x > y; }
static float luma3(const float c[4]) { return 0.2126f * c[0] + 0.7152f * c[1] + 0.0722f * c[2]; }

/* What the points came to: the probes' light against the traced, by where they are and which way they face. */
static void tell_check(ProbeGpu *g) {
    static const char *const NAME[6] = { "the open floor", "  of it, faces up", "  faces across", "  faces down", "the closed room", "a lift's car" };
    static float ratio[PROBE_POINTS], shake[PROBE_POINTS];
    const CheckPoint *p = (const CheckPoint *)g->points.mapped;
    float mean = 0.0f;
    printf("probe check: %d frames of paths from %d points\n", g->checkFrames, PROBE_POINTS);
    for (int k = 0; k < 6; ++k) {
        double traced = 0.0, probes = 0.0, off = 0.0;
        int n = 0, m = 0;
        for (int i = 0; i < PROBE_POINTS; ++i) {
            const int where = (int)(p[i].n[3] + 0.5f), way = p[i].n[1] > 0.7f ? 1 : p[i].n[1] < -0.7f ? 3 : 2;
            if (p[i].p[3] < 0.0f || (k < 4 ? where != 0 || (k && way != k) : where != k - 3)) continue;
            const float t = luma3(p[i].traced) / maxf(p[i].traced[3], 1.0f), c = maxf(p[i].probes[3], 1.0f), y = p[i].probes[0] / c, var = maxf(p[i].probes[2] / c - y * y, 0.0f);
            traced += (double)t; probes += (double)y; off += fabs((double)(y - t));
            ++n;
            if (t > 1e-6f) { ratio[m] = y / t; shake[m++] = y > 0.0f ? sqrtf(var) / y : 0.0f; }
        }
        if (!n) continue;
        if (k == 0) mean = (float)(traced / n);
        printf("  %-20s %4d points: traced %.5f, the probes' %.5f", NAME[k], n, traced / n, probes / n);
        if (m) {
            qsort(ratio, (size_t)m, sizeof(float), by_float);
            qsort(shake, (size_t)m, sizeof(float), by_float);
            printf(" (x%.3f); a point's x%.2f / %.2f / %.2f (a twentieth, half, all but a twentieth), off by %.1f%% on the whole; shaking by %.1f%% (half), %.1f%%",
                   probes / traced, ratio[m / 20], ratio[m / 2], ratio[m - 1 - m / 20], 100.0 * off / traced, 100.0f * shake[m / 2], 100.0f * shake[m - 1 - m / 20]);
        } else if (mean > 0.0f) printf(": %.2f%% of the open floor's", 100.0 * probes / n / (double)mean);
        printf("\n");
    }
    fflush(stdout);
    const char *out = getenv("NEONCITY_PROBE_POINTS");   /* a file for all of them: x y z OM_* nx ny nz where traced probes */
    FILE *fp = out ? fopen(out, "w") : NULL;
    if (!fp) return;
    for (int i = 0; i < PROBE_POINTS; ++i)
        if (p[i].p[3] >= 0.0f)
            fprintf(fp, "%.3f %.3f %.3f %.0f %.3f %.3f %.3f %.0f %.6f %.6f\n", p[i].p[0], p[i].p[1], p[i].p[2], p[i].p[3], p[i].n[0], p[i].n[1], p[i].n[2], p[i].n[3],
                    luma3(p[i].traced) / maxf(p[i].traced[3], 1.0f), p[i].probes[0] / maxf(p[i].probes[3], 1.0f));
    fclose(fp);
}

/* --------------------------------------------------------------- the passes --- */

void probe_gpu_record(Renderer *r, VkCommandBuffer cmd, int slot) {
    ProbeGpu *g = r->probes;
    if (!g->built) return;
    const VkPipelineStageFlags2 CS = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, FS = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT;
    const VkAccessFlags2 SR = VK_ACCESS_2_SHADER_SAMPLED_READ_BIT | VK_ACCESS_2_SHADER_STORAGE_READ_BIT, SW = VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT;
    if (g->fresh) {   /* (the scene's sets have them, probes or no) */
        vk_image_barrier(cmd, g->irr.img, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_GENERAL, VK_PIPELINE_STAGE_2_NONE, 0, CS | FS, SR | SW, 0, 1);
        vk_image_barrier(cmd, g->dep.img, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_GENERAL, VK_PIPELINE_STAGE_2_NONE, 0, CS | FS, SR | SW, 0, 1);
        g->fresh = false;
    }
    if (!g->on) return;
    if (g->build) rt_scene_build(g->scene, cmd, slot);
    vk_memory_barrier(cmd, CS | FS, SW, CS, SR | SW);   /* the last frame's reads of them and writes to them */
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, g->pl, 0, 1, &g->set[slot], 0, NULL);
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, g->trace);
    vkCmdDispatch(cmd, g->nlist, 1, 1);
    vk_memory_barrier(cmd, CS, SW, CS, SR | SW);
    if (g->settling) {
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, g->settle);
        vkCmdDispatch(cmd, g->nlist, 1, 1);
        vk_memory_barrier(cmd, CS, SW, CS | FS | VK_PIPELINE_STAGE_2_HOST_BIT, SR | SW | VK_ACCESS_2_HOST_READ_BIT);
    }
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, g->blend);
    vkCmdDispatch(cmd, g->nlist, 1, 1);
    vk_memory_barrier(cmd, CS, SW, CS | FS, SR);
    if (g->checkAt >= 0 && g->checkAt <= g->checkFrames) {
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, g->check);
        vkCmdDispatch(cmd, PROBE_POINTS / 32, 1, 1);
        vk_memory_barrier(cmd, CS, SW, CS | VK_PIPELINE_STAGE_2_HOST_BIT, SR | SW | VK_ACCESS_2_HOST_READ_BIT);
    } else if (g->checkAt > g->checkFrames + MAX_FRAMES) {   /* (its last frame is over) */
        tell_check(g);
        g->checkAt = -2;
    }
}

void probe_gpu_debug(Renderer *r, VkCommandBuffer cmd, int slot) {
    ProbeGpu *g = r->probes;
    if (!g->on || !r->shadowsOn || (r->shadowDebug != DEBUG_VIEW_PROBES && r->shadowDebug != DEBUG_VIEW_BALLS)) return;
    const VkPipelineStageFlags2 COLOR = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT;
    vk_memory_barrier(cmd, COLOR, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT, COLOR, VK_ACCESS_2_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT);
    VkRenderingAttachmentInfo ca = { VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO };
    ca.imageView = r->hdr.view;
    ca.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    ca.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
    ca.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    VkRenderingInfo ri = { VK_STRUCTURE_TYPE_RENDERING_INFO };
    ri.renderArea.extent = r->vk->extent;
    ri.layerCount = 1;
    ri.colorAttachmentCount = 1; ri.pColorAttachments = &ca;
    vkCmdBeginRendering(cmd, &ri);
    set_viewport(cmd, r->vk->extent.width, r->vk->extent.height);
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, g->debug);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, g->debugPL, 0, 1, &g->set[slot], 0, NULL);
    const int32_t balls = r->shadowDebug == DEBUG_VIEW_BALLS;
    vkCmdPushConstants(cmd, g->debugPL, VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(balls), &balls);
    vkCmdDraw(cmd, 3, 1, 0, 0);
    vkCmdEndRendering(cmd);
}

bool renderer_floor_lit(Renderer *r) {
    const ProbeGpu *g = r->probes;
    const ChunksOffice *f = chunks_office_set(r->chunks);
    return f && (!g->built || !g->lit || !f->probes || (g->key[0] == f->version && g->whole && g->frames[0] >= PROBE_BEFORE + PROBE_SETTLED));
}

bool renderer_probe_stats(Renderer *r, char *buf, size_t n) {
    const ProbeGpu *g = r->probes;
    if (!g || !g->built) return false;
    const double atlas = (double)PROBE_COUNT * ((PROBE_IRR + 2) * (PROBE_IRR + 2) * 8 + (PROBE_DEP + 2) * (PROBE_DEP + 2) * 4), rays = (double)g->rays.size;
    snprintf(buf, n, "light probes: %u gathered with %d rays each, %d, %d and %d frames so far (the floor's, the cars'), of the floor's %u moved (at most %u mm), %u asleep, %u in something; %u pieces in their TLAS and %u too small, built %d times; "
             "%.1f MB of pictures, %.1f of rays, %.1f of TLAS; the frame's part %.2f ms (slowest %.2f), its making %.0f",
             g->on ? g->nlist : 0u, PROBE_RAYS, g->frames[0], g->frames[1], g->frames[2], g->told_[0][0], g->told_[0][3], g->told_[0][1], g->told_[0][2], g->nparts, g->left, g->builds, atlas / 1048576.0, rays / 1048576.0, (double)rt_scene_bytes(g->scene) / 1048576.0, g->ms, g->slowestMs, g->makeMs);
    return true;
}
