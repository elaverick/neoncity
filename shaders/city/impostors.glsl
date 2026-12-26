// Part of shaders/city.frag, which includes the parts in order: baked interior impostors behind office glass.

/* ======================================================================
 * Baked interior impostors (docs/interior-impostors.md)
 *
 * A share of the office floors behind full-height glass show a module of
 * open-plan floor baked offline (tools/interior_bake) in place of a box room
 * per window: its views, each a stack of depth layers, marched along the view
 * ray (city/impostor.glsl). The modules are loaded by src/render/interiors.c
 * from assets/interiors/; with none loaded, or the share at 0 (--impostors,
 * F8), every floor keeps interior mapping (rooms.glsl).
 *
 * On a rectangular plate the whole floor is assembled from modules as tiles
 * (docs/explorable-interiors-target.md, "The tiled floor"; src/office/tile_rules.h
 * says which lies where), so every face shows the same desks in the same
 * places, and a ray goes from tile to tile (tilesTrace). Elsewhere each face
 * shows one module, repeating along it (impostorTrace).
 * ==================================================================== */

#include "city/impostor_pick.glsl"
#include "city/finish.glsl"

// Each module's channels, module * INTERIOR_CHANNELS + channel; the module is chosen per floor.
layout(set = 0, binding = 12) uniform sampler2DArray impTex[INTERIOR_TABLE_SIZE * INTERIOR_CHANNELS];

int gImpTex;   // the marched module's first image
int gImpLint;  // the one with its own light in the state it shows (-1: none, all its lights are off)
int gImpK;     // its layers per view
float gImpScale, gImpExtMax;   // its bake scale (and this floor's lights: gImpLit); what ext's 1 means
float gImpLit;                 // how far this floor's own lights are on (impostorLight)
vec3 gImpC[4];                 // the radiance of each basis at this window (impostorLight): street, neon, sky, screens
float gImpOut;                 // the share of this pixel that left through a real window (impostorTrace)
vec3 gImpHit;                  // where the march being shaded hit, in the module's metres
uint gImpFloor;                // this floor's hash (impostorLight)
uint gImpFinish = 0u;          // and the one its finishes go by, the same from every face (tiledFloorHash; shadeFacade)
float gImpShownE;              // how much of the fetched colour is a screen's own face, under gImpC[3]'s unit

/* What a screen is showing now, as a tint on its baked image (doc, section 23). There is no per-screen
 * data in a bake, so "which screen" is a smooth field over the floor's plan, about a desk across. Its
 * values set each screen's programme: a share are off, and they come and go; code scrolls in jumps up
 * most; a few cycle through colours, a screensaver. */
vec3 impScreenShow() {
    float id = vnoise(gImpHit.xz * 1.4, gImpFloor & 0xFFFFu), k = fract(id * 17.0), t = gTime;
    vec3 c = gImpC[3];
    // a dark floor has fewer left on (gImpLit), and any of them goes off now and then
    float on = smoothstep(gImpLit > 0.0 ? 0.08 : 0.68, gImpLit > 0.0 ? 0.14 : 0.74, fract(id * 5.0 + t * 0.006));
    float show;
    if (k < 0.18) {
        c = max(dot(c, vec3(0.2126, 0.7152, 0.0722)), 0.1) * (0.65 + 0.55 * cos(t * 0.35 + id * 30.0 + vec3(0.0, 2.1, 4.2)));
        show = 1.1;
    } else {
        // lines of text, one screenful climbing in jumps, as a terminal does
        float rate = 2.0 + 7.0 * k, scroll = floor(t * rate) / rate * 0.09;
        show = 0.6 + 0.75 * smoothstep(0.25, 0.45, fract((gImpHit.y + scroll) / 0.09 + id * 9.0));
    }
    return c * show * on * (1.0 + 0.04 * sin(t * 47.0 + id * 90.0));
}

#define IMP_SCREEN_RATIO 1.2  // screens-basis radiance over albedo where a surface is certainly a screen; what it lights stays well under 1

vec2 impFetchDepth(int view, int layer, ivec2 t) { return texelFetch(impTex[nonuniformEXT(gImpTex + 2)], ivec3(t, view * gImpK + layer), 0).rg; }
bool impFetchFull(int view, ivec2 t) { return texelFetch(impTex[nonuniformEXT(gImpTex + 3)], ivec3(t, view), 0).r > 0.5; }
/* A hit's radiance, relit for this window (doc, section 6): the module's own light, plus each basis's
 * luminance in the colour the engine gives it, tinted by the surface where that light came diffusely. */
vec3 impFetchColor(int view, int layer, ivec2 t) {
    ivec3 at = ivec3(t, view * gImpK + layer);
    vec3 lint = vec3(0.0);
    [[dont_flatten]] if (gImpLint >= 0) lint = texelFetch(impTex[nonuniformEXT(gImpLint)], at, 0).rgb;
    vec4 alb = texelFetch(impTex[nonuniformEXT(gImpTex + 1)], at, 0);
    vec4 e = texelFetch(impTex[nonuniformEXT(gImpTex + 4)], at, 0);
    e *= e * gImpExtMax;
    float albL = dot(alb.rgb, vec3(0.2126, 0.7152, 0.0722));
    vec3 tint = mix(alb.rgb / max(albL, 0.01), vec3(1.0), alb.a);
    /* A screen is the one surface far brighter under the screens basis than its albedo could reflect:
     * it's nearly black and emits. What it sheds stays with the floor's gImpC[3]. Its programme is worked out
     * once a view, by impostorTrace: in here it would run for every fetch. */
    gImpShownE = max(gImpShownE, smoothstep(IMP_SCREEN_RATIO * 0.5, IMP_SCREEN_RATIO, e.a / max(albL, 0.005)) * e.a);
    return lint * gImpScale + tint * (gImpC[0] * e.r + gImpC[1] * e.g + gImpC[2] * e.b + gImpC[3] * e.a);
}

