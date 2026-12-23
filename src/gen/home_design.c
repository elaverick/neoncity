#include "home.h"
#include "hash.h"
#include <math.h>
#include <string.h>

/* ===========================================================================
 * North America's retrofit designs (residential roadmap HM10b, ~/.claude/plans/residential-buildings.md "HM10b"; the user,
 * 2026-12-20: one design per panel of the triple-decker's, colonial's and craftsman's sheets, docs/reference/
 * international-residential; their features and proportions listed in docs/residential-panels-na.md).
 *
 * HM10b0 builds the contract and the harness: the table below (each panel's design, what stands in for it until HM10b2-b4
 * build it, and the panel's camera) and the force the harness sets. The stand-ins are the generic kinds, makes and forms
 * HM5n3b1 and HM10 mapped each panel to (home_insert.c's IST comments): forcing one shows today's nearest from its panel's
 * view, the baseline each design is measured against.
 *
 * The cameras, measured off the panels (HM10b0): the vanishing points of the fronts' and sides' horizontal lines put the
 * horizon and the field of view, the house's own heights (a storey ~3 m, the triple-decker's eaves ~11.5 m) the eye. The
 * triple-decker's six share one camera (its landmarks agree within a few pixels); the colonial's and craftsman's are close
 * within a sheet but not the same (colonial 4 is seen from its left). The sheets are drawings: their perspective is not
 * exact (lines at one height disagree by a few degrees), so each figure is good to about 15%.
 * ========================================================================= */

#define K(k) (uint16_t)(1u << (k))
/* the triple-decker's camera: 23 degrees off its front, its right side in view, the eye 1.6 m, a 24 degree field (a long
 * lens: the panel's eye stands ~37 m off the near corner), the horizon 0.84 down the frame */
#define TD_CAM(mid, fill, top) +1, 23.0f, 1.6f, 24.0f, 0.84f, mid, fill, top
/* the colonial's: near square on (14 degrees, its right end and the garage wing in view), the eye 1.2 m, 22 degrees; the
 * house and its garage wing fill the frame, the garage cut by its right edge */
#define COL_CAM(off, mid, fill, top) +1, off, 1.2f, 22.0f, 0.82f, mid, fill, top
/* the craftsman's: 32 degrees off, its right side in view, the eye low (0.8 m over the pavement: its yard stands raised
 * behind a retaining wall), 30 degrees */
#define CR_CAM(mid, fill, top) +1, 32.0f, 0.8f, 30.0f, 0.85f, mid, fill, top

