// Part of shaders/city.frag, which includes the parts in order: the office floors: their furniture, fittings and rooms.

/* ======================================================================
 * The office floors (explorable interiors; src/gen/pmodel_office.c,
 * tools/office_pack.py): kit modules of one kit material, PMAT_OFFICE, the
 * vertex's piece (vAux) saying what it is (OM_*, src/gen/pmodel.h). An
 * instance's part picks a model's look (its liveries' materials follow one
 * another), a card's or a book's cell of the printed matter, a screen's of
 * what it shows, a plain box's finish (OFFICE_PLAIN_*) or a light's
 * temperature; its flags' first bit is whether it is lit.
 *
 * The floor being explored (EI4a) is lit by its own fittings from its own
 * table (office_light.glsl, src/app/office_floor.c), as its impostor shows
 * them on, each shadowed by the rays of shadow_trace.comp, and by the sun or
 * the moon where one comes in by a window; and by its light probes (EI7:
 * probe/volumes.glsl) with all the rest: what those send on from wall to wall,
 * and what the city sends in by the glass. Without ray tracing there are no
 * probes: a stand-in for the bounce is worked out once for each part of the
 * floor, and one for the city's light. The furniture's test set (NeonCity --furniture) has no table: it
 * is lit as the interior bakes' calibration room, 1.2 m panels on a 3.6 m
 * grid, 4000 K, at the lobbies' level (docs/interior-impostors.md, section
 * 16). No rain and no street lamp comes into either.
 *
 * The surfaces are the bakes' colours (src/office/kit.c) with authored grain
 * over them, kept but worn: a floor polished for years and scuffed along its
 * ways, scuffed walls stained from the ceiling, dust on what hangs from it.
 * ==================================================================== */

#include "office_light.glsl"
#include "city/finish.glsl"

#include "office_tables.glsl"
#if defined(RT_SHADOWS) || defined(PROBE_LIT)   // (PROBE_LIT: the room cube's pass, which has them without the screen's shadows)
#define PROBE_READ
#include "probe/volumes.glsl"
#endif

/* ------------------------------------------------ the test set's light --- */

// The ceiling's panels over p as seen along R from it: the share of a cone as wide as the roughness makes it that they fill.
float officePanels(vec3 R, float up, float rough) {
    if (R.y < 0.02) return 0.0;
    vec2 q = abs(fract((gWorld.xz + R.xz / R.y * up) / 3.6) - 0.5) * 3.6;   // metres from the nearest panel's middle
    float w = max(rough * rough * up / R.y * 1.5, 0.02);
    vec2 in_ = clamp((0.6 - q) / w + 0.5, 0.0, 1.0);
    return mix(in_.x * in_.y, 1.0 / 9.0, clamp(w / 3.6, 0.0, 1.0)) * smoothstep(0.02, 0.2, R.y);
}

vec3 officeTestLight(vec3 p, vec3 n, vec3 V, vec3 alb, vec3 f0, float rough, float ao) {
    vec3 L = kelvin(4000.0) * 1.35;
    float E = n.y > 0.0 ? mix(0.30, 0.55, n.y) : mix(0.30, 0.14, -n.y);   // as shadeInterior's
    vec3 R = reflect(-V, n);
    float up = max(2.8 - (p.y - gBase), 0.3), ndv = max(dot(n, V), 1e-4);
    // the panels at their own brightness against the room's walls and floor
    vec3 env = L * mix(mix(0.10, 0.17, smoothstep(-0.3, 0.6, R.y)), 4.0 / 1.35, officePanels(R, up, rough));
    float bias = envBRDF(0.0, rough, ndv);
    vec3 F = f0 * (envBRDF(1.0, rough, ndv) - bias) + bias;
    float occ = clamp(ao * 1.5 - 0.1, 0.0, 1.0);
    return alb * L * E * ao + env * F * occ;
}

/* ------------------------------------------------------- a floor's light --- */

bool gOffice = false;           // this surface is of the floor being explored,
int  gOffBase = 0;              // its light table's place,
OfficeTable gOff;               // what that says of the floor,
vec3 gOffP = vec3(0.0);         // and where on it this is (officePlate)
uvec4 gOffIds = uvec4(0u), gOffVis = uvec4(0u);
bool gOffSlots = false;         // its shadow slots, this pixel's or a neighbour's on the same surface
float gOffOpen = 0.0, gOffAo = 1.0;   // how much of what it faces is glass it can see, and how little shuts it in close by
bool gOffProbes = false;        // it has light probes round it: of volume gOffVol, in whose scene it is at gOffAt
int  gOffVol = -1;
vec3 gOffAt = vec3(0.0);

/* Reads what the shadow passes traced for this surface (shadow_trace.comp traceOffice): a pixel whose first sample was
 * another surface's borrows a neighbour's. The glass and the near occlusion come from two rays a pixel, stored in a few
 * bits with a dither: averaged over the 3 x 3 round it. */
void officeBegin(vec3 p) {
    gOffBase = gC.info.z;
    gOff = officeTable(gOffBase);
    gOffP = officePlate(gOff, p);
    gOffOpen = officeBounce(gOffBase, gOff, gOffP).w;
    gOffAo = 1.0;
    if (gC.origin.w > 1.5) return;   // seen from outside (EI9d): by its table alone
#ifdef PROBE_READ
    if (probeInfo.y != 0u) {
        gOffAt = probeFrom(p + gC.origin.xyz);
        gOffVol = probeVolumeOf(gOffAt);
        gOffProbes = probeThere(gOffVol);
    }
#endif
#ifdef RT_SHADOWS
    if (gShadowFade >= 1.0) return;
    ivec2 px = ivec2(gl_FragCoord.xy);
    const ivec2 NB[5] = ivec2[](ivec2(0, 0), ivec2(1, 0), ivec2(-1, 0), ivec2(0, 1), ivec2(0, -1));
    for (int i = 0; i < 5 && !gOffSlots; ++i) {
        gOffVis = texelFetch(shadowVisTex, px + NB[i], 0);
        gOffSlots = (gOffVis.w & SH_VALID) != 0u && (gOffVis.w & 0xFFFFu) == vChunk && abs(uintBitsToFloat(gOffVis.z) - gFwd) < gFwdTol * (i == 0 ? 1.0 : 2.0);
        if (gOffSlots) gOffIds = texelFetch(shadowIdsTex, px + NB[i], 0);
    }
    float so = 0.0, sa = 0.0, sn = 0.0;
    for (int j = -1; j <= 1; ++j)
        for (int i = -1; i <= 1; ++i) {
            uvec4 v = texelFetch(shadowVisTex, px + ivec2(i, j), 0);
            if ((v.w & (SH_VALID | SH_SKY)) != (SH_VALID | SH_SKY) || (v.w & 0xFFFFu) != vChunk || abs(uintBitsToFloat(v.z) - gFwd) >= gFwdTol * 2.0) continue;
            so += skyVisOf(v.w); sa += skyAoOf(v.w); sn += 1.0;
        }
    if (sn > 0.0) { gOffOpen = so / sn; gOffAo = sa / sn; }
#endif
}

