#include "home_internal.h"
#include "home_shell.h"   /* (HM5d2: home_finish's window width for a tenement's bays) */
#include <math.h>
#include <string.h>

/* ===========================================================================
 * Houses: section 13's grammar for the three house archetypes (residential roadmap HM2)
 *
 *   House    -> Main + Porch + Bay? + GarageWing? + RearExtension? + Chimney*
 *   Semi     -> Pair(two mirrored halves) + SharedRoof + Porch x 2
 *   Terrace  -> Row(n units) + Outrigger* + Bay* + Porch x n + Chimney x party walls
 *
 * A house is chosen as a plan (the main and its optional parts), then given
 * its roof, then its features (doors, porches, bays, chimneys), then its
 * garden (boundaries, gates, paths, drives, sheds, cars, trees). The style
 * (the region's palette, docs/residential-target.md) sets the choices'
 * weights; the rules (building_residential_rules.c) are the same everywhere.
 * ========================================================================= */

/* The styles' grammar weights. Values are shares or chances unless a unit is named. */
static const HStyleDef STYLES[HS_COUNT] = {
    /* North America: craftsman bungalows with deep verandas, Spanish revival in stucco and clay,
     * mid-century low houses (the departure: 18-25 degree hips), builder's colonials with garages; the north-east's
     * rowhouses on stoops and triple-deckers with stacked porches */
    /* (HM5n2a: the craftsman to its sheet's panel 1: a storey and a half on most (a knee wall, rooms in the roof lit by the front
     * gable's ribbon), front-gabled at 30-34 degrees over a full-width veranda on rubble piers, a raised rubble basement; its
     * porch roofs as low as 15 degrees, a departure from section 13.5's 25; no bays) */
    [HS_CRAFTSMAN] = { .name = "craftsman", .region = PLAN_REGION_NA, .arch = { 0.30f, 0.30f, 0.00f }, .storeys = { 0.7f, 0.3f, 0.0f },
        .roof = { 1.0f, 0, 0, 0 }, .pitch0 = 30, .pitch1 = 34, .minPitch = 15, .eave0 = 0.6f, .eave1 = 0.9f, .depth0 = 9.5f, .depth1 = 12.0f,
        .garage = 0.15f, .extension = 0.3f,
        .porch = { 0.15f, 0, 0, 0, 0, 0.85f }, .chimney = 1.0f, .bound = { 0.15f, 0.85f, 0, 0 }, .plinth0 = 0.8f, .plinth1 = 1.2f,
        .frontGable = 1, .knee0 = 0.6f, .knee1 = 0.9f, .chimMass = 0.6f },
    /* (HM5n2b2: the Spanish to its sheet's panels 1, 2, 5: one or two storeys of stucco under barrel tile at 20-26 degrees, tall
     * rooms for its arches, a one-storey main's walls carried over its ceiling (room for an arcade's lean-to); front-gabled where
     * gabled (the bell gable's); an arcade or an arched door in a deep reveal, every door arched; its arcade's lean-to as low
     * as 14 degrees (barrel tile laid at 3 in 12: a departure from section 13.5's 25); no bays) */
    [HS_SPANISH] = { .name = "spanish", .region = PLAN_REGION_NA, .arch = { 0.25f, 0.25f, 0.0f }, .storeys = { 0.55f, 0.45f, 0.0f },
        .roof = { 0.5f, 0.25f, 0, 0.25f }, .pitch0 = 20, .pitch1 = 26, .minPitch = 14, .eave0 = 0.3f, .eave1 = 0.5f, .depth0 = 9.0f, .depth1 = 12.0f,
        .garage = 0.35f, .extension = 0.2f,
        .porch = { 0, 0, 0, 0.7f, 0, 0.3f }, .chimney = 0.6f, .bound = { 0.2f, 0.8f, 0, 0 }, .plinth0 = 0.35f, .plinth1 = 0.6f,
        .arched = 1.0f, .storeyH0 = 3.0f, .storeyH1 = 3.3f, .frontGable = 1, .knee0 = 0.3f, .knee1 = 0.6f },
    /* (HM5n2a: the mid-century to its sheet's panels 1, 3, 4: a low front gable at 12-18 degrees over a window wall, its
     * triangle glazed (the user's departure from section 13.5's 25, 2026-11-30); flat under deep eaves on exposed beams,
     * no parapet; a low hip on a few. Carports on half the garages, a chimney mass at the front, the door in a recess) */
    [HS_MIDCENTURY] = { .name = "midcentury", .region = PLAN_REGION_NA, .arch = { 0.25f, 0.25f, 0.0f }, .storeys = { 1.0f, 0.0f, 0.0f },
        .roof = { 0.45f, 0.1f, 0, 0.45f }, .pitch0 = 18, .pitch1 = 25, .minPitch = 12, .eave0 = 0.6f, .eave1 = 0.9f, .depth0 = 9.0f, .depth1 = 12.0f,
        .garage = 0.7f, .extension = 0.25f,
        .porch = { 0, 0, 0, 0.7f, 0.3f, 0 }, .chimney = 0.0f, .bound = { 0.5f, 0.5f, 0, 0 }, .plinth0 = 0.15f, .plinth1 = 0.45f,
        .frontGable = 1, .carport = 0.5f, .chimMass = 0.6f },
    /* (HM5n2b1: the builder's colonial to its sheet's panel 1: two storeys of tall rooms, side-gabled or hipped, a symmetric
     * front about its door, a portico under a pediment on most (its pitch 20-23: real porticos are low, a departure from
     * section 13.5's 25; the main's 30 on), else a flat hood; no bays; the garage wing on most) */
    [HS_BUILDERCOLONIAL] = { .name = "buildercolonial", .region = PLAN_REGION_NA, .arch = { 0.20f, 0.20f, 0.10f }, .storeys = { 0.1f, 0.9f, 0.0f },
        .roof = { 0.75f, 0.25f, 0, 0 }, .pitch0 = 30, .pitch1 = 36, .minPitch = 20, .eave0 = 0.3f, .eave1 = 0.45f, .depth0 = 8.0f, .depth1 = 11.0f,
        .garage = 0.8f, .extension = 0.25f,
        .porch = { 0.7f, 0, 0, 0, 0.3f, 0 }, .chimney = 0.3f, .bound = { 0.55f, 0.45f, 0, 0 }, .plinth0 = 0.3f, .plinth1 = 0.6f,
        .storeyH0 = 2.95f, .storeyH1 = 3.1f, .doorH = 2.05f },
    /* (HM5n2c: the brownstone to its sheet's panel 1: four storeys on most, tall rooms (drawn in choose_row_na)) */
    [HS_ROWHOUSE] = { .name = "rowhouse", .region = PLAN_REGION_NA, .arch = { 0.0f, 0.0f, 1.0f }, .storeys = { 0.0f, 0.0f, 0.25f, 0.75f },
        .roof = { 0, 0, 0, 1.0f }, .pitch0 = 30, .pitch1 = 40, .minPitch = 25, .eave0 = 0.3f, .eave1 = 0.5f, .depth0 = 9.0f, .depth1 = 11.5f,
        .bay = 0.6f, .canted = 0.7f, .bayFull = 1, .outrigger = 0.4f, .extension = 0.3f,
        .porch = { 0, 0, 0, 0.3f, 0.7f, 0 }, .chimney = 1.0f, .bound = { 0, 0, 0, 0, 1.0f }, .plinth0 = 1.1f, .plinth1 = 1.5f, .handed = 1 },
    /* (HM5n2c: the triple-decker to its sheet's panels 1 and 5: three storeys over a raised basement, front-gabled (a knee wall
     * under the pediment's level cornice) or flat; the porch stack and the full-height bay beside it (front_features))
     * (HM10b2b: always gabled as built, its sheet's panel 1 (the user, 2026-12-21): the flat roof under the bracketed cornice is
     * panel 5's retrofit design's alone, home_design.c; was four in ten) */
    [HS_TRIPLEDECKER] = { .name = "tripledecker", .region = PLAN_REGION_NA, .arch = { 0.15f, 0.0f, 0.0f }, .storeys = { 0.0f, 0.0f, 1.0f },
        .roof = { 1.0f, 0, 0, 0 }, .pitch0 = 32, .pitch1 = 40, .minPitch = 25, .eave0 = 0.3f, .eave1 = 0.45f, .depth0 = 11.5f, .depth1 = 14.0f,
        .bay = 1.0f, .bay2 = 1.0f, .canted = 0.7f, .bayFull = 1, .extension = 0.1f,
        .porch = { 0.6f, 0, 0.3f, 0, 0.1f, 0 }, .chimney = 0.3f, .bound = { 1.0f, 0, 0, 0 }, .plinth0 = 0.9f, .plinth1 = 1.3f,
        .frontGable = 1 },
    /* Britain and NW Europe: Victorian bays, outriggers and tall stacks; Georgian flat fronts behind
     * a parapet; inter-war hipped semis with two-storey bays; post-war and modern plainer */
    [HS_VICTORIAN] = { .name = "victorian", .region = PLAN_REGION_UK, .arch = { 0.20f, 0.20f, 0.50f }, .storeys = { 0.0f, 0.75f, 0.25f },
        .roof = { 0.7f, 0.3f, 0, 0 }, .pitch0 = 35, .pitch1 = 45, .minPitch = 25, .eave0 = 0.2f, .eave1 = 0.4f, .depth0 = 8.0f, .depth1 = 10.0f,
        .bay = 0.8f, .bay2 = 0.4f, .canted = 0.7f, .outrigger = 0.8f, .extension = 0.3f,
        .porch = { 0.1f, 0, 0.1f, 0.6f, 0.2f, 0 }, .chimney = 2.0f, .bound = { 0, 0.6f, 0, 0, 0.4f }, .plinth0 = 0.3f, .plinth1 = 0.6f, .handed = 1 },
    [HS_GEORGIAN] = { .name = "georgian", .region = PLAN_REGION_UK, .arch = { 0.10f, 0.05f, 0.15f }, .storeys = { 0.0f, 0.1f, 0.5f, 0.4f },
        .roof = { 1.0f, 0, 0, 0 }, .pitch0 = 30, .pitch1 = 40, .minPitch = 25, .eave0 = 0.0f, .eave1 = 0.0f, .depth0 = 8.0f, .depth1 = 10.0f,
        .outrigger = 0.4f, .extension = 0.2f,
        .porch = { 0, 0, 0, 0, 1.0f, 0 }, .chimney = 2.0f, .bound = { 0, 0, 0, 0, 1.0f }, .plinth0 = 0.4f, .plinth1 = 0.9f, .parapet = 1, .handed = 1 },
    [HS_INTERWAR] = { .name = "interwar", .region = PLAN_REGION_UK, .arch = { 0.30f, 0.45f, 0.05f }, .storeys = { 0.0f, 1.0f, 0.0f },
        .roof = { 0.4f, 0.6f, 0, 0 }, .pitch0 = 35, .pitch1 = 45, .minPitch = 25, .eave0 = 0.3f, .eave1 = 0.5f, .depth0 = 7.5f, .depth1 = 9.5f,
        .bay = 0.9f, .bay2 = 0.8f, .canted = 0.5f, .bayGable = 0.85f, .garage = 0.3f, .extension = 0.3f,
        .porch = { 0.2f, 0.1f, 0.3f, 0.3f, 0.1f, 0 }, .chimney = 1.0f, .bound = { 0, 1.0f, 0, 0 }, .plinth0 = 0.2f, .plinth1 = 0.4f },
    [HS_POSTWAR] = { .name = "postwar", .region = PLAN_REGION_UK, .arch = { 0.20f, 0.25f, 0.20f }, .storeys = { 0.1f, 0.9f, 0.0f },
        .roof = { 0.7f, 0.3f, 0, 0 }, .pitch0 = 30, .pitch1 = 40, .minPitch = 25, .eave0 = 0.2f, .eave1 = 0.3f, .depth0 = 7.0f, .depth1 = 9.0f,
        .garage = 0.3f, .extension = 0.3f,
        .porch = { 0, 0.2f, 0.1f, 0, 0.7f, 0 }, .chimney = 0.6f, .bound = { 0, 1.0f, 0, 0 }, .plinth0 = 0.15f, .plinth1 = 0.3f },
    [HS_MODERN] = { .name = "modern", .region = PLAN_REGION_UK, .arch = { 0.20f, 0.10f, 0.15f }, .storeys = { 0.0f, 0.85f, 0.15f },
        .roof = { 0.6f, 0.1f, 0, 0.3f }, .pitch0 = 25, .pitch1 = 30, .minPitch = 25, .eave0 = 0.2f, .eave1 = 0.4f, .depth0 = 8.0f, .depth1 = 10.0f,
        .garage = 0.5f, .extension = 0.2f,
        .porch = { 0, 0.2f, 0, 0.3f, 0.5f, 0 }, .chimney = 0.0f, .bound = { 0.4f, 0.3f, 0.1f, 0.2f }, .plinth0 = 0.15f, .plinth1 = 0.3f },
    /* Southern Europe */
    [HS_SEU_VILLA] = { .name = "villa", .region = PLAN_REGION_SEU, .arch = { 1.0f, 0.5f, 0.0f }, .storeys = { 0.05f, 0.6f, 0.35f },
        .roof = { 0.25f, 0.75f, 0, 0 }, .pitch0 = 25, .pitch1 = 30, .minPitch = 25, .eave0 = 0.3f, .eave1 = 0.6f, .depth0 = 9.0f, .depth1 = 12.0f,
        .garage = 0.3f, .extension = 0.2f,
        .porch = { 0.15f, 0.1f, 0, 0.55f, 0.2f, 0 }, .chimney = 0.5f, .bound = { 0, 1.0f, 0, 0 }, .plinth0 = 0.2f, .plinth1 = 0.5f,
        .wallH0 = 1.2f, .wallH1 = 1.8f, .arched = 0.85f, .storeyH0 = 3.0f, .storeyH1 = 3.3f },
        /* (HM5b2c: the arched door of its sheet's panel 1 on about half; its tall rooms, a pergola's room over the heads) */
    [HS_TOWNHOUSE] = { .name = "townhouse", .region = PLAN_REGION_SEU, .arch = { 0.0f, 0.3f, 1.0f }, .storeys = { 0.0f, 0.0f, 0.6f, 0.4f },
        .roof = { 0.5f, 0, 0, 0.5f }, .pitch0 = 25, .pitch1 = 28, .minPitch = 25, .eave0 = 0.25f, .eave1 = 0.4f, .depth0 = 9.0f, .depth1 = 12.0f,
        .outrigger = 0.3f, .extension = 0.2f,
        .porch = { 0, 0, 0, 1.0f, 0, 0 }, .chimney = 0.3f, .bound = { 1.0f, 0, 0, 0 }, .plinth0 = 0.05f, .plinth1 = 0.15f,
        .street = 1, .arched = 0.4f, .doorW0 = 1.0f, .doorW1 = 1.25f },
    /* East Asia */
    [HS_JAPAN] = { .name = "japan", .region = PLAN_REGION_EAS, .arch = { 1.0f, 0.5f, 0.3f }, .storeys = { 0.1f, 0.9f, 0.0f },
        .roof = { 0.5f, 0.5f, 0, 0 }, .pitch0 = 25, .pitch1 = 32, .minPitch = 25, .eave0 = 0.4f, .eave1 = 0.7f, .depth0 = 7.0f, .depth1 = 10.0f,
        .garage = 0.3f, .extension = 0.1f,
        .porch = { 0, 0.3f, 0, 0.3f, 0.4f, 0 }, .chimney = 0.0f, .bound = { 0, 0.2f, 0, 0.8f }, .plinth0 = 0.3f, .plinth1 = 0.5f },
    [HS_CHINA] = { .name = "china", .region = PLAN_REGION_EAS, .arch = { 0.4f, 0.2f, 1.0f }, .storeys = { 0.25f, 0.05f, 0.55f, 0.15f },
        .roof = { 0.25f, 0, 0, 0.75f }, .pitch0 = 25, .pitch1 = 32, .minPitch = 25, .eave0 = 0.4f, .eave1 = 0.6f, .depth0 = 8.0f, .depth1 = 11.0f,
        .outrigger = 0.1f, .garage = 0.05f, .extension = 0.3f,
        .porch = { 0, 0, 0, 0.6f, 0.4f, 0 }, .chimney = 0.0f, .bound = { 0, 1.0f, 0, 0 }, .plinth0 = 0.15f, .plinth1 = 0.3f,
        .wallH0 = 1.8f, .wallH1 = 2.4f, .doorW0 = 1.1f, .doorW1 = 1.4f },
    [HS_KOREA] = { .name = "korea", .region = PLAN_REGION_EAS, .arch = { 1.0f, 0.5f, 0.5f }, .storeys = { 0.12f, 0.0f, 0.4f, 0.48f },
        .roof = { 0, 0.35f, 0, 0.65f }, .pitch0 = 28, .pitch1 = 38, .minPitch = 25, .eave0 = 0.2f, .eave1 = 0.35f, .depth0 = 10.0f, .depth1 = 12.0f,
        .garage = 0.0f, .extension = 0.1f,
        .porch = { 0, 0, 0, 0.5f, 0.5f, 0 }, .chimney = 0.0f, .bound = { 0, 1.0f, 0, 0 }, .plinth0 = 0.05f, .plinth1 = 0.15f,
        .pilotis = 0.8f },
    /* South-East Asia: shophouses behind their five-foot way (a veranda here), link houses with car porches */
    [HS_SHOPHOUSE] = { .name = "shophouse", .region = PLAN_REGION_SEA, .arch = { 0.0f, 0.0f, 1.0f }, .storeys = { 0.0f, 0.55f, 0.45f },
        .roof = { 1.0f, 0, 0, 0 }, .pitch0 = 25, .pitch1 = 30, .minPitch = 25, .eave0 = 0.3f, .eave1 = 0.5f, .depth0 = 10.0f, .depth1 = 12.0f,
        .outrigger = 0.2f, .extension = 0.4f,
        .porch = { 0, 0, 0, 1.0f, 0, 0 }, .chimney = 0.0f, .bound = { 1.0f, 0, 0, 0 }, .plinth0 = 0.15f, .plinth1 = 0.25f, .parapet = 1,
        .street = 1, .arcade = 1.0f, .shop = 1.0f, .storeyH0 = 3.1f, .storeyH1 = 3.5f, .doorW0 = 1.2f, .doorW1 = 1.45f, .doorH = 2.6f },
    [HS_LINKHOUSE] = { .name = "linkhouse", .region = PLAN_REGION_SEA, .arch = { 1.0f, 0.5f, 0.8f }, .storeys = { 0.1f, 0.9f, 0.0f },
        .roof = { 0.6f, 0.4f, 0, 0 }, .pitch0 = 25, .pitch1 = 30, .minPitch = 25, .eave0 = 0.5f, .eave1 = 0.8f, .depth0 = 9.0f, .depth1 = 12.0f,
        .garage = 0.4f, .extension = 0.4f,
        .porch = { 0, 0, 0, 0, 1.0f, 0 }, .chimney = 0.0f, .bound = { 0, 0, 0, 1.0f }, .plinth0 = 0.1f, .plinth1 = 0.25f },
    /* South Asia */
    [HS_RCC] = { .name = "rcc", .region = PLAN_REGION_SAS, .arch = { 0.5f, 0.2f, 1.0f }, .storeys = { 0.0f, 0.2f, 0.5f, 0.3f },
        .roof = { 0, 0, 0, 1.0f }, .pitch0 = 25, .pitch1 = 25, .minPitch = 25, .depth0 = 9.0f, .depth1 = 12.0f,
        .garage = 0.05f, .extension = 0.3f,
        .porch = { 0, 0, 0, 0.3f, 0.7f, 0 }, .chimney = 0.0f, .bound = { 0, 1.0f, 0, 0 }, .plinth0 = 0.1f, .plinth1 = 0.25f,
        .shop = 0.55f, .uneven = 0.25f },   /* (HM6c1: its sheet's shutters on panels 1, 3, 5, 6; a third lock-ups) */
    [HS_BUNGALOW] = { .name = "bungalow", .region = PLAN_REGION_SAS, .arch = { 1.0f, 0.5f, 0.2f }, .storeys = { 0.8f, 0.2f, 0.0f },
        .roof = { 0, 0.75f, 0, 0.25f }, .pitch0 = 25, .pitch1 = 32, .minPitch = 25, .eave0 = 0.5f, .eave1 = 0.8f, .depth0 = 9.0f, .depth1 = 12.0f,
        .garage = 0.2f, .extension = 0.3f,
        .porch = { 0.2f, 0.1f, 0, 0, 0, 0.7f }, .chimney = 0.0f, .bound = { 0, 1.0f, 0, 0 }, .plinth0 = 0.4f, .plinth1 = 0.8f },
    /* Middle East and North Africa: walled villas, courtyard rows */
    [HS_MENA_VILLA] = { .name = "villa", .region = PLAN_REGION_MENA, .arch = { 1.0f, 0.5f, 0.3f }, .storeys = { 0.0f, 0.6f, 0.4f },
        .roof = { 0, 0, 0, 1.0f }, .pitch0 = 25, .pitch1 = 25, .minPitch = 25, .depth0 = 9.0f, .depth1 = 12.0f,
        .garage = 0.3f, .extension = 0.2f,
        .porch = { 0, 0, 0, 1.0f, 0, 0 }, .chimney = 0.0f, .bound = { 0, 1.0f, 0, 0 }, .plinth0 = 0.2f, .plinth1 = 0.5f,
        .wallH0 = 1.8f, .wallH1 = 2.6f, .arched = 1.0f, .doorW0 = 1.2f, .doorW1 = 1.5f, .storeyH0 = 3.0f, .storeyH1 = 3.3f },
    [HS_COURTYARD] = { .name = "courtyard", .region = PLAN_REGION_MENA, .arch = { 0.3f, 0.0f, 1.0f }, .storeys = { 0.45f, 0.55f, 0.0f },
        .roof = { 0, 0, 0, 1.0f }, .pitch0 = 25, .pitch1 = 25, .minPitch = 25, .depth0 = 9.0f, .depth1 = 12.0f,
        .outrigger = 0.5f, .extension = 0.2f,
        .porch = { 0, 0, 0, 1.0f, 0, 0 }, .chimney = 0.0f, .bound = { 1.0f, 0, 0, 0 }, .plinth0 = 0.05f, .plinth1 = 0.15f,
        .street = 1, .arched = 1.0f, .doorW0 = 1.4f, .doorW1 = 1.8f, .storeyH0 = 3.2f, .storeyH1 = 3.6f },
    /* Sub-Saharan Africa */
    [HS_BLOCK] = { .name = "block", .region = PLAN_REGION_SSA, .arch = { 1.0f, 0.5f, 0.5f }, .storeys = { 0.75f, 0.25f, 0.0f },
        .roof = { 0.25f, 0.75f, 0, 0 }, .pitch0 = 22, .pitch1 = 28, .minPitch = 20, .eave0 = 0.4f, .eave1 = 0.7f, .depth0 = 8.0f, .depth1 = 11.0f,
        .garage = 0.05f, .extension = 0.3f,
        .porch = { 0.2f, 0.2f, 0, 0, 0, 0.6f }, .chimney = 0.0f, .bound = { 0.15f, 0.85f, 0, 0 }, .plinth0 = 0.3f, .plinth1 = 0.6f },
    [HS_WALLED] = { .name = "walled", .region = PLAN_REGION_SSA, .arch = { 1.0f, 0.5f, 0.3f }, .storeys = { 0.3f, 0.7f, 0.0f },
        .roof = { 0, 0.8f, 0, 0.2f }, .pitch0 = 25, .pitch1 = 30, .minPitch = 25, .eave0 = 0.4f, .eave1 = 0.7f, .depth0 = 9.0f, .depth1 = 12.0f,
        .garage = 0.3f, .extension = 0.2f,
        .porch = { 0.3f, 0, 0, 0.2f, 0, 0.5f }, .chimney = 0.0f, .bound = { 0, 1.0f, 0, 0 }, .plinth0 = 0.2f, .plinth1 = 0.5f,
        .wallH0 = 2.0f, .wallH1 = 2.6f },
    /* Latin America */
    [HS_SELFBUILT] = { .name = "selfbuilt", .region = PLAN_REGION_LAT, .arch = { 0.5f, 0.3f, 1.0f }, .storeys = { 0.1f, 0.4f, 0.4f, 0.1f },
        .roof = { 0, 0, 0, 1.0f }, .pitch0 = 25, .pitch1 = 25, .minPitch = 25, .depth0 = 8.0f, .depth1 = 12.0f,
        .extension = 0.4f,
        .porch = { 0, 0, 0, 1.0f, 0, 0 }, .chimney = 0.0f, .bound = { 1.0f, 0, 0, 0 }, .plinth0 = 0.05f, .plinth1 = 0.15f,
        .street = 1, .shop = 0.5f, .uneven = 0.4f },   /* (HM6c1: a third of them lock-ups) */
    /* (HM5b2c: two storeys on about four rows in ten, the timber balcony across the upper front: panels 2, 5) */
    [HS_COLONIAL] = { .name = "colonial", .region = PLAN_REGION_LAT, .arch = { 0.3f, 0.3f, 0.8f }, .storeys = { 0.6f, 0.4f, 0.0f },
        .roof = { 0.8f, 0.2f, 0, 0 }, .pitch0 = 25, .pitch1 = 30, .minPitch = 25, .eave0 = 0.6f, .eave1 = 0.9f, .depth0 = 9.0f, .depth1 = 12.0f,
        .outrigger = 0.5f, .extension = 0.2f,
        .porch = { 0, 0, 0, 1.0f, 0, 0 }, .chimney = 0.0f, .bound = { 1.0f, 0, 0, 0 }, .plinth0 = 0.05f, .plinth1 = 0.15f,
        .street = 1, .arched = 0.7f, .doorW0 = 1.2f, .doorW1 = 1.5f, .storeyH0 = 3.3f, .storeyH1 = 3.8f, .doorH = 2.5f },
    /* HM5d2, Britain: Glasgow's tenements (their sheet's panel 1): four storeys of red or blond sandstone ashlar in rows behind
     * the street's area railings, a raised ground floor over the basement; a unit a close (the common stair, two flats a floor
     * either side), its door in the middle of its front, deep in its reveal; full-height canted bays in pairs under pyramid
     * caps; tall rooms; long mutual stacks on the party walls; slate. Terraces alone: a close is never built on its own. */
    [HS_TENEMENT] = { .name = "tenement", .region = PLAN_REGION_UK, .arch = { 0.0f, 0.0f, 0.3f }, .storeys = { 0.0f, 0.0f, 0.15f, 0.85f },
        .roof = { 0.65f, 0.35f, 0, 0 }, .pitch0 = 35, .pitch1 = 42, .minPitch = 25, .eave0 = 0.15f, .eave1 = 0.25f, .depth0 = 10.5f, .depth1 = 11.5f,
        .bay = 0.95f, .canted = 0.85f, .bayFull = 1,
        .porch = { 0, 0, 0, 1.0f, 0, 0 }, .chimney = 2.0f, .bound = { 0, 0, 0, 0, 1.0f }, .plinth0 = 0.8f, .plinth1 = 1.2f,
        .arched = 0.3f, .doorW0 = 1.1f, .doorW1 = 1.3f, .doorH = 2.3f, .storeyH0 = 3.1f, .storeyH1 = 3.4f,
        .bayPair = 1, .bayCap = 0.85f, .unitW0 = 10.5f, .unitW1 = 13.5f },
};

const HStyleDef *home_style_def(int s) { return &STYLES[s >= 0 && s < HS_COUNT ? s : HS_BUILDERCOLONIAL]; }
int home_style_street(int s) { return home_style_def(s)->street; }

