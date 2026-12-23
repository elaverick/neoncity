#pragma once
#include "building.h"
#include <math.h>

/* Houses (docs/procedural-building-generation.md section 13; the residential roadmap HM2,
 * ~/.claude/plans/residential-buildings.md; the target in docs/residential-target.md).
 *
 * A house graph is one row of the plots src/city/plots.c cuts along a suburb
 * street (HomePlot): a detached house on its plot, a semi-detached pair on two,
 * or a terrace of 3-12 units. It holds section 13.2's volumes (each a rectangle with
 * storeys and a roof), its site elements (gardens, boundaries with gates, paths,
 * drives, sheds, cars, trees) and its relationships:
 *   shares_party_wall_with   HParty, between two units of a pair or a row;
 *   attached_to              HVol.parent, a wing, extension, bay, outrigger or porch to its main;
 *   supported_by             every volume stands on the ground (HVol.y0 = 0);
 *   opens_on                 HDoor.path, the path from a front door to its gate.
 *
 * Everything is in the row's frame: x along the street (the plots' u, less
 * the row's first u0), z in from the boundary on the street (the plots' v),
 * y up from the garden at the front wall. The street is at z = 0, so a front
 * wall faces -z. Section 13.10's driver builds a proposal at three levels (full,
 * without optional parts, plain), repairs what it can, validates every rule
 * of section 13.5 against the volumes' own outlines (not the house's bounding box,
 * section 13.8) and logs every reject and repair with a tag. home_build always ends
 * in a valid house; a plot too small for even the plainest is left a garden
 * (HGraph.empty) and logged. */

#define HG_MAX_UNITS 12
#define HG_MAX_VOL   72
#define HG_MAX_DOOR  HG_MAX_UNITS
#define HG_MAX_PARTY (HG_MAX_UNITS - 1)
#define HG_MAX_CHIM  32
#define HG_MAX_BOUND 160
#define HG_MAX_BGATE (2 * HG_MAX_UNITS)
#define HG_MAX_GATE  (2 * HG_MAX_UNITS)
#define HG_MAX_SITE  128
#define HG_ROW_WIDE  0xFF   /* HVol.unit of a pair's or a row's main: every unit's */

/* The house styles: each region's palette (docs/residential-target.md, "Regions"). */
enum { HS_CRAFTSMAN = 0, HS_SPANISH, HS_MIDCENTURY, HS_BUILDERCOLONIAL, HS_ROWHOUSE, HS_TRIPLEDECKER,   /* na */
       HS_VICTORIAN, HS_GEORGIAN, HS_INTERWAR, HS_POSTWAR, HS_MODERN,                    /* uk */
       HS_SEU_VILLA, HS_TOWNHOUSE,                                                       /* seu */
       HS_JAPAN, HS_CHINA, HS_KOREA,                                                     /* eas */
       HS_SHOPHOUSE, HS_LINKHOUSE,                                                       /* sea */
       HS_RCC, HS_BUNGALOW,                                                              /* sas */
       HS_MENA_VILLA, HS_COURTYARD,                                                      /* mena */
       HS_BLOCK, HS_WALLED,                                                              /* ssa */
       HS_SELFBUILT, HS_COLONIAL,                                                        /* lat */
       HS_TENEMENT,      /* uk (HM5d2: Glasgow's tenements, appended so no other style's index moves) */
       HS_COUNT };

/* Volume roles (section 13.2): a detached house's main, a semi pair's or a terrace row's
 * shared main (one roof over all its units), and what is attached to them. */
enum { HV_MAIN = 0, HV_PAIR, HV_ROW, HV_WING, HV_EXTENSION, HV_BAY, HV_OUTRIGGER, HV_PORCH, HV_ROLE_COUNT };
enum { HR_GABLE = 0, HR_HIP, HR_LEAN, HR_FLAT, HR_COUNT };
/* A volume's sides: -x, +x, -z (the street's), +z (the back). */
enum { HSIDE_W = 0, HSIDE_E, HSIDE_S, HSIDE_N };
/* Porches (HVol.kind of an HV_PORCH): open and gabled on posts, a lean-to, enclosed and glazed,
 * recessed into the front wall (a tiled step), a canopy on brackets, a veranda (most of the front); and the
 * ground floors HM5e1 added, carved out of the main as a recessed porch is, the door at their back: a five-foot
 * way (HP_ARCADE: the upper storeys over a colonnade on the street, the ground wall set back behind piers; the
 * shophouse) and pilotis (HP_PILOTIS: the ground storey open on columns, parking under it, the door and the stair
 * in a core at the back; a Korean villa). home_porch_recessed: the kinds carved out of the main. */
enum { HP_OPEN = 0, HP_LEAN, HP_ENCLOSED, HP_RECESSED, HP_CANOPY, HP_VERANDA, HP_ARCADE, HP_PILOTIS, HP_COUNT };
static inline int home_porch_recessed(int kind) { return kind == HP_RECESSED || kind == HP_ARCADE || kind == HP_PILOTIS; }
/* A pilotis' columns (m square) and the most a span runs between two along the front before a middle one stands */
#define PILOTIS_COL  0.35f
#define PILOTIS_SPAN 6.0f
/* An arcade's piers at its unit's sides (m: each side's half of a pier shared at a party wall) */
#define ARCADE_PIER  0.22f
/* HM5b2a: a party line's pier cut back to a core inside the kit's round column, the walk carried on through it: the core's
 * half side, and its middle back from the front (the column's plinth flush with the front) */
#define ARCADE_CORE  0.1f
#define ARCADE_COL_Z 0.25f
/* HVol.kind of an HV_BAY and an HV_WING. */
enum { HBAY_SQUARE = 0, HBAY_CANTED };
/* A canted bay's front light (m): drawn from CANT_FACE0-1, never under CANT_FACE_MIN (narrower, it is built square) */
#define CANT_FACE0    1.1f
#define CANT_FACE1    1.5f
#define CANT_FACE_MIN 1.0f
/* (HM5n2a: a carport, open on posts under a flat roof, the mid-century's; HM5n2b2: the Spanish house's bell tower and round
 * tower, the original house's, standing in a front corner of the main and up past its roof: home_tower) */
enum { HWING_ROOM = 0, HWING_GARAGE, HWING_CARPORT, HWING_TOWER, HWING_DRUM,
       HWING_STAIR,     /* HM8a: a block's external stair tower (S1's over a core, B9's at a deck's end) */
       HWING_SHAFT,     /* HM9a1: a brutalist point block's service shaft up an end wall (S6) */
       HWING_PODIUM,    /* HM9a1: a brutalist block's plinth, the podium under its slab (section 13.6) */
       HWING_SERVICE,   /* HM9b1: Trellick's detached service tower past a slab's end (its bridges and crown the shell's) */
       HWING_TDTOWER,   /* HM10b2b: the triple-decker's tower (its design 6, its sheet's panel 6) in the bay's place: the common
                           stair, the door at its foot, a storey over the roof (home_shell_td.c) */
       HWING_JUT,       /* HM10b3a: the colonial's design 3's ground floor built out across the main's front under a lean-to (its
                           sheet's panel 3): the door in its front, the portico before it (COL3_JUT) */
       HWING_CRFRONT,   /* HM10b4a1: the craftsman's design 2's block under its box (its sheet's panel 2): the front CR2_BACK of
                           it, a storey, flat, its top inside the box (home_cr_add) */
       HWING_CRBLOCK }; /* ...and behind the box: two storeys, low, gabled against the box and hipped at the back */
/* Boundaries: kinds, and where they run. A railing (HM5e3) is iron or steel bars on a kerb or a dwarf wall: Georgian and
 * brownstone area railings, the Victorian front's. */
enum { HB_NONE = 0, HB_WALL, HB_HEDGE, HB_FENCE, HB_RAILING, HB_COUNT };
enum { HBR_FRONT = 0, HBR_SIDE, HBR_PARTY, HBR_REAR };
/* What stands on a boundary's solid part (HM5e3, HBound.top): plain iron bars, spear-topped iron railings, painted steel
 * bars (the link house's), a galvanised mesh (Japan's), a band of breeze blocks under the coping, pierced blocks of rings
 * (the bungalow's balustrade wall); nothing. */
enum { HBT_NONE = 0, HBT_IRON, HBT_SPEAR, HBT_STEEL, HBT_MESH, HBT_BREEZE, HBT_RINGS,
       HBT_SLOTS,   /* HM5n3a: a band of the wall's own render pierced by square slots under its coping (the Spanish's) */
       HBT_COUNT };
/* Gates (HM5e3, HGate.kind): none (an open gap), an iron leaf with spear tops, steel bars (a security gate's), painted
 * sheet steel, pierced steel (the Middle East's), a mesh leaf, painted steel bars (the link house's), plank leaves under
 * China's gatehouse. HGate.leaves: 1 a single leaf, 2 a pair, 3 one leaf sliding behind the wall. */
enum { HGK_OPEN = 0, HGK_IRON, HGK_BARS, HGK_SHEET, HGK_PIERCED, HGK_MESH, HGK_STEEL, HGK_PLANK, HGK_COUNT };
enum { HGL_SINGLE = 1, HGL_DOUBLE, HGL_SLIDING };
/* A row's boundaries are built as one (HM5e3; HGraph.bset, from the style's sheet): their finish and colour (HW_*), the
 * coping (a slab, bricks on edge, China's tile cap), piers along them every `pier` metres (0: at their ends and gates
 * only), `pierW` square; razor wire along the walls' tops; lanterns on the gate piers; iron rails up a stoop's steps. */
enum { HBC_SLAB = 0, HBC_BRICK, HBC_TILE };
typedef struct HBoundSet {
    uint8_t drawn;               /* built at all: the styles with a concept sheet (the rest's are planned, never drawn) */
    uint8_t fin, col, coping;
    uint8_t razor, lamps, stoopRail;
    uint8_t pierStep, pierTile;  /* HM5n3a: piers stepped up over the wall (the Spanish's), an azulejo panel on their street face */
    uint8_t farStreet, pathPiers;   /* HM5n3a: far off, the street line's walls alone; piers beside the path's gap alone (North America's) */
    float   pier, pierW;
} HBoundSet;
#define BOUND_T     0.22f   /* a wall's thickness (a railing's kerb's 0.3) */
#define BOUND_KERB  0.30f
#define BOUND_COPE  0.04f   /* a coping's overhang each side */
#define GATEWAY_JAMB 0.5f   /* HM5n3a: an arched gateway's jambs each side of its opening (the high wall cut back to them) */
#define BED_WALL    0.15f   /* HM5n3a: a raised bed's own walls (its back, its ends at a gap) */
/* Chimney stacks: on a ridge, at a gable end (on or outside its wall), on a party wall (section 13.4); HM5n2a: a mass, standing
 * on the ground against an outer wall and up past its roof (the mid-century's at its front, the craftsman's on a side wall) */
enum { HC_RIDGE = 0, HC_GABLE, HC_PARTY, HC_MASS };
/* Site elements (section 13.2): gardens, paths, drives, sheds, parked cars and the places a tree may
 * stand (whether one does is HM7's call). */
enum { HE_FRONT = 0, HE_REAR, HE_PATH, HE_DRIVE, HE_SHED, HE_CAR, HE_TREE, HE_KIOSK,
       HE_BED,   /* HM5n3a: a raised bed behind a front wall, soil to its top (walled on its free sides; planting HM7's) */
       HE_BORDER,   /* HM7a: a bed at the yard's level, soil or mulch inside a concrete edging (its plants come with the greenery) */
       HE_DRAIN,    /* HM7a: a channel drain across a drive's mouth, its grate flush with the drive */
       HE_PASSAGE,  /* HM7a: the band beside the house from the front yard to the back, its paving (the house stands over the rest) */
       /* HM7b2 (home_things.c): what stands in the yards. HE_SHED's make is HSite.thing (HSK_*) */
       HE_STORE,    /* a masonry store or outhouse, built by the shell (HST_*), its door in the face `turn` */
       HE_LEANTO,   /* a sheet roof over a strip along the house's back wall (z0), on posts along its front (z1) (HLT_*) */
       HE_LINE,     /* a washing line along the rectangle's long way, between two fixings (HLN_*) */
       HE_DRYER,    /* a rotary dryer: the square its arms open over, its pole in the middle (HDY_*) */
       HE_THING,    /* something set down against a wall (HTH_*), `n` of them, its back to the wall `turn` faces away from */
       HE_BINS,     /* HM8b3: a block's bin store (BST_*), `n` bins, its front (open, doors or gates) facing `turn` */
       HE_COUNT };   /* HE_KIOSK: a walled
                                                    compound's gate kiosk (HM5e3), its front in the front wall's line */
/* HM7b2: the makes (HSite.thing). A shed: timber apex (feather-edge boards, felt), North America's gambrel, a steel shed (Japan's
 * monooki). A store: brick (Britain's outhouses), bare block, rendered block, grey brick (China's, Korea's). A lean-to: corrugated
 * tin, frosted polycarbonate. A line: two T-posts and their lines, two posts and one line, a fixing on the house's back wall and a
 * post. A dryer: folded, open. A thing: a tall gas bottle (47 kg), a squat one (13-15 kg), plastic drums, steel drums, jerrycans,
 * a water butt, a tank on a steel stand. */
enum { HSK_APEX = 0, HSK_GAMBREL, HSK_STEEL, HSK_COUNT };
enum { HST_BRICK = 0, HST_BLOCK, HST_RENDER, HST_GREY, HST_COUNT };
enum { HLT_TIN = 0, HLT_POLY, HLT_COUNT };
enum { HLN_TPOST = 0, HLN_POSTS, HLN_WALL, HLN_COUNT };
enum { HDY_FOLDED = 0, HDY_OPEN, HDY_COUNT };
enum { HTH_GAS_TALL = 0, HTH_GAS_SQUAT, HTH_DRUM_POLY, HTH_DRUM_STEEL, HTH_JERRY, HTH_BUTT, HTH_TANK, HTH_COUNT };
/* HM8b3: a block's bin store, by its kit: Britain's brick store with louvred steel doors (1100 l bins inside), Central Europe's
 * concrete pen (galvanised domed bins), Southern Europe's rendered screen (street containers), a rendered pen (the Middle East's
 * skip, South Asia's dustbins), a bare block pen (Africa's drums and skip), East Asia's steel shelter (sorting bins), South-East
 * Asia's bin centre (a room, a shutter), Latin America's raised cage (the lixeira), North America's corral (a dumpster, gates) */
enum { BST_BRICK = 0, BST_PEN, BST_SCREEN, BST_PEN_RENDER, BST_PEN_BLOCK, BST_SHELTER, BST_ROOM, BST_CAGE, BST_CORRAL, BST_COUNT };
/* their usual sizes (m) */
#define THING_DOOR_CLEAR 0.9f   /* kept clear in front of a shed's or a store's door */
#define LEANTO_POST      0.08f  /* a lean-to's posts (square half sides 0.04 m), in from its front edge */
#define DRYER_POLE       0.05f  /* a rotary dryer's pole's half side */
#define LINE_POST        0.06f  /* a line post's half side */
#define LINE_Y           1.85f  /* a washing line's height at its fixings */
#define STORE_DOOR_W     0.75f  /* a store's door (home_shell.c add_store; its leaf the dressing's) */
#define STORE_DOOR_H     1.80f
#define STORE_REVEAL     0.06f

typedef struct HVol {
    uint8_t role, roof, storeys, unit;   /* HV_*, HR_*, storeys, its unit (HG_ROW_WIDE for a pair's or row's main) */
    int8_t  parent;                      /* attached_to: its main, or -1 */
    uint8_t ridgeX;                      /* gable, hip: the ridge runs along x (the span is the z extent) */
    uint8_t high;                        /* lean: the side that rises (HSIDE_*), against its parent's wall */
    uint8_t kind;                        /* HP_* of a porch, HBAY_* of a bay, HWING_* of a wing */
    uint8_t parapet;                     /* 1 a parapet along the front hides the roof (georgian), 2 all round (flat) */
    uint8_t arch;                        /* a recessed porch's: its head an arch (and its door's) */
    uint8_t gtop;                        /* HM5n2b2: a front-gabled main's street gable carried up as a bell gable (HBG_*) */
    float   x0, z0, x1, z1;
    float   y0, eaves, top;              /* the ground, the wall plate, the ridge (a flat roof's parapet); a garage's, in the
                                            city, the lowest ground at its door, under its unit's (src/city/homes.c) */
    float   pitch, overhang;             /* degrees; the eaves' overhang (m) */
    uint8_t low;                         /* HM10b2a: a flat main's parapet a low upstand under a rail (HVOL_LOW over its deck:
                                            the triple-decker's drum design, its sheet's panel 3), not a parapet wall */
    uint8_t hipEnd;                      /* HM10b3a: a gabled roof hipped at one end of its ridge (HSIDE_* + 1; 0 none: the
                                            colonial's design 3's main, its rear wing) */
    uint8_t butt;                        /* HM10b2b: a porch stack's outer buttress's reach past the side wall (cm: the
                                            triple-decker's design 4, TD4_OUT_MAX at most) */
} HVol;
#define HVOL_LOW 0.3f
static inline int home_carport(const HVol *v) { return v->role == HV_WING && v->kind == HWING_CARPORT; }
/* HM5n2b2: a tower wing (the Spanish house's bell tower or round tower: panels 2, 5), allowed up past its main's roof */
static inline int home_tower(const HVol *v) { return v->role == HV_WING && (v->kind == HWING_TOWER || v->kind == HWING_DRUM || v->kind == HWING_TDTOWER); }
/* HM5n2b2: the bell gable's outline (its sheet's panel 1): none, curved shoulders under a round-topped tier, or steps under a
 * flat-topped one */
enum { HBG_NONE = 0, HBG_CURVED, HBG_STEPPED };
static inline int home_car_wing(const HVol *v) { return v->role == HV_WING && (v->kind == HWING_GARAGE || v->kind == HWING_CARPORT); }
/* HM10b4a1: the craftsman's design 2's block, either part (HWING_CRFRONT, HWING_CRBLOCK) */
static inline int home_cr2_part(const HVol *v) { return v->role == HV_WING && (v->kind == HWING_CRFRONT || v->kind == HWING_CRBLOCK); }
/* HM5n2a: the mid-century's flat roof, open under deep eaves (its sheet's panels 3, 4): a main's, no parapet */
static inline int home_open_flat(int style, const HVol *v) { return style == HS_MIDCENTURY && v->roof == HR_FLAT && v->parapet == 0 && v->role <= HV_ROW; }

typedef struct HUnit {
    float    x0, x1, depth;      /* its plot: x0..x1 by 0..depth */
    float    front;              /* the plot's planned front garden */
    uint32_t seed;
    uint8_t  mirrored;           /* handed: its door towards +x */
    int8_t   door;               /* its front door */
    uint8_t  back;               /* HM7b1b: what its rear line faces (HPB_*: its plot's, src/city/plots.c) */
    /* a shop front (HM5e1: the RCC, self-built and shophouse sheets' shop under the house): a roller-shuttered
     * opening shopX0..shopX1 in the ground storey of the wall its door is in (shopX1 > shopX0) */
    float    shopX0, shopX1;
    uint8_t  storeys;            /* its own storeys where a flat row's owners built up unevenly (the self-built and RCC
                                    sheets); 0: the main's. Never more than the main's (home_unit_vol) */
    /* HM5n2b1: a front gable over the middle of its front, flush with the wall, its ridge run back into the main's slope (the
     * builder's colonial's pediment: its sheet's panel 1): xgA..xgB along x, else 0 (home_xgable gives its pitch and foot) */
    float    xgA, xgB;
    float    xgOut;              /* HM10b3a: ...its section built out xgOut from the front from the ground up (design 3's) */
    /* (snag 2026-12-01) how far the ground falls from the unit's footing (the highest under the house: src/city/homes.c) to
     * where its front steps reach it, 0-1.2 m: the steps add risers down to it, so the first is as low as the rest (0 in the
     * lab's level plots) */
    float    fall;
    /* HM10b2a: its owner's retrofit design, its sheet's panel (2-6: home_design.c; 0 none, the house as built or a generic
     * retrofit's), drawn with the graph (home_design_draw) since a design may change its body: its roof, its bay, its stack */
    uint8_t  design;
} HUnit;

/* A front door: centred at x, in the wall at z; height to its head, or an arched one's springing (its head a half
 * circle of half its width over that). HM5n2b1: `lights` a sidelight each side (DOOR_LIGHT_W wide, DOOR_LIGHT_GAP off its
 * leaf) and a transom light over all three (DOOR_TRANSOM high), the colonial's */
typedef struct HDoor { int8_t unit, vol, path; uint8_t side, arch, lights; float x, z, width, height; } HDoor;
#define DOOR_LIGHT_W   0.40f   /* (the kit's HK_SIDE_W) */
#define DOOR_LIGHT_GAP 0.08f
#define DOOR_TRANSOM   0.30f   /* its glass, 0.06 m over the door's head */
/* the doorway's width: its leaf and any lights beside it */
static inline float home_door_span(const HDoor *d) { return d->width + (d->lights ? 2.0f * (DOOR_LIGHT_W + DOOR_LIGHT_GAP) : 0.0f); }
/* HM5n2b1: a pediment's parts, the kit's (pmodel_region.h): the dentil cornice's height and reach (HK_DENTIL_H, HK_DENTIL_D
 * and its cyma), the raking cornice head's height; a portico's are PORTICO_S of them. A pedimented gable's covering lies on
 * its raking cornices (no verge past its tympanum), their feet on its level cornice's top. */
#define PED_CORNICE_H 0.36f
#define PED_CORNICE_D 0.335f
#define PED_HEAD_H    0.31f
#define PORTICO_S     0.75f
#define PED_CLEAR     0.45f   /* a front gable's apex under the main's ridge */
/* a portico's width over its doorway's (home_door_span): single round columns at its front corners (their plinths 0.52 m
 * square, 0.05 off the doorway), or pairs of them PORTICO_COLS apart */
