#include "chunks.h"
#include "city.h"
#include "rt.h"
#include "thread.h"
#include "grass_gpu.h"
#include "kit_gpu.h"
#include "noodle_bar.h"

#define MAX_ENTRIES    8192
#define ENTRY_QUEUE_MIN 64                /* fewer entries free than this, nothing new is queued (queue_wanted) */
#define ENTRY_LOW      (MAX_ENTRIES / 8)  /* evict_entries frees unwanted ones below this, */
#define ENTRY_HIGH     (MAX_ENTRIES / 4)  /* up to this */
#define HASH_BUCKETS   16384
#define MAX_JOBS       1024
#define MAX_WORKERS    16
#define KNOWN_BOUNDS   16384              /* chunks whose true bounds have been seen (a power of two) */
#define OUTSIDE_RECS   256    /* the outside cube's chunks and draws a face, at most (chunks_outside) */
#define OUTSIDE_DRAWS  4096
#define INDIRECT_CAP   (POOL_PAGES * 3)   /* the view's draws, the shelter map's, then the depth prepass's */

enum { CS_QUEUED = 1, CS_READY, CS_RESIDENT };

/* Layers: 0 the chunk itself, 1 its office lobbies (city_build_interiors),
 * wanted only within INTERIOR_DISTANCE of the camera, 2 its litter
 * (city_build_litter), wanted only within LITTER_DISTANCE and lit by the
 * chunk's own light table, 3 the lobbies' plants (city_build_plants), wanted
 * with the lobbies and drawn last, without back-face culling, 4 its street
 * furniture (city_build_props), wanted within PROPS_DISTANCE and lit as the litter,
 * 5 the near vendor layer (city_build_vendor_kit), wanted within KIT_DISTANCE: the
 * noodle bars' bodies (merged, MAT_KIT) and the kit's instances (Mesh.kit), drawn by
 * kit_gpu.c (no longer wanted: city_test builds it); and from LAYER_VBODY up (SF2), each vendor's own
 * near body (city_build_vendor_body; LAYER_VBODY + its index in the base layer's Mesh.vbody), wanted
 * within VENDOR_BODY_DISTANCE of the camera; while one is resident its far shell in the base layer
 * gives way (the base chunk record's bodies mask: city.vert); 6 the houses' near shells (city_build_homes,
 * HM3a), wanted within HOME_NEAR_DISTANCE where the base layer holds houses, their far shells in the base
 * layer giving way while it is drawn (the bodies mask's CHUNK_HOMES_NEAR_BIT). */
#define LAYER_PLANTS 3
#define LAYER_PROPS  4
#define LAYER_VENDOR 5
#define LAYER_HOMES  6
#define LAYER_HOMEX  7    /* (snag 2026-12-14) the homes layer's parts 1.. (city_build_homes_part), up to HOMES_PARTS_MAX */
#define LAYER_VBODY  16
static int is_homes_layer(int layer) { return layer == LAYER_HOMES || (layer >= LAYER_HOMEX && layer < LAYER_HOMEX + HOMES_PARTS_MAX - 1); }
static int homes_layer(int part) { return part ? LAYER_HOMEX + part - 1 : LAYER_HOMES; }
static int is_vendor_layer(int layer) { return layer == LAYER_VENDOR || layer >= LAYER_VBODY; }

/* Prefetching (want_chunks). Ahead of a moving camera chunks are queued
 * sooner: their priority is cut by up to LEAD_GAIN straight ahead, in full
 * from LEAD_SPEED. Just outside the frustum's sides, within GUARD_DISTANCE,
 * chunks are queued too (after those in view), so turning finds them built:
 * the guard band widens the view by about GUARD_SLOPE (a tangent) each side. */
#define LEAD_GAIN      0.4f
#define LEAD_SPEED     10.0f    /* m/s */
#define MOTION_MAX     400.0f   /* m/s: faster is a jump */
#define GUARD_DISTANCE 700.0f
#define GUARD_SLOPE    0.18f
/* In-view chunks this near and not drawn yet count as missing (ChunkStats). */
#define MISSING_DISTANCE 700.0f
/* The pool's reach (relax_reach): when it has to evict chunks still wanted,
 * chunks are not queued again beyond the nearest of them, so they stay as
 * their proxies instead of being built, uploaded, drawn and evicted over
 * and over. It grows back at REACH_GROW while the pool has REACH_ROOM of its
 * pages free or held by chunks no longer wanted, and never falls under
 * REACH_MIN. */
#define REACH_MIN      500.0f
#define REACH_GROW     150.0f   /* m/s */
#define REACH_ROOM     0.4f
#define REACH_ALL      1e30f
typedef struct Entry {
    int      cx, cz, layer;
    int      state;
    int      next;          /* hash chain */
    uint64_t lastSeen;
    uint64_t drawn;         /* 1 + the last frame the view drew it in */
    uint64_t drawnOut;      /* ...and the outside cube (chunks_outside) */
    Mesh     mesh;          /* CPU mesh while READY */
    uint16_t pages[MAX_CHUNK_PAGES];
    int      npages;
    int      lightPage;     /* -1 if the chunk has no light table */
    uint32_t graffiti;      /* city_graffiti_corners: how much its walls are painted (ChunkGPU.info[3]) */
    float    lightRect[4];  /* chunk-local x0, z0, x1, z1 its table's lights reach (x0 > x1: none) */
    /* HM6a: a base layer's lights before tabling, tabled again with its and its neighbours' houses' lamps (a homes
     * layer's own: its lamps) whenever a homes layer round it comes or goes (relight) */
    CityLight *lsrc;
    uint32_t  nlsrc;
    float     ltop;
    int       relight;
    uint32_t vcount;
    float    mn[3], mx[3];  /* chunk-local bounds */
    SkyLight *sky;          /* kept while RESIDENT (chunks_sky_lights) */
    uint32_t  nsky;
    SkyLight *air;
    uint32_t  nair;
    Flame    *flame;        /* kept while RESIDENT (chunks_flames) */
    uint32_t  nflame;
    Plume    *plume;        /* kept while RESIDENT (chunks_plumes) */
    uint32_t  nplume;
    CityGrassTri *grass;    /* kept while RESIDENT (chunks_city_grass) */
    uint32_t  ngrass;
    KitInst  *kit;          /* the vendor layer's kit instances, kept while RESIDENT (kit_gpu.c) */
    uint32_t  nkit;
    KitLeaf  *leaf;         /* HM7b1c: the gates' leaves among them */
    uint32_t  nleaf;
    VendorBodySpot *vbody;  /* a base layer's vendors with bodies of their own, kept while RESIDENT (SF2) */
    uint32_t  nvbody;
    uint32_t  nhome;        /* a base layer's houses (HM3a: its homes layer is wanted near) */
    uint8_t   homeParts;    /* a homes layer's part 0: the parts its chunk takes (snag 2026-12-14) */
    int       drawRec;     /* its chunk record in the view's draws, when drawRecFrame is this frame's + 1 */
    uint64_t  drawRecFrame;
    /* ray-traced shadows (src/render/rt.c): the casting triangles of each page, as
     * page-local vertex indices, kept while resident so the BLAS can be
     * rebuilt whenever the chunk comes back within RT_RANGE */
    uint16_t *rtIdx;
    uint32_t  rtCount[MAX_CHUNK_PAGES];
    uint32_t  rtTotal;
    int       blas;         /* -1: none */
    /* HM6a: a base layer's houses' far shells (their roofs and stacks) in a structure of their own, left out of the
     * TLAS while the chunk's near shells are drawn (their roofs would lie over the near decks: the sky trace saw
     * them as cover) */
    uint16_t *rtIdxFar;
    uint32_t  rtCountFar[MAX_CHUNK_PAGES];
    uint32_t  rtTotalFar;
    int       blasFar;      /* -1: none */
} Entry;

/* A job is built in the frame it was asked for in (TerrainFrame), and its
 * result taken only while the streamer's frame is still of that lineage. */
typedef struct Job { int cx, cz, layer; const TerrainFrame *frame; } Job;
typedef struct KnownBounds { int cx, cz, used; float mn[3], mx[3]; } KnownBounds;
typedef struct Result { int cx, cz, layer; uint32_t lineage; Mesh mesh; } Result;
typedef struct PendingFree { uint16_t page; uint64_t frame; } PendingFree;
/* key orders the draws (front to back); prio, the jobs (want_chunks). */
typedef struct Want { int cx, cz, layer; float key, prio; int inView; } Want;

struct ChunkSystem {
    VkCore *vk;

    /* chunk table (main thread only) */
    Entry    entries[MAX_ENTRIES];
    int      buckets[HASH_BUCKETS];
    int      freeEntries[MAX_ENTRIES];
    int      freeEntryCount;

    /* GPU page pool */
    Buffer       pool;
    uint16_t     freePages[POOL_PAGES];
    int          freePageCount;
    PendingFree *pendingFree;
    int          pendingFreeCount;

    /* light table pool: one page per resident chunk */
    Buffer       lightPool;
    uint16_t     freeLight[LIGHT_PAGES];
    int          freeLightCount;
    PendingFree *pendingLight;
    int          pendingLightCount;

    /* per frame-in-flight */
    Buffer   staging[MAX_FRAMES];
    Buffer   indirect[MAX_FRAMES];
    Buffer   chunkData[MAX_FRAMES];
    Buffer   outDraws[MAX_FRAMES], outData[MAX_FRAMES];   /* the outside cube's (chunks_outside) */
    uint32_t outCount[MAX_FRAMES];
    uint32_t drawCount[MAX_FRAMES], plantFirst[MAX_FRAMES];
    uint32_t shelterFirst[MAX_FRAMES], shelterCount[MAX_FRAMES];
    uint32_t preFirst[MAX_FRAMES], preCount[MAX_FRAMES];

    /* jobs (shared with workers) */
    Mutex    jobLock;
    CondVar  jobCond;
    Job      jobs[MAX_JOBS];
    int      jobHead, jobCount;
    int      quit;
    Mutex    doneLock;
    Result  *done;
    int      doneCount, doneCap;
    Thread  *workers[MAX_WORKERS];
    int      workerCount;

    /* scratch */
    Want    *want;
    int     *wantOrder;              /* want indices by prio (queue_wanted) */
    int      wantCount, wantCap;
    /* the camera's motion (track_motion) */
    double   motionCam[2], motionTime;
    float    vel[2];
    int      inViewMissing;
    float    reach;           /* chunks are queued only this near (m; relax_reach) */
    double   reachTime;
    int      ready[MAX_ENTRIES];
    int      readyCount;

    Rt        *rt;      /* NULL without ray queries */
    KitGpu    *kit;     /* the vendors' kit: its module library and the frame's instanced draws */
    /* the kit not of any chunk's making (the car, src/app/vehicles.c): chunk-local to (loose[i].cx, .cz), this frame */
    struct { uint32_t first, n; int cx, cz; } loose[CHUNKS_LOOSE_GROUPS];
    int        nloose;
    KitInst   *looseInst;      /* the groups' instances, one after another */
    uint32_t   nlooseInst, caplooseInst;
    /* the office floor being explored (chunks_set_office): this frame's, its chunk record (-1: out of view), and the table the
     * light pool holds for it, in the one of the pool's last two stretches that the frames in flight don't read */
    ChunksOffice office;
    int        hasOffice, officeRec, officeHalf;
    uint32_t   officeVersion;
    ChunksLift lift;            /* EI5a: the lifts' cars, the same way */
    int        hasLift, liftRec;
    uint32_t   liftVersion;
    ChunksFar  far_[CHANGE_VIEWS];   /* EI9d: the change floors seen from outside, their records (-1: out of view), and what each slot's table holds */
    int        nfar, farRec[CHANGE_VIEWS];
    uint32_t   farVersion[CHANGE_VIEWS];
    LandLights land;   /* this frame's chunks whose lamps light the land (build_land_records) */
    /* The mesh bounds of chunks generated before, kept after they are evicted.
     * A chunk is a pure function of its coordinates, so they stay true, and the
     * frustum test needn't fall back to the conservative bounds (which can
     * want a chunk that its true bounds then don't, over and over). */
    KnownBounds known[KNOWN_BOUNDS];
    int        uploaded[MAX_ENTRIES];

    uint64_t   frame;   /* this frame's index (chunks_update) */
    const TerrainFrame *tf;   /* the frame the chunks are built in (chunks_set_frame) */
    ChunkStats stats;
    SkyGrid    sky;     /* built here, then copied out: the destination is write-combined GPU memory */
    SkyLight   airCand[16384];
    float      airScore[16384];
    int        airOrder[16384];
};

/* ---------------------------------------------------------------- table --- */

static uint32_t bucket_of(int cx, int cz, int layer) {
    uint32_t h = (uint32_t)cx * 73856093u ^ (uint32_t)cz * 19349663u ^ (uint32_t)layer * 83492791u;
    return (h ^ (h >> 15)) & (HASH_BUCKETS - 1);
}

static int table_find(ChunkSystem *cs, int cx, int cz, int layer) {
    for (int i = cs->buckets[bucket_of(cx, cz, layer)]; i >= 0; i = cs->entries[i].next)
        if (cs->entries[i].cx == cx && cs->entries[i].cz == cz && cs->entries[i].layer == layer) return i;
    return -1;
}

static int table_insert(ChunkSystem *cs, int cx, int cz, int layer) {
    if (!cs->freeEntryCount) return -1;
    int i = cs->freeEntries[--cs->freeEntryCount];
    Entry *e = &cs->entries[i];
    memset(e, 0, sizeof(*e));
    e->cx = cx; e->cz = cz; e->layer = layer;
    e->lightPage = -1;
    e->blas = -1;
    e->blasFar = -1;
    e->graffiti = city_graffiti_corners(cx, cz);
    uint32_t b = bucket_of(cx, cz, layer);
    e->next = cs->buckets[b];
    cs->buckets[b] = i;
    return i;
}

static void table_remove(ChunkSystem *cs, int idx) {
    Entry *e = &cs->entries[idx];
    uint32_t b = bucket_of(e->cx, e->cz, e->layer);
    int *link = &cs->buckets[b];
    while (*link >= 0 && *link != idx) link = &cs->entries[*link].next;
    if (*link == idx) *link = e->next;
    mesh_free(&e->mesh);
    free(e->sky);
    free(e->air);
    free(e->flame);
    free(e->plume);
    free(e->grass);
    free(e->rtIdx);
    free(e->rtIdxFar);
    e->rtIdxFar = NULL;
    e->rtTotalFar = 0;
    free(e->lsrc);
    e->lsrc = NULL;
    e->nlsrc = 0;
    free(e->kit);
    e->kit = NULL;
    e->nkit = 0;
    free(e->leaf);
    e->leaf = NULL;
    e->nleaf = 0;
    free(e->vbody);
    e->vbody = NULL;
    e->nvbody = 0;
    e->nhome = 0;
    e->homeParts = 0;
    e->rtIdx = NULL;
    e->grass = NULL;
    e->ngrass = 0;
    e->sky = e->air = NULL;
    e->flame = NULL;
    e->plume = NULL;
    e->nsky = e->nair = e->nflame = e->nplume = 0;
    e->state = 0;
    cs->freeEntries[cs->freeEntryCount++] = idx;
}