#include "city/impostor.glsl"

/* Turns the fetches to module k (M), in a light state. */
void impModuleSet(int k, ImpModule M, int state) {
    gImpTex = k * INTERIOR_CHANNELS;
    int c = (M.light.y >> (4 * state)) & 15;
    gImpLint = c == 15 ? -1 : gImpTex + c;
    gImpK = M.dim.z;
    gImpScale = M.bays.z * gImpLit;
    gImpExtMax = M.tier.w;
}

/* What a span of bays of a floor shows. */
struct ImpPick {
    int   m;        // the module, or -1: this floor keeps interior mapping; of a tiled floor, the side of the tile the bay looks in by
    int   state;    // the light state it shows
    bool  tiled;
    bool  mirror;   // flipped in x
    vec3  scale;    // the face's metres to the module's (x along the wall, y up, z in)
    float x0;       // where along the module the span starts, at u0, m
    float u0;       // where along the face it starts, m
};

/* The office floors behind a facade, as its vertices have them: tiled, a plan of its plate that every face shares. */
struct ImpPlate {
    bool    tiled;   // its floors are drawn from the plan p
    bool    fine;    // the facade's bays are narrow ones (facadeBayW)
    uint    depth;  // the plate's behind this face, half metres
    OtFace  face;
    OtPlate p;
};

ImpPlate impostorPlate(uint seed, int section, uint code, OtFace f, bool fine) {
    ImpPlate P;
    P.face = f;
    P.fine = fine;
    P.depth = plateDepth(code, f);
    P.tiled = facadePlan(seed, section, code, f, P.p) && tilesDrawn(P.p);
    return P;
}

/* How a floor shows its module (impostorModule) behind this face. It repeats along the floor (modules
 * are periodic in x), but every span of about a module's width gets its own start and may flip, so the
 * tile's period doesn't show; the seam falls on a mullion. It stretches so its width is whole bays, if
 * that takes under 10%, so its columns meet the mullions; else not at all. z stretches so a through
 * module's far glass is the far face. */
ImpPick impostorPick(uint seed, int section, int floorIdx, int faceDir, int bay, float bayW, float floorH, ImpPlate plate, bool far) {
    ImpPick p;
    p.m = -1; p.state = 0; p.tiled = plate.tiled;
    p.mirror = false; p.scale = vec3(1.0); p.x0 = 0.0; p.u0 = 0.0;
    if (plate.tiled) {
        // the tile at the bay's middle (a cut corner's: the one it is cut from), across the side seen from here
        if (!impostorFloor(seed, section, floorIdx)) return p;
        if (far) { p.m = 0; return p; }   // too far off to tell one from another: only that it is one of these floors
        float u = plateRay(plate.face, (float(bay) + 0.5) * bayW, vec2(0.0)).x;
        OtTile t = otTileAt(plate.p, floorIdx, plate.face.face, int(u * 256.0));
        float x = t.seen == OT_SEEN_SIDE ? t.oz + t.zu * u : t.ox + t.xu * u;
        p.m = tileSideSeen(t);
        p.state = otTileState(plate.p, floorIdx, t, tiledFloorState(plate.p, floorIdx));
        p.x0 = x; p.u0 = (float(bay) + 0.5) * bayW;
        return p;
    }
    p.m = impostorModule(seed, section, floorIdx, plate.depth);
    if (p.m < 0) return p;

    ImpModule M = interiors.impMod[p.m];
    p.state = M.light.z;
    float W = M.size.x, n = max(1.0, floor(W / bayW + 0.5)), sx = W / (n * bayW);
    p.scale.x = abs(sx - 1.0) <= 0.1 ? sx : 1.0;
    p.scale.y = M.size.y / floorH;
    if (M.dim.w == 0) p.scale.z = M.size.z / (float(plate.depth) * 0.5);
    int span = bay / int(n);
    p.u0 = float(span * int(n)) * bayW;
    uint hs = hash3i(seed ^ 0x1A7Fu, section, floorIdx, faceDir * 1024 + span);
    p.mirror = hfloat(hs) < 0.5;
    p.x0 = floor(hf(hs, 1u) * float(M.bays.x)) * M.bays.y;   // on one of its bays
    return p;
}

/* A place along the face as a place along the module. */
float impostorX(ImpPick p, float u) {
    float x = p.x0 + (u - p.u0) * p.scale.x;
    return p.mirror ? -x : x;
}

/* What lights a module at this window (doc, section 16), as the radiance of the source each basis
 * stands for. lamps: the city's lamps and shops on this facade (wallLighting, less its ambient and
 * neon). A source filling the half of a wall's view below it puts half its radiance on the wall, so
 * the street's is twice that. The neon and the towers across carry on above where the lamps give
 * out. glassT: the near glass the light comes through. floorHash: this floor's own screens. */
