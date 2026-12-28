#include "interior.h"
#include "building.h"
#include "change_floor.h"
#include "floor_lab.h"
#include "lift_shape.h"
#include "models.h"
#include "pmodel.h"
#include "gen_common.h"
#include "hash.h"
#include "mathlib.h"
#include "stb_image_write.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

/* interior_lab change [R [X Z [OUT.png [SEED...]]]]: the floors tall towers change lifts on (EI9c: src/office/change_floor.c), every one within R of
 * X Z (default 1500 m, the capture spot): that each can be planned and is sound, how they come out, and a sheet of them drawn (those named,
 * larger). */

typedef struct Sheet { uint8_t *px; int w, h; } Sheet;
static void dot(Sheet *s, int x, int y, uint32_t c) {
    if (x < 0 || y < 0 || x >= s->w || y >= s->h) return;
    uint8_t *p = s->px + 3 * (y * s->w + x);
    p[0] = (uint8_t)(c >> 16); p[1] = (uint8_t)(c >> 8); p[2] = (uint8_t)c;
}
static void rect(Sheet *s, int ox, int oy, float k, const ChangeRect *r, uint32_t c) {
    for (int y = (int)(r->z0 * k); y < (int)(r->z1 * k); ++y) for (int x = (int)(r->x0 * k); x < (int)(r->x1 * k); ++x) dot(s, ox + x, oy + y, c);
}
static void line(Sheet *s, int ox, int oy, float k, float ax, float az, float bx, float bz, uint32_t c) {
    const int n = (int)(hypotf(bx - ax, bz - az) * k) + 1;
    for (int i = 0; i <= n; ++i) { const float t = (float)i / (float)n; for (int d = 0; d < 2; ++d) dot(s, ox + (int)((ax + (bx - ax) * t) * k) + d, oy + (int)((az + (bz - az) * t) * k), c); }
}
static void draw(Sheet *s, int ox, int oy, float k, const ChangeFloor *f) {
    static const uint32_t COLOUR[CP_COUNT] = { 0x9A5B2C, 0x2F7D5B, 0x3E6FB0, 0x5B8FD0, 0x86A8D8, 0xC09A4A, 0x707070 };
    const ChangeSite *t = &f->site;
    const float a = t->a, b = t->b, c = t->cut;
    const float P[8][2] = { { c, 0 }, { a - c, 0 }, { a, c }, { a, b - c }, { a - c, b }, { c, b }, { 0, b - c }, { 0, c } };
    rect(s, ox, oy, k, &(ChangeRect){ 0, 0, a, b }, 0xF4F1EA);
    for (int i = 0; i < 8; ++i) line(s, ox, oy, k, P[i][0], P[i][1], P[(i + 1) & 7][0], P[(i + 1) & 7][1], 0x3090C0);
    ChangeRect r[128];
    const int n = change_walls(f, CW_ALL, r, 128);
    for (int i = 0; i < n; ++i) rect(s, ox, oy, k, &r[i], 0x3A3A3E);
    if (f->stairs.x1 > f->stairs.x0) rect(s, ox, oy, k, &f->stairs, 0x7A5A9A);
    for (int i = 0; i < f->ncut; ++i) if (f->cut[i].kind == CV_SHAFT) rect(s, ox, oy, k, &f->cut[i].r, 0xB0B0B8);
    for (int i = 0; i < f->ncut; ++i) if (f->cut[i].kind == CV_ROOM) rect(s, ox, oy, k, &f->cut[i].r, 0xD8E8F0);
    for (int i = 0; i < t->nhall; ++i)
        for (int j = 0; j < t->hall[i].lifts; ++j) {
            const ChangeHall *h = &t->hall[i];
            line(s, ox, oy, k, h->x[j] - h->nz * 0.55f, h->z[j] + h->nx * 0.55f, h->x[j] + h->nz * 0.55f, h->z[j] - h->nx * 0.55f, h->arrives ? 0xE02020 : 0x20B040);
            line(s, ox, oy, k, h->x[j], h->z[j], h->x[j] + h->nx, h->z[j] + h->nz, h->arrives ? 0xE02020 : 0x20B040);
        }
    for (int i = 0; i < f->npiece; ++i) {
        const ChangePiece *p = &f->piece[i];
        rect(s, ox, oy, k, &p->r, COLOUR[p->kind]);
        if (p->kind == CP_COLUMN) continue;
        const float mx = 0.5f * (p->r.x0 + p->r.x1), mz = 0.5f * (p->r.z0 + p->r.z1), dx = CHANGE_DIR[p->dir][0], dz = CHANGE_DIR[p->dir][1], h = 0.5f * (dx != 0.0f ? p->r.x1 - p->r.x0 : p->r.z1 - p->r.z0);
        line(s, ox, oy, k, mx, mz, mx + dx * h, mz + dz * h, 0xFFFFFF);
    }
    for (int i = 0; i < f->ndoor; ++i) {
        const ChangeDoor *d = &f->door[i];
        line(s, ox, oy, k, d->x - d->nz * 0.5f * d->w, d->z + d->nx * 0.5f * d->w, d->x + d->nz * 0.5f * d->w, d->z - d->nx * 0.5f * d->w, 0xF08000);
        if (d->opens) line(s, ox, oy, k, d->x - d->nz * 0.5f * d->w * d->hinge, d->z + d->nx * 0.5f * d->w * d->hinge, d->x - d->nz * 0.5f * d->w * d->hinge + d->nx * d->w, d->z + d->nx * 0.5f * d->w * d->hinge + d->nz * d->w, 0xF08000);
    }
    for (int i = 0; i < f->nsign; ++i) {
        const ChangeSign *g = &f->sign[i];
        line(s, ox, oy, k, g->x - g->nz * 0.5f * g->w + g->nx * 0.1f, g->z + g->nx * 0.5f * g->w + g->nz * 0.1f, g->x + g->nz * 0.5f * g->w + g->nx * 0.1f, g->z - g->nx * 0.5f * g->w + g->nz * 0.1f, 0xE0B000);
    }
}

