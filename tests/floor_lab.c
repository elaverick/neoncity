/* Whole office floors from tiles (src/office/floor_tiles.c, tile_rules.h; docs/explorable-interiors-target.md, "The
 * tiled floor"): see floor_lab.h. */
#include "floor_lab.h"
#include "floor_plate.h"
#include "floor_tiles.h"
#include "floor_build.h"
#include "floor_probes.h"
#include "lift_shape.h"
#include "pmodel.h"
#include "plant.h"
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
static const char *const SHALLOW_NAMES[4] = { "in the middle, 3.5 m rings", "on a face, 3.5 m rings", "in a corner, 3.5 m rings", "across, a 3.5 m ring" };
static const char *scheme_name(int core) { return core >> 2 < OT_CORE_SCHEMES ? SCHEME_NAMES[core >> 2] : SHALLOW_NAMES[(core >> 2) - OT_CORE_SCHEMES]; }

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
            if (cx + cz < f->cut || (f->p.round_ && office_drum_clear(f, x, z) < 0.0f)) continue;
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
    /* the glass, or in brown the wall another part of the building is behind */
    float c = f->cut;
    if (f->p.round_) {
        for (float z = 0.0f; z < f->b; z += 0.5f / ppm)
            for (float x = 0.0f; x < f->a; x += 0.5f / ppm) { const float d = office_drum_clear(f, x, z); if (d >= 0.0f && d < 1.5f / ppm) fill_px(im, X(x), Y(z), X(x) + 1, Y(z) + 1, 120, 200, 255); }
        return;
    }
    if (f->p.party || f->p.pf >= 0) {
        for (int face = 0; face < 4; ++face) {
            const float len = face & 1 ? f->b : f->a;
            for (float u = 0.0f; u < len; u += 0.5f / ppm) {
                const float x = face == 0 ? u : face == 2 ? len - u : face == 1 ? f->a : 0.0f, z = face == 1 ? u : face == 3 ? len - u : face == 2 ? f->b : 0.0f;
                const bool w = office_party_at(&f->p, face, u);
                fill_px(im, X(x) - 1, Y(z) - 1, X(x) + 1, Y(z) + 1, w ? 200 : 120, w ? 90 : 200, w ? 40 : 255);
            }
        }
        return;
    }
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

/* --------------------------------------------------------------- the parts --- */

static int by_id(const void *a, const void *b) { uint32_t x = ((const OfficePart *)a)->id, y = ((const OfficePart *)b)->id; return x < y ? -1 : x > y; }

/* Can a walker (32 cm to a side) get from the lifts to every place the plans say must be reached, past what stands there itself
 * rather than past the plans' boxes? */
static bool walk_ok(const OfficeFloor *f, const OfficeBuild *o, char *why, int whySize) {
    const float C = 0.1f, r = 0.32f;
    const int nx = (int)(f->a / C), nz = (int)(f->b / C);
    uint8_t *c = calloc((size_t)nx * nz, 1);
    int *stack = malloc(sizeof(int) * (size_t)nx * nz), sp = 0;
    bool ok = c && stack;
    for (int j = 0; ok && j < nz; ++j)
        for (int i = 0; i < nx; ++i) {
            const float x = ((float)i + 0.5f) * C, z = ((float)j + 0.5f) * C, cx = fminf(x, f->a - x), cz = fminf(z, f->b - z);
            c[(size_t)j * nx + i] = cx < r || cz < r || (f->cut > 0.0f && cx + cz < f->cut + r * 1.41421356f);
        }
    for (int k = 0; ok && k < o->nsolid; ++k) {
        const OfficeSolid *s = &o->solid[k];
        const float R = hypotf(s->hx, s->hz) + r;
        for (int j = (int)fmaxf((s->z - R) / C, 0.0f); j < nz && (float)j * C < s->z + R; ++j)
            for (int i = (int)fmaxf((s->x - R) / C, 0.0f); i < nx && (float)i * C < s->x + R; ++i) {
                const float dx = ((float)i + 0.5f) * C - s->x, dz = ((float)j + 0.5f) * C - s->z;
                const float u = fmaxf(fabsf(s->c * dx + s->s * dz) - s->hx, 0.0f), v = fmaxf(fabsf(-s->s * dx + s->c * dz) - s->hz, 0.0f);
                if (u * u + v * v < r * r) c[(size_t)j * nx + i] = 1;
            }
    }
    const int s0 = ok ? (int)(f->hallZ / C) * nx + (int)(f->hallX / C) : 0;
    if (ok && c[s0]) { snprintf(why, (size_t)whySize, "nowhere to stand outside the lifts"); ok = false; }
    if (ok) { stack[sp++] = s0; c[s0] = 2; }
    while (sp) {
        const int q = stack[--sp], i = q % nx, j = q / nx, nb[4] = { i > 0 ? q - 1 : -1, i < nx - 1 ? q + 1 : -1, j > 0 ? q - nx : -1, j < nz - 1 ? q + nx : -1 };
        for (int k = 0; k < 4; ++k) if (nb[k] >= 0 && !c[nb[k]]) { c[nb[k]] = 2; stack[sp++] = nb[k]; }
    }
    int np;
    const OtPiece *pc = floor_tiles_pieces(&np);
    for (int t = 0; t < f->ntile && ok; ++t) {
        const OfficeTile *T = &f->tile[t];
        const OtPiece *q = &pc[T->t.piece];
        const FloorPlan *P = floor_tiles_plan(q->module);
        for (int i = 0; i < P->nreach && ok; ++i) {
            float mx = P->reach[i].x, mz = P->reach[i].z, x, z;
            if (P->p.corner) { if (mx > P->W || mz > P->p.D - 0.5f) continue; }
            else { mx -= P->W * floorf((mx - q->x0) / P->W); if (mx > q->x0 + q->w) continue; }
            office_to_plate(T, mx, mz, &x, &z);
            bool near = false;
            for (int j = (int)(z / C) - 5; j <= (int)(z / C) + 5 && !near; ++j)
                for (int k = (int)(x / C) - 5; k <= (int)(x / C) + 5 && !near; ++k) near = k >= 0 && j >= 0 && k < nx && j < nz && c[(size_t)j * nx + k] == 2;
            if (!near) { snprintf(why, (size_t)whySize, "no way from the lifts to (%.1f, %.1f) in tile %d (%s)", x, z, t, FLOOR_CATALOGUE[q->module].name); ok = false; }
        }
    }
    free(c); free(stack);
    return ok;
}

/* The floors' plants (PLANT_OFFICE_SEED), as the game draws them, and whether floor_plant_reach covers them. */
static PlantMesh g_plants[PS_COUNT];
int floor_lab_plants(void) {
    int bad = 0;
    for (int s = 0; s < PS_COUNT; ++s) {
        PlantParams p;
        plant_defaults(&p, s, PLANT_OFFICE_SEED(s));
        p.height = FLOOR_PLANT_H; p.quality = PQ_MEDIUM; p.floorDepth = PLANT_OFFICE_DEPTH;
        if (!plant_build(&p, &g_plants[s])) { printf("FAIL: the office's plant %d doesn't grow\n", s); bad++; continue; }
        float over = 0.0f, top = 0.0f;
        for (uint32_t i = 0; i < g_plants[s].count; ++i) {
            const float *v = g_plants[s].v[i].p, r = hypotf(v[0], v[2]);
            if (r > 0.2f) over = fmaxf(over, r - floor_plant_reach(s, FLOOR_PLANT_H, v[1]));
            top = fmaxf(top, v[1]);
        }
        if (over > 0.0f || top > floor_plant_top(s, FLOOR_PLANT_H)) { printf("FAIL: the office's plant %d reaches %.3f m further than floor_plant_reach says, its top %.3f of %.3f\n", s, over, top, floor_plant_top(s, FLOOR_PLANT_H)); bad++; }
    }
    return bad;
}

