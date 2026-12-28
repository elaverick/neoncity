#include "player.h"
#include "layouts.h"
#include "terrain.h"
#include "lobby_doors.h"
#include "house_gates.h"
#include "vehicles.h"
#include "office_floor.h"
#include "lifts.h"
#include "noodle_bar.h"

#define EYE_HEIGHT    1.68f
#define RADIUS        0.32f
#define WALK_SPEED    1.9f
#define SPRINT_SPEED  5.4f
#define FLY_SPEED     30.0f
#define FLY_SPEED_HEIGHT 150.0f   /* above this (m) fly speed grows with height */
#define GRAVITY       9.81f
#define JUMP_SPEED    3.9f
#define MOUSE_SENS    0.0022f
#define BASE_FOV      (72.0f * PI_F / 180.0f)
static float g_baseFov = BASE_FOV;   /* HM10b0: --fov (a panel's capture) */
void player_set_fov(float deg) { g_baseFov = deg * PI_F / 180.0f; }
#define BODY_TOP      1.8f        /* the body's height, for the caves' ceilings (m) */
#define RIDE_DROP     1.0f        /* the feet ride the ground's grade down no further than this a step: past it they fall */
#define CAVE_LOOK_UP  300.0       /* the caves are looked up while the feet are no higher than this over the ground (m) */

/* The caves near the player (terrain_cave_walk.c), looked up where its feet are each step. */
static TerrainCaveWalk *s_caves;
static int s_caveNear;

/* ------------------------------------------------------------------------
 * Collision world: block layouts are a pure function of chunk coordinates,
 * so collision just regenerates (and caches) the layouts around the player,
 * built ahead of it on a worker (layouts.c).
 * ---------------------------------------------------------------------- */

static bool in_curb(const CurbPoly *c, double x, double z) {
    double sgn = 0.0;
    for (int i = 0; i < c->n; ++i) {
        const double *a = c->v[i], *b = c->v[(i + 1) % c->n];
        double cr = (b[0] - a[0]) * (z - a[1]) - (b[1] - a[1]) * (x - a[0]);
        if (cr == 0.0) continue;
        if (sgn == 0.0) sgn = cr;
        else if ((cr > 0.0) != (sgn > 0.0)) return false;
    }
    return c->n >= 3;
}

/* Height of what is underfoot above the city's ground: a drop kerb, a sidewalk or the road. */
static float kerb_height(double x, double z) {
    int cx = (int)floor(x / CHUNK_SIZE), cz = (int)floor(z / CHUNK_SIZE);
    const BlockLayout *L = layouts_get(cx, cz);
    for (int i = 0; i < L->ndrops; ++i)
        if (city_drop_contains(&L->drop[i], x, z, 0.0)) return city_drop_height(&L->drop[i], x, z);
    for (int i = 0; i < L->ncurbs; ++i)
        if (in_curb(&L->curb[i], x, z)) return SIDEWALK_HEIGHT;
    return 0.0f;
}

/* Distance from (x, z) to the nearest edge of an outline (m). */
static double curb_distance(const CurbPoly *c, double x, double z) {
    double best = 1e30;
    for (int i = 0; i < c->n; ++i) {
        const double *a = c->v[i], *b = c->v[(i + 1) % c->n];
        double ex = b[0] - a[0], ez = b[1] - a[1], l2 = ex * ex + ez * ez;
        double t = l2 > 0.0 ? ((x - a[0]) * ex + (z - a[1]) * ez) / l2 : 0.0;
        t = t < 0.0 ? 0.0 : t > 1.0 ? 1.0 : t;
        best = fmin(best, hypot(x - a[0] - t * ex, z - a[1] - t * ez));
    }
    return best;
}

/* Feet within this of a road bridge's deck, or above it, are on it (m). */
#define DECK_UP 1.0f

/* Whether (x, z) lies on a road bridge's deck with the feet up on it, and its
 * surface's height there. A piece reaches DECK_JOIN past its ends, over the
 * wedge where two pieces meet at a bend (the mitred corners the mesh draws). */
