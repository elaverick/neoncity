#pragma once
#include <stdint.h>

/* The procedural modelling kit (street vendor rework, NB1): detailed geometry
 * built in code, for the noodle bar slice and the street food after it.
 *
 * Everything is an indexed triangle mesh in metres, y up, with smooth or hard
 * normals as the shape asks, metre UVs, a material per part (PMAT_*), and two
 * per-vertex terms baked from the mesh's own geometry: occlusion (how open
 * the vertex is to the sky of its normal's hemisphere) and wear (convex edges
 * high, concave corners low; where paint chips and grime gathers).
 *
 * Primitives (pmodel.c): boxes, bevelled and chamfered boxes, the lathe (a
 * profile turned round a circle or a rounded rectangle), the sweep (a section
 * along a path, mitred or smooth, open or closed, capped), extruded polygons,
 * and paths (fillets, catenaries, arcs). Parts (pmodel_parts.c): sheet panels
 * with laps and rivet rows, corrugated sheet, the ribbed barrel hood (straight
 * or wrapping a corner), pipes with bends and flanges, cables and bundles,
 * grates and grilles. The module library (pmodel_kit.c): the small parts
 * (knobs, gauges, switches, valves, brackets, bolts, insulators), the
 * stools, pots, pans, bowls, jars, bottles, utensils, burners, gas bottles,
 * the fan and the power panel, each at three levels of detail (PM_LOD_*).
 *
 * A builder (Pm) writes into a mesh through a transform stack. pm_place puts
 * a library module down: into the builder's instance list if it has one
 * (NB2 draws those instanced), else built into the mesh in place. */

enum { PM_LOD0 = 0, PM_LOD1, PM_LOD2, PM_LODS };   /* near (to 8 m), mid (to 30 m), far (to 120 m) */

/* Materials: what each part is made of. NB3 bound them to authored sets
 * (assets/materials/kit_*.json, PM_MAT_SET below; shaders/city/kit.glsl
 * shadeKit samples them); the glass, the glazes, the printed faces and the
 * food stay procedural. New ones go on the end: the library's vertices and
 * the shader's tables are indexed by them. */
