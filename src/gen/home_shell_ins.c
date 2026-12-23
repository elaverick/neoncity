#include "home_shell_internal.h"
#include <math.h>
#include <string.h>

#define PI_D 3.14159265358979323846

/* ===========================================================================
 * The retrofit insertions' shells (residential roadmap HM5c2a; the graph's HInsert, placed by home_insert.c).
 *
 * How an insertion joins its house: each is convex solids (SK_INS) added before the house's windows are cut, so a window
 * behind one is never cut (add_windows' box_blocked sees them) and the wall behind is removed by the CSG, as a balcony's
 * slab joins it; its back runs 0.05 m into the wall. Its own windows are openings carved into it, their reveals its finish.
 *
 *   concrete box   one solid, a window a storey in its front (and, on a deep one, a narrow one in its sides)
 *   screen box     one solid, a recess a storey across its front with glass at the back; the kit's breeze blocks stand in
 *                  the recess's mouth (hs_inserts)
 *   container      one solid of corrugated sheet (the roof's metal on its walls), a window or two
 *   glass box      floor bands and corner posts of painted steel, glass between the bands inset 0.05 m: glass on a solid's
 *                  faces, each face a pane with its uv and size (emit_all), mullions painted (HG_CURTAIN)
 *   rounded bay    one convex plan (the front's corners rounded, chords of 3-6 a quarter): full bands (plinth, spandrels,
 *                  heads) and glass bands 0.08 m in, a cornice slab 0.1 m out over the top; each facet a pane
 * Every pane of one insertion's storey shares its key (HOUSE_AUX_SHARED), so a ribbon window is lit as one room.
 * Far: one solid each, a box's walls with the house's windows painted, a glass box's glass, a rounded bay's plan at two
 * chords a quarter.
 * ========================================================================= */

#define GLASS_IN  0.08   /* a rounded bay's ribbon glass, in from its bands */
#define CORNICE   0.10   /* its cornice, out past them */
#define POST      0.10   /* a glass box's corner posts */
#define BOX_GLASS 0.05   /* its glass, in from its posts and bands */
#define INTO_WALL 0.05   /* how far an insertion's back runs into the wall */

/* A plan: its edges m.(x, z) <= d (m outward); the back's (in the wall) has no face. */
typedef struct Plan { int n; double m[20][2], d[20]; uint8_t back[20]; } Plan;

static void edge(Plan *P, double mx, double mz, double d, int back) {
    if (P->n >= 20) return;
    P->m[P->n][0] = mx; P->m[P->n][1] = mz; P->d[P->n] = d; P->back[P->n] = (uint8_t)back;
    P->n++;
}

static void plan_box(const HInsert *in, Plan *P) {
    P->n = 0;
    edge(P, -1.0, 0.0, -in->x0, 0);
    edge(P, 1.0, 0.0, in->x1, 0);
    edge(P, 0.0, -1.0, -(in->z - in->depth), 0);
    edge(P, 0.0, 1.0, in->z + INTO_WALL, 1);
}

/* the front's corners rounded by in->r: K chords a quarter, their corners on the arc */
static void plan_round(const HInsert *in, int K, Plan *P) {
    const double r = in->r, zf = in->z - in->depth, half = 0.5 * PI_D / K;
    P->n = 0;
    edge(P, -1.0, 0.0, -in->x0, 0);
    for (int q = 0; q < 2; ++q) {
        const double cx = q ? in->x1 - r : in->x0 + r, cz = zf + r, a0 = q ? 1.5 * PI_D : PI_D;
        for (int k = 0; k < K; ++k) {
            const double am = a0 + (2 * k + 1) * half, mx = cos(am), mz = sin(am);
            edge(P, mx, mz, mx * cx + mz * cz + r * cos(half), 0);
        }
        if (!q) edge(P, 0.0, -1.0, -zf, 0);
    }
    edge(P, 1.0, 0.0, in->x1, 0);
    edge(P, 0.0, 1.0, in->z + INTO_WALL, 1);
}

/* A solid of the plan, its faces pushed out by off (in, if negative; the back stays in the wall), ya..yb. */
static int plan_solid(Ctx *C, const HInsert *in, const Plan *P, double off, double ya, double yb, int side, int top, int bot) {
    Solid *s = hs_solid_new(C, in->unit, -1, 0);
    s->kind = SK_INS;
    s->wallFin = in->fin; s->wallCol = in->col; s->trimCol = in->col;
    for (int e = 0; e < P->n; ++e) {
        const double d = P->back[e] ? P->d[e] : P->d[e] + off;
        hs_plane(s, P->m[e][0], 0.0, P->m[e][1], P->m[e][0] * d, 0.0, P->m[e][1] * d, P->back[e] ? NOFACE : side);
    }
    hs_plane(s, 0, 1, 0, 0, yb, 0, top);
    hs_plane(s, 0, -1, 0, 0, ya, 0, bot);
    for (int i = 0; i < s->np; ++i) s->noWin[i] = 1;
    hs_lift(s, C->dy ? C->dy[in->unit] : 0.0);
    return (int)(s - C->s);
}

/* A box x0..x1 by z0..z1 (its back, if `back`, in the wall without a face), ya..yb. */
static int box_at(Ctx *C, const HInsert *in, double x0, double z0, double x1, double z1, double ya, double yb, int surf, int bot, int back) {
    Plan P;
    P.n = 0;
    edge(&P, -1.0, 0.0, -x0, 0);
    edge(&P, 1.0, 0.0, x1, 0);
    edge(&P, 0.0, -1.0, -z0, 0);
    edge(&P, 0.0, 1.0, z1, back);
    return plan_solid(C, in, &P, 0.0, ya, yb, surf, surf, bot);
}

/* an opening's reveals and frame: the insertion's finish, a modern frame's paint */
static void opening_finish(Ctx *C, int o, const HInsert *in, int wallFin, int wallCol) {
    if (o < 0) return;
    C->s[o].wallFin = (uint8_t)wallFin; C->s[o].wallCol = (uint8_t)wallCol;
    /* white or grey aluminium (dark frames vanish against glass by day) */
    C->s[o].trimCol = (uint8_t)(in->face == HIF_GLASS ? in->col : (hash_combine((uint32_t)in->unit * 31u + (uint32_t)(in->x0 * 10.0f), 0xF4A3u) & 1u) ? 0 : 4);
}

/* The aux of glass shared by an insertion's storey (house_surf.h HOUSE_AUX_SHARED): its pattern and the insertion */
static uint32_t shared_aux(int i, int pattern) {
    return (uint32_t)(pattern & 15) << HOUSE_AUX_PATTERN | HOUSE_AUX_SHARED | (uint32_t)(i & 15) << HOUSE_AUX_INS;
}

/* the far wall's window rhythm (home_shell.c's window_rhythm, for its unit's storeys) */
static uint32_t far_rhythm(const HGraph *g, int storeys) {
    const uint32_t sh = (uint32_t)fmax(0.0, fmin(127.0, (g->storeyH - 2.0f) * 100.0f + 0.5f));
    const uint32_t pl = (uint32_t)fmax(0.0, fmin(255.0, g->plinth * 100.0f + 0.5f));
    return sh << HOUSE_AUX_STOREYH | pl << HOUSE_AUX_PLINTH | (uint32_t)((storeys > 0 ? storeys - 1 : 0) & 3) << HOUSE_AUX_STOREYS;
}

static void add_far(Ctx *C, const HInsert *in, int idx, double y0, double y1) {
    const HGraph *g = C->g;
    const int ground = in->s0 == 0, bot = ground ? NOFACE : HF_WALL;
    Plan P;
    if (in->kind == HI_ROUND) {
        plan_round(in, 2, &P);
        plan_solid(C, in, &P, 0.0, y0, y1, HF_WALL, HF_COPING, bot);
        return;
    }
    plan_box(in, &P);
    switch (in->face) {
    case HIF_GLASS: {
        const int s = plan_solid(C, in, &P, 0.0, y0, y1, HF_GLASS, HF_TRIM, ground ? NOFACE : HF_TRIM);
        C->s[s].aux = shared_aux(idx, HG_CURTAIN);
        break;
    }
    case HIF_CONTAINER: {
        const int s = plan_solid(C, in, &P, 0.0, y0, y1, HF_ROOF, HF_ROOF, ground ? NOFACE : HF_ROOF);
        C->s[s].roofFin = HRM_METAL; C->s[s].roofCol = in->col;
        break;
    }
    default: {
        /* the house's windows painted on its walls, at its storeys */
        const int s = plan_solid(C, in, &P, 0.0, y0, y1, HF_WALL, HF_COPING, bot);
        HVol own;
        const HVol *m = home_unit_vol(g, in->vol, in->unit, &own);
        Solid *S = &C->s[s];
        S->aux = far_rhythm(g, m->storeys);
        for (int i = 0; i < S->np; ++i) S->noWin[i] = S->surf[i] != HF_WALL || fabs(S->pl[i].n[1]) > 0.5;
        break;
    }
    }
}

/* A concrete, screen or container box near: its solid and its openings. */
static void add_box(Ctx *C, const HInsert *in, int idx, double y0, double y1) {
    const HGraph *g = C->g;
    const int u = in->unit, ground = in->s0 == 0;
    const double zf = in->z - in->depth, W = in->x1 - in->x0;
    const double fm[2] = { 0.0, -1.0 }, fe[2] = { 1.0, 0.0 };
    Plan P;
    plan_box(in, &P);
    const int cont = in->face == HIF_CONTAINER;
    const int bi = cont ? plan_solid(C, in, &P, 0.0, y0, y1, HF_ROOF, HF_ROOF, ground ? NOFACE : HF_ROOF)
                        : plan_solid(C, in, &P, 0.0, y0, y1, HF_WALL, HF_COPING, ground ? NOFACE : HF_WALL);
    /* a container's reveals: its steel's dark grey */
    const int rFin = cont ? HW_BLOCK : in->fin, rCol = cont ? 1 : in->col;
    if (cont) { C->s[bi].roofFin = HRM_METAL; C->s[bi].roofCol = in->col; C->s[bi].wallFin = HW_BLOCK; C->s[bi].wallCol = 1; }
    for (int k = in->s0; k <= in->s1; ++k) {
        if (in->face == HIF_SCREEN) {
            /* a recess the storey's height, glass at its back (hs_inserts stands the breeze blocks in its mouth) */
            const double ya = k == in->s0 ? y0 + 0.2 : g->plinth + k * g->storeyH + 0.12;
            const double yb = k == in->s1 ? y1 - 0.2 : g->plinth + (k + 1) * g->storeyH - 0.18;
            if (yb - ya < 0.6) continue;
            const double w = W - 0.34, deep = fmin(0.4, in->depth - 0.15);
            const int o = hs_opening(C, bi, u, fm, fe, in->x0 + 0.17, zf, w, ya, yb, deep, HF_GLASS, shared_aux(idx, HG_CURTAIN) | (hs_opening_aux(w, yb - ya, 0) & 0xFFFFFu));
            opening_finish(C, o, in, rFin, rCol);
            continue;
        }
        float sl, hd;
        if (!home_insert_window(g, in, k, &sl, &hd)) continue;
        if (cont && hd - sl > 1.2f) sl = hd - 1.2f;
        /* the front: one wide window (a container's: one, or two on a long one) */
        const int two = cont && W > 3.0;
        const double ww = cont ? fmin(1.4, two ? 0.5 * W - 0.7 : W - 0.8) : fmax(0.6, fmin(2.6, W - 0.7));
        for (int q = 0; q <= two; ++q) {
            const double c = two ? in->x0 + W * (q ? 0.72 : 0.28) : 0.5 * (in->x0 + in->x1);
            const int o = hs_opening(C, bi, u, fm, fe, c - 0.5 * ww, zf, ww, sl, hd, cont ? 0.08 : 0.1, HF_GLASS,
                                     hs_opening_aux(ww, hd - sl, ww > 1.3 ? HG_CURTAIN : HG_CASEMENT));
            opening_finish(C, o, in, rFin, rCol);
        }
        /* a deep concrete box's sides: a narrow window in one or both, a time in two */
        if (!cont && in->depth >= 0.9f && (hash_combine(g->unit[u].seed, 0x51D0u + (uint32_t)k + (uint32_t)idx * 13u) & 1u)) {
            const double sw = fmin(0.55, in->depth - 0.45), zm = zf + 0.5 * in->depth;
            const double ml[2] = { -1.0, 0.0 }, el[2] = { 0.0, -1.0 }, mr[2] = { 1.0, 0.0 }, er[2] = { 0.0, 1.0 };
            opening_finish(C, hs_opening(C, bi, u, ml, el, in->x0, zm + 0.5 * sw, sw, sl, hd, 0.1, HF_GLASS, hs_opening_aux(sw, hd - sl, HG_PLAIN)), in, rFin, rCol);
            opening_finish(C, hs_opening(C, bi, u, mr, er, in->x1, zm - 0.5 * sw, sw, sl, hd, 0.1, HF_GLASS, hs_opening_aux(sw, hd - sl, HG_PLAIN)), in, rFin, rCol);
        }
    }
}

/* A steel-and-glass box near: bands at its foot, its floors and its top, posts at its corners, glass between. */
static void add_glass(Ctx *C, const HInsert *in, int idx, double y0, double y1) {
    const HGraph *g = C->g;
    const int ground = in->s0 == 0;
    const double zf = in->z - in->depth;
    Plan P;
    plan_box(in, &P);
    const double base = ground ? g->plinth + 0.3 : g->plinth + in->s0 * g->storeyH + 0.08;
    plan_solid(C, in, &P, 0.0, y0, base, HF_TRIM, HF_TRIM, ground ? NOFACE : HF_TRIM);
    for (int k = in->s0 + 1; k <= in->s1; ++k) {
        const double f = g->plinth + k * g->storeyH;
        plan_solid(C, in, &P, 0.0, f - 0.22, f + 0.08, HF_TRIM, HF_TRIM, HF_TRIM);
    }
    plan_solid(C, in, &P, 0.0, y1 - 0.25, y1, HF_TRIM, HF_TRIM, HF_TRIM);
    for (int k = in->s0; k <= in->s1; ++k) {
        const double lo = k == in->s0 ? base : g->plinth + k * g->storeyH + 0.08;
        const double hi = k == in->s1 ? y1 - 0.25 : g->plinth + (k + 1) * g->storeyH - 0.22;
        if (hi - lo < 0.5) continue;
        const int s = plan_solid(C, in, &P, -BOX_GLASS, lo, hi, HF_GLASS, NOFACE, NOFACE);
        C->s[s].aux = shared_aux(idx, HG_CURTAIN);
    }
    const double xs[2][2] = { { in->x0, in->x0 + POST }, { in->x1 - POST, in->x1 } }, zs[2][2] = { { zf, zf + POST }, { in->z - POST, in->z + INTO_WALL } };
    for (int a = 0; a < 2; ++a)
        for (int b = 0; b < 2; ++b) box_at(C, in, xs[a][0], zs[b][0], xs[a][1], zs[b][1], y0, y1, HF_TRIM, ground ? NOFACE : HF_TRIM, b);
}

/* HM10: the craftsman's framed box (its sheet's 2, 6; home_box_framed): a cast frame BOX_FRAME thick round its front (a slab
 * under it and over it, a cheek each side, the box's full depth), its glass set FRAME_SET in from the frame's face (a
 * louvred panel over part of it: the dressing's), a floor band at each storey between. Its concrete precast (HWC_PRECAST). */
#define BOX_FRAME 0.30
#define FRAME_SET 0.15
static int face6(Ctx *C, const HInsert *in, double x0, double y0, double z0, double x1, double y1, double z1, const int f[6], int fin, int col) {
    Solid *s = hs_solid_new(C, in->unit, -1, 0);
    s->kind = SK_INS;
    s->wallFin = (uint8_t)fin; s->wallCol = (uint8_t)col; s->trimCol = (uint8_t)col;
    hs_plane(s, -1, 0, 0, x0, 0, 0, f[0]);
    hs_plane(s, 1, 0, 0, x1, 0, 0, f[1]);
    hs_plane(s, 0, 0, -1, 0, 0, z0, f[2]);
    hs_plane(s, 0, 0, 1, 0, 0, z1, f[3]);
    hs_plane(s, 0, 1, 0, 0, y1, 0, f[4]);
    hs_plane(s, 0, -1, 0, 0, y0, 0, f[5]);
    for (int i = 0; i < s->np; ++i) s->noWin[i] = 1;
    hs_lift(s, C->dy ? C->dy[in->unit] : 0.0);
    return (int)(s - C->s);
}
static void add_framed(Ctx *C, const HInsert *in, int idx, double y0, double y1) {
    const HGraph *g = C->g;
    const int ground = in->s0 == 0, col = home_box_frame_col(g, in) | (int)HWC_PRECAST;
    const double zf = in->z - in->depth, zw = in->z + INTO_WALL, F = BOX_FRAME, x0 = in->x0, x1 = in->x1;
    const int W_ = HF_WALL, CP = HF_COPING, NF = NOFACE;
    /* the slabs: under it (its foot unseen on the ground) and over it (its top the pergola's deck, a coping) */
    const int fb[6] = { W_, W_, W_, NF, W_, ground ? NF : W_ }, ft[6] = { W_, W_, W_, NF, CP, W_ };
    face6(C, in, x0, y0, zf, x1, y0 + F, zw, fb, HW_CONCRETE, col);
    face6(C, in, x0, y1 - F, zf, x1, y1, zw, ft, HW_CONCRETE, col);
    /* the cheeks, between the slabs */
    const int fc[6] = { W_, W_, W_, NF, NF, NF };
    face6(C, in, x0, y0 + F, zf, x0 + F, y1 - F, zw, fc, HW_CONCRETE, col);
    face6(C, in, x1 - F, y0 + F, zf, x1, y1 - F, zw, fc, HW_CONCRETE, col);
    /* the glass a storey at a time, a floor band between (set back with it) */
    const double zg = zf + FRAME_SET;
    for (int k = in->s0; k <= in->s1; ++k) {
        const double lo = k == in->s0 ? y0 + F : g->plinth + k * g->storeyH + 0.08;
        const double hi = k == in->s1 ? y1 - F : g->plinth + (k + 1) * g->storeyH - 0.22;
        if (k > in->s0) {
            const int fs[6] = { NF, NF, W_, NF, W_, W_ };
            face6(C, in, x0 + F, lo - 0.3, zg - 0.05, x1 - F, lo, zw, fs, HW_CONCRETE, col);
        }
        if (hi - lo < 0.5) continue;
        const int fg[6] = { NF, NF, HF_GLASS, NF, NF, NF };
        const int s = face6(C, in, x0 + F - 0.02, lo, zg, x1 - F + 0.02, hi, zw, fg, HW_CONCRETE, in->col);
        C->s[s].aux = shared_aux(idx, HG_CURTAIN);
    }
}

/* HM10b4a1: the craftsman's design 2's box and deck (home.h CR2_*, home_cr_add; the lab's mock-up, pmodel_lab --vig craftsman2):
 * its band from the soffit to the sill, the head band and the roof slab out over it (precast, its block's panels), the inner
 * wall (the frame) from the sill to the head, the glass set in across the front from the frame and round the outer corner
 * CR2_RETURN back down the side, the side wall behind that, the mullion beside the louvre panel, dark steel bars between the
 * lights (three on the front, two down the side, a transom under the head); the deck's base on the gable's roof beside it
 * clad in the house's boards to its timber floor CR2_DECK_UP over the apex. Far: the band, the glass, the head and slab as
 * one, the deck's base. (A solid from xa to xb, each end's face its own: the block's end o either way.) */
static int cr2_solid(Ctx *C, const HInsert *in, double xa, int fa, double xb, int fb, double y0, double y1, double z0, double z1,
                     int ffront, int fback, int ftop, int fbot, int fin, int col) {
    const int f[6] = { xa < xb ? fa : fb, xa < xb ? fb : fa, ffront, fback, ftop, fbot };
    return face6(C, in, fmin(xa, xb), y0, z0, fmax(xa, xb), y1, z1, f, fin, col);
}
static void add_cr2(Ctx *C, const HInsert *in, int idx) {
    const HGraph *g = C->g;
    HCrAdd A;
    if (!home_cr_add(g, in, &A)) return;
    const double o = A.o, S = CR2_GLASS_SET;
    const int col = (int)(in->col & 7u) | (int)HWC_PRECAST, CN = HW_CONCRETE;
    const int W_ = HF_WALL, CP = HF_COPING, NF = NOFACE, SF = HF_SOFFIT, GL = HF_GLASS, FL = HF_FLAT;
    /* the deck's base, the house's boards (its siding or its shingles), its top the floor's boards */
    {
        const HFinish *fn = &C->fin[in->unit];
        const int tf = fn->wall == HW_SIDING || fn->wall == HW_SHINGLE ? fn->wall : HW_SIDING;
        const int s = cr2_solid(C, in, A.dxo, W_, A.xi, W_, A.E - 0.05, A.dk, A.dzf, A.dzb, W_, W_, HF_STEP, NF, tf, fn->wallCol);
        C->s[s].stepFin = HST_TIMBER;
    }
    if (C->lod == HSH_FAR) {
        cr2_solid(C, in, A.xi, W_, A.xe, W_, A.bs, A.sill, A.zf, A.zb, W_, W_, NF, SF, CN, col);
        const int s = cr2_solid(C, in, A.xi, W_, A.xe, GL, A.sill, A.head, A.zf, A.zb, GL, W_, NF, NF, CN, col);
        C->s[s].aux = shared_aux(idx, HG_PLAIN);
        cr2_solid(C, in, A.xi - o * CR2_SLAB_OV, W_, A.xe + o * CR2_SLAB_OV, W_, A.head, A.slab, A.zf - CR2_SLAB_OV, A.zb + CR2_SLAB_BACK, W_, W_, FL, SF, CN, col);
        return;
    }
    /* the band, the head band, the slab */
    cr2_solid(C, in, A.xi, W_, A.xe, W_, A.bs, A.sill, A.zf, A.zb, W_, W_, CP, SF, CN, col);
    cr2_solid(C, in, A.xi, W_, A.xe, W_, A.head, A.top, A.zf, A.zb, W_, W_, NF, SF, CN, col);
    cr2_solid(C, in, A.xi - o * CR2_SLAB_OV, W_, A.xe + o * CR2_SLAB_OV, W_, A.top, A.slab, A.zf - CR2_SLAB_OV, A.zb + CR2_SLAB_BACK, W_, W_, FL, SF, CN, col);
    /* the frame's inner wall, the glass (the room behind it), the side wall behind the return, the mullion */
    const double xg0 = A.xi + o * CR2_FRAME, xgo = A.xe - o * S, zg = A.zf + S;
    cr2_solid(C, in, A.xi, W_, xg0, NF, A.sill, A.head, A.zf, A.zb, W_, W_, NF, NF, CN, col);
    const int gs = cr2_solid(C, in, xg0, NF, xgo, GL, A.sill, A.head, zg, A.zb, GL, W_, NF, NF, CN, col);
    C->s[gs].aux = shared_aux(idx, HG_PLAIN);
    cr2_solid(C, in, A.xe - o * 0.3, NF, A.xe, W_, A.sill, A.head, A.zr, A.zb, W_, W_, NF, NF, CN, col);
    cr2_solid(C, in, A.xl, W_, A.xm, W_, A.sill, A.head, A.zf, zg + 0.02, W_, NF, NF, NF, CN, col);
    /* the steel: two bars between the front's three lights, one between the side's two, the corner's post, the transom */
    const double bt = 0.05, bz0 = zg - 0.045, bz1 = zg + 0.01, ty = A.head - CR2_TRANSOM;
    const int ST = HF_TRIM, BK = 2;   /* (the trim palette's black) */
    for (int k = 1; k <= 2; ++k) {
        const double x = A.xm + (xgo - A.xm) * k / 3.0;
        cr2_solid(C, in, x - 0.5 * bt, ST, x + 0.5 * bt, ST, A.sill, A.head, bz0, bz1, ST, NF, NF, NF, CN, BK);
    }
    {
        const double z = 0.5 * (zg + A.zr), xa = xgo - o * 0.01, xb = xgo + o * 0.045;
        cr2_solid(C, in, xa, NF, xb, ST, A.sill, A.head, z - 0.5 * bt, z + 0.5 * bt, ST, ST, NF, NF, CN, BK);
        cr2_solid(C, in, xgo - o * 0.045, NF, xgo + o * 0.045, ST, A.sill, A.head, zg - 0.045, zg + 0.045, ST, NF, NF, NF, CN, BK);
        cr2_solid(C, in, A.xm, NF, xgo, NF, ty - 0.5 * bt, ty + 0.5 * bt, bz0, bz1, ST, NF, ST, ST, CN, BK);
        cr2_solid(C, in, xa, NF, xb, ST, ty - 0.5 * bt, ty + 0.5 * bt, zg, A.zr, NF, NF, ST, ST, CN, BK);
    }
}