#define DECK_JOIN 1.0
static bool road_deck(double x, double z, double feet, float *y) {
    const BlockLayout *L = layouts_get((int)floor(x / CHUNK_SIZE), (int)floor(z / CHUNK_SIZE));
    for (int i = 0; i < L->nrdeck; ++i) {
        const RoadDeckSpan *d = &L->rdeck[i];
        double ex = d->b[0] - d->a[0], ez = d->b[1] - d->a[1], l2 = ex * ex + ez * ez;
        if (l2 <= 0.0) continue;
        double t = ((x - d->a[0]) * ex + (z - d->a[1]) * ez) / l2, over = DECK_JOIN / sqrt(l2);
        if (t < -over || t > 1.0 + over) continue;
        t = t < 0.0 ? 0.0 : t > 1.0 ? 1.0 : t;
        double qx = d->a[0] + t * ex - x, qz = d->a[1] + t * ez - z;
        if (qx * qx + qz * qz > (double)d->half * d->half) continue;
        float h = d->ya + (float)t * (d->yb - d->ya);
        if (feet < h - DECK_UP) continue;
        *y = h;
        return true;
    }
    return false;
}

/* The ground under the city's surfaces; beyond its edge the verge sloping
 * down from them (city_verge_height) until it meets the land, then the land's;
 * a road bridge's deck where the feet are up on it. */
static float base_ground(double x, double z, double feet) {
    float deck;
    if (road_deck(x, z, feet, &deck)) return deck;
    const BlockLayout *L = layouts_get((int)floor(x / CHUNK_SIZE), (int)floor(z / CHUNK_SIZE));
    if (!L->bounded) return city_ground_y(x, z);
    double d = 1e30;
    for (int i = 0; i < L->nground; ++i) {
        if (in_curb(&L->ground[i], x, z)) return city_ground_y(x, z);
        d = fmin(d, curb_distance(&L->ground[i], x, z));
    }
    double surface = terrain_surface(x, z);
    float land = (float)(s_caveNear ? terrain_cave_walk_ground(s_caves, x, z, feet, surface) : surface);
    if (d >= CITY_VERGE_W) return land;
    return maxf(land, city_ground_y(x, z) + city_verge_height((float)d));
}

/* Push a circle out of an axis-aligned rectangle. */
static void push_out(float *px, float *pz, Rect r) {
    float cx = clampf(*px, r.x0, r.x1), cz = clampf(*pz, r.z0, r.z1);
    float dx = *px - cx, dz = *pz - cz;
    float d2 = dx * dx + dz * dz;
    if (d2 > RADIUS * RADIUS) return;
    if (d2 > 1e-8f) {
        float d = sqrtf(d2), k = (RADIUS - d) / d;
        *px += dx * k; *pz += dz * k;
    } else {
        /* centre inside the rectangle: leave by the shortest way */
        float l = *px - r.x0, rr = r.x1 - *px, b = *pz - r.z0, t = r.z1 - *pz;
        float m = minf(minf(l, rr), minf(b, t));
        if (m == l) *px = r.x0 - RADIUS; else if (m == rr) *px = r.x1 + RADIUS;
        else if (m == b) *pz = r.z0 - RADIUS; else *pz = r.z1 + RADIUS;
    }
}

/* Push out of a rectangle given in a rotated frame (c, s) centred on (ox, oz). */
static void push_out_frame(double *x, double *z, double ox, double oz, float c, float s, Rect r) {
    double dx = *x - ox, dz = *z - oz;
    float lx = (float)(c * dx + s * dz), lz = (float)(-s * dx + c * dz);
    if (lx < r.x0 - 1.0f || lx > r.x1 + 1.0f || lz < r.z0 - 1.0f || lz > r.z1 + 1.0f) return;
    float px = lx, pz = lz;
    push_out(&lx, &lz, r);
    if (lx == px && lz == pz) return;
    *x = ox + c * lx - s * lz;
    *z = oz + s * lx + c * lz;
}

static bool ring_inside(const double (*v)[2], int n, double x, double z) {
    bool in = false;
    for (int i = 0, j = n - 1; i < n; j = i++)
        if ((v[i][1] > z) != (v[j][1] > z) && x < v[j][0] + (z - v[j][1]) * (v[i][0] - v[j][0]) / (v[i][1] - v[j][1])) in = !in;
    return in;
}

