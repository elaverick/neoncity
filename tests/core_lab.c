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
    OtPlate p = office_plate(g->seed, si, l->x, l->z, l->n, bsec_core_at(&g->sec[si], floorIdx), bsec_hall_code(g, si, floorIdx), &pl);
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

/* Can a lift's hall be walked to from the street with the gates taken as shut? Every cell of the lobby to its neighbours, by the open and by
 * every door but a gate; furniture is no wall. */
static int past_gates(const ILayout *L) {
    static int todo[IN_MAX_DIM * IN_MAX_DIM];
    static uint8_t seen[IN_MAX_DIM * IN_MAX_DIM];
    int n = 0;
    memset(seen, 0, sizeof(seen));
    for (int c = 0; c < L->nx * L->nz; ++c)
        if (L->occ[c] == IO_USABLE && L->own[c] != 255 && L->reg[L->own[c]].type == IR_LOBBY) { seen[c] = 1; todo[n++] = c; }
    while (n) {
        const int c = todo[--n], i = c % L->nx, j = c / L->nx, a = L->own[c];
        if (L->reg[a].type == IR_HALL && L->core[L->reg[a].core].section >= 0) return 1;
        for (int d = 0; d < 4; ++d) {
            const int x = i + (d == 0) - (d == 1), z = j + (d == 2) - (d == 3), e = z * L->nx + x;
            if (x < 0 || z < 0 || x >= L->nx || z >= L->nz || seen[e] || L->occ[e] != IO_USABLE || L->own[e] == 255) continue;
            const int b = L->own[e], t = interior_boundary(L, a, b), axis = d < 2, line = axis ? (x > i ? x : i) : (z > j ? z : j), at = axis ? j : i;
            int way = t == IB_NONE || t == IB_OPEN;
            for (int k = 0; k < L->ndoor && !way; ++k) {
                const IDoor *D = &L->door[k];
                way = D->kind != ID_GATE && D->axis == axis && D->line == line && at >= D->at && at < D->at + D->len;
            }
            if (way) { seen[e] = 1; todo[n++] = e; }
        }
    }
    return 0;
}

/* Bank `bank` of section si's lift doors in the lobby, as they are drawn, in the building's frame: how many. Each must open from its own shaft on
 * its own hall, in its shaft's side and not its neighbour's: the wall is cut there for it (emit_lift). */
static int lobby_doors(const BGraph *g, const ILayout *L, int si, int bank, float door[8][2], int *misplaced) {
    int nd = 0;
    for (int d = 0; d < L->ndoor && nd < 8; ++d) {
        const IDoor *dr = &L->door[d];
        if (dr->kind != ID_LIFT || dr->b < 0) continue;
        const int ci = L->reg[dr->b].core;
        if (L->core[ci].section < 0) continue;
        int k = 0;
        for (int e = 0; e < d; ++e) k += L->door[e].kind == ID_LIFT && L->door[e].b >= 0 && L->reg[L->door[e].b].core == ci;
        if (k >= L->core[ci].shown || L->core[ci].sec[k] != si || L->core[ci].bank[k] != bank) continue;
        const float along = ((float)dr->at + 0.5f * (float)dr->len) * IN_CELL + dr->shift, line = (float)dr->line * IN_CELL;
        interior_to_local(L, L->gx0 + (dr->axis ? line : along), L->gz0 + (dr->axis ? along : line), &door[nd][0], &door[nd][1]);
        nd++;
        if (L->reg[dr->b].type != IR_LIFT || dr->a != L->core[ci].hall) BAD("a lift's door opens from region %d on region %d", dr->b, dr->a);
        const float lo = (float)(dr->axis ? L->reg[dr->b].z0 : L->reg[dr->b].x0) * IN_CELL, hi = (float)(dr->axis ? L->reg[dr->b].z1 : L->reg[dr->b].x1) * IN_CELL;
        if (along - LIFT_DOOR_HALF < lo || along + LIFT_DOOR_HALF > hi) { ++*misplaced; BAD("a lift's door stands %.2f m along the wall, its shaft from %.2f to %.2f", along, lo, hi); }
    }
    return nd;
}

