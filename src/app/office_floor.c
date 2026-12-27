#include "office_floor.h"
#include "assets.h"
#include "building.h"
#include "chunks.h"
#include "city_hours.h"
#include "floor_build.h"
#include "floor_probes.h"
#include "hash.h"
#include "lift_shape.h"
#include "noodle_bar.h"
#include "office_finish.h"
#include "pmodel.h"
#include "side_work.h"
#include "thread.h"

/* The office floor being explored: see office_floor.h. */

typedef struct Floor {
    bool        open, lit;        /* a floor is; its lights are worked out */
    CityTower   t;
    int         k;                /* its floor */
    OtPlate     plate;
    OfficeFloor f;
    OfficeBuild b;
    OfficeFinish finish;
    OfficeShell shell;
    OfficeBounds bounds;
    double      ox, oz;           /* the plate's origin in the world, */
    double      slab;             /* its floor's height there, */
    OfficeStand at;               /* and how it stands in the chunk (cx, cz) its kit is local to */
    bool        left;             /* the plate's frame is left-handed there */
    int         cx, cz;
    KitInst    *inst;
    uint32_t    ninst;
    uint32_t   *recs;
    uint32_t    nrecs, version;
    uint32_t    hash;             /* of all three: office_floor_hash */
    float       mn[3], mx[3];
    int         nportal;
    float       portal[OFFICE_PORTALS][4][3];   /* its windows, chunk-local */
    int         state;            /* LIGHTS_*, and how far its own lights are on */
    float       dim, hour;        /* at this hour of this day */
    int         day;
    double      ms;
    bool        hidden;
    uint32_t    leaf[2 * OFFICE_MAX_LIFTS]; /* the lifts' landing leaves among inst, */
    int         nleaf;
    float       open_[OFFICE_MAX_LIFTS];    /* and how far open each lift's stand */
    ProbeBox    probes;       /* EI7a: its light probes, */
    uint8_t     off[PROBES_FLOOR];          /* those in its core among them, */
    float       room[4];      /* and the closed room it is tried in (test_room), on the plate */
} Floor;

/* The floor that is open, if one is, and the one a worker lays out (EI5b), whose the other is until it is taken. */
static Floor g_floor[2], *g = &g_floor[0];
static struct { float hour; int day; } g_clock = { 12.0f, 0 };   /* the city's, as last given */

/* What was asked for (office_floor_ask), and what is being laid out by the way: one floor at a time, however the asking changes. */
static struct {
    bool     asked, ready;    /* a floor is asked for; the open one is it */
    SideJob  job;             /* at work on floor `k` of tower `t` */
    CityTower t;
    int      k;
    CityTower want;           /* the floor asked for */
    int      wantK;
    char     why[200];        /* why there is none, if there can't be */
    float    slow;            /* NEONCITY_OFFICE_SLOW: s its work is held up by, to see the ride wait */
} g_ask;

/* ------------------------------------------------------------- the light --- */

static float hf(uint32_t h, uint32_t k) { return hash_float(hash_combine(h, k)); }

/* cityHours and officeStates (shaders/common.glsl) */
static float hours(bool home, float hour, int day) {
    static const double OW[24] = { HOURS_OFFICE_WEEK }, OE[24] = { HOURS_OFFICE_END }, HW[24] = { HOURS_HOME_WEEK }, HE[24] = { HOURS_HOME_END };
    const double *T = home ? (day >= 5 ? HE : HW) : (day >= 5 ? OE : OW);
    const int a = (int)hour % 24;
    return lerpf((float)T[a], (float)T[(a + 1) % 24], hour - floorf(hour));
}
static void state_cuts(float hour, int day, uint32_t c[3]) {
#define HOURS_V(A, B, C) { (A), (B), (C) }
    static const double W[24][3] = { HOURS_STATES_WEEK(HOURS_V) }, E[24][3] = { HOURS_STATES_END(HOURS_V) };
#undef HOURS_V
    const int a = (int)hour % 24, b = (a + 1) % 24;
    for (int i = 0; i < 3; ++i) {
        const double *A = day >= 5 ? E[a] : W[a], *B = day >= 5 ? E[b] : W[b];
        c[i] = (uint32_t)((A[i] + (B[i] - A[i]) * (double)(hour - floorf(hour))) * 16777216.0);
    }
}

