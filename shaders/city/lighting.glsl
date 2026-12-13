// Part of shaders/city.frag, which includes the parts in order: lighting: ambient, lamps, shopfronts, ray-traced shadow lookups, pane sheen.

/* ======================================================================
 * Lighting: street lamps and lit shopfronts come from the chunk's light
 * table, built from the same plan as the geometry, so light pools sit
 * exactly under the lamp heads and shop spill matches the lit storefronts.
 * ==================================================================== */

// The cities' cloud over the fragment being shaded (common.glsl skyCover): the includer sets it.
float gSkyCover = 1.0;
float gShadowFade = 1.0;         // 1: unshadowed (shadows off, or faded out with distance): the ray-traced shadows below

/* With LIGHTING_RELIEF (city.frag), a surface lit with its relief in depth (pbr.glsl:
 * pbrGrainRelief, between reliefLightsOn and reliefLightsOff) shadows itself: its ribs and
 * slats keep each light from the troughs behind them, by how much of the height map stands
 * between where the eye's ray met the relief and the light (reliefShadow; 1 when no relief
 * surface is being lit). */
#ifdef LIGHTING_RELIEF
float reliefShadow(vec3 L);
#define RELIEF_SHADOW(L) reliefShadow(L)
#else
#define RELIEF_SHADOW(L) 1.0
#endif

/* The sky the shadow passes traced by day for this pixel's surface (DL2:
 * shadow_trace.comp traceSky; -1: none), and how much of the bounce isn't
 * shut off close by; skyFromVis reads them from a pixel's shadow results.
 * cityOpenHere: the share of the sky a surface facing n, h metres above its
 * ground, sees: the traced one, faded to cityOpen's estimate from SHADOW_FADE
 * to SHADOW_FAR (gShadowFade) and through the twilight (skyTraceWeight).
 * Its `ao` scales the bounce: what is round a surface is lit about as it is,
 * so where the traced sky is less than cityOpen's street-level estimate
 * (SKY_BOUNCE_REF) the bounce off it falls too, as a softer power (deep in a
 * canyon or under a vault the light dies away, rather than the bounce
 * standing in flat for the sky), and less again near what shuts it in. */
const float SKY_BOUNCE_REF = 0.45;
float gSkyOpen = -1.0, gSkyAo = 1.0;
void skyFromVis(uint w) {
    if ((w & SH_SKY) != 0u) { gSkyOpen = skyVisOf(w); gSkyAo = skyAoOf(w); }
}
float cityOpenHere(vec3 n, float h, out float ao) {
    float open = cityOpen(n, h);
    ao = 1.0;
    if (gSkyOpen >= 0.0) {
        float w = (1.0 - gShadowFade) * skyTraceWeight();
        open = mix(open, gSkyOpen, w);
        ao = mix(1.0, (0.3 + 0.7 * gSkyAo) * clamp(sqrt(gSkyOpen / SKY_BOUNCE_REF), 0.15, 1.2), w);
    }
    return open;
}

/* The light all round, at h metres above the ground: the night's fill and
 * bounce, and the daylight (cityAmbient) but for its sun side (daySun), which
 * cityLights adds as a light (addDaySun). What lights itself without them (a
 * lobby's room) goes without it, as indoors it should. */
vec3 ambientLight(vec3 n, float h) {
    float ao, open = cityOpenHere(n, h, ao);
    return cityAmbient(n, h, gSkyCover, open, ao, 0.0);
}

/* Specular lobes. Procedural materials use a normalised Blinn-Phong lobe
 * (shin, specK) and pass rough < 0. Authored PBR materials pass rough >= 0
 * and get GGX (Trowbridge-Reitz distribution, height-correlated Smith
 * visibility, Schlick Fresnel, alpha = rough^2) with F0 = specK. Lighting here
 * leaves the 1/pi out of Lambert diffuse (diffuse is alb * E), so the GGX
 * lobe carries a factor of pi to stay in the same units. The isotropic lobe
 * is brdf.glsl's, which the interior baker shades with too. */
