// Part of shaders/city.frag, which includes the parts in order: the glass of the office floor being explored, in its own pass.

/* ======================================================================
 * The explored floor's glass (EI4b; src/render/office_gpu.c). While a floor is
 * drawn, the kit's glass is drawn after the clouds and the smoke, a sample a
 * pixel, over the finished scene: so the city outside is dimmed and coloured by
 * the glass with its haze and its weather, and the wet or the film on a window
 * can blur and bend what is behind it, read from a copy of the scene at half
 * size and its mips (behindTex). What a pixel lets through it gives as a colour
 * (outThrough), what it adds as another (dual-source blending).
 *
 * A pane mirrors the room behind the viewer: a ray finds what it meets
 * (RT_MASK_OFFICE; RT_MASK_SHADE), and that place is looked up in roomCube, the room as seen
 * from near the eye, a face of it redrawn each frame. Where that is a window
 * too the city is mirrored, faintly, as the outside cube has it (outside.glsl).
 * ==================================================================== */
#ifdef GLASS_PASS
layout(set = 0, binding = 16) uniform sampler2D behindTex;
layout(set = 0, binding = 17) uniform sampler2DArray roomCube;

vec3 gThrough = vec3(-1.0);   // -> outThrough: what is let by, a colour (else gTransmit)
vec3 behindAt(vec2 uv, float lod) { return UNEXPOSE(textureLod(behindTex, clamp(uv, vec2(0.002), vec2(0.998)), lod).rgb); }

// The same, spread over a texel and a half of that level, so its texels don't show as squares: for what is all blur.
vec3 behindSoft(vec2 uv, float lod) {
    vec2 t = 0.75 * exp2(lod) / vec2(textureSize(behindTex, 0));
    return 0.25 * (behindAt(uv + t * vec2(0.92, 0.38), lod) + behindAt(uv + t * vec2(-0.38, 0.92), lod) +
                   behindAt(uv + t * vec2(-0.92, -0.38), lod) + behindAt(uv + t * vec2(0.38, -0.92), lod));
}

// The room as seen at a point (camera-relative): its light, and how much of it is no window. The faces +x -x +y -y +z -z
// (office_gpu.c: cube_view), each from where the eye was as it was drawn.
vec4 roomLook(vec3 rel) {
    vec3 d = rel - frame.officeCube[0].xyz, a = abs(d);
    int ax = a.x > max(a.y, a.z) ? 0 : a.y > a.z ? 1 : 2, k = ax * 2 + (d[ax] < 0.0 ? 1 : 0);
    if (frame.officeCube[k].w <= 0.0) return vec4(0.0);
    d = rel - frame.officeCube[k].xyz;
    float s = d[ax] < 0.0 ? -1.0 : 1.0, f = max(abs(d[ax]), 0.01);
    vec4 c = textureLod(roomCube, vec3(vec2(-s * d[(ax + 1) % 3], -d[(ax + 2) % 3]) / f * 0.5 + 0.5, float(k)), 0.0);
    return vec4(c.rgb * frame.officeCube[k].w, c.a);
}

vec3 roomMirrored(vec3 rel, vec3 n, vec3 R) {
    bool black;
    float t = officeToGlass(gOff, gOffP, R, black);
    t = R.y < -1e-4 ? min(t, gOffP.y / -R.y) : R.y > 1e-4 ? min(t, (gOff.at.w - gOffP.y) / R.y) : t;   // the plate's own box
#ifdef RT_SHADOWS
    rayQueryEXT q;
    rayQueryInitializeEXT(q, tlas, gl_RayFlagsOpaqueEXT, RT_MASK_OFFICE | RT_MASK_SHADE, rel + n * 0.02, 0.0, R, max(t, 0.0) + 0.1);
    while (rayQueryProceedEXT(q)) {}
    if (rayQueryGetIntersectionTypeEXT(q, true) != gl_RayQueryCommittedIntersectionNoneEXT) t = rayQueryGetIntersectionTEXT(q, true);
#endif
    vec4 c = roomLook(rel + R * t);
    return c.rgb + (1.0 - clamp(c.a, 0.0, 1.0)) * outsideLook(rel + R * t, R) * officeWindow(gOff);
}

