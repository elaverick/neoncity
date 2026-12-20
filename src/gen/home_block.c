#include "home_internal.h"
#include "home_shell.h"
#include "house_surf.h"
#include <math.h>
#include <string.h>

/* ===========================================================================
 * Blocks of flats (residential roadmap HM8a, ~/.claude/plans/residential-buildings.md "HM8a")
 *
 * Section 13's apartment block (3-6 storeys) and block of flats (6-14) as home graphs, so the houses' layers reach them
 * (the shells' solids and faces, the windows at night, the walker, the proxies; HM8b opens the kits and the lived-in
 * layers). One blended style worldwide from the user's 29 picks (docs/reference/residential/blocks_*.jpg, the council
 * estate sheet's panels 3 and 4): every choice by the block's seed and its scheme's (an estate's or a street's blocks
 * share four in five of them), never by region. The units are the plots plots.c lays, a core section each: a stair core
 * in its middle (a lift beside it at 5 storeys), its flats either side. Section 13.5's block rules are checked on the
 * volumes' own outlines, repaired where they can be, and every reject and repair is logged with its tag; the levels are
 * the houses' (0 full, 1 without the optional parts, 2 plain, 3 the simplest).
 * ========================================================================= */

#define CORE_MAX_APT   24.0f   /* section 13.5: escape distance, apartment blocks */
#define CORE_MAX_FLATS 30.0f   /* ...flats (and brutalist blocks) */

const char *home_block_access_name(int a) {
    static const char *const N[BLKA_COUNT] = { "walk-up", "stair tower", "landings", "diagonal", "galleries", "decks" };
    return a >= 0 && a < BLKA_COUNT ? N[a] : "?";
}
const char *home_block_ground_name(int x) {
    static const char *const N[BLKG_COUNT] = { "flats", "shops", "void deck" };
    return x >= 0 && x < BLKG_COUNT ? N[x] : "?";
}
const char *home_block_finish_name(int f) {
    static const char *const N[BLKF_COUNT] = { "panels", "render", "brick", "pebble-dash" };
    return f >= 0 && f < BLKF_COUNT ? N[f] : "?";
}
const char *home_block_form_name(int f) {
    static const char *const N[BRF_COUNT] = { "deck slab", "pilotis", "terraced", "point", "horseshoe", "ring", "service" };
    return f >= 0 && f < BRF_COUNT ? N[f] : "?";
}
const char *home_block_plan_name(int p) {
    static const char *const N[BLKP_COUNT] = { "rectangle", "L", "U" };
    return p >= 0 && p < BLKP_COUNT ? N[p] : "?";
}

const char *home_block_balc_name(int k) {
    static const char *const N[BLKB_COUNT] = { "none", "inset", "front", "strip", "round", "loggia" };
    return k >= 0 && k < BLKB_COUNT ? N[k] : "?";
}

static float bh(uint32_t s, uint32_t k) { return hash_float(hash_combine(s, k)); }
static int pickw(float r, const float *w, int n);

/* ---------------------------------------------------------------------------
 * What plots.c asks before it lays a block
 * ------------------------------------------------------------------------- */

/* HM9a1: a brutalist line's form (section 13.6 and the user's picks: deck slabs 0.35, slabs on pilotis 0.25, terraced sections
 * 0.15, point blocks 0.14: a point is one section where a slab is two or three, so a line takes more of them; at 0.25 they
 * were 38% of the city's rows, and the user wanted about a quarter at HM9a1's board), whether it stands on the plinth (one in three; never pilotis, whose piers stand on the ground) and
 * its storeys: deck slabs and pilotis 8-20, terraced 7-9, points 10-20, the denser the estate the taller (the old slabs' 36-120
 * m by density); cap the suburbs' */
int home_block_brut_line(uint32_t h, int cap, float density, int *form, int *podium) {
    static const float fw[BRF_HORSESHOE] = { 0.35f, 0.25f, 0.15f, 0.14f };   /* (HM9a2a: a horseshoe is plots.c's, never drawn) */
    const int f = pickw(bh(h, 0xB9F0u), fw, BRF_HORSESHOE);
    const float r = bh(h, 0xB9F1u), dn = fminf(1.0f, fmaxf(0.0f, density));
    const int lo = f == BRF_TERRACE ? 7 : f == BRF_POINT ? 10 : 8, hi = f == BRF_TERRACE ? 9 : BLK_BRUT_STOREYS;
    int n = lo + (int)floorf((float)(hi - lo + 1) * r * (0.45f + 0.55f * dn));
    if (n > hi) n = hi;
    if (cap > 0 && n > cap) n = cap;
    *form = f;
    *podium = f != BRF_PILOTIS && bh(h, 0xB9F2u) < 0.33f;
    return n;
}

int home_block_storeys(int arch, uint32_t h, int cap) {
    const float r = bh(h, 0xB57Eu);
    int n;
    if (arch == HOME_BRUTALIST) { int f, pd; return home_block_brut_line(h, cap, 0.5f, &f, &pd); }
    if (arch == HOME_APARTMENT) n = r < 0.30f ? 3 : r < 0.65f ? 4 : r < 0.85f ? 5 : 6;
    else n = 6 + (int)(9.0f * powf(r, 0.85f));   /* 6-14, the middle commonest */
    if (n > 14) n = 14;
    if (cap > 0 && n > cap) n = cap;
    return n;
}

/* A section's bays: a core (a stair; a stair and a lift at 5 storeys) and two or three bays of flats either side
 * (an apartment block's), three or four (flats'); the section at most the cores' spacing. */
static int section_bays(int arch, int form, int storeys, uint32_t h, float bay) {
    const int core = storeys >= 5 ? 2 : 1;
    const int side = arch == HOME_BRUTALIST && form == BRF_HORSESHOE ? 2   /* (HM9a2a: a facet's two bays either side) */
                   : arch == HOME_APARTMENT || (arch == HOME_BRUTALIST && form == BRF_POINT) ? 2 + (bh(h, 0x5EC1u) < 0.5f) : 3 + (bh(h, 0x5EC1u) < 0.5f);
    int nb = core + 2 * side;
    const float most = arch == HOME_APARTMENT ? CORE_MAX_APT : CORE_MAX_FLATS;
    while (nb > core + 4 && (float)nb * bay > most + 1e-3f) nb -= 2;
    return nb;
}

float home_block_bay(uint32_t h) { return 2.8f + 0.5f * bh(h, 0xBA70u); }

/* HM9b1: a service tower's make (the plan's "HM9b1"): its end, a gap of 3.6-5.0 m, 6.5-8.0 m along x and 7.0-8.5 across, the
 * crown 2.4-3.2 m out of its outer face; the room past the main (and 0.3 m to the plot's end) */
static int g_svcForce = -1;   /* HM9b2 */
void home_block_svc_force(int genex) { g_svcForce = genex; }
void home_block_svc(uint32_t h, HSvc *s) {
    s->end = bh(h, 0x5F00u) < 0.5f;
    s->gap = 3.6f + 1.4f * bh(h, 0x5F01u);
    s->w = 6.5f + 1.5f * bh(h, 0x5F02u);
    s->d = 7.0f + 1.5f * bh(h, 0x5F03u);
    s->out = 2.4f + 0.8f * bh(h, 0x5F04u);
    /* HM9b2 (the user's: half each by seed): Genex's round shaft w across (square in plan), its drum out round it but never
     * within 1 m of the end wall */
    s->genex = g_svcForce >= 0 ? g_svcForce : bh(h, 0x5F05u) < 0.5f;
    if (s->genex) { s->d = s->w; s->out = fminf(s->out, s->gap - 1.0f); }
    s->room = s->gap + s->w + s->out + 0.3f;
}

uint32_t home_block_corridors(const HBlock *b) {
    uint32_t m = 0;
    if (b->brut && b->form == BRF_SERVICE)
        for (int k = 2; k < b->storeys; k += 3) m |= 1u << k;
    return m;
}

int home_block_sections(int arch, int form, int storeys, uint32_t h, double len, float bay, float *w, int max) {
    /* HM9b1: a service slab's tower takes its room past the main at its end, its end section's plot the longer by it */
    HSvc sv = { 0 };
    if (arch == HOME_BRUTALIST && form == BRF_SERVICE) { home_block_svc(h, &sv); len -= sv.room; }
    int nb = section_bays(arch, form, storeys, h, bay);
    /* how many sections the block wants: an apartment block 2-5, flats 1-4 (one: a point block); HM9a1: a brutalist point one,
     * a deck slab 2-3 within section 13.6's 60 m, pilotis and terraced 2-4 */
    const float r = bh(h, 0x5EC2u);
    int want = arch == HOME_APARTMENT ? (r < 0.25f ? 2 : r < 0.65f ? 3 : r < 0.9f ? 4 : 5)
                                      : (r < 0.15f ? 1 : r < 0.45f ? 2 : r < 0.85f ? 3 : 4);
    if (arch == HOME_BRUTALIST) want = form == BRF_POINT || form == BRF_HORSESHOE ? 1 : form == BRF_DECK || form == BRF_SERVICE ? (r < 0.5f ? 2 : 3) : (r < 0.3f ? 2 : r < 0.75f ? 3 : 4);
    /* the fewest bays a section keeps: the core and two of flats either side */
    const int core = storeys >= 5 ? 2 : 1, least = core + 4;
    for (;;) {
        const double W = (double)nb * bay;
        int n = (int)floor((len + 1e-6) / W);
        if (n > want) n = want;
        if (arch == HOME_BRUTALIST && (form == BRF_DECK || form == BRF_SERVICE)) while (n > 1 && (double)n * W > BLK_DECK_RUN + 1e-3) n--;
        if (n > max) n = max;
        if (arch == HOME_BRUTALIST && form == BRF_SERVICE && n < 2) n = 0;   /* (HM9b1: a slab of two sections at least) */
        if (n >= 1) {
            for (int k = 0; k < n; ++k) w[k] = (float)W;
            /* (HM9a1: a point's shaft stands in a bay of its own at the end, where the plot has it) */
            if (arch == HOME_BRUTALIST && form == BRF_POINT && len >= W + bay - 1e-3) w[0] += bay;
            if (sv.room > 0.0f) w[sv.end ? n - 1 : 0] += sv.room;   /* (HM9b1) */
            return n;
        }
        if (nb - 2 < least) return 0;
        nb -= 2;
    }
}

float home_block_depth_want(int arch, int form, int podium, int storeys, float bay, uint32_t h, float *front) {
    *front = 4.0f + 3.0f * bh(h, 0xF0E1u);
    float body = arch == HOME_APARTMENT ? 10.0f + 3.0f * bh(h, 0xDE91u) : 12.0f + 2.0f * bh(h, 0xDE91u);
    float back = BLK_BACK_MIN + 2.0f * bh(h, 0xBAC4u);
    if (arch == HOME_BRUTALIST) {
        /* HM9a1: a deck slab 11-13.5 m, pilotis 13.5-15, terraced and points 14-15; the plinth's reach before and behind */
        body = form == BRF_DECK ? 11.0f + 2.5f * bh(h, 0xDE91u) : form == BRF_PILOTIS || form == BRF_SERVICE ? 13.5f + 1.5f * bh(h, 0xDE91u) : 14.0f + bh(h, 0xDE91u);
        if (podium) { *front += 3.5f; back += 3.0f; }
        /* HM9a2a: a horseshoe's facet 10-11.5 m deep, its forecourt the court's (its gallery and a metre and a half) */
        if (form == BRF_HORSESHOE) { body = 10.0f + 1.5f * bh(h, 0xDE91u); *front = 3.4f + 0.6f * bh(h, 0xF0E1u); }
    }
    /* (at least the bays across section 13.5 asks of its storeys, so the block's own depth always has room) */
    body = fminf(BLK_DEPTH_MAX, fmaxf(body, (float)(storeys >= 5 ? 4 : 3) * bay));
    return *front + body + back;
}

/* HM9a2a: A27's horseshoe (the plan's "The horseshoe"): n facets of one section each (a two-bay core, two bays of flats either
 * side) round a centre, turning theta each, wrapping 250-280 degrees, the mouth toward beta. Facet k's frame: x along its run
 * counter-clockwise, z out from the centre (its front, the gallery, on the court; its back the long face, mitred on its back
 * corners: its neighbours' long faces meet them there, on the bisector through the centre). The most theta that keeps every
 * core and a bay of flats whole on the court's face sets n (7 most often). The rules: the court at least 14 m across, the mouth
 * 12, the outer corners' backs within rmax. 0 if none fits. */
