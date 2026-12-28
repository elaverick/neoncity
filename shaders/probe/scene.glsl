#ifndef PROBE_SCENE_GLSL
#define PROBE_SCENE_GLSL
/* What the probes' rays meet (EI7a): the explored office floor and the lifts' cars, as instances of the kit's modules in a TLAS of
 * their own (src/render/probe_gpu.c), and of what colour it is there. Needs ray queries, common.glsl, pbr.glsl, office_tables.glsl,
 * office_light.glsl and probe/volumes.glsl.
 *
 * The building's windows and its blinds are in it as panes (EI7b), which a ray goes on through: a window dims and colours it, and a blind
 * stops as many of the rays as its slats would, drawn by lot. A meeting room's glass isn't there. */
#include "city/finish.glsl"

layout(set = 0, binding = 21) uniform accelerationStructureEXT probeScene;
layout(std430, set = 0, binding = 22) readonly buffer KitVerts { uint kitVert[]; };    // Vertex (src/core/common.h), ten words each
layout(std430, set = 0, binding = 23) readonly buffer KitIndices { uint kitIdx[]; };   // 16 bits each
layout(std430, set = 0, binding = 24) readonly buffer KitModules { uvec2 kitModule[]; };   // where a module's indices start, and what is added to each

const uint PROBE_SOLID = 1u, PROBE_GLOW = 2u, PROBE_PANE = 4u;   // probe_gpu.c: the instances' masks: what hinders light, a fitting's own lit face, the panes

struct ProbeHit {
    float t;
    vec3  n;             // out of the surface, whichever side was met
    vec3  albedo, glow;
    bool  back;          // met from behind: the ray began inside something
    uint  what;          // OM_*
};

uint  probeSeed(int probe, int ray) { return hash_u32(uint(probe) * 0x9E3779B1u ^ hash_u32(uint(ray) + 0x5EEDu) ^ hash_u32(probeFrame(probe) * 0x85EBCA6Bu)); }
float probeDraw(inout uint seed) { seed = hash_u32(seed + 0x9E3779B9u); return hfloat(seed); }

uint kitIndex(uint i) { uint w = kitIdx[i >> 1]; return (i & 1u) != 0u ? w >> 16 : w & 0xFFFFu; }

// A material's albedo at st, as coarse as a room's light needs it: 64 texels a side.
vec3 probeMap(int m, vec2 st) {
    int i = m * PBR_MAPS_PER_MATERIAL + PBR_ALBEDO;
    float lod = max(log2(float(textureSize(pbrMaps[nonuniformEXT(i)], 0).x)) - 6.0, 0.0);
    return textureLod(pbrMaps[nonuniformEXT(i)], st, lod).rgb;
}

/* What a piece reflects, of any light: a metal's shine too, all but scattered as a room's light sees it. The looks are shadeOffice's. */
vec3 probeAlbedo(uint what, uint part, vec2 uv, vec3 p) {
    if (what == OM_PLAIN || what >= OM_FINISH) {
        if (what >= OM_FINISH) part = what - OM_FINISH;
        part = min(part, OF_COUNT - 1u);
        if (part == OF_CARPET && probeVol[0].n.x != 0) {
            int m = carpetOf(probeInfo.x);
            if (pbrLoaded(m)) return probeMap(m, probeInto(0, p).xz / pbrTile(m)) * pbrParams(m).x * 0.95;
        }
        return OFFICE_PLAIN[part].rgb * 0.95;   // (as worn and stained as officeBox has it, on the whole)
    }
    if (what >= OM_NIXIE) return vec3(what < OM_NIXIE_TUBE || what == OM_SIGN ? 0.4 : 0.02);
    if (what == OM_LIFT) return vec3(0.05);
    if (what == OM_GLOW) return vec3(0.5);
    bool lamp = what == OM_TABLE_LAMP || what == OM_SHADE;
    if (what >= OM_BARK && !lamp) return vec3(0.12, 0.08, 0.05);
    if (what >= OM_LEAF && !lamp) return vec3(0.05, 0.09, 0.03);
    if (what >= OM_METAL && !lamp) return what == OM_MUG ? vec3(0.05) : vec3(0.03);
    if (what == OM_TROFFER) return vec3(0.4);
    int m = lamp ? (what == OM_SHADE ? PBR_OFFICE_LAMPSHADE : PBR_OFFICE_TABLE_LAMP) : OFFICE_PBR[what];
    if (what <= 1u) m += int(min(part, 2u));
    if (!pbrLoaded(m)) return vec3(0.12);
    return probeMap(m, what == OM_PRINT ? officeCell(uv, part, uvec2(4u, 5u)) : what == OM_SCREEN ? officeCell(uv, part, uvec2(2u, 2u)) : uv);
}