void home_style_frontage(int style, int arch, int region, float *lo, float *hi) {
    const HStyleDef *S = home_style_def(style);
    if (arch == HOME_TERRACE && S->unitW0 > 0.0f) { *lo = S->unitW0; *hi = S->unitW1; return; }
    /* HM5n2b1: the colonial's detached lot wider than North America's 9-12.5 m (its sheet's panel 1: a five-bay front and a
     * garage wing beside it) */
    if (arch == HOME_DETACHED && style == HS_BUILDERCOLONIAL) { *lo = 11.5f; *hi = 15.0f; return; }
    /* HM5n2c: the triple-decker's narrow lot (its sheet's panel 1: a main 6.5-8.5 m wide between side yards) */
    if (arch == HOME_DETACHED && style == HS_TRIPLEDECKER) { *lo = 9.0f; *hi = 11.0f; return; }
    const HomeYard *Y = home_yard(region);
    *lo = Y->width[arch][0]; *hi = Y->width[arch][1];
}
void home_plot_frontage(int style, int arch, int region, uint32_t seed, float *lo, float *hi) {
    home_style_frontage(style, arch, region, lo, hi);
    /* (HM10b3b1: and design 4's: its main, its garage and the sunroom's reach past the far end, its mock-up's; HM10b3b2: and
     * 5's, its 12 m main for the frame and a window bay each side, and the converted wing beside it) */
    const int dsg = style == HS_BUILDERCOLONIAL && arch == HOME_DETACHED ? home_design_seed(style, arch, seed) : 0;
    if (dsg >= 3 && dsg <= 6) { *lo = COL3_LOT0; *hi = COL3_LOT1; }   /* (HM10b3b3: and 6's, its five bays and its garage) */
    /* (HM10b4a1: the craftsman's design 2's: a front wide enough for the gable, the block and the box, CR2_W_MIN) */
    if (style == HS_CRAFTSMAN && arch == HOME_DETACHED && home_design_seed(style, arch, seed) == 2) { *lo = CR2_LOT0; *hi = CR2_LOT1; }
    /* (HM10b4a2: and 6's: its main, the gap and the annexe beside it, about 14.7 m across: the mock-up's) */
    if (style == HS_CRAFTSMAN && arch == HOME_DETACHED && home_design_seed(style, arch, seed) == 6) { *lo = CR6_LOT0; *hi = CR6_LOT1; }
    /* (HM10b4b: and 3's: its main, the raked wall's foot past the block's end and its clearance, CR3_CLEAR) */
    if (style == HS_CRAFTSMAN && arch == HOME_DETACHED && home_design_seed(style, arch, seed) == 3) { *lo = CR3_LOT0; *hi = CR3_LOT1; }
    /* (and 4's: its main, its deck past the dormer's end and that side's clearance, CR4_CLEAR) */
    if (style == HS_CRAFTSMAN && arch == HOME_DETACHED && home_design_seed(style, arch, seed) == 4) { *lo = CR4_LOT0; *hi = CR4_LOT1; }
    /* (and 5's: its main, the bay out past its end wall and the eave over it) */
    if (style == HS_CRAFTSMAN && arch == HOME_DETACHED && home_design_seed(style, arch, seed) == 5) { *lo = CR5_LOT0; *hi = CR5_LOT1; }
}
int home_style_min_units(int style, int arch) {
    if (arch != HOME_TERRACE) return arch == HOME_SEMI ? 2 : 1;
    return home_style_def(style)->unitW0 > 0.0f ? 2 : 3;
}

/* The yards by region (HM2b): see HomeYard. Britain the largest (a terraced street's 6-10 m back yards),
 * Southern Europe next, North America's small lots, then the Middle East and Africa; East and South Asia
 * nearest Tokyo's half-metre sides and two-metre backs. Pads: Malaysia's link houses park in their car
 * porches, North America on its driveway aprons; Britain's semis have paved over their front gardens. */
static const HomeYard YARDS[PLAN_REGION_COUNT] = {
    [PLAN_REGION_NA]   = { .frontMin = 1.5f, .rearMin = 4.0f, .front0 = 2.0f, .front1 = 3.5f, .side = 1.0f, .semiOpen = 1.0f, .gap = 2.0f, .proj = 0.5f,
                           .width = { { 9.0f, 12.5f }, { 6.0f, 8.0f }, { 4.2f, 6.0f } }, .depth = { { 20.0f, 26.0f }, { 20.0f, 25.0f }, { 17.0f, 23.0f } },
                           .pad = { 0.75f, 0.5f, 0.0f }, .surface = { 0.45f, 0.20f, 0.35f, 0.0f } },
    [PLAN_REGION_UK]   = { .frontMin = 1.5f, .rearMin = 6.0f, .front0 = 1.5f, .front1 = 3.0f, .side = 1.0f, .semiOpen = 1.0f, .gap = 2.0f, .proj = 0.5f,
                           .width = { { 9.0f, 13.0f }, { 6.0f, 8.5f }, { 4.2f, 6.0f } }, .depth = { { 22.0f, 28.0f }, { 21.0f, 27.0f }, { 19.0f, 25.0f } },
                           .pad = { 0.55f, 0.45f, 0.1f }, .surface = { 0.50f, 0.15f, 0.35f, 0.0f } },
    [PLAN_REGION_SEU]  = { .frontMin = 1.0f, .rearMin = 4.5f, .front0 = 1.0f, .front1 = 2.5f, .side = 1.0f, .semiOpen = 1.0f, .gap = 2.0f, .proj = 0.4f,
                           .width = { { 9.0f, 13.0f }, { 6.0f, 8.5f }, { 4.5f, 6.5f } }, .depth = { { 20.0f, 26.0f }, { 20.0f, 25.0f }, { 16.0f, 22.0f } },
                           .pad = { 0.5f, 0.4f, 0.1f }, .surface = { 0.55f, 0.15f, 0.30f, 0.0f } },
    [PLAN_REGION_EAS]  = { .frontMin = 1.0f, .rearMin = 2.0f, .front0 = 1.0f, .front1 = 2.0f, .side = 0.5f, .semiOpen = 0.5f, .gap = 1.0f, .proj = 0.4f,
                           .width = { { 7.0f, 10.0f }, { 5.5f, 7.0f }, { 4.2f, 6.0f } }, .depth = { { 14.0f, 18.0f }, { 14.0f, 18.0f }, { 13.0f, 17.0f } },
                           .pad = { 0.5f, 0.3f, 0.15f }, .surface = { 0.45f, 0.25f, 0.30f, 0.0f } },
    [PLAN_REGION_SEA]  = { .frontMin = 1.5f, .rearMin = 2.5f, .front0 = 1.5f, .front1 = 3.0f, .side = 0.75f, .semiOpen = 0.75f, .gap = 1.5f, .proj = 0.5f,
                           .width = { { 8.0f, 11.0f }, { 6.0f, 8.0f }, { 4.5f, 6.5f } }, .depth = { { 17.0f, 22.0f }, { 18.0f, 22.0f }, { 17.0f, 22.0f } },
                           .pad = { 0.85f, 0.85f, 0.8f }, .surface = { 0.65f, 0.05f, 0.25f, 0.05f } },
    [PLAN_REGION_SAS]  = { .frontMin = 1.0f, .rearMin = 2.0f, .front0 = 1.0f, .front1 = 2.5f, .side = 0.75f, .semiOpen = 0.75f, .gap = 1.5f, .proj = 0.4f,
                           .width = { { 7.0f, 10.0f }, { 6.0f, 8.0f }, { 4.2f, 6.0f } }, .depth = { { 15.0f, 20.0f }, { 15.0f, 20.0f }, { 14.0f, 18.0f } },
                           .pad = { 0.3f, 0.2f, 0.1f }, .surface = { 0.55f, 0.05f, 0.15f, 0.25f } },
    [PLAN_REGION_MENA] = { .frontMin = 1.5f, .rearMin = 3.0f, .front0 = 2.0f, .front1 = 3.5f, .side = 1.0f, .semiOpen = 1.0f, .gap = 2.0f, .proj = 0.5f,
                           .width = { { 9.0f, 13.0f }, { 6.0f, 8.5f }, { 4.5f, 6.5f } }, .depth = { { 18.0f, 24.0f }, { 18.0f, 23.0f }, { 15.0f, 20.0f } },
                           .pad = { 0.5f, 0.4f, 0.1f }, .surface = { 0.60f, 0.15f, 0.15f, 0.10f } },
    [PLAN_REGION_SSA]  = { .frontMin = 1.5f, .rearMin = 3.0f, .front0 = 2.0f, .front1 = 4.0f, .side = 1.0f, .semiOpen = 1.0f, .gap = 2.0f, .proj = 0.5f,
                           .width = { { 9.0f, 13.0f }, { 6.0f, 8.5f }, { 4.5f, 6.5f } }, .depth = { { 18.0f, 24.0f }, { 18.0f, 23.0f }, { 15.0f, 20.0f } },
                           .pad = { 0.45f, 0.3f, 0.05f }, .surface = { 0.40f, 0.10f, 0.10f, 0.40f } },
    [PLAN_REGION_LAT]  = { .frontMin = 1.0f, .rearMin = 2.5f, .front0 = 1.0f, .front1 = 2.5f, .side = 0.75f, .semiOpen = 0.75f, .gap = 1.5f, .proj = 0.4f,
                           .width = { { 7.0f, 10.0f }, { 6.0f, 8.0f }, { 4.2f, 6.5f } }, .depth = { { 15.0f, 21.0f }, { 15.0f, 20.0f }, { 14.0f, 20.0f } },
                           .pad = { 0.4f, 0.3f, 0.3f }, .surface = { 0.60f, 0.05f, 0.15f, 0.20f } },
};

const HomeYard *home_yard(int region) { return &YARDS[region >= 0 && region < PLAN_REGION_COUNT ? region : PLAN_REGION_NA]; }

const char *home_surface_name(int s) {
    static const char *const N[HY_COUNT] = { "paved", "gravel", "planted", "soil" };
    return s >= 0 && s < HY_COUNT ? N[s] : "?";
}
const char *home_style_name(int s) { return s >= 0 && s < HS_COUNT ? STYLES[s].name : "?"; }
int home_style_region(int s) { return s >= 0 && s < HS_COUNT ? STYLES[s].region : -1; }
float home_style_min_pitch(int s) { return home_style_def(s)->minPitch; }

int home_style_find(int region, const char *name) {
    /* "villa:mena": a name qualified by its region's code (two styles share "villa") */
    const char *colon = strchr(name, ':');
    if (colon) {
        char base[32];
        const size_t n = (size_t)(colon - name) < sizeof(base) - 1 ? (size_t)(colon - name) : sizeof(base) - 1;
        memcpy(base, name, n);
        base[n] = 0;
        for (int r = 0; r < PLAN_REGION_COUNT; ++r)
            if (strcmp(plan_region_code(r), colon + 1) == 0) return home_style_find(r, base);
        return -1;
    }
    for (int s = 0; s < HS_COUNT; ++s)
        if ((region < 0 || STYLES[s].region == region) && strcmp(STYLES[s].name, name) == 0) return s;
    return -1;
}

static const char *const ROLE_NAMES[HV_ROLE_COUNT] = { "main", "pair", "row", "wing", "extension", "bay", "outrigger", "porch" };
static const char *const ROOF_NAMES[HR_COUNT] = { "gable", "hip", "lean", "flat" };
static const char *const PORCH_NAMES[HP_COUNT] = { "open", "lean-to", "enclosed", "recessed", "canopy", "veranda", "arcade", "pilotis" };
const char *home_role_name(int r) { return r >= 0 && r < HV_ROLE_COUNT ? ROLE_NAMES[r] : "?"; }
const char *home_roof_name(int r) { return r >= 0 && r < HR_COUNT ? ROOF_NAMES[r] : "?"; }
const char *home_porch_name(int k) { return k >= 0 && k < HP_COUNT ? PORCH_NAMES[k] : "?"; }

/* A row's style: its region's, by archetype. North America's rowhouses and triple-deckers stand in
 * the north-east's old cities only, its Spanish revival mostly in the south-west; East Asia splits
 * by country (Korea, Japan, else China). */
int home_style_pick(int region, int arch, double lat, double lon, uint32_t h) { return home_style_pick_in(region, arch, lat, lon, h, ~0ull); }
int home_style_pick_in(int region, int arch, double lat, double lon, uint32_t h, uint64_t only) {
    float w[HS_COUNT], sum = 0.0f;
    const int ne = lon > -82.0 && lat > 37.0, sw = lat < 37.0 && lon < -95.0;
    const int korea = lon > 124.0 && lon < 129.6 && lat > 33.0 && lat < 38.7, japan = !korea && lon > 129.0;
    for (int s = 0; s < HS_COUNT; ++s) {
        w[s] = STYLES[s].region == region ? STYLES[s].arch[arch % HOME_ARCH_COUNT] : 0.0f;
        if (region == PLAN_REGION_NA) {
            if ((s == HS_ROWHOUSE || s == HS_TRIPLEDECKER) && !ne) w[s] = 0.0f;
            if (s == HS_SPANISH && !sw) w[s] *= 0.2f;
        }
        if (region == PLAN_REGION_EAS)
            w[s] *= s == HS_KOREA ? (korea ? 1.0f : 0.0f) : s == HS_JAPAN ? (japan ? 1.0f : 0.0f) : (korea || japan ? 0.0f : 1.0f);
        if (!(only >> s & 1ull)) w[s] = 0.0f;   /* (HM7b1a: Britain's back lanes keep to the pre-war terraces) */
        sum += w[s];
    }
    if (sum <= 0.0f) {   /* an archetype the region doesn't build (forced): its first style that builds houses at all */
        for (int s = 0; s < HS_COUNT; ++s)
            if (STYLES[s].region == region) return s;
        return HS_BUILDERCOLONIAL;
    }
    float x = hash_float(h) * sum;
    for (int s = 0; s < HS_COUNT; ++s) {
        if (x < w[s]) return s;
        x -= w[s];
    }
    for (int s = HS_COUNT - 1; s >= 0; --s)
        if (w[s] > 0.0f) return s;
    return HS_BUILDERCOLONIAL;
}

int home_style_storeys(int style, int arch, uint32_t h) {
    const HStyleDef *S = home_style_def(style);
    float sum = 0.0f;
    for (int k = 0; k < HOME_STOREYS_MAX; ++k) sum += S->storeys[k];
    float x = hash_float(h) * sum;
    int n = 0;
    for (int k = 0; k < HOME_STOREYS_MAX && !n; ++k) {
        if (x < S->storeys[k]) n = k + 1;
        x -= S->storeys[k];
    }
    for (int k = HOME_STOREYS_MAX - 1; k >= 0 && !n; --k)
        if (S->storeys[k] > 0.0f) n = k + 1;
    if (!n) n = 2;
    /* a semi-detached bungalow pair reads as a terrace stub; the pairs are two storeys (HM5n2a: but North America's duplexes of
     * the craftsman, a storey and a half, and the mid-century, its sheets' single storey: one in eight of their houses) */
    if (arch == HOME_SEMI && n == 1 && style != HS_CRAFTSMAN && style != HS_MIDCENTURY && style != HS_SPANISH) n = 2;   /* (HM5n2b2: and the Spanish's) */
    return n;
}

const HVol *home_unit_vol(const HGraph *g, int vi, int u, HVol *tmp) {
    const HVol *v = &g->vol[vi];
    if (v->unit != HG_ROW_WIDE || u < 0 || u >= g->nunit || !g->unit[u].storeys || g->unit[u].storeys >= v->storeys) return v;
    *tmp = *v;
    tmp->storeys = g->unit[u].storeys;
    tmp->eaves = g->plinth + tmp->storeys * g->storeyH;
    home_vol_top(tmp);
    return tmp;
}

int home_front_bays(const HGraph *g, int mi, int u, float *s0, float *bw) {
    if (mi < 0 || mi >= g->nvol || u < 0 || u >= g->nunit) return 0;
    const HVol *v = &g->vol[mi];
    float a = v->x0, b = v->x1;
    if (v->unit == HG_ROW_WIDE) { a = fmaxf(a, g->unit[u].x0); b = fminf(b, g->unit[u].x1); }
    else if (v->unit != u) return 0;
    const float L = b - a;
    if (L < 1.4f) return 0;
    const int nb = home_bay_count(g->style, L, 0);
    *s0 = a;
    *bw = L / (float)nb;
    return nb;
}

int home_bay_count(int style, double L, int side) {
    if (!side && style == HS_SHOPHOUSE) return (int)fmax(1.0, floor(L / 1.65 + 0.3));   /* HM5b2: three lights in a 5 m front */
    /* HM5d2: a tenement close's five columns: a window or a bay either side of the middle one, its door's (an odd count, so
     * the door has a column of its own: its bays in pairs either side, pair_bays) */
    if (!side && style == HS_TENEMENT && L >= 9.0) return 5;
    /* HM5n2b1: the builder's colonial's symmetric front (its sheet's panel 1): the odd count nearest the front over 2.4 m (five
     * on most, three on narrow ones), the door's column in the middle (a row's narrow units as before) */
    if (!side && style == HS_BUILDERCOLONIAL && L >= 7.0) return (int)fmax(1.0, 2.0 * floor(0.5 * (L / 2.4 - 1.0) + 0.5) + 1.0);
    return (int)fmax(1.0, floor(L / (side ? 4.0 : 2.7) + 0.5));
}

/* HM5n2b1: the pediments' stack (home.h PED_*). The main's eaves cornice stands under the slab's soffit at its full reach (the
 * soffit falls outwards from the wall's SLAB_T under the wall plate); a portico's level cornice under its own pediment's raking
 * cornices, which carry its covering at its eaves (PORTICO_S of the kit's), 3 cm under the side eaves' soffit at their reach. */
float home_cornice_top(const HVol *m) {
    return m->eaves - 0.2f - tanf(m->pitch * 0.0174532925f) * (PED_CORNICE_D + 0.02f);   /* (0.2: home_shell's SLAB_T) */
}
float home_portico_foot(const HVol *p) { return p->eaves - PORTICO_S * (PED_HEAD_H + PED_CORNICE_H) - 0.03f; }
/* The cross gable: flush with the front over xgA..xgB, its rakes' foot on the eaves cornice's top (the raking cornices' height
 * over it), its pitch the main's, lowered so its apex keeps PED_CLEAR under the main's ridge; none under 20 degrees, nor where
 * the main isn't side-gabled (a repair turned or flattened it) */
int home_xgable(const HGraph *g, int u, float *xa, float *xb, float *pitch, float *foot) {
    if (u < 0 || u >= g->nunit || g->unit[u].xgB < g->unit[u].xgA + 1.0f) return 0;
    const int mi = home_main(g);
    if (mi < 0) return 0;
    const HVol *m = &g->vol[mi];
    if (m->roof != HR_GABLE || !m->ridgeX) return 0;
    const float hw = 0.5f * (g->unit[u].xgB - g->unit[u].xgA), ft = home_cornice_top(m) + PED_HEAD_H + 0.015f;
    float tg = tanf(m->pitch * 0.0174532925f);
    if (ft + tg * hw > m->top - PED_CLEAR) tg = (m->top - PED_CLEAR - ft) / hw;
    const float pg = atanf(tg) * 57.29578f;
    if (pg < 20.0f - 1e-3f) return 0;
    if (xa) *xa = g->unit[u].xgA;
    if (xb) *xb = g->unit[u].xgB;
    if (pitch) *pitch = pg;
    if (foot) *foot = ft;
    return 1;
}

const HVol *home_jut(const HGraph *g, int u) {
    for (int i = 0; i < g->nvol; ++i)
        if (g->vol[i].role == HV_WING && g->vol[i].kind == HWING_JUT && g->vol[i].unit == u) return &g->vol[i];
    return NULL;
}

static const HVol *unit_arcade(const HGraph *g, int u) {
    for (int i = 0; i < g->nvol; ++i)
        if (g->vol[i].role == HV_PORCH && g->vol[i].unit == u && g->vol[i].kind == HP_ARCADE) return &g->vol[i];
    return NULL;
}
int home_arcade_core(const HGraph *g, int u, int side, double *cx, double *cz0, double *cz1, double *half) {
    const int n = side ? u + 1 : u - 1;
    if (u < 0 || u >= g->nunit || n < 0 || n >= g->nunit) return 0;
    const HVol *p = unit_arcade(g, u), *q = unit_arcade(g, n);
    const int mi = home_main(g);
    if (!p || !q || mi < 0) return 0;
    *cx = side ? g->unit[u].x1 : g->unit[u].x0;
    const double zf = g->vol[mi].z0;
    *cz0 = zf + ARCADE_COL_Z - ARCADE_CORE;
    *cz1 = zf + ARCADE_COL_Z + ARCADE_CORE;
    *half = ARCADE_CORE;
    return 1;
}

int home_unit_pad(const HGraph *g, int u, float *x0, float *x1, float *z1) {
    for (int i = 0; i < g->nsite; ++i) {
        const HSite *s = &g->site[i];
        if (s->kind != HE_DRIVE || s->unit != u) continue;
        int garage = 0;
        for (int j = 0; j < g->nvol && !garage; ++j) {
            const HVol *w = &g->vol[j];
            garage = home_car_wing(w) && w->unit == u && w->x1 > s->x0 + 0.1f && w->x0 < s->x1 - 0.1f;
        }
        if (garage) continue;
        if (x0) *x0 = s->x0;
        if (x1) *x1 = s->x1;
        if (z1) *z1 = s->z1;
        return 1;
    }
    return 0;
}

int home_main(const HGraph *g) {
    for (int i = 0; i < g->nvol; ++i)
        if (g->vol[i].role <= HV_ROW) return i;
    return -1;
}
int home_main_pitched(const HGraph *g) {
    const int mi = home_main(g);
    return mi >= 0 && g->vol[mi].roof != HR_FLAT;
}
int home_hanok(const HGraph *g) {
    const int mi = home_main(g);
    return g->style == HS_KOREA && mi >= 0 && g->vol[mi].storeys <= 1 && g->vol[mi].roof != HR_FLAT;
}
int home_ornate(const HGraph *g) {
    return hash_float(hash_combine(g->seed, 0x0A7Eu)) < 0.25f + 0.6f * g->affluence;
}
int home_pointed(const HGraph *g) { return g->style == HS_MENA_VILLA || g->style == HS_COURTYARD; }
int home_round_kit(const HGraph *g) { return g->style == HS_SEU_VILLA || g->style == HS_COLONIAL || g->style == HS_SPANISH; }   /* (HM5n2b2: the Spanish's doors) */
int home_arch_kind(const HGraph *g) { return home_pointed(g) ? 1 : home_round_kit(g) ? 2 : 0; }

/* HM5n2b2: the Spanish arcade (home.h HArcade): three arches across 6.2 m or more, else two, else one, each 1.3 m wide at
 * least; the crown under a projecting arcade's eaves by its frieze (0.35 m), under a loggia's ceiling by 0.25 m; a half circle
 * where that leaves the springing 1.8 m up, else a segment from 1.8 m */
int home_arcade(const HGraph *g, const HVol *p, HArcade *a) {
    if (g->style != HS_SPANISH || !p || p->role != HV_PORCH || p->unit >= g->nunit) return 0;
    const int proj = p->kind == HP_VERANDA;
    const float L = p->x1 - p->x0;
    if (!proj && !(p->kind == HP_RECESSED && L >= LOGGIA_MIN - 1e-3f)) return 0;
    const float pier = 0.45f + 0.1f * hash_float(hash_combine(g->unit[p->unit].seed, 0xA4CAu));
    int n = L >= 6.2f ? 3 : 2;
    while (n > 1 && (L - (float)(n + 1) * pier) / (float)n < 1.3f) n--;
    const float w = (L - (float)(n + 1) * pier) / (float)n;
    if (w < 0.9f) return 0;
    const float crown = (proj ? p->eaves - 0.35f : p->eaves - 0.25f) - g->plinth;
    float rise = 0.5f * w, spring = crown - rise;
    if (spring < 1.8f) { spring = 1.8f; rise = fmaxf(0.0f, crown - spring); }
    a->n = n; a->x0 = p->x0; a->pier = pier; a->w = w; a->spring = spring; a->rise = rise;
    return 1;
}
int home_bell_gable(const HGraph *g, const HVol *m, float *xc, float *hw, float *sill, float *nw, float *spring, float *top) {
    if (g->style != HS_SPANISH || !m || !m->gtop || m->roof != HR_GABLE || m->ridgeX || m->role != HV_MAIN) return 0;
    const float h = hash_float(hash_combine(g->seed, 0xBE11u));
    *xc = 0.5f * (m->x0 + m->x1);
    *hw = 0.75f + 0.2f * h;
    *nw = BELL_NICHE;
    *sill = m->top + 0.3f;
    *spring = *sill + 0.85f;
    *top = *spring + 0.5f * BELL_NICHE + 0.3f;
    return 1;
}
void home_belfry(const HVol *t, float *sill, float *w, float *spring) {
    const float T = fminf(t->x1 - t->x0, t->z1 - t->z0);
    *w = fminf(1.3f, fmaxf(0.9f, T - 1.6f));
    *spring = t->eaves - 0.45f - 0.5f * *w;
    *sill = *spring - 1.0f;
}
int home_pointed_windows(const HGraph *g, int u) {
    return g->style == HS_MENA_VILLA && u >= 0 && u < g->nunit && hash_float(hash_combine(g->unit[u].seed, 0x9017u)) < 0.5f;
}
int home_deco(const HGraph *g) { return g->style == HS_BUNGALOW && !home_main_pitched(g); }
int home_tall_front(const HGraph *g, int k, float floorY, float eaves, float *sill, float *head) {
    if (g->style != HS_SHOPHOUSE || k < 1 || !home_ornate(g)) return 0;
    *sill = floorY + 0.12f;
    *head = fminf(floorY + 2.45f, eaves - 0.3f);
    return *head - *sill > 1.9f;
}

void home_stoop(const HGraph *g, int u, float front, float *depth, float *tread, int *risers) {
    const int nr = home_step_risers(g, u, g->plinth, NULL);   /* (snag 2026-12-01: down to the ground at their foot) */
    /* (snag 2026-12-01: every riser kept, the first as low as the rest: the landing as deep as the yard leaves after 0.28 m
     * treads, 0.3-1.0 m, and the treads shallower where it is shallower still, to STEP_TREAD_MIN; until then a landing of
     * up to a metre left the bottom steps cut off at the street and the first riser two to four risers tall) */
    const float room = front - 0.1f, n1 = (float)(nr > 1 ? nr - 1 : 0);
    float dep = fminf(fminf(1.0f, fmaxf(0.3f, front - 0.4f)), fmaxf(0.6f, room - 0.28f * n1)), t = 0.28f;
    if (room - dep < 0.16f * n1) dep = fmaxf(0.3f, fminf(dep, room - 0.16f * n1));   /* (the landing gives way before the treads go under 0.16) */
    const float zf = front - dep;
    if (nr > 1 && zf - 0.1f < t * n1) t = fmaxf(STEP_TREAD_MIN, (zf - 0.1f) / n1);
    if (g->style == HS_TENEMENT && nr > 1) {
        /* the foot just behind the railings' kerb, at the gate; 0.3 m treads where the area is deep enough, the landing the
         * rest (0.3 m at least), else the treads shallower */
        const float foot = BOUND_KERB + 0.02f, room = front - foot;
        t = 0.3f;
        if (room - t * (float)(nr - 1) >= 0.3f) dep = room - t * (float)(nr - 1);
        else { dep = 0.3f; t = fmaxf(STEP_TREAD_MIN, (room - dep) / (float)(nr - 1)); }
    }
    *depth = dep; *tread = t; *risers = nr;
}

float home_balcony_floor(const HGraph *g, const HBalcony *b) { return g->plinth + (float)b->storey * g->storeyH - BALC_DROP; }

/* ---------------------------------------------------------------------------
 * The grammar
 * ------------------------------------------------------------------------- */