int home_block_horseshoe(uint32_t h, int cap, double cx, double cz, double beta, double rmax, HomePlot *P, int max) {
    if (cap > 0 && cap < 12) return 0;
    const float bay = home_block_bay(hash_combine(h, 6u));
    const int nb = 6;
    const double Lb = nb * (double)bay;
    const float body = fminf(BLK_DEPTH_MAX, fmaxf(10.0f + 1.5f * bh(h, 0xDE91u), 4.0f * bay));
    const float front = 3.4f + 0.6f * bh(h, 0xF0E1u), back = BLK_BACK_MIN + 1.0f * bh(h, 0xBAC4u);
    const double galMost = 1.9;   /* (choose_brut's widest gallery) */
    const double arc = (250.0 + 30.0 * bh(h, 0xA4C0u)) * (3.14159265358979 / 180.0);
    int storeys = 12 + (int)floorf(9.0f * bh(h, 0x5701u));
    if (storeys > 20) storeys = 20;
    for (int n = 6; n <= 8; ++n) {
        if (n > max) return 0;
        const double th = arc / n, t = tan(0.5 * th);
        if (t > 0.5774) continue;
        /* every core whole at the gallery's edge (0.3 m clear), the court's face a core and a bay long */
        if (t * (body + galMost) > 2.0 * bay - 0.3 - 1e-3 || Lb - 2.0 * t * body < 3.0 * bay + 1e-3) continue;
        const double A = 0.5 * Lb / t, rc = A - body - galMost;
        if (2.0 * rc < 14.0) continue;
        const double rOut = sqrt(A * A + 0.25 * Lb * Lb) + back;
        if (rOut > rmax) return 0;
        const double mouth = 2.0 * 3.14159265358979 - arc, a0 = beta + 0.5 * mouth;
        /* the mouth: between the free ends' court corners */
        const double e0x = (A - body) * cos(a0 + 0.5 * th) + 0.5 * Lb * sin(a0 + 0.5 * th), e0z = (A - body) * sin(a0 + 0.5 * th) - 0.5 * Lb * cos(a0 + 0.5 * th);
        const double ak = a0 + (n - 0.5) * th;
        const double e1x = (A - body) * cos(ak) - 0.5 * Lb * sin(ak), e1z = (A - body) * sin(ak) + 0.5 * Lb * cos(ak);
        if (hypot(e1x - e0x, e1z - e0z) < 12.0) return 0;
        for (int k = 0; k < n; ++k) {
            HomePlot *p = &P[k];
            memset(p, 0, sizeof(*p));
            const double a = a0 + (k + 0.5) * th, nx = cos(a), nz = sin(a), tx = -nz, tz = nx;
            p->nx = (float)nx; p->nz = (float)nz; p->tx = (float)tx; p->tz = (float)tz;
            p->ox = cx + nx * (A - body - front) - tx * 0.5 * Lb;
            p->oz = cz + nz * (A - body - front) - tz * 0.5 * Lb;
            p->u0 = 0.0f; p->u1 = (float)Lb;
            p->front = front; p->body = body; p->depth = front + body + back;
            p->seed = hash_combine(h, 0xFAC0u + (uint32_t)k);
            p->arch = HOME_BRUTALIST; p->unit = 0; p->units = 1;
            p->storeys = (uint8_t)storeys; p->bays = (uint8_t)nb;
            p->form = BRF_HORSESHOE; p->podium = 0;
            p->facet = (uint8_t)(k + 1); p->nfacet = (uint8_t)n; p->mitBack = 1;
            p->mit[0] = k > 0 ? (float)t : 0.0f;
            p->mit[1] = k < n - 1 ? (float)t : 0.0f;
            p->chain = h;
            p->ccx = cx; p->ccz = cz;
            p->cr0 = (float)fmax(0.0, rc - 1.0); p->cr1 = (float)rOut;
            p->ca0 = (float)a0; p->cspan = (float)arc;
            p->back = HPB_OPEN;
        }
        return n;
    }
    return 0;
}

/* HM9a2b: A13's ring (the plan's "HM9a2b"): four sides round a rectangular court, side k's outer face toward beta + k quarter
 * turns. Side k's frame: x along it anticlockwise, z out from the court (its front, the decks, on the court; its back the outer
 * face); its main runs 0..L_k, the knuckle tower past it (L_k .. L_k + K, from the court's corner at the decks' edge to knOut
 * proud of both outer faces), its ends butted. The long sides (0 the first, on beta's side, and 2) two sections with a gate
 * between, the short one or two; sections of six or eight bays. The rules: the court (between the decks' edges) at least
 * RING_COURT_MIN across both ways and 0.8 of the height. 0 if none fits. */
#define RING_COURT_MIN 24.0
float home_block_ring_galw(uint32_t chain) { return 2.4f + 0.6f * bh(chain, 0x6A1u); }
int home_block_ring(uint32_t h, int cap, double cx, double cz, double beta, HomePlot *P, int max, int ns[4]) {
    if (cap > 0 && cap < 8) return 0;
    const float bay = home_block_bay(hash_combine(h, 6u));
    const int nb = bh(h, 0x41B0u) < 0.6f ? 8 : 6;
    const double W = nb * (double)bay;
    int storeys = 8 + (int)floorf(6.0f * bh(h, 0x5701u));
    if (storeys > 13) storeys = 13;
    if (cap > 0 && storeys > cap) storeys = cap;
    const float body = fminf(BLK_DEPTH_MAX, fmaxf(11.0f + 2.0f * bh(h, 0xDE91u), 4.0f * bay));
    const float galW = home_block_ring_galw(h);
    const float front = galW + 1.5f, out = 1.2f + 0.8f * bh(h, 0x0C70u);
    const float back = out + BLK_BACK_MIN + 1.0f * bh(h, 0xBAC4u);
    const double K = galW + body + out;
    const double court = fmax(RING_COURT_MIN, 0.8 * 2.95 * storeys);
    int n1 = 2, n2 = bh(h, 0x41B1u) < 0.35f ? 1 : 2;
    if (n2 * W < court - 1e-3) n2 = 2;
    if (n1 * W < court - 1e-3 || n2 * W < court - 1e-3 || n1 * W > BLK_DECK_RUN + 1e-3) return 0;
    if (2 * (n1 + n2) > max) return 0;
    const double half[2] = { 0.5 * n1 * W, 0.5 * n2 * W };   /* (the long sides' half-run, the short's) */
    const double zc = front - galW;
    int np = 0;
    for (int k = 0; k < 4; ++k) {
        const double a = beta + k * 1.5707963267948966, nx = cos(a), nz = sin(a), tx = -nz, tz = nx;
        const double hk = half[k & 1], dk = half[(k & 1) ^ 1];
        const int n = k & 1 ? n2 : n1;
        ns[k] = n;
        const double ox = cx + nx * (dk - zc) - tx * hk, oz = cz + nz * (dk - zc) - tz * hk;
        for (int s = 0; s < n; ++s) {
            HomePlot *p = &P[np++];
            memset(p, 0, sizeof(*p));
            p->nx = (float)nx; p->nz = (float)nz; p->tx = (float)tx; p->tz = (float)tz;
            p->ox = ox; p->oz = oz;
            p->u0 = (float)(s * W); p->u1 = (float)((s + 1) * W + (s == n - 1 ? K : 0.0));
            p->front = front; p->body = body; p->depth = front + body + back;
            p->seed = hash_combine(h, 0xFAC0u + (uint32_t)(k * 8 + s));
            p->arch = HOME_BRUTALIST; p->unit = (uint8_t)s; p->units = (uint8_t)n;
            p->storeys = (uint8_t)storeys; p->bays = (uint8_t)nb;
            p->form = BRF_RING; p->podium = 0;
            p->facet = (uint8_t)(k + 1); p->nfacet = 4; p->mitBack = 0;
            p->butt = 3u;
            p->gate = (uint8_t)(!(k & 1) && n >= 2);
            p->knuckle = s == n - 1 ? (float)K : 0.0f;
            p->knOut = out;
            p->chain = h;
            p->ccx = cx; p->ccz = cz;
            p->cr0 = 0.0f; p->cr1 = (float)(fmax(half[0], half[1]) + K);
            p->ca0 = 0.0f; p->cspan = 6.2831853f;
            p->back = HPB_OPEN;
        }
    }
    return np;
}

/* ---------------------------------------------------------------------------
 * Heights
 * ------------------------------------------------------------------------- */

float home_block_storey_h(const HGraph *g, int k) { return k == 0 ? g->bk.groundH : g->storeyH; }
float home_block_floor(const HGraph *g, int k) {
    if (k <= 0) return g->plinth;
    return g->plinth + g->bk.groundH + (float)(k - 1) * g->storeyH;
}
float home_block_core_w(const HBlock *b) { return (float)b->coreBays * b->bay; }

uint32_t home_block_decks(const HBlock *b) {
    uint32_t m = 0;
    if (b->access == BLKA_GALLERY)
        for (int k = 1; k < b->storeys; ++k) m |= 1u << k;
    else if (b->access == BLKA_DECK)
        for (int k = 2; k < b->storeys; k += b->brut ? 2 : 3) m |= 1u << k;   /* every third storey from the second floor (HM9a1:
                                                                                every second on a brutalist block, section 13.6) */
    return m;
}

/* ---------------------------------------------------------------------------
 * The builder
 * ------------------------------------------------------------------------- */

typedef struct BCtx {
    HGraph         *g;
    BLog           *log;
    const HomePlot *P;
    int             level;
    uint32_t        own, scheme;
} BCtx;

/* HM9a3: the harness's forced extras (home.h BLX_*) */
static int g_force_extras = 0;
void home_block_force_extras(int mask) { g_force_extras = mask > 0 ? mask : 0; }
int  home_block_forced_extras(void) { return g_force_extras; }

/* A choice's random number: the scheme's four times in five (an estate's blocks built at once), else the block's own */
static float pickr(const BCtx *c, uint32_t k) {
    const uint32_t from = bh(c->own, k ^ 0x5C4Eu) < 0.8f ? c->scheme : c->own;
    return bh(from, k);
}
static int pickw(float r, const float *w, int n) {
    float s = 0.0f;
    for (int i = 0; i < n; ++i) s += w[i];
    r *= s;
    for (int i = 0; i < n; ++i) { if (r < w[i]) return i; r -= w[i]; }
    return n - 1;
}

static int add_vol(HGraph *g, int role, int kind, int unit, float x0, float z0, float x1, float z1, int storeys) {
    if (g->nvol >= HG_MAX_VOL) return -1;
    HVol *v = &g->vol[g->nvol];
    memset(v, 0, sizeof(*v));
    v->role = (uint8_t)role; v->kind = (uint8_t)kind; v->unit = (uint8_t)unit; v->parent = role == HV_ROW ? -1 : 0;
    v->x0 = x0; v->z0 = z0; v->x1 = x1; v->z1 = z1;
    v->storeys = (uint8_t)storeys; v->roof = HR_FLAT; v->parapet = 2;
    v->ridgeX = (x1 - x0) >= (z1 - z0);
    return g->nvol++;
}
static int add_site(HGraph *g, int kind, int unit, float x0, float z0, float x1, float z1) {
    if (g->nsite >= HG_MAX_SITE || x1 - x0 < 0.05f || z1 - z0 < 0.05f) return -1;
    HSite *s = &g->site[g->nsite];
    memset(s, 0, sizeof(*s));
    s->kind = (uint8_t)kind; s->unit = (int8_t)unit; s->door = -1;
    s->x0 = x0; s->z0 = z0; s->x1 = x1; s->z1 = z1;
    return g->nsite++;
}

static void init_graph(BCtx *c, const HomePlot *row, int n, float affluence) {
    HGraph *g = c->g;
    memset(g, 0, sizeof(*g));
    g->seed = row[0].seed;
    g->arch = row[0].arch; g->style = row[0].style; g->region = row[0].region;
    g->affluence = affluence;
    g->u0 = row[0].u0;
    g->ox = row[0].ox; g->oz = row[0].oz; g->tx = row[0].tx; g->tz = row[0].tz; g->nx = row[0].nx; g->nz = row[0].nz;
    g->road = row[0].road;
    g->back = HPB_OPEN;
    g->nunit = n > HG_MAX_UNITS ? HG_MAX_UNITS : n;
    for (int k = 0; k < g->nunit; ++k) {
        HUnit *u = &g->unit[k];
        u->x0 = row[k].u0 - g->u0; u->x1 = row[k].u1 - g->u0;
        u->depth = row[0].depth; u->front = row[0].front;
        u->seed = row[k].seed; u->door = -1; u->back = HPB_OPEN;
    }
}

/* B4's zigzag: a flight a storey at BLK_STAIR_PITCH between landings at its ends (the tallest storey's) */
static float zig_len(const HGraph *g, const HBlock *b) {
    return fmaxf(g->storeyH, b->groundH) / BLK_STAIR_PITCH + 2.0f * BLK_LANDING;
}
void home_block_zigzag(const HGraph *g, int u, float *x0, float *x1) {
    const HBlock *b = &g->bk;
    const float L = zig_len(g, b), d = 0.5f * home_block_core_w(b) + 0.2f;   /* (past the core: its stair's windows clear) */
    if (b->escEnd) { *x0 = b->cx[u] + d + 0.4f; *x1 = *x0 + L; }
    else           { *x1 = b->cx[u] - d - 0.4f; *x0 = *x1 - L; }
}

/* HM9a1: a brutalist block's choices over HM8's (the plan's "HM9a1"): its form (its line's, plots.c's: level 1 turns a terraced
 * section into a deck slab, level 2 a slab on pilotis too), lifts and scissor stairs, the access, ground, finish, balconies and
 * hoods the form asks, the plinth (level 0), stepped wings (level 0), the crown (levels 0-1) */
