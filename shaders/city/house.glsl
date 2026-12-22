// Part of shaders/city.frag, which includes the parts in order: the houses.

/* ======================================================================
 * The houses' shells (residential roadmap HM3a; src/gen/home_shell.c, src/city/homes.c; what a vertex
 * carries: src/core/house_surf.h). Each surface takes its finish's colour from the palettes
 * (city/house_palette.glsl: the entries src/gen/home_shell.c's styles pick) under an authored grain, one set
 * a covering (HM3b, assets/materials/house_*.json): chosen for the city's air over the references, so
 * weathered, sooted and stained rather than clean (old stock brick on the pre-war styles, stained render,
 * roughcast, grimed siding; slate, sooted concrete tiles, lichened shingles and clay, scuffed sheet). Over
 * them the rain's runs down the walls and a unit's own grime. A far wall paints its windows in its rhythm;
 * near, the windows are real openings, their glass set back.
 * ==================================================================== */

#include "city/house_palette.glsl"

const float HOME_FAR_SHADE = 170.0;   // m: shadeHouse's far path from here
vec3 gLocalHouse;   // the pixel's chunk-local position (paneSheen)
float gHouseDist;   // and its distance

// A box-filtered stripe: 1 on [a, b] of each period of 1 in x, w the pixel's footprint (filteredPulse).
float hStripe(float x, float a, float b, float w) { return filteredPulse(x, a, b, w); }

// A pitched covering's authored set (HM3b); barrel and glazed tiles share the city's clay roof tiles.
int houseRoofSet(uint fin) {
    return fin == HRM_CLAY ? PBR_HOUSE_CLAY : fin == HRM_SLATE ? PBR_HOUSE_SLATE : fin == HRM_CONCRETE ? PBR_HOUSE_CONCRETE_TILE :
           fin == HRM_SHINGLE ? PBR_HOUSE_SHINGLE : fin == HRM_METAL ? PBR_HOUSE_SHEET : PBR_ROOF_TILES;
}
// A wall's (walls, reveals, stacks): old stock brick on the pre-war styles (HOUSE_COL_OLD), roughcast for
// pebbledash and concrete block.
int houseWallSet(uint fin, uint col) {
    if (fin == HW_BRICK)  return (col & HOUSE_COL_OLD) != 0u ? PBR_HOUSE_BRICK : PBR_FACADE_BRICK;
    if (fin == HW_RENDER) return (col & 15u) == 15u ? PBR_HOUSE_ROUGHCAST : PBR_HOUSE_RENDER;
    if (fin == HW_SIDING) return PBR_HOUSE_SIDING;
    if (fin == HW_STONE)  return (col & HWS_ASHLAR) != 0u ? PBR_HOUSE_ASHLAR : PBR_FACADE_STONE;   // (HM10b3b2: dressed stone)
    if (fin == HW_CONCRETE) return (col & HWC_ENAMEL) != 0u ? PBR_KIT_PAINT : (col & HWC_BUSH) != 0u ? PBR_HOUSE_CONCRETE_BUSH : (col & HWC_CAST) != 0u ? PBR_HOUSE_CONCRETE_CAST : PBR_CONCRETE;
    if (fin == HW_CLAY)   return PBR_HOUSE_CLAY_BLOCK;
    if (fin == HW_TIMBER) return PBR_HOUSE_CHARRED;
    if (fin == HW_RUBBLE) return (col & HWR_CRAZY) != 0u ? PBR_HOUSE_CRAZY : PBR_HOUSE_RUBBLE;
    if (fin == HW_SHINGLE) return PBR_HOUSE_CEDAR;
    if (fin == HW_TILE)   return -1;   // houseTile
    return PBR_HOUSE_ROUGHCAST;
}

/* HM5b2d: glazed tile facing (HW_TILE), set `set` (HWT_*): the user's art, one material a set (house_tile_<set>, laid
 * again by tools/tile_pack.py; their ids run in HWT_* order, checked in src/core/common.h), its joints and the Peranakan's
 * moulding parallax occlusion mapped at their true few millimetres. q: metres in the wall (image right, image down),
 * gx, gy its screen derivatives (taken in uniform control flow); zoneD: how far under a dado's top (its cap row in the
 * top 7 cm). Writes the albedo, the bent normal and the glaze; true where the relief's own lights' shadows are on. */
const vec3 TILE_CAP[6] = vec3[](vec3(0.04, 0.10, 0.36), vec3(0.05, 0.12, 0.38),    // azulejo: cobalt
                                vec3(0.10, 0.22, 0.08), vec3(0.05, 0.10, 0.35),    // Peranakan: the border's green, blue
                                vec3(0.03, 0.12, 0.06), vec3(0.02, 0.09, 0.07));   // zellige: green, teal
bool houseTile(vec2 q, vec2 gx, vec2 gy, uint set, float zoneD, vec3 n, vec3 T, vec3 B, vec3 V,
               inout vec3 alb, inout vec3 nn, inout float specK, inout float shin) {
    set = min(set, 5u);
    if (zoneD < 0.07) {
        // a dado's cap: a plain bullnose row in the set's dark colour, rounding over at its top
        float r = clamp(zoneD / 0.07, 0.0, 1.0);
        alb = TILE_CAP[set] * 0.8;
        nn = normalize(n + B * (1.0 - r) * 1.2);
        specK = 0.07; shin = 70.0;
        return false;
    }
    int m = PBR_HOUSE_TILE_AZULEJO_A + int(set);
    if (!pbrLoaded(m)) {
        alb = H_TILE[set];   // its mean, as the far shells
        specK = 0.07; shin = 70.0;
        return false;
    }
    Grain g = pbrGrainRelief(m, q, gx, gy, T, B, n, V);
    alb = pbrAlbedoMean(m) * g.tint * g.ao * pbrParams(m).z;
    nn = g.n;
    specK = 0.07 * grainSpec(g); shin = 70.0;
    return true;
}

// Where a set has not loaded: the courses of a covering drawn here (slate, shingles, a sheet's ribs). q: metres along the eaves and up
// the slope. Returns the tone (x) and the slope of the bump across courses (y: along the slope).
vec2 houseCourses(uint fin, vec2 q, vec2 fw, uint seed) {
    if (fin == HRM_SLATE || fin == HRM_SHINGLE) {
        float course = fin == HRM_SLATE ? 0.24 : 0.14, w = fin == HRM_SLATE ? 0.30 : 0.33;
        float row = floor(q.y / course), f = fract(q.y / course);
        float x = q.x / w + 0.5 * mod(row, 2.0);
        float cell = floor(x);
        float tone = 0.8 + 0.4 * hf(hash2i(seed, int(cell), int(row)), 7u);
        float joint = 1.0 - 0.55 * (1.0 - hStripe(x, 0.03, 0.97, fw.x / w));
        float lip = smoothstep(0.0, 0.18, f);   // the next course's edge shades the foot of this one
        return vec2(tone * joint * mix(0.55, 1.0, lip), (1.0 - f) * 0.25);
    }
    if (fin == HRM_METAL) {
        float r = sin(q.x / 0.076 * 6.2831853);
        return vec2(0.85 + 0.15 * r, 0.0);
    }
    return vec2(1.0, 0.0);
}

// Glazing bars over a window of size s (m) at uv: a frame round it and its pattern's bars (HG_*). Returns the
// bars' coverage.
float houseBars(vec2 uv, vec2 s, uint pattern, float aa) {
    float fr = 0.055, bar = 0.022;
    float edge = min(min(uv.x, s.x - uv.x), min(uv.y, s.y - uv.y));
    float m = 1.0 - smoothstep(fr, fr + aa, edge);
    if (pattern == HG_SASH || pattern == HG_GEORGIAN) m = max(m, 1.0 - smoothstep(0.03, 0.03 + aa, abs(uv.y - 0.5 * s.y)));   // the meeting rail
    if (pattern == HG_GEORGIAN) {
        float cx = s.x / 3.0, cy = s.y / 6.0;
        m = max(m, 1.0 - smoothstep(bar * 0.5, bar * 0.5 + aa, abs(fract(uv.x / cx + 0.5) - 0.5) * cx));
        m = max(m, 1.0 - smoothstep(bar * 0.5, bar * 0.5 + aa, abs(fract(uv.y / cy + 0.5) - 0.5) * cy));
    } else if (pattern == HG_CASEMENT || pattern == HG_LEADED) {
        m = max(m, 1.0 - smoothstep(0.03, 0.03 + aa, abs(uv.x - 0.5 * s.x)));
        m = max(m, 1.0 - smoothstep(0.03, 0.03 + aa, abs(uv.y - 0.72 * s.y)));
    } else if (pattern == HG_CURTAIN || pattern == HG_STAIR || pattern == HG_STAIR_DOOR) {
        // a glazed wall's mullions about a metre apart (a pane under 1.4 m keeps its frame alone)
        float n = max(1.0, floor(s.x / 1.0 + 0.5)), cx = s.x / n;
        if (n > 1.0 && pattern != HG_STAIR_DOOR) m = max(m, 1.0 - smoothstep(0.022, 0.022 + aa, abs(fract(uv.x / cx + 0.5) - 0.5) * cx));
        // HM5c2c1: a stair tower's door in the middle of its ground storey's front. After HM8a's game test (the user: it
        // did not look much like a door): an entrance screen, a pair of doors where the pane is 2.3 m and more (a lobby's)
        // and one under, each leaf framed (stiles, a top rail, a solid kick rail) round its glass, pull handles by the
        // meeting edge, a transom across the whole screen at the doors' head, the sidelights' mullions about a metre apart
        if (pattern == HG_STAIR_DOOR) {
            float dx = abs(uv.x - 0.5 * s.x), head = min(2.15, s.y - 0.12);
            bool pair = s.x >= 2.3;
            float dw = pair ? 1.7 : 0.95, hw = 0.5 * dw;
            float inDoor = step(dx, hw) * step(uv.y, head);
            // the jambs (the screen's mullions either side of the doors) and the transom
            m = max(m, (1.0 - smoothstep(0.05, 0.05 + aa, abs(dx - hw))) * step(uv.y, head + 0.04));
            m = max(m, 1.0 - smoothstep(0.045, 0.045 + aa, abs(uv.y - head)));
            // a leaf's frame: its stiles (the meeting one at the middle of a pair), its top rail, its kick rail
            float lx = pair ? abs(dx - 0.5 * hw) : dx, lh = pair ? 0.5 * hw : hw;   // across a leaf from its middle
            float leaf = max(1.0 - smoothstep(0.08, 0.08 + aa, lh - lx), 1.0 - smoothstep(0.09, 0.09 + aa, head - uv.y));
            leaf = max(leaf, 1.0 - smoothstep(0.28, 0.28 + aa, uv.y));
            m = max(m, leaf * inDoor);
            // the handles: upright bars by the meeting edge (a single leaf's by its far stile)
            float hx = pair ? dx - 0.13 : dx - (hw - 0.16);
            m = max(m, (1.0 - smoothstep(0.016, 0.016 + aa, abs(hx))) * smoothstep(0.8 - aa, 0.8, uv.y) * (1.0 - smoothstep(1.4, 1.4 + aa, uv.y)) * inDoor);
            // the sidelights' mullions
            float side = 0.5 * s.x - hw;
            float ns = max(1.0, floor(side / 1.0 + 0.5)), cs = side / ns, sx = dx - hw;
            if (sx > 0.0 && ns > 1.0) m = max(m, 1.0 - smoothstep(0.022, 0.022 + aa, abs(fract(sx / cs + 0.5) - 0.5) * cs));
        }
    } else if (pattern == HG_GRID) {
        float cx = s.x / max(2.0, floor(s.x / 0.4)), y0 = 0.6 * s.y;
        if (uv.y > y0) m = max(m, 1.0 - smoothstep(bar * 0.5, bar * 0.5 + aa, abs(fract(uv.x / cx + 0.5) - 0.5) * cx));
        m = max(m, 1.0 - smoothstep(0.03, 0.03 + aa, abs(uv.y - y0)));
    }
    return clamp(m, 0.0, 1.0);
}

// HM5d1: leaded lights' cames, diamonds 0.11 x 0.16 m over a window's top lights (above its transom), faded out where
// they would be finer than a pixel
float houseCames(vec2 uv, vec2 s, float aa) {
    if (uv.y < 0.72 * s.y + 0.03 || uv.y > s.y - 0.05 || uv.x < 0.05 || uv.x > s.x - 0.05) return 0.0;
    float a = uv.x / 0.11 + uv.y / 0.16, b = uv.x / 0.11 - uv.y / 0.16;
    float da = abs(fract(a) - 0.5), db = abs(fract(b) - 0.5);
    float d = (0.5 - max(da, db)) * 0.09;   // metres to the nearest came (a unit of a or b is 0.09 m across)
    float w = 0.006;
    return (1.0 - smoothstep(w, w + aa, d)) * (1.0 - smoothstep(0.004, 0.02, aa));
}

/* ======================================================================
 * HM6b: the houses' windows. A lit window reads by what hangs behind its glass, lit from the room: curtains, a sheer and its
 * drapes, Britain's nets, North America's blinds, South-East Asia's louvred shutters half shut, Japan's shoji and frosted
 * panes, each region's own mix (house_surf.h HWD_*, a window's key drawing from it). Behind, the room is a box (its back
 * wall 2.6-4.2 m in, its sides, floor and ceiling) and nothing in it: seen only where a pane is bare or the curtains part
 * (furnished rooms wait for baked ones: TODO "Interior mapping rework"). Its lamp (a pendant, or a shaded lamp throwing its
 * light up and down) lights the box and the curtains' backs with a soft fall-off; in a few a television flickers on them.
 * By day the dressing is faintly there in the light through the glass, the room dark behind it.
 * ==================================================================== */
float gHouseH = 0.0;       // the pixel's height over its ground (shadeHouse, shadeHouseKit): the light on the wall
float gHouseStain = 0.0;   // HM6d1: a stain face's weight (city.frag: vLitter.x, src/gen/home_shell.c sill_stains), else 0;
                           // a tag face's side in 2 cm over 127
uint gHouseTag = 0u;       // HM6d1: a tag face's square's corner (city.vert: x | y << 12, uv in cm; home_shell.c wall_tags)

/* HM6d1: wear by the unit's upkeep (house_surf.h HOUSE_SURF_UPKEEP: HK_KEPT 0, HK_TIRED 1, HK_RUNDOWN 2) */
float houseWear(uint up) { return up == 0u ? 0.0 : up == 1u ? 0.5 : 1.0; }
// Paint gone chalky in the weather: tired and run-down render, siding and trim
vec3 houseFade(vec3 a, uint up, float k) {
    float f = (up == 0u ? 0.0 : up == 1u ? 0.12 : 0.25) * k;
    return mix(a, vec3(dot(a, vec3(0.2126, 0.7152, 0.0722))) * 1.08 + 0.025, f);
}
// Paint flaking off timber (trim, fascias, doors), q metres on the surface (x along its grain): how much is off, and what
// shows (bare): small flakes, clustered where the paint has given up, more low down (the bottom rails, the sills), breaking
// first to an older, paler coat and deeper to grey weathered timber, the paint's lip shading the break. None on a kept
// house; a few on a tired one, more on a run-down one (never the whole face).
float housePaintFlake(vec2 q, float h, uint up, uint seed, vec3 paint, out vec3 bare) {
    bare = paint;
    if (up == 0u) return 0.0;
    vec2 o = vec2(float(seed & 1023u) * 0.37, float((seed >> 10) & 1023u) * 0.29);
    vec2 sp = q + o;
    float region = vnoise(sp * 0.9, 0x5C05u);
    float nz = vnoise(sp * 6.0, 0x5C01u) * 0.5 + vnoise(sp * 17.0, 0x5C02u) * 0.3 + vnoise(sp * 45.0, 0x5C03u) * 0.2;
    float low = 1.0 - smoothstep(0.0, 1.0, h);
    float t = nz - (up == 1u ? 0.84 - 0.06 * low - 0.08 * region : 0.75 - 0.06 * low - 0.12 * region);
    float aa = fwidth(t) + 1e-4;
    float flake = smoothstep(-aa, aa, t);
    float deep = smoothstep(0.04 - aa, 0.04 + aa, t);
    float grain = vnoise(vec2(sp.x * 1.5, sp.y * 40.0), 0x5C04u);
    vec3 older = mix(paint, vec3(0.50, 0.48, 0.42), 0.55);
    vec3 timber = vec3(0.27, 0.255, 0.225) * mix(0.8, 1.1, grain);
    bare = mix(older, timber, deep) * (1.0 - 0.3 * (1.0 - smoothstep(0.0, 0.02, t)));
    return flake;
}
// The streaks under a sill on its stain face (weight wgt: 1 at the sill, 0 at the stain's foot and its sides): a wash
// fading down, and columns of runs each reaching its own way down; along: metres along the wall
float houseSillStreak(float wgt, float along, float y, uint up) {
    float c1 = vnoise(vec2(along * 9.0, 0.5), 0x5B01u), c2 = vnoise(vec2(along * 26.0, 1.5), 0x5B02u);
    float reach = vnoise(vec2(along * 5.0, 2.5), 0x5B03u);   // where each column stops (its share of the stain's length)
    float runs = smoothstep(0.45, 0.8, c1) * 0.8 + smoothstep(0.55, 0.85, c2) * 0.5;
    runs *= smoothstep(reach * 0.9, reach * 0.9 + 0.25, wgt) * mix(0.75, 1.0, vnoise(vec2(along * 9.0, y * 3.0), 0x5B04u));
    float wash = pow(wgt, 1.2) * 0.7;
    float k = up == 0u ? 0.75 : up == 1u ? 0.9 : 1.0;
    return clamp((wash + 1.4 * runs * wgt) * k, 0.0, 0.95);
}

// HM6d2: a condenser's drip on its stain face (weight wgt: 1 under the drain, 0 at the foot and the sides): a wash and fine
// runs, denser and longer than a sill's
float houseDrip(float wgt, float along, float y, uint up) {
    float c1 = vnoise(vec2(along * 22.0, 0.5), 0x5B11u), c2 = vnoise(vec2(along * 55.0, 1.5), 0x5B12u);
    float reach = vnoise(vec2(along * 12.0, 2.5), 0x5B13u);
    float runs = smoothstep(0.35, 0.75, c1) * 0.8 + smoothstep(0.5, 0.85, c2) * 0.5;
    runs *= smoothstep(reach * 0.8, reach * 0.8 + 0.2, wgt) * mix(0.7, 1.0, vnoise(vec2(along * 20.0, y * 4.0), 0x5B14u));
    float wash = pow(wgt, 0.6) * 0.75;
    float k = up == 0u ? 0.7 : up == 1u ? 0.85 : 1.0;
    return clamp((wash + 1.2 * runs * wgt) * k, 0.0, 0.92);
}

float gHouseShare = 0.0;   // the share of windows lit now (houseWindowShare)
const float HOUSE_LAMP_POWER = 10.0;   // a room's lamp: a lit room several times the street-lit wall beside it
const float DRESS_DAY = 0.22;          // the share of the light on the wall outside that reaches a dressing through the glass
// 1 on [a, b] (once, not periodic), box filtered over w
float boxPulse(float x, float a, float b, float w) { w = max(w, 1e-4); return clamp((min(x + 0.5 * w, b) - max(x - 0.5 * w, a)) / w, 0.0, 1.0); }

// The dressings (houseDressing)
const uint HD_BARE = 0u, HD_CURTAIN = 1u, HD_SHEER = 2u, HD_NETS = 3u, HD_ROLLER = 4u, HD_VENETIAN = 5u, HD_SHUTTER = 6u,
           HD_SHOJI = 7u, HD_FROST = 8u, HD_KINDS = 9u;
// each region's share of each (HWD_* rows, then the mix for a far wall's painted windows), in HD_* order
const float HD_TABLE[99] = float[](
    // bare  curtain sheer nets  roller venet shutter shoji frost
    0.06, 0.20, 0.04, 0.00, 0.38, 0.32, 0.00, 0.00, 0.00,   // North America: blinds
    0.06, 0.20, 0.00, 0.56, 0.09, 0.09, 0.00, 0.00, 0.00,   // Britain: nets
    0.06, 0.26, 0.44, 0.00, 0.12, 0.12, 0.00, 0.00, 0.00,   // southern Europe
    0.06, 0.30, 0.47, 0.00, 0.10, 0.07, 0.00, 0.00, 0.00,   // China, Korea
    0.06, 0.30, 0.10, 0.00, 0.00, 0.07, 0.47, 0.00, 0.00,   // South-East Asia: shutters half shut
    0.06, 0.56, 0.20, 0.00, 0.00, 0.07, 0.11, 0.00, 0.00,   // South Asia
    0.06, 0.22, 0.57, 0.00, 0.07, 0.00, 0.08, 0.00, 0.00,   // the Middle East and North Africa
    0.06, 0.61, 0.20, 0.00, 0.07, 0.06, 0.00, 0.00, 0.00,   // Sub-Saharan Africa
    0.06, 0.46, 0.20, 0.00, 0.08, 0.13, 0.07, 0.00, 0.00,   // Latin America
    0.06, 0.00, 0.36, 0.00, 0.10, 0.00, 0.00, 0.36, 0.12,   // Japan: shoji, frosted panes, a sheer and drapes
    0.06, 0.36, 0.24, 0.10, 0.10, 0.10, 0.04, 0.00, 0.00);  // a far wall's (its region unknown)
uint houseDressKind(uint dress, uint key) {
    uint row = min(dress, 10u) * HD_KINDS;
    float u = hf(key, 30u), acc = 0.0;
    for (uint k = 0u; k < HD_KINDS; ++k) {
        acc += HD_TABLE[row + k];
        if (u < acc) return k;
    }
    return HD_CURTAIN;
}

// Fabrics: muted (North America, Europe, East Asia, Japan) and brighter, often printed (South Asia, the Middle East,
// Africa, Latin America); albedos, as they're seen by day, and as they tint the light through them by night
const vec3 FAB_MUTED[8] = vec3[](vec3(0.62, 0.57, 0.47), vec3(0.50, 0.45, 0.36), vec3(0.38, 0.38, 0.37), vec3(0.34, 0.40, 0.31),
                                 vec3(0.13, 0.17, 0.27), vec3(0.32, 0.10, 0.10), vec3(0.55, 0.44, 0.20), vec3(0.66, 0.64, 0.60));
const vec3 FAB_BRIGHT[8] = vec3[](vec3(0.55, 0.12, 0.10), vec3(0.70, 0.45, 0.08), vec3(0.10, 0.38, 0.38), vec3(0.45, 0.10, 0.32),
                                  vec3(0.18, 0.40, 0.15), vec3(0.62, 0.55, 0.38), vec3(0.20, 0.22, 0.48), vec3(0.65, 0.30, 0.12));
// Walls' paint (the bright regions' more colour), floors
const vec3 ROOM_WALL[8] = vec3[](vec3(0.64, 0.60, 0.52), vec3(0.66, 0.61, 0.49), vec3(0.52, 0.52, 0.50), vec3(0.45, 0.50, 0.41),
                                 vec3(0.45, 0.52, 0.57), vec3(0.62, 0.44, 0.31), vec3(0.64, 0.56, 0.34), vec3(0.34, 0.53, 0.50));

struct HRoom {
    float D, xl, xr, yf, yc;   // the box: its back wall's depth, its sides, floor and ceiling (the pane's frame)
    vec3 lamp, lampC;          // its lamp and its colour times strength (0: dark)
    float shade;               // 1 a shaded lamp (its light up and down), 0 a bare or a pendant's
    vec3 tvP, tvC;             // a television's screen and its light now (0: none)
    vec3 wall, flr;
};

HRoom houseRoom(uint key, vec2 s, uint dress, float lit) {
    HRoom r;
    r.D = mix(2.6, 4.2, hf(key, 11u));
    r.xl = -mix(0.5, 1.8, hf(key, 12u));
    r.xr = s.x + mix(0.5, 1.8, hf(key, 13u));
    r.yf = s.y > 1.9 ? -0.05 : -mix(0.75, 0.95, hf(key, 14u));       // a French window's floor at its foot
    r.yc = max(s.y + mix(0.22, 0.5, hf(key, 15u)), r.yf + 2.35);
    bool bright = dress == HWD_SAS || dress == HWD_MENA || dress == HWD_SSA || dress == HWD_LAT;
    r.wall = ROOM_WALL[min(uint(hf(key, 16u) * (bright ? 8.0 : 5.0)), 7u)];
    r.flr = mix(vec3(0.20, 0.13, 0.08), vec3(0.32, 0.30, 0.27), hf(key, 17u));
    // the lamp: a pendant under the ceiling, else a shaded lamp low by a side wall
    float cx = mix(r.xl, r.xr, mix(0.35, 0.65, hf(key, 18u)));
    bool pendant = hf(key, 19u) < 0.5;
    r.lamp = pendant ? vec3(cx, r.yc - 0.5, r.D * mix(0.35, 0.6, hf(key, 20u)))
                     : vec3(hf(key, 21u) < 0.5 ? r.xl + 0.45 : r.xr - 0.45, r.yf + mix(0.8, 1.5, hf(key, 22u)), r.D - mix(0.4, 1.2, hf(key, 23u)));
    r.shade = pendant ? 0.3 : 1.0;
    // warm bulbs mostly; cool white tubes and LEDs common in South and East Asia
    bool coolLands = dress == HWD_EAS || dress == HWD_SEA || dress == HWD_SAS || dress == HWD_JAPAN;
    float kk = hf(key, 24u);
    vec3 c = kk < (coolLands ? 0.45 : 0.08) ? vec3(0.88, 0.95, 1.0) : kk < (coolLands ? 0.6 : 0.3) ? vec3(1.0, 0.80, 0.60) : vec3(1.0, 0.66, 0.37);
    r.lampC = c * lit * HOUSE_LAMP_POWER * mix(0.6, 1.4, hf(key, 25u));
    // a television: in a few of the lit rooms, more of an evening; its picture's light changes with the cuts
    r.tvC = vec3(0.0);
    r.tvP = vec3(cx, r.yf + 0.6, r.D - 0.25);
    float hr = mod(frame.clock.x, 24.0);
    float tvHours = smoothstep(17.5, 19.0, hr) + 1.0 - smoothstep(0.0, 1.5, hr);   // evenings, on past midnight
    if (lit > 0.0 && hf(key, 26u) < 0.16 * clamp(tvHours, 0.0, 1.0)) {
        float t = frame.camPos.w + hf(key, 27u) * 50.0;
        float cut = floor(t * 0.4 + 0.6 * vnoise(vec2(t * 0.3, float(key & 255u)), 0x7A11u));
        uint ck = hash_combine(key, uint(cut));
        vec3 pic = mix(vec3(0.55, 0.70, 1.0), vec3(1.0, 0.85, 0.7), hf(ck, 1u)) * mix(0.35, 1.0, hf(ck, 2u));
        r.tvC = pic * (0.85 + 0.15 * vnoise(vec2(t * 6.0, float(ck & 255u)), 0x7A12u)) * 0.5 * HOUSE_LAMP_POWER;
    }
    return r;
}

// The room's light on a point q facing nq (the pane's frame): its lamp's, softly falling off, and its bounce; the TV's
vec3 houseRoomLight(HRoom r, vec3 q, vec3 nq) {
    vec3 L = r.lamp - q;
    float d2 = dot(L, L);
    L *= inversesqrt(d2);
    float dirK = mix(1.0, 0.2 + 0.8 * smoothstep(0.25, 0.8, abs(L.y)), r.shade);
    vec3 e = r.lampC * (max(dot(nq, L), 0.0) * dirK / (d2 + 0.35) + 0.05);
    vec3 Tv = r.tvP - q;
    float t2 = dot(Tv, Tv);
    Tv *= inversesqrt(t2);
    e += r.tvC * (max(dot(nq, Tv), 0.0) * max(Tv.z, 0.0) / (t2 + 0.25) + 0.03);   // the screen faces the window
    return e;
}

