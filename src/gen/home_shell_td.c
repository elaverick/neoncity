#include "home_shell_internal.h"
#include <math.h>
#include <string.h>

#define PI_D 3.14159265358979323846

/* ===========================================================================
 * HM10b2a: the triple-decker's drum (its sheet's panel 3; docs/residential-panels-na.md TD3), the drum's design's wing
 * (HWING_DRUM, building_residential.c td_drum_add) in the bay's place: a concrete drum the house's full height and
 * TD_DRUM_RISE over its roof's deck, its middle on the front's line, so half of it stands in the main and the CSG takes the
 * main's corner inside it away (the glass wrapping on into the side with no hard corner past it).
 *
 * Rings of one plan (TD_DRUM_N facets, the first facing the street), bottom to top: a stone base course to the ground
 * storey's sill (the basement's rubble); each storey's ribbon glass TD_DRUM_IN in from the drum's line, each facet a pane
 * (emit_all: its mullions at the facets' edges, about eight in view), every pane of a storey sharing its key (lit as one
 * room); between them the spandrels, a third of a storey and more, in the walls' precast panels, a nosing ring
 * TD_DRUM_NOSE proud at each spandrel's foot (the glass's head) and its top (the sill of the glass over it); over the deck
 * the clerestory band of glass (the stair to the roof behind it) under a cast cap a little out past the drum.
 * Far, one prism of eight facets to the cap, the house's windows painted on it.
 * ========================================================================= */

#define TD_DRUM_NFAR 8
#define CAP_OUT      0.08   /* the cap, out past the drum's line */
#define CAP_H        0.22
#define NOSE_H       0.07
#define CLERE_IN     0.06   /* the clerestory's glass, in from the drum's line */
#define DRUM_INS     15     /* its glass's key among the house's insertions' (house_surf.h HOUSE_AUX_INS: past theirs) */

int home_td_drum(const HGraph *g, int vi, HTdDrum *D) {
    if (!g || vi < 0 || vi >= g->nvol) return 0;
    const HVol *v = &g->vol[vi];
    if (g->style != HS_TRIPLEDECKER || v->role != HV_WING || v->kind != HWING_DRUM || v->parent < 0) return 0;
    const HVol *m = &g->vol[v->parent];
    memset(D, 0, sizeof(*D));
    D->cx = 0.5f * (v->x0 + v->x1); D->cz = 0.5f * (v->z0 + v->z1); D->r = 0.5f * (v->x1 - v->x0);
    const float sh = g->storeyH, P = g->plinth, glass = 0.65f * sh;   /* (the spandrels the storey's other 0.35) */
    D->storeys = m->storeys < 4 ? m->storeys : 4;
    for (int k = 0; k < D->storeys; ++k) {
        D->sill[k] = P + k * sh + 0.55f;
        D->head[k] = fminf(D->sill[k] + glass, m->eaves - 0.3f);
    }
    D->base = D->sill[0];
    D->cap1 = v->top;
    D->cap0 = D->cap1 - (float)CAP_H;
    D->clere0 = m->eaves + HVOL_LOW + 0.08f;   /* (over the main's upstand) */
    D->clere1 = D->cap0;
    return 1;
}

static void dir_n(int k, int n, double *nx, double *nz) { const double a = -0.5 * PI_D + 2.0 * PI_D * k / n; *nx = cos(a); *nz = sin(a); }

/* a ring of the drum's plan rr from its middle, y0..y1 (the house's frame, unlifted: add_volume lifts it) */
static Solid *ring(Ctx *C, int u, int vi, const HTdDrum *D, int N, double rr, double y0, double y1, int side, int top, int bot, int fin, int col) {
    Solid *s = hs_solid_new(C, u, vi, 0);
    s->kind = SK_BODY;
    s->wallFin = (uint8_t)fin; s->wallCol = (uint8_t)col;
    for (int k = 0; k < N; ++k) {
        double nx, nz;
        dir_n(k, N, &nx, &nz);
        hs_plane(s, nx, 0.0, nz, D->cx + nx * rr, 0.0, D->cz + nz * rr, side);
    }
    hs_plane(s, 0, 1, 0, 0, y1, 0, top);
    hs_plane(s, 0, -1, 0, 0, y0, 0, bot);
    for (int i = 0; i < s->np; ++i) s->noWin[i] = 1;
    return s;
}

