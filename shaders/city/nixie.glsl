/* The lifts' floor indicators: Nixie tubes behind a brushed masking plate (docs/reference/lifts/nixie_indicator.jpg), an arrow and one to
 * three figures. The plate, its bores and its screws are the module's (src/gen/pmodel_nixie.c); this is the look of them, and all that is
 * in a tube, which has depth by the ray and no geometry of its own.
 *
 * Lengths are in plate heights. A tube's own frame: q from its middle, y up, z out of the wall, 0 at its glass. Behind the glass
 * stand the anode, a honeycomb of fine wire; the cathodes, a figure of thin wire each, one behind another, of which one glows; and
 * the can at the back with its own mesh. The gas glows in a sheath round the lit cathode, not the wire itself. Neon's light is orange red
 * (585 to 640 nm, hardly any green and no blue): seen bright its middle burns out to yellow, and what it falls on stays deep orange. */

const vec2  NX_HOLE = vec2(0.305, 0.400);      // a window's half size and its corners' radius, as pmodel_nixie.c has them
const float NX_ROUND = 0.185, NX_GASKET = 0.045;
const float NX_PITCH = 0.645, NX_ARROW = 0.880;   // from one figure to the next, and from the arrow to the first
const float NX_TALL = 0.50;                    // a figure's height
const int   NX_G = 10, NX_B = 11, NX_N = 12, NX_D = 13, NX_F = 14, NX_M = 15, NX_T = 16, NX_DASH = 17, NX_UP = 18, NX_DOWN = 19;   // after the ten figures
const int   NX_LAYERS = 12;                    // the anode, ten cathodes, the back mesh
const float NX_ANODE = -0.030, NX_FIRST = -0.050, NX_STEP = 0.0085, NX_BACK = -0.170;
const vec3  NX_CORE = vec3(9.0, 1.9, 0.36), NX_SHEATH = vec3(4.2, 0.22, 0.006), NX_GLOW = vec3(1.0, 0.098, 0.0024);