#define PORTICO_ONE   1.16f
#define PORTICO_PAIR  2.24f
#define PORTICO_COLS  0.54f
/* the main's eaves cornice's top: under the soffit at its reach; a portico's level cornice's foot (its columns' tops); the
 * colonial's cross gable (unit u's: its span, pitch and its rakes' foot, y in the graph's frame), 0 where none is built */
float home_cornice_top(const HVol *m);
float home_portico_foot(const HVol *p);
/* (home_xgable and home_garage_door below, after HGraph) */
/* HM5n2c: the kit's bracketed cornice (pmodel_region.h HK_BCORNICE_H, its reach HK_BCORNICE_D and its cyma) at a flat main's
 * wall head, its foot BCORNICE_DROP under the wall plate (its top the parapet's, BCORNICE_H - BCORNICE_DROP over it); the
 * brownstone's arched pair of doors (HK_ADOOR_SPRING over HK_ADOOR_W: its springing over its width, a half circle on it) */
#define BCORNICE_H    0.85f
#define BCORNICE_D    0.61f
#define BCORNICE_DROP 0.15f
#define DOOR_ARCH2    1.7142857f
/* HM5n2c: the triple-decker's porch stack (its sheet's panels 1, 5): a veranda of its main's storeys, a deck at each floor
 * (the upper ones STACK_SLAB thick), its flat roof STACK_ROOF thick (home_vol_top's) */
/* a craftsman's porch wide enough for its corner piers, its steps' cheek walls and 1.2 m of steps between (home_shell.c
 * craft_porch: narrower, its steps run between the piers without cheek walls) */
#define CRAFT_PORCH_W 3.4f
/* the shallowest tread a stair takes before a step is lost at the street (a riser's 0.15-0.18 m) */
#define STEP_TREAD_MIN 0.12f
#define STACK_SLAB 0.22f
#define STACK_ROOF 0.25f
#define STACK_COL_IN 0.2f   /* its columns' middles in from its front corners */
#define STACK_PIER 0.20f   /* HM5n3b2: a concrete stack's piers (half their side) and its concrete (STACK_CONC) (HM10b2a: the
                              triple-decker's panel 2's 0.4 m, was 0.3) */
#define STACK_CONC 0x2C   /* (HM10: heavier: the dark grey (4), cast in forms (HWC_CAST) and weathered (with HWC_PRECAST, a pair
                             no block uses: house.glsl's soot runs down from each deck); was the warm grey */
#define STACK_SLAB_C 0.35f   /* HM10: a concrete stack's decks' and roof's slab edges (HM10b2a: panel 2's 0.35, was 0.3) */
/* HM10b2a: the steel stack (the triple-decker's panel 3): cast decks STACK_SLAB_S thick on slim steel posts (STACK_POST_S
 * their radius), its roof slab cantilevered STACK_CANT past its front and its free side */
#define STACK_SLAB_S 0.25f
/* HM10b2a: the concrete front's (panel 2) breeze panels on its stack's upper decks, in a cast frame: the panels' height, the
 * coping over them, the jambs' width (home_stack_breeze: their span) */
#define TD_BREEZE_H    0.95f
#define TD_BREEZE_CAP  0.10f
#define TD_CROWN_R 0.13f   /* design 3: the big pipe round the drum's crown (the panel's ~0.25 m) */
#define TD2_GATE_BACK 1.7f   /* design 2: a side passage's gate behind its run (the bundle and its cabinet) */
#define TD3_GATE_BACK 1.5f   /* design 3: ...behind its crown pipe's drop */
#define TD2_RUN_CLEAR 1.3f   /* design 2: the bay's side wall's windows clear of its front corner by (its run's) */
#define TD_BREEZE_DOOR 0.12f   /* the blocks clear of an upper flat's door by */
#define TD_BREEZE_MIN 0.6f   /* the least span of blocks worth a frame */
#define TD_BREEZE_JAMB 0.10f
/* ...its plant box on the roof's deck (side, height over the deck, set back from the front: room in front of it for the
 * corner's run to come over the parapet and down onto the deck) */
#define TD_PLANT_W     1.2f
#define TD_PLANT_H     1.5f
#define TD_PLANT_SET   1.4f
#define STACK_POST_S 0.065f
#define STACK_CANT   0.50f
static inline int home_porch_stack(const HVol *v) { return v && v->role == HV_PORCH && v->kind == HP_VERANDA && v->storeys > 1; }
#define GARAGE_W1 2.6f   /* (pmodel_region.h HK_GARAGE_W, HK_GARAGE2_W, HK_GARAGE_H) */
#define GARAGE_W2 5.0f
#define GARAGE_H  2.2f
typedef struct HParty { int8_t a, b, vol; float x, z0, z1, top; } HParty;                           /* units a and b share the wall at x */
typedef struct HChimney { int8_t vol, unit; uint8_t on, pots; float x, z, w, d, top; } HChimney;
/* A boundary along a line of its unit's plot: its solid part h high (a wall, a railing's kerb or dwarf wall, a fence's
 * plinth), and `top` (HBT_*) th high over that (HM5e3) */
typedef struct HBound {
    uint8_t kind, role, top;
    int8_t  unit;
    float   x0, z0, x1, z1, h, th;
    /* HM7b1b: its own finish and colour (HW_*; the front's the row's set's), coping (HBC_*), what stands on its top besides
     * `top` (HBK_*), a fence's kind (HFK_*: its panels the dressing's), and whether the row's piers run along it (a compound's
     * sides and back, the Middle East's villa's) */
    uint8_t fin, col, cope, crown, fence, piers;
} HBound;
/* HM7b1b: what a row's rear line faces (HomePlot.back, HGraph.back): nothing (the block's middle or its far edge), a back lane,
 * the far side's plots back to back with the row drawing the line between them, or with the row behind drawing it */
enum { HPB_OPEN = 0, HPB_LANE, HPB_SHARED, HPB_OTHER };
/* HM7b1b: a fence's kind (HBound.fence, its h the gravel board's or 0, th the panels' height over it): Britain's lap panels on
 * slotted concrete posts and gravel boards, close-board on concrete posts, close-board on timber posts; North America's
 * dog-ear boards on rails; chain-link on galvanised posts; corrugated sheet on timber posts */
enum { HFK_NONE = 0, HFK_LAP, HFK_CLOSE, HFK_CLOSE_TIMBER, HFK_BOARD, HFK_CHAIN, HFK_SHEET, HFK_COUNT };
/* HM7b1b: on a wall's top besides HBT_* (HBound.crown): razor wire, steel plate spikes in a mortar bed (the user's
 * walltop_spikes.jpg), starter bars out of a bare block wall's piers (the self-built's) */
enum { HCR_NONE = 0, HCR_RAZOR, HCR_SPIKES, HCR_REBAR, HCR_COUNT };
/* HM7b1b: a door or gate in a line behind the front: a rear line's onto a lane (HBGate.line HBR_REAR; in boundary `bound`), or
 * across a side passage at the house's front face (HBR_SIDE); both run along x at z, x0..x1 its opening, h high; shut (HM7b1c
 * opens them). Kinds: a ledged timber door, a board gate, a close-board gate, a chain-link gate, a steel sheet door, a steel
 * grille, a mesh door, plank leaves, a pierced steel door */
enum { HBG_LEDGED = 0, HBG_BOARD, HBG_CLOSE, HBG_CHAIN, HBG_SHEET, HBG_BARS, HBG_MESH, HBG_PLANK, HBG_PIERCED, HBG_COUNT };
typedef struct HBGate { int8_t unit, bound; uint8_t line, kind, leaves, pad; float x0, x1, z, h; } HBGate;
/* a gap in the front boundary (z = 0), x its middle, w wide; its gate (HM5e3): HGK_*, HGL_* leaves, h high, under a
 * gatehouse's roof (China's); a sliding leaf runs behind the wall the way `slide` (+1 +x, -1 -x: HM7b1c) */
typedef struct HGate { int8_t unit; uint8_t drive, kind, leaves, house, arch; int8_t slide; float x, w, h; } HGate;   /* arch (HM5n3a): the
                                                    Spanish's great arched gateway over it, in a high wall */
/* HM7a: a site that is only what the ground is laid in (the yards, the passage, a flat bed, a drain): it stands in nothing's way */
static inline int home_site_cover(int kind) { return kind == HE_FRONT || kind == HE_REAR || kind == HE_PASSAGE || kind == HE_BORDER || kind == HE_DRAIN; }
typedef struct HSite { uint8_t kind, surface; int8_t unit, door; uint8_t fin, yk; uint8_t thing, turn, n, var; float x0, z0, x1, z1; } HSite;   /* (HM7b2: thing, turn,
                                                    n, var: a yard thing's make, the side it faces (HSIDE_*), how many, a variant) a rectangle; a tree's
                                                    is its canopy's square; a yard's surface HY_*; fin, yk: what it is laid in (YF_*,
                                                    YK_*: home_yards, HM7a) */
/* a store's door (HE_STORE): its middle on the front face's line, the front's outward normal; returns its width (the shell
 * cuts it, the dressing hangs its leaf) */
static inline float home_store_door(const HSite *k, float *cx, float *cz, float *ox, float *oz) {
    const int t = k->turn;
    *ox = t == HSIDE_W ? -1.0f : t == HSIDE_E ? 1.0f : 0.0f;
    *oz = t == HSIDE_S ? -1.0f : t == HSIDE_N ? 1.0f : 0.0f;
    const int acrossZ = *ox != 0.0f;
    const float W = acrossZ ? k->z1 - k->z0 : k->x1 - k->x0;
    const float dw = W - 0.5f < STORE_DOOR_W ? W - 0.5f : STORE_DOOR_W;
    const float off = 0.5f * (W - dw) + (W > 1.6f ? 0.2f * (W - 1.6f) : 0.0f) + 0.5f * dw;
    const float ex = -*oz, ez = *ox;   /* (along the face, from the end it leaves) */
    const float sx = acrossZ ? (*ox > 0.0f ? k->x1 : k->x0) : (ex > 0.0f ? k->x0 : k->x1);
    const float sz = acrossZ ? (ez > 0.0f ? k->z0 : k->z1) : (*oz > 0.0f ? k->z1 : k->z0);
    *cx = sx + ex * off; *cz = sz + ez * off;
    return dw;
}
/* HM7a: what a yard, path, drive, bed or drain is laid in (shaders/city/ground.glsl, shadeYard: one authored material each, the
 * last four the yard's own): poured concrete with saw-cut joints, concrete flags, block pavers, brick pavers, flagstones, gravel,
 * terracotta tiles, swept earth, tarmac; a bed's soil or mulch; a lawn (grass, its blades); a drain's grate */
enum { YF_CONCRETE = 0, YF_FLAGS, YF_BLOCK, YF_BRICK, YF_FLAGSTONE, YF_GRAVEL, YF_TERRACOTTA, YF_EARTH, YF_TARMAC,
       YF_SOIL, YF_MULCH, YF_LAWN, YF_GRATE,
       YF_SETTS,    /* HM7b1a: granite setts in courses (Britain's back lanes) */
       YF_COUNT };
enum { YK_OIL = 1,      /* a drive's or pad's: oil and tyre marks */
       YK_WORN = 2,     /* a path's or passage's: worn along its middle */
       YK_CHANNEL = 4,     /* HM7b1a: a back lane's: a dished channel down its middle, gully grates in it */
       YK_BAYS = 8 };      /* HM8c: a run of parking bays: white lines across it every EST_BAY_W, the aisle on one side */

/* Balconies (HM5e2, the sheets' panel 1; docs/residential-target.md "Balconies"): on a unit's slice of the main's front
 * wall (its face at z, facing the street), at a storey over the ground, across x0..x1 (whole bays of the front's window
 * rhythm, home_front_bays), the windows behind made French windows. A balconette is a rail on a stone ledge `depth`
 * deep (the Georgian first floor's); a slab a cantilevered one with a rail; a glazed one a slab with a solid upstand and
 * glass to a slab over it (the Korean villa's); a loggia is carved `depth` into the body under a flat or arched head
 * (the MENA villa's); a veranda the front of an upper storey carved between piers (the walled compound's). */
enum { HBK_BALCONETTE = 0, HBK_SLAB, HBK_GLAZED, HBK_LOGGIA, HBK_VERANDA, HBK_COUNT };
/* what guards it: plain iron bars, Georgian ironwork, a painted steel tube rail, a turned balustrade, nothing */
enum { HBL_IRON = 0, HBL_ORNATE, HBL_STEEL, HBL_BALUSTRADE, HBL_NONE,
       HBL_PRECAST,     /* HM5b2b: South Asia's and Africa's pierced precast balustrade */
       HBL_TIMBER };    /* HM5b2c: the colonial's turned timber balusters (its slab on carved brackets) */
typedef struct HBalcony {
    int8_t  unit, vol;              /* its unit, the main it stands on */
    uint8_t storey, kind, rail;     /* 1..: the storey whose floor it is at; HBK_*; HBL_* */
    uint8_t arch;                   /* a loggia's arched head: its rise, cm (0 flat) */
    uint8_t consoles;               /* stone consoles under a slab (Southern Europe's) */
    float   x0, x1, z, depth;
} HBalcony;
#define HG_MAX_BALC   48
#define BALC_SLAB     0.18f   /* a slab's depth */
#define BALC_DROP     0.04f   /* its top under its storey's floor (a step down out of the French window) */
#define BALC_PARTY    0.30f   /* kept off a party wall, or a corner */
#define BALC_STREET   0.80f   /* how far an upper floor's balcony may reach over a street-line front's pavement */
#define BALC_PIER     0.30f   /* a veranda's piers */
#define BALC_VBAY     3.20f   /* ...and the most a veranda's opening spans between two */
static inline int home_balcony_carved(int kind) { return kind == HBK_LOGGIA || kind == HBK_VERANDA; }
const char *home_balcony_name(int kind);

/* Retrofit insertions (HM5c2; the sheets' panels 2-6, docs/residential-target.md "Retrofit insertions"): what a unit's
 * owner has added to the house since it was built, joined to it by the shell's CSG. Three units in five are retrofitted
 * (the user, 2026-11-20), one kind or two, each owner drawing from the style's final table (HGraph.insPlan); the steps
 * build their kinds in turn (HM5c2a boxes and rounded bays; HM5c2b frames, hexagons, fins and screen strips; HM5c2c
 * stairs, stair towers, unfinished storeys and roof rooms), and a unit whose kind is not built yet stays plain (the user's
 * choice, 2026-11-23). An insertion stands on its unit's slice of the main's street front, across whole bays of its
 * window rhythm: hung from the first floor up (s0 >= 1), or on the ground in the place of the unit's bay (s0 0). */
enum { HI_BOX = 0, HI_ROUND, HI_FRAME, HI_HEX, HI_FINS, HI_SCREEN, HI_STAIRS, HI_TOWER, HI_UNFINISHED, HI_ROOFROOM, HI_COUNT };
/* a box's make: cast concrete with windows, steel and glass (barred over as a cage in South and South-East Asia and
 * China), a breeze-block screen in front of glass, a shipping container's corrugated steel; a rounded bay is concrete or
 * render with ribbon glass between its bands */
enum { HIF_CONCRETE = 0, HIF_GLASS, HIF_SCREEN, HIF_CONTAINER, HIF_COUNT };
typedef struct HInsert {
    int8_t  unit, vol;          /* its unit; the main whose front it stands on */
    uint8_t kind, face;         /* HI_*, HIF_* */
    uint8_t s0, s1;             /* the storeys it spans (s0 0: on the ground, where the unit's bay stood) */
    uint8_t fin, col;           /* its walls' finish (house_surf.h HW_*) and colour; a glass box's steel (a trim colour),
                                   a container's (the metal palette) */
    uint8_t cage, screen;       /* bars over a glass box; a screen box's blocks (0 diamonds, 1 rings); HM5c2c1: a stair of
                                   steel (cage), a concrete one's solid upstands (screen); a stair tower's riser (screen) */
    uint8_t took;               /* the balconies it took in (the house as built had them: home_lab's panel-1 survey) */
    uint8_t shape, cells;       /* HM5c2b: a frame's, fins', hexagons' or strip's form (HIS_*); a honeycomb's hexagons */
    uint8_t raised;             /* ...and a one-storey house's (s0 0) standing on corbels 0.4 m over its floor, not the ground */
    float   x0, x1, z, depth;   /* along the front; the wall's face; how far out (a member kind's: its front's) */
    float   r;                  /* a rounded bay's corners' radius; a honeycomb's hexagons' (corner to centre); a stair's
                                   landings' length where its landing stands over the front door (0: STAIR_LAND) */
    float   w, t, lean;         /* HM5c2b: its members' width and thickness (front to back), a raked one's lean */
                                /* HM5c2c1 stairs: a flight's width, a tread, the way it rises along the front (+1 to +x) */
    float   door;               /* HM5c2c1 stairs: the upper doors' middle (along its wall), one at each landing on a floor */
    uint8_t wall;               /* HM5c2c1: the wall it stands against (HIW_*); every kind but a stair's the street front */
    uint8_t design;             /* HM10b3a: the unit's design whose own piece it is (the colonial's 2, 3 towers), 0 the grammar's */
} HInsert;
/* HM5c2c1: an insertion's wall. A stair may stand against the street front (a front yard's), the back (into the rear yard,
 * towards the lane) or a free side (the side gap of a detached house, a semi's open side, a terrace's end unit). in->z is
 * that wall's face: its z (front, back) or its x (a side); along it, a member's "x" (a) runs along x (front, back) or z (a
 * side), and "out" leaves the wall. */
enum { HIW_FRONT = 0, HIW_BACK, HIW_WEST, HIW_EAST };
static inline int home_wall_side(int wall) { return wall == HIW_WEST || wall == HIW_EAST; }
/* the way along the wall (ex, ez) and out of it (nx, nz), in the row's frame */
static inline void home_ins_axes(const HInsert *in, float *ex, float *ez, float *nx, float *nz) {
    const int side = home_wall_side(in->wall);
    *ex = side ? 0.0f : 1.0f; *ez = side ? 1.0f : 0.0f;
    *nx = in->wall == HIW_WEST ? -1.0f : in->wall == HIW_EAST ? 1.0f : 0.0f;
    *nz = in->wall == HIW_FRONT ? -1.0f : in->wall == HIW_BACK ? 1.0f : 0.0f;
}
/* the point a along the wall, `out` out of it, in the row's frame */
static inline void home_ins_point(const HInsert *in, float a, float out, float *x, float *z) {
    float ex, ez, nx, nz;
    home_ins_axes(in, &ex, &ez, &nx, &nz);
    const int side = home_wall_side(in->wall);
    *x = (side ? in->z : 0.0f) + a * ex + out * nx;
    *z = (side ? 0.0f : in->z) + a * ez + out * nz;
}
/* a box along its wall (a0..a1 along it, d0..d1 out of it) in the row's frame; (x0..x1, 0..depth) is a box's or a roof
 * room's whole plan (HM5n3b2: a box dormer through a side slope stands along a side, its depth out to its face) */
static inline void home_ins_rect(const HInsert *in, float a0, float a1, float d0, float d1, float *x0, float *x1, float *z0, float *z1) {
    float px, pz, qx, qz;
    home_ins_point(in, a0, d0, &px, &pz);
    home_ins_point(in, a1, d1, &qx, &qz);
    *x0 = px < qx ? px : qx; *x1 = px < qx ? qx : px; *z0 = pz < qz ? pz : qz; *z1 = pz < qz ? qz : pz;
}
/* HM5c2b's forms. Frames: two legs and a head (corners chamfered or not), one leg raked, a diagonal a storey, two raked legs
 * meeting over the middle. Fins: blades on the bay lines (raked in plan), a brise-soleil of thin upright fins standing off
 * the wall in front of the windows (HIS_BLADE_SQ), an egg-crate grid, a louvred crown over the top storey. Hexagons: a honeycomb of hexagonal frames, a box clad in hexagonal panels. Screen strips: a lattice of
 * breeze blocks or a star lattice (mashrabiya). */
enum {
    HIS_PORTAL = 0, HIS_CHAMFER, HIS_LEAN, HIS_ZIGZAG, HIS_APEX,
    HIS_BLADE, HIS_BLADE_SQ, HIS_GRID, HIS_LOUVRE,
    HIS_HONEYCOMB, HIS_HEXCLAD,
    HIS_STRIP, HIS_STRIP_STAR,
    HIS_STAIR, HIS_DOGLEG,      /* HM5c2c1: a straight flight a storey along the front; two a storey, out and back */
    HIS_ARCH,                   /* HM5n3b1: a frame whose head is a round arch over its opening (colonial 5, Spanish 6: round the door) */
    HIS_COUNT
};
/* HM5c2c1: stairs. A stair (HI_STAIRS) rises along its unit's front to a landing at an upper door on each floor it reaches:
 * from the ground (s0 0) to the floors s0 + 1..s1, or hung from a landing at a door on floor s0 to s1 (a street-line front's).
 * Concrete (solid upstands if `screen`, else a kerb and the kit's rails) or steel (`cage`). The doors: INS_DOOR_W wide, at
 * in->door on each landing's floor (home_insert_door_at). */
#define INS_DOOR_W   0.90f
#define INS_DOOR_H   2.05f
#define STAIR_GAP    0.12f   /* a dog-leg's spine between its lanes */
static inline int home_stair_door_floor(const HInsert *in, int k) { return k >= (in->s0 ? in->s0 : 1) && k <= in->s1; }
const char *home_insert_shape_name(int shape);
/* An insertion's members (HM5c2b): convex prisms of concrete. HMB_ELEV: a polygon p in the front's elevation (x along it,
 * y up) pushed out from the wall a0..a1 (out: towards the street, from the wall's face; a negative a0 runs into the wall);
 * HMB_PLAN: a polygon in plan (x, out) pushed up a0..a1. A hexagon's glass (HMR_GLASS) is the window it frames. The rules,
 * the shell, the dressing and the walker all read home_insert_members. */
