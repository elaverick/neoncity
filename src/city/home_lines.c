#include "city_internal.h"
#include "home_shell.h"
#include "pmodel_retrofit.h"
#include "noodle_bar.h"
#include "home.h"

/* ===========================================================================
 * The suburbs' overhead lines (residential roadmap HM6c2, ~/.claude/plans/residential-buildings.md "HM6c2: the street's";
 * docs/residential-target.md "The street's")
 *
 * Where the regions run their power and telephone overhead along their streets (North America on creosoted timber,
 * Latin America on tapered square concrete, East, South-East and South Asia on spun concrete), each suburban street
 * carries a line of poles down one side at the kerb: an arm of three primaries at the top, a secondary on a rack over
 * the lamps, telephone and data cables under them, a transformer on about one pole in four, and from each pole a drop
 * to every house it serves, to a hook on its front wall under the eaves. Britain has no poles: its telephone lines run
 * eaves to eaves along a terrace, and now and then across the street.
 *
 * Stations are spaced along each road by a stream that depends on the road alone; each slides along the kerb to keep
 * clear of the gates and drives of the rows it fronts, drop kerbs, side streets and the lamps, so a pole comes out the
 * same from whichever chunk it is worked out. A pole belongs to the chunk where it stands, with its spans on to the
 * next pole and its drops; a terrace's lines to the chunk holding the row's middle.
 *
 * The poles and their fittings are the kit's (src/gen/pmodel_retrofit.c), in the houses' near layer; the lines are city
 * cables (emit_cable: they sway). Far off, a pole's stand-in is in the base layer, with the houses' far shells, and gives
 * way with them while the near layer is drawn.
 * ========================================================================= */

#define LINE_ROWS    100.0   /* m: the rows gathered round the chunk (the stations' reach, their slide, their houses) */
#define LINE_EVAL    62.0    /* m: stations worked out this far round the chunk (an owned pole's neighbours) */
#define POLE_KERB    0.35    /* m: a pole's axis in from the kerb's edge */
#define POLE_SLIDE   6.0     /* m: how far a station may slide along the kerb to find a clear spot */
#define POLE_LAMP    2.0     /* m: kept off a lamp's column */
#define POLE_HOUSES  30.0    /* m: a station stands only where houses front its road this near */
#define SPAN_MAX     60.0    /* m: the longest span (two stations' spacing with one dropped between) */
#define SERVE_SHARE  0.6     /* of the spacing: the farthest along the road a pole serves a house */
#define LAMP_ARM     2.2     /* m: a lamp's arm's reach from its column, over the road */
#define ROAD_CLEAR   5.0f    /* m: the lowest a line hangs over a carriageway */
#define MAX_STATIONS 64

enum { POLE_TIMBER = 0, POLE_ROUND, POLE_SQUARE };

typedef struct Pole {
    double  x, z;        /* its axis at its foot, world */
    double  s;           /* along its road */
    float   ax, az;      /* across, towards the carriageway (unit) */
    float   y;           /* its foot (the pavement's top), world */
    float   h;           /* its height */
    float   telY[6];     /* its telecom cables' heights over its foot */
    uint8_t kind, region, japan, xfmr, ntel, live, side, cross;
    uint32_t seed;
} Pole;

typedef struct Lines {
    ChunkGen g;
    Mesh    *m;
    int      near;
    int      owned;       /* poles set down */
} Lines;

static int pole_region(int r) {
    return r == PLAN_REGION_NA || r == PLAN_REGION_EAS || r == PLAN_REGION_SEA || r == PLAN_REGION_SAS || r == PLAN_REGION_LAT;
}
static double region_spacing(int r) {
    switch (r) {
    case PLAN_REGION_NA:  return 40.0;
    case PLAN_REGION_EAS: return 30.0;
    default:              return 34.0;
    }
}

/* a row's frame from the world: x along its street from its first plot, z in from the street */
static void to_row(const HGraph *G, double wx, double wz, float *x, float *z) {
    const double dx = wx - G->ox, dz = wz - G->oz;
    *x = (float)(dx * G->tx + dz * G->tz - G->u0);
    *z = (float)(dx * G->nx + dz * G->nz);
}

/* the plot's frontage, world: its ends on the street's edge */
static void plot_front(const HomePlot *p, DVec2 *a, DVec2 *b) {
    *a = dv(p->ox + p->u0 * p->tx, p->oz + p->u0 * p->tz);
    *b = dv(p->ox + p->u1 * p->tx, p->oz + p->u1 * p->tz);
}

/* The plot fronting road id nearest q within reach (on side `side` of the road, 0 either), or NULL. */
static const HomePlot *nearest_plot(const ChunkGen *g, uint32_t id, DVec2 q, DVec2 nrm, int side, double reach, int *row) {
    const HomePlot *best = NULL;
    double bd = reach;
    for (int ri = 0; ri < g->nhrow; ++ri) {
        const HomeRow *r = &g->hrow[ri];
        if (q.x < r->x0 - reach || q.x > r->x1 + reach || q.z < r->z0 - reach || q.z > r->z1 + reach) continue;
        for (int i = 0; i < r->n; ++i) {
            const HomePlot *p = &g->hplot[r->first + i];
            if (p->road != id) continue;
            if (side && (p->nx * nrm.x + p->nz * nrm.z > 0.0 ? 1 : -1) != side) continue;
            DVec2 a, b;
            plot_front(p, &a, &b);
            const double d = seg_dist(q, a, b);
            if (d < bd) { bd = d; best = p; if (row) *row = ri; }
        }
    }
    return best;
}

/* Whether q (on the kerb, row frame of each row fronting road id on side `side`) keeps clear of the rows' gates, paths,
 * drives and parking. */
static int clear_of_rows(ChunkGen *g, uint32_t id, DVec2 q, DVec2 nrm, int side) {
    for (int ri = 0; ri < g->nhrow; ++ri) {
        const HomeRow *r = &g->hrow[ri];
        if (q.x < r->x0 - 12.0 || q.x > r->x1 + 12.0 || q.z < r->z0 - 12.0 || q.z > r->z1 + 12.0) continue;
        const HomePlot *p = &g->hplot[r->first];
        if (p->road != id || (p->nx * nrm.x + p->nz * nrm.z > 0.0 ? 1 : -1) != side) continue;
        const HGraph *G = chunk_gen_home(g, ri);
        if (G->empty) continue;
        float x, z;
        to_row(G, q.x, q.z, &x, &z);
        if (z < -12.0f || z > 0.5f) continue;
        for (int i = 0; i < G->ngate; ++i)
            if (fabsf(x - G->gate[i].x) < 0.5f * G->gate[i].w + 0.7f) return 0;
        for (int i = 0; i < G->nsite; ++i) {
            const HSite *s = &G->site[i];
            if ((s->kind == HE_DRIVE || s->kind == HE_CAR || s->kind == HE_PATH) && s->z0 < 0.6f && x > s->x0 - 0.7f && x < s->x1 + 0.7f) return 0;
        }
    }
    return 1;
}