/* The floor's light state and how far its lights are on, as its impostor's (tiledFloorState, impostorLight, shadeFacade): a floor
 * whose lights are off has its screens. */
static void floor_state(Floor *g, float hour, int day) {
    const uint32_t h = hash3i(g->t.seed ^ 0xF100u, g->k, 64, g->t.section), sh = hash_u32(g->t.seed ^ 0x5f3759dfu);
    const float lit = minf((0.16f + 0.42f * hf(sh, 6u)) * hours(hf(sh, 8u) < 0.5f, hour, day), 0.9f);
    float chance = lit * (0.25f + 1.5f * hash_float(h));
    const char *force = getenv("NEONCITY_OFFICE_STATE");   /* as the tiled impostors' (src/render/interiors.c) */
    if (force) { g->state = atoi(force) & 3; chance = 2.0f; }
    else {
        uint32_t c[3];
        state_cuts(hour, day, c);
        g->state = office_state(&g->plate, g->k, c[0], c[1], c[2]);
    }
    g->dim = lerpf(0.75f, 1.25f, hf(h, 34u));
    if (hf(h, 33u) >= chance) { g->state = LIGHTS_SCREENS; g->dim = 0.6f; }
}

/* ------------------------------------------------------------- the floor --- */

/* The parts as the kit draws them: from the floor's frame to its chunk's. */
static void instances(Floor *g) {
    g->inst = (KitInst *)realloc(g->inst, sizeof(KitInst) * (size_t)(g->b.npart + 1));
    if (!g->inst) fatal("out of memory building an office floor");
    g->nleaf = 0;
    for (int i = 0; i < g->b.npart; ++i) {
        const OfficePart *p = &g->b.part[i];
        KitInst *k = &g->inst[i];
        memset(k, 0, sizeof(*k));
        for (int c = 0; c < 4; ++c) {
            k->xf[c] = g->at.xx * p->xf[c] + g->at.zx * p->xf[8 + c];
            k->xf[4 + c] = p->xf[4 + c];
            k->xf[8 + c] = g->at.xz * p->xf[c] + g->at.zz * p->xf[8 + c];
        }
        k->xf[3] += g->at.x; k->xf[7] += g->at.y; k->xf[11] += g->at.z;
        k->module = p->module;
        k->part = p->part;
        k->flags = (uint16_t)(p->lit | p->film << 8 | (p->leaf ? OFFICE_LIT_MOVES : 0));
        k->show = NB_SHOW_ALWAYS;
        k->base = (float)g->slab;
        k->seed = hash_u32(p->id ^ g->t.seed);
        if (p->module == PMK_O_BOX && p->part == OFFICE_PLAIN_CORE) k->seed = hash_u32(g->t.seed);   /* one plaster over all its pieces */
        if (p->leaf && g->nleaf < 2 * OFFICE_MAX_LIFTS) g->leaf[g->nleaf++] = (uint32_t)i;
    }
    g->ninst = (uint32_t)g->b.npart;
}

static size_t floor_bytes(void) {
    return sizeof(KitInst) * (size_t)(g->ninst + 1) + sizeof(OfficePart) * (size_t)g->b.cpart + sizeof(OfficeLight) * (size_t)g->b.clight + sizeof(OfficeSolid) * (size_t)g->b.csolid + 16u * OFFICE_LIGHT_RECS + sizeof(Floor);
}