enum { HMB_ELEV = 0, HMB_PLAN };
enum { HMR_LEG = 0, HMR_BEAM, HMR_SHELF, HMR_FIN, HMR_SLAT, HMR_RING, HMR_GLASS, HMR_POST, HMR_TIE,
       HMR_FLIGHT, HMR_STEP, HMR_LANDING, HMR_UPSTAND, HMR_STRINGER, HMR_TREAD };   /* HM5c2c1: a stair's */
typedef struct HMember {
    uint8_t axis, role, n;
    float   p[8][2];
    float   a0, a1;
} HMember;
#define HG_MAX_MEMBERS 80
#define INS_OFF        0.40f   /* a member crossing windows stands this far off the wall at least (the shell's 0.35 m
                                  "something in front" test: the window behind is still cut) */
/* the kinds built of members */
static inline int home_insert_membered(const HInsert *in) {
    return in->kind == HI_FRAME || in->kind == HI_FINS || in->kind == HI_SCREEN || in->kind == HI_STAIRS || (in->kind == HI_HEX && in->shape != HIS_HEXCLAD);
}
#define HG_MAX_INS  24
#define INS_PARTY   0.30f   /* kept off a party wall or a corner (the balconies' figure) */
#define INS_STREET  0.80f   /* how far a hung one may reach over a street-line front's pavement */
#define INS_SLAB    0.22f   /* a hung one's floor slab under its lowest storey's floor (over every recess's ceiling, 0.25-0.35 m under it) */
const char *home_insert_name(int kind);
const char *home_insert_face_name(int face);
/* the kinds the steps so far build */
static inline int home_insert_built(int kind) { return kind <= HI_ROOFROOM; }   /* HM5c2a boxes, rounded bays; HM5c2b frames, hexagons,
                                                                                   fins, strips; HM5c2c1 stairs and stair towers; HM5c2c2
                                                                                   unfinished storeys and roof rooms */
/* HM5c2c2: the roof's kinds. An unfinished storey (HI_UNFINISHED) stands on its unit's slice of a flat main's deck (x0..x1, the
 * main's depth: z its back, depth the main's): s0 = s1 = the storey being built; its walls' heights in `cells` (two bits a wall
 * in HIW_* order, front, back, west, east: 0 not yet, 1 to the sills, 2 to the windows' heads, 3 full); fin, col its walls'
 * (bare block or brick); `cage` its deck cast for it (block's: the pitched roof taken off); `screen` a builder's ladder up to
 * it (a one-storey house has no stair to its roof). A roof room (HI_ROOFROOM) stands on a flat deck or, as a box dormer
 * (`raised`), rises through a pitched main's front slope from its top storey's ceiling: x0..x1, z its back, depth its depth,
 * `t` its top over the deck or the wall plate, `r` a rounded front's corners; its make in `face` (a screen room's blocks in
 * `screen`, a container's window barred in `cage`). Both span s0 = s1 = the main's storeys (the level they add). HM5n3b2: a
 * box dormer through a front-gabled main's side slope stands along that side (`wall` HIW_WEST or HIW_EAST): x0..x1 along the
 * slope (z), z its inner end (x), depth out to its face behind the gutter; `screen` a window in its street end. */
static inline int home_insert_roof(int kind) { return kind == HI_UNFINISHED || kind == HI_ROOFROOM; }
#define UNF_WALL   0.25f   /* an unfinished storey's block walls (a flat main's parapet's thickness: they stand on it) */
#define UNF_COL    0.30f   /* its columns, square */
/* a flat main's deck: the parapets' foot, or a slab's top where it has none (a deck cast for an unfinished storey) */
static inline float home_deck_y(const HVol *m) { return m->parapet == 2 ? m->eaves : m->top; }

/* The yards by region (residential roadmap HM2b; the user, 2026-11-16): a megacity's houses have small,
 * mostly paved yards, somewhere between Tokyo-tight and British terraced, Europe on the larger side, and
 * no lawns anywhere in a city. Section 13.5's garden and clearance figures are loosened to these, a stated
 * megacity departure (docs/residential-target.md, "Plots"); the rules check each row against its region's.
 * Frontages and depths are by archetype (HOME_DETACHED a plot, HOME_SEMI a half, HOME_TERRACE a unit). */
enum { HY_PAVED = 0, HY_GRAVEL, HY_PLANTED, HY_SOIL, HY_COUNT };   /* a yard: slabs or concrete, gravel, paving with beds and pots, swept earth */
typedef struct HomeYard {
    float frontMin, rearMin;               /* the rules: the front yard (bays and porches stand in it), the rear yard */
    float front0, front1;                  /* a front yard's planned depth, without a car */
    float side, semiOpen, gap;             /* a detached house's clearance each side, a semi's on its open side, between two detached houses */
    float proj;                            /* how near the street a bay or porch may come (the boundary, its gate, the path's start);
                                              frontMin - proj leaves a door canopy's 0.6 m at least */
    float width[HOME_ARCH_COUNT][2];       /* frontage */
    float depth[HOME_ARCH_COUNT][2];       /* plot depth, the street's boundary to the back fence */
    float pad[HOME_ARCH_COUNT];            /* the chance a row parks its cars in the front yard, a paved pad HOME_PAD0-1 deep */
    float surface[HY_COUNT];               /* the yards' surfaces' weights at middling affluence */
} HomeYard;
#define HOME_PAD0      5.2f   /* a car's 4.6 m and a margin */
#define HOME_PAD1      6.0f
#define HOME_HOUSE_MIN 7.0f   /* the plots leave a main this deep at least */
const HomeYard *home_yard(int region);
const char     *home_finish_name(int f);
/* HM7a: what every yard, path and drive is laid in (HSite.fin, .yk), and the beds and drains laid with them (HE_BORDER,
 * HE_DRAIN), from the row's own stream so nothing built before changes; after the inserts (their stairs stand in the yards) */
struct HGraph;
void            home_yards(struct HGraph *g);
/* HM7b2: a yard thing's name (site kind HE_SHED .. HE_THING, its HSite.thing), for logs and surveys */
const char     *home_thing_name(int kind, int thing);
/* HM7b2: where the walker meets a yard thing (the row's frame): a shed, store or tank whole, a lean-to's, line's or dryer's
 * posts, a drum or bottle's footprint; up to 4 rectangles */
#define HOME_THING_SOLIDS 8   /* the most a thing has (a lean-to's posts, its bays capped to fit) */
int             home_thing_solids(const struct HSite *s, float (*r)[4], int max);
/* HM7b2: the things' rules (out of every gate's swing, off the boundaries, off each other); logged */
int             home_check_things(const struct HGraph *g, struct BLog *log);
const char     *home_surface_name(int s);

/* HM7b3: a lock-up row's make (HGraph.lk; home_lockup.c): its walls' finish and colour (HW_*), its roof's (HRM_*), the
 * fascia's colour, its doors (up-and-over ribbed steel, panels, boards; roller shutters) and the court's door colour
 * (house_palette.glsl H_GARAGE), the share of owners' own colours (of 255), the front's height and the roof's fall */
enum { HLK_RIBBED = 0, HLK_PANEL, HLK_TIMBER, HLK_SHUTTER };
typedef struct HLockup {
    uint8_t fin, col, roof, roofCol, trimCol, door, doorCol, odd;
    float   top, fall;
} HLockup;

/* HM8a: a block of flats' own (HGraph.bk; home_block.c, ~/.claude/plans/residential-buildings.md "HM8a"): one blended shell
 * style worldwide (the user's 29 picks), chosen by the block's seed and its scheme's (an estate's or a street's blocks share
 * most choices), never by region. Its units are its core sections: a stair core (and a lift at 5 storeys) in the middle of
 * each, its flats either side; its main a flat-roofed slab behind a parapet; an L's or a U's arms wings back from its ends.
 * Plan: a rectangle, an L (an arm at x0's end, or x1's), a U (both). Access: internal cores (a walk-up's lobby door under the
 * entrance), S1's precast stair tower on the front over each core, B3's stair up an end wall with cantilevered landings (and
 * the cores), B4's flights run across the front between landings (and the cores), A35's galleries along the front at every
 * storey, B9's decks every third storey with stair towers at the ends. Ground: flats, shops under (the street's), a void deck
 * (the ground storey open on columns). Finish: large precast panels, render between concrete floor bands, brick infill
 * between bands and piers, pebble-dash panels between bands; an accent by bay or by band; hoods and fins round the windows
 * or a sunshade over each; the entrance a cast canopy on its own frame or a porch on square columns. */
enum { BLKP_RECT = 0, BLKP_L, BLKP_U, BLKP_COUNT };
enum { BLKA_WALKUP = 0, BLKA_TOWER, BLKA_LANDINGS, BLKA_DIAGONAL, BLKA_GALLERY, BLKA_DECK, BLKA_COUNT };
enum { BLKG_FLATS = 0, BLKG_SHOPS, BLKG_VOID, BLKG_COUNT };
enum { BLKF_PANEL = 0, BLKF_RENDER, BLKF_BRICK, BLKF_PEBBLE, BLKF_COUNT };
enum { BLKC_NONE = 0, BLKC_BAY, BLKC_BAND, BLKC_COUNT };
enum { BLKH_NONE = 0, BLKH_HOODS, BLKH_SUNSHADE, BLKH_COUNT };
enum { BLKE_CANOPY = 0, BLKE_PORCH, BLKE_COUNT };
/* HM9a1: a brutalist block's form (section 13.6; the plan's "HM9a1"): a deck slab (decks every second storey), a slab on
 * pilotis, a terraced section (its back set in a storey at a time), a point block (S6's shaft and crown) */
enum { BRF_DECK = 0, BRF_PILOTIS, BRF_TERRACE, BRF_POINT,
       BRF_HORSESHOE,   /* HM9a2a: a facet of A27's horseshoe (plots.c lays the chain; never a line's own draw) */
       BRF_RING,        /* HM9a2b: a side of A13's ring (plots.c lays the four; never a line's own draw) */
       BRF_SERVICE,     /* HM9b1: Trellick's slab with its detached service tower (plots.c lays it; never a line's own draw) */
       BRF_COUNT };
/* HM8b1: balconies as built, one kind a block (the blend's, never by region): S1's inset a bay into the body with bar rails,
 * S2's projecting with solid fronts and planter troughs, C6's strip along a section's flats each storey (a low upstand, a
 * tube rail over), C8's round the corner (the end flats' slabs turning onto the end wall, singles between, ironwork or
 * tube), C10's loggias (deep recesses across a section's flats, piers between, solid painted fronts). Where along a
 * section's flats: the bays beside each core, each side's outer bays, every other run, or all of them. */
enum { BLKB_NONE = 0, BLKB_INSET, BLKB_FRONT, BLKB_STRIP, BLKB_ROUND, BLKB_LOGGIA, BLKB_COUNT };
enum { BLKBA_CORE = 0, BLKBA_OUTER, BLKBA_ALT, BLKBA_ALL, BLKBA_COUNT };
typedef struct HBlock {
    uint8_t plan, access, ground, finish, colour, hoods, entrance;
    uint8_t storeys;            /* the main's */
    uint8_t lift, scissor;      /* a lift in each core (5 storeys and over); each core a scissor stair (two in one: over 6
                                   storeys where nothing links the cores) */
    uint8_t coreBays;           /* bays a core takes along the front (1 a stair; 2 a stair and a lift) */
    uint8_t plant;              /* a plant enclosure on the roof */
    uint8_t fin, col;           /* the walls' (between the frame: HW_*), its colour */
    uint8_t frameCol, accCol;   /* the frame's (bands, piers, parapet: HW_CONCRETE's palette), the accent's (HW_RENDER's) */
    uint8_t roofFin;            /* HRM_FELT, HRM_SLAB */
    uint8_t escBays;            /* BLKA_LANDINGS: the whole bays the main gives up at escEnd for its stair */
    uint8_t escEnd;             /* BLKA_LANDINGS: the end its stair climbs (0 x0's, 1 x1's); BLKA_DIAGONAL: the end bays it
                                   crosses */
    uint8_t accEvery, accPhase; /* BLKC_BAY: every n-th bay from the phase */
    float   bay;                /* a bay (m) */
    float   depth;              /* the main's */
    float   groundH;            /* the ground storey's floor to floor (a shop's or a void deck's taller) */
    float   parapet;            /* over the roof's deck */
    float   winW, sill, head;   /* a flat's window: width, its sill and head over its floor */
    float   galW;               /* a gallery's or deck's depth out from the front */
    float   armW, arm[2];       /* an arm's width (along x) and each end's length back from the main's back (0: none) */
    float   escW;               /* BLKA_LANDINGS, BLKA_DIAGONAL: the flights' width */
    float   towerW, towerD;     /* BLKA_TOWER (each core's), BLKA_DECK (each end's): along the front, out from it */
    float   canopyD;            /* the entrance's depth out */
    float   cx[HG_MAX_UNITS];   /* each unit's core's middle along x */
    uint8_t balc, balcAt;       /* HM8b1: BLKB_*, BLKBA_* */
    uint8_t balcFace;           /* ...bit 0 the front, bit 1 the back */
    uint8_t balcSpan;           /* ...bays a balcony (inset, front, round's singles) */
    uint8_t balcRail;           /* ...HBL_* (HBL_NONE: a solid front) */
    float   balcD;              /* ...out from the face (in, for inset and loggia) */
    /* HM9a1: brutalist blocks (HOME_BRUTALIST) */
    uint8_t brut;               /* a brutalist block (the graph's arch HOME_BRUTALIST: home_block_decks has only this) */
    uint8_t form;               /* BRF_* */
    uint8_t secS[HG_MAX_UNITS]; /* each section's storeys (stepped wings; every block's: `storeys` the tallest) */
    uint8_t podium;             /* the plinth: the ground storey a podium wider than the slab (13.6's 5.5 m) */
    uint8_t podShops;           /* ...shops along its street face (a street's line), else lock-ups' shut shutters (a court's) */
    uint8_t crown;              /* a plant room under a cantilevered slab on the roof */
    uint8_t shaftEnd;           /* BRF_POINT: the end its service shaft climbs (0 x0's, 1 x1's) */
    float   podF, podB, podE;   /* ...the podium's reach past the slab: front, back, each end */
    float   pierW, pierPitch;   /* BRF_PILOTIS: a pier's diameter, the piers' spacing along x (at most BLK_PIER_SPAN) */
    float   cant;               /* ...each end's cantilever past its last pier (at most BLK_CANTILEVER) */
    float   setback;            /* BRF_TERRACE: the back face set in a storey */
    uint8_t setFrom;            /* ...from this storey up */
    float   shaftW, shaftD;     /* BRF_POINT: the shaft along z (across the end), out from the end wall */
    float   crownOut;           /* the crown's slab's reach past the plant room */
    /* HM9a2a: a facet of a faceted block (a chain of graphs meeting on the bisectors of their angles; the plan's "HM9a2a"):
     * each end's mitre (tan of its half-angle; 0 a free, square end), whether the long face the mitres pivot on is the back
     * (else the front: the short face loses mit * depth at each joined end), its place in the chain; the look's seed (the
     * patterns, trims and upkeep: the chain's on a facet, so its facets match; else the graph's) */
    float   mit[2];
    uint8_t mitBack;
    uint8_t facet, nfacet;      /* 1.. of n (0: no facet) */
    uint8_t tower;              /* BRF_HORSESHOE: its core's overrun raised as a service tower (A27) */
    /* HM9a3: F1's enamelled spandrels under the flats' windows and on the loggias' fronts (0 none, else 1 + H_SPANDREL's entry:
     * the scheme's), the deck fronts planted (F3: the scheme's) */
    uint8_t spandrel, planted;
    uint32_t look;
    /* HM9a2a: the chain's centre (world) and the annulus its ground is sampled over (HomePlot's) */
    double  ccx, ccz;
    float   cr0, cr1, ca0, cspan;
    /* HM9a2b: a ring's side (BRF_RING): its ends butted on knuckle towers (bit 0 x0's, bit 1 x1's: square, no mitre), the
     * knuckle tower past its main's x1 (knK along x, knOut proud of the outer faces), the gate through its foot (x0..x1 along
     * the main, gateK storeys tall; gateK 0 none) */
    uint8_t butt, gateK;
    uint8_t gateRoad;           /* HM9a2b: the gate a road into the court's car park (the estate's aisle; no path or yard of its own) */
    float   knK, knOut, gateX0, gateX1;
    /* HM9b1: a service slab's (BRF_SERVICE) tower past its main's end svcEnd (0 x0's, 1 x1's): the room it takes there (svcK:
     * the gap, the tower and its crown's reach), the gap, the tower along x and across z (flush with the front), the crown's
     * reach out of its outer face */
    uint8_t svcEnd;
    uint8_t svcGenex;           /* HM9b2: the tower Genex's (D6: a round ribbed shaft svcW across, portholes, a drum svcOut round it) */
    float   svcK, svcGap, svcW, svcD, svcOut;
} HBlock;
/* HM9b1: a service tower's make from its block's row seed (plots.c's room and the graph's sizes alike): the end it stands at,
 * the gap, its size, the crown's reach; the room it takes past the main */
typedef struct HSvc { int end, genex; float gap, w, d, out, room; } HSvc;
void  home_block_svc(uint32_t h, HSvc *s);
/* HM9b2: the harness's tower: -1 by seed (half each), 0 Trellick's, 1 Genex's */
void  home_block_svc_force(int genex);
#define BLK_SVC_TOP    8.3f   /* HM9b1: the tower's top over the slab's roof deck (the crown's slab 5.9 over it, 2.4 under the top) */
#define BLK_SVC_CROWN_Y 1.0f  /* ...the crown's underside over the slab's roof deck: a closed base 1.4, the glass 3.0, a slab 0.5 */
#define BLK_SVC_BRIDGE_W 2.6f /* ...a bridge's width across z, centred BLK_SVC_CORR in from the front */
#define BLK_SVC_CORR   1.6f
/* HM9b1: which storeys a service slab's corridors run on (bit k: storey k; 2, 5, 8 ...), its bridges with them; 0 on any other */
uint32_t home_block_corridors(const HBlock *b);
/* HM9a2a: whether a block's end e is joined to a neighbouring facet (a mitre, never a free end wall; HM9a2b: or butted square
 * on a ring's knuckle tower) */
static inline int home_block_joined(const HBlock *b, int e) { return b->mit[e] > 1e-4f || (b->butt >> e & 1u); }
/* HM9b1: whether end e faces a service tower across its gap (its wall blank but for the bridges: no end windows, kits, frames) */
static inline int home_block_svc_end(const HBlock *b, int e) { return b->svcK > 0.0f && b->svcEnd == e; }
/* HM9b2: a Genex tower's porch at its foot (the entrance's flat front, how far proud of the shaft's front facet at z0: 1.6 m,
 * less where the forecourt is shallow, 0 none); 0 for Trellick's */
static inline float home_block_svc_porch(const HBlock *b, float z0) {
    if (b->svcK <= 0.0f || !b->svcGenex) return 0.0f;
    const float d = z0 - 2.0f < 1.6f ? z0 - 2.0f : 1.6f;
    return d < 0.8f ? 0.0f : d;
}
#define BLK_SVC_PORCH_W 3.2f   /* HM9b2: the porch's width */
/* HM9a3: whether a brutalist deck slab carries deep fins up its back (at every second bay line: no loggias there, raw concrete
 * panels, a straight back) */
static inline int home_block_fins(const HBlock *b) {
    return b->brut && b->form == BRF_DECK && !(b->balcFace & 2u) && b->setback <= 0.0f && b->finish == BLKF_PANEL;
}
/* HM9a2b: whether x0..x1 (along the main) at storey k meets a ring side's gate (its passage through the foot) */
static inline int home_block_in_gate(const HBlock *b, double x0, double x1, int k) {
    return b->gateK && k < b->gateK && x0 < b->gateX1 - 1e-3 && x1 > b->gateX0 + 1e-3;
}
/* ...the main's run along x at depth z (the graph's frame), its mitres cutting the short face; and the same for a face (0 the
 * front at the main's z0, 1 the back at z1, the back's at a terraced storey's set-in where z is given past it) */
struct HGraph;
void  home_block_run(const struct HGraph *g, double z, double *x0, double *x1);
/* ...whether x0..x1 (along x) at depth z lies within the main's run, `in` metres clear of each mitre */
int   home_block_in_run(const struct HGraph *g, double z, double x0, double x1, double in);
#define BLK_HS_TOWER 4.6f   /* HM9a2a: a horseshoe facet's service tower over its roof (A27's) */
/* HM8b1: one stack of balconies on a face of the main, the same at every storey from the first to the top: its bays i0..i1-1
 * along the main (bay i from x0 + i bay), its extent x0..x1 along x (a slab's, or a carve's mouth), and the ends it turns
 * round onto (bit 0: the main's x0 end wall, bit 1 its x1's; round's corners) */
