#include "renderer_internal.h"

/* The glass of the office floor being explored (explorable interiors, EI4b).
 *
 * While a floor is drawn (chunks_office) the kit's glass leaves the scene pass for one of its own here, a sample a pixel over the
 * finished scene, after the clouds, the haze and the smoke: the glass colours and dims the city as it is seen from the floor, with its
 * weather. What is wet or filmed blurs and bends what lies behind it, read from a copy of the scene at half size with its mips.
 *
 * And the glass mirrors the room behind the viewer, which no screen-space trace can see. The floor is drawn into the six faces of a cube
 * round the eye, one a frame in turn, all six when it is new or the eye has jumped; each face keeps where the eye was, so what a ray
 * meets is looked up where it stands (shaders/city/office_glass.glsl: roomLook). */

static const uint32_t SPV_kit_cube_vert[] = {
#include "kit_cube.vert.inc"
};
static const uint32_t SPV_kit_cube_frag[] = {
#include "kit_cube.frag.inc"
};
static const uint32_t SPV_kit_cube_lit_frag[] = {
#include "kit_cube_lit.frag.inc"
};
static const uint32_t SPV_office_glass_frag[] = {
#include "office_glass.frag.inc"
};
static const uint32_t SPV_office_glass_rt_frag[] = {
#include "office_glass_rt.frag.inc"
};

#define CUBE_SIZE    512
#define CUBE_NEAR    0.05f
#define CUBE_FAR     200.0f
#define CUBE_JUMP    2.0     /* m: the eye further than this from a face's centre: all six again */
#define BEHIND_MIPS  5

struct OfficeGpu {
    VkPipelineLayout cubePL;
    VkPipeline cubePipe, glassPipe;
    VkSampler  trilinear;
    Image      cube, cubeMsaa, cubeDepth, behind;   /* a face is drawn at the scene's samples and resolved */
    VkImageView face[6];
    bool       cubeReady;        /* its images are in the layout they are read in */
    bool       active;           /* this frame: a floor is drawn, */
    int        nface, faces[6];  /* and these faces of its cube */
    int        next;
    uint32_t   version;          /* the floor the cube shows (ChunksOffice.version), 0 none */
    double     centre[6][3];
    float      unexpose[6];
    float      preExposed;       /* this frame's pre-exposure over its exposure, as record_bloom's */
    VkDescriptorPool behindPool;
    VkDescriptorSet  behindSet[BEHIND_MIPS];   /* bloom_down.comp's: the scene, or the mip before, into this one */
    VkImageView      behindMip[BEHIND_MIPS];
    mat4       view[6];
};

/* A face's view and projection from the eye: +x -x +y -y +z -z, as roomLook reads them. */
static mat4 cube_view(int f) {
    const int ax = f >> 1;
    const float s = f & 1 ? -1.0f : 1.0f;
    float fwd[3] = { 0 }, right[3] = { 0 }, up[3] = { 0 };
    fwd[ax] = s; right[(ax + 1) % 3] = -s; up[(ax + 2) % 3] = 1.0f;
    return mat4_mul(mat4_perspective_rz(PI_F * 0.5f, 1.0f, CUBE_NEAR, CUBE_FAR),
                    mat4_view_rot(v3(right[0], right[1], right[2]), v3(up[0], up[1], up[2]), v3(fwd[0], fwd[1], fwd[2])));
}

