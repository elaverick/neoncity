#include "bake.h"
#include "json.h"
#include "floor_build.h"
#include "floor_tiles.h"
#include "floor_plate.h"
#include "interior_def.h"
#include "kit.h"
#include "furniture.h"
#include "office_finish.h"
#include "hash.h"
#include "pmodel.h"
#include "plant.h"
#include "stb_image_write.h"

/* Whole explorable floors on the path tracer (explorable interiors EI1d; docs/explorable-interiors-target.md, "The bakes
 * against the floor"). A floor laid out and built as the game does it (floor_tiles.c, floor_build.c) becomes a scene of the
 * baker's: its parts, dressed in the models and materials the bakes are made with.
 *
 * match_run holds the bakes on disk against it. The floor is turned into a tile's own frame and captured by the bake's
 * own capture (capture.comp captureTile), from the bake's own views, a side at a time: what each texel's ray
 * comes to there, how far off and how bright, must be what the file says, within MATCH_*.
 *
 * floor_still renders the whole of one from a camera in it: the reference the game's global illumination is to be judged by. */

/* ------------------------------------------------------- a floor as a scene --- */

typedef struct FloorKit {
    Scene     s;             /* the meshes and materials; and the floor last built, as its instances */
    Kit       k;
    Furniture f;
    int       cyl, wedge, mug, blind, lift;
    int       plain[OFFICE_PLAIN_COUNT];
    int       sofaMesh, sofaMat;
    struct { int mesh, mat; } plant[OFFICE_PLANTS][2];
    int      *flip, nflip;   /* each mesh's mirror image, or -1 */
    OfficeBounds bounds;
} FloorKit;

static void mul(const float a[12], const float b[12], float out[12]) {   /* 3x4: b first */
    for (int r = 0; r < 3; ++r)
        for (int c = 0; c < 4; ++c)
            out[r * 4 + c] = a[r * 4] * b[c] + a[r * 4 + 1] * b[4 + c] + a[r * 4 + 2] * b[8 + c] + (c == 3 ? a[r * 4 + 3] : 0.0f);
}

/* The finishes as the game has them (shaders/office_tables.glsl OFFICE_PLAIN, OFFICE_METAL), read from there, so they can't part. */
static bool finishes(FloorKit *F, const char *assets) {
    char path[1200];
    snprintf(path, sizeof(path), "%s/../shaders/office_tables.glsl", assets);
    FILE *fp = fopen(path, "rb");
    if (!fp) { fprintf(stderr, "can't open %s\n", path); return false; }
    static char text[200000];
    text[fread(text, 1, sizeof(text) - 1, fp)] = 0;
    fclose(fp);
    const char *p = strstr(text, "OFFICE_PLAIN[30] = "), *m = strstr(text, "OFFICE_METAL[30] = ");
    if (p) p = strchr(p, '(');
    if (m) m = strchr(m, '(');
    for (int i = 0; i < OFFICE_PLAIN_COUNT; ++i) {
        float c[4], metal;
        char *end;
        p = p ? strstr(p, "vec4(") : NULL;
        if (!p || !m || sscanf(p, "vec4(%f,%f,%f,%f)", &c[0], &c[1], &c[2], &c[3]) != 4) { fprintf(stderr, "%s: no finish %d\n", path, i); return false; }
        p += 5;
        metal = strtof(m + 1, &end);
        m = end;
        F->plain[i] = mat_add(&F->s, c[0], c[1], c[2], 0, 0, 0);
        mat_surface(&F->s, F->plain[i], c[3], metal, i == OFFICE_PLAIN_FLOOR ? 1.0f : 0.0f, 0.12f);
    }
    return true;
}

static bool floor_kit(FloorKit *F, const char *assets) {
    memset(F, 0, sizeof(*F));
    Scene *s = &F->s;
    scene_begin(s, "floor");
    F->k = kit_make(s, LIGHTS_AFTER_HOURS, 1.0f, 1.0f);
    s->mats[F->k.floor].albedo[0] = s->mats[F->k.floor].albedo[1] = s->mats[F->k.floor].albedo[2] = FLOOR_BAKED_ALBEDO;   /* floor_scene.c extra_make */
    mat_surface(s, F->k.floor, 0.95f, 0.0f, 0.0f, 0.0f);
    F->cyl = cylinder_mesh(s);
    static const float V[18] = { 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 1, 0, 1, 1, 0, 0, 1, 1 };   /* PMK_O_WEDGE: a right-angled triangle, a metre high */
    static const uint32_t X[24] = { 0, 1, 2, 3, 5, 4, 0, 3, 4, 0, 4, 1, 1, 4, 5, 1, 5, 2, 2, 5, 3, 2, 3, 0 };
    F->wedge = mesh_add(s, V, 6, X, 24);
    F->mug = mat_add(s, 0.05f, 0.05f, 0.055f, 0, 0, 0);
    mat_surface(s, F->mug, 0.25f, 0.0f, 0.0f, 0.0f);
    F->blind = mat_add(s, 0.35f, 0.33f, 0.30f, 0, 0, 0);
    F->lift = mat_light(s, 12.0f, 0.34f * 0.07f, 2400.0f, 1.0f);
    if (!furniture_load(s, &F->k, &F->f, assets) || !finishes(F, assets)) return false;
    sofa(s, &F->k, 0.0f, 0.0f, 0.0f, assets);
    F->sofaMesh = (int)s->insts[s->ninsts - 1].mesh;
    F->sofaMat = (int)s->insts[s->ninsts - 1].mat;
    for (int i = 0; i < OFFICE_PLANTS; ++i) {
        s->ninsts = 0;
        plant_office(s, &F->k, 0.0f, 0.0f, i, FLOOR_PLANT_H, 0u);   /* its pot, its leaves, its stems */
        for (int part = 0; part < 2; ++part) {
            F->plant[i][part].mesh = part + 1 < s->ninsts ? (int)s->insts[part + 1].mesh : -1;
            F->plant[i][part].mat = part + 1 < s->ninsts ? (int)s->insts[part + 1].mat : 0;
        }
    }
    s->ninsts = 0;
    const Piece *P = &F->f.chair;   /* fifteen of them, in models.h's order */
    for (int i = 0; i < OP_COUNT; ++i) {
        const BakeMesh *m = &s->meshes[P[i].mesh];
        memcpy(F->bounds.mn[i], m->mn, sizeof(m->mn));
        memcpy(F->bounds.mx[i], m->mx, sizeof(m->mx));
    }
    memcpy(F->bounds.sofa[0], s->meshes[F->sofaMesh].mn, sizeof(float) * 3);
    memcpy(F->bounds.sofa[1], s->meshes[F->sofaMesh].mx, sizeof(float) * 3);
    return true;
}
_Static_assert(offsetof(Furniture, tableLamp) - offsetof(Furniture, chair) == sizeof(Piece) * (OP_COUNT - 1), "Furniture's pieces are models.h's OP_*, in order");