static void choose_brut(BCtx *c) {
    HGraph *g = c->g;
    HBlock *b = &g->bk;
    const HomePlot *P = c->P;
    const int L = c->level, n = g->nunit;
    b->brut = 1;
    b->form = P[0].form < BRF_COUNT ? P[0].form : BRF_DECK;
    if (b->form == BRF_POINT && n > 1) b->form = BRF_DECK;
    if (L >= 1 && b->form == BRF_TERRACE) b->form = BRF_DECK;
    if (L >= 2 && b->form == BRF_PILOTIS) b->form = BRF_DECK;
    b->lift = 1; b->coreBays = 2;
    b->plan = BLKP_RECT; b->plant = 0; b->escBays = 0;
    b->crown = L < 2;
    b->crownOut = 0.6f + 0.6f * pickr(c, 70u);
    b->podium = L == 0 && P[0].podium && b->form != BRF_PILOTIS;
    b->podShops = !P[0].court;
    b->entrance = BLKE_CANOPY;
    /* raw concrete (panels in the frame's colour) on three in four; brick between the concrete's bands and piers on the rest
     * of the deck slabs and terraced sections (A32); the colours HM9a3's */
    const int brick = (b->form == BRF_DECK || b->form == BRF_TERRACE) && pickr(c, 71u) < 0.25f;
    b->finish = brick ? BLKF_BRICK : BLKF_PANEL;
    b->fin = brick ? HW_BRICK : HW_CONCRETE;
    b->col = brick ? (uint8_t)(pickr(c, 72u) < 0.5f ? 4 : 1) : (uint8_t)(b->frameCol | HWC_CAST);   /* (HM9a3: F12's cast) */
    /* HM9a3: F1's enamelled spandrels on one scheme in six (the user's), vermilion or orange; F3's planted deck fronts on one in
     * three: each the scheme's own draw, so an estate matches (levels 2-3 none) */
    {
        const int fx = home_block_forced_extras();
        b->spandrel = L < 2 && ((fx & BLX_SPANDREL) || bh(c->scheme, 0xF1A0u) < 1.0f / 6.0f) ? (uint8_t)(1 + (bh(c->scheme, 0xF1A1u) < 0.5f)) : 0;
        b->planted = L < 2 && ((fx & BLX_PLANTED) || bh(c->scheme, 0xF3A0u) < 1.0f / 3.0f);
    }
    b->colour = BLKC_NONE;
    b->hoods = BLKH_NONE;
    b->ground = BLKG_FLATS;
    b->groundH = g->storeyH;
    b->balc = BLKB_NONE; b->balcFace = 0;
    const float rd = pickr(c, 73u);
    switch (b->form) {
    case BRF_DECK:      /* A3, B4: decks along the front, every second storey; loggias behind on some */
    case BRF_TERRACE:   /* E1, E2: decks along the front, the back set in a storey at a time */
        b->access = BLKA_DECK;
        b->depth = b->form == BRF_DECK ? 11.0f + 2.5f * pickr(c, 26u) : 14.0f + pickr(c, 26u);
        b->galW = 2.4f + 0.6f * pickr(c, 20u);
        b->towerW = 4.2f + 0.8f * pickr(c, 22u);
        b->towerD = b->galW + 1.2f + 0.8f * pickr(c, 23u);
        if (b->form == BRF_DECK && L < 2 && pickr(c, 74u) < 0.6f) {
            b->balc = BLKB_LOGGIA; b->balcFace = 2; b->balcAt = BLKBA_ALL; b->balcSpan = 1;
            b->balcD = 1.4f + 0.6f * rd; b->balcRail = HBL_NONE;
        }
        if (b->form == BRF_DECK && pickr(c, 75u) < 0.5f) b->hoods = BLKH_HOODS;
        break;
    case BRF_PILOTIS: { /* A8, A37, C5: the ground open on round piers, deep loggias both faces under sunshades */
        b->access = BLKA_WALKUP;
        b->depth = 13.5f + 1.5f * pickr(c, 26u);
        b->ground = BLKG_VOID;
        b->groundH = g->storeyH + 1.2f + 1.2f * pickr(c, 76u);
        b->balc = BLKB_LOGGIA; b->balcFace = 3; b->balcAt = BLKBA_ALL; b->balcSpan = 1;
        b->balcD = 1.8f + 0.4f * rd; b->balcRail = HBL_NONE;
        b->hoods = BLKH_SUNSHADE;
        b->pierW = 0.8f + 0.3f * pickr(c, 77u);
        const int per = (int)floorf(BLK_PIER_SPAN / b->bay + 1e-3f);
        b->pierPitch = (float)(per < 1 ? 1 : per) * b->bay;
        b->cant = 2.0f + 2.5f * pickr(c, 78u);
        break;
    }
    case BRF_HORSESHOE: /* HM9a2a, A27: a facet of the horseshoe: galleries every storey on its court side (its front), the flats
                           out (loggias or strips under sunshades), its depth the chain's; alternate facets' overruns service towers */
        b->access = BLKA_GALLERY;
        b->depth = P[0].body > 1.0f ? P[0].body : 11.0f;
        b->galW = 1.6f + 0.3f * pickr(c, 20u);
        if (pickr(c, 91u) < 0.6f) { b->balc = BLKB_LOGGIA; b->balcD = 1.3f + 0.4f * rd; b->balcRail = HBL_NONE; }
        else { b->balc = BLKB_STRIP; b->balcD = 0.9f + 0.4f * rd; b->balcRail = HBL_STEEL; }
        b->balcFace = 2; b->balcAt = BLKBA_ALL; b->balcSpan = 1;
        b->hoods = BLKH_SUNSHADE;
        b->crown = 0;
        /* (A27's service towers on alternate facets; levels 1-2 drop them and the balconies, the plan's) */
        b->tower = L == 0 && P[0].facet % 2u == 0u;
        if (L >= 1) { b->balc = BLKB_NONE; b->balcFace = 0; }
        break;
    case BRF_RING:      /* HM9a2b, A13: a side of the ring: decks every second storey on its court side (its front), ending on the
                           knuckle towers; the flats out, deep loggias under sunshades; its depth and decks' width the chain's */
        b->access = BLKA_DECK;
        b->depth = P[0].body > 1.0f ? P[0].body : 12.0f;
        b->galW = home_block_ring_galw(P[0].chain);
        b->balc = BLKB_LOGGIA; b->balcFace = 2; b->balcAt = BLKBA_ALL; b->balcSpan = 1;
        b->balcD = 1.4f + 0.6f * rd; b->balcRail = HBL_NONE;
        b->hoods = BLKH_SUNSHADE;
        b->crown = 0;
        if (L >= 1) { b->balc = BLKB_NONE; b->balcFace = 0; }
        break;
    case BRF_SERVICE: { /* HM9b1, A1/D1/D2 (Trellick): internal corridors every third storey (the cores every block's), loggias on
                           both faces (the front's at the flats' storeys), raw; its tower past an end, the room its end plot carries */
        b->access = BLKA_WALKUP;
        b->depth = P[0].body > 1.0f ? P[0].body : 13.5f + 1.5f * pickr(c, 26u);
        b->balc = BLKB_LOGGIA; b->balcFace = 3; b->balcAt = BLKBA_ALL; b->balcSpan = 1;
        b->balcD = 1.4f + 0.4f * rd; b->balcRail = HBL_NONE;
        b->crown = 0;
        HSvc sv;
        home_block_svc(P[0].chain, &sv);
        const float room = P[sv.end ? n - 1 : 0].svc;
        if (room + 1e-3f >= sv.room) {
            b->svcEnd = (uint8_t)sv.end; b->svcK = room; b->svcGap = sv.gap; b->svcW = sv.w; b->svcD = sv.d; b->svcOut = sv.out;
            b->svcGenex = (uint8_t)sv.genex;   /* HM9b2 */
        } else home_repair(g, c->log, "svc", "the plot leaves %.1f m for the tower (%.1f): none", room, sv.room);
        if (L >= 1) { b->balc = BLKB_NONE; b->balcFace = 0; }
        break;
    }
    default:            /* BRF_POINT, S6 and A33: a lift and a scissor stair, balconies turning the corners, the shaft up an end */
        b->access = BLKA_WALKUP;
        b->depth = 14.0f + pickr(c, 26u);
        b->balc = BLKB_ROUND; b->balcFace = 3; b->balcAt = BLKBA_CORE; b->balcSpan = 1;
        b->balcD = 1.3f + 0.6f * rd; b->balcRail = HBL_STEEL;
        b->shaftEnd = (uint8_t)(pickr(c, 79u) < 0.5f);
        b->shaftW = 3.2f + 1.0f * pickr(c, 80u);
        b->shaftD = b->bay;   /* (the bay home_block_sections adds to the section for it) */
        if (P[0].bays < b->coreBays + 5) b->shaftD = 0.0f;   /* (a plot with no bay to spare: none) */
        break;
    }
    if (L >= 2) { b->balc = BLKB_NONE; b->balcFace = 0; b->hoods = BLKH_NONE; }
    /* the plinth: a podium storey 5.0-5.8 m, shops or lock-ups along its street face, out 2-3.5 m before the slab and 2-3 behind */
    if (b->podium) {
        b->ground = BLKG_SHOPS;
        b->groundH = 5.0f + 0.8f * pickr(c, 82u);
        /* (HM9a2a: its reach before the slab and past each end the line's, plots.c's, so the estate's aprons run round it) */
        b->podF = P[0].podF > 0.5f ? P[0].podF : 2.0f + 1.5f * pickr(c, 83u);
        b->podB = 2.0f + 1.0f * pickr(c, 84u);
        b->podE = P[0].podE;
        g->plinth = 0.15f;
    } else if (b->ground != BLKG_FLATS) g->plinth = 0.15f;
    /* (a terrace or pilotis turned deck slab at levels 1-2 past section 13.6's 60 m: its cores serve it, walk-up) */
    if (b->access == BLKA_DECK && g->unit[n - 1].x1 - g->unit[0].x0 - b->knK > BLK_DECK_RUN + 1e-3f) { b->access = BLKA_WALKUP; b->balc = BLKB_NONE; b->balcFace = 0; }
    const int linked = b->access == BLKA_DECK && n >= 2;
    b->scissor = !linked;
    /* the terraced section: set in from the third or fourth storey, leaving BLK_TERRACE_TOP at the top */
    if (b->form == BRF_TERRACE) {
        b->setFrom = (uint8_t)(pickr(c, 85u) < 0.5f ? 2 : 3);
        const int steps = b->storeys - b->setFrom;
        b->setback = 1.0f + 0.6f * pickr(c, 86u);
        if (steps > 0) b->setback = fminf(b->setback, (b->depth - BLK_TERRACE_TOP) / (float)steps);
    }
    /* stepped wings (A32, A37): a deck slab or pilotis of three sections or more, one in two: a ziggurat (tallest in the
     * middle) or a fall (from one end), each step 1-3 storeys, nothing under 5 */
    if (L == 0 && (b->form == BRF_DECK || b->form == BRF_PILOTIS) && n >= 3 && pickr(c, 87u) < 0.5f) {
        const int zig = pickr(c, 88u) < 0.6f, from = pickr(c, 89u) < 0.5f;
        const int step = 1 + (int)(pickr(c, 90u) * 3.0f) > BLK_STEP_MAX ? BLK_STEP_MAX : 1 + (int)(pickr(c, 90u) * 3.0f);
        for (int u = 0; u < n; ++u) {
            int d;
            if (zig) { const float mid = 0.5f * (float)(n - 1); d = (int)floorf(fabsf((float)u - mid) + 1e-3f); }
            else d = from ? n - 1 - u : u;
            int sN = (int)b->storeys - d * step;
            b->secS[u] = (uint8_t)(sN < 5 ? 5 : sN);
        }
    }
}

/* The block's choices (HBlock) at a level: 0 every kind, 1 without the optional parts (arms, external stairs, decks, the
 * void deck), 2 plain (a rectangle, walk-up, flat, no hoods). */