// What the eye meets in the box along d from the pane's point o (z 0): walls, floor and ceiling, lit by the room, by day
// by what comes through the glass (dayIn), dimmer further in
vec3 houseRoomSee(HRoom r, vec2 o, vec3 d, vec3 dayIn, float aa) {
    float tb = r.D / d.z;
    float tx = d.x > 1e-4 ? (r.xr - o.x) / d.x : d.x < -1e-4 ? (r.xl - o.x) / d.x : 1e9;
    float ty = d.y > 1e-4 ? (r.yc - o.y) / d.y : d.y < -1e-4 ? (r.yf - o.y) / d.y : 1e9;
    float t = min(tb, min(tx, ty));
    vec3 q = vec3(o, 0.0) + d * t;
    vec3 nq, alb;
    if (t == ty) { nq = vec3(0.0, d.y > 0.0 ? -1.0 : 1.0, 0.0); alb = d.y > 0.0 ? vec3(0.70, 0.69, 0.66) : r.flr; }
    else if (t == tx) { nq = vec3(d.x > 0.0 ? -1.0 : 1.0, 0.0, 0.0); alb = r.wall; }
    else { nq = vec3(0.0, 0.0, -1.0); alb = r.wall; }
    if (nq.y == 0.0) alb *= mix(0.5, 1.0, smoothstep(r.yf + 0.1, r.yf + 0.12 + aa, q.y));   // the skirting
    // the corners' shade
    float ex = min(q.x - r.xl, r.xr - q.x), ey = min(q.y - r.yf, r.yc - q.y), ez = r.D - q.z;
    float edge = nq.z != 0.0 ? min(ex, ey) : nq.x != 0.0 ? min(ey, ez) : min(ex, ez);
    alb *= mix(0.55, 1.0, smoothstep(0.0, 0.45, edge));
    float deep = clamp(q.z / r.D, 0.0, 1.0);
    return alb * (houseRoomLight(r, q, nq) + dayIn * mix(0.12, 0.04, deep));
}

// Folds across a curtain's width (x metres along it, period p), faded where a pixel spans them: (light through, a front's shade)
vec2 curtainFolds(float x, float p, float ph, float aa) {
    float a = 1.0 - smoothstep(0.12 * p, 0.45 * p, aa);
    float f = 6.2831853 * x / p + ph;
    return vec2(1.0 + 0.4 * cos(f) * a, 1.0 + 0.22 * sin(f) * a);
}

// A pair of drapes on the plane z (its key k): closed, parted or drawn back by state (0 closed, 1 parted, 2 drawn), over
// `behind`; the fabric's own key picks its weight, colour and print. Returns the colour and its cover.
vec4 houseDrapes(HRoom r, uint k, vec2 q, vec2 s, uint state, bool bright, vec3 dayIn, float aa) {
    float gap, mid = s.x * mix(0.4, 0.6, hf(k, 1u));
    if (state == 0u) gap = mix(0.0, 0.04, hf(k, 2u));
    else if (state == 1u) gap = s.x * mix(0.2, 0.55, hf(k, 2u));
    else gap = s.x * mix(0.55, 0.78, hf(k, 2u));
    if (state == 2u) mid = 0.5 * s.x;
    float xa = mid - 0.5 * gap, xb = mid + 0.5 * gap;
    float cover = 1.0 - boxPulse(q.x, xa, xb, aa);
    if (cover <= 0.0) return vec4(0.0);
    float w = hf(k, 3u);
    float T = w < 0.25 ? 0.42 : w < 0.7 ? 0.2 : 0.05;                // a thin cotton, a curtain, a lined one
    uint fi = min(uint(hf(k, 4u) * 8.0), 7u);
    vec3 fab = bright ? FAB_BRIGHT[fi] : FAB_MUTED[fi];
    if (hf(k, 5u) < (bright ? 0.55 : 0.2)) {                         // a print: stripes or a large pattern
        float pr = hf(k, 6u) < 0.5 ? filteredPulse(q.x / 0.09, 0.0, 0.4, aa / 0.09)
                                   : smoothstep(0.45, 0.6, vnoise(q * vec2(7.0, 5.0), 0x7A20u + (k & 15u)));
        fab = mix(fab, fab.gbr * 0.8 + 0.08, pr * 0.6);
    }
    // gathered tighter the further it's drawn back
    float x = q.x < mid ? xa - q.x : q.x - xb;
    float p = state == 2u ? 0.07 : state == 1u ? 0.1 : 0.13;
    vec2 fold = curtainFolds(x, p, hf(k, 7u) * 6.28, aa);
    vec3 back = houseRoomLight(r, vec3(q, 0.12), vec3(0.0, 0.0, 1.0));
    float edge = 1.0 + 0.8 * (1.0 - smoothstep(0.0, 0.03, x)) * step(0.002, gap);   // its leading edge one thickness
    vec3 c = back * T * fab * fold.x * edge * 1.6 + dayIn * DRESS_DAY * fab * fold.y;
    return vec4(c, cover);
}

// A sheer (or Britain's nets: lace, full or a cafe net over the lower sash) over what's behind it: a haze lit by the room
vec3 houseSheer(HRoom r, uint k, vec2 q, vec2 s, vec3 behind, bool lace, vec3 dayIn, float aa) {
    float top = s.y + 1.0;
    if (lace && hf(k, 8u) < 0.35) top = s.y * mix(0.45, 0.6, hf(k, 9u));   // a cafe net to the meeting rail
    float on = 1.0 - smoothstep(top - aa, top + aa, q.y);
    if (on <= 0.0) return behind;
    vec3 col = mix(vec3(0.80, 0.79, 0.75), vec3(0.78, 0.72, 0.58), hf(k, 10u));
    float a = lace ? 0.72 : 0.6;
    if (lace) {   // the lace's open work, where a pixel can see it
        float l = 0.5 + 0.5 * sin(q.x * 125.0) * sin(q.y * 125.0 + 0.6 * sin(q.x * 40.0));
        a *= mix(1.0, mix(0.7, 1.12, l), 1.0 - smoothstep(0.004, 0.012, aa));
    }
    vec2 fold = curtainFolds(q.x, 0.08, hf(k, 11u) * 6.28, aa);
    vec3 back = houseRoomLight(r, vec3(q, 0.05), vec3(0.0, 0.0, 1.0));
    vec3 glow = back * 0.5 * col * fold.x + dayIn * DRESS_DAY * col * fold.y;
    float rod = lace && top < s.y ? 1.0 - smoothstep(0.008, 0.008 + aa, abs(q.y - top)) : 0.0;   // its rod
    vec3 c = behind * (1.0 - a) + glow * a;
    c = mix(behind, c, on);
    return mix(c, dayIn * DRESS_DAY * vec3(0.5) + back * 0.02, rod);
}

// The window's inside as the eye meets it through pane uv (metres from its lower left; s its size) along d (the pane's frame)
vec3 houseDressing(uint key, uint dress, vec2 uv, vec2 s, vec3 d, float lit, vec3 dayIn, float aa) {
    HRoom r = houseRoom(key, s, dress, lit);
    uint kind = houseDressKind(dress, key);
    bool bright = dress == HWD_SAS || dress == HWD_MENA || dress == HWD_SSA || dress == HWD_LAT;
    uint k = hash_combine(key, 0x7A30u);
    vec2 slide = d.xy / d.z;                                    // the pane's uv shift a metre in
    vec3 room = houseRoomSee(r, uv, d, dayIn, aa);
    if (kind == HD_BARE) return room;
    if (kind == HD_CURTAIN || kind == HD_SHEER || kind == HD_NETS) {
        // drapes: closed, parted or drawn back; behind a sheer or nets more often drawn back
        float u = hf(k, 12u);
        uint state = kind == HD_CURTAIN ? (u < 0.52 ? 0u : u < 0.88 ? 1u : 2u) : (u < 0.15 ? 0u : u < 0.45 ? 1u : 2u);
        vec3 c = room;
        if (!(kind != HD_CURTAIN && hf(k, 13u) < 0.25)) {   // a sheer or nets alone in a quarter
            vec4 dr = houseDrapes(r, k, uv + slide * 0.12, s, state, bright, dayIn, aa);
            c = mix(room, dr.rgb, dr.a);
        }
        if (kind != HD_CURTAIN) c = houseSheer(r, k, uv + slide * 0.05, s, c, kind == HD_NETS, dayIn, aa);
        return c;
    }
    if (kind == HD_ROLLER || kind == HD_VENETIAN) {
        vec2 q = uv + slide * 0.06;
        // let down to yb (all the way in half of them)
        float yb = hf(k, 14u) < 0.5 ? -0.1 : s.y * mix(0.0, 0.8, hf(k, 15u));
        float on = smoothstep(yb - aa, yb + aa, q.y);
        vec3 col = hf(k, 16u) < 0.7 ? mix(vec3(0.74, 0.72, 0.66), vec3(0.62, 0.56, 0.44), hf(k, 17u)) : vec3(0.36, 0.25, 0.15);
        vec3 back = houseRoomLight(r, vec3(q, 0.06), vec3(0.0, 0.0, 1.0));
        vec3 c;
        if (kind == HD_ROLLER) {
            bool blackout = hf(k, 18u) < 0.25;
            float T = blackout ? 0.015 : 0.14;
            // its weave's faint streaks down it, the roll at its head (two layers and its tube: darker)
            float weave = mix(0.93, 1.05, vnoise(vec2(q.x * 30.0, q.y * 2.0), 0x7A32u));
            float roll = smoothstep(s.y - 0.16 - aa, s.y - 0.13 + aa, q.y);   // (below the kit frame's head)
            c = back * T * col * 1.5 * weave * mix(1.0, 0.25, roll) + dayIn * DRESS_DAY * col * mix(1.0, 0.8, roll);
            // light round its edges (12 mm at a blackout's, 6 mm at the rest)
            float leak = (blackout ? 0.012 : 0.006) + 0.05;   // (inside the kit frame's 5 cm)
            c = mix(room, c, smoothstep(leak, leak + aa, min(q.x, s.x - q.x)));
        } else {
            // slats 25 mm (aluminium) or 50 mm (timber), tilted open by g; their ladders' cords
            float sp = col.b < 0.2 ? 0.045 : 0.023, g = mix(0.0, 0.55, hf(k, 19u));
            float gap = filteredPulse(q.y / sp, 0.0, g, aa / sp);
            float slatShade = mix(0.75, 1.05, fract(q.y / sp));
            vec3 slat = back * 0.1 * col + dayIn * DRESS_DAY * col * slatShade;
            float cord = (1.0 - smoothstep(0.002, 0.002 + aa, abs(q.x - 0.18 * s.x))) + (1.0 - smoothstep(0.002, 0.002 + aa, abs(q.x - 0.82 * s.x)));
            c = mix(slat, room, gap * (1.0 - clamp(cord, 0.0, 1.0) * (1.0 - smoothstep(0.004, 0.01, aa))));
        }
        float rail = 1.0 - smoothstep(0.02, 0.02 + aa, abs(q.y - yb - 0.02));   // its bottom bar
        c = mix(c, dayIn * DRESS_DAY * col * 0.6 + back * 0.02, rail * step(0.0, yb));
        return mix(room, c, on);
    }
    if (kind == HD_SHUTTER) {
        // two louvred leaves: both shut, one shut, or both open; light through their louvres' slits
        vec2 q = uv + slide * 0.06;
        float u = hf(k, 20u);
        bool left = q.x < 0.5 * s.x;
        bool shut = u < 0.35 || (u < 0.8 && (left == (hf(k, 21u) < 0.5)));
        if (!shut) return room;
        float lx = left ? q.x : q.x - 0.5 * s.x, lw = 0.5 * s.x;
        vec3 wood = hf(k, 22u) < 0.5 ? vec3(0.24, 0.14, 0.07) : hf(k, 23u) < 0.5 ? vec3(0.62, 0.60, 0.55) : vec3(0.16, 0.30, 0.24);
        vec3 back = houseRoomLight(r, vec3(q, 0.06), vec3(0.0, 0.0, 1.0));
        float stile = 1.0 - (smoothstep(0.045, 0.045 + aa, lx) - smoothstep(lw - 0.045 - aa, lw - 0.045, lx))
                          * (smoothstep(0.05, 0.05 + aa, q.y) - smoothstep(s.y - 0.05 - aa, s.y - 0.05, q.y));
        float midRail = 1.0 - smoothstep(0.03, 0.03 + aa, abs(q.y - 0.5 * s.y));
        float solid = clamp(stile + midRail, 0.0, 1.0);
        float slit = filteredPulse(q.y / 0.06, 0.0, mix(0.12, 0.3, hf(k, 24u)), aa / 0.06) * (1.0 - solid);
        vec3 louvre = back * 0.04 * wood + dayIn * DRESS_DAY * wood * mix(0.7, 1.05, fract(q.y / 0.06));
        return mix(louvre, room, slit);
    }
    if (kind == HD_SHOJI) {
        // two paper screens on a kumiko lattice; one slid over the other in a third of them
        vec2 q = uv + slide * 0.1;
        float open = hf(k, 25u) < 0.35 ? s.x * mix(0.3, 0.5, hf(k, 26u)) : 0.0;
        if (q.x < open) return room;
        float twice = open > 0.0 ? 1.0 - step(0.5 * s.x + open, q.x) : 0.0;   // the overlap: two papers
        vec2 cell = vec2(mix(0.17, 0.24, hf(k, 27u)), mix(0.24, 0.32, hf(k, 28u)));
        vec2 g = q / cell;
        float bar = 1.0 - filteredPulse(g.x, 0.06, 0.94, aa / cell.x) * filteredPulse(g.y, 0.05, 0.95, aa / cell.y);
        float px = q.x - (open > 0.0 ? open : 0.0);
        float frm = 1.0 - smoothstep(0.03, 0.03 + aa, min(min(px, s.x - q.x), min(q.y, s.y - q.y)));
        bar = max(bar, frm);
        vec3 paper = vec3(0.80, 0.77, 0.68) * mix(0.92, 1.04, hf(hash2i(k, int(g.x), int(g.y)), 1u));   // each cell's sheet
        vec3 wood = vec3(0.30, 0.21, 0.13);
        vec3 back = houseRoomLight(r, vec3(q, 0.1), vec3(0.0, 0.0, 1.0));
        vec3 p = back * 0.42 * paper * (twice > 0.5 ? 0.45 : 1.0) * 1.1 + dayIn * DRESS_DAY * paper;
        return mix(p, back * 0.02 * wood + dayIn * DRESS_DAY * wood, bar);
    }
    // a frosted pane: the room's light through it, nothing to see
    vec3 back = houseRoomLight(r, vec3(uv, 0.02), vec3(0.0, 0.0, 1.0));   // (at the glass: the lamp's fall-off across it)
    float grain = mix(0.94, 1.04, vnoise(uv * 40.0, 0x7A31u));
    // wired glass: a 25 mm square mesh in it, where a pixel can see it
    float wire = max(1.0 - smoothstep(0.0015, 0.0015 + aa, abs(fract(uv.x / 0.025 + 0.5) - 0.5) * 0.025),
                     1.0 - smoothstep(0.0015, 0.0015 + aa, abs(fract(uv.y / 0.025 + 0.5) - 0.5) * 0.025));
    grain *= 1.0 - 0.35 * wire * (1.0 - smoothstep(0.003, 0.008, aa));
    return (back * 0.2 * vec3(0.92, 0.95, 0.94) + dayIn * DRESS_DAY * vec3(0.62, 0.65, 0.64)) * grain;   // dimmer than a shoji's paper: no light box
}

// A window's glass seen from outside: the sky's reflection, and behind it its room as above. key: the window's own;
// dress: its region's (HWD_*, 255 a far wall's: a mix); aa: a pixel's footprint in metres.
vec3 houseGlass(vec3 n, vec3 V, uint key, vec2 uv, vec2 s, uint dress, float aa) {
    float F = glassFresnel(n, V);
    float lit = hf(key, 3u) < gHouseShare ? 1.0 : 0.0;
    vec3 T = vec3(-n.z, 0.0, n.x);
    vec3 d = normalize(vec3(-dot(V, T), -V.y, max(dot(V, n), 0.08)));   // into the room: across, up, in
    vec3 dayIn = ambientLight(n, gHouseH);
    vec3 inside = houseDressing(key, dress, uv, s, d, lit, dayIn, aa);
    vec3 col = inside * (1.0 - F) + envReflection(reflect(-V, n)) * F;
    if (gHouseDist < 150.0) col += paneSheen(gLocalHouse, n, V);   // its lamps' blooms: near only (a far wall's painted panes)
    glassRefl(n, F);
    return col;
}

// A door's lights, a fanlight, a sidelight: the hall behind, its light on as the rooms' are, through reeded or frosted glass
vec3 houseHall(vec3 n, vec3 V, uint key) {
    float F = glassFresnel(n, V);
    float lit = hf(key, 3u) < gHouseShare ? 1.0 : 0.0;
    vec3 warm = mix(vec3(1.0, 0.66, 0.37), vec3(1.0, 0.80, 0.60), hf(key, 5u)) * mix(0.7, 1.2, hf(key, 6u));
    vec3 inside = lit * warm * 0.07 * HOUSE_LAMP_POWER + ambientLight(n, gHouseH) * 0.06;
    vec3 col = inside * (1.0 - F) + envReflection(reflect(-V, n)) * F;
    if (gHouseDist < 150.0) col += paneSheen(gLocalHouse, n, V);
    glassRefl(n, F);
    return col;
}

// HM8a (the user's concept: docs/reference/international-residential/Blocks - Stairwell.png): a stair pane's stairwell
// (HG_STAIR, HG_STAIR_DOOR), traced in the eye's own perspective from wherever it stands: a dog-leg of grey concrete flights (steps
// on an inclined waist, their stringers bare) and landings in a shaft behind the glass, black-painted balustrades (balusters,
// a handrail along each flight meeting its landing's rail at a newel), a flat's door off each floor landing and a round
// bulkhead lamp on the ceiling over each landing, a storey repeating over the next. Its layout and storey from the face
// (house_surf.h HOUSE_STAIR_*). Its frame: r along the flights' run, y up from its storey's floor, w across them.
struct SW {
    int lay;
    bool ground;                 // a ground storey's: a floor under it all, nothing below
    bool hall;                   // HSL_LIFT with no lifts (HOUSE_STAIR_HALL): a hall alone
    float H, Rl, Wd, Lw, g, fw, well, n, rise, tread, k;
};
const float SW_T = 0.22, SW_WV = 0.24, SW_E = 0.06;   // a slab's thickness; a waist's, upright; a step's foot under its root
const int SWM_NONE = 0, SWM_WALL = 1, SWM_CONC = 2, SWM_LAND = 3;
struct SWHit { float t; vec3 n; int m; };

vec3 swInv(vec3 d) { return 1.0 / vec3(abs(d.x) < 1e-5 ? 1e-5 : d.x, abs(d.y) < 1e-5 ? 1e-5 : d.y, abs(d.z) < 1e-5 ? 1e-5 : d.z); }

void swBox(vec3 o, vec3 id, vec3 lo, vec3 hi, int m, inout SWHit h) {
    vec3 a = (lo - o) * id, b = (hi - o) * id;
    vec3 tn = min(a, b), tf = max(a, b);
    float t0 = max(max(tn.x, tn.y), tn.z), t1 = min(min(tf.x, tf.y), tf.z);
    if (t0 < t1 && t0 > -0.002 && t0 < h.t) {
        h.t = t0; h.m = m;
        h.n = t0 == tn.x ? vec3(-sign(id.x), 0.0, 0.0) : t0 == tn.y ? vec3(0.0, -sign(id.y), 0.0) : vec3(0.0, 0.0, -sign(id.z));
    }
}

// A flight, its foot at (rf, yf), rising toward r's sign sg, across w wr. In its own frame (u from its foot along its run):
// steps 0..n-2 (boxes from SW_E under their root to their tread), on the waist (between the root line and its soffit, from
// the foot's landing's soffit up into the landing it climbs to, where the soffit meets the landing's)
void swFlight(SW S, vec3 o, vec3 d, float rf, float yf, float sg, vec2 wr, inout SWHit h) {
    vec3 lo = vec3(sg * (o.x - rf), o.y - yf, o.z), ld = vec3(sg * d.x, d.y, d.z), id = swInv(ld);
    float run = (S.n - 1.0) * S.tread, ext = (S.rise + SW_WV - SW_T) / S.k;
    vec3 a = (vec3(0.0, -SW_T, wr.x) - lo) * id, b = (vec3(run + ext, S.n * S.rise, wr.y) - lo) * id;
    vec3 tn = min(a, b), tf = max(a, b);
    float t0 = max(max(tn.x, tn.y), tn.z), t1 = min(min(tf.x, tf.y), tf.z);
    if (t0 >= t1 || t1 < 0.0 || t0 > h.t) return;
    SWHit q;
    q.t = h.t; q.m = SWM_NONE; q.n = vec3(0.0);
    // the steps over the stretch of run the ray crosses
    float ta = max(t0, 0.0), tb = min(t1, h.t);
    float ua = lo.x + ld.x * ta, ub = lo.x + ld.x * tb;
    int j0 = int(clamp(floor(min(ua, ub) / S.tread), 0.0, S.n - 2.0)), j1 = int(clamp(floor(max(ua, ub) / S.tread), 0.0, S.n - 2.0));
    for (int j = j0; j <= j1; ++j) {
        float fj = float(j);
        swBox(lo, id, vec3(fj * S.tread, fj * S.rise - SW_E, wr.x), vec3((fj + 1.0) * S.tread, (fj + 1.0) * S.rise, wr.y), SWM_CONC, q);
    }
    // the waist: its bounds, and y - k u between -SW_WV and 0
    float A = lo.y - S.k * lo.x, B = ld.y - S.k * ld.x;
    float te = t0, tx = t1;
    vec3 nb = t0 == tn.x ? vec3(-sign(id.x), 0.0, 0.0) : t0 == tn.y ? vec3(0.0, -sign(id.y), 0.0) : vec3(0.0, 0.0, -sign(id.z));
    vec3 nn = nb;
    if (abs(B) < 1e-6) { if (A > 0.0 || A < -SW_WV) tx = -1.0; }
    else {
        float s0 = -A / B, s1 = (-SW_WV - A) / B;
        float en = min(s0, s1);
        tx = min(tx, max(s0, s1));
        if (en > te) { te = en; nn = normalize(B < 0.0 ? vec3(-S.k, 1.0, 0.0) : vec3(S.k, -1.0, 0.0)); }
    }
    if (te < tx && te > -0.002 && te < q.t) { q.t = te; q.m = SWM_CONC; q.n = nn; }
    if (q.m != SWM_NONE) { h.t = q.t; h.m = q.m; h.n = vec3(sg * q.n.x, q.n.y, q.n.z); }
}

// Where the flights stand across w: (A's, B's)
vec4 swFlightsW(SW S) {
    return vec4(S.g, S.g + S.fw, S.g + S.fw + S.well, S.Wd);
}

// The nearest thing the eye meets along d from o (the glass) in the stairwell: its walls, landings, flights; t its wall's
SWHit swTrace(SW S, vec3 o, vec3 d, out float tWall) {
    vec3 id = swInv(d);
    float tr = d.x > 1e-5 ? (S.Rl - o.x) / d.x : d.x < -1e-5 ? -o.x / d.x : 1e9;
    float tw = d.z > 1e-5 ? (S.Wd - o.z) / d.z : d.z < -1e-5 ? -o.z / d.z : 1e9;
    SWHit h;
    h.t = min(tr, tw); h.m = SWM_WALL;
    h.n = tr < tw ? vec3(-sign(d.x), 0.0, 0.0) : vec3(0.0, 0.0, -sign(d.z));
    tWall = h.t;
    if (S.ground) swBox(o, id, vec3(-1.0, -0.5, -1.0), vec3(S.Rl + 1.0, 0.0, S.Wd + 1.0), SWM_LAND, h);
    if (S.lay == HSL_LIFT) { swBox(o, id, vec3(-1.0, S.H - SW_T, -1.0), vec3(S.Rl + 1.0, S.H + 0.5, S.Wd + 1.0), SWM_LAND, h); return h; }
    if (S.lay == HSL_LOBBY) swBox(o, id, vec3(-1.0, S.H - SW_T, -1.0), vec3(S.Rl + 1.0, S.H, S.g), SWM_LAND, h);   // the hall's ceiling
    float y0 = o.y, y1 = o.y + d.y * tWall;
    float kO = floor(o.y / S.H);
    float kmin = max(floor(min(y0, y1) / S.H), kO - 2.0), kmax = min(floor((max(y0, y1) + SW_T) / S.H), kO + 2.0);
    if (S.ground) kmin = max(kmin, 0.0);
    vec4 fw = swFlightsW(S);
    float wl = S.lay == HSL_INTO ? 0.0 : S.g;   // the landings' front edge
    for (float k = kmin; k <= kmax; k += 1.0) {
        float b = k * S.H;
        swBox(o, id, vec3(-1.0, b - SW_T, wl), vec3(S.Lw, b, S.Wd + 1.0), SWM_LAND, h);                              // the floor landing
        swBox(o, id, vec3(S.Rl - S.Lw, b + 0.5 * S.H - SW_T, wl), vec3(S.lay == HSL_INTO ? S.Rl - 0.03 : S.Rl + 1.0, b + 0.5 * S.H, S.Wd + 1.0), SWM_LAND, h);   // the half (clear of a landing window)
        swFlight(S, o, d, S.Lw, b, 1.0, fw.xy, h);
        swFlight(S, o, d, S.Rl - S.Lw, b + 0.5 * S.H, -1.0, fw.zw, h);
    }
    return h;
}

// The floor's line under a point by a wall (a landing's, else the flight's nosing line beside it: b 0 A, 1 B), and its storey
vec2 swFloorAt(SW S, vec3 q, int b) {
    if (q.x < S.Lw + 0.01 || b < 0) { float k = floor((q.y + 0.05) / S.H); return vec2(k * S.H, k); }
    if (q.x > S.Rl - S.Lw - 0.01) { float k = floor((q.y - 0.5 * S.H + 0.05) / S.H); return vec2(k * S.H + 0.5 * S.H, k); }
    float line = b == 0 ? (q.x - S.Lw) * S.k : 0.5 * S.H + (S.Rl - S.Lw - q.x) * S.k;
    float k = floor((q.y - line + 0.05) / S.H);
    return vec2(k * S.H + line, k);
}

// The scheme's (one a block's core: its unit's): walls, a dado, the steel, the doors
const vec3 SW_WALLS[6] = vec3[](vec3(0.58, 0.57, 0.53), vec3(0.60, 0.55, 0.43), vec3(0.47, 0.54, 0.45), vec3(0.45, 0.51, 0.55),
                                vec3(0.50, 0.50, 0.48), vec3(0.62, 0.60, 0.56));
const vec3 SW_DADO[5] = vec3[](vec3(0.22, 0.33, 0.24), vec3(0.34, 0.15, 0.13), vec3(0.17, 0.24, 0.35), vec3(0.30, 0.23, 0.16), vec3(0.29, 0.29, 0.30));
const vec3 SW_DOORS[8] = vec3[](vec3(0.42, 0.43, 0.44), vec3(0.10, 0.15, 0.28), vec3(0.12, 0.22, 0.14), vec3(0.32, 0.08, 0.07),
                                vec3(0.05, 0.05, 0.05), vec3(0.36, 0.24, 0.14), vec3(0.62, 0.61, 0.57), vec3(0.20, 0.30, 0.34));
vec3 swSteel(uint sch) {
    return vec3(0.035, 0.035, 0.037) * mix(0.9, 1.15, hf(sch, 7u));   // black paint (the user, 2026-12-13)
}

// The lamps' light on a point q facing nq (round bulkheads on the ceilings over the landings, their light down), the bounce,
// and the day through the glass
vec3 swLight(SW S, vec3 q, vec3 nq, uint key, float share, vec3 warm, vec3 dayIn, out vec3 lampsNear) {
    vec3 e = vec3(0.0);
    lampsNear = vec3(0.0);
    float wc = 0.5 * ((S.lay == HSL_INTO ? 0.0 : S.g) + S.Wd);
    float kq = floor((q.y + SW_T + 0.01) / S.H);
    for (int i = 0; i < 4; ++i) {
        vec3 p;
        float kk;
        if (i == 0) { kk = kq; p = vec3(0.5 * S.Lw, (kq + 1.0) * S.H - SW_T - 0.03, wc); }
        else if (i == 1) { kk = kq; p = vec3(S.Rl - 0.5 * S.Lw, (kq + 1.5) * S.H - SW_T - 0.03, wc); }
        else if (i == 2) { kk = kq - 1.0; p = vec3(S.Rl - 0.5 * S.Lw, (kq + 0.5) * S.H - SW_T - 0.03, wc); }
        else { kk = -9.0; p = vec3(0.5 * S.Rl, S.H - SW_T - 0.03, S.lay == HSL_LOBBY ? 0.5 * S.g : 0.5 * S.Wd); }
        if (S.lay == HSL_LIFT && i < 3) continue;
        if (i == 3 && !(S.lay == HSL_LOBBY || S.lay == HSL_LIFT)) continue;
        if (S.ground && i < 3 && p.y < 0.0) continue;
        float on = i == 3 || hf(hash3i(key ^ 0x5A17u, int(kk), i == 0 ? 0 : 1, 0), 1u) < share ? 1.0 : 0.0;   // (a lobby's always)
        if (on <= 0.0) continue;
        vec3 L = p - q;
        float d2 = dot(L, L);
        L *= inversesqrt(d2);
        vec3 c = warm * HOUSE_LAMP_POWER * 0.28;
        e += c * (max(dot(nq, L), 0.0) * max(L.y, 0.0) / (d2 + 0.3) + 0.03);   // a disc facing down; its bounce
        lampsNear += c;
    }
    float dg = S.lay == HSL_INTO ? S.Rl - q.x : q.z;
    vec3 toGlass = S.lay == HSL_INTO ? vec3(1.0, 0.0, 0.0) : vec3(0.0, 0.0, -1.0);
    e += dayIn * (0.12 * exp(-0.45 * dg) + 0.04) * (0.6 + 0.4 * max(dot(nq, toGlass), 0.0));
    return e;
}

