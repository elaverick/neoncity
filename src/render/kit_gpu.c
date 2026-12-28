#include "kit_gpu.h"
#include "models.h"
#include "rt.h"
#include "thread.h"
#include "city.h"
#include "pmodel.h"
#include "noodle_bar.h"
#include "plant.h"
#include "floor_build.h"
#include "hash.h"

/* The vendors' kit drawn instanced: see kit_gpu.h. */

#define KIT_MAX_INST  65536   /* a frame's drawn instances at most (4 MB a frame in flight) */
#define KIT_GROUPS    (PMK_COUNT * PM_LODS)
#define KIT_DRAWS     (KIT_GROUPS * 2)   /* and each again for its mirrored instances (EI4a) */
#define KIT_CUBE_INST  6144              /* a room cube's face's instances at most (EI4b) */
#define KIT_CUBE_DRAWS 512
#define KIT_L0_FAR    8.0f    /* m: L0 to here, */
#define KIT_L1_FAR    30.0f   /* L1 to here, L2 beyond (docs/noodle-bar-target.md) */
#define KIT_TRI_PX    0.15f   /* triangles a pixel a module's level may put on the screen (its bounding disc) */
#define KIT_PLANT_PX  12.0f   /* an office plant whose radius covers fewer pixels than this has its coarse level */
#define KIT_SEEN_RADIUS 0.2f  /* but of a floor seen from outside (EI9d) nothing larger than this goes before the floor does: stools, lamps, the coffee machine */
#define KIT_PX_GONE   0.6f    /* a module whose radius covers fewer pixels than this is not drawn */
#define KIT_FADE_K    200.0f  /* a module fades out by KIT_FADE_K times its radius (KIT_FADE_MIN .. KIT_DISTANCE) */
#define KIT_FADE_MIN  6.0f
#define KIT_RT_LOD    PM_LOD1 /* the level the modules' BLASes are built over */

/* HM5d1: the modules standing in for a part of a near house shell (kit_stands_in): drawn as far as it, never shrunk */
/* HM6c2: and the street's poles with their arms and cans, which the homes layer carries as far as it is drawn (its far
 * stand-in in the base layer gives way to it) */
static int kit_stands_in(int mod) {
    return mod == PMK_H_BALUSTRADE_STONE || mod == PMK_R_POLE_ROUND || mod == PMK_R_POLE_SQUARE || mod == PMK_R_POLE_TIMBER ||
           mod == PMK_R_ARM_TIMBER || mod == PMK_R_ARM_STEEL || mod == PMK_R_TRANSFORMER;
}

typedef struct KitGroup { uint32_t firstIndex, indexCount; int32_t vertexOffset; uint32_t nverts; } KitGroup;

struct KitGpu {
    VkCore  *vk;
    Rt      *rt;
    Buffer   verts, idx, staging;
    VkDeviceSize vertBytes, idxBytes;
    int      uploaded;
    uint64_t stagingFree;           /* the frame after which the staging buffer may go */
    KitGroup group[PMK_COUNT][PM_LODS];
    float    centre[PMK_COUNT][3], radius[PMK_COUNT], fade[PMK_COUNT];
    int      blas[PMK_COUNT];
    int      blasPending;           /* modules still to get a BLAS */

    Buffer   inst[MAX_FRAMES];      /* KitInstGPU, grouped (vertex buffer, per instance) */
    Buffer   cmds[MAX_FRAMES];      /* VkDrawIndexedIndirectCommand */
    uint32_t ncmd[MAX_FRAMES];      /* the opaque draws, */
    uint32_t nmirror[MAX_FRAMES];   /* those of mirrored instances, */
    uint32_t ncut[MAX_FRAMES];      /* what is cut by its alpha, */
    uint32_t nglass[MAX_FRAMES];    /* then the glass's */

    /* EI4b: the office floor as a face of its room cube sees it (kit_cube_*) */
    Buffer   cubeInst[MAX_FRAMES], cubeCmds[MAX_FRAMES];
    uint32_t ncube[6][2];           /* this frame's draws a face, plain and mirrored */

    /* this frame (kit_begin .. kit_end) */
    uint64_t frame;
    Frustum  fr;
    float    pixScale;              /* pixels a unit of tangent covers on the screen */
    KitInstGPU *cand;
    uint16_t   *key;
    uint32_t    ncand;
    KitStats    st;
    /* HM7b1c: the gates open this frame (kit_set_gates): their keys, how far open */
    uint32_t    gateKey[KIT_MAX_GATES];
    float       gateOpen[KIT_MAX_GATES];
    float       gateRest;           /* how far open every other gate stands */
    int         ngate;
};

