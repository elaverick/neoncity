#include "pmodel.h"
#include "models.h"
#include "plant.h"
#include "pmodel_food.h"
#include <math.h>

/* ===========================================================================
 * The office floors' furniture and fittings as kit modules (explorable interiors EI3; docs/explorable-interiors-target.md,
 * "The furniture in the game"): what src/office/floor_scene.c sets down in a bake, at game weight. A module's frame is its
 * piece's there (Furniture, src/office/furniture.h), so a plan's items place both alike: standing on y = 0, centred on x
 * and z, its front to +z; the cards, the books and the plain box are unit cubes about their middle, which an instance
 * stretches.
 *
 * The pieces are authored models (models.h PM_OFFICE, tools/office_pack.py), a level of the file for each of the kit's; a
 * module is empty where its model isn't loaded (the labs). All are one kit material, PMAT_OFFICE, the vertex's piece
 * saying what it is made of (OM_*, shaders/city/office.glsl); their occlusion is in their maps, so none is baked here
 * (pm_module_mesh).
 * ========================================================================= */

#ifndef PI_F
#define PI_F 3.14159265f
#endif

static void model_mesh(Pm *pm, int model, int what) {
    const Model *M = pm_model_source ? pm_model_source(model) : NULL;
    if (!M) return;
    pm->support = pm->maxlen = 0.0f;
    pm_mat(pm, PMAT_OFFICE);
    pm->part = (uint8_t)what;
    const uint32_t v0 = pm->out->nv;
    for (uint32_t i = 0; i < M->nv; ++i) {
        const ModelVertex *v = &M->v[i];
        pm_vert(pm, v->p, v->n, v->uv[0], v->uv[1]);
    }
    for (uint32_t t = 0; t + 2 < M->ni; t += 3) pm_tri(pm, v0 + M->ix[t], v0 + M->ix[t + 1], v0 + M->ix[t + 2]);
}

/* a piece at the level being built (its file's lod0, lod1, lod2) */
static void piece(Pm *pm, int op) { model_mesh(pm, PM_OFFICE + op * PM_OFFICE_LODS + pm->lod, op); }

void m_o_chair(Pm *pm) { piece(pm, OP_CHAIR); }
void m_o_desk(Pm *pm) { piece(pm, OP_DESK); }
void m_o_computer(Pm *pm) { piece(pm, OP_COMPUTER); }
void m_o_lamp(Pm *pm) { piece(pm, OP_LAMP); }
void m_o_partition(Pm *pm) { piece(pm, OP_PARTITION); }
void m_o_cabinet(Pm *pm) { piece(pm, OP_CABINET); }
void m_o_blackboard(Pm *pm) { piece(pm, OP_BLACKBOARD); }
void m_o_intray(Pm *pm) { piece(pm, OP_INTRAY); }
void m_o_phone(Pm *pm) { piece(pm, OP_PHONE); }
void m_o_pen(Pm *pm) { piece(pm, OP_PEN); }
void m_o_armchair(Pm *pm) { piece(pm, OP_ARMCHAIR); }
void m_o_printer(Pm *pm) { piece(pm, OP_PRINTER); }
void m_o_side_table(Pm *pm) { piece(pm, OP_SIDE_TABLE); }
void m_o_table(Pm *pm) { piece(pm, OP_TABLE); }
void m_o_screen(Pm *pm) { model_mesh(pm, PM_O_SCREEN, OM_SCREEN); }
void m_o_diffuser(Pm *pm) { model_mesh(pm, PM_O_DIFFUSER, OM_GLOW); }
void m_o_sofa(Pm *pm) { model_mesh(pm, PM_SOFA, OM_SOFA); }
void m_o_table_lamp(Pm *pm) { model_mesh(pm, PM_OFFICE + OP_TABLE_LAMP * PM_OFFICE_LODS + pm->lod, OM_TABLE_LAMP); }
void m_o_shade(Pm *pm) { model_mesh(pm, PM_O_SHADE, OM_SHADE); }

/* ------------------------------------------------------- the printed matter --- */

/* A face of the unit cube: its corners from the image's top left, counter-clockwise from outside, and the image's
 * rectangle on it (u0, v0, u1, v1). As furniture.c's card_mesh and book_mesh. */
