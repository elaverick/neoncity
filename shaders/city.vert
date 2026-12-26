#version 450
#extension GL_GOOGLE_include_directive : require
#include "common.glsl"

layout(location = 0) in vec3  inPos;
layout(location = 1) in vec4  inNrm;
layout(location = 2) in vec2  inUV;
layout(location = 3) in uint  inSeed;
layout(location = 4) in uvec4 inParams;
layout(location = 5) in uint  inAux;
layout(location = 6) in float inBase;

layout(location = 0) out vec3 vRel;     // camera-relative position
layout(location = 1) out vec3 vLocal;   // chunk-local position
layout(location = 2) out vec3 vNrm;
layout(location = 3) out vec2 vUV;
layout(location = 4) flat out uint  vSeed;
layout(location = 5) flat out uvec4 vParams;
layout(location = 6) flat out uint  vChunk;
layout(location = 7) flat out uint  vFacePack;   // facades: packed face widths (exact, so not interpolated), the plate's depth
layout(location = 8) flat out uint  vAux;        // facades: face identity, neighbour width, corners
layout(location = 9) out vec3 vLitter;           // litter: ambient occlusion, how soaked; z: the kit's grime (NB7)
layout(location = 10) out float vBase;           // the ground its heights count from (Vertex.base), world Y
// The depth prepass (renderer.c: record_prepass) and the scene pass must agree to the bit.
invariant gl_Position;

// Shelter map (renderer.c: record_shelter), as shaders/city.frag reads it.
layout(set = 0, binding = 4) uniform sampler2D shelterMap;

/* Overhead cables (emit_cable in src/city/cables.c) swing about their chord when a
 * gust passes. uv.x is this vertex's drop below the chord, uv.y the cable's
 * sag, aux the horizontal direction across it. The swing rotates the drop
 * about the chord, so a taut cable, with little drop, barely stirs, and like
 * a pendulum hanging its sag it swings slower the slacker it hangs, when a
 * gust passes (gustAt in common.glsl). Cables across the wind take it most;
 * along it, hardly at all. */

vec3 cableSway(vec3 world, float drop, float sag, uint aux, uint seed, float t) {
    float a = (float(aux & 0xFFFFu) / 65535.0 - 0.5) * 6.2831853;
    vec2 across = vec2(cos(a), sin(a));
    float gust = gustAt(world.xz, t);
    float facing = 0.25 + 0.75 * abs(dot(across, GUST_WIND));
    float w = clamp(sqrt(9.81 / max(sag, 0.1)), 2.0, 9.0);
    // pushed over by the gust, rocking about that while it lasts
    float theta = 0.5 * gust * facing * (0.55 + 0.45 * sin(w * t + hfloat(seed) * 1.5)) * sign(dot(across, GUST_WIND) + 1e-3);
    return vec3(across.x * sin(theta), 1.0 - cos(theta), across.y * sin(theta)) * drop;
}

/* Litter (src/city/litter.c). aux holds each vertex's offset from its item's
 * anchor on the ground, so the item can be reshaped about it:
 * - Soaked: rain soaks whatever lies in the open (shelter map, one tap at the
 *   anchor), and the gutter's run-off soaks what lies in it whatever the
 *   weather is doing. Under cover things stay nearly dry.
 * - Slumped: soaked paper, cardboard and carrier bags slump flat to the
 *   ground, a paper ball sags, and anything run over by traffic lies flat.
 * - Stirred: dry paper flaps and creeps downwind with the cables' gusts, its
 *   edges most (flex), and a dry carrier bag billows.
 * - Faded: beyond about 70% of its fade distance the item shrinks into its
 *   anchor and is gone (degenerate triangles) by the fade distance.
 * Writes the ambient occlusion and soak for the fragment shader. */
float shelterOver(vec3 q) {
    vec2 uv = (q.xz - frame.shelter.xy) / frame.shelter.z * 0.5 + 0.5;
    float e = max(abs(uv.x * 2.0 - 1.0), abs(uv.y * 2.0 - 1.0));
    if (e >= 1.0) return 0.0;
    float top = SHELTER_LO + textureLod(shelterMap, uv, 0.0).r * (SHELTER_HI - SHELTER_LO);
    return smoothstep(0.25, 0.6, top - q.y) * (1.0 - smoothstep(0.85, 1.0, e));
}

