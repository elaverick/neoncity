#include "city_internal.h"

/* ===========================================================================
 * Light tiles
 *
 * Street lamps and lit shopfronts near the chunk are packed into a small
 * table the fragment shader walks instead of evaluating every light: the
 * chunk's mesh bounds are cut into 4x4 tiles, each listing the lights that
 * can reach it. Record layout (4 x uint32 each):
 *   0      bounds x0, z0 (chunk-local) and 4/width, 4/depth (floats)
 *   1..4   16 tile words: first record << 16 | count
 *   5      x: the highest a light here reaches, world Y (float): a flare's fire,
 *          over its mast and its gout; else -1e30. Street lamps and shopfronts
 *          reach no higher than CITY_LIGHTS_TOP over the ground anyway
 *          (shaders/common.glsl: lightsReach); yzw unused
 *   6..    lights: x, y, z (floats), w = type | data
 *          type 0/1: sodium/LED street lamp, w >> 2 its fault (lamp_fault, 24
 *          bits), w >> 26 its emitter (LE_*: how large a source it is, for
 *          soft shadows); an arcology's lights (LE_ARC_*) have no fault, and
 *          bits 8..23 hold their height above its base (1/16 m: where their
 *          pool of light lies, emitterPoint); type 2: shop (bits 4..6: the shop hash's colour);
 *          type 3: office or estate lobby (white). A flare's fire (LE_FLAME) is lamp
 *          class too: bits 2..7 its timing id, 8..23 its gout's reach (1/16 m), its
 *          colour and brightness from flameGout in shaders/common.glsl. Shops and lobbies stand 1 m
 *          out from their glass: bits 16..23 are the way it faces (256ths of a
 *          turn from +x towards +z) and bits 24..29 the bay's width (quarter
 *          metres), so shadows can be cast from the whole pane.
 *          Type 3 with bit 31 set (VENDOR_LIGHT): a street vendor's light (NB6:
 *          src/gen/noodle_bar.h nb_lights): bits 2..3 its kind (VL_*: a tube, a
 *          lamp, a burner's flame, a neon icon), 4..7 its colour (NB_WHITE_*,
 *          NB_FLAME_BLUE, NB_NEON + neonColor), 8..15 a seed (a flame's flicker,
 *          a neon's: its icon's), 16..23 its way (256ths of a turn from +x
 *          towards +z: a tube's axis, a neon's facing), 24..28 its length (a
 *          tube's, a neon's square: eighths of a metre), 29..30 a neon's
 *          flicker (neonFlicker); a tube's 1: a food hall's batten, its reach
 *          5 m, not 9 (SF5b). shaders/common.glsl: isVendorLight and after.
 *          SF4: its vendor's hours code (src/gen/noodle_bar.h nb_hours) in
 *          the low 7 bits of its height's float (vendorLightOff: a shut
 *          vendor's lights are skipped); its mist record's kind's low byte.
 * ========================================================================= */

enum { LE_LAMP = 0, LE_ARC_SODIUM = 1, LE_ARC_CROWN = 2, LE_FLAME = 3 };   /* must match emitterPoint in shaders/common.glsl */


#define VENDOR_LIGHT (1u << 31)
/* how far each kind of vendor light reaches (shaders/common.glsl vendorReach) */
static const float VL_REACH[4] = { 9.0f, 5.0f, 1.6f, 6.0f };
/* SF5b: a tube with its flicker 1: a food hall's batten (shaders/common.glsl vendorReach) */
#define VL_HALL_REACH 5.0f
/* the rain's mist: each kind's power (sky_light_range's units: emitted radiance x area) */
static const float VL_AIR[4] = { 6.0f, 1.5f, 0.15f, 2.5f };

void vendor_lights(ChunkGen *g, const Mesh *m, const VendorSpot *s, const Vendor *v) {
    NbLight L[NB_LIGHTS_MAX];
    const int n = nb_lights(&v->nb, L, NB_LIGHTS_MAX);
    vendor_light_list(g, m, s, L, n, vendor_hours(v));
}

