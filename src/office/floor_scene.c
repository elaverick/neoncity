#include "kit.h"
#include "floor_gen.h"
#include "floor_tiles.h"
#include "furniture.h"
#include "plant.h"

/* A planned floor (floor_gen.c) as a scene: each item built from the furniture (furniture.h) and the
 * kit's boxes and meshes, its lights on as the module's light state says. */

/* What a generated floor adds to the kit. */
typedef struct Extra {
    int pedLight, mug, canvas, ink[5], panel;
    int cyl;      /* a cylinder of radius 1, height 1, standing on y = 0 */
    int steel, liftLamp;   /* a ring tile's: the lifts' doors, and the lamp over each */
} Extra;

static int cylinder_mesh(Scene *s) {
    enum { N = 14 };
    float v[(N * 2 + 2) * 3];
    uint32_t ix[N * 12], n = 0;
    for (int i = 0; i < N; ++i) {
        float a = (float)i / N * 2.0f * PI_F;
        v[i * 6 + 0] = cosf(a); v[i * 6 + 1] = 0.0f; v[i * 6 + 2] = sinf(a);
        v[i * 6 + 3] = cosf(a); v[i * 6 + 4] = 1.0f; v[i * 6 + 5] = sinf(a);
    }
    v[N * 6 + 0] = 0; v[N * 6 + 1] = 0; v[N * 6 + 2] = 0;
    v[N * 6 + 3] = 0; v[N * 6 + 4] = 1; v[N * 6 + 5] = 0;
    for (uint32_t i = 0; i < N; ++i) {
        uint32_t j = (i + 1) % N, a = i * 2, b = a + 1, c = j * 2, d = c + 1, bot = N * 2, top = N * 2 + 1;
        uint32_t t[12] = { a, b, c, c, b, d, top, d, b, bot, a, c };
        memcpy(ix + n, t, sizeof(t));
        n += 12;
    }
    return mesh_add(s, v, N * 2 + 2, ix, n);
}

static Extra extra_make(Scene *s, Kit *k, int style, bool tile) {
    Extra e;
    e.pedLight = mat_add(s, 0.62f, 0.60f, 0.56f, 0, 0, 0);      /* the reference's pale pedestals */
    mat_surface(s, e.pedLight, 0.4f, 0.0f, 0.0f, 0.0f);
    e.mug = mat_add(s, 0.05f, 0.05f, 0.055f, 0, 0, 0);
    mat_surface(s, e.mug, 0.25f, 0.0f, 0.0f, 0.0f);
    e.canvas = mat_add(s, 0.62f, 0.58f, 0.50f, 0, 0, 0);
    static const float I[5][3] = { { 0.03f, 0.03f, 0.035f }, { 0.55f, 0.14f, 0.06f }, { 0.65f, 0.38f, 0.10f }, { 0.08f, 0.16f, 0.25f }, { 0.20f, 0.05f, 0.16f } };
    for (int i = 0; i < 5; ++i) e.ink[i] = mat_add(s, I[i][0], I[i][1], I[i][2], 0, 0, 0);
    e.panel = mat_add(s, 0.09f, 0.06f, 0.04f, 0, 0, 0);          /* a wood-panelled wall */
    mat_surface(s, e.panel, 0.4f, 0.0f, 0.0f, 0.0f);
    e.cyl = cylinder_mesh(s);
    /* the styles' surfaces */
    if (style == FS_EXEC) {
        BakeMat *w = &s->mats[k->wood];
        w->albedo[0] = 0.14f; w->albedo[1] = 0.075f; w->albedo[2] = 0.04f;   /* warm walnut */
    }
    /* the floor plain: what covers it is each floor's own (office_finish.h), laid over this by the engine */
    BakeMat *f = &s->mats[k->floor];
    f->albedo[0] = f->albedo[1] = f->albedo[2] = FLOOR_BAKED_ALBEDO;
    mat_surface(s, k->floor, 0.95f, 0.0f, 0.0f, 0.0f);
    e.steel = e.liftLamp = 0;
    if (tile) {
        e.steel = mat_add(s, 0.50f, 0.48f, 0.45f, 0, 0, 0);
        mat_surface(s, e.steel, 0.3f, 1.0f, 0.0f, 0.0f);
        e.liftLamp = mat_light(s, 12.0f, 0.34f * 0.07f, 2400.0f, 1.0f);
    }
    return e;
}

static float yaw_of(int dir) { return (float)dir * PI_F * 0.5f; }

/* A float in 0..1 from a seed and a tag, for how a thing looks: never the layout. */
static float look(uint32_t seed, uint32_t tag) {
    uint32_t s = (seed ^ (tag * 0x9E3779B1u)) | 1u;
    for (int i = 0; i < 3; ++i) { s ^= s << 13; s ^= s >> 17; s ^= s << 5; }
    return (float)(s >> 8) * (1.0f / 16777216.0f);
}

/* A variant for one piece: mostly the one its floor's run of them shares, the odd one out of step. */
static int variant_of(uint32_t seed, uint32_t tag) {
    return look(seed, tag) < 0.7f ? (int)(look(seed & 0xFFFFFF00u, tag + 1u) * 2.99f) : (int)(look(seed, tag + 2u) * 2.99f);
}

/* A thin card of a material, centred at (x, y, z) in the frame turned by yaw; its image on the face to look at. */
static void card_at(Scene *s, const Furniture *f, int mat, float x, float y, float z, float yaw, float w, float h, float d) {
    inst_add(s, f->card, mat, 0, x, y, z, w, h, d, yaw);
}

