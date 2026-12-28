#include "office_floor.h"
#include "assets.h"
#include "building.h"
#include "change_floor.h"
#include "chunks.h"
#include "city_hours.h"
#include "floor_build.h"
#include "floor_probes.h"
#include "gates.h"
#include "hash.h"
#include "lift_shape.h"
#include "noodle_bar.h"
#include "office_finish.h"
#include "pmodel.h"
#include "side_work.h"
#include "terrain.h"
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
    bool        change;       /* EI9c: it is where the tower's lifts are changed, k the lower of its two floors: not of tiles, but `c`, */
    char        bad[120];     /* and why that can't be planned, if it can't */
    ChangeFloor c;
    uint32_t    hung[64];     /* the pieces of its doors that open among inst, */
    int         nhung;
    float       door[OFFICE_MAX_DOORS], to[OFFICE_MAX_DOORS];   /* and how far each stands open (0..1, before easing: gates.h), and is going to */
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
    if (g->change) { g->state = LIGHTS_AFTER_HOURS; g->dim = 1.0f; return; }   /* there are people changing lifts at any hour */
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
    g->nleaf = g->nhung = 0;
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
        if ((p->module == PMK_O_BOX || p->module == PMK_O_WEDGE) && (p->part == OFFICE_PLAIN_STONE || p->part == OFFICE_PLAIN_CLAD)) { k->seed = g->t.seed; k->grime = (int8_t)p->mark; }   /* its lobby's */
        if (p->module == PMK_O_SIGN) k->flags |= (uint16_t)(p->mark << OFFICE_SIGN_BIT);
        if (p->leaf & OFFICE_HUNG) { if (g->nhung < (int)(sizeof(g->hung) / sizeof(g->hung[0]))) g->hung[g->nhung++] = (uint32_t)i; }
        else if (p->leaf && g->nleaf < 2 * OFFICE_MAX_LIFTS) g->leaf[g->nleaf++] = (uint32_t)i;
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
    if (!g->plate.round_ && !g->change)   /* the same floor on the baker's path tracer (tools/interior_bake/floor.c floor_still) */
        printf("office floor: interior_bake --floor %08x,%d,%d,%d,%d,%d,%d,%d,%.4f,%d,%d,%d,%d,%d,%.4f,%.4f,%.4f,%.6f,%.6f,%.6f,%.6f,%d\n", g->t.seed, g->t.section, g->plate.a16, g->plate.b16, g->plate.cut16, city_tower_core(&g->t, g->k), g->k, g->state,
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

/* and the doors that open, turned about their hinges. */
static void place_doors(void) {
    for (int i = 0; i < g->nhung; ++i) {
        const OfficePart *p = &g->b.part[g->hung[i]];
        const int d = p->leaf & ~OFFICE_HUNG;
        const OfficeHinge *H = &g->b.door[d];
        const float turn = H->turn * gate_eased(g->door[d]);
        float m[12], *xf = g->inst[g->hung[i]].xf;
        for (int c = 0; c < 4; ++c) {
            const float x = p->xf[c] - (c == 3 ? H->x : 0.0f), z = p->xf[8 + c] - (c == 3 ? H->z : 0.0f);
            gate_turn(turn, x, z, &m[c], &m[8 + c]);
            if (c == 3) { m[3] += H->x; m[11] += H->z; }
            xf[c] = g->at.xx * m[c] + g->at.zx * m[8 + c];
            xf[8 + c] = g->at.xz * m[c] + g->at.zz * m[8 + c];
        }
        xf[3] += g->at.x; xf[11] += g->at.z;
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
    if (g->change && !change_floor_plan(&g->t.site, g->t.bay, &g->c, g->bad, (int)sizeof(g->bad))) return;
    if (!g->change) office_floor(&g->plate, g->k, state, &g->f);
    const uint32_t hash = hash3i(g->t.seed ^ 0xF100u, g->k, 64, g->t.section);   /* the floor's: as tiledFloorHash (shaders/city/impostor_pick.glsl) */
    g->finish = (OfficeFinish){ FINISH_TILES(hash), FINISH_CARPET(hash) };
    if (g->change) change_build(&g->c, &g->plate, g->t.floorH, g->left, &g->shell, &g->bounds, &g->f, &g->b);
    else office_build(&g->f, g->t.floorH, g->left, g->finish, &g->shell, &g->bounds, &g->b);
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
    g->change = city_tower_changes_at(t, k) != 0;
    if (g->change) k = t->change;
    g->plate = office_plate(t->seed, t->section, t->x, t->z, t->n, city_tower_core(t, k), city_tower_hall(t, k), &place);
    if (g->plate.cls < 0 && !g->change) { snprintf(why, whySize, "tower %08x/%d's plate has no tiles", t->seed, t->section); return false; }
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
    memset(g->door, 0, sizeof(g->door)); memset(g->to, 0, sizeof(g->to));
    return true;
}

/* Lays it all out: parts, lights, solids, its box and its windows. Any thread's, one at a time (floor_build.c). */
static void lay(Floor *g, int state) {
    build(g, state);
    if (g->bad[0]) return;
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

static void views_settle(void);
static Floor *other(void) { return g == &g_floor[0] ? &g_floor[1] : &g_floor[0]; }

bool office_floor_open(const CityTower *t, int k, char *why, size_t whySize) {
    office_floor_close();
    if (g_ask.job.busy) { side_wait(&g_ask.job); release(other()); }
    views_settle();
    if (!stand(g, t, k, why, whySize)) return false;
    lay(g, LIGHTS_SCREENS);   /* its solids, whatever the hour; its lights when it is first drawn (office_floor_frame) */
    if (g->bad[0]) { snprintf(why, whySize, "%s", g->bad); release(g); return false; }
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
        const bool wanted = g_ask.asked && !g_ask.ready && same_floor(&g_ask.t, g_ask.k, &g_ask.want, g_ask.wantK);
        if (wanted && other()->bad[0]) snprintf(g_ask.why, sizeof(g_ask.why), "%s", other()->bad);
        if (wanted && !other()->bad[0]) {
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

_Static_assert(FLOOR_LIFTS == OFFICE_MAX_LIFTS, "office_floor_lifts may give all a floor has");
bool office_floor_change(void) { return g->open && g->change; }

int office_floor_lifts(FloorLift out[FLOOR_LIFTS]) {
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

/* How near door d's leaf, open by `open`, comes to (x, z) on the plate, and where. */
static float door_near(int d, float open, float x, float z, float q[2]) {
    const OfficeHinge *H = &g->b.door[d];
    float ax, az;
    gate_turn(H->turn * gate_eased(open), H->ax, H->az, &ax, &az);
    const float t = clampf((x - H->x) * ax + (z - H->z) * az, 0.0f, H->len);
    q[0] = H->x + ax * t; q[1] = H->z + az * t;
    return hypotf(x - q[0], z - q[1]);
}

bool office_floor_doors(const double feet[3], float fx, float fz, bool use, float dt) {
    if (!g->open || !g->b.ndoor || g->hidden || !office_floor_at(feet[0], feet[2], feet[1], 0.5, NULL)) return false;
    float x, z, q[2], q2[2];
    to_plate(feet[0], feet[2], &x, &z);
    const float dx = fx * g->at.xx + fz * g->at.xz, dz = fx * g->at.zx + fz * g->at.zz, len = maxf(hypotf(dx, dz), 1e-4f), r = 0.3f + GATE_LEAF_HALF;
    int best = -1;
    float least = 1e9f;
    for (int d = 0; d < g->b.ndoor; ++d) {
        const float s = door_near(d, g->door[d], x, z, q), facing = s > 1e-4f ? (dx * (q[0] - x) + dz * (q[1] - z)) / (len * s) : 1.0f;
        if (use && s < GATE_REACH && (facing > 0.3f || s < 0.7f) && s * (2.0f - facing) < least) { least = s * (2.0f - facing); best = d; }
        if (g->door[d] == g->to[d]) continue;
        const float next = g->door[d] + clampf(g->to[d] - g->door[d], -dt / GATE_OPEN_TIME, dt / GATE_OPEN_TIME), near = door_near(d, next, x, z, q2);
        if (near >= r || near >= s) g->door[d] = next;   /* else it would strike whoever is in its way */
    }
    if (best >= 0) g->to[best] = g->to[best] > 0.5f ? 0.0f : 1.0f;
    return best >= 0;
}

void office_floor_collide(double *x, double *z, float r) {
    float px, pz;
    to_plate(*x, *z, &px, &pz);
    const float wx = px, wz = pz;
    office_push(&g->f, &g->b, r, &px, &pz);
    for (int d = 0; d < g->b.ndoor; ++d) {   /* its doors where they stand */
        float q[2];
        const float s = door_near(d, g->door[d], px, pz, q), half = r + GATE_LEAF_HALF;
        if (s < half && s > 1e-5f) { px = q[0] + (px - q[0]) * half / s; pz = q[1] + (pz - q[1]) * half / s; }
    }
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
    float ix = IN[g->plate.hall & 3][0], iz = IN[g->plate.hall & 3][1];
    for (int h = 0; h < g->c.site.nhall && g->change; ++h) if (g->c.site.hall[h].arrives) { ix = -g->c.site.hall[h].nx; iz = -g->c.site.hall[h].nz; }
    const float px = g->f.hallX, pz = g->f.hallZ;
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
        views_settle();
        build(g, g->state);
        new_version();
        tell();
    }
    const bool inside = g->open && office_floor_at(eye[0], eye[2], eye[1] - 0.1, 0.3, NULL);
    if (!g->open || (!g->hidden && !open_view() && !inside)) { chunks_set_office(cs, NULL); return; }
    place_leaves();
    place_doors();
    ChunksOffice o = { g->cx, g->cz, g->inst, g->ninst, g->recs, g->nrecs, g->version, { g->mn[0], g->mn[1], g->mn[2] }, { g->mx[0], g->mx[1], g->mx[2] },
                       !g->hidden && inside && office_floor_at(eye[0], eye[2], eye[1] - 0.1, -0.05, NULL), g->hidden, g->nportal, { { { 0 } } }, g->t.seed,
                       g->probes.grid.count ? &g->probes : NULL, hash_words(hash_words(0u, g->open_, sizeof(g->open_)), g->door, sizeof(g->door)), hash3i(g->t.seed ^ 0xF100u, g->k, 64, g->t.section), { g->room[0], g->room[1], g->room[2], g->room[3] } };
    _Static_assert(sizeof(o.portal) == sizeof(g->portal), "ChunksOffice's portals are OFFICE_PORTALS");
    memcpy(o.portal, g->portal, sizeof(o.portal));
    chunks_set_office(cs, &o);
}

void office_floor_band(uint32_t out[4]) {
    const bool on = g->open && open_view();
    out[0] = on ? g->t.seed : 0u; out[1] = on ? (uint32_t)g->t.section : 0u; out[2] = on ? (uint32_t)g->k | (g->change ? CHANGE_STOREYS - 1u : 0u) << 16 : 0u; out[3] = on;
}

/* ------------------------------------------- the change floors, from outside --- */

/* EI9d. Everything here is the main thread's but what `job` works on: chunks looked through for towers with a change floor (found), or one of them laid
 * out (floor), nearest first. A view keeps the floor's parts and lights, its glass and blinds left out: the facade is its windows. */
#define VIEW_TOWERS 256
#define VIEW_CHUNKS 512
#define VIEW_SCAN   4      /* chunks a job */
typedef struct ChangeView { bool on; ChunksFar f; KitInst *inst; uint32_t *recs; uint32_t seed; int section; double x, z; } ChangeView;
static struct {
    const struct TerrainFrame *frame;
    CityTower *tower;                       /* those found, [VIEW_TOWERS] */
    int        ntower;
    bool       bad[VIEW_TOWERS];            /* one that can't be laid out */
    struct { int cx, cz; } seen[VIEW_CHUNKS], look[VIEW_SCAN];
    int        nseen, nlook;                /* chunks looked through; those being */
    CityTower *found;                       /* [VIEW_SCAN * 16] */
    int        nfound;
    ChangeView view[CHANGE_VIEWS];
    uint64_t   tick, left[CHANGE_VIEWS];    /* the frame each slot was last drawn in */
    SideJob    job;
    bool       laying;                      /* it lays a floor out, for view `to` */
    int        to, of;
    Floor      floor;
    double     ms, most;                    /* the main thread's own work, the worst frame's */
    int        told, cap;                   /* cap: how many at once (NEONCITY_CHANGE_VIEWS, to compare) */
} g_v;

static double view_off(double x, double z, const double eye[3]) { return hypot(x - eye[0], z - eye[2]); }
static void view_worker(void *arg) {
    (void)arg;
    terrain_frame_bind(g_v.frame);
    if (g_v.laying) { floor_state(&g_v.floor, 12.0f, 0); lay(&g_v.floor, g_v.floor.state); return; }
    g_v.nfound = 0;
    for (int i = 0; i < g_v.nlook; ++i) g_v.nfound += city_change_towers(g_v.look[i].cx, g_v.look[i].cz, g_v.found + g_v.nfound, 16);
}
static void view_drop(int i) {
    free(g_v.view[i].inst); free(g_v.view[i].recs);
    memset(&g_v.view[i], 0, sizeof(g_v.view[i]));
}
/* What the job did, taken. */
static void view_take(void) {
    if (!g_v.laying) {
        for (int i = 0; i < g_v.nfound && g_v.ntower < VIEW_TOWERS; ++i) { g_v.bad[g_v.ntower] = false; g_v.tower[g_v.ntower++] = g_v.found[i]; }
        for (int i = 0; i < g_v.nlook && g_v.nseen < VIEW_CHUNKS; ++i) { g_v.seen[g_v.nseen].cx = g_v.look[i].cx; g_v.seen[g_v.nseen++].cz = g_v.look[i].cz; }
        return;
    }
    Floor *f = &g_v.floor;
    ChangeView *w = &g_v.view[g_v.to];
    if (f->bad[0] || !f->nrecs || f->nrecs > CHANGE_LIGHT_RECS) {
        fprintf(stderr, "change floor of %08x/%d not drawn from outside: %s\n", f->t.seed, f->t.section, f->bad[0] ? f->bad : "its lights overrun their table");
        g_v.bad[g_v.of] = true;
    } else {
        w->inst = (KitInst *)malloc(sizeof(KitInst) * (size_t)(f->ninst + 1));
        w->recs = (uint32_t *)malloc(16u * (size_t)f->nrecs);
        if (!w->inst || !w->recs) fatal("out of memory for the floors seen from outside");
        uint32_t n = 0;
        for (uint32_t i = 0; i < f->ninst; ++i) if (f->inst[i].module != PMK_O_PANE) w->inst[n++] = f->inst[i];
        memcpy(w->recs, f->recs, 16u * (size_t)f->nrecs);
        static uint32_t version;
        w->f = (ChunksFar){ f->cx, f->cz, g_v.to, w->inst, n, w->recs, f->nrecs, ++version, { f->mn[0], f->mn[1], f->mn[2] }, { f->mx[0], f->mx[1], f->mx[2] } };
        w->seed = f->t.seed; w->section = f->t.section; w->x = f->t.ox; w->z = f->t.oz;
        w->on = true;
    }
    release(f);
}
/* Nothing of it at work (floor_build.c is one thread's at a time): when a floor is laid out on the main thread, at start-up. */
static void views_settle(void) { if (g_v.job.busy) { side_wait(&g_v.job); view_take(); } }

static bool view_has(const CityTower *t) {
    for (int i = 0; i < CHANGE_VIEWS; ++i) if (g_v.view[i].on && g_v.view[i].seed == t->seed && g_v.view[i].section == t->section && g_v.view[i].x == t->ox && g_v.view[i].z == t->oz) return true;
    return false;
}

/* The next job: the nearest floor not laid out, or the nearest chunks not looked through, whichever is nearer. */
static void view_next(const double eye[3]) {
    const double R = CHANGE_VIEW_M + 60.0;
    const int cx = (int)floor(eye[0] / CHUNK_SIZE), cz = (int)floor(eye[2] / CHUNK_SIZE), n = (int)ceil(R / CHUNK_SIZE);
    int best = -1, k = 0;
    double least = R, off[VIEW_SCAN];
    for (int i = 0; i < g_v.ntower; ++i) {
        const double d = view_off(g_v.tower[i].ox, g_v.tower[i].oz, eye);
        if (d < least && !g_v.bad[i] && !view_has(&g_v.tower[i])) { least = d; best = i; }
    }
    /* what is far off is forgotten, to be found again */
    for (int i = 0; i < g_v.nseen;) {
        if (abs(g_v.seen[i].cx - cx) > n + 2 || abs(g_v.seen[i].cz - cz) > n + 2) {
            for (int t = 0; t < g_v.ntower;) {
                if ((int)floor(g_v.tower[t].ox / CHUNK_SIZE) == g_v.seen[i].cx && (int)floor(g_v.tower[t].oz / CHUNK_SIZE) == g_v.seen[i].cz) {
                    g_v.tower[t] = g_v.tower[--g_v.ntower]; g_v.bad[t] = g_v.bad[g_v.ntower]; best = -1;
                } else ++t;
            }
            g_v.seen[i] = g_v.seen[--g_v.nseen];
        } else ++i;
    }
    for (int dz = -n; dz <= n; ++dz)
        for (int dx = -n; dx <= n; ++dx) {
            const double d = view_off((cx + dx + 0.5) * CHUNK_SIZE, (cz + dz + 0.5) * CHUNK_SIZE, eye);
            if (d > R + 0.7 * CHUNK_SIZE || (k == VIEW_SCAN && d >= off[k - 1])) continue;
            bool seen = false;
            for (int i = 0; i < g_v.nseen && !seen; ++i) seen = g_v.seen[i].cx == cx + dx && g_v.seen[i].cz == cz + dz;
            if (seen) continue;
            int at = k < VIEW_SCAN ? k++ : k - 1;
            for (; at > 0 && off[at - 1] > d; --at) { off[at] = off[at - 1]; g_v.look[at] = g_v.look[at - 1]; }
            off[at] = d; g_v.look[at].cx = cx + dx; g_v.look[at].cz = cz + dz;
        }
    g_v.nlook = k;
    if (best >= 0 && (!k || least <= off[0] + CHUNK_SIZE)) {
        int to = -1;
        double most = least + 20.0;   /* a place free, else the furthest one's, if it is further than this */
        for (int i = 0; i < g_v.cap; ++i) {
            const double d = g_v.view[i].on ? view_off(g_v.view[i].x, g_v.view[i].z, eye) : 1e9;
            if (d > most && (g_v.view[i].on || g_v.tick - g_v.left[i] > CHUNKS_FAR_REST)) { most = d; to = i; }
        }
        if (to >= 0 && g_v.view[to].on) { view_drop(to); return; }   /* (and its slot rests) */
        char why[160] = "";
        if (to < 0) { if (!k) return; }
        else if (!stand(&g_v.floor, &g_v.tower[best], g_v.tower[best].change, why, sizeof(why))) { fprintf(stderr, "change floor of %08x/%d: %s\n", g_v.tower[best].seed, g_v.tower[best].section, why); g_v.bad[best] = true; release(&g_v.floor); return; }
        else { g_v.laying = true; g_v.to = to; g_v.of = best; side_start(&g_v.job, view_worker, NULL); return; }
    }
    if (k) { g_v.laying = false; side_start(&g_v.job, view_worker, NULL); }
}

void change_views_frame(ChunkSystem *cs, const double eye[3], uint32_t out[][4], float info[4]) {
    static int most = -1;
    if (most < 0) { const char *e = getenv("NEONCITY_CHANGE_VIEWS"); most = e ? atoi(e) : CHANGE_VIEWS; most = most < 0 ? 0 : most > CHANGE_VIEWS ? CHANGE_VIEWS : most; g_v.cap = most; }
    memset(out, 0, sizeof(uint32_t) * 4 * (CHANGE_VIEWS / 2));
    info[0] = info[2] = info[3] = 0.0f; info[1] = CHANGE_VIEW_M;
    if (!most) return;
    const double t0 = glfwGetTime();
    if (!g_v.tower) {
        g_v.tower = (CityTower *)malloc(sizeof(CityTower) * VIEW_TOWERS); g_v.found = (CityTower *)malloc(sizeof(CityTower) * VIEW_SCAN * 16);
        if (!g_v.tower || !g_v.found) fatal("out of memory for the floors seen from outside");
        g_v.tick = CHUNKS_FAR_REST + 1;
    }
    g_v.tick++;
    const bool done = g_v.job.busy && side_finished(&g_v.job);
    if (done) view_take();
    if (!g_v.job.busy) {
        if (g_v.frame != terrain_frame()) {   /* another frame of the world: all of it stands elsewhere */
            for (int i = 0; i < CHANGE_VIEWS; ++i) view_drop(i);
            g_v.ntower = g_v.nseen = 0;
            g_v.frame = terrain_frame();
        }
        view_next(eye);
    }
    const ChunksOffice *open = chunks_office_set(cs);
    ChunksFar f[CHANGE_VIEWS];
    int n = 0;
    for (int i = 0; i < CHANGE_VIEWS && g_v.frame == terrain_frame(); ++i) {
        const ChangeView *w = &g_v.view[i];
        if (!w->on || view_off(w->x, w->z, eye) > CHANGE_VIEW_M + 60.0) continue;
        if (open && !open->coming && g->change && g->t.seed == w->seed && g->t.section == w->section) continue;
        out[n >> 1][(n & 1) * 2] = w->seed; out[n >> 1][(n & 1) * 2 + 1] = (uint32_t)w->section;
        f[n++] = w->f;
        g_v.left[i] = g_v.tick;
    }
    info[0] = (float)n;
    chunks_set_far(cs, f, n);
    if (n > g_v.told && getenv("NEONCITY_CHANGE_TELL")) {
        uint32_t parts = 0;
        for (int i = 0; i < n; ++i) parts += f[i].ninst;
        printf("change floors seen from outside: %d, %u parts, of %d towers in %d chunks; the main thread's worst %.2f ms\n", n, parts, g_v.ntower, g_v.nseen, g_v.most);
        g_v.told = n;
    }
    g_v.ms = (glfwGetTime() - t0) * 1000.0;
    g_v.most = maxf((float)g_v.most, (float)g_v.ms);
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