void office_gpu_create(Renderer *r) {
    VkCore *vk = r->vk;
    OfficeGpu *o = r->office = (OfficeGpu *)calloc(1, sizeof(OfficeGpu));
    if (!o) fatal("out of memory");
    o->cube = vk_image_array(vk, CUBE_SIZE, CUBE_SIZE, 6, 1, HDR_FORMAT, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT);
    for (int f = 0; f < 6; ++f) {
        VkImageViewCreateInfo ci = { VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO };
        ci.image = o->cube.img; ci.viewType = VK_IMAGE_VIEW_TYPE_2D; ci.format = HDR_FORMAT;
        ci.subresourceRange = (VkImageSubresourceRange){ VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, (uint32_t)f, 1 };
        VK_CHECK(vkCreateImageView(vk->device, &ci, NULL, &o->face[f]));
        o->view[f] = cube_view(f);
    }
    if (vk->msaa != VK_SAMPLE_COUNT_1_BIT)
        o->cubeMsaa = vk_image(vk, CUBE_SIZE, CUBE_SIZE, 1, HDR_FORMAT, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSIENT_ATTACHMENT_BIT, vk->msaa, VK_IMAGE_ASPECT_COLOR_BIT);
    o->cubeDepth = vk_image(vk, CUBE_SIZE, CUBE_SIZE, 1, DEPTH_FORMAT, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT, vk->msaa, VK_IMAGE_ASPECT_DEPTH_BIT);
    VkSamplerCreateInfo si = { VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO };
    si.magFilter = si.minFilter = VK_FILTER_LINEAR;
    si.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
    si.addressModeU = si.addressModeV = si.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    si.maxLod = VK_LOD_CLAMP_NONE;
    VK_CHECK(vkCreateSampler(vk->device, &si, NULL, &o->trilinear));
    const VkDescriptorPoolSize sizes[2] = { { VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, BEHIND_MIPS }, { VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, BEHIND_MIPS } };
    VkDescriptorPoolCreateInfo pi = { VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO };
    pi.maxSets = BEHIND_MIPS; pi.poolSizeCount = 2; pi.pPoolSizes = sizes;
    VK_CHECK(vkCreateDescriptorPool(vk->device, &pi, NULL, &o->behindPool));
    for (int m = 0; m < BEHIND_MIPS; ++m) {
        VkDescriptorSetAllocateInfo ai = { VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO };
        ai.descriptorPool = o->behindPool; ai.descriptorSetCount = 1; ai.pSetLayouts = &r->bloomLayout;
        VK_CHECK(vkAllocateDescriptorSets(vk->device, &ai, &o->behindSet[m]));
    }
    o->cubePL = make_pipeline_layout(vk, r->sceneLayout, sizeof(mat4), VK_SHADER_STAGE_VERTEX_BIT);
    for (int i = 0; i < MAX_FRAMES; ++i)
        write_tex_set(vk, r->sceneSet[i], 17, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, o->trilinear, o->cube.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
}

/* kit: the scene pass's kit pipeline, as it is made. (The cube's shading is without the shadow slots, which are the screen's.) */
void office_gpu_pipelines(Renderer *r, const GfxDesc *kit) {
    OfficeGpu *o = r->office;
    GfxDesc c = *kit;
    c.vs = SPV_kit_cube_vert; c.vsBytes = sizeof(SPV_kit_cube_vert);
    c.fs = r->rt ? SPV_kit_cube_lit_frag : SPV_kit_cube_frag;
    c.fsBytes = r->rt ? sizeof(SPV_kit_cube_lit_frag) : sizeof(SPV_kit_cube_frag);
    c.layout = o->cubePL;
    c.colorFormat2 = VK_FORMAT_UNDEFINED;
    o->cubePipe = make_graphics(r->vk, &c);
    GfxDesc g = *kit;
    g.fs = r->rt ? SPV_office_glass_rt_frag : SPV_office_glass_frag;
    g.fsBytes = r->rt ? sizeof(SPV_office_glass_rt_frag) : sizeof(SPV_office_glass_frag);
    g.samples = VK_SAMPLE_COUNT_1_BIT;
    g.colorFormat2 = VK_FORMAT_UNDEFINED;
    g.depthWrite = false;
    g.cull = false;
    g.dual = true;
    if (r->vk->dualBlend) o->glassPipe = make_graphics(r->vk, &g);
}

void office_gpu_destroy(Renderer *r) {
    OfficeGpu *o = r->office;
    VkCore *vk = r->vk;
    vkDestroyPipeline(vk->device, o->cubePipe, NULL);
    if (o->glassPipe) vkDestroyPipeline(vk->device, o->glassPipe, NULL);
    vkDestroyPipelineLayout(vk->device, o->cubePL, NULL);
    vkDestroySampler(vk->device, o->trilinear, NULL);
    vkDestroyDescriptorPool(vk->device, o->behindPool, NULL);
    for (int f = 0; f < 6; ++f) vkDestroyImageView(vk->device, o->face[f], NULL);
    vk_image_destroy(vk, &o->cube);
    vk_image_destroy(vk, &o->cubeMsaa);
    vk_image_destroy(vk, &o->cubeDepth);
    free(o);
    r->office = NULL;
}

void office_gpu_targets(Renderer *r) {
    OfficeGpu *o = r->office;
    const uint32_t w = (r->vk->extent.width + 1) / 2, h = (r->vk->extent.height + 1) / 2;
    uint32_t mips = 1;
    while (mips < BEHIND_MIPS && (w >> mips) >= 4 && (h >> mips) >= 4) mips++;
    o->behind = vk_image(r->vk, w, h, mips, HDR_FORMAT, VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
                         VK_SAMPLE_COUNT_1_BIT, VK_IMAGE_ASPECT_COLOR_BIT);
    for (uint32_t m = 0; m < mips; ++m) {
        o->behindMip[m] = vk_view(r->vk, o->behind.img, HDR_FORMAT, VK_IMAGE_ASPECT_COLOR_BIT, m, 1);
        write_tex_set(r->vk, o->behindSet[m], 0, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, o->trilinear, m ? o->behindMip[m - 1] : r->hdr.view,
                      m ? VK_IMAGE_LAYOUT_GENERAL : VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
        write_tex_set(r->vk, o->behindSet[m], 1, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, VK_NULL_HANDLE, o->behindMip[m], VK_IMAGE_LAYOUT_GENERAL);
    }
    for (int i = 0; i < MAX_FRAMES; ++i)
        write_tex_set(r->vk, r->sceneSet[i], 16, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, o->trilinear, o->behind.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
}
void office_gpu_free_targets(Renderer *r) {
    OfficeGpu *o = r->office;
    for (uint32_t m = 0; m < o->behind.mips; ++m) vkDestroyImageView(r->vk->device, o->behindMip[m], NULL);
    vk_image_destroy(r->vk, &o->behind);
}

bool office_gpu_active(const Renderer *r) { return r->office->active; }

/* The faces of the cube to draw this frame, their instances, and where each stands for the shaders. */
void office_gpu_update(Renderer *r, int slot, const double cam[3], FrameUBO *u) {
    OfficeGpu *o = r->office;
    int rec;
    const ChunksOffice *f = chunks_office(r->chunks, &rec);
    o->active = f != NULL && o->glassPipe != VK_NULL_HANDLE;
    o->nface = 0;
    o->preExposed = u->exposure[0] / u->exposure[2];
    if (o->active && f->inside) {
        bool all = o->version != f->version;
        for (int k = 0; k < 6; ++k) {
            const double dx = cam[0] - o->centre[k][0], dy = cam[1] - o->centre[k][1], dz = cam[2] - o->centre[k][2];
            all = all || dx * dx + dy * dy + dz * dz > CUBE_JUMP * CUBE_JUMP;
        }
        o->version = f->version;
        for (int k = 0; k < (all ? 6 : 1); ++k) { o->faces[o->nface++] = o->next; o->next = (o->next + 1) % 6; }
        const float at[3] = { (float)(f->cx * (double)CHUNK_SIZE - cam[0]), -(float)cam[1], (float)(f->cz * (double)CHUNK_SIZE - cam[2]) };
        for (int i = 0; i < o->nface; ++i) {
            const int k = o->faces[i];
            kit_cube_face(chunks_kit(r->chunks), slot, k, f->inst, f->ninst, at, rec, &o->view[k]);
            memcpy(o->centre[k], cam, sizeof(o->centre[k]));
            o->unexpose[k] = u->exposure[1];
        }
    } else if (!f) o->version = 0;
    for (int k = 0; k < 6; ++k) {
        for (int a = 0; a < 3; ++a) u->officeCube[k][a] = (float)(o->centre[k][a] - cam[a]);
        u->officeCube[k][3] = o->active && f->inside ? o->unexpose[k] : 0.0f;
    }
}

static void cube_barrier(VkCommandBuffer cmd, VkImage img, VkImageAspectFlags aspect, VkImageLayout from, VkImageLayout to, VkPipelineStageFlags2 ss,
                         VkAccessFlags2 sa, VkPipelineStageFlags2 ds, VkAccessFlags2 da, uint32_t layer, uint32_t layers) {
    VkImageMemoryBarrier2 b = { VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2 };
    b.srcStageMask = ss; b.srcAccessMask = sa; b.dstStageMask = ds; b.dstAccessMask = da;
    b.oldLayout = from; b.newLayout = to;
    b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.image = img;
    b.subresourceRange = (VkImageSubresourceRange){ aspect, 0, 1, layer, layers };
    VkDependencyInfo di = { VK_STRUCTURE_TYPE_DEPENDENCY_INFO };
    di.imageMemoryBarrierCount = 1; di.pImageMemoryBarriers = &b;
    vkCmdPipelineBarrier2(cmd, &di);
}

#define COLOR  VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT
#define FS     VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT
#define DEPTHS (VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT)

static void record_cube(Renderer *r, VkCommandBuffer cmd, int slot) {
    OfficeGpu *o = r->office;
    const VkAccessFlags2 CW = VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT, DW = VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT | VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT;
    if (!o->cubeReady) {
        cube_barrier(cmd, o->cube.img, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                     VK_PIPELINE_STAGE_2_NONE, 0, FS, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT, 0, 6);
        o->cubeReady = true;
    }
    for (int i = 0; i < o->nface; ++i) {
        const int k = o->faces[i];
        cube_barrier(cmd, o->cube.img, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, FS, 0, COLOR, CW, (uint32_t)k, 1);
        cube_barrier(cmd, o->cubeDepth.img, VK_IMAGE_ASPECT_DEPTH_BIT, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL, DEPTHS, DW, DEPTHS, DW, 0, 1);
        VkRenderingAttachmentInfo ca = { VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO }, da = { VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO };
        ca.imageView = o->face[k];
        ca.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        ca.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;   /* clear, alpha 0: a window */
        ca.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        if (o->cubeMsaa.img) {
            cube_barrier(cmd, o->cubeMsaa.img, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, COLOR, CW, COLOR, CW, 0, 1);
            ca.resolveMode = VK_RESOLVE_MODE_AVERAGE_BIT;
            ca.resolveImageView = ca.imageView;
            ca.resolveImageLayout = ca.imageLayout;
            ca.imageView = o->cubeMsaa.view;
            ca.storeOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        }
        da.imageView = o->cubeDepth.view;
        da.imageLayout = VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL;
        da.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
        da.storeOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        VkRenderingInfo ri = { VK_STRUCTURE_TYPE_RENDERING_INFO };
        ri.renderArea.extent = (VkExtent2D){ CUBE_SIZE, CUBE_SIZE };
        ri.layerCount = 1;
        ri.colorAttachmentCount = 1; ri.pColorAttachments = &ca; ri.pDepthAttachment = &da;
        vkCmdBeginRendering(cmd, &ri);
        set_viewport(cmd, CUBE_SIZE, CUBE_SIZE);
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, o->cubePipe);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, o->cubePL, 0, 1, &r->sceneSet[slot], 0, NULL);
        vkCmdPushConstants(cmd, o->cubePL, VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(mat4), &o->view[k]);
        kit_draw_cube(chunks_kit(r->chunks), cmd, slot, k);
        vkCmdEndRendering(cmd);
        cube_barrier(cmd, o->cube.img, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                     COLOR, CW, FS, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT, (uint32_t)k, 1);
    }
}

/* The finished scene at half size, and its mips, by the bloom's filter (bloom_down.comp, with no threshold). Its first step weighs a
 * pixel less the brighter it is: averaged plainly, one lone bright pixel (a lamp's head, a glint) becomes a glowing block in every
 * drop and film before it, that flashes as the view sways. Takes and leaves r->hdr as a colour attachment. */
static void record_behind(Renderer *r, VkCommandBuffer cmd, float preExposed) {
    OfficeGpu *o = r->office;
    const VkImageAspectFlags C = VK_IMAGE_ASPECT_COLOR_BIT;
    const VkPipelineStageFlags2 CS = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
    const VkAccessFlags2 R = VK_ACCESS_2_SHADER_SAMPLED_READ_BIT, W = VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT;
    vk_image_barrier(cmd, r->hdr.img, C, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, COLOR, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT, CS, R, 0, 1);
    vk_image_barrier(cmd, o->behind.img, C, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_GENERAL, FS, 0, CS, W, 0, o->behind.mips);
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, r->bloomDownPipe);
    for (uint32_t m = 0; m < o->behind.mips; ++m) {
        const BloomPush pc = { 0.0f, 0.0f, 1.0f, m == 0 ? 1 : 0, preExposed };
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, r->bloomPL, 0, 1, &o->behindSet[m], 0, NULL);
        vkCmdPushConstants(cmd, r->bloomPL, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(pc), &pc);
        vkCmdDispatch(cmd, ((o->behind.w >> m) + 7) / 8, ((o->behind.h >> m) + 7) / 8, 1);
        vk_image_barrier(cmd, o->behind.img, C, VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_GENERAL, CS, W, CS, R, m, 1);
    }
    vk_image_barrier(cmd, o->behind.img, C, VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, CS, W, FS, R, 0, o->behind.mips);
    vk_image_barrier(cmd, r->hdr.img, C, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, CS, 0, COLOR,
                     VK_ACCESS_2_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT, 0, 1);
}