static uint32_t drum_glass_aux(int storey) { (void)storey; return (uint32_t)HG_CURTAIN << HOUSE_AUX_PATTERN | HOUSE_AUX_SHARED | (uint32_t)DRUM_INS << HOUSE_AUX_INS; }

void hs_td_drum(Ctx *C, const HVol *v, int vi, int u) {
    const HGraph *g = C->g;
    HTdDrum D;
    if (!home_td_drum(g, vi, &D)) return;
    const HFinish *F = &C->fin[u];
    const int wf = F->wall, wc = F->wallCol;
    const int nose = HW_CONCRETE, noseCol = wc & 7;   /* (the nosings plain cast, the walls' concrete's tone) */
    const int base = F->zoneFin == HW_RUBBLE ? HW_RUBBLE : HW_STONE, baseCol = F->zoneFin == HW_RUBBLE ? F->zoneCol : 0;
    const double r = D.r, y0 = v->y0 - 0.02;
    if (C->lod == HSH_FAR) {
        Solid *s = ring(C, u, vi, &D, TD_DRUM_NFAR, r, y0, D.cap1, HF_WALL, HF_COPING, NOFACE, wf, wc);
        for (int i = 0; i < s->np; ++i) s->noWin[i] = 0;
        s->aux = hs_window_rhythm(g, v);
        C->body[vi][u] = (int)(s - C->s);
        return;
    }
    const int N = TD_DRUM_N;
    /* the base course, its ledge (the ground storey's sill) */
    Solid *b = ring(C, u, vi, &D, N, r, y0, D.base, HF_WALL, HF_WALL, NOFACE, base, baseCol);
    C->body[vi][u] = (int)(b - C->s);
    ring(C, u, vi, &D, N, r + TD_DRUM_NOSE, D.base - NOSE_H, D.base, HF_WALL, HF_COPING, HF_WALL, nose, noseCol);
    double cur = D.base;
    for (int k = 0; k < D.storeys; ++k) {
        const double sl = D.sill[k], hd = D.head[k];
        if (hd - sl < 0.8) continue;
        if (sl - cur > 0.02) {
            /* the spandrel under it: a nosing at its foot (the glass under's head) unless it is the base's ledge, one at its top */
            ring(C, u, vi, &D, N, r, cur, sl, HF_WALL, HF_WALL, HF_WALL, wf, wc);
            if (cur > D.base + 0.01) ring(C, u, vi, &D, N, r + TD_DRUM_NOSE, cur - 0.01, cur + NOSE_H, HF_WALL, HF_COPING, HF_WALL, nose, noseCol);
            ring(C, u, vi, &D, N, r + TD_DRUM_NOSE, sl - NOSE_H, sl, HF_WALL, HF_COPING, HF_WALL, nose, noseCol);
        }
        Solid *gl = ring(C, u, vi, &D, N, r - TD_DRUM_IN, sl - 0.01, hd + 0.01, HF_GLASS, NOFACE, NOFACE, wf, wc);
        gl->kind = SK_INS;   /* (its panes: a window's of the main behind it is blocked by the spandrels round it) */
        gl->aux = drum_glass_aux(k);
        gl->trimCol = 2;     /* black steel frames (the panel's) */
        cur = hd;
    }
    /* the top storey's spandrel up past the deck to the clerestory, its nosing at the foot */
    ring(C, u, vi, &D, N, r, cur, D.clere0, HF_WALL, HF_WALL, HF_WALL, wf, wc);
    ring(C, u, vi, &D, N, r + TD_DRUM_NOSE, cur - 0.01, cur + NOSE_H, HF_WALL, HF_COPING, HF_WALL, nose, noseCol);
    ring(C, u, vi, &D, N, r + TD_DRUM_NOSE, D.clere0 - NOSE_H, D.clere0, HF_WALL, HF_COPING, HF_WALL, nose, noseCol);
    Solid *cl = ring(C, u, vi, &D, N, r - CLERE_IN, D.clere0 - 0.01, D.clere1 + 0.01, HF_GLASS, NOFACE, NOFACE, wf, wc);
    cl->kind = SK_INS;
    cl->aux = drum_glass_aux(D.storeys);
    cl->trimCol = 2;
    ring(C, u, vi, &D, N, r + CAP_OUT, D.cap0, D.cap1, HF_WALL, HF_COPING, HF_WALL, nose, noseCol);
}