static void choose(BCtx *c) {
    HGraph *g = c->g;
    HBlock *b = &g->bk;
    const HomePlot *P = c->P;
    const int flats = g->arch == HOME_FLATS, L = c->level;
    memset(b, 0, sizeof(*b));
    /* HM9a2a: a facet's place in its chain, its mitres and the chain's look */
    b->look = g->seed;
    if (P[0].facet && g->arch == HOME_BRUTALIST) {
        b->facet = P[0].facet; b->nfacet = P[0].nfacet; b->mitBack = P[0].mitBack;
        b->mit[0] = P[0].mit[0]; b->mit[1] = P[0].mit[1];
        b->look = P[0].chain;
        b->ccx = P[0].ccx; b->ccz = P[0].ccz; b->cr0 = P[0].cr0; b->cr1 = P[0].cr1; b->ca0 = P[0].ca0; b->cspan = P[0].cspan;
        /* HM9a2b: a ring's side: butted on its knuckle towers, its own past its last section */
        b->butt = P[0].butt;
        b->knK = P[g->nunit - 1].knuckle; b->knOut = P[0].knOut;
    }
    const int most = g->arch == HOME_BRUTALIST ? (P[0].form == BRF_SERVICE ? BLK_MAX_STOREYS : BLK_BRUT_STOREYS) : 14;   /* (HM9a1: 20; HM9b1: a service slab 26) */
    b->storeys = (uint8_t)(P[0].storeys < 2 ? 2 : P[0].storeys > most ? most : P[0].storeys);
    const float W = g->unit[0].x1 - g->unit[0].x0 - (g->nunit == 1 ? b->knK : 0.0f) - P[0].svc;   /* (HM9a2b: less a lone section's knuckle; HM9b1: the tower's room) */
    const int nb = P[0].bays > 0 ? P[0].bays : (int)floorf(W / 3.0f + 0.5f);
    b->bay = W / (float)(nb > 0 ? nb : 1);
    b->lift = b->storeys >= 5;
    b->coreBays = (uint8_t)(b->lift ? 2 : 1);
    g->storeyH = 2.8f + 0.2f * pickr(c, 1u);
    g->plinth = 0.15f + 0.3f * pickr(c, 2u);
    /* access (the blend's shares, each kind where it stands: section 13.3's grammar; the plan's "HM8a"); B3's and B4's stairs
     * up an end wall stand in whole bays the end section gives up, so only where it keeps two bays of flats beside its core */
    b->escW = 1.1f + 0.2f * pickr(c, 21u);
    const int side = (nb - b->coreBays) / 2;
    const int escL = (int)ceilf((2.0f * b->escW + 0.12f + 0.45f) / b->bay - 1e-3f);
    /* B4's zigzag up the front beside each core: its run beside the lobby door within the section, its lane over the forecourt */
    const float zig = zig_len(g, b), beside = (float)side * b->bay - 0.2f;
    {
        float w[BLKA_COUNT] = { 0.45f, 0.15f, 0.08f, 0.07f, 0.15f, 0.10f };
        if (side - escL < 2) w[BLKA_LANDINGS] = 0.0f;
        if (zig + 0.3f > beside || g->unit[0].front < home_block_zig_out(b) + 1.1f) w[BLKA_DIAGONAL] = 0.0f;
        if (b->storeys > 8) w[BLKA_TOWER] = w[BLKA_LANDINGS] = 0.0f;
        if (b->storeys > 10) w[BLKA_DIAGONAL] = 0.0f;
        if (!flats || b->storeys < 6) w[BLKA_DECK] = 0.0f;
        if (L >= 1) w[BLKA_TOWER] = w[BLKA_LANDINGS] = w[BLKA_DIAGONAL] = w[BLKA_DECK] = 0.0f;
        if (L >= 2) w[BLKA_GALLERY] = 0.0f;
        b->access = (uint8_t)pickw(pickr(c, 3u), w, BLKA_COUNT);
    }
    b->escBays = (uint8_t)(b->access == BLKA_LANDINGS ? escL : 0);
    /* a scissor stair in each core where nothing else gives a flat its second stair (section 13.5: over 6 storeys) */
    const int linked = b->access == BLKA_GALLERY || b->access == BLKA_DECK, escape = b->access == BLKA_LANDINGS || b->access == BLKA_DIAGONAL;
    b->scissor = b->storeys > 6 && !((linked && g->nunit >= 2) || escape);   /* (a scissor stair: two in one stair's well) */
    /* the ground */
    b->ground = BLKG_FLATS;
    {
        const float r = pickr(c, 4u);
        if (b->access == BLKA_DIAGONAL) { }   /* (B4's flights were measured on a flats storey) */
        else if (L == 0 && flats && b->storeys >= 8 && r < 0.33f) b->ground = BLKG_VOID;
        else if (L <= 1 && !P[0].court && r > 0.75f) b->ground = BLKG_SHOPS;
    }
    b->groundH = g->storeyH + (b->ground == BLKG_FLATS ? 0.0f : 0.9f + 0.3f * pickr(c, 5u));
    if (b->ground != BLKG_FLATS) g->plinth = 0.15f;
    /* the finish and its colours */
    {
        static const float fw[BLKF_COUNT] = { 0.30f, 0.25f, 0.25f, 0.20f };
        b->finish = (uint8_t)pickw(pickr(c, 6u), fw, BLKF_COUNT);
        static const uint8_t brick[] = { 0, 1, 2, 4, 5 }, render[] = { 0, 1, 2, 3, 4, 5, 6, 8 }, accent[] = { 3, 5, 6, 8, 10, 11, 12, 13 };
        const float r = pickr(c, 7u);
        switch (b->finish) {
        case BLKF_PANEL:  b->fin = HW_CONCRETE; b->col = (uint8_t)((int)(r * 6.0f) % 6); break;
        case BLKF_RENDER: b->fin = HW_RENDER; b->col = render[(int)(r * 8.0f) & 7]; break;
        case BLKF_BRICK:  b->fin = HW_BRICK; b->col = brick[(int)(r * 5.0f) % 5]; break;
        default:          b->fin = HW_RENDER; b->col = 15; break;   /* roughcast (house.glsl houseWallSet) */
        }
        b->frameCol = (uint8_t)((int)(pickr(c, 8u) * 4.0f) & 3);
        b->accCol = accent[(int)(pickr(c, 9u) * 8.0f) & 7];
        const float rc = pickr(c, 10u);
        b->colour = b->finish == BLKF_BRICK ? (rc < 0.7f ? BLKC_NONE : BLKC_BAND) : rc < 0.5f ? BLKC_NONE : rc < 0.75f ? BLKC_BAY : BLKC_BAND;
        if (L >= 2) b->colour = BLKC_NONE;
        b->accEvery = (uint8_t)(2 + (int)(pickr(c, 11u) * 2.0f));
        b->accPhase = (uint8_t)((int)(pickr(c, 12u) * b->accEvery) % b->accEvery);
    }
    {
        const float r = pickr(c, 13u);
        b->hoods = L >= 2 ? BLKH_NONE : r < 0.55f ? BLKH_NONE : r < 0.8f ? BLKH_HOODS : BLKH_SUNSHADE;
        b->entrance = pickr(c, 14u) < 0.6f ? BLKE_CANOPY : BLKE_PORCH;
        b->roofFin = pickr(c, 15u) < 0.6f ? HRM_FELT : HRM_SLAB;
        b->plant = flats && L < 2;
    }
    b->parapet = 0.9f + 0.2f * pickr(c, 16u);
    b->winW = fminf(b->bay - 1.0f, 1.3f + 0.5f * pickr(c, 17u));
    b->sill = 0.85f + 0.15f * pickr(c, 18u);
    b->head = 2.25f + 0.15f * pickr(c, 19u);
    b->galW = b->access == BLKA_DECK ? 2.4f + 0.6f * pickr(c, 20u) : 1.5f + 0.3f * pickr(c, 20u);
    b->towerW = b->access == BLKA_DECK ? 4.2f + 0.8f * pickr(c, 22u) : 3.4f + 0.6f * pickr(c, 22u);
    b->towerD = b->access == BLKA_DECK ? b->galW + 1.2f + 0.8f * pickr(c, 23u) : 2.8f + 0.6f * pickr(c, 23u);
    b->canopyD = 1.6f + 0.8f * pickr(c, 24u);
    b->escEnd = (uint8_t)(pickr(c, 25u) < 0.5f);
    /* the main's depth: an apartment block's 10-13 m, flats' 12-14; galleries' single-loaded 8.5-11 */
    {
        const float r = pickr(c, 26u);
        b->depth = linked ? 8.5f + 2.5f * r : flats ? 12.0f + 2.0f * r : 10.0f + 3.0f * r;
    }
    /* HM8b1: balconies as built (the plan's "HM8b1"): three blocks in four, one kind a block; never on a face galleries, decks
     * or B4's flights cross (those blocks' on the back) */
    b->balc = BLKB_NONE;
    if (L < 2 && pickr(c, 50u) < 0.75f) {
        static const float bw[BLKB_COUNT] = { 0.0f, 0.25f, 0.25f, 0.20f, 0.15f, 0.15f };
        b->balc = (uint8_t)pickw(pickr(c, 51u), bw, BLKB_COUNT);
        const int frontOk = b->access != BLKA_GALLERY && b->access != BLKA_DECK && b->access != BLKA_DIAGONAL;
        const float rf = pickr(c, 52u), ra = pickr(c, 53u), rd = pickr(c, 54u);
        b->balcFace = (uint8_t)(!frontOk ? 2 : rf < 0.45f ? 1 : rf < 0.75f ? 2 : 3);
        b->balcSpan = 1;
        switch (b->balc) {
        case BLKB_INSET:   /* S1: a bay set in beside the core (or at each side's end), black bars */
            b->balcAt = ra < 0.6f ? BLKBA_CORE : BLKBA_OUTER;
            b->balcD = 1.2f + 0.4f * rd; b->balcRail = HBL_IRON; break;
        case BLKB_FRONT:   /* S2: two bays out on a solid front, planters on it */
            b->balcAt = ra < 0.45f ? BLKBA_CORE : ra < 0.75f ? BLKBA_OUTER : BLKBA_ALT;
            b->balcSpan = 2; b->balcD = 1.2f + 0.4f * rd; b->balcRail = HBL_NONE; break;
        case BLKB_STRIP:   /* C6: the whole of each side's flats, a low upstand and a tube rail */
            b->balcAt = BLKBA_ALL; b->balcD = 0.9f + 0.4f * rd; b->balcRail = HBL_STEEL; break;
        case BLKB_ROUND:   /* C8: the end flats' turning the corner, singles beside the cores; ironwork or tube */
            b->balcAt = BLKBA_CORE; b->balcD = 1.3f + (flats ? 0.6f : 0.4f) * rd;
            /* (ironwork only on apartment blocks, C8's height: at 900 triangles a metre near, flats' would be thousands of metres) */
            b->balcRail = (uint8_t)(!flats && pickr(c, 55u) < 0.55f ? HBL_ORNATE : HBL_STEEL); break;
        default:           /* C10: loggias across each side's flats, a pier between each two bays, solid fronts */
            b->balcAt = BLKBA_ALL; b->balcD = 1.6f + 0.6f * rd; b->balcRail = HBL_NONE; break;
        }
    }
    /* the plan: an L or a U where the plot holds an arm behind the main (level 0) */
    b->plan = BLKP_RECT;
    if (L == 0 && g->nunit >= 2) {
        const float r = pickr(c, 27u);
        b->plan = r < 0.08f ? BLKP_U : r < 0.28f ? BLKP_L : BLKP_RECT;
    }
    for (int u = 0; u < HG_MAX_UNITS; ++u) b->secS[u] = b->storeys;
    if (g->arch == HOME_BRUTALIST) choose_brut(c);
}

/* ---------------------------------------------------------------------------
 * HM8b3: the bin stores (an HE_BINS site each: the walker's collision, the shell's walls, the dressing's bins)
 * ------------------------------------------------------------------------- */

#define BIN_EURO_PITCH 1.45f   /* an 1100 l bin's room along a store's front (pmodel_retrofit.h HB_EURO_W and a gap) */

int home_block_bin_make(int kit) {
    static const uint8_t M[BKIT_COUNT] = { BST_BRICK, BST_PEN, BST_SCREEN, BST_PEN_RENDER, BST_SHELTER, BST_ROOM, BST_PEN_RENDER,
                                           BST_PEN_BLOCK, BST_CAGE, BST_CORRAL };
    return kit >= 0 && kit < BKIT_COUNT ? M[kit] : BST_BRICK;
}
const char *home_block_bin_name(int make) {
    static const char *const N[BST_COUNT] = { "brick store", "concrete pen", "rendered screen", "rendered pen", "block pen", "steel shelter",
                                              "bin centre", "raised cage", "corral" };
    return make >= 0 && make < BST_COUNT ? N[make] : "?";
}
void home_block_bin_size(int make, int n, float *W, float *D, float *H) {
    switch (make) {
    case BST_BRICK:      *W = (float)n * BIN_EURO_PITCH + 0.45f; *D = 1.55f; *H = 2.05f; break;
    case BST_PEN:        *W = (float)n * BIN_EURO_PITCH + 0.35f; *D = 1.45f; *H = 1.60f; break;
    case BST_SCREEN:     *W = (float)n * 2.05f + 0.35f;          *D = 1.45f; *H = 1.40f; break;
    case BST_PEN_RENDER:
    case BST_PEN_BLOCK:  *W = 2.90f; *D = 1.70f; *H = 1.50f; break;
    case BST_SHELTER:    *W = 3.40f; *D = 1.30f; *H = 2.20f; break;
    case BST_ROOM:       *W = 4.30f; *D = 2.60f; *H = 2.70f; break;   /* (the room 3.2 m, its green bin beside it) */
    case BST_CAGE:       *W = 1.70f; *D = 0.80f; *H = 1.55f; break;
    default:             *W = 2.90f; *D = 2.20f; *H = 1.80f; break;   /* the corral */
    }
}

static int unit_of(const HGraph *g, float x) {
    int u = 0;
    while (u + 1 < g->nunit && x >= g->unit[u + 1].x0) u++;
    return u;
}

/* whether x0..x1 (z0..z1) is clear of every path and store */
static int bins_clear(const HGraph *g, float x0, float z0, float x1, float z1) {
    for (int i = 0; i < g->nsite; ++i) {
        const HSite *t = &g->site[i];
        if (t->kind != HE_PATH && t->kind != HE_BINS) continue;
        if (x0 < t->x1 + 0.5f && t->x0 - 0.5f < x1 && z0 < t->z1 + 0.5f && t->z0 - 0.5f < z1) return 0;
    }
    for (int i = 0; i < g->nvol; ++i) {   /* (and 1.5 m clear of the block itself: an L's or a U's arms, the towers) */
        const HVol *v = &g->vol[i];
        if (x0 < v->x1 + 1.5f && v->x0 - 1.5f < x1 && z0 < v->z1 + 1.5f && v->z0 - 1.5f < z1) return 0;
    }
    return 1;
}

/* one store a block, two at three sections or more (one at each end): in the forecourt at its end where it is deep enough (the
 * store, then 1.5 m to whatever stands out from the block's front), sliding in from the end past the paths; else behind it,
 * against the plot's back at that end (HM8c's paths reach it) */
static void place_bins(BCtx *c) {
    HGraph *g = c->g;
    const HBlock *b = &g->bk;
    const HVol *m = &g->vol[0];
    const int n = g->nunit;
    const int make = home_block_bin_make(home_block_kit(g));
    const int stores = n >= 3 ? 2 : 1;
    const int nb = (int)floorf((m->x1 - m->x0) / b->bay + 1e-3f);
    const int flats = (b->storeys - (b->ground != BLKG_FLATS)) * (nb - n * b->coreBays);
    int bins = (int)lroundf((float)flats / (float)stores / 10.0f);
    const int most = make == BST_SCREEN ? 3 : 4;
    bins = bins < 2 ? 2 : bins > most ? most : bins;
    float W, D, H;
    home_block_bin_size(make, bins, &W, &D, &H);
    /* what stands out from the block's front: lobby steps, a canopy or porch, towers, galleries and decks, B4's flights */
    float reach = 1.2f;
    if (b->access == BLKA_TOWER || b->access == BLKA_DECK) reach = fmaxf(reach, b->towerD);
    if (b->access == BLKA_GALLERY || b->access == BLKA_DECK) reach = fmaxf(reach, b->galW);
    if (b->access == BLKA_DIAGONAL) reach = fmaxf(reach, home_block_zig_out(b) + 0.1f);
    if (b->access != BLKA_TOWER && b->access != BLKA_GALLERY && b->access != BLKA_DIAGONAL)
        reach = fmaxf(reach, b->entrance == BLKE_PORCH ? b->canopyD + 1.0f : b->canopyD);
    if (b->podium) reach += b->podF;   /* (HM9a1: the podium's front) */
    const float zMost = m->z0 - reach - 1.5f;
    const int first = pickr(c, 50u) < 0.5f ? 0 : 1;
    for (int k = 0; k < stores; ++k) {
        const int e = k ? 1 - first : first, u = e ? n - 1 : 0;
        int si = -1;
        if (b->ground != BLKG_SHOPS && !b->facet) {   /* (HM9a2a: a facet's front is its chain's court: behind it) */
            const float z0 = make == BST_CAGE ? 0.15f : 0.3f, z1 = z0 + D;
            for (float off = 0.3f; z1 <= zMost && off < 14.0f && si < 0; off += 0.5f) {
                const float x0 = e ? g->unit[n - 1].x1 - off - W : g->unit[0].x0 + off, x1 = x0 + W;
                if (x0 < g->unit[0].x0 + 0.25f || x1 > g->unit[n - 1].x1 - 0.25f) break;
                if (!bins_clear(g, x0, z0, x1, z1)) continue;
                si = add_site(g, HE_BINS, unit_of(g, 0.5f * (x0 + x1)), x0, z0, x1, z1);
            }
        }
        if (si < 0 && make != BST_CAGE) {
            const HSite *r = NULL;
            for (int i = 0; i < g->nsite; ++i) if (g->site[i].kind == HE_REAR && g->site[i].unit == u) r = &g->site[i];
            if (r) {
                const float z1 = r->z1 - 0.3f, z0 = z1 - D;
                const float x0 = e ? r->x1 - 0.3f - W : r->x0 + 0.3f, x1 = x0 + W;
                if (z0 >= r->z0 + 1.5f && x0 >= g->unit[0].x0 + 0.25f && x1 <= g->unit[n - 1].x1 - 0.25f && bins_clear(g, x0, z0, x1, z1))
                    si = add_site(g, HE_BINS, u, x0, z0, x1, z1);
            }
        }
        if (si < 0) { blog_printf(c->log, " no room for a %s at end %d\n", home_block_bin_name(make), e); continue; }
        HSite *s = &g->site[si];
        s->thing = (uint8_t)make; s->n = (uint8_t)bins; s->turn = HSIDE_S;
        s->var = (uint8_t)(hash_combine(c->own, 0xB175u + (uint32_t)k) & 255u);
    }
}

