#include "home_internal.h"
#include "home_shell.h"
#include "home_char_internal.h"
#include "pmodel_retrofit.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

/* ===========================================================================
 * Sheds, stores and yard things (residential roadmap HM7b2, ~/.claude/plans/residential-buildings.md "HM7b2"; the HM7b
 * reference board's "Yard things (b2)" column, docs/reference/residential/back_*.jpg)
 *
 * What owners keep behind the house, each a site of the row's graph (HSite.thing its make, .turn the side its front faces,
 * .n how many), so the rules, the walker's collision, the gates' swings and the grass read them as they read a shed:
 *
 *   HE_SHED    timber apex sheds, North America's gambrel sheds, steel sheds (Japan's monooki): the kit's
 *   HE_STORE   masonry stores and outhouses (brick, block bare or rendered, China's and Korea's grey brick): the shell's
 *   HE_LEANTO  a sheet roof on posts over a strip along the house's back wall (South-East Asia's back lanes)
 *   HE_LINE    a washing line (two T-posts, two posts, or a fixing on the back wall and a post), bare: pegs on the line
 *   HE_DRYER   a rotary dryer, mostly folded
 *   HE_THING   gas bottles, plastic and steel drums, jerrycans, a water butt, a tank on a steel stand, against a wall
 *
 * By region (the board's column; the user's answers of 2026-12-09: bare lines, no bicycles, doors shut and padlocked), each
 * unit's owner drawing from its style's table, poorer streets more drums and jerrycans and fewer dryers. Placed big things
 * first (the store or shed in a back corner, its door to the yard, then the lean-to, the dryer, the line), then the small
 * things against a wall. Kept clear: the house and its ground insertions, the boundaries and piers, the paths, drives and the
 * places kept for trees, the swing of every gate and door (home_gate_leaves) and a metre's way from a rear door to the house,
 * and THING_DOOR_CLEAR in front of a shed's or store's door.
 *
 * On each unit's own stream (its seed and "things"), after the back gates and before HM7a's finishes (whose beds lay round
 * them), so nothing built before changes. The shell builds the stores (home_shell.c add_store); hs_things dresses the rest
 * from the kit (pmodel_yard.c), counted apart from the house's budget as the boundaries behind are (HDressStats.things).
 * ========================================================================= */

#define MAX_OB    256
#define MAX_KEEP  48
#define TOUCH     0.08f   /* a side this near a solid's face stands against it */
#define GAP       0.03f   /* kept off what it stands against */

const char *home_thing_name(int kind, int thing) {
    static const char *const SK[HSK_COUNT] = { "apex shed", "gambrel shed", "steel shed" };
    static const char *const ST[HST_COUNT] = { "brick store", "block store", "rendered store", "grey brick store" };
    static const char *const LT[HLT_COUNT] = { "tin lean-to", "polycarbonate lean-to" };
    static const char *const LN[HLN_COUNT] = { "T-post line", "post line", "wall line" };
    static const char *const DR[HDY_COUNT] = { "folded dryer", "open dryer" };
    static const char *const TH[HTH_COUNT] = { "tall gas", "squat gas", "plastic drums", "steel drums", "jerrycans", "water butt", "tank stand" };
    switch (kind) {
    case HE_SHED:   return thing < HSK_COUNT ? SK[thing] : "shed";
    case HE_STORE:  return thing < HST_COUNT ? ST[thing] : "store";
    case HE_LEANTO: return thing < HLT_COUNT ? LT[thing] : "lean-to";
    case HE_LINE:   return thing < HLN_COUNT ? LN[thing] : "line";
    case HE_DRYER:  return thing < HDY_COUNT ? DR[thing] : "dryer";
    case HE_THING:  return thing < HTH_COUNT ? TH[thing] : "thing";
    case HE_BINS:   return home_block_bin_name(thing);
    default:        return "?";
    }
}

static int line_along_x(const HSite *s) { return s->x1 - s->x0 > s->z1 - s->z0; }

int home_thing_solids(const HSite *s, float (*r)[4], int max) {
    int n = 0;
#define RECT(a, b, c, d) do { if (n < max) { r[n][0] = (a); r[n][1] = (b); r[n][2] = (c); r[n][3] = (d); n++; } } while (0)
    switch (s->kind) {
    case HE_SHED: case HE_STORE: case HE_THING: case HE_BINS:   /* (HM8b3: a block's bin store whole) */
        RECT(s->x0, s->z0, s->x1, s->z1);
        break;
    case HE_LEANTO: {   /* its posts along its front: at its ends, and every 3 m between */
        const float L = s->x1 - s->x0, h = 0.5f * LEANTO_POST, z = s->z1 - 0.06f - h;
        int bays = (int)ceilf(L / 3.0f - 0.05f);
        bays = bays < 1 ? 1 : bays > HOME_THING_SOLIDS - 1 ? HOME_THING_SOLIDS - 1 : bays;
        for (int k = 0; k <= bays; ++k) {
            const float x = s->x0 + 0.06f + h + (L - 0.12f - 2.0f * h) * (float)k / (float)bays;
            RECT(x - h, z - h, x + h, z + h);
        }
        break;
    }
    case HE_LINE: {     /* its posts: at both ends, or at the far end of a line from the back wall */
        const int ax = line_along_x(s);
        const float h = LINE_POST;
        const float c = ax ? 0.5f * (s->z0 + s->z1) : 0.5f * (s->x0 + s->x1);
        const float a0 = (ax ? s->x0 : s->z0) + h, a1 = (ax ? s->x1 : s->z1) - h;
        for (int e = 0; e < 2; ++e) {
            if (e == 0 && s->thing == HLN_WALL) continue;
            const float a = e ? a1 : a0;
            if (ax) RECT(a - h, c - h, a + h, c + h);
            else RECT(c - h, a - h, c + h, a + h);
        }
        break;
    }
    case HE_DRYER: {
        const float cx = 0.5f * (s->x0 + s->x1), cz = 0.5f * (s->z0 + s->z1);
        RECT(cx - DRYER_POLE, cz - DRYER_POLE, cx + DRYER_POLE, cz + DRYER_POLE);
        break;
    }
    default: break;
    }
#undef RECT
    return n;
}

/* ---------------------------------------------------------------------------
 * The tables
 * ------------------------------------------------------------------------- */

typedef struct ThingDef {
    float   shed;               /* a shed's chance (where the garden has none yet) */
    float   shedW[HSK_COUNT];   /* ...its make */
    float   store;              /* a masonry store's chance */
    uint8_t storeKind, storeAlt;   /* its make (the poorer street's the alternative, half the time) */
    float   leanto, poly;       /* a lean-to's chance; polycarbonate's share of them */
    float   dryer, line;        /* a rotary dryer's chance; else a line's */
    float   lineW[HLN_COUNT];
    float   gas;                /* gas bottles' chance... */
    uint8_t gasKind, gasN;      /* ...their make and how many at most */
    float   drums, steelDrums;  /* drums' chance (more on a poorer street); steel's share */
    float   jerry, butt, tank;
    uint8_t front;              /* the small things in the front yard too (the walled styles: the block sheet's panel 4) */
} ThingDef;

static ThingDef thing_def(int style) {
    ThingDef D;
    memset(&D, 0, sizeof(D));
    D.shedW[HSK_APEX] = 1.0f;
    D.lineW[HLN_POSTS] = 1.0f;
    D.gasKind = HTH_GAS_SQUAT; D.gasN = 1;
    switch (style) {
    /* North America: timber apex and gambrel sheds, a T-post line now and then, a rain barrel */
    case HS_CRAFTSMAN: case HS_SPANISH: case HS_MIDCENTURY: case HS_BUILDERCOLONIAL:
        D.shed = 0.45f; D.shedW[HSK_APEX] = 0.45f; D.shedW[HSK_GAMBREL] = 0.45f; D.shedW[HSK_STEEL] = 0.1f;
        D.line = 0.2f; D.lineW[HLN_TPOST] = 1.0f; D.lineW[HLN_POSTS] = 0.3f;
        D.butt = 0.12f; D.drums = 0.04f; D.steelDrums = 1.0f;
        break;
    case HS_ROWHOUSE: case HS_TRIPLEDECKER:
        D.shed = 0.2f; D.shedW[HSK_APEX] = 0.5f; D.shedW[HSK_STEEL] = 0.5f;
        D.line = 0.35f; D.lineW[HLN_TPOST] = 0.6f; D.lineW[HLN_WALL] = 1.0f;
        D.butt = 0.1f;
        break;
    /* Britain's old terraces: brick outhouses against the yard wall, timber sheds, lines from the back wall to a post */
    case HS_VICTORIAN: case HS_GEORGIAN: case HS_TENEMENT:
        D.store = 0.55f; D.storeKind = HST_BRICK; D.storeAlt = HST_BRICK;
        D.shed = 0.3f;
        D.dryer = 0.12f; D.line = 0.5f; D.lineW[HLN_WALL] = 1.0f; D.lineW[HLN_POSTS] = style == HS_TENEMENT ? 1.5f : 0.4f;
        D.butt = 0.25f; D.gas = 0.04f; D.gasKind = HTH_GAS_TALL; D.gasN = 2;
        break;
    /* Britain's semis and estates: timber sheds, rotary dryers on a slab, butts; a post-war coal store */
    case HS_INTERWAR: case HS_POSTWAR: case HS_MODERN:
        D.shed = 0.55f; D.shedW[HSK_STEEL] = 0.12f;
        D.store = style == HS_POSTWAR ? 0.15f : 0.05f; D.storeKind = HST_BRICK; D.storeAlt = HST_BLOCK;
        D.dryer = 0.55f; D.line = 0.35f; D.lineW[HLN_TPOST] = 0.5f; D.lineW[HLN_POSTS] = 1.0f;
        D.butt = 0.35f; D.gas = 0.03f; D.gasKind = HTH_GAS_TALL; D.gasN = 2;
        break;
    /* Southern Europe: lines, butane bottles, a rendered store */
    case HS_SEU_VILLA: case HS_TOWNHOUSE:
        D.store = 0.25f; D.storeKind = HST_RENDER; D.storeAlt = HST_BLOCK;
        D.shed = 0.08f; D.shedW[HSK_APEX] = 0.0f; D.shedW[HSK_STEEL] = 1.0f;
        D.line = 0.65f; D.lineW[HLN_POSTS] = 1.0f; D.lineW[HLN_WALL] = 0.6f;
        D.gas = 0.5f; D.gasN = 2; D.tank = 0.08f; D.drums = 0.05f;
        break;
    /* East Asia: Japan's steel monooki and its gas bottles chained to the back wall; China's and Korea's grey brick stores */
    case HS_JAPAN:
        D.shed = 0.6f; D.shedW[HSK_APEX] = 0.0f; D.shedW[HSK_STEEL] = 1.0f;
        D.line = 0.3f; D.lineW[HLN_POSTS] = 1.0f;
        D.gas = 0.7f; D.gasKind = HTH_GAS_TALL; D.gasN = 2;
        break;
    case HS_CHINA: case HS_KOREA:
        D.store = 0.5f; D.storeKind = HST_GREY; D.storeAlt = HST_GREY;
        D.line = 0.35f; D.lineW[HLN_POSTS] = 1.0f;
        D.gas = 0.4f; D.drums = 0.1f; D.jerry = 0.05f;
        break;
    /* South-East Asia: lean-tos over the back wall, gas bottles, drums, poles */
    case HS_SHOPHOUSE: case HS_LINKHOUSE:
        D.leanto = 0.6f; D.poly = 0.4f;
        D.line = 0.4f; D.lineW[HLN_POSTS] = 1.0f; D.lineW[HLN_WALL] = 0.8f;
        D.gas = 0.65f; D.gasN = 2; D.drums = 0.35f; D.tank = 0.12f; D.jerry = 0.05f;
        break;
    /* South Asia: gas bottles, tanks on stands, drums, lines */
    case HS_RCC: case HS_BUNGALOW:
        D.store = 0.18f; D.storeKind = HST_BLOCK; D.storeAlt = HST_RENDER;
        D.leanto = 0.2f;
        D.line = 0.5f; D.lineW[HLN_POSTS] = 1.0f;
        D.gas = 0.7f; D.gasN = 2; D.tank = 0.35f; D.drums = 0.4f; D.steelDrums = 0.3f; D.jerry = 0.1f;
        break;
    /* the Middle East: little in the yard */
    case HS_MENA_VILLA: case HS_COURTYARD:
        D.store = 0.1f; D.storeKind = HST_RENDER; D.storeAlt = HST_RENDER;
        D.line = 0.15f; D.lineW[HLN_POSTS] = 1.0f;
        D.gas = 0.35f; D.tank = 0.2f;
        break;
    /* Africa: drums, jerrycans, lines, a tank on a stand, block stores; in the walled styles' front yards too */
    case HS_BLOCK: case HS_WALLED:
        D.store = 0.35f; D.storeKind = HST_BLOCK; D.storeAlt = HST_RENDER;
        D.leanto = 0.15f;
        D.line = 0.6f; D.lineW[HLN_POSTS] = 1.0f;
        D.gas = 0.25f; D.drums = 0.6f; D.steelDrums = 0.3f; D.jerry = 0.6f; D.tank = 0.35f;
        D.front = 1;
        break;
    /* Latin America: tanks on stands, lines, block stores, gas bottles */
    case HS_SELFBUILT: case HS_COLONIAL:
        D.store = 0.3f; D.storeKind = style == HS_SELFBUILT ? HST_BLOCK : HST_RENDER; D.storeAlt = HST_BLOCK;
        D.leanto = 0.2f;
        D.line = 0.5f; D.lineW[HLN_POSTS] = 1.0f; D.lineW[HLN_WALL] = 0.4f;
        D.gas = 0.45f; D.gasKind = HTH_GAS_TALL; D.tank = 0.45f; D.drums = 0.25f; D.jerry = 0.1f;
        D.front = style == HS_SELFBUILT;
        break;
    default: break;
    }
    return D;
}