/* What the open floor is, on the console. */
static void tell(void) {
    char line[400];
    if (office_floor_stats(line, sizeof(line))) printf("%s\n", line);
    printf("office floor: %.0f KB while it is open, its lights' table %.0f KB on the GPU, its models the kit's\n", (double)floor_bytes() / 1024.0, (double)g->nrecs * 16.0 / 1024.0);
    if (!g->plate.round_)   /* the same floor on the baker's path tracer (tools/interior_bake/floor.c floor_still) */
        printf("office floor: interior_bake --floor %08x,%d,%d,%d,%d,%d,%d,%d,%.4f,%d,%d,%d,%d,%d,%.4f,%.4f,%.4f,%.6f,%.6f,%.6f,%.6f,%d\n", g->t.seed, g->t.section, g->plate.a16, g->plate.b16, g->plate.cut16, g->t.core, g->k, g->state,
               g->t.floorH, g->t.win == WIN_RIBBON, g->t.palette, g->t.fine != 0, g->shell.face0, g->t.n, g->ox, g->oz, g->slab, g->at.xx, g->at.xz, g->at.zx, g->at.zz, city_tower_hall(&g->t, g->k));
}

/* The lifts' leaves where they stand. */
static void place_leaves(void) {
    for (int i = 0; i < g->nleaf; ++i) {
        const OfficePart *p = &g->b.part[g->leaf[i]];
        const int l = (p->leaf - 1) >> 1;
        const OfficeLift *L = &g->b.lift[l];
        const float s = ((p->leaf - 1) & 1 ? 1.0f : -1.0f) * LIFT_TRAVEL * g->open_[l], x = p->xf[3] + L->ux * s, z = p->xf[11] + L->uz * s;
        g->inst[g->leaf[i]].xf[3] = g->at.x + g->at.xx * x + g->at.zx * z;
        g->inst[g->leaf[i]].xf[11] = g->at.z + g->at.xz * x + g->at.zz * z;
    }
}

static uint32_t hash_words(uint32_t h, const void *p, size_t n) {
    for (size_t k = 0; k + 4 <= n; k += 4) { uint32_t w; memcpy(&w, (const char *)p + k, 4); h = hash_combine(h, w); }
    return h;
}

/* EI7a: NEONCITY_OFFICE_ROOM puts a closed room on every floor explored, to see its light: 1 unlit, 2 lit, in a place found for it, or
 * after that and a colon x0,z0,x1,z1 of its inside, metres on the plate. */
static void test_room(Floor *g) {
    memset(g->room, 0, sizeof(g->room));
    const char *e = getenv("NEONCITY_OFFICE_ROOM");
    if (!e || atoi(e) < 1) return;
    float r[4] = { 0 };
    const char *at = strchr(e, ':');
    if (at && sscanf(at + 1, "%f,%f,%f,%f", &r[0], &r[1], &r[2], &r[3]) != 4) { fprintf(stderr, "NEONCITY_OFFICE_ROOM: 1 or 2, then :x0,z0,x1,z1 if anything\n"); return; }
    if (!office_test_room(&g->f, &g->b, atoi(e) == 2, r)) { fprintf(stderr, "NEONCITY_OFFICE_ROOM: no place for it on this floor\n"); return; }
    memcpy(g->room, r, sizeof(r));
    const float x = 0.5f * (r[0] + r[2]), z = 0.5f * (r[1] + r[3]);
    printf("office floor: a closed room, %s, %.2f,%.2f to %.2f,%.2f on the plate, its middle at (%.2f, %.2f, %.2f)\n", atoi(e) == 2 ? "lit" : "unlit", r[0], r[1], r[2], r[3],
           g->ox + (double)(g->at.xx * x + g->at.zx * z), g->slab, g->oz + (double)(g->at.xz * x + g->at.zz * z));
}