/* -------------------------------------------------------------- workers --- */

static volatile int g_vendorLog;
void chunks_set_vendor_log(bool on) { g_vendorLog = on; }

static int worker_main(void *arg) {
    ChunkSystem *cs = (ChunkSystem *)arg;
    for (;;) {
        mutex_lock(&cs->jobLock);
        while (cs->jobHead == cs->jobCount && !cs->quit) cond_wait(&cs->jobCond, &cs->jobLock);
        if (cs->quit) { mutex_unlock(&cs->jobLock); break; }
        Job job = cs->jobs[cs->jobHead++];
        mutex_unlock(&cs->jobLock);

        Result r;
        r.cx = job.cx; r.cz = job.cz; r.layer = job.layer; r.lineage = job.frame->lineage;
        memset(&r.mesh, 0, sizeof(r.mesh));
        terrain_frame_bind(job.frame);
        if (job.layer == 1) city_build_interiors(job.cx, job.cz, &r.mesh);
        else if (job.layer == 2) city_build_litter(job.cx, job.cz, &r.mesh);
        else if (job.layer == LAYER_PLANTS) city_build_plants(job.cx, job.cz, &r.mesh);
        else if (job.layer == LAYER_PROPS) city_build_props(job.cx, job.cz, &r.mesh);
        else if (is_homes_layer(job.layer)) city_build_homes_part(job.cx, job.cz, job.layer == LAYER_HOMES ? 0 : job.layer - LAYER_HOMEX + 1, &r.mesh);
        else if (is_vendor_layer(job.layer)) {
            double t0 = glfwGetTime();
            if (job.layer >= LAYER_VBODY) city_build_vendor_body(job.cx, job.cz, job.layer - LAYER_VBODY, &r.mesh);
            else city_build_vendor_kit(job.cx, job.cz, &r.mesh);
            if (g_vendorLog && r.mesh.count)
                printf("vendor body (%d, %d) %d: %u body triangles, %u kit instances, built in %.0f ms on a worker\n",
                       job.cx, job.cz, job.layer - LAYER_VBODY, r.mesh.count / 3, r.mesh.nkit, 1000.0 * (glfwGetTime() - t0));
        }
        else city_build_mesh(job.cx, job.cz, &r.mesh);

        mutex_lock(&cs->doneLock);
        if (cs->doneCount == cs->doneCap) {
            cs->doneCap = cs->doneCap ? cs->doneCap * 2 : 256;
            cs->done = (Result *)realloc(cs->done, sizeof(Result) * cs->doneCap);
        }
        cs->done[cs->doneCount++] = r;
        mutex_unlock(&cs->doneLock);
    }
    return 0;
}

/* --------------------------------------------------------------- create --- */