static void floor_kit_free(FloorKit *F) { free(F->flip); scene_free(&F->s); }

/* A mesh's mirror image in x: the tracer takes a surface's side from its triangles' winding. */
static int flipped(FloorKit *F, int mesh) {
    Scene *s = &F->s;
    if (mesh >= F->nflip) {
        const int n = mesh + 256;
        F->flip = realloc(F->flip, sizeof(int) * (size_t)n);
        if (!F->flip) fatal("out of memory building a floor's scene");
        for (int i = F->nflip; i < n; ++i) F->flip[i] = -1;
        F->nflip = n;
    }
    if (F->flip[mesh] >= 0) return F->flip[mesh];
    const BakeMesh m = s->meshes[mesh];
    float *v = malloc(sizeof(float) * 3 * m.vertexCount), *a = malloc(sizeof(float) * 5 * m.vertexCount);
    uint32_t *ix = malloc(sizeof(uint32_t) * m.indexCount);
    if (!v || !a || !ix) fatal("out of memory building a floor's scene");
    memcpy(v, s->verts + 3 * (size_t)m.baseVertex, sizeof(float) * 3 * m.vertexCount);
    memcpy(a, s->attrs + 5 * (size_t)m.baseVertex, sizeof(float) * 5 * m.vertexCount);
    memcpy(ix, s->idx + m.firstIndex, sizeof(uint32_t) * m.indexCount);
    for (uint32_t i = 0; i < m.vertexCount; ++i) { v[i * 3] = -v[i * 3]; a[i * 5] = -a[i * 5]; }
    for (uint32_t i = 0; i + 2 < m.indexCount; i += 3) { const uint32_t t = ix[i + 1]; ix[i + 1] = ix[i + 2]; ix[i + 2] = t; }
    const int id = m.attrs ? mesh_add_attr(s, v, a, m.vertexCount, ix, m.indexCount) : mesh_add(s, v, m.vertexCount, ix, m.indexCount);
    free(v); free(a); free(ix);
    return F->flip[mesh] = id;
}

/* An instance of mesh: at (x, y, z), scaled (sx, sy, sz), of a part's frame. */
static void stand(FloorKit *F, const float to[12], const OfficePart *p, int mesh, int mat, uint32_t flags, float x, float y, float z, float sx, float sy, float sz) {
    const float l[12] = { sx, 0, 0, x, 0, sy, 0, y, 0, 0, sz, z };
    float w[12], xf[12];
    mul(p->xf, l, w);
    mul(to, w, xf);
    if (xf[5] * (xf[0] * xf[10] - xf[2] * xf[8]) < 0.0f) {
        mesh = flipped(F, mesh);
        for (int r = 0; r < 3; ++r) xf[r * 4] = -xf[r * 4];
    }
    inst_add(&F->s, mesh, mat, flags, 0, 0, 0, 1, 1, 1, 0);
    memcpy(F->s.insts[F->s.ninsts - 1].xf, xf, sizeof(xf));
}

/* The floor's parts as the scene's instances, taken by `to` from the plate's frame. baked: its floor grey, as the bakes' is
 * (the engine lays each floor's covering over them), and its ducts in theirs. */
