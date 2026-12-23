#include "home_char_internal.h"
#include "pmodel_retrofit.h"
#include "pmodel_region.h"
#include <math.h>
#include <string.h>

/* ===========================================================================
 * The shared retrofit kit set down (residential roadmap HM5c1; the kit in
 * pmodel_retrofit.c; the user's concept sheets in
 * docs/reference/international-residential, panel 1 of every sheet).
 *
 * What a megacity's owners bolt onto a house of any age, on every house of a
 * style with a sheet, retrofitted or not (the user, 2026-11-20): tanks and
 * solar on the roof, risers and meters on the walls, a light by the door,
 * plants, and on a flat roof a terrace (railings, a screen, trailing plants,
 * razor wire where people are poorer). Each unit's owner chooses (a row is
 * not built as one here: neighbours differ), by the region's custom, the
 * row's affluence and the unit's upkeep (the profiles below, after the sheets).
 *
 * It runs after the character layer on the same near shell, reading its
 * solids and openings and keeping out of what that layer set down (the
 * occupancy: downpipes, dormers, rooflights, shutters) and out
 * of its own pieces as it goes. Every refusal is a logged repair
 * ("repair char-solar: ...", -tank, -riser, -wall, -terrace).
 * ========================================================================= */

#define PI_D 3.14159265358979323846

static int ch(uint32_t h, uint32_t k, float p) { return hash_float(hash_combine(h, k)) < p; }
static float fr(uint32_t h, uint32_t k) { return hash_float(hash_combine(h, k)); }
static double clampd(double x, double a, double b) { return x < a ? a : x > b ? b : x; }

int home_retrofit_style(int s) {
    switch (s) {
    case HS_MODERN: return 0;   /* no sheet (HM5n3a: North America's five have theirs) */
    default: return s >= 0 && s < HS_COUNT;
    }
}

/* ---------------------------------------------------------------------------
 * The profiles: what each region's sheets show on their houses, as chances at middling affluence
 * ------------------------------------------------------------------------- */

typedef struct RProf {
    float solar, canopy, ridge;     /* solar at all; on a flat roof a canopy; on a pitched one a frame over the ridge (else
                                       panels on the slope) */
    float tanks, stand, steel;      /* tanks; on a tall stand; steel, not black plastic */
    float stand0, stand1;           /* a stand's height */
    float risers, copper;           /* pipes up the walls; copper, not steel */
    float meter, bank;              /* a meter box; a bank of two to four */
    float light, lantern, pair;     /* a light by the door; a lantern, not a bulkhead; one each side */
    float led;                      /* LED strips under the eaves or a slab's edge */
    float aerial, cross;            /* an aerial; the old cross one */
    float vine, bloom;              /* climbing plants; their flowering share */
    float trail, rail, breeze;      /* a flat roof's terrace: plants over its parapet, railings, a breeze-block screen */
    float gate, razor;              /* a security gate over the door; razor wire on the parapet */
} RProf;

static void profile(const HGraph *g, int u, const HCharSet *cs, RProf *P) {
    memset(P, 0, sizeof(*P));
    P->stand0 = 1.5f; P->stand1 = 3.0f; P->copper = 0.5f; P->bloom = 0.3f;
    /* the style's region (a style is its region's custom: a forced style keeps its own, home_lab's and the captures') */
    switch (home_style_region(g->style)) {
    case PLAN_REGION_UK:    /* the Victorian, Georgian, inter-war and council sheets: panels on the slopes, a black tank by the
                               stack, copper risers, a lantern, the old cross aerials, climbing plants up the front */
        P->solar = 0.6f; P->canopy = 0.6f; P->ridge = 0.3f; P->tanks = 0.55f; P->steel = 0.35f;
        P->risers = 0.7f; P->copper = 0.6f; P->meter = 0.9f; P->light = 0.85f; P->lantern = 0.6f; P->pair = 0.15f;
        P->led = 0.3f; P->aerial = 0.65f; P->cross = 0.5f; P->vine = 0.5f; P->bloom = 0.25f;
        P->trail = 0.3f; P->rail = 0.4f; P->breeze = 0.1f;
        break;
    case PLAN_REGION_NA:    /* the brownstone sheet: roof terraces, steel tanks, lanterns at the stoop, pots up it */
        P->solar = 0.55f; P->canopy = 0.7f; P->ridge = 0.2f; P->tanks = 0.6f; P->steel = 0.6f;
        P->risers = 0.6f; P->meter = 0.8f; P->light = 0.85f; P->lantern = 0.7f; P->pair = 0.4f;
        P->led = 0.35f; P->aerial = 0.3f; P->cross = 0.3f; P->vine = 0.5f;
        P->trail = 0.35f; P->rail = 0.6f; P->breeze = 0.15f; P->gate = 0.05f;
        break;
    case PLAN_REGION_SEU:   /* bougainvillea, terraces, tanks */
        P->solar = 0.6f; P->canopy = 0.6f; P->ridge = 0.2f; P->tanks = 0.6f; P->steel = 0.4f;
        P->risers = 0.6f; P->meter = 0.9f; P->light = 0.8f; P->lantern = 0.6f; P->pair = 0.2f;
        P->led = 0.35f; P->aerial = 0.4f; P->cross = 0.2f; P->vine = 0.6f; P->bloom = 0.45f;
        P->trail = 0.45f; P->rail = 0.5f; P->breeze = 0.2f; P->gate = 0.1f;
        break;
    case PLAN_REGION_EAS:   /* Japan's meters, bulkheads and potted plants on the step; China's and Korea's tanks */
        P->solar = 0.45f; P->canopy = 0.5f; P->ridge = 0.1f; P->tanks = g->style == HS_JAPAN ? 0.1f : 0.7f; P->steel = 0.6f;
        P->risers = 0.6f; P->copper = 0.3f; P->meter = 1.0f; P->bank = g->style == HS_JAPAN ? 0.3f : 0.2f;
        P->light = 0.85f; P->lantern = 0.15f; P->led = 0.3f; P->aerial = 0.45f; P->cross = 0.1f;
        P->vine = 0.35f; P->trail = 0.35f; P->rail = 0.6f; P->breeze = 0.15f; P->gate = 0.15f;
        break;
    case PLAN_REGION_SEA:   /* the shophouse and link house sheets: canopies, tanks, copper risers, plants everywhere */
        P->solar = 0.6f; P->canopy = 0.75f; P->ridge = 0.25f; P->tanks = 0.8f; P->steel = 0.4f;
        P->risers = 0.8f; P->copper = 0.7f; P->meter = 1.0f; P->bank = 0.2f; P->light = 0.75f; P->lantern = 0.3f;
        P->led = 0.45f; P->aerial = 0.3f; P->cross = 0.1f; P->vine = 0.6f; P->bloom = 0.25f;
        P->trail = 0.6f; P->rail = 0.7f; P->breeze = 0.4f; P->gate = 0.35f;
        break;
    case PLAN_REGION_SAS:   /* the RCC and bungalow sheets: black tanks on every roof, banks of meters, steel risers */
        P->solar = 0.5f; P->canopy = 0.7f; P->ridge = 0.1f; P->tanks = 0.95f; P->stand = 0.35f; P->steel = 0.1f;
        P->stand0 = 0.8f; P->stand1 = 1.8f; P->risers = 0.9f; P->copper = 0.35f; P->meter = 1.0f; P->bank = 0.55f;
        P->light = 0.7f; P->lantern = 0.15f; P->led = 0.4f; P->aerial = 0.55f; P->cross = 0.3f;
        P->vine = 0.5f; P->bloom = 0.5f;
        P->trail = 0.45f; P->rail = 0.8f; P->breeze = 0.5f; P->gate = 0.55f; P->razor = 0.1f;
        break;
    case PLAN_REGION_MENA:  /* the villa and courtyard sheets: tanks on low stands, canopies, lanterns, bougainvillea */
        P->solar = 0.6f; P->canopy = 0.75f; P->tanks = 0.9f; P->stand = 0.3f; P->steel = 0.2f; P->stand0 = 0.6f; P->stand1 = 1.2f;
        P->risers = 0.6f; P->meter = 0.9f; P->light = 0.85f; P->lantern = 0.75f; P->pair = 0.5f;
        P->led = 0.45f; P->aerial = 0.45f; P->cross = 0.2f; P->vine = 0.5f; P->bloom = 0.6f;
        P->trail = 0.4f; P->rail = 0.4f; P->breeze = 0.6f; P->gate = 0.2f;
        break;
    case PLAN_REGION_SSA:   /* the block and compound sheets: tanks on tall steel stands, a bare bulkhead, gates, razor wire */
        P->solar = 0.4f; P->canopy = 0.5f; P->ridge = 0.1f; P->tanks = 0.9f; P->stand = 0.6f; P->steel = 0.05f;
        P->stand0 = 2.5f; P->stand1 = 4.5f; P->risers = 0.5f; P->copper = 0.2f; P->meter = 0.9f;
        P->light = 0.8f; P->lantern = 0.05f; P->led = 0.1f; P->aerial = 0.3f; P->cross = 0.2f;
        P->vine = 0.3f; P->trail = 0.2f; P->rail = 0.4f; P->breeze = 0.6f;
        P->gate = 0.6f; P->razor = 0.4f;
        break;
    case PLAN_REGION_LAT:   /* the self-built and colonial sheets: a black tank and a canopy on every flat roof, railings */
        P->solar = 0.6f; P->canopy = 0.8f; P->ridge = 0.15f; P->tanks = 0.95f; P->stand = 0.25f; P->steel = 0.05f;
        P->stand0 = 1.0f; P->stand1 = 2.0f; P->risers = 0.7f; P->copper = 0.4f; P->meter = 1.0f; P->bank = 0.15f;
        P->light = 0.7f; P->lantern = 0.3f; P->led = 0.4f; P->aerial = 0.4f; P->cross = 0.2f;
        P->vine = 0.5f; P->bloom = 0.35f;
        P->trail = 0.5f; P->rail = 0.8f; P->breeze = 0.5f; P->gate = 0.5f; P->razor = 0.2f;
        break;
    default: break;
    }
    /* style: a Georgian or a brownstone front pairs its lanterns; a council house's is a bulkhead */
    if (g->style == HS_GEORGIAN || g->style == HS_ROWHOUSE) { P->lantern = 0.85f; P->pair = 0.45f; }
    if (g->style == HS_TENEMENT) { P->lantern = 0.7f; P->pair = 0.3f; }   /* HM5d2: a lamp at the close's mouth */
    if (g->style == HS_POSTWAR) { P->lantern = 0.15f; P->vine *= 0.6f; }
    /* HM5n3a: North America's five sheets, panels 1-6: steel tanks and risers on every house; the rest by style */
    switch (g->style) {
    case HS_CRAFTSMAN:   /* tanks on a frame behind the ridge, panels on a side slope, copper risers, a terrace on a flat part */
        P->solar = 0.55f; P->canopy = 0.7f; P->ridge = 0.2f; P->tanks = 0.85f; P->steel = 0.85f; P->stand = 0.2f;
        P->risers = 0.75f; P->copper = 0.55f; P->meter = 0.9f; P->lantern = 0.8f; P->pair = 0.2f; P->led = 0.35f;
        P->aerial = 0.5f; P->cross = 0.15f; P->vine = 0.45f; P->trail = 0.5f; P->rail = 0.6f; P->breeze = 0.2f;
        P->gate = 0.0f;
        break;
    case HS_MIDCENTURY:  /* plant and tanks over the flat roofs, a terrace under a canopy (2, 6), trailing plants over the fascia (5) */
        P->solar = 0.6f; P->canopy = 0.8f; P->tanks = 0.9f; P->steel = 0.85f; P->risers = 0.6f; P->meter = 0.9f;
        P->light = 0.8f; P->lantern = 0.25f; P->led = 0.55f; P->aerial = 0.35f; P->cross = 0.0f; P->vine = 0.35f;
        P->trail = 0.55f; P->rail = 0.7f; P->breeze = 0.35f; P->gate = 0.0f;
        break;
    case HS_BUILDERCOLONIAL:   /* a steel tank on the rear slope, panels on the front (1, 5), risers down a side wall, vines (2, 4) */
        P->solar = 0.6f; P->canopy = 0.6f; P->ridge = 0.1f; P->tanks = 0.8f; P->steel = 0.9f; P->risers = 0.65f;
        P->meter = 0.9f; P->lantern = 0.85f; P->pair = 0.5f; P->led = 0.3f; P->aerial = 0.35f; P->cross = 0.1f;
        P->vine = 0.55f; P->gate = 0.0f;
        break;
    case HS_SPANISH:     /* tanks, panels on frames (1, 6), weather vanes and aerials, bougainvillea, terracotta pots */
        P->solar = 0.6f; P->canopy = 0.75f; P->ridge = 0.3f; P->tanks = 0.85f; P->steel = 0.7f; P->risers = 0.6f;
        P->meter = 0.85f; P->lantern = 0.9f; P->pair = 0.4f; P->led = 0.3f; P->aerial = 0.6f; P->cross = 0.0f;
        P->vine = 0.6f; P->bloom = 0.65f; P->trail = 0.5f; P->rail = 0.6f; P->breeze = 0.25f;
        P->gate = 0.0f;
        break;
    case HS_TRIPLEDECKER:   /* tanks over the flat roofs, a solar canopy (4, 6), a bank of meters (a flat a floor), risers */
        P->solar = 0.5f; P->canopy = 0.8f; P->ridge = 0.15f; P->tanks = 0.85f; P->steel = 0.8f; P->risers = 0.8f;
        P->meter = 1.0f; P->bank = 0.8f; P->light = 0.9f; P->lantern = 0.35f; P->led = 0.3f; P->aerial = 0.5f;
        P->vine = 0.4f; P->trail = 0.35f; P->rail = 0.6f; P->gate = 0.0f;
        break;
    default: break;
    }
    /* (HM5n3a: the iron lanterns HM5n2 set either side of a colonial's or a Spanish door are its light) */
    if (cs->ilantern & 1) P->light = 0.0f;
    /* affluence (0 poor .. 1 rich): solar, canopies, LEDs, lanterns, steel tanks and planting rise with it; gates, razor
     * wire, cheap tanks on stands and the old aerials with poverty; upkeep thins the plants and the lights */
    const float a = (float)clampd(g->affluence, 0.0, 1.0);
    P->solar = fminf(0.95f, P->solar * (0.6f + 0.7f * a));
    P->canopy = fminf(0.95f, P->canopy * (0.7f + 0.5f * a));
    P->led = fminf(0.9f, P->led * (0.4f + 1.2f * a));
    P->lantern = fminf(0.95f, P->lantern * (0.7f + 0.6f * a));
    P->steel = fminf(0.9f, P->steel * (0.6f + 0.9f * a));
    P->gate = fminf(0.9f, P->gate * (1.5f - 1.0f * a));
    P->razor = fminf(0.8f, P->razor * (1.8f - 1.6f * a));
    P->stand = fminf(0.9f, P->stand * (1.3f - 0.6f * a));
    P->cross = fminf(0.9f, P->cross * (1.4f - 0.8f * a));
    const float green = 0.75f + 0.45f * a;
    P->vine *= green; P->trail *= green;
    if (cs->upkeep == HK_TIRED) { P->vine *= 0.85f; P->led *= 0.6f; }
    if (cs->upkeep == HK_RUNDOWN) { P->vine *= 0.6f; P->trail *= 0.5f; P->led *= 0.2f; P->lantern *= 0.4f;
                                    P->gate = fminf(0.9f, P->gate + 0.15f); P->razor = fminf(0.8f, P->razor * 1.5f); }
    /* HM10b2a: the triple-decker's designs keep the kit their panels draw (docs/residential-panels-na.md's [K]): 2 a big steel
     * tank on the roof (its plant box the shell's), 3 the aerials on its drum (home_region.c); no canopy, terrace or LEDs, and
     * no planting this pass (vines, trailing plants) */
    /* (HM10b2b: 4 and 5 a steel tank (4's plant box and solar canopy the design's own), 6 the aircon on its tower the design's) */
    const int dsg = g->style == HS_TRIPLEDECKER ? home_unit_design(g, u) : 0;
    /* HM10b3a: the colonial's 2 and 3 a steel tank (2's on its tower's deck, 3's on the roof by its stack), 2 no solar (its
     * panel's none), no planting this pass */
    const int cdsg = g->style == HS_BUILDERCOLONIAL ? home_unit_design(g, u) : 0;
    if (cdsg == 2 || cdsg == 3) {
        P->tanks = 1.0f; P->steel = 1.0f; P->stand = 0.0f; P->vine = P->trail = 0.0f;
        if (cdsg == 2) P->solar = P->canopy = 0.0f;
    }
    /* (HM10b3b1: 4's tank and aerials on its ridge the design's own (col4_dress); no solar, canopy or planting: its panel's) */
    /* (HM10b3b2: and 5's, its plant box, aerial and solar the design's own (col5_dress)) */
    /* (HM10b3b3: and 6's, its tank on its tower's cap and its pipes the design's own (col6_dress)) */
    if (cdsg == 4 || cdsg == 5 || cdsg == 6) {
        P->tanks = 0.0f; P->stand = 0.0f; P->aerial = P->cross = 0.0f; P->solar = P->canopy = P->ridge = 0.0f; P->vine = P->trail = 0.0f;
    }
    /* HM10b4a1: the craftsman's 2: its tanks, aerial, solar awning and pipe the design's own (home_insert.c cr2_dress); no
     * planting this pass */
    if (g->style == HS_CRAFTSMAN && (home_unit_design(g, u) == 2 || home_unit_design(g, u) == 6)) {   /* (HM10b4a2: and 6: cr6_dress) */
        P->tanks = 0.0f; P->stand = 0.0f; P->aerial = P->cross = 0.0f; P->solar = P->canopy = P->ridge = 0.0f; P->vine = P->trail = 0.0f;
    }
    if (dsg >= 2) {
        P->solar = P->canopy = P->ridge = 0.0f;
        P->tanks = dsg == 2 || dsg == 4 || dsg == 5 ? 1.0f : 0.0f; P->stand = 0.0f; P->steel = 1.0f;
        P->aerial = 0.0f; P->led = 0.0f; P->vine = P->trail = 0.0f; P->rail = P->breeze = 0.0f; P->razor = 0.0f;
    }
}

/* ---------------------------------------------------------------------------
 * Walls
 * ------------------------------------------------------------------------- */

typedef struct Wall {
    double m[2], e[2];   /* outward normal, along it (e = (-m.z, m.x)) */
    double at;           /* m.(x, z) of its face */
    double s0, s1;       /* its run along e */
    double y0, y1;       /* the ground, its top (under the soffit, a slab, or a parapet's coping) */
    int    front;
} Wall;

static void wall_pt(const Wall *w, double s, double y, double out, double p[3]) {
    p[0] = w->m[0] * (w->at + out) + w->e[0] * s;
    p[1] = y;
    p[2] = w->m[1] * (w->at + out) + w->e[1] * s;
}

/* Whether p lies in an opening (a window's, a door's, a recessed porch's): carved out of the wall it is in. */
static int in_opening(const Ctx *C, const double p[3]) {
    for (int i = 0; i < C->ns; ++i) {
        const Solid *s = &C->s[i];
        if (s->neg && hs_in_solid(s, p, 0.0)) return 1;
    }
    return 0;
}

/* HM6c1: a solid standing at p (hs_inside), but not where a void is carved out of it: an arcade, a loggia, a recessed
 * porch (an opening of a room's size: a window's or a door's is the wall's depth), whose air is the street's */
static int solid_at(const Ctx *C, const double p[3]) {
    if (hs_inside(C, p, -1, 0.003) < 0) return 0;
    for (int i = 0; i < C->ns; ++i) {
        const Solid *s = &C->s[i];
        if (!s->neg || s->mx[1] - s->mn[1] < 1.8 || fmin(s->mx[0] - s->mn[0], s->mx[2] - s->mn[2]) < 0.8) continue;
        if (hs_in_solid(s, p, 0.0)) return 0;
    }
    return 1;
}

/* Whether a box on a wall (s0..s1 along it, y0..y1, out to `out`) is clear: on the wall's own run, no window or door's
 * surround within margin, no solid standing in it (a bay, a porch, a wing, a step), the wall behind it all the way, and
 * nothing the kit has set down there. */
/* HM6c1: the windows near s on the wall (hc_window_near's) and the doors by their height: a door (its fanlight, its
 * head) is in the way only up to its top, so a plate can go over it (hc_window_near's doors stand the wall's height) */
static int near_by_height(const DC *d, const Wall *w, double s, double y0, double y1, double margin) {
    const Ctx *C = d->C;
    for (int i = 0; i < C->nwin; ++i) {
        const HsWin *o = &C->win[i];
        if (fabs(o->at - w->at) > 0.05 || o->m[0] * w->m[0] + o->m[1] * w->m[1] < 0.99) continue;
        if (s < o->a0 - margin || s > o->a0 + o->w + margin || o->y1 < y0 || o->y0 > y1) continue;
        return 1;
    }
    if (w->m[1] < -0.7)
        for (int i = 0; i < C->ndoor; ++i) {
            const HsDoor *o = &C->door[i];
            if (fabs(-o->z - w->at) > 0.05) continue;
            const double half = o->porch ? 0.5 * o->w + 0.15 : fmax(0.5 * o->w + 0.15, d->doorHalf[o->unit] + 0.1);
            if (fabs(s - o->x) < half && y0 < fmax(o->y1, d->doorTop[o->unit]) + 0.03) return 1;
        }
    return 0;
}