/* The pole's radius (its half depth for a square one, along `alongZ` its flanges' way, else its taper's) at height y. */
static float pole_r(const Pole *P, float y, int alongZ) {
    const float t = clampf(y / P->h, 0.0f, 1.0f);
    switch (P->kind) {
    case POLE_TIMBER: return HR_TPOLE_R0 + (HR_TPOLE_R1 - HR_TPOLE_R0) * t;
    case POLE_SQUARE: return alongZ ? HR_SPOLE_Z : HR_SPOLE_X0 + (HR_SPOLE_X1 - HR_SPOLE_X0) * t;
    default:          return HR_POLE_R0 + (HR_POLE_R1 - HR_POLE_R0) * t;
    }
}
static float arm_y(const Pole *P) { return P->h - 0.35f; }
static float rack_y(const Pole *P) { (void)P; return 7.9f; }

/* The stations of road ri, in order along it: each worked out (live, and where) if it lies within LINE_EVAL of the
 * chunk, else left dead. Returns how many. */
static int road_poles(Lines *L, int ri, Pole *out, int max) {
    ChunkGen *g = &L->g;
    const Road *rd = &g->pa->roads[ri];
    if (!rd->at.id || rd->at.bank) return 0;
    DVec2 d = dsub(rd->b, rd->a);
    const double len = dlen(d);
    if (len < 20.0) return 0;
    const DVec2 dir = dscale(d, 1.0 / len), nrm = dv(-dir.z, dir.x);
    /* the road's region: any plot fronting it (one city's) */
    int region = -1;
    for (int i = 0; i < g->nhplot && region < 0; ++i)
        if (g->hplot[i].road == rd->at.id) region = g->hplot[i].region;
    if (region < 0 || !pole_region(region)) return 0;
    const uint32_t seedR = hash3i(0x9013E5u ^ rd->at.id, (int32_t)floor(rd->a.x), (int32_t)floor(rd->a.z), (int32_t)floor(rd->b.x));
    const int sideR = (seedR >> 7) & 1 ? 1 : -1;
    const double D = region_spacing(region);
    Rng step = rng_make(seedR);
    const double s0 = rd->trimA + 4.0, s1 = len - rd->trimB - 4.0;
    int n = 0;
    for (double s = s0 + rng_range(&step, 0.0f, (float)(0.5 * D)); s < s1 && n < max; s += D + rng_range(&step, -3.0f, 3.0f)) {
        Pole *P = &out[n++];
        memset(P, 0, sizeof(*P));
        P->s = s;
        P->seed = hash_combine(seedR, (uint32_t)n);
        const DVec2 c = dadd(rd->a, dscale(dir, s));
        if (c.x < g->ox - LINE_EVAL || c.x > g->ox + CHUNK_SIZE + LINE_EVAL || c.z < g->oz - LINE_EVAL || c.z > g->oz + CHUNK_SIZE + LINE_EVAL) continue;
        /* the side: the road's, else the one with houses */
        int side = sideR;
        if (!nearest_plot(g, rd->at.id, c, nrm, side, POLE_HOUSES, NULL)) {
            side = -side;
            if (!nearest_plot(g, rd->at.id, c, nrm, side, POLE_HOUSES, NULL)) continue;
        }
        const double off = rd->at.half + POLE_KERB;
        for (int k = 0; k <= 16 && !P->live; ++k) {
            const double ds = (k & 1 ? 1.0 : -1.0) * 0.75 * ((k + 1) / 2);
            if (fabs(ds) > POLE_SLIDE || s + ds < s0 || s + ds > s1) continue;
            const DVec2 q = dadd(dadd(rd->a, dscale(dir, s + ds)), dscale(nrm, off * side));
            if (!city_lamp_site_ok(g->pa, ri, q)) continue;
            int lampNear = 0;
            for (int i = 0; i < g->nl && !lampNear; ++i) lampNear = hypot(g->lamp[i].x - q.x, g->lamp[i].z - q.z) < POLE_LAMP;
            if (lampNear || !clear_of_rows(g, rd->at.id, q, nrm, side)) continue;
            P->live = 1;
            P->s = s + ds;
            P->x = q.x; P->z = q.z;
        }
        if (!P->live) continue;
        P->side = (uint8_t)(side > 0);
        P->ax = (float)(-nrm.x * side); P->az = (float)(-nrm.z * side);
        P->y = city_ground_y(P->x, P->z) + SIDEWALK_HEIGHT;
        P->region = (uint8_t)region;
        int row = -1;
        const HomePlot *hp = nearest_plot(g, rd->at.id, dv(P->x, P->z), nrm, 0, POLE_HOUSES + 10.0, &row);
        P->japan = hp && hp->style == HS_JAPAN;
        P->kind = region == PLAN_REGION_NA ? POLE_TIMBER : region == PLAN_REGION_LAT ? POLE_SQUARE : POLE_ROUND;
        Rng r = rng_make(P->seed);
        P->h = region == PLAN_REGION_NA ? rng_range(&r, 10.6f, 11.6f) : rng_range(&r, 10.0f, 11.0f);
        P->xfmr = rng_float(&r) < (region == PLAN_REGION_NA || P->japan || region == PLAN_REGION_LAT ? 0.27f : 0.2f);
        /* the telecom cables: one or two in North America and Japan, three to six where they tangle */
        const int tangle = region == PLAN_REGION_SAS || region == PLAN_REGION_SEA || region == PLAN_REGION_LAT ||
                           (region == PLAN_REGION_EAS && !P->japan);
        const Rng rr = rng_make(seedR ^ 0x7E1Eu);   /* the road's, so every pole carries the same */
        Rng rt = rr;
        P->ntel = (uint8_t)(tangle ? 3 + (int)(rng_float(&rt) * 3.99f) : 1 + (rng_float(&rt) < 0.5f));
        for (int k = 0; k < P->ntel; ++k) P->telY[k] = 6.0f + 0.13f * (float)k + rng_range(&rt, -0.03f, 0.03f);
    }
    return n;
}

/* ---------------------------------------------------------------------------
 * Setting things down
 * ------------------------------------------------------------------------- */

static vec3 local_pt(const Lines *L, double x, double z, float y) { return v3((float)(x - L->g.ox), y, (float)(z - L->g.oz)); }

/* A kit instance: its frame's axes (X, Y, Z: each scaled) and its origin, chunk-local. */
static void put_kit(Lines *L, int module, vec3 X, vec3 Y, vec3 Z, vec3 o, uint8_t part, uint32_t seed, float base, float reach) {
    Mesh *m = L->m;
    if (m->nkit == m->capkit) {
        m->capkit = m->capkit ? m->capkit * 2 : 256;
        m->kit = (KitInst *)realloc(m->kit, sizeof(KitInst) * m->capkit);
        if (!m->kit) fatal("out of memory setting down the street's lines");
    }
    KitInst *k = &m->kit[m->nkit++];
    memset(k, 0, sizeof(*k));
    const float ax[3][3] = { { X.x, X.y, X.z }, { Y.x, Y.y, Y.z }, { Z.x, Z.y, Z.z } }, t[3] = { o.x, o.y, o.z };
    for (int a = 0; a < 3; ++a) {
        for (int c = 0; c < 3; ++c) k->xf[a * 4 + c] = ax[c][a];
        k->xf[a * 4 + 3] = t[a];
    }
    k->module = (uint16_t)module;
    k->part = part;
    k->seed = seed;
    k->base = base;
    k->hours = NB_HOURS_ALWAYS;
    k->show = NB_SHOW_ALWAYS;
    for (int a = 0; a < 3; ++a) {
        m->mn[a] = minf(m->mn[a], t[a] - KIT_PAD);
        m->mx[a] = maxf(m->mx[a], t[a] + KIT_PAD);
    }
    m->mx[1] = maxf(m->mx[1], o.y + reach);
}

