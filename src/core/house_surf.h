#ifndef HOUSE_SURF_H
#define HOUSE_SURF_H

/* The houses' shells (residential roadmap HM3a; src/gen/home_shell.c builds them, src/city/homes.c sets them
 * down, shaders/city/house.glsl shades them). The one definition of what C and GLSL share about a MAT_HOUSE
 * vertex: #defines only, in syntax both languages accept (as doors.h).
 *
 *   params y  the surface (HF_*)
 *   params z  its finish: a wall's, a reveal's or a stack's HW_*, a roof's or a deck's HRM_*, steps' HST_*
 *   params w  its colour: an entry of its finish's palette (house.glsl), or the trim's, door's or garage's
 *   aux       HOUSE_AUX_FAR on the base layer's far shell (dropped while its chunk's near layer is drawn:
 *             the chunk record's bodies bit CHUNK_HOMES_NEAR_BIT, city.vert); a far wall's painted windows
 *             (HOUSE_AUX_WINDOWS and its rhythm: HOUSE_AUX_STOREYH and the rest below); an opening's size and
 *             pattern (glass, a door, a garage door)
 *   seed      the unit's (its plot's)
 *   uv        a wall's: metres along it and up (the row's frame, so courses run on across its pieces; a far
 *             wall's from its own start); a pitched roof's: metres along its eaves and up its slope; a flat
 *             surface's: the row's x and z; an opening's: metres across and up from its lower left corner */

#define HF_WALL      0    /* a wall, a parapet's sides, an upstand's */
#define HF_ROOF      1    /* a pitched roof's covering */
#define HF_FLAT      2    /* a flat roof's deck */
#define HF_SOFFIT    3    /* under the eaves, the verges and a flat slab's overhang */
#define HF_FASCIA    4    /* the boards along the eaves and the verges' bargeboards */
#define HF_COPING    5    /* a parapet's, an upstand's or a stack's top */
#define HF_CHIMNEY   6    /* a stack's sides */
#define HF_GLASS     7    /* a window's glass, set back in its opening */
#define HF_REVEAL    8    /* an opening's sides, head and sill */
#define HF_DOOR      9    /* a front door, set back */
#define HF_GARAGE    10   /* a garage door, set back */
#define HF_STEP      11   /* steps, a stoop, a porch's floor */
#define HF_TRIM      12   /* painted timber: a porch's posts and its pediment */
#define HF_CEILING   13   /* a porch's ceiling, a recessed porch's */
#define HF_SIGN      14   /* HM8b2: a neon board's face over a block's shop or across its first floor: never drawn as MAT_HOUSE
                             (src/city/homes.c emits it MAT_NEON with its light); its aux the tube's colour (low 3 bits), the
                             lettering's style (bits 3-5) and a flicker (bit 6) */
#define HF_COUNT     15
/* HM6d1: params y carries more than the surface: its unit's upkeep (HK_KEPT, HK_TIRED, HK_RUNDOWN: src/gen/home_shell.h), a
 * vertical face looking at the street (graffiti's), and a stain face (a sill's streaks: the wall's own shading 8 mm proud of
 * it, a weight a vertex in the normal's w; never casts). Readers of the surface mask it. */
#define HOUSE_SURF_MASK     0x0Fu
#define HOUSE_SURF_UPKEEP   4             /* 2 bits */
#define HOUSE_SURF_STREET   0x40u
#define HOUSE_SURF_STAIN    0x80u

/* Wall finishes (params z of HF_WALL, HF_REVEAL, HF_CHIMNEY, HF_COPING) */
#define HW_BRICK     0
#define HW_RENDER    1    /* render and stucco, painted */
#define HW_SIDING    2    /* painted timber or fibre-cement boards */
#define HW_STONE     3    /* ashlar, brownstone */
#define HW_BLOCK     4    /* concrete block, bare or painted */
#define HW_CONCRETE  5    /* HM5c2: cast and precast concrete, its panels' joints (the retrofits' boxes and bays) */
#define HW_TILE      6    /* HM5b2d: glazed tile facing (house_tile_*): the colour's low 3 bits the set (HWT_*), the next 4 the
                             render's palette entry beside it (a whole tiled front's margins) */