/* Two parts' faces in one plane, looking the same way and of different stuff, over more than a few square centimetres: they'd flicker. Only the boxes, which
 * stand square to the plate; of those, not a face with something else right up against it. */
typedef struct Slab { float lo[3], hi[3]; int look, part; } Slab;
static int slabs_of(const OfficeBuild *o, Slab *s, int max) {
    int n = 0;
    for (int i = 0; i < o->npart && n < max; ++i) {
        const OfficePart *p = &o->part[i];
        if (p->module != PMK_O_BOX && p->module != PMK_O_GLOW && p->module != PMK_O_SIGN) continue;
        Slab *q = &s[n];
        for (int a = 0; a < 3; ++a) {
            const float h = 0.5f * (fabsf(p->xf[a * 4]) + fabsf(p->xf[a * 4 + 1]) + fabsf(p->xf[a * 4 + 2])), m = p->xf[a * 4 + 3];
            q->lo[a] = m - h; q->hi[a] = m + h;
        }
        if (fabsf(p->xf[0]) > 1e-3f && fabsf(p->xf[2]) > 1e-3f) continue;   /* turned some other way */
        q->look = p->module << 8 | p->part; q->part = i;
        n++;
    }
    return n;
}
static int fights(const OfficeBuild *o, char *why, int whySize) {
    enum { MOST = 8192 };
    static Slab s[MOST];
    const int n = slabs_of(o, s, MOST);
    int found = 0;
    for (int i = 0; i < n; ++i)
        for (int j = i + 1; j < n; ++j) {
            if (s[i].look == s[j].look) continue;
            for (int f = 0; f < 6; ++f) {
                const int a = f >> 1, b = (a + 1) % 3, c = (a + 2) % 3;
                const float p = f & 1 ? s[i].hi[a] : s[i].lo[a], q = f & 1 ? s[j].hi[a] : s[j].lo[a];
                if (fabsf(p - q) > 0.0008f) continue;
                const float b0 = fmaxf(s[i].lo[b], s[j].lo[b]), b1 = fminf(s[i].hi[b], s[j].hi[b]), c0 = fmaxf(s[i].lo[c], s[j].lo[c]), c1 = fminf(s[i].hi[c], s[j].hi[c]);
                if (b1 - b0 < 0.004f || c1 - c0 < 0.004f || (b1 - b0) * (c1 - c0) < 0.0004f) continue;
                /* is it seen? a grid of places over it, each clear of everything else */
                int seen = 0;
                for (int k = 0; k < 9 && !seen; ++k) {
                    float at[3];
                    at[a] = p + (f & 1 ? 0.002f : -0.002f); at[b] = b0 + (b1 - b0) * (0.1f + 0.4f * (float)(k % 3)); at[c] = c0 + (c1 - c0) * (0.1f + 0.4f * (float)(k / 3));
                    seen = at[1] > 0.0f && at[1] < o->ceil;
                    for (int m = 0; m < n && seen; ++m) seen = !(at[0] > s[m].lo[0] && at[0] < s[m].hi[0] && at[1] > s[m].lo[1] && at[1] < s[m].hi[1] && at[2] > s[m].lo[2] && at[2] < s[m].hi[2]);
                }
                if (!seen) continue;
                if (!found++) snprintf(why, (size_t)whySize, "parts %08x (look %x) and %08x (%x) share a face at %c = %.3f, by (%.2f, %.2f, %.2f)", o->part[s[i].part].id, s[i].look, o->part[s[j].part].id, s[j].look,
                                       "xyz"[a], p, 0.5f * (fmaxf(s[i].lo[0], s[j].lo[0]) + fminf(s[i].hi[0], s[j].hi[0])), 0.5f * (fmaxf(s[i].lo[1], s[j].lo[1]) + fminf(s[i].hi[1], s[j].hi[1])),
                                       0.5f * (fmaxf(s[i].lo[2], s[j].lo[2]) + fminf(s[i].hi[2], s[j].hi[2])));
            }
        }
    return found;
}