typedef struct HCtx {
    HGraph          *g;
    BLog            *log;
    const HomePlot  *P;
    const HStyleDef *S;
    const HomeYard  *Y;      /* the region's yards (HM2b) */
    float            aff;
    int              level;
    Rng              r;
    /* the row's choices, shared by its units */
    int              roof, porch, bay, bay2, canted, outrig, outrigGable, garage, front, pad;
    int              bayGable;    /* HM5d1: its two-storey bays under front gables (the inter-war's), from r5 */
    int              bayCap, bayOuter;   /* HM5d2: a tenement row's bays under pyramid caps; its pairs at the party walls (else
                                            either side of the door) */
    float            capPitch, capRise;
    float            pitch, eave, depth, wallH, frontH;
    /* HM5e1's, drawn from a stream of their own (r5) so the styles it left alone keep their houses */
    Rng              r5;
    int              ground;      /* the row's ground floor: HP_ARCADE, HP_PILOTIS, or -1 a house's */
    int              arched;      /* its doors under arches */
    float            groundD;     /* the arcade's or the pilotis' depth */
    /* HM5n2's (North America's), from a stream of their own (r6): the other styles' houses keep theirs */
    Rng              r6;
    float            knee;        /* a one-storey main's knee wall (its rooms in the roof) */
    int              porchGable;  /* a veranda under its own low front gable (else a lean-to) */
    int              carport, mass;   /* the garage a carport; a chimney mass */
    int              xgable;          /* HM5n2b1: the colonial's front gable over its middle bays */
    int              bellGable, tower, loggia;   /* HM5n2b2: the Spanish's bell gable (HBG_*), its tower (HWING_TOWER, _DRUM, 0), a
                                                    recessed porch widened to a loggia behind an arcade */
    int              design;      /* HM10b2a: the detached house's owner's design (HUnit.design: home_design_draw), built (its
                                     panel) or 0 */
    int              redraw, redraws;   /* HM10b3b3: the colonial's design the house is drawn again for (+1; 0 the draw's), and
                                           how often (home_build_at: col_redraw) */
    int              tside;       /* HM10b3b3: design 6's tower's end (+1 the main's x1, -1 its x0: build_detached) */
    int              redrawNow;   /* HM10b3b3: build_detached sent the owner to 6 (3's or 5's pieces refused): the level drawn
                                     again for it at once (col_late6) */
    unsigned         crTried;     /* HM10b4b: the craftsman's designs refused so far (bit per panel: cr_refuse) */
} HCtx;

static int wpick(Rng *r, const float *w, int n) {
    float sum = 0.0f;
    for (int i = 0; i < n; ++i) sum += w[i];
    if (sum <= 0.0f) return 0;
    float x = rng_float(r) * sum;
    for (int i = 0; i < n; ++i) {
        if (x < w[i]) return i;
        x -= w[i];
    }
    return n - 1;
}

static int chance(Rng *r, float p) { return rng_float(r) < p; }

void home_repair(HGraph *g, BLog *log, const char *tag, const char *fmt, ...) {
    va_list ap;
    blog_printf(log, "  repair %s: ", tag);
    va_start(ap, fmt);
    blog_vprintf(log, fmt, ap);
    va_end(ap);
    blog_printf(log, "\n");
    g->repairs++;
}

static int add_vol(HGraph *g, int role, int unit, int parent, float x0, float z0, float x1, float z1, int storeys, int roof) {
    if (g->nvol >= HG_MAX_VOL) return -1;
    HVol *v = &g->vol[g->nvol];
    memset(v, 0, sizeof(*v));
    v->role = (uint8_t)role; v->unit = (uint8_t)unit; v->parent = (int8_t)parent;
    v->x0 = x0; v->z0 = z0; v->x1 = x1; v->z1 = z1;
    v->storeys = (uint8_t)storeys; v->roof = (uint8_t)roof;
    v->ridgeX = (x1 - x0) >= (z1 - z0);   /* a pitched roof spans the shorter side (section 13.4) */
    return g->nvol++;
}

/* The roof's top from its eaves, pitch and span (a flat roof's parapet or fascia). */
void home_vol_top(HVol *v) {
    const float t = tanf(v->pitch * 0.0174532925f);
    /* HM5d2: a tenement's capped bay: the pyramid over its foot run back into the main (about square, its width a side) */
    if (home_bay_capped(v)) { v->top = v->eaves + t * 0.5f * (v->x1 - v->x0); return; }
    switch (v->roof) {
    case HR_GABLE: case HR_HIP: v->top = v->eaves + t * 0.5f * (v->ridgeX ? v->z1 - v->z0 : v->x1 - v->x0); break;
    case HR_LEAN:  v->top = v->eaves + t * (v->high == HSIDE_S || v->high == HSIDE_N ? v->z1 - v->z0 : v->x1 - v->x0); break;
    default:       v->top = v->eaves + (v->parapet == 2 ? (v->role <= HV_ROW && !v->low ? 0.7f : v->low ? HVOL_LOW : 0.3f) : 0.25f); break;   /* a main's parapet, an extension's upstand (HM10b2a: a low one's) */
    }
}

/* A volume's main: a pair's or row's for its units' parts, or the detached house's. */
static int main_of(const HGraph *g) {
    for (int i = 0; i < g->nvol; ++i)
        if (g->vol[i].role <= HV_ROW) return i;
    return -1;
}

/* The flat roof of a habitable volume carries a parapet (section 13.4). */
static void set_flat(HVol *v) { v->roof = HR_FLAT; v->parapet = (uint8_t)(v->role <= HV_EXTENSION || v->role == HV_OUTRIGGER ? 2 : 0); v->overhang = 0.0f; }

/* The main's roof from the row's choice; ridges along the longer side. */
static void roof_main(HCtx *c, HVol *m) {
    m->roof = (uint8_t)c->roof;
    m->pitch = c->pitch;
    m->overhang = c->eave;
    m->ridgeX = (m->x1 - m->x0) >= (m->z1 - m->z0);
    if (m->roof == HR_FLAT) set_flat(m);
    else if (c->S->parapet) m->parapet = 1;
    m->eaves = c->g->plinth + m->storeys * c->g->storeyH;
    /* HM5n2a: a storey and a half (the craftsman's knee wall, its rooms in the roof); the mid-century's flat roof open under
     * deep eaves, no parapet (home_open_flat) */
    /* (HM5n2c: and the triple-decker's three storeys under a knee wall: its pediment's level cornice over the top windows) */
    if ((m->storeys == 1 || c->g->style == HS_TRIPLEDECKER) && c->knee > 0.0f && m->roof != HR_FLAT) m->eaves += c->knee;
    /* (HM10b2a: a design's flat roof on the old wall plate; the drum's (3) a low upstand under a rail, not a parapet wall) */
    else if (c->g->style == HS_TRIPLEDECKER && c->design && m->roof == HR_FLAT) {
        m->eaves += c->knee;
        /* (HM10b2b: and the buttresses' (4) and the tower's (6): a slab's edge and a rail, no parapet wall; the cornice slab's (5)
         * a parapet, the cornice's top) */
        m->low = (uint8_t)(c->design == 3 || c->design == 4 || c->design == 6);
    }
    if (m->roof == HR_FLAT && c->g->style == HS_MIDCENTURY) { m->parapet = 0; m->overhang = c->eave; }
    /* (HM10b4a2: the craftsman's design 6's open under its eave slab (home_shell.c: precast, flush at the box's end)) */
    if (m->roof == HR_FLAT && c->g->style == HS_CRAFTSMAN && c->design == 6 && c->level < 2) { m->parapet = 0; m->overhang = CR6_EAVE; }
}

/* A lean-to roof against its parent: rising to the side it touches. */
static void lean_against(HVol *v, const HVol *p, float pitch) {
    v->roof = HR_LEAN;
    v->pitch = pitch;
    v->ridgeX = 0;
    if (fabsf(v->z1 - p->z0) < 0.05f) v->high = HSIDE_N;
    else if (fabsf(v->z0 - p->z1) < 0.05f) v->high = HSIDE_S;
    else if (fabsf(v->x1 - p->x0) < 0.05f) v->high = HSIDE_E;
    else v->high = HSIDE_W;
}

/* --- a unit's front: its door, porch and bay ------------------------------- */

typedef struct Front { float ux0, ux1; int side; } Front;   /* the unit's span of the main's front wall; door side -1 left, 0 centre, 1 right */

/* A full-height bay's top: the brownstone's (HM5e1) flat under the main's cornice; HM5d2: the tenement's under a pyramid cap
 * (home_bay_capped), its walls carried 0.5-0.9 m past the main's wall plate so the cap stands over the eaves (its sheet's
 * panel 1), the row's choice */
static void full_bay_top(HCtx *c, HVol *b, const HVol *m) {
    b->storeys = m->storeys;
    if (c->bayCap && m->roof != HR_FLAT) {
        b->roof = HR_HIP;
        b->ridgeX = 1;
        b->pitch = c->capPitch;
        b->overhang = 0.12f;
        b->eaves = m->eaves + c->capRise;
    } else {
        set_flat(b);
        b->eaves = m->eaves - 0.35f;
        /* HM5n2c: its top under the kit's cornice, which runs on over it unbroken: the brownstone's and a flat triple-decker's
         * bracketed cornice (its foot BCORNICE_DROP under the wall plate), a gabled triple-decker's pediment's level one */
        if (c->level < 2 && (c->g->style == HS_ROWHOUSE || c->g->style == HS_TRIPLEDECKER) && !c->design) {   /* (HM10b2a: a design's roof has none) */
            const float foot = m->roof == HR_FLAT ? m->eaves - BCORNICE_DROP : home_cornice_top(m) - PED_CORNICE_H;
            b->eaves = fminf(b->eaves, foot - 0.05f - 0.25f);
        }
        /* HM10b2a: the concrete front's (the triple-decker's panel 2): the bay carried up as a block to the parapet's coping */
        /* (HM10b2b: and the buttresses' (panel 4), its top a cast cap at the roof's rail) */
        if (c->g->style == HS_TRIPLEDECKER && (c->design == 2 || c->design == 4) && m->roof == HR_FLAT) b->eaves = m->top - 0.06f - 0.25f;
        /* HM10b2b: the cornice slab's (panel 5): under its cornice's foot, the cornice running on over it unbroken */
        if (c->g->style == HS_TRIPLEDECKER && c->design == 5 && m->roof == HR_FLAT) b->eaves = fminf(b->eaves, m->eaves - TD5_CORN_DROP - 0.05f - 0.25f);
    }
    home_vol_top(b);
}

/* HM10b2a: the triple-decker's drum (its sheet's panel 3; the plan's "HM10b2a's design"): 0.45 of the main's front across (the
 * panel's, kept to 0.38-0.52 of it), in the bay's place at the corner across the door from the stack, its middle on the front's
 * line, standing TD_DRUM_OUT past the side wall's line where the side yard holds it (so the main's corner is inside it: no hard
 * corner past it, the glass wrapping on into the side), its cap TD_DRUM_RISE over the main's deck. A wing (the Spanish drum's
 * kind; home_shell.c builds the triple-decker's own). 0 where it does not fit: the house keeps the bay (design 2). */
static float td_drum_d(float W) { return fminf(fmaxf(0.45f * W, 2.6f), fminf(3.8f, 0.52f * W)); }
/* HM10b2b: the buttresses' bay (its sheet's panel 4) TD4_BAY_F of the front, and the inner buttress's face on the stack's side
 * (plumb: the same up the decks), from the stack's corner; the tower's (panel 6) width, and its reach past the far side wall (in from it where the side
 * yard can't spare it) */
static float td4_bay_w(float W) { return fminf(fmaxf(TD4_BAY_F * W, TD4_BAY_MIN), TD4_BAY_MAX); }
static float td4_foot(float W) { return W - TD4_BAY_IN - td4_bay_w(W) - TD4_IN_W; }
static float td6_tower_w(float W) { return fminf(fmaxf(TD6_TOWER_F * W, TD6_TOWER_MIN), TD6_TOWER_MAX); }
static float td6_out(const HCtx *c, int ui, int mi, Front f) {
    const HVol *m = &c->g->vol[mi];
    const HUnit *u = &c->g->unit[ui];
    const float room = f.side > 0 ? m->x0 - u->x0 : u->x1 - m->x1;   /* (the stack at x1 where the door's side is +x) */
    return room - TD6_TOWER_OUT >= c->Y->side + 0.05f ? TD6_TOWER_OUT : -TD6_TOWER_OUT;
}
/* ...the tower itself (a wing, home_shell_td.c builds it) at the far corner, its front flush with the stack's, and the front door
 * moved into its foot at the back of its reveal (its stoop and path follow) */
static int td6_tower_add(HCtx *c, int ui, int mi, Front f, int pi) {
    HGraph *g = c->g;
    const HVol *m = &g->vol[mi];
    HUnit *u = &g->unit[ui];
    if (pi < 0 || u->door < 0) return 0;
    const float W = f.ux1 - f.ux0, tw = td6_tower_w(W), o = td6_out(c, ui, mi, f), pz0 = g->vol[pi].z0;
    const float x0 = f.side > 0 ? f.ux0 - o : f.ux1 + o - tw;
    const int ti = add_vol(g, HV_WING, ui, mi, x0, pz0, x0 + tw, m->z0 + TD6_TOWER_BACK, m->storeys, HR_FLAT);
    if (ti < 0) return 0;
    HVol *v = &g->vol[ti];
    v->kind = HWING_TDTOWER;
    v->parapet = 2;
    v->eaves = g->vol[mi].eaves + TD6_TOWER_RISE - 0.3f;   /* (its top the cap's: home_vol_top's 0.3 for a part's parapet) */
    home_vol_top(v);
    HDoor *d = &g->door[u->door];
    d->vol = (int8_t)ti;
    d->x = x0 + 0.5f * tw;
    d->z = pz0 + TD6_REVEAL;
    blog_printf(c->log, "  tower %.2f m (%.2f of the front), %.2f past the side, cap %.2f; the door in its foot\n", tw, tw / W, o, v->top);
    return 1;
}
static int td_drum_add(HCtx *c, int ui, int mi, Front f, float px0, float pw) {
    HGraph *g = c->g;
    const HVol *m = &g->vol[mi];
    const HUnit *u = &g->unit[ui];
    const float W = m->x1 - m->x0, D = td_drum_d(W), r = 0.5f * D, front = m->z0;
    if (D < 0.38f * W - 1e-3f) { home_repair(g, c->log, "drum", "unit %d: a %.1f m front, no drum", ui, W); return 0; }
    /* the corner across the door's: the stack's at x1 (the door's side +x), so the drum's at x0 */
    const int west = f.side > 0;
    const float room = west ? m->x0 - u->x0 : u->x1 - m->x1;
    const float out = room - TD_DRUM_OUT >= c->Y->side + 0.05f ? TD_DRUM_OUT : 0.0f;
    const float cx = west ? m->x0 + r - out : m->x1 - r + out;
    /* a pier of wall between it and the stack */
    const float gap = west ? px0 - (cx + r) : (cx - r) - (px0 + pw);
    if (gap < 0.2f) { home_repair(g, c->log, "drum", "unit %d: %.2f m between the stack and the drum, no drum", ui, gap); return 0; }
    if (front - r < c->Y->proj + 0.1f) { home_repair(g, c->log, "drum", "unit %d: a %.1f m front yard, no drum", ui, front); return 0; }
    const int di = add_vol(g, HV_WING, ui, mi, cx - r, front - r, cx + r, front + r, m->storeys, HR_FLAT);
    if (di < 0) return 0;
    HVol *v = &g->vol[di];
    v->kind = HWING_DRUM;
    v->parapet = 2;   /* (a habitable flat roof's: its cap and the clerestory under it stand for it) */
    v->eaves = m->eaves + TD_DRUM_RISE - 0.3f;   /* (its top the cap's: home_vol_top's 0.3 for a part's parapet) */
    home_vol_top(v);
    blog_printf(c->log, "  drum %.2f m (%.2f of the front) at the %s corner, %.2f past the side, cap %.2f\n", D, D / W, west ? "west" : "east", out, v->top);
    (void)f;
    return 1;
}

/* HM5d2: a tenement close's two bays (its sheet's panel 1), full height, in the front's window columns (five a close,
 * home_bay_count) either side of its door's, or (the row's choice) at the party walls, a pair with the next close's across
 * the wall. Each takes what its column leaves between the windows beside it (the shell's margin round them), the door's
 * reveal and 0.35 m off a party wall, canted from its front light as front_features' bay is, else square. */
static void pair_bays(HCtx *c, int ui, int mi, Front f, float px0, float pw) {
    HGraph *g = c->g;
    const float front = g->vol[mi].z0, W = f.ux1 - f.ux0;
    const int nb = home_bay_count(g->style, W, 0);
    if (nb < 5) return;
    const float bw = W / (float)nb;
    HFinish fin;
    home_finish(g, ui, &fin);
    const float half = 0.5f * fminf(fin.winW, bw - 0.6f) + 0.12f + 0.06f;   /* a neighbouring column's window and its margin */
    float proj = fminf(rng_range(&c->r5, 0.6f, 0.8f), front - c->Y->proj);
    const float face0 = rng_range(&c->r5, CANT_FACE0, CANT_FACE1), sq = rng_range(&c->r5, 1.8f, 2.6f);
    if (proj < 0.45f) { home_repair(g, c->log, "bay", "unit %d: a %.1f m front yard, no bays", ui, front); return; }
    for (int s = 0; s < 2; ++s) {
        const int col = c->bayOuter ? (s ? nb - 1 : 0) : (s ? nb / 2 + 1 : nb / 2 - 1);
        const float cx = f.ux0 + ((float)col + 0.5f) * bw;
        float lo = col > 0 ? cx - bw + half : f.ux0, hi = col < nb - 1 ? cx + bw - half : f.ux1;
        if (col + 1 == nb / 2) hi = fminf(hi, px0 - 0.3f);
        if (col - 1 == nb / 2) lo = fmaxf(lo, px0 + pw + 0.3f);
        lo = fmaxf(lo, f.ux0 + 0.35f);
        hi = fminf(hi, f.ux1 - 0.35f);
        const float room = hi - lo;
        if (room < 1.8f) { home_repair(g, c->log, "bay", "unit %d: %.1f m in column %d, no bay", ui, room, col); continue; }
        int canted = c->canted;
        float pj = proj, bwid = fminf(sq, room);
        if (canted) {
            float face = face0;
            if (face + 2.0f * pj > room) pj = fmaxf(0.45f, 0.5f * (room - face));
            if (face + 2.0f * pj > room) face = room - 2.0f * pj;
            if (face < CANT_FACE_MIN) {
                canted = 0;
                pj = proj;
                home_repair(g, c->log, "bay", "unit %d: %.1f m in column %d, too narrow for a canted bay: square", ui, room, col);
            } else bwid = face + 2.0f * pj;
        }
        const float bc = fminf(fmaxf(cx, lo + 0.5f * bwid), hi - 0.5f * bwid);
        const int bi = add_vol(g, HV_BAY, ui, mi, bc - 0.5f * bwid, front - pj, bc + 0.5f * bwid, front, 1, HR_LEAN);
        if (bi < 0) return;
        HVol *b = &g->vol[bi];
        b->kind = (uint8_t)(canted ? HBAY_CANTED : HBAY_SQUARE);
        full_bay_top(c, b, &g->vol[mi]);
    }
}

/* An arch's rise over a door or recess w wide springing at `spring` over the floor, under a head at `head`: a half
 * circle where there is room, else a segment as tall as there is (at least a fifth of its span), in cm; 0 no arch. */
static uint8_t arch_rise(float w, float spring, float head) {
    const float rise = fminf(0.5f * w, head - spring);
    return rise < 0.2f * w ? 0 : (uint8_t)fminf(250.0f, rise * 100.0f + 0.5f);
}

/* HM5n2b1: a colonial portico's entablature's foot over the floor: over the door (and its transom), and over the ground
 * floor's windows' heads and lintels beside it, so its returns pass over them and their shutters */
static float portico_head(const HGraph *g, const HStyleDef *S, int lights) {
    return fmaxf(S->doorH + (lights ? 0.06f + DOOR_TRANSOM : 0.0f) + 0.06f, home_win_head(g) + 0.3f);
}