static int wall_clear_at(const DC *d, const Wall *w, double s0, double s1, double y0, double y1, double out, double margin,
                         int doorsByHeight) {
    if (s0 < w->s0 + 0.05 || s1 > w->s1 - 0.05 || y0 < w->y0 - 0.01 || y1 > w->y1 + 0.01) return 0;
    const double ds = fmax(0.05, fmin(0.2, 0.5 * (s1 - s0)));
    for (double s = s0; s <= s1 + 1e-6; s += ds)
        if (doorsByHeight ? near_by_height(d, w, s, y0, y1, margin) : hc_window_near(d, w->m, w->at, s, y0, y1, margin)) return 0;
    const int ns = (int)fmax(2.0, ceil((s1 - s0) / 0.25) + 1.0), ny = (int)fmax(2.0, ceil((y1 - y0) / 0.3) + 1.0);
    double lo[3] = { 1e30, y0, 1e30 }, hi[3] = { -1e30, y1, -1e30 };
    for (int i = 0; i < ns; ++i) {
        const double s = s0 + (s1 - s0) * i / (ns - 1);
        for (int j = 0; j < ny; ++j) {
            const double y = y0 + (y1 - y0) * j / (ny - 1);
            double p[3];
            wall_pt(w, s, y, 0.5 * out, p);
            if (solid_at(d->C, p)) return 0;
            wall_pt(w, s, y, out, p);
            if (solid_at(d->C, p)) return 0;
            wall_pt(w, s, y, -0.06, p);
            if (hs_inside(d->C, p, -1, 0.0) < 0 || in_opening(d->C, p)) return 0;
        }
        for (int b = 0; b < 2; ++b) {
            double p[3];
            wall_pt(w, s, y0, b ? out : -0.02, p);
            lo[0] = fmin(lo[0], p[0]); hi[0] = fmax(hi[0], p[0]); lo[2] = fmin(lo[2], p[2]); hi[2] = fmax(hi[2], p[2]);
        }
    }
    return hc_free(d, lo, hi);
}

static int wall_clear(const DC *d, const Wall *w, double s0, double s1, double y0, double y1, double out, double margin) {
    return wall_clear_at(d, w, s0, s1, y0, y1, out, margin, 0);
}

static void wall_occupy(DC *d, const Wall *w, double s0, double s1, double y0, double y1, double out) {
    double lo[3] = { 1e30, y0, 1e30 }, hi[3] = { -1e30, y1, -1e30 };
    for (int a = 0; a < 2; ++a)
        for (int b = 0; b < 2; ++b) {
            double p[3];
            wall_pt(w, a ? s1 : s0, y0, b ? out : -0.02, p);
            lo[0] = fmin(lo[0], p[0]); hi[0] = fmax(hi[0], p[0]); lo[2] = fmin(lo[2], p[2]); hi[2] = fmax(hi[2], p[2]);
        }
    hc_occupy(d, lo, hi);
}

/* a frame on the wall at (s, y), facing out */
static void push_on(DC *d, const Wall *w, double s, double y, double out) {
    double p[3];
    wall_pt(w, s, y, out, p);
    hc_push_wall(d, p, w->m[0], w->m[1]);
}

/* The walls of a unit's main (its slice of a row's): not a party wall's cut, not where a roof runs on into its parent. */
static int unit_walls(const DC *d, const HsRoof *hr, Wall *out, int max) {
    const Roof *R = &hr->R;
    HVol own;
    const HVol *v = home_unit_vol(d->g, hr->vol, hr->unit, &own);   /* a unit at its own storeys (HM5e1) */
    int n = 0;
    double top;
    if (R->kind == HR_FLAT) top = (v->parapet == 2 ? v->top : R->E) + hr->dy;
    else top = R->E - SLAB_T + hr->dy;
    for (int e = 0; e < R->W.n && n < max; ++e) {
        if (R->cut[e] || R->role[e] == ER_HIGH || R->role[e] == ER_EXT) continue;
        Wall *w = &out[n];
        w->m[0] = R->W.m[e][0]; w->m[1] = R->W.m[e][1];
        w->e[0] = -w->m[1]; w->e[1] = w->m[0];
        const double *a = R->W.p[e], *b = R->W.p[(e + 1) % R->W.n];
        w->at = w->m[0] * a[0] + w->m[1] * a[1];
        const double sa = w->e[0] * a[0] + w->e[1] * a[1], sb = w->e[0] * b[0] + w->e[1] * b[1];
        w->s0 = fmin(sa, sb); w->s1 = fmax(sa, sb);
        w->y0 = hr->dy;
        /* a pitched roof's verge walls run up into their gables: the eaves' height still bounds what goes on them */
        w->y1 = top;
        w->front = w->m[1] < -0.7;
        if (w->s1 - w->s0 > 0.8) n++;
    }
    return n;
}

/* ---------------------------------------------------------------------------
 * The context of one unit
 * ------------------------------------------------------------------------- */

typedef struct RU {
    DC          *d;
    int          u;
    uint32_t     o;          /* the owner's seed */
    RProf        P;
    const HCharSet *cs;
    const HsRoof *hr;        /* its main's roof (its slice) */
    const HVol   *v;         /* its main as its slice stands (its own storeys: home_unit_vol) */
    HVol          vOwn;
    Wall         w[6];
    int          nw;
    const HsDoor *dr;        /* its front door */
    int          lean;
    int          lightSide;  /* the side of the door its light took (-1, 1; 0 none or both) */
    /* HM10b1: the tanks set on its deck (a service run starts at one): its foot's middle, its radius and the heights over
     * it between which a pipe may go into its side */
    struct { double p[3], rad, lo, hi; } tank[3];
    int          ntank;
} RU;

static const Wall *front_wall(const RU *r) {
    for (int i = 0; i < r->nw; ++i) if (r->w[i].front) return &r->w[i];
    return NULL;
}
/* the wall the front door is in (its face at -dr->z): the main's front, or an enclosed porch's */
static int door_wall(const RU *r, Wall *w) {
    if (!r->dr) return 0;
    /* at the back of a five-foot way or under pilotis (HM5e1): the wall the door stands in, the width of the space */
    for (int i = 0; i < r->d->g->nvol; ++i) {
        const HVol *p = &r->d->g->vol[i];
        if (p->role != HV_PORCH || p->unit != r->u || (p->kind != HP_ARCADE && p->kind != HP_PILOTIS)) continue;
        memset(w, 0, sizeof(*w));
        w->m[0] = 0.0; w->m[1] = -1.0; w->e[0] = 1.0; w->e[1] = 0.0;
        w->at = -r->dr->z;
        w->s0 = p->x0 + (p->kind == HP_PILOTIS ? PILOTIS_COL : 0.0); w->s1 = p->x1 - (p->kind == HP_PILOTIS ? PILOTIS_COL : 0.0);
        w->y0 = r->hr->dy; w->y1 = p->eaves + r->hr->dy;
        w->front = 1;
        return 1;
    }
    const Wall *f = front_wall(r);
    /* the door in the main's front, or set back in a recess in it (its lights and meter then beside the recess) */
    if (f && (fabs(f->at + r->dr->z) < 0.05 || (-r->dr->z < f->at && f->at + r->dr->z < 2.0 &&
                                                 r->dr->x > f->s0 && r->dr->x < f->s1))) { *w = *f; return 1; }
    /* the door is in another face (a porch's front, a wing's): a wall 3 m either side of it */
    memset(w, 0, sizeof(*w));
    w->m[0] = 0.0; w->m[1] = -1.0; w->e[0] = 1.0; w->e[1] = 0.0;
    w->at = -r->dr->z;
    w->s0 = r->dr->x - 3.0; w->s1 = r->dr->x + 3.0;
    w->y0 = r->hr->dy; w->y1 = r->dr->y1 + 1.0;
    w->front = 1;
    return 1;
}

/* How far either side of the door's middle its surround, canopy or recess reaches along the front. */
static double door_half(const RU *r) {
    const DC *d = r->d;
    double half = fmax(d->doorHalf[r->u], 0.5 * r->dr->w + 0.05);
    for (int i = 0; i < d->g->nvol; ++i) {
        const HVol *p = &d->g->vol[i];
        /* (HM5n3a: North America's verandas and stacks are open rooms before the door, its lights on the wall beside it: the
         * craftsman sheet's panel 1) */
        if (p->kind == HP_VERANDA && home_style_region(d->g->style) == PLAN_REGION_NA) continue;
        if (p->role == HV_PORCH && p->unit == r->u && p->x0 - 0.05 < r->dr->x && p->x1 + 0.05 > r->dr->x && p->kind != HP_ARCADE && p->kind != HP_PILOTIS)
            half = fmax(half, fmax(r->dr->x - p->x0, p->x1 - r->dr->x) + 0.05);
    }
    return half;
}

static int placed_since(const DC *d, uint32_t n0) { return d->pm->inst ? (int)(d->pm->inst->n - n0) : 0; }
static uint32_t inst_n(const DC *d) { return d->pm->inst ? d->pm->inst->n : 0; }

/* ---------------------------------------------------------------------------
 * The door: a light, a meter, a gate
 * ------------------------------------------------------------------------- */

/* HM6a: where the light drawn found no room by the door (a lantern beside a window wall, a doorcase's pilasters), a smaller
 * one: a bulkhead beside the door or over it, else a downlight in the ceiling of a porch carved out of the house before it
 * (a recessed porch's, a five-foot way's, pilotis'). The sheets light every door. */
static int door_light_fallback(RU *r, const Wall *w) {
    DC *d = r->d;
    const HsDoor *dr = r->dr;
    const double half = door_half(r);
    for (int k = 0; k < 3; ++k) {
        double s = dr->x * w->e[0], y = dr->y1 - 0.2;
        if (k < 2) s += (k ? -1.0 : 1.0) * (half + 0.2);
        else if (d->doorTop[r->u] > dr->y1 + 0.05) continue;
        else y = dr->y1 + 0.16;
        if (!wall_clear(d, w, s - 0.13, s + 0.13, y - 0.1, y + 0.1, 0.12, 0.04)) continue;
        hc_begin(d, r->u);
        push_on(d, w, s, y, 0.0);
        pm_place(d->pm, PMK_R_BULKHEAD);
        hc_pop(d);
        hc_done(d);
        wall_occupy(d, w, s - 0.13, s + 0.13, y - 0.1, y + 0.1, 0.12);
        r->lightSide = k < 2 ? (k ? -1 : 1) : 0;
        return 1;
    }
    for (int i = 0; i < d->g->nvol; ++i) {
        const HVol *p = &d->g->vol[i];
        if (p->role != HV_PORCH || p->unit != r->u || !home_porch_recessed(p->kind) || p->x0 > dr->x || p->x1 < dr->x) continue;
        const double c[3] = { dr->x, p->eaves + r->hr->dy, 0.5 * (p->z0 + p->z1) };
        hc_begin(d, r->u);
        hc_push_wall(d, c, 0.0, -1.0);
        pm_place(d->pm, PMK_R_DOWNLIGHT);
        hc_pop(d);
        hc_done(d);
        return 1;
    }
    return 0;
}

static void door_light(RU *r) {
    DC *d = r->d;
    Wall w;
    if (!ch(r->o, 0x11u, r->P.light) || !door_wall(r, &w)) return;
    const HsDoor *dr = r->dr;
    const int lantern = ch(r->o, 0x12u, r->P.lantern);
    const int pair = lantern && ch(r->o, 0x13u, r->P.pair);
    const double half = door_half(r);
    int done = 0;
    /* a bulkhead over the door where nothing stands there (a fanlight, a canopy) */
    if (!lantern && d->doorTop[r->u] < dr->y1 + 0.05 && ch(r->o, 0x14u, 0.5f)) {
        const double y = dr->y1 + 0.16;
        if (wall_clear(d, &w, dr->x - 0.13, dr->x + 0.13, y - 0.08, y + 0.08, 0.12, 0.02)) {
            hc_begin(d, r->u);
            push_on(d, &w, dr->x, y, 0.0);
            pm_place(d->pm, PMK_R_BULKHEAD);
            hc_pop(d);
            hc_done(d);
            wall_occupy(d, &w, dr->x - 0.13, dr->x + 0.13, y - 0.08, y + 0.08, 0.12);
            return;
        }
    }
    const int first = ch(r->o, 0x15u, 0.5f) ? 1 : -1;
    for (int k = 0; k < 2 && (!done || pair); ++k) {
        const int side = k ? -first : first;
        const double off = half + 0.3;   /* hc_window_near keeps 0.1 m past a door's surround, and the light's own half */
        const double s = dr->x * w.e[0] + side * off;   /* front walls: s is x */
        const double y = lantern ? fmin(dr->y1 - 0.05, dr->y0 + 1.9) : dr->y1 - 0.2;
        const double y0 = y - (lantern ? 0.26 : 0.1), y1 = y + (lantern ? 0.22 : 0.1);
        const double out = lantern ? 0.34 : 0.12;
        if (!wall_clear(d, &w, s - 0.13, s + 0.13, y0, y1, out, 0.04)) continue;
        hc_begin(d, r->u);
        push_on(d, &w, s, y, 0.0);
        pm_place(d->pm, lantern ? PMK_R_LANTERN : PMK_R_BULKHEAD);
        hc_pop(d);
        hc_done(d);
        wall_occupy(d, &w, s - 0.13, s + 0.13, y0, y1, out);
        if (!done) r->lightSide = side;
        else r->lightSide = 0;
        done++;
    }
    if (!done) done = door_light_fallback(r, &w);
    if (!done) hc_repair(d, HDR_WALLKIT, "no room for a light by its door (%.0f)", r->u, (double)lantern);
}

static int meter_on(RU *r, const Wall *w, double s, double y, int n, int conduit) {
    DC *d = r->d;
    const double pitch = HR_METER_W + 0.06, half = 0.5 * pitch * n;
    if (!wall_clear(d, w, s - half, s + half, y - 0.22, y + HR_METER_H + 0.3, 0.2, 0.06)) return 0;
    hc_begin(d, r->u);
    for (int k = 0; k < n; ++k) {
        push_on(d, w, s - half + pitch * (k + 0.5), y, 0.0);
        pm_place(d->pm, PMK_R_METER);
        hc_pop(d);
    }
    /* the conduit up to the eaves, clear of the windows over it */
    const double cy = y + HR_METER_H + 0.25, top = w->y1 - 0.12;
    if (conduit && top - cy > 0.4 && wall_clear(d, w, s - 0.05, s + 0.05, cy, top, 0.08, 0.03)) {
        double p[3];
        wall_pt(w, s, cy, 0.05, p);
        hc_push_wall(d, p, w->m[0], w->m[1]);
        pm_scale(d->pm, 0.35f, (float)(top - cy), 0.35f);
        pm_place(d->pm, PMK_R_PIPE_FE);
        hc_pop(d);
        wall_occupy(d, w, s - 0.05, s + 0.05, cy, top, 0.08);
    }
    hc_done(d);
    wall_occupy(d, w, s - half, s + half, y - 0.22, y + HR_METER_H + 0.3, 0.2);
    return 1;
}

static void door_meter(RU *r) {
    DC *d = r->d;
    if (!ch(r->o, 0x21u, r->P.meter)) return;
    const int n = ch(r->o, 0x22u, r->P.bank) ? 2 + (int)(fr(r->o, 0x23u) * 3.0f) : 1;
    const int conduit = ch(r->o, 0x24u, 0.6f);
    Wall w;
    /* beside the front door, the side away from its light; or along the front; or on a side wall near the front */
    if (door_wall(r, &w)) {
        const HsDoor *dr = r->dr;
        const double half = door_half(r);
        const double ys[2] = { dr->y0 + 1.15, r->hr->dy + 0.5 };
        for (int t = 0; t < 2; ++t)
            for (int k = 0; k < 2; ++k) {
                const int side = k ? r->lightSide : -r->lightSide;
                const double off = half + 0.3 + 0.5 * (HR_METER_W + 0.06) * n + (side == r->lightSide && r->lightSide ? 0.4 : 0.0);
                const double s = dr->x + (side ? side : (k ? 1 : -1)) * off;
                if (meter_on(r, &w, s, ys[t], n, conduit)) return;
            }
    }
    const int tdSide = home_td_run_side(d->g, r->u);
    for (int i = 0; i < r->nw; ++i) {
        const Wall *x = &r->w[i];
        if (tdSide && fabs(x->m[0]) > 0.7 && x->m[0] * tdSide > 0.0) continue;   /* (HM10b2a: a design's run side: its cabinet is the meter) */
        for (int k = 0; k < 6; ++k) {
            const double s = x->s0 + 0.5 + (x->s1 - x->s0 - 1.0) * k / 5.0;
            if (meter_on(r, x, s, x->y0 + 1.1, n, conduit)) return;
        }
    }
    hc_repair(d, HDR_WALLKIT, "no room for its meter (%.0f)", r->u, (double)n);
}

static void door_gate(RU *r) {
    DC *d = r->d;
    const HsDoor *dr = r->dr;
    if (!dr || !ch(r->o, 0x31u, r->P.gate)) return;
    /* not over a doorcase's pilasters (it would stand on them) */
    if (d->doorHalf[r->u] > 0.5 * dr->w + 0.2 && d->doorTop[r->u] > dr->y1 + 0.6) { hc_repair(d, HDR_WALLKIT, "a doorcase: no gate over its door (%.0f)", r->u, 0.0); return; }
    const double w = dr->w + 0.14, h = dr->y1 - dr->y0 + 0.06;
    hc_begin(d, r->u);
    const double p[3] = { dr->x, dr->y0, dr->z - 0.004 };
    hc_push_wall(d, p, 0.0, -1.0);
    pm_scale(d->pm, (float)(w / HR_GATE_W), (float)(h / HR_GATE_H), 1.0f);
    pm_place(d->pm, PMK_R_GATE_BARS);
    hc_pop(d);
    hc_done(d);
    const double lo[3] = { dr->x - 0.5 * w, dr->y0, dr->z - 0.06 }, hi[3] = { dr->x + 0.5 * w, dr->y0 + h, dr->z + 0.02 };
    hc_occupy(d, lo, hi);
}

/* ---------------------------------------------------------------------------
 * Walls: risers, vines, LED strips
 * ------------------------------------------------------------------------- */

static void risers(RU *r) {
    DC *d = r->d;
    if (!ch(r->o, 0x51u, r->P.risers)) return;
    const int fe = !ch(r->o, 0x52u, r->P.copper);
    const int n = 1 + (int)(fr(r->o, 0x53u) * (fe ? 2.2f : 3.0f));
    const double gap = fe ? 0.12 : 0.085, half = 0.5 * gap * (n - 1) + 0.08;
    /* (HM10b2b: the cornice slab's (TD5) frieze stands on its walls under the deck: its risers run into the wall under its foot) */
    const int td5 = d->g->style == HS_TRIPLEDECKER && home_unit_design(d->g, r->u) == 5;
    const int flat = r->hr->R.kind == HR_FLAT, parapet = flat && r->v->parapet == 2 && !td5;
    /* over a parapet the pipes come down onto the deck (its height under the coping) */
    const double drop = parapet ? r->v->top - r->hr->R.E + 0.18 - 0.08 : 0.0;
    /* the walls in turn from one of the owner's choosing: the sheets' pipes run up fronts as often as sides */
    int start = (int)(fr(r->o, 0x54u) * r->nw);
    if (ch(r->o, 0x56u, 0.6f)) for (int i = 0; i < r->nw; ++i) if (r->w[i].front) start = i;   /* the street's wall, mostly */
    for (int t = 0; t < r->nw; ++t) {
        const Wall *w = &r->w[(start + t) % r->nw];
        const double top = parapet ? w->y1 + 0.18 : td5 ? r->v->eaves + r->hr->dy - TD5_CORN_DROP - 0.12 : w->y1 - 0.12;   /* (y1 the coping's) */
        /* places to try: near each corner, then a few along */
        double cand[8];
        int nc = 0;
        cand[nc++] = w->s0 + 0.25 + half; cand[nc++] = w->s1 - 0.25 - half;
        for (int k = 1; k <= 4; ++k) cand[nc++] = w->s0 + (w->s1 - w->s0) * k / 5.0;
        for (int c = 0; c < nc; ++c) {
            const double s = cand[c];
            if (!wall_clear(d, w, s - half, s + half, w->y0 + 0.05, fmin(top, w->y1) - 0.02, HR_PIPE_Z + 0.08, 0.1)) continue;
            /* over the parapet: its coping and the deck behind it clear (no railing, tank or canopy there yet) */
            if (parapet) {
                double a[3], b[3], lo[3], hi[3];
                wall_pt(w, s - half, w->y1 - drop + 0.1, -0.7, a);
                wall_pt(w, s + half, w->y1 + 0.35, 0.2, b);
                for (int c2 = 0; c2 < 3; ++c2) { lo[c2] = fmin(a[c2], b[c2]); hi[c2] = fmax(a[c2], b[c2]); }
                if (!hc_free(d, lo, hi)) continue;
                double q[3];
                wall_pt(w, s, w->y1 - drop + 0.3, -0.5, q);
                if (hs_inside(d->C, q, -1, 0.0) >= 0) continue;
            }
            /* the pipes: up the wall from the ground; over a parapet and down onto the deck, or into the wall under the eaves */
            hc_begin(d, r->u);
            push_on(d, w, s, w->y0, 0.0);
            for (int k = 0; k < n; ++k) {
                const float x = (float)(gap * (k - 0.5 * (n - 1)));
                const float z = (float)HR_PIPE_Z + (float)(fe ? 0.0 : 0.0);
                const float H = (float)(top - w->y0) + 0.06f * (float)k * (parapet ? 1.0f : 0.0f);
                float P[4][3];
                int np = 0;
                P[np][0] = x; P[np][1] = 0.0f; P[np][2] = z; np++;
                P[np][0] = x; P[np][1] = H; P[np][2] = z; np++;
                if (parapet) {
                    P[np][0] = x; P[np][1] = H; P[np][2] = z - 0.55f; np++;
                    P[np][0] = x; P[np][1] = H - (float)drop; P[np][2] = z - 0.55f; np++;
                } else {
                    P[np][0] = x; P[np][1] = H; P[np][2] = -0.08f; np++;   /* into the wall under the soffit */
                }
                hr_pipe_path(d->pm, fe, (const float (*)[3])P, np);
                const float a[3] = { x, 0.0f, z }, b[3] = { x, H - 0.2f, z };
                if (k == 0) hr_pipe_clips(d->pm, fe, a, b);
                if (fe && k == 0 && ch(r->o, 0x55u, 0.5f)) {
                    pm_push(d->pm); pm_translate(d->pm, x, 1.1f, z); pm_place(d->pm, PMK_R_VALVE); pm_pop(d->pm);
                }
            }
            hc_pop(d);
            hc_done(d);
            wall_occupy(d, w, s - half, s + half, w->y0, top + 0.1, HR_PIPE_Z + 0.08);
            if (parapet) {
                double a[3], b[3], lo[3], hi[3];
                wall_pt(w, s - half, w->y1 - drop, -0.7, a);
                wall_pt(w, s + half, w->y1 + 0.35, 0.2, b);
                for (int c2 = 0; c2 < 3; ++c2) { lo[c2] = fmin(a[c2], b[c2]); hi[c2] = fmax(a[c2], b[c2]); }
                hc_occupy(d, lo, hi);
            }
            return;
        }
    }
    hc_repair(d, HDR_RISER, "no clear run up any wall for %.0f risers", r->u, (double)n);
}