/* Rain on the outside of a window. q: metres along it and up; amount 0..1; px: a pixel, in metres. xy: how the water there
 * leans, as a lens; z: how much of the pixel is water. Beads stand and shrink away; runs start at the top of their stretch,
 * stick and slip down it, wander, wipe the beads out of their way and leave small ones behind them. */
vec3 rainDrop(vec2 d, float r, float px) {
    float l = length(d) / r;
    return l < 1.3 ? vec3(d / r * smoothstep(0.1, 1.0, l), 1.0 - smoothstep(1.0 - px / r, 1.0 + 0.5 * px / r, l)) : vec3(0.0);
}
vec3 rainOnGlass(vec2 q, float amount, float time, float px) {
    vec3 best = vec3(0.0);
    float wiped = 0.0;
    float fine = 1.0 - smoothstep(0.0022, 0.0060, px);
    if (amount <= 0.0 || fine <= 0.0) return best;
    const float W = 0.060, L = 1.7;
    for (int side = -1; side <= 1; ++side) {   // a run can wander over its column's edge
        float col = floor(q.x / W) + float(side);
        uint hc = hash2i(0x2A17u, int(col), 0);
        float yy = q.y / L + hf(hc, 1u) * 7.0, tile = floor(yy);
        uint h = hash2i(hc, int(tile), 1);
        if (hf(h, 2u) > 0.25 + 0.6 * amount) continue;
        float beats = 3.0 + floor(3.0 * hf(h, 3u)), u = fract(time * mix(0.05, 0.16, hf(h, 4u)) * mix(0.6, 1.3, amount) + hf(h, 5u));
        float down = clamp(u * 1.35 + 0.98 * sin(6.2831853 * beats * u) / (6.2831853 * beats), 0.0, 1.35);   // it sticks, then slips
        float y = fract(yy), head = 1.0 - down, above = (y - head) * L;
        float path = (col + 0.5) * W + (vnoise(vec2(q.y * 5.0, col), 0x2A18u) - 0.5) * W * 0.9 + (vnoise(vec2(q.y * 31.0, col), 0x2A19u) - 0.5) * 0.006;
        float dx = q.x - path, r = mix(0.0030, 0.0052, hf(h, 6u)) * smoothstep(0.0, 0.08, u);
        vec3 drop = rainDrop(vec2(dx, above * (above > 0.0 ? 0.45 : 0.8)), r, px);
        if (drop.z > best.z) best = drop;
        if (above > 0.0) {
            float age = smoothstep(0.9, 0.05, above) * smoothstep(1.7, 1.5, down * L);
            wiped = max(wiped, (1.0 - smoothstep(r * 1.2, r * 2.2, abs(dx))) * age);
            float w = r * mix(0.35, 0.75, vnoise(vec2(q.y * 60.0, col), 0x2A1Au)) * age;   // its wet track, a thin rod of water
            vec3 track = vec3(dx / max(w, 1e-5) * 0.8, 0.0, (1.0 - smoothstep(w - px, w + px, abs(dx))) * age * 0.85);
            if (track.z > best.z && w > 0.0005) best = track;
            float cell = floor(q.y / 0.011);   // what it leaves
            uint hb = hash2i(h, int(cell), 3);
            vec2 o = vec2(dx - (hf(hb, 1u) - 0.5) * r * 0.8, q.y - (cell + 0.3 + 0.4 * hf(hb, 2u)) * 0.011);
            vec3 left = rainDrop(o, r * mix(0.25, 0.6, hf(hb, 3u)) * age + 1e-5, px);
            if (hf(hb, 4u) < 0.75 && left.z > best.z) best = left;
        }
    }
    for (int i = 0; i < 2; ++i) {
        float s = i == 0 ? 0.013 : 0.0068;
        vec2 g = q / s + float(i) * 17.3;
        g.x += 0.5 * mod(floor(g.y), 2.0);
        vec2 c = floor(g);
        uint h = hash3i(0x2A1Bu, int(c.x), int(c.y), i);
        float life = time * mix(0.02, 0.06, hf(h, 1u)) + hf(h, 2u), u = fract(life);
        h = hash2i(h, int(floor(life)), 5);
        if (hf(h, 3u) > 0.20 + 0.45 * amount) continue;
        float r = s * mix(0.14, 0.38, hf(h, 4u) * hf(h, 4u)) * smoothstep(0.0, 0.05, u) * (1.0 - 0.6 * u);
        vec2 d = (fract(g) - 0.5 - (vec2(hf(h, 5u), hf(h, 6u)) - 0.5) * 0.3) * s;
        vec3 bead = rainDrop(d * vec2(1.0, d.y > 0.0 ? 0.8 : 1.0), r + 1e-5, px);
        bead.z *= 1.0 - wiped;
        if (bead.z > best.z) best = bead;
    }
    best.z *= fine;
    return best;
}

