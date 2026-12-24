/* Whole office floors from tiles (src/office/floor_tiles.c, tile_rules.h; docs/explorable-interiors-target.md, "The
 * tiled floor"): see floor_lab.h. */
#include "floor_lab.h"
#include "floor_tiles.h"
#include "hash.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "stb_image_write.h"

static const char *const REJECT_NAMES[OT_REJECTS] = { "tiled", "neither a rectangle nor one with its corners cut alike", "too thin for a core", "cut too deep", "too long" };
static const char *const KIND_NAMES[4] = { "edge", "hall", "corner", "through" };
static const char *const SCHEME_NAMES[OT_CORE_SCHEMES] = { "in the middle", "off the middle", "off it both ways", "on a face, 4.5 m rings", "on a face, 6 m", "on a face, 8 m", "on a face, 8 m across",
                                                           "on a face, 8 m beside", "in a corner, 4.5 m rings", "in a corner, 6 m", "in a corner, 8 m", "in a corner, 8 and 4.5 m", "in a corner, 4.5 and 8 m" };

/* ---------------------------------------------------------------- drawing --- */

typedef struct Img { int w, h; uint8_t *p; } Img;

static void fill_px(Img *im, float x0, float y0, float x1, float y1, int r, int g, int b) {
    int i0 = (int)floorf(x0 + 0.5f), i1 = (int)floorf(x1 + 0.5f), j0 = (int)floorf(y0 + 0.5f), j1 = (int)floorf(y1 + 0.5f);
    if (i1 <= i0) i1 = i0 + 1;
    if (j1 <= j0) j1 = j0 + 1;
    for (int y = j0 < 0 ? 0 : j0; y < j1 && y < im->h; ++y)
        for (int x = i0 < 0 ? 0 : i0; x < i1 && x < im->w; ++x) {
            uint8_t *q = im->p + 3 * ((size_t)y * im->w + x);
            q[0] = (uint8_t)r; q[1] = (uint8_t)g; q[2] = (uint8_t)b;
        }
}

/* What a thing is drawn as: 0 nothing. */
static int look_of(const FloorItem *it, uint8_t c[3]) {
    static const uint8_t C[FI_COUNT][3] = {
        [FI_COLUMN] = { 205, 205, 205 }, [FI_CORE] = { 74, 66, 60 }, [FI_DOOR] = { 250, 180, 60 }, [FI_DESK] = { 150, 112, 70 }, [FI_PANEL] = { 215, 205, 180 },
        [FI_WALL] = { 140, 90, 52 }, [FI_ART] = { 240, 60, 90 }, [FI_FILING] = { 130, 142, 110 }, [FI_PRINTER] = { 90, 112, 90 }, [FI_PLANT] = { 62, 172, 74 },
        [FI_LIFT] = { 235, 235, 250 }, [FI_SOFA] = { 196, 120, 88 } };
    c[0] = C[it->kind][0]; c[1] = C[it->kind][1]; c[2] = C[it->kind][2];
    return c[0] || c[1] || c[2];
}

