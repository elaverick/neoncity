// Shared by shaders/city/impostors.glsl and shaders/impostor_demand.frag: the interior modules' table, and which module a floor shows.

#define INTERIOR_MAX_MODULES 240 // src/render/interior_def.h
#define INTERIOR_TABLE_SIZE  250 // ... and a place for each near tier resident
#define INTERIOR_CHANNELS    8   // lint, albedo, depth, flags, ext, and lint in the light states that aren't the module's own
#define INTERIOR_BAY_POOL    256
#define INTERIOR_MAX_NAMES   80
#define INTERIOR_TILE_SLOTS  16
#define INTERIOR_MAX_PIECES  112

#define OT_TYPES_ONLY
#include "tile_rules.h"          // src/office: which tile lies where on a floor
#undef OT_TYPES_ONLY

struct ImpModule {   // InteriorGPU (src/render/interiors.h)
    vec4  grid;      // the texel grid's origin x, y (m); texels a metre; 1 if it wraps in x
    ivec4 dim;       // texels across, up; K; the module type (0 through, 1 core, 2 corner, 3 a side of a tile)
    ivec4 views;     // the view grid's nodes across, up; its kind (IMP_GRID_*); 1 if the last slot holds the last surface
    vec4  range;     // ImpViews.range
    vec4  size;      // W, H, D; the ceiling (m)
    vec4  march;     // steps at most, texels a step, bisections, a guessing view's weight
    vec4  bays;      // bays, their width (m), the bake scale, an off-grid view's weight
    vec4  tier;      // x this module's near tier's place in the table (-1: not resident), y how far it has faded in; z where a tile's side's plane is in the tile; w what ext's 1 means
    ivec4 light;     // x where its bays start in impBay; y the channel with its light in each state, 4 bits a state (15: it is dark); z its own state; w 1 if the engine finishes its floor and ceiling (city/finish.glsl)
};
struct ImpBay {      // a bay's mean radiance through the glass
    vec4 lint[3];    // rgb in each state with lights on, before the bake scale
    vec4 ext;        // under the exterior bases: street, neon, sky, screens
};
layout(set = 0, binding = 11) uniform Interiors {
    vec4      info;  // x modules loaded, y the share of eligible floors drawn with them, z how near (m) colour is filtered, w how near (m) the near tier is whole
    uvec4     pick[16];    // by the plate's depth in whole metres (4 to a vec4): a bit per module that suits it
    uvec4     states;      // the modules baked in each light state, a bit each: after hours, late shift, cleaners, screens
    uvec4     tiles;       // x the ring classes whose floors are drawn from tiles, a bit each; then one for the uneven corners, one for the open stretches and one for each class's round corners
    vec4      tileRoom;    // x a tile's floor to floor, y its ceiling (m); z above 0: every tiled floor is lit, in state z - 1 (NEONCITY_OFFICE_STATE)
    vec4      windows;     // real windows (impostorSeesOut): x how far (m) they reach, 0 for none; y where they start to fade
    ImpModule impMod[INTERIOR_TABLE_SIZE];
    ivec4     tileSlot[INTERIOR_TILE_SLOTS];   // the rules' slots, first and count, two to a place
    ivec4     tileSide[INTERIOR_MAX_NAMES];    // by a tile's place in the catalogue: its front, left, right and back in impMod (-1: none)
    vec4      tileGrid[INTERIOR_MAX_NAMES];   // likewise, the grid a suspended ceiling's tiles lie in over it: a line's x and how far to the next, and so along z (m)
    OtPiece   tilePiece[INTERIOR_MAX_PIECES];
    ImpBay    impBay[INTERIOR_BAY_POOL];
} interiors;

int otSlotFirst(int s) { return interiors.tileSlot[s >> 1][(s & 1) * 2]; }
int otSlotCount(int s) { return interiors.tileSlot[s >> 1][(s & 1) * 2 + 1]; }
OtPiece otPiece(int i) { return interiors.tilePiece[i]; }
#include "tile_rules.h"

/* A facade's plate, from what its vertices carry (src/city/mesh_building.c: plate_code): prev and own hold the widths,
 * code is nrm.w's byte. */