// The building's own window, from inside (or, of a floor seen through its facade, from outside).
vec3 windowPane(vec3 p, vec3 rel, vec3 V, vec3 n, float film) {
    if (frame.outside.w > 1.5) { gThrough = vec3(0.0); return outsideLook(rel, -V); }   // NEONCITY_OUTSIDE=2: the cube in place of the city
    float side = dot(n, V) < 0.0 ? -1.0 : 1.0, h = vLitter.y * (1.0 - vUV.y), wide = vLitter.x, x = vUV.x * wide;
    vec3 nv = n * side, T = vec3(n.z, 0.0, -n.x), tint = officeWindow(gOff);
    vec2 q = vec2(dot(gWorld, T), p.y), uv = gl_FragCoord.xy * frame.screen.zw;
    float px = max(length(dFdx(q)), length(dFdy(q)));
    vec3 F = windowMirror(dot(nv, V), tint);
    vec3 room = officeBounce(gOffBase, gOff, gOffP).rgb, outside = officeOutside();
    if (gOffProbes) room = officeRound(nv, V);   // on its inside (nv: to the eye)

    // the years' dirt on its outside, where no one reaches: thick along the foot and into the corners, streaked down from the head
    float edge = min(min(x, wide - x), h), foot = smoothstep(0.35, 0.0, h);
    float streak = smoothstep(0.45, 0.85, fbm(vec2(q.x * 9.0, q.y * 0.45), 0x61A5u)), cloud = fbm(q * 1.3, 0x61A6u);
    float dirt = 0.015 + 0.05 * streak * cloud + 0.14 * foot * cloud + 0.10 * smoothstep(0.10, 0.0, edge) * (0.5 + cloud);
    float rain = frame.weather.x, wash = smoothstep(0.0, 0.3, rain);
    dirt *= 1.0 - 0.35 * wash;

    // the rain, near enough to see its drops; further off, what they do to the view: softened, and smeared down in streaks
    float amount = wash * mix(0.35, 1.0, clamp(rain, 0.0, 1.0)) * mix(0.7, 1.0, hf(vSeed, 71u));
    vec3 drop = rainOnGlass(q, amount, gTime, px);
    float far_ = smoothstep(0.0016, 0.0060, px), smear = vnoise(vec2(q.x * 26.0, q.y * 1.1 + gTime * 0.25), 0x61A7u);
    float haze = amount * (0.12 + far_ * (0.18 + 0.30 * smear));

    float through = 1.0 - dirt;
    vec3 T1 = tint * (1.0 - F) * through;
    gThrough = T1 * (1.0 - haze);
    vec3 col = T1 * haze * behindSoft(uv, 1.0 + 1.6 * haze + far_);
    if (drop.z > 0.0) {   // a drop is a lens: it shows a wide view, upside down, dark at its rim
        vec3 o = (T * drop.x + vec3(0.0, drop.y, 0.0)) * (-0.42 * length(rel));
        vec4 c = frame.viewProj * vec4(rel + o, 1.0);
        vec3 seen = behindAt(c.xy / max(c.w, 1e-3) * 0.5 + 0.5, 1.5) * (1.0 - 0.55 * smoothstep(0.6, 1.0, length(drop.xy)));
        col = mix(col, T1 * seen, drop.z);
        gThrough *= 1.0 - drop.z;
    }
    if (film > 0.0) {   // a dark film up it for privacy, bubbled along its cut edge
        float y = (h - film * vLitter.y) + 0.003 * (vnoise(vec2(q.x * 40.0, 3.0), 0x61A8u) - 0.5);
        float on = 1.0 - smoothstep(-px, px, y);
        col = mix(col, tint * 0.20 * behindSoft(uv, 1.8) + vec3(0.018) * room, on);
        gThrough *= 1.0 - on;
    }
    col += dirt * (outside * 0.35 + room * 0.25);
    vec3 R = reflect(-V, nv);
    return col + roomMirrored(rel, nv, R) * F;
}