/* SF2: lights in a site's frame (a vendor's, a lane vault's lamps) into the chunk's vendor lights. */
void vendor_light_list(ChunkGen *g, const Mesh *m, const VendorSpot *s, const NbLight *L, int n, uint8_t hours) {
    const float bx = (float)(s->x - m->ox), bz = (float)(s->z - m->oz);
    for (int i = 0; i < n; ++i) {
        const NbLight *l = &L[i];
        float a[3], dir[2] = { 0.0f, 0.0f }, len = l->size;
        memcpy(a, l->a, sizeof(a));
        if (l->kind == NB_LIGHT_TUBE) {
            /* a tube: its middle, its axis and length */
            float dx = l->b[0] - l->a[0], dz = l->b[2] - l->a[2];
            len = sqrtf(dx * dx + dz * dz);
            for (int k = 0; k < 3; ++k) a[k] = 0.5f * (l->a[k] + l->b[k]);
            if (len > 1e-3f) { dir[0] = dx / len; dir[1] = dz / len; }
        } else if (l->kind == NB_LIGHT_NEON) {
            dir[0] = l->b[0]; dir[1] = l->b[1];
        }
        /* the site's frame to chunk-local (as vendor_emit_body) */
        float x = bx + a[0] * s->fz + a[2] * s->fx, z = bz - a[0] * s->fx + a[2] * s->fz;
        float ux = dir[0] * s->fz + dir[1] * s->fx, uz = -dir[0] * s->fx + dir[1] * s->fz;
        uint32_t way = (uint32_t)(int)floorf(atan2f(uz, ux) / 6.2831853f * 256.0f + 256.5f) & 255u;
        uint32_t ln = (uint32_t)clampf(len * 8.0f + 0.5f, 0.0f, 31.0f);
        uint32_t w = 3u | (uint32_t)(l->kind & 3u) << 2 | (uint32_t)(l->colour & 15u) << 4 | (uint32_t)l->seed << 8
                   | way << 16 | ln << 24 | (uint32_t)(l->flicker & 3u) << 29 | VENDOR_LIGHT;
        if (g->nvl == g->capvl) {
            g->capvl = g->capvl ? g->capvl * 2 : 32;
            g->vl = (VendorLight *)realloc(g->vl, sizeof(VendorLight) * g->capvl);
            if (!g->vl) fatal("out of memory gathering the vendors' lights");
        }
        VendorLight *o = &g->vl[g->nvl++];
        o->x = x; o->y = s->y + a[1]; o->z = z;
        o->range = l->kind == NB_LIGHT_TUBE && (l->flicker & 3u) == 1u ? VL_HALL_REACH : VL_REACH[l->kind & 3u];
        o->w = w;
        o->power = VL_AIR[l->kind & 3u] * (l->kind == NB_LIGHT_TUBE ? maxf(len, 0.3f) : 1.0f);
        /* the mist lit in front of a neon; under the hood, out of the bar's front */
        o->nx = l->kind == NB_LIGHT_NEON ? ux : s->fx;
        o->nz = l->kind == NB_LIGHT_NEON ? uz : s->fz;
        o->hours = hours;
    }
}

/* A lamp or shopfront lighting the rain mist, facing (nx, nz) if it has a
 * front. Several chunks see the same light; only the chunk it stands in
 * records it. */
static void air_light(Mesh *m, float x, float y, float z, float power, float nx, float nz, uint32_t seed, uint32_t kind) {
    if (x < 0.0f || x >= CHUNK_SIZE || z < 0.0f || z >= CHUNK_SIZE) return;
    SkyLight L = { { x, y, z }, power, nx, nz, seed, kind };
    push_light(&m->air, &m->nair, &m->capair, &L);
}