static const HDesign DESIGNS[] = {
    /* the triple-decker (HS_TRIPLEDECKER) */
    { HS_TRIPLEDECKER, 1, 0, -1, -1, 0, "the house as built", "the house as built", -1, TD_CAM(0.52f, 0.82f, 0.06f) },
    /* (HM10b2a: 2 and 3 built, their own; the porch stack marks their hand, the bay's or the drum's across it) */
    { HS_TRIPLEDECKER, 2, 0, -1, -1, HDF_STACK, "the concrete stack and front: the porch stack rebuilt in concrete with breeze panels, "
      "the front clad in concrete and brick, a flat roof", "built (HM10b2a)", -1, TD_CAM(0.52f, 0.83f, 0.11f) },
    { HS_TRIPLEDECKER, 3, 0, -1, -1, 0, "the drum: a concrete drum the full height in the bay's place, "
      "ribbon glass, louvres, the stack rebuilt in steel under a cantilevered slab", "built (HM10b2a)", -1, TD_CAM(0.53f, 0.81f, 0.12f) },
    /* (HM10b2b: 4, 5 and 6 built, their own: the porch stack marks their hand, the bay's or the tower's across it) */
    { HS_TRIPLEDECKER, 4, 0, -1, -1, 0, "the buttresses: two raked concrete buttresses flanking the stack, "
      "breeze block in cutouts through the inner one, a solar canopy on a flat roof", "built (HM10b2b)", -1, TD_CAM(0.50f, 0.86f, 0.17f) },
    { HS_TRIPLEDECKER, 5, 0, -1, -1, 0, "the cornice slab: the gable replaced by a flat roof under a deep bracketed cornice, "
      "the stack's posts square concrete piers", "built (HM10b2b)", -1, TD_CAM(0.53f, 0.81f, 0.07f) },
    { HS_TRIPLEDECKER, 6, 0, -1, -1, 0, "the tower: a solid concrete tower with a breeze strip, slits and a "
      "raked buttress, the door at its foot, a flat slab cantilevered over the stack", "built (HM10b2b)", -1, TD_CAM(0.52f, 0.82f, 0.12f) },
    /* the colonial (HS_BUILDERCOLONIAL) */
    { HS_BUILDERCOLONIAL, 1, 0, -1, -1, 0, "the house as built", "the house as built", +1, COL_CAM(14.0f, 0.52f, 0.98f, 0.23f) },
    { HS_BUILDERCOLONIAL, 2, K(HI_TOWER), HIF_SCREEN, -1, 0, "the breeze tower: a concrete tower between the main and the garage, "
      "ornamented breeze block across its front from the first floor up, its top about the ridge's height, a tank on it", "built (HM10b3a)", +1, COL_CAM(14.0f, 0.52f, 0.98f, 0.23f) },
    { HS_BUILDERCOLONIAL, 3, K(HI_TOWER), HIF_CONCRETE, -1, 0, "the stone mass and glass room: the end chimney breast in crazy paving, "
      "outside the gable wall, its shoulders weathered back to a stack over the ridge with a header tank on its cap; a thin slab at "
      "the first floor carrying a glass room against it and a box room behind, over the garage set back behind the stack; the "
      "ground floor built out under a lean-to, the front gable's section out over the door; a tank and vessel on the roof, pipes "
      "down the stack (the lab's mock-up)", "built (HM10b3a)", +1, COL_CAM(14.0f, 0.52f, 0.98f, 0.24f) },
    { HS_BUILDERCOLONIAL, 4, K(HI_TOWER), HIF_CONCRETE, -1, 0, "the sunroom: a glazed room at the first floor across the main's end "
      "away from the garage, out past the front and the end wall, on a cast slab under a deep cast band, a box on its inner end, "
      "a low hipped roof and a stack box behind; the corner under it clad; a tank between aerials on the ridge (the lab's "
      "mock-up)", "built (HM10b3b1)", -1, -1, 30.0f, 1.2f, 26.0f, 0.82f, 0.50f, 0.97f, 0.19f },
    { HS_BUILDERCOLONIAL, 5, K(HI_TOWER), HIF_CONCRETE, -1, 0, "the arch: the main's middle rebuilt as a cast frame, piers either "
      "side of a round-headed opening under a steep gable to the ridge, a two-storey glazed entrance in it (a double door, a cast "
      "box across at the first floor, an arched window over), low cast walls before it; the garage converted to a narrow wing of "
      "rooms behind breeze screens, a balcony on it and an upper storey set back; a plant box and an aerial on the ridge, its "
      "pipes down to the balcony (the lab's mock-up)", "built (HM10b3b2)", +1, COL_CAM(10.0f, 0.52f, 0.97f, 0.16f) },
    { HS_BUILDERCOLONIAL, 6, K(HI_TOWER), HIF_CONCRETE, -1, 0, "the pylons and the service tower: two tapered cast pylons before "
      "the front, a cast beam on each rising back to the wall, a frosted glass lean-to on them the front's length to the tower, "
      "the door under it; a raised terrace behind a low wall, its steps up in front of the tower; the cast tower at the garage's "
      "end in three: its front part proud, its top rising up the roof, lit slits in its side; the slim shaft behind it over the "
      "ridge, a steel tank on its cap, its pipes down into the garage's roof before a lower tower at the dormers' height; "
      "side-gabled, two gabled dormers (the lab's mock-up, the board's)", "built (HM10b3b3)",
      +1, COL_CAM(14.0f, 0.52f, 0.97f, 0.21f) },
    /* the craftsman (HS_CRAFTSMAN) */
    { HS_CRAFTSMAN, 1, 0, -1, -1, 0, "the house as built", "the house as built", 0, CR_CAM(0.49f, 0.93f, 0.20f) },
    /* (HM10b4a1: 2 built, its own: the box marks its hand, the block's end) */
    { HS_CRAFTSMAN, 2, K(HI_BOX), HIF_CONCRETE, -1, HDF_HUNG, "the added storey: the gable narrowed, the rest a two-storey block in "
      "precast panels, its upper storey's front a box out over the veranda's roof (a framed corner window, a timber louvre panel, "
      "an overhanging slab); a timber deck on the gable's roof beside it, a glass hatch in it, a rail round it and a solar awning "
      "over it; tanks and an aerial on the box, a big pipe down the block's side to a meter (the lab's mock-up)", "built (HM10b4a1)",
      +1, CR_CAM(0.48f, 0.90f, 0.33f) },
    /* (HM10b4b: 3 built, its own: the block marks its hand) */
    { HS_CRAFTSMAN, 3, K(HI_BOX), HIF_CONCRETE, -1, HDF_SCREEN, "the cantilevered section: the front gable kept, its end a "
      "flat-roofed precast block rising through the roof, its roof slab on braces; a loggia in its front behind a breeze-X lattice "
      "to the raked wall, a slab leaning in from its foot past the end wall; a precast section over the veranda on its first piers "
      "and a raked strut; the door by the block between precast cheeks; tanks, tilted solar and an aerial on the block (the lab's "
      "mock-up)", "built (HM10b4b)", +1, CR_CAM(0.50f, 0.95f, 0.21f) },
    /* (HM10b4b: 4 built, its own: the dormer marks its hand) */
    { HS_CRAFTSMAN, 4, K(HI_BOX), HIF_GLASS, -1, 0, "the attic room and the glazed gable: a band of glass across the front gable "
      "under its truss; a flat-roofed room of the house's boards astride the ridge behind it, bands of lights stepping over the "
      "roofs round it, on small brackets; a wall dormer at one end, its ridge in line with the room's roof; the stack behind with "
      "two tanks and their pipes; a precast beam over the veranda from end to end, round the corner pier and back along the side as "
      "a canopy with a rack of solar panels on it; a boxed room of timber louvres at the dormer's end (the lab's mock-up)",
      "built (HM10b4b)", +1, CR_CAM(0.48f, 0.95f, 0.10f) },
    /* (HM10b4b: 5 built, its own: the bay marks its hand) */
    { HS_CRAFTSMAN, 5, K(HI_BOX), HIF_GLASS, -1, HDF_RUBBLE, "the half-round bay: hipped, the front slope carried down over the "
      "veranda; the bay round the front's corner over both floors' height, a little out past the end wall: rubble to the sill, "
      "casements in timber frames round it, breeze X blocks over its part by the end wall, a head band to the soffit; the hip's "
      "corner over it rounded into a cone, downlights in its soffit; the veranda on two piers under a timber beam; a shed dormer "
      "in the front slope; two tanks on a plant base behind the ridge, their pipes over the end wall's eave down to a meter; a steel "
      "gate at that end of the garden wall (the lab's mock-up)", "built (HM10b4b)", +1, CR_CAM(0.49f, 0.95f, 0.23f) },
    /* (HM10b4a2: 6 built, its own: the box marks its hand, the annexe's end) */
    { HS_CRAFTSMAN, 6, K(HI_BOX), HIF_CONCRETE, -1, HDF_HUNG, "the cantilever and the service column: two storeys, the upper in "
      "brick under a flat precast eave slab on knee braces; a precast box out over the veranda at one end (a solid parapet, the "
      "corner glazed); a timber deck on the roof under a solar awning, a rail round it, the stair head behind the box with its "
      "door onto the deck and two tanks on it; a steel vessel and big pipes down the end wall; a two-storey front-gabled annexe "
      "beside it, its garage under a canopy, a balcony over it (the lab's mock-up)", "built (HM10b4a2)", +1, CR_CAM(0.47f, 0.92f, 0.13f) },
};
#define NDESIGNS (int)(sizeof(DESIGNS) / sizeof(DESIGNS[0]))

