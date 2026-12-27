#include "interior_internal.h"
#include "floor_plate.h"

/* ===========================================================================
 * Step 3, a tower's own core (explorable interiors, EI2; docs/explorable-interiors-target.md, "The lobby's core"):
 * where an office tower stands on the lobby and its floors are laid out round a core (building_core.c), the lobby
 * has that core and no other, at the same place. The lifts its floors open on come down in the same shafts, bank by
 * bank (EI9b1: building_lifts.c), with a hall before those of each wall; the core's stairs and risers fill the rest.
 * =========================================================================== */

#define LIFT_CELLS 5          /* = OFFICE_LIFT */
#define HALL_MIN   5          /* the least a hall is deep, cells */

/* The core on the grid: u along its hall side, v into it from the lifts' doors (v < 0: the hall). */
typedef struct CoreFrame { int i0, j0, i1, j1, W, D, md; } CoreFrame;
typedef struct UvRect { int u0, v0, u1, v1; } UvRect;

static void uv_cells(const CoreFrame *F, UvRect r, int *i0, int *j0, int *i1, int *j1) {
    switch (F->md) {
    case 0:  *i0 = F->i0 + r.u0; *i1 = F->i0 + r.u1; *j0 = F->j0 + r.v0; *j1 = F->j0 + r.v1; break;
    case 2:  *i0 = F->i0 + r.u0; *i1 = F->i0 + r.u1; *j0 = F->j1 - r.v1; *j1 = F->j1 - r.v0; break;
    case 3:  *j0 = F->j0 + r.u0; *j1 = F->j0 + r.u1; *i0 = F->i0 + r.v0; *i1 = F->i0 + r.v1; break;
    default: *j0 = F->j0 + r.u0; *j1 = F->j0 + r.u1; *i0 = F->i1 - r.v1; *i1 = F->i1 - r.v0; break;
    }
}

static UvRect uv_of(const CoreFrame *F, int i0, int j0, int i1, int j1) {
    switch (F->md) {
    case 0:  return (UvRect){ i0 - F->i0, j0 - F->j0, i1 - F->i0, j1 - F->j0 };
    case 2:  return (UvRect){ i0 - F->i0, F->j1 - j1, i1 - F->i0, F->j1 - j0 };
    case 3:  return (UvRect){ j0 - F->j0, i0 - F->i0, j1 - F->j0, i1 - F->i0 };
    default: return (UvRect){ j0 - F->j0, F->i1 - i1, j1 - F->j0, F->i1 - i0 };
    }
}

/* Is every cell of r on open floor nothing has claimed, with none of these flags? */
static int uv_free(const Gen *G, const CoreFrame *F, UvRect r, int flags) {
    const ILayout *L = G->L;
    int i0, j0, i1, j1;
    uv_cells(F, r, &i0, &j0, &i1, &j1);
    if (i0 < 0 || j0 < 0 || i1 > L->nx || j1 > L->nz) return 0;
    for (int j = j0; j < j1; ++j)
        for (int i = i0; i < i1; ++i) {
            const int c = IDX(L, i, j);
            if (L->occ[c] != IO_USABLE || L->own[c] != NONE || (L->flag[c] & flags)) return 0;
        }
    return 1;
}

static int uv_meet(UvRect a, UvRect b) { return a.u0 < b.u1 && b.u0 < a.u1 && a.v0 < b.v1 && b.v0 < a.v1; }

/* A door two cells wide in side s of r (0 its front, towards the hall; 1 its far u, 2 its back, 3 its near u), the
 * middle first: its first cell along the side, and the 1.5 m of clear floor it opens on, all in one of the nh halls or all out of them. */