#include "brdf.glsl"
float ggxSpec(vec3 n, vec3 L, vec3 V, float alpha, float f0, float ndl) {
    vec3 H = normalize(L + V);
    float ndh = max(dot(n, H), 0.0), ndv = max(dot(n, V), 1e-4), vdh = max(dot(V, H), 0.0);
    float a2 = max(alpha * alpha, 1e-6);
    float D;
    vec3 tv = V - n * dot(n, V);   // the view direction across the surface
    float s = 1.0 + (gStreak - 1.0) * smoothstep(0.2, 0.7, length(tv));
    if (s > 1.001) {
        // Anisotropic GGX, wider along the view direction and narrower across
        // it (same area): rain-slicked streets streak lights toward the viewer.
        vec3 t = normalize(tv), b = cross(n, t);
        float ax = min(alpha * s, 1.0), ay = max(alpha / s, 1e-3);
        vec3 h = vec3(dot(H, t) / ax, dot(H, b) / ay, ndh);
        float q = dot(h, h);
        D = 1.0 / (PI * ax * ay * q * q);
    } else {
        D = brdfGgxD(ndh, a2);
    }
    return PI * D * brdfSmithVis(ndl, ndv, a2) * brdfSchlick(f0, vdh) * ndl;
}

float specLobe(vec3 n, vec3 L, vec3 V, float shin, float specK, float rough, float ndl) {
    if (rough >= 0.0) return ggxSpec(n, L, V, max(rough * rough, 0.002), specK, ndl);
    vec3 H = normalize(L + V);
    return pow(max(dot(n, H), 0.0), shin) * specK * ndl * (shin + 8.0) / 25.0;
}

// envBRDF (the split-sum environment BRDF) is brdf.glsl's.

// With LIGHTING_FOR_GRASS, each light also goes to the includer's
// grassThinLight (shaders/grass/blade.frag): its direction L and the light it
// throws square on to it, c, for a thin blade's own terms (its face turned
// to or from it, the light through it, its sheen).
#ifdef LIGHTING_FOR_GRASS
void grassThinLight(vec3 L, vec3 c);
#define GRASS_THIN(L, c) grassThinLight(L, c)
#else
#define GRASS_THIN(L, c)
#endif

void addLamp(vec3 p, vec3 n, vec3 V, float shin, float specK, float rough, vec3 lpos, vec3 lcol,
             inout vec3 diff, inout vec3 spec) {
    vec3 l = lpos - p;
    // the beam below the head, and a spill all round it (the glowing bowl, light
    // scattered off the wet street) that carries up the columns and facades
    float att = lampFalloff(l);
    if (att <= 0.0) return;
    vec3 L = normalize(l);
    float ndl = max(dot(n, L), 0.0);
    GRASS_THIN(L, lcol * att);
    diff += lcol * att * ndl;
    spec += lcol * att * specLobe(n, L, V, shin, specK, rough, ndl);
}

// A flare's fire (flameFalloff): all round it, no beam or pool.
void addFlame(vec3 p, vec3 n, vec3 V, float shin, float specK, float rough, vec3 lpos, vec3 lcol,
              inout vec3 diff, inout vec3 spec) {
    vec3 l = lpos - p;
    float att = flameFalloff(l);
    if (att <= 0.0) return;
    vec3 L = normalize(l);
    float ndl = max(dot(n, L), 0.0);
    GRASS_THIN(L, lcol * att);
    diff += lcol * att * ndl;
    spec += lcol * att * specLobe(n, L, V, shin, specK, rough, ndl);
}

// Coloured light thrown onto the sidewalk and street by a lit shopfront. The
// storefront is a large source: for GGX its size widens the lobe (alpha grows
// by its ~1.5 m half-width over twice the distance, as for a sphere light), so
// the sheen spreads like a reflection of the window, not a point highlight.
void addShop(vec3 p, vec3 n, vec3 V, float specK, float rough, vec3 lpos, vec3 col, inout vec3 diff, inout vec3 spec) {
    vec3 l = lpos - p;
    float d = length(l);
    if (d > 12.0) return;
    vec3 L = l / max(d, 1e-3);
    float ndl = max(dot(n, L), 0.0);
    vec3 c = col * shopFalloff(d);
    GRASS_THIN(L, c * 0.65);   // its wrapped share (0.35) is the glow all round, not from its direction
    diff += c * (0.35 + 0.65 * ndl);
    if (rough >= 0.0) spec += c * ggxSpec(n, L, V, min(max(rough * rough, 0.002) + 0.75 / max(d, 0.5), 1.0), specK, ndl);
    else spec += c * specK * 0.6;
}

