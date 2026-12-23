#include "floor_tiles.h"
#include "hash.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Whole floors from tiles: see floor_tiles.h. */

static OtPiece g_piece[OT_CLASSES * 24 + FLOOR_CATALOGUE_MAX * 3];
static int g_pieces, g_slot[OT_SLOTS * 2];
static FloorPlan *g_plan[FLOOR_CATALOGUE_MAX];

static int otSlotFirst(int s) { return g_slot[s * 2]; }
static int otSlotCount(int s) { return g_slot[s * 2 + 1]; }
static OtPiece otPiece(int i) { return g_piece[i]; }
#include "tile_rules.h"

static const char *const SLOT_NAMES[OT_CLASS_SLOTS] = { "hall of 1 bay", "hall of 2 bays", "edge of 1 bay", "edge of 2 bays", "edge of 3 bays", "corner" };

const char *const OFFICE_VALID_NAMES[OV_COUNT] = { "ok", "owner", "faces", "overlap", "cut", "aisle", "reach", "desks" };

static float minf_(float a, float b) { return a < b ? a : b; }
static float maxf_(float a, float b) { return a > b ? a : b; }

/* -------------------------------------------------------------- the table --- */

static bool through_ranges(const FloorPlan *P, OtPiece *q);

/* A repeating module is cut into tiles where nothing stands: down the middle of the lane beside each column line. */
static float lane_x(const FloorPlan *P, int i) { return P->colX[i % P->ncolX] + (float)(i / P->ncolX) * P->W + P->lane * 0.75f; }

static bool piece_put(int slot, OtPiece q) {
    if (g_pieces >= (int)(sizeof(g_piece) / sizeof(g_piece[0]))) return false;
    /* in slot order; a corner's by its cut, deepest first (otCorner counts on it) */
    int at = g_slot[slot * 2] + g_slot[slot * 2 + 1];
    if (slot != OT_SLOT_THROUGH && slot % OT_CLASS_SLOTS == OT_SLOT_CORNER)
        while (at > g_slot[slot * 2] && g_piece[at - 1].cut16 < q.cut16) at--;
    memmove(g_piece + at + 1, g_piece + at, sizeof(OtPiece) * (size_t)(g_pieces - at));
    g_piece[at] = q;
    g_pieces++;
    g_slot[slot * 2 + 1]++;
    for (int s = slot + 1; s < OT_SLOTS; ++s) g_slot[s * 2]++;
    return true;
}

bool floor_tiles_load(const char *assets) {
    static bool loaded = false;
    if (loaded) return true;
    if (!floor_catalogue_load(assets)) return false;
    memset(g_slot, 0, sizeof(g_slot));
    g_pieces = 0;
    for (int i = 0; i < FLOOR_CATALOGUE_COUNT; ++i) {
        const FloorEntry *e = &FLOOR_CATALOGUE[i];
        const FloorParams *p = &e->p;
        const float ring = p->D - 0.5f;   /* a core wall stands half a metre short of the module's end */
        int cls = -1;
        for (int c = 0; c < OT_CLASSES; ++c) if (p->core == FLOOR_CORE_BACK && fabsf(ring - (float)otRing16(c) / 16.0f) < 0.01f) cls = c;
        const bool through = p->tile == FT_NONE && p->core != FLOOR_CORE_BACK && !p->corner;
        if (p->tile != FT_NONE && cls < 0) { fprintf(stderr, "tiles: %s is %.1f m deep, no ring's depth\n", e->name, ring); return false; }
        if (!through && cls < 0) continue;   /* a deep module no ring is made of */
        if (p->tile == FT_NONE && p->corner) continue;
        FloorPlan *P = malloc(sizeof(FloorPlan));
        if (!P) return false;
        if (!floor_plan(p, P)) { fprintf(stderr, "tiles: %s: %s\n", e->name, P->why); free(P); return false; }
        g_plan[i] = P;
        OtPiece q;
        memset(&q, 0, sizeof(q));
        q.module = i;
        q.bays = p->bays;
        q.states = 1 << e->state;
        q.w = P->W;
        q.depth16 = (int)(p->D * 16.0f + 0.5f);
        for (int k = 0; k < P->nitem; ++k) q.desks += P->item[k].kind == FI_DESK && (!p->corner || (P->item[k].ox < P->W && P->item[k].oz < P->W));
        bool put = true;
        if (p->tile == FT_CORNER) {
            q.cut16 = (int)(p->cut * 16.0f + 0.5f);
            put = piece_put(cls * OT_CLASS_SLOTS + OT_SLOT_CORNER, q);
        } else if (p->tile == FT_HALL) {
            if (p->bays > 2) { fprintf(stderr, "tiles: %s: a hall is 1 or 2 bays\n", e->name); return false; }
            put = piece_put(cls * OT_CLASS_SLOTS + (p->bays == 2 ? OT_SLOT_HALL2 : OT_SLOT_HALL1), q);
        } else if (p->tile == FT_EDGE || !through) {
            if (p->bays > 3) { fprintf(stderr, "tiles: %s: an edge tile is 1 to 3 bays\n", e->name); return false; }
            if (p->tile == FT_NONE) q.x0 = lane_x(P, 0);
            put = piece_put(cls * OT_CLASS_SLOTS + OT_SLOT_EDGE + p->bays - 1, q);
        } else {
            /* each run of its cells: one, or all of them */
            for (int first = 0; first < P->ncolX && put; ++first)
                for (int cells = 1; cells <= P->ncolX && put; ++cells) {
                    if (cells > 1 && cells < P->ncolX) continue;
                    if (cells == P->ncolX && first) continue;
                    q.x0 = lane_x(P, first);
                    q.w = lane_x(P, first + cells) - q.x0;
                    if (through_ranges(P, &q)) put = piece_put(OT_SLOT_THROUGH, q);
                }
        }
        if (!put) { fprintf(stderr, "tiles: more pieces than the table holds\n"); return false; }
    }
    for (int s = 0; s < OT_SLOT_THROUGH; ++s)
        if (!g_slot[s * 2 + 1]) {
            fprintf(stderr, "tiles: the catalogue has no %s %.1f m deep\n", SLOT_NAMES[s % OT_CLASS_SLOTS], (float)otRing16(s / OT_CLASS_SLOTS) / 16.0f);
            return false;
        }
    loaded = true;
    return true;
}

