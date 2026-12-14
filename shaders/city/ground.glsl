// Part of shaders/city.frag, which includes the parts in order: roads and their markings, sidewalks, kerbs, tactile paving, lots.

/* ======================================================================
 * Ground: asphalt with markings, sidewalks, curbs, lots
 * ==================================================================== */

vec2 laneLines(float t, float along, float half_, float aa) {
    float at = abs(t);
    float centre = band(at, 0.10, 0.24, aa);
    float dash = band(mod(along + 1.0, 9.0), 1.0, 4.78, aa);   // 3.78 m dashes every 9 m
    float lanes = 0.0;
    for (int i = 1; i <= 3; ++i) {
        float L = 3.4 * float(i);
        if (L < half_ - 1.6) lanes = max(lanes, band(at, L - 0.07, L + 0.07, aa) * dash);
    }
    float edge = band(at, half_ - 0.55, half_ - 0.42, aa);
    return vec2(max(centre, max(lanes, edge)), centre);
}

vec2 crosswalk(float lateral, float half_, float into, float walk, float aa) {
    float zone = band(into, 0.5, walk - 0.5, aa);
    float stripes = band(fract(lateral / 1.1), 0.0, 0.5, aa * 0.9);
    stripes *= 1.0 - smoothstep(half_ - 0.9, half_ - 0.6, abs(lateral));
    float stop = band(into, walk + 0.4, walk + 0.85, aa) * step(0.3, abs(lateral)) *
                 (1.0 - smoothstep(half_ - 0.7, half_ - 0.5, abs(lateral)));
    return vec2(max(zone * stripes, stop), 0.0);
}

// Road paint at carriageway uv (t across, s along, metres): lane lines, and the
// crosswalk and stop line at a crossing end. x = coverage, y = yellow.
vec2 roadPaint(vec2 uv, float half_, float len, bool crossing, float aa) {
    vec2 mk = laneLines(uv.x, uv.y, half_, aa);
    if (crossing) {
        float into = min(uv.y, len - uv.y);
        vec2 cw = crosswalk(uv.x, half_, into, 4.2, aa);
        mk = into < 5.2 ? cw : max(mk, cw);
    }
    return mk;
}

// A road bridge's deck out in the land (src/city/road_bridges.c): params.w is
// ROAD_DECK_MARK plus its road's class, and it is marked as the terrain marks
// the road (shaders/terrain/roads.glsl, shadeRoad): a freeway's (2) edge
// lines either side of its median and its dashed lanes, a trunk road's (1)
// dashed centre line and edge lines, the dashes 3 m in 12 along the road
// (uv.y, which the deck counts from a whole number of dashes), so they run
// on from the ground's. x = coverage.
const uint ROAD_DECK_MARK = 8u;
vec2 deckPaint(vec2 uv, uint cls, float aa) {
    float a = abs(uv.x), dash = band(mod(uv.y, 12.0), 0.0, 3.0, aa);
    float p = cls == 2u ? band(a, 1.5, 1.7, aa) + band(a, 12.45, 12.65, aa) + (band(a, 5.175, 5.325, aa) + band(a, 8.825, 8.975, aa)) * dash
                        : band(a, -0.075, 0.075, aa) * dash + band(a, 3.525, 3.675, aa);
    return vec2(clamp(p, 0.0, 1.0), 0.0);
}

// The paint at carriageway uv: a deck's (deck > 0, its road's class) or a street's.
vec2 markPaint(vec2 uv, float half_, float len, bool crossing, float aa, uint deck) {
    return deck > 0u ? deckPaint(uv, deck, aa) : roadPaint(uv, half_, len, crossing, aa);
}

// Road markings are thermoplastic, laid a few millimetres thick.
const float PAINT_H = 0.003;

// Tactile paving at the foot of a drop kerb (src/city/streets.c: emit_drop): concrete
// slabs 0.4 m square, each set with 7 x 7 stainless steel studs 30 mm across
// that stand 5 mm proud. uv counts from the slab grid, in metres.
const float SLAB = 0.4, STUD_PITCH = SLAB / 7.0, STUD_R = 0.015, STUD_H = 0.005;
const float STUD_COVER = 3.14159265 * STUD_R * STUD_R / (STUD_PITCH * STUD_PITCH);

// Where a view ray (V, towards the eye) crosses the top of something standing
// h proud of a surface with normal nG, as a world x/z offset from where it
// meets the surface: along the surface towards the viewer, by h over the
// cosine of the view to the normal. On level ground that is V.xz * h / V.y.
vec2 paintLift(vec3 V, vec3 nG, float h) {
    float c = dot(V, nG);
    return (V.xz - c * nG.xz) * (h / max(c, 0.02));
}

// Offset (metres) of uv from the centre of the stud whose square it is in.
vec2 studOffset(vec2 uv) { return (fract(uv / STUD_PITCH) - 0.5) * STUD_PITCH; }

