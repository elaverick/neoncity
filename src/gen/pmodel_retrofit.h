#pragma once
#include "pmodel.h"

/* The houses' shared retrofit kit (residential roadmap HM5c1, ~/.claude/plans/residential-buildings.md; the user's
 * concept sheets in docs/reference/international-residential, where every sheet carries it on panel 1, the
 * original house, as well as on the retrofits of panels 2-6): what a megacity's owners bolt onto a house of any
 * age. Solar canopies on steel frames with downlights under them and panels laid flat on slopes; water tanks,
 * black plastic and steel, on the roof and on tall steel stands, with their pipework; copper and steel risers
 * down the walls; breeze-block screens; pots, troughs, climbing vines and trailing plants; LED strips and
 * downlights under slabs and canopies; wall lanterns and bulkheads; meter boxes; aerials; roof railings; steel
 * security gates and razor wire.
 *
 * Frames follow pmodel_house.h's (a wall piece's face at z 0, out along +z, x along the wall, y up; runs x 0..1
 * stretched by their instance; standing pieces on y 0 centred). Materials are the houses' own (PMAT_HTRIM on,
 * shaded by house.glsl shadeHouseKit), the retrofit's from PMAT_HGALV: galvanised and painted steel, copper,
 * black tank plastic, solar cells, breeze concrete, flowers, and two that glow at night by the city's clock
 * (an LED's diffuser, a lantern's glass). A gate's paint is the unit's door colour (PMAT_HDOOR). */

/* usual sizes (m) */
#define HR_PANEL_W     1.00f   /* a solar panel across (x) */
#define HR_PANEL_L     1.65f   /* ...and along (z) */
#define HR_PANEL_H     0.10f   /* its mounting feet to its glass */
#define HR_ROW_N       3       /* panels in a solar row module (side by side along x) */
#define HR_TANK_D      1.08f   /* a 1000 litre tank's diameter, and height */
#define HR_TANK_H      1.25f
#define HR_STEEL_D     0.90f   /* a steel tank */
#define HR_STEEL_H     1.55f   /* with its legs */
#define HR_STAND_W     1.20f   /* a tank stand's legs, square */
#define HR_STAND_BAY   1.50f   /* one braced bay of a stand */
#define HR_STAND_TOP   0.10f   /* its platform's depth */
#define HR_PIPE_CU     0.028f  /* a copper riser's radius */
#define HR_PIPE_FE     0.040f  /* a steel one's */
#define HR_BEND        0.10f   /* an elbow's bend radius (the pipes' axes) */
#define HR_PIPE_Z      0.07f   /* a riser's axis off the wall */
/* HM10b1: North America's service runs: the steel pipe's pieces scaled to a run's radii (100-300 mm across), the axis off
 * the wall scaled with them (HR_PIPE_Z: the clip's leg), the short-radius bend, a flange, a cabinet, a junction box */
#define HR_BEND_SR     0.06f   /* a short-radius bend's radius on HR_PIPE_FE (1.5 radii) */
#define HR_FLANGE_R    0.068f  /* a flange's plates on HR_PIPE_FE */
#define HR_CAB_W       0.56f
#define HR_CAB_H       0.78f
#define HR_CAB_D       0.30f
#define HR_PBOX_W      2.00f   /* HM10b3b2: the plant box on the ridge (COL5's): across, */
#define HR_PBOX_H      1.55f   /* ...high (its foot sat in the ridge), */
#define HR_PBOX_D      1.30f   /* ...deep */
#define HR_JBOX_W      0.24f
#define HR_JBOX_H      0.30f
#define HR_JBOX_D      0.13f
#define HR_BREEZE      1.20f   /* a breeze-block panel (three blocks of 0.4 m square) */
#define HR_BREEZE_T    0.10f
#define HR_BREEZE_TW   1.00f   /* HM10: the solid towers' panel: two blocks of 0.5 m square by two, 0.2 m deep, webs 70 mm */
#define HR_BREEZE_TW_T 0.20f
/* HM10b3a: the colonial's design 3's plant: the stack's header tank (along x, across z, to its lid), the roof's vessel
 * (its length, radius and axis's height), the water heater (across, and up the slope to its manifold) */