const FloorPlan *floor_tiles_plan(int module) { return module >= 0 && module < FLOOR_CATALOGUE_COUNT ? g_plan[module] : NULL; }
const OtPiece *floor_tiles_pieces(int *count) { *count = g_pieces; return g_piece; }
const int *floor_tiles_slots(void) { return g_slot; }

/* -------------------------------------------------------------- the rules --- */

OtPlate office_plan(uint32_t seed, int section, int a16, int b16, int cut16) { return otPlan(seed, section, a16, b16, cut16); }
bool    office_open(const OtPlate *p, int floorIdx) { return otOpen(*p, floorIdx); }
int     office_state(const OtPlate *p, int floorIdx, uint32_t c0, uint32_t c1, uint32_t c2) { return otState(*p, floorIdx, c0, c1, c2); }
int     office_tile_state(const OtPiece *q, int state) { return otTileState(*q, state); }
OtTile  office_tile_at(const OtPlate *p, int floorIdx, int face, int uq) { return otTileAt(*p, floorIdx, face, uq); }
int     office_ring16(int cls) { return otRing16(cls); }

OtPlate office_plate(uint32_t seed, int section, const float *x, const float *z, int n, OfficePlace *place) {
    OtPlate none;
    memset(&none, 0, sizeof(none));
    none.seed = seed; none.section = section;
    none.cls = -1; none.reject = OT_R_SHAPE;
    memset(place, 0, sizeof(*place));
    if (n != 4 && n != 8) return none;
    float ex[8], ez[8], len[8];
    for (int k = 0; k < n; ++k) {
        int j = (k + 1) % n;
        ex[k] = x[j] - x[k]; ez[k] = z[j] - z[k];
        len[k] = sqrtf(ex[k] * ex[k] + ez[k] * ez[k]);
        if (len[k] < 0.05f) return none;
        ex[k] /= len[k]; ez[k] /= len[k];
    }
    /* each face turns towards the building by the same angle, the way the next face of a rectangle runs: along
     * its inward normal (ez, -ex) */
    const float want = n == 4 ? 0.0f : 0.70710678f;
    for (int k = 0; k < n; ++k) {
        int j = (k + 1) % n;
        if (fabsf(ex[k] * ex[j] + ez[k] * ez[j] - want) > 0.02f || ex[j] * ez[k] - ez[j] * ex[k] < 0.2f) return none;
    }
    int f0 = 0, step = n / 4;
    if (n == 8) {
        /* the cuts: the shorter four, all alike */
        float even = len[0] + len[2] + len[4] + len[6], odd = len[1] + len[3] + len[5] + len[7];
        f0 = even >= odd ? 0 : 1;
        for (int k = 0; k < 4; ++k) if (fabsf(len[(f0 + 1 + 2 * k) & 7] - len[(f0 + 1) & 7]) > 0.05f) return none;
    }
    const float cut = n == 8 ? len[(f0 + 1) & 7] * 0.70710678f : 0.0f;
    if (fabsf(len[f0] - len[(f0 + 2 * step) % n]) > 0.05f || fabsf(len[(f0 + step) % n] - len[(f0 + 3 * step) % n]) > 0.05f) return none;
    place->face0 = f0;
    place->ex = ex[f0]; place->ez = ez[f0];
    place->nx = ez[f0]; place->nz = -ex[f0];
    place->ox = x[f0] - ex[f0] * cut; place->oz = z[f0] - ez[f0] * cut;
    const float a = len[f0] + 2.0f * cut, b = len[(f0 + step) % n] + 2.0f * cut;
    return otPlan(seed, section, (int)(a * 16.0f + 0.5f), (int)(b * 16.0f + 0.5f), (int)(cut * 16.0f + 0.5f));
}

