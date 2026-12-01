#pragma once
#include "pmodel.h"

/* The other regions' kit (residential roadmap HM5b1, ~/.claude/plans/residential-buildings.md, section "HM5b1: the other
 * regions' kit, style by style"; the user's concept sheets in docs/reference/international-residential): what the
 * sheets of the regions beyond Britain and North America show on their houses that HM4's kit and HM5c1's retrofit kit
 * lack. HM5b1a, East and South-East Asia:
 *
 *   Japan        an aluminium sliding window, clear or frosted; a storm-shutter (amado) box beside it and the rail its
 *                shutters run in; a thin hood over a door (hisashi); a horizontal slat screen (panel 5)
 *   China        the gatehouse roof's upturned ridge ends and its row of eave-end tiles; ring knockers on the red
 *                doors, drum stones beside them; red couplets and the fu diamond; a paper lantern; timber lattice
 *                windows; steel cages projecting from the blocks' windows (panel 2)
 *   Korea        hazard sleeves on the pilotis' columns; a bank of mailboxes by the stair (panels 2, 5); the hanok's
 *                ridge ends and fine-grid lattice (panel 4)
 *   Shophouse    pilasters and the five-foot way's round columns; full-height louvred French windows; carved vent
 *                panels over them; the parapet's scrolled crest; swing half doors (pintu pagar); canvas awnings
 *   Link house   the curved car-porch canopy; a gable's vent roundel; small hoods over the windows
 *
 * Frames follow pmodel_house.h's: a wall piece's face at z 0, out along +z, x along the wall, y up; runs x 0..1
 * stretched by their instance (sections in y and z); in-opening pieces centred on x 0, the opening's foot at y 0, the
 * glass's plane at z 0, built at a usual size and stretched to the opening's (within about a quarter); standing pieces
 * on y 0 centred. Instances keep to moderate stretches: the city turns normals by the instance's own matrix.
 * Materials are the houses' (PMAT_HTRIM on), with HM5b1a's own: aluminium, red paper, the lantern's glow, hazard
 * stripes, canvas, frosted glass (house.glsl shadeHouseKit). Placing them by style is HM5b2's.
 *
 * HM5b1b, South Asia, the Middle East and Africa:
 *
 *   RCC          an ornamental window grille (bars in a pattern, not straight); a precast pierced balustrade (panel 4);
 *                a corrugated tin awning over the shop (panel 1's neighbours)
 *   Bungalow     a fretwork frieze under the veranda's eaves; the Art Deco parapet's roundel (panel 5); the round
 *                column and the pierced balustrade shared
 *   MENA villa   a pointed arch's carved surround (its spandrels close a square opening to the arch); a girih screen;
 *                a timber mashrabiya oriel (panel 4); a wind tower (panel 5)
 *   Courtyard    the great studded door, square or under the pointed arch; a small timber lattice grille; a waterspout
 *                through the parapet (panel 4); the surround and the mashrabiya shared
 *   Block        glass louvre (jalousie) windows (panel 4); a barred steel security door over the front door
 *   Walled       a CCTV camera on its bracket (panel 3)
 *
 * One material more: corrugated tin, galvanised going to rust, some painted (PMAT_HTIN).
 *
 * HM5b1c, Southern Europe and Latin America (no new materials: stone, trim, door paint, timber, iron, clay, cement):
 *
 *   Villa        a stone architrave (eared) with a cornice head over the windows; a round-arched stone surround with a
 *                keystone for the door; a timber pergola and its posts (panel 4); a terracotta urn (panels 2, 5)
 *   Townhouse    the architrave and cornice head shared; a tall double door under a transom light; a roller blind's
 *                box and the blind let down from it (panel 3); the urn by the door
 *   Self-built   an exposed concrete frame member, proud of the hollow brick, its shuttering's marks on it (panels 1-6);
 *                the shophouse's canvas awning shared
 *   Colonial     a carved timber corbel under the deep eave (panel 1); an iron reja with its scrolled crest (1, 4, 6);
 *                a stucco crest over windows and doors (2, 4, 6); a timber balcony's turned balusters and its carved
 *                brackets (2, 5); the arched surround, the transom door and the lattice grille shared
 *
 * HM5n1, North America (no new materials; the sheets "North American - *.png", the plan's paragraph for each):
 *
 *   Shared       an iron lantern on a scrolled bracket (Spanish 1, 2, 4; the colonial's carriage lanterns); a squared
 *                timber member (stick trusses, stair rails, beams); a box cornice with dentils (colonial 1-6); a
 *                bracketed cornice over a panelled frieze (brownstone 1, triple-decker 5)
 *   Craftsman    a tapered square column on its pier's cap stone (1-6); a purlin's end under a verge; the stick truss in
 *                a gable is an assembly of timber members (hk_gable_truss); the porch's braces are HM4's knee brace
 *   Mid-century  a window wall's mullion bay (tall lights or a clerestory's short ones) and its transom bar (1, 3, 4); a
 *                flush door with staggered lights; its beams the timber member
 *   Colonial     a sidelight; a sectional garage door, single and double (1); the pediment an assembly of the dentil
 *                cornice and cornice heads raking up from it (hk_pediment); the portico's columns the shophouse's, the
 *                pediment's vent the link house's roundel
 *   Spanish      a bell on its yoke (1, 2); a pier's moulded cap, turned over its base (1); a round-headed window's
 *                frame (2); a chimney top with arched vents under a little tiled roof (6); barrel tiles' ends along an
 *                eave (1-6). The bell gable, arcades, towers and walls are the shell's (HM5n2, HM5n3)
 *   Triple-dk    a boxed porch column (1-6); a newel post (1); the bracketed cornice shared
 *   Brownstone   pedimented and flat window hoods on consoles (1); the entrance's hood on long consoles; a pair of arched
 *                doors under a fanlight (1); the bracketed cornice shared */