static void face(Pm *pm, const float c[12], const float r[4]) {
    const float uv[4][2] = { { r[0], r[1] }, { r[0], r[3] }, { r[2], r[3] }, { r[2], r[1] } };
    const float a[3] = { c[3] - c[0], c[4] - c[1], c[5] - c[2] }, b[3] = { c[6] - c[0], c[7] - c[1], c[8] - c[2] };
    const float n[3] = { a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0] };
    uint32_t v[4];
    for (int i = 0; i < 4; ++i) v[i] = pm_vert(pm, c + i * 3, n, uv[i][0], uv[i][1]);
    pm_quad(pm, v[0], v[1], v[2], v[3]);
}
static const float WHOLE[4] = { 0.0f, 0.0f, 1.0f, 1.0f };
static const float CUBE[6][12] = {
    { -0.5f, 0.5f, 0.5f,  -0.5f, -0.5f, 0.5f,  0.5f, -0.5f, 0.5f,  0.5f, 0.5f, 0.5f },       /* +z */
    { 0.5f, 0.5f, -0.5f,  0.5f, -0.5f, -0.5f,  -0.5f, -0.5f, -0.5f,  -0.5f, 0.5f, -0.5f },   /* -z */
    { -0.5f, 0.5f, -0.5f,  -0.5f, 0.5f, 0.5f,  0.5f, 0.5f, 0.5f,  0.5f, 0.5f, -0.5f },       /* +y */
    { -0.5f, -0.5f, 0.5f,  -0.5f, -0.5f, -0.5f,  0.5f, -0.5f, -0.5f,  0.5f, -0.5f, 0.5f },   /* -y */
    { 0.5f, 0.5f, 0.5f,  0.5f, -0.5f, 0.5f,  0.5f, -0.5f, -0.5f,  0.5f, 0.5f, -0.5f },       /* +x */
    { -0.5f, 0.5f, -0.5f,  -0.5f, -0.5f, -0.5f,  -0.5f, -0.5f, 0.5f,  -0.5f, 0.5f, 0.5f },   /* -x */
};
static void cube(Pm *pm, int what) {
    pm_mat(pm, PMAT_OFFICE);
    pm->part = (uint8_t)what;
    for (int f = 0; f < 6; ++f) face(pm, CUBE[f], WHOLE);
}
void m_o_card(Pm *pm) { cube(pm, OM_PRINT); }
void m_o_rug(Pm *pm) { cube(pm, OM_RUG); }
void m_o_box(Pm *pm) { cube(pm, OM_PLAIN); }
void m_o_glow(Pm *pm) { cube(pm, OM_GLOW); }
void m_o_lift(Pm *pm) {   /* its face to +z says something; the rest is its body */
    pm_mat(pm, PMAT_OFFICE);
    for (int f = 0; f < 6; ++f) { pm->part = f ? OM_METAL : OM_LIFT; face(pm, CUBE[f], WHOLE); }
}
/* EI9c: a sign's plate: what it says is on its +z, its edges are the steel it is cut from, its back is painted dark */
void m_o_sign(Pm *pm) {
    pm_mat(pm, PMAT_OFFICE);
    for (int f = 0; f < 6; ++f) { pm->part = (uint8_t)(f == 0 ? OM_SIGN : OM_FINISH + (f == 1 ? OFFICE_PLAIN_MULLION : OFFICE_PLAIN_STEEL)); face(pm, CUBE[f], WHOLE); }
}
/* A module of the vendors' kit among an office's things: the same mesh, each of its materials an office's finish, so that it is lit as they are. */
static void borrowed(Pm *pm, void (*module)(Pm *)) {
    const uint32_t v0 = pm->out->nv;
    module(pm);
    for (uint32_t i = v0; i < pm->out->nv; ++i) {
        PmVertex *v = &pm->out->v[i];
        const int m = v->mat;
        v->part = (uint8_t)(OM_FINISH + (m == PMAT_STAINLESS || m == PMAT_STEEL ? OFFICE_PLAIN_STEEL : m == PMAT_CERAMIC || m == PMAT_PAPER || m == PMAT_DIAL ? OFFICE_PLAIN_PALE : OFFICE_PLAIN_DARK));
        v->mat = PMAT_OFFICE;
    }
}
void m_o_espresso(Pm *pm) { borrowed(pm, m_espresso); }
void m_o_cups(Pm *pm) { borrowed(pm, m_cup_stack); }
void m_o_cafe_table(Pm *pm) { borrowed(pm, m_cafe_table); }
void m_o_stool(Pm *pm) { borrowed(pm, m_low_stool); }
/* a pane of glass: a square a metre each way about its middle, facing +z, seen from both sides (pm_module_glass) */
void m_o_pane(Pm *pm) {
    pm_mat(pm, PMAT_OFFICE);
    pm->part = OM_GLASS;
    static const float Q[12] = { -0.5f, 0.5f, 0.0f,  -0.5f, -0.5f, 0.0f,  0.5f, -0.5f, 0.0f,  0.5f, 0.5f, 0.0f };
    face(pm, Q, WHOLE);
}
/* a prism a metre high whose foot is a right angle's triangle, a metre along x and z from it: a slab's cut corner */
void m_o_wedge(Pm *pm) {
    static const float P[3][2] = { { 0, 0 }, { 1, 0 }, { 0, 1 } }, N[3][2] = { { 0, -1 }, { 0.70710678f, 0.70710678f }, { -1, 0 } };
    pm->support = pm->maxlen = 0.0f;
    pm_mat(pm, PMAT_OFFICE);
    pm->part = OM_PLAIN;
    for (int y = 0; y < 2; ++y) {
        const float n[3] = { 0.0f, y ? 1.0f : -1.0f, 0.0f };
        uint32_t v[3];
        for (int i = 0; i < 3; ++i) { const float p[3] = { P[i][0], (float)y, P[i][1] }; v[i] = pm_vert(pm, p, n, P[i][0], P[i][1]); }
        pm_tri(pm, v[0], v[1], v[2]);
    }
    for (int i = 0; i < 3; ++i) {
        const float *a = P[i], *b = P[(i + 1) % 3], n[3] = { N[i][0], 0.0f, N[i][1] };
        const float c[4][3] = { { a[0], 0, a[1] }, { b[0], 0, b[1] }, { b[0], 1, b[1] }, { a[0], 1, a[1] } };
        uint32_t v[4];
        for (int k = 0; k < 4; ++k) v[k] = pm_vert(pm, c[k], n, c[k][0] + c[k][2], c[k][1]);
        pm_quad(pm, v[0], v[1], v[2], v[3]);
    }
}

