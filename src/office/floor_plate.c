#include "floor_plate.h"
#include "hash.h"
#include <math.h>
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

bool office_hall(uint32_t seed, int section, int a16, int b16, int cut16, int core, OfficeHall *h) {
    OtPlate p = otPlan(seed, section, a16, b16, cut16, core);
    if (p.cls < 0) return false;
    OtRun r = otRun(p, p.hall);
    const float bay = (float)(r.to - r.from) / (256.0f * (float)r.k);
    h->face = p.hall;
    h->lifts = p.hallBays;
    h->u = (float)r.from / 256.0f + ((float)p.hallAt + 0.5f * (float)p.hallBays) * bay;
    h->pitch = OFFICE_LIFT * bay * 16.0f / (float)otBay16(otClass(p, p.hall));   /* the tile is stretched along the wall */
    return true;
}