static void floor_insts(FloorKit *F, const OfficeBuild *o, const float to[12], bool baked) {
    const Kit *k = &F->k;
    const Furniture *f = &F->f;
    F->s.ninsts = 0;
    F->s.nlights = 0;
#define AT(M, MAT, FL, ...) stand(F, to, p, (M), (MAT), (FL), __VA_ARGS__)
    for (int i = 0; i < o->npart; ++i) {
        const OfficePart *p = &o->part[i];
        const int m = p->module, part = p->part;
        if (m >= PMK_O_CHAIR && m < PMK_O_CHAIR + OP_COUNT) {
            const Piece *P = &f->chair + (m - PMK_O_CHAIR);
            AT(P->mesh, P->mats[part % P->nmats], m == PMK_O_CHAIR || m == PMK_O_DESK ? BF_LEAKY : m == PMK_O_INTRAY ? BF_OPEN : 0u, 0, 0, 0, 1, 1, 1);
            continue;
        }
        if (m >= PMK_O_PLANT && m < PMK_O_PLANT + OFFICE_PLANTS) {
            for (int j = 0; j < 2; ++j) if (F->plant[m - PMK_O_PLANT][j].mesh >= 0) AT(F->plant[m - PMK_O_PLANT][j].mesh, F->plant[m - PMK_O_PLANT][j].mat, BF_OPEN, 0, 0, 0, 1, 1, 1);
            continue;
        }
        switch (m) {
        case PMK_O_SCREEN:    AT(f->computer.extra, f->screen[part & 3], BF_EMITTER, 0, 0, 0, 1, 1, 1); break;
        case PMK_O_DIFFUSER:  if (p->lit) AT(f->lamp.extra, k->lampOn, BF_EMITTER, 0, 0, 0, 1, 1, 1); break;
        case PMK_O_SHADE:     AT(f->tableLamp.extra, p->lit ? k->shadeOn : f->tableLamp.mats[0], p->lit ? BF_EMITTER : BF_OPEN, 0, 0, 0, 1, 1, 1); break;
        case PMK_O_SOFA:      AT(F->sofaMesh, F->sofaMat, 0, 0, 0, 0, 1, 1, 1); break;
        case PMK_O_CARD:      AT(f->card, part < OFFICE_PRINT_CHART ? f->paper[part & 3] : f->chart[(part - OFFICE_PRINT_CHART) % 6], 0, 0, 0, 0, 1, 1, 1); break;
        case PMK_O_RUG:       AT(f->card, f->rug, 0, 0, 0, 0, 1, 1, 1); break;
        case PMK_O_BOOK_FLAT: AT(f->bookFlat, f->book[(part - OFFICE_PRINT_BOOK) % FURNITURE_BOOKS], 0, 0, 0, 0, 1, 1, 1); break;
        case PMK_O_BOOK_UP:   AT(f->bookUp, f->book[(part - OFFICE_PRINT_BOOK) % FURNITURE_BOOKS], 0, 0, 0, 0, 1, 1, 1); break;
        case PMK_O_MUG:       AT(F->cyl, F->mug, 0, 0, 0, 0, 1, 1, 1); break;
        case PMK_O_TROFFER:
            AT(f->card, k->trofferOff, BF_EMITTER, 0, 0.04f, 0, 1.2f, 0.08f, 1.2f);
            if (p->lit) AT(f->card, k->trofferOn, BF_EMITTER, 0, -0.002f, 0, 1.2f, 0.004f, 1.2f);
            break;
        case PMK_O_PENDANT:
            AT(F->s.cube, k->pendantOff, BF_EMITTER, 0, 0.025f, 0, 1.6f, 0.05f, 0.12f);
            if (p->lit) {
                AT(F->s.cube, k->pendantOn, BF_EMITTER, 0, -0.002f, 0, 1.56f, 0.004f, 0.10f);
                AT(F->s.cube, k->pendantUp, BF_EMITTER, 0, 0.052f, 0, 1.56f, 0.004f, 0.10f);
            }
            break;
        case PMK_O_GLOW: {   /* a cove; or the strip under a desk, or a lift's lamp */
            const float wide = sqrtf(p->xf[0] * p->xf[0] + p->xf[8] * p->xf[8]), deep = sqrtf(p->xf[2] * p->xf[2] + p->xf[10] * p->xf[10]);
            const bool strip = fabsf(wide - 0.6f) < 0.06f && fabsf(deep - 0.015f) < 0.002f;
            AT(F->s.cube, part == 0 ? F->lift : strip ? k->stripOn : k->coveOn, BF_EMITTER, 0, 0, 0, 1, 1, 1);
            break;
        }
        case PMK_O_PANE:
            if ((part & OPANE_BLIND) && !(part & OPANE_WINDOW)) { AT(F->s.cube, F->blind, 0, 0, 0, 0, 1, 1, 0.004f); break; }
            AT(F->s.cube, k->glass, BF_GLASS, 0, 0, 0, 1, 1, 0.012f);
            if (part == OPANE_BAND) AT(F->s.cube, k->band, 0, 0, (1.05f - p->xf[7]) / p->xf[5], -0.0075f, 1, 0.1f / p->xf[5], 0.003f);
            break;
        case PMK_O_WEDGE:
        case PMK_O_BOX: {
            const int mat = baked && part == OFFICE_PLAIN_FLOOR ? k->floor : baked && part == OFFICE_PLAIN_DUCT ? k->duct : F->plain[part < OFFICE_PLAIN_COUNT ? part : 0];
            AT(m == PMK_O_WEDGE ? F->wedge : F->s.cube, mat, 0, 0, 0, 0, 1, 1, 1);
            break;
        }
        default: break;
        }
    }
#undef AT
}

/* What the tracer needs of a whole floor besides: nothing leaves it (the light from outside is not a module's). */
static void floor_sealed(Scene *s, float W, float H, float D, float ceil) {
    s->type = MOD_THROUGH;
    s->W = W; s->H = H; s->D = D; s->ceilY = ceil;
    s->sill = 0.05f; s->head = ceil - 0.05f;
    s->period = 0.0f;
    s->xmin = -1e9f; s->xmax = 1e9f;
    s->sealed = 1;
    s->mullion = -1;
    s->tile = FT_NONE; s->side = SIDE_FRONT; s->rings = false;
    s->floorInfo[0] = 0;
}

/* ------------------------------------------------- the bakes against the floor --- */

