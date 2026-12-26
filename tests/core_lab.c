#include "interior.h"
#include "floor_plate.h"
#include "floor_tiles.h"
#include "gen_common.h"
#include "hash.h"
#include "lift_shape.h"
#include "mathlib.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

/* interior_lab cores [towers] [verbose]: do the lobbies and the office floors above them share their cores (EI2;
 * docs/explorable-interiors-target.md, "The lobby's core")? The office towers nearest the town's centre that have a lobby
 * and floors laid out round a core, each checked against what draws its floors: the lifts of the hall's tile, placed on
 * the plate as the shader places them, are the lobby's, door for door; their shafts run down inside every section
 * between; the lobby's core is the floors', to half a cell. Fails if one disagrees or too few lobbies take their
 * tower's core (a tower turned against its lobby can't have it). */

#define WHY_MAX 24
static struct { char text[96]; int n; } g_why[WHY_MAX];
static int g_nwhy, g_fail;

static void why_add(const char *log) {   /* the last reason given before the tower's core was given up */
    const char *end = strstr(log, "simplify: no layout with"), *r = NULL;
    for (const char *p = strstr(log, "reject: "); p && (!end || p < end); p = strstr(p + 1, "reject: ")) r = p;
    char t[96];
    int n = 0;
    if (r) { r += 8; if (!strncmp(r, "attempt", 7)) r = strchr(r, ':') + 2; }
    else r = "its core is turned against the lobby";
    for (; *r && *r != '\n' && n < 95; ++r) {
        if (*r >= '0' && *r <= '9') { if (!n || t[n - 1] != '#') t[n++] = '#'; } else if (*r != '.' || r[1] == '\n') t[n++] = *r;
    }
    t[n] = 0;
    int k = 0;
    while (k < g_nwhy && strcmp(g_why[k].text, t)) k++;
    if (k == g_nwhy) { if (k == WHY_MAX) return; strcpy(g_why[k].text, t); g_nwhy++; }
    g_why[k].n++;
}

#define BAD(...) do { if (g_fail++ < 20) { printf("FAIL: tower %08x section %d: ", g->seed, si); printf(__VA_ARGS__); printf("\n"); } } while (0)

/* The lifts of a floor's hall tile in the building's frame, from the modules themselves; how many. */
static int tile_lifts(const BGraph *g, int si, int floorIdx, float out[4][2]) {
    const BLoop *l = &g->sec[si].foot.outer;
    OfficePlace pl;
    OtPlate p = office_plate(g->seed, si, l->x, l->z, l->n, g->sec[si].core, &pl);
    static OfficeFloor f;
    if (p.cls < 0) return 0;
    office_floor(&p, floorIdx, 0, &f);
    int n = 0, np;
    const OtPiece *q = floor_tiles_pieces(&np);
    for (int t = 0; t < f.ntile; ++t) {
        if (f.tile[t].t.kind != OT_HALL) continue;
        const FloorPlan *P = floor_tiles_plan(q[f.tile[t].t.piece].module);
        for (int i = 0; i < P->nitem && n < 4; ++i) {
            if (P->item[i].kind != FI_LIFT) continue;
            float x, z;
            office_to_plate(&f.tile[t], P->item[i].ox, P->item[i].oz, &x, &z);
            out[n][0] = pl.ox + pl.ex * x + pl.nx * z; out[n][1] = pl.oz + pl.ez * x + pl.nz * z;
            n++;
        }
    }
    return n;
}

static float nearest(const float (*p)[2], int n, float x, float z) {
    float d = 1e9f;
    for (int i = 0; i < n; ++i) d = minf(d, hypotf(p[i][0] - x, p[i][1] - z));
    return d;
}