/* its basement light: a small window in the base course's facet towards the side yard (the panel's), where the base
 * stands a metre over the ground (the house's openings are cut after the volumes: add_windows) */
void hs_td_drum_windows(Ctx *C, int vi, int u, int host) {
    const HGraph *g = C->g;
    HTdDrum D;
    if (C->lod == HSH_FAR || host < 0 || !home_td_drum(g, vi, &D) || D.base < 1.0f) return;
    const HVol *v = &g->vol[vi], *m = &g->vol[v->parent];
    const int west = D.cx < 0.5f * (m->x0 + m->x1);
    /* the facet a quarter round from the street's towards the side (k 2 of 16 is 45 degrees: its side's) */
    const int k = west ? TD_DRUM_N - 3 : 3;
    double nx, nz;
    dir_n(k, TD_DRUM_N, &nx, &nz);
    const double side = 2.0 * D.r * tan(PI_D / TD_DRUM_N), w = fmin(0.5, side - 0.12);
    if (w < 0.3) return;
    const double mm[2] = { nx, nz }, e[2] = { -nz, nx };
    const double fx = D.cx + nx * D.r, fz = D.cz + nz * D.r, a0 = (e[0] * fx + e[1] * fz) - 0.5 * w;
    const double at = nx * fx + nz * fz, ax = mm[0] * at + e[0] * a0, az = mm[1] * at + e[1] * a0;
    const double y1 = D.base - NOSE_H - 0.12, y0 = fmax(0.15, y1 - 0.4);
    if (y1 - y0 < 0.25) return;
    hs_opening(C, host, u, mm, e, ax, az, w, y0, y1, 0.12, HF_GLASS, hs_opening_aux(w, y1 - y0, HG_PLAIN));
}

/* ===========================================================================
 * HM10b2b: the cornice slab's piers (the triple-decker's design 5, its sheet's panel 5; docs/residential-panels-na.md TD5
 * item 4): the stack's posts rebuilt as square panelled concrete piers. Each storey's: a base and a capital TD5_PIER_OUT
 * proud, a shaft between of a core TD5_PIER_REC in from the pier's line and four corner fillets on that line (each face a
 * recessed panel between two of them); the ground deck's stand on a stone pedestal from the ground to TD5_PED over the deck
 * (the plinth's stone, the panel's). Pale cast concrete; the kit's balustrades run between them (HsPost cast 3).
 * ========================================================================= */
#define TD5_CONC 0   /* the piers' concrete: the pale cream (H_CONCRETE) */

static void td5_box(Ctx *C, int u, int pi, double x0, double y0, double z0, double x1, double y1, double z1, int fin, int col, int top) {
    Solid *s = hs_box(C, u, pi, x0, y0, z0, x1, y1, z1, HF_WALL, top, NOFACE);
    s->wallFin = (uint8_t)fin; s->wallCol = (uint8_t)col;
    for (int i = 0; i < s->np; ++i) s->noWin[i] = 1;
    hs_lift(s, C->dy ? C->dy[u] : 0.0);
}

void hs_td5_pier(Ctx *C, int u, int pi, double x, double z, double y0, double y1, int ground) {
    const HFinish *F = &C->fin[u];
    const double P = TD5_PIER, O = P + TD5_PIER_OUT, cap = TD5_PIER_CAP, c = P - TD5_PIER_REC, f = TD5_PIER_FIL;
    if (ground) {
        /* the pedestal: the plinth's stone (the basement's rubble where it is), from the ground at the steps' foot */
        const int fin = F->zoneFin == HW_RUBBLE ? HW_RUBBLE : HW_STONE, col = F->zoneFin == HW_RUBBLE ? F->zoneCol : 0;
        const double yg = u >= 0 && u < C->g->nunit ? -C->g->unit[u].fall : 0.0;
        td5_box(C, u, pi, x - O - 0.03, yg, z - O - 0.03, x + O + 0.03, y0 + TD5_PED, z + O + 0.03, fin, col, HF_COPING);
        y0 += TD5_PED;
    }
    if (y1 - y0 < 2.0 * cap + 0.4) return;
    if (C->lod == HSH_FAR) { td5_box(C, u, pi, x - P, y0, z - P, x + P, y1, z + P, HW_CONCRETE, TD5_CONC, HF_WALL); return; }
    td5_box(C, u, pi, x - O, y0, z - O, x + O, y0 + cap, z + O, HW_CONCRETE, TD5_CONC, HF_COPING);
    td5_box(C, u, pi, x - O, y1 - cap, z - O, x + O, y1, z + O, HW_CONCRETE, TD5_CONC, HF_WALL);
    const double a = y0 + cap - 0.01, b = y1 - cap + 0.01;
    td5_box(C, u, pi, x - c, a, z - c, x + c, b, z + c, HW_CONCRETE, TD5_CONC, HF_WALL);
    for (int i = 0; i < 4; ++i) {
        const double sx = i & 1 ? 1.0 : -1.0, sz = i & 2 ? 1.0 : -1.0;
        const double fx0 = sx > 0 ? x + P - f : x - P, fz0 = sz > 0 ? z + P - f : z - P;
        td5_box(C, u, pi, fx0, a, fz0, fx0 + f, b, fz0 + f, HW_CONCRETE, TD5_CONC, HF_WALL);
    }
}