/* A street vendor's light (NB6: common.glsl vendorFalloff): from the nearest
 * point on a tube, from a lamp, a flame, or a neon square, which lights what
 * is in front of it most (wrapping a little round, as a sign's glow does).
 * Its size widens the GGX lobe, as addShop's pane does, so a tube's sheen on
 * the wet street and the counter runs along it rather than sitting as a dot. */
void addVendor(vec3 p, vec3 n, vec3 V, float shin, float specK, float rough, vec3 lp, uint w, vec3 col,
               inout vec3 diff, inout vec3 spec) {
    vec3 l = vendorPoint(lp, w, p) - p;
    float d = length(l);
    float att = vendorFalloff(w, d);
    if (att <= 0.0) return;
    vec3 L = l / max(d, 1e-4);
    float ndl = max(dot(n, L), 0.0);
    uint k = vendorKind(w);
    if (k == VL_NEON) att *= 0.25 + 0.75 * max(dot(-L, vendorWay(w)), 0.0);   // in front of the sign
    vec3 c = col * att;
    GRASS_THIN(L, c);
    diff += c * ndl;
    if (rough >= 0.0) {
        float grow = k == VL_TUBE || k == VL_NEON ? 0.5 * max(vendorLen(w), 0.1) / max(d, 0.3) : 0.0;
        spec += c * ggxSpec(n, L, V, min(max(rough * rough, 0.002) + grow, 1.0), specK, ndl);
    } else spec += c * specLobe(n, L, V, shin, specK, -1.0, ndl);
}

/* Facade faces are numbered within their section, round the outline. The
 * cell (window bay or 6 m shop bay) that wraps a convex corner is keyed as
 * the next face's first cell, so both windows of a corner room or shop look
 * into the same space. */
ivec2 cornerKey(int face, int next, bool endShare, int idx, int last) {
    return (endShare && idx >= last && last > 0) ? ivec2(next, 0) : ivec2(face, idx);
}

// Storefronts are 6 m bays along each ground-floor face (city_shop_hash in src/city/city.c).
uint shopHash(uint seed, int section, int face, int next, bool endShare, float along, float faceW) {
    ivec2 k = cornerKey(face, next, endShare, int(floor(along / 6.0)), int(floor((faceW - 0.01) / 6.0)));
    return hash3i(WORLD_SEED ^ 0x5B0Au, int(seed), section * 64 + k.x, k.y);
}

/* Ray-traced shadows (common.glsl). shadow_denoise.comp leaves soft shadows
 * for the most important lights of the surface the prepass saw at this pixel;
 * shadowsBegin (in main) reads them and checks they are this surface's. Any
 * other light bright enough to matter, and every light on a surface the
 * prepass didn't draw (glass, veils, a triangle's edge that misses sample 0),
 * gets a hard shadow traced here, to the middle of its emitter.
 *
 * With SLOT_SHADOWS and LIGHTING_FOR_GRASS (the grass's blades:
 * shaders/grass/blade.frag) the slots are read but nothing is traced: the
 * includer sets gSlotsOurs, gSlotIds, gSlotVis and gShadowFade itself (the
 * slots of the ground at a blade's root), and a light the slots don't hold is
 * unshadowed.
 *
 * With LIGHTING_FOR_LAND (the land beside the city: shaders/terrain/terrain.frag)
 * the includer sets the slots up too (landSlots), and with RT_SHADOWS traces
 * the rest here, as city.frag does. */
#ifdef RT_SHADOWS
#define SLOT_SHADOWS 1
layout(set = SCENE_SET, binding = 5) uniform accelerationStructureEXT tlas;
#endif
#ifdef SLOT_SHADOWS
layout(set = SCENE_SET, binding = 6) uniform usampler2D shadowIdsTex;   // shadow_trace.comp: slot light ids
layout(set = SCENE_SET, binding = 7) uniform usampler2D shadowVisTex;   // shadow_denoise.comp: slot visibility
uvec4 gSlotIds = uvec4(0u), gSlotVis = uvec4(0u);
bool  gSlotsOurs = false;        // the slots at this pixel were made for this surface
vec3  gGeoN = vec3(0.0, 1.0, 0.0);
uint  gShadowCull = RT_MASK_LAMPS;   // instance mask (src/render/rt.h)
float gFwd, gFwdTol;             // this fragment's forward distance, and how near a slot's must be to be ours
#endif

