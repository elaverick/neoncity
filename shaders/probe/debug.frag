#version 460
#extension GL_GOOGLE_include_directive : require
/* The light probes on the screen (EI7a; F10, --probedebug), over the finished scene: the light they give each surface of the floor and
 * the car, on white; or the probes themselves, a ball each, lit as a surface facing that way there would be (one that is off, purple; one asleep, a smaller one). */
#include "common.glsl"
#define PROBE_READ
#include "probe/volumes.glsl"

layout(location = 0) in vec2 vUV;
layout(location = 0) out vec4 outColor;   // over what is there by its a: 0 in its place, 1 none of it
layout(set = 0, binding = 32) uniform sampler2D depthTex;
layout(set = 0, binding = 33) uniform usampler2D gbufTex;
layout(push_constant) uniform Push { int balls; } push;

const float BALL = 0.07;   // m

/* The nearest ball of volume v along d from o within `to`: where, its probe in i, its normal. */
bool ball(int v, vec3 o, vec3 d, inout float to, out int probe, out vec3 n) {
    probe = -1; n = vec3(0.0);
    if (probeVol[v].n.x == 0) return false;
    vec3 s = probeStep(v), q = probeInto(v, o) / s, e = probeTurn(v, d) / s;
    e = mix(e, vec3(1e-6), lessThan(abs(e), vec3(1e-6)));
    vec3 a = -q / e, b = (vec3(probeVol[v].n.xyz) - q) / e, lo = min(a, b), hi = max(a, b);
    float t = max(max(lo.x, max(lo.y, lo.z)), 0.0), end = min(min(hi.x, min(hi.y, hi.z)), to);
    if (t >= end) return false;
    ivec3 c = clamp(ivec3(floor(q + e * (t + 1e-4))), ivec3(0), probeVol[v].n.xyz - 1), way = ivec3(sign(e));
    vec3 next = (vec3(c) + max(vec3(way), 0.0) - q) / e;
    for (int k = 0; k < 160 && t < end; ++k) {
        vec3 m = probePlace(v, c) - o;
        float size = int(probeState[2 * probeIndex(v, c)].w) == PROBE_ASLEEP ? BALL * 0.5 : BALL;
        float along = dot(m, d), off = dot(m, m) - along * along;
        if (off < size * size) {
            float g = along - sqrt(size * size - off);
            if (g > 0.0 && g < to) { to = g; probe = probeIndex(v, c); n = normalize(d * g - m); return true; }
        }
        int ax = next.x < next.y ? (next.x < next.z ? 0 : 2) : (next.y < next.z ? 1 : 2);
        t = next[ax]; next[ax] += abs(1.0 / e[ax]); c[ax] += way[ax];
        if (c[ax] < 0 || c[ax] >= probeVol[v].n[ax]) break;
    }
    return false;
}

void main() {
    ivec2 px = ivec2(gl_FragCoord.xy);
    vec2 ndc = vUV * 2.0 - 1.0;
    vec3 ray = frame.rayBasis[2].xyz + ndc.x * frame.rayBasis[0].xyz - ndc.y * frame.rayBasis[1].xyz, d = normalize(ray);
    vec3 rel = ray * forwardDist(texelFetch(depthTex, px, 0).r);
    uvec2 g = texelFetch(gbufTex, px, 0).xy;
    outColor = vec4(0.0, 0.0, 0.0, 1.0);
    if ((g.y & PG_OFFICE) != 0u) {
        vec3 n = octDecode(g.x);
        if (dot(n, d) > 0.0) n = -n;
        outColor = vec4(EXPOSE(probeLight(probeFrom(rel), n, -d)), 0.0);
    }
    if (push.balls == 0) return;
    float to = length(rel);
    for (int v = 0; v < PROBE_VOLUMES; ++v) {
        int probe;
        vec3 n;
        if (!ball(v, probeEye.xyz - probeVol[v].shift.xyz, d, to, probe, n)) continue;
        vec4 e = textureLod(probeIrr, probeUV(probe, n, PROBE_IRR), 0.0);
        outColor = vec4(e.a > 0.0 ? EXPOSE(e.rgb) : vec3(0.10, 0.0, 0.14), 0.0);
    }
}