/* ---------------------------------------------------------------------------
 * HM10b1: North America's service runs (the plan's section "HM10b"; docs/residential-panels-na.md "The pipework counts")
 *
 * The sheets' pipework: a bundle of two to four big steel pipes (100-300 mm across, one larger) from the roof down a wall,
 * at a corner of the front or the side nearest it, clipped, flanged at the floors, a valve on the largest, a cabinet and a
 * junction box at its foot, into the ground. Over a parapet or a flat roof's edge the bundle comes down onto the deck,
 * the largest pipe on into a tank's side where one stands; under eaves it jogs out round the soffit, rises past the gutter
 * and turns in to enter the roof; where it can do neither it turns into the wall under the soffit. It replaces the thin
 * risers on North America's styles (other regions keep them); its share by style is the sheets' count of panels with one.
 * ------------------------------------------------------------------------- */

static float run_share(int style) {
    switch (style) {
    case HS_TRIPLEDECKER:    return 1.0f;          /* 6 panels of 6 */
    case HS_BUILDERCOLONIAL: return 5.0f / 6.0f;
    case HS_SPANISH:         return 4.0f / 6.0f;
    case HS_ROWHOUSE:        return 4.0f / 6.0f;   /* the brownstone */
    case HS_CRAFTSMAN:       return 3.0f / 6.0f;
    default:                 return 1.0f / 6.0f;   /* the mid-century (the plan's one) */
    }
}
/* The harness's: whether a forced design's panel draws a run (docs/residential-panels-na.md's pipework counts: the
 * triple-decker's all six, the colonial's 1, 2, 3, 5, 6, the craftsman's 2, 5, 6); -1 none forced */
static int run_forced(int style) {
    const HDesign *D = home_design_forced(style);
    if (!D) return -1;
    if (style == HS_TRIPLEDECKER) return 1;
    if (style == HS_BUILDERCOLONIAL) return D->panel != 4;
    if (style == HS_CRAFTSMAN) return D->panel == 2 || D->panel == 5 || D->panel == 6;
    return -1;
}

typedef struct Bundle {
    int    n;
    double r[4], a[4], z[4];   /* each pipe's radius, its axis along the wall from the run's middle, and off the wall */
    double half, rmax;         /* the bundle's half width (to its pipes' outsides), its largest radius */
} Bundle;

/* A pipe's bend, for the legs' least lengths and the clearances: its radius and a collar (two bends' collars never meet) */
static double bend_of(double r) { return (HR_BEND_SR + 0.015) * r / HR_PIPE_FE; }

/* Whether p is clear of the shell's solids. */
static int air_at(const DC *d, const double p[3]) { return hs_inside(d->C, p, -1, 0.0) < 0; }

/* Whether a pipe of radius r from a to b (the row's frame, axis-aligned) is clear: of the solids along its axis and four
 * lines round it, and (kit) of what the kit has set down in its box. */
static int tube_clear(const DC *d, const double a[3], const double b[3], double r, int kit) {
    double t[3] = { b[0] - a[0], b[1] - a[1], b[2] - a[2] };
    const double len = sqrt(t[0] * t[0] + t[1] * t[1] + t[2] * t[2]);
    if (len < 1e-6) return 1;
    for (int k = 0; k < 3; ++k) t[k] /= len;
    double u[3] = { 0.0, 1.0, 0.0 };
    if (fabs(t[1]) > 0.9) { u[0] = 1.0; u[1] = 0.0; }
    double v[3] = { t[1] * u[2] - t[2] * u[1], t[2] * u[0] - t[0] * u[2], t[0] * u[1] - t[1] * u[0] };
    const double lv = sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
    for (int k = 0; k < 3; ++k) v[k] /= lv;
    for (int k = 0; k < 3; ++k) u[k] = v[(k + 1) % 3] * t[(k + 2) % 3] - v[(k + 2) % 3] * t[(k + 1) % 3];
    const int ns = (int)ceil(len / 0.08);
    for (int i = 0; i <= ns; ++i) {
        const double f = len * i / ns;
        for (int c = 0; c < 5; ++c) {
            const double cu = c == 1 ? r : c == 2 ? -r : 0.0, cv = c == 3 ? r : c == 4 ? -r : 0.0;
            const double p[3] = { a[0] + t[0] * f + u[0] * cu + v[0] * cv, a[1] + t[1] * f + u[1] * cu + v[1] * cv,
                                  a[2] + t[2] * f + u[2] * cu + v[2] * cv };
            if (!air_at(d, p)) return 0;
        }
    }
    if (!kit) return 1;
    double lo[3], hi[3];
    for (int k = 0; k < 3; ++k) { lo[k] = fmin(a[k], b[k]) - r; hi[k] = fmax(a[k], b[k]) + r; }
    return hc_free(d, lo, hi);
}
static void tube_occupy(DC *d, const double a[3], const double b[3], double r) {
    double lo[3], hi[3];
    for (int k = 0; k < 3; ++k) { lo[k] = fmin(a[k], b[k]) - r; hi[k] = fmax(a[k], b[k]) + r; }
    hc_occupy(d, lo, hi);
}

/* The bundle for an owner: the triple-decker's heavier (three or four, the largest up to 300 mm), the others two to four. */
static void bundle_of(const RU *r, Bundle *B) {
    const int td = r->d->g->style == HS_TRIPLEDECKER, big = td || r->d->g->style == HS_ROWHOUSE;
    const float f = fr(r->o, 0x5A2u);
    B->n = td ? 3 + (f < 0.45f) : r->d->g->style == HS_CRAFTSMAN || r->d->g->style == HS_MIDCENTURY ? 2 + (f < 0.4f)
                                                                                                   : 2 + (f < 0.45f) + (f < 0.15f);
    if (r->lean > 1 && B->n > 2) B->n--;
    B->r[0] = big ? 0.10 + 0.05 * fr(r->o, 0x5A3u) : 0.075 + 0.035 * fr(r->o, 0x5A3u);
    for (int k = 1; k < B->n; ++k) B->r[k] = 0.045 + (big ? 0.035 : 0.025) * fr(r->o, 0x5A4u + (uint32_t)k);
    /* side by side from the corner: the largest outermost */
    B->rmax = B->r[0];
    double w = 0.0;
    for (int k = 0; k < B->n; ++k) {
        B->z[k] = HR_PIPE_Z * B->r[k] / HR_PIPE_FE;   /* (the clip's leg: scaled with its pipe, it reaches the wall) */
        B->a[k] = w + B->r[k];
        w += 2.0 * B->r[k] + 0.05;
    }
    w -= 0.05;
    for (int k = 0; k < B->n; ++k) B->a[k] -= 0.5 * w;
    B->half = 0.5 * w;
}

/* A point on wall w at the bundle's pipe k (its side c: the corner the largest takes, +1 towards s1) */
static void run_pt(const Wall *w, const Bundle *B, int k, int c, double s, double y, double z, double p[3]) {
    wall_pt(w, s + c * -B->a[k], y, z, p);
}

typedef struct RunPath {
    float  P[4][8][3];   /* each pipe's polyline, in the wall frame at (s, the wall's foot) */
    int    np[4];
    double yS, yT;       /* the jog out (yS; 0 none) and the top's run in */
    int    end;          /* 0 onto a deck, 1 into a roof's slope, 2 into the wall under the soffit */
} RunPath;

/* The top of the run on wall w at s: returns 0 where the bundle can find no way, else fills each pipe's polyline from
 * the ground (yg) up. tank: where it took one (-1 none). */
static int run_route(RU *r, const Wall *w, const Bundle *B, int c, double s, double yg, RunPath *R, int *tank) {
    DC *d = r->d;
    const double y0 = w->y0, top = w->y1;
    const double sx = d->sx;
    *tank = -1;
    /* 1. the first solid over the bundle's columns (a soffit, a verge, a coping's drip) */
    double yHit = 1e30;
    for (double y = top - 0.62; y < top + 3.0 && yHit > 1e29; y += 0.05)
        for (int k = 0; k < B->n && yHit > 1e29; ++k)
            for (int q = 0; q < 5; ++q) {
                const double da = q == 1 ? B->r[k] : q == 2 ? -B->r[k] : 0.0, dz = q == 3 ? B->r[k] : q == 4 ? -B->r[k] + 0.01 : 0.0;
                double p[3];
                wall_pt(w, s + c * -B->a[k] + da, y, B->z[k] + dz, p);
                if (!air_at(d, p)) { yHit = y; break; }
            }
    /* 2. a jog out round it: the least step that clears each column for 1.6 m over it */
    double dz[4] = { 0, 0, 0, 0 }, yS = 0.0;
    const double Bm = bend_of(B->rmax);
    if (yHit < 1e29) {
        if (yHit < top - 0.6) return -1;   /* (something over the wall itself: a balcony, a bay's roof) */
        double step = -1.0;
        for (double t = 0.05; t <= 1.1 && step < 0.0; t += 0.05) {
            int ok = 1;
            for (int k = 0; k < B->n && ok; ++k) {
                double a[3], b[3];
                run_pt(w, B, k, c, s, yHit - 0.35, B->z[k] + t, a);
                run_pt(w, B, k, c, s, yHit + 1.6, B->z[k] + t, b);
                ok = tube_clear(d, a, b, B->r[k], 1);
            }
            if (ok) step = t;
        }
        yS = yHit - B->rmax - 0.08;
        if (step < 0.0 || yS - y0 < 1.5) {
            /* no way round: into the wall under the soffit, each pipe on a level of its own */
            for (int k = 0; k < B->n; ++k) {
                const double ye = yHit - 0.08 - B->r[k] - 0.02 * k - y0;
                const float x = (float)(-sx * c * -B->a[k]);
                R->np[k] = 3;
                R->P[k][0][0] = x; R->P[k][0][1] = (float)(yg - y0); R->P[k][0][2] = (float)B->z[k];
                R->P[k][1][0] = x; R->P[k][1][1] = (float)ye; R->P[k][1][2] = (float)B->z[k];
                R->P[k][2][0] = x; R->P[k][2][1] = (float)ye; R->P[k][2][2] = -0.12f;
            }
            R->yS = 0.0; R->yT = yHit; R->end = 2;
            return 1;
        }
        for (int k = 0; k < B->n; ++k) dz[k] = fmax(step, 2.0 * bend_of(B->r[k]) + 0.03);
    }
    /* 3. the run in: the lowest height whose legs in from the bundle's columns to past the wall's face are all clear */
    const double y1 = yHit < 1e29 ? yHit + B->rmax + 0.05 : top + B->rmax + 0.05;
    double yT = -1.0;
    for (double y = y1; y < y1 + 2.5 && yT < 0.0; y += 0.05) {
        int ok = 1;
        for (int k = 0; k < B->n && ok; ++k) {
            double a[3], b[3];
            run_pt(w, B, k, c, s, y, B->z[k] + dz[k], a);
            run_pt(w, B, k, c, s, y, -0.25, b);
            ok = tube_clear(d, a, b, B->r[k], 1);
        }
        if (ok) yT = y;
    }
    if (yT < 0.0) return -2;
    if (yHit < 1e29) {
        yS = fmin(yS, yT - 2.0 * Bm - 0.03);
        if (yS - y0 < 1.5) return -3;
        for (int k = 0; k < B->n; ++k) {   /* the jogs and the rises over them clear */
            double a[3], b[3], e[3];
            run_pt(w, B, k, c, s, yS, B->z[k], a);
            run_pt(w, B, k, c, s, yS, B->z[k] + dz[k], b);
            run_pt(w, B, k, c, s, yT, B->z[k] + dz[k], e);
            if (!tube_clear(d, a, b, B->r[k], 1) || !tube_clear(d, b, e, B->r[k], 1)) return -3;
        }
    } else {
        for (int k = 0; k < B->n; ++k) {   /* the columns over the wall's top clear */
            double a[3], b[3];
            run_pt(w, B, k, c, s, top - 0.02, B->z[k], a);
            run_pt(w, B, k, c, s, yT, B->z[k], b);
            if (!tube_clear(d, a, b, B->r[k], 1)) return -4;
        }
    }
    /* 4. in: into a roof's slope where one rises within 3 m (its axis meets it), else over a deck and down onto it */
    double zHit = 1.0;
    for (double z = -0.25; z > -3.0 && zHit > 0.0; z -= 0.05) {
        double p[3];
        run_pt(w, B, 0, c, s, yT, z, p);
        if (!air_at(d, p)) zHit = z;
    }
    /* the parapet's inner face (where the deck is), else a little in from the edge */
    double zIn = -(0.45 + B->rmax);
    for (double z = -0.05; z > -1.0; z -= 0.05) {
        double p[3];
        run_pt(w, B, 0, c, s, top - 0.1, z, p);
        if (air_at(d, p)) { zIn = fmin(zIn, z - 0.12 - B->rmax); break; }
    }
    const int slope = zHit < 0.0 && zHit > zIn - 0.2;
    double yDeck = -1e30, yd[4] = { 0, 0, 0, 0 };
    if (!slope) {
        for (int k = 0; k < B->n; ++k) {
            double a[3], b[3];
            run_pt(w, B, k, c, s, yT, zIn, a);
            run_pt(w, B, k, c, s, yT, B->z[k] + dz[k], b);
            if (!tube_clear(d, b, a, B->r[k], 1)) return -5;
            /* down onto the deck: the first solid under the leg's end */
            yd[k] = -1e30;
            for (double y = yT - 0.05; y > top - 4.0; y -= 0.04) {
                double p[3];
                run_pt(w, B, k, c, s, y, zIn, p);
                if (!air_at(d, p)) { yd[k] = y; break; }
            }
            if (yd[k] < -1e29) return -6;
            yDeck = fmax(yDeck, yd[k]);
        }
        /* a drop long enough for its bends */
        if (yT - yDeck < 2.0 * Bm + 0.15) {
            const double yN = yDeck + 2.0 * Bm + 0.15;
            for (int k = 0; k < B->n; ++k) {
                double a[3], b[3];
                run_pt(w, B, k, c, s, yT, B->z[k] + dz[k], a);
                run_pt(w, B, k, c, s, yN, zIn, b);
                double e[3] = { a[0], yN, a[2] };
                if (!tube_clear(d, a, e, B->r[k], 1) || !tube_clear(d, e, b, B->r[k], 1)) return -7;
            }
            yT = yN;
        }
        for (int k = 0; k < B->n; ++k) {
            double a[3], b[3];
            run_pt(w, B, k, c, s, yT, zIn, a);
            run_pt(w, B, k, c, s, yDeck + 0.1, zIn, b);
            if (!tube_clear(d, a, b, B->r[k], 1)) return -7;
        }
    }
    /* 5. the largest pipe on into the side of a tank on this deck (chosen before the polylines: its drop may raise the
     * bundle's crossing). Four ways, the first that is clear: in from the parapet to the tank's line and along to it; straight
     * in where it is in line; along the parapet where the tank stands by it; along to its line and in. (Along the parapet the
     * largest drops a line further in than the others, so as not to cross their drops.) */
    int tk = -1, nw = 0;
    double yh = 0.0, zd = zIn, wp[2][2] = { { 0, 0 }, { 0, 0 } };   /* its drop's line, then its legs' ends (along, out) */
    const double a0 = c * -B->a[0], B0 = bend_of(B->r[0]), zIn2 = zIn - 2.0 * B->rmax - 0.12;
    for (int t = 0; t < r->ntank && !slope && tk < 0; ++t) {
        const double *T = r->tank[t].p, R0 = r->tank[t].rad;
        if (fabs(T[1] - yd[0]) > 0.25) continue;
        const double h = fmax(yd[0] + B->r[0] + 0.04, T[1] + r->tank[t].lo + B->r[0]);
        if (h + B->r[0] > T[1] + r->tank[t].hi) continue;
        const double zt = w->m[0] * T[0] + w->m[1] * T[2] - w->at;   /* out from the wall (in: negative) */
        const double aT = w->e[0] * T[0] + w->e[1] * T[2] - s;        /* along it from s */
        const double along = aT - a0, sg = along > 0.0 ? 1.0 : -1.0, stop = R0 + 0.08 + B->r[0] + 0.02;   /* (clear of its box) */
        for (int way = 0; way < 4 && tk < 0; ++way) {
            double z0, W[2][2], Q[2];   /* the drop's line; the legs' ends; the last leg's stop short of the tank */
            int n;
            if (way == 0) {
                if (zIn - zt < 2.0 * B0 + 0.05 || fabs(along) < R0 + B0 + 0.1) continue;
                z0 = zIn; n = 2;
                W[0][0] = a0; W[0][1] = zt; W[1][0] = aT - sg * 0.5 * R0; W[1][1] = zt; Q[0] = aT - sg * stop; Q[1] = zt;
            } else if (way == 1) {
                if (fabs(along) > 0.6 * R0 - B->r[0] || zIn - zt < R0 + B0 + 0.1) continue;
                z0 = zIn; n = 1;
                W[0][0] = a0; W[0][1] = zt + 0.6 * R0; Q[0] = a0; Q[1] = zt + stop;
            } else if (way == 2) {
                if (fabs(zt - zIn2) > 0.6 * R0 - B->r[0] || fabs(along) < R0 + B0 + 0.1) continue;
                z0 = zIn2; n = 1;
                W[0][0] = aT - sg * 0.5 * R0; W[0][1] = zIn2; Q[0] = aT - sg * stop; Q[1] = zIn2;
            } else {
                if (zIn2 - zt < R0 + B0 + 0.1 || fabs(along) < 2.0 * B0 + 0.05) continue;
                z0 = zIn2; n = 2;
                W[0][0] = aT; W[0][1] = zIn2; W[1][0] = aT; W[1][1] = zt + 0.5 * R0; Q[0] = aT; Q[1] = zt + stop;
            }
            /* the drop from the crossing long enough for its two bends: else the crossing raised, where the bundle stays clear */
            double yN = yT;
            if (yT - h < 2.0 * B0 + 0.03) yN = h + 2.0 * B0 + 0.03;
            int ok = 1;
            for (int k = 0; k < B->n && ok; ++k) {
                const double zk = k == 0 ? z0 : zIn;
                double a[3], e[3], f[3], q[3];
                run_pt(w, B, k, c, s, yT, B->z[k] + dz[k], a);
                run_pt(w, B, k, c, s, yN, B->z[k] + dz[k], e);
                run_pt(w, B, k, c, s, yN, zk, f);
                run_pt(w, B, k, c, s, k == 0 ? h : yd[k] + 0.1, zk, q);
                if (yN > yT) ok = tube_clear(d, a, e, B->r[k], 1);
                if (ok && (yN > yT || k == 0)) ok = tube_clear(d, e, f, B->r[k], 1) && tube_clear(d, f, q, B->r[k], 1);
            }
            /* its legs clear: of the solids all the way, of the kit up to the tank's own box */
            double pa[3], pb[3];
            wall_pt(w, s + a0, h, z0, pa);
            for (int i = 0; i < n && ok; ++i) {
                if (i + 1 < n) wall_pt(w, s + W[i][0], h, W[i][1], pb);
                else wall_pt(w, s + Q[0], h, Q[1], pb);
                ok = tube_clear(d, pa, pb, B->r[0], 1);
                memcpy(pa, pb, sizeof(pa));
            }
            if (!ok) continue;
            tk = t; nw = n; yh = h; zd = z0; yT = yN;
            memcpy(wp, W, sizeof(wp));
        }
    }
    /* 6. the polylines */
    for (int k = 0; k < B->n; ++k) {
        const float x = (float)(-sx * c * -B->a[k]);
        int n = 0;
        float (*P)[3] = R->P[k];
#define PT(px, py, pz) (P[n][0] = (float)(px), P[n][1] = (float)(py), P[n][2] = (float)(pz), n++)
        PT(x, yg - y0, B->z[k]);
        if (yHit < 1e29) { PT(x, yS - y0, B->z[k]); PT(x, yS - y0, B->z[k] + dz[k]); }
        PT(x, yT - y0, B->z[k] + dz[k]);
        if (slope) PT(x, yT - y0, zHit - 0.1);
        else if (k == 0 && tk >= 0) {
            PT(x, yT - y0, zd);
            PT(x, yh - y0, zd);
            for (int i = 0; i < nw; ++i) PT(-sx * wp[i][0], yh - y0, wp[i][1]);
        } else {
            PT(x, yT - y0, zIn);
            PT(x, yd[k] - 0.06 - y0, zIn);
        }
#undef PT
        R->np[k] = n;
    }
    R->yS = yHit < 1e29 ? yS : 0.0;
    R->yT = yT;
    R->end = slope;
    *tank = tk;
    return 1;
}

/* The wall frame's point of a polyline's vertex (the row's frame). */
static void run_world(const DC *d, const Wall *w, double s, const float q[3], double p[3]) {
    wall_pt(w, s - d->sx * q[0], w->y0 + q[1], q[2], p);
}