/* The floors' lifts are where their bank says, whichever floor. */
static void floors_lifts(const BGraph *g, int si, const BBank *q) {
    if (q->hi <= q->lo) return;   /* it only goes to the change: change_lab.c */
    for (int e = 0; e < 3; ++e) {
        const int f = e == 0 ? q->lo : e == 1 ? (q->lo + q->hi) / 2 : q->hi - 1;
        float at[4][2];
        const int na = tile_lifts(g, si, f, at);
        if (na != q->hall.lifts) { BAD("floor %d has %d lifts, not %d", f, na, q->hall.lifts); continue; }
        for (int k = 0; k < na; ++k) {
            const float d = nearest(at, na, q->hall.x[k], q->hall.z[k]);
            if (d > 0.02f) BAD("floor %d's lift stands %.2f m from its bank's", f, d);
        }
    }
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
    int towers = 0, lobbies = 0, have = 0, kinds[4] = { 0 }, kindHave[4] = { 0 }, two = 0, turned = 0, lifts = 0, through = 0, past = 0, others = 0, otherFloors = 0, floors = 0, noStairIn = 0, misplaced = 0, gated = 0, dropped = 0, working = 0, leak = 0, bankN = 0, bankIn = 0, bankFloors = 0, noBank = 0, plans = 0, oBank = 0, oIn = 0, oFloors = 0, oInFloors = 0, oBeside = 0, changes = 0, changeIn = 0, overFloors = 0, overIn = 0;
    double took = 0.0, slow = 0.0;
    float worst = 0.0f, worst2 = 0.0f, worst3 = 0.0f, worstRect = 0.0f;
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
                        int sec[4], ns = interior_sections(g, sec, 4), main_[IN_MAX_TOWER];
                        if (!ns) continue;
                        const int nm = bgen_ground_cores(g, sec[0], main_, IN_MAX_TOWER);
                        if (!nm) continue;
                        lobbies++;
                        towers += nm;
                        BLog log = { buf, 1 << 17, 0 };
                        buf[0] = 0;
                        const double t0 = (double)clock() / CLOCKS_PER_SEC;
                        interior_plan(b, g, sec[0], 0, L, &log);
                        const double t1 = (double)clock() / CLOCKS_PER_SEC - t0;
                        took += t1; plans++;
                        if (t1 > slow) slow = t1;
                        int works = 0, gates = 0, halls = 0;
                        for (int k = 0; k < L->ncore && L->ok; ++k) { works |= L->core[k].section >= 0; gates += L->core[k].gated; halls++; }
                        working += works; gated += works && gates; dropped += works && !gates && strstr(buf, "access control dropped") != NULL;
                        if (works && gates) {
                            const int si = L->section;
                            if (gates != halls) BAD("%d of the lobby's %d halls have gates", gates, halls);
                            if (past_gates(L)) { leak++; BAD("a lift is reached without passing the gates"); }
                        }
                        int got = 0;
                        for (int m = 0; m < nm; ++m) {
                            const int si = main_[m], scheme = g->sec[si].core >> 2, kind = !scheme ? 0 : scheme < 3 ? 1 : scheme < 8 ? 2 : 3;
                            BCore C;
                            bsec_core(g, si, &C);
                            kinds[kind]++;
                            turned += minf(fabsf(C.nx), fabsf(C.nz)) > 0.01f;
                            const ICore *K = NULL;   /* the core's first hall */
                            for (int k = 0; k < L->ncore; ++k) if (L->ok && L->core[k].section == si && L->core[k].of == k) K = &L->core[k];
                            const BBank *q[BL_MAX_BANK];
                            const int nq = bsec_banks(g, si, q, BL_MAX_BANK), change = g->sec[si].change;
                            if (!nq) { noBank++; if (K) BAD("a core with no banks"); continue; }
                            int lo, hi, goes = 0, sees = 0;
                            bsec_floors(g, si, &lo, &hi);
                            for (int u = 0, next = lo; u < nq; ++u) {   /* each from where the last ends, but for the change's own floors */
                                if (q[u]->nth != u) BAD("bank %d says it is number %d", u, q[u]->nth);
                                if (q[u]->to != BL_NOWHERE) { goes++; if (q[u]->to != change || q[u]->from != BL_LOBBY) BAD("bank %d goes on to floor %d, the change is %d", u, q[u]->to, change); }
                                if (q[u]->from != BL_LOBBY && q[u]->from != change) BAD("bank %d starts at floor %d, the change is %d", u, q[u]->from, change);
                                if (q[u]->hi <= q[u]->lo) { if (q[u]->to == BL_NOWHERE) BAD("bank %d goes nowhere", u); continue; }
                                if (change && next == change - 1) next = change + CHANGE_STOREYS;
                                if (q[u]->lo != next) BAD("bank %d starts at %d, not at %d", u, q[u]->lo, next);
                                if ((q[u]->lo > change) != (q[u]->from != BL_LOBBY) && change) BAD("bank %d, floors %d-%d, starts from %d", u, q[u]->lo, q[u]->hi - 1, q[u]->from);
                                next = q[u]->hi;
                                if (u + 1 == nq && next != hi) BAD("its banks end at floor %d, not %d", next, hi);
                            }
                            if (goes != (change != 0)) BAD("%d banks go to its change", goes);
                            changes += change != 0;
                            for (int u = 0; u < nq; ++u) floors_lifts(g, si, q[u]);
                            if (!K) continue;
                            got++;
                            kindHave[kind]++;
                            two += nq > 1;
                            floors += (int)((g->sec[si].y1 - g->sec[si].y0) / g->floorH + 0.5f);
                            for (int u = 0; u < nq; ++u) {
                                const BHall *H = &q[u]->hall;
                                if (q[u]->from != BL_LOBBY) { if (lobby_doors(g, L, si, u, (float[8][2]){ { 0 } }, &misplaced)) BAD("bank %d, from floor %d, has doors in the lobby", u, q[u]->from); continue; }
                                float door[8][2];
                                const int nd = lobby_doors(g, L, si, u, door, &misplaced);
                                bankN++;
                                if (!nd) { bankFloors += q[u]->hi - q[u]->lo; if (!u) BAD("the lobby hasn't its first bank"); continue; }
                                bankIn++;
                                if (q[u]->to != BL_NOWHERE) { sees = 1; changeIn++; }
                                lifts += nd;
                                if (nd != H->lifts) BAD("bank %d has %d lift doors in the lobby for %d lifts", u, nd, H->lifts);
                                const int first = !u && !m;
                                for (int k = 0; k < H->lifts; ++k) {
                                    const float d = nearest(door, nd, H->x[k], H->z[k]);
                                    if (first) worst = maxf(worst, d); else worst2 = maxf(worst2, d);
                                    if (d > (first ? 0.01f : 0.45f)) BAD("bank %d: the lobby's nearest lift is %.2f m from the floors'", u, d);
                                    /* its shaft, down through what the tower stands on */
                                    int in = 1;
                                    for (int e = 0; e < 4; ++e) {
                                        const float sd = (e & 1 ? 0.49f : -0.49f) * OFFICE_LIFT, v = e & 2 ? 0.02f : OFFICE_LIFT - 0.02f;
                                        const float x = H->x[k] - H->nx * v - H->nz * sd, z = H->z[k] - H->nz * v + H->nx * sd;
                                        for (int j = 0; j < g->nsec; ++j) {
                                            const BSection *w = &g->sec[j];
                                            if (w->y1 > g->sec[si].y0 + 0.01f || !bfoot_contains(&g->sec[sec[0]].foot, x, z)) continue;
                                            BCore D;
                                            if (!bfoot_contains(&w->foot, x, z)) { if (nm == 1) in = -1; continue; }
                                            if (!bsec_core(g, j, &D)) continue;
                                            const float ux = D.x[1] - D.x[0], uz = D.z[1] - D.z[0], vx = D.x[3] - D.x[0], vz = D.z[3] - D.z[0], px = x - D.x[0], pz = z - D.z[0];
                                            const float a = (px * ux + pz * uz) / (ux * ux + uz * uz), t = (px * vx + pz * vz) / (vx * vx + vz * vz);
                                            if (in > 0 && (a < -0.01f || a > 1.01f || t < -0.01f || t > 1.01f)) in = 0;
                                        }
                                    }
                                    if (in < 0) BAD("a lift's shaft leaves the building on its way down");
                                    through += in > 0; past += in == 0;
                                }
                            }
                            /* what stands on it or under it: its lifts where its floors have them, in a lobby that has them */
                            const BLifts *T = bsec_lifts(g, si);
                            for (int e = 0; e < T->nbank; ++e) if (T->bank[e].from != BL_LOBBY) { overFloors += T->bank[e].hi - T->bank[e].lo; overIn += sees ? T->bank[e].hi - T->bank[e].lo : 0; }
                            for (int e = 0; e < T->nbank; ++e) {
                                const BBank *O = &T->bank[e];
                                if (O->from != BL_LOBBY && O->sec != si) { floors_lifts(g, O->sec, O); continue; }
                                if (O->sec == si) continue;
                                const int si_ = si;
                                {
                                    const int si = O->sec;
                                    float door[8][2];
                                    floors_lifts(g, si, O);
                                    const int nd = lobby_doors(g, L, si, O->nth, door, &misplaced);
                                    oBank++; oFloors += O->hi - O->lo;
                                    if (!nd) continue;
                                    oIn++; oInFloors += O->hi - O->lo; oBeside += O->beside;
                                    if (nd != O->hall.lifts) BAD("its bank has %d lift doors in the lobby for %d lifts", nd, O->hall.lifts);
                                    for (int k = 0; k < O->hall.lifts; ++k) {
                                        const float d = nearest(door, nd, O->hall.x[k], O->hall.z[k]);
                                        worst3 = maxf(worst3, d);
                                        if (d > 0.45f) BAD("the lobby's nearest lift is %.2f m from its floors' (tower %d)", d, si_);
                                    }
                                }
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
                                    if (L->occ[e] == IO_USABLE && (o == 255 || (L->reg[o].kind != IK_SOLID && L->reg[o].type != IR_HALL))) { BAD("the %s is in its core", o == 255 ? "open floor" : interior_region_name(L->reg[o].type)); j = K->z1; break; }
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
    printf("  %d floors to visit; %d lifts in the lobbies, all the floors' (%d towers with more banks than one), at most %.3f m apart (past the first bank %.3f); the cores' sides to %.2f m\n", floors, lifts, two, worst, worst2, worstRect);
    printf("  %d of their %d banks are in the lobbies; %d floors of the rest shut out; %d towers have no plan of lifts\n", bankIn, bankN, bankFloors, noBank);
    printf("  %d of the %d banks of podiums, setbacks and crowns too (%d past the wall of the core): %d of their %d floors; at most %.3f m from the floors' lifts\n", oIn, oBank, oBeside, oInFloors, oFloors, worst3);
    printf("  %d of the %d towers whose lifts are changed on the way up have those that go there in the lobby: %d of the %d floors over it\n", changeIn, changes, overIn, overFloors);
    printf("  %d lobbies with working lifts, %d of them with gates (%.1f%%; %d more had no room for them), %d where a lift is reached without passing them; planned in %.2f ms each, %.1f at worst\n", working, gated, working ? 100.0 * gated / working : 0.0, dropped, leak, 1e3 * took / (plans ? plans : 1), 1e3 * slow);
    printf("  their shafts: %d inside every core below, %d past one of them; %d lobbies' stairs stand beside the core\n", through, past, noStairIn);
    printf("  %d of their doors stand outside their own shafts\n", misplaced);
    printf("  %d more sections (%d floors) stand over or under them, with lifts or without\n", others, otherFloors);
    printf("without:\n");
    for (int k = 0; k < g_nwhy; ++k) printf("  %5d  %s\n", g_why[k].n, g_why[k].text);
    if (have < (towers - turned) * 95 / 100) { printf("FAIL: under 95%% of the lobbies whose towers stand square on them have their cores\n"); g_fail++; }
    free(pa); free(bl); free(g); free(L); free(buf);
    if (g_fail) { printf("%d failure(s)\n", g_fail); return 1; }
    printf("every lobby's core is its tower's\n");
    return 0;
}
