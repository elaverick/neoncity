#ifndef OFFICE_LIGHT_GLSL
#define OFFICE_LIGHT_GLSL
/* The lights of the office floor being explored (explorable interiors EI4a; docs/explorable-interiors-target.md, "The
 * floor in the game"), for its shading (city/office.glsl) and its shadows (shadow_trace.comp).
 *
 * The floor's chunk record (src/render/chunks.c: chunks_set_office) points at a table of its own in the light buffer,
 * written by src/office/floor_light.c. Records of four words from its base:
 *   0   the plate's origin x, z (chunk-local), the slab's height (world Y), the ceiling over it (m; the tiles', where it is suspended)
 *   1   the plate's x axis and its z axis in the world, x and z of each
 *   2   cells a metre, how far this floor's own lights are on, the plate's size a, b (m)
 *   3   cells across, cells deep, where the cells' words start, where the cells' bounce does (records from the base)
 *   4   the corners' cut (m), the faces that are black glass (a bit each) | its glass's tint << 8, the floor's hash, the
 *       windows' sill over the slab (m)
 *   5   its screens' colour, the windows' head (m)
 *   6   where it is two storeys high (EI9c), how far up the upper one begins (else 0), and the head of the lower one's windows (m): officeWindows
 *   then the cells' words, four to a record: first light << 12 | how many; a record a cell of what comes back off the
 *   floor's surfaces there (rgb) and how much of the window a level surface sees (w); and each cell's lights:
 *   xyz (chunk-local), w: OL_* | facing << 3 (4096ths of a turn from +x towards +z) | length << 15 (1/16 m) |
 *   temperature << 23 | lumens << 25 (eighths of a power of two)
 *
 * They are photometric (docs/interior-impostors.md, section 16): lumens over what emits, as Lambert's law gives it, on the
 * bakes' scale, so a desk is lit here as its impostor shows it. A strip's light on a surface is its integral along the
 * strip, exact for one that is all above the surface. */

const uint OL_PENDANT = 0u, OL_PANEL = 1u, OL_LAMP = 2u, OL_ORB = 3u, OL_COVE_UP = 4u, OL_COVE = 5u, OL_STRIP = 6u, OL_SCREEN = 7u;   // src/office/floor_build.h
// how far each kind is followed (m; src/office/floor_light.c REACH): past it its light is in the bounce
const float OL_REACH[8] = float[8](9.5, 8.5, 4.0, 7.0, 6.0, 6.0, 2.2, 3.0);
const float OFFICE_LUX = 0.375 * 0.01 / 3.14159265;   // a lux in the engine's irradiance, as the bakes are shown (BAKE_SCALE, BAKE_NIT)
const float OFFICE_UP = 0.4;                          // a pendant's light upwards, of what it sheds down (kit.c pendantUp)

uint  olKind(uint w)   { return w & 7u; }
vec3  olOut(uint w)    { float a = float((w >> 3) & 4095u) * (6.2831853 / 4096.0); return vec3(cos(a), 0.0, sin(a)); }
vec3  olAlong(uint w)  { vec3 o = olOut(w); return vec3(-o.z, 0.0, o.x); }
float olLen(uint w)    { return float((w >> 15) & 255u) * 0.0625; }
float olLumens(uint w) { return exp2(float(w >> 25) * 0.125); }
bool  olLine(uint k)   { return k != OL_LAMP && k != OL_ORB && k != OL_SCREEN; }
uint  olId(uvec4 r)    { uint h = r.x * 73856093u ^ r.y * 19349663u ^ r.z * 83492791u ^ r.w * 2654435761u; return clamp((h ^ (h >> 16)) & 0xFFFFu, 1u, CEIL_ID - 1u); }

