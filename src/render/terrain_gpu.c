#include "renderer_internal.h"
#include "terrain.h"
#include "thread.h"

/* The terrain's GPU side. It draws the clipmap src/terrain keeps round the
 * camera and never generates terrain itself.
 *
 * Samples: every level's N x N slots in one device-local storage buffer, laid
 * out as the clipmap stores them (toroidally, TerrainSample's seven words
 * each), so a move uploads only the rectangles terrain_clip_update reports
 * dirty: a copy per row, through this frame slot's staging buffer.
 *
 * Mesh: one W x W grid of vertices, whose (i, j) the vertex shader takes from
 * gl_VertexIndex, so there is no vertex buffer. Index lists cover the whole
 * window (for the finest level drawn) or the ring round a hole where the
 * finer level is drawn. The finer window's corner lies 31 or 32 cells in from
 * this one's on each axis (the camera's side of its parent sample), so there
 * are four rings. Cells are split along the (i, j)-(i + 1, j + 1) diagonal,
 * as terrain_mesh_fill's hc assumes. Zero-area triangles line the window's
 * edge: there the level has blended into its parent, so each odd vertex lies
 * on the parent's edge, and these fill the hairline cracks rounding can open
 * at the T-junctions.
 *
 * Each list is cut into TILES x TILES tiles of the grid, one after another,
 * each tile's cells then its stretch of the edge. A frame draws the tiles of
 * each level whose bounds (terrain_clip_bounds) touch the view frustum, runs
 * of neighbours as one draw, from the finest level the screen-space error
 * asks for (terrain_clip_select) outwards. Culling only chooses what is drawn,
 * never what the clipmap holds.
 *
 * The camera-relative positions are built from doubles on the CPU (see
 * TerrainPush) and the heights are world Y, so the terrain stays exact
 * however far the camera goes.
 *
 * Fill: a worker thread owns the clipmap and runs terrain_clip_update, which
 * evaluates up to TERRAIN_CLIP_BUDGET heights (several milliseconds over
 * mountains), so the frame never waits for it. The render thread keeps
 * `shown`, the levels as the last finished update left them, without their
 * samples, to choose and cull what is drawn. Each frame, if the worker is
 * idle, it takes the finished update: the levels into `shown` and their dirty
 * rows into the frame's upload, read from the worker's samples while it waits.
 * Then it asks for the next update, at this frame's camera and with the
 * selection's level (TerrainClipmap.want). An update is taken whole, in one
 * frame, so the samples uploaded and the levels drawn always agree. The
 * windows can then trail the camera by a frame or more: each level blends
 * into its parent round the camera of its update (TerrainPush.morph), as
 * terrain_clip_morph does, while it is drawn round the camera of the frame.
 *
 * Frames (TerrainFrame): an update is made in the frame it was asked for in.
 * Within a lineage the samples stand. When the active frame changes lineage
 * every sample is another's. So a second clipmap, `ahead`, is made ready in
 * the frame the camera may change into next (terrain_gpu_ahead, from
 * Frames.ahead): a worker of its own refills it round the camera there, from
 * the level the view draws, on AHEAD_THREADS cores, then keeps it moving with
 * the camera as the worker does the drawn one. At the change the render
 * thread waits for both workers, swaps the two and uploads every sample of
 * the new one. If it isn't ready in that frame, the render thread refills the
 * levels the view draws round the camera at once on every core
 * (terrain_clip_refill) instead, a stall of a few tens of ms. Either way the
 * ground never goes missing, and the finer levels follow as updates fill
 * them. */

#define CLIP_N TERRAIN_CLIP_N
#define CLIP_W TERRAIN_CLIP_W
#define HOLE   ((CLIP_W - 1) / 2)     /* the finer window's side, in this level's cells */
#define LIST_WINDOW 4                 /* index lists 0-3: rings (hole offset 31 or 32 on x, + 2 * on z) */
#define TILE   18                     /* a tile's side, cells */
#define TILES  ((CLIP_W - 1) / TILE)
#define MAX_DRAWS (TERRAIN_CLIP_LEVELS * TILES * TILES)
/* Bounds round a tile's box, for the float positions the shader builds (m). */
#define TILE_MARGIN 0.5f

_Static_assert(TILES * TILE == CLIP_W - 1 && TILE % 2 == 0, "terrain tiles must cut the window evenly, along its edge's pairs of cells");
_Static_assert(TERRAIN_DISTANCE <= ((TERRAIN_CLIP_W - 1) / 2 - 1) * TERRAIN_CLIP_SPACING0 * (1 << (TERRAIN_CLIP_LEVELS - 1)),
               "TERRAIN_DISTANCE reaches past the coarsest clipmap window");
_Static_assert(TERRAIN_CLIP_W * TERRAIN_CLIP_W <= 65536, "the grid's vertices don't fit 16-bit indices");
_Static_assert(sizeof(TerrainSample) == 7 * sizeof(uint32_t), "terrain.vert reads a sample as 7 words");