static void front_features(HCtx *c, int ui, int mi, Front f) {
    HGraph *g = c->g;
    HUnit *u = &g->unit[ui];
    const HVol *m = &g->vol[mi];
    const float front = m->z0, W = f.ux1 - f.ux0;
    float dw = c->S->parapet ? 1.1f : rng_range(&c->r, 1.0f, 1.1f);
    if (c->S->doorW0 > 0.0f) dw = fminf(rng_range(&c->r5, c->S->doorW0, c->S->doorW1), W - 1.0f);   /* a style's wide doors (double leaves) */
    if (dw < 1.0f) dw = 1.0f;
    /* HM5n2c: the brownstone's pair of arched doors under a fanlight on most units (its sheet's panel 1: the kit's, its springing
     * DOOR_ARCH2 of its width, a half circle over it), its crown under the storey's head */
    int arch2 = 0;
    if (g->style == HS_ROWHOUSE && c->level < 2 && chance(&c->r6, 0.6f)) {
        const float w = fminf(rng_range(&c->r6, 1.15f, 1.3f), (g->storeyH - 0.35f) / (DOOR_ARCH2 + 0.5f));
        if (w >= 1.1f && w <= W - 1.0f) { arch2 = 1; dw = w; }
    }
    const float margin = rng_range(&c->r, 0.35f, 0.65f) + (g->style == HS_CRAFTSMAN ? 0.9f : 0.0f);   /* (HM5n2a: the craftsman's door off its corner piers, its steps between them) */
    float dx = f.side < 0 ? f.ux0 + margin + 0.5f * dw : f.side > 0 ? f.ux1 - margin - 0.5f * dw : 0.5f * (f.ux0 + f.ux1);
    /* HM10b3b2: the arch's (the colonial's design 5): the double door in the middle of the front, its transom up to the box's
     * foot across the opening; no porch (the frame's reveal shelters it: home_door_insert), no bay */
    if (g->style == HS_BUILDERCOLONIAL && c->design == 5 && c->level < 2) {
        if (g->ndoor >= HG_MAX_DOOR) return;
        HDoor *d = &g->door[g->ndoor];
        memset(d, 0, sizeof(*d));
        d->unit = (int8_t)ui; d->vol = (int8_t)mi; d->path = -1; d->side = HSIDE_S;
        d->x = 0.5f * (f.ux0 + f.ux1); d->z = front; d->width = COL5_DOOR_W; d->height = g->storeyH - COL5_BOX_DOWN;
        u->door = (int8_t)g->ndoor++;
        return;
    }
    /* HM10b3b3: the pylons' (the colonial's design 6): the door under the lean-to in the middle between the door's pylon's beam
     * and the tower (home_col6_door: about 0.71 of the front from its far end); no porch (the lean-to shelters it:
     * home_door_insert), no bay; the terrace and its steps the porch's (home_shell_ins.c add_col6) */
    if (g->style == HS_BUILDERCOLONIAL && c->design == 6 && c->level < 2) {
        if (g->ndoor >= HG_MAX_DOOR) return;
        const HVol *mv = &g->vol[mi];
        const float o = c->tside > 0 ? 1.0f : -1.0f, xf = o > 0.0f ? mv->x0 : mv->x1;
        HDoor *d = &g->door[g->ndoor];
        memset(d, 0, sizeof(*d));
        d->unit = (int8_t)ui; d->vol = (int8_t)mi; d->path = -1; d->side = HSIDE_S;
        d->x = xf + o * home_col6_door(mv->x1 - mv->x0); d->z = front; d->width = dw; d->height = c->S->doorH > 0.0f ? c->S->doorH : 2.1f;
        u->door = (int8_t)g->ndoor++;
        return;
    }
    /* the porch: the row's kind, an owner's own one time in seven */
    int kind = c->porch;
    if (c->level < 2 && chance(&c->r, 0.14f)) kind = wpick(&c->r, c->S->porch, HP_COUNT);
    if (c->level >= 2) kind = HP_CANOPY;
    /* a front on the street line has no yard for a porch: its door stands in a reveal (HM5e1) */
    if (c->S->street) kind = HP_RECESSED;
    /* the row's ground floor (HM5e1): a five-foot way or pilotis, the door at its back */
    const int ground = c->level < 2 ? c->ground : -1;
    if (ground >= 0) kind = ground;
    float pw, pd;
    switch (kind) {
    case HP_CANOPY:   pw = dw + rng_range(&c->r, 0.4f, 0.8f); pd = rng_range(&c->r, 0.8f, 1.1f); break;
    case HP_RECESSED: pw = dw + rng_range(&c->r, 0.2f, 0.5f); pd = rng_range(&c->r, 0.9f, 1.5f); break;
    case HP_VERANDA:  pw = W * rng_range(&c->r, 0.7f, 0.95f); pd = rng_range(&c->r, 1.8f, 2.5f); break;
    case HP_ENCLOSED: pw = dw + rng_range(&c->r, 0.8f, 1.4f); pd = rng_range(&c->r, 1.2f, 1.8f); break;
    case HP_ARCADE: case HP_PILOTIS: pw = W; pd = c->groundD; break;
    default:          pw = dw + rng_range(&c->r, 0.8f, 1.6f); pd = rng_range(&c->r, 1.2f, 2.0f); break;
    }
    /* HM5n2a: the craftsman's veranda across the whole front on most (its sheet's panel 1), deep */
    if (kind == HP_VERANDA && g->style == HS_CRAFTSMAN) {
        pw = chance(&c->r6, 0.85f) ? W : W * rng_range(&c->r6, 0.6f, 0.8f);
        pd = rng_range(&c->r6, 2.0f, 2.5f);
    }
    /* HM10b4a1: the craftsman's design 2's veranda across the whole front, the gable's and the block's (its sheet's panel 2: the
     * box out over its roof), under its lean-to */
    const int cr2 = g->style == HS_CRAFTSMAN && c->design == 2 && c->level < 2;
    if (cr2) { kind = HP_VERANDA; pw = W; pd = rng_range(&c->r6, CR2_YARD, 2.5f); }
    /* HM10b4a2: design 6's across the whole front, deep (its box out over it to its front), its lean-to stopped at the box (the
     * shell's roof_of) */
    const int cr6 = g->style == HS_CRAFTSMAN && c->design == 6 && c->level < 2;
    if (cr6) { kind = HP_VERANDA; pw = W; pd = rng_range(&c->r6, CR6_VER0, CR6_VER1); }
    /* HM10b4b: design 3's from the far end to the strut's plinth by the block (below), deep, under the section (the shell's) */
    const int cr3 = g->style == HS_CRAFTSMAN && c->design == 3 && c->level < 2;
    if (cr3) { kind = HP_VERANDA; pw = W; pd = rng_range(&c->r6, CR3_VER0, CR3_VER1); }
    /* HM10b4b: design 4's across the whole front and CR4_PAST past its end wall at the dormer's end (below), deep, flat (its roof
     * the design's beam and slabs: the shell's) */
    const int cr4 = g->style == HS_CRAFTSMAN && c->design == 4 && c->level < 2;
    if (cr4) { kind = HP_VERANDA; pw = W; pd = rng_range(&c->r6, CR4_VER0, CR4_VER1); }
    /* (and design 5's from the far end to the bay, CR5_VER deep, under the main's roof carried down over it (the shell's)) */
    const int cr5 = g->style == HS_CRAFTSMAN && c->design == 5 && c->level < 2;
    if (cr5) { kind = HP_VERANDA; pw = W; pd = CR5_VER; }
    /* (snag 2026-12-01: a craftsman's open gabled porch wide enough for its rubble piers, the steps' cheek walls and steps
     * between them, CRAFT_PORCH_W: drawn as a plain porch's 1.8-2.7 m, its steps came out 0.3 m wide between solid rubble) */
    if (kind == HP_OPEN && g->style == HS_CRAFTSMAN && c->level < 2) pw = fminf(fmaxf(pw, CRAFT_PORCH_W), W);
    /* HM5n2c: the triple-decker's porch stack (its sheet's panels 1, 5): a porch a storey, one over another, from the front's
     * corner on the door's side, leaving the full-height bay its room across the door (home_porch_stack) */
    const int stack = g->style == HS_TRIPLEDECKER && c->level < 2 && m->storeys >= 2;
    if (stack) {
        kind = HP_VERANDA;
        pw = fmaxf(2.4f, fminf(rng_range(&c->r6, 2.6f, 3.8f), W - 3.2f));
        pd = rng_range(&c->r6, 1.8f, 2.2f);
        /* (HM10b2a: the drum's design (its sheet's panel 3) leaves the drum its 0.45 of the front and a pier of wall between) */
        if (c->design == 3) pw = fmaxf(2.4f, fminf(pw, W - td_drum_d(W) + TD_DRUM_OUT - 0.3f));
        /* (HM10b2b: the buttresses' (4): from its corner to the inner buttress, 0.1 m into it; where the ground deck between
         * the buttresses can't hold the stair, design 2) */
        if (c->design == 4) {
            if (td4_foot(W) - 0.1f - fminf(1.6f, dw + 0.5f) < TD4_OUT_IN + 0.1f) {
                home_repair(g, c->log, "design", "unit %d: a %.1f m front, no room for the buttresses' stair: design 2", ui, W);
                c->design = 2; u->design = 2;
                g->vol[mi].low = 0;
                home_vol_top(&g->vol[mi]);
            } else pw = td4_foot(W) + 0.1f;
        }
        /* (the tower's (6): from its corner to the tower at the far corner) */
        if (c->design == 6) pw = W - td6_tower_w(W) + td6_out(c, ui, mi, f);
    }
    /* HM5n2b1: the builder's colonial's doorway (its sheet's panel 1): a sidelight each side and a transom over them on most;
     * its portico as wide as the windows beside the door leave it, on paired round columns where that holds them (single
     * ones else; without the lights, then a flat hood, where it doesn't); 1.2-1.8 m deep */
    uint8_t lights = 0;
    if (g->style == HS_BUILDERCOLONIAL && c->level < 2 && (kind == HP_OPEN || kind == HP_CANOPY)) {
        lights = (uint8_t)chance(&c->r6, 0.6f);
        const float pdraw = rng_range(&c->r6, 1.2f, 1.8f);
        if (kind == HP_OPEN) {
            /* the windows either side: the front's columns but the door's */
            HFinish fin;
            home_finish(g, ui, &fin);
            const int nb = home_bay_count(g->style, W, 0);
            const float bw = W / (float)nb, ww = fminf(fin.winW, bw - 0.6f);
            float half = fminf(dx - f.ux0, f.ux1 - dx) - 0.1f;
            for (int b = 0; b < nb; ++b) {
                const float cb = f.ux0 + ((float)b + 0.5f) * bw;
                if (fabsf(cb - dx) < 0.5f * bw) continue;
                half = fminf(half, fabsf(cb - dx) - 0.5f * ww - 0.12f - 0.15f);
            }
            /* (and no wider than its pediment at 20 degrees keeps its apex under the middle upper window: see below) */
            float hmax = half;
            for (int pass = 0; pass < 2; ++pass) {
                const float span = dw + (lights ? 2.0f * (DOOR_LIGHT_W + DOOR_LIGHT_GAP) : 0.0f);
                const float ep = g->plinth + portico_head(g, c->S, lights) + PORTICO_S * (PED_HEAD_H + PED_CORNICE_H) + 0.03f;
                hmax = fminf(half, (g->plinth + g->storeyH + 0.85f - 0.15f - ep) / 0.364f);
                pw = span + PORTICO_PAIR <= 2.0f * hmax ? span + PORTICO_PAIR : span + PORTICO_ONE;   /* paired columns, else single */
                if (pw <= 2.0f * hmax || !lights) break;
                lights = 0;
            }
            if (pw > 2.0f * hmax) kind = HP_CANOPY;
            else pd = pdraw;
        }
        if (kind == HP_CANOPY) lights = 0;   /* (a plain door under a flat hood: the kit's hood spans no lights) */
    }
    /* a street-line front's door reveal: shallower (0.3-0.7 m) */
    if (c->S->street && kind == HP_RECESSED) { pd = rng_range(&c->r5, 0.3f, 0.7f); pw = dw + rng_range(&c->r5, 0.25f, 0.5f); }
    /* HM5b2b: a pointed door's reveal hugs it (its carved surround, the reveal's width stretched, needs the front's room) */
    if (home_pointed(g) && kind == HP_RECESSED) pw = dw + 0.5f * (pw - dw);
    /* HM5b2c: as a round one's, under the stone surround (the villa's: its reveals the deep ones of a yard style) */
    if (home_round_kit(g) && kind == HP_RECESSED) pw = dw + 0.5f * (pw - dw);
    /* HM5n2b2: the Spanish's arcade (its sheet's panels 1, 5): 0.55-0.85 of the front on the door's side, projecting 1.8-2.4 m
     * under its own lean-to, or a loggia as wide carved as deep behind the front wall (a recessed porch on the loggia rows); a
     * front too narrow for a loggia keeps its arched door in a deep reveal */
    int loggia = 0, arcade = 0;
    float aw = 0.0f, deep = 0.0f;
    if (g->style == HS_SPANISH && c->level < 2 && (kind == HP_VERANDA || (kind == HP_RECESSED && c->loggia))) {
        const float frac = rng_range(&c->r6, 0.55f, 0.85f);
        deep = rng_range(&c->r6, 1.8f, 2.4f);
        aw = fminf(W - 0.7f, fmaxf(LOGGIA_MIN + 0.2f, frac * W));
        if (kind == HP_VERANDA) { pw = fminf(aw, W); pd = deep; arcade = 1; }
        else if (aw >= LOGGIA_MIN) { pw = aw; pd = deep - 0.1f; loggia = arcade = 1; }
    }
    /* a small front yard (HM2b): the porch the yard has room for, else a canopy over the door */
    /* (HM5n2a: a craftsman's deck leaves its steps' run in front of it) */
    /* (HM5n2b2: so does a Spanish arcade's) */
    /* (HM5n2c: so does a triple-decker's stack) */
    const float room = front - c->Y->proj - (g->style == HS_CRAFTSMAN || (g->style == HS_SPANISH && arcade) || stack ? 0.28f * fmaxf(0.0f, ceilf(g->plinth / 0.18f) - 1.0f) : 0.0f);
    if (!home_porch_recessed(kind) && kind != HP_CANOPY && pd > room) {
        /* (HM5b2b: the bungalow's veranda, its sheet's panel 1, kept on a narrower deck in South Asia's shallow yards) */
        const float least = kind == HP_VERANDA ? (g->style == HS_BUNGALOW ? 1.1f : 1.5f) : 1.2f;
        if (room >= least) pd = room;
        /* (HM5n2b2: a Spanish arcade the yard can't hold carved into the front as a loggia, else its arched door in a reveal) */
        else if (g->style == HS_SPANISH && c->level < 2) {
            kind = HP_RECESSED;
            if (arcade && aw >= LOGGIA_MIN) { pw = aw; pd = deep - 0.1f; loggia = 1; }
            else { pw = dw + rng_range(&c->r6, 0.25f, 0.4f); pd = rng_range(&c->r6, 0.9f, 1.3f); arcade = 0; }
        }
        else { kind = HP_CANOPY; pw = dw + rng_range(&c->r, 0.4f, 0.8f); pd = rng_range(&c->r, 0.8f, 1.1f); }
    }
    if (kind == HP_CANOPY && pd > room) pd = fmaxf(0.6f, room);
    if (kind != HP_OPEN) lights = 0;   /* (HM5n2b1: the lights under a portico alone) */
    if (pw > W) pw = W;
    float px0 = kind == HP_VERANDA ? 0.5f * (f.ux0 + f.ux1) - 0.5f * pw : dx - 0.5f * pw;
    /* (HM5n2b2: the Spanish arcade on the door's side of the front, its door behind an arch: below) */
    if (arcade && (kind == HP_VERANDA || kind == HP_RECESSED))
        px0 = f.side < 0 ? f.ux0 + 0.35f : f.side > 0 ? f.ux1 - 0.35f - pw : 0.5f * (f.ux0 + f.ux1) - 0.5f * pw;
    /* (HM5n2c: a triple-decker's stack from the front's corner on the door's side, the door in its middle) */
    if (stack && kind == HP_VERANDA) {
        px0 = f.side > 0 ? f.ux1 - pw : f.ux0;
        dx = px0 + 0.5f * pw;
        /* (HM10b2b: the buttresses' (4): the stair at the ground deck's end by the inner buttress's foot, 0.1 m short of it,
         * the door behind it: the panel's) */
        if (c->design == 4) {
            const float a = td4_foot(W) - 0.1f - 0.5f * fminf(1.6f, dw + 0.5f);
            dx = f.side > 0 ? f.ux1 - a : f.ux0 + a;
        }
    }
    if (kind == HP_ARCADE) {
        /* the colonnade's piers: half a shared one at each party wall, a whole one at a row's end */
        const float pl = f.ux0 > m->x0 + 0.05f ? ARCADE_PIER : 2.0f * ARCADE_PIER, pr = f.ux1 < m->x1 - 0.05f ? ARCADE_PIER : 2.0f * ARCADE_PIER;
        px0 = f.ux0 + pl; pw = W - pl - pr;
    } else if (kind == HP_PILOTIS) px0 = f.ux0;
    if (px0 < f.ux0) px0 = f.ux0;
    if (px0 + pw > f.ux1) px0 = f.ux1 - pw;
    /* (HM10b4a1: design 2's door in the gable's front by the block, CR2_DOOR_IN off its end wall: its panel's) */
    if (cr2) dx = f.side > 0 ? m->x1 - CR2_DOOR_IN - 0.5f * dw : m->x0 + CR2_DOOR_IN + 0.5f * dw;
    /* (HM10b4a2: design 6's under the box, CR6_DOOR_IN in from its inner face (its edge 0.1 m in at least): its mock-up's) */
    if (cr6) {
        const float xi = f.side > 0 ? m->x1 - CR6_BOX_F * (m->x1 - m->x0) : m->x0 + CR6_BOX_F * (m->x1 - m->x0);
        dx = xi + (f.side > 0 ? 1.0f : -1.0f) * fmaxf(CR6_DOOR_IN, 0.5f * dw + 0.1f);
    }
    /* (HM10b4b: design 3's veranda from the far end to CR3_VER_PAST past the block's inner face; its door CR3_DOOR short of the
     * block: the mock-up's) */
    if (cr3) {
        const float o = f.side > 0 ? 1.0f : -1.0f, xb = (o > 0.0f ? m->x1 : m->x0) - o * home_cr3_block_w(m->x1 - m->x0), xv = xb + o * CR3_VER_PAST;
        px0 = o > 0.0f ? m->x0 : xv; pw = o > 0.0f ? xv - m->x0 : m->x1 - xv;
        dx = xb - o * CR3_DOOR;
    }
    /* (HM10b4b: design 4's veranda from the far end to CR4_PAST past the other (the corner pier's); its door CR4_DOOR of the front
     * from the far end: the mock-up's) */
    if (cr4) {
        const float o = f.side > 0 ? 1.0f : -1.0f;
        px0 = o > 0.0f ? m->x0 : m->x0 - CR4_PAST; pw = W + CR4_PAST;
        dx = (o > 0.0f ? m->x0 : m->x1) + o * CR4_DOOR * W;
    }
    /* (HM10b4b: design 5's veranda from the far end to where the bay meets the front (home_cr5_u's xw); its door CR5_DOOR of the
     * front from the far end: the mock-up's) */
    if (cr5) {
        const float o = f.side > 0 ? 1.0f : -1.0f, br = CR5_BAY_R, out = CR5_BAY_OUT;
        const float dz = fminf(br - 0.05f, fmaxf(0.0f, CR5_VER + CR5_ROOF_PAST - (CR5_OV + br - out)));
        const float xw = (o > 0.0f ? m->x1 : m->x0) - o * (br - out) - o * sqrtf(br * br - dz * dz);
        px0 = o > 0.0f ? m->x0 : xw; pw = o > 0.0f ? xw - m->x0 : m->x1 - xw;
        dx = (o > 0.0f ? m->x0 : m->x1) + o * CR5_DOOR * W;
    }
    if (kind == HP_VERANDA && (dx - 0.5f * dw < px0 || dx + 0.5f * dw > px0 + pw)) dx = px0 + 0.5f * pw;   /* the door under its veranda */
    if (home_porch_recessed(kind) && (dx - 0.5f * dw < px0 + 0.1f || dx + 0.5f * dw > px0 + pw - 0.1f)) dx = px0 + 0.5f * pw;   /* within its reveal */
    const int recessed = home_porch_recessed(kind);
    const float pz0 = recessed ? front : front - pd, pz1 = recessed ? front + pd : front;
    const int pi = add_vol(g, HV_PORCH, ui, mi, px0, pz0, px0 + pw, pz1, 1, HR_LEAN);
    if (pi < 0) return;
    HVol *p = &g->vol[pi];
    p->kind = (uint8_t)kind;
    /* an arched door (HM5e1: the courtyard house's, the villa's, the colonial's): it springs at about 2 m, its reveal's
     * arch over it, both under the storey's head */
    float spring = 2.1f;
    uint8_t doorArch = 0;
    if (c->arched && kind == HP_RECESSED && !loggia) {
        spring = rng_range(&c->r5, 1.95f, 2.2f);
        const float head = g->storeyH - 0.3f;
        if (home_arch_kind(g)) {
            /* HM5b2b: the Middle East's pointed arches, the kit's shape stretched to them (POINT_RISE): the door's rise is its
             * springing's share, the reveal's the share of its springing over the reveal's own foot (a street front's at the
             * pavement, the plinth under the door); both crowns under the storey's head */
            const float foot = c->S->street ? g->plinth : 0.0f;
            /* (HM5b2c: the villa's and the colonial's round arches likewise, the kit's half circle stretched: ROUND_RISE) */
            const float RISE = home_pointed(g) ? POINT_RISE : ROUND_RISE;
            spring = fminf(spring, (head - RISE * foot) / (1.0f + RISE));
            if (spring >= 1.7f) {
                p->arch = (uint8_t)(RISE * (spring + foot) * 100.0f + 0.5f);
                doorArch = (uint8_t)(RISE * spring * 100.0f + 0.5f);
            } else spring = 2.1f;
        } else {
            p->arch = arch_rise(pw, spring, head);
            doorArch = p->arch ? arch_rise(dw, spring, head - 0.08f) : 0;
            if (!doorArch) p->arch = 0;
            if (!p->arch) spring = 2.1f;
        }
    }
    if (kind == HP_ARCADE) { set_flat(p); p->eaves = g->plinth + g->storeyH - 0.35f; }
    else if (kind == HP_PILOTIS) { set_flat(p); p->eaves = g->plinth + g->storeyH - 0.25f; }
    else if (recessed) {
        set_flat(p);
        p->eaves = p->arch ? g->plinth + spring + 0.01f * p->arch : g->plinth + g->storeyH - 0.3f;
        /* HM5b2c: the colonial's square doorway just over its tall door, its stucco crest on the wall over it (panels 2, 4) */
        if (!p->arch && g->style == HS_COLONIAL) p->eaves = fminf(p->eaves, g->plinth + c->S->doorH + 0.12f);
    }
    else if (g->style == HS_BUNGALOW && m->roof == HR_FLAT && kind != HP_CANOPY) {
        /* HM5b2b: the Art Deco bungalow's (its sheet's panel 5): the veranda flat under its own slab, below the main's
         * parapet (the draw the lean-to's eaves take, so the row's stream runs on as before) */
        set_flat(p);
        p->eaves = fminf(g->plinth + rng_range(&c->r, 2.3f, 2.6f) + 0.3f, m->eaves - 0.35f);
    }
    else if (stack && kind == HP_VERANDA) {
        /* HM5n2c: the stack's storeys the main's, flat on top: its top the pediment's level cornice's on a gabled front (the
         * entablature carried round it), the bracketed cornice's foot on a flat one */
        set_flat(p);
        p->storeys = m->storeys;
        p->eaves = (m->roof == HR_FLAT ? m->eaves - BCORNICE_DROP : home_cornice_top(m)) - STACK_ROOF;
        /* (HM10b2a: a design's flat roof has no cornice: the stack's roof just under the main's deck, its top 5 cm under it) */
        if (c->design) p->eaves = m->eaves - 0.05f - STACK_ROOF;
        /* (HM10b2b: the cornice slab's (5) under its cornice's foot, lower again: the panel's) */
        if (c->design == 5) p->eaves = m->eaves - TD5_CORN_DROP - TD5_STACK_GAP - STACK_ROOF;
        /* (the buttresses' (4): the outer one's reach past the side wall, what the side yard spares) */
        if (c->design == 4) {
            const float room = f.side > 0 ? u->x1 - m->x1 : m->x0 - u->x0;
            p->butt = (uint8_t)(100.0f * fminf(TD4_OUT_MAX, fmaxf(0.0f, room - c->Y->side - 0.05f)) + 0.5f);
        }
    }
    else if (kind == HP_OPEN) {
        p->roof = HR_GABLE; p->ridgeX = 0; p->pitch = fmaxf(c->pitch, c->S->minPitch); p->eaves = g->plinth + rng_range(&c->r, 2.3f, 2.6f);
        /* HM5n2b1: the colonial's portico (its sheet's panel 1): its entablature over the door and its transom, a low pediment
         * (20-23 degrees) on it, the apex 0.15 m under the middle upper window's sill (flattened to fit) */
        if (g->style == HS_BUILDERCOLONIAL && c->level < 2) {
            p->eaves = g->plinth + portico_head(g, c->S, lights) + PORTICO_S * (PED_HEAD_H + PED_CORNICE_H) + 0.03f;
            const float sill = g->plinth + g->storeyH + 0.85f, hw = 0.5f * pw;
            float tp = tanf(rng_range(&c->r6, 20.0f, 23.0f) * 0.0174532925f);
            if (p->eaves + tp * hw > sill - 0.15f) tp = (sill - 0.15f - p->eaves) / hw;
            p->pitch = fmaxf(c->S->minPitch, atanf(fmaxf(tp, 0.0f)) * 57.29578f);
        }
    }
    else {
        lean_against(p, &g->vol[mi], fmaxf(c->S->minPitch, c->pitch - 5.0f));
        p->eaves = g->plinth + (kind == HP_CANOPY ? 2.45f : rng_range(&c->r, 2.3f, 2.6f));
        /* HM5n2a: the craftsman's veranda (its sheet's panels 1, 4): under a low lean-to across the front, or a low front gable
         * of its own before the main's (run back into its gable wall), its eaves a beam's height over the piers' columns */
        if (kind == HP_VERANDA && g->style == HS_CRAFTSMAN && c->level < 2) {
            if (c->porchGable && m->roof == HR_GABLE && !m->ridgeX) {
                p->roof = HR_GABLE;
                p->ridgeX = 0;
                p->pitch = rng_range(&c->r6, 18.0f, 24.0f);
                p->eaves = g->plinth + rng_range(&c->r6, 2.6f, 2.75f);   /* (its side eaves clear the windows' heads behind it) */
            } else {
                p->pitch = rng_range(&c->r6, 15.0f, 20.0f);
                p->eaves = g->plinth + rng_range(&c->r6, 2.35f, 2.5f);
                /* (HM10b4a2: design 6's at the style's least, the mock-up's low roof, its beam at the mock-up's 2.45 m) */
                if (cr6) { p->pitch = c->S->minPitch; p->eaves = g->plinth + 2.45f; }
                /* (HM10b4b: design 3's not drawn (its section is): its columns to the fascia's foot, its top the section's) */
                if (cr3) { p->pitch = c->S->minPitch; p->eaves = g->plinth + CR3_SEC_Y0; }
                /* (HM10b4b: design 4's flat at the beam's foot, its columns to it: the beam over the eaves (the shell's)) */
                if (cr4) { p->roof = HR_FLAT; p->pitch = 0.0f; p->eaves = m->eaves + CR4_BEAM_UP - CR4_BEAM_H; }
                /* (and design 5's at the beam's foot under the soffit: the main's roof over it (the shell's)) */
                if (cr5) { p->roof = HR_FLAT; p->pitch = 0.0f; p->eaves = g->plinth + CR5_SOFFIT - CR5_BEAM; }
            }
        }
        /* HM5n2b2: a Spanish arcade's own lean-to (its sheet's panel 1), barrel tile at 14-18 degrees, its eaves a frieze over the
         * arches, its top under the main's eaves */
        if (kind == HP_VERANDA && arcade) {
            p->pitch = rng_range(&c->r6, 14.0f, 18.0f);
            p->eaves = fminf(g->plinth + rng_range(&c->r6, 2.9f, 3.2f), m->eaves - 0.06f - tanf(p->pitch * 0.0174532925f) * (p->z1 - p->z0));
        }
    }
    if (kind == HP_CANOPY) p->y0 = g->plinth + 2.25f;   /* on brackets over the door: supported_by its wall */
    /* HM5n2c: over a brownstone's arched doors (the kit's entrance hood on its consoles stands for it), clear of the crown */
    if (kind == HP_CANOPY && arch2) {
        p->y0 = g->plinth + dw * (DOOR_ARCH2 + 0.5f) + 0.08f;
        p->eaves = p->y0 + 0.2f;
    }
    home_vol_top(p);
    /* HM5n2b2: a Spanish arcade's door behind the arch nearest the unit's middle, arched (the kit's studded leaves) under the
     * loggia's ceiling or the lean-to's soffit at the wall */
    if (arcade) {
        HArcade a;
        if (home_arcade(g, p, &a)) {
            const float um = 0.5f * (f.ux0 + f.ux1);
            float best = home_arch_mid(&a, 0);
            for (int k = 1; k < a.n; ++k) if (fabsf(home_arch_mid(&a, k) - um) < fabsf(best - um)) best = home_arch_mid(&a, k);
            dx = best;
            const float head = fminf(g->storeyH - 0.3f, (kind == HP_RECESSED ? p->eaves - 0.1f : p->top - 0.35f) - g->plinth);
            spring = fminf(2.05f, head / (1.0f + ROUND_RISE));
            if (spring >= 1.7f) doorArch = (uint8_t)(ROUND_RISE * spring * 100.0f + 0.5f);
            else spring = 2.1f;
        }
    }
    /* the door, in the main's front wall (at the back of a recessed porch) */
    if (g->ndoor < HG_MAX_DOOR) {
        HDoor *d = &g->door[g->ndoor];
        memset(d, 0, sizeof(*d));
        d->unit = (int8_t)ui; d->vol = (int8_t)mi; d->path = -1; d->side = HSIDE_S;
        d->x = dx; d->z = pz1; d->width = dw; d->height = doorArch ? spring : c->S->doorH > 0.0f ? c->S->doorH : 2.1f; d->arch = doorArch;
        d->lights = lights;
        /* HM5n2c: the brownstone's arched pair: springing DOOR_ARCH2 of its width, a half circle over it (the kit's proportions) */
        if (arch2) { d->height = DOOR_ARCH2 * dw; d->arch = (uint8_t)(50.0f * dw + 0.5f); }
        u->door = (int8_t)g->ndoor++;
    }
    /* a shop front (HM5e1): in the ground storey beside the door, at the back of a five-foot way, or in the front wall
     * clear of the door's reveal */
    if (c->level < 2 && kind != HP_PILOTIS && chance(&c->r5, c->S->shop)) {
        const int arcade = kind == HP_ARCADE;
        const float a0 = arcade ? px0 + 0.3f : f.ux0 + 0.35f, a1 = arcade ? px0 + pw - 0.3f : f.ux1 - 0.35f;
        const float dl = arcade ? dx - 0.5f * dw - 0.3f : fminf(dx - 0.5f * dw, px0) - 0.3f;    /* the door's (or its reveal's) edges */
        const float dr = arcade ? dx + 0.5f * dw + 0.3f : fmaxf(dx + 0.5f * dw, px0 + pw) + 0.3f;
        const float s0 = a1 - dr >= dl - a0 ? dr : a0, s1 = a1 - dr >= dl - a0 ? a1 : dl;
        if (s1 - s0 >= 1.8f) { u->shopX0 = s0; u->shopX1 = s1; }
        else home_repair(g, c->log, "shop", "unit %d: %.1f m beside its door, no shop front", ui, s1 - s0);
    }
    /* the bay, on the other side of the door */
    if (!c->bay || c->level >= 2 || (kind == HP_VERANDA && !stack) || ground >= 0 || u->shopX1 > u->shopX0) return;
    /* HM10b2a: the drum's design (the triple-decker's panel 3) in the bay's place; where it does not fit, design 2 and the bay */
    if (stack && c->design == 3) {
        if (td_drum_add(c, ui, mi, f, px0, pw)) return;
        c->design = 2; u->design = 2;
        g->vol[mi].low = 0;
        home_vol_top(&g->vol[mi]);
    }
    /* HM10b2b: the tower's design (panel 6) in the bay's place, the door moved into its foot */
    if (stack && c->design == 6 && td6_tower_add(c, ui, mi, f, pi)) return;
    /* HM5d2: a tenement close's two, in pairs about its door */
    if (c->S->bayPair && f.side == 0 && W >= 9.0f) { pair_bays(c, ui, mi, f, px0, pw); return; }
    float b0, b1;
    const int left = f.side > 0 || (f.side == 0 && chance(&c->r, 0.5f));
    if (left) { b0 = f.ux0 + 0.35f; b1 = px0 - 0.4f; }
    else      { b0 = px0 + pw + 0.4f; b1 = f.ux1 - 0.35f; }
    float bw = rng_range(&c->r, 1.8f, 2.7f);
    const float face0 = rng_range(&c->r, CANT_FACE0, CANT_FACE1);
    /* (HM10b2b: the buttresses' (panel 4) at the far corner, TD4_BAY_IN off it, TD4_BAY_F of the front) */
    if (stack && c->design == 4) {
        bw = td4_bay_w(W);
        if (px0 > f.ux0 + 0.01f) { b0 = f.ux0 + TD4_BAY_IN; b1 = b0 + bw; }
        else { b1 = f.ux1 - TD4_BAY_IN; b0 = b1 - bw; }
    }
    if (b1 - b0 < 1.8f) { home_repair(g, c->log, "bay", "unit %d: no room beside its door (%.1f m), no bay", ui, b1 - b0); return; }
    if (bw > b1 - b0) bw = b1 - b0;
    const float bc = 0.5f * (b0 + b1);
    float proj = fminf(rng_range(&c->r, 0.6f, 0.9f), front - c->Y->proj);
    if (proj < 0.45f) { home_repair(g, c->log, "bay", "unit %d: a %.1f m front yard, no bay", ui, front); return; }
    /* a canted bay is set out from its front light (CANT_FACE0-1), its sides at 45 degrees as deep as it projects:
     * where the room beside the door can't hold that, it projects less, then narrows its light to CANT_FACE_MIN,
     * and below that it is built square (the user, 2026-11-17: they came to a point) */
    int canted = c->canted;
    if (canted) {
        const float room = b1 - b0;
        float face = face0;
        if (face + 2.0f * proj > room) proj = fmaxf(0.45f, 0.5f * (room - face));
        if (face + 2.0f * proj > room) face = room - 2.0f * proj;
        if (face < CANT_FACE_MIN) {
            canted = 0;
            home_repair(g, c->log, "bay", "unit %d: %.1f m beside its door, too narrow for a canted bay: square", ui, room);
        } else bw = face + 2.0f * proj;
    }
    const int bi = add_vol(g, HV_BAY, ui, mi, bc - 0.5f * bw, front - proj, bc + 0.5f * bw, front, 1, HR_LEAN);
    if (bi < 0) return;
    HVol *b = &g->vol[bi];
    b->kind = (uint8_t)(canted ? HBAY_CANTED : HBAY_SQUARE);
    if (c->S->bayFull && m->storeys >= 2) {
        /* the brownstone's (HM5e1): every storey, its flat top under the main's cornice (HM5d2: a tenement's under its cap) */
        full_bay_top(c, b, m);
        return;
    }
    b->storeys = (uint8_t)(c->bay2 && m->storeys >= 2 ? 2 : 1);
    if (c->bayGable && b->storeys == 2 && m->storeys == 2 && m->roof != HR_FLAT) {
        /* HM5d1: the inter-war sheet's panel 1: a front gable over the two-storey bay, its wall plate the main's, its
         * ridge running back into the main's roof (roof_of), the gable square over the canted bay's corners */
        b->roof = HR_GABLE;
        b->ridgeX = 0;
        b->pitch = fmaxf(c->S->minPitch, c->pitch);
        b->overhang = fminf(c->eave, 0.35f);
        b->eaves = m->eaves;
        home_vol_top(b);
        return;
    }
    lean_against(b, m, fmaxf(c->S->minPitch, c->pitch));
    /* its roof tucked under the main's eaves */
    b->eaves = fminf(g->plinth + b->storeys * g->storeyH - 0.3f, m->eaves - 0.05f - tanf(b->pitch * 0.0174532925f) * proj);
    home_vol_top(b);
}