/* After record_clouds: r->hdr is a colour attachment and the scene's depth (one sample of it) is being read. Leaves both so. */
void office_gpu_record(Renderer *r, VkCommandBuffer cmd, int slot) {
    OfficeGpu *o = r->office;
    if (!o->active) return;
    record_cube(r, cmd, slot);
    record_behind(r, cmd, o->preExposed);
    const Image *depth = r->vk->msaa != VK_SAMPLE_COUNT_1_BIT ? &r->depthResolve : &r->depth;
    const VkPipelineStageFlags2 READERS = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT | FS;
    vk_image_barrier(cmd, depth->img, VK_IMAGE_ASPECT_DEPTH_BIT, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_DEPTH_READ_ONLY_OPTIMAL,
                     READERS, 0, DEPTHS, VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT, 0, 1);
    VkRenderingAttachmentInfo ca = { VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO }, da = { VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO };
    ca.imageView = r->hdr.view;
    ca.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    ca.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
    ca.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    da.imageView = depth->view;
    da.imageLayout = VK_IMAGE_LAYOUT_DEPTH_READ_ONLY_OPTIMAL;
    da.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
    da.storeOp = VK_ATTACHMENT_STORE_OP_NONE;
    VkRenderingInfo ri = { VK_STRUCTURE_TYPE_RENDERING_INFO };
    ri.renderArea.extent = r->vk->extent;
    ri.layerCount = 1;
    ri.colorAttachmentCount = 1; ri.pColorAttachments = &ca; ri.pDepthAttachment = &da;
    vkCmdBeginRendering(cmd, &ri);
    set_viewport(cmd, r->vk->extent.width, r->vk->extent.height);
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, o->glassPipe);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, r->scenePL, 0, 1, &r->sceneSet[slot], 0, NULL);
    chunks_draw_kit_glass(r->chunks, cmd, slot);
    vkCmdEndRendering(cmd);
    vk_image_barrier(cmd, depth->img, VK_IMAGE_ASPECT_DEPTH_BIT, VK_IMAGE_LAYOUT_DEPTH_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                     DEPTHS, 0, READERS, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT, 0, 1);
}