#define HW_CLAY      7    /* HM5b2d: bare clay brick and block, the self-built infill (house_clay_block) */
#define HW_TIMBER    8    /* HM5b2d: charred timber boards, upright (house_charred) */
#define HW_RUBBLE    9    /* HM5n2a: squared rubble stone (house_rubble): North America's basements, piers, cheek walls,
                             parapets and chimney masses */
#define HW_SHINGLE   10   /* HM5n2a: cedar shingles on a wall (house_cedar): the craftsman's gables, the triple-decker's walls */
#define HW_COUNT     11
/* HW_CONCRETE's colour: the palette entry (low 3 bits) and these (HM9a3: the brutalist blocks' concretes by part) */
#define HWC_PRECAST  0x08u   /* HM10: precast panels, 1.5 m by 1.2 m, V-jointed (the solid towers' and their slabs'); with
                                HWC_CAST, a concrete porch stack's cast concrete weathered: soot run down from each deck
                                * (8 palette entries: the low 3 bits) */
#define HWC_HEX      0x10u   /* HM5c2b: Japan's box clad in hexagonal panels; HM10b2a: with HWC_PRECAST, small precast
                                panels, 1.2 m by 0.9 m (the triple-decker's designs' fronts) */
#define HWC_CAST     0x20u   /* fair-faced cast concrete (house_concrete_cast), its formwork's joints and tie holes (F12) */
#define HWC_BUSH     0x40u   /* bush-hammered to its aggregate (house_concrete_bush; F13, F14) */
#define HWC_ENAMEL   0x80u   /* a spandrel's enamelled panel (F1): the low bit H_SPANDREL's entry, glossy, no set */
/* HW_STONE's colour: the palette entry (low 2 bits) and */
#define HWS_ASHLAR   0x04u   /* HM10b3b2: dressed stone in courses (house_ashlar, Bricks107A) in its own colours (the
                                colonial arch's frame and low walls) */

/* Tile sets (HW_TILE's colour, low 3 bits): the materials house_tile_<set>, the user's art (tools/tile_pack.py), in this order */
#define HWT_AZULEJO_A   0   /* blue and white */
#define HWT_AZULEJO_B   1   /* polychrome */
#define HWT_PERANAKAN_A 2
#define HWT_PERANAKAN_B 3
#define HWT_ZELLIGE_A   4   /* a star pattern */
#define HWT_ZELLIGE_B   5   /* a plain field */
#define HWT_COUNT       6
/* HM5n2b1: garage doors (HF_GARAGE's pattern HGD_PATTERN + kind): the materials house_garage_<kind>, the user's art
 * (tools/garage_pack.py), in this order; pattern 0 the old painted sections, 1 a shop's shutter */
#define HGD_PANEL       0   /* white raised panels */
#define HGD_RIBBED      1   /* white ribbed steel */
#define HGD_TIMBER      2   /* stained boards */
#define HGD_COUNT       3
#define HGD_PATTERN     2

/* params w of a brick wall, reveal, stack or coping: old stock brick, sooted (assets/materials/house_brick.json),
 * the styles built before the war; without it, facade_brick's wire-cut. The palette entry is the low three bits. */
#define HOUSE_COL_OLD 0x10u
/* params w of a rubble wall (HW_RUBBLE): its stones laid as crazy paving, large random polygons (assets/materials/
 * house_crazy.json; HM10b3a: the colonial's design 3's mass), not squared; the palette entry the low two bits */
#define HWR_CRAZY 0x04u

