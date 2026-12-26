/* interior_lab office [layouts] [out_dir]: the generated office floors behind the interior
 * impostors (src/office/floor_gen.c, docs/interior-impostors.md, section 17). Plans every
 * module of the catalogue and a sweep of random inputs: each must pass validation, plan the same
 * twice and be different from the rest of the catalogue. Given out_dir, draws the catalogue's plans,
 * glass at the bottom: zones, solids, what can be walked to, and the lights on in each state. */
#include "floor_gen.h"
#include "floor_lab.h"
#include "floor_plate.h"
#include "plant.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "stb_image_write.h"

#define PPM 20.0f   /* pixels a metre */

typedef struct Img { int w, h; uint8_t *p; } Img;

static void rect(Img *im, float x0, float y0, float x1, float y1, int r, int g, int b) {
    int i0 = (int)floorf(x0), i1 = (int)ceilf(x1), j0 = (int)floorf(y0), j1 = (int)ceilf(y1);
    for (int y = j0 < 0 ? 0 : j0; y < j1 && y < im->h; ++y)
        for (int x = i0 < 0 ? 0 : i0; x < i1 && x < im->w; ++x) {
            uint8_t *q = im->p + 3 * ((size_t)y * im->w + x);
            q[0] = (uint8_t)r; q[1] = (uint8_t)g; q[2] = (uint8_t)b;
        }
}