const HDesign *home_design(int style, int panel) {
    for (int i = 0; i < NDESIGNS; ++i)
        if (DESIGNS[i].style == style && DESIGNS[i].panel == panel) return &DESIGNS[i];
    return NULL;
}

const HDesign *home_design_find(const char *style, int panel) {
    /* North America's first (the sheet's "colonial" is the builder colonial: Latin America's is another style) */
    int s = strcmp(style, "colonial") == 0 ? HS_BUILDERCOLONIAL : home_style_find(PLAN_REGION_NA, style);
    if (s < 0) s = home_style_find(-1, style);
    return s < 0 ? NULL : home_design(s, panel);
}

static const HDesign *g_forced;

void home_design_force(int style, int panel) { g_forced = style < 0 ? NULL : home_design(style, panel); }
const HDesign *home_design_forced(int style) { return g_forced && g_forced->style == style ? g_forced : NULL; }

/* ---------------------------------------------------------------------------
 * HM10b2a: the owners' designs (the plan's "HM10b2a's design"; HM10b3a: the colonial's detached houses too)
 *
 * A triple-decker's owner draws a design with the graph, before its roof and front are built, since a design may change its
 * body (a flat roof, a drum in the bay's place, the stack rebuilt). Retrofitted three in five (draw_plans' own hash: the same
 * houses as before), one design each of the sheet's five, evenly. A design not built yet stands in as its table's kinds
 * (home_insert.c draw_plans, as the harness's); the house as built (5's stand-in) until it is. Detached houses alone (every
 * triple-decker is; a design's flat roof is its own main's).
 * ------------------------------------------------------------------------- */