void impostorLight(vec3 lamps, vec3 glassT, float height, uint floorHash, float litChance) {
    // the floor's own lights: on as often as a room's in this building are (makeRoom), which is also what the
    // far term averages, and no two floors quite alike. Most of a dark floor's screens are off too.
    gImpFloor = floorHash;
    gImpLit = hf(floorHash, 33u) < litChance ? mix(0.75, 1.25, hf(floorHash, 34u)) : 0.0;
    vec3 across = vec3(0.11, 0.085, 0.06) * 2.5;     // the towers across: paneSheen's lit facades
    // and by day the towers across under the daylight (envReflection's DAY_FACADES), and the sky
    vec3 day = dayLevel() * deckLight(gSkyCover);
    gImpC[0] = (lamps * 2.0 + (across + day * DAY_FACADES) * mix(0.25, 1.0, exp(-height / 80.0))) * glassT;
    // a floor sees signs from afar, even where none stand just below it
    gImpC[1] = neonHue(gWorld) * mix(0.4, 1.0, neonDensity(gWorld)) * mix(0.35, 1.0, exp(-height / 40.0)) * 5.0 * glassT;
    gImpC[2] = (mix(CLOUD_DECK, vec3(0.03, 0.035, 0.045), 0.5) * 1.4 + dayOvercast(gSkyCover)) * glassT;
    // mostly cool, some warmer or green, breathing as what they show changes
    float k = hf(floorHash, 30u);
    vec3 screen = k < 0.65 ? vec3(0.30, 0.50, 0.85) : k < 0.85 ? vec3(0.62, 0.70, 0.80) : vec3(0.32, 0.72, 0.55);
    // and what they show changes every few seconds: the light they shed steps, over a quarter of a second
    float beat = gTime * (0.15 + 0.2 * hf(floorHash, 35u)) + hf(floorHash, 36u), scene = floor(beat);
    float was = hfloat(floorHash ^ (uint(scene) * 0x9E3779B1u)), now = hfloat(floorHash ^ (uint(scene + 1.0) * 0x9E3779B1u));
    float shows = mix(0.6, 1.2, mix(was, now, smoothstep(0.0, 0.08, fract(beat))));
    gImpC[3] = screen * shows * (0.75 + 0.25 * sin(gTime * (0.2 + 0.2 * hf(floorHash, 31u)) + 6.28 * hf(floorHash, 32u))) * (gImpLit > 0.0 ? 1.0 : 0.35);
}

/* The module's bay at x: its means, lint[0] made its own light's in a state, scaled. */
ImpBay impostorBay(int m, int state, float x) {
    ImpModule M = interiors.impMod[m];
    float W = M.size.x;
    ImpBay b = interiors.impBay[M.light.x + clamp(int((x - W * floor(x / W)) / M.bays.y), 0, int(M.bays.x) - 1)];
    b.lint[0].rgb = state > 2 ? vec3(0.0) : b.lint[state].rgb * M.bays.z;
    return b;
}

/* The mean radiance through its glass (the mid LOD), under gImpC. */
vec3 impostorBayMean(int m, int state, float x) {
    ImpBay b = impostorBay(m, state, x);
    return b.lint[0].rgb * gImpLit + gImpC[0] * b.ext.r + gImpC[1] * b.ext.g + gImpC[2] * b.ext.b + gImpC[3] * b.ext.a;
}

bool tileColourAt(int k, int state, vec3 X, bool above, float H, int tries, out vec3 c);

/* Part of a building too thin for tiles still ends at the wall it shares with the next part, which may have them and shows
 * it from its own side. Where a ray from u along the facade, y up, meets that wall before any glass: zSide is drawn in to
 * it (depth behind the facade), and party is how far along the wall, how high (by a tile's height), and 1; else z is 0. */
vec3 partyWall(ImpPlate plate, uint code, float u, float y, vec3 d, float floorH, inout float zSide) {
    OtPlate P = plate.p;
    if (!plateTiled(code) || (P.party == 0 && P.pf < 0)) return vec3(0.0);
    int face = plate.face.face;
    vec4 ray = plateRay(plate.face, u, vec2(d.x, max(d.z, 1e-3)));
    vec2 size = vec2(otLen16(P, face), otLen16(P, face + 1)) / 16.0, v = mix(ray.zw, vec2(1e-5), lessThan(abs(ray.zw), vec2(1e-5)));
    vec2 far_ = max(-ray.xy / v, (size - ray.xy) / v);
    float t = min(far_.x, far_.y);
    vec2 at = ray.xy + v * t;
    int turn = far_.x <= far_.y ? (v.x > 0.0 ? 1 : 3) : v.y > 0.0 ? 2 : 0;
    float run = turn == 0 ? at.x : turn == 1 ? at.y : turn == 2 ? size.x - at.x : size.y - at.y;
    if (!otPartyAt(P, face + turn, run * 16.0)) return vec3(0.0);
    zSide = t * max(d.z, 1e-3);
    return vec3(run, clamp((y + d.y * t) * interiors.tileRoom.x / floorH, 0.05, interiors.tileRoom.y - 0.05), 1.0);
}

/* The wall there: that of a stretch of the shallow ring, as tilesTrace has it from the other side. */
vec3 partyColour(int state, vec3 party) {
    vec3 c;
    if ((interiors.tiles.x & (1u << OT_SHALLOW)) == 0u) return vec3(0.004);
    int k = interiors.tileSide[otPiece(otSlotFirst(OT_SHALLOW * OT_CLASS_SLOTS + OT_SLOT_EDGE + 1)).module].x;
    return tileColourAt(k, state, vec3(party.xy, float(otRing16(OT_SHALLOW)) / 16.0), false, interiors.tileRoom.y, 15, c) ? c : vec3(0.004);
}

/* What the eye sees through the glass of a pick, along d (the face's frame: x along the wall, y up, z
 * into the building), entering at (u, y) on the glass (metres). The 3 views round d are each marched
 * and blended by weight, less for a view that guessed or looked off its grid. zSide: how deep (the
 * face's metres) the ray reaches the side of the building; a ray that gets that far, or to the far
 * glass of a through module, leaves: through a real window (realWindow) gImpOut says the share of the
 * pixel that does, and the rest is what's returned; else it sees the view out (throughView, from
 * worldDir and the window's height eyeY). Below the floor or above the ceiling the glass covers the
 * slab's edge, slabC. Near the eye (eyeDist) a hit's colour is filtered over its 2 x 2 texels, so a
 * texel doesn't show as a block; further off it isn't worth the fetches. party: at zSide there is no glass but the
 * wall to the next part of the building (partyWall). */