struct OfficeTable { vec4 at, axes, size, more; ivec4 cells; vec3 screens; uint hash, flags; float sill, head; vec2 storey; };
OfficeTable officeTable(int base) {
    OfficeTable t;
    t.at = uintBitsToFloat(lightRec[base]);
    t.axes = uintBitsToFloat(lightRec[base + 1]);
    t.size = uintBitsToFloat(lightRec[base + 2]);
    t.cells = ivec4(lightRec[base + 3]);
    t.more = uintBitsToFloat(lightRec[base + 4]);
    t.screens = uintBitsToFloat(lightRec[base + 5].xyz);
    t.hash = lightRec[base + 4].z;
    t.flags = lightRec[base + 4].y;
    t.sill = t.more.w;
    t.head = uintBitsToFloat(lightRec[base + 5].w);
    t.storey = uintBitsToFloat(lightRec[base + 6].xy);
    return t;
}
// p (chunk-local) on the plate: metres along its x and z, and over its slab (y)
vec3 officePlate(OfficeTable t, vec3 p) {
    vec2 q = p.xz - t.at.xy;
    return vec3(dot(q, t.axes.xy), p.y - t.at.z, dot(q, t.axes.zw));
}
void officeCell(int base, OfficeTable t, vec3 plate, out int first, out int count) {
    ivec2 c = clamp(ivec2(floor(plate.xz * t.size.x)), ivec2(0), t.cells.xy - 1);
    int i = c.y * t.cells.x + c.x;
    uint w = lightRec[base + t.cells.z + (i >> 2)][i & 3];
    first = base + int(w >> 12); count = int(w & 4095u);
}
// The bounce (rgb) and the window's share (w) here, between the cells' middles.
vec4 officeBounce(int base, OfficeTable t, vec3 plate) {
    vec2 q = clamp(plate.xz * t.size.x - 0.5, vec2(0.0), vec2(t.cells.xy - 1));
    ivec2 a = ivec2(q), b = min(a + 1, t.cells.xy - 1);
    vec2 f = fract(q);
    int o = base + t.cells.w;
    vec4 u = mix(uintBitsToFloat(lightRec[o + a.y * t.cells.x + a.x]), uintBitsToFloat(lightRec[o + a.y * t.cells.x + b.x]), f.x);
    vec4 v = mix(uintBitsToFloat(lightRec[o + b.y * t.cells.x + a.x]), uintBitsToFloat(lightRec[o + b.y * t.cells.x + b.x]), f.x);
    return mix(u, v, f.y);
}
// The building's glass, by its facade's cladding (shadeFacade's tints): clear, blue, grey, bronze.
const vec3 OFFICE_TINTED[4] = vec3[4](vec3(0.87, 0.89, 0.86), vec3(0.72, 0.79, 0.86), vec3(0.58, 0.59, 0.60), vec3(0.86, 0.74, 0.58));
vec3 officeWindow(OfficeTable t) { return OFFICE_TINTED[(t.flags >> 8) & 3u]; }
/* How far a ray from the plate's point q along d (the world's; turned here) runs to the glass, and whether that glass is
 * the core's black. */
float officeToGlass(OfficeTable t, vec3 q, vec3 dir, out bool black) {
    vec2 o = q.xz, d = vec2(dot(dir.xz, t.axes.xy), dot(dir.xz, t.axes.zw));
    d = mix(d, vec2(1e-5), lessThan(abs(d), vec2(1e-5)));
    vec2 f = max(-o / d, (t.size.zw - o) / d);
    float s = min(f.x, f.y), cut = t.more.x;
    int face = f.x < f.y ? (d.x > 0.0 ? 1 : 3) : (d.y > 0.0 ? 2 : 0);
    if (cut > 0.0)
        for (int i = 0; i < 4; ++i) {
            vec2 e = vec2((i & 1) != 0 ? t.size.z - o.x : o.x, (i & 2) != 0 ? t.size.w - o.y : o.y);
            float g = ((i & 1) != 0 ? -d.x : d.x) + ((i & 2) != 0 ? -d.y : d.y), c = g < -1e-5 ? max((cut - e.x - e.y) / g, 0.0) : 1e9;
            s = min(s, c);
        }
    black = ((t.flags >> uint(face)) & 1u) != 0u;
    return s;
}

/* ---- the panes the light goes through (EI4b, EI7b): the building's own glass and the blinds before it ---- */
const uint OPANE_WINDOW = 0x80u, OPANE_BLIND = 0x40u;   // src/office/floor_build.h; a window's low bits are its tint (OFFICE_TINTED)
// A pane's faces, at an angle: a meeting room's glass, and each of a window's two panes.
float paneMirror(float ndv, float head) { return head + (0.75 - head) * pow(1.0 - clamp(ndv, 0.0, 1.0), 5.0); }
/* A window's, both panes: the outer one's comes back through the tint twice. Head on it is WINDOW_MIRROR, less than plain glass's
 * 0.13 (the user, 2026-12-26: the room mirrored was too strong): the panes have a light coating against it. */
const float WINDOW_MIRROR = 0.10;
vec3 windowMirror(float ndv, vec3 tint) { return paneMirror(ndv, WINDOW_MIRROR) * 0.5 * (1.0 + tint * tint); }
const float WINDOW_DIRT = 0.04;     // the years' dirt on a window (windowPane), on the whole
const float WINDOW_FILM = 0.20;     // what the dark film up some windows lets by
const vec3  BLIND_ALBEDO = vec3(0.35, 0.33, 0.30);   // a blind's slats, as the bakes have them (tools/interior_bake/floor.c)
/* What such a pane lets by, of light along the unit d: the share, before a window's tint and mirror (paneGlass). look: src/render/
 * kit_gpu.c kit_pane_look; up: how far up it, 0..1; n: its normal. A blind's is how much of the view its slats leave open, as blindAt
 * lays them (assets/materials/blind.json: 33 mm either way of their middles, 55 apart). */