enum {
    PMAT_RUST = 0,     /* the hood's bare metal: rusted sheet, galvanised or plain steel by the vendor (kit.glsl) */
    PMAT_PLATE,        /* the vendor's body coat of paint: counter fronts, walls outside, the column */
    PMAT_STAINLESS,    /* worn stainless: counter top, the kitchen's lining, bench, shelves, brackets, fan, panel */
    PMAT_COPPER,       /* tarnished copper: stock pots, the gas line */
    PMAT_CAST_IRON,    /* grates, burners */
    PMAT_PAINTED,      /* the vendor's trim coat: posts, the fascia, stool bases, the A-frame */
    PMAT_TILE,         /* small white tiles, dirty grout */
    PMAT_RUBBER,       /* stool seats, cable sheaths, grips */
    PMAT_ENAMEL,       /* bowls, the rice cooker */
    PMAT_GLASS,        /* gauge faces' glass, jars, bottles */
    PMAT_BRASS,        /* the bell, valve bodies, fittings */
    PMAT_TIMBER,       /* handles, the A-frame */
    PMAT_CHALK,        /* the menu board */
    PMAT_CERAMIC,      /* insulators */
    PMAT_BAMBOO,       /* steamers, spider handles */
    PMAT_PAPER,        /* labels, hand-written cards */
    PMAT_PLASTIC,      /* knobs, switch bodies, black */
    PMAT_GALV,         /* galvanised: corrugated sheet, conduit, clips */
    PMAT_STEEL,        /* bare dark steel: ribs, angle, bolts, rails */
    PMAT_DIAL,         /* a gauge's or a dial's printed face */
    PMAT_RED,          /* painted red: needles, valve wheels, gas bottles */
    PMAT_BROTH,        /* food: broth's surface */
    PMAT_NOODLE,
    PMAT_CURRY,
    PMAT_RICE,
    PMAT_OIL,          /* chilli oil in a jar */
    PMAT_GINGER,       /* pickled ginger */
    PMAT_RUST_STEEL,   /* rusting grey steel sheet (unused by the bar since NB4b: services, later) */
    PMAT_CHEQUER,      /* chequer (diamond) plate: the floor behind the counter, steps */
    PMAT_LINING,       /* brushed stainless sheet: the kitchen's lining (NB4b) */
    /* NB6: what glows (kit.glsl draws its light; none of them casts a shadow, pm_module_casts) */
    PMAT_TUBE,         /* a lit tube or batten's diffuser: white by the vendor (its flags' glow bits) */
    PMAT_NEON,         /* neon glass: its colour and flicker in the instance's flags' glow bits */
    PMAT_FLAME,        /* a gas burner's blue flame */
    PMAT_BULB,         /* a warm lamp's glass */
    PMAT_SIGN_FAR,     /* the far shell's icon face: its neon's colour spread thin over the face */
    /* SF1: the street-food trades' food (kit.glsl kitFood) and the coals' glow */
    PMAT_MEAT,         /* grilled or roast meat: skewers, the spit's cone, patties, sausages */
    PMAT_DOUGH,        /* steamed dough: dumplings and bao */
    PMAT_BREAD,        /* toasted and baked: buns, flatbreads, tortillas, crepes */
    PMAT_FRIED,        /* golden batter and fries */
    PMAT_FRYOIL,       /* a fryer's hot oil */
    PMAT_CHESTNUT,     /* roast chestnuts' and sweet potatoes' skins */
    PMAT_GREENS,       /* herbs, leaves and sprouts */
    PMAT_SAUCE,        /* salsa and chilli sauce */
    PMAT_GRIT,         /* the black grit chestnuts roast in, ash */
    PMAT_EMBER,        /* glowing charcoal (it glows: kitGlow) */
    PMAT_RADIANT,      /* a spit's infrared ceramic tiles, glowing (kitGlow; its uv a tile's own metres from its middle) */
    /* SF2: the forms */
    PMAT_GLAZING,      /* window glass over real geometry (kit.glsl: the lobbies' paneCoverage); casts and shuts in nothing */
    PMAT_WINDOW_FAR,   /* the far shell's window: the kitchen's light behind it (it glows: kitGlow) */
    /* SF4: hours */
    PMAT_SHUTTER,      /* a roller shutter's slats (shutter.json, mapped on the curtain's plane in world metres: kit.glsl) */
    /* HM4: the houses' character kit (pmodel_house.c). Drawn by the houses' own shading (shaders/city/house.glsl
     * shadeHouseKit), so a sill or a soldier course matches the shell's walls: their colours come from the
     * instance (house_surf.h HOUSE_KIT_*: the unit's trim, door, brick, stone and roof), not the vendors' coats. */
    PMAT_HTRIM,        /* painted timber trim: frames, boards, brackets, posts, doorcases (the unit's trim colour) */
    PMAT_HDOOR,        /* a front door's or a shutter's paint (the unit's door colour) */
    PMAT_HSTONE,       /* dressed stone: sills, lintels, keystones, quoins, string courses, plinths (the unit's stone) */
    PMAT_HBRICK,       /* brick: soldier courses, arches, corbelled caps, piers (the unit's brick) */
    PMAT_HCLAY,        /* terracotta: chimney pots, ridge tiles, finials' bases */
    PMAT_HTILE,        /* hung clay tiles (house_clay) */
    PMAT_HRAIN,        /* rainwater goods: gutters, downpipes, hoppers (black, white, grey or brown: the instance's) */
    PMAT_HLEAD,        /* lead and zinc: flashings, a flat dormer's or canopy's top, cowls */
    PMAT_HIRON,        /* black ironmongery: grilles, door furniture, brackets, a rooflight's frame */
    PMAT_HPLANT,       /* (none left: the blob plants went 2026-12-20; kept for the shaders' numbering) */
    PMAT_HGLASS,       /* glass the kit carries itself (dormers, fanlights, a door's lights): the shells' glass */
    PMAT_HTIMBER,      /* dark stained timber: half-timbering, exposed rafters */
    PMAT_HUPVC,        /* white plastic: replacement windows and doors */
    PMAT_HROOF,        /* the unit's roof covering (a dormer's or a canopy's roof and cheeks): the shell's roof sets */
    PMAT_HCEMENT,      /* cement and concrete: flaunching, post-war sills and lintels */
    /* HM5c1: the shared retrofit kit (pmodel_retrofit.c), shaded there too */
    PMAT_HGALV,        /* galvanised and grey-painted steel: frames, stands, posts, rails, conduit, masts, razor wire */
    PMAT_HCOPPER,      /* copper pipes, tarnished, a little verdigris */
    PMAT_HPOLY,        /* rotomoulded tank plastic: black, a few blue or green */
    PMAT_HSOLAR,       /* a solar panel's cells under glass (its uv the panel's metres: the cell grid) */
    PMAT_HBREEZE,      /* breeze blocks and pierced concrete, pale, some painted */
    PMAT_HBLOOM,       /* (none left, as PMAT_HPLANT: the troughs' flowers) */
    PMAT_HLED,         /* an LED strip's or a downlight's diffuser: warm white by night (it glows) */
    PMAT_HLAMP,        /* a lantern's or a bulkhead's glass: a warm lamp by night (it glows) */
    /* HMv: the vines */
    PMAT_HVINE,        /* a climbing plant's card: the vine atlas (vine.json) in steep parallax down to its wall, cut where nothing
                          grows (house.glsl shadeVine); its species in the instance's part (HR_VINE_*). Drawn last (pm_module_cut) */
    /* HM5b1a: the other regions' kit (pmodel_region.c), East and South-East Asia */
    PMAT_HALU,         /* anodised aluminium: silver, bronze or black by the house (Japanese sashes, hoods, mailboxes) */
    PMAT_HPAPER,       /* red paper with gold or black characters, faded (couplets; the vertex's piece 1: one big character) */
    PMAT_HLANTERN,     /* a red paper lantern's body: lit from inside by night (it glows), red paper by day */
    PMAT_HHAZARD,      /* yellow and black hazard stripes, scuffed (pilotis columns' sleeves) */
    PMAT_HCANVAS,      /* striped awning canvas, faded and grimed (two colours by the house) */
    PMAT_HFROST,       /* milky frosted glass, polycarbonate, paper behind a lattice; the vertex's piece 1: a window's, lit by night */
    /* HM5b1b: South Asia, the Middle East and Africa */
    PMAT_HTIN,         /* corrugated tin: galvanised going to rust, some painted and faded (awnings) */
    PMAT_HSOIL,        /* HM5n3a: a raised bed's bare soil, damp, a little bark and grit (the terrain's land_soil grain) */
    PMAT_HNUMBER,      /* HM6c1: a house number's plate (its face the vertex's piece 1: the number in the instance's seed) */
    /* HM6c2: the street's */
    PMAT_HBIN,         /* bin plastic and sack film: the vertex's piece the part (0 body, 1 lid, 2 tyre, 3 dark steel), the
                          instance's part its colours (house.glsl: the body's low four bits, the lid's high four) */
    PMAT_HUTIL,        /* the poles' own: the vertex's piece 0 weathered creosoted timber, 1 porcelain, 2 a transformer's grey paint */
    PMAT_HTARP,        /* HM6d2: a roof's weights and cover: the vertex's piece 0 a tarp's woven plastic (its colour the instance's),
                          1 a tyre's rubber, 2 a sandbag's woven polypropylene */
    PMAT_HFENCE,       /* HM7b1b: fence timber: the vertex's piece 0 boards, 1 posts, rails and frames; the instance's part its stain
                          (HFENCE_STAIN bits), a newer panel's (HFENCE_NEW) */
    PMAT_HSPIKE,       /* HM7b1b: wall-top spikes: piece 0 the steel plates (rust in spots), 1 their mortar bed, 2 the plates' framed faces */
    PMAT_HCHAIN,       /* HM7b1b: chain-link's card: its wire's diamonds drawn and the holes cut in the shader (a cut material, as the
                          vines'); the instance's part: HCHAIN_* (galvanised, rusting, green plastic-coated) */
    PMAT_HYARD,        /* HM7b2: the yards' things: the vertex's piece 0 painted steel, 1 mineral felt, 2 rotomoulded plastic, 3 black
                          plastic and rubber, 4 a washing line's coated wire, 5 pegs; the paint's and plastic's colours the instance's
                          part (pmodel_retrofit.h HYARD_*, HYP_*) */
    PMAT_HOWN,         /* HM8b2: the blocks' owners' things: the vertex's piece 0 a light's frame (uPVC, brown, aluminium, painted
                          timber), 1 a sheet or board panel (profiled sheet, lap siding, boards, flat sheet; its colour), 2 the gas
                          main's yellow paint, 3 fibre-cement, 4 a water tower's staves, 5 a condenser's or window unit's casing, 6 a
                          fan's dark recess, 7 a water tower's roof; the instance's part the owner's kind and colour (HOWN_*) */
    PMAT_HAIRCON,      /* (snag 2026-12-15) the street's aircon.glb as a kit module (PMK_R_AIRCON): its own baked maps (PBR_AIRCON)
                          over its atlas uv, shaded as the street's props are (props.glsl shadeProp) */
    /* the urban pod (models.h PM_POD_*, pmodel_retrofit.c m_v_pod_*): its body and its doors by their own baked maps
     * (PBR_URBAN_POD, PBR_URBAN_POD_DOOR) as the props are; its glass painted (house.glsl), drawn blended after the
     * rest of the scene (pm_module_glass) */
    PMAT_POD, PMAT_POD_DOOR, PMAT_POD_GLASS,
    PMAT_OFFICE,       /* the office floors' furniture (pmodel_office.c): what it is made of, the vertex's piece (OM_*), by the
                          models' own baked maps (shaders/city/office.glsl) */
    PMAT_COUNT
};
/* PMAT_OFFICE's vertex pieces: the models' in their own order (models.h OP_*), then the rest. shaders/office_tables.glsl's numbers. */
enum { OM_SCREEN = 14, OM_SOFA, OM_PRINT, OM_RUG, OM_TROFFER, OM_GLOW, OM_METAL, OM_MUG, OM_PLAIN, OM_GLASS,
       OM_LEAF, OM_BARK = OM_LEAF + 6,
       OM_TABLE_LAMP = 40, OM_SHADE, OM_LIFT,
       OM_NIXIE /* a lift's indicator: its plate, for 1 to 3 figures, */, OM_NIXIE_SCREW = OM_NIXIE + 3, OM_NIXIE_TUBE /* and its tubes' glasses: the units', the tens', the hundreds', the arrow's */, OM_NIXIE_END = OM_NIXIE_TUBE + 4,
       OM_SIGN = OM_NIXIE_END /* EI9c: a sign's face (PMK_O_SIGN) */,
       OM_FINISH = 64 /* and + OFFICE_PLAIN_*: a piece of one of those finishes, whatever the instance's part */ };   /* a plant's, by its leaf's shape (plant.h LS_*) and its stem's stuff (WM_*) */
/* An office instance's part: a model's look; what a card or a book shows (a cell of the office_print atlas, tools/office_pack.py);
 * what a screen shows (0..3); a plain box's colour; a light's temperature (0 2700 K, 1 3000, 2 4000, 3 6500). Its flags' bit 0: lit. */