/* (HM10b3a: the colonial's too, its detached houses: its 2 and 3 built, 4-6 standing in as their kinds until b3b) */
/* (HM10b4a1: and the craftsman's, its detached houses: its 2 built, 3-6 standing in as their kinds until b4a2 and b4b) */
int home_design_drawn(int style) { return style == HS_TRIPLEDECKER || style == HS_BUILDERCOLONIAL || style == HS_CRAFTSMAN; }
int home_design_built(int style, int panel) {
    if (style == HS_TRIPLEDECKER) return panel >= 2 && panel <= 6;   /* (HM10b2b: all five) */
    if (style == HS_BUILDERCOLONIAL) return panel >= 2 && panel <= 6;   /* (HM10b3b1: 4; HM10b3b2: 5; HM10b3b3: 6) */
    if (style == HS_CRAFTSMAN) return panel >= 2 && panel <= 6;   /* (HM10b4a1; HM10b4b; HM10b4a2) */
    return 0;
}

int home_design_seed(int style, int arch, uint32_t seed) {
    if (!home_design_drawn(style) || arch != HOME_DETACHED) return 0;
    const HDesign *F = home_design_forced(style);
    if (F) return F->panel > 1 ? F->panel : 0;
    const uint32_t h = hash_combine(seed, 0x1C2A0u);
    if (hash_float(hash_combine(h, 1u)) >= 0.6f) return 0;
    const int k = (int)(hash_float(hash_combine(h, 0xDE5u)) * 5.0f);
    return 2 + (k > 4 ? 4 : k);
}

int home_design_draw(const HGraph *g, int u) {
    if (u < 0 || u >= g->nunit) return 0;
    return home_design_seed(g->style, g->arch, g->unit[u].seed);
}

int home_design_flat(const HGraph *g, int u) {
    const int d = home_unit_design(g, u);
    return g->style == HS_TRIPLEDECKER && d >= 2;
}

int home_design_has(const HGraph *g, int u, const HDesign *d) {
    if (!d || g->style != d->style || u < 0 || u >= g->nunit) return 0;
    if (home_design_drawn(g->style)) {
        /* (the unit's own draw: the house as built is design 0) */
        if (g->unit[u].design != (d->panel > 1 ? d->panel : 0)) return 0;
        if (home_design_built(d->style, d->panel) || !d->kinds) return 2;
    }
    if (d->flags & HDF_STACK) return 2 * home_stack_concrete(g, u);
    if (!d->kinds) return 2;
    uint16_t got = 0;
    for (int i = 0; i < g->nins; ++i) {
        const HInsert *in = &g->ins[i];
        if (in->unit != u || !(d->kinds >> in->kind & 1u)) continue;
        if (d->face >= 0 && (in->kind == HI_BOX || in->kind == HI_TOWER) && in->face != d->face) continue;
        got |= (uint16_t)(1u << in->kind);
    }
    return !got ? 0 : got == d->kinds ? 2 : 1;
}

