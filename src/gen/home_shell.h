#pragma once
#include "home.h"
#include "house_surf.h"

/* The houses' shells (residential roadmap HM3a, ~/.claude/plans/residential-buildings.md; the target in
 * docs/residential-target.md, "Massing and parts").
 *
 * A house graph's volumes (home.h) become convex solids: each volume's body (its walls up to its roof's
 * planes), a slab for each plane of its roof (its covering on top, its soffit under, the fascia and the
 * verges' boards round its overhang), parapets and their copings, party walls standing up through a row's
 * roof where its units step with the ground, chimney stacks and their caps, steps, porch floors and posts;
 * and openings, solids carved out of a body (windows with their glass set back, doors, garage doors, a
 * recessed porch). Every face of a solid is clipped against every other solid it meets (constructive solid
 * geometry: the faces of a union, less the openings), so a wing's or an outrigger's roof runs into the main
 * one in valleys, a lean-to meets its wall, a stack comes up through the tiles, and nothing shows inside
 * anything else. Coplanar faces are settled by their normals: a face looking into another solid is inside
 * it; of two looking the same way the earlier solid's is kept.
 *
 * Two levels: HSH_NEAR, the near layer's shell (the eaves' depth, real openings, steps and posts: within
 * HOME_NEAR_DISTANCE), and HSH_FAR, the base layer's (walls and roof planes, stacks; windows painted on by
 * the shader), to the view distance. Everything is in the row's frame (home.h): x along the street, z in from
 * it, y up from the garden at the front wall. A row's units may stand at different heights (dy: unit u's
 * floor above the row's lowest), as a terrace steps up a slope. */

enum { HSH_NEAR = 0, HSH_FAR };

/* A unit's finishes (house_surf.h): its walls' (HW_*) and their colour, its roof's (HRM_*), its stacks', its
 * trim's, front door's and garage door's colours, its windows' glazing (HG_*) and size. A row was built as
 * one: its walls and roof are the row's, but owners repaint render and siding, and doors are their own. */
typedef struct HFinish {
    uint8_t wall, wallCol, roof, roofCol, flat, flatCol, stack, stackCol, trimCol, doorCol, garageCol, glazing, step;
    float   winW, winH;
    /* HM5b2d: a lower zone on its own walls (zoneFin 255: none): a finish below zoneTop (y over the garden), on the
     * street face alone if zoneFront; a street face of its own (frontFin 255: none); its render spalled (0-7), down
     * to clay block where under, else old brick */
    uint8_t zoneFin, zoneCol, zoneFront, frontFin, frontCol, spall, under;
    float   zoneTop;
} HFinish;
void home_finish(const HGraph *g, int unit, HFinish *f);
void home_lockup_finish(const HGraph *g, int unit, HFinish *f);   /* HM7b3 (home_lockup.c) */
void home_block_finish(const HGraph *g, int unit, HFinish *f);    /* HM8a (home_block.c) */

#define HSH_MAXV 32
typedef struct HShellFace {
    int      n;                       /* corners, convex, anticlockwise seen from in front */
    float    p[HSH_MAXV][3];          /* the row's frame, the row's lowest unit's floor at y = 0 + dy */
    float    uv[HSH_MAXV][2];
    float    nrm[3];
    uint8_t  surf, finish, colour;    /* HF_*, and params z, w (house_surf.h) */
    int8_t   unit;                    /* the unit it stands on (its base) */
    uint32_t aux;                     /* house_surf.h */
    /* HM6d1: params y's high bits (house_surf.h HOUSE_SURF_UPKEEP, _STREET, _STAIN: the consumer ors them over surf); a
     * stain face's weight at each corner, 0..127 (the normal's w) */
    uint8_t  wear;
    int8_t   wgt[HSH_MAXV];
    uint32_t tag;                     /* a tag face's (wear STAIN | STREET): its square's lower left corner, uv in cm (x | y << 12);
                                         its side in 2 cm is wgt */
} HShellFace;
typedef void (*HShellFn)(void *ctx, const HShellFace *f);

typedef struct HShellStats {
    int solids, openings, faces, tris;   /* faces and triangles emitted (a face of n corners is n - 2) */
    int windows, doors;
} HShellStats;

/* Builds graph g's shell at level lod, handing each face to fn. dy: each unit's floor over the row's lowest
 * (NULL: all level). st may be NULL. Thread-safe; allocates its working space. */
