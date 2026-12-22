// The houses' palettes (src/gen/home_shell.c's finishes pick their entries): included by shaders/city/house.glsl
// (the shells) and shaders/proxy/proxy.frag (the far rows' prisms), so a house keeps its colours as it hands over.
// Needs house_surf.h's HW_* and HRM_* (common.glsl).

// The palettes (linear albedo): the walls' by finish, the roofs', the trim's, doors' and garage doors'.
const vec3 H_BRICK[8] = vec3[](vec3(0.30, 0.11, 0.07), vec3(0.20, 0.08, 0.055), vec3(0.36, 0.15, 0.08), vec3(0.42, 0.33, 0.20),
                               vec3(0.19, 0.11, 0.075), vec3(0.075, 0.068, 0.068), vec3(0.24, 0.24, 0.23), vec3(0.50, 0.44, 0.33));
const vec3 H_RENDER[16] = vec3[](vec3(0.66, 0.64, 0.60), vec3(0.64, 0.57, 0.44), vec3(0.60, 0.54, 0.44), vec3(0.46, 0.46, 0.45),
                                 vec3(0.36, 0.34, 0.31), vec3(0.56, 0.46, 0.31), vec3(0.56, 0.36, 0.13), vec3(0.50, 0.22, 0.12),
                                 vec3(0.64, 0.43, 0.31), vec3(0.62, 0.38, 0.38), vec3(0.40, 0.50, 0.58), vec3(0.42, 0.52, 0.40),
                                 vec3(0.66, 0.56, 0.20), vec3(0.20, 0.45, 0.45), vec3(0.48, 0.40, 0.55), vec3(0.38, 0.33, 0.27));
const vec3 H_SIDING[12] = vec3[](vec3(0.66, 0.66, 0.63), vec3(0.62, 0.57, 0.45), vec3(0.64, 0.58, 0.34), vec3(0.36, 0.42, 0.33),
                                 vec3(0.25, 0.32, 0.42), vec3(0.40, 0.41, 0.41), vec3(0.16, 0.17, 0.18), vec3(0.34, 0.09, 0.07),
                                 vec3(0.42, 0.53, 0.62), vec3(0.50, 0.42, 0.30), vec3(0.10, 0.20, 0.13), vec3(0.24, 0.15, 0.09));
// limestone, blond sandstone, brownstone, red sandstone (HM5d2, the tenements'; granite until then, unused); the brownstone
// warmed to its sheet's brown sandstone (HM5n2c: it was a dark chocolate, the rowhouse's alone)
const vec3 H_STONE[4] = vec3[](vec3(0.52, 0.47, 0.37), vec3(0.48, 0.36, 0.24), vec3(0.31, 0.19, 0.125), vec3(0.40, 0.18, 0.12));
// HM10b3b2: the dressed stone's (HWS_ASHLAR): house_ashlar's own mean, so its blocks keep the image's colours
const vec3 H_ASHLAR = vec3(0.260, 0.192, 0.114);
const vec3 H_BLOCK[6] = vec3[](vec3(0.36, 0.35, 0.33), vec3(0.24, 0.24, 0.23), vec3(0.56, 0.55, 0.51), vec3(0.58, 0.44, 0.42),
                               vec3(0.42, 0.50, 0.56), vec3(0.55, 0.46, 0.34));
// HM5c2: the retrofits' cast concrete (boxes, rounded bays): pale cream, warm and cool greys, buff, a dark grey, and the
// painted ones the South Asian and Latin American sheets show (a faded pink, mint, ochre)
const vec3 H_CONCRETE[8] = vec3[](vec3(0.60, 0.58, 0.53), vec3(0.52, 0.50, 0.46), vec3(0.47, 0.48, 0.48), vec3(0.60, 0.54, 0.44),
                                  vec3(0.34, 0.34, 0.33), vec3(0.60, 0.42, 0.40), vec3(0.46, 0.56, 0.48), vec3(0.62, 0.49, 0.28));