/* The pole's frame: up, across towards the road, along (across x up: right handed with the across as its z) */
static void pole_axes(const Pole *P, vec3 *X, vec3 *Y, vec3 *Z) {
    *Z = v3(P->ax, 0.0f, P->az);
    *Y = v3(0.0f, 1.0f, 0.0f);
    *X = v3(P->az, 0.0f, -P->ax);   /* Y x Z */
}

/* Where a line leaves the pole, world: the arm's pin k (0..2), the rack's spool k (0..2, back: 1 the road's side), a
 * telecom cable k's clamp. */
static void arm_pin(const Pole *P, int k, double *x, double *z, float *y) {
    const float c = HR_ARM_X[k];
    *x = P->x + P->ax * c; *z = P->z + P->az * c;
    *y = P->y + arm_y(P) + HR_ARM_WIRE_Y;
}
static void rack_spool(const Pole *P, int k, int road, double *x, double *z, float *y) {
    const float s = road ? 1.0f : -1.0f, yy = rack_y(P) + HR_RACK_PITCH * (float)k, o = pole_r(P, yy, 1) + HR_RACK_Z;
    *x = P->x + P->ax * s * o; *z = P->z + P->az * s * o;
    *y = P->y + yy;
}
static void tel_clamp(const Pole *P, int k, int road, double *x, double *z, float *y) {
    const float yy = P->telY[k], o = pole_r(P, yy, 1) + 0.05f;
    /* on the road's face (the house side's is a lamp column's line, the lamps standing a little farther in), a little
     * apart along it */
    const float along = 0.06f * (float)(k - 1), s = road ? 1.0f : -1.0f;
    *x = P->x + P->ax * s * o + P->az * along; *z = P->z + P->az * s * o - P->ax * along;
    *y = P->y + yy;
}

static void set_pole(Lines *L, const Pole *P) {
    vec3 X, Y, Z;
    pole_axes(P, &X, &Y, &Z);
    const vec3 o = local_pt(L, P->x, P->z, P->y);
    const int module = P->kind == POLE_TIMBER ? PMK_R_POLE_TIMBER : P->kind == POLE_SQUARE ? PMK_R_POLE_SQUARE : PMK_R_POLE_ROUND;
    const float sy = P->h / HR_POLE_H;
    put_kit(L, module, X, v3_scale(Y, sy), Z, o, 0, P->seed, P->y, P->h);
    if (P->japan) put_kit(L, PMK_R_POLE_SLEEVE, X, Y, Z, o, 0, P->seed ^ 0x51u, P->y, HR_SLEEVE_H);
    /* the arm across the street (its x towards the road, its braces along the line) */
    {
        const vec3 aX = Z, aY = Y, aZ = v3_scale(v3(-X.x, 0.0f, -X.z), P->kind == POLE_SQUARE ? 0.75f : 1.0f);   /* X x Y */
        put_kit(L, P->kind == POLE_TIMBER ? PMK_R_ARM_TIMBER : PMK_R_ARM_STEEL, aX, aY, aZ, v3_add(o, v3(0.0f, arm_y(P), 0.0f)), 0,
                P->seed ^ 0xA2u, P->y, 0.5f);
    }
    /* the racks: the houses' side's for their drops, the road's for the secondary (clear of the lamps' columns, which stand
     * a little farther in) and the drops across the street */
    for (int s = 0; s < 2; ++s) {
        const vec3 rZ = s ? Z : v3_scale(Z, -1.0f), rX = v3(rZ.z, 0.0f, -rZ.x);   /* Y x Z */
        const float yy = rack_y(P);
        put_kit(L, PMK_R_RACK, rX, Y, rZ, v3_add(o, v3(rZ.x * pole_r(P, yy, 1), yy, rZ.z * pole_r(P, yy, 1))), 0, P->seed ^ 0xC3u, P->y, 0.6f);
    }
    /* a transformer hung on the pole's side, under the arm's braces, its leads up to the primaries */
    if (P->xfmr) {
        const vec3 tZ = (P->seed >> 3) & 1 ? X : v3_scale(X, -1.0f), tX = v3(tZ.z, 0.0f, -tZ.x);
        const float ty = arm_y(P) - 1.45f - HR_XF_H, r = pole_r(P, ty + 0.5f * HR_XF_H, 0);
        const vec3 to = v3_add(o, v3(tZ.x * r, ty, tZ.z * r));
        put_kit(L, PMK_R_TRANSFORMER, tX, Y, tZ, to, 0, P->seed ^ 0xD4u, P->y, HR_XF_H);
        Mat mt = mat(MAT_METAL, P->seed, 3, 0, 0);
        for (int k = -1; k <= 1; k += 2) {
            const vec3 b = v3_add(to, v3_add(v3_scale(tX, 0.1f * (float)k), v3_add(v3(0.0f, HR_XF_H + 0.01f, 0.0f), v3_scale(tZ, HR_XF_Z - 0.04f))));
            double px, pz;
            float py;
            arm_pin(P, k < 0 ? 1 : 2, &px, &pz, &py);
            Cable c = { b, local_pt(L, px, pz, py), 0.12f, 0.012f };
            emit_cable(L->m, &c, mt);
        }
    }
    /* the telecom cables' clamps */
    Mat mt = mat(MAT_METAL, P->seed ^ 0x7E1u, 3, 0, 0);
    for (int k = 0; k < P->ntel; ++k) {
        double x, z;
        float y;
        tel_clamp(P, k, 1, &x, &z, &y);
        const vec3 c = local_pt(L, x, z, y);
        emit_box(L->m, v3(c.x - 0.045f, c.y - 0.05f, c.z - 0.045f), v3(c.x + 0.045f, c.y + 0.03f, c.z + 0.045f), F_NOBOT | F_BOT, mt, UV_FACADE);
    }
}

/* a telecom drop's clamp on the pole's back (its own: the spans' are on the road's face) */
static void tel_box(Lines *L, const Pole *P, double x, double z, float y) {
    const vec3 c = local_pt(L, x, z, y);
    emit_box(L->m, v3(c.x - 0.04f, c.y - 0.045f, c.z - 0.04f), v3(c.x + 0.04f, c.y + 0.03f, c.z + 0.04f), F_NOBOT | F_BOT,
             mat(MAT_METAL, P->seed ^ 0x7E2u, 3, 0, 0), UV_FACADE);
}