/* Does a leaf of any plant on the floor go through anything there: the glass, the core, a box, a pane, or a piece of furniture's box? */
static bool leaves_ok(const OfficeFloor *f, const OfficeBuild *o, const OfficeBounds *g, long *leaves, char *why, int whySize) {
    for (int i = 0; i < o->npart; ++i) {
        const OfficePart *p = &o->part[i];
        if (p->module < PMK_O_PLANT || p->module >= PMK_O_PLANT + PS_COUNT) continue;
        const PlantMesh *m = &g_plants[p->module - PMK_O_PLANT];
        for (int k = 0; k < o->npart; ++k) {
            const OfficePart *q = &o->part[k];
            float mn[3] = { -0.5f, -0.5f, -0.5f }, mx[3] = { 0.5f, 0.5f, 0.5f };
            if (q->module >= PMK_O_CHAIR && q->module < PMK_O_CHAIR + OP_COUNT) { memcpy(mn, g->mn[q->module - PMK_O_CHAIR], sizeof(mn)); memcpy(mx, g->mx[q->module - PMK_O_CHAIR], sizeof(mx)); }
            else if (q->module == PMK_O_TROFFER) { mn[0] = mn[2] = -0.6f; mx[0] = mx[2] = 0.6f; mn[1] = 0.0f; mx[1] = 0.08f; }
            else if (q->module == PMK_O_PENDANT) { mn[0] = -0.8f; mx[0] = 0.8f; mn[2] = -0.06f; mx[2] = 0.06f; mn[1] = 0.0f; mx[1] = 0.05f; }
            else if (q->module == PMK_O_SOFA) { memcpy(mn, g->sofa[0], sizeof(mn)); memcpy(mx, g->sofa[1], sizeof(mx)); }
            else if (q->module != PMK_O_BOX && q->module != PMK_O_PANE) continue;
            if (q->module == PMK_O_BOX && (q->part == OFFICE_PLAIN_POT || q->part == OFFICE_PLAIN_SOIL || q->part == OFFICE_PLAIN_FLOOR || q->part == OFFICE_PLAIN_CARPET)) continue;
            if (q->module == PMK_O_PANE) { mn[2] = -0.005f; mx[2] = 0.005f; }
            const float dx = q->xf[3] - p->xf[3], dz = q->xf[11] - p->xf[11], r = 1.5f + 0.5f * (hypotf(q->xf[0], q->xf[8]) * (mx[0] - mn[0]) + hypotf(q->xf[2], q->xf[10]) * (mx[2] - mn[2]));
            if (dx * dx + dz * dz > r * r) continue;
            const float det = q->xf[0] * q->xf[10] - q->xf[2] * q->xf[8];
            for (uint32_t v = 0; v < m->count; ++v) {
                const float *a = m->v[v].p, x = p->xf[0] * a[0] + p->xf[2] * a[2] + dx * -1.0f, z = p->xf[8] * a[0] + p->xf[10] * a[2] - dz, y = p->xf[5] * a[1] + p->xf[7] - q->xf[7];
                const float lx = (q->xf[10] * x - q->xf[2] * z) / det, lz = (q->xf[0] * z - q->xf[8] * x) / det, ly = y / q->xf[5];
                if (a[1] < 0.02f || lx < mn[0] || lx > mx[0] || ly < mn[1] || ly > mx[1] || lz < mn[2] || lz > mx[2]) continue;
                snprintf(why, (size_t)whySize, "plant %d at (%.2f, %.2f) goes through PMK_O_CHAIR + %d (finish %d) at (%.2f, %.2f), %.2f m up", p->module - PMK_O_PLANT, p->xf[3], p->xf[11], q->module - PMK_O_CHAIR, q->part, q->xf[3], q->xf[11], y + q->xf[7]);
                return false;
            }
        }
        for (uint32_t v = 0; v < m->count; ++v) {
            const float *a = m->v[v].p, x = p->xf[0] * a[0] + p->xf[2] * a[2] + p->xf[3], z = p->xf[8] * a[0] + p->xf[10] * a[2] + p->xf[11], cx = fminf(x, f->a - x), cz = fminf(z, f->b - z);
            if (cx > 0.05f && cz > 0.05f && (f->cut <= 0.0f || cx + cz > f->cut + 0.07f)) continue;
            snprintf(why, (size_t)whySize, "plant %d at (%.2f, %.2f) goes through the glass", p->module - PMK_O_PLANT, p->xf[3], p->xf[11]);
            return false;
        }
        *leaves += 1;
    }
    return true;
}

/* A floor as the game builds it: every part a kit module, on the plate and between its slabs, with an id no other has and a tag;
 * what has text the right way round in the world, whichever way its tile lies; its lights within their table; and, now and then,
 * walked round. */
/* EI5a: nothing of a floor stands where a lift's car does, or in the way out of its doors but their leaves. */
static bool shafts_ok(const OfficeBuild *o, PartSum *sum, char *why, int whySize) {
    int open = 0;
    for (int k = 0; k < o->nlift; ++k) {
        const OfficeLift *l = &o->lift[k];
        sum->lifts++;
        if (!l->open) continue;
        open++;
        for (int i = 0; i < o->npart; ++i) {
            const OfficePart *p = &o->part[i];
            if (p->leaf) continue;
            const float dx = p->xf[3] - l->x, dz = p->xf[11] - l->z, u = dx * l->ux + dz * l->uz, v = dx * l->vx + dz * l->vz;
            float hu = 0.0f, hv = 0.0f, hy = 0.0f;
            if (p->module == PMK_O_BOX || p->module == PMK_O_GLOW) {   /* (of the rest, their middles) */
                hu = 0.5f * (fabsf(p->xf[0] * l->ux + p->xf[8] * l->uz) + fabsf(p->xf[2] * l->ux + p->xf[10] * l->uz));
                hv = 0.5f * (fabsf(p->xf[0] * l->vx + p->xf[8] * l->vz) + fabsf(p->xf[2] * l->vx + p->xf[10] * l->vz));
                hy = 0.5f * fabsf(p->xf[5]);
            }
            if (p->xf[7] + hy < 0.02f || p->xf[7] - hy > LIFT_DOOR_H - 0.02f) continue;
            const bool car = fabsf(u) - hu < LIFT_CAR_HALF && v + hv > LIFT_CAR_V0 && v - hv < LIFT_CAR_V1;
            const bool way = fabsf(u) - hu < LIFT_DOOR_HALF - 0.02f && v + hv > -0.6f && v - hv <= LIFT_CAR_V0;
            if (car || way) {
                snprintf(why, (size_t)whySize, "part %d (PMK_O_CHAIR + %d) stands %s of lift %d, at u %.2f v %.2f y %.2f", i, p->module - PMK_O_CHAIR, car ? "in the car" : "in the doorway", k, u, v, p->xf[7]);
                return false;
            }
        }
    }
    sum->openLifts += open;
    sum->shut += o->nlift > 0 && !open;
    return true;
}