static int service_run(RU *r) {
    DC *d = r->d;
    const HGraph *g = d->g;
    const int forced = run_forced(g->style);   /* (a forced panel's run: on its house, the viewer's right, as drawn) */
    if (forced == 0 || (forced < 0 && !ch(r->o, 0x5A1u, run_share(g->style)))) return 0;
    /* (HM10b3a, the board's round 2: the colonial's 3 runs its own, the panel's, up its stack: home_insert.c col3_pipes) */
    /* (HM10b3b2: and 5 its own, out of its plant box down the hip to the balcony: home_insert.c col5_dress) */
    /* (HM10b3b3: and 6 its own, from its tank down its tower's outer face to its cabinet) */
    if (g->style == HS_BUILDERCOLONIAL && r->u < g->nunit && (home_unit_design(g, r->u) == 3 || home_unit_design(g, r->u) >= 5)) return 0;
    /* (HM10b4a1: and the craftsman's 2 its own, from its tanks down the block's side behind the box: cr2_dress) */
    if (g->style == HS_CRAFTSMAN && r->u < g->nunit && (home_unit_design(g, r->u) == 2 || home_unit_design(g, r->u) == 6)) return 0;   /* (HM10b4a2: and 6: its vessel and pipes) */
    const uint32_t inst0 = d->D->pm && d->D->pm->inst ? d->D->pm->inst->n : 0;
    Bundle B;
    bundle_of(r, &B);
    const double out = B.z[0] + B.r[0] + 0.03;
    const double fall = r->u < g->nunit ? g->unit[r->u].fall : 0.0;
    /* the walls in the sheets' order: the brownstone's front (its sides are party walls), the triple-decker's front or the
     * side by it, the others' side by the front first (the front first where that side is a slot) */
    /* the viewer's right as the street sees it (every sheet's run is there; the mesh's -x, a mirrored row's +x), 3 in 4 */
    double right = (forced > 0 || ch(r->o, 0x5A7u, 0.75f) ? -1.0 : 1.0) * d->sx;   /* (the row frame's x of the favoured side) */
    /* HM10b2a: the triple-decker's designs' runs at their panels' corners: the concrete front's (2) up the side wall's front
     * end by its bay (the front's corner past the bay has no room: its windows keep clear of it, add_windows), the drum's (3)
     * down the side behind its crown pipe and louvres (home_region.c td_design); never first abreast of a tank */
    const int tdSide = home_td_run_side(g, r->u);
    if (tdSide) right = tdSide;
    /* HM10b3a: the colonial's 2 and 3 on their tower's side (its panels': down its back corner; beside the stack) */
    for (int i = 0; i < g->nins && !tdSide; ++i)
        if (g->ins[i].unit == r->u && g->ins[i].kind == HI_TOWER && g->ins[i].design) right = home_col_side(g, &g->ins[i]);
    /* a favoured side wall within 2.5 m of its plot's edge is a slot the street never sees into: its front's corner first */
    double favGap = 1e9;
    if (r->u < g->nunit)
        for (int i = 0; i < r->nw; ++i) {
            const Wall *w = &r->w[i];
            if (fabs(w->m[0]) < 0.7 || w->m[0] * right <= 0.0) continue;
            const double x = w->at / w->m[0];
            favGap = fmin(favGap, w->m[0] > 0.0 ? g->unit[r->u].x1 - x : x - g->unit[r->u].x0);
        }
    const int frontFirst = !tdSide && (g->style == HS_ROWHOUSE || favGap < 2.5 || (g->style == HS_TRIPLEDECKER && ch(r->o, 0x5A6u, 0.4f)));
    /* (a front's favoured corner and its other corner are taken in turn: the other after the favoured side) */
    int order[8], part[8], no = 0;
    for (int pass = 0; pass < 5; ++pass)
        for (int i = 0; i < r->nw; ++i) {
            const Wall *w = &r->w[i];
            const int side = fabs(w->m[0]) > 0.7, back = w->m[1] > 0.7, fav = side && w->m[0] * right > 0.0;
            const int want = pass == 0 ? (frontFirst ? w->front : fav) : pass == 1 ? (frontFirst ? fav : w->front)
                           : pass == 2 ? w->front : pass == 3 ? side && !fav : back;
            if (want && no < 8) { order[no] = i; part[no] = w->front ? (pass < 2 ? 1 : 2) : 0; no++; }
        }
    int fails[8] = { 0 };   /* (why each place was refused: the wall, then run_route's codes) */
    /* where a tank stands on its deck, first up a side or the back abreast of it (the largest pipe in its line, then up to
     * a metre either way), taken only where the largest reaches it; then the sheets' corners */
    for (int tankPass = r->ntank > 0 && !tdSide; tankPass >= 0; --tankPass)
    for (int t = 0; t < no; ++t) {
        const Wall *w = &r->w[order[t]];
        if (tankPass && w->front) continue;
        /* the corner nearer the street first (a side wall's), then along from both ends */
        double fz0, fz1, p[3];
        wall_pt(w, w->s0, w->y0, 0.0, p); fz0 = p[2];
        wall_pt(w, w->s1, w->y0, 0.0, p); fz1 = p[2];
        /* (a front's: the favoured side's end; along e = +x on a front) */
        const int near1 = w->front ? right > 0.0 : fz1 < fz0;
        /* from the favoured end along the whole wall every 0.2 m (between a side's windows, as the sheets' runs go), or a
         * front's other corner in its turn; the largest pipe on the side towards the favoured end */
        double cand[96];
        int cs[96], nc = 0;
        const double L = w->s1 - w->s0 - 0.36 - 2.0 * B.half;
        /* (HM10b2b: the triple-decker's designs 4-6 a few metres back down their side, as their panels draw them, clear of the
         * side passage's gate) */
        const double sk = tdSide && !w->front && home_unit_design(g, r->u) >= 4 ? TD_RUN_BACK : 0.0;
        for (int k = 0; part[t] != 2 && k * 0.2 + sk <= L && nc < 96; ++k) {
            cand[nc] = near1 ? w->s1 - 0.18 - B.half - sk - 0.2 * k : w->s0 + 0.18 + B.half + sk + 0.2 * k;
            cs[nc] = near1 ? 1 : -1;
            if (w->front && k * 0.2 > 0.34 * L) break;   /* (a front's run keeps to its corner's third) */
            nc++;
        }
        for (int k = 0; part[t] == 2 && k * 0.2 <= 0.34 * L && nc < 96; ++k) {
            cand[nc] = !near1 ? w->s1 - 0.18 - B.half - 0.2 * k : w->s0 + 0.18 + B.half + 0.2 * k;
            cs[nc] = !near1 ? 1 : -1;
            nc++;
        }
        if (tankPass) {
            nc = 0;
            for (int tt = 0; tt < r->ntank; ++tt) {
                const double eT = w->e[0] * r->tank[tt].p[0] + w->e[1] * r->tank[tt].p[2];
                for (int cc = 0; cc < 2; ++cc)
                    for (int j = 0; j <= 10 && nc < 96; ++j) {
                        cs[nc] = (cc ? -1 : 1) * (near1 ? 1 : -1);
                        cand[nc] = eT + cs[nc] * B.a[0] + 0.2 * ((j + 1) / 2) * (j & 1 ? 1.0 : -1.0);
                        nc++;
                    }
            }
        }
        for (int ci = 0; ci < nc; ++ci) {
            const double s = cand[ci];
            const int c = cs[ci];
            if (s - B.half < w->s0 + 0.1 || s + B.half > w->s1 - 0.1) continue;
            if (!wall_clear(d, w, s - B.half - 0.04, s + B.half + 0.04, w->y0 + 0.05, w->y1 - 0.6, out, 0.08)) {
                fails[0] += !tankPass; continue;
            }
            RunPath R;
            int tank;
            const double yg = w->y0 - fall - 0.15;
            const int rc = run_route(r, w, &B, c, s, yg, &R, &tank);
            if (rc <= 0) { fails[-rc < 8 ? -rc : 7] += !tankPass; continue; }
            if (tankPass && tank < 0) continue;
            /* set down */
            hc_begin(d, r->u);
            push_on(d, w, s, w->y0, 0.0);
            const double yTop = (R.yS > 0.0 ? R.yS : R.yT) - w->y0;   /* the vertical's top (under its first bend) */
            const float up[3] = { 0.0f, 1.0f, 0.0f };
            /* (HM10b2b: the cornice slab's (TD5) frieze stands on the wall under its deck: the pipes rise through the slab, their
             * clips and flanges kept under its foot) */
            const double yCorn = tdSide && home_unit_design(g, r->u) == 5 ? r->v->eaves + r->hr->dy - w->y0 - TD5_CORN_DROP - 0.15 : 1e9;   /* (y1 the coping's) */
            for (int k = 0; k < B.n; ++k) {
                hr_pipe_big(d->pm, (float)B.r[k], (const float (*)[3])R.P[k], R.np[k]);
                const float x = R.P[k][0][0], z = (float)B.z[k];
                const double hk = fmin(yTop - bend_of(B.r[k]) - 0.1, yCorn);
                /* clips every 1.8 m from 0.7 m up (2.5 m lean), off the flanges */
                const double pitch = r->lean ? 2.5 : 1.8;
                for (double y = 0.7; y < hk; y += pitch) {
                    const double yf = fmod(y - 0.25 - 0.12 * k + 2.9 * 4.0, 2.9);
                    if ((yf < 0.15 || yf > 2.75) && !(r->lean && y > 0.25 + 0.12 * k + 0.15)) continue;
                    const float o[3] = { x, (float)y, z };
                    hr_pipe_piece(d->pm, PMK_R_PIPE_CLIP, (float)B.r[k], o, up);
                }
                /* flanges at the foot and a storey apart over it (only the foot's lean) */
                for (double y = 0.25; y < hk; y += 2.9) {
                    const float o[3] = { x, (float)(y + 0.12 * k), z };
                    hr_pipe_piece(d->pm, PMK_R_FLANGE, (float)B.r[k], o, up);
                    if (r->lean) break;
                }
            }
            /* a valve on the largest */
            {
                const float o[3] = { R.P[0][0][0], 1.25f, (float)B.z[0] };
                hr_pipe_piece(d->pm, PMK_R_VALVE, (float)B.r[0], o, up);
            }
            hc_pop(d);
            /* its foot: a cabinet on the wall beside it, the smallest pipe's branch into it; a junction box over that */
            const int inner = -c;   /* the side away from the corner */
            const double sCab = s + inner * (B.half + 0.12 + 0.5 * HR_CAB_W), yCab = w->y0 + 0.45;
            if (wall_clear(d, w, sCab - 0.5 * HR_CAB_W, sCab + 0.5 * HR_CAB_W, yCab - 0.08, yCab + HR_CAB_H + 0.05, HR_CAB_D + 0.05, 0.05)) {
                push_on(d, w, sCab, yCab, 0.0);
                pm_place(d->pm, PMK_R_CABINET);
                hc_pop(d);
                wall_occupy(d, w, sCab - 0.5 * HR_CAB_W, sCab + 0.5 * HR_CAB_W, yCab - 0.08, yCab + HR_CAB_H + 0.05, HR_CAB_D + 0.05);
                /* the branch: from the pipe nearest the cabinet, square across into its side */
                int kn = 0;
                for (int k = 1; k < B.n; ++k) if (inner * (c * -B.a[k]) > inner * (c * -B.a[kn])) kn = k;
                const double zb = clampd(B.z[kn], 0.08, HR_CAB_D - 0.06), yb = yCab + 0.62 * HR_CAB_H;
                const double a0 = c * -B.a[kn], a1 = sCab - s - inner * (0.5 * HR_CAB_W - 0.04);
                push_on(d, w, s, w->y0, 0.0);
                const float P2[2][3] = { { (float)(-d->sx * a0), (float)(yb - w->y0), (float)zb },
                                         { (float)(-d->sx * a1), (float)(yb - w->y0), (float)zb } };
                hr_pipe_big(d->pm, 0.035f, P2, 2);
                hc_pop(d);
                const double yJ = yCab + HR_CAB_H + 0.35;
                if (!r->lean && wall_clear(d, w, sCab - 0.5 * HR_JBOX_W, sCab + 0.5 * HR_JBOX_W, yJ - 0.05, yJ + HR_JBOX_H + 0.05, HR_JBOX_D + 0.04, 0.05)) {
                    push_on(d, w, sCab, yJ, 0.0);
                    pm_place(d->pm, PMK_R_JBOX);
                    hc_pop(d);
                    wall_occupy(d, w, sCab - 0.5 * HR_JBOX_W, sCab + 0.5 * HR_JBOX_W, yJ - 0.05, yJ + HR_JBOX_H + 0.05, HR_JBOX_D + 0.04);
                }
            }
            hc_done(d);
            /* what it took: the wall's run, and each leg's box over it */
            wall_occupy(d, w, s - B.half - 0.04, s + B.half + 0.04, w->y0, w->y1, out);
            for (int k = 0; k < B.n; ++k)
                for (int i = 1; i + 1 < R.np[k]; ++i) {
                    double a[3], b[3];
                    run_world(d, w, s, R.P[k][i], a);
                    run_world(d, w, s, R.P[k][i + 1], b);
                    tube_occupy(d, a, b, B.r[k] + 0.03);
                }
            if (d->D->log) blog_printf(d->D->log, "  run: unit %d, %d pipes on the wall facing (%.1f, %.1f) at %.2f (%.2f..%.2f), its largest %s, end %d%s\n",
                                       r->u, B.n, w->m[0], w->m[1], s, w->s0, w->s1, c > 0 ? "towards s1" : "towards s0", R.end, tank >= 0 ? " (a tank)" : "");
            d->D->st.runs++;
            if (tdSide && home_unit_design(g, r->u) == 2) {   /* (HM10b2a: the panel's corner: the bundle within 0.4 m of it) */
                d->D->st.td2Runs++;
                d->D->st.td2Corner += !w->front && fabs(s - (near1 ? w->s1 : w->s0)) < B.half + 0.4;
            }
            if (d->D->pm && d->D->pm->inst) d->D->st.runInst += (int)(d->D->pm->inst->n - inst0);
            if (tank >= 0) d->D->st.runTank++;
            if (R.end == 1) d->D->st.runSlope++;
            if (R.end == 2) d->D->st.runWall++;
            return 1;
        }
    }
    if (d->D->log) blog_printf(d->D->log, "  (run refusals: wall %d, overhead %d, no way in %d, jog %d, column %d, deck leg %d, no deck %d, drop %d)\n",
                               fails[0], fails[1], fails[2], fails[3], fails[4], fails[5], fails[6], fails[7]);
    hc_repair(d, HDR_RISER, "no clear corner for a service run of %.0f pipes", r->u, (double)B.n);
    return 0;
}

/* HMv: which plant climbs a house, by its style's region (what grows up walls there, and what the sheets show) and
 * whether it is one that flowers (the profile's bloom): Britain's and North America's ivy, or a clematis; East Asia's
 * ivy, or a wisteria; the Mediterranean's and the Middle East's bougainvillea, or a passionflower or ivy; Latin
 * America's passionflower and bougainvillea; South and South-East Asia's and Africa's black-eyed Susan and
 * bougainvillea. */
static int vine_species(const RU *r) {
    const int bloom = ch(r->o, 0x65u, r->P.bloom);
    const float k = fr(r->o, 0x66u);
    switch (home_style_region(r->d->g->style)) {
    case PLAN_REGION_UK: case PLAN_REGION_NA: return bloom ? HR_VINE_CLEMATIS : HR_VINE_IVY;
    case PLAN_REGION_EAS:  return bloom ? HR_VINE_WISTERIA : HR_VINE_IVY;
    case PLAN_REGION_SEU: case PLAN_REGION_MENA:
        return bloom ? HR_VINE_BOUGAINVILLEA : k < 0.5f ? HR_VINE_PASSION : HR_VINE_IVY;
    case PLAN_REGION_LAT:  return bloom && k < 0.6f ? HR_VINE_BOUGAINVILLEA : HR_VINE_PASSION;
    default:               return bloom && k < 0.5f ? HR_VINE_BOUGAINVILLEA : HR_VINE_THUNBERGIA;   /* SAS, SEA, SSA */
    }
}

/* Which plant trails over a ledge, a rail or a parapet (hr_trail: a vine's card hung upside down), by region as the
 * climbers: never the wisteria, whose flowers hang (upside down they would stand up). */
int home_trail_species(int style, uint32_t h) {
    const float k = hash_float(hash_combine(h, 0x7A5u));
    switch (home_style_region(style)) {
    case PLAN_REGION_UK: case PLAN_REGION_NA: return k < 0.35f ? HR_VINE_CLEMATIS : HR_VINE_IVY;
    case PLAN_REGION_EAS:  return k < 0.3f ? HR_VINE_CLEMATIS : HR_VINE_IVY;
    case PLAN_REGION_SEU: case PLAN_REGION_MENA:
        return k < 0.6f ? HR_VINE_BOUGAINVILLEA : k < 0.8f ? HR_VINE_PASSION : HR_VINE_IVY;
    case PLAN_REGION_LAT:  return k < 0.55f ? HR_VINE_BOUGAINVILLEA : HR_VINE_PASSION;
    default:               return k < 0.5f ? HR_VINE_BOUGAINVILLEA : HR_VINE_THUNBERGIA;   /* SAS, SEA, SSA */
    }
}

static void vines(RU *r) {
    DC *d = r->d;
    if (!ch(r->o, 0x61u, r->P.vine)) return;
    const int want = 1 + (ch(r->o, 0x62u, 0.35f) && !r->lean);
    int got = 0;
    const int start = (int)(fr(r->o, 0x63u) * r->nw);
    for (int t = 0; t < r->nw * 2 && got < want; ++t) {
        const Wall *w = &r->w[(start + t) % r->nw];
        if (!w->front && t < r->nw && got == 0 && ch(r->o, 0x64u + (uint32_t)t, 0.6f)) continue;   /* the street's side first */
        const double top = w->y1 - 0.25;
        int placed = 0;
        /* HMv: spreading as wide as the wall lets it (two or three of the atlas's columns), else narrower */
        for (double width = 1.1 + 1.5 * fr(r->o, 0x70u + (uint32_t)t); width >= 0.85 && !placed; width -= 0.45)
        for (int k = 0; k < 7; ++k) {
            const double s = k == 0 ? w->s0 + 0.1 + 0.5 * width : k == 1 ? w->s1 - 0.1 - 0.5 * width : w->s0 + (w->s1 - w->s0) * (k - 1) / 6.0;
            /* as tall as it can climb: to the eaves, or to under the first window in its way */
            double h = top - w->y0;
            int ok = 0;
            while (h >= 1.4) {
                if (wall_clear(d, w, s - 0.5 * width, s + 0.5 * width, w->y0, w->y0 + h, 0.22, 0.05)) { ok = 1; break; }
                h -= 0.5;
            }
            if (!ok) continue;
            const int foot = h > 1.6 && ch(r->o, 0x80u + (uint32_t)k, 0.5f);
            hc_begin(d, r->u);
            push_on(d, w, s, w->y0, 0.0);
            hr_vine(d->pm, (float)width, (float)h, vine_species(r));
            hc_pop(d);
            /* a trough at its foot, if the ground in front is clear */
            if (foot) {
                double c[3];
                wall_pt(w, s, w->y0 + 0.2, 0.25, c);
                const double c2[3] = { c[0], w->y0 - 0.05, c[2] };
                if (hs_inside(d->C, c, -1, 0.0) < 0 && hs_inside(d->C, c2, -1, 0.0) < 0) {
                    const double L = fmin(width, 1.4);
                    push_on(d, w, s + 0.5 * L * (-d->sx), w->y0, 0.2);
                    pm_scale(d->pm, (float)L, 1.0f, 1.0f);
                    pm_place(d->pm, PMK_R_TROUGH);
                    hc_pop(d);
                }
            }
            hc_done(d);
            wall_occupy(d, w, s - 0.5 * width, s + 0.5 * width, w->y0, w->y0 + h, 0.4);
            got++;
            placed = 1;
            break;
        }
    }
    if (!got) hc_repair(d, HDR_WALLKIT, "no wall clear for a climbing plant (%.0f)", r->u, 0.0);
}

/* LED strips under the street's eaves (a pitched roof's soffit, a flat slab's edge). */
static void eaves_led(RU *r) {
    DC *d = r->d;
    if (r->lean || !ch(r->o, 0xA1u, r->P.led)) return;
    const Roof *R = &r->hr->R;
    if (R->kind == HR_FLAT && r->v->parapet == 2) return;
    if (R->ov < 0.18) return;
    for (int e = 0; e < R->F.n; ++e) {
        if (R->F.m[e][1] > -0.7) continue;
        if (R->kind != HR_FLAT && R->role[e] != ER_EAVES) continue;
        double dd[2], len, t0, t1;
        hc_eaves_line(R, e, dd, &len, &t0, &t1);
        /* inside the walls only, clear of what runs in under the eaves (a bay's roof, a porch's) */
        const double a = fmax(t0, 0.0) + 0.15, b = fmin(t1, len) - 0.15;
        if (b - a < 0.8) return;
        const double *m = R->F.m[e];
        const double out = 0.5 * R->ov;
        const double y = (R->kind == HR_FLAT ? R->E : R->E - SLAB_T - R->t * out) + r->hr->dy;
        const double p0[3] = { R->F.p[e][0] + m[0] * out, 0.0, R->F.p[e][1] + m[1] * out };
        const double dir[3] = { dd[0], 0.0, dd[1] }, off[3] = { 0.0, y - 0.06, 0.0 };
        Ival run[16];
        const int nr = hc_clear_runs(d->C, p0, dir, off, a, b, 0.1, 0.6, run, 16);
        hc_begin(d, r->u);
        for (int k = 0; k < nr; ++k) {
            /* the kit's x runs along -sx e: from whichever end that starts at */
            const double e2[2] = { -m[1], m[0] };
            const double sDir = e2[0] * dd[0] + e2[1] * dd[1];
            const double ta = (-d->sx > 0.0) == (sDir > 0.0) ? run[k].a : run[k].b;
            const double q[3] = { p0[0] + dd[0] * ta, y - 0.004, p0[2] + dd[1] * ta };
            hc_push_wall(d, q, m[0], m[1]);
            hr_led(d->pm, (float)(run[k].b - run[k].a));
            hc_pop(d);
        }
        hc_done(d);
        return;
    }
}