/* usual sizes (m) */
#define HK_SLIDE_W     1.60f   /* a Japanese sliding window: two sashes */
#define HK_SLIDE_H     1.10f
#define HK_AMADO_W     0.34f   /* a storm-shutter box beside its window (x 0..W out from the opening's edge) */
#define HK_AMADO_H     1.30f   /* ...standing from 0.05 under the opening's foot */
#define HK_HISASHI_D   0.50f   /* a door hood's reach */
#define HK_RIDGE_END_H 0.70f   /* a Chinese ridge end's height over the ridge line */
#define HK_EAVE_PITCH  0.25f   /* eave-end tiles' spacing (four a metre) */
#define HK_COUPLET_W   0.24f   /* a couplet's strip */
#define HK_COUPLET_H   1.50f
#define HK_FU          0.42f   /* the fu diamond's side */
#define HK_LANTERN_H   0.62f   /* a paper lantern from its hook (y 0) down to its tassel's end */
#define HK_LAT_W       1.00f   /* lattice windows */
#define HK_LAT_H       1.20f
#define HK_CAGE_D      0.36f   /* a window cage's reach from the wall */
#define HK_HAZARD_H    1.20f   /* a hazard sleeve's height */
#define HK_MAIL_W      0.96f   /* a bank of six mailboxes, two rows of three */
#define HK_MAIL_H      0.50f
#define HK_COL_H       3.00f   /* pilasters and round columns, base to abacus (stretched to the storey) */
#define HK_COL_R       0.17f   /* a round column's shaft at its foot */
#define HK_PIL_W       0.36f   /* a pilaster's shaft across */
#define HK_LOUVRE_W    1.20f   /* a louvred French window (the shophouse's) */
#define HK_LOUVRE_H    2.20f
#define HK_VENT_W      1.00f   /* a vent panel over a window */
#define HK_VENT_H      0.36f
#define HK_CREST_W     2.40f   /* a parapet's crest */
#define HK_CREST_H     0.95f
#define HK_PAGAR_W     1.40f   /* swing half doors, both leaves */
#define HK_PAGAR_H     1.35f   /* a leaf's height */
#define HK_PAGAR_Y     0.30f   /* their foot over the step */
#define HK_AWNING_D    1.10f   /* an awning's reach */
#define HK_AWNING_DROP 0.55f   /* ...and its fall over it */
#define HK_CARPORT_D   5.00f   /* a car porch's canopy, wall to front (stretched within a quarter) */
#define HK_CARPORT_RISE 0.55f  /* its crown over its springing at the wall */
#define HK_VENT_R      0.30f   /* a gable vent's roundel */
#define HK_HOOD_D      0.45f   /* a window hood's reach */
/* HM5b1b */
#define HK_PCB_H       0.92f   /* a precast balustrade's height, its coping's top */
#define HK_TIN_D       1.20f   /* a tin awning's reach */
#define HK_TIN_DROP    0.32f   /* ...and its fall over it */
#define HK_FRIEZE_H    0.36f   /* a veranda frieze's drop under its beam */
#define HK_DECO_W      2.60f   /* the deco parapet's pediment */
#define HK_DECO_H      0.95f
#define HK_ARCH_W      1.60f   /* a pointed arch's opening, jamb to jamb */
#define HK_ARCH_SPRING 2.10f   /* its springing over the opening's foot */
#define HK_ARCH_E      0.30f   /* its two centres' offset from the middle (the point's sharpness) */
#define HK_ARCH_BAND   0.16f   /* the arch's moulding */
#define HK_ARCH_ALFIZ  1.30f   /* the alfiz's half width (outside) */
#define HK_GIRIH       1.20f   /* a girih panel's side (three stars a side) */
#define HK_MASH_W      2.00f   /* a mashrabiya oriel: across, up, out */
#define HK_MASH_H      1.90f
#define HK_MASH_D      0.75f
#define HK_WIND_B      1.60f   /* a wind tower's plan, square */
#define HK_WIND_H      3.20f   /* ...over the roof it stands on */
#define HK_STUD_H      2.70f   /* a square studded door's height (its width HK_ARCH_W; the arched one springs at HK_ARCH_SPRING) */
#define HK_SPOUT_L     0.60f   /* a waterspout's reach */
#define HK_JAL_W       1.00f   /* a louvre window */
#define HK_JAL_H       1.20f
#define HK_SEC_W       0.95f   /* a security door over a front door */
#define HK_SEC_H       2.10f
#define HK_CCTV_L      0.30f   /* a camera's bracket out from its wall */
/* HM5b1c */
#define HK_ARCHI_W     1.00f   /* the window an architrave is built round */
#define HK_ARCHI_H     1.60f
#define HK_ARCHI_B     0.16f   /* its band (the cornice head's foot on the head's top, HK_ARCHI_H + HK_ARCHI_B) */
#define HK_RARCH_W     1.50f   /* a round arch's opening, jamb to jamb */
#define HK_RARCH_SPRING 2.10f  /* its springing over the opening's foot */
#define HK_PERGOLA_D   2.60f   /* a pergola's rafters out from the wall */
#define HK_URN_H       0.75f   /* a terracotta urn's height to its lip */
#define HK_DDOOR_W     1.30f   /* a double door with its transom: the opening */
#define HK_DDOOR_H     3.00f
#define HK_TRANSOM_H   0.60f   /* ...the transom light's share of it */
#define HK_FRAME_W     0.25f   /* an exposed frame member's face across */
#define HK_FRAME_P     0.06f   /* ...proud of the infill */
#define HK_CORBEL_L    0.75f   /* a carved eave corbel's reach */
#define HK_CORBEL_H    0.38f   /* ...and its drop down the wall */
#define HK_REJA_W      1.20f   /* a reja: the window it cages */
#define HK_REJA_H      1.60f
#define HK_REJA_D      0.22f   /* its reach from the wall */
#define HK_REJA_CREST  0.42f   /* its crest over the head */
#define HK_WCREST_W    1.50f   /* a stucco crest over a window */
#define HK_WCREST_H    0.55f
#define HK_TBAL_H      1.00f   /* a timber balcony's handrail */
#define HK_TBRACKET_L  0.85f   /* a balcony's carved bracket: out from the wall, down it */
#define HK_TBRACKET_D  0.90f
/* HM5n1 */
#define HK_ILANTERN_Z  0.30f   /* an iron lantern's middle off the wall */
#define HK_TMEMBER     0.14f   /* a timber member's section, square */
#define HK_DENTIL_H    0.36f   /* a dentil cornice's height over its foot */
#define HK_DENTIL_D    0.30f   /* ...its corona's reach (its cyma 0.035 more) */
#define HK_BCORNICE_H  0.85f   /* a bracketed cornice's height over its foot */
#define HK_BCORNICE_D  0.55f   /* ...its corona's reach (its cyma 0.06 more) */
#define HK_TCOL_H      2.10f   /* a tapered column from its pier's top to the porch beam (stretched) */
#define HK_PURLIN_OUT  0.70f   /* a purlin's end out from its gable wall */
#define HK_SIDE_W      0.40f   /* a sidelight's opening (HK_DOOR_H tall) */
#define HK_GARAGE_W    2.60f   /* a single garage door's opening */
#define HK_GARAGE2_W   5.00f   /* ...a double one's */
#define HK_GARAGE_H    2.20f
#define HK_BELL_H      0.55f   /* a bell from its yoke's underside to its lip */
#define HK_PIER_W      0.50f   /* the pier a moulded cap is built for (x and z stretched to the pier) */
#define HK_RWIN_W      1.40f   /* a round-headed window's opening */
#define HK_RWIN_H      2.30f   /* ...to its crown (springing HK_RWIN_H - HK_RWIN_W / 2) */
#define HK_SCHIM_W     0.70f   /* the stack a Spanish chimney top stands on, square */
#define HK_TILE_PITCH  0.20f   /* barrel tiles along an eave: five pans a metre */
#define HK_BCOL_H      2.60f   /* a boxed porch column (stretched to its porch) */
#define HK_NEWEL_H     1.15f   /* a newel post */
#define HK_WHOOD_W     1.10f   /* the window a hood is built over */
#define HK_DHOOD_W     1.70f   /* the door opening an entrance hood's consoles flank */
#define HK_ADOOR_W     1.40f   /* a pair of arched doors' opening */
#define HK_ADOOR_SPRING 2.40f  /* ...its springing (its crown HK_ADOOR_W / 2 more) */

