#include "office_set.h"
#include "chunks.h"
#include "city.h"
#include "models.h"
#include "noodle_bar.h"
#include "pmodel.h"

/* The office furniture's test set (office_set.h). A room 12 m wide (x) and 9 deep (z), its frame at the middle of its
 * near side on the floor, z into it: two pairs of desks back to back at the left, a table with its chairs and a
 * blackboard at the right, filing and a printer against the back wall, a lounge in front. The numbers for how things
 * stand on a desk are src/office/floor_scene.c's (build_desk and the rest), which EI4a will place the real floors by. */

#define SET_MAX_ROOMS 64
#define ROOM_INSTANCES 256

static struct {
    int    rooms;
    double at[3];
    float  yaw;
    KitInst *inst;
    uint32_t n, cap;
    int    cx, cz;
} g_set;

typedef struct Frame { float x, y, z, yaw; } Frame;

/* A module at (x, y, z) in frame f, turned by yaw and stretched, as inst_add (src/office/kit.c) places a bake's. */
static void put(const Frame *f, int module, int part, int lit, float x, float y, float z, float sx, float sy, float sz, float yaw) {
    if (g_set.n == g_set.cap) {
        g_set.cap = g_set.cap ? g_set.cap * 2 : 1024;
        g_set.inst = (KitInst *)realloc(g_set.inst, sizeof(KitInst) * g_set.cap);
        if (!g_set.inst) fatal("out of memory");
    }
    KitInst *k = &g_set.inst[g_set.n++];
    memset(k, 0, sizeof(*k));
    const float fc = cosf(f->yaw), fs = sinf(f->yaw), a = f->yaw + yaw, c = cosf(a), s = sinf(a);
    const float xf[12] = { c * sx, 0, s * sz, f->x + fc * x + fs * z,  0, sy, 0, f->y + y,  -s * sx, 0, c * sz, f->z - fs * x + fc * z };
    memcpy(k->xf, xf, sizeof(xf));
    k->module = (uint16_t)module;
    k->part = (uint8_t)part;
    k->flags = lit ? 1 : 0;
    k->show = NB_SHOW_ALWAYS;
    k->seed = 0x0FF1CEu + g_set.n;
    k->base = (float)g_set.at[1];
}
static void box_in(const Frame *f, int plain, float x0, float y0, float z0, float x1, float y1, float z1) {
    put(f, PMK_O_BOX, plain, 0, 0.5f * (x0 + x1), 0.5f * (y0 + y1), 0.5f * (z0 + z1), x1 - x0, y1 - y0, z1 - z0, 0.0f);
}

/* a desk of look k with what stands on it, its back at frame d's origin line, its user towards +z */
static void desk(const Frame *d, int k, int screens, int busy) {
    const float top = 0.738f, w = 1.6f, back = 0.05f;
    put(d, PMK_O_DESK, k, 0, 0.0f, 0.0f, back + 0.375f, w / 1.797f, 1.0f, 0.75f / 0.837f, 0.0f);
    const float cz = back + 0.02f + 0.248f, cx = busy ? -0.12f : 0.1f;
    put(d, PMK_O_COMPUTER, 0, 0, cx, top, cz, 1, 1, 1, 0.0f);
    if (screens >= 0) put(d, PMK_O_SCREEN, screens, 1, cx, top, cz, 1, 1, 1, 0.0f);
    put(d, PMK_O_LAMP, 0, 0, 0.64f, top, back + 0.17f, 1, 1, 1, 0.0f);
    put(d, PMK_O_DIFFUSER, 0, busy, 0.64f, top, back + 0.17f, 1, 1, 1, 0.0f);
    for (int i = 0; i < 1 + busy; ++i)
        put(d, PMK_O_CARD, OFFICE_PRINT_PAPER + (k + i) % 4, 0, 0.36f + 0.02f * (float)i, top + 0.0015f + 0.0014f * (float)i, back + 0.60f, 0.297f, 0.0012f, 0.21f, PI_F * 0.5f + 0.1f - 0.25f * (float)i);
    put(d, PMK_O_PEN, 0, 0, 0.34f, top + 0.003f + 0.0014f * (float)busy, back + 0.60f, 1, 1, 1, 0.7f);
    if (busy) {
        put(d, PMK_O_INTRAY, 0, 0, -0.6f, top, back + 0.16f, 1, 1, 1, 0.05f);
        put(d, PMK_O_PHONE, 0, 0, -0.62f, top, back + 0.56f, 1, 1, 1, 0.25f);
        put(d, PMK_O_MUG, 0, 0, 0.2f, top, back + 0.36f, 0.04f, 0.095f, 0.04f, 0.0f);
    } else {
        for (int i = 0; i < 3; ++i) put(d, PMK_O_BOOK_FLAT, OFFICE_PRINT_BOOK + (k * 2 + i) % 7, 0, -0.6f, top + 0.017f + 0.036f * (float)i, back + 0.2f, 0.22f, 0.034f, 0.27f, 0.2f * (float)(i - 1));
        put(d, PMK_O_PHONE, 0, 0, -0.55f, top, back + 0.56f, 1, 1, 1, -0.2f);
    }
    put(d, PMK_O_CHAIR, k, 0, busy ? 0.1f : -0.1f, 0.0f, 1.22f, 1, 1, 1, PI_F + (busy ? 0.3f : -0.25f));
}

