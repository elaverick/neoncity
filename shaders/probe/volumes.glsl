#ifndef PROBE_VOLUMES_GLSL
#define PROBE_VOLUMES_GLSL
/* The light probes of the office floor being explored and of the lifts' cars (explorable interiors EI7a;
 * docs/explorable-interiors-target.md, "The bounced light"): dynamic diffuse global illumination, after Majercik et al. 2019.
 * src/render/probe_gpu.c places them and runs trace.comp and blend.comp; this is what they and whatever is lit by them share.
 * Needs common.glsl.
 *
 * Each probe has a small octahedral picture of the light that falls on a surface facing each way (probeIrr: its mean radiance,
 * weighed by the cosine: irradiance over pi, as the engine's lights are given, so a surface's own light is that by its albedo; a its
 * probe's say, 0 for one that is off), and one of how far there is to what it sees that way (probeDep: the mean, and the mean square). A
 * point is lit by the eight round it, each as far as it faces the surface and as likely as it is to be seen from there, by
 * Chebyshev's inequality over those distances. So a wall between them parts their light whatever room is on either side.
 *
 * A probe is moved off its place in the grid (EI7c: settle.comp) where that is in a desk or too near a wall, by less than half a cell, and
 * the cells stay the grid's: a point is still between the same eight.
 *
 * It all stands in the scene's frame, that of the rays' TLAS: the floor's chunk's, with the world's height. A car stands in it where it will
 * when it is at the floor, wherever it is on its way there; probeFrom takes a point beside the eye into it. */
#include "probe_shape.h"

struct ProbeVolume {
    vec4  at;      // its corner in the scene; w: how many of its frames are gathered (0: none yet, its probes hold another's; less: how many are to come before)
    vec4  axes;    // the ways its x and z run there, x and z of each
    vec4  size;    // the box (m); w: how far its probes look (their distances' limit)
    vec4  shift;   // where it is now, less where it stands in the scene; w: this frame's share of its probes' light
    ivec4 n;       // probes along x, up and along z (0: there is no such volume); w: the first of them
};
layout(std140, set = 0, binding = 20) uniform Probes {
    ProbeVolume probeVol[PROBE_VOLUMES];
    vec4  probeEye;      // the eye in the scene, for what is not in a car; w: the frame, for the rays
    vec4  probeWindow;   // what is out of a car's doors where there is no floor: rgb; w: how bright a lit fitting's face is
    vec4  probeRoom;     // the closed test room: x0, z0, x1, z1 on the plate (x1 <= x0: none)
    uvec4 probeInfo;     // the floor's hash (its carpet), whether it is lit by them (NEONCITY_PROBES), how many are listed, what the check does
    ivec4 probeTable;    // where the floor's light table is in the light buffer, and the cars' (-1: there is none)
    vec4  probeCars;     // from the cars' table's frame to the scene
};
// Of each probe: how far off its place it stands (m, in its volume's frame), and what it is (PROBE_AWAKE ..); then what settle.comp judges it by.
#ifdef PROBE_SETTLE
layout(std430, set = 0, binding = 34) buffer ProbeStates { vec4 probeState[]; };
#else
layout(std430, set = 0, binding = 34) readonly buffer ProbeStates { vec4 probeState[]; };
#endif
#ifdef PROBE_READ
layout(set = 0, binding = 27) uniform sampler2D probeIrr;
layout(set = 0, binding = 28) uniform sampler2D probeDep;
#endif

vec3 probeStep(int v) { return probeVol[v].size.xyz / vec3(probeVol[v].n.xyz); }
// Volume v's own frame, metres from its corner, and the scene.
vec3 probeInto(int v, vec3 p) {
    vec3 d = p - probeVol[v].at.xyz;
    return vec3(dot(d.xz, probeVol[v].axes.xy), d.y, dot(d.xz, probeVol[v].axes.zw));
}
vec3 probeOut(int v, vec3 q) {
    vec4 a = probeVol[v].axes;
    return probeVol[v].at.xyz + vec3(a.x * q.x + a.z * q.z, q.y, a.y * q.x + a.w * q.z);
}
vec3 probeTurn(int v, vec3 d) { vec4 a = probeVol[v].axes; return vec3(dot(d.xz, a.xy), d.y, dot(d.xz, a.zw)); }   // a direction, into its frame
ivec3 probeCell(int v, int i) { ivec3 n = probeVol[v].n.xyz; return ivec3(i % n.x, i / n.x % n.y, i / (n.x * n.y)); }
int   probeIndex(int v, ivec3 c) { ivec3 n = probeVol[v].n.xyz; return probeVol[v].n.w + c.x + n.x * (c.y + n.y * c.z); }
vec3  probePlace(int v, ivec3 c) { return probeOut(v, (vec3(c) + 0.5) * probeStep(v) + probeState[2 * probeIndex(v, c)].xyz); }
int   probeOwner(int probe) { return probe < PROBES_FLOOR ? 0 : 1 + (probe - PROBES_FLOOR) / PROBES_CAR; }   // the volume a probe is of
bool  probeBefore(int v) { return probeVol[v].at.w < 0.0; }
// The frame its rays are drawn by: before it gathers its volume's own, so that a floor's probes come to stand where they did each time.
uint  probeFrame(int probe) { int v = probeOwner(probe); return uint(probeBefore(v) ? probeVol[v].at.w + float(PROBE_BEFORE) : probeEye.w); }
// Whether it gathers this frame. One asleep takes its turn, once it has something.
bool  probeGathers(int probe, int v) {
    int s = int(probeState[2 * probe].w);
    return s == PROBE_AWAKE || (s == PROBE_ASLEEP && (probeVol[v].at.w < 96.0 || (uint(probeEye.w) + uint(probe)) % uint(PROBE_TURNS) == 0u));
}