/* a book: covers on the image's left 5/8, the spine in the next 1/8, page edges on the last 1/4 (tools/interior_models.py) */
static void book(Pm *pm, int standing) {
    static const float C[6][12] = {   /* lying: cover up, spine to -x, head to -z */
        { -0.5f, 0.5f, -0.5f,  -0.5f, 0.5f, 0.5f,  0.5f, 0.5f, 0.5f,  0.5f, 0.5f, -0.5f },
        { 0.5f, -0.5f, -0.5f,  0.5f, -0.5f, 0.5f,  -0.5f, -0.5f, 0.5f,  -0.5f, -0.5f, -0.5f },
        { -0.5f, -0.5f, -0.5f,  -0.5f, -0.5f, 0.5f,  -0.5f, 0.5f, 0.5f,  -0.5f, 0.5f, -0.5f },
        { 0.5f, 0.5f, -0.5f,  0.5f, 0.5f, 0.5f,  0.5f, -0.5f, 0.5f,  0.5f, -0.5f, -0.5f },
        { 0.5f, 0.5f, 0.5f,  -0.5f, 0.5f, 0.5f,  -0.5f, -0.5f, 0.5f,  0.5f, -0.5f, 0.5f },
        { -0.5f, 0.5f, -0.5f,  0.5f, 0.5f, -0.5f,  0.5f, -0.5f, -0.5f,  -0.5f, -0.5f, -0.5f },
    };
    static const float COVER[4] = { 0.0f, 0.0f, 0.625f, 1.0f }, SPINE[4] = { 0.625f, 0.0f, 0.75f, 1.0f }, PAGES[4] = { 0.75f, 0.0f, 1.0f, 1.0f };
    const float *R[6] = { COVER, COVER, SPINE, PAGES, PAGES, PAGES };
    pm_mat(pm, PMAT_OFFICE);
    pm->part = OM_PRINT;
    for (int f = 0; f < 6; ++f) {
        float c[12];
        for (int i = 0; i < 4; ++i) {   /* standing: the spine edge (-x) turns to +z, the cover (+y) to +x, the head (-z) up */
            const float x = C[f][i * 3], y = C[f][i * 3 + 1], z = C[f][i * 3 + 2];
            c[i * 3] = standing ? y : x; c[i * 3 + 1] = standing ? -z : y; c[i * 3 + 2] = standing ? -x : z;
        }
        face(pm, c, R[f]);
    }
}
void m_o_book_flat(Pm *pm) { book(pm, 0); }
void m_o_book_up(Pm *pm) { book(pm, 1); }

/* ------------------------------------------------------------ the fittings --- */