// A light's visibility from the slots, or -1 if it isn't among them. id: olId's, or SUN_ID.
float officeSlot(uint id) {
    if (!gOffSlots) return -1.0;
    for (int k = 0; k < SHADOW_SLOTS; ++k) {
        uint s = (gOffIds[k >> 1] >> (16u * uint(k & 1))) & 0xFFFFu;
        if (s == 0u) break;
        if (s == id) return float((gOffVis[k >> 2] >> (8u * uint(k & 3))) & 255u) / 255.0;
    }
    return -1.0;
}

// The highlight of a light of `len` metres at d along l, all of it `e` strong there, on a surface of roughness `rough`.
vec3 officeSpec(vec3 n, vec3 V, vec3 l, float e, float len, float d, vec3 f0, float rough) {
    float ndl = dot(n, l);
    if (ndl <= 0.0 || e <= 0.0) return vec3(0.0);
    float alpha = max(rough * rough, 0.003), wide = min(alpha + 0.06 / max(d, 0.2), 1.0), a2 = wide * wide;   // its own width widens the lobe
    float share = (alpha / wide) * (alpha / wide) * (len > 0.0 ? min(3.0 * wide * d / len, 1.0) : 1.0);        // and a strip's light isn't all where the ray meets it
    vec3 H = normalize(l + V);
    float D = brdfGgxD(max(dot(n, H), 0.0), a2);
    return brdfSchlick(f0, max(dot(V, H), 0.0)) * (e * share * 3.14159265 * D * brdfSmithVis(ndl, max(dot(n, V), 1e-4), a2) * ndl);
}

const float OFFICE_CLAD_H = 3.2;  // src/office/change_floor.h CHANGE_LOW
const float OFFICE_NEAR = 0.35;   // of the light round a surface, what is left of it where it is shut in all round
/* The light round a surface here that faces n: the probes', less where something shuts it in closer by than they stand apart. What
 * is that near is lit too, so it is never all dark. */
vec3 officeRound(vec3 n, vec3 V) {
#ifdef PROBE_READ
    return probeLightIn(gOffVol, gOffAt, n, V) * mix(OFFICE_NEAR, 1.0, gOffAo);
#else
    return vec3(0.0);
#endif
}

// What the city sends in by the glass, as the radiance seen out of it: the towers across, the signs, the overcast or the day.
vec3 officeOutside() {
    float h = max(gBase - frame.weather.z, 0.0);
    vec3 day = dayLevel() * deckLight(gSkyCover);
    vec3 across = vec3(0.11, 0.085, 0.06) * mix(0.35, 1.0, exp(-h / 80.0)) + day * DAY_FACADES;
    vec3 signs = neonHue(gWorld) * mix(0.4, 1.0, neonDensity(gWorld)) * mix(0.35, 1.0, exp(-h / 40.0)) * 0.25;
    vec3 sky = mix(CLOUD_DECK, vec3(0.03, 0.035, 0.045), 0.5) * 1.4 + dayOvercast(gSkyCover);
    return (0.5 * (across + sky) + signs) * officeWindow(gOff);
}

/* The light a surface of the floor sends to the eye. n: with its relief; alb: what it scatters; f0, rough: its shine; coat: a
 * polish over it (0..1) of roughness coatRough; ao: its own occlusion; through: the share of the light behind it it lets by (a
 * leaf). */
