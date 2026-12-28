#include "renderer_internal.h"
#include "terrain.h"

/* The city round the office floor being explored (explorable interiors, EI6), for whatever looks out of its glass where the screen
 * can't: a window's or a polished floor's mirror (shaders/outside.glsl: outsideLook), and the floor's own light (EI7).
 *
 * A cube of six faces, FACE a side, seen from the middle of the floor at a man's height: the light from each way, with its haze and its
 * clouds, and how far off it comes from. One face is drawn a frame, in turn, so it follows the clock, the signs and the weather; it is
 * first filled while a lift is on its way there (chunks_office_set: coming), the floor laid out or not, and is given out once whole.
 *
 * A face is the scene's own passes from another eye. The chunks (within NEAR_REACH; the resident ones, their city layer), the proxies
 * for all the rest, the land and the sky are drawn by the scene's pipelines, and the cloud march and its blend run over them, all with
 * uniforms, chunk records and sets of its own made relative to that eye. There are no ray-traced shadows in it, which are the
 * screen's, no relief, no lamps on the land, no kit and no litter: a texel is a metre at 80 m. The floor's own tower is all but
 * unseen, as its walls face away; its piers and sills are left out (city.vert), and what else stands within the plate, by a nearer
 * limit to what is drawn (record_face). Drawn at twice the size and averaged
 * (outside_resolve.comp). */

static const uint32_t SPV_outside_resolve[] = {
#include "outside_resolve.comp.inc"
};

#define FACE        128
#define DRAWN       (2 * FACE)
#define NEAR_REACH  250.0f    /* m: the chunks drawn themselves; past it, their proxies */
#define EYE_HEIGHT  1.6f
#define PLATE_MARGIN 1.5f     /* m past the plate's edge: what stands on its walls */

struct OutsideGpu {
    int      mode;                /* NEONCITY_OUTSIDE: 0 none, 1, 2 the windows show it */
    bool     on, ready;           /* this frame draws a face; its images are in the layout they stay in */
    bool     have;                /* a floor is explored, from: */
    double   from[3];
    float    clear[3];            /* how far its plate reaches from there, x and z; y none */
    int      face, filled;        /* this frame's, and how many of this floor's are drawn */
    Buffer   ubo[MAX_FRAMES], sky[MAX_FRAMES];
    Image    cube;                                         /* rgb light, a one over its distance; always GENERAL */
    Image    colorMs, reflMs, depthMs, color, depth;       /* (without MSAA colorMs and depthMs are none) */
    Image    cloud, cloudDist, mist;
    VkDescriptorPool pool;
    VkDescriptorSetLayout resolveLayout;
    VkPipelineLayout resolvePL;
    VkPipeline resolvePipe;
    VkDescriptorSet scene[MAX_FRAMES], terrain[MAX_FRAMES], cloudSet[MAX_FRAMES], cloudComp, resolve[MAX_FRAMES];
    bool     copied[MAX_FRAMES];  /* what of terrain[] is the terrain's own set's */
    mat4     view;                /* this frame's */
    double   began, fillS, slowestFillS, ms, slowestMs;   /* when this floor's first face was drawn, how long to the sixth; update's own time */
    int      floors, frames, chunks;                      /* filled for, drawn in; the last face's chunks */
};

/* A face's axes: +x -x +y -y +z -z, as outsideAt reads them (and office_gpu.c's room cube has them). */
static void face_axes(int f, vec3 *right, vec3 *up, vec3 *fwd) {
    const int ax = f >> 1;
    const float s = f & 1 ? -1.0f : 1.0f;
    float w[3] = { 0 }, r[3] = { 0 }, u[3] = { 0 };
    w[ax] = s; r[(ax + 1) % 3] = -s; u[(ax + 2) % 3] = 1.0f;
    *right = v3(r[0], r[1], r[2]); *up = v3(u[0], u[1], u[2]); *fwd = v3(w[0], w[1], w[2]);
}

VkImageView outside_gpu_cube(const Renderer *r) { return r->outside->cube.view; }

/* Bindings `n` of them from set to set (count descriptors each). */
static void copy_set(VkCore *vk, VkDescriptorSet from, VkDescriptorSet to, const uint32_t (*b)[2], uint32_t n) {
    VkCopyDescriptorSet c[24];
    for (uint32_t i = 0; i < n; ++i) {
        c[i] = (VkCopyDescriptorSet){ VK_STRUCTURE_TYPE_COPY_DESCRIPTOR_SET };
        c[i].srcSet = from; c[i].dstSet = to;
        c[i].srcBinding = c[i].dstBinding = b[i][0];
        c[i].descriptorCount = b[i][1];
    }
    vkUpdateDescriptorSets(vk->device, 0, NULL, n, c);
}