#define HR_HDR_L       1.50f
#define HR_HDR_D       1.15f
#define HR_HDR_H       0.42f
#define HR_HDR_LID_X   0.50f   /* its lid's half sizes along and across */
#define HR_HDR_LID_Z   0.32f
#define HR_HDR_VENT_X  0.195f  /* its vents' middles along it */
#define HR_HDR_STUB_X  0.35f   /* its stub along it (on its +z side, HR_HDR_D / 2 + 0.1 out) */
#define HR_VES_L       1.80f
#define HR_VES_R       0.28f
#define HR_VES_Y       0.42f
#define HR_VESV_R      0.42f   /* HM10b4a2: the vertical vessel: its radius, its cone's height from its pipe's foot, its cylinder's */
#define HR_VESV_C      0.60f
#define HR_VESV_H      3.30f
#define HR_VESV_P      0.10f   /* ...the pipe's radius at the cone's foot */
#define HR_STH_W       1.90f
#define HR_STH_L       1.50f
#define HR_RAIL_H      1.00f   /* a roof railing */
#define HR_GATE_W      1.00f   /* a security gate's leaf */
#define HR_GATE_H      2.10f
#define HR_SHEET_H     1.80f   /* a sheet gate (a yard's: HM7 sets it in the boundary) */
#define HR_RAZOR_D     0.50f   /* a razor wire coil */
#define HR_METER_W     0.36f
#define HR_METER_H     0.50f
#define HR_LANTERN_Z   0.22f   /* a lantern's middle off the wall */
#define HR_AERIAL_H    2.40f   /* a mast */
#define HR_HATCH_W     0.9f    /* HM10b4a: a sliding glass roof hatch across (x), */
#define HR_HATCH_L     1.3f    /* ...along (z, its lid sliding back +z), */
#define HR_HATCH_H     0.18f   /* ...its kerb's height over the deck */
#define HR_POST        0.08f   /* a canopy's square post */
#define HR_BEAM_H      0.14f   /* a canopy's beams */
#define HR_VINE_DEPTH  0.10f   /* HMv: a vine's card off its wall: the depth of its leaves (vine.json's params[0] must match) */
/* HM6c1: the houses' own */
#define HR_AC_W        0.80f   /* a condenser: the street's aircon.glb's size, which the module is where the model is loaded (m_r_aircon) */
#define HR_AC_H        0.533f
#define HR_AC_D        0.239f
#define HR_AC_GAP      0.03f   /* its back off its wall (the props layer's AIRCON_GAP) */
#define HR_AC_PAD_H    0.08f   /* a ground pad */
#define HR_AC_PAD_D    0.55f
#define HR_DUCT_W      0.075f  /* line set trunking */
#define HR_DUCT_D      0.06f
#define HR_DISH_D      0.60f   /* a dish across (the module's; 0.45 and 0.8 scaled) */
#define HR_DISH_ARM_Y  0.22f   /* a wall arm's mast top over its plate's middle... */
#define HR_DISH_ARM_Z  0.30f   /* ...and out from the wall */
#define HR_DISH_FOOT_H 0.90f   /* a roof stand's mast top */
/* HM6c2: the street's. Bins (a wheelie bin's 240 litres: scaled for a North American cart and a 120 litre bin) */
#define HR_BIN_W       0.60f   /* a wheelie bin across (x), deep (z: its handle and wheels at -z), tall to its lid's top */
#define HR_BIN_D       0.74f
#define HR_BIN_H       1.07f
#define HR_DUSTBIN_R   0.265f  /* a dustbin's lid's radius and its top */
#define HR_DUSTBIN_H   0.74f
#define HR_SACK_R      0.25f   /* a sack's girth and height */
#define HR_SACK_H      0.62f
#define HR_BASKET_H    1.20f   /* Brazil's basket on its post: its rim's top, and its size */
#define HR_BASKET_W    0.64f
#define HR_BASKET_D    0.40f
/* Poles and lines: a pole's nominal height (stretched to its own), its radius at its foot and its top (the round concrete
 * pole's, the timber's; the square's half sides), a crossarm's wires over its middle (on the insulators' tops) and the
 * insulators along it, a rack's spools (the secondaries and drops), a house's hook */
#define HR_POLE_H      10.0f
#define HR_POLE_R0     0.19f
#define HR_POLE_R1     0.125f
#define HR_TPOLE_R0    0.165f
#define HR_TPOLE_R1    0.11f
#define HR_SPOLE_X0    0.15f   /* the square pole: half its width along the line at its foot and top, half its depth */
#define HR_SPOLE_X1    0.09f
#define HR_SPOLE_Z     0.10f
#define HR_ARM_WIRE_Y  0.215f
#define HR_ARM_N       3
static const float HR_ARM_X[HR_ARM_N] = { -0.95f, 0.35f, 0.95f };
#define HR_RACK_PITCH  0.20f   /* three spools up a strap: the lowest at y 0 */
#define HR_RACK_Z      0.065f  /* a spool's waist off the strap's back */
#define HR_HOOK_Z      0.065f
#define HR_XF_R        0.25f   /* a transformer's can and how far its middle stands off its back */
#define HR_XF_Z        0.33f
#define HR_XF_H        0.92f
#define HR_SLEEVE_H    2.0f
/* HM6d2: a roof's wear. A tarp (1 x 1, stretched to its size) is held down at its weights' points (x across it, z down it, in
 * its unit square: where the dresser sets them); a tyre, a sandbag and a concrete block are what holds it (and a sheet roof) */
#define HR_TARP_NW     6
static const float HR_TARP_WT[HR_TARP_NW][2] = { { -0.43f, 0.06f }, { 0.0f, 0.05f }, { 0.43f, 0.06f },
                                                  { -0.43f, 0.94f }, { 0.43f, 0.94f }, { 0.0f, 0.55f } };
#define HR_TYRE_R      0.29f   /* a car tyre's outer radius, its bead's, its width (lying flat) */
#define HR_TYRE_RI     0.19f
#define HR_TYRE_W      0.19f
#define HR_SANDBAG_W   0.58f   /* a filled sandbag lying flat: long (x), wide (z), its height */
#define HR_SANDBAG_D   0.36f
#define HR_SANDBAG_H   0.13f
#define HR_BLOCK_W     0.44f   /* a concrete block lying on its side */
#define HR_BLOCK_D     0.215f
#define HR_BLOCK_H     0.10f
/* HMv: the vine atlas's plants, in its order (tools/vine_pack.py; house.glsl shadeVine) */
enum { HR_VINE_CLEMATIS, HR_VINE_IVY, HR_VINE_WISTERIA, HR_VINE_PASSION, HR_VINE_BOUGAINVILLEA, HR_VINE_THUNBERGIA, HR_VINE_SPECIES };