struct TerrainGpu {
    TerrainClipmap clip;                  /* the worker's while it is busy; the render thread's while it is idle */
    TerrainClipmap shown;                 /* the last update taken: levels and their blocks, no samples */
    Thread        *worker;
    Mutex          lock;                  /* guards busy .. fillMs */
    CondVar        wake, idle;
    int            busy, done, quit;      /* an update asked for and running; finished and not yet taken */
    double         ask[2];                /* the camera (x, z) it was asked for at */
    const TerrainFrame *askFrame;         /* ...in this frame */
    int            evaluated;             /* the last finished update's heights, and its time on the worker */
    double         fillMs;
    /* the clipmap made ready in the frame ahead: its worker's while aheadBusy,
     * the render thread's otherwise; the rest guarded by lock */
    TerrainClipmap ahead;
    Thread        *aheadWorker;
    CondVar        aheadWake, aheadIdle;
    const TerrainFrame *aheadAsk;         /* the frame to make it ready in, NULL for none */
    double         aheadCam[2];           /* the camera there */
    int            aheadWant;             /* the level the view draws */
    uint64_t       aheadSeq, aheadSeen;   /* asks made, and the last its worker has answered */
    int            aheadBusy, aheadFresh, aheadMore;   /* running, a refill; the last update left work */
    const TerrainFrame *aheadIn;          /* the frame it holds, NULL for none */
    int            swaps, refills;        /* changes of lineage met with it, and without */
    double         aheadFillMs;           /* its last refill's time on its worker */
    TerrainFade    fade;                  /* which levels are drawn, blending as they change */
    double         lastTime;              /* of the last update (s) */
    Buffer         samples;              /* device local: LEVELS * N * N TerrainSamples */
    Buffer         staging[MAX_FRAMES];   /* host visible: one update's worth */
    VkBufferCopy  *copies;                /* one per uploaded row */
    Buffer         indices;               /* device local, uint16 */
    uint32_t       first[LIST_WINDOW + 1][TILES * TILES], count[LIST_WINDOW + 1][TILES * TILES];
    VkDescriptorPool pool;
    VkDescriptorSet  set[MAX_FRAMES];
    /* this frame's draws (plan_draws), each a run of one level's tiles */
    TerrainPush    push[TERRAIN_CLIP_LEVELS];
    struct { int level, cut, lit; uint32_t first, count; } draw[MAX_DRAWS];   /* cut: near a cave's mouth's hole (terrainCutPipe); lit: in the prepass */
    int            ndraw;
    /* the last frame's share, and the slowest so far (--shot prints them):
     * taking the update and staging its rows, the draw plan, in all; and the
     * slowest fill on the worker */
    int            drawn, tilesDrawn, tilesTotal, tilesCut, tilesLit;
    double         stageMs, planMs, updateMs, slowestMs, slowestFillMs;
    TerrainRt     *rt;                    /* the near levels in the shadows' TLAS (terrain_rt.c); NULL without ray tracing */
    int            dirty[TERRAIN_CLIP_LEVELS];   /* samples uploaded this frame, per level */
};

static int terrain_worker(void *arg) {
    TerrainGpu *t = (TerrainGpu *)arg;
    mutex_lock(&t->lock);
    for (;;) {
        while (!t->quit && !t->busy) cond_wait(&t->wake, &t->lock);
        if (t->quit) break;
        double x = t->ask[0], z = t->ask[1];
        terrain_frame_bind(t->askFrame);
        mutex_unlock(&t->lock);
        double t0 = glfwGetTime();
        int n = terrain_clip_update(&t->clip, x, z, TERRAIN_CLIP_BUDGET);
        double ms = (glfwGetTime() - t0) * 1000.0;
        mutex_lock(&t->lock);
        t->evaluated = n;
        t->fillMs = ms;
        t->busy = 0;
        t->done = 1;
        cond_broadcast(&t->idle);
    }
    mutex_unlock(&t->lock);
    return 0;
}

/* The ahead clipmap's worker: refilled when asked in a frame it doesn't hold,
 * else moved with the camera there, an update at a time, while asks come or
 * the last update left work. */
#define AHEAD_THREADS (cpu_count() / 4 > 1 ? cpu_count() / 4 : 1)
static int ahead_worker(void *arg) {
    TerrainGpu *t = (TerrainGpu *)arg;
    mutex_lock(&t->lock);
    for (;;) {
        while (!t->quit && (!t->aheadAsk || (t->aheadSeen == t->aheadSeq && !t->aheadMore))) cond_wait(&t->aheadWake, &t->lock);
        if (t->quit) break;
        const TerrainFrame *f = t->aheadAsk;
        double x = t->aheadCam[0], z = t->aheadCam[1];
        int fresh = t->aheadIn != f, more = 0;
        t->ahead.want = t->aheadWant;
        t->aheadSeen = t->aheadSeq;
        t->aheadIn = NULL;   /* until this is done */
        t->aheadBusy = 1;
        t->aheadFresh = fresh;
        mutex_unlock(&t->lock);
        terrain_frame_bind(f);
        double t0 = glfwGetTime();
        if (fresh) terrain_clip_refill(&t->ahead, x, z, t->ahead.want, AHEAD_THREADS);
        else more = terrain_clip_update(&t->ahead, x, z, TERRAIN_CLIP_BUDGET) > 0;
        terrain_frame_bind(NULL);
        mutex_lock(&t->lock);
        if (fresh) t->aheadFillMs = (glfwGetTime() - t0) * 1000.0;
        t->aheadIn = f;
        t->aheadMore = more;
        t->aheadBusy = 0;
        cond_broadcast(&t->aheadIdle);
    }
    mutex_unlock(&t->lock);
    return 0;
}

/* The clipmap's levels as the update just finished left them, without its
 * samples (the worker's), keeping the render thread's selection. */
static void take_levels(TerrainGpu *t) {
    int want = t->shown.want;
    t->shown = t->clip;
    t->shown.want = want;
    t->shown.storage = NULL;
    t->shown.scratch_h = NULL;
    t->shown.scratch_p = NULL;
    t->shown.scratch_s = NULL;
    for (int l = 0; l < TERRAIN_CLIP_LEVELS; ++l) t->shown.level[l].samples = NULL;
}

/* A triangle facing up (+y) seen from above, as the city's ground does
 * (emit_flat: counter-clockwise on screen), from grid vertices. */
static uint16_t *tri(uint16_t *o, int ai, int aj, int bi, int bj, int ci, int cj) {
    o[0] = (uint16_t)(aj * CLIP_W + ai);
    o[1] = (uint16_t)(bj * CLIP_W + bi);
    o[2] = (uint16_t)(cj * CLIP_W + ci);
    return o + 3;
}

/* Tile (tx, tz)'s cells outside [hx, hx + HOLE) x [hz, hz + HOLE) (no hole
 * if hx < 0), then its stretch of the edge's zero-area triangles: those whose
 * pair of cells it holds. For those the middle vertex is taken as nudged
 * inwards, where a crack would open, to wind them facing up. */