static void build_desk(Scene *s, const Kit *k, const Extra *e, const Furniture *f, const FloorItem *it, int state) {
    float yaw = yaw_of(it->dir), w = it->a, ox = it->ox, oz = it->oz, c = cosf(yaw), n = sinf(yaw);
    uint32_t sd = it->seed;
#define WX(LX, LZ) (ox + c * (LX) + n * (LZ))
#define WZ(LX, LZ) (oz - n * (LX) + c * (LZ))
#define B(M, FL, X, Y, Z, SX, SY, SZ) box_local(s, (M), (FL), ox, oz, yaw, (X), (Y), (Z), (SX), (SY), (SZ), 0.0f)
    /* The desk, stretched to its plan: back 5 cm clear of the line it stands on, where a partition's feet go. */
    const float back = 0.05f, depth = 0.75f, top = f->desk.mx[1];
    float dw = f->desk.mx[0] - f->desk.mn[0], dd = f->desk.mx[2] - f->desk.mn[2];
    piece_place(s, &f->desk, variant_of(sd, 70u), BF_LEAKY, WX(0.0f, back + depth * 0.5f), 0.0f, WZ(0.0f, back + depth * 0.5f), yaw, w / dw, 1.0f, depth / dd);
    if ((it->bit[3] >> state) & 1u) B(k->stripOn, BF_EMITTER, 0.0f, top - 0.056f, 0.3f, 0.6f, 0.004f, 0.015f);   /* in the kneehole, under the top */

    /* the computer, in the middle or a hand's breadth off it, facing its user */
    const Piece *pc = &f->computer;
    float cz = back + 0.02f + (pc->mx[2] - pc->mn[2]) * 0.5f, cx = (look(sd, 88u) - 0.5f) * 0.12f;
    if (it->variant) {
        piece_place(s, pc, 0, 0, WX(cx, cz), top, WZ(cx, cz), yaw, 1.0f, 1.0f, 1.0f);
        if ((it->bit[0] >> state) & 1u)
            inst_add(s, pc->extra, f->screen[(int)(look(sd, 80u) * 3.99f)], BF_EMITTER, WX(cx, cz), top, WZ(cx, cz), 1, 1, 1, yaw);
    }

    /* a banker's lamp at the back corner, its shade towards the user */
    float free = it->b != 0.0f ? -it->b : (look(sd, 1u) < 0.5f ? 1.0f : -1.0f);   /* the side without it */
    if (it->b != 0.0f) {
        float lx = it->b * (w * 0.5f - 0.16f), lz = back + 0.17f;
        bool on = (it->bit[2] >> state) & 1u;
        piece_place(s, &f->lamp, 0, 0, WX(lx, lz), top, WZ(lx, lz), yaw, 1.0f, 1.0f, 1.0f);
        if (on) {
            inst_add(s, f->lamp.extra, k->lampOn, BF_EMITTER, WX(lx, lz), top, WZ(lx, lz), 1, 1, 1, yaw);
            light_add(s, WX(lx, lz + 0.05f), top + 0.25f, WZ(lx, lz + 0.05f), 0.9f, 0.52f, 0.22f);
        }
    }

    /* what people leave out */
    float y = top + 0.0015f;
    int sheets = it->variant == 0 ? (look(sd, 5u) < 0.3f ? 1 : 0) : (look(sd, 5u) < 0.7f ? 1 + (int)(look(sd, 6u) * 2.99f) : 0);
    float px = -free * w * (0.1f + 0.22f * look(sd, 7u));
    for (int i = 0; i < sheets; ++i) {   /* A4, on its side across the desk's front */
        float spin = PI_F * 0.5f + (look(sd, 90u + (uint32_t)i) - 0.5f) * 0.4f;
        float sx = px + (look(sd, 95u + (uint32_t)i) - 0.5f) * 0.05f, sz = back + 0.62f + (look(sd, 99u + (uint32_t)i) - 0.5f) * 0.04f;
        card_at(s, f, f->paper[(int)(look(sd, 103u + (uint32_t)i) * 3.99f)], WX(sx, sz), y, WZ(sx, sz), yaw + spin, 0.297f, 0.0012f, 0.21f);
        y += 0.0014f;
    }
    if (sheets && look(sd, 8u) < 0.5f)
        piece_place(s, &f->pen, 0, 0, WX(px, back + 0.62f), y, WZ(px, back + 0.62f), yaw + look(sd, 9u) * 6.28f, 1.0f, 1.0f, 1.0f);
    if (look(sd, 50u) < 0.5f) {
        float x = free * (w * 0.5f - 0.13f), z = back + 0.58f;
        piece_place(s, &f->phone, 0, 0, WX(x, z), top, WZ(x, z), yaw + (look(sd, 51u) - 0.5f) * 0.6f, 1.0f, 1.0f, 1.0f);
    }
    if (it->variant < 2 && w >= 1.5f && look(sd, 52u) < 0.45f) {
        float x = free * (w * 0.5f - 0.2f), z = back + 0.16f;
        piece_place(s, &f->intray, 0, BF_OPEN, WX(x, z), top, WZ(x, z), yaw + (look(sd, 53u) - 0.5f) * 0.2f, 1.0f, 1.0f, 1.0f);
    } else if (it->variant == 1 && look(sd, 3u) < 0.45f) {   /* or a stack of books */
        float bx = free * (w * 0.5f - 0.16f);
        int books = 2 + (int)(look(sd, 4u) * 3.0f);
        for (int i = 0; i < books; ++i) {
            float by = top + 0.017f + 0.036f * (float)i, bz = back + 0.2f;
            inst_add(s, f->bookFlat, f->book[(int)(look(sd, 10u + (uint32_t)i) * ((float)FURNITURE_BOOKS - 0.01f))], 0, WX(bx, bz), by, WZ(bx, bz),
                     0.20f + 0.04f * look(sd, 20u + (uint32_t)i), 0.034f, 0.27f, yaw + (look(sd, 30u + (uint32_t)i) - 0.5f) * 0.5f);
        }
    }
    if (it->variant > 0 && look(sd, 54u) < 0.6f) {
        float mx = free * w * 0.3f, mz = back + 0.48f;
        inst_add(s, e->cyl, e->mug, 0, WX(mx, mz), top, WZ(mx, mz), 0.04f, 0.095f, 0.04f, 0.0f);
    }

    /* the chair, somewhere near its desk, facing it */
    float jx = (look(sd, 55u) - 0.5f) * 0.3f, sp = (look(sd, 40u) - 0.5f) * 0.7f, lz = 1.22f;
    piece_place(s, &f->chair, variant_of(sd, 60u), BF_LEAKY, WX(jx, lz), 0.0f, WZ(jx, lz), yaw + PI_F + sp, 1.0f, 1.0f, 1.0f);
#undef B
}