#if !defined(LIGHTING_FOR_GRASS) && !defined(LIGHTING_FOR_LAND)
void shadowsBegin() {
#ifdef RT_SHADOWS
    float fwd = dot(vRel, frame.camFwd.xyz);
    float tol = fwidth(fwd) * 1.5 + fwd * 0.002 + 0.01;   // the slots are for sample 0; this fragment is at the pixel's centre
    gFwd = fwd; gFwdTol = tol;
    gGeoN = normalize(vNrm);
    gShadowCull = vParams.x == MAT_LITTER ? RT_MASK_LAMPS & ~RT_MASK_LITTER : RT_MASK_LAMPS;   // litter's own shape moves (city.vert)
    if (!shadowsOn()) return;
    gShadowFade = smoothstep(SHADOW_FADE, SHADOW_FAR, length(vRel));
    ivec2 px = ivec2(gl_FragCoord.xy);
    gSlotVis = texelFetch(shadowVisTex, px, 0);
    gSlotsOurs = (gSlotVis.w & SH_VALID) != 0u && (gSlotVis.w & 0xFFFFu) == vChunk && abs(uintBitsToFloat(gSlotVis.z) - fwd) < tol;
    if (gSlotsOurs) gSlotIds = texelFetch(shadowIdsTex, px, 0);
    // the sky by day: this pixel's, or (at an edge the prepass's sample 0 missed) a neighbour's on this surface
    if (gSlotsOurs) {
        skyFromVis(gSlotVis.w);
        // ...averaged over the 3x3 round it on this surface: its share is stored in 8 bits and its near occlusion in 5,
        // each rounded with a dither (shadow_denoise.comp skyFilter), which where little sky is seen (under a gallery,
        // eaves, a porch) is a step of several percent: the dither's diagonal hatch crawled with the eye (the user,
        // 2026-12-13). The dither balances over a 3x3, so the mean takes it out.
        if (gShadowFade < 1.0 && skyTraceOn() && (gSlotVis.w & SH_SKY) != 0u) {
            float so = gSkyOpen, sa = gSkyAo, sn = 1.0;
            for (int j = -1; j <= 1; ++j)
                for (int i = -1; i <= 1; ++i) {
                    if (i == 0 && j == 0) continue;
                    uvec4 v = texelFetch(shadowVisTex, px + ivec2(i, j), 0);
                    if ((v.w & (SH_VALID | SH_SKY)) != (SH_VALID | SH_SKY) || (v.w & 0xFFFFu) != vChunk || abs(uintBitsToFloat(v.z) - fwd) >= tol * 2.0) continue;
                    so += skyVisOf(v.w); sa += skyAoOf(v.w); sn += 1.0;
                }
            gSkyOpen = so / sn; gSkyAo = sa / sn;
        }
    }
    else if (gShadowFade < 1.0 && skyTraceOn()) {
        const ivec2 NB[4] = ivec2[](ivec2(1, 0), ivec2(-1, 0), ivec2(0, 1), ivec2(0, -1));
        for (int i = 0; i < 4 && gSkyOpen < 0.0; ++i) {
            uvec4 v = texelFetch(shadowVisTex, px + NB[i], 0);
            if ((v.w & SH_VALID) != 0u && (v.w & 0xFFFFu) == vChunk && abs(uintBitsToFloat(v.z) - fwd) < tol * 2.0) skyFromVis(v.w);
        }
    }
#endif
}
#endif

#ifdef RT_SHADOWS
// 1 if nothing stands between this fragment (p, chunk-local) and the middle of the light's emitter.
float traceShadow(vec3 p, vec3 lp, uint w) {
    vec3 e = emitterCentre(lp, w, p) + gC.origin.xyz;
    vec3 nn = dot(gGeoN, e - vRel) >= 0.0 ? gGeoN : -gGeoN;
    vec3 o = vRel + nn * (0.01 + length(vRel) * 2e-4);
    vec3 toE = e - o;
    float len = length(toE);
    rayQueryEXT q;
    rayQueryInitializeEXT(q, tlas, gl_RayFlagsTerminateOnFirstHitEXT | gl_RayFlagsOpaqueEXT, gShadowCull, o, 0.0, toE / len, max(len - 0.02, 0.0));
    while (rayQueryProceedEXT(q)) {}
    return rayQueryGetIntersectionTypeEXT(q, true) == gl_RayQueryCommittedIntersectionNoneEXT ? 1.0 : 0.0;
}
#endif