vec3 impostorTrace(ImpPick p, float u, float y, vec3 d, vec3 worldDir, float eyeY, float eyeDist, float zSide, vec3 party, vec3 slabC, bool realWindow) {
    int m = p.m;
    gImpOut = 0.0;
    ImpModule M = interiors.impMod[m];
    /* The near tier, where it's resident: the same floor at twice the texels. Whole within info.w; from
     * there it dithers away to the base tier, and likewise as it arrives, so neither pops. */
    if (M.tier.x >= 0.0) {
        float whole = interiors.info.w, k = (1.0 - smoothstep(whole, whole * 1.5, eyeDist)) * M.tier.y;
        if (k > 0.0 && fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715)))) < k) {
            m = int(M.tier.x);
            M = interiors.impMod[m];
        }
    }
    vec2 q = vec2(impostorX(p, u), y * p.scale.y);
    if (q.y < 0.0 || q.y > M.size.w) return slabC;
    d *= p.scale;
    if (p.mirror) d.x = -d.x;
    impModuleSet(m, M, p.state);
    ImpViews v;
    v.n = M.views.xy; v.kind = M.views.z; v.range = M.range;
    ImpGrid g;
    g.origin = M.grid.xy; g.tpm = M.grid.z; g.dim = M.dim.xy; g.wrapX = M.grid.w > 0.5;
    g.D = M.size.z; g.K = M.dim.z; g.lastSlot = M.views.w != 0;
    d.z = max(d.z, 1e-3);
    vec2 sigma = d.xy / d.z;
    float near = interiors.info.z, filt = near > 0.0 ? 1.0 - smoothstep(near * 0.75, near, eyeDist) : 0.0;
    float zExit = min(g.D, zSide * p.scale.z);
    // a suspended ceiling, which the module's services are all over
    bool tiles = M.light.w != 0 && FINISH_TILES(gImpFinish);
    float line = M.size.w * float(FINISH_HEIGHT), zLine = tiles && sigma.y > 1e-5 ? (line - q.y) / sigma.y : 1e9;
    if (tiles && q.y > line) return slabC;
    bool under = zLine < zExit;
    if (under) zExit = min(zLine + 0.04 / sigma.y, zExit);

    ivec3 views;
    vec3 w;
    impPickViews(v, d, views, w);
    // a view with little say isn't worth its march: the weights narrow towards the nearest, smoothly
    w = max(w - 0.12, vec3(0.0));
    w /= w.x + w.y + w.z;
    vec3 sum = vec3(0.0);
    float wsum = 0.0, wOut = 0.0;
    for (int i = 0; i < 3; ++i) {
        if (w[i] <= 1e-4) continue;
        vec3 dk = impViewDirIndex(v, views[i]);
        ImpHit h = impMarch(views[i], g, q, sigma - dk.xy / dk.z, zExit, int(M.march.x), M.march.y, int(M.march.z), false);
        float wt = w[i] * (h.unknown ? M.march.w : 1.0) * (h.outside ? M.bays.w : 1.0);
        if (h.layer >= 0) {
            gImpShownE = 0.0;
            vec3 c = impFetchColor(views[i], h.layer, h.texel);
            if (filt > 0.0) c = mix(c, impHitColor(views[i], g, h, q, sigma - dk.xy / dk.z, true, 0.15), filt);
            if (M.light.w != 0 && q.y + sigma.y * h.z < 0.04)   // the floor's own covering, over the bake's grey (these are far off: its mean)
                c *= (FINISH_CARPET(gImpFinish) && pbrLoaded(carpetOf(gImpFinish)) ? pbrAlbedoMean(carpetOf(gImpFinish)) * pbrParams(carpetOf(gImpFinish)).x : OFFICE_CONCRETE) / FLOOR_BAKED;
            [[dont_flatten]] if (gImpShownE > 0.0) {
                gImpHit = vec3(q + sigma * h.z, h.z);
                c = max(c + (impScreenShow() - gImpC[3]) * gImpShownE, vec3(0.0));
            }
            sum += c * wt;
        }
        else wOut += wt;
        wsum += wt;
    }
    // past the last layer: the far glass of a through module or the building's side, else the core wall's dark.
    // With real windows the city behind shows there, by the samples the glass leaves uncovered (windowCoverage);
    // they fade to the modelled view out as they reach their limit.
    gImpOut = 0.0;
    if (wOut > 0.0) {
        vec3 tile;
        if (under && tileColourAt(m, p.state, vec3(q.x + sigma.x * zLine, M.size.w, zLine), true, M.size.w, 6, tile)) sum += tile * (OFFICE_TILE / SLAB_BAKED) * wOut;
        else if (!under && party.z > 0.0 && zSide * p.scale.z < g.D + 0.3) sum += partyColour(p.state, party) * wOut;
        else if (!under) {
            bool leaves = M.dim.w == 0 || zExit < g.D;
            float real = leaves && realWindow ? 1.0 - smoothstep(interiors.windows.y, interiors.windows.x, eyeDist) : 0.0;
            gImpOut = real * wOut / max(wsum, 1e-6);
            sum += (leaves ? throughView(worldDir, eyeY) : vec3(0.004)) * wOut * (1.0 - real);
        }
    }
    return sum / max(wsum, 1e-6);
}

/* How well a side of a tile shows a ray: w its way along the side, up and in behind it, o where it is by the same axes. The
 * more square on the better, if its line crosses the side's plane at a height the bake has; a line that would have
 * come through the slab there has nothing in it (a steep ray that came in by another glass, or on its way out by this
 * one, whose bake it reads backwards: impMarchSpan). */