// HM9a3: a brutalist block's enamelled spandrel panels (F1, Golden Lane's): vermilion and orange
const vec3 H_SPANDREL[2] = vec3[](vec3(0.56, 0.085, 0.04), vec3(0.66, 0.24, 0.05));
// HM5b2d: glazed tiles (HW_TILE: each set's mean, which the far shells and the proxies show; near, the house_tile_* sets),
// bare clay brick (house_clay_block's tints) and charred timber (house_charred's)
const vec3 H_TILE[6] = vec3[](vec3(0.34, 0.35, 0.43), vec3(0.42, 0.38, 0.34), vec3(0.39, 0.33, 0.22), vec3(0.33, 0.32, 0.29),
                              vec3(0.32, 0.32, 0.28), vec3(0.03, 0.12, 0.08));   // tile_pack's means x its files' scale
const vec3 H_CLAYB[4] = vec3[](vec3(0.44, 0.21, 0.10), vec3(0.37, 0.15, 0.08), vec3(0.50, 0.32, 0.19), vec3(0.28, 0.13, 0.08));
const vec3 H_TIMBER[4] = vec3[](vec3(0.034, 0.032, 0.030), vec3(0.048, 0.040, 0.033), vec3(0.090, 0.060, 0.040), vec3(0.13, 0.125, 0.12));
// HM5n2a: rubble stone (house_rubble's tints: a warm grey-brown fieldstone, grey, buff, a dark brown) and cedar shingles
// (house_cedar's: weathered brown, silvered grey, a dark brown stain; painted sage, olive-brown, grey-blue)
const vec3 H_RUBBLE[4] = vec3[](vec3(0.34, 0.30, 0.25), vec3(0.30, 0.30, 0.29), vec3(0.42, 0.36, 0.27), vec3(0.22, 0.18, 0.14));
const vec3 H_CEDAR[6] = vec3[](vec3(0.26, 0.17, 0.10), vec3(0.30, 0.29, 0.26), vec3(0.15, 0.10, 0.065), vec3(0.30, 0.36, 0.27),
                               vec3(0.22, 0.20, 0.13), vec3(0.30, 0.35, 0.40));
const vec3 H_CLAY[4] = vec3[](vec3(0.30, 0.10, 0.05), vec3(0.40, 0.17, 0.08), vec3(0.22, 0.11, 0.07), vec3(0.16, 0.09, 0.07));
const vec3 H_SLATE[3] = vec3[](vec3(0.065, 0.075, 0.085), vec3(0.055, 0.055, 0.06), vec3(0.085, 0.075, 0.085));
const vec3 H_CONC[4] = vec3[](vec3(0.18, 0.12, 0.09), vec3(0.18, 0.18, 0.18), vec3(0.09, 0.09, 0.09), vec3(0.25, 0.11, 0.07));
const vec3 H_SHINGLE[6] = vec3[](vec3(0.07, 0.07, 0.07), vec3(0.16, 0.16, 0.15), vec3(0.15, 0.10, 0.07), vec3(0.08, 0.12, 0.09),
                                 vec3(0.25, 0.20, 0.14), vec3(0.15, 0.06, 0.05));
const vec3 H_METAL[6] = vec3[](vec3(0.30, 0.31, 0.32), vec3(0.25, 0.12, 0.06), vec3(0.35, 0.08, 0.06), vec3(0.10, 0.25, 0.18),
                               vec3(0.10, 0.18, 0.35), vec3(0.55, 0.55, 0.53));
const vec3 H_BARREL[3] = vec3[](vec3(0.42, 0.16, 0.08), vec3(0.50, 0.24, 0.10), vec3(0.36, 0.17, 0.10));
const vec3 H_GLAZED[3] = vec3[](vec3(0.06, 0.07, 0.09), vec3(0.24, 0.25, 0.26), vec3(0.04, 0.04, 0.045));
const vec3 H_TRIM[8] = vec3[](vec3(0.70, 0.70, 0.68), vec3(0.62, 0.58, 0.48), vec3(0.03, 0.03, 0.03), vec3(0.04, 0.12, 0.07),
                              vec3(0.30, 0.30, 0.30), vec3(0.12, 0.07, 0.04), vec3(0.04, 0.06, 0.14), vec3(0.35, 0.06, 0.04));