/* a quad (any winding) facing n, in the mesh's frame */
static void far_quad(Mesh *m, const vec3 p[4], vec3 n, const float uv[4][2], uint32_t seed, const uint8_t prm[4]) {
    const int flip = v3_dot(v3_cross(v3_sub(p[1], p[0]), v3_sub(p[2], p[0])), n) < 0.0f;
    const int T[6] = { 0, flip ? 2 : 1, flip ? 1 : 2, 0, flip ? 3 : 2, flip ? 2 : 3 };
    for (int t = 0; t < 6; ++t) mesh_push(m, p[T[t]], n, uv[T[t]][0], uv[T[t]][1], seed, prm, HOUSE_AUX_FAR);
}

/* A pole's far stand-in, in the base layer: a tapered square shaft and its arm, as a far house wall (concrete, or charred
 * timber for the creosote), giving way with the houses' far shells. */
static void far_pole(Lines *L, const Pole *P) {
    Mesh *m = L->m;
    const uint8_t prm[4] = { MAT_HOUSE, HF_WALL, P->kind == POLE_TIMBER ? HW_TIMBER : HW_CONCRETE, 0 };
    m->xf = 1;
    m->xc = 1.0f; m->xs = 0.0f;
    m->xx = (float)(P->x - L->g.ox); m->xz = (float)(P->z - L->g.oz);
    m->xy = P->y - SIDEWALK_HEIGHT;
    const float r0 = pole_r(P, 0.0f, 0), r1 = pole_r(P, P->h, 0), y0 = SIDEWALK_HEIGHT - 0.05f, y1 = SIDEWALK_HEIGHT + P->h;
    vec3 X, Y, Z;
    pole_axes(P, &X, &Y, &Z);
    for (int f = 0; f < 4; ++f) {
        const float a0 = (float)f * 0.5f * PI_F + 0.25f * PI_F, a1 = a0 + 0.5f * PI_F, k = 1.41421356f;
        const vec3 d0 = v3_add(v3_scale(X, cosf(a0)), v3_scale(Z, sinf(a0))), d1 = v3_add(v3_scale(X, cosf(a1)), v3_scale(Z, sinf(a1)));
        const vec3 p[4] = { v3(d0.x * r0 * k, y0, d0.z * r0 * k), v3(d1.x * r0 * k, y0, d1.z * r0 * k),
                            v3(d1.x * r1 * k, y1, d1.z * r1 * k), v3(d0.x * r1 * k, y1, d0.z * r1 * k) };
        const float uv[4][2] = { { 0.0f, 0.0f }, { 2.0f * r0, 0.0f }, { 2.0f * r0, P->h }, { 0.0f, P->h } };
        far_quad(m, p, v3_norm(v3_add(d0, d1)), uv, P->seed, prm);
    }
    /* the arm: a box across the street, its four long faces */
    const float ay = SIDEWALK_HEIGHT + arm_y(P);
    for (int f = 0; f < 4; ++f) {
        const vec3 n = f == 0 ? v3(0.0f, 1.0f, 0.0f) : f == 1 ? v3(0.0f, -1.0f, 0.0f) : v3_scale(X, f == 2 ? 1.0f : -1.0f);
        const vec3 a = v3_scale(Z, -1.2f), b = v3_scale(Z, 1.2f);
        vec3 o0, o1;   /* the face's two long edges' offsets from the arm's axis */
        if (f < 2) { const float y = f == 0 ? 0.05f : -0.05f; o0 = v3_add(v3_scale(X, 0.05f), v3(0, y, 0)); o1 = v3_add(v3_scale(X, -0.05f), v3(0, y, 0)); }
        else { const vec3 x = v3_scale(X, f == 2 ? 0.05f : -0.05f); o0 = v3_add(x, v3(0, 0.05f, 0)); o1 = v3_add(x, v3(0, -0.05f, 0)); }
        const vec3 c = v3(0.0f, ay, 0.0f);
        const vec3 p[4] = { v3_add(c, v3_add(a, o0)), v3_add(c, v3_add(b, o0)), v3_add(c, v3_add(b, o1)), v3_add(c, v3_add(a, o1)) };
        const float uv[4][2] = { { 0.0f, 0.0f }, { 2.4f, 0.0f }, { 2.4f, 0.1f }, { 0.0f, 0.1f } };
        far_quad(m, p, n, uv, P->seed, prm);
    }
    m->xf = 0;
}

/* ---------------------------------------------------------------------------
 * Whether a line is clear
 * ------------------------------------------------------------------------- */

/* the point t (0..1) along a line from a to b sagging sag at its middle */
static void line_at(double ax, double az, float ay, double bx, double bz, float by, float sag, float t, double *x, double *z, float *y) {
    *x = ax + (bx - ax) * t; *z = az + (bz - az) * t;
    *y = ay + (by - ay) * t - 4.0f * sag * t * (1.0f - t);
}

/* Clear of every lamp: not through a column, nor its arm and head, the arm's reach over the road from its column. */
static int line_clears_lamps(const ChunkGen *g, double ax, double az, float ay, double bx, double bz, float by, float sag) {
    const double x0 = fmin(ax, bx) - 3.0, x1 = fmax(ax, bx) + 3.0, z0 = fmin(az, bz) - 3.0, z1 = fmax(az, bz) + 3.0;
    for (int i = 0; i < g->nl; ++i) {
        const Lamp *l = &g->lamp[i];
        if (l->x < x0 || l->x > x1 || l->z < z0 || l->z > z1) continue;
        const float top = city_ground_y(l->x, l->z) + LAMP_HEIGHT;
        const DVec2 c = dv(l->x, l->z), e = dv(l->x + l->dx * LAMP_ARM, l->z + l->dz * LAMP_ARM);
        for (int k = 0; k <= 24; ++k) {
            double x, z;
            float y;
            line_at(ax, az, ay, bx, bz, by, sag, (float)k / 24.0f, &x, &z, &y);
            const DVec2 p = dv(x, z);
            if (y < top + 0.45f && hypot(x - l->x, z - l->z) < 0.4) return 0;
            if (fabsf(y - top) < 0.55f && seg_dist(p, c, e) < 0.45) return 0;
        }
    }
    return 1;
}

/* Over a carriageway, never below ROAD_CLEAR. */
static int line_clears_roads(const ChunkGen *g, double ax, double az, float ay, double bx, double bz, float by, float sag) {
    for (int k = 1; k < 16; ++k) {
        double x, z;
        float y;
        line_at(ax, az, ay, bx, bz, by, sag, (float)k / 16.0f, &x, &z, &y);
        const DVec2 p = dv(x, z);
        for (int j = 0; j < g->pa->nroads; ++j) {
            const Road *o = &g->pa->roads[j];
            if (!o->at.id || o->at.bank) continue;
            const double pad = o->at.half + 0.3;
            if (x < fmin(o->a.x, o->b.x) - pad || x > fmax(o->a.x, o->b.x) + pad || z < fmin(o->a.z, o->b.z) - pad || z > fmax(o->a.z, o->b.z) + pad) continue;
            if (seg_dist(p, o->a, o->b) < pad && y < city_ground_y(x, z) + ROAD_CLEAR) return 0;
        }
    }
    return 1;
}