// Lays the studs over the slab's surface. They are metal: little diffuse,
// a bright grey specular. As with the road paint, a stud's top shows shifted
// toward the viewer by its height, with its near side between; a ring of
// grime and shadow sits round its foot. Beyond where a stud is a pixel or so
// the pattern gives way to its average. Studs stand clear of the water, and
// water lies in the joints between slabs.
void tactileStuds(vec3 p, vec3 V, vec2 uv, vec3 T, vec3 B, vec3 nGeom, float aa,
                  inout vec3 alb, inout vec3 n, inout float rough, inout float specK, inout float ao,
                  inout float relH, inout float sink) {
    mat2 Juv = mat2(dFdx(uv), dFdy(uv)), Jw = mat2(dFdx(p.xz), dFdy(p.xz));
    mat2 toUV = abs(determinant(Jw)) > 1e-12 ? Juv * inverse(Jw) : mat2(0.0);
    vec2 lift = paintLift(V, nGeom, STUD_H);
    lift *= min(1.0, 0.03 / max(length(lift), 1e-6));
    vec2 uvTop = uv + toUV * lift;
    vec2 oTop = studOffset(uvTop), oBase = studOffset(uv);
    float e = 0.5 * aa + 0.0004;
    float covTop = 1.0 - smoothstep(STUD_R - e, STUD_R + e, length(oTop));
    float covBase = 1.0 - smoothstep(STUD_R - e, STUD_R + e, length(oBase));
    float side = max(covBase - covTop, 0.0);
    float vis = 1.0 - smoothstep(0.25, 0.6, aa / STUD_PITCH);

    vec3 sAlb, sN;
    float sRough, sAO = 1.0;
    if (pbrLoaded(PBR_TACTILE)) {
        int i = PBR_TACTILE * PBR_MAPS_PER_MATERIAL;
        vec2 st = oTop / (2.0 * STUD_R) + 0.5;
        vec2 gx = dFdx(uvTop) / (2.0 * STUD_R), gy = dFdy(uvTop) / (2.0 * STUD_R);
        sAlb = textureGrad(pbrMaps[i + PBR_ALBEDO], st, gx, gy).rgb;
        vec3 tn = textureGrad(pbrMaps[i + PBR_NORMAL], st, gx, gy).xyz * 2.0 - 1.0;
        sN = normalize(T * tn.x + B * tn.y + nGeom * tn.z);
        vec3 orm = textureGrad(pbrMaps[i + PBR_ORM], st, gx, gy).rgb;
        sAO = orm.r;
        sRough = orm.g * 0.7;   // the tops are polished by feet
    } else {
        // a low dome, brushed steel
        vec2 d = oTop / STUD_R;
        sN = normalize(nGeom + (T * d.x - B * d.y) * 0.6);
        sAlb = vec3(0.5, 0.5, 0.52) * (0.8 + 0.3 * vnoise(uvTop * 300.0, 0x57D0u));
        sRough = 0.35;
    }
    float lum = dot(sAlb, vec3(0.2126, 0.7152, 0.0722));
    float m = mix(STUD_COVER, covTop, vis);
    alb = mix(alb, sAlb * 0.12, m);
    specK = mix(specK, mix(0.45, 0.7, lum), m);
    rough = mix(rough, mix(0.3, sRough, vis), m);
    n = normalize(mix(n, sN, covTop * vis));
    ao *= mix(1.0, sAO, m);
    // the near side wall faces the viewer, dimmer and rougher
    n = normalize(mix(n, normalize(vec3(V.x, 0.0, V.z) + vec3(0.0, 0.3, 0.0)), side * vis));
    alb *= 1.0 - 0.3 * side * vis;
    // grime and shadow round its foot
    float ring = (1.0 - covBase) * (1.0 - smoothstep(STUD_R, STUD_R + 0.008, length(oBase)));
    ao *= 1.0 - 0.45 * ring * vis;
    alb *= 1.0 - 0.25 * ring * vis;
    relH += 4.0 * max(covTop, covBase) * vis;
    sink -= 3.0 * m;

    // the joints between slabs
    vec2 g = abs(fract(uv / SLAB - 0.5) - 0.5) * SLAB;
    float joint = 1.0 - smoothstep(0.002, 0.004 + aa, min(g.x, g.y));
    alb *= 1.0 - 0.5 * joint;
    ao *= 1.0 - 0.3 * joint;
    sink += 0.8 * joint;
}
/* Fine litter, too small and too many for the litter layer (src/city/litter.c):
 * flecks of paper and wrappers, dead leaves, grit and cigarette ends, and
 * flattened chewing gum on the sidewalks, more of them the more squalid the
 * street (sq, from the plan via params), over broad grimy stains. One cell
 * per pixel, each fleck inside its own cell, faded out as the cells shrink
 * toward a pixel. density: the chance of a fleck in each 0.3 m cell at full
 * squalor; gum: the chance of gum in each 0.25 m cell. */
void debris(vec2 xz, float sq, float density, float gum, float aa, inout vec3 alb, inout float rough) {
    if (sq <= 0.0) return;
    alb *= 1.0 - 0.3 * sq * smoothstep(0.45, 0.8, vnoise(xz * 0.35, 0xD1E7u));
    float px = aa / 0.3, vis = 1.0 - smoothstep(0.06, 0.18, px);
    if (vis > 0.0) {
        vec2 q = xz / 0.3, c = floor(q);
        uint h = hash2i(0xDEB1u, int(c.x), int(c.y));
        if (hfloat(h) < density * sq) {
            float a = hf(h, 3u) * 6.2831853, ca = cos(a), sa = sin(a);
            vec2 d = fract(q) - (0.3 + 0.4 * vec2(hf(h, 1u), hf(h, 2u)));
            d = vec2(ca * d.x + sa * d.y, -sa * d.x + ca * d.y);
            uint k = hash_combine(h, 4u) % 5u;
            float e = px * 0.7 + 0.01, m;
            if (k == 1u) m = 1.0 - smoothstep(1.0 - e * 12.0, 1.0, length(d / vec2(0.1, 0.05)));   // a leaf
            else {
                vec2 sz = vec2(0.04 + 0.1 * hf(h, 5u), 0.03 + 0.08 * hf(h, 6u));                // a scrap, 1-4 cm
                if (k == 4u) sz = vec2(0.05, 0.014);                                               // a cigarette end
                m = (1.0 - smoothstep(sz.x - e, sz.x + e, abs(d.x))) * (1.0 - smoothstep(sz.y - e, sz.y + e, abs(d.y)));
            }
            vec3 col = k == 0u ? vec3(0.27, 0.26, 0.245) : k == 1u ? vec3(0.13, 0.08, 0.03)
                     : k == 2u ? mix(neonColor(h >> 8) * 0.3, vec3(0.3), 0.6) : k == 3u ? vec3(0.05, 0.045, 0.04) : vec3(0.36, 0.2, 0.08);
            col *= 1.0 - 0.5 * WETNESS;   // sodden, like the litter itself
            m *= vis;
            alb = mix(alb, col, m);
            if (rough >= 0.0) rough = mix(rough, 0.7, m);
        }
    }
    float gpx = aa / 0.25, gvis = 1.0 - smoothstep(0.05, 0.14, gpx);
    if (gum > 0.0 && gvis > 0.0) {
        vec2 q = xz / 0.25, c = floor(q);
        uint h = hash2i(0x6E11u, int(c.x), int(c.y));
        if (hfloat(h) < gum * sq * sq) {
            float r = length(fract(q) - (0.25 + 0.5 * vec2(hf(h, 1u), hf(h, 2u)))) / (0.03 + 0.03 * hf(h, 3u));
            float m = (1.0 - smoothstep(1.0 - gpx * 20.0, 1.0, r)) * gvis;
            alb = mix(alb, vec3(0.035, 0.034, 0.033) + 0.03 * hf(h, 4u), m);
            if (rough >= 0.0) rough = mix(rough, 0.5, m);
        }
    }
}

/* Gully grates (PBR_DRAIN): cast iron, set flush in the gutter against the
 * kerb, where the run-off drains away. One lies just past the stop line at
 * each end of a carriageway with crossings, upstream of the drop kerbs where
 * the water would pool, or near each end of one without; more lie between,
 * no further apart than GULLY_PITCH, now and then one left out. A short
 * carriageway has one, midway. The slots run across the road, as cyclists'
 * wheels need. */
const float GULLY_GAP = 0.02;     // metres from the kerb face to the frame
const float GULLY_PITCH = 30.0;   // the most metres between grates along a kerb