static uint16_t *build_tile(uint16_t *o, int hx, int hz, int tx, int tz) {
    for (int j = tz * TILE; j < tz * TILE + TILE; ++j)
        for (int i = tx * TILE; i < tx * TILE + TILE; ++i) {
            if (hx >= 0 && i >= hx && i < hx + HOLE && j >= hz && j < hz + HOLE) continue;
            o = tri(o, i, j, i + 1, j + 1, i + 1, j);
            o = tri(o, i, j, i, j + 1, i + 1, j + 1);
        }
    const int E = CLIP_W - 1;
    for (int k = 0; k + 2 <= E; k += 2) {
        int t = k / TILE;
        if (tz == 0 && tx == t)         o = tri(o, k, 0, k + 1, 0, k + 2, 0);     /* low z edge, inwards is +z */
        if (tz == TILES - 1 && tx == t) o = tri(o, k, E, k + 2, E, k + 1, E);     /* high z edge */
        if (tx == 0 && tz == t)         o = tri(o, 0, k, 0, k + 2, 0, k + 1);     /* low x edge, inwards is +x */
        if (tx == TILES - 1 && tz == t) o = tri(o, E, k, E, k + 1, E, k + 2);     /* high x edge */
    }
    return o;
}

/* Builds the five index lists, tile by tile, and uploads them, waiting for the copy. */
static void upload_indices(Renderer *r, TerrainGpu *t) {
    VkCore *vk = r->vk;
    const size_t cells = (size_t)(CLIP_W - 1) * (CLIP_W - 1), edge = 4 * ((CLIP_W - 1) / 2);
    const size_t windowIdx = 6 * cells + 3 * edge, ringIdx = 6 * (cells - (size_t)HOLE * HOLE) + 3 * edge;
    const size_t total = windowIdx + LIST_WINDOW * ringIdx;
    Buffer staging = vk_buffer(vk, total * sizeof(uint16_t), VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                               VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    uint16_t *base = (uint16_t *)staging.mapped, *o = base;
    for (int k = 0; k <= LIST_WINDOW; ++k) {
        uint16_t *start = o;
        int hx = k == LIST_WINDOW ? -1 : HOLE / 2 + (k & 1), hz = k == LIST_WINDOW ? -1 : HOLE / 2 + (k >> 1);
        for (int tile = 0; tile < TILES * TILES; ++tile) {
            uint16_t *tileStart = o;
            o = build_tile(o, hx, hz, tile % TILES, tile / TILES);
            t->first[k][tile] = (uint32_t)(tileStart - base);
            t->count[k][tile] = (uint32_t)(o - tileStart);
        }
        if ((size_t)(o - start) != (k == LIST_WINDOW ? windowIdx : ringIdx)) fatal("terrain: an index list came out the wrong length");
    }
    t->indices = vk_buffer(vk, total * sizeof(uint16_t), VK_BUFFER_USAGE_INDEX_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT |
                           (vk->rt ? VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_BUILD_INPUT_READ_ONLY_BIT_KHR | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT : 0),
                           VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);   /* (the window's list also builds terrain_rt.c's structures) */

    VkCommandBufferAllocateInfo ca = { VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO };
    ca.commandPool = r->cmdPool;
    ca.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    ca.commandBufferCount = 1;
    VkCommandBuffer cmd;
    VK_CHECK(vkAllocateCommandBuffers(vk->device, &ca, &cmd));
    VkCommandBufferBeginInfo bi = { VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO };
    bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    VK_CHECK(vkBeginCommandBuffer(cmd, &bi));
    VkBufferCopy bc = { 0, 0, total * sizeof(uint16_t) };
    vkCmdCopyBuffer(cmd, staging.buf, t->indices.buf, 1, &bc);
    VK_CHECK(vkEndCommandBuffer(cmd));
    VkSubmitInfo si = { VK_STRUCTURE_TYPE_SUBMIT_INFO };
    si.commandBufferCount = 1;
    si.pCommandBuffers = &cmd;
    VK_CHECK(vkQueueSubmit(vk->queue, 1, &si, VK_NULL_HANDLE));
    VK_CHECK(vkQueueWaitIdle(vk->queue));
    vkFreeCommandBuffers(vk->device, r->cmdPool, 1, &cmd);
    vk_buffer_destroy(vk, &staging);
}

void terrain_gpu_create(Renderer *r) {
    VkCore *vk = r->vk;
    TerrainGpu *t = (TerrainGpu *)calloc(1, sizeof(TerrainGpu));
    if (!t) fatal("out of memory allocating the terrain");
    r->terrain = t;
    terrain_clip_init(&t->clip);
    take_levels(t);
    terrain_fade_init(&t->fade);
    const VkDeviceSize sampleBytes = (VkDeviceSize)TERRAIN_CLIP_LEVELS * CLIP_N * CLIP_N * sizeof(TerrainSample);
    t->samples = vk_buffer(vk, sampleBytes, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                           VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    /* An update writes no more samples than the heights it evaluates, at most
     * its budget, or a row when it can't afford one (terrain_clip_update); a
     * refill writes them all (terrain_gpu_set_frame) */
    _Static_assert(TERRAIN_CLIP_BUDGET >= TERRAIN_CLIP_W, "a terrain update's staging must hold at least a row");
    for (int i = 0; i < MAX_FRAMES; ++i)
        t->staging[i] = vk_buffer(vk, sampleBytes, VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                                  VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    t->copies = (VkBufferCopy *)malloc(sizeof(VkBufferCopy) * TERRAIN_CLIP_BUDGET);
    if (!t->copies) fatal("out of memory allocating the terrain");
    upload_indices(r, t);
    uint32_t windowCount = 0;
    for (int tile = 0; tile < TILES * TILES; ++tile) windowCount += t->count[LIST_WINDOW][tile];
    t->rt = terrain_rt_create(r, t->samples.buf, sampleBytes, t->indices.buf, t->first[LIST_WINDOW][0], windowCount);

    VkDescriptorPoolSize sizes[3] = {
        { VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 3 * MAX_FRAMES },   /* the frame, the materials, the caves' holes (cave_gpu.c writes it) */
        { VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 3 * MAX_FRAMES },   /* samples, roads, the grass's patches (grass_gpu.c writes it) */
        { VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, PBR_TEXTURE_COUNT * MAX_FRAMES },
    };
    VkDescriptorPoolCreateInfo pci = { VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO };
    pci.maxSets = MAX_FRAMES;
    pci.poolSizeCount = 3;
    pci.pPoolSizes = sizes;
    VK_CHECK(vkCreateDescriptorPool(vk->device, &pci, NULL, &t->pool));
    for (int i = 0; i < MAX_FRAMES; ++i) {
        VkDescriptorSetAllocateInfo ai = { VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO };
        ai.descriptorPool = t->pool;
        ai.descriptorSetCount = 1;
        ai.pSetLayouts = &r->terrainLayout;
        VK_CHECK(vkAllocateDescriptorSets(vk->device, &ai, &t->set[i]));
        write_buf_set(vk, t->set[i], 0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, r->ubo[i].buf, sizeof(FrameUBO));
        write_buf_set(vk, t->set[i], 1, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, t->samples.buf, sampleBytes);
        VkDeviceSize roadBytes;
        VkBuffer roads = road_gpu_buffer(r, i, &roadBytes);
        write_buf_set(vk, t->set[i], 2, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, roads, roadBytes);
        write_material_set(r, t->set[i]);
    }

    mutex_init(&t->lock);
    cond_init(&t->wake);
    cond_init(&t->idle);
    cond_init(&t->aheadWake);
    cond_init(&t->aheadIdle);
    terrain_clip_init(&t->ahead);
    t->askFrame = terrain_frame();
    t->worker = thread_create(terrain_worker, t);
    t->aheadWorker = thread_create(ahead_worker, t);
}

void terrain_gpu_destroy(Renderer *r) {
    VkCore *vk = r->vk;
    TerrainGpu *t = r->terrain;
    if (!t) return;
    mutex_lock(&t->lock);
    t->quit = 1;
    cond_broadcast(&t->wake);
    cond_broadcast(&t->aheadWake);
    mutex_unlock(&t->lock);
    thread_join(t->worker);
    thread_join(t->aheadWorker);
    mutex_destroy(&t->lock);
    cond_destroy(&t->wake);
    cond_destroy(&t->idle);
    cond_destroy(&t->aheadWake);
    cond_destroy(&t->aheadIdle);
    terrain_clip_free(&t->ahead);
    vkDestroyDescriptorPool(vk->device, t->pool, NULL);
    terrain_rt_destroy(r, t->rt);
    vk_buffer_destroy(vk, &t->indices);
    for (int i = 0; i < MAX_FRAMES; ++i) vk_buffer_destroy(vk, &t->staging[i]);
    vk_buffer_destroy(vk, &t->samples);
    free(t->copies);
    terrain_clip_free(&t->clip);
    free(t);
    r->terrain = NULL;
}

/* Whether a tile's camera-relative box (mn, mx) lies where the city's lamps
 * light the land within SHADOW_FAR (shaders/terrain/land_lights.glsl), so the
 * depth prepass draws it (terrain_pre.frag) and the shadow passes trace its
 * lamps: within SHADOW_FAR of the camera, and in reach of a chunk's lights
 * (the shader's own test, with a metre to spare). */
static int tile_lit(const LandLights *ll, const float mn[3], const float mx[3]) {
    float nx = fmaxf(mn[0], fminf(0.0f, mx[0])), nz = fmaxf(mn[2], fminf(0.0f, mx[2]));
    if (nx * nx + nz * nz > SHADOW_FAR * SHADOW_FAR) return 0;
    const float R = 1.0f;
    for (int i = 0; i < LAND_GRID * LAND_GRID; ++i) {
        const float *b = ll->rect[i];
        if (mn[0] <= b[2] + R && mx[0] >= b[0] - R && mn[2] <= b[3] + R && mx[2] >= b[1] - R) return 1;
    }
    return 0;
}

/* This frame's draws: the levels from the finest the screen-space error asks
 * for (or the finest ready, if coarser), reached a level at a time as the
 * finest blends in or out (terrain_fade_step), the finest as a whole window,
 * each coarser one as the ring round its finer neighbour; of each, the tiles
 * in view. Positions are relative to this frame's camera, the blend into each
 * parent to the camera of the update the levels come from (c->cam). K comes
 * from viewProj's second row, the projection's 1 / tan(fovy / 2) times the
 * view's unit up axis. */
static void plan_draws(TerrainGpu *t, const double cam[3], const mat4 *viewProj, uint32_t height, double dt, const float (*holes)[2][3], int nholes,
                       const LandLights *land) {
    TerrainClipmap *c = &t->shown;
    t->ndraw = t->tilesDrawn = t->tilesTotal = t->tilesCut = t->tilesLit = 0;
    t->drawn = TERRAIN_CLIP_LEVELS;
    if (c->finest >= TERRAIN_CLIP_LEVELS) return;
    const float *m = viewProj->m;
    double K = 0.5 * height * sqrt((double)m[1] * m[1] + (double)m[5] * m[5] + (double)m[9] * m[9]);
    terrain_fade_step(&t->fade, c, terrain_clip_select(c, cam[1], K), dt);
    t->drawn = t->fade.shown;
    Frustum fr = frustum_from_matrix(*viewProj);
    /* Every level's corner is a whole number of its samples from the anchor,
     * a few tens of km at most, so its offset is exact in float. */
    const TerrainClipLevel *top = &c->level[TERRAIN_CLIP_LEVELS - 1];
    double ax = (double)top->origin[0] * top->spacing, az = (double)top->origin[1] * top->spacing;
    for (int l = t->drawn; l < TERRAIN_CLIP_LEVELS; ++l) {
        const TerrainClipLevel *lv = &c->level[l];
        TerrainPush *pc = &t->push[l];
        pc->anchor[0] = (float)(ax - cam[0]);
        pc->anchor[1] = (float)(az - cam[2]);
        pc->morph[0] = (float)(ax - c->cam[0]);
        pc->morph[1] = (float)(az - c->cam[1]);
        pc->offset[0] = (float)((double)lv->origin[0] * lv->spacing - ax);
        pc->offset[1] = (float)((double)lv->origin[1] * lv->spacing - az);
        pc->spacing = (float)lv->spacing;
        pc->level = l;
        pc->slot[0] = terrain_clip_slot(lv->origin[0]);
        pc->slot[1] = terrain_clip_slot(lv->origin[1]);
        pc->pslot[0] = terrain_clip_slot(lv->origin[0] / 2);   /* origins are even */
        pc->pslot[1] = terrain_clip_slot(lv->origin[1] / 2);
        pc->top = l == TERRAIN_CLIP_LEVELS - 1;
        pc->fade = terrain_fade_morph(&t->fade, l);
        int list = LIST_WINDOW;
        if (l > t->drawn) {
            const TerrainClipLevel *fine = &c->level[l - 1];
            int64_t hx = fine->origin[0] / 2 - lv->origin[0] - HOLE / 2, hz = fine->origin[1] / 2 - lv->origin[1] - HOLE / 2;
            if (hx < 0 || hx > 1 || hz < 0 || hz > 1) fatal("terrain: a clipmap window is off its parent's centre");
            list = (int)(hx + 2 * hz);
        }
        /* the holes this level can draw: not those wholly inside the finer
         * level's window, which draws all of them (its tiles' bounds here
         * span that window) */
        int lholes[TERRAIN_CAVE_HOLES], nl = 0;
        for (int h = 0; h < nholes && h < TERRAIN_CAVE_HOLES; ++h) {
            if (l > t->drawn) {
                const TerrainClipLevel *fine = &c->level[l - 1];
                double x0 = (double)fine->origin[0] * fine->spacing - cam[0], z0 = (double)fine->origin[1] * fine->spacing - cam[2];
                double x1 = x0 + (CLIP_W - 1) * fine->spacing, z1 = z0 + (CLIP_W - 1) * fine->spacing;
                if (holes[h][0][0] >= x0 && holes[h][1][0] <= x1 && holes[h][0][2] >= z0 && holes[h][1][2] <= z1) continue;
            }
            lholes[nl++] = h;
        }
        for (int tile = 0; tile < TILES * TILES; ++tile) {
            if (t->count[list][tile] == 0) continue;
            t->tilesTotal++;
            int64_t i0 = lv->origin[0] + (tile % TILES) * TILE, j0 = lv->origin[1] + (tile / TILES) * TILE;
            float lo, hi;
            terrain_clip_bounds(lv, i0, j0, i0 + TILE, j0 + TILE, &lo, &hi);
            vec3 mn = v3((float)((double)i0 * lv->spacing - cam[0]) - TILE_MARGIN, (float)(lo - cam[1]) - TILE_MARGIN,
                         (float)((double)j0 * lv->spacing - cam[2]) - TILE_MARGIN);
            vec3 mx = v3((float)((double)(i0 + TILE) * lv->spacing - cam[0]) + TILE_MARGIN, (float)(hi - cam[1]) + TILE_MARGIN,
                         (float)((double)(j0 + TILE) * lv->spacing - cam[2]) + TILE_MARGIN);
            float bmn[3] = { mn.x, mn.y, mn.z }, bmx[3] = { mx.x, mx.y, mx.z };
            terrain_bend_bounds(bmn, bmx);   /* terrain.vert bends the ground over the planet */
            if (!frustum_test_aabb(&fr, v3(bmn[0], bmn[1], bmn[2]), v3(bmx[0], bmx[1], bmx[2]))) continue;
            t->tilesDrawn++;
            int cut = 0;   /* near a cave's mouth's hole: drawn with the cut */
            for (int q = 0; q < nl && !cut; ++q) {
                const float (*hb)[3] = holes[lholes[q]];
                cut = bmn[0] <= hb[1][0] && bmx[0] >= hb[0][0] && bmn[1] <= hb[1][1] && bmx[1] >= hb[0][1] && bmn[2] <= hb[1][2] && bmx[2] >= hb[0][2];
            }
            t->tilesCut += cut;
            /* (no cave lies near a city; if one did, its cut tile stays out: the prepass doesn't cut) */
            int lit = land && !cut && tile_lit(land, (const float[3]){ mn.x, mn.y, mn.z }, (const float[3]){ mx.x, mx.y, mx.z });
            t->tilesLit += lit;
            if (t->ndraw > 0 && t->draw[t->ndraw - 1].level == l && t->draw[t->ndraw - 1].cut == cut && t->draw[t->ndraw - 1].lit == lit &&
                t->draw[t->ndraw - 1].first + t->draw[t->ndraw - 1].count == t->first[list][tile]) {
                t->draw[t->ndraw - 1].count += t->count[list][tile];
            } else {
                t->draw[t->ndraw].level = l;
                t->draw[t->ndraw].cut = cut;
                t->draw[t->ndraw].lit = lit;
                t->draw[t->ndraw].first = t->first[list][tile];
                t->draw[t->ndraw].count = t->count[list][tile];
                t->ndraw++;
            }
        }
    }
}

/* The slot's last frame has finished (frame_acquire waited on its fence), so
 * its staging buffer is free. Earlier frames may still be drawing from the
 * slots this overwrites: the copy waits for their vertex shaders. One update's
 * rows fit the staging buffer: an update writes no more samples than the
 * heights it evaluates. */
void terrain_gpu_update(Renderer *r, VkCommandBuffer cmd, int slot, const double cam[3], const mat4 *viewProj) {
    TerrainGpu *t = r->terrain;
    double t0 = glfwGetTime();
    mutex_lock(&t->lock);
    int idle = !t->busy, take = t->done;
    t->done = 0;
    mutex_unlock(&t->lock);

    /* The worker is idle, so its clipmap holds still while it is read. */
    uint32_t n = 0;
    memset(t->dirty, 0, sizeof(t->dirty));
    if (take) {
        take_levels(t);
        uint8_t *dst = (uint8_t *)t->staging[slot].mapped;
        VkDeviceSize used = 0;
        for (int l = 0; l < TERRAIN_CLIP_LEVELS; ++l) {
            const TerrainClipLevel *lv = &t->clip.level[l];
            for (int k = 0; k < lv->n_dirty; ++k) {
                TerrainRect d = lv->dirty[k];
                VkDeviceSize row = (VkDeviceSize)(d.x1 - d.x0) * sizeof(TerrainSample);
                for (int z = d.z0; z < d.z1; ++z) {
                    if (used + row > t->staging[slot].size || n >= TERRAIN_CLIP_BUDGET) fatal("terrain: an update overflowed its staging buffer");   /* a refill: LEVELS * N rows */
                    memcpy(dst + used, &lv->samples[z * CLIP_N + d.x0], (size_t)row);
                    t->dirty[l] += d.x1 - d.x0;
                    t->copies[n++] = (VkBufferCopy){ used, (((VkDeviceSize)l * CLIP_N + z) * CLIP_N + d.x0) * sizeof(TerrainSample), row };
                    used += row;
                }
            }
        }
    }
    double t1 = glfwGetTime();
    const float (*holes)[2][3];
    int nholes = cave_gpu_hole_boxes(r, &holes);
    plan_draws(t, cam, viewProj, r->vk->extent.height, t->lastTime > 0.0 ? t0 - t->lastTime : 0.0, holes, nholes,
               r->rt && r->shadowsOn ? chunks_land_lights(r->chunks) : NULL);
    t->lastTime = t0;
    if (idle) {   /* the next update, at this frame's camera, for the level just selected */
        t->clip.want = t->shown.want;
        mutex_lock(&t->lock);
        t->ask[0] = cam[0];
        t->ask[1] = cam[2];
        t->askFrame = terrain_frame();
        t->busy = 1;
        if (take && t->fillMs > t->slowestFillMs) t->slowestFillMs = t->fillMs;
        cond_signal(&t->wake);
        mutex_unlock(&t->lock);
    }
    double t2 = glfwGetTime();
    t->stageMs = (t1 - t0) * 1000.0;
    t->planMs = (t2 - t1) * 1000.0;
    t->updateMs = (t2 - t0) * 1000.0;
    if (t->updateMs > t->slowestMs) t->slowestMs = t->updateMs;
    if (n > 0) {   /* (terrain_rt.comp and the grass read them too: they wait for the copy themselves; the moon's
                    * shadows (terrain/dir_shadow.glsl) march through them in the fragment shaders) */
        const VkPipelineStageFlags2 READERS = VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT | VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT;
        vk_memory_barrier(cmd, READERS | VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, 0, VK_PIPELINE_STAGE_2_COPY_BIT,
                          VK_ACCESS_2_TRANSFER_WRITE_BIT);
        vkCmdCopyBuffer(cmd, t->staging[slot].buf, t->samples.buf, n, t->copies);
        vk_memory_barrier(cmd, VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT, READERS, VK_ACCESS_2_SHADER_STORAGE_READ_BIT);
    }
    terrain_rt_update(r, t->rt, cmd, slot, &t->shown, t->push, t->drawn, cam, t->dirty);
}

/* The update's plan (plan_draws), a push per level drawn. The scene set is
 * set 1, for the city's lamps (terrain.frag). */
void terrain_gpu_draw(Renderer *r, VkCommandBuffer cmd, int slot) {
    TerrainGpu *t = r->terrain;
    if (t->ndraw == 0) return;
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, r->terrainPipe);
    VkDescriptorSet sets[2] = { t->set[slot], r->sceneSet[slot] };
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, r->terrainPL, 0, 2, sets, 0, NULL);
    vkCmdBindIndexBuffer(cmd, t->indices.buf, 0, VK_INDEX_TYPE_UINT16);
    int pushed = -1, cut = 0;
    for (int k = 0; k < t->ndraw; ++k) {
        if (t->draw[k].cut != cut) {   /* (the push constants stand: the layouts are the same) */
            cut = t->draw[k].cut;
            vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, cut ? r->terrainCutPipe : r->terrainPipe);
        }
        if (t->draw[k].level != pushed) {
            pushed = t->draw[k].level;
            vkCmdPushConstants(cmd, r->terrainPL, VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(TerrainPush), &t->push[pushed]);
        }
        vkCmdDrawIndexed(cmd, t->draw[k].count, 1, t->draw[k].first, 0, 0);
    }
}