/* the builders (pmodel_kit.c's table holds them) */
void m_r_solar_panel(Pm *pm);  void m_r_solar_row(Pm *pm);
void m_r_frame_post(Pm *pm);   void m_r_frame_beam(Pm *pm);
void m_r_downlight(Pm *pm);    void m_r_led_strip(Pm *pm);
void m_r_tank_poly(Pm *pm);    void m_r_tank_steel(Pm *pm);  void m_r_stand_bay(Pm *pm);  void m_r_stand_top(Pm *pm);
void m_r_pipe_cu(Pm *pm);      void m_r_pipe_fe(Pm *pm);     void m_r_elbow_cu(Pm *pm);   void m_r_elbow_fe(Pm *pm);
void m_r_valve(Pm *pm);        void m_r_pipe_clip(Pm *pm);
void m_r_elbow_sr(Pm *pm);     void m_r_flange(Pm *pm);      void m_r_cabinet(Pm *pm);    void m_r_jbox(Pm *pm);   /* HM10b1 */
void m_r_breeze_diamond(Pm *pm); void m_r_breeze_ring(Pm *pm); void m_r_breeze_star(Pm *pm);
void m_r_breeze_tower(Pm *pm);
void m_r_breeze_twring(Pm *pm);
/* HM10b3a: the colonial's design 3's plant (its sheet's panel 3): the stack's header tank, the roof's vessel, the
 * evacuated-tube water heater */
void m_r_header_tank(Pm *pm); void m_r_vessel(Pm *pm); void m_r_solar_tubes(Pm *pm);
void m_r_plant_box(Pm *pm);   /* HM10b3b2 */
void m_r_pane(Pm *pm);        /* HM10b3b3 */
void m_r_hatch(Pm *pm);       /* HM10b4a */
void m_r_vessel_v(Pm *pm);    /* HM10b4a2 */
void m_r_breeze_x(Pm *pm);    /* HM10b4b */
void m_r_rail(Pm *pm);
void m_r_meter(Pm *pm);        void m_r_lantern(Pm *pm);     void m_r_bulkhead(Pm *pm);
void m_r_gate_bars(Pm *pm);    void m_r_gate_sheet(Pm *pm);  void m_r_razor(Pm *pm);
void m_r_trough(Pm *pm); void m_h_bed_soil(Pm *pm);
void m_r_vine(Pm *pm);
void m_r_aerial_yagi(Pm *pm);  void m_r_aerial_cross(Pm *pm);
/* HM6c1 (frames below) */
/* the office floors' furniture and fittings (pmodel_office.c; pmodel.h PMK_O_*) */
void m_o_chair(Pm *pm);     void m_o_desk(Pm *pm);       void m_o_computer(Pm *pm);   void m_o_lamp(Pm *pm);     void m_o_partition(Pm *pm);
void m_o_cabinet(Pm *pm);   void m_o_blackboard(Pm *pm); void m_o_intray(Pm *pm);     void m_o_phone(Pm *pm);    void m_o_pen(Pm *pm);
void m_o_armchair(Pm *pm);  void m_o_printer(Pm *pm);    void m_o_side_table(Pm *pm); void m_o_table(Pm *pm);    void m_o_screen(Pm *pm);
void m_o_diffuser(Pm *pm);  void m_o_sofa(Pm *pm);       void m_o_card(Pm *pm);       void m_o_rug(Pm *pm);      void m_o_book_flat(Pm *pm);
void m_o_book_up(Pm *pm);   void m_o_mug(Pm *pm);        void m_o_troffer(Pm *pm);    void m_o_pendant(Pm *pm);  void m_o_shade(Pm *pm);  void m_o_table_lamp(Pm *pm);
void m_o_box(Pm *pm);
/* EI4a */
void m_o_glow(Pm *pm);      void m_o_pane(Pm *pm);       void m_o_wedge(Pm *pm);    void m_o_lift(Pm *pm);
void m_o_sign(Pm *pm);      void m_o_espresso(Pm *pm);   void m_o_cups(Pm *pm);     void m_o_cafe_table(Pm *pm);  void m_o_stool(Pm *pm);   /* EI9c */
void m_o_nixie1(Pm *pm);    void m_o_nixie2(Pm *pm);     void m_o_nixie3(Pm *pm);   /* (pmodel_nixie.c) */
void m_o_plant0(Pm *pm);    void m_o_plant1(Pm *pm);     void m_o_plant2(Pm *pm);     void m_o_plant3(Pm *pm);   void m_o_plant4(Pm *pm);  void m_o_plant5(Pm *pm);
/* the urban pod's pieces (pmodel.h PMK_V_POD_*) */
void m_v_pod_body(Pm *pm);  void m_v_pod_glass(Pm *pm);  void m_v_pod_door_l(Pm *pm);  void m_v_pod_door_l_glass(Pm *pm);
void m_v_pod_door_r(Pm *pm);  void m_v_pod_door_r_glass(Pm *pm);
void m_r_aircon(Pm *pm);  void m_r_ac_bracket(Pm *pm);  void m_r_ac_pad(Pm *pm);  void m_r_duct(Pm *pm);  void m_r_lineset(Pm *pm);
void m_r_dish(Pm *pm);  void m_r_dish_arm(Pm *pm);  void m_r_dish_foot(Pm *pm);  void m_r_number(Pm *pm);
/* HM6c2 (frames below) */
void m_r_wheelie(Pm *pm);  void m_r_dustbin(Pm *pm);  void m_r_sack(Pm *pm);  void m_r_basket(Pm *pm);
void m_r_pole_round(Pm *pm);  void m_r_pole_square(Pm *pm);  void m_r_pole_timber(Pm *pm);  void m_r_pole_sleeve(Pm *pm);
void m_r_arm_timber(Pm *pm);  void m_r_arm_steel(Pm *pm);  void m_r_transformer(Pm *pm);  void m_r_rack(Pm *pm);  void m_r_hook(Pm *pm);
/* HM6d2 (frames below) */
void m_r_tarp(Pm *pm);  void m_r_tyre(Pm *pm);  void m_r_sandbag(Pm *pm);  void m_r_block(Pm *pm);
/* HM5e3: boundaries (x 0..1 and y 0..1 stretched, centred on z 0: a run's piece or a gate's leaf) */
void m_r_fence_steel(Pm *pm);  void m_r_fence_mesh(Pm *pm);  void m_r_gate_pierced(Pm *pm);
/* HM5c2c2: starter bars: four bars at the corners of a column's cage (0.2 m square, centred, standing on y 0), 1 m tall
 * (stretched), kinked and splayed over their top tenth as a column's always are; rust (the copper's browns) */