/* A floor, vertex 0 at the bottom left of (ox, oy)'s cell. */
static void draw_floor(Img *im, const OfficeFloor *f, float ox, float oy, float ppm) {
    static const uint8_t TINT[4][3] = { { 58, 62, 72 }, { 84, 74, 50 }, { 50, 70, 74 }, { 72, 58, 78 } };
#define X(v) (ox + (v) * ppm)
#define Y(v) (oy - (v) * ppm)
    for (float z = 0.0f; z < f->b; z += 1.0f / ppm)
        for (float x = 0.0f; x < f->a; x += 1.0f / ppm) {
            float cx = fminf(x, f->a - x), cz = fminf(z, f->b - z);
            if (cx + cz < f->cut) continue;
            for (int t = 0; t < f->ntile; ++t)
                if (office_owns(f, &f->tile[t], x, z)) {
                    const uint8_t *c = TINT[f->tile[t].t.kind];
                    int k = (t & 1) * 8;
                    fill_px(im, X(x), Y(z) - 1, X(x) + 1, Y(z), c[0] + k, c[1] + k, c[2] + k);
                    break;
                }
        }
    for (int i = 0; i < f->nblock; ++i) {
        const OfficeBlock *b = &f->block[i];
        fill_px(im, X(b->x0), Y(b->z1), X(b->x1), Y(b->z0), b->core ? 96 : 74, b->core ? 84 : 68, b->core ? 72 : 62);
    }
    int np;
    const OtPiece *pc = floor_tiles_pieces(&np);
    for (int pass = 0; pass < 2; ++pass)
        for (int t = 0; t < f->ntile; ++t) {
            const OfficeTile *T = &f->tile[t];
            const FloorPlan *P = floor_tiles_plan(pc[T->t.piece].module);
            float s;
            for (int i = 0; i < P->nsolid && !pass; ++i) {   /* rooms and lounges are drawn as what blocks the way */
                const FloorItem *it = &P->item[P->solid[i].item];
                if ((it->kind != FI_ROOM && it->kind != FI_LOUNGE) || !office_item_on(T, it, &s)) continue;
                FloorRect r = office_rect(T, P->solid[i].x0 + s, P->solid[i].z0, P->solid[i].x1 + s, P->solid[i].z1);
                if (it->kind == FI_ROOM) fill_px(im, X(r.x0), Y(r.z1), X(r.x1), Y(r.z0), 96, 176, 222);
                else fill_px(im, X(r.x0), Y(r.z1), X(r.x1), Y(r.z0), 196, 120, 88);
            }
            for (int i = 0; i < P->nitem; ++i) {
                const FloorItem *it = &P->item[i];
                uint8_t c[3];
                bool flat = it->kind == FI_DOOR || it->kind == FI_LIFT;
                if (flat != (pass == 1) || !look_of(it, c) || !office_item_on(T, it, &s)) continue;
                float g = flat ? 0.12f : 0.0f;
                FloorRect r = office_rect(T, it->x0 + s, it->z0 - g, it->x1 + s, it->z1 + g);
                float in = it->kind == FI_DESK && ppm > 12.0f ? 1.0f : 0.0f;
                fill_px(im, X(r.x0) + in, Y(r.z1) + in, X(r.x1) - in, Y(r.z0) - in, c[0], c[1], c[2]);
            }
        }
    /* the glass */
    float c = f->cut;
    fill_px(im, X(c), Y(0), X(f->a - c), Y(0) + 2, 120, 200, 255);
    fill_px(im, X(c), Y(f->b) - 2, X(f->a - c), Y(f->b), 120, 200, 255);
    fill_px(im, X(0) - 2, Y(f->b - c), X(0), Y(c), 120, 200, 255);
    fill_px(im, X(f->a), Y(f->b - c), X(f->a) + 2, Y(c), 120, 200, 255);
    for (float t = 0.0f; t < c; t += 0.5f / ppm)
        for (int k = 0; k < 4; ++k) {
            float x = k & 1 ? f->a - t : t, z = k & 2 ? f->b - (c - t) : c - t;
            fill_px(im, X(x) - 1, Y(z) - 1, X(x) + 1, Y(z) + 1, 120, 200, 255);
        }
#undef X
#undef Y
}

/* A rejected floor, 16 pixels to the metre, what can't be walked to in red. */
static void draw_bad(const char *outDir, const OfficeFloor *f, int id) {
    enum { P = 16 };
    Img im = { (int)(f->a * P) + 40, (int)(f->b * P) + 40, NULL };
    int nx = (int)floorf(f->a / 0.05f), nz = (int)floorf(f->b / 0.05f);
    uint8_t *mask = malloc((size_t)nx * nz);
    im.p = calloc((size_t)im.w * im.h, 3);
    if (im.p && mask) {
        office_validate(f, NULL, NULL, 0, mask);
        draw_floor(&im, f, 20.0f, (float)im.h - 20.0f, (float)P);
        for (int j = 0; j < nz; ++j)
            for (int i = 0; i < nx; ++i)
                if (mask[(size_t)j * nx + i] != 1 && !((i | j) & 1)) {
                    float x = 20.0f + ((float)i + 0.5f) * 0.05f * P, y = (float)im.h - 20.0f - ((float)j + 0.5f) * 0.05f * P;
                    fill_px(&im, x, y, x + 1, y + 1, 255, mask[(size_t)j * nx + i] ? 255 : 40, mask[(size_t)j * nx + i] ? 255 : 40);
                }
        char path[700];
        snprintf(path, sizeof(path), "%s/bad_%02d.png", outDir, id);
        stbi_write_png(path, im.w, im.h, 3, im.p, im.w * 3);
    }
    free(im.p); free(mask);
}