/* Whether a module gets a BLAS: it casts, or only some of the office's own rays trace it: a light's own face, which casts nothing (the
 * probes': kit_rays), its panes, which let light by (EI7b: the probes', and RT_MASK_PANE), and a table lamp's shade, for its windows to
 * mirror (EI8: RT_MASK_SHADE) */
static bool traced(int m) { return pm_module_casts(m) || m == PMK_O_GLOW || m == PMK_O_PANE || m == PMK_O_SHADE; }

uint32_t kit_pane_look(const KitInst *inst) {
    if (inst->part & OPANE_WINDOW) return (uint32_t)inst->flags >> 8;
    return (uint32_t)(hash_float(hash_combine(inst->seed, 57u)) * 255.0f + 0.5f);   /* (blindAt's tilt, shaders/city/rooms.glsl) */
}

/* ------------------------------------------------------------- library --- */

typedef struct BuildCtx { PmMesh *mesh; } BuildCtx;
static void build_one(void *ctx, int i) {
    BuildCtx *b = (BuildCtx *)ctx;
    pm_module_mesh(i / PM_LODS, i % PM_LODS, &b->mesh[i]);
}

static int8_t snorm8(float x) { return (int8_t)lroundf(clampf(x, -1.0f, 1.0f) * 127.0f); }