/* HM10b4a2: the craftsman's design 6 (home.h CR6_*, home_cr6; the lab's mock-up, pmodel_lab --vig craftsman6): the box's parapet
 * from its soffit over the veranda's beam to the sill, its head band and roof slab (precast, one colour a house); the solid at its
 * inner end, the glass set in across the front from it and round the outer corner CR6_RETURN back, the side wall behind, dark
 * steel bars (four lights across, two down the side, a transom CR6_TRANSOM under the head). On the roof the timber deck and its
 * strip behind the box to the stair head; the stair head (precast) at the box's end behind it, its door onto the deck, its cap.
 * The annexe's glazed balcony door over its garage, the balcony's slab, the canopy over the garage door. Far: the box's band,
 * glass, head and slab, the stair head, the deck. (A solid from xa to xb, each end's face its own: o either way.) */
static void add_cr6(Ctx *C, const HInsert *in, int idx) {
    const HGraph *g = C->g;
    HCr6 A;
    if (!home_cr6(g, in, &A)) return;
    const int u = in->unit;
    const double o = A.o, S = CR6_GLASS_SET;
    const int col = (int)(in->col & 7u) | (int)HWC_PRECAST, CN = HW_CONCRETE;
    const int W_ = HF_WALL, CP = HF_COPING, NF = NOFACE, SF = HF_SOFFIT, GL = HF_GLASS, FL = HF_FLAT, ST = HF_STEP, TR = HF_TRIM, BK = 2;
    /* the deck, timber: its floor on the eave slab, its strip behind the box to the stair head's door (near: far, under a pixel) */
    if (C->lod == HSH_NEAR) {
        int s = cr2_solid(C, in, A.dxo, ST, A.dxi, ST, A.rt - 0.02, A.dk, A.dzf, A.dzb, ST, ST, ST, NF, CN, col);
        C->s[s].stepFin = HST_TIMBER;
        s = cr2_solid(C, in, A.xi - o * (CR6_DECK_GAP + 0.01), NF, A.kxi, NF, A.rt - 0.02, A.dk, A.kz0 + 0.2, A.dzb, ST, ST, ST, NF, CN, col);
        C->s[s].stepFin = HST_TIMBER;
    }
    /* the stair head: its walls to its cap, the cap out 0.1 m round; its door out onto the deck in its inner face */
    {
        const int hd = cr2_solid(C, in, A.kxi, W_, A.xe, W_, A.rt - 0.02, A.ktop, A.kz0, A.kz1, W_, W_, C->lod == HSH_FAR ? FL : NF, NF, CN, col);
        if (C->lod == HSH_NEAR) {
            cr2_solid(C, in, A.kxi - o * 0.1, W_, A.xe + o * 0.1, W_, A.ktop, A.ktop + 0.15, A.kz0 - 0.1, A.kz1 + 0.1, W_, W_, CP, SF, CN, col);
            const double m[2] = { -o, 0.0 }, e[2] = { 0.0, -o }, dw = 0.9, dh = fmin(2.05, CR6_HEAD_H - 0.3), dz = A.z0 + CR6_HEAD_DZ;
            hs_opening(C, hd, u, m, e, A.kxi, dz + o * 0.5 * dw, dw, A.dk + 0.0, A.dk + dh, 0.12, HF_DOOR, hs_opening_aux(dw, dh, 1));
            C->st.doors++;
        }
    }
    if (C->lod == HSH_FAR) {
        cr2_solid(C, in, A.xi, W_, A.xo, W_, A.bs, A.sill, A.zf, A.zb, W_, W_, NF, SF, CN, col);
        const int s = cr2_solid(C, in, A.xi, W_, A.xo, GL, A.sill, A.head, A.zf, A.zb, GL, W_, NF, NF, CN, col);
        C->s[s].aux = shared_aux(idx, HG_PLAIN);
        cr2_solid(C, in, A.xi - o * CR6_SLAB_OV, W_, A.xo + o * CR6_SLAB_OV, W_, A.head, A.slab, A.zf - CR6_SLAB_OV, A.zb + CR6_SLAB_BACK, W_, W_, FL, SF, CN, col);
        return;
    }
    /* the box: its parapet, head band and slab */
    cr2_solid(C, in, A.xi, W_, A.xo, W_, A.bs, A.sill, A.zf, A.zb, W_, W_, CP, SF, CN, col);
    cr2_solid(C, in, A.xi, W_, A.xo, W_, A.head, A.top, A.zf, A.zb, W_, W_, NF, SF, CN, col);
    cr2_solid(C, in, A.xi - o * CR6_SLAB_OV, W_, A.xo + o * CR6_SLAB_OV, W_, A.top, A.slab, A.zf - CR6_SLAB_OV, A.zb + CR6_SLAB_BACK, W_, W_, FL, SF, CN, col);
    /* the solid at its inner end, the glass (the room behind it), the side wall behind the return */
    const double xgo = A.xo - o * S, zg = A.zf + S;
    cr2_solid(C, in, A.xi, W_, A.xw, NF, A.sill, A.head, A.zf, A.zb, W_, W_, NF, NF, CN, col);
    const int gs = cr2_solid(C, in, A.xw, NF, xgo, GL, A.sill, A.head, zg, A.zb, GL, W_, NF, NF, CN, col);
    C->s[gs].aux = shared_aux(idx, HG_PLAIN);
    cr2_solid(C, in, A.xo - o * 0.3, NF, A.xo, W_, A.sill, A.head, A.zr, A.zb, W_, W_, NF, NF, CN, col);
    /* the steel: three bars between the front's four lights, one between the side's two, the corner's post, the transom */
    const double bt = 0.05, bz0 = zg - 0.045, bz1 = zg + 0.01, ty = A.head - CR6_TRANSOM;
    for (int k = 1; k < CR6_LIGHTS; ++k) {
        const double x = A.xw + (xgo - A.xw) * k / (double)CR6_LIGHTS;
        cr2_solid(C, in, x - 0.5 * bt, TR, x + 0.5 * bt, TR, A.sill, A.head, bz0, bz1, TR, NF, NF, NF, CN, BK);
    }
    {
        const double z = 0.5 * (zg + A.zr), xa = xgo - o * 0.01, xb = xgo + o * 0.045;
        cr2_solid(C, in, xa, NF, xb, TR, A.sill, A.head, z - 0.5 * bt, z + 0.5 * bt, TR, TR, NF, NF, CN, BK);
        cr2_solid(C, in, xgo - o * 0.045, NF, xgo + o * 0.045, TR, A.sill, A.head, zg - 0.045, zg + 0.045, TR, NF, NF, NF, CN, BK);
        cr2_solid(C, in, A.xw, NF, xgo, NF, ty - 0.5 * bt, ty + 0.5 * bt, bz0, bz1, TR, NF, TR, TR, CN, BK);
        cr2_solid(C, in, xa, NF, xb, TR, ty - 0.5 * bt, ty + 0.5 * bt, zg, A.zr, NF, NF, TR, TR, CN, BK);
    }
    /* the annexe's: the balcony door over the garage (glazed, its frame dark steel), the balcony's slab, the garage's canopy */
    const int ab = C->body[A.annexe][u];
    const double ax0 = fmin(A.axi, A.axo), ax1 = fmax(A.axi, A.axo), az = A.az0;
    if (ab >= 0) {
        const double m[2] = { 0.0, -1.0 }, e[2] = { 1.0, 0.0 }, dx0 = ax0 + CR6_BDOOR_IN, dw = ax1 - ax0 - 2.0 * CR6_BDOOR_IN;
        const double dh = fmin(CR6_BDOOR_H, A.ae - A.af - 0.25);
        if (dw > 0.8 && dh > 1.8) {
            hs_opening(C, ab, u, m, e, dx0, az, dw, A.af + 0.02, A.af + dh, 0.1, HF_GLASS, hs_opening_aux(dw, dh, HG_PLAIN));
            /* its frame: the jambs, a mullion and the head a hair off the glass */
            const double zf0 = az + 0.1 - 0.06, zf1 = az + 0.1 - 0.001, B = 0.06;
            const double xs[3] = { dx0, dx0 + 0.5 * dw - 0.5 * B, dx0 + dw - B };
            for (int k = 0; k < 3; ++k) cr2_solid(C, in, xs[k], TR, xs[k] + B, TR, A.af + 0.02, A.af + dh, zf0, zf1, TR, NF, TR, NF, CN, BK);
            cr2_solid(C, in, dx0, NF, dx0 + dw, NF, A.af + dh - B, A.af + dh, zf0, zf1, TR, NF, NF, TR, CN, BK);
        }
        cr2_solid(C, in, ax0 + 0.2, W_, ax1 - 0.2, W_, A.af - CR6_BALC_T, A.af, az - CR6_BALC_OUT, az + 0.02, W_, NF, CP, SF, CN, col);
        const double gt = fmin(2.1, A.ae - 0.3) + 0.2;
        cr2_solid(C, in, ax0 - 0.1, TR, ax1 + 0.1, TR, gt, gt + 0.12, az - CR6_CANOPY_OUT, az + 0.02, TR, NF, TR, TR, CN, BK);
    }
}

/* HM10b4b: the craftsman's design 3 (home.h CR3_*, home_cr3; the lab's mock-up, pmodel_lab --vig craftsman3): the shell's block
 * (home_shell.c cr3_block) and, here, the raked wall on its rubble plinth, the section over the veranda (its fascia round its
 * front and far end, its slab) and the strut under its end on its plinth, all precast but the plinths. A leaning prism: its
 * front and back faces on z, its feet xl0..xr0 on y0, its tops xl1..xr1 on y1 (the left edge's face out away from the right). */
static int cr3_lean(Ctx *C, const HInsert *in, double xl0, double xr0, double xl1, double xr1, double y0, double y1, double z0, double z1,
                    int fz0, int fz1, int ftop, int fbot, int fin, int col) {
    Solid *s = hs_solid_new(C, in->unit, -1, 0);
    s->kind = SK_INS;
    s->wallFin = (uint8_t)fin; s->wallCol = (uint8_t)col; s->trimCol = (uint8_t)col;
    for (int k = 0; k < 2; ++k) {
        const double xa = k ? xr0 : xl0, xb = k ? xr1 : xl1, oth = k ? 0.5 * (xl0 + xl1) : 0.5 * (xr0 + xr1);
        double nx = y1 - y0, ny = -(xb - xa);
        if (nx * (oth - xa) + ny * (0.5 * (y0 + y1) - y0) > 0.0) { nx = -nx; ny = -ny; }
        hs_plane(s, nx, ny, 0, xa, y0, 0, HF_WALL);
    }
    hs_plane(s, 0, 0, -1, 0, 0, z0, fz0);
    hs_plane(s, 0, 0, 1, 0, 0, z1, fz1);
    hs_plane(s, 0, 1, 0, 0, y1, 0, ftop);
    hs_plane(s, 0, -1, 0, 0, y0, 0, fbot);
    for (int i = 0; i < s->np; ++i) s->noWin[i] = 1;
    hs_lift(s, C->dy ? C->dy[in->unit] : 0.0);
    return (int)(s - C->s);
}
static void add_cr3(Ctx *C, const HInsert *in, int idx) {
    (void)idx;
    const HGraph *g = C->g;
    HCr3 A;
    if (!home_cr3(g, in, &A)) return;
    const int u = in->unit;
    const double o = A.o, fall = -g->unit[u].fall, rz0 = A.z0 - CR3_RAKE_Z1, rz1 = A.z0 + CR3_RAKE_Z0;
    const int col = (int)(in->col & 7u) | (int)HWC_PRECAST, CN = HW_CONCRETE;
    const int W_ = HF_WALL, NF = NOFACE, FL = HF_FLAT, ST = HF_STEP;
    const int rb = C->fin[u].zoneFin == HW_RUBBLE ? C->fin[u].zoneCol : 0;
    /* the raked wall and its plinth */
    cr3_lean(C, in, A.rl0, A.rr0, A.rl1, A.rr1, A.P, A.top, rz0, rz1, W_, W_, NF, NF, CN, col);
    {
        const int s = cr2_solid(C, in, A.rl0 - o * 0.1, W_, A.rr0 + o * 0.1, W_, fall, A.P, rz0 - 0.1, rz1 + 0.1, W_, W_, ST, NF, HW_RUBBLE, rb);
        C->s[s].stepFin = HST_STONE;
    }
    /* the section: its fascia, its far end, its slab */
    const double sxf = A.xf - o * CR3_SEC_PAST, xp = A.xb + o * CR3_PIER, sb = A.sy1 - CR3_SEC_T;
    if (C->lod == HSH_FAR) {
        cr2_solid(C, in, sxf, W_, xp, W_, sb, A.sy1, A.pz, A.z0, W_, NF, FL, W_, CN, col);
        return;
    }
    cr2_solid(C, in, sxf, W_, xp, W_, A.sy0, A.sy1, A.pz, A.pz + CR3_SEC_T, W_, W_, FL, W_, CN, col);
    cr2_solid(C, in, sxf, W_, sxf + o * CR3_SEC_T, W_, A.sy0, A.sy1, A.pz + CR3_SEC_T, A.z0, NF, W_, FL, W_, CN, col);
    cr2_solid(C, in, sxf + o * CR3_SEC_T, NF, A.xb, W_, sb, A.sy1, A.pz + CR3_SEC_T, A.z0, NF, W_, FL, W_, CN, col);
    /* the strut, its foot on its plinth by the deck's end, its top under the section's end; the plinth */
    {
        const double xs0 = A.xb + o * CR3_STRUT_IN, xs1 = xs0 + o * CR3_STRUT_W, dx = -o * CR3_STRUT_LEAN;
        cr3_lean(C, in, xs0, xs1, xs0 + dx, xs1 + dx, A.P, A.sy0 + 0.05, A.pz + 0.15, A.z0, W_, NF, W_, NF, CN, col);
        const int s = cr2_solid(C, in, A.xb + o * CR3_VER_PAST, W_, A.xb + o * (CR3_VER_PAST + 0.3), W_, fall, A.P, A.pz, A.z0, W_, NF, ST, NF, HW_RUBBLE, rb);
        C->s[s].stepFin = HST_STONE;
    }
}

/* HM10b4b: the craftsman's design 4 (home.h CR4_*, home_cr4; the lab's mock-up, pmodel_lab --vig craftsman4): the veranda's
 * precast beam across the front and round the corner pier back along the side, the porch's and the canopy's slabs on it; the front
 * gable's band of glass (a trapezoid cut in the main's gable, its glass at its back) under steel mullions, a transom and a head
 * bar proud of the face; the attic room astride the ridge in the house's boards, its bands of lights (kit frames) stepping up over
 * the roofs that meet its walls, its thin slab out all round; the wall dormer at o (the end wall carried up, a window in it, its
 * gable to the ridge in line with the room's top, its cheeks off the slope) under its two slabs back into the room; the stack
 * behind the room (precast) under its cap; the louvre room's timber base boards. Far: the beam and slabs as two boxes, the band,
 * the room and its slab, the dormer under a plain roof, the stack. */
static int cr4_new(Ctx *C, const HInsert *in, int fin, int col) {
    Solid *s = hs_solid_new(C, in->unit, -1, 0);
    s->kind = SK_INS;
    s->wallFin = (uint8_t)fin; s->wallCol = (uint8_t)col; s->trimCol = (uint8_t)col;
    return (int)(s - C->s);
}
static void cr4_end(Ctx *C, const HInsert *in, int si) {
    Solid *s = &C->s[si];
    for (int i = 0; i < s->np; ++i) s->noWin[i] = 1;
    hs_lift(s, C->dy ? C->dy[in->unit] : 0.0);
}
/* ...a steel bar on a wall (out of plane m.p = at, along e): s0..s1 along, its foot rising y0a..y0b and its head y1a..y1b over
 * that, out0..out1 proud */
static void cr4_bar(Ctx *C, const HInsert *in, const double m[2], const double e[2], double at, double s0, double s1,
                    double y0a, double y0b, double y1a, double y1b, double out0, double out1) {
    if (s1 - s0 < 0.01) return;
    const int si = cr4_new(C, in, HW_CONCRETE, 2);
    Solid *s = &C->s[si];
    const double k0 = (y0b - y0a) / (s1 - s0), k1 = (y1b - y1a) / (s1 - s0);
    const int TR = HF_TRIM;
    const double p0x = at * m[0] + s0 * e[0], p0z = at * m[1] + s0 * e[1];
    hs_plane(s, e[0], 0, e[1], at * m[0] + s1 * e[0], 0, at * m[1] + s1 * e[1], TR);
    hs_plane(s, -e[0], 0, -e[1], p0x, 0, p0z, TR);
    hs_plane(s, m[0], 0, m[1], (at + out1) * m[0], 0, (at + out1) * m[1], TR);
    hs_plane(s, -m[0], 0, -m[1], (at + out0) * m[0], 0, (at + out0) * m[1], NOFACE);
    hs_plane(s, -k1 * e[0], 1, -k1 * e[1], p0x, y1a, p0z, TR);
    hs_plane(s, k0 * e[0], -1, k0 * e[1], p0x, y0a, p0z, TR);
    cr4_end(C, in, si);
}
/* ...a band of glass in host's wall (out of plane m.p = at, along e) from g0 to g1 along, wy0 to wy1 up, its sill stepping up
 * over a roof that meets the wall, peaked at (spk, ypk) and falling k each side (the mock-up's cr_peak_band): cut as two
 * openings, the peak's side of each its sill's slope (HF_REVEAL), wall between them where the sill nears the head; steel
 * mullions (nm bays), a transom at tr over the glass that reaches under it, sills and a head proud of the face */
