#include "vehicles.h"
#include "models.h"
#include "pmodel.h"
#include "city.h"
#include "chunks.h"
#include "noodle_bar.h"

/* The test car (vehicles.h). Its frame: the model's (y up, its front to +z, centred on x and z, standing on y = 0), set
 * on the ground at its kerbside spot, pitched to the road's slope along it. */

#define DOOR_OPEN_TIME 0.9f    /* s: a door from shut to open */
#define DOOR_REACH     1.6     /* m: a door's middle this near the walker's feet is in reach */
#define DOOR_HALF      0.05f   /* m: a door's half thickness, for the walker */
#define CAR_SEED       0x9D0Du

typedef struct Door {
    int   model, module, glass;   /* PM_POD_DOOR_*, PMK_V_POD_DOOR_*, its window's module */
    float open, target;           /* 0 shut .. 1 open, before easing; where it is going */
    float hinge[3], axis[3], angle;   /* the model's (car frame; radians fully open) */
    float mid[3], tail[3];        /* its middle (the walker reaches for it) and its trailing edge's foot, car frame */
} Door;

static struct {
    bool   have;
    double t[3];          /* the car's origin, world */
    float  s[3], u[3], f[3];   /* its frame's x, y, z axes, world */
    float  heading;
    float  mn[3], mx[3];  /* its body's bounds (car frame) */
    Door   door[2];
} g_car;
static float g_rest;

void vehicles_set_rest(float open) { g_rest = clampf(open, 0.0f, 1.0f); }

static float eased(float x) { x = clampf(x, 0.0f, 1.0f); return x * x * (3.0f - 2.0f * x); }

void vehicles_init(void) {
    memset(&g_car, 0, sizeof(g_car));
    const Model *body = model_get(PM_POD_BODY);
    if (!body || !model_get(PM_POD_GLASS)) return;
    double x, z;
    float h;
    city_spawn_kerb(&x, &z, &h);
    if (x == 0.0 && z == 0.0) return;
    const float dx = sinf(h), dz = cosf(h);
    /* on the ground under its middle, pitched to the road's slope along it */
    const float half = 0.5f * (body->mx[2] - body->mn[2]) * 0.8f;
    const double yb = city_ground_y(x - dx * half, z - dz * half), yf = city_ground_y(x + dx * half, z + dz * half);
    const float slope = (float)(yf - yb) / (2.0f * half);
    float f[3] = { dx, slope, dz };
    const float fl = sqrtf(f[0] * f[0] + f[1] * f[1] + f[2] * f[2]);
    for (int k = 0; k < 3; ++k) g_car.f[k] = f[k] / fl;
    g_car.s[0] = dz; g_car.s[1] = 0.0f; g_car.s[2] = -dx;   /* its x: the f turned a quarter about y (its left) */
    /* u = f x s */
    g_car.u[0] = g_car.f[1] * g_car.s[2] - g_car.f[2] * g_car.s[1];
    g_car.u[1] = g_car.f[2] * g_car.s[0] - g_car.f[0] * g_car.s[2];
    g_car.u[2] = g_car.f[0] * g_car.s[1] - g_car.f[1] * g_car.s[0];
    g_car.t[0] = x; g_car.t[1] = 0.5 * (yb + yf); g_car.t[2] = z;
    g_car.heading = h;
    memcpy(g_car.mn, body->mn, sizeof(g_car.mn));
    memcpy(g_car.mx, body->mx, sizeof(g_car.mx));
    static const int MODEL[2] = { PM_POD_DOOR_L, PM_POD_DOOR_R };
    static const int MODULE[2][2] = { { PMK_V_POD_DOOR_L, PMK_V_POD_DOOR_L_GLASS }, { PMK_V_POD_DOOR_R, PMK_V_POD_DOOR_R_GLASS } };
    for (int i = 0; i < 2; ++i) {
        Door *d = &g_car.door[i];
        const Model *m = model_get(MODEL[i]);
        d->model = MODEL[i];
        d->module = m && m->hinged ? MODULE[i][0] : -1;
        d->glass = MODULE[i][1];
        if (d->module < 0) continue;
        memcpy(d->hinge, m->hinge, sizeof(d->hinge));
        memcpy(d->axis, m->axis, sizeof(d->axis));
        d->angle = m->open * PI_F / 180.0f;
        for (int k = 0; k < 3; ++k) d->mid[k] = 0.5f * (m->mn[k] + m->mx[k]);
        d->tail[0] = d->hinge[0]; d->tail[1] = d->hinge[1]; d->tail[2] = m->mn[2];
        d->open = d->target = g_rest;
    }
    g_car.have = true;
    printf("car: the urban pod parked at %.1f %.1f (ground %.2f), heading %.0f degrees\n", x, z, g_car.t[1], (double)(h * 180.0f / PI_F));
}

bool vehicles_where(double *x, double *y, double *z, float *heading) {
    if (!g_car.have) return false;
    *x = g_car.t[0]; *y = g_car.t[1]; *z = g_car.t[2]; *heading = g_car.heading;
    return true;
}