static void draw_plan(const FloorPlan *P, int state, const char *path) {
    static const uint8_t ZC[FZ_COUNT][3] = { { 66, 72, 88 }, { 70, 92, 104 }, { 96, 72, 60 }, { 72, 78, 64 } };
    int nx = (int)floorf(P->xMax / 0.1f), nz = (int)floorf(P->zMax / 0.1f);
    uint8_t *mask = malloc((size_t)nx * nz);
    if (!mask) return;
    char why[200];
    floor_validate(P, why, sizeof(why), mask);
    Img im;
    im.w = (int)(P->xMax * PPM) + 40; im.h = (int)(fmaxf(P->p.D, P->zMax) * PPM) + 40;
    im.p = malloc((size_t)im.w * im.h * 3);
    if (!im.p) { free(mask); return; }
    memset(im.p, 18, (size_t)im.w * im.h * 3);
    float ox = 20.0f, oy = (float)im.h - 20.0f;
#define X(v) (ox + (v) * PPM)
#define Y(v) (oy - (v) * PPM)
    /* the floor: what can be walked to is lighter; the rest of the plan's area dark */
    rect(&im, X(0), Y(P->zMax), X(P->xMax), Y(0), 30, 30, 34);
    for (int j = 0; j < nz; ++j)
        for (int i = 0; i < nx; ++i)
            if (mask[(size_t)j * nx + i] == 2) rect(&im, X(i * 0.1f), Y((j + 1) * 0.1f), X((i + 1) * 0.1f), Y(j * 0.1f), 52, 52, 58);
    for (int z = 0; z < P->nzone; ++z) {
        const FloorZone *Zn = &P->zone[z];
        const uint8_t *c = ZC[Zn->kind];
        float x0 = X(Zn->x0), y0 = Y(Zn->z1), x1 = X(Zn->x1), y1 = Y(Zn->z0);
        rect(&im, x0, y0, x1, y0 + 1, c[0] * 2, c[1] * 2, c[2] * 2);
        rect(&im, x0, y1 - 1, x1, y1, c[0] * 2, c[1] * 2, c[2] * 2);
        rect(&im, x0, y0, x0 + 1, y1, c[0] * 2, c[1] * 2, c[2] * 2);
        rect(&im, x1 - 1, y0, x1, y1, c[0] * 2, c[1] * 2, c[2] * 2);
    }
    for (int i = 0; i < P->nitem; ++i) {
        const FloorItem *it = &P->item[i];
        int r = 120, g = 120, b = 120;
        switch (it->kind) {
        case FI_COLUMN:  r = 200; g = 200; b = 200; break;
        case FI_CORE:    r = 90; g = 80; b = 70; break;
        case FI_DOOR:    r = 250; g = 180; b = 60; break;
        case FI_DESK:    r = 104; g = 84; b = 60; break;
        case FI_PANEL:   r = 180; g = 170; b = 150; break;
        case FI_LOUNGE:  r = 150; g = 90; b = 70; break;
        case FI_WALL:    r = 120; g = 80; b = 50; break;
        case FI_ART:     r = 240; g = 60; b = 90; break;
        case FI_FILING:  r = 130; g = 140; b = 110; break;
        case FI_PRINTER: r = 90; g = 110; b = 90; break;
        case FI_PLANT:   r = 60; g = 170; b = 70; break;
        case FI_SOFA:    r = 190; g = 130; b = 95; break;
        default: continue;   /* lights and rooms below */
        }
        float gr = it->kind == FI_DESK ? 1.0f : 0.0f;
        rect(&im, X(it->x0) + gr, Y(it->z1) + gr, X(it->x1) - gr, Y(it->z0) - gr, r, g, b);
    }
    for (int i = 0; i < P->nsolid; ++i) {   /* the rooms' walls and tables, the lounges' furniture */
        const FloorRect *s = &P->solid[i];
        int kind = P->item[s->item].kind;
        if (kind == FI_ROOM) rect(&im, X(s->x0), Y(s->z1), X(s->x1), Y(s->z0), 90, 170, 220);
        if (kind == FI_LOUNGE) rect(&im, X(s->x0), Y(s->z1), X(s->x1), Y(s->z0), 190, 130, 95);
    }
    for (int i = 0; i < P->nitem; ++i) {   /* doors, and the lifts' */
        const FloorItem *it = &P->item[i];
        if (it->kind == FI_DOOR) rect(&im, X(it->x0), Y(it->z0) - 2, X(it->x1), Y(it->z0) + 2, 250, 180, 60);
        if (it->kind == FI_LIFT) rect(&im, X(it->x0), Y(it->z0) - 3, X(it->x1), Y(it->z0) + 3, 220, 220, 235);
    }
    /* the fittings on in this state, sized by their lumens */
    for (int i = 0; i < P->nlight; ++i) {
        const FloorLight *l = &P->light[i];
        if (!(l->bits & (1u << state))) continue;
        float rd = 1.0f + sqrtf(l->lumens) * 0.05f;
        rect(&im, X(l->x) - rd, Y(l->z) - rd, X(l->x) + rd, Y(l->z) + rd, 255, 210, 90);
    }
    for (int i = 0; i < P->nitem; ++i) {
        const FloorItem *it = &P->item[i];
        if (it->kind != FI_DESK || !((it->bit[0] | it->bit[1]) & (1u << state))) continue;
        rect(&im, X(it->ox) - 2, Y(it->oz) - 2, X(it->ox) + 2, Y(it->oz) + 2, 110, 190, 255);
    }
    /* the glass */
    rect(&im, X(0), Y(0), X(P->xMax), Y(0) + 3, 120, 200, 255);
    if (P->p.core != FLOOR_CORE_BACK) rect(&im, X(0), Y(P->p.D) - 3, X(P->xMax), Y(P->p.D), 120, 200, 255);
    if (P->p.corner) rect(&im, X(0) - 3, Y(P->zMax), X(0), Y(0), 120, 200, 255);
    /* a tile's seam */
    if (!P->p.corner) for (int y = 0; y < im.h; y += 8) { rect(&im, X(0), (float)y, X(0) + 1, (float)y + 3, 255, 90, 90); rect(&im, X(P->W) - 1, (float)y, X(P->W), (float)y + 3, 255, 90, 90); }
#undef X
#undef Y
    stbi_write_png(path, im.w, im.h, 3, im.p, im.w * 3);
    free(im.p);
    free(mask);
}

static uint32_t next_u(uint32_t *s) { *s ^= *s << 13; *s ^= *s >> 17; *s ^= *s << 5; return *s; }