static void cr4_band(Ctx *C, const HInsert *in, int host, const double m[2], const double e[2], double at, double g0, double g1,
                     double wy0, double wy1, double spk, double ypk, double k, int nm, double tr) {
    const int u = in->unit;
    const double dy = C->dy ? C->dy[u] : 0.0, top = wy1 - 0.25, bt = 0.07, o0 = 0.025, o1 = 0.07;
    const double dt = ypk > top ? (ypk - top) / k : 0.0;
#define SILL(x) fmax(wy0, ypk - fabs((x) - spk) * k)
    for (int side = 0; side < 2; ++side) {
        const double a = side ? fmax(g0, spk + dt) : g0, b = side ? g1 : fmin(g1, spk - dt);
        if (b - a < 0.3) continue;
        const double cx = at * m[0] + a * e[0], cz = at * m[1] + a * e[1];
        const int r = hs_opening(C, host, u, m, e, cx, cz, b - a, wy0, wy1, 0.12, HF_GLASS, hs_opening_aux(b - a, wy1 - wy0, HG_PLAIN));
        if (r < 0) continue;
        C->st.windows++;
        const double sg = side ? -1.0 : 1.0, qx = at * m[0] + spk * e[0], qz = at * m[1] + spk * e[1];
        if (SILL(a) > wy0 + 0.005 || SILL(b) > wy0 + 0.005) hs_plane(&C->s[r], sg * k * e[0], -1, sg * k * e[1], qx, ypk + dy, qz, HF_REVEAL);
        /* its steel: the sill (in two where it bends at wy0), the transom, the head */
        const double kn = side ? spk + (ypk - wy0) / k : spk - (ypk - wy0) / k;
        if (kn > a + 0.01 && kn < b - 0.01) {
            cr4_bar(C, in, m, e, at, a, kn, SILL(a), SILL(kn), SILL(a) + bt, SILL(kn) + bt, o0, o1);
            cr4_bar(C, in, m, e, at, kn, b, SILL(kn), SILL(b), SILL(kn) + bt, SILL(b) + bt, o0, o1);
        } else cr4_bar(C, in, m, e, at, a, b, SILL(a), SILL(b), SILL(a) + bt, SILL(b) + bt, o0, o1);
        double ta = a, tb = b;   /* the transom over the glass reaching under it */
        if (tr - 0.1 < ypk) { const double xt = (ypk - (tr - 0.1)) / k; if (side) ta = fmax(a, spk + xt); else tb = fmin(b, spk - xt); }
        if (tb - ta > 0.2) cr4_bar(C, in, m, e, at, ta, tb, tr - 0.5 * bt, tr - 0.5 * bt, tr + 0.5 * bt, tr + 0.5 * bt, o0, o1);
        cr4_bar(C, in, m, e, at, a, b, wy1 - bt, wy1 - bt, wy1, wy1, o0, o1);
        /* mullions: its ends and the bays' */
        for (int i = 0; i <= nm + 1; ++i) {
            const double x = i == nm + 1 ? (side ? a : b) : g0 + (g1 - g0) * i / nm;
            if (x < a - 0.001 || x > b + 0.001) continue;
            const double xa = fmin(fmax(x - 0.5 * bt, a), b - bt);
            const double ft = fmax(SILL(xa), SILL(xa + bt)) + bt;
            if (wy1 - bt - ft > 0.1) cr4_bar(C, in, m, e, at, xa, xa + bt, ft, ft, wy1 - bt, wy1 - bt, o0, o1);
        }
    }
#undef SILL
}
static void add_cr4(Ctx *C, const HInsert *in, int idx) {
    (void)idx;
    const HGraph *g = C->g;
    HCr4 A;
    if (!home_cr4(g, in, &A)) return;
    const int u = in->unit, far = C->lod == HSH_FAR;
    const double o = A.o;
    const int col = (int)(in->col & 7u) | (int)HWC_PRECAST, CN = HW_CONCRETE;
    const int W_ = HF_WALL, NF = NOFACE, FL = HF_FLAT, SF = HF_SOFFIT, TR = HF_TRIM, BK = 2, CP = HF_COPING, FA = HF_FASCIA;
    const HFinish *fn = &C->fin[u];
    const int bf = fn->wall == HW_SIDING || fn->wall == HW_SHINGLE ? fn->wall : HW_SIDING, bc = fn->wallCol;
    /* the veranda's roof: the beam across, its return and the canopy, the slabs */
    {
        const double xa = A.xf - o * CR4_BEAM_PAST, xo = A.xe + o * CR4_BEAM_OUT, xi = A.xe + o * CR4_BEAM_IN;
        const double bz0 = A.zc - 0.25, bz1 = A.zc + 0.2, zk = A.z0 + CR4_CANOPY, sl = A.by1 - CR4_SLAB_T;
        if (far) {
            cr2_solid(C, in, xa, W_, xo, W_, A.by0, A.by1, bz0, A.z0, W_, NF, FL, W_, CN, col);
            cr2_solid(C, in, A.xe, NF, xo, W_, A.by0, A.by1, A.z0, zk, NF, W_, FL, W_, CN, col);
        } else {
            cr2_solid(C, in, xa, W_, xo, W_, A.by0, A.by1, bz0, bz1, W_, W_, FL, W_, CN, col);
            cr2_solid(C, in, xi, W_, xo, W_, A.by0, A.by1, bz1, zk, NF, W_, FL, W_, CN, col);
            cr2_solid(C, in, xa, W_, xi, NF, sl, A.by1, bz1, A.z0, NF, NF, FL, SF, CN, col);
            cr2_solid(C, in, A.xe, NF, xi, NF, sl, A.by1, A.z0, zk, NF, W_, FL, SF, CN, col);
        }
    }
    /* the gable's band: a trapezoid cut, its sides along the rakes CR4_BAND_IN in; its steel proud of the face */
    {
        const int body = C->body[A.main][u];
        const double mx0 = fmin(A.xf, A.xe), mx1 = fmax(A.xf, A.xe), dy = C->dy ? C->dy[u] : 0.0;
        const double ia = (A.ga - A.E) / A.tp + CR4_BAND_IN, ib = (A.gb - A.E) / A.tp + CR4_BAND_IN;
        const double bx0 = mx0 + ia, bx1 = mx1 - ia;
        const double m[2] = { 0.0, -1.0 }, e[2] = { 1.0, 0.0 };
        const int r = body >= 0 && bx1 - bx0 > 1.5 ? hs_opening(C, body, u, m, e, bx0, A.z0, bx1 - bx0, A.ga, A.gb, 0.12, HF_GLASS,
                                                               hs_opening_aux(bx1 - bx0, A.gb - A.ga, HG_PLAIN)) : -1;
        if (r >= 0) {
            Solid *s = &C->s[r];
            hs_plane(s, -1.0, 1.0 / A.tp, 0.0, mx0 + CR4_BAND_IN, A.E + dy, A.z0, HF_REVEAL);
            hs_plane(s, 1.0, 1.0 / A.tp, 0.0, mx1 - CR4_BAND_IN, A.E + dy, A.z0, HF_REVEAL);
            C->st.windows++;
            if (!far) {
                const double bt = 0.08, z0b = A.z0 - 0.07, z1b = A.z0 - 0.025;
                for (int k = 1; k < 6; ++k) {
                    const double x = bx0 + (bx1 - bx0) * k / 6.0, top = fmin(A.gb, A.E + (fmin(x - mx0, mx1 - x) - CR4_BAND_IN) * A.tp);
                    if (top - A.ga > 0.3) cr2_solid(C, in, x - 0.5 * bt, TR, x + 0.5 * bt, TR, A.ga, top, z0b, z1b, TR, NF, NF, NF, CN, BK);
                }
                cr2_solid(C, in, bx0, TR, bx1, TR, A.ga, A.ga + bt, z0b, z1b, TR, NF, TR, TR, CN, BK);
                const double yt = A.ga + 0.8, it = (yt - A.E) / A.tp + CR4_BAND_IN;
                cr2_solid(C, in, mx0 + it, TR, mx1 - it, TR, yt - 0.5 * bt, yt + 0.5 * bt, z0b, z1b, TR, NF, TR, TR, CN, BK);
                cr2_solid(C, in, mx0 + ib, TR, mx1 - ib, TR, A.gb - bt, A.gb, z0b, z1b, TR, NF, TR, TR, CN, BK);
            }
        }
    }
    /* the attic room: its walls (the house's boards), its slab out all round */
    const int room = cr2_solid(C, in, A.rx0, W_, A.rx1, W_, A.E - 0.1, A.ue, A.rz0, A.rz1, W_, W_, NF, NF, bf, bc);
    {
        const double eo = CR4_ROOM_EAVE;
        const int s = cr2_solid(C, in, A.rx0 - eo, FA, A.rx1 + eo, FA, A.ue, A.rtop, A.rz0 - eo, A.rz1 + eo, FA, FA, FL, SF, bf, bc);
        C->s[s].trimCol = (uint8_t)fn->trimCol;
    }
    /* the dormer: its body (its face the end wall's, carried up; its gable to dR; its cheeks off the slope) */
    const double dzc = 0.5 * (A.dz0 + A.dz1), dh = 0.5 * (A.dz1 - A.dz0), dk = (A.dR - A.dE) / dh, xin = A.xf + o * CR4_DORM_IN * A.W;
    int dorm;
    {
        dorm = cr4_new(C, in, bf, bc);
        Solid *s = &C->s[dorm];
        const int rf = far ? HF_ROOF : NF;
        hs_plane(s, o, 0, 0, A.xe, 0, 0, W_);
        hs_plane(s, -o, 0, 0, xin, 0, 0, NF);
        hs_plane(s, 0, 0, -1, 0, 0, A.dz0, W_);
        hs_plane(s, 0, 0, 1, 0, 0, A.dz1, W_);
        hs_plane(s, 0, -1, 0, 0, A.E - 0.3, 0, NF);
        hs_plane(s, 0, 1, -dk, 0, A.dE, A.dz0, rf);
        hs_plane(s, 0, 1, dk, 0, A.dE, A.dz1, rf);
        cr4_end(C, in, dorm);
    }
    /* ...its roof: two slabs meeting in a sharp ridge at the room's top, out past its face and its ends, back into the room */
    if (!far) {
        const double n = sqrt(1.0 + dk * dk), tv = 0.12 * n, xb = A.xe + o * CR4_DORM_BARGE;
        for (int side = 0; side < 2; ++side) {
            const double sg = side ? 1.0 : -1.0, ze = side ? A.dz1 + CR4_DORM_OV : A.dz0 - CR4_DORM_OV;
            const int si = cr4_new(C, in, bf, bc);
            Solid *s = &C->s[si];
            s->trimCol = (uint8_t)fn->trimCol;
            hs_plane(s, 0, 1, sg * dk, 0, A.rtop, dzc, HF_ROOF);
            hs_plane(s, 0, -1, -sg * dk, 0, A.rtop - tv, dzc, SF);
            hs_plane(s, 0, 0, -sg, 0, 0, dzc, NF);
            hs_plane(s, 0, 0, sg, 0, 0, ze, FA);
            hs_plane(s, o, 0, 0, xb, 0, 0, FA);
            hs_plane(s, -o, 0, 0, xin, 0, 0, NF);
            cr4_end(C, in, si);
        }
    }
    /* the stack and its cap */
    cr2_solid(C, in, A.kx0, W_, A.kx1, W_, A.E - 0.1, A.kt, A.kz0, A.kz1, W_, W_, far ? CP : NF, NF, CN, col);
    if (!far) cr2_solid(C, in, A.kx0 - 0.08, W_, A.kx1 + 0.08, W_, A.kt - 0.15, A.kt, A.kz0 - 0.08, A.kz1 + 0.08, W_, W_, CP, W_, CN, col);
    if (far) return;
    /* the room's lights: the front's and o's sills stepping up over the roofs that meet them (the front's over the main's
     * ridge, o's over the dormer's), the far side's whole; the back none; the mock-up's bands (cr_peak_band) */
    {
        const double ca = 0.18, tr = A.wy1 - 0.35;
        const double mf[2] = { 0.0, -1.0 }, ef[2] = { 1.0, 0.0 };
        cr4_band(C, in, room, mf, ef, -A.rz0, A.rx0 + ca, A.rx1 - ca, A.wy0, A.wy1, A.cx, A.apex + 0.2, A.tp, 4, tr);
        const double xo = o > 0.0 ? A.rx1 : A.rx0, xfar = o > 0.0 ? A.rx0 : A.rx1;
        const double mo[2] = { o, 0.0 }, eo[2] = { 0.0, o }, mfa[2] = { -o, 0.0 }, efa[2] = { 0.0, -o };
        const double sa = fmin(o * (A.rz0 + ca), o * (A.rz1 - 0.4)), sb = fmax(o * (A.rz0 + ca), o * (A.rz1 - 0.4));
        cr4_band(C, in, room, mo, eo, o * xo, sa, sb, A.wy0, A.wy1, o * dzc, A.dR + 0.15, dk, 4, tr);
        const double fa = fmin(-o * (A.rz0 + ca), -o * (A.rz1 - 0.4)), fb = fmax(-o * (A.rz0 + ca), -o * (A.rz1 - 0.4));
        cr4_band(C, in, room, mfa, efa, -o * xfar, fa, fb, A.wy0, A.wy1, fa - 10.0, A.wy0, 1.0, 4, tr);
    }
    /* the dormer's window */
    {
        const double mo[2] = { o, 0.0 }, eo[2] = { 0.0, o }, w = fmin(1.6, 2.0 * dh - 1.0);
        hs_window(C, dorm, u, A.main, 1, mo, eo, o * A.xe, fmin(o * (dzc - 0.5 * w), o * (dzc + 0.5 * w)), w, A.E + 0.2, A.dE - 0.1, A.fl);
    }
    /* the louvre room's timber base: its front, its outer side, its inner side behind its door */
    {
        const double lz = A.z0 - CR4_LOUVRE_D, xo = A.xe - o * 0.05, tb = 0.06, yb = A.P + 0.85;
        cr2_solid(C, in, A.lx, W_, xo, W_, A.P, yb, lz, lz + tb, W_, NF, CP, NF, HW_TIMBER, 0);
        cr2_solid(C, in, xo - o * tb, W_, xo, W_, A.P, yb, lz + tb, A.z0, NF, NF, CP, NF, HW_TIMBER, 0);
        cr2_solid(C, in, A.lx, W_, A.lx + o * tb, W_, A.P, yb, lz + tb, A.z0 - 1.25, NF, W_, CP, NF, HW_TIMBER, 0);
    }
}

/* HM10b4b: the craftsman's design 5 (home.h CR5_*, home_cr5; the lab's mock-up, pmodel_lab --vig craftsman5): the bay round its
 * centre, its arc (ae..aw) in CR5_FACETS chords and the rest of the circle (in the house) in three without faces: rubble from the
 * ground to the sill, a sill band, the casements' glass CR5_GLASS_IN in (the breeze blocks in front of o's: cr5_dress), a head
 * band to the soffit, timber mullions at the facets' joints; the veranda's timber beam under the soffit; the shed dormer in the
 * front slope (its face in the house's boards with five sashes, its flat roof out over its face and cheeks); the plant base on
 * o's slope behind the ridge's front end. Far: the bay one prism of glass over its rubble, the dormer, the base. */
static int cr5_prism(Ctx *C, const HInsert *in, const HCr5 *A, int nf, double r, double y0, double y1, int arc, int top, int bot, int fin, int col) {
    const int si = cr4_new(C, in, fin, col);
    Solid *s = &C->s[si];
    const double rest = 2.0 * PI_D - (A->aw - A->ae);
    /* (its arc's joints: evenly from ae to aw; a coarse arc's (far) its first at the bay's outermost point, so no chord runs
     * along the end wall that the bay meets nearly tangent) */
    double ang[CR5_FACETS + 1];
    for (int k = 0; k <= nf; ++k)
        ang[k] = nf < CR5_FACETS ? (k == 0 ? A->ae : A->aw * (k - 1) / (nf - 1)) : A->ae + (A->aw - A->ae) * k / nf;
    for (int k = 0; k < nf + 3; ++k) {
        const double a = k < nf ? ang[k] : A->aw + rest * (k - nf) / 3.0;
        const double b = k < nf ? ang[k + 1] : A->aw + rest * (k - nf + 1) / 3.0;
        const double am = 0.5 * (a + b), nx = A->o * cos(am), nz = -sin(am), d = r * cos(0.5 * (b - a));
        hs_plane(s, nx, 0, nz, A->bcx + nx * d, 0, A->bcz + nz * d, k < nf ? arc : NOFACE);
    }
    hs_plane(s, 0, 1, 0, 0, y1, 0, top);
    hs_plane(s, 0, -1, 0, 0, y0, 0, bot);
    cr4_end(C, in, si);
    return si;
}
static void add_cr5(Ctx *C, const HInsert *in, int idx) {
    const HGraph *g = C->g;
    HCr5 A;
    if (!home_cr5(g, in, &A)) return;
    const int u = in->unit, far = C->lod == HSH_FAR;
    const double o = A.o, br = CR5_BAY_R, rg = br - CR5_GLASS_IN;
    const HFinish *fn = &C->fin[u];
    const int band = (int)(home_cr4_precast(g, u) & 7u) | (int)HWC_PRECAST, CN = HW_CONCRETE;
    const int rub = fn->zoneFin == HW_RUBBLE ? fn->zoneCol : 0;
    const int bf = fn->wall == HW_SIDING || fn->wall == HW_SHINGLE ? fn->wall : HW_SIDING, bc = fn->wallCol;
    const int W_ = HF_WALL, NF = NOFACE, TR = HF_TRIM;
    /* the bay */
    if (far) {
        cr5_prism(C, in, &A, 5, br, -0.3, A.sill, W_, NF, NF, HW_RUBBLE, rub);
        const int gi = cr5_prism(C, in, &A, 5, br, A.sill, A.ey, HF_GLASS, NF, NF, CN, band);
        C->s[gi].aux = shared_aux(idx, HG_CASEMENT);
    } else {
        cr5_prism(C, in, &A, CR5_FACETS, br, -0.3, A.sill, W_, NF, NF, HW_RUBBLE, rub);
        cr5_prism(C, in, &A, CR5_FACETS, br + 0.05, A.sill, A.sill + 0.1, W_, HF_COPING, HF_SOFFIT, CN, band);
        const int gi = cr5_prism(C, in, &A, CR5_FACETS, rg, A.sill + 0.1, A.head, HF_GLASS, NF, NF, CN, band);
        C->s[gi].aux = shared_aux(idx, HG_CASEMENT);
        C->s[gi].trimCol = (uint8_t)fn->trimCol;
        cr5_prism(C, in, &A, CR5_FACETS, br, A.head, A.ey, W_, NF, HF_SOFFIT, CN, band);
        /* the mullions: timber at each joint, proud of the glass */
        for (int k = 0; k <= CR5_FACETS; ++k) {
            const double a = A.ae + (A.aw - A.ae) * k / CR5_FACETS, nx = o * cos(a), nz = -sin(a), tx = -nz, tz = nx;
            const double c = rg * cos(0.5 * (A.aw - A.ae) / CR5_FACETS), px = A.bcx + nx * c, pz = A.bcz + nz * c;
            const int si = cr4_new(C, in, CN, band);
            Solid *m = &C->s[si];
            m->trimCol = (uint8_t)fn->trimCol;
            hs_plane(m, nx, 0, nz, px + nx * 0.06, 0, pz + nz * 0.06, TR);
            hs_plane(m, -nx, 0, -nz, px - nx * 0.05, 0, pz - nz * 0.05, NF);
            hs_plane(m, tx, 0, tz, px + tx * 0.045, 0, pz + tz * 0.045, TR);
            hs_plane(m, -tx, 0, -tz, px - tx * 0.045, 0, pz - tz * 0.045, TR);
            hs_plane(m, 0, 1, 0, 0, A.head, 0, NF);
            hs_plane(m, 0, -1, 0, 0, A.sill + 0.1, 0, NF);
            cr4_end(C, in, si);
        }
        C->st.windows += CR5_FACETS - CR5_BREEZE;
    }
    /* the veranda's beam under the soffit, from past the far end to its pier by the bay */
    if (!far) {
        const int si = cr2_solid(C, in, A.xf - o * 0.3, TR, A.xw - o * 0.02, TR, A.ey - CR5_BEAM, A.ey, A.zc - 0.5 * CR5_BEAM, A.zc + 0.5 * CR5_BEAM, TR, TR, NF, TR, CN, band);
        C->s[si].trimCol = (uint8_t)fn->trimCol;
    }
    /* the shed dormer: its body (its face and cheeks), its sashes, its roof */
    {
        const int body = cr2_solid(C, in, A.dx0, W_, A.dx1, W_, A.fy - 0.3, A.de, A.fz, A.bz, W_, NF, NF, NF, bf, bc);
        const int rs = cr2_solid(C, in, A.dx0 - 0.4, HF_FASCIA, A.dx1 + 0.4, HF_FASCIA, A.de, A.de + 0.3, A.fz - 0.45, A.bz + 0.2,
                                 HF_FASCIA, NF, far ? HF_ROOF : HF_FLAT, HF_SOFFIT, bf, bc);
        C->s[rs].trimCol = (uint8_t)fn->trimCol;
        if (!far) {
            const double mf[2] = { 0.0, -1.0 }, ef[2] = { 1.0, 0.0 };
            hs_ribbon(C, body, u, A.main, 1, mf, ef, -A.fz, A.dx0 + 0.25, A.dx1 - A.dx0 - 0.5, A.fy + 0.15, A.de - 0.2, A.ey + 0.3);
        }
    }
    /* the plant base */
    cr2_solid(C, in, A.kx0, W_, A.kx1, W_, A.ky0, A.ky1, A.kz0, A.kz1, W_, W_, HF_COPING, NF, CN, band);
}

/* A rounded bay near: bands of one plan, the glass between them in, a cornice out over its top. */
static void add_round(Ctx *C, const HInsert *in, int idx, double y0, double y1) {
    const HGraph *g = C->g;
    const int ground = in->s0 == 0;
    int K = (int)floor(in->r / 0.3 + 0.5);
    K = K < 3 ? 3 : K > 6 ? 6 : K;
    Plan P;
    plan_round(in, K, &P);
    const double top = y1 - 0.18;
    double cur = y0;
    for (int k = in->s0; k <= in->s1; ++k) {
        float sl, hd;
        if (!home_insert_window(g, in, k, &sl, &hd) || hd > top - 0.05) continue;
        if (sl - cur > 0.02) plan_solid(C, in, &P, 0.0, cur, sl, HF_WALL, HF_WALL, cur <= y0 && ground ? NOFACE : HF_WALL);
        const int s = plan_solid(C, in, &P, -GLASS_IN, sl, hd, HF_GLASS, NOFACE, NOFACE);
        C->s[s].aux = shared_aux(idx, HG_CURTAIN);
        C->s[s].trimCol = (uint8_t)(hash_combine((uint32_t)in->unit, 0x7C0Du + (uint32_t)idx) % 3u == 0u ? 0 : 4);   /* white or grey frames */
        cur = hd;
    }
    plan_solid(C, in, &P, 0.0, cur, top, HF_WALL, HF_WALL, cur <= y0 && ground ? NOFACE : HF_WALL);
    plan_solid(C, in, &P, CORNICE, top, y1, HF_COPING, HF_COPING, HF_WALL);
}

/* HM5c2b: a member kind's members (home_insert_members), each a convex solid of the insertion's concrete: its faces in the
 * wall none, its upper faces copings; a hexagon's glass a pane on its front only (the rings bury its sides). Far, only the
 * honeycomb's glass: the frames', fins' and strips' members are under a pixel there. */