/* Roof finishes (params z of HF_ROOF and HF_FLAT) */
#define HRM_CLAY     0    /* plain clay tiles, pantiles */
#define HRM_SLATE    1
#define HRM_CONCRETE 2    /* interlocking concrete tiles */
#define HRM_SHINGLE  3    /* asphalt shingles */
#define HRM_METAL    4    /* corrugated sheet */
#define HRM_BARREL   5    /* Spanish barrel tiles */
#define HRM_GLAZED   6    /* glazed kawara and Chinese grey tiles */
#define HRM_FELT     7    /* a flat roof's felt or membrane */
#define HRM_SLAB     8    /* a flat roof's bare concrete slab */
#define HRM_COUNT    9

/* Steps' finishes (params z of HF_STEP) */
#define HST_CONCRETE 0
#define HST_STONE    1
#define HST_TILE     2
#define HST_TIMBER   3

/* aux */
#define HOUSE_AUX_FAR       0x80000000u   /* the base layer's far shell */
#define HOUSE_AUX_WINDOWS   0x40000000u   /* a far wall with windows painted on it, in this rhythm: */
#define HOUSE_AUX_STOREYH   0             /* 7 bits: floor to floor, cm over 200 */
#define HOUSE_AUX_PLINTH    7             /* 8 bits: the ground floor over the garden, cm */
#define HOUSE_AUX_STOREYS   15            /* 2 bits: storeys */
#define HOUSE_AUX_LENGTH    17            /* 10 bits: the wall's length, dm (its windows are spread along it) */
#define HOUSE_AUX_STOREYS_HI 27           /* HM8a: 2 bits: a block's storeys' high bits (16 at most) */
#define HOUSE_AUX_STOREYS_TOP 26          /* HM9a1: 1 bit: a block's storeys' top bit (32 at most): a block's length is 9 bits in 2
                                             dm (102 m) and its plinth in 4 cm (10.2 m: the brutalist podium's 5.8 m) */
#define HOUSE_AUX_BLOCK     0x20000000u   /* HM8a: a block of flats' rhythm: bays of 3 m, wider windows, the plinth in 2 cm (a
                                             ground storey of shops or a void deck under the first floor's windows) */
/* an opening's (HF_GLASS, HF_DOOR, HF_GARAGE): its size in cm, and its pattern (glazing bars, a door's panels) */
#define HOUSE_AUX_W         0             /* 10 bits */
#define HOUSE_AUX_H         10            /* 10 bits */
#define HOUSE_AUX_PATTERN   20            /* 4 bits */
#define HOUSE_AUX_FRAMED    0x01000000u   /* HM5: the character kit's frame stands in the window (its bars painted only
                                             past the kit's reach) */
#define HOUSE_AUX_SHARED    0x02000000u   /* HM5c2: glass on an insertion's faces (a rounded bay's facets, a glass box's
                                             sides): every pane of one insertion's storey shares its key (lit, its blind),
                                             from its foot's height and the insertion (4 bits): */
#define HOUSE_AUX_INS       26
/* HM7b3: a lock-up's door (HF_GARAGE of the user's art, whose bit 24 hours never use): worn as its row is, rusted at its
 * foot, tagged (house.glsl houseGarageDoor) */
#define HOUSE_AUX_LOCKUP    0x01000000u

/* HM5b2d: a near wall's or reveal's (HF_WALL, HF_REVEAL without HOUSE_AUX_FAR, which never used aux): its unit's lower
 * zone, a second finish below a height (a painted plinth band, a tile dado, the rendered ground storey under charred
 * timber); its render's spalling; a whole tiled front's length (its margins) */
#define HOUSE_AUX_ZONE      0             /* 4 bits: the zone's finish + 1 (0: none) */
#define HOUSE_AUX_ZCOL      4             /* 5 bits: its colour */
#define HOUSE_AUX_ZTOP      9             /* 9 bits: its top, 2 cm units over the unit's garden (uv.y) */
#define HOUSE_AUX_SPALL     18            /* 3 bits: render spalled, 0 none .. 7 the most (by upkeep) */
#define HOUSE_AUX_UNDER     21            /* 1 bit: under the render, clay block (else old brick) */
#define HOUSE_AUX_FLEN      22            /* 7 bits: a tiled front's length, 0.25 m units (its render margins) */