/* Does each rail of light reach the wall it stands before (the light table's cells: src/office/floor_light.c), in its middle and near its ends? And is there no
 * slit between two walls over the ledge? */
static bool rails_ok(const ChangeFloor *f, const OfficeBuild *o, const uint32_t *recs, char *why, int whySize) {
    const int nx = (int)recs[12];
    for (int i = 0; i < o->nlight; ++i) {
        const OfficeLight *l = &o->light[i];
        if (l->kind != OL_COVE_UP) continue;
        for (int e = -1; e <= 1; ++e) {
            const float u = 0.45f * l->len * (float)e, x = l->p[0] + l->along[0] * u - l->out[0] * 0.25f, z = l->p[2] + l->along[1] * u - l->out[1] * 0.25f;
            const int c = (int)(z / 2.5f) * nx + (int)(x / 2.5f);
            const uint32_t w = recs[recs[14] * 4u + (uint32_t)c];
            bool lit = false;
            for (uint32_t k = 0; k < (w & 4095u) && !lit; ++k) lit = (recs[((w >> 12) + k) * 4u + 3u] & 7u) == OL_COVE_UP;
            if (!lit) { snprintf(why, (size_t)whySize, "the wall at (%.2f, %.2f) isn't lit by the rail before it", x, z); return false; }
        }
    }
    ChangeBox b[256];
    const int n = change_boxes(f, 7.0f, b, 256);
    for (int i = 0; i < n; ++i)
        for (int j = 0; j < n; ++j) {
            if (b[i].low || b[j].low) continue;
            const ChangeRect *p = &b[i].r, *q = &b[j].r;
            const float gx = q->x0 - p->x1, gz = q->z0 - p->z1, ox = fminf(p->x1, q->x1) - fmaxf(p->x0, q->x0), oz = fminf(p->z1, q->z1) - fmaxf(p->z0, q->z0);
            const bool X = gx > 0.004f && gx < 0.3f && oz > 0.1f, Z = gz > 0.004f && gz < 0.3f && ox > 0.1f;
            if (!X && !Z) continue;
            const float x = X ? 0.5f * (q->x0 + p->x1) : 0.5f * (fmaxf(p->x0, q->x0) + fminf(p->x1, q->x1)), z = X ? 0.5f * (fmaxf(p->z0, q->z0) + fminf(p->z1, q->z1)) : 0.5f * (q->z0 + p->z1);
            bool in = false;
            for (int k = 0; k < n && !in; ++k) in = !b[k].low && x > b[k].r.x0 && x < b[k].r.x1 && z > b[k].r.z0 && z < b[k].r.z1;
            for (int k = 0; k < f->ncut && !in; ++k) in = f->cut[k].kind == CV_SHAFT && x > f->cut[k].r.x0 && x < f->cut[k].r.x1 && z > f->cut[k].r.z0 && z < f->cut[k].r.z1;
            if (!in) { snprintf(why, (size_t)whySize, "a slit over the ledge at (%.2f, %.2f)", x, z); return false; }
        }
    return true;
}