static void add_members(Ctx *C, const HInsert *in, int idx) {
    const HGraph *g = C->g;
    HMember M[HG_MAX_MEMBERS];
    const int n = home_insert_members(g, in, M, HG_MAX_MEMBERS);
    const double dy = C->dy ? C->dy[in->unit] : 0.0;
    /* HM5c2c1: a stair's treads and landings are steps (tiled on some of the Southern European and colonial ones), a steel
     * stair painted steel all over; far, its flights' slabs, stringers, landings, upstands and columns (not its steps) */
    const int stair = in->kind == HI_STAIRS, steel = stair && in->cage;
    const uint32_t sh = hash_combine((uint32_t)in->unit, 0x7C0Eu + (uint32_t)idx);
    const int side = steel ? HF_TRIM : HF_WALL;
    float wex, wez, wnx, wnz, fx0, fz0;   /* its wall's frame: along, out, the face at 0 along it */
    home_ins_axes(in, &wex, &wez, &wnx, &wnz);
    home_ins_point(in, 0.0f, 0.0f, &fx0, &fz0);
    for (int k = 0; k < n; ++k) {
        const HMember *e = &M[k];
        const int glass = e->role == HMR_GLASS;
        const int big = e->role == HMR_FLIGHT || e->role == HMR_LANDING || e->role == HMR_UPSTAND || e->role == HMR_LEG || e->role == HMR_STRINGER;
        if (C->lod == HSH_FAR && !glass && !(stair && big)) continue;
        const int stepTop = stair && !steel && (e->role == HMR_STEP || e->role == HMR_LANDING || e->role == HMR_FLIGHT);
        const int top = steel ? HF_TRIM : stepTop ? HF_STEP : HF_COPING;
        Solid *s = hs_solid_new(C, in->unit, -1, 0);
        s->kind = SK_INS;
        s->wallFin = in->fin; s->wallCol = in->col; s->trimCol = (uint8_t)(steel ? in->col : sh % 3u == 0u ? 0 : 4);
        s->stepFin = (uint8_t)((g->style == HS_SEU_VILLA || g->style == HS_COLONIAL) && (sh >> 4 & 1u) ? HST_TILE : HST_CONCRETE);
        for (int i = 0; i < e->n; ++i) {
            const int j = (i + 1) % e->n;
            const double ex = e->p[j][0] - e->p[i][0], ey = e->p[j][1] - e->p[i][1], L = sqrt(ex * ex + ey * ey);
            if (L < 1e-6) continue;
            const double nx = ey / L, ny = -ex / L;   /* outward of an anticlockwise outline */
            if (e->axis == HMB_ELEV) {
                const int sunk = ny < -0.7 && e->p[i][1] <= 0.01f;   /* a leg's foot on the ground */
                const int surf = glass || sunk ? NOFACE : ny > 0.7 ? top : side;
                /* (along its wall: HM5c2c1's stairs stand against any wall; the rest the front, e (1, 0)) */
                hs_plane(s, nx * wex, ny, nx * wez, fx0 + e->p[i][0] * wex, e->p[i][1], fz0 + e->p[i][0] * wez, surf);
            } else {
                /* plan: (x, out) to (x, z = in->z - out): the out axis turned over */
                const int inwall = e->p[i][1] <= 0.0f && e->p[j][1] <= 0.0f;
                hs_plane(s, nx, 0.0, -ny, e->p[i][0], 0.0, in->z - e->p[i][1], inwall ? NOFACE : HF_WALL);
            }
        }
        if (e->axis == HMB_ELEV) {
            hs_plane(s, wnx, 0.0, wnz, fx0 + e->a1 * wnx, 0.0, fz0 + e->a1 * wnz, glass ? HF_GLASS : side);
            hs_plane(s, -wnx, 0.0, -wnz, fx0 + e->a0 * wnx, 0.0, fz0 + e->a0 * wnz, e->a0 <= 0.0f ? NOFACE : side);
        } else {
            hs_plane(s, 0.0, 1.0, 0.0, 0.0, e->a1, 0.0, HF_COPING);
            hs_plane(s, 0.0, -1.0, 0.0, 0.0, e->a0, 0.0, e->a0 < 0.05f ? NOFACE : HF_WALL);
        }
        for (int i = 0; i < s->np; ++i) s->noWin[i] = 1;
        if (glass) s->aux = shared_aux(idx, HG_PLAIN);
        hs_lift(s, dy);
    }
}

/* HM5c2c1: a stair's doors, cut in the main's body at its landings (near): the unit's door colour, panelled or glazed over */
static void add_stair_doors(Ctx *C, const HInsert *in, int idx) {
    const HGraph *g = C->g;
    const int host = C->body[in->vol][in->unit];
    if (host < 0) return;
    int fk[4];
    float fx[4];
    const int n = home_insert_doors(g, in, fk, fx, 4);
    /* its wall's outward normal m and the way along it an opening runs, e = (-m.z, m.x) (add_windows' convention) */
    float ex, ez, nx, nz;
    home_ins_axes(in, &ex, &ez, &nx, &nz);
    const double m[2] = { nx, nz }, e[2] = { -nz, nx };
    const int pat = (int)(hash_combine((uint32_t)in->unit, 0xD00Cu + (uint32_t)idx) & 1u);
    for (int k = 0; k < n; ++k) {
        const double f = g->plinth + fk[k] * g->storeyH;
        float cx, cz;
        home_ins_point(in, fx[k], 0.0f, &cx, &cz);
        hs_opening(C, host, in->unit, m, e, cx - e[0] * 0.5 * INS_DOOR_W, cz - e[1] * 0.5 * INS_DOOR_W, INS_DOOR_W, f, f + INS_DOOR_H, 0.12, HF_DOOR,
                   hs_opening_aux(INS_DOOR_W, INS_DOOR_H, pat));
        C->st.doors++;
    }
}

/* A box of the tower's x0..x1, z0..z1, ya..yb, every side a face (surf), its top `top` and bottom `bot` */
static int tower_box(Ctx *C, const HInsert *in, double x0, double z0, double x1, double z1, double ya, double yb, int surf, int top, int bot, int back) {
    Solid *s = hs_solid_new(C, in->unit, -1, 0);
    s->kind = SK_INS;
    s->wallFin = in->fin; s->wallCol = in->col; s->trimCol = in->col;
    hs_plane(s, -1, 0, 0, x0, 0, 0, surf);
    hs_plane(s, 1, 0, 0, x1, 0, 0, surf);
    hs_plane(s, 0, 0, -1, 0, 0, z0, surf);
    hs_plane(s, 0, 0, 1, 0, 0, z1, back);
    hs_plane(s, 0, 1, 0, 0, yb, 0, top);
    hs_plane(s, 0, -1, 0, 0, ya, 0, bot);
    for (int i = 0; i < s->np; ++i) s->noWin[i] = 1;
    hs_lift(s, C->dy ? C->dy[in->unit] : 0.0);
    return (int)(s - C->s);
}

/* HM10: a glass stair tower's glass ya..yb in the box x0..x1, z0..z1: its front and its two sides each a pane of their own,
 * tagged with the face and the tower's inside (house_surf.h HOUSE_STAIR_TOWER); the sides' panes the front's 2 cm inside
 * (the corner posts cover the joint). The front's aux `fa` (a ground storey's its door's); the sides' always HG_STAIR. */
static int face6(Ctx *C, const HInsert *in, double x0, double y0, double z0, double x1, double y1, double z1, const int f[6], int fin, int col);
static uint8_t tower_other(double v) { return (uint8_t)((uint32_t)fmax(0.0, fmin(15.0, (v - 1.4) / 0.15 + 0.5)) << HOUSE_STAIR_OTHER); }
static void tower_panes(Ctx *C, const HInsert *in, double x0, double z0, double x1, double z1, double ya, double yb, uint32_t fa,
                        double tw, double td) {
    const int NF = NOFACE, GL = HF_GLASS;
    const int ff[6] = { NF, NF, GL, NF, NF, NF }, fl[6] = { GL, NF, NF, NF, NF, NF }, fr[6] = { NF, GL, NF, NF, NF, NF };
    const uint32_t side = (fa & ~(15u << HOUSE_AUX_PATTERN)) | (uint32_t)HG_STAIR << HOUSE_AUX_PATTERN;
    /* (the row's -x side: its normal -x, its front's -z = (-n.z, n.x) rotated: code 1, unmirrored) */
    int s = face6(C, in, x0 + 0.02, ya, z0, x1 - 0.02, yb, z1, ff, in->fin, in->col);
    C->s[s].aux = fa; C->s[s].stair = (uint8_t)(HOUSE_STAIR_TOWER | tower_other(td) | 0u);
    s = face6(C, in, x0, ya, z0 + 0.02, x0 + 0.02, yb, z1, fl, in->fin, in->col);
    C->s[s].aux = side; C->s[s].stair = (uint8_t)(HOUSE_STAIR_TOWER | tower_other(tw) | 1u);
    s = face6(C, in, x1 - 0.02, ya, z0 + 0.02, x1, yb, z1, fr, in->fin, in->col);
    C->s[s].aux = side; C->s[s].stair = (uint8_t)(HOUSE_STAIR_TOWER | tower_other(tw) | 2u);
}

/* A glass stair tower (HM5c2c1; Georgian 5, brownstone 6): painted steel posts at its corners and bands at its foot, its
 * floors and its top, glass between with a stairwell behind it (HG_STAIR; the ground storey's front its door, HG_STAIR_DOOR);
 * over a flat roof or a parapet a head runs back over the roof (home_tower_back), its back steel with a door out onto a deck;
 * a cap over it all. Far: its glass, its head and its cap. */
static void add_tower(Ctx *C, const HInsert *in, int idx, double y0, double y1) {
    const HGraph *g = C->g;
    HVol own;
    const HVol *m = home_unit_vol(g, in->vol, in->unit, &own);
    const double back = home_tower_back(g, in), zf = in->z - in->depth, zw = in->z + INTO_WALL;
    const double zb = back > 0.0 ? in->z + back : zw;   /* the head's back */
    const double eav = back > 0.0 ? m->eaves : y1;      /* the shaft against the wall; the head over it */
    const double x0 = in->x0, x1 = in->x1, G = BOX_GLASS, top = y1 - 0.25;
    const int far = C->lod == HSH_FAR;
    const uint32_t aux = shared_aux(idx, HG_STAIR), auxDoor = shared_aux(idx, HG_STAIR_DOOR);
    /* the cap, proud of it all round */
    tower_box(C, in, x0 - 0.08, zf - 0.08, x1 + 0.08, back > 0.0 ? zb + 0.08 : zw, y1, y1 + 0.14, HF_TRIM, HF_COPING, HF_TRIM, back > 0.0 ? HF_TRIM : NOFACE);
    if (far) {
        const int s = tower_box(C, in, x0, zf, x1, zw, 0.0, eav, HF_GLASS, HF_TRIM, NOFACE, NOFACE);
        C->s[s].aux = aux;
        if (back > 0.0) tower_box(C, in, x0, zf, x1, zb, eav, y1, HF_TRIM, HF_TRIM, HF_TRIM, HF_TRIM);
        return;
    }
    /* the bands: its foot, each floor, the head's floor, its top */
    const double foot = 0.3;
    tower_box(C, in, x0, zf, x1, zw, 0.0, foot, HF_TRIM, HF_TRIM, NOFACE, NOFACE);
    for (int k = 1; k <= in->s1; ++k) {
        const double f = g->plinth + k * g->storeyH;
        if (f + 0.08 < eav - 0.3) tower_box(C, in, x0, zf, x1, zw, f - 0.22, f + 0.08, HF_TRIM, HF_TRIM, HF_TRIM, NOFACE);
    }
    if (back > 0.0) tower_box(C, in, x0, zf, x1, zb, eav - 0.2, eav + 0.08, HF_TRIM, HF_TRIM, HF_TRIM, HF_TRIM);
    tower_box(C, in, x0, zf, x1, back > 0.0 ? zb : zw, top, y1, HF_TRIM, HF_TRIM, HF_TRIM, back > 0.0 ? HF_TRIM : NOFACE);
    /* the glass a storey at a time; the ground storey's front a pane of its own (its door). HM10: each face its own pane,
     * which face it is and the tower's inside in it (house_surf.h HOUSE_STAIR_TOWER), so all three show one stair */
    const double shaftTop = back > 0.0 ? eav - 0.2 : top;
    const double tw = x1 - x0 - 2.0 * G, td = zw - zf - G;
    for (int k = 0; k <= in->s1; ++k) {
        const double lo = k == 0 ? foot : g->plinth + k * g->storeyH + 0.08;
        const double hi = k == in->s1 ? shaftTop : g->plinth + (k + 1) * g->storeyH - 0.22;
        if (hi - lo < 0.5) continue;
        tower_panes(C, in, x0 + G, zf + G, x1 - G, zw, lo, hi, k == 0 ? auxDoor : aux, tw, td);
    }
    if (back > 0.0) {
        /* the head: glass at its front and sides, steel at its back with the door out onto a flat roof's deck */
        tower_panes(C, in, x0 + G, zf + G, x1 - G, zb - G, eav + 0.08, top, aux, tw, td);
        const int s = tower_box(C, in, x0 + G + 0.03, zb - G - 0.03, x1 - G - 0.03, zb - G, eav + 0.08, top, NOFACE, NOFACE, NOFACE, HF_TRIM);
        if (m->roof == HR_FLAT && x1 - x0 > 1.3) {
            const double mb[2] = { 0.0, 1.0 }, eb[2] = { -1.0, 0.0 }, dw = 0.85;
            const double c = 0.5 * (x0 + x1);
            hs_opening(C, s, in->unit, mb, eb, c + 0.5 * dw, zb - G, dw, eav + 0.08, fmin(eav + 2.1, top - 0.05), 0.06, HF_DOOR,
                       hs_opening_aux(dw, fmin(2.02, top - 0.05 - eav - 0.08), 1));
        }
    }
    /* the posts at its corners: the front ones its full height, the back ones in the wall, the head's at its back */
    const double P = POST;
    box_at(C, in, x0, zf, x0 + P, zf + P, 0.0, y1, HF_TRIM, NOFACE, 0);
    box_at(C, in, x1 - P, zf, x1, zf + P, 0.0, y1, HF_TRIM, NOFACE, 0);
    box_at(C, in, x0, in->z - P, x0 + P, zw, 0.0, eav, HF_TRIM, NOFACE, 1);
    box_at(C, in, x1 - P, in->z - P, x1, zw, 0.0, eav, HF_TRIM, NOFACE, 1);
    if (back > 0.0) {
        tower_box(C, in, x0, zb - P, x0 + P, zb, eav - 0.2, y1, HF_TRIM, HF_TRIM, NOFACE, HF_TRIM);
        tower_box(C, in, x1 - P, zb - P, x1, zb, eav - 0.2, y1, HF_TRIM, HF_TRIM, NOFACE, HF_TRIM);
    }
}

/* HM5n3b2: a solid tower (colonial 2, 3, 6; triple-decker 6), in the house's make: its shaft from the ground (cast concrete,
 * or the basement's rubble), its back face shown where it stands clear of a front gable; over a pitched roof its head runs
 * back over the street slope (home_tower_back) to a deck over the ridge, a cap and a hatch up from the stair on it (the
 * retrofit layer's tank); against a gable a storey over the eaves (HM10); over a flat roof the glass tower's stair head with
 * a door onto the deck. A door at its foot under a cast canopy (HM10); a screen tower's recess up its front
 * (home_tower_screen: hs_inserts stands the tower's breeze blocks in its mouth, the stairwell's glass behind), slits in its
 * sides a storey; its concrete precast panels (HWC_PRECAST). HM10, the rubble one as colonial panel 3 (home_tower_rubble):
 * the shaft to the top floor, a glass room there on a cast slab proud of its front, the stone on up beside it as a stack.
 * Far: its shaft, head, glass room, stack and cap. */
#define TOWER_CONC 1   /* the rubble tower's slabs and cap: warm grey concrete (H_CONCRETE) */
#define CANOPY_T   0.16
#define CANOPY_OUT 1.0
static int ubox(Ctx *C, int unit, double x0, double y0, double z0, double x1, double y1, double z1, int side, int top, int bot, int fin, int col);
/* HM10: the cast canopy over a solid tower's door (its downlight is the dressing's: home_tower_canopy) */
static void tower_canopy(Ctx *C, const HInsert *in, int col) {
    float x0, x1, y, z0, z1;
    if (!home_tower_canopy(C->g, in, &x0, &x1, &y, &z0, &z1)) return;
    ubox(C, in->unit, x0, y, z0, x1, y + CANOPY_T, z1, HF_WALL, HF_COPING, HF_WALL, HW_CONCRETE, col);
}
/* ===========================================================================
 * HM10b3a: the colonial's designs' towers (home.h COL2_*, COL3_*; docs/residential-panels-na.md COL2, COL3)
 *
 *   COL2  the breeze tower: its shaft in the precast panels from the ground to the cap (its top about the ridge's height),
 *         its head back over the slope; the grid's recess in its front from the first floor's sills up (the rosette
 *         blocks the dressing's, the stairwell's glass at its back); a window at the ground floor in its front on the
 *         house's side; one tall window up its free side over the grid's height; no door; a hatch on the deck.
 *         Far: its shaft and head.
 *   COL3  the stone mass and glass room: the rubble shaft to the room's floor (a window under the room); the pier on up on
 *         the house's side under the hood's long slope; the room on its cast slab, glass to the hood (its front a pitched
 *         gable under it), a stone cheek on the pier's side; the hood two raked stone slabs (an unequal gable); the stack
 *         from the hood up over the room, its cap and a steel flue hood on legs; dark steel mullions and transoms (near).
 *         Far: the shaft, the pier, the room, a block for the hood, the stack.
 * ========================================================================= */

#define COL_BIG 200.0
/* a box's solid (its faces: sides `side`, top `top`, foot `bot`), not lifted: planes may be added before col_end */
static Solid *col_box(Ctx *C, int unit, double x0, double y0, double z0, double x1, double y1, double z1, int side, int top, int bot, int fin, int col) {
    Solid *s = hs_solid_new(C, unit, -1, 0);
    s->kind = SK_INS;
    s->wallFin = (uint8_t)fin; s->wallCol = (uint8_t)col; s->trimCol = (uint8_t)col;
    hs_plane(s, -1, 0, 0, x0, 0, 0, side);
    hs_plane(s, 1, 0, 0, x1, 0, 0, side);
    hs_plane(s, 0, 0, -1, 0, 0, z0, side);
    hs_plane(s, 0, 0, 1, 0, 0, z1, side);
    hs_plane(s, 0, 1, 0, 0, y1, 0, top);
    hs_plane(s, 0, -1, 0, 0, y0, 0, bot);
    return s;
}
static int col_end(Ctx *C, Solid *s, int unit) {
    for (int i = 0; i < s->np; ++i) s->noWin[i] = 1;
    hs_lift(s, C->dy ? C->dy[unit] : 0.0);
    return (int)(s - C->s);
}
/* a face's surface by index (col_box's order: -x, +x, -z, +z, top, foot) */
static void col_face(Solid *s, int i, int surf) { if (i < s->np) s->surf[i] = (uint8_t)surf; }

/* the hood's planes: through (xa, ya) and (xb, yb) along x, the outward normal up (its top, or `down` under it, T lower) */
static void col_slope(Solid *s, double xa, double ya, double xb, double yb, double drop, int under, int surf) {
    const double dx = xb - xa, dy = yb - ya, l = sqrt(dx * dx + dy * dy);
    double nx = -dy / l, ny = dx / l;
    if (ny < 0.0) { nx = -nx; ny = -ny; }
    if (under) hs_plane(s, -nx, -ny, 0, xa, ya - drop, 0, surf);
    else hs_plane(s, nx, ny, 0, xa, ya - drop, 0, surf);
}

static void add_col2(Ctx *C, const HInsert *in, int idx, double y1) {
    const HGraph *g = C->g;
    HVol own;
    const HVol *m = home_unit_vol(g, in->vol, in->unit, &own);
    const int u = in->unit;
    const double back = home_tower_back(g, in), zf = in->z - in->depth, zw = in->z + INTO_WALL, zb = in->z + back;
    const double x0 = in->x0, x1 = in->x1, eav = m->eaves;
    const int cc = in->col | HWC_PRECAST;
    const uint32_t aux = shared_aux(idx, HG_STAIR);
    if (C->lod == HSH_FAR) {
        ubox(C, u, x0, 0.0, zf, x1, y1 + TOWER_CAP, zw, HF_WALL, HF_COPING, NOFACE, in->fin, cc);
        ubox(C, u, x0, eav - 0.2, in->z - 0.05, x1, y1 + TOWER_CAP, zb, HF_WALL, HF_COPING, NOFACE, in->fin, cc);
        return;
    }
    ubox(C, u, x0 - 0.08, y1, zf - 0.08, x1 + 0.08, y1 + TOWER_CAP, zb + 0.08, HF_WALL, HF_COPING, HF_WALL, HW_CONCRETE, cc);
    const int sh = ubox(C, u, x0, 0.0, zf, x1, y1, zw, HF_WALL, NOFACE, NOFACE, in->fin, cc);
    ubox(C, u, x0, eav - 0.2, in->z - 0.05, x1, y1, zb, HF_WALL, NOFACE, HF_WALL, in->fin, cc);
    const double fm[2] = { 0.0, -1.0 }, fe[2] = { 1.0, 0.0 }, cx = 0.5 * (x0 + x1);
    const int side = home_col_side(g, in);
    /* the grid's recess, the stairwell's glass at its back */
    float a0, a1, ya, yb;
    if (home_tower_screen(g, in, &a0, &a1, &ya, &yb)) {
        const double w = a1 - a0;
        const int o = hs_opening(C, sh, u, fm, fe, a0, zf, w, ya, yb, 0.3, HF_GLASS, aux | (hs_opening_aux(w, yb - ya, 0) & 0xFFFFFu));
        opening_finish(C, o, in, in->fin, cc);
    }
    /* the ground floor's window on the house's side of its front */
    {
        const double w = 0.8, xc = cx - side * 0.22 * (x1 - x0), wy0 = g->plinth + 0.9, wy1 = g->plinth + 2.25;
        const int o = hs_opening(C, sh, u, fm, fe, xc - 0.5 * w, zf, w, wy0, wy1, 0.15, HF_GLASS, hs_opening_aux(w, wy1 - wy0, HG_PLAIN));
        opening_finish(C, o, in, in->fin, cc);
    }
    /* the slit up its free side */
    float sz, sy0, sy1;
    int ss;
    if (home_col_slit(g, in, &sz, &sy0, &sy1, &ss)) {
        const double sw = COL2_SLIT_W, ms[2] = { ss > 0 ? 1.0 : -1.0, 0.0 }, es[2] = { 0.0, ss > 0 ? 1.0 : -1.0 };
        const int o = hs_opening(C, sh, u, ms, es, ss > 0 ? x1 : x0, sz - es[1] * 0.5 * sw, sw, sy0, sy1, 0.15, HF_GLASS, aux | (hs_opening_aux(sw, sy1 - sy0, 0) & 0xFFFFFu));
        opening_finish(C, o, in, in->fin, cc);
    }
    /* the hatch up from the stair at the deck's back corner, on the house's side */
    float dx0, dz0, dx1, dz1, dyk;
    if (home_tower_deck(g, in, &dx0, &dz0, &dx1, &dz1, &dyk)) {
        const double hx = side > 0 ? dx0 : dx1 - 0.6;
        ubox(C, u, hx, dyk, dz1 - 0.6, hx + 0.6, dyk + 0.3, dz1, HF_WALL, HF_COPING, NOFACE, HW_CONCRETE, cc);
    }
}

#define COL3_MULL  0.07   /* the glass room's steel members */
#define COL3_STEEL 2      /* ...black (the trim's palette) */
#define COL3_RT    0.10   /* its roof's depth */
#define COL3_BOX_T 0.14   /* the box room's roof slab */
#define COL3_DEG   0.017453292519943295
/* a box's member up to the glass room's roof: under its slope's underside (through (z0, y0) rising at a), its level part's */
static void col3_member(Ctx *C, int u, double x0, double y0, double z0, double x1, double z1, double ry, double rz, double yt, double a) {
    Solid *s = col_box(C, u, fmin(x0, x1), y0, fmin(z0, z1), fmax(x0, x1), yt, fmax(z0, z1), HF_TRIM, HF_TRIM, NOFACE, HW_CONCRETE, COL3_STEEL);
    hs_plane(s, 0.0, cos(a), -sin(a), 0.0, ry, rz, HF_TRIM);
    col_end(C, s, u);
}
/* HM10b3a, COL3 (home_col_stone; the lab's mock-up): the breast outside the end wall to just over the eaves, its shoulders
 * weathered back up to the stack, the stack over the ridge under its cast cap; the slab at the first floor; the glass room
 * on it against the breast (glazed front and outer side under a roof sloping up from the front and level behind, its back
 * wall in the house's cladding, dark steel members); the box room behind against the end wall, its window on its outer face
 * over a ledge, flat under a thin slab. Far: boxes of them. */