/* ---------------------------------------------------------------------------
 * The yard: what stands in it, what must stay clear
 * ------------------------------------------------------------------------- */

enum { OB_SOLID = 1,    /* a face to stand against (a wall, a fence, the house, a shed) */
       OB_TALL = 2,     /* stands in the way only of tall things (a lean-to's roof, a line's span) */
       OB_LOW = 4 };    /* stands in the way only of low things (a line overhead does not; its posts do) */

typedef struct Ob { float x0, z0, x1, z1; uint8_t f; } Ob;

typedef struct Yard {
    const HGraph *g;
    int   u;
    float x0, z0, x1, z1;      /* the yard (the row's frame) */
    float houseZ;              /* the house's back (a rear yard's front) */
    int   rear;                /* a rear yard (else the front) */
    Ob    ob[MAX_OB];
    int   nob;
    Ob    keep[MAX_KEEP];
    int   nkeep;
} Yard;

static void add_ob(Yard *Y, float x0, float z0, float x1, float z1, int f) {
    if (Y->nob >= MAX_OB) return;
    if (x1 < Y->x0 - 0.5f || x0 > Y->x1 + 0.5f || z1 < Y->z0 - 0.5f || z0 > Y->z1 + 0.5f) return;
    Ob *o = &Y->ob[Y->nob++];
    o->x0 = fminf(x0, x1); o->x1 = fmaxf(x0, x1); o->z0 = fminf(z0, z1); o->z1 = fmaxf(z0, z1); o->f = (uint8_t)f;
}
static void add_keep(Yard *Y, float x0, float z0, float x1, float z1) {
    if (Y->nkeep >= MAX_KEEP) return;
    Ob *o = &Y->keep[Y->nkeep++];
    o->x0 = fminf(x0, x1); o->x1 = fmaxf(x0, x1); o->z0 = fminf(z0, z1); o->z1 = fmaxf(z0, z1); o->f = 0;
}

static int meets(const Ob *o, float x0, float z0, float x1, float z1, float pad) {
    return x1 + pad > o->x0 && x0 - pad < o->x1 && z1 + pad > o->z0 && z0 - pad < o->z1;
}

/* a site's obstacles: what of it stands in whose way */
static void site_obs(Yard *Y, const HSite *s) {
    if (home_site_cover(s->kind)) return;
    switch (s->kind) {
    case HE_LINE: case HE_DRYER: case HE_LEANTO: {
        float R[HOME_THING_SOLIDS][4];
        const int n = home_thing_solids(s, R, HOME_THING_SOLIDS);
        for (int k = 0; k < n; ++k) add_ob(Y, R[k][0], R[k][1], R[k][2], R[k][3], 0);
        /* the span or roof over the rest: in tall things' way (a dryer's arms in everything's: they turn) */
        add_ob(Y, s->x0, s->z0, s->x1, s->z1, s->kind == HE_DRYER ? 0 : OB_TALL);
        return;
    }
    case HE_SHED: case HE_STORE:
        add_ob(Y, s->x0, s->z0, s->x1, s->z1, OB_SOLID);
        return;
    case HE_THING:
        add_ob(Y, s->x0, s->z0, s->x1, s->z1, s->thing == HTH_TANK ? OB_SOLID : 0);
        return;
    default:
        add_ob(Y, s->x0, s->z0, s->x1, s->z1, 0);
        return;
    }
}

static void gather(Yard *Y) {
    const HGraph *g = Y->g;
    for (int i = 0; i < g->nvol; ++i) {
        const HVol *v = &g->vol[i];
        if (v->y0 > 0.01f) continue;
        if (v->role == HV_PORCH && v->kind == HP_CANOPY) continue;
        add_ob(Y, v->x0, v->z0, v->x1, v->z1, OB_SOLID);
    }
    for (int i = 0; i < g->nins; ++i) {
        const HInsert *in = &g->ins[i];
        if (in->s0 != 0) continue;
        float a0, a1, b0, b1;
        if (!home_insert_membered(in)) {
            home_ins_rect(in, in->x0, in->x1, 0.0f, fmaxf(in->depth, in->w) + 0.3f, &a0, &a1, &b0, &b1);
            add_ob(Y, a0, b0, a1, b1, 0);
            continue;
        }
        /* (a membered one: each member's footprint, as the insertions' rules see it, and a margin) */
        HMember M[HG_MAX_MEMBERS];
        const int nm = home_insert_members(g, in, M, HG_MAX_MEMBERS);
        for (int k = 0; k < nm; ++k) {
            const HMember *e = &M[k];
            float x0 = 1e9f, x1 = -1e9f, c0 = 1e9f, c1 = -1e9f;
            for (int q = 0; q < e->n; ++q) {
                x0 = fminf(x0, e->p[q][0]); x1 = fmaxf(x1, e->p[q][0]);
                c0 = fminf(c0, e->p[q][1]); c1 = fmaxf(c1, e->p[q][1]);
            }
            const float d0 = e->axis == HMB_ELEV ? e->a0 : c0, d1 = e->axis == HMB_ELEV ? e->a1 : c1;
            home_ins_rect(in, x0 - 0.1f, x1 + 0.1f, fmaxf(d0, 0.0f), d1 + 0.1f, &a0, &a1, &b0, &b1);
            add_ob(Y, a0, b0, a1, b1, 0);
        }
        home_ins_rect(in, in->x0, in->x1, 0.0f, 0.5f, &a0, &a1, &b0, &b1);
        add_ob(Y, a0, b0, a1, b1, 0);
    }
    /* (HM10b2b: the triple-decker's buttresses' feet, out in the front yard) */
    for (int u = 0; u < g->nunit; ++u) {
        HTdButt bt[2];
        const int nb = home_td_butts(g, u, bt);
        for (int k = 0; k < nb; ++k) add_ob(Y, bt[k].x0, bt[k].zf, bt[k].x1, bt[k].z1, OB_SOLID);
    }
    for (int i = 0; i < g->nchim; ++i) {
        const HChimney *k = &g->chim[i];
        if (k->on == HC_MASS) add_ob(Y, k->x - 0.5f * k->w, k->z - 0.5f * k->d, k->x + 0.5f * k->w, k->z + 0.5f * k->d, OB_SOLID);
    }
    for (int i = 0; i < g->nbound; ++i) {
        const HBound *b = &g->bound[i];
        if (b->kind == HB_NONE) continue;
        float x0, z0, x1, z1;
        home_bound_rect(g, b, &x0, &z0, &x1, &z1);
        add_ob(Y, x0, z0, x1, z1, OB_SOLID);
    }
    if (g->bset.drawn) {
        HPier P[160];
        const int np = home_piers(g, P, 160);
        const float pw = 0.5f * g->bset.pierW + 0.02f;
        for (int k = 0; k < np; ++k) add_ob(Y, P[k].x - pw, P[k].z - pw, P[k].x + pw, P[k].z + pw, OB_SOLID);
    }
    for (int i = 0; i < g->nsite; ++i) site_obs(Y, &g->site[i]);
    /* the gates' and doors' swings, and a metre's way from a rear door to the house */
    HLeaf L[2 * HG_MAX_GATE + HG_MAX_BGATE];
    const int nl = home_gate_leaves(g, L, 2 * HG_MAX_GATE + HG_MAX_BGATE);
    for (int k = 0; k < nl; ++k) {
        float x0, z0, x1, z1;
        home_leaf_sweep(&L[k], &x0, &z0, &x1, &z1);
        add_keep(Y, x0 - 0.1f, z0 - 0.1f, x1 + 0.1f, z1 + 0.1f);
    }
    for (int i = 0; i < g->nbgate; ++i) {
        const HBGate *gt = &g->bgate[i];
        if (gt->unit != Y->u) continue;
        const float xm = 0.5f * (gt->x0 + gt->x1), hw = fmaxf(0.5f, 0.5f * (gt->x1 - gt->x0));
        if (gt->line == HBR_REAR) add_keep(Y, xm - hw, Y->houseZ, xm + hw, gt->z);
    }
    /* the path from the front gate to the door, in a front yard: along it a strip each side kept to walk */
    for (int i = 0; i < g->nsite; ++i) {
        const HSite *s = &g->site[i];
        if (s->unit == Y->u && (s->kind == HE_PATH || s->kind == HE_DRIVE)) add_keep(Y, s->x0 - 0.15f, s->z0, s->x1 + 0.15f, s->z1);
    }
}

/* Whether a rectangle is free: in the yard, clear of every obstacle in its way and every kept place. tall: it rises past a
 * line's span or under a lean-to's roof; low: it stands under them. */