vec3 officeLit(vec3 p, vec3 n, vec3 V, vec3 alb, vec3 f0, float rough, float coat, float coatRough, float ao, float through) {
    vec3 R = reflect(-V, n), diff = vec3(0.0), spec = vec3(0.0), restD = vec3(0.0), restS = vec3(0.0);
    float lit = 0.0, seen = 0.0, ndv = max(dot(n, V), 1e-4);
    int first, count;
    officeCell(gOffBase, gOff, gOffP, first, count);
    for (int i = 0; i < count; ++i) {
        uvec4 r = lightRec[first + i];
        uint k = olKind(r.w);
        float e, E = olIrradiance(r, p, n);
        if (through > 0.0) E += through * olIrradiance(r, p, -n);
        vec3 l = olToward(r, p, R, e), c = k == OL_SCREEN ? gOff.screens : OFFICE_TINT[(r.w >> 23) & 3u];
        float d = length(uintBitsToFloat(r.xyz) - p), len = olLine(k) ? olLen(r.w) : 0.0;
        if (E <= 0.0 && dot(n, l) <= 0.0) continue;
        vec3 s = officeSpec(n, V, l, e, len, d, f0, rough);
        if (coat > 0.0) s += coat * officeSpec(n, V, l, e, len, d, vec3(0.04), coatRough);
        float v = officeSlot(olId(r));
        if (v >= 0.0) { diff += c * (E * v); spec += c * s * v; lit += E; seen += E * v; }
        else { restD += c * E; restS += c * s; }
    }
    float rest = lit > 0.0 ? seen / lit : 1.0;   // the lights too faint here for a slot of their own: as shadowed as the rest
    diff += restD * rest; spec += restS * rest;
    diff *= gOff.size.y * mix(1.0, ao, 0.25); spec *= gOff.size.y;   // its lights' shadows are traced: its own hollows take only a little more

    float shone = officeSlot(SUN_ID);
    if (shone > 0.0) {   // the sun or the moon, in by a window (only traced: a surface without the shadow passes' slots has none)
        OfficeSun s = officeSun(skyCover(p + gC.origin.xyz));
        vec3 tint = officeWindow(gOff), c = s.light * tint * (1.0 - windowMirror(max(abs(dot(s.dir.xz, gOff.axes.xy)), abs(dot(s.dir.xz, gOff.axes.zw))), tint)) * ((1.0 - WINDOW_DIRT) * shone);
        float ndl = dot(n, s.dir);
        diff += c * (max(ndl, 0.0) + through * max(-ndl, 0.0));
        spec += c * officeSpec(n, V, s.dir, 1.0, 0.0, 100.0, f0, rough);
        if (coat > 0.0) spec += c * coat * officeSpec(n, V, s.dir, 1.0, 0.0, 100.0, vec3(0.04), coatRough);
    }

    // what it mirrors: the room about it, or the city where the ray gets to the glass
    bool black;
    float g = officeToGlass(gOff, gOffP, R, black), y = gOffP.y + R.y * g, blur = 0.05 + g * rough * rough * 1.5;   // as wide as the lobe is by then
    vec2 win = officeWindows(gOff, y);
    float out_ = black ? 0.0 : smoothstep(win.x - blur, win.x + blur, y) * (1.0 - smoothstep(win.y - blur, win.y + blur, y));
    vec3 env;
    if (gOffProbes) {
        diff += officeRound(n, V) * ao;
        if (through > 0.0) diff += through * officeRound(-n, V) * ao;
        env = officeRound(R, V);   // (the glass with it, as wide as a cosine's lobe: about right for what is rough)
        float sharp = out_ * clamp(gOffOpen * 2.5, 0.0, 1.0) * (1.0 - smoothstep(0.2, 0.5, rough));
        if (sharp > 0.0) env = mix(env, outsideLook(p + gC.origin.xyz, besideSun(R)) * officeWindow(gOff), sharp);
    } else {
        /* the stand-in: the bounce, more of it from the floor than the dark ceiling; and the glass */
        vec4 b = officeBounce(gOffBase, gOff, gOffP);
        vec3 outside = officeOutside(), round_ = (b.rgb + outside * (0.35 * b.w + 0.012)) * mix(OFFICE_NEAR, 1.0, gOffAo);   // (what comes in by the glass goes round the room too)
        diff += (round_ * (1.0 - 0.3 * n.y) + outside * gOffOpen) * ao;
        env = mix(round_, outside, out_ * clamp(gOffOpen * 2.5, 0.0, 1.0));
    }
    float bias = envBRDF(0.0, rough, ndv);
    vec3 F = f0 * (envBRDF(1.0, rough, ndv) - bias) + bias;
    float occ = clamp(ao * 1.5 - 0.1, 0.0, 1.0);
    return alb * diff + (spec + env * F) * occ;
}

vec3 officeShade(vec3 p, vec3 n, vec3 V, vec3 alb, vec3 f0, float rough, float ao) {
    return gOffice ? officeLit(p, n, V, alb, f0, rough, 0.0, 0.1, ao, 0.0) : officeTestLight(p, n, V, alb, f0, rough, ao);
}

/* -------------------------------------------------------------- finishes --- */

/* EI9c: the stone of the building's lobby (city/lobby.glsl: IS_FLOOR, IS_CORE) where its lifts are changed: q the plate's metres on a floor, along it and up
 * on a wall. The cladding's panels are 1.2 m by the whole height, their joints from the core's corner (change_build.c: the instance's film and grime),
 * with the lobby's slots of light in some of them and its light along the foot. */
vec3 officeStone(uint part, vec2 q, vec2 gx, vec2 gy, float aa, float h, bool level, uint seed, out float gloss, inout vec3 emit, inout vec3 wash) {
    if (part == OF_STONE) {
        float joint, polish;
        vec3 c = lobbyStone(seed, q, gx, gy, aa, joint, polish);
        joint *= min(0.008 / (0.004 + aa), 1.0);   // (far off it is thinner than a pixel)
        gloss = polish * (1.0 - joint);
        return c * (1.0 - 0.5 * joint);
    }
    uint sh = styleHash(seed);
    float pick = hf(sh, 22u), pair, rough = 0.3;
    int m = pick < 0.7 ? PBR_MARBLE_DARK : PBR_MARBLE_WHITE;
    vec2 bq = bookMatch(q, 1.2, pair), off = slabOffset(sh, vec2(pair, 3.0));
    vec3 c = pick < 0.7 ? vec3(0.04, 0.038, 0.036) : pick < 0.88 ? vec3(0.30, 0.295, 0.28) : vec3(0.08, 0.055, 0.035) * (0.85 + 0.3 * vnoise(vec2(q.x * 0.3, q.y * 6.0), (sh >> 4) & 0xFFFFu));
    if (pick < 0.88 && pbrLoaded(m)) c = finish(m, bq, 1.2, off, false, gx, gy, rough) * (pick < 0.7 ? 1.0 : 1.2);
    gloss = 0.55 * polishOf(rough);
    if (level) return c;
    float jx = fract(q.x / 1.2), top = OFFICE_CLAD_H;
    c *= 1.0 - 0.6 * (1.0 - smoothstep(0.0, 0.004 + aa, min(jx, 1.0 - jx) * 1.2));
    if (hf(sh, 70u) < 0.7) footCove(h, aa, emit, wash);
    float every = 2.0 + floor(hf(sh, 67u) * 2.0), k = floor(q.x / 1.2 + 0.5);
    if (hf(sh, 66u) < 0.8 && mod(k, every) < 0.5) lightSlot(abs(q.x - k * 1.2), h, 0.12, top - 0.12, aa, emit, wash);
    return c;
}