/* the volumes, doors and the site from the choices */
static void lay(BCtx *c) {
    HGraph *g = c->g;
    HBlock *b = &g->bk;
    const int n = g->nunit;
    const float front = g->unit[0].front, depth = g->unit[0].depth;
    float x0 = g->unit[0].x0, x1 = g->unit[n - 1].x1;
    /* B3's and B4's stair up an end wall: the main gives up whole bays at that end for it */
    if (b->escBays) {
        const float room = (float)b->escBays * b->bay;
        if (b->escEnd) x1 -= room; else x0 += room;
    }
    /* HM9a1: a point block's shaft stands beyond the end it climbs, so the main gives up its depth there */
    if (b->brut && b->form == BRF_POINT && b->shaftD > 0.0f) { if (b->shaftEnd) x1 -= b->shaftD; else x0 += b->shaftD; }
    /* HM9a2b: a ring's side gives its knuckle tower the room past its main */
    if (b->knK > 0.0f) x1 -= b->knK;
    /* HM9b1: a service slab its tower's (the gap, the tower, its crown's reach) */
    if (b->svcK > 0.0f) { if (b->svcEnd) x1 -= b->svcK; else x0 += b->svcK; }
    const float z0 = front, z1 = front + b->depth;
    const float zf = z0 - (b->podium ? b->podF : 0.0f);   /* (the street face of the block's foot: the podium's) */
    for (int u = 0; u < n; ++u) {
        const HUnit *un = &g->unit[u];
        float a = fmaxf(un->x0, x0), e = fminf(un->x1, x1);
        b->cx[u] = b->brut && (b->form == BRF_POINT || b->knK > 0.0f || b->svcK > 0.0f) ? 0.5f * (a + e) : 0.5f * (un->x0 + un->x1);   /* (HM9a1: a point's mid its main, past the shaft) */
        if (b->cx[u] - 0.5f * home_block_core_w(b) < a) b->cx[u] = a + 0.5f * home_block_core_w(b);
        if (b->cx[u] + 0.5f * home_block_core_w(b) > e) b->cx[u] = e - 0.5f * home_block_core_w(b);
        /* (a core sits on the bay lines: its first bay's edge a whole number of bays from the main's end) */
        const float k = floorf((b->cx[u] - 0.5f * home_block_core_w(b) - x0) / b->bay + 0.25f);   /* (every section's the same way) */
        b->cx[u] = x0 + k * b->bay + 0.5f * home_block_core_w(b);
    }
    const int mi = add_vol(g, HV_ROW, 0, HG_ROW_WIDE, x0, z0, x1, z1, b->storeys);
    HVol *m = &g->vol[mi];
    m->eaves = home_block_floor(g, b->storeys);
    m->top = m->eaves + b->parapet;
    /* an L's or a U's arms: the block's depth wide, back from its ends; as long as the plot leaves (the back's margin) */
    if (b->plan != BLKP_RECT) {
        const float room = depth - BLK_BACK_MIN - z1;
        const float want = b->depth + 3.0f + 6.0f * pickr(c, 30u);
        const float len = fminf(want, room);
        if (len >= b->depth + 2.0f) {
            b->armW = fminf(b->depth, 0.45f * (x1 - x0));
            const int ends = b->plan == BLKP_U ? 3 : pickr(c, 31u) < 0.5f ? 1 : 2;
            for (int e = 0; e < 2; ++e) {
                if (!(ends & (1 << e))) continue;
                b->arm[e] = len;
                const float a0 = e ? x1 - b->armW : x0, a1 = e ? x1 : x0 + b->armW;
                const int ai = add_vol(g, HV_WING, HWING_ROOM, e ? n - 1 : 0, a0, z1, a1, z1 + len, b->storeys);
                if (ai >= 0) { g->vol[ai].eaves = m->eaves; g->vol[ai].top = m->top; }
            }
        } else {
            home_repair(g, c->log, "arm", "the plot leaves %.1f m behind the main: a rectangle", room);
            b->plan = BLKP_RECT;
        }
    }
    /* external stair towers: S1's over each core on the front; B9's at the deck's ends */
    if (b->access == BLKA_TOWER) {
        for (int u = 0; u < n; ++u) {
            const int ti = add_vol(g, HV_WING, HWING_STAIR, u, b->cx[u] - 0.5f * b->towerW, z0 - b->towerD, b->cx[u] + 0.5f * b->towerW, z0, b->storeys);
            if (ti >= 0) { g->vol[ti].eaves = m->eaves; g->vol[ti].top = m->top + 0.9f; }
        }
    } else if (home_block_deck_towers(b)) {
        for (int e = 0; e < 2; ++e) {
            const float a0 = e ? x1 - b->towerW : x0, a1 = e ? x1 : x0 + b->towerW;
            const int es = b->secS[e ? n - 1 : 0];   /* (HM9a1: its end's wing's height) */
            const int ti = add_vol(g, HV_WING, HWING_STAIR, e ? n - 1 : 0, a0, z0 - b->towerD, a1, z0, es);
            if (ti >= 0) { g->vol[ti].eaves = home_block_floor(g, es); g->vol[ti].top = g->vol[ti].eaves + b->parapet + 0.9f; }
        }
    }
    /* HM9a1: S6's shaft (the block's height and a storey over, across the middle of its end) and the plinth's podium */
    if (b->brut && b->form == BRF_POINT && b->shaftD > 0.0f) {
        const float zc = 0.5f * (z0 + z1), a0 = b->shaftEnd ? x1 : x0 - b->shaftD, a1 = a0 + b->shaftD;
        const int si = add_vol(g, HV_WING, HWING_SHAFT, b->shaftEnd ? n - 1 : 0, a0, zc - 0.5f * b->shaftW, a1, zc + 0.5f * b->shaftW, b->storeys + 1);
        /* (up to the crown's slab, which caps it; else a storey over the parapet) */
        const float st = home_block_floor(g, b->storeys) + (b->crown ? BLK_CROWN_H : g->storeyH + b->parapet);
        if (si >= 0) { g->vol[si].eaves = st; g->vol[si].top = st; }
    }
    /* HM9a2b: the knuckle tower past the main's x1: from the court's corner at the decks' edge to knOut proud of the outer
     * faces, a service tower BLK_KN_OVER over the parapet (A13's); the gate through the foot between the long side's sections */
    if (b->knK > 0.0f) {
        const int ki = add_vol(g, HV_WING, HWING_STAIR, n - 1, x1, z0 - b->galW, x1 + b->knK, z1 + b->knOut, b->storeys);
        if (ki >= 0) { g->vol[ki].eaves = m->eaves; g->vol[ki].top = m->top + BLK_KN_OVER; }
    }
    /* HM9b1: Trellick's service tower, svcGap clear of the main's end, flush with its front (the corridors' side), BLK_SVC_TOP over
     * the slab's roof deck */
    if (b->svcK > 0.0f) {
        const float t0 = b->svcEnd ? x1 + b->svcGap : x0 - b->svcGap - b->svcW;
        if (b->svcGenex) b->svcOut = fminf(b->svcOut, z0 - 0.3f);   /* (HM9b2: the drum over the forecourt, inside the street line) */
        const int ti = add_vol(g, HV_WING, HWING_SERVICE, b->svcEnd ? n - 1 : 0, t0, z0, t0 + b->svcW, z0 + b->svcD, b->storeys);
        if (ti >= 0) { g->vol[ti].eaves = g->vol[ti].top = home_block_floor(g, b->storeys) + BLK_SVC_TOP; }
    }
    if (b->brut && b->form == BRF_RING && c->P[0].gate && n >= 2) {
        const float gx = g->unit[0].x1;
        b->gateX0 = gx - b->bay; b->gateX1 = gx + b->bay; b->gateK = 2;
        b->gateRoad = c->P[0].gate == 2;
    }
    /* HM9a2b board (the user: A13's service shafts): a shaft up the outer face at each core, the core's width at most, as
     * proud as the knuckles and BLK_RS_OVER over the parapet (the near shell's 2 cm into the main, so no face lies on the main's) */
    if (b->brut && b->form == BRF_RING && b->knK > 0.0f) {
        const float sw = fminf(home_block_core_w(b), 2.6f + 0.8f * pickr(c, 0x5AF7u));
        for (int u = 0; u < n; ++u) {
            const int si = add_vol(g, HV_WING, HWING_SHAFT, u, b->cx[u] - 0.5f * sw, z1, b->cx[u] + 0.5f * sw, z1 + b->knOut, b->storeys);
            if (si >= 0) { g->vol[si].eaves = m->eaves; g->vol[si].top = m->top + BLK_RS_OVER; }
        }
    }
    if (b->podium) {
        /* (HM9a2a: round the ends too, podE past each) */
        const int pi = add_vol(g, HV_WING, HWING_PODIUM, HG_ROW_WIDE, x0 - b->podE, zf, x1 + b->podE, z1 + b->podB, 1);
        if (pi >= 0) { g->vol[pi].parent = 0; g->vol[pi].eaves = home_block_floor(g, 1); g->vol[pi].top = g->vol[pi].eaves + 1.0f; }
    }
    /* a lobby door at each core (behind S1's tower, in its open ground storey); a path from it to the street */
    for (int u = 0; u < n && g->ndoor < HG_MAX_DOOR; ++u) {
        HDoor *d = &g->door[g->ndoor];
        memset(d, 0, sizeof(*d));
        d->unit = (int8_t)u; d->vol = (int8_t)mi; d->side = HSIDE_S; d->path = -1;
        d->x = b->cx[u]; d->z = zf;
        /* (HM8c: the lobby's doors stand in the middle of its core's stair bay, the core's first (home_shell_block.c's
         * stair_window and its steps), so the path meets them there; a tower's and a void deck's lobbies are the core's whole) */
        if (b->access != BLKA_TOWER && b->ground != BLKG_VOID && home_block_core_w(b) > b->bay + 0.01f)
            d->x = b->cx[u] - 0.5f * home_block_core_w(b) + 0.5f * b->bay;
        d->width = fminf(home_block_core_w(b) - 0.6f, 1.6f + 0.3f * pickr(c, 40u));
        d->height = 2.3f;
        g->unit[u].door = (int8_t)g->ndoor++;
        if (b->facet) continue;   /* (HM9a2a: a facet's lobby opens on its chain's court, the estate's paving) */
        const float pw = 1.8f + 0.6f * pickr(c, 41u);
        const int si = add_site(g, HE_PATH, u, d->x - 0.5f * pw, 0.0f, d->x + 0.5f * pw, zf);
        if (si >= 0) {
            g->site[si].door = (int8_t)(g->ndoor - 1); d->path = (int8_t)si;
            g->site[si].surface = HY_PAVED; g->site[si].fin = pickr(c, 42u) < 0.6f ? YF_FLAGS : YF_CONCRETE;
        }
    }
    /* HM9b1: the service tower's foot the block's main entrance: a path from the street to its door (the lobby paths' finish) */
    for (int vi = 1; vi < g->nvol && b->svcK > 0.0f; ++vi) {
        const HVol *t = &g->vol[vi];
        if (t->role != HV_WING || t->kind != HWING_SERVICE) continue;
        const float xm = 0.5f * (t->x0 + t->x1);
        const int si = add_site(g, HE_PATH, t->unit, xm - 1.2f, 0.0f, xm + 1.2f, t->z0 - home_block_svc_porch(b, t->z0));   /* (HM9b2: to a porch's front) */
        if (si >= 0) {
            g->site[si].surface = HY_PAVED; g->site[si].door = -1;
            g->site[si].fin = g->ndoor > 0 && g->door[0].path >= 0 ? g->site[g->door[0].path].fin : YF_FLAGS;
        }
    }
    /* HM8c: a paved apron the whole front long (the lobbies' paths cross it; the estate's ground carries it on round the
     * ends and joins the neighbours'), the lobby paths' finish */
    const int paved = b->ground == BLKG_SHOPS || (!c->P[0].court && pickr(c, 43u) < 0.4f);
    /* (HM9a2a: the first and last units' ground runs on past the podium's ends) */
    const float pe = b->podium ? b->podE : 0.0f;
#define UX0(u) (g->unit[u].x0 - ((u) == 0 ? pe : 0.0f))
#define UX1(u) (g->unit[u].x1 + ((u) == n - 1 ? pe : 0.0f))
    if (!paved && zf > 2.5f && !b->facet) {
        const int afin = g->ndoor > 0 && g->door[0].path >= 0 ? g->site[g->door[0].path].fin : YF_CONCRETE;
        for (int u = 0; u < n; ++u) {
            const int ai = add_site(g, HE_PATH, u, UX0(u), zf - BLK_APRON, UX1(u), zf);
            if (ai >= 0) { g->site[ai].surface = HY_PAVED; g->site[ai].fin = (uint8_t)afin; g->site[ai].door = -1; }
        }
    }
    /* the forecourt and the ground behind (HM7a's yards lay them): a court's grass, a street front's grass or flags (paved
     * where shops stand under), grass behind (HM9a2a: a facet's court the estate's, none of its own) */
    for (int u = 0; u < n; ++u) {
        int yi = b->facet ? -1 : add_site(g, HE_FRONT, u, UX0(u), 0.0f, UX1(u), zf);
        if (yi >= 0) { g->site[yi].surface = paved ? HY_PAVED : HY_PLANTED; g->site[yi].fin = paved ? YF_FLAGS : YF_LAWN; }
        float zb = z1 + (b->podium ? b->podB : 0.0f);
        for (int e = 0; e < 2; ++e)
            if (b->arm[e] > 0.0f && ((e == 0 && u == 0) || (e == 1 && u == n - 1))) zb = fmaxf(zb, z1 + b->arm[e]);
        yi = add_site(g, HE_REAR, u, UX0(u), zb, UX1(u), depth);
        if (yi >= 0) { g->site[yi].surface = HY_PLANTED; g->site[yi].fin = YF_LAWN; }
    }
    /* HM9a2b: the gate's path on out through the yard behind to the plot's back (the street, or the court behind) */
    /* (a site a section: the yards cut each section's ground by its own) */
    for (int h = 0; h < 2 && b->gateK && !b->gateRoad; ++h) {   /* (a road's gate: the estate's aisle) */
        const float gx = 0.5f * (b->gateX0 + b->gateX1);
        const int pi = add_site(g, HE_PATH, unit_of(g, h ? gx + 0.1f : gx - 0.1f), h ? gx : b->gateX0 + 0.5f, z1, h ? b->gateX1 - 0.5f : gx, depth);
        if (pi >= 0) { g->site[pi].surface = HY_PAVED; g->site[pi].fin = YF_FLAGS; g->site[pi].door = -1; }
    }
#undef UX0
#undef UX1
    place_bins(c);   /* HM8b3 */
}

