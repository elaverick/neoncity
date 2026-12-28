#include "interior.h"
#include "floor_lab.h"
#include "floor_plate.h"
#include "floor_tiles.h"
#include "gen_common.h"
#include "hash.h"
#include "mathlib.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

/* interior_lab banks [R [X Z [DIR ID...]]]: the towers' lifts planned as banks, with a change of lifts part way up the tall ones (EI9a:
 * src/gen/building_lifts.c; docs/explorable-interiors-target.md, "Banks and the change of lifts"), for every office tower with a lobby within
 * R of X Z (default 1500 m, the capture spot). How many have which, what the lifts would come to, and that they can be built: no two banks in one
 * shaft, one bank to a floor, its doors where the hall's tile has them, and floors sound with that tile moved to each bank's place, from the
 * tiles there are, every impostor floor of them. DIR: the towers named (their seeds) written there as JSON, and as SVGs the floors at the foot, middle and top of each bank. */

#define SHARE 0.4f
#define CHANGE_LIST 55   /* the floors a tower is listed from */

/* towers.c: city_tower_impostor_floor; `was`: as if no lifts were changed. */
static int impostor_(const BGraph *g, int sec, int k, int was) {
    const BSection *s = &g->sec[sec];
    return !(was ? bsec_plant_coded(s, k) : bsec_plant_floor(s, k) || bsec_changes_at(s, k)) && hash_float(hash3i(g->seed ^ 0x1A7Eu, sec, k, 0)) < SHARE;
}
static int impostor(const BGraph *g, int sec, int k) { return impostor_(g, sec, k, 0); }

/* A bank's section's plate, the hall at the bank's place. */
static OtPlate bank_plate(const BGraph *g, const BBank *b, OfficePlace *pl) {
    const BLoop *l = &g->sec[b->sec].foot.outer;
    OtPlate p = office_plate(g->seed, b->sec, l->x, l->z, l->n, b->core, OFFICE_HALL_CODE(b->hall.face, b->hall.lifts, b->hall.at), pl);
    return p;
}

static void put_loop(FILE *o, const float *x, const float *z, int n) {
    fprintf(o, "[");
    for (int k = 0; k < n; ++k) fprintf(o, "%s[%.3f,%.3f]", k ? "," : "", x[k], z[k]);
    fprintf(o, "]");
}