/* A door's turn open by e (eased): R about its axis by its angle * e, and the frame it carries the door's points by
 * (car frame: p' = R (p - h) + h) */
static void door_turn(const Door *d, float e, float R[3][3]) {
    const float a = d->angle * e, c = cosf(a), s = sinf(a), *k = d->axis;
    /* Rodrigues: c I + s [k]x + (1 - c) k k^T */
    const float K[3][3] = { { 0.0f, -k[2], k[1] }, { k[2], 0.0f, -k[0] }, { -k[1], k[0], 0.0f } };
    for (int r = 0; r < 3; ++r)
        for (int q = 0; q < 3; ++q) R[r][q] = (r == q ? c : 0.0f) + s * K[r][q] + (1.0f - c) * k[r] * k[q];
}
static void door_point(const Door *d, const float R[3][3], const float p[3], float out[3]) {
    for (int r = 0; r < 3; ++r)
        out[r] = R[r][0] * (p[0] - d->hinge[0]) + R[r][1] * (p[1] - d->hinge[1]) + R[r][2] * (p[2] - d->hinge[2]) + d->hinge[r];
}
/* car frame to world */
static void car_world(const float p[3], double out[3]) {
    for (int r = 0; r < 3; ++r) out[r] = g_car.t[r] + (double)(g_car.s[r] * p[0] + g_car.u[r] * p[1] + g_car.f[r] * p[2]);
}

/* The point of segment a-b nearest (x, z), and how far */
static double seg_near(double x, double z, double ax, double az, double bx, double bz, double *qx, double *qz) {
    const double ex = bx - ax, ez = bz - az, l2 = ex * ex + ez * ez;
    double t = l2 > 0.0 ? ((x - ax) * ex + (z - az) * ez) / l2 : 0.0;
    t = t < 0.0 ? 0.0 : t > 1.0 ? 1.0 : t;
    *qx = ax + t * ex; *qz = az + t * ez;
    return sqrt((x - *qx) * (x - *qx) + (z - *qz) * (z - *qz));
}
/* A door's edge along the ground open by e: from its hinge to its trailing edge, world x, z */
static void door_segment(const Door *d, float e, double *ax, double *az, double *bx, double *bz) {
    float R[3][3], t[3];
    door_turn(d, e, R);
    door_point(d, R, d->tail, t);
    double a[3], b[3];
    car_world(d->hinge, a);
    car_world(t, b);
    *ax = a[0]; *az = a[2]; *bx = b[0]; *bz = b[2];
}
static double door_dist(const Door *d, float e, double x, double z) {
    double ax, az, bx, bz, qx, qz;
    door_segment(d, e, &ax, &az, &bx, &bz);
    return seg_near(x, z, ax, az, bx, bz, &qx, &qz);
}
static int at_height(double feet) { return feet > g_car.t[1] - 1.0 && feet < g_car.t[1] + (double)g_car.mx[1] + 0.3; }

bool vehicles_update(const Player *p, bool use, float dt) {
    if (!g_car.have) return false;
    bool used = false;
    if (use && at_height(p->feet[1])) {
        /* the door the walker faces within reach (its middle where it stands now), the nearest in front */
        float fx = p->fwd.x, fz = p->fwd.z;
        const float fl = sqrtf(fx * fx + fz * fz);
        if (fl > 1e-4f) { fx /= fl; fz /= fl; }
        int best = -1;
        double bestScore = 1e30;
        for (int i = 0; i < 2; ++i) {
            const Door *d = &g_car.door[i];
            if (d->module < 0) continue;
            float R[3][3], m[3];
            door_turn(d, eased(d->open), R);
            door_point(d, R, d->mid, m);
            double w[3];
            car_world(m, w);
            const double vx = w[0] - p->feet[0], vz = w[2] - p->feet[2], dd = sqrt(vx * vx + vz * vz);
            if (dd > DOOR_REACH) continue;
            const double facing = dd > 1e-6 ? (fx * vx + fz * vz) / dd : 1.0;
            if (facing < 0.3 && dd > 0.8) continue;
            const double score = dd * (2.0 - facing);
            if (score < bestScore) { bestScore = score; best = i; }
        }
        if (best >= 0) {
            Door *d = &g_car.door[best];
            d->target = d->target > 0.5f ? 0.0f : 1.0f;
            used = true;
            printf("car: the %s door %s\n", best == 0 ? "left" : "right", d->target > 0.5f ? "opens" : "shuts");
        }
    }
    /* moving: towards its target, unless it would strike the walker where it did not before */
    for (int i = 0; i < 2; ++i) {
        Door *d = &g_car.door[i];
        if (d->module < 0 || d->open == d->target) continue;
        const float next = d->open + clampf(d->target - d->open, -dt / DOOR_OPEN_TIME, dt / DOOR_OPEN_TIME);
        const double now = door_dist(d, eased(d->open), p->feet[0], p->feet[2]);
        const double then = door_dist(d, eased(next), p->feet[0], p->feet[2]);
        const int touch = at_height(p->feet[1]) && then < 0.3 + DOOR_HALF && then < now;
        if (!touch) d->open = next;
    }
    return used;
}