// The colour of what the eye met: its albedo by what it is, under the lights
vec3 swShade(SW S, vec3 q, vec3 nq, int m, uint sch, uint key, float share, vec3 warm, vec3 dayIn, float aa, out float emit) {
    emit = 0.0;
    vec3 alb;
    vec3 conc = vec3(0.40, 0.41, 0.43) * mix(0.92, 1.06, hf(sch, 3u)) * mix(0.88, 1.06, vnoise(q.xz * 2.3 + q.y * 1.7, 0x5A20u));   // grey (the user)
    float wc = 0.5 * ((S.lay == HSL_INTO ? 0.0 : S.g) + S.Wd);
    if (m == SWM_WALL) {
        // which wall, and the floor beside it
        bool sideR = abs(nq.x) > 0.5;             // an end wall across the run (r 0 or Rl)
        int beside = -1;
        if (!sideR) beside = S.lay == HSL_INTO ? (q.z < 0.5 * S.Wd ? 0 : 1) : 1;
        if (S.lay == HSL_LIFT || S.lay == HSL_LOBBY && q.y < S.H - SW_T && q.z < S.g) beside = -1;
        vec2 fl = swFloorAt(S, q, beside);
        float hab = q.y - fl.x;
        alb = SW_WALLS[min(uint(hf(sch, 1u) * 6.0), 5u)];
        if (hf(sch, 2u) < 0.45) {                 // a dado of gloss paint to 1.1 m, a line over it
            vec3 dado = SW_DADO[min(uint(hf(sch, 4u) * 5.0), 4u)];
            alb = mix(alb, dado, 1.0 - smoothstep(1.1 - aa, 1.1 + aa, hab));
            alb *= 1.0 - 0.6 * boxPulse(hab, 1.1, 1.13, aa);
        }
        alb *= mix(0.55, 1.0, smoothstep(0.02, 0.12 + aa, hab));                 // the skirting's grime
        alb *= mix(0.9, 1.04, vnoise(vec2(q.x + q.z, q.y) * vec2(3.0, 0.6), 0x5A21u));   // scuffs, streaks
        alb *= mix(0.78, 1.0, smoothstep(0.0, 0.9, hab)) * mix(0.85, 1.0, vnoise(vec2(q.x + q.z, q.y) * 0.8, 0x5A25u));   // (soot and grime low down, patchy)
        // a flat's door off the floor landing: in the back wall where the landing is deep enough, else the end wall
        float along = -1.0, dc = 0.0;
        bool lobbyHall = S.lay == HSL_LOBBY && fl.y < 0.5;
        if (S.lay == HSL_INTO) { if (sideR && q.x < 0.5) { along = q.z; dc = 0.5 * S.Wd; } }
        else if (S.lay != HSL_LIFT && !lobbyHall) {
            if (S.Lw >= 1.0) { if (!sideR && q.x < S.Lw) { along = q.x; dc = 0.5 * S.Lw; } }
            else if (sideR && q.x < 0.5) { along = q.z; dc = wc; }
        }
        if (along >= 0.0 && hab > -0.01 && hab < 2.15) {
            float a = along - dc;
            float door = boxPulse(a, -0.5, 0.5, aa) * (1.0 - smoothstep(2.12 - aa, 2.12 + aa, hab));
            if (door > 0.0) {
                vec3 leaf = SW_DOORS[min(uint(hf(hash3i(key ^ 0x5A22u, int(fl.y), 0, 0), 1u) * 8.0), 7u)];
                float frame = 1.0 - boxPulse(a, -0.44, 0.44, aa) * (1.0 - smoothstep(2.05 - aa, 2.05 + aa, hab));
                vec3 dcol = mix(leaf, vec3(0.30, 0.30, 0.29), frame);
                float handle = boxPulse(a, 0.30, 0.40, aa) * boxPulse(hab, 0.98, 1.03, aa);
                float kick = boxPulse(hab, 0.0, 0.22, aa) * (1.0 - frame);
                float closer = boxPulse(a, -0.35, -0.05, aa) * boxPulse(hab, 1.92, 1.99, aa);
                dcol = mix(dcol, vec3(0.55, 0.55, 0.53), kick * 0.7);
                dcol = mix(dcol, vec3(0.04), max(handle, closer));
                alb = mix(alb, dcol, door);
            }
        }
        // a lobby: letter boxes by the hall's end wall; a lift lobby's lifts across its back
        if (S.lay == HSL_LOBBY && sideR && q.x > S.Rl - 0.5 && q.z > 0.2 && q.z < S.g - 0.2 && q.y > 0.9 && q.y < 1.75) {
            vec2 c = vec2(fract((q.z - 0.2) / 0.36), fract((q.y - 0.9) / 0.17));
            float slot = boxPulse(c.y, 0.55, 0.62, aa / 0.17);
            alb = mix(vec3(0.46, 0.47, 0.47), vec3(0.08), max(slot, 1.0 - boxPulse(c.x, 0.03, 0.97, aa / 0.36) * boxPulse(c.y, 0.05, 0.95, aa / 0.17)));
        }
        if (S.lay == HSL_LIFT && S.hall && !sideR && abs(q.x - 0.5 * S.Rl) < 0.72 && q.y > 0.9 && q.y < 1.75) {   // a hall's letter boxes
            vec2 c = vec2(fract((q.x - 0.5 * S.Rl + 0.72) / 0.36), fract((q.y - 0.9) / 0.17));
            float slot = boxPulse(c.y, 0.55, 0.62, aa / 0.17);
            alb = mix(vec3(0.46, 0.47, 0.47), vec3(0.08), max(slot, 1.0 - boxPulse(c.x, 0.03, 0.97, aa / 0.36) * boxPulse(c.y, 0.05, 0.95, aa / 0.17)));
        }
        if (S.lay == HSL_LIFT && !S.hall && !sideR) {
            for (int i = 0; i < 2; ++i) {
                float a = q.x - (0.5 * S.Rl + (i == 0 ? -0.68 : 0.68));
                float fr = boxPulse(a, -0.55, 0.55, aa) * (1.0 - smoothstep(2.25 - aa, 2.25 + aa, q.y));
                float lf = boxPulse(a, -0.45, 0.45, aa) * (1.0 - smoothstep(2.1 - aa, 2.1 + aa, q.y));
                vec3 steel = vec3(0.58, 0.58, 0.57) * mix(0.9, 1.05, vnoise(vec2(q.x * 40.0, q.y * 0.5), 0x5A23u));
                alb = mix(alb, vec3(0.40, 0.40, 0.40), fr);
                alb = mix(alb, steel * (1.0 - 0.7 * boxPulse(a, -0.006, 0.006, aa)), lf);
                float ind = boxPulse(a, -0.18, 0.18, aa) * boxPulse(q.y, 2.32, 2.44, aa);
                alb = mix(alb, vec3(0.03), ind);
                emit = max(emit, ind * 0.3);
            }
            float panel = boxPulse(q.x - 0.5 * S.Rl, -0.06, 0.06, aa) * boxPulse(q.y, 1.0, 1.25, aa);
            alb = mix(alb, vec3(0.5), panel);
        }
    } else if (m == SWM_LAND && nq.y > 0.5) {
        // a landing's floor (a ground storey's hall: tiles)
        bool hall = S.ground && q.y < 0.1;
        if (hall || hf(sch, 5u) < 0.35) {
            vec2 c = q.xz / 0.3;
            vec3 tile = mix(vec3(0.27, 0.26, 0.24), hf(sch, 6u) < 0.5 ? vec3(0.27, 0.16, 0.13) : vec3(0.20, 0.23, 0.21), hf(sch, 8u));
            alb = tile * mix(0.85, 1.1, hf(hash3i(sch, int(floor(c.x)), int(floor(c.y)), 3), 1u));
            alb *= 1.0 - 0.4 * (1.0 - boxPulse(fract(c.x), 0.03, 0.97, aa / 0.3) * boxPulse(fract(c.y), 0.03, 0.97, aa / 0.3));
        } else alb = conc * 0.85;
    } else if (m == SWM_LAND && nq.y < -0.5) {
        // a ceiling: painted, its lamp's disc
        alb = (hf(sch, 9u) < 0.6 ? vec3(0.62, 0.61, 0.58) : conc) * mix(0.8, 1.0, vnoise(q.xz * 1.3, 0x5A24u));
        // (the lamp under a landing of storey K is swLight's for the storey under it, K - 1)
        float kq = floor((q.y + SW_T + 0.01) / S.H);
        bool upper = q.y - kq * S.H > 0.2 * S.H, own = S.lay == HSL_LIFT || S.lay == HSL_LOBBY && q.z < S.g;
        vec2 lc = upper ? vec2(S.Rl - 0.5 * S.Lw, wc) : vec2(0.5 * S.Lw, wc);
        if (own) lc = vec2(0.5 * S.Rl, S.lay == HSL_LOBBY ? 0.5 * S.g : 0.5 * S.Wd);
        float r = length(q.xz - lc);
        float disc = 1.0 - smoothstep(0.15 - aa, 0.15 + aa, r);
        float rim = boxPulse(r, 0.13, 0.155, aa);
        if (disc > 0.0) {
            float on = own || hf(hash3i(key ^ 0x5A17u, int(kq) - 1, upper ? 1 : 0, 0), 1u) < share ? 1.0 : 0.0;
            alb = mix(alb, vec3(0.8), disc);
            emit = disc * (1.0 - rim) * on * 6.0;
            alb = mix(alb, vec3(0.2), rim);
        }
    } else {
        // concrete: treads worn paler in their middle, risers, the stringers' bare face, the soffits
        alb = conc;
        if (nq.y > 0.5) alb *= 0.95;
        if (nq.y < -0.3) alb *= 0.92;
    }
    vec3 lamps;
    vec3 light = swLight(S, q, nq, key, share, warm, dayIn, lamps);
    // the shade in the corners: a floor or ceiling by the walls, a wall by the floor
    float ex = min(q.x, S.Rl - q.x), ez = S.lay == HSL_INTO ? min(q.z, S.Wd - q.z) : S.Wd - q.z;
    if (abs(nq.y) > 0.5) alb *= mix(0.6, 1.0, smoothstep(0.0, 0.35, min(ex, ez)));
    return alb * light + emit * warm * HOUSE_LAMP_POWER * 0.25;
}

// A balustrade on the plane w = const: its handrail along a flight (rf its foot, yfo its storey's offset, sg its way) over
// its nosing line, a flat bottom rail, balusters, newels at its ends; a landing's (ra..rb, its level yfo) at the handrail's
// height where the flight's meets it
float swRailFlight(SW S, float r, float y, float rf, float yfo, float sg, float aa) {
    float u = sg * (r - rf), run = (S.n - 1.0) * S.tread;
    if (u < -0.04 || u > run + 0.04) return 0.0;
    float yl = y - yfo - S.rise - u * S.k;
    float ks = floor((yl + 0.5) / S.H);
    if (S.ground && ks < -0.5) return 0.0;   // (a ground storey's: no flight under its floor, so its rail does not rise through it)
    yl -= ks * S.H;
    float sec = sqrt(1.0 + S.k * S.k), on = step(0.0, u) * step(u, run);
    float m = boxPulse(yl, 0.9 - 0.021 * sec, 0.9 + 0.021 * sec, aa) * on;
    m = max(m, boxPulse(yl, 0.10, 0.10 + 0.03 * sec, aa) * on);
    float sp = 0.11, x = (fract(u / sp) - 0.5) * sp;
    float bal = mix(boxPulse(x, -0.008, 0.008, aa), 0.016 / sp, smoothstep(0.4 * sp, sp, aa));
    m = max(m, bal * boxPulse(yl, 0.1, 0.9, aa) * on);
    float post = max(boxPulse(u, -0.02, 0.02, aa) * boxPulse(yl, -S.rise, 0.96, aa), boxPulse(u - run, -0.02, 0.02, aa) * boxPulse(yl, 0.0, 0.96 + S.rise, aa));
    return max(m, post);
}
float swRailLanding(SW S, float r, float y, float ra, float rb, float yfo, bool noGround, float aa) {
    if (r < ra - 0.02 || r > rb + 0.02) return 0.0;
    float yl = y - yfo;
    float k = floor((yl + 0.5) / S.H);
    if (noGround && k < 0.5) return 0.0;
    yl -= k * S.H;
    float on = boxPulse(r, ra, rb, aa);
    float hr = S.rise + 0.9;
    float m = boxPulse(yl, hr - 0.021, hr + 0.021, aa);
    m = max(m, boxPulse(yl, 0.10, 0.13, aa));
    float sp = 0.11, x = (fract((r - ra) / sp) - 0.5) * sp;
    float bal = mix(boxPulse(x, -0.008, 0.008, aa), 0.016 / sp, smoothstep(0.4 * sp, sp, aa));
    m = max(m, bal * boxPulse(yl, 0.1, hr, aa));
    return m * on;
}

// Frosted glass (the user, 2026-12-13): what stands behind the pane seen through a cone of rays from it (SW_SPREAD, radians),
// so the further back a thing stands the softer it is, under a veil of the light inside (SW_FROST its most)
const float SW_FROST = 0.45, SW_SPREAD = 0.075;
float swVeil(float t) { return SW_FROST * (1.0 - exp(-0.7 * t)); }

// One ray's colour: what it meets, shaded and veiled, the balustrades in front of it (the far one first) over it
vec3 swRay(SW S, vec3 o, vec3 d, uint key, uint sch, float share, vec3 warm, vec3 dayIn, vec3 veilC, float aa0) {
    float tWall;
    SWHit h = swTrace(S, o, d, tWall);
    vec3 q = o + d * h.t;
    float aaH = aa0 * (gHouseDist + h.t) / max(gHouseDist, 0.5) + 0.5 * SW_SPREAD * h.t;
    float emit;
    vec3 col = swShade(S, q, h.n, h.m, sch, key, share, warm, dayIn, aaH, emit);
    col = mix(col, veilC, swVeil(h.t));
    if (S.lay == HSL_LIFT || gHouseDist >= 90.0) return col;
    vec4 fw = swFlightsW(S);
    vec3 steel = swSteel(sch);
    for (int i = 1; i >= 0; --i) {
        float wp = S.lay == HSL_INTO ? (i == 0 ? fw.y - 0.025 : fw.z + 0.025) : (i == 0 ? fw.x + 0.025 : fw.z + 0.025);
        float t = (wp - o.z) / (abs(d.z) < 1e-5 ? 1e-5 : d.z);
        if (t <= 0.0 || t >= h.t) continue;
        vec3 p = o + d * t;
        if (p.x < 0.0 || p.x > S.Rl || S.ground && p.y < 0.0) continue;
        float aaR = aa0 * (gHouseDist + t) / max(gHouseDist, 0.5) + 0.5 * SW_SPREAD * t;
        float a = i == 0 ? swRailFlight(S, p.x, p.y, S.Lw, 0.0, 1.0, aaR) : swRailFlight(S, p.x, p.y, S.Rl - S.Lw, 0.5 * S.H, -1.0, aaR);
        if (i == 0 && S.lay != HSL_INTO) {
            a = max(a, swRailLanding(S, p.x, p.y, 0.0, S.Lw, 0.0, S.lay == HSL_LOBBY, aaR));
            a = max(a, swRailLanding(S, p.x, p.y, S.Rl - S.Lw, S.Rl, 0.5 * S.H, false, aaR));
        }
        if (a <= 0.0) continue;
        vec3 lamps;
        vec3 c = steel * swLight(S, p, normalize(vec3(0.0, 0.25, -sign(d.z))), key, share, warm, dayIn, lamps);
        col = mix(col, mix(c, veilC, swVeil(t)), a);
    }
    return col;
}

vec3 houseStairwell(vec3 n, vec3 V, uint key, vec2 uv, vec2 s, uint fin, uint aux, uint seed, float aa0) {
    float F = glassFresnel(n, V);
    // its layout and storey
    SW S;
    bool set = (fin & HOUSE_STAIR_SET) != 0u;
    S.lay = set ? int((fin >> HOUSE_STAIR_LAYOUT) & 3u) : HSL_ACROSS;
    S.hall = set && (fin & 31u) == HOUSE_STAIR_HALL;
    float off = set ? (S.hall ? 0.03 : float(fin & 31u) * 0.05) : 0.08;
    S.H = set ? 2.6 + 0.06 * float((aux >> HOUSE_AUX_STAIRH) & 31u) : clamp(s.y + 0.30, 2.6, 3.6);
    S.ground = S.lay == HSL_LOBBY || S.lay == HSL_LIFT;
    S.n = max(4.0, floor(0.5 * S.H / 0.175 + 0.5));
    S.rise = 0.5 * S.H / S.n;
    S.fw = 1.0; S.well = 0.12;
    if (S.lay == HSL_INTO) {
        S.tread = 0.26; S.Lw = 1.15; S.g = 0.0;
        S.Rl = 2.0 * S.Lw + (S.n - 1.0) * S.tread;
        S.Wd = 2.0 * S.fw + S.well;
    } else if (S.lay == HSL_LIFT) {
        S.tread = 0.26; S.Lw = 0.0; S.g = 0.0;
        S.Rl = s.x + 0.24; S.Wd = 2.2;
    } else {
        float run0 = (S.n - 1.0) * 0.26;
        S.Rl = max(s.x + 0.24, run0 + 1.5);
        S.Lw = clamp(0.5 * (S.Rl - run0), 0.75, 1.4);
        S.tread = min((S.Rl - 2.0 * S.Lw) / (S.n - 1.0), 0.30);
        S.Lw = 0.5 * (S.Rl - (S.n - 1.0) * S.tread);
        S.g = S.lay == HSL_LOBBY ? 1.5 : 0.35;
        S.Wd = S.g + 2.0 * S.fw + S.well;
    }
    S.k = S.rise / S.tread;
    // the ray in its frame (from the pane's: across, up, in), a stair the way its unit's scheme turns it
    uint sch = hash_combine(seed, 0x5A1Fu);
    bool mir = hf(sch, 10u) < 0.5;
    vec3 T = vec3(-n.z, 0.0, n.x);
    vec3 dp = normalize(vec3(-dot(V, T), -V.y, max(dot(V, n), 0.08)));
    vec3 o, d;
    // HM10: a house's glass stair tower (house_surf.h HOUSE_STAIR_TOWER): each of its three faces looks in on the one stair,
    // in the tower's frame (across its front, up, in from it), the stair centred across it, its flights the tower's depth
    bool tower = !set && (fin & HOUSE_STAIR_TOWER) != 0u;
    if (tower) {
        uint face = fin & 3u;
        float other = 1.4 + 0.15 * float((fin >> HOUSE_STAIR_OTHER) & 15u);
        vec3 nf = face == 0u ? n : face == 1u ? T : -T;          // the front's normal
        vec3 X = vec3(-nf.z, 0.0, nf.x), Z = -nf;
        float Wt = face == 0u ? s.x + 0.04 : other, Dt = face == 0u ? other : s.x + 0.02;
        S.fw = clamp(0.5 * (Dt - S.well - 0.1), 0.7, 1.0);
        S.g = max(0.1, Dt - 2.0 * S.fw - S.well);
        S.Wd = S.g + 2.0 * S.fw + S.well;
        float tx = face == 0u ? uv.x + 0.02 : face == 1u ? 0.0 : Wt;
        float tz = face == 0u ? 0.0 : face == 1u ? Dt - uv.x : uv.x + 0.02;
        float r = tx + 0.5 * (S.Rl - Wt);
        o = vec3(mir ? S.Rl - r : r, uv.y + off, clamp(tz, 0.001, S.Wd - 0.01));
        vec3 rw = -V;
        rw -= n * max(0.0, dot(rw, n) + 0.08);                     // (still in through the glass)
        rw = normalize(rw);
        d = vec3(mir ? -dot(rw, X) : dot(rw, X), rw.y, dot(rw, Z));
    } else if (S.lay == HSL_INTO) {
        float w = uv.x - (0.5 * s.x - 0.5 * S.Wd);
        o = vec3(S.Rl - 0.001, uv.y + off, mir ? S.Wd - w : w);
        d = vec3(-dp.z, dp.y, mir ? -dp.x : dp.x);
    } else {
        float r = uv.x - (0.5 * s.x - 0.5 * S.Rl);
        o = vec3(mir ? S.Rl - r : r, uv.y + off, 0.001);
        d = vec3(mir ? -dp.x : dp.x, dp.y, dp.z);
    }
    float night = 1.0 - smoothstep(0.1, 0.6, gLampDay);
    float share = mix(0.3, 0.9, night);
    vec3 warm = mix(vec3(1.0, 0.84, 0.64), vec3(0.93, 0.96, 1.0), step(0.6, hf(sch, 11u)));
    vec3 dayIn = ambientLight(n, gHouseH);
    // the veil: the light inside (the lamps' and the day's on a wall half a metre in) and a little of the day's off the glass
    vec3 gin = S.lay == HSL_INTO ? vec3(-1.0, 0.0, 0.0) : vec3(0.0, 0.0, 1.0), lampsG;
    vec3 veilC = 0.5 * swLight(S, o + gin * 0.5, -gin, key, share, warm, dayIn, lampsG) + dayIn * 0.1;
    // the cone: 8 rays near, 4 in the street, 1 far (where a pixel is wider than the blur), on a disc turned by the pixel
    int ns = gHouseDist < 25.0 ? 8 : gHouseDist < 60.0 ? 4 : 1;
    vec3 t1 = normalize(cross(d, abs(d.y) < 0.9 ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0))), t2 = cross(d, t1);
    float rot = 6.2831853 * ign(gl_FragCoord.xy);
    vec3 col = vec3(0.0);
    for (int i = 0; i < ns; ++i) {
        float r = ns == 1 ? 0.0 : SW_SPREAD * sqrt((float(i) + 0.5) / float(ns)), a = float(i) * 2.3999632 + rot;
        vec3 di = normalize(d + (cos(a) * t1 + sin(a) * t2) * r);
        if (tower) { if (dot(di, d) < 0.2) di = d; }   // (HM10: a side's ray may run any way in the tower's frame)
        else if (S.lay == HSL_INTO) di.x = min(di.x, -0.05); else di.z = max(di.z, 0.05);   // (still in through the glass)
        col += swRay(S, o, normalize(di), key, sch, share, warm, dayIn, veilC, aa0);
    }
    col /= float(ns);
    vec3 outc = col * (1.0 - F) + envReflection(reflect(-V, n)) * F;
    if (gHouseDist < 150.0) outc += paneSheen(gLocalHouse, n, V);
    glassRefl(n, F);
    return outc;
}

// A far wall's windows, painted in its rhythm (house_surf.h) over its colour c: bays of about 2.7 m along it, a
// window a storey. Each window's key from its bay and storey, the unit and the way the wall faces.
vec3 houseFarWindows(vec3 c, vec3 n, vec3 V, vec2 uv, vec2 fw, uint seed, uint aux) {
    float storeyH = 2.0 + float((aux >> HOUSE_AUX_STOREYH) & 127u) * 0.01;
    // HM8a: a block of flats' (house_surf.h HOUSE_AUX_BLOCK): up to 32 storeys (HM9a1), bays of 3 m, its plinth in 4 cm and
    // its length in 2 dm
    bool blk = (aux & HOUSE_AUX_BLOCK) != 0u;
    float plinth = float((aux >> HOUSE_AUX_PLINTH) & 255u) * (blk ? 0.04 : 0.01);
    uint sn = (aux >> HOUSE_AUX_STOREYS) & 3u;
    if (blk) sn |= ((aux >> HOUSE_AUX_STOREYS_HI) & 3u) << 2 | ((aux >> HOUSE_AUX_STOREYS_TOP) & 1u) << 4;
    float storeys = float(sn + 1u);   // storeys less one (1-4, HM5e1; blocks 1-32)
    float L = blk ? float((aux >> HOUSE_AUX_LENGTH) & 511u) * 0.2 : float((aux >> HOUSE_AUX_LENGTH) & 1023u) * 0.1;
    float nb = max(1.0, floor(L / (blk ? 3.05 : 2.7) + 0.5)), bw = L / nb, ww = blk ? min(1.6, bw - 1.1) : min(1.2, bw - 0.6);
    float k = floor((uv.y - plinth) / storeyH);
    if (ww <= 0.3 || k < 0.0 || k >= storeys || L <= 1.4) return c;
    float fy = uv.y - plinth - k * storeyH;
    float sill = blk ? 0.9 : k < 0.5 ? 0.75 : 0.85, head = min(blk ? 2.3 : 2.15, storeys * storeyH - k * storeyH - 0.25);
    float bx = fract(uv.x / bw) * bw - 0.5 * bw;
    float aa = max(fw.x, fw.y);
    float win = (1.0 - smoothstep(0.5 * ww - aa, 0.5 * ww + aa, abs(bx))) * (smoothstep(sill - aa, sill + aa, fy) - smoothstep(head - aa, head + aa, fy));
    if (win <= 0.0 || head <= sill + 0.6) return c;
    int facing = int(round(atan(n.z, n.x) * 0.63661977)) & 3;
    uint key = hash3i(seed ^ 0x6A56u, int(floor(uv.x / bw)), int(k), facing);
    vec3 g = houseGlass(n, V, key, vec2(bx + 0.5 * ww, fy - sill), vec2(ww, head - sill), 255u, aa);
    gRefl.w *= win;
    return mix(c, g, win);
}