int change_mode(int argc, char **argv) {
    const double R = argc > 2 ? atof(argv[2]) : 1500.0, cx = argc > 4 ? atof(argv[3]) : 1139.3, cz = argc > 4 ? atof(argv[4]) : 262.0, T = 300.0;
    const char *out = argc > 5 ? argv[5] : NULL;
    const int named = argc > 6;
    PlanArea *pa = malloc(sizeof(PlanArea));
    Building *bl = malloc(sizeof(Building) * 256);
    BGraph *g = malloc(sizeof(BGraph));
    ChangeFloor *f = malloc(sizeof(ChangeFloor));
    int fails = 0, floors = 0, count[CP_COUNT] = { 0 }, wcIn = 0, upIn = 0, noStairs = 0, seats = 0, fewest = 999, most = 0, boxes = 0;
    double worst = 0.0, spent = 0.0;
    const int cell = named ? 900 : 300, cols = named ? 2 : 8, rows = named ? (argc - 5) / 2 : 14;
    Sheet s = { calloc((size_t)(cell * cols) * (size_t)(cell * rows), 3), cell * cols, cell * rows };
    int drawn = 0;
    OfficeBounds bounds;
    OfficeBuild build = { 0 };
    OfficeFloor *of = malloc(sizeof(OfficeFloor));
    PartSum sum = { 0 };
    int blocks = 0, lifts = 0, portals = 0;
    uint32_t *recs = malloc(sizeof(uint32_t) * 4 * 32768);
    const bool models = office_bounds_read(&bounds, model_get);
    if (!of || !recs) return 1;
    if (!models) printf("the office furniture's models aren't loaded: what the floors are built of goes unchecked\n");
    for (double x0 = floor((cx - R) / T) * T; x0 < cx + R; x0 += T)
        for (double z0 = floor((cz - R) / T) * T; z0 < cz + R; z0 += T) {
            plan_area(x0, z0, x0 + T, z0 + T, pa);
            for (int bi = 0; bi < pa->nblocks; ++bi) {
                const int n = city_block_buildings(&pa->blocks[bi], bl, 256);
                for (int i = 0; i < n; ++i) {
                    const Building *b = &bl[i];
                    if (b->ox < x0 || b->ox >= x0 + T || b->oz < z0 || b->oz >= z0 + T || hypot(b->ox - cx, b->oz - cz) > R) continue;
                    int sec[4], main_[IN_MAX_TOWER];
                    bgen_build(b, g, NULL);
                    if (!interior_sections(g, sec, 4)) continue;
                    const int nm = bgen_ground_cores(g, sec[0], main_, IN_MAX_TOWER);
                    for (int m = 0; m < nm; ++m) {
                        BLifts L;
                        ChangeSite site;
                        if (!bgen_lifts(g, b, sec[0], main_[m], 1, &L) || !bsec_change_site(g, &L, &site)) continue;
                        const char *what = NULL;
                        char why[160] = "";
                        const clock_t t0 = clock();
                        const bool ok = change_floor_plan(&site, bgen_bay_width(g->seed, g->fine), f, why, sizeof(why));
                        const double ms = 1000.0 * (double)(clock() - t0) / CLOCKS_PER_SEC;
                        spent += ms; worst = ms > worst ? ms : worst;
                        floors++;
                        if (!ok) what = "can't be planned";
                        else if (!change_floor_check(f, why, sizeof(why))) what = "isn't sound";
                        if (what) { fails++; printf("FAIL: %08x/%d at (%.1f, %.1f), %.1f x %.1f m, floor %d %s: %s\n", g->seed, main_[m], b->ox, b->oz, site.a, site.b, site.floor, what, why); }
                        for (int k = 0; k < f->npiece; ++k) count[f->piece[k].kind]++;
                        ChangeBox bx[256];
                        const int nb = change_boxes(f, 7.0f, bx, 256);
                        boxes = nb > boxes ? nb : boxes;
                        wcIn += f->wcInCore; upIn += f->stairsInCore; noStairs += f->stairs.x1 <= f->stairs.x0;
                        seats += f->seats; fewest = f->seats < fewest ? f->seats : fewest; most = f->seats > most ? f->seats : most;
                        if (ok && models) {   /* and built */
                            const OfficeShell shell = office_shell(g->seed, sec[0], floors % 3 == 0, floors % 8, g->fine, site.floor, 0, site.cut > 0.0f ? 8 : 4);
                            const clock_t t1 = clock();
                            change_build(f, NULL, g->floorH, true, &shell, &bounds, of, &build);
                            sum.ms += 1000.0 * (double)(clock() - t1) / CLOCKS_PER_SEC;
                            float portal[OFFICE_PORTALS][4][3];
                            const int np = office_portals(of, &shell, &build, portal), nf = fights(&build, why, sizeof(why));
                            blocks = of->nblock > blocks ? of->nblock : blocks; lifts = build.nlift > lifts ? build.nlift : lifts; portals = np > portals ? np : portals;
                            if (nf) { fails++; printf("FAIL: %08x/%d: %d pairs of parts would flicker: %s\n", g->seed, main_[m], nf, why); }
                            if (!floor_built_ok(of, &bounds, &build, recs, false, &sum, why, sizeof(why))) { fails++; printf("FAIL: %08x/%d as built: %s\n", g->seed, main_[m], why); }
                            else if (!rails_ok(f, &build, recs, why, sizeof(why))) { fails++; printf("FAIL: %08x/%d: %s\n", g->seed, main_[m], why); }
                        }
                        int want = !named;
                        for (int k = 6; k < argc; ++k) want |= strtoul(argv[k], NULL, 16) == g->seed;
                        if (!want || drawn >= cols * rows) continue;
                        const float k = ((float)cell - 20.0f) / maxf(maxf(site.a, site.b), named ? 1.0f : 24.0f);
                        draw(&s, 10 + cell * (drawn % cols), 10 + cell * (drawn / cols), k, f);
                        if (out) printf("  %2d,%d  %08x/%d at (%.1f, %.1f) %.1f x %.1f m floor %d: %d halls, %d pieces, %d seats, %d parts of walls\n", drawn / cols, drawn % cols, g->seed, main_[m], b->ox, b->oz, site.a, site.b, site.floor, site.nhall, f->npiece, f->seats, nb);
                        drawn++;
                    }
                }
            }
        }
    printf("%d floors to change lifts on within %.0f m of (%.1f, %.1f); planned in %.1f ms on average, %.1f at worst\n", floors, R, cx, cz, floors ? spent / floors : 0.0, worst);
    printf("  the lavatory in the core in %d, the stairs in %d (%d without any); seats %d to %d, %.0f on average; at most %d parts of walls\n", wcIn, upIn, noStairs, fewest, most, floors ? (double)seats / floors : 0.0, boxes);
    printf("  ");
    for (int k = 0; k < CP_COUNT; ++k) printf("%d %s%s", count[k], CHANGE_PIECES[k], k + 1 < CP_COUNT ? ", " : "\n");
    if (models && sum.floors)
        printf("  built of %ld parts on average, %d at most, with at most %d lights (%u records); %d solid blocks, %d lifts, %d stretches of window, %d light probes at most, %.2f m apart and %.2f up; %.1f ms\n", sum.parts / sum.floors, sum.most,
               sum.mostLights, sum.mostRecs, blocks, lifts, portals, sum.mostProbes, sum.probeStep, sum.probeUp, sum.ms / (double)sum.floors);
    if (out) { s.h = cell * ((drawn + cols - 1) / cols); if (s.h) stbi_write_png(out, s.w, s.h, 3, s.px, 3 * s.w); }
    office_build_free(&build); free(of); free(recs);
    free(pa); free(bl); free(g); free(f); free(s.px);
    if (fails) { printf("%d failure(s)\n", fails); return 1; }
    return 0;
}