static Frame in_frame(const Frame *f, float x, float z, float yaw) {
    const float c = cosf(f->yaw), s = sinf(f->yaw);
    const Frame g = { f->x + c * x + s * z, f->y, f->z - s * x + c * z, f->yaw + yaw };
    return g;
}

static void room(const Frame *f) {
    const float H = 2.8f;
    box_in(f, OFFICE_PLAIN_CARPET, -6.0f, -0.05f, 0.0f, 6.0f, 0.0f, 9.0f);
    box_in(f, OFFICE_PLAIN_WALL, -6.0f, 0.0f, 9.0f, 6.0f, H + 0.09f, 9.1f);
    box_in(f, OFFICE_PLAIN_WALL, -6.1f, 0.0f, 0.0f, -6.0f, H + 0.09f, 9.1f);
    box_in(f, OFFICE_PLAIN_WALL, 6.0f, 0.0f, 0.0f, 6.1f, H + 0.09f, 9.1f);
    box_in(f, OFFICE_PLAIN_CEILING, -6.1f, H + 0.08f, 0.0f, 6.1f, H + 0.13f, 9.1f);
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 2; ++j) put(f, PMK_O_TROFFER, 2, !(i == 2 && j == 1), -3.6f + 3.6f * (float)i, H, 2.4f + 3.6f * (float)j, 1, 1, 1, 0.0f);
    /* two pairs of desks, back to back over a run of partitions */
    for (int i = 0; i < 2; ++i) {
        const float x = -4.9f + 1.7f * (float)i, z = 5.0f;
        Frame a = in_frame(f, x, z, PI_F), b = in_frame(f, x, z, 0.0f);
        desk(&a, i, i, i == 0);
        desk(&b, 2 - i, i ? -1 : 2, i != 0);
        put(f, PMK_O_PARTITION, 0, 0, x, 0.0f, z, 1.7f / 1.599f, 1.25f / 0.811f, 0.09f / 0.36f, 0.0f);
        put(f, PMK_O_CARD, OFFICE_PRINT_CHART + 2 * i, 0, x + 0.3f, 1.08f, z - 0.0065f, 0.42f, 0.297f, 0.002f, PI_F);
        put(f, PMK_O_CARD, OFFICE_PRINT_CHART + 1 + 2 * i, 0, x - 0.3f, 1.08f, z + 0.0065f, 0.42f, 0.297f, 0.002f, 0.0f);
    }
    for (int w = 0; w < 2; ++w) put(f, PMK_O_PENDANT, 0, 1, -4.9f + 1.7f * (float)w, 2.1f, 5.0f, 1, 1, 1, 0.0f);
    /* the table, its chairs and the blackboard */
    put(f, PMK_O_TABLE, 0, 0, 3.3f, 0.0f, 5.6f, 2.4f / 2.554f, 1.0f, 1.2f / 1.286f, 0.0f);
    for (int i = 0; i < 2; ++i) {
        put(f, PMK_O_CHAIR, 1, 0, 2.75f + 1.1f * (float)i, 0.0f, 4.55f, 1, 1, 1, 0.12f - 0.3f * (float)i);
        put(f, PMK_O_CHAIR, 1, 0, 2.75f + 1.1f * (float)i, 0.0f, 6.65f, 1, 1, 1, PI_F + 0.2f * (float)i);
    }
    put(f, PMK_O_CARD, OFFICE_PRINT_PAPER + 3, 0, 3.0f, 0.7612f, 5.3f, 0.21f, 0.0012f, 0.297f, 0.2f);
    put(f, PMK_O_BLACKBOARD, 0, 0, 5.5f, 0.0f, 5.6f, 1, 1, 1, -PI_F * 0.5f);
    /* filing against the back wall, books on the low ones; the printer on its stand */
    for (int i = 0; i < 4; ++i) {
        const float h = i < 2 ? 1.05f : 1.9f, x = -5.3f + 0.8f * (float)i;
        put(f, PMK_O_CABINET, 0, 0, x, 0.0f, 8.7f, 0.79f / 0.51f, h / 1.332f, 0.5f / 0.728f, PI_F);
        for (int b = 0; i < 2 && b < 5; ++b) put(f, PMK_O_BOOK_UP, OFFICE_PRINT_BOOK + (i * 3 + b) % 7, 0, x - 0.2f + 0.075f * (float)b, h + 0.14f, 8.7f, 0.065f, 0.28f, 0.26f, PI_F);
    }
    put(f, PMK_O_CABINET, 0, 0, -1.6f, 0.0f, 8.65f, 0.7f / 0.51f, 0.72f / 1.332f, 0.55f / 0.728f, PI_F);
    put(f, PMK_O_PRINTER, 0, 0, -1.6f, 0.72f, 8.65f, 1, 1, 1, PI_F);
    /* the lounge */
    put(f, PMK_O_RUG, 0, 0, 3.0f, 0.006f, 1.9f, 2.8f, 0.012f, 2.2f, 0.0f);
    put(f, PMK_O_SOFA, 0, 0, 3.0f, 0.0f, 2.6f, 1, 1, 1, PI_F);
    box_in(f, OFFICE_PLAIN_DARK, 2.55f, 0.0f, 1.35f, 3.45f, 0.38f, 1.75f);
    for (int s = -1; s <= 1; s += 2) {
        put(f, PMK_O_SIDE_TABLE, 0, 0, 3.0f + 1.7f * (float)s, 0.0f, 2.6f, 1, 0.5f / 0.415f, 1, PI_F);
        put(f, PMK_O_ARMCHAIR, 0, 0, 3.0f + 0.9f * (float)s, 0.0f, 0.75f, 1, 1, 1, -0.25f * (float)s);
    }
    put(f, PMK_O_TABLE_LAMP, 0, 0, 1.3f, 0.5f, 2.6f, 1, 1, 1, 0.8f);
    put(f, PMK_O_SHADE, 0, 1, 1.3f, 0.5f, 2.6f, 1, 1, 1, 0.8f);
}