// A plain box's surface: the bakes' colour, the grain it takes, and what the years have done to it.
vec3 officeBox(vec3 p, vec3 V, vec3 n, uint part, uint seed, bool moves, uint film) {
    part = min(part, OF_COUNT - 1u);
    vec4 c = OFFICE_PLAIN[part];
    float metal = OFFICE_METAL[part], h = p.y - gBase, ao = 1.0;
    // the frame its grain is laid in: along a wall and down it; over a floor or a ceiling by the plate, so that every box of it runs on
    vec3 T, B;
    vec2 q;
    // (a lift's leaf slides, and its finish with it: from its own middle, kit.vert)
    planarFrame(n, moves ? vLitter + float(seed & 63u) * 1.37 : gWorld, T, B, q);
    bool level = abs(n.y) > 0.9;
    if (level && gOffice && !moves) {
        T = vec3(gOff.axes.x, 0.0, gOff.axes.y); B = -vec3(gOff.axes.z, 0.0, gOff.axes.w);
        q = gOffP.xz;
    }
    vec2 w = q;                                                // where it is worn, in metres
    bool upright = part == OF_DOOR || part == OF_WOOD || (part == OF_STEEL && !level);
    if (upright) q = q.yx;                                     // the grain runs up it
    if (part == OF_CARPET && !gOffice) { vec2 t = floor(q * 2.0); q = (mod(t.x + t.y, 2.0) < 0.5 ? q : q.yx) + t * 0.37; }   // tiles half a metre square, turned by turns
    if (part == OF_CORE || part == OF_CONCRETE) q += float(seed & 7u) * 0.7;
    if (part == OF_CLAD && gOffice && !level) {
        bool alongZ = abs(dot(n.xz, gOff.axes.xy)) > 0.7;
        q = vec2((alongZ ? gOffP.z : gOffP.x) - 1.2 * float(alongZ ? uint(int(round(vLitter.z * 127.0))) & 255u : film) / 256.0, h);
        w = q;
    }
    vec2 gx = dFdx(w), gy = dFdy(w);
    if (upright) { gx = gx.yx; gy = gy.yx; }
    float px = max(length(gx), length(gy));
    vec3 alb = c.rgb, nn = n;
    float rough = c.a, coat = 0.0, coatRough = 0.1;
    int m = OFFICE_GRAIN[part];
    vec3 emit = vec3(0.0), wash = vec3(0.0);   // (the cladding's own lights)
    bool own = part == OF_CARPET && gOffice;   // the floor's own carpet, laid by the plate as its impostor has it
    if (own) m = carpetOf(gOff.hash);
    if (m >= 0 && pbrLoaded(m)) {
        if (own) {
            vec2 st = gOffP.xz / pbrTile(m), sx = dFdx(st), sy = dFdy(st);
            int i = m * PBR_MAPS_PER_MATERIAL;
            alb = textureGrad(pbrMaps[nonuniformEXT(i + PBR_ALBEDO)], st, sx, sy).rgb * pbrParams(m).x;
            vec3 tn = textureGrad(pbrMaps[nonuniformEXT(i + PBR_NORMAL)], st, sx, sy).xyz * 2.0 - 1.0, orm = textureGrad(pbrMaps[nonuniformEXT(i + PBR_ORM)], st, sx, sy).rgb;
            tn.z = sqrt(max(1.0 - dot(tn.xy, tn.xy), 0.0));
            nn = normalize(T * tn.x + B * tn.y + n * tn.z);
            ao = orm.r; rough = max(orm.g, 0.7);
        } else if (part == OF_MARBLE) {
            float mr;
            alb = finish(m, q, 0.6, vec2(hfloat(seed), 0.3), false, gx, gy, mr) * 1.1;
            rough = mix(0.12, 0.3, mr);
        } else {
            Grain g = pbrGrain(m, q, gx, gy, T, B, n);
            alb *= part == OF_FLOOR ? mix(vec3(1.0), g.tint, 0.85) : g.tint;
            ao *= mix(1.0, g.ao, 0.7);
            nn = normalize(mix(n, g.n, part == OF_FLOOR ? 0.25 : part == OF_STEEL ? 0.15 : part == OF_CORE || part == 1u ? 0.35 : 1.0));   // floated, rolled and trowelled: nearly flat
            rough = clamp(rough + 0.45 * (g.rough - 0.5), 0.12, 1.0);
        }
    }
    if (part == OF_STONE || part == OF_CLAD) {   // the tower's own lobby's floor, and its core's walls (seed: the tower's)
        float gloss;
        alb = officeStone(part, q, gx, gy, px, h, level, seed, gloss, emit, wash);
        rough = mix(0.55, 0.22, gloss); coat = gloss; coatRough = mix(0.30, 0.10, gloss);
    }
    float broad = fbm(w * 0.35, 0x0FF1u), mid = fbm(w * 1.7, 0x0FF2u);
    if (part == OF_FLOOR) {
        /* power-floated concrete, sealed and polished: cut into 3 m bays, its polish gone dull along the ways people take and
         * under their chairs, spills that soaked in before anyone wiped them */
        alb *= mix(0.72, 1.18, broad);
        vec2 j = abs(fract(w / 3.0 + 0.5) - 0.5) * 3.0;
        float saw = 1.0 - smoothstep(0.003, 0.004 + px, min(j.x, j.y));
        float spill = smoothstep(0.66, 0.70, fbm(w * 0.9 + 11.0, 0x0FF3u)), worn = smoothstep(0.42, 0.72, mid * 0.6 + broad * 0.4);
        alb *= mix(1.0, 0.72, spill * 0.7) * mix(1.0, 0.35, saw * smoothstep(0.03, 0.004, px));
        alb = mix(alb, vec3(0.19, 0.18, 0.168) * mix(0.9, 1.1, mid), worn * 0.3);
        coat = (1.0 - 0.75 * worn) * (1.0 - 0.5 * saw);
        coatRough = mix(0.17, 0.42, worn) + 0.10 * (vnoise(w * 23.0, 0x0FF4u) - 0.5);
    } else if (part == OF_CARPET) {
        // trodden dull along the ways through it, and what was spilt on it
        alb *= mix(0.82, 1.08, broad) * (1.0 - (gOffice ? 0.12 : 0.35) * smoothstep(0.58, 0.76, mid));
        if (!gOffice) {
            vec2 j = abs(fract(w * 2.0 + 0.5) - 0.5) * 0.5;
            alb *= mix(1.0, 0.7, (1.0 - smoothstep(0.002, 0.004 + px, min(j.x, j.y))) * smoothstep(0.03, 0.004, px));
        }
    } else if (part == OF_TILE) {
        // a suspended ceiling's tiles: soot settling out of the air, and where water has come through, a brown tide line
        float wet = fbm(w * 0.55 + 3.0, 0x0FFBu), tide = smoothstep(0.60, 0.635, wet), rim = tide * (1.0 - smoothstep(0.635, 0.67, wet));
        alb *= mix(0.75, 1.12, broad);
        alb = mix(alb, alb * vec3(1.25, 1.0, 0.72), tide * 0.7) * (1.0 - 0.45 * rim);
    } else if (part == OF_CORE || part == 1u) {
        // painted plaster: a dark skirting, trolleys' and shoes' scuffs over it, hands' grease at a switch's height, damp from above
        float drip = smoothstep(0.52, 0.9, fbm(vec2(w.x * 1.3, h * 0.12), 0x0FF5u)) * smoothstep(1.1, 2.9, h);
        float scuff = smoothstep(0.60, 0.74, vnoise(vec2(w.x * 1.1, h * 9.0), 0x0FF6u)) * smoothstep(1.15, 0.1, h) * smoothstep(0.35, 0.6, vnoise(w * vec2(0.6, 2.0), 0x0FF7u));
        alb *= mix(0.82, 1.08, broad) * mix(vec3(1.0), vec3(0.62, 0.56, 0.46), drip * 0.7) * (1.0 - 0.45 * scuff) * mix(0.8, 1.0, smoothstep(0.1, 0.9, h));
        if (!level && h < 0.10) { alb = vec3(0.03) * mix(0.8, 1.6, vnoise(w * 5.0, 0x0FF8u)); rough = 0.5; ao *= mix(0.6, 1.0, smoothstep(0.0, 0.03, h)); }
    } else if (part == OF_CONCRETE || part == OF_SLAB) {
        float damp = smoothstep(0.55, 0.75, fbm(w * 0.5 + 5.0, 0x0FF9u));
        alb *= mix(0.8, 1.12, broad) * mix(1.0, 0.68, damp);
        if (part == OF_CONCRETE && !level) alb *= mix(0.7, 1.0, smoothstep(0.0, 0.5, h)) * (1.0 - 0.3 * smoothstep(0.55, 0.7, mid) * smoothstep(1.6, 0.6, h));
    } else if (part == OF_DUCT || part == OF_TRAY || part == OF_TRUNK) {
        // galvanised, gone dull, and dust on its top
        float dust = n.y > 0.5 ? 0.85 : 0.25 * smoothstep(0.45, 0.7, mid);
        alb *= mix(0.65, 1.05, broad);
        alb = mix(alb, vec3(0.10, 0.095, 0.088), dust); metal *= 1.0 - dust; rough = mix(rough, 0.95, dust);
    } else if (part == OF_PIPE || part == OF_WIRE || part == OF_MULLION) {
        float dust = n.y > 0.5 ? 0.6 : 0.15 * smoothstep(0.5, 0.7, mid);
        alb = mix(alb * mix(0.75, 1.1, mid), vec3(0.09, 0.085, 0.08), dust); rough = mix(rough, 0.9, dust);
    } else if (part == OF_DOOR || part == OF_WOOD) {
        alb *= mix(0.8, 1.1, broad) * mix(0.65, 1.0, smoothstep(0.0, 0.7, h));
        if (part == OF_WOOD && !level) {   // panels, a shadow gap between them
            float gap = 1.0 - smoothstep(0.004, 0.006 + px, abs(fract(w.x / 0.62) - 0.5) * 0.62);
            alb *= 1.0 - 0.8 * gap;
        }
    } else if (part == OF_STONE) {
        // its polish gone dull along the ways people take
        float worn = smoothstep(0.45, 0.75, mid * 0.6 + broad * 0.4);
        coat *= 1.0 - 0.5 * worn; coatRough = mix(coatRough, 0.32, worn); alb *= mix(1.0, 1.12, worn);
    } else if (part == OF_GLAZED) {
        coat = 0.5 * (1.0 - smoothstep(0.35, 0.7, rough)); coatRough = 0.14;
        alb *= mix(0.88, 1.03, broad) * (level ? 0.75 : 1.0);
    } else if (part == OF_STEEL) {
        // smooth sheet, kept clean, and fingered a little at a hand's height
        float greasy = smoothstep(0.45, 0.7, mid) * smoothstep(0.6, 1.0, h) * smoothstep(1.7, 1.3, h);
        rough = clamp(rough + 0.25 * greasy, 0.0, 1.0); alb *= mix(1.0, 0.88, greasy) * mix(0.93, 1.03, broad);
    }
    vec3 f0 = mix(vec3(0.04), alb, metal);
    if (!gOffice) return officeTestLight(p, nn, V, alb * (1.0 - metal), f0, rough, ao);
    vec3 col = officeLit(p, nn, V, alb * (1.0 - metal), f0, rough, coat, coatRough, ao, 0.0);
    col += alb * wash + emit;
    if ((coat > 0.0 || part == OF_MARBLE) && gC.origin.w < 1.5) {
        /* the polish mirrors the room on the screen (ssr.comp), and the city's glow off it where the ray gets to the glass */
        float F = 0.04 + 0.96 * pow(1.0 - max(dot(n, V), 0.0), 5.0), shine = min(F * 1.4, 0.8) * (part == OF_MARBLE ? 1.0 : coat);
        vec3 R = reflect(-V, n);
        bool black;
        float g = officeToGlass(gOff, gOffP, R, black), y = gOffP.y + R.y * g;
        vec2 win = officeWindows(gOff, y);
        if (!black && y > win.x && y < win.y) {
            float k = shine * clamp(gOffOpen * 3.0, 0.0, 1.0);
            k *= dot(officeWindow(gOff), vec3(1.0 / 3.0));
            col += outsideLook(vRel, normalize(mix(R, n, coatRough * coatRough))) * k;   // what the screen doesn't show (EI6)
            if (part != OF_CLAD) gRefl = vec4(n.x, n.z, OUTSIDE_ROUGH - coatRough, k);   // (up a wall the screen has too little of what it mirrors: it breaks up)
        } else if (part != OF_CLAD) gRefl = vec4(n.x, n.z, INDOOR_ROUGH, shine);
    }
    return col;
}

