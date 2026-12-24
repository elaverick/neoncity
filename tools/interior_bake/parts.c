#include "bake.h"
#include "floor_build.h"
#include "floor_tiles.h"
#include "pmodel.h"

/* Is the floor walked on the floor that was baked? (explorable interiors EI4a.) Each module of the catalogue is built twice from
 * its plan: as the baker's scene (src/office/floor_scene.c) and as the game's parts (src/office/floor_build.c,
 * office_build_module), and every piece of furniture and every box of the one must stand where the other has it, as big, to
 * 2 mm. What only one of them has is listed here, and nothing else may be: a bake's slabs, core and glazing bars, which
 * the game's floor makes for itself; the ironmongery on the game's doors; what the kit has as one module and a bake as boxes. */

/* The order furniture_load reads the meshes in, after the cube and floor_scene.c's cylinder: each piece, and what lights up in it. */
enum { M_CUBE = 0, M_CYL, M_CHAIR, M_DESK, M_COMPUTER, M_SCREEN, M_LAMP, M_GLOW, M_PARTITION, M_CABINET, M_BLACKBOARD, M_INTRAY, M_PHONE, M_PEN, M_ARMCHAIR,
       M_PRINTER, M_SIDE_TABLE, M_TABLE, M_TABLE_LAMP, M_SHADE, M_CARD, M_BOOK_FLAT, M_BOOK_UP, M_FURNITURE };
static const int PIECE_MESH[OP_COUNT] = { M_CHAIR, M_DESK, M_COMPUTER, M_LAMP, M_PARTITION, M_CABINET, M_BLACKBOARD, M_INTRAY, M_PHONE, M_PEN, M_ARMCHAIR, M_PRINTER, M_SIDE_TABLE, M_TABLE, M_TABLE_LAMP };

static int mesh_of(int module) {   /* -1: the two make it differently, checked by hand below or not at all */
    if (module >= PMK_O_CHAIR && module < PMK_O_CHAIR + OP_COUNT) return PIECE_MESH[module - PMK_O_CHAIR];
    switch (module) {
    case PMK_O_BOX: case PMK_O_GLOW: return M_CUBE;
    case PMK_O_MUG:       return M_CYL;
    case PMK_O_SCREEN:    return M_SCREEN;
    case PMK_O_SHADE:     return M_SHADE;
    case PMK_O_CARD: case PMK_O_RUG: return M_CARD;
    case PMK_O_BOOK_FLAT: return M_BOOK_FLAT;
    case PMK_O_BOOK_UP:   return M_BOOK_UP;
    default:              return -1;
    }
}

static float apart(const float *a, const float *b) {
    float d = 0.0f;
    for (int i = 0; i < 12; ++i) d = fmaxf(d, fabsf(a[i] - b[i]));
    return d;
}

/* A box of a bake that the game's floor has some other way (or builds for the whole floor). */
static const char *baked_only(const Scene *s, const FloorPlan *P, const BakeInst *in) {
    const float *x = in->xf, sx = fabsf(x[0]) + fabsf(x[2]), sy = fabsf(x[5]), sz = fabsf(x[8]) + fabsf(x[10]), ceil = P->ceil;
    const float *e = s->mats[in->mat].emission;
    if (in->flags & BF_GLASS) return "a pane (PMK_O_PANE)";
    if (sy > ceil + 0.15f && sx > 0.7f) return "the core";
    if (sy > 1.9f && sx > 3.0f && sz > 3.0f) return "a slab";
    if (fabsf(sx - 0.06f) < 1e-3f || fabsf(sz - 0.06f) < 1e-3f || (fabsf(sy - 0.08f) < 1e-3f && x[7] < 0.05f) || (fabsf(sy - 0.1f) < 1e-3f && x[7] > ceil - 0.06f && sz < 0.2f)) return "a glazing bar";
    if (fabsf(sy - 0.1f) < 1e-3f && fabsf(x[7] - 1.05f) < 1e-3f) return "a pane's frosted band";
    if ((in->flags & BF_EMITTER) && fabsf(fmaxf(sx, sz) - 1.6f) < 0.05f) return "a hung light (PMK_O_PENDANT)";
    if ((in->flags & BF_EMITTER) && e[0] > 0.0f && fabsf(x[7] - (floor_line(ceil) + FLOOR_COVE_Y + 0.01f)) < 0.002f) return "the core's cove";
    if (fabsf(sx - 0.48f) < 1e-3f && fabsf(sy - 0.45f) < 1e-3f) return "a pot";
    return NULL;
}