float tileSideFit(vec3 o, vec3 w, float H) {
    float y = o.y - w.y / (abs(w.z) < 1e-3 ? 1e-3 : w.z) * o.z;
    return abs(w.z) * (y > -0.9 && y < H + 0.9 ? 1.0 : 0.05);
}

/* The colour of the point X of a tile's floor, ceiling or core wall (by its front's axes: tilesTrace), for a ray whose own
 * views all missed it: more stood in front of it, as they look, than a texel's layers hold. Any view of the tile's front
 * that has it will do, so those that look over the furniture first, or from below for the ceiling. tries: how many views to look in. */
bool tileColourAt(int k, int state, vec3 X, bool above, float H, int tries, out vec3 c) {
    ImpModule M = interiors.impMod[k];
    impModuleSet(k, M, state);
    ImpViews vs;
    vs.n = M.views.xy; vs.kind = M.views.z; vs.range = M.range;
    ImpGrid g;
    g.origin = M.grid.xy; g.tpm = M.grid.z; g.dim = M.dim.xy; g.wrapX = true;
    g.D = M.size.z; g.K = M.dim.z; g.lastSlot = M.views.w != 0;
    for (int i = 0; i < min(vs.n.y * 3, tries); ++i) {
        int row = above ? vs.n.y - 1 - i / 3 : i / 3, col = vs.n.x / 2 + (i % 3 == 0 ? 0 : i % 3 == 1 ? 1 : -1);
        vec3 dk = impViewDir(vs, vec2(col, row) / vec2(vs.n - 1));
        vec2 at = X.xy - dk.xy / dk.z * X.z;
        if (at.y < 0.25 || at.y > H - 0.25) continue;   // it would come in through a slab
        bool off = false, full = false;
        ivec2 tx = impTexel(g, at, off);
        int l = impOverlap(row * vs.n.x + col, tx, g, (X.z - 0.12) / g.D, (X.z + 0.12) / g.D, full);
        if (l < 0) continue;
        c = impFetchColor(row * vs.n.x + col, l, tx);
        return true;
    }
    c = vec3(0.0);
    return false;
}

/* A point of a face's frame (plateRay's: along the face, in from it) on the plate, whichever face it is (floor_tiles.c face_axes). */
vec2 platePoint(OtPlate P, int face, vec2 q) {
    float a = float(P.a16) / 16.0, b = float(P.b16) / 16.0;
    return face == 0 ? q : face == 1 ? vec2(a - q.y, q.x) : face == 2 ? vec2(a - q.x, b - q.y) : vec2(q.y, b - q.x);
}

/* Does a ray along the floor from q, going v (a face's frame), get to glass within reach, or is it stopped by the core? */
bool plateOpen(OtPlate P, int face, vec2 q, vec2 v, float reach) {
    float len = float(otLen16(P, face)) / 16.0, wide = float(otLen16(P, face + 1)) / 16.0;
    vec2 lo = vec2(float(otIn16(P, face + 3)), float(otIn16(P, face))) / 16.0, hi = vec2(len, wide) - vec2(float(otIn16(P, face + 1)), float(otIn16(P, face + 2))) / 16.0;
    v = mix(v, vec2(1e-5), lessThan(abs(v), vec2(1e-5)));
    vec2 out_ = max(-q / v, (vec2(len, wide) - q) / v), a = (lo - q) / v, b = (hi - q) / v;
    float far_ = min(out_.x, out_.y), in_ = max(min(a.x, b.x), min(a.y, b.y)), past = min(max(a.x, b.x), max(a.y, b.y));
    return far_ < reach && !(in_ < past && past > 0.0 && in_ < far_);
}

/* The tiles of a suspended ceiling over the point m of a module, by what its slab there is lit to (slab: tileColourAt's): the module's grid
 * (G: interiors.tileGrid; src/office/floor_gen.h FloorGrid) in it, foot metres to a pixel. */
vec3 ceilingTiles(vec3 slab, vec4 G, vec2 m, float foot) {
    vec2 q = abs(fract((m - G.xz) / G.yw + 0.5) - 0.5) * G.yw;
    float tee = (1.0 - smoothstep(0.012 - foot * 0.5, 0.012 + foot * 0.5, min(q.x, q.y))) * min(0.024 / max(foot, 0.024) * 1.5, 1.0);
    return slab * mix(OFFICE_TILE, OFFICE_TEE, tee) / SLAB_BAKED;
}

#define TILE_PIXEL 0.0013   // a pixel's angle, near enough, for the carpet's mip level
#define TILE_GLASS 0.22   // past the mullions (to 0.12 in) by a texel and a half
#define TILE_ONE_VIEW 55.0   // metres from the eye to a tile: a pixel is as wide as a base tier's texel
#define TILE_MAX 8   // the tiles a ray may cross: down a face, round a corner and along the next to the far one

/* What the eye sees of a tiled floor through the glass at u along the facade, y above the floor, along d (the
 * facade's frame, as impostorTrace has it): tile after tile until everything is stopped or the ray is out by another
 * face. The core's walls are the tiles' own. gImpOut, slabC, realWindow and eyeDist are as impostorTrace's. */