// A shop front under a house (HM5e1; house_surf.h: HF_GARAGE, pattern 1): its roller shutter down out of its hours, else
// rolled up into its box over the shop behind, lit by its own strip light: shelves of goods in bays over a counter. Shops
// keep their own hours (HM6b: the unit's code, house_surf.h HOUSE_AUX_HOURS, on the vendors' clock as the light under its
// head is; one in ten empty, its shutter never up); key: its unit's.
vec3 houseShop(vec3 p, vec3 n, vec3 V, vec2 uv, vec2 s, uint seed, uint col, uint aux, float aa, float h, float wet) {
    uint key = hash_combine(seed, 0x5409u);   // HM6b: the unit's (src/gen/home_shell.c home_shop_white keys its light's white so)
    uint code = (aux >> HOUSE_AUX_HOURS) & 127u;
    bool open = code != HOUSE_SHOP_VACANT && vendorOpen(code);
    const float boxH = 0.34;
    vec3 spec;
    if (open && uv.y < s.y - boxH) {
        // the shop: shelves every 0.42 m, packs on them 4-12 cm wide, each its own height and colour (mostly card, tins
        // and grey, a few printed), the back wall dark behind and over them, each shelf's shadow under the next; a
        // counter's dark front below 0.9 m at one side
        float fy = fract(uv.y / 0.42), row = floor(uv.y / 0.42);
        float pw = mix(0.05, 0.12, hf(hash3i(key, int(row), 0, 9), 1u));
        float px = uv.x / pw;
        uint pk = hash3i(key, int(floor(px)), int(row), 5);
        float tallP = mix(0.3, 0.82, hf(pk, 1u));
        vec3 card = mix(vec3(0.36, 0.28, 0.19), vec3(0.46, 0.45, 0.42), hf(pk, 2u));
        vec3 accent = vec3(hf(pk, 3u), hf(pk, 4u), hf(pk, 5u));
        accent = mix(vec3(dot(accent, vec3(0.333))), accent, 0.6) * 0.55 + 0.06;
        vec3 goods = mix(card, accent, step(0.72, hf(pk, 6u)));
        float edge = aa / pw * 2.0;
        float inPack = (1.0 - smoothstep(tallP - 0.02, tallP, fy)) * smoothstep(0.06, 0.06 + edge, fract(px)) * step(0.06, fy);
        inPack *= step(0.12, hf(pk, 7u));                                                  // a gap where a pack has gone
        vec3 inside = mix(vec3(0.07, 0.065, 0.06), goods * mix(0.7, 1.0, fy / max(tallP, 0.1)), inPack);
        inside *= 1.0 - 0.45 * smoothstep(0.7, 1.0, fy);                                     // under the shelf over it
        inside = mix(inside, vec3(0.42, 0.41, 0.39), 1.0 - smoothstep(0.0, 0.05 + aa * 3.0, fy));   // the shelf's edge
        float counter = step(uv.y, 0.9) * step(hf(key, 6u) < 0.5 ? uv.x : s.x - uv.x, 0.45 * s.x);
        inside = mix(inside, vec3(0.04, 0.035, 0.03), counter * 0.85);
        vec3 light = mix(vec3(1.0, 0.84, 0.62), vec3(0.86, 0.95, 1.0), step(0.55, hf(key, 2u))) * mix(0.55, 1.1, hf(key, 3u));
        float fall = mix(0.5, 1.0, smoothstep(0.0, s.y - boxH, uv.y));
        gRefl.w *= 0.0;
        return inside * light * fall * 0.85;
    }
    // the shutter down, or its box over the open shop: galvanised slats, sooted and streaked; a few painted
    vec3 alb = mix(vec3(0.30, 0.31, 0.32), H_GARAGE[col % 12u] * 0.8, step(0.75, hf(key, 5u)));
    float grime = 0.55 + 0.6 * fbm(vec2(uv.x * 0.9, uv.y * 0.9) + vec2(float(key & 255u)), 0x5417u);
    vec3 nn = n;
    vec2 q = vec2(uv.x, -uv.y);
    vec3 T = normalize(vec3(n.z, 0.0, -n.x)), B = vec3(0.0, 1.0, 0.0);
    if (pbrLoaded(PBR_SHUTTER)) { Grain g = pbrGrain(PBR_SHUTTER, q, dFdx(q), dFdy(q), T, B, n); alb *= g.tint * g.ao; nn = g.n; }
    else alb *= 0.65 + 0.35 * smoothstep(0.3, 0.5, abs(fract(uv.y / 0.08) - 0.5) * 2.0);
    float rail = step(uv.y, 0.06);   // the bottom rail
    alb *= grime * mix(1.0, 0.6, rail);
    // HM6d1: tagged as the street's shutters are (the district's level)
    // (one spot the shutter's width, so a piece is never cut by its edges)
    if (pbrLoaded(PBR_GRAFFITI)) {
        float chance = pbrParams(PBR_GRAFFITI).z * graffitiLevel();
        vec4 graf = graffitiPaint(graffitiBand(vec2(uv.x, uv.y), vec2(dFdx(uv.x), dFdx(uv.y)), vec2(dFdy(uv.x), dFdy(uv.y)),
                                               hash_combine(key, 0x6A21u), 0.2, min(s.y - boxH - 0.05, 2.7), s.x, chance, 1));
        alb = mix(alb, graf.rgb, graf.a);
    }
    alb *= mix(1.0, 0.75, wet);
    vec3 diff = wallLighting(p, nn, V, mix(20.0, 60.0, wet), mix(0.12, 0.35, wet), h, spec);
    return alb * diff + spec;
}

// A door's leaves (house_surf.h HF_DOOR): pattern 4 a pair of plank leaves, iron-studded, ring handles (HM5e1: an arched
// door's, China's gate's), else panels.
float houseDoorPlanks(vec2 uv, vec2 s, float aa, inout vec3 alb) {
    float leaf = abs(uv.x - 0.5 * s.x);
    float board = 1.0 - 0.4 * (1.0 - hStripe(fract(uv.x / 0.15), 0.05, 0.95, aa / 0.15));
    float split = smoothstep(0.012, 0.012 + aa, leaf);
    vec2 st = vec2((fract(uv.x / 0.3) - 0.5) * 0.3, (fract(uv.y / 0.35) - 0.5) * 0.35);
    float stud = (1.0 - smoothstep(0.016, 0.016 + aa, length(st))) * step(0.15, uv.y);
    float ring = 0.0;
    for (int k = 0; k < 2; ++k) {
        vec2 rc = vec2(0.5 * s.x + (k == 0 ? -0.16 : 0.16), 1.15);
        ring = max(ring, 1.0 - smoothstep(0.008, 0.008 + aa, abs(length(uv - rc) - 0.055)));
    }
    alb = mix(alb, vec3(0.06, 0.055, 0.05), max(stud * 0.85, ring));
    return board * mix(0.3, 1.0, split);
}

/* HM5n2b1: a garage door, the user's art (house_garage_<kind>, tools/garage_pack.py: raised panels, ribbed steel, boards)
 * fitted to its opening s a whole number of times each way, its relief parallax occlusion mapped and self-shadowed; the
 * painted ones in the row's garage colour (the art is white), the boards as stained; a lift handle across its middle (the
 * art has none). uv: metres from the opening's lower left; uvx, uvy their screen derivatives (taken in uniform flow). */
vec3 houseGarageDoor(vec3 p, vec3 n, vec3 V, vec2 uv, vec2 uvx, vec2 uvy, vec2 s, uint col, int m, float h, float wet,
                     uint aux, uint up, uint seed) {
    vec2 tile = pbrTile(m);
    vec2 cnt = max(vec2(1.0), floor(s / tile + 0.5));
    vec2 k = tile * cnt / max(s, vec2(0.1));              // metres of art a metre of door
    vec2 q = vec2(uv.x, s.y - uv.y) * k;                   // image right, image down
    vec2 qx = vec2(uvx.x, -uvx.y) * k, qy = vec2(uvy.x, -uvy.y) * k;
    vec3 px = dFdx(gWorld), py = dFdy(gWorld);
    vec3 T = px * uvy.y - py * uvx.y, B = py * uvx.x - px * uvy.x;   // the ways uv.x and uv.y grow (a mirrored row's)
    T = normalize(T - n * dot(T, n) + 1e-7); B = normalize(B - n * dot(B, n) + 1e-7);
    Grain g = pbrGrainRelief(m, q, qx, qy, T, B, n, V);
    vec3 alb = pbrAlbedoMean(m) * g.tint * g.ao * pbrParams(m).z;
    if (m != PBR_HOUSE_GARAGE_TIMBER) alb *= H_GARAGE[col % 12u] / 0.66;
    vec3 nn = g.n;
    // HM7b3: a lock-up's door, worn as its row is (house_surf.h HOUSE_AUX_LOCKUP): its paint faded and chalky, rust bleeding up
    // from its foot and out of its edges, streaks run down from its head, tagged as the street's shutters are
    if ((aux & HOUSE_AUX_LOCKUP) != 0u) {
        float wr = up == 0u ? 0.45 : up == 1u ? 0.6 : 1.0;
        alb = houseFade(alb, max(up, 1u), 1.6)   /* (never fresh: a lock-up is nobody's front) */;
        float edge = min(min(uv.x, s.x - uv.x), s.y - uv.y);
        float rn = fbm(uv * vec2(3.0, 5.0) + vec2(float(seed & 255u) * 0.71), 0x7A11u);
        float rust = (1.0 - smoothstep(0.0, mix(0.12, 0.45, wr) * (0.6 + 0.8 * rn), uv.y)) + (1.0 - smoothstep(0.0, 0.08 * wr, edge)) * rn;
        rust = clamp(rust * wr * smoothstep(0.35, 0.6, rn + 0.25 * wr), 0.0, 1.0);
        alb = mix(alb, vec3(0.16, 0.07, 0.03) * mix(0.7, 1.2, rn), rust * 0.85);
        float streak = smoothstep(0.55, 0.9, vnoise(vec2(uv.x * 9.0, 0.5) + vec2(float(seed & 63u)), 0x7A12u)) * smoothstep(s.y - 1.4, s.y, uv.y);
        alb *= 1.0 - 0.25 * wr * streak;
        if (pbrLoaded(PBR_GRAFFITI)) {
            float chance = pbrParams(PBR_GRAFFITI).z * graffitiLevel() * (up == 0u ? 0.2 : up == 1u ? 0.5 : 0.9);
            vec4 graf = graffitiPaint(graffitiBand(uv, uvx, uvy, hash_combine(seed, 0x6A22u), 0.25, min(s.y - 0.15, 2.0), s.x, chance, 1));
            alb = mix(alb, graf.rgb, graf.a);
        }
    }
    // the lift handle: a dark grip 0.24 m across, 0.45 m up the middle, standing proud (its top lit, its underside dark)
    float aa = max(length(vec2(uvx.x, uvy.x)), length(vec2(uvx.y, uvy.y))) + 1e-4;
    vec2 hd = abs(vec2(uv.x - 0.5 * s.x, uv.y - 0.45)) - vec2(0.12, 0.016);
    float grip = 1.0 - smoothstep(0.0, aa, max(hd.x, hd.y));
    if (grip > 0.0) {
        alb = mix(alb, vec3(0.035, 0.034, 0.032), grip);
        nn = normalize(mix(nn, normalize(n + B * clamp((uv.y - 0.45) / 0.016, -1.0, 1.0) * 0.9), grip));
    }
    alb *= mix(1.0, 0.75, wet);
    vec3 spec;
    reliefLightsOn();
    vec3 diff = wallLighting(p, nn, V, mix(30.0, 60.0, wet), mix(0.08, 0.25, wet) * grainSpec(g), h, spec);
    reliefLightsOff();
    return alb * diff + spec;
}

/* HM9a3 (G3): a slogan painted by hand on a brutalist block's blank wall, in the city's way with lettering (no real text, as
 * its signs): capitals of a pseudo-Latin hand, a few strokes each from a stencil of sixteen (the box's sides, its middles, its
 * diagonals, a bowl), in words along centred, ragged lines; painted on its tag face (src/gen/home_shell.c
 * slogan_face) over the wall's own shading. */
float sloganGlyph(uint h, vec2 q) {
    // the strokes each letter shape uses (bits: 0 left, 1 right, 2 stem, 3 top, 4 middle, 5 foot, 6 and 7 the diagonals, 8 V's left, 9 V's
    // right, 10 A's left, 11 A's right, 12 K's arm, 13 K's leg, 14 a bowl, 15 a half middle)
    // (A E F H I K L M N O T U V X Z, a barred bowl, C, R, F's kin, an open A)
    const uint M[20] = uint[](0x0C10u, 0x0039u, 0x8009u, 0x0013u, 0x002Cu, 0x3001u, 0x0021u, 0x0303u, 0x0043u, 0x4000u,
                              0x000Cu, 0x0023u, 0x0300u, 0x00C0u, 0x00A8u, 0x4004u, 0x0029u, 0x800Bu, 0x0019u, 0x8C00u);
    uint mask = M[h % 20u];
    float d = 1e9;
    if ((mask & 0x0001u) != 0u) d = min(d, segDist(q, vec2(0.0, 0.0), vec2(0.0, 1.0)));
    if ((mask & 0x0002u) != 0u) d = min(d, segDist(q, vec2(1.0, 0.0), vec2(1.0, 1.0)));
    if ((mask & 0x0004u) != 0u) d = min(d, segDist(q, vec2(0.5, 0.0), vec2(0.5, 1.0)));
    if ((mask & 0x0008u) != 0u) d = min(d, segDist(q, vec2(0.0, 1.0), vec2(1.0, 1.0)));
    if ((mask & 0x0010u) != 0u) d = min(d, segDist(q, vec2(0.0, 0.5), vec2(1.0, 0.5)));
    if ((mask & 0x0020u) != 0u) d = min(d, segDist(q, vec2(0.0, 0.0), vec2(1.0, 0.0)));
    if ((mask & 0x0040u) != 0u) d = min(d, segDist(q, vec2(0.0, 1.0), vec2(1.0, 0.0)));
    if ((mask & 0x0080u) != 0u) d = min(d, segDist(q, vec2(0.0, 0.0), vec2(1.0, 1.0)));
    if ((mask & 0x0100u) != 0u) d = min(d, segDist(q, vec2(0.0, 1.0), vec2(0.5, 0.0)));
    if ((mask & 0x0200u) != 0u) d = min(d, segDist(q, vec2(0.5, 0.0), vec2(1.0, 1.0)));
    if ((mask & 0x0400u) != 0u) d = min(d, segDist(q, vec2(0.0, 0.0), vec2(0.5, 1.0)));
    if ((mask & 0x0800u) != 0u) d = min(d, segDist(q, vec2(0.5, 1.0), vec2(1.0, 0.0)));
    if ((mask & 0x1000u) != 0u) d = min(d, segDist(q, vec2(0.0, 0.45), vec2(1.0, 1.0)));
    if ((mask & 0x2000u) != 0u) d = min(d, segDist(q, vec2(0.3, 0.6), vec2(1.0, 0.0)));
    if ((mask & 0x4000u) != 0u) d = min(d, abs(length((q - 0.5) * vec2(2.0, 2.0)) - 1.0) * 0.5);
    if ((mask & 0x8000u) != 0u) d = min(d, segDist(q, vec2(0.0, 0.5), vec2(0.6, 0.5)));
    return d;
}
// the paint's cover (0-1) at P (metres from the plate's lower left) of a slogan W wide in n lines
float sloganPaint(vec2 P, float px, float W, int n, uint h) {
    const float LH = HOUSE_SLOGAN_LINE, CW = HOUSE_SLOGAN_CELL;
    int j = n - 1 - int(floor((P.y - 0.05) / LH));   // (from the top line)
    if (j < 0 || j >= n || P.y < 0.05) return 0.0;
    int maxC = int(floor((W - 0.2) / CW));
    uint hl = hash_combine(h, 0x510Au + uint(j));
    int len = maxC - int(hf(hl, 1u) * float(maxC) * 0.45);   // (ragged)
    float x0 = 0.5 * (W - float(len) * CW);
    int c = int(floor((P.x - x0) / CW));
    if (c < 0 || c >= len) return 0.0;
    // words of 2-7 letters, a space between: walk the line to this cell
    int at = 0, w = 0;
    bool space = false;
    for (int t = 0; t < 32; ++t) {
        int wl = 2 + int(hf(hl, 10u + uint(t)) * 6.0);
        if (c < at + wl) { space = false; w = t; break; }
        if (c == at + wl) { space = true; break; }
        at += wl + 1;
    }
    if (space) return 0.0;
    uint hg = hash_combine(hl, uint(c) * 131u + uint(w));
    // the hand: each letter a little off its line and turned, sized unevenly
    vec2 cell = vec2(P.x - x0 - float(c) * CW, P.y - 0.05 - float(n - 1 - j) * LH);
    vec2 g0 = vec2(0.06 + 0.03 * (hf(hg, 2u) - 0.5), 0.07 + 0.05 * (hf(hg, 3u) - 0.5));
    float sz = mix(0.88, 1.1, hf(hg, 4u)), a = (hf(hg, 5u) - 0.5) * 0.14;
    vec2 q = (cell - g0) / (vec2(0.28, 0.40) * sz);
    q = vec2(cos(a) * (q.x - 0.5) - sin(a) * (q.y - 0.5), sin(a) * (q.x - 0.5) + cos(a) * (q.y - 0.5)) + 0.5;
    float dist = sloganGlyph(hg >> 3, q) * 0.32 * sz;   // (metres, roughly)
    float stroke = 0.03 * mix(0.8, 1.2, vnoise(P * 7.0, 0x510Bu));   // (a roller's half-width, uneven)
    float cover = 1.0 - smoothstep(stroke - px, stroke + px, dist);
    return cover * mix(0.75, 1.0, vnoise(P * 30.0, 0x510Cu));   // (dry-brushed)
}

// the slogan's paint over the wall at q (metres from its lower left) of its code (width in 0.25 m, lines - 1): cream or white
// emulsion, sooted, the older faded; its cover in .a
vec4 houseSlogan(vec2 q, uint code, uint h) {
    float W = float(code & 31u) * 0.25;
    int nl = int((code >> 5) & 3u) + 1;
    float px = max(fwidth(q.x), fwidth(q.y)) + 1e-4;
    float a = sloganPaint(q, px, W, nl, h) * mix(0.7, 0.95, hf(h, 0x510Du));
    return vec4(houseSoot(hf(h, 0x510Eu) < 0.6 ? vec3(0.66, 0.61, 0.48) : vec3(0.70, 0.70, 0.67)), a);
}