void m_r_rebar(Pm *pm);
/* HM5c2c2: a builder's ladder, its stiles' feet on y 0 at x -0.22 and 0.22 (stretched in y to its length), its back on z 0 */
void m_r_ladder(Pm *pm);
/* HM7b1b: boundaries round the back (pmodel_fence.c). Bays x 0..1 and y 0..1 stretched (between two posts' middles, their
 * heights), centred on z 0, the good face +z (out from the yard that owns it), their rails at the back (-z); posts standing on
 * y 0 centred, y 0..1 stretched; a gravel board as a bay; the ledged door as a bay (its face +z, its hinges at x 0); a gate's
 * brace on a bay's back; the spikes a run x 0..1 (built n pitches long) on a wall's top at y 0, their bed 0.2 m across z (scaled
 * to the wall). */
void m_r_fence_lap(Pm *pm);  void m_r_fence_close(Pm *pm);  void m_r_fence_close_gap(Pm *pm);
void m_r_fence_board(Pm *pm);  void m_r_fence_board_gap(Pm *pm);  void m_r_fence_sheet(Pm *pm);  void m_r_fence_chain(Pm *pm);
void m_r_post_conc(Pm *pm);  void m_r_post_timber(Pm *pm);  void m_r_post_pipe(Pm *pm);  void m_r_gravel_board(Pm *pm);
void m_r_door_ledged(Pm *pm);  void m_r_gate_brace(Pm *pm);
void m_r_gate_plank(Pm *pm);  void m_r_gate_lane(Pm *pm);   /* HM7b1c: gate leaves (pmodel_fence.c) */
void m_r_spikes(Pm *pm);  void m_r_spikes_8(Pm *pm);  void m_r_spikes_4(Pm *pm);  void m_r_spikes_2(Pm *pm);  void m_r_spikes_1(Pm *pm);
#define HR_SPIKE_PITCH (2.0f / 13.0f)   /* the spikes' pitch along a row (m): 13 plates a row the 2 m run, 8, 4, 2, 1 the short ones */
#define HR_SPIKE_BED 0.20f  /* their bed's width across */
/* HM7b2: sheds, stores and yard things (pmodel_yard.c). Stretched parts x 0..1 along (and y 0..1 up or z 0..1 across, as each
 * says), out +z; standing things on y 0 about their foot's middle, in metres. A timber shed is set down from its parts: walls of
 * shiplap (HY_CLAD thick), its gables, two felted slopes (x along the ridge, z down to the eaves, the top at y 0), corner posts
 * and barge boards (the beam), a ledged door (its T-hinges at x 0, a hasp and padlock), a window; a gambrel shed from painted
 * siding, its ends over the eaves, four slopes of the house's covering, double doors and a ramp; Japan's steel shed (monooki)
 * whole (x across its front, z deep, both stretched). The rest whole: a lean-to's sheet (HY_SHEET_W across, z 0..1 down the
 * slope, stretched), a T-post, a clothes post, a wall hook, lines (x 0..1 stretched between their fixings, at y 0 there, one
 * line or four across HY_TBAR), rotary dryers open and folded, gas bottles tall and squat, a strap holding them to a wall, a
 * bottle's copper pigtail to the wall, drums
 * plastic and steel, a jerrycan, a water butt. */
