#ifndef OUTSIDE_GLSL
#define OUTSIDE_GLSL
/* The city round the office floor being explored (explorable interiors EI6; src/render/outside_gpu.c): what a ray that leaves by the
 * floor's glass meets, wherever the eye looks. The includer defines OUTSIDE_CUBE, the sampler2DArray it is in: six faces, +x -x +y -y
 * +z -z, seen from the floor's middle (frame.outside.xyz, camera-relative), rgb the light from there in the engine's units with its
 * haze and clouds, a one over how far off it is (0 the sky). */

vec3 outsideAt(vec3 d) {   // where on it the direction d is
    vec3 a = abs(d);
    int ax = a.x > max(a.y, a.z) ? 0 : a.y > a.z ? 1 : 2;
    float s = d[ax] < 0.0 ? -1.0 : 1.0;
    return vec3(vec2(-s * d[(ax + 1) % 3], -d[(ax + 2) % 3]) / max(a[ax], 1e-6) * 0.5 + 0.5, float(ax * 2 + (d[ax] < 0.0 ? 1 : 0)));
}

/* The light that comes along -dir to the camera-relative point rel, on the floor. The cube is seen from the floor's middle, so the ray
 * is followed to where it meets the sphere as far off as what the cube shows there, a few times over: a wall across the street moves
 * against the towers behind it as it should. */
vec3 outsideLook(vec3 rel, vec3 dir) {
    if (frame.outside.w <= 0.0) return envReflection(dir);
    vec3 o = rel - frame.outside.xyz, d = dir;
    float b = dot(o, dir), oo = dot(o, o), least = sqrt(oo) + 0.5;
    ivec2 size = textureSize(OUTSIDE_CUBE, 0).xy;
    for (int i = 0; i < 3; ++i) {
        vec3 q = outsideAt(d);
        float r = 1.0 / max(texelFetch(OUTSIDE_CUBE, ivec3(clamp(ivec2(q.xy * vec2(size)), ivec2(0), size - 1), int(q.z)), 0).a, 2e-5);
        r = max(r, least);
        d = o + dir * (sqrt(max(b * b + r * r - oo, 0.0)) - b);
    }
    return textureLod(OUTSIDE_CUBE, outsideAt(d), 0.0).rgb;
}
#endif