enum { OFFICE_PRINT_PAPER = 0, OFFICE_PRINT_CHART = 4, OFFICE_PRINT_BOOK = 10 };   /* 4 papers, 6 charts, 7 books */
enum { OFFICE_PLAIN_CARPET = 0, OFFICE_PLAIN_WALL, OFFICE_PLAIN_CEILING, OFFICE_PLAIN_DARK, OFFICE_PLAIN_WOOD, OFFICE_PLAIN_PALE,
       /* EI4a: the floors' own (src/office/floor_build.c; office_tables.glsl OFFICE_PLAIN) */
       OFFICE_PLAIN_FLOOR, OFFICE_PLAIN_SLAB, OFFICE_PLAIN_CORE, OFFICE_PLAIN_CONCRETE, OFFICE_PLAIN_DUCT, OFFICE_PLAIN_TRAY, OFFICE_PLAIN_PIPE,
       OFFICE_PLAIN_WIRE, OFFICE_PLAIN_MULLION, OFFICE_PLAIN_DOOR, OFFICE_PLAIN_STEEL, OFFICE_PLAIN_MARBLE, OFFICE_PLAIN_CANVAS, OFFICE_PLAIN_INK,
       OFFICE_PLAIN_POT = OFFICE_PLAIN_INK + 5, OFFICE_PLAIN_SOIL,
       OFFICE_PLAIN_TRUNK, OFFICE_PLAIN_TILE, OFFICE_PLAIN_TEE, OFFICE_PLAIN_EDGE,   /* the lights' trunking; a suspended ceiling's tiles, their grid, its edge */
       OFFICE_PLAIN_STONE, OFFICE_PLAIN_CLAD, OFFICE_PLAIN_GLAZED, OFFICE_PLAIN_COUNT };   /* EI9c: the tower's lobby's own floor and its core's cladding (shaders/city/lobby.glsl; the instance's seed the tower's); a lavatory's tiles */
#define OFFICE_PLANTS  6       /* PMK_O_PLANT + plant.h's PS_*, one of each */
#define OFFICE_PLANT_H 1.55f   /* as tall as this over its soil: an instance is scaled to its own */
/* shaders/city/house.glsl's numbers for them */
_Static_assert(PMAT_HAIRCON == 90 && PMAT_POD == 91 && PMAT_POD_GLASS == 93, "house.glsl's PMAT_HAIRCON and PMAT_POD* are these");
/* An instance's flags: bit 0 lit; and for a plain box (OM_PLAIN), its finish goes with it as it moves (a lift's leaves), laid from
 * its own middle and not the world's (kit.vert, office.glsl officeBox) */
#define OFFICE_LIT_MOVES 2
_Static_assert(PMAT_OFFICE == 94 && OM_PLAIN == 22 && OM_LEAF == 24 && OFFICE_PLAIN_COUNT == 33 && OM_TABLE_LAMP == 40 && OM_NIXIE == 43 && OM_NIXIE_END == 51 && OM_FINISH == 64, "office_tables.glsl's PMAT_OFFICE and OM_* are these");

/* The authored material each PMAT_* is drawn with (its file's name in
 * assets/materials/, without .json), or NULL where the shader paints it.
 * shaders/city/kit.glsl's kitSet mirrors it (and draws a share of the
 * copper pots with kit_copper_patina); pmodel_lab checks that no one set
 * covers most of a vendor. */
extern const char *const PM_MAT_SET[PMAT_COUNT];
extern const char *const PM_MAT_NAME[PMAT_COUNT];

typedef struct PmVertex {
    float   p[3], n[3], uv[2];   /* uv in metres along the surface */
    uint8_t mat;                 /* PMAT_* */
    uint8_t occ;                 /* 255: open to the whole hemisphere; 0: shut in */
    uint8_t wear;                /* 128 flat; up to 255 on convex edges, down to 0 in concave corners */
    uint8_t part;                /* which piece (panel, rib...): per-part variation in the shader */
} PmVertex;

typedef struct PmMesh {
    PmVertex *v;
    uint32_t *idx;
    uint16_t *shell;             /* per vertex: the primitive it came from (closure checks; CPU only) */
    uint32_t  nv, ni, capv, capi;
} PmMesh;

/* A library module set down: a row-major 3x4 transform (x' = M x + t, the
 * translation in [3], [7], [11]), its module and a tint seed. */
/* show (SF4): when the instance is seen, by the vendor's hours (src/gen/noodle_bar.h NB_SHOW_*: always, open, shut) */
typedef struct PmInstance { float xf[12]; uint16_t module; uint8_t part, show; } PmInstance;
typedef struct PmInstances { PmInstance *v; uint32_t n, cap; } PmInstances;

#define PM_STACK 24
typedef struct Pm {
    PmMesh      *out;
    PmInstances *inst;           /* NULL: modules are built into out */
    int          lod;            /* PM_LOD* */
    float        support;        /* support loops this far beside creases (0: none); set by level */
    float        maxlen;         /* lathe profiles' edges split to at most this (0: not); set by level */
    uint8_t      mat, part;
    uint8_t      show;           /* SF4: what pm_place gives the instances it lists (NB_SHOW_*) */
    uint16_t     shell;          /* bumped by each primitive */
    float        xf[12];
    float        stack[PM_STACK][12];
    int          depth;
} Pm;

/* ----------------------------------------------------------------- core --- */
void pm_begin(Pm *pm, PmMesh *out, PmInstances *inst, int lod);
void pm_mesh_free(PmMesh *m);
void pm_inst_free(PmInstances *l);
void pm_push(Pm *pm);
void pm_pop(Pm *pm);
void pm_translate(Pm *pm, float x, float y, float z);
void pm_rotate_x(Pm *pm, float a);
void pm_rotate_y(Pm *pm, float a);
void pm_rotate_z(Pm *pm, float a);
void pm_scale(Pm *pm, float sx, float sy, float sz);
/* Multiplies by a frame: local x, y, z go to ex, ey, ez (need not be unit), the origin to o. */
void pm_frame(Pm *pm, const float o[3], const float ex[3], const float ey[3], const float ez[3]);
/* Aims local +y along a to b and moves the origin to a (local x chosen square to it, towards `side` if given). */
void pm_aim_y(Pm *pm, const float a[3], const float b[3], const float *side);
static inline void pm_mat(Pm *pm, int mat) { pm->mat = (uint8_t)mat; }

/* Raw emission, in local coordinates (transformed on the way in). */
uint32_t pm_vert(Pm *pm, const float p[3], const float n[3], float u, float v);
/* A triangle; wound to agree with its vertices' normals; dropped if degenerate. */
void pm_tri(Pm *pm, uint32_t a, uint32_t b, uint32_t c);
void pm_quad(Pm *pm, uint32_t a, uint32_t b, uint32_t c, uint32_t d);
/* Makes the triangles from (v0, i0) on flat-shaded: each its own vertices, face normals. */
void pm_flatten(Pm *pm, uint32_t v0, uint32_t i0);

/* ------------------------------------------------------------- primitives --- */
/* An axis box, flat faces, metre UVs per face. */
void pm_box(Pm *pm, float x0, float y0, float z0, float x1, float y1, float z1);
/* A box of half sizes h round c with its edges bevelled by b: segs 1 is a flat chamfer, more a
 * round (reduced with the level of detail; b 0 is a plain box). */
void pm_bbox(Pm *pm, const float c[3], const float h[3], float b, int segs);
/* A beam from a to b: a w x h bevelled box, its h side towards `up` (NULL: world y, or x if vertical). */
void pm_beam(Pm *pm, const float a[3], const float b[3], float w, float h, float bevel, const float *up);

/* The lathe: a profile (r out from the axis, y up the axis; counter-clockwise in (r, y), so
 * from the bottom out and up the outside) turned round local +y. hx, hz: half lengths of the
 * straight sides of a rounded rectangle the profile is turned round (0, 0: a circle). segs:
 * round the whole turn (each corner gets a quarter). A point turning more than 40 degrees, or
 * marked hard, gets a crease. r 0 at either end closes it (a pole, or a flat cap). */