static void ring_closest(const double (*v)[2], int n, double x, double z, double *best, double *qx, double *qz) {
    for (int i = 0, j = n - 1; i < n; j = i++) {
        double ex = v[i][0] - v[j][0], ez = v[i][1] - v[j][1], l2 = ex * ex + ez * ez;
        double t = l2 > 1e-12 ? ((x - v[j][0]) * ex + (z - v[j][1]) * ez) / l2 : 0.0;
        t = t < 0.0 ? 0.0 : t > 1.0 ? 1.0 : t;
        double cx = v[j][0] + ex * t, cz = v[j][1] + ez * t, d = (x - cx) * (x - cx) + (z - cz) * (z - cz);
        if (d < *best) { *best = d; *qx = cx; *qz = cz; }
    }
}

/* Push a circle out of a solid outline (with an optional courtyard). */
static void push_out_poly(double *x, double *z, const BlockLayout *L, const CollPoly *c) {
    const double (*outer)[2] = (const double (*)[2])L->collv[c->first];
    const double (*hole)[2] = (const double (*)[2])L->collv[c->holeFirst];
    double best = 1e300, qx = *x, qz = *z;
    ring_closest(outer, c->n, *x, *z, &best, &qx, &qz);
    if (c->holeN) ring_closest(hole, c->holeN, *x, *z, &best, &qx, &qz);
    bool inside = ring_inside(outer, c->n, *x, *z) && !(c->holeN && ring_inside(hole, c->holeN, *x, *z));
    double d = sqrt(best);
    if (!inside && d >= RADIUS) return;
    double dx = *x - qx, dz = *z - qz;
    if (d < 1e-6) return;
    double k = inside ? -1.0 / d : 1.0 / d;      /* inside: leave through the nearest wall */
    *x = qx + dx * k * RADIUS;
    *z = qz + dz * k * RADIUS;
}

/* Whether (x, z) is on a building's floor at street level (a lobby, an
 * arcology's concourse), and its height. Buildings belong to the chunk holding
 * their centre and overhang by less than a chunk, so the 3x3 chunks around
 * the point hold every floor that can be under it. */
static bool floor_height(double x, double z, float *y) {
    int ccx = (int)floor(x / CHUNK_SIZE), ccz = (int)floor(z / CHUNK_SIZE);
    for (int dz = -1; dz <= 1; ++dz)
        for (int dx = -1; dx <= 1; ++dx) {
            const BlockLayout *L = layouts_get(ccx + dx, ccz + dz);
            for (int i = 0; i < L->nfloor; ++i) {
                const CollPoly *c = &L->floor[i].at;
                if (!ring_inside((const double (*)[2])L->collv[c->first], c->n, x, z)) continue;
                if (c->holeN && ring_inside((const double (*)[2])L->collv[c->holeFirst], c->holeN, x, z)) continue;
                *y = L->floor[i].y;
                return true;
            }
        }
    return false;
}

/* Feet this far under the city's ground are down in a river's channel (m). */
#define CHANNEL_DOWN 1.0f

/* Whether (x, z) lies over a river's channel, and its floor's height there;
 * not where a bridge's deck spans it and the feet are up on the deck. */
static bool channel_floor(double x, double z, double feet, float *y) {
    const BlockLayout *L = layouts_get((int)floor(x / CHUNK_SIZE), (int)floor(z / CHUNK_SIZE));
    for (int i = 0; i < L->nchan; ++i) {
        if (!in_curb(&L->chan[i], x, z)) continue;
        if (!L->chanbuilt[i]) {   /* out in the belt: the channel's floor over the city's ground, the land's beyond */
            bool over = !L->bounded;
            for (int k = 0; k < L->nground && !over; ++k) over = in_curb(&L->ground[k], x, z);
            if (!over) continue;
        }
        float g = city_ground_y(x, z);
        if (feet > g - CHANNEL_DOWN)
            for (int d = 0; d < L->ndeck; ++d)
                if (in_curb(&L->deck[d], x, z)) return false;
        *y = g - (float)PLAN_CHANNEL_DEPTH;
        return true;
    }
    return false;
}

/* What the feet stand on: a building's floor, or the street's ground and its
 * kerbs, or a channel's floor. A tread of an entrance's steps is level, and
 * where the street slopes along a wide entrance it dips into the sidewalk at
 * the uphill end. */
