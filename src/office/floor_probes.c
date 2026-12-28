#include "floor_probes.h"
#include "floor_tiles.h"
#include <math.h>

/* Where the light probes stand: see floor_probes.h. */

static int cells(float len, float most) { const int n = (int)ceilf(len / most - 1e-3f); return n < 2 ? 2 : n; }

ProbeGrid probe_box(float x, float y, float z, float most, int layers) {
    ProbeGrid g;
    g.n[0] = cells(x, most); g.n[1] = layers; g.n[2] = cells(z, most);
    g.step[0] = x / (float)g.n[0]; g.step[1] = y / (float)g.n[1]; g.step[2] = z / (float)g.n[2];
    g.count = g.n[0] * g.n[1] * g.n[2];
    return g;
}

void probe_at(const ProbeGrid *g, int i, float p[3]) {
    const int at[3] = { i % g->n[0], i / g->n[0] % g->n[1], i / g->n[0] / g->n[1] };
    for (int a = 0; a < 3; ++a) p[a] = ((float)at[a] + 0.5f) * g->step[a];
}

int probe_floor(const struct OfficeFloor *f, float top, ProbeGrid *g, uint8_t *off) {
    int layers = PROBE_LAYERS;
    if (top > PROBE_RISE * ((float)PROBE_LAYERS + 0.5f)) {
        layers = (int)ceilf(top / PROBE_RISE - 1e-3f);
        while (layers > PROBE_LAYERS && probe_box(f->a, top, f->b, PROBE_STEP, layers).count > PROBES_FLOOR) layers--;
    }
    *g = probe_box(f->a, top, f->b, PROBE_STEP, layers);
    if (g->count > PROBES_FLOOR) return 0;
    int on = 0;
    for (int i = 0; i < g->count; ++i) {
        float p[3];
        probe_at(g, i, p);
        bool out = false;
        for (int k = 0; k < f->nblock && !out; ++k) {
            const OfficeBlock *b = &f->block[k];
            out = (b->top <= 0.0f || p[1] < b->top + PROBE_WALL) && p[0] > b->x0 - PROBE_WALL && p[0] < b->x1 + PROBE_WALL && p[2] > b->z0 - PROBE_WALL && p[2] < b->z1 + PROBE_WALL;
        }
        if (f->cut > 0.0f) out = out || fminf(p[0], f->a - p[0]) + fminf(p[2], f->b - p[2]) < f->cut + PROBE_WALL * 1.41421356f;
        if (off) off[i] = (uint8_t)out;
        on += !out;
    }
    return on;
}