void m_r_yard_beam(Pm *pm);  void m_r_yard_steel(Pm *pm);
void m_r_shed_wall(Pm *pm);  void m_r_shed_gable(Pm *pm);  void m_r_shed_felt(Pm *pm);  void m_r_shed_door(Pm *pm);  void m_r_shed_window(Pm *pm);
void m_r_siding(Pm *pm);  void m_r_gambrel_end(Pm *pm);  void m_r_roof_slope(Pm *pm);  void m_r_double_door(Pm *pm);  void m_r_ramp(Pm *pm);
void m_r_monooki(Pm *pm);  void m_r_leanto_tin(Pm *pm);  void m_r_leanto_poly(Pm *pm);
void m_r_tpost(Pm *pm);  void m_r_line_post(Pm *pm);  void m_r_line_hook(Pm *pm);  void m_r_line(Pm *pm);  void m_r_line4(Pm *pm);
void m_r_dryer_open(Pm *pm);  void m_r_dryer_folded(Pm *pm);
void m_r_gas_tall(Pm *pm);  void m_r_gas_squat(Pm *pm);  void m_r_gas_strap(Pm *pm);  void m_r_gas_pipe(Pm *pm);
/* HM7b3: a lock-up's lock (metres, its face out +z from the door's face, x across from its middle, y up from the ground): a
 * hasp plate on the door's bottom rail, a staple set in the ground before it, the padlock through both */
void m_r_lockup_lock(Pm *pm);
void m_r_drum_poly(Pm *pm);  void m_r_drum_steel(Pm *pm);  void m_r_jerry(Pm *pm);  void m_r_butt(Pm *pm);
#define HY_CLAD        0.022f  /* a shed's cladding */
#define HY_WIN_W       0.45f   /* a shed's window */
#define HY_WIN_H       0.55f
#define HY_KNEE_X      0.18f   /* a gambrel end's knees: in from its sides, up its height (of 1) */
#define HY_KNEE_Y      0.55f
#define HY_MONO_H      1.95f   /* a monooki's roof at its front */
#define HY_SHEET_W     0.90f   /* a lean-to sheet's cover width */
#define HY_TBAR        0.60f   /* a T-post's crossbar, and its lines' spread */
#define HY_TPOST_H     2.10f
#define HY_POST_H      2.00f   /* a clothes post */
#define HY_LINE_SAG    0.12f   /* a line's sag at its middle */
#define HY_DRYER_R     1.40f   /* a rotary dryer's arms' reach (scaled to its site) */
#define HY_GAS_TALL_D  0.375f
#define HY_GAS_TALL_H  1.27f
#define HY_GAS_SQUAT_D 0.32f
#define HY_GAS_SQUAT_H 0.62f
#define HY_DRUM_D      0.58f
#define HY_DRUM_H      0.93f
#define HY_JERRY_W     0.33f
#define HY_JERRY_D     0.17f
#define HY_JERRY_H     0.42f
#define HY_BUTT_D      0.60f
#define HY_BUTT_H      0.95f
/* PMAT_HYARD's colours (the instance's part, low 4 bits): painted steel (piece 0: gas bottles, steel drums, a monooki) and
 * plastic (piece 2: drums, jerrycans, butts) */
enum { HYARD_RED = 0, HYARD_GREEN, HYARD_PALE, HYARD_INDIA, HYARD_ORANGE, HYARD_BLUE, HYARD_GREY, HYARD_WHITE,
       HYARD_CREAM, HYARD_MOSS, HYARD_SLATE, HYARD_DKGREEN, HYARD_BROWN, HYARD_DRUMBLUE, HYARD_DRUMRED, HYARD_BLACK };
enum { HYP_BLUE = 0, HYP_YELLOW, HYP_GREEN, HYP_BLACK, HYP_WHITE, HYP_RED, HYP_GREY, HYP_SKY };