/* --- the parts behind and beside ------------------------------------------- */

static void add_extension(HCtx *c, int ui, int mi, float x0, float x1) {
    HGraph *g = c->g;
    const HVol *m = &g->vol[mi];
    const float d = fminf(rng_range(&c->r, 2.5f, 5.0f), g->unit[ui].depth - c->Y->rearMin - m->z1);   /* what the rear yard spares */
    const int flat = chance(&c->r, 0.5f);
    if (d < 2.0f) return;
    const int ei = add_vol(g, HV_EXTENSION, ui, mi, x0, m->z1, x1, m->z1 + d, 1, HR_LEAN);
    if (ei < 0) return;
    HVol *e = &g->vol[ei];
    if (flat) { set_flat(e); e->eaves = g->plinth + g->storeyH - 0.15f; }
    else { lean_against(e, m, fmaxf(c->S->minPitch, c->pitch - 5.0f)); e->eaves = g->plinth + 0.85f * g->storeyH; }
    home_vol_top(e);
}

static void add_outrigger(HCtx *c, int ui, int mi, Front f) {
    HGraph *g = c->g;
    const HVol *m = &g->vol[mi];
    float w = rng_range(&c->r, 2.4f, 3.4f);
    const float d = fminf(rng_range(&c->r, 3.0f, 7.0f), g->unit[ui].depth - c->Y->rearMin - m->z1);   /* what the rear yard spares */
    const int lower = chance(&c->r, 0.5f);
    if (w > f.ux1 - f.ux0 - 1.0f) w = f.ux1 - f.ux0 - 1.0f;   /* a side return of a metre at least */
    if (w < 2.0f || d < 2.0f) return;
    /* against the party wall on the door's side: a pair of units' outriggers back to back */
    const float x0 = f.side > 0 ? f.ux1 - w : f.ux0;
    const int oi = add_vol(g, HV_OUTRIGGER, ui, mi, x0, m->z1, x0 + w, m->z1 + d, m->storeys > 1 && lower ? m->storeys - 1 : m->storeys, HR_GABLE);
    if (oi < 0) return;
    HVol *o = &g->vol[oi];
    o->pitch = fmaxf(c->S->minPitch, c->pitch);
    o->overhang = 0.5f * c->eave;
    if (c->roof == HR_FLAT) set_flat(o);
    else if (!c->outrigGable) lean_against(o, m, o->pitch);
    o->eaves = g->plinth + o->storeys * g->storeyH - 0.2f;
    home_vol_top(o);
}

/* A garage wing on the side of the main: set back from its front, a lean-to or flat roof. */
static float col3_garage_set(float depth);
static int add_garage(HCtx *c, int ui, int mi, float x0, float x1) {
    HGraph *g = c->g;
    const HVol *m = &g->vol[mi];
    float set = rng_range(&c->r, 0.5f, 2.0f), d = rng_range(&c->r, 5.5f, 6.5f);
    const int flat = chance(&c->r, 0.4f);
    /* HM10b3a: design 3's behind the stack (the glass room over its drive), what the rear yard spares */
    const int d3 = c->g->style == HS_BUILDERCOLONIAL && c->design == 3 && c->level < 2;
    if (d3) { set = col3_garage_set(m->z1 - m->z0); d = fminf(d, g->unit[ui].depth - c->Y->rearMin - (m->z0 + set)); }
    /* (HM10b3b3: design 6's back behind the tower's pipes down its outer face (its mock-up's 1.8 m)) */
    if (c->g->style == HS_BUILDERCOLONIAL && c->design == 6 && c->level < 2) {
        set = fmaxf(set, 1.3f);
        d = fminf(d, g->unit[ui].depth - c->Y->rearMin - (m->z0 + set));
    }
    const int gi = add_vol(g, HV_WING, ui, mi, x0, m->z0 + set, x1, m->z0 + set + d, 1, HR_LEAN);
    if (gi < 0) return -1;
    HVol *w = &g->vol[gi];
    w->kind = HWING_GARAGE;
    if (flat && !(c->g->style == HS_BUILDERCOLONIAL && c->level < 2)) { set_flat(w); w->eaves = 2.7f; }   /* (HM5n2b1: the colonial's pitched) */
    else { lean_against(w, m, fmaxf(c->S->minPitch, c->pitch - 5.0f)); w->eaves = 2.6f; }
    /* HM5n2a: the mid-century's carport (its sheet's panel 3): open on posts, a thin flat roof out beyond them, under the
     * main's eaves */
    if (c->carport && c->level < 2) {
        w->kind = HWING_CARPORT;
        set_flat(w);
        w->parapet = 0;
        w->overhang = 0.3f;
        w->eaves = fminf(2.65f, m->eaves - 0.35f);
    }
    /* HM5n2b1: the colonial's double garage (its sheet's panel 1): side-gabled, its eaves along the street (the dentil cornice
     * under them), its ridge into the main's side wall; no deeper than it is wide, so the ridge runs along it */
    if (c->g->style == HS_BUILDERCOLONIAL && c->level < 2 && x1 - x0 >= 5.0f) {
        w->z1 = w->z0 + fminf(w->z1 - w->z0, x1 - x0);
        w->roof = HR_GABLE;
        w->ridgeX = 1;
        w->parapet = 0;
        w->pitch = fmaxf(c->S->minPitch, c->pitch - 8.0f);
        w->overhang = 0.3f;
        w->eaves = 3.1f;   /* (its cornice over the door's head) */
        /* (HM10b3a: design 3's sloped front and back alone, its ridge along it run up into the slab over it: its sheet's panel
         * 3, the user at the board's round 3 (a hip's ends left the glass room hovering); its eaves low, under the slab) */
        if (d3) {
            const float top = c->g->plinth + c->g->storeyH - COL3_SLAB + COL3_GARAGE_IN, run = 0.5f * (w->z1 - w->z0);
            w->roof = HR_GABLE;
            w->ridgeX = 1;
            w->eaves = COL3_GARAGE_E;
            w->pitch = fminf(30.0f, fmaxf(COL3_GARAGE_P, atanf((top - w->eaves) / run) * 57.29578f));
        }
    }
    home_vol_top(w);
    return gi;
}

/* HM10b4a2: the craftsman's design 6's annexe (home.h CR6_*; its sheet's panel 6, the lab's mock-up): its garage, two storeys,
 * CR6_ANX_SET behind the main's front back to the main's back (CR6_ANX_D deep at least, what the rear yard allows), its upper
 * floor CR6_ANX_DROP under the house's first and its eaves CR6_ANX_UP over that, front-gabled at CR6_ANX_P */
static int cr6_annexe(HCtx *c, int mi, float x0, float x1) {
    HGraph *g = c->g;
    const HVol *m = &g->vol[mi];
    const float z0 = m->z0 + CR6_ANX_SET, z1 = fminf(g->unit[0].depth - c->Y->rearMin, fmaxf(m->z1, z0 + CR6_ANX_D));
    const int gi = add_vol(g, HV_WING, 0, mi, x0, z0, x1, z1, 2, HR_GABLE);
    if (gi < 0) return -1;
    HVol *w = &g->vol[gi];
    w->kind = HWING_GARAGE;
    w->ridgeX = 0;
    w->parapet = 0;
    w->pitch = CR6_ANX_P;
    w->overhang = CR6_ANX_OV;
    w->eaves = g->plinth + g->storeyH - CR6_ANX_DROP + CR6_ANX_UP;
    home_vol_top(w);
    return gi;
}

/* --- chimneys (section 13.4: on the ridge, at a gable end or on a party wall) ------- */

/* inside: kept within the volume's walls (all but a stack standing outside its gable) */
static void add_chimney(HCtx *c, int vi, int ui, int on, float x, float z, int pots, int inside) {
    HGraph *g = c->g;
    if (g->nchim >= HG_MAX_CHIM) return;
    for (int i = 0; i < g->nchim; ++i)   /* one stack a place: a second where the first stands is not built */
        if (fabsf(g->chim[i].x - x) < 1.6f && fabsf(g->chim[i].z - z) < 1.6f) return;
    const HVol *v = &g->vol[vi];
    HChimney *k = &g->chim[g->nchim++];
    memset(k, 0, sizeof(*k));
    k->vol = (int8_t)vi; k->unit = (int8_t)ui; k->on = (uint8_t)on; k->pots = (uint8_t)pots;
    const float w = rng_range(&c->r, 0.6f, 0.6f + 0.15f * pots), d = rng_range(&c->r, 0.45f, 0.6f);
    k->w = v->ridgeX ? w : d;   /* x extent: along a ridge running in x */
    k->d = v->ridgeX ? d : w;
    if (inside) {
        x = fmaxf(v->x0 + 0.5f * k->w + 0.05f, fminf(v->x1 - 0.5f * k->w - 0.05f, x));
        z = fmaxf(v->z0 + 0.5f * k->d + 0.05f, fminf(v->z1 - 0.5f * k->d - 0.05f, z));
    }
    k->x = x; k->z = z;
    k->top = v->top + rng_range(&c->r, 0.9f, 1.5f);
}

static float ridge_line(const HVol *v) { return v->ridgeX ? 0.5f * (v->z0 + v->z1) : 0.5f * (v->x0 + v->x1); }

/* A detached house's stacks: on its ridge, or at its gable ends (inside the wall, or a stack
 * outside it, the craftsman's). */
static void chimneys_detached(HCtx *c, int mi) {
    const HVol *m = &c->g->vol[mi];
    if (m->roof == HR_FLAT || c->level >= 2) return;
    const float e = c->S->chimney;
    int n = (int)e;
    if (chance(&c->r, e - (float)n)) n++;
    if (n > 2) n = 2;
    const float L0 = m->ridgeX ? m->x0 : m->z0, L1 = m->ridgeX ? m->x1 : m->z1;
    const float half = 0.5f * (m->ridgeX ? m->z1 - m->z0 : m->x1 - m->x0);
    int end = chance(&c->r, 0.5f);
    for (int k = 0; k < n; ++k, end = !end) {
        const float pos = rng_range(&c->r, 0.2f, 0.4f);
        /* (HM5n2b1: the colonial's at its gable ends, clear of its front gable's roof) */
        /* (HM5n2b2: a front-gabled Spanish main's at its back gable, clear of a bell gable on its street one) */
        if (c->g->style == HS_SPANISH && m->roof == HR_GABLE && !m->ridgeX) end = 1;
        if (m->roof == HR_GABLE && (chance(&c->r, 0.6f) || c->g->style == HS_BUILDERCOLONIAL)) {
            /* a craftsman's stack stands outside a side gable */
            const int outside = c->g->style == HS_CRAFTSMAN && m->ridgeX;
            const float out = outside ? 0.3f : -0.35f;
            const float a = end ? L1 + out : L0 - out, r = ridge_line(m);
            add_chimney(c, mi, 0, HC_GABLE, m->ridgeX ? a : r, m->ridgeX ? r : a, 2, !outside);
        } else {
            /* on the ridge: a hip's runs between its hips */
            const float h0 = m->roof == HR_HIP ? L0 + half : L0, h1 = m->roof == HR_HIP ? L1 - half : L1;
            const float a = h1 > h0 ? h0 + (end ? 1.0f - pos : pos) * (h1 - h0) : 0.5f * (L0 + L1), r = ridge_line(m);
            add_chimney(c, mi, 0, HC_RIDGE, m->ridgeX ? a : r, m->ridgeX ? r : a, 2, 1);
        }
    }
}

/* HM5n2a: a chimney mass (HC_MASS), standing on the ground against an outer wall and up past the roof: the mid-century's
 * at its front (its sheet's panel 1: rubble or brick, wide, 0.6 m proud of the wall, beside the window wall at the end away
 * from the door), the craftsman's on a side wall (rubble, a third of the way back, on the side away from a garage) where the
 * side yard has room. False where it has none: the house takes its usual stacks. */
/* A volume's roof over (x, z) (its covering's plane; a flat one's top), and the least top a mass at (x, z) may have: 0.6 m
 * over the roof anywhere within 3 m of it (the usual rule, in place of a stack's over its ridge) */
float home_roof_y(const HVol *v, float x, float z) {
    if (v->roof == HR_FLAT) return v->top;
    const float t = tanf(v->pitch * 0.0174532925f);
    const float ix = fminf(x - v->x0, v->x1 - x), iz = fminf(z - v->z0, v->z1 - z);
    if (ix < 0.0f || iz < 0.0f) return v->eaves;
    float in = v->roof == HR_HIP ? fminf(ix, iz) : v->ridgeX ? iz : ix;
    return fminf(v->top, v->eaves + t * in);
}
float home_mass_top_min(const HVol *v, float x, float z) {
    float y = v->eaves;
    for (int i = 0; i <= 6; ++i)
        for (int j = 0; j <= 6; ++j) y = fmaxf(y, home_roof_y(v, x - 3.0f + i, z - 3.0f + j));
    return y + 0.6f;
}

static int add_mass(HCtx *c, int mi) {
    HGraph *g = c->g;
    if (g->nchim >= HG_MAX_CHIM || c->level >= 2) return 0;
    const HVol *m = &g->vol[mi];
    const HUnit *u = &g->unit[0];
    float x, z, w, d;
    /* (the mid-century's at the end of its front away from the door, the window wall between them) */
    if (g->style == HS_MIDCENTURY) {
        w = rng_range(&c->r6, 1.6f, 2.2f); d = rng_range(&c->r6, 1.0f, 1.3f);
        const HDoor *dr = u->door >= 0 ? &g->door[u->door] : NULL;
        const int right = dr ? dr->x < 0.5f * (m->x0 + m->x1) : chance(&c->r6, 0.5f);
        x = right ? m->x1 - 0.5f * w - rng_range(&c->r6, 0.15f, 0.5f) : m->x0 + 0.5f * w + rng_range(&c->r6, 0.15f, 0.5f);
        z = m->z0 - 0.6f + 0.5f * d;
        /* clear of the porch and the door */
        for (int i = 0; i < g->nvol; ++i) {
            const HVol *v = &g->vol[i];
            if (v->role != HV_PORCH) continue;
            if (x + 0.5f * w > v->x0 - 0.3f && x - 0.5f * w < v->x1 + 0.3f) return 0;
        }
        if (dr && fabsf(dr->x - x) < 0.5f * (w + dr->width) + 0.4f) return 0;
        if (m->z0 - 0.6f < c->Y->proj) return 0;
    } else {
        w = rng_range(&c->r6, 1.0f, 1.3f); d = rng_range(&c->r6, 0.55f, 0.7f);
        int east = chance(&c->r6, 0.5f);
        for (int i = 0; i < g->nvol; ++i)   /* the side away from a garage */
            if (home_car_wing(&g->vol[i])) east = g->vol[i].x1 < m->x0 + 0.1f;
        const float room = east ? u->x1 - m->x1 : m->x0 - u->x0;
        if (room < d + c->Y->side + 0.05f) return 0;
        x = east ? m->x1 + 0.5f * d : m->x0 - 0.5f * d;
        z = m->z0 + rng_range(&c->r6, 0.3f, 0.5f) * (m->z1 - m->z0);
        const float t = w; w = d; d = t;   /* (w along x, d along z) */
    }
    HChimney *k = &g->chim[g->nchim++];
    memset(k, 0, sizeof(*k));
    k->vol = (int8_t)mi; k->unit = 0; k->on = HC_MASS; k->pots = 0;
    k->x = x; k->z = z; k->w = w; k->d = d;
    k->top = home_mass_top_min(m, x, z) + rng_range(&c->r6, 0.2f, 0.6f);
    return 1;
}

/* HM5n2b2: the Spanish's tower in a front corner of main mi (east: its x1 end), the front f narrowed to what it leaves. A bell
 * tower (its sheet's panel 2) 2.6-3.2 m square, 0.3-0.6 m before the front, a belfry over the main's roof where it stands
 * under a hipped cap; a round tower (panel 5) a drum of radius 1.4-1.8 m, its middle on the front's line (a quarter of it
 * past the side wall where the side yard has room), 1.2-1.8 m over the main's eaves and clear of its roof, under a cone. */
static void add_tower(HCtx *c, int mi, int east, Front *f) {
    HGraph *g = c->g;
    const HVol *m = &g->vol[mi];
    const HUnit *u = &g->unit[0];
    const int drum = c->tower == HWING_DRUM;
    const float r = drum ? rng_range(&c->r6, 1.4f, 1.8f) : 0.0f, T = drum ? 2.0f * r : rng_range(&c->r6, 2.6f, 3.2f);
    const float proj = rng_range(&c->r6, 0.3f, 0.6f), lift = rng_range(&c->r6, 1.2f, 1.8f), pitch = rng_range(&c->r6, 26.0f, 32.0f);
    if (m->x1 - m->x0 < T + 4.0f) { home_repair(g, c->log, "tower", "a %.1f m front: no tower", m->x1 - m->x0); return; }
    float x0, z0;
    if (drum) {
        const float out = 0.25f * r, room = east ? u->x1 - m->x1 : m->x0 - u->x0;
        const float o = room - out >= c->Y->side + 0.05f ? out : 0.0f;   /* (into the side yard where it has room) */
        x0 = east ? m->x1 + o - T : m->x0 - o;
        z0 = fmaxf(c->Y->proj + 0.1f, m->z0 + 0.05f - r);
    } else {
        x0 = east ? m->x1 - T : m->x0;
        z0 = fmaxf(c->Y->proj + 0.1f, m->z0 - proj);
    }
    if (z0 + T > m->z1 - 1.0f) return;
    const int ti = add_vol(g, HV_WING, 0, mi, x0, z0, x0 + T, z0 + T, m->storeys, HR_HIP);
    if (ti < 0) return;
    HVol *t = &g->vol[ti];
    t->kind = (uint8_t)c->tower;
    t->ridgeX = 1;
    t->pitch = pitch;
    t->overhang = drum ? 0.3f : 0.35f;
    /* the main's roof over its footprint (inside the main) */
    float rm = m->eaves;
    for (int i = 0; i <= 4; ++i)
        for (int j = 0; j <= 4; ++j) {
            const float x = x0 + T * (float)i / 4.0f, z = z0 + T * (float)j / 4.0f;
            if (x > m->x0 && x < m->x1 && z > m->z0 && z < m->z1) rm = fmaxf(rm, home_roof_y(m, x, z));
        }
    if (drum) t->eaves = fmaxf(fmaxf(m->eaves + lift, rm + 0.6f), m->top + 0.2f);   /* (its cone clear over the main's ridge: panel 5) */
    else {
        /* the belfry's sill 0.3 m over the roof, its arch (home_belfry) and 0.45 m of wall over its crown */
        const float w = fminf(1.3f, fmaxf(0.9f, T - 1.6f));
        t->eaves = fmaxf(rm, m->eaves) + 0.3f + 1.0f + 0.5f * w + 0.45f;
    }
    home_vol_top(t);
    if (drum) t->top = t->eaves - 0.12f + tanf(t->pitch * 0.0174532925f) * (r + t->overhang);   /* (its cone's apex: home_shell.c add_drum) */
    blog_printf(c->log, "  %s %.1f m at the %s corner, eaves %.2f\n", drum ? "round tower" : "bell tower", T, east ? "east" : "west", t->eaves);
    if (east) f->ux1 = fminf(f->ux1, x0 - 0.3f);
    else f->ux0 = fmaxf(f->ux0, x0 + T + 0.3f);
}

/* --- the archetypes --------------------------------------------------------- */

/* A clearance: the region's least and up to 60% over it. */
static float clear_draw(HCtx *c, float min) { return min + rng_range(&c->r, 0.0f, 0.6f * min); }

/* ---------------------------------------------------------------------------
 * HM10b3a: the colonial's design 3's own house (home.h COL3_*; its sheet's panel 3, the user's front, side and top views,
 * the lab's mock-up: pmodel_lab --vig colonial3)
 * ------------------------------------------------------------------------- */

/* the house won't stand on this plot: the owner draws again among 4-6 (the house as built where the harness forces it) */
/* HM10b3b3: an owner sent to 6 while the house is being built for another design: 6's body is its house's (side-gabled, set back,
 * its door beside the tower, its garage), so the level is drawn again for it (home_build_at) */
static void col_late6(HCtx *c) {
    if (c->design == 6 && c->level < 2 && !home_design_forced(c->g->style)) { c->redraw = 7; c->redrawNow = 1; }
}

static int col3_off(HCtx *c, const char *why) {
    HGraph *g = c->g;
    home_repair(g, c->log, "design", "unit 0: %s, no design 3: another", why);
    g->unit[0].design = home_design_forced(g->style) ? 0 : (uint8_t)(4 + (int)(hash_float(hash_combine(g->unit[0].seed, 0x1C2A3u)) * 3.0f) % 3);
    c->design = home_unit_design(g, 0);
    col_late6(c);
    return 0;
}
/* the garage's set-back behind the main's front: just behind the stack's back (the glass room over the drive before it) */
static float col3_garage_set(float depth) { return 0.5f * depth + 0.5f * COL3_STACK_D + 0.2f; }
/* the front gable's section's width on a main W wide */
static float col3_sec_w(float W) { return fminf(fminf(COL3_SEC_MAX, W - COL3_FAR_MIN), fmaxf(COL3_SEC_MIN, COL3_SEC_F * W)); }

/* The ground floor built out COL3_JUT across the main's front under a lean-to rising to the first floor's sills (the
 * section's ground floor in it): the user's "the bottom floor is meant to jut out, a sloped roof toward the porch" */
static int col3_jut(HCtx *c, int mi) {
    HGraph *g = c->g;
    const HVol *m = &g->vol[mi];
    const int ji = add_vol(g, HV_WING, 0, mi, m->x0, m->z0 - COL3_JUT, m->x1, m->z0, 1, HR_LEAN);
    if (ji < 0) return -1;
    HVol *j = &g->vol[ji];
    j->kind = HWING_JUT;
    lean_against(j, &g->vol[mi], COL3_JUT_P);
    j->overhang = 0.25f;
    j->eaves = g->plinth + g->storeyH - 0.05f;
    home_vol_top(j);
    return ji;
}

/* The door in the middle of the section, in the jut's front, under the portico (the house as built's, panel 1's: its paired
 * columns where it is wide enough, else single, its pediment's apex under the section's middle window's sill), no wider than
 * leaves 1.2 m of the section each side of it (the window between it and the stone) */
static void col3_front(HCtx *c, int mi, int ji) {
    HGraph *g = c->g;
    HUnit *u = &g->unit[0];
    const HVol *j = &g->vol[ji];
    const float front = j->z0, dx = 0.5f * (u->xgA + u->xgB), dw = rng_range(&c->r6, 1.0f, 1.1f);
    uint8_t lights = (uint8_t)chance(&c->r6, 0.6f);
    const float pdraw = rng_range(&c->r6, 1.2f, 1.8f), half = 0.5f * (u->xgB - u->xgA) - 1.2f;
    float pw = 0.0f, hmax = 0.0f;
    for (int pass = 0; pass < 2; ++pass) {
        const float span = dw + (lights ? 2.0f * (DOOR_LIGHT_W + DOOR_LIGHT_GAP) : 0.0f);
        const float ep = g->plinth + portico_head(g, c->S, lights) + PORTICO_S * (PED_HEAD_H + PED_CORNICE_H) + 0.03f;
        hmax = fminf(half, (g->plinth + g->storeyH + 0.85f - 0.15f - ep) / 0.364f);
        pw = span + PORTICO_PAIR <= 2.0f * hmax ? span + PORTICO_PAIR : span + PORTICO_ONE;
        if (pw <= 2.0f * hmax || !lights) break;
        lights = 0;
    }
    int kind = HP_OPEN;
    float pd = fminf(pdraw, front - c->Y->proj);
    if (pw > 2.0f * hmax || pd < 1.2f) { kind = HP_CANOPY; lights = 0; pw = dw + rng_range(&c->r6, 0.4f, 0.8f); pd = fmaxf(0.6f, fminf(rng_range(&c->r6, 0.8f, 1.1f), front - c->Y->proj)); }
    const int pi = add_vol(g, HV_PORCH, 0, mi, dx - 0.5f * pw, front - pd, dx + 0.5f * pw, front, 1, HR_LEAN);
    if (pi < 0) return;
    HVol *p = &g->vol[pi];
    p->kind = (uint8_t)kind;
    if (kind == HP_OPEN) {
        p->roof = HR_GABLE; p->ridgeX = 0;
        p->eaves = g->plinth + portico_head(g, c->S, lights) + PORTICO_S * (PED_HEAD_H + PED_CORNICE_H) + 0.03f;
        const float sill = g->plinth + g->storeyH + 0.85f, hw = 0.5f * pw;
        float tp = tanf(rng_range(&c->r6, 20.0f, 23.0f) * 0.0174532925f);
        if (p->eaves + tp * hw > sill - 0.15f) tp = (sill - 0.15f - p->eaves) / hw;
        p->pitch = fmaxf(c->S->minPitch, atanf(fmaxf(tp, 0.0f)) * 57.29578f);
    } else {
        lean_against(p, j, fmaxf(c->S->minPitch, c->pitch - 5.0f));
        p->parent = (int8_t)mi;
        p->eaves = g->plinth + 2.45f;
        p->y0 = g->plinth + 2.25f;
    }
    home_vol_top(p);
    if (g->ndoor < HG_MAX_DOOR) {
        HDoor *d = &g->door[g->ndoor];
        memset(d, 0, sizeof(*d));
        d->unit = 0; d->vol = (int8_t)ji; d->path = -1; d->side = HSIDE_S;
        d->x = dx; d->z = front; d->width = dw; d->height = c->S->doorH > 0.0f ? c->S->doorH : 2.1f;
        d->lights = lights;
        u->door = (int8_t)g->ndoor++;
    }
}

/* The rear wing at the stone's end of the main, flush with its end wall: two storeys, its gable run into the main's roof,
 * hipped at its back (the user's side view; a window on its outer side: home_shell.c) */
static void col3_wing(HCtx *c, int mi, int east) {
    HGraph *g = c->g;
    const HVol *m = &g->vol[mi];
    const HUnit *u = &g->unit[0];
    const float W = m->x1 - m->x0, d = fminf(COL3_WING_D, u->depth - c->Y->rearMin - m->z1);
    const float w = fminf(d, fminf(COL3_WING_MAX, fmaxf(COL3_WING_MIN, COL3_WING_F * W)));
    if (w < 3.0f) { home_repair(g, c->log, "design", "unit 0: %.1f m behind the house, design 3 without its rear wing", d); return; }
    const float x0 = east ? m->x1 - w : m->x0;
    const int oi = add_vol(g, HV_OUTRIGGER, 0, mi, x0, m->z1, x0 + w, m->z1 + d, m->storeys, HR_GABLE);
    if (oi < 0) return;
    HVol *o = &g->vol[oi];
    o->ridgeX = 0;
    o->hipEnd = HSIDE_N + 1;
    o->pitch = m->pitch;
    o->overhang = m->overhang;
    o->eaves = m->eaves;
    home_vol_top(o);
}