typedef struct PmProf { float r, y; uint8_t hard; } PmProf;
void pm_lathe(Pm *pm, const PmProf *prof, int n, int segs, float hx, float hz);
/* The profile of a turned shell: the outside given (bottom on the axis to the rim), the inside
 * offset by t, joined round the rim (rim_r: the lip's roll, 0 for square); out: 2n + rim points. */
int  pm_prof_shell(const PmProf *outside, int n, float t, float rim_r, int rim_segs, PmProf *out, int cap);
/* Lathe segments for the level: base at LOD0, two thirds, a third (at least min). */
int  pm_segs(const Pm *pm, int base, int min);

/* Paths: points with a sharp flag (a mitre, normals split) or smooth. */
typedef struct PmPath { float (*p)[3]; uint8_t *sharp; int n, cap; int closed; } PmPath;
void pm_path_init(PmPath *pa, int cap);
void pm_path_free(PmPath *pa);
void pm_path_add(PmPath *pa, float x, float y, float z, int sharp);
/* Rounds each interior corner of `in` with an arc of radius r (segs per right angle). */
void pm_path_fillet(const PmPath *in, float r, int segs, PmPath *out);
/* A hanging cable from a to b sagging `sag` at its middle (a parabola), n segments. */
void pm_path_catenary(PmPath *out, const float a[3], const float b[3], float sag, int n);
/* An arc round centre c in the plane of unit axes ex, ey: radius r, angles a0..a1, n segments. */
void pm_path_arc(PmPath *out, const float c[3], const float ex[3], const float ey[3], float r, float a0, float a1, int n);

/* Sections: 2D points (x, y), counter-clockwise for a closed section; hard flags as the lathe's. */
typedef struct PmSect { float p[64][2]; uint8_t hard[64]; int n; int closed; } PmSect;
void pm_sect_circle(PmSect *s, float r, int segs);
void pm_sect_rect(PmSect *s, float w, float h, float bevel);   /* centred; bevel: chamfered corners */
/* The sweep: section s carried along path pa. The section's x goes to cross(tangent, up), its y
 * to cross(x, tangent): up-ish, from `up` (NULL: world y) at the start, transported along.
 * caps: bit 0 the start, bit 1 the end (closed sections on open paths). */
void pm_sweep(Pm *pm, const PmPath *pa, const PmSect *s, const float *up, int caps);
/* A tube of radius r along a path (segs round, by level). */
void pm_tube(Pm *pm, const PmPath *pa, float r, int segs, int caps);
/* A polygon (counter-clockwise in local x, y) extruded along z from z0 to z1, capped. */
void pm_extrude(Pm *pm, const float (*poly)[2], int n, float z0, float z1);
/* A torus in the local xz plane round the y axis: ring radius R, tube r. */
void pm_torus(Pm *pm, float R, float r, int segs, int tsegs);
/* A disc facing +y at height y (one-sided), radius r. */
void pm_disc(Pm *pm, float y, float r, int segs);
/* A cylinder up local y from y0 to y1, radius r, capped. */
void pm_cyl(Pm *pm, float y0, float y1, float r, int segs);

/* Ear-clips a simple polygon (either winding); writes 3 (n - 2) indices, returns the triangles. */
int  pm_triangulate(const float (*poly)[2], int n, uint32_t *out);

/* ----------------------------------------------------------------- parts --- */
/* A row of rivet heads from a to b on a surface facing nrm, at pitch (rows as library modules). */
void pm_rivet_row(Pm *pm, const float a[3], const float b[3], const float nrm[3], float pitch);
/* A wall of lapped sheets in local x (0..w), y (0..h), facing +z: sheets ~sheet_w wide lapped 25
 * mm, each proud of the last by its thickness; rivet rows along laps and edges (LOD0-1). */
void pm_sheet_wall(Pm *pm, float w, float h, float sheet_w, float thick, int rivets);
/* Corrugated sheet in local x (0..w across the corrugations), y (0..h along them), z its depth. */
void pm_corrugated(Pm *pm, float w, float h, float pitch, float depth, float thick);

/* The ribbed barrel hood. Its spine is the line along the host wall (a polyline in xz at y 0:
 * straight, or turning a corner), the hood reaching out to the spine's left-hand side
 * (cross(direction, up)). */
typedef struct PmHood {
    float spine[4][2]; int nspine; /* x, z */
    float span;                    /* out from the wall to the lip */
    float spring;                  /* the lip's height */
    float rise;                    /* the top's height over the lip, at the wall */
    float curl;                    /* how far round the arc turns, radians (~1.2) */
    float pitch;                   /* rib pitch */
    float rib_w, rib_h;            /* rib section */
    float thick;                   /* sheet */
    float lip_r;                   /* the rolled lip */
    float fascia_h;                /* the fascia's height under the lip (0: none) */
    int   ends;                    /* close the ends with plates (tympana) */
} PmHood;
void pm_hood_default(PmHood *h, float length, float span);
/* Builds the hood; returns the number of bays. */
int  pm_hood(Pm *pm, const PmHood *h);
/* A point on the hood's sheet: along the spine s (metres), round the arc t (0 the wall, 1 the lip). */
void pm_hood_point(const PmHood *h, float s, float t, float out[3]);

/* A pipe along a polyline (bends filleted at bend_r), radius r; flanges (bit 0 start, bit 1 end,
 * bit 2 at each bend's ends) with their bolts at LOD0. */
void pm_pipe(Pm *pm, const PmPath *pa, float r, float bend_r, int flanges);
/* A cable from a to b with sag; a bundle of n with ties every ~0.4 m. */
void pm_cable(Pm *pm, const float a[3], const float b[3], float sag, float r);
void pm_cable_bundle(Pm *pm, const float a[3], const float b[3], float sag, int n, float r, uint32_t seed);
/* A burner's cast-iron grate, w square, bars of `bar` (centred, standing on y 0). */
void pm_grate(Pm *pm, float w, float bar);
/* A round grille (rings and spokes) radius r in the xy plane, facing +z. */
void pm_grille_round(Pm *pm, float r, float wire, int rings, int spokes);
/* A rectangular bar grille w x h in the xy plane, facing +z. */
void pm_grille_bars(Pm *pm, float w, float h, float bar, float pitch);