int cores_mode(int argc, char **argv) {
    const int want = argc > 2 ? atoi(argv[2]) : 10000;
    int verbose = argc > 3 ? atoi(argv[3]) : 0;
    if (!floor_tiles_load(NEONCITY_ASSETS)) return 1;
    const DVec2 c = plan_town_centre(0, 0);
    PlanArea *pa = malloc(sizeof(PlanArea));
    Building *bl = malloc(sizeof(Building) * 256);
    BGraph *g = malloc(sizeof(BGraph));
    ILayout *L = calloc(1, sizeof(ILayout));
    char *buf = malloc(1 << 17);
    int towers = 0, lobbies = 0, have = 0, kinds[4] = { 0 }, kindHave[4] = { 0 }, two = 0, turned = 0, lifts = 0, shown = 0, through = 0, past = 0, others = 0, otherFloors = 0, floors = 0, noStairIn = 0, misplaced = 0;
    float worst = 0.0f, worst2 = 0.0f, worstRect = 0.0f;
    const double T = 300.0;
    /* rings of squares out from the centre */
    for (int ring = 0; ring < 60 && towers < want; ++ring)
        for (int ty = -ring; ty <= ring; ++ty)
            for (int tx = -ring; tx <= ring; tx += (ty == -ring || ty == ring || ring == 0) ? 1 : 2 * ring) {
                const double x0 = c.x + tx * T, z0 = c.z + ty * T;
                plan_area(x0, z0, x0 + T, z0 + T, pa);
                for (int bi = 0; bi < pa->nblocks; ++bi) {
                    const int n = city_block_buildings(&pa->blocks[bi], bl, 256);
                    for (int i = 0; i < n; ++i) {
                        const Building *b = &bl[i];
                        if (b->ox < x0 || b->ox >= x0 + T || b->oz < z0 || b->oz >= z0 + T) continue;
                        bgen_build(b, g, NULL);
                        int sec[4], ns = interior_sections(g, sec, 4), main_[IN_MAX_CORE];
                        if (!ns) continue;
                        const int nm = bgen_ground_cores(g, sec[0], main_, IN_MAX_CORE);
                        if (!nm) continue;
                        lobbies++;
                        towers += nm;
                        BLog log = { buf, 1 << 17, 0 };
                        buf[0] = 0;
                        interior_plan(b, g, sec[0], 0, L, &log);
                        int got = 0;
                        for (int m = 0; m < nm; ++m) {
                            const int si = main_[m], scheme = g->sec[si].core >> 2, kind = !scheme ? 0 : scheme < 3 ? 1 : scheme < 8 ? 2 : 3;
                            BCore C;
                            bsec_core(g, si, &C);
                            kinds[kind]++;
                            turned += minf(fabsf(C.nx), fabsf(C.nz)) > 0.01f;
                            const ICore *K = NULL;
                            for (int k = 0; k < L->ncore; ++k) if (L->ok && L->core[k].section == si) K = &L->core[k];
                            /* the floors' lifts are where bsec_core says, whichever floor */
                            for (int f = 5; f < 9; ++f) {
                                float at[4][2];
                                const int na = tile_lifts(g, si, f, at);
                                if (na != C.lifts) { BAD("floor %d has %d lifts, not %d", f, na, C.lifts); continue; }
                                for (int k = 0; k < C.lifts; ++k) {
                                    const float d = nearest(at, na, C.lx[k], C.lz[k]);
                                    if (d > 0.02f) BAD("floor %d's lift stands %.2f m from the core's", f, d);
                                }
                            }
                            if (!K) continue;
                            got++;
                            kindHave[kind]++;
                            two += C.lifts == 2;
                            shown += C.lifts; lifts += K->lifts;
                            floors += (int)((g->sec[si].y1 - g->sec[si].y0) / g->floorH + 0.5f);
                            /* the lobby's lift doors, as they are drawn, in the building's frame */
                            float door[32][2];
                            int nd = 0;
                            for (int d = 0; d < L->ndoor && nd < 32; ++d) {
                                const IDoor *dr = &L->door[d];
                                if (dr->kind != ID_LIFT || L->reg[dr->b].core != K - L->core) continue;
                                const float along = ((float)dr->at + 0.5f * (float)dr->len) * IN_CELL + dr->shift, line = (float)dr->line * IN_CELL;
                                interior_to_local(L, L->gx0 + (dr->axis ? line : along), L->gz0 + (dr->axis ? along : line), &door[nd][0], &door[nd][1]);
                                nd++;
                                if (L->reg[dr->b].type != IR_LIFT || dr->a != K->hall) BAD("a lift's door opens from region %d on region %d", dr->b, dr->a);
                                /* in its own shaft's side, not its neighbour's: the wall is cut there for it (emit_lift) */
                                const float lo = (float)(dr->axis ? L->reg[dr->b].z0 : L->reg[dr->b].x0) * IN_CELL, hi = (float)(dr->axis ? L->reg[dr->b].z1 : L->reg[dr->b].x1) * IN_CELL;
                                if (along - LIFT_DOOR_HALF < lo || along + LIFT_DOOR_HALF > hi) { misplaced++; BAD("a lift's door stands %.2f m along the wall, its shaft from %.2f to %.2f", along, lo, hi); }
                            }
                            if (nd != K->lifts) BAD("%d lift doors in the lobby for %d lifts", nd, K->lifts);
                            for (int k = 0; k < C.lifts; ++k) {
                                const float d = nearest(door, nd, C.lx[k], C.lz[k]);
                                if (K == L->core) worst = maxf(worst, d); else worst2 = maxf(worst2, d);
                                if (d > (K == L->core ? 0.01f : 0.3f)) BAD("the lobby's nearest lift is %.2f m from the floors'", d);
                                /* its shaft, down through what the tower stands on */
                                int in = 1;
                                for (int e = 0; e < 4; ++e) {
                                    const float s = (e & 1 ? 0.49f : -0.49f) * OFFICE_LIFT, v = e & 2 ? 0.02f : OFFICE_LIFT - 0.02f;
                                    const float x = C.lx[k] - C.nx * v - C.nz * s, z = C.lz[k] - C.nz * v + C.nx * s;
                                    for (int j = 0; j < g->nsec; ++j) {
                                        const BSection *u = &g->sec[j];
                                        if (u->y1 > g->sec[si].y0 + 0.01f || !bfoot_contains(&g->sec[sec[0]].foot, x, z)) continue;
                                        BCore D;
                                        if (!bfoot_contains(&u->foot, x, z)) { if (nm == 1) in = -1; continue; }
                                        if (!bsec_core(g, j, &D)) continue;
                                        const float ux = D.x[1] - D.x[0], uz = D.z[1] - D.z[0], vx = D.x[3] - D.x[0], vz = D.z[3] - D.z[0], px = x - D.x[0], pz = z - D.z[0];
                                        const float a = (px * ux + pz * uz) / (ux * ux + uz * uz), w = (px * vx + pz * vz) / (vx * vx + vz * vz);
                                        if (in > 0 && (a < -0.01f || a > 1.01f || w < -0.01f || w > 1.01f)) in = 0;
                                    }
                                }
                                if (in < 0) BAD("a lift's shaft leaves the building on its way down");
                                through += in > 0; past += in == 0;
                            }
                            /* the core's sides */
                            float x0f = 1e9f, x1f = -1e9f, z0f = 1e9f, z1f = -1e9f;
                            for (int k = 0; k < 4; ++k) {
                                float x, z;
                                interior_to_frame(L, C.x[k], C.z[k], &x, &z);
                                x0f = minf(x0f, x); x1f = maxf(x1f, x); z0f = minf(z0f, z); z1f = maxf(z1f, z);
                            }
                            const float off = maxf(maxf(fabsf(L->gx0 + K->x0 * IN_CELL - x0f), fabsf(L->gx0 + K->x1 * IN_CELL - x1f)), maxf(fabsf(L->gz0 + K->z0 * IN_CELL - z0f), fabsf(L->gz0 + K->z1 * IN_CELL - z1f)));
                            worstRect = maxf(worstRect, off);
                            if (off > 0.5f * IN_CELL + 0.01f) BAD("the lobby's core is %.2f m out", off);
                            for (int j = K->z0; j < K->z1; ++j)
                                for (int q = K->x0; q < K->x1; ++q) {
                                    const int e = j * L->nx + q, o = L->own[e];
                                    if (L->occ[e] == IO_USABLE && (o == 255 || L->reg[o].kind != IK_SOLID)) { BAD("the %s is in its core", o == 255 ? "open floor" : interior_region_name(L->reg[o].type)); j = K->z1; break; }
                                }
                            int in = 0;
                            for (int r = 0; r < L->nreg; ++r) in += L->reg[r].type == IR_STAIR && L->reg[r].core == K - L->core && L->reg[r].x0 >= K->x0 && L->reg[r].x1 <= K->x1 && L->reg[r].z0 >= K->z0 && L->reg[r].z1 <= K->z1;
                            noStairIn += !in;
                        }
                        have += got;
                        for (int j = 0; j < g->nsec; ++j) {   /* the floors of its other sections */
                            BCore D;
                            int mine = 0;
                            for (int m = 0; m < nm; ++m) mine |= main_[m] == j;
                            if (mine || g->sec[j].y0 <= G0 + 0.01f || !bsec_core(g, j, &D)) continue;
                            others++;
                            otherFloors += (int)((g->sec[j].y1 - g->sec[j].y0) / g->floorH + 0.5f);
                        }
                        if (got < nm) {
                            why_add(buf);
                            if (verbose > 0) { printf("%08x at (%.1f, %.1f): %d of %d\n%s\n", b->seed, b->ox, b->oz, got, nm, buf); verbose--; }
                        }
                    }
                }
            }
    printf("%d office towers with floors round a core over %d lobbies: %d lobbies' cores are the tower's (%.1f%%)\n", towers, lobbies, have, towers ? 100.0 * have / towers : 0.0);
    static const char *KIND[4] = { "in the middle", "off it", "against a face", "in a corner" };
    for (int k = 0; k < 4; ++k) printf("  %-15s %5d of %5d\n", KIND[k], kindHave[k], kinds[k]);
    printf("  %d floors to visit; %d lifts in the lobbies, %d of them the floors' (%d towers with two), at most %.3f m apart (a second tower's %.3f); the cores' sides to %.2f m\n", floors, lifts, shown, two, worst, worst2, worstRect);
    printf("  their shafts: %d inside every core below, %d past one of them; %d lobbies' stairs stand beside the core\n", through, past, noStairIn);
    printf("  %d of their doors stand outside their own shafts\n", misplaced);
    printf("  %d more sections (%d floors) on lifts of their own, which the lobbies don't have\n", others, otherFloors);
    printf("without:\n");
    for (int k = 0; k < g_nwhy; ++k) printf("  %5d  %s\n", g_why[k].n, g_why[k].text);
    if (have < (towers - turned) * 95 / 100) { printf("FAIL: under 95%% of the lobbies whose towers stand square on them have their cores\n"); g_fail++; }
    free(pa); free(bl); free(g); free(L); free(buf);
    if (g_fail) { printf("%d failure(s)\n", g_fail); return 1; }
    printf("every lobby's core is its tower's\n");
    return 0;
}
