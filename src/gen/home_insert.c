#include "home_char_internal.h"
#include "pmodel_retrofit.h"
#include "pmodel_house.h"
#include "pmodel_region.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

/* ===========================================================================
 * Retrofit insertions (residential roadmap HM5c2, ~/.claude/plans/residential-buildings.md "HM5c2"; the user's concept
 * sheets in docs/reference/international-residential, panels 2-6 of each: docs/residential-target.md "Retrofit
 * insertions").
 *
 *   the draw      home_inserts: three units in five are retrofitted (the user, 2026-11-20), each owner drawing one kind or
 *                 two from the style's table (the sheets' panels, the plan's survey), recorded built or not in
 *                 HGraph.insPlan (the user's choice, 2026-11-23: the final table from the start; a kind a later step
 *                 builds leaves its unit plain until then). Every draw is a hash of the unit's own seed, so a step that
 *                 adds builders moves nothing an earlier one placed.
 *   the graph     the insertions this step builds (HM5c2a: boxes and rounded bays), each across whole bays of its unit's
 *                 front (home_front_bays) so the windows beside it keep their places; what stands in the way is taken in
 *                 or tried elsewhere; home_check_inserts: their rules
 *                 (HM5c2b: frames, hexagons, fins and screen strips as members; HM5c2c1: stairs as members, laid out from their
 *                 upper doors, and glass stair towers on the ground; HM5c2c2: the roof's kinds, unfinished storeys and roof
 *                 rooms, and the stubs on RCC and self-built roofs, in home_insert_roof.c)
 *   the shell     home_shell_ins.c: their solids and their own openings, joined to the house by its CSG
 *   the dressing  hs_inserts: lights under a hung one, a screen box's breeze blocks, a cage's bars, plants on top
 *
 * The rules (section 13.5's spirit, as the balconies'): on its own unit's slice of the main's street front, 0.3 m off a
 * party wall or a corner; hung from a storey its unit has, its top under the eaves' gutter (at the deck of a flat roof);
 * out over its own plot (0.3 m inside the boundary) or at most 0.8 m over a street-line front's pavement; on the ground only
 * where its unit's bay stood, in the front yard's projection margin, off the door, the path, the drive and the cars;
 * nothing rising under it in front of the wall (a flat porch roof may carry it); no balcony on its storeys (they are taken in),
 * its top under one over it, no glazed one under it; the unit's door still sheltered; a unit's two insertions apart.
 * ========================================================================= */

static float hf(uint32_t h, uint32_t k) { return hash_float(hash_combine(h, k)); }
static int overlap(float a0, float a1, float b0, float b1, float pad) { return a1 > b0 - pad && a0 < b1 + pad; }
/* HM5n3b1: North America's five styles with new sheets (the brownstone's insertions are HM5c2's): their rules and draws are
 * keyed to them, so the other styles keep their houses */
static int na5(int style) { return home_style_region(style) == PLAN_REGION_NA && style != HS_ROWHOUSE; }


const char *home_insert_name(int k) {
    static const char *const N[HI_COUNT] = { "box", "round", "frame", "hex", "fins", "screen", "stairs", "tower", "unfinished", "roofroom" };
    return k >= 0 && k < HI_COUNT ? N[k] : "?";
}
const char *home_insert_face_name(int f) {
    static const char *const N[HIF_COUNT] = { "concrete", "glass", "screen", "container" };
    return f >= 0 && f < HIF_COUNT ? N[f] : "?";
}

/* ---------------------------------------------------------------------------
 * The table: each sheet's panels 2-6 (the plan's "HM5c2" survey)
 * ------------------------------------------------------------------------- */

typedef struct IStyle {
    float kind[HI_COUNT];       /* box, round, frame, hex, fins, screen, stairs, tower, unfinished, roofroom */
    float face[HIF_COUNT];      /* a box's make: concrete, glass, screen, container */
    float cage;                 /* a glass box barred over */
} IStyle;
#define KINDS(box, round, frame, hex, fins, screen, stairs, tower, unf, roof) { box, round, frame, hex, fins, screen, stairs, tower, unf, roof }

static const IStyle IST[HS_COUNT] = {
    /* HM5n3b1, North America (the plan's "HM5n3b1"; HM5n3b2 builds the side slopes' dormers and the solid towers; the user,
     * 2026-12-06: those forms about one detached house in five, so the craftsman's roof rooms 0.5 (0.15), the colonial's towers
     * 1.5 (0.35), the triple-decker's 1.0 (0.2)): */
    /* 2, 6 glass boxes upstairs beside the gable (a one-storey house's a dormer through a side slope), pavilions on the roof;
     * 3 an angled frame with a breeze screen; 4 louvred strips; 5 a rounded bay */
    [HS_CRAFTSMAN]       = { KINDS(0.35f, 0.2f,  0.25f, 0.0f,  0.1f,  0.1f,  0.0f,  0.0f,  0.0f,  0.5f),  { 0.25f, 0.6f, 0.15f, 0.0f } },
    /* 2, 6 angled frames filled with breeze blocks; 3 a breeze screen by the window wall; 4 a concrete room over the roof,
     * slat screens; 5 a rounded bay in rubble */
    [HS_MIDCENTURY]      = { KINDS(0.0f,  0.15f, 0.4f,  0.0f,  0.15f, 0.3f,  0.0f,  0.0f,  0.0f,  0.2f),  { 1.0f, 0.0f, 0.0f, 0.0f } },
    /* 2 a breeze-block tower, 3 a rubble tower with a glass box at its head, 6 a stone one; 4 a glass box across the first
     * floor; 5 an arched frame round the door, a breeze panel; 6 an angled portal over the portico */
    [HS_BUILDERCOLONIAL] = { KINDS(0.3f,  0.0f,  0.25f, 0.0f,  0.0f,  0.1f,  0.0f,  1.5f,  0.0f,  0.0f),   { 0.2f, 0.8f, 0.0f, 0.0f } },
    /* 3 angled frames, a breeze screen; 4 a glass room on the roof; 5 a pierced screen box; 6 a glass box, an arched frame
     * round the door */
    [HS_SPANISH]         = { KINDS(0.3f,  0.0f,  0.35f, 0.0f,  0.0f,  0.1f,  0.0f,  0.0f,  0.0f,  0.25f), { 0.0f, 0.5f, 0.5f, 0.0f } },
    /* 2 the porches rebuilt in concrete (HM5n3b2's); 3 the bay rebuilt as a drum the full height, a louvred strip; 4 an angled
     * frame round the porch stack; 6 a concrete stair-and-screen tower */
    [HS_TRIPLEDECKER]    = { KINDS(0.0f,  0.3f,  0.25f, 0.0f,  0.1f,  0.15f, 0.0f,  1.0f,  0.0f,  0.0f),   { 1.0f, 0.0f, 0.0f, 0.0f } },
    /* 2 a re-front with screen strips; 3 a rounded bay over two storeys; 4, 5 steel-and-glass boxes */
    [HS_VICTORIAN]  = { KINDS(0.45f, 0.25f, 0.0f,  0.0f,  0.05f, 0.25f, 0.0f,  0.0f,  0.0f,  0.0f),  { 0.25f, 0.6f, 0.15f, 0.0f } },
    /* 2 a steel-and-glass box over two storeys; 3 fins; 4 a roof pavilion; 5 a stair tower; 6 hexagons */
    [HS_GEORGIAN]   = { KINDS(0.25f, 0.0f,  0.0f,  0.15f, 0.2f,  0.1f,  0.0f,  0.15f, 0.0f,  0.15f), { 0.15f, 0.85f, 0.0f, 0.0f } },
    /* 2, 6 the bays rebuilt rounded; 3 screens over them; 4 steel-and-glass boxes for them; 5 faceted aprons */
    [HS_INTERWAR]   = { KINDS(0.25f, 0.4f,  0.15f, 0.0f,  0.0f,  0.2f,  0.0f,  0.0f,  0.0f,  0.0f),  { 0.3f, 0.7f, 0.0f, 0.0f } },
    /* 2 first-floor boxes; 5 angled frames round the doors and bays */
    [HS_POSTWAR]    = { KINDS(0.5f,  0.0f,  0.35f, 0.0f,  0.0f,  0.15f, 0.0f,  0.0f,  0.0f,  0.0f),  { 0.6f, 0.25f, 0.15f, 0.0f } },
    /* 2 a glass box three storeys; 3 zigzag frames; 4 a rounded bay the full height; 5 strip and box; 6 a service tower */
    [HS_ROWHOUSE]   = { KINDS(0.35f, 0.2f,  0.2f,  0.0f,  0.0f,  0.1f,  0.0f,  0.15f, 0.0f,  0.0f),  { 0.25f, 0.75f, 0.0f, 0.0f } },
    /* 2 concrete boxes with screens; 3 a rounded balcony; 4 a pergola room; 5 an inclined frame; 6 a round tower */
    [HS_SEU_VILLA]  = { KINDS(0.3f,  0.25f, 0.15f, 0.0f,  0.0f,  0.0f,  0.1f,  0.0f,  0.0f,  0.2f),  { 0.4f, 0.1f, 0.5f, 0.0f } },
    /* 1, 3 screen boxes; 2, 4 concrete ones; 5 faceted panels; 6 a round tower */
    [HS_TOWNHOUSE]  = { KINDS(0.6f,  0.15f, 0.0f,  0.0f,  0.15f, 0.1f,  0.0f,  0.0f,  0.0f,  0.0f),  { 0.45f, 0.1f, 0.45f, 0.0f } },
    /* 2 a concrete grid; 3 rusted steel boxes; 4 hexagon cladding and a box; 5 a louvred crown; 6 stacked boxes */
    [HS_JAPAN]      = { KINDS(0.45f, 0.0f,  0.0f,  0.2f,  0.35f, 0.0f,  0.0f,  0.0f,  0.0f,  0.0f),  { 0.5f, 0.1f, 0.0f, 0.4f } },
    /* 2 cages; 3, 5, 6 boxes (a screen on some); 4 a screen strip */
    [HS_CHINA]      = { KINDS(0.7f,  0.0f,  0.1f,  0.0f,  0.0f,  0.2f,  0.0f,  0.0f,  0.0f,  0.0f),  { 0.4f, 0.3f, 0.3f, 0.0f }, 0.8f },
    /* 2, 5 boxes and screens; 3, 6 rounded; 2, 6 stairs; 4 a roof room */
    [HS_KOREA]      = { KINDS(0.35f, 0.25f, 0.0f,  0.0f,  0.0f,  0.1f,  0.2f,  0.0f,  0.0f,  0.1f),  { 0.5f, 0.1f, 0.4f, 0.0f } },
    /* 2 a box behind louvres; 3 a rounded corner; 4 a cage; 6 a box and stairs; screen strips */
    [HS_SHOPHOUSE]  = { KINDS(0.45f, 0.2f,  0.0f,  0.0f,  0.0f,  0.2f,  0.15f, 0.0f,  0.0f,  0.0f),  { 0.3f, 0.3f, 0.4f, 0.0f }, 0.8f },
    /* 2, 4 screen boxes; 3 a portal frame; 5 a rounded canopy; 6 a cage */
    [HS_LINKHOUSE]  = { KINDS(0.55f, 0.2f,  0.25f, 0.0f,  0.0f,  0.0f,  0.0f,  0.0f,  0.0f,  0.0f),  { 0.15f, 0.25f, 0.6f, 0.0f }, 0.8f },
    /* 1 starter bars; 2 a screen box; 3 stairs and strips; 5 cages; 6 a rounded bay and a screen box */
    [HS_RCC]        = { KINDS(0.4f,  0.15f, 0.0f,  0.0f,  0.0f,  0.1f,  0.2f,  0.0f,  0.15f, 0.0f),  { 0.2f, 0.35f, 0.45f, 0.0f }, 0.8f },
    /* 2 screens; 3 an angled car porch frame; 4 a container on the roof; 6 fins */
    [HS_BUNGALOW]   = { KINDS(0.0f,  0.0f,  0.3f,  0.0f,  0.2f,  0.25f, 0.0f,  0.0f,  0.0f,  0.25f), { 1.0f, 0.0f, 0.0f, 0.0f } },
    /* 2 a mashrabiya box; 3 rounded; 4 a timber oriel; 5 an iwan frame; 6 an angled frame and a screen */
    [HS_MENA_VILLA] = { KINDS(0.45f, 0.15f, 0.25f, 0.0f,  0.0f,  0.15f, 0.0f,  0.0f,  0.0f,  0.0f),  { 0.3f, 0.0f, 0.7f, 0.0f } },
    /* 2 a mashrabiya oriel; 3 a screen box; 5 roof terraces; 6 a frame and a screen box */
    [HS_COURTYARD]  = { KINDS(0.6f,  0.0f,  0.25f, 0.0f,  0.0f,  0.0f,  0.0f,  0.0f,  0.0f,  0.15f), { 0.2f, 0.0f, 0.8f, 0.0f } },
    /* 2 an unfinished storey on starter bars; 4 a block parapet */
    [HS_BLOCK]      = { KINDS(0.0f,  0.0f,  0.0f,  0.0f,  0.0f,  0.2f,  0.0f,  0.0f,  0.8f,  0.0f),  { 1.0f, 0.0f, 0.0f, 0.0f } },
    /* 2 an angled screen box; 3 a rounded upper storey; 5 frames; 6 screens */
    [HS_WALLED]     = { KINDS(0.35f, 0.25f, 0.2f,  0.0f,  0.1f,  0.1f,  0.0f,  0.0f,  0.0f,  0.0f),  { 0.4f, 0.0f, 0.6f, 0.0f } },
    /* 1 stairs; 2 screen box and box; 3, 6 frames; 4 rounded with fins; 5 a container and a steel stair */
    [HS_SELFBUILT]  = { KINDS(0.3f,  0.1f,  0.25f, 0.0f,  0.0f,  0.0f,  0.2f,  0.0f,  0.05f, 0.1f),  { 0.4f, 0.0f, 0.35f, 0.25f } },
    /* 2 a strip; 3 a stair strut; 4 a screen room on the roof; 6 a box and a frame */
    [HS_COLONIAL]   = { KINDS(0.25f, 0.0f,  0.25f, 0.0f,  0.0f,  0.2f,  0.15f, 0.0f,  0.0f,  0.15f), { 0.5f, 0.0f, 0.5f, 0.0f } },
    /* HM5d2: 2 a steel-and-glass box three storeys and a pierced screen; 3 rounded bays two storeys; 4 a tall concrete frame with
     * louvred strips; 5 a honeycomb; 6 glass boxes and screens; 2-5 glass rooms on the roof under canopies */
    [HS_TENEMENT]   = { KINDS(0.35f, 0.2f,  0.15f, 0.12f, 0.05f, 0.15f, 0.0f,  0.0f,  0.0f,  0.12f), { 0.1f, 0.7f, 0.2f, 0.0f } },
};
#undef KINDS

/* HM5c2c1: stairs (the layout's section below) and stair towers */
#define STAIR_LAND 1.05f   /* a landing at a door, along the front (INS_DOOR_W and its frame) */
#define STAIR_V    0.20f   /* a concrete flight's slab, plumb */
#define STAIR_LT   0.20f   /* a landing's slab (a steel one's plate 0.08) */
#define STAIR_UP   0.95f   /* an upstand's or a rail's top over the nosings */
#define STAIR_UT   0.12f   /* an upstand's thickness */
#define STAIR_COL  0.25f   /* a concrete dog-leg's columns (a steel stair's posts 0.08) */
#define STAIR_HMAX 0.20f   /* the steepest riser */
#define STAIR_HMAX_HUNG 0.22f   /* ...a hung one's on a street-line front */
#define STAIR_PARTY 0.20f  /* a stair's ends off a party wall or a corner */
#define TOWER_HEAD 2.60f   /* a stair tower's head over a flat roof's deck or a parapet's wall plate (a door out onto the roof) */

/* ---------------------------------------------------------------------------
 * Heights
 * ------------------------------------------------------------------------- */

static int main_vol(const HGraph *g) {
    for (int i = 0; i < g->nvol; ++i)
        if (g->vol[i].role <= HV_ROW) return i;
    return -1;
}

/* The highest an insertion's top may reach on main m's street front: a flat roof's deck, a parapet's or a gable end's wall
 * plate; else under the eaves' overhang, its slab and the gutter hung from it. */
static float ins_ceiling(const HVol *m) {
    if (m->roof == HR_FLAT || m->parapet == 1 || (m->roof == HR_GABLE && !m->ridgeX)) return m->eaves;
    return m->eaves - (m->overhang * tanf(m->pitch * 0.017453293f) + 0.2f + 0.3f);
}

/* HM5c2c1: a stair tower rises past a flat roof or a parapet by a stair head onto the roof (Georgian 5) */
static int tower_rises(const HVol *m) { return m->roof == HR_FLAT || m->parapet == 1; }

/* HM5n3b2: a solid tower over a pitched roof rises to a deck TOWER_DECK over the ridge (a stair head's TOWER_HEAD over the wall
 * plate at least, TOWER_RISE at most) */
#define TOWER_RISE 5.0f
static float tower_top(const HInsert *in, const HVol *m) {
    /* HM10b3a: the colonial's designs' (COL2's deck, COL3's stack: their cap's foot) */
    if (in->design == 2) return m->top + COL2_RISE - TOWER_CAP;
    if (in->design == 3) return m->top + COL3_STACK;
    if (in->design == 4) return m->eaves - COL4_GLASS + COL4_BAND + COL4_STK_UP;   /* (HM10b3b1: COL4's stack box's top, HColSun.sy1) */
    if (in->design == 5) return m->top + COL5_OVER + 0.1f;   /* (HM10b3b2: COL5's coping's top at the apex, a margin) */
    if (in->design == 6) return m->top + COL6_OVER;   /* (HM10b3b3: COL6's shaft's top, its cap's foot) */
    /* HM10: the rubble's stack 0.6 m over the ridge (2 m over a flat roof's deck) */
    if (home_tower_solid(in) && in->face == HIF_CONCRETE)
        return m->eaves + fminf(TOWER_RISE + 1.0f, tower_rises(m) ? 2.0f : fmaxf(TOWER_HEAD, m->top - m->eaves + 0.6f));
    if (tower_rises(m)) return m->eaves + TOWER_HEAD;
    if (!home_tower_solid(in)) return ins_ceiling(m);
    return m->eaves + fminf(TOWER_RISE, fmaxf(TOWER_HEAD, m->top - m->eaves + TOWER_DECK));
}

void home_insert_span(const HGraph *g, const HInsert *in, float *y0, float *y1) {
    if (home_insert_roof(in->kind)) { home_roof_span(g, in, y0, y1); return; }   /* HM5c2c2: home_insert_roof.c */
    HCrAdd A;
    if (home_cr_add(g, in, &A)) { *y0 = A.bs; *y1 = A.slab; return; }   /* (HM10b4a1: the craftsman's design 2's box) */
    HCr6 A6;
    if (home_cr6(g, in, &A6)) { *y0 = A6.bs; *y1 = A6.slab; return; }   /* (HM10b4a2: design 6's) */
    HCr3 A3;
    if (home_cr3(g, in, &A3)) { *y0 = A3.P; *y1 = A3.slab; return; }   /* (HM10b4b: design 3's block) */
    HCr4 A4;
    if (home_cr4(g, in, &A4)) { *y0 = A4.E; *y1 = A4.rtop; return; }   /* (HM10b4b: design 4's room) */
    HCr5 A5;
    if (home_cr5(g, in, &A5)) { *y0 = 0.0f; *y1 = A5.ey; return; }   /* (and 5's bay, from the ground) */
    HVol own;
    const HVol *m = home_unit_vol(g, in->vol, in->unit, &own);
    const float P = g->plinth, H = g->storeyH;
    if (in->kind == HI_STAIRS) {
        /* from the ground, or a hung one's bottom landing's slab; to its top landing's upstands */
        *y0 = in->s0 == 0 ? 0.0f : P + (float)in->s0 * H - STAIR_LT - 0.05f;
        *y1 = P + (float)in->s1 * H + STAIR_UP + 0.05f;
        return;
    }
    if (in->kind == HI_TOWER) {
        *y0 = 0.0f;
        *y1 = tower_top(in, m);
        /* HM10: against a gable (no head back over a slope), a storey over the eaves, never over the apex */
        if (home_tower_solid(in) && !tower_rises(m) && home_tower_back(g, in) <= 0.0f) *y1 = fminf(*y1, m->eaves + H);
        return;
    }
    *y0 = in->s0 == 0 ? 0.0f : P + (float)in->s0 * H - INS_SLAB;
    *y1 = fminf(P + (float)(in->s1 + 1) * H - 0.1f, ins_ceiling(m));
    const int memb = home_insert_membered(in);
    /* HM5c2b: a one-storey house's frame, fins or strip with no yard to stand in (a street-line front's: the pavement) stands
     * on corbels over its floor */
    if (memb && in->s0 == 0 && in->raised) *y0 = P + 0.4f;
    /* ...and a hung one's foot clears a canopy, porch roof or bay just under it */
    for (int i = 0; i < g->nvol && memb && in->s0 > 0; ++i) {
        const HVol *v = &g->vol[i];
        if (v->role <= HV_ROW || (v->role == HV_PORCH && home_porch_recessed(v->kind)) || v->z0 > m->z0 - 0.01f) continue;
        if ((v->unit != in->unit && v->unit != HG_ROW_WIDE) || v->x1 < in->x0 - 0.1f || v->x0 > in->x1 + 0.1f) continue;
        if (v->top > *y0 - 0.15f && v->top < *y0 + 0.6f) *y0 = v->top + 0.18f;
    }
    /* a hung one resting on a flat porch roof under it (a double veranda's, flattened under the floor it took in) */
    for (int i = 0; i < g->nvol && in->s0 > 0 && !memb; ++i) {
        const HVol *v = &g->vol[i];
        if (v->role != HV_PORCH || v->unit != in->unit || home_porch_recessed(v->kind) || v->roof != HR_FLAT || v->z0 > m->z0 - 0.01f) continue;
        if (v->x1 > in->x0 && v->x0 < in->x1 && v->top > *y0 - 0.15f && v->top < *y0 + 0.3f) *y0 = fmaxf(*y0, v->top);
    }
    /* under a balcony over it: its slab, and its consoles (Southern Europe's) */
    for (int i = 0; i < g->nbalc; ++i) {
        const HBalcony *b = &g->balc[i];
        if (b->unit != in->unit || b->storey != in->s1 + 1 || home_balcony_carved(b->kind) || b->x1 < in->x0 - 0.2f || b->x0 > in->x1 + 0.2f) continue;
        *y1 = fminf(*y1, home_balcony_floor(g, b) - BALC_SLAB - (b->consoles ? 0.4f : 0.06f));
    }
}

int home_insert_window(const HGraph *g, const HInsert *in, int k, float *sill, float *head) {
    float y0, y1;
    home_insert_span(g, in, &y0, &y1);
    const float f = g->plinth + (float)k * g->storeyH;
    const int round = in->kind == HI_ROUND;
    float s = f + (k == 0 ? (round ? 0.8f : 0.75f) : (round ? 0.9f : 0.85f));
    const float h = fminf(f + (round ? 2.1f : 2.15f), y1 - 0.3f);
    if (k == in->s0 && in->s0 > 0) s = fmaxf(s, y0 + 0.5f);
    if (h - s < 0.7f) return 0;
    *sill = s; *head = h;
    return 1;
}

/* ---------------------------------------------------------------------------
 * HM5c2b: the front's windows, and the members of frames, fins, hexagons and screen strips
 * ------------------------------------------------------------------------- */

const char *home_insert_shape_name(int s) {
    static const char *const N[HIS_COUNT] = { "portal", "chamfer", "lean", "zigzag", "apex", "blade", "brise-soleil", "grid", "louvre",
                                              "honeycomb", "hex-clad", "strip", "star strip", "straight", "dog-leg", "arch" };
    return s >= 0 && s < HIS_COUNT ? N[s] : "?";
}

int home_front_windows(const HGraph *g, int mi, int u, float (*out)[4], int max) {
    float s0, bw;
    const int nb = home_front_bays(g, mi, u, &s0, &bw);
    if (nb <= 0) return 0;
    HVol own;
    const HVol *v = home_unit_vol(g, mi, u, &own);
    HFinish fin;
    home_finish(g, u, &fin);
    const float ww0 = fminf(fin.winW, bw - 0.6f);
    if (ww0 < 0.3f) return 0;
    int n = 0;
    for (int k = 0; k < v->storeys; ++k) {
        const float fl = g->plinth + (float)k * g->storeyH;
        float sill = fl + (k == 0 ? 0.75f : 0.85f), head = fminf(fl + home_win_head(g), v->eaves - 0.25f);
        if (k == g->vol[0].storeys - 1 && g->style == HS_GEORGIAN && v->storeys >= 3) head = fminf(head, sill + 1.0f);
        if (g->style == HS_COURTYARD && k == 0) { sill = fl + 1.6f; head = fminf(head, sill + 0.7f); }
        if (head - sill < 0.5f) continue;
        if (head - sill > fin.winH) sill = head - fin.winH;
        float tS, tH;   /* HM5b2a: a richer shophouse's louvred French windows */
        const int tall = home_tall_front(g, k, fl, v->eaves, &tS, &tH);
        if (tall) { sill = tS; head = tH; }
        /* HM5n3b1: the Spanish's round-headed picture window, as home_shell.c lays it (the bay farthest from the door, taller and
         * wider than the rest: what an insertion keeps clear of) */
        int rb = -1;
        if (k == 0 && g->style == HS_SPANISH && hash_float(hash_combine(g->unit[u].seed, 0x40D0u)) < 0.65f) {
            const float dx = g->unit[u].door >= 0 ? g->door[g->unit[u].door].x : 1e9f;
            float far = 1.5f;
            for (int b = 0; b < nb; ++b) {
                const float cb = s0 + ((float)b + 0.5f) * bw;
                if (fabsf(cb - dx) > far) { far = fabsf(cb - dx); rb = b; }
            }
        }
        for (int b = 0; b < nb && n < max; ++b) {
            const float c = s0 + ((float)b + 0.5f) * bw;
            float ww = tall ? fminf(1.15f, bw - 0.5f) : ww0, sl = sill, hd = head;
            if (b == rb) {
                const float crown = fminf(fl + g->storeyH - 0.35f, v->eaves - 0.3f);
                const float sc = fminf(1.1f, fminf((bw - 0.7f) / (float)SPAN_RWIN_W, (crown - fl - 0.3f) / (float)SPAN_RWIN_H));
                if (sc >= 0.75f) { ww = (float)SPAN_RWIN_W * sc; hd = crown; sl = crown - (float)SPAN_RWIN_H * sc; }
            }
            int fb = -1;
            for (int i = 0; i < g->nbalc && k > 0; ++i) {
                const HBalcony *bc = &g->balc[i];
                if (bc->unit == u && bc->storey == k && c > bc->x0 && c < bc->x1) fb = i;
            }
            if (fb >= 0 && home_balcony_carved(g->balc[fb].kind)) continue;
            /* HM5b2b: nor where a carved balcony's opening meets it (home_shell.c add_windows: the villa's centred loggia) */
            if (fb < 0 && k > 0) {
                int meets = 0;
                for (int i = 0; i < g->nbalc && !meets; ++i) {
                    const HBalcony *bc = &g->balc[i];
                    meets = bc->unit == u && bc->storey == k && home_balcony_carved(bc->kind) && bc->x0 < c + 0.5f * ww + 0.3f && bc->x1 > c - 0.5f * ww - 0.3f;
                }
                if (meets) continue;
            }
            if (fb >= 0) { ww = home_french_width(ww0, bw); sl = fl + 0.03f; hd = fminf(fl + 2.2f, v->eaves - 0.2f); }
            /* HM5c2c1: a stair's door in its place */
            if (k > 0 && home_insert_door_at(g, u, k, c, v->z0, 0.5f * ww, 0.0f, -1.0f)) continue;
            out[n][0] = c - 0.5f * ww - 0.12f; out[n][1] = c + 0.5f * ww + 0.12f;
            out[n][2] = sl - 0.12f;            out[n][3] = hd + 0.12f;
            n++;
        }
    }
    return n;
}

/* HM5c2c1: a wall of unit u's slice of main mi: its face (z, or x on a side), its run along it (a0..a1: the slice at the front
 * and the back, the main's depth on a side), how far out of it a stair may reach (to the yard's margin, the rear boundary,
 * the side boundary), and whether a stair may stand there at all (a side only where the slice ends at the main's own end: no
 * party wall; the front only of a house with a front yard: never on a pavement). */
static int stair_wall(const HGraph *g, int mi, int u, int wall, float *face, float *a0, float *a1, float *reach) {
    HVol own;
    const HVol *m = home_unit_vol(g, mi, u, &own);
    const HUnit *un = &g->unit[u];
    const float sx0 = fmaxf(m->x0, un->x0), sx1 = fminf(m->x1, un->x1);
    if (sx1 - sx0 < 1.0f) return 0;
    switch (wall) {
    case HIW_FRONT: {
        if (home_style_street(g->style)) return 0;
        float s0, bw;
        const int nb = home_front_bays(g, mi, u, &s0, &bw);
        if (nb <= 0) return 0;
        *face = m->z0; *a0 = s0; *a1 = s0 + bw * (float)nb;
        *reach = m->z0 - home_yard(g->region)->proj;
        return 1;
    }
    case HIW_BACK:
        *face = m->z1; *a0 = sx0; *a1 = sx1; *reach = un->depth - m->z1 - 0.3f;
        return 1;
    case HIW_WEST:
        if (sx0 > m->x0 + 0.01f) return 0;
        *face = m->x0; *a0 = m->z0; *a1 = m->z1; *reach = m->x0 - un->x0 - 0.1f;
        return 1;
    case HIW_EAST:
        if (sx1 < m->x1 - 0.01f) return 0;
        *face = m->x1; *a0 = m->z0; *a1 = m->z1; *reach = un->x1 - m->x1 - 0.1f;
        return 1;
    default: return 0;
    }
}

int home_wall_windows(const HGraph *g, int mi, int u, int wall, float (*out)[4], int max) {
    if (wall == HIW_FRONT) return home_front_windows(g, mi, u, out, max);
    float face, a0, a1, reach;
    HVol own;
    const HVol *v = home_unit_vol(g, mi, u, &own);
    /* (the front's test of a free wall, without its pavement rule: the back and a side whatever the style) */
    const HUnit *un = &g->unit[u];
    const float sx0 = fmaxf(v->x0, un->x0), sx1 = fminf(v->x1, un->x1);
    if (wall == HIW_BACK) { face = v->z1; a0 = sx0; a1 = sx1; }
    else if (!stair_wall(g, mi, u, wall, &face, &a0, &a1, &reach)) return 0;
    HFinish fin;
    home_finish(g, u, &fin);
    /* the shell's add_windows: a window a bay of about 2.7 m (4 m on a side, some of them left blank there: all counted) */
    const float L = a1 - a0;
    if (L < 1.4f) return 0;
    const int nb = home_bay_count(g->style, L, home_wall_side(wall));
    const float bw = L / (float)nb, ww = fminf(fin.winW, bw - 0.6f);
    if (ww < 0.3f) return 0;
    const float mx = wall == HIW_WEST ? -1.0f : wall == HIW_EAST ? 1.0f : 0.0f, mz = wall == HIW_BACK ? 1.0f : 0.0f;
    int n = 0;
    for (int k = 0; k < v->storeys; ++k) {
        const float fl = g->plinth + (float)k * g->storeyH;
        float sill = fl + (k == 0 ? 0.75f : 0.85f);
        const float head = fminf(fl + home_win_head(g), v->eaves - 0.25f);
        if (head - sill < 0.8f) continue;
        if (head - sill > fin.winH) sill = head - fin.winH;
        for (int b = 0; b < nb && n < max; ++b) {
            const float c = a0 + ((float)b + 0.5f) * bw;
            const float x = home_wall_side(wall) ? face : c, z = home_wall_side(wall) ? c : face;
            if (k > 0 && home_insert_door_at(g, u, k, x, z, 0.5f * ww, mx, mz)) continue;
            /* behind a volume standing against the wall (an outrigger, an extension, a wing): the shell cuts none */
            int behind = 0;
            for (int i = 0; i < g->nvol && !behind; ++i) {
                const HVol *o = &g->vol[i];
                if (o->role <= HV_ROW || head < o->y0 || sill > o->top) continue;
                const float px = x + mx * 0.2f, pz = z + mz * 0.2f;
                behind = px > o->x0 - 0.5f * ww && px < o->x1 + 0.5f * ww && pz > o->z0 - 0.5f * ww && pz < o->z1 + 0.5f * ww;
            }
            if (behind) continue;
            out[n][0] = c - 0.5f * ww - 0.12f; out[n][1] = c + 0.5f * ww + 0.12f;
            out[n][2] = sill - 0.12f;          out[n][3] = head + 0.12f;
            n++;
        }
    }
    return n;
}

/* whether the rectangle x0..x1, y0..y1 of the front stands clear of every window (their margins) */
static int clear_of(const float (*win)[4], int nw, float x0, float x1, float y0, float y1) {
    for (int i = 0; i < nw; ++i)
        if (x1 > win[i][0] + HEPS && x0 < win[i][1] - HEPS && y1 > win[i][2] + HEPS && y0 < win[i][3] - HEPS) return 0;
    return 1;
}

#define INTO_WALL_M 0.05f
#define FIN_PARTY   0.05f   /* blades, a grid's or a crown's uprights may stand this near a party wall (thin, they come in pairs
                               where both neighbours have them; the Georgian sheet's run on between the houses) */   /* how far a member touching the wall runs into it (home_shell_ins.c's INTO_WALL) */

typedef struct MB { HMember *m; int n, max; const HGraph *g; const HInsert *in; } MB;

static void mb_poly(MB *b, int axis, int role, const float (*p)[2], int n, float a0, float a1) {
    if (b->n >= b->max || n < 3 || n > 8 || a1 - a0 < 0.01f) return;
    /* anticlockwise in its plane */
    float area = 0.0f;
    for (int i = 0; i < n; ++i) area += p[i][0] * p[(i + 1) % n][1] - p[(i + 1) % n][0] * p[i][1];
    if (fabsf(area) < 1e-4f) return;
    HMember *m = &b->m[b->n++];
    m->axis = (uint8_t)axis; m->role = (uint8_t)role; m->n = (uint8_t)n; m->a0 = a0; m->a1 = a1;
    for (int i = 0; i < n; ++i) {
        const int j = area > 0.0f ? i : n - 1 - i;
        m->p[i][0] = p[j][0]; m->p[i][1] = p[j][1];
    }
}
static void mb_rect(MB *b, int axis, int role, float x0, float y0, float x1, float y1, float a0, float a1) {
    if (x1 - x0 < 0.01f || y1 - y0 < 0.01f) return;
    const float p[4][2] = { { x0, y0 }, { x1, y0 }, { x1, y1 }, { x0, y1 } };
    mb_poly(b, axis, role, p, 4, a0, a1);
}
/* a raked member in the elevation from centre xa at height ya to xb at yb, w wide along its level ends */
static void mb_rake(MB *b, int role, float xa, float ya, float xb, float yb, float w, float a0, float a1) {
    if (yb - ya < 0.05f) return;
    const float hw = 0.5f * w;   /* w across, level: its ends stay within xa - w/2 .. xb + w/2 */
    const float p[4][2] = { { xa - hw, ya }, { xa + hw, ya }, { xb + hw, yb }, { xb - hw, yb } };
    mb_poly(b, HMB_ELEV, role, p, 4, a0, a1);
}

/* the convex hull of up to 8 points (anticlockwise), as a member's outline */
static int hull(float (*p)[2], int n, float (*out)[2]) {
    for (int i = 1; i < n; ++i)
        for (int j = i; j > 0 && (p[j][0] < p[j - 1][0] || (p[j][0] == p[j - 1][0] && p[j][1] < p[j - 1][1])); --j) {
            const float t0 = p[j][0], t1 = p[j][1];
            p[j][0] = p[j - 1][0]; p[j][1] = p[j - 1][1]; p[j - 1][0] = t0; p[j - 1][1] = t1;
        }
    float h[16][2];
    int k = 0;
    for (int pass = 0; pass < 2; ++pass) {
        const int start = k;
        for (int ii = 0; ii < n; ++ii) {
            const int i = pass ? n - 1 - ii : ii;
            while (k >= start + 2 && (h[k - 1][0] - h[k - 2][0]) * (p[i][1] - h[k - 2][1]) - (h[k - 1][1] - h[k - 2][1]) * (p[i][0] - h[k - 2][0]) <= 1e-6f) k--;
            h[k][0] = p[i][0]; h[k][1] = p[i][1]; k++;
        }
        k--;
    }
    if (k > 8) k = 8;
    for (int i = 0; i < k; ++i) { out[i][0] = h[i][0]; out[i][1] = h[i][1]; }
    return k;
}

/* A shelf or tie back to the wall across x0..x1 at y0..y1, out to `out`, where it clears the windows; else, if `beam`, only
 * its outer part (a beam in the frame's plane, from f0). Returns 1 if it reached the wall. */
/* whether anything stands in front of the wall in the box x0..x1, y0..y1, out to `out` (a porch, a bay, a canopy) */
static int vol_in_way(const HGraph *g, const HInsert *in, float x0, float x1, float y0, float y1, float out) {
    HVol own;
    const HVol *m = home_unit_vol(g, in->vol, in->unit, &own);
    for (int i = 0; i < g->nvol; ++i) {
        const HVol *v = &g->vol[i];
        if (v->role <= HV_ROW || (v->role == HV_PORCH && home_porch_recessed(v->kind)) || v->z0 > m->z0 - 0.01f) continue;
        if (v->unit != in->unit && v->unit != HG_ROW_WIDE) continue;
        if (overlap(v->x0, v->x1, x0, x1, 0.05f) && out > -0.05f && m->z0 - v->z0 > -0.05f && y0 < v->top + 0.15f && y1 > v->y0 - 0.05f) return 1;
    }
    return 0;
}

static int mb_tie(MB *b, const float (*win)[4], int nw, int role, float x0, float x1, float y0, float y1, float f0, float out, int beam) {
    /* (HM5n3b1: on North America's five, clear of the windows' margins outright: home_shell.c's "something in front" test
     * has no tolerance, and a tie a centimetre into one left the Spanish round window uncut) */
    const float e = na5(b->g->style) ? 0.01f : 0.0f;
    if (clear_of(win, nw, x0 - e - HEPS * (e > 0.0f), x1 + e + HEPS * (e > 0.0f), y0 - e - HEPS * (e > 0.0f), y1 + e + HEPS * (e > 0.0f)) &&
        !vol_in_way(b->g, b->in, x0, x1, y0, y1, out)) {
        mb_rect(b, HMB_ELEV, role, x0, y0, x1, y1, -INTO_WALL_M, out);
        return 1;
    }
    if (beam) mb_rect(b, HMB_ELEV, HMR_BEAM, x0, y0, x1, y1, f0, out);
    return 0;
}

static float floor_y(const HGraph *g, int k) { return g->plinth + (float)k * g->storeyH; }

/* HM5n3b1: an arched frame's arch (HIS_ARCH): its crown 0.12 m under the head, a half circle across the opening between the
 * legs where that keeps its springing over the door's head room (2.4 m) and 0.3 m over what stands under it (a canopy, a
 * porch), else a segment; none flatter than 0.6 of a half circle. Its centre (cx, yc), radius and half angle. */
#define ARCH_KEY 0.12f
static int arch_geom(const HGraph *g, const HInsert *in, float y0, float y1, float *cx, float *yc, float *R, float *phi) {
    const float c = 0.5f * (in->x1 - in->x0) - in->w, yt = y1 - in->w - ARCH_KEY;
    float clear = y0 + 2.4f;
    HVol own;
    const HVol *m = home_unit_vol(g, in->vol, in->unit, &own);
    for (int i = 0; i < g->nvol; ++i) {
        const HVol *v = &g->vol[i];
        if (v->role <= HV_ROW || (v->role == HV_PORCH && home_porch_recessed(v->kind)) || v->z0 > m->z0 - 0.01f) continue;
        if ((v->unit == in->unit || v->unit == HG_ROW_WIDE) && overlap(v->x0, v->x1, in->x0, in->x1, 0.0f)) clear = fmaxf(clear, v->top + 0.3f);
    }
    const float h = fminf(c, yt - clear);
    if (c < 0.5f || h < 0.6f * c) return 0;
    *R = (c * c + h * h) / (2.0f * h);
    *cx = 0.5f * (in->x0 + in->x1); *yc = yt - *R;
    *phi = asinf(fminf(1.0f, c / *R));
    return 1;
}

/* A frame: its plane `depth` out, the members `t` thick from depth - t, `w` wide; tied back by shelves at its floor lines
 * and a slab at its head where they clear the windows. */
static void frame_members(MB *b, const HGraph *g, const HInsert *in, float y0, float y1, const float (*win)[4], int nw) {
    const float X0 = in->x0, X1 = in->x1, w = in->w, D = in->depth, f0 = D - in->t, hw = 0.5f * w;
    const int ground = in->s0 == 0;
    float lv[8];
    int nl = 0;
    lv[nl++] = y0;
    for (int k = in->s0 + 1; k <= in->s1 && nl < 6; ++k) lv[nl++] = floor_y(g, k);
    lv[nl++] = y1;
    /* the legs and the head */
    float c = 0.0f;
    switch (in->shape) {
    case HIS_CHAMFER:
        c = fminf(0.9f, fmaxf(w + 0.25f, 0.25f * (X1 - X0)));
        /* fall through */
    case HIS_PORTAL: case HIS_ZIGZAG:
        mb_rect(b, HMB_ELEV, HMR_LEG, X0, y0, X0 + w, y1 - c, f0, D);
        mb_rect(b, HMB_ELEV, HMR_LEG, X1 - w, y0, X1, y1 - c, f0, D);
        if (c > 0.0f) {
            /* the corners cut at 45 degrees: from the legs' tops to the head's ends */
            const float l[4][2] = { { X0, y1 - c }, { X0 + w, y1 - c }, { X0 + c, y1 - w }, { X0 + c, y1 } };
            const float r[4][2] = { { X1 - w, y1 - c }, { X1, y1 - c }, { X1 - c, y1 }, { X1 - c, y1 - w } };
            mb_poly(b, HMB_ELEV, HMR_LEG, l, 4, f0, D);
            mb_poly(b, HMB_ELEV, HMR_LEG, r, 4, f0, D);
        }
        mb_rect(b, HMB_ELEV, HMR_BEAM, X0 + c, y1 - w, X1 - c, y1, f0, D);
        break;
    case HIS_LEAN: {
        /* one leg raked, its foot in by |lean| (a trapezoid wider at its head) */
        const float L = fminf(fabsf(in->lean), 0.5f * (X1 - X0) - 1.2f * w);
        if (in->lean >= 0.0f) { mb_rect(b, HMB_ELEV, HMR_LEG, X0, y0, X0 + w, y1, f0, D); mb_rake(b, HMR_LEG, X1 - hw - fmaxf(L, 0.0f), y0, X1 - hw, y1, w, f0, D); }
        else { mb_rect(b, HMB_ELEV, HMR_LEG, X1 - w, y0, X1, y1, f0, D); mb_rake(b, HMR_LEG, X0 + hw + fmaxf(L, 0.0f), y0, X0 + hw, y1, w, f0, D); }
        mb_rect(b, HMB_ELEV, HMR_BEAM, X0, y1 - w, X1, y1, f0, D);
        break;
    }
    case HIS_APEX: {
        const float xc = 0.5f * (X0 + X1);
        mb_rake(b, HMR_LEG, X0 + hw, y0, xc, y1, w, f0, D);
        mb_rake(b, HMR_LEG, X1 - hw, y0, xc, y1, w, f0, D);
        break;
    }
    case HIS_ARCH: {
        /* HM5n3b1: two legs and a head, the arch under the head between them, its spandrels upright strips over its chords
         * (each convex), eight across */
        mb_rect(b, HMB_ELEV, HMR_LEG, X0, y0, X0 + w, y1, f0, D);
        mb_rect(b, HMB_ELEV, HMR_LEG, X1 - w, y0, X1, y1, f0, D);
        mb_rect(b, HMB_ELEV, HMR_BEAM, X0 + w, y1 - w, X1 - w, y1, f0, D);
        float cx, yc, R, phi;
        if (!arch_geom(g, in, y0, y1, &cx, &yc, &R, &phi)) break;
        const float yt = y1 - w;
        for (int k = 0; k < 8; ++k) {
            const float pa = -phi + 2.0f * phi * (float)k / 8.0f, pb = -phi + 2.0f * phi * (float)(k + 1) / 8.0f;
            /* (into the head and, at the springings, the legs a little: no face lies against theirs) */
            const float xa = cx + R * sinf(pa) - (k == 0 ? 0.02f : 0.0f), xb = cx + R * sinf(pb) + (k == 7 ? 0.02f : 0.0f);
            const float p[4][2] = { { xa, yc + R * cosf(pa) }, { xb, yc + R * cosf(pb) }, { xb, yt + 0.02f }, { xa, yt + 0.02f } };
            mb_poly(b, HMB_ELEV, HMR_BEAM, p, 4, f0, D);
        }
        break;
    }
    default: break;
    }
    /* the zigzag's diagonals, one a storey, turn about */
    if (in->shape == HIS_ZIGZAG)
        for (int i = 0; i + 1 < nl; ++i) {
            const float ya = lv[i] + (i == 0 && !ground ? w : 0.0f), yb = lv[i + 1] - (i + 2 == nl ? w : 0.0f);
            const float xl = X0 + w + hw, xr = X1 - w - hw;
            if (i & 1) mb_rake(b, HMR_LEG, xr, ya, xl, yb, w, f0, D);
            else mb_rake(b, HMR_LEG, xl, ya, xr, yb, w, f0, D);
        }
    /* the foot of a hung one: a beam in its plane and a shelf back to the wall at its floor line */
    if (!ground) {
        mb_rect(b, HMB_ELEV, HMR_BEAM, X0, y0, X1, y0 + fmaxf(w, 0.25f), f0, D);
        mb_tie(b, win, nw, HMR_SHELF, X0, X1, y0, floor_y(g, in->s0) + 0.02f, f0, D, 0);
    }
    /* shelves at the floor lines between (an apex's only as wide as its legs there) */
    for (int i = 1; i + 1 < nl; ++i) {
        float xa = X0, xb = X1;
        if (in->shape == HIS_APEX) {
            const float f = (lv[i] - y0) / (y1 - y0), xc = 0.5f * (X0 + X1);
            xa = X0 + hw + (xc - X0 - hw) * f; xb = X1 - hw - (X1 - hw - xc) * f;
        }
        mb_tie(b, win, nw, HMR_SHELF, xa, xb, lv[i] - 0.2f, lv[i] + 0.02f, f0, D, 1);
    }
    /* the head's slab back to the wall */
    if (in->shape != HIS_APEX) mb_tie(b, win, nw, HMR_SHELF, X0 + c, X1 - c, y1 - 0.17f, y1, f0, f0 + 0.02f, 0);   /* (0.3 m under a floor is a recess's ceiling's plane) */
}

/* The piers of the front about bay line x: from the window left of it to the one right (their margins), within lo..hi. */
static void pier_at(const float (*win)[4], int nw, float x, float ya, float yb, float lo, float hi, float *pl, float *pr) {
    *pl = lo; *pr = hi;
    for (int i = 0; i < nw; ++i) {
        if (yb <= win[i][2] || ya >= win[i][3]) continue;
        const float c = 0.5f * (win[i][0] + win[i][1]);
        if (c < x) *pl = fmaxf(*pl, win[i][1]);
        else *pr = fminf(*pr, win[i][0]);
    }
}

/* Blades on the bay lines (in plan, raked by lean), a grid's shelves, a crown's slats between two cheeks. */
/* A brise-soleil (the bungalow sheet's panel 6, Japan's, the compound's): thin upright fins a 0.4 m pitch standing off the
 * wall in front of the windows, between two cheeks `w` wide, a head beam and (hung) a foot; brackets back to the wall at
 * the floor lines. */
static void brise_members(MB *b, const HGraph *g, const HInsert *in, float y0, float y1, const float (*win)[4], int nw) {
    const float X0 = in->x0, X1 = in->x1, w = in->w, D = in->depth, f0 = fmaxf(INS_OFF, D - 0.32f);
    const int ground = y0 < 0.05f;
    mb_rect(b, HMB_ELEV, HMR_POST, X0, y0, X0 + w, y1, f0, D);
    mb_rect(b, HMB_ELEV, HMR_POST, X1 - w, y0, X1, y1, f0, D);
    mb_rect(b, HMB_ELEV, HMR_BEAM, X0 + w, y1 - 0.16f, X1 - w, y1, f0, D);
    if (!ground) mb_rect(b, HMB_ELEV, HMR_BEAM, X0 + w, y0, X1 - w, y0 + 0.16f, f0, D);
    const float a = X0 + w, L = X1 - w - a;
    const int ns = (int)floorf(L / 0.4f);
    for (int k = 1; k < ns && b->n < b->max - 8; ++k) {
        const float x = a + L * (float)k / (float)ns;
        mb_rect(b, HMB_ELEV, HMR_SLAT, x - 0.035f, y0 + (ground ? 0.0f : 0.16f), x + 0.035f, y1 - 0.16f, f0 + 0.02f, D - 0.02f);
    }
    if (!ground && in->s0 > 0) mb_tie(b, win, nw, HMR_TIE, X0, X1, y0, floor_y(g, in->s0) + 0.02f, f0, f0 + 0.02f, 0);
    for (int k = in->s0 + 1; k <= in->s1 + 1; ++k) {
        const float ya = k <= in->s1 ? floor_y(g, k) - 0.18f : y1 - 0.16f, yb = k <= in->s1 ? floor_y(g, k) : y1;
        if (yb > y1 + HEPS) break;
        mb_tie(b, win, nw, HMR_TIE, X0, X0 + w, ya, yb, f0, f0 + 0.02f, 0);
        mb_tie(b, win, nw, HMR_TIE, X1 - w, X1, ya, yb, f0, f0 + 0.02f, 0);
    }
}

static void fin_members(MB *b, const HGraph *g, const HInsert *in, float y0, float y1, const float (*win)[4], int nw) {
    if (in->shape == HIS_BLADE_SQ) { brise_members(b, g, in, y0, y1, win, nw); return; }
    float s0, bw;
    const int nb = home_front_bays(g, in->vol, in->unit, &s0, &bw);
    if (nb <= 0) return;
    const float lo = s0 + FIN_PARTY, hi = s0 + bw * (float)nb - FIN_PARTY, D = in->depth;
    const int crown = in->shape == HIS_LOUVRE;
    float bx0 = 1e9f, bx1 = -1e9f;
    int first = -1, last = -1;
    for (int j = 0; j <= nb; ++j) {
        const float x = s0 + bw * (float)j;
        if (x < in->x0 - 0.01f || x > in->x1 + 0.01f) continue;
        if (first < 0) first = j;
        last = j;
    }
    for (int j = first; j >= 0 && j <= last; ++j) {
        if (crown && j != first && j != last) continue;
        const float x = s0 + bw * (float)j;
        float pl, pr;
        pier_at(win, nw, x, y0, y1, lo, hi, &pl, &pr);
        const float wb = fminf(in->w, pr - pl - 0.02f);
        if (wb < 0.1f) {
            /* a grid's or a crown's upright with no pier to stand on: off the wall, on the bay line, tied by the shelves */
            if ((in->shape == HIS_GRID || crown) && D >= INS_OFF + 0.15f) {
                const float xc = fminf(fmaxf(x, lo + 0.5f * in->w), hi - 0.5f * in->w);
                const float p[4][2] = { { xc - 0.5f * in->w, INS_OFF }, { xc + 0.5f * in->w, INS_OFF }, { xc + 0.5f * in->w, D }, { xc - 0.5f * in->w, D } };
                mb_poly(b, HMB_PLAN, HMR_POST, p, 4, y0, y1);
                bx0 = fminf(bx0, xc - 0.5f * in->w); bx1 = fmaxf(bx1, xc + 0.5f * in->w);
            }
            continue;
        }
        /* on the bay line if the pier allows, else the pier's middle */
        const float xc = fminf(fmaxf(x, pl + 0.01f + 0.5f * wb), pr - 0.01f - 0.5f * wb);
        /* a raked blade (the Georgian sheet's panel 3): square on its pier out to the shell's window test (0.36 m), then raked
         * by lean in front of the windows to its tip; its tip within the slice */
        float L = in->shape == HIS_BLADE && D > 0.5f ? in->lean : 0.0f;
        if (L > 0.0f) L = fminf(L, hi - (xc + 0.5f * wb));
        if (L < 0.0f) L = fmaxf(L, lo - (xc - 0.5f * wb));
        if (fabsf(L) < 0.15f) L = 0.0f;   /* (a slight rake would lay its sides on its base's: one straight blade) */
        const float sq = L != 0.0f ? 0.37f : D;
        const float p[4][2] = { { xc - 0.5f * wb, -INTO_WALL_M }, { xc + 0.5f * wb, -INTO_WALL_M }, { xc + 0.5f * wb, sq }, { xc - 0.5f * wb, sq } };
        mb_poly(b, HMB_PLAN, HMR_FIN, p, 4, y0, y1);
        if (L != 0.0f) {
            const float q[4][2] = { { xc - 0.5f * wb, 0.36f }, { xc + 0.5f * wb, 0.36f }, { xc + 0.5f * wb + L, D }, { xc - 0.5f * wb + L, D } };
            mb_poly(b, HMB_PLAN, HMR_FIN, q, 4, y0, y1);
        }
        bx0 = fminf(bx0, xc - 0.5f * wb); bx1 = fmaxf(bx1, xc + 0.5f * wb);
    }
    if (in->shape == HIS_BLADE && b->n < 2) {
        /* no piers for them (a narrow front's windows fill its bays): panels raked in plan standing off the wall in front of
         * the windows, about 0.8 m apart, a head beam over them and brackets back to the wall at its floor lines */
        b->n = 0;
        if (D < INS_OFF + 0.25f) return;
        const int np = (int)fmaxf(2.0f, floorf((hi - lo) / 0.8f) + 1.0f);
        const float pw = fminf(in->w, 0.2f), step = (hi - lo - pw) / (float)(np - 1);
        float L = in->lean;
        L = L > 0.0f ? fminf(L, 0.5f * step) : fmaxf(L, -0.5f * step);
        for (int k = 0; k < np; ++k) {
            float xa = lo + step * (float)k;
            if (L > 0.0f) xa = fminf(xa, hi - pw - L); else xa = fmaxf(xa, lo - L);
            const float p[4][2] = { { xa, INS_OFF }, { xa + pw, INS_OFF }, { xa + pw + L, D }, { xa + L, D } };
            mb_poly(b, HMB_PLAN, HMR_FIN, p, 4, y0, y1);
        }
        mb_rect(b, HMB_ELEV, HMR_BEAM, lo, y1 - 0.16f, hi, y1, INS_OFF, D);
        for (int k = in->s0 + 1; k <= in->s1 + 1; ++k) {
            const float ya = k <= in->s1 ? floor_y(g, k) - 0.18f : y1 - 0.16f, yb = k <= in->s1 ? floor_y(g, k) : y1;
            if (yb > y1 + HEPS) break;
            mb_tie(b, win, nw, HMR_TIE, lo, lo + pw, ya, yb, INS_OFF, INS_OFF + 0.02f, 0);
            mb_tie(b, win, nw, HMR_TIE, hi - pw, hi, ya, yb, INS_OFF, INS_OFF + 0.02f, 0);
        }
        return;
    }
    if (bx1 - bx0 < 0.5f) return;
    if (in->shape == HIS_GRID) {
        /* shelves at its floor lines and its top: an egg-crate */
        for (int kk = in->s0; kk <= in->s1; ++kk) {
            if (kk == 0) continue;
            const float f = floor_y(g, kk);
            mb_tie(b, win, nw, HMR_SHELF, bx0, bx1, kk == in->s0 ? y0 : f - 0.2f, f + 0.02f, D, D, 0);
        }
        mb_tie(b, win, nw, HMR_SHELF, bx0, bx1, y1 - 0.17f, y1, D, D, 0);
    }
    if (crown) {
        /* slats 0.05 m thick a 0.24 m pitch, 0.42 m off the wall and more; a cap over them */
        const float sa = fmaxf(INS_OFF + 0.02f, D - 0.25f);
        for (float y = y0 + 0.35f; y < y1 - 0.25f; y += 0.24f) mb_rect(b, HMB_ELEV, HMR_SLAT, bx0 + 0.02f, y, bx1 - 0.02f, y + 0.05f, sa, D - 0.03f);
        if (!mb_tie(b, win, nw, HMR_SHELF, bx0, bx1, y1 - 0.14f, y1, sa, D, 0)) mb_rect(b, HMB_ELEV, HMR_BEAM, bx0, y1 - 0.14f, bx1, y1, sa, D);
    }
}

/* A honeycomb: flat-topped hexagons of corner radius r, a column every 1.5 r and the odd ones half a hexagon up; each a ring
 * of six members round its glass (the window it frames), a side shared by two hexagons one member. */
static const int8_t HEXCELL[4][5][2] = {
    { { 0, 0 } }, { { 0, 0 }, { 0, 1 } }, { { 0, 0 }, { 0, 1 }, { 1, 0 } }, { { 0, 0 }, { 0, 1 }, { 1, 0 }, { 2, 0 }, { 2, 1 } },
};
static int hex_layout(int cells) { return cells >= 5 ? 3 : cells >= 3 ? 2 : cells == 2 ? 1 : 0; }
static int hex_count(int cells) { static const int N[4] = { 1, 2, 3, 5 }; return N[hex_layout(cells)]; }
static float hex_width(int cells, float r) { static const float W[4] = { 2.0f, 2.0f, 3.5f, 5.0f }; return W[hex_layout(cells)] * r; }
static float hex_height(int cells, float r) { return (cells >= 2 ? 4.0f : 2.0f) * 0.8660254f * r; }

static void hex_members(MB *b, const HGraph *g, const HInsert *in, float y0) {
    const float R = in->r, hh = 0.8660254f * R, Ri = R - in->w / 0.8660254f, D = in->depth;
    if (Ri < 0.3f) return;
    const int L = hex_layout(in->cells), n = hex_count(in->cells);
    const float yb = fmaxf(floor_y(g, in->s0), y0 + INS_SLAB);
    float cx[5], cy[5];
    for (int i = 0; i < n; ++i) {
        const int c = HEXCELL[L][i][0], r = HEXCELL[L][i][1];
        cx[i] = in->x0 + R + 1.5f * R * (float)c;
        cy[i] = yb + hh + 2.0f * hh * (float)r + ((c & 1) ? hh : 0.0f);
    }
    for (int i = 0; i < n; ++i)
        for (int e = 0; e < 6; ++e) {
            const float a0 = 1.0471976f * (float)e, a1 = 1.0471976f * (float)(e + 1);
            const float mx = cx[i] + R * 0.5f * (cosf(a0) + cosf(a1)), my = cy[i] + R * 0.5f * (sinf(a0) + sinf(a1));
            /* the side's other hexagon: emitted by the first of the two */
            int other = -1;
            for (int j = 0; j < n && other < 0; ++j) {
                if (j == i) continue;
                for (int f = 0; f < 6; ++f) {
                    const float b0 = 1.0471976f * (float)f, b1 = 1.0471976f * (float)(f + 1);
                    if (fabsf(cx[j] + R * 0.5f * (cosf(b0) + cosf(b1)) - mx) < 0.01f && fabsf(cy[j] + R * 0.5f * (sinf(b0) + sinf(b1)) - my) < 0.01f) { other = j; break; }
                }
            }
            if (other >= 0 && other < i) continue;
            float p[8][2];
            int np = 0;
            p[np][0] = cx[i] + R * cosf(a0); p[np][1] = cy[i] + R * sinf(a0); np++;
            p[np][0] = cx[i] + R * cosf(a1); p[np][1] = cy[i] + R * sinf(a1); np++;
            p[np][0] = cx[i] + Ri * cosf(a0); p[np][1] = cy[i] + Ri * sinf(a0); np++;
            p[np][0] = cx[i] + Ri * cosf(a1); p[np][1] = cy[i] + Ri * sinf(a1); np++;
            if (other >= 0) {
                /* the other's inner corners on that side: the reflection of ours through the side */
                for (int q = 2; q < 4; ++q) { p[np][0] = 2.0f * mx - p[q][0]; p[np][1] = 2.0f * my - p[q][1]; np++; }
            }
            float hp[8][2];
            const int nh = hull(p, np, hp);
            mb_poly(b, HMB_ELEV, HMR_RING, hp, nh, -INTO_WALL_M, D);
        }
    /* the glass, inside the rings */
    for (int i = 0; i < n; ++i) {
        float p[6][2];
        for (int e = 0; e < 6; ++e) { p[e][0] = cx[i] + (Ri + 0.02f) * cosf(1.0471976f * (float)e); p[e][1] = cy[i] + (Ri + 0.02f) * sinf(1.0471976f * (float)e); }
        mb_poly(b, HMB_ELEV, HMR_GLASS, p, 6, -INTO_WALL_M, D - 0.15f);
    }
}

/* A screen strip: two posts and a head in a plane `depth` out (a foot on the ground or a beam over a corbel), brackets back
 * to the wall at the floor lines; the lattice between them is the dressing's. */
static void strip_members(MB *b, const HGraph *g, const HInsert *in, float y0, float y1, const float (*win)[4], int nw) {
    const float X0 = in->x0, X1 = in->x1, w = in->w, D = in->depth, f0 = D - in->t;
    const int ground = in->s0 == 0;
    mb_rect(b, HMB_ELEV, HMR_POST, X0, y0, X0 + w, y1, f0, D);
    mb_rect(b, HMB_ELEV, HMR_POST, X1 - w, y0, X1, y1, f0, D);
    mb_rect(b, HMB_ELEV, HMR_BEAM, X0 + w, y1 - w, X1 - w, y1, f0, D);
    mb_rect(b, HMB_ELEV, HMR_BEAM, X0 + w, y0, X1 - w, y0 + (ground ? 0.25f : w), f0, D);
    if (!ground) mb_tie(b, win, nw, HMR_TIE, X0, X1, y0, floor_y(g, in->s0) + 0.02f, f0, f0 + 0.02f, 0);
    for (int k = in->s0 + 1; k <= in->s1 + 1; ++k) {
        const float ya = k <= in->s1 ? floor_y(g, k) - 0.18f : y1 - 0.18f, yb = k <= in->s1 ? floor_y(g, k) : y1;
        if (yb > y1 + HEPS) break;
        mb_tie(b, win, nw, HMR_TIE, X0, X0 + w, ya, yb, f0, f0 + 0.02f, 0);
        mb_tie(b, win, nw, HMR_TIE, X1 - w, X1, ya, yb, f0, f0 + 0.02f, 0);
    }
}

/* ---------------------------------------------------------------------------
 * HM5c2c1: stairs. The layout along the front (the plan's "HM5c2c1"): a stair rises the way in->lean points, to a landing
 * STAIR_LAND long round its door at in->door on each floor it reaches.
 *   straight  one climb: its flight against the wall (out 0..w) from the foot up to the landing; hung, a landing at a door
 *             on the floor below beyond its foot
 *   dog-leg   a climb a storey: the first flight in the outer lane (out w + STAIR_GAP .. D) from beside the landing away
 *             from it, a half landing, the second in the lane against the wall back to the landing; a second storey's
 *             climb stacked over the first (the same risers a flight, so the half landings stand over each other)
 * Concrete: an inclined slab a flight (STAIR_V plumb) with a triangle a step on it, landings STAIR_LT thick, upstands
 * (in->screen) on the open sides and a spine between a dog-leg's lanes; columns under a grounded dog-leg's half landings and
 * its landing's free corner. Steel (in->cage): two stringers a flight, plate treads, plate landings on posts.
 * ------------------------------------------------------------------------- */

typedef struct StairPlan {
    int   nclimb, n;       /* climbs (a storey each); risers a climb's flight (straight) or each flight (dog-leg) */
    int   dog, hung;
    float s, t, w, D, Lh;  /* the way it rises; a tread; a flight's width; out; half a landing */
    float yA[3], h[3];     /* each climb's foot and its risers */
    float xf;              /* the foot riser's x (straight); a dog-leg's first flight's (beside the landing) */
    float xh0, xh1;        /* a dog-leg's half landings, from the near edge to the far */
    float xb0, xb1;        /* a hung straight stair's bottom landing */
} StairPlan;

static float floor_y(const HGraph *g, int k);

static int stair_plan(const HGraph *g, const HInsert *in, StairPlan *P) {
    memset(P, 0, sizeof(*P));
    P->dog = in->shape == HIS_DOGLEG; P->hung = in->s0 > 0;
    P->s = in->lean >= 0.0f ? 1.0f : -1.0f; P->t = in->t; P->w = in->w; P->D = in->depth; P->Lh = 0.5f * (in->r > STAIR_LAND ? in->r : STAIR_LAND);
    P->nclimb = in->s1 - in->s0;
    if (P->nclimb < 1 || P->nclimb > 2 || (!P->dog && P->nclimb != 1) || P->t < 0.15f) return 0;
    for (int c = 0; c < P->nclimb; ++c) P->yA[c] = in->s0 + c == 0 ? 0.0f : floor_y(g, in->s0 + c);
    const float rise0 = floor_y(g, in->s0 + 1) - P->yA[0];
    if (P->dog) {
        P->n = (int)ceilf(rise0 / (2.0f * STAIR_HMAX) - 1e-4f);   /* risers a flight, the same every climb */
        for (int c = 0; c < P->nclimb; ++c) P->h[c] = (floor_y(g, in->s0 + c + 1) - P->yA[c]) / (float)(2 * P->n);
        P->xf = in->door + P->s * P->Lh;
        P->xh0 = P->xf + P->s * (float)(P->n - 1) * P->t;
        P->xh1 = P->xh0 + P->s * (P->w + 0.1f);
    } else {
        /* the steepest the risers allow: a terrace unit's front is short (a hung one's, a self-built favela's, steeper still) */
        P->n = (int)ceilf(rise0 / (P->hung ? STAIR_HMAX_HUNG : STAIR_HMAX) - 1e-4f);
        P->h[0] = rise0 / (float)P->n;
        P->xf = in->door - P->s * P->Lh - P->s * (float)(P->n - 1) * P->t;
        if (P->hung) { P->xb1 = P->xf; P->xb0 = P->xf - P->s * STAIR_LAND; }
    }
    return 1;
}

/* the stair's extent along the front, from its plan */
static void stair_extent(const StairPlan *P, float door, float *x0, float *x1) {
    float a = door - P->Lh, b = door + P->Lh;
    const float e[3] = { P->xf, P->dog ? P->xh1 : P->xf, P->hung ? P->xb0 : P->xf };
    for (int i = 0; i < 3; ++i) { a = fminf(a, e[i]); b = fmaxf(b, e[i]); }
    *x0 = a; *x1 = b;
}

/* A stair's doors: their floors and middles. */
static int stair_doors(const HGraph *g, const HInsert *in, int *k, float *x, int max) {
    StairPlan P;
    if (!stair_plan(g, in, &P)) return 0;
    int n = 0;
    if (P.hung && n < max) { k[n] = in->s0; x[n] = P.dog ? in->door : 0.5f * (P.xb0 + P.xb1); n++; }
    for (int f = in->s0 + 1; f <= in->s1 && n < max; ++f) { k[n] = f; x[n] = in->door; n++; }
    return n;
}

int home_insert_door_at(const HGraph *g, int u, int k, float x, float z, float hw, float mx, float mz) {
    for (int i = 0; i < g->nins; ++i) {
        const HInsert *in = &g->ins[i];
        if (in->kind != HI_STAIRS || in->unit != u || k < in->s0 || k > in->s1) continue;
        float ex, ez, nx, nz, fx0, fz0;
        home_ins_axes(in, &ex, &ez, &nx, &nz);
        home_ins_point(in, 0.0f, 0.0f, &fx0, &fz0);
        /* a window on the stair's own wall: facing its way, in its face */
        if (nx * mx + nz * mz < 0.9f || fabsf((x - fx0) * nx + (z - fz0) * nz) > 0.3f) continue;
        const float a = (x - fx0) * ex + (z - fz0) * ez;
        int fk[4];
        float fa[4];
        const int n = stair_doors(g, in, fk, fa, 4);
        for (int j = 0; j < n; ++j)
            if (fk[j] == k && fabsf(a - fa[j]) < hw + 0.5f * INS_DOOR_W + 0.1f) return 1;
    }
    return 0;
}

/* One flight: n risers of h from the foot riser at xa (height ya) the way s points, treads t, in the lane o0..o1. */
static void flight_members(MB *b, const HInsert *in, float xa, float ya, int n, float h, float s, float t, float o0, float o1, int outer) {
    const float xe = xa + s * (float)(n - 1) * t;   /* the last riser: the landing's edge */
    const float top = ya + (float)n * h;
    if (in->cage) {
        /* stringers at the lane's sides, plate treads between */
        const float V = 0.22f;
        for (int q = 0; q < 2; ++q) {
            const float a0 = q ? o1 - 0.03f : o0, a1 = q ? o1 : o0 + 0.03f;
            /* along the nosings, V deep plumb; its foot cut level at the flight's foot */
            float p[5][2];
            int np = 0;
            const float yb0 = ya + h - V;
            p[np][0] = xa; p[np][1] = ya + h; np++;
            p[np][0] = xe; p[np][1] = top; np++;
            p[np][0] = xe; p[np][1] = top - V; np++;
            if (yb0 < ya) {
                p[np][0] = xa + s * (ya - yb0) * t / h; p[np][1] = ya; np++;
                p[np][0] = xa; p[np][1] = ya; np++;
            } else { p[np][0] = xa; p[np][1] = yb0; np++; }
            mb_poly(b, HMB_ELEV, HMR_STRINGER, (const float (*)[2])p, np, a0, a1);
        }
        for (int i = 1; i < n; ++i) {
            const float xi = xa + s * (float)(i - 1) * t, y = ya + (float)i * h;
            mb_rect(b, HMB_ELEV, HMR_TREAD, fminf(xi, xi + s * t), y - 0.04f, fmaxf(xi, xi + s * t), y, o0 + 0.03f, o1 - 0.03f);
        }
        return;
    }
    /* the slab: under the line of the steps' inner corners, STAIR_V plumb; on the ground its foot cut level */
    const float x1i = xe, y1i = top - h;
    if (ya < 0.01f) {
        const float cut = xa + s * STAIR_V * t / h;
        const float p[4][2] = { { xa, 0.0f }, { cut, 0.0f }, { x1i, y1i - STAIR_V }, { x1i, y1i } };
        mb_poly(b, HMB_ELEV, HMR_FLIGHT, p, 4, o0, o1);
    } else {
        const float p[4][2] = { { xa, ya }, { xa, ya - STAIR_V }, { x1i, y1i - STAIR_V }, { x1i, y1i } };
        mb_poly(b, HMB_ELEV, HMR_FLIGHT, p, 4, o0, o1);
    }
    for (int i = 1; i < n; ++i) {
        const float xi = xa + s * (float)(i - 1) * t, y = ya + (float)i * h;
        const float p[3][2] = { { xi, y - h }, { xi, y }, { xi + s * t, y } };
        mb_poly(b, HMB_ELEV, HMR_STEP, p, 3, o0, o1);
    }
    /* its upstand on the open side (an outer lane's), from the slab's soffit to STAIR_UP over the nosings */
    if (in->screen && outer) {
        const float base = ya < 0.01f ? 0.0f : ya - STAIR_V;
        const float p[5][2] = { { xa, base }, { xa, ya + h + STAIR_UP }, { xe, top + STAIR_UP }, { xe, y1i - STAIR_V },
                                { ya < 0.01f ? xa + s * STAIR_V * t / h : xa, ya < 0.01f ? 0.0f : ya - STAIR_V } };
        float hp[5][2], c[8][2];
        memcpy(hp, p, sizeof(hp));
        const int nh = hull(hp, 5, c);
        mb_poly(b, HMB_ELEV, HMR_UPSTAND, (const float (*)[2])c, nh, o1 - STAIR_UT, o1);
    }
}

/* A landing xa..xb (either order) at floor y, out to D; its upstands on its outer edge and its free end (at xe, if set). */
static void landing_members(MB *b, const HInsert *in, float xa, float xb, float y, float D, float xe, int freeEnd) {
    const float x0 = fminf(xa, xb), x1 = fmaxf(xa, xb);
    const float T = in->cage ? 0.08f : STAIR_LT;
    mb_rect(b, HMB_ELEV, HMR_LANDING, x0, y - T, x1, y, -INTO_WALL_M, D);
    if (!in->screen || in->cage) return;
    mb_rect(b, HMB_ELEV, HMR_UPSTAND, x0, y - T, x1, y + STAIR_UP, D - STAIR_UT, D);
    if (freeEnd) {
        const float e0 = xe < 0.5f * (x0 + x1) ? x0 : x1 - STAIR_UT;
        mb_rect(b, HMB_ELEV, HMR_UPSTAND, e0, y - T, e0 + STAIR_UT, y + STAIR_UP, -INTO_WALL_M, D - STAIR_UT);
    }
}

/* a column (a concrete dog-leg's) or a post (a steel stair's) from the ground (or y0) to y1 at x, out d */
static void stair_post(MB *b, const HInsert *in, float x, float d, float y0, float y1) {
    const float c = in->cage ? 0.08f : STAIR_COL, hc = 0.5f * c;
    mb_rect(b, HMB_ELEV, HMR_LEG, x - hc, y0, x + hc, y1, d - c, d);
}

int home_stair_parts(const HGraph *g, const HInsert *in, HFlight *fl, int *nfl, HLanding *la, int *nla, float *tread) {
    StairPlan P;
    *nfl = *nla = 0;
    if (in->kind != HI_STAIRS || !stair_plan(g, in, &P)) return 0;
    *tread = P.t;
    const float s = P.s, w = P.w, D = P.D, ins = -INTO_WALL_M;
#define FL(XA, YA, H, S, O0, O1, OUT) do { HFlight *f_ = &fl[(*nfl)++]; f_->xa = (XA); f_->ya = (YA); f_->h = (H); f_->s = (S); \
                                          f_->o0 = (O0); f_->o1 = (O1); f_->n = P.n; f_->outer = (OUT); } while (0)
#define LA(A, B, Y, XF) do { HLanding *l_ = &la[(*nla)++]; l_->x0 = fminf((A), (B)); l_->x1 = fmaxf((A), (B)); l_->y = (Y); \
                             l_->d = D; l_->xFree = (XF); } while (0)
    if (!P.dog) {
        FL(P.xf, P.yA[0], P.h[0], s, ins, w, 1);
        /* the landing at the door, its free end away from the flight; a hung one's bottom landing beyond its foot */
        LA(in->door - P.Lh, in->door + P.Lh, floor_y(g, in->s1), in->door + s * P.Lh);
        if (P.hung) LA(P.xb0, P.xb1, P.yA[0], P.xb0);
    } else
        for (int c = 0; c < P.nclimb; ++c) {
            const float ya = P.yA[c], h = P.h[c], half = ya + (float)P.n * h, top = ya + 2.0f * (float)P.n * h;
            /* out in the outer lane, the half landing over both lanes, back in the lane against the wall to the landing */
            FL(P.xf, ya, h, s, w + STAIR_GAP, D, 1);
            LA(P.xh0, P.xh1, half, P.xh1);
            FL(P.xh0, half, h, -s, ins, w, 0);
            LA(in->door - P.Lh, in->door + P.Lh, top, in->door - s * P.Lh);
        }
#undef FL
#undef LA
    return 1;
}

int home_insert_doors(const HGraph *g, const HInsert *in, int *k, float *x, int max) {
    return in->kind == HI_STAIRS ? stair_doors(g, in, k, x, max) : 0;
}

static void stair_members(MB *b, const HGraph *g, const HInsert *in) {
    StairPlan P;
    HFlight fl[6];
    HLanding la[6];
    int nf, nl;
    float t;
    if (!stair_plan(g, in, &P) || !home_stair_parts(g, in, fl, &nf, la, &nl, &t)) return;
    const float s = P.s, w = P.w, D = P.D, T = in->cage ? 0.08f : STAIR_LT;
    for (int i = 0; i < nf; ++i) flight_members(b, in, fl[i].xa, fl[i].ya, fl[i].n, fl[i].h, fl[i].s, t, fl[i].o0, fl[i].o1, fl[i].outer);
    for (int i = 0; i < nl; ++i) landing_members(b, in, la[i].x0, la[i].x1, la[i].y, la[i].d, la[i].xFree, 1);
    if (!P.dog) {
        /* a grounded steel landing on two posts at its outer corners (a concrete one cantilevers from the wall) */
        if (!P.hung && in->cage) {
            const float top = floor_y(g, in->s1);
            stair_post(b, in, in->door - P.Lh + 0.06f, D, 0.0f, top - T);
            stair_post(b, in, in->door + P.Lh - 0.06f, D, 0.0f, top - T);
        }
        return;
    }
    /* the spine between a dog-leg's lanes (solid upstands): under the first flight's soffit, up to the second's upstand */
    for (int c = 0; c < P.nclimb && !in->cage && in->screen; ++c) {
        const float ya = P.yA[c], h = P.h[c], half = ya + (float)P.n * h, top = ya + 2.0f * (float)P.n * h;
        const float p[4][2] = { { P.xf, ya < 0.01f ? 0.0f : ya - STAIR_V }, { P.xh0, half - h - STAIR_V },
                                { P.xh0, half + h + STAIR_UP }, { P.xf, top + STAIR_UP } };
        float hp[4][2], q[8][2];
        memcpy(hp, p, sizeof(hp));
        const int nh = hull(hp, 4, q);
        mb_poly(b, HMB_ELEV, HMR_UPSTAND, (const float (*)[2])q, nh, w, w + STAIR_GAP);
    }
    /* columns: under the half landings' far outer corner (to the top one), and the landing's free outer corner */
    if (!P.hung) {
        const float c = in->cage ? 0.08f : STAIR_COL;
        const float topHalf = P.yA[P.nclimb - 1] + (float)P.n * P.h[P.nclimb - 1] - T;
        stair_post(b, in, P.xh1 - s * 0.5f * c, D, 0.0f, topHalf);
        const float topLand = P.yA[P.nclimb - 1] + 2.0f * (float)P.n * P.h[P.nclimb - 1] - T;
        stair_post(b, in, in->door - s * (P.Lh - 0.5f * c), D, 0.0f, topLand);
    }
}

/* HM5c2c1: a stair tower's head over a flat roof runs back over the deck (its door out onto the roof), over a parapet's
 * coping only on a pitched roof behind one; 0 where it stops under the eaves */
float home_tower_back(const HGraph *g, const HInsert *in) {
    if (in->kind != HI_TOWER) return 0.0f;
    if (in->design == 2) return COL2_BACK;   /* HM10b3a */
    if (in->design == 3) {   /* (the breast's back: the stack's) */
        HColStone S;
        return home_col_stone(g, in, &S) ? S.zb - in->z : 0.0f;
    }
    if (in->design == 5) {   /* HM10b3b2: (the cross roof's reach back up the slope) */
        HColArch A;
        return home_col_arch(g, in, &A) ? A.zr - in->z : 0.0f;
    }
    if (in->design == 4) {   /* HM10b3b1: (the sunroom's back, its band's) */
        HColSun S;
        return home_col_sun(g, in, &S) ? S.zb + 0.1f - in->z : 0.0f;
    }
    if (in->design == 6) {   /* HM10b3b3: (the shaft's back, the secondary tower's) */
        HColPylon P;
        return home_col_pylon(g, in, &P) ? fmaxf(P.tzb, P.qz1) - in->z : 0.0f;
    }
    HVol own;
    const HVol *m = home_unit_vol(g, in->vol, in->unit, &own);
    /* HM5n3b2: a solid tower's over a pitched main's street slope (none against a front gable or the colonial's cross gable: it
     * stands clear of it) */
    if (home_tower_solid(in) && in->face == HIF_CONCRETE) return 0.0f;   /* (HM10: the rubble's stack stands in front) */
    if (home_tower_solid(in) && !tower_rises(m)) {
        float xa, xb;
        if (home_xgable(g, in->unit, &xa, &xb, NULL, NULL) && overlap(xa, xb, in->x0, in->x1, 0.1f)) return 0.0f;
        return m->roof == HR_HIP || (m->roof == HR_GABLE && m->ridgeX) ? TOWER_BACK_P : 0.0f;
    }
    return !tower_rises(m) ? 0.0f : m->roof == HR_FLAT ? 1.0f : 0.3f;
}

float home_tower_glass_foot(const HGraph *g, const HInsert *in) {
    HTowerRubble R;
    if (home_tower_rubble(g, in, &R)) return R.floor;
    HVol own;
    return home_unit_vol(g, in->vol, in->unit, &own)->eaves;
}

int home_tower_rubble(const HGraph *g, const HInsert *in, HTowerRubble *r) {
    if (!home_tower_solid(in) || in->face != HIF_CONCRETE || in->design) return 0;   /* (HM10b3a: COL3's is home_col_stone) */
    HVol own;
    const HVol *m = home_unit_vol(g, in->vol, in->unit, &own);
    float y0, y1;
    home_insert_span(g, in, &y0, &y1);
    const uint32_t h = hash_combine(g->unit[in->unit].seed, 0x10AB0u);
    const float W = in->x1 - in->x0, sw = fminf(1.4f, fmaxf(1.1f, 0.42f * W));
    const int right = (int)(h & 1u);
    r->floor = g->plinth + (float)(in->s1 > 0 ? in->s1 : 1) * g->storeyH;
    r->roof = m->eaves + 0.25f;
    r->lip = 1.0f + 0.2f * hf(h, 1u);
    r->sx0 = right ? in->x1 - sw : in->x0; r->sx1 = right ? in->x1 : in->x0 + sw;
    r->rx0 = right ? in->x0 : in->x0 + sw; r->rx1 = right ? in->x1 - sw : in->x1;
    r->top = y1;
    return 1;
}

/* HM10: the craftsman's framed box (its sheet's 2, 6) */
int home_box_framed(const HGraph *g, const HInsert *in) {
    return g->style == HS_CRAFTSMAN && in->kind == HI_BOX && in->face == HIF_GLASS && in->x1 - in->x0 >= 1.6f;
}
int home_box_frame_col(const HGraph *g, const HInsert *in) {
    static const uint8_t C4[4] = { 1, 3, 2, 0 };   /* warm grey, buff, cool grey, pale cream */
    return C4[hash_combine(g->unit[in->unit].seed, 0x10F0u) & 3u];
}
/* ...its louvres over a third to a half of its glass, at the end its seed picks (craftsman 2: the box's street half) */
int home_box_louvres(const HGraph *g, const HInsert *in, float *x0, float *x1) {
    if (!home_box_framed(g, in)) return 0;
    const uint32_t h = hash_combine(g->unit[in->unit].seed, 0x10F1u);
    const float a = in->x0 + 0.30f, b = in->x1 - 0.30f, w = (b - a) * (0.34f + 0.16f * hf(h, 1u));
    if (w < 0.6f) return 0;
    if (h & 1u) { *x0 = a; *x1 = a + w; } else { *x0 = b - w; *x1 = b; }
    return 1;
}
/* ...the pergola (craftsman 2, 6): on a box at the top storey, its back 0.15 m in front of the eaves' or the verge's edge, a
 * metre deep at least over the deck; its rafters' top 2.4 m over the deck */
int home_box_pergola(const HGraph *g, const HInsert *in, float *deck, float *top, float *zback) {
    if (!home_box_framed(g, in)) return 0;
    HVol own;
    const HVol *m = home_unit_vol(g, in->vol, in->unit, &own);
    if (in->s1 + 1 < m->storeys || m->roof == HR_FLAT) return 0;
    const float zf = in->z - in->depth, zb = in->z - m->overhang - 0.15f;
    if (zb - (zf + 0.1f) < 1.0f) return 0;
    float y0, y1;
    home_insert_span(g, in, &y0, &y1);
    *deck = y1; *top = y1 + 2.4f; *zback = zb;
    return 1;
}

/* HM10: the cast canopy over a solid tower's door (triple-decker 6): the door's width and 0.3 m each side, up to 1 m out, as
 * far as the yard lets it (0.6 m at least) */
int home_tower_canopy(const HGraph *g, const HInsert *in, float *x0, float *x1, float *y, float *z0, float *z1) {
    if (!home_tower_solid(in) || in->design) return 0;   /* (HM10b3a: the colonial's designs have no door in them) */
    const float zf = in->z - in->depth, out = fminf(1.0f, zf - home_yard(g->region)->proj - 0.1f), cx = 0.5f * (in->x0 + in->x1);
    if (out < 0.6f) return 0;
    *x0 = fmaxf(in->x0, cx - 0.5f * INS_DOOR_W - 0.3f); *x1 = fminf(in->x1, cx + 0.5f * INS_DOOR_W + 0.3f);
    *y = 0.02f + INS_DOOR_H + 0.22f;
    *z0 = zf - out; *z1 = zf + 0.05f;
    return 1;
}

float home_tower_lip(const HGraph *g, const HInsert *in) {
    if (in->design == 3) return 0.0f;   /* HM10b3a: (COL3's rooms beside it, not before it) */
    HTowerRubble R;
    return home_tower_rubble(g, in, &R) ? R.lip : 0.0f;
}

int home_tower_head(const HGraph *g, const HInsert *in, float *x0, float *x1, float *y0, float *y1, float *z0, float *z1) {
    if (!home_tower_solid(in)) return 0;
    HVol own;
    const HVol *m = home_unit_vol(g, in->vol, in->unit, &own);
    const float back = home_tower_back(g, in), lip = home_tower_lip(g, in);
    if (back <= 0.0f && lip <= 0.0f) return 0;
    float ya, yb;
    home_insert_span(g, in, &ya, &yb);
    HColStone S;
    if (home_col_stone(g, in, &S)) {
        /* HM10b3a: COL3's stack over the roof, its cap */
        *x0 = fminf(S.xw, S.xb) - 0.1f; *x1 = fmaxf(S.xw, S.xb) + 0.1f; *y0 = S.yb; *y1 = S.cap;
        *z0 = S.zs - 0.1f; *z1 = S.zb + 0.1f;
        (void)yb;
        return 1;
    }
    HTowerRubble R;
    if (home_tower_rubble(g, in, &R)) {
        /* HM10: the glass room proud of the front, the stack beside it on up */
        *x0 = in->x0; *x1 = in->x1; *y0 = R.floor - 0.3f; *y1 = yb;
        *z0 = in->z - in->depth - R.lip; *z1 = in->z;
        return 1;
    }
    *x0 = in->x0; *x1 = in->x1;
    *y0 = lip > 0.0f ? home_tower_glass_foot(g, in) - 0.25f : m->eaves - 0.2f;
    *y1 = yb;
    *z0 = in->z - in->depth - lip; *z1 = in->z + back;
    return 1;
}

int home_tower_deck(const HGraph *g, const HInsert *in, float *x0, float *z0, float *x1, float *z1, float *y) {
    if (!home_tower_solid(in)) return 0;
    HVol own;
    const HVol *m = home_unit_vol(g, in->vol, in->unit, &own);
    if (tower_rises(m) || in->face == HIF_CONCRETE) return 0;   /* (HM10: the rubble's stack carries no deck) */
    float ya, yb;
    home_insert_span(g, in, &ya, &yb);
    const float back = home_tower_back(g, in), lip = 0.0f;
    *x0 = in->x0 + 0.1f; *x1 = in->x1 - 0.1f;
    *z0 = in->z - in->depth - lip + 0.1f; *z1 = in->z + back - 0.1f;
    *y = yb + TOWER_CAP;
    return 1;
}

int home_tower_screen(const HGraph *g, const HInsert *in, float *a0, float *a1, float *ya, float *yb) {
    if (in->kind != HI_TOWER || in->face != HIF_SCREEN) return 0;
    float y0, y1;
    home_insert_span(g, in, &y0, &y1);
    if (in->design == 2) {
        /* HM10b3a: COL2's grid, COL2_ACROSS blocks across its middle, from the first floor's sills to COL2_TOP_GAP under the
         * cap (its sheet's panel 2: the rosettes over the house's upper windows' height and on up), in whole pairs of rows of
         * blocks about COL2_BLOCK square (no wider in all than the tower less 0.25 m of concrete each side) */
        const float c = 0.5f * (in->x0 + in->x1), sill = g->plinth + g->storeyH + 0.85f;
        *yb = y1 - COL2_TOP_GAP;
        const float span = *yb - sill;
        int pairs = (int)floorf(span / (2.0f * COL2_BLOCK) + 0.5f);
        if (pairs > COL2_UP / 2) pairs = COL2_UP / 2;
        if (pairs < 2) return 0;
        float bs = span / (float)(2 * pairs);
        const float bmax = (in->x1 - in->x0 - 0.5f) / (float)COL2_ACROSS;
        if (bs > bmax) { bs = bmax; pairs = (int)fminf((float)(COL2_UP / 2), floorf(span / (2.0f * bs))); if (pairs < 2) return 0; }
        *ya = *yb - (float)(2 * pairs) * bs;
        *a0 = c - 0.5f * COL2_ACROSS * bs; *a1 = c + 0.5f * COL2_ACROSS * bs;
        return 1;
    }
    /* from over the door at its foot and the first floor's sills to under its head; the colonial's a panel its width (0.25 m
     * of concrete each side), the triple-decker's a strip up its middle (in->w wide) */
    *ya = fmaxf(g->plinth + g->storeyH + 0.3f, INS_DOOR_H + 0.6f);
    *yb = y1 - 0.6f;
    const float w = in->w > 0.3f ? fminf(in->w, in->x1 - in->x0 - 0.5f) : in->x1 - in->x0 - 0.5f, c = 0.5f * (in->x0 + in->x1);
    *a0 = c - 0.5f * w; *a1 = c + 0.5f * w;
    return *yb - *ya >= 1.2f && w >= 0.6f;
}

/* ---------------------------------------------------------------------------
 * HM10b3a: the colonial's designs' towers (home.h COL2_*, COL3_*; the plan's "b3a's design")
 * ------------------------------------------------------------------------- */

int home_col_side(const HGraph *g, const HInsert *in) {
    HVol own;
    const HVol *m = home_unit_vol(g, in->vol, in->unit, &own);
    return in->x0 + in->x1 > m->x0 + m->x1 ? +1 : -1;
}

int home_col_slit(const HGraph *g, const HInsert *in, float *z, float *y0, float *y1, int *side) {
    if (in->kind != HI_TOWER || in->design != 2) return 0;
    /* (the board's round 2: over the grid's height, its sheet's tall lit window up the tower's side) */
    float a0, a1, ya, yb;
    if (!home_tower_screen(g, in, &a0, &a1, &ya, &yb)) return 0;
    *side = home_col_side(g, in);
    *z = in->z - in->depth + 0.25f + 0.5f * COL2_SLIT_W;
    *y0 = ya; *y1 = yb;
    return *y1 - *y0 > 2.0f;
}

/* COL3's garage: a garage (not a carport) of one storey at main m's end at `out` (+1 x1, -1 x0), set out past the breast; -1
 * none */
static int col_wing(const HGraph *g, const HVol *m, int u, int out) {
    for (int i = 0; i < g->nvol; ++i) {
        const HVol *v = &g->vol[i];
        if (v->unit != u || v->role != HV_WING || v->kind != HWING_GARAGE || v->storeys > 1) continue;
        if (out > 0 ? v->x0 > m->x1 - 0.05f : v->x1 < m->x0 + 0.05f) return i;
    }
    return -1;
}

/* The stone and its rooms (home.h COL3_*, HColStone; the lab's mock-up, pmodel_lab --vig colonial3): the breast outside the
 * main's end wall at the section's end from the section's front back past the ridge's line, the stack over the ridge, the slab
 * at the first floor, the glass room on it against the breast, the box room behind against the end wall. */
int home_col_stone(const HGraph *g, const HInsert *in, HColStone *s) {
    if (in->kind != HI_TOWER || in->design != 3 || in->unit < 0 || in->unit >= g->nunit) return 0;
    HVol own;
    const HVol *m = home_unit_vol(g, in->vol, in->unit, &own);
    const HUnit *un = &g->unit[in->unit];
    memset(s, 0, sizeof(*s));
    const float o = (float)home_col_side(g, in);
    s->out = o;
    s->xw = o > 0.0f ? m->x1 : m->x0;
    s->xb = s->xw + o * COL3_BREAST;
    const float zr = 0.5f * (m->z0 + m->z1);   /* (the ridge's line) */
    s->zf = m->z0 - un->xgOut;
    s->zs = zr - 0.5f * COL3_STACK_D;
    s->zb = zr + 0.5f * COL3_STACK_D;
    s->yb = m->eaves + COL3_BREAST_UP;
    s->ys = s->yb + COL3_SHOULDER;
    s->top = m->top + COL3_STACK;
    s->cap = s->top + COL3_CAP;
    s->floor = g->plinth + g->storeyH;
    s->foot = s->floor - COL3_SLAB;
    s->sx = s->xw + o * COL3_SLAB_W;
    s->sz0 = s->zf + COL3_SLAB_SET;
    s->rx = s->xb + o * COL3_ROOM_W;
    s->rz0 = s->zf + COL3_ROOM_SET;
    s->rz1 = s->zb - COL3_ROOM_BACK;
    s->ye = m->eaves - COL3_ROOM_EAVES;
    s->zk = s->rz0 + COL3_ROOM_K * (s->rz1 - s->rz0);
    s->yt = s->ye + (s->zk - s->rz0) * tanf(COL3_ROOM_P * 0.017453293f);
    s->bx = s->xw + o * COL3_BOX_W;
    s->bz0 = s->rz1 + COL3_BOX_GAP;
    s->bz1 = s->bz0 + COL3_BOX_D;
    s->by = s->floor + COL3_BOX_H;
    s->sz1 = s->bz1;
    s->wing = col_wing(g, m, in->unit, o > 0.0f ? +1 : -1);
    return s->rz1 - s->rz0 > 1.0f;
}

int home_col_stone_u(const HGraph *g, int u, HColStone *s) {
    for (int i = 0; i < g->nins; ++i)
        if (g->ins[i].unit == u && home_col_stone(g, &g->ins[i], s)) return 1;
    return 0;
}

/* HM10b3b1: COL4's end, away from the unit's car wing (its panel's garage on the far side), else by its seed */
int home_col_sun_side(const HGraph *g, int mi, int u) {
    HVol own;
    const HVol *m = home_unit_vol(g, mi, u, &own);
    for (int i = 0; i < g->nvol; ++i)
        if (g->vol[i].unit == u && home_car_wing(&g->vol[i])) return g->vol[i].x0 + g->vol[i].x1 > m->x0 + m->x1 ? -1 : +1;
    return hash_combine(g->unit[u].seed, 0x1C3A0u) & 1u ? -1 : +1;
}

/* The sunroom (home.h COL4_*, HColSun; the lab's mock-up, pmodel_lab --vig colonial4): the insert spans the room along the
 * front (x0..x1: its outer face COL4_PAST past the end wall, its inner end short of the door), COL4_OUT out (depth); the
 * rest follows from the main. */
int home_col_sun(const HGraph *g, const HInsert *in, HColSun *s) {
    if (in->kind != HI_TOWER || in->design != 4 || in->unit < 0 || in->unit >= g->nunit) return 0;
    HVol own;
    const HVol *m = home_unit_vol(g, in->vol, in->unit, &own);
    memset(s, 0, sizeof(*s));
    const float o = (float)home_col_side(g, in);
    s->out = o;
    s->xw = o > 0.0f ? m->x1 : m->x0;
    s->xo = o > 0.0f ? in->x1 : in->x0;
    s->xi = o > 0.0f ? in->x0 : in->x1;
    s->zf = in->z - in->depth;
    s->zb = fminf(in->z + COL4_BACK, m->z1 - 1.0f);
    s->floor = g->plinth + g->storeyH;
    s->foot = fmaxf(s->floor - COL4_SLAB, g->plinth + home_win_head(g) + 0.15f);   /* (clear of the ground floor's windows' boxes) */
    s->yg = s->floor + COL4_UP;
    s->yt = m->eaves - COL4_GLASS;
    s->bt = s->yt + COL4_BAND;
    s->xg = s->xo - o * COL4_INSET;
    s->zg = s->zf + COL4_INSET;
    s->rx = s->xi + o * COL4_BOX_L;
    s->sx0 = s->xo - o * COL4_STK_IN;
    s->sx1 = s->sx0 - o * COL4_STK_W;
    s->sz1 = s->zb - COL4_STK_BACK;
    s->sz0 = s->sz1 - COL4_STK_D;
    s->sy1 = s->bt + COL4_STK_UP;
    s->px = s->xw - o * fminf(COL4_PIER, o * (s->xw - s->xi) - 0.3f);   /* (under the room, short of its inner end) */
    s->pz = in->z + COL4_PIER;
    return s->yt - s->yg > 1.6f && o * (s->xo - s->xi) > 3.0f && s->zb - in->z > 2.0f;
}

int home_col_sun_u(const HGraph *g, int u, HColSun *s) {
    for (int i = 0; i < g->nins; ++i)
        if (g->ins[i].unit == u && home_col_sun(g, &g->ins[i], s)) return 1;
    return 0;
}

/* HM10b3b2: COL5's converted wing: the unit's flat room wing at one of the main's ends (col5_wing), its design 5's */
float home_col5_depth(float W, float pitch, float overhang) {
    const float D2R = 0.0174532925f, tm = fmaxf(0.1f, tanf(pitch * D2R));
    const float fh = 0.5f * fminf(COL5_W_MAX, fmaxf(COL5_W_MIN, COL5_W_F * W));
    /* (the apex at COL5_PITCH, as home_col_arch draws it before any lowering; its cross roof's meeting with the slope, a margin
     * over home_col_arch's 0.1 short of the ridge's line) */
    const float rise = -overhang * tm + COL5_FOOT + tanf(COL5_PITCH * D2R) * fh + COL5_ROOF_T;
    return fmaxf(MIN_DEPTH, 2.0f * (rise / tm + 0.15f));
}

int home_col_arch_wing(const HGraph *g, int u) {
    if (g->style != HS_BUILDERCOLONIAL || u < 0 || u >= g->nunit || g->unit[u].design != 5) return -1;
    const int mi = main_vol(g);
    if (mi < 0) return -1;
    const HVol *m = &g->vol[mi];
    for (int i = 0; i < g->nvol; ++i) {
        const HVol *v = &g->vol[i];
        if (v->role != HV_WING || v->kind != HWING_ROOM || v->unit != u || v->roof != HR_FLAT) continue;
        if (fabsf(v->x0 - m->x1) < 0.01f || fabsf(v->x1 - m->x0) < 0.01f) return i;
    }
    return -1;
}

/* The arch (home.h COL5_*, HColArch; the lab's mock-up, pmodel_lab --vig colonial5): the insert spans the frame along the front
 * (x0..x1, centred on the door), COL5_OUT out (depth); the rest follows from the main and the wing. */
int home_col_arch(const HGraph *g, const HInsert *in, HColArch *a) {
    if (in->kind != HI_TOWER || in->design != 5 || in->unit < 0 || in->unit >= g->nunit) return 0;
    HVol own;
    const HVol *m = home_unit_vol(g, in->vol, in->unit, &own);
    memset(a, 0, sizeof(*a));
    const float D2R = 0.0174532925f, t = tanf(m->pitch * D2R);
    a->cx = 0.5f * (in->x0 + in->x1); a->fh = 0.5f * (in->x1 - in->x0); a->R = COL5_R_F * a->fh;
    a->z0 = in->z; a->zf = in->z - in->depth; a->ze = in->z - (m->overhang + COL5_GLASS_IN);
    a->crown = m->eaves + COL5_CROWN; a->S = a->crown - a->R;
    a->Ef = m->eaves - m->overhang * t + COL5_FOOT;   /* (over the roof at its eaves' edge, the mock-up's eaves) */
    a->ridge = m->top;
    /* its gable at COL5_PITCH, lowered so the cross roof behind its rakes (COL5_ROOF_T over them) closes under the main's
     * ridge, the coping over them just over it (the mock-up's) */
    float tg = tanf(COL5_PITCH * D2R);
    if (a->Ef + tg * a->fh + COL5_ROOF_T > a->ridge - COL5_UNDER_RIDGE) tg = (a->ridge - COL5_UNDER_RIDGE - COL5_ROOF_T - a->Ef) / a->fh;
    a->t = tg; a->pitch = tg > 0.0f ? atanf(tg) / D2R : 0.0f; a->A = a->Ef + tg * a->fh;
    a->floor = g->plinth + g->storeyH; a->yb = a->floor - COL5_BOX_DOWN; a->yt = a->floor + COL5_BOX_UP;
    a->dw = COL5_DOOR_W; a->dh = a->yb - g->plinth;
    a->bo = fmaxf(0.45f, (a->ze - a->zf) - COL5_BOX_SHORT);
    /* the cross roof's ridge where it meets the main's front slope (its foot COL5_ROOF_DOWN under it) */
    a->zr = m->z0 + (a->A + COL5_ROOF_T + COL5_ROOF_DOWN - m->eaves) / fmaxf(t, 0.1f);
    a->wing = home_col_arch_wing(g, in->unit);
    a->sd = 1.0f;
    if (a->wing >= 0) {
        const HVol *w = &g->vol[a->wing];
        a->sd = w->x0 >= m->x1 - 0.01f ? 1.0f : -1.0f;
        a->xw = a->sd > 0.0f ? m->x1 : m->x0; a->xo = a->xw + a->sd * (w->x1 - w->x0);
        a->wz0 = w->z0; a->wz1 = w->z1; a->gt = w->top;
        a->uz = w->z0 + COL5_INSET; a->ut = m->eaves + COL5_UP;
        a->dz0 = w->z0 + COL5_RAIL_D; a->dz1 = a->dz0 + COL5_BDOOR_W;
        a->sz0 = a->uz + 0.6f; a->sz1 = fminf(a->uz + 3.6f, a->wz1 - 0.4f);
        a->tz0 = a->wz0 + 1.6f; a->tz1 = fminf(a->wz0 + 2.8f, a->wz1 - 0.6f);
        /* (the low wall on the wing's side short of the main's end: the drive's) */
        a->ea = a->cx + a->sd * (a->fh + 0.05f);
        a->eL = fminf(COL5_EWALL_L, a->sd * (a->xw - a->ea) - 0.3f);
        if (a->eL < 1.2f) a->eL = 0.0f;
        a->ez0 = a->zf + 0.3f - COL5_EWALL_D;
        a->bw = fminf(2.0f, a->eL - 0.9f);
        if (a->bw < 0.8f) a->bw = 0.0f;
        a->bx0 = a->sd > 0.0f ? a->ea + 0.6f : a->ea - 0.6f - a->bw;
    }
    /* (the cross roof on the main's street slope, inside its hips: a hipped main's ridge along x, its hip lines at 45 degrees
     * in plan clear of the cross roof's reach back to zr; its ridge meeting the slope short of the main's (zr past that
     * under the roof, COL5_ROOF_DOWN under the slope: clear of the back slope while the meeting is short of the ridge's line)) */
    const float zv = m->z0 + (a->A + COL5_ROOF_T - m->eaves) / fmaxf(t, 0.1f);
    const int onSlope = m->roof == HR_HIP && m->ridgeX && a->zr - m->z0 <= fminf(a->cx - m->x0, m->x1 - a->cx) - 0.2f && zv < 0.5f * (m->z0 + m->z1) - 0.1f;
    return a->wing >= 0 && onSlope && a->pitch >= COL5_PITCH_MIN - 0.01f && a->S > a->yt + 0.3f && m->storeys >= 2 && a->uz < a->wz1 - 2.0f;
}

int home_col_arch_u(const HGraph *g, int u, HColArch *a) {
    for (int i = 0; i < g->nins; ++i)
        if (g->ins[i].unit == u && home_col_arch(g, &g->ins[i], a)) return 1;
    return 0;
}

/* HM10b3b3: the pylons and the service tower (home.h COL6_*, HColPylon; the lab's mock-up, pmodel_lab --vig colonial6): the
 * insert spans the tower along the front (its inner face to its outer, past the end wall), COL6_OUT out; the porch follows
 * from the main's front in fifths (its bays) from its far end, and the first floor. */
int home_col_pylon(const HGraph *g, const HInsert *in, HColPylon *p) {
    if (in->kind != HI_TOWER || in->design != 6 || in->unit < 0 || in->unit >= g->nunit) return 0;
    HVol own;
    const HVol *m = home_unit_vol(g, in->vol, in->unit, &own);
    memset(p, 0, sizeof(*p));
    const float W = m->x1 - m->x0, o = in->x0 + in->x1 > m->x0 + m->x1 ? 1.0f : -1.0f;
    p->sd = o; p->W = W; p->z0 = in->z;
    p->xe = o > 0.0f ? m->x1 : m->x0; p->xf = o > 0.0f ? m->x0 : m->x1;
    p->xi = o > 0.0f ? in->x0 : in->x1; p->xo = o > 0.0f ? in->x1 : in->x0;
#define CU(t) (p->xf + o * (t))   /* (along the front from the far end) */
    p->F = g->plinth + g->storeyH; p->eaves = m->eaves; p->ridge = m->top;
    /* the tower in three (the board, round 3): the front part its inner share, proud, its front's top over the eaves and its
     * top rising back at the roof's pitch to the ridge's height; the slim shaft the rest, set back there (in front of the
     * ridge), to its top over the ridge; the secondary tower behind it and past it over the garage, to the dormers' tops */
    p->xs = p->xi + o * COL6_FR_F * fabsf(p->xo - p->xi);
    p->tzf = in->z - in->depth;
    p->fy = m->eaves + COL6_FR_UP; p->tp = tanf(m->pitch * 0.0174532925f);
    const float zr = 0.5f * (m->z0 + m->z1);
    p->zs = p->tp > 0.05f ? p->tzf + (m->top - p->fy) / p->tp : in->z;
    p->zs = fmaxf(in->z + 0.5f, fminf(p->zs, zr - COL6_SH_D));
    p->tzb = p->zs + COL6_SH_D;
    p->top = m->top + COL6_OVER;
    p->qx1 = p->xo + o * COL6_ST_W; p->qz0 = p->zs + COL6_ST_IN; p->qz1 = fminf(p->qz0 + COL6_ST_D, m->z1 - 0.2f);
    p->qtop = fminf(m->eaves + p->tp * COL6_DM_IN + COL6_DM_TALL, m->top - 0.5f);   /* (under the ridge where the dormers have no room) */
    /* the pylons: the far one in from the far end, the door's on the bays' boundary three of five along (between the first
     * floor's windows); their heads under the first floor, their beams square ended past them and rising back to the wall */
    const float bw = W / 5.0f;
    p->px[0] = CU(COL6_PY_FAR); p->px[1] = CU(3.0f * bw);
    p->pz = in->z - COL6_PZ;
    p->ph = p->F - COL6_PY_DOWN;
    p->bz = p->pz - COL6_PY_Z1 - COL6_BM_PAST;
    p->fb0 = p->ph + COL6_BM_FAR; p->fb1 = p->F + COL6_BM_WALL + 0.5f * COL6_BM_FAR;
    p->db0 = p->ph + COL6_BM_DOOR; p->db1 = p->F + COL6_BM_WALL + 0.5f * COL6_BM_DOOR;
    /* the lean-to from the far beam's inner face to the tower's, the door's beam through it; the door in the middle of its
     * stretch beyond that beam */
    p->la = p->px[0] + o * 0.5f * COL6_BM_FAR; p->lb = p->xi;
    p->na = p->px[1] + o * 0.5f * COL6_BM_DOOR;
    p->gz = p->pz - COL6_LT_FRONT;
    p->lf = p->ph + 0.1f; p->lw = p->F + 0.15f;
    p->dx = 0.5f * (p->na + p->lb);
    /* the terrace from the far end to the tower, its low wall along the front between the pylons' feet and on to the tower; the
     * steps up onto its open end from the tower's end, in front of the tower */
    p->ta = p->xf; p->tb = p->xi; p->tz = in->z - COL6_TER;
    p->wa = p->px[0] + o * (COL6_PY_X0 + 0.01f); p->wb = p->px[1] - o * (COL6_PY_X0 + 0.01f);
    p->wc = p->px[1] + o * (COL6_PY_X0 + 0.01f); p->wd = p->xi;
    home_col6_steps(m, o, g->plinth, &p->sh, &p->sf, &p->sz0, &p->sz1, &p->nr);
    p->gx0 = fminf(CU(COL6_PY_FAR - COL6_PY_X0), p->xo); p->gx1 = fmaxf(CU(COL6_PY_FAR - COL6_PY_X0), p->xo);
    p->gz0 = fminf(fminf(p->bz, p->gz), p->pz - COL6_PY_Z0) - 0.1f;
#undef CU
    const HUnit *un = &g->unit[in->unit];
    const int door = un->door >= 0 && fabsf(g->door[un->door].x - p->dx) < 0.02f;
    return door && m->storeys >= 2 && m->roof == HR_GABLE && m->ridgeX && !m->hipEnd && W >= COL6_MAIN_MIN - 0.01f &&
           o * (p->lb - p->na) > 1.5f && p->bz - 0.1f >= home_yard(g->region)->proj && o * (p->xo - p->sf) > 0.0f &&
           p->qz1 > p->qz0 + 1.0f;
}

void home_col6_steps(const HVol *m, float sd, float plinth, float *head, float *foot, float *z0, float *z1, int *nr) {
    const float o = sd > 0.0f ? 1.0f : -1.0f, xe = o > 0.0f ? m->x1 : m->x0, W = m->x1 - m->x0;
    const int n = (int)fmaxf(1.0f, floorf(plinth / 0.17f + 0.5f));
    *head = xe - o * COL6_TW_F * W;
    *foot = *head + o * COL6_TREAD * (float)(n - 1);
    *z0 = m->z0 - COL6_PZ + 0.05f;   /* (the low wall's back) */
    *z1 = m->z0 - COL6_OUT;          /* (the tower's front) */
    *nr = n;
}

void home_ins_ground(const HGraph *g, const HInsert *in, float *x0, float *x1, float *z0, float *z1) {
    home_ins_rect(in, in->x0, in->x1, 0.0f, fmaxf(in->depth, in->w) + 0.3f, x0, x1, z0, z1);
    HColPylon P;
    if (home_col_pylon(g, in, &P)) {
        *x0 = fminf(*x0, P.gx0 - 0.3f); *x1 = fmaxf(*x1, P.gx1 + 0.3f); *z0 = fminf(*z0, P.gz0 - 0.3f); *z1 = fmaxf(*z1, P.z0);
    }
}
int home_col_pylon_u(const HGraph *g, int u, HColPylon *p) {
    for (int i = 0; i < g->nins; ++i)
        if (g->ins[i].unit == u && home_col_pylon(g, &g->ins[i], p)) return 1;
    return 0;
}

/* HM10b4a1: the craftsman's design 2 (home.h CR2_*): its block's end of the unit's main, from its two parts (building_residential.c
 * cr2_block); the box's and the deck's measures off the main, the block and the veranda */
static int cr2_parts(const HGraph *g, int u, int mi, int *fi, int *bi, int *pi) {
    *fi = *bi = *pi = -1;
    if (g->style != HS_CRAFTSMAN || u < 0 || u >= g->nunit || mi < 0 || mi >= g->nvol) return 0;
    for (int i = 0; i < g->nvol; ++i) {
        const HVol *v = &g->vol[i];
        if (v->unit != u || v->parent != mi) continue;
        if (v->role == HV_WING && v->kind == HWING_CRFRONT) *fi = i;
        else if (v->role == HV_WING && v->kind == HWING_CRBLOCK) *bi = i;
        else if (v->role == HV_PORCH && v->kind == HP_VERANDA) *pi = i;
    }
    return *fi >= 0 && *bi >= 0;
}
int home_cr2_side(const HGraph *g, int u) {
    const int mi = home_main(g);
    int fi, bi, pi;
    if (!cr2_parts(g, u, mi, &fi, &bi, &pi)) return 0;
    return g->vol[fi].x0 >= g->vol[mi].x1 - 0.01f ? +1 : -1;
}
static int cr_add(const HGraph *g, int u, int mi, HCrAdd *a) {
    int fi, bi, pi;
    if (!cr2_parts(g, u, mi, &fi, &bi, &pi) || pi < 0) return 0;
    const HVol *m = &g->vol[mi], *f = &g->vol[fi];
    memset(a, 0, sizeof(*a));
    const float o = f->x0 >= m->x1 - 0.01f ? 1.0f : -1.0f;
    a->o = o;
    a->xg = o > 0.0f ? m->x1 : m->x0; a->xf = o > 0.0f ? m->x0 : m->x1; a->xe = o > 0.0f ? f->x1 : f->x0;
    a->W = fabsf(a->xe - a->xf);
    a->xi = a->xe - o * CR2_BOX_F * a->W;
    a->z0 = m->z0; a->zf = m->z0 - CR2_OUT; a->zb = f->z1;
    a->E = m->eaves; a->apex = m->top;
    a->bs = f->eaves; a->sill = a->bs + CR2_BAND; a->head = a->sill + CR2_WIN_H; a->top = a->head + CR2_HEAD; a->slab = a->top + CR2_SLAB;
    /* (the louvre panel CR2_LOUVRE across from the inner wall, a third of the box at most on a narrow one; the mullion beside it) */
    const float bw = CR2_BOX_F * a->W, lw = fminf(CR2_LOUVRE, 0.33f * bw);
    a->xl = a->xi + o * (CR2_FRAME + lw); a->xm = a->xl + o * CR2_MULLION;
    a->zr = a->zf + CR2_RETURN;
    a->dxo = a->xf + o * CR2_DECK_IN; a->dzf = m->z0 + CR2_DECK_Z0; a->dzb = m->z0 + CR2_DECK_Z1; a->dk = m->top + CR2_DECK_UP;
    a->front = fi; a->block = bi; a->porch = pi;
    return 1;
}
int home_cr_add(const HGraph *g, const HInsert *in, HCrAdd *a) {
    if (g->style != HS_CRAFTSMAN || in->kind != HI_BOX || in->design != 2) return 0;
    return cr_add(g, in->unit, in->vol, a);
}
int home_cr_add_u(const HGraph *g, int u, HCrAdd *a) {
    for (int i = 0; i < g->nins; ++i)
        if (g->ins[i].unit == u && home_cr_add(g, &g->ins[i], a)) return 1;
    return 0;
}

/* HM10b4a2: the craftsman's design 6 (home.h CR6_*): the house built for it (building_residential.c: its main two storeys, flat
 * and open under its eave slab; the veranda; the annexe, a two-storey front-gabled garage wing); the box's, the deck's, the stair
 * head's, the vessel's and the annexe's measures off them */
static int cr6_parts(const HGraph *g, int u, int *mi, int *pi, int *ai) {
    *mi = *pi = *ai = -1;
    if (g->style != HS_CRAFTSMAN || g->arch != HOME_DETACHED || u < 0 || u >= g->nunit || g->unit[u].design != 6) return 0;
    const int m = home_main(g);
    if (m < 0) return 0;
    const HVol *v = &g->vol[m];
    if (v->unit != u || v->roof != HR_FLAT || v->parapet != 0 || v->storeys != 2) return 0;
    *mi = m;
    for (int i = 0; i < g->nvol; ++i) {
        const HVol *w = &g->vol[i];
        if (w->unit != u || w->parent != m) continue;
        if (w->role == HV_PORCH && w->kind == HP_VERANDA) *pi = i;
        else if (home_car_wing(w) && w->storeys == 2 && w->roof == HR_GABLE) *ai = i;
    }
    return *pi >= 0 && *ai >= 0;
}
int home_cr6_side(const HGraph *g, int u) {
    int mi, pi, ai;
    if (!cr6_parts(g, u, &mi, &pi, &ai)) return 0;
    return g->vol[ai].x0 + g->vol[ai].x1 > g->vol[mi].x0 + g->vol[mi].x1 ? +1 : -1;
}
int home_cr6_annexe(const HGraph *g, int u) {
    int mi, pi, ai;
    return cr6_parts(g, u, &mi, &pi, &ai) ? ai : -1;
}
int home_cr6_part(const HGraph *g, int i) {
    if (i < 0 || i >= g->nvol) return 0;
    const int u = g->vol[i].unit;
    int mi, pi, ai;
    if (u < 0 || u >= g->nunit || !cr6_parts(g, u, &mi, &pi, &ai)) return 0;
    return i == mi || i == ai;
}
int home_cr6_u(const HGraph *g, int u, HCr6 *a) {
    int mi, pi, ai;
    if (!cr6_parts(g, u, &mi, &pi, &ai)) return 0;
    const HVol *m = &g->vol[mi], *p = &g->vol[pi], *w = &g->vol[ai];
    memset(a, 0, sizeof(*a));
    const float o = w->x0 + w->x1 > m->x0 + m->x1 ? 1.0f : -1.0f;
    a->o = o;
    a->W = m->x1 - m->x0;
    a->xf = o > 0.0f ? m->x0 : m->x1; a->xe = o > 0.0f ? m->x1 : m->x0;
    a->xi = a->xe - o * CR6_BOX_F * a->W; a->xo = a->xe + o * CR6_BOX_PROUD;
    a->z0 = m->z0; a->pz = p->z0; a->zf = p->z0 + CR6_BOX_IN; a->zb = m->z0 + CR6_BACK;
    a->P = g->plinth; a->F = g->plinth + g->storeyH; a->E = m->eaves; a->rt = m->top;
    a->pe = p->eaves;
    a->bs = fmaxf(a->pe + CR6_SOFFIT, a->F - 0.35f); a->sill = a->F + CR6_SILL; a->head = a->E + CR6_HEAD_UP;
    a->top = a->head + CR6_HEAD; a->slab = a->top + CR6_SLAB;
    a->xw = a->xi + o * CR6_FRAME_IN; a->zr = a->zf + CR6_RETURN;
    a->dk = a->rt + CR6_DECK_T;
    a->dxo = a->xf + o * CR6_DECK_IN; a->dxi = a->xi - o * CR6_DECK_GAP; a->dzf = m->z0 + CR6_DECK_Z0; a->dzb = m->z0 + CR6_DECK_Z1;
    a->kxi = a->xe - o * CR6_HEAD_W; a->kz0 = m->z0 + CR6_HEAD_Z0; a->kz1 = m->z0 + CR6_HEAD_Z1; a->ktop = a->dk + CR6_HEAD_H;
    a->vx = a->xe + o * CR6_VES_X; a->vz = m->z0 + CR6_VES_Z; a->vy0 = a->F + CR6_VES_Y0; a->vy1 = a->slab + CR6_VES_UP;
    a->axi = o > 0.0f ? w->x0 : w->x1; a->axo = o > 0.0f ? w->x1 : w->x0; a->az0 = w->z0; a->az1 = w->z1;
    a->af = a->F - CR6_ANX_DROP; a->ae = w->eaves;
    a->main = mi; a->porch = pi; a->annexe = ai;
    return 1;
}
int home_cr6(const HGraph *g, const HInsert *in, HCr6 *a) {
    if (g->style != HS_CRAFTSMAN || in->kind != HI_BOX || in->design != 6) return 0;
    return home_cr6_u(g, in->unit, a);
}
/* ...its precast (H_CONCRETE: pale cream, buff, warm and cool greys) and its brick (red, dark red-brown, brown) */
uint8_t home_cr6_precast(const HGraph *g, int u) {
    static const uint8_t CONC[4] = { 0, 3, 1, 2 };
    return (uint8_t)(CONC[hash_combine(g->unit[u].seed, 0x1C6B0u) & 3u] | HWC_PRECAST);
}
uint8_t home_cr6_brick(const HGraph *g, int u) {
    static const uint8_t BR[4] = { 0, 1, 1, 4 };
    return BR[hash_combine(g->unit[u].seed, 0x1C6B1u) & 3u];
}

/* HM10b4b: the craftsman's design 3 (home.h CR3_*): the house built for it (building_residential.c: its front-gabled main, the
 * veranda from the far end short of the block's end); the block's, the loggia's, the section's and the raked wall's measures */
static int cr3_parts(const HGraph *g, int u, int *mi, int *pi) {
    *mi = *pi = -1;
    if (g->style != HS_CRAFTSMAN || g->arch != HOME_DETACHED || u < 0 || u >= g->nunit || g->unit[u].design != 3) return 0;
    const int m = home_main(g);
    if (m < 0) return 0;
    const HVol *v = &g->vol[m];
    if (v->unit != u || v->roof != HR_GABLE || v->ridgeX || v->storeys != 1) return 0;
    for (int i = 0; i < g->nvol; ++i) {
        const HVol *w = &g->vol[i];
        if (w->unit == u && w->parent == m && w->role == HV_PORCH && w->kind == HP_VERANDA) *pi = i;
    }
    if (*pi < 0) return 0;
    const HVol *p = &g->vol[*pi];
    /* (the veranda from one end, short of the other by the block's end) */
    const float gw = fminf(p->x0 - v->x0, v->x1 - p->x1);
    if (gw > 0.05f || fmaxf(p->x0 - v->x0, v->x1 - p->x1) < 1.0f) return 0;
    *mi = m;
    return 1;
}
int home_cr3_side(const HGraph *g, int u) {
    int mi, pi;
    if (!cr3_parts(g, u, &mi, &pi)) return 0;
    return g->vol[pi].x0 - g->vol[mi].x0 < g->vol[mi].x1 - g->vol[pi].x1 ? +1 : -1;
}
int home_cr3_u(const HGraph *g, int u, HCr3 *a) {
    int mi, pi;
    if (!cr3_parts(g, u, &mi, &pi)) return 0;
    const HVol *m = &g->vol[mi], *p = &g->vol[pi];
    memset(a, 0, sizeof(*a));
    const float o = p->x0 - m->x0 < m->x1 - p->x1 ? 1.0f : -1.0f;
    a->o = o;
    a->W = m->x1 - m->x0;
    a->xf = o > 0.0f ? m->x0 : m->x1; a->xe = o > 0.0f ? m->x1 : m->x0;
    a->xb = a->xe - o * home_cr3_block_w(a->W);
    a->z0 = m->z0; a->zb = m->z0 + CR3_BACK; a->zl = m->z0 + CR3_LOGGIA;
    a->P = g->plinth; a->F = g->plinth + g->storeyH; a->E = m->eaves;
    a->apex = m->eaves + 0.5f * a->W * tanf(m->pitch * 0.0174532925f);
    a->top = a->apex - CR3_UNDER; a->slab = a->top + CR3_SLAB;
    a->pz = p->z0;
    a->sy0 = a->P + CR3_SEC_Y0; a->sy1 = a->sy0 + CR3_SEC_H;
    a->rl0 = a->xe - o * CR3_RAKE_IN0; a->rr0 = a->xe + o * CR3_RAKE_OUT; a->rl1 = a->xe - o * CR3_RAKE_IN1; a->rr1 = a->xe;
    a->main = mi; a->porch = pi;
    return 1;
}
int home_cr3(const HGraph *g, const HInsert *in, HCr3 *a) {
    if (g->style != HS_CRAFTSMAN || in->kind != HI_BOX || in->design != 3) return 0;
    return home_cr3_u(g, in->unit, a);
}
uint8_t home_cr3_precast(const HGraph *g, int u) {
    static const uint8_t CONC[4] = { 0, 3, 1, 2 };
    return (uint8_t)(CONC[hash_combine(g->unit[u].seed, 0x1C3C0u) & 3u] | HWC_PRECAST);
}

/* HM10b4b: the craftsman's design 4 (home.h CR4_*): the house built for it (building_residential.c: its front-gabled main, the
 * veranda from the far end to CR4_PAST past the other); the room's, the dormer's, the band's, the beam's and the stack's measures */
static int cr4_parts(const HGraph *g, int u, int *mi, int *pi) {
    *mi = *pi = -1;
    if (g->style != HS_CRAFTSMAN || g->arch != HOME_DETACHED || u < 0 || u >= g->nunit || g->unit[u].design != 4) return 0;
    const int m = home_main(g);
    if (m < 0) return 0;
    const HVol *v = &g->vol[m];
    if (v->unit != u || v->roof != HR_GABLE || v->ridgeX || v->storeys != 1) return 0;
    for (int i = 0; i < g->nvol; ++i) {
        const HVol *w = &g->vol[i];
        if (w->unit == u && w->parent == m && w->role == HV_PORCH && w->kind == HP_VERANDA) *pi = i;
    }
    if (*pi < 0) return 0;
    const HVol *p = &g->vol[*pi];
    /* (the veranda flush with one end, past the other) */
    const int ok = (fabsf(p->x0 - v->x0) < 0.05f && p->x1 > v->x1 + 0.5f) || (fabsf(p->x1 - v->x1) < 0.05f && p->x0 < v->x0 - 0.5f);
    if (!ok) return 0;
    *mi = m;
    return 1;
}
int home_cr4_side(const HGraph *g, int u) {
    int mi, pi;
    if (!cr4_parts(g, u, &mi, &pi)) return 0;
    return g->vol[pi].x1 > g->vol[mi].x1 + 0.5f ? +1 : -1;
}
int home_cr4_u(const HGraph *g, int u, HCr4 *a) {
    int mi, pi;
    if (!cr4_parts(g, u, &mi, &pi)) return 0;
    const HVol *m = &g->vol[mi], *p = &g->vol[pi];
    memset(a, 0, sizeof(*a));
    const float o = p->x1 > m->x1 + 0.5f ? 1.0f : -1.0f;
    a->o = o;
    a->W = m->x1 - m->x0;
    a->tp = tanf(m->pitch * 0.0174532925f);
    a->xf = o > 0.0f ? m->x0 : m->x1; a->xe = o > 0.0f ? m->x1 : m->x0; a->cx = 0.5f * (m->x0 + m->x1);
    a->z0 = m->z0; a->z1 = m->z1;
    a->P = g->plinth; a->E = m->eaves;
    a->apex = a->E + 0.5f * a->W * a->tp;
    a->rx0 = a->cx - 0.5f * CR4_ROOM_F * a->W; a->rx1 = a->cx + 0.5f * CR4_ROOM_F * a->W;
    a->rz0 = a->z0 + CR4_ROOM_Z0; a->rz1 = a->z0 + CR4_ROOM_Z1;
    a->fl = a->E + 0.5f * (1.0f - CR4_ROOM_F) * a->W * a->tp;
    a->rtop = a->fl + CR4_ROOM_UP; a->ue = a->rtop - CR4_ROOM_SLAB;
    a->wy0 = a->fl + CR4_SILL_UP; a->wy1 = a->ue - CR4_HEAD_DN;
    a->dz0 = a->z0 + CR4_DORM_Z0; a->dz1 = a->z0 + CR4_DORM_Z1; a->dE = a->E + CR4_DORM_E; a->dR = a->rtop - 0.14f;
    a->ga = a->E + CR4_BAND0; a->gb = a->E + CR4_BAND1;
    a->pz = p->z0; a->zc = p->z0 + 0.32f;   /* (craft_porch's piers' line) */
    a->by1 = a->E + CR4_BEAM_UP; a->by0 = a->by1 - CR4_BEAM_H;
    a->kx0 = fminf(a->xf + o * CR4_STACK_X0 * a->W, a->xf + o * CR4_STACK_X1 * a->W);
    a->kx1 = fmaxf(a->xf + o * CR4_STACK_X0 * a->W, a->xf + o * CR4_STACK_X1 * a->W);
    a->kz0 = a->z0 + CR4_STACK_Z0; a->kz1 = a->z0 + CR4_STACK_Z1; a->kt = a->ue + CR4_STACK_UP;
    a->lx = a->xf + o * CR4_LOUVRE_X * a->W;
    a->main = mi; a->porch = pi;
    return 1;
}
int home_cr4(const HGraph *g, const HInsert *in, HCr4 *a) {
    if (g->style != HS_CRAFTSMAN || in->kind != HI_BOX || in->design != 4) return 0;
    return home_cr4_u(g, in->unit, a);
}
uint8_t home_cr4_precast(const HGraph *g, int u) {
    static const uint8_t CONC[4] = { 0, 3, 1, 2 };
    return (uint8_t)(CONC[hash_combine(g->unit[u].seed, 0x1C4C0u) & 3u] | HWC_PRECAST);
}
/* HM10b4b: the craftsman's design 5 (home.h CR5_*): the house built for it (a one-storey hipped main, its veranda from one end to
 * short of the other by the bay's span) */
static int cr5_parts(const HGraph *g, int u, int *mi, int *pi) {
    *mi = *pi = -1;
    if (g->style != HS_CRAFTSMAN || g->arch != HOME_DETACHED || u < 0 || u >= g->nunit || g->unit[u].design != 5) return 0;
    const int m = home_main(g);
    if (m < 0) return 0;
    const HVol *v = &g->vol[m];
    if (v->unit != u || v->roof != HR_HIP || v->storeys != 1) return 0;
    for (int i = 0; i < g->nvol; ++i) {
        const HVol *w = &g->vol[i];
        if (w->unit == u && w->parent == m && w->role == HV_PORCH && w->kind == HP_VERANDA) *pi = i;
    }
    if (*pi < 0) return 0;
    const HVol *p = &g->vol[*pi];
    const int ok = (fabsf(p->x0 - v->x0) < 0.05f && p->x1 < v->x1 - 1.0f) || (fabsf(p->x1 - v->x1) < 0.05f && p->x0 > v->x0 + 1.0f);
    if (!ok) return 0;
    *mi = m;
    return 1;
}
int home_cr5_side(const HGraph *g, int u) {
    int mi, pi;
    if (!cr5_parts(g, u, &mi, &pi)) return 0;
    return fabsf(g->vol[pi].x0 - g->vol[mi].x0) < 0.05f ? +1 : -1;
}
void home_cr5_at(const HCr5 *a, double ang, double r, double *x, double *z) {
    *x = a->bcx + a->o * r * cos(ang);
    *z = a->bcz - r * sin(ang);
}
int home_cr5_u(const HGraph *g, int u, HCr5 *a) {
    int mi, pi;
    if (!cr5_parts(g, u, &mi, &pi)) return 0;
    const HVol *m = &g->vol[mi], *p = &g->vol[pi];
    memset(a, 0, sizeof(*a));
    const float o = fabsf(p->x0 - m->x0) < 0.05f ? 1.0f : -1.0f;
    a->o = o;
    a->W = m->x1 - m->x0;
    a->tp = tanf(m->pitch * 0.0174532925f);
    a->xf = o > 0.0f ? m->x0 : m->x1; a->xe = o > 0.0f ? m->x1 : m->x0; a->cx = 0.5f * (m->x0 + m->x1);
    a->z0 = m->z0; a->z1 = m->z1;
    a->P = g->plinth; a->E = m->eaves;
    /* (the covering's slab 0.2 m deep plumb, as the shell's SLAB_T: its fascia that much over the soffit) */
    a->ey = a->P + CR5_SOFFIT; a->rt = a->ey + 0.2f;
    a->rz = a->z0 - CR5_VER - CR5_ROOF_PAST;
    a->ridge = a->rt + a->tp * fminf(0.5f * a->W + CR5_OV, 0.5f * (a->z1 + CR5_OV - a->rz));
    const float br = CR5_BAY_R, out = CR5_BAY_OUT, sd = sqrtf(br * br - (br - out) * (br - out));
    a->Rc = CR5_OV + br - out;
    a->bcx = a->xe - o * (br - out); a->bcz = a->rz + a->Rc;
    const float dz = fminf(br - 0.05f, fmaxf(0.0f, a->z0 - a->bcz));
    a->ae = -asinf(sd / br); a->aw = 3.14159265f + asinf(dz / br);
    a->xw = a->bcx - o * sqrtf(br * br - dz * dz); a->ze = a->bcz + sd;
    a->sill = a->P + CR5_SILL; a->head = a->ey - CR5_HEAD;
    a->pz = p->z0; a->zc = p->z0 + 0.32f;   /* (craft_porch's piers' line) */
    a->dx = a->xf + o * CR5_DOOR * a->W;
    a->dx0 = fminf(a->xf + o * CR5_DORM_X0 * a->W, a->xf + o * CR5_DORM_X1 * a->W);
    a->dx1 = fmaxf(a->xf + o * CR5_DORM_X0 * a->W, a->xf + o * CR5_DORM_X1 * a->W);
    a->fz = a->z0 - CR5_DORM_OUT; a->fy = a->rt + (a->fz - a->rz) * a->tp; a->de = a->fy + CR5_DORM_UP;
    a->bz = a->rz + (a->de - a->rt) / a->tp;
    const float k0 = a->xf + o * CR5_PLANT_X0 * a->W, k1 = a->xf + o * CR5_PLANT_X1 * a->W;
    a->kx0 = fminf(k0, k1); a->kx1 = fmaxf(k0, k1);
    a->kz0 = a->z0 + CR5_PLANT_Z0; a->kz1 = a->z0 + CR5_PLANT_Z1;
    a->ky1 = a->ridge - CR5_PLANT_DN; a->ky0 = a->rt + (o * (a->xe - k1) + CR5_OV) * a->tp - 0.1f;
    a->main = mi; a->porch = pi;
    return 1;
}
int home_cr5(const HGraph *g, const HInsert *in, HCr5 *a) {
    if (g->style != HS_CRAFTSMAN || in->kind != HI_BOX || in->design != 5) return 0;
    return home_cr5_u(g, in->unit, a);
}

int home_insert_members(const HGraph *g, const HInsert *in, HMember *out, int max) {
    if (!home_insert_membered(in) || in->vol < 0 || in->unit < 0 || in->unit >= g->nunit) return 0;
    MB b = { out, 0, max, g, in };
    if (in->kind == HI_STAIRS) { stair_members(&b, g, in); return b.n; }
    float y0, y1;
    home_insert_span(g, in, &y0, &y1);
    float win[64][4];
    const int nw = home_front_windows(g, in->vol, in->unit, win, 64);
    switch (in->kind) {
    case HI_FRAME:  frame_members(&b, g, in, y0, y1, win, nw); break;
    case HI_FINS:   fin_members(&b, g, in, y0, y1, win, nw); break;
    case HI_HEX:    hex_members(&b, g, in, y0); break;
    case HI_SCREEN: strip_members(&b, g, in, y0, y1, win, nw); break;
    default: break;
    }
    return b.n;
}

/* A member's bounds: x, y and out from the wall. */
static void member_bounds(const HMember *m, float *x0, float *x1, float *y0, float *y1, float *d0, float *d1) {
    float a = 1e9f, bb = -1e9f, c = 1e9f, d = -1e9f;
    for (int i = 0; i < m->n; ++i) { a = fminf(a, m->p[i][0]); bb = fmaxf(bb, m->p[i][0]); c = fminf(c, m->p[i][1]); d = fmaxf(d, m->p[i][1]); }
    *x0 = a; *x1 = bb;
    if (m->axis == HMB_ELEV) { *y0 = c; *y1 = d; *d0 = m->a0; *d1 = m->a1; }
    else { *y0 = m->a0; *y1 = m->a1; *d0 = c; *d1 = d; }
}

/* Whether a member's outline (in its own plane) meets the rectangle u0..u1, v0..v1 of that plane, by separating axes. */
static int poly_meets_rect(const HMember *m, float u0, float u1, float v0, float v1) {
    float a = 1e9f, b = -1e9f, c = 1e9f, d = -1e9f;
    for (int i = 0; i < m->n; ++i) { a = fminf(a, m->p[i][0]); b = fmaxf(b, m->p[i][0]); c = fminf(c, m->p[i][1]); d = fmaxf(d, m->p[i][1]); }
    if (b <= u0 + HEPS || a >= u1 - HEPS || d <= v0 + HEPS || c >= v1 - HEPS) return 0;
    for (int i = 0; i < m->n; ++i) {
        const int j = (i + 1) % m->n;
        const float nx = m->p[j][1] - m->p[i][1], ny = m->p[i][0] - m->p[j][0];   /* outward (anticlockwise) */
        const float lim = nx * m->p[i][0] + ny * m->p[i][1];
        const float lo = fminf(nx * u0, nx * u1) + fminf(ny * v0, ny * v1);
        if (lo >= lim - HEPS * sqrtf(nx * nx + ny * ny)) return 0;
    }
    return 1;
}

/* Whether a member meets the box x0..x1, y0..y1, out d0..d1 from the wall. */
static int member_meets(const HMember *m, float x0, float x1, float y0, float y1, float d0, float d1) {
    if (m->axis == HMB_ELEV) return m->a1 > d0 + HEPS && m->a0 < d1 - HEPS && poly_meets_rect(m, x0, x1, y0, y1);
    return m->a1 > y0 + HEPS && m->a0 < y1 - HEPS && poly_meets_rect(m, x0, x1, d0, d1);
}

/* HM5c2c1: the stretch along x of a member's part under height H (what a path, a car or a door's head meets under a flight
 * rising over it); 0 if none of it is that low. */
static int member_low(const HMember *m, float H, float *x0, float *x1) {
    float a = 1e9f, b = -1e9f;
    if (m->axis == HMB_PLAN) {
        if (m->a0 >= H) return 0;
        for (int i = 0; i < m->n; ++i) { a = fminf(a, m->p[i][0]); b = fmaxf(b, m->p[i][0]); }
    } else
        for (int i = 0; i < m->n; ++i) {
            const int j = (i + 1) % m->n;
            const float *p = m->p[i], *q = m->p[j];
            if (p[1] < H) { a = fminf(a, p[0]); b = fmaxf(b, p[0]); }
            if ((p[1] < H) != (q[1] < H)) {
                const float x = p[0] + (q[0] - p[0]) * (H - p[1]) / (q[1] - p[1]);
                a = fminf(a, x); b = fmaxf(b, x);
            }
        }
    if (b < a) return 0;
    *x0 = a; *x1 = b;
    return 1;
}

/* ---------------------------------------------------------------------------
 * The rules
 * ------------------------------------------------------------------------- */

static int unit_slice(const HGraph *g, int mi, int u, float *a, float *b) {
    float s0, bw;
    const int nb = home_front_bays(g, mi, u, &s0, &bw);
    if (nb <= 0) return 0;
    *a = s0; *b = s0 + bw * (float)nb;
    return nb;
}

/* the nearest the street a hung one's front comes (z) */
static float reach_min(const HGraph *g) { return home_style_street(g->style) ? -INS_STREET : 0.3f; }


/* The door's shelter: a porch over it, the balcony over it, or a hung insertion (the unit's door rule, home_validate's) */
/* HM5c2c1: whether a grounded stair's landing on its first floor stands over the door (its soffit the door's shelter) */
static int stair_over_door(const HInsert *in, const HDoor *d) {
    if (in->kind != HI_STAIRS || in->wall != HIW_FRONT || in->s0 != 0 || in->depth < 0.6f - HEPS || fabsf(d->z - in->z) > HEPS) return 0;
    const float Lh = 0.5f * (in->r > STAIR_LAND ? in->r : STAIR_LAND);
    return d->x - 0.5f * d->width >= in->door - Lh + 0.05f - HEPS && d->x + 0.5f * d->width <= in->door + Lh - 0.05f + HEPS;
}

int home_door_insert(const HGraph *g, int u) {
    if (u < 0 || u >= g->nunit || g->unit[u].door < 0) return -1;
    const HDoor *d = &g->door[g->unit[u].door];
    for (int i = 0; i < g->nins; ++i) {
        const HInsert *in = &g->ins[i];
        if (in->unit == u && stair_over_door(in, d)) return i;
        /* (HM10b3b2: COL5's frame round it, the door at the back of its reveal) */
        if (in->unit == u && in->kind == HI_TOWER && in->design == 5 && d->x > in->x0 && d->x < in->x1) return i;
        /* (HM10b3b3: COL6's lean-to over it, between the door's beam and the tower) */
        if (in->unit == u && in->kind == HI_TOWER && in->design == 6) {
            HColPylon P;
            if (home_col_pylon(g, in, &P) && fabsf(d->x - P.dx) < 0.05f) return i;
        }
        if (home_insert_membered(in) || home_insert_roof(in->kind) || in->unit != u || in->s0 != 1 || in->depth < 0.6f - HEPS || fabsf(d->z - in->z) > HEPS) continue;
        if (d->x - 0.5f * d->width >= in->x0 + 0.05f - HEPS && d->x + 0.5f * d->width <= in->x1 - 0.05f + HEPS) return i;
    }
    return -1;
}
static int door_sheltered(const HGraph *g, int u) {
    if (u < 0 || u >= g->nunit || g->unit[u].door < 0) return 1;
    const HDoor *d = &g->door[g->unit[u].door];
    const float d0 = d->x - 0.5f * d->width, d1 = d->x + 0.5f * d->width;
    for (int i = 0; i < g->nvol; ++i) {
        const HVol *p = &g->vol[i];
        if (p->role == HV_PORCH && p->unit == u && p->x0 <= d0 + HEPS && p->x1 >= d1 - HEPS && fabsf(p->z1 - d->z) < HEPS) return 1;
    }
    return home_door_balcony(g, u) >= 0 || home_door_insert(g, u) >= 0;
}

/* HM5c2c1: a box along an insertion's wall (a0..a1 along it, d0..d1 out of it) in the row's frame (x, z) */
static void ins_box(const HInsert *in, float a0, float a1, float d0, float d1, float *x0, float *x1, float *z0, float *z1) {
    home_ins_rect(in, a0, a1, d0, d1, x0, x1, z0, z1);
}

/* An insertion's boxes in the row's frame (x0, x1, y0, y1, z0, z1): a box's or a rounded bay's whole volume, a member kind's
 * members'. (HM5n3b2: along its wall, a side dormer's along a side; a solid tower's head over the roof its own box.) */
static int ins_boxes(const HGraph *g, const HInsert *in, float (*bx)[6], int max) {
    if (!home_insert_membered(in)) {
        float y0, y1;
        home_insert_span(g, in, &y0, &y1);
        bx[0][2] = y0; bx[0][3] = y1;
        ins_box(in, in->x0, in->x1, 0.0f, in->depth, &bx[0][0], &bx[0][1], &bx[0][4], &bx[0][5]);
        int n = 1;
        float hx0, hx1, hy0, hy1, hz0, hz1;
        if (n < max && home_tower_head(g, in, &hx0, &hx1, &hy0, &hy1, &hz0, &hz1)) {
            const float q[6] = { hx0, hx1, hy0, hy1, hz0, hz1 };
            memcpy(bx[n++], q, sizeof(q));
        }
        return n;
    }
    HMember M[HG_MAX_MEMBERS];
    const int n = home_insert_members(g, in, M, HG_MAX_MEMBERS);
    int k = 0;
    for (int i = 0; i < n && k < max; ++i, ++k) {
        float a0, a1, d0, d1;
        member_bounds(&M[i], &a0, &a1, &bx[k][2], &bx[k][3], &d0, &d1);
        ins_box(in, a0, a1, d0, d1, &bx[k][0], &bx[k][1], &bx[k][4], &bx[k][5]);
    }
    return k;
}

/* A unit's insertions apart (0.3 m between them), and its door still sheltered. */
static const char *apart_fault(const HGraph *g, const HInsert *in, int n) {
    const int u = in->unit;
    for (int i = 0; i < n; ++i) {
        const HInsert *o = &g->ins[i];
        if (o == in || o->unit != u) continue;
        /* (HM5n3b2: by their boxes where either stands on another wall or on the roof: a side dormer's x0..x1 runs along z) */
        if (!home_insert_membered(in) && !home_insert_membered(o) && in->wall == o->wall && !home_insert_roof(in->kind) && !home_insert_roof(o->kind)) {
            if (overlap(o->x0, o->x1, in->x0, in->x1, 0.3f) && o->s0 <= in->s1 + 1 && in->s0 <= o->s1 + 1) return "apart";
            continue;
        }
        float A[HG_MAX_MEMBERS][6], B[HG_MAX_MEMBERS][6];
        const int na = ins_boxes(g, in, A, HG_MAX_MEMBERS), nb = ins_boxes(g, o, B, HG_MAX_MEMBERS);
        for (int p = 0; p < na; ++p)
            for (int q = 0; q < nb; ++q)
                if (overlap(A[p][0], A[p][1], B[q][0], B[q][1], 0.05f) && overlap(A[p][2], A[p][3], B[q][2], B[q][3], 0.05f) &&
                    overlap(A[p][4], A[p][5], B[q][4], B[q][5], 0.0f)) return "apart";
    }
    if (!door_sheltered(g, u)) return "door shelter";
    return NULL;
}

/* HM5n3b1: the way up to a North American door (na5): its steps' width (a craftsman veranda's broad ones), out past the
 * porch in front of it by their run and a landing; 0 if no door on the front */
static int door_approach(const HGraph *g, const HVol *m, int u, float *x0, float *x1, float *out) {
    const HUnit *un = &g->unit[u];
    if (un->door < 0) return 0;
    const HDoor *d = &g->door[un->door];
    float half = g->style == HS_CRAFTSMAN ? 1.3f : 0.5f * d->width + 0.35f, deep = 0.0f;
    for (int i = 0; i < g->nvol; ++i) {
        const HVol *p = &g->vol[i];
        if (p->role != HV_PORCH || p->unit != u || home_porch_recessed(p->kind) || p->x0 > d->x || p->x1 < d->x || p->z0 > m->z0 - 0.01f) continue;
        deep = fmaxf(deep, m->z0 - p->z0);
        double sa, sb;
        home_deck_steps(g, u, p, &sa, &sb);
        half = fmaxf(half, (float)fmax(d->x - sa, sb - d->x) + 0.1f);
    }
    *x0 = d->x - half; *x1 = d->x + half; *out = deep + 1.8f;
    return 1;
}

/* A member kind's rules (HM5c2b): every member within the slice and its reach, under the eaves; one on the ground in the
 * front yard's margin, off the door, the garden's paths, cars and trees' places, and the boundaries; nothing in front of the
 * wall under one (a porch, a bay, a canopy); no balcony in its way (they were taken in); none touching the wall in front of
 * a window (but the hexagons, whose glass is the new window); a hung one tied back to the wall. */
static const char *member_fault(const HGraph *g, const HInsert *in, const HVol *m, float a, float b) {
    HMember M[HG_MAX_MEMBERS];
    const int n = home_insert_members(g, in, M, HG_MAX_MEMBERS);
    if (n < 2) return "members";
    float win[64][4];
    const int nw = home_front_windows(g, in->vol, in->unit, win, 64);
    float y0, y1;
    home_insert_span(g, in, &y0, &y1);
    if (y1 - y0 < (in->kind == HI_FINS && in->shape == HIS_LOUVRE ? 1.2f : 1.6f)) return "eaves";
    if (in->kind == HI_FRAME && in->shape == HIS_ARCH) {   /* HM5n3b1: on the ground, a true arch over what stands under it */
        float cx, yc, R, phi;
        if (in->s0 != 0 || in->raised || !arch_geom(g, in, y0, y1, &cx, &yc, &R, &phi)) return "arch";
    }
    const int street = home_style_street(g->style), u = in->unit;
    const float reach = in->z - reach_min(g), most = in->z - home_yard(g->region)->proj;
    int ties = 0, onGround = 0;
    for (int i = 0; i < n; ++i) {
        const HMember *e = &M[i];
        float x0, x1, ya, yb, d0, d1;
        member_bounds(e, &x0, &x1, &ya, &yb, &d0, &d1);
        const float party = in->kind == HI_FINS && in->shape != HIS_BLADE_SQ ? FIN_PARTY : INS_PARTY;
        if (x0 < a + party - HEPS || x1 > b - party + HEPS) return "party";
        if (yb > y1 + HEPS) return "eaves";
        const int ground = ya < 0.05f;
        if (ground) { if (street || d1 > most + HEPS) return "reach"; onGround = 1; }
        else if (d1 > reach + HEPS) return "reach";
        ties += d0 < 0.0f && e->role != HMR_GLASS;
        /* a window behind it: only a member standing off the wall may cross one */
        if (in->kind != HI_HEX && d0 < INS_OFF - HEPS)
            for (int w = 0; w < nw; ++w)
                if (member_meets(e, win[w][0], win[w][1], win[w][2], win[w][3], -1.0f, 0.36f)) return "window";
        /* nothing in front of the wall under it (or, on the ground, where it stands) */
        for (int k = 0; k < g->nvol; ++k) {
            const HVol *v = &g->vol[k];
            if (v->role <= HV_ROW || (v->role == HV_PORCH && home_porch_recessed(v->kind))) continue;
            if (v->z0 > m->z0 - 0.01f || (v->unit != u && v->unit != HG_ROW_WIDE)) continue;
            const float vd = m->z0 - v->z0;
            if (member_meets(e, v->x0 - 0.05f, v->x1 + 0.05f, -100.0f, v->top + 0.15f, -0.01f, vd + 0.05f)) return ground ? "overlap" : "under";
            /* nor so near in front of it that its windows go (the shell's 0.35 m test from its face) */
            if (member_meets(e, v->x0 - 0.05f, v->x1 + 0.05f, v->y0, v->top, vd, vd + INS_OFF - HEPS)) return "window";
        }
        /* balconies of its unit in its way */
        for (int k = 0; k < g->nbalc; ++k) {
            const HBalcony *bc = &g->balc[k];
            if (bc->unit != u || home_balcony_carved(bc->kind)) continue;
            const float fl = home_balcony_floor(g, bc);
            if (member_meets(e, bc->x0 - 0.05f, bc->x1 + 0.05f, fl - BALC_SLAB - 0.05f, fl + 1.15f, -0.01f, bc->depth + 0.05f)) return "balcony";
        }
        /* HM5n3b1: nor a chimney mass standing in front of the wall (the mid-century's) */
        for (int k = 0; k < g->nchim && na5(g->style); ++k) {
            const HChimney *c = &g->chim[k];
            const float c0 = m->z0 - (c->z + 0.5f * c->d), c1 = m->z0 - (c->z - 0.5f * c->d);
            if (c1 > 0.0f && member_meets(e, c->x - 0.5f * c->w - 0.05f, c->x + 0.5f * c->w + 0.05f, -100.0f, c->top + 0.1f, c0 - 0.05f, c1 + 0.05f)) return "chimney";
        }
        if (!ground) continue;
        const float z0 = in->z - d1, z1 = in->z - d0;
        const HUnit *un = &g->unit[u];
        if (un->door >= 0) {
            const HDoor *dr = &g->door[un->door];
            if (overlap(dr->x - 0.5f * dr->width, dr->x + 0.5f * dr->width, x0, x1, 0.1f) && d0 < 1.6f) return "door";
        }
        /* HM5n3b1: off a North American door's steps and their landing, past the porch in front of it */
        float ax0, ax1, aout;
        if (na5(g->style) && door_approach(g, m, u, &ax0, &ax1, &aout) && overlap(ax0, ax1, x0, x1, 0.0f) && d0 < aout) return "door";
        /* ...nor an arch's leg within 1.2 m of the wall in front of a window (it crowds the Spanish round window beside its door) */
        for (int w = 0; w < nw && in->shape == HIS_ARCH && e->role == HMR_LEG && d0 < 1.2f; ++w)
            if (overlap(win[w][0], win[w][1], x0, x1, 0.0f) && ya < win[w][3]) return "window";
        for (int k = 0; k < g->nsite; ++k) {
            const HSite *s = &g->site[k];
            if (home_site_cover(s->kind)) continue;
            if (overlap(s->x0, s->x1, x0, x1, -HEPS) && overlap(s->z0, s->z1, z0, z1, -HEPS)) return "garden clear";
        }
        for (int k = 0; k < g->nbound; ++k) {
            const HBound *bd = &g->bound[k];
            if (!home_bound_drawn(g, bd)) continue;
            float bx0, bz0, bx1, bz1;
            home_bound_rect(g, bd, &bx0, &bz0, &bx1, &bz1);
            if (overlap(bx0, bx1, x0, x1, -HEPS) && overlap(bz0, bz1, z0, z1, -HEPS)) return "boundary";
        }
    }
    /* a frame or strip hung from the wall is tied back to it (on the ground it stands on its legs) */
    if ((in->kind == HI_FRAME || in->kind == HI_SCREEN || in->kind == HI_FINS) && !onGround && !ties) return "tie";
    (void)onGround;
    return NULL;
}

/* HM5c2c1: a stair's rules, in the row's frame (it may stand against the front, the back or a free side): its layout from the
 * ground; its wall one a stair may stand against (stair_wall), its doors and members within its run (0.2 m off a party wall
 * or a corner) and its reach (the yard's margin, the rear boundary, the side boundary), within its own plot; nothing standing
 * in its way (a porch, a bay, a wing, an outrigger, an extension, a stack); on the front, no balcony in its way (those it
 * meets were given up) and its doors never onto a carved one. What is under 2.2 m of it keeps off the paths, drives, cars,
 * sheds and boundaries (a flight rises over a path); nothing under the door's head and 0.15 m stands in the front door's way
 * (a door set back in a recess, a pilotis' core or a five-foot way's, keeps a way in 1.2 m wide through the recess's mouth),
 * nor under 2.6 m in front of a shop front. Not the members' window rule: a flight may stand in front of windows (the shell
 * leaves them uncut; the placing picks the run that costs fewest). */
static const char *stair_fault(const HGraph *g, const HInsert *in) {
    const int mi = in->vol, u = in->unit, front = in->wall == HIW_FRONT;
    HMember M[HG_MAX_MEMBERS];
    const int n = home_insert_members(g, in, M, HG_MAX_MEMBERS);
    StairPlan P;
    if (n < 2 || in->s0 != 0 || !stair_plan(g, in, &P)) return "stair";
    float face, r0, r1, reach;
    if (!stair_wall(g, mi, u, in->wall, &face, &r0, &r1, &reach) || fabsf(in->z - face) > 0.01f) return "wall";
    HVol own;
    const HVol *m = home_unit_vol(g, mi, u, &own);
    const HUnit *un = &g->unit[u];
    float y0, y1;
    home_insert_span(g, in, &y0, &y1);
    int fk[4];
    float fa[4];
    const int nd = stair_doors(g, in, fk, fa, 4);
    for (int k = 0; k < nd; ++k) {
        if (fa[k] - 0.5f * INS_DOOR_W < r0 + STAIR_PARTY - HEPS || fa[k] + 0.5f * INS_DOOR_W > r1 - STAIR_PARTY + HEPS) return "party";
        for (int i = 0; i < g->nbalc && front; ++i) {
            const HBalcony *bc = &g->balc[i];
            if (bc->unit == u && bc->storey == fk[k] && home_balcony_carved(bc->kind) && overlap(bc->x0, bc->x1, fa[k] - 0.5f, fa[k] + 0.5f, 0.1f)) return "balcony";
        }
    }
    const HDoor *dr = un->door >= 0 ? &g->door[un->door] : NULL;
    const int recessed = dr && dr->z >= m->z0 + 0.5f;
    int nlow = 0;
    float low[HG_MAX_MEMBERS][2];   /* its low parts in front of a recessed door's mouth (x) */
    for (int i = 0; i < n; ++i) {
        const HMember *e = &M[i];
        float a0, a1, ya, yb, d0, d1;
        member_bounds(e, &a0, &a1, &ya, &yb, &d0, &d1);
        if (a0 < r0 + STAIR_PARTY - HEPS || a1 > r1 - STAIR_PARTY + HEPS) return "party";
        if (yb > y1 + HEPS) return "eaves";
        if (d1 > reach + HEPS) return "reach";
        float x0, x1, z0, z1;
        ins_box(in, a0, a1, fmaxf(d0, 0.0f), d1, &x0, &x1, &z0, &z1);
        if (x0 < un->x0 + 0.05f - HEPS || x1 > un->x1 - 0.05f + HEPS || z0 < 0.05f - HEPS || z1 > un->depth - 0.05f + HEPS) return "plot";
        /* nothing standing in its way: a porch, a bay, a wing, an outrigger, an extension (a neighbour's too), a stack */
        for (int k = 0; k < g->nvol; ++k) {
            const HVol *v = &g->vol[k];
            if (v->role <= HV_ROW || (v->role == HV_PORCH && home_porch_recessed(v->kind))) continue;
            if (yb < v->y0 - 0.05f || ya > v->top + 0.15f) continue;
            if (overlap(v->x0, v->x1, x0, x1, 0.1f) && overlap(v->z0, v->z1, z0, z1, 0.1f)) return "overlap";
        }
        for (int k = 0; k < g->nchim; ++k) {
            const HChimney *c = &g->chim[k];
            if (ya < c->top && overlap(c->x - 0.5f * c->w, c->x + 0.5f * c->w, x0, x1, 0.1f) && overlap(c->z - 0.5f * c->d, c->z + 0.5f * c->d, z0, z1, 0.1f)) return "chimney";
        }
        for (int k = 0; k < g->nbalc && front; ++k) {
            const HBalcony *bc = &g->balc[k];
            if (bc->unit != u || home_balcony_carved(bc->kind)) continue;
            const float fl = home_balcony_floor(g, bc);
            if (member_meets(e, bc->x0 - 0.05f, bc->x1 + 0.05f, fl - BALC_SLAB - 0.05f, fl + 1.15f, -0.01f, bc->depth + 0.05f)) return "balcony";
        }
        /* what is low of it */
        float la0, la1, lx0, lx1, lz0, lz1;
        if (dr && !recessed && member_low(e, g->plinth + dr->height + 0.15f, &la0, &la1)) {
            ins_box(in, la0, la1, fmaxf(d0, 0.0f), d1, &lx0, &lx1, &lz0, &lz1);
            if (overlap(dr->x - 0.5f * dr->width, dr->x + 0.5f * dr->width, lx0, lx1, 0.15f) && overlap(dr->z - 1.6f, dr->z, lz0, lz1, 0.0f)) return "door";
        }
        if (dr && recessed && front && d0 < 1.6f && nlow < HG_MAX_MEMBERS && member_low(e, 2.2f, &la0, &la1)) { low[nlow][0] = la0; low[nlow][1] = la1; nlow++; }
        if (un->shopX1 > un->shopX0 && member_low(e, g->plinth + 2.6f, &la0, &la1)) {
            ins_box(in, la0, la1, fmaxf(d0, 0.0f), d1, &lx0, &lx1, &lz0, &lz1);
            if (overlap(un->shopX0, un->shopX1, lx0, lx1, 0.1f) && overlap(m->z0 - 1.6f, m->z0, lz0, lz1, 0.0f)) return "shop";
        }
        if (!member_low(e, 2.2f, &la0, &la1)) continue;
        ins_box(in, la0, la1, fmaxf(d0, 0.0f), d1, &lx0, &lx1, &lz0, &lz1);
        for (int k = 0; k < g->nsite; ++k) {
            const HSite *st = &g->site[k];
            if (home_site_cover(st->kind)) continue;
            if (overlap(st->x0, st->x1, lx0, lx1, -HEPS) && overlap(st->z0, st->z1, lz0, lz1, -HEPS)) return "garden clear";
        }
        for (int k = 0; k < g->nbound; ++k) {
            const HBound *bd = &g->bound[k];
            if (!home_bound_drawn(g, bd)) continue;
            float bx0, bz0, bx1, bz1;
            home_bound_rect(g, bd, &bx0, &bz0, &bx1, &bz1);
            if (overlap(bx0, bx1, lx0, lx1, -HEPS) && overlap(bz0, bz1, lz0, lz1, -HEPS)) return "boundary";
        }
    }
    if (nlow) {
        /* the recess's mouth: a way in 1.2 m wide past the stair's low parts */
        float m0 = dr->x - 0.6f, m1 = dr->x + 0.6f;
        for (int i = 0; i < g->nvol; ++i) {
            const HVol *p = &g->vol[i];
            if (p->role == HV_PORCH && p->unit == u && home_porch_recessed(p->kind)) { m0 = fminf(m0, p->x0); m1 = fmaxf(m1, p->x1); }
        }
        float x = m0, gap = 0.0f;
        for (int pass = 0; pass < 2 * nlow + 1 && x < m1; ++pass) {
            float next = m1;
            int pushed = 0;
            for (int i = 0; i < nlow; ++i) {
                if (low[i][0] <= x + HEPS && low[i][1] > x) { x = low[i][1]; pushed = 1; }
                else if (low[i][0] > x) next = fminf(next, low[i][0]);
            }
            if (pushed) continue;
            gap = fmaxf(gap, fminf(next, m1) - x);
            x = next;
        }
        if (gap < 1.2f - HEPS) return "door";
    }
    return NULL;
}

/* What breaks a rule, or NULL: in checked against the graph and the insertions before it (n of them). */
static const char *ins_fault(const HGraph *g, const HInsert *in, int n) {
    const int mi = in->vol, u = in->unit;
    if (u < 0 || u >= g->nunit) return "unit";
    if (mi < 0 || mi >= g->nvol || g->vol[mi].role > HV_ROW) return "main";
    if (!home_insert_built(in->kind)) return "kind";
    if (home_insert_roof(in->kind)) return home_roof_fault(g, in, n);   /* HM5c2c2: home_insert_roof.c */
    /* HM10b4a1: the craftsman's design 2's box on the house built for it (building_residential.c: the gable narrowed, the block,
     * the veranda): its block's end, inside its unit's plot, its front clear of the street's line and over the veranda's roof */
    /* (HM10b4a2: and design 6's on the house built for it: the box at the annexe's end, its front over the veranda's, its soffit
     * clear of the veranda's beam, under the upper storey's sills) */
    if (in->kind == HI_BOX && in->design == 6) {
        HCr6 A;
        if (!home_cr6(g, in, &A)) return "design";
        if (fabsf(in->x0 - fminf(A.xi, A.xo)) > 0.01f || fabsf(in->x1 - fmaxf(A.xi, A.xo)) > 0.01f || fabsf(in->z - A.z0) > 0.01f) return "design";
        if (in->x0 < g->unit[u].x0 - HEPS || in->x1 > g->unit[u].x1 + HEPS) return "party";
        if (A.zf < home_yard(g->region)->proj + 0.1f - HEPS || A.zf < A.pz + 0.05f) return "reach";
        if (A.bs < A.pe + CR6_SOFFIT - 0.01f || A.bs > A.F - 0.1f) return "under";
        if (A.sill - A.bs < 0.8f || A.head - A.sill < 1.2f) return "glass";
        if (A.kz1 > g->vol[A.main].z1 - 0.5f || A.dzb > g->vol[A.main].z1 - 0.3f) return "deck";
        for (int i = 0; i < n; ++i)
            if (g->ins[i].unit == u) return "apart";
        return NULL;
    }
    /* (HM10b4b: design 3's block at the main's end, its front the main's, under the apex; its raked wall's foot and its plinth
     * inside the plot; the main deep enough behind the block; the veranda's front clear of the street's line) */
    if (in->kind == HI_BOX && in->design == 3) {
        HCr3 A;
        if (!home_cr3(g, in, &A)) return "design";
        if (fabsf(in->x0 - fminf(A.xb, A.xe)) > 0.01f || fabsf(in->x1 - fmaxf(A.xb, A.xe)) > 0.01f || fabsf(in->z - A.z0) > 0.01f) return "design";
        const float rx = A.rr0 + A.o * 0.1f;
        if (rx < g->unit[u].x0 + 0.3f - HEPS || rx > g->unit[u].x1 - 0.3f + HEPS) return "party";
        if (A.zb > g->vol[A.main].z1 - 2.5f) return "deep";
        if (A.pz < home_yard(g->region)->proj + 0.1f - HEPS) return "reach";
        if (A.top - CR3_BAND < A.F + 2.4f || A.sy1 > A.E - 0.3f) return "under";
        if (fabsf(A.xb - A.xe) < 2.4f) return "narrow";
        for (int i = 0; i < n; ++i)
            if (g->ins[i].unit == u) return "apart";
        return NULL;
    }
    if (in->kind == HI_BOX && in->design == 4) {
        HCr4 A;
        if (!home_cr4(g, in, &A)) return "design";
        if (fabsf(in->x0 - A.rx0) > 0.01f || fabsf(in->x1 - A.rx1) > 0.01f || fabsf(in->z - A.rz0) > 0.01f) return "design";
        /* (the beam's return and the canopy's brace inside the plot, 0.3 m clear of its side) */
        const float bx = A.xe + A.o * CR4_BEAM_OUT;
        if (bx < g->unit[u].x0 + 0.3f - HEPS || bx > g->unit[u].x1 - 0.3f + HEPS) return "party";
        if (A.kz1 > A.z1 - 0.6f) return "deep";
        if (A.pz < home_yard(g->region)->proj + 0.1f - HEPS) return "reach";
        /* (the columns' head room under the beam; the room's lights over the gable's ridge in front at its sides) */
        if (A.by0 < A.P + 2.2f || A.wy1 - A.wy0 < 0.9f) return "under";
        if (A.W < CR4_W_MIN - 0.01f) return "narrow";
        for (int i = 0; i < n; ++i)
            if (g->ins[i].unit == u) return "apart";
        return NULL;
    }
    if (in->kind == HI_BOX && in->design == 5) {
        HCr5 A;
        if (!home_cr5(g, in, &A)) return "design";
        if (fabsf(in->x0 - fminf(A.xw, A.xe + A.o * CR5_BAY_OUT)) > 0.01f || fabsf(in->x1 - fmaxf(A.xw, A.xe + A.o * CR5_BAY_OUT)) > 0.01f ||
            fabsf(in->z - A.z0) > 0.01f) return "design";
        /* (the eave over the bay's end inside the plot, 0.3 m clear of its side) */
        const float ex = A.xe + A.o * CR5_OV;
        if (ex < g->unit[u].x0 + 0.3f - HEPS || ex > g->unit[u].x1 - 0.3f + HEPS) return "party";
        if (A.kz1 > A.z1 - 0.6f) return "deep";
        if (A.pz < home_yard(g->region)->proj + 0.1f - HEPS) return "reach";
        /* (the bay's lights; the dormer under the ridge, its face on the front slope's part between the hips) */
        if (A.head - A.sill < 1.4f || A.de > A.ridge - 0.3f || A.dx0 < fminf(A.xf, A.xe) - CR5_OV + 0.3f) return "under";
        if (A.W < CR5_W_MIN - 0.01f || A.o * (A.xw - A.dx) < 1.6f) return "narrow";
        for (int i = 0; i < n; ++i)
            if (g->ins[i].unit == u) return "apart";
        return NULL;
    }
    if (in->kind == HI_BOX && in->design) {
        HCrAdd A;
        if (in->design != 2 || !home_cr_add(g, in, &A)) return "design";
        if (fabsf(in->x0 - fminf(A.xi, A.xe)) > 0.01f || fabsf(in->x1 - fmaxf(A.xi, A.xe)) > 0.01f || fabsf(in->z - A.z0) > 0.01f) return "design";
        if (in->x0 < g->unit[u].x0 - HEPS || in->x1 > g->unit[u].x1 + HEPS) return "party";
        if (A.zf < home_yard(g->region)->proj + 0.1f - HEPS || A.zf < g->vol[A.porch].z0 + 0.1f) return "reach";
        if (A.bs < g->vol[A.porch].top + CR2_SOFFIT - 0.01f) return "under";
        for (int i = 0; i < n; ++i)
            if (g->ins[i].unit == u) return "apart";
        return NULL;
    }
    HVol own;
    const HVol *m = home_unit_vol(g, mi, u, &own);
    if (in->s1 < in->s0 || in->s1 >= m->storeys) return "storey";
    if (in->kind == HI_STAIRS) {
        const char *f = stair_fault(g, in);
        return f ? f : apart_fault(g, in, n);
    }
    if (in->wall != HIW_FRONT || fabsf(in->z - m->z0) > 0.01f) return "wall";
    float a, b;
    if (!unit_slice(g, mi, u, &a, &b)) return "slice";
    if (home_insert_membered(in)) {
        const char *f = member_fault(g, in, m, a, b);
        if (f) return f;
        return apart_fault(g, in, n);
    }
    /* HM10b3a: COL3's stone outside the end wall, on the house built for it (building_residential.c: its jut and its section):
     * nothing more to check */
    if (in->kind == HI_TOWER && in->design == 3) {
        HColStone S;
        /* (the breast: COL3_BREAST out of one end wall, inside its unit's plot) */
        const int atEnd = fabsf(in->x0 - m->x1) < 0.01f || fabsf(in->x1 - m->x0) < 0.01f;
        if (!atEnd || fabsf(in->x1 - in->x0 - COL3_BREAST) > 0.01f || in->x0 < g->unit[u].x0 - HEPS || in->x1 > g->unit[u].x1 + HEPS) return "party";
        return home_jut(g, u) && home_col_stone(g, in, &S) ? NULL : "design";
    }
    /* HM10b3b2: COL5's frame: on its main's front about the door, its low walls clear of the street's line, nothing else of the
     * house before the front there (no porch: its own house's) */
    if (in->kind == HI_TOWER && in->design == 5) {
        HColArch A;
        if (!home_col_arch(g, in, &A)) return "design";
        const HUnit *un = &g->unit[u];
        if (un->door < 0) return "door";
        const HDoor *d = &g->door[un->door];
        if (fabsf(d->x - A.cx) > 0.01f || d->x - 0.5f * d->width < A.cx - A.R + 0.2f) return "door";
        if (in->x0 < m->x0 + 1.5f - HEPS || in->x1 > m->x1 - 1.5f + HEPS) return "party";
        if (A.zf - COL5_WALL_PAST < home_yard(g->region)->proj + 0.1f - HEPS) return "reach";
        for (int i = 0; i < g->nvol; ++i) {
            const HVol *v = &g->vol[i];
            if (i != mi && v->unit == u && v->z0 < m->z0 - 0.01f && overlap(v->x0, v->x1, in->x0 - COL5_WALL_W - 0.2f, in->x1 + COL5_EWALL_L + 0.2f, 0.0f)) return "under";
        }
        for (int i = 0; i < n; ++i)
            if (g->ins[i].unit == u) return "apart";
        return NULL;
    }
    /* HM10b3b3: COL6's tower at the main's end on the house built for it (building_residential.c: side-gabled, its door between
     * the door's beam and the tower), its outer face within the verge's reach past the end wall; its porch and its secondary
     * tower inside the unit's plot, the porch clear of the street's line, nothing else of the house before the front there (a
     * porch, a wing); no stack in the tower */
    if (in->kind == HI_TOWER && in->design == 6) {
        HColPylon P;
        if (!home_col_pylon(g, in, &P)) return "design";
        const float ex = P.sd * (P.xo - P.xe);
        if (fabsf(fabsf(P.xe - P.xi) - COL6_TW_F * P.W) > 0.02f || ex < -HEPS || ex > COL_EXT_MAX + HEPS) return "party";
        if (P.gx0 < g->unit[u].x0 - HEPS || P.gx1 > g->unit[u].x1 + HEPS) return "party";
        if (fminf(P.xe, P.qx1) < g->unit[u].x0 + 0.1f || fmaxf(P.xe, P.qx1) > g->unit[u].x1 - 0.1f) return "party";
        for (int i = 0; i < g->nvol; ++i) {
            const HVol *v = &g->vol[i];
            if (i != mi && v->unit == u && v->z0 < m->z0 - 0.01f && overlap(v->x0, v->x1, P.gx0, P.gx1, 0.0f)) return "under";
        }
        for (int i = 0; i < g->nchim; ++i) {
            const HChimney *c = &g->chim[i];
            if (overlap(c->x - 0.5f * c->w, c->x + 0.5f * c->w, in->x0, in->x1, 0.2f) && overlap(c->z - 0.5f * c->d, c->z + 0.5f * c->d, P.tzf, P.tzb, 0.2f)) return "chimney";
        }
        for (int i = 0; i < n; ++i)
            if (g->ins[i].unit == u) return "apart";
        return NULL;
    }
    /* HM10b3b1: COL4's sunroom: out past the end wall inside its unit's plot, over the front yard clear of the street's line,
     * its inner end clear of the portico, nothing else of the house where it stands (a wing, a stack) */
    if (in->kind == HI_TOWER && in->design == 4) {
        HColSun S;
        if (!home_col_sun(g, in, &S)) return "design";
        const float o = S.out, xa = fminf(S.xi, S.xo + o * COL4_BAND_OUT), xb = fmaxf(S.xi, S.xo + o * COL4_BAND_OUT);
        if (xa < g->unit[u].x0 + 0.3f - HEPS || xb > g->unit[u].x1 - 0.3f + HEPS) return "party";
        if (S.zf - COL4_BAND_OUT < home_yard(g->region)->proj + 0.1f - HEPS) return "reach";
        if (m->storeys < 2) return "storey";
        for (int i = 0; i < g->nvol; ++i) {
            const HVol *v = &g->vol[i];
            if (i == mi || v->unit != u) continue;
            /* (the portico before the door: the room's inner end clear of it; anything else under or in it refuses it) */
            const float pad = v->role == HV_PORCH ? 0.05f : 0.0f;
            if (overlap(v->x0, v->x1, xa, xb, pad) && overlap(v->z0, v->z1, S.zf - COL4_BAND_OUT, S.zb + 0.1f, 0.0f)) return v->role == HV_PORCH ? "door" : "under";
        }
        for (int i = 0; i < g->nchim; ++i) {
            const HChimney *c = &g->chim[i];
            if (overlap(c->x - 0.5f * c->w, c->x + 0.5f * c->w, xa, xb, 0.2f) && overlap(c->z - 0.5f * c->d, c->z + 0.5f * c->d, S.zf, S.zb + 0.1f, 0.2f)) return "chimney";
        }
        const HUnit *un = &g->unit[u];
        if (un->door < 0) return "door";
        const HDoor *d = &g->door[un->door];
        if (overlap(d->x - 0.5f * d->width - 0.5f, d->x + 0.5f * d->width + 0.5f, xa, xb, 0.0f)) return "door";
        for (int i = 0; i < n; ++i)
            if (g->ins[i].unit == u && overlap(g->ins[i].x0, g->ins[i].x1, xa, xb, 0.0f)) return "apart";
        return NULL;
    }
    /* (HM10b3a: the colonial's designs' towers stand at the main's end, out past its end wall over the eaves' reach) */
    if (in->design ? in->x0 < m->x0 - COL_EXT_MAX - HEPS || in->x1 > m->x1 + COL_EXT_MAX + HEPS
                   : in->x0 < a + INS_PARTY - HEPS || in->x1 > b - INS_PARTY + HEPS || in->x1 - in->x0 < 1.2f - HEPS) return "party";
    if (in->depth < (in->kind == HI_TOWER && !in->design ? 1.4f : 0.5f) - HEPS) return "shallow";
    if (in->kind == HI_TOWER && in->s0 != 0) return "storey";
    /* HM5n3b2: a solid tower's head over the roof clear of the stacks, of the colonial's cross gable and of any roof run up
     * into the street slope there (a bay's, a porch's) */
    if (home_tower_solid(in)) {
        const float hx0 = in->x0, hx1 = in->x1, hz0 = in->z - in->depth - fmaxf(TOWER_LIP, home_tower_lip(g, in)), hz1 = in->z + home_tower_back(g, in);
        for (int i = 0; i < g->nchim; ++i) {
            const HChimney *c = &g->chim[i];
            if (c->top > m->eaves - 0.2f && overlap(c->x - 0.5f * c->w, c->x + 0.5f * c->w, hx0, hx1, 0.3f) &&
                overlap(c->z - 0.5f * c->d, c->z + 0.5f * c->d, hz0, hz1, 0.3f)) return "chimney";
        }
        for (int i = 0; i < g->nvol; ++i) {
            const HVol *v = &g->vol[i];
            if (v->role <= HV_ROW || v->top < m->eaves - 0.05f) continue;
            if (overlap(v->x0, v->x1, hx0, hx1, 0.05f) && overlap(v->z0, v->z1, hz0, hz1, 0.05f)) return "under";
        }
    }
    const float zf = in->z - in->depth;
    const int ground = in->s0 == 0;
    if (ground ? home_style_street(g->style) || zf < home_yard(g->region)->proj - HEPS : zf < reach_min(g) - HEPS) return "reach";
    if (in->kind == HI_ROUND && (in->r > in->depth + HEPS || in->r > 0.5f * (in->x1 - in->x0) + HEPS || in->r < 0.2f)) return "radius";
    float y0, y1, sl, hd;
    home_insert_span(g, in, &y0, &y1);
    if (y1 - y0 < 1.6f || !home_insert_window(g, in, in->s1, &sl, &hd)) return "eaves";
    /* nothing in front of the wall rising under it (a grounded one: nothing where it stands) */
    for (int i = 0; i < g->nvol; ++i) {
        const HVol *v = &g->vol[i];
        if (v->role <= HV_ROW || (v->role == HV_PORCH && home_porch_recessed(v->kind))) continue;
        if (v->z0 > m->z0 - 0.01f || (v->unit != u && v->unit != HG_ROW_WIDE) || !overlap(v->x0, v->x1, in->x0, in->x1, ground ? 0.05f : 0.2f)) continue;
        if (ground) { if (v->y0 < 0.01f) return "overlap"; continue; }   /* a canopy beside it: the kit's keeps off its solids */
        /* (HM5n3b1: or, North America's, on a lean-to porch roof whose covering runs up into its underside: craftsman 6) */
        if (na5(g->style) && v->role == HV_PORCH && v->roof == HR_LEAN && v->top <= y0 + 0.7f) continue;
        if (v->top > y0 - 0.15f && !(v->roof == HR_FLAT && v->top <= y0 + 0.01f)) return "under";   /* (or it rests on its flat roof) */
    }
    /* HM5n3b1: off a chimney mass standing in front of the wall (the mid-century's); a grounded one off a North American door's
     * steps and their landing, and off a loggia's mouth (the Spanish's arcade carved behind its front) */
    if (na5(g->style)) {
        for (int i = 0; i < g->nchim; ++i) {
            const HChimney *c = &g->chim[i];
            if (c->top > y0 && overlap(c->x - 0.5f * c->w, c->x + 0.5f * c->w, in->x0, in->x1, 0.05f) && overlap(c->z - 0.5f * c->d, c->z + 0.5f * c->d, zf, in->z - 0.01f, 0.05f)) return "chimney";
        }
        float ax0, ax1, aout;
        if (ground && door_approach(g, m, u, &ax0, &ax1, &aout) && overlap(ax0, ax1, in->x0, in->x1, 0.0f)) return "door";
        for (int i = 0; i < g->nvol && ground; ++i) {
            const HVol *v = &g->vol[i];
            if (v->role == HV_PORCH && v->unit == u && home_porch_recessed(v->kind) && v->z0 < m->z0 + 0.05f && overlap(v->x0, v->x1, in->x0, in->x1, 0.05f)) return "overlap";
        }
    }
    /* balconies: none on its storeys (they are taken in), no glazed one's cap under it (one over it caps its top: the span) */
    for (int i = 0; i < g->nbalc; ++i) {
        const HBalcony *bc = &g->balc[i];
        if (bc->unit != u || !overlap(bc->x0, bc->x1, in->x0, in->x1, 0.2f)) continue;
        if ((bc->storey >= in->s0 && bc->storey <= in->s1) || (bc->kind == HBK_GLAZED && bc->storey + 1 == in->s0)) return "balcony";
    }
    if (ground) {
        const HUnit *un = &g->unit[u];
        if (un->door >= 0) {
            const HDoor *d = &g->door[un->door];
            if (overlap(d->x - 0.5f * d->width, d->x + 0.5f * d->width, in->x0, in->x1, 0.05f)) return "door";
        }
        for (int i = 0; i < g->nsite; ++i) {
            const HSite *s = &g->site[i];
            if (home_site_cover(s->kind)) continue;
            if (overlap(s->x0, s->x1, in->x0, in->x1, -HEPS) && overlap(s->z0, s->z1, zf, in->z, -HEPS)) return "garden clear";
        }
        for (int i = 0; i < g->nbound; ++i) {
            const HBound *bd = &g->bound[i];
            if (!home_bound_drawn(g, bd)) continue;
            float bx0, bz0, bx1, bz1;
            home_bound_rect(g, bd, &bx0, &bz0, &bx1, &bz1);
            if (overlap(bx0, bx1, in->x0, in->x1, -HEPS) && overlap(bz0, bz1, zf, in->z, -HEPS)) return "boundary";
        }
    }
    return apart_fault(g, in, n);
}

const char *home_ins_fault(const HGraph *g, const HInsert *in, int n) { return ins_fault(g, in, n); }
int home_ins_boxes(const HGraph *g, const HInsert *in, float (*bx)[6], int max) { return ins_boxes(g, in, bx, max); }

int home_check_inserts(const HGraph *g, BLog *log) {
    int ok = 1;
    for (int i = 0; i < g->nins; ++i) {
        const char *f = ins_fault(g, &g->ins[i], i);
        if (!f) continue;
        blog_printf(log, "  rejected insert: %s %d (unit %d, storeys %d-%d) breaks %s\n", home_insert_name(g->ins[i].kind), i,
                    g->ins[i].unit, g->ins[i].s0, g->ins[i].s1, f);
        ok = 0;
    }
    return ok;
}

/* ---------------------------------------------------------------------------
 * The draw and the placing
 * ------------------------------------------------------------------------- */

void home_drop_vol(HGraph *g, int i) {
    if (i < 0 || i >= g->nvol) return;
    for (int k = i; k + 1 < g->nvol; ++k) g->vol[k] = g->vol[k + 1];
    g->nvol--;
#define FIX(x) do { if ((x) > i) (x)--; else if ((x) == i) (x) = -1; } while (0)
    for (int k = 0; k < g->nvol; ++k) FIX(g->vol[k].parent);
    for (int k = 0; k < g->ndoor; ++k) FIX(g->door[k].vol);
    for (int k = 0; k < g->nchim; ++k) FIX(g->chim[k].vol);
    for (int k = 0; k < g->nparty; ++k) FIX(g->party[k].vol);
    for (int k = 0; k < g->nbalc; ++k) FIX(g->balc[k].vol);
    for (int k = 0; k < g->nins; ++k) FIX(g->ins[k].vol);
#undef FIX
}

/* the unit's bay on the main's street front, or -1 (HM5d2: a tenement close's two, the one its owner's seed picks) */
static int unit_bay(const HGraph *g, int u, const HVol *m) {
    int first = -1, second = -1;
    for (int i = 0; i < g->nvol; ++i) {
        const HVol *v = &g->vol[i];
        if (v->role != HV_BAY || v->unit != u || fabsf(v->z1 - m->z0) >= 0.02f) continue;
        if (first < 0) first = i;
        else if (second < 0) second = i;
    }
    return second >= 0 && hf(g->unit[u].seed, 0xBA7u) < 0.5f ? second : first;
}

/* HM5c2c1: whether unit u's front can hold a stair at all: a front a storey's straight flight and its landing long at its
 * steepest (a hung one's two landings), or, in a yard two lanes deep, a dog-leg's; a grounded one's yard a flight wide */
static int stair_room(const HGraph *g, int mi, int u, const HVol *m) {
    const float rise = g->plinth + g->storeyH;
    const int n = (int)ceilf(rise / STAIR_HMAX - 1e-4f), n2 = (int)ceilf(rise / (2.0f * STAIR_HMAX) - 1e-4f);
    (void)m;
    for (int wall = HIW_FRONT; wall <= HIW_EAST; ++wall) {
        float face, a0, a1, reach;
        if (!stair_wall(g, mi, u, wall, &face, &a0, &a1, &reach) || reach < 0.72f) continue;
        const float L = a1 - a0 - 2.0f * STAIR_PARTY;
        if (L >= STAIR_LAND + (float)(n - 1) * 0.22f) return 1;
        if (reach >= 2.0f * 0.72f + STAIR_GAP && L >= STAIR_LAND + (float)(n2 - 1) * 0.22f + 0.82f) return 1;
    }
    return 0;
}

/* HM5n3b1: whether what stands on the ground in front of unit u's wall over x0..x1 leaves room for a grounded insertion (no
 * porch, veranda, arcade, portico, bay or a loggia's mouth there, no chimney mass, the door's approach clear) */
static int ground_free(const HGraph *g, const HVol *m, int u, float x0, float x1) {
    for (int i = 0; i < g->nvol; ++i) {
        const HVol *v = &g->vol[i];
        if (v->role <= HV_ROW || (v->unit != u && v->unit != HG_ROW_WIDE) || !overlap(v->x0, v->x1, x0, x1, 0.05f)) continue;
        if (v->z0 < m->z0 - 0.01f || (v->role == HV_PORCH && home_porch_recessed(v->kind) && v->z0 < m->z0 + 0.05f)) return 0;
    }
    for (int i = 0; i < g->nchim; ++i) {
        const HChimney *c = &g->chim[i];
        if (c->z - 0.5f * c->d < m->z0 - 0.01f && overlap(c->x - 0.5f * c->w, c->x + 0.5f * c->w, x0, x1, 0.1f)) return 0;
    }
    float ax0, ax1, aout;
    if (door_approach(g, m, u, &ax0, &ax1, &aout) && overlap(ax0, ax1, x0, x1, 0.05f)) return 0;
    return 1;
}

/* HM5n3b1: x0..x1 trimmed to its larger piece beside a North American door's way (0.12 m off it); 0 if under `least` is left */
static int trim_way(const HGraph *g, const HVol *m, int u, float *x0, float *x1, float least) {
    float ax0, ax1, aout;
    if (na5(g->style) && door_approach(g, m, u, &ax0, &ax1, &aout) && overlap(ax0 - 0.12f, ax1 + 0.12f, *x0, *x1, 0.0f)) {
        if (ax0 - 0.12f - *x0 >= *x1 - (ax1 + 0.12f)) *x1 = ax0 - 0.12f;
        else *x0 = ax1 + 0.12f;
    }
    return *x1 - *x0 >= least - HEPS;
}

/* HM5n3b1: the longest run of unit u's front (off its party walls) beside its door's way, and (porches) off the porches before
 * the wall: where something may stand on the ground */
static float way_run(const HGraph *g, int mi, int u, const HVol *m, int porches) {
    float a, b, ax0, ax1, aout;
    if (!unit_slice(g, mi, u, &a, &b)) return 0.0f;
    a += INS_PARTY; b -= INS_PARTY;
    float cut[24][2];
    int nc = 0;
    if (door_approach(g, m, u, &ax0, &ax1, &aout)) { cut[nc][0] = ax0 - 0.12f; cut[nc][1] = ax1 + 0.12f; nc++; }
    for (int i = 0; i < g->nvol && porches && nc < 24; ++i) {
        const HVol *v = &g->vol[i];
        if (v->role != HV_PORCH || v->unit != u || v->z0 > m->z0 - 0.01f) continue;
        cut[nc][0] = v->x0 - 0.05f; cut[nc][1] = v->x1 + 0.05f; nc++;
    }
    for (int i = 1; i < nc; ++i)
        for (int j = i; j > 0 && cut[j][0] < cut[j - 1][0]; --j) { float t0 = cut[j][0], t1 = cut[j][1]; cut[j][0] = cut[j - 1][0]; cut[j][1] = cut[j - 1][1]; cut[j - 1][0] = t0; cut[j - 1][1] = t1; }
    float best = 0.0f, x = a;
    for (int i = 0; i <= nc; ++i) {
        const float e = i < nc ? fminf(cut[i][0], b) : b;
        best = fmaxf(best, e - x);
        if (i < nc) x = fmaxf(x, cut[i][1]);
    }
    return best;
}

/* HM5n3b1 (call 3, 2026-12-01): a one-storey North American house's box or rounded bay stands on the ground in a front bay's
 * place: whether a bay of its front is free for one and its yard holds 0.9 m */
static int ground_room(const HGraph *g, int mi, int u, const HVol *m) {
    if (home_style_street(g->style) || m->z0 - home_yard(g->region)->proj < 0.9f) return 0;
    float s0, bw;
    const int nb = home_front_bays(g, mi, u, &s0, &bw);
    float a, b;
    if (nb <= 0 || !unit_slice(g, mi, u, &a, &b)) return 0;
    for (int k = 0; k < nb; ++k) {
        const float x0 = fmaxf(a + INS_PARTY, s0 + bw * (float)k + 0.2f), x1 = fminf(b - INS_PARTY, s0 + bw * (float)(k + 1) - 0.2f);
        if (x1 - x0 >= 1.2f && ground_free(g, m, u, x0, x1)) return 1;
    }
    return 0;
}

/* HM5n3b1: whether a hung box or rounded bay has a first floor with room under the ceiling (a craftsman pair's upper storey
 * is in its roof) */
static int hung_room(const HGraph *g, const HVol *m) { return m->storeys >= 2 && ins_ceiling(m) >= floor_y(g, 1) + 1.85f; }

/* Whether a unit's body can take a kind at all (fixed for every kind at HM5c2a, so the draw is the final table's: a later
 * step only builds what was drawn; HM5c2c1 gave stairs the room they need, so a unit too narrow or too shallow for one
 * draws its next kind). */
static int feasible(const HGraph *g, int kind, const HVol *m, int bay, float yard, int mi, int u) {
    const int st = m->storeys;
    switch (kind) {
    case HI_BOX: case HI_ROUND:
        /* HM5n3b1: a one-storey house's on the ground in a front bay's place; the craftsman's box upstairs, so on a one-storey
         * house a dormer through a side slope (HM5n3b2 builds it) */
        if (na5(g->style) && bay < 0)
            return hung_room(g, m) || (!(kind == HI_BOX && g->style == HS_CRAFTSMAN) && ground_room(g, mi, u, m));
        return st >= 2 || bay >= 0;
    case HI_HEX: return st >= 2;
    /* HM5c2c1: from the ground to the first floor against a wall with room for it (never on a pavement) */
    case HI_STAIRS: return st >= 2 && stair_room(g, mi, u, m);
    /* (HM5n3b1: a one-storey North American house's stand on the ground beside its door's way: the craftsman's broad steps) */
    case HI_FRAME: case HI_FINS: case HI_SCREEN:
        return !na5(g->style) || st >= 2 || way_run(g, mi, u, m, 0) >= (kind == HI_FRAME ? 1.4f : kind == HI_FINS ? 1.0f : 0.8f);
    /* (HM5n3b1: North America's beside the door's way and its porch, on the sheets' detached houses: a row's narrow front holds
     * none beside its path, pad and a second insertion) */
    case HI_TOWER: return st >= 2 && yard >= 1.8f && !home_style_street(g->style) &&
                          (!na5(g->style) || (g->arch == HOME_DETACHED && way_run(g, mi, u, m, 1) >= 1.9f));
    /* HM5c2c2: a flat main under four storeys or block's one-storey house (its deck cast); a room's deck or front slope */
    case HI_UNFINISHED: case HI_ROOFROOM: return home_roof_feasible(g, kind, m, mi, u);
    default: return 0;
    }
}

static int pick_w(const float *w, int n, float r) {
    float t = 0.0f;
    for (int k = 0; k < n; ++k) t += w[k];
    if (t <= 0.0f) return -1;
    r *= t;
    for (int k = 0; k < n; ++k) {
        if (w[k] <= 0.0f) continue;
        if (r < w[k]) return k;
        r -= w[k];
    }
    for (int k = n - 1; k >= 0; --k) if (w[k] > 0.0f) return k;
    return -1;
}

/* every unit's owner's draw: retrofitted three times in five, one kind or (three in ten) two */
/* HM10b3a: whether the colonial's design dsg's tower (place_col) can stand at either end of unit u's main, clear of its porch
 * and its door's approach on the ground, with the yard in front for its reach (the panels' house is a wide five-bay one: on a
 * narrow main beside its portico there is no room) */
/* ...how far its tower may stand past main m's end wall at sd (+1 x1, -1 x0): the eaves' reach (COL_EXT_MAX at most), clear
 * of the garage door's opening in a car wing there, else of the side yard's path */
static float col_ext(const HGraph *g, const HVol *m, int u, int sd) {
    const HUnit *un = &g->unit[u];
    float ex = fminf(COL_EXT_MAX, m->overhang + 0.1f);
    int wing = -1;
    for (int i = 0; i < g->nvol; ++i)
        if (g->vol[i].unit == u && home_car_wing(&g->vol[i]) && (g->vol[i].x0 + g->vol[i].x1 > m->x0 + m->x1) == (sd > 0)) wing = i;
    double gx, gw, gh;
    if (wing >= 0 && home_garage_door(g, wing, &gx, &gw, &gh)) ex = fminf(ex, (float)(sd > 0 ? gx - m->x1 : m->x0 - (gx + gw)) - 0.1f);
    if (wing < 0) ex = fminf(ex, (sd > 0 ? un->x1 - m->x1 : m->x0 - un->x0) - 1.0f);
    return fmaxf(ex, 0.0f);
}

/* HM10b3b3: COL6's tower as place_col lays it: at the garage's end (else the seed's), its inner face COL6_TW_F of the front in
 * from the end wall, its outer face out past it by col_ext */
static int col_side(const HGraph *g, const HVol *m, int u) {
    int side = 0;
    for (int i = 0; i < g->nvol; ++i)
        if (g->vol[i].unit == u && home_car_wing(&g->vol[i])) side = g->vol[i].x0 + g->vol[i].x1 > m->x0 + m->x1 ? +1 : -1;
    if (!side) side = hash_combine(g->unit[u].seed, 0x1C3A0u) & 1u ? +1 : -1;
    return side;
}
static void col6_insert(const HGraph *g, int mi, int u, HInsert *in) {
    HVol own;
    const HVol *m = home_unit_vol(g, mi, u, &own);
    const int sd = col_side(g, m, u);
    const float W = m->x1 - m->x0, ext = col_ext(g, m, u, sd), xe = sd > 0 ? m->x1 : m->x0;
    const float xi = xe - (float)sd * COL6_TW_F * W, xo = xe + (float)sd * ext;
    memset(in, 0, sizeof(*in));
    in->unit = (int8_t)u; in->vol = (int8_t)mi; in->kind = HI_TOWER; in->design = 6; in->z = m->z0; in->depth = COL6_OUT;
    in->s0 = 0; in->s1 = (uint8_t)(m->storeys > 0 ? m->storeys - 1 : 0);
    in->x0 = fminf(xi, xo); in->x1 = fmaxf(xi, xo);
}
static int col_fits(const HGraph *g, int mi, int u, int dsg) {
    /* (COL3's house is built for it, its jut and its section: building_residential.c's col3_*) */
    if (dsg == 3) return home_jut(g, u) != NULL;
    HVol own;
    const HVol *m = home_unit_vol(g, mi, u, &own);
    /* HM10b3b2: COL5's frame on the house built for it (building_residential.c: its wing, its door): two storeys, its gable
     * under the ridge at COL5_PITCH_MIN at least, its low walls clear of the street's line */
    if (dsg == 5) {
        const HUnit *un = &g->unit[u];
        if (m->storeys < 2 || un->door < 0 || home_col_arch_wing(g, u) < 0) return 0;
        HInsert in;
        memset(&in, 0, sizeof(in));
        const float W = m->x1 - m->x0, fw = fminf(COL5_W_MAX, fmaxf(COL5_W_MIN, COL5_W_F * W));
        in.unit = (int8_t)u; in.vol = (int8_t)mi; in.kind = HI_TOWER; in.design = 5; in.z = m->z0; in.depth = COL5_OUT;
        in.x0 = g->door[un->door].x - 0.5f * fw; in.x1 = in.x0 + fw;
        HColArch A;
        return home_col_arch(g, &in, &A) && A.zf - COL5_WALL_PAST >= home_yard(g->region)->proj + 0.1f;
    }
    /* HM10b3b3: COL6's on the house built for it (building_residential.c: side-gabled, its door between the door's beam and the tower,
     * five bays):
     * the insert as place_col lays it */
    if (dsg == 6) {
        HInsert in;
        col6_insert(g, mi, u, &in);
        HColPylon P;
        return home_col_pylon(g, &in, &P) && P.gx0 >= g->unit[u].x0 - HEPS && P.gx1 <= g->unit[u].x1 + HEPS;
    }
    /* HM10b3b1: COL4's room as place_col lays it: two storeys, its side yard (the room and its band past the end wall, inside
     * the plot), its front yard (clear of the street's line), at least 3 m across between the end and the door */
    if (dsg == 4) {
        const HUnit *un = &g->unit[u];
        if (m->storeys < 2 || un->door < 0) return 0;
        const int sd = home_col_sun_side(g, mi, u);
        const float xw = sd > 0 ? m->x1 : m->x0, xb = xw + (float)sd * (COL4_PAST + COL4_BAND_OUT);
        if (sd > 0 ? xb > un->x1 - 0.3f : xb < un->x0 + 0.3f) return 0;
        if (m->z0 - COL4_OUT - COL4_BAND_OUT < home_yard(g->region)->proj + 0.1f) return 0;
        return (float)sd * (xw + (float)sd * COL4_PAST - (g->door[un->door].x + (float)sd * COL4_DOOR)) >= 3.0f;
    }
    const float W = m->x1 - m->x0;
    const float tw = fminf(COL2_W_MAX, fmaxf(COL2_W_MIN, COL2_W_F * W));
    if (m->z0 - COL2_OUT < home_yard(g->region)->proj + 0.1f) return 0;
    /* (kept to the panel's proportion, within the lab's tolerance: a narrow main's least tower would be half its front) */
    if (tw > 0.31f * W + 0.01f) return 0;
    float lo = m->x1, hi = m->x0;   /* (the ground's taken span along the front) */
    for (int i = 0; i < g->nvol; ++i) {
        const HVol *v = &g->vol[i];
        if (v->role != HV_PORCH || v->unit != u || v->z0 > m->z0 - 0.01f || v->y0 > 0.01f) continue;
        lo = fminf(lo, v->x0); hi = fmaxf(hi, v->x1);
    }
    float ax0, ax1, aout;
    if (door_approach(g, m, u, &ax0, &ax1, &aout)) { lo = fminf(lo, ax0); hi = fmaxf(hi, ax1); }
    if (hi < lo) return 1;
    const float ext = fminf(COL_EXT_MAX, m->overhang + 0.1f);
    return m->x1 + ext - hi >= tw + 0.1f || lo - (m->x0 - ext) >= tw + 0.1f;
}

static void draw_plans(HGraph *g, int mi) {
    memset(g->insPlan, 0, sizeof(g->insPlan));
    if (!home_retrofit_style(g->style)) return;
    const IStyle *S = &IST[g->style];
    /* HM10b2a: a style whose owners draw designs (home_design.c, HUnit.design, drawn with the graph: the harness's forced one
     * too): a built design builds itself, no kinds; one not built yet stands in as its table's kinds where they fit (as the
     * harness's always has); the rest none (the generic draw retires on the style) */
    /* (HM10b3a: the colonial's detached houses alone: its terraced and semi-detached rows keep the generic draw; its built 2 and
     * 3 are the design's own tower, placed by it: place_col) */
    /* (HM10b4a1: and the craftsman's detached houses, its built 2 the design's own box, placed by it: place_cr2) */
    if (home_design_drawn(g->style) && ((g->style != HS_BUILDERCOLONIAL && g->style != HS_CRAFTSMAN) || g->arch == HOME_DETACHED)) {
        for (int u = 0; u < g->nunit; ++u) {
            int dn = g->unit[u].design;
            const int d0 = dn;   /* (HM10b3b3: the design its house was built for) */
            /* (HM10b3a: the colonial's 2 or 3 where its tower has no room: the owner draws again among 4-6, three in five still
             * retrofitted; under the harness's forcing the house as built, so it finds the houses the city builds them on) */
            if (g->style == HS_BUILDERCOLONIAL && (dn == 2 || dn == 3) && !col_fits(g, mi, u, dn)) {
                dn = home_design_forced(g->style) ? 0 : 4 + (int)(hash_float(hash_combine(g->unit[u].seed, 0x1C2A2u)) * 3.0f) % 3;
                if (dn == 5) dn = 6;   /* (HM10b3b2: 5's body is its house's, built for it: not drawn late) */
                g->unit[u].design = (uint8_t)dn;
            }
            /* (HM10b3b1: COL4's room where its side yard, its front yard or its storeys won't take it: 5 or 6, as 2's and 3's) */
            if (g->style == HS_BUILDERCOLONIAL && dn == 4 && !col_fits(g, mi, u, dn)) {
                dn = home_design_forced(g->style) ? 0 : 6;   /* (HM10b3b2: not 5, its house built for it) */
                g->unit[u].design = (uint8_t)dn;
            }
            /* (HM10b3b2: COL5's where its frame won't stand on the house built for it: 6) */
            if (g->style == HS_BUILDERCOLONIAL && dn == 5 && !col_fits(g, mi, u, dn)) {
                dn = home_design_forced(g->style) ? 0 : 6;
                g->unit[u].design = (uint8_t)dn;
            }
            /* (HM10b3b3: COL6's body is its house's (side-gabled, its door beside the tower, no portico): an owner sent to 6 here, on
             * a house built for another design, keeps 6 and places nothing yet, and building_residential.c draws the house
             * again for it (home_build_at: col_redraw); on the house built for 6, where its tower and porch won't stand, the
             * house as built (drawn again too)) */
            if (g->style == HS_BUILDERCOLONIAL && dn == 6 && d0 != 6 && !home_design_forced(g->style)) {
                g->insPlan[u] = 0;
                continue;
            }
            if (g->style == HS_BUILDERCOLONIAL && dn == 6 && !col_fits(g, mi, u, dn)) {
                dn = 0;
                g->unit[u].design = 0;
            }
            const HDesign *Du = dn ? home_design(g->style, dn) : NULL;
            if (Du && g->style == HS_BUILDERCOLONIAL && dn >= 2 && dn <= 6 && home_design_built(g->style, dn)) {
                g->insPlan[u] = (uint16_t)(1u << HI_TOWER);
                continue;
            }
            /* (HM10b4a1: the craftsman's 2 its box, on the house built for it; a house not built for it (its block refused: the
             * owner drew again) none) */
            if (Du && g->style == HS_CRAFTSMAN && dn == 2) {
                g->insPlan[u] = home_cr2_side(g, u) ? (uint16_t)(1u << HI_BOX) : 0;
                continue;
            }
            /* (HM10b4a2: and its 6, its box on the house built for it) */
            if (Du && g->style == HS_CRAFTSMAN && dn == 6) {
                g->insPlan[u] = home_cr6_side(g, u) ? (uint16_t)(1u << HI_BOX) : 0;
                continue;
            }
            /* (HM10b4b: and its 3, its block on the house built for it) */
            if (Du && g->style == HS_CRAFTSMAN && dn == 3) {
                g->insPlan[u] = home_cr3_side(g, u) ? (uint16_t)(1u << HI_BOX) : 0;
                continue;
            }
            /* (HM10b4b: and its 4, its room on the house built for it) */
            if (Du && g->style == HS_CRAFTSMAN && dn == 4) {
                g->insPlan[u] = home_cr4_side(g, u) ? (uint16_t)(1u << HI_BOX) : 0;
                continue;
            }
            /* (and its 5, its bay on the house built for it) */
            if (Du && g->style == HS_CRAFTSMAN && dn == 5) {
                g->insPlan[u] = home_cr5_side(g, u) ? (uint16_t)(1u << HI_BOX) : 0;
                continue;
            }
            if (!Du || home_design_built(g->style, dn)) continue;
            HVol own;
            const HVol *m = home_unit_vol(g, mi, u, &own);
            const int bay = unit_bay(g, u, m);
            uint16_t plan = 0;
            for (int k = 0; k < HI_COUNT; ++k)
                if ((Du->kinds >> k & 1u) && feasible(g, k, m, bay, m->z0, mi, u)) plan |= (uint16_t)(1u << k);
            g->insPlan[u] = plan;
        }
        return;
    }
    /* HM10b0: a design forced (the harness's): every unit its stand-in's kinds where they fit, nothing else (panel 1's none) */
    const HDesign *D = home_design_forced(g->style);
    if (D) {
        for (int u = 0; u < g->nunit; ++u) {
            HVol own;
            const HVol *m = home_unit_vol(g, mi, u, &own);
            const int bay = unit_bay(g, u, m);
            uint16_t plan = 0;
            for (int k = 0; k < HI_COUNT; ++k)
                if ((D->kinds >> k & 1u) && feasible(g, k, m, bay, m->z0, mi, u)) plan |= (uint16_t)(1u << k);
            /* (the craftsman's upper box on a house whose upper rooms are in its roof: a box dormer, as drawn below) */
            if (g->style == HS_CRAFTSMAN && (D->kinds >> HI_BOX & 1u) && !(plan >> HI_BOX & 1u) && feasible(g, HI_ROOFROOM, m, bay, m->z0, mi, u))
                plan |= (uint16_t)(1u << HI_ROOFROOM);
            g->insPlan[u] = plan;
        }
        return;
    }
    for (int u = 0; u < g->nunit; ++u) {
        const uint32_t h = hash_combine(g->unit[u].seed, 0x1C2A0u);
        if (hf(h, 1u) >= 0.6f) continue;
        HVol own;
        const HVol *m = home_unit_vol(g, mi, u, &own);
        const int bay = unit_bay(g, u, m);
        float w[HI_COUNT];
        for (int k = 0; k < HI_COUNT; ++k) w[k] = feasible(g, k, m, bay, m->z0, mi, u) ? S->kind[k] : 0.0f;
        /* HM5n3b1 (call 3): the craftsman's upper box on a house whose upper rooms are in its roof is a box dormer (a roof room
         * of the box's makes: through the street slope, or a side slope, HM5n3b2's) */
        if (g->style == HS_CRAFTSMAN && w[HI_BOX] <= 0.0f && w[HI_ROOFROOM] > 0.0f) w[HI_ROOFROOM] += S->kind[HI_BOX];
        const int k1 = pick_w(w, HI_COUNT, hf(h, 2u));
        if (k1 < 0) continue;
        uint16_t plan = (uint16_t)(1u << k1);
        if (hf(h, 3u) < 0.3f) {
            w[k1] = 0.0f;
            const int k2 = pick_w(w, HI_COUNT, hf(h, 4u));
            if (k2 >= 0) plan |= (uint16_t)(1u << k2);
        }
        g->insPlan[u] = plan;
    }
}

/* What stands in the way of insertion in, cleared: the bay it takes the place of; a door canopy under a hung one at the
 * first floor that covers the door (its soffit shelters it); the unit's balconies on its storeys (taken in). */
static int clear_members(HGraph *g, const HInsert *in, BLog *log) {
    int took = 0;
    HMember M[HG_MAX_MEMBERS];
    /* HM5c2c1: a stair's landing over the door shelters it: the canopy there goes (HM5c2a's boxes' way) */
    const int du = in->unit >= 0 && in->unit < g->nunit ? g->unit[in->unit].door : -1;
    if (du >= 0 && stair_over_door(in, &g->door[du]))
        for (int i = g->nvol - 1; i >= 0; --i) {
            const HVol *v = &g->vol[i];
            if (v->role != HV_PORCH || v->kind != HP_CANOPY || v->unit != in->unit) continue;
            if (!overlap(v->x0, v->x1, g->door[du].x - 0.5f * g->door[du].width, g->door[du].x + 0.5f * g->door[du].width, 0.0f)) continue;
            home_repair(g, log, "insert", "unit %d: the stair's landing over its door is its canopy", in->unit);
            home_drop_vol(g, i);
        }
    for (int pass = 0; pass < 2; ++pass) {
        /* (the windows move when a balcony goes: French ones become a storey's own, so the members are drawn again) */
        const int n = home_insert_members(g, in, M, HG_MAX_MEMBERS);
        for (int i = g->nbalc - 1; i >= 0 && in->wall == HIW_FRONT; --i) {
            const HBalcony *bc = &g->balc[i];
            if (bc->unit != in->unit || home_balcony_carved(bc->kind)) continue;
            const float fl = home_balcony_floor(g, bc);
            int hit = 0;
            for (int k = 0; k < n && !hit; ++k) hit = member_meets(&M[k], bc->x0 - 0.05f, bc->x1 + 0.05f, fl - BALC_SLAB - 0.05f, fl + 1.15f, -0.01f, bc->depth + 0.05f);
            if (!hit) continue;
            home_repair(g, log, "insert", "unit %d storey %d: its %s given up to the %s", in->unit, bc->storey, home_balcony_name(bc->kind), home_insert_name(in->kind));
            for (int k = i; k + 1 < g->nbalc; ++k) g->balc[k] = g->balc[k + 1];
            g->nbalc--;
            took++;
        }
    }
    const int n = home_insert_members(g, in, M, HG_MAX_MEMBERS);
    for (int i = g->nsite - 1; i >= 0; --i) {
        const HSite *t = &g->site[i];
        if (t->kind != HE_TREE) continue;
        int hit = 0;
        for (int k = 0; k < n && !hit; ++k) {
            float a0, a1, y0, y1, d0, d1, x0, x1, z0, z1;
            member_bounds(&M[k], &a0, &a1, &y0, &y1, &d0, &d1);
            ins_box(in, a0, a1, d0, d1, &x0, &x1, &z0, &z1);
            hit = y0 < 0.05f && overlap(t->x0, t->x1, x0, x1, 0.0f) && overlap(t->z0, t->z1, z0, z1, 0.0f);
        }
        if (!hit) continue;
        home_repair(g, log, "insert", "unit %d: a tree's place under its %s given up", in->unit, home_insert_name(in->kind));
        for (int k = i; k + 1 < g->nsite; ++k) g->site[k] = g->site[k + 1];
        g->nsite--;
        for (int k = 0; k < g->ndoor; ++k) if (g->door[k].path > i) g->door[k].path--;
    }
    return took;
}

static int clear_for(HGraph *g, const HInsert *in, int bay, BLog *log) {
    if (home_insert_membered(in)) return clear_members(g, in, log);
    int took = 0;
    if (bay >= 0) {
        home_repair(g, log, "insert", "unit %d: its bay rebuilt as a %s %s", in->unit, home_insert_face_name(in->face), home_insert_name(in->kind));
        home_drop_vol(g, bay);
    }
    /* a tree's place (HM7 decides which hold one) where a grounded one now stands */
    for (int i = g->nsite - 1; i >= 0 && in->s0 == 0; --i) {
        const HSite *t = &g->site[i];
        if (t->kind != HE_TREE || !overlap(t->x0, t->x1, in->x0, in->x1, 0.0f) || !overlap(t->z0, t->z1, in->z - in->depth, in->z, 0.0f)) continue;
        home_repair(g, log, "insert", "unit %d: a tree's place under its %s given up", in->unit, home_insert_name(in->kind));
        for (int k = i; k + 1 < g->nsite; ++k) g->site[k] = g->site[k + 1];
        g->nsite--;
        for (int k = 0; k < g->ndoor; ++k) if (g->door[k].path > i) g->door[k].path--;
    }
    float y0, y1;
    home_insert_span(g, in, &y0, &y1);
    const HDoor *d = g->unit[in->unit].door >= 0 ? &g->door[g->unit[in->unit].door] : NULL;
    const int covers = d && in->s0 == 1 && in->depth >= 0.6f && fabsf(d->z - in->z) < HEPS && g->style != HS_BUILDERCOLONIAL &&
                       d->x - 0.5f * d->width >= in->x0 + 0.05f && d->x + 0.5f * d->width <= in->x1 - 0.05f;
    for (int i = g->nvol - 1; i >= 0 && in->s0 > 0; --i) {
        const HVol *v = &g->vol[i];
        if (v->role != HV_PORCH || v->kind != HP_CANOPY || v->unit != in->unit || !covers) continue;
        if (!overlap(v->x0, v->x1, in->x0, in->x1, 0.2f) || v->top <= y0 - 0.15f) continue;
        home_repair(g, log, "insert", "unit %d: the %s over its door is its canopy", in->unit, home_insert_name(in->kind));
        home_drop_vol(g, i);
    }
    for (int i = g->nbalc - 1; i >= 0; --i) {
        const HBalcony *bc = &g->balc[i];
        if (bc->unit != in->unit || bc->storey < in->s0 || bc->storey > in->s1 || !overlap(bc->x0, bc->x1, in->x0, in->x1, 0.2f)) continue;
        /* (HM5b2b: never the villa's pointed loggia over its door, its sheet's great arch: the insertion's rules then refuse it) */
        if (bc->kind == HBK_LOGGIA && bc->arch && home_pointed(g)) continue;
        home_repair(g, log, "insert", "unit %d storey %d: its %s taken into the %s", in->unit, bc->storey, home_balcony_name(bc->kind), home_insert_name(in->kind));
        for (int k = i; k + 1 < g->nbalc; ++k) g->balc[k] = g->balc[k + 1];
        g->nbalc--;
        took++;
    }
    return took;
}

/* Adds insertion in (taking bay's place if bay >= 0) if, with what stands in its way cleared, it keeps the rules; a dry try
 * (log NULL) logs nothing. */
/* why: the first candidate's fault is kept there, for the repair that leaves one off */
static int try_add(HGraph *g, HInsert in, int bay, BLog *log, const char **why) {
    if (g->nins >= HG_MAX_INS) return 0;
    HGraph *t = (HGraph *)malloc(sizeof(HGraph));
    if (!t) abort();
    *t = *g;
    clear_for(t, &in, bay, NULL);
    in.vol = (int8_t)main_vol(t);
    t->ins[t->nins++] = in;
    const char *f = ins_fault(t, &t->ins[t->nins - 1], t->nins - 1);
    /* HM5c2c1: a stair's door takes a window, so the unit's insertions laid out by its windows are checked again */
    for (int i = 0; i + 1 < t->nins && !f && in.kind == HI_STAIRS; ++i)
        if (t->ins[i].unit == in.unit) f = ins_fault(t, &t->ins[i], i);
    free(t);
    if (f) {
        if (!*why) *why = f;
        return 0;
    }
    in.took = (uint8_t)clear_for(g, &in, bay, log);
    g->ins[g->nins++] = in;
    return 1;
}

/* HM5d2: a tenement close's two bays are wider than their window columns, so an insertion laid out by the columns reaches
 * over one: on a tenement, the largest piece of x0..x1 that keeps `pad` off the unit's bays (the rules' 0.2 m over one hung,
 * 0.05 by a member or a grounded one, and a margin); 0 where less than `least` is left. Every other style's span is its own. */
int home_ins_clear_bays(const HGraph *g, int u, float *x0, float *x1, float pad, float least) {
    if (g->style != HS_TENEMENT) return 1;
    float lo = *x0, hi = *x1;
    for (int pass = 0; pass < 2; ++pass)   /* (twice: a cut may bring the other bay into reach) */
        for (int i = 0; i < g->nvol; ++i) {
            const HVol *v = &g->vol[i];
            if (v->role != HV_BAY || v->unit != u || !overlap(v->x0, v->x1, lo, hi, pad)) continue;
            if (v->x0 - pad - lo >= hi - (v->x1 + pad)) hi = fminf(hi, v->x0 - pad);
            else lo = fmaxf(lo, v->x1 + pad);
        }
    if (hi - lo < least) return 0;
    *x0 = lo; *x1 = hi;
    return 1;
}
static int clear_of_bays(const HGraph *g, int u, float *x0, float *x1, float pad, float least) { return home_ins_clear_bays(g, u, x0, x1, pad, least); }

static void span_x(HInsert *in, float s0, float bw, int first, int span, float a, float b) {
    in->x0 = fmaxf(a + INS_PARTY, s0 + (float)first * bw + 0.2f);
    in->x1 = fminf(b - INS_PARTY, s0 + (float)(first + span) * bw - 0.2f);
}

static int bay_order(int nb, int first, int span, int *out);

/* A unit's box or rounded bay: in place of its bay (on the ground) where it has one, else hung across a bay or two of its
 * front from the first floor (the second, a time in four, on a taller house); the bays nearest the drawn ones and fewer
 * storeys tried before it is left off. */
/* HM10b4a1: the craftsman's design 2's box (home_cr_add), on the house built for it: its block's end, in precast panels (H_CONCRETE:
 * pale cream, buff, warm and cool greys) */
uint8_t home_cr2_precast(const HGraph *g, int u) {
    static const uint8_t CONC[4] = { 0, 3, 1, 2 };
    return (uint8_t)(CONC[hash_combine(g->unit[u].seed, 0x1C4B0u) & 3u] | HWC_PRECAST);
}
static void place_cr2(HGraph *g, int mi, int u, BLog *log) {
    HInsert in;
    memset(&in, 0, sizeof(in));
    in.unit = (int8_t)u; in.vol = (int8_t)mi; in.kind = HI_BOX; in.design = 2; in.face = HIF_CONCRETE; in.fin = HW_CONCRETE;
    in.col = (uint8_t)(home_cr2_precast(g, u) & 7u);
    in.s0 = in.s1 = 1;
    in.z = g->vol[mi].z0; in.depth = CR2_OUT;
    HCrAdd A;
    if (!home_cr_add(g, &in, &A)) { home_repair(g, log, "design", "unit %d: no design 2's block, no box", u); return; }
    in.x0 = fminf(A.xi, A.xe); in.x1 = fmaxf(A.xi, A.xe);
    const char *why = NULL;
    if (try_add(g, in, -1, log, &why)) {
        blog_printf(log, "  design 2's box %.2f m (%.2f of the front) at the %s end, its soffit %.2f m\n", in.x1 - in.x0, (in.x1 - in.x0) / A.W, A.o > 0.0f ? "+x" : "-x", A.bs);
        return;
    }
    home_repair(g, log, "design", "unit %d: design 2's box refused (%s)", u, why ? why : "?");
}

/* HM10b4a2: the craftsman's design 6's box (home_cr6), on the house built for it: at the annexe's end, in its precast */
static void place_cr6(HGraph *g, int mi, int u, BLog *log) {
    HInsert in;
    memset(&in, 0, sizeof(in));
    in.unit = (int8_t)u; in.vol = (int8_t)mi; in.kind = HI_BOX; in.design = 6; in.face = HIF_CONCRETE; in.fin = HW_CONCRETE;
    in.col = (uint8_t)(home_cr6_precast(g, u) & 7u);
    in.s0 = in.s1 = 1;
    in.z = g->vol[mi].z0;
    HCr6 A;
    if (!home_cr6(g, &in, &A)) { home_repair(g, log, "design", "unit %d: not the house for design 6, no box", u); return; }
    in.depth = A.z0 - A.zf;
    in.x0 = fminf(A.xi, A.xo); in.x1 = fmaxf(A.xi, A.xo);
    const char *why = NULL;
    if (try_add(g, in, -1, log, &why)) {
        blog_printf(log, "  design 6's box %.2f m (%.2f of the front) at the %s end, its soffit %.2f m\n", in.x1 - in.x0, (in.x1 - in.x0) / A.W, A.o > 0.0f ? "+x" : "-x", A.bs);
        return;
    }
    home_repair(g, log, "design", "unit %d: design 6's box refused (%s)", u, why ? why : "?");
}

/* HM10b4b: the craftsman's design 3's block (home_cr3), on the house built for it: at the main's end the veranda stops short of,
 * in its precast */
static void place_cr3(HGraph *g, int mi, int u, BLog *log) {
    HInsert in;
    memset(&in, 0, sizeof(in));
    in.unit = (int8_t)u; in.vol = (int8_t)mi; in.kind = HI_BOX; in.design = 3; in.face = HIF_CONCRETE; in.fin = HW_CONCRETE;
    in.col = (uint8_t)(home_cr3_precast(g, u) & 7u);
    in.s0 = 0; in.s1 = 1;
    in.z = g->vol[mi].z0;
    HCr3 A;
    if (!home_cr3(g, &in, &A)) { home_repair(g, log, "design", "unit %d: not the house for design 3, no block", u); return; }
    in.depth = CR3_PROUD;
    in.x0 = fminf(A.xb, A.xe); in.x1 = fmaxf(A.xb, A.xe);
    const char *why = NULL;
    if (try_add(g, in, -1, log, &why)) {
        blog_printf(log, "  design 3's block %.2f m (%.2f of the front) at the %s end, its top %.2f m (%.2f under the apex)\n", in.x1 - in.x0, (in.x1 - in.x0) / A.W, A.o > 0.0f ? "+x" : "-x", A.top, A.apex - A.top);
        return;
    }
    home_repair(g, log, "design", "unit %d: design 3's block refused (%s)", u, why ? why : "?");
}

/* HM10b4b: the craftsman's design 4's room (home_cr4), on the house built for it: astride the ridge behind the front gable */
static void place_cr4(HGraph *g, int mi, int u, BLog *log) {
    HInsert in;
    memset(&in, 0, sizeof(in));
    in.unit = (int8_t)u; in.vol = (int8_t)mi; in.kind = HI_BOX; in.design = 4; in.face = HIF_GLASS; in.fin = HW_SIDING;
    in.col = (uint8_t)(home_cr4_precast(g, u) & 7u);
    in.s0 = 1; in.s1 = 1;
    HCr4 A;
    if (!home_cr4(g, &in, &A)) { home_repair(g, log, "design", "unit %d: not the house for design 4, no room", u); return; }
    in.z = A.rz0; in.depth = 0.0f;
    in.x0 = A.rx0; in.x1 = A.rx1;
    const char *why = NULL;
    if (try_add(g, in, -1, log, &why)) {
        blog_printf(log, "  design 4's room %.2f m (%.2f of the front), its top %.2f m (%.2f over the apex), the dormer at the %s end\n", A.rx1 - A.rx0,
                    (A.rx1 - A.rx0) / A.W, A.rtop, A.rtop - A.apex, A.o > 0.0f ? "+x" : "-x");
        return;
    }
    home_repair(g, log, "design", "unit %d: design 4's room refused (%s)", u, why ? why : "?");
}

/* HM10b4b: the craftsman's design 5's bay (home_cr5), on the house built for it: round on the front's corner at the bay's end */
static void place_cr5(HGraph *g, int mi, int u, BLog *log) {
    HInsert in;
    memset(&in, 0, sizeof(in));
    in.unit = (int8_t)u; in.vol = (int8_t)mi; in.kind = HI_BOX; in.design = 5; in.face = HIF_GLASS; in.fin = HW_RUBBLE;
    in.col = 0;
    in.s0 = 0; in.s1 = 0;
    HCr5 A;
    if (!home_cr5(g, &in, &A)) { home_repair(g, log, "design", "unit %d: not the house for design 5, no bay", u); return; }
    in.z = A.z0; in.depth = A.z0 - (A.bcz - CR5_BAY_R);
    in.x0 = fminf(A.xw, A.xe + A.o * CR5_BAY_OUT); in.x1 = fmaxf(A.xw, A.xe + A.o * CR5_BAY_OUT);
    const char *why = NULL;
    if (try_add(g, in, -1, log, &why)) {
        blog_printf(log, "  design 5's bay %.2f m across (%.2f of the front), %.2f m out, its centre %.2f m in front of the wall, at the %s end\n",
                    in.x1 - in.x0, fabsf(A.xe - A.xw) / A.W, in.depth, A.z0 - A.bcz, A.o > 0.0f ? "+x" : "-x");
        return;
    }
    home_repair(g, log, "design", "unit %d: design 5's bay refused (%s)", u, why ? why : "?");
}

static void place(HGraph *g, int mi, int u, int kind, BLog *log) {
    if (g->style == HS_CRAFTSMAN && kind == HI_BOX && home_unit_design(g, u) == 2) { place_cr2(g, mi, u, log); return; }   /* HM10b4a1 */
    if (g->style == HS_CRAFTSMAN && kind == HI_BOX && home_unit_design(g, u) == 3) { place_cr3(g, mi, u, log); return; }   /* HM10b4b */
    if (g->style == HS_CRAFTSMAN && kind == HI_BOX && home_unit_design(g, u) == 4) { place_cr4(g, mi, u, log); return; }
    if (g->style == HS_CRAFTSMAN && kind == HI_BOX && home_unit_design(g, u) == 5) { place_cr5(g, mi, u, log); return; }
    if (g->style == HS_CRAFTSMAN && kind == HI_BOX && home_unit_design(g, u) == 6) { place_cr6(g, mi, u, log); return; }   /* HM10b4a2 */
    const IStyle *S = &IST[g->style];
    Rng r = rng_make(hash_combine(g->unit[u].seed, 0x1C2B0u + (uint32_t)kind));
    HVol own;
    const HVol *m = home_unit_vol(g, mi, u, &own);
    float s0, bw;
    const int nb = home_front_bays(g, mi, u, &s0, &bw);
    if (nb <= 0) return;
    const float a = s0, b = s0 + bw * (float)nb;
    HFinish fin;
    home_finish(g, u, &fin);
    HInsert in;
    memset(&in, 0, sizeof(in));
    const char *why = NULL;
    in.unit = (int8_t)u; in.vol = (int8_t)mi; in.kind = (uint8_t)kind; in.z = m->z0;
    /* the make */
    const HDesign *D = home_design_forced(g->style);   /* (HM10b0: the harness's design forced) */
    int face = kind == HI_BOX ? pick_w(S->face, HIF_COUNT, rng_float(&r)) : HIF_CONCRETE;
    if (D && kind == HI_BOX && D->face >= 0) face = D->face;
    in.face = (uint8_t)(face < 0 ? HIF_CONCRETE : face);
    in.cage = (uint8_t)(in.face == HIF_GLASS && rng_float(&r) < S->cage);
    in.screen = (uint8_t)(rng_float(&r) < 0.35f);
    static const uint8_t STEEL[4] = { 2, 4, 4, 5 };   /* black, grey, bronze (house_palette.glsl H_TRIM) */
    switch (in.face) {
    case HIF_GLASS: in.fin = HW_CONCRETE; in.col = STEEL[(int)(rng_float(&r) * 4.0f) & 3]; break;
    case HIF_CONTAINER: in.fin = HW_BLOCK; in.col = (uint8_t)((int)(rng_float(&r) * 6.0f) % 6); break;
    default:
        /* concrete, or (a rounded bay half the time) the house's own render repainted with it */
        if (kind == HI_ROUND && fin.wall == HW_RENDER && rng_float(&r) < 0.5f) { in.fin = HW_RENDER; in.col = fin.wallCol; }
        else { in.fin = HW_CONCRETE; in.col = (uint8_t)((int)(rng_float(&r) * 8.0f) & 7); }
        break;
    }
    /* HM5n3b1: the mid-century's rounded bay in rubble (its panel 5), the craftsman's in its basement's stone a time in two */
    if (kind == HI_ROUND && (g->style == HS_MIDCENTURY || (g->style == HS_CRAFTSMAN && (hf(g->unit[u].seed, 0x1C2F1u) < 0.5f || (D && (D->flags & HDF_RUBBLE)))))) {
        in.fin = HW_RUBBLE;
        in.col = fin.stack == HW_RUBBLE ? fin.stackCol : fin.zoneFin == HW_RUBBLE ? fin.zoneCol : 0;
    }
    /* Japan's box clad in hexagonal panels (HM5c2b; the sheet's panel 4): grey concrete, its joints hexagons */
    if (kind == HI_HEX) { in.shape = HIS_HEXCLAD; in.col = (uint8_t)((rng_float(&r) < 0.5f ? 4 : 2) | 0x10); }
    const float depthR = rng_float(&r), roundR = rng_range(&r, 0.75f, 1.0f), upR = rng_float(&r), tallR = rng_float(&r);
    int first = (int)(rng_float(&r) * (float)nb);
    const int wide = rng_float(&r) < 0.35f;
    const int bay = unit_bay(g, u, m);
    /* on the ground in the bay's place: a rounded bay most times, a glass or concrete box's (the inter-war and brownstone
     * sheets' boxes for bays) */
    const int hungOnly = D && (D->flags & HDF_HUNG);
    if (bay >= 0 && (kind == HI_ROUND ? rng_float(&r) < 0.85f : (in.face == HIF_GLASS || in.face == HIF_CONCRETE) && rng_float(&r) < 0.6f) && !hungOnly) {
        const HVol *v = &g->vol[bay];
        const float most = m->z0 - home_yard(g->region)->proj;
        HInsert t = in;
        t.s0 = 0;
        const int s1top = (v->storeys < m->storeys ? v->storeys : m->storeys) - 1 + (v->storeys < m->storeys && tallR < 0.3f);   /* a storey over the bay's */
        /* wider and deeper than the bay it replaces (the inter-war sheet's rounded fronts), never over the door; else the bay's own */
        const HDoor *dr = g->unit[u].door >= 0 ? &g->door[g->unit[u].door] : NULL;
        for (int grow = 1; grow >= 0; --grow) {
            const float wd = grow ? 0.3f + 0.4f * depthR : 0.0f;
            t.x0 = fmaxf(v->x0 - wd, a + INS_PARTY); t.x1 = fminf(v->x1 + wd, b - INS_PARTY);
            if (dr && grow) {
                const float d0 = dr->x - 0.5f * dr->width - 0.35f, d1 = dr->x + 0.5f * dr->width + 0.35f;
                if (v->x1 <= d0 + 0.35f) t.x1 = fminf(t.x1, fmaxf(v->x1, d0));
                if (v->x0 >= d1 - 0.35f) t.x0 = fmaxf(t.x0, fminf(v->x0, d1));
            }
            t.depth = fminf(fmaxf(v->z1 - v->z0, 0.8f) + (grow ? 0.2f + 0.3f * depthR : 0.0f), most);
            t.r = fminf(t.depth, 0.5f * (t.x1 - t.x0)) * roundR;
            for (int s1 = s1top; s1 >= 0; --s1) {
                t.s1 = (uint8_t)s1;
                if (try_add(g, t, bay, log, &why)) return;
            }
        }
    }
    if (na5(g->style) && bay < 0 && !hung_room(g, m) && !hungOnly) {
        /* HM5n3b1 (call 3, 2026-12-01): a one-storey North American house's on the ground in a front bay's place, the room
         * behind pushed out into it; the craftsman's box is an upper room, a dormer through a side slope (HM5n3b2 builds it) */
        const float most = m->z0 - home_yard(g->region)->proj;
        static const float GD0[HIF_COUNT] = { 0.9f, 0.9f, 0.9f, 1.1f }, GD1[HIF_COUNT] = { 1.5f, 1.4f, 1.4f, 1.6f };
        in.s0 = in.s1 = 0;
        in.depth = fminf(kind == HI_ROUND ? 1.0f + 0.6f * depthR : GD0[in.face] + (GD1[in.face] - GD0[in.face]) * depthR, most);
        int order[16];
        for (int span = wide && nb >= 3 ? 2 : 1; span >= 1 && in.depth >= 0.9f - HEPS; --span) {
            const int no = bay_order(nb, first + span > nb ? nb - span : first, span, order);
            for (int o = 0; o < no; ++o) {
                HInsert t = in;
                span_x(&t, s0, bw, order[o], span, a, b);
                if (t.x1 - t.x0 < 1.2f || !ground_free(g, m, u, t.x0, t.x1)) continue;
                t.r = fminf(t.depth, 0.5f * (t.x1 - t.x0)) * roundR;
                if (try_add(g, t, -1, log, &why)) return;
            }
        }
        home_repair(g, log, "insert", "unit %d: no bay of its front free on the ground for a %s (%s), left off", u, home_insert_name(kind), why ? why : "?");
        return;
    }
    if (m->storeys < 2) { home_repair(g, log, "insert", "unit %d: no storey to hang its %s from, left off", u, home_insert_name(kind)); return; }
    /* hung */
    int span = wide && nb >= 3 ? 2 : 1;
    if (in.face == HIF_CONTAINER && bw < 2.4f && nb >= 2) span = 2;
    if (span > nb) span = nb;
    if (first + span > nb) first = nb - span;
    in.s0 = (uint8_t)(m->storeys >= 3 && upR < 0.25f ? 2 : 1);
    int ns = in.face == HIF_CONTAINER ? 1 : 1 + (tallR < (in.face == HIF_GLASS ? 0.6f : 0.5f)) + (in.face == HIF_GLASS && tallR < 0.25f);
    if (kind == HI_ROUND) ns = 1 + (tallR < 0.5f);
    in.s1 = (uint8_t)(in.s0 + ns - 1 < m->storeys - 1 ? in.s0 + ns - 1 : m->storeys - 1);
    static const float D0[HIF_COUNT] = { 0.9f, 0.8f, 0.9f, 1.1f }, D1[HIF_COUNT] = { 1.5f, 1.3f, 1.4f, 1.6f };
    in.depth = kind == HI_ROUND ? 0.9f + 0.6f * depthR : D0[in.face] + (D1[in.face] - D0[in.face]) * depthR;
    /* HM10: the craftsman's framed box a room deep (its sheet's 2, 6), its pergola over the front of its top */
    if (g->style == HS_CRAFTSMAN && kind == HI_BOX && in.face == HIF_GLASS) in.depth = 1.6f + 0.6f * depthR;
    in.depth = fminf(in.depth, in.z - reach_min(g));
    /* bays without a balcony first; a balcony is taken in only where no free bay will do */
    for (int pass = 0; pass < 2; ++pass)
        for (int s1 = in.s1; s1 >= in.s0; --s1)
            for (int dist = 0; dist < nb; ++dist)
                for (int sgn = -1; sgn <= 1; sgn += 2) {
                    if (dist == 0 && sgn > 0) continue;
                    const int f = first + sgn * dist;
                    if (f < 0 || f + span > nb) continue;
                    HInsert t = in;
                    t.s1 = (uint8_t)s1;
                    span_x(&t, s0, bw, f, span, a, b);
                    if (!clear_of_bays(g, u, &t.x0, &t.x1, 0.25f, 1.2f)) continue;   /* (HM5d2) */
                    t.r = fminf(t.depth, 0.5f * (t.x1 - t.x0)) * roundR;
                    int taken = 0;
                    for (int i = 0; i < g->nbalc && !pass; ++i) {
                        const HBalcony *bc = &g->balc[i];
                        taken |= bc->unit == u && bc->storey >= t.s0 && bc->storey <= t.s1 && overlap(bc->x0, bc->x1, t.x0, t.x1, 0.2f);
                    }
                    if (!taken && try_add(g, t, -1, log, &why)) return;
                }
    home_repair(g, log, "insert", "unit %d: no room on its front for a %s %s (%s), left off", u, home_insert_face_name(in.face), home_insert_name(kind), why ? why : "?");
}

/* ---------------------------------------------------------------------------
 * HM5c2b: placing frames, fins, hexagons and screen strips
 * ------------------------------------------------------------------------- */

/* Each style's forms, from its sheet's panels (the plan's "HM5c2b"). */
static int frame_shape(int style, float r) {
    static const float W[HS_COUNT][6] = {
        /*                portal chamfer lean  zigzag apex  arch */
        /* HM5n3b1, North America */
        [HS_CRAFTSMAN]       = { 0.0f, 0.3f, 0.7f, 0.0f, 0.0f, 0.0f },    /* 3: an angled frame */
        [HS_MIDCENTURY]      = { 0.2f, 0.0f, 0.8f, 0.0f, 0.0f, 0.0f },    /* 2, 6: angled frames filled with breeze blocks */
        [HS_BUILDERCOLONIAL] = { 0.0f, 0.3f, 0.25f, 0.0f, 0.0f, 0.45f },  /* 5 an arch round the door; 6 a portal over the portico */
        [HS_SPANISH]         = { 0.0f, 0.0f, 0.55f, 0.0f, 0.0f, 0.45f },  /* 3 angled frames; 6 an arch round the door */
        [HS_TRIPLEDECKER]    = { 0.0f, 0.3f, 0.7f, 0.0f, 0.0f, 0.0f },    /* 4: an angled frame round the porch stack */
        [HS_POSTWAR]    = { 0.4f, 0.6f, 0.0f, 0.0f, 0.0f },   /* 5: frames round the bays, their corners cut */
        [HS_INTERWAR]   = { 0.0f, 0.5f, 0.5f, 0.0f, 0.0f },   /* 5: faceted aprons */
        [HS_ROWHOUSE]   = { 0.0f, 0.0f, 0.0f, 0.8f, 0.2f },   /* 3: the zigzag's N */
        [HS_SEU_VILLA]  = { 0.3f, 0.0f, 0.7f, 0.0f, 0.0f },   /* 5: an inclined frame */
        [HS_CHINA]      = { 0.5f, 0.0f, 0.5f, 0.0f, 0.0f },
        [HS_LINKHOUSE]  = { 0.5f, 0.0f, 0.5f, 0.0f, 0.0f },   /* 3: a portal, one leg raked */
        [HS_BUNGALOW]   = { 0.0f, 0.4f, 0.6f, 0.0f, 0.0f },   /* 3: an angled car porch frame */
        [HS_MENA_VILLA] = { 0.3f, 0.0f, 0.5f, 0.0f, 0.2f },   /* 5, 6: an iwan frame, an angled one */
        [HS_COURTYARD]  = { 0.6f, 0.0f, 0.4f, 0.0f, 0.0f },
        [HS_WALLED]     = { 0.0f, 0.0f, 0.3f, 0.3f, 0.4f },   /* 5: frames, Z and triangle */
        [HS_SELFBUILT]  = { 0.3f, 0.0f, 0.3f, 0.4f, 0.0f },   /* 3, 6 */
        [HS_COLONIAL]   = { 0.5f, 0.0f, 0.5f, 0.0f, 0.0f },   /* 3: a raked strut; 6 a frame */
        [HS_TENEMENT]   = { 0.5f, 0.5f, 0.0f, 0.0f, 0.0f },   /* 4: a tall frame, square or its corners cut */
    };
    float w[6];
    memcpy(w, W[style], sizeof(w));
    if (w[0] + w[1] + w[2] + w[3] + w[4] + w[5] <= 0.0f) { w[0] = 0.4f; w[2] = 0.3f; w[1] = 0.15f; w[3] = 0.1f; w[4] = 0.05f; }
    const int k = pick_w(w, 6, r);
    return k < 0 ? HIS_PORTAL : k == 5 ? HIS_ARCH : HIS_PORTAL + k;
}
static int fins_shape(int style, float r) {
    switch (style) {
    case HS_CRAFTSMAN: case HS_MIDCENTURY: case HS_TRIPLEDECKER: return HIS_BLADE_SQ;   /* HM5n3b1: slat screens (craftsman 4,
                                                                                         mid-century 4, triple-decker 3) */
    case HS_JAPAN:    return r < 0.5f ? HIS_GRID : r < 0.8f ? HIS_LOUVRE : HIS_BLADE_SQ;   /* 2 the grid, 5 the crown */
    case HS_BUNGALOW: return HIS_BLADE_SQ;                                                /* 6 */
    case HS_WALLED:   return r < 0.5f ? HIS_BLADE : HIS_BLADE_SQ;
    default:          return HIS_BLADE;                                                   /* Georgian 3, townhouse 5 */
    }
}
static int strip_star(int style) {
    return style == HS_GEORGIAN || style == HS_VICTORIAN || style == HS_MENA_VILLA || style == HS_COURTYARD || style == HS_WALLED ||
           style == HS_TENEMENT;   /* (HM5d2: its panels 2 and 6) */
}
/* bare concrete in the sheets' tones: pale, greys, buff; Japan's grey */
static uint8_t member_colour(int style, float r) {
    static const uint8_t PALE[4] = { 0, 3, 0, 1 }, GREY[4] = { 2, 4, 1, 2 }, WARM[4] = { 0, 3, 7, 3 };
    const int k = (int)(r * 4.0f) & 3;
    if (style == HS_JAPAN || style == HS_CHINA || style == HS_KOREA || style == HS_POSTWAR) return GREY[k];
    if (home_style_region(style) == PLAN_REGION_MENA || home_style_region(style) == PLAN_REGION_SSA || home_style_region(style) == PLAN_REGION_SAS) return WARM[k];
    return PALE[k];
}

/* The bays to try, nearest the drawn one first. */
static int bay_order(int nb, int first, int span, int *out) {
    int n = 0;
    for (int dist = 0; dist < nb; ++dist)
        for (int sgn = -1; sgn <= 1; sgn += 2) {
            if (dist == 0 && sgn > 0) continue;
            const int f = first + sgn * dist;
            if (f < 0 || f + span > nb) continue;
            out[n++] = f;
        }
    return n;
}

/* How far out what stands in front of unit u's wall over x0..x1 reaches (a porch, a veranda, a bay, a canopy): a frame or a
 * strip on the ground stands in front of it. 0 if nothing. */
static float front_clear(const HGraph *g, const HVol *m, int u, float x0, float x1) {
    float d = 0.0f;
    for (int i = 0; i < g->nvol; ++i) {
        const HVol *v = &g->vol[i];
        if (v->role <= HV_ROW || (v->role == HV_PORCH && home_porch_recessed(v->kind)) || v->z0 > m->z0 - 0.01f) continue;
        if ((v->unit != u && v->unit != HG_ROW_WIDE) || !overlap(v->x0, v->x1, x0, x1, 0.1f)) continue;
        d = fmaxf(d, m->z0 - v->z0);
    }
    return d;
}

/* The runs of unit u's front a..b clear of its insertions so far (0.45 m off each), longest first. */
static int free_runs(const HGraph *g, int u, float a, float b, float (*out)[2], int max) {
    float cut[HG_MAX_INS][2];
    int nc = 0;
    for (int i = 0; i < g->nins; ++i)
        if (g->ins[i].unit == u) { cut[nc][0] = g->ins[i].x0 - 0.45f; cut[nc][1] = g->ins[i].x1 + 0.45f; nc++; }
    for (int i = 1; i < nc; ++i)
        for (int j = i; j > 0 && cut[j][0] < cut[j - 1][0]; --j) { float t0 = cut[j][0], t1 = cut[j][1]; cut[j][0] = cut[j - 1][0]; cut[j][1] = cut[j - 1][1]; cut[j - 1][0] = t0; cut[j - 1][1] = t1; }
    int n = 0;
    float x = a;
    for (int i = 0; i <= nc && n < max; ++i) {
        const float e = i < nc ? cut[i][0] : b;
        if (fminf(e, b) - x >= 1.0f) { out[n][0] = x; out[n][1] = fminf(e, b); n++; }
        if (i < nc) x = fmaxf(x, cut[i][1]);
    }
    for (int i = 1; i < n; ++i)
        for (int j = i; j > 0 && out[j][1] - out[j][0] > out[j - 1][1] - out[j - 1][0]; --j) { float t0 = out[j][0], t1 = out[j][1]; out[j][0] = out[j - 1][0]; out[j][1] = out[j - 1][1]; out[j - 1][0] = t0; out[j - 1][1] = t1; }
    return n;
}

static void place_m(HGraph *g, int mi, int u, int kind, BLog *log) {
    Rng r = rng_make(hash_combine(g->unit[u].seed, 0x1C2C0u + (uint32_t)kind));
    HVol own;
    const HVol *m = home_unit_vol(g, mi, u, &own);
    float s0, bw;
    const int nb = home_front_bays(g, mi, u, &s0, &bw);
    if (nb <= 0) return;
    const float a = s0, b = s0 + bw * (float)nb;
    HInsert in;
    memset(&in, 0, sizeof(in));
    in.unit = (int8_t)u; in.vol = (int8_t)mi; in.kind = (uint8_t)kind; in.z = m->z0;
    in.face = HIF_CONCRETE; in.fin = HW_CONCRETE;
    in.col = member_colour(g->style, rng_float(&r));
    const HDesign *Dz = home_design_forced(g->style);   /* (HM10b0: the harness's design forced) */
    const int street = home_style_street(g->style), top = m->storeys - 1;
    const float yard = m->z0 - home_yard(g->region)->proj, hung = in.z - reach_min(g);
    const float groundR = rng_float(&r), tallR = rng_float(&r), wideR = rng_float(&r);
    int first = (int)(rng_float(&r) * (float)nb);
    if (first >= nb) first = nb - 1;
    const char *why = NULL;
    int order[16];
    switch (kind) {
    case HI_FRAME: {
        in.shape = (uint8_t)frame_shape(g->style, rng_float(&r));
        if (Dz && Dz->shape >= 0) in.shape = (uint8_t)Dz->shape;
        in.w = rng_range(&r, 0.32f, 0.45f); in.t = rng_range(&r, 0.3f, 0.38f);
        const float D = rng_range(&r, 0.85f, 1.2f);
        in.lean = in.shape == HIS_LEAN ? (rng_float(&r) < 0.5f ? 1.0f : -1.0f) * rng_range(&r, 0.5f, 1.0f) : 0.0f;
        in.screen = (uint8_t)(rng_float(&r) < 0.35f);
        const int span0 = nb >= 2 && (wideR < 0.5f || in.shape == HIS_APEX || in.shape == HIS_ZIGZAG) ? 2 : 1;
        /* on the ground first where the yard takes its legs (a one-storey house's always), else hung from the first floor */
        /* a one-storey street-line house's stands on corbels over the pavement (home_insert_span) */
        const int canGround = !street && yard >= in.t + INS_OFF + 0.05f, raised = top == 0 && !(na5(g->style) && !street);   /* (HM5n3b1: corbels only over a pavement) */
        if (na5(g->style)) {
            /* HM5n3b1: breeze blocks in a cell on most of the mid-century's and craftsman's (their panels 2, 3, 6) */
            const uint32_t hs = hash_combine(g->unit[u].seed, 0x1C2F2u);
            in.screen = (uint8_t)(hf(hs, 1u) < (g->style == HS_MIDCENTURY ? 0.7f : g->style == HS_CRAFTSMAN ? 0.6f : 0.3f) || (Dz && (Dz->flags & HDF_SCREEN)));
            /* an arch round the door (colonial 5, Spanish 6), a frame over the colonial's portico (6) or round the triple-decker's
             * porch stack (4): on the ground, centred on the door's way or the porch at it, its legs 0.12 m clear of both */
            float ax0, ax1, aout;
            const int centred = canGround && door_approach(g, m, u, &ax0, &ax1, &aout) &&
                                (in.shape == HIS_ARCH || ((g->style == HS_BUILDERCOLONIAL || g->style == HS_TRIPLEDECKER) && (hf(hs, 2u) < 0.7f || (Dz && (Dz->flags & HDF_CENTRED)))));
            if (centred) {
                const HDoor *dr = &g->door[g->unit[u].door];
                float lo = ax0, hi = ax1;
                for (int i = 0; i < g->nvol; ++i) {
                    const HVol *p = &g->vol[i];
                    if (p->role != HV_PORCH || p->unit != u || home_porch_recessed(p->kind) || p->x0 > dr->x || p->x1 < dr->x || p->z0 > m->z0 - 0.01f) continue;
                    lo = fminf(lo, p->x0); hi = fmaxf(hi, p->x1);
                }
                /* the arch first where drawn; else (and where an arch can't clear a portico) a square-headed portal, its corners
                 * cut (a raked leg would come down in the steps' way) */
                const int shapes[2] = { in.shape == HIS_ARCH ? HIS_ARCH : HIS_CHAMFER, in.shape == HIS_ARCH && g->style == HS_BUILDERCOLONIAL ? HIS_CHAMFER : -1 };
                for (int sh = 0; sh < 2 && shapes[sh] >= 0; ++sh) {
                    HInsert t = in;
                    t.s0 = 0; t.raised = 0; t.shape = (uint8_t)shapes[sh]; t.lean = 0.0f;
                    if (t.shape == HIS_ARCH) {
                        const float half = fmaxf(dr->x - lo, hi - dr->x) + 0.12f + in.w;
                        t.x0 = dr->x - half; t.x1 = dr->x + half;
                    } else { t.x0 = lo - 0.12f - in.w; t.x1 = hi + 0.12f + in.w; }
                    const int clipped = t.x0 < a + INS_PARTY - HEPS || t.x1 > b - INS_PARTY + HEPS;
                    t.x0 = fmaxf(t.x0, a + INS_PARTY); t.x1 = fminf(t.x1, b - INS_PARTY);
                    const float cd = front_clear(g, m, u, t.x0, t.x1);
                    /* (an arch projects as the sheets' do, its legs 1.25 m out at least: in the yard, not against the windows) */
                    t.depth = fminf(fmaxf(cd > 0.0f ? fmaxf(D, cd + INS_OFF + t.t) : D, t.shape == HIS_ARCH ? 1.25f + t.t : 0.0f), yard);
                    if ((clipped && t.shape == HIS_ARCH) || t.x1 - t.x0 < 1.4f || t.depth - t.t < cd + INS_OFF - HEPS) continue;
                    for (int s1 = top; s1 >= (top >= 1 ? 1 : 0); --s1) {
                        t.s1 = (uint8_t)s1;
                        if (try_add(g, t, -1, log, &why)) return;
                    }
                }
            }
            /* an arch that doesn't fit round the door: the style's square-headed frame by the bays */
            if (in.shape == HIS_ARCH) in.shape = (uint8_t)(g->style == HS_SPANISH ? HIS_LEAN : HIS_CHAMFER);
            if (in.shape == HIS_LEAN && in.lean == 0.0f) in.lean = (hf(hs, 3u) < 0.5f ? 1.0f : -1.0f) * (0.5f + 0.5f * hf(hs, 4u));
        }
        for (int pass = 0; pass < 2; ++pass) {
            const int ground = (pass == 0) == (canGround && (groundR < 0.6f || top == 0));
            if (ground && !canGround) continue;
            if (!ground && top < 1 && !raised) continue;
            in.s0 = (uint8_t)(ground || raised ? 0 : 1);
            in.raised = (uint8_t)(!ground && raised);
            const float lim = ground ? yard : hung;
            const int lo = in.s0 + (ground && top >= 1 ? 1 : 0);
            for (int s1 = top; s1 >= lo && s1 >= in.s0; --s1)
                for (int sp = span0; sp >= 1; --sp) {
                    const int no = bay_order(nb, first + sp > nb ? nb - sp : first, sp, order);
                    for (int o = 0; o < no; ++o) {
                        HInsert t = in;
                        t.s1 = (uint8_t)s1;
                        /* within its bays (its legs stand off the wall, so they may cross a window's edge; the next bay
                         * stays free for another insertion) */
                        t.x0 = fmaxf(a + INS_PARTY, s0 + bw * (float)order[o] + 0.05f);
                        t.x1 = fminf(b - INS_PARTY, s0 + bw * (float)(order[o] + sp) - 0.05f);
                        if (ground && !trim_way(g, m, u, &t.x0, &t.x1, 1.4f)) continue;   /* (HM5n3b1) */
                        if (t.x1 - t.x0 < 1.4f || !clear_of_bays(g, u, &t.x0, &t.x1, 0.12f, 1.4f)) continue;
                        /* on the ground, in front of a porch or bay in its way (the bungalow's car porch frame) */
                        const float cd = ground || t.raised ? front_clear(g, m, u, t.x0, t.x1) : 0.0f;
                        t.depth = fminf(cd > 0.0f ? fmaxf(D, cd + INS_OFF + t.t) : D, lim);
                        if (t.depth - t.t < INS_OFF) t.t = fmaxf(0.25f, t.depth - INS_OFF);
                        if (t.depth - t.t < INS_OFF - HEPS || (cd > 0.0f && t.depth - t.t < cd + INS_OFF - HEPS)) continue;
                        if (try_add(g, t, -1, log, &why)) return;
                    }
                }
        }
        break;
    }
    case HI_FINS: {
        in.shape = (uint8_t)fins_shape(g->style, rng_float(&r));
        /* HM5n3b1: the craftsman's and mid-century's slat screens of cedar, stained brown or silvered (their panels 4) */
        if (g->style == HS_CRAFTSMAN || g->style == HS_MIDCENTURY) { in.fin = HW_SHINGLE; in.col = (uint8_t)(hf(g->unit[u].seed, 0x1C2F4u) < 0.75f ? 0 : 1); }
        const int sh = in.shape;
        in.w = sh == HIS_BLADE ? rng_range(&r, 0.22f, 0.3f) : sh == HIS_BLADE_SQ ? rng_range(&r, 0.14f, 0.2f) : rng_range(&r, 0.18f, 0.25f);
        const float D = sh == HIS_BLADE ? rng_range(&r, 0.75f, 1.05f) : sh == HIS_LOUVRE ? rng_range(&r, 0.7f, 0.8f) :
                        sh == HIS_GRID ? rng_range(&r, 0.6f, 0.8f) : rng_range(&r, 0.68f, 0.8f);
        in.lean = sh == HIS_BLADE ? (rng_float(&r) < 0.5f ? 1.0f : -1.0f) * rng_range(&r, 0.45f, 0.85f) : 0.0f;
        /* the run: the whole front, else a half of it, else a bay; beside another insertion of the unit, the runs clear of it */
        float runs[12][2];
        int nr = 0, others = 0;
        for (int i = 0; i < g->nins; ++i) others += g->ins[i].unit == u;
        if (!others) {
            runs[nr][0] = s0; runs[nr][1] = b; nr++;
            if (nb >= 2) {
                const int h = (nb + 1) / 2;
                runs[nr][0] = s0; runs[nr][1] = s0 + bw * (float)h; nr++;
                runs[nr][0] = s0 + bw * (float)(nb - h); runs[nr][1] = b; nr++;
            }
        } else nr = free_runs(g, u, s0, b, runs, 4);
        if (sh != HIS_LOUVRE) {
            const int no = bay_order(nb, first, 1, order);
            for (int o = 0; o < no && nr < 12; ++o) { runs[nr][0] = s0 + bw * (float)order[o]; runs[nr][1] = runs[nr][0] + bw; nr++; }
        }
        const int canGround = !street && yard >= D + 0.05f, brise = sh == HIS_BLADE_SQ, raised = top == 0 && !(na5(g->style) && !street);   /* (HM5n3b1: corbels only over a pavement) */
        for (int pass = 0; pass < 2; ++pass) {
            int ground;
            if (sh == HIS_LOUVRE) { if (pass || top < 1) continue; ground = 0; in.s0 = (uint8_t)top; }
            else {
                ground = (pass == 0) == (top == 0 || (sh != HIS_BLADE && canGround && groundR < 0.5f));
                if (ground && !canGround) continue;
                if (!ground && top < 1 && !raised) continue;
                in.s0 = (uint8_t)(ground || raised ? 0 : 1);
                in.raised = (uint8_t)(!ground && raised);
            }
            const float lim = ground ? yard : hung;
            in.depth = fminf(D, lim);
            if ((sh == HIS_LOUVRE || brise) && in.depth < INS_OFF + 0.25f) continue;
            for (int s1 = top; s1 >= in.s0 && s1 >= (sh == HIS_LOUVRE ? top : in.s0 + (top > in.s0 ? 1 : 0)); --s1)
                for (int k = 0; k < nr; ++k) {
                    HInsert t = in;
                    t.s1 = (uint8_t)s1;
                    t.x0 = runs[k][0]; t.x1 = runs[k][1];
                    if (ground && !trim_way(g, m, u, &t.x0, &t.x1, 1.0f)) continue;   /* (HM5n3b1) */
                    if (!clear_of_bays(g, u, &t.x0, &t.x1, 0.12f, 1.0f)) continue;   /* (HM5d2) */
                    if (brise) {
                        /* its ends off the party walls; on the ground, in front of a porch or veranda in its way */
                        t.x0 = fmaxf(t.x0, a + INS_PARTY); t.x1 = fminf(t.x1, b - INS_PARTY);
                        if (t.x1 - t.x0 < 1.0f) continue;
                        const float cd = ground || t.raised ? front_clear(g, m, u, t.x0, t.x1) : 0.0f;
                        if (cd > 0.0f) t.depth = fminf(fmaxf(D, cd + INS_OFF + 0.32f), lim);
                        if (cd > 0.0f && fmaxf(INS_OFF, t.depth - 0.32f) < cd + INS_OFF - HEPS) continue;
                    }
                    if (try_add(g, t, -1, log, &why)) return;
                }
        }
        break;
    }
    case HI_HEX: {
        in.shape = HIS_HONEYCOMB;
        in.w = rng_range(&r, 0.22f, 0.3f);
        in.depth = fminf(rng_range(&r, 0.5f, 0.7f), hung);
        if (top < 1 || in.depth < 0.35f) break;
        float ha = a + INS_PARTY, hb = b - INS_PARTY;
        if (!clear_of_bays(g, u, &ha, &hb, 0.12f, 1.7f)) break;   /* (HM5d2: a tenement's, between its bays) */
        const float avail0 = hb - ha;
        for (int s0i = (top >= 3 && tallR < 0.3f ? 2 : 1); s0i >= 1; --s0i)
            for (int s1 = top; s1 >= s0i; --s1) {
                HInsert t = in;
                t.s0 = (uint8_t)s0i; t.s1 = (uint8_t)s1;
                float y0, y1;
                home_insert_span(g, &t, &y0, &y1);
                const float tall = y1 - fmaxf(floor_y(g, s0i), y0 + INS_SLAB);
                static const int CELLS[4] = { 5, 3, 2, 1 };
                for (int c = 0; c < 4; ++c) {
                    t.cells = (uint8_t)CELLS[c];
                    t.r = fminf(1.7f, tall / (CELLS[c] >= 2 ? 4.0f * 0.8660254f : 2.0f * 0.8660254f));
                    if (hex_width(t.cells, t.r) > avail0) t.r = avail0 / hex_width(t.cells, t.r) * t.r;
                    if (t.r < 0.85f) continue;
                    const float W = hex_width(t.cells, t.r), slack = avail0 - W;
                    t.x0 = ha + slack * (0.25f + 0.5f * wideR);
                    t.x1 = t.x0 + W;
                    if (try_add(g, t, -1, log, &why)) return;
                }
            }
        break;
    }
    case HI_SCREEN: {
        in.shape = (uint8_t)(strip_star(g->style) && rng_float(&r) < 0.7f ? HIS_STRIP_STAR : HIS_STRIP);
        in.screen = (uint8_t)(rng_float(&r) < 0.5f);
        in.w = rng_range(&r, 0.16f, 0.22f); in.t = rng_range(&r, 0.18f, 0.22f);
        const float D = rng_range(&r, 0.62f, 0.75f);
        const int full = wideR < 0.5f;
        const float W = rng_range(&r, 1.0f, 1.5f);
        const int canGround = !street && yard >= D + 0.05f, raised = top == 0 && !(na5(g->style) && !street);   /* (HM5n3b1: corbels only over a pavement) */
        for (int pass = 0; pass < 2; ++pass) {
            const int ground = (pass == 0) == (top == 0 || (canGround && groundR < 0.5f));
            if (ground && !canGround) continue;
            if (!ground && top < 1 && !raised) continue;
            in.s0 = (uint8_t)(ground || raised ? 0 : 1);
            in.raised = (uint8_t)(!ground && raised);
            const float lim = ground ? yard : hung;
            const int hi = tallR < 0.6f || top <= in.s0 + 1 ? top : in.s0 + 1;
            for (int s1 = hi; s1 >= in.s0 + (top > in.s0 ? 1 : 0); --s1) {
                const int no = bay_order(nb, first, 1, order);
                for (int o = 0; o < no; ++o) {
                    HInsert t = in;
                    t.s1 = (uint8_t)s1;
                    const float c = s0 + bw * ((float)order[o] + 0.5f), hw = full ? 0.5f * bw - 0.1f : 0.5f * fminf(W, bw - 0.2f);
                    t.x0 = fmaxf(a + INS_PARTY, c - hw); t.x1 = fminf(b - INS_PARTY, c + hw);
                    if (ground && !trim_way(g, m, u, &t.x0, &t.x1, 0.8f)) continue;   /* (HM5n3b1) */
                    if (t.x1 - t.x0 < 0.8f || !clear_of_bays(g, u, &t.x0, &t.x1, 0.12f, 0.8f)) continue;
                    /* on the ground, in front of a porch, veranda or bay in its way */
                    const float cd = ground || t.raised ? front_clear(g, m, u, t.x0, t.x1) : 0.0f;
                    t.depth = fminf(cd > 0.0f ? fmaxf(D, cd + INS_OFF + t.t) : D, lim);
                    if (t.depth - t.t < INS_OFF) t.t = fmaxf(0.12f, t.depth - INS_OFF);
                    if (t.depth - t.t < INS_OFF - HEPS || (cd > 0.0f && t.depth - t.t < cd + INS_OFF - HEPS)) continue;
                    if (try_add(g, t, -1, log, &why)) return;
                }
            }
        }
        break;
    }
    default: return;
    }
    home_repair(g, log, "insert", "unit %d: no room on its front for a %s (%s), left off", u, home_insert_name(kind), why ? why : "?");
}

/* ---------------------------------------------------------------------------
 * HM5c2c1: placing stairs and stair towers
 * ------------------------------------------------------------------------- */

int home_insert_windows_lost(const HGraph *g, const HInsert *in) {
    HMember M[HG_MAX_MEMBERS];
    const int nm = home_insert_members(g, in, M, HG_MAX_MEMBERS);
    float win[64][4];
    const int nw = home_wall_windows(g, in->vol, in->unit, in->wall, win, 64);
    int lost = 0;
    for (int w = 0; w < nw; ++w) {
        int hit = 0;
        for (int k = 0; k < nm && !hit; ++k) hit = member_meets(&M[k], win[w][0], win[w][1], win[w][2], win[w][3], -1.0f, 0.36f);
        lost += hit;
    }
    return lost;
}


/* Whether stair in keeps every rule with what stands in its way cleared (its unit's other insertions too: its door takes a
 * window), and the front windows it costs: those its doors take and those its flights stand in front of (the shell leaves
 * them uncut). */
static const char *stair_try(const HGraph *g, const HInsert *in, int *lost) {
    if (g->nins >= HG_MAX_INS) return "full";
    HGraph *t = (HGraph *)malloc(sizeof(HGraph));
    if (!t) abort();
    *t = *g;
    clear_for(t, in, -1, NULL);
    float win[64][4];
    const int before = home_wall_windows(t, main_vol(t), in->unit, in->wall, win, 64);
    HInsert c = *in;
    c.vol = (int8_t)main_vol(t);
    t->ins[t->nins++] = c;
    const char *f = ins_fault(t, &t->ins[t->nins - 1], t->nins - 1);
    for (int i = 0; i + 1 < t->nins && !f; ++i)
        if (t->ins[i].unit == c.unit) f = ins_fault(t, &t->ins[i], i);
    if (!f) *lost = before - home_wall_windows(t, c.vol, c.unit, c.wall, win, 64) + home_insert_windows_lost(t, &c);
    free(t);
    return f;
}

/* A unit's stair (the sheets: Korea 2 and 6, RCC 3, self-built 1, 3 and 5, shophouse 6, the Southern European villa's 3),
 * from the ground to the first floor (the second a time in three on a dog-leg). Against the front of a house with a front
 * yard or a free side (the side gap of a detached house, a semi's open side, a terrace's end unit: the user, 2026-11-23, "on
 * the side of the property rather than the front"), never on a pavement; where neither takes it, against the back (into the
 * rear yard, towards the lane: a mid-terrace unit's). The drawn shape and make first; of the walls, doors (the wall's window
 * places on the first floor, then every quarter metre) and ways that keep the rules, the one that costs fewest windows; a
 * side's flight rises away from the street (its foot by the pavement). */
static void place_stairs(HGraph *g, int mi, int u, BLog *log) {
    Rng r = rng_make(hash_combine(g->unit[u].seed, 0x1C2C0u + (uint32_t)HI_STAIRS));
    HVol own;
    const HVol *m = home_unit_vol(g, mi, u, &own);
    HFinish fin;
    home_finish(g, u, &fin);
    const int top = m->storeys - 1, st = g->style;
    if (top < 1) return;
    HInsert in;
    memset(&in, 0, sizeof(in));
    in.unit = (int8_t)u; in.vol = (int8_t)mi; in.kind = HI_STAIRS; in.face = HIF_CONCRETE;
    /* the make: steel in the self-built sheets (Self Built 5) and a few South and South-East Asian owners'; solid upstands
     * in Korea's (2) and the colonial and villa sheets' */
    const float steelP = st == HS_SELFBUILT ? 0.35f : st == HS_RCC || st == HS_SHOPHOUSE ? 0.15f : 0.05f;
    const float solidP = st == HS_KOREA ? 0.6f : st == HS_COLONIAL ? 0.5f : st == HS_SEU_VILLA ? 0.4f : 0.25f;
    in.cage = (uint8_t)(rng_float(&r) < steelP);
    const float solidR = rng_float(&r), colR = rng_float(&r), colR2 = rng_float(&r);
    in.screen = (uint8_t)(!in.cage && solidR < solidP);
    /* a steel stair black, in red oxide primer or dark green (H_TRIM): grey steel is lost against a grey wall */
    static const uint8_t STEEL[4] = { 2, 7, 2, 3 };
    const int warm = g->region == PLAN_REGION_SAS || g->region == PLAN_REGION_SEA || g->region == PLAN_REGION_LAT || g->region == PLAN_REGION_SEU;
    if (in.cage) { in.fin = HW_CONCRETE; in.col = STEEL[(int)(colR2 * 4.0f) & 3]; }
    else if (fin.wall == HW_RENDER && warm && colR < 0.5f) { in.fin = HW_RENDER; in.col = fin.wallCol; }   /* painted with the house */
    else { in.fin = HW_CONCRETE; in.col = member_colour(st, colR2); }
    in.w = rng_range(&r, 0.85f, 1.1f);
    in.t = in.cage || st == HS_SELFBUILT ? rng_range(&r, 0.21f, 0.23f) : rng_range(&r, 0.22f, 0.25f);
    const float sdir = rng_float(&r) < 0.5f ? 1.0f : -1.0f;
    const float dogP = st == HS_KOREA || st == HS_RCC || st == HS_SELFBUILT || in.cage ? 0.55f : 0.3f;
    const int dogFirst = rng_float(&r) < dogP, twoUp = rng_float(&r) < 0.4f;
    const int sidePref = rng_float(&r) < 0.5f ? HIW_WEST : HIW_EAST;   /* the side its owner would rather (a street's not all one way) */
    /* the front door: a front stair's landing over it is its shelter (Korea 6), a landing its width and a margin */
    const HDoor *fd = g->unit[u].door >= 0 && fabsf(g->door[g->unit[u].door].z - m->z0) < HEPS ? &g->door[g->unit[u].door] : NULL;
    static const int GROUP[2][3] = { { HIW_FRONT, HIW_WEST, HIW_EAST }, { HIW_BACK, -1, -1 } };
    const char *why = NULL;
    for (int grp = 0; grp < 2; ++grp)
        for (int pass = 0; pass < 2; ++pass) {
            const int dog = pass == 0 ? dogFirst : !dogFirst;
            for (int climbs = dog && twoUp && top >= 2 ? 2 : 1; climbs >= 1; --climbs) {
                HInsert best = in;
                int bestCost = 1 << 20;
                for (int wi = 0; wi < 3; ++wi) {
                    const int wall = GROUP[grp][wi];
                    float face, r0, r1, reach;
                    if (wall < 0 || !stair_wall(g, mi, u, wall, &face, &r0, &r1, &reach)) continue;
                    HInsert t = in;
                    t.wall = (uint8_t)wall; t.z = face;
                    t.shape = (uint8_t)(dog ? HIS_DOGLEG : HIS_STAIR);
                    t.s0 = 0; t.s1 = (uint8_t)climbs;
                    if (t.w > reach) t.w = fmaxf(0.72f, reach);   /* a narrower flight in a shallow yard or side gap */
                    if (dog) t.w = fmaxf(0.72f, fminf(fminf(t.w, 0.95f), 0.5f * (reach - STAIR_GAP)));
                    t.depth = dog ? 2.0f * t.w + STAIR_GAP : t.w;
                    if (t.depth > reach + HEPS) { if (!why) why = "reach"; continue; }
                    const int side = home_wall_side(wall);
                    /* the doors to try: over the front door (two margins), the wall's windows on the first floor, then every
                     * quarter metre along it */
                    float doors[96];
                    int nd = 0, over = 0;
                    if (wall == HIW_FRONT && fd) { doors[nd++] = fd->x; doors[nd++] = fd->x; over = 2; }
                    float win[64][4];
                    const int nw = home_wall_windows(g, mi, u, wall, win, 64);
                    const float f1 = floor_y(g, 1);
                    for (int w = 0; w < nw && nd < 96; ++w)
                        if (win[w][2] > f1 && win[w][2] < f1 + 1.5f) doors[nd++] = 0.5f * (win[w][0] + win[w][1]);
                    const int pref = nd;
                    for (float x = r0 + STAIR_PARTY + 0.5f * STAIR_LAND; x <= r1 - STAIR_PARTY - 0.5f * STAIR_LAND + HEPS && nd < 96; x += 0.25f) {
                        int near = 0;
                        for (int k = 0; k < pref; ++k) near |= fabsf(x - doors[k]) < 0.12f;
                        if (!near) doors[nd++] = x;
                    }
                    for (int d = 0; d < 2; ++d)
                        for (int o = 0; o < nd; ++o) {
                            HInsert c = t;
                            /* a side's flight rises from by the street to the back first */
                            c.lean = side ? (d ? -1.0f : 1.0f) : d ? -sdir : sdir;
                            c.door = doors[o];
                            c.r = o < over ? fmaxf(STAIR_LAND, fd->width + (o ? 0.3f : 0.6f)) : 0.0f;   /* the flight's low end off it */
                            StairPlan P;
                            if (!stair_plan(g, &c, &P)) continue;
                            stair_extent(&P, c.door, &c.x0, &c.x1);
                            if (c.x0 < r0 + STAIR_PARTY - HEPS || c.x1 > r1 - STAIR_PARTY + HEPS) { if (!why) why = "party"; continue; }
                            int lost = 0;
                            const char *f = stair_try(g, &c, &lost);
                            if (f) { if (!why) why = f; continue; }
                            /* the fewest windows; on a tie a window's place, the drawn way, the front over a side */
                            const int cost = lost * 6 + (o >= pref) * 3 + d * 2 + side * (1 + (wall != sidePref));
                            if (cost < bestCost) { bestCost = cost; best = c; }
                        }
                }
                if (bestCost < (1 << 20) && try_add(g, best, -1, log, &why)) return;
            }
        }
    home_repair(g, log, "insert", "unit %d: no room on a wall for a stair (%s), left off", u, why ? why : "?");
}

/* A unit's glass stair tower (Georgian 5, brownstone 6): a bay wide on the ground in the yard, the full height of the house
 * (past a flat roof or a parapet by its head); the bays nearest the drawn one first. */
/* HM5n3b1: a North American tower's make: the colonial's glass (0.2), breeze-block screen (0.5: its panel 2) or rubble with a
 * glass room at its head (0.3: 3, 6); the triple-decker's a concrete stair-and-screen tower (6). HIF_CONCRETE is the rubble's. */
static int tower_face(const HGraph *g, int u) {
    const HDesign *D = home_design_forced(g->style);   /* (HM10b0: the harness's design forced) */
    if (D && D->face >= 0 && (D->kinds >> HI_TOWER & 1u)) return D->face;
    if (g->style == HS_TRIPLEDECKER) return HIF_SCREEN;
    if (g->style != HS_BUILDERCOLONIAL) return HIF_GLASS;
    const float r = hf(g->unit[u].seed, 0x1C2F5u);
    return r < 0.2f ? HIF_GLASS : r < 0.7f ? HIF_SCREEN : HIF_CONCRETE;
}

/* HM10b3a: the colonial's designs' towers (COL2 the breeze tower, COL3 the stone mass and glass room: home.h), placed by the
 * design, not the grammar's bays: at the main's end on its garage wing's side (the seed's end where there is none), its
 * outer face past the end wall by the eaves' reach (COL_EXT_MAX at most, clear of the garage door's opening and the side
 * yard's path), else flush with it. The stacks where it stands go (COL3's: the old end chimney rebuilt as the mass). Where
 * it does not fit (a narrow main beside its portico, a shallow yard) the owner builds the style's generic tower instead (its
 * design 0, as HM10's colonials): 0 returned. */
static int place_col(HGraph *g, int mi, int u, int dsg, BLog *log) {
    HVol own;
    const HVol *m = home_unit_vol(g, mi, u, &own);
    const HUnit *un = &g->unit[u];
    const float W = m->x1 - m->x0;
    int side = 0;
    for (int i = 0; i < g->nvol; ++i)
        if (g->vol[i].unit == u && home_car_wing(&g->vol[i])) side = g->vol[i].x0 + g->vol[i].x1 > m->x0 + m->x1 ? +1 : -1;
    if (!side) side = hash_combine(un->seed, 0x1C3A0u) & 1u ? +1 : -1;
    /* (COL3's at its section's end, the garage's: its house built for it) */
    if (dsg == 3) side = un->xgB >= m->x1 - 0.01f ? +1 : -1;
    const float tw = dsg == 2 ? fminf(COL2_W_MAX, fmaxf(COL2_W_MIN, COL2_W_F * W)) : COL3_BREAST;
    const float ext = col_ext(g, m, u, side);   /* (clear of the garage door's opening, or a path down the side yard) */
    HInsert in;
    memset(&in, 0, sizeof(in));
    in.unit = (int8_t)u; in.vol = (int8_t)mi; in.kind = HI_TOWER; in.z = m->z0; in.design = (uint8_t)dsg;
    in.s0 = 0; in.s1 = (uint8_t)(m->storeys - 1);
    in.depth = dsg == 2 ? COL2_OUT : un->xgOut;
    Rng q = rng_make(hash_combine(un->seed, 0x1C3A1u));
    if (dsg == 2) {
        static const uint8_t CONC[4] = { 0, 3, 1, 2 };   /* pale cream, buff, warm and cool greys (H_CONCRETE) */
        in.face = HIF_SCREEN; in.fin = HW_CONCRETE; in.col = CONC[(int)(rng_float(&q) * 4.0f) & 3]; in.cells = 1;
    } else {
        HFinish fin;
        home_finish(g, u, &fin);
        in.face = HIF_CONCRETE; in.fin = HW_RUBBLE;
        /* (the panel's warm stone: H_RUBBLE's buff 2 or the warm fieldstone 0, the house's own rubble where it is one of them) */
        const int own = fin.stack == HW_RUBBLE ? fin.stackCol & 3 : fin.zoneFin == HW_RUBBLE ? fin.zoneCol & 3 : -1;
        in.col = own == 0 || own == 2 ? (uint8_t)own : rng_float(&q) < 0.6f ? 2 : 0;
        in.col |= HWR_CRAZY;   /* (the board's round 2: laid as crazy paving, its sheet's large random stones) */
    }
    /* the sheet's house is two storeys: COL2's grid over the first floor, COL3's room on it */
    if (m->storeys < 2) {
        home_repair(g, log, "design", "unit %d: one storey, no design %d's tower: the generic one", u, dsg);
        g->unit[u].design = 0;
        return 0;
    }
    /* HM10b3b1: COL4's sunroom at the end away from the garage, COL4_PAST past its end wall to COL4_DOOR short of the door's
     * middle and clear of the portico; the stacks at that end go (the room's stack box is its panel's), and a tree's place
     * under it */
    if (dsg == 4) {
        const int sd = home_col_sun_side(g, mi, u);
        const float xw = sd > 0 ? m->x1 : m->x0, xo = xw + (float)sd * COL4_PAST;
        if (un->door < 0) {
            home_repair(g, log, "design", "unit %d: no door, no design 4's room", u);
            g->unit[u].design = 0;
            return 0;
        }
        const HDoor *dr = &g->door[un->door];
        float xi = dr->x + (float)sd * COL4_DOOR;
        for (int i = 0; i < g->nvol; ++i) {
            const HVol *v = &g->vol[i];
            if (v->unit != u || v->role != HV_PORCH || v->z0 > m->z0 - 0.01f || v->x0 > dr->x || v->x1 < dr->x) continue;
            xi = sd > 0 ? fmaxf(xi, v->x1 + 0.05f) : fminf(xi, v->x0 - 0.05f);
        }
        static const uint8_t CONC4[4] = { 0, 3, 1, 2 };   /* (H_CONCRETE: pale cream, buff, warm and cool greys) */
        in.face = HIF_CONCRETE; in.fin = HW_CONCRETE; in.col = CONC4[(int)(rng_float(&q) * 4.0f) & 3];
        in.x0 = fminf(xi, xo); in.x1 = fmaxf(xi, xo); in.depth = COL4_OUT;
        HChimney keep[HG_MAX_CHIM];
        const int nkeep = g->nchim;
        memcpy(keep, g->chim, sizeof(HChimney) * (size_t)nkeep);
        int n = 0;
        for (int i = 0; i < g->nchim; ++i) {
            const HChimney *c = &g->chim[i];
            const int inWay = fabsf(c->x - xw) < 1.2f || overlap(c->x - 0.5f * c->w, c->x + 0.5f * c->w, in.x0, in.x1, 0.3f);
            if (!inWay) g->chim[n++] = *c;
        }
        g->nchim = n;
        const char *why = NULL;
        if (try_add(g, in, -1, log, &why)) {
            for (int i = g->nsite - 1; i >= 0; --i) {
                const HSite *t = &g->site[i];
                if (t->kind != HE_TREE || !overlap(t->x0, t->x1, in.x0, in.x1, 0.5f) || !overlap(t->z0, t->z1, m->z0 - COL4_OUT, m->z0 + COL4_BACK, 0.5f)) continue;
                for (int k = i; k + 1 < g->nsite; ++k) g->site[k] = g->site[k + 1];
                g->nsite--;
                for (int k = 0; k < g->ndoor; ++k) if (g->door[k].path > i) g->door[k].path--;
            }
            blog_printf(log, "  design 4's room %.2f m (%.2f of the front) at the %s end\n", in.x1 - in.x0, (in.x1 - in.x0) / W, sd > 0 ? "+x" : "-x");
            return 1;
        }
        g->nchim = nkeep;
        memcpy(g->chim, keep, sizeof(HChimney) * (size_t)nkeep);
        home_repair(g, log, "design", "unit %d: no room for design 4's room (%s)", u, why ? why : "?");
        g->unit[u].design = 0;
        return 0;
    }
    /* HM10b3b3: COL6's tower at the garage's end (col6_insert), its porch before the front: the stacks in the tower's way or at
     * its end go, and the trees under the porch */
    if (dsg == 6) {
        static const uint8_t CONC6[4] = { 0, 2, 3, 0 };   /* (H_CONCRETE: its panel's pale cast stone: cream twice, the cool grey, buff) */
        HInsert c6;
        col6_insert(g, mi, u, &c6);
        c6.face = HIF_CONCRETE; c6.fin = HW_CONCRETE; c6.col = CONC6[(int)(rng_float(&q) * 4.0f) & 3];
        const float xe = c6.x0 + c6.x1 > m->x0 + m->x1 ? m->x1 : m->x0;
        HChimney keep[HG_MAX_CHIM];
        const int nkeep = g->nchim;
        memcpy(keep, g->chim, sizeof(HChimney) * (size_t)nkeep);
        int n = 0;
        for (int i = 0; i < g->nchim; ++i) {
            const HChimney *c = &g->chim[i];
            if (fabsf(c->x - xe) >= 1.2f && !overlap(c->x - 0.5f * c->w, c->x + 0.5f * c->w, c6.x0, c6.x1, 0.5f)) g->chim[n++] = *c;
        }
        g->nchim = n;
        const char *why = NULL;
        if (try_add(g, c6, -1, log, &why)) {
            HColPylon P;
            home_col_pylon(g, &g->ins[g->nins - 1], &P);
            for (int i = g->nsite - 1; i >= 0; --i) {
                const HSite *t = &g->site[i];
                if (t->kind != HE_TREE || !overlap(t->x0, t->x1, P.gx0 - 0.5f, P.gx1 + 0.5f, 0.0f) || !overlap(t->z0, t->z1, P.gz0 - 0.5f, m->z0, 0.0f)) continue;
                for (int k = i; k + 1 < g->nsite; ++k) g->site[k] = g->site[k + 1];
                g->nsite--;
                for (int k = 0; k < g->ndoor; ++k) if (g->door[k].path > i) g->door[k].path--;
            }
            blog_printf(log, "  design 6's tower %.2f m at the %s end, %.2f past it; the door at %.2f of the front\n", c6.x1 - c6.x0,
                        P.sd > 0.0f ? "+x" : "-x", P.sd * (P.xo - P.xe), fabsf(P.dx - P.xf) / W);
            return 1;
        }
        g->nchim = nkeep;
        memcpy(g->chim, keep, sizeof(HChimney) * (size_t)nkeep);
        home_repair(g, log, "design", "unit %d: no room for design 6's tower (%s)", u, why ? why : "?");
        g->unit[u].design = 0;
        return 0;
    }
    /* HM10b3b2: COL5's frame about the door, COL5_W_F of the front across; a tree's place under it or its low walls goes */
    if (dsg == 5) {
        if (un->door < 0) {
            home_repair(g, log, "design", "unit %d: no door, no design 5's frame", u);
            g->unit[u].design = 0;
            return 0;
        }
        static const uint8_t CONC5[4] = { 0, 0, 2, 3 };   /* (H_CONCRETE: its panel's pale: cream twice, the cool grey, buff) */
        const float fw = fminf(COL5_W_MAX, fmaxf(COL5_W_MIN, COL5_W_F * W));
        in.face = HIF_CONCRETE; in.fin = HW_CONCRETE; in.col = CONC5[(int)(rng_float(&q) * 4.0f) & 3];
        in.depth = COL5_OUT;
        in.x0 = g->door[un->door].x - 0.5f * fw; in.x1 = in.x0 + fw;
        const char *why = NULL;
        if (try_add(g, in, -1, log, &why)) {
            HColArch A;
            home_col_arch(g, &g->ins[g->nins - 1], &A);
            for (int i = g->nsite - 1; i >= 0; --i) {
                const HSite *t = &g->site[i];
                if (t->kind != HE_TREE || !overlap(t->x0, t->x1, in.x0 - COL5_WALL_W - 0.5f, in.x1 + COL5_EWALL_L + 0.5f, 0.0f) ||
                    !overlap(t->z0, t->z1, A.zf - COL5_WALL_PAST - 0.5f, m->z0, 0.0f)) continue;
                for (int k = i; k + 1 < g->nsite; ++k) g->site[k] = g->site[k + 1];
                g->nsite--;
                for (int k = 0; k < g->ndoor; ++k) if (g->door[k].path > i) g->door[k].path--;
            }
            blog_printf(log, "  design 5's frame %.2f m (%.2f of the front), its gable at %.1f deg to %.2f (ridge %.2f)\n", fw, fw / W, A.pitch, A.A, A.ridge);
            return 1;
        }
        home_repair(g, log, "design", "unit %d: no room for design 5's frame (%s)", u, why ? why : "?");
        g->unit[u].design = 0;
        return 0;
    }
    /* (COL3's stone outside the end wall, flush with the section's front: the old end chimney rebuilt) */
    if (dsg == 3) {
        in.x0 = side > 0 ? m->x1 : m->x0 - COL3_BREAST; in.x1 = in.x0 + COL3_BREAST;
        int n = 0;
        const float xe = side > 0 ? m->x1 : m->x0;
        for (int i = 0; i < g->nchim; ++i)
            if (fabsf(g->chim[i].x - xe) >= 1.2f) g->chim[n++] = g->chim[i];
        g->nchim = n;
        const char *why = NULL;
        if (try_add(g, in, -1, log, &why)) {
            blog_printf(log, "  design 3's stone at the %s end\n", side > 0 ? "+x" : "-x");
            return 1;
        }
        home_repair(g, log, "design", "unit %d: no design 3's stone (%s)", u, why ? why : "?");
        g->unit[u].design = 0;
        return 0;
    }
    /* the tower over the front yard: clear of the street's line */
    const float reach = in.depth;
    if (m->z0 - reach < home_yard(g->region)->proj + 0.1f) {
        home_repair(g, log, "design", "unit %d: a %.1f m front yard, no room for design %d's tower: the generic one", u, m->z0, dsg);
        g->unit[u].design = 0;
        return 0;
    }
    /* the stacks in its way (or, COL3's, at its end) go; the garage end first, then the other where the porch or the door's
     * approach is in its way there (the panels' portico holds its place: the tower moves) */
    HChimney keep[HG_MAX_CHIM];
    const int nkeep = g->nchim;
    memcpy(keep, g->chim, sizeof(HChimney) * (size_t)nkeep);
    const char *why = NULL;
    for (int pass = 0; pass < 2; ++pass) {
        const int sd = pass == 0 ? side : -side;
        const float xe = sd > 0 ? m->x1 : m->x0;
        const float ex = pass == 0 ? ext : col_ext(g, m, u, sd);   /* (the far end's own limits) */
        for (int t = 0; t < 2; ++t) {
            const float e = t == 0 ? ex : 0.0f;
            if (t == 1 && ex <= 0.0f) break;
            in.x0 = sd > 0 ? xe + e - tw : xe - e; in.x1 = in.x0 + tw;
            int n = 0;
            for (int i = 0; i < nkeep; ++i) {
                const HChimney *c = &keep[i];
                const int inWay = overlap(c->x - 0.5f * c->w, c->x + 0.5f * c->w, in.x0, in.x1, 0.5f);
                if (!inWay) g->chim[n++] = *c;
            }
            g->nchim = n;
            if (try_add(g, in, -1, log, &why)) {
                blog_printf(log, "  design %d's tower %.2f m (%.2f of the front) at the %s end%s, %.2f past it\n", dsg, tw, tw / W,
                            sd > 0 ? "+x" : "-x", pass ? " (the garage end's in the way)" : "", e);
                return 1;
            }
            g->nchim = nkeep;
            memcpy(g->chim, keep, sizeof(HChimney) * (size_t)nkeep);
        }
    }
    home_repair(g, log, "design", "unit %d: no room for design %d's tower (%s): the generic one", u, dsg, why ? why : "?");
    g->unit[u].design = 0;
    return 0;
}

static void place_tower(HGraph *g, int mi, int u, BLog *log) {
    /* HM10b3a: the colonial's built designs place their own */
    if (g->style == HS_BUILDERCOLONIAL && home_unit_design(g, u) >= 2 && home_unit_design(g, u) <= 6 && place_col(g, mi, u, home_unit_design(g, u), log))
        return;
    const int face = tower_face(g, u);
    Rng r = rng_make(hash_combine(g->unit[u].seed, 0x1C2C0u + (uint32_t)HI_TOWER));
    HVol own;
    const HVol *m = home_unit_vol(g, mi, u, &own);
    float s0, bw;
    const int nb = home_front_bays(g, mi, u, &s0, &bw);
    if (nb <= 0) return;
    const float a = s0, b = s0 + bw * (float)nb;
    static const uint8_t STEEL[4] = { 2, 4, 4, 5 };
    HInsert in;
    memset(&in, 0, sizeof(in));
    in.unit = (int8_t)u; in.vol = (int8_t)mi; in.kind = HI_TOWER; in.z = m->z0; in.face = HIF_GLASS;
    in.fin = HW_CONCRETE; in.col = STEEL[(int)(rng_float(&r) * 4.0f) & 3];
    in.s0 = 0; in.s1 = (uint8_t)(m->storeys - 1);
    in.screen = (uint8_t)(rng_float(&r) < 0.5f);   /* a riser pipe up its side (the brownstone's panel 6) */
    const float yard = m->z0 - home_yard(g->region)->proj;
    in.depth = fminf(rng_range(&r, 1.7f, 2.4f), yard);
    float W = rng_range(&r, 1.9f, 2.5f);
    int first = (int)(rng_float(&r) * (float)nb);
    if (first >= nb) first = nb - 1;
    if (face != HIF_GLASS) {
        /* HM5n3b2: a solid tower in the house's own make, a little broader (a stream of its own: the glass ones keep theirs) */
        Rng q = rng_make(hash_combine(g->unit[u].seed, 0x1C2F6u));
        static const uint8_t CONC[4] = { 0, 3, 1, 2 };   /* pale cream, buff, warm and cool greys (H_CONCRETE) */
        in.face = (uint8_t)(face == HIF_CONCRETE && m->storeys < 2 ? HIF_SCREEN : face);   /* (HM10: the rubble's room is upstairs) */
        in.depth = fminf(rng_range(&q, 1.8f, 2.6f), yard);
        W = rng_range(&q, TOWER_W0, TOWER_W1);   /* (HM10: 2.6-3.4 m, the sheets'; was 2.0-2.8) */
        if (in.face == HIF_CONCRETE) {
            HFinish fin;
            home_finish(g, u, &fin);
            in.fin = HW_RUBBLE;
            in.col = fin.stack == HW_RUBBLE ? fin.stackCol : fin.zoneFin == HW_RUBBLE ? fin.zoneCol : (uint8_t)((int)(rng_float(&q) * 3.0f) % 3);
        } else {
            in.fin = HW_CONCRETE;
            in.col = CONC[(int)(rng_float(&q) * 4.0f) & 3];
            in.w = g->style == HS_TRIPLEDECKER ? rng_range(&q, 0.8f, 1.05f) : 0.0f;   /* its screen: a strip, or a panel its width */
            in.cells = (uint8_t)(rng_float(&q) < 0.4f);   /* ...of ring blocks, else diamonds */
        }
    }
    const char *why = in.depth < 1.4f ? "reach" : NULL;
    const float least = face != HIF_GLASS ? TOWER_W_LEAST : 1.6f;   /* (HM10: a solid tower no narrower than TOWER_W_LEAST) */
    /* HM5n3b2: beside the colonial's cross gable first, in a strip its front leaves at an end of the main, the drawn bay's end
     * first (its head runs back over the slope there; over the gable's span it stands clear in front of it) */
    float xga, xgb;
    if (face != HIF_GLASS && in.depth >= 1.4f && home_xgable(g, u, &xga, &xgb, NULL, NULL)) {
        const float strip[2][2] = { { a + INS_PARTY, xga - 0.12f }, { xgb + 0.12f, b - INS_PARTY } };
        for (int k = 0; k < 2; ++k) {
            const int e = (2 * first >= nb) ^ k;
            float x0 = strip[e][0], x1 = strip[e][1];
            if (x1 - x0 < least) continue;
            if (x1 - x0 > W) { if (e == 0) x1 = x0 + W; else x0 = x1 - W; }
            HInsert t = in;
            t.x0 = x0; t.x1 = x1;
            if (!trim_way(g, m, u, &t.x0, &t.x1, least)) continue;
            if (try_add(g, t, -1, log, &why)) return;
        }
    }
    int order[16];
    const int no = in.depth >= 1.4f ? bay_order(nb, first, 1, order) : 0;
    /* a bay in its way is taken down for it (the brownstone's panel 6: the tower where the bay was) */
    const int bay = unit_bay(g, u, m);
    /* HM10: a solid tower tried narrower (to TOWER_W_LEAST) and slid along its bay off a portico or porch in its way; a
     * glass one once, as before */
    static const float SHIFT[5] = { 0.0f, -0.35f, 0.35f, -0.7f, 0.7f };
    const int nW = face != HIF_GLASS ? 1 + (int)((W - TOWER_W_LEAST) / 0.3f) : 1, nS = face != HIF_GLASS ? 5 : 1;
    for (int o = 0; o < no * nW * nS; ++o) {
        HInsert t = in;
        const float Wt = W - 0.3f * (float)(o / (no * nS)), c = s0 + bw * ((float)order[o % no] + 0.5f) + SHIFT[o / no % nS];   /* (the width kept first) */
        t.x0 = fmaxf(a + INS_PARTY, c - 0.5f * Wt); t.x1 = fminf(b - INS_PARTY, c + 0.5f * Wt);
        if (!trim_way(g, m, u, &t.x0, &t.x1, least)) continue;   /* (HM5n3b1) */
        if (t.x1 - t.x0 < least) continue;
        const int takes = bay >= 0 && overlap(g->vol[bay].x0, g->vol[bay].x1, t.x0, t.x1, 0.05f) ? bay : -1;
        if (takes >= 0) {
            /* over the bay's whole width (its stump never left beside it) */
            t.x0 = fmaxf(a + INS_PARTY, fminf(t.x0, g->vol[bay].x0 - 0.05f)); t.x1 = fminf(b - INS_PARTY, fmaxf(t.x1, g->vol[bay].x1 + 0.05f));
            if (t.x0 > g->vol[bay].x0 + HEPS || t.x1 < g->vol[bay].x1 - HEPS) continue;
        }
        if (try_add(g, t, takes, log, &why)) return;
    }
    home_repair(g, log, "insert", "unit %d: no room in its yard for a stair tower (%s), left off", u, why ? why : "?");
}

void home_inserts(HGraph *g, int level, BLog *log) {
    g->nins = 0;
    memset(g->insPlan, 0, sizeof(g->insPlan));
    const int mi = main_vol(g);
    if (g->empty || level >= 2 || mi < 0 || g->style < 0 || g->style >= HS_COUNT) return;
    draw_plans(g, mi);
    for (int u = 0; u < g->nunit; ++u)
        for (int k = 0; k < HI_COUNT; ++k) {
            if (!(g->insPlan[u] >> k & 1u) || !home_insert_built(k)) continue;
            /* Japan's hexagons are a clad box six times in ten (its panel 4), placed as a box */
            const int clad = k == HI_HEX && g->style == HS_JAPAN && hf(hash_combine(g->unit[u].seed, 0x1C2E0u), 1u) < 0.6f;
            if (k == HI_BOX || k == HI_ROUND || clad) place(g, main_vol(g), u, k, log);
            else if (k == HI_STAIRS) place_stairs(g, main_vol(g), u, log);
            else if (k == HI_TOWER) place_tower(g, main_vol(g), u, log);
            else if (home_insert_roof(k)) home_roof_place(g, main_vol(g), u, k, log);   /* HM5c2c2 */
            else place_m(g, main_vol(g), u, k, log);
        }
    if (g->nins) blog_printf(log, "  inserts: %d (%s %s)\n", g->nins, home_insert_face_name(g->ins[0].face), home_insert_name(g->ins[0].kind));
}

/* ---------------------------------------------------------------------------
 * The dressing (near: home_character.c's dress_pass, after the balconies, before the retrofit layer)
 * ------------------------------------------------------------------------- */

static void push_at(DC *d, double x, double y, double z, double dx, double dz) {
    const double p[3] = { x, y, z }, dir[3] = { dx, 0.0, dz };
    hc_push_along(d, p, dir);
}

/* HM10b3a: a big steel pipe along an axis-aligned polyline in the row's frame (its heights lifted by dy), and a piece on it */
static void col_pipe(DC *d, float r, const double (*p)[3], int n, double dy) {
    const double o[3] = { 0.0, 0.0, 0.0 }, ey[3] = { 0.0, 1.0, 0.0 }, ez[3] = { 0.0, 0.0, 1.0 };
    float q[8][3];
    if (n > 8) n = 8;
    for (int i = 0; i < n; ++i) { q[i][0] = (float)(d->sx * p[i][0]); q[i][1] = (float)(p[i][1] + dy); q[i][2] = (float)p[i][2]; }
    hc_push_yz(d, o, ey, ez);
    hr_pipe_big(d->pm, r, (const float (*)[3])q, n);
    hc_pop(d);
}
static void col_pipe_piece(DC *d, int module, float r, double x, double y, double z, double dy) {
    const double o[3] = { 0.0, 0.0, 0.0 }, ey[3] = { 0.0, 1.0, 0.0 }, ez[3] = { 0.0, 0.0, 1.0 };
    const float at[3] = { (float)(d->sx * x), (float)(y + dy), (float)z }, up[3] = { 0.0f, 1.0f, 0.0f };
    hc_push_yz(d, o, ey, ez);
    hr_pipe_piece(d->pm, module, r, at, up);
    hc_pop(d);
}
/* ...a polyline's points with any repeated (a run of no length) dropped */
static void col_pipe_n(DC *d, float r, const double (*p)[3], int n, double dy) {
    double q[8][3];
    int k = 0;
    for (int i = 0; i < n && k < 8; ++i) {
        if (k && fabs(p[i][0] - q[k - 1][0]) + fabs(p[i][1] - q[k - 1][1]) + fabs(p[i][2] - q[k - 1][2]) < 0.02) continue;
        memcpy(q[k++], p[i], sizeof(q[0]));
    }
    if (k >= 2) col_pipe(d, r, (const double (*)[3])q, k, dy);
}
/* ...the main's roof's top at (x, z): its slopes' least, E at the walls' line rising at its pitch in from every eaves (its
 * hipped end's too) */
static double col3_roof_y(const HVol *m, double x, double z) {
    const double t = tan(m->pitch * 0.017453293);
    double dmin = fmin(z - m->z0, m->z1 - z);
    if (m->hipEnd == HSIDE_W + 1) dmin = fmin(dmin, x - m->x0);
    if (m->hipEnd == HSIDE_E + 1) dmin = fmin(dmin, m->x1 - x);
    return m->eaves + t * fmax(0.0, dmin);
}
static void col3_box(DC *d, double x0, double y0, double z0, double x1, double y1, double z1) {
    const double lo[3] = { fmin(x0, x1), y0, fmin(z0, z1) }, hi[3] = { fmax(x0, x1), y1, fmax(z0, z1) };
    hc_occupy(d, lo, hi);
}
/* HM10b3b1: COL4's dressing (the lab's mock-up, pmodel_lab --vig colonial4): downlights under the slab's reach, four along
 * the front and two down the side; the steel tank on its stand on the ridge (off the middle on the garage's side, clear of
 * the stacks) between two aerials; its two pipes out along the ridge and down into the street slope (its list: 4's pipes
 * stop at its roof). */
static void col4_dress(DC *d, const HGraph *g, const HInsert *in, const HColSun *S, double dy) {
    HVol own;
    const HVol *m = home_unit_vol(g, in->vol, in->unit, &own);
    const double o = S->out, z0 = in->z, t = tan(m->pitch * 0.017453293);
    const double zr = 0.5 * (m->z0 + m->z1), ridge = m->eaves + t * 0.5 * (m->z1 - m->z0);
    /* the lights */
    const double L = o * (S->xo - S->xi);
    for (int k = 0; k < 4; ++k) {
        push_at(d, S->xo - o * (0.8 + (L - 1.6) * k / 3.0), S->foot + dy, z0 - 0.5 * COL4_OUT, 1.0, 0.0);
        pm_place(d->pm, PMK_R_DOWNLIGHT);
        hc_pop(d);
    }
    for (int k = 0; k < 2; ++k) {
        const double z = z0 + 1.0 + 1.4 * k;
        if (z > S->zb - 0.5) break;
        push_at(d, 0.5 * (S->xw + S->xo), S->foot + dy, z, 1.0, 0.0);
        pm_place(d->pm, PMK_R_DOWNLIGHT);
        hc_pop(d);
    }
    /* the tank on its stand on the ridge, the aerials either side: off the middle towards the garage, else the other way, clear
     * of the stacks and of the hipped end */
    const HUnit *un = &g->unit[in->unit];
    const double xc = un->door >= 0 ? g->door[un->door].x : 0.5 * (m->x0 + m->x1);
    const double hp = 0.5 * (HR_STAND_W + 0.16) - 0.06, tr = 0.5 * HR_STEEL_D, span = 1.3;
    double tx = 0.0;
    int ok = 0;
    for (int c = 0; c < 4 && !ok; ++c) {
        tx = xc - o * (c == 0 ? 0.6 : c == 1 ? 1.6 : c == 2 ? -0.6 : 2.6);
        /* (on the ridge's run: the aerials too; past the hip's foot at the room's end) */
        const double xa = tx - span - 0.3, xb = tx + span + 0.3;
        ok = col3_roof_y(m, xa, zr) > ridge - 0.01 && col3_roof_y(m, xb, zr) > ridge - 0.01;
        for (int i = 0; i < g->nchim && ok; ++i) {
            const HChimney *ch = &g->chim[i];
            if (fabs(ch->x - tx) < 0.5 * ch->w + span + 0.4 && fabs(ch->z - zr) < 0.5 * ch->d + 0.9) ok = 0;
        }
    }
    if (ok) {
        double foot[4], fmax4 = -1e30;
        for (int k = 0; k < 4; ++k) {
            foot[k] = col3_roof_y(m, tx + (k & 1 ? hp : -hp), zr + (k & 2 ? hp : -hp));
            fmax4 = fmax(fmax4, foot[k]);
        }
        const double ttop = fmax(ridge - 0.05, fmax4 + 0.25), ty = ttop + HR_STAND_TOP;
        for (int k = 0; k < 4; ++k) {
            push_at(d, tx + (k & 1 ? hp : -hp), foot[k] + dy, zr + (k & 2 ? hp : -hp), 1.0, 0.0);
            pm_scale(d->pm, 0.75f, (float)(ttop - foot[k]), 0.75f);
            pm_place(d->pm, PMK_R_FRAME_POST);
            hc_pop(d);
        }
        push_at(d, tx, ttop + dy, zr, 1.0, 0.0);
        pm_place(d->pm, PMK_R_STAND_TOP);
        pm_translate(d->pm, 0.0f, HR_STAND_TOP, 0.0f);
        hr_tank(d->pm, 1, 1.0f, 0.0f);
        hc_pop(d);
        for (int s = 0; s < 2; ++s) {
            const double ax = tx + (s ? span : -span), yaw = s ? 0.6 : 0.0;
            push_at(d, ax, ridge - 0.05 + dy, zr, cos(yaw), sin(yaw));
            pm_place(d->pm, PMK_R_AERIAL_YAGI);
            hc_pop(d);
        }
        col3_box(d, tx - span - 0.6, fmax4 - 0.3 + dy, zr - 1.0, tx + span + 0.6, ty + HR_STEEL_H + 1.2 + dy, zr + 1.0);
        /* its pipes: out of its side away from the room, along the ridge, forward and down into the street slope */
        for (int k = 0; k < 2; ++k) {
            const double px = tx - o * (tr + 0.55 + 0.2 * k), pz = zr - 0.6 - 0.2 * k, yp = ty + 0.45 - 0.15 * k;
            const double p[4][3] = { { tx - o * (tr - 0.02), yp, zr - 0.15 * k }, { px, yp, zr - 0.15 * k }, { px, yp, pz }, { px, col3_roof_y(m, px, pz) - 0.05, pz } };
            col_pipe_n(d, k ? 0.04f : 0.05f, p, 4, dy);
        }
        col3_box(d, tx - o * 0.5, fmax4 - 0.3 + dy, zr - 1.0, tx - o * 1.3, ty + 0.7 + dy, zr + 0.2);
    }
}

/* HM10b3b3: COL6's dressing (the lab's mock-up, pmodel_lab --vig colonial6; the plan's HM10b3b3; its gable gone at the board):
 * the frosted glass over the lean-to's rafters either side of the door's beam (PMK_R_PANE, clear of the steel under it);
 * downlights under the lean-to's front beam and its rafter over the door; iron lanterns either side of the door where they fit
 * between the door's beam and the tower; [K] the steel tank on the cap, four pipes out of it forward over the cap, out over the shaft's
 * outer edge and down its outer face (between its side slit and the garage's eaves), into it over a cabinet at its foot. */
static void col6_pane(DC *d, const double a[3], const double b[3], const double c[3], double dy) {
    const double org[3] = { a[0], a[1] + dy, a[2] }, ey[3] = { b[0] - a[0], b[1] - a[1], b[2] - a[2] }, ez[3] = { c[0] - a[0], c[1] - a[1], c[2] - a[2] };
    hc_push_yzn(d, org, ey, ez);
    pm_place(d->pm, PMK_R_PANE);
    hc_pop(d);
}
static void col6_dress(DC *d, const HGraph *g, const HInsert *in, const HColPylon *Q, double dy) {
    const HUnit *un = &g->unit[in->unit];
    const double o = Q->sd, z0 = Q->z0, P = g->plinth;
    /* the glass: the lean-to's from over its front beam to over its wall plate, either side of the door's beam */
    {
        const double st[2][2] = { { Q->la, Q->px[1] - o * 0.5 * COL6_BM_DOOR }, { Q->na, Q->lb } };
        for (int s = 0; s < 2; ++s) {
            const double la = st[s][0] + o * 0.01, lb = st[s][1] - o * 0.01;
            const double a[3] = { la, Q->lf + 0.24, Q->gz - 0.1 }, b[3] = { lb, Q->lf + 0.24, Q->gz - 0.1 }, c[3] = { la, Q->lw + 0.22, z0 - 0.08 };
            col6_pane(d, a, b, c, dy);
        }
    }
    /* the downlights: three under the front beam's far stretch, one under the rafter over the door a metre out from it */
    for (int k = 0; k < 3; ++k) {
        push_at(d, Q->la + (Q->px[1] - o * 0.5 * COL6_BM_DOOR - Q->la) * (0.2 + 0.3 * k), Q->lf - 0.13 + dy, Q->gz, 1.0, 0.0);
        pm_place(d->pm, PMK_R_DOWNLIGHT);
        hc_pop(d);
    }
    {
        const double z = z0 - 1.0, f = (z - Q->gz) / (z0 - 0.08 - Q->gz), y = Q->lf + 0.15 + f * (Q->lw - Q->lf - 0.03) - 0.07;
        push_at(d, Q->dx, y + dy, z, 1.0, 0.0);
        pm_place(d->pm, PMK_R_DOWNLIGHT);
        hc_pop(d);
    }
    /* the lanterns either side of the door, both or none */
    if (un->door >= 0) {
        const double half = 0.5 * fabs(Q->lb - Q->na), dw = g->door[un->door].width, off = fmin(0.85, half - 0.2), y = P + 1.8;
        if (off >= 0.5 * dw + 0.2) {
            for (int s = 0; s < 2; ++s) {
                const double p[3] = { Q->dx + (s ? off : -off), y + dy, z0 };
                hc_push_wall(d, p, 0.0, -1.0);
                pm_place(d->pm, PMK_H_LANTERN_IRON);
                hc_pop(d);
                col3_box(d, p[0] - 0.13, y - 0.4 + dy, z0 - 0.45, p[0] + 0.13, y + 0.3 + dy, z0 - 0.02);
            }
        }
    }
    col3_box(d, Q->gx0, dy, Q->gz0, Q->gx1, Q->db1 + 0.4 + dy, z0 - 0.02);   /* (the porch: the house's kit keeps off it) */
    /* the tank on the shaft's cap, at its middle; its pipes out over the cap's outer edge and down the shaft's outer face before
     * the secondary tower, into the garage's roof (where none, to the ground and into a cabinet at the shaft's foot) */
    const double cy = Q->top + COL6_CAP, cxs = 0.5 * (Q->xs + Q->xo), czt = 0.5 * (Q->zs + Q->tzb);
    push_at(d, cxs, cy + dy, czt, 1.0, 0.0);
    hr_tank(d->pm, 1, 1.0f, 0.0f);
    hc_pop(d);
    const double xp = Q->xo + o * 0.2;
    int gw = -1;
    for (int i = 0; i < g->nvol; ++i) {
        const HVol *w = &g->vol[i];
        if (w->unit == in->unit && home_car_wing(w) && xp > w->x0 + 0.1 && xp < w->x1 - 0.1 && Q->zs > w->z0 + 0.1 && Q->zs + 0.6 < w->z1 - 0.1) gw = i;
    }
    double ylow = cy;
    for (int k = 0; k < 4; ++k) {
        const float r = k == 0 ? 0.09f : 0.06f;
        const double z = Q->zs + 0.11 + 0.13 * k, y = cy + 0.95 - 0.17 * k;
        const double yl = gw >= 0 ? home_roof_y(&g->vol[gw], (float)xp, (float)z) - 0.05 : 0.95;
        ylow = fmin(ylow, yl);
        if (gw >= 0) {
            const double p[4][3] = { { cxs + o * 0.3, y, czt }, { cxs + o * 0.3, y, z }, { xp, y, z }, { xp, yl, z } };
            col_pipe(d, r, p, 4, dy);
        } else {
            const double p[5][3] = { { cxs + o * 0.3, y, czt }, { cxs + o * 0.3, y, z }, { xp, y, z }, { xp, 0.95, z }, { Q->xo - o * 0.05, 0.95, z } };
            col_pipe(d, r, p, 5, dy);
        }
    }
    if (gw < 0) {
        const double p[3] = { Q->xo, dy, Q->zs + 0.3 };
        hc_push_wall(d, p, o, 0.0);
        pm_place(d->pm, PMK_R_CABINET);
        hc_pop(d);
    }
    col3_box(d, Q->xs - o * 0.1, cy - 0.2 + dy, Q->zs - 0.2, Q->xo + o * 0.5, cy + HR_STEEL_H + 1.2 + dy, Q->tzb + 0.2);
    col3_box(d, Q->xo, ylow - 0.1 + dy, Q->zs - 0.1, Q->xo + o * 0.45, cy + 1.2 + dy, Q->qz0);
    /* (the tower's parts: the house's kit keeps off them) */
    col3_box(d, Q->xi, dy, Q->tzf, Q->xs, Q->ridge + 0.5 + dy, Q->zs + 0.05);
    col3_box(d, Q->xs, dy, Q->zs - 0.05, Q->xo, cy + dy, Q->tzb + 0.05);
    col3_box(d, Q->xe, dy, Q->qz0, Q->qx1, Q->qtop + 0.3 + dy, Q->qz1);
}

/* HM10b3b2: COL5's pipes: straight lengths of the steel pipe between the points (the hip's runs are not square to the rest),
 * a flange over each joint along the way in, short of the ends */
static void col5_pipe(DC *d, float r, const double (*p)[3], int n, double dy) {
    const double o[3] = { 0.0, 0.0, 0.0 }, ey[3] = { 0.0, 1.0, 0.0 }, ez[3] = { 0.0, 0.0, 1.0 };
    for (int i = 0; i + 1 < n; ++i) {
        float q[2][3];
        double dd[3] = { p[i + 1][0] - p[i][0], p[i + 1][1] - p[i][1], p[i + 1][2] - p[i][2] };
        const double l = sqrt(dd[0] * dd[0] + dd[1] * dd[1] + dd[2] * dd[2]);
        if (l < 0.02) continue;
        for (int c = 0; c < 3; ++c) dd[c] /= l;
        /* (each length run on a radius into its joints, so the joint is closed under its flange) */
        const double a = i > 0 ? -r : 0.0, b = i + 2 < n ? r : 0.0;
        for (int c = 0; c < 3; ++c) { q[0][c] = (float)(p[i][c] + dd[c] * a); q[1][c] = (float)(p[i + 1][c] + dd[c] * b); }
        q[0][0] *= (float)d->sx; q[1][0] *= (float)d->sx;
        q[0][1] += (float)dy; q[1][1] += (float)dy;
        hc_push_yz(d, o, ey, ez);
        hr_pipe_big(d->pm, r, (const float (*)[3])q, 2);
        hc_pop(d);
    }
    for (int i = 1; i + 1 < n; ++i) {
        double u0[3], u1[3], l0 = 0.0, l1 = 0.0;
        for (int c = 0; c < 3; ++c) { u0[c] = p[i][c] - p[i - 1][c]; u1[c] = p[i + 1][c] - p[i][c]; l0 += u0[c] * u0[c]; l1 += u1[c] * u1[c]; }
        l0 = sqrt(l0); l1 = sqrt(l1);
        if (l0 < 0.02 || l1 < 0.02) continue;
        const float at[3] = { (float)(d->sx * p[i][0]), (float)(p[i][1] + dy), (float)p[i][2] };
        float dir[3] = { (float)(d->sx * (u0[0] / l0 + u1[0] / l1)), (float)(u0[1] / l0 + u1[1] / l1), (float)(u0[2] / l0 + u1[2] / l1) };
        const float ld = sqrtf(dir[0] * dir[0] + dir[1] * dir[1] + dir[2] * dir[2]);
        if (ld < 1e-3f) continue;
        for (int c = 0; c < 3; ++c) dir[c] /= ld;
        hc_push_yz(d, o, ey, ez);
        hr_pipe_piece(d->pm, PMK_R_FLANGE, r, at, dir);
        hc_pop(d);
    }
}
/* ...the main's roof's top at (x, z), hipped all round (its slopes' least, E at the walls' line rising at its pitch in) */
static double col5_roof_y(const HVol *m, double x, double z) {
    const double t = tan(m->pitch * 0.017453293);
    const double dmin = fmin(fmin(z - m->z0, m->z1 - z), fmin(x - m->x0, m->x1 - x));
    return m->eaves + t * fmax(0.0, dmin);
}
/* COL5's dressing (the lab's mock-up, pmodel_lab --vig colonial5; the plan's HM10b3b2): a lantern on each pier, a downlight
 * under the box; the breeze blocks in the wing's recesses (its front, the upper storey's front and outer side), along its
 * rail and in the low wall's band; [K] the plant box on the ridge, off the middle away from the wing, a Yagi beyond it; two
 * solar panels tilted on the upper storey's slab; three pipes out of the box along the ridge, down the hip on the wing's side,
 * over the eaves and down the end wall into the balcony's floor between its door and the upper storey. */
static void col5_dress(DC *d, const HGraph *g, const HInsert *in, const HColArch *A, double dy) {
    HVol own;
    const HVol *m = home_unit_vol(g, in->vol, in->unit, &own);
    const double o = A->sd, cx = A->cx, fh = A->fh, P = g->plinth;
    const double zrm = 0.5 * (m->z0 + m->z1), ridge = m->top;
    /* the lights */
    for (int s = 0; s < 2; ++s) {
        const double p[3] = { cx + (s ? 0.8 : -0.8) * fh, P + 2.0 + dy, A->zf };
        hc_push_wall(d, p, 0.0, -1.0);
        pm_place(d->pm, PMK_H_LANTERN_IRON);
        hc_pop(d);
    }
    push_at(d, cx, A->yb + dy, A->ze - 0.5 * A->bo, 1.0, 0.0);
    pm_place(d->pm, PMK_R_DOWNLIGHT);
    hc_pop(d);
    /* the breeze blocks: 0.2 m deep in the 0.3 m recesses, the rail's on its kerb, the band's filling its recess */
    const double xl = fmin(A->xw, A->xo), xh = fmax(A->xw, A->xo), gt = A->gt, ut = A->ut;
    push_at(d, xl + 0.3, 0.9 + dy, A->wz0 + 0.12, 1.0, 0.0);
    hr_breeze_twring(d->pm, (float)(xh - xl - 0.6), (float)(gt - 0.65 - 0.9));
    hc_pop(d);
    push_at(d, xl + 0.3, gt + 0.4 + dy, A->uz + 0.12, 1.0, 0.0);
    hr_breeze_twring(d->pm, (float)(xh - xl - 0.6), (float)(ut - 0.8 - gt));
    hc_pop(d);
    if (A->sz1 - A->sz0 > 0.8) {
        push_at(d, A->xo - o * 0.12, gt + 0.5 + dy, A->sz0, 0.0, 1.0);
        hr_breeze_twring(d->pm, (float)(A->sz1 - A->sz0), (float)(ut - 1.0 - gt));
        hc_pop(d);
    }
    {
        const double K = COL5_RAIL_K, Dd = COL5_RAIL_D, fa = o > 0.0 ? A->xw + 0.05 : A->xo + Dd, fb = o > 0.0 ? A->xo - Dd : A->xw - 0.05;
        push_at(d, fa, gt + K + dy, A->wz0 + 0.075, 1.0, 0.0);
        hr_breeze_twring(d->pm, (float)(fb - fa), COL5_RAIL_B);
        hc_pop(d);
        push_at(d, A->xo - o * 0.075, gt + K + dy, A->wz0 + Dd, 0.0, 1.0);
        hr_breeze_twring(d->pm, (float)(A->uz - A->wz0 - Dd), COL5_RAIL_B);
        hc_pop(d);
    }
    if (A->bw > 0.0f) {
        push_at(d, A->bx0, 0.2 + dy, A->ez0 + 0.1, 1.0, 0.0);
        hr_breeze_twring(d->pm, A->bw, 0.5f);
        hc_pop(d);
    }
    /* the solar panels on the upper storey's slab, tilted 15 degrees to the street on their back legs, where the slab is
     * long enough for them */
    {
        const double a = 15.0 * 0.017453293, ca = cos(a), sa = sin(a), y0 = ut + COL5_PARA + 0.05, pl = HR_PANEL_L + 0.02;
        const double ey[3] = { 0.0, ca, -sa }, ez[3] = { 0.0, sa, ca }, px = 0.5 * (xl + xh);
        for (int k = 0; k < 2; ++k) {
            const double z = A->uz + 0.6 + 2.2 * k;
            if (z + pl * ca > A->wz1 - 0.2) break;
            const double org[3] = { px, y0 + dy, z };
            hc_push_yz(d, org, ey, ez);
            hr_solar_flush(d->pm, 1, 1);
            hc_pop(d);
            for (int s = 0; s < 2; ++s) {
                const double lx = px + (s ? 0.42 : -0.42), lz = z + (pl - 0.1) * ca, lh = (pl - 0.1) * sa;
                push_at(d, lx, y0 - 0.05 + dy, lz, 1.0, 0.0);
                pm_scale(d->pm, 0.75f, (float)(lh + 0.05), 0.75f);
                pm_place(d->pm, PMK_R_FRAME_POST);
                hc_pop(d);
            }
        }
        col3_box(d, A->xw - o * 0.1, gt - 0.4 + dy, A->wz0 - 0.4, A->xo + o * 0.4, y0 + 1.0 + dy, A->wz1 + 0.2);
    }
    /* the plant box on the ridge, off the middle away from the wing, its foot down in the ridge; the Yagi beyond it on the
     * ridge's run (its foot on the roof) */
    const double bx = cx - o * 0.1, hw = 0.5 * HR_PBOX_W, bfoot = ridge - 0.5;
    {
        const double p[3] = { bx, bfoot + dy, zrm };
        hc_push_wall(d, p, 0.0, -1.0);
        pm_place(d->pm, PMK_R_PLANT_BOX);
        hc_pop(d);
        double ax = bx - o * 1.7;
        const double rx0 = m->x0 + 0.5 * (m->z1 - m->z0) + 0.15, rx1 = m->x1 - 0.5 * (m->z1 - m->z0) - 0.15;
        if (rx1 > rx0) ax = fmax(rx0, fmin(rx1, ax));
        if (fabs(ax - bx) >= hw + 0.3) {
            push_at(d, ax, col5_roof_y(m, ax, zrm) - 0.05 + dy, zrm, 1.0, 0.0);
            pm_place(d->pm, PMK_R_AERIAL_YAGI);
            hc_pop(d);
        }
        col3_box(d, fmin(bx - hw, ax) - 0.8, bfoot - 0.2 + dy, zrm - 1.2, fmax(bx + hw, ax) + 0.8, ridge + 2.6 + dy, zrm + 1.2);
    }
    /* the pipes: out of the box's side towards the wing along the ridge to its end, down the hip to over the eaves in front
     * of the upper storey, through them and down the end wall into the balcony's floor */
    for (int k = 0; k < 3; ++k) {
        const float r = k ? 0.045f : 0.06f;
        const double zp = zrm - 0.25 + 0.12 * k, zd = A->uz - 0.1 - 0.12 * k, cl = 0.2 + r;
        const double xh = A->xw - o * fmin(zp - m->z0, m->z1 - zp);   /* (the hip's line at zp) */
        const double x2 = A->xw - o * 0.3, x3 = A->xw + o * 0.15;
        const double p[6][3] = {
            { bx + o * hw, col5_roof_y(m, bx + o * hw, zp) + cl, zp },
            { xh, col5_roof_y(m, xh, zp) + cl, zp },
            { x2, col5_roof_y(m, x2, zd) + cl, zd },
            { x3, m->eaves - tan(m->pitch * 0.017453293) * 0.15 + cl, zd },
            { x3, gt + 0.02, zd },
        };
        col5_pipe(d, r, p, 5, dy);
    }
    col3_box(d, fmin(bx, A->xw + o * 0.4), m->eaves - 0.6 + dy, fmin(zrm - 0.5, A->uz - 0.6), fmax(bx, A->xw + o * 0.4), ridge + 0.8 + dy, zrm + 0.3);
    col3_box(d, A->xw - o * 0.1, gt + dy, A->uz - 0.5, A->xw + o * 0.35, m->eaves + 0.6 + dy, A->uz);
    /* the frame's low walls and landing (the kit's bins and clutter off them) */
    col3_box(d, cx - o * (fh + 0.05 + COL5_WALL_W) - 0.1, dy, A->zf - COL5_WALL_PAST - 0.1, cx - o * (fh + 0.05) + 0.1, COL5_WALL_H + 0.5 + dy, m->z0);
    if (A->eL > 0.0f) col3_box(d, A->ea, dy, A->ez0 - 0.2, A->ea + o * A->eL, COL5_EWALL_H + 0.5 + dy, A->zf + 0.4);
    col3_box(d, cx - A->R - 0.3, dy, A->zf - COL5_LAND - 0.3 * 4 - 0.1, cx + A->R + 0.3, P + 2.5 + dy, A->zf);
}

/* COL3's dressing (the lab's mock-up, pmodel_lab --vig colonial3; the plan's HM10b3a): downlights under the slab and the
 * garage's eaves, a lantern on the breast under the slab; the header tank on the stack's cap; the steel tank on its stand on
 * the main's back slope and the expansion vessel on its frame beyond it; their pipes (the vessel to the tank twice, the tank
 * over the roof beside the stack into the header's lid, its valve; the header's stub down onto the glass room's flat roof;
 * two down the stack's back, one through the slab to the ground with its valve and the meter, one into the slab; one out of
 * the gable into the slab); the solar tubes on the rear wing's outer slope; the aircon on its pad by the garage. */
static void col3_dress(DC *d, const HGraph *g, const HInsert *in, const HColStone *S, double dy) {
    HVol own;
    const HVol *m = home_unit_vol(g, in->vol, in->unit, &own);
    const double o = S->out, xw = S->xw, xb = S->xb, t = tan(m->pitch * 0.017453293);
    const double zr = 0.5 * (m->z0 + m->z1), D = m->z1 - m->z0, Wm = m->x1 - m->x0, ridge = m->eaves + t * 0.5 * D;
    /* the lights */
    for (int k = 0; k < 2; ++k) {
        push_at(d, xb + o * 0.85, S->foot + dy, k ? S->rz1 - 0.6 : S->rz0 + 0.5, 1.0, 0.0);
        pm_place(d->pm, PMK_R_DOWNLIGHT);
        hc_pop(d);
    }
    {
        const double p[3] = { xb, 1.9 + dy, S->rz1 - 0.4 };
        hc_push_wall(d, p, o, 0.0);
        pm_place(d->pm, PMK_H_LANTERN_IRON);
        hc_pop(d);
        col3_box(d, xb, 1.4 + dy, S->rz1 - 0.6, xb + o * 0.35, 2.3 + dy, S->rz1 - 0.2);
    }
    const HVol *gv = S->wing >= 0 ? &g->vol[S->wing] : NULL;
    if (gv) {
        const double gin = o > 0.0 ? gv->x0 : gv->x1, gw = gv->x1 - gv->x0, gy = gv->eaves - tan(gv->pitch * 0.017453293) * 0.15 - SLAB_T;
        for (int k = 0; k < 3; ++k) {
            const double a = 1.0 + 2.0 * k;
            if (a > gw - 0.5) break;
            push_at(d, gin + o * a, gy + dy, gv->z0 - 0.15, 1.0, 0.0);
            pm_place(d->pm, PMK_R_DOWNLIGHT);
            hc_pop(d);
        }
        /* the aircon on its pad at the garage's outer side, near its back */
        const double gx = o > 0.0 ? gv->x1 : gv->x0, az = gv->z1 - 0.65;
        const double p[3] = { gx, dy, az };
        hc_push_wall(d, p, o, 0.0);
        pm_place(d->pm, PMK_R_AC_PAD);
        pm_translate(d->pm, 0.0f, HR_AC_PAD_H, 0.15f);
        pm_place(d->pm, PMK_R_AIRCON);
        hc_pop(d);
        col3_box(d, gx, dy, az - 0.55, gx + o * (HR_AC_PAD_D + 0.05), HR_AC_PAD_H + HR_AC_H + 0.1 + dy, az + 0.55);
    }
    /* the header tank on the cap, along z, its stub out over the glass room's side */
    const double hx = 0.5 * (xw + xb), hz = 0.5 * (S->zs + S->zb), cap = S->cap;
    {
        const double p[3] = { hx, cap + dy, hz }, ey[3] = { 0.0, 1.0, 0.0 }, ez[3] = { o, 0.0, 0.0 };
        hc_push_yz(d, p, ey, ez);
        pm_place(d->pm, PMK_R_HEADER_TANK);
        hc_pop(d);
    }
    /* the steel tank on its stand on the back slope, the vessel on its frame beyond it (the hip's way) */
    const double tx = xw - o * fmin(4.4, 0.55 * Wm), tz = zr + fmin(2.1, 0.29 * D), hp = 0.5 * (HR_STAND_W + 0.16) - 0.06;
    double foot[4], fmax4 = -1e30;
    for (int k = 0; k < 4; ++k) {
        foot[k] = col3_roof_y(m, tx + (k & 1 ? hp : -hp), tz + (k & 2 ? hp : -hp));
        fmax4 = fmax(fmax4, foot[k]);
    }
    const double ttop = fmax(ridge - 0.05, fmax4 + 0.25), ty = ttop + HR_STAND_TOP, tr = 0.5 * HR_STEEL_D;
    for (int k = 0; k < 4; ++k) {
        push_at(d, tx + (k & 1 ? hp : -hp), foot[k] + dy, tz + (k & 2 ? hp : -hp), 1.0, 0.0);
        pm_scale(d->pm, 0.75f, (float)(ttop - foot[k]), 0.75f);
        pm_place(d->pm, PMK_R_FRAME_POST);
        hc_pop(d);
    }
    push_at(d, tx, ttop + dy, tz, 1.0, 0.0);
    pm_place(d->pm, PMK_R_STAND_TOP);
    pm_translate(d->pm, 0.0f, HR_STAND_TOP, 0.0f);
    hr_tank(d->pm, 1, 1.0f, 0.0f);
    hc_pop(d);
    col3_box(d, tx - 0.8, fmax4 - 0.3 + dy, tz - 0.8, tx + 0.8, ty + HR_STEEL_H + 0.1 + dy, tz + 0.8);
    const double dfar = o > 0.0 ? tx - m->x0 : m->x1 - tx;
    const double vx = tx - o * fmin(2.8, dfar - 2.0), vz = zr + 0.7, vb = ridge + 0.3;
    const int vessel = fabs(vx - tx) >= 1.5;
    if (vessel) {
        for (int s = 0; s < 2; ++s) {
            const double x = vx + (s ? 0.54 : -0.54), za = vz - 0.4, zb = vz + 0.4;
            push_at(d, x, vb + dy, za, 0.0, 1.0);
            pm_scale(d->pm, (float)(zb - za), 1.0f, 1.0f);
            pm_place(d->pm, PMK_R_FRAME_BEAM);
            hc_pop(d);
            for (int e = 0; e < 2; ++e) {
                const double z = e ? zb - 0.05 : za + 0.05, fy = col3_roof_y(m, x, z), top = vb - HR_BEAM_H;
                if (top - fy < 0.03) continue;
                push_at(d, x, fy + dy, z, 1.0, 0.0);
                pm_scale(d->pm, 1.0f, (float)(top - fy), 1.0f);
                pm_place(d->pm, PMK_R_FRAME_POST);
                hc_pop(d);
            }
        }
        push_at(d, vx, vb + dy, vz, o, 0.0);
        pm_place(d->pm, PMK_R_VESSEL);
        hc_pop(d);
        col3_box(d, vx - 1.0, col3_roof_y(m, vx, vz + 0.4) - 0.2 + dy, vz - 0.6, vx + 1.0, vb + HR_VES_Y + HR_VES_R + 0.5 + dy, vz + 0.6);
        /* the vessel to the tank, twice */
        const double yn = vb + HR_VES_Y + HR_VES_R + 0.13, ya = ty + 1.2, yb2 = ty + 1.42;
        const double pa[5][3] = { { vx + o * 0.648, yn, vz }, { vx + o * 0.648, ya, vz }, { tx - o * 0.7, ya, vz }, { tx - o * 0.7, ya, tz }, { tx - o * (tr - 0.02), ya, tz } };
        col_pipe_n(d, 0.05f, pa, 5, dy);
        const double pb[5][3] = { { vx - o * 0.648, yn, vz }, { vx - o * 0.648, yb2, vz }, { vx - o * 0.648, yb2, tz + 0.75 }, { tx, yb2, tz + 0.75 }, { tx, yb2, tz + tr - 0.02 } };
        col_pipe_n(d, 0.04f, pb, 5, dy);
    }
    /* the tank over the roof beside the stack into the header's lid, its valve */
    {
        const double zl = hz - 0.2, xl = hx - o * 0.2, yl = cap + HR_HDR_H + 0.03, yp = ty + 0.75, xr = xw - o * 0.25;
        const double pc[6][3] = { { tx + o * (tr - 0.02), yp, tz }, { xr, yp, tz }, { xr, yp, zl }, { xr, yl + 0.3, zl }, { xl, yl + 0.3, zl }, { xl, yl, zl } };
        col_pipe_n(d, 0.05f, pc, 6, dy);
        col_pipe_piece(d, PMK_R_VALVE, 0.05f, xr, yp + 0.5, zl, dy);
        col3_box(d, xr - 0.15, yp - 0.15 + dy, zl - 0.15, xr + 0.15, yl + 0.45 + dy, tz + 0.15);
    }
    /* the header's stub down onto the glass room's flat roof (its stub along the tank: the frame's x, d->sx o z) */
    {
        const double zs = hz - d->sx * o * HR_HDR_STUB_X, xs = hx + o * (0.5 * HR_HDR_D + 0.1), xd = xb + o * 0.25;
        const double zt = fmin(S->rz1 - 0.1, fmax(S->zk + 0.15, zs));
        const double pd[4][3] = { { xs, cap + 0.2, zs }, { xd, cap + 0.2, zs }, { xd, cap + 0.2, zt }, { xd, S->yt + 0.1, zt } };
        col_pipe_n(d, 0.045f, pd, 4, dy);
    }
    /* two down the stack's back from the header (one through the slab to the ground, its valve and the meter; one into the
     * slab), one out of the gable into the slab */
    {
        const double zbk = S->zb + 0.17, zt = hz + 0.5 * HR_HDR_L - 0.03, yt = cap + 0.25;
        const double d1[3][3] = { { hx + o * 0.25, yt, zt }, { hx + o * 0.25, yt, zbk }, { hx + o * 0.25, 0.02, zbk } };
        col_pipe_n(d, 0.05f, d1, 3, dy);
        col_pipe_piece(d, PMK_R_VALVE, 0.05f, hx + o * 0.25, 1.1, zbk, dy);
        const double d2[3][3] = { { hx - o * 0.25, yt - 0.08, zt }, { hx - o * 0.25, yt - 0.08, zbk }, { hx - o * 0.25, S->floor, zbk } };
        col_pipe_n(d, 0.04f, d2, 3, dy);
        const double d3[3][3] = { { xw, m->eaves + 0.5, zbk + 0.35 }, { xw + o * 1.25, m->eaves + 0.5, zbk + 0.35 }, { xw + o * 1.25, S->floor, zbk + 0.35 } };
        col_pipe_n(d, 0.05f, d3, 3, dy);
        const double p[3] = { xw, 0.9 + dy, zbk + 0.6 };
        hc_push_wall(d, p, o, 0.0);
        pm_place(d->pm, PMK_R_METER);
        hc_pop(d);
        col3_box(d, xw, dy, zbk - 0.15, xw + o * 1.45, cap + 0.4 + dy, zbk + 0.85);
    }
    /* the solar tubes on the rear wing's outer slope (its wall flush with the end wall) */
    for (int i = 0; i < g->nvol; ++i) {
        const HVol *w = &g->vol[i];
        if (w->unit != in->unit || w->role != HV_OUTRIGGER || fabs((o > 0.0 ? w->x1 : w->x0) - xw) > 0.05) continue;
        const double a = w->pitch * 0.017453293, s0 = 0.3;
        const double org[3] = { xw - o * s0 * cos(a), w->eaves + s0 * sin(a) + 0.004 + dy, w->z0 + 0.44 * (w->z1 - w->z0) };
        const double ey[3] = { o * sin(a), cos(a), 0.0 }, ez[3] = { -o * cos(a), sin(a), 0.0 };
        hc_push_yz(d, org, ey, ez);
        pm_place(d->pm, PMK_R_SOLAR_TUBES);
        hc_pop(d);
        col3_box(d, xw + o * 0.2, w->eaves - 0.1 + dy, org[2] - 1.0, xw - o * 2.2, w->eaves + 1.8 + dy, org[2] + 1.0);
        break;
    }
}

/* A face's grilles (a cage's): pieces about a metre wide over len along the wall from s0 (its frame: the wall at p0 facing
 * (mx, mz), the way along it e), h tall from y */
static void cage_face(DC *d, double px, double pz, double ex, double ez, double mx, double mz, double len, double y, double h) {
    const int n = (int)fmax(1.0, floor(len / 1.0 + 0.5));
    const double w = len / n;
    for (int k = 0; k < n; ++k) {
        const double c = (k + 0.5) * w, p[3] = { px + ex * c, y, pz + ez * c };
        hc_push_wall(d, p, mx, mz);
        pm_scale(d->pm, (float)w, (float)h, 1.0f);
        pm_place(d->pm, PMK_H_GRILLE);
        hc_pop(d);
    }
}

/* what a region's owners hang under and put on top of their boxes: lights under, plants over the top's edge */
static void region_dress(int region, float *light, float *trail) {
    switch (region) {
    case PLAN_REGION_EAS: case PLAN_REGION_SEA: case PLAN_REGION_SAS: case PLAN_REGION_MENA: case PLAN_REGION_LAT: *light = 0.75f; *trail = 0.35f; break;
    case PLAN_REGION_SEU: *light = 0.6f; *trail = 0.45f; break;
    case PLAN_REGION_SSA: *light = 0.35f; *trail = 0.2f; break;
    default: *light = 0.5f; *trail = 0.25f; break;
    }
}
void hc_region_dress(int region, float *light, float *trail) { region_dress(region, light, trail); }

/* HM5c2c1: a steel rail up a flight's open edge `out` from the wall: posts every metre or so on the treads, a top rail and a
 * middle one along the slope */
/* a point a along a stair's wall, `out` out of it, in the row's frame */
static void wall_pt(const HInsert *in, double a, double out, double *x, double *z) {
    float fx, fz;
    home_ins_point(in, (float)a, (float)out, &fx, &fz);
    *x = fx; *z = fz;
}

static void flight_rail(DC *d, const HInsert *in, const HFlight *f, float t, double out, double dy) {
    float ex, ez, nx, nz;
    home_ins_axes(in, &ex, &ez, &nx, &nz);
    const int step = (int)fmax(1.0, floor(1.15 / t + 0.5));
    int at[32], np = 0;
    for (int i = 1; i <= f->n && np < 31; i += step) at[np++] = i;
    if (at[np - 1] != f->n) at[np++] = f->n;
    for (int k = 0; k < np; ++k) {
        const double a = f->xa + f->s * ((at[k] - 1) * t + 0.06), y = f->ya + at[k] * f->h;
        double x, z;
        wall_pt(in, a, out, &x, &z);
        push_at(d, x, y + dy, z, ex, ez);
        pm_scale(d->pm, 0.5f, STAIR_UP, 0.5f);
        pm_place(d->pm, PMK_R_FRAME_POST);
        hc_pop(d);
    }
    const double xa = f->xa + f->s * 0.06, ya = f->ya + f->h, xb = f->xa + f->s * ((f->n - 1) * t + 0.06), yb = f->ya + f->n * f->h;
    const double L = hypot(xb - xa, yb - ya);
    if (L < 0.3) return;
    double px, pz;
    wall_pt(in, xa, out, &px, &pz);
    for (int q = 0; q < 2; ++q) {
        const double up = q ? 0.48 : STAIR_UP;
        const double p[3] = { px, ya + up + dy, pz }, ey[3] = { (xb - xa) / L * ex, (yb - ya) / L, (xb - xa) / L * ez }, ez3[3] = { nx, 0.0, nz };
        hc_push_yz(d, p, ey, ez3);
        pm_scale(d->pm, 0.6f, (float)L, 0.6f);
        pm_place(d->pm, PMK_R_PIPE_FE);
        hc_pop(d);
    }
}

/* HM5c2c1: a stair's dressing: rails where it has no upstands (a steel stair's, a concrete one's on a kerb) up its flights'
 * open edges and round its landings; a bulkhead over each door */
static void dress_stair(DC *d, const HInsert *in, int idx) {
    const HGraph *g = d->g;
    const int u = in->unit;
    const double dy = d->C->dy ? d->C->dy[u] : 0.0;
    HFlight fl[6];
    HLanding la[6];
    int nf, nl;
    float t;
    if (!home_stair_parts(g, in, fl, &nf, la, &nl, &t)) return;
    const uint32_t h = hash_combine(g->unit[u].seed, 0x1C3A0u + (uint32_t)idx * 7919u);
    const HCharSet *cs = &d->C->cs[u];
    const int rails = in->cage || !in->screen;
    float ex, ez, nx, nz;
    home_ins_axes(in, &ex, &ez, &nx, &nz);
    double x, z;
    for (int i = 0; i < nf && rails; ++i) {
        const HFlight *f = &fl[i];
        /* the open edge: a straight flight's or an outer lane's outside, the lane against the wall's spine side */
        flight_rail(d, in, f, t, f->o1 - 0.04, dy);
    }
    for (int i = 0; i < nl && rails; ++i) {
        const HLanding *l = &la[i];
        wall_pt(in, l->x0, l->d - 0.04, &x, &z);
        push_at(d, x, l->y + dy, z, ex, ez);
        hr_rail(d->pm, l->x1 - l->x0);
        hc_pop(d);
        const double xe = l->xFree < 0.5 * (l->x0 + l->x1) ? l->x0 + 0.04 : l->x1 - 0.04;
        wall_pt(in, xe, 0.0, &x, &z);
        push_at(d, x, l->y + dy, z, nx, nz);
        hr_rail(d->pm, l->d - 0.08f);
        hc_pop(d);
    }
    int fk[4];
    float fx[4];
    const int nd = home_insert_doors(g, in, fk, fx, 4);
    for (int k = 0; k < nd; ++k) {
        wall_pt(in, fx[k], 0.0, &x, &z);
        const double p[3] = { x, g->plinth + fk[k] * g->storeyH + INS_DOOR_H + 0.22 + dy, z };
        hc_push_wall(d, p, nx, nz);
        pm_place(d->pm, PMK_R_BULKHEAD);
        hc_pop(d);
    }
}

/* The members' dressing (HM5c2b): a strip's lattice; a frame's planters trailing over its shelves, a screen in one of its
 * cells, lights under its head; plants over a hexagon's sill. Every member's box is kept clear by the retrofit layer. */
static void dress_members(DC *d, const HInsert *in, int idx) {
    const HGraph *g = d->g;
    const Ctx *C = d->C;
    const int u = in->unit;
    const double dy = C->dy ? C->dy[u] : 0.0;
    HMember M[HG_MAX_MEMBERS];
    const int n = home_insert_members(g, in, M, HG_MAX_MEMBERS);
    float y0, y1;
    home_insert_span(g, in, &y0, &y1);
    const uint32_t h = hash_combine(g->unit[u].seed, 0x1C2F0u + (uint32_t)idx * 7919u);
    const HCharSet *cs = &C->cs[u];
    const float keep = cs->upkeep == HK_RUNDOWN ? 0.5f : cs->upkeep == HK_TIRED ? 0.8f : 1.0f;
    float light, trail;
    region_dress(g->region, &light, &trail);
    const double D = in->depth, dc = in->depth - 0.5 * in->t;
    hc_begin(d, u);
    if (in->kind == HI_STAIRS) dress_stair(d, in, idx);
    if (in->kind == HI_SCREEN) {
        /* the lattice between the posts, in their plane */
        const double xa = in->x0 + in->w, xb = in->x1 - in->w;
        const double ya = y0 + (in->s0 == 0 ? 0.25 : in->w), yb = y1 - in->w;
        if (xb - xa > 0.3 && yb - ya > 0.5) {
            push_at(d, xa, ya + dy, in->z - dc, 1.0, 0.0);
            hr_breeze(d->pm, in->shape == HIS_STRIP_STAR ? 2 : in->screen, (float)(xb - xa), (float)(yb - ya));
            hc_pop(d);
        }
    }
    if (in->kind == HI_FRAME) {
        /* planters along the shelves' fronts */
        for (int k = 0; k < n && !cs->lean; ++k) {
            const HMember *e = &M[k];
            if (e->role != HMR_SHELF || e->axis != HMB_ELEV || e->a1 < D - 0.05f) continue;
            float x0, x1, ya, yb, d0, d1;
            member_bounds(e, &x0, &x1, &ya, &yb, &d0, &d1);
            if (yb > y1 - 0.25f || hf(h, 10u + (uint32_t)k) >= fminf(0.9f, trail * keep * 1.8f)) continue;
            const double len = fmin(x1 - x0 - 0.5, 0.8 + 1.8 * hf(h, 40u + (uint32_t)k));
            const double x = d->sx > 0.0 ? x1 - 0.25 : x0 + 0.25;
            const double p[3] = { x, yb + dy, in->z - d1 + 0.02 };
            hc_push_wall(d, p, 0.0, -1.0);
            hr_trail(d->pm, (float)len, 0.4f + 0.7f * hf(h, 70u + (uint32_t)k), home_trail_species(g->style, h + (uint32_t)k));
            hc_pop(d);
        }
        /* a screen in one storey's cell of a portal or a lean-to frame, at its plane */
        if (in->screen && (in->shape == HIS_PORTAL || in->shape == HIS_CHAMFER || in->shape == HIS_LEAN)) {
            float lv[8];
            int nl = 0;
            lv[nl++] = in->s0 == 0 ? 0.0f : y0 + fmaxf(in->w, 0.25f);
            for (int k = in->s0 + 1; k <= in->s1 && nl < 6; ++k) lv[nl++] = floor_y(g, k) - 0.2f;
            lv[nl++] = y1 - in->w;
            const int band = (int)(hf(h, 2u) * (float)(nl - 1)) % (nl - 1);
            double ya = lv[band] + (band ? 0.22 : 0.0), yb = lv[band + 1];
            double xa = in->x0 + in->w + 0.02, xb = in->x1 - in->w - 0.02;
            if (in->shape == HIS_LEAN) {
                /* clear of the raked leg over the whole band */
                const float L = fminf(fabsf(in->lean), 0.5f * (in->x1 - in->x0) - 1.2f * in->w);
                if (in->lean >= 0.0f) xb -= L + 0.1; else xa += L + 0.1;
            }
            if (hf(h, 3u) < 0.5f) { if (hf(h, 4u) < 0.5f) xb = 0.5 * (xa + xb); else xa = 0.5 * (xa + xb); }
            if (xb - xa > 0.6 && yb - ya > 0.8) {
                push_at(d, xa, ya + dy, in->z - dc, 1.0, 0.0);
                hr_breeze(d->pm, strip_star(g->style) ? 2 : (int)(h & 1u), (float)(xb - xa), (float)(yb - ya));
                hc_pop(d);
            }
        }
        /* downlights under its head */
        if (!cs->lean && in->shape != HIS_APEX && hf(h, 5u) < light * keep * (0.6f + 0.6f * g->affluence)) {
            const int nl = in->x1 - in->x0 > 2.6f ? 3 : 2;
            for (int k = 0; k < nl; ++k) {
                push_at(d, in->x0 + (in->x1 - in->x0) * (k + 1) / (nl + 1), y1 - in->w + dy, in->z - dc, 1.0, 0.0);
                pm_place(d->pm, PMK_R_DOWNLIGHT);
                hc_pop(d);
            }
        }
    }
    if (in->kind == HI_HEX && !cs->lean) {
        /* plants over some hexagons' lower sides (the Georgian sheet's panel 6) */
        for (int k = 0; k < n; ++k) {
            const HMember *e = &M[k];
            if (e->role != HMR_GLASS || hf(h, 20u + (uint32_t)k) >= fminf(0.8f, trail * keep * 1.6f)) continue;
            float x0, x1, ya, yb, d0, d1;
            member_bounds(e, &x0, &x1, &ya, &yb, &d0, &d1);
            const double len = 0.5 * (x1 - x0);
            const double x = d->sx > 0.0 ? 0.5 * (x0 + x1) + 0.5 * len : 0.5 * (x0 + x1) - 0.5 * len;
            const double p[3] = { x, ya + dy, in->z - D + 0.03 };
            hc_push_wall(d, p, 0.0, -1.0);
            hr_trail(d->pm, (float)len, 0.3f + 0.5f * hf(h, 50u + (uint32_t)k), home_trail_species(g->style, h ^ (uint32_t)k));
            hc_pop(d);
        }
    }
    hc_done(d);
    d->D->st.inserts++;
    /* the retrofit layer keeps clear of every member */
    for (int k = 0; k < n; ++k) {
        float a0, a1, ya, yb, d0, d1, x0, x1, z0, z1;
        member_bounds(&M[k], &a0, &a1, &ya, &yb, &d0, &d1);
        ins_box(in, a0, a1, d0, d1, &x0, &x1, &z0, &z1);
        const double lo[3] = { x0 - 0.08, ya + dy - 0.1, z0 - 0.1 }, hi[3] = { x1 + 0.08, yb + dy + 0.1, z1 + 0.05 };   /* (the front's pads as HM5c2b had them) */
        hc_occupy(d, lo, hi);
    }
}

/* HM10b4a1: CR2's dressing (the lab's mock-up, pmodel_lab --vig craftsman2; home.h CR2_*): the timber louvre panel in front of the
 * box's glass from the inner wall to the mullion; three downlights under its soffit's reach; on the deck the sliding glass hatch
 * (its lid sliding back towards the gable's far end) over the stair up from the attic, the rail round its open sides, the solar
 * awning over it; [K] two steel tanks and an aerial on the box's roof, the big pipe from the outer tank back and out past the box's
 * outer face, down it behind the side glass through the slab's edge, forward under the box and down to the ground, a flange on
 * each leg, the meter beside its foot (clear of the block's windows). */
static void cr2_dress(DC *d, const HGraph *g, const HInsert *in, const HCrAdd *A, double dy) {
    const double o = A->o, sx = d->sx, bw = CR2_BOX_F * A->W;
    const uint32_t h = hash_combine(g->unit[in->unit].seed, 0x1C4D0u);
    /* the louvres (the HM10 box's stained timber: brown, a third black) */
    {
        const double lx0 = fmin(A->xi + o * CR2_FRAME, A->xl), lx1 = fmax(A->xi + o * CR2_FRAME, A->xl), zl = A->zf + CR2_GLASS_SET - 0.02;
        const double p[3] = { sx > 0.0 ? lx1 : lx0, A->sill + dy, zl };
        hc_push_wall(d, p, 0.0, -1.0);
        pm_scale(d->pm, (float)(lx1 - lx0), (float)(A->head - A->sill), 1.0f);
        const uint8_t part0 = d->pm->part;
        d->pm->part = hash_float(hash_combine(h, 1u)) < 0.67f ? HYARD_BROWN : HYARD_BLACK;
        pm_place(d->pm, PMK_R_LOUVRE_DOOR);
        d->pm->part = part0;
        hc_pop(d);
    }
    /* the soffit's lights, over the veranda's roof */
    for (int k = 0; k < 3; ++k) {
        push_at(d, A->xi + o * (0.8 + (bw - 1.6) * k / 2.0), A->bs + dy, A->zf + 0.45, 1.0, 0.0);
        pm_place(d->pm, PMK_R_DOWNLIGHT);
        hc_pop(d);
    }
    /* the deck's hatch, its rail and its awning */
    const double dk = A->dk + dy, zm = A->z0 + 1.9;
    push_at(d, A->xi - o * CR2_HATCH_IN, dk, zm, 0.0, o * sx);
    pm_place(d->pm, PMK_R_HATCH);
    hc_pop(d);
    {
        const double xa = fmin(A->dxo + o * 0.06, A->xi - o * 0.04), xb = fmax(A->dxo + o * 0.06, A->xi - o * 0.04);
        push_at(d, xa, dk, A->dzf + 0.06, 1.0, 0.0);
        hr_rail(d->pm, (float)(xb - xa));
        hc_pop(d);
        push_at(d, xa, dk, A->dzb - 0.06, 1.0, 0.0);
        hr_rail(d->pm, (float)(xb - xa));
        hc_pop(d);
        push_at(d, A->dxo + o * 0.06, dk, A->dzf + 0.06, 0.0, 1.0);
        hr_rail(d->pm, (float)(A->dzb - A->dzf - 0.12));
        hc_pop(d);
        const double ax0 = A->dxo + o * 0.25, ax1 = A->xi - o * 0.3, az0 = A->dzf + 0.25, az1 = A->dzb - 0.3;
        push_at(d, 0.5 * (ax0 + ax1), dk, 0.5 * (az0 + az1), 1.0, 0.0);
        hr_solar_awning(d->pm, (float)fabs(ax1 - ax0), (float)(az1 - az0), CR2_AWN_H, 0.35f, 1);
        hc_pop(d);
        const double lo[3] = { fmin(A->dxo, A->xi) - 0.4, dk - 0.2, A->dzf - 0.4 }, hi[3] = { fmax(A->dxo, A->xi) + 0.4, dk + CR2_AWN_H + 0.3, A->dzb + 0.4 };
        hc_occupy(d, lo, hi);
    }
    /* [K] the tanks and the aerial on the box's roof */
    const double rt = A->slab + dy;
    const double tx[2] = { A->xi + o * 0.35 * bw, A->xi + o * 0.68 * bw }, tz[2] = { A->zb - 1.3, A->zb - 1.0 }, ts[2] = { 1.0, 1.15 };
    for (int k = 0; k < 2; ++k) {
        push_at(d, tx[k], rt, tz[k], 1.0, 0.0);
        hr_tank(d->pm, 1, (float)ts[k], 0.0f);
        hc_pop(d);
    }
    push_at(d, A->xi + o * 0.6, rt, A->zb - 0.45, cos(0.3), sin(0.3));
    pm_place(d->pm, PMK_R_AERIAL_YAGI);
    hc_pop(d);
    {
        const double lo[3] = { fmin(A->xi, A->xe) - 0.4, rt - 0.5, A->zf - 0.4 }, hi[3] = { fmax(A->xi, A->xe) + 0.4, rt + HR_STEEL_H * 1.15 + 1.4, A->zb + 0.4 };
        hc_occupy(d, lo, hi);
    }
    /* [K] the big pipe: out of the outer tank at its top, back to behind the side glass, out past the box's outer face, down it
     * (through the slab's edge) to under the box, forward along the block's wall and down to the ground in front of its window */
    {
        const double R = 0.1, xs = A->xe + o * 0.16, ya = rt + 1.3, ye = A->bs - 0.25, zp = A->zb - 0.35;
        const double wm[2] = { o, 0.0 }, at = o * A->xe;
        /* (the drop: forward under the box, clear of the block's windows (s along its face's e = (0, o): o z)) */
        double zd = A->z0 + 0.45;
        for (int k = 0; k < 4 && hc_window_near(d, wm, at, o * zd, 0.0 + dy, ye + dy, 0.25); ++k) zd += 0.5;
        const double p[6][3] = { { tx[1], ya, tz[1] }, { tx[1], ya, zp }, { xs, ya, zp }, { xs, ye + dy, zp }, { xs, ye + dy, zd }, { xs, 0.05 + dy, zd } };
        col_pipe_n(d, (float)R, p, 6, 0.0);
        const double f0[2] = { rt - 0.6, 2.6 + dy }, fz[2] = { zp, zd };
        for (int k = 0; k < 2; ++k) col_pipe_piece(d, PMK_R_FLANGE, (float)R, xs, f0[k], fz[k], 0.0);
        const double lo[3] = { fmin(A->xe, xs) - 0.25, dy, fmin(zd, zp) - 0.25 }, hi[3] = { fmax(A->xe, xs) + 0.25, ya + 0.3, fmax(zd, zp) + 0.25 };
        hc_occupy(d, lo, hi);
        /* the meter beside its foot, back from it (else forward) clear of the windows */
        double zm2 = zd + 0.45;
        if (hc_window_near(d, wm, at, o * zm2, 0.8 + dy, 1.5 + dy, 0.2)) zm2 = zd - 0.45;
        if (zm2 > A->z0 + 0.25 && !hc_window_near(d, wm, at, o * zm2, 0.8 + dy, 1.5 + dy, 0.2)) {
            const double q[3] = { A->xe, 0.9 + dy, zm2 };
            hc_push_wall(d, q, o, 0.0);
            pm_place(d->pm, PMK_R_METER);
            hc_pop(d);
            const double lo2[3] = { fmin(A->xe, A->xe + o * 0.3), 0.6 + dy, zm2 - 0.3 }, hi2[3] = { fmax(A->xe, A->xe + o * 0.3), 1.6 + dy, zm2 + 0.3 };
            hc_occupy(d, lo2, hi2);
        }
    }
}

/* HM10b4a2: CR6's dressing (the lab's mock-up, pmodel_lab --vig craftsman6; home.h CR6_*): knee braces under the eave slab along the
 * front to the box and down the far end; timber strips between the upper front's windows and a band along the first floor; three
 * downlights under the box's soffit; on the deck a steel rail along its front and far side, the solar awning over it; the stair
 * head's bulkhead over its door, [K] two steel tanks on its cap; the service column: the vessel on a cone hung off the end wall
 * behind the box on two steel brackets and its pipe into the wall, three big pipes from the tanks over the cap's side and down
 * the end wall to the ground, flanges, a cabinet and a meter; the annexe's balcony on two braces, its rail, the downlight under
 * the garage's canopy. */
/* (a brace's foot 0.75 m under the soffit, the windows' casings and heads 0.2 m round their openings: the z-fight scan's
 * braces through an upper window's head casing) */
#define CR6_BRACE_CLR 1.0
static void cr6_brace(DC *d, double x, double y, double z, double mx, double mz, double out) {
    const double p[3] = { x, y, z };
    hc_push_wall(d, p, mx, mz);
    pm_scale(d->pm, 1.0f, 1.0f, (float)(out / 0.75));
    pm_place(d->pm, PMK_H_KNEE_BRACE);
    hc_pop(d);
}
static void cr6_dress(DC *d, const HGraph *g, const HInsert *in, const HCr6 *A, double dy) {
    const Ctx *C = d->C;
    const int u = in->unit;
    const double o = A->o, sx = d->sx, bw = fabs(A->xo - A->xi), sof = A->E - CR6_EAVE_DOWN;
    const HVol *m = &g->vol[A->main];
    /* the eave slab's knee braces: along the front from the far corner to short of the box, down the far end; clear of the
     * upper windows' heads (moved along, else none) */
    {
        const double mf[2] = { 0.0, -1.0 }, me[2] = { -o, 0.0 };
        /* (from 0.75 m in: a service line's hook goes under the eaves half a metre from a corner, city/home_lines.c) */
        const double L = fabs(A->xi - A->xf) - 1.25;
        const int n = L > 0.0 ? (int)floor(L / 1.05) + 1 : 0;
        for (int k = 0; k < n; ++k) {
            double x = A->xf + o * (0.75 + (n > 1 ? L * k / (n - 1) : 0.0));
            for (int t = 0; t < 3 && hc_window_near(d, mf, -A->z0, x, sof - CR6_BRACE_CLR + dy, sof + dy, 0.2); ++t) x += o * 0.2;
            if (hc_window_near(d, mf, -A->z0, x, sof - CR6_BRACE_CLR + dy, sof + dy, 0.2)) continue;
            cr6_brace(d, x, sof - 0.02 + dy, A->z0, 0.0, -1.0, CR6_EAVE);
        }
        const double D = m->z1 - m->z0 - 1.5;
        const int nz = D > 0.0 ? (int)floor(D / 2.4) + 1 : 0;
        for (int k = 0; k < nz; ++k) {
            double z = m->z0 + 0.75 + (nz > 1 ? D * k / (nz - 1) : 0.0);
            for (int t = 0; t < 3 && hc_window_near(d, me, -o * A->xf, -o * z, sof - CR6_BRACE_CLR + dy, sof + dy, 0.2); ++t) z += 0.2;
            if (hc_window_near(d, me, -o * A->xf, -o * z, sof - CR6_BRACE_CLR + dy, sof + dy, 0.2)) continue;
            cr6_brace(d, A->xf, sof - 0.02 + dy, z, -o, 0.0, CR6_EAVE);
        }
    }
    /* the timber strips between the upper front's windows (and at the brick front's ends), the band along the first floor */
    {
        const int host = C->body[A->main][u];
        double ed[16];
        int ne = 0;
        ed[ne++] = fmin(A->xf, A->xi) + 0.075;
        ed[ne++] = fmax(A->xf, A->xi) - 0.075;
        double w0[8], w1[8];
        int nw = 0;
        for (int i = 0; i < C->nwin && nw < 8; ++i) {
            const HsWin *w = &C->win[i];
            if (w->host != host || w->storey != 1 || w->m[1] > -0.7) continue;
            const double a = w->a0, b = w->a0 + w->w;
            if (b < fmin(A->xf, A->xi) || a > fmax(A->xf, A->xi)) continue;
            int at = nw;
            while (at > 0 && w0[at - 1] > a) { w0[at] = w0[at - 1]; w1[at] = w1[at - 1]; --at; }
            w0[at] = a; w1[at] = b; ++nw;
        }
        for (int k = 0; k + 1 < nw && ne < 16; ++k)
            if (w0[k + 1] - w1[k] > 0.35) ed[ne++] = 0.5 * (w1[k] + w0[k + 1]);
        const double sw = 0.15, sd = 0.04, y0 = A->F + sw, y1 = sof;   /* (the strips on the band, not through it) */
        for (int k = 0; k < ne; ++k) {
            const double p[3] = { ed[k], y0 + dy, A->z0 - sd }, dir[3] = { 0.0, 1.0, 0.0 };
            hc_push_along(d, p, dir);
            pm_scale(d->pm, (float)(y1 - y0), (float)(sw / HK_TMEMBER), (float)(sd / HK_TMEMBER));
            pm_place(d->pm, PMK_H_TIMBER_MEMBER);
            hc_pop(d);
        }
        {
            const double x0 = fmin(A->xf, A->xi), p[3] = { x0, A->F + 0.5 * sw + dy, sx > 0.0 ? A->z0 - sd : A->z0 }, dir[3] = { 1.0, 0.0, 0.0 };
            hc_push_along(d, p, dir);
            pm_scale(d->pm, (float)fabs(A->xi - A->xf), (float)(sw / HK_TMEMBER), (float)(sd / HK_TMEMBER));
            pm_place(d->pm, PMK_H_TIMBER_MEMBER);
            hc_pop(d);
        }
    }
    /* the soffit's lights, over the veranda */
    for (int k = 0; k < 3; ++k) {
        push_at(d, A->xi + o * (0.9 + (bw - 1.8) * k / 2.0), A->bs + dy, A->zf + 1.2, 1.0, 0.0);
        pm_place(d->pm, PMK_R_DOWNLIGHT);
        hc_pop(d);
    }
    /* the deck's rail and its awning */
    const double dk = A->dk + dy;
    {
        const double xa = fmin(A->dxo + o * 0.06, A->dxi - o * 0.04), xb = fmax(A->dxo + o * 0.06, A->dxi - o * 0.04);
        push_at(d, xa, dk, A->dzf + 0.06, 1.0, 0.0);
        hr_rail(d->pm, (float)(xb - xa));
        hc_pop(d);
        push_at(d, A->dxo + o * 0.06, dk, A->dzf + 0.06, 0.0, 1.0);
        hr_rail(d->pm, (float)(A->dzb - A->dzf - 0.12));
        hc_pop(d);
        const double ax0 = A->dxo + o * 0.3, ax1 = A->xi - o * 0.4, az0 = A->z0 + 1.4, az1 = A->z0 + 4.9;
        push_at(d, 0.5 * (ax0 + ax1), dk, 0.5 * (az0 + az1), 1.0, 0.0);
        hr_solar_awning(d->pm, (float)fabs(ax1 - ax0), (float)(az1 - az0), CR6_AWN_H, 0.35f, 1);
        hc_pop(d);
        const double lo[3] = { fmin(A->dxo, A->kxi) - 0.4, dk - 0.3, A->dzf - 0.4 }, hi[3] = { fmax(A->dxo, A->kxi) + 0.4, dk + CR6_AWN_H + 0.3, A->dzb + 0.4 };
        hc_occupy(d, lo, hi);
    }
    /* the stair head's bulkhead, [K] its tanks */
    const double dz = A->z0 + CR6_HEAD_DZ, kc = A->ktop + 0.15 + dy;
    {
        const double p[3] = { A->kxi, A->dk + fmin(2.05, CR6_HEAD_H - 0.3) + 0.25 + dy, dz };
        hc_push_wall(d, p, -o, 0.0);
        pm_place(d->pm, PMK_R_BULKHEAD);
        hc_pop(d);
    }
    const double tx[2] = { A->kxi + o * 0.7, A->kxi + o * 1.9 }, tz[2] = { A->z0 + 4.6, A->z0 + 4.9 }, ts[2] = { 1.0, 1.1 };
    for (int k = 0; k < 2; ++k) {
        push_at(d, tx[k], kc, tz[k], 1.0, 0.0);
        hr_tank(d->pm, 1, (float)ts[k], 0.0f);
        hc_pop(d);
    }
    {
        const double lo[3] = { fmin(A->kxi, A->xe) - 0.3, A->rt + dy, A->kz0 - 0.3 }, hi[3] = { fmax(A->kxi, A->xe) + 0.3, kc + HR_STEEL_H * 1.1 + 0.6, A->kz1 + 0.3 };
        hc_occupy(d, lo, hi);
        const double lb[3] = { fmin(A->xi, A->xo) - 0.5, A->bs - 0.2 + dy, A->zf - 0.5 }, hb[3] = { fmax(A->xi, A->xo) + 0.5, A->slab + 0.3 + dy, A->zb + 0.4 };
        hc_occupy(d, lb, hb);
    }
    /* the service column: the vessel on its brackets, its pipe into the wall; the three pipes from the tanks down the end wall */
    {
        const double yb = A->vy0 - HR_VESV_C, sc = (A->vy1 - yb) / (HR_VESV_C + HR_VESV_H);
        push_at(d, A->vx, yb + dy, A->vz, 1.0, 0.0);
        pm_scale(d->pm, 1.0f, (float)sc, 1.0f);
        pm_place(d->pm, PMK_R_VESSEL_V);
        hc_pop(d);
        for (int k = 0; k < 2; ++k) {
            const double y = k ? A->vy1 - 0.6 : A->vy0 + 0.5, L = CR6_VES_X - CR6_VES_R + 0.05;
            push_at(d, A->xe, y + dy, A->vz, o, 0.0);
            pm_scale(d->pm, (float)L, 1.0f, 1.0f);
            pm_place(d->pm, PMK_R_FRAME_BEAM);
            hc_pop(d);
        }
        const double vp[3][3] = { { A->vx, yb, A->vz }, { A->vx, yb - 0.5, A->vz }, { A->xe + o * 0.05, yb - 0.5, A->vz } };
        col_pipe_n(d, HR_VESV_P, vp, 3, dy);
        static const double PX[3] = { 0.24, 0.21, 0.27 }, PZ[3] = { 3.33, 4.45, 4.73 };   /* (clear of the box's slab, the cap's lip, the vessel) */
        for (int k = 0; k < 3; ++k) {
            const float r = k == 0 ? 0.12f : 0.08f;
            const double px = A->kxi + o * (1.2 + 0.5 * k), yt = kc + 1.1 + 0.15 * k - dy, z = A->z0 + PZ[k], x = A->xe + o * PX[k];
            const double p[5][3] = { { px, yt, tz[0] }, { px, yt, z }, { x, yt, z }, { x, 0.25, z }, { x + o * 0.35, 0.25, z } };
            col_pipe_n(d, r, p, 5, dy);
        }
        for (int k = 0; k < 2; ++k) col_pipe_piece(d, PMK_R_FLANGE, 0.12f, A->xe + o * PX[0], k ? A->F + 1.7 : A->P + 2.3, A->z0 + PZ[0], dy);
        const double w[2] = { o, 0.0 }, at = o * A->xe;
        double zc = A->z0 + 5.2;
        if (!hc_window_near(d, w, at, o * zc, dy, 1.4 + dy, 0.2)) {
            const double q[3] = { A->xe, dy, zc };
            hc_push_wall(d, q, o, 0.0);
            pm_place(d->pm, PMK_R_CABINET);
            hc_pop(d);
        }
        const double zm = A->z0 + 3.9;
        if (!hc_window_near(d, w, at, o * zm, 1.0 + dy, 1.8 + dy, 0.2)) {
            const double q[3] = { A->xe, 1.4 + dy, zm };
            hc_push_wall(d, q, o, 0.0);
            pm_place(d->pm, PMK_R_METER);
            hc_pop(d);
        }
        const double lo[3] = { fmin(A->xe, A->axi), dy, A->zb - 0.1 }, hi[3] = { fmax(A->xe, A->axi), kc + 1.6, A->z0 + 5.6 };
        hc_occupy(d, lo, hi);
    }
    /* the annexe's balcony: its braces, its rail; the downlight under the garage's canopy */
    {
        const double ax0 = fmin(A->axi, A->axo), ax1 = fmax(A->axi, A->axo), az = A->az0, yb = A->af - CR6_BALC_T + dy;
        for (int s2 = 0; s2 < 2; ++s2) cr6_brace(d, s2 ? ax1 - 0.5 : ax0 + 0.5, yb - 0.01, az, 0.0, -1.0, CR6_BALC_OUT);
        const double y = A->af + dy, zf = az - CR6_BALC_OUT + 0.05, xa = ax0 + 0.25, xb = ax1 - 0.25;
        push_at(d, xa, y, zf, 1.0, 0.0);
        hr_rail(d->pm, (float)(xb - xa));
        hc_pop(d);
        for (int s2 = 0; s2 < 2; ++s2) {   /* (from the wall to the front's corner posts) */
            push_at(d, s2 ? xb : xa, y, az - 0.05, 0.0, -1.0);
            hr_rail_open(d->pm, (float)(az - 0.05 - zf));
            hc_pop(d);
        }
        const double gt = fmin(2.1, A->ae - 0.3) + 0.2;
        push_at(d, 0.5 * (ax0 + ax1), gt + dy, az - 0.4, 1.0, 0.0);
        pm_place(d->pm, PMK_R_DOWNLIGHT);
        hc_pop(d);
        const double lo[3] = { ax0 - 0.2, gt - 0.3 + dy, az - CR6_BALC_OUT - 0.3 }, hi[3] = { ax1 + 0.2, A->af + 1.4 + dy, az + 0.1 };
        hc_occupy(d, lo, hi);
    }
}

/* HM10b4b: CR3's dressing (the lab's mock-up, pmodel_lab --vig craftsman3; home.h CR3_*): the breeze-X lattice in the loggia's
 * mouth row by row from the corner pier into the raked wall; three braces under the block's slab down its side; three
 * downlights in the section's soffit; [K] on the block's roof two steel tanks at its back, two solar panels tilted on their
 * frame, a Yagi. */
static void cr3_dress(DC *d, const HGraph *g, const HInsert *in, const HCr3 *A, double dy) {
    (void)g;
    const double o = A->o, rt = A->slab + dy;
    /* the lattice: rows from the sill to the head band, each from the pier's face 0.15 m into the raked wall at its foot */
    {
        const double y0 = A->P + CR3_SILL, y1 = A->top - CR3_BAND, xp = A->xb + o * CR3_PIER;
        const int ny = (int)fmax(1.0, floor((y1 - y0) / HR_BREEZE_TW + 0.5));
        const double rh = (y1 - y0) / ny;
        for (int j = 0; j < ny; ++j) {
            const double ya = y0 + rh * j, t = (ya - A->P) / (A->top - A->P);
            const double xr = A->rl0 + (A->rl1 - A->rl0) * t + o * 0.15;
            if ((xr - xp) * o < 0.3) continue;
            push_at(d, fmin(xp, xr), ya + dy, A->z0, 1.0, 0.0);
            hr_breeze_x(d->pm, (float)fabs(xr - xp), (float)rh);
            hc_pop(d);
        }
        const double lo[3] = { fmin(A->xb, A->rr0) - 0.2, dy, A->z0 - CR3_RAKE_Z1 - 0.3 }, hi[3] = { fmax(A->xb, A->rr0) + 0.2, A->top + dy, A->zl + 0.1 };
        hc_occupy(d, lo, hi);
    }
    /* the slab's braces down the block's side (clear of its upper window's head) */
    {
        const double ms[2] = { o, 0.0 };
        for (int k = 0; k < 3; ++k) {
            double z = A->z0 + 1.2 + 1.7 * k;
            if (hc_window_near(d, ms, o * A->xe, o * z, A->top - 0.8 + dy, A->top + dy, 0.2)) continue;
            cr6_brace(d, A->xe, A->top - 0.02 + dy, z, o, 0.0, CR3_SLAB_OV);
        }
    }
    /* the section's lights */
    {
        const double a = A->xf + o * 1.2, b = A->xb - o * 1.1, zc = A->z0 - 0.44 * (A->z0 - A->pz);
        for (int k = 0; k < 3; ++k) {
            push_at(d, a + (b - a) * k / 2.0, A->sy1 - CR3_SEC_T + dy, zc, 1.0, 0.0);
            pm_place(d->pm, PMK_R_DOWNLIGHT);
            hc_pop(d);
        }
    }
    /* [K] the roof's tanks, solar panels and aerial */
    {
        const double bw = fabs(A->xe - A->xb);
        const double tx[2] = { A->xb + o * fmin(1.6, 0.48 * bw), A->xe - o * 0.6 }, tz[2] = { A->z0 + 4.4, A->z0 + 4.7 }, ts[2] = { 1.0, 1.15 };
        for (int k = 0; k < 2; ++k) {
            push_at(d, tx[k], rt, tz[k], 1.0, 0.0);
            hr_tank(d->pm, 1, (float)ts[k], 0.0f);
            hc_pop(d);
        }
        const double q[3] = { A->xb + o * 0.5 * bw, rt + 0.3, A->z0 + 1.4 };
        hc_push_wall(d, q, 0.0, -1.0);
        pm_rotate_x(d->pm, -0.45f);
        hr_solar_flush(d->pm, bw > 2.6 ? 2 : 1, 1);
        hc_pop(d);
        push_at(d, A->xb + o * 0.9, rt, A->z0 + 3.4, cos(0.3), sin(0.3));
        pm_place(d->pm, PMK_R_AERIAL_YAGI);
        hc_pop(d);
        const double lo[3] = { fmin(A->xb, A->xe) - CR3_SLAB_IN, rt - 0.5, A->z0 - CR3_PROUD }, hi[3] = { fmax(A->xb, A->xe) + CR3_SLAB_OV, rt + HR_STEEL_H * 1.15 + 1.4, A->zb + CR3_SLAB_OV };
        hc_occupy(d, lo, hi);
    }
    (void)in;
}

/* HM10b4b: design 4's dressing (the lab's mock-up, pmodel_lab --vig craftsman4): a panel of louvres (the louvre door's,
 * stretched; dark stained timber as design 2's) at its row's frame from a to b on a wall facing m, y0..y1 */
static void cr4_louvre(DC *d, const HGraph *g, const HInsert *in, double ax, double az, double bx, double bz, double mx, double mz,
                       double y0, double y1) {
    /* (the module's x runs along the frame's x: from whichever end puts the other end ahead of it) */
    const double ex = d->sx * mz, ez = -d->sx * mx, fw = (bx - ax) * ex + (bz - az) * ez;
    const double p[3] = { fw > 0.0 ? ax : bx, y0, fw > 0.0 ? az : bz }, w = hypot(bx - ax, bz - az);
    if (w < 0.3 || y1 - y0 < 0.3) return;
    hc_push_wall(d, p, mx, mz);
    pm_scale(d->pm, (float)w, (float)(y1 - y0), 1.0f);
    const uint8_t part0 = d->pm->part;
    d->pm->part = hash_float(hash_combine(g->unit[in->unit].seed, 0x10F2u)) < 0.67f ? HYARD_BROWN : HYARD_BLACK;
    pm_place(d->pm, PMK_R_LOUVRE_DOOR);
    d->pm->part = part0;
    hc_pop(d);
}
/* ...a knee brace on a wall facing (mx, mz) at p, out ov and dropping drop (the module's 0.75 m each way scaled) */
static void cr4_brace(DC *d, double x, double y, double z, double mx, double mz, double ov, double drop) {
    const double p[3] = { x, y, z };
    hc_push_wall(d, p, mx, mz);
    pm_scale(d->pm, 1.0f, (float)(drop / 0.75), (float)(ov / 0.75));
    pm_place(d->pm, PMK_H_KNEE_BRACE);
    hc_pop(d);
}
static void cr4_dress(DC *d, const HGraph *g, const HInsert *in, const HCr4 *A, double dy) {
    const double o = A->o, W = A->W, sl = A->by1 - CR4_SLAB_T;
    /* the louvre room: its front three panels, its outer side's two, its inner side's one to its door; the door; a panel
     * over the door */
    {
        const double lz = A->z0 - CR4_LOUVRE_D, xo = A->xe - o * 0.05, y0 = A->P + 0.85 + dy, y1 = sl + dy;
        for (int k = 0; k < 3; ++k) {
            const double a = A->lx + (xo - A->lx) * k / 3.0, b = A->lx + (xo - A->lx) * (k + 1) / 3.0;
            cr4_louvre(d, g, in, a, lz + 0.03, b, lz + 0.03, 0.0, -1.0, y0, y1);
        }
        for (int k = 0; k < 2; ++k)
            cr4_louvre(d, g, in, xo - o * 0.03, lz + (A->z0 - lz) * k / 2.0, xo - o * 0.03, lz + (A->z0 - lz) * (k + 1) / 2.0, o, 0.0, y0, y1);
        cr4_louvre(d, g, in, A->lx + o * 0.03, lz, A->lx + o * 0.03, A->z0 - 1.2, -o, 0.0, y0, y1);
        cr4_louvre(d, g, in, A->lx + o * 0.03, A->z0 - 1.2, A->lx + o * 0.03, A->z0 - 0.05, -o, 0.0, A->P + 2.12 + dy, y1);
        const double p[3] = { A->lx - o * 0.02, A->P + dy, A->z0 - 0.65 };
        hc_push_wall(d, p, -o, 0.0);
        hk_door(d->pm, HK_DOOR_CRAFT, HK_CASE_NONE, 0.9f, 2.05f, 0.0f);
        hc_pop(d);
        const double lo[3] = { fmin(A->lx, A->xe) - 0.1, A->P + dy, lz - 0.1 }, hi[3] = { fmax(A->lx, A->xe) + 0.1, A->by1 + dy, A->z0 };
        hc_occupy(d, lo, hi);
    }
    /* the lights: three under the porch's slab, two under the canopy's */
    for (int k = 0; k < 3; ++k) {
        push_at(d, A->xf + o * W * (0.16 + 0.2 * k), sl + dy, A->z0 - 1.4, 1.0, 0.0);
        pm_place(d->pm, PMK_R_DOWNLIGHT);
        hc_pop(d);
    }
    for (int k = 0; k < 2; ++k) {
        push_at(d, A->xe + o * 0.45, sl + dy, A->z0 + 0.8 + 1.8 * k, 1.0, 0.0);
        pm_place(d->pm, PMK_R_DOWNLIGHT);
        hc_pop(d);
    }
    /* the canopy's brace at its end */
    cr4_brace(d, A->xe, A->by0 - 0.02 + dy, A->z0 + CR4_CANOPY - 0.25, o, 0.0, 0.9, 0.75);
    /* the solar rack: two galvanised rails along the canopy on legs off its slab (the high one by the wall), three panels on them
     * tilted 15 degrees out from the wall */
    {
        const double a = 15.0 * 0.017453293, ca = cos(a), sa = sin(a), xc = A->xe + o * 0.485, yo = A->by1 + 0.23;
        const double za = A->z0 - 1.7, zb = A->z0 + 3.45;
        for (int r = 0; r < 2; ++r) {
            const double rx = xc + o * (r ? 0.35 : -0.35) * ca, ry = yo + (r ? -0.35 : 0.35) * sa;
            push_at(d, rx, ry + dy, za, 0.0, 1.0);
            pm_scale(d->pm, (float)(zb - za), 0.05f / HR_BEAM_H, 1.0f);
            pm_place(d->pm, PMK_R_FRAME_BEAM);
            hc_pop(d);
            for (int k = 0; k < 4; ++k) {
                const double z = za + 0.15 + (zb - za - 0.3) * k / 3.0;
                push_at(d, rx, A->by1 + 0.004 + dy, z, 1.0, 0.0);   /* (its foot plate, scaled with it, clear of the slab's top) */
                pm_scale(d->pm, 0.6f, (float)(ry - 0.05 - A->by1 - 0.004), 0.6f);
                pm_place(d->pm, PMK_R_FRAME_POST);
                hc_pop(d);
            }
        }
        const double ey[3] = { o * sa, ca, 0.0 }, ez[3] = { 0.0, 0.0, 1.0 };
        for (int k = 0; k < 3; ++k) {
            const double q[3] = { xc, yo + dy, A->z0 - 0.8 + 1.67 * k - 0.5 * HR_PANEL_L };
            hc_push_yz(d, q, ey, ez);
            hr_solar_flush(d->pm, 1, 1);
            hc_pop(d);
        }
        const double lo[3] = { fmin(A->xe, A->xe + o * 0.95), A->by1 + dy, za - 0.1 }, hi[3] = { fmax(A->xe, A->xe + o * 0.95), yo + 0.6 + dy, zb + 0.1 };
        hc_occupy(d, lo, hi);
    }
    /* the room's eave: small brackets (0.3 m deep, thinner than a pane), the front's six, each side's four (o's behind the
     * dormer's roof only); the aerial on its slab by the far front corner */
    {
        const double y = A->ue - 0.01 + dy, xo = o > 0.0 ? A->rx1 : A->rx0, xfar = o > 0.0 ? A->rx0 : A->rx1;
        for (int k = 0; k < 6; ++k) cr4_brace(d, A->rx0 + 0.3 + (A->rx1 - A->rx0 - 0.6) * k / 5.0, y, A->rz0, 0.0, -1.0, 0.5, 0.3);
        for (int k = 0; k < 4; ++k) {
            const double z = A->rz0 + 0.4 + (A->rz1 - A->rz0 - 0.8) * k / 3.0;
            if (z > A->dz1 + CR4_DORM_OV + 0.3) cr4_brace(d, xo, y, z, o, 0.0, 0.5, 0.3);
            cr4_brace(d, xfar, y, z, -o, 0.0, 0.5, 0.3);
        }
        push_at(d, xfar - o * 0.2, A->rtop + dy, A->rz0 - 0.3, cos(0.3), sin(0.3));
        pm_place(d->pm, PMK_R_AERIAL_YAGI);
        hc_pop(d);
        const double lo[3] = { fmin(A->rx0, A->rx1) - CR4_ROOM_EAVE, A->ue + dy, A->rz0 - CR4_ROOM_EAVE }, hi[3] = { fmax(A->rx0, A->rx1) + CR4_ROOM_EAVE, A->rtop + 2.6 + dy, A->rz1 + CR4_ROOM_EAVE };
        hc_occupy(d, lo, hi);
    }
    /* the dormer: its truss in its gable, braces under its barges on its face */
    {
        const double dzc = 0.5 * (A->dz0 + A->dz1), dh = 0.5 * (A->dz1 - A->dz0), dk = (A->dR - A->dE) / dh;
        const double p[3] = { A->xe + o * 0.05, A->dE + 0.12 + dy, dzc };
        hc_push_wall(d, p, o, 0.0);
        hk_gable_truss(d->pm, (float)(dh - 0.35), (float)(atan(dk) * 57.29578));
        hc_pop(d);
        for (int s = 0; s < 2; ++s) cr4_brace(d, A->xe, A->dE - 0.05 + dy, s ? A->dz1 - 0.15 : A->dz0 + 0.15, o, 0.0, 0.55, 0.6);
    }
    /* the stack: two tanks on it (across its diagonal, clear of each other), their pipes out over the slope and down to the
     * roof, one forward and one back, a third down behind the stack */
    {
        const double st = A->kt + dy, xi = o > 0.0 ? A->kx0 : A->kx1, xs = o > 0.0 ? A->kx1 : A->kx0;
        const double c1[2] = { xi + o * 0.3, A->kz0 + 0.3 }, c2[2] = { xs - o * 0.3, A->kz1 - 0.3 };
        push_at(d, c1[0], st, c1[1], 1.0, 0.0); hr_tank(d->pm, 1, 0.74f, 0.0f); hc_pop(d);
        push_at(d, c2[0], st, c2[1], 1.0, 0.0); hr_tank(d->pm, 1, 0.78f, 0.0f); hc_pop(d);
#define RY(x) (A->E + A->tp * fmax(0.0, o * (A->xe - (x))))
        const double xa = xs + o * 0.8, xb = xs + o * 1.3, zr = fmin(A->kz1 + 0.8, A->z1 - 0.2);
        const double pa[4][3] = { { c2[0] + o * 0.35, A->kt + 0.35, c2[1] }, { xa, A->kt + 0.35, c2[1] }, { xa, RY(xa) + 0.25, c2[1] }, { xa, RY(xa) + 0.25, A->kz0 - 0.5 } };
        const double pb[4][3] = { { c1[0] + o * 0.35, A->kt + 0.6, c1[1] }, { xb, A->kt + 0.6, c1[1] }, { xb, RY(xb) + 0.2, c1[1] }, { xb, RY(xb) + 0.2, fmin(A->kz1 + 0.6, A->z1 - 0.3) } };
        const double pc[3][3] = { { c2[0], A->kt + 0.3, A->kz1 + 0.22 }, { c2[0], RY(c2[0]) + 0.1, A->kz1 + 0.22 }, { c2[0], RY(c2[0]) + 0.1, zr } };
        col_pipe_n(d, 0.09f, pa, 4, dy);
        col_pipe_n(d, 0.07f, pb, 4, dy);
        col_pipe_n(d, 0.07f, pc, 3, dy);
        col_pipe_piece(d, PMK_R_FLANGE, 0.09f, xa, 0.5 * (A->kt + RY(xa)), c2[1], dy);
        col_pipe_piece(d, PMK_R_FLANGE, 0.07f, xb, 0.5 * (A->kt + RY(xb)), c1[1], dy);
        const double lo[3] = { fmin(xi, xb) - 0.2, A->E + dy, A->kz0 - 0.6 }, hi[3] = { fmax(xi, xb) + 0.2, st + HR_TANK_H + 0.2, A->kz1 + 0.9 };
        hc_occupy(d, lo, hi);
#undef RY
    }
}

/* HM10b4b: design 5's dressing (the lab's mock-up, pmodel_lab --vig craftsman5): the breeze X blocks in front of the glass on
 * the CR5_BREEZE facets nearest the end wall; downlights in the cone's soffit between the bay and its eave; the two tanks on the
 * plant base, their pipes along the base's front, out over o's eave, down past it, forward and down the end wall to the ground,
 * flanged; the meter on the end wall where they come down */
static void cr5_dress(DC *d, const HGraph *g, const HInsert *in, const HCr5 *A, double dy) {
    (void)g; (void)in;
    const double o = A->o, rg = CR5_BAY_R - CR5_GLASS_IN, sx = d->sx;
    /* the breeze blocks: a panel a facet, in a wall frame facing out from the bay's centre */
    for (int k = 0; k < CR5_BREEZE; ++k) {
        const double a = A->ae + (A->aw - A->ae) * k / CR5_FACETS, b = A->ae + (A->aw - A->ae) * (k + 1) / CR5_FACETS;
        const double am = 0.5 * (a + b), c = rg * cos(0.5 * (b - a)) + 0.02, nx = o * cos(am), nz = -sin(am);
        double ax, az, bx, bz;
        home_cr5_at(A, a, rg, &ax, &az); home_cr5_at(A, b, rg, &bx, &bz);
        /* (onto the chord's plane, pushed out; the last short of the joint's mullion) */
        const double off = c - rg * cos(0.5 * (b - a));
        ax += nx * off; az += nz * off; bx += nx * off; bz += nz * off;
        if (k == CR5_BREEZE - 1) { const double L = hypot(bx - ax, bz - az); bx = ax + (bx - ax) * (L - 0.05) / L; bz = az + (bz - az) * (L - 0.05) / L; }
        const double ex = sx * nz, ez = -sx * nx, fw = (bx - ax) * ex + (bz - az) * ez;
        const double p[3] = { fw > 0.0 ? ax : bx, A->sill + 0.1 + dy, fw > 0.0 ? az : bz };
        hc_push_wall(d, p, nx, nz);
        hr_breeze_x(d->pm, (float)hypot(bx - ax, bz - az), (float)(A->head - A->sill - 0.1));
        hc_pop(d);
    }
    {
        double x0, z0, x1, z1;
        home_cr5_at(A, A->ae, CR5_BAY_R + 0.1, &x0, &z0); home_cr5_at(A, 0.5 * 3.14159265, CR5_BAY_R + 0.1, &x1, &z1);
        const double lo[3] = { fmin(A->xw, A->xe + o * (CR5_BAY_OUT + 0.1)), dy, A->bcz - CR5_BAY_R - 0.1 }, hi[3] = { fmax(A->xw, A->xe + o * (CR5_BAY_OUT + 0.1)), A->ey + dy, A->ze + 0.1 };
        hc_occupy(d, lo, hi);
        (void)x0; (void)z0; (void)x1; (void)z1;
    }
    /* the cone's soffit's lights */
    for (int k = 0; k < 5; ++k) {
        double x, z;
        home_cr5_at(A, 3.14159265 * (0.05 + 0.15 * k), 0.5 * (CR5_BAY_R + A->Rc), &x, &z);
        push_at(d, x, A->ey + dy, z, 1.0, 0.0);
        pm_place(d->pm, PMK_R_DOWNLIGHT);
        hc_pop(d);
    }
    /* the tanks on the plant base, their pipes */
    {
        const double xi = o > 0.0 ? A->kx0 : A->kx1, xs = o > 0.0 ? A->kx1 : A->kx0, top = A->ky1 + dy;
        const double c1[2] = { xi + o * 0.6, A->z0 + 5.2 }, c2[2] = { xs - o * 0.65, A->z0 + 5.65 };
        push_at(d, c1[0], top, c1[1], 1.0, 0.0); hr_tank(d->pm, 1, 1.0f, 0.0f); hc_pop(d);
        push_at(d, c2[0], top, c2[1], 1.0, 0.0); hr_tank(d->pm, 1, 1.15f, 0.0f); hc_pop(d);
        const double xp = A->xe + o * 0.18;
        for (int k = 0; k < 2; ++k) {
            const float r = k ? 0.08f : 0.11f;
            const double z = A->z0 + 4.6 - 0.35 * k, y = A->ky1 + 0.9 + 0.2 * k, xa = (k ? c2[0] : c1[0]) + o * 0.3;
            const double p[5][3] = { { xa, y, z }, { xp, y, z }, { xp, A->ey - 0.6, z }, { xp, A->ey - 0.6, z - 1.3 }, { xp, 0.05, z - 1.3 } };
            col_pipe_n(d, r, p, 5, dy);
            col_pipe_piece(d, PMK_R_FLANGE, r, xp, A->P + 1.5, z - 1.3, dy);
        }
        const double q[3] = { A->xe, A->P + 0.4 + dy, A->z0 + 2.4 };
        hc_push_wall(d, q, o, 0.0);
        pm_place(d->pm, PMK_R_METER);
        hc_pop(d);
        const double lo[3] = { fmin(xi, xp) - 0.2, A->ky0 + dy, A->kz0 - 0.6 }, hi[3] = { fmax(xi, xp) + 0.2, top + HR_TANK_H * 1.15 + 0.3, A->kz1 + 0.2 };
        hc_occupy(d, lo, hi);
    }
}

void hs_inserts(DC *d) {
    const HGraph *g = d->g;
    const Ctx *C = d->C;
    float light, trail;
    region_dress(g->region, &light, &trail);
    for (int i = 0; i < g->nins; ++i) {
        const HInsert *in = &g->ins[i];
        if (home_insert_membered(in)) { dress_members(d, in, i); continue; }
        /* HM10b4a1: the craftsman's design 2's box, its deck and its kit (cr2_dress) */
        {
            HCrAdd A;
            if (home_cr_add(g, in, &A)) {
                hc_begin(d, in->unit);
                cr2_dress(d, g, in, &A, C->dy ? C->dy[in->unit] : 0.0);
                hc_done(d);
                d->D->st.inserts++;
                continue;
            }
        }
        /* HM10b4a2: and design 6's (cr6_dress) */
        {
            HCr6 A;
            if (home_cr6(g, in, &A)) {
                hc_begin(d, in->unit);
                cr6_dress(d, g, in, &A, C->dy ? C->dy[in->unit] : 0.0);
                hc_done(d);
                d->D->st.inserts++;
                continue;
            }
        }
        /* HM10b4b: and design 3's (cr3_dress) */
        {
            HCr3 A;
            if (home_cr3(g, in, &A)) {
                hc_begin(d, in->unit);
                cr3_dress(d, g, in, &A, C->dy ? C->dy[in->unit] : 0.0);
                hc_done(d);
                d->D->st.inserts++;
                continue;
            }
        }
        /* (and design 4's: cr4_dress) */
        {
            HCr4 A;
            if (home_cr4(g, in, &A)) {
                hc_begin(d, in->unit);
                cr4_dress(d, g, in, &A, C->dy ? C->dy[in->unit] : 0.0);
                hc_done(d);
                d->D->st.inserts++;
                continue;
            }
        }
        {
            HCr5 A;
            if (home_cr5(g, in, &A)) {
                hc_begin(d, in->unit);
                cr5_dress(d, g, in, &A, C->dy ? C->dy[in->unit] : 0.0);
                hc_done(d);
                d->D->st.inserts++;
                continue;
            }
        }
        if (home_insert_roof(in->kind)) { hs_roof_insert(d, in, i); continue; }   /* HM5c2c2: home_insert_roof.c */
        const int u = in->unit;
        const double dy = C->dy ? C->dy[u] : 0.0, zf = in->z - in->depth, W = in->x1 - in->x0;
        float fy0, fy1;
        home_insert_span(g, in, &fy0, &fy1);
        const double y0 = fy0 + dy, y1 = fy1 + dy;
        const uint32_t h = hash_combine(g->unit[u].seed, 0x1C2D0u + (uint32_t)i * 7919u);
        const HCharSet *cs = &C->cs[u];
        const float keep = cs->upkeep == HK_RUNDOWN ? 0.5f : cs->upkeep == HK_TIRED ? 0.8f : 1.0f;
        hc_begin(d, u);
        /* a screen box's breeze blocks in each storey's recess (home_shell_ins.c cuts them: the same heights) */
        if (in->kind == HI_BOX && in->face == HIF_SCREEN) {
            for (int k = in->s0; k <= in->s1; ++k) {
                const double ya = (k == in->s0 ? fy0 + 0.2 : g->plinth + k * g->storeyH + 0.12) + dy;
                const double yb = (k == in->s1 ? fy1 - 0.2 : g->plinth + (k + 1) * g->storeyH - 0.18) + dy;
                if (yb - ya < 0.6) continue;
                push_at(d, in->x0 + 0.17, ya, zf + 0.07, 1.0, 0.0);
                hr_breeze(d->pm, in->screen, (float)(W - 0.34), (float)(yb - ya));
                hc_pop(d);
            }
        }
        /* a cage: grilles over the glass, a storey at a time (the glass between its floor bands) */
        if (in->kind == HI_BOX && in->face == HIF_GLASS && in->cage) {
            for (int k = in->s0; k <= in->s1; ++k) {
                const double fl = g->plinth + k * g->storeyH;
                const double ya = (k == in->s0 ? (in->s0 ? fl + 0.08 : g->plinth + 0.3) : fl + 0.08) + dy;
                const double yb = (k == in->s1 ? fy1 - 0.25 : fl + g->storeyH - 0.22) + dy;
                if (yb - ya < 0.5) continue;
                cage_face(d, in->x0 + 0.1, zf + 0.05, 1.0, 0.0, 0.0, -1.0, W - 0.2, ya, yb - ya);
                cage_face(d, in->x0 + 0.05, zf + 0.1, 0.0, 1.0, -1.0, 0.0, in->depth - 0.2, ya, yb - ya);
                cage_face(d, in->x1 - 0.05, zf + 0.1, 0.0, 1.0, 1.0, 0.0, in->depth - 0.2, ya, yb - ya);
            }
        }
        /* HM10: the craftsman's framed box: its louvred panel over part of its glass (craftsman 2), its storeys' height, in
         * front of the glass in the frame's mouth; the pergola on its top where it meets the eaves (2, 6): the rafters from the
         * gable wall out over the deck, the beam on two posts near its front, downlights under the rafters, a rail round the
         * deck's open sides (no planter: the user, 2026-12-20) */
        float lx0, lx1, pd, pt, pz;
        if (home_box_louvres(g, in, &lx0, &lx1)) {
            const double ly0 = fy0 + 0.30 + dy, ly1 = fy1 - 0.30 + dy, zl = zf + 0.15 - 0.02;
            const double p[3] = { d->sx > 0.0 ? lx1 : lx0, ly0, zl };
            hc_push_wall(d, p, 0.0, -1.0);
            pm_scale(d->pm, (float)(lx1 - lx0), (float)(ly1 - ly0), 1.0f);
            /* (dark stained timber, the sheets': brown, a third black; the yard paint's part 0 is red) */
            const uint8_t part0 = d->pm->part;
            d->pm->part = hash_float(hash_combine(g->unit[in->unit].seed, 0x10F2u)) < 0.67f ? HYARD_BROWN : HYARD_BLACK;
            pm_place(d->pm, PMK_R_LOUVRE_DOOR);
            d->pm->part = part0;
            hc_pop(d);
        }
        const int perg = home_box_pergola(g, in, &pd, &pt, &pz);
        if (perg) {
            /* its rafters from a plate at its back line out to the deck's front, the beam near the front; posts under the beam
             * and under the plate's ends (it stands on its own, clear of the eaves) */
            const double deck = pd + dy, ytop = pt + dy, P = pz - (zf + 0.1), SZ = P / HK_PERGOLA_D;
            static const double FM[2] = { 0.0, -1.0 }, FE[2] = { 1.0, 0.0 };
            const double L = hc_push_run_wall(d, FM, FE, -pz, in->x0 + 0.05, in->x1 - 0.05, ytop, 0.0);
            pm_scale(d->pm, 1.0f, 1.0f, (float)SZ);
            hk_run(d->pm, PMK_H_PERGOLA, (float)L, 1.0f);
            hc_pop(d);
            const double zbeam = (HK_PERGOLA_D - 0.39) * SZ;
            for (int s = 0; s < 4; ++s) {
                const double p[3] = { s & 1 ? in->x1 - 0.15 : in->x0 + 0.15, deck, pz };
                hc_push_wall(d, p, 0.0, -1.0);
                pm_translate(d->pm, 0.0f, 0.0f, (float)(s & 2 ? zbeam : 0.06));
                pm_scale(d->pm, 1.0f, (float)(ytop - deck - (s & 2 ? 0.4 : 0.2)), 1.0f);
                pm_place(d->pm, PMK_H_PERGOLA_POST);
                hc_pop(d);
            }
            const int nl = W > 2.6 ? 3 : 2;
            for (int k = 0; k < nl; ++k) {
                push_at(d, in->x0 + W * (k + 1) / (nl + 1), ytop - 0.2, pz - 0.5 * P, 1.0, 0.0);
                pm_place(d->pm, PMK_R_DOWNLIGHT);
                hc_pop(d);
            }
            const double plo[3] = { in->x0 - 0.05, deck, zf - 0.05 }, phi[3] = { in->x1 + 0.05, ytop + 0.1, pz + 0.15 };
            hc_occupy(d, plo, phi);
            /* the rail: along its front inside the posts, and up each side to the wall */
            push_at(d, in->x0 + 0.08, deck, zf + 0.08, 1.0, 0.0);
            hr_rail(d->pm, (float)(W - 0.16));
            hc_pop(d);
            for (int s = 0; s < 2; ++s) {
                push_at(d, s ? in->x1 - 0.08 : in->x0 + 0.08, deck, zf + 0.08, 0.0, 1.0);
                hr_rail(d->pm, (float)(in->depth - 0.12));
                hc_pop(d);
            }
        }
        /* lights under a hung one: an LED strip along its front, or downlights */
        if (in->s0 > 0 && !cs->lean && hf(h, 1u) < light * keep * (0.6f + 0.6f * g->affluence)) {
            if (in->kind == HI_BOX && hf(h, 2u) < 0.5f) {
                push_at(d, in->x0 + 0.12, y0, zf + 0.1, 1.0, 0.0);
                hr_led(d->pm, (float)(W - 0.24));
                hc_pop(d);
            } else {
                const int n = W > 2.6 ? 3 : 2;
                for (int k = 0; k < n; ++k) {
                    push_at(d, in->x0 + W * (k + 1) / (n + 1), y0, zf + 0.5 * fmin(in->depth, 1.0), 1.0, 0.0);
                    pm_place(d->pm, PMK_R_DOWNLIGHT);
                    hc_pop(d);
                }
            }
        }
        /* plants trailing over a box's top (not a container's) */
        if (in->kind == HI_BOX && in->face != HIF_CONTAINER && !perg && !cs->lean && hf(h, 3u) < trail * keep) {
            const double len = fmin(W - 0.3, 0.8 + 1.6 * hf(h, 4u));
            const double x = d->sx > 0.0 ? in->x1 - 0.15 : in->x0 + 0.15;
            const double p[3] = { x, y1, zf + 0.02 };
            hc_push_wall(d, p, 0.0, -1.0);
            hr_trail(d->pm, (float)len, 0.5f + 0.6f * hf(h, 5u), home_trail_species(g->style, h));
            hc_pop(d);
        }
        /* HM5c2c1: a stair tower's riser up its side (the brownstone's panel 6) and plants trailing over its cap (Georgian 5) */
        if (in->kind == HI_TOWER) {
            /* HM5n3b2: a screen tower's breeze blocks in its recess's mouth (home_shell_ins.c cuts it: the same rectangle) */
            float a0, a1, ya, yb;
            if (home_tower_screen(g, in, &a0, &a1, &ya, &yb)) {
                /* (HM10: the towers' own heavier block, 0.2 m deep, in the 0.3 m recess; HM10b3a: COL2's the ring block) */
                push_at(d, a0, ya + dy, zf + 0.12, 1.0, 0.0);
                if (in->design == 2) hr_breeze_twring(d->pm, a1 - a0, yb - ya);
                else hr_breeze_tower(d->pm, a1 - a0, yb - ya);
                hc_pop(d);
            }
            /* HM10b3a: COL3's lights, tanks, pipes, tubes and aircon (col3_dress) */
            HColStone CS;
            if (home_col_stone(g, in, &CS)) col3_dress(d, g, in, &CS, dy);
            /* HM10b3b1: COL4's lights, tank, aerials and pipes (col4_dress) */
            HColSun CS4;
            if (home_col_sun(g, in, &CS4)) col4_dress(d, g, in, &CS4, dy);
            /* HM10b3b2: COL5's lights, screens, plant box, aerial, solar and pipes (col5_dress) */
            HColArch CA5;
            if (home_col_arch(g, in, &CA5)) col5_dress(d, g, in, &CA5, dy);
            /* HM10b3b3: COL6's glass, lights, tank, pipes and cabinet (col6_dress) */
            HColPylon CP6;
            if (home_col_pylon(g, in, &CP6)) col6_dress(d, g, in, &CP6, dy);
            /* HM10: a downlight under the door's canopy (lit by the house's hours, as the kit's lights) */
            float cx0, cx1, cy, cz0, cz1;
            if (home_tower_canopy(g, in, &cx0, &cx1, &cy, &cz0, &cz1)) {
                push_at(d, 0.5 * (cx0 + cx1), cy + dy, 0.5 * (cz0 + zf), 1.0, 0.0);
                pm_place(d->pm, PMK_R_DOWNLIGHT);
                hc_pop(d);
                /* a cast trough at its foot beside the door and a vine up the tower's face from it, about one in two (the
                 * user's HM10 list: colonial 2, triple-decker 6; the allowed plants only, the vine cards) */
                const double cxm = 0.5 * (in->x0 + in->x1), room = 0.5 * W - (0.5 * (cx1 - cx0)) - 0.1;
                if (home_tower_solid(in) && !cs->lean && room >= 0.55 && hf(h, 9u) < 0.5f * keep) {
                    const int side = (int)(h >> 7 & 1u);
                    const double L = fmin(1.2, room), xc = side ? in->x1 - 0.05 - 0.5 * L : in->x0 + 0.05 + 0.5 * L;
                    const double c[3] = { xc, dy + 0.2, zf - 0.25 }, c2[3] = { xc, dy - 0.05, zf - 0.25 };
                    (void)cxm;
                    if (hs_inside(C, c, -1, 0.0) < 0 && hs_inside(C, c2, -1, 0.0) < 0) {
                        push_at(d, xc + (d->sx > 0.0 ? 0.5 : -0.5) * L, dy, zf - 0.2, 1.0, 0.0);
                        pm_scale(d->pm, (float)L, 1.0f, 1.0f);
                        pm_place(d->pm, PMK_R_TROUGH);
                        hc_pop(d);
                        const double vh = fmin(fy1 - 0.6, 2.4 + 2.2 * hf(h, 10u));
                        const double p[3] = { xc, dy + 0.35, zf - 0.02 };
                        hc_push_wall(d, p, 0.0, -1.0);
                        hr_vine(d->pm, (float)L, (float)vh, hf(h, 11u) < 0.35f ? HR_VINE_CLEMATIS : HR_VINE_IVY);
                        hc_pop(d);
                    }
                }
            }
            if (in->screen) {
                const double x = d->sx > 0.0 ? in->x1 + 0.12 : in->x0 - 0.12;
                push_at(d, x, 0.15 + dy, zf + 0.3, 1.0, 0.0);
                pm_scale(d->pm, 1.8f, (float)(y1 - dy - 0.45), 1.8f);
                pm_place(d->pm, PMK_R_PIPE_FE);
                hc_pop(d);
            }
            if (!cs->lean && in->face != HIF_CONCRETE && !in->design && hf(h, 6u) < trail * keep * 1.2f) {   /* (HM10: not over the rubble's stack; HM10b3a: no planting on a design's) */
                const double len = fmin(W - 0.2, 0.7 + 1.2 * hf(h, 7u));
                const double x = d->sx > 0.0 ? in->x1 - 0.05 : in->x0 + 0.05;   /* (the wall's frame runs to -x: box tops' as) */
                const double p[3] = { x, y1 + 0.14, zf - 0.08 };
                hc_push_wall(d, p, 0.0, -1.0);
                hr_trail(d->pm, (float)len, 0.8f + 1.4f * hf(h, 8u), home_trail_species(g->style, h + 7u));
                hc_pop(d);
            }
        }
        hc_done(d);
        d->D->st.inserts++;
        /* the retrofit layer keeps clear of it (a tower's head over the roof too; HM5n3b2: a solid one's cap and the lip of its
         * glass room; its deck kept for the retrofit layer's tank) */
        const double zb = in->kind == HI_TOWER ? in->z + home_tower_back(g, in) + 0.1 : in->z + 0.05;
        const int solid = home_tower_solid(in);
        const double lo[3] = { in->x0 - 0.1, y0 - 0.3, zf - 0.35 - (solid ? home_tower_lip(g, in) : 0.0) }, hi[3] = { in->x1 + 0.1, solid ? y1 + TOWER_CAP - 0.02 : y1 + 0.3, zb };
        hc_occupy(d, lo, hi);
        /* (HM10b3a: COL3's stack, its cap and header tank; its slab and the rooms on it) */
        HColStone S3;
        if (home_col_stone(g, in, &S3)) {
            const double lo3[3] = { fmin(S3.xw, S3.xb) - 0.3, S3.yb + dy, S3.zs - 0.2 }, hi3[3] = { fmax(S3.xw, S3.xb) + 0.3, S3.cap + HR_HDR_H + 0.5 + dy, S3.zb + 0.2 };
            hc_occupy(d, lo3, hi3);
            const double lo4[3] = { fmin(S3.xw, S3.sx) - 0.1, S3.foot - 0.1 + dy, S3.sz0 - 0.2 }, hi4[3] = { fmax(S3.xw, S3.sx) + 0.4, fmax(S3.yt, S3.by) + 0.3 + dy, S3.sz1 + 0.3 };
            hc_occupy(d, lo4, hi4);
        }
    }
    hs_stubs(d);   /* HM5c2c2: the starter bars on RCC and self-built roofs */
}