/* ===========================================================================
 * HM10b2b: the raked buttresses (the triple-decker's designs 4 and 6, its sheet's panels 4 and 6; home.h HTdButt): each a
 * cast pier from under the ground at the steps' foot to its top, its sides plumb, its front one plane raked back from its
 * foot (out in the front yard) to its top (by the stack's front), its back into the main's front (the part past the side
 * wall faced), in the design's precast panels. Both levels, before the windows (none is cut behind one).
 * ========================================================================= */
void hs_td_butts(Ctx *C, int u) {
    const HGraph *g = C->g;
    HTdButt b[2];
    const int n = home_td_butts(g, u, b);
    if (!n) return;
    const uint8_t pc = home_td_precast(g, u);
    const double yg = -g->unit[u].fall - 0.05, dyu = C->dy ? C->dy[u] : 0.0;
    HTdCut cut[4];
    const int ncut = C->lod == HSH_FAR ? 0 : home_td_cuts(g, u, cut);
    for (int i = 0; i < n; ++i) {
        const HTdButt *B = &b[i];
        const double H = B->y1;
        Solid *s = hs_solid_new(C, u, -1, 0);
        const int si = (int)(s - C->s);
        s->kind = SK_BODY;
        s->wallFin = HW_CONCRETE; s->wallCol = pc;
        hs_plane(s, -1.0, 0.0, 0.0, B->x0, 0.0, 0.0, HF_WALL);
        hs_plane(s, 1.0, 0.0, 0.0, B->x1, 0.0, 0.0, HF_WALL);
        hs_plane(s, 0.0, B->zt - B->zf, -H, 0.0, 0.0, B->zf, HF_WALL);   /* (its front: zf at y 0, zt at y1) */
        hs_plane(s, 0.0, 0.0, 1.0, 0.0, 0.0, B->z1, HF_WALL);
        hs_plane(s, 0.0, 1.0, 0.0, 0.0, B->y1, 0.0, HF_COPING);
        hs_plane(s, 0.0, -1.0, 0.0, 0.0, yg, 0.0, NOFACE);
        for (int q = 0; q < s->np; ++q) s->noWin[q] = 1;
        hs_lift(s, dyu);
        /* (design 4's inner: its cutouts through it, a storey each, their front raked as its own; reveals in its precast) */
        for (int k = 0; i == 0 && k < ncut; ++k) {
            const HTdCut *c = &cut[k];
            const int ci = hs_carve(C, si, u, B->x0 - 0.05, c->zf0 - 0.05, B->x1 + 0.05, c->zb, c->y0, c->y1, HST_CONCRETE);
            if (ci < 0) continue;
            Solid *k2 = &C->s[ci];
            hs_plane(k2, 0.0, B->zt - B->zf, -H, 0.0, dyu, B->zf + TD4_CUT_EDGE, HF_WALL);
            k2->wallFin = C->s[si].wallFin; k2->wallCol = C->s[si].wallCol;
        }
    }
}