/* EI7a: the floor's light probes (src/office/floor_probes.c): near enough together, none in the core or out of the glass, and one at least of the
 * four columns round any place on the floor there to light it. */
static bool probes_ok(const OfficeFloor *f, const OfficeBuild *o, PartSum *sum, char *why, int whySize) {
    static uint8_t off[PROBES_FLOOR];
    ProbeGrid g;
    const int on = probe_floor(f, o->top, &g, off);
    if (!on) { snprintf(why, (size_t)whySize, "its %d light probes are more than %d", g.count, PROBES_FLOOR); return false; }
    for (int i = 0; i < g.count; ++i) {
        float p[3];
        probe_at(&g, i, p);
        bool bad = p[1] <= 0.0f || p[1] >= o->top || p[0] <= 0.0f || p[0] >= f->a || p[2] <= 0.0f || p[2] >= f->b;
        for (int k = 0; k < f->nblock && !bad; ++k) bad = (f->block[k].top <= 0.0f || p[1] < f->block[k].top) && p[0] > f->block[k].x0 && p[0] < f->block[k].x1 && p[2] > f->block[k].z0 && p[2] < f->block[k].z1;
        if (bad && !off[i]) { snprintf(why, (size_t)whySize, "a light probe stands in a wall at (%.2f, %.2f, %.2f)", p[0], p[1], p[2]); return false; }
    }
    for (float z = 0.02f; z < f->b; z += 0.25f)
        for (float x = 0.02f; x < f->a; x += 0.25f) {
            bool solid = f->cut > 0.0f && fminf(x, f->a - x) + fminf(z, f->b - z) < f->cut + 0.05f;
            for (int k = 0; k < f->nblock && !solid; ++k) solid = x > f->block[k].x0 - PROBE_WALL && x < f->block[k].x1 + PROBE_WALL && z > f->block[k].z0 - PROBE_WALL && z < f->block[k].z1 + PROBE_WALL;
            if (solid) continue;
            const int i = (int)floorf(x / g.step[0] - 0.5f), k = (int)floorf(z / g.step[2] - 0.5f);
            int lit = 0;
            for (int c = 0; c < 4; ++c) {
                const int a = i + (c & 1), b = k + (c >> 1);
                if (a >= 0 && b >= 0 && a < g.n[0] && b < g.n[2]) lit += !off[a + g.n[0] * g.n[1] * b];
            }
            if (!lit) { snprintf(why, (size_t)whySize, "no light probe by (%.2f, %.2f)", x, z); return false; }
        }
    sum->probes += on; sum->probesOff += g.count - on;
    if (g.count > sum->mostProbes) sum->mostProbes = g.count;
    sum->probeStep = fmaxf(sum->probeStep, fmaxf(g.step[0], g.step[2])); sum->probeUp = fmaxf(sum->probeUp, g.step[1]);
    return true;
}

static bool parts_ok(const OfficeFloor *f, float floorH, const OfficeBounds *g, OfficeBuild *o, uint32_t *recs, bool walk, PartSum *sum, char *why, int whySize) {
    const clock_t t0 = clock();
    const OfficeFinish finish = { sum->floors & 1, sum->floors >> 1 & 1 };   /* each way by turns */
    const OfficeShell shell = office_shell(0x9E3779B1u * (uint32_t)(sum->floors + 1), 0, sum->floors % 3 == 2, sum->floors % 8, sum->floors % 5 == 4, f->floorIdx, 0, f->cut > 0.0f ? 8 : 4);
    office_build(f, floorH, true, finish, &shell, g, o);
    sum->ms += 1000.0 * (double)(clock() - t0) / CLOCKS_PER_SEC;
    return floor_built_ok(f, g, o, recs, walk, sum, why, whySize);
}

bool floor_built_ok(const OfficeFloor *f, const OfficeBounds *g, OfficeBuild *o, uint32_t *recs, bool walk, PartSum *sum, char *why, int whySize) {
    enum { RECS = 32768 };   /* src/render/chunks.h OFFICE_LIGHT_RECS */
#define BAD(...) do { snprintf(why, (size_t)whySize, __VA_ARGS__); return false; } while (0)
    const clock_t t0 = clock();
    const OfficeStand at = { 3.0f, 170.0f, 90.0f, 1.0f, 0.0f, 0.0f, -1.0f };
    const uint32_t nrec = office_light_table(f, o, &at, 1.0f, 7u, 0, recs, RECS);
    sum->ms += 1000.0 * (double)(clock() - t0) / CLOCKS_PER_SEC;
    if (!nrec) BAD("its %d lights overrun their table", o->nlight);
    for (int i = 0; i < o->npart; ++i) {
        const OfficePart *p = &o->part[i];
        const float x = p->xf[3], y = p->xf[7], z = p->xf[11], det = p->xf[0] * p->xf[10] - p->xf[2] * p->xf[8];
        const float cx = fminf(x, f->a - x), cz = fminf(z, f->b - z);
        if (p->module < PMK_O_CHAIR || p->module >= PMK_COUNT || p->use > OU_USE || p->laid > OK_PRINT) BAD("part %d is no module of the kit's, or has no tag", i);
        if (!isfinite(x + y + z + det) || fabsf(det) < 1e-9f) BAD("part %d (PMK_O_CHAIR + %d) is flat", i, p->module - PMK_O_CHAIR);
        if (cx < -0.01f || cz < -0.01f || (f->cut > 0.0f && cx + cz < f->cut - 0.05f && p->module != PMK_O_WEDGE)) BAD("part %d (PMK_O_CHAIR + %d) is outside the glass at (%.2f, %.2f)", i, p->module - PMK_O_CHAIR, x, z);
        if (p->module == PMK_O_BOX || p->module == PMK_O_GLOW || p->module == PMK_O_PANE)   /* and all of a box */
            for (int c = 0; c < 4; ++c) {
                const float u = c & 1 ? 0.5f : -0.5f, v = p->module == PMK_O_PANE ? 0.0f : c & 2 ? 0.5f : -0.5f, bx = x + p->xf[0] * u + p->xf[2] * v, bz = z + p->xf[8] * u + p->xf[10] * v;
                const float ex = fminf(bx, f->a - bx), ez = fminf(bz, f->b - bz);
                if (ex < -0.02f || ez < -0.02f || (f->cut > 0.0f && ex + ez < f->cut - 0.02f)) BAD("part %d (a box of finish %d, %.2f x %.2f x %.2f m) pokes out of the glass at (%.2f, %.2f)", i, p->part, fabsf(p->xf[0]) + fabsf(p->xf[2]), p->xf[5], fabsf(p->xf[8]) + fabsf(p->xf[10]), bx, bz);
            }
        if (y < -0.31f || y > o->ceil + 0.2f) BAD("part %d (PMK_O_CHAIR + %d) is at %.2f m, the ceiling at %.2f", i, p->module - PMK_O_CHAIR, y, o->ceil);
        if (p->laid == OK_PRINT && det > 0.0f) BAD("part %d (PMK_O_CHAIR + %d) has its print the wrong way round", i, p->module - PMK_O_CHAIR);
        sum->use += p->use; sum->print += p->laid == OK_PRINT; sum->mirrored += det > 0.0f;
    }
    if (!shafts_ok(o, sum, why, whySize) || !probes_ok(f, o, sum, why, whySize)) return false;
    if (walk) { sum->walked++; if (!walk_ok(f, o, why, whySize) || !leaves_ok(f, o, g, &sum->plants, why, whySize)) return false; }
    for (int i = 0; i < o->npart; ++i) {   /* the same for ever, but where a floor is meant to change */
        const OfficePart *p = &o->part[i];
        uint32_t w[15];
        memcpy(w, p->xf, sizeof(p->xf));
        w[12] = (uint32_t)p->module | (uint32_t)p->part << 16 | (uint32_t)p->lit << 24;
        w[13] = (uint32_t)p->laid | (uint32_t)p->use << 8 | (uint32_t)p->film << 16 | (uint32_t)p->leaf << 24;
        w[14] = p->id;
        for (int k = 0; k < 15; ++k) sum->digest = (sum->digest ^ w[k]) * 16777619u;
    }
    qsort(o->part, (size_t)o->npart, sizeof(OfficePart), by_id);
    for (int i = 1; i < o->npart; ++i) if (o->part[i].id == o->part[i - 1].id) BAD("two parts are both %08x (PMK_O_CHAIR + %d)", o->part[i].id, o->part[i].module - PMK_O_CHAIR);
    sum->floors++; sum->parts += o->npart; sum->lights += o->nlight; sum->solids += o->nsolid;
    if (o->npart > sum->most) sum->most = o->npart;
    if (o->nlight > sum->mostLights) sum->mostLights = o->nlight;
    if (nrec > sum->mostRecs) sum->mostRecs = nrec;
    return true;
#undef BAD
}