void outside_gpu_create(Renderer *r) {
    VkCore *vk = r->vk;
    OutsideGpu *o = r->outside = (OutsideGpu *)calloc(1, sizeof(OutsideGpu));
    if (!o) fatal("out of memory");
    const char *env = getenv("NEONCITY_OUTSIDE");   /* to compare: 0 the shaders' stand-in for the city (envReflection), 2 the cube in the windows */
    o->mode = env ? atoi(env) : 1;
    const bool msaa = vk->msaa != VK_SAMPLE_COUNT_1_BIT;
    const VkImageUsageFlags ATT = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT, SAMPLED = VK_IMAGE_USAGE_SAMPLED_BIT, STORE = VK_IMAGE_USAGE_STORAGE_BIT;
    const VkImageUsageFlags DEPTH = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT, TRANSIENT = VK_IMAGE_USAGE_TRANSIENT_ATTACHMENT_BIT;
    const VkImageAspectFlags C = VK_IMAGE_ASPECT_COLOR_BIT, D = VK_IMAGE_ASPECT_DEPTH_BIT;
    o->cube = vk_image_array(vk, FACE, FACE, 6, 1, HDR_FORMAT, STORE | SAMPLED);
    o->color = vk_image(vk, DRAWN, DRAWN, 1, HDR_FORMAT, ATT | SAMPLED, VK_SAMPLE_COUNT_1_BIT, C);
    o->depth = vk_image(vk, DRAWN, DRAWN, 1, DEPTH_FORMAT, DEPTH | SAMPLED, VK_SAMPLE_COUNT_1_BIT, D);
    o->reflMs = vk_image(vk, DRAWN, DRAWN, 1, HDR_FORMAT, ATT | TRANSIENT, vk->msaa, C);   /* the scene's pipelines write it; nothing reads it */
    if (msaa) {
        o->colorMs = vk_image(vk, DRAWN, DRAWN, 1, HDR_FORMAT, ATT | TRANSIENT, vk->msaa, C);
        o->depthMs = vk_image(vk, DRAWN, DRAWN, 1, DEPTH_FORMAT, DEPTH | TRANSIENT, vk->msaa, D);
    }
    o->cloud = vk_image(vk, FACE, FACE, 1, HDR_FORMAT, STORE | SAMPLED, VK_SAMPLE_COUNT_1_BIT, C);
    o->cloudDist = vk_image(vk, FACE, FACE, 1, VK_FORMAT_R32_SFLOAT, STORE | SAMPLED, VK_SAMPLE_COUNT_1_BIT, C);
    o->mist = vk_image(vk, FACE, FACE, 1, HDR_FORMAT, STORE | SAMPLED, VK_SAMPLE_COUNT_1_BIT, C);

    const VkDescriptorType UB = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, SB = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, SI = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
    const VkDescriptorType CIS = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    const VkShaderStageFlags CS = VK_SHADER_STAGE_COMPUTE_BIT;
    const VkDescriptorSetLayoutBinding rb[4] = { { 0, UB, 1, CS, NULL }, { 3, CIS, 1, CS, NULL }, { 4, CIS, 1, CS, NULL }, { 5, SI, 1, CS, NULL } };
    o->resolveLayout = make_set_layout(vk, rb, 4);
    o->resolvePL = make_pipeline_layout(vk, o->resolveLayout, sizeof(int32_t), CS);
    o->resolvePipe = make_compute(vk, SPV_outside_resolve, sizeof(SPV_outside_resolve), o->resolvePL);

    /* a frame slot's sets: the scene's, the terrain's, the clouds' and the resolve's; and the clouds' blend */
    const VkDescriptorPoolSize sizes[5] = {
        { UB, (5 + 3 + 2 + 1) * MAX_FRAMES }, { SB, (4 + 3 + 1) * MAX_FRAMES }, { SI, (3 + 1) * MAX_FRAMES },
        { CIS, (PBR_TEXTURE_COUNT + ADVERT_TABLE_SIZE + INTERIOR_IMAGES + 10 + PBR_TEXTURE_COUNT + 2 + 2) * MAX_FRAMES + 4 },
        { VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR, MAX_FRAMES },
    };
    VkDescriptorPoolCreateInfo pi = { VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO };
    pi.maxSets = 4 * MAX_FRAMES + 1; pi.poolSizeCount = r->rt ? 5 : 4; pi.pPoolSizes = sizes;
    VK_CHECK(vkCreateDescriptorPool(vk->device, &pi, NULL, &o->pool));
    VkDescriptorSetAllocateInfo ai = { VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO };
    ai.descriptorPool = o->pool; ai.descriptorSetCount = 1;
    const VkImageLayout READ = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, GEN = VK_IMAGE_LAYOUT_GENERAL;
    const VkMemoryPropertyFlags host = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
    for (int i = 0; i < MAX_FRAMES; ++i) {
        o->ubo[i] = vk_buffer(vk, sizeof(FrameUBO), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, host);
        o->sky[i] = vk_buffer(vk, sizeof(SkyGrid), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, host);
        write_tex_set(vk, r->sceneSet[i], 18, CIS, r->linearClamp, o->cube.view, GEN);
        ai.pSetLayouts = &r->sceneLayout;
        VK_CHECK(vkAllocateDescriptorSets(vk->device, &ai, &o->scene[i]));
        VkDeviceSize recBytes;
        VkBuffer recs = chunks_outside_buffer(r->chunks, i, &recBytes);
        write_buf_set(vk, o->scene[i], 0, UB, o->ubo[i].buf, sizeof(FrameUBO));
        write_buf_set(vk, o->scene[i], 1, SB, recs, recBytes);
        ai.pSetLayouts = &r->terrainLayout;
        VK_CHECK(vkAllocateDescriptorSets(vk->device, &ai, &o->terrain[i]));
        write_buf_set(vk, o->terrain[i], 0, UB, o->ubo[i].buf, sizeof(FrameUBO));
        proxy_gpu_outside_ubo(r, i, o->ubo[i].buf);
        ai.pSetLayouts = &r->cloudLayout;
        VK_CHECK(vkAllocateDescriptorSets(vk->device, &ai, &o->cloudSet[i]));
        write_buf_set(vk, o->cloudSet[i], 0, UB, o->ubo[i].buf, sizeof(FrameUBO));
        write_buf_set(vk, o->cloudSet[i], 7, SB, o->sky[i].buf, sizeof(SkyGrid));
        write_buf_set(vk, o->cloudSet[i], 9, UB, adverts_table(r->adverts), sizeof(AdvertTable));
        write_tex_set(vk, o->cloudSet[i], 3, CIS, r->linearRepeat, r->cloudNoise.view, READ);
        write_tex_set(vk, o->cloudSet[i], 4, CIS, r->nearestClamp, o->depth.view, READ);
        write_tex_set(vk, o->cloudSet[i], 5, SI, VK_NULL_HANDLE, o->cloud.view, GEN);
        write_tex_set(vk, o->cloudSet[i], 6, SI, VK_NULL_HANDLE, o->cloudDist.view, GEN);
        write_tex_set(vk, o->cloudSet[i], 8, SI, VK_NULL_HANDLE, o->mist.view, GEN);
        ai.pSetLayouts = &o->resolveLayout;
        VK_CHECK(vkAllocateDescriptorSets(vk->device, &ai, &o->resolve[i]));
        write_buf_set(vk, o->resolve[i], 0, UB, o->ubo[i].buf, sizeof(FrameUBO));
        write_tex_set(vk, o->resolve[i], 3, CIS, r->nearestClamp, o->color.view, READ);
        write_tex_set(vk, o->resolve[i], 4, CIS, r->nearestClamp, o->depth.view, READ);
        write_tex_set(vk, o->resolve[i], 5, SI, VK_NULL_HANDLE, o->cube.view, GEN);
    }
    ai.pSetLayouts = &r->cloudCompLayout;
    VK_CHECK(vkAllocateDescriptorSets(vk->device, &ai, &o->cloudComp));
    write_tex_set(vk, o->cloudComp, 0, CIS, r->nearestClamp, o->cloud.view, GEN);
    write_tex_set(vk, o->cloudComp, 1, CIS, r->nearestClamp, o->cloudDist.view, GEN);
    write_tex_set(vk, o->cloudComp, 2, CIS, r->nearestClamp, o->depth.view, READ);
    write_tex_set(vk, o->cloudComp, 3, CIS, r->nearestClamp, o->mist.view, GEN);
}