/* --------------------------------------------------------------- a floor --- */

/* Each face's start, its way along and its way in, in the plate's frame. */
static void face_axes(const OfficeFloor *f, int face, float o[2], float e[2], float n[2]) {
    static const float E[4][2] = { { 1, 0 }, { 0, 1 }, { -1, 0 }, { 0, -1 } };
    o[0] = face == 1 || face == 2 ? f->a : 0.0f;
    o[1] = face == 2 || face == 3 ? f->b : 0.0f;
    e[0] = E[face][0]; e[1] = E[face][1];
    n[0] = E[(face + 1) & 3][0]; n[1] = E[(face + 1) & 3][1];
}

/* The module's frame on the plate: the inverse of the rules' map from the face to the module, then the face's place. */
static void tile_place(const OfficeFloor *f, OfficeTile *t) {
    float o[2], e[2], n[2];
    face_axes(f, t->face, o, e, n);
    const OtTile *q = &t->t;
    const float det = q->xu * q->zz - q->xz * q->zu;
    const float um = q->zz / det, uz = -q->xz / det, zm = -q->zu / det, zz = q->xu / det;   /* u, z from mx, mz */
    const float u0 = -(um * q->ox + uz * q->oz), z0 = -(zm * q->ox + zz * q->oz);
    t->px = o[0] + e[0] * u0 + n[0] * z0; t->pz = o[1] + e[1] * u0 + n[1] * z0;
    t->ax = e[0] * um + n[0] * zm; t->az = e[1] * um + n[1] * zm;
    t->bx = e[0] * uz + n[0] * zz; t->bz = e[1] * uz + n[1] * zz;
}

static void tile_put(OfficeFloor *f, OtTile t, int face, int state) {
    if (f->ntile >= OFFICE_MAX_TILES) return;
    OfficeTile *o = &f->tile[f->ntile++];
    o->t = t;
    o->face = face;
    o->state = otTileState(g_piece[t.piece], state);
    tile_place(f, o);
}