/* Clear of the houses of the rows near it (their bodies, bays, porches, wings; their insertions and balconies), but for
 * the last `endKeep` metres to a house's hook. */
static int line_clears_houses(ChunkGen *g, double ax, double az, float ay, double bx, double bz, float by, float sag, double endKeep) {
    const double x0 = fmin(ax, bx), x1 = fmax(ax, bx), z0 = fmin(az, bz), z1 = fmax(az, bz);
    const double len = hypot(bx - ax, bz - az);
    for (int ri = 0; ri < g->nhrow; ++ri) {
        const HomeRow *r = &g->hrow[ri];
        if (x1 < r->x0 - 1.0 || x0 > r->x1 + 1.0 || z1 < r->z0 - 1.0 || z0 > r->z1 + 1.0) continue;
        const HGraph *G = chunk_gen_home(g, ri);
        if (G->empty) continue;
        const int n = (int)fmax(8.0, ceil(len / 0.4));
        for (int k = 0; k <= n; ++k) {
            const float t = (float)k / (float)n;
            if ((1.0 - t) * len < endKeep) break;
            double wx, wz;
            float wy;
            line_at(ax, az, ay, bx, bz, by, sag, t, &wx, &wz, &wy);
            float x, z;
            to_row(G, wx, wz, &x, &z);
            int u = 0;
            while (u + 1 < G->nunit && x > G->unit[u].x1) u++;
            const float y = wy - (r->base + r->dy[u] + SIDEWALK_HEIGHT);
            for (int i = 0; i < G->nvol; ++i) {
                const HVol *v = &G->vol[i];
                /* its walls (a line may run along one, a hook's reach out), and under its roof the eaves' overhang */
                const float m = y > v->eaves - 0.15f ? 0.1f + (v->role <= HV_ROW ? v->overhang : 0.0f) : 0.04f;
                if (x > v->x0 - m && x < v->x1 + m && z > v->z0 - m && z < v->z1 + m && y > v->y0 - 0.1f && y < v->top + 0.2f) return 0;
            }
            for (int i = 0; i < G->nins; ++i) {
                const HInsert *in = &G->ins[i];
                float ix0, ix1, iz0, iz1, iy0, iy1;
                home_ins_rect(in, in->x0, in->x1, 0.0f, in->depth, &ix0, &ix1, &iz0, &iz1);
                home_insert_span(G, in, &iy0, &iy1);
                if (x > fminf(ix0, ix1) - 0.1f && x < fmaxf(ix0, ix1) + 0.1f && z > fminf(iz0, iz1) - 0.1f && z < fmaxf(iz0, iz1) + 0.1f &&
                    y > iy0 - 0.1f && y < iy1 + 0.2f) return 0;
            }
            for (int i = 0; i < G->nbalc; ++i) {
                const HBalcony *b = &G->balc[i];
                const float fy = home_balcony_floor(G, b);
                if (x > b->x0 - 0.1f && x < b->x1 + 0.1f && z > b->z - b->depth - 0.1f && z < b->z + 0.1f && y > fy - 0.4f && y < fy + 1.3f) return 0;
            }
        }
    }
    return 1;
}

static int line_ok(Lines *L, double ax, double az, float ay, double bx, double bz, float by, float sag, double endKeep) {
    return line_clears_lamps(&L->g, ax, az, ay, bx, bz, by, sag) && line_clears_roads(&L->g, ax, az, ay, bx, bz, by, sag) &&
           line_clears_houses(&L->g, ax, az, ay, bx, bz, by, sag, endKeep);
}

static void line(Lines *L, double ax, double az, float ay, double bx, double bz, float by, float sag, float thick, Mat mt) {
    Cable c = { local_pt(L, ax, az, ay), local_pt(L, bx, bz, by), sag, thick };
    emit_cable(L->m, &c, mt);
}

/* A span's sag: its share of the span, eased off where it would come down onto a lamp or into the road's clearance. */
static float span_sag_ok(Lines *L, double ax, double az, float ay, double bx, double bz, float by, float frac) {
    float sag = (float)hypot(bx - ax, bz - az) * frac;
    sag = minf(sag, minf(ay, by) - (city_ground_y(0.5 * (ax + bx), 0.5 * (az + bz)) + SIDEWALK_HEIGHT + 4.8f));
    if (sag < 0.05f) return -1.0f;
    for (int k = 0; k < 4; ++k, sag *= 0.5f)
        if (line_clears_lamps(&L->g, ax, az, ay, bx, bz, by, sag) && line_clears_roads(&L->g, ax, az, ay, bx, bz, by, sag)) return sag;
    return -1.0f;
}

/* ---------------------------------------------------------------------------
 * A house's hook: on its main's front wall under the eaves, at the corner `end` (0 its low x, 1 its high), world, and
 * the wall's outward normal; 0 if the unit has no wall for it.
 * ------------------------------------------------------------------------- */
static int house_hook(const HGraph *G, const HomeRow *r, int u, int end, float below, float cap, double *x, double *z, float *y, float *ox, float *oz,
                      float *xr) {
    const HUnit *U = &G->unit[u];
    for (int i = 0; i < G->nvol; ++i) {
        const HVol *p = &G->vol[i];
        if (p->role > HV_ROW || (p->unit != u && p->unit != HG_ROW_WIDE)) continue;
        if (p->x1 <= U->x0 + 0.5f || p->x0 >= U->x1 - 0.5f) continue;
        HVol own;
        const HVol *v = home_unit_vol(G, i, u, &own);
        const float a = fmaxf(v->x0, U->x0), b = fminf(v->x1, U->x1);
        if (b - a < 1.2f) continue;
        /* end: 0 its low corner, 1 its high, 2 and 3 a third and two thirds along */
        const float hx = end == 0 ? a + 0.4f : end == 1 ? b - 0.4f : a + (b - a) * (end == 2 ? 0.33f : 0.67f);
        const float hy = fminf(v->eaves - below, cap);
        if (hy < 2.6f) return 0;
        home_to_world(G, hx, v->z0, x, z);
        *y = r->base + r->dy[u] + SIDEWALK_HEIGHT + hy;
        *ox = -G->nx; *oz = -G->nz;
        if (xr) *xr = hx;
        return 1;
    }
    return 0;
}

static void set_hook(Lines *L, double x, double z, float y, float ox, float oz, uint32_t seed) {
    const vec3 Z = v3(ox, 0.0f, oz), Y = v3(0.0f, 1.0f, 0.0f), X = v3(oz, 0.0f, -ox);
    put_kit(L, PMK_R_HOOK, X, Y, Z, local_pt(L, x, z, y), 0, seed, y, 0.1f);
}

/* ---------------------------------------------------------------------------
 * The poles' lines
 * ------------------------------------------------------------------------- */