/* the builders (pmodel_kit.c's table holds them) */
void m_h_win_sliding(Pm *pm);  void m_h_win_sliding_frost(Pm *pm);
void m_h_amado(Pm *pm);        void m_h_amado_rail(Pm *pm);    void m_h_hisashi(Pm *pm);    void m_h_slats(Pm *pm);
void m_h_ridge_end(Pm *pm);    void m_h_ridge_end_kr(Pm *pm);  void m_h_eave_tiles(Pm *pm);
void m_h_knocker(Pm *pm);      void m_h_drum_stone(Pm *pm);    void m_h_couplet(Pm *pm);    void m_h_fu(Pm *pm);
void m_h_lantern_paper(Pm *pm);
void m_h_lattice(Pm *pm);      void m_h_lattice_kr(Pm *pm);    void m_h_cage(Pm *pm);
void m_h_hazard(Pm *pm);       void m_h_mailbox(Pm *pm);
void m_h_pilaster(Pm *pm);     void m_h_column(Pm *pm);        void m_h_win_louvre(Pm *pm); void m_h_vent_panel(Pm *pm);
void m_h_crest(Pm *pm);        void m_h_pintu_pagar(Pm *pm);   void m_h_awning(Pm *pm);
void m_h_carport(Pm *pm);      void m_h_gable_vent(Pm *pm);    void m_h_win_hood(Pm *pm);
/* HM5b1b */
void m_h_grille_orn(Pm *pm);   void m_h_balustrade_pc(Pm *pm); void m_h_awning_tin(Pm *pm);
void m_h_frieze(Pm *pm);       void m_h_deco_roundel(Pm *pm);
void m_h_arch_surround(Pm *pm); void m_h_girih(Pm *pm);        void m_h_mashrabiya(Pm *pm); void m_h_wind_tower(Pm *pm);
void m_h_door_studded(Pm *pm); void m_h_door_studded_arch(Pm *pm); void m_h_grille_lattice(Pm *pm); void m_h_waterspout(Pm *pm);
void m_h_win_jalousie(Pm *pm); void m_h_door_security(Pm *pm); void m_h_cctv(Pm *pm);
/* HM5b1c */
void m_h_architrave(Pm *pm);   void m_h_cornice_head(Pm *pm);  void m_h_arch_stone(Pm *pm);
void m_h_pergola(Pm *pm);      void m_h_pergola_post(Pm *pm);  void m_h_urn(Pm *pm);
void m_h_door_transom(Pm *pm); void m_h_blind_box(Pm *pm);     void m_h_blind(Pm *pm);
void m_h_frame_strip(Pm *pm);
void m_h_corbel_carved(Pm *pm); void m_h_reja(Pm *pm);         void m_h_win_crest(Pm *pm);
void m_h_baluster_timber(Pm *pm); void m_h_bracket_timber(Pm *pm);
/* HM5b2c */
void m_h_door_studded_round(Pm *pm);
/* HM5n1 */
void m_h_lantern_iron(Pm *pm); void m_h_timber_member(Pm *pm); void m_h_cornice_dentil(Pm *pm); void m_h_cornice_bracket(Pm *pm);
void m_h_column_taper(Pm *pm); void m_h_purlin_end(Pm *pm);
void m_h_win_wall(Pm *pm);     void m_h_transom_bar(Pm *pm);   void m_h_door_flush(Pm *pm);
void m_h_sidelight(Pm *pm);    void m_h_garage(Pm *pm);        void m_h_garage2(Pm *pm);
void m_h_bell(Pm *pm);         void m_h_pier_cap(Pm *pm);      void m_h_win_round(Pm *pm);  void m_h_chimney_spanish(Pm *pm);
void m_h_tile_ends(Pm *pm);
void m_h_column_boxed(Pm *pm); void m_h_newel(Pm *pm);
void m_h_hood_pediment(Pm *pm); void m_h_hood_flat(Pm *pm);    void m_h_door_hood(Pm *pm);  void m_h_door_arch2(Pm *pm);
void m_h_cornice_bracket_stone(Pm *pm);   /* HM5n2c */
/* HM5n1's assemblies (each places modules with the builder's current transform as its frame):
 * A craftsman's stick truss in a gable: its frame's origin the gable's foot (the eaves' level) at its middle on the
 * wall's face, half its span `half`, the roof's pitch (degrees): a collar under the verges, a king post up to the apex,
 * struts out from its foot to the verges; timber members proud of the wall. */