static void add_col3(Ctx *C, const HInsert *in, int idx, double y1) {
    const HGraph *g = C->g;
    const int u = in->unit;
    HColStone S;
    (void)y1;
    if (!home_col_stone(g, in, &S)) return;
    const double o = S.out, xi = S.xw - o * INTO_WALL;   /* (what meets the end wall runs into it, out of sight) */
    const int fin = in->fin, col = in->col, conc = 1;
    const HFinish *F = &C->fin[u];
    const int inner = o > 0.0 ? 0 : 1;   /* (col_box's face on the end wall's side: -x at the main's x1 end) */
    const double a = COL3_ROOM_P * COL3_DEG, ca = cos(a), sa = sin(a), rt = COL3_RT / ca;
    const double ylev = S.yt + rt;   /* (the level roof's top: one with the slope's at their joint) */
#define LO(p, q) fmin(p, q)
#define HI(p, q) fmax(p, q)
    if (C->lod == HSH_FAR) {
        ubox(C, u, LO(S.xw, S.xb), 0.0, S.zf, HI(S.xw, S.xb), S.yb, S.zb, HF_WALL, HF_COPING, NOFACE, fin, col);
        ubox(C, u, LO(xi, S.xb), S.yb, S.zs, HI(xi, S.xb), S.cap, S.zb, HF_WALL, HF_COPING, NOFACE, fin, col);
        ubox(C, u, LO(S.xb, S.sx), S.foot, S.sz0, HI(S.xb, S.sx), S.floor, S.zb, HF_WALL, HF_COPING, HF_WALL, HW_CONCRETE, conc);
        ubox(C, u, LO(xi, S.sx), S.foot, S.zb, HI(xi, S.sx), S.floor, S.sz1, HF_WALL, HF_COPING, HF_WALL, HW_CONCRETE, conc);
        const int s = ubox(C, u, LO(S.xb, S.rx), S.floor, S.rz0, HI(S.xb, S.rx), ylev, S.rz1, HF_GLASS, HF_FLAT, NOFACE, HW_CONCRETE, conc);
        C->s[s].aux = shared_aux(idx, HG_CURTAIN);
        ubox(C, u, LO(xi, S.bx), S.floor, S.bz0, HI(xi, S.bx), S.by + COL3_BOX_T, S.bz1, HF_WALL, HF_FLAT, NOFACE, F->wall, F->wallCol);
        return;
    }
    /* the breast, to just over the eaves (its top under the shoulders and the stack) */
    {
        Solid *s = col_box(C, u, LO(S.xw, S.xb), 0.0, S.zf, HI(S.xw, S.xb), S.yb, S.zb, HF_WALL, NOFACE, NOFACE, fin, col);
        col_face(s, inner, NOFACE);
        col_end(C, s, u);
    }
    /* its shoulders weathered up from its front's top to the stack's front */
    {
        Solid *s = col_box(C, u, LO(S.xw, S.xb), S.yb, S.zf, HI(S.xw, S.xb), S.ys, S.zs, HF_WALL, NOFACE, NOFACE, fin, col);
        col_face(s, inner, NOFACE);
        col_face(s, 3, NOFACE);   /* (the stack's front) */
        const double dz = S.zs - S.zf, dh = S.ys - S.yb, l = sqrt(dz * dz + dh * dh);
        hs_plane(s, 0.0, dz / l, -dh / l, 0.0, S.yb, S.zf, HF_WALL);
        col_end(C, s, u);
    }
    /* the stack (its inner face in the main's roof), its cap */
    {
        Solid *s = col_box(C, u, LO(xi, S.xb), S.yb, S.zs, HI(xi, S.xb), S.top, S.zb, HF_WALL, NOFACE, NOFACE, fin, col);
        col_end(C, s, u);
        ubox(C, u, LO(xi, S.xb) - 0.1, S.top, S.zs - 0.1, HI(xi, S.xb) + 0.1, S.cap, S.zb + 0.1, HF_WALL, HF_COPING, HF_WALL, HW_CONCRETE, conc);
    }
    /* the slab: under the glass room along the breast's side, then behind the breast on along the end wall */
    {
        Solid *s = col_box(C, u, LO(S.xb, S.sx), S.foot, S.sz0, HI(S.xb, S.sx), S.floor, S.zb, HF_WALL, HF_COPING, HF_WALL, HW_CONCRETE, conc);
        col_face(s, inner, NOFACE);
        col_face(s, 3, NOFACE);
        col_end(C, s, u);
        Solid *r = col_box(C, u, LO(xi, S.sx), S.foot, S.zb, HI(xi, S.sx), S.floor, S.sz1, HF_WALL, HF_COPING, HF_WALL, HW_CONCRETE, conc);
        col_face(r, 2, NOFACE);   /* (the breast's back and the slab's front part) */
        col_end(C, r, u);
    }
    /* the glass room: its glass to the roof's underside (the front's top ye, the slope up to zk, level on to its back wall) */
    const double gx0 = S.xb, gx1 = S.rx, gzb = S.rz1 - 0.12;
    {
        Solid *s = col_box(C, u, LO(gx0, gx1), S.floor, S.rz0, HI(gx0, gx1), S.yt, gzb, HF_GLASS, NOFACE, NOFACE, HW_CONCRETE, conc);
        col_face(s, inner, NOFACE);
        col_face(s, 3, NOFACE);
        hs_plane(s, 0.0, ca, -sa, 0.0, S.ye, S.rz0, NOFACE);
        const int k = col_end(C, s, u);
        C->s[k].aux = shared_aux(idx, HG_PLAIN);
    }
    /* its back wall */
    {
        Solid *s = col_box(C, u, LO(gx0, gx1), S.floor, gzb, HI(gx0, gx1), S.yt, S.rz1, HF_WALL, NOFACE, NOFACE, F->wall, F->wallCol);
        col_face(s, inner, NOFACE);
        col_face(s, 2, NOFACE);
        col_end(C, s, u);
    }
    /* its roof: the slope from 0.15 m before the front up to zk, level on to 0.15 m behind its back wall, out 0.15 m past its
     * outer side; the house's covering on the slope, a deck on the level */
    {
        const double rx = gx1 + o * 0.15;
        Solid *s = col_box(C, u, LO(gx0, rx), S.ye - 1.0, S.rz0 - 0.15, HI(gx0, rx), ylev + 0.5, S.zk, HF_TRIM, NOFACE, NOFACE, F->wall, F->trimCol);
        col_face(s, inner, NOFACE);
        col_face(s, 3, NOFACE);
        hs_plane(s, 0.0, ca, -sa, 0.0, S.ye + rt, S.rz0, HF_ROOF);
        hs_plane(s, 0.0, -ca, sa, 0.0, S.ye, S.rz0, HF_CEILING);
        col_end(C, s, u);
        Solid *l = col_box(C, u, LO(gx0, rx), S.yt, S.zk, HI(gx0, rx), ylev, S.rz1 + 0.15, HF_TRIM, HF_FLAT, HF_CEILING, F->wall, F->trimCol);
        col_face(l, inner, NOFACE);
        col_face(l, 2, NOFACE);
        col_end(C, l, u);
    }
    /* its steel: the front's three posts and four rails, the side's four posts (to the roof), three rails, its rake and head */
    {
        const double M = 0.5 * COL3_MULL, fz0 = S.rz0 - 0.035, fz1 = S.rz0 + 0.035;
        for (int i = 0; i <= 2; ++i) {
            const double x = gx0 + (gx1 - gx0) * i / 2.0, xa = x - M, xb = x + M;
            ubox(C, u, LO(xa, xb), S.floor, fz0, HI(xa, xb), S.ye, fz1, HF_TRIM, HF_TRIM, NOFACE, HW_CONCRETE, COL3_STEEL);
        }
        for (int j = 0; j <= 3; ++j) {
            const double y = fmin(fmax(S.floor + (S.ye - S.floor) * j / 3.0, S.floor + M), S.ye - M);
            ubox(C, u, LO(gx0, gx1), y - M, fz0, HI(gx0, gx1), y + M, fz1, HF_TRIM, HF_TRIM, HF_TRIM, HW_CONCRETE, COL3_STEEL);
        }
        const double sx0 = gx1 - o * 0.035, sx1 = gx1 + o * 0.035;
        for (int i = 0; i <= 3; ++i) {
            const double z = S.rz0 + (gzb - S.rz0) * i / 3.0, za = fmax(S.rz0, z - M), zb = fmin(gzb + M, za + COL3_MULL);
            col3_member(C, u, sx0, S.floor, za, sx1, zb, S.ye, S.rz0, S.yt, a);
        }
        for (int j = 0; j <= 2; ++j) {
            const double y = fmin(fmax(S.floor + (S.ye - S.floor) * j / 2.0, S.floor + M), S.ye - M);
            ubox(C, u, LO(sx0, sx1), y - M, S.rz0, HI(sx0, sx1), y + M, gzb, HF_TRIM, HF_TRIM, HF_TRIM, HW_CONCRETE, COL3_STEEL);
        }
        /* the rake: between the slope's underside and COL3_MULL under it */
        {
            Solid *s = col_box(C, u, LO(sx0, sx1), S.ye - 2.0, S.rz0, HI(sx0, sx1), S.yt, S.zk, HF_TRIM, NOFACE, NOFACE, HW_CONCRETE, COL3_STEEL);
            hs_plane(s, 0.0, ca, -sa, 0.0, S.ye, S.rz0, NOFACE);
            hs_plane(s, 0.0, -ca, sa, 0.0, S.ye - COL3_MULL / ca, S.rz0, HF_TRIM);
            col_end(C, s, u);
        }
        ubox(C, u, LO(sx0, sx1), S.yt - COL3_MULL, S.zk, HI(sx0, sx1), S.yt, gzb, HF_TRIM, NOFACE, HF_TRIM, HW_CONCRETE, COL3_STEEL);
    }
    /* the box room behind, against the end wall (its inner side in it), its window boxed out over a ledge, its thin roof */
    {
        Solid *s = col_box(C, u, LO(xi, S.bx), S.floor, S.bz0, HI(xi, S.bx), S.by, S.bz1, HF_WALL, NOFACE, NOFACE, F->wall, F->wallCol);
        const int host = col_end(C, s, u);
        const double L = S.bz1 - S.bz0, w = fmin(1.9, L - 1.0), zc = 0.5 * (S.bz0 + S.bz1), wy0 = S.floor + 0.55, wy1 = wy0 + 1.2;
        const double mw[2] = { o, 0.0 }, ew[2] = { 0.0, o };
        if (w >= 0.8) {
            const uint32_t aux = hs_opening_aux(w, wy1 - wy0, HG_GEORGIAN) | (C->kit ? HOUSE_AUX_FRAMED : 0u);
            const int op = hs_opening(C, host, u, mw, ew, S.bx, zc - o * 0.5 * w, w, wy0, wy1, 0.12, HF_GLASS, aux);
            opening_finish(C, op, in, F->wall, F->wallCol);
            if (op >= 0 && C->kit) {
                const double dy = C->dy ? C->dy[u] : 0.0;
                GROW(C->win, C->nwin, C->capwin);
                HsWin *wr = &C->win[C->nwin++];
                memset(wr, 0, sizeof(*wr));
                wr->unit = (int8_t)u; wr->vol = (int8_t)in->vol; wr->storey = 1; wr->host = host; wr->balc = -1; wr->kind = HSW_WINDOW;
                wr->m[0] = mw[0]; wr->m[1] = mw[1]; wr->e[0] = ew[0]; wr->e[1] = ew[1]; wr->at = o * S.bx;
                wr->a0 = o * zc - 0.5 * w; wr->w = w; wr->s0 = fmin(o * S.bz0, o * S.bz1); wr->s1 = fmax(o * S.bz0, o * S.bz1);
                wr->y0 = wy0 + dy; wr->y1 = wy1 + dy; wr->depth = 0.12; wr->floorY = S.floor + dy;
            }
            const int k = ubox(C, u, LO(S.bx, S.bx + o * 0.3), S.floor + 0.2, zc - 0.5 * w - 0.2, HI(S.bx, S.bx + o * 0.3), S.floor + 0.5, zc + 0.5 * w + 0.2,
                               HF_WALL, HF_COPING, HF_WALL, F->wall, F->wallCol);
            col_face(&C->s[k], inner, NOFACE);
        }
        ubox(C, u, LO(xi, S.bx + o * 0.3), S.by, S.bz0 - 0.25, HI(xi, S.bx + o * 0.3), S.by + COL3_BOX_T, S.bz1 + 0.25, HF_WALL, HF_FLAT, HF_WALL, HW_CONCRETE, conc);
    }
#undef LO
#undef HI
}

/* ===========================================================================
 * HM10b3b1, COL4: the sunroom (home_col_sun; the lab's mock-up, pmodel_lab --vig colonial4; docs/residential-panels-na.md
 * COL4): the slab under it rising round the glass as its upstand, the glass (its front and outer side) in dark steel with a
 * rail at three quarters, its back and inner end walls, the band over it out past the slab, the box on the band's inner end,
 * the low hipped roof behind the band in the house's covering, the stack box at its back outer corner; the ground floor's
 * corner clad under it. All the cast work precast concrete (the panel's joints). Far: the slab, the glass, the band, the
 * roof, the stack box, the cladding.
 * ========================================================================= */
#define COL4_MULL 0.08   /* its steel members */
/* the hipped roof: over x xa..xb, z za..zb from y0, rising at a from each side (the house's covering) */
static void col4_roof(Ctx *C, int u, double xa, double xb, double za, double zb, double y0, double a) {
    const double ca = cos(a), sa = sin(a);
    Solid *s = col_box(C, u, fmin(xa, xb), y0, za, fmax(xa, xb), y0 + 5.0, zb, NOFACE, NOFACE, NOFACE, C->fin[u].wall, C->fin[u].trimCol);
    hs_plane(s, -sa, ca, 0.0, fmin(xa, xb), y0, 0.0, HF_ROOF);
    hs_plane(s, sa, ca, 0.0, fmax(xa, xb), y0, 0.0, HF_ROOF);
    hs_plane(s, 0.0, ca, -sa, 0.0, y0, za, HF_ROOF);
    hs_plane(s, 0.0, ca, sa, 0.0, y0, zb, HF_ROOF);
    col_end(C, s, u);
}
static void add_col4(Ctx *C, const HInsert *in, int idx) {
    const HGraph *g = C->g;
    const int u = in->unit;
    HColSun S;
    if (!home_col_sun(g, in, &S)) return;
    const double o = S.out, z0 = in->z, xb = S.xo + o * COL4_BAND_OUT, zbb = S.zb + 0.1, zbf = S.zf - COL4_BAND_OUT;
    const double xin = S.xi + o * 0.12, zgb = S.zb - 0.12, ry = S.bt - COL4_ROOF_IN, ra = COL4_ROOF_P * COL3_DEG;
    const int cc = in->col | HWC_PRECAST;
    const int inner = o > 0.0 ? 0 : 1, outer = 1 - inner;   /* (col_box's faces: -x 0, +x 1, -z 2, +z 3) */
#define LO(p, q) fmin(p, q)
#define HI(p, q) fmax(p, q)
    /* the ground floor's corner clad under the room: along the front, round the corner and back along the end wall */
    ubox(C, u, LO(S.xw + o * COL4_PIER_T, S.px), 0.0, z0 - COL4_PIER_T, HI(S.xw + o * COL4_PIER_T, S.px), S.foot, z0 + INTO_WALL, HF_WALL, NOFACE, NOFACE, HW_CONCRETE, cc);
    ubox(C, u, LO(S.xw - o * INTO_WALL, S.xw + o * COL4_PIER_T), 0.0, z0, HI(S.xw - o * INTO_WALL, S.xw + o * COL4_PIER_T), S.foot, S.pz, HF_WALL, NOFACE, NOFACE, HW_CONCRETE, cc);
    /* the slab and its upstand round the glass, the band, the stack box, the roof */
    ubox(C, u, LO(S.xi, S.xo), S.foot, S.zf, HI(S.xi, S.xo), S.yg, S.zb, HF_WALL, HF_COPING, HF_WALL, HW_CONCRETE, cc);
    ubox(C, u, LO(S.xi, xb), S.yt, zbf, HI(S.xi, xb), S.bt, zbb, HF_WALL, HF_COPING, HF_WALL, HW_CONCRETE, cc);
    ubox(C, u, LO(S.sx0, S.sx1), ry, S.sz0, HI(S.sx0, S.sx1), S.sy1, S.sz1, HF_WALL, HF_COPING, NOFACE, HW_CONCRETE, cc);
    col4_roof(C, u, S.rx, S.xo + o * 0.1, S.zf - 0.1, zbb, ry, ra);
    if (C->lod == HSH_FAR) {
        Solid *s = col_box(C, u, LO(S.xi, S.xg), S.yg, S.zg, HI(S.xi, S.xg), S.yt, S.zb, HF_GLASS, NOFACE, NOFACE, HW_CONCRETE, cc);
        col_face(s, inner, HF_WALL);
        col_face(s, 3, HF_WALL);
        const int k = col_end(C, s, u);
        C->s[k].aux = shared_aux(idx, HG_CURTAIN);
        return;
    }
    /* the box on the band's inner end, before the gable's rake */
    ubox(C, u, LO(S.xi, S.rx), S.bt, zbf, HI(S.xi, S.rx), S.bt + COL4_BOX_H, z0 - COL4_BOX_GAP, HF_WALL, HF_COPING, NOFACE, HW_CONCRETE, cc);
    /* the glass: its front and outer side (the room's lit glass, as COL3's) */
    {
        Solid *s = col_box(C, u, LO(xin, S.xg), S.yg, S.zg, HI(xin, S.xg), S.yt, zgb, HF_GLASS, NOFACE, NOFACE, HW_CONCRETE, cc);
        col_face(s, inner, NOFACE);
        col_face(s, 3, NOFACE);
        const int k = col_end(C, s, u);
        C->s[k].aux = shared_aux(idx, HG_PLAIN);
    }
    /* its back wall (out to the slab's edge) and its inner end wall */
    {
        Solid *s = col_box(C, u, LO(S.xi, S.xo), S.yg, zgb, HI(S.xi, S.xo), S.yt, S.zb, HF_WALL, NOFACE, NOFACE, HW_CONCRETE, cc);
        col_face(s, inner, NOFACE);   /* (its front the glass's back trims to the strip outside the side glass) */
        col_end(C, s, u);
        Solid *e = col_box(C, u, LO(S.xi, xin), S.yg, S.zg, HI(S.xi, xin), S.yt, zgb, HF_WALL, NOFACE, NOFACE, HW_CONCRETE, cc);
        col_face(e, outer, NOFACE);
        col_face(e, 3, NOFACE);
        col_end(C, e, u);
    }
    /* its steel: the front's posts (COL4_BAYS bays) and the side's (COL4_SIDE), the rail at three quarters along both (the
     * slab's upstand and the band frame the glass's foot and head); each a hair off the glass, the slab and the band (so none
     * cuts their faces into pieces), its faces towards them left off */
    {
        const double M = 0.5 * COL4_MULL, T = 0.07, h = 0.001, ya = S.yg + h, yb = S.yt - h;
        const double fz0 = S.zg - h - T, fz1 = S.zg - h, sx0 = S.xg + o * h, sx1 = S.xg + o * (h + T);
        const double rail = S.yg + 0.75 * (S.yt - S.yg), ys[1] = { rail };
        for (int i = 0; i <= COL4_BAYS; ++i) {
            const double x = xin + (S.xg - xin) * i / (double)COL4_BAYS;
            const double xa = i == 0 ? x : i == COL4_BAYS ? x - o * M : x - M, xc = i == 0 ? x + o * COL4_MULL : i == COL4_BAYS ? sx1 : x + M;
            Solid *p = col_box(C, u, LO(xa, xc), ya, fz0, HI(xa, xc), yb, fz1, HF_TRIM, NOFACE, NOFACE, HW_CONCRETE, COL3_STEEL);
            col_face(p, 3, NOFACE);
            if (i == 0) col_face(p, inner, NOFACE);
            col_end(C, p, u);
        }
        for (int i = 1; i <= COL4_SIDE; ++i) {
            const double z = S.zg + (zgb - S.zg) * i / (double)COL4_SIDE, za = i == COL4_SIDE ? z - COL4_MULL : z - M, zb2 = i == COL4_SIDE ? z : z + M;
            Solid *p = col_box(C, u, LO(sx0, sx1), ya, za, HI(sx0, sx1), yb, zb2, HF_TRIM, NOFACE, NOFACE, HW_CONCRETE, COL3_STEEL);
            col_face(p, inner, NOFACE);
            col_end(C, p, u);
        }
        for (int j = 0; j < 1; ++j) {
            Solid *f = col_box(C, u, LO(xin, sx1), ys[j] - M, fz0, HI(xin, sx1), ys[j] + M, fz1, HF_TRIM, HF_TRIM, HF_TRIM, HW_CONCRETE, COL3_STEEL);
            col_face(f, 3, NOFACE);
            col_face(f, inner, NOFACE);
            col_end(C, f, u);
            Solid *e = col_box(C, u, LO(sx0, sx1), ys[j] - M, fz1, HI(sx0, sx1), ys[j] + M, zgb, HF_TRIM, HF_TRIM, HF_TRIM, HW_CONCRETE, COL3_STEEL);
            col_face(e, inner, NOFACE);
            col_face(e, 2, NOFACE);
            col_end(C, e, u);
        }
    }
#undef LO
#undef HI
}

/* ===========================================================================
 * HM10b3b2, COL5: the arch (home_col_arch; the lab's mock-up, pmodel_lab --vig colonial5; docs/residential-panels-na.md
 * COL5). The frame in dressed stone (house_ashlar; the wing and the copings cast stone) from 0.05 m into the main's
 * front out to zf: its piers either side of the opening, the arch's voussoirs above the springing (COL5_SEG wedges,
 * each a sector of the arch beyond its chord, so the soffit is faceted round it), all under its rakes; the coping on
 * the rakes; the cross roof behind them in the house's covering, its foot under the main's street slope, closing where
 * the two meet; the entrance's glass the front of a block between the piers out past the eaves (hiding the main's eaves
 * and gutter there), the door cut in it, the box across it at the first floor, black steel bars on it and round the
 * arch; the landing up into the reveal and its steps; the low walls before the front. The converted wing's body cast,
 * its front a recess (glass behind the breeze blocks), a tall window down its outer side; the band round its slab, the
 * rail's kerb and coping (the breeze blocks between the dressing's), the upper storey (its front and outer side
 * recessed for their screens), its parapet slab; the glazed door from the main's first floor. Far: the piers, the
 * voussoirs, the coping, the cross roof, the glass, the box; the wing's band, upper storey and slab. */