void build_lights(Mesh *m, ChunkGen *g) {
    if (!m->count) return;
    int nstalls;
    const VendorSpot *stalls = chunk_gen_stalls(g, &nstalls);   /* SF3: the shop bays they take over */
    float bx0 = m->mn[0], bz0 = m->mn[2], bx1 = m->mx[0], bz1 = m->mx[2];
    int cap = 1024, ns = 0;
    float top = -1e30f;   /* record 5: how high the fire's light reaches */
    CityLight *src = (CityLight *)malloc(sizeof(CityLight) * cap);
    if (!src) fatal("out of memory building chunk lights");
#define ADD_LIGHT(X, Y, Z, R, W) do { if (ns == cap) { cap *= 2; src = (CityLight *)realloc(src, sizeof(CityLight) * cap); \
        if (!src) fatal("out of memory building chunk lights"); } \
        src[ns].x = (X); src[ns].y = (Y); src[ns].z = (Z); src[ns].range = (R); src[ns].w = (W); ns++; } while (0)

    for (int i = 0; i < g->nl; ++i) {
        const Lamp *L = &g->lamp[i];
        float x = (float)(L->x - g->ox) + L->dx * 1.7f, z = (float)(L->z - g->oz) + L->dz * 1.7f;
        if (x < bx0 - 34.0f || x > bx1 + 34.0f || z < bz0 - 34.0f || z > bz1 + 34.0f) continue;
        uint32_t fault = lamp_fault(L);
        if ((fault & 3u) == 1u) continue;   /* dead: lights nothing */
        float y = city_ground_y(L->x, L->z) + (LAMP_HEIGHT - 0.4f);
        ADD_LIGHT(x, y, z, 34.0f, (uint32_t)L->type | fault << 2);
        air_light(m, x, y, z, 70.0f, 0.0f, 0.0f, fault, (L->type ? AIR_LAMP_LED : AIR_LAMP_SODIUM) << 8);
    }
    for (int i = 0; i < g->nb; ++i) {
        const Building *b = &g->bld[i];
        /* plots wholly out of reach can be skipped without generating them */
        double rr = 0.5 * sqrt((double)(b->foot.x1 - b->foot.x0) * (b->foot.x1 - b->foot.x0) + (double)(b->foot.z1 - b->foot.z0) * (b->foot.z1 - b->foot.z0)) + 14.0;
        float lx = (float)(b->ox - g->ox), lz = (float)(b->oz - g->oz);
        if (lx < bx0 - rr || lx > bx1 + rr || lz < bz0 - rr || lz > bz1 + rr) continue;
        const BGraph *bg = chunk_gen_graph(g, i);
        float base = building_base(b);   /* the sections' heights count from here */
        if (bg->archetype == ARCH_ARCOLOGY) {
            /* the arcology's real lights: cold light from the crown, sodium in the portals */
            Interiors in;
            interiors_plan(b, bg, &in);
            for (int k = 0; in.arc && k < in.arc->nlight; ++k) {
                const ALight *al = &in.arc->light[k];
                float ax, az;
                arcology_to_local(in.arc, al->x, al->z, &ax, &az);
                DVec2 w = to_world(b, ax, az);
                float x = (float)(w.x - g->ox), z = (float)(w.z - g->oz);
                if (x < bx0 - 34.0f || x > bx1 + 34.0f || z < bz0 - 34.0f || z > bz1 + 34.0f) continue;
                uint32_t up = (uint32_t)clampf(al->y * 16.0f + 0.5f, 0.0f, 65535.0f);
                ADD_LIGHT(x, base + al->y, z, 34.0f, (uint32_t)al->type | up << 8 | (uint32_t)(al->type == AL_COLD ? LE_ARC_CROWN : LE_ARC_SODIUM) << 26);
            }
            interiors_free(&in);
        }
        if (bgen_industrial(bg)) {
            /* a plant's lamps and flares (mesh_industry.c), the arcology's encoding: no fault, their height */
            ILamp il[INDUSTRY_MAX_LAMPS];
            int nl = industry_lamps(bg, il, INDUSTRY_MAX_LAMPS);
            for (int k = 0; k < nl; ++k) {
                DVec2 w = to_world(b, il[k].x, il[k].z);
                float x = (float)(w.x - g->ox), z = (float)(w.z - g->oz);
                if (il[k].kind == ILAMP_FLARE) {   /* its mist and cloud light are the mesh's (push_flame) */
                    const float range = 80.0f;     /* FLAME_REACH in shaders/common.glsl */
                    if (x < bx0 - range || x > bx1 + range || z < bz0 - range || z > bz1 + range) continue;
                    uint32_t reach = (uint32_t)clampf(il[k].reach * 16.0f + 0.5f, 0.0f, 65535.0f);
                    ADD_LIGHT(x, base + il[k].y, z, range, (il[k].id & 63u) << 2 | reach << 8 | (uint32_t)LE_FLAME << 26);
                    /* its light climbs with the gout (flameLightPos: up to 1.16 of the reach) and falls off over FLAME_REACH */
                    top = maxf(top, base + il[k].y + 1.2f * il[k].reach + range);
                    continue;
                }
                const float range = 24.0f;
                if (x < bx0 - range || x > bx1 + range || z < bz0 - range || z > bz1 + range) continue;
                uint32_t up = (uint32_t)clampf(il[k].y * 16.0f + 0.5f, 0.0f, 65535.0f), type = il[k].kind == ILAMP_FLOOD || il[k].kind == ILAMP_MAST;
                ADD_LIGHT(x, base + il[k].y, z, range, type | up << 8 | (uint32_t)LE_ARC_SODIUM << 26);
                air_light(m, x, base + il[k].y, z, 40.0f, 0.0f, 0.0f, 0u, (type ? AIR_LAMP_LED : AIR_LAMP_SODIUM) << 8);
            }
            continue;
        }
        int retail = bg->groundMode == GF_RETAIL;
        if (retail && !b->shop) continue;
        for (int si = 0; si < bg->nsec; ++si) {
            const BSection *s = &bg->sec[si];
            if (!bsec_grounded(s)) continue;
            const BLoop *l = &s->foot.outer;
            for (int k = 0; k < l->n; ++k) {
                FaceKey fk = face_key(l, k, 0);
                EdgeInfo e = edge_of(l, k);
                float step = retail ? 6.0f : 8.0f;
                for (int seg = 0; seg * step < e.len; ++seg) {
                    float u0 = seg * step, u1 = minf(u0 + step, e.len);
                    if (u1 - u0 < 2.0f) continue;
                    uint32_t h = 3u;                               /* lobby: warm white */
                    if (retail) {
                        h = city_shop_hash(b->seed, si, fk.face, seg, e.len, fk.next, fk.endConvex);
                        if (!city_shop_lit(h, b->shop)) continue;
                        if (vendor_stall_at(stalls, nstalls, b->seed, si, k, seg)) continue;   /* SF3: a stall's (its own lights) */
                        h = (h & ~3u) | 2u;
                    }
                    float u = (u0 + u1) * 0.5f;
                    DVec2 w = to_world(b, e.ax + e.ex * u - e.ez * 1.0f, e.az + e.ez * u + e.ex * 1.0f);
                    float x = (float)(w.x - g->ox), z = (float)(w.z - g->oz);
                    if (x < bx0 - 12.0f || x > bx1 + 12.0f || z < bz0 - 12.0f || z > bz1 + 12.0f) continue;
                    int party = 0;   /* a face against a neighbour is not a shopfront */
                    for (int j = 0; j < g->nb && !party; ++j)
                        if (j != i && g->bblk[j] == g->bblk[i] && inside_building(&g->bld[j], w.x, w.z, 0.0)) party = 1;
                    if (party) continue;
                    float nx = b->c * -e.ez - b->s * e.ex, nz = b->s * -e.ez + b->c * e.ex;   /* out of the shopfront */
                    uint32_t face = (uint32_t)(int)floorf(atan2f(nz, nx) / 6.2831853f * 256.0f + 256.5f) & 255u;
                    uint32_t bay = (uint32_t)minf((u1 - u0) * 4.0f + 0.5f, 63.0f);
                    ADD_LIGHT(x, base + (SIDEWALK_HEIGHT + 1.4f), z, 12.0f, (h & 0xFFFFu) | face << 16 | bay << 24);
                    air_light(m, x, base + (SIDEWALK_HEIGHT + 2.0f), z, 5.0f, nx, nz, h, ((h & 3u) == 2u ? AIR_SHOP : AIR_LOBBY) << 8);
                }
            }
        }
    }
    for (int i = 0; i < g->nvl; ++i) {   /* the vendors' (build_vendors gathered them: vendor_lights) */
        const VendorLight *L = &g->vl[i];
        if (L->x < bx0 - L->range || L->x > bx1 + L->range || L->z < bz0 - L->range || L->z > bz1 + L->range) continue;
        /* SF4: its vendor's hours in the low 7 bits of its height (under 4 mm at 300 m: vendorLightOff) */
        uint32_t yb;
        memcpy(&yb, &L->y, 4);
        yb = (yb & ~127u) | L->hours;
        float y;
        memcpy(&y, &yb, 4);
        ADD_LIGHT(L->x, y, L->z, L->range, L->w);
        air_light(m, L->x, L->y, L->z, L->power, L->nx, L->nz, L->w, AIR_VENDOR << 8 | L->hours);
    }
