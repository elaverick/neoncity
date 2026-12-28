#include "interior_internal.h"
#include "floor_plate.h"

/* ===========================================================================
 * Step 3, a tower's own core (explorable interiors, EI2; docs/explorable-interiors-target.md, "The lobby's core"):
 * where an office tower stands on the lobby and its floors are laid out round a core (building_core.c), the lobby
 * has that core and no other, at the same place. The lifts its floors open on come down in the same shafts, bank by
 * bank (EI9b: building_lifts.c), with a hall before those of each wall; the core's stairs and risers fill the rest. The lifts of
 * what stands on the tower come down inside its core too, so their doors may stand back in it, in an alcove; those of a podium it
 * stands on have the podium's hall, whose wall is not the tower's, and stand in the core, out of it or in a block beside it.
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

/* Does r stand with one of its sides along the outer wall? */
static int by_wall(const Gen *G, const CoreFrame *F, UvRect r) {
    const UvRect side[4] = { { r.u0, r.v0 - 1, r.u1, r.v0 }, { r.u1, r.v0, r.u1 + 1, r.v1 }, { r.u0, r.v1, r.u1, r.v1 + 1 }, { r.u0 - 1, r.v0, r.u0, r.v1 } };
    for (int s = 0; s < 4; ++s) {
        int c[4], in = 0;
        uv_cells(F, side[s], &c[0], &c[1], &c[2], &c[3]);
        for (int j = c[1]; j < c[3]; ++j) for (int i = c[0]; i < c[2]; ++i) in += in_grid(G->L, i, j) && usable(G->L, i, j) && !(G->L->flag[IDX(G->L, i, j)] & IF_EDGE);
        if (!in) return 1;
    }
    return 0;
}

/* The best place for a stair: in the core clear of what is in it (out 0), else against one of its sides (1), or as near it as there is room, by
 * the outer wall for choice (2): there the lobby alone has it. Big before small, away from the lifts' row where the core is deep enough for
 * both, its door on the hall. */