void terrain_gpu_draw_from(Renderer *r, VkCommandBuffer cmd, const VkDescriptorSet sets[2], const double cam[3], const double from[3], const mat4 *viewProj) {
    TerrainGpu *t = r->terrain;
    const TerrainClipmap *c = &t->shown;
    if (c->finest >= TERRAIN_CLIP_LEVELS || t->drawn >= TERRAIN_CLIP_LEVELS) return;
    const Frustum fr = frustum_from_matrix(*viewProj);
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, r->terrainPipe);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, r->terrainPL, 0, 2, sets, 0, NULL);
    vkCmdBindIndexBuffer(cmd, t->indices.buf, 0, VK_INDEX_TYPE_UINT16);
    for (int l = t->drawn; l < TERRAIN_CLIP_LEVELS; ++l) {
        const TerrainClipLevel *lv = &c->level[l];
        int list = LIST_WINDOW;
        if (l > t->drawn) {   /* (plan_draws has checked them) */
            const TerrainClipLevel *fine = &c->level[l - 1];
            list = (int)((fine->origin[0] / 2 - lv->origin[0] - HOLE / 2) + 2 * (fine->origin[1] / 2 - lv->origin[1] - HOLE / 2));
        }
        TerrainPush pc = t->push[l];
        pc.anchor[0] += (float)(cam[0] - from[0]);
        pc.anchor[1] += (float)(cam[2] - from[2]);
        bool pushed = false;
        uint32_t first = 0, count = 0;   /* a run of tiles, one after another in the list */
        for (int tile = 0; tile <= TILES * TILES; ++tile) {
            bool in = false;
            if (tile < TILES * TILES && t->count[list][tile]) {
                const int64_t i0 = lv->origin[0] + (tile % TILES) * TILE, j0 = lv->origin[1] + (tile / TILES) * TILE;
                float lo, hi;
                terrain_clip_bounds(lv, i0, j0, i0 + TILE, j0 + TILE, &lo, &hi);
                float mn[3] = { (float)((double)i0 * lv->spacing - from[0]) - TILE_MARGIN, (float)(lo - from[1]) - TILE_MARGIN, (float)((double)j0 * lv->spacing - from[2]) - TILE_MARGIN };
                float mx[3] = { (float)((double)(i0 + TILE) * lv->spacing - from[0]) + TILE_MARGIN, (float)(hi - from[1]) + TILE_MARGIN,
                                (float)((double)(j0 + TILE) * lv->spacing - from[2]) + TILE_MARGIN };
                terrain_bend_bounds(mn, mx);
                in = frustum_test_aabb(&fr, v3(mn[0], mn[1], mn[2]), v3(mx[0], mx[1], mx[2]));
            }
            if (in && count && first + count == t->first[list][tile]) { count += t->count[list][tile]; continue; }
            if (count) {
                if (!pushed) vkCmdPushConstants(cmd, r->terrainPL, VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(pc), &pc);
                pushed = true;
                vkCmdDrawIndexed(cmd, count, 1, first, 0, 0);
                count = 0;
            }
            if (in) { first = t->first[list][tile]; count = t->count[list][tile]; }
        }
    }
}