/* A low breeze-block wall along a veranda's or an open porch's front, a gap at its steps (the block sheets). */
static void porch_breeze(RU *r) {
    DC *d = r->d;
    if (r->lean || !ch(r->o, 0xB1u, r->P.breeze)) return;
    const HGraph *g = d->g;
    for (int i = 0; i < g->nvol; ++i) {
        const HVol *p = &g->vol[i];
        if (p->role != HV_PORCH || p->unit != r->u || (p->kind != HP_VERANDA && p->kind != HP_OPEN)) continue;
        const double dy = d->C->dy ? d->C->dy[r->u] : 0.0;
        /* the porch's floor: the first solid down from its middle */
        const double mx = 0.5 * (p->x0 + p->x1), z = p->z0 + 0.1;
        double floorY = dy;
        for (double y = dy + 1.6; y > dy; y -= 0.05) {
            const double q[3] = { mx, y, p->z0 + 0.3 };
            if (hs_inside(d->C, q, -1, 0.0) >= 0) { floorY = y + 0.05; break; }
        }
        const double gapX = r->dr ? r->dr->x : mx, gap = 0.65;
        const double segs[2][2] = { { p->x0 + 0.1, gapX - gap }, { gapX + gap, p->x1 - 0.1 } };
        hc_begin(d, r->u);
        for (int k = 0; k < 2; ++k) {
            const double x0 = segs[k][0], x1 = segs[k][1];
            if (x1 - x0 < 0.6) continue;
            int ok = 1;
            for (double x = x0 + 0.1; x < x1 && ok; x += 0.3) {
                const double q[3] = { x, floorY + 0.5, z }, q2[3] = { x, floorY - 0.05, z };
                if (hs_inside(d->C, q, -1, 0.0) >= 0 || hs_inside(d->C, q2, -1, 0.0) < 0) ok = 0;
            }
            const double lo[3] = { x0, floorY, z - 0.06 }, hi[3] = { x1, floorY + 0.95, z + 0.06 };
            if (!ok || !hc_free(d, lo, hi)) continue;
            /* the panels' x along the mesh's: from x0 in the row's frame, mirrored rows from x1 */
            const double sx0 = d->sx > 0.0 ? x0 : x1;
            const double q[3] = { sx0, floorY, z };
            hc_push_wall(d, q, 0.0, 1.0);   /* facing in: its x then runs along +x in the mesh */
            hr_breeze(d->pm, (int)(r->o & 1u), (float)(x1 - x0), 0.95f);
            hc_pop(d);
            hc_occupy(d, lo, hi);
        }
        hc_done(d);
        return;
    }
}

/* ---------------------------------------------------------------------------
 * Roofs
 * ------------------------------------------------------------------------- */

/* Whether a point lies just under a covering of the roof of volume vol (on one of its own slabs). */
static int on_slab(const DC *d, int vol, const double p[3]) {
    for (int si = 0; si < d->C->ns; ++si) {
        const Solid *so = &d->C->s[si];
        if (so->live && !so->neg && so->kind == SK_SLAB && so->vol == vol && hs_in_solid(so, p, 0.0)) return 1;
    }
    return 0;
}
static int clear_at(const DC *d, double x, double y, double z) {
    const double p[3] = { x, y, z };
    return hs_inside(d->C, p, -1, 0.0) < 0;
}

/* A flat roof's deck: its rectangle (inside its parapets), height, and the parapets' coping. */
typedef struct Deck { double x0, z0, x1, z1, y, top; int parapet; } Deck;
static int deck_of(const HsRoof *hr, const HVol *v, Deck *k) {
    const Roof *R = &hr->R;
    if (R->kind != HR_FLAT || R->W.n != 4) return 0;
    double x0 = 1e30, x1 = -1e30, z0 = 1e30, z1 = -1e30;
    for (int e = 0; e < 4; ++e) {
        x0 = fmin(x0, R->W.p[e][0]); x1 = fmax(x1, R->W.p[e][0]);
        z0 = fmin(z0, R->W.p[e][1]); z1 = fmax(z1, R->W.p[e][1]);
    }
    k->parapet = v->parapet == 2;
    k->y = (k->parapet ? R->E : v->top) + hr->dy;
    k->top = v->top + hr->dy;
    const double in = k->parapet ? 0.35 : 0.2;
    k->x0 = x0 + in; k->x1 = x1 - in; k->z0 = z0 + in; k->z1 = z1 - in;
    return k->x1 - k->x0 > 1.6 && k->z1 - k->z0 > 1.6;
}
/* Whether a box over a deck is clear: inside the deck, nothing standing in it (a stack, an upstand), nothing set there. */
static int deck_clear(const DC *d, const Deck *k, double x0, double z0, double x1, double z1, double h) {
    if (x0 < k->x0 - 1e-6 || x1 > k->x1 + 1e-6 || z0 < k->z0 - 1e-6 || z1 > k->z1 + 1e-6) return 0;
    for (int i = 0; i <= 3; ++i)
        for (int j = 0; j <= 3; ++j)
            for (int l = 0; l < 3; ++l)
                if (!clear_at(d, x0 + (x1 - x0) * i / 3.0, k->y + 0.08 + (h - 0.1) * l / 2.0, z0 + (z1 - z0) * j / 3.0)) return 0;
    const double lo[3] = { x0, k->y, z0 }, hi[3] = { x1, k->y + h, z1 };
    return hc_free(d, lo, hi);
}

static void place_tank(DC *d, int u, const double p[3], int kind, float size, float stand) {
    hc_begin(d, u);
    hc_push_wall(d, p, 0.0, -1.0);
    hr_tank(d->pm, kind, size, stand);
    hc_pop(d);
    hc_done(d);
}

/* Tanks on a deck: one to three along its back, on the deck or on a stand. */
static int deck_tanks(RU *r, const Deck *k, int want) {
    DC *d = r->d;
    int got = 0;
    for (int t = 0; t < want; ++t) {
        const int steel = ch(r->o, 0xC1u + (uint32_t)t, r->P.steel);
        const int stand = ch(r->o, 0xC4u, r->P.stand);
        const float size = steel ? 0.85f + 0.25f * fr(r->o, 0xC5u + (uint32_t)t) : 0.75f + 0.35f * fr(r->o, 0xC8u + (uint32_t)t);
        const float sh = stand ? r->P.stand0 + (r->P.stand1 - r->P.stand0) * fr(r->o, 0xCBu) : 0.0f;
        const double rad = stand ? 0.5 * HR_STAND_W + 0.12 : 0.5 * (steel ? HR_STEEL_D : HR_TANK_D) * size + 0.08;
        const double h = (stand ? sh + HR_STAND_TOP : 0.0) + (steel ? HR_STEEL_H : HR_TANK_H) * size + 0.1;
        int ok = 0;
        /* along the back from one side, then the sides' back corners */
        for (int c = 0; c < 8 && !ok; ++c) {
            const int sideFirst = (int)(r->o >> 7 & 1u);
            const double fx = (c >> 1) / 3.0;
            const double x = (c & 1) ^ sideFirst ? k->x1 - rad - fx * (k->x1 - k->x0 - 2.0 * rad) : k->x0 + rad + fx * (k->x1 - k->x0 - 2.0 * rad);
            const double z = k->z1 - rad;
            if (deck_clear(d, k, x - rad, z - rad, x + rad, z + rad, h)) {
                const double p[3] = { x, k->y, z };
                place_tank(d, r->u, p, steel, size, sh);
                const double lo[3] = { x - rad, k->y, z - rad }, hi[3] = { x + rad, k->y + h, z + rad };
                hc_occupy(d, lo, hi);
                ok = 1;
                if (!stand && r->ntank < 3) {   /* (HM10b1: a pipe into its side: a steel tank's body over its legs) */
                    r->tank[r->ntank].p[0] = x; r->tank[r->ntank].p[1] = k->y; r->tank[r->ntank].p[2] = z;
                    r->tank[r->ntank].rad = 0.5 * (steel ? HR_STEEL_D : HR_TANK_D) * size;
                    r->tank[r->ntank].lo = (steel ? 0.3 : 0.06) * size;   /* (a steel tank's body over its legs) */
                    r->tank[r->ntank].hi = (steel ? 1.3 : 1.0) * size;
                    r->ntank++;
                }
            }
        }
        if (!ok) break;
        got++;
    }
    return got;
}

/* A solar canopy over a deck's front, behind its tanks' row. */
static int deck_canopy(RU *r, const Deck *k) {
    DC *d = r->d;
    const double W = k->x1 - k->x0, D = k->z1 - k->z0;
    const double h = 2.3 + 0.3 * fr(r->o, 0xD1u), rise = 0.15 + 0.2 * fr(r->o, 0xD2u);
    for (int t = 0; t < 6; ++t) {
        const double w = clampd(t < 3 ? W - 0.1 : 0.6 * W, 2.4, 7.5), dep = clampd((t % 3 == 0 ? 0.6 : t % 3 == 1 ? 0.45 : 0.35) * D, 2.0, 4.5);
        if (w > W + 1e-6 || dep > D + 1e-6) continue;
        const double x0 = t < 3 ? k->x0 + 0.5 * (W - w) : (t & 1 ? k->x0 : k->x1 - w);
        const double z0 = k->z0;
        if (!deck_clear(d, k, x0, z0, x0 + w, z0 + dep, h + rise + 0.2)) continue;
        const double p[3] = { x0 + 0.5 * w, k->y, z0 + 0.5 * dep };
        hc_begin(d, r->u);
        hc_push_wall(d, p, 0.0, 1.0);   /* facing back: its front beam (the lights) on the street's side */
        hr_solar_canopy(d->pm, (float)w, (float)dep, (float)h, (float)rise, ch(r->o, 0xD3u, 0.3f + 0.6f * (float)d->g->affluence), NULL);
        hc_pop(d);
        hc_done(d);
        const double lo[3] = { x0, k->y, z0 }, hi[3] = { x0 + w, k->y + h + rise + 0.3, z0 + dep };
        hc_occupy(d, lo, hi);
        return 1;
    }
    return 0;
}

/* A run along a deck's parapet (or its slab's edge): rails, a breeze screen, razor wire on its top, plants over it. */
typedef struct Edge { double a[3], b[3], m[2]; int front; } Edge;
static int deck_edges(const RU *r, const Deck *k, Edge *E) {
    const Roof *R = &r->hr->R;
    int n = 0;
    for (int e = 0; e < 4; ++e) {
        if (R->cut[e] || R->role[e] == ER_HIGH || R->role[e] == ER_EXT) continue;
        const double *m = R->W.m[e], *a = R->W.p[e], *b = R->W.p[(e + 1) % 4];
        /* the coping's middle line, or a slab edge's line just inside it */
        const double in = k->parapet ? -0.125 : R->ov - 0.1;
        Edge *x = &E[n++];
        x->a[0] = a[0] + m[0] * in; x->a[1] = k->top; x->a[2] = a[1] + m[1] * in;
        x->b[0] = b[0] + m[0] * in; x->b[1] = k->top; x->b[2] = b[1] + m[1] * in;
        x->m[0] = m[0]; x->m[1] = m[1];
        x->front = m[1] < -0.7;
    }
    return n;
}
/* The clear stretches of an edge at height dy over the coping (nothing standing on it), as world points' t. */
static int edge_runs(const DC *d, const Edge *x, double dy, Ival *run) {
    double dir[3] = { x->b[0] - x->a[0], 0.0, x->b[2] - x->a[2] };
    const double len = sqrt(dir[0] * dir[0] + dir[2] * dir[2]);
    if (len < 0.6) return 0;
    dir[0] /= len; dir[2] /= len;
    const double p0[3] = { x->a[0], 0.0, x->a[2] }, off[3] = { 0.0, x->a[1] + dy, 0.0 };
    int n = hc_clear_runs(d->C, p0, dir, off, 0.1, len - 0.1, 0.1, 0.6, run, 16);
    /* and clear of what the kit set on the deck's edge */
    for (int k = 0; k < n; ++k) {
        const double lo[3] = { x->a[0] + dir[0] * run[k].a, x->a[1], x->a[2] + dir[2] * run[k].a };
        const double hi[3] = { x->a[0] + dir[0] * run[k].b, x->a[1] + 1.2, x->a[2] + dir[2] * run[k].b };
        double l2[3], h2[3];
        for (int i = 0; i < 3; ++i) { l2[i] = fmin(lo[i], hi[i]) - (i != 1 ? 0.15 : 0.0); h2[i] = fmax(lo[i], hi[i]) + (i != 1 ? 0.15 : 0.0); }
        if (!hc_free(d, l2, h2)) { run[k] = run[n - 1]; n--; k--; }
    }
    return n;
}
/* a frame at t along an edge, facing out, with the kit's x running the edge's way from there */
static void push_edge(DC *d, const Edge *x, const Ival *run, double y) {
    double dir[2] = { x->b[0] - x->a[0], x->b[2] - x->a[2] };
    const double len = sqrt(dir[0] * dir[0] + dir[1] * dir[1]);
    dir[0] /= len; dir[1] /= len;
    const double e2[2] = { -x->m[1], x->m[0] };
    const double sDir = e2[0] * dir[0] + e2[1] * dir[1];
    const double t = (-d->sx > 0.0) == (sDir > 0.0) ? run->a : run->b;
    const double q[3] = { x->a[0] + dir[0] * t, y, x->a[2] + dir[1] * t };
    hc_push_wall(d, q, x->m[0], x->m[1]);
}
static void edge_occupy(DC *d, const Edge *x, const Ival *run, double h) {
    double dir[2] = { x->b[0] - x->a[0], x->b[2] - x->a[2] };
    const double len = sqrt(dir[0] * dir[0] + dir[1] * dir[1]);
    dir[0] /= len; dir[1] /= len;
    const double lo[3] = { x->a[0] + dir[0] * run->a, x->a[1], x->a[2] + dir[1] * run->a };
    const double hi[3] = { x->a[0] + dir[0] * run->b, x->a[1] + h, x->a[2] + dir[1] * run->b };
    double l2[3], h2[3];
    for (int i = 0; i < 3; ++i) { l2[i] = fmin(lo[i], hi[i]) - (i != 1 ? 0.12 : 0.0); h2[i] = fmax(lo[i], hi[i]) + (i != 1 ? 0.12 : 0.0); }
    hc_occupy(d, l2, h2);
}

/* The highest window head on a wall under an edge's stretch (where plants hanging over the parapet must stop). */
static double head_under(const DC *d, const Edge *x, const Ival *run) {
    double best = -1e30;
    for (int i = 0; i < d->C->nwin; ++i) {
        const HsWin *w = &d->C->win[i];
        if (w->m[0] * x->m[0] + w->m[1] * x->m[1] < 0.99) continue;
        /* the window's run in t along the edge */
        double dir[2] = { x->b[0] - x->a[0], x->b[2] - x->a[2] };
        const double len = sqrt(dir[0] * dir[0] + dir[1] * dir[1]);
        dir[0] /= len; dir[1] /= len;
        const double s0 = w->a0, s1 = w->a0 + w->w;
        const double pa[2] = { w->m[0] * w->at + w->e[0] * s0, w->m[1] * w->at + w->e[1] * s0 };
        const double pb[2] = { w->m[0] * w->at + w->e[0] * s1, w->m[1] * w->at + w->e[1] * s1 };
        const double ta = (pa[0] - x->a[0]) * dir[0] + (pa[1] - x->a[2]) * dir[1], tb = (pb[0] - x->a[0]) * dir[0] + (pb[1] - x->a[2]) * dir[1];
        const double off = fabs((pa[0] - x->a[0]) * x->m[0] + (pa[1] - x->a[2]) * x->m[1]);
        if (off > 0.5) continue;
        if (fmax(ta, tb) < run->a - 0.1 || fmin(ta, tb) > run->b + 0.1) continue;
        best = fmax(best, w->y1);
    }
    return best;
}

static void deck_terrace(RU *r, const Deck *k) {
    DC *d = r->d;
    Edge E[4];
    const int ne = deck_edges(r, k, E);
    const int rail = ch(r->o, 0xE1u, r->P.rail), breeze = !r->lean && ch(r->o, 0xE2u, r->P.breeze) && k->parapet;
    const int trail = !r->lean && ch(r->o, 0xE3u, r->P.trail) && k->parapet, razor = ch(r->o, 0xE4u, r->P.razor) && k->parapet;
    int any = 0;
    hc_begin(d, r->u);
    for (int i = 0; i < ne; ++i) {
        const Edge *x = &E[i];
        Ival run[16];
        /* plants trailing over the street's parapet first (they hang over its face, not its top) */
        if (trail && x->front) {
            const int n = edge_runs(d, x, 0.4, run);
            for (int j = 0; j < n; ++j) {
                const double head = head_under(d, x, &run[j]);
                const double drop = fmin(1.1, k->top - head - 0.1);
                if (drop < 0.35) continue;
                /* on the parapet's outer face: the edge's line is the coping's middle */
                Edge f = *x;
                f.a[0] += x->m[0] * 0.125; f.a[2] += x->m[1] * 0.125; f.b[0] += x->m[0] * 0.125; f.b[2] += x->m[1] * 0.125;
                push_edge(d, &f, &run[j], k->top);
                hr_trail(d->pm, (float)(run[j].b - run[j].a), (float)drop, home_trail_species(d->g->style, hash_combine(r->o, 0xE5u + (uint32_t)j)));
                hc_pop(d);
                any = 1;
            }
        }
        const int n = edge_runs(d, x, 0.4, run);
        for (int j = 0; j < n; ++j) {
            const double L = run[j].b - run[j].a;
            if (x->front && breeze && L > 1.0) {   /* a screened terrace: breeze blocks on the street's parapet */
                push_edge(d, x, &run[j], k->top);
                hr_breeze(d->pm, (int)(r->o >> 3 & 1u), (float)L, HR_BREEZE);
                hc_pop(d);
                edge_occupy(d, x, &run[j], HR_BREEZE);
                any = 1;
            } else if (razor && !x->front) {
                push_edge(d, x, &run[j], k->top);
                hr_razor(d->pm, (float)L);
                hc_pop(d);
                edge_occupy(d, x, &run[j], HR_RAZOR_D);
                any = 1;
            } else if (x->front && d->C->cs[r->u].pcParapet && L > 0.8) {
                /* HM5b2b: an RCC owner's precast pierced balustrade along the street's parapet (the sheet's panel 4) */
                push_edge(d, x, &run[j], k->top);
                hk_run(d->pm, PMK_H_BALUSTRADE_PC, (float)L, 1.0f);
                hc_pop(d);
                edge_occupy(d, x, &run[j], HK_PCB_H);
                any = 1;
            } else if (rail) {
                push_edge(d, x, &run[j], k->top);
                hr_rail(d->pm, (float)L);
                hc_pop(d);
                edge_occupy(d, x, &run[j], HR_RAIL_H);
                any = 1;
            }
        }
    }
    hc_done(d);
    if (!any && (rail || breeze || trail || razor)) hc_repair(d, HDR_TERRACE, "no clear parapet for its terrace (%.0f)", r->u, 0.0);
}

/* An aerial on a deck's corner. */
static void deck_aerial(RU *r, const Deck *k) {
    DC *d = r->d;
    const int cross = ch(r->o, 0x111u, r->P.cross);
    for (int c = 0; c < 4; ++c) {
        const double x = c & 1 ? k->x1 - 0.15 : k->x0 + 0.15, z = c & 2 ? k->z0 + 0.15 : k->z1 - 0.15;
        if (!deck_clear(d, k, x - 0.1, z - 0.1, x + 0.1, z + 0.1, 2.0)) continue;
        const double p[3] = { x, k->y, z };
        hc_begin(d, r->u);
        hc_push_wall(d, p, 0.0, -1.0);
        pm_rotate_y(d->pm, (float)(fr(r->o, 0x112u) * 6.2831853));
        pm_place(d->pm, cross ? PMK_R_AERIAL_CROSS : PMK_R_AERIAL_YAGI);
        hc_pop(d);
        hc_done(d);
        const double lo[3] = { x - 0.6, k->y, z - 0.6 }, hi[3] = { x + 0.6, k->y + 2.8, z + 0.6 };
        hc_occupy(d, lo, hi);
        return;
    }
}

/* A flat roof in two passes: its tanks and canopy (before the risers, which come up to them), then its terrace's
 * edges and aerial (after the risers, whose pipes cross the parapet: the railings break round them). */
static void flat_roof(RU *r, int pass) {
    Deck k;
    if (!deck_of(r->hr, r->v, &k)) return;
    DC *d = r->d;
    if (pass) {
        deck_terrace(r, &k);
        if (ch(r->o, 0x125u, r->P.aerial)) deck_aerial(r, &k);
        return;
    }
    /* tanks along the back first (the sheets' every flat roof), then a canopy in front of them, then the terrace's edges */
    if (ch(r->o, 0x121u, r->P.tanks)) {
        const int want = 1 + (int)(fr(r->o, 0x122u) * (home_style_region(d->g->style) == PLAN_REGION_SAS || home_style_region(d->g->style) == PLAN_REGION_LAT ? 2.9f : 1.8f));
        if (!deck_tanks(r, &k, want)) hc_repair(d, HDR_TANK, "no room on its deck for a tank (%.0f)", r->u, (double)want);
    }
    if (ch(r->o, 0x123u, r->P.solar)) {
        if (!ch(r->o, 0x124u, r->P.canopy) || !deck_canopy(r, &k)) hc_repair(d, HDR_SOLAR, "no canopy over its deck (%.0f)", r->u, 0.0);
    }
}

/* The pitched roof's slopes: panels laid on one; a level frame over the ridge with panels on it; a tank on a cradle. */
typedef struct Slope { int e; double dd[2], m[2], a, b, half, t, cosA, sinA; } Slope;
/* (HM5n3a: side 1, a front-gabled roof's eaves on its sides standing in: the street's slope one side, the back's the other, by
 * the owner's hash; only where it has no eaves to the street and back at all) */