/* Module frames:
 *   solar panel   HR_PANEL_W (x) by HR_PANEL_L (z), centred; its feet on y 0, its glass HR_PANEL_H up, facing +y
 *   solar row     HR_ROW_N panels side by side along x (x -1.5..1.5), as one
 *   frame post    a square steel post, y 0..1 (stretched), its base plate on y 0, centred
 *   frame beam    a steel beam x 0..1 (stretched), its top on y 0, centred on z 0, HR_BEAM_H deep
 *   downlight     a puck, its back on y 0 (a ceiling), its lens facing -y
 *   led strip     an aluminium channel x 0..1 (stretched), its back on y 0, its diffuser facing -y
 *   tank poly     a black ribbed 1000 litre tank, standing on y 0 centred (scaled for 500 and 2000 litres)
 *   tank steel    an upright steel tank on four legs, standing on y 0 centred
 *   stand bay     one braced bay of a tank stand, y 0..HR_STAND_BAY, legs on the corners of HR_STAND_W square
 *   stand top     the stand's platform, its underside on y 0, its deck HR_STAND_TOP up (what stands on it)
 *   pipe          y 0..1 (stretched), its axis the origin's
 *   elbow         a quarter bend: in along +y to the origin, out along +z from (0, HR_BEND, HR_BEND)
 *   valve         on a pipe along y, the body round the origin, its handwheel out along +z
 *   pipe clip     the riser's axis at the origin, a saddle back to the wall (z -HR_PIPE_Z); scaled for the pipe
 *   elbow sr      HM10b1: a short-radius bend: in along +y to the origin, out along +z from (0, HR_BEND_SR, HR_BEND_SR)
 *   flange        HM10b1: a joint's plates round a pipe along y, centred on the origin (HR_FLANGE_R)
 *   cabinet, jbox HM10b1: on a wall, the box's foot's middle at the origin, out +z (HR_CAB_*, HR_JBOX_*)
 *   breeze        x 0..HR_BREEZE, y 0..HR_BREEZE, centred on z 0 (HR_BREEZE_T thick)
 *   rail          a roof railing x 0..1 (stretched), on y 0, centred on z 0: a post at x 0, rails, balusters
 *   meter         on a wall, its foot's middle at the origin; a conduit stub up from its top
 *   lantern       on a wall, the bracket's middle at the origin; the lantern HR_LANTERN_Z out
 *   bulkhead      on a wall, its middle at the origin
 *   gate bars     a leaf HR_GATE_W x HR_GATE_H, its foot's middle at the origin, z 0..0.04 (stretched to its door)
 *   gate sheet    HR_GATE_W x HR_SHEET_H, likewise (for HM7's boundaries)
 *   razor         a coil x 0..1 (stretched), sitting on y 0 centred on z 0
 *   pot, palm     standing on y 0 centred
 *   trough        x 0..1 (stretched), standing on y 0, z -0.17..0.17
 *   vine          a climbing plant's card (HMv), x -0.5..0.5, y 0..1 (both stretched), at z HR_VINE_DEPTH, facing +z
 *   trail         plants hanging from an edge: x 0..1, from y 0 down to -1 (stretched), out z 0..0.25
 *   aerial        a mast standing on y 0 (its bracket's foot), HR_AERIAL_H tall
 *   aircon        a condenser x -HR_AC_W/2..HR_AC_W/2, y 0..HR_AC_H, z 0..HR_AC_D (its back on the wall's plane)
 *   ac bracket    the pair under a condenser: their arms' tops on y 0, on a wall at z 0
 *   ac pad        a ground pad x -0.5..0.5, y 0..HR_AC_PAD_H, z 0..HR_AC_PAD_D
 *   duct, lineset y 0..1 (stretched), on a wall at z 0
 *   dish          its clamp at the origin (a mast's top), its boresight +z; scaled by its size / HR_DISH_D
 *   dish arm      its wall plate's middle at the origin; the dish's clamp at (0, HR_DISH_ARM_Y, HR_DISH_ARM_Z)
 *   dish foot     standing on y 0 centred; the dish's clamp at (0, HR_DISH_FOOT_H, 0)
 *   number        a plate x -0.5..0.5, y 0..1, z 0..1 (stretched to its size), its face at z 1
 *   wheelie       standing on y 0 centred, its front +z, its handle, hinge and wheels at -z; HR_BIN_* (scaled for the others)
 *   dustbin       standing on y 0 centred, round, its lid on (HR_DUSTBIN_*; scaled for a drum)
 *   sack          standing on y 0 centred, tied at its top
 *   basket        Brazil's lixeira: a post standing on y 0, the basket's rim at HR_BASKET_H, its long side along x
 *   poles         standing on y 0 centred, HR_POLE_H tall (stretched in y to their own), round or square (its wide sides
 *                 face +-z: the line runs along x); the sleeve round a round pole's foot, HR_SLEEVE_H tall
 *   arm           a crossarm along x centred on the pole's axis (the origin), its wires on its insulators' tops at
 *                 (HR_ARM_X[k], HR_ARM_WIRE_Y, 0); its braces down the pole's +z face
 *   transformer   a can on its hangers, their backs on a pole's face at z 0, its foot at y 0
 *   rack          a strap on a pole's face at z 0, three spools up it from y 0 every HR_RACK_PITCH, their waists HR_RACK_Z out
 *   hook          a drop's knob on a wall at z 0, its spool's waist at (0, 0, HR_HOOK_Z)
 *   tarp          a plastic sheet on a slope: x -0.5..0.5 across it, z 0..1 down it from its top edge, y off the covering
 *                 (stretched to its size in x and z), pressed down at HR_TARP_WT and billowing between, its hem on y 0
 *   tyre          a car tyre lying flat, centred, on y 0 (HR_TYRE_*)
 *   sandbag       lying flat, centred, on y 0, long along x (HR_SANDBAG_*)
 *   block         a concrete block lying on its side, centred, on y 0, long along x (HR_BLOCK_*) */