// A meeting room's glass, over what stands behind it: its reflections, a film of dust, and a frosted band to stop people walking into it.
vec3 officePane(vec3 p, vec3 V, vec3 n, uint part) {
    vec3 nv = dot(n, V) < 0.0 ? -n : n;
    float F = glassFresnel(nv, V), h = p.y - gBase;
    vec3 T = vec3(nv.z, 0.0, -nv.x);
    vec2 q = vec2(dot(gWorld, T), h);
    float aa = fwidth(h), smear = smoothstep(0.45, 0.8, fbm(q * vec2(2.3, 1.4), 0x0FFAu)) * smoothstep(0.5, 1.1, h) * smoothstep(2.0, 1.4, h);
    float film = 0.02 + 0.05 * smear, frost = part == 1u ? band(h, 1.0, 1.1, aa + 0.002) : 0.0;
    vec3 light = gOffice ? officeLit(p, nv, V, vec3(1.0), vec3(0.0), 1.0, 0.0, 0.1, 1.0, 1.0) : vec3(0.3);
#ifdef GLASS_PASS
    vec3 shine = vec3(0.0);   // the room itself, mirrored (officeGlass)
#else
    vec3 shine = gOffice ? officeLit(p, nv, V, vec3(0.0), vec3(0.04), 0.06, 0.0, 0.1, 1.0, 0.0) : vec3(0.0);
#endif
    float cover = mix(film, 0.72, frost);
    gTransmit = dot(OFFICE_GLASS, vec3(1.0 / 3.0)) * (1.0 - F) * (1.0 - cover);
    return shine * (1.0 - 0.7 * frost) + light * cover * 0.5;
}