/* The depth prepass (renderer_passes.c: record_prepass): the plan's tiles
 * near the city's lamps (tile_lit), after the city, the same draws with the
 * same pushes, so the scene pass meets their depth (terrain.vert's position
 * is invariant). */
void terrain_gpu_draw_prepass(Renderer *r, VkCommandBuffer cmd, int slot) {
    TerrainGpu *t = r->terrain;
    if (t->tilesLit == 0) return;
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, r->terrainPrePipe);
    VkDescriptorSet sets[2] = { t->set[slot], r->sceneSet[slot] };
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, r->terrainPL, 0, 2, sets, 0, NULL);
    vkCmdBindIndexBuffer(cmd, t->indices.buf, 0, VK_INDEX_TYPE_UINT16);
    int pushed = -1;
    for (int k = 0; k < t->ndraw; ++k) {
        if (!t->draw[k].lit) continue;
        if (t->draw[k].level != pushed) {
            pushed = t->draw[k].level;
            vkCmdPushConstants(cmd, r->terrainPL, VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(TerrainPush), &t->push[pushed]);
        }
        vkCmdDrawIndexed(cmd, t->draw[k].count, 1, t->draw[k].first, 0, 0);
    }
}

void terrain_gpu_ahead(Renderer *r, const TerrainFrame *f, const double cam[3]) {
    TerrainGpu *t = r->terrain;
    double x = 0.0, z = 0.0;
    if (f) terrain_dir_frame(f, terrain_frame_dir(terrain_frame(), cam[0], cam[2]), &x, &z);
    mutex_lock(&t->lock);
    if (f != t->aheadAsk || (f && (x != t->aheadCam[0] || z != t->aheadCam[1] || t->shown.want != t->aheadWant))) {
        t->aheadAsk = f;
        t->aheadCam[0] = x;
        t->aheadCam[1] = z;
        t->aheadWant = t->shown.want;
        t->aheadSeq++;
        cond_signal(&t->aheadWake);
    }
    mutex_unlock(&t->lock);
}