/* ---------------------------------------------------------------- modules --- */
enum {
    PMK_RIVET = 0, PMK_RIVET_ROW4, PMK_RIVET_ROW10, PMK_BOLT, PMK_NUT_WASHER, PMK_KNOB, PMK_TOGGLE, PMK_GAUGE,
    PMK_VALVE_WHEEL, PMK_VALVE_LEVER, PMK_BRACKET, PMK_SADDLE, PMK_INSULATOR, PMK_BELL,
    PMK_STOOL, PMK_STOCKPOT_S, PMK_STOCKPOT_L, PMK_LID, PMK_BOWL_STACK, PMK_JAR_OIL, PMK_JAR_GINGER, PMK_BOTTLE,
    PMK_BURNER, PMK_GRATE, PMK_WOK_BURNER, PMK_STEAMER, PMK_GN_PAN, PMK_GN_PAN_OPEN, PMK_RICE_COOKER,
    PMK_LADLE, PMK_SPIDER, PMK_SPATULA, PMK_CLEAVER, PMK_S_HOOK, PMK_UTENSIL_RAIL,
    PMK_GAS_13, PMK_GAS_47, PMK_FAN, PMK_POWER_PANEL, PMK_SHELF_BRACKET, PMK_A_FRAME,
    /* NB5, the cooking line */
    PMK_WOK, PMK_NOODLE_BASKET, PMK_SAUCEPAN, PMK_CHOP_BLOCK, PMK_CHOPSTICKS, PMK_POWER_STRIP, PMK_REGULATOR,
    /* NB6, light and signs: neon icons (bent tube, facing +z, a 0.36 m square centred on the origin; the
     * housing's back at z -0.03), the burners' flames (on the burner's origin), the kitchen's lamp */
    PMK_ICON_BOWL, PMK_ICON_CHOPSTICKS, PMK_ICON_STEAM, PMK_ICON_CUP, PMK_FLAME_RING, PMK_FLAME_JET, PMK_LAMP,
    /* SF1, the street-food trades (pmodel_food.c): the stations, which stand on the range's flat top (their foot
     * on y 0, centred, their front +z towards the cook), and what they cook */
    PMK_CHAR_GRILL, PMK_SKEWERS, PMK_SKEWER_TRAY, PMK_SPIT, PMK_GRIDDLE, PMK_GRIDDLE_S, PMK_PATTY, PMK_SAUSAGE,
    PMK_BUN, PMK_BREAD_STACK, PMK_TORTILLA, PMK_FRYER, PMK_FRY_BASKET, PMK_FRIED_TRAY, PMK_CREPE_PLATE, PMK_CREPE,
    PMK_CREPE_RAKE, PMK_URN, PMK_ESPRESSO, PMK_CUP_STACK, PMK_CHESTNUT_WOK, PMK_ROAST_PAN, PMK_DUMPLING_TRAY,
    PMK_GN_GREENS, PMK_GN_MEAT, PMK_GN_SAUCE, PMK_CURRY_POT, PMK_PAPER_CONES,
    /* SF1's neon icons (as NB6's) */
    PMK_ICON_SKEWER, PMK_ICON_DUMPLING, PMK_ICON_KEBAB, PMK_ICON_BURGER, PMK_ICON_HOTDOG, PMK_ICON_DRUMSTICK,
    PMK_ICON_FRIES, PMK_ICON_TACO, PMK_ICON_CREPE, PMK_ICON_CHESTNUT, PMK_ICON_TEAPOT, PMK_ICON_FLAME,
    /* SF3, the deep shop unit's room: a cafe table (a 0.6 m square stainless top at 0.74 m on a pedestal and a
     * cross foot) and a low stool (a round seat at 0.45 m on four splayed legs with a ring), on y 0, centred */
    PMK_CAFE_TABLE, PMK_LOW_STOOL,
    /* SF4, the shutters (src/gen/noodle_bar.c nb_shut_place): stretched to fit by their instances. The curtain a
     * 1 m square (x -0.5..0.5, y 0..1) in the xy plane, facing +z; its bottom bar 1 m long (x), 60 mm high from y 0;
     * a guide channel 1 m high (y 0..1), its slot along +x round x 0 (the curtain's end), its web out at -x; the
     * padlock and hasp on the bar's front (its middle at y 0.03, z 0.02), not stretched. */
    PMK_SHUTTER, PMK_SHUTTER_BAR, PMK_SHUTTER_GUIDE, PMK_SHUTTER_LOCK,
    /* SF5b, the arcologies' food halls (src/gen/arcology_subdivide.c place_halls): a hawker table with four stools
     * fixed to its frame (a noodle hall's; the stools' middles 0.6 m out along +-x and +-z), a long table
     * with its benches (a night market's: 2.4 m along x, the benches' middles 0.62 m out along z), both standing on
     * y 0 centred; a ceiling fan and a twin-tube batten (1.5 m along x) hung from the origin; the batten's second tube */
    PMK_HAWKER_TABLE, PMK_LONG_TABLE, PMK_CEILING_FAN, PMK_BATTEN, PMK_BATTEN_TUBE,
    /* a drop rod, 1 m down from a ceiling cup at y 0 (stretched by its instance: a batten's hangers to the roof) */
    PMK_DROP_ROD,
    /* HM4, the houses' character kit (pmodel_house.c; frames and sizes in pmodel_house.h, which also places them) */
    PMK_H_RAFTER_TAIL, PMK_H_KNEE_BRACE, PMK_H_EAVES_BRACKET, PMK_H_BARGE_SCALLOP, PMK_H_BARGE_GOTHIC, PMK_H_FINIAL,
    PMK_H_GUTTER_HALF, PMK_H_GUTTER_OGEE, PMK_H_GUTTER_STOP, PMK_H_SWAN_NECK, PMK_H_SWAN_NECK_L, PMK_H_DOWNPIPE,
    PMK_H_PIPE_CLIP, PMK_H_PIPE_SHOE, PMK_H_HOPPER, PMK_H_RIDGE_ROLL, PMK_H_RIDGE_CREST,
    PMK_H_STRING_COURSE, PMK_H_PLINTH, PMK_H_QUOIN, PMK_H_SOLDIER, PMK_H_TIMBER, PMK_H_HUNG_TILES,
    PMK_H_SILL_STONE, PMK_H_SILL_TIMBER, PMK_H_SILL_CONCRETE, PMK_H_LINTEL_STONE, PMK_H_LINTEL_CONCRETE, PMK_H_KEYSTONE,
    PMK_H_ARCH_BRICK, PMK_H_HOOD_MOULD, PMK_H_CASING,
    PMK_H_WIN_SASH, PMK_H_WIN_GEORGIAN, PMK_H_WIN_CASEMENT, PMK_H_WIN_GRID, PMK_H_WIN_PICTURE, PMK_H_WIN_UPVC,
    PMK_H_SHUTTER_LOUVRE, PMK_H_SHUTTER_PANEL, PMK_H_GRILLE,
    PMK_H_DOOR_4P, PMK_H_DOOR_6P, PMK_H_DOOR_CRAFT, PMK_H_DOOR_HALF, PMK_H_DOOR_UPVC,
    PMK_H_FANLIGHT, PMK_H_DOORCASE, PMK_H_DOORCASE_PED,
    PMK_H_POST_TURNED, PMK_H_POST_CRAFT, PMK_H_POST_SQUARE, PMK_H_SPANDREL, PMK_H_BALUSTRADE,
    PMK_H_CANOPY_FLAT, PMK_H_CANOPY_GABLE,
    PMK_H_BAY_POST, PMK_H_BAY_CORNICE, PMK_H_BAY_APRON,
    PMK_H_DORMER_GABLE, PMK_H_DORMER_HIP, PMK_H_DORMER_FLAT,
    PMK_H_POT_PLAIN, PMK_H_POT_CANNON, PMK_H_POT_CROWN, PMK_H_POT_COWL, PMK_H_STACK_CAP, PMK_H_VENT_PIPE, PMK_H_ROOFLIGHT,
    /* HM5e2: balconies (pmodel_house.c) */
    PMK_H_WIN_FRENCH, PMK_H_RAIL_IRON, PMK_H_RAIL_ORNATE, PMK_H_RAIL_POST, PMK_H_GLAZING, PMK_H_CONSOLE,
    /* HM5e3: boundaries (pmodel_house.c) */
    PMK_H_RAIL_SPEAR, PMK_H_GATE_IRON, PMK_H_BAR_IRON,
    /* HM5c1, the houses' shared retrofit kit (pmodel_retrofit.c; frames in pmodel_retrofit.h). Houses' modules too. */
    PMK_R_SOLAR_PANEL, PMK_R_SOLAR_ROW, PMK_R_FRAME_POST, PMK_R_FRAME_BEAM, PMK_R_DOWNLIGHT, PMK_R_LED_STRIP,
    PMK_R_TANK_POLY, PMK_R_TANK_STEEL, PMK_R_STAND_BAY, PMK_R_STAND_TOP,
    PMK_R_PIPE_CU, PMK_R_PIPE_FE, PMK_R_ELBOW_CU, PMK_R_ELBOW_FE, PMK_R_VALVE, PMK_R_PIPE_CLIP,
    PMK_R_BREEZE_DIAMOND, PMK_R_BREEZE_RING, PMK_R_RAIL,
    PMK_R_METER, PMK_R_LANTERN, PMK_R_BULKHEAD, PMK_R_GATE_BARS, PMK_R_GATE_SHEET, PMK_R_RAZOR,
    PMK_R_TROUGH, PMK_R_VINE,
    PMK_R_AERIAL_YAGI, PMK_R_AERIAL_CROSS,
    /* HM5e3: boundaries (pmodel_retrofit.c) */
    PMK_R_FENCE_STEEL, PMK_R_FENCE_MESH, PMK_R_GATE_PIERCED,
    /* HM5c2b: the screen strips' star lattice (pmodel_retrofit.c) */
    PMK_R_BREEZE_STAR,
    /* HM5c2c2: starter bars out of a column cast for a storey not yet built; a builder's ladder (pmodel_retrofit.c) */
    PMK_R_REBAR, PMK_R_LADDER,
    /* HM5b1a: the other regions' kit, East and South-East Asia (pmodel_region.c; frames in pmodel_region.h). Japan: an
     * aluminium sliding window (clear, frosted), a storm-shutter box and its rail, a door hood, a slat screen. China and
     * Korea: ridge ends, eave-end tiles, ring knockers, drum stones, couplets, the fu diamond, a paper lantern, lattice
     * windows, a projecting window cage, hazard sleeves, a mailbox bank. The shophouse: a pilaster, a round column, a
     * louvred French window, a vent panel, a parapet crest, swing half doors, a canvas awning. The link house: a
     * car-porch canopy, a gable vent, a window hood. */
    PMK_H_WIN_SLIDING, PMK_H_WIN_SLIDING_FROST, PMK_H_AMADO, PMK_H_AMADO_RAIL, PMK_H_HISASHI, PMK_H_SLATS,
    PMK_H_RIDGE_END, PMK_H_RIDGE_END_KR, PMK_H_EAVE_TILES, PMK_H_KNOCKER, PMK_H_DRUM_STONE, PMK_H_COUPLET, PMK_H_FU,
    PMK_H_LANTERN_PAPER, PMK_H_LATTICE, PMK_H_LATTICE_KR, PMK_H_CAGE, PMK_H_HAZARD, PMK_H_MAILBOX,
    PMK_H_PILASTER, PMK_H_COLUMN, PMK_H_WIN_LOUVRE, PMK_H_VENT_PANEL, PMK_H_CREST, PMK_H_PINTU_PAGAR, PMK_H_AWNING,
    PMK_H_CARPORT, PMK_H_GABLE_VENT, PMK_H_WIN_HOOD,
    /* HM5b1b: South Asia, the Middle East and Africa (pmodel_region.c). RCC: an ornamental grille, a precast pierced
     * balustrade, a tin awning. The bungalow: a fretwork frieze, the deco parapet's roundel. The Middle East: a pointed
     * arch's surround, a girih screen, a mashrabiya oriel, a wind tower, studded doors (square, arched), a lattice
     * grille, a waterspout. Africa: a glass louvre window, a security door, a CCTV camera. */
    PMK_H_GRILLE_ORN, PMK_H_BALUSTRADE_PC, PMK_H_AWNING_TIN, PMK_H_FRIEZE, PMK_H_DECO_ROUNDEL,
    PMK_H_ARCH_SURROUND, PMK_H_GIRIH, PMK_H_MASHRABIYA, PMK_H_WIND_TOWER, PMK_H_DOOR_STUDDED, PMK_H_DOOR_STUDDED_ARCH,
    PMK_H_GRILLE_LATTICE, PMK_H_WATERSPOUT, PMK_H_WIN_JALOUSIE, PMK_H_DOOR_SECURITY, PMK_H_CCTV,
    /* HM5b1c: Southern Europe and Latin America (pmodel_region.c). The villa and townhouse: a stone architrave and its
     * cornice head, a round-arched stone surround, a pergola and its post, a double door under a
     * transom, a roller blind's box and blind. The self-built house: an exposed frame member. The colonial house: a
     * carved eave corbel, an iron reja, a stucco window crest, a timber balcony's balusters and its carved bracket. */
    PMK_H_ARCHITRAVE, PMK_H_CORNICE_HEAD, PMK_H_ARCH_STONE, PMK_H_PERGOLA, PMK_H_PERGOLA_POST,
    PMK_H_DOOR_TRANSOM, PMK_H_BLIND_BOX, PMK_H_BLIND, PMK_H_FRAME_STRIP,
    PMK_H_CORBEL_CARVED, PMK_H_REJA, PMK_H_WIN_CREST, PMK_H_BALUSTER_TIMBER, PMK_H_BRACKET_TIMBER,
    /* HM5b2c: the studded leaves under a round arch (the colonial's and the Southern European villa's arched doors) */
    PMK_H_DOOR_STUDDED_ROUND,
    /* HM5d1: a Georgian roof balustrade in stone (pmodel_house.c) */
    PMK_H_BALUSTRADE_STONE,
    /* HM5n1: North America (pmodel_region.c). Shared: an iron lantern, a timber member, a dentil cornice, a bracketed
     * cornice. The craftsman: a tapered column on its cap stone, a purlin's end. Mid-century: a window wall's mullion
     * bay, its transom bar, a flush door. The colonial: a sidelight, sectional garage doors (single, double). Spanish: a
     * bell, a pier's cap, a round-headed window, a chimney top, barrel tiles' ends. The triple-decker: a boxed column,
     * a newel post. The brownstone: window hoods (pedimented, flat), the entrance hood, arched double doors. */
    PMK_H_LANTERN_IRON, PMK_H_TIMBER_MEMBER, PMK_H_CORNICE_DENTIL, PMK_H_CORNICE_BRACKET,
    PMK_H_COLUMN_TAPER, PMK_H_PURLIN_END, PMK_H_WIN_WALL, PMK_H_TRANSOM_BAR, PMK_H_DOOR_FLUSH,
    PMK_H_SIDELIGHT, PMK_H_GARAGE, PMK_H_GARAGE2,
    PMK_H_BELL, PMK_H_PIER_CAP, PMK_H_WIN_ROUND, PMK_H_CHIMNEY_SPANISH, PMK_H_TILE_ENDS,
    PMK_H_COLUMN_BOXED, PMK_H_NEWEL, PMK_H_HOOD_PEDIMENT, PMK_H_HOOD_FLAT, PMK_H_DOOR_HOOD, PMK_H_DOOR_ARCH2,
    /* HM5n2c: the brownstone's cornices in its stone (the bracketed cornice at its wall head, its bays' at each storey) */
    PMK_H_CORNICE_BRACKET_STONE, PMK_H_BAY_CORNICE_STONE,
    /* HM5n3a: a raised bed's soil behind a front wall */
    PMK_H_BED_SOIL,
    /* HM6c1: the houses' own (pmodel_retrofit.c): a condenser (the city draws aircon.glb in its place), its brackets, its
     * pad, the line set's trunking and lagged pipe, a satellite dish, its wall arm and its roof stand, a house number */
    PMK_R_AIRCON, PMK_R_AC_BRACKET, PMK_R_AC_PAD, PMK_R_DUCT, PMK_R_LINESET, PMK_R_DISH, PMK_R_DISH_ARM, PMK_R_DISH_FOOT,
    PMK_R_NUMBER,
    /* HM6c2: the street's (pmodel_retrofit.c): a wheelie bin, a dustbin, a sack, Brazil's basket on its post; poles (round
     * concrete, square concrete, timber) and the round one's hazard sleeve, crossarms (timber, steel), a transformer, a
     * secondary rack, a house's drop hook */
    PMK_R_WHEELIE, PMK_R_DUSTBIN, PMK_R_SACK, PMK_R_BASKET,
    PMK_R_POLE_ROUND, PMK_R_POLE_SQUARE, PMK_R_POLE_TIMBER, PMK_R_POLE_SLEEVE,
    PMK_R_ARM_TIMBER, PMK_R_ARM_STEEL, PMK_R_TRANSFORMER, PMK_R_RACK, PMK_R_HOOK,
    /* HM6d2: a roof's wear (pmodel_retrofit.c): a tarp, and what weighs it (and a sheet roof) down: a tyre, a sandbag, a block */
    PMK_R_TARP, PMK_R_TYRE, PMK_R_SANDBAG, PMK_R_BLOCK,
    /* HM7b1b: boundaries round the back (pmodel_fence.c): fence bays (Britain's lap panel and close-board, the same with a board
     * gone, North America's board fence and with a board gone, corrugated sheet on rails, chain-link), posts (slotted concrete,
     * timber, round galvanised), a gravel board, a ledged yard door, a gate's brace, the steel plate spikes in their mortar (runs of 13, 8, 4, 2 and 1 plates a row) */
    PMK_R_FENCE_LAP, PMK_R_FENCE_CLOSE, PMK_R_FENCE_CLOSE_GAP, PMK_R_FENCE_BOARD, PMK_R_FENCE_BOARD_GAP, PMK_R_FENCE_SHEET,
    PMK_R_FENCE_CHAIN, PMK_R_POST_CONC, PMK_R_POST_TIMBER, PMK_R_POST_PIPE, PMK_R_GRAVEL_BOARD, PMK_R_DOOR_LEDGED,
    PMK_R_GATE_BRACE, PMK_R_SPIKES, PMK_R_SPIKES_8, PMK_R_SPIKES_4, PMK_R_SPIKES_2, PMK_R_SPIKES_1,
    /* HM7b1c: gate leaves that open: China's and Korea's plank leaf, Britain's lane entries' leaf (pmodel_fence.c) */
    PMK_R_GATE_PLANK, PMK_R_GATE_LANE,
    /* HM7b2: sheds, stores and yard things (pmodel_yard.c) */
    PMK_R_YARD_BEAM, PMK_R_YARD_STEEL, PMK_R_SHED_WALL, PMK_R_SHED_GABLE, PMK_R_SHED_FELT, PMK_R_SHED_DOOR, PMK_R_SHED_WINDOW,
    PMK_R_SIDING, PMK_R_GAMBREL_END, PMK_R_ROOF_SLOPE, PMK_R_DOUBLE_DOOR, PMK_R_RAMP, PMK_R_MONOOKI, PMK_R_LEANTO_TIN,
    PMK_R_LEANTO_POLY, PMK_R_TPOST, PMK_R_LINE_POST, PMK_R_LINE_HOOK, PMK_R_LINE, PMK_R_LINE4, PMK_R_DRYER_OPEN,
    PMK_R_DRYER_FOLDED, PMK_R_GAS_TALL, PMK_R_GAS_SQUAT, PMK_R_GAS_STRAP, PMK_R_DRUM_POLY, PMK_R_DRUM_STEEL, PMK_R_JERRY,
    PMK_R_BUTT, PMK_R_GAS_PIPE,
    /* HM7b3: a lock-up's padlock at an up-and-over door's foot (pmodel_yard.c) */
    PMK_R_LOCKUP_LOCK,
    /* HM8b2: the blocks' regional kits (pmodel_block.c; frames in pmodel_retrofit.h "HM8b2"): an enclosed balcony's framed
     * lights and its sheet or board panel, a bar panel (cages, grilles), the blocks' condenser, a window unit, a fibre-cement
     * tank, a water tower's tank and its steel frame, the gas main's pipe and its bend, a cable bundle, poles out of a window */
    PMK_R_ENC_LIGHTS, PMK_R_ENC_SHEET, PMK_R_BARS, PMK_R_AC_BLOCK, PMK_R_WINDOW_AC, PMK_R_TANK_FIBRE, PMK_R_WT_TANK,
    PMK_R_WT_FRAME, PMK_R_GAS_MAIN, PMK_R_GAS_BEND, PMK_R_CABLES, PMK_R_POLES,
    /* HM8b3: the blocks' bin stores (pmodel_block.c): bins, a container, a dumpster, a louvred leaf */
    PMK_R_EUROBIN, PMK_R_EUROBIN_DOME, PMK_R_CONTAINER, PMK_R_DUMPSTER, PMK_R_LOUVRE_DOOR,
    /* HM10: the solid towers' heavier breeze block (pmodel_retrofit.c) */
    PMK_R_BREEZE_TOWER,
    /* HM10b1: North America's service runs (pmodel_retrofit.c): a short-radius bend, a flange, a cabinet, a junction box */
    PMK_R_ELBOW_SR, PMK_R_FLANGE, PMK_R_CABINET, PMK_R_JBOX,
    /* HM10b3a: the colonial's breeze tower's ring block (its sheet's panel 2: the tower's block, a ring in each) */
    PMK_R_BREEZE_TWRING,
    /* HM10b3a: the colonial's design 3's plant (pmodel_retrofit.c): the stack's header tank, the roof's horizontal vessel, the
     * evacuated-tube water heater */
    PMK_R_HEADER_TANK, PMK_R_VESSEL, PMK_R_SOLAR_TUBES,
    /* HM10b3b2: the colonial's design 5's plant box on the ridge (pmodel_retrofit.c) */
    PMK_R_PLANT_BOX,
    /* HM10b3b3: the colonial's design 6's canopies' frosted glass, a pane on a sheared frame (pmodel_retrofit.c) */
    PMK_R_PANE,
    /* HM10b4a: the craftsman's design 2's sliding glass roof hatch onto its deck (pmodel_retrofit.c) */
    PMK_R_HATCH,
    /* HM10b4a2: the craftsman's design 6's service column: a vertical steel vessel on a cone (pmodel_retrofit.c) */
    PMK_R_VESSEL_V,
    /* HM10b4b: the craftsman's X block (its designs 3 and 5: the raked wall's lattice, the bay's band; pmodel_retrofit.c) */
    PMK_R_BREEZE_X,
    /* vehicles (pmodel_retrofit.c): the urban pod's pieces, its model's (models.h PM_POD_*) in the car's frame, empty
     * where it isn't loaded: the body, its canopy's glass, and each door with its window */
    PMK_V_POD_BODY, PMK_V_POD_GLASS, PMK_V_POD_DOOR_L, PMK_V_POD_DOOR_L_GLASS, PMK_V_POD_DOOR_R, PMK_V_POD_DOOR_R_GLASS,
    /* the office floors' furniture and fittings (pmodel_office.c, explorable interiors EI3) */
    PMK_O_CHAIR, PMK_O_DESK, PMK_O_COMPUTER, PMK_O_LAMP, PMK_O_PARTITION, PMK_O_CABINET, PMK_O_BLACKBOARD, PMK_O_INTRAY, PMK_O_PHONE,
    PMK_O_PEN, PMK_O_ARMCHAIR, PMK_O_PRINTER, PMK_O_SIDE_TABLE, PMK_O_TABLE, PMK_O_TABLE_LAMP,   /* the models, in models.h OP_*'s order */
    PMK_O_SCREEN, PMK_O_DIFFUSER,   /* a computer's lit screen and a lamp's lit panel, in their model's frame */
    PMK_O_SOFA, PMK_O_CARD, PMK_O_RUG, PMK_O_BOOK_FLAT, PMK_O_BOOK_UP, PMK_O_MUG, PMK_O_TROFFER, PMK_O_PENDANT, PMK_O_SHADE /* the table lamp's, in its frame */, PMK_O_BOX,
    /* EI4a: a lit strip's surface (a box that casts nothing), a pane of glass (a square, drawn blended), a cut corner's prism, the plants */
    PMK_O_GLOW, PMK_O_PANE, PMK_O_WEDGE, PMK_O_PLANT, PMK_O_LIFT = PMK_O_PLANT + 6, PMK_O_NIXIE,
    /* EI9c: a sign's plate (a box stretched to its size, what it says on its +z); and of the vendors' kit, in an office's finishes: */
    PMK_O_SIGN = PMK_O_NIXIE + 3, PMK_O_ESPRESSO, PMK_O_CUPS, PMK_O_CAFE_TABLE, PMK_O_STOOL, PMK_COUNT
};
typedef struct PmModuleDef {
    const char *name;
    void      (*build)(Pm *pm);
    int         budget[PM_LODS];   /* triangles at most at each level */
    uint8_t     closed;            /* every shell watertight */
} PmModuleDef;
/* EI5a: PMK_O_LIFT, a lift's button: a unit cube with its face to +z (shaders/city/office.glsl officeLift). Its part is the floor
 * it says (LIFT_SAYS_*: none, the lobby); its film (KitInst.flags >> 8) what it is, with an arrow and whether it is pointed at. */