KitGpu *kit_create(VkCore *vk, Rt *rt) {
    KitGpu *k = (KitGpu *)calloc(1, sizeof(KitGpu));
    if (!k) fatal("out of memory");
    k->vk = vk;
    k->rt = rt;
    double t0 = glfwGetTime();
    PmMesh *mesh = (PmMesh *)calloc(KIT_GROUPS, sizeof(PmMesh));
    if (!mesh) fatal("out of memory");
    pm_model_source = model_get;   /* (the condenser: the street's model, models.h) */
    static const PmPlantSource plants = { plant_defaults, plant_build, plant_mesh_free };
    pm_plant_source = &plants;
    BuildCtx bc = { mesh };
    int threads = cpu_count();
    thread_parallel_for(KIT_GROUPS, threads < 1 ? 1 : threads, build_one, &bc);

    uint32_t nv = 0, ni = 0;
    for (int i = 0; i < KIT_GROUPS; ++i) {
        if (mesh[i].nv > 65535u) {
            fprintf(stderr, "kit module %s level %d has %u vertices\n", pm_module(i / PM_LODS)->name, i % PM_LODS, mesh[i].nv);
            fatal("a kit module has more vertices than 16-bit indices hold");
        }
        nv += mesh[i].nv;
        ni += mesh[i].ni;
    }
    k->vertBytes = (VkDeviceSize)nv * sizeof(Vertex);
    k->idxBytes = ((VkDeviceSize)ni * sizeof(uint16_t) + 3) & ~(VkDeviceSize)3;
    VkMemoryPropertyFlags host = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
    k->staging = vk_buffer(vk, k->vertBytes + k->idxBytes, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, host);
    Vertex *vd = (Vertex *)k->staging.mapped;
    uint16_t *id = (uint16_t *)((uint8_t *)k->staging.mapped + k->vertBytes);
    uint32_t v0 = 0, i0 = 0;
    for (int i = 0; i < KIT_GROUPS; ++i) {
        const PmMesh *m = &mesh[i];
        int mod = i / PM_LODS, lod = i % PM_LODS;
        KitGroup *g = &k->group[mod][lod];
        g->firstIndex = i0; g->indexCount = m->ni; g->vertexOffset = (int32_t)v0; g->nverts = m->nv;
        for (uint32_t v = 0; v < m->nv; ++v) {
            const PmVertex *p = &m->v[v];
            Vertex *o = &vd[v0 + v];
            memset(o, 0, sizeof(*o));
            memcpy(o->pos, p->p, sizeof(o->pos));
            o->nrm[0] = snorm8(p->n[0]); o->nrm[1] = snorm8(p->n[1]); o->nrm[2] = snorm8(p->n[2]);
            o->uv[0] = p->uv[0]; o->uv[1] = p->uv[1];
            o->params[0] = MAT_KIT; o->params[1] = p->mat; o->params[2] = p->occ; o->params[3] = p->wear;
            o->aux = p->part;
        }
        for (uint32_t t = 0; t < m->ni; ++t) id[i0 + t] = (uint16_t)m->idx[t];
        if (lod == PM_LOD0) {   /* the module's bounding sphere, from its finest level */
            float lo[3] = { 1e30f, 1e30f, 1e30f }, hi[3] = { -1e30f, -1e30f, -1e30f };
            for (uint32_t v = 0; v < m->nv; ++v)
                for (int a = 0; a < 3; ++a) { lo[a] = minf(lo[a], m->v[v].p[a]); hi[a] = maxf(hi[a], m->v[v].p[a]); }
            float r2 = 0.0f;
            for (int a = 0; a < 3; ++a) k->centre[mod][a] = m->nv ? 0.5f * (lo[a] + hi[a]) : 0.0f;
            for (uint32_t v = 0; v < m->nv; ++v) {
                float dx = m->v[v].p[0] - k->centre[mod][0], dy = m->v[v].p[1] - k->centre[mod][1], dz = m->v[v].p[2] - k->centre[mod][2];
                r2 = maxf(r2, dx * dx + dy * dy + dz * dz);
            }
            k->radius[mod] = sqrtf(r2);
            /* an office floor's things never shrink away: there is one floor, and a lit lamp shows from one end of it to the other (EI8) */
            k->fade[mod] = pm_module_is_office(mod) ? KIT_DISTANCE * 4.0f / 3.0f : clampf(KIT_FADE_K * k->radius[mod], KIT_FADE_MIN, KIT_DISTANCE);
        }
        if (lod == PM_LODS - 1) {   /* nor past the reach of its coarsest level with anything in it */
            static const float REACH[PM_LODS] = { KIT_L0_FAR, KIT_L1_FAR, KIT_DISTANCE };
            int last = PM_LOD0;
            for (int l = 0; l < PM_LODS; ++l) if (mesh[mod * PM_LODS + l].ni) last = l;
            k->fade[mod] = minf(k->fade[mod], REACH[last]);
            /* HM5d1: a part the near house shell leaves to the kit (the Georgian balustrade over its parapet's base) is
             * drawn as far as that shell is (its far shell has the parapet whole) */
            if (kit_stands_in(mod)) k->fade[mod] = HOME_NEAR_DISTANCE + 40.0f;
        }
        v0 += m->nv;
        i0 += m->ni;
        k->st.libTris += (int)(m->ni / 3);
    }
    for (int i = 0; i < KIT_GROUPS; ++i) pm_mesh_free(&mesh[i]);
    free(mesh);

    VkBufferUsageFlags extra = vk->rt ? VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT | VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_BUILD_INPUT_READ_ONLY_BIT_KHR : 0;
    k->verts = vk_buffer(vk, k->vertBytes, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT | extra, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    k->idx = vk_buffer(vk, k->idxBytes, VK_BUFFER_USAGE_INDEX_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT | extra, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    for (int s = 0; s < MAX_FRAMES; ++s) {
        k->inst[s] = vk_buffer(vk, sizeof(KitInstGPU) * KIT_MAX_INST, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, host);
        k->cmds[s] = vk_buffer(vk, sizeof(VkDrawIndexedIndirectCommand) * KIT_DRAWS, VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT, host);
        k->cubeInst[s] = vk_buffer(vk, sizeof(KitInstGPU) * KIT_CUBE_INST * 6, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, host);
        k->cubeCmds[s] = vk_buffer(vk, sizeof(VkDrawIndexedIndirectCommand) * KIT_CUBE_DRAWS * 6, VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT, host);
    }
    k->cand = (KitInstGPU *)malloc(sizeof(KitInstGPU) * KIT_MAX_INST);
    k->key = (uint16_t *)malloc(sizeof(uint16_t) * KIT_MAX_INST);
    if (!k->cand || !k->key) fatal("out of memory");
    for (int m = 0; m < PMK_COUNT; ++m) {
        k->blas[m] = -1;
        if (rt && k->group[m][KIT_RT_LOD].indexCount >= 3 && k->radius[m] >= KIT_RT_RADIUS && traced(m)) k->blasPending++;
    }
    k->st.modules = PMK_COUNT;
    k->st.levels = PM_LODS;
    k->st.libMB = (double)(k->vertBytes + k->idxBytes) / (1024.0 * 1024.0);
    k->st.buildMs = (glfwGetTime() - t0) * 1000.0;
    printf("Vendor kit: %d modules at %d levels, %d triangles, %.1f MB, built in %.0f ms on %d threads\n",
           PMK_COUNT, PM_LODS, k->st.libTris, k->st.libMB, k->st.buildMs, threads);
    return k;
}

void kit_destroy(KitGpu *k) {
    if (!k) return;
    vk_buffer_destroy(k->vk, &k->verts);
    vk_buffer_destroy(k->vk, &k->idx);
    if (k->staging.buf) vk_buffer_destroy(k->vk, &k->staging);
    for (int s = 0; s < MAX_FRAMES; ++s) {
        vk_buffer_destroy(k->vk, &k->inst[s]);
        vk_buffer_destroy(k->vk, &k->cmds[s]);
        vk_buffer_destroy(k->vk, &k->cubeInst[s]);
        vk_buffer_destroy(k->vk, &k->cubeCmds[s]);
    }
    free(k->cand);
    free(k->key);
    free(k);
}

/* --------------------------------------------------------------- frame --- */

void kit_begin(KitGpu *k, VkCommandBuffer cmd, int slot, uint64_t frame, const mat4 *viewProj, uint32_t screenH) {
    (void)slot;
    k->frame = frame;
    if (!k->uploaded) {
        VkBufferCopy rv = { 0, 0, k->vertBytes }, ri = { k->vertBytes, 0, k->idxBytes };
        vkCmdCopyBuffer(cmd, k->staging.buf, k->verts.buf, 1, &rv);
        vkCmdCopyBuffer(cmd, k->staging.buf, k->idx.buf, 1, &ri);
        VkPipelineStageFlags2 readers = VK_PIPELINE_STAGE_2_VERTEX_ATTRIBUTE_INPUT_BIT | VK_PIPELINE_STAGE_2_INDEX_INPUT_BIT;
        if (k->rt) readers |= VK_PIPELINE_STAGE_2_ACCELERATION_STRUCTURE_BUILD_BIT_KHR | VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;   /* (kit_rays) */
        vk_memory_barrier(cmd, VK_PIPELINE_STAGE_2_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT, readers,
                          VK_ACCESS_2_VERTEX_ATTRIBUTE_READ_BIT | VK_ACCESS_2_INDEX_READ_BIT | (k->rt ? VK_ACCESS_2_SHADER_READ_BIT : 0));
        k->uploaded = 1;
        k->stagingFree = frame + MAX_FRAMES;
    } else if (k->staging.buf && frame > k->stagingFree) {
        vk_buffer_destroy(k->vk, &k->staging);
    }
    if (k->rt && k->blasPending) {   /* the modules' shadow casters, as the frame's build budget allows */
        VkDeviceAddress va = vk_buffer_address(k->vk, k->verts.buf), ia = vk_buffer_address(k->vk, k->idx.buf);
        for (int m = 0; m < PMK_COUNT; ++m) {
            const KitGroup *g = &k->group[m][KIT_RT_LOD];
            if (k->blas[m] >= 0 || g->indexCount < 3 || k->radius[m] < KIT_RT_RADIUS || !traced(m)) continue;   /* lights' glass and flames cast nothing */
            if (!rt_can_build(k->rt, slot, g->indexCount)) break;
            RtMesh rm = { va + (VkDeviceAddress)g->vertexOffset * sizeof(Vertex), ia + (VkDeviceAddress)g->firstIndex * sizeof(uint16_t),
                          (uint32_t)sizeof(Vertex), g->nverts, g->indexCount, VK_FORMAT_UNDEFINED };
            k->blas[m] = rt_build_mesh(k->rt, cmd, slot, &rm);
            if (k->blas[m] < 0) break;
            k->blasPending--;
            k->st.blas++;
        }
    }
    k->st.blasWaiting = k->blasPending;
    k->fr = frustum_from_matrix(*viewProj);
    /* the projection's y scale: viewProj's second row is the view's (orthonormal) up row scaled by it */
    float sy = sqrtf(viewProj->m[1] * viewProj->m[1] + viewProj->m[5] * viewProj->m[5] + viewProj->m[9] * viewProj->m[9]);
    k->pixScale = sy * 0.5f * (float)(screenH ? screenH : 1080u);
    k->ncand = 0;
    k->st.offered = 0;
    k->st.drawn[0] = k->st.drawn[1] = k->st.drawn[2] = 0;
    k->st.tris = 0;
    k->st.rtInstances = 0;
    k->st.leaves = 0;
}

static float smooth01(float a, float b, float x) {
    float t = clampf((x - a) / (b - a), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

void kit_set_gates(KitGpu *k, const uint32_t *key, const float *open, int n, float rest) {
    k->ngate = 0;
    k->gateRest = rest;
    for (int i = 0; i < n && k->ngate < KIT_MAX_GATES; ++i) { k->gateKey[k->ngate] = key[i]; k->gateOpen[k->ngate++] = open[i]; }
}

/* HM7b1c: a leaf's instances this frame: each one's frame turned about its hinge, or moved along its slide */
typedef struct LeafPose { uint32_t first, end; float c, s, hx, hz, dx, dz; } LeafPose;
static int leaf_poses(const KitGpu *k, const KitLeaf *leaf, uint32_t nleaf, LeafPose *out, int max) {
    int n = 0;
    if (!k->ngate && k->gateRest <= 0.0f) return 0;
    for (uint32_t i = 0; i < nleaf && n < max; ++i) {
        const KitLeaf *l = &leaf[i];
        float e = k->gateRest;
        for (int g = 0; g < k->ngate; ++g) if (k->gateKey[g] == l->key) { e = k->gateOpen[g]; break; }
        if (e <= 0.0f) continue;
        LeafPose *p = &out[n++];
        p->first = l->first; p->end = l->first + l->n;
        p->c = cosf(l->angle * e); p->s = sinf(l->angle * e);
        p->hx = l->h[0]; p->hz = l->h[1];
        p->dx = l->slide[0] * e; p->dz = l->slide[1] * e;
    }
    return n;
}

/* Is the instance mirrored? Only the office's are drawn so. */
static int mirrored(const float *x) {
    return x[0] * (x[5] * x[10] - x[6] * x[9]) - x[1] * (x[4] * x[10] - x[6] * x[8]) + x[2] * (x[4] * x[9] - x[5] * x[8]) < 0.0f;
}

void kit_add(KitGpu *k, int slot, const KitInst *inst, uint32_t n, const KitLeaf *leaf, uint32_t nleaf, const float origin[3], int rec, uint32_t mask) {
    LeafPose pose[512];
    const int npose = leaf_poses(k, leaf, nleaf, pose, 512);
    int pc = 0;
    for (uint32_t i = 0; i < n; ++i) {
        const KitInst *ki = &inst[i];
        KitInst moved;
        /* (the leaves run in their instances' order: one cursor) */
        while (pc < npose && i >= pose[pc].end) pc++;
        if (pc < npose && i >= pose[pc].first) {
            /* (gate_turn's sense: x' = x c - z s, z' = x s + z c, about the hinge; then the slide) */
            const LeafPose *q = &pose[pc];
            moved = *ki;
            for (int c = 0; c < 4; ++c) {
                float x = ki->xf[c], z = ki->xf[8 + c];
                if (c == 3) { x -= q->hx; z -= q->hz; }
                moved.xf[c] = x * q->c - z * q->s;
                moved.xf[8 + c] = x * q->s + z * q->c;
                if (c == 3) { moved.xf[3] += q->hx + q->dx; moved.xf[11] += q->hz + q->dz; }
            }
            ki = &moved;
            k->st.leaves++;
        }
        int m = ki->module;
        if (m >= PMK_COUNT) continue;
        /* SF4: the vendor's hours: what shows only while it is open (stools, flames, the A-frame) or shut (the
         * shutters, the stools up on the counter) is neither drawn nor casts outside them */
        const int open = nb_open_now(ki->hours);
        if ((ki->show == NB_SHOW_OPEN && !open) || (ki->show == NB_SHOW_SHUT && open)) continue;
        k->st.offered++;
        const float *x = ki->xf, *ce = k->centre[m];
        float sc = sqrtf(x[0] * x[0] + x[4] * x[4] + x[8] * x[8]);
        /* its sphere for culling: stretched the most any way (a vine's card is stretched up a wall far more than across it) */
        float sMax = maxf(sc, maxf(sqrtf(x[1] * x[1] + x[5] * x[5] + x[9] * x[9]), sqrtf(x[2] * x[2] + x[6] * x[6] + x[10] * x[10])));
        if (pm_module_is_office(m)) sc = sMax;   /* EI3: a wall is a box stretched along its length, whichever axis that is */
        /* its module's frame to camera-relative; its sphere's centre there */
        float row[3][4], c[3];
        for (int r = 0; r < 3; ++r) {
            row[r][0] = x[r * 4 + 0]; row[r][1] = x[r * 4 + 1]; row[r][2] = x[r * 4 + 2];
            row[r][3] = x[r * 4 + 3] + origin[r];
            c[r] = row[r][0] * ce[0] + row[r][1] * ce[1] + row[r][2] * ce[2] + row[r][3];
        }
        float rad = k->radius[m] * sc, d = sqrtf(c[0] * c[0] + c[1] * c[1] + c[2] * c[2]);
        if (!mask) {   /* EI9d: no ray's (a floor seen from outside) */
        } else if (k->rt && k->blas[m] >= 0 && m == PMK_O_PANE) {   /* the building's own glass and its blinds; a meeting room's hinders no ray */
            if (mask == RT_MASK_OFFICE && (ki->part & (OPANE_WINDOW | OPANE_BLIND)) && d < KIT_RT_RANGE + rad) {
                rt_add_instance_xf(k->rt, slot, k->blas[m], (const float (*)[4])row, RT_MASK_PANE, RT_INST_CITY | (uint32_t)ki->part << 2 | kit_pane_look(ki) << 10, false);
                k->st.rtInstances++;
            }
        } else if (k->rt && k->blas[m] >= 0 && m != PMK_O_GLOW && rad >= KIT_RT_RADIUS && d < KIT_RT_RANGE + rad) {
            rt_add_instance_xf(k->rt, slot, k->blas[m], (const float (*)[4])row, m == PMK_O_SHADE ? RT_MASK_SHADE : mask, RT_INST_CITY, true);
            k->st.rtInstances++;
        }
        if (rec < 0) continue;
        float fade = mask ? k->fade[m] * sc : 1e9f;
        if (d > fade) continue;
        float px = rad / maxf(d, 0.05f) * k->pixScale;
        if (px < KIT_PX_GONE && (mask || rad < KIT_SEEN_RADIUS)) continue;
        const float rc = k->radius[m] * sMax;
        if (!frustum_test_aabb(&k->fr, v3(c[0] - rc, c[1] - rc, c[2] - rc), v3(c[0] + rc, c[1] + rc, c[2] + rc))) continue;
        /* the finest level its distance allows, made coarser while it would put more than KIT_TRI_PX
         * triangles on each pixel the module covers and a coarser level has anything in it (a level left
         * empty, as rivets' past L0 and bolts' past L1, is not drawn) */
        int lod = d < KIT_L0_FAR ? PM_LOD0 : d < KIT_L1_FAR ? PM_LOD1 : PM_LOD2;
        float area = 3.14159265f * px * px;
        /* an office floor's plants keep their leaves (EI8): the coarse level has few, and by triangles a pixel it began 4 m off */
        const bool plant = m >= PMK_O_PLANT && m < PMK_O_PLANT + OFFICE_PLANTS;
        if (plant) lod = px < KIT_PLANT_PX ? PM_LOD2 : lod < PM_LOD1 ? lod : PM_LOD1;
        for (; !plant;) {
            int next = lod + 1;
            while (next < PM_LODS && !k->group[m][next].indexCount) next++;
            if (next >= PM_LODS || (float)(k->group[m][lod].indexCount / 3) <= KIT_TRI_PX * area) break;
            lod = next;
        }
        const int pane = m == PMK_O_PANE;   /* one draw of them, in the order they were given (EI4b: the windows, then what stands before them) */
        if (pane) lod = PM_LOD0;
        while (!mask && lod > PM_LOD0 && !k->group[m][lod].indexCount) lod--;   /* what has no coarse level keeps the last it has */
        if (k->group[m][lod].indexCount == 0) continue;
        if (k->ncand >= KIT_MAX_INST) continue;
        /* shrinking into its centre over the last quarter of its fade distance (a stand-in for the shell's part not) */
        float s = kit_stands_in(m) ? 1.0f : 1.0f - smooth01(0.75f * fade, fade, d);
        KitInstGPU *o = &k->cand[k->ncand];
        for (int r = 0; r < 3; ++r) {
            float lin = row[r][0] * ce[0] + row[r][1] * ce[1] + row[r][2] * ce[2];
            o->row[r][0] = row[r][0] * s; o->row[r][1] = row[r][1] * s; o->row[r][2] = row[r][2] * s;
            o->row[r][3] = row[r][3] + (1.0f - s) * lin;
        }
        o->seed = ki->seed;
        o->chunk = (uint32_t)rec | (open ? 0u : KIT_INST_SHUT);   /* kit.vert: its lit glass dark */
        o->part = ki->part | (uint32_t)ki->flags << 8 | (uint32_t)(uint8_t)ki->grime << 24;   /* NB7: the cooking's grime, kit.vert */
        memcpy(&o->base, &ki->base, 4);
        k->key[k->ncand++] = (uint16_t)(m * PM_LODS + lod + (pm_module_is_office(m) && !pane && mirrored(x) ? KIT_GROUPS : 0));
        k->st.drawn[lod]++;
        k->st.tris += k->group[m][lod].indexCount / 3;
    }
}

void kit_end(KitGpu *k, int slot) {
    static uint32_t count[KIT_DRAWS], first[KIT_DRAWS], fill[KIT_DRAWS];
    memset(count, 0, sizeof(count));
    for (uint32_t i = 0; i < k->ncand; ++i) count[k->key[i]]++;
    uint32_t at = 0;
    for (int g = 0; g < KIT_DRAWS; ++g) { first[g] = at; at += count[g]; }
    KitInstGPU *dst = (KitInstGPU *)k->inst[slot].mapped;
    memcpy(fill, first, sizeof(fill));
    for (uint32_t i = 0; i < k->ncand; ++i) dst[fill[k->key[i]]++] = k->cand[i];
    VkDrawIndexedIndirectCommand *c = (VkDrawIndexedIndirectCommand *)k->cmds[slot].mapped;
    uint32_t nc = 0;
    /* the modules cut by their alpha (pm_module_cut: the vines' cards) last: a cut pixel still writes its depth, so
     * nothing of the kit behind it may come after; the glass after them, its own draws (kit_draw_glass) */
    uint32_t from[5] = { 0 };
    for (int pass = 0; pass < 4; ++pass) {   /* the opaque, the mirrored, the cut, the glass (seen from both sides, mirrored or not) */
        from[pass] = nc;
        for (int g = 0; g < KIT_DRAWS; ++g) {
            const int mod = g % KIT_GROUPS / PM_LODS;
            if (!count[g] || (pm_module_glass(mod) ? 3 : pm_module_cut(mod) ? 2 : g >= KIT_GROUPS) != pass) continue;
            const KitGroup *gr = &k->group[mod][g % PM_LODS];
            c[nc].indexCount = gr->indexCount;
            c[nc].instanceCount = count[g];
            c[nc].firstIndex = gr->firstIndex;
            c[nc].vertexOffset = gr->vertexOffset;
            c[nc].firstInstance = first[g];
            nc++;
        }
    }
    k->ncmd[slot] = from[1];
    k->nmirror[slot] = from[2] - from[1];
    k->ncut[slot] = from[3] - from[2];
    k->nglass[slot] = nc - from[3];
    k->st.draws = (int)nc;
}

static void draw_of(KitGpu *k, VkCommandBuffer cmd, const Buffer *inst, const Buffer *cmds, uint32_t first, uint32_t n) {
    if (!n || !k->uploaded) return;
    VkBuffer bufs[2] = { k->verts.buf, inst->buf };
    VkDeviceSize offs[2] = { 0, 0 };
    vkCmdBindVertexBuffers(cmd, 0, 2, bufs, offs);
    vkCmdBindIndexBuffer(cmd, k->idx.buf, 0, VK_INDEX_TYPE_UINT16);
    if (k->vk->mdi) {
        vkCmdDrawIndexedIndirect(cmd, cmds->buf, (VkDeviceSize)first * sizeof(VkDrawIndexedIndirectCommand), n,
                                 sizeof(VkDrawIndexedIndirectCommand));
    } else {
        const VkDrawIndexedIndirectCommand *c = (const VkDrawIndexedIndirectCommand *)cmds->mapped + first;
        for (uint32_t i = 0; i < n; ++i)
            vkCmdDrawIndexed(cmd, c[i].indexCount, c[i].instanceCount, c[i].firstIndex, c[i].vertexOffset, c[i].firstInstance);
    }
}

static void draw_range(KitGpu *k, VkCommandBuffer cmd, int slot, uint32_t first, uint32_t n) {
    draw_of(k, cmd, &k->inst[slot], &k->cmds[slot], first, n);
}

/* EI4b: the opaque instances a face of the room cube sees, at the level a picture so small needs, grouped as kit_end does. */
void kit_cube_face(KitGpu *k, int slot, int face, const KitInst *inst, uint32_t n, const float origin[3], int rec, const mat4 *viewProj) {
    static uint32_t count[KIT_DRAWS], at[KIT_DRAWS];
    static uint16_t key[KIT_CUBE_INST];
    static KitInstGPU cand[KIT_CUBE_INST];
    const Frustum fr = frustum_from_matrix(*viewProj);
    uint32_t nc = 0;
    memset(count, 0, sizeof(count));
    for (uint32_t i = 0; i < n && nc < KIT_CUBE_INST; ++i) {
        const KitInst *ki = &inst[i];
        const int m = ki->module;
        if (m >= PMK_COUNT || pm_module_glass(m)) continue;
        const float *x = ki->xf, *ce = k->centre[m];
        float s2 = 0.0f, c[3];
        for (int a = 0; a < 3; ++a) s2 = maxf(s2, x[a] * x[a] + x[4 + a] * x[4 + a] + x[8 + a] * x[8 + a]);
        for (int r = 0; r < 3; ++r) c[r] = x[r * 4] * ce[0] + x[r * 4 + 1] * ce[1] + x[r * 4 + 2] * ce[2] + x[r * 4 + 3] + origin[r];
        const float rad = k->radius[m] * sqrtf(s2), d = sqrtf(c[0] * c[0] + c[1] * c[1] + c[2] * c[2]);
        if (rad < 0.004f * d || !frustum_test_aabb(&fr, v3(c[0] - rad, c[1] - rad, c[2] - rad), v3(c[0] + rad, c[1] + rad, c[2] + rad))) continue;
        int lod = d < 3.0f ? PM_LOD1 : PM_LOD2;
        while (lod > 0 && !k->group[m][lod].indexCount) lod--;
        if (!k->group[m][lod].indexCount) continue;
        KitInstGPU *o = &cand[nc];
        for (int r = 0; r < 3; ++r) { memcpy(o->row[r], x + r * 4, sizeof(o->row[r])); o->row[r][3] += origin[r]; }
        o->seed = ki->seed; o->chunk = (uint32_t)rec;
        o->part = ki->part | (uint32_t)ki->flags << 8 | (uint32_t)(uint8_t)ki->grime << 24;
        memcpy(&o->base, &ki->base, 4);
        key[nc] = (uint16_t)(m * PM_LODS + lod + (mirrored(x) ? KIT_GROUPS : 0));
        count[key[nc++]]++;
    }
    VkDrawIndexedIndirectCommand *c = (VkDrawIndexedIndirectCommand *)k->cubeCmds[slot].mapped + face * KIT_CUBE_DRAWS;
    KitInstGPU *dst = (KitInstGPU *)k->cubeInst[slot].mapped;
    uint32_t first = (uint32_t)face * KIT_CUBE_INST, nd = 0;
    k->ncube[face][0] = 0;
    for (int g = 0; g < KIT_DRAWS; ++g) {
        if (g == KIT_GROUPS) k->ncube[face][0] = nd;
        at[g] = first;
        if (!count[g] || nd >= KIT_CUBE_DRAWS) continue;
        const KitGroup *gr = &k->group[g % KIT_GROUPS / PM_LODS][g % PM_LODS];
        c[nd++] = (VkDrawIndexedIndirectCommand){ gr->indexCount, count[g], gr->firstIndex, gr->vertexOffset, first };
        first += count[g];
    }
    k->ncube[face][1] = nd - k->ncube[face][0];
    for (uint32_t i = 0; i < nc; ++i) dst[at[key[i]]++] = cand[i];
}
void kit_draw_cube(KitGpu *k, VkCommandBuffer cmd, int slot, int face) {
    for (int m = 0; m < 2; ++m) {
        vkCmdSetFrontFace(cmd, m ? VK_FRONT_FACE_CLOCKWISE : VK_FRONT_FACE_COUNTER_CLOCKWISE);
        draw_of(k, cmd, &k->cubeInst[slot], &k->cubeCmds[slot], (uint32_t)face * KIT_CUBE_DRAWS + (m ? k->ncube[face][0] : 0), k->ncube[face][m]);
    }
}

void kit_draw(KitGpu *k, VkCommandBuffer cmd, int slot) {
    vkCmdSetFrontFace(cmd, VK_FRONT_FACE_COUNTER_CLOCKWISE);
    draw_range(k, cmd, slot, 0, k->ncmd[slot]);
    if (k->nmirror[slot]) {
        vkCmdSetFrontFace(cmd, VK_FRONT_FACE_CLOCKWISE);
        draw_range(k, cmd, slot, k->ncmd[slot], k->nmirror[slot]);
        vkCmdSetFrontFace(cmd, VK_FRONT_FACE_COUNTER_CLOCKWISE);
    }
    draw_range(k, cmd, slot, k->ncmd[slot] + k->nmirror[slot], k->ncut[slot]);
}
void kit_draw_glass(KitGpu *k, VkCommandBuffer cmd, int slot) {
    vkCmdSetFrontFace(cmd, VK_FRONT_FACE_COUNTER_CLOCKWISE);
    draw_range(k, cmd, slot, k->ncmd[slot] + k->nmirror[slot] + k->ncut[slot], k->nglass[slot]);
}

KitStats kit_stats(const KitGpu *k) { return k->st; }

/* --------------------------------------------- for rays that shade it --- */

KitRays kit_rays(const KitGpu *k, int m) {
    const KitGroup *g = &k->group[m][KIT_RT_LOD];
    KitRays r = { g->firstIndex, g->vertexOffset, k->blas[m], { k->centre[m][0], k->centre[m][1], k->centre[m][2] }, k->radius[m] };
    return r;
}
const Buffer *kit_vertices(const KitGpu *k) { return &k->verts; }
const Buffer *kit_indices(const KitGpu *k) { return &k->idx; }

uint64_t kit_rays_stamp(const KitGpu *k, int first) {
    uint64_t h = 1469598103934665603ull;
    if (k->rt) for (int m = first; m < PMK_COUNT; ++m) h = (h ^ rt_blas_address(k->rt, k->blas[m])) * 1099511628211ull;
    return h;
}