float nxBox(vec2 p, vec2 b, float r) { vec2 d = abs(p) - b + r; return length(max(d, 0.0)) + min(max(d.x, d.y), 0.0) - r; }
float nxSeg(vec2 p, vec2 a, vec2 b) { p -= a; b -= a; return length(p - b * clamp(dot(p, b) / dot(b, b), 0.0, 1.0)); }
// an arc of radius r about c, `wide` radians to either side of the way `mid` points
float nxArc(vec2 p, vec2 c, float r, float mid, float wide) {
    p -= c;
    float s = sin(mid), k = cos(mid);
    p = vec2(k * p.x + s * p.y, abs(k * p.y - s * p.x));
    vec2 e = vec2(cos(wide), sin(wide));
    return e.x * p.y > e.y * p.x ? length(p - e * r) : abs(length(p) - r);
}
// How far p (figure heights from its middle) is from cathode k's wire.
float nxFigure(int k, vec2 p) {
    if (k == 9) { p = -p; k = 6; }
    if (k == NX_DOWN) { p.y = -p.y; k = NX_UP; }
    if (k == 0) { vec2 a = abs(p); return a.y < 0.24 ? abs(a.x - 0.26) : abs(length(a - vec2(0.0, 0.24)) - 0.26); }
    if (k == 1) return min(min(nxSeg(p, vec2(-0.19, 0.27), vec2(0.02, 0.5)), nxSeg(p, vec2(0.02, 0.5), vec2(0.02, -0.5))), nxSeg(p, vec2(-0.13, -0.5), vec2(0.17, -0.5)));
    if (k == 2) return min(min(nxArc(p, vec2(0.0, 0.25), 0.25, 1.3526, 1.9635), nxSeg(p, vec2(0.2048, 0.1066), vec2(-0.22, -0.5))), nxSeg(p, vec2(-0.22, -0.5), vec2(0.26, -0.5)));
    if (k == 3) return min(nxArc(p, vec2(0.0, 0.265), 0.235, 0.5672, 2.138), nxArc(p, vec2(0.0, -0.235), 0.265, -0.5672, 2.138));
    if (k == 4) return min(min(nxSeg(p, vec2(0.12, 0.5), vec2(0.12, -0.5)), nxSeg(p, vec2(0.12, 0.5), vec2(-0.26, -0.18))), nxSeg(p, vec2(-0.26, -0.18), vec2(0.26, -0.18)));
    if (k == 5) return min(min(nxSeg(p, vec2(-0.17, 0.5), vec2(0.22, 0.5)), nxSeg(p, vec2(-0.17, 0.5), vec2(-0.2066, 0.0576))), nxArc(p, vec2(-0.02, -0.19), 0.31, -0.1134, 2.33));
    if (k == 6) return min(abs(length(p - vec2(0.0, -0.235)) - 0.265), nxArc(p, vec2(0.616, -0.235), 0.881, 2.6485, 0.493));
    if (k == 7) return min(nxSeg(p, vec2(-0.25, 0.5), vec2(0.25, 0.5)), nxSeg(p, vec2(0.25, 0.5), vec2(-0.08, -0.5)));
    if (k == 8) return min(abs(length(p - vec2(0.0, 0.27)) - 0.23), abs(length(p - vec2(0.0, -0.235)) - 0.265));
    if (k == NX_G) return min(min(min(nxArc(p, vec2(0.0, 0.24), 0.26, 1.789, 1.353), nxArc(p, vec2(0.0, -0.24), 0.26, -1.5708, 1.5708)), nxSeg(p, vec2(-0.26, 0.24), vec2(-0.26, -0.24))),
                               min(nxSeg(p, vec2(0.26, -0.24), vec2(0.26, -0.02)), nxSeg(p, vec2(0.26, -0.02), vec2(0.04, -0.02))));
    if (k == NX_B) {   // its upper loop the smaller, by a fifth
        float stem = min(nxSeg(p, vec2(-0.25, 0.5), vec2(-0.25, -0.5)), nxSeg(vec2(p.x, abs(p.y)), vec2(-0.25, 0.5), vec2(-0.03, 0.5)));
        return min(min(stem, nxSeg(p, vec2(-0.25, 0.055), vec2(-0.03, 0.055))), min(nxArc(p, vec2(-0.03, 0.2775), 0.2225, 0.0, 1.5708), nxArc(p, vec2(-0.03, -0.2225), 0.2775, 0.0, 1.5708)));
    }
    if (k == NX_N) return min(nxSeg(vec2(abs(p.x), p.y), vec2(0.25, 0.5), vec2(0.25, -0.5)), nxSeg(p, vec2(-0.25, 0.5), vec2(0.25, -0.5)));
    if (k == NX_D) {
        vec2 a = vec2(p.x, abs(p.y));
        return min(min(nxSeg(a, vec2(-0.25, 0.0), vec2(-0.25, 0.5)), nxSeg(a, vec2(-0.25, 0.5), vec2(-0.03, 0.5))), min(nxArc(a, vec2(-0.03, 0.22), 0.28, 0.7854, 0.7854), nxSeg(a, vec2(0.25, 0.0), vec2(0.25, 0.22))));
    }
    if (k == NX_F) return min(nxSeg(p, vec2(-0.22, 0.5), vec2(-0.22, -0.5)), min(nxSeg(p, vec2(-0.22, 0.5), vec2(0.25, 0.5)), nxSeg(p, vec2(-0.22, 0.03), vec2(0.16, 0.03))));
    if (k == NX_M) { vec2 a = vec2(abs(p.x), p.y); return min(nxSeg(a, vec2(0.27, 0.5), vec2(0.27, -0.5)), nxSeg(a, vec2(0.27, 0.5), vec2(0.0, -0.08))); }
    if (k == NX_T) return min(nxSeg(p, vec2(-0.27, 0.5), vec2(0.27, 0.5)), nxSeg(p, vec2(0.0, 0.5), vec2(0.0, -0.5)));
    if (k == NX_DASH) return nxSeg(p, vec2(-0.19, 0.0), vec2(0.19, 0.0));
    return min(nxSeg(p, vec2(0.0, 0.30), vec2(0.0, -0.5)), nxSeg(vec2(abs(p.x), p.y), vec2(0.035, 0.5), vec2(0.36, 0.01)));   // an arrow, its barbs clear of its shaft
}
// How far p is from the wires of a honeycomb, its cells `s` across, drawn a little out of true.
float nxMesh(vec2 p, float s) {
    p += 0.0045 * sin(p.yx * vec2(31.0, 27.0) + vec2(1.3, 4.1)) + 0.0025 * sin(p.yx * vec2(83.0, 71.0));
    p /= s;
    const vec2 r = vec2(1.0, 1.7320508), h = 0.5 * r;
    vec2 a = mod(p, r) - h, b = mod(p - h, r) - h;
    a = abs(dot(a, a) < dot(b, b) ? a : b);
    return (0.5 - max(a.x, dot(a, h))) * s;
}
// How much of a pixel (px across) a wire of half width w covers whose middle is d away.
float nxWire(float d, float w, float px) { float e = max(w, 0.5 * px); return clamp((e + 0.5 * px - d) / px, 0.0, 1.0) * (w / e); }
// The light a lit cathode d away throws on what stands there.
float nxCatch(float d) { return 4.5 * exp(-d / 0.024) + 0.85 * exp(-d / 0.070) + 0.06 * exp(-d / 0.24); }