vec3 shadeHouse(vec3 p, vec3 rel, vec3 n, vec2 uv, uint seed, uvec4 prm, uint aux) {
    vec3 V = -normalize(rel);
    gLocalHouse = p;
    uint surf = prm.y & HOUSE_SURF_MASK, fin = prm.z, col = prm.w;
    uint up = (prm.y >> HOUSE_SURF_UPKEEP) & 3u;                       // HM6d1: its unit's upkeep
    bool street = (prm.y & HOUSE_SURF_STREET) != 0u, stain = (prm.y & HOUSE_SURF_STAIN) != 0u;
    float wear = houseWear(up);
    float h = p.y - gBase;
    gHouseDist = length(rel);
    gHouseH = h;
    gHouseShare = houseWindowShare(gLampDay, gSkyCover);
    float wet = WETNESS > 0.0 ? WETNESS * (1.0 - shelterAt(rel)) : 0.0;
    vec2 uvx = dFdx(uv), uvy = dFdy(uv);
    vec2 fw = vec2(length(vec2(uvx.x, uvy.x)), length(vec2(uvx.y, uvy.y))) + 1e-4;
    float vary = mix(0.88, 1.12, hf(seed, 0x41u));
    vec3 alb, nn = n, spec;
    float shin = 12.0, specK = 0.04;

    // far off (past HOME_FAR_SHADE: the far shells and the near layer's edge): the palette's colour under the
    // lights, without the grain, the courses or the noise, which a pixel there spans many of (the grain's
    // average shade stands in for them)
    if (gHouseDist > HOME_FAR_SHADE && surf != HF_GLASS) {
        if (surf == HF_ROOF || surf == HF_FLAT) alb = houseRoofColour(fin, col) * 0.85 * mix(0.7, 1.05, vnoise(gWorld.xz * 0.15, 0x4A12u));
        if (surf == HF_ROOF && fin == HRM_METAL && up >= 1u) alb = mix(alb, vec3(0.13, 0.06, 0.03), up == 2u ? 0.55 : 0.12);   // (HM6d2: its rust's mean)
        else if (surf == HF_SOFFIT || surf == HF_FASCIA || surf == HF_TRIM || surf == HF_CEILING) alb = H_TRIM[col & 7u] * 0.9;
        else if (surf == HF_DOOR) alb = H_DOOR[col % 12u];
        else if (surf == HF_GARAGE) alb = H_GARAGE[col % 12u];
        else if (surf == HF_STEP) alb = vec3(0.30, 0.29, 0.27);
        else alb = houseWallColour(fin, col) * (fin == HW_SIDING ? 0.85 : 0.82);
        alb *= vary * mix(1.0, 0.75, wet) * (1.0 - 0.07 * wear);   // (HM6d1: the near grime's mean)
        vec3 diff = wallLighting(p, n, V, mix(12.0, 60.0, wet), surf == HF_ROOF ? mix(0.05, 0.35, wet) : 0.04, h, spec);
        vec3 c = alb * diff + spec;
        if ((aux & HOUSE_AUX_WINDOWS) != 0u && surf == HF_WALL) c = houseFarWindows(c, n, V, uv, fw, seed, aux);
        return c;
    }

    if (surf == HF_GLASS) {
        vec2 s = vec2(float((aux >> HOUSE_AUX_W) & 1023u), float((aux >> HOUSE_AUX_H) & 1023u)) * 0.01;
        float aa = max(fw.x, fw.y);
        float bars = houseBars(uv, s, (aux >> HOUSE_AUX_PATTERN) & 15u, aa);
        // HM5: where the kit's frame stands in it, its bars are painted only as the frame shrinks away (kit_gpu.c:
        // a frame fades out over the last quarter of KIT_DISTANCE)
        if ((aux & HOUSE_AUX_FRAMED) != 0u) bars *= smoothstep(92.0, 116.0, gHouseDist);
        // HM5d1: leaded lights: diamond cames over the top lights (over the kit's transom at 0.72), near and far
        if (((aux >> HOUSE_AUX_PATTERN) & 15u) == HG_LEADED) bars = max(bars, 0.85 * houseCames(uv, s, aa));
        // the window's own key, from its lower left corner (an opening's u runs along (-n.z, n.x): src/city/homes.c)
        vec3 c = gWorld - uv.x * vec3(-n.z, 0.0, n.x) - vec3(0.0, uv.y, 0.0);
        uint key = hash3i(seed ^ 0x6A55u, int(round(c.x * 4.0)), int(round(c.y * 4.0)), int(round(c.z * 4.0)));
        // HM5c2: an insertion's panes share their storey's key (a ribbon window lit as one room)
        if ((aux & HOUSE_AUX_SHARED) != 0u) key = hash3i(seed ^ 0x6A57u, int(round(c.y * 4.0)), int((aux >> HOUSE_AUX_INS) & 15u), 0);
        uint gpat = (aux >> HOUSE_AUX_PATTERN) & 15u;
        vec3 glass = gpat == HG_STAIR || gpat == HG_STAIR_DOOR ? houseStairwell(n, V, key, uv, s, fin, aux, seed, aa) : houseGlass(n, V, key, uv, s, fin, aa);
        vec3 diff = wallLighting(p, n, V, 30.0, 0.15, h, spec);
        vec3 frame = H_TRIM[col & 7u] * 0.9 * diff + spec;
        gRefl.w *= 1.0 - bars;
        return mix(glass, frame, bars);
    }

    if (surf == HF_ROOF) {
        alb = houseRoofColour(fin, col) * vary;
        vec3 T = abs(n.y) > 0.98 ? vec3(1.0, 0.0, 0.0) : normalize(vec3(n.z, 0.0, -n.x)), B = normalize(cross(n, T));   // (level: a kit dormer's cheek's top)
        if (dot(B, vec3(0.0, 1.0, 0.0)) < 0.0) B = -B;
        vec2 q = vec2(uv.x, -uv.y);
        // HM6d2: a patch's face over the covering (src/gen/home_roof_wear.c, whole tiles on the set's own grid): newer tiles,
        // or a slipped tile's hole (its weight 0.5): the felt and the dark of the roof space under it
        bool patchNew = stain && gHouseStain > 0.75, slipped = stain && !patchNew;
        if (slipped) {
            float fe = vnoise(gWorld.xz * 9.0 + gWorld.y * 7.0, 0x6E10u);
            alb = vec3(0.028, 0.026, 0.024) * mix(0.7, 1.3, fe);
            vec3 diff = wallLighting(p, n, V, 8.0, 0.02, h, spec);
            return alb * diff * 0.6 + spec * 0.3;
        }
        int m = houseRoofSet(fin);
        // HM6d2: a run-down sheet roof is on the rusting set, its paint the roof's own colour where it holds
        bool rustSet = fin == HRM_METAL && up == 2u && pbrLoaded(PBR_HOUSE_SHEET_RUST);
        if (rustSet) m = PBR_HOUSE_SHEET_RUST;
        // a sheet roof sheet by sheet (a metre across on the set's own repeat, a lap every 2.4 m up the slope), each its own age
        float sheetAge = 0.0;
        uint sk = 0u;
        if (fin == HRM_METAL) {
            float sy = floor(uv.y / 2.4 + hf(seed, 0x6E02u));
            sk = hash2i(seed ^ 0x6E01u, int(floor(uv.x)), int(sy));
            sheetAge = hfloat(sk);
            q.y += float(sk & 255u) * 0.37;   // (each sheet its own rust and grime: shifted down its ribs, which keeps them in line)
        }
        if (pbrLoaded(m)) {
            // PD1: the covering's relief, parallax occlusion mapped where its set has a depth (its laps, rolls, ribs), shadowing
            // its own lights below
            vec2 qs = q * (fin == HRM_GLAZED ? 0.85 : 1.0);
            Grain g = pbrGrainRelief(m, qs, dFdx(qs), dFdy(qs), T, B, n, V);
            alb *= g.tint * g.ao;
            if (patchNew) {
                // HM6d2: newer tiles, shaded from the covering's colour as it came from the yard: none of the set's lichen and
                // grime (its tint mostly gone, its relief's occlusion kept), the colour unfaded (more saturated). A repair is
                // matched (most of a kept house's) or another batch, the palette's next colour (most of a run-down house's);
                // new slate darker and bluer whichever, and glossier (below)
                uint pk = hash_combine(seed, 0x6E05u);
                bool other = hfloat(pk) < (up == 0u ? 0.4 : up == 1u ? 0.65 : 0.8);
                vec3 c0 = houseRoofColour(fin, other ? col + 1u + (pk & 1u) : col);
                float l0 = dot(c0, vec3(0.2126, 0.7152, 0.0722));
                c0 = max(mix(vec3(l0), c0, 1.4), vec3(0.0));
                // (old concrete, shingles and glaze fade paler, so new ones are darker; old clay darkens with lichen, so new
                // clay is brighter)
                if (fin == HRM_SLATE) c0 = c0 * vec3(0.8, 0.86, 1.02);
                else if (fin == HRM_CLAY || fin == HRM_BARREL) c0 *= 1.15;
                else c0 *= 0.62;
                alb = c0 * mix(g.tint, vec3(1.0), 0.75) * g.ao;
            }
            nn = g.n;
            specK = (fin == HRM_METAL ? 0.12 : 0.05) * grainSpec(g) * (patchNew ? (fin == HRM_SLATE ? 2.2 : 1.4) : 1.0);
            if (fin == HRM_METAL) {
                shin = 40.0;
                // the rust under the paint (the rusting set's albedo: its red over its blue), on this sheet's own stretch
                vec3 raw = rustSet ? g.tint * g.ao * vec3(0.166, 0.247, 0.280) : vec3(0.0);
                if (!rustSet && up >= 1u && pbrLoaded(PBR_HOUSE_SHEET_RUST)) {
                    Grain r = pbrGrain(PBR_HOUSE_SHEET_RUST, q, dFdx(q), dFdy(q), T, B, n);
                    raw = r.tint * vec3(0.166, 0.247, 0.280);
                }
                float red = raw.r - raw.b;   // paint about -0.15, rust over 0
                float lum = dot(raw, vec3(0.2126, 0.7152, 0.0722));
                // the rust's colour: a rust palette lit by the set's own (its dark rust is near black, a sheet of it a hole)
                vec3 rustC = mix(vec3(0.20, 0.085, 0.035), vec3(0.38, 0.18, 0.075), clamp(lum * 4.0, 0.0, 1.0));
                // rust spreads in zones (where water sits, under the laps), not pixel by pixel: the set's mask moved by a slow field
                float zone = vnoise(q * vec2(0.9, 0.45) + float(sk & 63u), 0x6E04u) - 0.5;
                float rust = 0.0;
                if (rustSet) {
                    // run-down: most sheets rusty, the oldest through; a newer galvanised one now and then
                    rust = smoothstep(-0.08, 0.04, red + 0.3 * zone + 0.16 * (sheetAge - 0.45));
                    vec3 paint = houseRoofColour(fin, col) * vary * mix(0.75, 1.15, clamp(lum * 2.2, 0.0, 1.0));
                    alb = mix(paint, rustC, rust) * g.ao;
                    if (sheetAge < 0.12) { alb = vec3(0.42, 0.43, 0.44) * g.ao * mix(0.8, 1.0, lum * 3.0); rust = 0.0; shin = 70.0; }
                } else if (up == 1u) {
                    // tired: rust bleeding from the laps (the foot of each sheet) and from the older sheets' fixings
                    float lap = 1.0 - smoothstep(0.0, 0.5, fract(uv.y / 2.4 + hf(seed, 0x6E02u)) * 2.4);
                    rust = smoothstep(-0.02, 0.06, red + 0.15 * zone) * clamp(lap * 0.9 + smoothstep(0.6, 1.0, sheetAge) * 0.7, 0.0, 1.0);
                    alb = mix(alb, rustC * g.ao, rust * 0.85);
                } else if (sheetAge < 0.1) alb *= vec3(1.12, 1.12, 1.16);   // kept: a newer sheet among them
                // rusted through: a few holes where the rust is deepest on the oldest sheets, the roof space's dark under them
                if (rustSet && sheetAge > 0.88) {
                    float hole = smoothstep(0.8, 0.84, vnoise(q * vec2(1.6, 0.8), 0x6E03u) * 0.75 + rust * 0.25);
                    alb = mix(alb, vec3(0.01), hole);
                    specK *= 1.0 - hole;
                }
                specK *= 1.0 - 0.8 * rust;
                shin = mix(shin, 10.0, rust);
            }
        } else {
            vec2 cr = houseCourses(fin, uv, fw, seed);
            alb *= cr.x * (0.85 + 0.3 * vnoise(gWorld.xz * 0.7, 0x4A11u));
            nn = normalize(n - B * cr.y * 0.6);
            if (fin == HRM_METAL) { float r = cos(uv.x / 0.076 * 6.2831853); nn = normalize(n + T * r * 0.35); shin = 40.0; specK = 0.2; }
        }
        alb *= mix(patchNew ? 0.9 : 0.7, 1.05, vnoise(gWorld.xz * 0.15, 0x4A12u));   // weathering in blotches (less on newer tiles)
        alb *= mix(1.0, 0.7, wet);
        shin = mix(shin, 60.0, wet); specK = mix(specK, 0.35, wet);
        reliefLightsOn();
        vec3 diff = wallLighting(p, nn, V, shin, specK, h, spec);
        reliefLightsOff();
        return alb * diff + spec;
    }

    if (surf == HF_FLAT) {
        alb = houseRoofColour(fin, col) * vary;
        vec3 T = vec3(1.0, 0.0, 0.0), B = vec3(0.0, 0.0, -1.0);
        vec2 q = vec2(gWorld.x, gWorld.z);
        int m = fin == HRM_FELT ? PBR_ROOF_GRAVEL : PBR_CONCRETE;
        if (pbrLoaded(m)) { Grain g = pbrGrain(m, q, dFdx(q), dFdy(q), T, B, n); alb *= g.tint * g.ao; nn = g.n; }
        alb *= mix(0.65, 1.1, vnoise(gWorld.xz * 0.3, 0x4A13u)) * mix(1.0, 0.65, wet);
        float fshin = mix(10.0, 80.0, wet), fspec = mix(0.03, 0.5, wet);
        if (up >= 1u || hf(seed, 0x6E20u) < 0.15) {
            // HM6d2: patched by upkeep (a cell in 2.6 m: kept now and then, tired some, run-down most): a felt roof's newer felt,
            // black and smooth, its lapped seam proud round it; a slab's bitumen paint, or a pale screed
            vec2 cell = floor(uv / 2.6);
            uint ck = hash2i(seed ^ 0x6E21u, int(cell.x), int(cell.y));
            float pp = up == 0u ? 0.06 : up == 1u ? 0.22 : 0.45;
            if (hfloat(ck) < pp) {
                vec2 sz = vec2(0.8 + 1.4 * hf(ck, 1u), 0.6 + 1.1 * hf(ck, 2u)), o = (2.6 - sz) * vec2(hf(ck, 3u), hf(ck, 4u));
                vec2 l = uv - cell * 2.6 - o;
                float aa = max(fw.x, fw.y);
                float in_ = boxPulse(l.x, 0.0, sz.x, aa) * boxPulse(l.y, 0.0, sz.y, aa);
                float seam = in_ * (1.0 - boxPulse(l.x, 0.04, sz.x - 0.04, aa) * boxPulse(l.y, 0.04, sz.y - 0.04, aa));
                bool pale = fin == HRM_SLAB && hf(ck, 5u) < 0.5;
                vec3 pc = pale ? vec3(0.36, 0.35, 0.33) * mix(0.85, 1.05, vnoise(uv * 3.0, 0x6E22u)) : vec3(0.025, 0.025, 0.027);
                alb = mix(alb, pc, in_);
                alb *= 1.0 - 0.35 * seam;
                fshin = mix(fshin, pale ? 12.0 : 45.0, in_); fspec = mix(fspec, pale ? 0.03 : 0.12, in_);
            }
        }
        if (up >= 1u) {
            // ponding where the deck sags (tired, run-down): a silt ring at its shore, dark and algae-green inside, water in rain
            float pn = vnoise(uv * 0.32 + float(seed & 255u), 0x6E23u) + 0.15 * vnoise(uv * 1.7, 0x6E24u);
            float lvl = up == 1u ? 0.74 : 0.66;
            float aa = fwidth(pn) + 1e-4;
            float pond = smoothstep(lvl - aa, lvl + aa, pn), shore = pond * (1.0 - smoothstep(lvl + 0.02, lvl + 0.05, pn));
            alb = mix(alb, alb * vec3(0.55, 0.6, 0.5), pond * 0.6);
            alb = mix(alb, vec3(0.2, 0.17, 0.13), shore * 0.7);
            fshin = mix(fshin, 120.0, pond * wet); fspec = mix(fspec, 0.7, pond * wet);
        }
        vec3 diff = wallLighting(p, nn, V, fshin, fspec, h, spec);
        return alb * diff + spec;
    }

    if (surf == HF_SOFFIT || surf == HF_FASCIA || surf == HF_TRIM || surf == HF_CEILING) {
        alb = H_TRIM[col & 7u] * (surf == HF_SOFFIT || surf == HF_CEILING ? 0.75 : 1.0);
        vec2 q = vec2(uv.x, -uv.y);
        vec3 T = abs(n.y) > 0.9 ? vec3(1.0, 0.0, 0.0) : normalize(vec3(n.z, 0.0, -n.x)), B = normalize(cross(n, T));
        if (pbrLoaded(PBR_KIT_PAINT)) { Grain g = pbrGrain(PBR_KIT_PAINT, q, dFdx(q), dFdy(q), T, B, n); alb *= mix(vec3(1.0), g.tint, 0.4); }
        // HM6d1: its paint faded and flaking by upkeep (timber under it); grimed in blotches the more
        alb = houseFade(alb, up, 1.0);
        vec3 bare;
        float flake = housePaintFlake(vec2(uv.x, uv.y), h, up, seed, alb, bare);
        alb = mix(alb, bare, flake);
        alb *= mix(0.8 - 0.1 * wear, 1.0, vnoise(gWorld.xz * 0.9 + gWorld.y, 0x4A14u));
        vec3 diff = wallLighting(p, nn, V, mix(20.0, 8.0, flake), mix(0.06, 0.03, flake), h, spec);
        return alb * diff + spec;
    }

    if (surf == HF_DOOR || surf == HF_GARAGE) {
        vec2 s = vec2(float((aux >> HOUSE_AUX_W) & 1023u), float((aux >> HOUSE_AUX_H) & 1023u)) * 0.01;
        float aa = max(fw.x, fw.y);
        alb = surf == HF_DOOR ? H_DOOR[col % 12u] : H_GARAGE[col % 12u];
        float shade = 1.0;
        uint dpat = (aux >> HOUSE_AUX_PATTERN) & 15u;
        if (surf == HF_GARAGE && dpat == 1u) return houseShop(p, n, V, uv, s, seed, col, aux, aa, h, wet);
        if (surf == HF_GARAGE && dpat >= uint(HGD_PATTERN) && dpat < uint(HGD_PATTERN + HGD_COUNT)) {   /* HM5n2b1: the user's doors */
            int gm = PBR_HOUSE_GARAGE_PANEL + int(dpat) - HGD_PATTERN;
            if (pbrLoaded(gm)) return houseGarageDoor(p, n, V, uv, uvx, uvy, s, col, gm, h, wet, aux, up, seed);
        }
        if (surf == HF_DOOR && dpat == 4u) shade = houseDoorPlanks(uv, s, aa, alb);
        else if (surf == HF_GARAGE) {
            shade = 1.0 - 0.35 * (1.0 - hStripe(uv.y / 0.53, 0.04, 1.0, aa / 0.53));   // the sections' joints
        } else {
            uint pat = (aux >> HOUSE_AUX_PATTERN) & 15u;
            // panels: four, or two over a glazed top
            vec2 c = uv / s;
            float px = abs(fract(c.x * 2.0) - 0.5), py = abs(fract(c.y * (pat == 1u ? 2.0 : 2.0)) - 0.5);
            float panel = (1.0 - smoothstep(0.32, 0.32 + aa * 2.0 / s.x, px)) * (1.0 - smoothstep(0.36, 0.36 + aa * 2.0 / s.y, py));
            shade = mix(0.82, 1.0, panel);
            if (pat == 1u && c.y > 0.62 && c.y < 0.92 && c.x > 0.2 && c.x < 0.8) {
                vec3 dg = houseHall(n, V, hash_combine(seed, 0xD0u));
                return dg;
            }
            float knob = 1.0 - smoothstep(0.025, 0.025 + aa, length(uv - vec2(s.x - 0.12, 1.0)));
            alb = mix(alb, vec3(0.5, 0.42, 0.2), knob);
        }
        if (pbrLoaded(PBR_KIT_PAINT)) {
            vec2 q = vec2(uv.x, -uv.y);
            Grain g = pbrGrain(PBR_KIT_PAINT, q, dFdx(q), dFdy(q), normalize(vec3(n.z, 0.0, -n.x)), vec3(0.0, 1.0, 0.0), n);
            alb *= mix(vec3(1.0), g.tint, 0.5);
        }
        // HM6d1: faded and flaking by upkeep, its foot kicked and grimed
        alb = houseFade(alb, up, 1.0);
        vec3 bare;
        float flake = housePaintFlake(vec2(uv.y, uv.x), uv.y, up, seed ^ 0xD00Du, alb, bare);
        alb = mix(alb, bare, flake);
        alb *= 1.0 - (0.1 + 0.2 * wear) * (1.0 - smoothstep(0.0, 0.3, uv.y));
        vec3 diff = wallLighting(p, n, V, mix(30.0, 8.0, flake), mix(0.1, 0.03, flake), h, spec);
        return alb * shade * diff + spec;
    }

    if (surf == HF_STEP) {
        alb = fin == HST_STONE ? vec3(0.40, 0.37, 0.32) : fin == HST_TILE ? vec3(0.42, 0.20, 0.12) : fin == HST_TIMBER ? vec3(0.22, 0.15, 0.10) : vec3(0.34, 0.33, 0.31);
        // tiled square to the house: the shell's uv (the row's frame, home_shell.c), not the world's axes; image right and
        // up the world directions uv.x and uv.y grow in (from their screen gradients: a mirrored row's uv.x runs back)
        vec2 q = vec2(uv.x, -uv.y);
        vec3 px = dFdx(gWorld), py = dFdy(gWorld);
        vec3 T = px * uvy.y - py * uvx.y, B = py * uvx.x - px * uvy.x;
        T = normalize(T - n * dot(T, n) + 1e-7); B = normalize(B - n * dot(B, n) + 1e-7);
        int m = fin == HST_TIMBER ? PBR_WOOD_LIGHT : fin == HST_TILE ? PBR_FLOOR_TILE : PBR_CONCRETE;
        if (pbrLoaded(m)) { Grain g = pbrGrain(m, q, dFdx(q), dFdy(q), T, B, n); alb *= g.tint * g.ao; nn = g.n; }
        alb *= mix(1.0, 0.7, wet);
        vec3 diff = wallLighting(p, nn, V, mix(10.0, 60.0, wet), mix(0.04, 0.3, wet), h, spec);
        return alb * diff + spec;
    }

    // walls, reveals, stacks, copings: the wall's finish
    vec3 T = abs(n.y) > 0.9 ? vec3(1.0, 0.0, 0.0) : normalize(vec3(n.z, 0.0, -n.x));
    vec3 B = abs(n.y) > 0.9 ? vec3(0.0, 0.0, -1.0) : vec3(0.0, 1.0, 0.0);
    vec2 q = abs(n.y) > 0.9 ? vec2(gWorld.x, gWorld.z) : vec2(uv.x, -uv.y);
    vec2 qx = dFdx(q), qy = dFdy(q);   // here, in uniform control flow, for the tiles' parallax
    vec3 wpx = dFdx(gWorld), wpy = dFdy(gWorld);   // (and HM9a3's tie holes' bowls)
    float along = dot(gWorld.xz, T.xz);
    // HM5b2d (house_surf.h HOUSE_AUX_ZONE on, near walls and reveals alone): a tiled street face's render margins; the
    // unit's lower zone (a painted plinth band, a tile dado, the rendered ground storey under charred timber) below
    // its top, a painted band's edge wandering where the render spalls; the render's spalling
    bool own = (surf == HF_WALL || surf == HF_REVEAL) && (aux & HOUSE_AUX_FAR) == 0u;
    uint spallN = own ? (aux >> HOUSE_AUX_SPALL) & 7u : 0u;
    float zy = abs(n.y) > 0.9 ? h : uv.y, zoneD = 1e3;
    if (own && fin == HW_TILE) {
        float flen = float((aux >> HOUSE_AUX_FLEN) & 127u) * 0.25;
        if (flen > 0.0 && (uv.x < 0.3 || uv.x > flen - 0.3)) { fin = HW_RENDER; col = (col >> 3) & 15u; }
    }
    uint zf = own ? (aux >> HOUSE_AUX_ZONE) & 15u : 0u;
    if (zf != 0u) {
        float top = float((aux >> HOUSE_AUX_ZTOP) & 511u) * 0.02;
        if (zf - 1u == HW_RENDER && spallN > 0u)
            top += (vnoise(vec2(along * 3.0, 0.5), 0x5A11u) - 0.5) * 0.05 * float(spallN) - 0.04 * float(spallN) * smoothstep(0.6, 0.9, vnoise(vec2(along * 0.9, 1.5), 0x5A12u));
        zoneD = top - zy;
        if (zoneD > 0.0) { fin = zf - 1u; col = (aux >> HOUSE_AUX_ZCOL) & 31u; }
    }
    alb = houseWallColour(fin, col) * vary;
    if (fin == HW_RENDER || fin == HW_SIDING) alb = houseFade(alb, up, 1.0);   // HM6d1
    // a band painted over render takes a harder paint than the wall's limewash: deeper and stronger
    if (zoneD > 0.0 && zf - 1u == HW_RENDER && prm.z == HW_RENDER) alb = max(mix(vec3(dot(alb, vec3(0.2126, 0.7152, 0.0722))), alb, 1.25), vec3(0.0)) * 0.78;
    if (surf == HF_COPING) alb = fin == HW_BRICK ? vec3(0.38, 0.36, 0.33) : alb * 1.08;
    int m = houseWallSet(fin, col);
    if (surf == HF_COPING && fin == HW_BRICK) m = PBR_CONCRETE;
    if (surf == HF_COPING && m < 0) m = PBR_CONCRETE;
    if (fin == HW_TIMBER && abs(n.y) <= 0.9) {
        // charred boards stand upright: the set's boards run along its image, so it turns a quarter
        q = vec2(-uv.y, -uv.x);
        vec3 t0 = T; T = -B; B = t0;
    }
    bool tileRelief = false;
    if (fin == HW_TILE && surf != HF_COPING) {
        tileRelief = houseTile(q, qx, qy, col & 7u, zoneD, n, T, B, V, alb, nn, specK, shin);
        m = -1;
    } else if (fin == HW_SIDING && surf != HF_COPING && !pbrLoaded(m)) {
        // boards lapped up the wall, the lower edge of each in its own shadow
        float f = fract(uv.y / 0.18);
        alb *= mix(0.62, 1.0, smoothstep(0.0, 0.12, f)) * (0.95 + 0.1 * hf(hash_combine(seed, uint(floor(uv.y / 0.18)) + 0x5D00u), 1u));
        nn = normalize(n - vec3(0.0, 1.0, 0.0) * 0.25 * (1.0 - f));
    } else if (fin == HW_CONCRETE && surf != HF_COPING) {
        // cast concrete's panels (HM5c2): a joint every 1.2 m along and 0.6 m up (on a level face, in the world's x and z)
        vec2 pq = abs(n.y) > 0.9 ? gWorld.xz : uv;
        vec2 pf = abs(n.y) > 0.9 ? vec2(fw.x) : fw;
        if ((col & (HWC_ENAMEL | HWC_BUSH)) != 0u) {
            // HM9a3: a spandrel's enamel (its gloss below) and bush-hammered concrete: their sets alone, no joints
            if ((col & HWC_BUSH) != 0u) alb *= 1.06;   // (the struck face paler: its aggregate's)
        } else if ((col & HWC_CAST) != 0u) {
            // HM9a3 (F12): fair-faced concrete cast in plywood forms 1.8 m by 0.9 m, a fine joint where two met (the grout's
            // run darkening it), each pour its own tone, six tie holes a form (3 by 2), each a plugged dimple 3 cm across
            const vec2 P = vec2(1.8, 0.9);
            vec2 cell = floor(pq / P), lp = pq - cell * P;
            float joint = min(hStripe(pq.x / P.x, 0.004, 0.996, pf.x / P.x), hStripe(pq.y / P.y, 0.008, 0.992, pf.y / P.y));
            float bleed = min(smoothstep(0.0, 0.06, min(lp.x, P.x - lp.x)), smoothstep(0.0, 0.05, min(lp.y, P.y - lp.y)));
            uint ph = hash2i(seed ^ 0xF12Cu, int(cell.x), int(cell.y));
            alb *= mix(0.55, 1.0, joint) * mix(0.9, 1.0, bleed) * mix(0.9, 1.07, hf(ph, 1u));
            vec2 hc = (floor(lp / vec2(0.6, 0.45)) + 0.5) * vec2(0.6, 0.45), dv = lp - hc;
            float r = length(dv), px = max(pf.x, pf.y);
            float fade = 1.0 - smoothstep(0.008, 0.03, px);   // (far: the dimples' average shade only)
            float hole = 1.0 - smoothstep(0.011 - px, 0.011 + px, r);
            float lip = smoothstep(0.011, 0.016, r) * (1.0 - smoothstep(0.016, 0.022, r));
            alb *= mix(1.0, 0.3, hole * fade) * mix(1.0, 0.85, lip * fade);
            if ((col & HWC_PRECAST) != 0u && abs(n.y) <= 0.9) {
                // HM10: a porch stack's (with HWC_CAST): the rain's soot run down from each deck's edge over the storey
                // under it (the triple-decker's panel 2), in streaks, heavier the less the house is kept
                float wet = up == 0u ? 0.45 : up == 1u ? 0.75 : 1.0, sy = mod(uv.y, 2.9);
                float run = smoothstep(0.35, 0.8, vnoise(vec2(pq.x * 4.0, floor(uv.y / 2.9)), 0x5C0Du)) * smoothstep(0.6, 2.6, sy);
                alb *= 1.0 - 0.35 * wet * run - 0.08 * wet;
            }
            if (fade > 0.0 && r < 0.024 && r > 1e-4 && abs(n.y) <= 0.9) {
                // the dimple's bowl: its normal leans in towards the hole, along the uv's own directions on the wall
                vec3 Tu = wpx * uvy.y - wpy * uvx.y, Tv = wpy * uvx.x - wpx * uvy.x;
                Tu = normalize(Tu - n * dot(Tu, n) + 1e-7); Tv = normalize(Tv - n * dot(Tv, n) + 1e-7);
                float s = 0.7 * fade * smoothstep(0.024, 0.012, r) * smoothstep(0.0, 0.006, r);
                nn = normalize(nn - (Tu * dv.x + Tv * dv.y) / r * s);
            }
        } else if ((col & HWC_PRECAST) != 0u) {
            // HM10: precast panels (the solid towers' and their slabs', colonial 2, triple-decker 6), 1.5 m by 1.2 m up, a dark
            // V-joint 25 mm across, its edges bevelled; each panel its own tone, and the joint over it run down its face in
            // streaks (the rain's off the joint, heavier the less the house is kept). HM10b2a: with HWC_HEX, the small ones
            // the triple-decker's designs clad their fronts in (its sheet's panels 2 and 3), 1.2 m by 0.9 m
            const vec2 P = (col & HWC_HEX) != 0u ? vec2(1.2, 0.9) : vec2(1.5, 1.2);
            vec2 cell = floor(pq / P), lp = pq - cell * P;
            float jx = min(lp.x, P.x - lp.x), jy = min(lp.y, P.y - lp.y);
            float joint = min(smoothstep(0.006, 0.0125 + pf.x, jx), smoothstep(0.006, 0.0125 + pf.y, jy));
            uint ph = hash2i(seed ^ 0x9C10u, int(cell.x), int(cell.y));
            float wet = up == 0u ? 0.35 : up == 1u ? 0.7 : 1.0;
            float streak = abs(n.y) > 0.9 ? 0.0 : (1.0 - smoothstep(0.0, mix(0.25, 0.7, hf(ph, 2u)), P.y - lp.y))
                         * smoothstep(0.35, 0.75, vnoise(vec2(pq.x * 6.0, cell.y), 0x9C11u));
            alb *= mix(0.42, 1.0, joint) * mix(0.88, 1.08, hf(ph, 1u)) * (1.0 - 0.22 * wet * streak);
            float fade = 1.0 - smoothstep(0.006, 0.02, max(pf.x, pf.y));
            const float bw = 0.03;
            if (fade > 0.0 && abs(n.y) <= 0.9 && (jx < bw || jy < bw)) {
                // the bevels: the face leans into the joint along the uv's own directions on the wall
                vec3 Tu = wpx * uvy.y - wpy * uvx.y, Tv = wpy * uvx.x - wpx * uvy.x;
                Tu = normalize(Tu - n * dot(Tu, n) + 1e-7); Tv = normalize(Tv - n * dot(Tv, n) + 1e-7);
                vec2 tl = vec2(jx < bw ? (lp.x < 0.5 * P.x ? -1.0 : 1.0) * (1.0 - jx / bw) : 0.0,
                               jy < bw ? (lp.y < 0.5 * P.y ? -1.0 : 1.0) * (1.0 - jy / bw) : 0.0);
                nn = normalize(nn + (Tu * tl.x + Tv * tl.y) * 0.6 * fade);
            }
        } else if ((col & HWC_HEX) != 0u) {
            // HM5c2b: Japan's box clad in hexagonal panels (its sheet's panel 4), 0.55 m across their flats
            const float S = 0.55;
            vec2 hp = pq / S, R = vec2(1.0, 1.7320508), Hh = 0.5 * R;
            vec2 a = mod(hp, R) - Hh, b = mod(hp - Hh, R) - Hh;
            vec2 gv = dot(a, a) < dot(b, b) ? a : b;
            vec2 q = abs(gv);
            float e = 0.5 - max(dot(q, vec2(0.5, 0.8660254)), q.x);
            float joint = smoothstep(0.012, 0.03 + max(pf.x, pf.y) / S, e);
            vec2 id = floor((hp - gv) * 2.0 + 0.5);
            alb *= mix(0.62, 1.0, joint) * mix(0.86, 1.08, hf(hash2i(seed ^ 0xC0C1u, int(id.x), int(id.y)), 1u));
        } else {
            float joint = min(hStripe(pq.x / 1.2, 0.012, 0.988, pf.x / 1.2), hStripe(pq.y / 0.6, 0.02, 0.98, pf.y / 0.6));
            alb *= mix(0.72, 1.0, joint) * mix(0.9, 1.06, hf(hash2i(seed ^ 0xC0C0u, int(floor(pq.x / 1.2)), int(floor(pq.y / 0.6))), 1u));
        }
    } else if (fin == HW_BLOCK) {
        float bx = (uv.x + 0.2 * mod(floor(uv.y / 0.2), 2.0)) / 0.4, by = uv.y / 0.2;
        float joint = min(hStripe(bx, 0.03, 0.97, fw.x / 0.4), hStripe(by, 0.06, 0.94, fw.y / 0.2));
        alb *= mix(0.7, 1.0, joint);
    }
    if (m >= 0 && pbrLoaded(m)) {
        Grain g = pbrGrain(m, q, dFdx(q), dFdy(q), T, B, nn);
        alb *= g.tint * g.ao;
        nn = g.n;
        specK = (fin == HW_TIMBER ? 0.03 : 0.04) * grainSpec(g);
    }
    if (fin == HW_CONCRETE && (col & HWC_ENAMEL) != 0u && surf != HF_COPING) { shin = 70.0; specK = 0.2; }   // HM9a3: F1's enamel
    if (zoneD > 0.0 && zoneD < 0.012 && zf - 1u != HW_TILE) alb *= 0.72;   // a painted band's edge, the flashing over a storey
    if (fin == HW_RENDER && spallN > 0u && surf != HF_COPING) {
        // spalled render (HM5b2d, by upkeep): the paint flaked to the pale lime coat, deeper to the masonry under it (old
        // brick, or the self-built's clay), most in the splash zone; a shadowed lip where the coat breaks
        float amt = float(spallN) / 7.0, low = 1.0 - smoothstep(0.0, 2.5, zy);
        vec2 sp = vec2(along, zy);
        float nz = vnoise(sp * 1.1, 0x5A21u) * 0.52 + vnoise(sp * 3.7, 0x5A22u) * 0.28 + vnoise(sp * 12.0, 0x5A23u) * 0.13 +
                   vnoise(sp * 31.0, 0x5A25u) * 0.07;   // the last octave frays the break's edge
        float t = nz - (0.80 - 0.30 * amt - 0.10 * low * amt);
        float aa = fwidth(t) + 1e-4;
        float flake = smoothstep(-aa, aa, t), deep = smoothstep(0.075 - aa, 0.075 + aa, t);
        if (flake > 0.0) {
            bool clay = ((aux >> HOUSE_AUX_UNDER) & 1u) != 0u;
            vec3 lime = vec3(0.56, 0.53, 0.47) * mix(0.85, 1.05, vnoise(sp * 6.0, 0x5A24u));
            int um = clay ? PBR_HOUSE_CLAY_BLOCK : PBR_HOUSE_BRICK;
            vec3 mas = clay ? H_CLAYB[0] : H_BRICK[0] * 0.8;   // the brick long under render: dirtier than a fair face
            vec3 mn = nn;
            if (deep > 0.0 && pbrLoaded(um)) {
                Grain g = pbrGrain(um, vec2(uv.x, -uv.y), dFdx(vec2(uv.x, -uv.y)), dFdy(vec2(uv.x, -uv.y)), T, B, n);
                mas *= g.tint * g.ao; mn = g.n;
            }
            float lip = 1.0 - 0.45 * (1.0 - smoothstep(0.0, 0.025, t)) * flake;   // the paint's edge shades the coat
            alb = mix(alb, lime * lip, flake);
            alb = mix(alb, mas * mix(0.7, 1.0, smoothstep(0.075, 0.11, t)), deep);
            nn = normalize(mix(nn, mn, deep));
        }
    }
    if (surf == HF_REVEAL) alb *= 0.85;
    // grime by the unit's upkeep (HM6d1): splashback at the foot (higher and darker the less kept, green-black where it
    // stays wet), blotches, and the rain's runs down the wall from what is over it
    float grime = (up == 0u ? mix(0.45, 0.7, hf(seed, 0x4A16u)) : up == 1u ? mix(0.75, 1.0, hf(seed, 0x4A16u)) : mix(1.05, 1.3, hf(seed, 0x4A16u)));
    float runs = smoothstep(0.55, 0.85, vnoise(vec2(along * 3.1, gWorld.y * 0.22), 0x4A17u)) * smoothstep(0.3, 0.7, vnoise(vec2(along * 0.7, gWorld.y * 0.05), 0x4A18u));
    float splashH = (up == 0u ? 0.35 : up == 1u ? 0.6 : 0.9) * (0.85 + 0.3 * vnoise(vec2(along * 1.7, 0.3), 0x4A19u));
    float splash = (1.0 - smoothstep(splashH * 0.3, splashH, h)) * mix(0.7, 1.0, vnoise(vec2(along * 7.0, h * 5.0), 0x4A1Au));
    if (abs(n.y) > 0.9) splash = 0.0;
    alb *= 1.0 - (0.18 + 0.22 * wear) * splash;
    alb = mix(alb, alb * vec3(0.82, 0.92, 0.76), splash * wear * 0.6);
    alb *= mix(0.85 - 0.12 * wear, 1.05, vnoise(vec2(along * 0.8, gWorld.y * 0.15), 0x4A15u));
    alb *= 1.0 - (0.3 + 0.2 * wear) * grime * runs * (abs(n.y) > 0.9 ? 0.0 : 1.0);
    // a sill's streaks (HM6d1: its stain face, the wall's own shading 8 mm proud)
    if (stain && !street && gHouseStain >= 0.0) {
        float st = houseSillStreak(clamp(gHouseStain, 0.0, 1.0), along, gWorld.y, up);
        alb = mix(alb, alb * vec3(0.30, 0.28, 0.25), st);
    }
    // HM6d2: a condenser's drip (its stain face's weight negative: src/gen/home_shell.c sill_stains): a narrow run that never
    // dries, dark and green, rust from the brackets at its head; damp, so a little glossy
    if (stain && !street && gHouseStain < 0.0) {
        float wgt = clamp(-gHouseStain, 0.0, 1.0);
        float st = houseDrip(wgt, along, gWorld.y, up);
        alb = mix(alb, alb * vec3(0.12, 0.16, 0.11), st);
        alb = mix(alb, vec3(0.17, 0.08, 0.035), st * smoothstep(0.75, 1.0, wgt) * 0.4);
        shin = mix(shin, 40.0, st * 0.5); specK = mix(specK, 0.12, st * 0.5);
    }
    // a tag (HM6d1): a face of its own over a street wall, a square placed whole on the wall (src/gen/home_shell.c wall_tags);
    // painted by the district's level (the city's rule) and the upkeep, never on a kept house in the richer districts (the
    // same draw the placement kept it by). The piece is turned a little and sized to stay inside its square.
    // HM9a3 (G3): a slogan's tag face (src/gen/home_shell.c slogan_face): its letters over the concrete
    if (stain && street && (gHouseTag & HOUSE_SLOGAN_TAG) != 0u) {
        uint code = uint(round(gHouseStain * 127.0));
        vec2 q2 = uv - vec2(float(gHouseTag & 4095u), float((gHouseTag >> 12) & 511u)) * 0.01;
        vec3 px = dFdx(gWorld), py = dFdy(gWorld);
        // (the way u runs over the wall in the world, the uv Jacobian's sign in: a mirrored row's runs right to left as seen)
        vec3 Tu = (px * uvy.y - py * uvx.y) * sign(uvx.x * uvy.y - uvy.x * uvx.y);
        if (dot(Tu, cross(-n, vec3(0.0, 1.0, 0.0))) < 0.0) q2.x = float(code & 31u) * 0.25 - q2.x;
        vec4 sl = houseSlogan(q2, code, hash_combine(seed, gHouseTag));
        alb = mix(alb, sl.rgb, sl.a);
        specK *= 1.0 - 0.6 * sl.a;
    }
    if (stain && street && (gHouseTag & HOUSE_SLOGAN_TAG) == 0u && pbrLoaded(PBR_GRAFFITI)) {
        float lvl = graffitiLevel();
        float k = up == 0u ? (lvl < 0.35 ? 0.0 : 0.2) : up == 1u ? 0.6 : 1.0;
        uint tk = hash_combine(hash_combine(seed, 0x7A61u), gHouseTag);
        float E = round(gHouseStain * 127.0) * 0.02;
        if (hfloat(tk) < pbrParams(PBR_GRAFFITI).z * lvl * k && E > 0.0) {
            vec2 q2 = uv - vec2(float(gHouseTag & 4095u), float(gHouseTag >> 12)) * 0.01;
            // a mirrored row's uv runs right to left as seen from the street: the piece reads the right way round
            vec3 px = dFdx(gWorld), py = dFdy(gWorld);
            vec3 Tu = px * uvy.y - py * uvx.y;
            if (dot(Tu, cross(-n, vec3(0.0, 1.0, 0.0))) < 0.0) q2.x = E - q2.x;
            float a = (hf(tk, 1u) * 2.0 - 1.0) * radians(pbrParams(PBR_GRAFFITI).w);
            float side = E / (cos(a) + sin(abs(a))) * 0.96;
            uint piece = uint(hf(tk, 2u) * float(GRAFFITI_COLS * GRAFFITI_ROWS)) % uint(GRAFFITI_COLS * GRAFFITI_ROWS);
            vec4 pc = graffitiPiece(q2, dFdx(q2), dFdy(q2), vec2(0.5 * E), side, a, piece);
            pc.a *= mix(0.7, 0.95, hf(tk, 3u));   // the older faded by the weather
            vec4 gp = graffitiPaint(vec4(pc.rgb * pc.a, pc.a));
            alb = mix(alb, gp.rgb, gp.a);
            specK *= 1.0 - 0.5 * gp.a;
        }
    }
    alb *= mix(1.0, 0.8, wet);
    if (tileRelief) reliefLightsOn();
    vec3 diff = wallLighting(p, nn, V, shin, specK, h, spec);
    reliefLightsOff();
    vec3 c = alb * diff + spec;

    if ((aux & HOUSE_AUX_WINDOWS) != 0u && surf == HF_WALL) c = houseFarWindows(c, n, V, uv, fw, seed, aux);
    return c;
}