static void build(Floor *g, int state) {
    const double t0 = glfwGetTime();
    office_floor(&g->plate, g->k, state, &g->f);
    const uint32_t hash = hash3i(g->t.seed ^ 0xF100u, g->k, 64, g->t.section);   /* the floor's: as tiledFloorHash (shaders/city/impostor_pick.glsl) */
    g->finish = (OfficeFinish){ FINISH_TILES(hash), FINISH_CARPET(hash) };
    office_build(&g->f, g->t.floorH, g->left, g->finish, &g->shell, &g->bounds, &g->b);
    test_room(g);
    instances(g);
    if (!probe_floor(&g->f, g->b.top, &g->probes.grid, g->off)) { fprintf(stderr, "office floor: too large for its light probes\n"); g->probes.grid.count = 0; }
    g->probes.off = g->off;
    g->probes.at[0] = g->at.x; g->probes.at[1] = g->at.y; g->probes.at[2] = g->at.z;
    g->probes.ax[0] = g->at.xx; g->probes.ax[1] = g->at.xz; g->probes.ax[2] = g->at.zx; g->probes.ax[3] = g->at.zz;
    if (!g->recs) g->recs = (uint32_t *)malloc(sizeof(uint32_t) * 4 * OFFICE_LIGHT_RECS);
    if (!g->recs) fatal("out of memory lighting an office floor");
    g->nrecs = office_light_table(&g->f, &g->b, &g->at, g->dim, hash, g->shell.tint, g->recs, OFFICE_LIGHT_RECS);
    if (!g->nrecs) fprintf(stderr, "office floor: its lights overrun their table\n");
    g->hash = hash_words(hash_words(hash_words((uint32_t)g->ninst, g->inst, sizeof(KitInst) * g->ninst), g->b.solid, sizeof(OfficeSolid) * (size_t)g->b.nsolid), g->recs, 16u * (size_t)g->nrecs);
    g->ms = (glfwGetTime() - t0) * 1000.0;
}

/* Its lights' table is another than any before it, for what keeps a copy (chunks.c, office_gpu.c). */
static void new_version(void) { static uint32_t last; g->version = ++last; }

/* Where floor k of a tower stands. False, with the reason, if it has none to walk on. Nothing is built yet. */
static bool stand(Floor *g, const CityTower *t, int k, char *why, size_t whySize) {
    char roots[2][1024], assets[1100];
    bool tiles = false;
    for (int i = 0, n = asset_roots(roots); i < n && !tiles; ++i) {
        snprintf(assets, sizeof(assets), "%s", roots[i]);
        tiles = floor_tiles_load(assets);
    }
    if (!tiles) { snprintf(why, whySize, "the floors' catalogue doesn't load"); return false; }
    if (!office_bounds_read(&g->bounds, model_get)) { snprintf(why, whySize, "the office furniture's models aren't loaded"); return false; }
    OfficePlace place;
    g->plate = office_plate(t->seed, t->section, t->x, t->z, t->n, t->core, city_tower_hall(t, k), &place);
    if (g->plate.cls < 0) { snprintf(why, whySize, "tower %08x/%d's plate has no tiles", t->seed, t->section); return false; }
    g->t = *t;
    g->k = k;
    g->shell = office_shell(t->seed, t->section, t->win == WIN_RIBBON, t->palette, t->fine != 0, k, place.face0, t->n);
    g->at.xx = t->c * place.ex - t->s * place.ez; g->at.xz = t->s * place.ex + t->c * place.ez;
    g->at.zx = t->c * place.nx - t->s * place.nz; g->at.zz = t->s * place.nx + t->c * place.nz;
    g->ox = t->ox + (double)t->c * place.ox - (double)t->s * place.oz;
    g->oz = t->oz + (double)t->s * place.ox + (double)t->c * place.oz;
    g->left = g->at.xx * g->at.zz - g->at.xz * g->at.zx < 0.0f;
    g->slab = (double)city_tower_floor_y(t, k);
    g->cx = (int)floor(t->ox / CHUNK_SIZE); g->cz = (int)floor(t->oz / CHUNK_SIZE);
    g->at.x = (float)(g->ox - g->cx * (double)CHUNK_SIZE); g->at.y = (float)g->slab; g->at.z = (float)(g->oz - g->cz * (double)CHUNK_SIZE);
    g->lit = g->hidden = false;
    memset(g->open_, 0, sizeof(g->open_));
    return true;
}