/* HM8b2: the blocks' regional kits (pmodel_block.c; ~/.claude/plans/residential-buildings.md "HM8b2", the picks A4, A5, A6,
 * A14, A22, A23, C8, D8, E2, E3, G2, G3 in docs/reference/residential/blocks_*.jpg). Stretched pieces x 0..1 along and y 0..1
 * up; their sizes in metres where they stand whole. Material PMAT_HOWN (the owners' things), its piece the vertex's and the
 * owner's kind and colour the instance's part (HOWN_*):
 *   enc lights    an enclosed balcony's framed lights (A4): x 0..1 (its width), y 0..1 (its height), centred on z 0, a frame
 *                 HB_FRAME deep round two lights and their top lights over a transom; the frame's kind the part's low 2 bits
 *                 (HOWN_FRAME_*), a painted timber frame's colour the next 3
 *   enc sheet     its sheet or board panel: x 0..1, y 0..1, z 0..HB_SHEET (its face +z), a capping along its top; the kind
 *                 the part's low 2 bits (HOWN_SHEET_*: the ribs, laps and boards drawn by the shader in the world's metres),
 *                 its colour the next 4 (HOWN_COL_*)
 *   bars          a bar panel (cages, grilles; PMAT_HYARD's painted steel, the part its paint): x 0..1, y 0..1, z 0..HB_BAR, a flat
 *                 frame round it, uprights every HB_BAR_PITCH of a metre's panel, a rail across its middle
 *   ac block      a condenser for blocks (the street's aircon.glb is the houses': 722 triangles): as the stand-in's frame
 *                 (HR_AC_W, HR_AC_H, HR_AC_D; its back on z 0, its foot on y 0, centred on x), a bevelled casing, the fan's guard
 *                 in its recess, the valves on its +x side
 *   window ac     a window unit sitting on a sill at y 0 (HB_WAC_*): its body from z -HB_WAC_IN behind the glass's line (its
 *                 face, z 0) out to HB_WAC_OUT, centred on x; louvres on its sides, a grille on its front, a bracket under it
 *   tank fibre    E3's fibre-cement tank standing on two timber bearers on y 0, centred (HB_FIBRE_*)
 *   wt tank       E2's water tower's tank standing on its floor at y 0, centred: staves, hoops, a cone roof with its hatch
 *   wt frame      its steel frame: legs at the corners of HB_WT_FRAME square, centred, y 0..HB_WT_LEGS, braced, its
 *                 beams at the top carrying the tank
 *   gas main      A5's yellow pipe along x 0..1 (stretched), its axis the origin's (HB_GAS_R)
 *   gas bend      a quarter bend in its plane: in along +x to (-HB_GAS_BEND, 0), round to (0, HB_GAS_BEND) heading +y (its
 *                 corner, where the two straight axes meet, at the origin)
 *   cables        a bundle of black cables x 0..1 (stretched) between their fixings at y 0, each sagging about HB_CABLE_SAG
 *                 (scaled in y for its own), a few centimetres apart in z
 *   poles         poles out of a window (A14; bare: the user, 2026-12-14): two brackets on the wall at z 0 under a sill at y 0,
 *                 three poles in them HB_POLE_L out, rising a little */
#define HB_FRAME       0.07f   /* an enclosure's frame: its depth */
#define HB_SHEET       0.025f
#define HB_BAR         0.03f
#define HB_BAR_PITCH   0.11f   /* a bar panel's uprights (a metre's panel: nine) */
#define HB_FAN_X      -0.09f   /* a blocks' condenser's fan: its middle on its front (the module's metres) and its radius */
#define HB_FAN_Y       0.2665f
#define HB_FAN_R       0.205f
#define HB_WAC_W       0.56f
#define HB_WAC_H       0.38f
#define HB_WAC_IN      0.18f
#define HB_WAC_OUT     0.34f
#define HB_FIBRE_W     1.30f   /* along x */
#define HB_FIBRE_D     0.90f
#define HB_FIBRE_H     1.05f   /* with its bearers */
#define HB_WT_R        1.80f   /* a water tower's tank at its foot (its top a twentieth narrower) */
#define HB_WT_H        3.60f   /* its staves; its roof a cone of HB_WT_ROOF over them */
#define HB_WT_ROOF     1.10f
#define HB_WT_FRAME    3.20f   /* its steel frame's legs, square */
#define HB_WT_LEGS     3.40f   /* and their height to the tank's floor */
#define HB_GAS_R       0.045f
#define HB_GAS_Z       0.14f   /* the gas main's axis off its wall (its brackets) */
#define HB_GAS_BEND    0.20f
#define HB_CABLE_SAG   0.10f
#define HB_POLE_L      1.80f
/* PMAT_HOWN's parts (the instance's): a light's frame (low 2 bits; a painted one's colour bits 2-4), a panel's kind (low 2
 * bits) and its colour (bits 2-5) */
enum { HOWN_FRAME_UPVC = 0, HOWN_FRAME_BROWN, HOWN_FRAME_ALU, HOWN_FRAME_TIMBER };
enum { HOWN_SHEET_PROFILED = 0, HOWN_SHEET_LAP, HOWN_SHEET_BOARDS, HOWN_SHEET_FLAT };
enum { HOWN_COL_WHITE = 0, HOWN_COL_CREAM, HOWN_COL_PALEBLUE, HOWN_COL_PALEGREEN, HOWN_COL_BEIGE, HOWN_COL_PALEYELLOW,
       HOWN_COL_MINT, HOWN_COL_SALMON, HOWN_COL_BROWN, HOWN_COL_DKGREEN, HOWN_COL_BLUE, HOWN_COL_GREY, HOWN_COL_GALV,
       HOWN_COL_RUST, HOWN_COL_RED, HOWN_COL_TIMBER };
/* (a frame's byte: bits 5-7 its owner's, for whether the room behind its glass is lit: house.glsl) */
static inline uint8_t hown_frame(int kind, int paint) { return (uint8_t)((kind & 3) | (paint & 7) << 2); }
static inline uint8_t hown_sheet(int kind, int col) { return (uint8_t)((kind & 3) | (col & 15) << 2); }
void m_r_enc_lights(Pm *pm);  void m_r_enc_sheet(Pm *pm);  void m_r_bars(Pm *pm);  void m_r_ac_block(Pm *pm);
void m_r_window_ac(Pm *pm);  void m_r_tank_fibre(Pm *pm);  void m_r_wt_tank(Pm *pm);  void m_r_wt_frame(Pm *pm);
void m_r_gas_main(Pm *pm);  void m_r_gas_bend(Pm *pm);  void m_r_cables(Pm *pm);  void m_r_poles(Pm *pm);
/* HM8b3: the blocks' bin stores (pmodel_block.c): an 1100 l bin (flat lid; Central Europe's domed), Southern Europe's street
 * container, a front-load dumpster or skip (PMAT_HBIN: standing on y 0 centred, fronts +z; HB_EURO_*, HB_CONT_*, HB_DUMP_*), a
 * louvred steel leaf (x 0..1, y 0..1 stretched, its face +z, HB_LOUVRE_T thick; PMAT_HYARD painted) */