static int slope_side(const RU *r, int front, Slope *S, int side) {
    const Roof *R = &r->hr->R;
    if (R->F.n != 4 || (R->kind != HR_GABLE && R->kind != HR_HIP)) return 0;
    int fb = 0;
    for (int e = 0; e < 4; ++e) fb |= R->role[e] == ER_EAVES && fabs(R->F.m[e][1]) > 0.7;
    if (!home_style_def(r->d->g->style)->frontGable) fb = 1;   /* (North America's front-gabled styles alone) */
    const double sx = ch(r->o, 0x5D1Eu, 0.5f) ? 1.0 : -1.0;
    for (int e = 0; e < 4; ++e) {
        if (R->role[e] != ER_EAVES) continue;
        const double *m = R->F.m[e];
        if (side && !fb) { if ((front ? sx : -sx) * m[0] < 0.7) continue; }
        else if (front ? m[1] > -0.7 : m[1] < 0.7) continue;
        double len, t0, t1;
        hc_eaves_line(R, e, S->dd, &len, &t0, &t1);
        S->a = fmax(t0, 0.0); S->b = fmin(t1, len);
        double span = 1e9;
        for (int f = 0; f < 4; ++f)
            if (f != e && R->F.m[f][0] * m[0] + R->F.m[f][1] * m[1] < -0.99)
                span = fmin(span, fabs((R->F.p[f][0] - R->F.p[e][0]) * m[0] + (R->F.p[f][1] - R->F.p[e][1]) * m[1]));
        if (span > 1e8) return 0;
        S->e = e; S->m[0] = m[0]; S->m[1] = m[1];
        S->half = 0.5 * span; S->t = R->t;
        const double ang = atan(R->t);
        S->cosA = cos(ang); S->sinA = sin(ang);
        return S->b - S->a > 1.5;
    }
    return 0;
}
static int slope_of(const RU *r, int front, Slope *S) { return slope_side(r, front, S, 0); }
/* a point on the slope: tc along the eaves, q in (plan) from the wall line, raised `up` over the covering */
static void slope_pt(const RU *r, const Slope *S, double tc, double q, double up, double p[3]) {
    const Roof *R = &r->hr->R;
    p[0] = R->F.p[S->e][0] + S->dd[0] * tc - S->m[0] * q;
    p[2] = R->F.p[S->e][1] + S->dd[1] * tc - S->m[1] * q;
    p[1] = R->E + R->t * q + r->hr->dy + up;
}
/* whether panels over tc0..tc1 along the eaves and q0..q1 in from it fit: on this roof's own slabs, nothing over them */
static int slope_area_fits(const RU *r, const Slope *S, double tc0, double tc1, double q0, double q1, double tall) {
    const DC *d = r->d;
    double lo[3] = { 1e30, 1e30, 1e30 }, hi[3] = { -1e30, -1e30, -1e30 };
    for (int i = 0; i <= 3; ++i)
        for (int j = 0; j <= 3; ++j) {
            const double tc = tc0 + (tc1 - tc0) * i / 3.0, q = q0 + (q1 - q0) * j / 3.0;
            double p[3];
            slope_pt(r, S, tc, q, -0.04, p);
            if (!on_slab(d, r->hr->vol, p)) return 0;
            for (int k = 1; k <= 2; ++k) {
                slope_pt(r, S, tc, q, tall * k / 2.0, p);
                if (!clear_at(d, p[0], p[1], p[2])) return 0;
            }
            slope_pt(r, S, tc, q, 0.0, p);
            for (int c = 0; c < 3; ++c) { lo[c] = fmin(lo[c], p[c]); hi[c] = fmax(hi[c], p[c]); }
        }
    hi[1] += tall;
    return hc_free(d, lo, hi);
}

static int slope_panels(RU *r, const Slope *S) {
    DC *d = r->d;
    const double pw = HR_PANEL_W + 0.02, pl = (HR_PANEL_L + 0.02) * S->cosA;   /* a panel's plan depth up the slope */
    int maxCols = (int)floor((S->b - S->a - 0.5) / pw), maxRows = (int)floor((S->half - 0.7) / pl);
    if (maxCols > 8) maxCols = 8;
    if (maxRows > 3) maxRows = 3;
    if (maxCols < 2 || maxRows < 1) return 0;
    for (int rows = maxRows; rows >= 1; --rows)
        for (int cols = maxCols; cols >= 2; --cols) {
            static const double SHIFT[3] = { 0.0, -0.6, 0.6 };
            for (int sh = 0; sh < 3; ++sh) {
                const double tc = 0.5 * (S->a + S->b) + SHIFT[sh], q0 = 0.45;
                const double w = cols * pw, q1 = q0 + rows * pl;
                if (tc - 0.5 * w < S->a + 0.2 || tc + 0.5 * w > S->b - 0.2) continue;
                if (!slope_area_fits(r, S, tc - 0.5 * w, tc + 0.5 * w, q0, q1, 0.2)) continue;
                double p[3];
                slope_pt(r, S, tc, q0, 0.004, p);
                const double ey[3] = { S->m[0] * S->sinA, S->cosA, S->m[1] * S->sinA }, ez[3] = { -S->m[0] * S->cosA, S->sinA, -S->m[1] * S->cosA };
                hc_begin(d, r->u);
                hc_push_yz(d, p, ey, ez);
                hr_solar_flush(d->pm, cols, rows);
                hc_pop(d);
                hc_done(d);
                double lo[3], hi[3], a[3], b[3];
                slope_pt(r, S, tc - 0.5 * w, q0, 0.0, a);
                slope_pt(r, S, tc + 0.5 * w, q1, 0.25, b);
                for (int c = 0; c < 3; ++c) { lo[c] = fmin(a[c], b[c]); hi[c] = fmax(a[c], b[c]); }
                hc_occupy(d, lo, hi);
                return 1;
            }
        }
    return 0;
}

/* A level frame over the ridge (the inter-war sheet's canopies standing over the roof), its posts down to both slopes. */
static int ridge_canopy(RU *r) {
    DC *d = r->d;
    const Roof *R = &r->hr->R;
    Slope F, B;
    if (!slope_of(r, 1, &F) || !slope_of(r, 0, &B)) return 0;
    if (fabs(F.half - B.half) > 0.05) return 0;
    const double ridgeY = R->E + R->t * F.half + r->hr->dy;
    /* its middle over the unit's slice of the ridge */
    const double w = fmin(F.b - F.a - 0.8, 5.5), dep = fmin(2.0 * F.half - 1.2, 2.4 + 0.8 * fr(r->o, 0x131u));
    if (w < 2.2 || dep < 1.8) return 0;
    const double tcF = 0.5 * (F.a + F.b);
    double mid[3];
    slope_pt(r, &F, tcF, F.half, 0.0, mid);   /* on the ridge */
    const double h = 0.55, top = ridgeY + h;
    /* posts: two columns (three when long) each side; their feet on the slopes */
    const int nx = w > 3.6 ? 3 : 2;
    float feet[6];
    for (int i = 0; i < nx; ++i)
        for (int k = 0; k < 2; ++k) {
            const double along = -0.5 * w + 0.04 + (w - 0.08) * i / (nx - 1);
            const double qIn = F.half - 0.5 * dep + 0.04;   /* in from that slope's eaves */
            const Slope *S = k ? &B : &F;
            /* along the front slope's eaves dd; the back's runs the other way */
            const double tc = S == &F ? tcF + along : (S->dd[0] * (mid[0] + F.dd[0] * along) + S->dd[1] * (mid[2] + F.dd[1] * along)) -
                                                      (S->dd[0] * R->F.p[S->e][0] + S->dd[1] * R->F.p[S->e][1]);
            double p[3];
            slope_pt(r, S, tc, qIn, -0.04, p);
            if (!on_slab(d, r->hr->vol, p)) return 0;
            slope_pt(r, S, tc, qIn, 0.0, p);
            feet[i * 2 + k] = (float)(p[1] - ridgeY);
            const double lo[3] = { p[0] - 0.1, p[1], p[2] - 0.1 }, hi[3] = { p[0] + 0.1, top, p[2] + 0.1 };
            if (!hc_free(d, lo, hi)) return 0;
        }
    /* nothing coming up through it (a stack) */
    for (int i = 0; i <= 4; ++i)
        for (int j = 0; j <= 3; ++j) {
            const double al = -0.5 * w + w * i / 4.0, ac = -0.5 * dep + dep * j / 3.0;
            const double x = mid[0] + F.dd[0] * al - F.m[0] * ac, z = mid[2] + F.dd[1] * al - F.m[1] * ac;
            if (!clear_at(d, x, top + 0.1, z) || !clear_at(d, x, top - 0.25, z)) return 0;
        }
    const double p[3] = { mid[0], ridgeY, mid[2] };
    hc_begin(d, r->u);
    hc_push_wall(d, p, -F.m[0], -F.m[1]);   /* facing back: its front on the street's side */
    hr_solar_canopy(d->pm, (float)w, (float)dep, (float)h, 0.0f, 0, feet);
    hc_pop(d);
    hc_done(d);
    const double lo[3] = { mid[0] - 0.5 * w - 0.5 * dep, ridgeY - 1.0, mid[2] - 0.5 * w - 0.5 * dep }, hi[3] = { mid[0] + 0.5 * w + 0.5 * dep, top + 0.3, mid[2] + 0.5 * w + 0.5 * dep };
    hc_occupy(d, lo, hi);
    return 1;
}

/* HM10b3a: COL2's pipes by its tank on the tower's deck (its sheet's panel 2: risers beside and behind the tank, over it
 * into its lid, a gooseneck vent standing higher): the tank at (x, z) on deck k, rad its clearance, yT its top. Placed only
 * where the deck is clear for them. */
static void tower_tank_pipes(DC *d, int u, const Deck *k, double x, double z, double rad, double yT) {
    const double sg = x < 0.5 * (k->x0 + k->x1) ? 1.0 : -1.0;   /* (towards the deck's middle) */
    const double xa = x + sg * (rad + 0.02), xb = xa + sg * 0.17, zb = z + 0.15, zc = z + rad + 0.04;
    /* (clear of the tank's own room: from its edge out) */
    const double ea = x + sg * (rad + 0.005), eb = xb + sg * 0.38;
    if (!deck_clear(d, k, fmin(ea, eb), z - 0.1, fmax(ea, eb), zb + 0.1, yT + 1.3 - k->y)) return;
    const int back = deck_clear(d, k, x - 0.1, z + rad + 0.005, x + 0.1, zc + 0.1, yT - k->y);
    const double o[3] = { 0.0, 0.0, 0.0 }, ey[3] = { 0.0, 1.0, 0.0 }, ez[3] = { 0.0, 0.0, 1.0 };
    const float sx = (float)d->sx, up[3] = { 0.0f, 1.0f, 0.0f };
    const float y0 = (float)k->y - 0.02f, yt = (float)yT;
    hc_begin(d, u);
    hc_push_yz(d, o, ey, ez);
    /* the feed: up beside the tank, over and down into its lid */
    const float A[4][3] = { { sx * (float)xa, y0, (float)z }, { sx * (float)xa, yt + 0.45f, (float)z },
                            { sx * (float)x, yt + 0.45f, (float)z }, { sx * (float)x, yt - 0.02f, (float)z } };
    hr_pipe_big(d->pm, 0.06f, A, 4);
    /* the vent: up higher beside it, its gooseneck turned outwards */
    const float B[4][3] = { { sx * (float)xb, y0, (float)zb }, { sx * (float)xb, yt + 1.05f, (float)zb },
                            { sx * (float)(xb + sg * 0.28), yt + 1.05f, (float)zb }, { sx * (float)(xb + sg * 0.28), yt + 0.8f, (float)zb } };
    hr_pipe_big(d->pm, 0.045f, B, 4);
    /* the draw-off: from behind, into the tank's side low down */
    if (back) {
        const float C[3][3] = { { sx * (float)x, y0, (float)zc }, { sx * (float)x, yt - 0.35f, (float)zc }, { sx * (float)x, yt - 0.35f, (float)(z + 0.2) } };
        hr_pipe_big(d->pm, 0.045f, C, 3);
        const float f[3] = { sx * (float)x, y0 + 0.22f, (float)zc };
        hr_pipe_piece(d->pm, PMK_R_FLANGE, 0.045f, f, up);
    }
    const float fa[3] = { sx * (float)xa, y0 + 0.25f, (float)z }, fb[3] = { sx * (float)xb, y0 + 0.37f, (float)zb };
    const float va[3] = { sx * (float)xa, y0 + 0.62f, (float)z };
    hr_pipe_piece(d->pm, PMK_R_FLANGE, 0.06f, fa, up);
    hr_pipe_piece(d->pm, PMK_R_FLANGE, 0.045f, fb, up);
    hr_pipe_piece(d->pm, PMK_R_VALVE, 0.06f, va, up);
    hc_pop(d);
    hc_done(d);
    const double lo[3] = { fmin(xa, xb + sg * 0.28) - 0.1, k->y, z - 0.1 }, hi[3] = { fmax(xa, xb + sg * 0.28) + 0.1, yT + 1.15, (back ? zc : zb) + 0.1 };
    hc_occupy(d, lo, hi);
}

/* A tank on a pitched roof: on a flat extension's roof behind, or on a cradle on the back slope by the ridge. */
static int pitched_tank(RU *r) {
    DC *d = r->d;
    const HGraph *g = d->g;
    const int steel = ch(r->o, 0x141u, r->P.steel);
    const float size = steel ? 0.85f : 0.75f + 0.3f * fr(r->o, 0x142u);
    const double rad = 0.5 * (steel ? HR_STEEL_D : HR_TANK_D) * size + 0.08;
    const double h = (steel ? HR_STEEL_H : HR_TANK_H) * size + 0.1;
    /* HM5n3b2: the deck on a solid tower's top first (the colonial's panels 2, 3, 6, the triple-decker's 6: the tank up there) */
    for (int i = 0; i < g->nins; ++i) {
        float tx0, tz0, tx1, tz1, ty;
        if (g->ins[i].unit != r->u || !home_tower_deck(g, &g->ins[i], &tx0, &tz0, &tx1, &tz1, &ty)) continue;
        const double dyu = d->C->dy ? d->C->dy[r->u] : 0.0;
        const Deck k = { tx0, tz0, tx1, tz1, ty + dyu, ty + dyu, 0 };
        /* (HM10b3a: COL2's tank at its deck's front, where the street sees it over the cap, its pipes beside it: the board's
         * round 2) */
        const int col2 = g->style == HS_BUILDERCOLONIAL && g->ins[i].design == 2;
        for (int c = 0; c < 4; ++c) {
            const int front = col2 ? !(c & 2) : (c & 2);
            const double x = c & 1 ? k.x1 - rad : k.x0 + rad, z = front ? k.z0 + rad : k.z1 - rad;
            if (!deck_clear(d, &k, x - rad, z - rad, x + rad, z + rad, h)) continue;
            const double p[3] = { x, k.y, z };
            place_tank(d, r->u, p, steel, size, 0.0f);
            const double lo[3] = { x - rad, k.y, z - rad }, hi[3] = { x + rad, k.y + h, z + rad };
            hc_occupy(d, lo, hi);
            if (col2) tower_tank_pipes(d, r->u, &k, x, z, rad, k.y + (steel ? HR_STEEL_H : HR_TANK_H) * size);
            return 1;
        }
    }
    /* a flat roof of the unit's own behind the main: an extension's or an outrigger's */
    for (int i = 0; i < d->C->nroof; ++i) {
        const HsRoof *hr = &d->C->roof[i];
        const HVol *v = &g->vol[hr->vol];
        if (hr->unit != r->u || hc_is_house_body(v->role) || v->role == HV_PORCH || v->role == HV_BAY) continue;
        Deck k;
        if (!deck_of(hr, v, &k)) continue;
        for (int c = 0; c < 4; ++c) {
            const double x = c & 1 ? k.x1 - rad : k.x0 + rad, z = c & 2 ? k.z0 + rad : k.z1 - rad;
            if (!deck_clear(d, &k, x - rad, z - rad, x + rad, z + rad, h)) continue;
            const double p[3] = { x, k.y, z };
            place_tank(d, r->u, p, steel, size, 0.0f);
            const double lo[3] = { x - rad, k.y, z - rad }, hi[3] = { x + rad, k.y + h, z + rad };
            hc_occupy(d, lo, hi);
            return 1;
        }
    }
    /* a cradle on the back slope: a platform level with the ridge less a little, its four legs down to the tiles */
    Slope S;
    if (!slope_side(r, 0, &S, 1)) return 0;
    const Roof *R = &r->hr->R;
    const double plat = HR_STAND_W + 0.16, hp = 0.5 * plat;
    const double ridgeY = R->E + R->t * S.half + r->hr->dy;
    for (int t = 0; t < 10; ++t) {
        /* along the ridge from its middle (a hipped roof's ridge is short), then towards its ends; by the ridge, then
         * lower down the slope */
        static const double TRY[5] = { 0.0, 1.0, -1.0, 2.0, -2.0 };
        const double tc = 0.5 * (S.a + S.b) + TRY[t % 5];
        if (tc - hp < S.a + 0.2 || tc + hp > S.b - 0.2) continue;
        /* the platform's back edge by the ridge, its front as far down the slope as its width */
        const double qBack = S.half - (t < 5 ? 0.15 : 0.9), qFront = qBack - plat;
        if (qFront < 0.8) continue;
        double p0[3], p1[3];
        slope_pt(r, &S, tc, qBack, 0.0, p1);
        slope_pt(r, &S, tc, qFront, 0.0, p0);
        const double top = fmax(p1[1] + 0.12, ridgeY - 0.35);
        if (top - p0[1] < 0.25) continue;
        int ok = 1;
        float feet[4];
        for (int k = 0; k < 4 && ok; ++k) {
            const double tk = tc + (k & 1 ? hp - 0.06 : -hp + 0.06), qk = k & 2 ? qBack - 0.06 : qFront + 0.06;
            double f[3];
            slope_pt(r, &S, tk, qk, -0.04, f);
            if (!on_slab(d, r->hr->vol, f)) ok = 0;
            slope_pt(r, &S, tk, qk, 0.0, f);
            feet[k] = (float)(f[1] - top);
        }
        if (!ok) continue;
        double c[3];
        slope_pt(r, &S, tc, 0.5 * (qBack + qFront), 0.0, c);
        const double lo[3] = { c[0] - hp - 0.1, c[1] - 0.2, c[2] - hp - 0.1 }, hi[3] = { c[0] + hp + 0.1, top + HR_STAND_TOP + h, c[2] + hp + 0.1 };
        if (!hc_free(d, lo, hi)) continue;
        for (int i = 0; i <= 2 && ok; ++i)
            for (int j = 0; j <= 2 && ok; ++j)
                for (int l = 0; l < 3 && ok; ++l)
                    ok = clear_at(d, c[0] + (i - 1) * hp, top + 0.1 + h * l / 2.0, c[2] + (j - 1) * hp);
        if (!ok) continue;
        const double p[3] = { c[0], top, c[2] };
        hc_begin(d, r->u);
        hc_push_wall(d, p, S.m[0], S.m[1]);
        /* the legs: square posts from the tiles to the platform's underside */
        for (int k = 0; k < 4; ++k) {
            pm_push(d->pm);
            pm_translate(d->pm, k & 1 ? (float)(hp - 0.06) : (float)(-hp + 0.06), feet[k], k & 2 ? -(float)(hp - 0.06) : (float)(hp - 0.06));
            pm_scale(d->pm, 0.75f, -feet[k], 0.75f);
            pm_place(d->pm, PMK_R_FRAME_POST);
            pm_pop(d->pm);
        }
        pm_place(d->pm, PMK_R_STAND_TOP);
        pm_push(d->pm); pm_translate(d->pm, 0.0f, HR_STAND_TOP, 0.0f);
        hr_tank(d->pm, steel, size, 0.0f);
        pm_pop(d->pm);
        hc_pop(d);
        hc_done(d);
        hc_occupy(d, lo, hi);
        return 1;
    }
    return 0;
}

/* An aerial: lashed to the top of one of the unit's stacks, or on its ridge. */
static void pitched_aerial(RU *r) {
    DC *d = r->d;
    if (!ch(r->o, 0x151u, r->P.aerial)) return;
    const int cross = ch(r->o, 0x152u, r->P.cross);
    for (int i = 0; i < d->C->nstack; ++i) {
        const HsStack *s = &d->C->stack[i];
        if (s->unit != r->u) continue;
        const int end = ch(r->o, 0x153u, 0.5f) ? 1 : -1;
        const double p[3] = { s->x + end * (0.5 * s->w - 0.1), s->top + 0.03, s->z + 0.5 * s->d - 0.07 };
        const double lo[3] = { p[0] - 0.5, p[1], p[2] - 0.5 }, hi[3] = { p[0] + 0.5, p[1] + 2.8, p[2] + 0.5 };
        if (!hc_free(d, lo, hi)) continue;
        hc_begin(d, r->u);
        hc_push_wall(d, p, 0.0, -1.0);
        pm_rotate_y(d->pm, (float)(fr(r->o, 0x154u) * 6.2831853));
        pm_place(d->pm, cross ? PMK_R_AERIAL_CROSS : PMK_R_AERIAL_YAGI);
        hc_pop(d);
        hc_done(d);
        hc_occupy(d, lo, hi);
        return;
    }
    /* no stack: on the ridge near an end of its slice (a gable's) */
    Slope F;
    if (!slope_of(r, 1, &F) || r->hr->R.kind != HR_GABLE) return;
    const double tc = ch(r->o, 0x155u, 0.5f) ? F.a + 0.5 : F.b - 0.5;
    double p[3], under[3];
    slope_pt(r, &F, tc, F.half - 0.02, -0.06, under);
    if (!on_slab(d, r->hr->vol, under)) return;
    slope_pt(r, &F, tc, F.half, 0.02, p);
    const double lo[3] = { p[0] - 0.5, p[1], p[2] - 0.5 }, hi[3] = { p[0] + 0.5, p[1] + 2.8, p[2] + 0.5 };
    if (!hc_free(d, lo, hi) || !clear_at(d, p[0], p[1] + 0.5, p[2])) return;
    hc_begin(d, r->u);
    hc_push_wall(d, p, 0.0, -1.0);
    pm_place(d->pm, cross ? PMK_R_AERIAL_CROSS : PMK_R_AERIAL_YAGI);
    hc_pop(d);
    hc_done(d);
    hc_occupy(d, lo, hi);
}

/* A tank on a tall stand in the yard, behind the house or beside it (the African sheets' panels 1, 3-5): on the unit's own
 * plot, clear of its wings and extensions. */