void home_shell(const HGraph *g, int lod, const float *dy, HShellFn fn, void *ctx, HShellStats *st);

/* A unit's reach: the highest point of anything of the house (its ridge, a stack's top), y in the graph's frame. */
float home_top(const HGraph *g);

/* HM6d2: the tiled coverings' grids (their courses and joints: tools/roof_courses.py, in their material files under assets/),
 * for the roofs' patches (src/gen/home_roof_wear.c). Read once, before any house is built (as the models are); a covering
 * whose grid is missing goes unpatched. dir: the assets' directory (NULL: beside the executable, then the working
 * directory). Returns how many were read. */
int home_roof_grids_load(const char *dir);

/* ---------------------------------------------------------------------------
 * The character layer (residential roadmap HM5; src/gen/home_character.c): the HM4 kit (pmodel_house.h) set
 * down on a near shell by a second grammar. Style, affluence and upkeep choose a set a unit (HCharSet); a row
 * or a pair is built as one, so its units share the row's set, and owners vary it (a replaced window or door,
 * their own gutters, shutters taken down, a loft conversion's dormer). The placement rules are checks with
 * logged repairs ("repair char-<rule>: ..."): downpipes at a corner or a party wall and clear of openings, bays
 * and porches; dormers clear of stacks, hips, valleys, party walls and the ridge; shutters, doorcases and
 * fanlights where the wall has room; quoins on free corners; a porch, canopy or doorcase over every front door.
 * ------------------------------------------------------------------------- */

/* upkeep (docs/residential-target.md "Upkeep": mostly kept, some tired, a few run-down, never derelict) */
enum { HK_KEPT = 0, HK_TIRED, HK_RUNDOWN };
enum { HCE_PLAIN = 0, HCE_BRACKETS, HCE_RAFTERS, HCE_CORBELS };   /* eaves (HM5b2c: the colonial's carved corbels) */
enum { HCC_NONE = 0, HCC_FLAT, HCC_GABLE,            /* a door canopy (the porch HP_CANOPY's) */
       HCC_HISASHI, HCC_HOOD,                        /* HM5b2: Japan's thin hood, the link house's aluminium one */
       HCC_CAST, HCC_TIN };                          /* HM5b2b: the shell's cast slab (home_canopy_cast); a tin awning */
