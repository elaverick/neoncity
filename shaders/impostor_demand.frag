#version 450
#extension GL_GOOGLE_include_directive : require
#include "common.glsl"

/* Which interior modules are on show near the eye (record_scene in
 * src/render/renderer_passes.c, every so often, over the city's depth): one
 * pixel in 16 of each module's floors within reach counts towards it, and
 * src/render/interiors.c streams in the near tiers of the most wanted. It is
 * a pass of its own because a shader that writes a buffer loses early depth
 * testing, which the scene pass can't do without. */
layout(early_fragment_tests) in;

layout(location = 0) in vec3 vRel;
layout(location = 1) in vec3 vLocal;
layout(location = 3) in vec2 vUV;
layout(location = 4) flat in uint vSeed;
layout(location = 5) flat in uvec4 vParams;
layout(location = 7) flat in uint vFacePack;
layout(location = 8) flat in uint vAux;
layout(location = 10) in float vBase;

float hf(uint h, uint k) { return hfloat(hash_combine(h, k)); }   // as city.frag's

#include "city/impostor_pick.glsl"

layout(set = 0, binding = 13) buffer NearDemand { uint want[INTERIOR_MAX_MODULES]; } nearDemand;

void main() {
    uint code = vFacePack >> 24;
    ivec2 px = ivec2(gl_FragCoord.xy);
    if (vParams.x != MAT_FACADE || code == 0u || ((px.x | px.y) & 3) != 0 || length(vRel) > interiors.info.w * 2.5) return;
    float groundH = facadeGroundH(vSeed) * (((vParams.z >> 1) & 3u) == 2u ? 2.0 : 1.0);
    float floorIdx = floor((vLocal.y - vBase - SIDEWALK_HEIGHT - groundH) / facadeFloorH(vSeed));
    if (floorIdx < 0.0 || !impostorFloor(vSeed, int(vParams.y), int(floorIdx))) return;
    OtFace f = plateFace(vFacePack, vAux);
    if (coreGlass(vSeed, int(vParams.y), code, f, vUV.x, (vParams.z & 64u) != 0u)) return;
    OtPlate p;
    int m = -1;
    if (facadePlan(vSeed, int(vParams.y), code, f, p) && tilesDrawn(p)) {   // the side of the tile it looks in by
        OtTile t = otTileAt(p, int(floorIdx), f.face, int(plateRay(f, vUV.x, vec2(0.0)).x * 256.0));
        m = interiors.tileSide[otPiece(t.piece).module][t.seen == OT_SEEN_SIDE ? 1 : 0];
    } else {
        m = impostorModule(vSeed, int(vParams.y), int(floorIdx), plateDepth(code, f));
    }
    if (m >= 0) atomicAdd(nearDemand.want[m], 1u);
}