/* Glazing (HOUSE_AUX_PATTERN of HF_GLASS) */
#define HG_PLAIN     0    /* one pane */
#define HG_SASH      1    /* a sash window, two panes one over the other */
#define HG_GEORGIAN  2    /* six over six */
#define HG_CASEMENT  3    /* two casements and a top light */
#define HG_GRID      4    /* a grid of small panes (craftsman, Japanese) */
#define HG_CURTAIN   5    /* HM5c2: a steel-framed glazed wall's panes, mullions about a metre apart */
#define HG_STAIR     6    /* HM5c2c1: a glass stair tower's panes: a dog-leg stair behind them (house.glsl houseStairwell) */
#define HG_STAIR_DOOR 7   /* ...its ground storey's front: the same, its glazed door in it */
/* HM8a: what stands behind a stair pane (HG_STAIR, HG_STAIR_DOOR; house.glsl houseStairwell traces it), in its face's
 * finish (a pane's dressing elsewhere): HOUSE_STAIR_SET, the layout, and its storey's floor under the pane's foot in 5 cm;
 * the storey's height in the pane's aux (HOUSE_AUX_STAIRH, 2.6 m and 6 cm a step; a stair pane is never shared). Without
 * HOUSE_STAIR_SET (a house's glass stair tower) the shader takes HSL_ACROSS, its floor 8 cm under the pane. */
