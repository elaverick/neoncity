#version 460
#extension GL_GOOGLE_include_directive : require
#extension GL_EXT_nonuniform_qualifier : require   // the screens' adverts (city/signs.glsl)
#extension GL_EXT_control_flow_attributes : require   // a rare, costly branch kept a branch (city/impostors.glsl)
#ifdef RT_SHADOWS
#extension GL_EXT_ray_query : require
#endif
#include "common.glsl"
#ifdef KIT_FRAG
/* The vendors' kit (kit.vert; src/render/kit_gpu.c) has its depth in the prepass: whatever of it stands behind
 * something nearer is thrown away before it is shaded. Only the vines' cards (house.glsl shadeVine) discard and cover
 * some samples: they are out of the prepass and drawn last, so the depth their cut pixels still write hides nothing. */
layout(early_fragment_tests) in;
#endif

layout(location = 0) in vec3 vRel;
layout(location = 1) in vec3 vLocal;
layout(location = 2) in vec3 vNrm;
layout(location = 3) in vec2 vUV;
layout(location = 4) flat in uint  vSeed;
layout(location = 5) flat in uvec4 vParams;
layout(location = 6) flat in uint  vChunk;
layout(location = 7) flat in uint  vFacePack;
layout(location = 8) flat in uint  vAux;
layout(location = 9) in vec3 vLitter;     // litter: ambient occlusion, how soaked (city.vert: litter); the kit's grime
layout(location = 10) in float vBase;     // the ground its heights count from (city.vert)

#ifdef GLASS_PASS
// The kit's glass over the finished scene while an office floor is explored (city/office_glass.glsl): out = outColor + scene * outThrough.
layout(location = 0, index = 0) out vec4 outColor;
layout(location = 0, index = 1) out vec4 outThrough;
vec4 outRefl;
#else
layout(location = 0) out vec4 outColor;
#endif
// Reflection G-buffer for screen-space reflections (ssr.comp): world normal
// x and z, roughness, and the weight of the sky reflection this pixel added
// (zero where nothing reflective was drawn). The first three are multiplied by
// the weight, so the MSAA resolve's average weighs each sample by how much it
// reflects: a pane covering one sample over a matt room keeps its own normal
// (readers divide by the weight: reflSample in common.glsl).
#if defined(CUBE_VIEW)
vec4 outRefl;              // the office's room cube has no reflections of its own
#elif !defined(GLASS_PASS)
layout(location = 1) out vec4 outRefl;
#endif

ChunkGPU gC;
float gTime;
vec3 gWorld;
float gBase;              // world Y of the ground this surface's heights count from: its building's base, or the ground under it
vec4 gRefl = vec4(0.0);   // -> outRefl
float gTransmit = 1.0;    // -> outColor.a: what of the scene behind shows through (the car's glass: house.glsl shadeCar)
vec3 gWinE = vec3(0.0);   // light reaching a window from outside, through its glass: all a dark room has (shadeFacade)

const float SHEEN = 3.5;   // pane sheen strength over glass's physical reflectance (paneSheen)

// Glass marks itself for screen-space reflections: w is the weight its sky
// reflection (envReflection) carries in this pixel's final colour, which the
// reflections pass swaps for the screen's reflection (ssr_apply.frag). Glass is
// a mirror; the negative roughness tells the passes it's glass, not wet ground.
const float GLASS_ROUGH = -1.0;
void glassRefl(vec3 n, float w) { gRefl = vec4(n.x, n.z, GLASS_ROUGH, w); }
// Indoors (a lobby's polished floor) the scene pass adds no sky reflection for
// the screen's to replace (ssr_apply.frag), and the reflection streaks only a little.
const float INDOOR_ROUGH = -3.0;
// The explored office floor's polish where it mirrors the city by the glass: less its roughness. What the scene pass adds there is
// the outside cube's (outside.glsl), which ssr_apply.frag swaps for the screen's.
const float OUTSIDE_ROUGH = -4.0;
float gStreak = 1.0;      // wet surfaces: how far GGX highlights stretch toward the viewer    // chunk-local position + wrapped chunk offset: continuous for noise
// The normal a rough surface's screen-space reflection traces along: its flat
// one. ssr.comp casts one ray a pixel, so tracing along the stone's grain sends
// neighbours' rays scattering and the few that strike a soffit lamp or an LED
// strip come back as specks, a hall of mirrors under every canopy; ssr_apply's
// streak stands in for that roughness instead. Smooth water keeps its ripples.
void ssrRefl(vec3 n, vec3 nFlat, float rough, float w) {
    vec3 r = normalize(mix(n, nFlat, smoothstep(0.08, 0.3, rough)));
    gRefl = vec4(r.x, r.z, rough, w);
}