/* --------------------------------------------------------------- the sweep --- */

/* A tile as a face shows it: which picture, and where on the facade. */
typedef struct Shown { int id; float u, y; } Shown;

static int by_float(const void *a, const void *b) { float x = *(const float *)a, y = *(const float *)b; return x < y ? -1 : x > y; }

/* Does this floor show impostors, by the share the shader draws? (city_tower_impostor_floor) */
static int shows(const LabPlate *L, int k) {
    const int every = 6 + 3 * L->plant;
    if ((L->plant > 0 && k > 0 && k % every == every - 1) || (L->change && k >= L->change - 1 && k < L->change + CHANGE_STOREYS)) return 0;
    return hash_float(hash3i(L->seed ^ 0x1A7Eu, L->section, k, 0)) < 0.4f;
}

/* ------------------------------------------------------- from every side --- */

/* The same tiles in the same places, whichever way a floor is looked into (explorable interiors EI1d). For places all over a
 * floor, a ray comes in at each from outside every face and every corner of its plate, by whichever facade stands there, which
 * knows only what its own vertices carry (office_site). It is walked from tile to tile as the facade shader walks it
 * (shaders/city/impostors.glsl: tilesTrace, whose steps these are; interior_bake --test holds the shader's tile_rules.h to the CPU's), and
 * must come to the tile that owns the place (office_owns), at the place in its module where the explorable floor stands it. */
#define SEE_TILES 8   /* = TILE_MAX */
#define SEE_OFF   0.15f   /* what its place may be out by (m): a facade carries its plate to 1/16 m, and its cut corners' too */
#define SEE_EDGE  0.15f    /* ... and so within this of two tiles' border either will do */
#define SEE_LEAST 10.0f    /* how far in (m) it must get in that many */
enum { SEE_REACHED, SEE_WALL, SEE_FAR };   /* SEE_FAR: it gave up after SEE_TILES */

static float rnd(uint32_t *r, float a, float b) { *r = *r * 1664525u + 1013904223u; return a + (b - a) * (float)(*r >> 8) / 16777216.0f; }

/* plateRay (impostor_pick.glsl): from u along a facade, running (dx, dz) along it and in, on the plate's face. */
static void plate_ray(const OtFace *f, float u, float dx, float dz, float q[2], float v[2]) {
    const float cut = (float)f->cut16 / 16.0f, S = 0.70710678f;
    if (f->round_) {
        const float h = (float)f->a16 / 32.0f, a = 6.2831853f / (float)f->round_ * (float)f->diag, along = u - (float)f->own16 / 32.0f, c = cosf(a), s = sinf(a);
        q[0] = h + s * h + c * along; q[1] = h - c * h + s * along;
        v[0] = c * dx - s * dz; v[1] = s * dx + c * dz;
    } else if (!f->diag) {
        q[0] = u + cut + (float)f->off16 / 16.0f; q[1] = 0.0f; v[0] = dx; v[1] = dz;
    } else {
        const float len = (float)(f->face & 1 ? f->b16 : f->a16) / 16.0f, at = fminf(u * S, cut);
        q[0] = len - cut + at; q[1] = at; v[0] = S * (dx - dz); v[1] = S * (dx + dz);
    }
}

/* Walks a ray to dist metres along it: the tile there and the place in its module. */
static int see(const OtPlate *p, int floorIdx, int face, const float q0[2], const float v0[2], float dist, OtTile *at, float m[2]) {
    float q[2] = { q0[0], q0[1] }, v[2] = { v0[0], v0[1] };
    const float cut = (float)p->cut16 / 16.0f;
    for (int i = 0; i < SEE_TILES; ++i) {
        const float len = (float)(face & 1 ? p->b16 : p->a16) / 16.0f, wide = (float)(face & 1 ? p->a16 : p->b16) / 16.0f, ring = (float)office_ring16(office_class(p, face)) / 16.0f;
        const OtTile t = office_tile_onward(p, floorIdx, face, q[0], v[0]);
        if (t.kind == OT_SOLID) return SEE_WALL;
        const bool corner = t.kind == OT_CORNER, atEnd = corner && t.lo > 0.0f, through = t.kind == OT_THROUGH;
        const int beside = (atEnd ? face + 1 : face + 3) & 3;
        float far_ = ring + 0.45f;
        if (corner) { const OtRun r = office_run(p, beside); far_ = atEnd ? (float)r.from / 256.0f : wide - (float)r.to / 256.0f; }
        if (through) far_ = wide;
        const float tu = v[0] > 1e-6f ? (t.hi - q[0]) / v[0] : v[0] < -1e-6f ? (t.lo - q[0]) / v[0] : 1e9f, tz = v[1] > 1e-6f ? (far_ - q[1]) / v[1] : v[1] < -1e-6f ? -q[1] / v[1] : 1e9f;
        float t1 = fmaxf(fminf(tu, tz), 0.0f);
        bool out = tz < tu ? v[1] < 0.0f || through : corner && (atEnd ? v[0] > 0.0f : v[0] < 0.0f);
        if (corner && cut > 0.0f) {
            const float s = (atEnd ? -v[0] : v[0]) + v[1], c = (cut - (atEnd ? len - q[0] : q[0]) - q[1]) / s;
            if (s < -1e-6f && c < t1) { t1 = fmaxf(c, 0.0f); out = true; }
        }
        if (dist <= t1) {
            const float u = q[0] + v[0] * dist, z = q[1] + v[1] * dist;
            m[0] = t.ox + t.xu * u + t.xz * z; m[1] = t.oz + t.zu * u + t.zz * z;
            *at = t;
            return SEE_REACHED;
        }
        dist -= t1;
        const float zOut = q[1] + v[1] * t1;
        if (out || (through && zOut > ring && zOut < wide - ring) || (corner && (p->wall >> (tz <= tu ? beside : face) & 1))) return SEE_WALL;
        q[0] += v[0] * t1; q[1] += v[1] * t1;
        const float x1 = q[0], z1 = q[1], vx = v[0], vz = v[1];
        if (corner && tz <= tu) {
            if (atEnd) { q[0] = z1; q[1] = len - x1; v[0] = vz; v[1] = -vx; face = (face + 1) & 3; }
            else { q[0] = wide - z1; q[1] = x1; v[0] = -vz; v[1] = vx; face = (face + 3) & 3; }
        } else if (through) {
            if (zOut > wide * 0.5f) { q[0] = len - x1; q[1] = wide - z1; v[0] = -vx; v[1] = -vz; face = (face + 2) & 3; }
        } else if (!corner && tz <= tu) return SEE_WALL;
    }
    return SEE_FAR;
}

