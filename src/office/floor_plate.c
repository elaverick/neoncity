#include "floor_plate.h"
#include "hash.h"
#include <math.h>
#include <string.h>
#define OT_SHAPE_ONLY
#include "tile_rules.h"

/* A section's outline as an office floor's plate: see floor_plate.h. */

bool office_rect_outline(const float *x, const float *z, int n, OfficeRect *r) {
    if (n != 4 && n != 8) return false;
    float ex[8], ez[8], len[8];
    for (int k = 0; k < n; ++k) {
        int j = (k + 1) % n;
        ex[k] = x[j] - x[k]; ez[k] = z[j] - z[k];
        len[k] = sqrtf(ex[k] * ex[k] + ez[k] * ez[k]);
        if (len[k] < 0.05f) return false;
        ex[k] /= len[k]; ez[k] /= len[k];
    }
    /* each face turns towards the building by the same angle, the way the next face of a rectangle runs: along
     * its inward normal (ez, -ex) */
    const float want = n == 4 ? 0.0f : 0.70710678f;
    for (int k = 0; k < n; ++k) {
        int j = (k + 1) % n;
        if (fabsf(ex[k] * ex[j] + ez[k] * ez[j] - want) > 0.02f || ex[j] * ez[k] - ez[j] * ex[k] < 0.2f) return false;
    }
    int f0 = 0, step = n / 4;
    if (n == 8) {
        /* the cuts: the shorter four, all alike */
        float even = len[0] + len[2] + len[4] + len[6], odd = len[1] + len[3] + len[5] + len[7];
        f0 = even >= odd ? 0 : 1;
        for (int k = 0; k < 4; ++k) if (fabsf(len[(f0 + 1 + 2 * k) & 7] - len[(f0 + 1) & 7]) > 0.05f) return false;
    }
    if (fabsf(len[f0] - len[(f0 + 2 * step) % n]) > 0.05f || fabsf(len[(f0 + step) % n] - len[(f0 + 3 * step) % n]) > 0.05f) return false;
    r->f0 = f0;
    r->diag = n == 8 ? (int)(len[(f0 + 1) & 7] * 16.0f + 0.5f) : 0;
    r->cut = n == 8 ? len[(f0 + 1) & 7] * 0.70710678f : 0.0f;
    r->own[0] = (int)(len[f0] * 16.0f + 0.5f);
    r->own[1] = (int)(len[(f0 + step) % n] * 16.0f + 0.5f);
    r->ex = ex[f0]; r->ez = ez[f0];
    return true;
}

bool office_facade(const float *x, const float *z, int n, int k, uint32_t w[3], bool *diag) {
    OfficeRect r;
    if (!office_rect_outline(x, z, n, &r) || r.own[0] + 2 * r.diag > 4095 || r.own[1] + 2 * r.diag > 4095) return false;
    const int rel = (k - r.f0 + n) % n, j = n == 8 ? rel >> 1 : rel, mine = r.own[j & 1], other = r.own[(j + 1) & 1];
    *diag = n == 8 && (rel & 1);
    w[0] = (uint32_t)(*diag ? r.diag : mine);
    w[1] = (uint32_t)(n == 8 && !*diag ? r.diag : other);
    w[2] = (uint32_t)(*diag ? mine : other);
    return true;
}

/* The shapes the generator makes that aren't rectangles (building_archetypes.c: make_foot): which of an outline's corners turn in, the
 * first after face 0 in the lowest bit. */
#define TURNS_L     2u       /* c r c c c c */
#define TURNS_T     144u     /* c c c c r c c r */
#define TURNS_U     6u       /* c r r c c c c c */
#define TURNS_CROSS 2340u    /* c c r, four times */

typedef struct Outline { int n; float len[24]; uint32_t in; bool square; float turn; } Outline;   /* turn: the cosine of every corner's, if they are alike (else 2) */

static bool outline_read(const float *x, const float *z, int n, Outline *o) {
    float ex[24], ez[24];
    if (n < 4 || n > 24) return false;
    memset(o, 0, sizeof(*o));
    o->n = n; o->square = true;
    for (int k = 0; k < n; ++k) {
        const int j = (k + 1) % n;
        ex[k] = x[j] - x[k]; ez[k] = z[j] - z[k];
        o->len[k] = sqrtf(ex[k] * ex[k] + ez[k] * ez[k]);
        if (o->len[k] < 0.05f) return false;
        ex[k] /= o->len[k]; ez[k] /= o->len[k];
    }
    for (int k = 0; k < n; ++k) {
        const int j = (k + 1) % n;
        const float along = ex[k] * ex[j] + ez[k] * ez[j], in = ex[j] * ez[k] - ez[j] * ex[k];
        if (in < 0.0f) o->in |= 1u << k;
        o->square = o->square && fabsf(along) < 0.02f;
        if (!k) o->turn = along;
        else if (fabsf(along - o->turn) > 0.004f) o->turn = 2.0f;
    }
    return true;
}