static int put_stair(Gen *G, const CoreFrame *F, const UvRect *in, int nin, const UvRect *hall, int nh, int out, CoreStair *best) {
    static const int8_t SIZE[6][2] = { { 11, 7 }, { 7, 11 }, { 11, 6 }, { 6, 11 }, { 10, 5 }, { 5, 10 } };
    static const float SIDE[4] = { 0.0f, 1.5f, 2.0f, 1.5f };
    float least = 1e9f;
    for (int k = 0; k < 6; ++k) {
        const int du = SIZE[k][0], dv = SIZE[k][1];
        if (least < (float)(k / 2) * 3.0f - 3.0f) break;   /* nothing smaller will be better */
        const int far = out == 2 ? 40 : 0;
        for (int v0 = -far; v0 <= (out ? F->D : F->D - dv) + far; ++v0)
            for (int u0 = (out ? -du : 0) - far; u0 <= (out ? F->W : F->W - du) + far; ++u0) {
                const UvRect r = { u0, v0, u0 + du, v0 + dv }, core = { 0, 0, F->W, F->D };
                if (out) {   /* flush against a side for two metres of it */
                    const int beside = (r.u1 == 0 || r.u0 == F->W) && minf((float)r.v1, (float)F->D) - r.v0 >= 4.0f, behind = r.v0 == F->D && minf((float)r.u1, (float)F->W) - maxf((float)r.u0, 0.0f) >= 4.0f;
                    if (uv_meet(r, core) || (out == 1 && !beside && !behind)) continue;
                    if (out == 1 && !uv_free(G, F, r, IF_EDGE | IF_VOID | IF_ENTRY | IF_DOORCLEAR)) continue;
                }
                int clash = 0;
                for (int q = 0; q < nin && !clash; ++q) clash = uv_meet(r, in[q]);
                for (int q = 0; q < nh && !clash; ++q) clash = uv_meet(r, hall[q]);
                if (clash) continue;
                float s = (float)(k / 2) * 3.0f + (r.v0 < LIFT_CELLS && F->D >= LIFT_CELLS + dv ? 5.0f : 0.0f) + 0.02f * (float)v0;
                if (out == 2) {
                    const float au = maxf(0.0f, maxf((float)-r.u1, (float)(r.u0 - F->W))), av = maxf(0.0f, maxf((float)-r.v1, (float)(r.v0 - F->D)));
                    s += 0.3f * (au + av);
                    if (s >= least || !uv_free(G, F, r, IF_EDGE | IF_VOID | IF_ENTRY | IF_DOORCLEAR)) continue;
                    s += by_wall(G, F, r) ? 0.0f : 6.0f;
                }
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

#define MAX_SHAFTS   (2 * BL_MAX_BANK)
#define MAX_HALLS    6        /* round one core */
#define HALL_OUT     3        /* and the least of it that lies outside the core, where its lifts stand back in it */
#define NEAR_LINE    5        /* two banks share a hall if their doors stand no farther apart than this, one behind the other, */
#define NEAR_ALONG   4        /* or along the wall (cells); the tower's own on one wall always do */

/* The lifts that open one way from the core, or from a block beside it, on one hall. In the core's frame: each one's shaft, with its doors in its
 * near side (v0: 0 in the core's wall, more in an alcove of it, less in a block that stands out of it) and where along the wall they are. */
typedef struct CoreLift { UvRect r; float at; int bank; } CoreLift;
typedef struct CoreWall { CoreFrame F; int n; CoreLift lift[IN_HALL_LIFTS]; int nhall; UvRect hall[1 + IN_HALL_LIFTS]; } CoreWall;   /* the hall: the whole of its front, then the alcoves */
typedef struct Shafts { int n; int c[MAX_SHAFTS][4]; } Shafts;

static float wall_org(const ILayout *L, const CoreFrame *F) { return F->md == 0 || F->md == 2 ? L->gx0 + (float)F->i0 * CELL : L->gz0 + (float)F->j0 * CELL; }
/* How far in from the core's own wall a line across it lies, cells. */
static int line_in(const ILayout *L, const CoreFrame *F, float at) {
    const float in = F->md == 0 ? at - (L->gz0 + (float)F->j0 * CELL) : F->md == 2 ? L->gz0 + (float)F->j1 * CELL - at : F->md == 3 ? at - (L->gx0 + (float)F->i0 * CELL) : L->gx0 + (float)F->i1 * CELL - at;
    return (int)floorf(in / CELL + 0.5f);
}
static int cells_meet(const int a[4], const int b[4]) { return a[0] < b[2] && b[0] < a[2] && a[1] < b[3] && b[1] < a[3]; }
static int in_cells(const int c[4], int i, int j) { return i >= c[0] && i < c[2] && j >= c[1] && j < c[3]; }

/* Bank b's shafts, clear of those taken: as near its doors as the grid has them, a cell to either side or a cell less deep if a neighbour's take
 * that. own: a bank of the tower's own, whose doors are in the core's wall. 0 if they won't go. */
static int put_shafts(const Gen *G, const CoreFrame *F, const TowerBank *b, int own, Shafts *S, CoreLift *out) {
    static const int8_t TRY[6][2] = { { 0, 0 }, { 0, 1 }, { -1, 0 }, { 1, 0 }, { -1, 1 }, { 1, 1 } };
    const ILayout *L = G->L;
    const int alongX = F->md == 0 || F->md == 2, wide = b->lifts * LIFT_CELLS;
    const float *la = alongX ? b->x : b->z, org = wall_org(L, F);
    const int near_ = (int)floorf((0.5f * (la[0] + la[b->lifts - 1]) - org) / CELL - 0.5f * (float)wide + 0.5f), v0 = own ? 0 : line_in(L, F, alongX ? b->z[0] : b->x[0]);
    const int core[4] = { F->i0, F->j0, F->i1, F->j1 };
    if (own && F->D < LIFT_CELLS) return 0;
    for (int t = 0; t < 6; ++t) {
        const int u = near_ + TRY[t][0], deep = LIFT_CELLS - TRY[t][1];
        if (own && (u < 0 || u + wide > F->W)) continue;
        int ok = 1, c[2][4];
        for (int k = 0; k < b->lifts && ok; ++k) {
            uv_cells(F, (UvRect){ u + k * LIFT_CELLS, v0, u + (k + 1) * LIFT_CELLS, v0 + deep }, &c[k][0], &c[k][1], &c[k][2], &c[k][3]);
            for (int q = 0; q < S->n && ok; ++q) ok = !cells_meet(c[k], S->c[q]);
            for (int j = c[k][1]; j < c[k][3] && ok; ++j)
                for (int i = c[k][0]; i < c[k][2] && ok; ++i) {
                    ok = usable(L, i, j);
                    if (!ok || in_cells(core, i, j)) continue;
                    ok = L->own[IDX(L, i, j)] == NONE && !((L->flag[IDX(L, i, j)] & IF_ENTRY) && entry_needs(G, i, j));   /* beside the core */
                }
        }
        if (!ok || S->n + b->lifts > MAX_SHAFTS) continue;
        for (int k = 0; k < b->lifts; ++k) {
            memcpy(S->c[S->n++], c[k], sizeof(c[k]));
            out[k].r = (UvRect){ u + k * LIFT_CELLS, v0, u + (k + 1) * LIFT_CELLS, v0 + deep };
            out[k].at = la[k];
        }
        return 1;
    }
    return 0;
}

/* Floor for a hall: open, and none of the shafts'. */
static int hall_free(const Gen *G, const CoreFrame *F, const Shafts *S, UvRect r) {
    int c[4];
    if (!uv_free(G, F, r, IF_EDGE)) return 0;
    uv_cells(F, r, &c[0], &c[1], &c[2], &c[3]);
    for (int q = 0; q < S->n; ++q) if (cells_meet(c, S->c[q])) return 0;
    return 1;
}

/* The hall before a wall's lifts, from the first to the last of them, and in to those that stand farther back. 0 if there is no room for one. */
static int put_hall(const Gen *G, CoreWall *W, const Shafts *S) {
    int lo = 1 << 20, hi = -lo, line = lo, avail = 0;
    for (int k = 0; k < W->n; ++k) {
        const UvRect r = W->lift[k].r;
        lo = r.u0 < lo ? r.u0 : lo; hi = r.u1 > hi ? r.u1 : hi; line = r.v0 < line ? r.v0 : line;
    }
    const int back = line > 0 ? line : 0, least = HALL_MIN > back + HALL_OUT ? HALL_MIN : back + HALL_OUT;
    while (avail < 40 && hall_free(G, &W->F, S, (UvRect){ lo, line - avail - 1, hi, line - avail })) avail++;
    if (avail < least) return 0;
    const int most = (G->gates && G->attempt ? HALL_MIN : G->attempt >= 2 ? 6 : G->hallD) + back;
    int deep = W->F.md == 0 && avail < most + 6 ? avail - 6 : avail;   /* leave a vestibule its room if the entrance is across from them */
    deep = deep > most ? most : deep;
    deep = deep < least ? least : deep;
    W->nhall = 0;
    W->hall[W->nhall++] = (UvRect){ lo, line - deep, hi, line };
    for (int k = 0; k < W->n; ++k) {
        const UvRect r = W->lift[k].r;
        if (r.v0 <= line) continue;
        const UvRect a = { r.u0, line, r.u1, r.v0 };
        if (!hall_free(G, &W->F, S, a)) return 0;
        W->hall[W->nhall++] = a;
    }
    return 1;
}

static int halls_clash(const CoreWall *a, const CoreWall *b) {
    for (int i = 0; i < a->nhall; ++i)
        for (int j = 0; j < b->nhall; ++j) {
            int p[4], q[4];
            uv_cells(&a->F, a->hall[i], &p[0], &p[1], &p[2], &p[3]);
            uv_cells(&b->F, b->hall[j], &q[0], &q[1], &q[2], &q[3]);
            if (cells_meet(p, q)) return 1;
        }
    return 0;
}

/* Bank b's n lifts into a hall: one that is there, if they stand by its lifts, else their own. NULL if they have one, else why not. */
static const char *join_wall(const Gen *G, CoreWall *wall, int *nw, const CoreFrame *F, const CoreLift *l, int n, int own, const Shafts *S) {
    const char *why = "no room for a hall before the tower's lifts";
    for (int w = 0; w <= *nw; ++w) {
        CoreWall W;
        if (w < *nw) {
            W = wall[w];
            if (W.F.md != F->md || W.n + n > IN_HALL_LIFTS) continue;
            int lo = 1 << 20, hi = -lo, line = lo, last = -lo;
            for (int k = 0; k < W.n; ++k) { const UvRect r = W.lift[k].r; lo = r.u0 < lo ? r.u0 : lo; hi = r.u1 > hi ? r.u1 : hi; line = r.v0 < line ? r.v0 : line; last = r.v0 > last ? r.v0 : last; }
            if (!own && (l[0].r.u0 > hi + NEAR_ALONG || l[n - 1].r.u1 < lo - NEAR_ALONG || abs(l[0].r.v0 - line) > NEAR_LINE || abs(l[0].r.v0 - last) > NEAR_LINE)) continue;
        } else {
            if (*nw >= MAX_HALLS) break;
            memset(&W, 0, sizeof(W));
            W.F = *F;
        }
        for (int k = 0; k < n; ++k) W.lift[W.n++] = l[k];
        if (!put_hall(G, &W, S)) continue;
        int clash = 0;
        for (int o = 0; o < *nw && !clash; ++o) clash = o != w && halls_clash(&W, &wall[o]);
        if (clash) continue;
        if (w == *nw && w) {
            int a0, a1, a2, a3;
            uv_cells(&W.F, W.hall[0], &a0, &a1, &a2, &a3);
            if (!core_reachable(G, F->i0, F->j0, F->i1, F->j1, a0, a1, a2, a3)) { why = "no way from the entrance to the tower's lifts"; continue; }
        }
        wall[w] = W;
        if (w == *nw) (*nw)++;
        return NULL;
    }
    return why;
}

static int solid_at(const ILayout *L, int i, int j, int but) {
    const int o = in_grid(L, i, j) ? L->own[IDX(L, i, j)] : NONE;
    return o != NONE && o != but && L->reg[o].kind == IK_SOLID;
}
/* The slits up to a metre and a half wide between a core and the lifts that stand beside it are walled up with them. */
static void fill_slits(Gen *G, int core, const CoreStair *st, int nstair, const CoreFrame *F, const CoreWall *wall, int nw) {
    ILayout *L = G->L;
    enum { SLIT = 3 };
    int riser = -1;
    memset(G->mark, 0, (size_t)(L->nx * L->nz));
    for (int w = 0; w < nw; ++w)
        for (int h = 0; h < wall[w].nhall; ++h) {
            int c[4];
            uv_cells(&wall[w].F, wall[w].hall[h], &c[0], &c[1], &c[2], &c[3]);
            for (int j = c[1]; j < c[3]; ++j) for (int i = c[0]; i < c[2]; ++i) G->mark[IDX(L, i, j)] = 1;
        }
    for (int k = 0; k < nstair; ++k) {
        int c[4];
        uv_cells(F, st[k].step, &c[0], &c[1], &c[2], &c[3]);
        for (int j = c[1]; j < c[3]; ++j) for (int i = c[0]; i < c[2]; ++i) G->mark[IDX(L, i, j)] = 1;
    }
    for (int axis = 0; axis < 2; ++axis)
        for (int a = 0; a < (axis ? L->nx : L->nz); ++a)
            for (int b = 1; b < (axis ? L->nz : L->nx); ++b) {
                if (!solid_at(L, axis ? a : b - 1, axis ? b - 1 : a, riser) || solid_at(L, axis ? a : b, axis ? b : a, riser)) continue;
                int n = 0, ok = 1;
                while (n <= SLIT && !solid_at(L, axis ? a : b + n, axis ? b + n : a, riser)) n++;
                if (n > SLIT) continue;
                for (int k = 0; k < n && ok; ++k) { const int c = axis ? IDX(L, a, b + k) : IDX(L, b + k, a); ok = L->occ[c] == IO_USABLE && L->own[c] == NONE && !G->mark[c] && !(L->flag[c] & (IF_ENTRY | IF_COLUMN)); }
                if (!ok || (riser < 0 && (riser = add_region(G, IR_RISER, core)) < 0)) continue;
                for (int k = 0; k < n; ++k) L->own[axis ? IDX(L, a, b + k) : IDX(L, b + k, a)] = (uint8_t)riser;
            }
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

    /* the lifts of each bank and their halls, the first bank's first; a bank that won't go is left out, and the rest set out again */
    static const char *DIRS[] = { "front", "right", "rear", "left" };
    CoreWall wall[MAX_HALLS];
    Shafts shafts;
    int nw = 0, skip = 0;
    for (int b = 0; b < G->nfixedBank[ci]; ++b) if (G->fewer == FEW_FIRST ? b > 0 : G->fewer == FEW_OWN && G->fixedBank[ci][b].sec != G->fixedSec[ci]) skip |= 1 << b;
    for (int again = 1; again; ) {
        CoreLift lift[BL_MAX_BANK][2];
        CoreFrame F[BL_MAX_BANK];
        again = nw = shafts.n = 0;
        for (int b = 0; b < G->nfixedBank[ci]; ++b) {
            const TowerBank *B = &G->fixedBank[ci][b];
            if (skip >> b & 1) continue;
            const int md = fabsf(B->nx) > fabsf(B->nz) ? (B->nx > 0.0f ? 1 : 3) : (B->nz > 0.0f ? 2 : 0);
            F[b] = (CoreFrame){ i0_, j0_, i1_, j1_, md == 0 || md == 2 ? i1_ - i0_ : j1_ - j0_, md == 0 || md == 2 ? j1_ - j0_ : i1_ - i0_, md };
            for (int k = 0; k < 2; ++k) lift[b][k].bank = b;
            if (put_shafts(G, &F[b], B, B->sec == G->fixedSec[ci], &shafts, lift[b])) continue;
            if (!b) return fail(G, "the tower's lifts stand past its core");
            alog(G, "  simplify: bank %d of section %d left out: no place for its lifts\n", B->bank, B->sec);
            skip |= 1 << b;
        }
        for (int b = 0; b < G->nfixedBank[ci] && !again; ++b) {
            const TowerBank *B = &G->fixedBank[ci][b];
            if (skip >> b & 1) continue;
            const char *why = join_wall(G, wall, &nw, &F[b], lift[b], B->lifts, B->sec == G->fixedSec[ci], &shafts);
            if (!why) continue;
            if (!b && !(skip = shafts.n > B->lifts ? ((1 << G->nfixedBank[ci]) - 1) & ~1 : 0)) return fail(G, "%s", why);
            if (b) skip |= 1 << b;
            alog(G, "  simplify: bank %d of section %d left out: %s\n", B->bank, B->sec, why);
            again = 1;
        }
    }

    /* the stairs, clear of the shafts and the halls, in the first wall's frame */
    const CoreFrame F = wall[0].F;
    UvRect part[MAX_SHAFTS + 2], hall[MAX_HALLS * (1 + IN_HALL_LIFTS)];
    int np = 0, nstair = 0, nh = 0;
    for (int k = 0; k < shafts.n; ++k) part[np++] = uv_of(&F, shafts.c[k][0], shafts.c[k][1], shafts.c[k][2], shafts.c[k][3]);
    for (int w = 0; w < nw; ++w)
        for (int h = 0; h < wall[w].nhall; ++h) {
            int a, b, c, d;
            uv_cells(&wall[w].F, wall[w].hall[h], &a, &b, &c, &d);
            hall[nh++] = uv_of(&F, a, b, c, d);
        }
    CoreStair st[2];
    const int wantStairs = G->attempt >= 3 ? 1 : G->stairs;
    for (int k = 0; k < wantStairs; ++k) {
        if (!put_stair(G, &F, part, np, hall, nh, 0, &st[nstair])) break;
        part[np++] = st[nstair++].r;
    }
    if (!nstair) {
        if (!put_stair(G, &F, part, np, hall, nh, 1, &st[0]) && !put_stair(G, &F, part, np, hall, nh, 2, &st[0])) return fail(G, "no place for a stair by the tower's core");
        nstair = 1;
        part[np++] = st[0].r;
    }

    /* claim it: what it is made of first, so the ways to its doors are judged round it */
    const int c0 = L->ncore;
    if (c0 + nw > IN_MAX_CORE) return fail(G, "too many lift halls");
    int reg[MAX_HALLS][IN_HALL_LIFTS], stairReg[2];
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
            const TowerBank *B = &G->fixedBank[ci][wall[w].lift[k].bank];
            int a, b, c, d;
            uv_cells(&wall[w].F, wall[w].lift[k].r, &a, &b, &c, &d);
            if ((reg[w][k] = add_region(G, IR_LIFT, c0 + w)) < 0) return fail(G, "too many regions");
            absorb_columns(G, a, b, c, d, by);
            claim_rect(G, reg[w][k], a, b, c, d);
            K->bank[k] = (uint8_t)B->bank; K->sec[k] = (uint8_t)B->sec;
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
            const UvRect at = uv_of(&F, i, j, i + 1, j + 1);
            int alcove = 0;   /* a hall's, that reaches into it */
            for (int h = 0; h < nh && !alcove; ++h) alcove = uv_meet(at, hall[h]);
            if (alcove) continue;
            if (riser < 0 && (riser = add_region(G, IR_RISER, c0)) < 0) return fail(G, "too many regions");
            L->own[IDX(L, i, j)] = (uint8_t)riser;
        }
    fill_slits(G, c0, st, nstair, &F, wall, nw);
    for (int w = 0; w < nw; ++w) {
        int a, b, c, d;
        uv_cells(&wall[w].F, wall[w].hall[0], &a, &b, &c, &d);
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
        snprintf(by, sizeof(by), "lift hall %d", c0 + w);
        for (int k = 0; k < wall[w].nhall; ++k) {
            uv_cells(Fw, wall[w].hall[k], &a0, &b0, &a1, &b1);
            absorb_columns(G, a0, b0, a1, b1, by);
            claim_rect(G, h, a0, b0, a1, b1);
        }
        K->hall = (int16_t)h;
        /* nothing stands in it, nor in the first two metres of any way in */
        for (int s = 0; s < 3 + wall[w].nhall; ++s) {
            UvRect a = wall[w].hall[s < 3 ? 0 : s - 3];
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
        for (int k = 0; k < wall[w].n; ++k) {
            const CoreLift *l = &wall[w].lift[k];
            const float line = alongX ? L->gz0 + (float)(Fw->md == 2 ? j1_ - l->r.v0 : j0_ + l->r.v0) * CELL : L->gx0 + (float)(Fw->md == 1 ? i1_ - l->r.v0 : i0_ + l->r.v0) * CELL;
            const int at = l->r.u0 + 1;
            const float mid = wall_org(L, Fw) + (float)(at + 1) * CELL, shift = clampf(l->at - mid, -0.05f, 0.55f);   /* (0.25 is its shaft's middle, which the car must keep near) */
            uv_add_door(G, Fw, ID_LIFT, l->r, 0, at, h, reg[w][k], shift);
            K->lx[k] = alongX ? mid + shift : line; K->lz[k] = alongX ? line : mid + shift;
        }
        alog(G, "  info: hall %d: %d lift%s of the tower's core, %.1f m deep, opening to the %s%s\n", c0 + w, wall[w].n, wall[w].n == 1 ? "" : "s", (float)(wall[w].hall[0].v1 - wall[w].hall[0].v0) * CELL, DIRS[Fw->md], wall[w].nhall > 1 || wall[w].hall[0].v1 ? ", not all in its wall" : "");
    }
    for (int k = 0; k < nstair; ++k) {
        int a, b, c, d;
        uv_cells(&F, st[k].step, &a, &b, &c, &d);
        const int o = L->own[IDX(L, a, b)];
        uv_add_door(G, &F, ID_STAIR, st[k].r, st[k].side, st[k].at, o != NONE && L->reg[o].type == IR_HALL ? o : 0, stairReg[k], 0.0f);
    }
    alog(G, "  info: core %d: the tower's (section %d), %.1f x %.1f m, %d lifts in %d hall%s, %d stair%s\n", ci, G->fixedSec[ci],
         (float)F.W * CELL, (float)F.D * CELL, shafts.n, nw, nw == 1 ? "" : "s", nstair, nstair == 1 ? "" : "s");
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
        const BLifts *T = bsec_lifts(G->g, sec[k]);
        int nb = 0;
        if (!T || !bsec_core(G->g, sec[k], &c)) continue;
        if (minf(fabsf(c.nx), fabsf(c.nz)) > 0.01f) continue;   /* turned against the lobby's grid */
        *f = c;
        for (int i = 0; i < 4; ++i) quarter_turn(4 - q, c.x[i], c.z[i], &f->x[i], &f->z[i]);
        for (int b = 0; b < T->nbank; ++b) {   /* (its own first: building_lifts.c) */
            const BHall *h = &T->bank[b].hall;
            if (T->bank[b].from != BL_LOBBY || T->bank[b].hi <= T->bank[b].lo || minf(fabsf(h->nx), fabsf(h->nz)) > 0.01f) continue;
            TowerBank *t = &G->fixedBank[G->nfixed][nb++];
            t->sec = T->bank[b].sec; t->bank = T->bank[b].nth; t->lifts = h->lifts;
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
        if (!nb) continue;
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