/* HM5b2: Chinese and Korean ridge ends (HCharSet.ridgeEnd) */
enum { HRE_NONE = 0, HRE_CHINA, HRE_KOREA };
typedef struct HCharSet {
    uint8_t upkeep;                                  /* HK_KEPT .. HK_RUNDOWN */
    uint8_t frame, frameBack, sill, head, headBack;  /* the street's and the rest's windows: HK_FRAME_*, HK_SILL_*, HK_HEAD_* */
    uint8_t door, surround;                          /* HK_DOOR_*, HK_CASE_* */
    uint8_t gutter, rain, hopper;                    /* HK_GUTTER_* (255: none), HKR_*, a hopper head (else a swan neck) */
    uint8_t eaves, knees;                            /* HCE_*; knee braces under the gables' verges */
    uint8_t barge, finial, tudor, hung;              /* the street's gables: bargeboards (0, or 1 + HK_BARGE_*), a finial,
                                                        half-timbering; a band of hung tiles between the storeys */
    uint8_t ridge;                                   /* 0 none, 1 rolls, 2 crested */
    uint8_t quoins, string, plinth, cornice;         /* the front's reliefs */
    uint8_t shutters, grilles;                       /* HK_SHUT_* on the street's windows; grilles (1 the
                                                        ground floor's street windows, 2 every ground floor window) */
    uint8_t post, spandrels, balustrade, canopy;     /* porch posts (HK_POST_*), spandrels, a balustrade; HCC_* */
    uint8_t dormer, dormerBack;                      /* 0 none, or 1 + HK_DORMER_*: the street's slope, the back's */
    uint8_t rooflight, vent;                         /* on the back slope */
    uint8_t lean;                                    /* dressed again leaner: it came out over the budget (hs_dress) */
    /* HM5b2, the other regions' (docs/residential-target.md "The other regions' grammar"): */
    uint8_t grille;                                  /* HK_GRILLE_* the grilles take (grilles says which windows: 3 every
                                                        window of every storey, HM5b2b) */
    uint8_t cages;                                   /* China's blocks: upper windows caged (1 some, 2 most) */
    uint8_t frost;                                   /* Japan: frosted sliding windows at the back and in small openings */
    uint8_t headLow;                                 /* a head over the ground floor's street windows alone (HK_HEAD_*) */
    uint8_t ridgeEnd, eaveTiles;                     /* HRE_*: ridge ends; eave-end tiles along the eaves */
    uint8_t ornate;                                  /* the richer set (by affluence): a shophouse's Peranakan front */
    uint8_t pagar, lanterns, couplets, drums;        /* swing half doors; paper lanterns; couplets and the fu; drum stones */
    uint8_t slats, hazard, mailbox, carport, gableVent, crest, columns;
    /* HM5b2b, South Asia, the Middle East and Africa: */
    uint8_t jalousie;                                /* the share of a frame HK_FRAME_JALOUSIE's windows that are, in tenths
                                                        (the rest steel casements) */
    uint8_t pcBal, frieze, deco;                     /* a porch's balustrade precast and pierced; a fretwork frieze between its
                                                        columns; the Art Deco parapet's roundel */
    uint8_t awning, pcParapet;                       /* a tin awning over the shop; a precast balustrade on the deck's parapet */
    uint8_t archSurround, studded;                   /* the pointed arch's carved surround; the kit's studded leaves in a
                                                        pointed door */
    uint8_t girih, mash, wind, spouts;               /* a girih screen; a mashrabiya; a wind tower; waterspouts */
    uint8_t security, cctv;                          /* a barred security door; cameras on the gate's piers */
    /* HM5b2c, Southern Europe and Latin America: */
    uint8_t blinds;                                  /* tenths of the street windows with a roller blind let down (townhouse) */
    uint8_t pergola;                                 /* a pergola on the front (villa) */
    uint8_t strips;                                  /* the self-built's concrete frame bare on its front */
    uint8_t stoneArch, doorCrest;                    /* a round arched door's stone surround; a stucco crest over a square
                                                        door's reveal (the colonial's) */
    uint8_t leaded;                                  /* HM5d1: diamond leaded lights in the street's casements' top lights
                                                        (the inter-war's; HG_LEADED) */
    /* HM5n2a, North America: */
    uint8_t purlins, truss;                          /* purlins' ends under the verges; a stick truss in the street's gable */
    uint8_t dormerSide;                              /* the street dormer on a front-gabled main's side slope: 1 + HSIDE_W/E */
    uint8_t beams, screen;                           /* beams out under a flat roof's deep eaves; a breeze-block screen by the
                                                        door (the mid-century's) */
    /* HM5n2b1, the builder's colonial: */
    uint8_t dormerN;                                 /* the street's dormers over the window columns nearest the middle (0: 1) */
    uint8_t dentil;                                  /* a dentil cornice under the front eaves (the garage's too) */
    uint8_t ilantern;                                /* iron lanterns: bit 1 either side of the door, bit 2 by the garage's */
    /* HM5n2b2, the Spanish: */
    uint8_t tileEnds;                                /* barrel tiles' ends along the street's and the sides' eaves (a flat roof's:
                                                        along its front parapet's coping) */
    uint8_t spouts2;                                 /* a flat roof's waterspouts (canales) through its front parapet */
    /* HM5n2c, the triple-decker and the brownstone: */
    uint8_t hoods;                                   /* hoods on consoles over the street's windows (not a bay's): 1 flat cornice
                                                        hoods, 2 pedimented ones over the parlour floor's, flat above */
    uint8_t doorHood;                                /* the entrance's hood on long consoles (the canopy's place) */
    uint8_t region;                                  /* the style's PLAN_REGION_* */
} HCharSet;
enum { HK_POST_SQUARE = 0, HK_POST_TURNED, HK_POST_CRAFT, HK_POST_ROUND,
       HK_POST_TAPER,     /* HM5n2a: the craftsman's tapered column on its rubble pier's cap stone */
       HK_POST_BOXED };   /* HM5n2c: the triple-decker's boxed column, a deck of its porch stack high */
/* Unit u's upkeep (HK_*; pure: its set's, and its finishes' spalling) */
int  home_upkeep(const HGraph *g, int unit);
/* HM6b: what hangs behind graph g's windows (house_surf.h HWD_*: its region's, Japan's own) */
int  home_window_dress(const HGraph *g);
/* HM6b: a shop front's hours code (house_surf.h HOUSE_AUX_HOURS: noodle_bar.h nb_hours' codes, or HOUSE_SHOP_VACANT) from its
 * unit's seed; and its light's colour (noodle_bar.h NB_WHITE_*: 5000 or 3000 K), as house.glsl houseShop draws it */