#define HB_EURO_W      1.37f
#define HB_EURO_D      1.07f
#define HB_EURO_H      1.40f   /* its lid's top */
#define HB_CONT_W      1.85f
#define HB_CONT_D      1.15f
#define HB_CONT_H      1.65f
#define HB_DUMP_W      1.95f
#define HB_DUMP_D      1.25f
#define HB_DUMP_H      1.20f
#define HB_LOUVRE_T    0.05f
void m_r_eurobin(Pm *pm);  void m_r_eurobin_dome(Pm *pm);  void m_r_container(Pm *pm);  void m_r_dumpster(Pm *pm);  void m_r_louvre_door(Pm *pm);

/* ------------------------------------------------------------- assemblies --- */
/* Each places modules (pm_place: instances, or built in) with the builder's current transform as its frame. */

/* A solar canopy: a deck of panel rows w (x) by d (z) on a steel frame, its posts standing on y 0 at the corners
 * (and every ~3.5 m along), h tall at the front (z -d/2) and rising `rise` to the back; beams round it and across,
 * downlights under the beams if lights. feet (NULL: all 0) gives each post's foot (post i along x, front then back:
 * feet[2 i], feet[2 i + 1]) where it stands on a slope: 1 + ceil(w / 3.6) posts a side over 3.6 m, else 2. */
void hr_solar_canopy(Pm *pm, float w, float d, float h, float rise, int lights, const float *feet);
/* HM10b4a: a solar awning over a roof deck: posts at the corners of w (x) by d (z) about the origin standing on y 0, the
 * panels level on beams along x out ov past the posts all round, the beams' tops at h, a fascia round the edge, downlights
 * under the beams if lights */
void hr_solar_awning(Pm *pm, float w, float d, float h, float ov, int lights);
/* Solar panels laid on a plane (a roof's slope: the frame's y its normal, z up the slope): cols across (x) by rows
 * up it, from the origin (the array's lower middle). */
void hr_solar_flush(Pm *pm, int cols, int rows);
/* A tank on a stand `stand` metres tall (0: on the roof on its own), the stand's foot at the origin. kind 0 a black
 * plastic tank scaled by size (1: 1000 litres), 1 a steel one. Returns its top. */
float hr_tank(Pm *pm, int kind, float size, float stand);

/* A pipe along an axis-aligned polyline (each corner a right angle; elbows at them, straight lengths between);
 * steel if fe, else copper. */
void hr_pipe_path(Pm *pm, int fe, const float (*p)[3], int n);
/* HM10b1: a big steel pipe of radius r along an axis-aligned polyline: the steel pipe scaled to it, short-radius bends
 * (HR_BEND_SR * r / HR_PIPE_FE) at the corners; and a piece scaled to it (a flange, a clip, a valve) at o, its y along d. */
void hr_pipe_big(Pm *pm, float r, const float (*p)[3], int n);
void hr_pipe_piece(Pm *pm, int module, float r, const float o[3], const float d[3]);
/* Clips along a pipe's straight run from a to b (on a wall facing +z: the clips' backs to it), every ~1.2 m. */
void hr_pipe_clips(Pm *pm, int fe, const float a[3], const float b[3]);

/* Breeze-block panels over w x h from the origin (its lower left, centred on the frame's z 0), whole panels
 * stretched to fit; kind 0 diamonds, 1 rings, 2 the star lattice (HM5c2b: a mashrabiya's). */
void hr_breeze(Pm *pm, int kind, float w, float h);
/* HM10: a solid tower's screen of the heavier block (HR_BREEZE_TW panels), w by h from the origin, face on z 0 */
void hr_breeze_tower(Pm *pm, float w, float h);
/* HM10b3a: ...of the ring block (colonial 2's grid), w by h from the origin, whole panels stretched to fit */
void hr_breeze_twring(Pm *pm, float w, float h);
/* HM10b4b: the X block (the craftsman's designs 3 and 5) over w by h, as hr_breeze_tower */
void hr_breeze_x(Pm *pm, float w, float h);
/* A roof railing along x from 0 to len, its end post at len (hr_rail_open: none, where another run's first post stands). */
void hr_rail(Pm *pm, float len);
void hr_rail_open(Pm *pm, float len);
/* Razor wire along x from 0 to len, in coils of about a metre. */
void hr_razor(Pm *pm, float len);
/* A climbing plant up a wall (HMv): one card w wide and h tall from the origin (its foot's middle), of `species`
 * (HR_VINE_*); the shader grows it as overlapping columns of the atlas, the outer ones stopping short. */
void hr_vine(Pm *pm, float w, float h, int species);
/* Plants trailing over an edge along x from 0 to len, hanging `drop` metres (varied piece to piece). */
void hr_trail(Pm *pm, float len, float drop, int species);   /* species HR_VINE_* (home_trail_species) */
/* An LED strip along x from 0 to len (one stretched piece). */
void hr_led(Pm *pm, float len);