typedef struct HBlkBalc { float x0, x1; uint8_t i0, i1, corner, unit; } HBlkBalc;
#define BLK_BALC_MAX   64
int   home_block_balconies(const struct HGraph *g, int face, HBlkBalc *out, int max);
const char *home_block_balc_name(int k);
static inline int home_block_balc_carved(int k) { return k == BLKB_INSET || k == BLKB_LOGGIA; }
#define BLK_CORE_MIN   5.6f    /* section 13.5: a core holds a stair and a lift */
#define BLK_DEPTH_MAX  15.0f   /* section 13.5: daylight in a double-loaded corridor */
#define BLK_FRONT_MIN  3.0f    /* the forecourt (section 13.5's front garden) */
#define BLK_BACK_MIN   4.0f    /* behind a block (a megacity's: the houses' 8 m garden is theirs) */
#define BLK_APRON      1.5f    /* HM8c: the paved apron along a block's front (the estates' EST_FRONTAP) */
#define BLK_BAND_H     0.28f   /* a floor band's height, centred on the floor's line */
#define BLK_BAND_OUT   0.05f   /* ...and how far proud */
#define BLK_PIER_W     0.30f   /* a pier of the frame between bays (brick infill), its face proud by BLK_BAND_OUT */
#define BLK_SLAB       0.22f   /* a gallery's, deck's, landing's slab */
#define BLK_UPSTAND    1.05f   /* a gallery's or deck's solid upstand over its slab */
#define BLK_BRUT_FRONT 0.22f   /* HM9a3: a brutalist's upstand (B2, B4) */
#define BLK_BRUT_DRIP  0.04f   /* ...its coping's drip, proud of the front (the coping 0.06 over the upstand) */
#define BLK_COLUMN     0.45f   /* a void deck's columns (square) */
#define BLK_BALC_OUT_APT   1.8f   /* HM8b1, section 13.5: a projecting balcony's reach, apartment blocks */
#define BLK_BALC_OUT_FLATS 2.4f   /* ...flats */
#define BLK_BALC_IN        2.2f   /* ...how far an inset one or a loggia is set in */
#define BLK_BALC_BODY      6.0f   /* ...and the body it leaves behind (both faces' together) */
#define BLK_PIER_SPAN      9.0f   /* HM9a1, section 13.6: piers at most 9 m apart under a slab on pilotis */
#define BLK_CANTILEVER     4.5f   /* ...a slab's end past its last pier at most 4.5 m */
#define BLK_STEP_MAX       3      /* ...a step between neighbouring wings at most 3 storeys */
#define BLK_HEIGHT_DEPTH   6.0f   /* ...a brutalist block at most 6 times as tall as it is deep */
#define BLK_DECK_RUN       60.0f  /* ...a deck slab at most 60 m long */
#define BLK_TERRACE_TOP    6.5f   /* ...a terraced section's depth left at its top storey */
#define BLK_BRUT_STOREYS   20     /* section 13.1: a brutalist block's most */
#define BLK_MAX_STOREYS    26     /* HM9b1: any block's (the user's: a service slab 18-26), the arrays' size */
#define BLK_SVC_MIN        18
static inline int home_block(const struct HGraph *g);
/* the cores' spans along x (unit u's: its middle's coreBays) */
float home_block_core_w(const HBlock *b);
/* which storeys a gallery or deck serves (bit k: the floor of storey k, 1..); 0 for the other access kinds */
uint32_t home_block_decks(const HBlock *b);
/* a floor's height over the unit's ground (the plinth's: storey 0's floor; storey k's) and a storey's height */
float home_block_floor(const struct HGraph *g, int k);
float home_block_storey_h(const struct HGraph *g, int k);
/* HM8a: the names (home_lab, logs) */
const char *home_block_access_name(int a);
const char *home_block_ground_name(int x);
const char *home_block_finish_name(int f);
const char *home_block_plan_name(int p);

typedef struct HGraph {
    uint32_t seed;
    uint8_t  arch, style, region;      /* HOME_*, HS_*, PLAN_REGION_* */
    uint8_t  level;                    /* the proposal accepted: 0 full, 1 without optional parts, 2 plain, 3 the simplest */
    uint8_t  empty;                    /* no house fits: the plot is left a garden */
    float    affluence;                /* plan_affluence of the row (the character layer's sets, HM5) */
    float    lat, lon;                 /* HM6c1: the city's (degrees: the dishes' satellite), set by city_home_row */
    uint32_t road;                     /* HM6c1: the street the row fronts (HomePlot.road: the houses' numbers) */
    int      attempts, repairs;
    float    storeyH, plinth;          /* floor to floor; the ground floor over the garden */
    float    u0;                       /* the row's first plot's u0: x = u - u0 */
    double   ox, oz;                   /* the row's frame (its plots') */
    float    tx, tz, nx, nz;
    int      nunit, nvol, ndoor, nparty, nchim, nbound, ngate, nsite, nbalc, nins;
    HUnit    unit[HG_MAX_UNITS];
    HVol     vol[HG_MAX_VOL];
    HDoor    door[HG_MAX_DOOR];
    HParty   party[HG_MAX_PARTY];
    HChimney chim[HG_MAX_CHIM];
    HBound   bound[HG_MAX_BOUND];
    HGate    gate[HG_MAX_GATE];
    HSite    site[HG_MAX_SITE];
    HBalcony balc[HG_MAX_BALC];
    HBoundSet bset;                    /* HM5e3: the row's boundaries' set */
    uint8_t  back, nb;                 /* HM7b1b: what its rear line faces (HPB_*), its ends against other rows (HomePlot.nb) */
    float    nbFront;                  /* (nb bit 0) the row before's house front: its shared side line runs from there back */
    int      nbgate;
    HBGate   bgate[HG_MAX_BGATE];      /* HM7b1b: the doors and gates behind the front */
    HInsert  ins[HG_MAX_INS];          /* HM5c2: the insertions built */
    uint16_t insPlan[HG_MAX_UNITS];    /* ...and every unit's owner's draw, built or not (bits of HI_*) */
    HLockup  lk;                       /* HM7b3: a lock-up row's make (arch HOME_LOCKUP) */
    HBlock   bk;                       /* HM8a: a block of flats' (arch HOME_APARTMENT, HOME_FLATS) */
} HGraph;
static inline int home_block(const HGraph *g) { return home_arch_block(g->arch); }
/* HM9a3 (S6 as drawn): a point block's shaft t: its outer face's mouth for the pierced screen (its width across the shaft, 0 none:
 * too narrow), from the first floor to SHAFT_MOUTH_TOP under its top, SHAFT_MOUTH_D deep to the stair's glass */
#define SHAFT_MOUTH_SIDE 0.4
#define SHAFT_MOUTH_TOP  0.9
#define SHAFT_MOUTH_D    0.35
static inline double home_block_shaft_mouth(const HGraph *g, const HVol *t) {
    const double w = (double)(t->z1 - t->z0) - 2.0 * SHAFT_MOUTH_SIDE;
    return g->bk.brut && g->bk.form == BRF_POINT && w >= 1.2 ? w : 0.0;
}

/* HM8a: blocks of flats (home_block.c). Storeys by archetype (cap: the most, the suburbs' 10); a run of len metres cut into
 * core sections (plots.c lays a plot a section): how many, their widths into w (whole bays: *bay a bay), 0 where not even
 * the shortest block fits; the plot depth a block wants (its forecourt, body and back, an arm's where it may have one); the
 * builder (home_build_at sends blocks here at any level) and the rules. */
int   home_block_storeys(int arch, uint32_t h, int cap);
/* HM9a1: a brutalist line's form (BRF_*), plinth and storeys (cap: the suburbs'; density: the estate's, 0-1) */
int   home_block_brut_line(uint32_t h, int cap, float density, int *form, int *podium);
const char *home_block_form_name(int f);
int   home_block_piers(const struct HGraph *g, float *xs, int max, float *last);   /* BRF_PILOTIS: the piers along x */
/* HM9a1: whether a deck block has B9's stair towers at its ends (not over a podium: its cores' stairs serve the decks) */
#define home_block_deck_towers(b) ((b)->access == BLKA_DECK && !(b)->podium && !(b)->facet)   /* (HM9a2b: a ring's are its knuckles) */
/* HM9a1: the crown's plant room over sections u0..u1-1 (as tall): x0..x1, z0..z1 on the main's roof; 0 where none fits */
int   home_block_crown(const struct HGraph *g, int u0, int u1, double *x0, double *z0, double *x1, double *z1);
#define BLK_CROWN_H 3.2f   /* the plant room's height under the crown's slab */
float home_block_bay(uint32_t h);   /* a street's or estate row's bay, 2.8-3.3 m */
int   home_block_sections(int arch, int form, int storeys, uint32_t h, double len, float bay, float *w, int max);
float home_block_depth_want(int arch, int form, int podium, int storeys, float bay, uint32_t h, float *front);
/* HM9a2a: a horseshoe's facets round (cx, cz) (world), its mouth toward beta (radians), within rmax: P[k] each facet's plot
 * (its frame, size, chain and the block's fields; the caller's: road, region, style, scheme, court); how many, 0 if none fits */
int   home_block_horseshoe(uint32_t h, int cap, double cx, double cz, double beta, double rmax, HomePlot *P, int max);
/* HM9a2b: A13's ring round (cx, cz) (world), its first side's outer face toward beta (radians): its four sides' plots (a plot a
 * section, side by side; the caller's fields as the horseshoe's), each side's count into ns[4]; how many plots, 0 if none fits */
int   home_block_ring(uint32_t h, int cap, double cx, double cz, double beta, HomePlot *P, int max, int ns[4]);
#define BLK_RS_OVER 2.4f   /* HM9a2b board: a ring's service shafts (A13's, up the outer faces at the cores) over the parapet */
#define BLK_KN_OVER 4.2f   /* HM9a2b: a knuckle tower over its sides' parapet (A13's service towers) */
float home_block_ring_galw(uint32_t chain);   /* HM9a2b: a ring's decks' width (the chain's) */
void  home_block_build(const HomePlot *row, int n, float affluence, int first, HGraph *g, BLog *log);
int   home_block_validate(const HGraph *g, BLog *log);
int   home_block_upkeep(const HGraph *g);   /* HK_* (home_character.c home_upkeep asks) */
/* B4's stair up the front beside core u (BLKA_DIAGONAL): its run along x, x0..x1 */
void  home_block_zigzag(const HGraph *g, int u, float *x0, float *x1);
/* ...and its depth out from the face (snag 2026-12-20): two lanes, the even storeys' flights in the one against the wall,
 * the odd storeys' in the outer, so each flight leaves a landing beside the one that reached it, not over it */
#define BLK_ZIG_GAP 0.04f   /* between the lanes' upstands */
static inline float home_block_zig_out(const HBlock *b) { return 2.0f * b->escW + BLK_ZIG_GAP; }
#define BLK_STAIR_PITCH 0.62f   /* a flight's rise over its run (about 32 degrees) */
/* HM8b2: the regions' kits on blocks (home_block_kit.c; ~/.claude/plans/residential-buildings.md "HM8b2"): a block's kit
 * region (its plan region, Britain's split at 15 E: Central and Eastern Europe east of it), the harness's force (-1: by place),
 * the kits' names (home_lab, city_test --kit, the game's --home-kit) */
enum { BKIT_NW = 0, BKIT_CEE, BKIT_SEU, BKIT_MENA, BKIT_EAS, BKIT_SEA, BKIT_SAS, BKIT_SSA, BKIT_LAT, BKIT_NA, BKIT_COUNT };
int   home_block_kit(const struct HGraph *g);
int   home_block_kit_at(int region, float lat, float lon);   /* HM8c: the same from a place (an estate's ground) */
/* HM8b3: a kit's bin store's make (BST_*); a store's size for n bins (along its front W, deep D, its walls' or roof's height H) */
int   home_block_bin_make(int kit);
void  home_block_bin_size(int make, int n, float *W, float *D, float *H);
const char *home_block_bin_name(int make);
void  home_block_force_kit(int kit);
/* HM9a3: the harness's (home_lab, city_test; one thread): every brutalist block takes these where it can (BLX_*), -1 none */
enum { BLX_SPANDREL = 1, BLX_PLANTED = 2, BLX_FRAMES = 4, BLX_SLOGAN = 8 };
void  home_block_force_extras(int mask);
int   home_block_forced_extras(void);
const char *home_block_kit_name(int kit);
int   home_block_kit_code(const char *code);   /* -1 if none */
/* bay i's flat: its section (returned), the side of its core (0 the low x) and its pair of bays counted out from the core */
int   home_block_flat(const struct HGraph *g, int i, int *side, int *pair);
/* an owner's change to the balcony of face f at storey k over bays i0..i1 (a strip's flat), BKC_*: a corner's turn keeps open */
enum { BKC_NONE = 0, BKC_GLAZED, BKC_BOXED, BKC_CAGED, BKC_GRILLED, BKC_AWNING, BKC_COUNT };
int   home_block_balc_change(const struct HGraph *g, int f, int k, int i0, int i1, int corner);
/* whether bay i's first floor over its shop is the shop's, a neon board across it (East Asia, C10: no window there) */
int   home_block_shop_board(const struct HGraph *g, int i);
/* the kit's instances a section's bay a storey (its budget: home_character.c home_kit_budget) */
float home_block_kit_rate(const struct HGraph *g);
/* the lab's (home_lab --blocks; one thread): while set, the kit counts the flats' own windows it drew for (not French
 * windows), the open ones (on a face with room in front: a cage's or a box's), each draw (none, cage, grille, ornamental
 * grille, box cage, window unit) and each condenser by where it went (a row, a cluster, none for want of room) */
typedef struct HBlockKitStats { long windows, open, wk[6], acRow, acCluster, acLost, frames; } HBlockKitStats;   /* (HM9a3: frames, G1's stacks) */
void  home_block_kit_stats(HBlockKitStats *s);
/* HM8b3: what home_block_lived.c set down (the lab's): parapet streaks, gallery and deck lamps, a void deck's, balconies' (the
 * owners'), letter-box banks and their modules, cores whose bank found no room by the door (or wanted more than eight) */
typedef struct HBlockLivedStats { long streaks, galleryLamps, voidLamps, balcLamps, banks, bankMods, bankNoRoom, bankInside, stores, slogans, sloganNoRoom, planted; } HBlockLivedStats;   /* (HM9a3: G3's slogans, F3's troughs) */
void  home_block_lived_stats(HBlockLivedStats *s);
#define BLK_LANDING     1.15f   /* a landing's length along its flights */

/* HM7b3: lock-ups (home_lockup.c). A region's bay (width, depth) and a leftover's chance of a row; the graph of a lock-up
 * row (its plots plots.c's, arch HOME_LOCKUP); bay u's door colour (H_GARAGE); the row's upkeep (HK_*) */
void  home_lockup_bay(int region, uint32_t h, float *w, float *d);
float home_lockup_chance(int region);
void  home_lockup_build(const HomePlot *row, int n, float affluence, HGraph *g);
int   home_lockup_door_col(const HGraph *g, int u);
int   home_lockup_upkeep(const HGraph *g);
static inline int home_lockup(const HGraph *g) { return g->arch == HOME_LOCKUP; }

/* HM5n2b1: the colonial's cross gable (unit u's: its span, pitch and its rakes' foot, y in the graph's frame), 0 where none is
 * built; a garage wing's door (home_shell.c: its opening; the kit's sectional door in it): its left edge, width and height, 0
 * where the wing has no room for one (the colonial's the kit's sizes, single or double: GARAGE_W1, _W2, GARAGE_H) */
int         home_xgable(const HGraph *g, int u, float *xa, float *xb, float *pitch, float *foot);
int         home_garage_door(const HGraph *g, int vi, double *x0, double *w, double *h);
/* HM5n2c: a triple-decker's street gable closed as a pediment (a front-gabled main at levels 0-1: its knee wall under the level
 * cornice), and unit u's upper flat's door onto deck k of its porch stack (1..: its middle and width; 0 where none) */
static inline int home_td_pediment(const HGraph *g, const HVol *v) {
    return g->style == HS_TRIPLEDECKER && g->level < 2 && v->role <= HV_ROW && v->roof == HR_GABLE && !v->ridgeX;
}
int         home_stack_door(const HGraph *g, int u, int k, float *x, float *w);
/* ...its columns' middles along x (2 or 3), STACK_COL_IN back from its front (the shell's, the walker's) */
int         home_stack_cols(const HGraph *g, const HVol *p, float *x);
/* HM5c2: insertion in's underside and top (y in the graph's frame, the unit's floor at the plinth); a storey's sill and head
 * in it at storey k (0: no room for a window there) */
void        home_insert_span(const HGraph *g, const HInsert *in, float *y0, float *y1);
int         home_insert_window(const HGraph *g, const HInsert *in, int k, float *sill, float *head);
/* the hung insertion over unit u's front door, sheltering it as a canopy would (HM5c2c1: or a stair's landing), or -1 */
int         home_door_insert(const HGraph *g, int u);
/* HM5c2b: insertion in's members (in the row's frame: x along the front, y over the unit's floor's datum, out from in->z) */
int         home_insert_members(const HGraph *g, const HInsert *in, HMember *out, int max);
/* HM5c2c1: whether a stair's door on floor k of unit u stands where a window centred at (x, z) on a wall facing (mx, mz), hw
 * either side of its middle, would be (the window there is the door) */
int         home_insert_door_at(const HGraph *g, int u, int k, float x, float z, float hw, float mx, float mz);
/* ...and stair in's doors: their floors and middles (along its wall); returns the count */
int         home_insert_doors(const HGraph *g, const HInsert *in, int *k, float *x, int max);
/* ...and a stair's flights and landings (the dressing's rails, home_lab): each flight's foot riser x, its foot's height, its
 * risers, a riser's height, the way it rises, its lane (out o0..o1) and whether that lane is the outer one; each landing's
 * x0..x1, floor, out to; a stair tower's head: how far back over the roof it runs (0: none) */
typedef struct HFlight { float xa, ya, h, s, o0, o1; int n, outer; } HFlight;
typedef struct HLanding { float x0, x1, y, d, xFree; } HLanding;
int         home_stair_parts(const HGraph *g, const HInsert *in, HFlight *fl, int *nfl, HLanding *la, int *nla, float *tread);
/* the windows of the wall a member insertion stands against (home_front_windows on the front) that it stands in front of,
 * within the shell's 0.35 m */
int         home_insert_windows_lost(const HGraph *g, const HInsert *in);
/* the windows of unit u's slice of main mi's wall `wall` (HIW_*) as the shell lays them out, in the wall's frame (along it,
 * up: x0, x1, y0, y1, the shell's 0.12 m margin round each); the front's are home_front_windows. Returns the count. */
int         home_wall_windows(const HGraph *g, int mi, int u, int wall, float (*out)[4], int max);
float       home_tower_back(const HGraph *g, const HInsert *in);
/* HM5n3b2: a solid tower (the colonial's breeze-block screen tower, panel 2, and rubble one with a glass room at its head,
 * 3 and 6; the triple-decker's concrete stair-and-screen tower, 6): `face` HIF_SCREEN (cast concrete, a breeze-block screen
 * up its front) or HIF_CONCRETE (rubble to the wall plate, a glass room over it TOWER_LIP proud of its front). Over a pitched
 * roof it rises to a deck TOWER_DECK over the ridge (home_insert_span's y1; its cap's top the deck, TOWER_CAP over it), its
 * head running back TOWER_BACK_P over a street slope; over a flat roof the glass tower's stair head. */
#define TOWER_DECK   0.25f
/* HM10: a solid tower's width (the sheets': colonial 2, 3; triple-decker 6), and the least it is trimmed to */
#define TOWER_W0      2.6f
#define TOWER_W1      3.4f
#define TOWER_W_LEAST 2.4f
#define TOWER_BACK_P 1.20f
#define TOWER_LIP    0.30f   /* (HM10: no longer the rubble room's: home_tower_lip) */
#define TOWER_CAP    0.14f
static inline int home_tower_solid(const HInsert *in) { return in->kind == HI_TOWER && in->face != HIF_GLASS; }
/* ...its head's box over the roof where it runs back over it or stands proud (x0, x1, y0, y1, z0, z1; 0 where none: a glass
 * tower's is HM5c2c1's own) */
int         home_tower_head(const HGraph *g, const HInsert *in, float *x0, float *x1, float *y0, float *y1, float *z0, float *z1);
/* ...the deck on its top over a pitched roof (the tanks'): its rectangle inside the cap and its height (0 where none) */
int         home_tower_deck(const HGraph *g, const HInsert *in, float *x0, float *z0, float *x1, float *z1, float *y);
/* ...a screen tower's recess up its front (along its front a0..a1, ya..yb: the kit's breeze blocks in its mouth), and the
 * rubble one's glass room's foot (the wall plate's band) */
int         home_tower_screen(const HGraph *g, const HInsert *in, float *a0, float *a1, float *ya, float *yb);
float       home_tower_glass_foot(const HGraph *g, const HInsert *in);
/* HM10: the rubble tower as colonial panel 3: its rubble shaft to the top floor's floor, a glass room there (rx0..rx1) on a
 * cast slab `lip` proud of the shaft's front, its roof slab's top `roof`; the stone running on up at one side (sx0..sx1, the
 * tower's depth) as a stack to `top` (its cap over it). 0 where the tower is not a rubble one. */
typedef struct HTowerRubble { float floor, roof, lip, rx0, rx1, sx0, sx1, top; } HTowerRubble;
int         home_tower_rubble(const HGraph *g, const HInsert *in, HTowerRubble *r);
/* ...how far its glass room stands proud of its front (the rubble's; 0 for the others) */
float       home_tower_lip(const HGraph *g, const HInsert *in);
/* ...the cast canopy over its door (x0..x1 along its front, its foot y, out z0..z1; 0 where none) */
int         home_tower_canopy(const HGraph *g, const HInsert *in, float *x0, float *x1, float *y, float *z0, float *z1);
/* HM10b3a: the colonial's designs' towers (HInsert.design; docs/residential-panels-na.md COL2, COL3), at the main's end on
 * its garage wing's side, the outer face COL_EXT_MAX at most past the end wall (hiding the roof's edge there):
 *   2, the breeze tower (its sheet's panel 2): COL2_W_F of the front (COL2_W_MIN-_MAX), COL2_OUT proud, its cap's top COL2_RISE
 *      over the ridge (the board's round 2: a little under it, so that it stands about level with the peak
 *      from the street, forward of the ridge as it is), its head COL2_BACK back over the
 *      slope; a grid of the rosette blocks COL2_ACROSS across in its front from the first floor's sills to COL2_TOP_GAP under
 *      the cap, in whole pairs of rows (the kit's block is two by two), each about COL2_BLOCK (home_tower_screen); no door; a
 *      tall window up its free side over the grid's height (home_col_slit).
 *   3, the stone mass and glass room (panel 3, home_col_stone; the user's front, side and top views and the lab's mock-up,
 *      pmodel_lab --vig colonial3, signed off 2026-12-22): its own house (building_residential.c col3_body): the ground floor
 *      built out COL3_JUT across the main's front under a lean-to (COL3_JUT_P; HWING_JUT), the door in it under the portico;
 *      the front gable's section (COL3_SEC_F of the front, COL3_SEC_MIN-_MAX) at the stone's end built out COL3_SEC from the
 *      ground (HUnit.xgOut), its three windows over the door, the far part's one; the main hipped at its far end, gabled at
 *      the stone's (HVol.hipEnd); a two-storey rear wing at the stone's end (COL3_WING_*), hipped at its back; the garage
 *      set back behind the stack, sloped front and back, its ridge up into the slab (COL3_GARAGE_E its eaves). The old end chimney breast
 *      rebuilt in crazy paving (HW_RUBBLE | HWR_CRAZY) outside the gable wall, COL3_BREAST out, from the section's front to
 *      COL3_STACK_D/2 behind the ridge's line, COL3_BREAST_UP over the eaves, its shoulders weathered up COL3_SHOULDER to
 *      the stack (COL3_STACK_D deep about the ridge's line) and the stack COL3_STACK over the ridge under a cast cap; a cast
 *      slab (COL3_SLAB) at the first floor from COL3_SLAB_SET behind the breast's front out to COL3_SLAB_W past the end wall,
 *      on back behind the breast over the garage's edge; on it the glass room against the breast (COL3_ROOM_W out,
 *      COL3_ROOM_SET back from its front to COL3_ROOM_BACK short of its back): its front glazed to COL3_ROOM_EAVES under the
 *      eaves, its outer side glazed rising at COL3_ROOM_P over COL3_ROOM_K of its depth then level, its roof a slope up
 *      from the front and level behind; the box room behind it against the gable (COL3_BOX_*: COL3_BOX_GAP behind the
 *      room, flat under a thin slab, a window on its outer face); a header tank on the cap, the plant on the main's roof
 *      and the pipes (the dressing's). */