static void pole_lines(Lines *L, int ri, Pole *P, int n) {
    ChunkGen *g = &L->g;
    const Road *rd = &g->pa->roads[ri];
    const DVec2 dir = dscale(dsub(rd->b, rd->a), 1.0 / dlen(dsub(rd->b, rd->a))), nrm = dv(-dir.z, dir.x);
    for (int i = 0; i < n; ++i) {
        Pole *A = &P[i];
        if (!A->live || !chunk_gen_owns(g, A->x, A->z)) continue;
        L->owned++;
        if (!L->near) { far_pole(L, A); continue; }
        set_pole(L, A);
        /* the drops: each house its nearest pole serves, from the rack on its side of the street */
        const double D = region_spacing(A->region);
        for (int hr = 0; hr < g->nhrow; ++hr) {
            const HomeRow *r = &g->hrow[hr];
            const HomePlot *p0 = &g->hplot[r->first];
            if (p0->road != rd->at.id) continue;
            if (A->x < r->x0 - 45.0 || A->x > r->x1 + 45.0 || A->z < r->z0 - 45.0 || A->z > r->z1 + 45.0) continue;
            const HGraph *G = chunk_gen_home(g, hr);
            if (G->empty || home_block(G)) continue;   /* (HM8a: a block's supply is underground) */
            const int across = (p0->nx * nrm.x + p0->nz * nrm.z > 0.0 ? 1 : 0) != A->side;
            for (int u = 0; u < G->nunit; ++u) {
                double fx, fz;
                home_to_world(G, 0.5f * (G->unit[u].x0 + G->unit[u].x1), 0.0f, &fx, &fz);
                const double s = ddot(dsub(dv(fx, fz), rd->a), dir);
                /* served by its nearest pole within reach */
                if (fabs(s - A->s) > SERVE_SHARE * D) continue;
                int nearest = 1;
                for (int j = 0; j < n && nearest; ++j)
                    if (j != i && P[j].live && fabs(s - P[j].s) < fabs(s - A->s)) nearest = 0;
                if (!nearest) continue;
                const uint32_t hs = hash_combine(G->unit[u].seed, 0xD209u);
                /* a second, the telephone's or the data's, to half the houses where the cables tangle */
                const int tangle = A->ntel >= 3;
                for (int w = 0; w < 1 + (tangle && hash_float(hs) < 0.5f); ++w) {
                    double sx, sz;
                    float sy;
                    if (w) tel_clamp(A, (int)(hs >> 9) % A->ntel, across, &sx, &sz, &sy);
                    else rack_spool(A, 1, across, &sx, &sz, &sy);
                    /* the corner nearer the pole first */
                    double hx0, hz0, hx1, hz1;
                    float hy, ox, oz;
                    const int nearEnd = house_hook(G, r, u, 0, 0.5f, 6.4f, &hx0, &hz0, &hy, &ox, &oz, NULL) &&
                                        house_hook(G, r, u, 1, 0.5f, 6.4f, &hx1, &hz1, &hy, &ox, &oz, NULL)
                                        ? (hypot(hx1 - A->x, hz1 - A->z) < hypot(hx0 - A->x, hz0 - A->z)) : 0;
                    /* each corner low (under the first eaves a drop reaches, 6.4 m at most), then high (under the roof's
                     * slab or eaves, over the balconies and sunshades) */
                    for (int e = 0; e < 8; ++e) {
                        const int k = e & 3, end = k < 2 ? (k ? !nearEnd : nearEnd) : (k == 2) == nearEnd ? 3 : 2, high = e >= 4;
                        double hx, hz;
                        if (!house_hook(G, r, u, end, (w ? 0.85f : 0.5f) - (high ? 0.2f : 0.0f), high ? 30.0f : 6.4f, &hx, &hz, &hy, &ox, &oz, NULL)) break;
                        const double ex = hx + ox * HR_HOOK_Z, ez = hz + oz * HR_HOOK_Z;
                        const float sag = (float)hypot(ex - sx, ez - sz) * (w ? 0.035f : 0.022f);
                        if (!line_ok(L, sx, sz, sy, ex, ez, hy, sag, 0.5)) continue;
                        Mat mt = mat(MAT_METAL, hs, 3, 0, 0);
                        line(L, sx, sz, sy, ex, ez, hy, sag, w ? 0.016f : 0.022f, mt);
                        set_hook(L, hx, hz, hy, ox, oz, hs ^ (uint32_t)w);
                        if (w && !across) tel_box(L, A, sx, sz, sy);
                        break;
                    }
                }
            }
        }
        /* the spans on to the next pole */
        const Pole *B = NULL;
        for (int j = i + 1; j < n; ++j) if (P[j].live) { B = &P[j]; break; }
        if (!B || B->s - A->s > SPAN_MAX) continue;
        Mat mt = mat(MAT_METAL, A->seed ^ 0x5A5Au, 3, 0, 0);
        for (int k = 0; k < HR_ARM_N; ++k) {   /* the primaries */
            double ax, az, bx, bz;
            float ay, by;
            arm_pin(A, k, &ax, &az, &ay);
            arm_pin(B, B->side == A->side ? k : HR_ARM_N - 1 - k, &bx, &bz, &by);
            const float sag = span_sag_ok(L, ax, az, ay, bx, bz, by, 0.013f);
            if (sag > 0.0f) line(L, ax, az, ay, bx, bz, by, sag, 0.016f, mt);
        }
        {   /* the secondary, from the racks' top spools */
            double ax, az, bx, bz;
            float ay, by;
            rack_spool(A, 2, 1, &ax, &az, &ay);
            rack_spool(B, 2, 1, &bx, &bz, &by);
            const float sag = span_sag_ok(L, ax, az, ay, bx, bz, by, 0.016f);
            if (sag > 0.0f) line(L, ax, az, ay, bx, bz, by, sag, A->region == PLAN_REGION_NA ? 0.034f : 0.026f, mt);
        }
        for (int k = 0; k < A->ntel && k < B->ntel; ++k) {   /* the telecom cables, slacker, some fat */
            double ax, az, bx, bz;
            float ay, by;
            tel_clamp(A, k, 1, &ax, &az, &ay);
            tel_clamp(B, k, 1, &bx, &bz, &by);
            Rng r = rng_make(A->seed ^ (0x7C0u + (uint32_t)k));
            const float sag = span_sag_ok(L, ax, az, ay, bx, bz, by, rng_range(&r, 0.022f, A->ntel >= 3 ? 0.05f : 0.03f));
            if (sag > 0.0f) line(L, ax, az, ay, bx, bz, by, sag, rng_range(&r, 0.018f, k == 0 ? 0.05f : 0.032f), mat(MAT_METAL, A->seed ^ (uint32_t)k, 3, 0, 0));
        }
    }
}

/* ---------------------------------------------------------------------------
 * Britain: telephone lines eaves to eaves along a terrace, runs of two to four houses, and now and then from a run's
 * first house across the street to the row facing it.
 * ------------------------------------------------------------------------- */