// How much of light record w (at lp, chunk-local) reaches this fragment.
float shadowVis(vec3 p, vec3 n, vec3 V, vec3 lp, uint w) {
#ifdef SLOT_SHADOWS
    if (gShadowFade >= 1.0 || !castsShadow(w)) return 1.0;
    float v = -1.0;
    if (gSlotsOurs) {
        uint id = lightId(gC.info.xy, lp, w);
        for (int k = 0; k < SHADOW_SLOTS; ++k)
            if (((gSlotIds[k >> 1] >> (16u * uint(k & 1))) & 0xFFFFu) == id) v = float((gSlotVis[k >> 2] >> (8u * uint(k & 3))) & 255u) / 255.0;
        if (v < 0.0 && (gSlotVis.w & SH_OVERFLOW) == 0u) return 1.0;   // too faint here to show a shadow
    }
#ifdef RT_SHADOWS
    if (v < 0.0) v = lightImportance(p, n, V, lp, w) < LIGHT_NEGLIGIBLE ? 1.0 : traceShadow(p, lp, w);
#else
    if (v < 0.0) v = 1.0;
#endif
    return mix(v, 1.0, gShadowFade);
#else
    return 1.0;
#endif
}

/* How much of a lobby's ceiling panels' light reaches this fragment: the mean
 * of its ceiling slots (shadow_trace.comp: traceCeiling). A fragment the
 * prepass didn't see at sample 0 (the floor at a desk's edge) borrows a
 * neighbouring pixel's slots if they are its surface's, else is unshadowed. */
float ceilingVis() {
#if defined(RT_SHADOWS) && !defined(LIGHTING_FOR_GRASS) && !defined(LIGHTING_FOR_LAND)
    if (gShadowFade >= 1.0) return 1.0;
    uvec4 ids = gSlotIds, vis = gSlotVis;
    bool ours = gSlotsOurs;
    const ivec2 NB[4] = ivec2[](ivec2(1, 0), ivec2(-1, 0), ivec2(0, 1), ivec2(0, -1));
    for (int i = 0; i < 4 && !ours; ++i) {
        ivec2 q = ivec2(gl_FragCoord.xy) + NB[i];
        vis = texelFetch(shadowVisTex, q, 0);
        ours = (vis.w & SH_VALID) != 0u && (vis.w & 0xFFFFu) == vChunk && abs(uintBitsToFloat(vis.z) - gFwd) < gFwdTol * 2.0;
        if (ours) ids = texelFetch(shadowIdsTex, q, 0);
    }
    if (!ours) return 1.0;
    float sum = 0.0, cnt = 0.0;
    for (int k = 0; k < SHADOW_SLOTS; ++k) {
        uint id = (ids[k >> 1] >> (16u * uint(k & 1))) & 0xFFFFu;
        if (id < CEIL_ID || id >= CEIL_ID + uint(CEIL_SLOTS)) continue;
        sum += float((vis[k >> 2] >> (8u * uint(k & 3))) & 255u) / 255.0;
        cnt += 1.0;
    }
    return cnt > 0.0 ? mix(sum / cnt, 1.0, gShadowFade) : 1.0;
#else
    return 1.0;
#endif
}

/* How much of the daylight's sun side (daySun) reaches a surface facing n, h
 * metres above its ground: its slot (SUN_ID: shadow_trace.comp traceSun), or
 * on a surface whose slots aren't there (glass, a veil, a triangle's edge
 * sample 0 missed) a neighbour's on the same surface, else the share of the
 * sky it sees (cityOpenHere), which is all it gets from SHADOW_FADE to
 * SHADOW_FAR on (gShadowFade) and on the proxies. */