ChunkSystem *chunks_create(VkCore *vk) {
    ChunkSystem *cs = (ChunkSystem *)calloc(1, sizeof(ChunkSystem));
    if (!cs) fatal("out of memory");
    cs->vk = vk;
    for (int i = 0; i < HASH_BUCKETS; ++i) cs->buckets[i] = -1;
    for (int i = 0; i < MAX_ENTRIES; ++i) cs->freeEntries[i] = MAX_ENTRIES - 1 - i;
    cs->freeEntryCount = MAX_ENTRIES;
    cs->reach = REACH_ALL;
    cs->tf = terrain_frame();
    for (int i = 0; i < POOL_PAGES; ++i) cs->freePages[i] = (uint16_t)(POOL_PAGES - 1 - i);
    cs->freePageCount = POOL_PAGES;
    cs->pendingFree = (PendingFree *)malloc(sizeof(PendingFree) * POOL_PAGES);
    for (int i = 0; i < LIGHT_PAGES; ++i) cs->freeLight[i] = (uint16_t)(LIGHT_PAGES - 1 - i);
    cs->freeLightCount = LIGHT_PAGES;
    cs->pendingLight = (PendingFree *)malloc(sizeof(PendingFree) * LIGHT_PAGES);

    VkDeviceSize poolBytes = (VkDeviceSize)POOL_PAGES * PAGE_VERTS * sizeof(Vertex);
    VkBufferUsageFlags poolUse = VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT;
    if (vk->rt) poolUse |= VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT | VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_BUILD_INPUT_READ_ONLY_BIT_KHR;
    cs->pool = vk_buffer(vk, poolBytes, poolUse, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    cs->rt = rt_create(vk);
    cs->kit = kit_create(vk, cs->rt);
    cs->lightPool = vk_buffer(vk, chunks_light_buffer_size(), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                              VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    VkMemoryPropertyFlags host = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
    for (int i = 0; i < MAX_FRAMES; ++i) {
        cs->staging[i]   = vk_buffer(vk, STAGING_BYTES, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, host);
        cs->indirect[i]  = vk_buffer(vk, sizeof(VkDrawIndirectCommand) * INDIRECT_CAP, VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT, host);
        cs->chunkData[i] = vk_buffer(vk, chunks_gpu_buffer_size(), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, host);
        cs->outDraws[i]  = vk_buffer(vk, sizeof(VkDrawIndirectCommand) * OUTSIDE_DRAWS, VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT, host);
        cs->outData[i]   = vk_buffer(vk, sizeof(ChunkGPU) * OUTSIDE_RECS, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, host);
    }

    mutex_init(&cs->jobLock);
    cond_init(&cs->jobCond);
    mutex_init(&cs->doneLock);
    int n = cpu_count() - 2;
    if (n < 1) n = 1;
    if (n > MAX_WORKERS) n = MAX_WORKERS;
    cs->workerCount = n;
    for (int i = 0; i < n; ++i) cs->workers[i] = thread_create(worker_main, cs);
    printf("Chunk streamer: %d worker threads, %.0f MB geometry pool, %.0f MB light pool\n", n, poolBytes / (1024.0 * 1024.0),
           chunks_light_buffer_size() / (1024.0 * 1024.0));
    return cs;
}

void chunks_destroy(ChunkSystem *cs) {
    mutex_lock(&cs->jobLock);
    cs->quit = 1;
    cond_broadcast(&cs->jobCond);
    mutex_unlock(&cs->jobLock);
    for (int i = 0; i < cs->workerCount; ++i) thread_join(cs->workers[i]);
    for (int i = 0; i < cs->doneCount; ++i) mesh_free(&cs->done[i].mesh);
    free(cs->done);
    for (int i = 0; i < MAX_ENTRIES; ++i) {
        mesh_free(&cs->entries[i].mesh); free(cs->entries[i].sky); free(cs->entries[i].air); free(cs->entries[i].flame); free(cs->entries[i].plume); free(cs->entries[i].rtIdx);
        free(cs->entries[i].grass);
        free(cs->entries[i].kit);
    }
    kit_destroy(cs->kit);
    rt_destroy(cs->rt);
    for (int i = 0; i < MAX_FRAMES; ++i) {
        vk_buffer_destroy(cs->vk, &cs->staging[i]);
        vk_buffer_destroy(cs->vk, &cs->indirect[i]);
        vk_buffer_destroy(cs->vk, &cs->chunkData[i]);
        vk_buffer_destroy(cs->vk, &cs->outDraws[i]);
        vk_buffer_destroy(cs->vk, &cs->outData[i]);
    }
    vk_buffer_destroy(cs->vk, &cs->pool);
    vk_buffer_destroy(cs->vk, &cs->lightPool);
    mutex_destroy(&cs->jobLock);
    cond_destroy(&cs->jobCond);
    mutex_destroy(&cs->doneLock);
    free(cs->pendingFree);
    free(cs->pendingLight);
    free(cs->want);
    free(cs->wantOrder);
    free(cs);
}

VkBuffer chunks_gpu_buffer(ChunkSystem *cs, int slot) { return cs->chunkData[slot].buf; }
VkDeviceSize chunks_gpu_buffer_size(void) { return sizeof(ChunkGPU) * MAX_DRAW_CHUNKS; }
VkBuffer chunks_light_buffer(ChunkSystem *cs) { return cs->lightPool.buf; }
Rt *chunks_rt(ChunkSystem *cs) { return cs->rt; }
#define OFFICE_LIGHT_BASE (LIGHT_PAGES * LIGHT_PAGE_RECS)   /* the office floor's two tables lie after the chunks' pages */
#define LIFT_LIGHT_BASE (OFFICE_LIGHT_BASE + 2 * OFFICE_LIGHT_RECS)   /* and the lifts' two after them */
#define FAR_LIGHT_BASE (LIFT_LIGHT_BASE + 2 * LIFT_LIGHT_RECS)   /* and the change floors' */
VkDeviceSize chunks_light_buffer_size(void) { return (VkDeviceSize)(FAR_LIGHT_BASE + CHANGE_VIEWS * CHANGE_LIGHT_RECS) * 16; }
ChunkStats chunks_stats(ChunkSystem *cs) { return cs->stats; }

static KnownBounds *known_slot(ChunkSystem *cs, int cx, int cz, bool insert) {
    uint32_t h = bucket_of(cx, cz, 0) & (KNOWN_BOUNDS - 1);
    for (int i = 0; i < 8; ++i) {
        KnownBounds *k = &cs->known[(h + i) & (KNOWN_BOUNDS - 1)];
        if (k->used && k->cx == cx && k->cz == cz) return k;
        if (!k->used) return insert ? k : NULL;
    }
    return insert ? &cs->known[h] : NULL;   /* full run: overwrite, it's only a cache */
}

/* ---------------------------------------------------------------- pages --- */

/* HM6a: the base layers whose tables a homes layer at (cx, cz) reaches into, to be tabled again (relight_bases). */
static void mark_relight(ChunkSystem *cs, int cx, int cz) {
    for (int dz = -1; dz <= 1; ++dz)
        for (int dx = -1; dx <= 1; ++dx) {
            int b = table_find(cs, cx + dx, cz + dz, 0);
            if (b >= 0 && cs->entries[b].state == CS_RESIDENT) cs->entries[b].relight = 1;
        }
}

static void evict(ChunkSystem *cs, int idx, uint64_t frame) {
    Entry *e = &cs->entries[idx];
    if (is_homes_layer(e->layer) && e->nlsrc) mark_relight(cs, e->cx, e->cz);   /* its lamps go from the tables round it */
    for (int i = 0; i < e->npages; ++i) {
        cs->pendingFree[cs->pendingFreeCount].page = e->pages[i];
        cs->pendingFree[cs->pendingFreeCount].frame = frame;
        cs->pendingFreeCount++;
    }
    e->npages = 0;
    if (cs->rt) { rt_free_blas(cs->rt, e->blas, frame); rt_free_blas(cs->rt, e->blasFar, frame); }
    e->blas = -1;
    e->blasFar = -1;
    if (e->lightPage >= 0) {
        cs->pendingLight[cs->pendingLightCount].page = (uint16_t)e->lightPage;
        cs->pendingLight[cs->pendingLightCount].frame = frame;
        cs->pendingLightCount++;
        e->lightPage = -1;
    }
    table_remove(cs, idx);
}

static float entry_dist2(const Entry *e, const double cam[3]) {
    double x = (e->cx + 0.5) * CHUNK_SIZE - cam[0], z = (e->cz + 0.5) * CHUNK_SIZE - cam[2];
    return (float)(x * x + z * z);
}

typedef struct EvictCand { int idx; double key; } EvictCand;
static int cmp_evict(const void *a, const void *b) {
    double ka = ((const EvictCand *)a)->key, kb = ((const EvictCand *)b)->key;
    return ka < kb ? -1 : ka > kb ? 1 : 0;
}

/* Keep a reserve of free pages. Chunks not wanted this frame go first, oldest
 * first. If that is not enough and nearer chunks are waiting to upload, the
 * farthest visible chunks (deep in the haze) are dropped so the space always
 * goes to what is closest to the player. Evicted pages only become reusable
 * once every frame that might still draw from them has retired. */
static void evict_to_watermark(ChunkSystem *cs, uint64_t frame, const double cam[3]) {
    const int low = POOL_PAGES / 10, high = POOL_PAGES / 5;
    const int lightLow = LIGHT_PAGES / 10, lightHigh = LIGHT_PAGES / 5;
#define POOLS_LOW()  (cs->freePageCount + cs->pendingFreeCount < low || cs->freeLightCount + cs->pendingLightCount < lightLow)
#define POOLS_HIGH() (cs->freePageCount + cs->pendingFreeCount >= high && cs->freeLightCount + cs->pendingLightCount >= lightHigh)
    if (!POOLS_LOW()) return;
    float nearestReady = 1e30f;
    for (int i = 0; i < cs->readyCount; ++i) {
        float d = entry_dist2(&cs->entries[cs->ready[i]], cam);
        if (d < nearestReady) nearestReady = d;
    }
    const float margin = (2.0f * CHUNK_SIZE) * (2.0f * CHUNK_SIZE);
    static EvictCand cand[MAX_ENTRIES];
    int n = 0;
    for (int i = 0; i < MAX_ENTRIES; ++i) {
        Entry *e = &cs->entries[i];
        if (e->state != CS_RESIDENT) continue;
        if (e->lastSeen < frame) {
            cand[n].idx = i; cand[n].key = (double)e->lastSeen - 1e15; n++;
        } else {
            float d = entry_dist2(e, cam);
            if (d > nearestReady * 1.5f + margin) { cand[n].idx = i; cand[n].key = -(double)d; n++; }
        }
    }
    qsort(cand, n, sizeof(EvictCand), cmp_evict);
    for (int i = 0; i < n && !POOLS_HIGH(); ++i) {
        Entry *e = &cs->entries[cand[i].idx];
        if (e->lastSeen >= frame) {   /* still wanted: the pool can't hold this far out (relax_reach) */
            float d = sqrtf(entry_dist2(e, cam)) - CHUNK_SIZE;
            cs->reach = fminf(cs->reach, fmaxf(d, REACH_MIN));
        }
        evict(cs, cand[i].idx, frame);
    }
#undef POOLS_LOW
#undef POOLS_HIGH
}

/* Keep a reserve of free entries too. Chunks with nothing to draw (the land
 * round a city, a chunk's empty layers) hold no pages, so evict_to_watermark
 * never takes them; flying over the land would otherwise fill the table with
 * them, and with fewer than ENTRY_QUEUE_MIN entries free nothing is queued
 * again (queue_wanted) and the next city stays as its proxies. Chunks not
 * wanted this frame go, oldest first. Called after queue_wanted, which marks
 * this frame's wanted chunks. */
static void evict_entries(ChunkSystem *cs, uint64_t frame) {
    if (cs->freeEntryCount >= ENTRY_LOW) return;
    static EvictCand cand[MAX_ENTRIES];
    int n = 0;
    for (int i = 0; i < MAX_ENTRIES; ++i) {
        const Entry *e = &cs->entries[i];
        if (e->state == CS_RESIDENT && e->lastSeen < frame) { cand[n].idx = i; cand[n].key = (double)e->lastSeen; n++; }
    }
    qsort(cand, n, sizeof(EvictCand), cmp_evict);
    for (int i = 0; i < n && cs->freeEntryCount < ENTRY_HIGH; ++i) evict(cs, cand[i].idx, frame);
}

/* Lets the reach grow back while the pool has room for more: REACH_ROOM of its
 * pages free, waiting to be, or held by chunks not wanted this frame (which
 * evict_to_watermark takes first). After an eviction of wanted chunks the pool
 * is full of wanted ones, so the reach stays where that left it until the view
 * changes. Called after queue_wanted, which marks this frame's wanted chunks. */
static void relax_reach(ChunkSystem *cs, uint64_t frame) {
    double now = glfwGetTime();
    float dt = (float)fmin(now - cs->reachTime, 0.1);
    cs->reachTime = now;
    if (cs->reach >= REACH_ALL) return;
    int room = cs->freePageCount + cs->pendingFreeCount;
    for (int i = 0; i < MAX_ENTRIES; ++i) {
        const Entry *e = &cs->entries[i];
        if (e->state == CS_RESIDENT && e->lastSeen < frame) room += e->npages;
    }
    if (room < (int)(REACH_ROOM * POOL_PAGES)) return;
    cs->reach += REACH_GROW * dt;
    if (cs->reach > VIEW_DISTANCE + 2.0f * CHUNK_SIZE) cs->reach = REACH_ALL;
}

static void reclaim_pages(ChunkSystem *cs, uint64_t frame) {
    int w = 0;
    for (int i = 0; i < cs->pendingFreeCount; ++i) {
        PendingFree pf = cs->pendingFree[i];
        if (frame >= pf.frame + MAX_FRAMES) cs->freePages[cs->freePageCount++] = pf.page;
        else cs->pendingFree[w++] = pf;
    }
    cs->pendingFreeCount = w;
    w = 0;
    for (int i = 0; i < cs->pendingLightCount; ++i) {
        PendingFree pf = cs->pendingLight[i];
        if (frame >= pf.frame + MAX_FRAMES) cs->freeLight[cs->freeLightCount++] = pf.page;
        else cs->pendingLight[w++] = pf;
    }
    cs->pendingLightCount = w;
}

/* -------------------------------------------------------------- shadows --- */

/* The casting triangles of each page, as page-local indices (city_casts_shadow); a base layer's houses' far shells
 * apart (HM6a: city_home_far). */
static void caster_indices(Entry *e, const Vertex *v, uint32_t vc) {
    free(e->rtIdx);
    free(e->rtIdxFar);
    e->rtIdx = e->rtIdxFar = NULL;
    e->rtTotal = e->rtTotalFar = 0;
    memset(e->rtCount, 0, sizeof(e->rtCount));
    memset(e->rtCountFar, 0, sizeof(e->rtCountFar));
    if (e->layer == LAYER_PLANTS) return;   /* lit by the lobby panels only, which cast no shadows yet */
    uint16_t *idx = (uint16_t *)malloc(sizeof(uint16_t) * (vc ? vc : 1));
    uint16_t *far = (uint16_t *)malloc(sizeof(uint16_t) * (vc ? vc : 1));
    if (!idx || !far) fatal("out of memory");
    uint32_t n = 0, nf = 0;
    for (int p = 0; p < e->npages; ++p) {
        uint32_t first = p * PAGE_VERTS, cnt = vc - first < PAGE_VERTS ? vc - first : PAGE_VERTS, start = n, startf = nf;
        for (uint32_t t = 0; t + 2 < cnt; t += 3) {
            if (!city_casts_shadow(&v[first + t])) continue;
            if (city_home_far(&v[first + t])) { far[nf++] = (uint16_t)t; far[nf++] = (uint16_t)(t + 1); far[nf++] = (uint16_t)(t + 2); }
            else { idx[n++] = (uint16_t)t; idx[n++] = (uint16_t)(t + 1); idx[n++] = (uint16_t)(t + 2); }
        }
        e->rtCount[p] = n - start;
        e->rtCountFar[p] = nf - startf;
    }
    if (n) { e->rtIdx = idx; e->rtTotal = n; } else free(idx);
    if (nf) { e->rtIdxFar = far; e->rtTotalFar = nf; } else free(far);
}

static uint32_t rt_mask(int layer) {
    return layer == 0 || layer == LAYER_PROPS || is_homes_layer(layer) || is_vendor_layer(layer) ? RT_MASK_CITY : layer == 1 ? RT_MASK_INTERIOR : RT_MASK_LITTER;
}

/* Distance from the camera to the chunk's square, horizontally. */
static float chunk_dist(const Entry *e, const double cam[3]) {
    float x0 = (float)(e->cx * (double)CHUNK_SIZE - cam[0]), z0 = (float)(e->cz * (double)CHUNK_SIZE - cam[2]);
    float nx = clampf(0.0f, x0, x0 + CHUNK_SIZE), nz = clampf(0.0f, z0, z0 + CHUNK_SIZE);
    return sqrtf(nx * nx + nz * nz);
}

static bool build_blas(ChunkSystem *cs, VkCommandBuffer cmd, int slot, Entry *e) {
    uint32_t verts[MAX_CHUNK_PAGES];
    for (int p = 0; p < e->npages; ++p) {
        uint32_t first = p * PAGE_VERTS;
        verts[p] = e->vcount - first < PAGE_VERTS ? e->vcount - first : PAGE_VERTS;
    }
    if (e->rtTotal && e->blas < 0)
        e->blas = rt_build_blas(cs->rt, cmd, slot, cs->pool.buf, e->pages, e->npages, verts, e->rtIdx, e->rtCount);
    if (e->rtTotalFar && e->blasFar < 0 && rt_can_build(cs->rt, slot, e->rtTotalFar))
        e->blasFar = rt_build_blas(cs->rt, cmd, slot, cs->pool.buf, e->pages, e->npages, verts, e->rtIdxFar, e->rtCountFar);
    return e->blas >= 0 || e->blasFar >= 0;
}

/* (snag 2026-12-14) Whether every part of chunk (cx, cz)'s homes layer is resident and drawn this frame: until they all
 * are, its far shells stay (a part missing would leave its rows with neither). */
static bool homes_all_drawn(ChunkSystem *cs, int cx, int cz) {
    int hi = table_find(cs, cx, cz, LAYER_HOMES);
    if (hi < 0 || cs->entries[hi].state != CS_RESIDENT || !cs->entries[hi].npages || cs->entries[hi].lastSeen != cs->frame) return false;
    const int parts = cs->entries[hi].homeParts;
    for (int p = 1; p < parts && p < HOMES_PARTS_MAX; ++p) {
        int k = table_find(cs, cx, cz, homes_layer(p));
        if (k < 0 || cs->entries[k].state != CS_RESIDENT || !cs->entries[k].npages || cs->entries[k].lastSeen != cs->frame) return false;
    }
    return true;
}

/* Whether a base layer's houses' near shells are drawn this frame (as build_draw_list's CHUNK_HOMES_NEAR_BIT): its
 * far shells' structure stays out of the TLAS then. */
static bool homes_near_drawn(ChunkSystem *cs, const Entry *e) {
    if (e->layer != 0 || !e->nhome) return false;
    return homes_all_drawn(cs, e->cx, e->cz);
}

typedef struct RtCand { int idx; float d; } RtCand;
static int cmp_rtcand(const void *a, const void *b) {
    float da = ((const RtCand *)a)->d, db = ((const RtCand *)b)->d;
    return da < db ? -1 : da > db ? 1 : 0;
}

/* Bottom-level structures for resident chunks within RT_RANGE (nearest first,
 * within this frame's build budget), dropped beyond it; then all of them as
 * the frame's instances, wherever the camera is looking (the renderer builds
 * the TLAS once the terrain's are in too). */
static void update_shadows(ChunkSystem *cs, VkCommandBuffer cmd, int slot, uint64_t frame, const double cam[3]) {
    static RtCand cand[MAX_ENTRIES];
    int n = 0;
    for (int i = 0; i < MAX_ENTRIES; ++i) {
        Entry *e = &cs->entries[i];
        if (e->state != CS_RESIDENT || (!e->rtTotal && !e->rtTotalFar)) continue;
        float d = chunk_dist(e, cam);
        if ((e->blas >= 0 || e->blasFar >= 0) && d > RT_RANGE + RT_HYSTERESIS) {
            rt_free_blas(cs->rt, e->blas, frame);
            rt_free_blas(cs->rt, e->blasFar, frame);
            e->blas = e->blasFar = -1;
        } else if (((e->rtTotal && e->blas < 0) || (e->rtTotalFar && e->blasFar < 0)) && d < RT_RANGE) {
            cand[n].idx = i; cand[n].d = d; n++;
        }
    }
    qsort(cand, n, sizeof(RtCand), cmp_rtcand);
    cs->stats.castersWaiting = n;
    for (int i = 0; i < n; ++i) {
        Entry *e = &cs->entries[cand[i].idx];
        if (!rt_can_build(cs->rt, slot, e->blas < 0 ? e->rtTotal : e->rtTotalFar)) break;
        if (build_blas(cs, cmd, slot, e)) cs->stats.castersWaiting--;
    }

    const float P = CHUNK_SIZE;
    for (int i = 0; i < MAX_ENTRIES; ++i) {
        Entry *e = &cs->entries[i];
        if (e->state != CS_RESIDENT || (e->blas < 0 && e->blasFar < 0)) continue;
        float o[3] = { (float)(e->cx * (double)P - cam[0]), -(float)cam[1], (float)(e->cz * (double)P - cam[2]) };
        if (e->blas >= 0) rt_add_instance(cs->rt, slot, e->blas, o, rt_mask(e->layer));
        if (e->blasFar >= 0 && !homes_near_drawn(cs, e)) rt_add_instance(cs->rt, slot, e->blasFar, o, rt_mask(e->layer));
    }
}

/* --------------------------------------------------------------- update --- */

static int cmp_want(const void *a, const void *b) {
    float ka = ((const Want *)a)->key, kb = ((const Want *)b)->key;
    return ka < kb ? -1 : ka > kb ? 1 : 0;
}

static void push_want(ChunkSystem *cs, int cx, int cz, int layer, float key, float prio, int inView) {
    if (cs->wantCount == cs->wantCap) {
        cs->wantCap = cs->wantCap ? cs->wantCap * 2 : 4096;
        cs->want = (Want *)realloc(cs->want, sizeof(Want) * cs->wantCap);
        cs->wantOrder = (int *)realloc(cs->wantOrder, sizeof(int) * cs->wantCap);
        if (!cs->want || !cs->wantOrder) fatal("out of memory growing the chunk wants");
    }
    Want *w = &cs->want[cs->wantCount++];
    w->cx = cx; w->cz = cz; w->layer = layer; w->key = key; w->prio = prio; w->inView = inView;
}

static const Want *g_prioWant;
static int cmp_prio(const void *a, const void *b) {
    float pa = g_prioWant[*(const int *)a].prio, pb = g_prioWant[*(const int *)b].prio;
    return pa < pb ? -1 : pa > pb ? 1 : *(const int *)a - *(const int *)b;
}

/* The camera's ground velocity (m/s), measured over a quarter second or so:
 * the lead want_chunks gives the chunks ahead. A jump (or the first frame)
 * reads as standing still. */
static void track_motion(ChunkSystem *cs, const double cam[3]) {
    double now = glfwGetTime(), dt = now - cs->motionTime;
    if (cs->motionTime > 0.0 && dt < 0.25) return;
    double vx = (cam[0] - cs->motionCam[0]) / dt, vz = (cam[2] - cs->motionCam[1]) / dt;
    int moved = cs->motionTime > 0.0 && dt < 1.0 && vx * vx + vz * vz < MOTION_MAX * MOTION_MAX;
    cs->vel[0] = moved ? (float)vx : 0.0f;
    cs->vel[1] = moved ? (float)vz : 0.0f;
    cs->motionCam[0] = cam[0];
    cs->motionCam[1] = cam[2];
    cs->motionTime = now;
}

static const double *g_sortCam;
static ChunkSystem *g_sortCs;
static int cmp_ready(const void *a, const void *b) {
    float da = entry_dist2(&g_sortCs->entries[*(const int *)a], g_sortCam);
    float db = entry_dist2(&g_sortCs->entries[*(const int *)b], g_sortCam);
    return da < db ? -1 : da > db ? 1 : 0;
}

/* 1. Collect finished meshes from the workers. */
static void collect_finished(ChunkSystem *cs) {
    mutex_lock(&cs->doneLock);
    for (int i = 0; i < cs->doneCount; ++i) {
        Result *r = &cs->done[i];
        int idx = r->lineage == cs->tf->lineage ? table_find(cs, r->cx, r->cz, r->layer) : -1;
        if (idx >= 0 && cs->entries[idx].state == CS_QUEUED) {
            cs->entries[idx].mesh = r->mesh;
            cs->entries[idx].state = CS_READY;
            cs->ready[cs->readyCount++] = idx;
        } else {
            mesh_free(&r->mesh);
        }
    }
    cs->doneCount = 0;
    mutex_unlock(&cs->doneLock);

}

/* 2. Withdraw jobs no worker has started yet; they are re-prioritised below. */
static void withdraw_jobs(ChunkSystem *cs) {
    mutex_lock(&cs->jobLock);
    for (int i = cs->jobHead; i < cs->jobCount; ++i) {
        int idx = table_find(cs, cs->jobs[i].cx, cs->jobs[i].cz, cs->jobs[i].layer);
        if (idx >= 0 && cs->entries[idx].state == CS_QUEUED) table_remove(cs, idx);
    }
    cs->jobHead = cs->jobCount = 0;
    mutex_unlock(&cs->jobLock);

}

/* 3. Frustum fill: every chunk inside the view distance whose conservative
 *    bounds touch the frustum, plus a ring around the player and a guard
 *    band beside the frustum; and the lobbies and litter of the chunks near
 *    the camera, just behind the chunks themselves. Their priority leads a
 *    moving camera (see LEAD_GAIN). high: the eye is on an office floor. */
static void want_chunks(ChunkSystem *cs, const Frustum *frp, const double cam[3], bool high) {
    const float P = CHUNK_SIZE;
    const Frustum fr = *frp;
    cs->wantCount = 0;
    cs->inViewMissing = 0;
    track_motion(cs, cam);
    float speed = sqrtf(cs->vel[0] * cs->vel[0] + cs->vel[1] * cs->vel[1]);
    float lead = LEAD_GAIN * minf(speed / LEAD_SPEED, 1.0f);
    int ccx = (int)floor(cam[0] / P), ccz = (int)floor(cam[2] / P);
    int rad = (int)ceilf(VIEW_DISTANCE / P) + 1;
    for (int dz = -rad; dz <= rad; ++dz) {
        for (int dx = -rad; dx <= rad; ++dx) {
            int cx = ccx + dx, cz = ccz + dz;
            float x0 = (float)(cx * (double)P - cam[0]), z0 = (float)(cz * (double)P - cam[2]);
            float nx = clampf(0.0f, x0, x0 + P), nz = clampf(0.0f, z0, z0 + P);
            float d = sqrtf(nx * nx + nz * nz);
            if (d > VIEW_DISTANCE) continue;
            int idx = table_find(cs, cx, cz, 0);
            float y1;
            vec3 mn, mx;
            const KnownBounds *kb = known_slot(cs, cx, cz, false);
            if (idx >= 0 && cs->entries[idx].state == CS_RESIDENT) {
                Entry *e = &cs->entries[idx];
                mn = v3(x0 + e->mn[0], e->mn[1] - (float)cam[1], z0 + e->mn[2]);
                mx = v3(x0 + e->mx[0], e->mx[1] - (float)cam[1], z0 + e->mx[2]);
            } else if (kb) {
                mn = v3(x0 + kb->mn[0], kb->mn[1] - (float)cam[1], z0 + kb->mn[2]);
                mx = v3(x0 + kb->mx[0], kb->mx[1] - (float)cam[1], z0 + kb->mx[2]);
            } else {
                /* Buildings centred in the chunk may overhang it. */
                float g0, g1;
                city_ground_range(cx, cz, &g0, &g1);
                y1 = g1 + city_height_cap(cx, cz);
                mn = v3(x0 - CITY_OVERHANG, g0 - (float)cam[1] - 1.0f, z0 - CITY_OVERHANG);
                mx = v3(x0 + P + CITY_OVERHANG, y1 - (float)cam[1], z0 + P + CITY_OVERHANG);
            }
            int inView = frustum_test_aabb(&fr, mn, mx);
            /* Within a light's reach of the frustum, a chunk can shadow what is
             * in view, so it is kept too: shadows never wait for it to stream in. */
            const float R = SHADOW_REACH;
            int casts = !inView && cs->rt && d < RT_RANGE &&
                        frustum_test_aabb(&fr, v3(mn.x - R, mn.y - R, mn.z - R), v3(mx.x + R, mx.y + R, mx.z + R));
            const float G = GUARD_SLOPE * d;
            int guard = !inView && !casts && d < GUARD_DISTANCE &&
                        frustum_test_aabb(&fr, v3(mn.x - G, mn.y, mn.z - G), v3(mx.x + G, mx.y, mx.z + G));
            /* ahead of the camera's motion: the cosine to the chunk's nearest point */
            float ahead = d > 0.0f && speed > 0.0f ? maxf((nx * cs->vel[0] + nz * cs->vel[1]) / (d * speed), 0.0f) : 0.0f;
            float f = 1.0f - lead * ahead;
            if (inView) push_want(cs, cx, cz, 0, d, d * f, 1);
            else if (casts) push_want(cs, cx, cz, 0, d + 40.0f, (d + 40.0f) * f, 0);
            else if (d < NEAR_RING_DIST) push_want(cs, cx, cz, 0, d * 3.0f + 200.0f, (d * 3.0f + 200.0f) * f, 0);
            else if (guard) push_want(cs, cx, cz, 0, d * 1.3f + 100.0f, (d * 1.3f + 100.0f) * f, 0);
            if (inView && d < MISSING_DISTANCE && (idx < 0 || cs->entries[idx].state != CS_RESIDENT)) cs->inViewMissing++;
            float kl = d + 60.0f + (inView ? 0.0f : d * 2.0f), kp = d + 70.0f + (inView ? 0.0f : d * 2.0f), kt = d + 30.0f + (inView ? 0.0f : d * 2.0f);
            float kf = d + 40.0f + (inView ? 0.0f : d * 2.0f);
            if (d < INTERIOR_DISTANCE) push_want(cs, cx, cz, 1, kl, kl * f, inView);
            if (d < INTERIOR_DISTANCE) push_want(cs, cx, cz, LAYER_PLANTS, kp, kp * f, inView);
            /* EI4b: from an office floor high over the street, how far down the detail lies counts too: the litter on the ground,
             * the furniture (its condensers up the walls to 60 m), the houses (blocks to 90 m) */
            float up = 0.0f;
            if (high && d < PROPS_DISTANCE) {
                float g0, g1;
                city_ground_range(cx, cz, &g0, &g1);
                up = maxf((float)cam[1] - g1, 0.0f);
            }
            const float dLitter = hypotf(d, maxf(up - 12.0f, 0.0f)), dProps = hypotf(d, maxf(up - 60.0f, 0.0f)), dHomes = hypotf(d, maxf(up - 90.0f, 0.0f));
            if (dLitter < LITTER_DISTANCE) push_want(cs, cx, cz, 2, kt, kt * f, inView);
            if (dProps < PROPS_DISTANCE) push_want(cs, cx, cz, LAYER_PROPS, kf, kf * f, inView);
            /* HM3a: the houses' near shells, where the base layer holds houses */
            if (dHomes < HOME_NEAR_DISTANCE && idx >= 0 && cs->entries[idx].state == CS_RESIDENT && cs->entries[idx].nhome) {
                /* drawn just before its chunk's base layer (its key a hair under the chunk's), so the lawns under the
                 * houses go unshaded; queued after it */
                const float kh = d - 0.01f + (inView ? 0.0f : d * 2.0f), ph = d + 20.0f + (inView ? 0.0f : d * 2.0f);
                push_want(cs, cx, cz, LAYER_HOMES, kh, ph * f, inView);
                /* (snag 2026-12-14) and its other parts, once part 0 says how many */
                const int h0 = table_find(cs, cx, cz, LAYER_HOMES);
                if (h0 >= 0 && cs->entries[h0].state == CS_RESIDENT)
                    for (int p = 1; p < cs->entries[h0].homeParts && p < HOMES_PARTS_MAX; ++p) push_want(cs, cx, cz, homes_layer(p), kh, ph * f, inView);
            }
            /* SF2: each vendor's near body within VENDOR_BODY_DISTANCE (the base layer lists them), nearest first */
            if (d < VENDOR_BODY_DISTANCE + CHUNK_SIZE && city_kit_mode() != KIT_OFF && idx >= 0 && cs->entries[idx].state == CS_RESIDENT) {
                const Entry *eb = &cs->entries[idx];
                for (uint32_t b = 0; b < eb->nvbody; ++b) {
                    const VendorBodySpot *v = &eb->vbody[b];
                    const float bx = x0 + v->x, bz = z0 + v->z;
                    const float bh = maxf((float)cam[1] - v->y - 6.0f, 0.0f);
                    const float bd = maxf(sqrtf(bx * bx + bz * bz + bh * bh) - v->r, 0.0f);
                    if (bd > VENDOR_BODY_DISTANCE) continue;
                    const float by = v->y - (float)cam[1];
                    const int bin = frustum_test_aabb(&fr, v3(bx - v->r, by - 0.5f, bz - v->r), v3(bx + v->r, by + 6.0f, bz + v->r));
                    const float kb = bd + 20.0f + (bin ? 0.0f : bd * 2.0f);
                    push_want(cs, cx, cz, LAYER_VBODY + (int)b, kb, kb * f, bin);
                }
            }
        }
    }
    qsort(cs->want, cs->wantCount, sizeof(Want), cmp_want);

}

/* Queues the wanted chunks not yet known and within the pool's reach, by
 * priority, for the workers. Returns how many wanted chunks are queued. */
static int queue_wanted(ChunkSystem *cs, uint64_t frame, const double cam[3]) {
    const double P = CHUNK_SIZE, reach2 = (double)cs->reach * cs->reach;
    Job newJobs[MAX_JOBS];
    int nj = 0, queued = 0;
    cs->stats.viewWaiting = 0;
    for (int i = 0; i < cs->wantCount; ++i) cs->wantOrder[i] = i;
    g_prioWant = cs->want;
    qsort(cs->wantOrder, (size_t)cs->wantCount, sizeof(int), cmp_prio);
    for (int i = 0; i < cs->wantCount; ++i) {
        Want *w = &cs->want[cs->wantOrder[i]];
        int idx = table_find(cs, w->cx, w->cz, w->layer);
        const double x = (w->cx + 0.5) * P - cam[0], z = (w->cz + 0.5) * P - cam[2], far2 = x * x + z * z;
        if (w->inView && far2 <= reach2 && far2 < (double)MISSING_DISTANCE * MISSING_DISTANCE && (idx < 0 || cs->entries[idx].state != CS_RESIDENT)) cs->stats.viewWaiting++;
        if (idx < 0) {
            if (nj >= MAX_JOBS || cs->freeEntryCount < ENTRY_QUEUE_MIN) continue;
            if (far2 > reach2) continue;   /* its proxies stand in (relax_reach) */
            idx = table_insert(cs, w->cx, w->cz, w->layer);
            if (idx < 0) continue;
            cs->entries[idx].state = CS_QUEUED;
            newJobs[nj].cx = w->cx; newJobs[nj].cz = w->cz; newJobs[nj].layer = w->layer; newJobs[nj].frame = cs->tf; nj++;
        }
        cs->entries[idx].lastSeen = frame;
        if (cs->entries[idx].state == CS_QUEUED) queued++;
    }
    if (nj) {
        mutex_lock(&cs->jobLock);
        memcpy(cs->jobs, newJobs, sizeof(Job) * nj);
        cs->jobHead = 0;
        cs->jobCount = nj;
        cond_broadcast(&cs->jobCond);
        mutex_unlock(&cs->jobLock);
    }
    return queued;
}

/* How far a table's lights reach (records from 6: light_tiles.c build_lights), each as far as cityLights takes it, for
 * the land's (build_land_records). */
static void light_rect(Entry *e, const uint32_t *recs, uint32_t n) {
    e->lightRect[0] = e->lightRect[1] = 1e9f;
    e->lightRect[2] = e->lightRect[3] = -1e9f;
    for (uint32_t k = 6; k < n; ++k) {
        const uint32_t *rec = &recs[k * 4];
        float x, z;
        memcpy(&x, &rec[0], 4);
        memcpy(&z, &rec[2], 4);
        uint32_t w = rec[3];
        int flame = (w & 3u) < 2u && ((w >> 26) & 3u) == 3u;   /* common.glsl isFlame */
        float reach = flame ? 80.0f : (w & 3u) < 2u ? SHADOW_REACH : 12.0f;   /* common.glsl FLAME_REACH, lampFalloff, shopFalloff */
        e->lightRect[0] = fminf(e->lightRect[0], x - reach); e->lightRect[1] = fminf(e->lightRect[1], z - reach);
        e->lightRect[2] = fmaxf(e->lightRect[2], x + reach); e->lightRect[3] = fmaxf(e->lightRect[3], z + reach);
    }
}

/* Whether a homes layer with lamps is resident at or beside (cx, cz). */
static int homes_lit_round(ChunkSystem *cs, int cx, int cz) {
    for (int dz = -1; dz <= 1; ++dz)
        for (int dx = -1; dx <= 1; ++dx) {
            for (int p = 0; p < HOMES_PARTS_MAX; ++p) {
                int h = table_find(cs, cx + dx, cz + dz, homes_layer(p));
                if (h >= 0 && cs->entries[h].state == CS_RESIDENT && cs->entries[h].nlsrc) return 1;
            }
        }
    return 0;
}

/* HM6a: the base layers marked to relight, their tables built again (city_table_lights) from their own lights and the
 * lamps of the homes layers resident round them, each into a fresh page (the old one freed once the frames drawing
 * with it retire), within what is left of the staging buffer. */
static void relight_bases(ChunkSystem *cs, Buffer *stg, VkDeviceSize *stgOff, VkBufferCopy *regions, int *nreg, int maxReg, uint64_t frame) {
    static CityLight more[4096];
    for (int i = 0; i < MAX_ENTRIES; ++i) {
        Entry *e = &cs->entries[i];
        if (!e->relight || e->state != CS_RESIDENT || e->layer != 0) { e->relight = 0; continue; }
        if (*nreg >= maxReg || !cs->freeLightCount) return;
        int nm = 0;
        for (int dz = -1; dz <= 1; ++dz)
            for (int dx = -1; dx <= 1; ++dx) {
                for (int p = 0; p < HOMES_PARTS_MAX; ++p) {   /* (each part's lamps) */
                    int h = table_find(cs, e->cx + dx, e->cz + dz, homes_layer(p));
                    if (h < 0 || cs->entries[h].state != CS_RESIDENT) continue;
                    const Entry *eh = &cs->entries[h];
                    for (uint32_t k = 0; k < eh->nlsrc && nm < (int)ARRAY_LEN(more); ++k) {
                        CityLight L = eh->lsrc[k];
                        L.x += (float)dx * CHUNK_SIZE;
                        L.z += (float)dz * CHUNK_SIZE;
                        if (L.x < e->mn[0] - L.range || L.x > e->mx[0] + L.range || L.z < e->mn[2] - L.range || L.z > e->mx[2] + L.range) continue;
                        more[nm++] = L;
                    }
                }
            }
        uint32_t nrec;
        uint32_t *rec = city_table_lights(e->lsrc, (int)e->nlsrc, more, nm, e->mn, e->mx, e->ltop, &nrec);
        VkDeviceSize lbytes = (VkDeviceSize)nrec * 16, off = (*stgOff + 255) & ~(VkDeviceSize)255;
        if (off + lbytes > STAGING_BYTES) { free(rec); return; }
        uint16_t lp = cs->freeLight[--cs->freeLightCount];
        memcpy((uint8_t *)stg->mapped + off, rec, lbytes);
        regions[*nreg].srcOffset = off;
        regions[*nreg].dstOffset = (VkDeviceSize)lp * LIGHT_PAGE_RECS * 16;
        regions[*nreg].size = lbytes;
        (*nreg)++;
        *stgOff = off + lbytes;
        if (e->lightPage >= 0) {
            cs->pendingLight[cs->pendingLightCount].page = (uint16_t)e->lightPage;
            cs->pendingLight[cs->pendingLightCount].frame = frame;
            cs->pendingLightCount++;
        }
        e->lightPage = lp;
        light_rect(e, rec, nrec);
        free(rec);
        e->relight = 0;
        cs->stats.relights++;
    }
}

/* 4. Upload ready meshes, nearest first, within the staging budget; build
 *    the BLAS of those arriving within shadow range. Returns how many. */
static int upload_ready(ChunkSystem *cs, VkCommandBuffer cmd, int slot, uint64_t frame, const double cam[3]) {
    evict_to_watermark(cs, frame, cam);
    g_sortCam = cam; g_sortCs = cs;
    qsort(cs->ready, cs->readyCount, sizeof(int), cmp_ready);
    Buffer *stg = &cs->staging[slot];
    VkDeviceSize stgOff = 0;
    VkBufferCopy regions[512], lightRegions[256];
    int nreg = 0, nlreg = 0, uploads = 0, r = 0;
    for (; r < cs->readyCount; ++r) {
        Entry *e = &cs->entries[cs->ready[r]];
        uint32_t vc = e->mesh.count;
        int np = (int)((vc + PAGE_VERTS - 1) / PAGE_VERTS);
        if (np > MAX_CHUNK_PAGES) {
            fprintf(stderr, "chunk (%d, %d) layer %d too large (%u vertices), truncated\n", e->cx, e->cz, e->layer, vc);
            np = MAX_CHUNK_PAGES; vc = np * PAGE_VERTS;
        }
        VkDeviceSize bytes = (VkDeviceSize)vc * sizeof(Vertex);
        VkDeviceSize lbytes = (VkDeviceSize)e->mesh.nlights * 16;
        VkDeviceSize lightOff = (stgOff + bytes + 255) & ~(VkDeviceSize)255;
        if (lightOff + lbytes > STAGING_BYTES || nreg + np > (int)ARRAY_LEN(regions) || nlreg >= (int)ARRAY_LEN(lightRegions)) break;
        if (cs->freePageCount < np || (lbytes && !cs->freeLightCount)) break;
        if (lbytes) {
            uint16_t lp = cs->freeLight[--cs->freeLightCount];
            memcpy((uint8_t *)stg->mapped + lightOff, e->mesh.lights, lbytes);
            lightRegions[nlreg].srcOffset = lightOff;
            lightRegions[nlreg].dstOffset = (VkDeviceSize)lp * LIGHT_PAGE_RECS * 16;
            lightRegions[nlreg].size = lbytes;
            nlreg++;
            e->lightPage = lp;
        }
        light_rect(e, e->mesh.lights, e->mesh.nlights);
        memcpy((uint8_t *)stg->mapped + stgOff, e->mesh.v, bytes);
        for (int p = 0; p < np; ++p) {
            uint16_t page = cs->freePages[--cs->freePageCount];
            uint32_t first = p * PAGE_VERTS;
            uint32_t cnt = vc - first < PAGE_VERTS ? vc - first : PAGE_VERTS;
            e->pages[p] = page;
            regions[nreg].srcOffset = stgOff + (VkDeviceSize)first * sizeof(Vertex);
            regions[nreg].dstOffset = (VkDeviceSize)page * PAGE_VERTS * sizeof(Vertex);
            regions[nreg].size = (VkDeviceSize)cnt * sizeof(Vertex);
            nreg++;
        }
        stgOff = (lightOff + lbytes + 255) & ~(VkDeviceSize)255;
        e->npages = np;
        e->vcount = vc;
        if (cs->rt) {
            caster_indices(e, e->mesh.v, vc);
            cs->uploaded[uploads] = cs->ready[r];
        }
        memcpy(e->mn, e->mesh.mn, sizeof(e->mn));
        memcpy(e->mx, e->mesh.mx, sizeof(e->mx));
        if (e->layer == 0) {
            KnownBounds *kb = known_slot(cs, e->cx, e->cz, true);
            kb->cx = e->cx; kb->cz = e->cz; kb->used = 1;
            memcpy(kb->mn, e->mn, sizeof(kb->mn));
            memcpy(kb->mx, e->mx, sizeof(kb->mx));
        }
        e->sky = e->mesh.sky;
        e->nsky = e->mesh.nsky;
        e->mesh.sky = NULL;
        e->air = e->mesh.air;
        e->nair = e->mesh.nair;
        e->mesh.air = NULL;
        e->flame = e->mesh.flame;
        e->nflame = e->mesh.nflame;
        e->mesh.flame = NULL;
        e->plume = e->mesh.plume;
        e->nplume = e->mesh.nplume;
        e->mesh.plume = NULL;
        e->grass = e->mesh.grass;
        e->ngrass = e->mesh.ngrass;
        e->mesh.grass = NULL;
        e->kit = e->mesh.kit;
        e->nkit = e->mesh.nkit;
        e->mesh.kit = NULL;
        e->leaf = e->mesh.leaf;
        e->nleaf = e->mesh.nleaf;
        e->mesh.leaf = NULL;
        e->vbody = e->mesh.vbody;
        e->nvbody = e->mesh.nvbody;
        e->mesh.vbody = NULL;
        e->nhome = e->mesh.nhome;
        e->homeParts = e->mesh.homeParts;
        e->lsrc = e->mesh.lsrc;
        e->nlsrc = e->mesh.nlsrc;
        e->ltop = e->mesh.ltop;
        e->mesh.lsrc = NULL;
        mesh_free(&e->mesh);
        e->state = CS_RESIDENT;
        /* HM6a: a homes layer's lamps into the tables round it; a base layer's table with the lamps already there */
        if (is_homes_layer(e->layer) && e->nlsrc) mark_relight(cs, e->cx, e->cz);
        else if (e->layer == 0 && homes_lit_round(cs, e->cx, e->cz)) e->relight = 1;
        uploads++;
    }
    relight_bases(cs, stg, &stgOff, lightRegions, &nlreg, (int)ARRAY_LEN(lightRegions), frame);
    memmove(cs->ready, cs->ready + r, sizeof(int) * (cs->readyCount - r));
    cs->readyCount -= r;
    if (nreg) vkCmdCopyBuffer(cmd, stg->buf, cs->pool.buf, (uint32_t)nreg, regions);
    if (nlreg) vkCmdCopyBuffer(cmd, stg->buf, cs->lightPool.buf, (uint32_t)nlreg, lightRegions);
    if (nreg || nlreg) {
        /* the BLAS builds read the vertices too, when there are any (the stage needs the feature) */
        VkPipelineStageFlags2 readers = VK_PIPELINE_STAGE_2_VERTEX_ATTRIBUTE_INPUT_BIT | VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT |
                                        VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
        if (cs->rt) readers |= VK_PIPELINE_STAGE_2_ACCELERATION_STRUCTURE_BUILD_BIT_KHR;
        vk_memory_barrier(cmd, VK_PIPELINE_STAGE_2_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT, readers,
                          VK_ACCESS_2_VERTEX_ATTRIBUTE_READ_BIT | VK_ACCESS_2_SHADER_STORAGE_READ_BIT | VK_ACCESS_2_SHADER_READ_BIT);
    }
    /* A chunk arriving within range gets its BLAS in the frame it is first
     * drawn, so it never appears without its shadows. */
    for (int u = 0; cs->rt && u < uploads; ++u) {
        Entry *e = &cs->entries[cs->uploaded[u]];
        if ((e->rtTotal || e->rtTotalFar) && chunk_dist(e, cam) < RT_RANGE) build_blas(cs, cmd, slot, e);
    }
    return uploads;
}

/* EI4b: from inside the office floor being explored the city is seen by its windows alone. Each of them that is in view makes a
 * pyramid from the eye: a chunk's box outside all of them is not drawn. NEONCITY_OFFICE_PORTALS=0 turns it off, to compare. */
typedef struct Portals { int n; bool on; float p[16][4][3]; } Portals;
static Portals office_portals_seen(const ChunkSystem *cs, const Frustum *fr, const double cam[3]) {
    static int off = -1;
    if (off < 0) { const char *e = getenv("NEONCITY_OFFICE_PORTALS"); off = e && atoi(e) == 0; }
    Portals out;
    out.n = 0;
    if (cs->hasLift && cs->lift.shut && !off) { out.on = true; return out; }   /* EI5a: a car's walls all round */
    out.on = cs->hasOffice && cs->office.inside && !off;
    for (int i = 0; out.on && i < cs->office.nportal; ++i) {
        const float o[3] = { (float)(cs->office.cx * (double)CHUNK_SIZE - cam[0]), -(float)cam[1], (float)(cs->office.cz * (double)CHUNK_SIZE - cam[2]) };
        float c[4][3], mn[3] = { 1e9f, 1e9f, 1e9f }, mx[3] = { -1e9f, -1e9f, -1e9f }, mid[3] = { 0, 0, 0 };
        for (int k = 0; k < 4; ++k)
            for (int a = 0; a < 3; ++a) {
                c[k][a] = cs->office.portal[i][k][a] + o[a];
                mn[a] = minf(mn[a], c[k][a]); mx[a] = maxf(mx[a], c[k][a]); mid[a] += 0.25f * c[k][a];
            }
        if (!frustum_test_aabb(fr, v3(mn[0], mn[1], mn[2]), v3(mx[0], mx[1], mx[2]))) continue;
        for (int k = 0; k < 4; ++k) {   /* the plane by the eye and an edge, its inside the window's middle's side, a hair wider than it */
            const float *u = c[k], *v = c[(k + 1) & 3];
            float n[3] = { u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0] };
            const float side = n[0] * mid[0] + n[1] * mid[1] + n[2] * mid[2], len = sqrtf(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
            for (int a = 0; a < 3; ++a) out.p[out.n][k][a] = len > 1e-6f ? n[a] * (side < 0.0f ? -1.0f : 1.0f) / len : 0.0f;
        }
        out.n++;
    }
    return out;
}
static bool portals_see(const Portals *q, vec3 mn, vec3 mx) {
    if (!q->on) return true;
    for (int i = 0; i < q->n; ++i) {
        bool in = true;
        for (int k = 0; k < 4 && in; ++k) {
            const float *p = q->p[i][k];
            in = p[0] * (p[0] >= 0 ? mx.x : mn.x) + p[1] * (p[1] >= 0 ? mx.y : mn.y) + p[2] * (p[2] >= 0 ? mx.z : mn.z) > -0.5f;
        }
        if (in) return true;
    }
    return false;
}

/* 5. Build the indirect draw list from resident, visible chunks (front to
 *    back), the plants' layer last: it is drawn with its own pipeline.
 *    Returns the draws; *nchunkOut, the chunk records used. */
static uint32_t build_draw_list(ChunkSystem *cs, int slot, const Frustum *frp, const double cam[3], uint32_t *nchunkOut) {
    const float P = CHUNK_SIZE;
    const Frustum fr = *frp;
    VkDrawIndirectCommand *cmds = (VkDrawIndirectCommand *)cs->indirect[slot].mapped;
    ChunkGPU *gpu = (ChunkGPU *)cs->chunkData[slot].mapped;
    uint32_t ndraw = 0, nchunk = 0;
    uint32_t seen[4] = { 0, 0, 0, 0 };   /* SF4 */
    const Portals portals = office_portals_seen(cs, &fr, cam);
    cs->plantFirst[slot] = UINT32_MAX;
    for (int k = 0; k < 2 * cs->wantCount && nchunk < MAX_DRAW_CHUNKS; ++k) {
        if (k == cs->wantCount) cs->plantFirst[slot] = ndraw;
        Want *w = &cs->want[k % cs->wantCount];
        if (!w->inView || (w->layer == LAYER_PLANTS) != (k >= cs->wantCount)) continue;
        int idx = table_find(cs, w->cx, w->cz, w->layer);
        if (idx < 0 || cs->entries[idx].state != CS_RESIDENT || (!cs->entries[idx].npages && !cs->entries[idx].nkit)) continue;
        Entry *e = &cs->entries[idx];
        float x0 = (float)(e->cx * (double)P - cam[0]), z0 = (float)(e->cz * (double)P - cam[2]);
        float y0 = -(float)cam[1];
        vec3 mn = v3(x0 + e->mn[0], y0 + e->mn[1], z0 + e->mn[2]);
        vec3 mx = v3(x0 + e->mx[0], y0 + e->mx[1], z0 + e->mx[2]);
        if (!frustum_test_aabb(&fr, mn, mx)) continue;
        e->drawn = cs->frame + 1;   /* (one no window shows is not wanted as boxes either: chunks_drawn) */
        if (!portals_see(&portals, mn, mx)) continue;
        e->drawRec = (int)nchunk;
        e->drawRecFrame = cs->frame + 1;
        ChunkGPU *g = &gpu[nchunk];
        g->origin[0] = x0; g->origin[1] = y0; g->origin[2] = z0; g->origin[3] = 0;
        memset(g->bodies, 0, sizeof(g->bodies));
        if (e->layer == 0) {
            /* SF4: the hours codes of the vendors in view (their sites, and their lights' reach, within VENDOR_SEEN_FAR
             * and the frustum): those codes keep what they show this frame (nb_hours_update) */
            for (uint32_t b = 0; b < e->nvbody; ++b) {
                const VendorBodySpot *v = &e->vbody[b];
                const float cx = x0 + v->x, cy = y0 + v->y, cz = z0 + v->z, r = v->r + 10.0f;
                if (cx * cx + cy * cy + cz * cz > (VENDOR_SEEN_FAR + r) * (VENDOR_SEEN_FAR + r)) continue;
                if (!frustum_test_aabb(&fr, v3(cx - r, cy - r, cz - r), v3(cx + r, cy + r, cz + r))) continue;
                seen[(v->hours >> 5) & 3] |= 1u << (v->hours & 31);
            }
            /* SF2: the vendors' far shells give way where their own near bodies are resident (city.vert), and
             * still wanted this frame: a body left resident once the camera backs out of VENDOR_BODY_DISTANCE is
             * no longer drawn, so its shell must come back */
            for (uint32_t b = 0; b < e->nvbody && b < VENDOR_BODIES_MAX; ++b) {
                int vi = table_find(cs, e->cx, e->cz, LAYER_VBODY + (int)b);
                if (vi >= 0 && cs->entries[vi].state == CS_RESIDENT && cs->entries[vi].npages && cs->entries[vi].lastSeen == cs->frame)
                    g->bodies[b >> 5] |= 1u << (b & 31u);
            }
            /* HM3a: the houses' far shells give way where their near layer is resident and still wanted */
            if (e->nhome) {
                if (homes_all_drawn(cs, e->cx, e->cz))
                    g->bodies[CHUNK_HOMES_NEAR_BIT >> 5] |= 1u << (CHUNK_HOMES_NEAR_BIT & 31u);
            }
        }
        g->info[0] = e->cx; g->info[1] = e->cz;
        int lp = e->lightPage;
        if (e->layer >= 1) {   /* interiors and litter are lit by their chunk's lamps, shopfronts and arcology lights */
            int base = table_find(cs, e->cx, e->cz, 0);
            lp = base >= 0 && cs->entries[base].state == CS_RESIDENT ? cs->entries[base].lightPage : -1;
        }
        g->info[2] = lp >= 0 ? lp * LIGHT_PAGE_RECS : -1;
        g->info[3] = (int32_t)e->graffiti;
        for (int p = 0; p < e->npages; ++p) {
            uint32_t first = p * PAGE_VERTS;
            VkDrawIndirectCommand *c = &cmds[ndraw++];
            c->vertexCount = e->vcount - first < PAGE_VERTS ? e->vcount - first : PAGE_VERTS;
            c->instanceCount = 1;
            c->firstVertex = (uint32_t)e->pages[p] * PAGE_VERTS;
            c->firstInstance = nchunk;
        }
        nchunk++;
    }
    cs->drawCount[slot] = ndraw;
    if (cs->plantFirst[slot] > ndraw) cs->plantFirst[slot] = ndraw;   /* no plants this frame */
    nb_hours_update(seen);   /* SF4: the codes out of view take the clock's */
    *nchunkOut = nchunk;
    return ndraw;
}

/* 5b. The land's lamps (shaders/terrain/land_lights.glsl): every resident
 *     chunk with lights in its table whose cell lies in the LAND_GRID x
 *     LAND_GRID grid round the camera's, by its chunk record (its record in
 *     the view's draws if it has one, else one of its own after them: a chunk
 *     behind the camera lights the land before it) and the box its lights
 *     reach. Returns the records used. */
_Static_assert((LAND_GRID / 2 - 2) * CHUNK_SIZE >= LAND_LIGHTS_FAR && LAND_GRID % 2 == 0,
               "the land's lamps' grid must reach LAND_LIGHTS_FAR and a cell beyond (distances.h), four cells to a vector");
static uint32_t build_land_records(ChunkSystem *cs, int slot, const double cam[3], uint32_t nchunk) {
    const double P = CHUNK_SIZE;
    ChunkGPU *gpu = (ChunkGPU *)cs->chunkData[slot].mapped;
    LandLights *ll = &cs->land;
    ll->cell0[0] = (int32_t)floor(cam[0] / P) - LAND_GRID / 2;
    ll->cell0[1] = (int32_t)floor(cam[2] / P) - LAND_GRID / 2;
    ll->corner[0] = (float)(ll->cell0[0] * P - cam[0]);
    ll->corner[1] = (float)(ll->cell0[1] * P - cam[2]);
    for (int i = 0; i < LAND_GRID * LAND_GRID; ++i) {
        ll->cell[i] = -1;
        ll->rect[i][0] = ll->rect[i][1] = 1e9f;   /* nothing there: no point lies within reach */
        ll->rect[i][2] = ll->rect[i][3] = -1e9f;
    }
    for (int i = 0; i < MAX_ENTRIES; ++i) {
        Entry *e = &cs->entries[i];
        if (e->state != CS_RESIDENT || e->layer != 0 || e->lightPage < 0 || e->lightRect[0] > e->lightRect[2]) continue;
        int gx = e->cx - ll->cell0[0], gz = e->cz - ll->cell0[1];
        if (gx < 0 || gz < 0 || gx >= LAND_GRID || gz >= LAND_GRID) continue;
        float x0 = (float)(e->cx * P - cam[0]), z0 = (float)(e->cz * P - cam[2]);
        int rec = e->drawRecFrame == cs->frame + 1 ? e->drawRec : -1;
        if (rec < 0) {
            if (nchunk >= MAX_DRAW_CHUNKS) continue;
            rec = (int)nchunk++;
            ChunkGPU *g = &gpu[rec];
            g->origin[0] = x0; g->origin[1] = -(float)cam[1]; g->origin[2] = z0; g->origin[3] = 0;
            g->info[0] = e->cx; g->info[1] = e->cz; g->info[2] = e->lightPage * LIGHT_PAGE_RECS; g->info[3] = 0;
            memset(g->bodies, 0, sizeof(g->bodies));
        }
        int c = gz * LAND_GRID + gx;
        ll->cell[c] = rec;
        float *b = ll->rect[c];
        b[0] = x0 + e->lightRect[0]; b[1] = z0 + e->lightRect[1]; b[2] = x0 + e->lightRect[2]; b[3] = z0 + e->lightRect[3];
    }
    return nchunk;
}

/* 6. Shelter map draws: resident chunks overlapping its square, whatever the
 *    view, after the view's ndraw draws and nchunk chunk records. */
static uint32_t build_shelter_draws(ChunkSystem *cs, int slot, const double cam[3], uint32_t ndraw, uint32_t nchunk) {
    const float P = CHUNK_SIZE;
    VkDrawIndirectCommand *cmds = (VkDrawIndirectCommand *)cs->indirect[slot].mapped;
    ChunkGPU *gpu = (ChunkGPU *)cs->chunkData[slot].mapped;
    const float SR = SHELTER_RADIUS + 1.0f;
    uint32_t sFirst = ndraw;
    for (int i = 0; i < MAX_ENTRIES && nchunk < MAX_DRAW_CHUNKS; ++i) {
        Entry *e = &cs->entries[i];
        if (e->state != CS_RESIDENT || e->layer || ndraw + (uint32_t)e->npages > INDIRECT_CAP) continue;   /* lobbies are under roofs; litter shelters nothing */
        float x0 = (float)(e->cx * (double)P - cam[0]), z0 = (float)(e->cz * (double)P - cam[2]);
        if (x0 + e->mx[0] < -SR || x0 + e->mn[0] > SR || z0 + e->mx[2] < -SR || z0 + e->mn[2] > SR) continue;
        ChunkGPU *g = &gpu[nchunk];
        g->origin[0] = x0; g->origin[1] = -(float)cam[1]; g->origin[2] = z0; g->origin[3] = 0;
        g->info[0] = e->cx; g->info[1] = e->cz; g->info[2] = -1; g->info[3] = 0;
        memset(g->bodies, 0, sizeof(g->bodies));
        for (int p = 0; p < e->npages; ++p) {
            uint32_t first = p * PAGE_VERTS;
            VkDrawIndirectCommand *c = &cmds[ndraw++];
            c->vertexCount = e->vcount - first < PAGE_VERTS ? e->vcount - first : PAGE_VERTS;
            c->instanceCount = 1;
            c->firstVertex = (uint32_t)e->pages[p] * PAGE_VERTS;
            c->firstInstance = nchunk;
        }
        nchunk++;
    }
    cs->shelterFirst[slot] = sFirst;
    cs->shelterCount[slot] = ndraw - sFirst;
    return ndraw;
}

/* 7. Depth prepass draws (ray-traced shadows): the view's draws of chunks
 *    close enough to hold a surface that receives shadows, as the same
 *    draws (the same chunk records), so both passes agree on every pixel. */
static uint32_t build_prepass_draws(ChunkSystem *cs, int slot, uint32_t ndraw) {
    const float P = CHUNK_SIZE;
    VkDrawIndirectCommand *cmds = (VkDrawIndirectCommand *)cs->indirect[slot].mapped;
    const ChunkGPU *gpu = (const ChunkGPU *)cs->chunkData[slot].mapped;
    uint32_t pFirst = ndraw;
    for (uint32_t i = 0; cs->rt && i < cs->plantFirst[slot] && ndraw < INDIRECT_CAP; ++i) {
        const ChunkGPU *g = &gpu[cmds[i].firstInstance];
        float nx = clampf(0.0f, g->origin[0], g->origin[0] + P), nz = clampf(0.0f, g->origin[2], g->origin[2] + P);
        if (sqrtf(nx * nx + nz * nz) > SHADOW_FAR + 80.0f) continue;   /* 80: a building's overhang of its chunk, and some */
        cmds[ndraw++] = cmds[i];
    }
    cs->preFirst[slot] = pFirst;
    cs->preCount[slot] = ndraw - pFirst;

    return ndraw;
}

/* 8. The vendors' kit (kit_gpu.c): every resident vendor layer's instances, by
 *    the chunk record the view's draws gave it (none: they only cast shadows). */
static void update_kit(ChunkSystem *cs, VkCommandBuffer cmd, int slot, uint64_t frame, const double cam[3], const mat4 *viewProj) {
    kit_begin(cs->kit, cmd, slot, frame, viewProj, cs->vk->extent.height);
    const double P = CHUNK_SIZE;
    for (int i = 0; i < MAX_ENTRIES; ++i) {
        const Entry *e = &cs->entries[i];
        /* HM5: the houses' kit too; HM7b1c: the base layer's (the lanes' gated entries' leaves) */
        if (e->state != CS_RESIDENT || (!is_vendor_layer(e->layer) && !is_homes_layer(e->layer) && e->layer != 0) || !e->nkit) continue;
        float o[3] = { (float)(e->cx * P - cam[0]), -(float)cam[1], (float)(e->cz * P - cam[2]) };
        kit_add(cs->kit, slot, e->kit, e->nkit, e->leaf, e->nleaf, o, e->drawRecFrame == cs->frame + 1 ? e->drawRec : -1, RT_MASK_CITY);
    }
    /* the loose kit, by the record of its chunk's ground (the base layer's) where that is drawn; else it only casts */
    for (int g = 0; g < cs->nloose; ++g) {
        const int i = table_find(cs, cs->loose[g].cx, cs->loose[g].cz, 0);
        const Entry *e = i >= 0 ? &cs->entries[i] : NULL;
        if (!e || e->state != CS_RESIDENT) continue;
        float o[3] = { (float)(e->cx * P - cam[0]), -(float)cam[1], (float)(e->cz * P - cam[2]) };
        kit_add(cs->kit, slot, cs->looseInst + cs->loose[g].first, cs->loose[g].n, NULL, 0, o, e->drawRecFrame == cs->frame + 1 ? e->drawRec : -1, RT_MASK_CITY);
    }
    if (cs->hasOffice && !cs->office.coming) {   /* the office floor, by its own record */
        const float o[3] = { (float)(cs->office.cx * P - cam[0]), -(float)cam[1], (float)(cs->office.cz * P - cam[2]) };
        kit_add(cs->kit, slot, cs->office.inst, cs->office.ninst, NULL, 0, o, cs->officeRec, RT_MASK_OFFICE);
    }
    for (int i = 0; i < cs->nfar; ++i) {   /* EI9d */
        const ChunksFar *f = &cs->far_[i];
        const float o[3] = { (float)(f->cx * P - cam[0]), -(float)cam[1], (float)(f->cz * P - cam[2]) };
        if (cs->farRec[i] >= 0) kit_add(cs->kit, slot, f->inst, f->ninst, NULL, 0, o, cs->farRec[i], 0);
    }
    if (cs->hasLift) {   /* EI5a: the lifts' cars, by theirs */
        const float o[3] = { (float)(cs->lift.cx * P - cam[0]), (float)((double)cs->lift.rise - cam[1]), (float)(cs->lift.cz * P - cam[2]) };
        kit_add(cs->kit, slot, cs->lift.inst, cs->lift.ninst, NULL, 0, o, cs->liftRec, RT_MASK_OFFICE);
    }
    kit_end(cs->kit, slot);
    cs->stats.castersWaiting += kit_stats(cs->kit).blasWaiting;
}

/* The office floor's chunk record, after the view's own, if it is in view; and its light table when it is another's. Returns
 * the records used. */
static uint32_t build_office_record(ChunkSystem *cs, VkCommandBuffer cmd, int slot, const Frustum *fr, const double cam[3], uint32_t nchunk) {
    cs->officeRec = -1;
    if (!cs->hasOffice || !cs->office.nrecs) return nchunk;
    const ChunksOffice *o = &cs->office;   /* (one still ridden to brings its table, and no record: nothing of it is drawn) */
    if (cs->officeVersion != o->version) {
        cs->officeVersion = o->version;
        cs->officeHalf ^= 1;
        const VkDeviceSize at = (VkDeviceSize)(OFFICE_LIGHT_BASE + cs->officeHalf * OFFICE_LIGHT_RECS) * 16;
        const uint32_t n = o->nrecs < OFFICE_LIGHT_RECS ? o->nrecs : OFFICE_LIGHT_RECS;
        for (uint32_t i = 0; i < n; i += 4096)   /* 64 KB, the most an update takes */
            vkCmdUpdateBuffer(cmd, cs->lightPool.buf, at + (VkDeviceSize)i * 16, (VkDeviceSize)(n - i < 4096 ? n - i : 4096) * 16, o->recs + (size_t)i * 4);
        vk_memory_barrier(cmd, VK_PIPELINE_STAGE_2_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT,
                          VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_STORAGE_READ_BIT);
    }
    if (o->coming || nchunk >= MAX_DRAW_CHUNKS) return nchunk;
    const float x0 = (float)(o->cx * (double)CHUNK_SIZE - cam[0]), y0 = -(float)cam[1], z0 = (float)(o->cz * (double)CHUNK_SIZE - cam[2]);
    if (!frustum_test_aabb(fr, v3(x0 + o->mn[0], y0 + o->mn[1], z0 + o->mn[2]), v3(x0 + o->mx[0], y0 + o->mx[1], z0 + o->mx[2]))) return nchunk;
    ChunkGPU *g = &((ChunkGPU *)cs->chunkData[slot].mapped)[nchunk];
    memset(g, 0, sizeof(*g));
    g->origin[0] = x0; g->origin[1] = y0; g->origin[2] = z0; g->origin[3] = 1.0f;
    g->info[0] = o->cx; g->info[1] = o->cz;
    g->info[2] = (int32_t)(OFFICE_LIGHT_BASE + cs->officeHalf * OFFICE_LIGHT_RECS);
    cs->officeRec = (int)nchunk;
    return nchunk + 1;
}

/* The records of the change floors in view, and their tables where those are others' (EI9d). Like the city they are seen by the open floor's windows
 * alone, and not at all from a lift's shut car: it goes up through its own tower's, whose slab and shut doors would show in it. */
static uint32_t build_far_records(ChunkSystem *cs, VkCommandBuffer cmd, int slot, const Frustum *fr, const double cam[3], uint32_t nchunk) {
    const Portals portals = office_portals_seen(cs, fr, cam);
    bool wrote = false;
    cs->stats.farDrawn = 0;
    for (int i = 0; i < cs->nfar; ++i) {
        const ChunksFar *f = &cs->far_[i];
        const uint32_t base = FAR_LIGHT_BASE + (uint32_t)f->slot * CHANGE_LIGHT_RECS;
        cs->farRec[i] = -1;
        if (cs->farVersion[f->slot] != f->version) {
            cs->farVersion[f->slot] = f->version;
            vkCmdUpdateBuffer(cmd, cs->lightPool.buf, (VkDeviceSize)base * 16, (VkDeviceSize)f->nrecs * 16, f->recs);
            wrote = true;
        }
        const float x0 = (float)(f->cx * (double)CHUNK_SIZE - cam[0]), y0 = -(float)cam[1], z0 = (float)(f->cz * (double)CHUNK_SIZE - cam[2]);
        const vec3 mn = v3(x0 + f->mn[0], y0 + f->mn[1], z0 + f->mn[2]), mx = v3(x0 + f->mx[0], y0 + f->mx[1], z0 + f->mx[2]);
        if (nchunk >= MAX_DRAW_CHUNKS || !frustum_test_aabb(fr, mn, mx) || !portals_see(&portals, mn, mx)) continue;
        ChunkGPU *g = &((ChunkGPU *)cs->chunkData[slot].mapped)[nchunk];
        memset(g, 0, sizeof(*g));
        g->origin[0] = x0; g->origin[1] = y0; g->origin[2] = z0; g->origin[3] = 2.0f;
        g->info[0] = f->cx; g->info[1] = f->cz; g->info[2] = (int32_t)base;
        cs->farRec[i] = (int)nchunk++;
        cs->stats.farDrawn++;
        if (cs->hasLift && cs->lift.shut) cs->stats.farInCar++;
    }
    if (wrote) vk_memory_barrier(cmd, VK_PIPELINE_STAGE_2_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT,
                                 VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_STORAGE_READ_BIT);
    return nchunk;
}

/* The lifts' cars' record and table (EI5a), as the floor's; the half of the table written is the one no frame in flight reads. */
static uint32_t build_lift_record(ChunkSystem *cs, VkCommandBuffer cmd, int slot, const double cam[3], uint32_t nchunk) {
    cs->liftRec = -1;
    if (!cs->hasLift || !cs->lift.nrecs || cs->lift.nrecs > LIFT_LIGHT_RECS || nchunk >= MAX_DRAW_CHUNKS) return nchunk;
    const ChunksLift *l = &cs->lift;
    const uint32_t base = LIFT_LIGHT_BASE + (l->version & 1u) * LIFT_LIGHT_RECS;
    if (cs->liftVersion != l->version) {
        cs->liftVersion = l->version;
        vkCmdUpdateBuffer(cmd, cs->lightPool.buf, (VkDeviceSize)base * 16, (VkDeviceSize)l->nrecs * 16, l->recs);
        vk_memory_barrier(cmd, VK_PIPELINE_STAGE_2_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT,
                          VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_STORAGE_READ_BIT);
    }
    ChunkGPU *g = &((ChunkGPU *)cs->chunkData[slot].mapped)[nchunk];
    memset(g, 0, sizeof(*g));
    g->origin[0] = (float)(l->cx * (double)CHUNK_SIZE - cam[0]); g->origin[1] = (float)((double)l->rise - cam[1]); g->origin[2] = (float)(l->cz * (double)CHUNK_SIZE - cam[2]);
    g->origin[3] = 1.0f;
    g->info[0] = l->cx; g->info[1] = l->cz;
    g->info[2] = (int32_t)base;
    cs->liftRec = (int)nchunk;
    return nchunk + 1;
}

static void update_stats(ChunkSystem *cs, int slot, int queued, uint32_t viewChunks, int uploads) {
    uint32_t residentCount = 0;
    int ph = 0, nh = 0, pb = 0;
    for (int i = 0; i < MAX_ENTRIES; ++i) {
        const Entry *e = &cs->entries[i];
        if (e->state != CS_RESIDENT) continue;
        residentCount++;
        if (is_homes_layer(e->layer)) { ph += e->npages; nh++; }
        else if (e->layer == 0) pb += e->npages;
    }
    cs->stats.pagesHomes = ph;
    cs->stats.homesResident = nh;
    cs->stats.pagesBase = pb;
    cs->stats.resident = (int)residentCount;
    cs->stats.queued = queued;
    cs->stats.ready = cs->readyCount;
    cs->stats.drawnChunks = (int)viewChunks;
    cs->stats.drawCalls = (int)cs->drawCount[slot];
    cs->stats.pagesTotal = POOL_PAGES;
    cs->stats.pagesUsed = POOL_PAGES - cs->freePageCount - cs->pendingFreeCount;
    cs->stats.uploadsThisFrame = uploads;
    cs->stats.inViewMissing = cs->inViewMissing;
    cs->stats.reach = cs->reach < REACH_ALL ? cs->reach : 0.0f;
    RtStats rs = rt_stats(cs->rt);
    cs->stats.blas = rs.blas;
    cs->stats.blasBuilds = rs.builds;
    cs->stats.instances = rs.instances;
    cs->stats.blasMB = (int)(rs.arenaUsedMB + 0.5);
}

/* In a frame of the same lineage everything stands; otherwise everything
 * built in the old one goes: queued jobs withdrawn, what is resident evicted
 * (its pages freed once the frames drawing it retire), results still to come
 * dropped when they arrive. */
void chunks_set_frame(ChunkSystem *cs, const TerrainFrame *f) {
    if (f->lineage == cs->tf->lineage) { cs->tf = f; return; }
    withdraw_jobs(cs);
    for (int i = 0; i < MAX_ENTRIES; ++i) {
        Entry *e = &cs->entries[i];
        if (!e->state) continue;
        if (e->state == CS_RESIDENT) evict(cs, i, cs->frame);
        else table_remove(cs, i);
    }
    cs->readyCount = 0;
    memset(cs->known, 0, sizeof(cs->known));
    cs->reach = REACH_ALL;
    cs->motionTime = 0.0;
    cs->tf = f;
}

void chunks_update(ChunkSystem *cs, VkCommandBuffer cmd, int slot, uint64_t frame,
                   const double cam[3], const mat4 *viewProj) {
    Frustum fr = frustum_from_matrix(*viewProj);
    cs->frame = frame;
    reclaim_pages(cs, frame);
    if (cs->rt) rt_begin_frame(cs->rt, cmd, slot, frame);
    collect_finished(cs);
    withdraw_jobs(cs);
    int queued;
    cs->stats.viewAhead = cs->hasLift && cs->lift.shut && cs->lift.ahead;
    if (cs->stats.viewAhead) {   /* EI5b: nothing of the city is in sight: it is streamed for where the doors will open */
        const float *d = cs->lift.dir;
        const VkExtent2D ex = cs->vk->extent;
        /* (no wider than the rider's own view: what more the pool had to hold would come off its reach; the guard band is for turning) */
        const mat4 look = mat4_mul(mat4_perspective_rz(cs->lift.fovY, (float)ex.width / (float)(ex.height ? ex.height : 1), NEAR_PLANE, FAR_PLANE), mat4_view_rot(v3(-d[1], 0.0f, d[0]), v3(0.0f, 1.0f, 0.0f), v3(d[0], 0.0f, d[1])));
        const Frustum there = frustum_from_matrix(look);
        want_chunks(cs, &there, cs->lift.eye, cs->lift.high);
        queued = queue_wanted(cs, frame, cs->lift.eye);
    } else {
        want_chunks(cs, &fr, cam, cs->hasOffice && cs->office.inside);
        queued = queue_wanted(cs, frame, cam);
    }
    evict_entries(cs, frame);
    relax_reach(cs, frame);
    int uploads = upload_ready(cs, cmd, slot, frame, cam);
    uint32_t viewChunks;
    uint32_t ndraw = build_draw_list(cs, slot, &fr, cam, &viewChunks);
    uint32_t nchunk = build_office_record(cs, cmd, slot, &fr, cam, viewChunks);
    nchunk = build_lift_record(cs, cmd, slot, cam, nchunk);
    nchunk = build_far_records(cs, cmd, slot, &fr, cam, nchunk);
    nchunk = build_land_records(cs, slot, cam, nchunk);
    ndraw = build_shelter_draws(cs, slot, cam, ndraw, nchunk);
    build_prepass_draws(cs, slot, ndraw);
    if (cs->rt) update_shadows(cs, cmd, slot, frame, cam);
    update_kit(cs, cmd, slot, frame, cam, viewProj);
    update_stats(cs, slot, queued, viewChunks, uploads);
}

const LandLights *chunks_land_lights(const ChunkSystem *cs) { return &cs->land; }

/* The city's grass for the GPU (grass_gpu.c: prepare_city.comp): of every
 * chunk drawn this frame, its patches within radius of the camera (by their
 * squares' nearest points), a record a patch, its run of triangles split
 * every GRASS_CITY_RUN, each triangle camera-relative in height. Returns the
 * records; *ntri, the triangles. */
uint32_t chunks_city_grass(ChunkSystem *cs, const double cam[3], double radius, GrassCityPatchGPU *pat, uint32_t maxPat,
                           GrassCityTriGPU *tri, uint32_t maxTri, uint32_t *ntri) {
    const double S = GRASS_PATCH_M;
    const int32_t cpx = (int32_t)floor(cam[0] / S), cpz = (int32_t)floor(cam[2] / S);
    uint32_t np = 0, nt = 0;
    for (int i = 0; i < MAX_ENTRIES; ++i) {
        const Entry *e = &cs->entries[i];
        if (e->state != CS_RESIDENT || e->layer != 0 || !e->ngrass || e->drawRecFrame != cs->frame + 1) continue;
        if (chunk_dist(e, cam) > radius) continue;
        for (uint32_t k = 0; k < e->ngrass;) {
            const CityGrassTri *t0 = &e->grass[k];
            uint32_t end = k + 1;
            while (end < e->ngrass && e->grass[end].px == t0->px && e->grass[end].pz == t0->pz) ++end;
            double x0 = t0->px * S - cam[0], z0 = t0->pz * S - cam[2];
            double nx = fmin(fmax(0.0, x0), x0 + S), nz = fmin(fmax(0.0, z0), z0 + S);
            if (nx * nx + nz * nz <= radius * radius) {
                for (uint32_t r = k; r < end; r += GRASS_CITY_RUN) {
                    uint32_t n = end - r < GRASS_CITY_RUN ? end - r : GRASS_CITY_RUN;
                    if (np >= maxPat || nt + n > maxTri) { *ntri = nt; return np; }
                    GrassCityPatchGPU *p = &pat[np++];
                    p->rel[0] = t0->px - cpx; p->rel[1] = t0->pz - cpz;
                    p->first = nt;
                    p->info = n | (uint32_t)e->drawRec << 8;
                    for (uint32_t q = 0; q < n; ++q) {
                        const CityGrassTri *s = &e->grass[r + q];
                        GrassCityTriGPU *o = &tri[nt++];
                        float *v[3] = { o->a, o->b, o->c };
                        for (int c = 0; c < 3; ++c) {
                            v[c][0] = s->v[c][0];
                            v[c][1] = (float)((double)s->v[c][1] - cam[1]);
                            v[c][2] = s->v[c][2];
                            v[c][3] = 0.0f;
                        }
                        o->a[3] = s->maintained;
                    }
                }
            }
            k = end;
        }
    }
    *ntri = nt;
    return np;
}

static const float *g_airScore;
static int cmp_air(const void *a, const void *b) {
    float sa = g_airScore[*(const int *)a], sb = g_airScore[*(const int *)b];
    return sa < sb ? 1 : sa > sb ? -1 : 0;
}

void chunks_sky_lights(ChunkSystem *cs, const double cam[3], SkyGrid *dst) {
    const double P = CHUNK_SIZE;
    SkyGrid *out = &cs->sky;
    const float half = SKY_GRID * SKY_CELL * 0.5f;
    out->origin[0] = out->origin[1] = -half;
    out->cell = SKY_CELL;
    out->count = 0;
    static uint32_t counts[SKY_GRID * SKY_GRID];
    memset(counts, 0, sizeof(counts));

    /* Gather, camera-relative, those whose reach touches the grid. */
    for (int i = 0; i < MAX_ENTRIES && out->count < SKY_MAX_LIGHTS; ++i) {
        const Entry *e = &cs->entries[i];
        if (e->state != CS_RESIDENT || !e->nsky) continue;
        double ox = e->cx * P - cam[0], oz = e->cz * P - cam[2];
        if (fabs(ox + 0.5 * P) > half + P + SKY_RANGE_MAX || fabs(oz + 0.5 * P) > half + P + SKY_RANGE_MAX) continue;
        for (uint32_t k = 0; k < e->nsky && out->count < SKY_MAX_LIGHTS; ++k) {
            SkyLight L = e->sky[k];
            L.pos[0] = (float)(ox + L.pos[0]);
            L.pos[1] = (float)(L.pos[1] - cam[1]);
            L.pos[2] = (float)(oz + L.pos[2]);
            float r = sky_light_range(L.power);
            if (fabsf(L.pos[0]) > half + r || fabsf(L.pos[2]) > half + r) continue;
            out->lights[out->count++] = L;
        }
    }

    /* Bin each light into every cell its reach overlaps: count, prefix-sum, fill. */
    for (int pass = 0; pass < 2; ++pass) {
        if (pass == 1) {
            uint32_t first = 0;
            for (int c = 0; c < SKY_GRID * SKY_GRID; ++c) {
                uint32_t n = counts[c] > 255 ? 255 : counts[c];
                if (first + n > SKY_MAX_INDEX) n = first < SKY_MAX_INDEX ? SKY_MAX_INDEX - first : 0;
                out->cells[c] = first << 8;
                counts[c] = n;
                first += n;
            }
        }
        for (uint32_t li = 0; li < out->count; ++li) {
            const SkyLight *L = &out->lights[li];
            float r = sky_light_range(L->power);
            int x0 = (int)floorf((L->pos[0] - r + half) / SKY_CELL), x1 = (int)floorf((L->pos[0] + r + half) / SKY_CELL);
            int z0 = (int)floorf((L->pos[2] - r + half) / SKY_CELL), z1 = (int)floorf((L->pos[2] + r + half) / SKY_CELL);
            if (x0 < 0) x0 = 0;
            if (z0 < 0) z0 = 0;
            if (x1 > SKY_GRID - 1) x1 = SKY_GRID - 1;
            if (z1 > SKY_GRID - 1) z1 = SKY_GRID - 1;
            for (int z = z0; z <= z1; ++z)
                for (int x = x0; x <= x1; ++x) {
                    int c = z * SKY_GRID + x;
                    if (pass == 0) { counts[c]++; continue; }
                    uint32_t filled = out->cells[c] & 255u;
                    if (filled < counts[c]) {
                        out->index[(out->cells[c] >> 8) + filled] = li;
                        out->cells[c]++;
                    }
                }
        }
    }

    uint32_t nindex = 0;
    for (int c = 0; c < SKY_GRID * SKY_GRID; ++c) nindex += counts[c];
    memcpy(dst, out, offsetof(SkyGrid, index) + nindex * sizeof(uint32_t));
    memcpy(dst->lights, out->lights, out->count * sizeof(SkyLight));

    /* Air lights: those that matter most to the camera's rain mist. */
    int na = 0;
    for (int i = 0; i < MAX_ENTRIES; ++i) {
        const Entry *e = &cs->entries[i];
        if (e->state != CS_RESIDENT || !e->nair) continue;
        double ox = e->cx * P - cam[0], oz = e->cz * P - cam[2];
        if (fabs(ox + 0.5 * P) > AIR_RANGE + P || fabs(oz + 0.5 * P) > AIR_RANGE + P) continue;
        for (uint32_t k = 0; k < e->nair && na < (int)ARRAY_LEN(cs->airCand); ++k) {
            SkyLight L = e->air[k];
            L.pos[0] = (float)(ox + L.pos[0]);
            L.pos[1] = (float)(L.pos[1] - cam[1]);
            L.pos[2] = (float)(oz + L.pos[2]);
            float d2 = L.pos[0] * L.pos[0] + L.pos[1] * L.pos[1] + L.pos[2] * L.pos[2];
            if (d2 > AIR_RANGE * AIR_RANGE) continue;
            cs->airCand[na] = L;
            cs->airScore[na] = L.power / (d2 + 25.0f);
            cs->airOrder[na] = na;
            na++;
        }
    }
    g_airScore = cs->airScore;
    qsort(cs->airOrder, (size_t)na, sizeof(int), cmp_air);
    uint32_t nkeep = na < AIR_MAX_LIGHTS ? (uint32_t)na : AIR_MAX_LIGHTS;
    for (uint32_t k = 0; k < nkeep; ++k) dst->air[k] = cs->airCand[cs->airOrder[k]];
    dst->airCount = nkeep;
}

uint32_t chunks_flames(ChunkSystem *cs, const double cam[3], FlameSet *dst) {
    const double P = CHUNK_SIZE;
    Flame near[FLAME_MAX];
    float d2s[FLAME_MAX];
    uint32_t n = 0;
    for (int i = 0; i < MAX_ENTRIES; ++i) {
        const Entry *e = &cs->entries[i];
        if (e->state != CS_RESIDENT || !e->nflame) continue;
        double ox = e->cx * P - cam[0], oz = e->cz * P - cam[2];
        for (uint32_t k = 0; k < e->nflame; ++k) {
            Flame f = e->flame[k];
            f.pos[0] = (float)(ox + f.pos[0]);
            f.pos[1] = (float)(f.pos[1] - cam[1]);
            f.pos[2] = (float)(oz + f.pos[2]);
            float d2 = f.pos[0] * f.pos[0] + f.pos[1] * f.pos[1] + f.pos[2] * f.pos[2];
            if (d2 > FLAME_RANGE * FLAME_RANGE) continue;
            /* the nearest FLAME_MAX: insertion into a sorted list */
            uint32_t at = n < FLAME_MAX ? n : FLAME_MAX;
            while (at > 0 && d2s[at - 1] > d2) at--;
            if (at >= FLAME_MAX) continue;
            uint32_t last = n < FLAME_MAX ? n : FLAME_MAX - 1;
            for (uint32_t j = last; j > at; --j) { near[j] = near[j - 1]; d2s[j] = d2s[j - 1]; }
            near[at] = f; d2s[at] = d2;
            if (n < FLAME_MAX) n++;
        }
    }
    dst->count = n;
    memcpy(dst->flames, near, n * sizeof(Flame));
    return n;
}

/* Inserts p (at squared distance d2) into the max nearest so far, near[] sorted nearest first. */
static void keep_nearest(Plume *near, float *d2s, uint32_t *n, uint32_t max, const Plume *p, float d2) {
    uint32_t at = *n < max ? *n : max;
    while (at > 0 && d2s[at - 1] > d2) at--;
    if (at >= max) return;
    uint32_t last = *n < max ? *n : max - 1;
    for (uint32_t j = last; j > at; --j) { near[j] = near[j - 1]; d2s[j] = d2s[j - 1]; }
    near[at] = *p; d2s[at] = d2;
    if (*n < max) (*n)++;
}

uint32_t chunks_plumes(ChunkSystem *cs, const double cam[3], PlumeSet *dst) {
    const double P = CHUNK_SIZE;
    /* stacks, vents and stalls kept apart, so the street's many wisps never crowd out a refinery */
    Plume stack[PLUME_STACKS], vent[PLUME_VENTS], stall[PLUME_STALLS];
    float sd2[PLUME_STACKS], vd2[PLUME_VENTS], td2[PLUME_STALLS];
    uint32_t ns = 0, nv = 0, nt = 0;
    for (int i = 0; i < MAX_ENTRIES; ++i) {
        const Entry *e = &cs->entries[i];
        if (e->state != CS_RESIDENT || !e->nplume) continue;
        double ox = e->cx * P - cam[0], oz = e->cz * P - cam[2];
        for (uint32_t k = 0; k < e->nplume; ++k) {
            Plume p = e->plume[k];
            p.pos[0] = (float)(ox + p.pos[0]);
            p.pos[1] = (float)(p.pos[1] - cam[1]);
            p.pos[2] = (float)(oz + p.pos[2]);
            float d2 = p.pos[0] * p.pos[0] + p.pos[1] * p.pos[1] + p.pos[2] * p.pos[2];
            if (p.kind == PLUME_VENT) {
                if (d2 <= VENT_RANGE * VENT_RANGE) keep_nearest(vent, vd2, &nv, PLUME_VENTS, &p, d2);
            } else if (p.kind >= PLUME_STALL) {
                if (d2 <= STALL_RANGE * STALL_RANGE) keep_nearest(stall, td2, &nt, PLUME_STALLS, &p, d2);
            } else if (d2 <= PLUME_RANGE * PLUME_RANGE) keep_nearest(stack, sd2, &ns, PLUME_STACKS, &p, d2);
        }
    }
    /* farthest first, merging the three: the pass blends them back to front */
    uint32_t n = 0, a = ns, b = nv, c = nt;
    while (a || b || c) {
        float da = a ? sd2[a - 1] : -1.0f, db = b ? vd2[b - 1] : -1.0f, dc = c ? td2[c - 1] : -1.0f;
        if (da >= db && da >= dc) dst->plumes[n++] = stack[--a];
        else if (db >= dc) dst->plumes[n++] = vent[--b];
        else dst->plumes[n++] = stall[--c];
    }
    dst->count = n;
    return n;
}

static void draw_list(ChunkSystem *cs, VkCommandBuffer cmd, const Buffer *list, uint32_t start, uint32_t n) {
    if (!n) return;
    VkDeviceSize off = 0;
    vkCmdBindVertexBuffers(cmd, 0, 1, &cs->pool.buf, &off);
    if (cs->vk->mdi) {
        uint32_t maxCount = cs->vk->props.limits.maxDrawIndirectCount;
        for (uint32_t first = 0; first < n; first += maxCount) {
            uint32_t cnt = n - first < maxCount ? n - first : maxCount;
            vkCmdDrawIndirect(cmd, list->buf, (start + first) * sizeof(VkDrawIndirectCommand), cnt,
                              sizeof(VkDrawIndirectCommand));
        }
    } else {
        const VkDrawIndirectCommand *c = (const VkDrawIndirectCommand *)list->mapped + start;
        for (uint32_t i = 0; i < n; ++i)
            vkCmdDraw(cmd, c[i].vertexCount, 1, c[i].firstVertex, c[i].firstInstance);
    }
}
static void draw_range(ChunkSystem *cs, VkCommandBuffer cmd, int slot, uint32_t start, uint32_t n) { draw_list(cs, cmd, &cs->indirect[slot], start, n); }

/* Whether the proxies are to leave a chunk out: it is drawn in full, or nothing of it could be seen. In a lift's car with its doors shut that is all
 * of them: the proxy of the tower itself, a box with a flat roof to each of its sections, would pass through the car as it rose (EI9b1). */
bool chunks_drawn(ChunkSystem *cs, int cx, int cz) {
    if (cs->hasLift && cs->lift.shut) return true;
    int idx = table_find(cs, cx, cz, 0);
    return idx >= 0 && cs->entries[idx].drawn == cs->frame + 1;
}

void chunks_draw(ChunkSystem *cs, VkCommandBuffer cmd, int slot) { draw_range(cs, cmd, slot, 0, cs->plantFirst[slot]); }

void chunks_draw_plants(ChunkSystem *cs, VkCommandBuffer cmd, int slot) {
    draw_range(cs, cmd, slot, cs->plantFirst[slot], cs->drawCount[slot] - cs->plantFirst[slot]);
}

void chunks_draw_prepass(ChunkSystem *cs, VkCommandBuffer cmd, int slot) {
    draw_range(cs, cmd, slot, cs->preFirst[slot], cs->preCount[slot]);
}

void chunks_draw_kit(ChunkSystem *cs, VkCommandBuffer cmd, int slot) { kit_draw(cs->kit, cmd, slot); }
void chunks_draw_kit_glass(ChunkSystem *cs, VkCommandBuffer cmd, int slot) { kit_draw_glass(cs->kit, cmd, slot); }

void chunks_clear_loose_kit(ChunkSystem *cs) { cs->nloose = 0; cs->nlooseInst = 0; }
void chunks_add_loose_kit(ChunkSystem *cs, int cx, int cz, const KitInst *inst, uint32_t n) {
    if (cs->nloose >= CHUNKS_LOOSE_GROUPS) return;
    if (cs->nlooseInst + n > cs->caplooseInst) {
        cs->caplooseInst = (cs->nlooseInst + n) * 2;
        cs->looseInst = (KitInst *)realloc(cs->looseInst, sizeof(KitInst) * cs->caplooseInst);
        if (!cs->looseInst) fatal("out of memory");
    }
    cs->loose[cs->nloose].cx = cx;
    cs->loose[cs->nloose].cz = cz;
    cs->loose[cs->nloose].n = n;
    cs->loose[cs->nloose].first = cs->nlooseInst;
    memcpy(cs->looseInst + cs->nlooseInst, inst, sizeof(KitInst) * n);
    cs->nlooseInst += n;
    cs->nloose++;
}
void chunks_set_office(ChunkSystem *cs, const ChunksOffice *o) {
    cs->hasOffice = o != NULL;
    if (o) cs->office = *o;
}
void chunks_set_far(ChunkSystem *cs, const ChunksFar *v, int n) {
    cs->nfar = n < CHANGE_VIEWS ? n : CHANGE_VIEWS;
    if (cs->nfar) memcpy(cs->far_, v, sizeof(ChunksFar) * (size_t)cs->nfar);
}
void chunks_set_lift(ChunkSystem *cs, const ChunksLift *l) {
    cs->hasLift = l != NULL;
    if (l) cs->lift = *l;
}
const ChunksOffice *chunks_office(const ChunkSystem *cs, int *rec) {
    *rec = cs->officeRec;
    return cs->hasOffice && cs->officeRec >= 0 ? &cs->office : NULL;
}
const ChunksOffice *chunks_office_set(const ChunkSystem *cs) { return cs->hasOffice ? &cs->office : NULL; }
const ChunksLift *chunks_lift_set(const ChunkSystem *cs) { return cs->hasLift ? &cs->lift : NULL; }
int chunks_office_table(const ChunkSystem *cs) {
    return cs->hasOffice && cs->office.nrecs && cs->officeVersion == cs->office.version ? (int)(OFFICE_LIGHT_BASE + cs->officeHalf * OFFICE_LIGHT_RECS) : -1;
}
int chunks_lift_table(const ChunkSystem *cs) {
    return cs->hasLift && cs->lift.nrecs && cs->liftVersion == cs->lift.version ? (int)(LIFT_LIGHT_BASE + (cs->lift.version & 1u) * LIFT_LIGHT_RECS) : -1;
}
KitGpu *chunks_kit(ChunkSystem *cs) { return cs->kit; }

int chunks_outside(ChunkSystem *cs, int slot, const double eye[3], const mat4 *viewProj, float reach) {
    const double P = CHUNK_SIZE;
    const Frustum fr = frustum_from_matrix(*viewProj);
    VkDrawIndirectCommand *cmds = (VkDrawIndirectCommand *)cs->outDraws[slot].mapped;
    ChunkGPU *gpu = (ChunkGPU *)cs->outData[slot].mapped;
    uint32_t ndraw = 0, nrec = 0;
    const int x0 = (int)floor((eye[0] - reach) / P), x1 = (int)floor((eye[0] + reach) / P);
    const int z0 = (int)floor((eye[2] - reach) / P), z1 = (int)floor((eye[2] + reach) / P);
    for (int cz = z0; cz <= z1; ++cz)
        for (int cx = x0; cx <= x1 && nrec < OUTSIDE_RECS; ++cx) {
            const int i = table_find(cs, cx, cz, 0);
            if (i < 0 || cs->entries[i].state != CS_RESIDENT || !cs->entries[i].npages) continue;
            Entry *e = &cs->entries[i];
            if (ndraw + (uint32_t)e->npages > OUTSIDE_DRAWS) continue;
            const float o[3] = { (float)(cx * P - eye[0]), -(float)eye[1], (float)(cz * P - eye[2]) };
            if (!frustum_test_aabb(&fr, v3(o[0] + e->mn[0], o[1] + e->mn[1], o[2] + e->mn[2]), v3(o[0] + e->mx[0], o[1] + e->mx[1], o[2] + e->mx[2]))) continue;
            ChunkGPU g = { { o[0], o[1], o[2], 0.0f }, { cx, cz, e->lightPage >= 0 ? e->lightPage * LIGHT_PAGE_RECS : -1, (int32_t)e->graffiti }, { 0 } };
            gpu[nrec] = g;
            for (int p = 0; p < e->npages; ++p) {
                const uint32_t first = (uint32_t)p * PAGE_VERTS;
                cmds[ndraw++] = (VkDrawIndirectCommand){ e->vcount - first < PAGE_VERTS ? e->vcount - first : PAGE_VERTS, 1, (uint32_t)e->pages[p] * PAGE_VERTS, nrec };
            }
            e->drawnOut = cs->frame + 1;
            nrec++;
        }
    cs->outCount[slot] = ndraw;
    return (int)nrec;
}
bool chunks_outside_drew(ChunkSystem *cs, int cx, int cz) {
    const int i = table_find(cs, cx, cz, 0);
    return i >= 0 && cs->entries[i].drawnOut == cs->frame + 1;
}
void chunks_draw_outside(ChunkSystem *cs, VkCommandBuffer cmd, int slot) { draw_list(cs, cmd, &cs->outDraws[slot], 0, cs->outCount[slot]); }
VkBuffer chunks_outside_buffer(ChunkSystem *cs, int slot, VkDeviceSize *size) { *size = cs->outData[slot].size; return cs->outData[slot].buf; }

void chunks_draw_shelter(ChunkSystem *cs, VkCommandBuffer cmd, int slot) {
    draw_range(cs, cmd, slot, cs->shelterFirst[slot], cs->shelterCount[slot]);
}