/* HM10b3b2: design 5's garage converted (the user's call at the mock-up): a wing of rooms COL5_WING_W wide at the main's end on
 * the garage's side, COL5_WING_SET behind its front to COL5_WING_BACK short of its back, a storey to the first floor under a
 * flat slab, its top the balcony's floor there (the upper storey, the band and the rail are the design's insert's) */
static void col5_wing(HCtx *c, int mi, int east) {
    HGraph *g = c->g;
    const HVol *m = &g->vol[mi];
    const float x0 = east ? m->x1 : m->x0 - COL5_WING_W;
    const int wi = add_vol(g, HV_WING, 0, mi, x0, m->z0 + COL5_WING_SET, x0 + COL5_WING_W, m->z1 - COL5_WING_BACK, 1, HR_FLAT);
    if (wi < 0) return;
    HVol *w = &g->vol[wi];
    w->kind = HWING_ROOM;
    set_flat(w);
    w->parapet = 0;   /* (the rail round its balcony the design's: rules' col5_balcony) */
    w->eaves = g->plinth + g->storeyH - 0.25f;   /* (its slab's top, home_vol_top's 0.25 over: the first floor's) */
    home_vol_top(w);
}

/* HM10b4a1: the craftsman's design 2's block (home.h CR2_*) beside its narrowed gable mi, out to xe at its end o: under the box
 * a storey to the box's soffit (its parapet inside the box), behind it two storeys under a low roof gabled against the box's
 * back and hipped at the house's; the box's soffit from the veranda's roof (built before it) and the gable's eaves */
static void cr2_block(HCtx *c, int mi, float xe, int o) {
    HGraph *g = c->g;
    const HVol *m = &g->vol[mi];
    float vt = m->eaves;
    for (int i = 0; i < g->nvol; ++i)
        if (g->vol[i].role == HV_PORCH && g->vol[i].parent == mi && g->vol[i].kind == HP_VERANDA) vt = g->vol[i].top;
    const float bs = home_cr2_soffit(m->eaves, vt), xa = o > 0 ? m->x1 : xe, xb = o > 0 ? xe : m->x0;
    const float z0 = m->z0, z1 = m->z1, E = m->eaves;
    const int fi = add_vol(g, HV_WING, 0, mi, xa, z0, xb, z0 + CR2_BACK, 1, HR_FLAT);
    if (fi < 0) return;
    HVol *f = &g->vol[fi];
    f->kind = HWING_CRFRONT;
    set_flat(f);
    f->eaves = bs;
    home_vol_top(f);
    const int bi = add_vol(g, HV_WING, 0, mi, xa, z0 + CR2_BACK, xb, z1, 2, HR_GABLE);
    if (bi < 0) return;
    HVol *b = &g->vol[bi];
    b->kind = HWING_CRBLOCK;
    b->ridgeX = 0;
    b->pitch = CR2_HIP_P;
    b->overhang = CR2_HIP_OV;
    b->hipEnd = (uint8_t)(HSIDE_N + 1);
    b->eaves = fmaxf(g->plinth + 2.0f * g->storeyH, E + 1.2f);
    home_vol_top(b);
    blog_printf(c->log, "  design 2: the gable %.2f m, the block %.2f m, the box's soffit %.2f m\n", m->x1 - m->x0, xb - xa, bs);
}

/* HM10b4b: a craftsman's design refused where its pieces won't stand: the owner draws again among those not yet refused (2-6; a
 * forced design's, the house as built), the level drawn again for it at once (each built design's house its own) */
static void cr_refuse(HCtx *c, const char *why) {
    HGraph *g = c->g;
    const int d = c->design;
    home_repair(g, c->log, "design", "unit 0: %s, no design %d: another", why, d);
    c->crTried |= 1u << d;
    int pick = 0;
    if (!home_design_forced(g->style)) {
        int cand[5], n = 0;
        for (int k = 2; k <= 6; ++k)
            if (!(c->crTried >> k & 1u)) cand[n++] = k;
        if (n) pick = cand[(int)(hash_float(hash_combine(g->unit[0].seed, 0x1C4A2u + 31u * (uint32_t)c->redraws)) * (float)n) % n];
    }
    g->unit[0].design = (uint8_t)pick;
    c->design = home_unit_design(g, 0);
    c->redraw = pick + 1;
    c->redrawNow = 1;
}

static int build_detached(HCtx *c) {
    HGraph *g = c->g;
    HUnit *u = &g->unit[0];
    const float W = u->x1 - u->x0, SIDE = c->Y->side;
    int garage = c->garage, gside = chance(&c->r, 0.5f);
    float cl = clear_draw(c, SIDE), cr = clear_draw(c, SIDE);
    float gw = rng_range(&c->r, 3.0f, 3.6f);
    const float gclr = home_garage_clear(c->Y) + rng_range(&c->r, 0.0f, 0.6f);
    if (chance(&c->r, 0.4f * c->aff)) gw = rng_range(&c->r, 5.4f, 6.0f);   /* a double garage */
    float maxW = c->g->style == HS_MIDCENTURY ? 16.0f : 13.0f;
    /* HM5n2a: a front-gabled style's main no wider than it is deep, so its ridge runs back from the street (its gable the
     * front: the craftsman's, the mid-century's glazed gable) */
    if (c->S->frontGable && c->roof == HR_GABLE && c->level < 2) maxW = fminf(maxW, fminf(SPAN_MAX, c->depth - 0.3f));
    /* (HM10b3a: design 3's double garage, its sheet's panel 3's) */
    int d3 = g->style == HS_BUILDERCOLONIAL && c->design == 3 && c->level < 2;
    if (d3) garage = 1;
    /* (HM10b3b1: design 4's garage too, its panel's on the far side from the sunroom) */
    const int d4 = g->style == HS_BUILDERCOLONIAL && c->design == 4 && c->level < 2;
    if (d4) garage = 1;
    /* (HM10b3b2: design 5's garage converted to its wing: the side and the drive's width drawn as a garage's) */
    int d5 = g->style == HS_BUILDERCOLONIAL && c->design == 5 && c->level < 2;
    if (d5) garage = 1;
    /* (HM10b3b3: design 6's, its panel's double where the main keeps five wide bays beside it (COL6_MAIN_MIN and a margin),
     * else a single) */
    int d6 = g->style == HS_BUILDERCOLONIAL && c->design == 6 && c->level < 2;
    if (d6) {
        garage = 1;
        gw = 5.4f + 0.6f * hash_float(hash_combine(u->seed, 0x1C6B0u));
        if (W - (gside ? cl : cr) - (gclr + gw) < COL6_MAIN_MIN + 0.6f) gw = 3.0f + 0.6f * hash_float(hash_combine(u->seed, 0x1C6B1u));
    }
    if (d3 && gw < 5.4f) gw = 5.4f + 0.6f * hash_float(hash_combine(u->seed, 0x1C3B0u));
    /* (HM10b4a1: the craftsman's design 2: no garage (its panel's none: the block stands on that side), the least side clearance
     * (the house fills its lot, CR2_LOT0-1, as its panel's does), its block at the end the seed draws) */
    int c2 = g->style == HS_CRAFTSMAN && c->design == 2 && c->level < 2;
    if (c2) { garage = 0; cl = cr = SIDE; }
    /* (HM10b4a2: the craftsman's design 6: its annexe the garage, CR6_ANX_W wide at the seed's end, CR6_ANX_GAP off the main's end
     * wall (cr6_annexe), the garage's clearance outside it; the least side clearance at the far end) */
    const int c6 = g->style == HS_CRAFTSMAN && c->design == 6 && c->level < 2;
    if (c6) { garage = 1; gw = CR6_ANX_W; cl = cr = SIDE; gside = (int)(hash_combine(u->seed, 0x1C6A0u) & 1u); maxW = CR6_W_MAX; }
    /* (HM10b4b: the craftsman's design 3: no garage, its block at the end the seed draws with CR3_CLEAR clear for the raked
     * wall's foot, the least side clearance at the far end) */
    int c3 = g->style == HS_CRAFTSMAN && c->design == 3 && c->level < 2;
    const int o3 = hash_combine(u->seed, 0x1C3A0u) & 1u ? +1 : -1;
    if (c3) { garage = 0; cl = o3 < 0 ? fmaxf(SIDE, CR3_CLEAR) : SIDE; cr = o3 > 0 ? fmaxf(SIDE, CR3_CLEAR) : SIDE; maxW = fminf(maxW, CR3_W_MAX); }
    /* (HM10b4b: and design 4: no garage, its deck CR4_PAST past the end wall at the seed's end, that side's clearance CR4_CLEAR
     * or the deck's and the yard's side past it) */
    int c4 = g->style == HS_CRAFTSMAN && c->design == 4 && c->level < 2;
    const int o4 = hash_combine(u->seed, 0x1C4A0u) & 1u ? +1 : -1;
    if (c4) {
        const float cs = fmaxf(CR4_CLEAR, SIDE + CR4_PAST + 0.05f);
        garage = 0; cl = o4 < 0 ? cs : SIDE; cr = o4 > 0 ? cs : SIDE; maxW = fminf(maxW, CR4_W_MAX);
    }
    /* (and design 5: no garage, its bay out past the end wall at the seed's end under the eave, that side's clearance CR5_CLEAR) */
    int c5 = g->style == HS_CRAFTSMAN && c->design == 5 && c->level < 2;
    const int o5 = hash_combine(u->seed, 0x1C4A5u) & 1u ? +1 : -1;
    if (c5) { garage = 0; cl = o5 < 0 ? fmaxf(SIDE, CR5_CLEAR) : SIDE; cr = o5 > 0 ? fmaxf(SIDE, CR5_CLEAR) : SIDE; maxW = fminf(maxW, CR5_W_MAX); }
    /* (HM10b3b1: design 4's a single where a double leaves no room for its main and the sunroom's side: its panel's garage) */
    if (d4 && gw > 3.6f && W - SIDE - (gclr + gw) - (COL4_PAST + COL4_BAND_OUT + 0.6f) < 8.0f) gw = 3.0f + 0.6f * hash_float(hash_combine(u->seed, 0x1C3B1u));
    /* (HM10b3b2: design 5's a single's width, the drive's in front of the converted wing: its panel's one car) */
    if (d5) gw = 3.0f + 0.6f * hash_float(hash_combine(u->seed, 0x1C5B0u));
    if (garage) { if (gside) cr = gclr + gw; else cl = gclr + gw; }
    if (c6) { if (gside) cr += CR6_ANX_GAP; else cl += CR6_ANX_GAP; }
    if (garage && W - cl - cr < MIN_MAIN_W + 1.0f) {
        home_repair(g, c->log, "garage", "plot %.1f m wide: no room for a %.1f m garage", W, gw);
        garage = 0;
        cl = clear_draw(c, SIDE); cr = clear_draw(c, SIDE);
    }
    /* HM10b3a: the colonial's design 3's own house (col3_*): its stone breast between the main and the garage, the front
     * gable's section and the far part across the front, the jut and the portico in the front yard, the garage behind the
     * stack; where any of it won't stand, the owner draws again */
    if (d3) {
        float mw3 = fminf(W - cl - cr - COL3_BREAST, maxW);
        const float dep = fmaxf(MIN_DEPTH, fminf(c->depth, COL3_DEPTH_F * mw3));
        const char *why = !garage ? "no garage" : mw3 < COL3_SEC_MIN + COL3_FAR_MIN ? "a narrow front"
                        : u->front - COL3_JUT - 1.2f < c->Y->proj ? "a shallow front yard"
                        : u->depth - c->Y->rearMin - (u->front + col3_garage_set(dep)) < 4.5f ? "no room behind for the garage"
                        : u->depth - c->Y->rearMin - (u->front + dep) < COL3_WING_MIN ? "no room behind for the rear wing" : NULL;
        if (why) d3 = col3_off(c, why);
        else if (gside) cr += COL3_BREAST;
        else cl += COL3_BREAST;
    }
    /* HM10b3b2: design 5's own house (col5_wing): its frame, landing, steps and low walls in the front yard, the wing's depth
     * behind its set-back, a main wide enough for the frame and a window bay each side; where any of it won't stand, the
     * owner draws again (6) */
    if (d5) {
        const float mw5 = fminf(W - cl - cr, maxW);
        const char *why = !garage ? "no garage to convert" : mw5 < COL5_MAIN_MIN ? "a narrow front"
                        : u->front - c->Y->proj < COL5_OUT + COL5_WALL_PAST + 0.2f ? "a shallow front yard"
                        : c->depth < COL5_WING_SET + COL5_WING_BACK + COL5_WING_MIN ? "a shallow main for the wing" : NULL;
        if (why) {
            home_repair(g, c->log, "design", "unit 0: %s, no design 5: another", why);
            g->unit[0].design = home_design_forced(g->style) ? 0 : 6;
            c->design = home_unit_design(g, 0);
            d5 = 0;
            col_late6(c);
        }
    }
    /* HM10b3b3: design 6's own house: five bays wide enough for the door's gable (COL6_MAIN_MIN), the front yard deep enough
     * for the porch; where it won't stand, the house as built */
    if (d6) {
        const float mw6 = fminf(W - cl - cr, maxW);
        const char *why = mw6 < COL6_MAIN_MIN ? "a narrow front"
                        : u->front - c->Y->proj < COL6_PZ + COL6_PY_Z1 + COL6_BM_PAST + 0.1f ? "a shallow front yard" : NULL;
        if (why) {
            home_repair(g, c->log, "design", "unit 0: %s, no design 6: the house as built", why);
            g->unit[0].design = 0;
            c->design = 0;
            d6 = 0;
        }
    }
    /* HM10b3b1: design 4's sunroom out past the main's end away from the garage: room kept for it there (COL4_PAST, its band and
     * a margin) where the plot allows (home_insert.c's col_fits draws again where it won't) */
    if (d4) {
        const int rs = garage ? (gside ? -1 : +1) : (hash_combine(u->seed, 0x1C3A0u) & 1u ? -1 : +1);
        const float need = COL4_PAST + COL4_BAND_OUT + 0.6f;
        float *cs = rs > 0 ? &cr : &cl;
        if (*cs < need && W - cl - cr - (need - *cs) >= 8.0f) *cs = need;
    }
    float mw = W - cl - cr;
    if (mw < MIN_MAIN_W) { cl = cr = SIDE; mw = W - cl - cr; }
    float x0 = u->x0 + cl, x1 = u->x1 - cr;
    /* HM10b4a1: design 2's own house (cr2_block): a front wide enough for its gable, block and box, a yard for the veranda, a
     * main deep enough for the block behind the box; where it won't stand, the owner draws again among 3-6 */
    const int o2 = hash_combine(u->seed, 0x1C4A0u) & 1u ? +1 : -1;
    if (c2) {
        const float steps = 0.28f * fmaxf(0.0f, ceilf(g->plinth / 0.18f) - 1.0f);
        const char *why = fminf(x1 - x0, maxW) < CR2_W_MIN ? "a narrow front" : u->front - c->Y->proj - steps < CR2_YARD ? "a shallow front yard"
                        : c->depth < CR2_BACK + 4.0f ? "a shallow house" : NULL;
        if (why) {
            /* (HM10b4b: among those not refused, each built one's house its own: cr_refuse) */
            cr_refuse(c, why);
            c2 = 0;
        }
    }
    /* HM10b4a2: design 6's own house (cr6_annexe): a main CR6_W_MIN across at least and CR6_DEPTH_MIN deep, a yard for the
     * veranda, the annexe beside it (its garage) with its depth behind its set-back; where it won't stand, the owner draws again
     * among 3-5 */
    const int o6 = gside ? +1 : -1;
    int c6b = c6;
    if (c6) {
        const float steps = 0.28f * fmaxf(0.0f, ceilf(g->plinth / 0.18f) - 1.0f);
        const char *why = !garage ? "no room for the annexe" : fminf(x1 - x0, maxW) < CR6_W_MIN ? "a narrow front"
                        : u->front - c->Y->proj - steps < CR6_VER0 ? "a shallow front yard" : c->depth < CR6_DEPTH_MIN ? "a shallow house"
                        : u->depth - c->Y->rearMin - (u->front + CR6_ANX_SET) < CR6_ANX_D ? "no room behind for the annexe" : NULL;
        if (why) {
            cr_refuse(c, why);   /* (HM10b4b) */
            c6b = 0;
        }
    }
    /* HM10b4b: design 3's own house: a front CR3_W_MIN across at least, a yard for the veranda and its steps, a main deep enough
     * behind the block; where it won't stand, the owner draws again (cr_refuse) */
    if (c3) {
        const float steps = 0.28f * fmaxf(0.0f, ceilf(g->plinth / 0.18f) - 1.0f);
        const char *why = fminf(x1 - x0, maxW) < CR3_W_MIN ? "a narrow front" : u->front - c->Y->proj - steps < CR3_VER0 ? "a shallow front yard"
                        : c->depth < CR3_DEPTH_MIN ? "a shallow house" : NULL;
        if (why) { cr_refuse(c, why); c3 = 0; }
    }
    /* HM10b4b: design 4's own house: a front CR4_W_MIN across at least, a yard for the veranda and its steps, a main deep enough
     * for the room and the stack behind it; where it won't stand, the owner draws again */
    if (c4) {
        const float steps = 0.28f * fmaxf(0.0f, ceilf(g->plinth / 0.18f) - 1.0f);
        const char *why = fminf(x1 - x0, maxW) < CR4_W_MIN ? "a narrow front" : u->front - c->Y->proj - steps < CR4_VER0 ? "a shallow front yard"
                        : c->depth < CR4_DEPTH_MIN ? "a shallow house" : NULL;
        if (why) { cr_refuse(c, why); c4 = 0; }
    }
    /* HM10b4b: design 5's own house: a front CR5_W_MIN across at least, a yard for the veranda and its steps, a main deep enough
     * for the plant base behind the ridge's front end; where it won't stand, the owner draws again */
    if (c5) {
        const float steps = 0.28f * fmaxf(0.0f, ceilf(g->plinth / 0.18f) - 1.0f);
        const char *why = fminf(x1 - x0, maxW) < CR5_W_MIN ? "a narrow front" : u->front - c->Y->proj - steps < CR5_VER + 0.1f ? "a shallow front yard"
                        : c->depth < CR5_DEPTH_MIN ? "a shallow house" : NULL;
        if (why) { cr_refuse(c, why); c5 = 0; }
    }
    if (fminf(x1 - x0, maxW) > SPAN_MAX && c->depth > SPAN_MAX) c->depth = SPAN_MAX;
    if (mw > maxW) {   /* a smaller house on a wide plot: set where the slack falls */
        const float slack = mw - maxW, at = garage ? (gside ? slack : 0.0f) : rng_range(&c->r, 0.0f, slack);
        x0 += at; x1 = x0 + maxW;
    }
    /* HM5n2b1: the colonial's main no deeper than it is wide, its ridge along the street (side-gabled: its sheet's panel 1) */
    if (g->style == HS_BUILDERCOLONIAL && c->level < 2) c->depth = fmaxf(MIN_DEPTH, fminf(c->depth, x1 - x0 - 0.3f));
    if (d3) c->depth = fmaxf(MIN_DEPTH, fminf(c->depth, COL3_DEPTH_F * (x1 - x0)));   /* (HM10b3a: the mock-up's proportion) */
    /* (HM10b3b2: design 5's as deep as its frame's cross roof needs to meet the street slope short of the ridge, the mock-up's
     * proportion, where the plot's depth allows: home_col5_depth) */
    if (d5) c->depth = fmaxf(MIN_DEPTH, fminf(home_col5_depth(x1 - x0, c->pitch, c->eave), u->depth - u->front - c->Y->rearMin));
    /* (HM10b4a1: design 2's main its gable alone, CR2_GABLE_F of the front at the far end from the block) */
    const float gx0 = c2 && o2 < 0 ? x1 - CR2_GABLE_F * (x1 - x0) : x0, gx1 = c2 && o2 > 0 ? x0 + CR2_GABLE_F * (x1 - x0) : x1;
    const int mi = add_vol(g, HV_MAIN, 0, -1, gx0, u->front, gx1, u->front + c->depth, c2 || c3 || c4 || c5 ? 1 : c6b ? 2 : c->P[0].storeys, c->roof);
    if (mi < 0) return 0;
    roof_main(c, &g->vol[mi]);
    /* (HM10b4b: design 3's knee wall tall enough for its section's 0.8 m over the veranda's columns, 0.3 under the eaves) */
    if (c3) g->vol[mi].eaves = fmaxf(g->vol[mi].eaves, g->plinth + CR3_SEC_Y0 + CR3_SEC_H + 0.3f);
    /* (HM10b4b: design 5's eaves where its slopes over its walls are the hip's over its eaves' outline, CR5_OV out over the soffit
     * at CR5_SOFFIT with the covering's slab on it (home_shell.c roof_of moves the front out over the veranda)) */
    if (c5) {
        HVol *m5 = &g->vol[mi];
        const float t = tanf(m5->pitch * 0.0174532925f);
        m5->overhang = CR5_OV;
        m5->eaves = g->plinth + CR5_SOFFIT + 0.2f + CR5_OV * t;   /* (0.2: the shell's SLAB_T, plumb) */
    }
    home_vol_top(&g->vol[mi]);
    /* (design 3's main hipped at its far end, gabled at the stone's: the user's "the roof line goes across" to the stack) */
    if (d3) g->vol[mi].hipEnd = (uint8_t)((gside ? HSIDE_W : HSIDE_E) + 1);
    /* the door's side: central on the formal styles, else to one side with the bay across */
    const int formal = g->style == HS_GEORGIAN || g->style == HS_COLONIAL || g->style == HS_SPANISH || g->style == HS_MENA_VILLA || g->style == HS_KOREA;
    const float side = rng_float(&c->r);
    Front f = { x0, x1, formal && side < 0.6f ? 0 : side < 0.8f ? -1 : 1 };
    if (home_pointed(g)) f.side = 0;   /* HM5b2b: the Middle East's great arched door in the middle of its front, its surround round it */
    if (c2) f.side = o2;   /* (HM10b4a1: design 2's door by the block, its veranda the whole front's: front_features) */
    if (c6b) f.side = o6;   /* (HM10b4a2: design 6's door under the box, at the annexe's end: front_features) */
    if (c3) f.side = o3;    /* (HM10b4b: design 3's veranda from the far end, its door by the block: front_features) */
    if (c4) f.side = o4;    /* (HM10b4b: design 4's veranda past the dormer's end, its door toward it: front_features) */
    if (c5) f.side = o5;    /* (HM10b4b: design 5's veranda from the far end to the bay: front_features) */
    if (g->style == HS_BUILDERCOLONIAL && c->level < 2) f.side = 0;   /* HM5n2b1: the colonial's symmetric front */
    /* HM5n2b2: the Spanish's bell gable on its street gable; its tower in a front corner (away from a garage), the front's
     * door and arcade beside it */
    if (g->style == HS_SPANISH && c->level < 2) {
        HVol *m = &g->vol[mi];
        if (c->bellGable && m->roof == HR_GABLE && !m->ridgeX) {
            m->gtop = (uint8_t)c->bellGable;
            blog_printf(c->log, "  bell gable, %s\n", c->bellGable == HBG_CURVED ? "curved" : "stepped");
        }
        if (c->tower) add_tower(c, mi, garage ? !gside : chance(&c->r6, 0.5f), &f);
    }
    u->mirrored = (uint8_t)(f.side > 0);
    if (garage && d5) col5_wing(c, mi, gside);   /* (HM10b3b2: the garage converted) */
    else if (garage && c6b) {   /* (HM10b4a2: design 6's annexe, CR6_ANX_GAP off the main's end) */
        const float a0 = gside ? x1 + CR6_ANX_GAP : x0 - CR6_ANX_GAP - CR6_ANX_W;
        if (cr6_annexe(c, mi, a0, a0 + CR6_ANX_W) < 0) { home_repair(g, c->log, "design", "unit 0: no design 6's annexe"); return 0; }
    } else if (garage) {
        const float b = d3 ? COL3_BREAST : 0.0f, g0 = gside ? x1 + b : u->x0 + gclr, g1 = gside ? u->x1 - gclr : x0 - b;
        if (g1 - g0 >= 2.7f) add_garage(c, 0, mi, g0, g1);
    }
    /* (HM10b3b3: design 6's tower at the garage's end, else the seed's: home_insert.c col_side's) */
    c->tside = hash_combine(u->seed, 0x1C3A0u) & 1u ? +1 : -1;
    for (int i = 0; i < g->nvol; ++i)
        if (g->vol[i].unit == 0 && home_car_wing(&g->vol[i])) c->tside = g->vol[i].x0 + g->vol[i].x1 > g->vol[mi].x0 + g->vol[mi].x1 ? +1 : -1;
    /* (HM10b3b1: design 4's main hipped at the sunroom's end, its mock-up's: the room's roof and stack box against the hip) */
    if (d4) g->vol[mi].hipEnd = (uint8_t)((home_col_sun_side(g, mi, 0) > 0 ? HSIDE_E : HSIDE_W) + 1);
    if (d3) {
        /* the section over the door at the stone's end, built out from the ground; the far part the rest */
        const HVol *m = &g->vol[mi];
        const float sw = col3_sec_w(m->x1 - m->x0);
        u->xgA = gside ? m->x1 - sw : m->x0; u->xgB = gside ? m->x1 : m->x0 + sw; u->xgOut = COL3_SEC;
        const int ji = col3_jut(c, mi);
        if (ji < 0 || !home_xgable(g, 0, NULL, NULL, NULL, NULL)) { home_repair(g, c->log, "design", "unit 0: no design 3's front"); return 0; }
        col3_front(c, mi, ji);
        col3_wing(c, mi, gside);
        return 1;
    }
    front_features(c, 0, mi, f);
    if (c2) cr2_block(c, mi, o2 > 0 ? x1 : x0, o2);   /* (HM10b4a1: after the veranda: the box's soffit over its roof) */
    /* HM5n2b1: the colonial's front gable over its middle bays, dressed as a pediment (its sheet's panel 1): three bays of five,
     * two of three (from window to window); one bay where that won't keep its apex under the ridge at 20 degrees, else none */
    if (c->xgable && g->vol[mi].roof == HR_GABLE && g->vol[mi].ridgeX) {
        const HVol *m = &g->vol[mi];
        const int nb = home_bay_count(g->style, m->x1 - m->x0, 0);
        const float bw = (m->x1 - m->x0) / (float)nb, xc = 0.5f * (m->x0 + m->x1);
        for (int k = nb >= 5 ? 3 : 2; k >= 1; k = k == 3 ? 1 : k - 1) {
            u->xgA = xc - 0.5f * (float)k * bw; u->xgB = xc + 0.5f * (float)k * bw;
            if (home_xgable(g, 0, NULL, NULL, NULL, NULL)) break;
            u->xgA = u->xgB = 0.0f;
        }
    }
    if (c->level == 0 && chance(&c->r, c->S->extension + 0.2f * c->aff)) {
        /* (HM10b4a1: design 2's behind its gable alone, the block's back its own) */
        const float ex0 = c2 ? gx0 : x0, ex1 = c2 ? gx1 : x1;
        const float frac = rng_range(&c->r, 0.5f, 1.0f), ew = frac * (ex1 - ex0), at = rng_range(&c->r, 0.0f, (ex1 - ex0) - ew);
        add_extension(c, 0, mi, ex0 + at, ex0 + at + ew);
    }
    /* (HM10b3b2: design 5's none: the mock-up's roof carries its plant box) */
    /* (HM10b3b3: and 6's none: its panel's, the tower its stack) */
    /* (HM10b4a1: and design 2's none: its deck on the gable's ridge, its block's roof low against the box) */
    /* (HM10b4b: and design 3's none: its mock-up's, the block's roof its tanks') */
    if (!d5 && !d6 && !c2 && !c6b && !c3 && !c4 && !c5 && !(c->mass && add_mass(c, mi))) chimneys_detached(c, mi);
    return 1;
}