/* How near a bake must be to the floor (docs/explorable-interiors-target.md has what was measured). A texel's ray comes to the same thing in both
 * if it stops within MATCH_NEAR and MATCH_DEEP of the side's depth: a file's depths are in 255 steps of it, 12 cm at 32 m. Those that don't are
 * at the outlines of things, chairs' above all: pieces keep their size where their tile is stretched, and a texel is 4 to 6 cm wide. */
#define MATCH_NEAR   0.12f
#define MATCH_DEEP   0.012f
#define MATCH_APART  0.11    /* the most of a side's rays that may come to something else (9.3% at worst when written), */
#define MATCH_MEDIAN 0.03    /* how far apart half of them may be (m), */
#define MATCH_STEP   0.0016  /* and of the side's depth */
#define MATCH_ALBEDO 0.05    /* how far the colours may be apart on average (0.030) */
#define MATCH_LIGHT  1.6     /* how many times brighter or darker the side as a whole: a tile is baked lit by copies of itself (1.3 either way), */
#define MATCH_LATE   5.0     /* and on a late shift, when what lies round a dark room may be dark as well, and in its bake is not (4.3) */
#define MATCH_GLASS  0.25f   /* the facade's own bars, which the floor hasn't here, are within this of a glass */
#define MATCH_STRIDE 2       /* every so many texels are looked at */

typedef struct Job { uint32_t seed; int section, a16, b16, cut16, core, round, floor, state, tile, module; } Job;

static OtPlate job_plate(const Job *j) {
    if (!j->round && j->core != OFFICE_CODE_RECT) return office_plan(j->seed, j->section, j->a16, j->b16, j->cut16, j->core);
    OtFace f;
    memset(&f, 0, sizeof(f));
    f.a16 = j->a16; f.b16 = j->b16; f.core = j->core; f.round_ = j->round; f.own16 = j->a16; f.pf = -1;
    return office_site_plan(j->seed, j->section, &f);
}

/* Plates until every module a tile can be has been on a floor of one. */
static int jobs_find(Job *out, const char *only) {
    int np, n = 0;
    const OtPiece *pc = floor_tiles_pieces(&np);
    static bool had[FLOOR_CATALOGUE_MAX];
    memset(had, 0, sizeof(had));
    int want = 0;
    for (int i = 0; i < np; ++i) if (!had[pc[i].module] && (!only || !strcmp(only, FLOOR_CATALOGUE[pc[i].module].name))) { had[pc[i].module] = true; want++; }
    uint32_t r = 0x51DEu;
#define NEXT() (r = hash_u32(r + 0x9E3779B9u))
    static OfficeFloor f;
    for (int t = 0; t < 60000 && n < want; ++t) {
        Job j;
        memset(&j, 0, sizeof(j));
        j.seed = NEXT(); j.section = (int)(NEXT() % 5u);
        j.a16 = 100 + (int)(NEXT() % 560u); j.b16 = 100 + (int)(NEXT() % 560u);
        const int least = j.a16 < j.b16 ? j.a16 : j.b16, shape = (int)(NEXT() % 6u);
        if (shape == 1) j.cut16 = least / 12 + (int)(NEXT() % 12u);
        if (shape == 2) j.cut16 = least / 5 + (int)(NEXT() % 32u);
        if (shape == 3) { j.round = NEXT() % 2u ? 12 : 16; j.b16 = j.a16; }
        j.core = shape == 3 || least < 189 ? OFFICE_CODE_RECT : NEXT() % 3u == 0u ? 0 : (int)(NEXT() % (OT_CORE_SCHEMES * 4u));
        const OtPlate p = job_plate(&j);
        if (p.cls < 0) continue;
        for (int k = 0; k < 6 && n < want; ++k) {
            j.floor = 3 + k;
            j.state = (t + k) % 3;   /* a state with lights on */
            office_floor(&p, j.floor, j.state, &f);
            for (int i = 0; i < f.ntile && n < want; ++i) {
                const int m = pc[f.tile[i].t.piece].module;
                if (!had[m] || f.tile[i].state == LIGHTS_SCREENS) continue;   /* a dark one says too little */
                had[m] = false;
                j.tile = i; j.module = m;
                out[n++] = j;
            }
        }
    }
#undef NEXT
    for (int i = 0; i < FLOOR_CATALOGUE_COUNT; ++i) if (had[i]) printf("note: no floor tried has %s\n", FLOOR_CATALOGUE[i].name);
    return n;
}

static void bc4_texels(const uint8_t b[8], uint8_t out[16]) {
    int p[8] = { b[0], b[1] };
    for (int i = 1; i < 7; ++i) p[i + 1] = b[0] > b[1] ? ((7 - i) * b[0] + i * b[1] + 3) / 7 : i < 5 ? ((5 - i) * b[0] + i * b[1] + 2) / 5 : i == 5 ? 0 : 255;
    uint64_t bits = 0;
    for (int i = 0; i < 6; ++i) bits |= (uint64_t)b[2 + i] << (8 * i);
    for (int i = 0; i < 16; ++i) out[i] = (uint8_t)p[bits >> (3 * i) & 7];
}

/* A bake read back, as the engine reads it. */
typedef struct Baked { InteriorModule m; InteriorImage depth, albedo, light; int bw, bh; } Baked;