/* A run of partitions on their feet between the desks: one per desk's width or so, stretched to the
 * run's share and the plan's height, narrow in the foot so it stands between the desks' backs. A chart
 * or two pinned on the pale upper panels. */
static void build_panel(Scene *s, const Kit *k, const Furniture *f, const FloorItem *it, int state) {
    const Piece *p = &f->partition;
    bool alongZ = it->dir == 1;
    float len = alongZ ? it->z1 - it->z0 : it->x1 - it->x0, yaw = alongZ ? PI_F * 0.5f : 0.0f;
    int n = (int)fmaxf(roundf(len / 1.7f), 1.0f);
    float seg = len / (float)n, pw = p->mx[0] - p->mn[0], ph = p->mx[1] - p->mn[1], pd = p->mx[2] - p->mn[2];
    float sz = 0.09f / pd, face = 0.0177f * 0.84f * sz + 0.0015f;   /* the panel's half thickness, as packed, stretched: and a card's */
    float c = cosf(yaw), m = sinf(yaw);
    for (int i = 0; i < n; ++i) {
        float along = ((float)i + 0.5f) * seg;
        float x = alongZ ? (it->x0 + it->x1) * 0.5f : it->x0 + along, z = alongZ ? it->z0 + along : (it->z0 + it->z1) * 0.5f;
        piece_place(s, p, 0, 0, x, 0.0f, z, yaw, seg / pw, FLOOR_PANEL_H / ph, sz);
        uint32_t sd = (uint32_t)(i * 2654435761u) ^ (uint32_t)(x * 97.0f) ^ ((uint32_t)(z * 89.0f) << 12);
        for (int side = 0; side < 2; ++side) {
            uint32_t t = (uint32_t)side * 16u;
            if (look(sd, 1u + t) > 0.55f) continue;
            float lx = (look(sd, 2u + t) - 0.5f) * (seg - 0.6f), lz = side ? -face : face;
            float wx = x + c * lx + m * lz, wz = z - m * lx + c * lz;
            inst_add(s, f->card, f->chart[(int)(look(sd, 3u + t) * 5.99f)], 0, wx, 1.08f + (look(sd, 4u + t) - 0.5f) * 0.05f, wz, 0.42f, 0.297f, 0.002f, yaw + (side ? PI_F : 0.0f));
        }
    }
    if ((it->bit[0] >> state) & 1u) box(s, k->coveOn, BF_EMITTER, it->x0, FLOOR_PANEL_H, it->z0, it->x1, FLOOR_PANEL_H + 0.004f, it->z1);
}

static void build_pendant(Scene *s, const Kit *k, const FloorItem *it, float y, int state) {
    bool on = (it->bit[0] >> state) & 1u;
    float x = it->ox, z = it->oz, hx = it->dir ? 0.06f : 0.8f, hz = it->dir ? 0.8f : 0.06f, dx = it->dir ? 0.05f : 0.78f, dz = it->dir ? 0.78f : 0.05f;
    box(s, k->pendantOff, BF_EMITTER, x - hx, y, z - hz, x + hx, y + 0.05f, z + hz);
    if (on) {
        box(s, k->pendantOn, BF_EMITTER, x - dx, y - 0.004f, z - dz, x + dx, y, z + dz);
        box(s, k->pendantUp, BF_EMITTER, x - dx, y + 0.05f, z - dz, x + dx, y + 0.054f, z + dz);
        light_add(s, x, y - 0.03f, z, 9.0f, 6.8f, 4.3f);
    }
    /* on two wires from its trunking, and the cable that feeds it */
    float wx = it->dir ? 0.0f : 0.7f, wz = it->dir ? 0.7f : 0.0f, up = floor_trunk_y(s->ceilY);
    for (int w = -1; w <= 1; w += 2)
        box(s, k->wire, 0, x + wx * (float)w - 0.004f, y + 0.05f, z + wz * (float)w - 0.004f, x + wx * (float)w + 0.004f, up, z + wz * (float)w + 0.004f);
}

/* A ceiling light: its face at the ceiling line, its gear in a box between it and its trunking. */
static void build_troffer(Scene *s, const Kit *k, const Furniture *fu, const FloorItem *it, int state) {
    const float x = it->ox, z = it->oz, y = floor_line(s->ceilY) - FLOOR_PANEL_PROUD, hx = it->dir ? 0.09f : 0.45f, hz = it->dir ? 0.45f : 0.09f;
    inst_add(s, fu->card, k->trofferOff, BF_EMITTER, x, y + 0.04f, z, it->x1 - it->x0, 0.08f, it->z1 - it->z0, 0.0f);
    if ((it->bit[0] >> state) & 1u) inst_add(s, fu->card, k->trofferOn, BF_EMITTER, x, y - 0.002f, z, 1.2f, 0.004f, 1.2f, 0.0f);
    box(s, k->trunk, 0, x - hx, y + 0.08f, z - hz, x + hx, floor_trunk_y(s->ceilY), z + hz);
}