/* Repairs before the rules (section 13.10's): too deep, too few bays across (deeper, else lower), a gallery or tower over
 * the street line (narrower, shallower) */
static void repair(BCtx *c) {
    HGraph *g = c->g;
    HBlock *b = &g->bk;
    if (b->depth > BLK_DEPTH_MAX) {
        home_repair(g, c->log, "depth", "%.1f m deep: %.1f", b->depth, BLK_DEPTH_MAX);
        b->depth = BLK_DEPTH_MAX;
    }
    const float room = g->unit[0].depth - g->unit[0].front - BLK_BACK_MIN;
    if (b->depth > room) {
        home_repair(g, c->log, "fit", "the plot leaves %.1f m for the main: %.1f", room, b->depth);
        b->depth = room;
    }
    for (int pass = 0; pass < 2; ++pass) {
        const int across = b->storeys >= 5 ? 4 : 3;
        const float want = (float)across * b->bay;
        if (b->depth >= want - 1e-3f) break;
        if (want <= BLK_DEPTH_MAX && want <= room) {
            home_repair(g, c->log, "bays", "%.1f m across %.0f bays: deepened to %.1f", b->depth, b->depth / b->bay, want);
            b->depth = want;
        } else if (b->storeys >= 5) {
            /* (the core keeps its two bays: a stair and the bin store where the lift was) */
            home_repair(g, c->log, "bays", "%.1f m across at %d storeys: lowered to 4", b->depth, b->storeys);
            b->storeys = 4;
            for (int u = 0; u < HG_MAX_UNITS; ++u) b->secS[u] = 4;
            b->lift = 0; b->scissor = 0;
            if (b->access == BLKA_DECK) { b->access = BLKA_GALLERY; b->galW = fminf(b->galW, 1.8f); }
        } else break;
    }
    /* HM9a1: a brutalist block's: the podium within the forecourt and the back (else none), the height at most six times the
     * depth (lower), the wings within the tallest and their steps (section 13.6), the terraced section's set-back */
    if (b->brut) {
        const float fr = g->unit[0].front, back = g->unit[0].depth - (fr + b->depth);
        if (b->podium && (fr - b->podF < 1.5f || back - b->podB < 1.0f)) {
            const float pf = fr - 1.5f, pb = back - 1.0f;
            if (pf >= 1.0f && pb >= 1.0f) { home_repair(g, c->log, "podium", "%.1f m out on a %.1f m forecourt: in", b->podF, fr); b->podF = fminf(b->podF, pf); b->podB = fminf(b->podB, pb); }
            else {
                home_repair(g, c->log, "podium", "no room on a %.1f m forecourt (%.1f behind): none", fr, back);
                b->podium = 0; b->ground = BLKG_FLATS; b->groundH = g->storeyH; b->podF = b->podB = 0.0f;
            }
        }
        while (b->storeys > 7 && home_block_floor(g, b->storeys) > BLK_HEIGHT_DEPTH * b->depth) {
            home_repair(g, c->log, "height", "%d storeys over a %.1f m depth: lower", (int)b->storeys, b->depth);
            b->storeys--;
        }
        /* HM9b1: a service slab's top storey within one of a corridor (2, 5, 8 ...: never a top two over the last) */
        if (b->form == BRF_SERVICE && b->storeys % 3 == 2) {
            home_repair(g, c->log, "corridor", "%d storeys: the top two over the last corridor: lower", (int)b->storeys, 0);
            b->storeys--;
        }
        int top = 0;
        for (int u = 0; u < g->nunit; ++u) { if (b->secS[u] > b->storeys) b->secS[u] = b->storeys; if (b->secS[u] > top) top = b->secS[u]; }
        if (top < b->storeys) for (int u = 0; u < g->nunit; ++u) b->secS[u] = (uint8_t)(b->secS[u] + (b->storeys - top));
        if (b->form == BRF_TERRACE) {
            const int steps = b->storeys - b->setFrom;
            if (steps > 0) b->setback = fminf(b->setback, (b->depth - BLK_TERRACE_TOP) / (float)steps);
            if (b->setback < 0.6f) { home_repair(g, c->log, "terrace", "set back %.1f m a storey: a deck slab", b->setback, 0); b->form = BRF_DECK; b->setback = 0.0f; }
        }
    }
    const float front = g->unit[0].front;
    if ((b->access == BLKA_GALLERY || b->access == BLKA_DECK) && front - b->galW < 1.0f) {
        home_repair(g, c->log, "gallery", "%.1f m over a %.1f m forecourt: %.1f", b->galW, front, fmaxf(0.0f, front - 1.0f));
        b->galW = front - 1.0f;
        if (b->access == BLKA_DECK) b->towerD = fmaxf(b->galW + 0.6f, b->towerD);
    }
    if ((b->access == BLKA_TOWER || b->access == BLKA_DECK) && front - b->towerD < 0.5f) {
        home_repair(g, c->log, "tower", "%.1f m out over a %.1f m forecourt: %.1f", b->towerD, front, front - 0.5f);
        b->towerD = front - 0.5f;
    }
    /* HM8b1: balconies within their rules: a projecting one a metre short of the plot's front and back, else shallower, else
     * that face without; a carved one at most BLK_BALC_IN deep, leaving BLK_BALC_BODY of body behind */
    if (b->balc != BLKB_NONE) {
        if (home_block_balc_carved(b->balc)) {
            const int both = b->balcFace == 3;
            const float most = fminf(BLK_BALC_IN, (b->depth - BLK_BALC_BODY) / (both ? 2.0f : 1.0f));
            if (b->balcD > most) {
                home_repair(g, c->log, "balc-deep", "set %.1f m in: %.1f", b->balcD, most);
                b->balcD = most;
            }
            if (b->balcD < 1.0f) { home_repair(g, c->log, "balc-deep", "%.1f m in: none", b->balcD, 0); b->balc = BLKB_NONE; }
        } else {
            const float most = g->arch == HOME_APARTMENT ? BLK_BALC_OUT_APT : BLK_BALC_OUT_FLATS;
            if (b->balcD > most) b->balcD = most;
            const float roomF = front - 1.0f, roomB = g->unit[0].depth - 1.0f - (front + b->depth);
            const float room = fminf((b->balcFace & 1u) ? roomF : 99.0f, (b->balcFace & 2u) ? roomB : 99.0f);
            if (b->balcD > room) {
                if (room >= 0.9f) { home_repair(g, c->log, "balc-plot", "%.1f m out: %.1f", b->balcD, room); b->balcD = room; }
                else {
                    if ((b->balcFace & 1u) && roomF < 0.9f) { home_repair(g, c->log, "balc-plot", "a %.1f m forecourt: none on the front", front, 0); b->balcFace &= (uint8_t)~1u; }
                    if ((b->balcFace & 2u) && roomB < 0.9f) { home_repair(g, c->log, "balc-plot", "%.1f m behind: none on the back", roomB, 0); b->balcFace &= (uint8_t)~2u; }
                    const float r2 = fminf((b->balcFace & 1u) ? roomF : 99.0f, (b->balcFace & 2u) ? roomB : 99.0f);
                    if (b->balcD > r2) b->balcD = r2;
                }
            }
            if (!b->balcFace) b->balc = BLKB_NONE;
        }
    }
}

/* ---------------------------------------------------------------------------
 * HM8b1: the balconies' stacks on a face (the shell, the dressing, the rules and the lab all ask here)
 * ------------------------------------------------------------------------- */

int home_block_balconies(const HGraph *g, int face, HBlkBalc *out, int max) {
    const HBlock *b = &g->bk;
    if (b->balc == BLKB_NONE || !g->nvol || !(b->balcFace & (1u << face)) || b->storeys < 2) return 0;
    const HVol *m = &g->vol[0];
    const int nb = (int)fmaxf(1.0f, floorf((m->x1 - m->x0) / b->bay + 1e-3f));
    const int carved = home_block_balc_carved(b->balc);
    const float cw = home_block_core_w(b), D = b->balcD;
    /* a projecting one keeps clear of the core's entrance canopy or S1's tower on the front */
    float keep = 0.1f;
    if (face == 0 && !carved) {
        keep = 0.5f;
        if (b->access == BLKA_TOWER) keep = fmaxf(keep, 0.5f * (b->towerW - cw) + 0.3f);
    }
    int n = 0;
    for (int u = 0; u < g->nunit; ++u) {
        int ui0 = nb, ui1 = 0;
        for (int i = 0; i < nb; ++i) {
            const float mid = m->x0 + ((float)i + 0.5f) * b->bay;
            int w = 0;
            while (w + 1 < g->nunit && mid >= g->unit[w + 1].x0) w++;
            if (w == u) { if (i < ui0) ui0 = i; ui1 = i + 1; }
        }
        if (ui0 >= ui1) continue;
        const int ci0 = (int)floorf((b->cx[u] - 0.5f * cw - m->x0) / b->bay + 0.5f), ci1 = ci0 + b->coreBays;
        for (int sd = 0; sd < 2; ++sd) {
            const int a = sd ? ci1 : ui0, e = sd ? ui1 : ci0;   /* the side's flats' bays a..e-1, the core at e (left) or a (right) */
            const int len = e - a;
            if (len < 1) continue;
            /* runs (p, span) counted from the core outward */
            int run[8][2], nr = 0;
            const int span = b->balcAt == BLKBA_ALL ? len : (b->balcSpan < len ? b->balcSpan : len);
            switch (b->balcAt) {
            case BLKBA_CORE: run[nr][0] = 0; run[nr++][1] = span; break;
            case BLKBA_OUTER: run[nr][0] = len - span; run[nr++][1] = span; break;
            case BLKBA_ALT: for (int p = 0; p + span <= len && nr < 8; p += 2 * span) { run[nr][0] = p; run[nr++][1] = span; } break;
            default: run[nr][0] = 0; run[nr++][1] = len; break;
            }
            /* C8's corner: the end flats' two bays turning onto the end wall (not where B3's stair climbs it, nor round an arm,
             * nor at a facet's joined end) */
            const int endSide = (sd == 0 && u == 0 && a == 0) ? 0 : (sd == 1 && u == g->nunit - 1 && e == nb) ? 1 : -1;
            int corner = -1;
            if (b->balc == BLKB_ROUND && endSide >= 0 && !home_block_joined(b, endSide) && !(b->access == BLKA_LANDINGS && b->escEnd == endSide) &&
                !(face == 1 && b->arm[endSide] > 0.0f)) {
                const int cs = len < 2 ? len : 2;
                if (len - cs <= 0) nr = 0;   /* (the corner's takes the side) */
                corner = nr;
                run[nr][0] = len - cs; run[nr++][1] = cs;
            }
            for (int q = 0; q < nr && n < max; ++q) {
                const int p = run[q][0], sp = run[q][1];
                int i0 = sd ? a + p : e - p - sp, i1 = i0 + sp;
                /* HM9a2b: none over a ring's gate (its bays from the first floor up the face's own) */
                if (b->gateK) {
                    const int g0 = (int)floorf((b->gateX0 - m->x0) / b->bay + 0.5f), g1 = (int)floorf((b->gateX1 - m->x0) / b->bay + 0.5f);
                    if (i0 < g1 && i1 > g0) { if (i0 < g0) i1 = g0; else i0 = g1; }
                    if (i1 <= i0) continue;
                }
                const int turn = q == corner;
                float x0 = m->x0 + (float)i0 * b->bay, x1 = m->x0 + (float)i1 * b->bay;
                if (carved) { x0 += 0.3f; x1 -= 0.3f; }
                else {
                    x0 = i0 == 0 ? (turn ? m->x0 - D : m->x0 + 0.1f) : x0 + 0.2f;
                    x1 = i1 >= nb ? (turn ? m->x1 + D : m->x1 - 0.1f) : x1 - 0.2f;
                    for (int k = 0; k < g->nunit; ++k) {
                        const float c0 = b->cx[k] - 0.5f * cw - keep, c1 = b->cx[k] + 0.5f * cw + keep;
                        if (x0 < c1 && c0 < x1) { if (b->cx[k] < 0.5f * (x0 + x1)) x0 = c1; else x1 = c0; }
                    }
                }
                /* the back: none against an arm */
                if (face == 1 && ((b->arm[0] > 0.0f && x0 < m->x0 + b->armW + 0.3f) || (b->arm[1] > 0.0f && x1 > m->x1 - b->armW - 0.3f))) continue;
                if (x1 - x0 < 1.0f) continue;
                /* HM9a2a: a facet's stacks cut back to its face's run, at the face and at the balcony's own depth (in or out),
                 * 0.15 m clear of the mitre */
                if (b->facet) {
                    const float zw = face ? m->z1 : m->z0, zo = zw + (face ? 1.0f : -1.0f) * (carved ? -D : D);
                    for (int w = 0; w < 2; ++w) {
                        double ra, re;
                        home_block_run(g, w ? zo : zw, &ra, &re);
                        x0 = fmaxf(x0, (float)ra + 0.15f); x1 = fminf(x1, (float)re - 0.15f);
                    }
                    if (x1 - x0 < 1.0f) continue;
                }
                HBlkBalc *o = &out[n++];
                o->x0 = x0; o->x1 = x1; o->i0 = (uint8_t)i0; o->i1 = (uint8_t)i1; o->unit = (uint8_t)u;
                o->corner = (uint8_t)(turn ? (endSide ? 2u : 1u) : 0u);
            }
        }
    }
    return n;
}