/* ---------------------------------------------------------------------------
 * The panel's camera on a house
 * ------------------------------------------------------------------------- */

#define HD_PI 3.14159265358979323846

static double wrap(double a) { while (a > HD_PI) a -= 2.0 * HD_PI; while (a < -HD_PI) a += 2.0 * HD_PI; return a; }

void home_design_camera(const HDesign *D, const double a[2], const double b[2], double y, const double n[2], double depth,
                        double htop, double dist, double eye[3], double *yaw, double *hfov) {
    const double mx = 0.5 * (a[0] + b[0]), mz = 0.5 * (a[1] + b[1]);
    /* the viewer's right, facing the front (looking along -n): the game's right of a look d is (-d.z, d.x) */
    const double rx = n[1], rz = -n[0];
    const double o = D->off * HD_PI / 180.0, s = D->side >= 0 ? 1.0 : -1.0;
    const double cx = cos(o) * n[0] + s * sin(o) * rx, cz = cos(o) * n[1] + s * sin(o) * rz;
    eye[0] = mx + cx * dist; eye[1] = y + D->eye; eye[2] = mz + cz * dist;
    /* the box's plan corners' bearings round the look at its middle (the game's: atan2(dx, -dz)) */
    const double base = atan2(-cx, cz);
    const double P[4][2] = { { a[0], a[1] }, { b[0], b[1] }, { a[0] - n[0] * depth, a[1] - n[1] * depth }, { b[0] - n[0] * depth, b[1] - n[1] * depth } };
    double lo = 1e9, hi = -1e9;
    for (int k = 0; k < 4; ++k) {
        const double t = wrap(atan2(P[k][0] - eye[0], -(P[k][1] - eye[2])) - base);
        lo = fmin(lo, t); hi = fmax(hi, t);
    }
    /* the look (psi) and the field (tan of its half, t) that put the box from mid - fill/2 to mid + fill/2 across the frame:
     * tan(lo - psi) = t * nl, tan(hi - psi) = t * nh */
    const double nl = 2.0 * (D->mid - 0.5 * D->fill) - 1.0, nh = 2.0 * (D->mid + 0.5 * D->fill) - 1.0;
    double psi = 0.5 * (lo + hi), t;
    if (nl < 0.0 && nh > 0.0) {
        double p0 = lo, p1 = hi;
        for (int it = 0; it < 60; ++it) {
            psi = 0.5 * (p0 + p1);
            const double f = tan(hi - psi) / nh - tan(lo - psi) / nl;   /* falls as psi rises */
            if (f > 0.0) p0 = psi; else p1 = psi;
        }
        t = tan(hi - psi) / nh;
    } else t = fmax(fabs(tan(hi - psi)), fabs(tan(lo - psi))) / fmax(D->fill, 0.1);
    /* the main roof's top no higher in the frame than the panel's (over the front's middle, as near as the house comes):
     * a house taller for its width than the panel's takes a wider field, and is centred again across it */
    const double zc = fmax(1.0, dist), rise = htop - D->eye;
    if (rise > 0.0 && D->horizon > D->top + 0.05f) {
        const double tv = 0.5 * rise / (zc * (D->horizon - D->top));   /* (the frame square: the panels' 494 x 492) */
        if (tv > t) {
            t = tv;
            const double want = t * (2.0 * D->mid - 1.0) * 2.0;   /* tan(lo - psi) + tan(hi - psi) */
            double p0 = lo, p1 = hi;
            for (int it = 0; it < 60; ++it) {
                psi = 0.5 * (p0 + p1);
                if (tan(lo - psi) + tan(hi - psi) > want) p0 = psi; else p1 = psi;
            }
        }
    }
    *yaw = wrap(base + psi);
    *hfov = 2.0 * atan(t) * 180.0 / HD_PI;
}