/* Lays it all out: parts, lights, solids, its box and its windows. Any thread's, one at a time (floor_build.c). */
static void lay(Floor *g, int state) {
    build(g, state);
    for (int i = 0; i < 4; ++i) {
        const float px = i & 1 ? g->f.a : 0.0f, pz = i & 2 ? g->f.b : 0.0f, wx = g->at.x + g->at.xx * px + g->at.zx * pz, wz = g->at.z + g->at.xz * px + g->at.zz * pz;
        g->mn[0] = i ? minf(g->mn[0], wx) : wx; g->mx[0] = i ? maxf(g->mx[0], wx) : wx;
        g->mn[2] = i ? minf(g->mn[2], wz) : wz; g->mx[2] = i ? maxf(g->mx[2], wz) : wz;
    }
    g->mn[1] = (float)g->slab - 0.3f; g->mx[1] = (float)g->slab + g->b.ceil + 0.3f;
    g->nportal = office_portals(&g->f, &g->shell, &g->b, g->portal);
    for (int i = 0; i < g->nportal; ++i)
        for (int c = 0; c < 4; ++c) {
            float *p = g->portal[i][c];
            const float px = p[0], pz = p[2];
            p[0] = g->at.x + g->at.xx * px + g->at.zx * pz; p[1] += g->at.y; p[2] = g->at.z + g->at.xz * px + g->at.zz * pz;
        }
}

/* Nothing of a floor is kept once it is left: the same one is laid out again from its tower's plan. */
static void release(Floor *g) {
    office_build_free(&g->b);
    free(g->inst); free(g->recs);
    memset(g, 0, sizeof(*g));
}

static Floor *other(void) { return g == &g_floor[0] ? &g_floor[1] : &g_floor[0]; }

bool office_floor_open(const CityTower *t, int k, char *why, size_t whySize) {
    office_floor_close();
    if (g_ask.job.busy) { side_wait(&g_ask.job); release(other()); }
    if (!stand(g, t, k, why, whySize)) return false;
    lay(g, LIGHTS_SCREENS);   /* its solids, whatever the hour; its lights when it is first drawn (office_floor_frame) */
    new_version();
    g->open = true;
    return true;
}

void office_floor_close(void) { g_ask.asked = g_ask.ready = false; release(g); }

/* ---------------------------------------------------- laid out by the way --- */

static void ask_worker(void *arg) {
    Floor *f = (Floor *)arg;
    if (g_ask.slow > 0.0f) for (const double t0 = glfwGetTime(); glfwGetTime() - t0 < (double)g_ask.slow;) thread_sleep(5);
    floor_state(f, f->hour, f->day);
    lay(f, f->state);
    f->lit = true;
}

static bool same_floor(const CityTower *a, int ka, const CityTower *b, int kb) { return ka == kb && a->seed == b->seed && a->section == b->section && a->ox == b->ox && a->oz == b->oz; }

/* The floor laid out taken if it is done and is the one asked for; the one asked for begun if none is being. */
static void ask_step(void) {
    if (g_ask.job.busy) {
        if (!side_finished(&g_ask.job)) return;
        if (g_ask.asked && !g_ask.ready && same_floor(&g_ask.t, g_ask.k, &g_ask.want, g_ask.wantK)) {
            release(g);
            g = other();
            new_version();
            g->hidden = g->open = g_ask.ready = true;
            tell();
        } else release(other());
    }
    if (!g_ask.asked || g_ask.ready || g_ask.why[0]) return;
    Floor *f = other();
    if (!stand(f, &g_ask.want, g_ask.wantK, g_ask.why, sizeof(g_ask.why))) { release(f); return; }
    f->hour = g_clock.hour; f->day = g_clock.day;
    g_ask.t = g_ask.want; g_ask.k = g_ask.wantK;
    side_start(&g_ask.job, ask_worker, f);
}