void outside_gpu_destroy(Renderer *r) {
    OutsideGpu *o = r->outside;
    VkCore *vk = r->vk;
    vkDestroyPipeline(vk->device, o->resolvePipe, NULL);
    vkDestroyPipelineLayout(vk->device, o->resolvePL, NULL);
    vkDestroyDescriptorSetLayout(vk->device, o->resolveLayout, NULL);
    vkDestroyDescriptorPool(vk->device, o->pool, NULL);
    Image *im[9] = { &o->cube, &o->colorMs, &o->reflMs, &o->depthMs, &o->color, &o->depth, &o->cloud, &o->cloudDist, &o->mist };
    for (int i = 0; i < 9; ++i) vk_image_destroy(vk, im[i]);
    for (int i = 0; i < MAX_FRAMES; ++i) { vk_buffer_destroy(vk, &o->ubo[i]); vk_buffer_destroy(vk, &o->sky[i]); }
    free(o);
    r->outside = NULL;
}

/* The frame's uniforms (u, its eye at cam) as the face's eye has them: all that is relative to the eye moved over to it, and what is
 * the screen's, or only near the eye's, turned off. */
static void face_uniforms(Renderer *r, const FrameUBO *u, const double cam[3], int face, uint32_t tower, FrameUBO *f) {
    OutsideGpu *o = r->outside;
    const float d[3] = { (float)(cam[0] - o->from[0]), (float)(cam[1] - o->from[1]), (float)(cam[2] - o->from[2]) };
    vec3 right, up, fwd;
    face_axes(face, &right, &up, &fwd);
    *f = *u;
    f->viewProj = f->prevViewProj = o->view;
    f->rayBasis = mat4_identity();
    const vec3 axes[3] = { right, up, fwd };
    for (int k = 0; k < 3; ++k) { f->rayBasis.m[4 * k] = axes[k].x; f->rayBasis.m[4 * k + 1] = axes[k].y; f->rayBasis.m[4 * k + 2] = axes[k].z; }
    for (int k = 0; k < 3; ++k) f->camPos[k] = (float)o->from[k];
    f->camFwd[0] = fwd.x; f->camFwd[1] = fwd.y; f->camFwd[2] = fwd.z;
    f->screen[0] = f->screen[1] = (float)DRAWN;
    f->screen[2] = f->screen[3] = 1.0f / DRAWN;
    f->shelter[0] = f->shelter[1] = 1e6f;                          /* (nowhere near: nothing is under cover) */
    f->shadow[1] = (float)(((int)u->shadow[1] & (8 | 16)) | 64);   /* the vendors' hours as forced; RELIEF_OFF; no shadows, no debug view */
    for (int i = 0; i < CLOUD_CITIES; ++i) { f->cities[i][0] += d[0]; f->cities[i][1] += d[2]; }
    f->doorInfo[0] = 0;
    f->wakeInfo[0] = 0.0f;
    frame_ground(o->from, f);
    f->grass[2] = f->grass[3] = 0.0f;                              /* no blades: the ground stands for them */
    memset(f->landGrid, 0, sizeof(f->landGrid));
    for (int i = 0; i < LAND_GRID * LAND_GRID; ++i) {              /* no lamps on the land: their records are the frame's */
        ((int32_t *)f->landCells)[i] = -1;
        float *b = (float *)f->landRects + 4 * i;
        b[0] = b[1] = 1e9f; b[2] = b[3] = -1e9f;
    }
    terrain_gpu_frame_levels(r, f->terrainLevel, f->terrainInfo, &f->terrainBlocks[0][0]);
    f->terrainInfo[2] = -1.0f;                                     /* the TLAS stands round the frame's eye */
    for (int l = 0; l < TERRAIN_CLIP_LEVELS; ++l) { f->terrainLevel[l].a[0] += d[0]; f->terrainLevel[l].a[1] += d[2]; }
    for (int k = 0; k < 6; ++k) f->officeCube[k][3] = 0.0f;
    f->office[0] = tower; f->office[1] = f->office[2] = UINT32_MAX; f->office[3] = 2u;
    f->outside[3] = 0.0f;
    f->changeInfo[0] = 0.0f;                                       /* the floors behind the windows are not drawn in it */
}