/* A flat row whose owners built up unevenly (HM5e1: the self-built and RCC sheets): a unit a storey (or two) short of
 * the row's tallest, never under one. The main keeps the tallest; home_unit_vol gives each unit's own. */
static void uneven_storeys(HCtx *c, int mi) {
    HGraph *g = c->g;
    const HVol *m = &g->vol[mi];
    if (c->S->uneven <= 0.0f || m->roof != HR_FLAT || m->storeys < 2 || c->level >= 2) return;
    for (int k = 0; k < g->nunit; ++k) {
        int st = m->storeys;
        if (chance(&c->r5, c->S->uneven)) st--;
        if (st > 1 && chance(&c->r5, 0.3f * c->S->uneven)) st--;
        g->unit[k].storeys = (uint8_t)(st < m->storeys ? st : 0);
    }
}

static int build_semi(HCtx *c) {
    HGraph *g = c->g;
    if (g->nunit != 2) return 0;
    const float party = g->unit[0].x1;
    int garage = c->garage;
    const float open = clear_draw(c, c->Y->semiOpen), gclr = home_garage_clear(c->Y) + rng_range(&c->r, 0.0f, 0.5f), gw = rng_range(&c->r, 2.8f, 3.4f);
    float cl = garage ? gclr + gw : open;
    const float half = fminf(party - g->unit[0].x0, g->unit[1].x1 - party);
    if (garage && half - cl < MIN_MAIN_W) {
        home_repair(g, c->log, "garage", "halves %.1f m wide: no room for a %.1f m garage", half, gw);
        garage = 0;
        cl = open;
    }
    if (half - cl < MIN_MAIN_W) cl = c->Y->semiOpen;
    const float x0 = party - fminf(half - cl, 7.5f), x1 = party + (party - x0);   /* mirrored: the pair is symmetric about its party wall */
    const int mi = add_vol(g, HV_PAIR, HG_ROW_WIDE, -1, x0, g->unit[0].front, x1, g->unit[0].front + c->depth, c->P[0].storeys, c->roof);
    if (mi < 0) return 0;
    roof_main(c, &g->vol[mi]);
    home_vol_top(&g->vol[mi]);
    uneven_storeys(c, mi);
    /* doors by the party wall (handed) or at the outer sides, the pair's choice */
    const int byParty = chance(&c->r, 0.5f);
    for (int k = 0; k < 2; ++k) {
        g->unit[k].mirrored = (uint8_t)k;
        Front f = { k ? party : x0, k ? x1 : party, 0 };
        f.side = byParty ? (k ? -1 : 1) : (k ? 1 : -1);
        if (home_pointed(g)) f.side = 0;   /* HM5b2b: the great arched door in the middle */
        if (garage) {
            const float g0 = k ? x1 : g->unit[0].x0 + gclr, g1 = k ? g->unit[1].x1 - gclr : x0;
            if (g1 - g0 >= 2.7f) add_garage(c, k, mi, g0, g1);
        }
        front_features(c, k, mi, f);
        if (c->level == 0 && chance(&c->r, c->S->extension + 0.2f * c->aff)) {
            const float w = rng_range(&c->r, 0.6f, 1.0f) * (f.ux1 - f.ux0);
            add_extension(c, k, mi, k ? party : party - w, k ? party + w : party);
        }
    }
    HVol *m = &g->vol[mi];
    if (g->nparty < HG_MAX_PARTY) {
        HParty *p = &g->party[g->nparty++];
        p->a = 0; p->b = 1; p->vol = (int8_t)mi; p->x = party; p->z0 = m->z0; p->z1 = m->z1; p->top = m->top;
    }
    /* stacks: one shared on the party wall at the ridge, or one at each outer gable end */
    if (m->roof != HR_FLAT && c->level < 2) {
        const float x = rng_float(&c->r);
        if (x < 0.6f) add_chimney(c, mi, 0, HC_PARTY, party, m->ridgeX ? ridge_line(m) : 0.5f * (m->z0 + m->z1), 4, 1);
        else if (x < 0.85f && m->roof == HR_GABLE && m->ridgeX) {
            add_chimney(c, mi, 0, HC_GABLE, m->x0, ridge_line(m), 2, 1);
            add_chimney(c, mi, 1, HC_GABLE, m->x1, ridge_line(m), 2, 1);
        }
    }
    return 1;
}

static int build_terrace(HCtx *c) {
    HGraph *g = c->g;
    const int n = g->nunit;
    if (n < 2) return 0;
    const int mi = add_vol(g, HV_ROW, HG_ROW_WIDE, -1, g->unit[0].x0, g->unit[0].front, g->unit[n - 1].x1, g->unit[0].front + c->depth, c->P[0].storeys, c->roof);
    if (mi < 0) return 0;
    roof_main(c, &g->vol[mi]);
    home_vol_top(&g->vol[mi]);
    uneven_storeys(c, mi);
    for (int k = 0; k < n; ++k) {
        HUnit *u = &g->unit[k];
        /* handed rows pair their doors (and outriggers) on alternate party walls */
        u->mirrored = (uint8_t)(c->S->handed ? (k & 1) == 0 : 0);
        Front f = { u->x0, u->x1, u->mirrored ? 1 : -1 };
        if (home_pointed(g)) f.side = 0;   /* HM5b2b: the great arched door in the middle */
        if (c->S->bayPair) f.side = 0;     /* HM5d2: a tenement's close door in the middle of its front */
        front_features(c, k, mi, f);
        if (c->outrig && c->level == 0) add_outrigger(c, k, mi, f);
        /* (HM5d2: none behind a tenement: its back court is the closes' own) */
        else if (c->level == 0 && !c->S->bayPair && chance(&c->r, c->S->extension + 0.15f * c->aff)) {
            const float w = rng_range(&c->r, 0.6f, 1.0f) * (u->x1 - u->x0);
            add_extension(c, k, mi, f.side > 0 ? u->x1 - w : u->x0, f.side > 0 ? u->x1 : u->x0 + w);
        }
    }
    HVol *m = &g->vol[mi];
    for (int k = 0; k + 1 < n && g->nparty < HG_MAX_PARTY; ++k) {
        HParty *p = &g->party[g->nparty++];
        p->a = (int8_t)k; p->b = (int8_t)(k + 1); p->vol = (int8_t)mi; p->x = g->unit[k].x1; p->z0 = m->z0; p->z1 = m->z1; p->top = m->top;
    }
    /* HM5d2: a tenement's long mutual stacks (its sheet's panel 1): one on every party wall at the ridge with a row of pots along
     * it (a flue a room of the closes' flats either side), most gable ends one of their own; tall */
    if (m->roof != HR_FLAT && c->level < 2 && c->S->bayPair) {
        for (int k = 0; k <= n; ++k) {
            const int party = k > 0 && k < n;
            if (!party && (m->roof != HR_GABLE || !m->ridgeX || !chance(&c->r5, 0.8f))) continue;
            const float x = k == 0 ? m->x0 : k == n ? m->x1 : g->unit[k - 1].x1;
            const int pots = party ? 6 + (int)(rng_float(&c->r5) * 3.0f) : 3 + (int)(rng_float(&c->r5) * 2.0f);
            const int before = g->nchim;
            add_chimney(c, mi, k == n ? n - 1 : (k ? k - 1 : 0), party ? HC_PARTY : HC_GABLE, x, ridge_line(m), pots, 1);
            if (g->nchim == before) continue;
            HChimney *s = &g->chim[g->nchim - 1];
            const float w = 0.3f + 0.32f * (float)pots, d = rng_range(&c->r5, 0.75f, 0.9f);
            s->w = m->ridgeX ? w : d;
            s->d = m->ridgeX ? d : w;
            if (!party) s->x = k == 0 ? m->x0 + 0.5f * s->w + 0.05f : m->x1 - 0.5f * s->w - 0.05f;   /* inside the gable wall */
            s->top = m->top + rng_range(&c->r5, 1.4f, 2.0f);
        }
    } else
    /* stacks on the party walls at the ridge, each serving the two units beside it; at the gable ends inside the wall */
    if (m->roof != HR_FLAT && c->level < 2 && c->S->chimney > 0.0f) {   /* none where the style builds none (HM5e1) */
        const float rate = fminf(1.0f, c->S->chimney * 0.5f + 0.25f);
        for (int k = 0; k + 1 < n; ++k)
            if (chance(&c->r, rate)) add_chimney(c, mi, k, HC_PARTY, g->unit[k].x1, ridge_line(m), 4, 1);
        if (m->roof == HR_GABLE && m->ridgeX) {
            if (chance(&c->r, rate * 0.5f)) add_chimney(c, mi, 0, HC_GABLE, m->x0, ridge_line(m), 2, 1);
            if (chance(&c->r, rate * 0.5f)) add_chimney(c, mi, n - 1, HC_GABLE, m->x1, ridge_line(m), 2, 1);
        }
    }
    return 1;
}

/* --- the garden ------------------------------------------------------------- */

static int add_site(HGraph *g, int kind, int unit, float x0, float z0, float x1, float z1) {
    if (g->nsite >= HG_MAX_SITE) return -1;
    HSite *s = &g->site[g->nsite];
    s->kind = (uint8_t)kind; s->unit = (int8_t)unit; s->door = -1;
    s->x0 = x0; s->z0 = z0; s->x1 = x1; s->z1 = z1;
    return g->nsite++;
}

static void add_bound(HGraph *g, int kind, int role, int unit, float x0, float z0, float x1, float z1, float h) {
    if (kind == HB_NONE || g->nbound >= HG_MAX_BOUND || (fabsf(x1 - x0) < 0.05f && fabsf(z1 - z0) < 0.05f)) return;
    HBound *b = &g->bound[g->nbound++];
    b->kind = (uint8_t)kind; b->role = (uint8_t)role; b->unit = (int8_t)unit;
    b->x0 = x0; b->z0 = z0; b->x1 = x1; b->z1 = z1; b->h = h;
}

/* How far back the volumes standing on the line x reach (from z0): where a fence along it can start. */
static float back_on_line(const HGraph *g, float x, float from) {
    float z = from;
    for (int i = 0; i < g->nvol; ++i) {
        const HVol *v = &g->vol[i];
        if (v->role == HV_PORCH && v->kind == HP_CANOPY) continue;
        if (x >= v->x0 - 0.05f && x <= v->x1 + 0.05f && v->z1 > z) z = v->z1;
    }
    return z;
}

/* The rear wall of a unit: the back of everything standing on its plot. */
float home_unit_rear(const HGraph *g, int ui) {
    const HUnit *u = &g->unit[ui];
    float z = 0.0f;
    for (int i = 0; i < g->nvol; ++i) {
        const HVol *v = &g->vol[i];
        if (v->unit != ui && v->unit != HG_ROW_WIDE) continue;
        if (v->x1 <= u->x0 + 0.01f || v->x0 >= u->x1 - 0.01f) continue;
        if (v->z1 > z) z = v->z1;
    }
    return z;
}

static int rect_clear(const HGraph *g, float x0, float z0, float x1, float z1, float pad) {
    for (int i = 0; i < g->nvol; ++i) {
        const HVol *v = &g->vol[i];
        if (x1 + pad > v->x0 && x0 - pad < v->x1 && z1 + pad > v->z0 && z0 - pad < v->z1) return 0;
    }
    for (int i = 0; i < g->nsite; ++i) {
        const HSite *s = &g->site[i];
        if (home_site_cover(s->kind)) continue;
        if (x1 > s->x0 && x0 < s->x1 && z1 > s->z0 && z0 < s->z1) return 0;
    }
    /* (HM5n2a: a chimney mass stands out into the yard) */
    for (int i = 0; i < g->nchim; ++i) {
        const HChimney *k = &g->chim[i];
        if (k->on == HC_MASS && x1 + pad > k->x - 0.5f * k->w && x0 - pad < k->x + 0.5f * k->w && z1 + pad > k->z - 0.5f * k->d && z0 - pad < k->z + 0.5f * k->d) return 0;
    }
    return 1;
}

static void lay_site(HCtx *c) {
    HGraph *g = c->g;
    const int mi = main_of(g);
    if (mi < 0) return;
    const HVol *m = &g->vol[mi];
    for (int k = 0; k < g->nunit; ++k) {
        HUnit *u = &g->unit[k];
        const float rear = home_unit_rear(g, k);
        /* the yards' surfaces (HM2b): no lawns in a city; bare earth where poor, beds and pots where better off;
         * the back mostly as the front */
        float sw[HY_COUNT];
        for (int s = 0; s < HY_COUNT; ++s) sw[s] = c->Y->surface[s];
        sw[HY_SOIL] *= 1.6f - 1.2f * c->aff;
        sw[HY_PLANTED] *= 0.6f + 0.8f * c->aff;
        const int sf = wpick(&c->r, sw, HY_COUNT), sr = chance(&c->r, 0.7f) ? sf : wpick(&c->r, sw, HY_COUNT);
        int yi = add_site(g, HE_FRONT, k, u->x0, 0.0f, u->x1, m->z0);
        if (yi >= 0) g->site[yi].surface = (uint8_t)sf;
        yi = add_site(g, HE_REAR, k, u->x0, rear, u->x1, u->depth);
        if (yi >= 0) g->site[yi].surface = (uint8_t)sr;
        int kind = c->front;
        if (c->level < 2 && chance(&c->r, 0.12f)) kind = wpick(&c->r, c->S->bound, HB_COUNT);   /* an owner's own */
        const float h = kind == HB_WALL ? c->wallH : kind == HB_HEDGE ? rng_range(&c->r, 0.8f, 1.8f) : kind == HB_FENCE ? rng_range(&c->r, 0.9f, 1.6f) : 0.0f;
        /* the gaps: the gate on the path, the drive's */
        float gap0[3], gap1[3];
        int ng = 0;
        if (u->door >= 0) {
            HDoor *d = &g->door[u->door];
            /* the path runs from the door (its porch's step) to the street */
            float zEnd = d->z;
            for (int i = 0; i < g->nvol; ++i) {
                const HVol *p = &g->vol[i];
                if (p->role != HV_PORCH || p->unit != k) continue;
                zEnd = p->kind == HP_CANOPY || home_porch_recessed(p->kind) ? m->z0 : p->z0;
            }
            const float pw = rng_range(&c->r, 0.9f, 1.2f);
            float px0 = d->x - 0.5f * pw, px1 = d->x + 0.5f * pw;
            /* (HM10b3b3: design 6's to its porch's steps' foot in front of the tower, up beside them to its front: the steps climb
             * onto the terrace's open end, the door along it) */
            if (g->style == HS_BUILDERCOLONIAL && c->design == 6 && c->level < 2 && mi == d->vol) {
                const float o = c->tside > 0 ? 1.0f : -1.0f, xf = o > 0.0f ? m->x0 : m->x1;
                if (fabsf(d->x - (xf + o * home_col6_door(m->x1 - m->x0))) < 0.02f) {
                    float sh, sf, sz0, sz1;
                    int nr;
                    home_col6_steps(m, o, g->plinth, &sh, &sf, &sz0, &sz1, &nr);
                    px0 = fminf(sf, sf + o * pw); px1 = fmaxf(sf, sf + o * pw);
                    zEnd = sz1;
                }
            }
            if (px0 < u->x0) { px1 += u->x0 - px0; px0 = u->x0; }
            if (px1 > u->x1) { px0 -= px1 - u->x1; px1 = u->x1; }
            const int si = add_site(g, HE_PATH, k, px0, 0.0f, px1, zEnd);
            if (si >= 0) { g->site[si].door = u->door; d->path = (int8_t)si; }
            if (kind != HB_NONE && g->ngate < HG_MAX_GATE) {
                /* centred on the path (HM5d2: a tenement's as wide as the close's steps, which run to it) */
                const float gw = c->S->bayPair ? fminf(1.6f, d->width + 0.5f) : fminf(1.2f, pw + 0.2f), gx = 0.5f * (px0 + px1);
                HGate *gt = &g->gate[g->ngate++];
                gt->unit = (int8_t)k; gt->drive = 0; gt->x = gx; gt->w = gw;
                gap0[ng] = gx - 0.5f * gw; gap1[ng++] = gx + 0.5f * gw;
            }
        }
        int garaged = 0;
        for (int i = 0; i < g->nvol; ++i) {
            const HVol *w = &g->vol[i];
            /* (HM10b3b2: design 5's converted wing keeps the garage's drive, the car on it: from the main's end wall over the
             * garage's width, to the wing's front) */
            const int conv = home_col_arch_wing(g, k) == i;
            if ((!home_car_wing(w) && !conv) || w->unit != k) continue;   /* (HM5n2a: a carport's drive as a garage's) */
            garaged = 1;
            float wx0 = w->x0, wx1 = w->x1;
            if (conv) {
                const int east = w->x0 >= m->x1 - 0.01f;
                const float clr = home_garage_clear(c->Y);
                if (east) { wx0 = m->x1; wx1 = fmaxf(w->x1, u->x1 - clr); } else { wx1 = m->x0; wx0 = fminf(w->x0, u->x0 + clr); }
            }
            add_site(g, HE_DRIVE, k, wx0, 0.0f, wx1, w->z0);
            if (w->z0 >= 5.2f && (conv || chance(&c->r, 0.55f))) {
                const float cx = 0.5f * (wx0 + wx1);
                add_site(g, HE_CAR, k, cx - 0.95f, w->z0 - 4.9f, cx + 0.95f, w->z0 - 0.3f);
            }
            if (kind != HB_NONE && g->ngate < HG_MAX_GATE && ng < 3) {
                HGate *gt = &g->gate[g->ngate++];
                gt->unit = (int8_t)k; gt->drive = 1; gt->x = 0.5f * (wx0 + wx1); gt->w = wx1 - wx0;
                gap0[ng] = wx0; gap1[ng++] = wx1;
            }
        }
        /* (HM10b4b: the craftsman's design 5's steel gate at the bay's end, its opening from the end wall's line 1 m out into the
         * side yard: the mock-up's) */
        if (kind != HB_NONE && g->style == HS_CRAFTSMAN && c->design == 5 && c->level < 2 && g->ngate < HG_MAX_GATE && ng < 3) {
            const int o5 = home_cr5_side(g, k);
            const float xe = o5 > 0 ? m->x1 : m->x0, edge = o5 > 0 ? u->x1 : u->x0;
            /* (the wall left between it and the plot's edge long enough for its own pier (0.75 m), or it would share one with
             * the neighbour's: the gate drawn in over the bay's end) */
            float gx = xe + (float)o5 * 0.5f;
            if ((float)o5 * (edge - gx) - 0.5f < 0.75f) gx = edge - (float)o5 * 1.25f;
            if (o5 && gx - 0.5f >= u->x0 && gx + 0.5f <= u->x1 && (float)o5 * (gx - xe) > -0.6f) {
                HGate *gt = &g->gate[g->ngate++];
                gt->unit = (int8_t)k; gt->drive = 0; gt->x = gx; gt->w = 1.0f;
                gap0[ng] = gx - 0.5f; gap1[ng++] = gx + 0.5f;
            }
        }
        /* a car pad (HM2b): the row parks in its front yard, a paved strip beside the path, clear of porches and bays */
        if (c->pad && m->z0 >= HOME_PAD0 - HEPS && ng < 3 && !garaged) {   /* (HM5n2b1: a colonial's garage drive is its pad) */
            const float pw = rng_range(&c->r, 2.6f, 3.0f);
            const int first = chance(&c->r, 0.5f);
            for (int t = 0; t < 2; ++t) {
                const int right = (t == 0) == first;
                const float x0 = right ? u->x1 - pw : u->x0, x1 = x0 + pw;
                if (x0 < u->x0 - HEPS || x1 > u->x1 + HEPS || !rect_clear(g, x0, 0.0f, x1, m->z0 - HEPS, 0.0f)) continue;
                add_site(g, HE_DRIVE, k, x0, 0.0f, x1, m->z0);
                if (chance(&c->r, 0.7f)) {
                    const float cx = 0.5f * (x0 + x1), cz = 0.5f * m->z0;
                    add_site(g, HE_CAR, k, cx - 0.95f, cz - 2.3f, cx + 0.95f, cz + 2.3f);
                }
                if (kind != HB_NONE && g->ngate < HG_MAX_GATE) {
                    HGate *gt = &g->gate[g->ngate++];
                    gt->unit = (int8_t)k; gt->drive = 1; gt->x = 0.5f * (x0 + x1); gt->w = pw;
                    gap0[ng] = x0; gap1[ng++] = x1;
                }
                break;
            }
        }
        /* the front boundary with its gaps (sorted), and the side lines */
        for (int a = 1; a < ng; ++a)
            for (int b = a; b > 0 && gap0[b] < gap0[b - 1]; --b) {
                float t = gap0[b]; gap0[b] = gap0[b - 1]; gap0[b - 1] = t;
                t = gap1[b]; gap1[b] = gap1[b - 1]; gap1[b - 1] = t;
            }
        float x = u->x0;
        for (int a = 0; a < ng; ++a) {
            if (gap0[a] > x) add_bound(g, kind, HBR_FRONT, k, x, 0.0f, gap0[a], 0.0f, h);
            if (gap1[a] > x) x = gap1[a];
        }
        if (u->x1 > x) add_bound(g, kind, HBR_FRONT, k, x, 0.0f, u->x1, 0.0f, h);
        /* the side lines: low between the front gardens, a fence from the house back */
        const int sideKind = c->S->wallH0 > 0.0f && c->front == HB_WALL ? HB_WALL : HB_FENCE;
        const float sideH = sideKind == HB_WALL ? c->wallH : rng_range(&c->r, 1.5f, 1.9f);
        for (int e = 0; e < 2; ++e) {
            if (e == 1 && k + 1 < g->nunit) continue;   /* the next unit draws the line it shares */
            const float lx = e ? u->x1 : u->x0;
            const int role = (e == 0 && k > 0) ? HBR_PARTY : HBR_SIDE;
            const float zs = back_on_line(g, lx, m->z0);
            add_bound(g, kind, role, k, lx, 0.0f, lx, fminf(m->z0, zs), h);
            /* (HM7b1b: the row before draws a side line the two rows share behind their houses) */
            if (zs < u->depth - 0.5f && !(e == 0 && k == 0 && (g->nb & 1))) add_bound(g, sideKind, role, k, lx, zs, lx, u->depth, sideH);
            /* (...from its house front back: in front of that, beside this row's side yard, this row draws it) */
            else if (e == 0 && k == 0 && (g->nb & 1) && fminf(g->nbFront, u->depth) > zs + 0.3f) add_bound(g, sideKind, role, k, lx, zs, lx, fminf(g->nbFront, u->depth), sideH);
        }
        /* (HM7b1b: of two rows back to back, one draws the line between them) */
        if (u->back != HPB_OTHER) add_bound(g, sideKind, HBR_REAR, k, u->x0, u->depth, u->x1, u->depth, sideH);
        /* a shed at the back of a long garden, trees where they stand clear */
        const float rd = u->depth - rear;
        if (c->level < 2 && rd >= 9.0f && chance(&c->r, 0.3f + 0.3f * c->aff)) {
            const float sw = rng_range(&c->r, 1.8f, 2.6f), sd = rng_range(&c->r, 2.0f, 3.0f);
            const int right = chance(&c->r, 0.5f);
            if (sw + 0.8f < u->x1 - u->x0) {
                const float sx0 = right ? u->x1 - 0.4f - sw : u->x0 + 0.4f;
                if (rect_clear(g, sx0, u->depth - 0.4f - sd, sx0 + sw, u->depth - 0.4f, 1.0f))
                    add_site(g, HE_SHED, k, sx0, u->depth - 0.4f - sd, sx0 + sw, u->depth - 0.4f);
            }
        }
        for (int t = 0; t < 2 && c->level < 2; ++t) {
            const int back = t == 0;
            const float room = back ? rd : m->z0;
            if (room < (back ? 9.0f : 5.5f)) continue;
            float r = rng_range(&c->r, 1.5f, back ? 3.0f : 2.0f);
            const float cx = rng_range(&c->r, u->x0 + 0.3f * (u->x1 - u->x0), u->x0 + 0.7f * (u->x1 - u->x0));
            const float cz = back ? rear + rng_range(&c->r, 0.45f, 0.75f) * rd : rng_range(&c->r, 0.35f, 0.6f) * m->z0;
            const float zlo = back ? rear : 0.0f, zhi = back ? u->depth : m->z0;
            r = fminf(r, fminf(fminf(cx - u->x0, u->x1 - cx), fminf(cz - zlo, zhi - cz)) - 0.2f);
            if (r < 1.0f) continue;
            if (rect_clear(g, cx - r, cz - r, cx + r, cz + r, 1.0f)) add_site(g, HE_TREE, k, cx - r, cz - r, cx + r, cz + r);
        }
    }
}

/* ---------------------------------------------------------------------------
 * The driver (section 13.10)
 * ------------------------------------------------------------------------- */

static void init_graph(HCtx *c, const HomePlot *row, int n) {
    HGraph *g = c->g;
    memset(g, 0, sizeof(*g));
    g->seed = row[0].seed;
    g->arch = row[0].arch; g->style = row[0].style; g->region = row[0].region;
    g->affluence = c->aff;
    g->u0 = row[0].u0;
    g->ox = row[0].ox; g->oz = row[0].oz; g->tx = row[0].tx; g->tz = row[0].tz; g->nx = row[0].nx; g->nz = row[0].nz;
    /* section 13.5: a row at most 48 m long (HM1 cuts none longer): drop units until it fits */
    while (n > 1 && row[n - 1].u1 - row[0].u0 > ROW_MAX + 1e-3f) {
        home_repair(g, c->log, "row", "%.1f m long: unit %d dropped", row[n - 1].u1 - row[0].u0, n);
        n--;
    }
    g->nunit = n > HG_MAX_UNITS ? HG_MAX_UNITS : n;
    for (int k = 0; k < g->nunit; ++k) {
        HUnit *u = &g->unit[k];
        u->x0 = row[k].u0 - g->u0; u->x1 = row[k].u1 - g->u0;
        u->depth = row[0].depth; u->front = row[0].front;
        u->seed = row[k].seed; u->door = -1; u->back = row[k].back;
    }
    /* HM7b1b: what lies behind the row, and whether its ends stand against other rows (who draws the lines they share) */
    g->back = row[0].back;
    g->nb = (uint8_t)((row[0].nb & 1) | (row[g->nunit - 1].nb & 2));
    g->nbFront = row[0].nbFront;
}

/* HM5e1's choices for the row, each style's body to its sheet's panel 1, from their own stream: tall rooms, the
 * ground floor (a five-foot way, pilotis), arched doors; China's one-storey rows are hutong courtyards under grey
 * tile, its taller ones flat concrete blocks. */