/* Does the segment cross the block, r clear of its edges in (r < 0: out)? */
static bool crosses(const OfficeBlock *b, const float a[2], const float d[2], float len, float r) {
    float t0 = 0.0f, t1 = len;
    const float lo[2] = { b->x0 + r, b->z0 + r }, hi[2] = { b->x1 - r, b->z1 - r };
    for (int k = 0; k < 2; ++k) {
        if (fabsf(d[k]) < 1e-6f) { if (a[k] < lo[k] || a[k] > hi[k]) return false; continue; }
        const float s = (lo[k] - a[k]) / d[k], e = (hi[k] - a[k]) / d[k];
        t0 = fmaxf(t0, fminf(s, e)); t1 = fminf(t1, fmaxf(s, e));
    }
    return t0 < t1;
}

typedef struct SeeSum { long rays, seen, hidden, wall, far_, edge, floors; long side[8]; float off; } SeeSum;

static bool sides_ok(uint32_t seed, int section, const float *x, const float *z, int n, const float *hx, const float *hz, int nh, int core, const OfficeSection *S, const OfficeFloor *f, SeeSum *sum, char *why, int whySize) {
    const OfficePlace *P = &S->place;
    uint32_t r = seed ^ (uint32_t)f->floorIdx * 0x9E3779B1u;
    sum->floors++;
    for (int i = 0; i < 40; ++i) {
        const float px[2] = { rnd(&r, 0.1f, f->a - 0.1f), rnd(&r, 0.1f, f->b - 0.1f) };
        if (fminf(px[0], f->a - px[0]) + fminf(px[1], f->b - px[1]) < f->cut + 0.15f || (f->p.round_ && office_drum_clear(f, px[0], px[1]) < 0.1f)) continue;   /* past a cut corner's glass */
        const OfficeTile *T = NULL;
        for (int t = 0; t < f->ntile && !T; ++t) if (office_owns(f, &f->tile[t], px[0], px[1])) T = &f->tile[t];
        bool in = false;
        for (int b = 0; b < f->nblock; ++b) in |= px[0] > f->block[b].x0 - 0.02f && px[0] < f->block[b].x1 + 0.02f && px[1] > f->block[b].z0 - 0.02f && px[1] < f->block[b].z1 + 0.02f;
        for (int e = 0; e < 8 && T && !in; ++e) {   /* from outside face e / 2, and the corner after it */
            const float a = ((float)e - 2.0f) * 0.78539816f + rnd(&r, -0.35f, 0.35f), d[2] = { cosf(a), sinf(a) };   /* out towards the eye */
            const float o[2] = { P->ox + P->ex * px[0] + P->nx * px[1], P->oz + P->ez * px[0] + P->nz * px[1] }, w[2] = { P->ex * d[0] + P->nx * d[1], P->ez * d[0] + P->nz * d[1] };
            /* the facade it comes in by: the first of the building's from there out */
            float best = 1e9f, u = 0.0f, ex = 0.0f, ez = 0.0f;
            int k = -1;
            for (int j = 0; j < n + nh; ++j) {
                const float *lx = j < n ? x : hx, *lz = j < n ? z : hz;
                const int c = j < n ? n : nh, i0 = j < n ? j : j - n, i1 = (i0 + 1) % c;
                const float vx = lx[i1] - lx[i0], vz = lz[i1] - lz[i0], det = w[0] * vz - w[1] * vx, ax = lx[i0] - o[0], az = lz[i0] - o[1];
                if (fabsf(det) < 1e-6f) continue;
                const float t = (ax * vz - az * vx) / det, s = (ax * w[1] - az * w[0]) / det;
                if (t < 0.0f || s < 0.0f || s > 1.0f || t >= best) continue;
                const float len = sqrtf(vx * vx + vz * vz);
                best = t; k = j; u = s * len; ex = vx / len; ez = vz / len;
            }
            if (k < 0) { snprintf(why, (size_t)whySize, "(%.2f, %.2f) is outside its building", px[0], px[1]); return false; }
            OfficeSite site;
            if (!office_site(x, z, n, hx, hz, nh, k, core, &site)) { snprintf(why, (size_t)whySize, "facade %d carries no plate", k); return false; }
            const OtFace face = office_site_face(site.code, site.extra, (int)site.w[0], (int)site.w[1], (int)site.w[2], n == 4, k, (int)(u * 256.0f));
            if (face.sub != S->f.sub) { sum->wall++; continue; }   /* it is behind another part of the building, and the wall between them */
            const OtPlate p = office_site_plan(seed, section, &face);
            if (p.cls != f->p.cls || p.a16 != f->p.a16 || p.b16 != f->p.b16 || p.core != f->p.core || p.rings != f->p.rings) { snprintf(why, (size_t)whySize, "facade %d plans another plate", k); return false; }
            /* in from there, along the facade and behind it (its inside is towards (ez, -ex)) */
            float q[2], v[2], m[2] = { 0, 0 };
            plate_ray(&face, u, -(w[0] * ex + w[1] * ez), -(w[0] * ez - w[1] * ex), q, v);
            OtTile t;
            memset(&t, 0, sizeof(t));
            const int got = see(&p, f->floorIdx, face.face, q, v, best, &t, m);
            bool hid = false, touch = false;
            for (int b = 0; b < f->nblock; ++b) { hid |= crosses(&f->block[b], px, d, best, 0.0f); touch |= crosses(&f->block[b], px, d, best, -0.06f); }
            sum->rays++;
            if (hid || touch) { sum->hidden += hid; continue; }   /* the core's wall is in the tiles' own bakes */
            if (got == SEE_FAR) {
                if (best < SEE_LEAST) { snprintf(why, (size_t)whySize, "from side %d by facade %d, the walk gives up %.1f m short of (%.2f, %.2f)", e, k, best, px[0], px[1]); return false; }
                sum->far_++;
                continue;
            }
            if (got == SEE_WALL) {
                snprintf(why, (size_t)whySize, "from side %d by facade %d, nothing stands before (%.2f, %.2f) of tile %d but the walk ends", e, k, px[0], px[1], T->t.key);
                return false;
            }
            float bx, bz;
            office_to_plate(T, m[0], m[1], &bx, &bz);
            const float off = hypotf(bx - px[0], bz - px[1]);
            if (t.key != T->t.key || t.piece != T->t.piece || off > SEE_OFF) {
                bool edge = false;   /* on the line between two, either will do */
                for (int c = 0; c < 8; ++c) edge |= !office_owns(f, T, px[0] + SEE_EDGE * cosf((float)c * 0.78539816f), px[1] + SEE_EDGE * sinf((float)c * 0.78539816f));
                if (edge) { sum->edge++; continue; }
                snprintf(why, (size_t)whySize, "from side %d by facade %d, (%.2f, %.2f) of tile %d is in tile %d, %.2f m off", e, k, px[0], px[1], T->t.key, t.key, off);
                return false;
            }
            sum->off = fmaxf(sum->off, off);
            sum->seen++;
            sum->side[e]++;
        }
    }
    return true;
}