#define COL5_SEG 11        /* the arch's voussoirs (odd: one at the crown, the apex's slit in it) */
#define COL5_STONE HWS_ASHLAR         /* the frame's dressed stone (house_ashlar) */
#define COL5_CAST  3                   /* the wing's and the copings' cast stone: H_CONCRETE's buff */
#define COL5_BAR 0.08      /* the entrance's steel bars */
/* a solid of the frame's (its finish), its planes to be added; col_end ends it */
static Solid *c5_solid(Ctx *C, int u, int fin, int col) {
    Solid *s = hs_solid_new(C, u, -1, 0);
    s->kind = SK_INS;
    s->wallFin = (uint8_t)fin; s->wallCol = (uint8_t)col; s->trimCol = (uint8_t)col;
    return s;
}
/* sector k of n of the arch about (cx, S) (its radial sides, a NOFACE each, `side` the surface): between angles k pi / n and
 * (k + 1) pi / n, counter-clockwise from +x */
static void c5_sector(Solid *s, double cx, double S, int k, int n, int side) {
    const double a = PI_D * k / n, b = PI_D * (k + 1) / n;
    hs_plane(s, sin(a), -cos(a), 0.0, cx, S, 0.0, side);
    hs_plane(s, -sin(b), cos(b), 0.0, cx, S, 0.0, side);
}
/* ...beyond its chord at radius r (`out` 0) or inside the chord at r (`out` 1) */
static void c5_chord(Solid *s, double cx, double S, int k, int n, double r, int out, int surf) {
    const double a = PI_D * k / n, m = PI_D * (k + 0.5) / n, sg = out ? 1.0 : -1.0;
    hs_plane(s, sg * cos(m), sg * sin(m), 0.0, cx + r * cos(a), S + r * sin(a), 0.0, surf);
}
static void add_col5(Ctx *C, const HInsert *in, int idx) {
    const HGraph *g = C->g;
    const int u = in->unit, far = C->lod == HSH_FAR;
    HColArch A;
    if (!home_col_arch(g, in, &A)) return;
    HVol own;
    const HVol *m = home_unit_vol(g, in->vol, u, &own);
    const double cx = A.cx, fh = A.fh, R = A.R, z0 = in->z, zf = A.zf, ze = A.ze, zw = z0 + INTO_WALL, t = A.t;
    const double tm = tan(m->pitch * COL3_DEG), sec = sqrt(1.0 + (double)t * t), o = A.sd;
    const double P = g->plinth;
    /* (the frame, its low walls and the cross roof's sides dressed stone; the wing, its rail and the rakes' copings smooth
     * cast stone in a buff; the steel's trim) */
    const int cc = COL5_STONE, F = HW_STONE, WF = HW_CONCRETE, wc = COL5_CAST | HWC_PRECAST, SF = HW_CONCRETE;
    const HFinish *fin = &C->fin[u];
#define LO(p, q) fmin(p, q)
#define HI(p, q) fmax(p, q)
    /* ---- the frame: its piers (under their rake, the coping over), the voussoirs over the springing ---- */
    int pier[2];
    for (int s = 0; s < 2; ++s) {
        const double xa = s ? cx + R : cx - fh, xb = s ? cx + fh : cx - R;
        Solid *p = col_box(C, u, xa, 0.0, zf, xb, A.A + 1.0, zw, HF_WALL, NOFACE, NOFACE, F, cc);
        col_face(p, 3, NOFACE);
        hs_plane(p, s ? t : -t, 1.0, 0.0, cx, A.A, 0.0, NOFACE);
        pier[s] = col_end(C, p, u);
    }
    int vous[COL5_SEG];
    const int nseg = far ? 5 : COL5_SEG;
    for (int k = 0; k < nseg; ++k) {
        Solid *w = col_box(C, u, cx - R - 0.05, A.S - 0.01, zf, cx + R + 0.05, A.A + 1.0, zw, NOFACE, NOFACE, NOFACE, F, cc);
        col_face(w, 2, HF_WALL);   /* (its front) */
        c5_sector(w, cx, A.S, k, nseg, NOFACE);
        c5_chord(w, cx, A.S, k, nseg, R, 0, HF_WALL);   /* (the soffit) */
        hs_plane(w, -t, 1.0, 0.0, cx, A.A, 0.0, NOFACE);
        hs_plane(w, t, 1.0, 0.0, cx, A.A, 0.0, NOFACE);
        vous[k < COL5_SEG ? k : 0] = col_end(C, w, u);
    }
    /* the coping on each rake (COL5_COPE square to it, out COL5_COPE_OUT past the frame's faces), meeting at the apex (not at
     * far: the cross roof's rakes the outline there) */
    for (int s = 0; s < 2 && !far; ++s) {
        const double sg = s ? 1.0 : -1.0, xe = cx + sg * (fh + COL5_COPE_OUT);
        Solid *c = c5_solid(C, u, HW_CONCRETE, COL5_CAST);
        hs_plane(c, sg * t, 1.0, 0.0, cx, A.A + COL5_COPE * sec, 0.0, HF_COPING);
        hs_plane(c, -sg * t, -1.0, 0.0, cx, A.A - 0.01, 0.0, HF_WALL);
        hs_plane(c, -sg, 0.0, 0.0, cx, 0.0, 0.0, NOFACE);
        hs_plane(c, sg, 0.0, 0.0, xe, 0.0, 0.0, HF_WALL);
        hs_plane(c, 0.0, 0.0, -1.0, 0.0, 0.0, zf - COL5_COPE_OUT, HF_WALL);
        hs_plane(c, 0.0, 0.0, 1.0, 0.0, 0.0, zw, HF_WALL);
        col_end(C, c, u);
    }
    /* the cross roof: under the rakes raised COL5_ROOF_T, over the main's street slope less COL5_ROOF_DOWN, between the frame's
     * sides (its ends there the frame's cast face carried back), from the front's line to where it closes */
    {
        Solid *x = c5_solid(C, u, F, cc);
        hs_plane(x, -t, 1.0, 0.0, cx, A.A + COL5_ROOF_T, 0.0, HF_ROOF);
        hs_plane(x, t, 1.0, 0.0, cx, A.A + COL5_ROOF_T, 0.0, HF_ROOF);
        hs_plane(x, -1.0, 0.0, 0.0, cx - fh, 0.0, 0.0, HF_WALL);
        hs_plane(x, 1.0, 0.0, 0.0, cx + fh, 0.0, 0.0, HF_WALL);
        hs_plane(x, 0.0, -1.0, tm, 0.0, m->eaves - COL5_ROOF_DOWN, z0, NOFACE);
        hs_plane(x, 0.0, 0.0, -1.0, 0.0, 0.0, z0, NOFACE);
        col_end(C, x, u);
    }
    /* ---- the entrance: the glass between the piers out past the eaves (its front), the box across it ---- */
    int E;
    {
        Solid *e = col_box(C, u, cx - R - 0.05, 0.0, ze, cx + R + 0.05, A.crown + 0.05, zw, NOFACE, NOFACE, NOFACE, F, cc);
        col_face(e, 2, HF_GLASS);
        E = col_end(C, e, u);
        C->s[E].aux = shared_aux(idx, HG_PLAIN);
    }
    {
        const int k = ubox(C, u, cx - R - 0.05, A.yb, ze - A.bo, cx + R + 0.05, A.yt, ze + 0.05, HF_WALL, HF_COPING, HF_WALL, F, cc);
        col_face(&C->s[k], 0, NOFACE);
        col_face(&C->s[k], 1, NOFACE);
    }
    /* ---- the converted wing: cast; its band, the upper storey and its slab ---- */
    const int wv = A.wing, wb = wv >= 0 ? C->body[wv][u] : -1;
    const double xw = A.xw, xo = A.xo, wz0 = A.wz0, wz1 = A.wz1, gt = A.gt, uz = A.uz, ut = A.ut;
    const double xi = xw - o * INTO_WALL;
    if (wb >= 0) {
        Solid *b = &C->s[wb];
        b->wallFin = (uint8_t)WF; b->wallCol = (uint8_t)wc; b->trimCol = (uint8_t)in->col;
        for (int i = 0; i < b->np; ++i) b->noWin[i] = 1;
    }
    /* (the main's end wall over the wing: no windows of the house's, the balcony door its own) */
    {
        const int mb = C->body[in->vol][u];
        if (mb >= 0)
            for (int i = 0; i < C->s[mb].np; ++i)
                if (fabs(C->s[mb].pl[i].n[0] - o) < 0.01 && fabs(C->s[mb].pl[i].d - o * xw) < 0.05) C->s[mb].noWin[i] = 1;
    }
    /* (at far the upper storey to its slab's top, no band) */
    if (!far) ubox(C, u, LO(xi, xo + o * COL5_BAND_OUT), gt - COL5_BAND, wz0 - COL5_BAND_OUT, HI(xi, xo + o * COL5_BAND_OUT), gt, wz1, HF_WALL, HF_COPING, HF_WALL, WF, wc);
    int U;
    {
        Solid *s = col_box(C, u, LO(xi, xo), gt, uz, HI(xi, xo), far ? ut + COL5_PARA : ut, wz1, HF_WALL, far ? HF_COPING : NOFACE, NOFACE, WF, wc);
        U = col_end(C, s, u);
    }
    if (!far) ubox(C, u, LO(xi, xo + o * 0.05), ut, uz - 0.05, HI(xi, xo + o * 0.05), ut + COL5_PARA, wz1, HF_WALL, HF_COPING, HF_WALL, WF, wc);
    if (far) {
        /* (the rail a block) */
        ubox(C, u, LO(xi, xo + o * 0.05), gt, wz0 - 0.05, HI(xi, xo + o * 0.05), gt + COL5_RAIL_K + COL5_RAIL_B + COL5_RAIL_C, wz0 + COL5_RAIL_D, HF_WALL, HF_COPING, NOFACE, WF, wc);
        ubox(C, u, LO(xo - o * COL5_RAIL_D, xo + o * 0.05), gt, wz0 + COL5_RAIL_D, HI(xo - o * COL5_RAIL_D, xo + o * 0.05), gt + COL5_RAIL_K + COL5_RAIL_B + COL5_RAIL_C, uz, HF_WALL, HF_COPING, NOFACE, WF, wc);
        return;
    }
    /* ---- near: the frame's slits, the door, the steel, the landing and steps, the low walls ---- */
    const double mF[2] = { 0.0, -1.0 }, eF[2] = { 1.0, 0.0 };
    {
        /* the pier's away from the wing; the apex's in the crown's voussoir, from over the crown to under the apex */
        const int ps = o > 0.0 ? 0 : 1;
        const double sx = o > 0.0 ? cx - fh + 0.35 : cx + fh - 0.35 - COL5_PSLIT_W;
        const double sy0 = A.floor + 0.3, sy1 = fmin(A.floor + 2.4, A.Ef - 0.6);
        if (sy1 - sy0 > 0.8) {
            const int op = hs_opening(C, pier[ps], u, mF, eF, sx, zf, COL5_PSLIT_W, sy0, sy1, 0.1, HF_GLASS, hs_opening_aux(COL5_PSLIT_W, sy1 - sy0, HG_PLAIN));
            opening_finish(C, op, in, F, cc);
        }
        const double ay0 = A.crown + 0.3, ay1 = A.A - 1.1;
        if (ay1 - ay0 > 0.45) {
            const int op = hs_opening(C, vous[COL5_SEG / 2], u, mF, eF, cx - 0.5 * COL5_SLIT_W, zf, COL5_SLIT_W, ay0, ay1, 0.1, HF_GLASS, hs_opening_aux(COL5_SLIT_W, ay1 - ay0, HG_PLAIN));
            opening_finish(C, op, in, F, cc);
        }
    }
    /* the door in the glass, the kit's transom double door in it (dress_door) */
    {
        const int op = hs_opening(C, E, u, mF, eF, cx - 0.5 * A.dw, ze, A.dw, P, A.yb, 0.1, HF_DOOR, hs_opening_aux(A.dw, A.yb - P, 0));
        opening_finish(C, op, in, F, cc);
        C->st.doors++;
        if (C->kit) {
            const double dyu = C->dy ? C->dy[u] : 0.0;
            GROW(C->door, C->ndoor, C->capdoor);
            HsDoor *hd = &C->door[C->ndoor++];
            memset(hd, 0, sizeof(*hd));
            hd->unit = (int8_t)u; hd->vol = (int8_t)in->vol;
            hd->x = cx; hd->z = ze; hd->w = A.dw; hd->y0 = P + dyu; hd->y1 = A.yb + dyu; hd->recess = 0.1;
        }
    }
    /* the steel: a hair off the glass; the door's jambs and the side lights' transoms under the box; the arched window's
     * mullions and transoms (the voussoirs and the piers cut them to the arch), the bar round the arch */
    {
        const double B = 0.5 * COL5_BAR, z1 = ze - 0.001, z0b = z1 - 0.07;
        for (int s = 0; s < 2; ++s) {
            const double sg = s ? 1.0 : -1.0, xj = cx + sg * (0.5 * A.dw + B), xs = cx + sg * R;
            const int k = ubox(C, u, xj - B, P, z0b, xj + B, A.yb, z1, HF_TRIM, NOFACE, NOFACE, SF, COL3_STEEL);
            col_face(&C->s[k], 3, NOFACE);
            const double ty = A.yb - COL5_BAR_UNDER;
            const int r = ubox(C, u, LO(xj, xs), ty - B, z0b, HI(xj, xs), ty + B, z1, HF_TRIM, HF_TRIM, HF_TRIM, SF, COL3_STEEL);
            col_face(&C->s[r], 3, NOFACE);
            col_face(&C->s[r], s ? 1 : 0, NOFACE);
        }
        for (int i = -1; i <= 1; ++i) {
            const double x = cx + 0.5 * R * i;
            const int k = ubox(C, u, x - B, A.yt, z0b, x + B, A.crown + 0.1, z1, HF_TRIM, NOFACE, NOFACE, SF, COL3_STEEL);
            col_face(&C->s[k], 3, NOFACE);
        }
        const double ty[2] = { A.yt + 0.25 * (A.crown - A.yt), A.S - B };
        for (int j = 0; j < 2; ++j) {
            const int k = ubox(C, u, cx - R, ty[j] - B, z0b, cx + R, ty[j] + B, z1, HF_TRIM, HF_TRIM, HF_TRIM, SF, COL3_STEEL);
            col_face(&C->s[k], 0, NOFACE); col_face(&C->s[k], 1, NOFACE); col_face(&C->s[k], 3, NOFACE);
        }
        for (int k = 0; k < COL5_SEG; ++k) {
            Solid *b = col_box(C, u, cx - R - 0.05, A.S - 0.01, z0b, cx + R + 0.05, A.crown + 0.1, z1, NOFACE, NOFACE, NOFACE, SF, COL3_STEEL);
            col_face(b, 2, HF_TRIM);
            c5_sector(b, cx, A.S, k, COL5_SEG, NOFACE);
            c5_chord(b, cx, A.S, k, COL5_SEG, R - COL5_BAR, 0, HF_TRIM);
            c5_chord(b, cx, A.S, k, COL5_SEG, R + 0.04, 1, NOFACE);
            col_end(C, b, u);
        }
    }
    /* the landing up into the reveal (its back in the glass's block), out COL5_LAND past the frame; its steps down */
    {
        const double lx0 = cx - R - 0.2, lx1 = cx + R + 0.2, zl = zf - COL5_LAND;
        const int nr = (int)fmax(1.0, floor(P / 0.17 + 0.5));
        const int k = ubox(C, u, lx0, 0.0, zl, lx1, P, ze + 0.05, HF_STEP, HF_STEP, NOFACE, F, cc);
        C->s[k].stepFin = (uint8_t)fin->step;
        for (int r = 1; r < nr; ++r) {
            const double h = P * (nr - r) / nr;
            const int q = ubox(C, u, lx0, 0.0, zl - 0.3 * r, lx1, h, zl + 0.01, HF_STEP, HF_STEP, NOFACE, F, cc);
            C->s[q].stepFin = (uint8_t)fin->step;
        }
    }
    /* the low walls: a block on the side away from the wing, the long one on the wing's side (its breeze band's recess) */
    {
        const double wa = cx - o * (fh + 0.05), wb2 = cx - o * (fh + 0.05 + COL5_WALL_W);
        ubox(C, u, LO(wa, wb2), 0.0, zf - COL5_WALL_PAST, HI(wa, wb2), COL5_WALL_H, z0 - COL5_WALL_IN, HF_WALL, HF_COPING, NOFACE, F, cc);
        if (A.eL > 0.0f) {
            const double ea = A.ea, eb = ea + o * A.eL;
            const int k = ubox(C, u, LO(ea, eb), 0.0, A.ez0, HI(ea, eb), COL5_EWALL_H, zf + 0.3, HF_WALL, HF_COPING, NOFACE, F, cc);
            if (A.bw > 0.0f) {
                const int op = hs_opening(C, k, u, mF, eF, A.bx0, A.ez0, A.bw, 0.2, 0.7, 0.2, HF_WALL, 0u);
                opening_finish(C, op, in, F, cc);
            }
        }
    }
    /* ---- the wing's own: its front's recess (glass behind the screen), its outer side's tall window; the rail's kerb and
     * coping (front, then back down the outer side to the upper storey); the upper storey's recesses; the balcony door ---- */
    const double mO[2] = { o, 0.0 }, eO[2] = { 0.0, o };
    if (wb >= 0) {
        const double fx = LO(xw, xo) + 0.3, fw = fabs(xo - xw) - 0.6;
        int op = hs_opening(C, wb, u, mF, eF, fx, wz0, fw, 0.9, gt - 0.65, 0.3, HF_GLASS, shared_aux(idx, HG_PLAIN));
        opening_finish(C, op, in, WF, wc);
        const double tz0 = A.tz0, tz1 = A.tz1;
        if (tz1 - tz0 > 0.6) {
            op = hs_opening(C, wb, u, mO, eO, xo, o > 0.0 ? tz0 : tz1, tz1 - tz0, 0.5, gt - 0.8, 0.12, HF_GLASS, hs_opening_aux(tz1 - tz0, gt - 0.8 - 0.5, HG_PLAIN));
            opening_finish(C, op, in, WF, wc);
        }
    }
    {
        const double K = COL5_RAIL_K, RB = COL5_RAIL_B, RC = COL5_RAIL_C, top = gt + K + RB + RC, d = COL5_RAIL_D;
        ubox(C, u, LO(xi, xo + o * 0.05), gt, wz0 - 0.05, HI(xi, xo + o * 0.05), gt + K, wz0 + d, HF_WALL, HF_COPING, NOFACE, WF, wc);
        ubox(C, u, LO(xi, xo + o * 0.07), top - RC, wz0 - 0.07, HI(xi, xo + o * 0.07), top, wz0 + d + 0.02, HF_WALL, HF_COPING, HF_WALL, WF, wc);
        ubox(C, u, LO(xo - o * d, xo + o * 0.05), gt, wz0 + d, HI(xo - o * d, xo + o * 0.05), gt + K, uz, HF_WALL, HF_COPING, NOFACE, WF, wc);
        ubox(C, u, LO(xo - o * (d + 0.02), xo + o * 0.07), top - RC, wz0 + d, HI(xo - o * (d + 0.02), xo + o * 0.07), top, uz, HF_WALL, HF_COPING, HF_WALL, WF, wc);
        /* (its corner: a cast post between the front's blocks and the side's) */
        ubox(C, u, LO(xo - o * d, xo + o * 0.05), gt + K, wz0 - 0.05, HI(xo - o * d, xo + o * 0.05), top - RC, wz0 + d, HF_WALL, NOFACE, NOFACE, WF, wc);
    }
    {
        const double fx = LO(xw, xo) + 0.3, fw = fabs(xo - xw) - 0.6;
        int op = hs_opening(C, U, u, mF, eF, fx, uz, fw, gt + 0.4, ut - 0.4, 0.3, HF_GLASS, shared_aux(idx, HG_PLAIN));
        opening_finish(C, op, in, WF, wc);
        const double sz0 = A.sz0, sz1 = A.sz1;
        if (sz1 - sz0 > 0.8) {
            op = hs_opening(C, U, u, mO, eO, xo, o > 0.0 ? sz0 : sz1, sz1 - sz0, gt + 0.5, ut - 0.5, 0.3, HF_GLASS, shared_aux(idx, HG_PLAIN));
            opening_finish(C, op, in, WF, wc);
        }
    }
    {
        const int mb = C->body[in->vol][u];
        if (mb >= 0) {
            const int op = hs_opening(C, mb, u, mO, eO, xw, o > 0.0 ? A.dz0 : A.dz1, COL5_BDOOR_W, gt, gt + COL5_BDOOR_H, 0.1, HF_GLASS,
                                      hs_opening_aux(COL5_BDOOR_W, COL5_BDOOR_H, HG_PLAIN));
            opening_finish(C, op, in, fin->wall, fin->wallCol);
            /* its frame: the jambs and the head in the reveal at the glass, black steel */
            const double gx = xw - o * 0.1, fx0 = gx + o * 0.001, fx1 = gx + o * 0.06, B = 0.06;
            for (int s = 0; s < 2; ++s) {
                const double za = s ? A.dz1 - B : A.dz0, zb = za + B;
                ubox(C, u, LO(fx0, fx1), gt, za, HI(fx0, fx1), gt + COL5_BDOOR_H, zb, HF_TRIM, NOFACE, NOFACE, SF, COL3_STEEL);
            }
            ubox(C, u, LO(fx0, fx1), gt + COL5_BDOOR_H - B, A.dz0, HI(fx0, fx1), gt + COL5_BDOOR_H, A.dz1, HF_TRIM, NOFACE, HF_TRIM, SF, COL3_STEEL);
        }
    }
#undef LO
#undef HI
}