static int s16(float m) { return (int)(m * 16.0f + 0.5f); }
static bool alike(float a, float b) { return fabsf(a - b) < 0.05f; }
static bool pair(int one, int two, int least1, int *extra) {   /* two widths, exactly */
    one -= least1; two -= OT_PAIR_LEAST;
    if (one < 0 || two < 0 || one >= OT_PAIR || two >= OT_PAIR) return false;
    *extra = one * OT_PAIR + two;
    return true;
}

/* The widths of an outline's faces in whole sixteenths that add up as its shape does, whichever is asked. */
static bool put(OfficeSite *s, const int *w, int n, int k, int code, int extra) {
    for (int i = 0; i < n; ++i) if (w[i] < 1 || w[i] > 4095) return false;
    s->w[0] = (uint32_t)w[k]; s->w[1] = (uint32_t)w[(k + 1) % n]; s->w[2] = (uint32_t)w[(k + n - 1) % n];
    const int part = extra / OT_EXTRAS;   /* the codes a shape with a pair of widths has eight of */
    s->code = code + (part & 3) + (part & 4 ? 64 : 0); s->extra = extra % OT_EXTRAS;
    return true;
}

bool office_site(const float *x, const float *z, int n, const float *hx, const float *hz, int nh, int k, int core, OfficeSite *s) {
    Outline o, h;
    int w[24], extra;
    if (nh) {
        if (n != 4 || nh != 4 || !outline_read(x, z, n, &o) || !outline_read(hx, hz, nh, &h) || !o.square || !h.square || o.in || h.in != 15u) return false;
        /* the hole's first face runs the way face 0 does, in the middle */
        const float d = ((x[1] - x[0]) * (hx[1] - hx[0]) + (z[1] - z[0]) * (hz[1] - hz[0])) / (o.len[0] * h.len[0]);
        if (d < 0.99f || !alike(x[0] + x[2], hx[0] + hx[2]) || !alike(z[0] + z[2], hz[0] + hz[2])) return false;
        const int iw = s16(h.len[0]), id = s16(h.len[1]), wa = s16((o.len[0] - h.len[0]) * 0.5f), wd = s16((o.len[1] - h.len[1]) * 0.5f);
        for (int i = 0; i < 4; ++i) w[i] = k >= 4 ? (i & 1 ? id : iw) : i & 1 ? id + 2 * wd : iw + 2 * wa;
        return pair(wd, wa, OT_PAIR_LEAST, &extra) && put(s, w, 4, k & 3, OT_COURT, extra);
    }
    bool diag;
    if (office_facade(x, z, n, k, s->w, &diag)) {
        OfficeRect r;
        int q[4];
        office_rect_outline(x, z, n, &r);
        const int cut = r.diag ? otCut16(r.diag) : 0;
        s->code = (diag ? 64 : 0) | (office_core_rect(r.own[0] + 2 * cut, r.own[1] + 2 * cut, cut, core, q, NULL) ? core : OT_AUTO);
        s->extra = 0;
        return true;
    }
    if (!outline_read(x, z, n, &o)) return false;
    if ((n == 12 || n == 16) && !o.in && fabsf(o.turn - (n == 12 ? 0.8660254f : 0.9238795f)) < 0.004f) {   /* a drum */
        float sum = 0.0f;
        for (int i = 0; i < n; ++i) { sum += o.len[i]; if (!alike(o.len[i], o.len[0])) return false; }
        const int a = s16(sum / (float)n * (n == 12 ? 3.7320508f : 5.0273395f));
        for (int i = 0; i < n; ++i) w[i] = s16(sum / (float)n);
        return a < 512 && put(s, w, n, k, OT_PLAIN, a + (n == 16 ? 512 : 0));
    }
    if (!o.square) return false;
    if (n == 6 && o.in == TURNS_L) {
        w[2] = s16(o.len[2]); w[3] = s16(o.len[3]); w[0] = s16(o.len[0]); w[1] = s16(o.len[1]);
        w[4] = w[2] + w[0]; w[5] = w[3] + w[1];
        extra = k == 4 ? w[0] : w[3];   /* the other length's end, or the wing's */
        return extra < 1024 && put(s, w, n, k, OT_ELL, extra);
    }
    if (n == 8 && o.in == TURNS_T && alike(o.len[0], o.len[4]) && alike(o.len[1], o.len[3]) && alike(o.len[5], o.len[7])) {
        w[0] = w[4] = s16(o.len[0]); w[1] = w[3] = s16(o.len[1]); w[5] = w[7] = s16(o.len[5]); w[6] = s16(o.len[6]);
        w[2] = 2 * w[0] + w[6];
        return w[6] < OT_EXTRAS - 1024 && put(s, w, n, k, OT_ELL, 1024 + w[6]);
    }
    if (n == 8 && o.in == TURNS_U && alike(o.len[3], o.len[1]) && alike(o.len[4], o.len[0]) && alike(o.len[5], o.len[7])) {
        const int arm = s16(o.len[4]), inner = s16(o.len[3]), gap = s16(o.len[2]), base = s16(o.len[5] - o.len[3]);
        w[2] = gap; w[1] = w[3] = inner; w[0] = w[4] = arm; w[5] = w[7] = inner + base; w[6] = gap + 2 * arm;
        return pair(base, arm, OT_BASE_LEAST, &extra) && put(s, w, n, k, OT_UEE, extra);
    }
    if (n == 12 && o.in == TURNS_CROSS) {
        for (int i = 0; i < 6; ++i) { w[i] = w[i + 6] = s16(o.len[i]); if (!alike(o.len[i], o.len[i + 6])) return false; }
        w[2] = w[8] = w[0]; w[5] = w[11] = w[3];
        return put(s, w, n, k, OT_PLAIN, 1024);
    }
    return false;
}

