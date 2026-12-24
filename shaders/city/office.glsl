// Part of shaders/city.frag, which includes the parts in order: the office floors' furniture.

/* ======================================================================
 * The office floors' furniture and fittings (explorable interiors EI3;
 * src/gen/pmodel_office.c, tools/office_pack.py): kit modules of one kit
 * material, PMAT_OFFICE, the vertex's piece (vAux) saying what it is (OM_*,
 * src/gen/pmodel.h). An instance's part picks a model's look (its
 * liveries' materials follow one another), a card's or a book's cell of the
 * printed matter, a screen's of what it shows, a plain box's colour or a
 * light's temperature; its flags' first bit is whether it is lit.
 *
 * Its light is a stand-in until EI4a brings the plan's own fittings and
 * their shadows: the interior bakes' calibration room, 1.2 m panels on a
 * 3.6 m grid, 4000 K, at the lobbies' level (docs/interior-impostors.md,
 * section 16). No rain, no street lamp and no sky comes into it.
 * ==================================================================== */

const uint PMAT_OFFICE = 94u;   // src/gen/pmodel.h
const uint OM_SCREEN = 14u, OM_SOFA = 15u, OM_PRINT = 16u, OM_RUG = 17u, OM_TROFFER = 18u, OM_GLOW = 19u, OM_METAL = 20u, OM_MUG = 21u, OM_PLAIN = 22u;
// each piece's material, its first look's
const int OFFICE_PBR[19] = int[19](PBR_OFFICE_CHAIR_0, PBR_OFFICE_DESK_0, PBR_OFFICE_COMPUTER, PBR_OFFICE_LAMP, PBR_OFFICE_PARTITION,
    PBR_OFFICE_FILING_CABINET, PBR_OFFICE_BLACKBOARD, PBR_OFFICE_INTRAY, PBR_OFFICE_PHONE, PBR_OFFICE_FOUNTAIN_PEN, PBR_OFFICE_ARMCHAIR,
    PBR_OFFICE_PRINTER, PBR_OFFICE_SIDE_TABLE, PBR_OFFICE_CONFERENCE_TABLE, PBR_OFFICE_SCREEN, PBR_SOFA, PBR_OFFICE_PRINT, PBR_OFFICE_RUG,
    PBR_LIGHT_FIXTURE);
// OM_PLAIN's colours by the instance's part (OFFICE_PLAIN_*): rgb, roughness. As the kit's materials (src/office/kit.c).
const vec4 OFFICE_PLAIN[6] = vec4[6](vec4(0.075, 0.08, 0.09, 0.95), vec4(0.42, 0.40, 0.37, 0.8), vec4(0.55, 0.54, 0.52, 0.9),
                                     vec4(0.03, 0.03, 0.033, 0.4), vec4(0.14, 0.075, 0.04, 0.4), vec4(0.62, 0.60, 0.56, 0.4));
const float OFFICE_KELVIN[4] = float[4](2700.0, 3000.0, 4000.0, 6500.0);
const vec2 OFFICE_CELL = vec2(8.0, 496.0) / 512.0;   // an atlas cell's margin and its image, of the cell (tools/office_pack.py)

// Where uv lies in cell k of an atlas of grid cells.
vec2 officeCell(vec2 uv, uint k, uvec2 grid) {
    k = min(k, grid.x * grid.y - 1u);
    return (vec2(k % grid.x, k / grid.x) + OFFICE_CELL.x + clamp(uv, 0.0, 1.0) * OFFICE_CELL.y) / vec2(grid);
}

// The ceiling's panels over p as seen along R from it: the share of a cone as wide as the roughness makes it that they fill.
float officePanels(vec3 R, float up, float rough) {
    if (R.y < 0.02) return 0.0;
    vec2 q = abs(fract((gWorld.xz + R.xz / R.y * up) / 3.6) - 0.5) * 3.6;   // metres from the nearest panel's middle
    float w = max(rough * rough * up / R.y * 1.5, 0.02);
    vec2 in_ = clamp((0.6 - q) / w + 0.5, 0.0, 1.0);
    return mix(in_.x * in_.y, 1.0 / 9.0, clamp(w / 3.6, 0.0, 1.0)) * smoothstep(0.02, 0.2, R.y);
}

vec3 officeLight(vec3 p, vec3 n, vec3 V, vec3 alb, vec3 f0, float rough, float ao) {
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

vec3 shadeOffice(vec3 p, vec3 rel, vec3 n, vec2 uv, uint seed, uvec4 prm, uint what) {
    vec3 V = -normalize(rel);
    uint part = prm.z;
    bool lit = (prm.w & 1u) != 0u;
    if (what == OM_GLOW) {   // a diffuser: opal, unlit or at the brightest a fitting looks (the bakes' visible cap)
        vec3 dead = officeLight(p, n, V, vec3(0.5), vec3(0.04), 0.4, 1.0);
        return lit ? kelvin(OFFICE_KELVIN[min(part, 3u)]) * 4.0 : dead;
    }
    if (what >= OM_METAL) {
        vec4 c = what == OM_MUG ? vec4(0.05, 0.05, 0.055, 0.25) : what == OM_METAL ? vec4(0.03, 0.03, 0.033, 0.4) : OFFICE_PLAIN[min(part, 5u)];
        return officeLight(p, n, V, c.rgb, vec3(0.04), c.a, 1.0);
    }
    int m = OFFICE_PBR[what];
    if (what <= 1u) m += int(min(part, 2u));   // a chair's or a desk's look
    if (!pbrLoaded(m)) return officeLight(p, n, V, vec3(0.12), vec3(0.04), 0.6, 1.0);
    vec2 st = what == OM_PRINT ? officeCell(uv, part, uvec2(4u, 5u)) : what == OM_SCREEN ? officeCell(uv, part, uvec2(2u, 2u)) : uv;
    int i = m * PBR_MAPS_PER_MATERIAL;
    if (what == OM_TROFFER) {   // the fitting's front on its lit face, its body elsewhere
        if (n.y > -0.5) return officeLight(p, n, V, vec3(0.55), vec3(0.04), 0.5, 1.0);
        if (lit) return kelvin(4000.0) * 4.0 * max(texture(pbrMaps[nonuniformEXT(i + PBR_EMISSIVE)], st).rgb, vec3(0.02));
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
    vec3 col = officeLight(p, nn, V, base * (1.0 - metal), mix(vec3(0.04), base, metal), rough, orm.r);
    if (what == OM_SCREEN && lit) col += texture(pbrMaps[nonuniformEXT(i + PBR_EMISSIVE)], st).rgb * vec3(1.5);
    return col;
}