/* Which cathode glows in the tube `place` figures left of the units (3: the arrow's) on a plate of `places` figures that says `num`: a floor, with
 * noughts before it, or one of pmodel.h's LIFT_SAYS_*: the ground floor (G, GF, GND), a basement (B, BF, BMT), or nothing, which is a dash in
 * every tube. So a figure's tube is never dark unless it is broken. */
const int NX_WORDS[12] = int[12](NX_G, NX_F, NX_G, NX_D, NX_N, NX_G,   NX_B, NX_F, NX_B, NX_T, NX_M, NX_B);   // units first; one figure's, two's, three's
int nixieLit(int place, int places, uint num, bool up, bool down) {
    if (place == 3) return up ? NX_UP : down ? NX_DOWN : -1;
    if (num == 254u) return NX_DASH;
    if (num >= 253u) return NX_WORDS[(num == 253u ? 6 : 0) + places * (places - 1) / 2 + place];
    return (int(num) / (place == 0 ? 1 : place == 1 ? 10 : 100)) % 10;
}

/* What is seen in a tube from q on its glass along rd (z into the wall below 0): what it gives off, and what it scatters of the room's
 * light; bend, the glass's slope there, for its reflections. lit: the cathode that glows, or -1. */
void nixieTube(vec2 q, vec3 rd, float px, int lit, bool arrow, out vec3 glow, out vec3 alb, out vec2 bend) {
    float edge = nxBox(q, NX_HOLE - NX_GASKET, NX_ROUND - NX_GASKET);   // below 0 in the glass
    float litAt = lit < 0 ? 0.0 : lit >= NX_UP ? NX_FIRST - float(lit - NX_UP) * NX_STEP * 3.0 : lit >= NX_G ? NX_FIRST - 4.0 * NX_STEP : NX_FIRST - float((lit * 7 + 3) % 10) * NX_STEP;
    vec2 g = vec2(nxBox(q + vec2(0.004, 0.0), NX_HOLE - NX_GASKET, NX_ROUND - NX_GASKET), nxBox(q + vec2(0.0, 0.004), NX_HOLE - NX_GASKET, NX_ROUND - NX_GASKET)) - edge;
    g *= 250.0;
    bend = g * (0.10 + 0.9 * smoothstep(-0.075, 0.0, edge));   // a flat front, rolled over at its edge
    glow = alb = vec3(0.0);
    float through = 1.0;
    vec2 step_ = rd.xy / max(-rd.z, 0.15);
    // where the ray leaves by the tube's side, if it does before the back
    float side = -NX_BACK;
    for (int i = 0; i < 4; ++i) side = min(side, max(side + min(-nxBox(q + step_ * side, NX_HOLE - NX_GASKET, NX_ROUND - NX_GASKET), 0.0) / max(length(step_), 0.05), 0.0));
    for (int k = 0; k < NX_LAYERS; ++k) {
        bool mesh = k == 0 || k == NX_LAYERS - 1;
        if (arrow && !mesh && k > 2) continue;
        float z = k == 0 ? NX_ANODE - 0.25 * q.x * q.x : mesh ? NX_BACK + 0.015 : arrow ? NX_FIRST - float(k - 1) * NX_STEP * 3.0 : NX_FIRST - float(((k - 1) * 7 + 3) % 10) * NX_STEP;
        // the cathodes front to back: which one stands k-th
        int own = arrow ? NX_UP + k - 1 : ((k - 1) * 3 + 1) % 10;
        if (!arrow && !mesh) z = NX_FIRST - float(k - 1) * NX_STEP;
        if (-z > side) continue;
        vec2 p = q + step_ * -z;
        float d = lit < 0 ? 9.0 : nxFigure(lit, p / NX_TALL) * NX_TALL, deep = z - litAt, near = length(vec2(d, deep));
        bool glows = lit >= 0 && (own == lit || (lit >= NX_G && k == 5 && !arrow)) && !mesh;
        if (glows) {
            float w = sqrt(1.0 + px * px / 0.00015), w2 = sqrt(1.0 + px * px / 0.0018);   // spread over the pixel, its light kept
            float a = d / (0.0055 * w), b = d / (0.0215 * w2);
            glow += through * (NX_CORE * exp(-a * a) / w + NX_SHEATH * exp(-b * b * b * b * b * b * 0.6) / w2 + NX_GLOW * (0.55 * exp(-max(d - 0.018, 0.0) / 0.016) + 0.05 * exp(-d / 0.085)));
            through *= 1.0 - 0.85 * exp(-b * b);
            continue;
        }
        float wire = mesh ? nxWire(nxMesh(k == 0 ? p : p + 0.019, k == 0 ? 0.066 : 0.050), k == 0 ? 0.0018 : 0.0014, px)
                          : nxWire(nxFigure(own, p / NX_TALL) * NX_TALL, 0.0017, px);
        float dim = k == 0 ? 0.95 : mesh ? 0.5 : 0.85;
        if (z > litAt) wire *= 1.0 - (k == 0 ? 0.55 : 0.8) * smoothstep(0.036, 0.018, d);   // before the glow itself a wire is lost in it
        glow += through * wire * dim * NX_GLOW * nxCatch(near) * (lit < 0 ? 0.0 : 1.0);
        alb += through * wire * (mesh ? vec3(0.22, 0.20, 0.18) : vec3(0.36, 0.33, 0.30)) * mix(1.0, 0.35, clamp(z / NX_BACK, 0.0, 1.0));
        through *= 1.0 - wire;
    }
    // the can: its dark back, or its side where the ray got to that first
    vec2 p = q + step_ * side;
    bool wall = side < -NX_BACK - 0.001;
    float d = lit < 0 ? 9.0 : nxFigure(lit, p / NX_TALL) * NX_TALL, near = length(vec2(d, -side - litAt));
    glow += through * NX_GLOW * nxCatch(near) * (lit < 0 ? 0.0 : wall ? 0.07 : 0.035);
    alb += through * (wall ? vec3(0.030, 0.027, 0.024) : vec3(0.012, 0.011, 0.010));
    // the tags that hold the anode, at the top and the bottom of it, a rivet in each
    vec2 tq = q + step_ * 0.06, t = vec2(tq.x, abs(tq.y) - 0.318);
    float tag = nxBox(t, vec2(0.021, 0.030), 0.005), in_ = clamp(0.5 - tag / px, 0.0, 1.0), rivet = clamp(0.5 - (length(t) - 0.0085) / px, 0.0, 1.0);
    float td = lit < 0 ? 9.0 : nxFigure(lit, (q - step_ * litAt) / NX_TALL) * NX_TALL;
    in_ *= smoothstep(0.020, 0.032, td);   // never before the glow
    glow = mix(glow, NX_GLOW * (lit < 0 ? 0.0 : 0.22 * nxCatch(length(vec2(td, 0.03)))) * (1.0 - 0.8 * rivet), in_);
    alb = mix(alb, vec3(0.20, 0.18, 0.16) * (1.0 - 0.8 * rivet) * mix(0.6, 1.0, smoothstep(0.0, -0.008, tag)), in_);
    // the rubber it is seated in, lit along its inner lip
    float seat = clamp(0.5 + edge / px, 0.0, 1.0);
    float sd = lit < 0 ? 9.0 : nxFigure(lit, q / NX_TALL) * NX_TALL, lip = exp(-max(edge, 0.0) / 0.007);
    glow = mix(glow, NX_GLOW * (lit < 0 ? 0.0 : nxCatch(sd) * (0.025 + 0.6 * lip)), seat);
    alb = mix(alb, vec3(0.012) + 0.12 * lip, seat);
}