float daySunVis(vec3 n, float h) {
    float ao, open = cityOpenHere(n, h, ao);
#ifdef SLOT_SHADOWS
    if (gShadowFade >= 1.0) return open;
    uvec4 ids = gSlotIds, vis = gSlotVis;
    bool ours = gSlotsOurs;
#if !defined(LIGHTING_FOR_GRASS) && !defined(LIGHTING_FOR_LAND)
    const ivec2 NB[4] = ivec2[](ivec2(1, 0), ivec2(-1, 0), ivec2(0, 1), ivec2(0, -1));
    for (int i = 0; i < 4 && !ours; ++i) {
        ivec2 q = ivec2(gl_FragCoord.xy) + NB[i];
        vis = texelFetch(shadowVisTex, q, 0);
        ours = (vis.w & SH_VALID) != 0u && (vis.w & 0xFFFFu) == vChunk && abs(uintBitsToFloat(vis.z) - gFwd) < gFwdTol * 2.0;
        if (ours) ids = texelFetch(shadowIdsTex, q, 0);
    }
#endif
    if (!ours || (ids.x & 0xFFFFu) != SUN_ID) return open;
    return mix(float(vis.x & 255u) / 255.0, open, gShadowFade);
#else
    return open;
#endif
}

/* The daylight's sun side (daySun) as a light, shadowed (daySunVis): Lambert,
 * the lobe (widened by the cone it comes from, so the deck's bright side
 * gives the wet street a broad sheen towards it, not a sun's spark), and the
 * relief's own shadows. gDaySun false (indoors: an arcology's floor; the
 * land, which takes its own daylight; the lights' debug view) leaves it out;
 * gSunDiff keeps what it threw on the surface last. */
#ifdef LIGHTING_FOR_LAND
bool gDaySun = false;
#else
bool gDaySun = true;
#endif
vec3 gSunDiff = vec3(0.0);
void addDaySun(vec3 p, vec3 n, vec3 V, float shin, float specK, float rough, inout vec3 diff, inout vec3 spec) {
    gSunDiff = vec3(0.0);
    if (!gDaySun) return;
    DaySun s = daySun(gSkyCover);
    if (s.light.g <= 1e-6) return;   // night
    float vis = daySunVis(n, p.y - gBase);
    GRASS_THIN(s.dir, s.light * vis);
    float ndl = dot(n, s.dir);
    if (ndl <= 0.0) return;
    vis *= RELIEF_SHADOW(s.dir);
    if (vis <= 0.0) return;
    vec3 c = s.light * vis;
    gSunDiff = c * ndl;
    diff += gSunDiff;
    if (rough >= 0.0) spec += c * ggxSpec(n, s.dir, V, min(max(rough * rough, 0.002) + 0.5 * s.cone, 1.0), specK, ndl);
    else spec += c * specLobe(n, s.dir, V, min(shin, 2.0 / max(s.cone * s.cone, 1e-4)), specK, -1.0, ndl);
}

// rough < 0: procedural Blinn-Phong (shin, specK); rough >= 0: GGX with F0 = specK.
void cityLights(vec3 p, vec3 n, vec3 V, float shin, float specK, float rough, inout vec3 diff, inout vec3 spec) {
    addDaySun(p, n, V, shin, specK, rough, diff, spec);
    int base = gC.info.z;
    if (!lightsReach(base, p.y, p.y - gBase)) return;
    vec4 hdr = uintBitsToFloat(lightRec[base]);
    ivec2 t = clamp(ivec2(floor((p.xz - hdr.xy) * hdr.zw)), ivec2(0), ivec2(3));
    int ti = t.y * 4 + t.x;
    uint tile = lightRec[base + 1 + (ti >> 2)][ti & 3];
    int first = base + int(tile >> 16), count = int(tile & 0xFFFFu);
    for (int i = 0; i < count; ++i) {
        uvec4 r = lightRec[first + i];
        vec3 lp = uintBitsToFloat(r.xyz);
        uint type = r.w & 3u;
        bool flame = isFlame(r.w);
        vec3 l = lp - p;
        bool vend = isVendorLight(r.w);
        float reach = flame ? FLAME_REACH : vend ? vendorReach(r.w) + 0.5 * vendorLen(r.w) : type < 2u ? 34.0 : 12.0;
        if (dot(l, l) > reach * reach) continue;   // out of its reach (addLamp, addShop, addFlame)
        if (vendorLightOff(r)) continue;   // SF4: a shut vendor's lights (after the reach: a house's reads the clock)
        float vis = shadowVis(p, n, V, lp, r.w);
        if (vis <= 0.0) continue;
        vis *= RELIEF_SHADOW(normalize(l));
        if (vis <= 0.0) continue;
        if (vend) addVendor(p, n, V, shin, specK, rough, lp, r.w, vendorLightColor(r.w, gTime) * vis, diff, spec);
        else if (flame) addFlame(p, n, V, shin, specK, rough, flameLightPos(lp, r.w, gTime), flameLightColor(r.w, gTime) * vis, diff, spec);
        else if (type < 2u) addLamp(p, n, V, shin, specK, rough, lp, lampColor(int(type)) * lampState(r.w >> 2, gTime) * vis, diff, spec);
        else addShop(p, n, V, specK, rough, lp, (type == 2u ? shopColor(r.w) : LOBBY_SPILL) * vis, diff, spec);
    }
}