/* The same floor as SVG, metres, its tiles outlined and named: for reading, not for the thousand. */
static void svg_floor(const char *path, const OfficeFloor *f, const char *title) {
    FILE *o = fopen(path, "wb");
    if (!o) return;
    int np;
    const OtPiece *pc = floor_tiles_pieces(&np);
    fprintf(o, "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"-0.6 -0.6 %.2f %.2f\" class=\"floor\" role=\"img\" aria-label=\"%s\">\n", f->a + 1.2f, f->b + 1.2f, title);
#define R(CLS, Q) fprintf(o, "<rect class=\"%s\" x=\"%.2f\" y=\"%.2f\" width=\"%.2f\" height=\"%.2f\"/>\n", (CLS), (Q).x0, f->b - (Q).z1, (Q).x1 - (Q).x0, (Q).z1 - (Q).z0)
    float c = f->cut, a = f->a, b = f->b;
    fprintf(o, "<path class=\"plate\" d=\"M%.2f 0H%.2fL%.2f %.2fV%.2fL%.2f %.2fH%.2fL0 %.2fV%.2fZ\"/>\n", c, a - c, a, c, b - c, a - c, b, c, b - c, c);
    static const char *const CLS[4] = { "t-edge", "t-hall", "t-corner", "t-through" };
    for (int t = 0; t < f->ntile; ++t) {   /* the tiles' ground, a corner's two arms */
        const OfficeTile *T = &f->tile[t];
        float x0 = 1e9f, x1 = -1e9f, z0 = 1e9f, z1 = -1e9f;
        for (float z = 0.05f; z < b; z += 0.1f)
            for (float x = 0.05f; x < a; x += 0.1f)
                if (office_owns(f, T, x, z)) { x0 = fminf(x0, x - 0.05f); x1 = fmaxf(x1, x + 0.05f); z0 = fminf(z0, z - 0.05f); z1 = fmaxf(z1, z + 0.05f); }
        if (T->t.kind == OT_CORNER) {
            bool left = x0 < 0.2f, low = z0 < 0.2f;
            FloorRect p = { x0, low ? z0 : b - f->d[2], x1, low ? f->d[0] : z1, 0 }, q = { left ? x0 : a - f->d[1], z0, left ? f->d[3] : x1, z1, 0 };
            fprintf(o, "<g class=\"%s\" data-tile=\"%d\">", CLS[OT_CORNER], T->t.key);
            R("ground", p); R("ground", q);
            fprintf(o, "</g>\n");
        } else {
            FloorRect p = { x0, z0, x1, z1, 0 };
            fprintf(o, "<g class=\"%s\" data-tile=\"%d\">", CLS[T->t.kind], T->t.key);
            R("ground", p);
            fprintf(o, "</g>\n");
        }
    }
    for (int i = 0; i < f->nblock; ++i) {
        FloorRect r = { f->block[i].x0, f->block[i].z0, f->block[i].x1, f->block[i].z1, 0 };
        const bool shut = c > 0.0f && f->block[i].core && f->p.wall;   /* in a cut corner it ends at the cut */
        if (shut) fprintf(o, "<clipPath id=\"c%s%d\"><path d=\"M%.2f 0H%.2fL%.2f %.2fV%.2fL%.2f %.2fH%.2fL0 %.2fV%.2fZ\"/></clipPath><g clip-path=\"url(#c%s%d)\">", title, f->floorIdx,
                          c, a - c, a, c, b - c, a - c, b, c, b - c, c, title, f->floorIdx);
        R(f->block[i].core ? "core" : "block", r);
        if (shut) fprintf(o, "</g>\n");
    }
    for (int t = 0; t < f->ntile; ++t) {
        const OfficeTile *T = &f->tile[t];
        const FloorPlan *P = floor_tiles_plan(pc[T->t.piece].module);
        float s;
        for (int i = 0; i < P->nsolid; ++i) {
            const FloorItem *it = &P->item[P->solid[i].item];
            if (it->kind != FI_LOUNGE || !office_item_on(T, it, &s)) continue;
            FloorRect r = office_rect(T, P->solid[i].x0 + s, P->solid[i].z0, P->solid[i].x1 + s, P->solid[i].z1);
            R("seat", r);
        }
        for (int i = 0; i < P->nitem; ++i) {
            static const char *const K[FI_COUNT] = { [FI_COLUMN] = "col", [FI_CORE] = "block", [FI_DOOR] = "door", [FI_PANEL] = "panel", [FI_WALL] = "wall", [FI_FILING] = "file",
                                                     [FI_PRINTER] = "file", [FI_LIFT] = "lift", [FI_SOFA] = "seat" };
            const FloorItem *it = &P->item[i];
            if (!office_item_on(T, it, &s)) continue;
            FloorRect r = office_rect(T, it->x0 + s, it->z0, it->x1 + s, it->z1);
            if (it->kind == FI_DESK) {   /* its top, and the chair */
                static const float DX[4] = { 0, 1, 0, -1 }, DZ[4] = { 1, 0, -1, 0 };
                float dx = DX[it->dir], dz = DZ[it->dir], hw = it->a * 0.5f - 0.03f, ox = it->ox + s, oz = it->oz;
                FloorRect top = office_rect(T, ox + dx * 0.05f - fabsf(dz) * hw, oz + dz * 0.05f - fabsf(dx) * hw, ox + dx * 0.8f + fabsf(dz) * hw, oz + dz * 0.8f + fabsf(dx) * hw);
                R("desk", top);
                float x, z;
                office_to_plate(T, ox + dx * 1.22f, oz + dz * 1.22f, &x, &z);
                fprintf(o, "<circle class=\"chair\" cx=\"%.2f\" cy=\"%.2f\" r=\"0.27\"/>\n", x, b - z);
            } else if (it->kind == FI_ROOM) {
                R("room", r);
                FloorTable tb = floor_room_table(it);
                FloorRect q = office_rect(T, tb.x0 + s, tb.z0, tb.x1 + s, tb.z1);
                R("table", q);
                FloorRect dr = office_rect(T, it->a + s - 0.5f, (it->dir == 0 ? it->z0 : it->z1) - 0.06f, it->a + s + 0.5f, (it->dir == 0 ? it->z0 : it->z1) + 0.06f);
                R("gap", dr);
            } else if (it->kind == FI_PLANT) {
                fprintf(o, "<circle class=\"plant\" cx=\"%.2f\" cy=\"%.2f\" r=\"0.3\"/>\n", (r.x0 + r.x1) * 0.5f, b - (r.z0 + r.z1) * 0.5f);
            } else if (K[it->kind]) {
                if (it->kind == FI_DOOR || it->kind == FI_LIFT) {
                    if (r.x1 - r.x0 < 0.01f) { r.x0 -= 0.1f; r.x1 += 0.1f; } else { r.z0 -= 0.1f; r.z1 += 0.1f; }
                }
                R(K[it->kind], r);
            }
        }
        float mx = 0.0f, mz = 0.0f;   /* its name, over its middle */
        if (T->t.kind == OT_CORNER) office_to_plate(T, P->W * 0.5f, (P->p.D - 0.5f) * 0.5f, &mx, &mz);
        else office_to_plate(T, pc[T->t.piece].x0 + pc[T->t.piece].w * 0.5f, T->t.kind == OT_THROUGH ? P->p.D * 0.5f : f->d[T->face] * 0.5f, &mx, &mz);
        fprintf(o, "<text class=\"name\" x=\"%.2f\" y=\"%.2f\">%s%s</text>\n", mx, b - mz, FLOOR_CATALOGUE[pc[T->t.piece].module].name, T->t.mirror ? " \xE2\x87\x84" : "");
    }
    fprintf(o, "<path class=\"glass\" d=\"M%.2f 0H%.2fL%.2f %.2fV%.2fL%.2f %.2fH%.2fL0 %.2fV%.2fZ\"/>\n", c, a - c, a, c, b - c, a - c, b, c, b - c, c);
    for (int face = 0; face < 4; ++face) {   /* the glass the core blacks out */
        if (!(f->p.wall >> face & 1)) continue;
        static const float E[4][2] = { { 1, 0 }, { 0, 1 }, { -1, 0 }, { 0, -1 } };
        const OtRun r = office_run(&f->p, face);
        const float len = face & 1 ? b : a, ox = face == 1 || face == 2 ? a : 0.0f, oz = face >= 2 ? b : 0.0f, u0 = fmaxf((float)r.from / 256.0f, c), u1 = fminf((float)r.to / 256.0f, len - c);
        fprintf(o, "<path class=\"black\" d=\"M%.2f %.2fL%.2f %.2f\"/>\n", ox + E[face][0] * u0, b - (oz + E[face][1] * u0), ox + E[face][0] * u1, b - (oz + E[face][1] * u1));
    }
    fprintf(o, "</svg>\n");
#undef R
    fclose(o);
}