_Static_assert(OFFICE_CODE_RECT == OT_AUTO, "what a rectangle's facades carry");
_Static_assert(OFFICE_CORE_SCHEMES == OT_CORE_SCHEMES, "the schemes a core's place is chosen from");

int office_cut16(int diag16) { return otCut16(diag16); }

bool office_core_rect(int a16, int b16, int cut16, int core, int r[4], int *wall) {
    OtPlate p = otShape(0, 0, a16, b16, cut16, core);
    if (p.cls < 0) return false;
    r[0] = otIn16(p, 3); r[1] = otIn16(p, 0);
    r[2] = a16 - otIn16(p, 1); r[3] = b16 - otIn16(p, 2);
    if (wall) *wall = p.wall;
    return true;
}

int office_auto_walls(uint32_t seed, int section, int a16, int b16, int cut16) {
    OtFace f = otPart(0, a16, b16, 0, 0, a16 - 2 * cut16);
    f.cut16 = cut16;
    if (otHalve(f, 0).sub) return 0;
    const OtPlate p = otShapeAt(seed, section, f);
    return p.cls < 0 ? 0 : p.wall;
}

/* The hall's tile over bays [at, at + bays) of a face's run. */
static OfficeHall hall_at(OtPlate p, int face, int at, int bays) {
    const OtRun r = otRun(p, face);
    const float bay = (float)(r.to - r.from) / (256.0f * (float)r.k);
    OfficeHall h;
    h.face = face; h.at = at; h.lifts = bays;
    h.u = (float)r.from / 256.0f + ((float)at + 0.5f * (float)bays) * bay;
    h.pitch = OFFICE_LIFT * bay * 16.0f / (float)otBay16(otClass(p, face));   /* the tile is stretched along the wall */
    return h;
}

bool office_hall(uint32_t seed, int section, int a16, int b16, int cut16, int core, OfficeHall *h) {
    OtPlate p = otPlan(seed, section, a16, b16, cut16, core);
    if (p.cls < 0) return false;
    *h = hall_at(p, p.hall, p.hallAt, p.hallBays);
    return true;
}

int office_halls(uint32_t seed, int section, int a16, int b16, int cut16, int core, OfficeHall *out, int max) {
    const OtPlate p = otPlan(seed, section, a16, b16, cut16, core);
    int n = 0;
    if (p.cls < 0 || max < 1) return 0;
    if (p.hallBays) out[n++] = hall_at(p, p.hall, p.hallAt, p.hallBays);
    for (int f = 0; f < 4; ++f) {
        if (otWall(p, f)) continue;
        const OtRun r = otRun(p, f);
        int lo = 0, hi = r.k;
        if (p.tBays > 0 && (f & 1) == p.longf) { if ((p.tSide == 0) == (f == p.longf)) lo = p.tBays; else hi = r.k - p.tBays; }
        /* two lifts where the plate's own hall may have them: a run of two or three bays beside a core that leaves few sides free keeps one for desks */
        const int most = p.core < 4 || r.k >= 4 ? 2 : 1;
        for (int w = most; w >= 1; --w)
            for (int at = lo; at + w <= hi && n < max; ++at)
                if (f != p.hall || at != p.hallAt || w != p.hallBays) out[n++] = hall_at(p, f, at, w);
    }
    return n;
}