static void build_room(Scene *s, const Kit *k, const Furniture *f, const FloorPlan *P, const FloorItem *it, int state) {
    float xa = it->x0, xb = it->x1, za = it->z0, zb = it->z1, g = 0.006f, c = s->ceilY, top = floor_room_top(P), door = it->a;
    float zd = it->dir == 0 ? za : zb, zo = it->dir == 0 ? zb : za;
    bool near = it->variant == 0, start = it->variant < 2;   /* else the building's glass is that wall */
    if (near) box(s, k->glass, BF_GLASS, xa, 0.0f, zo - g, xb, top, zo + g);
    if (start) box(s, k->glass, BF_GLASS, xa - g, 0.0f, za, xa + g, top, zb);
    box(s, k->glass, BF_GLASS, xb - g, 0.0f, za, xb + g, top, zb);
    box(s, k->glass, BF_GLASS, xa, 0.0f, zd - g, door - 0.5f, top, zd + g);
    box(s, k->glass, BF_GLASS, door + 0.5f, 0.0f, zd - g, xb, top, zd + g);
    box(s, k->glass, BF_GLASS, door - 0.5f, 2.15f, zd - g, door + 0.5f, top, zd + g);
    for (int side = near ? 0 : 1; side < 2; ++side) {
        float z = side ? zb : za;
        box(s, k->coreWall, 0, xa - 0.05f, top, z - 0.05f, xb + 0.05f, c, z + 0.05f);
        for (float x = xa; x <= xb + 0.01f; x += (xb - xa) / 4.0f)
            if (side != (it->dir == 2) || fabsf(x - door) > 0.53f) box(s, k->mullion, 0, x - 0.025f, 0.0f, z - 0.03f, x + 0.025f, top, z + 0.03f);
        /* the manifestation band */
        for (int part = 0; part < 2; ++part) {
            float a = part ? door + 0.5f : xa, b = part ? xb : door - 0.5f;
            if (side != (it->dir == 2)) { if (part) continue; a = xa; b = xb; }
            box(s, k->band, 0, a, 1.0f, z - g - 0.003f, b, 1.1f, z - g);
        }
    }
    if (start) box(s, k->coreWall, 0, xa - 0.05f, top, za, xa + 0.05f, c, zb);
    box(s, k->coreWall, 0, xb - 0.05f, top, za, xb + 0.05f, c, zb);
    box(s, k->frame, 0, door - 0.53f, 0.0f, zd - 0.03f, door - 0.5f, 2.15f, zd + 0.03f);
    box(s, k->frame, 0, door + 0.5f, 0.0f, zd - 0.03f, door + 0.53f, 2.15f, zd + 0.03f);
    box(s, k->frame, 0, door - 0.53f, 2.15f, zd - 0.03f, door + 0.53f, 2.2f, zd + 0.03f);
    FloorTable t = floor_room_table(it);
    const Piece *tb = &f->table;
    piece_place(s, tb, 0, 0, (t.x0 + t.x1) * 0.5f, 0.0f, (t.z0 + t.z1) * 0.5f, 0.0f,
                (t.x1 - t.x0) / (tb->mx[0] - tb->mn[0]), 0.76f / (tb->mx[1] - tb->mn[1]), (t.z1 - t.z0) / (tb->mx[2] - tb->mn[2]));
    uint32_t i = 0;
    for (float x = t.x0 + 0.5f; x < t.x1 - 0.2f; x += 1.0f, ++i) {
        /* a chair's front is its +z: towards the table */
        piece_place(s, &f->chair, variant_of(it->seed, 300u), BF_LEAKY, x, 0.0f, t.z0 - 0.48f, (look(it->seed, 100u + i) - 0.5f) * 0.5f, 1.0f, 1.0f, 1.0f);
        piece_place(s, &f->chair, variant_of(it->seed, 300u), BF_LEAKY, x, 0.0f, t.z1 + 0.48f, PI_F + (look(it->seed, 200u + i) - 0.5f) * 0.5f, 1.0f, 1.0f, 1.0f);
    }
    /* a blackboard at the room's far end from its door, facing the table, where there's room for it and its feet */
    float bw = f->blackboard.mx[0] - f->blackboard.mn[0];
    if (zb - za >= bw + 0.3f && look(it->seed, 400u) < 0.75f) {
        bool atMax = fabsf(door - xa) < fabsf(door - xb);
        float bx = atMax ? xb - 0.4f : xa + 0.4f;
        piece_place(s, &f->blackboard, 0, 0, bx, 0.0f, (za + zb) * 0.5f, atMax ? -PI_F * 0.5f : PI_F * 0.5f, 1.0f, 1.0f, 1.0f);
    }
    float zc = near ? za + 0.05f : zb - 0.07f, zc1 = near ? za + 0.07f : zb - 0.05f;
    if ((it->bit[0] >> state) & 1u) box(s, k->coveOn, BF_EMITTER, xa, top - 0.02f, zc, xb, top, zc1);
}

/* A table lamp on a side table: its foot and stem, and the shade, which is what glows. */
static void build_table_lamp(Scene *s, const Kit *k, const Furniture *fu, const FloorItem *it, float x, float z, int state) {
    const Piece *p = &fu->tableLamp;
    const float yaw = look(it->seed, 60u) * 2.0f * PI_F;
    const bool lit = (it->bit[0] >> state) & 1u;
    piece_place(s, p, 0, 0, x, FLOOR_TABLE_H, z, yaw, 1.0f, 1.0f, 1.0f);
    inst_add(s, p->extra, lit ? k->shadeOn : p->mats[0], lit ? BF_EMITTER : BF_OPEN, x, FLOOR_TABLE_H, z, 1, 1, 1, yaw);
    if (lit) light_add(s, x, 0.9f, z, 1.6f, 1.15f, 0.65f);
}