void office_set_init(int rooms, double x, double y, double z, float yaw) {
    g_set.rooms = rooms < 0 ? 0 : rooms > SET_MAX_ROOMS ? SET_MAX_ROOMS : rooms;
    if (!g_set.rooms) return;
    if (!model_get(PM_OFFICE)) { fprintf(stderr, "--furniture: the office models aren't loaded\n"); g_set.rooms = 0; return; }
    g_set.at[0] = x; g_set.at[1] = y; g_set.at[2] = z;
    g_set.yaw = yaw;
    g_set.cx = (int)floor(x / CHUNK_SIZE);
    g_set.cz = (int)floor(z / CHUNK_SIZE);
    const Frame f0 = { (float)(x - g_set.cx * (double)CHUNK_SIZE), (float)y, (float)(z - g_set.cz * (double)CHUNK_SIZE), PI_F - yaw };   /* (the camera's yaw 0 looks along -z) */
    for (int i = 0; i < g_set.rooms; ++i) {
        /* the first where it was asked for, the rest side by side and then behind */
        const int col = i % 4, row = i / 4;
        Frame f = in_frame(&f0, 12.3f * (float)(col == 0 ? 0 : col & 1 ? (col + 1) / 2 : -col / 2), 9.3f * (float)row, 0.0f);
        room(&f);
    }
    printf("furniture: %d rooms, %u instances at %.2f %.2f %.2f, yaw %.1f degrees\n", g_set.rooms, g_set.n, x, y, z, (double)(yaw * 180.0f / PI_F));
}

void office_set_kit(struct ChunkSystem *cs) {
    if (g_set.n) chunks_add_loose_kit(cs, g_set.cx, g_set.cz, g_set.inst, g_set.n);
}