bool plateTiled(uint code) { return (code & 128u) != 0u; }
OtFace plateFace(uint own, uint next, uint prev, uint code, uint extra, uint corners, int k, float u) {
    return otSite(int((255u - code) & 63u), int(extra), int(own), int(next), int(prev), (corners & 12u) == 12u, ((255u - code) & 64u) != 0u, k, int(u * 256.0));
}
/* prmW: vParams.w, with a facade's extra over its own 8 bits (city.vert); u: metres along it */
OtFace plateFace(uint pack, uint aux, uint prmW, float u) {
    return plateFace(pack & 4095u, (pack >> 12) & 4095u, aux & 4095u, pack >> 24, prmW >> 8, (aux >> 24) & 15u, int((aux >> 12) & 63u), u);
}
/* Its depth behind the facade, half metres (0: no open-plan floors). */
uint plateDepth(uint code, OtFace f) {
    if (!plateTiled(code)) return code;
    return uint(min((f.diag != 0 ? min(f.a16, f.b16) : (f.face & 1) == 0 ? f.b16 : f.a16) + 4, 127 * 8) >> 3);
}

/* The plan of a tower section's floors, whether or not they are drawn from tiles yet (tilesDrawn). False for none. */
bool facadePlan(uint seed, int section, uint code, OtFace f, out OtPlate p) {
    p.cls = -1; p.wall = 0;
    if (!plateTiled(code)) return false;
    p = otPlanAt(seed, section, f);
    return p.cls >= 0;
}

/* Are they, every ring round the core? */
bool tilesDrawn(OtPlate p) {
    uint need = 0u;
    for (int g = 0; g < 4; ++g) need |= 1u << otClass(p, g);
    if (need == 5u) need |= 1u << OT_CLASSES;   // a deep side beside a shallow one: the uneven corners too
    if (p.tBays > 0) need |= 2u << OT_CLASSES;
    if (p.round_ != 0 || (p.cls == 2 && p.cut16 > otClear16(2))) need |= 4u << (OT_CLASSES + p.cls);
    return (interiors.tiles.x & need) == need;
}

/* The side of a tile a face looks into it by, its place in impMod. */
int tileSideSeen(OtTile t) {
    ivec4 s = interiors.tileSide[otPiece(t.piece).module];
    return t.seen == OT_SEEN_SIDE ? s.y : t.seen == OT_SEEN_BACK ? s.w : s.x;
}

/* The light state of a tiled floor, by the hour: as impostorModule draws its own. */
int tiledFloorState(OtPlate p, int floorIdx) {
    if (interiors.tileRoom.z > 0.0) return int(interiors.tileRoom.z) - 1;
    uvec3 c = uvec3(officeStates() * 16777216.0);
    return otState(p, floorIdx, c.x, c.y, c.z);
}

/* The width of a facade's bays: the building's own, stretched so whole ones fill the face (shadeFacade). */
float facadeBayW(uint seed, bool fine, float faceW) {
    uint sh = styleHash(seed);
    float w = fine ? 1.6 + 0.8 * hf(sh, 4u) : 2.4 + 2.6 * hf(sh, 4u);
    return faceW / max(1.0, floor(faceW / w + 0.5));
}

/* Is the glass black at u along a plate's face (from where it would start were its corner square), the core standing against
 * it? By whole bays of the facade's own, so no pane is half a room's; but a part of a building that is no rectangle doesn't know its facades'. */
bool coreGlassAt(OtPlate p, int face, float u, uint seed, bool fine) {
    if (!otWall(p, face)) return false;
    if (p.party != 0 || p.pf >= 0) {
        OtRun s = otRun(p, face);
        return u > float(s.from) / 256.0 && u < float(s.to) / 256.0;
    }
    float cut = float(p.cut16) / 16.0, faceW = float(otLen16(p, face)) / 16.0 - 2.0 * cut, w = facadeBayW(seed, fine, faceW);
    OtRun r = otRun(p, face);
    float b = floor(clamp(u - cut, 0.0, faceW - 1e-3) / w) * w + cut;
    return b + w > float(r.from) / 256.0 + 0.3 && b < float(r.to) / 256.0 - 0.3;
}
/* ... at u along the facade f itself, a cut corner's between two such faces too. On any floor of the section, so it needs
 * no more of the plan than its shape. */
bool coreGlass(uint seed, int section, uint code, OtFace f, float u, bool fine) {
    if (!plateTiled(code) || f.core < OT_CORE_FACE * 4 || f.round_ != 0) return false;
    OtPlate p = otShapeAt(seed, section, f);
    if (p.cls < 0) return false;
    if (f.diag != 0) return otWall(p, f.face) && otWall(p, f.face + 1);
    if (!otWall(p, f.face)) return false;
    OtRun r = otRun(p, f.face);
    float off = float(p.cut16 + f.off16) / 16.0, faceW = float(f.own16) / 16.0, w = facadeBayW(seed, fine, faceW);
    float b = floor(clamp(u, 0.0, faceW - 1e-3) / w) * w + off;
    return b + w > float(r.from) / 256.0 + 0.3 && b < float(r.to) / 256.0 - 0.3;
}