/* --------------------------------------------------------------- the sweep --- */

/* A tile as a face shows it: which picture, and where on the facade. */
typedef struct Shown { int id; float u, y; } Shown;

static int by_float(const void *a, const void *b) { float x = *(const float *)a, y = *(const float *)b; return x < y ? -1 : x > y; }

/* Does this floor show impostors, by the share the shader draws? (city_tower_impostor_floor) */
static int shows(const LabPlate *L, int k) {
    const int every = 6 + 3 * L->plant;
    if (L->plant > 0 && k > 0 && k % every == every - 1) return 0;
    return hash_float(hash3i(L->seed ^ 0x1A7Eu, L->section, k, 0)) < 0.4f;
}

int floor_lab_run(const LabPlate *plate, int n, int each, const char *outDir, int svg) {
    enum { SHOWN = 4096, PPM = 7, CELLW = 58, PER = 10 };
    clock_t load0 = clock();
    if (!floor_tiles_load(NEONCITY_ASSETS)) return 1;
    printf("the modules planned and their table built in %.0f ms\n", 1000.0 * (double)(clock() - load0) / CLOCKS_PER_SEC);
    int schemes[OT_CORE_SCHEMES][3] = { { 0 } };   /* plates, floors, and the floors that are sound */
    int np, failures = 0, plates[OT_REJECTS] = { 0 }, lost[OT_REJECTS] = { 0 }, cls[OT_CLASSES] = { 0 }, valid[OV_COUNT] = { 0 }, floors = 0, open = 0, couldOpen = 0, shownBad = 0, kinds[4] = { 0 };
    const OtPiece *pc = floor_tiles_pieces(&np);
    int *used = calloc((size_t)np, sizeof(int));
    Shown *shown = malloc(sizeof(Shown) * SHOWN * 4);
    float *gaps = NULL;
    size_t ngap = 0, capGap = 0;
    double tiles = 0.0, desks = 0.0, area = 0.0, plate2 = 0.0, tBuild = 0.0, tCheck = 0.0, worst = 0.0;
    OfficeFloor *f = malloc(sizeof(OfficeFloor)), *g = malloc(sizeof(OfficeFloor));
    Img page = { (CELLW * PER) * PPM, (CELLW * PER) * PPM, NULL };
    int cell = 0, pages = 0, drawn = 0;
    if (!used || !shown || !f || !g) return 1;
    if (outDir) { page.p = malloc((size_t)page.w * page.h * 3); if (!page.p) return 1; memset(page.p, 14, (size_t)page.w * page.h * 3); }
    for (int i = 0; i < n; ++i) {
        const LabPlate *L = &plate[i];
        OfficePlace place;
        OtPlate p = office_plate(L->seed, L->section, L->x, L->z, L->n, L->core, &place);
        plates[p.reject]++;
        if (p.cls < 0) {
            for (int k = L->floor0; k < L->floor1; ++k) lost[p.reject] += shows(L, k);
            continue;
        }
        for (int c = 0; c < OT_CLASSES; ++c) {   /* the rings it needs baked */
            int has = 0;
            for (int g = 0; g < 4; ++g) has |= office_class(&p, g) == c;
            cls[c] += has;
        }
        schemes[p.core >> 2][0]++;
        couldOpen += p.tBays > 0;
        int nshown[4] = { 0 }, done = 0, first = -1;
        for (int k = L->floor0; k < L->floor1 && (each <= 0 || done < each); ++k) {
            if (!shows(L, k)) continue;
            char why[200] = "";
            int tag;
            clock_t t0 = clock();
            office_floor(&p, k, office_state(&p, k, 9227468u, 12582912u, 14596178u), f);
            clock_t t1 = clock();
            bool ok = office_validate(f, &tag, why, sizeof(why), NULL);
            clock_t t2 = clock();
            tBuild += (double)(t1 - t0) / CLOCKS_PER_SEC;
            tCheck += (double)(t2 - t1) / CLOCKS_PER_SEC;
            if ((double)(t2 - t0) / CLOCKS_PER_SEC > worst) worst = (double)(t2 - t0) / CLOCKS_PER_SEC;
            valid[tag]++;
            schemes[p.core >> 2][1]++;
            schemes[p.core >> 2][2] += ok;
            floors++;
            done++;
            if (first < 0) first = k;
            if (!ok && shownBad++ < 12)
                printf("  rejected: %s floor %d (%.1f x %.1f m, core %s %d, ring %.1f, cut %.1f%s): %s\n", L->name, k, f->a, f->b, SCHEME_NAMES[p.core >> 2], p.core & 3, f->d[(p.core + 2) & 3], f->cut, f->open ? ", open" : "", why);
            if (!ok && outDir && shownBad <= 12) draw_bad(outDir, f, shownBad);
            office_floor(&p, k, f->state, g);
            if (memcmp(f, g, sizeof(*f))) { printf("FAIL: %s floor %d differs when laid out again\n", L->name, k); failures++; }
            open += f->open;
            tiles += f->ntile;
            desks += office_desks(f);
            area += office_ring_area(f);
            plate2 += f->a * f->b - 2.0f * f->cut * f->cut;
            for (int t = 0; t < f->ntile; ++t) { used[f->tile[t].t.piece]++; kinds[f->tile[t].t.kind]++; }
            /* what each face shows, for how soon a picture comes again */
            for (int face = 0; face < 4; ++face) {
                int lenq = ((face & 1) ? p.b16 : p.a16) * 16;
                for (int uq = 8; uq < lenq && nshown[face] < SHOWN;) {
                    OtTile t = office_tile_at(&p, k, face, uq);
                    if (t.kind == OT_SOLID) { uq = (int)(t.hi * 256.0f) + 8; continue; }
                    Shown *s = &shown[face * SHOWN + nshown[face]++];
                    if (t.kind == OT_HALL) nshown[face]--;   /* the lifts are where they are on every floor */
                    s->id = t.piece * 16 + t.seen * 2 + t.mirror;
                    s->u = (t.lo + t.hi) * 0.5f;
                    s->y = (float)k * L->floorH;
                    uq = (int)(t.hi * 256.0f) + 8;
                }
            }
        }
        for (int face = 0; face < 4; ++face)
            for (int a = 0; a < nshown[face]; ++a) {
                const Shown *s = &shown[face * SHOWN + a];
                float best = 1e9f;
                for (int b = 0; b < nshown[face]; ++b) {
                    const Shown *q = &shown[face * SHOWN + b];
                    if (b != a && q->id == s->id) best = fminf(best, hypotf(q->u - s->u, q->y - s->y));
                }
                if (ngap == capGap) {
                    capGap = capGap ? capGap * 2 : 4096;
                    float *more = realloc(gaps, capGap * sizeof(float));
                    if (!more) return 1;
                    gaps = more;
                }
                gaps[ngap++] = best;
            }
        if (outDir && first >= 0) {
            office_floor(&p, first, LIGHTS_AFTER_HOURS, f);
            char path[700];
            if (drawn < svg)
                for (int q = 0, k = first; q < 3 && k < L->floor1; ++k) {   /* three floors of it, one open if any is */
                    office_floor(&p, k, LIGHTS_AFTER_HOURS, g);
                    if (q == 2 && p.tBays && !g->open) continue;
                    snprintf(path, sizeof(path), "%s/%s_f%d.svg", outDir, L->name, k);
                    svg_floor(path, g, L->name);
                    q++;
                }
            drawn++;
            if (f->a < (float)CELLW - 2.0f && f->b < (float)CELLW - 2.0f) {
                draw_floor(&page, f, (float)((cell % PER) * CELLW + 1) * PPM, (float)((cell / PER + 1) * CELLW - 1) * PPM, (float)PPM);
                cell++;
            }
            if (cell == PER * PER) {
                snprintf(path, sizeof(path), "%s/floors_%02d.png", outDir, pages++);
                stbi_write_png(path, page.w, page.h, 3, page.p, page.w * 3);
                memset(page.p, 14, (size_t)page.w * page.h * 3);
                cell = 0;
            }
        }
    }
    if (outDir && cell) {
        char path[700];
        snprintf(path, sizeof(path), "%s/floors_%02d.png", outDir, pages++);
        stbi_write_png(path, page.w, ((cell + PER - 1) / PER) * CELLW * PPM, 3, page.p, page.w * 3);
    }
    int bad = floors - valid[OV_OK], nf = floors ? floors : 1;
    printf("%d plates:", n);
    printf(" %d tiled", plates[0]);
    for (int r = 1; r < OT_REJECTS; ++r) if (plates[r]) printf("; %d %s (%d floors left as they are)", plates[r], REJECT_NAMES[r], lost[r]);
    printf("\n  with rings of 4.5, 6 and 8 m: %d, %d, %d; %d have a stretch some floors open\n", cls[0], cls[1], cls[2], couldOpen);
    for (int q = 0; q < OT_CORE_SCHEMES; ++q)
        if (schemes[q][0]) printf("  the core %-26s %4d plates, %5d floors, %d unsound\n", SCHEME_NAMES[q], schemes[q][0], schemes[q][1], schemes[q][1] - schemes[q][2]);
    printf("%d floors: %d valid (%.2f%%)", floors, valid[OV_OK], 100.0 * valid[OV_OK] / nf);
    for (int t = 1; t < OV_COUNT; ++t) if (valid[t]) printf("; %s %d", OFFICE_VALID_NAMES[t], valid[t]);
    printf("; %d open from glass to glass\n", open);
    printf("  per floor: %.1f tiles (", tiles / nf);
    for (int k = 0; k < 4; ++k) printf("%s%.1f %s", k ? ", " : "", (double)kinds[k] / nf, KIND_NAMES[k]);
    printf("), %.0f desks, %.1f m2 of ring a desk; the core %.0f%% of the plate\n", desks / nf, desks > 0.0 ? area / desks : 0.0, plate2 > 0.0 ? 100.0 * (1.0 - area / plate2) : 0.0);
    printf("  laid out in %.3f ms, checked in %.1f ms on average, %.0f ms at worst\n", 1000.0 * tBuild / nf, 1000.0 * tCheck / nf, 1000.0 * worst);
    if (ngap) {
        qsort(gaps, ngap, sizeof(float), by_float);
        size_t near = 0, never = 0;
        for (size_t i = 0; i < ngap; ++i) { near += gaps[i] < 8.0f; never += gaps[i] > 1e8f; }
        printf("  the same picture again on a face:");
        if (gaps[ngap / 10] < 1e8f) printf(" a tenth within %.1f m,", gaps[ngap / 10]);
        if (gaps[ngap / 2] < 1e8f) printf(" half within %.1f m,", gaps[ngap / 2]);
        printf(" %.0f%% within 8 m, %.0f%% nowhere else on it\n", 100.0 * near / ngap, 100.0 * never / ngap);
    }
    for (int i = floor_tiles_slots()[OT_SLOT_THROUGH * 2]; i < np && outDir; ++i)
        printf("  through: %-18s from %4.1f m, %4.1f wide: stretches of %.1f to %.1f m on plates %.1f to %.1f m deep; on %d floors\n", FLOOR_CATALOGUE[pc[i].module].name, pc[i].x0, pc[i].w,
               pc[i].wide0 / 16.0f, pc[i].wide1 / 16.0f, pc[i].deep0 / 16.0f, pc[i].deep1 / 16.0f, used[i]);
    for (int i = 0; i < np; ++i) if (!used[i]) printf("  note: %s (from %.1f m, %.1f wide) is on none of these floors\n", FLOOR_CATALOGUE[pc[i].module].name, pc[i].x0, pc[i].w);
    if (bad * 200 > floors) { printf("FAIL: more than 0.5%% of the floors are invalid\n"); failures++; }
    if (valid[OV_OWNER] || valid[OV_FACES]) { printf("FAIL: a floor's faces disagree\n"); failures++; }
    free(used); free(shown); free(gaps); free(f); free(g); free(page.p);
    return failures;
}