/* The plate itself at q (its frame: from the units' tube) with normal n there (x, y along it, z out): the tubes' light on the lips and
 * walls of their windows, for `places` figures and the arrow. */
vec3 nixieSpill(vec2 q, vec3 n, int places, uint num, bool up, bool down) {
    float first = -float(places - 1) * NX_PITCH;
    int place = q.x < first - 0.5 * NX_ARROW ? 3 : int(clamp(floor(-q.x / NX_PITCH + 0.5), 0.0, float(places - 1)));
    vec2 o = q - vec2(place == 3 ? first - NX_ARROW : -float(place) * NX_PITCH, 0.0);
    int lit = nixieLit(place, places, num, up, down);
    float edge = nxBox(o, NX_HOLE, NX_ROUND);
    if (lit < 0 || edge > 0.2) return vec3(0.0);
    float d = nxFigure(lit, o / NX_TALL) * NX_TALL, in_ = max(dot(n.xy, -normalize(o + 1e-5)), 0.0);
    return NX_GLOW * nxCatch(max(d - 0.05, 0.0)) * (0.6 * in_ + 0.03 * n.z * exp(-max(edge, 0.0) / 0.03));
}
// Brushed along the plate: the streaks' slope up it and their shade (-1 .. 1), q in metres.
vec2 nixieBrushed(vec2 q, float px) {
    vec2 s = vec2(0.0);
    float a = 0.8, f = 230.0;
    for (int i = 0; i < 5; ++i) {
        float keep = a * smoothstep(1.1, 0.3, f * px);
        if (keep <= 0.0) break;
        float y = q.y * f, r = floor(y), t = y - r, u = q.x * (9.0 + 5.0 * float(i));
        vec4 h;
        for (int k = 0; k < 4; ++k) { vec2 c = vec2(floor(u + 0.37 * (r + float(k >> 1))) + float(k & 1), r + float(k >> 1)); h[k] = fract(sin(dot(c, vec2(12.9898, 78.233)) + float(i) * 5.1) * 43758.5453); }
        float x0 = fract(u + 0.37 * r), x1 = fract(u + 0.37 * (r + 1.0));
        float v0 = mix(h.x, h.y, x0 * x0 * (3.0 - 2.0 * x0)), v1 = mix(h.z, h.w, x1 * x1 * (3.0 - 2.0 * x1));
        s += keep * vec2(v1 - v0, 2.0 * mix(v0, v1, t) - 1.0);
        a *= 0.95; f *= 2.1;
    }
    return s * 0.36;
}

