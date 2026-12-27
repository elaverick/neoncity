#ifndef PROBE_LIGHT_GLSL
#define PROBE_LIGHT_GLSL
/* The light that what the probes' rays meet has of its own (EI7b): that of the fittings, lamps and screens, of the sun or the moon, and
 * what the city sends in by the glass. For trace.comp, and for check.comp to hold it against; the bounce between the surfaces is theirs to add.
 * Needs probe/scene.glsl.
 *
 * The lights are the floor's own table's (office_light.glsl), or the cars', as the shading has them: the same photometric lights at the same
 * strength, so what a wall gives off is what it is seen to. Of those that reach a point one is drawn by lot, each as likely as it is
 * strong there, and stands for them all with one shadow ray. A fitting's lit face then gives a ray that meets it nothing: its
 * light is on all it falls on already. But the car's table and the floor's know nothing of each other: a ray from the one that meets a fitting of the
 * other's, through the open doors, does bring its light.
 *
 * Out of the windows a ray brings what the outside cube has there (outside.glsl), dimmed by the glass. */

layout(set = 0, binding = 5) uniform accelerationStructureEXT tlas;            // the city's (src/render/rt.h), camera-relative
layout(set = 0, binding = 18) uniform sampler2DArray outsideCube;
#define OUTSIDE_CUBE outsideCube
#include "outside.glsl"

// The table for what is in volume v, and where p is in it; -1: there is none.
int probeTableOf(int v, inout vec3 p) {
    if (v > 0) p -= probeCars.xyz;
    return v < 0 ? -1 : v == 0 ? probeTable.x : probeTable.y;
}

/* The light straight from the fittings on a surface at p facing n: like the probes', to be taken by its albedo. */
vec3 probeDirect(vec3 p, vec3 n, inout uint seed) {
    int v = probeVolumeOf(p), first, count, k = -1;
    vec3 q = p;
    int base = probeTableOf(v, q);
    if (base < 0) return vec3(0.0);
    OfficeTable t = officeTable(base);
    officeCell(base, t, officePlate(t, q), first, count);
    float all = 0.0;
    for (int i = 0; i < count; ++i) {
        float e = olIrradiance(lightRec[first + i], q, n);
        if (e <= 0.0) continue;
        all += e;
        if (probeDraw(seed) * all <= e) k = i;
    }
    if (k < 0) return vec3(0.0);
    uvec4 r = lightRec[first + k];
    float size;
    vec3 xi = vec3(probeDraw(seed), probeDraw(seed), 0.0), o = q + n * 0.006, to = olPoint(r, xi, q, size) - o;
    float len = length(to);
    if (dot(to, n) <= 0.0 || probeOpen(o + (p - q), to / len, max(len - 0.02, 0.0), false, seed).r <= 0.0) return vec3(0.0);
    return (olKind(r.w) == OL_SCREEN ? t.screens : OFFICE_TINT[(r.w >> 23) & 3u]) * (all * t.size.y);
}

/* The sun's or the moon's on it, in by a window: past the room's things and the panes, then the city's (from a little way out of the glass,
 * clear of the building's own face). */
vec3 probeSunlight(vec3 p, vec3 n, inout uint seed) {
    if (probeTable.x < 0 || probeVolumeOf(p) != 0) return vec3(0.0);
    vec3 rel = p - probeEye.xyz;
    OfficeSun s = officeSun(skyCover(rel));
    float ndl = dot(n, s.dir), g;
    if (ndl <= 0.0 || !officeSunny(s)) return vec3(0.0);
    OfficeTable t = officeTable(probeTable.x);
    if (!officeWay(t, officePlate(t, p), s.dir, g)) return vec3(0.0);
    vec3 by = probeOpen(p + n * 0.006, s.dir, g, true, seed);
    if (by.g <= 0.0) return vec3(0.0);
    rayQueryEXT q;
    rayQueryInitializeEXT(q, tlas, gl_RayFlagsTerminateOnFirstHitEXT | gl_RayFlagsOpaqueEXT, RT_MASK_LAMPS, rel, g + 1.5, s.dir, SUN_RANGE);
    while (rayQueryProceedEXT(q)) {}
    return rayQueryGetIntersectionTypeEXT(q, true) == gl_RayQueryCommittedIntersectionNoneEXT ? s.light * by * ndl : vec3(0.0);
}

/* What a ray that met nothing brings: the city, by what the glass let by; out of a car with no floor to its doors, the lobby's. */
vec3 probeOutside(vec3 o, vec3 d, vec3 by) {
    if (probeTable.x < 0 || probeVol[0].n.x == 0) return probeWindow.rgb;
    if (probeInfo.y == 2u) return vec3(0.0);   // NEONCITY_PROBES=2: a black city, as the reference has it
    OfficeTable t = officeTable(probeTable.x);
    float g;
    if (!officeWay(t, officePlate(t, o), d, g)) return vec3(0.0);   // by some crack
    return outsideLook(o + d * g - probeEye.xyz, besideSun(d)) * by;
}

/* What comes back along d to o, in volume v: all but the bounce at what it meets (h), which is albedo times the probes' light there.
 * False: it met nothing. */
bool probeSee(int v, vec3 o, vec3 d, inout uint seed, out ProbeHit h, out vec3 light) {
    vec3 by;
    if (!probeTrace(o, d, 0.0, 1000.0, seed, h, by)) { light = probeOutside(o, d, by); return false; }
    if (h.back) { light = vec3(0.0); return true; }
    vec3 p = o + d * h.t;
    light = h.albedo * (probeDirect(p, h.n, seed) + probeSunlight(p, h.n, seed));
    if (h.glow.g > 0.0 && probeVolumeOf(p) != v) light += h.glow;
    return true;
}
#endif