#define HOUSE_STAIR_SET    0x80u
#define HOUSE_STAIR_LAYOUT 5     /* 2 bits: */
#define HSL_ACROSS 0             /* the flights across the pane, a landing at each end (a stair tower's slit) */
#define HSL_INTO   1             /* a landing window: the half landing at the glass, the flights running back from it */
#define HSL_LOBBY  2             /* a ground storey's hall: the stair set back behind it, a floor under it all */
#define HSL_LIFT   3             /* a lift lobby: its lifts' doors across its back */
#define HOUSE_STAIR_HALL 31u     /* the floor's last value: HSL_LIFT with no lifts, a hall alone, its floor at the pane's
                                    foot (behind S1's tower; a core whose lift went) */
#define HOUSE_AUX_STAIRH   26    /* 5 bits */
/* HM10: a house's glass stair tower's pane (no HOUSE_STAIR_SET), so its three faces trace the one stair in the tower's
 * frame (house.glsl houseStairwell): which face (low 2 bits: 0 its front; 1 a side whose front's normal is (-n.z, n.x)
 * in the world, the tower's left as seen from the street; 2 the other side: homes.c swaps 1 and 2 in a mirrored row) and
 * the tower's other measure (bits 2-5, 1.4 m and 0.15 m a step: the front's its depth, a side's its width; the pane's own
 * size is the other) */
#define HOUSE_STAIR_TOWER  0x40u
#define HOUSE_STAIR_OTHER  2
#define HG_LEADED    8    /* HM5d1: casements, diamond leaded lights in the top lights (the inter-war's; their cames painted
                             near too, under the kit's frame) */

/* HM6b: what hangs behind a window's glass (params z of HF_GLASS), by its house's region (PLAN_REGION_* order, checked
 * in src/gen/home_shell.c) and Japan's own: each a table of dressings (curtains, nets, blinds, shutters, shoji) the
 * shader draws from by the window's key (house.glsl houseDressing). */
#define HWD_NA       0
#define HWD_UK       1
#define HWD_SEU      2
#define HWD_EAS      3    /* China and Korea */
#define HWD_SEA      4
#define HWD_SAS      5
#define HWD_MENA     6
#define HWD_SSA      7
#define HWD_LAT      8
#define HWD_JAPAN    9
#define HWD_COUNT    10

/* HM6b: a shop front's (HF_GARAGE, pattern 1) hours: its vendor hours code (src/gen/noodle_bar.h nb_hours, the vendors'
 * clock: common.glsl vendorOpen), from its unit's seed (src/gen/home_shell.c home_shop_hours); its light in the chunk's
 * table keeps the same code. HOUSE_SHOP_VACANT: never up (no light). */
#define HOUSE_AUX_HOURS     24            /* 7 bits */
#define HOUSE_SHOP_VACANT   0x78u         /* NB_HOURS_ALWAYS with jitter 15, which "always" never needs */

/* HM6c1: a house number's plate (src/gen/pmodel_retrofit.c m_r_number; house.glsl houseNumber): its kit instance's seed
 * holds the number (HOUSE_NUM_BITS, along the street: src/gen/home_shell.c home_unit_number) and the plate's kind over it. */
#define HOUSE_NUM_BITS   10
#define HOUSE_NUM_KIND   10            /* 3 bits */
#define HN_CERAMIC   0   /* Britain's: white glazed, black numerals (or black, white), a thin border */
#define HN_PLAQUE    1   /* North America's: brass numerals on a dark stained or black plaque */
#define HN_ENAMEL    2   /* blue enamel, white numerals and border (France, China, Korea) */
#define HN_TILE      3   /* a painted glazed tile: blue numerals and a blue border on white (Iberia, Latin America, the Maghreb) */
#define HN_JAPAN     4   /* Japan's name board: pale timber, the family's name brushed down it */
#define HN_PAINTED   5   /* a painted metal plate: pale numerals on green, red or black, chipped */
#define HN_COUNT     6
/* HM9a3 (G3): a slogan painted on a brutalist block's blank wall: a tag face (src/gen/home_shell.c slogan_face) whose tag
 * carries HOUSE_SLOGAN_TAG over its corner, its weight its width in 0.25 m (low 5 bits) and its lines - 1 (the next 2);
 * house.glsl houseSlogan paints the letters */
#define HOUSE_SLOGAN_TAG  0x800000u    /* (under 2^24: the vertex carries the tag as a float) */
#define HOUSE_SLOGAN_LINE 0.56         /* a line's height (m), its letters 0.4 tall */
#define HOUSE_SLOGAN_CELL 0.42         /* a letter's cell along the line (m) */

/* The character kit (HM4: src/gen/pmodel_house.c, materials PMAT_HTRIM on; shaders/city/house.glsl shadeHouseKit):
 * what a house kit instance carries of its unit's finishes, so its parts take the shell's colours. In the
 * instance's 16 flag bits (KitInst.flags, the fragment's params w): */
#define HOUSE_KIT_TRIM      0     /* 3 bits: the trim's palette entry (H_TRIM) */
#define HOUSE_KIT_DOOR      3     /* 4 bits: the door's (H_DOOR; shutters too) */
#define HOUSE_KIT_BRICK     7     /* 3 bits: the brick's (H_BRICK) */
#define HOUSE_KIT_OLD       10    /* 1 bit: old stock brick (HOUSE_COL_OLD) */
#define HOUSE_KIT_STONE     11    /* 2 bits: the stone's (H_STONE) */
#define HOUSE_KIT_RAIN      13    /* 2 bits: rainwater goods, HKR_* */
/* ...and in its part byte (the fragment's params z): */
#define HOUSE_KIT_ROOF      0     /* 4 bits: the roof's covering (HRM_*) */
#define HOUSE_KIT_ROOFCOL   4     /* 3 bits: its colour */
#define HOUSE_KIT_OWNLAMP   0x80u /* HM8b3: a block's lamp that is an owner's (a balcony's): its own seed, no light record */
/* Rainwater goods */
#define HKR_IRON     0    /* black painted cast iron */
#define HKR_WHITE    1    /* white plastic */
#define HKR_GREY     2    /* grey plastic */
#define HKR_BROWN    3    /* brown plastic */

/* The chunk record's bodies bit (ChunkGPU.bodies, src/core/common.h): the chunk's houses' near layer is drawn,
 * so the base layer's far shells give way (city.vert). The vendors' bodies keep bits 0-126 (VENDOR_BODIES_MAX). */
#define CHUNK_HOMES_NEAR_BIT 127

#endif