double home_design_distance(const HDesign *D, const double a[2], const double b[2], const double n[2], double depth, double htop) {
    double d0 = 3.0, d1 = 400.0;
    for (int it = 0; it < 50; ++it) {
        const double d = 0.5 * (d0 + d1);
        double eye[3], yaw, hf;
        home_design_camera(D, a, b, 0.0, n, depth, htop, d, eye, &yaw, &hf);
        if (hf > D->hfov) d0 = d; else d1 = d;   /* (the field narrows as it stands off) */
    }
    return 0.5 * (d0 + d1);
}

int home_design_hand(const HGraph *g, int u, const HDesign *d) {
    if (!d || u < 0 || u >= g->nunit) return 0;
    const int mi = home_main(g);
    if (mi < 0) return 0;
    HVol own;
    const HVol *m = home_unit_vol(g, mi, u, &own);
    const float mid = 0.5f * (fmaxf(m->x0, g->unit[u].x0) + fminf(m->x1, g->unit[u].x1));
    float x = mid;
    int found = 0;
    /* (HM10b4b: the craftsman's design 4's room is the middle's: its dormer's end) */
    if (d->style == HS_CRAFTSMAN && d->panel == 4) { const int o = home_cr4_side(g, u); return o > 0 ? -1 : o < 0 ? +1 : 0; }
    /* (HM10b3b2: the colonial's design 5's converted wing: its frame is the front's middle) */
    const int w5 = d->style == HS_BUILDERCOLONIAL && d->panel == 5 ? home_col_arch_wing(g, u) : -1;
    if (w5 >= 0) { x = 0.5f * (g->vol[w5].x0 + g->vol[w5].x1); found = 1; }
    /* a design's first kind (in the kinds' order), else the triple-decker's porch stack, else the colonial's garage */
    for (int k = 0; k < HI_COUNT && !found && d->kinds; ++k) {
        if (!(d->kinds >> k & 1u)) continue;
        for (int i = 0; i < g->nins && !found; ++i)
            if (g->ins[i].unit == u && g->ins[i].kind == k) { x = 0.5f * (g->ins[i].x0 + g->ins[i].x1); found = 1; }
    }
    for (int i = 0; i < g->nvol && !found; ++i) {
        const HVol *v = &g->vol[i];
        if ((v->role == HV_PORCH && home_porch_stack(v) && v->unit == u) || (d->style == HS_BUILDERCOLONIAL && home_car_wing(v))) {
            x = 0.5f * (v->x0 + v->x1); found = 1;
        }
    }
    if (!found || fabsf(x - mid) < 0.25f) return 0;
    return x < mid ? +1 : -1;   /* (the viewer's right is the row's -x) */
}

void home_design_box(const HGraph *g, int u, double a[2], double b[2], double *depth, double *htop) {
    const int mi = home_main(g);
    HVol own;
    const HVol *m = home_unit_vol(g, mi, u, &own);
    float x0 = fmaxf(m->x0, g->unit[u].x0), x1 = fminf(m->x1, g->unit[u].x1), z0 = m->z0, z1 = m->z1;
    for (int i = 0; i < g->nvol; ++i) {
        const HVol *v = &g->vol[i];
        if (i == mi || v->unit != u) continue;
        x0 = fminf(x0, v->x0); x1 = fmaxf(x1, v->x1); z0 = fminf(z0, v->z0); z1 = fmaxf(z1, v->z1);
    }
    for (int i = 0; i < g->nins; ++i) {
        const HInsert *in = &g->ins[i];
        if (in->unit != u || in->wall != HIW_FRONT) continue;
        x0 = fminf(x0, in->x0); x1 = fmaxf(x1, in->x1); z0 = fminf(z0, in->z - in->depth);
        /* (HM10b3b3: COL6's porch before the front: its pylons, beams and steps) */
        HColPylon P;
        if (in->design == 6 && home_col_pylon(g, in, &P)) { x0 = fminf(x0, P.gx0); x1 = fmaxf(x1, P.gx1); z0 = fminf(z0, P.gz0); }
    }
    a[0] = x0; a[1] = z0; b[0] = x1; b[1] = z0;
    *depth = z1 - z0;
    *htop = m->top - m->y0;
}