/* What the stretch of facade floor floorIdx is seen through is (aux: src/core/facade_band.h): is the floor a louvred plant floor; has it offices? */
bool plantFloorAt(uint aux, float floorIdx) {
    uint code = aux >> 28;
    return code >= BAND_CHANGE ? code == BAND_PLANT : code > 0u && floorIdx > 0.0 && int(floorIdx) % (6 + 3 * int(code)) == 5 + 3 * int(code);
}
bool officesAt(uint aux, float floorIdx) { return aux >> 28 != BAND_CHANGE && floorIdx >= 0.0 && !plantFloorAt(aux, floorIdx); }

/* Is this floor one of the share drawn with impostors, if it has offices? The same on every face. */
bool impostorFloor(uint seed, int section, int floorIdx) {
    return int(interiors.info.x) > 0 && hfloat(hash3i(seed ^ 0x1A7Eu, section, floorIdx, 0)) < interiors.info.y;
}

/* A tiled floor's hash, which its lights and screens go by (facade.glsl): the same from every face. */
uint tiledFloorHash(uint seed, int section, int floorIdx) { return hash3i(seed ^ 0xF100u, floorIdx, 64, section); }

/* A ray through a facade as the plan of its plate has it, in the frame of plate face f.face: xy along the face and in, from
 * where the face would start were its corner square; zw the direction, for d in the facade's own frame. */
vec4 plateRay(OtFace f, float u, vec2 d) {
    if (f.round_ != 0) {   // a side of a drum, turned from the flat one by so many of its steps
        float h = float(f.a16) / 32.0, step_ = 6.2831853 / float(f.round_), a = step_ * float(f.diag), along = u - float(f.own16) / 32.0;
        vec2 e = vec2(cos(a), sin(a)), n = vec2(-e.y, e.x);
        return vec4(vec2(h) - n * h + e * along, e * d.x + n * d.y);
    }
    float cut = float(f.cut16) / 16.0;
    if (f.diag == 0) return vec4(u + cut + float(f.off16) / 16.0, 0.0, d);
    const float S = 0.70710678;   // the cut's own face runs from the end of face f.face to the start of the next
    float len = float((f.face & 1) == 0 ? f.a16 : f.b16) / 16.0, at = min(u * S, cut);
    return vec4(len - cut + at, at, S * (d.x - d.y), S * (d.x + d.y));
}

/* How far a ray inside a drum goes before its glass (as any of the plate's four faces has it: they are alike). */
float drumExit(OtPlate p, vec2 q, vec2 v) {
    float h = float(p.a16) / 32.0, t = 1e9, step_ = 6.2831853 / float(p.round_);
    vec2 n = vec2(0.0, 1.0), turn = vec2(cos(step_), sin(step_));
    q -= h;
    for (int i = 0; i < p.round_; ++i) {
        float s = dot(v, n);
        if (s < -1e-6) t = min(t, max(-(h + dot(q, n)) / s, 0.0));
        n = vec2(n.x * turn.x - n.y * turn.y, n.x * turn.y + n.y * turn.x);
    }
    return t;
}

/* Where a ray in the plan (plateRay) leaves a tiled floor, metres along it; false if the core is in its way, or the glass
 * there is black. */