const vec3 H_DOOR[12] = vec3[](vec3(0.40, 0.04, 0.03), vec3(0.06, 0.12, 0.35), vec3(0.03, 0.05, 0.13), vec3(0.04, 0.16, 0.08),
                               vec3(0.025, 0.025, 0.025), vec3(0.68, 0.68, 0.66), vec3(0.62, 0.48, 0.08), vec3(0.28, 0.29, 0.30),
                               vec3(0.30, 0.18, 0.08), vec3(0.10, 0.05, 0.03), vec3(0.05, 0.25, 0.26), vec3(0.20, 0.06, 0.20));
// (HM7b3: and the lock-up courts' (the HM7b board's): a garden green, a blue, a maroon, a cream, a grey-blue, a teal)
const vec3 H_GARAGE[12] = vec3[](vec3(0.66, 0.66, 0.64), vec3(0.60, 0.55, 0.45), vec3(0.34, 0.35, 0.35), vec3(0.20, 0.13, 0.08),
                                 vec3(0.08, 0.16, 0.10), vec3(0.10, 0.10, 0.11), vec3(0.11, 0.18, 0.11), vec3(0.09, 0.13, 0.21),
                                 vec3(0.19, 0.07, 0.06), vec3(0.52, 0.49, 0.40), vec3(0.22, 0.26, 0.29), vec3(0.08, 0.17, 0.17));

// The city's air on paint (HM3b, the setting weighed over the references): a painted or rendered surface's colour
// a little dulled and darkened. Brick and stone take theirs from their sets' soot.
vec3 houseSoot(vec3 c) { return mix(vec3(dot(c, vec3(0.2126, 0.7152, 0.0722))), c, 0.82) * 0.92; }
vec3 houseWallColour(uint fin, uint c) {
    if (fin == HW_BRICK)  return H_BRICK[c & 7u];
    if (fin == HW_RENDER) return houseSoot(H_RENDER[c & 15u]);
    if (fin == HW_SIDING) return houseSoot(H_SIDING[c % 12u]);
    if (fin == HW_STONE)  return (c & HWS_ASHLAR) != 0u ? H_ASHLAR : H_STONE[c & 3u];
    if (fin == HW_CONCRETE) return (c & HWC_ENAMEL) != 0u ? houseSoot(H_SPANDREL[c & 1u]) : houseSoot(H_CONCRETE[c & 7u]);
    if (fin == HW_TILE)   return H_TILE[min(c & 7u, 5u)];
    if (fin == HW_CLAY)   return H_CLAYB[c & 3u];
    if (fin == HW_TIMBER) return H_TIMBER[c & 3u];
    if (fin == HW_RUBBLE) return H_RUBBLE[c & 3u];
    if (fin == HW_SHINGLE) return houseSoot(H_CEDAR[c % 6u]);
    return houseSoot(H_BLOCK[c % 6u]);
}
vec3 houseRoofColour(uint fin, uint c) {
    if (fin == HRM_CLAY)     return H_CLAY[c & 3u];
    if (fin == HRM_SLATE)    return H_SLATE[c % 3u];
    if (fin == HRM_CONCRETE) return H_CONC[c & 3u];
    if (fin == HRM_SHINGLE)  return H_SHINGLE[c % 6u];
    if (fin == HRM_METAL)    return houseSoot(H_METAL[c % 6u]);
    if (fin == HRM_BARREL)   return H_BARREL[c % 3u];
    if (fin == HRM_GLAZED)   return H_GLAZED[c % 3u];
    if (fin == HRM_FELT)     return c == 0u ? vec3(0.045) : vec3(0.11, 0.11, 0.105);
    return c == 0u ? vec3(0.32, 0.31, 0.29) : vec3(0.22, 0.21, 0.20);   // HRM_SLAB
}