static int uv_door(const Gen *G, const CoreFrame *F, UvRect r, int s, const UvRect *hall, int nh, int *at, UvRect *step) {
    const int len = (s & 1) ? r.v1 - r.v0 : r.u1 - r.u0, lo = (s & 1) ? r.v0 : r.u0, mid = (len - 2) / 2;
    for (int k = 0; k <= len; ++k) {
        const int o = mid + ((k & 1) ? (k + 1) / 2 : -(k / 2));
        if (o < 0 || o > len - 2) continue;
        UvRect f;
        if (s == 0)      { f.u0 = lo + o; f.u1 = f.u0 + 2; f.v1 = r.v0; f.v0 = f.v1 - 3; }
        else if (s == 2) { f.u0 = lo + o; f.u1 = f.u0 + 2; f.v0 = r.v1; f.v1 = f.v0 + 3; }
        else if (s == 1) { f.v0 = lo + o; f.v1 = f.v0 + 2; f.u0 = r.u1; f.u1 = f.u0 + 3; }
        else             { f.v0 = lo + o; f.v1 = f.v0 + 2; f.u1 = r.u0; f.u0 = f.u1 - 3; }
        const UvRect core = { 0, 0, F->W, F->D };
        if (uv_meet(f, core) || !uv_free(G, F, f, IF_EDGE)) continue;
        int across = 0;
        for (int h = 0; h < nh && !across; ++h) across = uv_meet(f, hall[h]) && !(f.u0 >= hall[h].u0 && f.u1 <= hall[h].u1 && f.v0 >= hall[h].v0 && f.v1 <= hall[h].v1);
        if (across) continue;
        int i0, j0, i1, j1;
        uv_cells(F, f, &i0, &j0, &i1, &j1);
        if (!core_reachable(G, 0, 0, 0, 0, i0, j0, i1, j1)) continue;
        *at = lo + o;
        *step = f;
        return 1;
    }
    return 0;
}

typedef struct CoreStair { UvRect r, step; int side, at; } CoreStair;

/* The best place for a stair: in the core clear of what is in it, else (out) against one of its sides, where the lobby
 * alone has it. Big before small, away from the lifts' row where the core is deep enough for both, its door on the hall. */
static int put_stair(Gen *G, const CoreFrame *F, const UvRect *in, int nin, const UvRect *hall, int nh, int out, CoreStair *best) {
    static const int8_t SIZE[6][2] = { { 11, 7 }, { 7, 11 }, { 11, 6 }, { 6, 11 }, { 10, 5 }, { 5, 10 } };
    static const float SIDE[4] = { 0.0f, 1.5f, 2.0f, 1.5f };
    float least = 1e9f;
    for (int k = 0; k < 6; ++k) {
        const int du = SIZE[k][0], dv = SIZE[k][1];
        if (least < (float)(k / 2) * 3.0f - 3.0f) break;   /* nothing smaller will be better */
        for (int v0 = 0; v0 <= (out ? F->D : F->D - dv); ++v0)
            for (int u0 = out ? -du : 0; u0 <= (out ? F->W : F->W - du); ++u0) {
                const UvRect r = { u0, v0, u0 + du, v0 + dv }, core = { 0, 0, F->W, F->D };
                if (out) {   /* flush against a side for two metres of it */
                    const int beside = (r.u1 == 0 || r.u0 == F->W) && minf((float)r.v1, (float)F->D) - r.v0 >= 4.0f, behind = r.v0 == F->D && minf((float)r.u1, (float)F->W) - maxf((float)r.u0, 0.0f) >= 4.0f;
                    if (uv_meet(r, core) || (!beside && !behind)) continue;
                    if (!uv_free(G, F, r, IF_EDGE | IF_VOID | IF_ENTRY | IF_DOORCLEAR)) continue;
                }
                int clash = 0;
                for (int q = 0; q < nin && !clash; ++q) clash = uv_meet(r, in[q]);
                for (int q = 0; q < nh && !clash; ++q) clash = uv_meet(r, hall[q]);
                if (clash) continue;
                float s = (float)(k / 2) * 3.0f + (r.v0 < LIFT_CELLS && F->D >= LIFT_CELLS + dv ? 5.0f : 0.0f) + 0.02f * (float)v0;
                s += u0 == 0 || r.u1 == F->W ? 0.0f : 1.0f;      /* at an end, so the rest is one piece */
                s += r.v1 == F->D || r.v0 == 0 ? 0.0f : 1.0f;
                s += 0.01f * (float)(G->stairSide ? u0 : F->W - r.u1);
                if (s >= least) continue;
                CoreStair t;
                float add = 1e9f;
                for (int side = 0; side < 4; ++side) {
                    if (s + SIDE[side] >= least || SIDE[side] >= add) continue;
                    if (!uv_door(G, F, r, side, hall, nh, &t.at, &t.step)) continue;
                    t.r = r; t.side = side;
                    add = SIDE[side];
                    *best = t;
                    least = s + add;
                    s = least - add;
                }
            }
    }
    return least < 1e9f;
}