/* HM9a2a: the main's run at depth z: each joined end's mitre through the long face's corner, cutting the short face */
void home_block_run(const HGraph *g, double z, double *x0, double *x1) {
    const HBlock *b = &g->bk;
    if (!g->nvol) { *x0 = 0.0; *x1 = 0.0; return; }
    const HVol *m = &g->vol[0];
    const double c = b->mitBack ? m->z1 - z : z - m->z0;   /* (in from the long face) */
    *x0 = m->x0 + b->mit[0] * c;
    *x1 = m->x1 - b->mit[1] * c;
}
int home_block_in_run(const HGraph *g, double z, double x0, double x1, double in) {
    if (!g->bk.facet) return 1;
    double a, e;
    home_block_run(g, z, &a, &e);
    return x0 >= a + in - 1e-6 && x1 <= e - in + 1e-6;
}

/* HM9a1: the crown's plant room over sections u0..u1-1 (a run as tall): from the first core to the last, each overrun's 0.6 m
 * round, half the roof's depth less 1.2 m either side at most 3 m; a point's out to the end wall over its shaft */
int home_block_crown(const HGraph *g, int u0, int u1, double *x0, double *z0, double *x1, double *z1) {
    const HBlock *b = &g->bk;
    if (!b->crown || !g->nvol || u1 <= u0) return 0;
    const HVol *m = &g->vol[0];
    const int top = b->secS[u0];
    const double zt = b->setback > 0.0f && top - 1 >= b->setFrom ? m->z1 - b->setback * (top - b->setFrom) : m->z1;
    const double hw = 0.5 * home_block_core_w(b) + 0.6, zc = 0.5 * (m->z0 + zt), hd = fmin(3.0, 0.5 * (zt - m->z0) - 1.2);
    *x0 = fmax(m->x0 + 0.6, b->cx[u0] - hw);
    *x1 = fmin(m->x1 - 0.6, b->cx[u1 - 1] + hw);
    if (b->form == BRF_POINT) { if (b->shaftEnd) *x1 = m->x1; else *x0 = m->x0; }
    *z0 = zc - hd; *z1 = zc + hd;
    return hd > 1.0 && *x1 - *x0 > 2.0;
}

/* HM9a1: a slab on pilotis' piers along x (the shell's, the rules', the lamps'): both ends cantilevered cant past the first and
 * last, the spans between even and at most pierPitch; their x into xs (up to max), the last's into *last; how many */
int home_block_piers(const HGraph *g, float *xs, int max, float *last) {
    const HBlock *b = &g->bk;
    if (!g->nvol || b->pierPitch <= 0.1f) { if (last) *last = 0.0f; return 0; }
    const HVol *m = &g->vol[0];
    const float c = fminf(b->cant, 0.3f * (m->x1 - m->x0)), span = m->x1 - m->x0 - 2.0f * c;
    const int ns = span > 0.1f ? (int)ceilf(span / b->pierPitch - 1e-3f) : 0;
    const int n = ns + 1;
    for (int q = 0; q < n && xs; ++q) if (q < max) xs[q] = m->x0 + c + (ns ? span * (float)q / (float)ns : 0.0f);
    if (last) *last = m->x0 + c + (ns ? span : 0.0f);
    return n;
}

/* ---------------------------------------------------------------------------
 * The rules (section 13.5's block rows, 13.8's doors and paths)
 * ------------------------------------------------------------------------- */

static int reject(BLog *log, const char *tag, const char *fmt, double a, double b) {
    blog_printf(log, "  rejected %s: ", tag);
    blog_printf(log, fmt, a, b);
    blog_printf(log, "\n");
    return 0;
}

int home_block_validate(const HGraph *g, BLog *log) {
    const HBlock *b = &g->bk;
    int ok = 1;
    if (g->nunit < 1 || g->nvol < 1) return reject(log, "fit", "%g units, %g volumes", g->nunit, g->nvol);
    const HVol *m = &g->vol[0];
    const float depth = m->z1 - m->z0;
    if (depth > BLK_DEPTH_MAX + 1e-3f) ok = reject(log, "depth", "%.1f m deep (at most %.0f)", depth, BLK_DEPTH_MAX);
    const int across = b->storeys >= 5 ? 4 : 3;
    if (depth < (float)across * b->bay - 1e-3f) ok = reject(log, "bays", "%.1f bays across (at least %.0f)", depth / b->bay, across);
    for (int e = 0; e < 2; ++e)
        if (b->arm[e] > 0.0f && b->armW < (float)across * b->bay - 1e-3f) ok = reject(log, "bays", "an arm %.1f bays across (at least %.0f)", b->armW / b->bay, across);
    /* escape: the cores' spacing, an end's reach to its core */
    const float most = g->arch == HOME_APARTMENT ? CORE_MAX_APT : CORE_MAX_FLATS;
    for (int u = 1; u < g->nunit; ++u)
        if (b->cx[u] - b->cx[u - 1] > most + 1e-3f) ok = reject(log, "cores", "%.1f m between cores (at most %.0f)", b->cx[u] - b->cx[u - 1], most);
    if (b->cx[0] - m->x0 > 0.5f * most + 1e-3f) ok = reject(log, "cores", "an end %.1f m from its core (at most %.0f)", b->cx[0] - m->x0, 0.5 * most);
    if (m->x1 - b->cx[g->nunit - 1] > 0.5f * most + 1e-3f) ok = reject(log, "cores", "an end %.1f m from its core (at most %.0f)", m->x1 - b->cx[g->nunit - 1], 0.5 * most);
    if (b->storeys >= 5 && !b->lift) ok = reject(log, "lift", "%g storeys without a lift", b->storeys, 0);
    if (b->lift && home_block_core_w(b) < BLK_CORE_MIN - 1e-3f) ok = reject(log, "core", "a core %.1f m wide (at least %.1f)", home_block_core_w(b), BLK_CORE_MIN);
    if (b->storeys > 6) {
        const int linked = (b->access == BLKA_GALLERY || b->access == BLKA_DECK) && g->nunit >= 2;
        const int escape = b->access == BLKA_LANDINGS || b->access == BLKA_DIAGONAL;
        if (!linked && !escape && !b->scissor) ok = reject(log, "stairs", "%g storeys with one stair a flat", b->storeys, 0);
    }
    /* each core's flats: two bays at least either side */
    for (int u = 0; u < g->nunit; ++u) {
        const HUnit *un = &g->unit[u];
        const float cw = home_block_core_w(b), l = b->cx[u] - 0.5f * cw - fmaxf(un->x0, m->x0), r = fminf(un->x1, m->x1) - (b->cx[u] + 0.5f * cw);
        if (fminf(l, r) < 2.0f * b->bay - 0.05f) ok = reject(log, "flats", "a core with %.1f bays of flats beside it (at least %.0f)", fminf(l, r) / b->bay, 2);
    }
    /* every volume inside the plot; the forecourt and the back */
    const float X0 = g->unit[0].x0, X1 = g->unit[g->nunit - 1].x1, D = g->unit[0].depth;
    for (int i = 0; i < g->nvol; ++i) {
        const HVol *v = &g->vol[i];
        const float pe = v->role == HV_WING && v->kind == HWING_PODIUM ? b->podE : 0.0f;   /* (HM9a2a: round its ends, the line's gap) */
        if (v->x0 < X0 - pe - 1e-3f || v->x1 > X1 + pe + 1e-3f || v->z0 < 0.4f || v->z1 > D - BLK_BACK_MIN + 1e-3f)
            ok = reject(log, "fit", "a volume leaves its plot (x %.1f .. )", v->x0, v->x1);
        for (int j = i + 1; j < g->nvol; ++j) {
            const HVol *w = &g->vol[j];
            if ((v->role == HV_WING && v->kind == HWING_PODIUM) || (w->role == HV_WING && w->kind == HWING_PODIUM)) continue;   /* (HM9a1: under the rest) */
            if (v->x0 < w->x1 - 0.01f && w->x0 < v->x1 - 0.01f && v->z0 < w->z1 - 0.01f && w->z0 < v->z1 - 0.01f)
                ok = reject(log, "overlap", "volumes %g and %g overlap", i, j);
        }
    }
    if (m->z0 < BLK_FRONT_MIN - 1e-3f) ok = reject(log, "front", "a forecourt %.1f m deep (at least %.0f)", m->z0, BLK_FRONT_MIN);
    /* HM9a1: section 13.6's (the plan's "HM9a1") */
    if (b->brut) {
        if (home_block_floor(g, b->storeys) > BLK_HEIGHT_DEPTH * depth + 1e-3f)
            ok = reject(log, "height", "%.1f m tall on a %.1f m depth (at most six times)", home_block_floor(g, b->storeys), depth);
        for (int u = 0; u < g->nunit; ++u) {
            if (b->secS[u] < 5 || b->secS[u] > b->storeys) ok = reject(log, "wing", "a wing of %g storeys (of %g)", b->secS[u], b->storeys);
            if (u > 0 && abs((int)b->secS[u] - (int)b->secS[u - 1]) > BLK_STEP_MAX)
                ok = reject(log, "step", "a step of %g storeys (at most %g)", abs((int)b->secS[u] - (int)b->secS[u - 1]), BLK_STEP_MAX);
        }
        if (b->form == BRF_DECK && b->access == BLKA_DECK && m->x1 - m->x0 > BLK_DECK_RUN + 1e-3f) ok = reject(log, "run", "a deck slab %.1f m long (at most %.0f)", m->x1 - m->x0, BLK_DECK_RUN);
        if (b->form == BRF_PILOTIS) {
            float xs[32];
            const int npr = home_block_piers(g, xs, 32, NULL);
            for (int q = 1; q < npr && q < 32; ++q)
                if (xs[q] - xs[q - 1] > BLK_PIER_SPAN + 1e-3f) ok = reject(log, "piers", "piers %.1f m apart (at most %.0f)", xs[q] - xs[q - 1], BLK_PIER_SPAN);
            if (b->cant > BLK_CANTILEVER + 1e-3f) ok = reject(log, "cantilever", "an end %.1f m past its pier (at most %.1f)", b->cant, BLK_CANTILEVER);
            float last;
            const int np = home_block_piers(g, NULL, 0, &last);
            if (np < 2) ok = reject(log, "piers", "%g piers along the slab", np, 0);
            else if (m->x1 - last > BLK_CANTILEVER + 1e-3f) ok = reject(log, "cantilever", "the far end %.1f m past its pier (at most %.1f)", m->x1 - last, BLK_CANTILEVER);
        }
        if (b->form == BRF_TERRACE && depth - b->setback * (float)(b->storeys - b->setFrom) < BLK_TERRACE_TOP - 0.05f)
            ok = reject(log, "terrace", "%.1f m left at the top (at least %.1f)", depth - b->setback * (float)(b->storeys - b->setFrom), BLK_TERRACE_TOP);
        if (b->podium && m->z0 - b->podF < 1.0f) ok = reject(log, "podium", "the podium %.1f m short of the street line", m->z0 - b->podF, 0);
        /* HM9b1: a service slab's: its tower (a gap at least 3 m wide from the end wall, the bridges' z within it, its crown within
         * the plot, its top over the roof), 18-26 storeys, every storey within one of a corridor */
        if (b->form == BRF_SERVICE) {
            const HVol *t = NULL;
            for (int i = 1; i < g->nvol; ++i) if (g->vol[i].role == HV_WING && g->vol[i].kind == HWING_SERVICE) t = &g->vol[i];
            if (!t || b->svcK <= 0.0f) ok = reject(log, "svc", "a service slab without its tower", 0, 0);
            else {
                const float gap = b->svcEnd ? t->x0 - m->x1 : m->x0 - t->x1;
                if (gap < 3.0f - 1e-3f) ok = reject(log, "svc", "the tower %.1f m from the end wall (at least %.0f)", gap, 3.0);
                const float bz0 = m->z0 + BLK_SVC_CORR - 0.5f * BLK_SVC_BRIDGE_W, bz1 = bz0 + BLK_SVC_BRIDGE_W;
                if (bz0 < t->z0 + 0.3f - 1e-3f || bz1 > t->z1 - 0.3f + 1e-3f) ok = reject(log, "svc", "the bridges %.1f .. %.1f off the tower's face", bz0, bz1);
                const float co = b->svcEnd ? t->x1 + b->svcOut : t->x0 - b->svcOut;
                if (co < X0 - 1e-3f || co > X1 + 1e-3f) ok = reject(log, "svc", "the crown leaves the plot (x %.1f)", co, 0);
                if (t->top < m->top + 2.0f) ok = reject(log, "svc", "the tower %.1f m over the parapet", t->top - m->top, 0);
                /* HM9b2: Genex's drum clear of the end wall by 1 m and inside the street line; its shaft square */
                if (b->svcGenex) {
                    if (gap - b->svcOut < 1.0f - 1e-3f) ok = reject(log, "svc", "the drum %.1f m from the end wall (at least 1)", gap - b->svcOut, 0);
                    if (t->z0 - b->svcOut < -1e-3f) ok = reject(log, "svc", "the drum %.1f m past the street line", b->svcOut - t->z0, 0);
                    if (fabsf((t->x1 - t->x0) - (t->z1 - t->z0)) > 1e-3f) ok = reject(log, "svc", "the round shaft %.1f by %.1f", t->x1 - t->x0, t->z1 - t->z0);
                }
            }
            if (b->storeys < BLK_SVC_MIN - 1 || b->storeys > BLK_MAX_STOREYS) ok = reject(log, "svc", "%g storeys (%g-26)", b->storeys, BLK_SVC_MIN);
            if (b->storeys % 3 == 2) ok = reject(log, "corridor", "%g storeys: the top two over the last corridor", b->storeys, 0);
        }
        /* HM9a2a: a facet's mitres (each half-angle at most 30 degrees), every core whole on its short face and the gallery's
         * edge (its lobby, its stair's windows), the short face at least a core and a bay long */
        if (b->facet) {
            const float cw = home_block_core_w(b);
            for (int e = 0; e < 2; ++e)
                if (b->mit[e] > 0.5774f + 1e-4f) ok = reject(log, "mitre", "end %g mitred at %.0f degrees (at most 30)", e, atan(b->mit[e]) * 57.29578);
            const float zs = b->mitBack ? m->z0 : m->z1, zg = b->mitBack ? m->z0 - (b->access == BLKA_GALLERY ? b->galW : 0.0f) : zs;
            for (int u = 0; u < g->nunit; ++u)
                if (!home_block_in_run(g, zs, b->cx[u] - 0.5f * cw, b->cx[u] + 0.5f * cw, 0.3) ||
                    !home_block_in_run(g, zg, b->cx[u] - 0.5f * cw, b->cx[u] + 0.5f * cw, 0.3))
                    ok = reject(log, "mitre", "core %g cut by a mitre (x %.1f)", u, b->cx[u]);
            double ra, re;
            home_block_run(g, zs, &ra, &re);
            if (re - ra < cw + b->bay - 1e-3) ok = reject(log, "mitre", "the short face %.1f m long (at least %.1f)", re - ra, cw + b->bay);
            /* HM9a2b: a ring's gate clear of the cores, a bay of flats between */
            for (int u = 0; u < g->nunit && b->gateK; ++u)
                if (home_block_in_gate(b, b->cx[u] - 0.5f * cw - b->bay + 0.01f, b->cx[u] + 0.5f * cw + b->bay - 0.01f, 0))
                    ok = reject(log, "gate", "core %g beside the gate (x %.1f)", u, b->cx[u]);
            if (b->gateK && (b->gateX0 < m->x0 + b->bay - 1e-3f || b->gateX1 > m->x1 - b->bay + 1e-3f))
                ok = reject(log, "gate", "the gate %.1f .. %.1f at the side's end", b->gateX0, b->gateX1);
        }
    }
    if (b->access == BLKA_DIAGONAL)
        for (int u = 0; u < g->nunit; ++u) {
            float a, e;
            home_block_zigzag(g, u, &a, &e);
            if (a < fmaxf(g->unit[u].x0, m->x0) + 0.3f - 1e-3f || e > fminf(g->unit[u].x1, m->x1) - 0.3f + 1e-3f)
                ok = reject(log, "stair", "core %g's stair runs out of its section (to %.1f)", u, e);
            if (m->z0 - 0.05f - home_block_zig_out(b) < 0.99f)
                ok = reject(log, "stair", "a stair %.1f m short of the street line", m->z0 - 0.05f - home_block_zig_out(b), 0);
        }
    if ((b->access == BLKA_GALLERY || b->access == BLKA_DECK) && m->z0 - b->galW < 0.99f)
        ok = reject(log, "gallery", "a gallery %.1f m short of the street line", m->z0 - b->galW, 0);
    /* a lobby door a core, wide enough, its path to the street crossing nothing (S1's towers are open at their foot) */
    for (int u = 0; u < g->nunit; ++u) {
        const int di = g->unit[u].door;
        if (di < 0) { ok = reject(log, "door", "core %g has no door", u, 0); continue; }
        const HDoor *d = &g->door[di];
        if (d->width < DOOR_MIN - 1e-3f) ok = reject(log, "door", "a door %.2f m wide (at least %.1f)", d->width, DOOR_MIN);
        if (d->side != HSIDE_S) ok = reject(log, "door", "a door not on the street side", 0, 0);
        if (d->path < 0 && b->facet) continue;   /* (HM9a2a: on its chain's court, the estate's paving) */
        if (d->path < 0) { ok = reject(log, "path", "door %g has no path", di, 0); continue; }
        const HSite *p = &g->site[d->path];
        for (int i = 0; i < g->nvol; ++i) {
            const HVol *v = &g->vol[i];
            if (v->role == HV_WING && v->kind == HWING_STAIR && b->access == BLKA_TOWER) continue;
            if (p->x0 < v->x1 - 0.01f && v->x0 < p->x1 - 0.01f && p->z0 < v->z1 - 0.01f && v->z0 < p->z1 - 0.01f)
                ok = reject(log, "path", "door %g's path crosses volume %g", di, i);
        }
    }
    /* HM8b1: the balconies (section 13.5: projecting at most 1.8 m from an apartment block, 2.4 from flats, inside the plot; set
     * in at most BLK_BALC_IN, BLK_BALC_BODY of body behind; clear of the cores, the towers, the arms) */
    if (b->balc != BLKB_NONE) {
        const int carved = home_block_balc_carved(b->balc);
        if (carved) {
            if (b->balcD > BLK_BALC_IN + 1e-3f) ok = reject(log, "balc-deep", "set %.1f m in (at most %.1f)", b->balcD, BLK_BALC_IN);
            if (depth - b->balcD * (b->balcFace == 3 ? 2.0f : 1.0f) < BLK_BALC_BODY - 1e-3f) ok = reject(log, "balc-deep", "%.1f m of body behind (at least %.0f)", depth - b->balcD, BLK_BALC_BODY);
        } else {
            const float most = g->arch == HOME_APARTMENT ? BLK_BALC_OUT_APT : BLK_BALC_OUT_FLATS;
            if (b->balcD > most + 1e-3f) ok = reject(log, "balc-deep", "%.1f m out (at most %.1f)", b->balcD, most);
            if ((b->balcFace & 1u) && m->z0 - b->balcD < 1.0f - 1e-3f) ok = reject(log, "balc-plot", "%.1f m short of the street line", m->z0 - b->balcD, 0);
            if ((b->balcFace & 2u) && m->z1 + b->balcD > D - 1.0f + 1e-3f) ok = reject(log, "balc-plot", "%.1f m short of the back", D - m->z1 - b->balcD, 0);
        }
        HBlkBalc bl[BLK_BALC_MAX];
        const float cw = home_block_core_w(b);
        for (int f = 0; f < 2; ++f) {
            const int nbl = home_block_balconies(g, f, bl, BLK_BALC_MAX);
            for (int i = 0; i < nbl; ++i) {
                for (int u = 0; u < g->nunit; ++u)
                    if (bl[i].x0 < b->cx[u] + 0.5f * cw - 0.01f && b->cx[u] - 0.5f * cw + 0.01f < bl[i].x1)
                        ok = reject(log, "balc-core", "a balcony over core %g (x %.1f)", u, bl[i].x0);
                if (f == 0 && !carved)
                    for (int vi = 1; vi < g->nvol; ++vi) {
                        const HVol *v = &g->vol[vi];
                        if (v->role == HV_WING && v->kind == HWING_STAIR && v->z1 <= m->z0 + 0.01f && bl[i].x0 < v->x1 + 0.05f && v->x0 - 0.05f < bl[i].x1)
                            ok = reject(log, "balc-core", "a balcony against a stair tower (x %.1f)", bl[i].x0, 0);
                    }
            }
        }
    }
    return ok;
}