void terrain_gpu_set_frame(Renderer *r, const TerrainFrame *f, const double cam[3]) {
    TerrainGpu *t = r->terrain;
    mutex_lock(&t->lock);
    while (t->busy) cond_wait(&t->idle, &t->lock);
    while (t->aheadBusy && !t->aheadFresh) cond_wait(&t->aheadIdle, &t->lock);   /* a move, not a refill */
    double t0 = glfwGetTime();
    if (!t->aheadBusy && t->aheadIn == f) {
        TerrainClipmap c = t->clip;
        t->clip = t->ahead;
        t->ahead = c;
        t->aheadIn = t->aheadAsk = NULL;   /* it holds the old frame's now */
        for (int l = 0; l < TERRAIN_CLIP_LEVELS; ++l) {   /* every sample is new to the GPU */
            t->clip.level[l].n_dirty = 1;
            t->clip.level[l].dirty[0] = (TerrainRect){ 0, 0, CLIP_N, CLIP_N };
        }
        t->swaps++;
    } else {
        terrain_clip_refill(&t->clip, cam[0], cam[2], t->shown.want, cpu_count());
        t->refills++;
    }
    t->fillMs = (glfwGetTime() - t0) * 1000.0;
    t->evaluated = 0;
    t->done = 1;   /* taken whole by the next update */
    mutex_unlock(&t->lock);
    terrain_fade_init(&t->fade);
    t->lastTime = 0.0;
}