static int yard_tank(RU *r) {
    DC *d = r->d;
    const HUnit *U = &d->g->unit[r->u];
    const Roof *R = &r->hr->R;
    double x0 = 1e30, x1 = -1e30, z1 = -1e30;
    for (int e = 0; e < R->W.n; ++e) { x0 = fmin(x0, R->W.p[e][0]); x1 = fmax(x1, R->W.p[e][0]); z1 = fmax(z1, R->W.p[e][1]); }
    const float sh = r->P.stand0 + (r->P.stand1 - r->P.stand0) * fr(r->o, 0x171u);
    const double rad = 0.5 * HR_STAND_W + 0.12, h = sh + HR_STAND_TOP + HR_TANK_H + 0.1, y = r->hr->dy;
    double cand[6][2];
    int n = 0;
    const double mid = 0.5 * (x0 + x1);
    cand[n][0] = mid + 1.2; cand[n++][1] = z1 + rad + 0.5;   /* the back yard */
    cand[n][0] = mid - 1.2; cand[n++][1] = z1 + rad + 0.5;
    cand[n][0] = mid; cand[n++][1] = z1 + rad + 1.5;
    cand[n][0] = x1 + rad + 0.3; cand[n++][1] = z1 - rad - 0.5;   /* the side yards, at their backs */
    cand[n][0] = x0 - rad - 0.3; cand[n++][1] = z1 - rad - 0.5;
    for (int c = 0; c < n; ++c) {
        const double x = cand[c][0], z = cand[c][1];
        if (x - rad < U->x0 + 0.2 || x + rad > U->x1 - 0.2 || z + rad > U->depth - 0.3 || z - rad < 0.5) continue;
        int ok = 1;
        for (int i = 0; i <= 2 && ok; ++i)
            for (int j = 0; j <= 2 && ok; ++j)
                for (int l = 0; l < 4 && ok; ++l) ok = clear_at(d, x + (i - 1) * rad, y + 0.1 + (h - 0.1) * l / 3.0, z + (j - 1) * rad);
        const double lo[3] = { x - rad, y, z - rad }, hi[3] = { x + rad, y + h, z + rad };
        if (!ok || !hc_free(d, lo, hi)) continue;
        const double p[3] = { x, y, z };
        place_tank(d, r->u, p, 0, 0.9f + 0.2f * fr(r->o, 0x172u), sh);
        hc_occupy(d, lo, hi);
        return 1;
    }
    return 0;
}

static void pitched_roof(RU *r) {
    DC *d = r->d;
    /* tanks first (on a stand in the yard where that is the custom, else a cradle by the ridge), then solar, then the
     * aerial on the stack */
    if (ch(r->o, 0x161u, r->P.tanks)) {
        int ok = ch(r->o, 0x165u, fminf(0.9f, 1.5f * r->P.stand)) && yard_tank(r);
        if (!ok) ok = pitched_tank(r);
        if (!ok) hc_repair(d, HDR_TANK, "no flat roof or clear back slope for its tank (%.0f)", r->u, 0.0);
    }
    if (ch(r->o, 0x162u, r->P.solar)) {
        int ok = 0;
        if (ch(r->o, 0x163u, r->P.ridge)) ok = ridge_canopy(r);
        /* panels on a slope: the back's mostly, the street's for some (the sheets show them both ways) */
        const int frontFirst = ch(r->o, 0x164u, 0.35f);
        for (int k = 0; k < 2 && !ok; ++k) {
            Slope S;
            if (slope_side(r, k ? !frontFirst : frontFirst, &S, 1)) ok = slope_panels(r, &S);
        }
        if (!ok) hc_repair(d, HDR_SOLAR, "no clear slope for its panels (%.0f)", r->u, 0.0);
    }
    pitched_aerial(r);
}

/* ---------------------------------------------------------------------------
 * HM6c1: the houses' own: air-con, a dish, the number by the door
 * ------------------------------------------------------------------------- */

/* By region (PLAN_REGION_*), at middling affluence (~/.claude/plans/residential-buildings.md "HM6c1"): condensers a house
 * (the whole part a chance of one more); the share of them on the street front; on a pad on the ground, not brackets;
 * their line sets in trunking; a dish */
static const float AC_N[PLAN_REGION_COUNT]     = { 0.6f, 0.06f, 0.6f, 1.5f, 2.5f, 1.5f, 2.5f, 0.3f, 0.4f };
static const float AC_FRONT[PLAN_REGION_COUNT] = { 0.0f, 0.0f, 0.5f, 0.4f, 0.6f, 0.5f, 0.5f, 0.2f, 0.4f };
static const float AC_PAD[PLAN_REGION_COUNT]   = { 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f };
static const float AC_DUCT[PLAN_REGION_COUNT]  = { 0.0f, 0.3f, 0.6f, 0.9f, 0.2f, 0.1f, 0.2f, 0.1f, 0.1f };
static const float DISH[PLAN_REGION_COUNT]     = { 0.12f, 0.35f, 0.3f, 0.15f, 0.15f, 0.4f, 0.7f, 0.35f, 0.35f };

/* The satellite a city's dishes look at, as a direction in the row's frame (x along its street, z in) and its elevation
 * (radians): a geostationary one near the city's longitude (the city's choice, within 30 degrees); its azimuth and
 * elevation from the city's latitude and longitude (world +x east, +z south). 0 if it is too low to see. */
static int dish_aim(const HGraph *g, double aim[2], double *elev) {
    const double D2R = PI_D / 180.0, phi = g->lat * D2R;
    const uint32_t city = hash_combine((uint32_t)(int)floorf(g->lat * 4.0f) * 0x9E37u, (uint32_t)(int)floorf(g->lon * 4.0f));
    double el = 0.0, az = 0.0;
    for (int t = 0; t < 2; ++t) {
        const double off = t ? 0.0 : (hash_float(hash_combine(city, 0xD15Bu)) * 2.0 - 1.0) * 30.0;
        const double dl = off * D2R, c = cos(dl) * cos(phi);
        el = atan2(c - 0.1513, sqrt(fmax(1e-9, 1.0 - c * c)));
        az = atan2(sin(dl), -sin(phi) * cos(dl));
        if (el > 10.0 * D2R) break;
    }
    if (el < 5.0 * D2R) return 0;
    const double wx = sin(az), wz = -cos(az);   /* the world's (x east, z south) */
    aim[0] = wx * g->tx + wz * g->tz;
    aim[1] = wx * g->nx + wz * g->nz;
    *elev = el;
    return 1;
}

/* The storeys of the unit's main as it stands: its floors' heights over the ground (y in the row's frame). */
static int unit_floors(const RU *r, double *f, int max) {
    const HGraph *g = r->d->g;
    const double y0 = r->hr->dy + g->plinth, top = r->v->eaves + r->hr->dy;
    int n = 0;
    for (double y = y0; n < max && y + 2.0 < top + 0.05; y += g->storeyH) f[n++] = y;
    return n;
}

/* A line set from a condenser at (s, y) on wall w (its valves on its +s side) up the wall into it by the room's ceiling:
 * trunking or lagged pipe, as far up as is clear; none where nothing is. */
static void ac_lines(RU *r, const Wall *w, double s, double y, double top, int duct, int side, double reach) {
    DC *d = r->d;
    const double x = s + side * (reach + 0.07), y0 = y + 0.12;
    double y1 = fmin(top, w->y1 - 0.12);
    while (y1 - y0 > 0.3 && !wall_clear(d, w, x - 0.05, x + 0.05, y0, y1, 0.09, 0.02)) y1 -= 0.25;
    if (y1 - y0 < 0.3) return;
    hc_begin(d, r->u);
    push_on(d, w, x, y0, 0.0);
    pm_scale(d->pm, 1.0f, (float)(y1 - y0), 1.0f);
    pm_place(d->pm, duct ? PMK_R_DUCT : PMK_R_LINESET);
    hc_pop(d);
    hc_done(d);
    wall_occupy(d, w, x - 0.05, x + 0.05, y0, y1, 0.09);
}

/* One condenser on wall w at s: on brackets with its foot at y, or on a pad on the ground (pad). */
static int ac_at(RU *r, const Wall *w, double s, double y, int pad, double room, int duct) {
    DC *d = r->d;
    const double hw = 0.5 * HR_AC_W + 0.05;
    if (pad) {
        /* the pad and the unit on it, out from the wall; nothing else in the way */
        if (!wall_clear(d, w, s - 0.55, s + 0.55, w->y0, w->y0 + HR_AC_PAD_H + HR_AC_H + 0.1, HR_AC_PAD_D + 0.05, 0.05)) return 0;
        hc_begin(d, r->u);
        push_on(d, w, s, w->y0, 0.0);
        pm_place(d->pm, PMK_R_AC_PAD);
        pm_translate(d->pm, 0.0f, HR_AC_PAD_H, 0.15f);
        pm_place(d->pm, PMK_R_AIRCON);
        hc_pop(d);
        hc_done(d);
        wall_occupy(d, w, s - 0.55, s + 0.55, w->y0, w->y0 + HR_AC_PAD_H + HR_AC_H + 0.1, HR_AC_PAD_D + 0.05);
        ac_lines(r, w, s, w->y0 + 0.1, w->y0 + 1.0, 0, fr(r->o, 0x6C0Au + (uint32_t)(s * 7.0)) < 0.5f ? -1 : 1, 0.55);
        return 1;
    }
    /* brackets under it (their plates down the wall 0.32 m); clear of windows: it sits under or beside one */
    if (!wall_clear(d, w, s - hw, s + hw, y - 0.34, y + HR_AC_H + 0.04, HR_AC_D + HR_AC_GAP + 0.08, 0.04)) return 0;
    hc_begin(d, r->u);
    push_on(d, w, s, y, 0.0);
    pm_place(d->pm, PMK_R_AC_BRACKET);
    pm_translate(d->pm, 0.0f, 0.0f, HR_AC_GAP);
    pm_place(d->pm, PMK_R_AIRCON);
    hc_pop(d);
    hc_done(d);
    wall_occupy(d, w, s - hw, s + hw, y - 0.34, y + HR_AC_H + 0.04, HR_AC_D + HR_AC_GAP + 0.08);
    const int side = fr(r->o, 0x6C0Bu + (uint32_t)(s * 7.0 + y * 3.0)) < 0.5f ? -1 : 1;
    ac_lines(r, w, s, y, room, duct, side, hw);
    /* HM6d2: its drip, from the drain at the end away from its lines down the wall under it (the shell's stain face) */
    Ctx *C = d->C;
    GROW(C->drip, C->ndrip, C->capdrip);
    HsDrip *dr = &C->drip[C->ndrip++];
    dr->unit = (int8_t)r->u; dr->kind = HSD_AC; dr->w = DRIP_W;
    dr->m[0] = w->m[0]; dr->m[1] = w->m[1]; dr->e[0] = w->e[0]; dr->e[1] = w->e[1]; dr->at = w->at;
    dr->a0 = s - side * (0.5 * HR_AC_W - 0.12) - 0.5 * DRIP_W;
    dr->y = y;
    dr->c0 = s - 0.5 * HR_AC_W; dr->c1 = s + 0.5 * HR_AC_W; dr->top = y + HR_AC_H;
    return 1;
}

static void aircons(RU *r) {
    DC *d = r->d;
    const HGraph *g = d->g;
    const int reg = home_style_region(g->style);
    if (reg < 0 || reg >= PLAN_REGION_COUNT) return;
    const float a = (float)clampd(g->affluence, 0.0, 1.0);
    float want = AC_N[reg] * (0.5f + 1.0f * a);
    if (r->cs->upkeep == HK_RUNDOWN) want *= 0.6f;
    int n = (int)want + (fr(r->o, 0x6C01u) < want - floorf(want) ? 1 : 0);
    if (n > 4) n = 4;
    if (n <= 0) return;
    const int pad = fr(r->o, 0x6C02u) < AC_PAD[reg] || (g->style == HS_JAPAN && fr(r->o, 0x6C02u) < 0.4f);
    const int duct = fr(r->o, 0x6C03u) < AC_DUCT[reg];
    double f[6];
    const int nf = unit_floors(r, f, 6);
    if (!nf) return;
    /* the walls in the owner's order: the back and sides first, the street front where the region hangs them there */
    int order[6], no = 0;
    const int front = fr(r->o, 0x6C04u) < AC_FRONT[reg];
    for (int i = 0; i < r->nw; ++i) if (!r->w[i].front) order[no++] = i;
    for (int i = no - 1; i > 0; --i) { const int j = (int)(fr(r->o, 0x6C05u + (uint32_t)i) * (float)(i + 1)); const int t = order[i]; order[i] = order[j]; order[j] = t; }
    /* ...where it does, its street front first for two of them (the rooms on the street's), the rest round the back */
    const int nback = no;
    if (front) for (int i = 0; i < r->nw; ++i) if (r->w[i].front) order[no++] = i;
    int placed = 0, onFront = 0;
    for (int t = 0; t < n; ++t) {
        int done = 0;
        /* each one a room's: an upper storey's first (the ground's for a pad), under its window or beside it */
        const int k0 = pad ? 0 : nf > 1 ? 1 + (int)(fr(r->o, 0x6C06u + (uint32_t)t) * (float)(nf - 1)) : 0;
        const int fronts = onFront < 2 ? no - nback : 0;
        for (int oi = 0; oi < fronts + nback && !done; ++oi) {
            const Wall *w = &r->w[oi < fronts ? order[nback + oi] : order[nback ? (oi - fronts + t) % nback : 0]];
            if (oi >= fronts && !nback) break;
            if (w->front && (pad || k0 == 0)) continue;   /* nothing on the ground at the street */
            for (int kk = 0; kk < nf && !done; ++kk) {
                const int k = (k0 + kk) % nf;
                if (pad && k) break;
                if (!pad && k == 0 && nf > 1 && w->front) continue;
                /* low under the windows first, then up beside them (the shophouse's and the RCC's, hung between the bays) */
                static const double UP[7] = { 0.22, 0.45, 1.0, 1.45, 1.9, 2.2, 2.45 };
                const double room = f[k] + 2.25;
                const double len = w->s1 - w->s0;
                if (len < HR_AC_W + 0.5) continue;
                const int steps = (int)((len - HR_AC_W - 0.3) / 0.3) + 1;
                const int start = (int)(fr(r->o, 0x6C07u + (uint32_t)(t * 7 + k)) * (float)steps);
                for (int hi = 0; hi < (pad ? 1 : 7) && !done; ++hi)
                    for (int j = 0; j < steps && !done; ++j) {
                        const double s = w->s0 + 0.15 + 0.5 * HR_AC_W + 0.3 * ((start + j) % steps);
                        done = ac_at(r, w, s, f[k] + UP[hi], pad, room, duct);
                        if (done && w->front) onFront++;
                    }
            }
        }
        if (done) placed++;
    }
    if (placed < n) hc_repair(d, HDR_WALLKIT, "room for %.0f of its condensers", r->u, (double)placed);
}

/* A dish: on a wall bracket under the eaves (a wall that faces the satellite), lashed to a stack, or on a stand on a
 * flat roof; aimed at the city's satellite. */
static void dish_place(DC *d, int u, const double p[3], const double aim[2], double el, float size) {
    const double ez[3] = { cos(el) * aim[0], sin(el), cos(el) * aim[1] }, ey[3] = { -sin(el) * aim[0], cos(el), -sin(el) * aim[1] };
    hc_begin(d, u);
    hc_push_yz(d, p, ey, ez);
    pm_scale(d->pm, size / HR_DISH_D, size / HR_DISH_D, size / HR_DISH_D);
    pm_place(d->pm, PMK_R_DISH);
    hc_pop(d);
    hc_done(d);
}
/* HM8b2: the blocks' kit's (home_block_kit.c) */
int  hc_dish_aim(const HGraph *g, double aim[2], double *elev) { return dish_aim(g, aim, elev); }
void hc_dish_place(DC *d, int u, const double p[3], const double aim[2], double el, float size) { dish_place(d, u, p, aim, el, size); }
static void dishes(RU *r) {
    DC *d = r->d;
    const HGraph *g = d->g;
    const int reg = home_style_region(g->style);
    if (reg < 0 || reg >= PLAN_REGION_COUNT) return;
    const float a = (float)clampd(g->affluence, 0.0, 1.0);
    float p = DISH[reg] * (reg == PLAN_REGION_UK ? 1.3f - 0.6f * a : 1.0f);
    if (r->cs->upkeep == HK_RUNDOWN) p *= 1.3f;
    if (!ch(r->o, 0x6D01u, fminf(p, 0.9f))) return;
    double aim[2], el;
    if (!dish_aim(g, aim, &el)) return;
    const float sizes[3] = { 0.45f, 0.6f, 0.8f };
    const float size = g->style == HS_JAPAN ? 0.45f : sizes[(int)(fr(r->o, 0x6D02u) * 2.999f)];
    const double reach = 0.5 * size + 0.15;
    /* a flat roof: on a stand at a deck's corner */
    Deck k;
    if (r->hr->R.kind == HR_FLAT && deck_of(r->hr, r->v, &k)) {
        for (int c = 0; c < 4; ++c) {
            const double x = c & 1 ? k.x1 - 0.6 : k.x0 + 0.6, z = c & 2 ? k.z0 + 0.6 : k.z1 - 0.6;
            if (!deck_clear(d, &k, x - 0.5, z - 0.5, x + 0.5, z + 0.5, HR_DISH_FOOT_H + reach)) continue;
            const double q[3] = { x, k.y, z }, top[3] = { x, k.y + HR_DISH_FOOT_H, z };
            hc_begin(d, r->u);
            hc_push_wall(d, q, 0.0, -1.0);
            pm_place(d->pm, PMK_R_DISH_FOOT);
            hc_pop(d);
            hc_done(d);
            dish_place(d, r->u, top, aim, el, size);
            const double lo[3] = { x - 0.6, k.y, z - 0.6 }, hi[3] = { x + 0.6, k.y + HR_DISH_FOOT_H + reach + 0.3, z + 0.6 };
            hc_occupy(d, lo, hi);
            return;
        }
    }
    /* a stack facing the satellite: its arm on the stack's face near the top */
    for (int i = 0; i < d->C->nstack; ++i) {
        const HsStack *s = &d->C->stack[i];
        if (s->unit != r->u || s->top - r->hr->dy < 3.0) continue;
        static const double M[4][2] = { { 0, -1 }, { 0, 1 }, { 1, 0 }, { -1, 0 } };
        for (int f = 0; f < 4; ++f) {
            if (M[f][0] * aim[0] + M[f][1] * aim[1] < -0.1) continue;
            const double out = M[f][0] ? 0.5 * s->w : 0.5 * s->d, wid = M[f][0] ? s->d : s->w;
            if (wid < 0.35) continue;
            const double y = s->top - 0.55;
            const double p[3] = { s->x + M[f][0] * out, y, s->z + M[f][1] * out };
            const double c[3] = { p[0] + M[f][0] * HR_DISH_ARM_Z, y + HR_DISH_ARM_Y - 0.06, p[2] + M[f][1] * HR_DISH_ARM_Z };
            const double lo[3] = { fmin(p[0], c[0]) - reach, y - 0.2, fmin(p[2], c[2]) - reach }, hi[3] = { fmax(p[0], c[0]) + reach, c[1] + reach, fmax(p[2], c[2]) + reach };
            if (!hc_free(d, lo, hi) || !clear_at(d, c[0] + aim[0] * 0.3, c[1], c[2] + aim[1] * 0.3)) continue;
            hc_begin(d, r->u);
            hc_push_wall(d, p, M[f][0], M[f][1]);
            pm_place(d->pm, PMK_R_DISH_ARM);
            hc_pop(d);
            hc_done(d);
            dish_place(d, r->u, c, aim, el, size);
            hc_occupy(d, lo, hi);
            return;
        }
    }
    /* a wall facing the satellite, high under the eaves (the street front's or a side's) */
    for (int pass = 0; pass < 2; ++pass)
        for (int i = 0; i < r->nw; ++i) {
            const Wall *w = &r->w[i];
            const double facing = w->m[0] * aim[0] + w->m[1] * aim[1];
            if (facing < (pass ? -0.17 : 0.3)) continue;
            const double y = w->y1 - 0.25 - HR_DISH_ARM_Y - reach;
            if (y < w->y0 + 2.4) continue;
            const double len = w->s1 - w->s0;
            for (int j = 0; j < 6; ++j) {
                const double s = w->s0 + 0.4 + (len - 0.8) * fr(r->o, 0x6D10u + (uint32_t)(i * 8 + j));
                if (!wall_clear(d, w, s - reach, s + reach, y - 0.15, y + HR_DISH_ARM_Y + reach, HR_DISH_ARM_Z + reach, 0.08)) continue;
                hc_begin(d, r->u);
                push_on(d, w, s, y, 0.0);
                pm_place(d->pm, PMK_R_DISH_ARM);
                hc_pop(d);
                hc_done(d);
                double c[3];
                wall_pt(w, s, y + HR_DISH_ARM_Y - 0.06, HR_DISH_ARM_Z, c);
                dish_place(d, r->u, c, aim, el, size);
                wall_occupy(d, w, s - reach, s + reach, y - 0.15, y + HR_DISH_ARM_Y + reach, HR_DISH_ARM_Z + reach);
                return;
            }
        }
    hc_repair(d, HDR_WALLKIT, "no wall, stack or deck facing its satellite for a dish (%.1f)", r->u, (double)size);
}