void outside_gpu_update(Renderer *r, int slot, const double cam[3], const FrameUBO *u, FrameUBO *mapped) {
    OutsideGpu *o = r->outside;
    const ChunksOffice *f = chunks_office_set(r->chunks);
    const double t0 = glfwGetTime();
    o->on = f && o->mode;
    if (!o->on) { o->have = false; o->filled = 0; return; }
    const double from[3] = { f->cx * (double)CHUNK_SIZE + 0.5 * ((double)f->mn[0] + f->mx[0]), (double)f->mn[1] + 0.3 + EYE_HEIGHT,   /* (mn is 0.3 under the slab: office_floor.c) */
                             f->cz * (double)CHUNK_SIZE + 0.5 * ((double)f->mn[2] + f->mx[2]) };
    if (!o->have || fabs(from[0] - o->from[0]) + fabs(from[1] - o->from[1]) + fabs(from[2] - o->from[2]) > 0.01) {
        memcpy(o->from, from, sizeof(from));
        o->have = true;
        o->filled = o->face = 0;
        o->began = t0;
    } else o->face = (o->face + 1) % 6;

    o->clear[0] = 0.5f * (f->mx[0] - f->mn[0]) + PLATE_MARGIN;
    o->clear[2] = 0.5f * (f->mx[2] - f->mn[2]) + PLATE_MARGIN;
    vec3 right, up, fwd;
    face_axes(o->face, &right, &up, &fwd);
    o->view = mat4_mul(mat4_perspective_rz(PI_F * 0.5f, 1.0f, fmaxf(o->clear[o->face >> 1], NEAR_PLANE), FAR_PLANE), mat4_view_rot(right, up, fwd));
    static FrameUBO local;   /* (made here, then copied out: the mapped one is slow to read back) */
    face_uniforms(r, u, cam, o->face, f->tower, &local);
    memcpy(o->ubo[slot].mapped, &local, sizeof(local));
    o->chunks = chunks_outside(r->chunks, slot, o->from, &o->view, NEAR_REACH);
    proxy_gpu_outside(r, slot, o->from, &o->view, DRAWN);
    chunks_sky_lights(r->chunks, o->from, (SkyGrid *)o->sky[slot].mapped);

    /* the scene's set and the terrain's, but for the buffers that are the eye's (this slot's last frame is over: frame_acquire). The
     * scene's changes as the interiors stream. */
    const uint32_t sb[21][2] = { { 2, 1 }, { 3, PBR_TEXTURE_COUNT }, { 4, 1 }, { 8, 1 }, { 9, 1 }, { 10, ADVERT_TABLE_SIZE }, { 11, 1 }, { 12, INTERIOR_IMAGES },
                                 { 13, 1 }, { 14, 1 }, { 15, 1 }, { 16, 1 }, { 17, 1 }, { 18, 1 }, { 5, 1 }, { 6, 1 }, { 7, 1 }, { 20, 1 }, { 27, 1 }, { 28, 1 }, { 34, 1 } };
    copy_set(r->vk, r->sceneSet[slot], o->scene[slot], sb, r->rt ? 21 : 14);
    if (!o->copied[slot]) {
        const uint32_t tb[6][2] = { { 1, 1 }, { 2, 1 }, { 3, PBR_TEXTURE_COUNT }, { 8, 1 }, { 10, 1 }, { 4, 1 } };
        copy_set(r->vk, terrain_gpu_set(r, slot), o->terrain[slot], tb, 6);
        o->copied[slot] = true;
    }

    if (o->filled < 6 && ++o->filled == 6) {   /* (it is drawn before anything reads it) */
        o->fillS = t0 - o->began;
        o->slowestFillS = fmax(o->slowestFillS, o->fillS);
        o->floors++;
    }
    for (int k = 0; k < 3; ++k) mapped->outside[k] = (float)(o->from[k] - cam[k]);
    mapped->outside[3] = o->filled == 6 ? (float)o->mode : 0.0f;
    o->ms = (glfwGetTime() - t0) * 1000.0;
    o->slowestMs = fmax(o->slowestMs, o->ms);
    o->frames++;
}