uint8_t home_shop_hours(uint32_t unitSeed);
int  home_shop_white(uint32_t unitSeed);
/* HM6c1: unit u's house number (along its street, odd one side and even the other: house_surf.h HOUSE_NUM_BITS), its plate's
 * kind (HN_*) and size (m): what the dressing hangs by the door and the city writes into its seed */
int  home_unit_number(const HGraph *g, int unit);
int  home_number_kind(const HGraph *g, int unit);
void home_number_plate(const HGraph *g, int unit, float *w, float *h);
/* Unit u's set (pure: the shell and the city read the same). */
void home_char_set(const HGraph *g, int unit, HCharSet *s);
/* A unit's kit instances' budget (HM5: 230 a house; HM5d2: a tenement close its frontage's share) */
int  home_kit_budget(const HGraph *g, int unit);
/* A unit's kit instances' flags (house_surf.h HOUSE_KIT_*) and part byte (its roof). */
uint16_t home_kit_flags(const HGraph *g, int unit, uint8_t *part);

/* the rules the dressing checks, for its repairs' counts */
/* ...and HM5c1's retrofit kit: panels and canopies, tanks, risers, what goes on a wall (meters, lights, gates, vines),
 * a flat roof's terrace (railings, screens, trailing plants, razor wire) */
enum { HDR_DOWNPIPE = 0, HDR_DORMER, HDR_SHUTTERS, HDR_DOORCASE, HDR_QUOINS, HDR_CANOPY, HDR_PORCH, HDR_BARGE, HDR_BUDGET,
       HDR_SOLAR, HDR_TANK, HDR_RISER, HDR_WALLKIT, HDR_TERRACE,
       HDR_REGION,   /* HM5b2: a region's piece with no room (a car porch, an amado, a slat screen) */
       HDR_COUNT };
const char *home_dress_rule(int r);
typedef struct HDressStats {
    int instances;                 /* placed */
    int maxUnit;                   /* the most on one unit */
    int repairs[HDR_COUNT];
    int windows, doors, gutters, pipes, dormers, stacks;
    int retrofit;                  /* HM5c1: the retrofit kit's instances (of instances) */
    int balconies;                 /* HM5e2: balconies dressed */
    int inserts;                   /* HM5c2: insertions dressed */
    int patches, slips, laid;      /* HM6d2: the roofs' patches and slipped tiles recorded, and those laid on their slopes */
    int drips;                     /* HM6d2: the condensers' drips recorded */
    int backs;                     /* HM7b1b: the boundaries behind (fence bays, posts, spikes, the doors and gates): yard
                                    * furniture growing with the plot, counted apart from the house's budget */
    int things;                    /* HM7b2: the yards' sheds, lines, dryers, bottles and drums, apart from the budget too */
    int runs, runTank;             /* HM10b1: North America's service runs set down, and those into a tank */
    int runSlope, runWall;         /* ...those into a roof's slope, and into the wall under its soffit */
    int runInst;                   /* ...the kit instances they set down */
    int tdDrums, tdCrown;          /* HM10b2a: the triple-decker's drums dressed, and the crown pipes round them */
    int td2Runs, td2Corner;        /* ...the concrete fronts' runs, and those up a side wall at its front corner */
} HDressStats;
/* Where a dressing goes: a modelling builder (its instance list, or its mesh with the modules built in), the
 * row's frame to the mesh's (x scaled by sx: -1 for a mirrored row; the kit itself is never mirrored), each
 * instance's unit (grown alongside pm->inst), the log for its repairs. */
typedef struct HDress {
    struct Pm *pm;
    float      sx;
    uint8_t   *unit;
    uint16_t  *leaf;               /* HM7b1c: each instance's gate leaf (HLeaf.tag; 0 none), as unit */
    uint32_t   capUnit;
    BLog      *log;
    HDressStats st;
} HDress;

/* The near shell dressed (HM5): as home_shell(HSH_NEAR) with the shell made ready for the kit (openings sized to
 * its frames, glass painted bars only past the kit's reach, stack caps, porch posts and door canopies left to
 * it), then the kit set down through D. */
void home_shell_kit(const HGraph *g, const float *dy, HShellFn fn, void *ctx, HShellStats *st, HDress *D);