#include "office_glass.glsl"

vec3 officePlant(vec3 p, vec3 V, vec3 n, vec2 uv, uint seed, uint what) {
    bool leaf = what < OM_BARK, under = dot(n, V) < 0.0;
    if (under) n = -n;
    float occ = mix(0.3, 1.0, clamp(vLitter.x, 0.0, 1.0)), gloss, trans, shin;
    vec3 alb;
    plantSurface(p, n, uv, leaf, leaf ? what - OM_LEAF : what - OM_BARK, vLitter.y * 2.0 - 1.0, seed & 0x7FFFu, under, alb, gloss, trans, shin, occ);
    float rough = clamp(0.75 - 0.5 * gloss, 0.2, 0.9);
    return gOffice ? officeLit(p, n, V, alb, vec3(0.04), rough, 0.0, 0.1, occ, trans) : officeTestLight(p, n, V, alb, vec3(0.04), rough, occ);
}

/* EI5a: a lift's button or a landing's call button (PMK_O_LIFT): size the face's (m), uv from its top left. The numerals
 * are the house numbers' strokes (hnDigit); what lights up is amber, or green where the walker points. */
float liftText(vec2 q, int num, bool lobby, float dh, float stroke, float px) {   // q from its middle (m), y up
    int n = lobby ? 1 : num >= 100 ? 3 : num >= 10 ? 2 : 1;
    float cw = 0.6 * dh, gap = 0.24 * dh, tw = float(n) * cw + float(n - 1) * gap;
    vec2 o = q + 0.5 * vec2(tw, dh);
    int i = clamp(int(floor((o.x + 0.5 * gap) / (cw + gap))), 0, n - 1);
    vec2 g = vec2(o.x - float(i) * (cw + gap), o.y) / dh;
    float d;
    if (lobby) d = min(hnArc(g, vec2(0.3, 0.5), 0.3, 0.9, 5.9), min(hnSeg(g, vec2(0.3, 0.44), vec2(0.58, 0.44)), hnSeg(g, vec2(0.58, 0.44), vec2(0.58, 0.3))));   // a G
    else d = hnDigit((num / (i == n - 1 ? 1 : i == n - 2 ? 10 : 100)) % 10, g);
    return 1.0 - smoothstep(0.5 * stroke - px, 0.5 * stroke + px, d * dh);
}
float liftArrow(vec2 q, float s, bool up, float px) {   // a triangle s high about its middle
    float y = up ? q.y : -q.y;
    return 1.0 - smoothstep(-px, px, max(abs(q.x) + 0.55 * y - 0.28 * s, -y - 0.5 * s));
}
vec3 officeLift(vec3 p, vec3 V, vec3 n, vec2 uv, vec2 size, uint part, bool lit, uint what) {
    vec2 q = (vec2(uv.x, 1.0 - uv.y) - 0.5) * size;
    float px = 0.7 * max(length(dFdx(q)), length(dFdy(q))), s = min(size.x, size.y);
    uint kind = what & 3u;
    bool lobby = part == 255u, says = part != 254u, up = (what & 4u) != 0u, down = (what & 8u) != 0u, aimed = (what & 16u) != 0u;
    const vec3 AMBER = vec3(1.0, 0.42, 0.08), ICE = vec3(0.75, 0.9, 1.0);
    float r = kind == 2u ? 0.5 * s : 0.46 * s, d = length(q), disc = 1.0 - smoothstep(r - px, r + px, d), ring = disc * smoothstep(0.82 * r - px, 0.82 * r + px, d);
    vec3 steel = officeShade(p, n, V, vec3(0.02), vec3(0.42), 0.42, 1.0), dark = officeShade(p, n, V, vec3(0.03), vec3(0.04), 0.35, 1.0);
    float t = kind == 2u ? max(up ? liftArrow(q - vec2(0.0, down ? 0.2 * s : 0.0), 0.42 * s, true, px) : 0.0, down ? liftArrow(q + vec2(0.0, up ? 0.2 * s : 0.0), 0.42 * s, false, px) : 0.0)
                         : says ? liftText(q, int(part), lobby, (part >= 100u && !lobby ? 0.27 : 0.40) * s, 0.055 * s, px) : 0.0;
    vec3 col = mix(steel, dark, disc);
    col = mix(col, (lit ? AMBER : ICE) * (lit ? 1.8 : 0.55), t);
    return col + (lit ? AMBER * 1.6 : aimed ? ICE * 1.1 : ICE * 0.10) * ring;
}

/* EI9c: a sign over a hall of lifts or on the way to one (PMK_O_SIGN): brushed steel with what it says cut out of it and lit from behind, in the amber of
 * the lifts' own buttons. says: SIGN_* | its arrow << 3 | whether it hangs << 5 (src/gen/pmodel.h); size the plate's (m), uv from its top left, yaw the way it faces. The
 * letters are the indicators' strokes (city/nixie.glsl nxFigure), with a few more. */