#define COL_EXT_MAX   0.55f
#define COL2_W_F      0.27f
#define COL2_W_MIN    2.6f
#define COL2_W_MAX    3.6f
#define COL2_OUT      1.2f
#define COL2_RISE     -0.3f
#define COL2_BACK     1.8f
#define COL2_BLOCK    0.5f
#define COL2_ACROSS   4
#define COL2_UP       12
#define COL2_TOP_GAP  0.3f
#define COL2_SLIT_W   0.45f
#define COL3_JUT      1.0f
#define COL3_JUT_P    25.0f
#define COL3_SEC      0.3f
#define COL3_SEC_F    0.68f
#define COL3_SEC_MIN  5.4f
#define COL3_SEC_MAX  8.0f
#define COL3_FAR_MIN  2.6f
#define COL3_BREAST   1.4f
#define COL3_BREAST_UP 0.25f
#define COL3_SHOULDER 1.35f
#define COL3_STACK    1.4f
#define COL3_STACK_D  2.0f
#define COL3_CAP      0.15f
#define COL3_SLAB     0.3f
#define COL3_SLAB_SET 1.3f
#define COL3_SLAB_W   3.1f
#define COL3_ROOM_W   1.5f
#define COL3_ROOM_SET 1.5f
#define COL3_ROOM_BACK 0.4f
#define COL3_ROOM_EAVES 0.25f
#define COL3_ROOM_P   32.0f
#define COL3_ROOM_K   0.62f
#define COL3_BOX_W    2.8f
#define COL3_BOX_GAP  1.2f
#define COL3_BOX_D    3.4f
#define COL3_BOX_H    2.5f
#define COL3_GARAGE_P 10.0f   /* its roof's least pitch (its ridge run up into the slab sets it: 10-20) */
#define COL3_GARAGE_E 2.55f
#define COL3_GARAGE_IN 0.15f   /* its ridge up into the slab over it (half the slab) */
#define COL3_WING_F   0.46f
#define COL3_WING_MIN 3.6f
#define COL3_WING_MAX 5.0f
#define COL3_WING_D   5.4f
#define COL3_KIT      40      /* the kit instances its plant adds over a unit's budget (tanks, stand, pipe runs, lights: about 60) */
#define COL3_DEPTH_F  0.75f   /* the main no deeper than this of its width (the mock-up's 7.2 m on 10) */
typedef struct HColStone {
    float out;                /* the stone's side: +1 the main's x1 end, -1 its x0 */
    float xw, xb;             /* the main's end wall; the breast's outer face (COL3_BREAST past it) */
    float zf, zb, zs;         /* the breast's front (the section's), its back (the stack's), the stack's front */
    float yb, ys;             /* the breast's top in front of the stack, its shoulders' top at the stack */
    float top, cap;           /* the stack's top, its cap's */
    float floor, foot;        /* the slab's top (the rooms' floor: the first floor's), its foot */
    float sx, sz0, sz1;       /* the slab's outer edge (x), its front and its back (z) */
    float rx, rz0, rz1;       /* the glass room: its outer face (x; its inner the breast's), its front glass, its back wall */
    float ye, yt, zk;         /* ...its front glass's top, its roof's level top, where the slope meets that (z) */
    float bx, bz0, bz1, by;   /* the box room: its outer face (x; its inner the end wall), its front, its back, its walls' top */
    int   wing;               /* the garage the slab reaches over (its volume) */
} HColStone;
int         home_col_stone(const HGraph *g, const HInsert *in, HColStone *s);
/* HM10b3b1: the colonial's design 4, the sunroom (its sheet's panel 4, seen from the house's left; the lab's mock-up,
 * pmodel_lab --vig colonial4, signed off 2026-12-22; docs/residential-panels-na.md COL4): a glazed room at the first floor
 * across the main's end away from the garage (home_col_sun_side), from COL4_PAST past the end wall to COL4_DOOR short of the
 * door's middle (clear of the portico), COL4_OUT proud of the front and back COL4_BACK behind it; a cast slab under it
 * (COL4_SLAB, its foot clear of the ground floor's windows) rising COL4_UP round the glass as its upstand; full-height glass
 * COL4_INSET in from the slab's edge up to COL4_GLASS under the eaves, dark steel mullions (COL4_BAYS across the front,
 * COL4_SIDE down the side) and a rail at three quarters; its back and inner end walls; a cast band (COL4_BAND) over it
 * COL4_BAND_OUT past the slab, a cast box (COL4_BOX_L by COL4_BOX_H) on its inner end over the front gable's rake, a low
 * hipped roof (COL4_ROOF_P) behind the band, a cast stack box at the room's back outer corner (COL4_STK_*); the ground
 * floor's corner under it clad in precast panels (COL4_PIER along the front and the end wall); the main hipped at the
 * room's end (HVol.hipEnd), its front gable and portico kept. [K] a steel tank on its stand on the ridge between two
 * aerials, its pipes into the roof; downlights under the slab's reach (col4_dress). */
#define COL4_PAST     1.6f
#define COL4_DOOR     1.85f
#define COL4_OUT      1.7f
#define COL4_BACK     3.5f
#define COL4_SLAB     0.45f
#define COL4_UP       0.25f
#define COL4_INSET    0.15f
#define COL4_GLASS    0.1f
#define COL4_BAYS     6
#define COL4_SIDE     4
#define COL4_BAND     0.75f
#define COL4_BAND_OUT 0.25f
#define COL4_BOX_L    1.1f
#define COL4_BOX_H    0.6f
#define COL4_BOX_GAP  0.2f    /* the box's back short of the main's front (the gable's rake behind it) */
#define COL4_ROOF_P   30.0f
#define COL4_ROOF_IN  0.3f    /* the hipped roof's foot down in the band */
#define COL4_STK_IN   0.5f    /* the stack box: in from the room's outer face, */
#define COL4_STK_W    1.8f    /* ...across, */
#define COL4_STK_D    1.3f    /* ...deep, */
#define COL4_STK_BACK 0.3f    /* ...in from the room's back, */
#define COL4_STK_UP   1.6f    /* ...its top over the band's */
#define COL4_PIER     1.25f
#define COL4_PIER_T   0.1f
#define COL4_KIT      30      /* the kit instances its dressing adds over a unit's budget (tank, stand, aerials, lights, pipes) */
typedef struct HColSun {
    float out;                /* the room's side: +1 the main's x1 end, -1 its x0 */
    float xw, xo, xi;         /* the main's end wall; the room's outer face (the slab's edge) and its inner end */
    float zf, zb;             /* its front (the slab's edge) and its back */
    float foot, floor, yg;    /* the slab's foot, the first floor, the slab's top round the glass (the glass's foot) */
    float yt, bt;             /* the glass's head (the band's foot) and the band's top */
    float xg, zg;             /* the glass's planes: the outer side's (x) and the front's (z) */
    float rx;                 /* the hipped roof's inner end (the box's outer end) */
    float sx0, sx1, sz0, sz1, sy1;   /* the stack box (its foot the roof's, bt - COL4_ROOF_IN) */
    float px, pz;             /* the corner's cladding: along the front to px, back along the end wall to pz */
} HColSun;
int         home_col_sun(const HGraph *g, const HInsert *in, HColSun *s);
int         home_col_sun_u(const HGraph *g, int u, HColSun *s);
/* ...the end of the main its room stands at (+1 x1, -1 x0): away from the unit's car wing, else by its seed */
int         home_col_sun_side(const HGraph *g, int mi, int u);
/* HM10b3b2: the colonial's design 5, the arch (its sheet's panel 5; the lab's mock-up, pmodel_lab --vig colonial5, signed
 * off 2026-12-22; docs/residential-panels-na.md COL5): the main's middle rebuilt as a frame of dressed stone (house_ashlar,
 * HWS_ASHLAR; the user's pick at the board) COL5_W_F of the front across
 * (COL5_W_MIN-_MAX), centred on the door, COL5_OUT proud: two piers either side of a round-headed opening (COL5_R_F of the
 * frame's half-width its radius, its crown COL5_CROWN over the eaves), a gable over it from COL5_FOOT over the roof at the
 * eaves' edge (the mock-up's eaves, its roof's height at its overhang; the game's main's at its wall plate) at COL5_PITCH to its apex (lowered to keep its coping's top COL5_OVER at most over the ridge, no lower than COL5_PITCH_MIN),
 * a coping (COL5_COPE) on its rakes, the cross roof behind them back into the main's slope; a slit near the apex and one
 * up the pier away from the wing, a lantern on each pier. In the opening the two-storey glazed entrance, its glass out past
 * the eaves (the main's overhang and COL5_GLASS_IN): the double door (HK_DDOOR_W) to the box's foot between glazing, the cast
 * box across it at the first floor (COL5_BOX_DOWN under it to COL5_BOX_UP over it, COL5_BOX_OUT out) with a downlight
 * under it, the arched window over it in black steel; a landing up into the reveal and steps; low cast walls in the front
 * yard either side (a breeze band in the one on the wing's side). The garage converted (the user's call): a wing COL5_WING_W
 * wide at the main's end, COL5_WING_SET back, a storey of rooms (HWING_ROOM, flat) to the first floor, a breeze screen over
 * glass across its front and a tall window down its outer side; a cast band (COL5_BAND) at its roof, a balcony on it
 * behind a short rail of breeze blocks (a cast kerb, the blocks, a cast coping: COL5_RAIL_*) along the front and back down
 * the outer side; the upper storey COL5_INSET behind the wing's front across its width, to COL5_UP over the main's eaves
 * under a cast parapet slab (COL5_PARA), its front a breeze screen over glass, its outer side breeze; a glazed door from
 * the main's first floor onto the balcony in its end wall (COL5_BDOOR_*); the car on the drive. The main hipped, no front
 * gable, no portico, no chimneys, as deep as the cross roof needs to meet its street slope short of the ridge
 * (home_col5_depth: about the mock-up's 12 m by 9, its ridge about 3 m long for the plant box). [K] a plant box on the
 * ridge, a Yagi aerial; two solar panels on the upper storey's roof;
 * three pipes from the box down the hip on the wing's side and the end wall into the balcony's floor (col5_dress). */
#define COL5_W_F       0.42f
#define COL5_W_MIN     3.8f
#define COL5_W_MAX     5.6f
#define COL5_R_F       0.6f
#define COL5_OUT       1.5f
#define COL5_CROWN     0.6f
#define COL5_FOOT      0.2f
#define COL5_PITCH     50.0f
#define COL5_PITCH_MIN 40.0f
#define COL5_OVER      0.3f    /* (the coping's top over the ridge at most: tower_top's) */
#define COL5_COPE      0.16f   /* the coping's thickness, square to the rake */
#define COL5_COPE_OUT  0.08f   /* the coping out past the frame's faces */
#define COL5_ROOF_T    0.12f   /* the cross roof's covering over the rakes */
#define COL5_ROOF_DOWN 0.1f    /* ...its foot under the main's slope */
#define COL5_UNDER_RIDGE 0.02f /* ...its ridge under the main's at the apex */
#define COL5_GLASS_IN  0.2f
#define COL5_BOX_DOWN  0.3f
#define COL5_BOX_UP    0.6f
#define COL5_BOX_SHORT 0.3f    /* the box's front short of the frame's */
#define COL5_BAR_UNDER 0.6f    /* the side glazing's transom under the box */
#define COL5_SLIT_W    0.22f   /* the apex's slit */
#define COL5_PSLIT_W   0.25f   /* the pier's */
#define COL5_LAND      0.4f    /* the landing out past the frame's front */
#define COL5_WALL_H    0.9f    /* the low walls: the block on the far side, */
#define COL5_WALL_W    0.95f
#define COL5_WALL_IN   0.4f    /* ...its back off the front wall, */
#define COL5_WALL_PAST 1.0f    /* ...its front past the frame's, */
#define COL5_EWALL_H   0.85f   /* the one on the wing's side, */
#define COL5_EWALL_L   3.25f
#define COL5_EWALL_D   0.7f
#define COL5_EWALL_OUT 0.9f    /* ...its back out from the front wall */
#define COL5_MAIN_MIN  9.0f    /* the least main: the frame and a window bay each side */
#define COL5_DOOR_W    1.3f    /* the double door (the kit's HK_DDOOR_W) */
#define COL5_WING_W    2.0f
#define COL5_WING_SET  0.8f
#define COL5_WING_BACK 1.0f    /* its back short of the main's */
#define COL5_WING_MIN  5.0f    /* its least depth (a wing's, the rear garden's repair) */
#define COL5_BAND      0.3f
#define COL5_BAND_OUT  0.05f
#define COL5_RAIL_K    0.15f
#define COL5_RAIL_B    0.7f
#define COL5_RAIL_C    0.15f
#define COL5_RAIL_D    0.2f    /* its kerb's back behind the wing's front (the balcony door's front edge) */
#define COL5_INSET     1.4f
#define COL5_UP        0.6f
#define COL5_PARA      0.3f
#define COL5_BDOOR_W   0.8f
#define COL5_BDOOR_H   2.2f
#define COL5_KIT       40      /* the kit instances its dressing adds over a unit's budget (box, aerial, solar, pipes, lights) */
typedef struct HColArch {
    float sd;                 /* the wing's side: +1 the main's x1 end, -1 its x0 */
    float cx, fh, R;          /* the frame's middle, half-width, the arch's radius */
    float z0, zf, ze;         /* the main's front, the frame's front, the entrance's glass */
    float S, crown;           /* the springing and the crown */
    float Ef, A, t;           /* the gable's foot (its rakes at the frame's sides), its apex, tan of its pitch */
    float pitch;              /* (degrees) */
    float floor, yb, yt, bo;  /* the first floor; the box's foot and top, its reach out from the glass */
    float dw, dh;             /* the door's width and height (from the plinth to the box's foot) */
    float ridge, zr;          /* the main's ridge; where the cross roof's ridge meets its front slope */
    int   wing;               /* the converted wing's volume, or -1 */
    float xw, xo;             /* the main's end wall (the wing's inner side) and the wing's outer face */
    float wz0, wz1;           /* the wing's front and back */
    float gt;                 /* its band's top (the balcony's floor) */
    float uz, ut;             /* the upper storey's front, its roof's top (the parapet slab's foot) */
    float dz0, dz1;           /* the balcony door along the end wall */
    float sz0, sz1;           /* the upper storey's outer side's screen along z (sz1 <= sz0: none) */
    float tz0, tz1;           /* the wing's tall window down its outer side (tz1 <= tz0: none) */
    float ea, eL, ez0;        /* the low wall on the wing's side: from x ea, eL along (towards the wing; 0 none), its front */
    float bx0, bw;            /* ...its breeze band's recess (its lower x, its width; 0 none) */
} HColArch;
int         home_col_arch(const HGraph *g, const HInsert *in, HColArch *a);
int         home_col_arch_u(const HGraph *g, int u, HColArch *a);
/* ...the unit's converted wing (design 5's HWING_ROOM at the main's end), or -1 */
int         home_col_arch_wing(const HGraph *g, int u);
/* ...the main's depth its frame needs on a main W wide at its pitch and overhang: its cross roof meets the street slope short
 * of the ridge (home_col_arch's test) */
float       home_col5_depth(float W, float pitch, float overhang);
/* HM10b3b3: the colonial's design 6, the pylons and the service tower (its sheet's panel 6; the lab's mock-up, pmodel_lab --vig
 * colonial6, signed off 2026-12-22; docs/residential-panels-na.md COL6). Along the main's front from its far end (u 0) to the
 * tower's end (u W, the garage's): the tower's inner face at COL6_TW_F of the front from that end (the fifth bay behind it),
 * its outer face past the end wall by the verge's reach (col_ext: the gable's verge there stops inside it). The tower in three
 * (the user at the board, round 3, 2026-12-22: the one big tower far too big): the front part its inner COL6_FR_F, COL6_OUT
 * proud from the ground, its front's top COL6_FR_UP over the eaves, its top rising back from there at the roof's pitch (just
 * over the roof) to the ridge's height; there, set back behind it, the slim shaft the outer part, COL6_SH_D deep, from the
 * ground to COL6_OVER over the ridge under a cast cap (COL6_CAP, COL6_CAP_OUT out round it), past the end wall over the
 * garage's roof; behind the shaft and past it over the garage the secondary tower (COL6_ST_*), only as high as the dormers'
 * tops. Two lit slits up the front part's side towards the garage, before the wall. Two tapered cast pylons (COL6_PY_*), their middles
 * COL6_PZ out: one COL6_PY_FAR in from the far end, one on the bays' boundary three of five from it (between the first floor's
 * windows); on each its cast beam, square ended COL6_BM_PAST past the pylon's head and rising back to the wall, its top under
 * the first floor's sills (the far one COL6_BM_FAR square, the door's COL6_BM_DOOR). A lean-to of frosted glass the front's
 * whole length, from the far beam to the tower's inner face (the beams standing up through it), on a steel front beam, a wall
 * plate and rafters, an edge rafter along the tower's face (the user at the board, 2026-12-22: no gable over the door; the
 * canopy runs the length, the door under it); downlights under it. A raised terrace (the plinth's height) from the far end to
 * the tower, COL6_TER out, a low wall along its front between the pylons' feet and on to the tower; its open end at the tower,
 * the steps up onto it from the tower's end in front of the tower (COL6_TREAD a tread), the door's path to their foot. The
 * door in the middle between the door's beam and the tower (about 0.71 of the front),
 * a fanlight and iron lanterns either side; four windows up and three down west of it (the house's, the tower hiding the fifth
 * bay); two gabled dormers; side-gabled, its roof sloping front to back only (the board, round 3), no front gable, no portico,
 * no chimneys. [K] a steel tank on the cap, four pipes from it out over the shaft's outer edge and down its outer face, before
 * the secondary tower, into the garage's roof (col6_dress). */
#define COL6_TW_F      0.2f
#define COL6_FR_F      0.55f     /* the front part's share of the tower's width (its inner part; the shaft the rest) */
#define COL6_OUT       1.2f      /* the front part proud of the front */
#define COL6_FR_UP     0.2f      /* ...its front's top over the eaves */
#define COL6_OVER      1.0f      /* the shaft's top over the ridge */
#define COL6_CAP       0.18f
#define COL6_CAP_OUT   0.08f
#define COL6_SH_D      1.8f      /* the shaft's depth (its back at most the ridge's line) */
#define COL6_ST_W      1.0f      /* the secondary tower: past the shaft's outer face, */
#define COL6_ST_IN     0.6f      /* ...its front behind the shaft's (the pipes down between), */
#define COL6_ST_D      1.8f      /* ...deep */
#define COL6_DM_IN     0.8f      /* the gabled dormers' (home_character.c): up the slope from its eaves, */
#define COL6_DM_TALL   1.75f     /* ...tall: the secondary tower's top level with theirs */
#define COL6_SLIT_W    0.28f
#define COL6_PZ        2.6f
#define COL6_PY_FAR    0.45f
#define COL6_PY_X0     0.65f     /* the pylons' half sizes: at the foot across and deep, */
#define COL6_PY_Z0     0.6f
#define COL6_PY_X1     0.42f     /* ...at the head */
#define COL6_PY_Z1     0.4f
#define COL6_PY_DOWN   0.4f      /* their heads under the first floor */
#define COL6_BM_PAST   0.3f
#define COL6_BM_FAR    0.5f
#define COL6_BM_DOOR   0.6f
#define COL6_BM_WALL   0.45f     /* the beams' middles over the first floor at the wall */
#define COL6_LT_FRONT  0.45f     /* the lean-to's front past the pylons' middles */
#define COL6_TER       2.9f
#define COL6_WALL_H    0.5f      /* the low wall over the terrace */
#define COL6_WALL_T    0.3f
#define COL6_TREAD     0.3f      /* the steps' treads */
#define COL6_MAIN_MIN  10.4f     /* the least main: five bays, the lean-to's stretch before the door wide enough for it and its lanterns */
#define COL6_KIT       40        /* the kit instances its dressing adds over a unit's budget (tank, pipes, cabinet, panes, lights) */
typedef struct HColPylon {
    float sd;                 /* the tower's end: +1 the main's x1, -1 its x0 */
    float xf, xe;             /* the main's far end and the tower's end (its end wall) */
    float W;                  /* the main's front */
    float z0;                 /* its front */
    float xi, xs, xo;         /* the tower's inner face, the shaft's inner face (the front part between), its outer face */
    float tzf;                /* the front part's front */
    float fy, tp;             /* ...its front's top, its top's rise a metre back (the roof's pitch) */
    float zs, tzb;            /* the shaft's front (the front part's top meets it) and back */
    float top;                /* the shaft's top (the cap's foot) */
    float qx1, qz0, qz1, qtop;   /* the secondary tower: from the end wall to qx1, its front and back, its top */
    float F, eaves, ridge;    /* the first floor, the main's eaves and ridge */
    float ph;                 /* the pylons' heads */
    float pz;                 /* their middles' z */
    float px[2];              /* their middles along x: [0] the far one, [1] the door's */
    float bz;                 /* the beams' fronts */
    float fb0, fb1;           /* the far beam's top at its front and at the wall */
    float db0, db1;           /* the door's beam's top at its front and at the wall */
    float la, lb;             /* the lean-to: from the far beam's inner face, to the tower's inner face (along x) */
    float na;                 /* ...its stretch before the door from the door's beam's outer face (to lb) */
    float gz;                 /* its front */
    float lf, lw;             /* its front beam's middle and its wall plate's */
    float dx;                 /* the door */
    float ta, tb, tz;         /* the terrace: from the far end, to the tower, its front */
    float wa, wb, wc, wd;     /* the low wall: between the pylons' feet, from the door's pylon's to the tower */
    float sh, sf, sz0, sz1;   /* the steps: their head (the tower's inner face), their foot, across */
    int   nr;                 /* ...their risers */
    float gx0, gx1, gz0;      /* the porch's ground (the yards keep off it): along x, its front */
} HColPylon;
int         home_col_pylon(const HGraph *g, const HInsert *in, HColPylon *p);
/* ...its door from the main's far end on a front W long: in the middle between the door's beam and the tower */
static inline float home_col6_door(float W) { return 0.5f * (0.6f * W + 0.5f * COL6_BM_DOOR + (1.0f - COL6_TW_F) * W); }
int         home_col_pylon_u(const HGraph *g, int u, HColPylon *p);
/* ...its steps from the main m, the tower's end sd and the plinth, before the tower is placed (lay_site's door path runs to
 * their foot): their head and foot along x, across z */