/* ======================================================================
 * The character kit (residential roadmap HM4: src/gen/pmodel_house.c, its materials PMAT_HTRIM on in
 * src/gen/pmodel.h), drawn instanced as MAT_KIT but shaded here, with the shells' own palettes and sets, so a
 * sill, a soldier course or a dormer's cheek matches the walls and roof it stands on. Its colours come from the
 * instance (house_surf.h HOUSE_KIT_*: the unit's trim, door, brick, stone, rainwater goods; the roof in its part
 * byte). Runs of stone, brick and cement are stretched along their length by their instances, so their grain is
 * mapped in the world, not along the module's own metres. occ: the module's baked occlusion; aux: its piece.
 * ==================================================================== */
const uint PMAT_HTRIM = 49u, PMAT_HDOOR = 50u, PMAT_HSTONE = 51u, PMAT_HBRICK = 52u, PMAT_HCLAY = 53u, PMAT_HTILE = 54u,
           PMAT_HRAIN = 55u, PMAT_HLEAD = 56u, PMAT_HIRON = 57u, PMAT_HPLANT = 58u, PMAT_HGLASS = 59u, PMAT_HTIMBER = 60u,
           PMAT_HUPVC = 61u, PMAT_HROOF = 62u, PMAT_HCEMENT = 63u,   // src/gen/pmodel.h
           // HM5c1: the shared retrofit kit (src/gen/pmodel_retrofit.c)
           PMAT_HGALV = 64u, PMAT_HCOPPER = 65u, PMAT_HPOLY = 66u, PMAT_HSOLAR = 67u, PMAT_HBREEZE = 68u, PMAT_HBLOOM = 69u,
           PMAT_HLED = 70u, PMAT_HLAMP = 71u,
           PMAT_HVINE = 72u,   // HMv: the vines' cards (shadeVine)
           // HM5b1a: the other regions' kit (src/gen/pmodel_region.c)
           PMAT_HALU = 73u, PMAT_HPAPER = 74u, PMAT_HLANTERN = 75u, PMAT_HHAZARD = 76u, PMAT_HCANVAS = 77u, PMAT_HFROST = 78u,
           PMAT_HTIN = 79u,   // HM5b1b: corrugated tin
           PMAT_HSOIL = 80u,  // HM5n3a: a raised bed's soil
           PMAT_HNUMBER = 81u,   // HM6c1: a house number's plate (houseNumber)
           PMAT_HBIN = 82u, PMAT_HUTIL = 83u,   // HM6c2: bins and sacks; the poles' timber, porcelain and paint
           PMAT_HTARP = 84u,   // HM6d2: a roof's tarp, tyres, sandbags
           PMAT_HFENCE = 85u, PMAT_HSPIKE = 86u, PMAT_HCHAIN = 87u;   // HM7b1b: fence timber, wall-top spikes, chain-link
const uint PMAT_HYARD = 88u;   // HM7b2: the yards' things
const uint PMAT_HOWN = 89u;    // HM8b2: the blocks' owners' things
const uint PMAT_HAIRCON = 90u; // (snag 2026-12-15) the street's aircon.glb as kit: shaded as the street's props
bool kitIsHouse(uint m) { return m >= PMAT_HTRIM && m <= PMAT_HAIRCON; }
// the urban pod (src/gen/pmodel.h PMAT_POD*): its body and doors by their baked maps, its glass painted (shadeCar)
const uint PMAT_POD = 91u, PMAT_POD_DOOR = 92u, PMAT_POD_GLASS = 93u;
bool kitIsCar(uint m) { return m >= PMAT_POD && m <= PMAT_POD_GLASS; }

/* HM5b1a: a character brushed on a couplet (c in 0..1 over its cell): four strokes, each across or down a span of the
 * character's box, from its own hash; blocky at a street's distance, which is all a couplet is seen from. */
float paperGlyph(vec2 c, uint h) {
    vec2 a = (c - 0.15) / 0.7;
    if (a.x < 0.0 || a.y < 0.0 || a.x > 1.0 || a.y > 1.0) return 0.0;
    float ink = 0.0;
    for (int k = 0; k < 4; ++k) {
        uint s = hash_combine(h, uint(k) * 0x9E37u + 1u);
        bool across = (s & 1u) != 0u;
        float pos = 0.1 + 0.8 * hfloat(hash_combine(s, 2u));
        float a0 = 0.05 + 0.4 * hfloat(hash_combine(s, 3u)), a1 = min(a0 + 0.3 + 0.5 * hfloat(hash_combine(s, 4u)), 0.95);
        vec2 q = across ? a : a.yx;
        ink = max(ink, (1.0 - smoothstep(0.05, 0.075, abs(q.y - pos))) * step(a0, q.x) * step(q.x, a1));
    }
    return ink;
}

/* ======================================================================
 * HM6c1: a house's number on its plate (src/gen/pmodel_retrofit.c m_r_number; house_surf.h HN_*). The instance's seed
 * holds the number (its low HOUSE_NUM_BITS: src/gen/home_shell.c home_unit_number, along the street, odd one side) and
 * the plate's kind; its face (piece 1) has uv the plate's unit square. The numerals are strokes (a distance to the
 * nearest of a few lines and arcs a digit, no font), in a box 0..0.6 wide and 0..1 high.
 * ==================================================================== */
float hnSeg(vec2 p, vec2 a, vec2 b) {
    vec2 pa = p - a, ba = b - a;
    return length(pa - ba * clamp(dot(pa, ba) / dot(ba, ba), 0.0, 1.0));
}
// an arc of radius r round c (x scaled by sx: an ellipse's, near enough) from angle a0 anticlockwise to a1 (radians)
float hnArc(vec2 p, vec2 c, float r, float a0, float a1) {
    vec2 d = p - c;
    float a = atan(d.y, d.x), span = a1 - a0;
    float t = mod(a - a0, 6.2831853);
    if (t <= span) return abs(length(d) - r);
    vec2 e0 = c + r * vec2(cos(a0), sin(a0)), e1 = c + r * vec2(cos(a1), sin(a1));
    return min(length(p - e0), length(p - e1));
}
float hnDigit(int k, vec2 p) {
    // p in the digit's box (x 0..0.6, y 0..1)
    const float PI = 3.14159265;
    float d = 1e3;
    if (k == 0) d = abs(length((p - vec2(0.3, 0.5)) / vec2(0.27, 0.47)) - 1.0) * 0.3;
    else if (k == 1) { d = min(hnSeg(p, vec2(0.34, 0.0), vec2(0.34, 1.0)), hnSeg(p, vec2(0.34, 1.0), vec2(0.12, 0.8))); }
    else if (k == 2) { d = min(min(hnArc(p, vec2(0.3, 0.72), 0.25, -0.6, PI), hnSeg(p, vec2(0.5, 0.58), vec2(0.04, 0.02))), hnSeg(p, vec2(0.04, 0.02), vec2(0.58, 0.02))); }
    else if (k == 3) { d = min(hnArc(p, vec2(0.29, 0.74), 0.23, -PI * 0.5, PI * 0.85), hnArc(p, vec2(0.29, 0.27), 0.26, -PI * 0.85, PI * 0.5)); }
    else if (k == 4) { d = min(min(hnSeg(p, vec2(0.44, 0.0), vec2(0.44, 1.0)), hnSeg(p, vec2(0.44, 1.0), vec2(0.02, 0.3))), hnSeg(p, vec2(0.02, 0.3), vec2(0.6, 0.3))); }
    else if (k == 5) { d = min(min(hnSeg(p, vec2(0.55, 0.98), vec2(0.1, 0.98)), hnSeg(p, vec2(0.1, 0.98), vec2(0.07, 0.56))), hnArc(p, vec2(0.29, 0.31), 0.29, -PI * 0.8, PI * 0.72)); }
    else if (k == 6) { d = min(abs(length(p - vec2(0.3, 0.3)) - 0.28), hnSeg(p, vec2(0.5, 0.98), vec2(0.06, 0.36))); }
    else if (k == 7) { d = min(hnSeg(p, vec2(0.02, 0.98), vec2(0.58, 0.98)), hnSeg(p, vec2(0.58, 0.98), vec2(0.18, 0.0))); }
    else if (k == 8) { d = min(abs(length(p - vec2(0.3, 0.76)) - 0.21), abs(length(p - vec2(0.3, 0.28)) - 0.27)); }
    else             { d = min(abs(length(p - vec2(0.3, 0.7)) - 0.28), hnSeg(p, vec2(0.54, 0.62), vec2(0.1, 0.0))); }
    return d;
}
// The ink of number `num` on a plate W x H metres at point P (metres from its lower left): numerals dh high, centred.
float hnInk(int num, vec2 P, float W, float H, float dh, float stroke, float px) {
    int n = num >= 100 ? 3 : num >= 10 ? 2 : 1;
    float cw = 0.6 * dh, gap = 0.16 * dh, tw = float(n) * cw + float(n - 1) * gap;
    vec2 o = vec2(0.5 * (W - tw), 0.5 * (H - dh));
    vec2 q = (P - o) / dh;                     // in digit heights
    float slot = (cw + gap) / dh;
    int i = int(floor(q.x / slot));
    if (i < 0 || i >= n || q.y < -0.2 || q.y > 1.2) return 0.0;
    int div = i == n - 1 ? 1 : i == n - 2 ? 10 : 100;
    int dig = (num / div) % 10;
    float d = hnDigit(dig, vec2(q.x - float(i) * slot, q.y)) * dh;   // metres
    return 1.0 - smoothstep(stroke * 0.5 - px, stroke * 0.5 + px, d);
}
// A border line inset `in` from the plate's edge, `t` thick (metres), its corners rounded by r.
float hnBorder(vec2 P, float W, float H, float in_, float t, float r, float px) {
    vec2 c = vec2(W, H) * 0.5, hs = c - vec2(in_ + r);
    vec2 q = abs(P - c) - hs;
    float d = length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - r;
    return 1.0 - smoothstep(0.5 * t - px, 0.5 * t + px, abs(d));
}
// The plate's albedo, shininess and specular at uv (its face; edge: one of its sides).
vec3 houseNumber(vec2 uv, uint seed, bool face, out float shin, out float specK) {
    int num = int(seed & ((1u << HOUSE_NUM_BITS) - 1u));
    uint kind = (seed >> HOUSE_NUM_KIND) & 7u;
    int n = num >= 100 ? 3 : num >= 10 ? 2 : 1;
    // the plate's size (home_number_plate's)
    float W = 0.1 + 0.045 * float(n), H = 0.12;
    if (kind == HN_CERAMIC) { W = 0.10 + 0.05 * float(n); H = 0.11; }
    else if (kind == HN_PLAQUE) { W = 0.12 + 0.07 * float(n); H = 0.13; }
    else if (kind == HN_ENAMEL) { W = 0.11 + 0.04 * float(n); H = 0.12; }
    else if (kind == HN_TILE) { W = 0.15; H = 0.15; }
    else if (kind == HN_JAPAN) { W = 0.09; H = 0.26; }
    vec2 P = uv * vec2(W, H);
    float px = max(fwidth(P.x), fwidth(P.y)) * 0.75 + 1e-4;
    float pick = hfloat(hash_combine(seed >> 13, 0x4E01u));
    vec3 bg, ink;
    float a = 0.0;
    shin = 60.0; specK = 0.12;
    if (kind == HN_CERAMIC) {
        bool black = pick < 0.3;
        bg = black ? vec3(0.02, 0.02, 0.022) : vec3(0.74, 0.73, 0.69);
        ink = black ? vec3(0.70, 0.69, 0.64) : vec3(0.015);
        if (face) a = max(hnInk(num, P, W, H, 0.07, 0.011, px), hnBorder(P, W, H, 0.008, 0.003, 0.006, px));
        shin = 180.0; specK = 0.35;
    } else if (kind == HN_PLAQUE) {
        bool wood = pick < 0.5;
        bg = wood ? vec3(0.09, 0.05, 0.025) * mix(0.8, 1.15, vnoise(vec2(P.x * 6.0, P.y * 90.0), 0x4E02u)) : vec3(0.018, 0.018, 0.02);
        ink = vec3(0.50, 0.36, 0.13);
        if (face) a = hnInk(num, P, W, H, 0.085, 0.012, px);
        shin = mix(30.0, 120.0, a); specK = mix(0.05, 0.5, a);
    } else if (kind == HN_ENAMEL) {
        bg = vec3(0.015, 0.06, 0.24);
        ink = vec3(0.72, 0.72, 0.70);
        if (face) a = max(hnInk(num, P, W, H, 0.07, 0.011, px), hnBorder(P, W, H, 0.007, 0.004, 0.012, px));
        shin = 150.0; specK = 0.3;
        // chipped enamel showing black iron at the edges
        float chip = smoothstep(0.78, 0.86, vnoise(P * 70.0, 0x4E03u)) * (1.0 - smoothstep(0.0, 0.012, min(min(P.x, W - P.x), min(P.y, H - P.y))) * 0.6);
        bg = mix(bg, vec3(0.03, 0.025, 0.02), chip); ink = mix(ink, vec3(0.03, 0.025, 0.02), chip);
    } else if (kind == HN_TILE) {
        bg = vec3(0.70, 0.68, 0.60);
        ink = vec3(0.03, 0.08, 0.32);
        if (face) a = max(max(hnInk(num, P, W, H, 0.075, 0.012, px), hnBorder(P, W, H, 0.012, 0.006, 0.004, px)),
                          hnBorder(P, W, H, 0.02, 0.002, 0.004, px));
        shin = 200.0; specK = 0.4;
    } else if (kind == HN_JAPAN) {
        bg = vec3(0.46, 0.36, 0.23) * mix(0.85, 1.1, vnoise(vec2(P.x * 120.0, P.y * 8.0), 0x4E04u));
        ink = vec3(0.02, 0.018, 0.015);
        if (face) {   // the family's name brushed down it: two or three characters
            int nc = pick < 0.6 ? 2 : 3;
            float ch = (H - 0.04) / float(nc), cy = (P.y - 0.02) / ch;
            int ci = int(floor(cy));
            if (ci >= 0 && ci < nc) a = paperGlyph(vec2(P.x / W, fract(cy)), hash_combine(seed >> 13, uint(ci) * 0x2F1u + 0x4E05u));
        }
        shin = 20.0; specK = 0.04;
    } else {
        uint c = uint(pick * 3.0);
        bg = c == 0u ? vec3(0.03, 0.12, 0.06) : c == 1u ? vec3(0.22, 0.03, 0.02) : vec3(0.025, 0.025, 0.028);
        ink = vec3(0.62, 0.58, 0.46);
        if (face) a = max(hnInk(num, P, W, H, 0.07, 0.012, px), hnBorder(P, W, H, 0.008, 0.003, 0.004, px));
        float chip = smoothstep(0.7, 0.8, vnoise(P * 40.0, 0x4E06u));
        bg = mix(bg, vec3(0.20, 0.13, 0.08), chip); ink = mix(ink, vec3(0.20, 0.13, 0.08), chip);   // rust where it has flaked
        shin = 25.0; specK = 0.06;
    }
    if (!face) return bg * 0.8;
    return mix(bg, ink, a);
}

/* ======================================================================
 * HMv: the vines. A climbing plant is one card (src/gen/pmodel_retrofit.c m_r_vine) standing the leaves' depth
 * (vine.json params x: pmodel_retrofit.h HR_VINE_DEPTH) off its wall, W x H metres (kit.vert hands them over from
 * the instance), its uv the card's unit square. Over it the plant grows as columns of its atlas cell (vine.json:
 * the instance's part the plant, HR_VINE_*), each params z metres across and repeating every params y of its
 * widths up the wall, overlapping where the card is wider than one: each its own way round, from its own height in
 * the tile, the outer ones stopping short of the top, every top thinning to its highest leaves. The leaves are a
 * height field from the card (1) down to the wall (0): the eye's ray steps down through it (steep parallax, the
 * highest column's height at each step) and where it reaches the wall with nothing met, the wall shows: the pixel
 * is cut, and its coverage of a pixel's samples follows the atlas's alpha (so far off, where the mips have blurred
 * the leaves, they thin by their coverage). What the ray met shadows itself from each light (pbr.glsl
 * reliefShadow). The cards are drawn after the rest of the kit (pm_module_cut) and kept out of the depth prepass
 * (prepass.frag): the wall's shadows are theirs.
 * ==================================================================== */
const float VINE_CELLS = 6.0;   // plants in the atlas
struct VineCard { float W, H, cw, tileH, x0, pitch, species; int n; uint seed; };

// Column i of a card: its left edge (card metres), mirrored or not, where in its tile it starts, how high it climbs.
void vineColumn(VineCard c, int i, out float left, out bool mir, out float voff, out float top) {
    uint h = hash_combine(c.seed, uint(i) * 0x9E37u + 0x5100u);
    left = c.x0 + c.pitch * float(i);
    mir = (h & 1u) != 0u;
    voff = hfloat(hash_combine(h, 1u));
    float r = hfloat(hash_combine(h, 2u));
    top = c.H - (c.n > 1 && (i == 0 || i == c.n - 1) ? 0.3 + 1.3 * r : 0.35 * r);
}
// The leaves' height at card point xy (0 where nothing grows): the highest of the columns over it; the atlas point
// it came from, and whether its column is mirrored.
float vineHeight(VineCard c, vec2 xy, vec2 gx, vec2 gy, out vec2 st, out bool mirOut) {
    int oi = PBR_VINE * PBR_MAPS_PER_MATERIAL + PBR_ORM;
    float best = 0.0;
    st = vec2(0.0);
    mirOut = false;
    int i0 = 0, i1 = 0;
    if (c.n > 1) {
        i0 = max(0, int(ceil((xy.x - c.cw - c.x0) / c.pitch)));
        i1 = min(min(c.n - 1, int(floor((xy.x - c.x0) / c.pitch))), i0 + 3);   // at most four over a point
    }
    for (int i = i0; i <= i1; ++i) {
        float left, voff, top;
        bool mir;
        vineColumn(c, i, left, mir, voff, top);
        float u = (xy.x - left) / c.cw;
        if (u <= 0.0 || u >= 1.0 || xy.y < 0.0 || xy.y > top + 0.05) continue;
        vec2 s = vec2((c.species + (mir ? 1.0 - u : u)) / VINE_CELLS, voff - xy.y / c.tileH);
        float h = textureGrad(pbrMaps[oi], s, gx, gy).b;
        // the top: only its highest leaves (over 0.7 m, or the top third of a short card: a trailing plant's, hr_trail,
        // where 0.7 m would leave only its flowers' petals)
        if (h <= smoothstep(top - min(0.7, 0.35 * c.H), top + 0.05, xy.y)) continue;
        if (h > best) { best = h; st = s; mirOut = mir; }
    }
    return best;
}

vec3 shadeVine(vec3 p, vec3 rel, vec3 n, vec2 uv, uint seed, uvec4 prm, vec3 lit) {
    if (!pbrLoaded(PBR_VINE)) discard;
    vec4 k = pbrParams(PBR_VINE);
    VineCard c;
    c.W = max(lit.y, 0.05); c.H = max(lit.z, 0.05);
    c.seed = seed;
    c.species = float(min(prm.z & 255u, 5u));
    c.tileH = k.z * k.y;
    if (c.W < 1.3 * k.z) { c.n = 1; c.cw = c.W; c.x0 = 0.0; c.pitch = 1.0; }   // one column, stretched to the card
    else {
        c.cw = k.z;
        c.n = int(ceil((c.W - c.cw) / (0.5 * c.cw))) + 1;   // close enough that the columns read as one plant, not stripes
        c.x0 = 0.0;
        c.pitch = (c.W - c.cw) / float(c.n - 1);
    }
    // the card's frame: the way uv.y runs (up the wall, or down it for a trailing plant's card hung upside down:
    // hr_trail), across it the way uv.x runs (mirrored rows or not)
    vec3 dp1 = dFdx(rel), dp2 = dFdy(rel);
    vec2 du1 = dFdx(uv), du2 = dFdy(uv);
    float det = du1.x * du2.y - du1.y * du2.x;
    float idet = 1.0 / (abs(det) > 1e-14 ? det : 1e-14);
    vec3 dpdu = (dp1 * du2.y - dp2 * du1.y) * idet, dpdv = (dp2 * du1.x - dp1 * du2.x) * idet;
    vec3 Bn = dot(dpdv, vec3(0.0, 1.0, 0.0)) < 0.0 ? vec3(0.0, -1.0, 0.0) : vec3(0.0, 1.0, 0.0);
    vec3 Tn = normalize(cross(Bn, n) + vec3(1e-6, 0.0, 0.0));
    if (dot(dpdu, Tn) < 0.0) Tn = -Tn;
    vec2 xy = uv * vec2(c.W, c.H);
    vec2 xyx = dFdx(xy), xyy = dFdy(xy);
    vec2 g = vec2(1.0 / (c.cw * VINE_CELLS), -1.0 / c.tileH);
    vec2 gx = xyx * g, gy = xyy * g;
    float px = max(min(length(xyx), length(xyy)), 1e-5);   // metres a pixel spans, the finer way

    // the eye's ray down through the leaves to the wall
    vec3 V = -normalize(rel);
    float vn = max(dot(V, n), 0.0);
    vec2 dir = -vec2(dot(V, Tn), dot(V, Bn)) / max(vn, 0.17) * k.x;   // card metres per unit of depth
    float shiftPx = length(dir) / px;
    vec2 st;
    bool mir;
    float h = vineHeight(c, xy, gx, gy, st, mir);
    if (shiftPx > 1.0) {
        int layers = int(clamp(shiftPx * 0.5, 4.0, 16.0));
        float inc = 1.0 / float(layers), d = 0.0, gap = h - 1.0, prev = gap;
        vec2 q = xy;
        bool hit = gap >= 0.0;
        for (int s = 0; s < 16 && !hit && s < layers; ++s) {
            prev = gap;
            q += dir * inc; d += inc;
            h = vineHeight(c, q, gx, gy, st, mir);
            gap = h - (1.0 - d);
            hit = gap >= 0.0 && h > 0.02;
        }
        if (!hit) discard;   // down to the wall, nothing met
        if (d > 0.0) {       // back to where it crossed, if the leaves are there too
            vec2 st2;
            bool mir2;
            vec2 q2 = q - dir * inc * clamp(gap / max(gap - prev, 1e-5), 0.0, 1.0);
            float h2 = vineHeight(c, q2, gx, gy, st2, mir2);
            if (h2 > 0.02) { h = h2; st = st2; mir = mir2; }
        }
    } else if (h <= 0.02) discard;

    int base = PBR_VINE * PBR_MAPS_PER_MATERIAL;
    vec4 alb4 = textureGrad(pbrMaps[base + PBR_ALBEDO], st, gx, gy);
    // its share of the pixel's samples, dithered (as a plant's fence: industry.glsl shadeFence)
    const float BAYER[4] = float[4](0.0, 2.0, 3.0, 1.0);
    ivec2 f = ivec2(gl_FragCoord.xy) & 1;
    int kc = min(int(alb4.a * 4.0 + (BAYER[f.y * 2 + f.x] + 0.5) * 0.25), 4);
    if (kc == 0) discard;
    gl_SampleMask[0] = (1 << kc) - 1;

    vec3 T = mir ? -Tn : Tn;   // the column's image right
    vec3 tn = textureGrad(pbrMaps[base + PBR_NORMAL], st, gx, gy).xyz * 2.0 - 1.0;
    vec3 nn = normalize(n + (T * tn.x + Bn * tn.y) / max(tn.z, 0.2));
    vec3 orm = textureGrad(pbrMaps[base + PBR_ORM], st, gx, gy).rgb;
    // its own shadows: from where the ray met the leaves towards each light
    gRelFade = 1.0 - smoothstep(k.x, 2.0 * k.x, px);
    gReliefReady = gRelFade > 0.0 && h < 0.98;
    gRelM = PBR_VINE; gRelSt = st; gRelSx = gx; gRelSy = gy;
    gRelScale = k.x * vec2(1.0 / (c.cw * VINE_CELLS), 1.0 / c.tileH);
    gRelT = T; gRelB = Bn; gRelN = n; gRelH = h;

    // the photograph's colours under the city's soot, grimier near the ground; darker and glossier wet
    float y = p.y - gBase;
    vec3 alb = alb4.rgb * k.w;
    alb = mix(vec3(dot(alb, vec3(0.2126, 0.7152, 0.0722))), alb, 0.85) * mix(0.75, 1.0, smoothstep(0.0, 1.5, y));
    float wet = WETNESS > 0.0 ? WETNESS * (1.0 - shelterAt(rel)) : 0.0;
    alb *= mix(1.0, 0.8, wet);
    float shin = mix(mix(24.0, 8.0, orm.g), 60.0, wet), specK = mix(mix(0.07, 0.02, orm.g), 0.25, wet);
    vec3 spec;
    reliefLightsOn();
    vec3 diff = wallLighting(p, nn, V, shin, specK, y, spec);
    reliefLightsOff();
    float ao = orm.r * mix(0.4, 1.0, lit.x);
    return alb * diff * ao + spec * ao;
}

/* HM5c1: whether a house's outside lights are on (its LEDs, downlights, lantern: one seed a unit, src/city/homes.c).
 * By the lamps' photocells (DN7: on under the cities' deck all day, out in daylight past its edge) and by the hour: most
 * houses keep a light on through the evening, fewer in the small hours. */