static void build_lounge(Scene *s, Kit *k, const Furniture *fu, const FloorItem *it, const char *assets, int state) {
    float x = it->ox, z = it->oz, f = it->dir == 2 ? -1.0f : 1.0f;
    float a, b;
    /* the rug, either way round, its image's long side along the sofa */
    inst_add(s, fu->card, fu->rug, 0, x, 0.006f, z, 2.8f, 0.012f, 2.2f, look(it->seed, 1u) < 0.5f ? 0.0f : PI_F);
    sofa(s, k, x, z - f * 0.6f, it->dir == 2 ? PI_F : 0.0f, assets);
    a = fminf(z + f * 0.15f, z + f * 0.55f); b = fmaxf(z + f * 0.15f, z + f * 0.55f);
    box(s, k->marble, 0, x - 0.45f, 0.0f, a, x + 0.45f, 0.38f, b);
    /* the side tables, a lamp on one */
    const Piece *st = &fu->sideTable;
    float sy = FLOOR_TABLE_H / (st->mx[1] - st->mn[1]), tz = z - f * 0.6f, yawT = it->dir == 2 ? PI_F : 0.0f;
    piece_place(s, st, 0, 0, x + 1.7f, 0.0f, tz, yawT, 1.0f, sy, 1.0f);
    piece_place(s, st, 0, 0, x - 1.72f, 0.0f, tz, yawT, 1.0f, sy, 1.0f);
    build_table_lamp(s, k, fu, it, x - 1.72f, z - f * 0.6f, state);
    if (it->variant) {   /* two armchairs, facing the sofa and turned a little towards each other */
        for (int side = -1; side <= 1; side += 2) {
            float cx = x + (float)side * 0.9f, cz = z + f * 1.05f;
            float turn = it->dir == 2 ? -(float)side * 0.25f : PI_F + (float)side * 0.25f;
            piece_place(s, &fu->armchair, 0, 0, cx, 0.0f, cz, turn, 1.0f, 1.0f, 1.0f);
        }
    }
}

/* A sofa on its own, and beside it a table with a lamp. */
static void build_sofa(Scene *s, Kit *k, const Furniture *fu, const FloorItem *it, const char *assets, int state) {
    float yaw = it->dir == 2 ? PI_F : 0.0f;
    sofa(s, k, it->ox, it->oz, yaw, assets);
    if (it->b == 0.0f) return;
    const Piece *st = &fu->sideTable;
    float x = it->ox + it->b * 1.7f, z = it->oz;
    piece_place(s, st, 0, 0, x, 0.0f, z, yaw, 1.0f, FLOOR_TABLE_H / (st->mx[1] - st->mn[1]), 1.0f);
    build_table_lamp(s, k, fu, it, x, z, state);
}

/* A canvas facing dir (0 +z, 2 -z) on the wall at (ox, oz): a frame, and bands of colour. */
static void build_art(Scene *s, const Kit *k, const Extra *e, const FloorItem *it) {
    float n = it->dir == 0 ? 1.0f : -1.0f, w = it->a, h = it->b, cy = 1.55f, x = it->ox, z = it->oz;
#define SLAB(M, X0, Y0, X1, Y1, D0, D1) box(s, (M), 0, x + (X0), (Y0), fminf(z + n * (D0), z + n * (D1)), x + (X1), (Y1), fmaxf(z + n * (D0), z + n * (D1)))
    SLAB(k->frame, -w * 0.5f, cy - h * 0.5f, w * 0.5f, cy + h * 0.5f, 0.0f, 0.03f);
    SLAB(e->canvas, -w * 0.5f + 0.04f, cy - h * 0.5f + 0.04f, w * 0.5f - 0.04f, cy + h * 0.5f - 0.04f, 0.03f, 0.033f);
    int shapes = 3 + (int)(look(it->seed, 1u) * 3.0f);
    for (int i = 0; i < shapes; ++i) {
        uint32_t t = (uint32_t)i * 8u;
        float a = look(it->seed, 10u + t), b = look(it->seed, 11u + t), c = look(it->seed, 12u + t), d = look(it->seed, 13u + t);
        float iw = w - 0.08f, ih = h - 0.08f;
        float x0 = -iw * 0.5f + a * iw * 0.7f, x1 = fminf(x0 + iw * (0.1f + 0.5f * c), iw * 0.5f);
        float y0 = cy - ih * 0.5f + b * ih * 0.7f, y1 = fminf(y0 + ih * (0.1f + 0.5f * d), cy + ih * 0.5f);
        SLAB(e->ink[(int)(look(it->seed, 14u + t) * 4.99f)], x0, y0, x1, y1, 0.033f + 0.0015f * (float)i, 0.0345f + 0.0015f * (float)i);
    }
#undef SLAB
}

/* The cabinets, one a slot, stretched to the slot and the run's height; back to back in two rows where the plan has them. */
static void build_filing(Scene *s, const Kit *k, const Extra *e, const Furniture *f, const FloorItem *it) {
    const Piece *p = &f->cabinet;
    float h = it->variant ? 1.9f : 1.05f, zc = (it->z0 + it->z1) * 0.5f;
    int n = (int)floorf((it->x1 - it->x0) / 0.8f + 0.01f);
    float sx = 0.79f / (p->mx[0] - p->mn[0]), sy = h / (p->mx[1] - p->mn[1]), pd = p->mx[2] - p->mn[2];
    bool two = it->b > 0.5f;
    float depth = two ? (it->z1 - it->z0) * 0.5f - 0.005f : it->z1 - it->z0;
    for (int i = 0; i < n; ++i) {
        float x = it->x0 + 0.8f * (float)i + 0.395f;
        if (two) {
            piece_place(s, p, 0, 0, x, 0.0f, zc + depth * 0.5f + 0.005f, 0.0f, sx, sy, depth / pd);
            piece_place(s, p, 0, 0, x, 0.0f, zc - depth * 0.5f - 0.005f, PI_F, sx, sy, depth / pd);
        } else {
            piece_place(s, p, 0, 0, x, 0.0f, zc, it->dir == 2 ? PI_F : 0.0f, sx, sy, depth / pd);
        }
        if (!it->variant && look(it->seed, 20u + (uint32_t)i) < 0.5f) {   /* box files on the low ones */
            int nb = 3 + (int)(look(it->seed, 40u + (uint32_t)i) * 5.0f);
            for (int b = 0; b < nb; ++b) {   /* spines towards the side the cabinets face */
                float bh = 0.26f + 0.04f * look(it->seed, 60u + (uint32_t)b);
                inst_add(s, f->bookUp, f->book[(int)(look(it->seed, 80u + (uint32_t)(i * 8 + b)) * ((float)FURNITURE_BOOKS - 0.01f))], 0,
                         x - 0.2775f + 0.075f * (float)b, h + bh * 0.5f, zc, 0.065f, bh, 0.26f, it->dir == 2 ? PI_F : 0.0f);
            }
        }
    }
    (void)k; (void)e;
}