enum { LIFT_BUTTON = 0, LIFT_CALL = 2, LIFT_UP = 4, LIFT_DOWN = 8, LIFT_AIMED = 16 };
#define LIFT_SAYS_LOBBY    255
#define LIFT_SAYS_NONE     254
#define LIFT_SAYS_BASEMENT 253   /* and floors below it are said as numbers */
/* PMK_O_NIXIE + figures - 1, a lift's floor indicator (pmodel_nixie.c): Nixie tubes behind a brushed plate, one for an arrow and one to three
 * for the floor. Scaled alike every way to the plate's height; its part and its film as the buttons' (LIFT_SAYS_*, LIFT_UP, LIFT_DOWN) with
 * NIXIE_FIGURES. As many figures as the floors that lift itself goes to need (nixie_figures), however high the tower. */
/* What floor k is called on a lift's plates, buttons and signs. k is counted from 0, the first over the ground floor (building.h): people call that 1. */
static inline int floor_number(int k) { return k + 1; }
/* PMK_O_SIGN says (OfficePart.mark: SIGN_* | its arrow << SIGN_ARROW; in the kit's flags from OFFICE_SIGN_BIT on): floors, from its part to its film, as they are
 * called; or a word, or a picture. */
enum { SIGN_FLOORS = 0, SIGN_LOBBY, SIGN_WC, SIGN_STAIRS, SIGN_COFFEE };
enum { SIGN_NO_ARROW = 0, SIGN_LEFT, SIGN_RIGHT };
#define SIGN_ARROW      3
#define SIGN_HANGS      32   /* it hangs clear of any wall: the panes mirror it without its letters (office_glass.glsl looks a thing up as the eye sees it, from its front) */
#define OFFICE_SIGN_BIT 2
#define NIXIE_FIGURES(figures) ((figures) << 5)
#define NIXIE_WIDTH(figures) (0.87f + 0.88f + 0.645f * (float)((figures) - 1) + 0.83f)   /* in its heights; shaders/city/nixie.glsl */
#define NIXIE_DEEP 0.085f
#define NIXIE_LANDING_H 0.18f   /* m, over a landing's doors (nixie.glsl has it too) */
/* How many figures a lift that goes from floor `lowest` to `highest` has, both as they are called (floor_number): three only past 99, or under -9. */
static inline int nixie_figures(int lowest, int highest) { return highest > 99 || lowest < -9 ? 3 : highest > 9 || lowest < 0 ? 2 : 1; }
int                pm_module_count(void);
const PmModuleDef *pm_module(int id);
/* Places module `id` with the builder's current transform: an instance, or built in. */
void pm_place(Pm *pm, int id);
/* Whether module id casts shadows (the city's ray-traced ones): not the lights' own glass and flames. */
int  pm_module_casts(int id);
/* Whether a material glows (the lights' own surfaces: they cast nothing). */
static inline int pm_mat_glows(int mat) { return (mat >= PMAT_TUBE && mat <= PMAT_SIGN_FAR) || mat == PMAT_EMBER || mat == PMAT_RADIANT || mat == PMAT_WINDOW_FAR || mat == PMAT_HLED || mat == PMAT_HLAMP || mat == PMAT_HLANTERN; }
/* Whether a module's material is cut by its texture's alpha (HMv: the vines' cards): drawn after the rest of the kit,
 * since a cut pixel still writes its depth (kit.frag's early depth tests), and left out of the depth prepass. */