VkBuffer terrain_gpu_samples(Renderer *r, VkDeviceSize *size) {
    *size = r->terrain->samples.size;
    return r->terrain->samples.buf;
}

VkDescriptorSet terrain_gpu_set(Renderer *r, int slot) { return r->terrain->set[slot]; }

int terrain_gpu_levels(Renderer *r, const TerrainPush **push) {
    TerrainGpu *t = r->terrain;
    *push = t->push;
    return t->ndraw > 0 ? t->drawn : TERRAIN_CLIP_LEVELS;
}

/* The highest ground is over every drawn level, not only the coarsest, whose
 * samples can straddle a peak the finer ones hold. A block's own bounds cover
 * its samples; a triangle across its edge reaches the next block's, so each
 * takes the most of the eight round it too (across the window's seam that
 * takes in the far end's block as well, which only loosens it). */
void terrain_gpu_frame_levels(Renderer *r, TerrainLevelGPU level[TERRAIN_CLIP_LEVELS], float info[4],
                              float blocks[TERRAIN_CLIP_LEVELS * TERRAIN_CLIP_NB * TERRAIN_CLIP_NB]) {
    enum { NB = TERRAIN_CLIP_NB };
    TerrainGpu *t = r->terrain;
    const TerrainPush *push;
    int drawn = terrain_gpu_levels(r, &push);
    float hi = -1e9f;
    memset(level, 0, sizeof(TerrainLevelGPU) * TERRAIN_CLIP_LEVELS);
    for (int l = drawn; l < TERRAIN_CLIP_LEVELS; ++l) {
        const TerrainPush *p = &push[l];
        TerrainLevelGPU *o = &level[l];
        o->a[0] = p->anchor[0]; o->a[1] = p->anchor[1]; o->a[2] = p->morph[0]; o->a[3] = p->morph[1];
        o->b[0] = p->offset[0]; o->b[1] = p->offset[1]; o->b[2] = p->spacing; o->b[3] = p->fade;
        o->c[0] = p->slot[0]; o->c[1] = p->slot[1]; o->c[2] = p->pslot[0]; o->c[3] = p->pslot[1];
        o->d[0] = p->level; o->d[1] = p->top;
        const TerrainClipLevel *lv = &t->shown.level[l];
        float lo, h;
        terrain_clip_bounds(lv, lv->origin[0], lv->origin[1], lv->origin[0] + CLIP_W - 1, lv->origin[1] + CLIP_W - 1, &lo, &h);
        if (h > hi) hi = h;
        float *most = blocks + l * NB * NB;
        for (int bz = 0; bz < NB; ++bz)
            for (int bx = 0; bx < NB; ++bx) {
                float m = -1e9f;
                for (int dz = -1; dz <= 1; ++dz)
                    for (int dx = -1; dx <= 1; ++dx) m = fmaxf(m, lv->blocks[((bz + dz) & (NB - 1)) * NB + ((bx + dx) & (NB - 1))].hi);
                most[bz * NB + bx] = m;
            }
    }
    info[0] = (float)drawn;
    info[1] = hi;
    info[2] = (float)terrain_rt_reach(t->rt);
    info[3] = 0.0f;
}