/* a box from corner to corner, of what */
static void block(Pm *pm, int what, float x0, float y0, float z0, float x1, float y1, float z1) {
    pm_push(pm);
    pm_translate(pm, 0.5f * (x0 + x1), 0.5f * (y0 + y1), 0.5f * (z0 + z1));
    pm_scale(pm, x1 - x0, y1 - y0, z1 - z0);
    cube(pm, what);
    pm_pop(pm);
}
/* a mug: a cylinder of radius 1 and height 1 on y = 0 (floor_scene.c cylinder_mesh), which an instance stretches */
void m_o_mug(Pm *pm) {
    static const PmProf P[4] = { { 0.0f, 0.0f, 1 }, { 1.0f, 0.0f, 1 }, { 1.0f, 1.0f, 1 }, { 0.0f, 1.0f, 1 } };
    pm->support = pm->maxlen = 0.0f;
    pm_mat(pm, PMAT_OFFICE);
    pm->part = OM_MUG;
    pm_lathe(pm, P, 4, pm->lod == PM_LOD0 ? 20 : pm->lod == PM_LOD1 ? 12 : 6, 0.0f, 0.0f);
}
/* the ceiling's panel, 1.2 m square and 8 cm deep, its lit face down on y = 0 (the lobbies' fitting) */
void m_o_troffer(Pm *pm) { block(pm, OM_TROFFER, -0.6f, 0.0f, -0.6f, 0.6f, 0.08f, 0.6f); }
/* a hung light along x, 1.6 m: its body from y = 0 up, the light it sheds down and the 40% of it up */
void m_o_pendant(Pm *pm) {
    block(pm, OM_METAL, -0.8f, 0.0f, -0.06f, 0.8f, 0.05f, 0.06f);
    block(pm, OM_GLOW, -0.78f, -0.004f, -0.05f, 0.78f, 0.0f, 0.05f);
    block(pm, OM_GLOW, -0.78f, 0.05f, -0.05f, 0.78f, 0.054f, 0.05f);
}
/* ------------------------------------------------------------- the plants --- */

const PmPlantSource *pm_plant_source = NULL;

/* The lobbies' plants (src/gen/plant.c), one of each species OFFICE_PLANT_H tall over its soil, the soil at y = 0. A leaf is
 * a single surface, and the kit is drawn without its back faces, so each is laid both ways round; its openness rides in the
 * occlusion and its tint in the wear, as nothing else here uses them. */
static void plant(Pm *pm, int species) {
    static const int MOST[PM_LODS] = { 0, 0, 440 };   /* (a limit takes leaves off: only far off) */
    if (!pm_plant_source) return;
    PlantParams p;
    pm_plant_source->defaults(&p, species, PLANT_OFFICE_SEED(species));
    p.height = OFFICE_PLANT_H;
    p.quality = pm->lod == PM_LOD2 ? PQ_LOW : PQ_MEDIUM;   /* the same near and middling: the middle level casts the shadows (kit_gpu.c), and a leaf's own would show */
    p.maxTris = MOST[pm->lod];
    p.floorDepth = PLANT_OFFICE_DEPTH;
    PlantMesh m = { 0 };
    if (pm_plant_source->build(&p, &m)) {
        pm->support = pm->maxlen = 0.0f;
        pm_mat(pm, PMAT_OFFICE);
        for (uint32_t i = 0; i + 2 < m.count; i += 3) {
            uint32_t v[3];
            const bool leaf = m.v[i].part == PP_LEAF;
            pm->part = (uint8_t)(leaf ? OM_LEAF + m.v[i].kind : OM_BARK + m.v[i].kind);
            for (int k = 0; k < 3; ++k) {
                const PlantVertex *q = &m.v[i + (uint32_t)k];
                v[k] = pm_vert(pm, q->p, q->n, q->uv[0], q->uv[1]);
                pm->out->v[v[k]].occ = q->ao;
                pm->out->v[v[k]].wear = q->tint;
            }
            const uint32_t was = pm->out->ni;
            pm_tri(pm, v[0], v[1], v[2]);
            if (!leaf || pm->out->ni == was) continue;
            pm_tri(pm, v[0], v[1], v[2]);
            uint32_t *ix = pm->out->idx + pm->out->ni - 3, t = ix[1];
            ix[1] = ix[2]; ix[2] = t;
        }
    }
    pm_plant_source->release(&m);
}
void m_o_plant0(Pm *pm) { plant(pm, 0); }
void m_o_plant1(Pm *pm) { plant(pm, 1); }
void m_o_plant2(Pm *pm) { plant(pm, 2); }
void m_o_plant3(Pm *pm) { plant(pm, 3); }
void m_o_plant4(Pm *pm) { plant(pm, 4); }
void m_o_plant5(Pm *pm) { plant(pm, 5); }