/* A printer on a stand, its paper to the back: the plan's rect, the cabinet stretched to a stand's height. */
static void build_printer(Scene *s, const Furniture *f, const FloorItem *it) {
    const Piece *c = &f->cabinet;
    float x = (it->x0 + it->x1) * 0.5f, z = (it->z0 + it->z1) * 0.5f, standH = 0.72f;
    piece_place(s, c, 0, 0, x, 0.0f, z, 0.0f, (it->x1 - it->x0) / (c->mx[0] - c->mn[0]), standH / (c->mx[1] - c->mn[1]), (it->z1 - it->z0) / (c->mx[2] - c->mn[2]));
    piece_place(s, &f->printer, 0, 0, x, standH, z, 0.0f, 1.0f, 1.0f, 1.0f);
}

static void build_core(Scene *s, const Kit *k, const FloorItem *it, int state) {
    box(s, k->coreWall, 0, it->x0, -0.1f, it->z0, it->x1, s->ceilY + 0.1f, it->z1);
    if ((it->bit[0] >> state) & 1u) {
        const float y = floor_line(s->ceilY) + FLOOR_COVE_Y;
        box(s, k->coveOn, BF_EMITTER, it->x0, y, it->z0 - 0.02f, it->x1, y + 0.02f, it->z0);
        if (it->variant) box(s, k->coveOn, BF_EMITTER, it->x0 - 0.02f, y, it->z0, it->x0, y + 0.02f, it->z1);
    }
}

/* A lift's doors in the core's wall: two steel leaves in a deep frame, a lamp over them, a button beside. */
static void build_lift(Scene *s, const Kit *k, const Extra *e, const FloorItem *it) {
    float n = it->dir == 0 ? 1.0f : -1.0f, x = it->ox, z = it->oz, w = it->a * 0.5f;
#define L(M, FL, X0, Y0, X1, Y1, A, B) box(s, (M), (FL), (X0), (Y0), fminf(z + n * (A), z + n * (B)), (X1), (Y1), fmaxf(z + n * (A), z + n * (B)))
    L(e->steel, 0, x - w, 0.0f, x - 0.004f, 2.15f, -0.01f, 0.012f);
    L(e->steel, 0, x + 0.004f, 0.0f, x + w, 2.15f, -0.01f, 0.012f);
    L(k->frame, 0, x - 0.004f, 0.0f, x + 0.004f, 2.15f, -0.01f, 0.006f);
    L(k->frame, 0, x - w - 0.14f, 0.0f, x - w, 2.42f, -0.01f, 0.07f);
    L(k->frame, 0, x + w, 0.0f, x + w + 0.14f, 2.42f, -0.01f, 0.07f);
    L(k->frame, 0, x - w, 2.15f, x + w, 2.42f, -0.01f, 0.07f);
    L(e->liftLamp, BF_EMITTER, x - 0.17f, 2.25f, x + 0.17f, 2.32f, 0.07f, 0.074f);
    L(e->steel, 0, x + w + 0.26f, 1.0f, x + w + 0.36f, 1.22f, -0.01f, 0.012f);
#undef L
}

static void build_door(Scene *s, const Kit *k, const FloorItem *it) {
    float n = it->dir == 0 ? 1.0f : -1.0f, x = it->ox, z = it->oz, w = it->a * 0.5f;
#define D(M, X0, Y0, X1, Y1, A, B) box(s, (M), 0, (X0), (Y0), fminf(z + n * (A), z + n * (B)), (X1), (Y1), fmaxf(z + n * (A), z + n * (B)))
    D(k->door, x - w, 0.0f, x + w, 2.15f, -0.01f, 0.03f);
    D(k->frame, x - w - 0.05f, 0.0f, x - w, 2.2f, -0.01f, 0.05f);
    D(k->frame, x + w, 0.0f, x + w + 0.05f, 2.2f, -0.01f, 0.05f);
    D(k->frame, x - w - 0.05f, 2.15f, x + w + 0.05f, 2.2f, -0.01f, 0.05f);
#undef D
}

/* The trunking, and what holds it. */
static void build_trunking(Scene *s, const Kit *k, const FloorPlan *P) {
    static FloorFix fix[FLOOR_MAX_FIXES];
    const int n = floor_fixings(P, s->ceilY, fix, FLOOR_MAX_FIXES);
    for (int i = 0; i < n; ++i) box(s, fix[i].kind == FX_ROD ? k->wire : k->trunk, 0, fix[i].x0, fix[i].y0, fix[i].z0, fix[i].x1, fix[i].y1, fix[i].z1);
}