void        home_col6_steps(const HVol *m, float sd, float plinth, float *head, float *foot, float *z0, float *z1, int *nr);
/* HM10b4a1: the craftsman's design 2, the added storey (its sheet's panel 2; the lab's mock-up, pmodel_lab --vig craftsman2,
 * the board 2JTLhkRbJypXNUEsm3cTjx answered 2026-12-23; docs/residential-panels-na.md CR2). Its own house (building_residential.c):
 * a storey and a half, the front gable kept on CR2_GABLE_F of the front at one end (its main narrowed), the rest rebuilt as a
 * block in precast panels (HWING_CRFRONT under the box, a storey to the box's soffit; HWING_CRBLOCK behind it, two storeys,
 * its low roof (CR2_HIP_P) gabled against the box's back and hipped at the house's), the veranda across the whole front under
 * its lean-to, the door in the gable's front by the block (CR2_DOOR_IN), no chimney; a front CR2_W_MIN across at least, a
 * front yard CR2_YARD deep for the veranda (its lot CR2_LOT0-1). The box (an HI_BOX of design 2: home_cr_add) CR2_BOX_F of
 * the front at the block's end, from CR2_OUT proud of the front over the veranda's roof back to CR2_BACK behind it: its band
 * (CR2_BAND) from its soffit, CR2_SOFFIT over the veranda's roof at the wall and CR2_OVER_E over the gable's eaves, to the
 * sill; its glass CR2_WIN_H tall, set CR2_GLASS_SET in, a timber louvre panel over it CR2_LOUVRE across from the inner wall
 * (CR2_FRAME), a mullion (CR2_MULLION), the corner window round the outer corner and CR2_RETURN back down the side, dark
 * steel bars (three lights, two down the side, a transom CR2_TRANSOM under the head); its head band (CR2_HEAD) and roof
 * slab (CR2_SLAB) out CR2_SLAB_OV (CR2_SLAB_BACK at the back). The deck on the gable's roof beside it: a boarded base from
 * the eaves to its timber floor CR2_DECK_UP over the apex, CR2_DECK_IN in from the gable's outer wall, CR2_DECK_Z0-Z1 behind
 * the front. [K] (cr2_dress) the louvres, downlights under the box's soffit, a sliding glass hatch in the deck's floor
 * (CR2_HATCH_IN from the box) over a stair up from the attic, a steel rail round its open sides, the solar awning over it
 * (CR2_AWN_H); two steel tanks and an aerial on the box's roof, a big pipe from the tanks down the block's outer side behind
 * the box, forward under it and down to the ground, a meter on the wall beside it. */
#define CR2_GABLE_F   0.64f
#define CR2_BOX_F     0.43f
#define CR2_W_MIN     8.0f
#define CR2_YARD      2.0f
#define CR2_LOT0      10.5f
#define CR2_LOT1      13.0f
#define CR2_DOOR_IN   0.35f
#define CR2_OUT       1.3f
#define CR2_BACK      3.5f
#define CR2_SOFFIT    0.25f
#define CR2_OVER_E    0.2f
#define CR2_BAND      0.7f
#define CR2_WIN_H     2.0f
#define CR2_GLASS_SET 0.1f
#define CR2_FRAME     0.25f
#define CR2_LOUVRE    1.4f
#define CR2_MULLION   0.3f
#define CR2_RETURN    2.2f
#define CR2_TRANSOM   0.45f
#define CR2_HEAD      0.3f
#define CR2_SLAB      0.35f
#define CR2_SLAB_OV   0.35f
#define CR2_SLAB_BACK 0.2f
#define CR2_HIP_P     15.0f
#define CR2_HIP_OV    0.4f
#define CR2_DECK_IN   0.3f
#define CR2_DECK_Z0   0.7f
#define CR2_DECK_Z1   3.3f
#define CR2_DECK_UP   0.25f
#define CR2_HATCH_IN  1.0f
#define CR2_AWN_H     2.45f
#define CR2_KIT       60        /* the kit instances its dressing adds over a unit's budget (awning, rails, hatch, louvres, lights,
                                   tanks, aerial, pipe, meter: 221-264 on its houses in the lab) */
/* the box's soffit over the gable's eaves E and the veranda's top at the wall vt */
static inline float home_cr2_soffit(float E, float vt) { return fmaxf(vt + CR2_SOFFIT, E + CR2_OVER_E); }
typedef struct HCrAdd {
    float o;                  /* the block's end: +1 the gable's x1, -1 its x0 */
    float W;                  /* the whole front (the gable's and the block's) */
    float xg, xf, xe, xi;     /* the gable's end wall at the block; its far end wall; the block's (and the box's) outer face; the
                                 box's inner face, over the gable's roof */
    float z0, zf, zb;         /* the front wall; the box's front and back */
    float E, apex;            /* the gable's eaves and apex */
    float bs, sill, head, top, slab;   /* the box: its soffit, its sill, the glass's head, its top (the slab's foot), the slab's top */
    float xl, xm;             /* the louvre panel's outer edge, the mullion's outer edge (from the inner wall's face out) */
    float zr;                 /* the side glass's back end (CR2_RETURN behind the box's front) */
    float dxo, dzf, dzb, dk;  /* the deck: its outer side (its inner the box's xi), front and back, its floor */
    int   front, block, porch;   /* the block's two parts (HWING_CRFRONT, HWING_CRBLOCK) and the veranda */
} HCrAdd;
int         home_cr_add(const HGraph *g, const HInsert *in, HCrAdd *a);
int         home_cr_add_u(const HGraph *g, int u, HCrAdd *a);
/* ...the block's end of unit u's main (+1 its x1, -1 its x0), 0 none */
int         home_cr2_side(const HGraph *g, int u);
/* ...its precast panels' colour (H_CONCRETE's pale cream, buff, warm and cool greys, | HWC_PRECAST): the box's and the block's */
uint8_t     home_cr2_precast(const HGraph *g, int u);
/* HM10b4a2: the craftsman's design 6, the cantilever and the service column (its sheet's panel 6; the lab's mock-up, pmodel_lab
 * --vig craftsman6, the board 2JTLhkRbJypXNUEsm3cTjx answered 2026-12-23; docs/residential-panels-na.md CR6). Its own house
 * (building_residential.c): two full storeys whatever its plot's, its main CR6_W_MIN-MAX across: the ground storey in the house's
 * boards over the raised rubble basement, the upper storey brick all round (home_shell.c cr6_upper), a flat roof without a
 * parapet under a precast eave slab (CR6_EAVE_T thick from CR6_EAVE_DOWN under the eaves) out CR6_EAVE round the front, the
 * far end and the back, flush at the box's end, on knee braces; no chimney. The veranda across the whole front, CR6_VER0-1
 * deep, its lean-to from the far end to the box's inner face, a pier under the box, the door under the box CR6_DOOR_IN in from
 * its inner face. The annexe (a garage wing two storeys tall, home_cr6_annexe) CR6_ANX_GAP off the end wall at the box's end,
 * set back CR6_ANX_SET, CR6_ANX_W wide, CR6_ANX_D deep at least, its upper floor CR6_ANX_DROP under the house's first floor and
 * its eaves CR6_ANX_UP over that, front-gabled at CR6_ANX_P (overhang CR6_ANX_OV), the garage's door under a lean-to canopy,
 * a glazed door over it onto a balcony CR6_BALC_OUT out on brackets; the house with it on its own lot (CR6_LOT0-1). The box (an
 * HI_BOX of design 6: home_cr6) CR6_BOX_F of the front at the annexe's end, CR6_BOX_PROUD past the end wall, from the veranda's
 * front less CR6_BOX_IN back CR6_BACK behind the front: its soffit CR6_SOFFIT over the veranda's eaves (its beam), a solid
 * parapet to its sill CR6_SILL over the first floor, the glass to CR6_HEAD_UP over the eaves from a solid CR6_FRAME_IN at its
 * inner end across the front (CR6_LIGHTS) and round the outer corner CR6_RETURN back (two), a transom CR6_TRANSOM under the
 * head, the head band (CR6_HEAD) and the roof slab (CR6_SLAB) out CR6_SLAB_OV (CR6_SLAB_BACK at the back). On the roof (cr6
 * dressing and the shell's add_cr6): the timber deck CR6_DECK_IN in from the far end to CR6_DECK_GAP short of the box,
 * CR6_DECK_Z0-Z1 behind the front, its strip behind the box to the stair head; a steel rail along its front and far side, the
 * solar awning over it (CR6_AWN_H); the stair head (CR6_HEAD_W square, CR6_HEAD_Z0-Z1 behind the front at the box's end, TOWER_
 * HEAD over the deck: CR6_HEAD_H), its door out onto the deck (CR6_HEAD_DZ behind the front) under a bulkhead, [K] two steel
 * tanks on it; the service column in the gap behind the box: a steel vessel on a cone (CR6_VES_R, its middle CR6_VES_X off the
 * end wall and CR6_VES_Z behind the front, from CR6_VES_Y0 over the first floor to CR6_VES_UP over the box's slab), three big
 * pipes from the tanks down the end wall to the ground, a cabinet and a meter on the wall. */
#define CR6_W_MIN     9.0f
#define CR6_W_MAX     11.0f
#define CR6_LOT0      17.5f
#define CR6_LOT1      20.0f
#define CR6_DEPTH_MIN 7.0f      /* the main deep enough for the deck and the stair head behind it */
#define CR6_EAVE      0.9f
#define CR6_EAVE_T    0.35f
#define CR6_EAVE_DOWN 0.10f
#define CR6_VER0      2.4f
#define CR6_VER1      2.9f
#define CR6_DOOR_IN   0.6f
#define CR6_PIER_IN   1.6f      /* the pier under the box, in from its inner face (moved past the steps where they meet) */
#define CR6_BOX_F     0.46f
#define CR6_BOX_PROUD 0.05f
#define CR6_BOX_IN    0.10f
#define CR6_BACK      3.0f
#define CR6_SOFFIT    0.15f
#define CR6_SILL      1.3f
#define CR6_HEAD_UP   0.2f
#define CR6_FRAME_IN  1.1f
#define CR6_LIGHTS    4
#define CR6_RETURN    2.2f
#define CR6_TRANSOM   0.45f
#define CR6_GLASS_SET 0.1f
#define CR6_HEAD      0.3f
#define CR6_SLAB      0.35f
#define CR6_SLAB_OV   0.4f
#define CR6_SLAB_BACK 0.2f
#define CR6_DECK_IN   0.8f
#define CR6_DECK_GAP  0.2f
#define CR6_DECK_Z0   1.1f
#define CR6_DECK_Z1   5.2f
#define CR6_DECK_T    0.12f
#define CR6_AWN_H     2.45f
#define CR6_HEAD_W    2.6f
#define CR6_HEAD_Z0   3.2f
#define CR6_HEAD_Z1   5.8f
#define CR6_HEAD_H    2.6f      /* (TOWER_HEAD) */
#define CR6_HEAD_DZ   4.5f
#define CR6_VES_R     0.42f
#define CR6_VES_X     0.55f
#define CR6_VES_Z     3.9f
#define CR6_VES_Y0    1.0f
#define CR6_VES_UP    0.6f
#define CR6_ANX_GAP   1.1f
#define CR6_ANX_SET   4.4f
#define CR6_ANX_W     3.6f
#define CR6_ANX_D     5.5f
#define CR6_ANX_DROP  0.5f
#define CR6_ANX_UP    2.6f
#define CR6_ANX_P     25.0f
#define CR6_ANX_OV    0.4f
#define CR6_BALC_OUT  1.1f
#define CR6_BALC_T    0.2f
#define CR6_BDOOR_IN  0.8f      /* the balcony's door in from the annexe's sides */
#define CR6_BDOOR_H   2.2f
#define CR6_CANOPY_OUT 0.8f
#define CR6_KIT       90        /* the kit instances its dressing adds over a unit's budget (awning, rails, braces, lights, tanks,
                                   vessel, pipes, cabinet, meter, the stair head's door and bulkhead, the annexe's balcony) */
typedef struct HCr6 {
    float o;                    /* the box's (and the annexe's) end: +1 the main's x1, -1 its x0 */
    float W;                    /* the main's front */
    float xf, xe;               /* the main's far end wall; its end wall at the box */
    float xi, xo;               /* the box's inner face; its outer face (CR6_BOX_PROUD past the end wall) */
    float z0, zf, zb;           /* the front wall; the box's front and back */
    float P, F, E, rt;          /* the plinth, the first floor, the eaves; the roof's top (the eave slab's) */
    float pe, pz;               /* the veranda's eaves and its front */
    float bs, sill, head, top, slab;   /* the box: its soffit, its sill, the glass's head, its top (the slab's foot), the slab's top */
    float xw, zr;               /* the glass's inner end (CR6_FRAME_IN from the box's inner face); the side glass's back end */
    float dk;                   /* the deck's floor */
    float dxo, dxi, dzf, dzb;   /* the deck: its far side, its side by the box, its front and back */
    float kxi, kz0, kz1, ktop;  /* the stair head: its inner face (its outer the end wall), its front and back, its top */
    float vx, vz, vy0, vy1;     /* the vessel: its middle, its cylinder's foot and top */
    float axi, axo, az0, az1;   /* the annexe: its wall by the house, its outer wall, its front and back */
    float af, ae;               /* ...its upper floor, its eaves */
    int   main, porch, annexe;
} HCr6;
int         home_cr6(const HGraph *g, const HInsert *in, HCr6 *a);
int         home_cr6_u(const HGraph *g, int u, HCr6 *a);
/* ...the house built for it (unit u's: its two-storey flat main and its annexe): the box's end (+1 the main's x1, -1 its x0), 0
 * where it isn't one */
int         home_cr6_side(const HGraph *g, int u);
/* ...its annexe (unit u's), or -1 */
int         home_cr6_annexe(const HGraph *g, int u);
/* ...the volume i is design 6's open flat main or its annexe (the rules' exemptions) */
int         home_cr6_part(const HGraph *g, int i);
/* ...its precast's colour (the box's, the eave slab's, the stair head's: H_CONCRETE's pale cream, buff, warm and cool greys |
 * HWC_PRECAST) and its upper storey's brick */
uint8_t     home_cr6_precast(const HGraph *g, int u);
uint8_t     home_cr6_brick(const HGraph *g, int u);

/* HM10b4b: the craftsman's design 3, the cantilevered section (its sheet's panel 3; the lab's mock-up, pmodel_lab --vig
 * craftsman3, signed off 2026-12-23). The house as built kept whole west of the block (its front gable, storey and a half, the
 * ribbon in the gable), on a lot CR3_LOT0-1 (CR3_CLEAR clear on the block's side for the raked wall's foot). The block: the
 * main's end CR3_BLOCK_F of the front (no more than leaves the gable's ribbon CR3_RIB_CLR either side of the middle) rebuilt
 * CR3_BACK back from the front as a flat-roofed precast box rising through the roof's slope, its top CR3_UNDER under the apex,
 * its slab CR3_SLAB thick out CR3_SLAB_OV over its side and back on three braces; its front a loggia CR3_LOGGIA deep (a carve
 * in the main: its corner pier, sill and head band proud CR3_PROUD of the front) behind a breeze-X lattice to the raked wall,
 * a slab in the front's plane leaning in from a foot CR3_RAKE_OUT past the end wall to the block's corner, on a rubble plinth;
 * two windows in the loggia's back, three in the block's side. The veranda from the far end to the strut's plinth (CR3_VER_PAST
 * past the block's inner face), the first piers kept (none at the strut's end); the section over it: a precast slab from
 * CR3_SEC_PAST past the far wall to the pier, its fascia CR3_SEC_H deep round its front and far end, downlights in its soffit,
 * carried at its end by the strut (a precast fin the veranda's depth leaning in CR3_STRUT_LEAN from its foot). The door
 * CR3_DOOR short of the block, its steps between precast cheeks CR3_CHEEK over the deck. [K] two tanks, tilted solar panels
 * and a Yagi on the block's roof. */
#define CR3_W_MIN     9.0f
#define CR3_W_MAX     11.5f
#define CR3_LOT0      12.5f
#define CR3_LOT1      15.0f
#define CR3_CLEAR     1.5f
#define CR3_DEPTH_MIN 8.5f      /* the block CR3_BACK deep and 3 m of the main behind it */
#define CR3_BLOCK_F   0.33f
#define CR3_RIB_CLR   1.65f
#define CR3_BACK      5.5f
#define CR3_UNDER     0.4f
#define CR3_SLAB      0.3f
#define CR3_SLAB_OV   0.7f
#define CR3_SLAB_IN   0.1f      /* the slab past the block's inner face over the main's slope */
#define CR3_LOGGIA    0.6f
#define CR3_PROUD     0.15f
#define CR3_PIER      0.35f
#define CR3_SILL      0.3f
#define CR3_BAND      0.4f
#define CR3_WALL      0.25f
#define CR3_RAKE_IN0  0.3f      /* the raked wall's inner edge in from the end wall at its foot */
#define CR3_RAKE_OUT  1.0f      /* ...its outer edge past it at its foot */
#define CR3_RAKE_IN1  1.3f      /* ...its inner edge at its top (its outer the end wall) */
#define CR3_RAKE_Z0   0.2f      /* ...from 0.2 m behind the front to CR3_RAKE_Z1 in front of it */
#define CR3_RAKE_Z1   0.35f
#define CR3_SEC_Y0    2.4f
#define CR3_SEC_H     0.8f
#define CR3_SEC_T     0.3f
#define CR3_SEC_PAST  0.4f
#define CR3_STRUT_IN  0.45f     /* the strut's foot's inner edge past the block's inner face */
#define CR3_STRUT_W   0.5f
#define CR3_STRUT_LEAN 0.85f
#define CR3_VER_PAST  0.7f      /* the veranda's end (the strut's plinth's start) past the block's inner face */
#define CR3_VER0      2.8f
#define CR3_VER1      3.2f
#define CR3_DOOR      1.3f
#define CR3_CHEEK     0.4f
#define CR3_KIT       60        /* the kit instances its dressing adds over a unit's budget (the lattice, braces, downlights, tanks,
                                   solar panels and frame, the Yagi, the lantern) */