void office_floor(const OtPlate *p, int floorIdx, int state, OfficeFloor *f) {
    memset(f, 0, sizeof(*f));
    f->p = *p;
    f->floorIdx = floorIdx;
    f->state = state;
    f->open = otOpen(*p, floorIdx);
    f->a = (float)p->a16 / 16.0f; f->b = (float)p->b16 / 16.0f;
    f->d = (float)otRing16(p->cls) / 16.0f; f->cut = (float)p->cut16 / 16.0f;
    for (int v = 0; v < 4; ++v) tile_put(f, otCorner(*p, floorIdx, v, false), v, state);
    float t0 = 0.0f, t1 = 0.0f;
    for (int face = 0; face < 4; ++face) {
        const bool even = (face & 1) == 0;
        const int k = even ? p->ka : p->kb, lenq = (even ? p->a16 : p->b16) * 16, cq = (2 * otRing16(p->cls) + (even ? p->ea : p->eb)) * 8;
        for (int bay = 0; bay < k;) {
            int uq = cq + (int)(((float)bay + 0.5f) * (float)(lenq - 2 * cq) / (float)k);
            OtTile t = otTileAt(*p, floorIdx, face, uq);
            if (t.seen != OT_SEEN_BACK) tile_put(f, t, face, state);
            if (t.kind == OT_THROUGH && t.seen == OT_SEEN_FRONT) { t0 = t.lo; t1 = t.hi; }
            if (t.kind == OT_HALL) {
                float o[2], e[2], n[2], u = (t.lo + t.hi) * 0.5f, z = f->d - 0.6f;
                face_axes(f, face, o, e, n);
                f->hallX = o[0] + e[0] * u + n[0] * z; f->hallZ = o[1] + e[1] * u + n[1] * z;
            }
            bay = t.at + t.bays;
        }
    }
    /* what stands inside the ring: the core, and beside an open stretch the wall that ends it. The face the
     * stretch is measured along runs +x or +z, both from the origin. */
    const float d = f->d, len = p->longf ? f->b : f->a, wide = p->longf ? f->a : f->b;
    float lo[2] = { d, 0.0f }, hi[2] = { len - d, 0.0f };
    int n = 1;
    bool core0 = true;
    if (f->open) {
        n = 2;
        core0 = p->tSide == 1;
        hi[0] = t0; lo[1] = t1; hi[1] = len - d;
        if (core0) lo[1] = minf_(lo[1], len - d - 0.1f); else hi[0] = maxf_(hi[0], d + 0.1f);   /* no thinner than a partition */
        /* on face 1, u runs +z from (a, 0): the same way */
    }
    for (int i = 0; i < n; ++i) {
        OfficeBlock *b = &f->block[f->nblock++];
        b->core = i == 0 ? core0 : !core0;
        b->x0 = p->longf ? d : lo[i]; b->x1 = p->longf ? wide - d : hi[i];
        b->z0 = p->longf ? lo[i] : d; b->z1 = p->longf ? hi[i] : wide - d;
    }
}

void office_to_plate(const OfficeTile *t, float mx, float mz, float *x, float *z) {
    *x = t->px + t->ax * mx + t->bx * mz;
    *z = t->pz + t->az * mx + t->bz * mz;
}

FloorRect office_rect(const OfficeTile *t, float x0, float z0, float x1, float z1) {
    FloorRect r;
    float ax, az, bx, bz;
    office_to_plate(t, x0, z0, &ax, &az);
    office_to_plate(t, x1, z1, &bx, &bz);
    r.x0 = minf_(ax, bx); r.x1 = maxf_(ax, bx);
    r.z0 = minf_(az, bz); r.z1 = maxf_(az, bz);
    r.item = -1;
    return r;
}

static const FloorPlan *tile_plan(const OfficeTile *t) { return g_plan[g_piece[t->t.piece].module]; }

bool office_item_on(const OfficeTile *t, const FloorItem *it, float *shift) {
    const OtPiece *q = &g_piece[t->t.piece];
    const FloorPlan *P = g_plan[q->module];
    *shift = 0.0f;
    const float cx = (it->x0 + it->x1) * 0.5f, cz = (it->z0 + it->z1) * 0.5f;
    if (P->p.corner) return it->kind != FI_CORE && cx < P->W && cz < P->W;
    if (it->kind == FI_CORE && P->p.core == FLOOR_CORE_BACK) return false;
    *shift = -P->W * floorf((cx - q->x0) / P->W);
    return cx + *shift < q->x0 + q->w;
}

/* A point of the plate as a face sees it. */
static void to_face(const OfficeFloor *f, int face, float x, float z, float *u, float *depth) {
    float o[2], e[2], n[2];
    face_axes(f, face, o, e, n);
    *u = (x - o[0]) * e[0] + (z - o[1]) * e[1];
    *depth = (x - o[0]) * n[0] + (z - o[1]) * n[1];
}

bool office_owns(const OfficeFloor *f, const OfficeTile *t, float x, float z) {
    float u, in;
    to_face(f, t->face, x, z, &u, &in);
    if (t->t.kind == OT_CORNER) {
        const int before = (t->face + 3) & 3;
        const float back = (float)(2 * otRing16(f->p.cls) + ((before & 1) == 0 ? f->p.ea : f->p.eb)) / 32.0f;
        return (u < t->t.hi && in < f->d) || (u < f->d && in < back);
    }
    return u >= t->t.lo && u < t->t.hi && (t->t.kind == OT_THROUGH || in < f->d);
}

/* ------------------------------------------------------------- validation --- */

/* As floor_validate: aisles 0.8 m wide, and 0.7 to squeeze to a seat. A stretched tile's gaps fall anywhere on the
 * grid, so it is finer here and the radius half a cell short: 0.8 m always passes, and under 0.75 never does. */
#define CELL    0.05f
#define WALK_R  0.375f
#define REACH_R 0.325f
#define WALK_NEAR  0.75f  /* a through module's own walkways count as reached from this near, and one in WALK_MISS may not be */
#define REACH_NEAR 0.45f
#define WALK_MISS  10