int terrain_gpu_window(Renderer *r, double win[4]) {
    TerrainGpu *t = r->terrain;
    if (t->ndraw == 0) return 0;
    const TerrainClipLevel *lv = &t->shown.level[TERRAIN_CLIP_LEVELS - 1];
    win[0] = (double)lv->origin[0] * lv->spacing;
    win[1] = (double)lv->origin[1] * lv->spacing;
    win[2] = (double)(lv->origin[0] + CLIP_W - 1) * lv->spacing;
    win[3] = (double)(lv->origin[1] + CLIP_W - 1) * lv->spacing;
    return 1;
}

/* Settled once the last update taken had nothing left to fill (and the levels
 * drawn are the ones asked for), and the planet's patches beyond want none. */
bool renderer_terrain_settled(Renderer *r) {
    TerrainGpu *t = r->terrain;
    mutex_lock(&t->lock);
    int evaluated = t->evaluated;
    mutex_unlock(&t->lock);
    return evaluated == 0 && t->shown.finest <= t->shown.want && t->drawn == t->shown.want && t->fade.level < 0 && planet_gpu_settled(r) && cave_gpu_settled(r);
}

/* Each ready level's samples in its window, hashed to 16 bits ("-" for a
 * level not ready): the same at the same window however the clipmap got
 * there (each slot holds only its world sample, terrain_lod.c), so two runs
 * compare. Only while the worker is idle. */
static void window_hashes(const TerrainGpu *t, char *out, size_t n) {
    size_t used = 0;
    out[0] = 0;
    for (int l = 0; l < TERRAIN_CLIP_LEVELS && used < n; ++l) {
        const TerrainClipLevel *lv = &t->clip.level[l];
        uint64_t h = 0xcbf29ce484222325ULL;
        for (int j = 0; lv->ready && j < CLIP_W; ++j)
            for (int i = 0; i < CLIP_W; ++i) {
                const uint8_t *p = (const uint8_t *)&lv->samples[terrain_clip_slot(lv->origin[1] + j) * CLIP_N + terrain_clip_slot(lv->origin[0] + i)];
                for (size_t k = 0; k < sizeof(TerrainSample); ++k) { h ^= p[k]; h *= 0x100000001b3ULL; }
            }
        int w = lv->ready ? snprintf(out + used, n - used, "%s%04x", l ? " " : "", (unsigned)((h ^ h >> 16 ^ h >> 32 ^ h >> 48) & 0xFFFFu))
                          : snprintf(out + used, n - used, "%s-", l ? " " : "");
        if (w < 0) break;
        used += (size_t)w;
    }
}

void renderer_terrain_stats(Renderer *r, char *buf, size_t n) {
    TerrainGpu *t = r->terrain;
    char fading[48] = "";
    if (t->fade.level >= 0) snprintf(fading, sizeof(fading), ", level %d fading %s", t->fade.level, t->fade.in ? "in" : "out");
    mutex_lock(&t->lock);
    while (t->busy) cond_wait(&t->idle, &t->lock);
    int evaluated = t->evaluated, swaps = t->swaps, refills = t->refills;
    int current = !t->done || t->evaluated == 0;   /* nothing taken yet, or what is waiting changed no sample */
    double fillMs = t->fillMs, slowestFill = t->slowestFillMs, aheadMs = t->aheadFillMs;
    char hashes[64];
    window_hashes(t, hashes, sizeof(hashes));
    mutex_unlock(&t->lock);
    snprintf(buf, n, "terrain: levels %d-%d drawn (finest ready %d, screen-space error asks for %d%s), %d of %d tiles in view in %d draws (%d near the city's lamps, in the prepass),\n"
             "         last fill evaluated %d heights in %.2f ms on its worker (slowest %.2f ms); the frame's part %.2f ms\n"
             "         (taking an update %.2f, plan %.2f; slowest %.2f ms)\n"
             "         levels' windows hashed %s; changes of lineage %d made ready (the last fill ahead %.0f ms), %d refilled",
             t->drawn, TERRAIN_CLIP_LEVELS - 1, t->shown.finest, t->shown.want, fading, t->tilesDrawn, t->tilesTotal, t->ndraw, t->tilesLit,
             evaluated, fillMs, slowestFill, t->updateMs, t->stageMs, t->planMs, t->slowestMs, hashes, swaps, aheadMs, refills);
    size_t used = strlen(buf);
    if (used + 2 < n) {
        buf[used++] = '\n';
        planet_gpu_stats(r, buf + used, n - used);
    }
    used = strlen(buf);
    if (used + 2 < n) {
        buf[used++] = '\n';
        road_gpu_stats(r, buf + used, n - used);
    }
    used = strlen(buf);
    if (used + 2 < n) {
        buf[used++] = '\n';
        cave_gpu_stats(r, buf + used, n - used);
    }
    used = strlen(buf);
    if (used + 2 < n) {   /* (the worker is idle: its clipmap holds still) */
        buf[used++] = '\n';
        terrain_rt_stats(r, t->rt, &t->clip, current, buf + used, n - used);
    }
}