static int is_free(const Yard *Y, float x0, float z0, float x1, float z1, int tall) {
    if (x0 < Y->x0 - 1e-4f || x1 > Y->x1 + 1e-4f || z0 < Y->z0 - 1e-4f || z1 > Y->z1 + 1e-4f) return 0;
    for (int i = 0; i < Y->nob; ++i) {
        const Ob *o = &Y->ob[i];
        if ((o->f & OB_TALL) && !tall) continue;
        if ((o->f & OB_LOW) && tall) continue;
        if (meets(o, x0, z0, x1, z1, -1e-4f)) return 0;
    }
    for (int i = 0; i < Y->nkeep; ++i)
        if (meets(&Y->keep[i], x0, z0, x1, z1, -1e-4f)) return 0;
    return 1;
}

/* How much of a side (from a to b along it, at c across, facing out the way s says: -1 towards less) a solid face (or the yard's
 * own edge, where nothing is drawn) stands against, as a share of its length */
static float backed(const Yard *Y, int alongX, float a, float b, float c, int s) {
    /* (the plot's own lines: its sides, and a rear yard's back or a front yard's street line; not the rear yard's front,
     * which is open beside an outrigger) */
    if (alongX ? (s < 0 ? !Y->rear && c <= Y->z0 + TOUCH : Y->rear && c >= Y->z1 - TOUCH) : (s < 0 ? c <= Y->x0 + TOUCH : c >= Y->x1 - TOUCH)) return 1.0f;
    float best = 0.0f;
    for (int i = 0; i < Y->nob; ++i) {
        const Ob *o = &Y->ob[i];
        if (!(o->f & OB_SOLID)) continue;
        const float face = alongX ? (s < 0 ? o->z1 : o->z0) : (s < 0 ? o->x1 : o->x0);
        if (fabsf(face - c) > TOUCH) continue;
        const float lo = fmaxf(a, alongX ? o->x0 : o->z0), hi = fminf(b, alongX ? o->x1 : o->z1);
        if (hi > lo) best += (hi - lo) / (b - a);
    }
    return fminf(best, 1.0f);
}

/* A rectangle w across its front and d deep, its front facing `turn`: its plan with its back at (bx, bz)'s side... the plan
 * from its back's middle point. The sides: S front -z (its back +z), N front +z, W front -x, E front +x. */
static void plan_of(int turn, float w, float d, float cx, float cz, float *x0, float *z0, float *x1, float *z1) {
    /* (cx, cz): the middle of its plan */
    const int alongX = turn == HSIDE_S || turn == HSIDE_N;
    const float hx = 0.5f * (alongX ? w : d), hz = 0.5f * (alongX ? d : w);
    *x0 = cx - hx; *x1 = cx + hx; *z0 = cz - hz; *z1 = cz + hz;
}

/* its back side against something: the share of it backed */
static float back_share(const Yard *Y, int turn, float x0, float z0, float x1, float z1) {
    switch (turn) {
    case HSIDE_S: return backed(Y, 1, x0, x1, z1, +1);
    case HSIDE_N: return backed(Y, 1, x0, x1, z0, -1);
    case HSIDE_W: return backed(Y, 0, z0, z1, x1, +1);
    default:      return backed(Y, 0, z0, z1, x0, -1);
    }
}
/* the most either flank (left or right of its front) stands against */
static float flank_share(const Yard *Y, int turn, float x0, float z0, float x1, float z1) {
    if (turn == HSIDE_S || turn == HSIDE_N) return fmaxf(backed(Y, 0, z0, z1, x0, -1), backed(Y, 0, z0, z1, x1, +1));
    return fmaxf(backed(Y, 1, x0, x1, z0, -1), backed(Y, 1, x0, x1, z1, +1));
}
/* the box in front of its front, `deep` out, over `w` of its middle */
static void front_box(int turn, float x0, float z0, float x1, float z1, float w, float deep, float *a0, float *b0, float *a1, float *b1) {
    const float cx = 0.5f * (x0 + x1), cz = 0.5f * (z0 + z1);
    switch (turn) {
    case HSIDE_S: *a0 = cx - 0.5f * w; *a1 = cx + 0.5f * w; *b0 = z0 - deep; *b1 = z0; break;
    case HSIDE_N: *a0 = cx - 0.5f * w; *a1 = cx + 0.5f * w; *b0 = z1; *b1 = z1 + deep; break;
    case HSIDE_W: *a0 = x0 - deep; *a1 = x0; *b0 = cz - 0.5f * w; *b1 = cz + 0.5f * w; break;
    default:      *a0 = x1; *a1 = x1 + deep; *b0 = cz - 0.5f * w; *b1 = cz + 0.5f * w; break;
    }
}

enum { WANT_CORNER = 1,   /* a back corner: backed and flanked, far from the house */
       WANT_HOUSE = 2,    /* against the house's back wall */
       WANT_WALL = 4,     /* against any wall or fence */
       WANT_DOOR = 8 };   /* its front kept clear THING_DOOR_CLEAR to the yard */

typedef struct Spot { float x0, z0, x1, z1; int turn; float score; } Spot;

/* The best place for a rectangle w by d (its front facing out from a wall), by what it wants; 0 where none */
static int find_spot(Yard *Y, float w, float d, int want, int tall, uint32_t h, Spot *out) {
    /* the candidates' middles: along every face it may stand against, at the yard's edges and every obstacle's sides */
    float xs[2 * MAX_OB + 4], zs[2 * MAX_OB + 4];
    int nx = 0, nz = 0;
    xs[nx++] = Y->x0; xs[nx++] = Y->x1; zs[nz++] = Y->z0; zs[nz++] = Y->z1;
    for (int i = 0; i < Y->nob; ++i) {
        const Ob *o = &Y->ob[i];
        if (o->x1 >= Y->x0 - 0.1f && o->x1 <= Y->x1) xs[nx++] = o->x1;
        if (o->x0 >= Y->x0 && o->x0 <= Y->x1 + 0.1f) xs[nx++] = o->x0;
        if (o->z1 >= Y->z0 - 0.1f && o->z1 <= Y->z1) zs[nz++] = o->z1;
        if (o->z0 >= Y->z0 && o->z0 <= Y->z1 + 0.1f) zs[nz++] = o->z0;
    }
    for (int i = 0; i < Y->nkeep; ++i) {
        const Ob *o = &Y->keep[i];
        xs[nx++] = o->x1; xs[nx++] = o->x0; zs[nz++] = o->z1; zs[nz++] = o->z0;
    }
    int found = 0;
    for (int turn = 0; turn < 4; ++turn) {
        const int alongX = turn == HSIDE_S || turn == HSIDE_N;
        const float hx = 0.5f * (alongX ? w : d) + GAP, hz = 0.5f * (alongX ? d : w) + GAP;
        for (int i = 0; i < nx; ++i)
            for (int s = 0; s < 2; ++s) {
                const float cx = s ? xs[i] - hx : xs[i] + hx;
                for (int j = 0; j < nz; ++j)
                    for (int t = 0; t < 2; ++t) {
                        const float cz = t ? zs[j] - hz : zs[j] + hz;
                        float x0, z0, x1, z1;
                        plan_of(turn, w, d, cx, cz, &x0, &z0, &x1, &z1);
                        if (!is_free(Y, x0, z0, x1, z1, tall)) continue;
                        /* (its back GAP off what it stands against) */
                        float b0x = x0, b0z = z0, b1x = x1, b1z = z1;
                        switch (turn) {
                        case HSIDE_S: b1z += GAP; break;
                        case HSIDE_N: b0z -= GAP; break;
                        case HSIDE_W: b1x += GAP; break;
                        default:      b0x -= GAP; break;
                        }
                        const float back = back_share(Y, turn, b0x, b0z, b1x, b1z);
                        if (back < 0.6f) continue;
                        float score = back;
                        if (want & WANT_CORNER) {
                            const float fl = flank_share(Y, turn, x0 - GAP, z0 - GAP, x1 + GAP, z1 + GAP);
                            if (fl < 0.5f) continue;
                            score += fl;
                            if (Y->rear) score += 0.3f * (0.5f * (z0 + z1) - Y->z0) / fmaxf(1.0f, Y->z1 - Y->z0);   /* (away from the house) */
                            /* (its door to the house or the yard, not to a wall a step away) */
                        }
                        if (want & WANT_HOUSE) {
                            /* its back to the house: the house's back face is at Y->houseZ, its front faces +z */
                            if (!(Y->rear && turn == HSIDE_N && z0 < Y->houseZ + TOUCH + GAP)) continue;
                        }
                        if (want & WANT_DOOR) {
                            float a0, c0, a1, c1;
                            front_box(turn, x0, z0, x1, z1, fminf(alongX ? w : w, 1.0f), THING_DOOR_CLEAR, &a0, &c0, &a1, &c1);
                            if (!is_free(Y, a0, c0, a1, c1, 0)) continue;
                            if (Y->rear && turn == HSIDE_S) score += 0.2f;   /* (facing the house: the way back from it) */
                        }
                        score += 0.05f * hash_float(hash_combine(h, (uint32_t)(turn * 7919 + i * 131 + j * 17 + s * 3 + t)));
                        if (!found || score > out->score) {
                            out->x0 = x0; out->z0 = z0; out->x1 = x1; out->z1 = z1; out->turn = turn; out->score = score;
                            found = 1;
                        }
                    }
            }
    }
    return found;
}

static int add_thing(HGraph *g, Yard *Y, int kind, int thing, int turn, int n, int var, float x0, float z0, float x1, float z1) {
    if (g->nsite >= HG_MAX_SITE) return -1;
    HSite *s = &g->site[g->nsite];
    memset(s, 0, sizeof(*s));
    s->kind = (uint8_t)kind; s->unit = (int8_t)Y->u; s->door = -1;
    s->thing = (uint8_t)thing; s->turn = (uint8_t)turn; s->n = (uint8_t)n; s->var = (uint8_t)var;
    s->x0 = x0; s->z0 = z0; s->x1 = x1; s->z1 = z1;
    site_obs(Y, s);
    return g->nsite++;
}

static int pick_w(Rng *r, const float *w, int n) {
    float t = 0.0f;
    for (int i = 0; i < n; ++i) t += w[i];
    if (t <= 0.0f) return 0;
    float x = rng_float(r) * t;
    for (int i = 0; i < n; ++i) {
        if (x < w[i]) return i;
        x -= w[i];
    }
    return n - 1;
}

/* ---------------------------------------------------------------------------
 * Placing them
 * ------------------------------------------------------------------------- */

/* a shed's size by its make (w across its door's front, d deep), the region's: Britain's 6 x 4 ft to 8 x 6, North America's
 * 8 x 10, Japan's shallow monooki */
static void shed_size(Rng *r, int make, int region, float *w, float *d) {
    switch (make) {
    case HSK_GAMBREL: *w = rng_range(r, 2.4f, 3.0f); *d = rng_range(r, 2.4f, 3.6f); break;
    case HSK_STEEL:
        if (region == PLAN_REGION_EAS) { *w = rng_range(r, 1.3f, 2.2f); *d = rng_range(r, 0.75f, 0.9f); }
        else { *w = rng_range(r, 1.5f, 2.2f); *d = rng_range(r, 1.0f, 1.6f); }
        break;
    default:
        if (region == PLAN_REGION_NA) { *w = rng_range(r, 2.0f, 2.6f); *d = rng_range(r, 2.0f, 3.0f); }
        else { *w = rng_range(r, 1.2f, 1.9f); *d = rng_range(r, 1.8f, 2.5f); }   /* (its door in its gable end: w across it) */
        break;
    }
}