/* ===========================================================================
 * HM10b2b: the tower (the triple-decker's design 6, its sheet's panel 6; docs/residential-panels-na.md TD6), HWING_TDTOWER in
 * the bay's place at the far corner (building_residential.c td6_tower_add): the house's common stair and hall. A box in the
 * design's precast panels from the ground to a cast cap TD6_TOWER_RISE over the main's deck, its front flush with the stack's,
 * TD6_TOWER_BACK into the main. Near (hs_td_tower_windows): the door at its foot in a reveal TD6_REVEAL deep at the plinth's
 * level (its landing; the door add_front's), a cast canopy over it carried over the buttress; the strip recess up its front
 * from the second floor to under the cap, the stairwell's glass at its back (the star breeze blocks in its mouth, home_region.c);
 * a column of slits up its front beside the strip and up its free side, a storey each; a door out onto the deck from its head.
 * ========================================================================= */
#define TT_CAP_H   0.25
#define TT_CAP_OUT 0.08
#define TT_SLIT_W  0.2
#define TT_SLIT_H  1.3
#define TT_CAN_T   0.2    /* the canopy's slab */
#define TT_CAN_D   1.0    /* ...its reach past the front */
#define TT_REV_H   2.55   /* the reveal's head over the plinth */

static int tt_strip(const HGraph *g, const HVol *v, int u, double *x0, double *x1, double *y0, double *y1) {
    const HVol *m = &g->vol[home_main(g)];
    const int east = 0.5f * (v->x0 + v->x1) > 0.5f * (m->x0 + m->x1);   /* (its free face at x1) */
    const double sw = TD6_STRIP * (m->x1 - m->x0), far = east ? v->x1 - 0.35 : v->x0 + 0.35;
    *x0 = east ? far - sw : far; *x1 = east ? far : far + sw;
    *y0 = g->plinth + g->storeyH + 0.1; *y1 = v->top - TT_CAP_H - 0.3;
    (void)u;
    return *y1 - *y0 > 1.5;
}
/* the canopy's span along x (from the buttress's side, the panel's), its foot (unlifted), its front (TT_CAN_D out, but kept
 * behind the buttress's raked front) */
static int tt_canopy(const HGraph *g, const HVol *v, int u, double *x0, double *x1, double *y0, double *zf) {
    HTdButt b[2];
    const HVol *m = &g->vol[home_main(g)];
    const int east = 0.5f * (v->x0 + v->x1) > 0.5f * (m->x0 + m->x1);
    *y0 = g->plinth + TT_REV_H + 0.05;
    if (home_td_butts(g, u, b) != 1) return 0;
    *zf = fmax(v->z0 - TT_CAN_D, home_butt_front(&b[0], (float)(*y0 + TT_CAN_T)) + 0.05);
    if (east) { *x0 = b[0].x1 - 0.02; *x1 = v->x1 - 0.25; }
    else { *x0 = v->x0 + 0.25; *x1 = b[0].x0 + 0.02; }
    return 1;
}

void hs_td_tower(Ctx *C, const HVol *v, int vi, int u) {
    const HGraph *g = C->g;
    const uint8_t pc = home_td_precast(g, u);
    const double y0 = v->y0 - 0.02, cap0 = v->top - TT_CAP_H;
    /* (unlifted: add_volume lifts them) */
    Solid *s = hs_box(C, u, vi, v->x0, y0, v->z0, v->x1, cap0 + 0.01, v->z1, HF_WALL, HF_FLAT, NOFACE);
    s->kind = SK_BODY; s->wallFin = HW_CONCRETE; s->wallCol = pc;
    C->body[vi][u] = (int)(s - C->s);
    Solid *c = hs_box(C, u, vi, v->x0 - TT_CAP_OUT, cap0, v->z0 - TT_CAP_OUT, v->x1 + TT_CAP_OUT, v->top, v->z1 + TT_CAP_OUT, HF_WALL, HF_COPING, HF_WALL);
    c->kind = SK_SLAB; c->wallFin = HW_CONCRETE; c->wallCol = (uint8_t)(pc & 7u);
    for (int i = 0; i < c->np; ++i) c->noWin[i] = 1;
    /* the canopy over the door, carried over the buttress */
    double cx0, cx1, cy0, cz0;
    if (tt_canopy(g, v, u, &cx0, &cx1, &cy0, &cz0)) {
        Solid *k = hs_box(C, u, vi, cx0, cy0, cz0, cx1, cy0 + TT_CAN_T, v->z0 + 0.02, HF_WALL, HF_COPING, HF_WALL);
        k->kind = SK_SLAB; k->wallFin = HW_CONCRETE; k->wallCol = (uint8_t)(pc & 7u);
        for (int i = 0; i < k->np; ++i) k->noWin[i] = 1;
    }
}