static bool baked_load(Baked *b, const char *dir, const char *name, int side, int state) {
    static const int STATES[LIGHTS_COUNT] = { INTERIOR_STATE_AFTER_HOURS, INTERIOR_STATE_LATE_SHIFT, INTERIOR_STATE_CLEANERS, INTERIOR_STATE_SCREENS };
    char path[1200], err[1400] = "";
    memset(b, 0, sizeof(*b));
    snprintf(path, sizeof(path), "%s/%s%s.json", dir, name, INTERIOR_SIDE_SUFFIX[side]);
    bool ok = interior_module_load(path, &b->m, err, sizeof(err));
    const int c = ok ? interior_state_channel(&b->m, STATES[state]) : -1;
    if (ok && c < 0) { snprintf(err, sizeof(err), "%s hasn't %s", name, LIGHT_STATE_NAMES[state]); ok = false; }
    ok = ok && interior_image_load(&b->m, INTERIOR_DEPTH, &b->depth, err, sizeof(err)) && interior_image_load(&b->m, INTERIOR_ALBEDO, &b->albedo, err, sizeof(err)) &&
         interior_image_load(&b->m, c, &b->light, err, sizeof(err));
    if (!ok) { fprintf(stderr, "%s\n", err); return false; }
    b->bw = (b->m.dim[0] + 3) / 4; b->bh = (b->m.dim[1] + 3) / 4;
    for (int v = 0; v < b->m.viewN[0] * b->m.viewN[1]; ++v) interior_depth_mend(&b->m, &b->depth, v);
    return true;
}
static void baked_free(Baked *b) { interior_image_free(&b->depth); interior_image_free(&b->albedo); interior_image_free(&b->light); }

static const uint8_t *baked_block(const Baked *b, const InteriorImage *im, int layer, int x, int y) {
    return im->data + im->offset + ((size_t)layer * (size_t)b->bh * (size_t)b->bw + (size_t)(y / 4) * (size_t)b->bw + (size_t)(x / 4)) * 16u;
}

/* What a ray comes to from z0 deep in to z1, if anything. *known false: its layers ran out before that. */
typedef struct Seen { bool in; float z; float lit[3], albedo[3]; } Seen;

static Seen baked_at(const Baked *b, int view, int x, int y, float z0, float z1, bool *known) {
    Seen s = { false, z1, { 0 }, { 0 } };
    const float D = b->m.size[2];
    const int k = (y & 3) * 4 + (x & 3);
    *known = true;
    for (int l = 0; l < b->m.layers; ++l) {
        const uint8_t *d = baked_block(b, &b->depth, view * b->m.layers + l, x, y);
        uint8_t e[16], o[16];
        bc4_texels(d, e); bc4_texels(d + 8, o);
        if (e[k] == 255) return s;   /* no layer, nor any after it */
        const float in = (float)e[k] / 255.0f * D, out = (float)o[k] / 255.0f * D;
        if (out <= z0 + 0.02f) continue;
        if (in >= z1) return s;
        s.in = true;
        s.z = fmaxf(in, z0);
        float rgb[16][3];
        uint8_t a[16][4];
        bc6h_decode(baked_block(b, &b->light, view * b->m.layers + l, x, y), rgb);
        bc7_decode(baked_block(b, &b->albedo, view * b->m.layers + l, x, y), a);
        for (int c = 0; c < 3; ++c) { s.lit[c] = rgb[k][c]; s.albedo[c] = (float)a[k][c] / 255.0f; }
        return s;
    }
    *known = false;
    return s;
}

static Seen floor_at(const Capture *c, size_t texel, float D, float z0, float z1, bool *known) {
    Seen s = { false, z1, { 0 }, { 0 } };
    const int n = (int)c->counts[texel] < CAP_SLOTS - 1 ? (int)c->counts[texel] : CAP_SLOTS - 1;
    *known = true;
    for (int l = 0; l < n; ++l) {
        const CapLayer *L = &c->layers[texel * CAP_SLOTS + (size_t)l];
        if (L->depth[1] * D <= z0 + 0.02f) continue;
        if (L->depth[0] * D >= z1) return s;
        s.in = true;
        s.z = fmaxf(L->depth[0] * D, z0);
        for (int k = 0; k < 3; ++k) { s.lit[k] = L->lit[k]; s.albedo[k] = (float)(L->albedo >> (8 * k) & 255u) / 255.0f; }
        return s;
    }
    if ((int)c->counts[texel] > n) *known = false;
    return s;
}

static int by_value(const void *a, const void *b) { const float x = *(const float *)a, y = *(const float *)b; return x < y ? -1 : x > y; }

static void tone(const float c[3], uint8_t *out) {
    for (int k = 0; k < 3; ++k) {
        const float x = c[k] * BAKE_SCALE * 2.0f, v = fminf(fmaxf(x * (2.51f * x + 0.03f) / (x * (2.43f * x + 0.59f) + 0.14f), 0.0f), 1.0f);
        out[k] = (uint8_t)(powf(v, 1.0f / 2.2f) * 255.0f + 0.5f);
    }
}

/* From the frame of a side to the module's (capture.comp sidePoint). */
static void side_point(const Scene *s, float x, float z, float *mx, float *mz) {
    *mx = s->side == SIDE_LEFT ? s->sideAt + z : s->side == SIDE_RIGHT ? s->sideAt - z : x;
    *mz = s->side == SIDE_FRONT ? z : s->side == SIDE_BACK ? s->sideAt - z : x;
}