float panePasses(uint part, uint look, float up, vec3 d, vec3 n) {
    float x = float(look) / 255.0;
    if ((part & OPANE_WINDOW) != 0u) return up < x ? WINDOW_FILM : 1.0;
    float into = dot(d, n), slope = d.y / (abs(into) < 0.05 ? (into < 0.0 ? -0.05 : 0.05) : into), tilt = mix(0.25, 1.0, x);
    return 1.0 - min(1.2 * abs(cos(tilt) + slope * sin(tilt)), 1.0);
}
vec3 paneGlass(uint part, vec3 d, vec3 n) {
    vec3 tint = OFFICE_TINTED[part & 3u];
    return tint * (1.0 - windowMirror(abs(dot(d, n)), tint)) * (1.0 - WINDOW_DIRT);
}

/* The one light from outside with a direction and an edge (EI7b): the sun where the cities' cloud over the floor is thin or below it, or the
 * moon (all else of the day, the deck's bright side too, is in the outside cube, which the probes' rays read). light: on a surface
 * square on to it, outside the glass. */
struct OfficeSun { vec3 dir, light; float cone; };
OfficeSun officeSun(float cover) {
    vec3 by = (1.0 - cover) * deckLight(cover), sun = SUN_LAND * by, moon = MOON_LAND * by;
    bool day = luma(sun) >= luma(moon);
    return OfficeSun(day ? SUN_DIR : MOON_DIR, day ? sun : moon, day ? SUN_RADIUS : MOON_RADIUS);
}
bool officeSunny(OfficeSun s) { return luma(s.light) > LIGHT_NEGLIGIBLE; }
/* The way to look at the outside cube in for d: beside the sun and the moon, whose discs it has too, or officeSun's light counts twice. */
vec3 besideDisc(vec3 d, vec3 s) {
    const float R = 0.02;   // rad: a disc, and the cube's texel or two that it is spread over
    float c = dot(d, s);
    if (c < cos(R)) return d;
    vec3 q = d - s * c;
    if (dot(q, q) < 1e-10) q = cross(s, abs(s.y) < 0.9 ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0));
    return s * cos(R) + normalize(q) * sin(R);
}
vec3 besideSun(vec3 d) { return besideDisc(besideDisc(d, MOON_DIR), SUN_DIR); }
// The foot and the head of the windows y m up, or of those in the storey that is in.
vec2 officeWindows(OfficeTable t, float y) {
    return t.storey.x <= 0.0 ? vec2(t.sill, t.head) : y > t.storey.x ? vec2(t.storey.x + t.sill, t.head) : vec2(t.sill, t.storey.y);
}
// Does the ray from the plate's point q along d leave by a window, and how far off (m)?
bool officeWay(OfficeTable t, vec3 q, vec3 d, out float g) {
    bool black;
    g = officeToGlass(t, q, d, black);
    float y = q.y + d.y * g;
    vec2 w = officeWindows(t, y);
    return !black && y > w.x + 0.04 && y < w.y - 0.04;
}

/* The light of a strip 2h long on a surface at the origin facing n: its middle at c, along U, each metre of it giving
 * `per` lumens the way Nl faces (square to U), as Lambert's law has it. What it sums is per / pi (r.n)(-r.Nl) / r^4 ds.
 * soft: added to the distance's square (a wide panel, a strip's own thickness). */
float olStrip(vec3 c, vec3 U, float h, vec3 n, vec3 Nl, float soft) {
    float s0 = -dot(c, U);
    vec3 w = c + U * s0;
    float d2 = dot(w, w) + soft, d = sqrt(d2), a = -h - s0, b = h - s0, ra = d2 + a * a, rb = d2 + b * b;
    float i1 = 0.5 / d2 * (b / rb - a / ra + (atan(b / d) - atan(a / d)) / d);
    float i2 = 0.5 * (1.0 / ra - 1.0 / rb);
    return max(-dot(w, Nl), 0.0) * max(dot(w, n) * i1 + dot(U, n) * i2, 0.0) * (1.0 / 3.14159265);
}

/* Light record r's irradiance on a surface at p (chunk-local) facing n, in the engine's units, before its colour, the
 * floor's own dimming and its shadow. */