static void store_size(Rng *r, int make, float *w, float *d) {
    switch (make) {
    case HST_BRICK: *w = rng_range(r, 1.2f, 1.7f); *d = rng_range(r, 1.2f, 1.8f); break;   /* an outhouse: a privy, a coal store */
    case HST_GREY:  *w = rng_range(r, 1.6f, 2.8f); *d = rng_range(r, 1.2f, 1.8f); break;
    default:        *w = rng_range(r, 1.5f, 2.5f); *d = rng_range(r, 1.4f, 2.0f); break;
    }
}

/* tries the size, then smaller (to `least` of it) */
static int fit(Yard *Y, float w, float d, int want, int tall, uint32_t h, float least, Spot *S) {
    for (int k = 0; k < 4; ++k) {
        const float s = 1.0f - (1.0f - least) * (float)k / 3.0f;
        if (find_spot(Y, w * s, d * s, want, tall, h + (uint32_t)k, S)) return 1;
    }
    return 0;
}

/* a lean-to along the house's back wall: the longest clear run of its strip (2 m at least), depth d */
static int place_leanto(HGraph *g, Yard *Y, Rng *r, float pPoly) {
    const float d = fminf(rng_range(r, 1.5f, 2.4f), Y->z1 - Y->houseZ - 1.0f);
    if (d < 1.2f) return 0;
    const float z0 = Y->houseZ, z1 = z0 + d;
    float best0 = 0.0f, best1 = 0.0f, run0 = -1.0f;
    const float step = 0.1f;
    for (float x = Y->x0; x <= Y->x1 + 1e-4f; x += step) {
        const float xb = fminf(x + step, Y->x1);
        const int ok = xb - x > 1e-4f && is_free(Y, x, z0 + 0.01f, xb, z1, 1);
        if (ok && run0 < 0.0f) run0 = x;
        if ((!ok || xb >= Y->x1 - 1e-4f) && run0 >= 0.0f) {
            const float e = ok ? xb : x;
            if (e - run0 > best1 - best0) { best0 = run0; best1 = e; }
            run0 = -1.0f;
        }
        if (xb >= Y->x1 - 1e-4f) break;
    }
    if (best1 - best0 < 2.0f) return 0;
    /* (its back against the house: the whole run backed by the house's wall) */
    if (backed(Y, 1, best0, best1, z0, -1) < 0.8f) return 0;
    const int make = rng_float(r) < pPoly ? HLT_POLY : HLT_TIN;
    return add_thing(g, Y, HE_LEANTO, make, HSIDE_N, 0, (int)(rng_float(r) * 255.0f), best0, z0, best1, z1) >= 0;
}

/* a rotary dryer: the square its arms sweep (side 2r, r 1.2-1.6 m), clear of everything, in the yard's open middle */
static int place_dryer(HGraph *g, Yard *Y, Rng *r, int open) {
    float rad = rng_range(r, 1.25f, 1.6f);
    for (int k = 0; k < 3; ++k, rad -= 0.12f) {
        const float s = 2.0f * rad;
        if (Y->x1 - Y->x0 < s + 0.2f || Y->z1 - Y->z0 < s + 0.2f) continue;
        float bx = 0.0f, bz = 0.0f, bs = -1e9f;
        for (float cz = Y->z0 + rad + 0.1f; cz <= Y->z1 - rad - 0.1f + 1e-4f; cz += 0.2f)
            for (float cx = Y->x0 + rad + 0.1f; cx <= Y->x1 - rad - 0.1f + 1e-4f; cx += 0.2f) {
                if (!is_free(Y, cx - rad, cz - rad, cx + rad, cz + rad, 1)) continue;
                const float score = -fabsf(cx - 0.5f * (Y->x0 + Y->x1)) - 0.5f * fabsf(cz - 0.5f * (Y->z0 + Y->z1));
                if (score > bs) { bs = score; bx = cx; bz = cz; }
            }
        if (bs > -1e8f) return add_thing(g, Y, HE_DRYER, open ? HDY_OPEN : HDY_FOLDED, 0, 0, (int)(rng_float(r) * 255.0f), bx - rad, bz - rad, bx + rad, bz + rad) >= 0;
    }
    return 0;
}

/* a line the yard's long way (front to back): from the house's back wall (HLN_WALL) or a post near it to a post near the far
 * end, 2.5 m at least; T-posts' crossbars 0.6 m across. Down the yard's middle or a third of the way across. */
static int place_line(HGraph *g, Yard *Y, Rng *r, int make) {
    const float half = make == HLN_TPOST ? 0.32f : LINE_POST + 0.02f;
    const float a0 = make == HLN_WALL ? Y->houseZ : Y->houseZ + rng_range(r, 0.4f, 1.0f);
    const float a1 = Y->z1 - rng_range(r, 0.35f, 0.7f);
    if (a1 - a0 < 2.5f) return 0;
    const float W = Y->x1 - Y->x0;
    static const float AT[5] = { 0.5f, 0.35f, 0.65f, 0.25f, 0.75f };
    const int k0 = (int)(rng_float(r) * 2.0f);
    for (int k = 0; k < 5; ++k) {
        const float cx = Y->x0 + W * AT[(k + k0) % 5];
        if (cx - half < Y->x0 + 0.2f || cx + half > Y->x1 - 0.2f) continue;
        /* (the span clear of everything tall; its posts' feet clear of everything) */
        if (!is_free(Y, cx - half, a0 + (make == HLN_WALL ? 0.01f : 0.0f), cx + half, a1, 1)) continue;
        if (make == HLN_WALL && backed(Y, 1, cx - 0.1f, cx + 0.1f, a0, -1) < 0.9f) continue;   /* (the fixing on the house's wall) */
        return add_thing(g, Y, HE_LINE, make, 0, make == HLN_TPOST ? 4 : 1, (int)(rng_float(r) * 255.0f), cx - half, a0, cx + half, a1) >= 0;
    }
    return 0;
}

/* small things against a wall: w across, d deep each, n in a row */
static int place_small(HGraph *g, Yard *Y, Rng *r, int thing, int n, int want) {
    float w, d;
    switch (thing) {
    case HTH_GAS_TALL:  w = 0.40f * (float)n + 0.05f * (float)(n - 1); d = 0.40f; break;
    case HTH_GAS_SQUAT: w = 0.34f * (float)n + 0.04f * (float)(n - 1); d = 0.34f; break;
    case HTH_DRUM_POLY: case HTH_DRUM_STEEL: w = 0.60f * (float)n + 0.03f * (float)(n - 1); d = 0.60f; break;
    case HTH_JERRY:     w = 0.20f * (float)((n + 1) / 2) + 0.03f * (float)((n - 1) / 2); d = n > 1 ? 0.78f : 0.38f; break;
    case HTH_BUTT:      w = 0.62f; d = 0.62f; break;
    case HTH_TANK:      w = 1.25f; d = 1.25f; break;
    default: return 0;
    }
    Spot S;
    const uint32_t h = rng_u32(r);
    const int tall = thing == HTH_TANK;
    if (!find_spot(Y, w, d, want, tall, h, &S) && !(want != WANT_WALL && find_spot(Y, w, d, WANT_WALL, tall, h, &S))) return 0;
    return add_thing(g, Y, HE_THING, thing, S.turn, n, (int)(rng_float(r) * 255.0f), S.x0, S.z0, S.x1, S.z1) >= 0;
}

static void dress_yard(HGraph *g, Yard *Y, const ThingDef *D, Rng *r, int existingShed) {
    const float aff = g->affluence, poor = 1.0f - aff;
    const int region = g->region, up = home_upkeep(g, Y->u);
    if (Y->rear) {
        /* the store or the shed: one of the two (an outhouse yard sometimes has both: Britain's old terraces) */
        int big = existingShed;
        if (!big && rng_float(r) < D->store * (0.8f + 0.4f * poor)) {
            const int make = rng_float(r) < 0.5f * poor ? D->storeAlt : D->storeKind;
            float w, d;
            store_size(r, make, &w, &d);
            Spot S;
            if (fit(Y, w, d, WANT_CORNER | WANT_DOOR, 1, rng_u32(r), 0.8f, &S)) {
                add_thing(g, Y, HE_STORE, make, S.turn, 0, (int)(rng_float(r) * 255.0f), S.x0, S.z0, S.x1, S.z1);
                float a0, b0, a1, b1;
                front_box(S.turn, S.x0, S.z0, S.x1, S.z1, 0.9f, THING_DOOR_CLEAR, &a0, &b0, &a1, &b1);
                add_keep(Y, a0, b0, a1, b1);
                big = 1;
            }
        }
        const int both = region == PLAN_REGION_UK && (g->style == HS_VICTORIAN || g->style == HS_GEORGIAN);
        if ((!big || (both && rng_float(r) < 0.25f)) && rng_float(r) < D->shed * (0.7f + 0.6f * aff)) {
            const int make = pick_w(r, D->shedW, HSK_COUNT);
            float w, d;
            shed_size(r, make, region, &w, &d);
            Spot S;
            if (fit(Y, w, d, WANT_CORNER | WANT_DOOR, 1, rng_u32(r), 0.7f, &S)) {
                add_thing(g, Y, HE_SHED, make, S.turn, 0, (int)(rng_float(r) * 255.0f), S.x0, S.z0, S.x1, S.z1);
                float a0, b0, a1, b1;
                front_box(S.turn, S.x0, S.z0, S.x1, S.z1, make == HSK_GAMBREL ? 1.6f : 1.0f, THING_DOOR_CLEAR, &a0, &b0, &a1, &b1);
                add_keep(Y, a0, b0, a1, b1);
            }
        }
        if (D->leanto > 0.0f && rng_float(r) < D->leanto) place_leanto(g, Y, r, D->poly);
        /* a dryer or a line */
        const float pd = D->dryer * (0.6f + 0.8f * aff);
        int dried = 0;
        if (pd > 0.0f && rng_float(r) < pd) dried = place_dryer(g, Y, r, rng_float(r) < 0.25f);
        if (!dried && rng_float(r) < D->line) {
            const int make = pick_w(r, D->lineW, HLN_COUNT);
            if (!place_line(g, Y, r, make) && make != HLN_POSTS) place_line(g, Y, r, HLN_POSTS);
        }
        if (D->tank > 0.0f && rng_float(r) < D->tank * (0.7f + 0.6f * poor)) place_small(g, Y, r, HTH_TANK, 1, WANT_CORNER);
        if (D->butt > 0.0f && rng_float(r) < D->butt) place_small(g, Y, r, HTH_BUTT, 1, WANT_HOUSE);
        if (D->gas > 0.0f && rng_float(r) < D->gas) {
            const int n = D->gasN > 1 && rng_float(r) < 0.6f ? 2 : 1;
            place_small(g, Y, r, D->gasKind, region == PLAN_REGION_EAS && g->style == HS_JAPAN ? 2 : n, WANT_HOUSE);
        }
    }
    const float more = (0.5f + poor + (up == HK_RUNDOWN ? 0.3f : 0.0f)) * (Y->rear ? 1.0f : 0.4f);   /* (a front yard: fewer) */
    if (D->drums > 0.0f && rng_float(r) < D->drums * more) {
        const int n = 1 + (int)(rng_float(r) * (poor > 0.5f ? 3.0f : 2.0f));
        place_small(g, Y, r, rng_float(r) < D->steelDrums ? HTH_DRUM_STEEL : HTH_DRUM_POLY, n > 3 ? 3 : n, WANT_WALL);
    }
    if (D->jerry > 0.0f && rng_float(r) < D->jerry * more) place_small(g, Y, r, HTH_JERRY, 2 + (int)(rng_float(r) * 4.0f), WANT_WALL);
    if (!Y->rear && D->tank > 0.0f && rng_float(r) < 0.3f * D->tank) place_small(g, Y, r, HTH_TANK, 1, WANT_CORNER);
}