static inline int pm_module_cut(int id) { return id == PMK_R_VINE || id == PMK_R_FENCE_CHAIN; }   /* (HM7b1b: chain-link's wire) */
/* Whether a module is see-through glass (the urban pod's): drawn blended after the sky (kit_draw_glass), seen from
 * both sides, and neither in the depth prepass nor casting. */
static inline int pm_module_glass(int id) { return id == PMK_V_POD_GLASS || id == PMK_V_POD_DOOR_L_GLASS || id == PMK_V_POD_DOOR_R_GLASS || id == PMK_O_PANE; }
/* Whether a module is a neon icon (its instance carries its icon's colour and flicker). */
int  pm_module_is_icon(int id);
/* Whether a module is the office floors' (EI3): its occlusion is in its maps, its size its instance's whichever way that stretches. */
static inline int pm_module_is_office(int id) { return id >= PMK_O_CHAIR && id < PMK_COUNT; }
/* Whether a module is the houses' (HM4: its materials PMAT_HTRIM on, its instance's flags house_surf.h HOUSE_KIT_*). */
static inline int pm_module_is_house(int id) { return id >= PMK_H_RAFTER_TAIL && id < PMK_V_POD_BODY; }
/* Whether a module is the retrofit kit's (HM5c1: pmodel_retrofit.c). */
static inline int pm_module_is_retrofit(int id) { return id >= PMK_R_SOLAR_PANEL && id < PMK_V_POD_BODY; }
/* Whether a house module carries a light (HM5c1: its glow shares the unit's seed, so a house's lights go on together). */
static inline int home_kit_light(int id) { return id == PMK_R_DOWNLIGHT || id == PMK_R_LED_STRIP || id == PMK_R_LANTERN || id == PMK_R_BULKHEAD ||
                                                  id == PMK_H_LANTERN_PAPER || id == PMK_H_WIN_SLIDING_FROST || id == PMK_H_LATTICE ||
                                                  id == PMK_H_LATTICE_KR || id == PMK_H_MASHRABIYA || id == PMK_H_LANTERN_IRON; }