const float PI = 3.14159265;

/* ======================================================================
 * Small helpers
 * ==================================================================== */

float band(float x, float a, float b, float aa) {
    return smoothstep(a - aa, a + aa, x) * (1.0 - smoothstep(b - aa, b + aa, x));
}

// Integral of a unit-periodic pulse that is 1 on [a,b]; used for box-filtered window masks.
float pulseInt(float x, float a, float b) { return floor(x) * (b - a) + clamp(fract(x), a, b) - a; }
float filteredPulse(float x, float a, float b, float w) {
    w = max(w, 1e-4);
    return clamp((pulseInt(x + 0.5 * w, a, b) - pulseInt(x - 0.5 * w, a, b)) / w, 0.0, 1.0);
}

float hf(uint h, uint k) { return hfloat(hash_combine(h, k)); }
float glyphDist(uint g, vec2 q);   // signs (below)
float segDist(vec2 p, vec2 a, vec2 b);

// Signed distance to a box of half-size b centred on the origin.
float sdBox(vec2 p, vec2 b) { vec2 d = abs(p) - b; return length(max(d, 0.0)) + min(max(d.x, d.y), 0.0); }

#define LIGHTING_RELIEF 1   // the corrugated sheets' relief shadows its own lights (pbr.glsl reliefShadow)
#include "city/lighting.glsl"
#include "city/surface.glsl"
#include "grass/field_city.glsl"   // the field the city's grass blades leave (city/ground.glsl)
#include "city/ground.glsl"
#include "city/rooms.glsl"
#include "city/impostors.glsl"
#include "city/nixie.glsl"
#include "city/lobby.glsl"
#include "city/arcology.glsl"
#include "city/facade.glsl"
#include "city/signs.glsl"
#include "city/litter.glsl"
#include "city/industry.glsl"
#include "city/props.glsl"
#include "city/kit.glsl"
#include "city/house.glsl"
layout(set = 0, binding = 18) uniform sampler2DArray outsideCube;   // the city round the explored office floor (src/render/outside_gpu.c)
#define OUTSIDE_CUBE outsideCube
#include "outside.glsl"
#include "city/office.glsl"

/* ====================================================================== */

