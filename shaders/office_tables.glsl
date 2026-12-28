#ifndef OFFICE_TABLES_GLSL
#define OFFICE_TABLES_GLSL
/* What the office floors' pieces are made of (src/gen/pmodel_office.c, src/office/kit.c): for the floor as it is drawn
 * (city/office.glsl) and for the rays its light is gathered by (probe/scene.glsl). Needs common.glsl. */

const uint PMAT_OFFICE = 94u;   // src/gen/pmodel.h
const uint OM_SCREEN = 14u, OM_SOFA = 15u, OM_PRINT = 16u, OM_RUG = 17u, OM_TROFFER = 18u, OM_GLOW = 19u, OM_METAL = 20u, OM_MUG = 21u, OM_PLAIN = 22u,
           OM_GLASS = 23u, OM_LEAF = 24u, OM_BARK = 30u, OM_TABLE_LAMP = 40u, OM_SHADE = 41u, OM_LIFT = 42u,
           OM_NIXIE = 43u, OM_NIXIE_SCREW = 46u, OM_NIXIE_TUBE = 47u, OM_SIGN = 51u,
           OM_FINISH = 64u;   // and + a finish of OM_PLAIN's: a piece of that, whatever the instance's part
// each piece's material, its first look's
const int OFFICE_PBR[19] = int[19](PBR_OFFICE_CHAIR_0, PBR_OFFICE_DESK_0, PBR_OFFICE_COMPUTER, PBR_OFFICE_LAMP, PBR_OFFICE_PARTITION,
    PBR_OFFICE_FILING_CABINET, PBR_OFFICE_BLACKBOARD, PBR_OFFICE_INTRAY, PBR_OFFICE_PHONE, PBR_OFFICE_FOUNTAIN_PEN, PBR_OFFICE_ARMCHAIR,
    PBR_OFFICE_PRINTER, PBR_OFFICE_SIDE_TABLE, PBR_OFFICE_CONFERENCE_TABLE, PBR_OFFICE_SCREEN, PBR_SOFA, PBR_OFFICE_PRINT, PBR_OFFICE_RUG,
    PBR_LIGHT_FIXTURE);
/* OM_PLAIN's finishes by the instance's part (OFFICE_PLAIN_*): colour and roughness, then metalness, the authored grain it takes
 * (-1: none) and how much larger than life that is laid. The colours are the kit's (src/office/kit.c). */
const uint OF_CARPET = 0u, OF_FLOOR = 6u, OF_SLAB = 7u, OF_CORE = 8u, OF_CONCRETE = 9u, OF_DUCT = 10u, OF_TRAY = 11u, OF_PIPE = 12u, OF_WIRE = 13u,
           OF_MULLION = 14u, OF_DOOR = 15u, OF_STEEL = 16u, OF_MARBLE = 17u, OF_CANVAS = 18u, OF_POT = 24u, OF_SOIL = 25u, OF_WOOD = 4u,
           OF_TRUNK = 26u, OF_TILE = 27u, OF_TEE = 28u, OF_EDGE = 29u,
           OF_STONE = 30u, OF_CLAD = 31u, OF_GLAZED = 32u, OF_COUNT = 33u;   // (stone and cladding: the tower's lobby's, city/lobby.glsl; these colours are for the probes' rays)
const vec4 OFFICE_PLAIN[33] = vec4[33](
    vec4(0.075, 0.08, 0.09, 0.95), vec4(0.42, 0.40, 0.37, 0.8), vec4(0.55, 0.54, 0.52, 0.9), vec4(0.03, 0.03, 0.033, 0.4), vec4(0.09, 0.06, 0.04, 0.4), vec4(0.62, 0.60, 0.56, 0.4),
    vec4(0.16, 0.152, 0.142, 0.55), vec4(0.07, 0.07, 0.075, 0.9), vec4(0.16, 0.15, 0.14, 0.85), vec4(0.13, 0.125, 0.115, 0.85), vec4(0.50, 0.50, 0.50, 0.42), vec4(0.22, 0.22, 0.23, 0.5),
    vec4(0.35, 0.05, 0.04, 0.4), vec4(0.02, 0.02, 0.02, 0.6), vec4(0.04, 0.04, 0.045, 0.38), vec4(0.10, 0.07, 0.05, 0.45), vec4(0.50, 0.48, 0.45, 0.3), vec4(0.05, 0.045, 0.04, 0.15),
    vec4(0.62, 0.58, 0.50, 0.7), vec4(0.03, 0.03, 0.035, 0.7), vec4(0.55, 0.14, 0.06, 0.7), vec4(0.65, 0.38, 0.10, 0.7), vec4(0.08, 0.16, 0.25, 0.7), vec4(0.20, 0.05, 0.16, 0.7),
    vec4(0.06, 0.06, 0.065, 0.45), vec4(0.035, 0.024, 0.016, 0.95),
    vec4(0.40, 0.40, 0.41, 0.5), vec4(0.10, 0.098, 0.094, 0.9), vec4(0.20, 0.20, 0.20, 0.5), vec4(0.22, 0.21, 0.20, 0.85),
    vec4(0.09, 0.085, 0.08, 0.25), vec4(0.07, 0.065, 0.06, 0.3), vec4(0.52, 0.52, 0.50, 0.25));
const float OFFICE_METAL[33] = float[33](0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 1.0, 1.0, 0.0, 0.0, 0.0, 0.0, 1.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0);
const int OFFICE_GRAIN[33] = int[33](PBR_CARPET, PBR_PLASTER, PBR_PLASTER, -1, PBR_WOOD_MID, -1, PBR_HOUSE_CONCRETE_CAST, PBR_CONCRETE_BOARD, PBR_PLASTER, PBR_CONCRETE_BOARD,
    PBR_KIT_GALV, PBR_PAINTED_STEEL, PBR_PAINTED_STEEL, -1, -1, PBR_WOOD_DARK, PBR_SMOOTH_STEEL, PBR_MARBLE_DARK, PBR_FABRIC, PBR_FABRIC, PBR_FABRIC, PBR_FABRIC, PBR_FABRIC, PBR_FABRIC,
    PBR_GRANITE, PBR_MULCH, PBR_PAINTED_STEEL, PBR_PLASTER, -1, PBR_PLASTER, -1, -1, PBR_FLOOR_TILE);
const float OFFICE_KELVIN[4] = float[4](2700.0, 3000.0, 4000.0, 6500.0);
// the same at luminance 1 (kit.c kelvin_unit): what the fittings shed
const vec3 OFFICE_TINT[4] = vec3[4](vec3(1.4725, 0.9130, 0.4712), vec3(1.3580, 0.9370, 0.5703), vec3(1.1594, 0.9739, 0.7884), vec3(0.9650, 1.0065, 1.0377));
const vec2 OFFICE_CELL = vec2(8.0, 496.0) / 512.0;   // an atlas cell's margin and its image, of the cell (tools/office_pack.py)
// the shares of a pane's glass that let the light through and that the film of dust on it scatters
const vec3 OFFICE_GLASS = vec3(0.90, 0.92, 0.91);

// Where uv lies in cell k of an atlas of grid cells.
vec2 officeCell(vec2 uv, uint k, uvec2 grid) {
    k = min(k, grid.x * grid.y - 1u);
    return (vec2(k % grid.x, k / grid.x) + OFFICE_CELL.x + clamp(uv, 0.0, 1.0) * OFFICE_CELL.y) / vec2(grid);
}

#endif