/* a slit TT_SLIT_W wide on the wall facing (mx, mz) through (cx, cz), y0..y1 */
static void tt_slit(Ctx *C, int host, int u, double mx, double mz, double cx, double cz, double y0, double y1) {
    const double m[2] = { mx, mz }, e[2] = { -mz, mx };
    hs_opening(C, host, u, m, e, cx - e[0] * 0.5 * TT_SLIT_W, cz - e[1] * 0.5 * TT_SLIT_W, TT_SLIT_W, y0, y1, 0.14, HF_GLASS,
               hs_opening_aux(TT_SLIT_W, y1 - y0, HG_PLAIN));
}

/* a carve into the tower: its walls the tower's precast (a carve's own take the unit's walls, the shingle) */
static void tt_host_fin(Ctx *C, int host, int s) {
    if (s < 0) return;
    C->s[s].wallFin = C->s[host].wallFin; C->s[s].wallCol = C->s[host].wallCol;
}

void hs_td_tower_windows(Ctx *C, int vi, int u, int host) {
    const HGraph *g = C->g;
    const HVol *v = &g->vol[vi], *m = &g->vol[home_main(g)];
    if (host < 0 || C->lod == HSH_FAR) return;
    const double P = g->plinth, sh = g->storeyH;
    const int east = 0.5f * (v->x0 + v->x1) > 0.5f * (m->x0 + m->x1);
    const HDoor *d = g->unit[u].door >= 0 ? &g->door[g->unit[u].door] : NULL;
    /* the door's reveal (the door add_front's, at its back) */
    if (d && d->vol == vi) {
        const double rw = d->width + 0.5;
        tt_host_fin(C, host, hs_carve(C, host, u, d->x - 0.5 * rw, v->z0 - 0.05, d->x + 0.5 * rw, d->z, P, P + TT_REV_H, HST_CONCRETE));
    }
    /* the strip: its recess, the stairwell's glass at its back */
    double sx0, sx1, sy0, sy1;
    if (tt_strip(g, v, u, &sx0, &sx1, &sy0, &sy1)) {
        tt_host_fin(C, host, hs_carve(C, host, u, sx0, v->z0 - 0.05, sx1, v->z0 + TD6_STRIP_IN, sy0, sy1, HST_CONCRETE));
        const double mm[2] = { 0.0, -1.0 }, e[2] = { 1.0, 0.0 };
        hs_opening(C, host, u, mm, e, sx0 + 0.05, v->z0 + TD6_STRIP_IN, sx1 - sx0 - 0.1, sy0 + 0.05, sy1 - 0.05, 0.05, HF_GLASS,
                   hs_opening_aux(sx1 - sx0 - 0.1, sy1 - sy0 - 0.1, HG_PLAIN));
        /* the slits up the front beside it, a storey each from the second */
        const double fx = east ? sx0 - 0.45 : sx1 + 0.45;
        for (int k = 1; k < m->storeys; ++k) {
            const double a = P + k * sh + 0.8;
            if (a + TT_SLIT_H < sy1) tt_slit(C, host, u, 0.0, -1.0, fx, v->z0, a, a + TT_SLIT_H);
        }
    }
    /* up the free side, a storey each, near its front */
    const double sxf = east ? v->x1 : v->x0, zc = v->z0 + 0.7;
    for (int k = 0; k < m->storeys; ++k) {
        const double a = P + k * sh + 0.8;
        tt_slit(C, host, u, east ? 1.0 : -1.0, 0.0, sxf, zc, a, a + TT_SLIT_H);
    }
    /* the door out onto the deck from its head, in its back */
    {
        const double mm[2] = { 0.0, 1.0 }, e[2] = { -1.0, 0.0 }, dw = 0.9, y = m->eaves, cx = 0.5 * (v->x0 + v->x1);
        if (v->top - TT_CAP_H - y > 2.2) {
            hs_opening(C, host, u, mm, e, cx + 0.5 * dw, v->z1, dw, y, y + 2.05, 0.12, HF_DOOR, hs_opening_aux(dw, 2.05, 1));
            C->st.doors++;
        }
    }
}