/* ===========================================================================
 * HM10b3b3, COL6: the pylons and the service tower (home_col_pylon; the lab's mock-up, pmodel_lab --vig colonial6;
 * docs/residential-panels-na.md COL6). Cast stone in precast panels (in->col): the shaft from the ground to its cap before
 * the main's wall, on back over the roof from under the eaves (the strip past the end wall over the garage's roof); the
 * shoulder to over the eaves; the cap out round the shaft; three slits up the shaft's front by its outer edge and one up its
 * outer side, lit (the stair's glass). The pylons, tapered (each face a plane through its foot's edge and its head's); their
 * beams square ended past them, their tops and feet rising back to the wall; the wall beam from the door's to the tower.
 * Near: the lean-to's steel (its front beam, wall plate and five rafters) and the gable's (its rakes, its ridge and its outer
 * eave), black (the frosted glass on them is the kit's: col6_dress); the terrace and its low wall, the walk and its steps.
 * Far: the shaft, the shoulder, the cap, the pylons and the cast beams. */
/* a steel member along a->b: w across (level, square to it), h deep (square to it, in its upright plane) */
static void c6_member(Ctx *C, int u, const double a[3], const double b[3], double w, double h) {
    double d[3] = { b[0] - a[0], b[1] - a[1], b[2] - a[2] };
    const double L = sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]), lh = sqrt(d[0] * d[0] + d[2] * d[2]);
    if (L < 0.05 || lh < 1e-3) return;
    for (int k = 0; k < 3; ++k) d[k] /= L;
    const double sv[3] = { -d[2] * L / lh, 0.0, d[0] * L / lh };   /* (level, square to it) */
    double n[3] = { d[1] * sv[2] - d[2] * sv[1], d[2] * sv[0] - d[0] * sv[2], d[0] * sv[1] - d[1] * sv[0] };
    if (n[1] < 0.0) for (int k = 0; k < 3; ++k) n[k] = -n[k];
    Solid *s = c5_solid(C, u, HW_CONCRETE, COL3_STEEL);
    hs_plane(s, sv[0], sv[1], sv[2], a[0] + 0.5 * w * sv[0], a[1], a[2] + 0.5 * w * sv[2], HF_TRIM);
    hs_plane(s, -sv[0], -sv[1], -sv[2], a[0] - 0.5 * w * sv[0], a[1], a[2] - 0.5 * w * sv[2], HF_TRIM);
    hs_plane(s, n[0], n[1], n[2], a[0] + 0.5 * h * n[0], a[1] + 0.5 * h * n[1], a[2] + 0.5 * h * n[2], HF_TRIM);
    hs_plane(s, -n[0], -n[1], -n[2], a[0] - 0.5 * h * n[0], a[1] - 0.5 * h * n[1], a[2] - 0.5 * h * n[2], HF_TRIM);
    hs_plane(s, -d[0], -d[1], -d[2], a[0], a[1], a[2], HF_TRIM);
    hs_plane(s, d[0], d[1], d[2], b[0], b[1], b[2], HF_TRIM);
    col_end(C, s, u);
}
/* ...a's and b's ends run on e0 and e1 past them */
static void c6_member_x(Ctx *C, int u, const double a[3], const double b[3], double w, double h, double e0, double e1) {
    double d[3] = { b[0] - a[0], b[1] - a[1], b[2] - a[2] };
    const double L = sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    if (L < 0.05) return;
    double p[3], q[3];
    for (int k = 0; k < 3; ++k) { p[k] = a[k] - d[k] / L * e0; q[k] = b[k] + d[k] / L * e1; }
    c6_member(C, u, p, q, w, h);
}
/* a cast beam along z over x0..x1 from its square front at zf back into the wall at zw: its top through (zf, yf) and (za, ya),
 * its foot h under it */
static void c6_beam(Ctx *C, int u, double x0, double x1, double zf, double zw, double yf, double za, double ya, double h, int fin, int col) {
    const double dz = za - zf, dy = ya - yf, l = sqrt(dz * dz + dy * dy);
    Solid *s = c5_solid(C, u, fin, col);
    hs_plane(s, -1.0, 0.0, 0.0, fmin(x0, x1), 0.0, 0.0, HF_WALL);
    hs_plane(s, 1.0, 0.0, 0.0, fmax(x0, x1), 0.0, 0.0, HF_WALL);
    hs_plane(s, 0.0, 0.0, -1.0, 0.0, 0.0, zf, HF_WALL);
    hs_plane(s, 0.0, 0.0, 1.0, 0.0, 0.0, zw, NOFACE);
    hs_plane(s, 0.0, dz / l, -dy / l, 0.0, yf, zf, HF_COPING);
    hs_plane(s, 0.0, -dz / l, dy / l, 0.0, yf - h, zf, HF_WALL);
    col_end(C, s, u);
}
/* a tapered pylon about (cx, cz) from the ground to y1: half x0 by z0 at its foot, x1 by z1 at its head */
static int c6_pylon(Ctx *C, int u, double cx, double cz, double y1, double hx0, double hz0, double hx1, double hz1, int fin, int col) {
    Solid *s = c5_solid(C, u, fin, col);
    const double ax = hx0 - hx1, az = hz0 - hz1, lx = sqrt(y1 * y1 + ax * ax), lz = sqrt(y1 * y1 + az * az);
    hs_plane(s, y1 / lx, ax / lx, 0.0, cx + hx0, 0.0, cz, HF_WALL);
    hs_plane(s, -y1 / lx, ax / lx, 0.0, cx - hx0, 0.0, cz, HF_WALL);
    hs_plane(s, 0.0, az / lz, y1 / lz, cx, 0.0, cz + hz0, HF_WALL);
    hs_plane(s, 0.0, az / lz, -y1 / lz, cx, 0.0, cz - hz0, HF_WALL);
    hs_plane(s, 0.0, 1.0, 0.0, cx, y1, cz, HF_COPING);
    hs_plane(s, 0.0, -1.0, 0.0, cx, 0.0, cz, NOFACE);
    return col_end(C, s, u);
}
static void add_col6(Ctx *C, const HInsert *in, int idx) {
    const HGraph *g = C->g;
    const int u = in->unit, far = C->lod == HSH_FAR;
    HColPylon Q;
    if (!home_col_pylon(g, in, &Q)) return;
    const double o = Q.sd, z0 = in->z, zw = z0 + INTO_WALL, P = g->plinth;
    const int F = in->fin, cc = in->col | HWC_PRECAST;
    const HFinish *fin = &C->fin[u];
#define LO(p, q) fmin(p, q)
#define HI(p, q) fmax(p, q)
    /* ---- the tower in three (the board, round 3). The front part: proud from the ground, its front's top over the eaves, its
     * top rising back at the roof's pitch to the ridge's height where the shaft stands (its back above the roof there) ---- */
    int fr;
    {
        const double tl = sqrt(1.0 + (double)Q.tp * Q.tp);
        Solid *s = c5_solid(C, u, F, cc);
        hs_plane(s, -1.0, 0.0, 0.0, LO(Q.xi, Q.xs), 0.0, 0.0, HF_WALL);
        hs_plane(s, 1.0, 0.0, 0.0, HI(Q.xi, Q.xs), 0.0, 0.0, HF_WALL);
        hs_plane(s, 0.0, 0.0, -1.0, 0.0, 0.0, Q.tzf, HF_WALL);
        hs_plane(s, 0.0, 0.0, 1.0, 0.0, 0.0, Q.zs, HF_WALL);
        hs_plane(s, 0.0, 1.0 / tl, -Q.tp / tl, 0.0, Q.fy, Q.tzf, HF_COPING);
        hs_plane(s, 0.0, -1.0, 0.0, 0.0, 0.0, 0.0, NOFACE);
        fr = (int)(s - C->s);
        col_end(C, s, u);
    }
    /* the shaft: the outer part, set back behind it, from the ground to over the ridge; its cap */
    ubox(C, u, LO(Q.xs, Q.xo), 0.0, Q.zs, HI(Q.xs, Q.xo), Q.top, Q.tzb, HF_WALL, NOFACE, NOFACE, F, cc);
    ubox(C, u, LO(Q.xs - o * COL6_CAP_OUT, Q.xo + o * COL6_CAP_OUT), Q.top, Q.zs - COL6_CAP_OUT, HI(Q.xs - o * COL6_CAP_OUT, Q.xo + o * COL6_CAP_OUT),
         Q.top + COL6_CAP, Q.tzb + COL6_CAP_OUT, HF_WALL, HF_COPING, HF_WALL, HW_CONCRETE, cc);
    /* the secondary tower: behind the shaft and past it, against the end wall (its inner face in it), to the dormers' tops */
    ubox(C, u, LO(Q.xe - o * 0.05, Q.qx1), 0.0, Q.qz0, HI(Q.xe - o * 0.05, Q.qx1), Q.qtop, Q.qz1, HF_WALL, HF_COPING, NOFACE, F, cc);
    /* ---- the pylons and their beams; the wall beam ---- */
    for (int s = 0; s < 2; ++s) c6_pylon(C, u, Q.px[s], Q.pz, Q.ph, COL6_PY_X0, COL6_PY_Z0, COL6_PY_X1, COL6_PY_Z1, F, cc);
    c6_beam(C, u, Q.px[0] - 0.5 * COL6_BM_FAR, Q.px[0] + 0.5 * COL6_BM_FAR, Q.bz, zw, Q.fb0, z0, Q.fb1, COL6_BM_FAR, F, cc);
    c6_beam(C, u, Q.px[1] - 0.5 * COL6_BM_DOOR, Q.px[1] + 0.5 * COL6_BM_DOOR, Q.bz, zw, Q.db0, z0, Q.db1, COL6_BM_DOOR, F, cc);
    if (far) return;
    /* ---- near: the slits (the stair's glass, lit): two up the front part's side towards the garage, before the wall ---- */
    {
        const uint32_t aux = shared_aux(idx, HG_STAIR);
        const double ms[2] = { o, 0.0 }, es[2] = { 0.0, o }, sw = COL6_SLIT_W, zc = z0 - 0.5 * COL6_OUT;
        const double sy[2][2] = { { P + 0.6, Q.F - 0.5 }, { Q.F + 0.4, Q.eaves - 0.4 } };
        for (int k = 0; k < 2; ++k) {
            if (sy[k][1] - sy[k][0] < 0.6) continue;
            const int op = hs_opening(C, fr, u, ms, es, Q.xs, zc - es[1] * 0.5 * sw, sw, sy[k][0], sy[k][1], 0.12, HF_GLASS,
                                      aux | (hs_opening_aux(sw, sy[k][1] - sy[k][0], 0) & 0xFFFFFu));
            opening_finish(C, op, in, F, cc);
        }
    }
    /* ---- the lean-to's steel the front's length, from the far beam to the tower (the door's beam through it): the front beam and
     * the wall plate, the rafters about a metre apart in each stretch, an edge rafter along the tower's face ---- */
    {
        const double fa[3] = { Q.la, Q.lf, Q.gz }, fb[3] = { Q.lb, Q.lf, Q.gz };
        c6_member_x(C, u, fa, fb, 0.18, 0.26, 0.05, 0.0);
        const double wa[3] = { Q.la, Q.lw, z0 - 0.08 }, wb[3] = { Q.lb, Q.lw, z0 - 0.08 };
        c6_member_x(C, u, wa, wb, 0.12, 0.2, 0.05, 0.05);   /* (its end in the tower) */
        const double st[2][2] = { { Q.la, Q.px[1] - o * 0.5 * COL6_BM_DOOR }, { Q.na, Q.lb } };
        for (int s = 0; s < 2; ++s) {
            const double L = o * (st[s][1] - st[s][0]);   /* (before the door an even count: one over the door's middle) */
            const int n = s ? 2 * (int)fmax(1.0, floor(L / 2.2 + 0.5)) : (int)fmax(2.0, floor(L / 1.1 + 0.5));
            for (int k = 1; k < n; ++k) {
                const double x = st[s][0] + (st[s][1] - st[s][0]) * k / n;
                const double ra[3] = { x, Q.lf + 0.15, Q.gz }, rb[3] = { x, Q.lw + 0.12, z0 - 0.08 };
                c6_member(C, u, ra, rb, 0.07, 0.14);
            }
        }
        const double xr = Q.lb - o * 0.04;
        const double ea[3] = { xr, Q.lf + 0.15, Q.gz }, eb[3] = { xr, Q.lw + 0.12, z0 - 0.08 };
        c6_member(C, u, ea, eb, 0.08, 0.14);
    }
    /* ---- the terrace (the plinth's height) the front's length to the tower, its low wall on it along the front (the door's pylon
     * between its two runs); the steps up onto its open end from the tower's end ---- */
    {
        int k = ubox(C, u, LO(Q.ta, Q.tb), 0.0, Q.tz, HI(Q.ta, Q.tb), P, zw, HF_STEP, HF_STEP, NOFACE, F, cc);
        col_face(&C->s[k], 3, NOFACE);
        C->s[k].stepFin = (uint8_t)fin->step;
        ubox(C, u, LO(Q.wa, Q.wb), P, Q.pz - 0.25, HI(Q.wa, Q.wb), P + COL6_WALL_H, Q.pz + 0.05, HF_WALL, HF_COPING, NOFACE, F, cc);
        ubox(C, u, LO(Q.wc, Q.wd), P, Q.pz - 0.25, HI(Q.wc, Q.wd), P + COL6_WALL_H, Q.pz + 0.05, HF_WALL, HF_COPING, NOFACE, F, cc);
        for (int r = 1; r < Q.nr; ++r) {
            const double h = P * (Q.nr - r) / Q.nr, a = Q.sh - o * 0.01, b = Q.sh + o * COL6_TREAD * r;
            const int q = ubox(C, u, LO(a, b), 0.0, Q.sz0, HI(a, b), h, Q.sz1, HF_STEP, HF_STEP, NOFACE, F, cc);
            col_face(&C->s[q], 3, NOFACE);                  /* (its back against the tower's front) */
            col_face(&C->s[q], o > 0.0 ? 0 : 1, NOFACE);    /* (its head in the terrace's end) */
            C->s[q].stepFin = (uint8_t)fin->step;
        }
    }
#undef LO
#undef HI
}

static void add_tower_solid(Ctx *C, const HInsert *in, int idx, double y0, double y1) {
    if (in->design == 6) { add_col6(C, in, idx); return; }       /* HM10b3b3 */
    if (in->design == 5) { add_col5(C, in, idx); return; }       /* HM10b3b2 */
    if (in->design == 2) { add_col2(C, in, idx, y1); return; }   /* HM10b3a */
    if (in->design == 3) { add_col3(C, in, idx, y1); return; }
    if (in->design == 4) { add_col4(C, in, idx); return; }       /* HM10b3b1 */
    const HGraph *g = C->g;
    HVol own;
    const HVol *m = home_unit_vol(g, in->vol, in->unit, &own);
    const int u = in->unit, far = C->lod == HSH_FAR, flat = m->roof == HR_FLAT;
    HTowerRubble R;
    const int rubble = home_tower_rubble(g, in, &R);
    const double back = home_tower_back(g, in), zf = in->z - in->depth, zw = in->z + INTO_WALL;
    const double zb = back > 0.0 ? in->z + back : zw, x0 = in->x0, x1 = in->x1, eav = m->eaves;
    /* the concrete precast in panels (HM10): the screen tower's own, the rubble's slabs and cap */
    const int cc = (rubble ? TOWER_CONC : in->col) | HWC_PRECAST;
    const int fcol = rubble ? in->col : cc;
    const uint32_t aux = shared_aux(idx, HG_STAIR);
    (void)y0;
    if (rubble) {
        const double G = BOX_GLASS, q = 0.12, zr = zf - R.lip, band = R.roof - 0.3;
        if (far) {
            ubox(C, u, x0, 0.0, zf, x1, R.floor, zw, HF_WALL, NOFACE, NOFACE, in->fin, fcol);
            ubox(C, u, R.sx0, R.floor - 0.3, zf, R.sx1, y1 + TOWER_CAP, zw, HF_WALL, HF_COPING, NOFACE, in->fin, fcol);
            const int s = ubox(C, u, R.rx0, R.floor - 0.3, zr, R.rx1, R.roof, zw, HF_GLASS, HF_FLAT, HF_WALL, HW_CONCRETE, cc);
            C->s[s].aux = shared_aux(idx, HG_CURTAIN);
            return;
        }
        /* the shaft to the room's slab, the stack from it on up, capped */
        const int sh = ubox(C, u, x0, 0.0, zf, x1, R.floor - 0.3, zw, HF_WALL, HF_COPING, NOFACE, in->fin, fcol);
        ubox(C, u, R.sx0, R.floor - 0.31, zf, R.sx1, y1, zw, HF_WALL, NOFACE, NOFACE, in->fin, fcol);
        ubox(C, u, R.sx0 - 0.06, y1, zf - 0.06, R.sx1 + 0.06, y1 + TOWER_CAP, zw, HF_WALL, HF_COPING, HF_WALL, HW_CONCRETE, cc);
        /* the room: its slab (out under it), a roof slab, glass between, black steel posts at its free corners */
        ubox(C, u, R.rx0, R.floor - 0.3, zr, R.rx1, R.floor, zw, HF_WALL, HF_COPING, HF_WALL, HW_CONCRETE, cc);
        ubox(C, u, R.rx0, band, zr, R.rx1, R.roof, zw, HF_WALL, HF_COPING, HF_WALL, HW_CONCRETE, cc);
        const int s = ubox(C, u, R.rx0 + G, R.floor, zr + G, R.rx1 - G, band, zw, HF_GLASS, NOFACE, NOFACE, HW_CONCRETE, in->col);
        C->s[s].aux = shared_aux(idx, HG_CURTAIN);
        const int open = R.sx0 > x0 + 0.01;   /* the room's free side: away from the stack */
        const double pxo = open ? R.rx0 : R.rx1 - q;
        ubox(C, u, pxo, R.floor, zr, pxo + q, band, zr + q, HF_TRIM, NOFACE, NOFACE, HW_CONCRETE, 2);
        ubox(C, u, pxo, R.floor, in->z - q, pxo + q, band, in->z, HF_TRIM, NOFACE, NOFACE, HW_CONCRETE, 2);
        const double pxs = open ? R.rx1 - q : R.rx0;
        ubox(C, u, pxs, R.floor, zr, pxs + q, band, zr + q, HF_TRIM, NOFACE, NOFACE, HW_CONCRETE, 2);
        const uint32_t hh = hash_combine(g->unit[u].seed, 0xD00Cu + (uint32_t)idx);
        const double fm[2] = { 0.0, -1.0 }, fe[2] = { 1.0, 0.0 }, cx = 0.5 * (x0 + x1);
        hs_opening(C, sh, u, fm, fe, cx - 0.5 * INS_DOOR_W, zf, INS_DOOR_W, 0.02, 0.02 + INS_DOOR_H, 0.12, HF_DOOR, hs_opening_aux(INS_DOOR_W, INS_DOOR_H, (int)(hh & 1u)));
        C->st.doors++;
        tower_canopy(C, in, cc);
        /* slits in the shaft's sides a storey under the room */
        const double zm = zf + 0.5 * in->depth, sw = 0.24;
        for (int k = 0; k < in->s1; ++k) {
            const double f = g->plinth + k * g->storeyH, sl = f + 0.7, top = f + 2.1;
            if (top > R.floor - 0.6) continue;
            for (int e = 0; e < 2; ++e) {
                const double ms[2] = { e ? 1.0 : -1.0, 0.0 }, es[2] = { 0.0, e ? 1.0 : -1.0 };
                const int o = hs_opening(C, sh, u, ms, es, e ? x1 : x0, zm - es[1] * 0.5 * sw, sw, sl, top, 0.15, HF_GLASS, aux | (hs_opening_aux(sw, top - sl, 0) & 0xFFFFFu));
                opening_finish(C, o, in, in->fin, fcol);
            }
        }
        return;
    }
    if (far) {
        /* far: its shaft and head to the deck (the cap's 0.14 m under a pixel) */
        const double top = y1 + TOWER_CAP;
        ubox(C, u, x0, 0.0, zf, x1, top, zw, HF_WALL, HF_COPING, NOFACE, in->fin, fcol);
        if (back > 0.0) ubox(C, u, x0, eav - 0.2, in->z - 0.05, x1, top, zb, HF_WALL, HF_COPING, NOFACE, in->fin, fcol);
        return;
    }
    /* the cap, proud all round: its top the deck */
    ubox(C, u, x0 - 0.08, y1, zf - 0.08, x1 + 0.08, y1 + TOWER_CAP, zb + 0.08, HF_WALL, HF_COPING, HF_WALL, HW_CONCRETE, cc);
    /* the shaft: its back in the wall (the CSG keeps what stands clear of the house) */
    const int sh = ubox(C, u, x0, 0.0, zf, x1, y1, zw, HF_WALL, NOFACE, NOFACE, in->fin, fcol);
    /* the head over the roof */
    int hd = -1;
    if (back > 0.0) hd = ubox(C, u, x0, eav - 0.2, in->z - 0.05, x1, y1, zb, HF_WALL, NOFACE, HF_WALL, in->fin, fcol);
    const uint32_t hh = hash_combine(g->unit[u].seed, 0xD00Cu + (uint32_t)idx);
    const double fm[2] = { 0.0, -1.0 }, fe[2] = { 1.0, 0.0 }, cx = 0.5 * (x0 + x1);
    /* the door at its foot, under its canopy */
    hs_opening(C, sh, u, fm, fe, cx - 0.5 * INS_DOOR_W, zf, INS_DOOR_W, 0.02, 0.02 + INS_DOOR_H, 0.12, HF_DOOR, hs_opening_aux(INS_DOOR_W, INS_DOOR_H, (int)(hh & 1u)));
    C->st.doors++;
    tower_canopy(C, in, cc);
    /* a screen tower's recess up its front, the stairwell's glass at its back */
    float a0, a1, ya, yb;
    if (home_tower_screen(g, in, &a0, &a1, &ya, &yb)) {
        const double w = a1 - a0;
        const int o = hs_opening(C, sh, u, fm, fe, a0, zf, w, ya, yb, 0.3, HF_GLASS, aux | (hs_opening_aux(w, yb - ya, 0) & 0xFFFFFu));
        opening_finish(C, o, in, in->fin, fcol);
    }
    /* slits in its sides, a storey each, and one in a tall head */
    const double zm = zf + 0.5 * in->depth, sw = 0.24;
    for (int k = 0; k <= in->s1 + 1; ++k) {
        const double f = k <= in->s1 ? g->plinth + k * g->storeyH : eav;
        const double sl = f + (k <= in->s1 ? 0.7 : 0.5), top = k <= in->s1 ? f + 2.1 : fmin(y1 - 0.5, eav + 2.4);
        if (top - sl < 0.8 || top > y1 - 0.3) continue;
        for (int s = 0; s < 2; ++s) {
            const double ms[2] = { s ? 1.0 : -1.0, 0.0 }, es[2] = { 0.0, s ? 1.0 : -1.0 };
            const int o = hs_opening(C, sh, u, ms, es, s ? x1 : x0, zm - es[1] * 0.5 * sw, sw, sl, top, 0.15, HF_GLASS, aux | (hs_opening_aux(sw, top - sl, 0) & 0xFFFFFu));
            opening_finish(C, o, in, in->fin, fcol);
        }
    }
    if (flat && hd >= 0 && x1 - x0 > 1.3) {
        /* over a flat roof: the head's door out onto the deck (the glass tower's) */
        const double mb[2] = { 0.0, 1.0 }, eb[2] = { -1.0, 0.0 }, dw = 0.85;
        const double dh = fmin(2.02, y1 - 0.25 - eav);
        hs_opening(C, hd, u, mb, eb, cx + 0.5 * dw, zb, dw, eav + 0.02, eav + 0.02 + dh, 0.12, HF_DOOR, hs_opening_aux(dw, dh, 1));
        C->st.doors++;
    }
    /* over a pitched roof: a hatch up from the stair at the deck's back corner */
    float dx0, dz0, dx1, dz1, dyk;
    if (home_tower_deck(g, in, &dx0, &dz0, &dx1, &dz1, &dyk)) {
        const int right = (int)(hh >> 1 & 1u);
        const double hx = right ? dx1 - 0.6 : dx0;
        ubox(C, u, hx, dyk, dz1 - 0.6, hx + 0.6, dyk + 0.3, dz1, HF_WALL, HF_COPING, NOFACE, HW_CONCRETE, cc);
    }
}