/* The panes met on the way: called for each a ray query comes to. `by`: what they let by, all told. True: this one, a blind, stops the ray. */
bool probePane(rayQueryEXT q, vec3 o, vec3 d, inout uint seed, inout vec3 by) {
    uint id = uint(rayQueryGetIntersectionInstanceCustomIndexEXT(q, false)), part = (id >> 8) & 255u;
    vec3 n = normalize(rayQueryGetIntersectionObjectToWorldEXT(q, false)[2]);
    float t = rayQueryGetIntersectionTEXT(q, false), up = (rayQueryGetIntersectionWorldToObjectEXT(q, false) * vec4(o + d * t, 1.0)).y + 0.5;
    float pass = panePasses(part, id >> 16, up, d, n);
    if ((part & OPANE_BLIND) != 0u) return probeDraw(seed) >= pass;
    by *= paneGlass(part, d, n) * pass;
    return false;
}

/* The nearest thing along d from o. False: nothing: it is out of the glass, by: what that let by. */
bool probeTrace(vec3 o, vec3 d, float from, float to, inout uint seed, out ProbeHit h, out vec3 by) {
    rayQueryEXT q;
    by = vec3(1.0);
    rayQueryInitializeEXT(q, probeScene, gl_RayFlagsNoneEXT, PROBE_SOLID | PROBE_GLOW | PROBE_PANE, o, from, d, to);
    while (rayQueryProceedEXT(q))
        if (probePane(q, o, d, seed, by)) rayQueryConfirmIntersectionEXT(q);
    if (rayQueryGetIntersectionTypeEXT(q, true) == gl_RayQueryCommittedIntersectionNoneEXT) return false;
    uint id = uint(rayQueryGetIntersectionInstanceCustomIndexEXT(q, true));   // probe_gpu.c: the module, its part << 8, whether it is lit or what a pane is like << 16
    uint first = uint(rayQueryGetIntersectionPrimitiveIndexEXT(q, true)) * 3u + kitModule[id & 255u].x, base = kitModule[id & 255u].y, part = (id >> 8) & 255u;
    vec2 bc = rayQueryGetIntersectionBarycentricsEXT(q, true);
    vec3 b = vec3(1.0 - bc.x - bc.y, bc), n = vec3(0.0);
    vec2 uv = vec2(0.0);
    uint what = 0u;
    for (int k = 0; k < 3; ++k) {
        uint v = (kitIndex(first + uint(k)) + base) * 10u;
        n += unpackSnorm4x8(kitVert[v + 3u]).xyz * b[k];
        uv += uintBitsToFloat(uvec2(kitVert[v + 4u], kitVert[v + 5u])) * b[k];
        what = kitVert[v + 8u];
    }
    h.t = rayQueryGetIntersectionTEXT(q, true);
    h.what = what;
    h.n = normalize(vec3(n * rayQueryGetIntersectionWorldToObjectEXT(q, true)));   // by the inverse's transpose: right for a mirrored piece too
    h.back = dot(h.n, d) > 0.0;
    h.glow = vec3(0.0);
    if (what == OM_GLASS) {   // a blind, from either side
        if (h.back) h.n = -h.n;
        h.back = false;
        h.albedo = BLIND_ALBEDO;
        return true;
    }
    if (what >= OM_LEAF && what < OM_TABLE_LAMP) {   // a leaf has no inside
        if (h.back) h.n = -h.n;
        h.back = false;
    }
    h.albedo = clamp(probeAlbedo(what, part, uv, o + d * h.t), vec3(0.0), vec3(0.95));
    bool lit = ((id >> 16) & 1u) != 0u;
    if (lit && !h.back && (what == OM_GLOW || (what == OM_TROFFER && h.n.y < -0.5))) h.glow = OFFICE_TINT[min(part, 3u)] * probeWindow.w;
    return true;
}

/* How much of the light from `to` metres off along d gets to o: of the inside's (panes: false), or of what comes in by the glass. */
vec3 probeOpen(vec3 o, vec3 d, float to, bool panes, inout uint seed) {
    rayQueryEXT q;
    vec3 by = vec3(1.0);
    rayQueryInitializeEXT(q, probeScene, gl_RayFlagsTerminateOnFirstHitEXT, panes ? PROBE_SOLID | PROBE_PANE : PROBE_SOLID, o, 0.0, d, to);
    while (rayQueryProceedEXT(q))
        if (probePane(q, o, d, seed, by)) rayQueryConfirmIntersectionEXT(q);
    return rayQueryGetIntersectionTypeEXT(q, true) == gl_RayQueryCommittedIntersectionNoneEXT ? by : vec3(0.0);
}
#endif