vec3 tilesTrace(uint seed, ImpPlate plate, int floorIdx, float u, float y, vec3 d, float floorH, vec3 worldDir, float eyeY, float eyeDist, vec3 slabC, bool realWindow) {
    gImpOut = 0.0;
    OtPlate P = plate.p;
    float sy = interiors.tileRoom.x / floorH, H = interiors.tileRoom.y, yy = y * sy, dy = d.y * sy;
    if (yy < 0.0 || yy > H) return slabC;
    vec4 ray = plateRay(plate.face, u, vec2(d.x, max(d.z, 1e-3)));
    vec2 q = ray.xy, v = ray.zw;
    int face = plate.face.face;
    float cut = float(P.cut16) / 16.0;
    float whole = interiors.info.w, reach = interiors.info.z, dist = eyeDist;   // dist: the eye's from where the ray enters each tile
    float dither = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715))));
    float dither1 = fract(dither + 0.61803);
    vec3 sum = vec3(0.0);
    float T = 1.0, leaves = 0.0;   // what is still on its way, and what got out
    float inside = TILE_GLASS / max(d.z, 1e-3);   // how far along it is past the near glass's own mullions, which the facade draws
    uint finish = tiledFloorHash(seed, int(P.section), floorIdx);
    // a suspended ceiling stops the ray at its tiles, which everything over them is hidden by; the edge of one shows over its glass
    bool finished = interiors.impMod[interiors.tileSide[otPiece(otSlotFirst(otClass(P, face) * OT_CLASS_SLOTS + OT_SLOT_EDGE + 1)).module].x].light.w != 0, tiles = finished && FINISH_TILES(finish);
    float top = tiles ? H * float(FINISH_HEIGHT) : H;
    if (yy > top) return slabC;
    float tSlab = d.y > 1e-6 ? (top - yy) / dy : d.y < -1e-6 ? -yy / dy : 1e9;   // ... and at the ceiling or the floor
    int floorState = tiledFloorState(P, floorIdx);
    float drum = P.round_ != 0 ? drumExit(P, q, v) : 1e9;   // the glass of a round plate, which no tile's edge is
    bool walls = P.wall != 0 || P.party != 0 || P.pf >= 0;   // some of its sides aren't glass to see out by
    [[loop]] for (int i = 0; i < TILE_MAX; ++i) {
        float nearK = 1.0 - smoothstep(whole, whole * 1.5, dist), filt = reach > 0.0 ? 1.0 - smoothstep(reach * 0.75, reach, dist) : 0.0;
        float len = float(otLen16(P, face)) / 16.0, wide = float(otLen16(P, face + 1)) / 16.0, ring = float(otRing16(otClass(P, face))) / 16.0;
        vec2 at = q + v * (1e-3 / max(max(abs(v.x), abs(v.y)), 1e-3));   // just past the line it stands on
        OtTile t = otTileAt(P, floorIdx, face, int(clamp(at.x, 0.0, len) * 256.0));
        bool corner = t.kind == OT_CORNER, atEnd = corner && t.lo > 0.0, through = t.kind == OT_THROUGH;
        int state = otTileState(P, floorIdx, t, floorState);
        // where the ray leaves the tile: along the face, or out by the glass; an edge tile's wall stops it, and a corner's runs on into the next face's arm
        int beside = (atEnd ? face + 1 : face + 3) & 3;   // a corner's other face
        float far_ = ring + 0.45;
        if (corner) { OtRun r = otRun(P, beside); far_ = atEnd ? float(r.from) / 256.0 : wide - float(r.to) / 256.0; }
        if (through) far_ = wide;   // out by its other glass
        float tu = v.x > 1e-6 ? (t.hi - q.x) / v.x : v.x < -1e-6 ? (t.lo - q.x) / v.x : 1e9;
        float tz = v.y > 1e-6 ? (far_ - q.y) / v.y : v.y < -1e-6 ? -q.y / v.y : 1e9;
        float t1 = max(min(tu, tz), 0.0);
        bool out_ = tz < tu ? v.y < 0.0 || through : corner && (atEnd ? v.x > 0.0 : v.x < 0.0);
        if (corner && cut > 0.0) {
            float s = (atEnd ? -v.x : v.x) + v.y, c = (cut - (atEnd ? len - q.x : q.x) - q.y) / s;
            if (s < -1e-6 && c < t1) { t1 = max(c, 0.0); out_ = true; }
        }

        if (drum < t1) { t1 = max(drum, 0.0); out_ = true; }

        // the ray in the tile's module, then across the side it looks in by (x) and behind it (z)
        vec2 m = vec2(t.ox + t.xu * q.x + t.xz * q.y, t.oz + t.zu * q.x + t.zz * q.y);
        vec2 mv = vec2(t.xu * v.x + t.xz * v.y, t.zu * v.x + t.zz * v.y);
        ivec4 sides = interiors.tileSide[otPiece(t.piece).module];
        float Hm = interiors.impMod[sides.x].size.w, ky = Hm / H, ym = yy * ky, dm = dy * ky;   // a module drawn whole too has a height of its own
        /* Which side to read it by: of its front and its back, and of its left end and its right, the one the ray goes in from,
         * so that things show the face it sees; of those two the more square on. The ends' axes are z along and x in. A glass is
         * baked from 60 degrees either side, an end from 35 and only near the level: a corner, whose right and back are ends and
         * whose left is glass, is read by its glass backwards sooner than by an end that never saw this way. Its two glasses are
         * alike, first the one the ray came in by. */
        bool back = mv.y < 0.0 && sides.w >= 0 && (through || abs(dm) < 0.75 * abs(mv.y)), right = mv.x < 0.0 && (!corner || abs(dm) < 0.75 * abs(mv.x));
        int kF = back ? sides.w : sides.x, kS = right ? sides.z : sides.y;
        float atF = interiors.impMod[kF].tier.z, atS = interiors.impMod[kS].tier.z;
        vec3 oF = vec3(m.x, ym, back ? atF - m.y : m.y), wF = vec3(mv.x, dm, back ? -mv.y : mv.y);
        vec3 oS = vec3(m.y, ym, right ? atS - m.x : m.x - atS), wS = vec3(mv.y, dm, right ? -mv.x : mv.x);
        float fit = tileSideFit(oF, wF, Hm) * (corner ? (i > 0 ? 1.0 : t.seen == OT_SEEN_SIDE ? 0.6 : 1.7) : 1.6);
        float fitS = tileSideFit(oS, wS, Hm) * (corner || abs(dm) < 0.75 * abs(wS.z) ? 1.0 : 0.3);
        bool end = fitS > fit;
        int k = end ? kS : kF;
        ImpModule M = interiors.impMod[k];
        if (M.tier.x >= 0.0 && dither < nearK * M.tier.y) { k = int(M.tier.x); M = interiors.impMod[k]; }
        // the glass a spot every view missed is coloured from: a corner's front, whichever way the ray goes
        int kP = corner ? sides.x : kF;
        vec3 oP = corner ? vec3(m.x, ym, m.y) : oF, wP = corner ? vec3(mv.x, dm, mv.y) : wF;
        vec4 glassTier = interiors.impMod[kP].tier;
        if (glassTier.x >= 0.0 && dither < nearK * glassTier.y) kP = int(glassTier.x);
        vec3 o = end ? oS : oF, w = end ? wS : wF;
        if (abs(w.z) < 1e-3) w.z = w.z < 0.0 ? -1e-3 : 1e-3;
        impModuleSet(k, M, state);
        ImpViews vs;
        vs.n = M.views.xy; vs.kind = M.views.z; vs.range = M.range;
        ImpGrid g;
        g.origin = M.grid.xy; g.tpm = M.grid.z; g.dim = M.dim.xy; g.wrapX = true;
        g.D = M.size.z; g.K = M.dim.z; g.lastSlot = M.views.w != 0;
        vec2 sigma = w.xy / w.z, Q = o.xy - sigma * o.z;
        // where it meets the floor or the ceiling at the tile's very end, a little on: a texel may put that just past it
        float t2 = tSlab < t1 + 0.1 ? tSlab + (tiles && dy > 0.0 ? min(0.1, 0.03 / dy) : 0.1) : t1;
        float zA = clamp(o.z + w.z * clamp(inside, 0.0, t1), 0.0, g.D), zB = clamp(o.z + w.z * t2, 0.0, g.D);

        ivec3 views;
        vec3 wt;
        impPickViews(vs, w.z > 0.0 ? w : -w, views, wt);
        // As impostorTrace, and past the first tile narrower still: what is seen there is small, and a view more a tile is
        // most of what the tiles cost. But a view on the ray's own level is blind to the floor it meets, so there the
        // others keep their say.
        if (tSlab > t1) wt = max(wt - (i == 0 ? 0.12 : 0.3), vec3(0.0));
        wt /= wt.x + wt.y + wt.z;
        // where a texel is smaller than a pixel, one of them does, drawn by its weight
        if (dither1 < smoothstep(TILE_ONE_VIEW * 0.7, TILE_ONE_VIEW, i == 0 ? dist : dist * 1.5))
            wt = dither < wt.x ? vec3(1.0, 0.0, 0.0) : dither < wt.x + wt.y ? vec3(0.0, 1.0, 0.0) : vec3(0.0, 0.0, 1.0);
        vec3 c = vec3(0.0);
        float hits = 0.0, all_ = 0.0;
        for (int j = 0; j < 3; ++j) {
            if (wt[j] <= 1e-4) continue;
            vec3 dk = impViewDirIndex(vs, views[j]);
            vec2 drift = sigma - dk.xy / dk.z;
            ImpHit h = impMarchSpan(views[j], g, Q, drift, zA, zB, int(M.march.x), M.march.y, int(M.march.z));
            float wj = wt[j] * (h.blind ? 0.002 : h.unknown ? M.march.w : 1.0) * (h.outside ? M.bays.w : 1.0);
            all_ += wj;
            if (h.layer < 0) continue;
            gImpShownE = 0.0;
            vec3 cj = impFetchColor(views[j], h.layer, h.texel);
            if (filt > 0.0) cj = mix(cj, impHitColor(views[j], g, h, Q, drift, true, 0.15), filt);
            [[dont_flatten]] if (finished) {   // the floor's covering, over the bakes' grey
                float s = (h.z - o.z) / w.z, away = dist + s;
                if (ym + dm * s < 0.04) {
                    cj *= floorCover(finish, platePoint(P, face, q + v * s), coverLod(finish, away * TILE_PIXEL / sqrt(max(abs(d.y), 0.05)))) / FLOOR_BAKED;
                    [[dont_flatten]] if (!FINISH_CARPET(finish) && i == 0 && away < 45.0) {
                        // polished: it mirrors what is lit over it, the hung lights (floor_scene.c pendantY) or the panels
                        // or, by the glass its mirrored ray gets to, the city (officeBox, office.glsl)
                        float sin_ = abs(dm) / length(vec3(mv, dm)), F = 0.6 * min((0.04 + 0.96 * pow(1.0 - sin_, 5.0)) * 1.4, 0.8);
                        vec3 lamp;
                        bool lamps = false;
                        for (int k2 = 0; k2 < 2; ++k2) {
                            float up = k2 == 0 ? min(2.62, Hm - 0.78) : Hm * float(FINISH_HEIGHT);
                            vec3 X = oP + wP * (s + up / max(abs(dm), 1e-3));
                            if (X.z > 0.3 && X.z < interiors.impMod[kP].size.z && X.x > 0.0 && X.x < interiors.impMod[kP].size.x && tileColourAt(kP, state, vec3(X.x, up, X.z), true, Hm, 3, lamp)) { cj += min(lamp, vec3(4.0)) * F; lamps = true; break; }
                        }
                        if (!lamps && plateOpen(P, face, q + v * s, v, top / max(abs(dy), 1e-3))) cj += envReflection(vec3(worldDir.x, abs(worldDir.y), worldDir.z)) * F;
                        impModuleSet(k, M, state);
                    }
                }
            }
            [[dont_flatten]] if (gImpShownE > 0.0) {
                vec2 mh = m + mv * ((h.z - o.z) / w.z);
                gImpHit = vec3(mh.x + 19.0 * float(t.key), ym + dm * (h.z - o.z) / w.z, mh.y);
                cj = max(cj + (impScreenShow() - gImpC[3]) * gImpShownE, vec3(0.0));
            }
            c += cj * wj;
            hits += wj;
        }
        bool slab = tSlab <= t1, wall = !slab && !corner && !out_ && tz <= tu;
        float zOut = q.y + v.y * t1;
        bool beside_ = through && !slab && !out_ && zOut > ring && zOut < wide - ring;   // into what stands beside the open stretch, between the rings
        bool flank = P.wall != 0 && corner && !slab && !out_ && otWall(P, tz <= tu ? beside : face);   // the core stands beside the tile, up to the glass
        int plainK = -1;   // a plane every view missed, or no tile's bake has: the module to colour it from, and the point of that
        vec3 plainX = vec3(0.0);
        if (hits > 0.0) {
            if (slab || wall) all_ = hits;   // nothing gets past the floor, the ceiling or the core, whichever views saw it
            sum += T * c / all_;
            T *= 1.0 - hits / all_;
        } else if (slab || wall) {
            plainK = kP;
            plainX = oP + wP * (slab ? max(tSlab, 0.0) : (ring - oP.z) / max(wP.z, 1e-3));
        }
        bool shut = flank || beside_;
        [[dont_flatten]] if (!slab && (beside_ || (walls && (flank || out_)))) {
            // the core's flank, across the tile from the glass it stands against; or black glass, from inside, or the wall to the next part of the building. No tile has
            // either, so they are the wall of a stretch of the same ring
            vec2 x = q + v * t1;
            float run = tz <= tu ? (atEnd ? x.x - t.lo : x.x) : x.y;   // beside an open stretch, how far in
            if (out_ && !(corner && cut > 0.0 && (atEnd ? len - x.x : x.x) + x.y < cut + 0.01)) {
                bool here = tz < tu && v.y < 0.0;
                run = here ? x.x : atEnd ? x.y : wide - x.y;
                shut = coreGlassAt(P, here ? face : beside, run, seed, plate.fine) || otPartyAt(P, here ? face : beside, run * 16.0);
            }
            if (shut) {
                plainK = interiors.tileSide[otPiece(otSlotFirst(otClass(P, face) * OT_CLASS_SLOTS + OT_SLOT_EDGE + 1)).module].x;
                plainX = vec3(run, yy + dy * t1, ring);
                Hm = H;
            }
        }
        [[dont_flatten]] if (plainK >= 0 && T >= 0.05) {
            gImpShownE = 0.0;
            bool ceil_ = slab && dy > 0.0;
            if (ceil_) plainX.y = Hm;   // a suspended one is lit as the slab over it is
            if (tileColourAt(plainK, state, plainX, ceil_, Hm, 15, c)) {
                vec2 mp = m + mv * max(tSlab, 0.0);
                float foot = (dist + max(tSlab, 0.0)) * TILE_PIXEL / sqrt(max(abs(d.y), 0.05));
                if (ceil_ && tiles) c = ceilingTiles(c, interiors.tileGrid[otPiece(t.piece).module], mp, foot);
                else if (slab && !ceil_ && finished) c *= floorCover(finish, platePoint(P, face, q + v * max(tSlab, 0.0)), coverLod(finish, foot)) / FLOOR_BAKED;
                sum += T * c; T = 0.0;
            }
        }
        yy += dy * t1; inside -= t1; tSlab -= t1; drum -= t1; dist += t1;
        if (shut || T < 0.05 || yy < 0.0 || yy > H) break;
        if (out_) { leaves = T; T = 0.0; break; }
        q += v * t1;
        if (corner && tz <= tu) {   // on into the arm along the other face, in that face's frame
            if (atEnd) { q = vec2(q.y, len - q.x); v = vec2(v.y, -v.x); face = (face + 1) & 3; }
            else { q = vec2(wide - q.y, q.x); v = vec2(-v.y, v.x); face = (face + 3) & 3; }
        } else if (through) {   // past the middle, on along the far side's ring, in its frame
            if (zOut > wide * 0.5) { q = vec2(len - q.x, wide - q.y); v = -v; face = (face + 2) & 3; }
        } else if (!corner && tz <= tu) break;   // its wall, which every view missed
    }
    if (leaves > 0.0) {
        float real = realWindow ? 1.0 - smoothstep(interiors.windows.y, interiors.windows.x, eyeDist) : 0.0;
        gImpOut = real * leaves;
        sum += throughView(worldDir, eyeY) * leaves * (1.0 - real);
    }
    return sum + vec3(0.004) * T;
}

/* A real window's pixel: the glass covers the share of its samples that isn't seen through, and always
 * sample 0 and paneCoverage's share at least, so depth and reflections see a pane. through: the share of
 * the pixel looking out. A pixel between two shares dithers, where the views part or a window nears its
 * limit. Returns the covered share, to divide the pixel's own light by. */
float windowCoverage(float through, float F) {
    float dither = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715))));
    int k = clamp(int(floor((1.0 - through) * 4.0 + dither)), F < 0.25 ? 1 : F < 0.5 ? 2 : 3, 4);
    gl_SampleMask[0] = (1 << k) - 1;
    return float(k) * 0.25;
}