/* One side of a tile: the bake's texels against the floor's, captured alike. */
static bool match_side(Gpu *g, const FloorKit *F, const OfficeFloor *f, const Job *j, const Scene *tileScene, int side, const BakeSettings *base, const char *dir, const char *out, double tot[8]) {
    const OfficeTile *T = &f->tile[j->tile];
    const char *name = FLOOR_CATALOGUE[j->module].name;
    Baked b;
    if (!baked_load(&b, dir, name, side, T->state)) { baked_free(&b); return false; }
    Scene s = F->s;   /* its arrays stay the kit's */
    s.tile = tileScene->tile; s.rings = tileScene->rings; s.lane = tileScene->lane; s.type = tileScene->type;
    memcpy(s.box, tileScene->box, sizeof(s.box));
    s.W = tileScene->W; s.D = tileScene->D; s.bays = tileScene->bays; s.bayW = tileScene->bayW;
    scene_side(&s, side);
    BakeSettings bs = *base;
    if (!scene_glass(&s, side)) bake_settings_end(&bs);
    bake_settings_finish(&bs);
    /* a module drawn whole too was captured from its front as that, among copies of itself: here its neighbours are the floor's */
    const bool alone = scene_tiled(&s);
    s.period = alone ? 0.0f : tileScene->period;
    const TexGrid t = tex_grid(&s, bs.tpm, bs.margin);
    s.period = 0.0f;
    if (t.nx != b.m.dim[0] || t.ny != b.m.dim[1] || view_count(&bs.v) != b.m.viewN[0] * b.m.viewN[1]) {
        printf("FAIL: %s%s is %d x %d texels, the floor's %d x %d\n", name, INTERIOR_SIDE_SUFFIX[side], b.m.dim[0], b.m.dim[1], t.nx, t.ny);
        baked_free(&b);
        return false;
    }
    gpu_set_trace(g, &bs.tc);
    Capture c;
    gpu_capture(g, &s, &bs.v, &t, &c);
    const int views = view_count(&bs.v);
    const float W = s.sideW, D = s.sideD, skip = scene_glass(&s, side) ? 0.13f : 0.0f, near_ = MATCH_NEAR + MATCH_DEEP * D;
    const size_t cap = (size_t)views * (size_t)(t.nx / MATCH_STRIDE + 1) * (size_t)(t.ny / MATCH_STRIDE + 1);
    size_t n = 0, clear_ = 0, apart = 0, lit = 0, unknown = 0;   /* clear_: right through the tile in both */
    float *off = malloc(sizeof(float) * cap);
    if (!off) fatal("out of memory matching a tile");
    double alb = 0.0, lb = 0.0, lf = 0.0;
    int shown = 0;
    float best = 1e9f;
    for (int v = 0; v < views; ++v) {   /* the view to draw: near straight on, a little down */
        float d[3];
        view_dir(&bs.v, v, d);
        const float q = fabsf(d[0]) + fabsf(d[1] + 0.12f);
        if (q < best) { best = q; shown = v; }
    }
    uint8_t *img = out ? calloc((size_t)t.nx * (size_t)t.ny * 3u, 3) : NULL;
    for (int v = 0; v < views; ++v) {
        float d[3];
        view_dir(&bs.v, v, d);
        const float ux = d[0] / d[2], uy = d[1] / d[2], along = sqrtf(1.0f + ux * ux + uy * uy);
        const int step = img && v == shown ? 1 : MATCH_STRIDE;
        for (int y = 0; y < t.ny; y += step)
            for (int x = 0; x < t.nx; x += step) {
                const float x0 = t.x0 + ((float)x + 0.5f) / t.tpm, y0 = t.y0 + ((float)y + 0.5f) / t.tpm;
                /* the stretch of the ray in this tile, in the room, short of where it wraps */
                float z0 = -1.0f, z1 = 0.0f, mx, mz, X, Z;
                for (float z = skip;; z += 0.08f) {
                    const float px = x0 + ux * z, py = y0 + uy * z;
                    if (z > D || (alone && (px < 0.0f || px > W))) break;
                    const bool room = py > 0.02f && py < s.ceilY - 0.02f;
                    side_point(&s, px, z, &mx, &mz);
                    office_to_plate(T, mx, mz, &X, &Z);
                    const bool mine = office_owns(f, T, X, Z);
                    if (z0 < 0.0f) {
                        if (mine && room) z0 = z1 = z;
                        else if (py < 0.0f ? uy <= 0.0f : py > s.ceilY && uy >= 0.0f) break;
                        continue;
                    }
                    if (!mine) break;
                    z1 = z;
                    if (!room) break;
                }
                if (z0 < 0.0f || z1 - z0 < 0.3f) continue;
                bool kb, kf;
                const Seen B = baked_at(&b, v, x, y, z0, z1 + 0.1f, &kb), O = floor_at(&c, ((size_t)v * (size_t)t.ny + (size_t)y) * (size_t)t.nx + (size_t)x, D, z0, z1 + 0.1f, &kf);
                const float gap = fabsf(B.z - O.z) * along;
                if (img && v == shown) {
                    const size_t at = ((size_t)(t.ny - 1 - y) * (size_t)t.nx * 3u + (size_t)x) * 3u, w = (size_t)t.nx * 3u;
                    if (B.in) tone(B.lit, img + at);
                    if (O.in) tone(O.lit, img + at + w);
                    if (kb && kf && gap > near_) { img[at + w * 2] = 255; img[at + w * 2 + 1] = 90; }
                    else img[at + w * 2] = img[at + w * 2 + 1] = img[at + w * 2 + 2] = kb && kf ? 40 : 90;
                }
                if (x % MATCH_STRIDE || y % MATCH_STRIDE) continue;
                if (!kb || !kf) { unknown++; continue; }
                if (!B.in && !O.in) { clear_++; continue; }
                /* one of the facade's bars? */
                const float z = fminf(B.z, O.z);
                side_point(&s, x0 + ux * z, z, &mx, &mz);
                office_to_plate(T, mx, mz, &X, &Z);
                const float ax = fminf(X, f->a - X), az = fminf(Z, f->b - Z);
                const float in = f->p.round_ ? office_drum_clear(f, X, Z) : fminf(fminf(ax, az), f->cut > 0.0f ? (ax + az - f->cut) * 0.7071f : 1e9f);
                if (in < MATCH_GLASS) continue;
                off[n++] = gap;
                if (gap > near_) { apart++; continue; }
                if (!B.in || !O.in) continue;
                lit++;
                for (int k = 0; k < 3; ++k) alb += fabsf(B.albedo[k] - O.albedo[k]) / 3.0;
                lb += 0.2126 * B.lit[0] + 0.7152 * B.lit[1] + 0.0722 * B.lit[2];
                lf += 0.2126 * O.lit[0] + 0.7152 * O.lit[1] + 0.0722 * O.lit[2];
            }
    }
    qsort(off, n, sizeof(float), by_value);
    const size_t rays = n + clear_;
    const double share = rays ? (double)apart / (double)rays : 0.0, median = n ? off[n / 2] : 0.0, colour = lit ? alb / (double)lit : 0.0, bright = lf > 0.0 ? lb / lf : 1.0;
    const double most = T->state == LIGHTS_LATE_SHIFT ? MATCH_LATE : MATCH_LIGHT;
    const bool few = n < 200, ok = few || (share <= MATCH_APART && median <= MATCH_MEDIAN + MATCH_STEP * (double)D && colour <= MATCH_ALBEDO && bright < most && bright > 1.0 / most);
    printf("%smatch %-22s%-6s %-11s %7zu rays: %5.2f%% come to something else, half within %.3f m; colours %.3f apart; the bake %.2f x as bright%s\n", ok ? "" : "FAIL: ", name, INTERIOR_SIDE_SUFFIX[side], LIGHT_STATE_NAMES[T->state],
           rays, 100.0 * share, median, colour, bright, few ? " (too few to say)" : "");
    fflush(stdout);
    if (img) {
        char path[1200];
        snprintf(path, sizeof(path), "%s/%s%s.png", out, name, INTERIOR_SIDE_SUFFIX[side]);
        stbi_write_png(path, t.nx * 3, t.ny, 3, img, t.nx * 9);
    }
    if (!few) {
        tot[0] += (double)rays; tot[1] += (double)apart; tot[2] += alb; tot[3] += (double)lit; tot[4] += (double)unknown;
        tot[5] = fmax(tot[5], share); tot[6] += fabs(log(bright)); tot[7] += 1.0;
    }
    free(img); free(off); free(c.layers); free(c.counts); baked_free(&b);
    return ok;
}