static void terrace_lines(Lines *L) {
    ChunkGen *g = &L->g;
    for (int ri = 0; ri < g->nhrow; ++ri) {
        if (!chunk_gen_owns_home(g, ri)) continue;
        const HomeRow *r = &g->hrow[ri];
        const HomePlot *p0 = &g->hplot[r->first];
        if (p0->region != PLAN_REGION_UK) continue;
        const HGraph *G = chunk_gen_home(g, ri);
        if (G->empty || G->style == HS_TENEMENT || G->nunit < 2 || home_lockup(G) || home_block(G)) continue;
        const uint32_t o = hash_combine(G->seed, 0x7E1Eu);
        int u = (int)(hash_float(o) * 2.0f);
        while (u + 1 < G->nunit) {
            const uint32_t h = hash_combine(o, (uint32_t)u);
            if (hash_float(h) > 0.55f) { u += 1; continue; }
            const int len = 2 + (int)(hash_float(h >> 3) * 2.99f);
            Mat mt = mat(MAT_METAL, h, 3, 0, 0);
            double px = 0.0, pz = 0.0;
            float py = 0.0f;
            int have = 0, k = u, first = 1;
            for (; k < G->nunit && k < u + len; ++k) {
                double x, z;
                float y, ox, oz;
                if (!house_hook(G, r, k, 1, 0.45f, 6.4f, &x, &z, &y, &ox, &oz, NULL)) break;
                const double ex = x + ox * HR_HOOK_Z, ez = z + oz * HR_HOOK_Z;
                if (have) {
                    const float sag = 0.03f * (float)hypot(ex - px, ez - pz);
                    if (!line_clears_houses(g, px, pz, py, ex, ez, y, sag, 0.4) || !line_clears_lamps(g, px, pz, py, ex, ez, y, sag)) break;
                    line(L, px, pz, py, ex, ez, y, sag, 0.014f, mt);
                }
                set_hook(L, x, z, y, ox, oz, h ^ (uint32_t)k);
                if (first && hash_float(h >> 11) < 0.22f) {
                    /* across the street: the facing row's house nearest straight over */
                    first = 0;
                    const DVec2 q = dv(x - G->nx * 30.0, z - G->nz * 30.0);
                    for (int rj = 0; rj < g->nhrow; ++rj) {
                        const HomeRow *r2 = &g->hrow[rj];
                        const HomePlot *pp = &g->hplot[r2->first];
                        if (rj == ri || pp->road != p0->road || pp->nx * G->nx + pp->nz * G->nz > -0.5f) continue;
                        if (q.x < r2->x0 - 20.0 || q.x > r2->x1 + 20.0 || q.z < r2->z0 - 20.0 || q.z > r2->z1 + 20.0) continue;
                        const HGraph *G2 = chunk_gen_home(g, rj);
                        if (G2->empty) continue;
                        float fx, fz;
                        to_row(G2, x, z, &fx, &fz);
                        int u2 = -1;
                        for (int t = 0; t < G2->nunit; ++t) if (fx >= G2->unit[t].x0 && fx < G2->unit[t].x1) u2 = t;
                        if (u2 < 0) continue;
                        double x2, z2;
                        float y2, ox2, oz2, hx2;
                        if (!house_hook(G2, r2, u2, fx - G2->unit[u2].x0 > 0.5f * (G2->unit[u2].x1 - G2->unit[u2].x0), 0.45f, 6.4f, &x2, &z2, &y2, &ox2, &oz2, &hx2))
                            continue;
                        const double e2x = x2 + ox2 * HR_HOOK_Z, e2z = z2 + oz2 * HR_HOOK_Z;
                        const float sag = 0.018f * (float)hypot(e2x - ex, e2z - ez);
                        if (hypot(e2x - ex, e2z - ez) > 40.0 || !line_ok(L, ex, ez, y, e2x, e2z, y2, sag, 0.4)) continue;
                        line(L, ex, ez, y, e2x, e2z, y2, sag, 0.014f, mt);
                        set_hook(L, x2, z2, y2, ox2, oz2, h ^ 0xC055u);
                        break;
                    }
                }
                px = ex; pz = ez; py = y; have = 1;
            }
            u = k + 1;
        }
    }
}

/* ---------------------------------------------------------------------------
 * HM8c: East Asia's cables across the gaps between blocks (G3): in each gap of an estate of the EAS kit, 3-7 cables strung
 * from end wall to end wall between the first floor and the fifth, sagging, a hook at each end; in one gap in two a grey
 * duct across at the first floor, nearly taut. The chunk the gap's middle lies in draws it.
 * ------------------------------------------------------------------------- */

/* the block whose main stands at world (x, z): its row, its graph, the point in its frame */
static int block_at(ChunkGen *g, double x, double z, const HGraph **out, float *fx, float *fz) {
    for (int ri = 0; ri < g->nhrow; ++ri) {
        const HomeRow *r = &g->hrow[ri];
        if (x < r->x0 - 1.0 || x > r->x1 + 1.0 || z < r->z0 - 1.0 || z > r->z1 + 1.0) continue;
        const HGraph *G = chunk_gen_home(g, ri);
        if (G->empty || !home_block(G) || G->nvol <= 0) continue;
        const HVol *m = &G->vol[0];
        to_row(G, x, z, fx, fz);
        if (*fx > m->x0 - 0.01f && *fx < m->x1 + 0.01f && *fz > m->z0 && *fz < m->z1) { *out = G; return ri; }
    }
    return -1;
}