#undef ADD_LIGHT

    m->lights = city_table_lights(src, ns, NULL, 0, m->mn, m->mx, top, &m->nlights);
    /* kept for the streamer, which tables them again with the houses' near lamps (HM6a) */
    free(m->lsrc);
    m->lsrc = src;
    m->nlsrc = m->caplsrc = (uint32_t)ns;
    m->ltop = top;
}

uint32_t *city_table_lights(const CityLight *src, int n, const CityLight *more, int nmore, const float mn[3], const float mx[3],
                            float top, uint32_t *nrec) {
    const float bx0 = mn[0], bz0 = mn[2], bx1 = mx[0], bz1 = mx[2];
    uint32_t *rec = (uint32_t *)calloc(LIGHT_PAGE_RECS * 4, sizeof(uint32_t));
    if (!rec) fatal("out of memory building chunk lights");
    float sx = maxf((bx1 - bx0) * 0.25f, 0.25f), sz = maxf((bz1 - bz0) * 0.25f, 0.25f);
    float hdr[4] = { bx0, bz0, 1.0f / sx, 1.0f / sz };
    memcpy(rec, hdr, sizeof(hdr));
    memcpy(&rec[5 * 4], &top, 4);
    uint32_t next = 6;
    for (int t = 0; t < 16; ++t) {
        float tx0 = bx0 + (t & 3) * sx, tz0 = bz0 + (t >> 2) * sz, tx1 = tx0 + sx, tz1 = tz0 + sz;
        uint32_t start = next, count = 0;
        for (int i = 0; i < n + nmore && next < LIGHT_PAGE_RECS; ++i) {
            const CityLight *L = i < n ? &src[i] : &more[i - n];
            float dx = maxf(maxf(tx0 - L->x, L->x - tx1), 0.0f);
            float dz = maxf(maxf(tz0 - L->z, L->z - tz1), 0.0f);
            if (dx * dx + dz * dz > L->range * L->range) continue;
            uint32_t *o = &rec[next * 4];
            memcpy(&o[0], &L->x, 4); memcpy(&o[1], &L->y, 4); memcpy(&o[2], &L->z, 4);
            o[3] = L->w;
            next++; count++;
        }
        rec[4 + t] = (start << 16) | count;
    }
    *nrec = next;
    return rec;
}