static SeeSum gSee;   /* of all the floors looked at */
static void sides_say(const SeeSum *s) {
    printf("from every side: %ld floors, %ld rays in at %ld facades' own reckoning; %ld came to the same tile and place (%.1f mm apart at most; by side %ld %ld %ld %ld, by corner %ld %ld %ld %ld), %ld had the core before them, %ld a wall between two parts, %ld more than %d tiles away, %ld on a border\n",
           s->floors, s->rays, s->rays, s->seen, s->off * 1000.0f, s->side[0], s->side[2], s->side[4], s->side[6], s->side[1], s->side[3], s->side[5], s->side[7], s->hidden, s->wall, s->far_, SEE_TILES, s->edge);
}

static int lab_hall(const LabPlate *L, int k) {
    int i = 0;
    while (i + 1 < L->nbank && k >= L->bankLo[i + 1]) i++;
    return L->nbank ? L->hall[i] : 0;
}

static int lab_core(const LabPlate *L, int k) { return L->change && k >= L->change ? L->upper : L->core; }

int floor_lab_run(const LabPlate *plate, int n, int each, const char *outDir, int svg) {
    enum { SHOWN = 4096, PPM = 7, CELLW = 58, PER = 10 };
    clock_t load0 = clock();
    if (!floor_tiles_load(NEONCITY_ASSETS)) return 1;
    printf("the modules planned and their table built in %.0f ms\n", 1000.0 * (double)(clock() - load0) / CLOCKS_PER_SEC);
    int schemes[OT_CORE_SCHEMES][3] = { { 0 } };   /* plates, floors, and the floors that are sound */
    int np, failures = floor_lab_plants(), plates[OT_REJECTS] = { 0 }, lost[OT_REJECTS] = { 0 }, cls[OT_CLASSES] = { 0 }, valid[OV_COUNT] = { 0 }, floors = 0, open = 0, couldOpen = 0, shownBad = 0, kinds[4] = { 0 };
    const OtPiece *pc = floor_tiles_pieces(&np);
    int *used = calloc((size_t)np, sizeof(int));
    Shown *shown = malloc(sizeof(Shown) * SHOWN * 4);
    float *gaps = NULL;
    size_t ngap = 0, capGap = 0;
    double tiles = 0.0, desks = 0.0, area = 0.0, plate2 = 0.0, tBuild = 0.0, tCheck = 0.0, worst = 0.0;
    OfficeFloor *f = malloc(sizeof(OfficeFloor)), *g = malloc(sizeof(OfficeFloor));
    OfficeBounds bounds;
    OfficeBuild build = { 0 };
    PartSum sum = { 0 };
    int partsBad = 0, seeBad = 0;
    memset(&gSee, 0, sizeof(gSee));
    const bool models = office_bounds_read(&bounds, model_get);   /* the furniture's own sizes: in LFS */
    uint32_t *recs = malloc(sizeof(uint32_t) * 4 * 32768);
    if (!models) printf("the office furniture's models aren't loaded: its parts go unchecked\n");
    Img page = { (CELLW * PER) * PPM, (CELLW * PER) * PPM, NULL };
    int cell = 0, pages = 0, drawn = 0;
    if (!used || !shown || !f || !g || !recs) return 1;
    if (outDir) { page.p = malloc((size_t)page.w * page.h * 3); if (!page.p) return 1; memset(page.p, 14, (size_t)page.w * page.h * 3); }
    for (int i = 0; i < n; ++i) {
        const LabPlate *L = &plate[i];
        OfficePlace place;
        OtPlate p = office_plate(L->seed, L->section, L->x, L->z, L->n, L->core, lab_hall(L, L->floor0), &place);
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
            p = office_plate(L->seed, L->section, L->x, L->z, L->n, lab_core(L, k), lab_hall(L, k), &place);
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
            const int probesWere = sum.mostProbes;
            if (models && ok && !parts_ok(f, L->floorH, &bounds, &build, recs, floors % 10 == 1, &sum, why, sizeof(why)) && partsBad++ < 12)
                printf("FAIL: %s floor %d as the game builds it: %s\n", L->name, k, why);
            if (sum.mostProbes > probesWere) snprintf(sum.probesAt, sizeof(sum.probesAt), "%s floor %d at %.1f, %.1f", L->name, k, L->ox, L->oz);
            if (ok && done == 1) {   /* and the first of each plate's looked into from all round */
                OfficeSection S[OFFICE_MAX_PARTS];
                float apart;
                const int parts = office_parts(L->seed, L->section, L->x, L->z, L->n, NULL, NULL, 0, lab_core(L, k), S, OFFICE_MAX_PARTS, &apart);
                if (parts < 1) snprintf(why, sizeof(why), "its facades disagree");
                if ((parts < 1 || (parts == 1 && !sides_ok(L->seed, L->section, L->x, L->z, L->n, NULL, NULL, 0, lab_core(L, k), S, f, &gSee, why, sizeof(why)))) && seeBad++ < 12)
                    printf("FAIL: %s floor %d: %s\n", L->name, k, why);
            }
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
    if (sum.floors)
        printf("  as the game builds them: %.0f parts a floor (%d at most), %.0f%% of them to use, %.0f%% mirrored, %.0f%% with print; %.0f lights (%d at most, %u records), %.0f solids; built in %.2f ms; %ld walked round, %ld plants on them clear of everything\n",
               (double)sum.parts / sum.floors, sum.most, 100.0 * sum.use / sum.parts, 100.0 * sum.mirrored / sum.parts, 100.0 * sum.print / sum.parts, (double)sum.lights / sum.floors, sum.mostLights, sum.mostRecs,
               (double)sum.solids / sum.floors, sum.ms / sum.floors, sum.walked, sum.plants);
    if (sum.floors) printf("  their light probes: %.0f a floor and %.0f more off in the core (%d at most in all, on %s), at most %.2f m apart and %.2f m up\n", (double)sum.probes / sum.floors, (double)sum.probesOff / sum.floors, sum.mostProbes, sum.probesAt, sum.probeStep, sum.probeUp);
    if (sum.floors) printf("  %d of their %d lifts open on a shaft; %d floors have none that do; every part of them all, in one number: %08x\n", sum.openLifts, sum.lifts, sum.shut, sum.digest);
    printf("  ");
    sides_say(&gSee);
    if (seeBad) { printf("FAIL: %d floors aren't the same from every side\n", seeBad); failures++; }
    if (partsBad) { printf("FAIL: %d floors are unsound as the game builds them\n", partsBad); failures++; }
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
    free(used); free(shown); free(gaps); free(f); free(g); free(page.p); free(recs);
    office_build_free(&build);
    return failures;
}

/* ------------------------------------------------------- the other shapes --- */

int floor_lab_section(uint32_t seed, int section, const float *x, const float *z, int n, const float *hx, const float *hz, int nh, int core, int floor0, int each, int *parts, int *floors, int *bad, char *why, int whySize) {
    static OfficeFloor f;
    OfficeSection S[OFFICE_MAX_PARTS];
    float apart;
    int tiled = 0;
    *floors = *bad = 0; *parts = 0;
    if (whySize) why[0] = 0;
    if (!floor_tiles_load(NEONCITY_ASSETS)) return 0;
    const int np = office_parts(seed, section, x, z, n, hx, hz, nh, core, S, OFFICE_MAX_PARTS, &apart);
    if (np < 0 || (np > 0 && apart > 0.25f)) { (*bad)++; snprintf(why, (size_t)whySize, np < 0 ? "its facades disagree on a part" : "its facades put a part %.2f m apart", apart); return 0; }
    *parts = np;
    for (int i = 0; i < np; ++i) {
        const OtPlate *p = &S[i].p;
        if (p->cls < 0) { if (whySize && !why[0]) snprintf(why, (size_t)whySize, "part %.1f x %.1f m: %s", p->a16 / 16.0f, p->b16 / 16.0f, REJECT_NAMES[p->reject]); continue; }
        tiled++;
        for (int k = floor0; k < floor0 + each; ++k) {
            char w[200];
            int tag;
            office_floor(p, k, LIGHTS_AFTER_HOURS, &f);
            (*floors)++;
            if (office_validate(&f, &tag, w, sizeof(w), NULL) && (k > floor0 || sides_ok(seed, section, x, z, n, hx, hz, nh, core, &S[i], &f, &gSee, w, sizeof(w)))) continue;
            if (!(*bad)++) snprintf(why, (size_t)whySize, "%.1f x %.1f m, %d-sided, cut %.1f, core %s: %s", f.a, f.b, p->round_, f.cut, scheme_name(p->core), w);
        }
    }
    return tiled;
}

enum { SH_THIN, SH_THIN_CUT, SH_DEEP_CUT, SH_L, SH_T, SH_U, SH_CROSS, SH_COURT, SH_DRUM12, SH_DRUM16, SH_COUNT };
static const char *const SHAPE_NAMES[SH_COUNT] = { "thin", "thin, corners cut", "corners cut deep", "L", "T", "U", "cross", "courtyard", "12-sided", "16-sided" };

static float minf_lab(float a, float b) { return a < b ? a : b; }

/* A shape as building_archetypes.c's make_foot has it, of the sizes the survey found (build/ei1c3). Returns its corners. */
static int shape_make(int shape, uint32_t *r, float *x, float *z, float *hx, float *hz, int *nh) {
    int n = 0;
    *nh = 0;
#define P(X, Z) do { x[n] = (X); z[n] = (Z); n++; } while (0)
    float w = 0.0f, d = 0.0f, a = 0.0f, b = 0.0f;
    switch (shape) {
    case SH_THIN: w = rnd(r, 7.0f, 11.8f); d = rnd(r, w, 42.0f); P(0, 0); P(w, 0); P(w, -d); P(0, -d); break;
    case SH_THIN_CUT: case SH_DEEP_CUT:
        if (shape == SH_THIN_CUT) { w = rnd(r, 8.5f, 11.8f); d = rnd(r, w, 28.0f); a = rnd(r, 1.0f, 2.2f); }
        else { w = rnd(r, 21.0f, 30.0f); d = rnd(r, w, 34.0f); a = rnd(r, 5.7f, minf_lab(7.6f, 0.27f * w)); }
        P(a, 0); P(w - a, 0); P(w, -a); P(w, a - d); P(w - a, -d); P(a, -d); P(0, a - d); P(0, -a);
        break;
    case SH_L: a = rnd(r, 7.1f, 18.0f); b = rnd(r, 7.1f, 18.0f); w = a + rnd(r, 6.0f, 20.0f); d = b + rnd(r, 6.0f, 20.0f);   /* each from make_foot's last corner back */
        P(0, 0); P(a, 0); P(a, b - d); P(w, b - d); P(w, -d); P(0, -d); break;
    case SH_T: a = rnd(r, 7.1f, 18.0f); b = rnd(r, 7.3f, 18.0f); w = a + 2.0f * rnd(r, 5.0f, 14.0f); d = b + rnd(r, 8.5f, 28.0f);
        P((w - a) * 0.5f, -b); P(0, -b); P(0, 0); P(w, 0); P(w, -b); P((w + a) * 0.5f, -b); P((w + a) * 0.5f, -d); P((w - a) * 0.5f, -d); break;
    case SH_U: a = rnd(r, 7.1f, 13.0f); b = rnd(r, 8.0f, 14.8f); w = 2.0f * a + rnd(r, 7.6f, 19.0f); d = b + rnd(r, 10.0f, 28.0f);
        P(0, 0); P(a, 0); P(a, b - d); P(w - a, b - d); P(w - a, 0); P(w, 0); P(w, -d); P(0, -d); break;
    case SH_CROSS: a = rnd(r, 7.1f, 13.5f); b = rnd(r, 7.1f, 13.0f); w = a + 2.0f * rnd(r, 3.8f, 9.0f); d = b + 2.0f * rnd(r, 3.8f, 9.0f);
        {
            const float e = (w - a) * 0.5f, s = (d - b) * 0.5f;
            P(e, -s); P(e, 0); P(w - e, 0); P(w - e, -s); P(w, -s); P(w, s - d); P(w - e, s - d); P(w - e, -d); P(e, -d); P(e, s - d); P(0, s - d); P(0, -s);
        }
        break;
    case SH_COURT: a = rnd(r, 7.1f, 14.8f); b = rnd(r, 7.1f, 14.8f); w = 2.0f * a + rnd(r, 10.0f, 23.0f); d = 2.0f * b + rnd(r, 10.0f, 23.0f);
        P(0, 0); P(w, 0); P(w, -d); P(0, -d);
        hx[0] = a; hz[0] = b - d; hx[1] = w - a; hz[1] = b - d; hx[2] = w - a; hz[2] = -b; hx[3] = a; hz[3] = -b; *nh = 4;
        break;
    default: {
        const int m = shape == SH_DRUM12 ? 12 : 16;
        const float R = rnd(r, 5.8f, shape == SH_DRUM12 ? 12.3f : 14.4f) / cosf(3.14159265f / (float)m);
        for (int i = 0; i < m; ++i) { const float t = -6.2831853f * ((float)i + 0.5f) / (float)m; P(R * cosf(t), R * sinf(t)); }
        /* the generator's way round: towards -z from +x */
    } break;
    }
#undef P
    return n;
}

int floor_lab_shapes(int n, int each, const char *outDir) {
    enum { PPM = 9, CELL = 50, SHEET = 5 };
    int failures = 0;
    uint32_t r = 0x5EA9E5u;
    if (!floor_tiles_load(NEONCITY_ASSETS)) return 1;
    int np;
    floor_tiles_pieces(&np);
    static OfficeFloor f;
    memset(&gSee, 0, sizeof(gSee));
    for (int shape = 0; shape < SH_COUNT; ++shape) {
        int whole = 0, some = 0, none = 0, floors = 0, bad = 0, schemes[OT_CORE_SCHEMES + 4] = { 0 }, said = 0, cell = 0;
        Img im = { CELL * PPM * SHEET, CELL * PPM * 2, NULL };
        if (outDir) { im.p = malloc((size_t)im.w * im.h * 3); if (!im.p) return 1; memset(im.p, 14, (size_t)im.w * im.h * 3); }
        for (int i = 0; i < n; ++i) {
            float x[16], z[16], hx[4], hz[4], apart;
            int nh, parts, nf, nb;
            char why[256];
            const int m = shape_make(shape, &r, x, z, hx, hz, &nh);
            const float yaw = rnd(&r, 0.0f, 6.28f), c = cosf(yaw), s = sinf(yaw);
            for (int k = 0; k < m; ++k) { const float X = x[k], Z = z[k]; x[k] = c * X - s * Z; z[k] = s * X + c * Z; }
            for (int k = 0; k < nh; ++k) { const float X = hx[k], Z = hz[k]; hx[k] = c * X - s * Z; hz[k] = s * X + c * Z; }
            const uint32_t seed = r;
            const int tiled = floor_lab_section(seed, i % 5, x, z, m, hx, hz, nh, 0, 3 + i % 20, each, &parts, &nf, &nb, why, sizeof(why));
            floors += nf; bad += nb;
            if (tiled && tiled == parts) whole++; else if (tiled) some++; else none++;
            if ((nb || tiled < parts || !parts) && said++ < 4) printf("  %s %d: %s\n", SHAPE_NAMES[shape], i, why[0] ? why : "no shape the rules know");
            OfficeSection S[OFFICE_MAX_PARTS];
            const int got = office_parts(seed, i % 5, x, z, m, hx, hz, nh, 0, S, OFFICE_MAX_PARTS, &apart);
            for (int q = 0; q < got; ++q) if (S[q].p.cls >= 0) schemes[S[q].p.core >> 2]++;
            if (!im.p || cell >= SHEET * 2 || got < 1) continue;
            /* its parts, as they stand to the first's frame */
            float lo[2] = { 1e9f, 1e9f };
            float at[OFFICE_MAX_PARTS][2];
            int turn[OFFICE_MAX_PARTS];
            for (int q = 0; q < got; ++q) {
                const OfficePlace *A = &S[0].place, *B = &S[q].place;
                const float dx = B->ox - A->ox, dz = B->oz - A->oz, u = dx * A->ex + dz * A->ez, v = dx * A->nx + dz * A->nz, along = B->ex * A->ex + B->ez * A->ez, across = B->ex * A->nx + B->ez * A->nz;
                turn[q] = along > 0.7f ? 0 : across > 0.7f ? 1 : along < -0.7f ? 2 : 3;
                const float a = S[q].p.a16 / 16.0f, b = S[q].p.b16 / 16.0f;
                at[q][0] = turn[q] == 0 ? u : turn[q] == 1 ? u - b : turn[q] == 2 ? u - a : u;
                at[q][1] = turn[q] == 0 ? v : turn[q] == 1 ? v : turn[q] == 2 ? v - b : v - a;
                lo[0] = fminf(lo[0], at[q][0]); lo[1] = fminf(lo[1], at[q][1]);
            }
            for (int q = 0; q < got; ++q) {   /* drawn upright, then turned into place */
                if (S[q].p.cls < 0) continue;
                office_floor(&S[q].p, 3 + i % 20, LIGHTS_AFTER_HOURS, &f);
                Img t = { (int)(f.a * PPM) + 6, (int)(f.b * PPM) + 6, NULL };
                t.p = calloc((size_t)t.w * t.h, 3);
                if (!t.p) return 1;
                draw_floor(&t, &f, 3.0f, (float)t.h - 3.0f, (float)PPM);
                const int ox = (cell % SHEET) * CELL * PPM + 6 + (int)((at[q][0] - lo[0]) * PPM), oy = (cell / SHEET + 1) * CELL * PPM - 6 - (int)((at[q][1] - lo[1]) * PPM);
                for (int v = 0; v < t.h; ++v)
                    for (int u = 0; u < t.w; ++u) {
                        const uint8_t *px = t.p + 3 * ((size_t)(t.h - 1 - v) * t.w + u);
                        if (!(px[0] | px[1] | px[2])) continue;
                        const int X = turn[q] == 0 ? u : turn[q] == 1 ? t.h - 1 - v : turn[q] == 2 ? t.w - 1 - u : v, Y = turn[q] == 0 ? v : turn[q] == 1 ? u : turn[q] == 2 ? t.h - 1 - v : t.w - 1 - u;
                        fill_px(&im, (float)(ox + X), (float)(oy - Y), (float)(ox + X + 1), (float)(oy - Y + 1), px[0], px[1], px[2]);
                    }
                free(t.p);
            }
            cell++;
        }
        printf("%-18s %d: %d tiled whole, %d in part, %d not; %d floors, %d unsound; cores", SHAPE_NAMES[shape], n, whole, some, none, floors, bad);
        for (int q = 0; q < OT_CORE_SCHEMES + 4; ++q) if (schemes[q]) printf(" %d %s;", schemes[q], scheme_name(q * 4));
        printf("\n");
        if (bad) failures++;
        if (none * 50 > n) { printf("FAIL: more than 2%% of them have no tiles\n"); failures++; }
        if (im.p) {
            char path[700];
            snprintf(path, sizeof(path), "%s/shape_%02d.png", outDir, shape);
            stbi_write_png(path, im.w, im.h, 3, im.p, im.w * 3);
            free(im.p);
        }
    }
    sides_say(&gSee);
    return failures;
}

void floor_lab_parts(const LabPlate *L, const float *hx, const float *hz, int nh, int k) {
    static OfficeFloor f;
    OfficeSection S[OFFICE_MAX_PARTS];
    float apart;
    int npc;
    if (!floor_tiles_load(NEONCITY_ASSETS)) return;
    const OtPiece *pc = floor_tiles_pieces(&npc);
    const int np = office_parts(L->seed, L->section, L->x, L->z, L->n, hx, hz, nh, lab_core(L, k), S, OFFICE_MAX_PARTS, &apart);
    printf("floor %d: %d parts\n", k, np);
    for (int i = 0; i < np; ++i) {
        const OtPlate *p = &S[i].p;
        printf("  part %d, %.1f x %.1f m:", i, p->a16 / 16.0f, p->b16 / 16.0f);
        if (p->cls < 0) { printf(" no tiles: %s\n", REJECT_NAMES[p->reject]); continue; }
        office_floor(p, k, LIGHTS_AFTER_HOURS, &f);
        for (int t = 0; t < f.ntile; ++t) printf(" [%s, face %d]", FLOOR_CATALOGUE[pc[f.tile[t].t.piece].module].name, f.tile[t].face);
        printf("\n");
    }
}

void floor_lab_draw(const OtPlate *p, int floorIdx, const char *path, const char *title) {
    OfficeFloor *f = malloc(sizeof(OfficeFloor));
    if (!f) return;
    office_floor(p, floorIdx, 0, f);
    svg_floor(path, f, title);
    free(f);
}

int floor_lab_plan(const LabPlate *L, int k, const char *path) {
    static const char *const SEEN[3] = { "", ", from its other side", ", from its far side" };
    if (!floor_tiles_load(NEONCITY_ASSETS)) return 0;
    OfficePlace place;
    OtPlate p = office_plate(L->seed, L->section, L->x, L->z, L->n, lab_core(L, k), lab_hall(L, k), &place);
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