float houseLightOn(uint seed) { return houseLampOn(hash_combine(seed, 0x11D8u) >> 24); }   // HM6a: its lights' rule
/* The urban pod (models.h PM_POD_*): the body and the doors shaded as the street's props are, by their own maps
 * (tools/car_pack.py: semi-gloss paint, chrome, the cabin's trim); the glass a tinted pane, glossy, beaded in the rain,
 * seen from either side, letting through gTransmit of what is behind it (the kit's glass pipeline blends by it:
 * kit_draw_glass, after the sky). */
const float POD_GLASS_PASS = 0.5;   // the tint: what of the light behind gets through square on
vec3 shadeCar(vec3 p, vec3 rel, vec3 n, vec2 uv, uint seed, uint m, float occ) {
    float ao = mix(0.4, 1.0, occ);
    if (m == PMAT_POD) return shadeProp(p, rel, n, uv, seed, uvec4(MAT_PROP, uint(PBR_URBAN_POD), 8u, 0u)) * ao;
    if (m == PMAT_POD_DOOR) return shadeProp(p, rel, n, uv, seed, uvec4(MAT_PROP, uint(PBR_URBAN_POD_DOOR), 10u, 0u)) * ao;
    vec3 V = -normalize(rel);
    vec3 nv = dot(n, V) < 0.0 ? -n : n;
    float wet = WETNESS > 0.0 ? WETNESS * (1.0 - shelterAt(rel)) : 0.0;
    float rough = 0.03;
    vec3 nn = beads(p, nv, wet, rough);
    float F = glassFresnel(nn, V);
    gTransmit = POD_GLASS_PASS * (1.0 - F);
    // its own: the lights' and the sky's reflections (premultiplied: added over what shows through), a little haze
    return litterLight(p, nn, V, vec3(0.006, 0.0065, 0.007), rough, 0.04, vec3(1.0), 1.0);
}