/* Everything overhead is over the ceiling line (services.c), for a floor's suspended ceiling to hide. */
static void build_services(Scene *s, const Kit *k, const FloorPlan *P, float x0, float x1) {
    const float c = s->ceilY, line = floor_line(c), zEnd = P->zMax, db = line + FLOOR_DUCT_Y, dt = floor_duct_top(c);
    for (int i = 0; i < P->nduct; ++i) {
        float dx = P->ductX[i];
        box(s, k->duct, 0, dx - 0.35f, db, 0.4f, dx + 0.35f, dt, zEnd - 0.4f);
        /* its joints: a collar every 1.5 m, and a rod each side of every other one up to the slab */
        int j = 0;
        for (float z = 1.15f; z < zEnd - 0.5f; z += 1.5f, ++j) {
            box(s, k->duct, 0, dx - 0.365f, db - 0.015f, z - 0.02f, dx + 0.365f, dt + 0.015f, z + 0.02f);
            if (j & 1) continue;
            for (int side = -1; side <= 1; side += 2) box(s, k->wire, 0, dx + 0.38f * (float)side - 0.005f, db - 0.01f, z + 0.105f, dx + 0.38f * (float)side + 0.005f, c, z + 0.115f);
        }
    }
    for (int i = 0; i < P->ntray; ++i) box(s, k->tray, 0, x0, line + FLOOR_TRAY_Y, P->trayZ[i] - 0.18f, x1, line + FLOOR_TRAY_Y + 0.06f, P->trayZ[i] + 0.18f);
    for (int i = 0; i < P->npipe; ++i) box(s, k->pipe, 0, x0, line + FLOOR_PIPE_Y, P->pipeZ[i] - 0.02f, x1, line + FLOOR_PIPE_Y + 0.04f, P->pipeZ[i] + 0.02f);
}

/* A ring tile's: a main duct along the corridor, the cable tray beside it, and pipes along the glass between the rows of lights, at the same place
 * in every tile of its depth and turning with a corner; and a branch duct from the main one to the glass between an edge tile's bays. */
static void build_ring_services(Scene *s, const Kit *k, const FloorPlan *P) {
    const float c = s->ceilY, line = floor_line(c), db = line + FLOOR_DUCT_Y, dt = floor_duct_top(c), tray = line + FLOOR_TRAY_Y, pipe = line + FLOOR_PIPE_Y;
    for (int along = 0; along < (P->p.corner ? 2 : 1); ++along) {   /* 0: along x; 1: a corner's other arm, along z */
#define RUN(M, A0, Y0, B0, A1, Y1, B1) do { if (along) box(s, (M), 0, (B0), (Y0), (A0), (B1), (Y1), (A1)); else box(s, (M), 0, (A0), (Y0), (B0), (A1), (Y1), (B1)); } while (0)
        /* t: how far in the duct is; a0: where the other arm's crosses it */
        const float t = along ? P->trunkX : P->trunk, tr = along ? P->trayX : P->tray, x1 = !P->p.corner ? P->W + 0.5f : along ? P->zMax : P->xMax;
        const float a0 = !P->p.corner ? -0.5f : along ? P->trunk : P->trunkX;
        RUN(k->duct, a0 - (P->p.corner ? 0.35f : 0.0f), db, t - 0.35f, x1, dt, t + 0.35f);
        for (float a = P->p.corner ? a0 + 1.0f : P->p.bayW * 0.25f; a < (P->p.corner ? x1 : P->W); a += P->p.bayW * 0.5f) {   /* its joints, and the rods that hold it */
            RUN(k->duct, a - 0.02f, db - 0.015f, t - 0.365f, a + 0.02f, dt + 0.015f, t + 0.365f);
            for (int side = -1; side <= 1; side += 2)
                RUN(k->wire, a + 0.105f, db - 0.01f, t + 0.38f * (float)side - 0.005f, a + 0.115f, c, t + 0.38f * (float)side + 0.005f);
        }
        RUN(k->tray, P->p.corner ? (along ? P->tray : P->trayX) - 0.12f : -0.5f, tray, tr - 0.12f, x1, tray + 0.06f, tr + 0.12f);
        for (int i = 0; i < P->npipe; ++i) RUN(k->pipe, P->p.corner ? P->pipeZ[i] - 0.02f : -0.5f, pipe, P->pipeZ[i] - 0.02f, x1, pipe + 0.04f, P->pipeZ[i] + 0.02f);
#undef RUN
    }
    const float t = P->trunk;
    for (int i = 0; i < P->nduct; ++i) {
        float dx = P->ductX[i];
        box(s, k->duct, 0, dx - 0.25f, db + 0.02f, 0.5f, dx + 0.25f, dt, t - 0.3f);
        for (float z = 1.1f; z < t - 0.6f; z += 1.5f) box(s, k->duct, 0, dx - 0.265f, db + 0.005f, z - 0.02f, dx + 0.265f, dt + 0.015f, z + 0.02f);
        box(s, k->duct, 0, dx - 0.2f, line + 0.03f, 0.55f, dx + 0.2f, db + 0.02f, 0.8f);   /* a grille by the glass */
    }
}