// The grate at carriageway uv, if one lies there: st across its image (x out
// from the kerb, y along the road). half_, len: the carriageway's.
bool gullyAt(vec2 uv, float half_, float len, bool xing, out vec2 st) {
    float size = pbrTile(PBR_DRAIN).x;
    float end = xing ? 5.4 : 1.0;   // past the stop line, or clear of the junction
    float span = len - 2.0 * end - size;
    float n = span > 0.0 ? ceil(span / GULLY_PITCH) : 0.0;
    float k = n > 0.0 ? clamp(floor((uv.y - end) / (span / n) + 0.5), 0.0, n) : 0.0;
    float s0 = n > 0.0 ? end + span * k / n : (len - size) * 0.5;
    st = vec2(half_ - abs(uv.x) - GULLY_GAP, uv.y - s0) / size;
    if (len < size + 1.0 || any(lessThan(st, vec2(0.0))) || any(greaterThan(st, vec2(1.0)))) return false;
    if (k == 0.0 || k == n) return true;   // the ends always have one
    return hfloat(hash3i(0x6011u ^ floatBitsToUint(len), int(k), uv.x > 0.0 ? 1 : 0, 7)) < 0.75;
}

// The houses' yards (src/city/yards.c, HM7a): a lot whose params y is YARD_P (+1: the plot's z runs against the
// grain's normal), its finish (YF_*, src/gen/home.h) in params w's low four bits and its marks (YK_*) over them, its
// wear in params z; uv metres from its site's corner along the row (x) and into the plot (y), the site's size in aux
// (centimetres, x | y << 16), the row's direction (an angle's float bits) in the seed. The site's material is laid
// from its corner with its relief at true depth (pbrGrainRelief), so joints and edges fall where the site's do; over
// it the yard's own: a poured slab's saw-cut joints, moss in the joints, weeds and grit along its margins, a drive's
// oil and its fall to the street, a path's worn middle, a channel drain's slotted grate.
const uint YARD_P = 2u;
const uint YF_CONCRETE = 0u, YF_FLAGS = 1u, YF_BLOCK = 2u, YF_BRICK = 3u, YF_FLAGSTONE = 4u, YF_GRAVEL = 5u, YF_TERRACOTTA = 6u,
           YF_EARTH = 7u, YF_TARMAC = 8u, YF_SOIL = 9u, YF_MULCH = 10u, YF_GRATE = 12u, YF_SETTS = 13u;