vec3 shadeHouseKit(vec3 p, vec3 rel, vec3 n, vec2 uv, uint seed, uvec4 prm, float occ, uint aux, float grimeIn) {
    uint m = prm.y & 255u, fl = prm.w, part = prm.z;
    // HM6d1: its unit's upkeep (src/city/homes.c push_kit: upkeep + 1 in the instance's grime byte)
    uint up = uint(clamp(int(round(grimeIn * 127.0)) - 1, 0, 2));
    float wear = houseWear(up);
    gHouseStain = 0.0;
    uint trim = (fl >> HOUSE_KIT_TRIM) & 7u, door = (fl >> HOUSE_KIT_DOOR) & 15u, brick = (fl >> HOUSE_KIT_BRICK) & 7u;
    uint stone = (fl >> HOUSE_KIT_STONE) & 3u, rain = (fl >> HOUSE_KIT_RAIN) & 3u;
    uint roofFin = (part >> HOUSE_KIT_ROOF) & 15u, roofCol = (part >> HOUSE_KIT_ROOFCOL) & 7u;
    bool old = ((fl >> HOUSE_KIT_OLD) & 1u) != 0u;
    float ao = mix(0.4, 1.0, occ);
    if (m == PMAT_HAIRCON) return shadeProp(p, rel, n, uv, seed, uvec4(MAT_PROP, uint(PBR_AIRCON), 4u, 0u)) * ao;   // PM_AIRCON (models.h)
    // the shells' own surfaces: trim, the roof's covering (a dormer's or a canopy's), hung clay tiles
    uint upB = up << HOUSE_SURF_UPKEEP;
    if (m == PMAT_HTRIM)  return shadeHouse(p, rel, n, uv, seed, uvec4(MAT_HOUSE, HF_TRIM | upB, 0u, trim), 0u) * ao;
    if (m == PMAT_HROOF)  return shadeHouse(p, rel, n, uv, seed, uvec4(MAT_HOUSE, HF_ROOF | upB, roofFin, roofCol), 0u) * ao;
    if (m == PMAT_HTILE)  return shadeHouse(p, rel, n, uv, seed, uvec4(MAT_HOUSE, HF_ROOF | upB, HRM_CLAY, roofFin == HRM_CLAY ? roofCol : 1u), 0u) * ao;

    vec3 V = -normalize(rel);
    gLocalHouse = p;
    gHouseDist = length(rel);
    float h = p.y - gBase;
    gHouseH = h;
    gHouseShare = houseWindowShare(gLampDay, gSkyCover);
    float wet = WETNESS > 0.0 ? WETNESS * (1.0 - shelterAt(rel)) : 0.0;
    uint key = hash_combine(seed, aux * 0x9E37u + m);
    float vary = mix(0.9, 1.1, hf(key, 0x4B01u));
    if (m == PMAT_HGLASS) {   // the kit's own glass (dormers, fanlights, a door's lights): the shells' glass
        vec3 g = houseHall(dot(n, V) < 0.0 ? -n : n, V, key);
        return g;
    }
    if (m == PMAT_HLED || m == PMAT_HLAMP || m == PMAT_HLANTERN) {   // HM5c1: a strip's or a downlight's opal diffuser, a lantern's glass
        float on = houseLightOn(seed);
        float facing = abs(dot(n, V));
        // HM5b1a: a red paper lantern, its paper by day
        vec3 warm = m == PMAT_HLED ? vec3(1.0, 0.80, 0.56) : m == PMAT_HLAMP ? vec3(1.0, 0.66, 0.36) : vec3(1.0, 0.16, 0.06);
        vec3 glow = warm * (m == PMAT_HLED ? 5.0 + 2.0 * facing : 3.0 + 2.5 * facing);
        vec3 nv = dot(n, V) < 0.0 ? -n : n, spec;
        vec3 paper = m == PMAT_HLANTERN ? vec3(0.36, 0.035, 0.02) : vec3(0.30, 0.30, 0.28);
        vec3 dark = paper * wallLighting(p, nv, V, m == PMAT_HLANTERN ? 10.0 : 40.0, m == PMAT_HLANTERN ? 0.03 : 0.06, h, spec) + spec;
        return mix(dark, glow, on);
    }
    if (m == PMAT_HFROST && aux == 1u) {   // HM5b1a: a frosted pane or a lattice's paper: the room's light through it by night
        // HM6b: lit as the windows are (their share, houseGlass), not by the outside lights' rule; dimmer than a light box,
        // the room's lamp falling off across it
        float on = hf(seed, 3u) < gHouseShare ? 1.0 : 0.0;
        vec3 nv = dot(n, V) < 0.0 ? -n : n, spec;
        vec3 day = vec3(0.50, 0.52, 0.51) * mix(0.9, 1.05, vnoise(gWorld.xz * 2.0 + gWorld.y * 3.0, 0x4D10u));
        vec3 lit = day * wallLighting(p, nv, V, 80.0, 0.12, h, spec) + spec;
        float falloff = mix(0.6, 1.05, vnoise(gWorld.xz * 1.1 + gWorld.y * 1.4, 0x4D11u));
        vec3 warm = mix(vec3(1.0, 0.74, 0.46), vec3(0.92, 0.95, 1.0), step(0.6, hf(seed, 24u)));   // Japan's cool tubes in some
        return lit + warm * 0.75 * falloff * on;
    }
    vec3 T, B, nn = n, spec;
    vec2 q;
    planarFrame(n, gWorld, T, B, q);
    vec3 alb;
    int set = -1;
    float shin = 14.0, specK = 0.04, grainK = 1.0;
    bool upright = false;   // HM7b1b: the grain's planks turned to run up (a fence's upright boards)
    bool steelPlate = false;   // HM7b1b: the spikes' plates, their sheen from the steel's roughness
    if (m == PMAT_HSTONE)       { alb = H_STONE[stone] * 1.04; set = PBR_FACADE_STONE; }
    else if (m == PMAT_HBRICK)  { alb = houseWallColour(HW_BRICK, brick) * (old ? 0.85 : 1.0) * mix(0.85, 1.15, hf(key, 0x4B02u)); set = PBR_HOUSE_ROUGHCAST; grainK = 0.6; }
    else if (m == PMAT_HCEMENT) { alb = vec3(0.34, 0.33, 0.31); set = PBR_CONCRETE; }
    else if (m == PMAT_HCLAY) {   // terracotta pots and ridge tiles: red, buff or near brown, sooted
        uint t = uint(hf(key, 0x4B03u) * 3.0);
        alb = t == 0u ? vec3(0.40, 0.15, 0.07) : t == 1u ? vec3(0.46, 0.27, 0.13) : vec3(0.24, 0.11, 0.06);
        alb *= mix(0.45, 1.0, vnoise(gWorld.xz * 3.0 + gWorld.y * 2.0, 0x4B04u));
    }
    else if (m == PMAT_HRAIN) {   // gutters and pipes: black cast iron, white, grey or brown plastic, grimed
        alb = rain == HKR_IRON ? vec3(0.025) : rain == HKR_WHITE ? vec3(0.56, 0.56, 0.54) : rain == HKR_GREY ? vec3(0.20, 0.20, 0.21) : vec3(0.11, 0.065, 0.04);
        alb *= mix(0.7, 1.0, vnoise(vec2(dot(gWorld.xz, vec2(0.7, 0.7)) * 2.0, gWorld.y * 0.6), 0x4B05u));
        shin = 40.0; specK = 0.07;
    }
    else if (m == PMAT_HLEAD)   { alb = mix(vec3(0.17, 0.18, 0.19), vec3(0.36, 0.37, 0.36), smoothstep(0.55, 0.85, vnoise(gWorld.xz * 4.0 + gWorld.y, 0x4B06u))); shin = 20.0; specK = 0.06; }
    else if (m == PMAT_HIRON)   { alb = vec3(0.022, 0.022, 0.024); shin = 30.0; specK = 0.06; set = PBR_KIT_PAINT; grainK = 0.3; }
    else if (m == PMAT_HPLANT)  { alb = mix(vec3(0.03, 0.08, 0.02), vec3(0.09, 0.14, 0.04), hf(key, 0x4B07u)) * mix(0.6, 1.1, vnoise(gWorld.xz * 9.0 + gWorld.y * 7.0, 0x4B08u)); specK = 0.03; }
    else if (m == PMAT_HTIMBER) { alb = vec3(0.04, 0.028, 0.02); set = PBR_VENDOR_PLANKS; grainK = 0.5; }
    else if (m == PMAT_HUPVC)   { alb = vec3(0.60, 0.60, 0.57) * mix(0.9, 1.0, hf(seed, 0x4B09u)); shin = 40.0; specK = 0.06; }
    // HM5c1, the retrofit kit: galvanised or grey-painted steel (rust weeping from its joints), copper going brown with a
    // little verdigris, tank plastic (black, a few blue, green or cream), solar cells under glass, breeze blocks (bare
    // or limewashed), flowers
    else if (m == PMAT_HGALV) {
        float k = hf(key, 0x4C01u);
        alb = k < 0.55 ? vec3(0.30, 0.31, 0.31) : k < 0.85 ? vec3(0.07, 0.075, 0.08) : vec3(0.16, 0.17, 0.16);
        float rust = smoothstep(0.62, 0.9, vnoise(vec2(dot(gWorld.xz, vec2(0.8, 0.6)) * 3.0, gWorld.y * 1.2), 0x4C02u));
        alb = mix(alb, vec3(0.16, 0.07, 0.03), rust * 0.6);
        set = PBR_KIT_GALV; grainK = 0.5; shin = 35.0; specK = mix(0.12, 0.05, rust);
    }
    else if (m == PMAT_HCOPPER) {
        alb = mix(vec3(0.36, 0.17, 0.08), vec3(0.20, 0.09, 0.05), vnoise(gWorld.xz * 2.0 + gWorld.y * 1.5, 0x4C03u));
        alb = mix(alb, vec3(0.12, 0.26, 0.21), smoothstep(0.7, 0.92, vnoise(vec2(dot(gWorld.xz, vec2(0.6, 0.8)) * 4.0, gWorld.y * 3.0), 0x4C04u)) * 0.7);
        set = PBR_KIT_COPPER; grainK = 0.4; shin = 45.0; specK = 0.18;
    }
    else if (m == PMAT_HPOLY) {
        float k = hf(seed, 0x4C05u);
        alb = k < 0.84 ? vec3(0.018, 0.018, 0.02) : k < 0.92 ? vec3(0.02, 0.05, 0.13) : k < 0.97 ? vec3(0.03, 0.08, 0.04) : vec3(0.38, 0.36, 0.30);
        alb = mix(alb, vec3(0.16, 0.15, 0.13), smoothstep(0.4, 0.9, n.y) * 0.35 * vnoise(gWorld.xz * 5.0, 0x4C06u));   // dust on its shoulder
        shin = 30.0; specK = 0.08;
    }
    else if (m == PMAT_HSOLAR) {
        // cells about 0.16 m square in the panel's metres, silver lines between them; the glass reflects like glass
        vec2 c = abs(fract(uv / 0.163) - 0.5);
        float line = 1.0 - smoothstep(0.44, 0.47, max(c.x, c.y));
        alb = mix(vec3(0.012, 0.018, 0.04), vec3(0.012, 0.018, 0.04) * 0.8, vnoise(uv * 3.0, 0x4C07u));
        alb = mix(vec3(0.2, 0.2, 0.21), alb, line);
        alb = mix(alb, vec3(0.09, 0.085, 0.08), 0.35 * vnoise(gWorld.xz * 1.3, 0x4C08u));   // the city's grime on the glass
        shin = 220.0; specK = 0.45;
    }
    else if (m == PMAT_HBREEZE) {
        float k = hf(key, 0x4C09u);
        alb = k < 0.5 ? vec3(0.40, 0.38, 0.34) : k < 0.8 ? vec3(0.55, 0.52, 0.45) : vec3(0.48, 0.40, 0.30);
        set = PBR_CONCRETE; grainK = 0.8;
    }
    else if (m == PMAT_HBLOOM) {
        float k = hf(key, 0x4C0Au);
        alb = k < 0.55 ? vec3(0.42, 0.02, 0.18) : k < 0.72 ? vec3(0.55, 0.20, 0.02) : k < 0.86 ? vec3(0.45, 0.03, 0.04) : vec3(0.55, 0.52, 0.48);
        alb *= mix(0.55, 1.1, vnoise(gWorld.xz * 11.0 + gWorld.y * 9.0, 0x4C0Bu));
        specK = 0.03;
    }
    // HM5b1a, the other regions' kit: anodised aluminium (silver, bronze or black by the house: its trim's colour picks),
    // red paper with characters, hazard stripes, striped canvas, frosted sheet
    else if (m == PMAT_HALU) {
        uint f = trim % 4u;
        alb = f < 2u ? vec3(0.42, 0.43, 0.44) : f == 2u ? vec3(0.10, 0.07, 0.045) : vec3(0.025, 0.025, 0.027);
        set = PBR_KIT_GALV; grainK = 0.25; shin = 50.0; specK = 0.15;
    }
    else if (m == PMAT_HPAPER) {
        // red, faded to pink in blotches where the sun and rain have had it; the characters gold or black by the house
        float fade = smoothstep(0.5, 0.9, vnoise(gWorld.xz * 1.7 + gWorld.y * 1.3, 0x4D01u));
        alb = mix(vec3(0.38, 0.025, 0.02), vec3(0.42, 0.15, 0.12), fade);
        if (aux != 2u) {
            float ink;
            if (aux == 1u) {   // the fu diamond: one character, upright in the diamond
                vec2 q = vec2(0.7071 * (uv.x + uv.y), 0.7071 * (uv.y - uv.x));
                ink = paperGlyph(q / 0.32 + 0.5, hash_combine(seed, 0x4D03u));
            } else {           // a couplet: a character every 0.2 m down the strip
                float cell = floor(uv.y / 0.2);
                ink = paperGlyph(vec2(uv.x / 0.24 + 0.5, fract(uv.y / 0.2)), hash_combine(seed, uint(cell) * 0x2F1u + 0x4D04u));
            }
            vec3 inkCol = (door & 1u) == 0u ? vec3(0.40, 0.28, 0.07) : vec3(0.015, 0.012, 0.01);
            alb = mix(alb, inkCol, ink * mix(0.6, 1.0, 1.0 - fade));
        } else alb = vec3(0.42, 0.06, 0.03);   // a lantern's tassel
        specK = 0.02; shin = 8.0;
    }
    else if (m == PMAT_HHAZARD) {
        // (HM6c2: a pole's sleeve (piece 1) wound in a helix round it, by its normal's bearing: three turns of stripe a round)
        float s = aux == 1u ? step(0.5, fract(h * 2.2 + atan(n.z, n.x) * (3.0 / 6.2831853)))
                            : step(0.5, fract((q.x + q.y) * 2.5));
        alb = mix(vec3(0.020, 0.020, 0.018), vec3(0.58, 0.40, 0.02), s);
        // scuffed by bumpers low down, grimed
        float scuff = smoothstep(0.55, 0.85, vnoise(vec2(q.x * 6.0, h * 3.0), 0x4D05u)) * (1.0 - smoothstep(0.2, 0.9, h));
        alb = mix(alb, vec3(0.20, 0.19, 0.18), scuff * 0.8);
        set = PBR_KIT_PAINT; grainK = 0.4; shin = 25.0; specK = 0.06;
    }
    else if (m == PMAT_HCANVAS) {
        // stripes along the wall, 0.15 m, in one of five pairs by the house; faded, the sun's side paler, grimed in folds
        const vec3 CA[5] = vec3[5](vec3(0.40, 0.04, 0.03), vec3(0.05, 0.22, 0.10), vec3(0.04, 0.10, 0.30), vec3(0.45, 0.30, 0.02), vec3(0.42, 0.16, 0.02));
        const vec3 CB[5] = vec3[5](vec3(0.55, 0.53, 0.48), vec3(0.55, 0.53, 0.48), vec3(0.55, 0.53, 0.48), vec3(0.06, 0.20, 0.08), vec3(0.55, 0.53, 0.48));
        uint k = door % 5u;
        alb = mix(CA[k], CB[k], step(0.5, fract(q.x / 0.3)));
        alb = mix(alb, vec3(0.36, 0.34, 0.31), 0.25 * vnoise(gWorld.xz * 2.5 + gWorld.y, 0x4D06u));
        specK = 0.02; shin = 6.0;
    }
    else if (m == PMAT_HFROST) {   // polycarbonate or frosted sheet: milky, a little green, dirt and leaves on it
        alb = vec3(0.46, 0.49, 0.47) * mix(0.75, 1.05, vnoise(gWorld.xz * 1.5, 0x4D07u));
        alb *= 1.0 - 0.06 * step(0.5, fract(q.x / 0.02));   // the twin wall's ribs
        shin = 60.0; specK = 0.12;
    }
    else if (m == PMAT_HTIN) {
        // HM5b1b: corrugated tin. Bare zinc, or painted (faded red, green, blue) by the house; rust in blotches and in
        // runs down the fall from the laps and fixings, more on a run-down house's (its door's colour picks the paint)
        uint k = door % 6u;
        alb = k < 3u ? vec3(0.30, 0.31, 0.30) : k == 3u ? vec3(0.30, 0.07, 0.05) : k == 4u ? vec3(0.08, 0.20, 0.12) : vec3(0.07, 0.13, 0.24);
        alb *= 1.0 - 0.12 * step(0.5, fract(q.x / 0.076));   // the corrugations' shading where the geometry has none
        float rust = smoothstep(0.45, 0.85, vnoise(vec2(q.x * 3.0, q.y * 0.7), 0x4D11u))
                   + 0.5 * smoothstep(0.6, 0.95, vnoise(vec2(q.x * 14.0, q.y * 1.2), 0x4D12u));
        alb = mix(alb, mix(vec3(0.20, 0.08, 0.03), vec3(0.11, 0.05, 0.02), vnoise(q * 6.0, 0x4D13u)), clamp(rust, 0.0, 1.0) * 0.8);
        set = PBR_KIT_RUST_SHEET; grainK = 0.5; shin = mix(30.0, 8.0, clamp(rust, 0.0, 1.0)); specK = mix(0.12, 0.03, clamp(rust, 0.0, 1.0));
    }
    else if (m == PMAT_HSOIL) {
        // HM5n3a: a raised bed's bare soil (planting is the greenery's): dark damp loam, paler crumbs and grit, a little bark
        // mulch in patches on the better kept; the terrain's soil grain in the world's metres
        alb = mix(vec3(0.075, 0.055, 0.04), vec3(0.13, 0.10, 0.075), vnoise(gWorld.xz * 3.0, 0x4D21u));
        alb = mix(alb, vec3(0.16, 0.09, 0.05), 0.6 * smoothstep(0.55, 0.8, vnoise(gWorld.xz * 1.3, 0x4D22u)));   // bark
        alb *= mix(0.8, 1.1, vnoise(gWorld.xz * 22.0, 0x4D23u));
        set = PBR_LAND_SOIL; grainK = 0.8; shin = 8.0; specK = 0.03;
    }
    else if (m == PMAT_HNUMBER) { alb = houseNumber(uv, seed, aux == 1u, shin, specK); }
    else if (m == PMAT_HBIN) {
        // HM6c2: bin plastic and sack film. The piece (aux) says what: 0 the body, 1 the lid (their colours in the instance's
        // part: src/gen/home_retrofit.c BIN_*), 2 a tyre, 3 dark steel (an axle, a hinge bar, a drum's hoops)
        const vec3 BC[16] = vec3[16](vec3(0.018, 0.018, 0.02), vec3(0.055, 0.058, 0.06), vec3(0.02, 0.065, 0.03), vec3(0.02, 0.055, 0.17),
                                     vec3(0.075, 0.04, 0.02), vec3(0.24, 0.24, 0.23), vec3(0.30, 0.31, 0.31), vec3(0.06, 0.10, 0.20),
                                     vec3(0.04, 0.20, 0.06), vec3(0.45, 0.20, 0.02), vec3(0.012, 0.012, 0.014), vec3(0.42, 0.42, 0.40),
                                     vec3(0.03, 0.08, 0.25), vec3(0.15, 0.02, 0.025), vec3(0.09, 0.03, 0.13),
                                     vec3(0.42, 0.30, 0.02));   // (HM8b3: 15 Southern Europe's containers' yellow)
        uint c = aux == 1u ? (part >> 4) & 15u : part & 15u;
        c = min(c, 15u);
        if (aux == 2u)      { alb = vec3(0.02); shin = 12.0; specK = 0.04; }
        else if (aux == 3u) { alb = vec3(0.05, 0.05, 0.055); shin = 40.0; specK = 0.1; }
        else {
            alb = BC[c];
            if (c == 6u || c == 7u) {   // galvanised or a painted steel drum: rust in blotches and up from the ground
                float rust = smoothstep(0.55, 0.85, vnoise(vec2(dot(gWorld.xz, vec2(0.8, 0.6)) * 4.0, gWorld.y * 2.0), 0x4E01u))
                           + (1.0 - smoothstep(0.0, 0.35, h)) * 0.6;
                alb = mix(alb, vec3(0.17, 0.07, 0.03), clamp(rust, 0.0, 1.0) * (c == 7u ? 0.8 : 0.5));
                set = PBR_KIT_GALV; grainK = 0.5; shin = 30.0; specK = 0.08;
            } else if (c >= 10u && c <= 12u) {   // a sack's film: creased, glossy, its folds catching the light
                float cr = vnoise(gWorld.xz * 18.0 + gWorld.y * 21.0, 0x4E02u) - 0.5;
                nn = normalize(n + 0.35 * vec3(cr, vnoise(gWorld.zy * 19.0, 0x4E03u) - 0.5, -cr));
                shin = 70.0; specK = 0.16;
            } else {                         // rotomoulded plastic: dull, scuffed pale on its edges, dirt up from its foot
                alb *= mix(0.85, 1.1, vnoise(gWorld.xz * 6.0 + gWorld.y * 5.0, 0x4E04u));
                alb = mix(alb, vec3(0.16, 0.15, 0.13), (1.0 - smoothstep(0.0, 0.3, h)) * 0.4);
                set = PBR_KIT_RUBBER; grainK = 0.3; shin = 22.0; specK = 0.06;
            }
        }
    }
    else if (m == PMAT_HUTIL) {
        // HM6c2: a timber pole (piece 0): creosote near black at its foot weathering to silver grey up it, split along its
        // grain in checks; porcelain (1): brown glaze, or grey polymer; a transformer's paint (2): pale grey-green, rust
        // weeping from its seams
        if (aux == 1u) {
            alb = hf(seed, 0x4E11u) < 0.6 ? vec3(0.17, 0.065, 0.025) : vec3(0.36, 0.37, 0.36);
            shin = 90.0; specK = 0.3;
        } else if (aux == 2u) {
            alb = vec3(0.28, 0.30, 0.28) * mix(0.85, 1.05, vnoise(gWorld.xz * 3.0 + gWorld.y * 2.0, 0x4E12u));
            alb = mix(alb, vec3(0.16, 0.08, 0.04), smoothstep(0.6, 0.9, vnoise(vec2(dot(gWorld.xz, vec2(0.7, 0.7)) * 9.0, gWorld.y * 1.5), 0x4E13u)) * 0.5);
            set = PBR_KIT_PAINT; grainK = 0.4; shin = 30.0; specK = 0.08;
        } else {
            // (brown weathered grey-brown, not grey: the bleached silver only in patches)
            float up = smoothstep(0.3, 3.5, h);
            vec3 weathered = mix(vec3(0.16, 0.12, 0.085), vec3(0.22, 0.20, 0.17), vnoise(vec2(gWorld.x + gWorld.z, gWorld.y * 0.15) * 2.0, 0x4E14u));
            alb = mix(vec3(0.055, 0.038, 0.026), weathered, up);
            // checks running up it: noise round the pole by its normal (no seam), slow up it
            float check = smoothstep(0.78, 0.92, vnoise(vec2(n.x * 4.0 + gWorld.y * 0.12, n.z * 4.0 - gWorld.y * 0.1), 0x4E15u));
            alb *= 1.0 - 0.6 * check;
            set = PBR_VENDOR_PLANKS; grainK = 0.6; shin = 10.0; specK = 0.03;
        }
    }
    else if (m == PMAT_HTARP) {
        // HM6d2: a tarp (piece 0): woven polyethylene, blue mostly (green, silver, orange-brown, black: the instance's),
        // bleached by the sun the longer it has been up, its weave fine, grime in its folds (the occlusion below); a tyre (1):
        // worn black rubber; a sandbag (2): woven polypropylene, white gone grey, or green
        if (aux == 1u) {
            alb = vec3(0.022, 0.022, 0.024) * mix(0.8, 1.3, vnoise(gWorld.xz * 9.0 + gWorld.y * 7.0, 0x4E21u));
            set = PBR_KIT_RUBBER; grainK = 0.5; shin = 14.0; specK = 0.05;
        } else if (aux == 2u) {
            alb = hf(seed, 0x4E24u) < 0.7 ? vec3(0.42, 0.41, 0.37) : vec3(0.10, 0.16, 0.08);
            alb *= mix(0.6, 1.0, vnoise(gWorld.xz * 4.0 + gWorld.y * 3.0, 0x4E25u));
            set = PBR_KIT_RUBBER; grainK = 0.2; shin = 10.0; specK = 0.03;
        } else {
            const vec3 TC[6] = vec3[6](vec3(0.03, 0.12, 0.38), vec3(0.02, 0.06, 0.22), vec3(0.05, 0.16, 0.07), vec3(0.34, 0.35, 0.36),
                                       vec3(0.30, 0.12, 0.04), vec3(0.015, 0.015, 0.017));
            float r = hf(seed, 0x4E22u);
            int c = r < 0.45 ? 0 : r < 0.6 ? 1 : r < 0.72 ? 2 : r < 0.84 ? 3 : r < 0.94 ? 4 : 5;
            alb = TC[c];
            float fade = (0.15 + 0.35 * wear) * hf(seed, 0x4E23u);
            alb = mix(alb, vec3(dot(alb, vec3(0.2126, 0.7152, 0.0722))) * 1.3 + 0.06, fade);
            float aa = max(fwidth(uv.x), fwidth(uv.y)) * 120.0;
            float weave = mix(0.92 + 0.08 * hStripe(uv.x * 120.0, 0.0, 0.5, aa) * hStripe(uv.y * 120.0, 0.0, 0.5, aa), 0.96, smoothstep(0.3, 1.0, aa));
            alb *= weave * mix(0.8, 1.05, vnoise(gWorld.xz * 1.3, 0x4E26u));
            set = -1; grainK = 0.0; shin = 45.0; specK = 0.1;
        }
    }
    else if (m == PMAT_HFENCE) {
        // HM7b1b: fence timber. Its stain the instance's (part: low 3 bits; bit 3 a newer panel): Britain's golden and
        // red-brown treated panels, dark brown, green-tanalised, silvered, new pine, North America's cedar and a few painted;
        // board by board a little different, going silver grey with the weather the less kept it is, green algae and splash
        // up from its foot; posts and rails (aux 1) a shade darker
        const vec3 FS[8] = vec3[8](vec3(0.30, 0.17, 0.08), vec3(0.22, 0.09, 0.05), vec3(0.10, 0.06, 0.035), vec3(0.20, 0.20, 0.12),
                                   vec3(0.30, 0.29, 0.26), vec3(0.45, 0.33, 0.20), vec3(0.33, 0.24, 0.16), vec3(0.55, 0.54, 0.50));
        bool newer = (part & 8u) != 0u;
        alb = FS[part & 7u];
        // (board by board: a board's whole length one shade, a joint every 1.8 m; bit 5, unpainted, its boards run across)
        bool across = (part & 48u) == 32u;
        alb *= mix(0.82, 1.12, hf(hash2i(0x4E31u, int(floor(across ? q.x / 1.8 : q.x / 0.11)), int(floor(across ? q.y / 0.15 : q.y / 1.8))), 7u));
        if (aux == 1u) alb *= 0.82;
        float age = newer ? 0.05 : 0.2 + 0.35 * wear;
        alb = mix(alb, vec3(0.27, 0.26, 0.24) * mix(0.8, 1.1, vnoise(vec2(q.x * 0.7, q.y * 4.0), 0x4E32u)), age * mix(0.6, 1.0, vnoise(q * 1.3, 0x4E33u)));
        if ((part & 16u) != 0u) {
            // a yard door's paint (bit 4; bits 5-7 which): Britain's lanes' muted ones (back_uk_*.jpg): dark green, oxblood,
            // black, slate blue, chocolate, mid grey, faded teal, cream; faded and flaking off to the timber by upkeep
            const vec3 DP[8] = vec3[8](vec3(0.035, 0.075, 0.045), vec3(0.17, 0.035, 0.03), vec3(0.025, 0.025, 0.027), vec3(0.09, 0.12, 0.16),
                                       vec3(0.09, 0.05, 0.03), vec3(0.24, 0.24, 0.23), vec3(0.10, 0.20, 0.19), vec3(0.52, 0.48, 0.38));
            vec3 paint = houseFade(DP[(part >> 5) & 7u], up, 1.0), bare;
            float fl = housePaintFlake(q, h, up, seed, paint, bare);
            alb = mix(paint, alb, fl * 0.8);
        }
        float foot = 1.0 - smoothstep(0.0, 0.45, h);
        alb = mix(alb, vec3(0.09, 0.11, 0.05), foot * (0.2 + 0.3 * wear) * vnoise(q * 3.0, 0x4E34u));
        set = PBR_VENDOR_PLANKS; grainK = 0.7; shin = 10.0; specK = 0.03; upright = !across;
    }
    else if (m == PMAT_HSPIKE) {
        if (aux == 1u) {
            // HM7b1b: the spikes' mortar bed: brown, sandy and lumpy as the user's photo (walltop_spikes.jpg), grit in it,
            // darker in its hollows
            float lump = vnoise(gWorld.xz * 9.0 + gWorld.y * 7.0, 0x4E41u);
            alb = mix(vec3(0.085, 0.058, 0.036), vec3(0.17, 0.12, 0.075), lump);
            alb *= mix(0.75, 1.1, vnoise(gWorld.xz * 60.0 + gWorld.y * 50.0, 0x4E42u));
            nn = normalize(n + 0.45 * vec3(vnoise(gWorld.zy * 14.0, 0x4E43u) - 0.5, 0.0, vnoise(gWorld.xy * 14.0, 0x4E44u) - 0.5));
            set = PBR_LAND_SOIL; grainK = 0.8; shin = 8.0; specK = 0.03;
        } else {
            // the plates: bare grey steel with rust in spots and flecks (the user, 2026-12-08: Metal024, not the photo's
            // light read as rust right through): the photograph's own colour, a little darker or lighter a run; its
            // sheen by its roughness after the grain (the steel bright, the rust dull); their bevelled rims catch the light
            alb = vec3(0.203, 0.197, 0.194) * mix(0.8, 1.1, hf(seed, 0x4E45u));
            set = PBR_KIT_SPIKE_STEEL; grainK = 1.0; shin = 40.0; specK = 0.2; steelPlate = true;
            if (aux == 2u) {
                // a face near (the user, 2026-12-08, after the photo): a flat frame round its edge, a small bevel down from it
                // into a recess with fine grooves running up it. uv: x across the plate, y in from its nearest edge (metres;
                // the model's fan from the incentre). A bump on the normal from the height's slope, no texture: the slope's
                // world directions from the screen derivatives (the surface gradient), the grooves fading where they would go
                // under a pixel; occlusion at the bevel's foot and in the troughs, the frame's top worn brighter
                const float FR = 0.008, BV = 0.005, DEP = 0.0015, PG = 0.0045, DG = 0.0004;
                vec3 dp1 = dFdx(gWorld), dp2 = dFdy(gWorld);
                vec3 r1 = cross(dp2, n), r2 = cross(n, dp1);
                float det = dot(dp1, r1), inv = abs(det) > 1e-16 ? 1.0 / det : 0.0;
                vec3 gU = (r1 * dFdx(uv.x) + r2 * dFdy(uv.x)) * inv;
                vec3 gD = (r1 * dFdx(uv.y) + r2 * dFdy(uv.y)) * inv;
                float d = uv.y, aaD = max(fwidth(d), 1e-5);
                float bev = smoothstep(FR - aaD, FR + aaD, d) - smoothstep(FR + BV - aaD, FR + BV + aaD, d);
                float dhdd = -DEP / BV * bev * (1.0 - smoothstep(0.004, 0.012, aaD));   // (the bevel itself under a pixel far off)
                float rec = smoothstep(FR + BV, FR + BV + 0.002, d);
                float ph = uv.x / PG, amp = mix(0.4, 1.0, hf(seed ^ uint(int(floor(ph)) + 4096), 0x4E47u));
                float fade = 1.0 - smoothstep(0.3, 0.7, fwidth(uv.x) / PG);
                float sn = sin(6.2831853 * ph);
                float dhdu = DG * amp * rec * fade * 6.2831853 / PG * cos(6.2831853 * ph);
                n = normalize(n - (dhdd * gD + dhdu * gU));
                nn = n;
                float foot = smoothstep(FR + BV - 0.001, FR + BV + 0.0005, d) * (1.0 - smoothstep(FR + BV, FR + BV + 0.004, d));
                alb *= (1.0 - 0.3 * foot) * (1.0 - 0.35 * rec * fade * amp * (0.5 - 0.5 * sn));
                alb *= mix(1.12, 1.0, smoothstep(FR - aaD, FR + aaD, d));
            }
        }
    }
    else if (m == PMAT_HCHAIN) {
        // HM7b1b: chain-link's card: 50 mm diamonds of wire in the world's metres on its plane, the holes cut (blended to the
        // mesh's average density, dithered, where a diamond is under a pixel); galvanised, rusting or green-coated (part)
        const float P = 0.0707, r = 0.0016;
        vec2 d2 = vec2(q.x + q.y, q.x - q.y) / P;
        vec2 f = abs(fract(d2) - 0.5) * P;           // the distance to the nearest wire each way is P/2 - f
        vec2 dist = 0.5 * P - f;
        vec2 fw = max(fwidth(d2) * P, vec2(1e-4));
        float c = max(1.0 - smoothstep(r - 0.5 * fw.x, r + 0.5 * fw.x, dist.x), 1.0 - smoothstep(r - 0.5 * fw.y, r + 0.5 * fw.y, dist.y));
        float avg = 1.0 - (1.0 - 2.0 * r / P) * (1.0 - 2.0 * r / P);
        float a = mix(c, avg * 1.6, smoothstep(0.25 * P, 0.7 * P, max(fw.x, fw.y)));
        float ign = fract(52.9829189 * fract(0.06711056 * gl_FragCoord.x + 0.00583715 * gl_FragCoord.y));
        if (a <= ign) discard;
        uint k = part & 3u;
        alb = k == 2u ? vec3(0.04, 0.10, 0.05) : vec3(0.30, 0.31, 0.30);
        float rust = (k == 1u ? 0.55 : 0.15 * wear) + 0.4 * smoothstep(0.5, 0.85, vnoise(vec2(q.x * 2.0, q.y * 3.0), 0x4E51u));
        if (k != 2u) alb = mix(alb, vec3(0.18, 0.08, 0.03), clamp(rust, 0.0, 1.0));
        set = k == 2u ? -1 : PBR_KIT_GALV; grainK = 0.3; shin = 40.0; specK = 0.12;
    }
    else if (m == PMAT_HYARD) {
        // HM7b2: the yards' things (src/gen/pmodel_yard.c). The piece (aux): 0 painted steel, its paint the instance's (part low 4
        // bits, pmodel_retrofit.h HYARD_*: gas bottles' red, green, pale, India's red, Japan's grey and white, a monooki's cream,
        // moss, slate, a steel drum's blue or red), bit 4 rusted through (a drum left out); chipped at its edges and rust weeping
        // and rising from its foot by upkeep. 1 mineral felt (green or charcoal by the instance), its granules, bleached and
        // mossed. 2 rotomoulded plastic (part low 3 bits HYP_*: drums' blue, jerrycans' yellow, butts' green and black), sun-faded
        // on top, dirt up from its foot. 3 black plastic and rubber. 4 a line's coated wire. 5 pegs, bright and faded.
        if (aux == 0u) {
            const vec3 YP[16] = vec3[16](vec3(0.30, 0.03, 0.025), vec3(0.04, 0.16, 0.07), vec3(0.42, 0.42, 0.40), vec3(0.24, 0.035, 0.03),
                                         vec3(0.50, 0.17, 0.02), vec3(0.03, 0.09, 0.24), vec3(0.30, 0.31, 0.31), vec3(0.62, 0.62, 0.60),
                                         vec3(0.52, 0.48, 0.38), vec3(0.20, 0.24, 0.16), vec3(0.16, 0.19, 0.22), vec3(0.03, 0.07, 0.04),
                                         vec3(0.12, 0.07, 0.04), vec3(0.02, 0.07, 0.20), vec3(0.22, 0.03, 0.025), vec3(0.025, 0.025, 0.027));
            alb = houseFade(YP[part & 15u], up, 1.0);
            float edge = smoothstep(0.62, 0.9, vnoise(vec2(dot(gWorld.xz, vec2(0.8, 0.6)) * 5.0, gWorld.y * 3.0), 0x4E61u));
            float rust = (part & 16u) != 0u ? 0.55 + 0.4 * edge
                       : edge * (0.15 + 0.5 * wear) + (1.0 - smoothstep(0.0, 0.25, h)) * (0.2 + 0.5 * wear);
            rust += smoothstep(0.7, 0.95, vnoise(vec2(dot(gWorld.xz, vec2(0.6, -0.8)) * 14.0, gWorld.y * 0.8), 0x4E62u)) * 0.4 * wear;   // streaks
            alb = mix(alb, vec3(0.17, 0.07, 0.03) * mix(0.7, 1.2, vnoise(gWorld.xz * 9.0 + gWorld.y * 7.0, 0x4E63u)), clamp(rust, 0.0, 1.0));
            set = rust > 0.5 ? PBR_KIT_RUST_SHEET : PBR_KIT_PAINT; grainK = 0.5; shin = mix(40.0, 12.0, clamp(rust, 0.0, 1.0)); specK = mix(0.12, 0.03, clamp(rust, 0.0, 1.0));
        } else if (aux == 1u) {
            alb = hf(seed, 0x4E64u) < 0.5 ? vec3(0.07, 0.10, 0.06) : vec3(0.05, 0.05, 0.055);
            alb *= mix(0.75, 1.2, vnoise(q * 40.0, 0x4E65u));                       // the granules
            alb = mix(alb, vec3(0.16, 0.16, 0.14), 0.25 * vnoise(q * 0.8, 0x4E66u)); // bleached in patches
            alb = mix(alb, vec3(0.08, 0.12, 0.03), smoothstep(0.55, 0.85, vnoise(q * 2.5, 0x4E67u)) * (0.2 + 0.5 * wear));   // moss
            set = -1; grainK = 0.0; shin = 8.0; specK = 0.03;
        } else if (aux == 2u) {
            const vec3 YQ[8] = vec3[8](vec3(0.02, 0.10, 0.32), vec3(0.55, 0.42, 0.02), vec3(0.04, 0.14, 0.05), vec3(0.02, 0.02, 0.022),
                                       vec3(0.55, 0.55, 0.52), vec3(0.32, 0.03, 0.02), vec3(0.18, 0.18, 0.18), vec3(0.05, 0.22, 0.40));
            alb = YQ[part & 7u];
            alb = mix(alb, vec3(dot(alb, vec3(0.33))) * 1.3, 0.25 * smoothstep(0.3, 0.9, up));   // sun-faded on top
            alb *= mix(0.85, 1.1, vnoise(gWorld.xz * 6.0 + gWorld.y * 5.0, 0x4E68u));
            alb = mix(alb, vec3(0.16, 0.15, 0.13), (1.0 - smoothstep(0.0, 0.3, h)) * (0.3 + 0.3 * wear));
            set = PBR_KIT_RUBBER; grainK = 0.3; shin = 22.0; specK = 0.06;
        } else if (aux == 3u) { alb = vec3(0.025, 0.025, 0.028); shin = 30.0; specK = 0.06; }
        else if (aux == 4u)   { alb = vec3(0.45, 0.45, 0.43); shin = 40.0; specK = 0.08; }
        else {
            const vec3 PG[4] = vec3[4](vec3(0.06, 0.18, 0.40), vec3(0.45, 0.06, 0.05), vec3(0.06, 0.30, 0.10), vec3(0.55, 0.45, 0.05));
            alb = mix(PG[uint(hf(seed + uint(floor(gWorld.x * 30.0)) * 7u, 0x4E69u) * 3.99)], vec3(0.4), 0.3);
            shin = 30.0; specK = 0.06;
        }
    }
    else if (m == PMAT_HOWN) {
        // HM8b2: the blocks' owners' things (src/gen/pmodel_block.c; the picks A4, A5, A6, E2, E3, D8). The piece (aux): 0 a
        // light's frame (part low 2 bits: white uPVC yellowing, brown, aluminium, painted timber its colour bits 2-4, flaking);
        // 1 a sheet or board panel (part low 2 bits: profiled sheet's ribs, lap siding's laps, boards' joints, flat sheet,
        // drawn in the world's metres; its colour bits 2-5, HOWN_COL_*); 2 the gas main's yellow, rust at its joints; 3 fibre-
        // cement, rust weeping down it from its fittings (E3); 4 a water tower's staves, silvered; 5 a condenser's casing,
        // yellowed and grimed from its foot; 6 a fan's dark recess; 7 a water tower's tarred roof; 8 an enclosure's
        // glass (dark, a room lit behind some: the frame's bits 5-7 the owner's).
        const vec3 OC[16] = vec3[16](vec3(0.62, 0.62, 0.59), vec3(0.60, 0.55, 0.42), vec3(0.32, 0.42, 0.50), vec3(0.34, 0.46, 0.34),
                                     vec3(0.50, 0.44, 0.34), vec3(0.62, 0.55, 0.26), vec3(0.36, 0.52, 0.44), vec3(0.58, 0.34, 0.26),
                                     vec3(0.16, 0.09, 0.05), vec3(0.06, 0.16, 0.08), vec3(0.05, 0.13, 0.30), vec3(0.30, 0.31, 0.31),
                                     vec3(0.34, 0.35, 0.35), vec3(0.20, 0.09, 0.04), vec3(0.30, 0.05, 0.03), vec3(0.16, 0.11, 0.07));
        if (aux == 8u) {
            // an enclosure's glass: dark, the sky in it, the balcony's room lit behind some, dimmer and fewer than a window's;
            // each owner's own draw (the frame's bits 5-7: a section's enclosures are one instance seed)
            float F = glassFresnel(n, V);
            uint k = hash_combine(seed, ((part >> 5u) & 7u) * 0x9E37u + 0x4F20u);
            float lit = hf(k, 3u) < 0.55 * gHouseShare ? 1.0 : 0.0;
            vec3 warm = mix(vec3(1.0, 0.66, 0.37), vec3(1.0, 0.80, 0.60), hf(k, 5u)) * mix(0.4, 0.9, hf(k, 6u));
            vec3 inside = lit * warm * 0.03 * HOUSE_LAMP_POWER + ambientLight(n, gHouseH) * 0.025;
            vec3 col = inside * (1.0 - F) + envReflection(reflect(-V, n)) * F;
            if (gHouseDist < 150.0) col += paneSheen(gLocalHouse, n, V);
            glassRefl(n, F);
            return col;
        }
        if (aux == 0u) {
            uint k = part & 3u;
            alb = k == 0u ? vec3(0.66, 0.65, 0.60) : k == 1u ? vec3(0.09, 0.055, 0.035) : k == 2u ? vec3(0.40, 0.41, 0.42) : OC[(part >> 2u) & 7u];
            if (k == 0u) alb = mix(alb, vec3(0.58, 0.54, 0.42), 0.35 * wear + 0.2 * vnoise(gWorld.xz * 2.0 + gWorld.y, 0x4F01u));   // yellowing
            if (k == 3u) {
                vec3 bare;
                float fl = housePaintFlake(q, h, up, seed, alb, bare);
                alb = mix(houseFade(alb, up, 1.0), vec3(0.13, 0.10, 0.07), fl);
                set = PBR_KIT_PAINT; grainK = 0.4;
            } else if (k == 2u) { set = PBR_KIT_GALV; grainK = 0.25; }
            shin = k == 2u ? 50.0 : 30.0; specK = k == 2u ? 0.14 : 0.07;
        } else if (aux == 1u) {
            uint k = part & 3u, c = (part >> 2u) & 15u;
            alb = houseFade(OC[c], up, 1.0);
            bool vertical = abs(n.y) < 0.5;
            // the run across the panel (horizontal on a wall): ribs and boards across it, laps up it
            float u = q.x, v = q.y;
            if (k == 0u) {   // profiled sheet: trapezoidal ribs every 0.2 m running up it
                float f = fract(u / 0.2), w = fwidth(u / 0.2);
                float rib = smoothstep(0.0, 0.12 + w, f) * (1.0 - smoothstep(0.30 - w, 0.42 + w, f));
                float slope = (smoothstep(0.0, 0.12, f) - smoothstep(0.30, 0.42, f)) * (f < 0.2 ? 1.0 : -1.0);
                if (vertical) { n = normalize(n + T * slope * 0.6); nn = n; }
                alb *= mix(0.9, 1.06, rib);
                if (c == 12u || c == 13u) set = c == 13u ? PBR_KIT_RUST_SHEET : PBR_KIT_GALV;
                else set = PBR_KIT_PAINT;
                grainK = 0.4; shin = 30.0; specK = 0.08;
            } else if (k == 1u) {   // lap siding: 0.15 m laps, a shadow line under each
                float f = fract(v / 0.15), w = fwidth(v / 0.15);
                alb *= mix(0.62, 1.0, smoothstep(0.0, 0.06 + w, f)) * mix(0.96, 1.03, f);
                if (vertical) { n = normalize(n + B * 0.25 * (1.0 - f)); nn = n; }
                shin = 35.0; specK = 0.07;
            } else if (k == 2u) {   // boards: 0.11 m wide, dark joints, each board a little its own
                float bi = floor(u / 0.11), f = fract(u / 0.11), w = fwidth(u / 0.11);
                alb *= mix(0.88, 1.08, hf(seed + uint(int(bi) & 0xFFFF), 0x4F02u));
                alb *= mix(0.35, 1.0, smoothstep(0.0, 0.05 + w, f) * (1.0 - smoothstep(0.95 - w, 1.0, f)));
                vec3 bare;
                float fl = housePaintFlake(q, h, up, seed, alb, bare);
                alb = mix(alb, vec3(0.12, 0.09, 0.06), fl);
                set = PBR_VENDOR_PLANKS; grainK = 0.5; upright = true; shin = 14.0; specK = 0.04;
            } else {   // flat sheet: plain, its fixings in rows
                vec2 fx = abs(fract(vec2(u, v) / vec2(0.6, 0.5)) - 0.5);
                alb *= 1.0 - 0.5 * (1.0 - smoothstep(0.0, 0.012, length(fx * vec2(0.6, 0.5) - vec2(0.29, 0.24))));
                set = PBR_KIT_PAINT; grainK = 0.4; shin = 25.0; specK = 0.06;
            }
            // the rain's dirt run down it from its capping, worse the less kept
            alb *= mix(1.0, 0.72, smoothstep(0.55, 0.9, vnoise(vec2(u * 3.0, v * 0.4), 0x4F03u)) * (0.3 + 0.5 * wear));
        } else if (aux == 2u) {
            alb = houseFade(vec3(0.62, 0.43, 0.02), up, 1.0);
            float rust = smoothstep(0.7, 0.92, vnoise(vec2(dot(gWorld.xz, vec2(0.7, 0.7)) * 3.0, gWorld.y * 3.0), 0x4F04u)) * (0.3 + 0.6 * wear);
            alb = mix(alb, vec3(0.17, 0.07, 0.03), rust);
            alb = mix(alb, vec3(0.14, 0.12, 0.10), smoothstep(0.3, 0.9, n.y) * 0.4);   // soot settled on its top
            set = PBR_KIT_PAINT; grainK = 0.4; shin = 40.0; specK = 0.1;
        } else if (aux == 3u) {
            alb = vec3(0.40, 0.40, 0.38) * mix(0.8, 1.1, vnoise(gWorld.xz * 1.5 + gWorld.y * 2.0, 0x4F05u));
            float streak = smoothstep(0.62, 0.9, vnoise(vec2(dot(gWorld.xz, vec2(0.8, -0.6)) * 5.0, gWorld.y * 0.5), 0x4F06u));
            alb = mix(alb, vec3(0.24, 0.12, 0.05), streak * (0.25 + 0.4 * wear));          // rust weeping from its fittings
            alb = mix(alb, vec3(0.12, 0.14, 0.08), smoothstep(0.65, 0.9, vnoise(gWorld.xz * 4.0 + gWorld.y * 3.0, 0x4F07u)) * 0.5);   // lichen
            alb *= mix(0.7, 1.0, smoothstep(0.0, 0.4, h));
            set = PBR_CONCRETE; grainK = 0.7; shin = 8.0; specK = 0.03;
        } else if (aux == 4u) {
            // the staves in the lathe's uv (metres round, and up its profile: the side from the floor's radius, 1.8 m, on): their
            // joints every 0.14 m, the hoops (dark steel) closer at the foot where the water presses hardest (E2)
            float su = uv.x / 0.14, f = fract(su), w = fwidth(su), hy = uv.y - 1.80;
            alb = vec3(0.20, 0.17, 0.14) * mix(0.85, 1.12, hf(seed + uint(int(floor(su)) & 0xFFFF), 0x4F08u));
            alb *= mix(0.45, 1.0, smoothstep(0.0, 0.05 + w, f) * (1.0 - smoothstep(0.95 - w, 1.0, f)));
            alb = mix(alb, vec3(0.08, 0.06, 0.04), smoothstep(0.5, 0.9, vnoise(vec2(uv.x * 2.0, uv.y * 0.3), 0x4F09u)) * 0.5);   // the wet's streaks
            set = PBR_VENDOR_PLANKS; grainK = 0.6; upright = true; shin = 10.0; specK = 0.03;
            const float HOOP[7] = float[7](0.22, 0.55, 0.92, 1.35, 1.85, 2.45, 3.15);
            float hoop = 0.0, hw = 0.022 + fwidth(hy);
            for (int i = 0; i < 7; ++i) hoop = max(hoop, 1.0 - smoothstep(0.022, hw + 0.004, abs(hy - HOOP[i])));
            if (hy > 0.0 && hy < 3.6 && hoop > 0.0) {
                alb = mix(alb, vec3(0.05, 0.04, 0.035) * mix(0.8, 1.6, vnoise(vec2(uv.x * 3.0, hy * 9.0), 0x4F0Du)), hoop);   // rusted steel
                shin = mix(shin, 30.0, hoop); specK = mix(specK, 0.08, hoop); grainK *= 1.0 - hoop;
            }
        } else if (aux == 5u) {
            alb = vec3(0.60, 0.59, 0.55) * mix(0.92, 1.03, hf(seed, 0x4F0Au));
            alb = mix(alb, vec3(0.52, 0.48, 0.36), 0.4 * wear);                                  // yellowed
            alb *= mix(1.0, 0.7, smoothstep(0.55, 0.9, vnoise(vec2(dot(gWorld.xz, vec2(0.8, 0.6)) * 6.0, gWorld.y * 1.2), 0x4F0Bu)) * (0.3 + 0.6 * wear));
            shin = 30.0; specK = 0.07;
        } else if (aux == 6u) {
            // the fan in its recess (src/gen/pmodel_block.c m_r_ac_block: its middle HB_FAN_X, HB_FAN_Y on the recess's face, in
            // the module's metres, radius HB_FAN_R): three dark blades turning, the guard's four rings and four spokes over them
            // and its hub, in the casing's off-white
            vec2 fq = uv - vec2(-0.09, 0.2665);
            float r = length(fq) / 0.205, ang = atan(fq.y, fq.x), fw = max(fwidth(r), 1e-4);
            float blade = 0.5 + 0.5 * sin(3.0 * ang + 2.2 * r);
            alb = mix(vec3(0.012, 0.012, 0.014), vec3(0.05, 0.05, 0.055), smoothstep(0.55, 0.8, blade) * step(r, 0.96));
            float guard = 0.0;
            for (int i = 1; i <= 4; ++i) guard = max(guard, 1.0 - smoothstep(0.012, 0.012 + 1.5 * fw, abs(r - 0.25 * float(i) + 0.02)));
            float sp = abs(sin(2.0 * ang)) * r * 0.205;   // the spokes: distance from the two diagonals in metres
            guard = max(guard, (1.0 - smoothstep(0.0035, 0.0035 + 0.205 * 1.5 * fw, sp)) * step(r, 1.0));
            guard = max(guard, 1.0 - smoothstep(0.17, 0.17 + 1.5 * fw, r));   // the hub
            alb = mix(alb, vec3(0.50, 0.50, 0.47), guard);
            shin = mix(10.0, 30.0, guard); specK = mix(0.02, 0.07, guard);
        }
        else { alb = vec3(0.045, 0.04, 0.035) * mix(0.7, 1.2, vnoise(gWorld.xz * 3.0, 0x4F0Cu)); shin = 12.0; specK = 0.04; }
    }
    else                        { alb = H_DOOR[door % 12u]; set = PBR_KIT_PAINT; grainK = 0.5; shin = 30.0; specK = 0.1; }   // PMAT_HDOOR
    alb *= vary;
    float flake = 0.0;
    if (m == PMAT_HDOOR) {   // HM6d1: a door's or a shutter's paint, faded and flaking by upkeep
        alb = houseFade(alb, up, 1.0);
        vec3 bare;
        flake = housePaintFlake(q, h, up, seed, alb, bare);
        alb = mix(alb, bare, flake);
        shin = mix(shin, 8.0, flake); specK = mix(specK, 0.03, flake);
    }
    if (set >= 0 && pbrLoaded(set)) {
        vec2 gq = q;
        vec3 gT = T, gB = B;
        if (upright) { gq = vec2(q.y, -q.x); gT = B; gB = -T; }
        Grain g = pbrGrain(set, gq, dFdx(gq), dFdy(gq), gT, gB, n);
        alb *= mix(vec3(1.0), g.tint * g.ao, grainK);
        nn = normalize(mix(n, g.n, grainK));
        if (steelPlate) { shin = mix(90.0, 10.0, g.rough); specK = mix(0.45, 0.04, g.rough); }   // (HM7b1b: the spikes' steel and rust)
    }
    // the city's grime: in the module's corners and down what faces up, more on the stone and brick; more the less kept
    alb *= mix(0.75 - 0.1 * wear, 1.0, occ) * mix(0.85 - 0.1 * wear, 1.0, smoothstep(0.0, 1.2, h));
    alb *= mix(1.0, 0.75, wet);
    // (HM7b1b: the spikes' mortar soaks it up: darker, its sheen soft, never the glazed one)
    if (m == PMAT_HSPIKE && aux == 1u) { alb *= mix(1.0, 0.8, wet); shin = mix(shin, 18.0, wet); specK = mix(specK, 0.08, wet); }
    else { shin = mix(shin, 60.0, wet); specK = mix(specK, 0.3, wet); }
    vec3 diff = wallLighting(p, nn, V, shin, specK, h, spec);
    return alb * diff * ao + spec;
}