/* KitInst.xf rows, chunk-local to (cx, cz): the car's frame, times (lin, off) in the car's own */
static void xf_rows(float xf[12], const float lin[3][3], const float off[3], int cx, int cz) {
    const double P = CHUNK_SIZE;
    const double o[3] = { cx * P, 0.0, cz * P };
    for (int r = 0; r < 3; ++r) {
        const float B[3] = { g_car.s[r], g_car.u[r], g_car.f[r] };
        for (int c = 0; c < 3; ++c) xf[r * 4 + c] = B[0] * lin[0][c] + B[1] * lin[1][c] + B[2] * lin[2][c];
        xf[r * 4 + 3] = (float)(g_car.t[r] - o[r] + (double)(B[0] * off[0] + B[1] * off[1] + B[2] * off[2]));
    }
}

void vehicles_kit(struct ChunkSystem *cs) {
    chunks_clear_loose_kit(cs);
    if (!g_car.have) return;
    const int cx = (int)floor(g_car.t[0] / CHUNK_SIZE), cz = (int)floor(g_car.t[2] / CHUNK_SIZE);
    KitInst in[6];
    memset(in, 0, sizeof(in));
    int n = 0;
    static const float I[3][3] = { { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 } };
    static const float Z[3] = { 0, 0, 0 };
    const int body[2] = { PMK_V_POD_BODY, PMK_V_POD_GLASS };
    for (int k = 0; k < 2; ++k) {
        xf_rows(in[n].xf, I, Z, cx, cz);
        in[n++].module = (uint16_t)body[k];
    }
    for (int i = 0; i < 2; ++i) {
        const Door *d = &g_car.door[i];
        if (d->module < 0) continue;
        float R[3][3], off[3];
        door_turn(d, eased(d->open), R);
        /* p' = R p + (h - R h) */
        for (int r = 0; r < 3; ++r) off[r] = d->hinge[r] - (R[r][0] * d->hinge[0] + R[r][1] * d->hinge[1] + R[r][2] * d->hinge[2]);
        xf_rows(in[n].xf, R, off, cx, cz);
        in[n++].module = (uint16_t)d->module;
        in[n] = in[n - 1];
        in[n++].module = (uint16_t)d->glass;
    }
    for (int k = 0; k < n; ++k) {
        in[k].show = NB_SHOW_ALWAYS;
        in[k].base = (float)g_car.t[1];
        in[k].seed = CAR_SEED;
    }
    chunks_add_loose_kit(cs, cx, cz, in, (uint32_t)n);
}

void vehicles_collide(double *x, double *z, double feet, float r) {
    if (!g_car.have || !at_height(feet)) return;
    /* the body: its bounds' rectangle, in the car's frame along the ground */
    const double hx = *x - g_car.t[0], hz = *z - g_car.t[2];
    const float sl = sqrtf(g_car.s[0] * g_car.s[0] + g_car.s[2] * g_car.s[2]), fl = sqrtf(g_car.f[0] * g_car.f[0] + g_car.f[2] * g_car.f[2]);
    const double sx = g_car.s[0] / sl, sz = g_car.s[2] / sl, gx = g_car.f[0] / fl, gz = g_car.f[2] / fl;
    double lx = hx * sx + hz * sz, lz = hx * gx + hz * gz;
    const double x0 = g_car.mn[0] - r, x1 = g_car.mx[0] + r, z0 = g_car.mn[2] - r, z1 = g_car.mx[2] + r;
    if (lx > x0 && lx < x1 && lz > z0 && lz < z1) {
        const double px[4] = { lx - x0, x1 - lx, lz - z0, z1 - lz };
        int k = 0;
        for (int i = 1; i < 4; ++i) if (px[i] < px[k]) k = i;
        if (k == 0) lx = x0; else if (k == 1) lx = x1; else if (k == 2) lz = z0; else lz = z1;
        *x = g_car.t[0] + lx * sx + lz * gx;
        *z = g_car.t[2] + lx * sz + lz * gz;
    }
    /* the doors where they stand */
    for (int i = 0; i < 2; ++i) {
        const Door *d = &g_car.door[i];
        if (d->module < 0) continue;
        const float e = eased(d->open);
        if (e < 0.02f) continue;
        double ax, az, bx, bz, qx, qz;
        door_segment(d, e, &ax, &az, &bx, &bz);
        const double dd = seg_near(*x, *z, ax, az, bx, bz, &qx, &qz), half = r + DOOR_HALF;
        if (dd >= half || dd < 1e-9) continue;
        *x = qx + (*x - qx) * half / dd;
        *z = qz + (*z - qz) * half / dd;
    }
}