bool outside_gpu_whole(const Renderer *r) { return r->outside->have && r->outside->filled == 6; }

bool renderer_outside_stats(Renderer *r, char *buf, size_t n) {
    const OutsideGpu *o = r->outside;
    if (!o->frames) return false;
    snprintf(buf, n, "outside cube: %d a face, seen from (%.1f, %.1f, %.1f); %d chunks in the last face; whole %.2f s after its floor was there (slowest %.2f, of %d floors); the frame's part %.2f ms (slowest %.2f)",
             FACE, o->from[0], o->from[1], o->from[2], o->chunks, o->fillS, o->slowestFillS, o->floors, o->ms, o->slowestMs);
    return true;
}

#define COLOR  VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT
#define FS     VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT
#define CSH    VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT
#define DEPTHS (VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT)

static void record_face(Renderer *r, VkCommandBuffer cmd, int slot) {
    OutsideGpu *o = r->outside;
    const bool msaa = o->colorMs.img != VK_NULL_HANDLE;
    const VkImageAspectFlags C = VK_IMAGE_ASPECT_COLOR_BIT, D = VK_IMAGE_ASPECT_DEPTH_BIT;
    const VkImageLayout UNDEF = VK_IMAGE_LAYOUT_UNDEFINED, CATT = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, DATT = VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL;
    const VkAccessFlags2 CW = VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT, DW = VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT, DRW = DW | VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT;
    vk_image_barrier(cmd, o->reflMs.img, C, UNDEF, CATT, COLOR, CW, COLOR, CW, 0, 1);
    vk_image_barrier(cmd, o->color.img, C, UNDEF, CATT, CSH, 0, COLOR, CW, 0, 1);
    vk_image_barrier(cmd, o->depth.img, D, UNDEF, DATT, CSH | FS, 0, DEPTHS | COLOR, DRW | CW, 0, 1);
    if (msaa) {
        vk_image_barrier(cmd, o->colorMs.img, C, UNDEF, CATT, COLOR, CW, COLOR, CW, 0, 1);
        vk_image_barrier(cmd, o->depthMs.img, D, UNDEF, DATT, DEPTHS, DW, DEPTHS, DRW, 0, 1);
    }
    VkRenderingAttachmentInfo ca[2] = { { VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO }, { VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO } }, da = { VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO };
    ca[0].imageView = msaa ? o->colorMs.view : o->color.view;
    ca[1].imageView = o->reflMs.view;
    for (int i = 0; i < 2; ++i) { ca[i].imageLayout = CATT; ca[i].loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR; ca[i].storeOp = VK_ATTACHMENT_STORE_OP_DONT_CARE; }
    da.imageView = msaa ? o->depthMs.view : o->depth.view;
    da.imageLayout = DATT;
    da.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;   /* reverse-Z: 0 is infinitely far */
    if (msaa) {
        ca[0].resolveMode = VK_RESOLVE_MODE_AVERAGE_BIT; ca[0].resolveImageView = o->color.view; ca[0].resolveImageLayout = CATT;
        da.storeOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        da.resolveMode = VK_RESOLVE_MODE_SAMPLE_ZERO_BIT; da.resolveImageView = o->depth.view; da.resolveImageLayout = DATT;
    } else ca[0].storeOp = da.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    VkRenderingInfo ri = { VK_STRUCTURE_TYPE_RENDERING_INFO };
    ri.renderArea.extent = (VkExtent2D){ DRAWN, DRAWN };
    ri.layerCount = 1;
    ri.colorAttachmentCount = 2; ri.pColorAttachments = ca; ri.pDepthAttachment = &da;
    vkCmdBeginRendering(cmd, &ri);
    set_viewport(cmd, DRAWN, DRAWN);
    const float n = o->clear[o->face >> 1];
    if (n > NEAR_PLANE) {
        /* nothing nearer than the plate's edge: a projection of its own near plane, whose depth, a line in one over the distance as
         * the scene's is and 0 where that is, comes to the scene's over this range. So the shaders read it as any other. */
        const VkViewport vp = { 0, 0, (float)DRAWN, (float)DRAWN, 0.0f, (NEAR_PLANE * FAR_PLANE / n - NEAR_PLANE) / (FAR_PLANE - NEAR_PLANE) };
        vkCmdSetViewport(cmd, 0, 1, &vp);
    }
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, r->scenePL, 0, 1, &o->scene[slot], 0, NULL);
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, r->cityPipe);
    chunks_draw_outside(r->chunks, cmd, slot);
    proxy_gpu_draw_outside(r, cmd, slot);
    const VkDescriptorSet land[2] = { o->terrain[slot], o->scene[slot] };
    terrain_gpu_draw_from(r, cmd, land, r->prevCam, o->from, &o->view);   /* (prevCam: this frame's eye, since frame_uniforms) */
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, r->scenePL, 0, 1, &o->scene[slot], 0, NULL);
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, r->skyPipe);
    vkCmdDraw(cmd, 3, 1, 0, 0);
    vkCmdEndRendering(cmd);
}