void home_things(HGraph *g) {
    if (g->empty || g->nunit <= 0) return;
    const int mi = home_main(g);
    if (mi < 0) return;
    const HVol *m = &g->vol[mi];
    const ThingDef D = thing_def(g->style);
    Yard *Y = (Yard *)malloc(sizeof(Yard));
    if (!Y) return;
    for (int u = 0; u < g->nunit; ++u) {
        const HUnit *un = &g->unit[u];
        Rng r = rng_make(hash_combine(un->seed, 0x7B200001u));   /* stream(unit, "things") */
        /* the garden's shed (lay_site's, behind a long suburban garden): its make, its door to the house */
        int shed = 0;
        for (int i = 0; i < g->nsite; ++i) {
            HSite *s = &g->site[i];
            if (s->kind != HE_SHED || s->unit != u) continue;
            s->thing = (uint8_t)pick_w(&r, D.shedW, HSK_COUNT);
            if (D.shed < 0.1f) {   /* (where owners build stores, not sheds: the region's store on its place) */
                s->kind = HE_STORE;
                s->thing = D.store > 0.0f ? D.storeKind : HST_BLOCK;
            }
            s->turn = HSIDE_S;
            s->var = (uint8_t)(rng_float(&r) * 255.0f);
            shed = 1;
        }
        for (int pass = 0; pass < 2; ++pass) {
            if (pass == 1 && !(D.front && g->bset.drawn && m->z0 >= 2.5f && !home_style_def(g->style)->street)) continue;
            memset(Y, 0, sizeof(*Y));
            Y->g = g; Y->u = u; Y->rear = pass == 0;
            Y->houseZ = home_unit_rear(g, u);
            Y->x0 = un->x0; Y->x1 = un->x1;
            if (Y->rear) { Y->z0 = Y->houseZ; Y->z1 = un->depth; }
            else { Y->z0 = 0.0f; Y->z1 = m->z0; }
            if (Y->z1 - Y->z0 < 1.2f || Y->x1 - Y->x0 < 1.5f) continue;
            gather(Y);
            if (shed && Y->rear)
                for (int i = 0; i < g->nsite; ++i) {
                    const HSite *s = &g->site[i];
                    if ((s->kind != HE_SHED && s->kind != HE_STORE) || s->unit != u) continue;
                    float a0, b0, a1, b1;
                    front_box(s->turn, s->x0, s->z0, s->x1, s->z1, 1.0f, THING_DOOR_CLEAR, &a0, &b0, &a1, &b1);
                    add_keep(Y, a0, b0, a1, b1);
                }
            dress_yard(g, Y, &D, &r, shed);
        }
    }
    free(Y);
}

/* ---------------------------------------------------------------------------
 * The rules
 * ------------------------------------------------------------------------- */

#define REJECT(tag, ...) do { blog_printf(log, "  reject %s: ", tag); blog_printf(log, __VA_ARGS__); blog_printf(log, "\n"); ok = 0; } while (0)

static int yard_thing(int kind) { return kind == HE_STORE || kind == HE_LEANTO || kind == HE_LINE || kind == HE_DRYER || kind == HE_THING; }

int home_check_things(const HGraph *g, BLog *log) {
    int ok = 1;
    HLeaf L[2 * HG_MAX_GATE + HG_MAX_BGATE];
    const int nl = home_gate_leaves(g, L, 2 * HG_MAX_GATE + HG_MAX_BGATE);
    for (int i = 0; i < g->nsite; ++i) {
        const HSite *s = &g->site[i];
        if (!yard_thing(s->kind) && s->kind != HE_SHED) continue;
        /* nothing in a gate's swing (its own solids) */
        float R[HOME_THING_SOLIDS][4];
        const int nr = home_thing_solids(s, R, HOME_THING_SOLIDS);
        for (int k = 0; k < nl; ++k) {
            float x0, z0, x1, z1;
            home_leaf_sweep(&L[k], &x0, &z0, &x1, &z1);
            for (int q = 0; q < nr; ++q)
                if (R[q][2] > x0 + HEPS && R[q][0] < x1 - HEPS && R[q][3] > z0 + HEPS && R[q][1] < z1 - HEPS)
                    REJECT("thing", "%s %d stands in gate leaf %d's swing", home_thing_name(s->kind, s->thing), i, k);
        }
        if (!yard_thing(s->kind)) continue;
        /* clear of the boundaries */
        for (int b = 0; b < g->nbound; ++b) {
            if (g->bound[b].kind == HB_NONE) continue;
            float x0, z0, x1, z1;
            home_bound_rect(g, &g->bound[b], &x0, &z0, &x1, &z1);
            for (int q = 0; q < nr; ++q)
                if (R[q][2] > x0 + HEPS && R[q][0] < x1 - HEPS && R[q][3] > z0 + HEPS && R[q][1] < z1 - HEPS)
                    REJECT("thing", "%s %d stands in boundary %d", home_thing_name(s->kind, s->thing), i, b);
        }
        /* clear of each other where both stand on the ground (a line's span and a lean-to's roof pass over low things) */
        for (int j = i + 1; j < g->nsite; ++j) {
            const HSite *t = &g->site[j];
            if (!yard_thing(t->kind) && t->kind != HE_SHED) continue;
            float Q[HOME_THING_SOLIDS][4];
            const int nq = home_thing_solids(t, Q, HOME_THING_SOLIDS);
            for (int a = 0; a < nr; ++a)
                for (int b = 0; b < nq; ++b)
                    if (R[a][2] > Q[b][0] + HEPS && R[a][0] < Q[b][2] - HEPS && R[a][3] > Q[b][1] + HEPS && R[a][1] < Q[b][3] - HEPS)
                        REJECT("thing", "%s %d stands on %s %d", home_thing_name(s->kind, s->thing), i, home_thing_name(t->kind, t->thing), j);
        }
    }
    return ok;
}

/* ---------------------------------------------------------------------------
 * The dressing (the kit's: pmodel_yard.c; the stores' rooms are the shell's)
 * ------------------------------------------------------------------------- */

static float tf(uint32_t h, uint32_t k) { return hash_float(hash_combine(h, k)); }

/* the row frame's x of a frame with y ey and z ez (as hc_push_yz makes it: x = y x z in the mesh's frame) */
static void row_x(const DC *d, const double ey[3], const double ez[3], double x[3]) {
    const double ym[3] = { d->sx * ey[0], ey[1], ey[2] }, zm[3] = { d->sx * ez[0], ez[1], ez[2] };
    x[0] = d->sx * (ym[1] * zm[2] - ym[2] * zm[1]);
    x[1] = ym[2] * zm[0] - ym[0] * zm[2];
    x[2] = ym[0] * zm[1] - ym[1] * zm[0];
}
/* a frame on the line A-B (y ey, z ez), at whichever end its x runs from to the other; returns the line's length */
static double push_span(DC *d, const double A[3], const double B[3], const double ey[3], const double ez[3]) {
    double x[3];
    row_x(d, ey, ez, x);
    const double v[3] = { B[0] - A[0], B[1] - A[1], B[2] - A[2] };
    hc_push_yz(d, v[0] * x[0] + v[1] * x[1] + v[2] * x[2] >= 0.0 ? A : B, ey, ez);
    return sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
}
/* a face w wide, its middle at (cx, y, cz), facing (nx, nz): the frame at its end, so x runs 0..w across it */
static void push_face(DC *d, double cx, double y, double cz, double nx, double nz, double w) {
    const double up[3] = { 0.0, 1.0, 0.0 }, ez[3] = { nx, 0.0, nz };
    const double A[3] = { cx - 0.5 * w * nz, y, cz + 0.5 * w * nx }, B[3] = { cx + 0.5 * w * nz, y, cz - 0.5 * w * nx };
    push_span(d, A, B, up, ez);
}
static void place(DC *d, int id, uint8_t part) { d->pm->part = part; pm_place(d->pm, id); }

/* A box of the frame's (the yard beam: x 0..1, y 0..1, z centred) from (x0, y0) w along, h up, t thick about zc */
static void beam_box(DC *d, int id, float x0, float y0, float w, float h, float zc, float t, uint8_t part) {
    pm_push(d->pm);
    pm_translate(d->pm, x0, y0, zc);
    pm_scale(d->pm, w, h, t);
    place(d, id, part);
    pm_pop(d->pm);
}
static void wall_piece(DC *d, int id, float x0, float y0, float w, float h, float z, uint8_t part) {
    pm_push(d->pm);
    pm_translate(d->pm, x0, y0, z);
    pm_scale(d->pm, w, h, 1.0f);
    place(d, id, part);
    pm_pop(d->pm);
}

/* the frame of a thing's plan (HSite x0..z1, its front facing `turn`): its middle, out, across, its width across and depth */
typedef struct TPlan { double cx, cz, ox, oz, ax, az, W, D; } TPlan;
static TPlan tplan(const HSite *s) {
    TPlan P;
    const int t = s->turn;
    P.ox = t == HSIDE_W ? -1.0 : t == HSIDE_E ? 1.0 : 0.0;
    P.oz = t == HSIDE_S ? -1.0 : t == HSIDE_N ? 1.0 : 0.0;
    P.ax = -P.oz; P.az = P.ox;
    P.cx = 0.5 * (s->x0 + s->x1); P.cz = 0.5 * (s->z0 + s->z1);
    const int acrossZ = fabs(P.ox) > 0.5;
    P.W = acrossZ ? s->z1 - s->z0 : s->x1 - s->x0;
    P.D = acrossZ ? s->x1 - s->x0 : s->z1 - s->z0;
    return P;
}
/* the plan of a shed's walls: in from its site by its roof's reach past them (sides, gable ends), so the roof stays over the
 * site, which stands GAP off the fences and walls round it */
static TPlan tplan_in(const HSite *s, double sides, double ends) {
    TPlan P = tplan(s);
    P.W -= 2.0 * sides; P.D -= 2.0 * ends;
    return P;
}
/* a point of the plan: a across, f out from its middle */
static void tp_at(const TPlan *P, double a, double f, double *x, double *z) { *x = P->cx + P->ax * a + P->ox * f; *z = P->cz + P->az * a + P->oz * f; }

/* a shed's timber: Britain's golden and red-brown, the dark and the green; North America's cedar; one in four painted a muted
 * colour (house.glsl's HFENCE DP) */
static uint8_t shed_timber(const HGraph *g, uint32_t h, int *painted) {
    const int region = home_style_region(g->style);
    const float r = tf(h, 1u);
    *painted = tf(h, 2u) < (region == PLAN_REGION_NA ? 0.35f : 0.25f);
    if (*painted) return (uint8_t)(16u | ((uint32_t)(tf(h, 3u) * 8.0f) & 7u) << 5);
    if (region == PLAN_REGION_NA) return (uint8_t)(r < 0.6f ? 6 : r < 0.85f ? 4 : 2);
    return (uint8_t)(r < 0.45f ? 0 : r < 0.75f ? 1 : r < 0.9f ? 2 : 3);
}