typedef struct HCr3 {
    float o;                    /* the block's end: +1 the main's x1, -1 its x0 */
    float W;                    /* the main's front */
    float xf, xe, xb;           /* the main's far end wall; its end wall at the block; the block's inner face */
    float z0, zb, zl;           /* the front wall; the block's back; the loggia's back */
    float P, F, E, apex;        /* the plinth, the first floor, the eaves, the main's apex */
    float top, slab;            /* the block's top (the slab's foot); the slab's top */
    float pz;                   /* the veranda's front */
    float sy0, sy1;             /* the section: its fascia's foot, its top */
    float rl0, rr0, rl1, rr1;   /* the raked wall's inner and outer edges at its foot, at its top */
    int   main, porch;
} HCr3;
int         home_cr3(const HGraph *g, const HInsert *in, HCr3 *a);
int         home_cr3_u(const HGraph *g, int u, HCr3 *a);
/* ...the house built for it (unit u's: its front-gabled main and its veranda): the block's end (+1, -1), 0 where it isn't one */
int         home_cr3_side(const HGraph *g, int u);
/* ...its precast's colour (H_CONCRETE's pale cream, buff, warm and cool greys | HWC_PRECAST) */
uint8_t     home_cr3_precast(const HGraph *g, int u);
/* ...the block's width on a main W across (the gable's ribbon kept clear) */
static inline float home_cr3_block_w(float W) { return fminf(CR3_BLOCK_F * W, 0.5f * W - CR3_RIB_CLR); }
/* HM10b4b: the craftsman's design 4, the attic room and the glazed gable (its sheet's panel 4; the lab's mock-up, pmodel_lab --vig
 * craftsman4, signed off 2026-12-23 with the user's corrections: the room within the roof's run, over its back, its roof as thin
 * as the gables' and its top in line with the dormer's ridge; the side gable raised to meet it; small brackets). The house built
 * for it (building_residential.c): its main CR4_W_MIN-MAX across, CR4_DEPTH_MIN deep at least, one storey front-gabled at
 * CR4_PITCH with no knee wall (its rooms now the attic room's), the veranda across the whole front and CR4_PAST past the end
 * wall at the seed's end (o: its corner pier CR4_PIER_OUT out), on a lot CR4_LOT0-1 with that side's clearance CR4_CLEAR; no
 * garage, no chimney. The front gable's band of glass (a trapezoid cut in the gable CR4_BAND_IN in from its rakes, from
 * CR4_BAND0 over the eaves to CR4_BAND1, steel mullions and a transom; no ribbon), the truss over it. The attic room astride the
 * ridge, CR4_ROOM_F of the front wide, CR4_ROOM_Z0-Z1 behind the front: its walls the house's boards out of the slopes to its
 * top CR4_ROOM_UP over where its side walls leave the roof, under a CR4_ROOM_SLAB slab out CR4_ROOM_EAVE all round on small
 * brackets; a band of lights in its front and sides from CR4_SILL_UP over that line to CR4_HEAD_DN under its top, their sills
 * stepping up over the ridge in front and the dormer's at o; the back solid. The wall dormer at o: the end wall carried up
 * CR4_DORM_E over the eaves from CR4_DORM_Z0 to CR4_DORM_Z1 behind the front, a window in it, its gable to a sharp ridge in line
 * with the room's top (a truss in it), its roof out CR4_DORM_OV and CR4_DORM_BARGE past its face and back into the room; no
 * eaves under it. The stack behind the room on the o slope (precast), two tanks on it, their pipes down to the roof. The veranda's
 * roof the design's: a precast beam (CR4_BEAM_H deep, its top CR4_BEAM_UP over the eaves) across the front from CR4_BEAM_PAST
 * past the far wall and round the corner pier CR4_CANOPY back along the side as the canopy, the porch's and the canopy's slabs
 * (CR4_SLAB_T), a brace under the canopy's end, piers at the veranda's two ends alone, the columns to the beam; [K] a rack of
 * solar panels on the canopy; the boxed room of timber louvres at the o end (from CR4_LOUVRE_X of the front, CR4_LOUVRE_D
 * deep) with its door; the door CR4_DOOR of the front from the far end. */
#define CR4_W_MIN     9.0f
#define CR4_W_MAX     11.5f
#define CR4_LOT0      12.5f
#define CR4_LOT1      15.0f
#define CR4_CLEAR     1.5f
#define CR4_DEPTH_MIN 9.8f      /* the stack CR4_STACK_Z1 back and 0.8 m of the slope behind it */
#define CR4_PITCH     30.0f
#define CR4_PAST      0.85f
#define CR4_PIER_OUT  0.45f
#define CR4_VER0      3.0f
#define CR4_VER1      3.4f
#define CR4_BEAM_UP   0.2f
#define CR4_BEAM_H    0.6f
#define CR4_BEAM_PAST 0.3f
#define CR4_BEAM_OUT  0.95f     /* the return's outer face past the end wall */
#define CR4_BEAM_IN   0.55f     /* ...its inner face */
#define CR4_SLAB_T    0.2f
#define CR4_CANOPY    3.6f
#define CR4_BAND0     0.25f
#define CR4_BAND1     2.05f
#define CR4_BAND_IN   0.3f
#define CR4_ROOM_F    0.56f
#define CR4_ROOM_Z0   1.4f
#define CR4_ROOM_Z1   6.6f
#define CR4_ROOM_UP   2.37f
#define CR4_ROOM_SLAB 0.15f
#define CR4_ROOM_EAVE 0.9f
#define CR4_SILL_UP   0.85f
#define CR4_HEAD_DN   0.22f
#define CR4_DORM_Z0   0.8f
#define CR4_DORM_Z1   5.2f
#define CR4_DORM_E    1.5f
#define CR4_DORM_OV   0.45f
#define CR4_DORM_BARGE 0.6f
#define CR4_DORM_IN   0.7f      /* its roof's inner end, of the front from the far end (in the room) */
#define CR4_STACK_X0  0.67f     /* the stack, of the front from the far end */
#define CR4_STACK_X1  0.81f
#define CR4_STACK_Z0  7.7f
#define CR4_STACK_Z1  9.0f
#define CR4_STACK_UP  0.6f      /* its top over the room's walls' */
#define CR4_LOUVRE_X  0.69f
#define CR4_LOUVRE_D  2.45f
#define CR4_DOOR      0.6f
#define CR4_KIT       70        /* the kit instances its dressing adds over a unit's budget (the louvres, the solar rack, the
                                   room's brackets, the trusses, downlights, tanks, pipes, the Yagi) */
typedef struct HCr4 {
    float o;                    /* the dormer's and the louvre room's end: +1 the main's x1, -1 its x0 */
    float W, tp;                /* the main's front; its pitch's tangent */
    float xf, xe, cx;           /* the main's far end wall; its end wall at o; its middle */
    float z0, z1;               /* the front wall; the back */
    float P, E, apex;           /* the plinth, the eaves, the main's apex */
    float rx0, rx1, rz0, rz1;   /* the attic room (rx0 < rx1) */
    float fl, ue, rtop;         /* where its side walls leave the roof; its walls' top (the slab's foot); the slab's top */
    float wy0, wy1;             /* its band of lights */
    float dz0, dz1, dE, dR;     /* the dormer: its front and back, its eave, its ridge (its roof's top: rtop) */
    float ga, gb;               /* the gable's band: its foot, its head */
    float pz, zc;               /* the veranda's front; its piers' line */
    float by0, by1;             /* the beam */
    float kx0, kx1, kz0, kz1, kt;   /* the stack (kx0 < kx1), its top */
    float lx;                   /* the louvre room's inner face */
    int   main, porch;
} HCr4;
int         home_cr4(const HGraph *g, const HInsert *in, HCr4 *a);
int         home_cr4_u(const HGraph *g, int u, HCr4 *a);
/* ...the house built for it (unit u's: its front-gabled main and its veranda past the end wall): that end (+1, -1), else 0 */
int         home_cr4_side(const HGraph *g, int u);
/* ...its precast's colour (as home_cr3_precast's) */
uint8_t     home_cr4_precast(const HGraph *g, int u);
/* HM10b4b: the craftsman's design 5, the half-round bay (its sheet's panel 5; the lab's mock-up, pmodel_lab --vig craftsman5,
 * signed off 2026-12-23). One storey, hipped at CR5_PITCH, its front slope carried down over the veranda to CR5_ROOF_PAST past the
 * deck (the bungalow's roof over its porch), every eave CR5_OV out over a flat soffit CR5_SOFFIT over the plinth (the main's
 * eaves set so its slopes are the hip's over that outline: home_shell.c roof_of moves the front out). The bay at the front's o
 * corner over both floors' height, round on CR5_BAY_R about a point CR5_BAY_OUT in from the end wall (so 0.2 m out past it,
 * meeting it just as its curve turns back) and in front of the wall where the cone's centre is: rubble to CR5_SILL, a sill band,
 * ten facets of casements in timber (the CR5_BREEZE nearest the end wall behind breeze X blocks), a head band to the soffit; the
 * hip's corner over it rounded into a cone about the same centre, its eave CR5_OV + (CR5_BAY_R - CR5_BAY_OUT) out. The veranda
 * from the far end to the bay on two piers under a timber beam; the door CR5_DOOR of the front from the far end; a shed dormer
 * in the front slope (CR5_DORM_*); a plant base behind the ridge on o's slope with two tanks, their pipes over o's eave and down
 * the end wall to a meter; a steel gate in the garden wall at o. */
#define CR5_W_MIN      9.0f
#define CR5_W_MAX      11.5f
#define CR5_LOT0       12.5f      /* its lot's frontage (home_plot_frontage) */
#define CR5_LOT1       15.0f
#define CR5_CLEAR      1.3f       /* o's side clear (the bay out past the end wall, the eave past it) */
#define CR5_DEPTH_MIN  9.0f       /* the main deep enough for the plant base behind the ridge's front end */
#define CR5_PITCH      30.0f
#define CR5_OV         0.8f       /* the eaves out past the walls (and the front's past the deck) */
#define CR5_SOFFIT     2.95f      /* the soffit over the plinth */
#define CR5_VER        3.2f       /* the veranda's deck out from the front */
#define CR5_ROOF_PAST  0.2f       /* the front eave's fascia past the deck */
#define CR5_BAY_R      2.4f
#define CR5_BAY_OUT    0.2f       /* the bay out past the end wall */
#define CR5_SILL       0.75f      /* the rubble's top over the plinth */
#define CR5_HEAD       0.45f      /* the head band under the soffit */
#define CR5_GLASS_IN   0.12f      /* the glass in from the bands */
#define CR5_FACETS     10
#define CR5_BREEZE     4          /* of them behind the breeze blocks, from the end wall's */
#define CR5_DOOR       0.23f      /* the door's middle, of the front from the far end */
#define CR5_BEAM       0.4f       /* the veranda's beam under the soffit (square) */
#define CR5_DORM_X0    0.16f      /* the shed dormer, of the front from the far end */
#define CR5_DORM_X1    0.59f
#define CR5_DORM_OUT   0.6f       /* its face in front of the front wall */
#define CR5_DORM_UP    0.95f      /* its top over the slope at its face */
#define CR5_PLANT_X0   0.64f      /* the plant base, of the front from the far end */
#define CR5_PLANT_X1   0.9f
#define CR5_PLANT_Z0   4.4f       /* ...back from the front */
#define CR5_PLANT_Z1   6.6f
#define CR5_PLANT_DN   0.7f       /* its top under the ridge */
typedef struct HCr5 {
    float o;                    /* the bay's end: +1 the main's x1, -1 its x0 */
    float W, tp;                /* the main's front; its pitch's tangent */
    float xf, xe, cx;           /* the far end wall; the end wall at o; the middle */
    float z0, z1;               /* the front wall; the back */
    float P, E;                 /* the plinth; the main's eaves (its slopes' line over its walls) */
    float ey, rt, rz, ridge;    /* the soffit; the covering's top at its fascia; the front fascia's line; the ridge */
    float bcx, bcz;             /* the bay's (and the cone's) centre */
    float Rc;                   /* the cone's radius at its fascia */
    float ae, aw;               /* the bay's ends (angles from o, toward the street positive: x = bcx + o r cos a, z = bcz - r sin a) */
    float xw, ze;               /* where it meets the front wall; the end wall */
    float sill, head;           /* the rubble's top; the head band's foot */
    float pz, zc;               /* the veranda's front; its piers' line */
    float dx;                   /* the door's middle */
    float dx0, dx1, fz, fy, de, bz;   /* the shed dormer: along (dx0 < dx1), its face, the slope at its face, its top, its back */
    float kx0, kx1, kz0, kz1, ky0, ky1;   /* the plant base (kx0 < kx1), its foot and its top */
    int   main, porch;
} HCr5;
int         home_cr5(const HGraph *g, const HInsert *in, HCr5 *a);
int         home_cr5_u(const HGraph *g, int u, HCr5 *a);
/* ...the house built for it (unit u's: its hipped main and its veranda from the far end to the bay): that end (+1, -1), else 0 */
int         home_cr5_side(const HGraph *g, int u);
/* ...a point of its bay's circle at angle a, r from its centre */
void        home_cr5_at(const HCr5 *a, double ang, double r, double *x, double *z);
/* a grounded insertion's ground in the yard, with a margin (home_ins_rect's; COL6's its porch's too): what the yards' beds,
 * clutter and lanes keep off */
void        home_ins_ground(const HGraph *g, const HInsert *in, float *x0, float *x1, float *z0, float *z1);
/* ...the unit's jut (HWING_JUT), or NULL */
const HVol *home_jut(const HGraph *g, int u);
/* ...the unit's (its design 3's insert's; 0 where none) */
int         home_col_stone_u(const HGraph *g, int u, HColStone *s);
/* ...COL2's slit up its free side (its middle's z, y0..y1, the side +1 x1 / -1 x0; 0 where none) */
int         home_col_slit(const HGraph *g, const HInsert *in, float *z, float *y0, float *y1, int *side);
/* ...its free side (+1 x1, -1 x0: the main's end wall it stands at) */
int         home_col_side(const HGraph *g, const HInsert *in);
/* HM10: the craftsman's glass box framed in cast concrete with a louvred panel (its sheet's 2, 6): whether, the frame's
 * palette entry (H_CONCRETE), and the louvres' run along its front (x0..x1; 0 where none) */
int         home_box_framed(const HGraph *g, const HInsert *in);
int         home_box_frame_col(const HGraph *g, const HInsert *in);
int         home_box_louvres(const HGraph *g, const HInsert *in, float *x0, float *x1);
/* ...the pergola on its top (a box at the top storey, deep enough): standing on four posts over the deck's front, clear in
 * front of the eaves or the gable's verge, rising past them (the deck's height, the rafters' top, its back line's z) */
int         home_box_pergola(const HGraph *g, const HInsert *in, float *deck, float *top, float *zback);
/* HM5n3b2: unit u's porch stack rebuilt in cast concrete by its owner (HM10b2a: the triple-decker's design 2), or in steel
 * (design 3: cast decks on slim steel posts, its roof slab cantilevered: home_stack_cant) */
int         home_stack_concrete(const HGraph *g, int u);
int         home_stack_steel(const HGraph *g, int u);
int         home_stack_breeze(const HGraph *g, int u, float *xa, float *xb);   /* (HM10b2a: TD_BREEZE_*) */
/* HM10b2a: a triple-decker design's service run's side: the row frame's x sign of its bay (design 2) or drum (3), 0 none */
int         home_td_run_side(const HGraph *g, int u);
/* ...a steel stack's roof slab: its plan past the stack's (x0, z0, x1 in the row's frame; its back the main's front), 0 none */
int         home_stack_cant(const HGraph *g, int u, float *x0, float *z0, float *x1);
/* HM10b2b: the triple-decker's raked buttresses (designs 4 and 6): each a cast pier from the ground (y 0) to y1, plumb and
 * x0..x1 along the front all the way up, raked only towards the pavement: its front zf at the foot, zt at the top (each
 * past the stack's front, z0), its back z1 (into the main's front). b[0] the inner (by the bay, or the tower), b[1] design
 * 4's outer at the stack's free corner. The count (0 none). (Amended at the user's word: the panels' raked faces are their
 * fronts seen from the front-left, not sides leaning along the front.) */
typedef struct HTdButt { float x0, x1, y1, zf, zt, z1; } HTdButt;
int         home_td_butts(const HGraph *g, int u, HTdButt b[2]);
static inline float home_butt_front(const HTdButt *b, float y) {
    const float t = b->y1 > 0.0f ? fminf(fmaxf(y / b->y1, 0.0f), 1.0f) : 0.0f;
    return b->zf + (b->zt - b->zf) * t;
}
/* ...a buttressed stack's deck k's clear span along x at its floor (between the buttresses' faces; the stack's own else: 0) */
int         home_td_deck(const HGraph *g, int u, int k, float *x0, float *x1);
/* ...a stack's columns at storey k (home_stack_cols' the ground's): a buttressed one's (4: its piers between, one line up the
 * decks, none at the ground's stair; 6: its free corner's and the middle, the tower's end the buttress) */
int         home_stack_cols_at(const HGraph *g, const HVol *p, int k, float *x);
/* ...the design 6's tower (HWING_TDTOWER), or -1; the precast panels' colour of a design's (4, 6) cast parts */
int         home_td_tower(const HGraph *g, int u);
uint8_t     home_td_precast(const HGraph *g, int u);
/* HM10b2a: the triple-decker's drum (design 3, its sheet's panel 3), wing vi: its middle and radius on plan, its storeys'
 * bands (a rubble base to `base`; each storey k's ribbon glass sill[k]..head[k], a precast spandrel over it to the next sill;
 * the clerestory clere0..clere1 over the last; its cap's foot and top). 0 where vi is no triple-decker's drum. */
typedef struct HTdDrum { float cx, cz, r, base, sill[4], head[4], clere0, clere1, cap0, cap1; int storeys; } HTdDrum;
int         home_td_drum(const HGraph *g, int vi, HTdDrum *D);
#define TD_DRUM_N    16      /* its facets (the panel's ~8 mullions over the half in view) */
#define TD_DRUM_OUT  0.15f   /* how far it stands past the side wall's line (so the main's corner is inside it) */
#define TD_DRUM_IN   0.10f   /* its glass in from its bands */
#define TD_DRUM_NOSE 0.06f   /* a nosing ring's reach past the bands (at each band's foot) */
#define TD_DRUM_RISE 1.10f   /* its cap's top over the main's deck */
/* HM10b2b: the cornice slab (the triple-decker's design 5, its sheet's panel 5): the kit's bracketed cornice at the panel's
 * size (TD5_CORN_S times the kit's: 1.1 m tall, 0.8 m out), its top the parapet's (0.7 m over the deck), so its foot
 * TD5_CORN_DROP under the wall plate; the bay's top and the stack's roof under its foot (the stack's TD5_STACK_GAP more);
 * the stack's posts square panelled concrete piers (TD5_PIER their half side: a recessed panel each face between corner
 * fillets TD5_PIER_FIL across, a base and a capital TD5_PIER_CAP high and TD5_PIER_OUT proud; the ground deck's on a stone
 * pedestal TD5_PED over the deck) */
#define TD_RUN_BACK    2.2f   /* HM10b2b: designs 4-6's service runs at least this far back down their side walls (their panels') */
#define TD5_CORN_S     1.3f
#define TD5_CORN_H     (BCORNICE_H * TD5_CORN_S)
#define TD5_CORN_D     (BCORNICE_D * TD5_CORN_S)
#define TD5_CORN_DROP  (TD5_CORN_H - 0.7f)
#define TD5_STACK_GAP  0.30f
#define TD5_PIER       0.21f
#define TD5_PIER_FIL   0.06f
#define TD5_PIER_REC   0.035f
#define TD5_PIER_CAP   0.18f
#define TD5_PIER_OUT   0.05f
#define TD5_PED        0.45f
/* HM10b2b: the buttresses' (the triple-decker's design 4, its sheet's panel 4): its bay TD4_BAY_F of the front (TD4_BAY_MIN to
 * _MAX) at the far corner, TD4_BAY_IN off it; the inner buttress between the stack and the bay, TD4_IN_W wide, against the
 * bay's side (2 cm into it); the outer at the stack's free corner, TD4_OUT_IN inside the side wall's line and out past it as
 * far as the side yard spares up to TD4_OUT_W in all (HVol.butt); each one's front TD_BUTT_FOOT past the stack's slabs' edges
 * at its foot (as the front yard holds it, TD_BUTT_YARD clear of the street's line), TD4_BUTT_TOP at its top. (Amended at the
 * user's word: no wedge between the inner buttress and the bay; its breeze blocks are cutouts through the buttress.) */
#define TD4_BAY_F      0.30f
#define TD4_BAY_MIN    1.9f
#define TD4_BAY_MAX    2.4f
#define TD4_BAY_IN     0.1f
#define TD4_IN_W       0.6f
#define TD4_OUT_IN     0.3f
#define TD4_OUT_W      0.5f
#define TD4_OUT_MAX    (TD4_OUT_W - TD4_OUT_IN)
#define TD4_BUTT_TOP   0.15f
/* ...the inner buttress's cutouts: an opening through it at each storey, TD4_CUT_EDGE in from its raked front and from the
 * main's front (clear of the bay), from TD4_CUT_SILL over each upper deck's floor (the ground's: just over its own) to
 * TD4_CUT_HEAD under the slab over it (each deck's end); the upper ones filled with breeze blocks in its middle, the ground's
 * (the gap) open, a black steel rail across it. The front zf0 at y0 and zf1 at y1 (raked as the buttress's). */
typedef struct HTdCut { float y0, y1, zb, zf0, zf1; int breeze; } HTdCut;
int         home_td_cuts(const HGraph *g, int u, HTdCut c[4]);
#define TD4_CUT_EDGE   0.3f
#define TD4_CUT_SILL   0.10f
#define TD4_CUT_HEAD   0.10f
#define TD4_CANOPY_BAY 0.6f   /* the solar canopy on over the bay's top past the inner buttress (the panel's: about half the front) */
#define TD_BUTT_FOOT   1.2f
#define TD_BUTT_YARD   0.6f
/* HM10b2b: the tower's (design 6, panel 6): TD6_TOWER_F of the front (TD6_TOWER_MIN to _MAX) at the far corner, TD6_TOWER_OUT
 * past the side wall where the side yard holds it (else as far in), its front flush with the stack's, TD6_TOWER_BACK into
 * the main, its cap TD6_TOWER_RISE over the main's deck; its buttress against the tower's face, TD6_BUTT_W wide, its front
 * TD_BUTT_FOOT past the stack's at its foot, its top under the stack's roof slab TD6_BUTT_IN behind the slab's edge; the door's reveal TD6_REVEAL deep; the breeze strip TD6_STRIP of the front wide
 * (from the second floor), TD6_STRIP_IN deep */
#define TD6_TOWER_F    0.36f
#define TD6_TOWER_MIN  2.2f
#define TD6_TOWER_MAX  2.8f
#define TD6_TOWER_OUT  0.15f
#define TD6_TOWER_BACK 1.2f
#define TD6_TOWER_RISE 2.6f
#define TD6_BUTT_W     0.5f
#define TD6_BUTT_IN    0.05f
#define TD6_REVEAL     0.9f
#define TD6_STRIP      0.12f
#define TD6_STRIP_IN   0.25f