static void gap_lines(Lines *L) {
    ChunkGen *g = &L->g;
    static _Thread_local EstateGround E;
    for (int bi = 0; bi < g->pa->nblocks; ++bi) {
        const Block *bk = &g->pa->blocks[bi];
        if (bk->zone != ZONE_RESIDENTIAL || bk->x1 < g->ox - 20.0 || bk->x0 > g->ox + CHUNK_SIZE + 20.0 || bk->z1 < g->oz - 20.0 ||
            bk->z0 > g->oz + CHUNK_SIZE + 20.0)
            continue;
        if (!city_estate_ground(bk, &E) || E.kit != BKIT_EAS) continue;
        for (int q = 0; q < E.ngap; ++q) {
            const EstGap *gp = &E.gap[q];
            double mx, mz;
            city_estate_to_world(&E, 0.5 * (gp->u0 + gp->u1), 0.5 * (gp->v0 + gp->v1), &mx, &mz);
            if (!chunk_gen_owns(g, mx, mz)) continue;
            /* the two end walls, and the length of them both stand along */
            const HGraph *GA = NULL, *GB = NULL;
            float ax, az, bx, bz;
            double wx, wz;
            city_estate_to_world(&E, gp->u0 - 0.3, gp->v0 + 4.0, &wx, &wz);
            const int ra = block_at(g, wx, wz, &GA, &ax, &az);
            city_estate_to_world(&E, gp->u1 + 0.3, gp->v0 + 4.0, &wx, &wz);
            const int rb = block_at(g, wx, wz, &GB, &bx, &bz);
            if (ra < 0 || rb < 0) continue;
            const float depth = fminf(GA->vol[0].z1 - GA->vol[0].z0, GB->vol[0].z1 - GB->vol[0].z0);
            /* (HM9a1: the end wings' heights, and under a terraced section's first set-back, its back stepping in over it) */
            int ta = GA->bk.secS[GA->nunit - 1], tb = GB->bk.secS[0];
            if (GA->bk.setback > 0.0f && GA->bk.setFrom < ta) ta = GA->bk.setFrom;
            if (GB->bk.setback > 0.0f && GB->bk.setFrom < tb) tb = GB->bk.setFrom;
            const int top = (ta < tb ? ta : tb) - 1;
            if (depth < 4.0f || top < 1) continue;
            const float baseA = g->hrow[ra].base + g->hrow[ra].dy[0] + SIDEWALK_HEIGHT, baseB = g->hrow[rb].base + g->hrow[rb].dy[0] + SIDEWALK_HEIGHT;
            const uint32_t h = hash_combine(E.seed, 0x63A9u + (uint32_t)q);
            /* (G3: five to eleven, in two or three bundles, each crossing from one storey to the next or the same, a grey conduit
             * with one gap in two) */
            const int n = 5 + (int)(h % 7u), nb = 2 + (int)(h >> 4 & 1u);
            const double v0 = gp->v0 + 4.0 - (az - GA->vol[0].z0);   /* (the walls' front, in the estate's v) */
            for (int k = 0; k <= n; ++k) {
                const uint32_t c = hash_combine(h, (uint32_t)k), cb = hash_combine(h, 0xB0u + (uint32_t)(k % nb));
                const int duct = k == n;
                if (duct && (h & 0x100u)) continue;
                const int sa = duct ? 1 : 1 + (int)(hash_float(cb) * (float)(top < 5 ? top : 5));
                const int sb = duct ? 1 : sa + (int)(hash_combine(cb, 11u) >> 31) > top ? top : sa + (int)(hash_combine(cb, 11u) >> 31);
                const double v = v0 + 1.0 + (depth - 2.0) * hash_float(hash_combine(cb, 7u)) + 0.3 * (hash_float(hash_combine(c, 7u)) - 0.5);
                const float ya = baseA + home_block_floor(GA, sa) - (duct ? 0.6f : 0.4f + 0.5f * hash_float(hash_combine(cb, 13u)) + 0.25f * hash_float(hash_combine(c, 13u)));
                const float yb = baseB + home_block_floor(GB, sb) - (duct ? 0.6f : 0.4f + 0.5f * hash_float(hash_combine(cb, 17u)) + 0.25f * hash_float(hash_combine(c, 17u)));
                double pax, paz, pbx, pbz;
                city_estate_to_world(&E, gp->u0 + HR_HOOK_Z, v, &pax, &paz);
                const double vb = v + (duct ? 0.0 : 2.0 * (hash_float(hash_combine(cb, 21u)) - 0.5) + 0.2 * (hash_float(hash_combine(c, 21u)) - 0.5));
                city_estate_to_world(&E, gp->u1 - HR_HOOK_Z, vb, &pbx, &pbz);
                const float span = (float)hypot(pbx - pax, pbz - paz);
                const float sag = span * (duct ? 0.01f : 0.03f + 0.03f * hash_float(hash_combine(c, 9u)));
                const Mat mt = duct ? mat(MAT_METAL, c, 4, 0, 0) : mat(MAT_METAL, c, 3, 0, 0);
                line(L, pax, paz, ya, pbx, pbz, yb, sag, duct ? 0.045f : 0.01f + 0.008f * hash_float(hash_combine(c, 3u)), mt);
                double hx, hz;
                city_estate_to_world(&E, gp->u0, v, &hx, &hz);
                set_hook(L, hx, hz, ya, (float)E.t.x, (float)E.t.z, c);
                city_estate_to_world(&E, gp->u1, vb, &hx, &hz);
                set_hook(L, hx, hz, yb, (float)-E.t.x, (float)-E.t.z, c ^ 0x5Au);
            }
        }
    }
}

/* ---------------------------------------------------------------------------
 * The chunk's lines
 * ------------------------------------------------------------------------- */

static void lines_begin(Lines *L, int cx, int cz) {
    /* the plan this far round (the rows and lamps reached), no buildings */
    chunk_gen_init(&L->g, cx, cz, LINE_ROWS + 30.0, -1e9, LINE_EVAL + POLE_SLIDE + 4.0);
    chunk_gen_homes_reach(&L->g, LINE_ROWS);
}

void city_home_lines(Mesh *m, int cx, int cz, int near) {
    if (city_homes_mode() == HOMES_OFF) return;
    Lines L;
    memset(&L, 0, sizeof(L));
    L.m = m;
    L.near = near;
    lines_begin(&L, cx, cz);
    Pole *P = (Pole *)malloc(sizeof(Pole) * MAX_STATIONS);
    if (!P) fatal("out of memory placing the street's poles");
    for (int ri = 0; ri < L.g.pa->nroads; ++ri) {
        const Road *rd = &L.g.pa->roads[ri];
        if (seg_dist(dv(L.g.ox + 0.5 * CHUNK_SIZE, L.g.oz + 0.5 * CHUNK_SIZE), rd->a, rd->b) > 0.75 * CHUNK_SIZE + 10.0) continue;
        const int n = road_poles(&L, ri, P, MAX_STATIONS);
        if (n) pole_lines(&L, ri, P, n);
    }
    free(P);
    if (near) { terrace_lines(&L); gap_lines(&L); }   /* (HM8c: the estates' gaps) */
    /* the far level counts the poles as houses: the near layer streams where they stand */
    else if (city_homes_mode() == HOMES_NEAR || city_homes_mode() == HOMES_BARE) m->nhome += (uint32_t)L.owned;
    chunk_gen_free(&L.g);
}

int city_home_poles(int cx, int cz, double (*xz)[3], int max) {
    if (city_homes_mode() == HOMES_OFF) return 0;
    Lines L;
    memset(&L, 0, sizeof(L));
    lines_begin(&L, cx, cz);
    Pole *P = (Pole *)malloc(sizeof(Pole) * MAX_STATIONS);
    if (!P) fatal("out of memory placing the street's poles");
    int out = 0;
    for (int ri = 0; ri < L.g.pa->nroads; ++ri) {
        const Road *rd = &L.g.pa->roads[ri];
        if (seg_dist(dv(L.g.ox + 0.5 * CHUNK_SIZE, L.g.oz + 0.5 * CHUNK_SIZE), rd->a, rd->b) > 0.75 * CHUNK_SIZE + 10.0) continue;
        const int n = road_poles(&L, ri, P, MAX_STATIONS);
        for (int i = 0; i < n && out < max; ++i) {
            if (!P[i].live || !chunk_gen_owns(&L.g, P[i].x, P[i].z)) continue;
            xz[out][0] = P[i].x; xz[out][1] = P[i].z; xz[out][2] = pole_r(&P[i], 0.0f, 0);
            out++;
        }
    }
    free(P);
    chunk_gen_free(&L.g);
    return out;
}