/* ---------------------------------------------------------------------------
 * The driver (section 13.10)
 * ------------------------------------------------------------------------- */

void home_block_build(const HomePlot *row, int n, float affluence, int first, HGraph *g, BLog *log) {
    BCtx c;
    memset(&c, 0, sizeof(c));
    c.g = g; c.log = log; c.P = row;
    if (n <= 0) { memset(g, 0, sizeof(*g)); g->empty = 1; return; }
    c.own = row[0].facet ? row[0].chain : row[0].seed;   /* (HM9a2a: a chain's facets choose alike, so their joints meet) */
    c.scheme = row[0].scheme ? row[0].scheme : hash_combine(row[0].road, (uint32_t)row[0].arch);
    blog_printf(log, "block %08x: %s, %d section%s, %.1f m by %.1f, forecourt %.1f, %d storeys\n", row[0].seed,
                row[0].arch == HOME_APARTMENT ? "apartments" : row[0].arch == HOME_BRUTALIST ? "brutalist" : "flats", n, n == 1 ? "" : "s", row[n - 1].u1 - row[0].u0,
                row[0].depth, row[0].front, row[0].storeys);
    for (int level = first < 0 ? 0 : first; level <= 3; ++level) {
        c.level = level < 3 ? level : 2;
        init_graph(&c, row, n, affluence);
        choose(&c);
        if (level == 3) {   /* the simplest: walk-up, a rectangle, the least depth across */
            HBlock *b = &g->bk;
            b->access = BLKA_WALKUP; b->ground = BLKG_FLATS; b->groundH = g->storeyH; b->plan = BLKP_RECT;
            b->hoods = BLKH_NONE; b->plant = 0;
            b->scissor = b->storeys > 6;
            b->podium = 0; b->crown = 0; b->balc = BLKB_NONE; b->balcFace = 0; b->setback = 0.0f;
            if (b->brut && b->form != BRF_POINT && b->form != BRF_HORSESHOE && b->form != BRF_RING && b->form != BRF_SERVICE) b->form = BRF_DECK;   /* (a point keeps its shaft's bay; HM9b1: a service slab its tower's room) */
            if (b->facet) { b->access = b->form == BRF_RING ? BLKA_DECK : BLKA_GALLERY; b->depth = c.P[0].body > 1.0f ? c.P[0].body : b->depth; b->tower = 0; }   /* (HM9a2a: the chain's) */
            for (int u = 0; u < HG_MAX_UNITS; ++u) b->secS[u] = b->storeys;
            if (!b->facet) b->depth = fmaxf(10.0f, (float)(b->storeys >= 5 ? 4 : 3) * b->bay);
        }
        repair(&c);
        lay(&c);
        if (g->bk.brut) blog_printf(log, " level %d: brutalist %s%s%s\n", level, home_block_form_name(g->bk.form), g->bk.podium ? ", podium" : "", g->bk.crown ? ", crown" : "");
        blog_printf(log, " level %d: %s, %s, %s ground, %s, %.1f m deep, %d storeys%s%s\n", level, home_block_plan_name(g->bk.plan),
                    home_block_access_name(g->bk.access), home_block_ground_name(g->bk.ground), home_block_finish_name(g->bk.finish),
                    g->bk.depth, g->bk.storeys, g->bk.lift ? ", lifts" : "", g->bk.scissor ? ", scissor stairs" : "");
        if (home_block_validate(g, log)) {
            g->level = (uint8_t)level;
            g->attempts = level - (first < 0 ? 0 : first) + 1;
            blog_printf(log, " accepted at level %d: %d volumes, %d doors, %d repairs\n", level, g->nvol, g->ndoor, g->repairs);
            return;
        }
        blog_printf(log, "  reject: retrying at level %d\n", level + 1);
    }
    blog_printf(log, " no block: the plot is left open ground\n");
    const int nu = g->nunit;
    memset(g, 0, sizeof(*g));
    g->seed = row[0].seed; g->arch = row[0].arch; g->style = row[0].style; g->region = row[0].region;
    g->nunit = nu; g->empty = 1; g->attempts = 4; g->level = 3; g->affluence = affluence;
}

/* ---------------------------------------------------------------------------
 * The finish (home_shell.c home_finish asks): the block's walls, its decks, its frames (white mostly, grey or black
 * aluminium), the lobbies' doors (steel: grey, black, a council blue or red), the shops' shutters
 * ------------------------------------------------------------------------- */

void home_block_finish(const HGraph *g, int u, HFinish *f) {
    const HBlock *b = &g->bk;
    memset(f, 0, sizeof(*f));
    (void)u;
    f->wall = b->fin; f->wallCol = b->col;
    f->roof = b->roofFin; f->roofCol = 0;
    f->flat = b->roofFin; f->flatCol = (uint8_t)(hash_combine(b->look, 0xB1F5u) & 1u);   /* (HM9a2a: the look's) */
    f->stack = b->fin; f->stackCol = b->col;
    const float t = hash_float(hash_combine(b->look, 0xB1F6u));
    f->trimCol = t < 0.6f ? 0 : t < 0.85f ? 4 : 2;
    const float d = hash_float(hash_combine(b->look, 0xB1F7u));
    f->doorCol = d < 0.35f ? 7 : d < 0.6f ? 4 : d < 0.8f ? 1 : 0;
    static const uint8_t SHUTTER[3] = { 2, 5, 10 };
    f->garageCol = SHUTTER[hash_combine(b->look, 0xB1F8u) % 3u];
    f->glazing = HG_CASEMENT;
    f->step = HST_CONCRETE;
    f->winW = b->winW; f->winH = b->head - b->sill;
    f->zoneFin = 255; f->frontFin = 255;
}

/* A block's upkeep: the block's whole (its landlord's, not each flat's): mostly kept, some tired, a few run-down, a touch
 * worse than the houses' (nobody owns its stair) */
int home_block_upkeep(const HGraph *g) {
    const float kept = 0.40f + 0.35f * g->affluence, r = hash_float(hash_combine(g->bk.look ? g->bk.look : g->seed, 0xB1C4u));
    return r < kept ? HK_KEPT : r < kept + (1.0f - kept) * 0.7f ? HK_TIRED : HK_RUNDOWN;
}
