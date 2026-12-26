#include "interior_internal.h"
#include "floor_plate.h"

/* ===========================================================================
 * Step 3, a tower's own core (explorable interiors, EI2; docs/explorable-interiors-target.md, "The lobby's core"):
 * where an office tower stands on the lobby and its floors are laid out round a core (building_core.c), the lobby
 * has that core and no other, at the same place. The lifts its floors open on come down in the same shafts, and
 * the hall lies before them; the core's stairs, more lifts (for floors that show none) and risers fill the rest.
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
 * middle first: its first cell along the side, and the 1.5 m of clear floor it opens on. */
static int uv_door(const Gen *G, const CoreFrame *F, UvRect r, int s, int *at, UvRect *step) {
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
static int put_stair(Gen *G, const CoreFrame *F, const UvRect *in, int nin, int out, CoreStair *best) {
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
                    if (!uv_door(G, F, r, side, &t.at, &t.step)) continue;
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

int place_tower_core(Gen *G, int ci) {
    ILayout *L = G->L;
    const BCore *C = &G->fixed[ci];
    CoreFrame F;
    F.md = fabsf(C->nx) > fabsf(C->nz) ? (C->nx > 0.0f ? 1 : 3) : (C->nz > 0.0f ? 2 : 0);
    for (int k = 0; k < 4; ++k)   /* its corners, a hair in */
        if (!bfoot_contains(&L->foot, 0.99f * C->x[k] + 0.01f * C->x[(k + 2) & 3], 0.99f * C->z[k] + 0.01f * C->z[(k + 2) & 3])) return fail(G, "the tower's core stands past the lobby");
    float x0 = 1e9f, z0 = 1e9f, x1 = -1e9f, z1 = -1e9f;
    for (int k = 0; k < 4; ++k) { x0 = minf(x0, C->x[k]); x1 = maxf(x1, C->x[k]); z0 = minf(z0, C->z[k]); z1 = maxf(z1, C->z[k]); }
#define LINE(V, G0_) ((int)floorf(((V) - (G0_)) / CELL + 0.5f))
    F.i0 = LINE(x0, L->gx0); F.i1 = LINE(x1, L->gx0); F.j0 = LINE(z0, L->gz0); F.j1 = LINE(z1, L->gz0);
#undef LINE
    const int alongX = F.md == 0 || F.md == 2;
    F.W = alongX ? F.i1 - F.i0 : F.j1 - F.j0;
    F.D = alongX ? F.j1 - F.j0 : F.i1 - F.i0;
    /* nothing of it where the entrance opens; its outer cells may lie partly past a face it stands against */
    for (int j = F.j0; j < F.j1; ++j)
        for (int i = F.i0; i < F.i1; ++i) {
            if (!usable(L, i, j)) continue;
            const int c = IDX(L, i, j);
            if (L->own[c] != NONE || ((L->flag[c] & IF_ENTRY) && entry_needs(G, i, j))) return fail(G, "the tower's core stands in the entrance's way");
        }

    /* the lifts the floors open on: the middle of their bank as near as the grid has it, their doors where they are */
    const int nf = C->lifts;
    const float *la = alongX ? C->lx : C->lz;
    const float mid = 0.5f * (la[0] + la[nf - 1]), org = alongX ? L->gx0 + (float)F.i0 * CELL : L->gz0 + (float)F.j0 * CELL;
    const int bank = (int)floorf((mid - org) / CELL - 0.5f * (float)(nf * LIFT_CELLS) + 0.5f);
    if (bank < 0 || bank + nf * LIFT_CELLS > F.W || F.D < LIFT_CELLS) return fail(G, "the tower's lifts stand past its core");
    UvRect part[2 + 8 + 2];
    int np = 0, nlift = 0, nstair = 0;
    for (int k = 0; k < nf; ++k, ++nlift) part[np++] = (UvRect){ bank + k * LIFT_CELLS, 0, bank + (k + 1) * LIFT_CELLS, LIFT_CELLS };
    for (int k = 0; k < np; ++k) {
        int i0, j0, i1, j1;
        uv_cells(&F, part[k], &i0, &j0, &i1, &j1);
        for (int j = j0; j < j1; ++j) for (int i = i0; i < i1; ++i) if (!usable(L, i, j)) return fail(G, "the tower's lifts stand past the lobby");
    }
    /* the hall before them, all it can have now, which the stairs keep clear of */
    int deep = 0;
    while (deep < 40 && uv_free(G, &F, (UvRect){ bank, -deep - 1, bank + nf * LIFT_CELLS, -deep }, IF_EDGE)) deep++;
    if (deep < HALL_MIN) return fail(G, "no room for a hall before the tower's lifts (%.1f m)", (float)deep * CELL);

    CoreStair st[2];
    const int wantStairs = G->attempt >= 3 ? 1 : G->stairs;
    for (int k = 0; k < wantStairs; ++k) {
        if (!put_stair(G, &F, part, np, 0, &st[nstair])) break;
        part[np++] = st[nstair++].r;
    }
    if (!nstair) {
        if (!put_stair(G, &F, part, np, 1, &st[0])) return fail(G, "no place for a stair by the tower's core");
        nstair = 1;
        part[np++] = st[0].r;
    }
    /* more lifts along the same wall, for the floors they alone serve */
    int lo = bank, hi = bank + nf * LIFT_CELLS;
    for (int tries = 0, side = G->stairSide; nlift < G->lifts && nlift < 8 && tries < 2; side ^= 1) {
        const UvRect r = side ? (UvRect){ hi, 0, hi + LIFT_CELLS, LIFT_CELLS } : (UvRect){ lo - LIFT_CELLS, 0, lo, LIFT_CELLS };
        int ok = r.u0 >= 0 && r.u1 <= F.W && uv_free(G, &F, r, 0) && uv_free(G, &F, (UvRect){ r.u0, -HALL_MIN, r.u1, 0 }, IF_EDGE);
        for (int q = 0; q < np && ok; ++q) ok = !uv_meet(r, part[q]);
        if (!ok) { tries++; continue; }
        tries = 0;
        part[np++] = r;
        nlift++;
        if (side) hi = r.u1; else lo = r.u0;
    }
    deep = 0;
    const int most = G->attempt >= 2 ? 6 : G->hallD;
    int avail = 0;
    while (avail < 40 && uv_free(G, &F, (UvRect){ lo, -avail - 1, hi, -avail }, IF_EDGE)) avail++;
    deep = F.md == 0 && avail < most + 6 ? avail - 6 : avail;   /* leave a vestibule its room if the entrance is across from them */
    deep = deep > most ? most : deep < HALL_MIN ? HALL_MIN : deep;
    const UvRect hall = { lo, -deep, hi, 0 };
    int i0, j0, i1, j1;
    uv_cells(&F, hall, &i0, &j0, &i1, &j1);

    /* claim it: what it is made of first, so the ways to its doors are judged round it */
    ICore *K = &L->core[L->ncore++];
    memset(K, 0, sizeof(*K));
    K->x0 = (int16_t)(F.i0 < 0 ? 0 : F.i0); K->z0 = (int16_t)(F.j0 < 0 ? 0 : F.j0);
    K->x1 = (int16_t)(F.i1 > L->nx ? L->nx : F.i1); K->z1 = (int16_t)(F.j1 > L->nz ? L->nz : F.j1);
    K->lifts = (uint8_t)nlift; K->stairs = (uint8_t)nstair; K->mouth = (uint8_t)F.md;
    K->hall = K->secure = -1;
    K->section = (int16_t)G->fixedSec[ci]; K->shown = (uint8_t)nf;
    char by[24];
    snprintf(by, sizeof(by), "core %d", ci);
    absorb_columns(G, K->x0, K->z0, K->x1, K->z1, by);
    int reg[sizeof(part) / sizeof(part[0])];
    for (int p = 0; p < np; ++p) {
        const int stair = p >= nf && p < nf + nstair;
        int a, b, c, d;
        uv_cells(&F, part[p], &a, &b, &c, &d);
        absorb_columns(G, a, b, c, d, by);
        if ((reg[p] = add_region(G, stair ? IR_STAIR : IR_LIFT, ci)) < 0) return fail(G, "too many regions");
        claim_rect(G, reg[p], a, b, c, d);
    }
    int riser = -1;
    for (int j = K->z0; j < K->z1; ++j)
        for (int i = K->x0; i < K->x1; ++i) {
            if (!usable(L, i, j) || L->own[IDX(L, i, j)] != NONE) continue;
            if (riser < 0 && (riser = add_region(G, IR_RISER, ci)) < 0) return fail(G, "too many regions");
            L->own[IDX(L, i, j)] = (uint8_t)riser;
        }
    if (!core_reachable(G, 0, 0, 0, 0, i0, j0, i1, j1)) return fail(G, "no way from the entrance to the tower's lifts");
    for (int k = 0; k < nstair; ++k) {
        int a, b, c, d;
        uv_cells(&F, st[k].step, &a, &b, &c, &d);
        if (!core_reachable(G, 0, 0, 0, 0, a, b, c, d)) return fail(G, "no way from the entrance to the tower's stair");
    }
    const int h = add_region(G, IR_HALL, ci);
    if (h < 0) return fail(G, "too many regions");
    snprintf(by, sizeof(by), "lift hall %d", ci);
    absorb_columns(G, i0, j0, i1, j1, by);
    claim_rect(G, h, i0, j0, i1, j1);
    K->hall = (int16_t)h;
    /* nothing stands in it, nor in the first two metres of any way in */
    for (int s = 0; s < 4; ++s) {
        UvRect a = hall;
        if (s == 0) { a.v0 -= 4; } else if (s == 1) { a.u1 += 3; } else if (s == 2) { a.u0 -= 3; }
        uv_cells(&F, a, &i0, &j0, &i1, &j1);
        for (int j = j0; j < j1; ++j)
            for (int i = i0; i < i1; ++i) {
                if (!usable(L, i, j) || (L->own[IDX(L, i, j)] != NONE && L->own[IDX(L, i, j)] != h)) continue;
                if (L->flag[IDX(L, i, j)] & IF_COLUMN) continue;
                L->flag[IDX(L, i, j)] |= IF_APPROACH;
            }
    }
    /* the lifts' doors in the middle of their shafts, those the floors open on just where the floors have them */
    for (int p = 0; p < np; ++p) {
        if (p >= nf && p < nf + nstair) continue;
        const int at = part[p].u0 + 1;
        const float cells = org + (float)(at + 1) * CELL;
        uv_add_door(G, &F, ID_LIFT, part[p], 0, at, h, reg[p], p < nf ? la[p] - cells : 0.5f * CELL);
    }
    for (int k = 0; k < nstair; ++k) {
        int a, b, c, d;
        uv_cells(&F, st[k].step, &a, &b, &c, &d);
        const int on = L->own[IDX(L, a, b)] == h && L->own[IDX(L, c - 1, d - 1)] == h ? h : 0;
        uv_add_door(G, &F, ID_STAIR, st[k].r, st[k].side, st[k].at, on, reg[nf + k], 0.0f);
    }
    for (int k = 0; k < nf; ++k) { K->lx[k] = C->lx[k]; K->lz[k] = C->lz[k]; }
    static const char *DIRS[] = { "front", "right", "rear", "left" };
    alog(G, "  info: core %d: the tower's (section %d), %.1f x %.1f m, %d of its %d lifts on the floors, %d stair%s, hall %.1f m deep opening to the %s\n", ci, K->section,
         (float)F.W * CELL, (float)F.D * CELL, nf, nlift, nstair, nstair == 1 ? "" : "s", (float)deep * CELL, DIRS[F.md]);
    return 1;
}

/* The towers whose cores the lobby is to have, in the planning frame. */
void find_tower_cores(Gen *G, int q) {
    int sec[IN_MAX_CORE];
    G->nfixed = 0;
    if (G->grammar != IG_OFFICE) return;
    const int n = bgen_ground_cores(G->g, G->si, sec, IN_MAX_CORE);
    for (int k = 0; k < n; ++k) {
        BCore c, *f = &G->fixed[G->nfixed];
        if (!bsec_core(G->g, sec[k], &c)) continue;
        if (minf(fabsf(c.nx), fabsf(c.nz)) > 0.01f) continue;   /* turned against the lobby's grid */
        *f = c;
        for (int i = 0; i < 4; ++i) quarter_turn(4 - q, c.x[i], c.z[i], &f->x[i], &f->z[i]);
        for (int i = 0; i < c.lifts; ++i) quarter_turn(4 - q, c.lx[i], c.lz[i], &f->lx[i], &f->lz[i]);
        quarter_turn(4 - q, c.nx, c.nz, &f->nx, &f->nz);
        /* low to high along their wall, as their shafts are laid out (place_tower_core): turned half round they come the other
         * way, and each door would stand in the other's shaft */
        const float *la = fabsf(f->nx) > fabsf(f->nz) ? f->lz : f->lx;
        if (f->lifts == 2 && la[0] > la[1]) {
            const float x = f->lx[0], z = f->lz[0];
            f->lx[0] = f->lx[1]; f->lz[0] = f->lz[1];
            f->lx[1] = x; f->lz[1] = z;
        }
        G->fixedSec[G->nfixed++] = sec[k];
    }
}

/* How far to move the grid back from the footprint's corner so that the first tower's lifts stand on its lines: the wall
 * their doors are in, and the middle of the pair or of the one. */
void core_grid_phase(const Gen *G, float x0, float z0, float *px, float *pz) {
    *px = *pz = 0.0f;
    if (!G->nfixed) return;
    const BCore *c = &G->fixed[0];
    const float half = c->lifts == 1 ? 0.5f * (float)LIFT_CELLS * CELL : 0.0f;
    float x = 0.5f * (c->lx[0] + c->lx[c->lifts - 1]), z = 0.5f * (c->lz[0] + c->lz[c->lifts - 1]);
    if (fabsf(c->nx) > fabsf(c->nz)) z -= half; else x -= half;
    const float fx = (x - x0) / CELL, fz = (z - z0) / CELL;
    *px = (ceilf(fx - 1e-3f) - fx) * CELL;
    *pz = (ceilf(fz - 1e-3f) - fz) * CELL;
}