/* Britain's timber apex shed (back_uk_7): on bearers, shiplap walls, its door in the gable end to the yard, a window in a
 * side, a felted roof with barge boards; North America's larger (and higher at its eaves) */
static void dress_apex(DC *d, const HSite *s, double dy) {
    const TPlan P = tplan_in(s, 0.11, 0.09);   /* (the barge boards 10 cm past the sides, the felt 8 cm past the ends) */
    const uint32_t h = hash_combine(d->g->unit[s->unit].seed, 0x7B2D0000u + (uint32_t)s->var);
    int painted;
    const uint8_t tim = shed_timber(d->g, h, &painted), frame = painted ? tim : 2;
    const uint8_t clad = painted ? tim : (uint8_t)(tim | 32u);   /* (its boards run across) */
    const int na = home_style_region(d->g->style) == PLAN_REGION_NA;
    const double W = P.W, D = P.D, y0 = dy + 0.07, He = na ? 1.95 : 1.75, rise = fmin(0.75, fmax(0.35, 0.3 * W));
    const double th = atan2(rise, 0.5 * W), ct = cos(th), st = sin(th), C = HY_CLAD;
    double x, z;
    /* the bearers */
    for (int k = 0; k < 2; ++k) {
        tp_at(&P, (k ? 1.0 : -1.0) * (0.5 * W - 0.12), 0.0, &x, &z);
        push_face(d, x, dy, z, P.ax, P.az, D - 0.06);
        beam_box(d, PMK_R_YARD_BEAM, 0.0f, 0.0f, (float)(D - 0.06), 0.07f, 0.0f, 0.07f, 2);
        hc_pop(d);
    }
    /* the walls: the front round its door, the back, the sides between them; the gables over the front and back */
    const double dw = W < 1.5 ? 0.62 : 0.75, dh = He - 0.1, dx0 = 0.5 * (W - dw);
    for (int e = 0; e < 2; ++e) {
        const double sg = e ? -1.0 : 1.0;
        tp_at(&P, 0.0, sg * (0.5 * D - C), &x, &z);
        push_face(d, x, y0, z, sg * P.ox, sg * P.oz, W);
        if (e == 0) {
            wall_piece(d, PMK_R_SHED_WALL, 0.0f, 0.0f, (float)dx0, (float)He, 0.0f, clad);
            wall_piece(d, PMK_R_SHED_WALL, (float)(dx0 + dw), 0.0f, (float)dx0, (float)He, 0.0f, clad);
            wall_piece(d, PMK_R_SHED_WALL, (float)dx0, (float)dh + 0.045f, (float)dw, (float)(He - dh) - 0.045f, 0.0f, clad);   /* (over the head) */
            /* the door, its frame */
            wall_piece(d, PMK_R_SHED_DOOR, (float)dx0 + 0.01f, 0.01f, (float)dw - 0.02f, (float)dh - 0.02f, (float)C, (uint8_t)(tim & ~32u));
            /* (the posts into the head, which stands 4 mm proud of them and fills the cladding's depth behind, its back 3 mm in; the posts 3 mm off the cladding's ends) */
            beam_box(d, PMK_R_YARD_BEAM, (float)dx0 - 0.048f, 0.0f, 0.045f, (float)dh + 0.04f, (float)C + 0.01f, 0.02f, frame);
            beam_box(d, PMK_R_YARD_BEAM, (float)(dx0 + dw) + 0.003f, 0.0f, 0.045f, (float)dh + 0.04f, (float)C + 0.01f, 0.02f, frame);
            beam_box(d, PMK_R_YARD_BEAM, (float)dx0 - 0.042f, (float)dh, (float)dw + 0.084f, 0.045f, 0.5f * ((float)C + 0.027f), (float)C + 0.021f, frame);
        } else {
            wall_piece(d, PMK_R_SHED_WALL, 0.0f, 0.0f, (float)W, (float)He, 0.0f, clad);
        }
        wall_piece(d, PMK_R_SHED_GABLE, 0.0f, (float)He, (float)W, (float)rise, 0.0f, clad);
        hc_pop(d);
        /* the sides */
        tp_at(&P, sg * (0.5 * W - C), 0.0, &x, &z);
        push_face(d, x, y0, z, sg * P.ax, sg * P.az, D - 2.0 * C);
        wall_piece(d, PMK_R_SHED_WALL, 0.0f, 0.0f, (float)(D - 2.0 * C), (float)He, 0.0f, clad);
        if ((s->var & 1) == e) {   /* the window, in one side, towards the front */
            pm_push(d->pm);
            pm_translate(d->pm, (float)(0.5 * (D - 2.0 * C)) - 0.5f * HY_WIN_W + (float)(e ? -0.25 : 0.25) * (float)fmax(0.0, D - 1.2), 0.95f, (float)C);
            place(d, PMK_R_SHED_WINDOW, frame);
            pm_pop(d->pm);
        }
        hc_pop(d);
    }
    /* the corner boards */
    for (int k = 0; k < 4; ++k) {
        const double a = (k & 1 ? 1.0 : -1.0) * (0.5 * W - 0.02), f = (k & 2 ? 1.0 : -1.0) * (0.5 * D - 0.02);
        tp_at(&P, a, f, &x, &z);
        push_face(d, x, y0, z, P.ox, P.oz, 0.07);
        beam_box(d, PMK_R_YARD_BEAM, 0.0f, -0.006f, 0.07f, (float)He, 0.0f, 0.07f, frame);   /* (their ends past the walls': under them, over them) */
        hc_pop(d);
    }
    /* the roof: two felted slopes off the ridge (front to back), over the gables 8 cm and the eaves 10 */
    const double ry = y0 + He + rise + 0.024 / ct, ov = 0.08, L = (0.5 * W + 0.1) / ct;
    for (int k = 0; k < 2; ++k) {
        const double sg = k ? -1.0 : 1.0;
        const double ez[3] = { sg * P.ax * ct, -st, sg * P.az * ct }, ey[3] = { sg * P.ax * st, ct, sg * P.az * st };
        double A[3], B[3];
        tp_at(&P, 0.0, 0.5 * D + ov, &A[0], &A[2]); A[1] = ry;
        tp_at(&P, 0.0, -0.5 * D - ov, &B[0], &B[2]); B[1] = ry;
        const double len = push_span(d, A, B, ey, ez);
        pm_scale(d->pm, (float)len, 1.0f, (float)L);
        place(d, PMK_R_SHED_FELT, 0);
        hc_pop(d);
        /* the barge boards down the gables' edges, front and back */
        for (int e = 0; e < 2; ++e) {
            const double f = (e ? -1.0 : 1.0) * (0.5 * D + ov - 0.016 - 0.004 * k);   /* (in from the felt's end; the two slopes' apart) */
            double P0[3], P1[3];
            tp_at(&P, 0.0, f, &P0[0], &P0[2]); P0[1] = ry - 0.02;
            tp_at(&P, sg * (0.5 * W + 0.1), f, &P1[0], &P1[2]); P1[1] = ry - 0.02 - (0.5 * W + 0.1) * tan(th);
            const double v[3] = { P1[0] - P0[0], P1[1] - P0[1], P1[2] - P0[2] }, vl = sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
            const double ezb[3] = { P.ox, 0.0, P.oz };
            /* (its y: up the gable's plane, square to the board) */
            const double eyb[3] = { -v[1] / vl * sg * P.ax, (sg * P.ax * v[0] + sg * P.az * v[2]) / vl, -v[1] / vl * sg * P.az };
            const double bl = push_span(d, P0, P1, eyb, ezb);
            beam_box(d, PMK_R_YARD_BEAM, 0.0f, -0.14f, (float)bl, 0.14f, 0.0f, 0.022f, frame);
            hc_pop(d);
        }
    }
}

/* North America's gambrel shed (back_na_3): on skids, painted siding, double doors to the yard up a ramp, its gambrel ends
 * over the eaves, four slopes of the house's covering */
static void dress_gambrel(DC *d, const HSite *s, double dy) {
    const TPlan P = tplan_in(s, 0.1, 0.09);   /* (the eaves 10 cm past the sides, the slopes 8 cm past the ends) */
    const uint32_t h = hash_combine(d->g->unit[s->unit].seed, 0x7B2D1000u + (uint32_t)s->var);
    static const uint8_t PC[5] = { 1, 5, 3, 0, 7 };   /* oxblood, grey, slate blue, dark green, cream (house.glsl DP) */
    const uint8_t paint = (uint8_t)(16u | (uint32_t)PC[(int)(tf(h, 1u) * 4.99f)] << 5);
    const double W = P.W, D = P.D, y0 = dy + 0.15, He = 1.85, Hr = 0.42 * W, T = 0.02;
    double x, z;
    /* the skids' skirt */
    push_face(d, P.cx, dy, P.cz, P.ox, P.oz, W - 0.1);
    beam_box(d, PMK_R_YARD_BEAM, 0.0f, 0.0f, (float)W - 0.1f, 0.15f, 0.0f, (float)D - 0.1f, 2);
    hc_pop(d);
    const double dw = fmin(1.5, W - 0.6), dh = 1.75, dx0 = 0.5 * (W - dw);
    for (int e = 0; e < 2; ++e) {
        const double sg = e ? -1.0 : 1.0;
        tp_at(&P, 0.0, sg * (0.5 * D - T), &x, &z);
        push_face(d, x, y0, z, sg * P.ox, sg * P.oz, W);
        if (e == 0) {
            wall_piece(d, PMK_R_SIDING, 0.0f, 0.0f, (float)dx0, (float)He, 0.0f, paint);
            wall_piece(d, PMK_R_SIDING, (float)(dx0 + dw), 0.0f, (float)dx0, (float)He, 0.0f, paint);
            wall_piece(d, PMK_R_SIDING, (float)dx0, (float)dh, (float)dw, (float)(He - dh), 0.0f, paint);
            wall_piece(d, PMK_R_DOUBLE_DOOR, (float)dx0, 0.0f, (float)dw, (float)dh, (float)T, paint);
        } else {
            wall_piece(d, PMK_R_SIDING, 0.0f, 0.0f, (float)W, (float)He, 0.0f, paint);
        }
        wall_piece(d, PMK_R_GAMBREL_END, 0.0f, (float)He, (float)W, (float)Hr, 0.0f, paint);
        hc_pop(d);
        tp_at(&P, sg * (0.5 * W - T), 0.0, &x, &z);
        push_face(d, x, y0, z, sg * P.ax, sg * P.az, D - 2.0 * T);
        wall_piece(d, PMK_R_SIDING, 0.0f, 0.0f, (float)(D - 2.0 * T), (float)He, 0.0f, paint);
        hc_pop(d);
    }
    /* the ramp up to the doors */
    tp_at(&P, 0.0, 0.5 * D, &x, &z);
    push_face(d, x, dy, z, P.ox, P.oz, dw);
    pm_scale(d->pm, (float)dw, 0.15f, 0.55f);
    place(d, PMK_R_RAMP, 2);
    hc_pop(d);
    /* the slopes: from the apex to the knees, from the knees out over the eaves (10 cm) */
    const double ov = 0.08, kx = 0.5 * W - HY_KNEE_X * W, ky = He + HY_KNEE_Y * Hr;
    for (int k = 0; k < 4; ++k) {
        const double sg = k & 1 ? -1.0 : 1.0;
        const int upper = k < 2;
        const double a0 = upper ? 0.0 : kx, ya = upper ? He + Hr : ky, a1 = upper ? kx : 0.5 * W, yb = upper ? ky : He;
        const double va = a1 - a0, vy = yb - ya, l = sqrt(va * va + vy * vy), ca = va / l, cy = vy / l;
        const double len = l + (upper ? 0.03 : 0.1);
        const double ez[3] = { sg * P.ax * ca, cy, sg * P.az * ca }, ey[3] = { -sg * P.ax * cy, ca, -sg * P.az * cy };
        double A[3], B[3];
        tp_at(&P, sg * a0, 0.5 * D + ov, &A[0], &A[2]);
        tp_at(&P, sg * a0, -0.5 * D - ov, &B[0], &B[2]);
        A[1] = B[1] = y0 + ya;
        for (int q = 0; q < 3; ++q) { A[q] += ey[q] * 0.03; B[q] += ey[q] * 0.03; }   /* (its underside on the end's edge) */
        const double sl = push_span(d, A, B, ey, ez);
        pm_scale(d->pm, (float)sl, 1.0f, (float)len);
        place(d, PMK_R_ROOF_SLOPE, 0);
        hc_pop(d);
    }
}