static inline int pm_mat_is_house(int mat) { return mat >= PMAT_HTRIM && mat <= PMAT_HAIRCON; }
#define PM_ICON_SIZE 0.36f   /* the icons' square, which instances scale to their housing */
/* Builds module id at a level into out (cleared first) and bakes its occlusion and wear. */
void pm_module_mesh(int id, int lod, PmMesh *out);

/* ------------------------------------------------------------------ bake --- */
/* Bakes per-vertex occlusion (rays rays within reach metres) and wear from the mesh's own geometry. */
void pm_bake(PmMesh *m, int rays, float reach);
/* ...with other geometry in the rays' way as well (NB6: the cooking line over the bench, so the body darkens
 * round what stands on it); occluders may be NULL. */
void pm_bake_with(PmMesh *m, const PmMesh *occluders, int rays, float reach);
/* A reach for a mesh: a quarter of its bounding box's diagonal, clamped to [0.02, 0.6] m. */
float pm_reach(const PmMesh *m);
/* Copies the module instances into the mesh (each module's own baked mesh at the level). */
void pm_instances_bake(PmMesh *m, const PmInstances *l, int lod);

/* Checks (pmodel_lab): */
typedef struct PmStats {
    int      tris, verts;
    int      open_edges;      /* welded edges used other than twice, oppositely, within a shell */
    int      bad_normals;     /* vertices whose normal disagrees with a face that uses it */
    int      inverted;        /* closed shells with negative volume */
    int      degenerate;
    float    lo[3], hi[3];
    uint32_t hash;            /* over the vertex and index bytes */
} PmStats;
void pm_stats(const PmMesh *m, PmStats *s);

/* A ray caster over a mesh (shared by the bake and the lab's renderer). */
typedef struct PmBvh PmBvh;
PmBvh *pm_bvh_build(const PmMesh *m);
void   pm_bvh_free(PmBvh *b);
/* The nearest hit along o + t d for t in (tmin, tmax); returns t or -1. */
float  pm_bvh_ray(const PmBvh *b, const float o[3], const float d[3], float tmin, float tmax);