/* The cloud march over the face, blended in as record_clouds does; then all of it into the cube. */
static void record_clouds_resolve(Renderer *r, VkCommandBuffer cmd, int slot) {
    OutsideGpu *o = r->outside;
    const VkImageAspectFlags C = VK_IMAGE_ASPECT_COLOR_BIT, D = VK_IMAGE_ASPECT_DEPTH_BIT;
    const VkImageLayout CATT = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, READ = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    const VkAccessFlags2 CW = VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT, SR = VK_ACCESS_2_SHADER_SAMPLED_READ_BIT, SW = VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT;
    vk_image_barrier(cmd, o->depth.img, D, VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL, READ, VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT | COLOR,
                     VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT | CW, CSH | FS, SR, 0, 1);
    const VkImage outs[3] = { o->cloud.img, o->cloudDist.img, o->mist.img };
    for (int i = 0; i < 3; ++i) vk_image_barrier(cmd, outs[i], C, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_GENERAL, FS, 0, CSH, SW, 0, 1);
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, r->cloudPipe);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, r->cloudPL, 0, 1, &o->cloudSet[slot], 0, NULL);
    vkCmdDispatch(cmd, (FACE + 7) / 8, (FACE + 7) / 8, 1);
    vk_memory_barrier(cmd, CSH, SW, FS, SR);
    vk_memory_barrier(cmd, COLOR, CW, COLOR, VK_ACCESS_2_COLOR_ATTACHMENT_READ_BIT | CW);
    VkRenderingAttachmentInfo ca = { VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO };
    ca.imageView = o->color.view;
    ca.imageLayout = CATT;
    ca.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
    ca.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    VkRenderingInfo ri = { VK_STRUCTURE_TYPE_RENDERING_INFO };
    ri.renderArea.extent = (VkExtent2D){ DRAWN, DRAWN };
    ri.layerCount = 1;
    ri.colorAttachmentCount = 1; ri.pColorAttachments = &ca;
    vkCmdBeginRendering(cmd, &ri);
    set_viewport(cmd, DRAWN, DRAWN);
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, r->cloudCompPipe);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, r->cloudCompPL, 0, 1, &o->cloudComp, 0, NULL);
    const CloudPush cp = { NEAR_PLANE, FAR_PLANE };
    vkCmdPushConstants(cmd, r->cloudCompPL, VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(cp), &cp);
    vkCmdDraw(cmd, 3, 1, 0, 0);
    vkCmdEndRendering(cmd);

    vk_image_barrier(cmd, o->color.img, C, CATT, READ, COLOR, CW, CSH, SR, 0, 1);
    vk_memory_barrier(cmd, FS | CSH, 0, CSH, SW);   /* the last frame may still be reading the cube */
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, o->resolvePipe);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, o->resolvePL, 0, 1, &o->resolve[slot], 0, NULL);
    const int32_t face = o->face;
    vkCmdPushConstants(cmd, o->resolvePL, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(face), &face);
    vkCmdDispatch(cmd, (FACE + 7) / 8, (FACE + 7) / 8, 1);
    vk_memory_barrier(cmd, CSH, SW, FS | CSH, SR);
}

void outside_gpu_record(Renderer *r, VkCommandBuffer cmd, int slot) {
    OutsideGpu *o = r->outside;
    if (!o->ready) {   /* the cube is bound by the scene's set from the start */
        VkImageMemoryBarrier2 b = { VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2 };
        b.srcStageMask = VK_PIPELINE_STAGE_2_NONE; b.dstStageMask = FS | CSH; b.dstAccessMask = VK_ACCESS_2_SHADER_SAMPLED_READ_BIT;
        b.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED; b.newLayout = VK_IMAGE_LAYOUT_GENERAL;
        b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        b.image = o->cube.img;
        b.subresourceRange = (VkImageSubresourceRange){ VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 6 };
        VkDependencyInfo di = { VK_STRUCTURE_TYPE_DEPENDENCY_INFO };
        di.imageMemoryBarrierCount = 1; di.pImageMemoryBarriers = &b;
        vkCmdPipelineBarrier2(cmd, &di);
        o->ready = true;
    }
    if (!o->on) return;
    record_face(r, cmd, slot);
    record_clouds_resolve(r, cmd, slot);
}