static bool in_plate(const OfficeFloor *f, float x, float z, float r) {
    if (x < r || z < r || x > f->a - r || z > f->b - r) return false;
    if (f->cut <= 0.0f) return true;
    const float cx = minf_(x, f->a - x), cz = minf_(z, f->b - z);
    return cx + cz >= f->cut + r * 1.41421356f;
}

typedef struct Raster { uint8_t *c; int nx, nz; } Raster;

static void raster_rect(Raster *R, const FloorRect *s, float r) {
    int i0 = (int)floorf((s->x0 - r) / CELL), i1 = (int)ceilf((s->x1 + r) / CELL), j0 = (int)floorf((s->z0 - r) / CELL), j1 = (int)ceilf((s->z1 + r) / CELL);
    if (i0 < 0) i0 = 0;
    if (j0 < 0) j0 = 0;
    if (i1 > R->nx) i1 = R->nx;
    if (j1 > R->nz) j1 = R->nz;
    for (int j = j0; j < j1; ++j) {
        float z = ((float)j + 0.5f) * CELL;
        if (z < s->z0 - r || z > s->z1 + r) continue;
        for (int i = i0; i < i1; ++i) {
            float x = ((float)i + 0.5f) * CELL;
            if (x >= s->x0 - r && x <= s->x1 + r) R->c[(size_t)j * R->nx + i] = 1;
        }
    }
}

static void raster_floor(const OfficeFloor *f, const FloorRect *solid, int n, float r, Raster *R) {
    for (int j = 0; j < R->nz; ++j)
        for (int i = 0; i < R->nx; ++i) R->c[(size_t)j * R->nx + i] = !in_plate(f, ((float)i + 0.5f) * CELL, ((float)j + 0.5f) * CELL, r);
    for (int k = 0; k < n; ++k) raster_rect(R, &solid[k], r);
}

static int raster_flood(Raster *R, float x, float z) {
    int s = (int)(z / CELL) * R->nx + (int)(x / CELL), sp = 0, count = 0;
    if (R->c[s]) return 0;
    int *stack = malloc(sizeof(int) * (size_t)R->nx * R->nz);
    if (!stack) return 0;
    stack[sp++] = s;
    R->c[s] = 2;
    while (sp) {
        int c = stack[--sp], i = c % R->nx, j = c / R->nx;
        count++;
        const int nb[4] = { i > 0 ? c - 1 : -1, i < R->nx - 1 ? c + 1 : -1, j > 0 ? c - R->nx : -1, j < R->nz - 1 ? c + R->nx : -1 };
        for (int k = 0; k < 4; ++k) if (nb[k] >= 0 && !R->c[nb[k]]) { R->c[nb[k]] = 2; stack[sp++] = nb[k]; }
    }
    free(stack);
    return count;
}

static bool raster_near(const Raster *R, float x, float z, float within) {
    int rad = (int)ceilf(within / CELL), ic = (int)floorf(x / CELL), jc = (int)floorf(z / CELL);
    for (int j = jc - rad; j <= jc + rad; ++j)
        for (int i = ic - rad; i <= ic + rad; ++i)
            if (i >= 0 && j >= 0 && i < R->nx && j < R->nz && R->c[(size_t)j * R->nx + i] == 2) return true;
    return false;
}

/* Can a through piece, stretched by fx along the wall and fz into the building, be walked round? It stands between
 * the core, an aisle's half away (at the low end of the module's x, or right: at the high), and at its other end the
 * wall that shuts the stretch off, where by either glass it opens on a corner tile's half aisle. A little stricter
 * than the floor's own check (office_validate), so a stretch between those tried passes that. */