/* ===========================================================================
 * HM5c2c2: the roof's kinds (home_insert_roof.c places them)
 *
 *   unfinished storey  its columns first (their faces show where the walls run flush past them), cast concrete, to the
 *                      next floor's slab; its walls of bare block or brick on the deck's edge (on the parapets), each to its
 *                      own height, holes through them where its windows will go (a notch where a wall stops under their
 *                      heads). Far: its walls.
 *   roof room          concrete and screen rooms: a body and a roof slab proud of it (out over the door on a flat deck), a
 *                      door and windows (a screen room's front a recess the blocks stand in); a container: corrugated steel
 *                      all round, its door and windows cut; glass: a foot band, a roof band, glass between and posts at
 *                      its square corners (a drum's front rounded). A loft room's box runs down into the roof, which
 *                      hides its foot. Far: one solid of its make.
 *   stubs              0.3 m columns of cast concrete standing on the deck (near).
 * ========================================================================= */

#define ROOM_SLAB_S 0.20   /* home_insert_roof.c's ROOM_SLAB and ROOM_HOOD */
#define ROOM_HOOD_S 0.60
#define UNF_CONC    2      /* the unfinished storeys' columns and the stubs: the cast concrete's cool grey (H_CONCRETE) */

/* A box x0..x1, y0..y1, z0..z1 of the given finish: its sides `side`, its top `top`, its foot `bot`. */
static int ubox(Ctx *C, int unit, double x0, double y0, double z0, double x1, double y1, double z1, int side, int top, int bot, int fin, int col) {
    Solid *s = hs_solid_new(C, unit, -1, 0);
    s->kind = SK_INS;
    s->wallFin = (uint8_t)fin; s->wallCol = (uint8_t)col; s->trimCol = (uint8_t)col;
    hs_plane(s, -1, 0, 0, x0, 0, 0, side);
    hs_plane(s, 1, 0, 0, x1, 0, 0, side);
    hs_plane(s, 0, 0, -1, 0, 0, z0, side);
    hs_plane(s, 0, 0, 1, 0, 0, z1, side);
    hs_plane(s, 0, 1, 0, 0, y1, 0, top);
    hs_plane(s, 0, -1, 0, 0, y0, 0, bot);
    for (int i = 0; i < s->np; ++i) s->noWin[i] = 1;
    hs_lift(s, C->dy ? C->dy[unit] : 0.0);
    return (int)(s - C->s);
}

static void add_unfinished(Ctx *C, const HInsert *in) {
    const HGraph *g = C->g;
    const int u = in->unit, far = C->lod == HSH_FAR;
    float y0, y1;
    home_insert_span(g, in, &y0, &y1);
    const double base = y0 - 0.05, c = 0.5 * UNF_COL, T = UNF_WALL;
    if (!far) {
        float col[48][2];
        const int nc = home_unf_columns(g, in, col, 48);
        for (int k = 0; k < nc; ++k)
            ubox(C, u, col[k][0] - c, base, col[k][1] - c, col[k][0] + c, y1, col[k][1] + c, HF_WALL, HF_COPING, NOFACE, HW_CONCRETE, UNF_CONC);
    }
    HUnfWall W[4];
    const int nw = home_unf_walls(g, in, W);
    for (int i = 0; i < nw; ++i) {
        const HUnfWall *w = &W[i];
        double x0, x1, z0, z1;
        switch (w->wall) {
        case HIW_FRONT: x0 = w->a0; x1 = w->a1; z0 = w->face; z1 = w->face + T; break;
        case HIW_BACK:  x0 = w->a0; x1 = w->a1; z0 = w->face - T; z1 = w->face; break;
        case HIW_WEST:  x0 = w->face; x1 = w->face + T; z0 = w->a0; z1 = w->a1; break;
        default:        x0 = w->face - T; x1 = w->face; z0 = w->a0; z1 = w->a1; break;
        }
        const double wt = y0 + w->h;
        const int s = ubox(C, u, x0, base, z0, x1, wt, z1, HF_WALL, HF_COPING, NOFACE, in->fin, in->col);
        if (far) continue;
        /* the holes its windows will fill, through it; a notch to its top where it stops near their heads */
        float mid[16], wid[16];
        const int nh = home_unf_holes(g, in, w, mid, wid, 16);
        const double m[2] = { w->wall == HIW_WEST ? -1.0 : w->wall == HIW_EAST ? 1.0 : 0.0, w->wall == HIW_FRONT ? -1.0 : w->wall == HIW_BACK ? 1.0 : 0.0 };
        const double e[2] = { -m[1], m[0] };
        const double sill = y0 + 0.87, head = wt < y0 + 2.4 ? wt + 0.1 : y0 + 2.16;   /* (off the 5 cm steps: home_insert_roof.c) */
        for (int k = 0; k < nh; ++k) {
            const double px = home_wall_side(w->wall) ? w->face : mid[k], pz = home_wall_side(w->wall) ? mid[k] : w->face;
            const int o = hs_opening(C, s, u, m, e, px - e[0] * 0.5 * wid[k], pz - e[1] * 0.5 * wid[k], wid[k], sill, head, T + 0.04, NOFACE, 0);
            if (o >= 0) { C->s[o].wallFin = in->fin; C->s[o].wallCol = in->col; }
        }
    }
}

/* A roof room's plan: square, or its front corners rounded by in->r (K chords a quarter); every side a face. */
static void plan_room(const HInsert *in, int K, Plan *P) {
    const double zf = in->z - in->depth;
    P->n = 0;
    edge(P, -1.0, 0.0, -in->x0, 0);
    if (K > 0 && in->r > 0.05f) {
        const double r = in->r, half = 0.5 * PI_D / K;
        for (int q = 0; q < 2; ++q) {
            const double cx = q ? in->x1 - r : in->x0 + r, cz = zf + r, a0 = q ? 1.5 * PI_D : PI_D;
            for (int k = 0; k < K; ++k) {
                const double am = a0 + (2 * k + 1) * half, mx = cos(am), mz = sin(am);
                edge(P, mx, mz, mx * cx + mz * cz + r * cos(half), 0);
            }
            if (!q) edge(P, 0.0, -1.0, -zf, 0);
        }
    } else edge(P, 0.0, -1.0, -zf, 0);
    edge(P, 1.0, 0.0, in->x1, 0);
    edge(P, 0.0, 1.0, in->z, 0);
}

/* A glass room: its foot (a band on the deck; a loft room's up to just over the roof's covering at its front), a roof band,
 * glass between, painted steel posts at its square corners; a room on a deck's door a glazed pair in its front. */
static void add_room_glass(Ctx *C, const HInsert *in, int idx, const Plan *P, double y0, double y1, double cov) {
    const HGraph *g = C->g;
    const int u = in->unit, flat = !in->raised;
    const double zf = in->z - in->depth, foot = flat ? y0 + 0.15 : cov + 0.12, band = y1 - 0.22;
    plan_solid(C, in, P, 0.0, y0, foot, HF_TRIM, HF_TRIM, NOFACE);
    plan_solid(C, in, P, 0.0, band, y1, HF_TRIM, HF_TRIM, HF_TRIM);
    const int s = plan_solid(C, in, P, -BOX_GLASS, foot, band, HF_GLASS, NOFACE, NOFACE);
    C->s[s].aux = shared_aux(idx, HG_CURTAIN);
    const double q = POST;
    for (int k = 0; k < 4; ++k) {
        const int right = k & 1, back = k >> 1;
        if (!back && in->r > 0.05f) continue;   /* a drum's front is its glass */
        const double x0 = right ? in->x1 - q : in->x0, z0 = back ? in->z - q : zf;
        ubox(C, u, x0, y0, z0, x0 + q, band, z0 + q, HF_TRIM, NOFACE, NOFACE, HW_CONCRETE, in->col);
    }
    float dx;
    if (home_room_door(g, in, &dx)) {
        const double m[2] = { 0.0, -1.0 }, e[2] = { 1.0, 0.0 }, h = fmin(2.05, band - foot - 0.05);
        const int o = hs_opening(C, s, u, m, e, dx - 0.5 * INS_DOOR_W, zf + BOX_GLASS, INS_DOOR_W, foot, foot + h, 0.06, HF_GLASS,
                                 hs_opening_aux(INS_DOOR_W, h, HG_CASEMENT));
        opening_finish(C, o, in, HW_CONCRETE, in->col);
        C->st.doors++;
    }
}

/* HM5n3b2: a box dormer through a front-gabled main's side slope (craftsman 2, 6; Spanish 4, 6), its plan along that side:
 * glass (a foot band to over the roof's covering at its face, a roof band, glass between, posts at its corners) or concrete
 * (a body, its roof slab proud of it and run back into the roof, a window or two in its face and, `screen`, a narrow one in
 * its street end over the covering). Far: one solid. */
static void add_side_room(Ctx *C, const HInsert *in, int idx) {
    const HGraph *g = C->g;
    const int u = in->unit, glass = in->face == HIF_GLASS;
    float y0, y1, fx0, fx1, fz0, fz1;
    home_insert_span(g, in, &y0, &y1);
    home_ins_rect(in, in->x0, in->x1, 0.0f, in->depth, &fx0, &fx1, &fz0, &fz1);
    const double x0 = fx0, x1 = fx1, z0 = fz0, z1 = fz1, cov = home_room_sill(g, in);
    const double nx = in->wall == HIW_EAST ? 1.0 : -1.0, xf = in->z + nx * in->depth;   /* its face */
    if (C->lod == HSH_FAR) {
        const int s = ubox(C, u, x0, y0, z0, x1, y1, z1, glass ? HF_GLASS : HF_WALL, glass ? HF_TRIM : HF_FLAT, NOFACE, in->fin, in->col);
        if (glass) C->s[s].aux = shared_aux(idx, HG_CURTAIN);
        return;
    }
    if (glass) {
        const double foot = cov + 0.12, band = y1 - 0.22, G = BOX_GLASS, q = POST;
        ubox(C, u, x0, y0, z0, x1, foot, z1, HF_TRIM, HF_TRIM, NOFACE, HW_CONCRETE, in->col);
        ubox(C, u, x0, band, z0, x1, y1, z1, HF_TRIM, HF_TRIM, HF_TRIM, HW_CONCRETE, in->col);
        const int s = ubox(C, u, x0 + G, foot, z0 + G, x1 - G, band, z1 - G, HF_GLASS, NOFACE, NOFACE, HW_CONCRETE, in->col);
        C->s[s].aux = shared_aux(idx, HG_CURTAIN);
        for (int k = 0; k < 4; ++k) {
            const double px = k & 1 ? x1 - q : x0, pz = k & 2 ? z1 - q : z0;
            ubox(C, u, px, y0, pz, px + q, band, pz + q, HF_TRIM, NOFACE, NOFACE, HW_CONCRETE, in->col);
        }
        return;
    }
    const double top = y1 - ROOM_SLAB_S;
    const int b = ubox(C, u, x0, y0, z0, x1, top, z1, HF_WALL, NOFACE, NOFACE, in->fin, in->col);
    const uint32_t h = hash_combine(g->unit[u].seed, 0x7C10u + (uint32_t)idx);
    {
        /* its roof slab, 0.12 m out over its face, 0.1 past its ends and back into the roof */
        const int s = ubox(C, u, x0 - (nx < 0.0 ? 0.12 : 0.1), top, z0 - 0.1, x1 + (nx > 0.0 ? 0.12 : 0.1), y1, z1 + 0.1, HF_COPING, HF_FLAT, HF_SOFFIT, in->fin, in->col);
        C->s[s].trimCol = (uint8_t)(h & 1u ? 0 : 4);   /* its soffit white or grey */
    }
    /* the face's windows (home_room_windows: along it, z); an opening runs along e = (-m.z, m.x) from its start */
    const double m[2] = { nx, 0.0 }, e[2] = { 0.0, nx };
    float win[4][4];
    const int nw = home_room_windows(g, in, win, 4);
    for (int k = 0; k < nw; ++k) {
        const double w = win[k][1] - win[k][0], ht = win[k][3] - win[k][2], c = 0.5 * (win[k][0] + win[k][1]);
        const int o = hs_opening(C, b, u, m, e, xf, c - e[1] * 0.5 * w, w, win[k][2], win[k][3], 0.1, HF_GLASS, hs_opening_aux(w, ht, w > 1.3 ? HG_CURTAIN : HG_CASEMENT));
        opening_finish(C, o, in, in->fin, in->col);
    }
    /* a narrow window in its street end, by its face, its sill over the covering at its inner edge */
    if (in->screen) {
        HVol own;
        const HVol *mv = home_unit_vol(g, in->vol, in->unit, &own);
        const double tp = tan(mv->pitch * PI_D / 180.0), sw = 0.6, in0 = 0.3;
        const double sill = cov + tp * (in0 + sw) + 0.2, head = top - 0.3;
        if (head - sill >= 0.6 && in->depth >= in0 + sw + 0.3f) {
            const double ms[2] = { 0.0, -1.0 }, es[2] = { 1.0, 0.0 };
            const double wx0 = nx < 0.0 ? xf + in0 : xf - in0 - sw;
            const int o = hs_opening(C, b, u, ms, es, wx0, z0, sw, sill, head, 0.1, HF_GLASS, hs_opening_aux(sw, head - sill, HG_PLAIN));
            opening_finish(C, o, in, in->fin, in->col);
        }
    }
}

static void add_room(Ctx *C, const HInsert *in, int idx) {
    if (home_wall_side(in->wall)) { add_side_room(C, in, idx); return; }   /* HM5n3b2 */
    const HGraph *g = C->g;
    const int u = in->unit, far = C->lod == HSH_FAR, flat = !in->raised;
    float y0, y1;
    home_insert_span(g, in, &y0, &y1);
    const double zf = in->z - in->depth, cov = home_room_sill(g, in);
    int K = 0;
    if (in->r > 0.05f) { K = (int)floor(in->r / 0.3 + 0.5); K = K < 3 ? 3 : K > 6 ? 6 : K; }
    Plan P;
    plan_room(in, far && K ? 2 : K, &P);
    const int glass = in->face == HIF_GLASS, cont = in->face == HIF_CONTAINER, screen = in->face == HIF_SCREEN;
    if (far) {
        if (glass) { const int s = plan_solid(C, in, &P, 0.0, y0, y1, HF_GLASS, HF_TRIM, NOFACE); C->s[s].aux = shared_aux(idx, HG_CURTAIN); }
        else if (cont) { const int s = plan_solid(C, in, &P, 0.0, y0, y1, HF_ROOF, HF_ROOF, NOFACE); C->s[s].roofFin = HRM_METAL; C->s[s].roofCol = in->col; }
        else plan_solid(C, in, &P, 0.0, y0, y1, HF_WALL, HF_FLAT, NOFACE);
        return;
    }
    if (glass) { add_room_glass(C, in, idx, &P, y0, y1, cov); return; }
    const double top = cont ? y1 : y1 - ROOM_SLAB_S;
    const int b = cont ? plan_solid(C, in, &P, 0.0, y0, y1, HF_ROOF, HF_ROOF, NOFACE) : plan_solid(C, in, &P, 0.0, y0, top, HF_WALL, NOFACE, NOFACE);
    const int rFin = cont ? HW_BLOCK : in->fin, rCol = cont ? 1 : in->col;
    const uint32_t h = hash_combine(g->unit[u].seed, 0x7C10u + (uint32_t)idx);
    if (cont) { C->s[b].roofFin = HRM_METAL; C->s[b].roofCol = in->col; C->s[b].wallFin = HW_BLOCK; C->s[b].wallCol = 1; }
    else {
        /* its roof slab, proud of it all round, out over the door of a room on a deck (a loft room's runs back into the roof) */
        const int s = ubox(C, u, in->x0 - 0.1, top, zf - (flat ? ROOM_HOOD_S : 0.12), in->x1 + 0.1, y1, in->z + 0.1, HF_COPING, HF_FLAT, HF_SOFFIT, in->fin, in->col);
        C->s[s].trimCol = (uint8_t)(h & 1u ? 0 : 4);   /* its soffit white or grey */
    }
    const double m[2] = { 0.0, -1.0 }, e[2] = { 1.0, 0.0 };
    float dx;
    if (home_room_door(g, in, &dx)) {
        const int o = hs_opening(C, b, u, m, e, dx - 0.5 * INS_DOOR_W, zf, INS_DOOR_W, y0 + 0.02, y0 + INS_DOOR_H, 0.12, HF_DOOR,
                                 hs_opening_aux(INS_DOOR_W, INS_DOOR_H - 0.02, (int)(h >> 1 & 1u)));
        opening_finish(C, o, in, rFin, rCol);
        C->st.doors++;
    }
    float win[4][4];
    const int nw = home_room_windows(g, in, win, 4);
    for (int k = 0; k < nw; ++k) {
        const double w = win[k][1] - win[k][0], ht = win[k][3] - win[k][2];
        /* a screen room's recess, glass at its back (hs_roof_insert stands the blocks in its mouth) */
        const uint32_t aux = screen ? shared_aux(idx, HG_CURTAIN) | (hs_opening_aux(w, ht, 0) & 0xFFFFFu) : hs_opening_aux(w, ht, w > 1.3 ? HG_CURTAIN : HG_CASEMENT);
        const int o = hs_opening(C, b, u, m, e, win[k][0], zf, w, win[k][2], win[k][3], screen ? fmin(0.4, in->depth - 0.3) : cont ? 0.08 : 0.1, HF_GLASS, aux);
        opening_finish(C, o, in, rFin, rCol);
    }
    /* a concrete room on a deck: a narrow window in a side a time in two */
    if (flat && in->face == HIF_CONCRETE && in->depth >= 2.2f && (h >> 2 & 1u)) {
        const double sw = 0.6, zm = zf + 0.5 * in->depth, sl = y0 + 0.9, hd = top - 0.3;
        const int right = (int)(h >> 3 & 1u);
        const double ms[2] = { right ? 1.0 : -1.0, 0.0 }, es[2] = { 0.0, right ? 1.0 : -1.0 };
        const int o = hs_opening(C, b, u, ms, es, right ? in->x1 : in->x0, right ? zm - 0.5 * sw : zm + 0.5 * sw, sw, sl, hd, 0.1, HF_GLASS, hs_opening_aux(sw, hd - sl, HG_PLAIN));
        opening_finish(C, o, in, rFin, rCol);
    }
}

/* The starter-bar stubs on RCC and self-built roofs (near; hs_stubs sets their bars on them): on the parapets' copings, a
 * millimetre over them so neither cuts the other's faces (the stubs cost their own ten triangles) */
static void add_stubs(Ctx *C) {
    if (C->lod == HSH_FAR) return;
    const HGraph *g = C->g;
    const double c = 0.5 * STUB_W;
    for (int u = 0; u < g->nunit; ++u) {
        float st[24][3], deck, base;
        const int n = home_stubs(g, u, st, 24, &deck, &base);
        for (int k = 0; k < n; ++k)
            ubox(C, u, st[k][0] - c, base + 0.001, st[k][1] - c, st[k][0] + c, deck + st[k][2], st[k][1] + c, HF_WALL, HF_COPING, NOFACE, HW_CONCRETE, UNF_CONC);
    }
}

void hs_add_inserts(Ctx *C) {
    const HGraph *g = C->g;
    add_stubs(C);   /* HM5c2c2 */
    for (int i = 0; i < g->nins; ++i) {
        const HInsert *in = &g->ins[i];
        if (in->unit < 0 || in->unit >= g->nunit || !home_insert_built(in->kind)) continue;
        if (in->kind == HI_UNFINISHED) { add_unfinished(C, in); continue; }   /* HM5c2c2 */
        if (in->kind == HI_ROOFROOM) { add_room(C, in, i); continue; }
        if (home_insert_membered(in)) {
            add_members(C, in, i);
            if (in->kind == HI_STAIRS && C->lod == HSH_NEAR) add_stair_doors(C, in, i);
            continue;
        }
        float y0, y1;
        home_insert_span(g, in, &y0, &y1);
        if (in->kind == HI_TOWER) { if (home_tower_solid(in)) add_tower_solid(C, in, i, y0, y1); else add_tower(C, in, i, y0, y1); continue; }
        if (in->kind == HI_BOX && in->design == 2 && g->style == HS_CRAFTSMAN) { add_cr2(C, in, i); continue; }   /* HM10b4a1 */
        if (in->kind == HI_BOX && in->design == 6 && g->style == HS_CRAFTSMAN) { add_cr6(C, in, i); continue; }   /* HM10b4a2 */
        if (in->kind == HI_BOX && in->design == 3 && g->style == HS_CRAFTSMAN) { add_cr3(C, in, i); continue; }   /* HM10b4b */
        if (in->kind == HI_BOX && in->design == 4 && g->style == HS_CRAFTSMAN) { add_cr4(C, in, i); continue; }
        if (in->kind == HI_BOX && in->design == 5 && g->style == HS_CRAFTSMAN) { add_cr5(C, in, i); continue; }
        if (C->lod == HSH_FAR) { add_far(C, in, i, y0, y1); continue; }
        if (in->kind == HI_ROUND) add_round(C, in, i, y0, y1);
        else if (home_box_framed(g, in)) add_framed(C, in, i, y0, y1);   /* HM10 */
        else if (in->face == HIF_GLASS) add_glass(C, in, i, y0, y1);
        else add_box(C, in, i, y0, y1);
    }
}