bool floor_scene_build(Scene *s, const char *name, int state, const char *assets, bool *found) {
    const FloorEntry *en = NULL;
    floor_catalogue_load(assets);
    for (int i = 0; i < FLOOR_CATALOGUE_COUNT && !en; ++i) if (!strcmp(FLOOR_CATALOGUE[i].name, name)) en = &FLOOR_CATALOGUE[i];
    *found = en != NULL;
    if (!en) return false;
    FloorPlan *P = malloc(sizeof(FloorPlan));
    if (!P) fatal("out of memory planning a floor");
    if (!floor_plan(&en->p, P)) {
        fprintf(stderr, "floor %s: %s\n", name, P->why);
        free(P);
        return false;
    }
    int st = state < 0 ? en->state : state;
    memset(s, 0, sizeof(*s));
    cube_mesh(s);
    float W = P->W, D = en->p.D;
    Kit k = kit_make(s, st, W, D);
    Extra e = extra_make(s, &k, en->p.style, en->p.tile != FT_NONE);
    Furniture fu;
    if (!furniture_load(s, &k, &fu, assets)) { free(P); return false; }
    scene_defaults(s, name, en->p.corner ? MOD_CORNER : en->p.core == FLOOR_CORE_BACK ? MOD_CORE : MOD_THROUGH, W, D);
    if (en->p.tile == FT_CORNER) s->D = P->zMax + 0.5f;   /* its arms run on to their end walls */
    s->H = en->p.H;
    s->ceilY = P->ceil;
    s->head = P->ceil - 0.05f;
    s->bays = en->p.bays;
    s->bayW = en->p.bayW;
    if (en->p.corner) { s->period = 0.0f; s->xmin = 0.0f; }
    s->tile = en->p.tile;
    if (en->p.tile == FT_CORNER) office_corner_box(en->p.wide > 0.0f ? en->p.wide : D - 0.5f, D - 0.5f, s->box);
    s->rings = en->rings;
    if (en->rings && en->p.tile == FT_NONE) { s->lane = floor_lane(P, 0); s->mullion = k.mullion; }
    scene_side(s, SIDE_FRONT);
    s->view[0] = P->view.x; s->view[1] = P->view.z; s->view[2] = P->viewYaw;
    snprintf(s->floorInfo, sizeof(s->floorInfo), "\"style\": \"%s\", \"core\": \"%s\", \"overhead\": \"over the line\", \"seed\": %u, \"attempts\": %d, \"layout\": \"%016llx\"",
             FLOOR_STYLE_NAMES[en->p.style], FLOOR_CORE_NAMES[en->p.core], en->p.seed, P->attempts, (unsigned long long)floor_hash(P));

    float x0 = en->p.corner ? 0.0f : -0.5f, x1 = en->p.corner ? P->xMax + 1.5f : W + 0.5f;
    slabs(s, &k, x0, x1);
    if (en->p.tile) build_ring_services(s, &k, P);
    else build_services(s, &k, P, en->p.corner ? 0.0f : -0.5f, en->p.corner ? P->xMax : W + 0.5f);
    build_trunking(s, &k, P);
    /* the far facade's mullions, on the half-bay so a tile's seam can't show */
    if (en->p.core != FLOOR_CORE_BACK) {
        float step = en->p.bayW * 0.5f, z = D;
        for (float x = 0.0f; x < W - 0.01f; x += step) box(s, k.mullion, 0, x - 0.03f, 0.0f, z - 0.12f, x + 0.03f, s->ceilY, z - 0.02f);
        box(s, k.mullion, 0, -0.5f, 0.0f, z - 0.12f, W + 0.5f, 0.08f, z - 0.02f);
        box(s, k.mullion, 0, -0.5f, s->ceilY - 0.1f, z - 0.12f, W + 0.5f, s->ceilY, z - 0.02f);
    }
    if (en->p.corner) {   /* the side glass */
        for (float z = 0.0f; z < P->zMax; z += 1.5f) box(s, k.mullion, 0, 0.02f, 0.0f, z - 0.03f, 0.12f, s->ceilY, z + 0.03f);
        box(s, k.mullion, 0, 0.02f, 0.0f, 0.0f, 0.12f, 0.08f, P->zMax);
    }
    if (en->p.tile) {   /* and a tile's own, which is seen from within the floor: past a corner, along the ring */
        float step = en->p.corner ? 1.5f : en->p.bayW * 0.5f, end = en->p.corner ? P->xMax : W;
        for (float x = 0.0f; x < end - 0.01f; x += step) box(s, k.mullion, 0, x - 0.03f, 0.0f, 0.02f, x + 0.03f, s->ceilY, 0.12f);
        box(s, k.mullion, 0, x0, 0.0f, 0.02f, en->p.corner ? P->xMax : x1, 0.08f, 0.12f);
    }
    float pendantY = fminf(2.62f, P->ceil - 0.78f);
    for (int i = 0; i < P->nitem; ++i) {
        const FloorItem *it = &P->item[i];
        switch (it->kind) {
        case FI_COLUMN:  box(s, k.concrete, 0, it->x0, -0.1f, it->z0, it->x1, s->ceilY + 0.1f, it->z1); break;
        case FI_CORE:    build_core(s, &k, it, st); break;
        case FI_DOOR:    build_door(s, &k, it); break;
        case FI_DESK:    build_desk(s, &k, &e, &fu, it, st); break;
        case FI_PANEL:   build_panel(s, &k, &fu, it, st); break;
        case FI_PENDANT: build_pendant(s, &k, it, pendantY, st); break;
        case FI_TROFFER: build_troffer(s, &k, &fu, it, st); break;
        case FI_ROOM:    build_room(s, &k, &fu, P, it, st); break;
        case FI_LOUNGE:  build_lounge(s, &k, &fu, it, assets, st); break;
        case FI_WALL:
            box(s, e.panel, 0, it->x0, 0.0f, it->z0, it->x1, it->b, it->z1);
            if ((it->bit[0] >> st) & 1u) box(s, k.coveOn, BF_EMITTER, it->x0, it->b, it->z0, it->x1, it->b + 0.004f, it->z1);
            break;
        case FI_ART:     build_art(s, &k, &e, it); break;
        case FI_FILING:  build_filing(s, &k, &e, &fu, it); break;
        case FI_PRINTER: build_printer(s, &fu, it); break;
        case FI_LIFT:    build_lift(s, &k, &e, it); break;
        case FI_SOFA:    build_sofa(s, &k, &fu, it, assets, st); break;
        case FI_PLANT:   plant_office(s, &k, it->ox, it->oz, it->variant, it->a, it->seed); break;
        default: break;
        }
    }
    if (st != en->state) {
        size_t len = strlen(s->name);
        snprintf(s->name + len, sizeof(s->name) - len, "%s", LIGHT_STATE_SUFFIX[st]);
    }
    s->state = st;
    printf("floor %s (%s, %s): %d x %.1f m, %.1f deep, %d items, attempt %d\n", s->name, LIGHT_STATE_NAMES[st], FLOOR_STYLE_NAMES[en->p.style], en->p.bays, en->p.bayW, D, P->nitem, P->attempts);
    printf("scene %s: %d instances, %d meshes, %u triangles, %d lights\n", s->name, s->ninsts, s->nmeshes, s->nidx / 3, s->nlights);
    free(P);
    return true;
}