/* The volume a point of the scene is in: a car's if it is within its walls, else the floor's; -1: neither. */
int probeVolumeOf(vec3 p) {
    for (int v = 1; v < PROBE_VOLUMES; ++v) {
        if (probeVol[v].n.x == 0) continue;
        vec3 q = probeInto(v, p);
        if (all(greaterThan(q, vec3(-0.08))) && all(lessThan(q, probeVol[v].size.xyz + 0.08))) return v;
    }
    return probeVol[0].n.x != 0 ? 0 : -1;
}
/* A point given from the eye, in the scene. */
vec3 probeFrom(vec3 rel) {
    vec3 p = rel + probeEye.xyz;
    for (int v = 1; v < PROBE_VOLUMES; ++v)
        if (probeVol[v].n.x != 0 && probeVolumeOf(p - probeVol[v].shift.xyz) == v) return p - probeVol[v].shift.xyz;
    return p;
}

/* ---- the octahedral tiles: a direction is uv in -1..1 */
vec2 probeOct(vec3 d) {
    vec2 p = d.xy / (abs(d.x) + abs(d.y) + abs(d.z));
    return d.z >= 0.0 ? p : (1.0 - abs(p.yx)) * vec2(p.x >= 0.0 ? 1.0 : -1.0, p.y >= 0.0 ? 1.0 : -1.0);
}
vec3 probeUnoct(vec2 p) {
    vec3 n = vec3(p, 1.0 - abs(p.x) - abs(p.y));
    float t = max(-n.z, 0.0);
    n.xy += vec2(n.x >= 0.0 ? -t : t, n.y >= 0.0 ? -t : t);
    return normalize(n);
}
vec2 probeUV(int probe, vec3 d, int side) {
    vec2 tile = vec2(probe % PROBE_COLS, probe / PROBE_COLS) * float(side + 2) + 1.0;
    return (tile + (probeOct(d) * 0.5 + 0.5) * float(side)) / (vec2(PROBE_COLS, PROBE_ROWS) * float(side + 2));
}

/* ---- a probe's rays: evenly over the sphere (a spherical Fibonacci spiral), turned at random for each probe in each frame */
vec4 probeSpin(int probe) {   // a rotation, all of them as likely (Shoemake 1992)
    uint h = hash_u32(uint(probe) * 0x9E3779B1u ^ probeFrame(probe));
    float a = hfloat(h), b = 6.2831853 * hfloat(hash_u32(h ^ 0x51u)), c = 6.2831853 * hfloat(hash_u32(h ^ 0xA7u));
    return vec4(sqrt(1.0 - a) * vec2(sin(b), cos(b)), sqrt(a) * vec2(sin(c), cos(c)));
}
vec3 probeRay(int i, vec4 q) {
    float z = 1.0 - (2.0 * float(i) + 1.0) / float(PROBE_RAYS), r = sqrt(max(1.0 - z * z, 0.0)), ph = 6.2831853 * fract(float(i) * 0.61803399);
    vec3 d = vec3(cos(ph) * r, sin(ph) * r, z);
    return d + 2.0 * cross(q.xyz, cross(q.xyz, d) + q.w * d);
}

#ifdef PROBE_READ
/* The light on a surface at p (in the scene) facing n, seen from the way toEye: its mean radiance, to be taken by its albedo. All
 * but the fittings' own and the sun's, which are for whoever asks to add (EI7b). */
const float PROBE_BIAS_N = 0.10, PROBE_BIAS_V = 0.15;   // m: how far off the surface its probes are asked of, as their distances are only so sharp
vec3 probeLightIn(int v, vec3 p, vec3 n, vec3 toEye) {
    vec3 from = p + n * PROBE_BIAS_N + toEye * PROBE_BIAS_V, g = probeInto(v, from) / probeStep(v) - 0.5;
    ivec3 c0 = clamp(ivec3(floor(g)), ivec3(0), probeVol[v].n.xyz - 2);
    vec3 f = clamp(g - vec3(c0), 0.0, 1.0);
    vec4 sum = vec4(0.0);
    for (int i = 0; i < 8; ++i) {
        ivec3 o = ivec3(i & 1, (i >> 1) & 1, i >> 2), c = c0 + o;
        int probe = probeIndex(v, c);
        vec3 at = probePlace(v, c), away = from - at;
        float near_ = dot(normalize(at - p), n) * 0.5 + 0.5, w = near_ * near_ + 0.2, d = length(away);
        vec2 m = textureLod(probeDep, probeUV(probe, away, PROBE_DEP), 0.0).xy;
        if (d > m.x) {
            float var = abs(m.y - m.x * m.x), x = var / (var + (d - m.x) * (d - m.x));
            w *= max(x * x * x, 0.02);
        }
        if (w < 0.2) w *= w * w * 25.0;   // what is next to nothing is less, but never all of them none
        vec3 t = mix(1.0 - f, f, vec3(o));
        w *= max(t.x, 0.001) * max(t.y, 0.001) * max(t.z, 0.001);
        vec4 e = textureLod(probeIrr, probeUV(probe, n, PROBE_IRR), 0.0);
        sum += vec4(e.rgb, 1.0) * (max(w, 1e-7) * e.a);
    }
    return sum.a > 0.0 ? sum.rgb / sum.a : vec3(0.0);
}
bool probeThere(int v) { return v >= 0 && probeVol[v].at.w >= 0.5; }
vec3 probeLight(vec3 p, vec3 n, vec3 toEye) {
    int v = probeVolumeOf(p);
    return probeThere(v) ? probeLightIn(v, p, n, toEye) : vec3(0.0);
}
#endif
#endif