void litter(inout vec3 rel, inout vec3 nrm, out vec2 lit) {
    uint kind = inParams.y, w = inParams.w;
    vec3 off = vec3(float(int(inAux << 21) >> 21) * 0.002, float(inAux >> 22) * 0.001, float(int(inAux << 10) >> 21) * 0.002);
    vec3 anchor = rel - off;
    float wet = frame.weather.y;
    float soak = wet * mix(0.15, 1.0, 1.0 - shelterOver(anchor + vec3(0.0, 0.05, 0.0)));
    if ((w & 64u) != 0u) soak = max(soak, smoothstep(0.5, 0.7, wet));
    float slump = kind == LK_NEWS || kind == LK_FLYER || kind == LK_SCRAP ? 0.88
                : kind == LK_CARDBOARD ? 0.75 : kind == LK_BAG ? 0.7 : kind == LK_WAD ? 0.35 : 0.0;
    float flat_ = slump * max(smoothstep(0.35, 0.8, soak), (w & 128u) != 0u ? 1.0 : 0.0);
    off.y *= 1.0 - flat_;
    nrm = mix(nrm, vec3(0.0, 1.0, 0.0), flat_);
    float flex = float(inParams.z) / 255.0 * (1.0 - smoothstep(0.25, 0.5, soak)) * (1.0 - flat_);
    if (flex > 0.0) {
        float t = frame.camPos.w;
        float gust = gustAt(anchor.xz + frame.camPos.xz, t);
        float stir = flex * (0.15 + 0.85 * gust);                   // a breath of air always stirs a dry sheet
        float wave = sin(t * 11.0 - dot(off.xz, GUST_WIND) * 18.0 + hfloat(inSeed) * 6.2831853);
        if (kind == LK_BAG) off *= 1.0 + stir * (0.22 + 0.12 * wave);
        else {
            float k = kind == LK_CARDBOARD ? 0.3 : 1.0;
            off.y += stir * k * (0.035 + 0.025 * wave);
            off.xz += GUST_WIND * stir * k * 0.02 * (1.0 + wave);
        }
    }
    float fade = float(w & 63u) * 4.0;
    rel = anchor + off * (1.0 - smoothstep(fade * 0.7, fade, length(anchor)));
    lit = vec2(inNrm.w, soak);
}

/* A lobby's automatic doors (src/city/mesh_doors.c). params z bit 0: the
 * vertex turns (a revolving door's wings) or slides (a sliding door's
 * leaves); aux its door's key; uv how far it slides when the door is open,
 * or its offset from the drum's axis (chunk-local x, z). A door near the
 * camera has its state in the frame (src/app/lobby_doors.c: how far open,
 * eased, and the angle a revolving one stands at); one not there is shut,
 * or turns at its own pace from its key's phase (interior_revolve_angle in
 * src/gen/interior_doors.c). Turning is x towards z, as the walker's
 * collision with the wings has it. */
vec2 doorState(uint key) {
    uint n = min(frame.doorInfo.x, uint(DOOR_SLOTS));
    for (uint i = 0u; i < n; ++i)
        if (frame.doorKey[i >> 2u][i & 3u] == key) return frame.doorState[i].xy;
    return vec2(0.0, mod(DOOR_REVOLVE_RATE * frame.camPos.w + float(key & 0xFFFFu) / 65536.0 * 6.2831853, 6.2831853));
}

vec3 doorMove(inout vec3 nrm) {
    vec2 st = doorState(inAux);
    if ((inParams.z & 1u) == 0u) return vec3(inUV.x, 0.0, inUV.y) * st.x;
    float c = cos(st.y), s = sin(st.y);
    mat2 R = mat2(c, s, -s, c);   // columns: (c, s), (-s, c)
    vec2 o = R * inUV;
    nrm.xz = R * nrm.xz;
    return vec3(o.x - inUV.x, 0.0, o.y - inUV.y);
}

#ifdef PREPASS
/* The prepass leaves out what city.frag draws over only some of a pixel's
 * samples, or discards: glass over real interiors (paneCoverage), veils of
 * light (veil), puddles, litter's contact shadows, and a plant's steam and
 * wire mesh. (The glazed ground
 * floors of facades with a real lobby behind are cut out by prepass.frag.) */
bool partialCoverage() {
    uint m = inParams.x, y = inParams.y;
    if (m == MAT_INTERIOR) return y == 8u || y == 23u;         // IS_GLASS, IS_LEAF
    if (m == MAT_LITTER) return y == LK_SHADOW;
    if (m == MAT_ARCOLOGY)                                     // ARS_SHAFT, ARS_SEARCH, ARS_PUDDLE, ARS_STEAM; ARS_RAIL's glass
        return (y >= 22u && y <= 25u) || (y == 19u && (inParams.z == 0u || inParams.z == 3u));
    if (m == MAT_INDUSTRY) return y == 2u || y == 4u;   // IND_STEAM, IND_MESH
    if (m == MAT_KIT) return y == 46u;                  // PMAT_GLAZING (SF2: a kiosk's or a vault's glass, kit.glsl)
    return false;
}
#endif