// The sea of signs here: its colour across the city, and how thick they are (0..1).
vec3 neonHue(vec3 w) { return mix(vec3(1.0, 0.1, 0.5), vec3(0.1, 0.8, 1.0), smoothstep(0.3, 0.7, vnoise(w.xz / 23.0, 0xB0B0u))); }
float neonDensity(vec3 w) { return smoothstep(0.35, 0.8, vnoise(w.xz / 17.0 + 7.3, 0xB0B1u)); }

// Soft coloured light from the sea of signs, strongest near street level.
vec3 neonBounce(vec3 w, float h) { return neonHue(w) * neonDensity(w) * exp(-h / 14.0) * 0.035; }

/* Pane sheen: a soft, blurred reflection that gives glass its presence where
 * screen-space reflections can't reach (glass seen near head-on reflects the
 * street behind the camera, which isn't on screen). A view-dependent gradient
 * (the dark street below, a glowing band of the lit facades across the way,
 * the sodium-lit overcast above) plus soft blooms where the street lamps
 * nearby would reflect. Strongest head-on, it fades out as the
 * reflected ray turns toward the screen and SSR takes over (ssr.comp), so the
 * two never double up. Added on top of the pane: it shows on dark windows and
 * is drowned out by lit rooms, as real night glass is. */
vec3 paneSheen(vec3 p, vec3 n, vec3 V) {
    vec3 R = reflect(-V, n);
    float reach = 1.0 - smoothstep(-0.3, 0.1, dot(R, frame.camFwd.xyz));   // SSR's own cut-off, inverted
    if (reach <= 0.0) return vec3(0.0);
    float F = glassFresnel(n, V);

    // the gradient: street, facades across, overcast (blurred: low frequencies only)
    float az = atan(R.z, R.x);
    float across = smoothstep(-0.35, -0.02, R.y) * (1.0 - smoothstep(0.05, 0.45, R.y));
    float rhythm = 0.55 + 0.45 * vnoise(vec2(az * 9.0 + gWorld.x * 0.03, 0.0), 0x5EE1u);
    vec3 c = mix(vec3(0.010, 0.010, 0.013), CLOUD_DECK * 0.8, smoothstep(0.0, 0.5, R.y))
           + vec3(0.11, 0.085, 0.06) * across * rhythm
           + neonBounce(gWorld, p.y - gBase) * 4.0 * across;

    // soft blooms of the street lamps nearby, where they'd reflect
    int base = gC.info.z;
    if (base >= 0 && p.y - gBase < 40.0) {
        vec4 hdr = uintBitsToFloat(lightRec[base]);
        ivec2 t = clamp(ivec2(floor((p.xz - hdr.xy) * hdr.zw)), ivec2(0), ivec2(3));
        int ti = t.y * 4 + t.x;
        uint tile = lightRec[base + 1 + (ti >> 2)][ti & 3];
        int first = base + int(tile >> 16), count = int(tile & 0xFFFFu);
        for (int i = 0; i < count; ++i) {
            uvec4 r = lightRec[first + i];
            // Shop and lobby lights stand in for the glow spilling out of the
            // glass, not for anything you could see: they'd reflect as balls
            // of light floating at chest height. (Vendors' and houses' are type 3: never here.)
            uint type = r.w & 3u;
            if (type >= 2u) continue;
            vec3 l = uintBitsToFloat(r.xyz) - p;
            float d = length(l);
            if (dot(l, n) <= 0.0) continue;   // behind the pane
            vec3 lc = isFlame(r.w) ? flameLightColor(r.w, gTime) : lampColor(int(type)) * lampState(r.w >> 2, gTime);
            float k = max(dot(R, l / d), 0.0);
            float bloom = pow(k, 40.0) * 3.0 + pow(k, 6.0) * 0.25;   // a soft core in a wide halo
            c += lc * bloom * 30.0 / (d * d + 30.0);
        }
    }
    return c * F * reach * SHEEN;
}