/* a steel shed (Japan's monooki, back_eas_4; North America's few): whole, painted (cream, moss, slate, grey, white) */
static void dress_steel(DC *d, const HSite *s, double dy) {
    const TPlan P = tplan(s);
    const uint32_t h = hash_combine(d->g->unit[s->unit].seed, 0x7B2D2000u + (uint32_t)s->var);
    static const uint8_t SC[5] = { HYARD_CREAM, HYARD_MOSS, HYARD_SLATE, HYARD_GREY, HYARD_WHITE };
    double x, z;
    tp_at(&P, 0.0, 0.5 * P.D - 0.04, &x, &z);
    push_face(d, x, dy, z, -P.ox, -P.oz, P.W);   /* (the module's front faces -z: its depth runs in) */
    pm_scale(d->pm, (float)P.W, 1.0f, (float)P.D - 0.05f);
    place(d, PMK_R_MONOOKI, SC[(int)(tf(h, 1u) * 4.99f)]);
    hc_pop(d);
}

/* a store's leaf in the shell's reveal (add_store): ledged, its hinges and padlock; painted (a muted colour) on three in five */
static void dress_store(DC *d, const HSite *s, double dy) {
    float cx, cz, ox, oz;
    const float dw = home_store_door(s, &cx, &cz, &ox, &oz);
    if (dw <= 0.5f) return;
    const uint32_t h = hash_combine(d->g->unit[s->unit].seed, 0x7B2D3000u + (uint32_t)s->var);
    const uint8_t part = tf(h, 1u) < 0.6f ? (uint8_t)(16u | ((uint32_t)(tf(h, 2u) * 8.0f) & 7u) << 5) : 2;
    push_face(d, cx - ox * STORE_REVEAL, dy, cz - oz * STORE_REVEAL, ox, oz, dw);
    wall_piece(d, PMK_R_SHED_DOOR, 0.01f, 0.0f, dw - 0.02f, STORE_DOOR_H - 0.01f, 0.003f, part);   /* (off the reveal's back) */
    hc_pop(d);
}

/* a lean-to's height at the house (its wall plate's top less 0.2): over the ground floor's window heads and their grilles
 * (a raised plinth's or tall rooms' too), 2.55 m at least */
static double leanto_back(const HGraph *g) { return fmax(2.55, g->plinth + home_win_head(g) + 0.28); }

/* a lean-to (back_sea_1): a wall plate on the house's back wall, posts along its front under a beam, rafters, sheets of tin
 * (on timber) or polycarbonate (on steel) falling to the front */
static void dress_leanto(DC *d, const HSite *s, double dy) {
    const int poly = s->thing == HLT_POLY;
    const int frame = poly ? PMK_R_YARD_STEEL : PMK_R_YARD_BEAM;
    const double L = s->x1 - s->x0, Yb = leanto_back(d->g), Yf = Yb - 0.35, zb = s->z0 + 0.005, zp = s->z1 - 0.06 - 0.5 * LEANTO_POST;
    const double th = atan2(Yb - Yf, zp - zb), ct = cos(th), st = sin(th);
    const double dirx[3] = { 1.0, 0.0, 0.0 };
    /* the wall plate, the front beam (under the rafters: their undersides 0.1 under the slope) */
    const double p[3] = { s->x0, dy + Yb - 0.2, zb + 0.039 };
    hc_push_along(d, p, dirx);
    beam_box(d, frame, 0.0f, 0.0f, (float)L, 0.1f, 0.0f, 0.078f, 2);   /* (78 mm: its face off a window grille's) */
    hc_pop(d);
    const double q[3] = { s->x0 + 0.02, dy + Yf - 0.24, zp };
    hc_push_along(d, q, dirx);
    beam_box(d, frame, 0.0f, 0.0f, (float)L - 0.04f, 0.14f, 0.0f, 0.07f, 2);
    hc_pop(d);
    /* the posts (home_thing_solids') */
    float R[HOME_THING_SOLIDS][4];
    const int nr = home_thing_solids(s, R, HOME_THING_SOLIDS);
    for (int k = 0; k < nr; ++k) {
        const double pp[3] = { R[k][0], dy, 0.5 * (R[k][1] + R[k][3]) };
        hc_push_along(d, pp, dirx);
        beam_box(d, frame, 0.0f, 0.0f, LEANTO_POST, (float)(Yf - 0.24), 0.0f, LEANTO_POST, 2);
        hc_pop(d);
    }
    /* the rafters every ~0.9 m (x down the slope, z across), the sheets over them */
    const double over = 0.18, run = (zp - zb + over) / ct;
    const int nraf = (int)ceil(L / 0.9);
    const double eyr[3] = { 0.0, ct, st }, ezr[3] = { 1.0, 0.0, 0.0 };   /* (y the slope's normal, square to its fall) */
    for (int k = 0; k <= nraf; ++k) {
        const double xk = s->x0 + 0.03 + (L - 0.06) * k / nraf;
        const double P0[3] = { xk, dy + Yb, zb }, P1[3] = { xk, dy + Yb - st * run, zb + ct * run };
        const double bl = push_span(d, P0, P1, eyr, ezr);
        beam_box(d, frame, 0.0f, -0.1f, (float)bl, 0.1f, 0.0f, 0.05f, 2);
        hc_pop(d);
    }
    const double ey[3] = { 0.0, ct, st }, ez[3] = { 0.0, -st, ct };
    const double A[3] = { s->x0 - 0.02, dy + Yb + 0.02, zb }, B[3] = { s->x1 + 0.02, dy + Yb + 0.02, zb };
    const double len = push_span(d, A, B, ey, ez);
    const double lap = HY_SHEET_W / 12.0;   /* (one corrugation: the laps nest, a sheet's waves over the last's) */
    const int ns = (int)ceil(len / (HY_SHEET_W - lap));
    for (int k = 0; k < ns; ++k) {
        const double a = k * (HY_SHEET_W - lap), w = fmin(HY_SHEET_W, len - a);
        if (w < 0.05) break;
        pm_push(d->pm);
        pm_translate(d->pm, (float)a, (float)(k & 1) * 0.005f, 0.0f);
        pm_scale(d->pm, (float)(w / HY_SHEET_W), 1.0f, (float)run);
        place(d, poly ? PMK_R_LEANTO_POLY : PMK_R_LEANTO_TIN, 0);
        pm_pop(d->pm);
    }
    hc_pop(d);
}

/* a washing line: T-posts and four lines (back_uk_9), two posts and one, or a hook on the house's back wall and a post */
static void dress_line(DC *d, const HSite *s, double dy) {
    float R[2][4];
    const int nr = home_thing_solids(s, R, 2);
    const int ax = s->x1 - s->x0 > s->z1 - s->z0;
    const double c = ax ? 0.5 * (s->z0 + s->z1) : 0.5 * (s->x0 + s->x1);
    double P[2][3];
    int np = 0;
    for (int k = 0; k < nr; ++k) { P[np][0] = 0.5 * (R[k][0] + R[k][2]); P[np][1] = dy; P[np][2] = 0.5 * (R[k][1] + R[k][3]); ++np; }
    if (s->thing == HLN_WALL) {   /* the hook on the wall at the near end (the house's back: z0) */
        if (np < 1) return;
        const double hk[3] = { ax ? s->x0 : c, dy + LINE_Y, ax ? c : s->z0 };
        hc_push_wall(d, hk, ax ? 1.0 : 0.0, ax ? 0.0 : 1.0);
        place(d, PMK_R_LINE_HOOK, 0);
        hc_pop(d);
        const double eye[3] = { hk[0] + (ax ? 0.065 : 0.0), hk[1] + 0.035, hk[2] + (ax ? 0.0 : 0.065) };
        const double top[3] = { P[0][0], dy + HY_POST_H - 0.06, P[0][2] };
        const double dir[3] = { top[0] - eye[0], top[1] - eye[1], top[2] - eye[2] }, flat[3] = { dir[0], 0.0, dir[2] };
        hc_push_along(d, P[0], flat);
        place(d, PMK_R_LINE_POST, 0);
        hc_pop(d);
        hc_push_along(d, eye, dir);
        pm_scale(d->pm, (float)sqrt(dir[0] * dir[0] + dir[1] * dir[1] + dir[2] * dir[2]), 1.0f, 1.0f);
        place(d, PMK_R_LINE, 0);
        hc_pop(d);
        return;
    }
    if (np < 2) return;
    const double dir[3] = { P[1][0] - P[0][0], 0.0, P[1][2] - P[0][2] };
    const double L = sqrt(dir[0] * dir[0] + dir[2] * dir[2]);
    const int tp = s->thing == HLN_TPOST;
    for (int k = 0; k < 2; ++k) {
        hc_push_along(d, P[k], dir);
        place(d, tp ? PMK_R_TPOST : PMK_R_LINE_POST, 0);
        hc_pop(d);
    }
    const double a[3] = { P[0][0], dy + (tp ? HY_TPOST_H - 0.06 : HY_POST_H - 0.06), P[0][2] };
    hc_push_along(d, a, dir);
    pm_scale(d->pm, (float)L, 1.0f, 1.0f);
    place(d, tp ? PMK_R_LINE4 : PMK_R_LINE, 0);
    hc_pop(d);
}

static void dress_dryer(DC *d, const HSite *s, double dy) {
    const double r = 0.5 * (s->x1 - s->x0), a = (double)s->var * (6.2831853 / 255.0);
    const double p[3] = { 0.5 * (s->x0 + s->x1), dy, 0.5 * (s->z0 + s->z1) }, dir[3] = { cos(a), 0.0, sin(a) };
    hc_push_along(d, p, dir);
    if (s->thing == HDY_OPEN) pm_scale(d->pm, (float)(r / HY_DRYER_R), 1.0f, (float)(r / HY_DRYER_R));
    place(d, s->thing == HDY_OPEN ? PMK_R_DRYER_OPEN : PMK_R_DRYER_FOLDED, 0);
    hc_pop(d);
}

/* a gas bottle's paint by region: Britain's propane red and patio green, Southern Europe's butane orange, India's red, Japan's
 * grey, China's and Korea's grey and blue, the rest red, blue, grey, green, orange */