void shadePixel() {
#ifdef GLASS_PASS
    outThrough = vec4(0.0);    // (the debug views: opaque)
#endif
    gl_SampleMask[0] = -1;     // glass over real interiors covers fewer samples (paneCoverage)
    gC = chunks[vChunk];
    gTime = frame.camPos.w;
    gWorld = vLocal + vec3(float(gC.info.x & 63) * CHUNK_SIZE, 0.0, float(gC.info.y & 63) * CHUNK_SIZE);
    gBase = vBase;
    gSkyCover = skyCover(vRel);
    gLampDay = lampDaylight(gSkyCover);   // the lamps' photocells (DN7)
    gReliefOff = (uint(frame.shadow.y) & RELIEF_OFF) != 0u;
    shadowsBegin();
    vec3 n = normalize(vNrm);
    uint mat = vParams.x;
    vec3 V = -normalize(vRel);

    // the debug views see the wall behind a vine's card, as the shadows do (shadeVine)
    if (mat == MAT_KIT && (vParams.y & 255u) == PMAT_HVINE && (uint(frame.shadow.y) & (SHADOWS_DEBUG | DAYLIGHT_DEBUG)) != 0u) discard;
    if (mat == MAT_KIT && (vParams.y & 255u) == PMAT_OFFICE && gC.origin.w > 0.5 && (uint(frame.shadow.y) & (SHADOWS_DEBUG | DAYLIGHT_DEBUG)) != 0u) {
        // the office floor being explored, in either view: its own lights' (the lights' view), or what comes in by its glass and the
        // near occlusion (the daylight's), on white
        gOffice = true;
        officeBegin(vLocal);
        vec3 nv = dot(n, V) < 0.0 ? -n : n;
        outColor = vec4((uint(frame.shadow.y) & SHADOWS_DEBUG) != 0u ? officeLit(vLocal, nv, V, vec3(0.6), vec3(0.0), 1.0, 0.0, 0.1, 1.0, 0.0)
                                                                    : vec3(gOffOpen, gOffAo, gOffAo) * frame.exposure.y * 0.5, 1.0);
        outRefl = vec4(0.0);
        return;
    }
    if ((uint(frame.shadow.y) & SHADOWS_DEBUG) != 0u) {
        // shadow debug view (F10): only the light the lamps, shopfronts and lobbies throw on each surface
        vec3 d = vec3(0.0), sp = vec3(0.0);
        gDaySun = false;   // the lights' alone, not the daylight's sun side (the daylight view's)
        cityLights(vLocal, n, V, 1.0, 0.0, -1.0, d, sp);
        if (mat == MAT_INTERIOR && vParams.y != IS_GLASS && vParams.y != IS_LEAF) {
            // and in a lobby, the ceiling panels' light on what faces up or sideways
            vec3 nv = dot(n, V) < 0.0 ? -n : n;
            if (nv.y > -0.5) d += LOBBY_SPILL * (nv.y > 0.5 ? 0.55 : 0.3) * 3.0 * ceilingVis();
        }
        outColor = vec4(d * 0.3 + vec3(0.004), 1.0);
        outRefl = vec4(0.0);
        return;
    }
    if ((uint(frame.shadow.y) & DAYLIGHT_DEBUG) != 0u) {
        // daylight debug view (F10 twice): only the daylight, its terms in false colour (common.glsl cityDaylightDebug)
        vec3 nv = dot(n, V) < 0.0 ? -n : n;
        float ao, open = cityOpenHere(nv, vLocal.y - gBase, ao);
        outColor = vec4(cityDaylightDebug(nv, gSkyCover, open, ao, daySunVis(nv, vLocal.y - gBase)), 1.0);
        outRefl = vec4(0.0);
        return;
    }

    if (mat == MAT_FACADE && officeBand(vSeed, vParams, vLocal.y - vBase)) discard;   // EI4a: the floor behind is drawn itself

    vec3 col;
#ifdef GLASS_PASS
    if ((vParams.y & 255u) == PMAT_OFFICE) col = shadeOffice(vLocal, vRel, n, vUV, vSeed, vParams, vAux);
    else col = shadeCar(vLocal, vRel, n, vUV, vSeed, vParams.y & 255u, vLitter.x);
#else
    if (mat <= MAT_LOT)            col = shadeGround(mat, vLocal, n, V, vUV, vSeed, vParams);
    else if (mat == MAT_FACADE)    col = shadeFacade(vLocal, vRel, n, vUV, vSeed, vParams);
    else if (mat == MAT_TRIM)      col = shadeTrim(vLocal, vRel, n, vUV, vSeed, vParams);
    else if (mat == MAT_ROOF)      col = shadeRoof(vLocal, vRel, n, vUV, vParams);
    else if (mat == MAT_DOOR)      col = shadeDoor(vLocal, vRel, n, vUV, vSeed, vParams);
    else if (mat == MAT_NEON)      col = shadeNeon(vUV, vSeed, vParams, vRel) * signDayGain();
    else if (mat == MAT_METAL)     col = shadeMetal(vLocal, vRel, n, vUV, vParams);
    else if (mat == MAT_EMISSIVE)  col = shadeEmissive(vParams, vSeed);
    else if (mat == MAT_SCREEN)    col = shadeScreen(vUV, vSeed, vParams) * signDayGain();
    else if (mat == MAT_INTERIOR)  col = shadeInterior(vLocal, vRel, n, vUV, vSeed, vParams);
    else if (mat == MAT_LITTER)    col = shadeLitter(vLocal, vRel, n, vUV, vSeed, vParams);
    else if (mat == MAT_ARCOLOGY)  col = shadeArcology(vLocal, vRel, n, vUV, vSeed, vParams);
    else if (mat == MAT_INDUSTRY)  col = shadeIndustry(vLocal, vRel, n, vUV, vSeed, vParams);
    else if (mat == MAT_PROP)      col = shadeProp(vLocal, vRel, n, vUV, vSeed, vParams);
    else if (mat == MAT_KIT)       col = (vParams.y & 255u) == PMAT_HVINE ? shadeVine(vLocal, vRel, n, vUV, vSeed, vParams, vLitter)   // HMv
                                         : (vParams.y & 255u) == PMAT_OFFICE ? shadeOffice(vLocal, vRel, n, vUV, vSeed, vParams, vAux) * officeSeenBy(n)   // EI3
                                         : kitIsCar(vParams.y & 255u) ? shadeCar(vLocal, vRel, n, vUV, vSeed, vParams.y & 255u, vLitter.x)
                                         : kitIsHouse(vParams.y & 255u) ? shadeHouseKit(vLocal, vRel, n, vUV, vSeed, vParams, vLitter.x, vAux, vLitter.z)   // HM4
                                         : shadeKit(vLocal, vRel, n, vUV, vSeed, vParams, vLitter.x, vLitter.y, vLitter.z);
    else if (mat == MAT_HOUSE)     { gHouseStain = vLitter.x; gHouseTag = vFacePack; col = shadeHouse(vLocal, vRel, n, vUV, vSeed, vParams, vAux); }
    else {
        // LED strip: steady or chasing
        float chase = vParams.z == 1u ? 0.25 + 0.75 * step(0.5, fract(vUV.x / 6.0 - gTime * 0.7)) : 1.0;
        col = neonColor(vParams.y) * (6.0 * chase * signDayGain());
    }
#endif

    if (mat == MAT_KIT && (vAux & KIT_AUX_FAR) != 0u && (uint(frame.shadow.y) & VENDOR_DEBUG) != 0u) {
        // --vendor-debug: a bar's far shell, drawn while its near body isn't resident (still baking, or past KIT_DISTANCE)
        outColor = vec4(vec3(1.5, 0.0, 1.5) * frame.exposure.y, 1.0);
        outRefl = vec4(0.0);
        return;
    }
    if ((uint(frame.shadow.y) & RELIEF_DEBUG) != 0u) {
        // --relief debug (PD0): the parallax's layers a pixel stepped, blue few .. red the 32 cap, over the scene in grey
        float k = gRelLayers / 32.0;
        vec3 heat = gRelLayers > 0.0 ? clamp(vec3(1.5 * k - 0.2, 1.0 - 2.0 * abs(k - 0.5), 1.2 - 1.8 * k), 0.0, 1.0) : vec3(0.0);
        float l = dot(col, vec3(0.2126, 0.7152, 0.0722));
        outColor = vec4(gRelLayers > 0.0 ? heat * frame.exposure.y * 0.6 + vec3(l * 0.3) : vec3(l * 0.5), 1.0);
        outRefl = vec4(0.0);
        return;
    }
    if (mat <= MAT_LOT && int(frame.grass.z + 0.5) == GRASS_DEBUG_ALBEDO) {   // --grass-debug albedo: the ground unhazed
        outColor = vec4(col, 1.0);
        outRefl = vec4(0.0);
        return;
    }
    float dist = length(vRel);
    float fog = fogAmount(vRel, dist);
    outColor = vec4(airFog(col, vRel, dist, fog), gTransmit);
    float reflW = gRefl.w * (1.0 - fog);
    outRefl = vec4(gRefl.xyz * reflW, reflW);
#ifdef GLASS_PASS
    outThrough = vec4(gThrough.x >= 0.0 ? gThrough : vec3(gTransmit), 1.0);
#endif
}

EXPOSE_OUT   // main: shadePixel, its colour pre-exposed (common.glsl)