const int SG_L = 20, SG_O = 21, SG_Y = 22, SG_W = 23, SG_C = 24, SG_STAIRS = 25, SG_CUP = 26, SG_LEFT = 27, SG_RIGHT = 28;
float signGlyph(int k, vec2 p) {   // as nxFigure: p in figure heights from its middle, y up
    if (k < 20) return nxFigure(k, p);
    if (k == SG_O) return nxFigure(0, p);
    if (k == SG_L) return min(nxSeg(p, vec2(-0.2, 0.5), vec2(-0.2, -0.5)), nxSeg(p, vec2(-0.2, -0.5), vec2(0.25, -0.5)));
    if (k == SG_Y) return min(nxSeg(vec2(abs(p.x), p.y), vec2(0.28, 0.5), vec2(0.0, 0.0)), nxSeg(p, vec2(0.0, 0.0), vec2(0.0, -0.5)));
    if (k == SG_W) return min(nxSeg(vec2(abs(p.x), p.y), vec2(0.36, 0.5), vec2(0.19, -0.5)), nxSeg(vec2(abs(p.x), p.y), vec2(0.19, -0.5), vec2(0.0, 0.2)));
    if (k == SG_C) return min(min(nxArc(p, vec2(0.0, 0.24), 0.26, 1.789, 1.353), nxArc(p, vec2(0.0, -0.24), 0.26, -1.789, 1.353)), nxSeg(p, vec2(-0.26, 0.24), vec2(-0.26, -0.24)));
    if (k == SG_LEFT) return nxFigure(NX_UP, vec2(p.y, -p.x));
    if (k == SG_RIGHT) return nxFigure(NX_UP, vec2(-p.y, p.x));
    if (k == SG_STAIRS) {   // four steps up to the right
        float d = 9.0;
        for (int i = 0; i < 4; ++i) {
            vec2 a = vec2(-0.6 + 0.3 * float(i), -0.5 + 0.25 * float(i));
            d = min(d, min(nxSeg(p, a, a + vec2(0.0, 0.25)), nxSeg(p, a + vec2(0.0, 0.25), a + vec2(0.3, 0.25))));
        }
        return d;
    }
    float cup = min(nxSeg(vec2(abs(p.x + 0.06), p.y), vec2(0.36, 0.12), vec2(0.27, -0.42)), min(nxSeg(p, vec2(-0.42, 0.12), vec2(0.30, 0.12)), nxSeg(p, vec2(-0.33, -0.42), vec2(0.21, -0.42))));   // a cup, its handle, two wisps
    cup = min(cup, nxArc(p, vec2(0.30, -0.10), 0.15, 0.0, 1.45));
    return min(cup, min(nxSeg(p, vec2(-0.18, 0.27), vec2(-0.12, 0.5)), nxSeg(p, vec2(0.03, 0.27), vec2(0.09, 0.5))));
}
float signText(vec2 q, float dh, float room, int kind, int lo, int hi, int arrow) {   // q metres from the plate's middle; how far from what is cut there, in metres
    int g[9], n = 0;
    float wide = 0.72;
    if (kind == 0) {
        for (int e = 0; e < 2; ++e) {
            int v = e == 0 ? lo : hi;
            if (e == 1) { if (hi <= lo) break; g[n++] = NX_DASH; }
            if (v >= 100) g[n++] = v / 100;
            if (v >= 10) g[n++] = v / 10 % 10;
            g[n++] = v % 10;
        }
    } else if (kind == 1) { g[0] = SG_L; g[1] = SG_O; g[2] = NX_B; g[3] = NX_B; g[4] = SG_Y; n = 5; }
    else if (kind == 2) { g[0] = SG_W; g[1] = SG_C; n = 2; wide = 0.84; }
    else { g[0] = kind == 3 ? SG_STAIRS : SG_CUP; n = 1; wide = 1.5; }
    float mid = arrow == 1 ? 0.5 * dh : arrow == 2 ? -0.5 * dh : 0.0, d = 9.0;
    float x = (q.x - mid) / (dh * wide) + 0.5 * float(n);
    int i = clamp(int(floor(x)), 0, n - 1);
    d = signGlyph(g[i], vec2((x - float(i) - 0.5) * wide, q.y / dh)) * dh;
    if (arrow != 0) d = min(d, signGlyph(arrow == 1 ? SG_LEFT : SG_RIGHT, vec2(q.x - (arrow == 1 ? -room : room), q.y) / dh) * dh);
    return d;
}
vec3 officeSign(vec3 p, vec3 V, vec3 n, vec2 uv, vec2 size, float yaw, uint lo, uint hi, uint says) {
    vec2 q = (vec2(uv.x, 1.0 - uv.y) - 0.5) * size;
    float px = 0.7 * max(length(dFdx(q)), length(dFdy(q))), dh = 0.48 * size.y;
    int kind = int(says & 7u), arrow = int(says >> 3 & 3u);
    float d = signText(q, dh, 0.5 * size.x - 0.72 * dh, kind, int(lo), int(hi), arrow), half_ = 0.062 * dh;
#ifdef CUBE_VIEW
    if ((says & 32u) != 0u) d = 9.0;   // SIGN_HANGS
#endif
    float in_ = 1.0 - smoothstep(half_ - px, half_ + px, d), lip = (1.0 - smoothstep(half_, half_ + 0.004 + px, d)) * (1.0 - in_);
    float rim = min(0.5 * size.x - abs(q.x), 0.5 * size.y - abs(q.y));   // its edge is rolled over
    vec3 X = vec3(cos(yaw), 0.0, -sin(yaw));
    vec2 b = nixieBrushed(q, px);
    vec3 nn = normalize(n + vec3(0.0, 1.0, 0.0) * (b.x * 0.08) + (X * sign(q.x) * step(0.5 * size.x - abs(q.x), 0.5 * size.y - abs(q.y)) + vec3(0.0, sign(q.y), 0.0) * step(0.5 * size.y - abs(q.y), 0.5 * size.x - abs(q.x))) * 0.5 * (1.0 - smoothstep(0.002, 0.005 + px, rim)));
    vec3 steel = vec3(0.40, 0.385, 0.36) * (1.0 + 0.25 * b.y);
    float level = clamp(pow(EXPOSURE, 0.25), 0.45, 1.35) / EXPOSURE;   // as the indicators': near one brightness on the screen
    const vec3 AMBER = vec3(1.0, 0.42, 0.08);
    vec3 col = officeShade(p, nn, V, vec3(0.02), steel, 0.42, 1.0) * (1.0 - 0.7 * lip);
    return mix(col, AMBER * 1.7 * level * mix(0.85, 1.1, smoothstep(half_, 0.0, d)), in_) + AMBER * 0.10 * level * exp(-max(d - half_, 0.0) / 0.012) * (1.0 - in_);
}