static bool through_ok(const FloorPlan *P, const OtPiece *q, float fx, float fz, bool right, uint8_t *cells, FloorRect *solid, int max) {
    const float W = (q->w + OT_LANE) * fx, D = P->p.D * fz, beside = 0.5f, arm = 4.4f;
    Raster R = { cells, (int)floorf((W + beside) / CELL), (int)floorf(D / CELL) };
    int n = 0, missed = 0, walks = 0;
    /* x from the core: the module's own way, or back along it */
#define FROM_CORE(MX) (right ? (q->x0 + q->w + OT_LANE - (MX)) * fx : ((MX) - q->x0 + OT_LANE) * fx)
    for (int i = 0; i < P->nsolid && n < max; ++i) {
        const FloorItem *it = &P->item[P->solid[i].item];
        float s = -P->W * floorf(((it->x0 + it->x1) * 0.5f - q->x0) / P->W);
        if ((it->x0 + it->x1) * 0.5f + s >= q->x0 + q->w) continue;
        const float a = FROM_CORE(P->solid[i].x0 + s), b = FROM_CORE(P->solid[i].x1 + s);
        FloorRect r = { minf_(a, b), P->solid[i].z0 * fz, maxf_(a, b), P->solid[i].z1 * fz, 0 };
        solid[n++] = r;
    }
    for (int pass = 0; pass < 2; ++pass) {
        const float r = pass ? REACH_R + 0.01f : WALK_R;
        for (int j = 0; j < R.nz; ++j)
            for (int i = 0; i < R.nx; ++i) {
                float x = ((float)i + 0.5f) * CELL, z = ((float)j + 0.5f) * CELL, end = z < arm - r || z > D - arm + r ? W + beside : W;
                R.c[(size_t)j * R.nx + i] = x < r || x > end - r || z < r || z > D - r;
            }
        for (int k = 0; k < n; ++k) raster_rect(&R, &solid[k], r);
        if (!raster_flood(&R, OT_LANE * fx, D * 0.5f)) return false;
        const FloorPoint *at = pass ? P->reach : P->walk;
        for (int i = 0; i < (pass ? P->nreach : P->nwalk); ++i) {
            float mx = at[i].x - P->W * floorf((at[i].x - q->x0) / P->W);
            if (mx > q->x0 + q->w) continue;
            bool near = raster_near(&R, FROM_CORE(mx), at[i].z * fz, pass ? REACH_NEAR - 0.05f : WALK_NEAR - 0.05f);
            if (pass && !near) return false;
            walks += !pass;
            missed += !near && !pass;
        }
        /* and into both corner tiles beyond it, where the narrowest ring's corridor turns */
        for (int side = 0; side < 2 && !pass; ++side) {
            bool out = false;
            for (float z = arm - 1.0f; z < arm; z += 0.25f) out = out || raster_near(&R, W + 0.05f, side ? D - z : z, 0.12f);
            if (!out) return false;
        }
    }
#undef FROM_CORE
    return missed * WALK_MISS <= walks;
}

/* How far a through piece can be stretched each way: at most a fifth into the building, as its impostor is, and
 * 12% along the wall; less where that would shut a way through it. False if it can't be used at all. */
static bool through_ranges(const FloorPlan *P, OtPiece *q) {
    enum { MAX = 1024, STEPS = 8 };
    const size_t side = (size_t)((P->W * 1.2f + 2.0f) / CELL) + 16, deep = (size_t)(P->p.D * 1.25f / CELL) + 16;
    uint8_t *cells = malloc(side * deep);
    FloorRect *solid = malloc(sizeof(FloorRect) * MAX);
    float x0 = 0.0f, z0 = 0.0f, z1 = 0.0f;
#define EITHER_WAY(FX, FZ) (through_ok(P, q, (FX), (FZ), false, cells, solid, MAX) && through_ok(P, q, (FX), (FZ), true, cells, solid, MAX))
    /* the narrowest first; then, that narrow, from its own depth each way until it fails */
    if (cells && solid) {
        for (int i = 0; i <= 6 && x0 == 0.0f; ++i) if (EITHER_WAY(0.88f + 0.02f * (float)i, 1.0f)) x0 = 0.88f + 0.02f * (float)i;
        if (x0 > 0.0f) {
            z0 = z1 = 1.0f;
            for (int i = 1; i <= STEPS; ++i) { float fz = 1.0f - (1.0f - 1.0f / 1.2f) * (float)i / STEPS; if (!EITHER_WAY(x0, fz)) break; z0 = fz; }
            for (int i = 1; i <= STEPS; ++i) { float fz = 1.0f + 0.2f * (float)i / STEPS; if (!EITHER_WAY(x0, fz)) break; z1 = fz; }
        }
    }
#undef EITHER_WAY
    free(cells); free(solid);
    if (x0 == 0.0f) return false;
    const float w = (q->w + OT_LANE) * 16.0f, d = P->p.D * 16.0f;
    q->wide0 = (int)ceilf(w * x0); q->wide1 = (int)floorf(w * 1.12f);
    q->deep0 = (int)ceilf(d * z0); q->deep1 = (int)floorf(d * z1);
    return true;
}