bool plateSeesOut(OtPlate p, int floorIdx, int face, vec4 ray, uint seed, bool fine, out float t) {
    vec2 size = vec2(otLen16(p, face), otLen16(p, face + 1)) / 16.0, v = ray.zw;
    v = mix(v, vec2(1e-5), lessThan(abs(v), vec2(1e-5)));
    vec2 inv = 1.0 / v, far_ = max(-ray.xy * inv, (size - ray.xy) * inv);
    t = min(far_.x, far_.y);
    int cutAt = -1;
    if (p.round_ != 0) t = min(t, drumExit(p, ray.xy, ray.zw));
    if (p.cut16 > 0) {   // out by a cut corner
        float cut = float(p.cut16) / 16.0;
        for (int i = 0; i < 4; ++i) {
            vec2 q = vec2((i & 1) != 0 ? size.x - ray.x : ray.x, (i & 2) != 0 ? size.y - ray.y : ray.y);
            float s = ((i & 1) != 0 ? -v.x : v.x) + ((i & 2) != 0 ? -v.y : v.y), c = s < -1e-5 ? max((cut - q.x - q.y) / s, 0.0) : 1e9;
            if (c < t) { t = c; cutAt = i; }
        }
    }
    vec2 near_ = vec2(otIn16(p, face + 3), otIn16(p, face)) / 16.0, back = vec2(otIn16(p, face + 1), otIn16(p, face + 2)) / 16.0;
    vec2 a = (near_ - ray.xy) * inv, b = (size - back - ray.xy) * inv, lo = min(a, b), hi = max(a, b);
    if (max(lo.x, lo.y) < min(min(hi.x, hi.y), t)) {
        if (!otOpen(p, floorIdx)) return false;
        // it crosses the middle: only by the open stretch, the whole way across
        OtRun s = otOpenRun(p);
        vec2 e = vec2(s.from, s.to) / 256.0;
        bool along = ((face - p.longf) & 1) == 0;        // the stretch runs along x here, else along y
        if (((face - p.longf) & 3) >= 2) e = vec2(along ? size.x : size.y) - e.yx;   // and back
        float t0 = max(max(lo.x, lo.y), 0.0), t1 = min(min(hi.x, hi.y), t);
        vec2 at = along ? ray.x + v.x * vec2(t0, t1) : ray.y + v.y * vec2(t0, t1);
        return min(at.x, at.y) > e.x && max(at.x, at.y) < e.y;
    }
    if (p.wall == 0 && p.party == 0 && p.pf < 0) return true;
    if (cutAt >= 0) return !(otWall(p, (cutAt & 2) != 0 ? face + 2 : face) && otWall(p, (cutAt & 1) != 0 ? face + 1 : face + 3));
    vec2 at = ray.xy + v * t;
    int g = far_.x <= far_.y ? (v.x > 0.0 ? face + 1 : face + 3) : v.y > 0.0 ? face + 2 : face, turn = (g - face) & 3;
    float run = turn == 0 ? at.x : turn == 1 ? at.y : turn == 2 ? size.x - at.x : size.y - at.y;
    return !otPartyAt(p, g & 3, run * 16.0) && !coreGlassAt(p, g & 3, run, seed, fine);
}

/* The module a floor not made of tiles shows behind a face with this plate (half metres), or -1. A share of the floors
 * are open plan, the same on every face. Each takes a module that suits the plate behind the face
 * (pick), in the floor's light state where one does. */
int impostorModule(uint seed, int section, int floorIdx, uint plate) {
    if (!impostorFloor(seed, section, floorIdx)) return -1;
    uint h = hash3i(seed ^ 0x1A7Eu, section, floorIdx, 0);
    int metres = clamp(int(plate >> 1u), 0, 63);
    uint mask = interiors.pick[metres >> 2][metres & 3];
    if (mask == 0u) return -1;
    // the floor's light state, if a module for this plate has it: by the hour (officeStates), mostly after hours by night
    float s = hf(h, 2u);
    vec3 cut = officeStates();
    uint inState = mask & interiors.states[s < cut.x ? 0 : s < cut.y ? 1 : s < cut.z ? 2 : 3];
    if (inState != 0u) mask = inState;
    for (int k = int(hf(h, 1u) * float(bitCount(mask))); k > 0; --k) mask &= mask - 1u;
    return findLSB(mask);
}

/* Is this point of a facade in the band left out (frame.office: its floor, and over 16 bits how many storeys more), what is behind it being
 * drawn itself? vAbs: height over the building's base. */
bool officeBand(uint seed, uvec4 prm, float vAbs) {
    if (frame.office.w == 0u || seed != frame.office.x || prm.y != frame.office.y) return false;
    float groundH = facadeGroundH(seed) * (((prm.z >> 1) & 3u) == 2u ? 2.0 : 1.0);
    float k = floor((vAbs - SIDEWALK_HEIGHT - groundH) / facadeFloorH(seed)) - float(frame.office.z & 0xFFFFu);
    return k >= 0.0 && k <= float(frame.office.z >> 16);
}

/* EI9d: is this tower's change of lifts drawn itself behind its windows (src/app/office_floor.c: change_views_frame)? */
bool changeDrawn(uint seed, uint section) {
    for (int i = 0; i < int(frame.changeInfo.x); ++i) {
        uvec4 e = frame.changes[i >> 1];
        if (((i & 1) != 0 ? e.zw : e.xy) == uvec2(seed, section)) return true;
    }
    return false;
}