// What the building's glass lets by of a floor seen from outside (EI9d): 1 of any other. The quarter of the pixel that the pane covers (windowCoverage) is made up for.
vec3 officeSeenBy(vec3 n) { return gC.origin.w > 1.5 ? officeWindow(gOff) * ((1.0 - WINDOW_DIRT) * 1.2) : vec3(1.0); }

vec3 shadeOffice(vec3 p, vec3 rel, vec3 n, vec2 uv, uint seed, uvec4 prm, uint what) {
    vec3 V = -normalize(rel);
    uint part = prm.z;
    bool lit = (prm.w & 1u) != 0u;
    gOffice = gC.origin.w > 0.5;
    if (gOffice) officeBegin(p);
    if (what == OM_GLOW) {   // a diffuser: opal, unlit or at the brightest a fitting looks (the bakes' visible cap)
        vec3 dead = officeShade(p, n, V, vec3(0.5), vec3(0.04), 0.4, 1.0);
        return lit ? kelvin(OFFICE_KELVIN[min(part, 3u)]) * 4.0 : dead;
    }
    if (what == OM_PLAIN) return officeBox(p, V, n, part, seed, (prm.w & 2u) != 0u, (prm.w >> 8) & 255u);   // OFFICE_LIT_MOVES
    if (what >= OM_FINISH) return officeBox(p, V, n, what - OM_FINISH, seed, false, 0u);
    if (what == OM_SIGN) return officeSign(p, V, n, uv, vLitter.xy, vLitter.z, part, (prm.w >> 8) & 255u, (prm.w >> 2) & 63u);
    if (what == OM_LIFT) return officeLift(p, V, n, uv, vLitter.xy, part, lit, (prm.w >> 8) & 255u);
    if (what >= OM_NIXIE) {   // a lift's indicator
        NixieLook k = nixieLook(V, n, vLitter.z, uv, vLitter.y, what - OM_NIXIE, int(prm.w >> 13 & 3u), part, (prm.w & (4u << 8)) != 0u, (prm.w & (8u << 8)) != 0u);
        return officeShade(p, k.n, V, k.alb, k.f0, k.rough, 1.0) + k.glow;
    }
    bool lamp = what == OM_TABLE_LAMP || what == OM_SHADE;
    if (what == OM_GLASS) return officeGlass(p, rel, V, n, part, prm.w);
    if (what >= OM_LEAF && !lamp) return officePlant(p, V, n, uv, seed, what);
    if (what >= OM_METAL && !lamp) {
        vec4 c = what == OM_MUG ? vec4(0.05, 0.05, 0.055, 0.25) : vec4(0.03, 0.03, 0.033, 0.4);
        return officeShade(p, n, V, c.rgb, vec3(0.04), c.a, 1.0);
    }
    int m = lamp ? (what == OM_SHADE ? PBR_OFFICE_LAMPSHADE : PBR_OFFICE_TABLE_LAMP) : OFFICE_PBR[what];
    if (what <= 1u) m += int(min(part, 2u));   // a chair's or a desk's look
    if (!pbrLoaded(m)) return officeShade(p, n, V, vec3(0.12), vec3(0.04), 0.6, 1.0);
    vec2 st = what == OM_PRINT ? officeCell(uv, part, uvec2(4u, 5u)) : what == OM_SCREEN ? officeCell(uv, part, uvec2(2u, 2u)) : uv;
    int i = m * PBR_MAPS_PER_MATERIAL;
    if (what == OM_TROFFER) {   // the fitting's front on its lit face, its body elsewhere
        if (n.y > -0.5) return officeShade(p, n, V, vec3(0.55) * (n.y > 0.5 ? 0.4 : 1.0), vec3(0.04), 0.5, 1.0);
        if (pbrLoaded(PBR_LIGHT_FIXTURE) && pbrLoaded(PBR_LIGHT_DIFFUSER)) {   // the lobbies' fitting whole: its tubes back in the tray, the prismatic sheet over them
            vec3 T, B, tubes = lit ? kelvin(OFFICE_KELVIN[min(part, 3u)]) * 1.1 : vec3(0.0);
            modelFrame(p, uv, n, T, B);
            return ceilingFixture(uv, dFdx(uv), dFdy(uv), V, T, -B, 0.08, tubes, officeShade(p, n, V, vec3(1.0), vec3(0.0), 1.0, 1.0));   // 8 cm: its box's depth
        }
        if (lit) return kelvin(OFFICE_KELVIN[min(part, 3u)]) * 4.0 * max(texture(pbrMaps[nonuniformEXT(i + PBR_EMISSIVE)], st).rgb, vec3(0.02));
    }
    vec3 T, B;
    modelFrame(p, uv, n, T, B);
    vec3 base = texture(pbrMaps[nonuniformEXT(i + PBR_ALBEDO)], st).rgb;
    vec3 tn = texture(pbrMaps[nonuniformEXT(i + PBR_NORMAL)], st).xyz * 2.0 - 1.0;
    if ((materials[m].info.x & PBR_NORMAL_XY) != 0u) tn.z = sqrt(max(1.0 - dot(tn.xy, tn.xy), 0.0));
    vec3 orm = texture(pbrMaps[nonuniformEXT(i + PBR_ORM)], st).rgb;
    vec3 nn = normalize(T * tn.x + B * tn.y + n * tn.z);
    // the relief a pixel can't hold widens the highlight (specular anti-aliasing, as shadeGround)
    vec3 dnx = dFdx(nn), dny = dFdy(nn);
    float rough = pow(pow(clamp(orm.g, 0.05, 1.0), 4.0) + min(0.5 * (dot(dnx, dnx) + dot(dny, dny)), 0.2), 0.25);
    float metal = what == OM_TROFFER ? 0.0 : orm.b;
    vec3 col = officeShade(p, nn, V, base * (1.0 - metal), mix(vec3(0.04), base, metal), rough, orm.r);
    if (what == OM_SHADE && lit) {   // the lamp in it, through its glass: brightest where that is thin
        float thick = dot(base, vec3(0.2126, 0.7152, 0.0722)) / 0.28;
        col = kelvin(2700.0) * 2.6 * clamp(thick * thick, 0.25, 2.0) * mix(vec3(1.0), base / max(max(base.r, base.g), base.b), 0.5) * mix(0.75, 1.0, max(dot(n, V), 0.0));
    }
    if (what == OM_SCREEN && lit) col += texture(pbrMaps[nonuniformEXT(i + PBR_EMISSIVE)], st).rgb * vec3(1.5);
    return col;
}