int office_desks(const OfficeFloor *f) {
    int n = 0;
    float s;
    for (int t = 0; t < f->ntile; ++t) {
        const FloorPlan *P = tile_plan(&f->tile[t]);
        for (int i = 0; i < P->nitem; ++i) n += P->item[i].kind == FI_DESK && office_item_on(&f->tile[t], &P->item[i], &s);
    }
    return n;
}

float office_ring_area(const OfficeFloor *f) {
    float area = f->a * f->b - 2.0f * f->cut * f->cut;
    for (int i = 0; i < f->nblock; ++i) area -= (f->block[i].x1 - f->block[i].x0) * (f->block[i].z1 - f->block[i].z0);
    return area;
}

#define FAIL(TAG, ...) do { if (tag) *tag = (TAG); if (why && whySize > 0) snprintf(why, (size_t)whySize, __VA_ARGS__); ok = false; goto done; } while (0)

bool office_validate(const OfficeFloor *f, int *tag, char *why, int whySize, uint8_t *mask) {
    enum { MAX = 4096 };
    bool ok = true;
    Raster R = { NULL, (int)floorf(f->a / CELL), (int)floorf(f->b / CELL) };
    FloorRect *solid = malloc(sizeof(FloorRect) * MAX);   /* item: the tile it belongs to, -1 the blocks */
    int n = 0;
    R.c = malloc((size_t)R.nx * R.nz);
    if (tag) *tag = OV_OK;
    if (!solid || !R.c) { free(solid); free(R.c); return false; }

    /* each point of the floor belongs to one tile, and every face that sees it finds that tile and the same place in it */
    for (float z = 0.13f; z < f->b; z += 0.37f)
        for (float x = 0.13f; x < f->a; x += 0.37f) {
            if (!in_plate(f, x, z, 0.02f)) continue;
            bool blocked = false;
            for (int k = 0; k < f->nblock; ++k) blocked = blocked || (x > f->block[k].x0 - 0.02f && x < f->block[k].x1 + 0.02f && z > f->block[k].z0 - 0.02f && z < f->block[k].z1 + 0.02f);
            if (blocked) continue;
            int owner = -1;
            for (int t = 0; t < f->ntile; ++t) {
                if (!office_owns(f, &f->tile[t], x, z)) continue;
                if (owner >= 0) FAIL(OV_OWNER, "tiles %d and %d both own (%.2f, %.2f)", owner, t, x, z);
                owner = t;
            }
            if (owner < 0) FAIL(OV_OWNER, "no tile owns (%.2f, %.2f)", x, z);
            const OfficeTile *T = &f->tile[owner];
            for (int face = 0; face < 4; ++face) {
                float u, in, bx, bz;
                to_face(f, face, x, z, &u, &in);
                /* the faces that look into the tile: its own, a corner's other, a through tile's far one */
                const bool sees = face == T->face || (T->t.kind == OT_CORNER && face == ((T->face + 3) & 3)) || (T->t.kind == OT_THROUGH && face == T->face + 2);
                if (!sees) continue;
                /* through the glass straight in front of the point, unless a corner's arm there is another tile's glass */
                OtTile q = otTileAt(f->p, f->floorIdx, face, (int)(u * 256.0f));
                if (u - q.lo < 0.01f || q.hi - u < 0.01f) continue;   /* on the line between two */
                if (T->t.kind == OT_CORNER && in >= f->d) continue;
                if (q.key != T->t.key || q.piece != T->t.piece) FAIL(OV_FACES, "face %d finds tile %d at (%.2f, %.2f), not %d", face, q.key, x, z, T->t.key);
                office_to_plate(T, q.ox + q.xu * u + q.xz * in, q.oz + q.zu * u + q.zz * in, &bx, &bz);
                if (fabsf(bx - x) > 0.01f || fabsf(bz - z) > 0.01f) FAIL(OV_FACES, "face %d puts (%.2f, %.2f) of tile %d at (%.2f, %.2f)", face, x, z, T->t.key, bx, bz);
            }
        }

    for (int k = 0; k < f->nblock; ++k) {
        FloorRect r = { f->block[k].x0, f->block[k].z0, f->block[k].x1, f->block[k].z1, -1 };
        solid[n++] = r;
    }
    int area = n;
    for (int t = 0; t < f->ntile; ++t) {
        const OfficeTile *T = &f->tile[t];
        const FloorPlan *P = tile_plan(T);
        for (int i = 0; i < P->nsolid; ++i) {
            const FloorItem *it = &P->item[P->solid[i].item];
            float s;
            if (!office_item_on(T, it, &s)) continue;
            FloorRect r = office_rect(T, P->solid[i].x0 + s, P->solid[i].z0, P->solid[i].x1 + s, P->solid[i].z1);
            r.item = t;
            if (n < MAX) solid[n++] = r;
            const float ax = minf_(r.x0, f->a - r.x1), az = minf_(r.z0, f->b - r.z1);
            if (f->cut > 0.0f && ax + az < f->cut) FAIL(OV_CUT, "tile %d stands in the cut corner at (%.1f, %.1f)", t, r.x0, r.z0);
        }
    }
    for (int a = 0; a < n; ++a)
        for (int b = a + 1 > area ? a + 1 : area; b < n; ++b) {
            if (solid[a].item == solid[b].item) continue;   /* a module's own were checked with it */
            float ox = minf_(solid[a].x1, solid[b].x1) - maxf_(solid[a].x0, solid[b].x0), oz = minf_(solid[a].z1, solid[b].z1) - maxf_(solid[a].z0, solid[b].z0);
            if (ox > 0.01f && oz > 0.01f)
                FAIL(OV_OVERLAP, "tiles %d and %d overlap by %.2f x %.2f m at (%.1f, %.1f)", solid[a].item, solid[b].item, ox, oz, solid[b].x0, solid[b].z0);
        }

    /* the way round: the corridor along the blocks, the aisles at the tiles' ends and the modules' own */
    raster_floor(f, solid, n, WALK_R, &R);
    if (!raster_flood(&R, f->hallX, f->hallZ)) FAIL(OV_AISLE, "nowhere to stand outside the lifts at (%.1f, %.1f)", f->hallX, f->hallZ);
    for (int t = 0; t < f->ntile; ++t) {
        const OfficeTile *T = &f->tile[t];
        const FloorPlan *P = tile_plan(T);
        const OtPiece *q = &g_piece[T->t.piece];
        const bool through = T->t.kind == OT_THROUGH;
        int missed = 0, walks = 0;
        for (int i = 0; i < P->nwalk; ++i) {
            float mx = P->walk[i].x, mz = P->walk[i].z, x, z;
            if (P->p.corner) { if (mx > P->W || mz > P->W) continue; }
            else { mx -= P->W * floorf((mx - q->x0) / P->W); if (mx > q->x0 + q->w) continue; }
            office_to_plate(T, mx, mz, &x, &z);
            walks++;
            if (raster_near(&R, x, z, through ? WALK_NEAR : 0.35f)) continue;
            missed++;
            if (!through) FAIL(OV_AISLE, "the way round is cut off at (%.1f, %.1f) in tile %d (%s)", x, z, t, FLOOR_CATALOGUE[q->module].name);
        }
        if (missed * WALK_MISS > walks) FAIL(OV_AISLE, "%d of the open stretch's %d walkway points are cut off (%s)", missed, walks, FLOOR_CATALOGUE[q->module].name);
    }

    /* every seat, door and room, from the lifts */
    raster_floor(f, solid, n, REACH_R, &R);
    int total = 0;
    for (size_t i = 0; i < (size_t)R.nx * R.nz; ++i) total += !R.c[i];
    int reached = raster_flood(&R, f->hallX, f->hallZ);
    for (int t = 0; t < f->ntile; ++t) {
        const OfficeTile *T = &f->tile[t];
        const FloorPlan *P = tile_plan(T);
        const OtPiece *q = &g_piece[T->t.piece];
        for (int i = 0; i < P->nreach; ++i) {
            float mx = P->reach[i].x, mz = P->reach[i].z, x, z;
            if (P->p.corner) { if (mx > P->W || mz > P->W) continue; }
            else { mx -= P->W * floorf((mx - q->x0) / P->W); if (mx > q->x0 + q->w) continue; }
            office_to_plate(T, mx, mz, &x, &z);
            if (!raster_near(&R, x, z, REACH_NEAR)) FAIL(OV_REACH, "no way from the lifts to (%.1f, %.1f) in tile %d (%s)", x, z, t, FLOOR_CATALOGUE[q->module].name);
        }
    }
    if (reached * 100 < total * 80) FAIL(OV_REACH, "only %d%% of the free floor can be walked to", reached * 100 / (total ? total : 1));

    /* it is an office: a desk for each 60 m2 of its floor at least */
    int desks = office_desks(f);
    if ((float)desks * 60.0f < office_ring_area(f)) FAIL(OV_DESKS, "only %d desks on %.0f square metres", desks, office_ring_area(f));
done:
    if (mask) memcpy(mask, R.c, (size_t)R.nx * R.nz);
    free(solid);
    free(R.c);
    return ok;
}