static void choose_row_hm5e(HCtx *c) {
    const HStyleDef *S = c->S;
    HGraph *g = c->g;
    if (S->storeyH0 > 0.0f) g->storeyH = rng_range(&c->r5, S->storeyH0, S->storeyH1);
    c->arched = chance(&c->r5, S->arched);
    c->bayGable = S->bayGable > 0.0f && chance(&c->r5, S->bayGable);   /* (only a style with them draws: the rest's streams untouched) */
    c->ground = -1;
    c->groundD = 0.0f;
    const float x = rng_float(&c->r5);
    if (x < S->arcade) { c->ground = HP_ARCADE; c->groundD = rng_range(&c->r5, 1.6f, 2.1f); }
    else if (x < S->arcade + S->pilotis && c->depth >= 8.0f) {
        /* the pilotis deep enough for a car (4.6 m and a margin), a core of 2.8 m at least behind for the stair and door */
        c->ground = HP_PILOTIS;
        c->groundD = fminf(6.2f, c->depth - rng_range(&c->r5, 2.8f, 3.6f));
        if (c->groundD < 5.0f) { c->ground = -1; c->groundD = 0.0f; }
    }
    if (g->style == HS_CHINA && c->level < 2) c->roof = c->P[0].storeys <= 1 ? HR_GABLE : HR_FLAT;
    /* HM5b2a: Korea's one-storey rows are hanok (the sheet's panel 4): tiled, hipped or gabled, deep eaves, no pilotis */
    if (g->style == HS_KOREA && c->P[0].storeys <= 1) {
        c->roof = chance(&c->r5, 0.6f) ? HR_HIP : HR_GABLE;
        c->pitch = rng_range(&c->r5, 28.0f, 34.0f);
        c->eave = rng_range(&c->r5, 0.6f, 0.9f);
        c->ground = -1;
        c->groundD = 0.0f;
    }
    /* HM5d2: the tenement's bays (its sheet's panel 1): under pyramid caps on most rows (else flat under the cornice, the
     * brownstone's), in pairs either side of each door or at the party walls beside the next close's; the caps' pitch */
    if (S->bayPair) {
        c->bayCap = chance(&c->r5, S->bayCap);
        c->bayOuter = chance(&c->r5, 0.4f);
        c->capPitch = rng_range(&c->r5, 50.0f, 58.0f);
        c->capRise = rng_range(&c->r5, 0.5f, 0.9f);
    }
}

/* HM5n2: North America's choices for the row (their sheets' panel 1), from their own stream: the craftsman's storey and a
 * half and its veranda's roof; the mid-century's roofs (a low front gable over its glazed gable, a low hip, flat under deep
 * eaves); carports; chimney masses. */
static void choose_row_na(HCtx *c) {
    const HStyleDef *S = c->S;
    HGraph *g = c->g;
    c->knee = 0.0f; c->porchGable = 0; c->carport = 0; c->mass = 0; c->xgable = 0; c->bellGable = c->tower = c->loggia = 0;
    c->design = 0;
    if (c->level >= 2 || g->region != PLAN_REGION_NA) return;
    if (S->knee1 > 0.0f && c->P[0].storeys == 1) c->knee = rng_range(&c->r6, S->knee0, S->knee1);
    if (g->style == HS_CRAFTSMAN) c->porchGable = chance(&c->r6, 0.35f);
    if (g->style == HS_MIDCENTURY) {
        if (c->roof == HR_GABLE) { c->pitch = rng_range(&c->r6, 12.0f, 18.0f); c->eave = rng_range(&c->r6, 0.8f, 1.2f); }
        else if (c->roof == HR_FLAT) c->eave = rng_range(&c->r6, 0.9f, 1.5f);
    }
    c->carport = chance(&c->r6, S->carport);
    c->mass = g->arch == HOME_DETACHED && chance(&c->r6, S->chimMass);
    /* HM5n2b1: the colonial's front gable (its sheet's panel 1) on most detached side-gabled rows; dormers on the rest (the kit's,
     * panels 2, 4, 6) */
    c->xgable = g->style == HS_BUILDERCOLONIAL && g->arch == HOME_DETACHED && chance(&c->r6, 0.6f);
    /* HM5n2b2: the Spanish's (its sheet's panels 1, 2, 5): a bell tower on about one detached house in eight, a round tower on one
     * in twelve (the user's: the original house's); a bell gable on most of the rest's street gables; a recessed porch widened to a
     * loggia behind an arcade on three rows in seven (the arcade on 0.6 of fronts with the projecting ones) */
    if (g->style == HS_SPANISH) {
        const float t = rng_float(&c->r6);
        if (g->arch == HOME_DETACHED) c->tower = t < 0.12f ? HWING_TOWER : t < 0.2f ? HWING_DRUM : 0;
        /* (most on one storey, as panel 1's; a two-storey street gable carried up reads Dutch: fewer) */
        if (!c->tower && g->arch == HOME_DETACHED && chance(&c->r6, c->P[0].storeys <= 1 ? 0.7f : 0.25f))
            c->bellGable = chance(&c->r6, 0.75f) ? HBG_CURVED : HBG_STEPPED;
        c->loggia = chance(&c->r6, 0.43f);
    }
    /* HM5n2c: the triple-decker's storeys (a flat a floor, its sheet's panel 1), a gabled main's knee wall under its pediment's
     * level cornice (over the top floor's windows); the brownstone's tall rooms (its sheet's panel 1: tall sashes, the arched
     * double doors) */
    if (g->style == HS_TRIPLEDECKER) {
        g->storeyH = rng_range(&c->r6, 2.85f, 3.0f);
        if (c->roof == HR_GABLE) c->knee = rng_range(&c->r6, 0.65f, 0.85f);
    }
    if (g->style == HS_ROWHOUSE) g->storeyH = rng_range(&c->r6, 3.15f, 3.35f);
    /* HM10b2a: the owner's design (home_design.c), drawn by hash (no stream moves): a built one may change the body; the
     * triple-decker's 2-6 a flat roof, its deck at the old wall plate (the knee wall kept as the roof's depth: the top floor
     * unchanged, the roof line where the old eaves were and the parapet over them: the panels') */
    g->unit[0].design = (uint8_t)home_design_draw(g, 0);
    if (c->redraw) g->unit[0].design = (uint8_t)(c->redraw - 1);   /* (HM10b3b3: drawn again for the design built on it) */
    c->design = home_unit_design(g, 0);
    if (g->style == HS_TRIPLEDECKER && c->design) {
        if (c->knee <= 0.0f) c->knee = 0.65f + 0.2f * hash_float(hash_combine(g->unit[0].seed, 0xD5E0u));
        c->roof = HR_FLAT;
    }
    /* HM10b3a: the colonial's designs at levels 0-1 alone (the plain house of level 2 is the house as built's last resort) */
    if (g->style == HS_BUILDERCOLONIAL && c->level >= 2) { g->unit[0].design = 0; c->design = 0; }
    /* ...its 2 and 3 on the sheet's two-storey house alone (COL2's grid over the first floor, COL3's room on it) */
    /* (a one-storey house's owner draws again among the others, 4-6: three in five retrofitted still) */
    if (g->style == HS_BUILDERCOLONIAL && (c->design == 2 || c->design == 3) && c->P[0].storeys < 2) {   /* (forced: as built) */
        g->unit[0].design = home_design_forced(g->style) ? 0 : (uint8_t)(4 + (int)(hash_float(hash_combine(g->unit[0].seed, 0x1C2A1u)) * 3.0f) % 3);
        c->design = home_unit_design(g, 0);
    }
    /* ...the breeze tower (its sheet's panel 2): side-gabled, no front gable, its two dormers in its place (home_character.c) */
    if (g->style == HS_BUILDERCOLONIAL && c->design == 2) { c->xgable = 0; if (c->roof == HR_HIP) c->roof = HR_GABLE; c->pitch = fmaxf(c->pitch, 40.0f); }
    /* ...the stone mass's (panel 3): side-gabled, the far end hipped and its front gable built out (build_detached: col3_*) */
    if (g->style == HS_BUILDERCOLONIAL && c->design == 3 && c->roof == HR_HIP) c->roof = HR_GABLE;
    /* ...and both its panels 2 and 3 keep the portico (the house as built's, panel 1: no flat hood in its place) */
    if (g->style == HS_BUILDERCOLONIAL && (c->design == 2 || c->design == 3) && c->level < 2) c->porch = HP_OPEN;
    /* HM10b3b1: the sunroom (panel 4) on the sheet's two-storey house alone (its room at the first floor: a one-storey house's
     * owner draws again, 5 or 6); side-gabled with its front gable (the panel's, the room's box at its rake), hipped at the
     * room's end (build_detached), the portico kept */
    if (g->style == HS_BUILDERCOLONIAL && c->design == 4 && c->P[0].storeys < 2) {
        g->unit[0].design = home_design_forced(g->style) ? 0 : (uint8_t)(5 + (int)(hash_float(hash_combine(g->unit[0].seed, 0x1C2A4u)) * 2.0f) % 2);
        c->design = home_unit_design(g, 0);
    }
    if (g->style == HS_BUILDERCOLONIAL && c->design == 4 && c->level < 2) { if (c->roof == HR_HIP) c->roof = HR_GABLE; c->xgable = 1; c->porch = HP_OPEN; }
    /* HM10b3b2: the arch (panel 5) on the sheet's two-storey house alone (the box across its opening at the first floor, the
     * arched window over it): a one-storey house's owner draws again (6); hipped (the mock-up's), no front gable (the frame is
     * its gable), pitched at 35 degrees at least so the frame's gable rises to the ridge at its own pitch; no portico
     * (front_features: the frame's reveal shelters the door) */
    if (g->style == HS_BUILDERCOLONIAL && c->design == 5 && c->P[0].storeys < 2) {
        g->unit[0].design = home_design_forced(g->style) ? 0 : 6;
        c->design = home_unit_design(g, 0);
    }
    if (g->style == HS_BUILDERCOLONIAL && c->design == 5 && c->level < 2) {
        c->roof = HR_HIP; c->xgable = 0; c->pitch = fmaxf(c->pitch, 35.0f); c->mass = 0;
        /* (set back for the frame and its low walls in the front yard where the plot's depth allows: the house behind its
         * neighbours' line, as its owners rebuilt it) */
        HUnit *u = &g->unit[0];
        const float need = c->Y->proj + COL5_OUT + COL5_WALL_PAST + 0.25f;   /* (a margin over build_detached's test) */
        if (u->front < need && u->depth - need - c->Y->rearMin >= COL5_WING_SET + COL5_WING_BACK + COL5_WING_MIN) {
            u->front = need;
            c->depth = fmaxf(MIN_DEPTH, fminf(c->depth, u->depth - u->front - c->Y->rearMin));
        }
    }
    /* HM10b3b3: the pylons (panel 6) on the sheet's two-storey house alone (the beams under the first floor's sills): a
     * one-storey house's owner keeps the house as built; side-gabled, its roof sloping front to back only (the board's round 3:
     * not the mock-up's hip), no front gable, no chimney mass; no portico
     * (front_features: the door under the porch's lean-to); set back for the porch where the plot's depth allows */
    if (g->style == HS_BUILDERCOLONIAL && c->design == 6 && c->P[0].storeys < 2) { g->unit[0].design = 0; c->design = 0; }
    /* HM10b4a1: the craftsman's added storey (panel 2) on the sheet's storey and a half (its panel 1's house: the gable's rooms in
     * its roof, its deck over them), a two-storey plot's house built so for it (build_detached; its block two storeys, as the
     * user's design 6 makes its house two full storeys); front-gabled, the veranda across the front under its lean-to
     * (front_features), no chimney mass (build_detached: no stack where the deck and the block stand) */
    if (g->style == HS_CRAFTSMAN && c->design == 2 && c->knee <= 0.0f && S->knee1 > 0.0f) c->knee = rng_range(&c->r6, S->knee0, S->knee1);
    if (g->style == HS_CRAFTSMAN && c->design == 2) {
        c->roof = HR_GABLE; c->porchGable = 0; c->porch = HP_VERANDA; c->mass = 0;
        /* (set back for the veranda and its steps where the plot's depth allows, as the colonial's 5 and 6) */
        HUnit *u = &g->unit[0];
        const float need = c->Y->proj + 0.28f * fmaxf(0.0f, ceilf(g->plinth / 0.18f) - 1.0f) + CR2_YARD + 0.25f;
        if (u->front < need && u->depth - need - c->Y->rearMin >= CR2_BACK + 4.5f) {
            u->front = need;
            c->depth = fmaxf(MIN_DEPTH, fminf(c->depth, u->depth - u->front - c->Y->rearMin));
        }
    }
    /* HM10b4a2: the craftsman's cantilever and service column (panel 6): two full storeys whatever its plot's (build_detached), a
     * flat roof open under its eave slab (roof_main), the veranda across the front (front_features), the annexe (its garage)
     * beside it; no chimney mass, no knee; set back for the veranda and its steps where the plot's depth allows */
    if (g->style == HS_CRAFTSMAN && c->design == 6 && c->level < 2) {
        c->roof = HR_FLAT; c->porchGable = 0; c->porch = HP_VERANDA; c->mass = 0; c->knee = 0.0f; c->garage = 1; c->carport = 0; c->pad = 0;
        HUnit *u = &g->unit[0];
        const float need = c->Y->proj + 0.28f * fmaxf(0.0f, ceilf(g->plinth / 0.18f) - 1.0f) + CR6_VER1 + 0.25f;
        if (u->front < need && u->depth - need - c->Y->rearMin >= fmaxf(CR6_DEPTH_MIN, CR6_ANX_SET + CR6_ANX_D) + 0.5f) {
            u->front = need;
            c->depth = fmaxf(MIN_DEPTH, fminf(c->depth, u->depth - u->front - c->Y->rearMin));
        }
    }
    /* HM10b4b: the craftsman's cantilevered section (panel 3) on the sheet's storey and a half (a two-storey plot's house built so
     * for it: build_detached), front-gabled, the veranda under the section (front_features), no garage, no chimney mass; set back
     * for the veranda and its steps where the plot's depth allows */
    if (g->style == HS_CRAFTSMAN && c->design == 3 && c->level < 2) {
        if (c->knee <= 0.0f && S->knee1 > 0.0f) c->knee = rng_range(&c->r6, S->knee0, S->knee1);
        c->roof = HR_GABLE; c->porchGable = 0; c->porch = HP_VERANDA; c->mass = 0; c->garage = 0; c->carport = 0; c->pad = 0;
        HUnit *u = &g->unit[0];
        const float need = c->Y->proj + 0.28f * fmaxf(0.0f, ceilf(g->plinth / 0.18f) - 1.0f) + CR3_VER1 + 0.25f;
        if (u->front < need && u->depth - need - c->Y->rearMin >= CR3_DEPTH_MIN + 0.5f) {
            u->front = need;
            c->depth = fmaxf(MIN_DEPTH, fminf(c->depth, u->depth - u->front - c->Y->rearMin));
        }
    }
    /* HM10b4b: the craftsman's attic room and glazed gable (panel 4) on one storey at CR4_PITCH, no knee wall (its rooms the
     * attic room's), front-gabled, the flat veranda (front_features), no garage, no chimney mass; set back for the veranda and its
     * steps and as deep as the stack behind the room needs where the plot allows */
    /* HM10b4b: the craftsman's half-round bay (panel 5): one storey hipped at CR5_PITCH, no knee wall, the veranda under the
     * main's roof (front_features), no garage, no chimney mass; set back for the veranda and its steps, deep enough for the plant
     * base where the plot allows */
    if (g->style == HS_CRAFTSMAN && c->design == 5 && c->level < 2) {
        c->knee = 0.0f; c->pitch = CR5_PITCH; c->eave = CR5_OV;
        c->roof = HR_HIP; c->porchGable = 0; c->porch = HP_VERANDA; c->mass = 0; c->garage = 0; c->carport = 0; c->pad = 0;
        HUnit *u = &g->unit[0];
        const float need = c->Y->proj + 0.28f * fmaxf(0.0f, ceilf(g->plinth / 0.18f) - 1.0f) + CR5_VER + 0.35f;
        if (u->front < need && u->depth - need - c->Y->rearMin >= CR5_DEPTH_MIN + 0.5f) u->front = need;
        const float room = u->depth - u->front - c->Y->rearMin;
        if (c->depth < CR5_DEPTH_MIN && room >= CR5_DEPTH_MIN) c->depth = CR5_DEPTH_MIN + fminf(0.5f, room - CR5_DEPTH_MIN);
        c->depth = fmaxf(MIN_DEPTH, fminf(c->depth, room));
    }
    if (g->style == HS_CRAFTSMAN && c->design == 4 && c->level < 2) {
        c->knee = 0.0f; c->pitch = CR4_PITCH;
        c->roof = HR_GABLE; c->porchGable = 0; c->porch = HP_VERANDA; c->mass = 0; c->garage = 0; c->carport = 0; c->pad = 0;
        HUnit *u = &g->unit[0];
        const float need = c->Y->proj + 0.28f * fmaxf(0.0f, ceilf(g->plinth / 0.18f) - 1.0f) + CR4_VER1 + 0.25f;
        if (u->front < need && u->depth - need - c->Y->rearMin >= CR4_DEPTH_MIN + 0.5f) u->front = need;
        const float room = u->depth - u->front - c->Y->rearMin;
        if (c->depth < CR4_DEPTH_MIN && room >= CR4_DEPTH_MIN) c->depth = CR4_DEPTH_MIN + fminf(0.4f, room - CR4_DEPTH_MIN);
        c->depth = fmaxf(MIN_DEPTH, fminf(c->depth, room));
    }
    if (g->style == HS_BUILDERCOLONIAL && c->design == 6 && c->level < 2) {
        c->roof = HR_GABLE; c->xgable = 0; c->mass = 0;
        HUnit *u = &g->unit[0];
        const float need = c->Y->proj + COL6_PZ + COL6_PY_Z1 + COL6_BM_PAST + 0.35f;   /* (the beams' fronts, a margin) */
        if (u->front < need && u->depth - need - c->Y->rearMin >= 8.0f) {
            u->front = need;
            c->depth = fmaxf(MIN_DEPTH, fminf(c->depth, u->depth - u->front - c->Y->rearMin));
        }
    }
}

static void choose_row(HCtx *c) {
    const HStyleDef *S = c->S;
    HGraph *g = c->g;
    g->storeyH = rng_range(&c->r, 2.7f, 3.0f);
    g->plinth = rng_range(&c->r, S->plinth0, S->plinth1);
    c->roof = wpick(&c->r, S->roof, HR_COUNT);
    if (c->roof == HR_LEAN) c->roof = HR_GABLE;
    c->pitch = rng_range(&c->r, S->pitch0, S->pitch1);
    c->eave = rng_range(&c->r, S->eave0, S->eave1);
    c->depth = rng_range(&c->r, S->depth0, S->depth1);
    if (g->arch == HOME_TERRACE) c->depth += rng_range(&c->r, 0.0f, 1.0f);
    c->porch = wpick(&c->r, S->porch, HP_COUNT);
    c->bay = chance(&c->r, S->bay);
    c->bay2 = chance(&c->r, S->bay2);
    c->canted = chance(&c->r, S->canted);
    c->outrig = g->arch == HOME_TERRACE && chance(&c->r, S->outrigger);
    c->outrigGable = chance(&c->r, 0.6f);
    c->garage = g->arch != HOME_TERRACE && chance(&c->r, S->garage + 0.3f * (c->aff - 0.5f));
    c->front = wpick(&c->r, S->bound, HB_COUNT);
    c->wallH = S->wallH0 > 0.0f ? rng_range(&c->r, S->wallH0, S->wallH1) : rng_range(&c->r, 0.6f, 1.2f);
    /* a row that parks in its front yard has no garage wing (HM2b) */
    c->pad = c->P[0].pad;
    /* (HM5n2b1: but a colonial's garage wing stands back from a front yard deep enough to park in: its drive the pad: its
     * sheet's panel 1) */
    if (c->pad && !(g->style == HS_BUILDERCOLONIAL && g->arch == HOME_DETACHED)) c->garage = 0;
    /* the main no deeper than the plot leaves between the front yard and the rear (HM2b: tight plots) */
    const float room = g->unit[0].depth - g->unit[0].front - c->Y->rearMin;
    if (c->depth > room) c->depth = fmaxf(MIN_DEPTH, room);
    /* level 1 drops the optional parts, level 2 is the plain form (section 13.10) */
    if (c->level >= 1) { c->garage = 0; c->outrig = 0; }
    /* the span (the shorter side) stays within 12 m: a main wider than that is no deeper (section 13.5) */
    if (g->arch != HOME_DETACHED && c->depth > SPAN_MAX) c->depth = SPAN_MAX;
    if (c->level >= 2) {
        c->bay = 0;
        c->roof = S->roof[HR_GABLE] + S->roof[HR_HIP] > 0.0f ? HR_GABLE : HR_FLAT;
        c->depth = fminf(c->depth, 9.0f);
        c->porch = HP_CANOPY;
    }
    choose_row_hm5e(c);
    choose_row_na(c);
}

/* The simplest valid house (after level 2): the plain main at the least clearances, a canopy and a path. */
static void build_simplest(HCtx *c) {
    HGraph *g = c->g;
    c->level = 3;
    c->r = rng_make(hash_combine(g->seed, 0x5133u));
    c->r5 = rng_make(hash_combine(g->seed, 0x5134u));
    c->r6 = rng_make(hash_combine(g->seed, 0x5135u));
    c->knee = 0.0f; c->porchGable = c->carport = c->mass = c->xgable = c->bellGable = c->tower = c->loggia = 0;
    c->design = 0;
    c->ground = -1;
    c->arched = 0;
    g->storeyH = c->S->storeyH0 > 0.0f ? 0.5f * (c->S->storeyH0 + c->S->storeyH1) : 2.85f;
    g->plinth = 0.3f;
    c->roof = c->S->roof[HR_GABLE] + c->S->roof[HR_HIP] > 0.0f ? HR_GABLE : HR_FLAT;
    c->pitch = fmaxf(30.0f, c->S->minPitch);
    c->eave = 0.3f;
    c->porch = HP_CANOPY;
    c->bay = c->garage = c->outrig = 0;
    c->front = HB_NONE;
    const HUnit *u = &g->unit[0];
    c->pad = 0;
    for (int k = 0; k < g->nunit; ++k) g->unit[k].front = fmaxf(c->Y->frontMin, fminf(g->unit[k].front, g->unit[k].depth - c->Y->rearMin - MIN_DEPTH));
    c->depth = fminf(9.0f, u->depth - g->unit[0].front - c->Y->rearMin);
    if (g->arch == HOME_TERRACE) build_terrace(c);
    else if (g->arch == HOME_SEMI && g->nunit == 2) build_semi(c);
    else build_detached(c);
}

void home_repair_all(HGraph *g, int level, BLog *log);

void home_build(const HomePlot *row, int n, float affluence, HGraph *g, BLog *log) { home_build_at(row, n, affluence, 0, g, log); }

/* HM10b3b3: the colonial's design 6 changes its house's body (hipped, its door off the middle, no portico): a house whose
 * design went to 6 after it was built for another (2-5 refused where their pieces won't stand), or from 6 to the house as
 * built (its tower or porch refused), is drawn again at the same level for the design it ends with (6 then the house as
 * built at most: twice a level, four times in all) */
static int col_redraw(HCtx *c, int drawn) {
    HGraph *g = c->g;
    if (g->style != HS_BUILDERCOLONIAL || g->arch != HOME_DETACHED || c->level >= 2 || c->redraws >= 4 || g->nunit < 1) return 0;
    const int fin = home_unit_design(g, 0);
    if (fin == drawn || (fin != 6 && drawn != 6)) return 0;
    blog_printf(c->log, "  design %d drawn, %d built: the house drawn again for it\n", drawn, fin);
    c->redraw = fin + 1;
    c->redraws++;
    return 1;
}

void home_build_at(const HomePlot *row, int n, float affluence, int first, HGraph *g, BLog *log) {
    if (n > 0 && row[0].arch == HOME_LOCKUP) { home_lockup_build(row, n, affluence, g); return; }   /* HM7b3 */
    if (n > 0 && home_arch_block(row[0].arch)) { home_block_build(row, n, affluence, first, g, log); return; }   /* HM8a */
    HCtx c;
    memset(&c, 0, sizeof(c));
    c.g = g; c.log = log; c.P = row; c.aff = affluence;
    c.S = home_style_def(row[0].style);
    c.Y = home_yard(row[0].region);
    blog_printf(log, "home %08x: %s, %s (%s), %d plot%s, %.1f m by %.1f, front garden %.1f, %d storeys\n", row[0].seed,
                n > 0 && row[0].arch == HOME_TERRACE ? "terrace" : row[0].arch == HOME_SEMI ? "semi" : "detached",
                home_style_name(row[0].style), plan_region_code(row[0].region), n, n == 1 ? "" : "s",
                n > 0 ? row[n - 1].u1 - row[0].u0 : 0.0f, n > 0 ? row[0].depth : 0.0f, n > 0 ? row[0].front : 0.0f, n > 0 ? row[0].storeys : 0);
    if (n <= 0) { memset(g, 0, sizeof(*g)); g->empty = 1; return; }
    for (int level = first; level < 3; ++level) {
        c.level = level;
        c.r = rng_make(hash_combine(hash_combine(row[0].seed, 0x40E5u), (uint32_t)level));   /* stream(seed, "home", level) */
        c.r5 = rng_make(hash_combine(hash_combine(row[0].seed, 0x45E1u), (uint32_t)level));  /* HM5e1's choices */
        c.r6 = rng_make(hash_combine(hash_combine(row[0].seed, 0x45E2u), (uint32_t)level));  /* HM5n2's */
        init_graph(&c, row, n);
        choose_row(&c);
        const int drawn = c.design;
        blog_printf(log, " level %d: %s roof at %.0f deg, main %.1f m deep%s%s%s\n", level, home_roof_name(c.roof), c.pitch, c.depth,
                    c.garage ? ", garage" : "", c.bay ? ", bays" : "", c.outrig ? ", outriggers" : "");
        int built = g->arch == HOME_TERRACE ? build_terrace(&c) : g->arch == HOME_SEMI ? build_semi(&c) : build_detached(&c);
        if (c.redrawNow) {   /* HM10b3b3: sent to 6 as it was built: drawn again for it */
            c.redrawNow = 0;
            if (c.redraws < 4) { c.redraws++; blog_printf(log, "  design %d drawn, sent to %d: the house drawn again for it\n", drawn, c.redraw - 1); --level; continue; }
        }
        if (!built) { blog_printf(log, "  rejected fit: the proposal does not fit its plots\n"); continue; }
        home_repair_all(g, level, log);
        home_balconies(g, level, log);
        lay_site(&c);
        home_bounds(g, level, log);   /* HM5e3 */
        home_inserts(g, level, log);  /* HM5c2 */
        if (col_redraw(&c, drawn)) { --level; continue; }   /* HM10b3b3 */
        home_back_gates(g, level, log);   /* HM7b1b */
        home_things(g);               /* HM7b2 */
        home_yards(g);                /* HM7a */
        if (home_validate(g, log)) {
            g->level = (uint8_t)level;
            g->attempts = level + 1;
            blog_printf(log, " accepted at level %d: %d volumes, %d doors, %d chimneys, %d repairs\n", level, g->nvol, g->ndoor, g->nchim, g->repairs);
            return;
        }
        blog_printf(log, "  reject: retrying at level %d\n", level + 1);
    }
    init_graph(&c, row, n);
    build_simplest(&c);
    home_repair_all(g, 3, log);
    lay_site(&c);
    home_bounds(g, 3, log);
    home_inserts(g, 3, log);
    home_back_gates(g, 3, log);
    home_things(g);
    home_yards(g);
    g->attempts = 4;
    g->level = 3;
    if (home_validate(g, log)) { blog_printf(log, " accepted the simplest: %d volumes\n", g->nvol); return; }
    blog_printf(log, " no house: the plot is left a garden\n");
    const int nu = g->nunit;
    memset(g, 0, sizeof(*g));
    g->seed = row[0].seed; g->arch = row[0].arch; g->style = row[0].style; g->region = row[0].region;
    g->nunit = nu; g->empty = 1; g->attempts = 4; g->level = 3; g->affluence = c.aff;
}

void home_to_world(const HGraph *g, float x, float z, double *wx, double *wz) {
    const double u = (double)x + g->u0;
    *wx = g->ox + u * g->tx + (double)z * g->nx;
    *wz = g->oz + u * g->tz + (double)z * g->nz;
}