int match_run(Gpu *g, const BakeSettings *base, const char *assets, const char *dir, const char *only, const char *out, bool quick) {
    if (!floor_tiles_load(assets)) return 1;
    static FloorKit F;
    if (!floor_kit(&F, assets)) return 1;
    static Job jobs[FLOOR_CATALOGUE_MAX];
    int n = jobs_find(jobs, only), failed = 0, sides = 0, tiles = 0;
    double tot[8] = { 0 };
    static OfficeFloor f;
    for (int i = 0; i < n; ++i) {
        if (quick && i % 9) continue;
        const Job *j = &jobs[i];
        const FloorPlan *P = floor_tiles_plan(j->module);
        const OtPlate p = job_plate(j);
        office_floor(&p, j->floor, j->state, &f);
        const OfficeTile *T = &f.tile[j->tile];
        Scene ts;
        if (!scene_build(&ts, FLOOR_CATALOGUE[j->module].name, T->state, assets)) { failed++; continue; }
        OfficeBuild o = { 0 };
        office_build(&f, P->p.H, true, (OfficeFinish){ false, false }, NULL, &F.bounds, &o);   /* at the bakes' own height */
        if (fabsf(o.ceil - ts.ceilY) > 1e-4f) {
            const float h = P->p.H * ts.ceilY / o.ceil;
            office_build_free(&o);
            memset(&o, 0, sizeof(o));
            office_build(&f, h, true, (OfficeFinish){ false, false }, NULL, &F.bounds, &o);
        }
        const float det = T->ax * T->bz - T->bx * T->az, ia = T->bz / det, ib = -T->bx / det, ic = -T->az / det, id = T->ax / det;
        const float to[12] = { ia, 0, ib, -(ia * T->px + ib * T->pz), 0, 1, 0, 0, ic, 0, id, -(ic * T->px + id * T->pz) };
        floor_insts(&F, &o, to, true);
        floor_sealed(&F.s, ts.W, ts.H, ts.D, o.ceil);
        gpu_load_scene(g, &F.s);
        gpu_set_basis(g, &F.s, BASIS_INTERIOR);
        tiles++;
        for (int side = 0; side < SIDE_COUNT; ++side) {
            if (!scene_side(&ts, side)) continue;
            failed += !match_side(g, &F, &f, j, &ts, side, base, dir, out, tot);
            sides++;
        }
        scene_free(&ts);
        office_build_free(&o);
    }
    floor_kit_free(&F);
    printf("%d tiles by %d sides: %.0f rays, %.2f%% come to something else on the floor (%.2f%% at worst), colours %.3f apart, light %.0f%% on average; %.1f%% more lie past the bakes' layers; %d fail\n", tiles, sides, tot[0],
           100.0 * tot[1] / fmax(tot[0], 1.0), 100.0 * tot[5], tot[2] / fmax(tot[3], 1.0), 100.0 * (exp(tot[6] / fmax(tot[7], 1.0)) - 1.0), 100.0 * tot[4] / fmax(tot[0] + tot[4], 1.0), failed);
    return failed || !tiles ? 1 : 0;
}