/* HM10b0 (home_design.c; the plan's "HM10b"): North America's retrofits as their panels' own designs, one a panel of the
 * triple-decker's, colonial's and craftsman's sheets (docs/residential-panels-na.md lists each panel's features). Panel 1 is
 * the house as built; 2-6 each a design. Until HM10b2-b4 build them, a design stands in as the generic kinds, makes and
 * forms its panel was mapped to (HM5n3b1, HM10): today's nearest. The harness forces one (city_test --home --design, the
 * game's --home-design, home_lab --panel): every unit of its style that can take it gets it, and nothing else of the
 * retrofit draw; panel 1 forces every unit plain. Each carries its panel's camera, measured off the panel (vanishing points
 * and the house's own heights): the eye over the ground, the view's angle off the front's normal towards the side the panel
 * shows, the horizontal field of view, where the horizon and the house's middle fall in the frame and how much of its
 * width the house fills. The sheets are drawings: their cameras are good to a few degrees. */
enum { HDF_HUNG = 1, HDF_CENTRED = 2, HDF_STACK = 4, HDF_SCREEN = 8, HDF_RUBBLE = 16 };
typedef struct HDesign {
    int8_t      style, panel;
    uint16_t    kinds;          /* the HI_* kinds it stands in as (bits); none: the house as it is */
    int8_t      face, shape;    /* a box's or tower's make (HIF_*) and a frame's form (HIS_*); -1: the style's own draw */
    uint8_t     flags;          /* HDF_*: hung (never on the ground), centred on the door's way, the porch stack in concrete,
                                   a frame filled with breeze blocks, a rounded bay in rubble */
    const char *name;           /* the panel's design, as the plan names it */
    const char *standin;        /* what stands in for it today */
    int8_t      hand;           /* where its signature stands, as the panel has it: -1 the viewer's left, +1 the right, 0 either
                                   (a design's first kind, the triple-decker's porch stack, the colonial's garage: home_design_hand) */
    /* the panel's camera */
    int8_t      side;           /* +1 the house's right-hand side in view (as seen from the street), -1 its left */
    float       off, eye, hfov; /* degrees off the front's normal; the eye over the ground (m); horizontal field (degrees) */
    float       horizon, mid, fill;   /* the horizon's place down the frame (0 top, 1 foot), the house's middle across it,
                                         its width across it (fractions of the frame) */
    float       top;            /* its main roof's top (ridge or parapet; not tanks, towers or masts) down the frame: a house
                                   taller for its width than the panel's is framed wider, never cut there */
} HDesign;
#define HD_PANELS 6
const HDesign *home_design(int style, int panel);   /* NULL: no sheet's panel */
const HDesign *home_design_find(const char *style, int panel);
void           home_design_force(int style, int panel);   /* the harness's (style -1: off) */
const HDesign *home_design_forced(int style);              /* the forced design, if it is this style's */
/* HM10b2a: the styles whose owners draw a design (HUnit.design) rather than the generic insertion kinds, as their sheets'
 * designs land (the triple-decker's); whether a design is built (its own builders: else it stands in as its kinds); unit u's
 * draw (the forced panel, else retrofitted three in five, one of the sheet's five designs each, evenly; 0 none). Called by the
 * graph before its roof and front are built. */
int            home_design_drawn(int style);
int            home_design_built(int style, int panel);
int            home_design_draw(const HGraph *g, int u);
/* ...the draw from a unit's seed alone (as the city's plots know it, before the house: home_plot_frontage) */
int            home_design_seed(int style, int arch, uint32_t seed);
/* ...whether unit u's design (built) converts its roof to flat (the triple-decker's 2-6) */
int            home_design_flat(const HGraph *g, int u);
/* unit u's design if built (its panel), else 0 */
static inline int home_unit_design(const HGraph *g, int u) {
    return u >= 0 && u < g->nunit && g->unit[u].design && home_design_built(g->style, g->unit[u].design) ? g->unit[u].design : 0;
}
/* whether unit u carries design d (its stand-in's kinds, its concrete stack; the house as built: its style): 2 all of its
 * kinds, 1 some of them, 0 none */
int            home_design_has(const HGraph *g, int u, const HDesign *d);
/* the side of unit u's front its signature stands on, seen from the street (the viewer's right is the row's -x): -1 left, +1
 * right, 0 none; a capture of a house the other way round is the panel's mirrored */
int            home_design_hand(const HGraph *g, int u, const HDesign *d);
/* A design's panel camera on a house: its main's box (the street front's corners a and b on the ground at y, n the way out
 * of the front into the street, its depth and height) from `dist` m off the front's middle at the panel's bearing; gives the
 * eye (its height the panel's over y), its yaw (radians: 0 looks down -z, as the game's --cam) and the horizontal field
 * (degrees) that put the box's middle and width where the panel has them. The pitch is 0: the panel's verticals stand
 * upright, its horizon below the middle (D->horizon), so a capture is the frame cut out of a taller one (city_test's
 * home_panel view, home_lab --panel). home_design_distance: how far off the panel's own field frames it (its long lens). */
void   home_design_camera(const HDesign *D, const double a[2], const double b[2], double y, const double n[2], double depth,
                          double htop, double dist, double eye[3], double *yaw, double *hfov);
double home_design_distance(const HDesign *D, const double a[2], const double b[2], const double n[2], double depth, double htop);
/* the box a panel frames, unit u's whole footprint in the row's frame (its main, porches, bays, wings and insertions): its
 * street front's corners (a at the x0 end, the front at its nearest part), its depth from there, and its main roof's top over
 * its ground */
void   home_design_box(const HGraph *g, int u, double a[2], double b[2], double *depth, double *htop);
/* The front windows of unit u's slice of main mi as the shell cuts them (add_windows: a window a bay, sills and heads, a
 * French window where a balcony is), each widened by the shell's 0.12 m margin: x0, x1, y0, y1. Returns the count. */
int         home_front_windows(const HGraph *g, int mi, int u, float (*out)[4], int max);

/* HM5c2c2 (home_insert_roof.c): an unfinished storey's walls (each to its own height, h over the deck, along its wall a0..a1
 * from its outer face `face`; a side on a party line is the neighbour's where it already has the storey) and columns (their
 * middles, at its corners and along its walls; its columns' top is home_insert_span's y1); the full walls' height over the
 * deck; a holes' layout of a wall: their middles along it and the width (the storey's windows to come, between the columns) */
typedef struct HUnfWall { uint8_t wall, level; float a0, a1, face, h; } HUnfWall;
int         home_unf_walls(const HGraph *g, const HInsert *in, HUnfWall *out);
int         home_unf_columns(const HGraph *g, const HInsert *in, float (*out)[2], int max);
float       home_unf_full(const HGraph *g);
int         home_unf_holes(const HGraph *g, const HInsert *in, const HUnfWall *w, float *mid, float *width, int max);
/* a roof room's door onto its deck (a flat roof's: its middle along the front; 0 for a dormer, reached from inside), and the
 * roof covering's height at a dormer's front (a flat room's: its deck) over which its front shows */
int         home_room_door(const HGraph *g, const HInsert *in, float *x);
float       home_room_sill(const HGraph *g, const HInsert *in);
/* ...its front's windows (x0, x1, sill, head; a screen room's: the recess its blocks stand in; a glass room's: none, it is
 * glass), clear of its door */
int         home_room_windows(const HGraph *g, const HInsert *in, float (*out)[4], int max);
/* whether main vi's roof was cast as a deck for an unfinished storey (a flat roof without parapets: block's) */
int         home_vol_cast(const HGraph *g, int vi);
/* the starter-bar stubs on unit u's flat roof (RCC and self-built panel 1: the columns cast for a storey not yet built, with
 * their bars): their middles (x, z) and tops over the deck at *deck, standing STUB_W square on the parapets' copings at *base;
 * returns the count (0 for most units) */
#define STUB_W 0.25f
int         home_stubs(const HGraph *g, int u, float (*out)[3], int max, float *deck, float *base);

/* HM5e3: names (home_lab), and whether a boundary is built (its row's set drawn; walls, railings, and fences with a top:
 * the rest, hedges and the timber fences behind the houses, are HM7's) */
const char *home_bound_name(int kind);
const char *home_top_name(int top);
const char *home_gate_name(int kind);
static inline int home_bound_drawn(const HGraph *g, const HBound *b) {
    return g->bset.drawn && (b->kind == HB_WALL || b->kind == HB_RAILING || (b->kind == HB_FENCE && (b->top != HBT_NONE || b->fence)));   /* (HM7b1b: fences) */
}
/* A drawn boundary's thickness, and the piers' centres along it: where it starts and ends, at its gates, every bset.pier
 * metres (home_bound.c; the shell, the dressing and the walker's outlines read the same) */
float home_bound_thick(const HBound *b);
typedef struct HPier { float x, z, top; int8_t unit; uint8_t gate; } HPier;
int   home_piers(const HGraph *g, HPier *out, int max);
/* a drawn boundary's footprint: its line offset into its plot by its thickness (a party line's straddles it) */
void  home_bound_rect(const HGraph *g, const HBound *b, float *x0, float *z0, float *x1, float *z1);
/* HM7b1c: the leaves of the row's gates and doors that open (home_bound.c; the dressing hangs each where this says, the
 * walker's layout and the mesh turn them): in the row's frame, shut, from its hinge (x, z) along x the way dir (+1/-1) for
 * len metres, y over its unit's ground, h tall; it swings towards z's sign `open` (+1/-1), or, slide (+1/-1) not 0, runs
 * along x that way by len. kind HLK_*; gate the HGate's or HBGate's index. tag (HDress.leaf): a front gate i's leaf k
 * 1 + 2 i + k, a door or gate behind i HLEAF_BACK + i. */
enum { HLK_FRONT = 0, HLK_REAR, HLK_PASSAGE };
#define HLEAF_BACK (1 + 2 * HG_MAX_GATE)
typedef struct HLeaf { uint16_t tag; int8_t unit, dir, open, slide; uint8_t kind, gate; float x, z, len, y, h; } HLeaf;
int   home_gate_leaves(const HGraph *g, HLeaf *out, int max);
/* the swing a leaf keeps clear (the row's frame): x0..x1 along, z0..z1 across, its full sweep or slide */
void  home_leaf_sweep(const HLeaf *l, float *x0, float *z0, float *x1, float *z1);
/* HM5n3a: a raised bed's (HE_BED) walls' height (the front wall's before it), and which of its ends are walled (bit 0 its
 * x0's, bit 1 its x1's: those at a gap; at a side line the line's own wall closes it) */
float home_bed_height(const HGraph *g, const HSite *b);
int   home_bed_ends(const HGraph *g, const HSite *b);

/* Builds the houses of one row: `row` holds its n plots in order (a row's units, as city_block_plots
 * gives them), affluence its plan_affluence. log may be NULL. */
void        home_build(const HomePlot *row, int n, float affluence, HGraph *g, BLog *log);
/* The same from a given level (1 without optional parts, 2 plain, 3 the simplest): home_lab's check that
 * every fallback is itself valid. */
void        home_build_at(const HomePlot *row, int n, float affluence, int first, HGraph *g, BLog *log);
/* Every rule of section 13.5 (and 13.4, 13.8) on a built graph; logs "rejected <tag>: ..." lines. */
int         home_validate(const HGraph *g, BLog *log);

/* Volume vi as unit u's slice of it stands: a row's or a pair's main at the unit's own storeys (HUnit.storeys, its
 * eaves and top with them), else the volume itself. tmp: working space. */
const HVol *home_unit_vol(const HGraph *g, int vi, int u, HVol *tmp);
/* The window rhythm of unit u's slice of main mi's front wall (section 13.7, a window a bay of about 2.7 m, as the
 * shell's add_windows lays them): its run starts at *s0, *bw a bay; returns the bays (0: no slice). */
int         home_front_bays(const HGraph *g, int mi, int u, float *s0, float *bw);
/* HM5b2: a front's window rhythm (the shophouse's narrow bays, else 2.7 m; a side wall's 4 m), its bays over a run of L */
int         home_bay_count(int style, double L, int side);
/* HM5b2: whether storey k of a front takes the tall louvred French windows (a richer shophouse row's upper storeys): their
 * sill over the floor and their head */
int         home_tall_front(const HGraph *g, int k, float floorY, float eaves, float *sill, float *head);
/* HM5b2: the row's main's index (-1); whether it is pitched; Korea's hanok rows (one storey, tiled: the sheet's panel 4);
 * the richer set of a row (the sheets' panel 1, by affluence: a shophouse's Peranakan front) */
int         home_main(const HGraph *g);
float       home_unit_rear(const HGraph *g, int ui);   /* where a unit's house ends at the back (its rear yard's front: HM7a's yards) */
/* HM5b2a: unit u's car pad (a drive in its front yard, not a garage's): x0..x1 from the street to its main's front z1 */
int         home_unit_pad(const HGraph *g, int u, float *x0, float *x1, float *z1);
/* HM5b2a: unit u's five-foot way meets a neighbour's at its x0 (side 0) or x1 (side 1): the column's core there (its middle
 * at cx, z cz0..cz1, half its side across); 0 at a row's end or where the neighbour has no five-foot way */
int         home_arcade_core(const HGraph *g, int u, int side, double *cx, double *cz0, double *cz1, double *half);
int         home_main_pitched(const HGraph *g);
int         home_hanok(const HGraph *g);
/* Whether a style takes the retrofit kit (the styles with a concept sheet: the user, 2026-11-20); one without draws no
 * boundaries either (home_bounds) */
int         home_retrofit_style(int style);
int         home_ornate(const HGraph *g);
/* HM5b2b: the Middle East's pointed (two-centred) arches: the courtyard house's and the villa's doors, their reveals and the
 * villa's loggias; and whether unit u's street windows on the ground floor are pointed too (the villa's, one unit in two).
 * A pointed arch is the kit's (pmodel_region.h HK_ARCH_*) stretched to its opening: its rise over the springing
 * POINT_RISE of the springing's height over the opening's foot, so the kit's studded leaves and carved surround fit it. */
#define POINT_RISE 0.504f
int         home_pointed(const HGraph *g);
int         home_pointed_windows(const HGraph *g, int u);
/* HM5b2c: the round arches the kit's stone surround and studded leaves fit (the Southern European villa's and the colonial's
 * doors and reveals): the kit's half circle (HK_RARCH_*) stretched to the opening, as the pointed one is: its rise over the
 * springing ROUND_RISE of the springing's height over the opening's foot. 0 a circle's arc (HM5e1's), 1 pointed, 2 this. */
#define ROUND_RISE 0.35714f
int         home_round_kit(const HGraph *g);
int         home_arch_kind(const HGraph *g);
/* HM5n2b2, the Spanish (its sheet's panels 1, 2, 5). An arcade: porch p's round arches on square piers, a projecting one's
 * (HP_VERANDA under its own lean-to: a stucco front wall ARC_WALL thick pierced by them) or a loggia's (HP_RECESSED
 * LOGGIA_MIN wide or more: carved behind the main's front wall, the arches through it): n arches w wide, the first pier's
 * left face at x0, piers `pier` wide, springing at `spring` over the floor (the plinth), rising `rise` (a half circle where
 * the head has room, else a segment); 0 where p is none. */
#define ARC_WALL   0.45f
#define LOGGIA_MIN 3.4f
typedef struct HArcade { int n; float x0, pier, w, spring, rise; } HArcade;
int         home_arcade(const HGraph *g, const HVol *p, HArcade *a);
static inline float home_arch_mid(const HArcade *a, int k) { return a->x0 + a->pier + (float)k * (a->w + a->pier) + 0.5f * a->w; }
static inline float home_pier_mid(const HArcade *a, int k) { return a->x0 + 0.5f * a->pier + (float)k * (a->w + a->pier); }
/* ...the bell gable of main m (HVol.gtop, still a front gable after the repairs): its tier's middle and half width, its niche's
 * sill, width and springing (a half circle over it), the tier's walls' top (a round cap over it when curved), y in the graph's
 * frame; 0 where none */
#define BELL_NICHE 0.95f
int         home_bell_gable(const HGraph *g, const HVol *m, float *xc, float *hw, float *sill, float *nw, float *spring, float *top);
/* ...a bell tower's belfry (HWING_TOWER t: its cap's eaves set over it): a round arch through each face w wide, its sill and
 * springing (rise w / 2), the chamber behind them TOWER_WALL in from the faces */
#define TOWER_WALL 0.35f
void        home_belfry(const HVol *t, float *sill, float *w, float *spring);
/* HM5b2b: the bungalow's flat Art Deco variant (its sheet's panel 5): a flat main behind a parapet, its veranda flat */
int         home_deco(const HGraph *g);
/* HM5b2b: the styles whose door canopy is a cast slab over the door (the RCC windows' chajja's kind: South Asia's, the walled
 * compound's), the shell's, not the kit's; and whose porch posts are round columns (their plinths kept on the deck) */
static inline int home_canopy_cast(int style) { return style == HS_RCC || style == HS_BUNGALOW || style == HS_WALLED; }
static inline int home_round_posts(int style) { return style == HS_BUNGALOW || style == HS_WALLED; }
/* Balcony b's floor (its slab's top), y in the graph's frame. */
float       home_balcony_floor(const HGraph *g, const HBalcony *b);
/* A French window's width in a bay bw wide, from the unit's usual window width ww. */
static inline float home_french_width(float ww, float bw) { const float w = ww < 0.9f ? 0.9f : ww > 1.5f ? 1.5f : ww; return w > bw - 0.5f ? bw - 0.5f : w; }
/* A veranda's (HBK_VERANDA) openings between its piers: n openings, each w wide, the first from x0 + BALC_PIER. */
static inline int home_veranda_bays(const HBalcony *b, float *w) {
    const float L = b->x1 - b->x0 - BALC_PIER;
    int n = (int)(L / (BALC_VBAY + BALC_PIER)) + 1;
    if (n < 1) n = 1;
    *w = L / (float)n - BALC_PIER;
    return n;
}
/* A volume's outline in the row's frame (a canted bay's is its trapezoid); returns its corner count. */
int         hvol_outline(const HVol *v, float (*p)[2]);
/* HM5d1: a bay under a front gable (the inter-war's): its canted walls under a square gable (home_shell.c) */
int         home_bay_gabled(const HVol *v);
/* HM5d2: a bay under a pyramid cap (the tenement's, its sheet's panel 1): full height to the main's wall plate, then hipped
 * all round at a steep pitch over its own outline run back into the main's roof by home_bay_cap_back (so the cap's foot is
 * about square and it rises as a pyramid, its back buried in the main's front slope); its top (HVol.top) the cap's apex at
 * most, eaves + tan(pitch) * half its width */
int         home_bay_capped(const HVol *v);
float       home_bay_cap_back(const HVol *v);
/* The row's frame to the world. */
void        home_to_world(const HGraph *g, float x, float z, double *wx, double *wz);

/* The styles: names, regions and the pick (a row's, from its region and archetype; lat/lon split the
 * north-east's rowhouses and the East Asian countries). */
const char *home_style_name(int s);
int         home_style_region(int s);
int         home_style_find(int region, const char *name);   /* region -1: any; -1 if none */
int         home_style_pick(int region, int arch, double lat, double lon, uint32_t h);
int         home_style_pick_in(int region, int arch, double lat, double lon, uint32_t h, uint64_t only);   /* only: bits of HS_* */
int         home_style_storeys(int style, int arch, uint32_t h);   /* 1-4 (HOME_STOREYS_MAX) */
#define HOME_STOREYS_MAX 4
/* HM5d2: a plot's frontage (m) by style: the region's (home_yard), but a terrace of tenements' units are closes, a common
 * stair with two flats either side on every floor, 10-14 m; and the fewest units a row of the style takes (a terrace's 3,
 * two closes) */
void        home_style_frontage(int style, int arch, int region, float *lo, float *hi);
/* ...a plot's own, its unit's seed (`seed`: its first unit's) known: the colonial's design 3's owners on a lot of their own,
 * COL3_LOT0-COL3_LOT1 wide (its house, the lab's mock-up, needs it: the user, 2026-12-22; HM10b3b1: design 4's too, its
 * garage and the sunroom's reach past the far end; HM10b3b2: and 5's, its wide main and the converted wing), the rest the
 * style's */
void        home_plot_frontage(int style, int arch, int region, uint32_t seed, float *lo, float *hi);
#define COL3_LOT0 17.5f
#define COL3_LOT1 20.0f
int         home_style_min_units(int style, int arch);
/* A bare stoop at a front door (home_shell.c add_front and add_steps lay it, home_bound.c rails it): its landing's depth out
 * from the front wall at `front` (the front yard's depth), its risers and their tread down from the landing's front. HM5d2: a
 * tenement's run to the street (its sheet's panel 1: the steps up from the pavement over the area): the flight's foot at the
 * railings' line, the landing bridging the rest of the area. */
void        home_stoop(const HGraph *g, int u, float front, float *depth, float *tread, int *risers);
/* (snag 2026-12-01) the rise of unit u's front steps from a floor at P (over its footing) down to the ground at their foot
 * (HUnit.fall), its risers (0.18 m at most) and a riser's height */
static inline int home_step_risers(const HGraph *g, int u, double P, double *h) {
    const double R = P + (u >= 0 && u < g->nunit ? g->unit[u].fall : 0.0f);
    const int n = R > 0.22 ? (int)ceil(R / 0.18) : 0;
    if (h) *h = n ? R / n : 0.0;
    return n;
}
/* HM5d2: a window's head over its storey's floor: section 13.7's 2.15 m, a tenement's rising with its tall rooms (its sheet's
 * tall sashes); the shell, the insertions' windows and the walls' lists read the same */
static inline float home_win_head(const HGraph *g) {
    const float more = g->storeyH - 2.85f;
    /* (HM5n2c: and the brownstone's, its sheet's tall parlour sashes) */
    return (g->style == HS_TENEMENT || g->style == HS_ROWHOUSE) && more > 0.0f ? 2.15f + 0.85f * more : 2.15f;
}
/* The styles whose fronts stand on the street line (no front yard: the townhouse, shophouse, courtyard house,
 * colonial and self-built sheets), the plots' front 0 for them. */
int         home_style_street(int s);
/* The least pitch a style's roofs take (degrees): section 13.5's 25, a mid-century low house's 18 (docs/residential-target.md). */
float       home_style_min_pitch(int s);
const char *home_role_name(int role);
const char *home_roof_name(int roof);
const char *home_porch_name(int kind);