void main() {
    ChunkGPU c = chunks[gl_InstanceIndex];
    vec3 rel = inPos + c.origin.xyz;
    vec3 local = inPos;
    vec3 nrm = inNrm.xyz;
    if (inParams.x == MAT_FACADE) nrm.y = 0.0;   // it holds a number instead (below)
    vec2 lit = vec2(1.0, 0.0);
    vec3 moved = vec3(0.0);   // how far a door stands from where it was built: its finish goes with it (shadeInterior)
    if (inParams.x == MAT_METAL && inParams.w == 1u && inUV.x > 0.0) {
        vec3 d = cableSway(rel + frame.camPos.xyz, inUV.x, inUV.y, inAux, inSeed, frame.camPos.w);
        rel += d;
        local += d;
    } else if (inParams.x == MAT_LITTER) {
        vec3 r0 = rel;
        litter(rel, nrm, lit);
        local += rel - r0;
    } else if (inParams.x == MAT_INTERIOR && (inParams.y == 23u || inParams.y == 24u)) {   // IS_LEAF, IS_LEAFFRAME
        vec3 d = doorMove(nrm);
        rel += d;
        local += d;
        moved = d;
    } else if (inParams.x == MAT_KIT) {
        lit = vec2(float(inParams.z), float(inParams.w)) / 255.0;   // a noodle bar's body: its baked occlusion, wear
    } else if (inParams.x == MAT_HOUSE) {
        lit = vec2(inNrm.w, 0.0);   // HM6d1: a stain face's weight (src/gen/home_shell.c sill_stains), 0 elsewhere
    } else if (inParams.x == MAT_INTERIOR && (inParams.y == 10u || inParams.y == 20u)) {
        lit = vec2(inNrm.w, 0.0);   // lobby plants (grow_plants in src/city/mesh_planting.c): how open the crown is there
    } else if (inParams.x == MAT_ARCOLOGY && inParams.y == 23u) {
        /* An arcology's searchlight beam (emit_arc_searchlight in src/city/mesh_arcology.c)
         * hangs from its pivot and swings to and fro along the canyon: uv is
         * the pivot less this vertex (chunk xz), aux how far along | the drop
         * below the pivot << 16 (1/64 m), params z the swing direction, w the
         * phase, seed the amplitude | speed << 8. */
        float az = float(inParams.z) / 255.0 * 6.2831853;
        vec2 S = vec2(cos(az), sin(az));
        float amp = float(inSeed & 255u) / 255.0 * 0.6, spd = 0.1 + float((inSeed >> 8) & 255u) / 255.0 * 0.3;
        float th = amp * sin(frame.camPos.w * spd + float(inParams.w) / 255.0 * 6.2831853);
        float c = cos(th), sn = sin(th);
        vec3 d = vec3(-inUV.x, -float(inAux >> 16) / 64.0, -inUV.y);
        float s = dot(d.xz, S);
        vec2 q = d.xz - s * S;
        float s2 = s * c - d.y * sn, y2 = s * sn + d.y * c;
        vec3 off = vec3(q.x + s2 * S.x, y2, q.y + s2 * S.y) - d;
        rel += off;
        local += off;
        float ns = dot(nrm.xz, S);
        vec2 nq = nrm.xz - ns * S;
        float ns2 = ns * c - nrm.y * sn;
        nrm = vec3(nq.x + ns2 * S.x, ns * sn + nrm.y * c, nq.y + ns2 * S.y);
        lit = vec2(float(inAux & 0xFFFFu) / 65535.0, 0.0);
    } else if (inParams.x == MAT_TRIM) {
        /* Relief on a curtain wall (src/city/mesh_relief.c). A mullion is too slight to draw far off, where it would
         * break up into dashes: it shrinks onto its foot's line, and the facade's painted line (shadeFacade) is what's
         * left. Each vertex by its own distance, so a tall one tapers away up the building and costs nothing there.
         * uv: the vertex's offset from that line, across and out; aux: the face's direction along u. */
        if ((inParams.z & 3u) == TRIM_MULLION) {
            float a = (float(inAux & 0xFFFFu) / 65535.0 - 0.5) * 6.2831853;
            vec2 along = vec2(cos(a), sin(a)), out_ = vec2(-along.y, along.x);
            vec2 off = -(along * inUV.x + out_ * inUV.y) * smoothstep(TRIM_FADE_NEAR, TRIM_FADE_FAR, length(rel));
            rel.xz += off;
            local.xz += off;
        } else {
            lit = vec2(inNrm.w, 0.0);   // how far out of the glass (interpolated)
        }
    }
    vRel = rel;
    vLocal = local;
    vNrm = normalize(nrm);
    // a noodle bar's body: the cooking's grime (src/city/vendor_kit.c vendor_emit_body: nb_grime in the normal's w;
    // a far shell's w holds its hours instead, SF4)
    bool kitFar = inParams.x == MAT_KIT && (inAux & KIT_AUX_FAR) != 0u;
    vLitter = vec3(lit, inParams.x == MAT_KIT && !kitFar ? inNrm.w : 0.0);
    if (inParams.x == MAT_INTERIOR && (inParams.y == 23u || inParams.y == 24u)) vLitter = moved;
    vBase = inBase;
    vUV = inUV;
    vSeed = inSeed;
    vParams = inParams;
    bool kitShutOpen = false;
    if (inParams.x == MAT_KIT) {   // as kit.vert's: the flags' low byte in aux bits 8-15, their high byte in 17-24
        // SF4: the vendor's hours (a far shell's in the normal's w, the rest in aux bits 25-31): shut, its lit
        // glass goes dark (KIT_SHUT in the material's word: kit.glsl)
        uint hours = kitFar ? uint(max(inNrm.w, 0.0) * 127.0 + 0.5) : inAux >> 25;
        vParams = uvec4(MAT_KIT, inParams.y | (vendorOpen(hours) ? 0u : KIT_SHUT), inAux & 255u, ((inAux >> 8) & 255u) | ((inAux >> 17) & 255u) << 8);
        // a far shell's shutter curtains (PMAT_SHUTTER, 48: src/gen/pmodel.h; nb_shell_shutters) only while shut
        if (inParams.y == 48u && vendorOpen(hours)) kitShutOpen = true;
    }
    vChunk = uint(gl_InstanceIndex);
    vFacePack = uint(max(inUV.y, 0.0) + 0.5);
    if (inParams.x == MAT_FACADE) vFacePack |= uint(int(round(inNrm.w * 127.0)) & 255) << 24;   // facade_mat (src/city/mesh_building.c)
    if (inParams.x == MAT_FACADE) {   // what more its plate's shape takes (impostor_pick.glsl plateFace), over w's own 8 bits
        int low = int(round(inNrm.y * 127.0));
        vParams.y = inParams.y & 31u;
        vParams.w |= ((inParams.y >> 5) * 255u + uint(low < 0 ? low + 255 : low)) << 8;
    }
    // HM6d1: a house's tag face (src/gen/home_shell.c wall_tags) carries its square's corner where its base would be: handed
    // on here, its base found again from uv (metres over its unit's garden: house_surf.h)
    if (inParams.x == MAT_HOUSE && (inParams.y & (HOUSE_SURF_STAIN | HOUSE_SURF_STREET)) == (HOUSE_SURF_STAIN | HOUSE_SURF_STREET)) {
        vFacePack = uint(round(inBase));
        vBase = inPos.y - inUV.y - SIDEWALK_HEIGHT;
    }
    vAux = inAux;
    gl_Position = frame.viewProj * vec4(rel, 1.0);
    // a vendor's far shell while its own near body is resident (src/core/common.h KIT_AUX_FAR, ChunkGPU.bodies; SF2)
    if (inParams.x == MAT_KIT && (inAux & KIT_AUX_FAR) != 0u) {
        uint b = (inAux >> 25) & 127u;
        if ((c.bodies[b >> 5] & (1u << (b & 31u))) != 0u) gl_Position = vec4(2.0, 2.0, 2.0, 1.0);
    }
    if (kitShutOpen) gl_Position = vec4(2.0, 2.0, 2.0, 1.0);
    // EI6: the explored floor's own tower's piers and sills, in the city as its outside cube sees it from within (src/render/outside_gpu.c)
    if (inParams.x == MAT_TRIM && frame.office.w == 2u && inSeed == frame.office.x) gl_Position = vec4(2.0, 2.0, 2.0, 1.0);
    // HM3a: a house's far shell where the chunk's near shells are drawn (src/core/house_surf.h CHUNK_HOMES_NEAR_BIT)
    if (inParams.x == MAT_HOUSE && (inAux & HOUSE_AUX_FAR) != 0u && (c.bodies[CHUNK_HOMES_NEAR_BIT >> 5] & (1u << (CHUNK_HOMES_NEAR_BIT & 31))) != 0u)
        gl_Position = vec4(2.0, 2.0, 2.0, 1.0);
#ifdef PREPASS
    if (partialCoverage()) gl_Position = vec4(2.0, 2.0, 2.0, 1.0);   // all three corners outside: the triangle is clipped away
#endif
}