#ifdef EXPOSURE
/* An indicator's surface, for whoever lights it: seen from V, with normal n; yaw the way its plate faces, uv the module's, H the plate's
 * height (m); piece what of it (pmodel.h OM_NIXIE*, from OM_NIXIE); places how many figures it has; num and the arrows what it says. */
struct NixieLook { vec3 glow, alb, f0, n; float rough; };
const float NX_LANDING_H = 0.18;   // pmodel.h NIXIE_LANDING_H
NixieLook nixieLook(vec3 V, vec3 n, float yaw, vec2 uv, float H, uint piece, int places, uint num, bool up, bool down) {
    float px = max(length(dFdx(uv)), length(dFdy(uv))) * 0.8;
    // the plate's own axes: along it as it is read, up it (it always hangs upright), and out of the wall
    vec3 Z = vec3(sin(yaw), 0.0, cos(yaw)), X = vec3(Z.z, 0.0, -Z.x), Y = vec3(0.0, 1.0, 0.0);
    /* the eye settles on the room, not on a tube, and a tone curve would bleach one in the dark: it stays near one brightness on the
     * screen, a little up in a dark room and down in a bright one, so that its colour holds */
    float level = clamp(pow(EXPOSURE, 0.25), 0.45, 1.35) / EXPOSURE;
    NixieLook k;
    k.glow = k.alb = vec3(0.0);
    if (piece >= 4u) {   // a tube's glass
        int place = int(piece) - 4;
        vec2 bend;
        nixieTube(uv, vec3(dot(-V, X), dot(-V, Y), dot(-V, Z)), px, nixieLit(place, places, num, up, down), place == 3, k.glow, k.alb, bend);
        k.n = normalize(Z + X * bend.x + Y * bend.y);
        k.f0 = vec3(0.04); k.rough = 0.08;
    } else if (piece == 3u) {   // a screw: turned steel, a six-lobed socket in its head
        float r = length(uv), lobes = 0.36 + 0.075 * cos(6.0 * atan(uv.y, uv.x)), in_ = clamp(0.5 - (r - lobes) / max(px, 1e-4), 0.0, 1.0);
        k.n = n;
        k.f0 = vec3(0.50, 0.49, 0.47) * mix(1.0 + 0.3 * exp(-max(r - lobes, 0.0) / 0.06), 0.04, in_);
        k.rough = 0.26;
    } else {
        vec2 b = nixieBrushed(uv * H, px * H);
        k.n = normalize(n + Y * (b.x * 0.10));
        /* Brushed along, it smears what it mirrors up and down but hardly sideways: the room comes back as upright columns of light and
         * dark, fringed where one hair of the brushing turns a little from the next, which pass along the plate as one walks by. */
        vec3 R = reflect(-V, k.n);
        float u = 4.6 * dot(R, X) / max(dot(R, Z), 0.15) + 0.35 * b.y + yaw, u0 = floor(u), t = u - u0;
        vec2 h = fract(sin(vec2(u0, u0 + 1.0) * 127.1) * 43758.5453);
        float column = mix(h.x, h.y, t * t * (3.0 - 2.0 * t));
        k.f0 = vec3(0.50, 0.475, 0.44) * (1.0 + 0.30 * b.y) * mix(0.60, 1.85, column * column * (3.0 - 2.0 * column));
        k.rough = 0.45;
        k.glow = nixieSpill(uv, vec3(dot(n, X), n.y, dot(n, Z)), places, num, up, down);
    }
    k.glow *= level;
    // what of its turns a pixel can't hold widens the highlight: a lip is a millimetre or two across
    vec3 dx = dFdx(n), dy = dFdy(n);
    k.rough = pow(pow(k.rough, 4.0) + min(0.5 * (dot(dx, dx) + dot(dy, dy)), 0.4), 0.25);
    return k;
}
#endif