static float ground_height(double x, double z, double feet) {
    float f, street;
    if (lifts_at(x, z, feet, &f)) return f;               /* EI5a: in a lift */
    if (office_floor_at(x, z, feet, 0.0, &f)) return f;   /* EI4a: up on the office floor being explored */
    if (channel_floor(x, z, feet, &f)) return f;
    street = base_ground(x, z, feet) + kerb_height(x, z);
    return floor_height(x, z, &f) ? maxf(f, street) : street;
}

/* Push a circle out of a barrier (a line `half` thick). */
static void push_out_barrier(double *x, double *z, const Barrier *b) {
    double ex = b->b[0] - b->a[0], ez = b->b[1] - b->a[1], l2 = ex * ex + ez * ez;
    double t = l2 > 0.0 ? ((*x - b->a[0]) * ex + (*z - b->a[1]) * ez) / l2 : 0.0;
    t = t < 0.0 ? 0.0 : t > 1.0 ? 1.0 : t;
    double qx = b->a[0] + t * ex, qz = b->a[1] + t * ez, dx = *x - qx, dz = *z - qz, d = sqrt(dx * dx + dz * dz), r = RADIUS + b->half;
    if (d >= r || d < 1e-9) return;
    *x = qx + dx * r / d;
    *z = qz + dz * r / d;
}

/* Buildings belong to the chunk holding their centre and overhang by less
 * than a chunk, so the 3x3 chunks around the player cover everything. What
 * stands at street level (walls, piers, lift cores, columns) is solid; the
 * space under arcades, void decks and gateways is open; lobbies' doors stop
 * the walker where their leaves and wings stand now. */
static void collide_street(double *x, double *z, double feet, bool doors);
static void collide(double *x, double *z, double feet) {
    if (lifts_collide(x, z, feet, RADIUS)) return;   /* EI5a: in a lift, or its doorway: its walls and leaves alone */
    if (office_floor_at(*x, *z, feet, 1.0, NULL)) { office_floor_collide(x, z, RADIUS); return; }   /* EI4a: what stands there is its own */
    collide_street(x, z, feet, true);
}
/* doors false: as if every lobby's door stood open. */
static void collide_street(double *x, double *z, double feet, bool doors) {
    int ccx = (int)floor(*x / CHUNK_SIZE), ccz = (int)floor(*z / CHUNK_SIZE);
    const Rect pole = { -0.2f, -0.2f, 0.2f, 0.2f };
    int down = feet < city_ground_y(*x, *z) - CHANNEL_DOWN;   /* in a river's channel: its walls stop the feet, not its parapets */
    for (int iter = 0; iter < 3; ++iter) {
        for (int dz = -1; dz <= 1; ++dz)
            for (int dx = -1; dx <= 1; ++dx) {
                const BlockLayout *L = layouts_get(ccx + dx, ccz + dz);
                for (int i = 0; i < L->ncoll; ++i)
                    if (L->coll[i].hours < 0 || nb_open_now((uint8_t)L->coll[i].hours)) push_out_poly(x, z, L, &L->coll[i]);   /* SF4 */
                if (doors && dx == 0 && dz == 0) lobby_doors_collide(x, z, feet, RADIUS);   /* every door near: lobby_doors_update's */
                if (dx == 0 && dz == 0) house_gates_collide(x, z, feet, RADIUS);   /* HM7b1c: the gates near: house_gates_update's */
                if (dx == 0 && dz == 0) vehicles_collide(x, z, feet, RADIUS);      /* the car and its open doors */
                for (int i = 0; i < L->nlamps; ++i) push_out_frame(x, z, L->lamp[i].x, L->lamp[i].z, 1.0f, 0.0f, pole);
                for (int i = 0; i < L->nbarrier; ++i) {
                    const Barrier *b = &L->barrier[i];
                    if (b->low == BARRIER_DECK ? feet > b->y - DECK_UP : b->low == down) push_out_barrier(x, z, b);
                }
            }
    }
    /* the caves' walls and ceilings (none is near a city) */
    if (s_caveNear) terrain_cave_walk_push(s_caves, x, z, feet, terrain_surface(*x, *z), RADIUS, BODY_TOP);
}