static void uv_add_door(Gen *G, const CoreFrame *F, int kind, UvRect r, int side, int at, int a, int b, float shift) {
    /* the wall's line, and which way u and v run on the grid */
    int i0, j0, i1, j1;
    UvRect e = r;
    if (side & 1) { e.v0 = at; e.v1 = at + 2; e.u0 = side == 1 ? r.u1 - 1 : r.u0; e.u1 = e.u0 + 1; }
    else          { e.u0 = at; e.u1 = at + 2; e.v0 = side == 2 ? r.v1 - 1 : r.v0; e.v1 = e.v0 + 1; }
    uv_cells(F, e, &i0, &j0, &i1, &j1);
    const int alongX = i1 - i0 == 2;
    const int uAxis = !(side & 1);
    int hi;   /* does the door look out of the cells' high side? */
    if (uAxis) hi = (F->md == 0 || F->md == 3) ? side == 2 : side == 0;
    else       hi = side == 1;
    const int d = alongX ? add_door(G, kind, 0, hi ? j1 : j0, i0, 2, a, b) : add_door(G, kind, 1, hi ? i1 : i0, j0, 2, a, b);
    if (d < 0) return;
    G->L->door[d].shift = shift;
    if (kind == ID_STAIR) mark_door_clear(G, &G->L->door[d], 3);
}

/* The entrance's drum gives way to doors that slide where a tower's core stands too close behind it (the entrance's middle,
 * outward normal and width in the building's frame). */
void core_clears_door(Gen *G, float cx, float cz, float nx, float nz, float w, int q) {
    ILayout *L = G->L;
    if (L->entryDoor != IE_REVOLVE || interior_door_reach(IE_SLIDE, 4, w) > G->entryRoom) return;
    float x, z, ox, oz;
    quarter_turn(4 - q, cx, cz, &x, &z);
    quarter_turn(4 - q, nx, nz, &ox, &oz);
    const float deep = w + IE_DRUM_GAP + 1.6f + 0.5f * CELL, wide = interior_door_reach(IE_REVOLVE, L->entryLeaves, w) + 0.4f + 0.5f * CELL;
    for (int k = 0; k < G->nfixed; ++k) {
        float in = 1e9f, a0 = 1e9f, a1 = -1e9f;
        for (int e = 0; e < 4; ++e) {
            const float dx = G->fixed[k].x[e] - x, dz = G->fixed[k].z[e] - z, a = dz * ox - dx * oz;
            in = minf(in, -(dx * ox + dz * oz)); a0 = minf(a0, a); a1 = maxf(a1, a);
        }
        if (in > deep || a0 > wide || a1 < -wide) continue;
        L->entryDoor = G->entryDoor = IE_SLIDE; L->entryLeaves = G->entryLeaves = 4;
        blog_printf(G->log, "  info: entrance: telescopic sliding doors instead, clear of the tower's core\n");
        return;
    }
}