int office_mode(int argc, char **argv) {
    int layouts = argc > 2 ? atoi(argv[2]) : 400;
    const char *outDir = argc > 3 ? argv[3] : NULL;
    FloorPlan *P = malloc(sizeof(FloorPlan)), *Q = malloc(sizeof(FloorPlan));
    if (!P || !Q) return 1;
    int failures = 0, firsts = 0, passed = 0, attempts[9] = { 0 }, kinds[FI_COUNT] = { 0 }, zones[FZ_COUNT] = { 0 };
    if (!floor_catalogue_load(NEONCITY_ASSETS)) return 1;
    uint64_t *hashes = malloc(sizeof(uint64_t) * (size_t)FLOOR_CATALOGUE_COUNT);
    if (!hashes) return 1;

    for (int i = 0; i < FLOOR_CATALOGUE_COUNT; ++i) {
        const FloorEntry *e = &FLOOR_CATALOGUE[i];
        bool ok = floor_plan(&e->p, P);
        if (!ok) { printf("FAIL: catalogue module %s: %s\n", e->name, P->why); failures++; continue; }
        floor_plan(&e->p, Q);
        uint64_t h = floor_hash(P);
        if (h != floor_hash(Q) || P->nsolid != Q->nsolid) { printf("FAIL: %s differs when replanned\n", e->name); failures++; }
        hashes[i] = h;
        for (int k = 0; k < i; ++k) if (hashes[k] == h) { printf("FAIL: %s has the same layout as %s\n", e->name, FLOOR_CATALOGUE[k].name); failures++; }
        int nz[FZ_COUNT] = { 0 }, nk[FI_COUNT] = { 0 };
        for (int z = 0; z < P->nzone; ++z) nz[P->zone[z].kind]++;
        for (int k = 0; k < P->nitem; ++k) nk[P->item[k].kind]++;
        float lit[LIGHTS_COUNT] = { 0 };
        for (int s = 0; s < LIGHTS_COUNT; ++s) {
            for (int z = 0; z < P->nzone; ++z) lit[s] += floor_lux(P, s, (P->zone[z].x0 + P->zone[z].x1) * 0.5f, (P->zone[z].z0 + P->zone[z].z1) * 0.5f);
            lit[s] /= (float)(P->nzone ? P->nzone : 1);
        }
        printf("%-18s %4.1f x %4.1f m, %d attempt(s): %2d desks, %d rooms, %d lounges, %2d zones (work %d, store %d), %d plants, %d columns; zones' mean lux %3.0f/%3.0f/%3.0f/%3.0f\n",
               e->name, P->W, e->p.D, P->attempts, nk[FI_DESK], nk[FI_ROOM], nk[FI_LOUNGE], P->nzone, nz[FZ_WORK], nz[FZ_STORE], nk[FI_PLANT], nk[FI_COLUMN], lit[0], lit[1], lit[2], lit[3]);
        if (outDir) {
            char path[600];
            static const char *const ST[LIGHTS_COUNT] = { "after_hours", "late_shift", "cleaners", "screens" };
            snprintf(path, sizeof(path), "%s/plan_%s.png", outDir, e->name);
            draw_plan(P, e->state, path);
            for (int s = 0; s < LIGHTS_COUNT; ++s) {
                snprintf(path, sizeof(path), "%s/state_%s_%s.png", outDir, e->name, ST[s]);
                if (i == 6) draw_plan(P, s, path);   /* one module's four states */
            }
        }
    }

    /* the sweep: the inputs a catalogue could ask for */
    uint32_t r = 0xC0FFEE11u;
    double worst = 0.0, total = 0.0;
    int bad = 0, shown = 0;
    for (int n = 0; n < layouts; ++n) {
        FloorParams p;
        memset(&p, 0, sizeof(p));
        static const float BW[4] = { 2.7f, 3.0f, 3.3f, 3.6f }, HS[4] = { 3.6f, 3.8f, 4.0f, 4.2f };
        p.bays = 3 + (int)(next_u(&r) % 3u);
        p.bayW = BW[next_u(&r) % 4u];
        p.H = HS[next_u(&r) % 4u];
        p.style = (int)(next_u(&r) % FS_COUNT);
        p.corner = next_u(&r) % 8u == 0u;
        p.core = p.corner ? FLOOR_CORE_BACK : (int)(next_u(&r) % 3u);
        p.D = 8.0f + (float)(next_u(&r) % 25u);
        if (p.core == FLOOR_CORE_CENTRE && p.D < 20.0f) p.D = 20.0f + p.D * 0.5f;
        p.seed = next_u(&r);
        clock_t t0 = clock();
        bool ok = floor_plan(&p, P);
        double dt = (double)(clock() - t0) / CLOCKS_PER_SEC;
        total += dt;
        if (dt > worst) worst = dt;
        if (!ok) {
            bad++;
            if (shown++ < 12) printf("  rejected: %d x %.1f m, %.0f deep, H %.1f, core %s, corner %d, %s, seed %u: %s\n", p.bays, p.bayW, p.D, p.H, FLOOR_CORE_NAMES[p.core], p.corner, FLOOR_STYLE_NAMES[p.style], p.seed, P->why);
            continue;
        }
        passed++;
        firsts += P->attempts == 1;
        attempts[P->attempts]++;
        for (int k = 0; k < P->nitem; ++k) kinds[P->item[k].kind]++;
        for (int z = 0; z < P->nzone; ++z) zones[P->zone[z].kind]++;
        uint64_t h = floor_hash(P);
        floor_plan(&p, Q);
        if (h != floor_hash(Q)) { printf("FAIL: seed %u differs when replanned\n", p.seed); failures++; }
    }
    /* and the ring's tiles: every depth, size and style, corners cut or not */
    int tiles = layouts, tileBad = 0, tileFirst = 0;
    for (int n = 0; n < tiles; ++n) {
        static const float DS[3] = { 5.0f, 6.5f, 8.5f }, CUT[3] = { 3.1f, 3.9f, 5.6f };
        static const int ST[4] = { FS_OPEN, FS_LANES, FS_COLLAB, FS_EXEC };
        FloorParams p;
        memset(&p, 0, sizeof(p));
        int c = (int)(next_u(&r) % 3u);
        p.D = DS[c];
        p.bayW = c == 2 ? 3.625f : 3.125f;
        p.H = 3.9f;
        p.core = FLOOR_CORE_BACK;
        p.tile = 1 + (int)(next_u(&r) % 3u);
        p.corner = p.tile == FT_CORNER;
        p.bays = p.corner ? 1 : 1 + (int)(next_u(&r) % (p.tile == FT_HALL ? 2u : 3u));
        p.style = p.tile == FT_HALL ? FS_EXEC : ST[next_u(&r) % 4u];
        if (p.corner && (p.style == FS_OPEN || p.style == FS_EXEC) && next_u(&r) % 2u) p.cut = CUT[c];
        p.seed = next_u(&r);
        if (!floor_plan(&p, P)) {
            if (tileBad++ < 12) printf("  rejected: %s tile, %d bays, %.1f deep, cut %.1f, %s, seed %u: %s\n", FLOOR_TILE_NAMES[p.tile], p.bays, p.D, p.cut, FLOOR_STYLE_NAMES[p.style], p.seed, P->why);
            continue;
        }
        tileFirst += P->attempts == 1;
        uint64_t h = floor_hash(P);
        floor_plan(&p, Q);
        if (h != floor_hash(Q)) { printf("FAIL: tile seed %u differs when replanned\n", p.seed); failures++; }
    }
    if (tiles) printf("ring tiles: %d of %d passed, %.1f%% first attempt\n", tiles - tileBad, tiles, 100.0 * tileFirst / tiles);
    if (tileBad * 100 > tiles) { printf("FAIL: more than 1%% of the tiles found no valid layout\n"); failures++; }

    if (layouts) {
        printf("sweep: %d of %d passed (%.1f%%), %.1f%% first attempt; attempts:", passed, layouts, 100.0 * passed / layouts, passed ? 100.0 * firsts / passed : 0.0);
        for (int a = 1; a <= 8; ++a) printf(" %d:%d", a, attempts[a]);
        printf("\n  per layout: %.1f desks, %.1f rooms, %.1f lounges, %.1f plants, %.1f filing runs; zones %.1f work, %.1f room, %.1f lounge, %.1f store\n",
               (double)kinds[FI_DESK] / (passed ? passed : 1), (double)kinds[FI_ROOM] / (passed ? passed : 1), (double)kinds[FI_LOUNGE] / (passed ? passed : 1),
               (double)kinds[FI_PLANT] / (passed ? passed : 1), (double)kinds[FI_FILING] / (passed ? passed : 1),
               (double)zones[FZ_WORK] / (passed ? passed : 1), (double)zones[FZ_ROOM] / (passed ? passed : 1), (double)zones[FZ_LOUNGE] / (passed ? passed : 1), (double)zones[FZ_STORE] / (passed ? passed : 1));
        printf("  time: average %.1f ms, worst %.1f ms\n", 1000.0 * total / layouts, 1000.0 * worst);
        if (bad * 100 > layouts) { printf("FAIL: more than 1%% of the inputs found no valid layout\n"); failures++; }
    }
    free(P); free(Q); free(hashes);
    if (failures) { printf("%d failure(s)\n", failures); return 1; }
    printf("every office floor valid and repeatable\n");
    return 0;
}