/* ------------------------------------------------------------------------ */

bool player_stands(double x, double z, double feet, bool *in) {
    double px = x, pz = z;
    float y;
    const bool up = office_floor_at(x, z, feet, 1.0, NULL);   /* (as collide) */
    if (in) *in = up || floor_height(x, z, &y);
    if (up) office_floor_collide(&px, &pz, RADIUS); else collide_street(&px, &pz, feet, false);
    return fabs(px - x) + fabs(pz - z) < 0.002;
}

void player_init(Player *p) {
    memset(p, 0, sizeof(*p));
    /* Start on a sidewalk in the central regional centre, looking along the street. */
    city_spawn(&p->feet[0], &p->feet[2], &p->yaw);
    p->feet[1] = city_ground_y(p->feet[0], p->feet[2]) + SIDEWALK_HEIGHT;
    p->pitch = 0.04f;
    p->onGround = true;
    p->fovY = g_baseFov;
}

/* Yaw and pitch from the mouse. */
static void update_look(Player *p, const PlayerInput *in) {
    p->yaw += in->lookDX * MOUSE_SENS + in->turn;
    p->pitch -= in->lookDY * MOUSE_SENS;
    p->pitch = clampf(p->pitch, -1.53f, 1.53f);
    if (p->yaw > PI_F) p->yaw -= 2 * PI_F;
    if (p->yaw < -PI_F) p->yaw += 2 * PI_F;

}

/* Fly mode: free movement along the view, never below 1 m over the ground nor
 * above MAX_ALTITUDE, faster the higher it goes (FLY_SPEED to 150 m up, then
 * in proportion: 2 km/s at 10 km), so aircraft height is a few seconds' climb. */
static void move_fly(Player *p, const PlayerInput *in, vec3 look, vec3 flatRight, float mx, float mz, float dt) {
    float sp = FLY_SPEED * (in->sprint ? 5.0f : 1.0f) * maxf(1.0f, (float)p->feet[1] / FLY_SPEED_HEIGHT);
    vec3 t = v3_add(v3_scale(look, mz * sp), v3_scale(flatRight, mx * sp));
    if (in->jump) t.y += sp;
    if (in->down) t.y -= sp;
    for (int i = 0; i < 3; ++i) {
        float target = i == 0 ? t.x : i == 1 ? t.y : t.z;
        p->vel[i] = damp(p->vel[i], target, 6.0f, dt);
    }
    double prevY = p->feet[1];
    for (int i = 0; i < 3; ++i) p->feet[i] += p->vel[i] * dt;
    /* at least 1 m over what is under the feet: the ground, or under it in a cave's air the cave's floor */
    float gh = ground_height(p->feet[0], p->feet[2], fmax(prevY, p->feet[1])) + 1.0f;
    if (p->feet[1] < gh && !p->noclip) p->feet[1] = gh;
    if (p->feet[1] > MAX_ALTITUDE) { p->feet[1] = MAX_ALTITUDE; p->vel[1] = minf(p->vel[1], 0.0f); }
    p->bobWeight = damp(p->bobWeight, 0, 8.0f, dt);
}

/* Walking: accelerate toward the input, jump and fall, slide along walls, keep
 * to the ground over curbs, and advance the head bob's step phase. */