float olIrradiance(uvec4 r, vec3 p, vec3 n) {
    uint k = olKind(r.w);
    vec3 c = uintBitsToFloat(r.xyz) - p;
    float R = OL_REACH[k], h = 0.5 * olLen(r.w), lm = olLumens(r.w), e;
    const vec3 Y = vec3(0.0, 1.0, 0.0);
    float far_ = length(c) - h;
    if (far_ > R) return 0.0;
    if (olLine(k)) {
        vec3 U = olAlong(r.w);
        float per = lm / max(2.0 * h, 0.05);
        if (k == OL_PENDANT)     e = olStrip(c, U, h, n, -Y, 0.003) + OFFICE_UP * olStrip(c + Y * 0.06, U, h, n, Y, 0.003);
        else if (k == OL_PANEL)  e = olStrip(c, U, h, n, -Y, 0.12);
        else if (k == OL_STRIP)  e = olStrip(c, U, h, n, -Y, 0.001);
        else if (k == OL_COVE_UP) e = olStrip(c, U, h, n, Y, 0.002);
        else {   // a bar 2 cm square on a wall: r is just off its front; its top and underside are as far off the wall as their middles, which is all that lights the wall itself
            vec3 o = olOut(r.w), m = c - o * 0.013;
            e = olStrip(c, U, h, n, o, 0.002) + olStrip(m - Y * 0.01, U, h, n, -Y, 0.002) + olStrip(m + Y * 0.01, U, h, n, Y, 0.002);
        }
        e *= per;
    } else {
        float d2 = dot(c, c), d = sqrt(d2), ndl = max(dot(c, n), 0.0) / max(d, 1e-4);
        if (k == OL_LAMP)     e = lm / 3.14159265 * ndl * max(c.y / max(d, 1e-4), 0.0) / (d2 + 0.006);
        else if (k == OL_ORB) e = lm / 12.5663706 * ndl / max(d2, 0.02);
        else                  e = lm / 3.14159265 * ndl * max(-dot(c, olOut(r.w)) / max(d, 1e-4), 0.0) / (d2 + 0.03);
    }
    return e * OFFICE_LUX * smoothstep(R, 0.7 * R, far_);
}

/* The point of a light that a ray along R from p passes nearest, for its highlight; and how much it would light a surface
 * square on to it from there, all of it at that point. */
vec3 olToward(uvec4 r, vec3 p, vec3 R, out float e) {
    uint k = olKind(r.w);
    vec3 c = uintBitsToFloat(r.xyz) - p;
    if (olLine(k)) {
        vec3 U = olAlong(r.w);
        float h = 0.5 * olLen(r.w), ru = dot(R, U);
        float s = (dot(c, R) * ru - dot(c, U)) / max(1.0 - ru * ru, 1e-3);
        c += U * clamp(s, -h, h);
    }
    float d2 = max(dot(c, c), 0.01), d = sqrt(d2);
    vec3 l = c / d;
    float lobe = k == OL_ORB ? 0.25 : k == OL_SCREEN ? max(-dot(l, olOut(r.w)), 0.0) : k == OL_COVE_UP ? max(-l.y, 0.0)
               : k == OL_COVE ? max(-dot(l, olOut(r.w)), 0.0) + abs(l.y) : k == OL_PENDANT ? max(l.y, OFFICE_UP * max(-l.y, 0.0)) : max(l.y, 0.0);
    e = olLumens(r.w) / 3.14159265 * lobe / d2 * OFFICE_LUX * smoothstep(OL_REACH[k], 0.7 * OL_REACH[k], d);
    return l;
}

/* A point of the light for a shadow ray from p, from xi: along a strip so that each takes the same angle as seen from p, on
 * the side of a lamp's body that p is; size: how wide the light is from here, for its penumbra. */
vec3 olPoint(uvec4 r, vec3 xi, vec3 p, out float size) {
    uint k = olKind(r.w);
    vec3 lp = uintBitsToFloat(r.xyz);
    if (olLine(k)) {
        vec3 U = olAlong(r.w), c = lp - p, o = olOut(r.w);
        if (k == OL_PENDANT && p.y > lp.y) lp.y += 0.065;
        float h = 0.5 * olLen(r.w), s0 = -dot(c, U), d = max(length(c + U * s0), 0.05);
        float s = s0 + d * tan(mix(atan((-h - s0) / d), atan((h - s0) / d), xi.x)), w = k == OL_PANEL ? 0.55 : 0.0;
        size = min(2.0 * h, 2.0 * d);
        return lp + U * clamp(s, -h, h) + o * ((xi.y * 2.0 - 1.0) * w);
    }
    if (k == OL_LAMP) { size = 0.14; return lp + vec3(xi.x - 0.5, 0.0, xi.y - 0.5) * 0.12; }
    if (k == OL_ORB) {
        size = 0.3;
        float a = 6.2831853 * xi.x, y = xi.y * 2.0 - 1.0;
        return lp + vec3(cos(a) * sqrt(1.0 - y * y), y, sin(a) * sqrt(1.0 - y * y)) * 0.15;
    }
    size = 0.2;
    return lp + olAlong(r.w) * ((xi.x - 0.5) * 0.17) + vec3(0.0, (xi.y - 0.5) * 0.12, 0.0);
}
#endif