static void dump(const char *dir, const Building *b, const BGraph *g, const BLifts *L, int lobby) {
    char path[700];
    snprintf(path, sizeof(path), "%s/%08x.json", dir, g->seed);
    FILE *o = fopen(path, "wb");
    if (!o) { printf("FAIL: can't write %s\n", path); return; }
    fprintf(o, "{\"seed\":\"%08x\",\"x\":%.1f,\"z\":%.1f,\"floorH\":%.3f,\"first\":%.3f,\"main\":%d,\"change\":%d,\"lobby\":%d,\"frontage\":%d,\n\"sections\":[", g->seed, b->ox, b->oz, g->floorH, G0 + g->groundH, L->main, L->change, lobby, b->frontage);
    for (int i = 0; i < g->nsec; ++i) {
        const BSection *s = &g->sec[i];
        BCore c;
        int lo, hi;
        bsec_floors(g, i, &lo, &hi);
        fprintf(o, "%s\n{\"type\":%d,\"y0\":%.2f,\"y1\":%.2f,\"lo\":%d,\"hi\":%d,\"plant\":%d,\"open\":%d,\"outline\":", i ? "," : "", s->type, s->y0, s->y1, lo, hi, s->plant & 15, bsec_open_plan(g, s));
        put_loop(o, s->foot.outer.x, s->foot.outer.z, s->foot.outer.n);
        if (bsec_core(g, i, &c)) { fprintf(o, ",\"core\":"); put_loop(o, c.x, c.z, 4); }
        fprintf(o, ",\"impostors\":[");
        for (int k = lo, n = 0; k < hi; ++k) if (bsec_open_plan(g, s) && impostor(g, i, k)) fprintf(o, "%s%d", n++ ? "," : "", k);
        fprintf(o, "]}");
    }
    fprintf(o, "],\n\"doors\":[");
    for (int d = 0; d < g->ndoor; ++d) {
        const BLoop *l = &g->sec[g->door[d].section].foot.outer;
        const int j = (g->door[d].face + 1) % l->n;
        const float ex = l->x[j] - l->x[g->door[d].face], ez = l->z[j] - l->z[g->door[d].face], len = hypotf(ex, ez);
        fprintf(o, "%s{\"type\":%d,\"section\":%d,\"x\":%.2f,\"z\":%.2f,\"ex\":%.4f,\"ez\":%.4f,\"w\":%.2f}", d ? "," : "", g->door[d].type, g->door[d].section, l->x[g->door[d].face] + ex / len * g->door[d].u,
                l->z[g->door[d].face] + ez / len * g->door[d].u, ex / len, ez / len, g->door[d].width);
    }
    fprintf(o, "],\n\"banks\":[");
    for (int i = 0; i < L->nbank; ++i) {
        const BBank *k = &L->bank[i];
        BCore c;
        BHall h[1];
        BGraph *t = (BGraph *)malloc(sizeof(BGraph));   /* its section's core as the bank has it */
        *t = *g;
        t->sec[k->sec].core = (uint8_t)k->core;
        bsec_core(t, k->sec, &c);
        free(t);
        (void)h;
        OfficePlace pl;
        const OtPlate p = bank_plate(g, k, &pl);
        fprintf(o, "%s\n{\"sec\":%d,\"scheme\":%d,\"from\":%d,\"lo\":%d,\"hi\":%d,\"to\":%d,\"beside\":%d,\"face\":%d,\"at\":%d,\"doors\":", i ? "," : "", k->sec, k->core, k->from, k->lo, k->hi, k->to, k->beside, k->hall.face, k->hall.at);
        put_loop(o, k->hall.x, k->hall.z, k->hall.lifts);
        fprintf(o, ",\"nx\":%.4f,\"nz\":%.4f,\"core\":", k->hall.nx, k->hall.nz);
        put_loop(o, c.x, c.z, 4);
        fprintf(o, ",\"frame\":[%.4f,%.4f,%.5f,%.5f,%.5f,%.5f],\"a\":%.4f,\"b\":%.4f,\"plans\":[", pl.ox, pl.oz, pl.ex, pl.ez, pl.nx, pl.nz, p.a16 / 16.0f, p.b16 / 16.0f);
        for (int q = 0, n = 0, last = -1; q < 3 && k->hi > k->lo; ++q) {   /* its first impostor floor, one half way and its last */
            int best = -1;
            const int want = q == 0 ? k->lo : q == 1 ? (k->lo + k->hi) / 2 : k->hi - 1;
            for (int f = k->lo; f < k->hi; ++f) if (impostor(g, k->sec, f) && (best < 0 || abs(f - want) < abs(best - want))) best = f;
            if (best < 0 || best == last) continue;
            last = best;
            snprintf(path, sizeof(path), "%s/%08x_b%d_f%03d.svg", dir, g->seed, i, best);
            floor_lab_draw(&p, best, path, "office floor");
            fprintf(o, "%s%d", n++ ? "," : "", best);
        }
        fprintf(o, "]}");
    }
    fprintf(o, "]}\n");
    fclose(o);
}