/* interior_lab floors [plates] [floors each] [out_dir] [svgs]: whole floors assembled from the catalogue's modules as
 * tiles (src/office/floor_tiles.c), over made-up plates: rectangles 9 to 34 m deep and up to 52 m long, three in ten
 * with their corners cut, half with the core in the middle and half anywhere else it fits. The city's own towers: city_test --floors. */
int floors_mode(int argc, char **argv) {
    int n = argc > 2 ? atoi(argv[2]) : 1000, each = argc > 3 ? atoi(argv[3]) : 4;
    LabPlate *L = calloc((size_t)(n > 0 ? n : 1), sizeof(LabPlate));
    if (!L) return 1;
    uint32_t r = 0x7E11A5EDu;
    for (int i = 0; i < n; ++i) {
        LabPlate *p = &L[i];
        float w = 9.0f + (float)(next_u(&r) % 2500u) * 0.01f, l = w + (float)(next_u(&r) % 1800u) * 0.01f, cut = 0.0f, yaw = (float)(next_u(&r) % 628u) * 0.01f;
        if (next_u(&r) % 2u) { float t = w; w = l; l = t; }
        if (next_u(&r) % 10u < 3u) cut = fminf(w, l) * (0.10f + (float)(next_u(&r) % 900u) * 0.0001f);
        p->seed = next_u(&r);
        p->section = (int)(next_u(&r) % 5u);
        p->floor0 = 3; p->floor1 = 43; p->floorH = 3.7f;
        snprintf(p->name, sizeof(p->name), "plate%d", i);
        const int first = (int)(next_u(&r) % (OFFICE_CORE_SCHEMES * 4u)), off = next_u(&r) % 2u;
        /* round it with the inside on the generator's side: face 0 along +x, then towards -z */
        float px[8], pz[8];
        if (cut > 0.0f) {
            p->n = 8;
            const float qx[8] = { cut, w - cut, w, w, w - cut, cut, 0, 0 }, qz[8] = { 0, 0, -cut, -(l - cut), -l, -l, -(l - cut), -cut };
            memcpy(px, qx, sizeof(px)); memcpy(pz, qz, sizeof(pz));
        } else {
            p->n = 4;
            const float qx[4] = { 0, w, w, 0 }, qz[4] = { 0, 0, -l, -l };
            memcpy(px, qx, sizeof(qx)); memcpy(pz, qz, sizeof(qz));
        }
        int start = (int)(next_u(&r) % (uint32_t)p->n);
        for (int k = 0; k < p->n; ++k) {
            float x = px[(k + start) % p->n], z = pz[(k + start) % p->n];
            p->x[k] = cosf(yaw) * x - sinf(yaw) * z; p->z[k] = sinf(yaw) * x + cosf(yaw) * z;
        }
        /* its core: the first place from a random one on that leaves it a size a core has, as the city's (building_core.c) */
        OfficeRect o;
        int q[4];
        if (!office_rect_outline(p->x, p->z, p->n, &o)) continue;
        const int c16 = o.diag ? office_cut16(o.diag) : 0, a16 = o.own[0] + 2 * c16, b16 = o.own[1] + 2 * c16;
        if (!off && office_core_rect(a16, b16, c16, 0, q, NULL)) continue;
        for (int t = 0; t < OFFICE_CORE_SCHEMES * 4; ++t) {
            const int core = (first + t) % (OFFICE_CORE_SCHEMES * 4);
            if (core < 4 || !office_core_rect(a16, b16, c16, core, q, NULL)) continue;
            const float share = (float)(q[2] - q[0]) * (float)(q[3] - q[1]) / ((float)a16 * (float)b16);
            if (share < 0.05f || share > 0.36f) continue;
            p->core = core;
            break;
        }
    }
    int failures = floor_lab_run(L, n, each, argc > 4 ? argv[4] : NULL, argc > 5 ? atoi(argv[5]) : 0);
    free(L);
    failures += floor_lab_shapes(n / 10, each, argc > 4 ? argv[4] : NULL);
    if (failures) { printf("%d failure(s)\n", failures); return 1; }
    printf("every tiled floor sound\n");
    return 0;
}