void hk_gable_truss(Pm *pm, float half, float pitch);
/* A pediment (the builder's colonial's front gable and portico): the level dentil cornice across the gable's foot (its
 * frame's origin the foot's middle on the wall's face) from -half to half, returning `ret` back along each side (0:
 * none), and the cornice heads raking up from its top's ends to the apex at `pitch` degrees, plumb-jointed there. */
void hk_pediment(Pm *pm, float half, float pitch, float ret);
/* A pointed arch's intrados (HK_ARCH_*, its jambs at x -HK_ARCH_W/2 and +HK_ARCH_W/2) grown by `grow` (a moulding's
 * outer line): its height over the opening's foot at x, where |x| is within its half span; and its apex. The
 * surround, the arched door and HM5b2's openings share it. */
float hk_arch_y(float x, float grow);
float hk_arch_apex(float grow);

/* Module frames:
 *   win_sliding(_frost)  in an opening HK_SLIDE_W x HK_SLIDE_H: an aluminium frame, two sashes overlapping at the middle,
 *                        the right one in front; _frost carries milky panes in both (lit by night)
 *   amado                on a wall: the pocket box x 0..HK_AMADO_W beside an opening's edge (x 0), y -0.05..HK_AMADO_H-0.05,
 *                        0.13 m deep; its face ribbed
 *   amado_rail           a run x 0..1: the channel the shutters slide in, over an opening's head (its foot on y 0)
 *   hisashi              a run x 0..1: a thin flat hood out HK_HISASHI_D from the wall, its top at y 0 falling 3 degrees
 *   slats                a run x 0..1 and y 0..1 (both stretched): horizontal timber slats on two battens off the wall
 *   ridge_end(_kr)       standing on a ridge's end: the ridge runs along +x from x 0 at y 0 (its tiles' top); the
 *                        ornament rises to HK_RIDGE_END_H and curls back over the ridge (Korea's a lower upswept block)
 *   eave_tiles           a run x 0..1: four round end caps and drip tiles under them along an eave's edge, the origin at
 *                        the covering's lower edge (z 0 its face), the caps facing +z
 *   knocker              on a door's face: a round plate and a hanging ring, centred on the origin
 *   drum_stone           standing: a stone block, a drum on edge over it (its axis along x), centred
 *   couplet / fu         flat on a wall: a strip HK_COUPLET_W x HK_COUPLET_H from y 0 centred on x; the diamond centred
 *   lantern_paper        hung from its hook at the origin: a red paper body, black caps, a tassel down to -HK_LANTERN_H
 *   lattice(_kr)         in an opening HK_LAT_W x HK_LAT_H: a timber frame, the fret (China's) or the fine grid
 *                        (Korea's), paper behind (frosted glass's material, lit by night)
 *   cage                 over an opening: x -0.5..0.5, y 0..1 (stretched to the opening and a margin), out to HK_CAGE_D
 *   hazard               a sleeve round a square column: x and z -0.5..0.5 (stretched to the column), y 0..HK_HAZARD_H
 *   mailbox              on a wall: the bank's foot at y 0, centred, HK_MAIL_W x HK_MAIL_H
 *   pilaster             on a wall: a base, a shaft HK_PIL_W across, a capital, y 0..HK_COL_H
 *   column               standing: plinth, base, a tapering round shaft, a capital, y 0..HK_COL_H
 *   win_louvre           in an opening HK_LOUVRE_W x HK_LOUVRE_H: two leaves of louvres, a top light
 *   vent_panel           on a wall: a pierced panel HK_VENT_W x HK_VENT_H from y 0 centred (over a window's head)
 *   crest                standing on a parapet's top (y 0), centred, its face on z 0: HK_CREST_W x HK_CREST_H
 *   pintu_pagar          in a door's opening, both leaves HK_PAGAR_W across, their foot HK_PAGAR_Y over y 0, on the
 *                        wall's face (z 0..0.05)
 *   awning               a run x 0..1 (whole metres): canvas from the wall at y 0 out HK_AWNING_D and down HK_AWNING_DROP,
 *                        a valance, one folding arm a metre
 *   carport              a run x 0..1 (bays of about 1.5 m): a curved steel rib at x 0 from the wall (z 0, y 0) out to
 *                        HK_CARPORT_D, frosted sheet over it, the front's edge beam
 *   gable_vent           on a wall: a louvred roundel of radius HK_VENT_R centred on the origin
 *   win_hood             a run x 0..1: an aluminium hood over a window, its back at y 0 on the wall, out HK_HOOD_D
 *
 * HM5b1b:
 *   grille_orn           over an opening, as HM4's grille: x -0.5..0.5, y 0..1 (stretched), on the wall's face
 *   balustrade_pc        a run x 0..1 (whole metres), standing on y 0 centred on z 0: a plinth, pierced precast panels
 *                        between piers, a coping to HK_PCB_H
 *   awning_tin           a run x 0..1 (whole metres): corrugated tin from the wall at y 0 out HK_TIN_D and down
 *                        HK_TIN_DROP, a steel strut under each metre
 *   frieze               a run x 0..1 (four arches a metre): fretwork hung from a beam's underside at y 0 down
 *                        HK_FRIEZE_H, centred on z 0
 *   deco_roundel         standing on a parapet's top (y 0), centred, its face on z 0: HK_DECO_W x HK_DECO_H
 *   arch_surround        on a wall round a door opening HK_ARCH_W wide from y 0 up to the arch's apex: jambs, the
 *                        pointed arch's moulding, carved spandrels in a rectangular alfiz; the corners between the
 *                        arch and a square opening filled back 0.35 m into the wall (so a square opening reads arched)
 *   girih                a screen x 0..HK_GIRIH, y 0..HK_GIRIH, centred on z 0: eight-pointed stars tied in a grid
 *   mashrabiya           an oriel on a wall: its floor's middle at the origin, HK_MASH_W across, out HK_MASH_D, up
 *                        HK_MASH_H; corbels under it, a cornice over it; lattice (lit by night behind) on three faces
 *   wind_tower           standing on a roof at y 0, centred: HK_WIND_B square, HK_WIND_H tall
 *   door_studded(_arch)  in an opening HK_ARCH_W wide: two timber leaves to HK_STUD_H (or to the pointed arch),
 *                        iron straps and studs, ring pulls; the leaves' faces z 0..0.08
 *   grille_lattice       over a small opening: x -0.5..0.5, y 0..1 (stretched), on the wall's face: a timber frame,
 *                        diagonal lattice
 *   waterspout           on a wall at a parapet's foot (y 0 its trough's floor at the wall), out along +z, falling
 *   win_jalousie         in an opening HK_JAL_W x HK_JAL_H: a frame, two banks of glass blades in their clips
 *   door_security        over a door's opening HK_SEC_W x HK_SEC_H, its foot's middle at the origin, z 0..0.05
 *   cctv                 on a wall: the bracket's plate centred on the origin, the camera HK_CCTV_L out, looking down
 *                        along +z
 *
 * HM5b1c:
 *   architrave           on a wall round an opening HK_ARCHI_W x HK_ARCHI_H (its foot at y 0, centred; stretched to the
 *                        opening): jambs, the head, ears at its corners, a bead, blocks under the jambs; 0.05-0.08 proud
 *   cornice_head         a run x 0..1 (stretched along x alone): frieze, corona and cyma, its foot at y 0 on the
 *                        architrave's top, out 0.16 at most
 *   arch_stone           on a wall round a door opening HK_RARCH_W wide, a half circle springing at HK_RARCH_SPRING (its
 *                        foot at y 0, centred; stretched to the shell's arch): plinths, jambs, imposts, voussoirs, a
 *                        keystone 0.11 proud
 *   pergola              a run x 0..1 (whole metres): rafters from the wall (z 0) out HK_PERGOLA_D, their top at y 0; the
 *                        beam under them centred HK_PERGOLA_D - 0.39 out, its underside at y -0.40
 *   pergola_post         standing, y 0..1 stretched (to the beam's underside), 0.13 square
 *   urn                  standing on y 0 centred, HK_URN_H to its lip, 0.26 m round its belly
 *   door_transom         in an opening HK_DDOOR_W x HK_DDOOR_H: frame, two panelled leaves, the transom's glass and fan
 *                        over HK_TRANSOM_H; the leaves' faces z 0..0.07
 *   blind_box            a run x 0..1 over an opening's head (y 0..0.22), out 0.2
 *   blind                x 0..1, y -1..0, both stretched (the box's run; how far the blind is down), z 0.06..0.18
 *   frame_strip          a run x 0..1 (stretched along the member; turned upright for a column): y 0..HK_FRAME_W,
 *                        z 0..HK_FRAME_P
 *   corbel_carved        on a wall, its top at y 0, out HK_CORBEL_L, down HK_CORBEL_H; 0.13 across (x centred)
 *   reja                 over an opening HK_REJA_W x HK_REJA_H (foot at y 0, centred; stretched within a quarter): out
 *                        HK_REJA_D, its crest HK_REJA_CREST over the head
 *   win_crest            on a wall from y 0 (over a head) centred, HK_WCREST_W x HK_WCREST_H, 0.09 proud
 *   baluster_timber      a run x 0..1 (whole metres), standing on y 0 centred on z 0: a post at x 0..0.1, balusters, a
 *                        handrail to HK_TBAL_H (end a run with one post more)
 *   bracket_timber       on a wall, its top at y 0, out HK_TBRACKET_L, down HK_TBRACKET_D; 0.14 across (x centred)
 *
 * HM5b2c:
 *   door_studded_round   as door_studded_arch, in an opening HK_RARCH_W wide under a half circle springing at
 *                        HK_RARCH_SPRING (the arch_stone's)
 *
 * HM5n1:
 *   lantern_iron         on a wall: the plate's middle at the origin, the arm at y 0.2 out to the lantern HK_ILANTERN_Z out,
 *                        the lantern hung under it down to y -0.32; its glass lit by night
 *   timber_member        a run x 0..1 (stretched along the member): HK_TMEMBER square, centred on y, z 0..HK_TMEMBER
 *   cornice_dentil       a run x 0..1 (whole metres): its foot at y 0, HK_DENTIL_H tall, out HK_DENTIL_D (+0.035)
 *   cornice_bracket      a run x 0..1 (whole metres, a bracket at x 0.5): its foot at y 0, HK_BCORNICE_H tall, out
 *                        HK_BCORNICE_D (+0.06)
 *   column_taper         standing on its pier's top: a cap stone 0.74 square (y 0..0.12), the column to HK_TCOL_H
 *                        (stretched to the beam)
 *   purlin_end           on a gable wall under its verge: its top at y 0, 0.12 across (x centred), out HK_PURLIN_OUT
 *   win_wall             a run x 0..1 and y 0..1 (both stretched): a mullion at x 0..0.05 through the glass's plane
 *                        (z -0.04..0.09); end a run with one more
 *   transom_bar          a run x 0..1: a rail centred on y 0 through the glass's plane (z -0.04..0.1)
 *   door_flush           in an opening HK_DOOR_W x HK_DOOR_H: frame, slab z 0..0.04, four lights, a pull
 *   sidelight            in an opening HK_SIDE_W x HK_DOOR_H: frame, a panel to 0.55, glass in five lights
 *   garage / garage2     in an opening HK_GARAGE_W (HK_GARAGE2_W) x HK_GARAGE_H: trim round it on the wall (0.09 wide),
 *                        the sections' faces z -0.03..0.01, lights in the top one
 *   bell                 hung from its yoke's axle at the origin: the yoke across x -0.47..0.47, the bell's lip at
 *                        y -0.06 - HK_BELL_H
 *   pier_cap             standing on a pier's top (y 0), HK_PIER_W square (x and z stretched to it), 0.3 tall, 0.07 out
 *                        all round; rotated half a turn about z (its foot at the pier's foot + 0.3) it is the base
 *   win_round            in an opening HK_RWIN_W wide with a half-circle head, HK_RWIN_H to its crown: the frame z 0..0.07
 *   chimney_spanish      standing on a stack's top (y 0), HK_SCHIM_W square centred: 0.9 tall to its roof's apex
 *   tile_ends            a run x 0..1 (whole metres): the origin at the covering's lower edge, the tiles back along -z
 *                        0.3, covers at x 0, 0.2, ... (the first 0.075 before the run's start), 0.12 tall
 *   column_boxed         standing, y 0..HK_BCOL_H (stretched to its porch), 0.37 square at its capital
 *   newel                standing, y 0..HK_NEWEL_H, 0.23 square at its cap
 *   hood_pediment / hood_flat   on a wall over a window HK_WHOOD_W wide, the head's middle at the origin: consoles down
 *                        to y -0.42 beside it, the cornice 1.58 across at y 0.24..0.37 out 0.23, the pediment to 0.71
 *   door_hood            on a wall over a door's opening HK_DHOOD_W wide, the head's middle at the origin: consoles from
 *                        y -1.28 beside it, the cornice 2.5 across at y 0.38..0.62 out 0.5
 *   door_arch2           in an opening HK_ADOOR_W wide with a half-circle head springing at HK_ADOOR_SPRING: frame,
 *                        fanlight, two leaves z 0..0.075 */