int floor_lab_plan(const LabPlate *L, int k, const char *path) {
    static const char *const SEEN[3] = { "", ", from its other side", ", from its far side" };
    if (!floor_tiles_load(NEONCITY_ASSETS)) return 0;
    OfficePlace place;
    OtPlate p = office_plate(L->seed, L->section, L->x, L->z, L->n, L->core, &place);
    if (p.cls < 0) { printf("no tiles: %s\n", REJECT_NAMES[p.reject]); return 0; }
    OfficeFloor *f = malloc(sizeof(OfficeFloor));
    if (!f) return 0;
    office_floor(&p, k, office_state(&p, k, 9227468u, 12582912u, 14596178u), f);
    char why[200] = "sound";
    int tag, np;
    office_validate(f, &tag, why, sizeof(why), NULL);
    const OtPiece *pc = floor_tiles_pieces(&np);
    printf("floor %d: %.2f x %.2f m, corners cut %.2f, core %s (%d), rings %.1f %.1f %.1f %.1f m, core %.1f x %.1f m, %d tiles, %d desks%s: %s\n", k, f->a, f->b, f->cut,
           SCHEME_NAMES[p.core >> 2], p.core, f->d[0], f->d[1], f->d[2], f->d[3],
           f->block[f->nblock > 1 && !f->block[0].core].x1 - f->block[f->nblock > 1 && !f->block[0].core].x0,
           f->block[f->nblock > 1 && !f->block[0].core].z1 - f->block[f->nblock > 1 && !f->block[0].core].z0, f->ntile, office_desks(f), f->open ? ", open from glass to glass" : "", why);
    for (int face = 0; face < 4; ++face) {
        int lenq = ((face & 1) ? p.b16 : p.a16) * 16;
        printf("  face %d (the outline's %d):", face, (place.face0 + face * (L->n / 4)) % L->n);
        for (int uq = 8; uq < lenq;) {
            OtTile t = office_tile_at(&p, k, face, uq);
            if (t.kind == OT_SOLID) printf(" [%.2f-%.2f the core]", t.lo, t.hi);
            else printf(" [%.2f-%.2f %s%s%s, tile %d]", t.lo, t.hi, FLOOR_CATALOGUE[pc[t.piece].module].name, t.mirror ? " mirrored" : "", SEEN[t.seen], t.key);
            uq = (int)(t.hi * 256.0f) + 8;
        }
        printf("\n");
    }
    if (path) { char title[80]; snprintf(title, sizeof(title), "%s_floor_%d", L->name, k); svg_floor(path, f, title); }
    free(f);
    return 1;
}