const uint YK_OIL = 1u, YK_WORN = 2u, YK_CHANNEL = 4u, YK_BAYS = 8u;
int yardMaterial(uint f) {
    return f == YF_FLAGS ? PBR_YARD_FLAGS : f == YF_BLOCK ? PBR_YARD_BLOCK : f == YF_BRICK ? PBR_YARD_BRICK :
           f == YF_FLAGSTONE ? PBR_YARD_FLAGSTONE : f == YF_GRAVEL ? PBR_YARD_GRAVEL : f == YF_TERRACOTTA ? PBR_YARD_TERRACOTTA :
           f == YF_EARTH ? PBR_YARD_EARTH : f == YF_TARMAC ? PBR_LOT_ASPHALT : f == YF_SOIL ? PBR_LAND_SOIL :
           f == YF_MULCH ? PBR_MULCH : f == YF_SETTS ? PBR_YARD_SETTS : PBR_YARD_CONCRETE;
}
void shadeYard(vec3 w, vec3 V, vec2 uv, uint seed, uvec4 prm, float aa, out vec3 alb, inout vec3 n, inout float ao, inout float rough,
               inout float specK, inout float relH, inout float relBroad, inout float sink, inout float jointLevel) {
    uint fin = prm.w & 15u, marks = prm.w >> 4u;
    float wear = float(prm.z) / 255.0;
    vec2 size = vec2(float(vAux & 0xFFFFu), float(vAux >> 16u)) * 0.01;
    vec3 nGeom = n, T, B;
    grainFrame(seed, T, B);                       // T along the row; -B its grain's normal
    vec3 into = prm.y == YARD_P ? -B : B;         // the way uv.y runs: into the plot
    B = -into;                                    // the image's up: q.y runs down it, into the plot
    vec2 gx = dFdx(uv), gy = dFdy(uv);
    int m = yardMaterial(fin);
    float h = 0.5;
    if (fin == YF_SOIL) {
        // the land's soil (its file's params are the land's): sampled as it is
        Surface s = samplePBR(m, uv / pbrTile(m), T, B, nGeom);
        alb = s.albedo * pbrAlbedoScale(m) * 0.9;
        n = s.n; ao = s.ao; rough = s.rough; h = s.height;
    } else {
        Grain g = pbrGrainRelief(m, uv, gx, gy, T, B, nGeom, V);
        vec2 st = materials[m].relief.z > 0.0 && !gReliefOff ? gRelSt : uv / pbrTile(m);
        h = textureGrad(pbrMaps[m * PBR_MAPS_PER_MATERIAL + PBR_ORM], st, gx / pbrTile(m), gy / pbrTile(m)).b;
        alb = g.tint * pbrAlbedoMean(m) * pbrAlbedoScale(m);
        n = g.n; ao = g.ao; rough = g.rough;
    }
    specK = 0.04;
    relH = pbrRelief(m, h);
    relBroad = pbrRelief(m, pbrBroadHeight(m, uv / pbrTile(m), 4.0));
    bool jointed = fin == YF_FLAGS || fin == YF_BLOCK || fin == YF_BRICK || fin == YF_FLAGSTONE || fin == YF_TERRACOTTA || fin == YF_SETTS;
    jointLevel = jointed ? -0.3 : fin == YF_EARTH || fin == YF_GRAVEL ? -0.15 : -1.0;
    float low = 1.0 - smoothstep(-0.6, 0.0, relH);   // down in the relief: the joints, the hollows

    // a poured slab's saw-cut joints: square across it about every 3 m, whole bays from its own edges
    if (fin == YF_CONCRETE && size.x > 0.0) {
        vec2 bays = max(floor(size / 3.0 + 0.5), 1.0), pitch = size / bays;
        vec2 f = abs(fract(uv / pitch + 0.5) - 0.5) * pitch;   // metres to the nearest joint (or edge) each way
        float d = min(f.x, f.y), fw = max(fwidth(d), 1e-4);
        float cut = 1.0 - smoothstep(0.004, 0.004 + fw + aa * 0.5, d);
        cut *= step(0.05, min(min(uv.x, size.x - uv.x), min(uv.y, size.y - uv.y)));   // not along its own edges
        alb *= 1.0 - 0.6 * cut;
        ao *= 1.0 - 0.4 * cut;
        sink += 0.8 * cut;
        low = max(low, cut);
    }
    // its margins: within a few hand-widths of its edges (a wall, the house, the next yard) grit and grime gather
    float edge = size.x > 0.0 ? min(min(uv.x, size.x - uv.x), min(uv.y, size.y - uv.y)) : 10.0;
    float margin = 1.0 - smoothstep(0.0, 0.3, edge);
    float patchy = fbm(w.xz * 1.3, 0x7A41u);
    // moss and weeds: green in the joints and along the margins, more the more worn the street and the damper the corner
    if (fin != YF_GRATE && fin != YF_SOIL && fin != YF_MULCH) {
        float moss = (jointed ? low * 0.8 : low * 0.25) + margin * 0.7;
        moss *= smoothstep(0.35, 0.75, patchy + 0.35 * wear) * (0.35 + 0.65 * wear);
        vec3 green = mix(vec3(0.016, 0.026, 0.010), vec3(0.030, 0.040, 0.016), fbm(w.xz * 9.0, 0x7A42u));
        alb = mix(alb, green, clamp(moss, 0.0, 0.85));
        rough = mix(rough, 0.9, moss);
        // grit and soot in the angle along the margins
        alb *= 1.0 - 0.35 * margin * (0.5 + 0.5 * wear);
    }
    // the city's soot and stains, as the paving's
    alb *= 0.65 + 0.35 * smoothstep(0.2, 0.55, fbm(w.xz * 0.15, 0x7A43u));
    alb *= mix(1.0, 0.8, wear * smoothstep(0.45, 0.8, fbm(w.xz * 0.5, 0x7A44u)));
    // a drive's oil: blotches where cars stand and down its middle, glossy; its fall to the street, where water collects
    if ((marks & YK_OIL) != 0u) {
        vec2 c = uv - vec2(0.5 * size.x, 0.0);
        float lane = exp(-c.x * c.x / 0.18);
        float blot = smoothstep(0.55, 0.8, fbm(uv * vec2(1.6, 0.8), 0x7A45u)) * lane * smoothstep(1.0, 3.0, uv.y);
        alb *= 1.0 - 0.55 * blot;
        rough = mix(rough, 0.25, 0.7 * blot);
        float tyres = exp(-pow(abs(c.x) - 0.78, 2.0) / 0.02) * (0.3 + 0.7 * wear);
        alb *= 1.0 - 0.2 * tyres;
        sink += 0.45 * (1.0 - smoothstep(0.0, 1.8, uv.y));
    }
    // a path's middle worn smooth and paler by feet
    if ((marks & YK_WORN) != 0u && size.x > 0.0) {
        float mid = 1.0 - smoothstep(0.15, 0.5, abs(uv.x - 0.5 * size.x) / max(size.x, 0.3) * 2.0);
        alb *= 1.0 + 0.12 * mid * (1.0 - low);
        rough = mix(rough, rough * 0.8, mid);
    }
    // a back lane's channel (HM7b1a): a shallow dish down its middle where the rain runs, darker and wet first; a concrete
    // lane's cast as a strip of its own between the slabs either side; cast-iron gully grates in it every 18 m
    if ((marks & YK_CHANNEL) != 0u && size.y > 0.0) {
        float c = abs(uv.y - 0.5 * size.y);
        float dish = 1.0 - smoothstep(0.1, 0.4, c);
        alb *= 1.0 - 0.3 * dish * (0.6 + 0.4 * wear);
        rough = mix(rough, rough * 0.8, dish);
        sink += 0.9 * dish;
        low = max(low, 0.5 * dish);
        if (fin == YF_CONCRETE) {
            float fw = max(fwidth(c), 1e-4), jt = 1.0 - smoothstep(0.004, 0.004 + fw + aa * 0.5, abs(c - 0.3));
            alb *= 1.0 - 0.55 * jt; ao *= 1.0 - 0.4 * jt; sink += 0.6 * jt;
        }
        vec2 gq = vec2(mod(uv.x + 9.0, 18.0) - 9.0, uv.y - 0.5 * size.y);
        if (abs(gq.x) < 0.25 && abs(gq.y) < 0.2 && uv.x > 3.0 && uv.x < size.x - 3.0) {
            float frame = 1.0 - smoothstep(0.03, 0.045, min(0.25 - abs(gq.x), 0.2 - abs(gq.y)));
            vec2 lift = vec2(dot(-V, T), dot(-V, into)) / max(dot(V, nGeom), 0.15) * 0.12;
            float slotTop = step(0.45, fract(gq.y / 0.035)), slotLow = step(0.45, fract((gq.y + lift.y) / 0.035));
            float slot = (1.0 - frame) * slotTop;
            vec3 iron = vec3(0.045, 0.043, 0.042) * (0.8 + 0.4 * fbm(uv * 30.0, 0x7A49u));
            alb = mix(iron, mix(vec3(0.02), vec3(0.003), slotLow), slot);
            n = normalize(mix(nGeom, normalize(vec3(V.x, 0.0, V.z) + 1e-4), 0.6 * slot));
            ao = mix(1.0, 0.25, slot); rough = mix(0.5, 1.0, slot); specK = 0.04;
            relH = 1.0; sink = -3.0; jointLevel = -1.0;
            return;
        }
    }
    // a run of parking bays (HM8c): white lines across it every 2.5 m from its start, out from the aisle's side (uv.y 0)
    // to its back, thermoplastic worn through where the wheels turn over it and grimed with the court
    if ((marks & YK_BAYS) != 0u && size.x > 0.0) {
        float d = abs(uv.x - 2.5 * floor(uv.x / 2.5 + 0.5));   // metres to the nearest line
        float fw = max(fwidth(d), 1e-4);
        float line = 1.0 - smoothstep(0.05, 0.05 + fw + aa * 0.5, d);
        line *= smoothstep(0.2, 0.25, uv.y) * (1.0 - smoothstep(size.y - 0.08, size.y - 0.03, uv.y));
        float worn = smoothstep(0.35, 0.75, fbm(uv * vec2(3.0, 1.2), 0x7A4Au) + 0.45 * wear - 0.1);
        worn = max(worn, (1.0 - smoothstep(0.4, 1.3, uv.y)) * 0.6 * (0.4 + 0.6 * wear));   // tyres over its aisle end
        line *= 1.0 - 0.85 * worn;
        alb = mix(alb, vec3(0.50, 0.49, 0.45) * (0.75 + 0.25 * fbm(w.xz * 0.6, 0x7A4Bu)), line);
        rough = mix(rough, 0.55, line);
        low *= 1.0 - line;
    }
    // earth: swept smooth in arcs, darker where trodden; soil and mulch dark and damp at the bed's edging
    if (fin == YF_EARTH) alb *= 0.85 + 0.25 * fbm(vec2(length(uv - size * 0.5) * 2.0, 0.0), 0x7A46u);
    if (fin == YF_SOIL || fin == YF_MULCH) { alb *= 1.0 - 0.3 * margin; sink += 0.2 * margin; }

    // a channel drain: a galvanised frame either side and slots across, the dark of the channel under them, seen down
    // into as the eye moves (its depth 0.1 m)
    if (fin == YF_GRATE) {
        float across = uv.y / max(size.y, 0.05);   // 0 .. 1 over its width
        float frame = 1.0 - smoothstep(0.12, 0.18, min(across, 1.0 - across));
        vec2 lift = vec2(dot(-V, T), dot(-V, into)) / max(dot(V, nGeom), 0.15) * 0.1;
        float slotTop = step(0.42, fract(uv.x / 0.028)), slotLow = step(0.42, fract((uv.x + lift.x) / 0.028));
        float slot = (1.0 - frame) * slotTop;
        vec3 steel = vec3(0.10, 0.10, 0.095) * (0.8 + 0.4 * fbm(uv * 30.0, 0x7A47u));
        alb = mix(steel, mix(vec3(0.03), vec3(0.004), slotLow), slot);   // its floor dark, a bar's wall where the eye sees past it
        alb *= 1.0 - 0.4 * wear * smoothstep(0.4, 0.8, fbm(uv * 4.0, 0x7A48u));   // rust and grime
        n = normalize(mix(nGeom, normalize(vec3(V.x, 0.0, V.z) + 1e-4), 0.6 * slot));
        ao = mix(1.0, 0.2, slot);
        rough = mix(0.45, 1.0, slot);
        specK = 0.04;
        relH = 1.0; sink = -3.0; jointLevel = -1.0;   // the water runs away through it
    }
}