/* The number by the door: beside it about 1.5 m up (the side away from its light), else over it. */
static void house_number(RU *r) {
    DC *d = r->d;
    if (!r->dr) return;
    Wall w;
    if (!door_wall(r, &w)) return;
    float pw, ph;
    home_number_plate(d->g, r->u, &pw, &ph);
    const HsDoor *dr = r->dr;
    /* beside the door's surround (not a porch's: the number is on the house, by its door, under the porch's roof if it has
     * one), the side away from its light first, a hand's width off and further, at about eye height; then over the door */
    const double half = fmax(d->doorHalf[r->u], 0.5 * dr->w + 0.05), hw = 0.5 * pw + 0.03;
    static const double OFF[5] = { 0.03, 0.1, 0.25, 0.5, 0.9 }, UP[3] = { 1.45, 1.25, 1.7 };
    for (int t = 0; t < 36; ++t) {
        double s, yy;
        if (t < 30) {
            const int k = t % 2, o = (t / 2) % 5, j = t / 10;
            const int side = k == 0 ? (r->lightSide ? -r->lightSide : 1) : (r->lightSide ? r->lightSide : -1);
            s = dr->x + side * (half + OFF[o] + hw);
            yy = dr->y0 + UP[j] - 0.5 * ph;
        } else { s = dr->x; yy = fmax(dr->y1 + 0.06, d->doorTop[r->u] + 0.04) + 0.1 * (t - 30); }   /* over it, over its fanlight */
        if (!wall_clear_at(d, &w, s - hw, s + hw, yy - 0.03, yy + ph + 0.03, 0.04, 0.03, t >= 30)) continue;
        hc_begin(d, r->u);
        push_on(d, &w, s, yy, 0.0);
        pm_scale(d->pm, pw, ph, 0.012f);
        pm_place(d->pm, PMK_R_NUMBER);
        hc_pop(d);
        hc_done(d);
        wall_occupy(d, &w, s - hw, s + hw, yy - 0.03, yy + ph + 0.03, 0.04);
        return;
    }
    hc_repair(d, HDR_WALLKIT, "no room by its door for its number (%.0f)", r->u, 0.0);
}

/* ---------------------------------------------------------------------------
 * HM6c2: the unit's bins. What a household puts out by its region's way of collecting (docs/residential-target.md
 * "The street's"), lined up by the gate: inside the front boundary, against the house's front, down the side gap, or
 * outside on the pavement. Each stands where nothing is (the house's solids, the boundary, the kit already set down),
 * off the path, the drive and the gates; src/city/homes.c sets it on the ground where it stands. A bin's colours ride
 * in its instance's part (house.glsl PMAT_HBIN: the body's low four bits, the lid's high four).
 * ------------------------------------------------------------------------- */

enum { BC_BLACK = 0, BC_GREY, BC_GREEN, BC_BLUE, BC_BROWN, BC_PALE, BC_GALV, BC_DRUM, BC_LIME, BC_ORANGE,
       BC_SACK, BC_SACK_WHITE, BC_SACK_BLUE, BC_MAROON, BC_PURPLE };
typedef struct BinItem { int module; float sx, sy, sz, yaw; uint8_t body, lid; } BinItem;
#define BIN_MAX 5

/* an item's footprint about its frame's origin (x across, z0..z1 deep: a wheelie bin's wheels and hinge stand out
 * behind it) and its height, at its scale */
static void bin_box(const BinItem *b, double *hw, double *z0, double *z1, double *h) {
    switch (b->module) {
    case PMK_R_WHEELIE: *hw = 0.32 * b->sx; *z0 = -0.42 * b->sz; *z1 = 0.39 * b->sz; *h = HR_BIN_H * b->sy; break;
    case PMK_R_DUSTBIN: *hw = 0.28 * b->sx; *z0 = -0.28 * b->sz; *z1 = 0.28 * b->sz; *h = HR_DUSTBIN_H * b->sy; break;
    case PMK_R_BASKET:  *hw = 0.5 * HR_BASKET_W + 0.02; *z0 = -0.5 * HR_BASKET_D - 0.02; *z1 = 0.5 * HR_BASKET_D + 0.02; *h = HR_BASKET_H; break;
    default:            *hw = 0.27 * b->sx; *z0 = -0.27 * b->sz; *z1 = 0.27 * b->sz; *h = HR_SACK_H * b->sy; break;   /* a sack, any way round */
    }
}

static int add_item(BinItem *it, int n, int module, float s, uint8_t body, uint8_t lid) {
    if (n >= BIN_MAX) return n;
    it[n] = (BinItem){ module, s, s, s, 0.0f, body, lid };
    return n + 1;
}
static int add_sacks(BinItem *it, int n, uint32_t o, int k) {
    for (int i = 0; i < k && n < BIN_MAX; ++i) {
        const float c = fr(o, 0x51u + (uint32_t)i);
        const uint8_t col = c < 0.7f ? BC_SACK : c < 0.85f ? BC_SACK_WHITE : BC_SACK_BLUE;
        const float s = 0.8f + 0.35f * fr(o, 0x61u + (uint32_t)i);
        it[n] = (BinItem){ PMK_R_SACK, s, s * (0.85f + 0.3f * fr(o, 0x71u + (uint32_t)i)), s, 6.2832f * fr(o, 0x81u + (uint32_t)i), col, col };
        n++;
    }
    return n;
}

/* What unit r's household puts out, by its region and its style, and where it goes first: 0 inside the front boundary,
 * 1 outside it on the pavement. */
static int bin_items(const RU *r, BinItem *it, int *outside) {
    const HGraph *g = r->d->g;
    const uint32_t o = hash_combine(r->o, 0xB1A0u);
    const float a = (float)clampd(g->affluence, 0.0, 1.0);
    const int rundown = r->cs->upkeep == HK_RUNDOWN;
    int n = 0;
    *outside = 0;
    switch (g->region) {
    case PLAN_REGION_UK: {   /* wheelie bins: the general's black or grey, recycling's blue lid, the garden's brown or green */
        if (g->style == HS_TENEMENT || !ch(o, 1, 0.9f)) return 0;   /* (a tenement's are the back court's) */
        const uint8_t gen = ch(o, 2, 0.6f) ? BC_BLACK : BC_GREY;
        n = add_item(it, n, PMK_R_WHEELIE, 1.0f, gen, gen);
        if (ch(o, 3, 0.85f)) n = ch(o, 4, 0.3f) ? add_item(it, n, PMK_R_WHEELIE, 1.0f, BC_BLUE, BC_BLUE) : add_item(it, n, PMK_R_WHEELIE, 1.0f, gen, BC_BLUE);
        if (ch(o, 5, 0.25f + 0.35f * a)) n = add_item(it, n, PMK_R_WHEELIE, 1.0f, ch(o, 6, 0.5f) ? BC_BROWN : BC_GREEN, ch(o, 7, 0.5f) ? BC_BROWN : BC_GREEN);
        if (ch(o, 8, 0.12f)) n = add_item(it, n, PMK_R_WHEELIE, 1.0f, gen, ch(o, 9, 0.5f) ? BC_MAROON : BC_PURPLE);
        if (rundown && ch(o, 10, 0.5f)) n = add_sacks(it, n, o, 1 + (int)(fr(o, 11) * 2.0f));
        break;
    }
    case PLAN_REGION_NA: {   /* 96 gallon carts: trash, recycling */
        if (!ch(o, 1, 0.85f)) return 0;
        const float c = fr(o, 2);
        const uint8_t t = c < 0.45f ? BC_BLACK : c < 0.75f ? BC_GREY : BC_GREEN;
        n = add_item(it, n, PMK_R_WHEELIE, 1.1f, t, t);
        if (ch(o, 3, 0.85f)) n = ch(o, 4, 0.5f) ? add_item(it, n, PMK_R_WHEELIE, 1.1f, BC_BLUE, BC_BLUE) : add_item(it, n, PMK_R_WHEELIE, 1.1f, t, BC_BLUE);
        if (ch(o, 5, 0.2f)) n = add_item(it, n, PMK_R_WHEELIE, 1.1f, BC_GREEN, BC_GREEN);
        break;
    }
    case PLAN_REGION_SEA: {  /* Malaysia's green 120 litre bin outside the gate; the shophouse's on its five-foot way */
        if (!ch(o, 1, g->style == HS_SHOPHOUSE ? 0.45f : 0.7f)) return 0;
        n = add_item(it, n, PMK_R_WHEELIE, 0.82f, BC_LIME, BC_LIME);
        it[0].sz = 0.76f;
        if (rundown && ch(o, 2, 0.5f)) n = add_sacks(it, n, o, 1);
        *outside = 1;
        break;
    }
    case PLAN_REGION_SAS: {  /* a plastic dustbin inside the gate; sacks */
        if (ch(o, 1, 0.5f)) {
            const float c = fr(o, 2);
            const uint8_t b = c < 0.35f ? BC_BLUE : c < 0.65f ? BC_GREEN : c < 0.85f ? BC_GREY : BC_ORANGE;
            n = add_item(it, n, PMK_R_DUSTBIN, 0.9f, b, b);
        }
        if (ch(o, 3, 0.3f + (rundown ? 0.2f : 0.0f))) n = add_sacks(it, n, o, 1 + (int)(fr(o, 4) * 2.0f));
        break;
    }
    case PLAN_REGION_MENA: { /* sacks outside the gate for the night's collection; a dustbin */
        if (ch(o, 1, 0.3f)) n = add_item(it, n, PMK_R_DUSTBIN, 1.0f, ch(o, 2, 0.6f) ? BC_GREY : BC_GALV, ch(o, 2, 0.6f) ? BC_GREY : BC_GALV);
        if (ch(o, 3, 0.45f)) n = add_sacks(it, n, o, 1 + (int)(fr(o, 4) * 3.0f));
        *outside = 1;
        break;
    }
    case PLAN_REGION_SSA: {  /* a steel drum for a bin, rusting; sacks */
        if (ch(o, 1, 0.55f)) {
            const uint8_t b = ch(o, 2, 0.5f) ? BC_DRUM : BC_GALV;
            n = add_item(it, n, PMK_R_DUSTBIN, 1.0f, b, b);
            it[n - 1].sx = it[n - 1].sz = 1.12f; it[n - 1].sy = 1.2f;
        }
        if (ch(o, 3, 0.3f + (rundown ? 0.2f : 0.0f))) n = add_sacks(it, n, o, 1 + (int)(fr(o, 4) * 2.0f));
        *outside = ch(o, 5, 0.5f);
        break;
    }
    case PLAN_REGION_LAT: {  /* Brazil's basket on its post by the gate, sacks in it or under it */
        if (ch(o, 1, 0.55f)) n = add_item(it, n, PMK_R_BASKET, 1.0f, 0, 0);
        if (ch(o, 2, 0.3f)) n = add_sacks(it, n, o, 1 + (int)(fr(o, 3) * 2.0f));
        *outside = 1;
        break;
    }
    case PLAN_REGION_EAS: {  /* Japan takes its rubbish to the street's collection points; China and Korea a dustbin */
        if (g->style == HS_JAPAN || !ch(o, 1, 0.3f)) return 0;
        const float c = fr(o, 2);
        const uint8_t b = c < 0.4f ? BC_GREEN : c < 0.7f ? BC_BLUE : BC_GREY;
        n = add_item(it, n, PMK_R_DUSTBIN, 0.9f, b, b);
        *outside = ch(o, 3, 0.5f);
        break;
    }
    case PLAN_REGION_SEU: {  /* the street's communal containers take most; a small bin by a few doors */
        if (!ch(o, 1, 0.15f)) return 0;
        const uint8_t b = ch(o, 2, 0.5f) ? BC_GREY : BC_GREEN;
        n = add_item(it, n, PMK_R_DUSTBIN, 0.8f, b, b);
        *outside = home_style_street(g->style);
        break;
    }
    default: break;
    }
    /* a street-line front has no yard: everything outside */
    if (home_style_street(g->style)) *outside = 1;
    return n;
}

/* Whether a footprint (the row's frame) lies on unit u's path, drive or car (with a margin), or, at the front, before a
 * gate's opening, where its leaves swing and people pass. */
static int bin_in_way(const HGraph *g, int u, const double lo[3], const double hi[3], int gates) {
    for (int i = 0; i < g->nsite; ++i) {
        const HSite *s = &g->site[i];
        if (s->unit != u || (s->kind != HE_PATH && s->kind != HE_DRIVE && s->kind != HE_CAR)) continue;
        if (hi[0] > s->x0 - 0.15 && lo[0] < s->x1 + 0.15 && hi[2] > s->z0 - 0.15 && lo[2] < s->z1 + 0.15) return 1;
    }
    if (gates)
        for (int i = 0; i < g->ngate; ++i) {
            const HGate *gt = &g->gate[i];
            if (hi[0] > gt->x - 0.5 * gt->w - 0.2 && lo[0] < gt->x + 0.5 * gt->w + 0.2) return 1;
        }
    return 0;
}

/* Lines the items up along a run: from (x, z) along (ex, ez) for len metres, facing (mx, mz) (their fronts; their
 * backs to the wall), the ground at y. Each where it is clear; returns how many were placed. kind: 0 inside the front
 * yard (the plot, off the path), 1 the pavement (the unit's frontage, in front of the boundary), 2 the side gap. */
static int bin_run(RU *r, BinItem *it, int n, int *done, double x, double z, double ex, double ez, double mx, double mz, double len,
                   int kind) {
    DC *d = r->d;
    const HGraph *g = d->g;
    const HUnit *U = &g->unit[r->u];
    const double y = r->hr->dy;
    int placed = 0;
    double cur = 0.0;
    for (int i = 0; i < n; ++i) {
        if (done[i]) continue;
        double hw, z0, z1, h;
        bin_box(&it[i], &hw, &z0, &z1, &h);
        int got = 0;
        for (; cur + 2.0 * hw <= len + 1e-6 && !got; cur += 0.15)
          for (int k = 0; k < 3 && !got; ++k) {
            /* the frame: its origin at the item's middle along the run, its back z0 off the wall line (and a little more,
             * past what stands along it: a pier, a step's end) */
            const double c = cur + hw, off = 0.15 * k;
            const double px = x + ex * c + mx * (off - z0), pz = z + ez * c + mz * (off - z0);
            double lo[3] = { 1e30, y, 1e30 }, hi[3] = { -1e30, y + h, -1e30 };
            int ok = 1;
            for (int a = 0; a <= 2 && ok; ++a)
                for (int b = 0; b <= 2 && ok; ++b) {
                    const double sa = -hw + hw * a, sb = z0 + (z1 - z0) * 0.5 * b;
                    const double qx = px + ex * sa + mx * sb, qz = pz + ez * sa + mz * sb;
                    lo[0] = fmin(lo[0], qx); hi[0] = fmax(hi[0], qx); lo[2] = fmin(lo[2], qz); hi[2] = fmax(hi[2], qz);
                    for (int l = 0; l < 3 && ok; ++l) ok = clear_at(d, qx, y + 0.08 + (h - 0.1) * 0.5 * l, qz);
                }
            if (!ok) continue;
            if (lo[0] < U->x0 + 0.05 || hi[0] > U->x1 - 0.05) continue;
            if (kind == 1 ? (hi[2] > 0.0 || lo[2] < -1.3) : (lo[2] < 0.05 || hi[2] > U->depth - 0.05)) continue;
            if (bin_in_way(g, r->u, lo, hi, kind != 2)) continue;
            /* not across a shop's front, but beside the piers at its unit's ends */
            if (kind == 1 && U->shopX1 > U->shopX0 && hi[0] > U->shopX0 - 0.1 && lo[0] < U->shopX1 + 0.1 &&
                lo[0] > U->x0 + 0.9 && hi[0] < U->x1 - 0.9) continue;
            if (!hc_free(d, lo, hi)) continue;
            hc_begin(d, r->u);
            const double p[3] = { px, y, pz };
            hc_push_wall(d, p, mx, mz);
            if (it[i].yaw != 0.0f) pm_rotate_y(d->pm, it[i].yaw);
            pm_scale(d->pm, it[i].sx, it[i].sy, it[i].sz);
            d->pm->part = (uint8_t)(it[i].body | it[i].lid << 4);
            pm_place(d->pm, it[i].module);
            d->pm->part = 0;
            hc_pop(d);
            hc_done(d);
            hc_occupy(d, lo, hi);
            done[i] = 1;
            placed++;
            cur += 2.0 * hw + 0.05;
            got = 1;
          }
    }
    return placed;
}

static void bins(RU *r) {
    DC *d = r->d;
    const HGraph *g = d->g;
    BinItem it[BIN_MAX];
    int outside;
    const int n = bin_items(r, it, &outside);
    if (!n) return;
    int done[BIN_MAX] = { 0 }, left = n;
    const HUnit *U = &g->unit[r->u];
    const double front = r->v->z0;   /* the main's front wall */
    /* the gate (the path's first, else a drive's), else the door: the runs start beside it */
    double gx = r->dr ? r->dr->x : 0.5 * (U->x0 + U->x1), gw = r->dr ? r->dr->w : 1.0;
    for (int i = 0; i < g->ngate; ++i)
        if (g->gate[i].unit == r->u && (!g->gate[i].drive || gw <= 1.0)) { gx = g->gate[i].x; gw = g->gate[i].w; if (!g->gate[i].drive) break; }
    const double L = 3.2;
    /* the front boundary's depth into the yard: its thickness, its piers' */
    double zb = 0.05, pw = 0.0;
    if (g->bset.drawn) {
        for (int i = 0; i < g->nbound; ++i) {
            const HBound *b = &g->bound[i];
            if (b->role == HBR_FRONT && home_bound_drawn(g, b)) zb = fmax(zb, home_bound_thick(b) + 0.04);
        }
        pw = g->bset.pierW;
        if (pw > 0.0) zb = fmax(zb, pw + 0.02);
    }
    for (int pass = 0; pass < 2 && left > 0; ++pass) {
        const int out = pass == 0 ? outside : !outside;
        if (out) {
            /* the pavement, in front of the boundary (or the house's street wall), either side of the gate */
            const double zw = home_style_street(g->style) ? fmin(front, 0.0) : 0.0;
            for (int s = 0; s < 2 && left > 0; ++s) {
                const double dir = (s == 0) == ch(r->o, 0xB1, 0.5f) ? 1.0 : -1.0;
                left -= bin_run(r, it, n, done, gx + dir * (0.5 * gw + 0.25), zw - 0.03, dir, 0.0, 0.0, -1.0, L, 1);
            }
            /* a street-line front's: by the piers at its ends */
            if (home_style_street(g->style))
                for (int s = 0; s < 2 && left > 0; ++s)
                    left -= bin_run(r, it, n, done, s == 0 ? U->x0 + 0.08 : U->x1 - 0.08, zw - 0.03, s == 0 ? 1.0 : -1.0, 0.0, 0.0, -1.0, 1.6, 1);
            continue;
        }
        if (home_style_street(g->style) || front < 1.0) continue;   /* no front yard to keep them in */
        /* inside the front boundary either side of the gate, their backs to it */
        for (int s = 0; s < 2 && left > 0; ++s) {
            const double dir = (s == 0) == ch(r->o, 0xB2, 0.5f) ? 1.0 : -1.0;
            left -= bin_run(r, it, n, done, gx + dir * (0.5 * gw + 0.2), zb, dir, 0.0, 0.0, 1.0, L, 0);
        }
        /* against the house's front, either side of its door */
        if (left > 0 && front > 1.9 && r->dr)
            for (int s = 0; s < 2 && left > 0; ++s) {
                const double dir = s == 0 ? 1.0 : -1.0;
                left -= bin_run(r, it, n, done, r->dr->x + dir * (d->doorHalf[r->u] + 0.45), front - 0.03, dir, 0.0, 0.0, -1.0, L, 0);
            }
        /* down a side gap, their backs to the house's side wall, from its front corner in */
        for (int s = 0; s < 2 && left > 0; ++s) {
            const double wx = s == 0 ? r->v->x0 : r->v->x1;
            const double gap = s == 0 ? wx - U->x0 : U->x1 - wx;
            if (gap < 0.95) continue;
            left -= bin_run(r, it, n, done, wx + (s == 0 ? -0.03 : 0.03), front + 0.3, 0.0, 1.0, s == 0 ? -1.0 : 1.0, 0.0, L, 2);
        }
    }
    if (left > 0) hc_repair(d, HDR_WALLKIT, "no room for its bins (%.0f left)", r->u, (double)left);
}

/* ---------------------------------------------------------------------------
 * The driver
 * ------------------------------------------------------------------------- */

void hs_retrofit(DC *d) {
    const HGraph *g = d->g;
    if (!home_retrofit_style(g->style)) return;
    /* porch posts: kept clear (they are the kit's, not solids) */
    for (int i = 0; i < d->C->npost; ++i) {
        const HsPost *p = &d->C->post[i];
        const double lo[3] = { p->x - 0.15, p->y0, p->z - 0.15 }, hi[3] = { p->x + 0.15, p->y1, p->z + 0.15 };
        hc_occupy(d, lo, hi);
    }
    for (int u = 0; u < g->nunit && u < HG_MAX_UNITS; ++u) {
        RU r;
        memset(&r, 0, sizeof(r));
        r.d = d; r.u = u;
        r.cs = &d->C->cs[u];
        r.lean = r.cs->lean;
        r.o = hash_combine(g->unit[u].seed, 0x2E7Fu);
        profile(g, u, r.cs, &r.P);
        for (int i = 0; i < d->C->nroof && !r.hr; ++i) {
            const HsRoof *hr = &d->C->roof[i];
            if (hr->unit == u && hc_is_house_body(g->vol[hr->vol].role) && hr->R.W.n == 4) r.hr = hr;
        }
        if (!r.hr) continue;
        r.v = home_unit_vol(g, r.hr->vol, u, &r.vOwn);
        r.nw = unit_walls(d, r.hr, r.w, 6);
        for (int i = 0; i < d->C->ndoor; ++i) if (d->C->door[i].unit == u && !r.dr) r.dr = &d->C->door[i];
        for (int i = 0; i < d->C->ndoor; ++i) if (d->C->door[i].unit == u && !d->C->door[i].porch) r.dr = &d->C->door[i];
        const uint32_t n0 = inst_n(d);
        /* the roof first (its pieces are the biggest), then the door's, then the walls' */
        const int flat = r.hr->R.kind == HR_FLAT;
        if (flat) flat_roof(&r, 0);
        else pitched_roof(&r);
        door_light(&r);
        door_gate(&r);
        door_meter(&r);
        house_number(&r);
        bins(&r);
        /* HM10b1: North America's service runs in place of its risers */
        if (home_style_region(g->style) == PLAN_REGION_NA) service_run(&r);
        else risers(&r);
        if (flat) flat_roof(&r, 1);
        aircons(&r);
        dishes(&r);
        vines(&r);
        eaves_led(&r);
        porch_breeze(&r);
        d->D->st.retrofit += placed_since(d, n0);
    }
}
