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