static uint8_t gas_paint(int region, uint32_t h) {
    const float r = tf(h, 7u);
    switch (region) {
    case PLAN_REGION_UK:  return r < 0.65f ? HYARD_RED : r < 0.9f ? HYARD_GREEN : HYARD_PALE;
    case PLAN_REGION_SEU: return r < 0.7f ? HYARD_ORANGE : HYARD_PALE;
    case PLAN_REGION_SAS: return r < 0.85f ? HYARD_INDIA : HYARD_BLUE;
    case PLAN_REGION_EAS: return r < 0.6f ? HYARD_GREY : r < 0.85f ? HYARD_BLUE : HYARD_WHITE;
    case PLAN_REGION_NA:  return HYARD_WHITE;
    default:              return r < 0.3f ? HYARD_RED : r < 0.5f ? HYARD_BLUE : r < 0.7f ? HYARD_GREY : r < 0.85f ? HYARD_GREEN : HYARD_ORANGE;
    }
}

/* small things against a wall, `n` in a row (jerrycans two deep), each a little turned, the row's back to the wall */
static void dress_thing(DC *d, const HSite *s, double dy) {
    const HGraph *g = d->g;
    const TPlan P = tplan(s);
    const uint32_t h = hash_combine(g->unit[s->unit].seed, 0x7B2D4000u + (uint32_t)s->var + (uint32_t)(int)(s->x0 * 7.0f));
    const int region = home_style_region(g->style), up = home_upkeep(g, s->unit), n = s->n < 1 ? 1 : s->n;
    double x, z;
    if (s->thing == HTH_TANK) {
        const double p[3] = { P.cx, dy, P.cz };
        hc_push_wall(d, p, P.ox, P.oz);
        d->pm->part = 0;
        hr_tank(d->pm, region == PLAN_REGION_SAS && tf(h, 1u) < 0.3f ? 1 : 0, 0.7f + 0.25f * tf(h, 2u), 0.0f);
        hc_pop(d);
        return;
    }
    int cols = n, rows = 1, id;
    double w, dep;
    switch (s->thing) {
    case HTH_GAS_TALL:   w = 0.40; dep = 0.40; id = PMK_R_GAS_TALL; break;
    case HTH_GAS_SQUAT:  w = 0.34; dep = 0.34; id = PMK_R_GAS_SQUAT; break;
    case HTH_DRUM_POLY:  w = 0.60; dep = 0.60; id = PMK_R_DRUM_POLY; break;
    case HTH_DRUM_STEEL: w = 0.60; dep = 0.60; id = PMK_R_DRUM_STEEL; break;
    case HTH_JERRY:      w = 0.20; dep = 0.38; id = PMK_R_JERRY; cols = (n + 1) / 2; rows = n > 1 ? 2 : 1; break;
    case HTH_BUTT:       w = 0.62; dep = 0.62; id = PMK_R_BUTT; break;
    default: return;
    }
    const double gap = cols > 1 ? (P.W - cols * w) / (cols - 1) : 0.0;
    const int gas = s->thing == HTH_GAS_TALL || s->thing == HTH_GAS_SQUAT;
    /* (its back against the house's back wall: a pigtail to it) */
    const double backZ = P.oz > 0.5 ? s->z0 : P.oz < -0.5 ? s->z1 : -1e9;
    const int byHouse = fabs(home_unit_rear(g, s->unit) - backZ) < 0.05;
    int placed = 0;
    for (int r = 0; r < rows; ++r)
        for (int c = 0; c < cols && placed < n; ++c, ++placed) {
            const uint32_t hk = hash_combine(h, (uint32_t)placed);
            const double a = -0.5 * P.W + 0.5 * w + c * (w + gap) + (tf(hk, 1u) - 0.5) * 0.016;   /* (nudged within its slot's margin) */
            const double f = rows > 1 ? (r ? -0.5 * P.D + 0.5 * dep : 0.5 * P.D - 0.5 * dep) : (tf(hk, 2u) - 0.5) * 0.016;
            tp_at(&P, a, f, &x, &z);
            const double p[3] = { x, dy, z };
            hc_push_wall(d, p, P.ox, P.oz);
            pm_rotate_y(d->pm, (float)((tf(hk, 3u) - 0.5) * (gas ? 0.3 : s->thing == HTH_JERRY ? 0.12 : 1.2)));
            if (s->thing == HTH_JERRY) pm_rotate_y(d->pm, 1.5707963f);   /* (edge on: its 17 cm across the slot, its 33 deep) */
            uint8_t part = 0;
            switch (s->thing) {
            case HTH_GAS_TALL: case HTH_GAS_SQUAT: part = gas_paint(region, h); break;
            case HTH_DRUM_POLY: { const float q = tf(hk, 4u); part = q < 0.7f ? HYP_BLUE : q < 0.85f ? HYP_WHITE : HYP_BLACK; break; }
            case HTH_DRUM_STEEL: {
                const float q = tf(hk, 4u);
                part = q < 0.35f ? HYARD_DRUMBLUE : q < 0.6f ? HYARD_DRUMRED : q < 0.8f ? HYARD_BLACK : HYARD_DKGREEN;
                if (up == HK_RUNDOWN || tf(hk, 5u) < 0.25f + 0.4f * (1.0f - g->affluence)) part |= 16u;   /* (rusted through) */
                break;
            }
            case HTH_JERRY: { const float q = tf(hk, 4u); part = q < 0.6f ? HYP_YELLOW : q < 0.75f ? HYP_GREEN : q < 0.88f ? HYP_BLUE : q < 0.95f ? HYP_WHITE : HYP_RED; break; }
            case HTH_BUTT: part = tf(hk, 4u) < 0.6f ? HYP_GREEN : HYP_BLACK; break;
            default: break;
            }
            place(d, id, part);
            if (gas && byHouse) {   /* the pigtail from the valve back to the wall */
                const double vh = s->thing == HTH_GAS_TALL ? HY_GAS_TALL_H - 0.08 : HY_GAS_SQUAT_H - 0.06;
                pm_rotate_y(d->pm, -(float)((tf(hk, 3u) - 0.5) * 0.3));
                pm_push(d->pm);
                pm_translate(d->pm, 0.0f, (float)vh, 0.0f);
                pm_scale(d->pm, 1.0f, 1.0f, (float)(0.5 * P.D + f));
                place(d, PMK_R_GAS_PIPE, 0);
                pm_pop(d->pm);
            }
            hc_pop(d);
        }
    /* Japan's pair strapped to the wall */
    if (s->thing == HTH_GAS_TALL && g->style == HS_JAPAN && n >= 2) {
        tp_at(&P, 0.0, 0.5 * w - 0.5 * P.D + 0.5 * w, &x, &z);
        push_face(d, x, dy + 0.9, z, P.ox, P.oz, P.W);
        pm_translate(d->pm, 0.01f, 0.0f, 0.0f);
        pm_scale(d->pm, (float)P.W - 0.02f, 1.0f, (float)w + 0.02f);
        place(d, PMK_R_GAS_STRAP, 0);
        hc_pop(d);
    }
}

void hs_things(DC *d) {
    const HGraph *g = d->g;
    int c0[HG_MAX_UNITS];
    memcpy(c0, d->count, sizeof(c0));
    for (int i = 0; i < g->nsite; ++i) {
        const HSite *s = &g->site[i];
        if (s->unit < 0 || s->unit >= g->nunit) continue;
        if (s->kind != HE_SHED && !yard_thing(s->kind)) continue;
        const double dy = d->C->dy ? d->C->dy[s->unit] : 0.0;
        hc_begin(d, s->unit);
        double top = 2.3;
        switch (s->kind) {
        case HE_SHED:
            if (s->thing == HSK_GAMBREL) { dress_gambrel(d, s, dy); top = 3.2; }
            else if (s->thing == HSK_STEEL) { dress_steel(d, s, dy); top = 2.0; }
            else { dress_apex(d, s, dy); top = 2.8; }
            break;
        case HE_STORE:  dress_store(d, s, dy); top = 2.6; break;
        case HE_LEANTO: dress_leanto(d, s, dy); top = leanto_back(d->g) + 0.15; break;
        case HE_LINE:   dress_line(d, s, dy); break;
        case HE_DRYER:  dress_dryer(d, s, dy); break;
        case HE_THING:  dress_thing(d, s, dy); top = s->thing == HTH_TANK ? 1.4 : 1.3; break;
        default: break;
        }
        hc_done(d);
        /* the retrofit layer keeps off it (a line's run: its posts; a dryer's whole sweep) */
        if (s->kind == HE_LINE) {
            float R[4][4];
            const int nr = home_thing_solids(s, R, 4);
            for (int k = 0; k < nr; ++k) {
                const double lo[3] = { R[k][0] - 0.1, dy, R[k][1] - 0.1 }, hi[3] = { R[k][2] + 0.1, dy + 2.2, R[k][3] + 0.1 };
                hc_occupy(d, lo, hi);
            }
        } else {
            const double lo[3] = { s->x0 - 0.05, dy, s->z0 - 0.05 }, hi[3] = { s->x1 + 0.05, dy + top, s->z1 + 0.05 };
            hc_occupy(d, lo, hi);
        }
    }
    /* counted apart from the house's budget (HDressStats.things) */
    for (int u = 0; u < HG_MAX_UNITS; ++u) { d->D->st.things += d->count[u] - c0[u]; d->count[u] = c0[u]; }
}

/* ---------------------------------------------------------------------------
 * HM7b3: a lock-up row's dressing (its shell: home_shell.c shell_lockup)
 * ------------------------------------------------------------------------- */

/* A padlock at the foot of most up-and-over doors (a shutter locks in its own bottom rail); a bulkhead on the pier by the
 * middle doors' heads of some rows, more where the street is better off (on with the houses' lights: row_lamps). */
void hs_lockups(DC *d) {
    const HGraph *g = d->g;
    const HLockup *k = &g->lk;
    if (!g->nvol) return;
    const double zf = g->vol[0].z0;
    for (int u = 0; u < g->nunit; ++u) {
        const HUnit *un = &g->unit[u];
        const double dy = d->C->dy ? d->C->dy[u] : 0.0;
        if (k->door == HLK_SHUTTER || tf(un->seed, 0x10CCu) >= 0.75f) continue;
        const double p[3] = { 0.5 * (un->x0 + un->x1), dy, zf + 0.12 };
        hc_begin(d, u);
        hc_push_wall(d, p, 0.0, -1.0);
        place(d, PMK_R_LOCKUP_LOCK, 0);
        hc_pop(d);
        hc_done(d);
    }
    const float lit = (g->region == PLAN_REGION_UK ? 0.3f : 0.2f) + 0.3f * g->affluence;
    if (g->nunit >= 2 && tf(g->seed, 0x10CDu) < lit) {
        const int u = g->nunit / 2;
        const double dy = d->C->dy ? d->C->dy[u] : 0.0;
        const int step = d->C->dy && d->C->dy[u - 1] != d->C->dy[u];   /* (the row steps at this pier: on its own run's half) */
        const double p[3] = { g->unit[u].x0 + (step ? 0.12 : 0.0), dy + fmin(2.1, k->top - 0.3) - 0.1, zf };
        hc_begin(d, u);
        hc_push_wall(d, p, 0.0, -1.0);
        place(d, PMK_R_BULKHEAD, 0);
        hc_pop(d);
        hc_done(d);
    }
}