// Ground. Carriageway quads carry uv = (offset from the centre line, distance
// along), their length in the seed and half-width (quarter metres) in params;
// the plain asphalt underneath (half-width 0) fills junctions and verges.
vec3 shadeGround(uint mat, vec3 p, vec3 n, vec3 V, vec2 uv, uint seed, uvec4 prm) {
    vec3 w = gWorld;
    float aa = max(fwidth(p.x), fwidth(p.z)) * 0.7 + 0.004;
    vec3 alb;
    float shin = 16.0, specK = 0.08, ao = 1.0;
    float rough = -1.0;   // >= 0: GGX with F0 = specK (authored materials)
    vec3 nGeom = n;
    // wet coat inputs (authored materials): relative height of the surface's
    // relief, and how far ruts, gutters and joints sink it further
    bool wettable = false;
    float relH = 0.0, relBroad = 0.0, sink = 0.0, jointLevel = -1.0;
    float paintC = 0.0;   // road paint coverage (raised: stays out of the standing water)
    vec3 lampPool = vec3(0.0);   // a freeway deck's median lamps' light

    if (mat == MAT_ROAD) {
        // Base asphalt (authored or procedural), then markings and covers
        // layered over it, then grime.
        bool pbr = pbrLoaded(PBR_ROAD);
        float big = vnoise(w.xz * 0.045, 0xA6u);
        Surface s;
        if (pbr) {
            // world-planar, so carriageways and the junction fill match across their seams
            // (the tile must divide 64 chunks, where the world coordinates wrap: road.json);
            // +x is image right, -z image up
            s = samplePBR(PBR_ROAD, w.xz / pbrTile(PBR_ROAD), vec3(1.0, 0.0, 0.0), vec3(0.0, 0.0, -1.0), n);
            s.albedo *= pbrAlbedoScale(PBR_ROAD);
        } else {
            float nn = fbm(w.xz * 0.45, 0xA5u);
            s = Surface(vec3(0.030, 0.030, 0.033) * (0.7 + 0.6 * nn) * (0.75 + 0.5 * big), n, 1.0, 0.5, 0.5);
        }
        // patched / resurfaced rectangles
        vec2 pc = floor(w.xz / 7.0);
        uint ph = hash2i(0xA7u, int(pc.x), int(pc.y));
        if (hfloat(ph) < 0.12) s.albedo *= 0.75;

        float half_ = float(prm.y) * 0.25;
        uint deck = prm.w >= ROAD_DECK_MARK ? prm.w - ROAD_DECK_MARK : 0u;   // a road bridge's deck, its road's class
        if (deck == 2u) s.albedo = mix(s.albedo, vec3(0.11), band(abs(uv.x), -1.0, 0.8, aa));   // a freeway's concrete median
        if (deck > 0u) s.albedo *= mix(1.0, 1.5, smoothstep(half_ - 0.1, half_ + 0.1, abs(uv.x)));   // its shoulders' lighter strip
        if (deck == 2u) {
            // the median's sodium lamps every 60 m, as out in the land (shaders/terrain/roads.glsl, shadeRoad):
            // a pool round each, longer along the road, and their mean once a pixel spans several
            float a = abs(uv.x), ds = uv.y - 60.0 * floor(uv.y / 60.0 + 0.5), pxs = max(fwidth(uv.y), 1e-3);
            float pool = exp(-ds * ds / (2.0 * 14.0 * 14.0) - a * a / (2.0 * 11.0 * 11.0));
            float mean = 2.5066 * 14.0 / 60.0 * exp(-a * a / (2.0 * 11.0 * 11.0));
            lampPool = vec3(1.0, 0.55, 0.22) * 1.4 * mix(pool, mean, clamp(pxs / 30.0, 0.0, 1.0));
        }
        vec2 mk = vec2(0.0);
        float dCurb = 10.0, side = 0.0, rim = 0.0;
        vec3 tilt = vec3(0.0);
        float wear = 0.45 + 0.55 * smoothstep(0.25, 0.6, fbm(w.xz * 1.7, 0xA8u));
        mat2 Juv = mat2(0.0), toUV = mat2(0.0);   // uv's screen derivatives; world x/z offsets into uv
        if (half_ > 0.0) {
            float len = uintBitsToFloat(seed);
            bool xing = (prm.z & 1u) != 0u;
            // The paint stands PAINT_H proud. A view ray crosses the paint's top
            // nearer the eye than it meets the asphalt, so the top shows shifted
            // toward the viewer, with the near edge's side wall between. uv are
            // metres; the screen derivatives map world offsets into them.
            mat2 Jw = mat2(dFdx(p.xz), dFdy(p.xz));
            Juv = mat2(dFdx(uv), dFdy(uv));
            toUV = abs(determinant(Jw)) > 1e-12 ? Juv * inverse(Jw) : mat2(0.0);
            vec2 lift = paintLift(V, nGeom, PAINT_H);
            lift *= min(1.0, 0.15 / max(length(lift), 1e-6));
            vec2 uvTop = uv + toUV * lift;
            vec2 mTop = markPaint(uvTop, half_, len, xing, aa, deck);
            vec2 mBase = markPaint(uv, half_, len, xing, aa, deck);
            mk = vec2(max(mTop.x, mBase.x), max(mTop.y, mBase.y));
            side = max(mBase.x - mTop.x, 0.0);
            // the rounded edges of the top catch the light: its slope from the coverage gradient
            float e = aa * 0.5 + 0.002;
            vec2 g = vec2(markPaint(uvTop + vec2(e, 0.0), half_, len, xing, aa, deck).x - mTop.x,
                          markPaint(uvTop + vec2(0.0, e), half_, len, xing, aa, deck).x - mTop.x) / e;
            vec2 gw = transpose(toUV) * g;
            tilt = -vec3(gw.x, 0.0, gw.y) * PAINT_H * wear;
            // water dams up against the paint's edges, and grime collects in the angle
            rim = max(markPaint(uv, half_, len, xing, aa + 0.025, deck).x - mk.x, 0.0) * wear;
            dCurb = half_ + (deck > 0u ? 2.0 : 0.0) - abs(uv.x);   // a deck's parapet stands beyond its shoulder (PLAN_ROAD_SHOULDER)
            // run-off pools in the gutter at the foot of each drop kerb
            if (xing) sink += 0.9 * band(min(uv.y, len - uv.y), 0.3, 3.9, 0.3) * (1.0 - smoothstep(0.15, 0.9, dCurb));
            // ruts faintly worn into the wheel paths, 0.85 m either side of each lane's centre
            float u = mod(abs(uv.x), 3.4);
            sink += 0.2 * (exp(-(u - 0.85) * (u - 0.85) / 0.04) + exp(-(u - 2.55) * (u - 2.55) / 0.04));
        }
        sink += 0.6 * (1.0 - smoothstep(0.1, 0.35, dCurb));   // the gutter along the kerb
        if (pbr) sink += 0.6 * hollow(w.xz, 0.25, 0x7E7Bu);
        // speckled with the glass beads and grit pressed into it
        float bead = vnoise(w.xz * 45.0, 0xA8Bu) * (1.0 - smoothstep(0.004, 0.02, aa));
        vec3 paint = mix(vec3(0.42, 0.41, 0.38), vec3(0.45, 0.30, 0.05), mk.y) * (1.0 - 0.3 * side) * (0.88 + 0.24 * bead);
        paintC = mk.x * wear;
        vec3 nAsphalt = s.n;
        s = layer(s, n, paint, 0.45, paintC);
        // the coat follows the asphalt's coarse grain a little; the bevel on its
        // top, and the side wall, which faces the viewer
        s.n = normalize(mix(s.n + (nAsphalt - n) * 0.35 * paintC + tilt, normalize(vec3(V.x, 0.0, V.z) + vec3(0.0, 0.3, 0.0)), side * wear));
        sink += 1.0 * rim - 1.2 * paintC;
        s.albedo *= 1.0 - 0.35 * rim;

        // manhole covers (build_vents in src/city/streets.c finds the same ones to steam: must match)
        vec2 mc = floor(w.xz / 13.0);
        uint mh = hash2i(0xA9u, int(mc.x), int(mc.y));
        if (hfloat(mh) < 0.25 && deck == 0u) {
            vec2 c = (mc + 0.3 + 0.4 * vec2(hf(mh, 1u), hf(mh, 2u))) * 13.0;
            float r = length(w.xz - c);
            float ring = band(r, 0.30, 0.36, aa);
            float disc = 1.0 - smoothstep(0.3, 0.3 + aa, r);
            float grid = step(0.5, fract((w.x + w.z) * 6.0));
            s = layer(s, n, vec3(0.045, 0.04, 0.035) * (0.8 + 0.3 * grid), 0.35, disc);
            s.albedo *= 1.0 - ring * 0.5;
        }
        // gutter grime along the kerbs, and the debris washed into the gutter
        s.albedo *= mix(0.6, 1.0, smoothstep(0.0, 0.6, dCurb));
        debris(w.xz, float(prm.z >> 1) / 127.0, mix(0.03, 0.55, 1.0 - smoothstep(0.15, 0.7, dCurb)), 0.0, aa, s.albedo, s.rough);

        // a gully grate: its slots steep parallax mapped, the view ray stepping
        // down past the bars into the dark of the gully below
        vec2 gst;
        bool grate = half_ > 0.0 && deck == 0u && pbrLoaded(PBR_DRAIN) && gullyAt(uv, half_, uintBitsToFloat(seed), (prm.z & 1u) != 0u, gst);
        if (grate) {
            const int G = PBR_DRAIN * PBR_MAPS_PER_MATERIAL;
            float size = pbrTile(PBR_DRAIN).x, sg = uv.x > 0.0 ? -1.0 : 1.0;   // st.x runs against uv.x's sign, out from the kerb
            vec2 gx = vec2(sg * Juv[0].x, Juv[0].y) / size, gy = vec2(sg * Juv[1].x, Juv[1].y) / size;
            // the image's right and up in the world (uv are metres, so toUV's inverse turns them back)
            mat2 toW = abs(determinant(toUV)) > 1e-12 ? inverse(toUV) : mat2(1.0);
            vec3 T = vec3(toW[0].x, 0.0, toW[0].y) * sg, B = -vec3(toW[1].x, 0.0, toW[1].y);
            T = normalize(T - nGeom * dot(T, nGeom)); B = normalize(B - nGeom * dot(B, nGeom));
            float up = max(V.y, 0.12);
            vec2 duv = toUV * (-V.xz / up) * pbrParams(PBR_DRAIN).x;
            vec3 hit = steepParallax(PBR_DRAIN, pbrParams(PBR_DRAIN).y, gst, vec2(sg * duv.x, duv.y) / size, mix(48.0, 16.0, up), gx, gy);
            vec2 sp = clamp(hit.xy, 0.0, 1.0);
            vec3 orm = textureGrad(pbrMaps[G + PBR_ORM], sp, gx, gy).rgb;
            vec3 tn = textureGrad(pbrMaps[G + PBR_NORMAL], sp, gx, gy).xyz * 2.0 - 1.0;
            // down a slot the bars' walls fall into shadow, darker the deeper,
            // and face the eye rather than the sky
            float wall = smoothstep(0.02, 0.1, hit.z), shade = mix(1.0, 0.3 * (1.0 - hit.z) + 0.02, wall);
            s.albedo = textureGrad(pbrMaps[G + PBR_ALBEDO], sp, gx, gy).rgb * pbrAlbedoScale(PBR_DRAIN) * shade;
            s.n = normalize(mix(T * tn.x + B * tn.y + nGeom * tn.z, normalize(vec3(V.x, 0.0, V.z) + 1e-4), wall));
            s.ao = orm.r * shade;
            s.rough = orm.g;
        }
        alb = s.albedo; n = s.n; ao = s.ao;
        if (pbr) {
            rough = s.rough; specK = 0.04;   // dielectric F0
            wettable = true;
            relH = mix(pbrRelief(PBR_ROAD, s.height), 1.0, paintC);   // the paint fills the relief, and stands above it
            relBroad = pbrRelief(PBR_ROAD, pbrBroadHeight(PBR_ROAD, w.xz / pbrTile(PBR_ROAD), 5.0));
            jointLevel = -1.0;   // asphalt is too fine-grained for its pits to hold water
        } else {
            shin = 60.0;
            specK = (0.25 + 0.5 * big) * (1.0 - 0.6 * mk.x);   // oily, slightly slick asphalt
        }
        if (grate) { relH = 1.0; sink = -3.0; }   // the water runs away through it: none stands on it
    } else if (mat == MAT_SIDEWALK && (prm.y == 0u || prm.y == 2u) && pbrLoaded(PBR_PAVING_STONES)) {
        // authored paving laid with the block grain (uv); a drop kerb's slope (2)
        // is laid along its kerb instead (uv = along, in from the kerb line)
        vec3 T, B;
        grainFrame(seed, T, B);
        Surface s = samplePBR(PBR_PAVING_STONES, uv / pbrTile(PBR_PAVING_STONES), T, B, n);
        alb = s.albedo * pbrAlbedoScale(PBR_PAVING_STONES);
        alb *= 0.6 + 0.4 * smoothstep(0.2, 0.55, fbm(w.xz * 0.15, 0x7114u));  // stains, as below
        n = s.n; ao = s.ao;
        rough = s.rough; specK = 0.04;   // dielectric F0
        wettable = true;
        relH = pbrRelief(PBR_PAVING_STONES, s.height);
        relBroad = pbrRelief(PBR_PAVING_STONES, pbrBroadHeight(PBR_PAVING_STONES, uv / pbrTile(PBR_PAVING_STONES), 4.0));
        jointLevel = -0.3;   // the joints between slabs
        sink += 0.6 * hollow(w.xz, 0.1, 0x7E7Cu);
    } else if (mat == MAT_SIDEWALK && (prm.y == 1u || prm.y == 3u) && pbrLoaded(PBR_KERB)) {
        // authored kerb stones, laid along the edge (uv = along, inward); the
        // tactile slabs at a drop kerb (3) are cast in the same concrete
        vec3 T, B;
        grainFrame(seed, T, B);
        Surface s = samplePBR(PBR_KERB, uv / pbrTile(PBR_KERB), T, B, n);
        alb = s.albedo * pbrAlbedoScale(PBR_KERB);
        alb *= 0.6 + 0.4 * smoothstep(0.2, 0.55, fbm(w.xz * 0.15, 0x7114u));  // stains, as the paving
        n = s.n; ao = s.ao;
        rough = s.rough; specK = 0.04;   // dielectric F0
        wettable = true;
        relH = pbrRelief(PBR_KERB, s.height);
        relBroad = pbrRelief(PBR_KERB, pbrBroadHeight(PBR_KERB, uv / pbrTile(PBR_KERB), 4.0));
        jointLevel = -0.4;
    } else if (mat == MAT_CURB && pbrLoaded(PBR_KERB)) {
        // authored kerb face: uv = (metres along cross(up, n), height), so image up is -y.
        // A flat top (an entrance step's tread, a parapet's) has no such frame
        // (cross(up, n) is zero, and the normal went NaN): laid in the world instead.
        Surface s = abs(n.y) > 0.7
                  ? samplePBR(PBR_KERB, w.xz / pbrTile(PBR_KERB), vec3(1.0, 0.0, 0.0), vec3(0.0, 0.0, -1.0), n)
                  : samplePBR(PBR_KERB, uv / pbrTile(PBR_KERB), normalize(vec3(n.z, 0.0, -n.x)), vec3(0.0, -1.0, 0.0), n);
        alb = s.albedo * pbrAlbedoScale(PBR_KERB);
        n = s.n; ao = s.ao;
        rough = s.rough; specK = 0.04;   // dielectric F0
        wettable = true;   // vertical: damp, never pooled
    } else if (mat == MAT_SIDEWALK) {
        // paving runs with the block grain (uv); prm.y = 1 is the kerb-stone edge
        vec2 tp = uv / 1.2;
        vec2 ti = floor(tp), tf = fract(tp);
        float th = hfloat(hash2i(0x7111u, int(ti.x), int(ti.y)));
        float g = min(min(tf.x, 1.0 - tf.x), min(tf.y, 1.0 - tf.y)) * 1.2;
        float grout = 1.0 - smoothstep(0.012, 0.03 + aa, g);
        alb = vec3(0.080, 0.077, 0.074) * (0.78 + 0.4 * th) * (0.65 + 0.7 * fbm(w.xz * 0.7, 0x7112u));
        alb = mix(alb, vec3(0.028), grout * 0.75);
        if (prm.y == 1u || prm.y == 3u) alb = vec3(0.12, 0.115, 0.11) * (0.8 + 0.3 * fbm(w.xz * 3.0, 0x7113u));
        alb *= 0.6 + 0.4 * smoothstep(0.2, 0.55, fbm(w.xz * 0.15, 0x7114u));  // stains
        shin = 24.0; specK = 0.1;
    } else if (mat == MAT_CURB) {
        alb = vec3(0.11, 0.105, 0.10) * (0.7 + 0.5 * fbm(w.xz * 2.0 + w.y, 0x7115u));
    } else if (mat == MAT_LOT && prm.y >= YARD_P) {
        shadeYard(w, V, uv, seed, prm, aa, alb, n, ao, rough, specK, relH, relBroad, sink, jointLevel);
        wettable = true;
    } else {
        // Lots, yards and verges (asphalt), and the parks' grass (prm.y 1): the broad patches procedural,
        // the grain authored (pbrGrain) where it loaded, in the world on each face (a bridge's soffit too).
        bool park = prm.y == 1u;
        int m = park ? PBR_GRASS : PBR_LOT_ASPHALT;
        vec3 fine = vec3(0.6 + 0.8 * fbm(w.xz * (park ? 4.0 : 0.5), park ? 0x7118u : 0x7116u));
        if (pbrLoaded(m)) {
            vec3 gT, gB;
            vec2 q;
            planarFrame(n, w, gT, gB, q);
            Grain g = pbrGrain(m, q, dFdx(q), dFdy(q), gT, gB, n);
            fine = g.tint * (0.75 + 0.5 * fbm(w.xz * 0.12, park ? 0x7118u : 0x7116u));
            n = g.n; ao = g.ao;
            specK *= grainSpec(g);
        }
        if (park) {
            // rough dark grass with worn patches
            float gr = fbm(w.xz * 0.9, 0x7117u);
            alb = mix(vec3(0.020, 0.032, 0.018), vec3(0.034, 0.040, 0.022), gr) * fine;
            shin = 8.0; specK *= 0.03 / 0.08;
            if (prm.w != 0u) {
                // where blades grow (params w: src/city/city.h city_grass_param), the field they leave where
                // they give way and beyond (grass/field_city.glsl), patchy as they are (blade.vert's vVary)
                vec3 fieldAlb;
                float field = grassFieldCity(vRel, nGeom, float(prm.w - 1u) / 254.0, fieldAlb);
                alb = mix(alb, fieldAlb * (0.8 + 0.4 * gr), field);
                // darkened by the rain as its blades are (under cover too, where the
                // water runs in, though the blades there stay dry)
                alb *= grassWetDarken(WETNESS);
            }
        } else {
            alb = vec3(0.045, 0.043, 0.04) * fine;
        }
    }

    // fine debris on the paving and lots: thicker along the kerb, none on the kerb face
    if (mat == MAT_SIDEWALK) debris(w.xz, float(prm.z) / 255.0, prm.y == 1u ? 0.3 : 0.16, 1.0, aa, alb, rough);
    else if (mat == MAT_LOT) debris(w.xz, float(prm.z) / 255.0, prm.y == 1u ? 0.05 : 0.14, prm.y == 1u ? 0.0 : 0.6, aa, alb, rough);

    if (mat == MAT_SIDEWALK && prm.y == 1u) {
        // The joint where the kerb stones meet the paving (v = KERB_STONE_WIDTH): a
        // narrow gap packed with grit, dead leaves and a little moss, with the
        // stone's worn arris rounding down into it.
        float jd = KERB_STONE_WIDTH - uv.y;          // metres from the paving edge
        float fw = fwidth(uv.y) + 1e-4;
        float gap = 1.0 - smoothstep(0.015 - fw, 0.015 + fw, jd);
        float arris = 1.0 - smoothstep(0.0, 0.035, jd - 0.015);
        vec3 T, B;
        grainFrame(seed, T, B);                      // -B points into the paving
        float grit = fbm(vec2(uv.x * 30.0, jd * 60.0), 0x7119u);
        vec3 dirt = mix(vec3(0.030, 0.025, 0.018), vec3(0.075, 0.060, 0.042), smoothstep(0.3, 0.75, grit));
        dirt = mix(dirt, vec3(0.020, 0.032, 0.014), smoothstep(0.55, 0.8, fbm(vec2(uv.x * 3.0, 0.0), 0x711Au)));
        // grime washed out of the joint onto the stone beside it, patchy along the kerb
        float spill = (1.0 - smoothstep(0.0, 0.05, jd - 0.015)) * smoothstep(0.35, 0.7, fbm(vec2(uv.x * 2.0, 1.7), 0x711Bu));
        n = normalize(n - B * 0.45 * arris * (1.0 - gap));
        alb = mix(alb * (1.0 - 0.35 * spill), dirt, gap);
        ao *= mix(1.0, 0.45, gap) * (1.0 - 0.25 * arris);
        if (rough >= 0.0) rough = mix(rough, 0.92, gap);
        sink += 0.9 * gap;   // water runs into the joint
    }

    if (mat == MAT_SIDEWALK && prm.y == 3u) {
        vec3 T, B;
        grainFrame(seed, T, B);
        tactileStuds(p, V, uv, T, B, nGeom, aa, alb, n, rough, specK, ao, relH, sink);
    }

    if (mat == MAT_SIDEWALK && prm.w == 1u) {
        // A drop kerb sits low: water stands on its lowered kerb stones and
        // creeps up the foot of its slope, further the harder it rains.
        float d = prm.y == 3u ? uv.y + KERB_STONE_WIDTH : uv.y;   // in from the kerb line
        float foot = 1.0 - smoothstep(0.0, 0.2 + 0.5 * WETNESS, d - KERB_STONE_WIDTH);
        sink += 1.1 * foot * (0.55 + 0.9 * vnoise(w.xz * 1.6, 0xD20Bu));
    }

    if (wettable && WETNESS > 0.0) {
        // Under a canopy, arcade or overhang no rain falls, but water runs in,
        // so the ground stays wet and keeps its puddles; only the ripples stop.
        float wet = WETNESS;
        float open = 1.0 - shelterAt(vRel);
        gStreak = 1.0 + 3.5 * wet;
        // Wet coat: in steady rain every authored surface carries a film of water
        // (porous asphalt and stone darken, and turn glossy), but water only
        // stands where it collects: gutters, joints, faint wheel-path ruts and
        // the odd isolated hollow. The surface's own relief just breaks up the
        // puddles' edges, so the street still reads as flat.
        float level = -0.25 * wet;
        float broad = smoothstep(0.0, 0.08, level - (0.3 * relBroad + 0.05 * relH - sink));
        float fine = smoothstep(0.0, 0.1, wet * jointLevel - relH);
        // water runs off a graded street (the drape tilts its normal) instead of standing on it
        float grade = length(nGeom.xz) / max(nGeom.y, 1e-3);
        float pool = max(broad, fine) * (1.0 - smoothstep(0.02, 0.05, grade)) * smoothstep(0.3, 0.6, wet);
        alb *= mix(1.0, mix(0.55, 0.85, paintC), wet) * mix(1.0, 0.92, pool);   // paint soaks up no water
        rough = mix(rough, rough * 0.45, wet);
        n = normalize(mix(n, nGeom, 0.5 * wet));   // the film fills the fine relief
        // standing water: a smooth film over the surface, filling its relief
        rough = mix(rough, 0.03, pool);
        n = normalize(mix(n, nGeom, pool));
        // drops ringing the standing water, and faintly the film (none under cover)
        vec2 rg = ripples(w.xz, gTime, rainRate());
        n = normalize(n + vec3(rg.x, 0.0, rg.y) * mix(0.15, 1.0, pool) * open);
        ao = mix(ao, 1.0, pool);
        specK = mix(specK, 0.02, pool);   // water's F0
    }

    if (rough >= 0.0) {
        // Specular anti-aliasing: widen the lobe by how much the normal turns
        // across this pixel, so detail finer than a pixel blurs the highlight
        // instead of sparkling.
        vec3 dnx = dFdx(n), dny = dFdy(n);
        float kernel = min(0.5 * (dot(dnx, dnx) + dot(dny, dny)), 0.2);
        rough = pow(rough * rough * rough * rough + kernel, 0.25);
    }

    // --grass-debug albedo: the albedo, unlit (city.frag leaves it unhazed), as the blades show theirs
    if (int(frame.grass.z + 0.5) == GRASS_DEBUG_ALBEDO) return alb * float(GRASS_DEBUG_ALBEDO_GAIN);
    vec3 diff = ambientLight(n, p.y - gBase) * ao;
    vec3 spec = vec3(0.0);
    reliefLightsOn();   // a yard's relief shadows itself (pbrGrainRelief; none set elsewhere on the ground)
    cityLights(p, n, V, shin, specK, rough, diff, spec);
    reliefLightsOff();
    diff += neonBounce(w, p.y - gBase) * ao + lampPool * ao;
    if (rough >= 0.0) {
        // sky / haze reflection: rougher surfaces reflect closer to the normal
        float ndv = max(dot(n, V), 1e-4);
        vec3 R = normalize(mix(reflect(-V, n), n, rough * rough));
        float w = envBRDF(specK, rough, ndv) * ao;
        spec += envReflection(R) * w;
        ssrRefl(n, nGeom, rough, w);   // screen-space reflections refine this
    } else {
        // sky / haze sheen at grazing angles
        float fres = pow(1.0 - max(dot(n, V), 0.0), 5.0);
        spec += envReflection(reflect(-V, n)) * fres * specK * 2.0 * ao;
    }
    return alb * diff + spec;
}