/* ----------------------------------------------------------- the reference --- */

/* The colour the game's carpet is on the whole (assets/materials/office_carpet_<n>.json: its mean, as worn as shaders/city/finish.glsl has it). */
static bool carpet_colour(const char *assets, uint32_t hash, float c[3]) {
    char path[1200], err[256];
    snprintf(path, sizeof(path), "%s/materials/office_carpet_%u.json", assets, FINISH_WHICH(hash));
    Json *doc = json_load(path, err, sizeof(err));
    const Json *mean = doc ? json_get(doc, "albedo_mean") : NULL, *par = doc ? json_get(doc, "params") : NULL;
    const bool ok = mean && par && json_count(mean) == 3 && json_count(par) >= 1;
    for (int k = 0; ok && k < 3; ++k) c[k] = (float)(json_at(mean, k)->number * json_at(par, 0)->number) * 0.95f;
    if (!ok) fprintf(stderr, "%s: %s\n", path, doc ? "no albedo_mean and params" : err);
    json_free(doc);
    return ok;
}

/* what: the floor, as the game's log gives it (src/app/office_floor.c); camera: as the game's --cam, x,z,yaw,pitch,y, in the world. */
int floor_still(Gpu *g, const char *assets, const char *what, const char *camera, const TraceConfig *tc, int w, int h, const char *png, float fov) {
    uint32_t seed;
    int section, a16, b16, cut16, core, floor, state, ribbon, palette, fine, face0, n, hall = 0;
    float floorH, xx, xz, zx, zz;
    double ox, oz, slab, cx, cz, yaw, pitch, y;
    if (sscanf(what, "%x,%d,%d,%d,%d,%d,%d,%d,%f,%d,%d,%d,%d,%d,%lf,%lf,%lf,%f,%f,%f,%f,%d", &seed, &section, &a16, &b16, &cut16, &core, &floor, &state, &floorH, &ribbon, &palette, &fine, &face0, &n,
               &ox, &oz, &slab, &xx, &xz, &zx, &zz, &hall) < 21 || sscanf(camera, "%lf,%lf,%lf,%lf,%lf", &cx, &cz, &yaw, &pitch, &y) != 5) {
        fprintf(stderr, "--floor wants what the game's log gives, and --beauty x,z,yaw,pitch,y as its --cam\n");
        return 2;
    }
    if (!floor_tiles_load(assets)) return 1;
    static FloorKit F;
    if (!floor_kit(&F, assets)) return 1;
    const OtPlate p = office_plan_hall(office_plan(seed, section, a16, b16, cut16, core), hall);
    if (p.cls < 0) { fprintf(stderr, "that plate has no tiles\n"); return 1; }
    static OfficeFloor f;
    office_floor(&p, floor, state & 3, &f);
    const uint32_t hash = hash3i(seed ^ 0xF100u, floor, 64, section);
    const OfficeShell shell = office_shell(seed, section, ribbon != 0, palette, fine != 0, floor, face0, n);
    OfficeBuild o = { 0 };
    if (FINISH_CARPET(hash) && !carpet_colour(assets, hash, F.s.mats[F.plain[OFFICE_PLAIN_CARPET]].albedo)) return 1;
    office_build(&f, floorH, xx * zz - xz * zx < 0.0f, (OfficeFinish){ FINISH_TILES(hash), FINISH_CARPET(hash) }, &shell, &F.bounds, &o);
    static const float SAME[12] = { 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0 };
    floor_insts(&F, &o, SAME, false);
    floor_sealed(&F.s, f.a, floorH, f.b, o.ceil);
    /* the camera in the plate's frame, which is left-handed in the world, as the tracer's is */
    const double dx = cx - ox, dz = cz - oz, a = yaw * 3.14159265358979 / 180.0, fx = sin(a), fz = -cos(a);
    char cam[160];
    snprintf(cam, sizeof(cam), "%.4f,%.4f,%.4f,%.4f,%.4f,%.3f", dx * xx + dz * xz, y - slab, dx * zx + dz * zz, atan2(fx * xx + fz * xz, fx * zx + fz * zz) * 180.0 / 3.14159265358979, pitch, fov);
    static const struct { const char *name; int plain; } WHAT[] = { { "floor", OFFICE_PLAIN_CARPET }, { "floor", OFFICE_PLAIN_FLOOR }, { "ceiling", OFFICE_PLAIN_TILE }, { "ceiling", OFFICE_PLAIN_SLAB },
        { "core", OFFICE_PLAIN_CORE }, { "wall", OFFICE_PLAIN_WALL } };
    printf("what:");   /* (the materials' numbers in the still's .what.pfm: tools/interior_light.py) */
    for (int i = 0; i < 6; ++i) printf(" %s=%d", WHAT[i].name, F.plain[WHAT[i].plain] + 1);
    for (int i = 0; i < F.f.desk.nmats; ++i) printf(" desk=%d", F.f.desk.mats[i] + 1);
    printf("\n");
    printf("floor %d of %08x/%d: %d parts, %d lights on; from %s in it\n", floor, seed, section, o.npart, o.nlight, cam);
    gpu_load_scene(g, &F.s);
    const bool ok = beauty_render(g, &F.s, tc, cam, w, h, png);
    office_build_free(&o);
    floor_kit_free(&F);
    return ok ? 0 : 1;
}