// A venetian blind let down inside a window: the facade's (blindAt), its near side lit by the room: the probes' light, and the fittings' straight on it (unshadowed: little stands between).
vec3 blindPane(vec3 V, vec3 n) {
    Room r;
    r.lit = false; r.tv = false; r.shop = false; r.person = false;
    r.light = vec3(0.0); r.bright = 0.0; r.wall = r.floorC = r.curtainC = vec3(0.3); r.blinds = 1.0; r.curtain = 0.0; r.furnZ = 0.5;
    r.h = vSeed;
    vec3 T = vec3(n.z, 0.0, -n.x), d = vec3(dot(-V, T), -V.y, dot(-V, n));
    if (d.z < 0.0) d = -d;   // the way in or the way out lies along the same line
    if (gOffProbes) {
        vec3 nv = dot(n, V) < 0.0 ? -n : n, fit = vec3(0.0), p = vRel - gC.origin.xyz;
        int first, count;
        officeCell(gOffBase, gOff, gOffP, first, count);
        for (int i = 0; i < count; ++i) {
            uvec4 l = lightRec[first + i];
            fit += (olKind(l.w) == OL_SCREEN ? gOff.screens : OFFICE_TINT[(l.w >> 23) & 3u]) * olIrradiance(l, p, nv);
        }
        gWinE = officeRound(nv, V) + fit * gOff.size.y;
    } else gWinE = officeBounce(gOffBase, gOff, gOffP).rgb * 1.5;
    gWinE += officeOutside() * 0.12;   // and what of the day comes through its slats
    if (!pbrLoaded(PBR_BLIND) || !pbrLoaded(PBR_BLIND_RAIL)) { gThrough = vec3(0.35); return gWinE * 0.25; }
    vec4 b = blindAt(r, vUV.x * vLitter.x, vLitter.x, (1.0 - vUV.y) * vLitter.y, d);
    gThrough = vec3(1.0 - b.a);
    return b.rgb * b.a;
}
#endif

vec3 officeGlass(vec3 p, vec3 rel, vec3 V, vec3 n, uint part, uint flags) {
#ifdef GLASS_PASS
    if (gOffice && (part & OPANE_WINDOW) != 0u) return windowPane(p, rel, V, n, float(flags >> 8) / 255.0);
    if (gOffice && (part & OPANE_BLIND) != 0u) return blindPane(V, n);
    if (gOffice) {
        vec3 nv = dot(n, V) < 0.0 ? -n : n, col = officePane(p, V, n, part);
        float F = paneMirror(dot(nv, V), 0.08);
        gThrough = OFFICE_GLASS * (gTransmit / (dot(OFFICE_GLASS, vec3(1.0 / 3.0)) * (1.0 - glassFresnel(nv, V)))) * (1.0 - F);
        return col + roomMirrored(rel, nv, reflect(-V, nv)) * F;
    }
#endif
    if ((part & (OPANE_WINDOW | OPANE_BLIND)) != 0u) discard;   // only their own pass draws them
    return officePane(p, V, n, part);
}