static void move_walk(Player *p, const PlayerInput *in, vec3 flatFwd, vec3 flatRight, float mx, float mz, float ml, float dt) {
    bool moving = ml > 0.01f;
    p->sprintBlend = damp(p->sprintBlend, (in->sprint && moving && mz > 0.2f) ? 1.0f : 0.0f, 4.0f, dt);
    float speed = lerpf(WALK_SPEED, SPRINT_SPEED, p->sprintBlend);
    vec3 target = v3_add(v3_scale(flatFwd, mz * speed), v3_scale(flatRight, mx * speed));
    /* Humans accelerate quickly and stop a little faster; very little air control. */
    float rate = p->onGround ? (moving ? 8.0f : 10.0f) : 1.2f;
    p->vel[0] = damp(p->vel[0], target.x, rate, dt);
    p->vel[2] = damp(p->vel[2], target.z, rate, dt);

    if (p->onGround && in->jump) { p->vel[1] = JUMP_SPEED; p->onGround = false; }
    p->vel[1] -= GRAVITY * dt;

    double nx = p->feet[0] + p->vel[0] * dt, nz = p->feet[2] + p->vel[2] * dt;
    collide(&nx, &nz, p->feet[1]);
    if (s_caveNear) {   /* under a cave's roof too low to stand under: no further in, though out is free */
        double was = terrain_cave_walk_headroom(s_caves, p->feet[0], p->feet[2], p->feet[1], terrain_surface(p->feet[0], p->feet[2]), BODY_TOP);
        double now = terrain_cave_walk_headroom(s_caves, nx, nz, p->feet[1], terrain_surface(nx, nz), BODY_TOP);
        if (now < BODY_TOP && now < was) { nx = p->feet[0]; nz = p->feet[2]; }
    }
    /* Recover velocity actually achieved so sliding along walls feels right. */
    p->vel[0] = (float)((nx - p->feet[0]) / dt);
    p->vel[2] = (float)((nz - p->feet[2]) / dt);
    /* On the ground the feet ride the street's grade; only kerbs and steps snap them (and dip the eye).
     * A floor is level, and the step onto it is a step. */
    float f;
    if (p->onGround && !lifts_at(nx, nz, p->feet[1], NULL) && !office_floor_at(nx, nz, p->feet[1], 0.0, NULL) && !floor_height(nx, nz, &f) && !floor_height(p->feet[0], p->feet[2], &f)) {
        float d = base_ground(nx, nz, p->feet[1]) - base_ground(p->feet[0], p->feet[2], p->feet[1]);
        if (d > -RIDE_DROP) p->feet[1] += d;   /* over an edge (a mouth's rim, a deck's side): a fall */
    }
    p->feet[0] = nx; p->feet[2] = nz;

    float prevY = (float)p->feet[1];
    p->feet[1] += p->vel[1] * dt;
    /* what the feet were over before this step's fall, so a fast one can't pass through a floor */
    float gh = ground_height(p->feet[0], p->feet[2], fmax(prevY, p->feet[1]));
    bool wasGround = p->onGround;
    if (p->feet[1] <= gh) {
        /* Landing: dip the head proportionally to the impact speed. */
        if (!wasGround && p->vel[1] < -1.0f) p->eyeOffsetVel += p->vel[1] * 0.35f;
        /* Stepping up a curb: snap the feet, let the eye spring catch up. */
        if (wasGround && gh > prevY) p->eyeOffset -= gh - prevY;
        p->feet[1] = gh;
        p->vel[1] = 0;
        p->onGround = true;
    } else if (wasGround && p->vel[1] <= 0 && (float)p->feet[1] - gh < 0.35f) {
        /* Stepping down off a curb: stay glued to the ground, eye eases down. */
        p->eyeOffset += (float)p->feet[1] - gh;
        p->feet[1] = gh;
        p->vel[1] = 0;
        p->onGround = true;
    } else {
        p->onGround = false;
    }

    /* --- head bob --- */
    float hs = sqrtf(p->vel[0] * p->vel[0] + p->vel[2] * p->vel[2]);
    float stride = lerpf(0.78f, 1.35f, p->sprintBlend);              /* metres per step */
    float prevPhase = p->bobPhase;
    if (p->onGround) p->bobPhase += hs * dt / stride * PI_F;        /* one step per half cycle */
    if (floorf(prevPhase / PI_F) != floorf(p->bobPhase / PI_F)) p->footsteps++;
    float targetW = p->onGround ? clampf(hs / WALK_SPEED, 0.0f, 1.0f) : 0.0f;
    p->bobWeight = damp(p->bobWeight, targetW, 6.0f, dt);
}

/* Eye spring (critically damped) returns curb/landing offsets to rest. */
static void eye_spring(Player *p, float dt) {
    const float w = 16.0f;
    float a = -w * w * p->eyeOffset - 2.0f * w * p->eyeOffsetVel;
    p->eyeOffsetVel += a * dt;
    p->eyeOffset += p->eyeOffsetVel * dt;
    p->eyeOffset = clampf(p->eyeOffset, -0.5f, 0.5f);
}