int banks_mode(int argc, char **argv) {
    const double R = argc > 2 ? atof(argv[2]) : 1500.0, cx = argc > 4 ? atof(argv[3]) : 1139.3, cz = argc > 4 ? atof(argv[4]) : 262.0;
    const char *dir = argc > 5 ? argv[5] : NULL;
    if (!floor_tiles_load(NEONCITY_ASSETS)) return 1;
    PlanArea *pa = malloc(sizeof(PlanArea));
    Building *bl = malloc(sizeof(Building) * 256);
    BGraph *g = malloc(sizeof(BGraph));
    ILayout *I = calloc(1, sizeof(ILayout));
    OfficeFloor *f = malloc(sizeof(OfficeFloor));
    enum { BANDS = 5 };
    static const int BAND[BANDS + 1] = { 0, 25, 40, 60, 90, 999 };
    int fails = 0, towers = 0, inBand[BANDS] = { 0 }, own[BANDS][5] = { { 0 } }, change[BANDS] = { 0 }, shuttle = 0, moved = 0, kindUp[2] = { 0 }, noroom = 0, up = 0, upHave = 0, dn = 0, dnHave = 0, beside = 0;
    int now = 0, lost = 0, upF = 0, upG = 0, dnF = 0, dnG = 0, checked = 0, unsound = 0, before = 0, pairs = 0, banks = 0, most = 0;
    double worst = 0.0, spent = 0.0;
    char list[1 << 16];
    int nl = 0;
    list[0] = 0;
    const double T = 300.0;
    for (double x0 = floor((cx - R) / T) * T; x0 < cx + R; x0 += T)
        for (double z0 = floor((cz - R) / T) * T; z0 < cz + R; z0 += T) {
            plan_area(x0, z0, x0 + T, z0 + T, pa);
            for (int bi = 0; bi < pa->nblocks; ++bi) {
                const int n = city_block_buildings(&pa->blocks[bi], bl, 256);
                for (int i = 0; i < n; ++i) {
                    const Building *b = &bl[i];
                    if (b->ox < x0 || b->ox >= x0 + T || b->oz < z0 || b->oz >= z0 + T || hypot(b->ox - cx, b->oz - cz) > R) continue;
                    bgen_build(b, g, NULL);
                    int sec[4], main_[IN_MAX_TOWER];
                    if (!interior_sections(g, sec, 4)) continue;
                    const int nm = bgen_ground_cores(g, sec[0], main_, IN_MAX_TOWER);
                    if (!nm) continue;
                    interior_plan(b, g, sec[0], 0, I, NULL);
                    for (int m = 0; m < nm; ++m) {
                        int has = 0;
                        for (int k = 0; k < I->ncore; ++k) has |= I->ok && I->core[k].section == main_[m];
                        if (!has) continue;   /* the lobby has a core of its own: no way up as it is */
                        static BLifts L;
                        const clock_t t0 = clock();
                        int ok = bgen_lifts(g, b, sec[0], main_[m], &L);   /* (for the time) */
                        const double ms = 1000.0 * (double)(clock() - t0) / CLOCKS_PER_SEC;
                        worst = ms > worst ? ms : worst; spent += ms;
                        const char *why = "it has none";
                        const BLifts *has_ = bsec_lifts(g, main_[m]);   /* the graph's */
                        if (!has_) ok = 0; else L = *has_;
                        if (!ok || !bgen_lifts_sound(g, &L, &why)) { if (fails++ < 20) printf("FAIL: tower %08x/%d's lifts: %s\n", g->seed, main_[m], why); if (!ok) continue; }
                        towers++;
                        int lo, hi, band = 0, direct = 0, first = -1;
                        bsec_floors(g, main_[m], &lo, &hi);
                        while (band < BANDS - 1 && hi >= BAND[band + 1]) band++;
                        inBand[band]++;
                        for (int k = 0; k < L.nbank; ++k) {
                            const BBank *q = &L.bank[k];
                            banks++; pairs += q->hall.lifts == 2;
                            if (q->sec != L.main) continue;
                            direct += q->from == BL_LOBBY;
                            shuttle += q->hi == q->lo;
                            if (q->from == BL_LOBBY && q->lo == lo) first = k;
                        }
                        own[band][direct > 4 ? 4 : direct]++;
                        if (direct > most) most = direct;
                        change[band] += L.change != BL_NOWHERE;
                        noroom += L.nochange;
                        if (L.change != BL_NOWHERE) { kindUp[L.upper == g->sec[L.main].core || (L.upper < 4 && g->sec[L.main].core < 4)]++; for (int k = -1; k < 2; ++k) lost += impostor_(g, L.main, L.change + k, 1); }
                        {   /* does the lowest bank stand where the tower's lifts are now? */
                            BCore c;
                            bsec_core(g, L.main, &c);
                            if (first >= 0 && (L.bank[first].hall.lifts != c.lifts || hypotf(L.bank[first].hall.x[0] - c.lx[0], L.bank[first].hall.z[0] - c.lz[0]) > 0.01f)) moved++;
                        }
                        for (int s = 0; s < g->nsec; ++s) {
                            BCore c;
                            int have = 0, a, z, imp = 0;
                            if (s == L.main || !bsec_core(g, s, &c) || bsec_grounded(&g->sec[s])) continue;
                            int over = 0, under = 0;
                            for (int k = 0; k < L.nbank; ++k) if (L.bank[k].sec == s) { have = 1; if (L.bank[k].beside) beside++; }
                            bsec_floors(g, s, &a, &z);
                            for (int k = a; k < z; ++k) imp += impostor(g, s, k);
                            if (have || L.missed >> s & 1u) { if (g->sec[s].y0 >= g->sec[L.main].y1 - 0.5f) over = 1; else under = 1; }
                            up += over; upHave += over && have; upF += over ? imp : 0; upG += over && have ? imp : 0;
                            dn += under; dnHave += under && have; dnF += under ? imp : 0; dnG += under && have ? imp : 0;
                        }
                        for (int k = lo; k < hi; ++k) before += impostor_(g, L.main, k, 1);
                        /* the floors as each bank would have them, from the tiles there are */
                        for (int k = 0; k < L.nbank; ++k) {
                            const BBank *q = &L.bank[k];
                            OfficePlace pl;
                            const OtPlate p = bank_plate(g, q, &pl);
                            for (int fl = q->lo; fl < q->hi; ++fl) {
                                if (!impostor(g, q->sec, fl)) continue;
                                now++;
                                int tag, tagWas;
                                char msg[200] = "", msgWas[200] = "";
                                office_floor(&p, fl, 0, f);
                                float hx = pl.ox + pl.ex * f->hallX + pl.nx * f->hallZ, hz = pl.oz + pl.ez * f->hallX + pl.nz * f->hallZ;
                                const float ax = 0.5f * (q->hall.x[0] + q->hall.x[q->hall.lifts - 1]) - hx, az = 0.5f * (q->hall.z[0] + q->hall.z[q->hall.lifts - 1]) - hz;
                                if (fabsf(ax * q->hall.nz - az * q->hall.nx) > 0.05f) { if (fails++ < 20) printf("FAIL: tower %08x/%d floor %d: its hall is %.2f m from its bank\n", g->seed, q->sec, fl, fabsf(ax * q->hall.nz - az * q->hall.nx)); }
                                checked++;
                                if (!office_validate(f, &tag, msg, sizeof(msg), NULL)) {
                                    const BLoop *l = &g->sec[q->sec].foot.outer;
                                    OtPlate w = office_plate(g->seed, q->sec, l->x, l->z, l->n, q->core, 0, &pl);
                                    office_floor(&w, fl, 0, f);
                                    const int was = office_validate(f, &tagWas, msgWas, sizeof(msgWas), NULL);
                                    if (unsound++ < 8) printf("unsound: tower %08x/%d floor %d, bank %d: %s (its hall in the plate's own place: %s)\n", g->seed, q->sec, fl, k, msg, was ? "sound" : msgWas);
                                }
                            }
                        }
                        if (hi >= CHANGE_LIST && nl < (int)sizeof(list) - 200) {
                            nl += snprintf(list + nl, sizeof(list) - (size_t)nl, "  %08x/%d at (%.1f, %.1f) floors %d-%d change %d core %d>%d:", g->seed, L.main, b->ox, b->oz, lo, hi - 1, L.change, g->sec[L.main].core, L.upper);
                            for (int k = 0; k < L.nbank && nl < (int)sizeof(list) - 200; ++k) {
                                const BBank *q = &L.bank[k];
                                nl += snprintf(list + nl, sizeof(list) - (size_t)nl, " [%d %s%d-%d%s x%d f%d@%d]", q->sec, q->from == BL_LOBBY ? "" : "^", q->lo, q->hi - 1, q->to == BL_NOWHERE ? "" : "+", q->hall.lifts, q->hall.face, q->hall.at);
                            }
                            nl += snprintf(list + nl, sizeof(list) - (size_t)nl, "%s%s\n", L.nochange ? " NO ROOM TO CHANGE" : "", L.missed ? " missed" : "");
                        }
                        for (int k = 6; k < argc; ++k) if (strtoul(argv[k], NULL, 16) == g->seed && m == 0) dump(dir, b, g, &L, sec[0]);
                    }
                }
            }
        }
    printf("%s", list);
    printf("%d towers with their lobby within %.0f m of (%.1f, %.1f); planned in %.2f ms on average, %.1f at worst\n", towers, R, cx, cz, towers ? spent / towers : 0.0, worst);
    printf("  floors          towers  banks from the lobby: 1, 2, 3, 4   change lifts\n");
    for (int k = 0; k < BANDS; ++k) printf("  %3d to %-3d       %4d     %18d %4d %4d %4d %9d\n", BAND[k], BAND[k + 1] - 1, inBand[k], own[k][1], own[k][2], own[k][3], own[k][4], change[k]);
    printf("  %d banks, %d of two lifts; %d go only to the change; %d towers' lowest bank isn't where their lifts are now\n", banks, pairs, shuttle, moved);
    printf("  above the change the core stands elsewhere in %d, in the same place in %d; %d had no room to change\n", kindUp[0], kindUp[1], noroom);
    printf("  sections on top: %d of %d given a bank, %d of their %d impostor floors; underneath: %d of %d (%d beside the core), %d of %d\n", upHave, up, upG, upF, dnHave, dn, beside, dnG, dnF);
    printf("  impostor floors the lifts come to: %d; the towers had %d, of which %d make way for the change\n", now, before, lost);
    printf("  %d floors laid out with the hall at its bank's place: %d unsound\n", checked, unsound);
    free(pa); free(bl); free(g); free(I); free(f);
    if (fails) { printf("%d failure(s)\n", fails); return 1; }
    return 0;
}