/* HM6a: a house's light into its near layer's list (m->lsrc, chunk-local): a vendor's record in a house's colour
 * (HOME_WARM, HOME_RED: shaders/common.glsl isHomeLight), its unit's lamp byte in the seed's place (houseLampOn), always
 * open by the vendors' hours (code 0 in its height's low bits). kind NB_LIGHT_LAMP or NB_LIGHT_TUBE (a strip along
 * (ux, uz), len long; reaching VL_HALL_REACH as a food hall's batten does). */
static void house_light(Mesh *m, int kind, float x, float y, float z, float ux, float uz, float len, int colour, uint8_t seedByte,
                        uint32_t flicker, uint8_t hours, float range) {
    uint32_t way = (uint32_t)(int)floorf(atan2f(uz, ux) / 6.2831853f * 256.0f + 256.5f) & 255u;
    uint32_t ln = (uint32_t)clampf(len * 8.0f + 0.5f, 0.0f, 31.0f);
    uint32_t w = 3u | (uint32_t)(kind & 3) << 2 | (uint32_t)(colour & 15) << 4 | (uint32_t)seedByte << 8 | way << 16 | ln << 24
               | (flicker & 3u) << 29 | VENDOR_LIGHT;
    uint32_t yb;
    memcpy(&yb, &y, 4);
    yb = (yb & ~127u) | (hours & 127u);
    memcpy(&y, &yb, 4);
    if (m->nlsrc == m->caplsrc) {
        m->caplsrc = m->caplsrc ? m->caplsrc * 2 : 64;
        m->lsrc = (CityLight *)realloc(m->lsrc, sizeof(CityLight) * m->caplsrc);
        if (!m->lsrc) fatal("out of memory gathering the houses' lights");
    }
    CityLight *o = &m->lsrc[m->nlsrc++];
    o->x = x; o->y = y; o->z = z;
    o->range = range;
    o->w = w;
}
void city_home_light(Mesh *m, int kind, float x, float y, float z, float ux, float uz, float len, int colour, uint8_t lampByte) {
    const int tube = kind == NB_LIGHT_TUBE;
    house_light(m, kind, x, y, z, ux, uz, len, colour, lampByte, tube ? 1u : 0u, NB_HOURS_ALWAYS,
                tube ? VL_HALL_REACH + 0.5f * len : VL_REACH[NB_LIGHT_LAMP]);
}

/* HM6b: a shop front's light under its head (src/city/homes.c): a vendor's tube (white NB_WHITE_*) with the shop's hours code
 * (house_surf.h HOUSE_AUX_HOURS: on while its shutter is up, common.glsl vendorOpen), reaching as a food hall's batten does. */
void city_shop_light(Mesh *m, float x, float y, float z, float ux, float uz, float len, int white, uint8_t hours, uint8_t seedByte) {
    house_light(m, NB_LIGHT_TUBE, x, y, z, ux, uz, len, white, seedByte, 1u, hours, VL_HALL_REACH + 0.5f * len);
}