static bool scene_parts(const char *name, const FloorPlan *P, int state, const char *assets, int count[4], float *worst) {
    Scene s;
    if (!scene_build(&s, name, state, assets)) return false;
    bool ok = s.nmeshes >= M_FURNITURE;
    OfficeBounds g;
    memset(&g, 0, sizeof(g));
    for (int i = 0; i < OP_COUNT && ok; ++i) {   /* the bakes' own models: the game's are within 3 mm (tools/office_pack.py) */
        memcpy(g.mn[i], s.meshes[PIECE_MESH[i]].mn, sizeof(g.mn[i]));
        memcpy(g.mx[i], s.meshes[PIECE_MESH[i]].mx, sizeof(g.mx[i]));
    }
    OfficeBuild o = { 0 };
    office_build_module(P, state, &g, &o);
    uint8_t *used = calloc((size_t)s.ninsts, 1);
    if (!used) fatal("out of memory checking a floor's parts");
    int bad = 0;
    for (int i = 0; i < o.npart; ++i) {
        const OfficePart *p = &o.part[i];
        const int m = mesh_of(p->module), item = (int)((p->id >> 9) & 4095u) - 2, sub = (int)(p->id & 511u);
        const FloorItem *it = item >= 0 && item < P->nitem ? &P->item[item] : NULL;
        if (m < 0 || (it && it->kind == FI_PLANT) || (it && it->kind == FI_DOOR && sub >= 4)) { count[1]++; continue; }
        int at = -1;
        float best = 0.002f;
        for (int k = 0; k < s.ninsts; ++k) {
            if (used[k] || (int)s.insts[k].mesh != m) continue;
            const float d = apart(p->xf, s.insts[k].xf);
            if (d < best) { best = d; at = k; }
        }
        if (at >= 0) { used[at] = 1; count[0]++; *worst = fmaxf(*worst, best); continue; }
        if (bad++ < 5) fprintf(stderr, "%s, %s: the game's PMK_O_CHAIR + %d (item %d, kind %d, piece %d) at (%.3f, %.3f, %.3f), %.3f x %.3f x %.3f, isn't in the bake\n", name, LIGHT_STATE_NAMES[state],
                               p->module - PMK_O_CHAIR, item, it ? it->kind : -1, sub, p->xf[3], p->xf[7], p->xf[11], p->xf[0], p->xf[5], p->xf[10]);
    }
    for (int k = 0; k < s.ninsts; ++k) {
        const BakeInst *in = &s.insts[k];
        if (used[k]) continue;
        const char *why = NULL;
        if (in->mesh >= M_FURNITURE) why = "a sofa or a plant";
        else if (in->mesh == M_CUBE) why = baked_only(&s, P, in);
        else if (in->mesh == M_CARD && (in->flags & BF_EMITTER)) why = "a panel (PMK_O_TROFFER)";
        else if (in->mesh == M_GLOW) why = "a lamp's panel (PMK_O_DIFFUSER)";
        if (why) { count[2]++; continue; }
        if (bad++ < 10) fprintf(stderr, "%s, %s: the bake's mesh %u at (%.3f, %.3f, %.3f), %.3f x %.3f x %.3f, isn't on the game's floor\n", name, LIGHT_STATE_NAMES[state], in->mesh,
                                in->xf[3], in->xf[7], in->xf[11], in->xf[0], in->xf[5], in->xf[10]);
    }
    /* what it makes its own way: the hung lights, the panels and the sofas, by place */
    for (int i = 0; i < o.npart; ++i) {
        const OfficePart *p = &o.part[i];
        if (p->module != PMK_O_PENDANT && p->module != PMK_O_TROFFER && p->module != PMK_O_SOFA && p->module != PMK_O_DIFFUSER) continue;
        bool there = p->module == PMK_O_DIFFUSER && !p->lit;   /* (a bake has no panel in a lamp that is off) */
        for (int k = 0; k < s.ninsts && !there; ++k) there = fabsf(s.insts[k].xf[3] - p->xf[3]) < 0.002f && fabsf(s.insts[k].xf[11] - p->xf[11]) < 0.002f && fabsf(s.insts[k].xf[7] - p->xf[7]) < 0.06f;
        if (!there && bad++ < 10) fprintf(stderr, "%s, %s: the game's PMK_O_CHAIR + %d at (%.3f, %.3f, %.3f) isn't in the bake\n", name, LIGHT_STATE_NAMES[state], p->module - PMK_O_CHAIR, p->xf[3], p->xf[7], p->xf[11]);
        count[3]++;
    }
    /* and the lights: as many of each kind on as the plan says (floor_gen.c light_list) */
    int lights = 0;
    for (int i = 0; i < P->nlight; ++i) lights += (P->light[i].bits >> state & 1u) && P->item[P->light[i].item].kind != FI_CORE;
    int mine = 0;
    for (int i = 0; i < o.nlight; ++i) mine += o.light[i].kind != OL_SCREEN;
    if (lights != mine) { fprintf(stderr, "%s, %s: %d lights on, %d in the plan\n", name, LIGHT_STATE_NAMES[state], mine, lights); bad++; }
    free(used);
    office_build_free(&o);
    scene_free(&s);
    if (bad) fprintf(stderr, "%s, %s: %d pieces differ\n", name, LIGHT_STATE_NAMES[state], bad);
    return bad == 0;
}

int parts_check(const char *assets, const char *only) {
    if (!floor_catalogue_load(assets)) return 1;
    FloorPlan *P = malloc(sizeof(FloorPlan));
    if (!P) return 1;
    int failed = 0, scenes = 0, count[4] = { 0 };
    float worst = 0.0f;
    for (int i = 0; i < FLOOR_CATALOGUE_COUNT; ++i) {
        const FloorEntry *e = &FLOOR_CATALOGUE[i];
        if (!e->rings || (only && strcmp(only, e->name))) continue;
        if (!floor_plan(&e->p, P)) { fprintf(stderr, "%s: %s\n", e->name, P->why); failed++; continue; }
        for (int state = 0; state < LIGHTS_COUNT; ++state) {
            if (!only && state != i % LIGHTS_COUNT) continue;   /* each in one state, by turns: the pieces are the same in all */
            failed += !scene_parts(e->name, P, state, assets, count, &worst);
            scenes++;
        }
    }
    free(P);
    printf("parts: %d modules, %d failed: %d pieces where the bake has them (%.2f mm off at most), %d by place; %d only the game's, %d only the bakes'\n",
           scenes, failed, count[0], worst * 1000.0f, count[3], count[1], count[2]);
    return failed != 0;
}