/* The camera: head bob and breathing, lean into strafes, a wider view at a
 * sprint, and the eye position and basis they give. */
static void set_camera(Player *p, float sy, float cy, vec3 flatRight, float dt) {
    /* Bob shape: |sin| gives a firm footfall at the bottom and a rounded top
     * (head is highest mid-stance); lateral sway and roll run at half the step
     * rate, toward the supporting foot. Amplitudes grow with sprinting. */
    float phi = p->bobPhase;
    float wgt = p->bobWeight;
    float s = p->sprintBlend;
    float vert   = (2.0f * fabsf(sinf(phi)) - 1.0f) * lerpf(0.013f, 0.028f, s) * wgt;
    float side   = sinf(phi) * lerpf(0.009f, 0.016f, s) * wgt;
    float rollB  = sinf(phi) * lerpf(0.003f, 0.006f, s) * wgt;
    float nod    = (fabsf(sinf(phi)) - 0.5f) * lerpf(0.0025f, 0.005f, s) * wgt;
    /* Idle breathing keeps the view alive when standing still. */
    float idle = 1.0f - wgt;
    vert += sinf(p->time * 1.35f) * 0.006f * idle;
    nod  += sinf(p->time * 1.35f + 0.6f) * 0.0025f * idle;

    /* Lean slightly into strafes; widen FOV a touch at sprint speed. */
    float lateral = p->vel[0] * flatRight.x + p->vel[2] * flatRight.z;
    p->strafeRoll = damp(p->strafeRoll, p->fly ? 0.0f : -lateral / SPRINT_SPEED * 0.035f, 7.0f, dt);
    p->fovKick = damp(p->fovKick, p->sprintBlend * (6.0f * PI_F / 180.0f), 5.0f, dt);
    p->fovY = g_baseFov + p->fovKick;

    float pitch = clampf(p->pitch + nod, -1.55f, 1.55f);
    vec3 fwd = v3(cosf(pitch) * sy, sinf(pitch), -cosf(pitch) * cy);
    vec3 right = v3_norm(v3_cross(fwd, v3(0, 1, 0)));
    vec3 up = v3_cross(right, fwd);
    float roll = rollB + p->strafeRoll;
    float cr = cosf(roll), sr = sinf(roll);
    p->fwd = fwd;
    p->right = v3_add(v3_scale(right, cr), v3_scale(up, sr));
    p->up = v3_add(v3_scale(up, cr), v3_scale(right, -sr));

    float eyeH = p->fly ? 0.0f : EYE_HEIGHT;
    p->eye[0] = p->feet[0] + flatRight.x * side;
    p->eye[1] = p->feet[1] + eyeH + vert + p->eyeOffset;
    p->eye[2] = p->feet[2] + flatRight.z * side;
}

void player_update(Player *p, const PlayerInput *in, float dt) {
    layouts_prefetch((int)floor(p->feet[0] / CHUNK_SIZE), (int)floor(p->feet[2] / CHUNK_SIZE));
    if (dt > 0.05f) dt = 0.05f;
    p->time += dt;
    if (in->toggleFly) { p->fly = !p->fly; p->vel[0] = p->vel[1] = p->vel[2] = 0; }
    update_look(p, in);
    float sy = sinf(p->yaw), cy = cosf(p->yaw);
    vec3 flatFwd = v3(sy, 0, -cy), flatRight = v3(cy, 0, sy);
    vec3 look = v3(cosf(p->pitch) * sy, sinf(p->pitch), -cosf(p->pitch) * cy);

    float mx = in->moveX, mz = in->moveZ;
    float ml = sqrtf(mx * mx + mz * mz);
    if (ml > 1.0f) { mx /= ml; mz /= ml; }

    if (!s_caves) s_caves = terrain_cave_walk_new();
    s_caveNear = p->feet[1] <= terrain_surface(p->feet[0], p->feet[2]) + CAVE_LOOK_UP && terrain_cave_walk_at(s_caves, p->feet[0], p->feet[1], p->feet[2]);
    if (p->fly) move_fly(p, in, look, flatRight, mx, mz, dt);
    else move_walk(p, in, flatFwd, flatRight, mx, mz, ml, dt);
    eye_spring(p, dt);
    set_camera(p, sy, cy, flatRight, dt);
}