/* Does the entrance need cell c, seen from it, more than a core that can't move? Its doors' parts and a landing 2.3 m deep
 * (the first 3 m and more, IF_ENTRY, are kept clear of what can go elsewhere). */
static int entry_needs(const Gen *G, int i, int j) {
    const ILayout *L = G->L;
    const SDoor *e = &G->entry;
    const float dx = ccx(L, i) - e->x, dz = ccz(L, j) - e->z, in = -(dx * e->nx + dz * e->nz), along = fabsf(dx * -e->nz + dz * e->nx);
    if (in < 2.3f && along < 0.5f * e->w + 1.0f) return 1;
    if (L->entryDoor == IE_REVOLVE) return in < e->w + IE_DRUM_GAP + 1.25f && along < interior_door_reach(IE_REVOLVE, L->entryLeaves, e->w) + 0.4f;
    return L->entryDoor == IE_SLIDE && in < 1.0f && along < interior_door_reach(IE_SLIDE, L->entryLeaves, e->w) + 0.4f;
}

/* The lifts of one wall of the core: its own frame, its shafts (in it) with each one's doors along the wall, and its hall. */
typedef struct CoreWall { CoreFrame F; int n; UvRect shaft[IN_HALL_LIFTS], hall; float at[IN_HALL_LIFTS]; int bank[IN_HALL_LIFTS]; } CoreWall;

static float wall_org(const ILayout *L, const CoreFrame *F) { return F->md == 0 || F->md == 2 ? L->gx0 + (float)F->i0 * CELL : L->gz0 + (float)F->j0 * CELL; }

/* Bank b's shafts in wall W, clear of the n taken (cells): as near its doors as the grid has them, a cell to either side or a cell less deep if a
 * neighbour's take that. 0 if they won't go. */
static int put_shafts(const Gen *G, CoreWall *W, const TowerBank *b, int (*taken)[4], int *n) {
    static const int8_t TRY[6][2] = { { 0, 0 }, { 0, 1 }, { -1, 0 }, { 1, 0 }, { -1, 1 }, { 1, 1 } };
    const ILayout *L = G->L;
    const CoreFrame *F = &W->F;
    const float *la = F->md == 0 || F->md == 2 ? b->x : b->z, org = wall_org(L, F);
    const int wide = b->lifts * LIFT_CELLS, near_ = (int)floorf((0.5f * (la[0] + la[b->lifts - 1]) - org) / CELL - 0.5f * (float)wide + 0.5f);
    if (F->D < LIFT_CELLS || W->n + b->lifts > IN_HALL_LIFTS) return 0;
    for (int t = 0; t < 6; ++t) {
        const int u = near_ + TRY[t][0], deep = LIFT_CELLS - TRY[t][1];
        if (u < 0 || u + wide > F->W) continue;
        int ok = 1, c[2][4];
        for (int k = 0; k < b->lifts && ok; ++k) {
            const UvRect r = { u + k * LIFT_CELLS, 0, u + (k + 1) * LIFT_CELLS, deep };
            uv_cells(F, r, &c[k][0], &c[k][1], &c[k][2], &c[k][3]);
            for (int q = 0; q < *n && ok; ++q) ok = !(c[k][0] < taken[q][2] && taken[q][0] < c[k][2] && c[k][1] < taken[q][3] && taken[q][1] < c[k][3]);
            for (int j = c[k][1]; j < c[k][3] && ok; ++j) for (int i = c[k][0]; i < c[k][2] && ok; ++i) ok = usable(L, i, j);
        }
        if (!ok) continue;
        for (int k = 0; k < b->lifts; ++k) {
            memcpy(taken[(*n)++], c[k], sizeof(c[k]));
            W->shaft[W->n] = (UvRect){ u + k * LIFT_CELLS, 0, u + (k + 1) * LIFT_CELLS, deep };
            W->at[W->n] = la[k]; W->bank[W->n] = b->bank;
            W->n++;
        }
        return 1;
    }
    return 0;
}