void office_floor_ask(const CityTower *t, int k) {
    const char *slow = getenv("NEONCITY_OFFICE_SLOW");
    if (!g_ask.job.busy) g_ask.slow = slow ? (float)atof(slow) : 0.0f;
    office_floor_close();
    g_ask.asked = true;
    g_ask.want = *t; g_ask.wantK = k;
    g_ask.why[0] = 0;
    ask_step();
}

int office_floor_asked(const char **why) {
    ask_step();
    if (why) *why = g_ask.why;
    return g_ask.ready ? OF_READY : g_ask.asked && g_ask.why[0] ? OF_NONE : OF_COMING;
}

uint32_t office_floor_hash(void) { return g->open ? g->hash : 0u; }

int office_floor_open_now(void) { return g->open ? g->k : -1; }
void office_floor_hide(bool hide) { g->hidden = hide; }

int office_floor_lifts(FloorLift out[4]) {
    if (!g->open) return 0;
    for (int i = 0; i < g->b.nlift; ++i) {
        const OfficeLift *l = &g->b.lift[i];
        out[i] = (FloorLift){ g->ox + (double)(g->at.xx * l->x + g->at.zx * l->z), g->oz + (double)(g->at.xz * l->x + g->at.zz * l->z),
                              { g->at.xx * l->vx + g->at.zx * l->vz, g->at.xz * l->vx + g->at.zz * l->vz },
                              { g->at.xx * l->ux + g->at.zx * l->uz, g->at.xz * l->ux + g->at.zz * l->uz }, l->open };
    }
    return g->b.nlift;
}
void office_floor_leaves(int i, float open) { if (i >= 0 && i < OFFICE_MAX_LIFTS) g->open_[i] = open; }

/* ------------------------------------------------------------- walking --- */

static void to_plate(double x, double z, float *px, float *pz) {
    const float dx = (float)(x - g->ox), dz = (float)(z - g->oz);
    *px = dx * g->at.xx + dz * g->at.xz;
    *pz = dx * g->at.zx + dz * g->at.zz;
}

bool office_floor_at(double x, double z, double feet, double r, float *y) {
    if (!g->open || feet < g->slab - 1.0 || feet > g->slab + g->b.ceil) return false;
    float px, pz;
    to_plate(x, z, &px, &pz);
    if (px < -r || pz < -r || px > g->f.a + r || pz > g->f.b + r) return false;
    if (g->f.cut > 0.0f && minf(px, g->f.a - px) + minf(pz, g->f.b - pz) < g->f.cut - r * 1.41421356f) return false;
    if (y) *y = (float)g->slab;
    return true;
}

void office_floor_collide(double *x, double *z, float r) {
    float px, pz;
    to_plate(*x, *z, &px, &pz);
    const float wx = px, wz = pz;
    office_push(&g->f, &g->b, r, &px, &pz);
    *x += (double)(g->at.xx * (px - wx) + g->at.zx * (pz - wz));
    *z += (double)(g->at.xz * (px - wx) + g->at.zz * (pz - wz));
}

bool office_floor_stand(int corner, double feet[3], float *yaw, float *pitch) {
    if (!g->open) return false;
    if (corner >= 0) {
        double cam[5];
        if (!city_tower_view(&g->t, g->k, corner, -1, 0.0f, cam)) return false;
        feet[0] = cam[0]; feet[1] = g->slab; feet[2] = cam[1];
        *yaw = (float)(cam[2] * PI_F / 180.0); *pitch = (float)(cam[3] * PI_F / 180.0);
        return true;
    }
    /* out of the lifts, towards the glass they face */
    static const float IN[4][2] = { { 0, 1 }, { -1, 0 }, { 0, -1 }, { 1, 0 } };   /* the plate's faces' ways in */
    const float ix = IN[g->plate.hall & 3][0], iz = IN[g->plate.hall & 3][1], px = g->f.hallX, pz = g->f.hallZ;
    feet[0] = g->ox + (double)(g->at.xx * px + g->at.zx * pz); feet[1] = g->slab; feet[2] = g->oz + (double)(g->at.xz * px + g->at.zz * pz);
    const float dx = -(g->at.xx * ix + g->at.zx * iz), dz = -(g->at.xz * ix + g->at.zz * iz);
    *yaw = atan2f(dx, -dz); *pitch = 0.0f;
    return true;
}