/* Can a ray through this point of a facade leave its open-plan floor by the far glass or the building's
 * side before it meets a slab? If so the glass is a real window (docs/interior-impostors.md, section 21):
 * the prepass leaves it out, and the scene pass covers only some of its samples, so the city behind shows
 * through. The prepass and shadeFacade must agree, or a covered sample has nothing behind it: this is
 * their one test. The scene asks with a margin (m) that the prepass doesn't, so it never goes further.
 * Whatever stands in the way on the floor is found later, by the march: then the sample is simply covered.
 * rel: the eye's ray to here. u: metres along the face. vAbs: height over the building's base. */
bool impostorSeesOut(uint seed, uvec4 prm, uint aux, uint pack, vec3 rel, vec3 n, float u, float vAbs, float margin) {
    uint code = pack >> 24, groundMode = (prm.z >> 1) & 3u;
    int type = int((prm.z >> 3) & 3u);
    float dist = length(rel);
    bool change = aux >> 28 == BAND_CHANGE;   // (EI9d: its windows are all real ones, whatever stands behind them)
    if (code == 0u || dist >= (change ? frame.changeInfo.y : interiors.windows.x) || (type != 1 && type != 2)) return false;
    if (change && !changeDrawn(seed, prm.y)) return false;
    float floorH = facadeFloorH(seed), groundH = facadeGroundH(seed) * (groundMode == 2u ? 2.0 : 1.0);
    float relV = vAbs - SIDEWALK_HEIGHT - groundH, floorIdx = floor(relV / floorH), fv = relV / floorH - floorIdx;
    if (!change && (!officesAt(aux, floorIdx) || !impostorFloor(seed, int(prm.y), int(floorIdx)))) return false;
    // inside this bay's window (as shadeFacade lays them out)
    uint sh = styleHash(seed);
    bool fine = (prm.z & 64u) != 0u;
    float faceW = float(pack & 4095u) / 16.0, bayW = facadeBayW(seed, fine, faceW);
    float winW = type == 1 ? 0.94 : 1.0, winH = type == 1 ? 0.86 : mix(0.4, 0.55, hf(sh, 9u));
    float fu = fract(u / bayW), sill = (1.0 - winH) * 0.42;
    if (abs(fu - 0.5) > winW * 0.5 || fv < sill || fv > sill + winH) return false;
    // where a ray going this way leaves, in the face's metres, and what height it's at by then
    vec3 T = vec3(n.z, 0.0, -n.x), w = rel / max(dist, 1e-4);
    vec3 d = vec3(dot(w, T), w.y, max(-dot(w, n), 1e-3));
    OtFace pf = plateFace(pack, aux, prm.w, u);
    if (coreGlass(seed, int(prm.y), code, pf, u, fine)) return false;
    if (change) return true;
    OtPlate op;
    bool planned = facadePlan(seed, int(prm.y), code, pf, op);
    if (planned && tilesDrawn(op)) {
        float t;
        if (!plateSeesOut(op, int(floorIdx), pf.face, plateRay(pf, u, d.xz), seed, fine, t)) return false;
        float y = fv * floorH + d.y * t, ceilH = interiors.tileRoom.y * floorH / interiors.tileRoom.x;
        return y > margin && y < ceilH - margin && fv * floorH < ceilH - margin;
    }
    uint plate = plateDepth(code, pf);
    int m = impostorModule(seed, int(prm.y), int(floorIdx), plate);
    if (m < 0) return false;
    uint corners = (aux >> 24) & 15u;
    float sideX = d.x > 0.0 ? ((corners & 2u) != 0u ? faceW - u : 1e6) : ((corners & 1u) != 0u ? u : 1e6);
    float zSide = sideX / max(abs(d.x), 1e-5) * d.z;
    ImpModule M = interiors.impMod[m];
    bool through = M.dim.w == 0;
    if (through && planned && op.wall != 0 && otWall(op, pf.face + 2)) return false;   // the far glass is black
    float depth = through ? float(plate) * 0.5 : M.size.z;
    if (!through && zSide >= depth) return false;            // a core wall closes this way
    float y = fv * floorH + d.y / d.z * min(depth, zSide);
    float ceilH = M.size.w * floorH / M.size.y;
    return y > margin && y < ceilH - margin && fv * floorH < ceilH - margin;
}