/* The hall before a wall's lifts, from the first to the last of them. 0 if there is no room for one. */
static int put_hall(const Gen *G, CoreWall *W) {
    int lo = W->shaft[0].u0, hi = W->shaft[0].u1, avail = 0;
    for (int k = 1; k < W->n; ++k) { lo = W->shaft[k].u0 < lo ? W->shaft[k].u0 : lo; hi = W->shaft[k].u1 > hi ? W->shaft[k].u1 : hi; }
    while (avail < 40 && uv_free(G, &W->F, (UvRect){ lo, -avail - 1, hi, -avail }, IF_EDGE)) avail++;
    if (avail < HALL_MIN) return 0;
    const int most = G->gates && G->attempt ? HALL_MIN : G->attempt >= 2 ? 6 : G->hallD;
    int deep = W->F.md == 0 && avail < most + 6 ? avail - 6 : avail;   /* leave a vestibule its room if the entrance is across from them */
    deep = deep > most ? most : deep < HALL_MIN ? HALL_MIN : deep;
    W->hall = (UvRect){ lo, -deep, hi, 0 };
    return 1;
}

int place_tower_core(Gen *G, int ci) {
    ILayout *L = G->L;
    const BCore *C = &G->fixed[ci];
    for (int k = 0; k < 4; ++k)   /* its corners, a hair in */
        if (!bfoot_contains(&L->foot, 0.99f * C->x[k] + 0.01f * C->x[(k + 2) & 3], 0.99f * C->z[k] + 0.01f * C->z[(k + 2) & 3])) return fail(G, "the tower's core stands past the lobby");
    float x0 = 1e9f, z0 = 1e9f, x1 = -1e9f, z1 = -1e9f;
    for (int k = 0; k < 4; ++k) { x0 = minf(x0, C->x[k]); x1 = maxf(x1, C->x[k]); z0 = minf(z0, C->z[k]); z1 = maxf(z1, C->z[k]); }
#define LINE(V, G0_) ((int)floorf(((V) - (G0_)) / CELL + 0.5f))
    const int i0_ = LINE(x0, L->gx0), i1_ = LINE(x1, L->gx0), j0_ = LINE(z0, L->gz0), j1_ = LINE(z1, L->gz0);
#undef LINE
    /* nothing of it where the entrance opens; its outer cells may lie partly past a face it stands against */
    for (int j = j0_; j < j1_; ++j)
        for (int i = i0_; i < i1_; ++i) {
            if (!usable(L, i, j)) continue;
            const int c = IDX(L, i, j);
            if (L->own[c] != NONE || ((L->flag[c] & IF_ENTRY) && entry_needs(G, i, j))) return fail(G, "the tower's core stands in the entrance's way");
        }

    /* the lifts of each bank, wall by wall, the first bank's wall first */
    static const char *DIRS[] = { "front", "right", "rear", "left" };
    CoreWall wall[4];
    int nw = 0, taken[4 * 2][4], ntaken = 0;
    for (int b = 0; b < G->nfixedBank[ci] && (b == 0 || !G->oneBank); ++b) {
        const TowerBank *B = &G->fixedBank[ci][b];
        const int md = fabsf(B->nx) > fabsf(B->nz) ? (B->nx > 0.0f ? 1 : 3) : (B->nz > 0.0f ? 2 : 0);
        int w = 0;
        while (w < nw && wall[w].F.md != md) w++;
        CoreWall W;
        if (w < nw) W = wall[w];
        else {
            memset(&W, 0, sizeof(W));
            W.F.md = md; W.F.i0 = i0_; W.F.i1 = i1_; W.F.j0 = j0_; W.F.j1 = j1_;
            W.F.W = md == 0 || md == 2 ? i1_ - i0_ : j1_ - j0_;
            W.F.D = md == 0 || md == 2 ? j1_ - j0_ : i1_ - i0_;
        }
        const int was = ntaken;
        const char *why = !put_shafts(G, &W, B, taken, &ntaken) ? "the tower's lifts stand past its core" : !put_hall(G, &W) ? "no room for a hall before the tower's lifts" : NULL;
        if (!why && w == nw && b) {
            int a0, a1, a2, a3;
            uv_cells(&W.F, W.hall, &a0, &a1, &a2, &a3);
            if (!core_reachable(G, i0_, j0_, i1_, j1_, a0, a1, a2, a3)) why = "no way from the entrance to the tower's lifts";
        }
        if (why) {
            ntaken = was;
            if (!b) return fail(G, "%s", why);
            alog(G, "  simplify: bank %d left out: %s\n", B->bank, why);
            continue;
        }
        wall[w] = W;
        if (w == nw) nw++;
    }

    /* the stairs, clear of the shafts and the halls, in the first wall's frame */
    const CoreFrame F = wall[0].F;
    UvRect part[4 * 2 + 2], hall[4];
    int np = 0, nstair = 0;
    for (int k = 0; k < ntaken; ++k) part[np++] = uv_of(&F, taken[k][0], taken[k][1], taken[k][2], taken[k][3]);
    for (int w = 0; w < nw; ++w) {
        int a, b, c, d;
        uv_cells(&wall[w].F, wall[w].hall, &a, &b, &c, &d);
        hall[w] = uv_of(&F, a, b, c, d);
    }
    CoreStair st[2];
    const int wantStairs = G->attempt >= 3 ? 1 : G->stairs;
    for (int k = 0; k < wantStairs; ++k) {
        if (!put_stair(G, &F, part, np, hall, nw, 0, &st[nstair])) break;
        part[np++] = st[nstair++].r;
    }
    if (!nstair) {
        if (!put_stair(G, &F, part, np, hall, nw, 1, &st[0])) return fail(G, "no place for a stair by the tower's core");
        nstair = 1;
        part[np++] = st[0].r;
    }

    /* claim it: what it is made of first, so the ways to its doors are judged round it */
    const int c0 = L->ncore;
    if (c0 + nw > IN_MAX_CORE) return fail(G, "too many lift halls");
    int reg[4][IN_HALL_LIFTS], stairReg[2];
    char by[24];
    snprintf(by, sizeof(by), "core %d", ci);
    for (int w = 0; w < nw; ++w) {
        ICore *K = &L->core[L->ncore++];
        memset(K, 0, sizeof(*K));
        K->x0 = (int16_t)(i0_ < 0 ? 0 : i0_); K->z0 = (int16_t)(j0_ < 0 ? 0 : j0_);
        K->x1 = (int16_t)(i1_ > L->nx ? L->nx : i1_); K->z1 = (int16_t)(j1_ > L->nz ? L->nz : j1_);
        K->lifts = K->shown = (uint8_t)wall[w].n; K->stairs = (uint8_t)(w ? 0 : nstair); K->mouth = (uint8_t)wall[w].F.md;
        K->hall = K->secure = -1;
        K->section = (int16_t)G->fixedSec[ci]; K->of = (int16_t)c0;
        if (!w) absorb_columns(G, K->x0, K->z0, K->x1, K->z1, by);
        for (int k = 0; k < wall[w].n; ++k) {
            int a, b, c, d;
            uv_cells(&wall[w].F, wall[w].shaft[k], &a, &b, &c, &d);
            if ((reg[w][k] = add_region(G, IR_LIFT, c0 + w)) < 0) return fail(G, "too many regions");
            claim_rect(G, reg[w][k], a, b, c, d);
            K->bank[k] = (uint8_t)wall[w].bank[k];
        }
    }
    for (int k = 0; k < nstair; ++k) {
        int a, b, c, d;
        uv_cells(&F, st[k].r, &a, &b, &c, &d);
        absorb_columns(G, a, b, c, d, by);
        if ((stairReg[k] = add_region(G, IR_STAIR, c0)) < 0) return fail(G, "too many regions");
        claim_rect(G, stairReg[k], a, b, c, d);
    }
    int riser = -1;
    for (int j = L->core[c0].z0; j < L->core[c0].z1; ++j)
        for (int i = L->core[c0].x0; i < L->core[c0].x1; ++i) {
            if (!usable(L, i, j) || L->own[IDX(L, i, j)] != NONE) continue;
            if (riser < 0 && (riser = add_region(G, IR_RISER, c0)) < 0) return fail(G, "too many regions");
            L->own[IDX(L, i, j)] = (uint8_t)riser;
        }
    for (int w = 0; w < nw; ++w) {
        int a, b, c, d;
        uv_cells(&wall[w].F, wall[w].hall, &a, &b, &c, &d);
        if (!core_reachable(G, 0, 0, 0, 0, a, b, c, d)) return fail(G, "no way from the entrance to the tower's lifts");
    }
    for (int k = 0; k < nstair; ++k) {
        int a, b, c, d;
        uv_cells(&F, st[k].step, &a, &b, &c, &d);
        if (!core_reachable(G, 0, 0, 0, 0, a, b, c, d)) return fail(G, "no way from the entrance to the tower's stair");
    }
    for (int w = 0; w < nw; ++w) {
        const CoreFrame *Fw = &wall[w].F;
        ICore *K = &L->core[c0 + w];
        int a0, b0, a1, b1;
        const int h = add_region(G, IR_HALL, c0 + w);
        if (h < 0) return fail(G, "too many regions");
        uv_cells(Fw, wall[w].hall, &a0, &b0, &a1, &b1);
        snprintf(by, sizeof(by), "lift hall %d", c0 + w);
        absorb_columns(G, a0, b0, a1, b1, by);
        claim_rect(G, h, a0, b0, a1, b1);
        K->hall = (int16_t)h;
        /* nothing stands in it, nor in the first two metres of any way in */
        for (int s = 0; s < 4; ++s) {
            UvRect a = wall[w].hall;
            if (s == 0) { a.v0 -= 4; } else if (s == 1) { a.u1 += 3; } else if (s == 2) { a.u0 -= 3; }
            uv_cells(Fw, a, &a0, &b0, &a1, &b1);
            for (int j = b0; j < b1; ++j)
                for (int i = a0; i < a1; ++i) {
                    if (!usable(L, i, j) || (L->own[IDX(L, i, j)] != NONE && L->own[IDX(L, i, j)] != h)) continue;
                    if (L->flag[IDX(L, i, j)] & IF_COLUMN) continue;
                    L->flag[IDX(L, i, j)] |= IF_APPROACH;
                }
        }
        /* the lifts' doors where the floors have them: just there on the grid's own lines, else within a cell of it */
        const int alongX = Fw->md == 0 || Fw->md == 2;
        const float line = (alongX ? L->gz0 + (float)(Fw->md == 2 ? j1_ : j0_) * CELL : L->gx0 + (float)(Fw->md == 1 ? i1_ : i0_) * CELL);
        for (int k = 0; k < wall[w].n; ++k) {
            const int at = wall[w].shaft[k].u0 + 1;
            const float mid = wall_org(L, Fw) + (float)(at + 1) * CELL, shift = clampf(wall[w].at[k] - mid, -0.05f, 0.55f);   /* (0.25 is its shaft's middle, which the car must keep near) */
            uv_add_door(G, Fw, ID_LIFT, wall[w].shaft[k], 0, at, h, reg[w][k], shift);
            K->lx[k] = alongX ? mid + shift : line; K->lz[k] = alongX ? line : mid + shift;
        }
        alog(G, "  info: hall %d: %d lift%s of the tower's core, %.1f m deep, opening to the %s\n", c0 + w, wall[w].n, wall[w].n == 1 ? "" : "s", -(float)wall[w].hall.v0 * CELL, DIRS[Fw->md]);
    }
    for (int k = 0; k < nstair; ++k) {
        int a, b, c, d;
        uv_cells(&F, st[k].step, &a, &b, &c, &d);
        const int o = L->own[IDX(L, a, b)];
        uv_add_door(G, &F, ID_STAIR, st[k].r, st[k].side, st[k].at, o != NONE && L->reg[o].type == IR_HALL ? o : 0, stairReg[k], 0.0f);
    }
    alog(G, "  info: core %d: the tower's (section %d), %.1f x %.1f m, %d lifts in %d wall%s, %d stair%s\n", ci, G->fixedSec[ci],
         (float)F.W * CELL, (float)F.D * CELL, ntaken, nw, nw == 1 ? "" : "s", nstair, nstair == 1 ? "" : "s");
    return 1;
}