/* -------------------------------------------------------------- the frame --- */

static bool open_view(void) {
    static int on = -1;
    if (on < 0) { const char *e = getenv("NEONCITY_OFFICE_OPEN"); on = e && atoi(e) != 0; }
    return on != 0;
}

void office_floor_frame(ChunkSystem *cs, const double eye[3], float hour, int weekday) {
    g_clock.hour = hour; g_clock.day = weekday;
    if (g->open && !g->lit) {
        g->lit = true;
        g->hour = hour; g->day = weekday;
        floor_state(g, hour, weekday);
        build(g, g->state);
        new_version();
        tell();
    }
    const bool inside = g->open && office_floor_at(eye[0], eye[2], eye[1] - 0.1, 0.3, NULL);
    if (!g->open || (!g->hidden && !open_view() && !inside)) { chunks_set_office(cs, NULL); return; }
    place_leaves();
    ChunksOffice o = { g->cx, g->cz, g->inst, g->ninst, g->recs, g->nrecs, g->version, { g->mn[0], g->mn[1], g->mn[2] }, { g->mx[0], g->mx[1], g->mx[2] },
                       !g->hidden && inside && office_floor_at(eye[0], eye[2], eye[1] - 0.1, -0.05, NULL), g->hidden, g->nportal, { { { 0 } } }, g->t.seed,
                       g->probes.grid.count ? &g->probes : NULL, hash_words(0u, g->open_, sizeof(g->open_)), hash3i(g->t.seed ^ 0xF100u, g->k, 64, g->t.section), { g->room[0], g->room[1], g->room[2], g->room[3] } };
    _Static_assert(sizeof(o.portal) == sizeof(g->portal), "ChunksOffice's portals are OFFICE_PORTALS");
    memcpy(o.portal, g->portal, sizeof(o.portal));
    chunks_set_office(cs, &o);
}

void office_floor_band(uint32_t out[4]) {
    const bool on = g->open && open_view();
    out[0] = on ? g->t.seed : 0u; out[1] = on ? (uint32_t)g->t.section : 0u; out[2] = on ? (uint32_t)g->k : 0u; out[3] = on;
}

bool office_floor_stats(char *buf, size_t n) {
    if (!g->open) return false;
    int use = 0, mirrored = 0, print = 0, lit = 0;
    for (int i = 0; i < g->b.npart; ++i) {
        const OfficePart *p = &g->b.part[i];
        const float det = p->xf[0] * p->xf[10] - p->xf[2] * p->xf[8];
        use += p->use == OU_USE;
        mirrored += (det < 0.0f) != g->left;
        print += p->laid == OK_PRINT;
        lit += p->lit;
    }
    snprintf(buf, n, "office floor: %08x/%d floor %d, %.1f x %.1f m, its slab at %.2f m, %.2f to the ceiling; %d tiles, %d desks, lights %s x%.2f at %.1f h; "
             "%d parts (%d to use, %d static; %d mirrored, %d with print), %d lit, %d lights in %u records, %d solids; built in %.1f ms",
             g->t.seed, g->t.section, g->k, g->f.a, g->f.b, g->slab, g->b.ceil, g->f.ntile, office_desks(&g->f), LIGHT_STATE_NAMES[g->state], g->dim, g->hour, g->b.npart, use, g->b.npart - use, mirrored,
             print, lit, g->b.nlight, g->nrecs, g->b.nsolid, g->ms);
    return true;
}
