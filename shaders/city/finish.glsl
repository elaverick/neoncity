#ifndef FINISH_GLSL
#define FINISH_GLSL
/* What an office floor is finished with, the whole of it alike (src/core/office_finish.h): for its impostor (impostors.glsl) and the floor
 * walked on (office.glsl), in the plate's own metres, so that both have the same carpet lying the same way.
 *
 * A bake has neither. Its floor is a plain matt grey, which the covering is laid over here, and a concrete one's polish added; and
 * its services are all over the line a suspended ceiling hangs at, which a ray is stopped at here. So every floor may be finished in any of
 * these ways from the one bake. */
#include "office_finish.h"

const float FLOOR_BAKED = 0.18;   // src/office/floor_gen.h FLOOR_BAKED_ALBEDO
const float SLAB_BAKED = 0.07;    // the bakes' slab (src/office/kit.c), painted out
const vec3  OFFICE_TILE = vec3(0.10, 0.098, 0.094), OFFICE_TEE = vec3(0.20), OFFICE_CONCRETE = vec3(0.16, 0.152, 0.142);

// Which of the three office_carpet_<n> materials (their ids follow one another) a floor with a carpet has. hash: tiledFloorHash's.
int carpetOf(uint hash) { return PBR_OFFICE_CARPET_0 + int(FINISH_WHICH(hash)); }
// A floor's covering at q (metres on the plate), as worn as it is; lod: the mip level of a carpet's texture (1024 texels a tile).
vec3 floorCover(uint hash, vec2 q, float lod) {
    if (!FINISH_CARPET(hash)) return OFFICE_CONCRETE * mix(0.72, 1.18, fbm(q * 0.35, 0x0FF1u));
    int m = carpetOf(hash);
    if (!pbrLoaded(m)) return vec3(FLOOR_BAKED);
    return textureLod(pbrMaps[nonuniformEXT(m * PBR_MAPS_PER_MATERIAL + PBR_ALBEDO)], q / pbrTile(m), lod).rgb * pbrParams(m).x;
}
// The mip level where a pixel covers `foot` metres.
float coverLod(uint hash, float foot) { return FINISH_CARPET(hash) ? log2(max(foot * 1024.0 / pbrTile(carpetOf(hash)).x, 1.0)) : 0.0; }

#endif