/* The towers whose cores the lobby is to have, in the planning frame. */
void find_tower_cores(Gen *G, int q) {
    int sec[IN_MAX_TOWER];
    G->nfixed = 0;
    if (G->grammar != IG_OFFICE) return;
    const int n = bgen_ground_cores(G->g, G->si, sec, IN_MAX_TOWER);
    for (int k = 0; k < n; ++k) {
        BCore c, *f = &G->fixed[G->nfixed];
        const BBank *bank[4];
        const int nb = bsec_banks(G->g, sec[k], bank, 4);
        if (!nb || !bsec_core(G->g, sec[k], &c)) continue;
        if (minf(fabsf(c.nx), fabsf(c.nz)) > 0.01f) continue;   /* turned against the lobby's grid */
        *f = c;
        for (int i = 0; i < 4; ++i) quarter_turn(4 - q, c.x[i], c.z[i], &f->x[i], &f->z[i]);
        for (int b = 0; b < nb; ++b) {
            const BHall *h = &bank[b]->hall;
            TowerBank *t = &G->fixedBank[G->nfixed][b];
            t->bank = b; t->lifts = h->lifts;
            for (int i = 0; i < h->lifts; ++i) quarter_turn(4 - q, h->x[i], h->z[i], &t->x[i], &t->z[i]);
            quarter_turn(4 - q, h->nx, h->nz, &t->nx, &t->nz);
            /* low to high along their wall, as their shafts are laid out (put_shafts): turned half round they come the other
             * way, and each door would stand in the other's shaft */
            const float *la = fabsf(t->nx) > fabsf(t->nz) ? t->z : t->x;
            if (t->lifts == 2 && la[0] > la[1]) {
                const float x = t->x[0], z = t->z[0];
                t->x[0] = t->x[1]; t->z[0] = t->z[1];
                t->x[1] = x; t->z[1] = z;
            }
        }
        G->nfixedBank[G->nfixed] = nb;
        G->fixedSec[G->nfixed++] = sec[k];
    }
}

/* How far to move the grid back from the footprint's corner so that the first bank of the first tower's lifts stands on its lines: the wall
 * their doors are in, and the middle of the pair or of the one. */
void core_grid_phase(const Gen *G, float x0, float z0, float *px, float *pz) {
    *px = *pz = 0.0f;
    if (!G->nfixed) return;
    const TowerBank *c = &G->fixedBank[0][0];
    const float half = c->lifts == 1 ? 0.5f * (float)LIFT_CELLS * CELL : 0.0f;
    float x = 0.5f * (c->x[0] + c->x[c->lifts - 1]), z = 0.5f * (c->z[0] + c->z[c->lifts - 1]);
    if (fabsf(c->nx) > fabsf(c->nz)) z -= half; else x -= half;
    const float fx = (x - x0) / CELL, fz = (z - z0) / CELL;
    *px = (ceilf(fx - 1e-3f) - fx) * CELL;
    *pz = (ceilf(fz - 1e-3f) - fz) * CELL;
}
